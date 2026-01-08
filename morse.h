#ifndef MORSE_H
#define MORSE_H


const char* morse_get_code(unsigned char ch);



int morse_decode_code(const char *code, unsigned char *out);


#endif
