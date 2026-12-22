/* lights.c - material and the four flickering candle lights. */
#include <stdlib.h>
#include <string.h>
#include "intro.h"

/* 004024f7 (constructor) */
Lights *Lights_Create(void)
{
    Lights *l = (Lights *)NEW(sizeof *l);

    if (l != NULL)
        memset(l->slot, 0, sizeof l->slot);
    return l;
}

/* 00402517, 00402537 */
void Lights_Destroy(Lights *l)
{
    Mem_Free(l);
}

/* 004026e6 */
static int Lights_Set(Lights *l, int index, const D3DLIGHT9 *light, int mode)
{
    if (l->device->lpVtbl->SetLight(l->device, index, light) != 0)
        return -1;
    if (light != &l->slot[index].light)
        memcpy(&l->slot[index].light, light, sizeof *light);
    l->slot[index].mode = mode;
    l->device->lpVtbl->LightEnable(l->device, index, TRUE);
    return index;
}

/* 004026b4 */
static int Lights_Add(Lights *l, const D3DLIGHT9 *light, int mode)
{
    int i;

    for (i = 0; i < MAX_LIGHTS; i++)
        if (l->slot[i].mode == LIGHT_FREE)
            return Lights_Set(l, i, light, mode) == -1 ? -1 : i;
    return -1;
}

/* 0040253e */
void Lights_Init(Lights *l)
{
    D3DMATERIAL9 material;
    D3DLIGHT9 light;

    l->device = Display_GetDevice(g_display);

    memset(&material, 0, sizeof material);
    material.Ambient.r = material.Diffuse.r = 1.0f;
    material.Ambient.g = material.Diffuse.g = 1.0f;
    material.Ambient.b = material.Diffuse.b = 1.0f;
    material.Ambient.a = material.Diffuse.a = 1.0f;
    l->device->lpVtbl->SetMaterial(l->device, &material);
    l->device->lpVtbl->SetRenderState(l->device, D3DRS_LIGHTING, TRUE);

    memset(&light, 0, sizeof light);
    light.Type = D3DLIGHT_POINT;
    light.Diffuse.r = light.Diffuse.g = light.Diffuse.b = 1.0f;
    light.Ambient.r = light.Ambient.g = light.Ambient.b = 0.5f;
    light.Range = 100.0f;

    light.Position.x = 23.5f;
    light.Position.y = 12.0f;
    light.Position.z = 16.0f;
    light.Attenuation1 = 0.4f;
    Lights_Add(l, &light, LIGHT_FLICKER);

    light.Position.x = 21.7f;
    light.Position.y = 12.5f;
    light.Position.z = -12.0f;
    Lights_Add(l, &light, LIGHT_FLICKER);

    light.Position.x = 0.3f;
    light.Position.y = 17.8f;
    light.Position.z = 28.1f;
    light.Attenuation1 = 0.3f;
    Lights_Add(l, &light, LIGHT_FLICKER);

    light.Position.x = 20.6f;
    light.Position.y = 9.2f;
    light.Position.z = -35.8f;
    light.Attenuation1 = 0.3f;
    Lights_Add(l, &light, LIGHT_FLICKER);
}

/* Sends slot `index` to Direct3D with ambient and diffuse colour scaled by its intensity
 * (written out twice in the original). */
static void Lights_Apply(Lights *l, int index, D3DLIGHT9 *light, float k)
{
    light->Ambient.r *= k;
    light->Ambient.g *= k;
    light->Ambient.b *= k;
    light->Diffuse.r *= k;
    light->Diffuse.g *= k;
    light->Diffuse.b *= k;
    l->device->lpVtbl->SetLight(l->device, index, light);
}

/* 0040274c: called once per frame in the second scene */
void Lights_Update(Lights *l)
{
    LightSlot *s;
    D3DLIGHT9 light;
    int i;

    for (i = 0; i < MAX_LIGHTS; i++) {
        s = &l->slot[i];
        if (s->mode == LIGHT_FLICKER) {         /* random walk between 0.5 and 1 */
            if (rand() % 8 == 0)
                s->intensity = (float)(rand() % 256 * (1.0 / 2048) + s->intensity);
            if (rand() % 8 == 0)
                s->intensity = (float)(s->intensity - rand() % 256 * (1.0 / 2048));
            if (s->intensity < 0.5f)
                s->intensity = 0.5f;
            else if (s->intensity > 1.0f)
                s->intensity = 1.0f;
            memcpy(&light, &s->light, sizeof light);
            Lights_Apply(l, i, &light, s->intensity);
        }
        if (s->mode == LIGHT_BLINK) {           /* broken lamp; no light uses this mode */
            memcpy(&light, &s->light, sizeof light);
            if (rand() % 16 == 0)
                s->intensity = 0.5f;
            if (rand() % 64 == 0)
                s->intensity = 0.0f;
            Lights_Apply(l, i, &light, s->intensity);
        }
    }
}
