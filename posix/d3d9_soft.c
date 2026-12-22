/*
 * d3d9_soft.c - Direct3D 9 with the processor, as far as the issue 7 intro needs it (see include/d3d9.h).
 *
 * Fixed function pipeline: point lights per vertex, one texture times the vertex colour, 16-bit depth buffer, alpha or
 * additive blending, point sprites.  There is one device, so its state is in static variables.
 */
#include <math.h>
#include <d3d9.h>
#include "miniwin.h"

#define MAX_LIGHT 32

typedef struct Buffer  { IDirect3DVertexBuffer9 i; unsigned char *data; } Buffer;
typedef struct Texture { IDirect3DTexture9 i; int w, h; DWORD *pixel; } Texture;       /* sizes are powers of two */
typedef struct Vertex  { double x, y, z, w; double r, g, b, u, v; } Vertex;             /* clip space */
typedef struct Corner  { double x, y; double a[7]; } Corner;    /* screen; z, then 1/w and r g b u v multiplied by it */

static int       width, height;
static uint32_t *target;
static uint16_t *depth;
static D3DMATRIX world, view, projection;
static DWORD     state[D3DRS_COUNT], fvf;
static int       linear, stride;
static Buffer   *stream;
static Texture  *texture;
static D3DLIGHT9 light[MAX_LIGHT];
static int       light_on[MAX_LIGHT];
static D3DMATERIAL9 material;

/* ------------------------------------------------------------------------ */
/* pixels                                                                    */
/* ------------------------------------------------------------------------ */

static inline void texel(double u, double v, int *r, int *g, int *b, int *a)
{
    const DWORD *t = texture->pixel;
    int wm = texture->w - 1, hm = texture->h - 1, x, y, fx, fy, k00, k01, k10, k11;
    DWORD c, d, e, f;

    if (!linear) {
        x = (int)floor(u * texture->w) & wm;
        y = (int)floor(v * texture->h) & hm;
        c = t[y * texture->w + x];
        *a = c >> 24;
        *r = c >> 16 & 255;
        *g = c >> 8 & 255;
        *b = c & 255;
        return;
    }
    x = (int)floor(u * texture->w * 256 - 128);
    y = (int)floor(v * texture->h * 256 - 128);
    fx = x & 255;
    fy = y & 255;
    x >>= 8;
    y >>= 8;
    c = t[(y & hm) * texture->w + (x & wm)];
    d = t[(y & hm) * texture->w + (x + 1 & wm)];
    e = t[(y + 1 & hm) * texture->w + (x & wm)];
    f = t[(y + 1 & hm) * texture->w + (x + 1 & wm)];
    k11 = fx * fy;
    k01 = (fx << 8) - k11;
    k10 = (fy << 8) - k11;
    k00 = 65536 - k01 - k10 - k11;
#define MIX(s) (int)(((c >> s & 255) * k00 + (d >> s & 255) * k01 + (e >> s & 255) * k10 + (f >> s & 255) * k11) >> 16)
    *a = MIX(24);
    *r = MIX(16);
    *g = MIX(8);
    *b = MIX(0);
#undef MIX
}

static inline int limit(int c) { return c < 0 ? 0 : c > 255 ? 255 : c; }

static inline void put_pixel(uint32_t *p, int r, int g, int b, int a)
{
    uint32_t old = *p;

    if (state[D3DRS_ALPHABLENDENABLE]) {
        if (state[D3DRS_DESTBLEND] == D3DBLEND_ONE) {
            r += old >> 16 & 255;
            g += old >> 8 & 255;
            b += old & 255;
        } else if (a != 255) {
            r = (r * a + (int)(old >> 16 & 255) * (255 - a)) / 255;
            g = (g * a + (int)(old >> 8 & 255) * (255 - a)) / 255;
            b = (b * a + (int)(old & 255) * (255 - a)) / 255;
        }
    }
    *p = (uint32_t)(limit(r) << 16 | limit(g) << 8 | limit(b));
}

/* x at line y of the edge p-q; the two triangles of an edge get the same number */
static double edge(const Corner *p, const Corner *q, double y)
{
    return p->x + (y - p->y) * (q->x - p->x) / (q->y - p->y);
}

