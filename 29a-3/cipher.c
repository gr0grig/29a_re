/*
 * cipher.c - line cipher of the menu script (29ADATA3.DAT).
 *
 * Two permutations of a 69-character alphabet are derived from Turbo Pascal's
 * Random with a fixed seed.  Every character found in the alphabet is mapped
 * from one permutation into the other, shifted by its column; all the other
 * characters (TAB, '~', '-', ...) stay as they are.  A file may be encrypted
 * many times: each layer starts with the line SCRIPT_MAGIC, which the next
 * layer encrypts along with the rest.  29ADATA3.DAT has seven layers.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "viewer.h"

#define RANDOM_SEED   0x12345678UL
#define SHUFFLE_STEPS 10000

const char SCRIPT_MAGIC[] = "oMFavHQuB3SquYDx";

static const char base_alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 {}|.;*";
#define ALPHABET_LEN  ((int)sizeof(base_alphabet) - 1)

static char plain_alphabet[ALPHABET_LEN + 1];           /* DS:8978 */
static char cipher_alphabet[ALPHABET_LEN + 1];          /* DS:8878 */
static u32 rand_seed;

/* 13a4:06e4 - System.Random(n) of Borland Pascal 7 */
static u16 tp_random(u16 n)
{
    u32 lo, hi;

    rand_seed = (rand_seed * 0x08088405UL + 1) & 0xFFFFFFFFUL;
    lo = (rand_seed & 0xFFFF) * n;
    hi = (rand_seed >> 16) * n;
    return (u16)((hi + (lo >> 16)) >> 16);
}

/* part of 1000:3093 */
void cipher_init(void)
{
    char abc[ALPHABET_LEN + 1], c;
    int pass, i, a, b;

    strcpy(abc, base_alphabet);
    rand_seed = RANDOM_SEED;
    for (pass = 1; pass <= 2; pass++) {
        for (i = 1; i <= SHUFFLE_STEPS; i++) {
            a = tp_random((u16)ALPHABET_LEN);
            b = tp_random((u16)ALPHABET_LEN);
            c = abc[a];
            abc[a] = abc[b];
            abc[b] = c;
        }
        strcpy(pass == 1 ? plain_alphabet : cipher_alphabet, abc);
    }
}

/* inline in 1000:2d5b */
void cipher_encrypt_line(char *s)
{
    int col;
    const char *p;

    for (col = 1; s[col - 1]; col++) {
        p = strchr(plain_alphabet, s[col - 1]);
        if (p)
            s[col - 1] = cipher_alphabet[((int)(p - plain_alphabet) - 1 - col
                                          + 10 * ALPHABET_LEN) % ALPHABET_LEN];
    }
}

/* inline in 1000:29dc and 1000:2d5b */
void cipher_decrypt_line(char *s)
{
    int col;
    const char *p;

    for (col = 1; s[col - 1]; col++) {
        p = strchr(cipher_alphabet, s[col - 1]);
        if (p)
            s[col - 1] = plain_alphabet[((int)(p - cipher_alphabet) + 1 + col)
                                        % ALPHABET_LEN];
    }
}

/*
 * 1000:2d5b - hidden command line mode: adds or removes one layer, then ends
 * the program.
 */
void crypt_file(const char *in, const char *out, int mode)
{
    FILE *fi, *fo;
    char line[STR_SIZE];

    fi = fopen(in, "r");
    fo = fopen(out, "w");
    if (!fi || !fo)
        exit(1);                        /* run-time error in the original */
    if (mode == CRYPT_ENCRYPT)
        fprintf(fo, "%s\n", SCRIPT_MAGIC);
    else if (mode == CRYPT_DECRYPT)
        fgets(line, sizeof line, fi);   /* the magic line is not checked */
    while (fgets(line, sizeof line, fi)) {
        line[strcspn(line, "\r\n")] = 0;
        if (mode == CRYPT_ENCRYPT)
            cipher_encrypt_line(line);
        else if (mode == CRYPT_DECRYPT)
            cipher_decrypt_line(line);
        fprintf(fo, "%s\n", line);
    }
    fclose(fi);
    fclose(fo);
    exit(0);
}
