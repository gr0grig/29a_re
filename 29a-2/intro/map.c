/*
 * map.c - CMap, 12700-1504f: a pixmap, its JPEG loader and the pixel format
 * conversions.
 *
 * True colour data is stored blue, green, red.  The compiler inlined most of
 * these methods into CMap_LoadJpeg, CMap_Convert and CMap_Gradient; the
 * stand-alone copies at the addresses given are the ones kept here.
 */
#include "exo.h"

/* 12700 */
void CMap_Construct(CMap *self)
{
    int i;

    self->levels = 1;
    for (i = 0; i < 8; i++)
        self->data[i] = NULL;
}

/* 12724 */
void CMap_Destruct(CMap *self)
{
    CMap_Free(self);
}

/* 1275c - does not clear the pointers */
void CMap_Free(CMap *self)
{
    int i;

    for (i = 0; i < self->levels; i++)
        if (self->data[i])
            free(self->data[i]);
}

/* 127a4 */
int CMap_BytesPerPixel(CMap *self, int format)
{
    (void)self;
    switch (format) {
    case MAP_GRAY8:
        return 1;
    case MAP_555:
    case MAP_565:
        return 2;
    case MAP_RGB24:
        return 3;
    case MAP_RGB32:
        return 4;
    }
    return -1;
}

/* 13a44 - data NULL allocates the pixels, otherwise the map wraps them */
int CMap_Create(CMap *self, const char *name, int width, int height, int format,
                void *data)
{
    int bytespp;

    if (self->data[0])
        CMap_Free(self);
    bytespp = CMap_BytesPerPixel(self, format);
    if (bytespp == -1)
        return 0;
    self->width = width;
    self->format = format;
    self->height = height;
    self->bytespp = bytespp;
    self->pitch = self->width * bytespp;
    if (data) {
        self->data[0] = data;
    } else {
        self->data[0] = malloc(bytespp * self->width * self->height);
        if (!self->data[0])
            return 0;
    }
    strcpy(self->name, name);
    return 1;
}

/* 1280c - reads "name" from the database and brings it to the requested size
 * and format.  On failure the map keeps its (freed) pixel pointer. */
int CMap_LoadJpeg(CMap *self, const char *name, int width, int height, int format)
{
    int size, src_w, src_h, gray, ok;
    void *file;
    u8 *pixels, *resized;

    if (!CMap_Create(self, name, width, height, format, NULL))
        return 0;
    size = CDatabase_FileSize(g_database, name);
    if (size == 0) {
        CMap_Free(self);
        return 0;
    }
    file = malloc(size);
    if (!file) {
        CMap_Free(self);
        return 0;
    }
    if (!CDatabase_Read(g_database, name, file, size, 0)) {
        CMap_Free(self);
        return 0;                               /* file is leaked */
    }
    pixels = Jpeg_Decode(file, size, &src_w, &src_h, &gray);
    if (!pixels) {
        CMap_Free(self);
        free(file);
        return 0;
    }
    free(file);

    resized = NULL;
    ok = CMap_Resize(self, src_w, src_h, gray, pixels, &resized);
    if (!ok) {
        CMap_Free(self);
        return 0;                               /* pixels are leaked */
    }
    CMap_Convert(self, gray, resized ? resized : pixels);
    if (resized)
        free(resized);
    free(pixels);
    return 1;
}

/* 13b3c - from 8 bit gray or 24 bit pixels to the format of the map */
void CMap_Convert(CMap *self, int gray, const u8 *src)
{
    switch (self->format) {
    case MAP_GRAY8:
        CMap_ToGray8(self, gray, src);
        break;
    case MAP_565:
        CMap_To565(self, gray, src);
        break;
    case MAP_RGB24:
        CMap_To24(self, gray, src);
        break;
    }
}

/* 13fdc */
void CMap_ToGray8(CMap *self, int gray, const u8 *src)
{
    u8 *dst = (u8 *)self->data[0];
    int i, n = self->width * self->height;

    if (gray) {
        for (i = 0; i < n; i++)
            *dst++ = *src++;
    } else {
        for (i = 0; i < n; i++, src += 3)
            *dst++ = (u8)((src[0] + src[1] + src[2]) / 3);
    }
}

static int Clamp(int v, int max)
{
    return v < 0 ? 0 : v > max ? max : v;
}

/* 1403c - true colour is reduced with Floyd-Steinberg error diffusion.
 * On the last line there is no next line and the loop limit of the previous
 * one is reused, so the error is not passed to the right either. */
void CMap_To565(CMap *self, int gray, const u8 *src)
{
    static const int s_weights[4] = { 3, 5, 1, 7 };     /* 53810, sixteenths */
    u16 *dst = (u16 *)self->data[0];
    int width = self->width, height = self->height;
    int *line;              /* current and next line, 3 x 16.16 per pixel */
    int *next;
    int error[3];
    int x, y, c, dx, last = 0, diffuse;

    line = (int *)malloc(self->width * 2 * 3 * sizeof(int));
    if (!line)
        return;

    if (gray) {
        for (x = 0; x < width * height; x++, src++)
            *dst++ = (u16)((*src >> 3) | (*src >> 2) << 5 | (*src >> 3) << 11);
        free(line);
        return;
    }

    next = line + width * 3;
    for (x = 0; x < width * 3; x++)
        line[x] = src[x] << 16;

    for (y = 0; y < height; y++) {
        diffuse = y < height - 1;
        if (diffuse)
            for (x = 0; x < width * 3; x++)
                next[x] = src[(y + 1) * width * 3 + x] << 16;

        for (x = 0; x < width; x++) {
            int *p = line + x * 3;

            error[0] = p[0] & 0x7ffff;
            error[1] = p[1] & 0x3ffff;
            error[2] = p[2] & 0x7ffff;
            if (diffuse) {
                last = (x < width - 1) + 1;
                for (dx = (x < 1) - 1; dx < last; dx++)
                    for (c = 0; c < 3; c++)
                        next[(x + dx) * 3 + c] += error[c] * s_weights[dx + 1] >> 4;
            }
            if (last == 2)
                for (c = 0; c < 3; c++)
                    p[3 + c] += error[c] * s_weights[3] >> 4;
        }

        for (x = 0; x < width; x++) {
            int b = Clamp(line[x * 3] >> 19, 0x1f);
            int g = Clamp(line[x * 3 + 1] >> 18, 0x3f);
            int r = Clamp(line[x * 3 + 2] >> 19, 0x1f);

            dst[y * width + x] = (u16)(b | g << 5 | r << 11);
        }
        memcpy(line, next, width * 3 * sizeof(int));
    }
    free(line);
}