static void draw_triangle(const Corner *a, const Corner *b, const Corner *c)
{
    const Corner *t;
    double area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y), dx[7], dy[7], at[7], xl, xr, w;
    int x, y, x0, x1, y1, i, tr, tg, tb, ta, z;
    uint32_t *out;
    uint16_t *d;

    if (area == 0 || (area < 0 && state[D3DRS_CULLMODE] == D3DCULL_CCW) || (area > 0 && state[D3DRS_CULLMODE] == D3DCULL_CW))
        return;
    for (i = 0; i < 7; i++) {
        dx[i] = ((b->a[i] - a->a[i]) * (c->y - a->y) - (c->a[i] - a->a[i]) * (b->y - a->y)) / area;
        dy[i] = ((c->a[i] - a->a[i]) * (b->x - a->x) - (b->a[i] - a->a[i]) * (c->x - a->x)) / area;
    }
#define SWAP(p, q) if (p->y > q->y) t = p, p = q, q = t
    SWAP(a, b);
    SWAP(b, c);
    SWAP(a, b);
#undef SWAP
    if (c->y < 0 || a->y > height)
        return;
    y = a->y < 0 ? 0 : (int)ceil(a->y);         /* pixels have their centres at whole numbers */
    y1 = c->y > height ? height : (int)ceil(c->y);
    for (; y < y1; y++) {
        xl = edge(a, c, y);
        xr = y < b->y ? edge(a, b, y) : edge(b, c, y);
        if (xl > xr) {
            w = xl;
            xl = xr;
            xr = w;
        }
        x0 = xl <= 0 ? 0 : xl >= width ? width : (int)ceil(xl);
        x1 = xr <= 0 ? 0 : xr >= width ? width : (int)ceil(xr);
        if (x0 >= x1)
            continue;
        for (i = 0; i < 7; i++)
            at[i] = a->a[i] + (x0 - a->x) * dx[i] + (y - a->y) * dy[i];
        out = target + y * width + x0;
        d = depth + y * width + x0;
        for (x = x0; x < x1; x++, out++, d++) {
            z = at[0] <= 0 ? 0 : at[0] >= 1 ? 65535 : (int)(at[0] * 65535 + 0.5);
            if (!state[D3DRS_ZENABLE] || z <= *d) {
                if (state[D3DRS_ZENABLE] && state[D3DRS_ZWRITEENABLE])
                    *d = (uint16_t)z;
                w = 1 / at[1];
                texel(at[5] * w, at[6] * w, &tr, &tg, &tb, &ta);
                put_pixel(out, tr * (int)(at[2] * w + 0.5) / 255, tg * (int)(at[3] * w + 0.5) / 255,
                          tb * (int)(at[4] * w + 0.5) / 255, ta);
            }
            for (i = 0; i < 7; i++)
                at[i] += dx[i];
        }
    }
}

/* ------------------------------------------------------------------------ */
/* vertices                                                                  */
/* ------------------------------------------------------------------------ */

static void set_corner(Corner *c, double x, double y, double z, double rhw, const Vertex *v)
{
    c->x = x;
    c->y = y;
    c->a[0] = z;
    c->a[1] = rhw;
    c->a[2] = v->r * rhw;
    c->a[3] = v->g * rhw;
    c->a[4] = v->b * rhw;
    c->a[5] = v->u * rhw;
    c->a[6] = v->v * rhw;
}

static void project(Corner *c, const Vertex *v)
{
    double rhw = 1 / v->w;

    set_corner(c, (v->x * rhw + 1) * width / 2, (1 - v->y * rhw) * height / 2, v->z * rhw, rhw, v);
}

static void multiply(double out[4], const float *p, const D3DMATRIX *m, double w)
{
    int i;

    for (i = 0; i < 4; i++)
        out[i] = p[0] * (double)m->m[0][i] + p[1] * (double)m->m[1][i] + p[2] * (double)m->m[2][i] + w * m->m[3][i];
}

static void multiply4(double out[4], const double *p, const D3DMATRIX *m)
{
    int i;

    for (i = 0; i < 4; i++)
        out[i] = p[0] * m->m[0][i] + p[1] * m->m[1][i] + p[2] * m->m[2][i] + p[3] * m->m[3][i];
}

static double to_byte(double c) { return c <= 0 ? 0 : c >= 1 ? 255 : c * 255; }

