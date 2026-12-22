/*
 * rotozoom.c - CRotozoom, 17680-18613 and the inner loop at 241b8: a rotating
 * and zooming 256x256 565 texture that fills the whole window.
 */
#include <math.h>
#include "exo.h"

static const char *const s_rotozoom_errors[] = {            /* 53878 */
    "Can't read maps!", "Not enought mem!", "Invalid map size!"
};

static const CEffectVtbl s_rotozoom_vtbl = { CRotozoom_Render, CRotozoom_Command };

/* 17680 */
CRotozoom *CRotozoom_Construct(CRotozoom *self, CWindow *win, int start, int end,
                               int polarity)
{
    CEffect_Construct(&self->base, win, start, end);
    CError_Construct(&self->err, "CRotozoom", s_rotozoom_errors);
    self->texture = NULL;
    self->mask = NULL;
    self->blocks = NULL;
    self->angle = 0;
    self->spin = 1.5707964f;
    self->zoom = 1.0f;
    self->zoom_speed = 0.01f;
    self->threshold = 0.2f;
    self->speed_x = 0;
    self->speed_y = 0;
    self->centre_x = 0;
    self->centre_y = 0;
    self->base.vtbl = &s_rotozoom_vtbl;
    self->polarity = polarity;
    return self;
}

/* 1771c */
void CRotozoom_Destruct(CEffect *effect)
{
    CRotozoom *self = (CRotozoom *)effect;

    if (self->blocks)
        free(self->blocks);
    CEffect_Destruct(effect);
}

static float Lerp(const SeqValue *v)
{
    float a = *(const float *)v->from, b = *(const float *)v->to;

    return (b - a) * v->t + a;
}

/* 1777c */
int CRotozoom_Command(CEffect *effect, int cmd, void *p1, void *p2, int p3)
{
    CRotozoom *self = (CRotozoom *)effect;
    const SeqValue *v = (const SeqValue *)p1;
    CMap *map;

    (void)p3;
    switch (cmd) {
    case CMD_SEQUENCE:
        switch (v->param) {
        case ROTO_SEQ_TEXTURE:
            map = (CMap *)v->from;
            if (map->width != 256 || map->height != 256)
                return 0;
            self->texture = map;
            return 1;
        case ROTO_SEQ_MASK:
            map = (CMap *)v->from;
            if (map == self->mask)
                return 1;
            if (map->width != self->base.window->width ||
                map->height != self->base.window->height)
                return 0;
            if (self->blocks)
                free(self->blocks);
            self->blocks = (RotoBlock *)malloc(map->width * map->height / 4
                                               * sizeof(RotoBlock));
            if (!self->blocks)
                return 0;
            self->mask = map;
            CRotozoom_BuildBlocks(self);
            return 1;
        case ROTO_SEQ_SPIN:
            self->spin = Lerp(v);
            return 1;
        case ROTO_SEQ_ZOOM:
            self->zoom = Lerp(v);
            return 1;
        case ROTO_SEQ_SPEED_X:
            self->speed_x = Lerp(v);
            return 1;
        case ROTO_SEQ_SPEED_Y:
            self->speed_y = Lerp(v);
            return 1;
        }
        return 0;

    case CMD_ROTO_MAPS:
        self->texture = (CMap *)p1;
        self->mask = (CMap *)p2;
        if (self->texture->width != 256 || self->texture->height != 256 ||
            self->mask->width != self->base.window->width ||
            self->mask->height != self->base.window->height) {
            self->err.error = 2;
            return 0;
        }
        if (self->blocks)
            free(self->blocks);
        self->blocks = (RotoBlock *)malloc(self->mask->height * self->base.window->width
                                           / 4 * sizeof(RotoBlock));
        if (!self->blocks)
            return 0;
        CRotozoom_BuildBlocks(self);
        return 1;

    case CMD_ROTO_SPIN:
        self->spin = *(const float *)p1;
        return 1;
    case CMD_ROTO_ZOOM_SPEED:
        self->zoom_speed = *(const float *)p1;
        return 1;
    case CMD_ROTO_CENTRE:
        self->centre_x = ((const int *)p1)[0];
        self->centre_y = ((const int *)p1)[1];
        return 1;
    case CMD_ROTO_THRESHOLD:
        self->threshold = *(const float *)p1;
        return 1;
    }
    return CEffect_Command(effect, cmd, p1, p2, 0);
}

/* 242ed and 24353 are fragments of the inner loop below, "four pixels of
 * lines 0-2" and "four pixels of line 3 and on to the next block".  They end
 * with a jump back into it and are never called. */
