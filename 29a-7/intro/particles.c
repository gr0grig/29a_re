/* particles.c - point sprite particle system (the candle flames). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "intro.h"
#include "resource.h"

#define PARTICLE_FVF (D3DFVF_XYZ | D3DFVF_DIFFUSE)

typedef struct ParticleVertex {     /* 16 bytes */
    D3DVECTOR pos;
    D3DCOLOR  color;
} ParticleVertex;

/* Render states take the bits of a float for point parameters. */
static DWORD float_bits(float f)
{
    DWORD d;

    memcpy(&d, &f, sizeof d);
    return d;
}

static void set_state(D3DRENDERSTATETYPE state, DWORD value)
{
    IDirect3DDevice9 *dev = Display_GetDevice(g_display);

    dev->lpVtbl->SetRenderState(dev, state, value);
}

/* 00403b8a (constructor) */
Particles *Particles_Create(void)
{
    Particles *p = (Particles *)NEW(sizeof *p);

    if (p == NULL)
        return NULL;
    memset(p->item, 0, sizeof p->item);
    p->vertices = NULL;
    return p;
}

/* 00403bb1, 00403bd1: the texture is not released */
void Particles_Destroy(Particles *p)
{
    if (p->vertices != NULL)
        p->vertices->lpVtbl->Release(p->vertices);
    Mem_Free(p);
}

/* 00403be8 */
void Particles_Draw(Particles *p)
{
    IDirect3DDevice9 *dev;

    if (p->visible == 0)
        return;
    dev = Display_GetDevice(g_display);
    dev->lpVtbl->SetTexture(dev, 0, (IDirect3DBaseTexture9 *)p->texture);
    set_state(D3DRS_POINTSPRITEENABLE, TRUE);
    set_state(D3DRS_POINTSCALEENABLE, TRUE);
    set_state(D3DRS_POINTSCALE_A, float_bits(0.0f));
    set_state(D3DRS_POINTSCALE_B, float_bits(0.0f));
    set_state(D3DRS_POINTSCALE_C, float_bits(1.0f));
    set_state(D3DRS_POINTSIZE, float_bits(0.85f));
    set_state(D3DRS_LIGHTING, FALSE);
    set_state(D3DRS_ZWRITEENABLE, FALSE);
    dev->lpVtbl->SetFVF(dev, PARTICLE_FVF);
    dev->lpVtbl->SetStreamSource(dev, 0, p->vertices, 0, sizeof(ParticleVertex));
    dev->lpVtbl->DrawPrimitive(dev, D3DPT_POINTLIST, 0, p->visible);
    set_state(D3DRS_ZWRITEENABLE, TRUE);
    set_state(D3DRS_LIGHTING, TRUE);
    set_state(D3DRS_ZENABLE, TRUE);
}

/* 00403d9e */
void Particles_Init(Particles *p)
{
    IDirect3DDevice9 *dev = Display_GetDevice(g_display);

    dev->lpVtbl->CreateVertexBuffer(dev, 0x1600,    /* sizeof p->item, more than needed */
                                    D3DUSAGE_DYNAMIC | D3DUSAGE_POINTS | D3DUSAGE_WRITEONLY,
                                    PARTICLE_FVF, D3DPOOL_DEFAULT, &p->vertices, NULL);
    LoadTextureResource(IDR_TEX_FLARE, &p->texture);
    Particles_Update(p);
}

static D3DCOLOR scale_color(D3DCOLOR c, double k)
{
    return D3DCOLOR_XRGB((int)(((c >> 16) & 0xff) * k),
                         (int)(((c >> 8) & 0xff) * k) & 0xff,
                         (int)((c & 0xff) * k) & 0xff);
}

/* Random step of -8/1024 .. +7/1024, limited to +-0.1. */
static void wander(float *v)
{
    *v = (float)(rand() % 16 * (1.0 / 1024) - 8.0 / 1024 + *v);
    if (*v > 0.1f)
        *v = 0.1f;
    if (*v < -0.1f)
        *v = -0.1f;
}

/* 00403de0: one simulation step; fills the vertex buffer */
void Particles_Update(Particles *p)
{
    ParticleVertex out[MAX_PARTICLES];
    BYTE *locked;
    Particle *q;
    double flash;
    int i;

    p->visible = 0;
    for (i = 0; i < MAX_PARTICLES; i++) {
        q = &p->item[i];
        if (!(q->flags & PF_ALIVE))
            continue;
        if (q->life != 0 && --q->life == 0)
            q->flags = 0;                       /* still drawn a last time */
        if (q->flags & PF_FALL)
            q->vel.y -= 0.001f;
        if (q->flags & PF_FALL2)
            q->vel.y -= 0.002f;

        if (q->flags & PF_SPARKLE) {
            flash = (float)sin(1.0 / q->intensity);
            q->intensity -= q->fade;
            if (q->intensity < 0.02f) {
                q->flags = (q->flags & ~PF_SPARKLE) | PF_FADE;
                q->intensity = rand() % 1024 * (1.0f / 2048) + 0.5f;
            }
            out[p->visible].color = scale_color(q->color, fabs(flash));
        } else if (q->flags & (PF_FADE | PF_DIM)) {
            out[p->visible].color = scale_color(q->color, q->intensity);
            if (q->flags & PF_FADE) {
                q->intensity -= q->fade;
                if (q->intensity < 0.0f)
                    q->flags = 0;
            }
        } else {
            out[p->visible].color = q->color;
        }

        if ((q->flags & PF_WANDER) && rand() % 16 == 0) {
            wander(&q->vel.x);
            wander(&q->vel.z);
        }
        q->pos.x += q->vel.x;
        q->pos.y += q->vel.y;
        q->pos.z += q->vel.z;
        out[p->visible].pos = q->pos;
        p->visible++;
    }

    /* With no particles this locks "0 bytes", which means the whole buffer. */
    p->vertices->lpVtbl->Lock(p->vertices, 0, p->visible * sizeof(ParticleVertex), (void **)&locked,
                              D3DLOCK_DISCARD);
    memcpy(locked, out, p->visible * sizeof(ParticleVertex));
    p->vertices->lpVtbl->Unlock(p->vertices);
}

/* 00404121: returns the slot, or -1 if all are in use */
int Particles_Add(Particles *p, const Particle *src)
{
    int i;

    for (i = 0; i < MAX_PARTICLES; i++) {
        if (!(p->item[i].flags & PF_ALIVE)) {
            memcpy(&p->item[i], src, sizeof *src);
            return i;
        }
    }
    return -1;
}
