/* main.c - 29A issue #5 intro: a radar screen.
 *
 * A sweeping line, columns of falling hex digits, a scroller with the names of the group and a
 * rotating green tunnel, all added on top of a decaying (motion blurred) 400x300 frame buffer.
 * Each time the line passes the lower right quadrant, the "29a" blip lights up and the sound
 * module, which holds a single sample "Ping.wav", is restarted.  ESC (handled inside TinyPTC) quits. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tinyptc.h"
#include "gfx.h"
#include "music.h"
#include "data.h"

#define SCREEN_W      400
#define SCREEN_H      300
#define CENTER_X      200
#define CENTER_Y      150
#define SWEEP_RADIUS  140
#define HEX_COLS      20
#define HEX_ROWS      37
#define HEX_COUNT     (HEX_COLS * HEX_ROWS)

static u32  g_frame[SCREEN_W * SCREEN_H];       /* 004c6a44 */
static int *g_polar;                            /* 0053bd44: written once, never read */
static int  g_noise[SCREEN_W * SCREEN_H];       /* 0053bd48: written once, never read */

/* 00426c0c */
static const char g_scroll_text[] =
    "                 "
    "benny                 " "bumblebee             " "darkman               "
    "griyo                 " "lord julus            " "mandragore            "
    "mental driller        " "prizzy                " "super                 "
    "tcp                   " "virusbuster           " "29A issue 5                                 ";

/* 004025b0: polar table around (160,100), the centre of a 320x200 mode; a leftover of an
 * older version.  It also leaves the angles in the frame buffer, which gives the first frames
 * a faint blue pattern. */
static void init_polar_table(void)
{
    int x, y, angle;

    for (x = 0; x < SCREEN_W; x++) {
        for (y = 0; y < SCREEN_H; y++) {
            angle = abs((int)(atan2(y - 100, x - 160) * (256.0 / (2 * 3.141592))));
            g_polar[y * SCREEN_W + x] = (int)sqrt((double)(x * x + y * y)) + angle * 256;
            g_frame[y * SCREEN_W + x] = angle;
        }
    }
}

/* 00402660: DDA line, end point excluded; vertical lines are not drawn */
static void draw_line(int x0, int y0, int x1, int y1, u32 color)
{
    int steps = abs(x1 - x0);
    float dx, dy;
    double x = x0, y = y0;

    if (abs(y1 - y0) >= steps)
        steps = abs(y1 - y0);
    dx = ((float)x1 - (float)x0) / steps;
    dy = (float)((y1 - (float)y0) / steps);

    if (x1 < x0) {
        for (; x > x1; x += dx, y += dy)
            g_frame[(int)y * SCREEN_W + (int)x] = color;
    } else {
        for (; x < x1; x += dx, y += dy)
            g_frame[(int)y * SCREEN_W + (int)x] = color;
    }
}

