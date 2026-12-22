/*
 * elvira.c - the screen effect of the virus Elvira.4250, shown by "Run Payload" (key G) of the 29A#2
 * viewer.  Original: a .COM program of 585 bytes at offset 2784 of 29ADATA3.DAT (encrypted there).
 *
 * One of three little poems (English, French, Spanish; the clock decides) is printed invisibly in mode 13h, its
 * points are collected and then fly away from the viewer again and again, tilted into the depth.
 */
#include "dos_compat.h"

#define POINTS  0x27D8                      /* 40 rows of 256 points, less the first 40 */
#define CENTER  0x2620                      /* column 160 of row 30 */

typedef struct {
    u8  x;                                  /* signed */
    u8  pixel;
    u16 depth;
} Point;

static const char poem[3][4][24] = {        /* 0233, 028f, 02eb */
#include "elvira_text.inc"
};
static Point point[POINTS];                 /* 4 KB behind the program */

/* 0112 */
static void print_poem(void)
{
    union REGS r;
    int which, line, i;

    r.h.ah = 0x2C;
    int86(0x21, &r, &r);
    which = r.h.dl < 0x21 ? 2 : r.h.dl < 0x42 ? 1 : 0;
    for (line = 0; line < 4; line++) {
        r.h.ah = 0x02;
        r.h.bh = 0;
        r.h.dl = 0;
        r.h.dh = (u8)(line == 0 ? 0 : line + 1);    /* the title is followed by an empty line */
        int86(0x10, &r, &r);
        for (i = 0; i < 23; i++) {
            r.h.ah = 0x0E;
            r.h.al = (u8)poem[which][line][i];
            r.h.bh = 0;
            r.h.bl = 1;
            int86(0x10, &r, &r);
        }
    }
}

/* 0150 */
static void collect_points(void)
{
    const u8 far *src = (const u8 far *)MK_FP(0xA000, 0);
    Point *p = point;
    int left, n = 0;

    for (left = POINTS; left > 0; left--, p++) {
        if ((++n & 0xFF) == 0)
            src += 64;                      /* sic: one point early */
        p->x = (u8)(0x80 - left);
        p->pixel = *src++;
        p->depth = (u16)((left >> 8 << 2 & 0xFF) + 1);
    }
}

/* 0186  Points without colour are drawn too, in black: that erases the previous picture. */
static void draw_frame(void)
{
    u8 far *vga = (u8 far *)MK_FP(0xA000, 0);
    Point *p;
    u16 depth, at;
    int x, y, i;
    u8 color;

    for (p = point; p < point + POINTS; p++) {
        depth = p->depth;
        p->depth = (u16)((depth >= 0x120 ? depth - 200 : depth) + 1);

        x = (p->x < 0x80 ? p->x << 8 : (0x100 - p->x) << 8) / depth;
        y = 0x3C00 / depth;
        if (y > 170 || x > 156)
            continue;
        at = (u16)(y * 320 + (p->x < 0x80 ? x : -x) + CENTER);
        color = (u8)(p->pixel ? 0x24 - (depth >> 4) : 0);

        /* the nearer (lower), the bigger: 1x1, 2x1 or 3x2 */
        if (at < 100 * 320) {
            vga[at] = color;
        } else if (at < 151 * 320) {
            vga[at] = vga[at + 1] = color;
        } else {
            for (i = 0; i < 3; i++)
                vga[(u16)(at + i)] = vga[(u16)(at + 320 + i)] = color;
        }
    }
}

/* 0100 */
int main(void)
{
    union REGS r;
    int i;

    r.x.ax = 0x0013;
    int86(0x10, &r, &r);
    outportb(0x3C8, 0);                     /* colours 0 and 1 black */
    for (i = 0; i < 6; i++)
        outportb(0x3C9, 0);
    print_poem();
    collect_points();
    do {
        dos_wait_retrace(2);                /* no limit in the original */
        draw_frame();
        r.h.ah = 0x01;
        int86(0x16, &r, &r);
    } while (r.x.flags & 0x40);             /* ZF: no key */
    r.x.ax = 0x0003;
    int86(0x10, &r, &r);
    return 0;
}
