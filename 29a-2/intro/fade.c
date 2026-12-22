/*
 * fade.c - CFade, 18620-19240, and its line routines at 243ca-2465f: copies a
 * 565 map to a window while mixing it with a colour or with a second map, or
 * adds it to what is already there.
 */
#include "exo.h"

static const char *const s_fade_errors[] = {                /* 53884 */
    "Not enought mem!", "Invalid fade structure!", "Invalid sequence!"
};

static const CEffectVtbl s_fade_vtbl = { CFade_Render, CFade_Command };

/* 59324 - contribution of the low byte, the high byte and the green field of
 * a 565 pixel.  The green field straddles both bytes, hence the third column.
 * Table 0 is for the first map and table 1 for the second one. */
typedef struct FadeEntry {
    u8  low;            /* blue, by low byte */
    u8  high;           /* red << 3, by high byte */
    u16 green;          /* green << 5, by green value */
} FadeEntry;
static FadeEntry s_fade[2][256];

static int s_clamps_ready;              /* 59b24 */
static u8  s_clamp_blue[64];            /* 59b28 */
static u16 s_clamp_green[128];          /* 59b68 */
static u8  s_clamp_red[64];             /* 59c68 */
static const u8 *s_colour;              /* 541ac - written, never read */

/* --- line routines ----------------------------------------------------------
 * Two pixels per turn, combined into one dword with BSWAP: only even widths. */

/* 243ca */
static void Line_SetColour(const u8 *colour)
{
    s_colour = colour;
}

/* 2453e */
static void Line_Copy(u16 *dst, const u16 *src, const u16 *src2, int width)
{
    (void)src2;
    memcpy(dst, src, (width >> 1) * 4);
}

/* 244c9 */
static void Line_Colour(u16 *dst, const u16 *src, const u16 *src2, int width)
{
    int i;

    (void)src2;
    for (i = 0; i < (width & ~1); i++) {
        u16 p = src[i];

        dst[i] = (u16)((s_fade[0][p & 0xff].low | s_fade[0][p >> 8].high << 8)
                       | s_fade[0][p >> 5 & 0x3f].green);
    }
}

/* 243d0 */
static void Line_Cross(u16 *dst, const u16 *src, const u16 *src2, int width)
{
    int i;

    for (i = 0; i < (width & ~1); i++) {
        u16 p = src[i], q = src2[i];
        u8 low  = (u8)(s_fade[0][p & 0xff].low + s_fade[1][q & 0xff].low);
        u8 high = (u8)(s_fade[0][p >> 8].high + s_fade[1][q >> 8].high);

        dst[i] = (u16)((low | high << 8)
                       | (u16)(s_fade[0][p >> 5 & 0x3f].green
                               + s_fade[1][q >> 5 & 0x3f].green));
    }
}

/* 2454d - saturated addition of the scaled source to the window.  A slip in
 * the original: the green of the second pixel of every pair is computed from
 * the first one, in the source and in the window alike. */
static void Line_Add(u16 *dst, const u16 *src, const u16 *src2, int width)
{
    int i;

    (void)src2;
    for (i = 0; i < (width & ~1); i += 2) {
        u16 green = s_clamp_green[(dst[i] >> 5 & 0x3f)
                                  + s_fade[0][src[i] >> 5 & 0x3f].green];
        int k;

        for (k = i; k < i + 2; k++) {
            u8 blue = (u8)((dst[k] & 0x1f) + s_fade[0][src[k] & 0x1f].low);
            u8 red  = (u8)((dst[k] >> 11) + s_fade[0][src[k] >> 11].high);

            dst[k] = (u16)((s_clamp_blue[blue] | s_clamp_red[red] << 8) | green);
        }
    }
}

/* --- CFade ------------------------------------------------------------------ */

/* 18620 */
CFade *CFade_Construct(CFade *self, CWindow *win, int start, int end)
{
    int i;

    CEffect_Construct(&self->base, win, start, end);
    CError_Construct(&self->err, "CFade", s_fade_errors);
    self->source = NULL;
    self->source2 = NULL;
    self->colour[0] = 0;
    self->colour[1] = 0;
    self->colour[2] = 0;
    self->light_only = 0;
    self->amount = 0;
    self->cross = 0;
    self->light = 0;
    self->base.vtbl = &s_fade_vtbl;
    Line_SetColour(self->colour);
    if (!s_clamps_ready) {
        for (i = 0; i < 32; i++) {
            s_clamp_blue[i] = (u8)i;
            s_clamp_blue[32 + i] = 0x1f;
        }
        for (i = 0; i < 64; i++) {
            s_clamp_green[i] = (u16)(i << 5);
            s_clamp_green[64 + i] = 0x7e0;
        }
        for (i = 0; i < 32; i++) {
            s_clamp_red[32 + i] = 0xf8;
            s_clamp_red[i] = (u8)(i << 3);
        }
        s_clamps_ready = 1;
    }
    return self;
}

/* 1870c */
void CFade_Destruct(CEffect *effect)
{
    CEffect_Destruct(effect);
}

static float Lerp(const SeqValue *v)
{
    float a = *(const float *)v->from, b = *(const float *)v->to;

    return (b - a) * v->t + a;
}