static void shade(Vertex *v, const double *pos, const double *normal)
{
    double r = 0, g = 0, b = 0, x, y, z, d, k, n;
    int i;

    for (i = 0; i < MAX_LIGHT; i++) {
        const D3DLIGHT9 *l = &light[i];
        if (!light_on[i])
            continue;
        x = l->Position.x - pos[0];
        y = l->Position.y - pos[1];
        z = l->Position.z - pos[2];
        d = sqrt(x * x + y * y + z * z);
        if (d > l->Range || d == 0)
            continue;
        k = 1 / (l->Attenuation0 + l->Attenuation1 * d + l->Attenuation2 * d * d);
        n = (x * normal[0] + y * normal[1] + z * normal[2]) / d;
        if (n < 0)
            n = 0;
        r += k * (l->Ambient.r * material.Ambient.r + n * l->Diffuse.r * v->r / 255);
        g += k * (l->Ambient.g * material.Ambient.g + n * l->Diffuse.g * v->g / 255);
        b += k * (l->Ambient.b * material.Ambient.b + n * l->Diffuse.b * v->b / 255);
    }
    v->r = to_byte(r);
    v->g = to_byte(g);
    v->b = to_byte(b);
}

/* Returns the distance to the camera */
static double load_vertex(Vertex *v, const unsigned char *p)
{
    double pos[4], normal[4] = { 0, 0, 0, 0 }, eye[4], clip[4];
    float f[4];
    DWORD color;

    memcpy(f, p, 16);
    p += fvf & D3DFVF_XYZRHW ? 16 : 12;
    multiply(pos, f, &world, 1);
    if (fvf & D3DFVF_NORMAL) {
        memcpy(f, p, 12);
        multiply(normal, f, &world, 0);
        p += 12;
    }
    memcpy(&color, p, 4);
    p += 4;
    v->r = color >> 16 & 255;
    v->g = color >> 8 & 255;
    v->b = color & 255;
    v->u = v->v = 0;
    if (fvf & D3DFVF_TEX1) {
        memcpy(f, p, 8);
        v->u = f[0];
        v->v = f[1];
    }
    if (state[D3DRS_LIGHTING] && (fvf & D3DFVF_NORMAL))
        shade(v, pos, normal);
    multiply4(eye, pos, &view);
    multiply4(clip, eye, &projection);
    v->x = clip[0];
    v->y = clip[1];
    v->z = clip[2];
    v->w = clip[3];
    return sqrt(eye[0] * eye[0] + eye[1] * eye[1] + eye[2] * eye[2]);
}

static void draw_clipped(const Vertex *in)
{
    Vertex out[4];
    Corner c[4];
    const double *p, *q;
    double t, *o;
    int i, k, n = 0;

    /* all outside of one side of the picture? */
    if ((in[0].z > in[0].w && in[1].z > in[1].w && in[2].z > in[2].w) ||
        (in[0].x > in[0].w && in[1].x > in[1].w && in[2].x > in[2].w) ||
        (in[0].x < -in[0].w && in[1].x < -in[1].w && in[2].x < -in[2].w) ||
        (in[0].y > in[0].w && in[1].y > in[1].w && in[2].y > in[2].w) ||
        (in[0].y < -in[0].w && in[1].y < -in[1].w && in[2].y < -in[2].w))
        return;
    for (i = 0; i < 3; i++) {                   /* cut at the near plane, z = 0 */
        const Vertex *a = &in[i], *b = &in[(i + 1) % 3];
        if (a->z >= 0)
            out[n++] = *a;
        if ((a->z >= 0) != (b->z >= 0)) {
            t = a->z / (a->z - b->z);
            p = &a->x;
            q = &b->x;
            o = &out[n++].x;
            for (k = 0; k < (int)(sizeof(Vertex) / sizeof(double)); k++)
                o[k] = p[k] + t * (q[k] - p[k]);
        }
    }
    for (i = 0; i < n; i++)
        project(&c[i], &out[i]);
    for (i = 2; i < n; i++)
        draw_triangle(&c[0], &c[i - 1], &c[i]);
}

static float state_float(D3DRENDERSTATETYPE s)
{
    float f;

    memcpy(&f, &state[s], 4);
    return f;
}

static void draw_point(const unsigned char *p)
{
    Vertex v;
    Corner m, c[4];
    double d = load_vertex(&v, p), half = state_float(D3DRS_POINTSIZE) / 2;
    int i;

    if (v.z < 0 || v.z > v.w)
        return;
    if (state[D3DRS_POINTSCALEENABLE])
        half *= height * sqrt(1 / (state_float(D3DRS_POINTSCALE_A) + state_float(D3DRS_POINTSCALE_B) * d +
                                   state_float(D3DRS_POINTSCALE_C) * d * d));
    project(&m, &v);
    for (i = 0; i < 4; i++) {
        v.u = i & 1;
        v.v = i >> 1;
        set_corner(&c[i], m.x + (i & 1 ? half : -half), m.y + (i & 2 ? half : -half), m.a[0], 1, &v);
    }
    draw_triangle(&c[0], &c[1], &c[2]);
    draw_triangle(&c[2], &c[1], &c[3]);
}

