/*
 * sucksexee.c - the screen effect of the virus SuckSexee by GriYo, shown by "Run Payload" (key G) of the
 * 29A#2 viewer.  Original: a .COM program of 190 bytes at offset 3369 of 29ADATA3.DAT (encrypted there).
 *
 * Two lines appear in green, letter by letter, each with a buzz of the speaker.
 */
#include "dos_compat.h"

/* 014e  Eight empty loops of FFFFh turns in the original, timer divisor FFFFh (18 Hz) */
static void buzz(void)
{
    dos_speaker(0xFFFF, 50);
}

/* 0107, 0116, 012b */
static void print_slowly(u8 row, u8 col, const char *text)
{
    union REGS r;

    for (; *text; text++, col++) {
        r.h.ah = 0x02;
        r.h.bh = 0;
        r.h.dh = row;
        r.h.dl = col;
        int86(0x10, &r, &r);
        r.h.ah = 0x09;
        r.h.al = (u8)*text;
        r.x.bx = 0x0002;
        r.x.cx = 1;
        int86(0x10, &r, &r);
        buzz();
    }
}

/* 0100 */
int main(void)
{
    union REGS r;

    r.x.ax = 0x0003;
    int86(0x10, &r, &r);
    print_slowly(11, 22, "<<< SuckSexee Automated Intruder >>>");
    print_slowly(12, 22, "Viral Implant Bio-Coded by GriYo/29A");
    r.h.ah = 0;
    int86(0x16, &r, &r);
    return 0;
}