static void Block_Line(void) { }
static void Block_Last_Line(void) { }

/* 17a2c - meant to choose a drawing routine per group of four pixels, from
 * which of them pass the mask.  In this build all 16 cases of the switch give
 * the same routine, and the inner loop does not even read the table: the mask
 * has no effect. */
void CRotozoom_BuildBlocks(CRotozoom *self)
{
    const u16 *pixels = (const u16 *)self->mask->data[0];
    int width = self->mask->width;
    u8 limit_rb = (u8)(int)(self->threshold * 31.0f);
    u8 limit_g  = (u8)(int)(self->threshold * 61.0f);
    int x, y, i, bits;

    for (y = 0; y < self->mask->height; y++)
        for (x = 0; x < self->mask->width; x += 4) {
            bits = 0;
            for (i = 0; i < 4; i++) {
                u16 p = pixels[y * width + x + i];
                u8 b = (u8)(p & 0x1f);
                u8 g = (u8)(p >> 8 << 3 & 0x3f);    /* sic: 3 low bits of 6 are lost */
                u8 r = (u8)(p >> 11);

                if (self->polarity ? b >= limit_rb && g >= limit_g && r >= limit_rb
                                   : b <  limit_rb && g <  limit_g && r <  limit_rb)
                    bits |= 1 << i;
            }
            switch (bits) {     /* 0-15, all alike */
            default:
                self->blocks[(y * width + x) / 4].draw =
                    (y & 3) == 3 ? Block_Last_Line : Block_Line;
            }
        }
}

/* --- drawing --------------------------------------------------------------- */

/* A pair (row, column) of 16.16 numbers spread over two registers:
 *   d = fraction of column << 16 | integer part of row
 *   b = fraction of row    << 16 | integer part of column
 * so that each addition gets the carry of the other fraction from the carry
 * flag, and the texel index is just DL * 256 + BL.  The fraction of the row is
 * kept one step ahead. */
#define PACK_D(row, col) (((u32)(col) << 16) | (((u32)(row) >> 16) & 0xffff))
#define PACK_B(row, col) (((u32)(row) << 16) | (((u32)(col) >> 16) & 0xffff))
#define MIX(high, low)   (((high) & 0xffff0000UL) | ((low) & 0xffff))

/* x86 ADC: a += v + carry, updating carry */
#define ADC(a, v) do {                                  \
        u32 v_ = (v), s_ = (a) + v_;                    \
        int c_ = s_ < v_;                               \
        s_ += carry;                                    \
        if (carry && s_ == 0) c_ = 1;                   \
        (a) = s_; carry = c_;                           \
    } while (0)

/* 54168-54197 */
static struct {
    const u16 *texture;
    int        dst_line;        /* to the next line of a block */
    int        dst_block;       /* from its last line to the next block */
    u32        step_d, step_b;          /* one pixel to the right */
    u32        line_b0;                 /* fourth pixel: first half of a new line */
    u32        line_d, line_b;          /* next line, three pixels back */
    u32        last_b;                  /* same, before going to the next block */
    u32        block_d, block_b;        /* four lines up, one block right */
    u16        blocks, blocks_left;
} s_roto;

/* 241b8 - four lines, in blocks of 4x4 pixels to be kind to the cache.  The
 * second argument (the table of CRotozoom_BuildBlocks) is not used. */
static void Draw_Four_Lines(u8 *dst, const RotoBlock *blocks, const int start[2])
{
    const u16 *tex = s_roto.texture;
    u32 d = PACK_D(start[0], start[1]);
    u32 b = PACK_B(start[0], start[1]);
    u32 add = s_roto.step_b & 0xffff0000UL;
    int carry, line;

    (void)blocks;
    s_roto.blocks_left = s_roto.blocks;
    b += add;
    carry = b < add;
#define TEXEL() tex[(d & 0xff) << 8 | (b & 0xff)]
#define STEP(vd, vb) (ADC(d, vd), ADC(b, vb))
    do {
        for (line = 0; line < 4; line++) {
            u16 *p = (u16 *)dst;
            u32 row;

            /* the row is stepped between the two halves of the index fetch */
#define PIXEL(n, vd, vb) \
            row = d & 0xff; \
            ADC(d, vd); \
            p[n] = tex[row << 8 | (b & 0xff)]; \
            ADC(b, vb)

            PIXEL(0, s_roto.step_d, s_roto.step_b);
            PIXEL(1, s_roto.step_d, s_roto.step_b);
            PIXEL(2, s_roto.step_d, s_roto.line_b0);
            PIXEL(3, s_roto.line_d, line < 3 ? s_roto.line_b : s_roto.last_b);
            if (line < 3)
                dst += s_roto.dst_line;
        }
        ADC(d, s_roto.block_d);
        ADC(b, s_roto.block_b);
        dst += s_roto.dst_block;
    } while (--s_roto.blocks_left);
}