/* 143e8 */
void CMap_To24(CMap *self, int gray, const u8 *src)
{
    u8 *dst = (u8 *)self->data[0];
    int i, n = self->width * self->height;

    if (gray) {
        for (i = 0; i < n; i++, src++, dst += 3)
            dst[0] = dst[1] = dst[2] = *src;
    } else {
        for (i = 0; i < n; i++, src += 3, dst += 3) {
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
        }
    }
}

/* 14440 - bilinear resampling to the size of the map.  *out is NULL when the
 * size already matches. */
int CMap_Resize(CMap *self, int src_w, int src_h, int gray, const u8 *src, u8 **out)
{
    int step_x, step_y, fx, fy, x, y, c, channels;
    int row, col, wx, wy;
    u8 *dst;

    if (src_w == self->width && src_h == self->height) {
        *out = NULL;
        return 1;
    }
    step_y = (src_h << 16) / self->height;
    step_x = (src_w << 16) / self->width;
    channels = gray ? 1 : 3;
    dst = (u8 *)malloc(self->width * self->height * channels);
    if (!dst)
        return 0;
    *out = dst;

    for (y = 0, fy = 0; fy < src_h << 16 && y < self->height; y++, fy += step_y) {
        /* pixel centres are at .5: pick the row above or below the centre */
        row = fy >> 16;
        wy = fy & 0xffff;
        if (wy < 0x8000) {
            row--;
            wy += 0x8000;
        } else {
            wy -= 0x8000;
        }
        for (x = 0, fx = 0; fx < src_w << 16 && x < self->width; x++, fx += step_x) {
            u8 *p = dst + (y * self->width + x) * channels;

            col = fx >> 16;
            wx = fx & 0xffff;
            if (wx < 0x8000) {
                col--;
                wx += 0x8000;
            } else {
                wx -= 0x8000;
            }
            for (c = 0; c < channels; c++) {
                int v[4], i, left, right;

                for (i = 0; i < 4; i++) {
                    int r = Clamp(row + (i >> 1), src_h - 1);
                    int q = Clamp(col + (i & 1), src_w - 1);

                    v[i] = src[(r * src_w + q) * channels + c] << 16;
                }
                left  = v[0] + Fixed_Mul(v[2] - v[0], wy);
                right = v[1] + Fixed_Mul(v[3] - v[1], wy);
                *p++ = (u8)((left + Fixed_Mul(right - left, wx)) >> 16);
            }
        }
    }
    return 1;
}

/* 1480c - not used by the intro: fills the map with a four colour gradient,
 * corners in the order top left, top right, bottom right, bottom left */
void CMap_Gradient(CMap *self, const u8 corners[12])
{
    int left[3], right[3], left_step[3], right_step[3], v[3], step[3];
    u8 *rgb, *p;
    int x, y, c;

    rgb = (u8 *)malloc(self->width * self->height * 3);
    for (c = 0; c < 3; c++) {
        left[c] = corners[c] << 16;
        right[c] = corners[3 + c] << 16;
        left_step[c] = ((corners[9 + c] << 16) - left[c]) / self->height;
        right_step[c] = ((corners[6 + c] << 16) - right[c]) / self->height;
    }
    for (y = 0; y < self->height; y++) {
        for (c = 0; c < 3; c++) {
            v[c] = left[c];
            step[c] = (right[c] - left[c]) / self->width;
        }
        p = rgb + self->width * y * 3;
        for (x = 0; x < self->width; x++)
            for (c = 0; c < 3; c++) {
                *p++ = (u8)(v[c] >> 16);
                v[c] += step[c];
            }
        for (c = 0; c < 3; c++) {
            left[c] += left_step[c];
            right[c] += right_step[c];
        }
    }
    CMap_Convert(self, 0, rgb);                 /* inlined */
    free(rgb);
}

/* 14f04 - 565 maps only */
int CMap_Fill(CMap *self, const u16 *colour)
{
    u16 *data = (u16 *)self->data[0];
    int x, y;

    if (self->format != MAP_565)
        return 0;
    for (y = 0; y < self->height; y++)
        for (x = 0; x < self->width; x++)
            data[self->width * y + x] = *colour;
    return 1;
}

/* 14f5c - copies into the map the rectangle of src that starts at pos */
int CMap_CopyRect(CMap *self, const CMap *src, const POINT *pos)
{
    int w = self->width, h = self->height, y;

    if (src->format != self->format)
        return 0;
    if (w + pos->x > src->width)
        w = src->width - pos->x;
    if (h + pos->y > src->height)
        h = src->height - pos->y;
    for (y = 0; y < h; y++)
        memcpy((u8 *)self->data[0] + y * self->pitch,
               (const u8 *)src->data[0] + (pos->y + y) * src->pitch
                   + pos->x * src->bytespp,
               w * self->bytespp);
    return 1;
}
