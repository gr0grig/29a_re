/*
 * video.c - CVideo, 19cf0-1ac89: VESA 1.2 / 2.0 video modes.
 *
 * With a banked mode the 64 KB window at a0000 is used.  CVideo_GetPtr hands
 * out direct pointers into it as long as the requested lines do not cross a
 * bank; if they do, the caller gets a system memory buffer, and the next
 * GetPtr / EndFrame call copies it to the two banks.
 */
#include "exo.h"
#include "thirdpty.h"

#ifndef __WATCOMC__
#define outp(port, v) outportb(port, v)
#define inp(port)     inportb(port)
#endif

static const char *const s_video_errors[] = {               /* 538c0 */
    "Vesa not present or is not valid!",
    "Can't set up linear video mode!",
    "Can't find specified mode!",
    "Insuficient memory!",
    "Insuficient video card memory!"
};

/* 538d4: what is tried on VBE 1.2 instead of the BIOS mode list */
static const u16 s_vbe12_modes[] = {
    0x100, 0x101, 0x102, 0x103, 0x104, 0x105, 0x106, 0x107, 0x10d, 0x10e, 0x10f,
    0x110, 0x111, 0x112, 0x113, 0x114, 0x115, 0x116, 0x117, 0x118, 0x119, 0x11a,
    0x11b, 0xffff
};

#define NO_MODE        0xffff
#define BANK_SIZE      0x10000L
#define ATTR_SUPPORTED 0x01
#define ATTR_LINEAR    0x80

/* --- VESA BIOS calls ------------------------------------------------------ */

/* 1a9e0 */
static int Vbe_GetInfo(CVideo *self)
{
    DpmiDosBlock block;
    DpmiRealRegs regs;

    if (!Dpmi_AllocDos(&block, sizeof(VbeInfo))) {
        self->base.error = 3;
        return 0;
    }
    memset(&regs, 0, sizeof regs);
    regs.eax = 0x4f00;
    regs.es = block.segment;                        /* di = 0 */
    Dpmi_RealInt(0x10, &regs);
    if ((regs.eax & 0xffff) != 0x4f)
        return 0;                                   /* the block is leaked */
    Dpmi_CopyFromSelector(self->vbe, block.selector, sizeof(VbeInfo));
    return Dpmi_FreeDos(&block) != 0;
}

/* 1aa98 - 1 if the mode exists and the card supports it */
static int Vbe_GetModeInfo(CVideo *self, int mode)
{
    DpmiDosBlock block;
    DpmiRealRegs regs;

    if (mode < 0x100)
        return 0;
    if (!Dpmi_AllocDos(&block, sizeof(VbeModeInfo)))
        return 0;
    memset(&regs, 0, sizeof regs);
    regs.eax = 0x4f01;
    regs.ecx = mode;
    regs.es = block.segment;
    Dpmi_RealInt(0x10, &regs);
    if ((regs.eax & 0xffff) != 0x4f)
        return 0;
    Dpmi_CopyFromSelector(self->mode_info, block.selector, sizeof(VbeModeInfo));
    if (!Dpmi_FreeDos(&block))
        return 0;
    return (self->mode_info->attributes & ATTR_SUPPORTED) != 0;
}

/* 1ab6c */
static int Vbe_GetMode(void)
{
    union REGS in, out;

    in.x.ax = 0x4f03;
    int86(0x10, &in, &out);
    return out.x.bx;
}

/* 1ab98 */
static void Vbe_SetMode(int mode)
{
    union REGS in, out;

    in.x.ax = 0x4f02;
    in.x.bx = (u16)mode;
    int86(0x10, &in, &out);
}

/* 1abc0 */
static void Vbe_SetBank(CVideo *self, int bank)
{
    union REGS in, out;

    self->mode->bank = (u8)bank;
    in.x.ax = 0x4f05;
    in.x.bx = 0;                                    /* set window A */
    in.x.dx = (u16)(bank << self->mode->bank_shift);
    int86(0x10, &in, &out);
}

/* 1ac08 - never called */
void Vbe_SetLineLength(CVideo *self, int bytes)
{
    union REGS in, out;

    (void)self;
    in.x.ax = 0x4f06;
    in.x.bx = 2;
    in.x.cx = (u16)bytes;
    int86(0x10, &in, &out);
}

/* 1ac3c - never called */
void Vbe_SetDisplayStart(CVideo *self, int line, int pixel)
{
    union REGS in, out;

    (void)self;
    in.x.ax = 0x4f07;
    in.x.bx = 0;
    in.x.cx = (u16)pixel;
    in.x.dx = (u16)line;
    int86(0x10, &in, &out);
}