/* 1875c */
int CFade_Command(CEffect *effect, int cmd, void *p1, void *p2, int p3)
{
    CFade *self = (CFade *)effect;
    const SeqValue *v = (const SeqValue *)p1;
    const u8 *from, *to;
    int i;

    (void)p3;
    switch (cmd) {
    case CMD_SEQUENCE:
        switch (v->param) {
        case FADE_SEQ_SOURCE:
            self->source = (CMap *)v->from;
            return 1;
        case FADE_SEQ_SOURCE2:
            self->source2 = (CMap *)v->from;
            return 1;
        case FADE_SEQ_COLOUR:
            from = (const u8 *)v->from;
            to = (const u8 *)v->to;
            for (i = 0; i < 3; i++)
                self->colour[i] = (u8)(from[i] + (int)((to[i] - from[i]) * v->t));
            return 1;
        case FADE_SEQ_AMOUNT:
            self->amount = Lerp(v);
            return 1;
        case FADE_SEQ_CROSS:
            self->cross = Lerp(v);
            return 1;
        case FADE_SEQ_LIGHT:
            self->light_only = 1;
            self->light = Lerp(v);
            return 1;
        }
        return 0;
    case CMD_FADE_SOURCE:
        self->source = (CMap *)p1;
        return 1;
    case CMD_FADE_SOURCE2:
        self->source2 = (CMap *)p1;
        return 1;
    case CMD_FADE_COLOUR:
        memcpy(self->colour, p1, 3);
        return 1;
    case CMD_FADE_AMOUNT:
        self->amount = *(const float *)p1;
        return 1;
    case CMD_FADE_CROSS:
        self->cross = *(const float *)p1;
        return 1;
    case CMD_FADE_LIGHT:
        self->light = *(const float *)p1;
        return 1;
    }
    return CEffect_Command(effect, cmd, p1, p2, 0);
}

/* 1895c */
int CFade_Render(CEffect *effect)
{
    CFade *self = (CFade *)effect;
    int no_cross;

    if (self->source && (!self->light_only || self->light != 0)) {
        no_cross = self->cross == 0 || self->cross == 1.0f;
        if (self->amount == 0 && self->light == 0 && no_cross) {
            self->line = Line_Copy;     /* of source2 if cross is 1 */
        } else {
            if (no_cross && self->light == 0) {
                self->line = Line_Colour;
                self->mode = FADE_COLOUR;
            } else if (self->light == 0) {
                self->mode = FADE_CROSS;
                self->line = Line_Cross;
            } else {
                self->mode = FADE_ADD;
                self->line = Line_Add;
            }
            CFade_BuildTables(self);    /* inlined */
        }
        CFade_DrawLines(self);          /* inlined */
    }
    return CEffect_Render(effect);
}

static int Mix(int target, int i, float amount)
{
    return (int)((target - i) * amount + i);
}

/* 18e2c */
void CFade_BuildTables(CFade *self)
{
    FadeEntry *t;
    int i, pass;

    switch (self->mode) {
    case FADE_COLOUR:
        t = s_fade[0];
        for (i = 0; i < 256; i++) {
            t[i].low  = (u8)Mix(self->colour[0] >> 3, i & 0x1f, self->amount);
            t[i].high = (u8)(Mix(self->colour[2] >> 3, i >> 3, self->amount) << 3);
        }
        for (i = 0; i < 64; i++)
            t[i].green = (u16)(Mix(self->colour[1] >> 2, i, self->amount) << 5);
        break;

    case FADE_CROSS:
        /* 1 - cross for the first map, cross for the second */
        self->cross = 1.0f - self->cross;
        for (pass = 0; pass < 2; pass++) {
            t = s_fade[pass];
            for (i = 0; i < 256; i++) {
                t[i].low  = (u8)(int)((i & 0x1f) * self->cross);
                t[i].high = (u8)((int)((i >> 3) * self->cross) << 3);
            }
            for (i = 0; i < 64; i++)
                t[i].green = (u16)((int)(i * self->cross) << 5);
            self->cross = 1.0f - self->cross;
        }
        break;

    case FADE_ADD:
        /* plain field values here, the clamp tables do the shifting */
        t = s_fade[0];
        for (i = 0; i < 32; i++)
            t[i].low = (u8)(int)(i * self->light);
        for (i = 0; i < 64; i++)
            t[i].green = (u16)(int)(i * self->light);
        for (i = 0; i < 32; i++)
            t[i].high = (u8)(int)(i * self->light);
        break;
    }
}

/* 19150 */
void CFade_DrawLines(CFade *self)
{
    CWindow *win = self->base.window;
    int height = win->height, width = win->width;
    const CMap *map = self->source, *map2 = self->source2;
    const u8 *src2;
    POINT pos;
    u16 *dst;

    if (self->line != Line_Cross && self->cross == 1.0f && map2)
        map = map2;                 /* completely faded to the second map */

    pos.x = 0;
    for (pos.y = 0; pos.y < height; pos.y++) {
        dst = (u16 *)CWindow_GetPtr(win, &pos, 1);
        src2 = NULL;
        if (self->line == Line_Cross)
            src2 = (const u8 *)map2->data[0] + pos.x * map2->bytespp + pos.y * map2->pitch;
        self->line(dst, (const u16 *)((const u8 *)map->data[0] + pos.x * map->bytespp
                                      + pos.y * map->pitch),
                   (const u16 *)src2, width);
    }
}
