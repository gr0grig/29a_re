/*
 * window.c - CWindow, 15070-154bc: a rectangle effects draw into.
 */
#include "exo.h"

static const char *const s_window_errors[] = {              /* 53820 */
    "Can't assing effect to Window!",
    "Effect isn't registered in Window!"
};

/* 53828: bits per pixel, bytes per pixel */
static const int s_depths[] = { 8, 1, 15, 2, 16, 2, 24, 3, 32, 4, -1 };

/* 15070 */
CWindow *CWindow_Construct(CWindow *self, const POINT *p0, const POINT *p1, int bpp,
                           int mode, CMap *map)
{
    int i, t;

    CError_Construct(&self->base, "CWindow", s_window_errors);
    self->attached = 0;
    self->presented = 0;
    self->mode = mode;
    self->map = map;

    self->bpp = -1;
    for (i = 0; s_depths[i] != -1; i += 2)
        if (s_depths[i] == bpp) {
            self->bpp = s_depths[i];
            self->bytespp = s_depths[i + 1];
            break;
        }
    if (self->bpp == -1) {
        self->bytespp = 4;
        self->bpp = 32;
    }

    self->x0 = p0->x;
    self->y0 = p0->y;
    self->x1 = p1->x;
    self->y1 = p1->y;
    if (self->x1 < self->x0) {
        t = self->x0; self->x0 = self->x1; self->x1 = t;
    }
    if (self->y1 < self->y0) {
        t = self->y0; self->y0 = self->y1; self->y1 = t;
    }
    self->width = self->x1 - self->x0 + 1;
    self->height = self->y1 - self->y0 + 1;
    self->pitch = self->width * self->bytespp;

    if (g_video->mode->bpp != self->bpp)
        self->mode = WIN_BUFFERED;
    for (i = 0; i < WIN_MAX_EFFECTS; i++)
        self->effects[i] = NULL;
    if (self->mode == WIN_BUFFERED || self->mode == WIN_PRIVATE) {
        self->buffer = (u8 *)malloc(self->height * self->pitch);
        memset(self->buffer, 0, self->height * self->pitch);
    } else {
        self->buffer = NULL;
    }
    return self;
}

/* 151e4 */
void CWindow_Destruct(CWindow *self)
{
    if (self->buffer)
        free(self->buffer);
}

/* 151fc - address of a point; "lines" tells CVideo how much will be written */
u8 *CWindow_GetPtr(CWindow *self, const POINT *pos, int lines)
{
    if (self->mode == WIN_DIRECT)
        return CVideo_GetPtr(g_video, pos->x + self->x0, pos->y + self->y0, lines);
    if (self->mode == WIN_MAP)
        return (u8 *)self->map->data[0]
             + (pos->x + self->x0) * self->map->bytespp
             + (pos->y + self->y0) * self->map->pitch;
    return self->buffer + pos->x * self->bytespp + pos->y * self->pitch;
}

/* 15280 */
int CWindow_Attach(CWindow *self, CEffect *effect)
{
    int i;

    for (i = 0; i < WIN_MAX_EFFECTS; i++)
        if (!self->effects[i]) {
            self->effects[i] = effect;
            self->attached++;
            break;
        }
    if (i != WIN_MAX_EFFECTS)
        return 1;
    self->base.error = 0;
    return 0;
}

/* 152c4 */
int CWindow_Detach(CWindow *self, CEffect *effect)
{
    int i;

    for (i = 0; i < WIN_MAX_EFFECTS; i++)
        if (self->effects[i] == effect) {
            self->effects[i] = NULL;
            self->attached--;
            break;
        }
    if (i != WIN_MAX_EFFECTS)
        return 1;
    self->base.error = 1;
    return 0;
}

/* 1530c - once every attached effect has drawn, a buffered window is shown */
int CWindow_Present(CWindow *self, CEffect *effect)
{
    int i;

    for (i = 0; i < WIN_MAX_EFFECTS; i++)
        if (self->effects[i] == effect) {
            self->presented++;
            break;
        }
    if (i == WIN_MAX_EFFECTS) {
        self->base.error = 1;
        return 0;
    }
    if (self->attached == self->presented) {
        CWindow_Blit(self);                         /* inlined */
        self->presented = 0;
    }
    return 1;
}

/* 15410 - copies whole dwords, line by line */
int CWindow_Blit(CWindow *self)
{
    if (self->mode == WIN_BUFFERED) {
        const u8 *src = self->buffer;
        int dwords = self->pitch / 4;
        int y;

        for (y = self->y0; y <= self->y1; y++) {
            memcpy(CVideo_GetPtr(g_video, self->x0, y, 1), src, dwords * 4);
            src += self->pitch;
        }
    }
    return 1;
}
