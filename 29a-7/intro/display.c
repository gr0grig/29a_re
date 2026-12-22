/* display.c - Direct3D 9 device creation, projection and camera. */
#include <math.h>
#include <string.h>
#include "intro.h"

/* 004012c6 (inline D3DXMatrixIdentity) */
static void matrix_identity(D3DMATRIX *m)
{
    memset(m, 0, sizeof *m);
    m->m[0][0] = m->m[1][1] = m->m[2][2] = m->m[3][3] = 1.0f;
}

static float dot(const D3DVECTOR *a, const D3DVECTOR *b)
{
    return a->x * b->x + a->y * b->y + a->z * b->z;
}

static void cross_normalized(D3DVECTOR *out, const D3DVECTOR *a, const D3DVECTOR *b)
{
    float length;
    D3DVECTOR v;

    v.x = a->y * b->z - a->z * b->y;
    v.y = a->z * b->x - a->x * b->z;
    v.z = a->x * b->y - a->y * b->x;
    length = (float)sqrt(dot(&v, &v));
    if (length > 0.0f) {
        v.x /= length;
        v.y /= length;
        v.z /= length;
    }
    *out = v;
}

void Matrix_LookAtLH(D3DMATRIX *out, const D3DVECTOR *eye, const D3DVECTOR *at, const D3DVECTOR *up)
{
    D3DVECTOR x, y, z;
    float length;

    z.x = at->x - eye->x;
    z.y = at->y - eye->y;
    z.z = at->z - eye->z;
    length = (float)sqrt(dot(&z, &z));
    if (length > 0.0f) {
        z.x /= length;
        z.y /= length;
        z.z /= length;
    }
    cross_normalized(&x, up, &z);
    cross_normalized(&y, &z, &x);
    matrix_identity(out);
    out->m[0][0] = x.x; out->m[1][0] = x.y; out->m[2][0] = x.z; out->m[3][0] = -dot(&x, eye);
    out->m[0][1] = y.x; out->m[1][1] = y.y; out->m[2][1] = y.z; out->m[3][1] = -dot(&y, eye);
    out->m[0][2] = z.x; out->m[1][2] = z.y; out->m[2][2] = z.z; out->m[3][2] = -dot(&z, eye);
}

void Matrix_PerspectiveFovLH(D3DMATRIX *out, float fovy, float aspect, float zn, float zf)
{
    float scale = (float)(1.0 / tan(fovy / 2));

    memset(out, 0, sizeof *out);
    out->m[0][0] = scale / aspect;
    out->m[1][1] = scale;
    out->m[2][2] = zf / (zf - zn);
    out->m[2][3] = 1.0f;
    out->m[3][2] = -zn * zf / (zf - zn);
}

/* 00401000 (constructor) */
Display *Display_Create(void)
{
    Display *d = (Display *)NEW(sizeof *d);

    if (d == NULL)
        return NULL;
    d->device = NULL;
    d->hwnd   = NULL;
    d->d3d    = Direct3DCreate9(D3D_SDK_VERSION);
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
        pp.FullScreen_RefreshRateInHz = 0;
    } else {
        if (FAILED(d->d3d->lpVtbl->GetAdapterDisplayMode(d->d3d, D3DADAPTER_DEFAULT, &mode)))
            return FALSE;
        pp.BackBufferWidth  = width;            /* stretched to the window by Present() */
        pp.BackBufferHeight = height;
        pp.Windowed         = TRUE;
        pp.BackBufferFormat = mode.Format;
    }
    pp.PresentationInterval   = D3DPRESENT_INTERVAL_IMMEDIATE;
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
    Matrix_PerspectiveFovLH(&projection, fov, 1.0f, z_near, z_far);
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
IDirect3DDevice9 *Display_GetDevice(const Display *d)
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
    Matrix_LookAtLH(&view, &from, &to, &up);
    d->device->lpVtbl->SetTransform(d->device, D3DTS_VIEW, &view);
    return TRUE;
}
