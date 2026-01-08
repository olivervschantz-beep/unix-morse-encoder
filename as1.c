#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <sys/types.h>

#include "morse.h"

// ----------------- Globals -----------------

// Self-pipe: parent signal handlers write 1-byte event codes here
static int sigpipe[2] = {-1, -1};

// Child PID so parent can send ACKs
static volatile sig_atomic_t child_pid_for_ack = -1;

// ----------------- Utilities -----------------

// Async-signal-safe single-byte write (used only in handlers)
static void write_byte_handler(int fd, char c) {
    ssize_t r;
    do { r = write(fd, &c, 1); } while (r < 0 && errno == EINTR);
    (void)r;
}

// Install a simple handler with sigaction
static int install_handler(int signo, void (*fn)(int)) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = fn;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    return sigaction(signo, &sa, NULL);
}

// ----------------- Signal Handlers (Parent) -----------------

// Parent: ONLY enqueue a byte to the pipe. NO ACK HERE.
static void h_dot (int sig){ (void)sig; write_byte_handler(sigpipe[1], 'd'); }
static void h_dash(int sig){ (void)sig; write_byte_handler(sigpipe[1], 'D'); }
static void h_eoc (int sig){ (void)sig; write_byte_handler(sigpipe[1], 'c'); }
static void h_eow (int sig){ (void)sig; write_byte_handler(sigpipe[1], 'w'); }
static void h_eot (int sig){ (void)sig; write_byte_handler(sigpipe[1], 't'); }

// ----------------- Child (sender) -----------------

// Robust per-step ACK wait using sigwaitinfo on blocked SIGHUP
static int wait_ack_sigwait(void) {
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGHUP);
    // SIGHUP must already be blocked process-wide; here we synchronously wait for it
    for (;;) {
        int s = sigwaitinfo(&set, NULL);
        if (s == SIGHUP) return 0;
        if (s == -1 && errno == EINTR) continue;
        return -1; // unexpected
    }
}

static int child_send_loop(pid_t ppid, FILE *in) {
    // Block SIGHUP in this process; we will consume it synchronously with sigwaitinfo()
    sigset_t block;
    sigemptyset(&block);
    sigaddset(&block, SIGHUP);
    if (sigprocmask(SIG_BLOCK, &block, NULL) < 0) { perror("sigprocmask child block"); return 1; }

    int c;
    while ((c = fgetc(in)) != EOF) {
        unsigned char ch = (unsigned char)c;

        // Uppercase letters as per assignment
        if (isalpha(ch)) ch = (unsigned char)toupper(ch);

        // Space is a dedicated signal (not Morse)
        if (ch == ' ') {
            if (kill(ppid, SIGTERM) < 0) { perror("kill(SIGTERM)"); return 1; }
            if (wait_ack_sigwait() < 0)  { perror("wait_ack(SIGTERM)"); return 1; }
            continue;
        }

        const char *code = morse_get_code(ch);
        if (!code) continue; // unsupported -> skip

        // Send dots/dashes for this character
        for (const char *p = code; *p; ++p) {
            int signo = (*p == '.') ? SIGUSR1 : SIGUSR2;
            if (kill(ppid, signo) < 0) { perror("kill(dot/dash)"); return 1; }
            if (wait_ack_sigwait() < 0)  { perror("wait_ack(dot/dash)"); return 1; }
        }

        // End-of-character
        if (kill(ppid, SIGALRM) < 0) { perror("kill(EOC)"); return 1; }
        if (wait_ack_sigwait() < 0)  { perror("wait_ack(EOC)"); return 1; }
    }

    // End-of-transmission
    if (kill(ppid, SIGINT) < 0) { perror("kill(EOT)"); return 1; }
    if (wait_ack_sigwait() < 0)  { perror("wait_ack(EOT)"); return 1; }

    return 0;
}

// ----------------- Parent (receiver) -----------------

