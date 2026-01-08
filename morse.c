#include "morse.h"
#include <ctype.h>
#include <string.h>


typedef struct { unsigned char ch; const char *code; } MEntry;


static const MEntry table[] = {
    // Letters (A–Z)
    { 'A', ".-"    }, { 'B', "-..." }, { 'C', "-.-." }, { 'D', "-.."  }, { 'E', "."     },
    { 'F', "..-."  }, { 'G', "--."  }, { 'H', "...." }, { 'I', ".."   }, { 'J', ".---"  },
    { 'K', "-.-"   }, { 'L', ".-.." }, { 'M', "--"   }, { 'N', "-."   }, { 'O', "---"   },
    { 'P', ".--."  }, { 'Q', "--.-" }, { 'R', ".-."  }, { 'S', "..."  }, { 'T', "-"     },
    { 'U', "..-"   }, { 'V', "...-" }, { 'W', ".--"  }, { 'X', "-..-" }, { 'Y', "-.--"  },
    { 'Z', "--.."  },

    // Digits (0–9)
    { '0', "-----" }, { '1', ".----" }, { '2', "..---" }, { '3', "...--" }, { '4', "....-" },
    { '5', "....." }, { '6', "-...." }, { '7', "--..." }, { '8', "---.." }, { '9', "----." },

    // Punctuation (common set)
    { '.', ".-.-.-" }, { ',', "--..--" }, { '?', "..--.." }, { '!', "-.-.--" }, { ':', "---..." },
    { ';', "-.-.-." }, { '-', "-....-" }, { '/', "-..-."  }, { '\'', ".----." }, { '"', ".-..-." },
    { '(', "-.--."  }, { ')', "-.--.-" }, { '@', ".--.-." }, { '&', ".-..."  }, { '+', ".-.-."  },

    // Newline prosign (AA) -> '\n'
    { '\n', ".-.-"  },
};


const char* morse_get_code(unsigned char ch)
{
    // Convert letters to uppercase
    if (isalpha(ch)) ch = (unsigned char)toupper(ch);

    // Space is not Morse; handled by a dedicated signal => return NULL so caller can skip encoding
    if (ch == ' ') return NULL;

    for (unsigned i = 0; i < sizeof(table)/sizeof(table[0]); ++i) {
        if (table[i].ch == ch) return table[i].code;
    }
    return NULL; // unsupported -> ignore
}



int morse_decode_code(const char *code, unsigned char *out)
{
    if (!code || !*code) return 0;
    for (unsigned i = 0; i < sizeof(table)/sizeof(table[0]); ++i) {
        if (strcmp(table[i].code, code) == 0) {
            *out = table[i].ch;
            return 1;
        }
    }
    return 0;
}
