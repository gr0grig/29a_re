/*
 * mouse.c - screen refresh with a pixel-exact mouse pointer in text mode.
 *
 * Everything is drawn into a virtual screen.  refresh_screen() copies it out
 * and replaces the 3x3 cells under the pointer by the characters 0x90..0x98
 * of the graphics font, whose bitmaps are rebuilt each time from the glyphs
 * they cover plus the pointer shape.
 */
#include <string.h>
#include "viewer.h"

#define CELLS       3
#define SCREEN_SIZE 4000
#define SHAPE_ROWS  32
#define MOUSE_MAX_X 618
#define MOUSE_MAX_Y 362

int mouse_x = 320, mouse_y = 200, mouse_buttons;
u8  mouse_active, mouse_present;

static u8 screen_copy[SCREEN_SIZE];     /* DS:7874 */
static u8 anim_phase;                   /* DS:74b8 */

/* DS:73ee */
static const u8 cursor_char[CELLS * CELLS] = {
    0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98
};

/* DS:73f8 - three 16x32 pointer shapes, an arrow with "29A" pulsing below */
static const u16 cursor_shape[3][SHAPE_ROWS] = {
    { 0x7800, 0x7F00, 0x7FE0, 0x3FFC, 0x3FE0, 0x3FE0, 0x1CF0, 0x183C,
      0x001F, 0x3E07, 0x4100, 0x0100, 0x7E00, 0x8000, 0x8000, 0x3C00,
      0x0000, 0x0FE0, 0x1010, 0x1010, 0x0FD0, 0x0010, 0x0010, 0x07C0,
      0x0000, 0x00FC, 0x0102, 0x0102, 0x01FE, 0x0102, 0x0102, 0x0000 },
    { 0x7800, 0x7F00, 0x7FE0, 0x3FFC, 0x3FE0, 0x3FE0, 0x1CF0, 0x183C,
      0x001F, 0x7E07, 0xE700, 0x0700, 0x7E00, 0xE000, 0xE000, 0x3F00,
      0x0000, 0x0FE0, 0x1C70, 0x1C70, 0x0FF0, 0x0070, 0x0070, 0x0FE0,
      0x0000, 0x01FC, 0x038E, 0x038E, 0x03FE, 0x038E, 0x038E, 0x0000 },
    { 0x7800, 0x7F00, 0x7FE0, 0x3FFC, 0x3FE0, 0x3FE0, 0x1CF0, 0x183C,
      0x001F, 0xFF07, 0xE780, 0x0780, 0x7F00, 0xF000, 0xE000, 0x7F80,
      0x0000, 0x1FF0, 0x3C70, 0x3C78, 0x1FF8, 0x0078, 0x00F0, 0x0FE0,
      0x0000, 0x03FC, 0x07CE, 0x078F, 0x07FF, 0x078F, 0x078F, 0x0000 }
};

/* DS:74ba */
static const u8 anim_sequence[5] = { 0, 1, 2, 1, 0 };

/* part of 1000:3093 */
void mouse_init(void)
{
    union REGS r;

    mouse_present = 0;
    if (getvect(0x33) == 0)
        return;
    r.x.ax = 0;
    int86(0x33, &r, &r);
    if (r.x.ax == 0)
        return;
    r.x.ax = 0x0B;                      /* clear the motion counters */
    int86(0x33, &r, &r);
    mouse_present = 1;
}

/* 1000:2409 */
static int cursor_pixel(int y, int x)
{
    if (x < 0 || y < 0 || x > 15 || y > SHAPE_ROWS - 1)
        return 0;
    return (cursor_shape[anim_phase][y] >> (15 - x)) & 1;
}

static void read_mouse(void)
{
    static int last_x = -1, last_y = -1;
    int x, y;

    /* The original adds the motion counters of the driver (INT 33h/0Bh); here the pointer follows
     * the one of Windows. */
    dos_mouse_pixel(&x, &y, &mouse_buttons);
    mouse_active = last_x >= 0 && (x != last_x || y != last_y);
    if (mouse_active) {
        mouse_x = x;
        mouse_y = y;
    }
    last_x = x;
    last_y = y;
    if (mouse_buttons)
        mouse_active = 1;
    if (mouse_x < 5)
        mouse_x = 5;
    if (mouse_y < 5)
        mouse_y = 5;
    if (mouse_x > MOUSE_MAX_X)
        mouse_x = MOUSE_MAX_X;
    if (mouse_y > MOUSE_MAX_Y)
        mouse_y = MOUSE_MAX_Y;
}

/* 1000:246c */
void refresh_screen(void)
{
    int row, col, x, y, cell;
    u8 *glyph;

    disable();                          /* the window must not show a half changed font */
    memcpy(screen_copy, MK_FP(screen_seg, 0), SCREEN_SIZE);
    if (mouse_present) {
        read_mouse();
        anim_phase = anim_sequence[((u8)bios_ticks() >> 1) % 5];
        for (row = 0; row < CELLS; row++)
            for (col = 0; col < CELLS; col++) {
                cell = ((mouse_x >> 3) + col) * 2 + ((mouse_y >> 4) + row) * 160;
                glyph = font_graphics
                        + cursor_char[row * CELLS + col] * FONT_HEIGHT;
                memmove(glyph, font_ptr[(screen_copy[cell + 1] >> 3) & 1]
                               + screen_copy[cell] * FONT_HEIGHT, FONT_HEIGHT);
                screen_copy[cell] = cursor_char[row * CELLS + col];
                screen_copy[cell + 1] |= 8;
                for (y = 0; y < FONT_HEIGHT; y++)
                    for (x = 0; x < 8; x++)
                        if (cursor_pixel(row * 16 + y - (mouse_y & 15),
                                         col * 8 + x - (mouse_x & 7)))
                            glyph[y] |= 0x80 >> x;
            }
        load_font(1, FONT_HEIGHT, font_ptr[1]);
    }
    memcpy(MK_FP(real_screen_seg, 0), screen_copy, SCREEN_SIZE);
    enable();
    dos_idle();
}