/* 1ac74 - CRTC register 9, bit 7: every line is displayed twice */
static void Crtc_DoubleScan(void)
{
    outp(0x3d4, 9);
    outp(0x3d5, inp(0x3d5) | 0x80);
}

/* --- CVideo --------------------------------------------------------------- */

/* 19cf0 */
int CVideo_FrameCount(const CVideo *self)
{
    return self->mode->frames;
}

/* 19cf8 */
CVideo *CVideo_Construct(CVideo *self)
{
    CError_Construct(&self->base, "CVideo", s_video_errors);
    self->split_pending = 0;
    self->split_buffer = NULL;
    self->prepared = 0;
    self->active = 0;
    self->mode = (VideoMode *)malloc(sizeof(VideoMode));
    self->vbe = (VbeInfo *)malloc(sizeof(VbeInfo));
    self->mode_info = (VbeModeInfo *)malloc(sizeof(VbeModeInfo));
    self->mode->width = NO_MODE;
    self->mode->height = NO_MODE;
    self->mode->old_mode = -1;
    return self;
}

/* 19d80 */
void CVideo_Destruct(CVideo *self)
{
    CVideo_Restore(self);                           /* inlined */
    free(self->vbe);
    free(self->mode_info);
    free(self->mode);
}

static const u16 *Mode_List(const CVideo *self)
{
    if (self->vbe->version < 0x200)
        return s_vbe12_modes;
    return (const u16 *)Dpmi_RealToLinear(self->vbe->mode_list);
}

/* 19e20 - "/v": lets the user pick a mode of the given depth */
int CVideo_Setup(CVideo *self, unsigned bpp)
{
    u16 modes[64];
    const u16 *list;
    int n, choice, linear, tweak, key;

    if (!Vbe_GetInfo(self) || self->vbe->version < 0x102) {
        self->base.error = 0;
        return 0;
    }
    printf("\n%sVesa version: %d.%d", self->base.name, self->vbe->version >> 8,
           self->vbe->version & 0xff);
    printf("\n%sOEM String: %s", self->base.name,
           (const char *)Dpmi_RealToLinear(self->vbe->oem_string));
    printf("\n\n%sAvalible 16bpp modes: \n", self->base.name);

    n = 0;
    for (list = Mode_List(self); *list != 0xffff; list++)
        if (Vbe_GetModeInfo(self, (s16)*list) && self->mode_info->bpp == bpp) {
            modes[n] = *list;
            if (n % 4 == 0)
                printf("\n");
            printf("\t%d:%ux%u", n, self->mode_info->width, self->mode_info->height);
            n++;
        }
    modes[n] = 0xffff;

    printf("\n\n%sSelect screen mode: ", self->base.name);
    scanf("%d", &choice);                           /* cin >> in the original */
    if (choice < 0 || choice > n - 1) {
        self->base.error = 2;
        return 0;
    }
    if (!Vbe_GetModeInfo(self, (s16)modes[choice]) || self->mode_info->bpp != bpp)
        return 0;
    linear = (self->mode_info->attributes & ATTR_LINEAR) != 0;

    tweak = 0;
    if (self->vbe->version < 0x200) {
        printf("\n%sTweak Y screen resolution? (y/N): ", self->base.name);
        key = getchar();
        putchar(key);
        if (key == 'y' || key == 'Y')
            tweak = 1;
    }
    return CVideo_Prepare(self, modes[choice], linear, tweak) != 0;
}

/* 1a194 - the result of CVideo_Prepare is ignored */
int CVideo_Init(CVideo *self, int w, int h, int bpp, int linear, int tweak)
{
    const u16 *list;

    if (!Vbe_GetInfo(self) || self->vbe->version < 0x102) {
        self->base.error = 0;
        return 0;
    }
    for (list = Mode_List(self); *list != 0xffff; list++)
        if (Vbe_GetModeInfo(self, (s16)*list) && self->mode_info->width == (u16)w &&
            self->mode_info->height == (u16)h && self->mode_info->bpp == (u8)bpp) {
            CVideo_Prepare(self, *list, linear, tweak);
            return 1;
        }
    self->base.error = 2;
    return 0;
}

/* 1a23c - fills in self->mode from the mode information just read; the mode
 * itself is set later by CVideo_SetMode */
