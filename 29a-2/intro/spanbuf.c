/*
 * spanbuf.c - span buffer ("S-buffer") hidden surface removal, 20dc0-21978,
 * the triangle scan converter that feeds it, 23010, and the texture mapper
 * that empties it, 240a0.
 *
 * Faces are drawn front to back.  For every screen line the intervals that are
 * already covered are kept in a list, and of each new span only the parts that
 * fall in the holes are painted: no pixel is written twice.
 */
#include "engine3d.h"

/* --- texture mapper -------------------------------------------------------- */

u8 *g_span_line;                            /* 54150 */

/* 240a0 - texture coordinates wrap at 256.
 *
 * The original walks both coordinates with two registers and ADC,
 *     row = frac(v) : int(u)       column = frac(u) : int(v)
 * so the carry out of one fraction enters the integer part of the other
 * coordinate with the next addition.  The column has its fraction advanced
 * once in advance, which makes up for the order.  The same trick as in the
 * rotozoom; kept literally because the rounding depends on it. */
void Span_DrawTextured(Span *span)
{
    int n = span->x1 - span->x0 + 1;
    int du, dv, i;
    u32 row, column, row_step, column_step;
    unsigned __int64 sum;
    unsigned carry;
    u16 *dst;

    if (n <= 0)
        return;
    dst = (u16 *)g_span_line + span->x0;
    if (span->flags & SPAN_GRADIENTS) {
        du = span->step.u;
        dv = span->step.v;
    } else {
        du = (span->t1.u - span->t0.u) / n;
        dv = (span->t1.v - span->t0.v) / n;
    }
    row_step    = (u32)dv << 16 | (du >> 16 & 0xffff);
    column_step = (u32)du << 16 | (dv >> 16 & 0xffff);
    row    = (u32)span->t0.v << 16 | (span->t0.u >> 16 & 0xffff);
    column = (u32)span->t0.u << 16 | (span->t0.v >> 16 & 0xffff);

    sum = (unsigned __int64)column + (column_step & 0xffff0000UL);
    column = (u32)sum;
    carry = (unsigned)(sum >> 32);
    /* the original writes the pixels in pairs, as one dword */
    for (i = 0; i < n; i++) {
        dst[i] = span->texture[(row & 0xff) << 8 | (column & 0xff)];
        sum = (unsigned __int64)row + row_step + carry;
        row = (u32)sum;
        carry = (unsigned)(sum >> 32);
        sum = (unsigned __int64)column + column_step + carry;
        column = (u32)sum;
        carry = (unsigned)(sum >> 32);
    }
}

/* --- span buffer ----------------------------------------------------------- */

/* 20dc0 */
SpanBuffer *SpanBuffer_Construct(SpanBuffer *self)
{
    self->pool = NULL;
    self->interval_pool = NULL;
    self->lines = NULL;
    return self;
}

/* 20dd8 */
void SpanBuffer_Destruct(SpanBuffer *self)
{
    SpanBuffer_Free(self);                  /* a second copy of the code */
}

/* 20e10 */
int SpanBuffer_Init(SpanBuffer *self, int height, int max_spans, int max_intervals)
{
    self->lines = (Span **)malloc(height * sizeof(Span *));
    self->span_count = 0;
    self->height = height;
    self->pool = (Span *)malloc(max_spans * sizeof(Span));
    self->interval_count = 0;
    self->interval_pool = (Interval *)malloc(max_intervals * sizeof(Interval));
    return self->lines && self->pool && self->interval_pool;
}

/* 20e70 */
void SpanBuffer_Free(SpanBuffer *self)
{
    if (self->pool)
        free(self->pool);
    if (self->lines)
        free(self->lines);
    if (self->interval_pool)
        free(self->interval_pool);
}

/* 20ea4 */
void SpanBuffer_Clear(SpanBuffer *self)
{
    int i;

    self->span_count = 0;
    for (i = 0; i < self->height; i++)
        self->lines[i] = NULL;
}

/* 21850 - draws the part x0..x1 of a span */
static void SpanBuffer_DrawClipped(SpanBuffer *self, int x0, int x1, Span *span)
{
    Span *part = &self->clipped;
    int n = span->x1 - span->x0 + 1;
    int left, right;

    if (!(span->flags & SPAN_GRADIENTS) && n > 0) {
        span->step.u = (span->t1.u - span->t0.u) / n;
        span->step.v = (span->t1.v - span->t0.v) / n;
        span->flags |= SPAN_GRADIENTS;
    }
    part->flags = SPAN_GRADIENTS;
    part->x0 = (u16)x0;
    part->x1 = (u16)x1;
    part->texture = span->texture;
    left = x0 - span->x0;
    right = span->x1 - x1;
    part->t0.u = span->t0.u + span->step.u * left;
    part->t0.v = span->t0.v + span->step.v * left;
    /* sic, the sign should be minus; harmless, the mapper uses the step */
    part->t1.u = span->t1.u + span->step.u * right;
    part->t1.v = span->t1.v + span->step.v * right;
    part->step = span->step;
    span->draw(part);
}

