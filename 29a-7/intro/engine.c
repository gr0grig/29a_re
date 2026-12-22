/* engine.c - vertex buffers, model and texture loading, credits, noise overlay, frame rendering. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "intro.h"
#include "resource.h"

/* ---- vertex formats ---- */
#define SCENE_FVF (D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1)
typedef struct SceneVertex {        /* 36 bytes */
    D3DVECTOR pos;
    D3DVECTOR normal;
    D3DCOLOR  color;
    float     u, v;
} SceneVertex;

#define FLAT_FVF (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)
typedef struct FlatVertex {         /* 28 bytes, screen coordinates */
    float    x, y, z, rhw;
    D3DCOLOR color;
    float    u, v;
} FlatVertex;

#define SCENE_VERTICES  5120
#define TITLE_VERTICES  18          /* name, its halo, "Lifewire-ihx" */
#define NOISE_COLS      4
#define NOISE_ROWS      4
#define NOISE_VERTICES  (NOISE_COLS * NOISE_ROWS * 6)

/* ---- MilkShape 3D file (packed) ---- */
#pragma pack(push, 1)
typedef struct Ms3dHeader {
    char id[10];                    /* "MS3D000000" */
    int  version;                   /* 4 */
    WORD vertex_count;              /* first field after the header proper */
} Ms3dHeader;

typedef struct Ms3dVertex {         /* 15 bytes */
    BYTE      flags;
    D3DVECTOR pos;
    char      bone;
    BYTE      ref_count;
} Ms3dVertex;

typedef struct Ms3dTriangle {       /* 70 bytes */
    WORD      flags;
    WORD      index[3];
    D3DVECTOR normal[3];
    float     s[3], t[3];
    BYTE      smoothing_group;
    BYTE      group;
} Ms3dTriangle;

typedef struct TgaHeader {          /* 18 bytes */
    BYTE id_length, color_map_type, image_type;
    BYTE color_map[5];
    WORD x_origin, y_origin, width, height;
    BYTE bits_per_pixel, descriptor;
} TgaHeader;
#pragma pack(pop)

/* ---- credits state ---- */
#define TITLES_WAIT     0           /* nothing yet */
#define TITLES_DONE     10
#define TITLES_TEX_W    2048.0

/* Pixel columns where the names start in the texture: Benny, Griyo, Mental Driller, Ratter,
 * Roy G Biv, Super, Vecna, Virusbuster, Zombie.  The original table starts with the second entry
 * (00417040) and reads the first one as index -1; the last one is only used in the frame in which
 * g_title becomes TITLES_DONE. */
static const int g_title_edge[] = { 0, 0, 82, 155, 368, 465, 594, 674, 756, 927, 1024, -1 };

static int g_noise_frame;           /* 00418d60 */
static int g_title;                 /* 00418d64: TITLES_WAIT, 1-9 = name shown, TITLES_DONE */
static int g_title_fading;          /* 00418d68 */
static int g_title_level;           /* 00418d6c: brightness 0-254; frame counter in TITLES_WAIT */

/* 0040131a (constructor) */
Engine *Engine_Create(void)
{
    Engine *e = (Engine *)NEW(sizeof *e);

    if (e == NULL)
        return NULL;
    e->device     = NULL;
    e->unused     = NULL;
    e->titles_vb  = NULL;
    e->scene_vb   = NULL;
    e->scene_tex  = NULL;
    e->noise_vb   = NULL;
    e->titles_tex = NULL;           /* noise_tex is not cleared (and never released) */
    return e;
}

/* 0040133a, 0040135a */
void Engine_Destroy(Engine *e)
{
    if (e->device != NULL) {
        e->device->lpVtbl->SetTexture(e->device, 0, NULL);
        e->device->lpVtbl->SetTexture(e->device, 1, NULL);
    }
    if (e->unused != NULL)
        e->unused->lpVtbl->Release(e->unused);
    if (e->noise_vb != NULL)
        e->noise_vb->lpVtbl->Release(e->noise_vb);
    if (e->scene_vb != NULL)
        e->scene_vb->lpVtbl->Release(e->scene_vb);
    if (e->titles_vb != NULL)
        e->titles_vb->lpVtbl->Release(e->titles_vb);
    if (e->scene_tex != NULL)
        e->scene_tex->lpVtbl->Release(e->scene_tex);
    if (e->titles_tex != NULL)
        e->titles_tex->lpVtbl->Release(e->titles_tex);
    Mem_Free(e);
}

