/*
 * plasma.c - the screen saver of 29A#1, a colour plasma by "Again, the KRazy KReator".
 *
 * Original: a .COM program written in assembler, 0xA0B bytes at 0xF95 before the end of
 * 29ADATA1.DAT; the viewer copies it to 29ADATA4.DAT and executes it.  A signature inside
 * ("Virus:[LSD]") says that the effect was cut out of a virus.  Only the effect is left:
 * the program begins with 82 NOPs and uses no file, disk or memory resident service.
 *
 * The file is wrapped twice, and none of that is reconstructed here:
 *  - outside, Protect! EXE/COM v5.5 (unregistered) by Jeremy Lilley.  One XOR/SUB loop decrypts the
 *    next stage; that one replaces INT 0, 1 and 3 by its own handlers, masks timer and
 *    keyboard, decrypts itself with one INT 3 per byte, runs for a while with the trap flag
 *    set (all this disturbs debuggers), decrypts the program, checks its checksum
 *    by divisions that are meant to fault when it is wrong, restores vectors and
 *    interrupt mask and jumps to 0100;
 *  - inside, PKLITE.
 *
 * Addresses in comments are those of the unpacked program (analysis/embedded/1_saver_unpacked.com).
 */
#include "dos_compat.h"

#include "plasma_tables.inc"

#define COLS    80                          /* "pixels" of 4 x 8 */
#define ROWS    50

static s8 speed[4] = { 2, 1, 3, 4 };        /* 0551 */
static u8 phase[4];                         /* 06d6 */

/*
 * UNCERTAIN: the original reads the byte DS:0F9F, behind the end of the program, where it probably
 * meant the last pixel in ES.  Its value depends on what DOS left in memory; it only
 * influences how the speeds change.
 */
static u8 stray_byte;

/* 0152  Mode 13h with 80 x 50 cells: all planes are written at once, 8 lines per row. */
static void set_video_mode(void)
{
    union REGS r;
    int i;

    r.x.ax = 0x0013;
    int86(0x10, &r, &r);
    /* the original disables interrupts here and never enables them again */
    outport(0x3C4, 0x0604);                 /* chain-4 off */
    outport(0x3C4, 0x0F02);                 /* all planes */
    outport(0x3D4, 0x0014);
    outport(0x3D4, 0xE317);                 /* byte addressing */
    outportb(0x3D4, 0x09);
    outportb(0x3D5, (u8)((inportb(0x3D5) & 0xE0) + 7));

    outportb(0x3C8, 0x80);                  /* colours 128..255 */
    for (i = 0; i < 128 * 3; i++)
        outportb(0x3C9, palette[i]);
}

/* 0195-0234 */
static void draw_frame(void)
{
    static u16 frame;                       /* BP */
    int offset = 0;
    u8 a, b, c, d, n, pixel;
    int row, col, plane;

    while (!(inportb(0x3DA) & 8))
        ;
    while (inportb(0x3DA) & 8)
        ;

    a = b = 0;
    c = phase[2];
    d = phase[3];
    for (row = 0; row < ROWS; row++) {
        a = phase[0];
        b = phase[1];
        for (col = 0; col < COLS; col++) {
            pixel = (u8)((frame + wave[a] + wave[b] + wave[c] + wave[d]) | 0x80);
            for (plane = 0; plane < 4; plane++)     /* the VGA writes to all four at once */
                dos_vga_plane(plane)[offset] = pixel;
            offset++;
            a += 1;
            b += 3;
        }
        c += 2;
        d += 1;
    }
    frame--;

    /* a pseudo-random choice: one of the four speeds goes up or down by one */
    n = (u8)((frame & 0xFF) ^ (frame >> 8) ^ stray_byte ^ c ^ a);
    n = (u8)(n + d + b);
    if (n & 8) {
        if (speed[n & 3] >= -3)
            speed[n & 3]--;
    } else {
        if (speed[n & 3] <= 3)
            speed[n & 3]++;
    }

    phase[0] = (u8)(phase[0] + speed[0]);
    phase[1] = (u8)(phase[1] - speed[1]);
    phase[2] = (u8)(phase[2] + speed[2]);
    phase[3] = (u8)(phase[3] - speed[3]);
}

int main(void)
{
    union REGS r;
    int i;

    set_video_mode();
    do {
        draw_frame();
        r.h.ah = 0x01;                      /* a key? */
        int86(0x16, &r, &r);
    } while (r.x.flags & 0x40);             /* ZF set: none */
    r.h.ah = 0x00;
    int86(0x16, &r, &r);

    r.x.ax = 0x0003;
    int86(0x10, &r, &r);
    for (i = 0; i < 79; i++) {              /* 0381, INT 21h/09h: an empty line of text */
        r.h.ah = 0x02;
        r.h.dl = (u8)(i < 76 ? ' ' : i == 76 ? '\r' : '\n');
        int86(0x21, &r, &r);
    }
    return 0;
}
