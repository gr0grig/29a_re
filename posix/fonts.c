/*
 * fonts.c - the fonts of the readers: Tahoma, Lucida Console, "MS Sans Serif" and "System".
 *
 * They are the files of Windows itself (see FONTS in the Makefile).  FreeType draws the TrueType fonts with their own
 * instructions and in black and white where the font asks for that ("gasp" table), which is what GDI does.
 */
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#include FT_GASP_H
#include FT_TRUETYPE_TABLES_H
#include "miniwin.h"

#define W(p) ((p)[0] | (p)[1] << 8)

static FT_Library library;

static const unsigned short cp1252[32] = {
    0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D,
    0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,
    0x017E, 0x0178
};

static FILE *open_file(const char *file, char *path, size_t size)
{
    FILE *f;

#ifdef __EMSCRIPTEN__
    snprintf(path, size, "/fonts/%s", file);
#else
    snprintf(path, size, "%s../fonts/%s", plat_program_folder(), file);
#endif
    f = fopen(path, "rb");
    if (f == NULL) {
        fprintf(stderr, "The font %s is missing.\n", path);
        exit(1);
    }
    return f;
}

static void average(FontObject *f)
{
    int c;

    for (c = 'a'; c <= 'z'; c++)
        f->average += f->glyph[c].advance;
    f->average = (f->average + 13) / 26;
}

/* A bitmap font: the size of `points` for 96 dpi and the western characters */
static FontObject *open_bitmap(const char *file, int points)
{
    static unsigned char d[100000];
    char path[1200];
    FILE *in = open_file(file, path, sizeof path);
    long size = (long)fread(d, 1, sizeof d, in), at;
    FontObject *f = calloc(1, sizeof *f);
    unsigned char *p, *r, *entry, *bits;
    Glyph *g;
    int shift, count, i, c, x, y;

    fclose(in);
    f->o.type = OBJ_FONT;
    p = d + W(d + 60);
    p += W(p + 36);
    shift = W(p);
    for (p += 2; W(p) != 0; p += 8 + count * 12) {
        count = W(p + 2);
        for (i = 0; i < count && W(p) == 0x8008; i++) {
            at = (long)W(p + 8 + i * 12) << shift;
            r = d + at;
            if (at + 118 > size || W(r) != 0x200 || W(r + 68) != points || W(r + 70) != 96 || r[85] != 0)
                continue;
            f->height = W(r + 88);
            f->ascent = W(r + 74);
            f->underline = f->ascent + 1;
            for (c = 0; c < 256; c++) {
                g = &f->glyph[c];
                entry = r + 118 + 4 * ((c >= r[95] && c <= r[96] ? c : r[95] + r[97]) - r[95]);
                bits = r + W(entry + 2);
                g->w = g->advance = W(entry);
                g->h = f->height;
                g->gray = calloc(1, g->w * g->h + 1);
                for (y = 0; y < g->h; y++)
                    for (x = 0; x < g->w; x++)
                        g->gray[y * g->w + x] = bits[x / 8 * g->h + y] & 0x80 >> x % 8 ? 255 : 0;
            }
            average(f);
            return f;
        }
    }
    fprintf(stderr, "The font %s has no size %d.\n", path, points);
    exit(1);
}

static FontObject *open_outline(const char *file, int height)
{
    FontObject *f = calloc(1, sizeof *f);
    char path[1200];
    FT_Face face;
    FT_UInt version = 35;                       /* the hinting of the old GDI */
    TT_OS2 *os2;
    FT_Int gasp;
    Glyph *g;
    int c, x, y, ppem, mono, code;

    f->o.type = OBJ_FONT;
    if (library == NULL) {
        FT_Init_FreeType(&library);
        FT_Property_Set(library, "truetype", "interpreter-version", &version);
    }
    fclose(open_file(file, path, sizeof path));
    if (FT_New_Face(library, path, 0, &face) != 0) {
        fprintf(stderr, "The font %s cannot be used.\n", path);
        exit(1);
    }
    os2 = FT_Get_Sfnt_Table(face, FT_SFNT_OS2);
    c = os2->usWinAscent + os2->usWinDescent;
    ppem = height < 0 ? -height : (height * face->units_per_EM + c / 2) / c;
    FT_Set_Pixel_Sizes(face, 0, ppem);
    f->ascent = (os2->usWinAscent * ppem + face->units_per_EM / 2) / face->units_per_EM;
    f->height = f->ascent + (os2->usWinDescent * ppem + face->units_per_EM / 2) / face->units_per_EM;
    f->underline = f->ascent + 1;
    gasp = FT_Get_Gasp(face, ppem);
    mono = gasp == FT_GASP_NO_TABLE || !(gasp & FT_GASP_DO_GRAY);
    for (c = 0; c < 256; c++) {
        code = c >= 0x80 && c < 0xA0 ? cp1252[c - 0x80] : c;
        g = &f->glyph[c];
        if (FT_Load_Char(face, code, (mono ? FT_LOAD_TARGET_MONO : FT_LOAD_TARGET_NORMAL) | FT_LOAD_RENDER) != 0)
            continue;
        g->advance = (int)(face->glyph->advance.x + 32) >> 6;
        g->left = face->glyph->bitmap_left;
        g->top = f->ascent - face->glyph->bitmap_top;
        g->w = face->glyph->bitmap.width;
        g->h = face->glyph->bitmap.rows;
        g->gray = calloc(1, g->w * g->h + 1);
        for (y = 0; y < g->h; y++) {
            const unsigned char *row = face->glyph->bitmap.buffer + y * face->glyph->bitmap.pitch;
            for (x = 0; x < g->w; x++)
                g->gray[y * g->w + x] = face->glyph->bitmap.pixel_mode == FT_PIXEL_MODE_MONO
                                        ? (row[x / 8] & 0x80 >> x % 8 ? 255 : 0) : row[x];
        }
    }
    FT_Done_Face(face);
    average(f);
    return f;
}

FontObject *font_open(const char *face, int height, int weight)
{
    if (strcasecmp(face, "Lucida Console") == 0)
        return open_outline("lucon.ttf", height);
    return open_outline(weight >= 600 ? "tahomabd.ttf" : "tahoma.ttf", height);
}

void font_close(FontObject *f)
{
    int c;

    for (c = 0; c < 256; c++)
        free(f->glyph[c].gray);
    free(f);
}

FontObject *font_system(void)
{
    static FontObject *f;

    return f != NULL ? f : (f = open_bitmap("vgasys.fon", 10));
}

FontObject *font_dialog(void)
{
    static FontObject *f;

    return f != NULL ? f : (f = open_bitmap("sserife.fon", 8));
}

FontObject *font_ui(int bold)
{
    static FontObject *f[2];

    return f[bold] != NULL ? f[bold] : (f[bold] = font_open("Tahoma", -11, bold ? 700 : 400));
}

int font_width(const FontObject *f, const char *text, int length)
{
    int w = 0;

    while (length-- > 0)
        w += f->glyph[(unsigned char)*text++].advance;
    return w;
}