static int parent_recv_loop(FILE *out) {
    char cur[16];               // Morse buffer for one character
    size_t len = 0;

    for (;;) {
        char code;
        ssize_t r = read(sigpipe[0], &code, 1);
        if (r < 0) {
            if (errno == EINTR) continue;
            perror("read(sigpipe)");
            return 1;
        }
        if (r == 0) continue;   // shouldn't happen for a pipe here

        switch (code) {
            case 'd': // DOT
                if (len + 1 < sizeof cur) cur[len++] = '.';
                break;

            case 'D': // DASH
                if (len + 1 < sizeof cur) cur[len++] = '-';
                break;

            case 'c': { // EOC
                cur[len] = '\0';
                unsigned char ch;
                if (len > 0 && morse_decode_code(cur, &ch)) {
                    if (fputc(ch, out) == EOF) { perror("fputc"); return 1; }
                }
                len = 0;
                break;
            }

            case 'w': // EOW (space)
                if (fputc(' ', out) == EOF) { perror("fputc(space)"); return 1; }
                break;

            case 't': { // EOT
                // Flush any unfinished char
                if (len > 0) {
                    cur[len] = '\0';
                    unsigned char ch;
                    if (morse_decode_code(cur, &ch)) {
                        if (fputc(ch, out) == EOF) { perror("fputc(last)"); return 1; }
                    }
                    len = 0;
                }
                if (fflush(out) == EOF) { perror("fflush"); }
                break;
            }

            default:
                // ignore unknown byte codes
                break;
        }

        // Send ACK (SIGHUP) to child after processing each event byte
        if (child_pid_for_ack > 0) {
            if (kill((pid_t)child_pid_for_ack, SIGHUP) < 0) {
                perror("kill(ACK)");
                return 1;
            }
        }

        // If it was EOT, we just ACKed it; now we're done
        if (code == 't') return 0;
    }
}

// ----------------- CLI parsing -----------------

// input [output]; "-" means stdin/stdout
static int open_streams_from_args(int argc, char **argv, FILE **in, FILE **out)
{
    const char *inpath  = (argc >= 2) ? argv[1] : "-";
    const char *outpath = (argc >= 3) ? argv[2] : "-";

    // Input
    if (strcmp(inpath, "-") == 0) {
        *in = stdin;
    } else {
        *in = fopen(inpath, "rb");
        if (!*in) {
            fprintf(stderr, "Failed to open input '%s': %s\n", inpath, strerror(errno));
            return 0; // if input filename is given and missing -> failure
        }
    }

    // Output
    if (strcmp(outpath, "-") == 0) {
        *out = stdout;
    } else {
        *out = fopen(outpath, "wb");
        if (!*out) {
            fprintf(stderr, "Failed to open output '%s': %s\n", outpath, strerror(errno));
            if (*in && *in != stdin) fclose(*in);
            return 0;
        }
    }
    return 1;
}

// ----------------- main -----------------

int main(int argc, char **argv)
{
    // Create self-pipe
    if (pipe(sigpipe) < 0) { perror("pipe"); return EXIT_FAILURE; }

    FILE *in = NULL, *out = NULL;
    if (!open_streams_from_args(argc, argv, &in, &out)) {
        return EXIT_FAILURE;
    }

    // Build the set of child->parent comm signals
    sigset_t commset, oldmask;
    sigemptyset(&commset);
    sigaddset(&commset, SIGUSR1); // DOT
    sigaddset(&commset, SIGUSR2); // DASH
    sigaddset(&commset, SIGALRM); // EOC
    sigaddset(&commset, SIGTERM); // EOW
    sigaddset(&commset, SIGINT);  // EOT

    // Block them BEFORE installing handlers & forking (prevents early delivery)
    if (sigprocmask(SIG_BLOCK, &commset, &oldmask) < 0) {
        perror("sigprocmask block");
        return EXIT_FAILURE;
    }

    // Install parent handlers (safe while blocked)
    if (install_handler(SIGUSR1, h_dot)  < 0 ||
        install_handler(SIGUSR2, h_dash) < 0 ||
        install_handler(SIGALRM, h_eoc)  < 0 ||
        install_handler(SIGTERM, h_eow)  < 0 ||
        install_handler(SIGINT,  h_eot)  < 0) {
        perror("sigaction parent");
        return EXIT_FAILURE;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        // ----------------- Child (sender) -----------------
        // Close read end of the pipe; child doesn't read it
        close(sigpipe[0]);

        // IMPORTANT: we do NOT install a SIGHUP handler. We block SIGHUP and
        // wait for it synchronously via sigwaitinfo() in wait_ack_sigwait().

        pid_t ppid = getppid();
        int rc = child_send_loop(ppid, in);

        if (in && in != stdin) fclose(in);
        // Child done; close write end too
        close(sigpipe[1]);
        _exit(rc ? EXIT_FAILURE : EXIT_SUCCESS);
    }

    // ----------------- Parent (receiver) -----------------
    child_pid_for_ack = pid;

    // IMPORTANT: keep sigpipe[1] OPEN in parent (handlers write into it)

    // Now that child PID is known, unblock the comm signals
    if (sigprocmask(SIG_SETMASK, &oldmask, NULL) < 0) {
        perror("sigprocmask unblock");
        return EXIT_FAILURE;
    }

    // Parent reads from sigpipe[0] and sends ACKs from main thread
    int rc = parent_recv_loop(out);

    if (out && out != stdout) fclose(out);
    if (in  && in  != stdin)  fclose(in);
    return rc ? EXIT_FAILURE : EXIT_SUCCESS;
}
