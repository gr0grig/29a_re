/*
 * intro.c - 29ADATA1.DAT, the intro of 29A issue 1.
 *
 * A 32-bit DOS program (Watcom C, PMODE/W extender, MIDAS sound).  A 320x240
 * picture is rotated and zoomed over the whole mode 13h screen while the XM
 * module 29adata3.dat plays; any key ends it.  The original has no frame timing:
 * its picture turns as fast as the CPU can draw.
 */
#include <math.h>
#include "dos_compat.h"
#include "intro_midas.h"
#include "data/intro_image.inc"         /* intro_texture, intro_palette */

#define SCREEN_W    320
#define SCREEN_H    200
#define TEX_W       320
#define TEX_MASK    0xFFFF              /* wraps inside 204.8 texture lines */
#define ANGLES      256
#define SCREEN      screen

static const char *music_file = "29adata3.dat";         /* 00040d00 */

static u8 *screen;                      /* video memory, 000a0000 in the flat address space */
static s16 cos_table[ANGLES];           /* 000440e0: 8.8 fixed point */
static s16 sin_table[ANGLES];           /* 000442e0 */
static const u8 *palette;               /* 000444e4 */
static const u8 *texture;               /* 000444e8 */
static gmpModule *music;                /* 000444ec */

/* 00010010 */
static void init_tables(void)
{
    s16 i;

    for (i = 0; i < ANGLES; i++) {
        cos_table[i] = (s16)(cos(i * 3.14159265358979323846 / 128) * 256.0);
        sin_table[i] = (s16)(sin(i * 3.14159265358979323846 / 128) * 256.0);
    }
}

/*
 * 00010084 - one frame.  The screen is drawn column by column; (row, col) is
 * the 24.8 texture position.  The steps along both cosine terms are doubled but
 * the start offsets are not, so the picture is also stretched and moves around
 * while it turns.
 */
static void draw_rotozoom(u8 angle)
{
    int c = cos_table[angle], s = sin_table[angle];
    int row_x = -(SCREEN_W / 2) * s;    /* contribution of the screen x */
    int col_x = -(SCREEN_W / 2) * c;
    int row_y, col_y;                   /* contribution of the screen y */
    s16 x, y;

    for (x = 0; x < SCREEN_W; x++) {
        col_y = -(SCREEN_H / 2) * s;
        row_y = -(SCREEN_H / 2) * c;
        for (y = 0; y < SCREEN_H; y++) {
            SCREEN[y * SCREEN_W + x] =
                texture[(((row_y - row_x) >> 8) * TEX_W
                         + (s16)((col_y + col_x) >> 8)) & TEX_MASK];
            row_y += 2 * c;
            col_y += s;
        }
        row_x += s;
        col_x += 2 * c;
    }
}

static void set_video_mode(u16 mode)
{
    union REGS r;

    r.x.ax = mode;
    int86(0x10, &r, &r);
}

static int key_pressed(void)            /* kbhit() */
{
    union REGS r;

    r.h.ah = 0x01;
    int86(0x16, &r, &r);
    return !(r.x.flags & 0x40);
}

/* 000101bc */
int main(void)
{
    u8 angle = 0;           /* not initialised (BL) in the original */
    int i, go;

    texture = intro_texture;
    screen = (u8 *)MK_FP(0xA000, 0);

    midasSetDefaults();
    midasDetectSoundCard();
    if (midasSDNumber == MIDAS_SD_NONE || midasSDNumber == MIDAS_SD_NO_SETUP)
        go = 1;
    else
        go = midasConfig();             /* lets the user change the settings */
    if (!go)
        return 0;

    midasInit();
    gmpLoadXM(music_file, 1, 0, &music);        /* result is not checked */
    midasPlayModule(music, 0);

    palette = intro_palette;
    init_tables();
    set_video_mode(0x13);
    outportb(0x3C8, 0);
    for (i = 0; i < 768; i++)
        outportb(0x3C9, palette[i]);

    while (!key_pressed()) {
        dos_wait_retrace(2);            /* 35 frames per second; no limit in the original */
        draw_rotozoom(angle);
        angle += 2;
    }

    midasStopModule(music);
    gmpFreeModule(music);
    midasClose();
    set_video_mode(3);                  /* the key is left in the buffer */
    return 0;
}