/* 1839c - dy, dx and start are (row, column) in 16.16.  Only whole groups of
 * four lines are drawn; start is advanced. */
void CRotozoom_Draw(CRotozoom *self, const POINT *size, const int dy[2],
                    const int dx[2], int start[2])
{
    const RotoBlock *blocks = self->blocks;
    int bytespp = self->base.window->bytespp;
    int line[2], block[2];
    u32 line_b, block_b;
    POINT pos;

    s_roto.texture = (const u16 *)self->texture->data[0];
    s_roto.blocks = (u16)(size->x / 4);
    s_roto.step_d = PACK_D(dx[0], dx[1]);
    s_roto.step_b = PACK_B(dx[0], dx[1]);

    line[0] = dy[0] - dx[0] * 3;
    line[1] = dy[1] - dx[1] * 3;
    line_b = PACK_B(line[0], line[1]);
    s_roto.line_d = PACK_D(line[0], line[1]);
    s_roto.line_b0 = MIX(line_b, s_roto.step_b);
    s_roto.line_b = MIX(s_roto.step_b, line_b);

    block[0] = dx[0] * 4 - dy[0] * 4;
    block[1] = dx[1] * 4 - dy[1] * 4;
    block_b = PACK_B(block[0], block[1]);
    s_roto.block_d = PACK_D(block[0], block[1]);
    s_roto.last_b = MIX(block_b, line_b);
    s_roto.block_b = MIX(s_roto.step_b, block_b);

    s_roto.dst_line = size->x * bytespp;
    s_roto.dst_block = bytespp * 4 - s_roto.dst_line * 3;

    pos.x = 0;
    pos.y = 0;
    if (size->y <= 0)
        return;
    do {
        Draw_Four_Lines(CWindow_GetPtr(self->base.window, &pos, 4), blocks, start);
        start[0] += dy[0] * 4;
        start[1] += dy[1] * 4;
        blocks += self->mask->width / 4;
        if (pos.y + 8 > size->y)
            break;
        pos.y += 4;
    } while (pos.y < size->y);
}

/* 17e08 */
int CRotozoom_Render(CEffect *effect)
{
    CRotozoom *self = (CRotozoom *)effect;
    POINT size;
    float aspect, s, c, row_dx, row_dy, col_dy;
    /* these stay in FPU registers in the original; as float the 16.16 start
     * position would lose its low bits */
    double seconds, scale, col_dx, half_w, half_h, row, col;
    int start[2], dx[2], dy[2];

    if (self->texture && self->mask) {
        size.x = self->base.window->width;
        size.y = self->base.window->height;
        aspect = (float)((double)size.x / size.y * 0.75);    /* pixels are not square in 640x240 */

        s = (float)sin(self->angle);
        c = (float)cos(self->angle);
        seconds = CEffect_Elapsed(effect) * SECONDS_PER_TICK;

        /* the motion follows the angle; only the vertical one is scaled by
         * the zoom.  The result is truncated to whole texels every frame. */
        self->angle = (float)(self->angle + seconds * self->spin);
        self->centre_x = (int)(-(double)s * self->speed_x + self->centre_x);
        self->centre_y = (int)(-(double)c * self->speed_y * self->zoom + self->centre_y);

        /* one texture height per window height at zoom 1 */
        scale  = (double)self->texture->height / size.y / aspect;
        row_dx = (float)(s * scale * self->zoom);
        row_dy = (float)(c * scale * aspect * self->zoom);
        col_dx = c * scale * self->zoom;
        col_dy = (float)-(s * scale * aspect * self->zoom);

        /* rotate around the centre of the window */
        half_w = -size.x / 2;
        half_h = -size.y / 2;
        row = half_h * row_dy + half_w * row_dx + self->texture->height / 2
            + self->centre_y;
        col = half_w * (float)col_dx + half_h * col_dy + self->texture->width / 2
            + self->centre_x;

        start[0] = (int)(row * 65536.0);
        start[1] = (int)(col * 65536.0);
        dx[0] = (int)(row_dx * 65536.0);
        dx[1] = (int)(col_dx * 65536.0);
        dy[0] = (int)(row_dy * 65536.0);
        dy[1] = (int)(col_dy * 65536.0);
        CRotozoom_Draw(self, &size, dy, dx, start);     /* inlined */
    }
    return CEffect_Render(effect);
}
