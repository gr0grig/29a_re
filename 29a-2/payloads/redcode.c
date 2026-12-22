/*
 * redcode.c - the screen effect of the virus RedCode by Wintermute, shown by "Run Payload" (key G) of the
 * 29A#2 viewer.  Original: a .COM program of 877 bytes at offset 6151 of 29ADATA3.DAT (encrypted there).
 *
 * A mock Core War: two programs run through a memory of 25 lines, one forwards in steps of four, one
 * backwards cell by cell.  Whoever steps on the home of the other decides the contest.
 */
#include "dos_compat.h"

#define LAST_X      0xF8
#define LAST_LINE   0x18

typedef struct { u8 x, line; } Cell;

static u8 far *vga;
static Cell target;                         /* 033c: next to home2 */
static Cell home1, runner1;                 /* 033e, 0340 */
static Cell home2, runner2;                 /* 0342, 0344 */

/* 02aa, 02b1 */
static void print_at(u8 row, u8 col, u8 color, const char *text)
{
    union REGS r;

    r.h.ah = 0x02;
    r.h.bh = 0;
    r.h.dh = row;
    r.h.dl = col;
    int86(0x10, &r, &r);
    while (*text) {
        r.h.ah = 0x0E;
        r.h.al = (u8)*text++;
        r.h.bh = 0;
        r.h.bl = color;
        int86(0x10, &r, &r);
    }
}

/* 02bd  A cell is one point wide and four high. */
static void draw_cell(Cell c, u8 color)
{
    u8 far *p = vga + (c.line * 5 + 11) * 320 + c.x + 31;
    int i;

    for (i = 0; i < 4; i++, p += 320)
        *p = color;
}

/* 0116-0170 */
static void draw_memory(void)
{
    u8 far *top = vga + 0x0C9E;             /* row 10, column 30 */
    int i, k;

    for (k = 0; k < 51; k++)
        for (i = 0; i < 125; i++) {
            top[(k + 1) / 2 * 1600 + i * 2] = top[(k + 1) / 2 * 1600 + i * 2 + 1] = 8;
            top[i * 320 + k * 5] = 8;
        }
    for (i = 0; i < 125; i++) {
        top[i * 2] = top[i * 2 + 1] = 15;
        top[40000L + i * 2] = top[40000L + i * 2 + 1] = 15;
        top[i * 320] = top[i * 320 + 250] = 15;
    }
    top[40000L + 250] = 15;
}

/* 0318-033a */
static void finish(u8 color, const char *text)
{
    union REGS r;

    print_at(7, 1, color, text);
    r.h.ah = 0;
    int86(0x16, &r, &r);
    r.x.ax = 0x0003;
    int86(0x10, &r, &r);
}

static int same(Cell a, Cell b)
{
    return a.x == b.x && a.line == b.line;
}

/* 02e8 */
static int contest_over(Cell c)
{
    if (same(c, home1))
        finish(2, "FEWSTER BANSSSSS GASSSSOOOOOOOO !!!");
    else if (same(c, home2) || same(c, target))
        finish(0x36, "BIIIIIIG BUTT GASSSOOOO... WINSSSSS !!!");
    else
        return 0;
    return 1;
}

static u8 clock_byte(void)                  /* low byte of the BIOS tick counter */
{
    dos_idle();
    return *(volatile u8 far *)MK_FP(0x40, 0x6C);
}

/* 0243, 021f */
static void step_forward(Cell *c, u8 by)
{
    c->x = (u8)(c->x + by);
    if (c->x > LAST_X) {
        c->x = (u8)(c->x - 0xFA);           /* sic: 0xF9 becomes 0xFF, beyond the border */
        if (++c->line > LAST_LINE)
            c->line = 0;
    }
}

/* 0100 */
int main(void)
{
    union REGS r;

    r.x.ax = 0x0013;
    int86(0x10, &r, &r);
    vga = (u8 far *)MK_FP(0xA000, 0);
    print_at(0, 9, 7, "Viral RedCode Implant");
    draw_memory();
    print_at(18, 8, 0x42, "Today's contest between");
    print_at(20, 2, 0x36, "Big Butt Gasso");
    print_at(20, 18, 0x42, "and");
    print_at(20, 23, 2, "Himmler Fewster");

    /* Meant to be random, but the segment prefix is the wrong one: bytes 0400 and 046C of the program
     * itself are read instead of the BIOS tick counter. */
    home1.x = 0x79;
    home1.line = 0x21 & 0x1F;
    runner1 = home1;
    draw_cell(home1, 9);

    do
        home2.x = clock_byte();
    while (home2.x > LAST_X || home2.x == home1.x);
    do
        home2.line = (u8)(clock_byte() & 0x1F);
    while (home2.line > LAST_LINE || home2.line == home1.line);
    runner2 = home2;
    draw_cell(home2, 10);
    target = home2;
    step_forward(&target, 1);
    draw_cell(target, 10);

    r.h.ah = 0x07;                          /* wait for a key */
    int86(0x21, &r, &r);

    for (;;) {
        step_forward(&runner1, 4);
        draw_cell(runner1, 0x36);
        if (contest_over(runner1))
            return 0;

        if (--runner2.x == 0xFF) {
            runner2.x = LAST_X;
            if (--runner2.line == 0xFF)
                runner2.line = LAST_LINE;
        }
        draw_cell(runner2, 2);
        if (contest_over(runner2))
            return 0;

        while (inportb(0x3DA) & 8)
            ;
        while (!(inportb(0x3DA) & 8))
            ;
    }
}
