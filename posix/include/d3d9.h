/* d3d9.h - the part of Direct3D 9 that the issue 7 intro uses; posix/d3d9_soft.c draws it with the processor. */
#ifndef POSIX_D3D9_H
#define POSIX_D3D9_H
#include <windows.h>

#define D3D_SDK_VERSION 32
#define D3DADAPTER_DEFAULT 0
#define D3DCREATE_SOFTWARE_VERTEXPROCESSING 0x20
#define D3DPRESENT_INTERVAL_IMMEDIATE 0x80000000u
#define D3DCLEAR_TARGET  1
#define D3DCLEAR_ZBUFFER 2
#define D3DUSAGE_WRITEONLY 0x008
#define D3DUSAGE_POINTS    0x040
#define D3DUSAGE_DYNAMIC   0x200
#define D3DLOCK_DISCARD    0x2000
#define D3DFVF_XYZ     0x002
#define D3DFVF_XYZRHW  0x004
#define D3DFVF_NORMAL  0x010
#define D3DFVF_DIFFUSE 0x040
#define D3DFVF_TEX1    0x100
#define D3DTA_DIFFUSE  0
#define D3DTA_TEXTURE  2
#define D3DCOLOR_XRGB(r, g, b) \
    ((D3DCOLOR)(0xFF000000u | ((DWORD)(r) & 255) << 16 | ((DWORD)(g) & 255) << 8 | ((DWORD)(b) & 255)))

typedef DWORD D3DCOLOR;
typedef enum { D3DFMT_A8R8G8B8 = 21, D3DFMT_X8R8G8B8 = 22, D3DFMT_D16 = 80 } D3DFORMAT;
typedef enum { D3DPOOL_DEFAULT, D3DPOOL_MANAGED } D3DPOOL;
typedef enum { D3DDEVTYPE_HAL = 1 } D3DDEVTYPE;
typedef enum { D3DSWAPEFFECT_DISCARD = 1 } D3DSWAPEFFECT;
typedef enum { D3DPT_POINTLIST = 1, D3DPT_TRIANGLELIST = 4 } D3DPRIMITIVETYPE;
typedef enum { D3DTS_VIEW = 2, D3DTS_PROJECTION = 3, D3DTS_WORLD = 256 } D3DTRANSFORMSTATETYPE;
typedef enum { D3DCULL_NONE = 1, D3DCULL_CW, D3DCULL_CCW } D3DCULL;
typedef enum { D3DBLEND_ZERO = 1, D3DBLEND_ONE = 2, D3DBLEND_SRCALPHA = 5, D3DBLEND_INVSRCALPHA = 6 } D3DBLEND;
typedef enum { D3DSAMP_MAGFILTER = 5, D3DSAMP_MINFILTER = 6 } D3DSAMPLERSTATETYPE;
typedef enum { D3DTEXF_POINT = 1, D3DTEXF_LINEAR = 2 } D3DTEXTUREFILTERTYPE;
typedef enum { D3DTSS_COLOROP = 1, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP } D3DTEXTURESTAGESTATETYPE;
typedef enum { D3DTOP_SELECTARG1 = 2, D3DTOP_MODULATE = 4 } D3DTEXTUREOP;
typedef enum { D3DLIGHT_POINT = 1 } D3DLIGHTTYPE;
typedef enum {
    D3DRS_ZENABLE = 7, D3DRS_ZWRITEENABLE = 14, D3DRS_SRCBLEND = 19, D3DRS_DESTBLEND = 20, D3DRS_CULLMODE = 22,
    D3DRS_ALPHABLENDENABLE = 27, D3DRS_CLIPPING = 136, D3DRS_LIGHTING = 137, D3DRS_POINTSIZE = 154,
    D3DRS_POINTSPRITEENABLE = 156, D3DRS_POINTSCALEENABLE = 157, D3DRS_POINTSCALE_A = 158, D3DRS_POINTSCALE_B = 159,
    D3DRS_POINTSCALE_C = 160, D3DRS_COUNT = 256
} D3DRENDERSTATETYPE;

