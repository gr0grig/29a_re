/*
 * cosmos.c - "Cosmos" by Spanska, the screen saver of 29A#2 (a star field in mode 13h).
 *
 * Original: a .COM program written in assembler, 301 bytes at offset 16472 of 29ADATA3.DAT
 * (encrypted there); the viewer extracts it to 29ADATA4.DAT and executes it.
 */
#include "dos_compat.h"

#define STARS       512
#define LOWER_HALF  0x7F00                  /* the second copy of the field, 101.6 rows below */

typedef struct {                            /* 3 bytes each, right behind the program */
    u16 position;                           /* twice the offset in video memory */
    u8  speed;                              /* 1..8, also the colour */
} Star;

static Star star[STARS];                    /* 022d */
static u16  seed = 0x00AF;                  /* 022b */

static const char top_text[]    = "  To 29A and their second issue   ";
static const char bottom_text[] = "this little Cosmos.  (Spanska 97)";

/* 0121, 01de */
static void print_at(u8 row, u8 col, const char *text)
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
        r.h.bl = 0x20;                      /* the stars use the low 4 bits only */
        int86(0x10, &r, &r);
    }
}

/* 0105  Colours 1..8: greys, the faster the brighter. */
static void set_palette(void)
{
    int i, grey = 0x17;

    outportb(0x3C8, 1);
    for (i = 0; i < 8; i++, grey += 5) {
        outportb(0x3C9, (u8)grey);
        outportb(0x3C9, (u8)grey);
        outportb(0x3C9, (u8)grey);
    }
}

/*
 * 013d  The fewer stars of a kind, the faster they are.  (Only the first limit is exclusive: the
 * original decrements the speed between CMP and JA, which changes the zero flag.)
 */
static void create_stars(void)
{
    int i, left;

    for (i = 0; i < STARS; i++) {
        left = STARS - i;
        seed = (u16)((u32)seed * 0x8405UL + 1);
        star[i].position = seed;
        star[i].speed = (u8)(left > 500 ? 8 : left >= 490 ? 7 : left >= 470 ? 6 : left >= 430 ? 5
                           : left >= 380 ? 4 : left >= 300 ? 3 : left >= 150 ? 2 : 1);
    }
}

/* 0199  Erases a star in both halves and draws it `speed` half pixels further. */
static void move_star(Star *s)
{
    u8 far *old_pixel = (u8 far *)MK_FP(0xA000, s->position >> 1);
    u8 far *new_pixel;
    u8 upper, lower;

    s->position = (u16)(s->position + s->speed);
    new_pixel = (u8 far *)MK_FP(0xA000, s->position >> 1);

    upper = (u8)(old_pixel[0] & 0x0F);
    lower = (u8)(old_pixel[LOWER_HALF] & 0x0F);
    old_pixel[0] ^= upper;
    old_pixel[LOWER_HALF] ^= lower;
    new_pixel[0] |= s->speed;
    new_pixel[LOWER_HALF] |= s->speed;
}

int main(void)
{
    union REGS r;
    int i;

    r.x.ax = 0x0013;
    int86(0x10, &r, &r);
    set_palette();
    print_at(0, 3, top_text);
    print_at(24, 3, bottom_text);
    create_stars();

    for (;;) {
        /* once per frame; the original only waits for the start of the retrace and relies on
         * being slower than that */
        while (inportb(0x3DA) & 8)
            ;
        while (!(inportb(0x3DA) & 8))
            ;
        for (i = 0; i < STARS; i++)
            move_star(&star[i]);
        r.h.ah = 0x01;                      /* a key?  (it stays in the buffer) */
        int86(0x16, &r, &r);
        if (!(r.x.flags & 0x40))            /* ZF clear */
            break;
    }

    r.x.ax = 0x0003;
    int86(0x10, &r, &r);
    return 0;
}