/* 00401645 */
BYTE Engine_SetDevice(Engine *e, IDirect3DDevice9 *device)
{
    e->device = device;
    return TRUE;
}

/* ---- 2D quads ---- */

static FlatVertex *put_vertex(FlatVertex *v, float x, float y, D3DCOLOR color, float tu, float tv)
{
    v->x     = x;
    v->y     = y;
    v->z     = 0.1f;
    v->rhw   = 0.5f;
    v->color = color;
    v->u     = tu;
    v->v     = tv;
    return v + 1;
}

/* Two triangles: 0-1-2 and either 2-1-3 or 1-3-2 (0 1 / 2 3 are the corners).  The original has
 * all the vertices written out; both orders occur. */
static FlatVertex *put_quad(FlatVertex *v, float x0, float y0, float x1, float y1, D3DCOLOR color,
                            float u0, float v0, float u1, float v1, int order)
{
    v = put_vertex(v, x0, y0, color, u0, v0);
    v = put_vertex(v, x1, y0, color, u1, v0);
    v = put_vertex(v, x0, y1, color, u0, v1);
    if (order == 0) {
        v = put_vertex(v, x0, y1, color, u0, v1);
        v = put_vertex(v, x1, y0, color, u1, v0);
        v = put_vertex(v, x1, y1, color, u1, v1);
    } else {
        v = put_vertex(v, x1, y0, color, u1, v0);
        v = put_vertex(v, x1, y1, color, u1, v1);
        v = put_vertex(v, x0, y1, color, u0, v1);
    }
    return v;
}

/* 004019d0: the names fade in and out one after the other, alternating left and right, each with
 * a dim copy behind it that grows; the coder's signature stays in the lower right corner until
 * the fourth name fades out. */
static void Engine_UpdateTitles(Engine *e)
{
    FlatVertex *v;
    D3DCOLOR color;
    float x0, x1, y, u0, u1;
    double grow;
    int left, right, phase;

    if (g_title == TITLES_WAIT && ++g_title_level > 688) {
        g_title = 1;
        g_title_level = 0;
    }
    if (g_title == TITLES_DONE)
        return;

    e->titles_vb->lpVtbl->Lock(e->titles_vb, 0, 0, (void **)&v, D3DLOCK_DISCARD);

    g_title_level += g_title_fading ? -2 : 2;
    if (g_title_level == 254 && g_title != TITLES_WAIT)
        g_title_fading = 1;
    if (g_title_level == 0 && g_title_fading == 1) {
        g_title++;
        g_title_fading = 0;
    }

    left  = g_title_edge[g_title];
    right = g_title_edge[g_title + 1];
    y  = (float)((g_title - 1.0) * 46.25 + 40.0);
    x0 = g_title % 2 == 0 ? (float)(620 - (right - left)) : 10.0f;
    x1 = x0 + (right - left);
    u0 = (float)(left / TITLES_TEX_W);
    u1 = (float)(right / TITLES_TEX_W);

    if (g_title != TITLES_WAIT) {
        color = D3DCOLOR_XRGB(g_title_level, g_title_level, g_title_level);
        v = put_quad(v, x0, y, x1, y + 30.0f, color, u0, 0.0f, u1, 1.0f, 0);

        /* the halo keeps growing while the name fades out */
        phase = g_title_fading ? 510 - g_title_level : g_title_level;
        grow  = sin(phase * 0.0030807147f);
        color = D3DCOLOR_XRGB(g_title_level / 3, g_title_level / 3, g_title_level / 3);
        v = put_quad(v, (float)(x0 - grow * 20.0), (float)(y - grow * 2.0),
                     (float)(x1 + grow * 20.0), (float)(y + 30.0f + grow * 2.0), color, u0, 0.0f, u1, 1.0f, 1);
    }

    if (g_title < 5) {
        color = 0x80808080;
        if (g_title == 4 && g_title_fading == 1)
            color = D3DCOLOR_XRGB(g_title_level / 2, g_title_level / 2, g_title_level / 2);
        put_quad(v, 569.0f, 465.0f, 631.0f, 477.0f, color,
                 1023 / 2048.0f, 1 / 30.0f, 1095 / 2048.0f, 0.4f, 1);
    }
    /* The original has the Unlock inside the block above, so from the fifth name on the buffer is locked
     * again and again without being unlocked; Direct3D 9 does not draw from such a buffer. */
    e->titles_vb->lpVtbl->Unlock(e->titles_vb);
}

/* 00402257: every fourth frame each of the 4x4 screen tiles gets another random piece of the
 * noise texture */