/* ------------------------------------------------------------------------ */
/* interfaces                                                                */
/* ------------------------------------------------------------------------ */

static DWORD buffer_release(IDirect3DVertexBuffer9 *i)
{
    Buffer *b = (Buffer *)i;

    if (stream == b)
        stream = NULL;
    free(b->data);
    free(b);
    return 0;
}

static HRESULT buffer_lock(IDirect3DVertexBuffer9 *i, UINT offset, UINT size, void **data, DWORD flags)
{
    (void)size; (void)flags;
    *data = ((Buffer *)i)->data + offset;
    return 0;
}

static HRESULT buffer_unlock(IDirect3DVertexBuffer9 *i) { (void)i; return 0; }

static DWORD texture_release(IDirect3DTexture9 *i)
{
    Texture *t = (Texture *)i;

    if (texture == t)
        texture = NULL;
    free(t->pixel);
    free(t);
    return 0;
}

static HRESULT texture_lock(IDirect3DTexture9 *i, UINT level, D3DLOCKED_RECT *rect, const RECT *part, DWORD flags)
{
    (void)level; (void)part; (void)flags;
    rect->Pitch = ((Texture *)i)->w * 4;
    rect->pBits = ((Texture *)i)->pixel;
    return 0;
}

static HRESULT texture_unlock(IDirect3DTexture9 *i, UINT level) { (void)i; (void)level; return 0; }

static HRESULT set_transform(IDirect3DDevice9 *i, D3DTRANSFORMSTATETYPE type, const D3DMATRIX *m)
{
    (void)i;
    *(type == D3DTS_WORLD ? &world : type == D3DTS_VIEW ? &view : &projection) = *m;
    return 0;
}

static HRESULT create_buffer(IDirect3DDevice9 *i, UINT size, DWORD usage, DWORD format, D3DPOOL pool,
                             IDirect3DVertexBuffer9 **out, HANDLE *shared)
{
    static const struct IDirect3DVertexBuffer9Vtbl vtbl = { buffer_release, buffer_lock, buffer_unlock };
    Buffer *b = calloc(1, sizeof *b);

    (void)i; (void)usage; (void)format; (void)pool; (void)shared;
    b->i.lpVtbl = &vtbl;
    b->data = calloc(1, size);
    *out = &b->i;
    return 0;
}

static HRESULT create_texture(IDirect3DDevice9 *i, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT format,
                              D3DPOOL pool, IDirect3DTexture9 **out, HANDLE *shared)
{
    static const struct IDirect3DTexture9Vtbl vtbl = { texture_release, texture_lock, texture_unlock };
    Texture *t = calloc(1, sizeof *t);

    (void)i; (void)levels; (void)usage; (void)format; (void)pool; (void)shared;
    t->i.lpVtbl = &vtbl;
    t->w = w;
    t->h = h;
    t->pixel = calloc(w * h, 4);
    *out = &t->i;
    return 0;
}

static HRESULT set_texture(IDirect3DDevice9 *i, DWORD stage, IDirect3DBaseTexture9 *t)
{
    (void)i;
    if (stage == 0)
        texture = (Texture *)t;
    return 0;
}

static HRESULT set_fvf(IDirect3DDevice9 *i, DWORD format) { (void)i; fvf = format; return 0; }

static HRESULT set_stream(IDirect3DDevice9 *i, UINT number, IDirect3DVertexBuffer9 *b, UINT offset, UINT step)
{
    (void)i; (void)number; (void)offset;
    stream = (Buffer *)b;
    stride = step;
    return 0;
}

static HRESULT draw_primitive(IDirect3DDevice9 *i, D3DPRIMITIVETYPE type, UINT first, UINT count)
{
    const unsigned char *p;
    Vertex v[3];
    Corner c[3];
    float f[4];
    UINT n;
    int k;

    (void)i;
    if (stream == NULL || texture == NULL)
        return -1;
    p = stream->data + first * stride;
    if (type == D3DPT_POINTLIST) {
        for (n = 0; n < count; n++, p += stride)
            draw_point(p);
        return 0;
    }
    for (n = 0; n < count; n++) {
        for (k = 0; k < 3; k++, p += stride) {
            load_vertex(&v[k], p);
            if (fvf & D3DFVF_XYZRHW) {
                memcpy(f, p, 16);
                set_corner(&c[k], f[0], f[1], f[2], f[3], &v[k]);
            }
        }
        if (fvf & D3DFVF_XYZRHW)
            draw_triangle(&c[0], &c[1], &c[2]);
        else
            draw_clipped(v);
    }
    return 0;
}

