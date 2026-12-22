/*
 * jackpot.c - the slot machine that guards the secret part of 29A#1.
 *
 * Original: a .COM image written in assembler, the last 0x58A bytes of 29ADATA1.DAT, encrypted
 * with the password.  The viewer decrypts it and calls it at xxxx:0100 (call_com_image()); it
 * returns with RETF, AL = 0 when the secret part may be shown.
 */
#include "dos_compat.h"

#include "jackpot_text.inc"

static const char symbols[3] = { '\233', '\234', '?' };

static u8 credits;                          /* CS:0238 */

static u8 reel[3];                          /* CS:0239 */
static u8 stop_at[3];                       /* CS:023c */

static void print(const char *text)         /* INT 21h/09h with a "$" string in the original */
{
    union REGS r;

    while (*text) {
        r.h.ah = 0x02;
        r.h.dl = (u8)*text++;
        int86(0x21, &r, &r);
    }
}

static void put_at(u8 row, u8 col, u8 c)
{
    union REGS r;

    r.h.ah = 0x02;
    r.h.bh = 0;
    r.h.dh = row;
    r.h.dl = col;
    int86(0x10, &r, &r);
    r.h.ah = 0x0E;
    r.h.al = c;
    r.x.bx = 0;
    int86(0x10, &r, &r);
}

/* 0213 */
static void show_reel(u8 col, u8 position)
{
    put_at(11, col, (u8)symbols[position % 3]);
}

/* 0114-01cd  One game: the time decides the result, the reels only play the show. */
static void spin(void)
{
    static const u8 column[3] = { 0x19, 0x21, 0x29 };
    union REGS r;
    u8 minute, second, hundredth;
    int i;

    r.h.ah = 0x07;                          /* wait for a key, no echo */
    int86(0x21, &r, &r);

    reel[0] = 100;
    reel[1] = 120;
    reel[2] = 180;

    r.h.ah = 0x2C;
    int86(0x21, &r, &r);
    minute = r.h.cl;
    second = r.h.dh;
    hundredth = r.h.dl;
    stop_at[0] = (u8)((u8)(minute + hundredth) % 3);
    stop_at[1] = (u8)(hundredth % 3);
    stop_at[2] = (u8)(second % 3);

    credits--;
    put_at(13, 0x26, (u8)(credits + '0'));

    do {
        dos_sleep(8);                       /* an empty loop of 1FFFh turns in the original */
        for (i = 0; i < 3; i++)
            if (reel[i] != stop_at[i]) {
                show_reel(column[i], reel[i]);
                reel[i]--;                  /* so the symbol left on screen is stop_at + 1 */
            }
    } while (reel[0] != stop_at[0] || reel[1] != stop_at[1] || reel[2] != stop_at[2]);
}

/* 0100  Returns 0 (AL) for the jackpot and 1 when the player has lost. */
int jackpot(void)
{
    union REGS r;

    credits = 5;                            /* the original image is decrypted anew for every game */
    r.x.ax = 0x0600;                        /* clear the screen */
    r.x.cx = 0;
    r.h.dh = 23;
    r.h.dl = 79;
    r.h.bh = 0x07;
    int86(0x10, &r, &r);
    print(text_rules);

    do {
        spin();
        if (reel[0] == 0 && reel[1] == 0 && reel[2] == 0) {
            print(text_jackpot);
            return 0;
        }
        if (reel[0] == 1 && reel[1] == 1 && reel[2] == 1) {
            print(text_phone);
            break;
        }
    } while (credits != 0);

    print(text_lost);
    return 1;
}
