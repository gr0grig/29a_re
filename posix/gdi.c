/* gdi.c - drawing for posix/include/windows.h.  All surfaces have 32 bits per pixel. */
#include "miniwin.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIXEL(c)  (((c) & 0xFF) << 16 | ((c) & 0xFF00) | ((c) >> 16 & 0xFF))    /* COLORREF -> 0x00RRGGBB */

/* ------------------------------------------------------------------------ */
/* device contexts and objects                                               */
/* ------------------------------------------------------------------------ */

static Brush white_brush = { { OBJ_BRUSH }, RGB(255, 255, 255) }, black_pen = { { OBJ_PEN }, 0 };

HDC dc_new(Surface *s, int ox, int oy, const RECT *clip)
{
    HDC dc = calloc(1, sizeof *dc);

    dc->s = s;
    dc->ox = ox;
    dc->oy = oy;
    if (clip != NULL)
        dc->clip = *clip;
    dc->brush = &white_brush;
    dc->pen = &black_pen;
    dc->font = font_system();
    dc->back = RGB(255, 255, 255);
    dc->opaque = 1;
    return dc;
}

HDC CreateCompatibleDC(HDC dc)  { (void)dc; return dc_new(NULL, 0, 0, NULL); }
BOOL DeleteDC(HDC dc)           { free(dc); return TRUE; }

Bitmap *bitmap_new(int w, int h)
{
    Bitmap *b = calloc(1, sizeof *b);

    b->o.type = OBJ_BITMAP;
    b->s.w = MAX(w, 1);
    b->s.h = MAX(h, 1);
    b->s.pixels = calloc((size_t)b->s.w * b->s.h, 4);
    b->bits = 32;
    return b;
}

HBITMAP CreateCompatibleBitmap(HDC dc, int width, int height) { (void)dc; return bitmap_new(width, height); }

HGDIOBJ SelectObject(HDC dc, HGDIOBJ object)
{
    HGDIOBJ old = NULL;

    if (dc == NULL || object == NULL)
        return NULL;
    switch (((Object *)object)->type) {
    case OBJ_BITMAP:
        old = dc->bitmap;
        dc->bitmap = object;
        dc->s = &dc->bitmap->s;
        SetRect(&dc->clip, 0, 0, dc->s->w, dc->s->h);
        break;
    case OBJ_BRUSH: old = dc->brush; dc->brush = object; break;
    case OBJ_PEN:   old = dc->pen;   dc->pen = object; break;
    case OBJ_FONT:  old = dc->font;  dc->font = object; break;
    }
    return old;
}

BOOL DeleteObject(HGDIOBJ object)
{
    if (object == NULL)
        return FALSE;
    if (((Object *)object)->type == OBJ_FONT) {
        font_close(object);
        return TRUE;
    }
    if (((Object *)object)->type == OBJ_BITMAP)
        free(((Bitmap *)object)->s.pixels);
    free(object);
    return TRUE;
}

int GetObjectA(HGDIOBJ object, int size, void *out)
{
    const Bitmap *b = object;
    BITMAP info;

    if (b == NULL || b->o.type != OBJ_BITMAP || size < (int)sizeof info)
        return 0;
    memset(&info, 0, sizeof info);
    info.bmWidth = b->s.w;
    info.bmHeight = b->s.h;
    info.bmPlanes = 1;
    info.bmBitsPixel = (WORD)b->bits;
    info.bmWidthBytes = (b->s.w * b->bits + 31) / 32 * 4;
    memcpy(out, &info, sizeof info);
    return sizeof info;
}

UINT GetDIBColorTable(HDC dc, UINT first, UINT count, RGBQUAD *out)
{
    UINT i;

    memset(out, 0, count * sizeof *out);
    if (dc->bitmap == NULL)
        return 0;
    for (i = 0; i < count && first + i < (UINT)dc->bitmap->colors; i++)
        out[i] = dc->bitmap->palette[first + i];
    return i;
}

