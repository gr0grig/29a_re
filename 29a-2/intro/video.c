/*
 * video.c - CVideo, 19cf0-1ac89 in the original: there VESA 1.2 / 2.0 video modes, 640x480 in 65536 colours
 * with a 64 KB window at a0000, scanned twice to get 640x240.
 *
 * The Win32 version draws the same 640x240 picture in memory and shows it in the window of
 * win32/dos_win32.c at the end of each frame.  With one linear buffer the bank switching of the original and its
 * buffer for lines that cross two banks are not needed.
 */
#include "exo.h"

static const char *const s_video_errors[] = {               /* 538c0 */
    "Vesa not present or is not valid!",
    "Can't set up linear video mode!",
    "Can't find specified mode!",
    "Insuficient memory!",
    "Insuficient video card memory!"
};

#define NO_MODE        0xffff

/* 19cf0 */
int CVideo_FrameCount(const CVideo *self)
{
    return self->mode->frames;
}

/* 19cf8 */
CVideo *CVideo_Construct(CVideo *self)
{
    CError_Construct(&self->base, "CVideo", s_video_errors);
    self->prepared = 0;
    self->active = 0;
    self->mode = (VideoMode *)calloc(1, sizeof(VideoMode));
    self->mode->width = NO_MODE;
    self->mode->height = NO_MODE;
    return self;
}

/* 19d80 */
void CVideo_Destruct(CVideo *self)
{
    CVideo_Restore(self);
    free(self->mode);
}

/* 19e20 - "/v": the original lists the video modes of the card */
int CVideo_Setup(CVideo *self, unsigned bpp)
{
    printf("\n%sThere is only one mode in the Win32 version", self->base.name);
    return CVideo_Init(self, 640, 480, bpp, 0, 1);
}

/* 1a194, 1a23c - tweak: half the lines, each shown twice */
int CVideo_Init(CVideo *self, int w, int h, int bpp, int linear, int tweak)
{
    VideoMode *m = self->mode;

    (void)linear;
    if (bpp != 16) {
        self->base.error = 2;
        return 0;
    }
    if (tweak)
        h >>= 1;
    printf("\n%sInitializing %ux%ux16bpp frame buffer\n", self->base.name, w, h);
    m->width = (u16)w;
    m->height = (u16)h;
    m->bpp = (u8)bpp;
    m->bytespp = 2;
    m->pitch = (u16)(w * 2);
    m->frames = 0;
    m->frame_size = m->height * m->pitch;
    /* one line more: spans may be written a few pixels too far */
    m->framebuffer = (u8 *)calloc(1, m->frame_size + m->pitch);
    if (!m->framebuffer) {
        self->base.error = 3;
        return 0;
    }
    self->prepared = 1;
    self->active = 0;
    return 1;
}

/* 1a4a0 */
void CVideo_SetMode(CVideo *self)
{
    if (!self->prepared || self->active)
        return;
    CVideo_EndFrame(self);                          /* inlined */
    self->active = 1;
}

/* 1a654 */
void CVideo_Restore(CVideo *self)
{
    union REGS r;

    if (!self->prepared)
        return;
    free(self->mode->framebuffer);
    self->mode->width = NO_MODE;
    self->mode->height = NO_MODE;
    r.x.ax = 3;
    int86(0x10, &r, &r);
    self->prepared = 0;
    self->active = 0;
}

/* 1a6d8 - the original draws right on the screen and does not wait for the retrace */
void CVideo_EndFrame(CVideo *self)
{
    dos_wait_retrace(1);
    dos_show_frame565((const u16 *)self->mode->framebuffer, self->mode->width, self->mode->height);
    self->mode->frames++;
}

/* 1a794 - never called */
void CVideo_Clear(CVideo *self)
{
    memset(self->mode->framebuffer, 0, self->mode->frame_size);
}

/* 1a850 */
u8 *CVideo_GetPtr(CVideo *self, int x, int y, int lines)
{
    (void)lines;
    return self->mode->framebuffer + y * self->mode->pitch + self->mode->bytespp * x;
}
