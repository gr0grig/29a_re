/*
 * Blowfish (B. Schneier), the C++ class CBlowFish linked into the readers.
 *                      issue 5     issues 6, 7
 *   constructor        00401000    004018d0
 *   destructor         00401020    004018f0
 *   encipher           00401040    00401910
 *   decipher           00401440    00401d10
 *   set key            00401840    00402110
 *   decode             00401970    00402240
 * The original unrolls the 16 rounds; the P and S tables are the standard ones.
 */
#include <stdlib.h>
#include <string.h>
#include "blowfish.h"
#include "blowfish_tables.inc"

#define BF_ROUNDS 16

static unsigned long bf_f(const Blowfish *bf, unsigned long x)
{
    return ((bf->s[0][(x >> 24) & 0xff] + bf->s[1][(x >> 16) & 0xff])
            ^ bf->s[2][(x >> 8) & 0xff]) + bf->s[3][x & 0xff];
}

Blowfish *blowfish_new(void)
{
    Blowfish *bf = malloc(sizeof *bf);
    if (bf != NULL) {
        bf->p = malloc(sizeof BF_P_INIT);
        bf->s = malloc(sizeof BF_S_INIT);
    }
    return bf;
}

void blowfish_delete(Blowfish *bf)
{
    free(bf->p);
    free(bf->s);
    free(bf);
}

void blowfish_encipher(const Blowfish *bf, unsigned long *left, unsigned long *right)
{
    unsigned long l = *left, r = *right, t;
    int i;

    for (i = 0; i < BF_ROUNDS; i++) {
        l ^= bf->p[i];
        r ^= bf_f(bf, l);
        t = l; l = r; r = t;
    }
    *left = r ^ bf->p[17];          /* undo the last swap */
    *right = l ^ bf->p[16];
}

void blowfish_decipher(const Blowfish *bf, unsigned long *left, unsigned long *right)
{
    unsigned long l = *left, r = *right, t;
    int i;

    for (i = BF_ROUNDS + 1; i > 1; i--) {
        l ^= bf->p[i];
        r ^= bf_f(bf, l);
        t = l; l = r; r = t;
    }
    *left = r ^ bf->p[0];
    *right = l ^ bf->p[1];
}

void blowfish_set_key(Blowfish *bf, const unsigned char *key, int key_len)
{
    unsigned long l = 0, r = 0, data;
    int i, box, k, j = 0;

    memcpy(bf->p, BF_P_INIT, sizeof BF_P_INIT);
    memcpy(bf->s, BF_S_INIT, sizeof BF_S_INIT);

    for (i = 0; i < BF_ROUNDS + 2; i++) {
        data = 0;
        for (k = 0; k < 4; k++)
            data = (data << 8) | key[(j + k) % key_len];
        bf->p[i] ^= data;
        j = (j + 4) % key_len;
    }
    for (i = 0; i < BF_ROUNDS + 2; i += 2) {
        blowfish_encipher(bf, &l, &r);
        bf->p[i] = l;
        bf->p[i + 1] = r;
    }
    for (box = 0; box < 4; box++)
        for (i = 0; i < 256; i += 2) {
            blowfish_encipher(bf, &l, &r);
            bf->s[box][i] = l;
            bf->s[box][i + 1] = r;
        }
}

void blowfish_decode(const Blowfish *bf, const unsigned char *in, unsigned char *out, int length)
{
    int blocks;
    unsigned long half[2];

    /* 32-bit little-endian halves, exactly as they lie in memory */
    for (blocks = (length + 7) >> 3; blocks > 0; blocks--) {
        memcpy(half, in, 8);
        blowfish_decipher(bf, &half[0], &half[1]);
        memcpy(out, half, 8);
        in += 8;
        out += 8;
    }
}
