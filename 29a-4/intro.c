/*
 * 29A issue #4 - intros INTRO1.COM and INTRO2.COM, 16-bit DOS, mode 13h.
 * The originals are hand-written assembler (COM, 386 instructions); this is a C
 * rendering for a 16-bit compiler, small or tiny model.  SHA-1:
 *   INTRO1.COM 45b3d46eb517b398221a16fbc9d4d3448718a52b
 *   INTRO2.COM 12519f8d03f04955ffc68d29e01af34dbcc469b3
 *
 * The picture 29A-4.RAW (320x200, 8 bit, colour 0 = transparent) is written on
 * the screen by "lightning": the upper 70 lines from left to right, then the
 * rest.  Bolts run from picture pixels in the current column to random points
 * of the screen border, and the whole screen is blurred like fire.
 *
 * The programs differ in the palette and in the bolts only: jagged ones in
 * INTRO1, straight ones that fade out in INTRO2.  intro1.c / intro2.c select.
 */
#include <string.h>
#include "../common/dos_compat.h"

#ifndef INTRO_VARIANT
#define INTRO_VARIANT 1
#endif

#if INTRO_VARIANT == 1
#include "intro1_palette.inc"           /* 0623 */
#else
#include "intro2_palette.inc"
#endif

#define WIDTH         320
#define HEIGHT        200
#define UPPER_LINES   70                /* part drawn in the first phase        */
#define LOWER_COPY    90                /* lines copied whole in the second one */
#define BOLT_COLOR    0xfe
#define FADE          14                /* taken off every pixel in a frame     */

typedef struct Point { u16 x, y; } Point;

static u16   column = 1;                /* 023b / 0246: columns shown so far    */
static u8    lower_phase = 0;           /* 023d / 0248                          */
static u16   random_a = 0x0012;         /* 05db                                 */
static u16   random_b = 0x0034;         /* 05dd                                 */
static u16   point_count;               /* 0923                                 */
static Point points[HEIGHT * 2 + WIDTH * 2 + 4];        /* 0925 */

static u8 image_memory[0x10000], buffer_memory[0x10000];
static u8 far *image;                   /* segment DS + 1000h */
static u8 far *buffer;                  /* segment DS + 2000h */
static u8 far *vga;                     /* segment A000h      */

/* 05df: generator stirred by the running timer counter */
static u16 random16(void)
{
    u16 old_a = random_a, r = random_b ^ old_a;
    u8  low;

    random_b ^= old_a;
    low = (u8)(inportb(0x40) ^ (old_a >> 8));
    r = (u16)((u16)(u8)((r >> 8) - low) << 8 | low);
    random_a -= r;
    return r;
}

/* 05f9: DOS open/read/close; a missing file is ignored */
static void load_image(void)
{
    static char name[] = "29A-4.RAW";
    union REGS r;
    struct SREGS s;
    u16 handle;

    r.x.ax = 0x3d00;
    s.ds = FP_SEG((void far *)name);
    r.x.dx = FP_OFF((void far *)name);
    int86x(0x21, &r, &r, &s);
    if (r.x.cflag)
        return;
    handle = r.x.ax;
    r.h.ah = 0x3f;
    r.x.bx = handle;
    r.x.cx = (u16)(WIDTH * (u32)HEIGHT);
    s.ds = FP_SEG(image);
    r.x.dx = FP_OFF(image);
    int86x(0x21, &r, &r, &s);
    r.h.ah = 0x3e;
    r.x.bx = handle;
    int86(0x21, &r, &r);
}

/* 04b2 */
static void wait_retrace(void)
{
    while (!(inportb(0x3da) & 8))
        ;
    while (inportb(0x3da) & 8)
        ;
}

/* 04c4 */
static void set_palette(const u8 *rgb)
{
    int i;
    for (i = 0; i < 256; i++) {
        outportb(0x3c8, i);
        outportb(0x3c9, *rgb++);
        outportb(0x3c9, *rgb++);
        outportb(0x3c9, *rgb++);
    }
}