static HRESULT set_render_state(IDirect3DDevice9 *i, D3DRENDERSTATETYPE s, DWORD value)
{
    (void)i;
    state[s] = value;
    return 0;
}

static HRESULT set_sampler_state(IDirect3DDevice9 *i, DWORD stage, D3DSAMPLERSTATETYPE s, DWORD value)
{
    (void)i; (void)stage;
    if (s == D3DSAMP_MAGFILTER)
        linear = value == D3DTEXF_LINEAR;
    return 0;
}

/* Always: colour = texture * diffuse, alpha = texture */
static HRESULT set_stage_state(IDirect3DDevice9 *i, DWORD stage, D3DTEXTURESTAGESTATETYPE s, DWORD value)
{
    (void)i; (void)stage; (void)s; (void)value;
    return 0;
}

static HRESULT set_material(IDirect3DDevice9 *i, const D3DMATERIAL9 *m) { (void)i; material = *m; return 0; }

static HRESULT set_light(IDirect3DDevice9 *i, DWORD index, const D3DLIGHT9 *l)
{
    (void)i;
    if (index >= MAX_LIGHT)
        return -1;
    light[index] = *l;
    return 0;
}

static HRESULT light_enable(IDirect3DDevice9 *i, DWORD index, BOOL on)
{
    (void)i;
    if (index >= MAX_LIGHT)
        return -1;
    light_on[index] = on;
    return 0;
}

static HRESULT clear(IDirect3DDevice9 *i, DWORD count, const D3DRECT *rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
    int n;

    (void)i; (void)count; (void)rects; (void)stencil;
    for (n = 0; n < width * height; n++) {
        if (flags & D3DCLEAR_TARGET)
            target[n] = color & 0xFFFFFF;
        if (flags & D3DCLEAR_ZBUFFER)
            depth[n] = (uint16_t)(z * 65535);
    }
    return 0;
}

static HRESULT scene(IDirect3DDevice9 *i) { (void)i; return 0; }

static HRESULT present(IDirect3DDevice9 *i, const RECT *from, const RECT *to, HWND window, const void *region)
{
    (void)i; (void)from; (void)to; (void)window; (void)region;
    plat_present(target, width, height, 1);
    return 0;
}

static DWORD device_release(IDirect3DDevice9 *i)
{
    (void)i;
    free(target);
    free(depth);
    target = NULL;
    depth = NULL;
    return 0;
}

static HRESULT display_mode(IDirect3D9 *i, UINT adapter, D3DDISPLAYMODE *mode)
{
    (void)i; (void)adapter;
    mode->Width = 1024;
    mode->Height = 768;
    mode->RefreshRate = 60;
    mode->Format = D3DFMT_X8R8G8B8;
    return 0;
}

static HRESULT create_device(IDirect3D9 *i, UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags,
                             D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **out)
{
    static const struct IDirect3DDevice9Vtbl vtbl = {
        device_release, set_transform, create_buffer, create_texture, set_texture, set_fvf, set_stream, draw_primitive,
        set_render_state, set_sampler_state, set_stage_state, set_material, set_light, light_enable, clear, scene, scene,
        present
    };
    static IDirect3DDevice9 device = { &vtbl };

    (void)i; (void)adapter; (void)type; (void)window; (void)flags;
    width = pp->BackBufferWidth;
    height = pp->BackBufferHeight;
    target = calloc(width * height, 4);
    depth = calloc(width * height, 2);
    if (target == NULL || depth == NULL)
        return -1;
    state[D3DRS_ZENABLE] = state[D3DRS_ZWRITEENABLE] = state[D3DRS_LIGHTING] = TRUE;
    state[D3DRS_CULLMODE] = D3DCULL_CCW;
    port_direct_output();
    if (!pp->Windowed)
        plat_full_screen();
    *out = &device;
    return 0;
}

static DWORD d3d_release(IDirect3D9 *i) { (void)i; return 0; }

IDirect3D9 *Direct3DCreate9(UINT version)
{
    static const struct IDirect3D9Vtbl vtbl = { d3d_release, display_mode, create_device };
    static IDirect3D9 d3d = { &vtbl };

    (void)version;
    return &d3d;
}