/* 21940 - new interval between two others (either may be NULL).  The counter
 * is advanced first: the second element of the pool is never used... and the
 * last one could be past its end. */
static void SpanBuffer_InsertInterval(SpanBuffer *self, const Span *span,
                                      Interval *prev, Interval *next)
{
    Interval *iv = &self->interval_pool[++self->interval_count];

    iv->x0 = span->x0;
    iv->x1 = span->x1;
    if (prev)
        prev->next = iv;
    else
        self->covered = iv;
    iv->next = next;
}

/* One span against the intervals of its line. */
static void SpanBuffer_AddSpan(SpanBuffer *self, Span *span)
{
    Interval *prev = NULL, *cur = self->covered;
    int left, right;

    if (span->x0 > span->x1)
        return;

    while (cur->x0 <= span->x0) {
        if (span->x1 <= cur->x1)
            return;                             /* hidden */
        if (cur->x1 >= span->x0 - 1) {
            /* overlaps or touches the end of cur: stretch it */
            prev = cur;
            right = prev->x1;
            for (;;) {
                cur = cur->next;
                if (!cur || span->x1 + 1 < cur->x0) {
                    prev->x1 = span->x1;
                    prev->next = cur;
                    SpanBuffer_DrawClipped(self, right + 1, prev->x1, span);
                    return;
                }
                SpanBuffer_DrawClipped(self, right + 1, cur->x0 - 1, span);
                if (span->x1 <= cur->x1) {
                    prev->x1 = cur->x1;
                    prev->next = cur->next;
                    return;
                }
                right = cur->x1;
            }
        }
        prev = cur;
        cur = cur->next;
        if (!cur) {
            /* right of everything */
            SpanBuffer_InsertInterval(self, span, prev, NULL);
            span->draw(span);
            return;
        }
    }

    /* cur is the first interval that starts to the right of the span */
    left = span->x0;
    do {
        if (span->x1 + 1 < cur->x0)
            break;
        SpanBuffer_DrawClipped(self, left, cur->x0 - 1, span);
        if (span->x1 <= cur->x1) {
            cur->x0 = span->x0;
            if (prev)
                prev->next = cur;
            else
                self->covered = cur;
            return;
        }
        left = cur->x1 + 1;
        cur = cur->next;
    } while (cur);
    SpanBuffer_InsertInterval(self, span, prev, cur);
    SpanBuffer_DrawClipped(self, left, span->x1, span);
}

/* 211dc - one line; first is any span of its ring.  The compiler inlined it in
 * the function below, so this copy is never called. */
void SpanBuffer_RenderLine(SpanBuffer *self, Span *first)
{
    Span *start = first, *span;

    while (start->x1 < start->x0) {
        start = start->next;
        if (start == first)
            return;                             /* nothing to draw */
    }
    self->interval_count = 1;
    self->covered = &self->interval_pool[0];
    self->covered->x0 = start->x0;
    self->covered->x1 = start->x1;
    self->covered->next = NULL;
    start->draw(start);
    for (span = start->next; span != start; span = span->next)
        SpanBuffer_AddSpan(self, span);
}

/* 20ed8 */
void SpanBuffer_Render(SpanBuffer *self, CWindow *win)
{
    POINT pos;
    int y;

    for (y = 0; y < self->height; y++) {
        if (!self->lines[y])
            continue;
        pos.x = 0;
        pos.y = y;
        g_span_line = CWindow_GetPtr(win, &pos, 1);
        SpanBuffer_RenderLine(self, self->lines[y]);
    }
}

/* --- triangles ------------------------------------------------------------- */

#define ONE 0x10000

const RasterizerVtbl g_rasterizer_vtbl = { Rasterizer_DrawFace };       /* 52fa0 */

/* What is interpolated down an edge. */
typedef struct EdgeValue {
    int x, z, u, v;
} EdgeValue;

static void Edge_Load(EdgeValue *e, const Vertex *v, const TexCoord *t)
{
    e->x = v->sx;
    e->z = v->sz;
    e->u = t->u;
    e->v = t->v;
}

static void Edge_Slope(EdgeValue *e, const Vertex *a, const TexCoord *ta,
                       const Vertex *b, const TexCoord *tb, int dy)
{
    if (dy < ONE) {
        e->x = e->z = e->u = e->v = 0;
        return;
    }
    e->x = Fixed_Div(b->sx - a->sx, dy);
    e->z = Fixed_Div(b->sz - a->sz, dy);
    e->u = Fixed_Div(tb->u - ta->u, dy);
    e->v = Fixed_Div(tb->v - ta->v, dy);
}

static void Edge_Step(EdgeValue *e, const EdgeValue *slope)
{
    e->x += slope->x;
    e->z += slope->z;
    e->u += slope->u;
    e->v += slope->v;
}