static void add_point(u16 x, u16 y)
{
    points[point_count].x = x;
    points[point_count].y = y;
    point_count++;
}

/* 04d9: points on the four borders, 1 to 4 pixels apart */
static void make_border_points(void)
{
    u16 i;

    point_count = 0;
    for (i = 0; i < WIDTH; i += (random16() & 3) + 1)
        add_point(i, 0);
    for (i = 0; i < HEIGHT; i += (random16() & 3) + 1)
        add_point(WIDTH - 1, i);
    for (i = 0; i < WIDTH; i += (random16() & 3) + 1)
        add_point(i, HEIGHT - 1);
    for (i = 0; i < HEIGHT; i += (random16() & 3) + 1)
        add_point(0, i);
}

#if INTRO_VARIANT == 1

/*
 * 0240: Bresenham line from (x0, y0) to (x1, y1); every pixel is displaced by
 * +1 or -1 across the main direction.  The odd +1/+2 in the lengths and start
 * points are those of the original, which unrolls the eight octants.
 */
static void draw_bolt(u16 x0, u16 y0, u16 x1, u16 y1, u8 color, u8 fade)
{
    u16 w, h, p, err, n;
    s16 sx, sy;

    (void)fade;
    if (y0 == y1) {
        if (x1 >= (u16)(x0 - 1)) {
            sx = 1;
            n = x1 - x0 + 2;
            x0--;
        } else {
            sx = -1;
            n = x0 - x1;
        }
        for (p = y0 * WIDTH + x0; n > 0; n--) {
            buffer[p] = color;
            p += (random16() & 1) ? WIDTH : -WIDTH;
            p += sx;
        }
        return;
    }
    if (x0 == x1) {
        if (y0 < y1) {
            sy = WIDTH;
            n = y1 - y0 + 2;
            y0--;
        } else {
            sy = -WIDTH;
            n = y0 - y1 + 3;
            y0 += 2;
        }
        for (p = y0 * WIDTH + x0; n > 0; n--) {
            buffer[p] = color;
            p += (random16() & 1) ? 1 : -1;
            p += sy;
        }
        return;
    }
    if (y0 < y1) {
        sy = WIDTH;
        h = y1 - y0 + 1;
    } else {
        sy = -WIDTH;
        h = y0 - y1 + 2;
        y0++;
    }
    if (x1 < x0) {
        sx = -1;
        w = x0 - x1 + 2;
        x0++;
    } else {
        sx = 1;
        w = x1 - x0 + 2;
        x0--;
    }
    p = y0 * WIDTH + x0;
    if (w <= h) {
        for (n = w, err = h; n > 0; n--, p += sx, err += h) {
            for (;;) {
                buffer[p] = color;
                p += (random16() & 1) ? 1 : -1;
                p += sy;
                if (err < w)
                    break;
                err -= w;
            }
            err -= w;
        }
    } else {
        for (n = h, err = w; n > 0; n--, p += sy, err += w) {
            for (;;) {
                buffer[p] = color;
                p += (random16() & 1) ? WIDTH : -WIDTH;
                p += sx;
                if (err < h)
                    break;
                err -= h;
            }
            err -= h;
        }
    }
}

#else

/*
 * 024b: Bresenham line that loses `fade` of its colour with every pixel, and
 * once more with probability 1/4 at each minor step, and ends when it is dark.
 */
static void draw_bolt(u16 x0, u16 y0, u16 x1, u16 y1, u8 color, u8 fade)
{
    u16 w, h, p, err, n, along, across;
    s16 sx, sy;

    sx = x1 < x0 ? -1 : 1;
    w = (x1 < x0 ? x0 - x1 : x1 - x0) + 1;
    sy = y1 < y0 ? -WIDTH : WIDTH;
    h = (y1 < y0 ? y0 - y1 : y1 - y0) + 1;
    p = y0 * WIDTH + x0;

    if (y0 == y1 || x0 == x1) {
        for (n = y0 == y1 ? w : h; n > 0; n--) {
            buffer[p] = color;
            if (color < fade)
                return;
            color -= fade;
            p += y0 == y1 ? sx : sy;
        }
        return;
    }
    if (w <= h) {                       /* steep: sy on every pixel, sx now and then */
        along = h;
        across = w;
    } else {
        along = w;
        across = h;
    }
    for (n = across, err = along; n > 0; n--) {
        for (;;) {
            buffer[p] = color;
            if (color < fade)
                return;
            color -= fade;
            p += w <= h ? sy : sx;
            if (err < across)
                break;
            err -= across;
        }
        err -= across;
        if ((random16() & 3) == 0) {
            if (color <= fade)
                return;
            color -= fade;
        }
        p += w <= h ? sx : sy;
        err += along;
    }
}