static void Engine_UpdateNoise(Engine *e)
{
    FlatVertex *v;
    float tu, tv;
    int col, row;

    if (++g_noise_frame % 4 != 0)
        return;
    e->noise_vb->lpVtbl->Lock(e->noise_vb, 0, 0, (void **)&v, D3DLOCK_DISCARD);
    for (col = 0; col < NOISE_COLS; col++) {
        for (row = 0; row < NOISE_ROWS; row++) {
            tu = (float)(rand() % 1024 * (0.6875 / 1024));      /* 1 - 160/512 */
            tv = (float)(rand() % 1024 * (0.765625 / 1024));    /* 1 - 120/512 */
            v = put_quad(v, col * 160.0f, row * 120.0f, (col + 1) * 160.0f, (row + 1) * 120.0f,
                         0xff202020, tu, tv, tu + 160 / 512.0f, tv + 120 / 512.0f, 0);
        }
    }
    e->noise_vb->lpVtbl->Unlock(e->noise_vb);
}

/* ---- rendering ---- */

/* 004013d7 */
void Engine_RenderFrame(Engine *e)
{
    IDirect3DDevice9 *dev;
    LARGE_INTEGER start, now, freq;

    QueryPerformanceCounter(&start);
    QueryPerformanceFrequency(&freq);
    Particles_Update(g_particles);
    Engine_UpdateTitles(e);
    Engine_UpdateNoise(e);
    Timer_Start(&g_timer, 0);

    dev = e->device;
    if (dev == NULL)
        return;
    dev->lpVtbl->Clear(dev, 0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
    dev->lpVtbl->BeginScene(dev);

    /* the model */
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->lpVtbl->SetTexture(dev, 0, (IDirect3DBaseTexture9 *)e->scene_tex);
    dev->lpVtbl->SetFVF(dev, SCENE_FVF);
    dev->lpVtbl->SetStreamSource(dev, 0, e->scene_vb, 0, sizeof(SceneVertex));
    dev->lpVtbl->DrawPrimitive(dev, D3DPT_TRIANGLELIST, 0, e->triangle_count);

    /* everything else is additive */
    dev->lpVtbl->SetRenderState(dev, D3DRS_ALPHABLENDENABLE, TRUE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_ONE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_ONE);
    Particles_Draw(g_particles);

    if (g_title != TITLES_DONE) {
        dev->lpVtbl->SetRenderState(dev, D3DRS_ZENABLE, FALSE);
        dev->lpVtbl->SetTexture(dev, 0, (IDirect3DBaseTexture9 *)e->titles_tex);
        dev->lpVtbl->SetFVF(dev, FLAT_FVF);
        dev->lpVtbl->SetStreamSource(dev, 0, e->titles_vb, 0, sizeof(FlatVertex));
        dev->lpVtbl->DrawPrimitive(dev, D3DPT_TRIANGLELIST, 0, TITLE_VERTICES / 3);
        dev->lpVtbl->SetRenderState(dev, D3DRS_ZENABLE, TRUE);
    }

    /* film grain */
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    dev->lpVtbl->SetRenderState(dev, D3DRS_ZENABLE, FALSE);
    dev->lpVtbl->SetTexture(dev, 0, (IDirect3DBaseTexture9 *)e->noise_tex);
    dev->lpVtbl->SetFVF(dev, FLAT_FVF);
    dev->lpVtbl->SetStreamSource(dev, 0, e->noise_vb, 0, sizeof(FlatVertex));
    dev->lpVtbl->DrawPrimitive(dev, D3DPT_TRIANGLELIST, 0, NOISE_VERTICES / 3);
    dev->lpVtbl->SetRenderState(dev, D3DRS_ZENABLE, TRUE);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);

    dev->lpVtbl->EndScene(dev);
    dev->lpVtbl->Present(dev, NULL, NULL, NULL, NULL);

    do {                                        /* at most 60 frames per second */
        Sleep(0);
        QueryPerformanceCounter(&now);
    } while ((double)(now.QuadPart - start.QuadPart) / (double)freq.QuadPart < 1 / 60.0f);
}

/* ---- loading ---- */