typedef struct D3DVECTOR { float x, y, z; } D3DVECTOR;
typedef struct D3DMATRIX { float m[4][4]; } D3DMATRIX;
typedef struct D3DCOLORVALUE { float r, g, b, a; } D3DCOLORVALUE;
typedef struct D3DMATERIAL9 { D3DCOLORVALUE Diffuse, Ambient, Specular, Emissive; float Power; } D3DMATERIAL9;
typedef struct D3DLIGHT9 {
    D3DLIGHTTYPE Type;
    D3DCOLORVALUE Diffuse, Specular, Ambient;
    D3DVECTOR Position, Direction;
    float Range, Falloff, Attenuation0, Attenuation1, Attenuation2, Theta, Phi;
} D3DLIGHT9;
typedef struct D3DDISPLAYMODE { UINT Width, Height, RefreshRate; D3DFORMAT Format; } D3DDISPLAYMODE;
typedef struct D3DLOCKED_RECT { INT Pitch; void *pBits; } D3DLOCKED_RECT;
typedef struct D3DRECT { LONG x1, y1, x2, y2; } D3DRECT;
typedef struct D3DPRESENT_PARAMETERS {
    UINT BackBufferWidth, BackBufferHeight;
    D3DFORMAT BackBufferFormat;
    UINT BackBufferCount;
    D3DSWAPEFFECT SwapEffect;
    BOOL Windowed, EnableAutoDepthStencil;
    D3DFORMAT AutoDepthStencilFormat;
    UINT FullScreen_RefreshRateInHz, PresentationInterval;
} D3DPRESENT_PARAMETERS;

typedef struct IUnknown               { const struct IUnknownVtbl *lpVtbl; } IUnknown;
typedef struct IDirect3D9             { const struct IDirect3D9Vtbl *lpVtbl; } IDirect3D9;
typedef struct IDirect3DDevice9       { const struct IDirect3DDevice9Vtbl *lpVtbl; } IDirect3DDevice9;
typedef struct IDirect3DVertexBuffer9 { const struct IDirect3DVertexBuffer9Vtbl *lpVtbl; } IDirect3DVertexBuffer9;
typedef struct IDirect3DTexture9      { const struct IDirect3DTexture9Vtbl *lpVtbl; } IDirect3DTexture9;
typedef struct IDirect3DTexture9      IDirect3DBaseTexture9;

struct IUnknownVtbl { DWORD (*Release)(IUnknown *); };
struct IDirect3D9Vtbl {
    DWORD   (*Release)(IDirect3D9 *);
    HRESULT (*GetAdapterDisplayMode)(IDirect3D9 *, UINT, D3DDISPLAYMODE *);
    HRESULT (*CreateDevice)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
};
struct IDirect3DVertexBuffer9Vtbl {
    DWORD   (*Release)(IDirect3DVertexBuffer9 *);
    HRESULT (*Lock)(IDirect3DVertexBuffer9 *, UINT, UINT, void **, DWORD);
    HRESULT (*Unlock)(IDirect3DVertexBuffer9 *);
};
struct IDirect3DTexture9Vtbl {
    DWORD   (*Release)(IDirect3DTexture9 *);
    HRESULT (*LockRect)(IDirect3DTexture9 *, UINT, D3DLOCKED_RECT *, const RECT *, DWORD);
    HRESULT (*UnlockRect)(IDirect3DTexture9 *, UINT);
};
struct IDirect3DDevice9Vtbl {
    DWORD   (*Release)(IDirect3DDevice9 *);
    HRESULT (*SetTransform)(IDirect3DDevice9 *, D3DTRANSFORMSTATETYPE, const D3DMATRIX *);
    HRESULT (*CreateVertexBuffer)(IDirect3DDevice9 *, UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9 **, HANDLE *);
    HRESULT (*CreateTexture)(IDirect3DDevice9 *, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9 **, HANDLE *);
    HRESULT (*SetTexture)(IDirect3DDevice9 *, DWORD, IDirect3DBaseTexture9 *);
    HRESULT (*SetFVF)(IDirect3DDevice9 *, DWORD);
    HRESULT (*SetStreamSource)(IDirect3DDevice9 *, UINT, IDirect3DVertexBuffer9 *, UINT, UINT);
    HRESULT (*DrawPrimitive)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT);
    HRESULT (*SetRenderState)(IDirect3DDevice9 *, D3DRENDERSTATETYPE, DWORD);
    HRESULT (*SetSamplerState)(IDirect3DDevice9 *, DWORD, D3DSAMPLERSTATETYPE, DWORD);
    HRESULT (*SetTextureStageState)(IDirect3DDevice9 *, DWORD, D3DTEXTURESTAGESTATETYPE, DWORD);
    HRESULT (*SetMaterial)(IDirect3DDevice9 *, const D3DMATERIAL9 *);
    HRESULT (*SetLight)(IDirect3DDevice9 *, DWORD, const D3DLIGHT9 *);
    HRESULT (*LightEnable)(IDirect3DDevice9 *, DWORD, BOOL);
    HRESULT (*Clear)(IDirect3DDevice9 *, DWORD, const D3DRECT *, DWORD, D3DCOLOR, float, DWORD);
    HRESULT (*BeginScene)(IDirect3DDevice9 *);
    HRESULT (*EndScene)(IDirect3DDevice9 *);
    HRESULT (*Present)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const void *);
};
IDirect3D9 *Direct3DCreate9(UINT version);
#endif