#endif

/* 055c: blur, fade, clear the borders and show the picture */
static void blur_and_show(void)
{
    u16 i, sum;

    i = 0;
    do {
        /* the pixel itself takes the place of its lower left neighbour */
        sum = buffer[i] + buffer[(u16)(i + 1)] + buffer[(u16)(i - 1)]
            + buffer[(u16)(i - 320)] + buffer[(u16)(i + 320)]
            + buffer[(u16)(i - 319)] + buffer[(u16)(i - 321)] + buffer[(u16)(i + 321)];
        sum >>= 3;
        if (sum > FADE)
            sum -= FADE;
        buffer[i] = (u8)sum;
    } while (++i != 64000U);

    for (i = 0; i < 320; i++)
        buffer[i] = 0;
    /* sic: 0x500 dwords instead of 0x50; DI wraps, so besides the last line and
       the rest of the segment the first 3264 bytes are cleared too */
    memset(buffer + 63680U, 0, 0x10000UL - 63680U);
    memset(buffer, 0, 0x500 * 4 - (0x10000UL - 63680U));

    wait_retrace();
    for (i = 0; i < 64000U; i++)
        vga[i] = buffer[i];
}

/* copy picture pixels except colour 0 */
static void copy_opaque(u16 offset, u16 count)
{
    for (; count > 0; count--, offset++)
        if (image[offset] != 0)
            buffer[offset] = image[offset];
}

/* 012a-0190: picture as far as it is finished; FALSE when all is shown */
static int draw_picture(void)
{
    u16 y;

    if (!lower_phase) {
        for (y = 0; y < UPPER_LINES; y++)
            copy_opaque(y * WIDTH, column);
        if (++column != WIDTH)
            return 1;
        lower_phase ^= 1;
        column = 120;
    }
    copy_opaque(0, LOWER_COPY * WIDTH);
    for (y = LOWER_COPY; y < HEIGHT; y++)
        copy_opaque(y * WIDTH, column);
    return ++column != 200;
}

/* 01ea-022d */
static void draw_bolts(void)
{
    u16 y = lower_phase ? LOWER_COPY : 0;
    u16 end = lower_phase ? HEIGHT : UPPER_LINES;
    u16 i;

    while (++y != end) {
        if (image[y * WIDTH + column] == 0)
            continue;
        for (i = 0; i < point_count; i++)
            if ((random16() & 0x7f) == 0)
                draw_bolt(column, y, points[i].x, points[i].y, BOLT_COLOR,
                          (u8)(((lower_phase ^ 1) << 1) + 1));
    }
}

int main(void)
{
    union REGS r;
    u16 i;

    /* the original uses the memory 64 and 128 KB above its data segment */
    image = image_memory;
    buffer = buffer_memory;
    vga = MK_FP(0xa000, 0);

    load_image();
    r.x.ax = 0x13;
    int86(0x10, &r, &r);
    for (i = 0; i < 64000U; i++)
        buffer[i] = 0;
    set_palette(intro_palette);
    make_border_points();

    while (draw_picture()) {
        draw_bolts();
        blur_and_show();
        if (inportb(0x60) == 1)         /* Esc */
            break;
    }
    r.x.ax = 0;                         /* wait for a key */
    int86(0x16, &r, &r);
    r.x.ax = 3;
    int86(0x10, &r, &r);
    return 0;
}
