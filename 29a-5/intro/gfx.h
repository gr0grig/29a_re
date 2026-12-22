/* gfx.h - 2D drawing objects of the 29A #5 intro (C++ classes in the original).
 * Surfaces are arrays of 0xAARRGGBB / 0x00RRGGBB pixels without padding. */
#ifndef GFX_H
#define GFX_H

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;

/* Additive sprite.  sizeof == 0x1c; the original has a vtable with only a destructor at +0. */
typedef struct Sprite {
    u32 *pixels;            /* +04 pixels whose top byte is 0 are transparent */
    int  width, height;     /* +08, +0c */
    int  screen_w, screen_h;/* +10, +14 clipping size and pitch */
    u32 *target;            /* +18 */
} Sprite;

#define FONT_MAX_GLYPHS 128

/* Bitmap font: one Sprite per character of `charset`.  sizeof == 0x220. */
typedef struct Font {
    int         spacing;                    /* +004 horizontal advance */
    Sprite     *glyphs[FONT_MAX_GLYPHS];    /* +008 */
    u32         glyph_w, glyph_h;           /* +208, +20c */
    const char *charset;                    /* +210 */
    int         screen_w, screen_h;         /* +214, +218 */
    u32        *target;                     /* +21c */
} Font;

/* Tunnel: screen-sized table of offsets into a 256x256 texture.  sizeof == 0x10. */
typedef struct Tunnel {
    u16 *map;               /* +00 distance << 8 minus angle */
    u32 *texture;           /* +04 */
    u32  width, height;     /* +08, +0c */
} Tunnel;

Sprite *Sprite_Create(u32 *pixels, int width, int height, int screen_w, int screen_h);
void    Sprite_SetTarget(Sprite *s, u32 *target);
void    Sprite_Draw(Sprite *s, int x, int y);

Font   *Font_Create(const u8 *rgb, u32 glyph_w, u32 glyph_h, const char *charset,
                    int screen_w, int screen_h, int spacing);
void    Font_SetTarget(Font *f, u32 *target);
void    Font_DrawText(Font *f, const char *text, int x, int y);

Tunnel *Tunnel_Create(const u8 *rgb, u32 width, u32 height);
void    Tunnel_Draw(const Tunnel *t, u32 *target, int shift);

#endif
