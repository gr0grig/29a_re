/* gfx.c - additive sprites, bitmap font and tunnel of the 29A #5 intro. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"

/* The original does this with one MMX PADDUSB (followed by EMMS at the end of the loop). */
static u32 add_saturated(u32 a, u32 b)
{
    u32 out = 0, sum;
    int shift;

    for (shift = 0; shift < 32; shift += 8) {
        sum = ((a >> shift) & 0xff) + ((b >> shift) & 0xff);
        out |= (sum > 0xff ? 0xff : sum) << shift;
    }
    return out;
}

/* ---- Sprite ------------------------------------------------------------------------------- */

/* 00401f30 (constructor); 00401f60 and 00401f80 are the compiler-generated destructors */
Sprite *Sprite_Create(u32 *pixels, int width, int height, int screen_w, int screen_h)
{
    Sprite *s = (Sprite *)malloc(sizeof *s);

    if (s == NULL)
        return NULL;
    s->pixels   = pixels;
    s->width    = width;
    s->height   = height;
    s->screen_w = screen_w;
    s->screen_h = screen_h;
    return s;
}

/* 00402100 */
void Sprite_SetTarget(Sprite *s, u32 *target)
{
    s->target = target;
}

/* 004020a0 */
static void Sprite_DrawSpan(const Sprite *s, int dst, int src, int count)
{
    for (; count > 0; count--, dst++, src++)
        if (s->pixels[src] & 0xff000000)
            s->target[dst] = add_saturated(s->pixels[src], s->target[dst]);
}

/* 00401f90 */
void Sprite_Draw(Sprite *s, int x, int y)
{
    int cols = s->width, rows = s->height;
    int skip_x = 0, skip_y = 0;
    int left = x, top = y;
    int visible = 1;
    int dst, src;

    if (x < 0) {
        skip_x = -x;
        if (skip_x > s->width)
            visible = 0;
        else
            cols += x;
        left = 0;
    }
    if (x + cols > s->screen_w) {
        cols = s->screen_w - x;
        if (cols <= 0)
            visible = 0;
    }
    if (y < 0) {
        skip_y = -y;
        if (skip_y > s->height)
            visible = 0;
        else
            rows += y;
        top = 0;
    }
    if (y + rows > s->screen_h) {
        rows = s->screen_h - y;
        if (rows <= 0)
            visible = 0;
    }
    if (!visible)
        return;

    dst = top * s->screen_w;
    src = skip_y * s->width;
    for (; rows > 0; rows--) {
        Sprite_DrawSpan(s, dst + left, src + skip_x, cols);
        dst += s->screen_w;
        src += s->width;
    }
}

/* ---- Font --------------------------------------------------------------------------------- */

/* 00401000 (constructor); 00401160 and 00401180 are the compiler-generated destructors.
 * Glyphs are stored one below the other.  Colours are divided by 4 because text is drawn
 * additively; the quarter red value is also the "alpha", so glyphs without red never show. */
Font *Font_Create(const u8 *rgb, u32 glyph_w, u32 glyph_h, const char *charset,
                  int screen_w, int screen_h, int spacing)
{
    Font *f = (Font *)malloc(sizeof *f);
    const u8 *src;
    u32 *pixels;
    u32 count, i, n;

    if (f == NULL)
        return NULL;
    f->glyph_w  = glyph_w;
    f->glyph_h  = glyph_h;
    f->screen_h = screen_h;
    f->spacing  = spacing;
    f->charset  = charset;
    f->screen_w = screen_w;

    count = glyph_w * glyph_h;
    for (n = 0; n < strlen(charset); n++) {
        pixels = (u32 *)malloc(count * sizeof *pixels);
        src = rgb + n * count * 3;
        for (i = 0; i < count; i++, src += 3)
            pixels[i] = ((u32)(src[0] >> 2) << 24) | ((u32)(src[0] >> 2) << 16) |
                        ((u32)(src[1] >> 2) << 8)  |  (u32)(src[2] >> 2);
        f->glyphs[n] = Sprite_Create(pixels, glyph_w, glyph_h, screen_w, screen_h);
    }
    return f;
}

/* 00401190 */
void Font_SetTarget(Font *f, u32 *target)
{
    f->target = target;
}

/* 004011a0: characters that are not in the charset (the spaces) only advance the pen */
void Font_DrawText(Font *f, const char *text, int x, int y)
{
    const char *hit;
    Sprite *glyph;
    int first = 0;
    u32 i;

    if (x < 0) {                    /* skip what is completely off the left border */
        first = abs(x + f->spacing) / f->spacing;
        if (first < 0)
            first = 0;
    }
    for (i = first; i < strlen(text); i++) {
        hit = strchr(f->charset, text[i]);
        if (hit != NULL) {
            glyph = f->glyphs[hit - f->charset];
            Sprite_SetTarget(glyph, f->target);
            Sprite_Draw(glyph, f->spacing * (int)i + x, y);
        }
    }
}

/* ---- Tunnel ------------------------------------------------------------------------------- */

#define TEXELS (256 * 256)

/* 00401750 (constructor): texture at half brightness + polar lookup table */
Tunnel *Tunnel_Create(const u8 *rgb, u32 width, u32 height)
{
    Tunnel *t = (Tunnel *)malloc(sizeof *t);
    u32 x, y;
    int i, dx, dy;
    short angle, dist;

    if (t == NULL)
        return NULL;
    t->width   = width;
    t->height  = height;
    t->map     = (u16 *)malloc(width * height * sizeof *t->map);
    t->texture = (u32 *)malloc(TEXELS * sizeof *t->texture);

    for (i = 0; i < TEXELS; i++, rgb += 3)
        t->texture[i] = ((u32)(rgb[0] >> 1) << 16) | ((u32)(rgb[1] >> 1) << 8) | (u32)(rgb[2] >> 1);

    for (x = 0; x < width; x++) {
        for (y = 0; y < height; y++) {
            /* the scale differs slightly from the one in init_polar_table (pi typed as 3.1415928) */
            angle = (short)(int)(atan2(y - (int)height * 0.5, x - (int)width * 0.5)
                                 * -(256.0 / (2 * 3.1415928)));
            dx = (int)x - (int)width / 2;
            dy = (int)y - (int)height / 2;
            dist = (short)(int)sqrt((double)(u32)(dx * dx + dy * dy));
            t->map[y * width + x] = (u16)((dist << 8) - angle);
        }
    }
    return t;
}

/* 004018d0: adds the tunnel to the picture.  Shifting the index rotates the texture.
 * map + shift can pass the end of the texture by up to 255 texels; the original reads
 * whatever follows on the heap there. */
void Tunnel_Draw(const Tunnel *t, u32 *target, int shift)
{
    u32 x, y, i = 0;

    for (y = 0; y < t->height; y++)
        for (x = 0; x < t->width; x++, i++)
            target[i] = add_saturated(target[i], t->texture[t->map[i] + shift]);
}