/* Palettes have no effect on a screen with 32 bits. */
static HPALETTE new_palette(void)
{
    Object *o = calloc(1, sizeof *o);

    o->type = OBJ_PALETTE;
    return o;
}
HPALETTE CreatePalette(const LOGPALETTE *palette)                       { (void)palette; return new_palette(); }
HPALETTE CreateHalftonePalette(HDC dc)                                  { (void)dc; return new_palette(); }
HPALETTE SelectPalette(HDC dc, HPALETTE palette, BOOL background)       { (void)dc; (void)palette; (void)background; return NULL; }
UINT     RealizePalette(HDC dc)                                         { (void)dc; return 0; }
int      GetDeviceCaps(HDC dc, int index)                               { (void)dc; (void)index; return 0; }

static Brush *new_brush(int type, COLORREF color)
{
    Brush *b = calloc(1, sizeof *b);

    b->o.type = type;
    b->color = color;
    return b;
}
HBRUSH CreateSolidBrush(COLORREF color)           { return new_brush(OBJ_BRUSH, color); }
HBRUSH CreateBrushIndirect(const LOGBRUSH *brush) { return new_brush(OBJ_BRUSH, brush->lbColor); }

HPEN ExtCreatePen(DWORD style, DWORD width, const LOGBRUSH *brush, DWORD count, const DWORD *dashes)
{
    (void)style; (void)width; (void)count; (void)dashes;
    return new_brush(OBJ_PEN, brush->lbColor);
}

HFONT CreateFontIndirectA(const LOGFONTA *f) { return font_open(f->lfFaceName, f->lfHeight, f->lfWeight); }

COLORREF SetTextColor(HDC dc, COLORREF color) { COLORREF old = dc->text; dc->text = color; return old; }
COLORREF SetBkColor(HDC dc, COLORREF color)   { COLORREF old = dc->back; dc->back = color; return old; }
int      SetBkMode(HDC dc, int mode)          { int old = dc->opaque ? OPAQUE : TRANSPARENT; dc->opaque = mode == OPAQUE; return old; }

int GetClipBox(HDC dc, RECT *rect)
{
    SetRect(rect, dc->clip.left - dc->ox, dc->clip.top - dc->oy, dc->clip.right - dc->ox, dc->clip.bottom - dc->oy);
    return 2;
}

/* ------------------------------------------------------------------------ */
/* shapes                                                                    */
/* ------------------------------------------------------------------------ */

static void set_pixel(HDC dc, int x, int y, uint32_t p)
{
    x += dc->ox;
    y += dc->oy;
    if (x >= dc->clip.left && x < dc->clip.right && y >= dc->clip.top && y < dc->clip.bottom)
        dc->s->pixels[y * dc->s->w + x] = p;
}

void dc_fill(HDC dc, int l, int t, int r, int b, COLORREF color)
{
    uint32_t p = PIXEL(color), *row;
    int x, y;

    if (dc->s == NULL)
        return;
    l = MAX(l + dc->ox, dc->clip.left);
    t = MAX(t + dc->oy, dc->clip.top);
    r = MIN(r + dc->ox, dc->clip.right);
    b = MIN(b + dc->oy, dc->clip.bottom);
    for (y = t; y < b; y++)
        for (row = dc->s->pixels + y * dc->s->w, x = l; x < r; x++)
            row[x] = p;
    dirty();
}

int FillRect(HDC dc, const RECT *r, HBRUSH brush)
{
    dc_fill(dc, r->left, r->top, r->right, r->bottom, ((Brush *)brush)->color);
    return 1;
}

void dc_dots(HDC dc, int x0, int y0, int x1, int y1, COLORREF color)
{
    int x, y;

    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
            if (((x ^ y) & 1) == 0)
                set_pixel(dc, x, y, PIXEL(color));
}

