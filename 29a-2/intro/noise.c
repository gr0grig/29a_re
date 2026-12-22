/*
 * noise.c - CNoise, 19250-19843, and its line routine at 24660: shows a 565 map
 * as a tinted monochrome picture with television snow.
 */
#include "exo.h"

static const char *const s_noise_errors[] = {               /* 53890 */
    "Not enought mem!", "Invalid map selected!"
};

static const CEffectVtbl s_noise_vtbl = { CNoise_Render, CNoise_Command };

#define RAMP_BIAS 64

static u8 *s_luminance;                 /* 59ca8 - 64K: 565 pixel to luminance * 2 */
/* 59cac - 64 x black, 64 shades, 64 x white: the snow (-64..63) can be added
 * to the luminance without clamping */
static u16 s_ramp[3 * 64];
static int s_random[1024 + 256];        /* 59e2c.  UNCERTAIN: the declared size */
static u16 s_seed = 0x723b;             /* 541b0 */

/* (int)(n * 0.666...) as the FPU does it: with its 64 bit precision a multiple
 * of three falls just below the exact result and is truncated to one less. */
static int TwoThirds(int n)
{
    return (n * 2 - 1) / 3;
}

/* 19250 */
CNoise *CNoise_Construct(CNoise *self, CWindow *win, int start, int end)
{
    int i;

    CEffect_Construct(&self->base, win, start, end);
    CError_Construct(&self->err, "CNoise", s_noise_errors);
    self->level = 0.25f;
    self->source = NULL;
    self->colour[0] = 0x80;
    self->colour[1] = 0x80;
    self->colour[2] = 0x80;
    self->own_table = NULL;
    self->base.vtbl = &s_noise_vtbl;
    memset(s_ramp, 0, 0x80);
    memset(s_ramp + 128, 0xff, 0x80);
    if (!s_luminance) {
        s_luminance = (u8 *)malloc(0x10000);
        for (i = 0; i < 0x10000; i++)
            s_luminance[i] = (u8)(TwoThirds((i & 0x1f) * 2 + (i >> 5 & 0x3f)
                                            + (i >> 11) * 2) & 0x7e);
    }
    CNoise_BuildRamp(self);
    return self;
}

/* 1936c - own_table is never set, so the shared table is not freed */
void CNoise_Destruct(CEffect *effect)
{
    CNoise *self = (CNoise *)effect;

    if (s_luminance && s_luminance == self->own_table)
        free(s_luminance);
    CEffect_Destruct(effect);
}

/* 193b8 */
int CNoise_Command(CEffect *effect, int cmd, void *p1, void *p2, int p3)
{
    CNoise *self = (CNoise *)effect;
    const SeqValue *v = (const SeqValue *)p1;
    const u8 *from, *to;
    CMap *map;
    float a, b;
    int i;

    (void)p3;
    switch (cmd) {
    case CMD_SEQUENCE:
        switch (v->param) {
        case NOISE_SEQ_LEVEL:
            a = *(const float *)v->from;
            b = *(const float *)v->to;
            self->level = (b - a) * v->t + a;
            return 1;
        case NOISE_SEQ_SOURCE:
            map = (CMap *)v->from;
            if (map->width != self->base.window->width ||
                map->height != self->base.window->height)
                return 0;
            self->source = map;
            return 1;
        case NOISE_SEQ_COLOUR:
            from = (const u8 *)v->from;
            to = (const u8 *)v->to;
            for (i = 0; i < 3; i++)
                self->colour[i] = (u8)(from[i] + (int)((to[i] - from[i]) * v->t));
            CNoise_BuildRamp(self);
            return 1;
        }
        return 0;
    case CMD_NOISE_LEVEL:
        self->level = *(const float *)p1;
        return 1;
    case CMD_NOISE_SOURCE:
        map = (CMap *)p1;
        if (map->width != self->base.window->width ||
            map->height != self->base.window->height)
            return 0;
        self->source = map;
        return 1;
    case CMD_NOISE_COLOUR:
        memcpy(self->colour, p1, 3);    /* CNoise_BuildRamp is not called here */
        return 1;
    }
    return CEffect_Command(effect, cmd, p1, p2, 0);
}

/* 24660 - two pixels per turn.  The line starts at a random point of the 256
 * random values. */
static void Noise_Line(u16 *dst, const u16 *src, int width)
{
    const u16 *shades = s_ramp + RAMP_BIAS;
    const u16 *end = dst + width;
    u8 i;

    s_seed = (u16)((s_seed + 0x587) * 0x5d45);
    s_seed = (u16)(s_seed << 2 | s_seed >> 14);
    i = (u8)s_seed;
    do {
        dst[0] = shades[s_luminance[src[0]] / 2 + s_random[i]];
        dst[1] = shades[s_luminance[src[1]] / 2 + s_random[i + 1]];
        i += 2;
        dst += 2;
        src += 2;
    } while (dst < end);
}

/* 1957c */
int CNoise_Render(CEffect *effect)
{
    CNoise *self = (CNoise *)effect;
    CWindow *win = self->base.window;
    int width = win->width, height = win->height;
    POINT pos;

    if (self->source) {
        CNoise_Randomize(self);         /* inlined */
        pos.x = 0;
        for (pos.y = 0; pos.y < height; pos.y++)
            Noise_Line((u16 *)CWindow_GetPtr(win, &pos, 1),
                       (const u16 *)((const u8 *)self->source->data[0]
                                     + pos.y * self->source->pitch
                                     + pos.x * self->source->bytespp),
                       width);
    }
    return CEffect_Render(effect);
}

static u16 Pack565(int b, int g, int r)
{
    return (u16)(b >> 3 | g >> 2 << 5 | r >> 3 << 11);
}

/* 19650 - black to the colour in 32 steps, then the colour to white */
void CNoise_BuildRamp(CNoise *self)
{
    float b = self->colour[0], g = self->colour[1], r = self->colour[2];
    float k;
    int i;

    for (i = 0; i < 32; i++) {
        k = i * 0.03125f;
        s_ramp[RAMP_BIAS + i] = Pack565((int)(b * k), (int)(g * k), (int)(r * k));
    }
    for (; i < 64; i++) {
        k = (32.0f - (64.0f - i)) * 0.03125f;
        s_ramp[RAMP_BIAS + i] = Pack565((int)((256.0f - b) * k + b),
                                        (int)((256.0f - g) * k + g),
                                        (int)((256.0f - r) * k + r));
    }
}

/* 197f0 - more values than Noise_Line can reach (257) */
void CNoise_Randomize(CNoise *self)
{
    int i, n = self->base.window->width + 0x100;

    for (i = 0; i < n; i++)
        s_random[i] = (int)((((rand() & 0xff) >> 1) + -64.0f) * self->level);
}
