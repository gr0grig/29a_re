/* data.h - blobs linked into .data of the original program.
 * The raw files live in data/; data.c holds the same bytes as C arrays
 * (both made by analysis/scripts/intro5_data.py --c). */
#ifndef DATA_H
#define DATA_H

#define SONG_SIZE       0x1cba2
#define BLIP_SIZE       64
#define TUNNEL_TEX_SIZE 256
#define BIG_GLYPH_SIZE  64
#define HEX_GLYPH_SIZE  8

extern const unsigned char g_song_xm[SONG_SIZE];                        /* 0040705c data/song.xm        */
extern const unsigned char g_blip_rgb[64 * 64 * 3];                     /* 00423c00 data/blip_64x64.rgb */
extern const unsigned char g_tunnel_rgb[256 * 256 * 3];                 /* 00426db4 data/tunnel_256.rgb */
extern const unsigned char g_font_big_rgb[37 * 64 * 64 * 3];            /* 00456db4 data/font_64x64.rgb */
extern const unsigned char g_font_hex_rgb[16 * 8 * 8 * 3];              /* 004c5db4 data/font_8x8.rgb   */

#endif