void dc_frame(HDC dc, int l, int t, int r, int b, COLORREF top_left, COLORREF bottom_right)
{
    dc_fill(dc, l, t, r - 1, t + 1, top_left);
    dc_fill(dc, l, t, l + 1, b - 1, top_left);
    dc_fill(dc, l, b - 1, r, b, bottom_right);
    dc_fill(dc, r - 1, t, r, b, bottom_right);
}

BOOL Rectangle(HDC dc, int l, int t, int r, int b)
{
    dc_fill(dc, l, t, r, b, dc->brush->color);
    dc_frame(dc, l, t, r, b, dc->pen->color, dc->pen->color);
    return TRUE;
}

BOOL Ellipse(HDC dc, int l, int t, int r, int b)
{
    double a = (r - l) / 2.0, c = (b - t) / 2.0, dx, dy;
    int x, y;

    for (y = t; y < b; y++)
        for (x = l; x < r; x++) {
            dx = (x + 0.5 - l - a) / a;
            dy = (y + 0.5 - t - c) / c;
            if (dx * dx + dy * dy <= 1.0)       /* pen and brush have the same colour */
                set_pixel(dc, x, y, PIXEL(dc->brush->color));
        }
    dirty();
    return TRUE;
}

BOOL MoveToEx(HDC dc, int x, int y, POINT *old)
{
    if (old != NULL) {
        old->x = dc->x;
        old->y = dc->y;
    }
    dc->x = x;
    dc->y = y;
    return TRUE;
}

BOOL LineTo(HDC dc, int x1, int y1)             /* without the last point */
{
    int dx = abs(x1 - dc->x), dy = -abs(y1 - dc->y), sx = dc->x < x1 ? 1 : -1, sy = dc->y < y1 ? 1 : -1;
    int e = dx + dy, e2;

    while (dc->x != x1 || dc->y != y1) {
        set_pixel(dc, dc->x, dc->y, PIXEL(dc->pen->color));
        e2 = 2 * e;
        if (e2 >= dy) {
            e += dy;
            dc->x += sx;
        }
        if (e2 <= dx) {
            e += dx;
            dc->y += sy;
        }
    }
    dirty();
    return TRUE;
}

/* ------------------------------------------------------------------------ */
/* pictures                                                                  */
/* ------------------------------------------------------------------------ */

BOOL StretchBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh, DWORD rop)
{
    int px, py, u, v, x0, x1;
    uint32_t *d, p;

    if (rop == BLACKNESS) {
        dc_fill(dst, x, y, x + w, y + h, 0);
        return TRUE;
    }
    if (src == NULL || src->s == NULL || dst->s == NULL || w <= 0 || h <= 0)
        return FALSE;
    for (py = 0; py < h; py++) {
        if (y + dst->oy + py < dst->clip.top || y + dst->oy + py >= dst->clip.bottom)
            continue;
        v = src->oy + sy + (int)((long long)py * sh / h);
        if (v < 0 || v >= src->s->h)
            continue;
        d = dst->s->pixels + (y + dst->oy + py) * dst->s->w + dst->ox + x;
        x0 = MAX(0, dst->clip.left - dst->ox - x);
        x1 = MIN(w, dst->clip.right - dst->ox - x);
        for (px = x0; px < x1; px++) {
            u = src->ox + sx + (int)((long long)px * sw / w);
            if (u < 0 || u >= src->s->w)
                continue;
            p = src->s->pixels[v * src->s->w + u];
            d[px] = rop == SRCPAINT ? d[px] | p : p;
        }
    }
    dirty();
    return TRUE;
}

BOOL BitBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, DWORD rop)
{
    return StretchBlt(dst, x, y, w, h, src, sx, sy, w, h, rop);
}

