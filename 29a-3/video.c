/*
 * video.c - text mode output, fonts, palette and fades of the 29A#3 viewer.
 * 80x25 VGA text, two 256-character fonts at once: colour bit 3 selects font 1.
 */
#include <string.h>
#include "viewer.h"
#include "data/viewer_fonts.inc"    /* font_english, font_russian, ... */

u16 screen_seg = 0xB800;
u16 real_screen_seg;
u8  fade_mode = FADE_BLACK, fade_level;
const u8 *font_ptr[2];

u8 current_palette[17 * 3];         /* DS:700e; only the first 9 are filled */

/* DS:702a - "Color set #1..#4": colours 0..7 and the border, 0..255 scale */
const u8 color_sets[4][9 * 3] = {
    { 0x00,0x50,0x00, 0x00,0x00,0x00, 0xC0,0xC0,0xC0, 0xFF,0xFF,0xFF,
      0xE0,0xFF,0xD0, 0x80,0x80,0x80, 0x20,0x80,0x30, 0x00,0xDD,0xFF,
      0x00,0x00,0x00 },
    { 0x00,0x00,0x50, 0x00,0x00,0x00, 0xC0,0xC0,0xC0, 0xFF,0xFF,0xFF,
      0x90,0xE0,0xFF, 0x80,0x80,0x80, 0x80,0x80,0xFF, 0x00,0xDD,0xFF,
      0x00,0x00,0x00 },
    { 0x50,0x00,0x00, 0x00,0x00,0x00, 0xC0,0xC0,0xC0, 0xFF,0xFF,0xFF,
      0xFF,0xE0,0xD0, 0x80,0x80,0x80, 0xFF,0x00,0x00, 0x00,0xDD,0xFF,
      0x00,0x00,0x00 },
    { 0x50,0x50,0x00, 0x00,0x00,0x00, 0xC0,0xC0,0xC0, 0xFF,0xFF,0xFF,
      0xFF,0xFF,0xE0, 0x80,0x80,0x80, 0xE0,0xD0,0x50, 0x00,0xDD,0xFF,
      0x00,0x00,0x00 }
};

/* 1000:026c - address of the 1-based cell (x, y); also returns the mode size */
static u8 far *cell_address(int x, int y, int *cols, int *rows)
{
    *cols = *(u16 far *)MK_FP(0x40, 0x4A);
    *rows = *(u8 far *)MK_FP(0x40, 0x84) + 1;
    return (u8 far *)MK_FP(screen_seg, ((y - 1) * *cols + x - 1) * 2);
}

/*
 * 1000:0297 - n characters with one attribute, clipped at the right edge.
 * As in the original, cells left of column 1 do not consume characters.
 */
void put_chars(int x, int y, u8 attr, const char *s, int n)
{
    int cols, rows;
    u8 far *p = cell_address(x, y, &cols, &rows);

    if (y < 1 || y > rows)
        return;
    for (; n > 0; n--, x++) {
        if (x < 1)
            continue;
        if (x > cols)
            return;
        *p++ = (u8)*s++;
        *p++ = attr;
    }
}

void put_str(int x, int y, u8 attr, const char *s)
{
    put_chars(x, y, attr, s, (int)strlen(s));
}

/* 1000:02d4 - each '~' switches between attr and attr2 */
void put_str_tilde(int x, int y, u8 attr, u8 attr2, const char *s)
{
    int cols, rows, n = (int)strlen(s);
    u8 far *p = cell_address(x, y, &cols, &rows);
    u8 a = attr;

    if (y < 1 || y > rows)
        return;
    for (; n > 0; n--) {
        if (x >= 1) {
            if (x > cols)
                return;
            if (*s == '~') {
                s++;
                a ^= attr ^ attr2;
                continue;
            }
            *p++ = (u8)*s++;
            *p++ = a;
        }
        x++;
    }
}

/* 1000:031d - waits until a vertical retrace is in progress */
static void wait_retrace(void)
{
    while (!(inportb(0x3DA) & 8))
        ;
}

/* 1000:0326 - maps font plane 2 flat at A000 */
static void font_plane_on(void)
{
    outport(0x3C4, 0x0402);
    outport(0x3C4, 0x0704);
    outport(0x3CE, 0x0005);
    outport(0x3CE, 0x0406);
    outport(0x3CE, 0x0204);
}

/* 1000:0341 - back to text mode addressing */
static void font_plane_off(void)
{
    outport(0x3C4, 0x0302);
    outport(0x3C4, 0x0304);
    outport(0x3CE, 0x1005);
    outport(0x3CE, 0x0E06);
    outport(0x3CE, 0x0004);
}

/* 1000:035c */
void load_font(int slot, int height, const u8 *font)
{
    u8 far *vram;
    int c, y;

    font_ptr[slot] = font;
    font_plane_on();
    vram = (u8 far *)MK_FP(0xA000, slot * 0x4000);
    for (c = 0; c < 256; c++)
        for (y = 0; y < height; y++)
            vram[c * 32 + y] = *font++;
    font_plane_off();
}

/* 1000:03ca - 0..255 colour component -> DAC value for the current fade */
static u8 fade_component(u8 v)
{
    switch (fade_mode) {
    case FADE_WHITE:
        return (u8)(63 - (255 - v) * fade_level / 255);
    case FADE_FLAT:
        return (u8)(63 - fade_level);
    default:
        return (u8)(v * fade_level / 255);
    }
}

/*
 * 1000:03a0 - colours 0..7, then the same eight again as 8..15 (they only
 * select the other font) and the ninth entry as the border colour 16.
 */
void set_palette(void)
{
    int i;

    outportb(0x3C8, 0);
    for (i = 0; i < 8 * 3; i++)
        outportb(0x3C9, fade_component(current_palette[i]));
    for (i = 0; i < 9 * 3; i++)
        outportb(0x3C9, fade_component(current_palette[i]));
}

/* 1000:03fa - one level per 10 ms until fade_level reaches the target */
void fade_to(u8 level)
{
    do {
        if (fade_level < level)
            fade_level++;
        if (fade_level > level)
            fade_level--;
        timer_start(10);
        wait_retrace();
        set_palette();
        timer_wait();
        draw_status();
    } while (fade_level != level);
}

/* part of 1000:3093 - video mode, attribute controller and fonts */
void video_init(void)
{
    union REGS r;
    int i;

    set_video_mode(3);
    if (*(u16 far *)MK_FP(0x40, 0x85) != FONT_HEIGHT)
        fatal("error: VGA-compatible adapter required");
    r.x.ax = 0x0100;                    /* AL is not set by the original */
    r.x.cx = 0xFF00;                    /* hide the cursor */
    int86(0x10, &r, &r);
    r.x.ax = 0x1003;                    /* 16 background colours, no blink */
    r.x.bx = 0;
    int86(0x10, &r, &r);
    for (i = 0; i < 16; i++) {          /* attribute i -> DAC register i */
        r.x.ax = 0x1000;
        r.h.bl = r.h.bh = (u8)i;
        int86(0x10, &r, &r);
    }
    r.x.ax = 0x1001;                    /* border -> DAC register 16 */
    r.h.bh = 16;
    int86(0x10, &r, &r);
    r.x.ax = 0x1103;                    /* colour bit 3: font block 0 or 1 */
    r.x.bx = 4;
    int86(0x10, &r, &r);
    fade_level = 0;
    set_palette();
    load_font(0, FONT_HEIGHT, font_english);
    load_font(1, FONT_HEIGHT, font_graphics);
}