/* 00402110; the PE entry point (00402780) is a jump here, no C runtime start-up is linked */
int main(void)
{
    u8      hex_bytes[HEX_COUNT];
    char    text[256];
    u32    *blip_pixels;
    u8     *gray_font;
    Sprite *blip;
    Tunnel *tunnel;
    Font   *font_big, *font_hex, *font_gray;
    float   time = 0.0f;
    int     tunnel_shift = 0, song_started = 0, scroll_x = 0, frame = 0;
    int     i, col, row, x, line_x, line_y;
    double  angle;

    Music_Load(g_song_xm, SONG_SIZE);

    blip_pixels = (u32 *)malloc(BLIP_SIZE * BLIP_SIZE * sizeof *blip_pixels);
    for (i = 0; i < BLIP_SIZE * BLIP_SIZE; i++) {
        u32 r = g_blip_rgb[i * 3], g = g_blip_rgb[i * 3 + 1];
        blip_pixels[i] = (r << 24) | (r << 16) | (g << 8) | g;      /* alpha = red, blue = green */
    }
    blip = Sprite_Create(blip_pixels, BLIP_SIZE, BLIP_SIZE, SCREEN_W, SCREEN_H);

    g_polar = (int *)malloc(SCREEN_W * SCREEN_H * sizeof *g_polar);
    if (g_polar == NULL) {
        printf("No hay memoria");
        exit(-1);
    }
    init_polar_table();

    tunnel = Tunnel_Create(g_tunnel_rgb, SCREEN_W, SCREEN_H);

    /* white variant of the green hex font, for the blip caption */
    gray_font = (u8 *)malloc(0x1000);
    for (i = 0; i < 16 * HEX_GLYPH_SIZE * HEX_GLYPH_SIZE; i++)
        gray_font[i * 3] = gray_font[i * 3 + 1] = gray_font[i * 3 + 2] = g_font_hex_rgb[i * 3 + 1];

    font_big  = Font_Create(g_font_big_rgb, BIG_GLYPH_SIZE, BIG_GLYPH_SIZE,
                            "Aabcdefghijklmnopqrstuvwxyz0123456789", SCREEN_W, SCREEN_H, 33);
    font_hex  = Font_Create(g_font_hex_rgb, HEX_GLYPH_SIZE, HEX_GLYPH_SIZE,
                            "0123456789abcdef", SCREEN_W, SCREEN_H, 8);
    font_gray = Font_Create(gray_font, HEX_GLYPH_SIZE, HEX_GLYPH_SIZE,
                            "0123456789abcdef", SCREEN_W, SCREEN_H, 8);

    if (!ptc_open("test", SCREEN_W, SCREEN_H)) {
        printf("Could not set videomode (%dx%d).\n", SCREEN_W, SCREEN_H);
        return 1;
    }

    Font_SetTarget(font_big, g_frame);
    Font_SetTarget(font_hex, g_frame);
    Font_SetTarget(font_gray, g_frame);
    Sprite_SetTarget(blip, g_frame);

    for (i = 0; i < SCREEN_W * SCREEN_H; i += 2)
        g_noise[i] = g_noise[i + 1] = (rand() % 128) << 8;
    for (col = 0; col < HEX_COLS; col++)
        for (row = 0; row < HEX_ROWS; row++)
            hex_bytes[row * HEX_COLS + col] = (u8)rand();

    for (;;) {
        /* radar line, one turn every 256 frames */
        angle  = time * (2 * 3.141593 / 256);
        line_y = CENTER_Y - (int)(cos(angle) * -SWEEP_RADIUS);
        line_x = CENTER_X - (int)(sin(angle) * -SWEEP_RADIUS);
        draw_line(CENTER_X, CENTER_Y, line_x, line_y, 0xffffff);

        /* The wrap test is unsigned and uses 32 pixels per character, one less than the
         * spacing of the font. */
        scroll_x -= 4;
        Font_DrawText(font_big, g_scroll_text, scroll_x, 0);
        if ((u32)scroll_x < (u32)(-(int)strlen(g_scroll_text) * 32))
            scroll_x = 0;

        /* scrolling hex dump */
        for (col = 0; col < HEX_COLS; col++) {
            x = (int)(col * 8 * 2.5);
            for (row = 0; row < HEX_ROWS; row++) {
                sprintf(text, "%02x", hex_bytes[(frame + col + row * HEX_COLS) % HEX_COUNT]);
                Font_DrawText(font_hex, text, x, row * 8);
            }
        }
        frame++;

        if (abs(((int)time & 0xff) - 80) < 40) {
            Font_DrawText(font_gray, "29a", 278, 201);      /* twice, for more brightness */
            Font_DrawText(font_gray, "29a", 278, 201);
            Sprite_Draw(blip, 259, 170);
            if (!song_started) {
                Music_Play();
                song_started = 1;
            }
        } else {
            song_started = 0;
        }

        ptc_update(g_frame);

        /* fade to half, then add the tunnel for the next frame */
        for (i = 0; i < SCREEN_W * SCREEN_H; i++)
            g_frame[i] = (g_frame[i] >> 1) & 0x7f7f7f7f;
        Tunnel_Draw(tunnel, g_frame, tunnel_shift);

        time += 1.0f;
        tunnel_shift = (tunnel_shift + 1) & 0xff;
    }
}