static unsigned get16(const unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned get32(const unsigned char *p) { return get16(p) | get16(p + 2) << 16; }

/* `dib` starts with the BITMAPINFOHEADER; `bits` NULL: they follow the colour table */
Bitmap *bitmap_load(const void *dib, unsigned size, const unsigned char *bits)
{
    const unsigned char *d = dib, *end = d + size, *row;
    int w, h, depth, rle, x, y, i, n, c;
    Bitmap *b;
    uint32_t p;

    if (size < 40)
        return NULL;
    w = (int)get32(d + 4);
    h = (int)get32(d + 8);
    depth = get16(d + 14);
    rle = get32(d + 16) == 1;
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || (depth != 4 && depth != 8 && depth != 24 && depth != 32))
        return NULL;
    b = bitmap_new(w, h);
    b->bits = depth;
    if (depth <= 8) {
        b->colors = get32(d + 32) ? (int)get32(d + 32) : 1 << depth;
        b->colors = MIN(b->colors, 256);
        memcpy(b->palette, d + get32(d), b->colors * 4);
    }
    if (bits == NULL)
        bits = d + get32(d) + b->colors * 4;
#define COLOR(i) (b->palette[i].rgbRed << 16 | b->palette[i].rgbGreen << 8 | b->palette[i].rgbBlue)
#define PUT(i)   do { if (x < w && y < h) b->s.pixels[(h - 1 - y) * w + x] = COLOR(i); x++; } while (0)
    if (rle && depth == 8) {
        for (x = y = 0; bits + 2 <= end; ) {
            n = *bits++;
            c = *bits++;
            if (n > 0) {
                while (n-- > 0)
                    PUT(c);
            } else if (c == 0) {
                x = 0;
                y++;
            } else if (c == 1) {
                break;
            } else if (c == 2) {
                if (bits + 2 > end)
                    break;
                x += *bits++;
                y += *bits++;
            } else {
                for (i = 0; i < c && bits < end; i++, bits++)
                    PUT(*bits);
                bits += c & 1;
            }
        }
        return b;
    }
    for (y = 0; y < h; y++) {
        row = bits + (size_t)((w * depth + 31) / 32 * 4) * y;
        if (row + (w * depth + 7) / 8 > end)
            break;
        for (x = 0; x < w; ) {
            if (depth == 8) {
                PUT(row[x]);
            } else if (depth == 4) {
                PUT(row[x / 2] >> (x & 1 ? 0 : 4) & 15);
            } else {
                p = row[x * depth / 8] | row[x * depth / 8 + 1] << 8 | row[x * depth / 8 + 2] << 16;
                b->s.pixels[(h - 1 - y) * w + x++] = p;
            }
        }
    }
    return b;
}

