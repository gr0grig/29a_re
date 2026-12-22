/* display.c - Direct3D 8 device creation, projection and camera. */
#include <string.h>
#include "intro.h"

/* 004012c6 (inline D3DXMatrixIdentity) */
static void matrix_identity(D3DMATRIX *m)
{
    memset(m, 0, sizeof *m);
    m->m[0][0] = m->m[1][1] = m->m[2][2] = m->m[3][3] = 1.0f;
}

/* 00401000 (constructor) */
Display *Display_Create(void)
{
    Display *d = (Display *)NEW(sizeof *d);

    if (d == NULL)
        return NULL;
    d->device = NULL;
    d->hwnd   = NULL;
    d->d3d    = Direct3DCreate8(D3D_SDK_VERSION);
    return d;       /* `ready` is not initialised here (nor in the original) */
}

/* 00401022, 00401042 */
void Display_Destroy(Display *d)
{
    if (d->device != NULL)
        d->device->lpVtbl->Release(d->device);
    if (d->d3d != NULL)
        d->d3d->lpVtbl->Release(d->d3d);
    Mem_Free(d);
}

/* 00401067 */
BYTE Display_IsReady(const Display *d)
{
    return d->ready;
}

/* 0040106b */
BYTE Display_SetWindow(Display *d, HWND hwnd)
{
    d->hwnd = hwnd;
    return TRUE;
}

/* 00401077: a second call only releases the device and reports failure */
static BYTE Display_CreateDevice(Display *d, int width, int height, DWORD format, BYTE fullscreen)
{
    D3DPRESENT_PARAMETERS pp;
    D3DDISPLAYMODE mode;
    D3DMATRIX world;

    if (d->hwnd == NULL)
        return FALSE;
    if (d->device != NULL) {
        d->device->lpVtbl->Release(d->device);
        d->device = NULL;
        return FALSE;
    }

    memset(&pp, 0, sizeof pp);
    if (fullscreen) {
        pp.BackBufferWidth  = width;
        pp.BackBufferHeight = height;
        pp.BackBufferFormat = format;
        pp.Windowed         = FALSE;
        pp.FullScreen_RefreshRateInHz      = 0;
        pp.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    } else {
        if (FAILED(d->d3d->lpVtbl->GetAdapterDisplayMode(d->d3d, D3DADAPTER_DEFAULT, &mode)))
            return FALSE;
        pp.Windowed         = TRUE;
        pp.BackBufferFormat = mode.Format;
    }
    pp.BackBufferCount        = 1;
    pp.SwapEffect             = D3DSWAPEFFECT_DISCARD;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D16;

    if (FAILED(d->d3d->lpVtbl->CreateDevice(d->d3d, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, d->hwnd,
                                            D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp,
                                            &d->device))) {
        d->device = NULL;
        return FALSE;
    }
    matrix_identity(&world);
    if (FAILED(d->device->lpVtbl->SetTransform(d->device, D3DTS_WORLD, &world)))
        return FALSE;
    d->ready = TRUE;
    return TRUE;
}

/* 004011ee: also hands the device to the engine */
static BYTE Display_SetProjection(Display *d, float fov, float z_near, float z_far)
{
    D3DMATRIX projection;

    if (!d->ready)
        return FALSE;
    matrix_identity(&projection);
    D3DXMatrixPerspectiveFovLH(&projection, fov, 1.0f, z_near, z_far);
    d->device->lpVtbl->SetTransform(d->device, D3DTS_PROJECTION, &projection);
    Engine_SetDevice(g_engine, d->device);
    return TRUE;
}

/* 00401165 */
BYTE Display_Init(Display *d, BYTE fullscreen)
{
    D3DVECTOR eye, at;

    eye.x = 0.0f;
    eye.y = 0.0f;
    eye.z = -18.0f;
    at.x = 0.0f;
    at.y = 0.0f;
    at.z = 1.0f;
    return Display_CreateDevice(d, 640, 480, D3DFMT_A8R8G8B8, fullscreen) &&
           Display_SetProjection(d, 3.1415927f / 4, 0.1f, 150.0f) &&
           Display_SetCamera(d, &eye, &at);
}

/* 00401254 */
IDirect3DDevice8 *Display_GetDevice(const Display *d)
{
    return d->device;
}

/* 00401258 */
BYTE Display_SetCamera(Display *d, const D3DVECTOR *eye, const D3DVECTOR *at)
{
    D3DMATRIX view;
    D3DVECTOR from = *eye, to = *at, up;

    up.x = 0.0f;
    up.y = 1.0f;
    up.z = 0.0f;
    D3DXMatrixLookAtLH(&view, &from, &to, &up);
    d->device->lpVtbl->SetTransform(d->device, D3DTS_VIEW, &view);
    return TRUE;
}