/* Appends a span to the ring of its line.  Inlined four times. */
static Span *Emit(SpanBuffer *buf, int y, const EdgeValue *l, const EdgeValue *r,
                  const u16 *texture)
{
    Span *s = &buf->pool[buf->span_count++];
    Span *first = buf->lines[y];

    s->flags = 0;
    if (first) {
        first->prev->next = s;
        s->prev = first->prev;
        s->next = first;
        first->prev = s;
    } else {
        s->prev = s->next = s;
        buf->lines[y] = s;
    }
    s->x0 = (u16)(l->x >> 16);
    s->x1 = (u16)(r->x >> 16);
    s->z0 = l->z >> 16;
    s->z1 = r->z >> 16;
    s->t0.u = l->u;
    s->t0.v = l->v;
    s->t1.u = r->u;
    s->t1.v = r->v;
    s->draw = Span_DrawTextured;
    s->texture = texture;
    return s;
}

/* Last line of an edge, exclusive: rounded down by half a line when the edge
 * is not taller than that. */
static int Edge_End(int y_end, int y_start)
{
    if ((int)((y_end & 0xffff0000UL) - y_start) < 0x8001)
        y_end -= 0x8000;
    return y_end >> 16;
}

/* 23010 - only the first three vertices are used: quads were not finished.
 * There is no clipping of any kind; the scene has to fit in the window. */
void Rasterizer_DrawFace(Rasterizer *self, Face *face, SpanBuffer *buf)
{
    int top = 0, mid = 1, bottom = 2, i;
    int y_top = face->v[0]->sy >> 16, y_mid = face->v[1]->sy >> 16;
    int y_bottom = face->v[2]->sy >> 16;
    const Vertex *a, *b, *c;
    const TexCoord *ta, *tb, *tc;
    const u16 *texture;
    int dy_upper, dy_lower, dy_long, long_is_left, y, end;
    EdgeValue slope_long, slope_upper, slope_lower, left, right;
    const EdgeValue *step_left, *step_right;

    (void)self;

    /* sort by line; on the same line, by x */
    if (y_bottom < y_top) {
        top = 2;
        bottom = 0;
        i = y_top;
        y_top = y_bottom;
        y_bottom = i;
    }
    if (y_mid < y_top || (y_mid == y_top && face->v[1]->sx < face->v[top]->sx)) {
        mid = top;
        top = 1;
        i = y_top;
        y_top = y_mid;
        y_mid = i;
    }
    if (y_bottom < y_mid ||
        (y_bottom == y_mid && face->v[bottom]->sx < face->v[mid]->sx)) {
        i = mid;
        mid = bottom;
        bottom = i;
        y_mid = y_bottom;
    }
    if (y_top == y_mid && face->v[mid]->sx < face->v[top]->sx) {
        i = mid;
        mid = top;
        top = i;
    }
    a = face->v[top];
    b = face->v[mid];
    c = face->v[bottom];
    ta = &face->uv[top];
    tb = &face->uv[mid];
    tc = &face->uv[bottom];

    if (!face->material->map)
        return;
    texture = (const u16 *)face->material->map->data[0];

    dy_upper = b->sy - a->sy + ONE;
    dy_long  = c->sy - a->sy + ONE;
    dy_lower = c->sy - b->sy + ONE;
    Edge_Slope(&slope_long, a, ta, c, tc, dy_long);
    Edge_Slope(&slope_upper, a, ta, b, tb, dy_upper);
    Edge_Slope(&slope_lower, b, tb, c, tc, dy_lower);
    long_is_left = Fixed_Mul(slope_long.x, dy_upper) + a->sx <= b->sx;

    if (dy_upper >= ONE) {
        step_left  = long_is_left ? &slope_long : &slope_upper;
        step_right = long_is_left ? &slope_upper : &slope_long;
        end = Edge_End(b->sy, a->sy);
        Edge_Load(&left, a, ta);
        right = left;
        y = a->sy >> 16;
        Emit(buf, y, &left, &right, texture);
        for (y++; y < end; y++) {
            Edge_Step(&left, step_left);
            Edge_Step(&right, step_right);
            Emit(buf, y, &left, &right, texture);
        }
    } else if (dy_lower >= ONE) {
        /* flat top.  A slip when the long edge is on the right: it starts with
         * the texture coordinates of the other vertex */
        if (long_is_left)
            Edge_Load(&left, a, ta);
        else
            Edge_Load(&right, a, tb);
    }

    if (dy_lower >= ONE) {
        step_left  = long_is_left ? &slope_long : &slope_lower;
        step_right = long_is_left ? &slope_lower : &slope_long;
        Edge_Load(long_is_left ? &right : &left, b, tb);
        end = Edge_End(c->sy, b->sy);
        y = b->sy >> 16;
        Emit(buf, y, &left, &right, texture);
        for (; y < end; y++) {
            Span *s;

            Edge_Step(&left, step_left);
            Edge_Step(&right, step_right);
            s = Emit(buf, y + 1, &left, &right, texture);
            /* sic: x where z was meant.  Nobody reads it, z is not stepped
             * in this loop either. */
            s->z0 = left.x >> 16;
            s->z1 = right.x >> 16;
        }
    }
}