HANDLE LoadImageA(HINSTANCE instance, LPCSTR name, UINT type, int w, int h, UINT flags)
{
    unsigned char *d;
    Bitmap *b = NULL;
    HANDLE file;
    DWORD size;

    (void)instance; (void)type; (void)w; (void)h; (void)flags;
    file = CreateFileA(name, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return NULL;
    size = GetFileSize(file, NULL);
    d = malloc(size + 1);
    ReadFile(file, d, size, &size, NULL);
    CloseHandle(file);
    if (size > 54 && d[0] == 'B' && d[1] == 'M' && get32(d + 10) < size)
        b = bitmap_load(d + 14, size - 14, d + get32(d + 10));
    free(d);
    return b;
}

/* Icons are the .ico files in the resources, each with one picture: 4 bits and a mask. */
HICON LoadIconA(HINSTANCE instance, LPCSTR name)
{
    return LoadResource(instance, FindResourceA(instance, name, RT_ICON));
}

void dc_icon(HDC dc, int x, int y, int size, HICON icon)
{
    const unsigned char *d = icon, *colors, *image, *mask, *c;
    int w, h, bits, count, px, py, u, v, i;

    if (d == NULL)
        return;
    d += get32(d + 6 + 12);
    w = (int)get32(d + 4);
    h = (int)get32(d + 8) / 2;
    bits = get16(d + 14);
    if (bits != 4 && bits != 8)
        return;
    count = get32(d + 32) ? (int)get32(d + 32) : 1 << bits;
    colors = d + 40;
    image = colors + count * 4;
    mask = image + (w * bits + 31) / 32 * 4 * h;
    for (py = 0; py < size; py++)
        for (px = 0; px < size; px++) {
            u = px * w / size;
            v = h - 1 - py * h / size;
            if (mask[(w + 31) / 32 * 4 * v + u / 8] & 0x80 >> u % 8)
                continue;
            i = image[(w * bits + 31) / 32 * 4 * v + u * bits / 8];
            if (bits == 4)
                i = u & 1 ? i & 15 : i >> 4;
            c = colors + i * 4;
            set_pixel(dc, x + px, y + py, c[2] << 16 | c[1] << 8 | c[0]);
        }
    dirty();
}

BOOL DrawIcon(HDC dc, int x, int y, HICON icon) { dc_icon(dc, x, y, 32, icon); return TRUE; }

/* ------------------------------------------------------------------------ */
/* text                                                                      */
/* ------------------------------------------------------------------------ */

BOOL TextOutA(HDC dc, int x, int y, LPCSTR text, int length)
{
    uint32_t ink = PIXEL(dc->text), *d, old;
    const Glyph *g;
    int gx, gy, px, py, a, k;

    if (dc->s == NULL)
        return FALSE;
    if (dc->opaque)
        dc_fill(dc, x, y, x + font_width(dc->font, text, length), y + dc->font->height, dc->back);
    for (; length > 0; length--, x += g->advance) {
        g = &dc->font->glyph[(unsigned char)*text++];
        for (gy = 0; gy < g->h; gy++) {
            py = y + dc->oy + g->top + gy;
            if (py < dc->clip.top || py >= dc->clip.bottom)
                continue;
            for (gx = 0; gx < g->w; gx++) {
                a = g->gray[gy * g->w + gx];
                px = x + dc->ox + g->left + gx;
                if (a == 0 || px < dc->clip.left || px >= dc->clip.right)
                    continue;
                d = &dc->s->pixels[py * dc->s->w + px];
                if (a == 255) {
                    *d = ink;
                    continue;
                }
                old = *d;
                *d = 0;
                for (k = 0; k < 24; k += 8)
                    *d |= ((ink >> k & 255) * a + (old >> k & 255) * (255 - a)) / 255 << k;
            }
        }
    }
    dirty();
    return TRUE;
}

/* Lines are separated by \n; DT_WORDBREAK also breaks at spaces. */
int DrawTextA(HDC dc, LPCSTR text, int length, RECT *r, UINT format)
{
    int y = r->top, n, fit, w, x, widest = 0;
    const char *end;

    if (length < 0)
        length = (int)strlen(text);
    end = text + length;
    if ((format & (DT_VCENTER | DT_SINGLELINE)) == (DT_VCENTER | DT_SINGLELINE))
        y += (r->bottom - r->top - dc->font->height) / 2;
    while (text < end) {
        for (n = 0; text + n < end && text[n] != '\n'; n++)
            ;
        if (format & DT_WORDBREAK) {
            for (fit = n; fit > 0 && font_width(dc->font, text, fit) > r->right - r->left; )
                do
                    fit--;
                while (fit > 0 && text[fit] != ' ');
            if (fit > 0)
                n = fit;
        }
        w = font_width(dc->font, text, n);
        widest = MAX(widest, w);
        x = format & DT_CENTER ? r->left + (r->right - r->left - w) / 2 : r->left;
        if (!(format & DT_CALCRECT))
            TextOutA(dc, x, y, text, n);
        y += dc->font->height;
        text += n;
        if (text < end)
            text++;                             /* the \n or the space */
    }
    if (format & DT_CALCRECT) {
        r->right = r->left + widest;
        r->bottom = y;
    }
    return y - r->top;
}