int CVideo_Prepare(CVideo *self, int mode, int linear, int tweak)
{
    VideoMode *m = self->mode;
    VbeModeInfo *info = self->mode_info;

    self->tweak = tweak;
    if (tweak)
        info->height >>= 1;
    printf("\n%sInitializing %ux%ux16bpp %s frame buffer mode\n", self->base.name,
           info->width, info->height, linear ? "linear" : "windowed");

    m->width = info->width;
    m->height = info->height;
    m->bpp = info->bpp;
    m->mode = mode;
    m->pitch = info->pitch;
    m->reserved = 0;
    m->display_start = 0;
    m->frames = 0;
    m->frame_size = m->height * m->pitch;
    if (m->old_mode == -1)
        m->old_mode = Vbe_GetMode();
    switch (info->bpp) {
    case 8:
        m->bytespp = 1;
        break;
    case 15: case 16:
        m->bytespp = 2;
        break;
    case 24:
        m->bytespp = 3;
        break;
    case 32:
        m->bytespp = 4;
        break;
    }

    if (linear && (info->attributes & ATTR_LINEAR)) {
        m->linear = 1;
        m->framebuffer = (u8 *)Dpmi_MapPhysical(info->lfb_physical,
                                                (u32)self->vbe->total_memory << 16);
        if (!m->framebuffer) {
            self->base.error = 1;
            return 0;
        }
        m->bank = 0xff;
        m->bank_shift = 0xff;
        self->prepared = 1;
        self->active = 0;
    } else {
        m->linear = 0;
        m->framebuffer = (u8 *)0xa0000;
        m->bank = 0;
        m->bank_shift = 0;
        while ((0x40 >> m->bank_shift) != info->win_granularity)
            m->bank_shift++;
        self->prepared = 1;
        self->active = 0;
        self->split_buffer = (u8 *)malloc(m->pitch << 4);
        memset(self->split_buffer, 0, m->pitch);    /* only the first line */
    }
    return 1;
}

/* Copies the buffer handed out for lines that cross two banks.  Inlined in
 * CVideo_SetMode, CVideo_EndFrame and CVideo_GetPtr. */
static void Flush_Split(CVideo *self)
{
    int first;

    if (!self->split_pending)
        return;
    first = BANK_SIZE - self->split_start;
    memcpy(self->mode->framebuffer + self->split_start, self->split_buffer, first);
    Vbe_SetBank(self, self->mode->bank + 1);
    memcpy(self->mode->framebuffer, self->split_buffer + first, self->split_end);
    self->split_pending = 0;
}

/* 1a4a0 */
void CVideo_SetMode(CVideo *self)
{
    if (!self->prepared || self->active)
        return;
    if (!self->mode->linear) {
        Vbe_SetMode(self->mode->mode);
        Vbe_SetBank(self, self->mode->bank);
    } else {
        Vbe_SetMode(self->mode->mode | 0x4000);
    }
    if (self->tweak)
        Crtc_DoubleScan();
    CVideo_EndFrame(self);                          /* inlined */
    self->active = 1;
}

/* 1a654 */
void CVideo_Restore(CVideo *self)
{
    if (self->mode->old_mode == -1)
        return;
    self->mode->width = NO_MODE;
    self->mode->height = NO_MODE;
    if (self->split_buffer)
        free(self->split_buffer);
    if (self->mode->linear)
        Dpmi_Unmap(self->mode->framebuffer);
    Vbe_SetMode(self->mode->old_mode);
    self->mode->old_mode = -1;
    self->prepared = 0;
    self->active = 0;
}

/* 1a6d8 - there is no page flipping and no wait for the retrace */
void CVideo_EndFrame(CVideo *self)
{
    Flush_Split(self);
    self->mode->frames++;
}

/* 1a794 - never called */
void CVideo_Clear(CVideo *self)
{
    int pos = self->mode->display_start;
    int end = pos + self->mode->frame_size;
    int stop;

    if (self->mode->linear) {
        memset(self->mode->framebuffer, 0, end - pos);
        return;
    }
    while (pos < end) {
        stop = ((pos >> 16) + 1) << 16;
        if (stop > end)
            stop = end;
        Vbe_SetBank(self, pos >> 16);
        memset(self->mode->framebuffer + (pos & 0xffff), 0, stop - pos);
        pos = stop;
    }
}

/* 1a850 - valid until the next call of any CVideo method */
u8 *CVideo_GetPtr(CVideo *self, int x, int y, int lines)
{
    VideoMode *m = self->mode;
    int bank, end_bank;

    Flush_Split(self);
    self->split_start = y * m->pitch + m->bytespp * x + m->display_start;
    self->split_end = self->split_start + m->pitch * lines;
    if (!m->linear) {
        bank = self->split_start >> 16;
        end_bank = self->split_end >> 16;
        self->split_start &= 0xffff;
        if (m->bank != bank)
            Vbe_SetBank(self, bank);
        if (bank != end_bank) {
            self->split_end &= 0xffff;
            self->split_pending = 1;
            return self->split_buffer;
        }
    }
    return m->framebuffer + self->split_start;
}
