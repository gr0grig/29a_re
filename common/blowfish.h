/* Blowfish as used by the readers of issues 5, 6 and 7 for the "secret area" */
#ifndef BLOWFISH_H
#define BLOWFISH_H
#include <stdint.h>

typedef struct Blowfish {
    uint32_t *p;               /* 18 subkeys                */
    uint32_t (*s)[256];        /* 4 S-boxes of 256 entries  */
} Blowfish;

Blowfish *blowfish_new(void);
void blowfish_delete(Blowfish *bf);
void blowfish_encipher(const Blowfish *bf, uint32_t *left, uint32_t *right);
void blowfish_decipher(const Blowfish *bf, uint32_t *left, uint32_t *right);
void blowfish_set_key(Blowfish *bf, const unsigned char *key, int key_len);
/* ECB; works in place when in == out.  length is rounded up to 8. */
void blowfish_decode(const Blowfish *bf, const unsigned char *in, unsigned char *out, int length);

#endif
