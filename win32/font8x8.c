/*
 * font8x8.c - see font8x8.h
 *
 * Windows ships the 8x8 characters of code page 437 as CGA80WOA.FON.  The file is read directly, since
 * GDI would choose by the OEM code page of the system.  Without the file GDI's "Terminal" is used.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "font8x8.h"

#define W(p) ((p)[0] | (p)[1] << 8)
#define RT_FONT_ID 0x8008

static int read_fon(const unsigned char *d, long size, unsigned char font[256][8])
{
    const unsigned char *f, *entry;
    long ne, p, at, glyph;
    int shift, count, c, y;

    if (size < 64 || d[0] != 'M')
        return 0;
    ne = W(d + 60);
    if (ne + 40 > size || d[ne] != 'N')
        return 0;
    p = ne + W(d + ne + 36);
    if (p + 2 > size)
        return 0;
    shift = d[p];
    for (p += 2; p + 8 <= size && W(d + p) != 0; p += 8 + count * 12) {
        count = W(d + p + 2);
        if (W(d + p) != RT_FONT_ID)
            continue;
        if (p + 10 > size)
            return 0;
        at = (long)W(d + p + 8) << shift;
        if (at + 118 > size)
            return 0;
        f = d + at;
        if (W(f) != 0x200 || W(f + 86) != 8 || W(f + 88) != 8)
            continue;
        for (c = f[95]; c <= f[96]; c++) {
            entry = f + 118 + 4 * (c - f[95]);
            if (entry + 4 > d + size)
                return 0;
            glyph = W(entry + 2);
            if (at + glyph + 8 > size)
                return 0;
            for (y = 0; y < 8; y++)
                font[c][y] = f[glyph + y];
        }
        return 1;
    }
    return 0;
}

static void draw_with_gdi(unsigned char font[256][8])
{
    struct { BITMAPINFOHEADER h; RGBQUAD c[2]; } info;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap;
    HFONT terminal;
    void *bits;
    char c;
    int i, y;

    ZeroMemory(&info, sizeof info);
    info.h.biSize = sizeof info.h;
    info.h.biWidth = 32;
    info.h.biHeight = -8;
    info.h.biPlanes = 1;
    info.h.biBitCount = 1;
    info.c[1].rgbRed = info.c[1].rgbGreen = info.c[1].rgbBlue = 255;
    bitmap = CreateDIBSection(dc, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, NULL, 0);
    terminal = CreateFontA(8, 8, 0, 0, FW_NORMAL, 0, 0, 0, OEM_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS,
                           NONANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, "Terminal");
    if (bitmap != NULL && terminal != NULL) {
        SelectObject(dc, bitmap);
        SelectObject(dc, terminal);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkColor(dc, 0);
        for (i = 32; i < 256; i++) {
            c = (char)i;
            PatBlt(dc, 0, 0, 32, 8, BLACKNESS);
            TextOutA(dc, 0, 0, &c, 1);
            GdiFlush();
            for (y = 0; y < 8; y++)
                font[i][y] = ((unsigned char *)bits)[y * 4];
        }
    }
    DeleteDC(dc);
    if (bitmap) DeleteObject(bitmap);
    if (terminal) DeleteObject(terminal);
}

void load_font8x8(unsigned char font[256][8])
{
    static unsigned char file[32768];
    char path[MAX_PATH + 32];
    FILE *f;
    long size = 0;
    UINT n = GetWindowsDirectoryA(path, MAX_PATH);

    memset(font, 0, 256 * 8);
    strcpy(path + n, "\\Fonts\\cga80woa.fon");
    if ((f = fopen(path, "rb")) != NULL) {
        size = (long)fread(file, 1, sizeof file, f);
        fclose(f);
    }
    if (!read_fon(file, size, font))
        draw_with_gdi(font);
}