/* 00401651: buffers and the render states that stay constant */
BYTE Engine_Init(Engine *e)
{
    IDirect3DDevice9 *dev = e->device;
    const DWORD usage = D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY;

    if (dev == NULL)
        return FALSE;
    if (FAILED(dev->lpVtbl->CreateVertexBuffer(dev, TITLE_VERTICES * sizeof(FlatVertex), usage,
                                               FLAT_FVF, D3DPOOL_DEFAULT, &e->titles_vb, NULL)))
        return FALSE;
    if (FAILED(dev->lpVtbl->CreateVertexBuffer(dev, NOISE_VERTICES * sizeof(FlatVertex), usage,
                                               FLAT_FVF, D3DPOOL_DEFAULT, &e->noise_vb, NULL)))
        return FALSE;
    if (FAILED(dev->lpVtbl->CreateVertexBuffer(dev, SCENE_VERTICES * sizeof(SceneVertex), usage,
                                               SCENE_FVF, D3DPOOL_DEFAULT, &e->scene_vb, NULL)))
        return FALSE;

    dev->lpVtbl->SetFVF(dev, SCENE_FVF);
    dev->lpVtbl->SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_CCW);
    dev->lpVtbl->SetRenderState(dev, D3DRS_ZENABLE, TRUE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_CLIPPING, TRUE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_ALPHABLENDENABLE, TRUE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    Lights_Init(g_lights);
    Particles_Init(g_particles);
    return TRUE;
}

static const BYTE *load_rcdata(WORD resource_id)
{
    HRSRC res = FindResourceA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(resource_id),
                              (LPCSTR)RT_RCDATA);

    return (const BYTE *)LoadResource(GetModuleHandleA(NULL), res);
}

/* 004017f6: MilkShape 3D model -> unindexed triangle list.  The two temporary copies are never
 * freed. */
static BYTE Engine_ReadModel(Engine *e, SceneVertex *out, WORD resource_id)
{
    const BYTE *src = load_rcdata(resource_id);
    Ms3dVertex *vertices;
    Ms3dTriangle *triangles, *t;
    int vertex_count, triangle_count, i, k;

    vertex_count = ((const Ms3dHeader *)src)->vertex_count;
    src += sizeof(Ms3dHeader);
    vertices = (Ms3dVertex *)NEW(vertex_count * sizeof *vertices);
    for (i = 0; i < vertex_count; i++, src += sizeof *vertices)
        memcpy(&vertices[i], src, sizeof *vertices);

    triangle_count = *(const short *)src;
    src += sizeof(short);
    triangles = (Ms3dTriangle *)NEW(triangle_count * sizeof *triangles);
    for (i = 0; i < triangle_count; i++, src += sizeof *triangles)
        memcpy(&triangles[i], src, sizeof *triangles);

    e->vertex_count   = triangle_count * 3;
    e->triangle_count = triangle_count;
    for (i = 0; i < triangle_count; i++) {
        t = &triangles[i];
        for (k = 0; k < 3; k++, out++) {
            out->pos    = vertices[t->index[k]].pos;
            out->normal = t->normal[k];
            out->color  = 0xffffffff;
            out->u      = t->s[k];
            out->v      = t->t[k];
        }
    }
    return TRUE;
}

/* 004017ab */
BYTE Engine_LoadModel(Engine *e, WORD resource_id)
{
    BYTE *vertices;

    e->scene_vb->lpVtbl->Lock(e->scene_vb, 0, 0, (void **)&vertices, D3DLOCK_DISCARD);
    Engine_ReadModel(e, (SceneVertex *)vertices, resource_id);
    e->scene_vb->lpVtbl->Unlock(e->scene_vb);
    e->device->lpVtbl->SetTexture(e->device, 0, (IDirect3DBaseTexture9 *)e->scene_tex);
    return TRUE;
}

/* 0040299d: uncompressed 24-bit TGA; rows are copied in file order */
BYTE LoadTextureResource(WORD resource_id, IDirect3DTexture9 **texture)
{
    const TgaHeader *tga = (const TgaHeader *)load_rcdata(resource_id);
    const BYTE *src = (const BYTE *)(tga + 1);
    IDirect3DDevice9 *dev = g_engine->device;
    D3DLOCKED_RECT rect;
    DWORD *row;
    int x, y;

    dev->lpVtbl->CreateTexture(dev, tga->width, tga->height, 1, 0, D3DFMT_A8R8G8B8,
                               D3DPOOL_MANAGED, texture, NULL);
    (*texture)->lpVtbl->LockRect(*texture, 0, &rect, NULL, 0);
    row = (DWORD *)rect.pBits;
    for (y = 0; y < tga->height; y++, row += rect.Pitch / 4)
        for (x = 0; x < tga->width; x++, src += 3)
            row[x] = D3DCOLOR_XRGB(src[2], src[1], src[0]);
    (*texture)->lpVtbl->UnlockRect(*texture, 0);
    return TRUE;
}
