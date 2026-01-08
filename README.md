# Unix Signal-Based Morse Encoder

## Description
A C-based system that establishes communication between two concurrent processes (Parent and Child) to translate text into Morse code. Unlike standard applications that use sockets or shared memory, this project relies exclusively on **Unix Signals** and **Pipes** for data transmission.

For a detailed breakdown of the development process and signal protocol design, please see the [Project Report](Project_Report.pdf).

## Key Concepts
* **Inter-Process Communication (IPC):** Uses `pipe()` for internal data flow and specific signals (DOT, DASH, EOC, EOW, EOT) to trigger decoding events.
* **Process Management:** Implements `fork()` to spawn sender (child) and receiver (parent) processes.
* **Signal Handling:** Uses `sigaction` and `sigprocmask` to handle timing-critical signal delivery without race conditions.
* **Synchronous Execution:** Implements `sigwaitinfo()` to prevent atomic timing errors between the sender and receiver.

## Technical Implementation
* **Language:** C (C99 Standard)
* **Architecture:**
    * **Child Process (Sender):** Reads input, converts text to Morse patterns, and sends signals.
    * **Parent Process (Receiver):** Installs signal handlers that write bytes into a self-pipe. The main loop reconstructs characters from the pipe stream.
* **Challenges Solved:** Addressed race conditions where the child sent signals before the parent was ready by implementing blocking signal masks and synchronous ACKs.

## Usage
To build the project:
```bash
make
```
To run the program (reads from input file, writes to output file):
```bash
./as1 input.txt output.txt
