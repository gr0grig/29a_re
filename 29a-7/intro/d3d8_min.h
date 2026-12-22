/* d3d8_min.h - the minimal part of the Direct3D 8 SDK headers needed by the intro.
 * Current Windows SDKs no longer ship d3d8.h.  The method order is the one of the public D3D8
 * COM interfaces (DirectX 8.0/8.1 SDK); methods the intro does not call are plain slots. */
#ifndef D3D8_MIN_H
#define D3D8_MIN_H

#include <windows.h>

#define D3D_SDK_VERSION 220

typedef DWORD D3DCOLOR;
#define D3DCOLOR_XRGB(r,g,b) \
    ((D3DCOLOR)((((0xffffff00 | (DWORD)(r)) << 8 | (DWORD)(g)) << 8) | (DWORD)(b)))

/* ---- constants ---- */
#define D3DADAPTER_DEFAULT              0
#define D3DDEVTYPE_HAL                  1
#define D3DCREATE_SOFTWARE_VERTEXPROCESSING 0x20
#define D3DSWAPEFFECT_DISCARD           1
#define D3DPRESENT_INTERVAL_IMMEDIATE   0x80000000
#define D3DFMT_A8R8G8B8                 21
#define D3DFMT_D16                      80
#define D3DPOOL_DEFAULT                 0
#define D3DPOOL_MANAGED                 1
#define D3DUSAGE_WRITEONLY              0x008
#define D3DUSAGE_POINTS                 0x040
#define D3DUSAGE_DYNAMIC                0x200
#define D3DLOCK_DISCARD                 0x2000
#define D3DCLEAR_TARGET                 1
#define D3DCLEAR_ZBUFFER                2
#define D3DPT_POINTLIST                 1
#define D3DPT_TRIANGLELIST              4
#define D3DTS_VIEW                      2
#define D3DTS_PROJECTION                3
#define D3DTS_WORLD                     256
#define D3DLIGHT_POINT                  1

#define D3DFVF_XYZ                      0x002
#define D3DFVF_XYZRHW                   0x004
#define D3DFVF_NORMAL                   0x010
#define D3DFVF_DIFFUSE                  0x040
#define D3DFVF_TEX1                     0x100

/* render states */
#define D3DRS_ZENABLE                   7
#define D3DRS_ZWRITEENABLE              14
#define D3DRS_SRCBLEND                  19
#define D3DRS_DESTBLEND                 20
#define D3DRS_CULLMODE                  22
#define D3DRS_ALPHABLENDENABLE          27
#define D3DRS_CLIPPING                  136
#define D3DRS_LIGHTING                  137
#define D3DRS_POINTSIZE                 154
#define D3DRS_POINTSPRITEENABLE         156
#define D3DRS_POINTSCALEENABLE          157
#define D3DRS_POINTSCALE_A              158
#define D3DRS_POINTSCALE_B              159
#define D3DRS_POINTSCALE_C              160
#define D3DCULL_CCW                     3
#define D3DBLEND_ONE                    2
#define D3DBLEND_SRCALPHA               5
#define D3DBLEND_INVSRCALPHA            6

/* texture stage states */
#define D3DTSS_COLOROP                  1
#define D3DTSS_COLORARG1                2
#define D3DTSS_COLORARG2                3
#define D3DTSS_ALPHAOP                  4
#define D3DTSS_MAGFILTER                16
#define D3DTSS_MINFILTER                17
#define D3DTOP_SELECTARG1               2
#define D3DTOP_MODULATE                 4
#define D3DTA_DIFFUSE                   0
#define D3DTA_TEXTURE                   2
#define D3DTEXF_POINT                   1
#define D3DTEXF_LINEAR                  2

/* ---- structures ---- */
typedef struct D3DVECTOR { float x, y, z; } D3DVECTOR;
typedef struct D3DCOLORVALUE { float r, g, b, a; } D3DCOLORVALUE;
typedef struct D3DMATRIX { float m[4][4]; } D3DMATRIX;
typedef struct D3DLOCKED_RECT { INT Pitch; void *pBits; } D3DLOCKED_RECT;

typedef struct D3DDISPLAYMODE {
    UINT  Width, Height, RefreshRate;
    DWORD Format;
} D3DDISPLAYMODE;

typedef struct D3DPRESENT_PARAMETERS {
    UINT  BackBufferWidth, BackBufferHeight;
    DWORD BackBufferFormat;
    UINT  BackBufferCount;
    DWORD MultiSampleType;
    DWORD SwapEffect;
    HWND  hDeviceWindow;
    BOOL  Windowed;
    BOOL  EnableAutoDepthStencil;
    DWORD AutoDepthStencilFormat;
    DWORD Flags;
    UINT  FullScreen_RefreshRateInHz;
    UINT  FullScreen_PresentationInterval;
} D3DPRESENT_PARAMETERS;

typedef struct D3DMATERIAL8 {
    D3DCOLORVALUE Diffuse, Ambient, Specular, Emissive;
    float         Power;
} D3DMATERIAL8;

typedef struct D3DLIGHT8 {
    DWORD         Type;
    D3DCOLORVALUE Diffuse, Specular, Ambient;
    D3DVECTOR     Position, Direction;
    float         Range, Falloff;
    float         Attenuation0, Attenuation1, Attenuation2;
    float         Theta, Phi;
} D3DLIGHT8;

/* ---- interfaces ---- */
typedef struct IDirect3D8             IDirect3D8;
typedef struct IDirect3DDevice8       IDirect3DDevice8;
typedef struct IDirect3DTexture8      IDirect3DTexture8;
typedef struct IDirect3DVertexBuffer8 IDirect3DVertexBuffer8;

#define SLOT(name)  void *name;
#define COM_METHOD(type, name)  type (STDMETHODCALLTYPE *name)

typedef struct IDirect3D8Vtbl {
    SLOT(QueryInterface) SLOT(AddRef)
    COM_METHOD(ULONG, Release)(IDirect3D8 *self);                                        /* 08 */
    SLOT(RegisterSoftwareDevice) SLOT(GetAdapterCount) SLOT(GetAdapterIdentifier)
    SLOT(GetAdapterModeCount) SLOT(EnumAdapterModes)
    COM_METHOD(HRESULT, GetAdapterDisplayMode)(IDirect3D8 *self, UINT adapter,
                                               D3DDISPLAYMODE *mode);                    /* 20 */
    SLOT(CheckDeviceType) SLOT(CheckDeviceFormat) SLOT(CheckDeviceMultiSampleType)
    SLOT(CheckDepthStencilMatch) SLOT(GetDeviceCaps) SLOT(GetAdapterMonitor)
    COM_METHOD(HRESULT, CreateDevice)(IDirect3D8 *self, UINT adapter, DWORD device_type,
                                      HWND focus, DWORD flags, D3DPRESENT_PARAMETERS *pp,
                                      IDirect3DDevice8 **device);                        /* 3c */
} IDirect3D8Vtbl;

typedef struct IDirect3DDevice8Vtbl {
    SLOT(QueryInterface) SLOT(AddRef)
    COM_METHOD(ULONG, Release)(IDirect3DDevice8 *self);                                  /* 08 */
    SLOT(TestCooperativeLevel) SLOT(GetAvailableTextureMem) SLOT(ResourceManagerDiscardBytes)
    SLOT(GetDirect3D) SLOT(GetDeviceCaps) SLOT(GetDisplayMode) SLOT(GetCreationParameters)
    SLOT(SetCursorProperties) SLOT(SetCursorPosition) SLOT(ShowCursor)
    SLOT(CreateAdditionalSwapChain) SLOT(Reset)
    COM_METHOD(HRESULT, Present)(IDirect3DDevice8 *self, const RECT *src, const RECT *dst,
                                 HWND window, const RGNDATA *dirty);                     /* 3c */
    SLOT(GetBackBuffer) SLOT(GetRasterStatus) SLOT(SetGammaRamp) SLOT(GetGammaRamp)
    COM_METHOD(HRESULT, CreateTexture)(IDirect3DDevice8 *self, UINT width, UINT height,
                                       UINT levels, DWORD usage, DWORD format, DWORD pool,
                                       IDirect3DTexture8 **texture);                     /* 50 */
    SLOT(CreateVolumeTexture) SLOT(CreateCubeTexture)
    COM_METHOD(HRESULT, CreateVertexBuffer)(IDirect3DDevice8 *self, UINT length, DWORD usage,
                                            DWORD fvf, DWORD pool,
                                            IDirect3DVertexBuffer8 **buffer);            /* 5c */
    SLOT(CreateIndexBuffer) SLOT(CreateRenderTarget) SLOT(CreateDepthStencilSurface)
    SLOT(CreateImageSurface) SLOT(CopyRects) SLOT(UpdateTexture) SLOT(GetFrontBuffer)
    SLOT(SetRenderTarget) SLOT(GetRenderTarget) SLOT(GetDepthStencilSurface)
    COM_METHOD(HRESULT, BeginScene)(IDirect3DDevice8 *self);                             /* 88 */
    COM_METHOD(HRESULT, EndScene)(IDirect3DDevice8 *self);                               /* 8c */
    COM_METHOD(HRESULT, Clear)(IDirect3DDevice8 *self, DWORD count, const void *rects,
                               DWORD flags, D3DCOLOR color, float z, DWORD stencil);     /* 90 */
    COM_METHOD(HRESULT, SetTransform)(IDirect3DDevice8 *self, DWORD state,
                                      const D3DMATRIX *matrix);                          /* 94 */
    SLOT(GetTransform) SLOT(MultiplyTransform) SLOT(SetViewport) SLOT(GetViewport)
    COM_METHOD(HRESULT, SetMaterial)(IDirect3DDevice8 *self, const D3DMATERIAL8 *m);     /* a8 */
    SLOT(GetMaterial)
    COM_METHOD(HRESULT, SetLight)(IDirect3DDevice8 *self, DWORD index,
                                  const D3DLIGHT8 *light);                               /* b0 */
    SLOT(GetLight)
    COM_METHOD(HRESULT, LightEnable)(IDirect3DDevice8 *self, DWORD index, BOOL enable);  /* b8 */
    SLOT(GetLightEnable) SLOT(SetClipPlane) SLOT(GetClipPlane)
    COM_METHOD(HRESULT, SetRenderState)(IDirect3DDevice8 *self, DWORD state, DWORD v);   /* c8 */
    SLOT(GetRenderState) SLOT(BeginStateBlock) SLOT(EndStateBlock) SLOT(ApplyStateBlock)
    SLOT(CaptureStateBlock) SLOT(DeleteStateBlock) SLOT(CreateStateBlock) SLOT(SetClipStatus)
    SLOT(GetClipStatus) SLOT(GetTexture)
    COM_METHOD(HRESULT, SetTexture)(IDirect3DDevice8 *self, DWORD stage,
                                    IDirect3DTexture8 *texture);                         /* f4 */
    SLOT(GetTextureStageState)
    COM_METHOD(HRESULT, SetTextureStageState)(IDirect3DDevice8 *self, DWORD stage,
                                              DWORD type, DWORD value);                  /* fc */
    SLOT(ValidateDevice) SLOT(GetInfo) SLOT(SetPaletteEntries) SLOT(GetPaletteEntries)
    SLOT(SetCurrentTexturePalette) SLOT(GetCurrentTexturePalette)
    COM_METHOD(HRESULT, DrawPrimitive)(IDirect3DDevice8 *self, DWORD type, UINT start,
                                       UINT count);                                      /* 118 */
    SLOT(DrawIndexedPrimitive) SLOT(DrawPrimitiveUP) SLOT(DrawIndexedPrimitiveUP)
    SLOT(ProcessVertices) SLOT(CreateVertexShader)
    COM_METHOD(HRESULT, SetVertexShader)(IDirect3DDevice8 *self, DWORD handle_or_fvf);   /* 130 */
    SLOT(GetVertexShader) SLOT(DeleteVertexShader) SLOT(SetVertexShaderConstant)
    SLOT(GetVertexShaderConstant) SLOT(GetVertexShaderDeclaration) SLOT(GetVertexShaderFunction)
    COM_METHOD(HRESULT, SetStreamSource)(IDirect3DDevice8 *self, UINT stream,
                                         IDirect3DVertexBuffer8 *buffer, UINT stride);   /* 14c */
    /* GetStreamSource, SetIndices, ... follow */
} IDirect3DDevice8Vtbl;

typedef struct IDirect3DVertexBuffer8Vtbl {
    SLOT(QueryInterface) SLOT(AddRef)
    COM_METHOD(ULONG, Release)(IDirect3DVertexBuffer8 *self);                            /* 08 */
    SLOT(GetDevice) SLOT(SetPrivateData) SLOT(GetPrivateData) SLOT(FreePrivateData)
    SLOT(SetPriority) SLOT(GetPriority) SLOT(PreLoad) SLOT(GetType)
    COM_METHOD(HRESULT, Lock)(IDirect3DVertexBuffer8 *self, UINT offset, UINT size,
                              BYTE **data, DWORD flags);                                 /* 2c */
    COM_METHOD(HRESULT, Unlock)(IDirect3DVertexBuffer8 *self);                           /* 30 */
    SLOT(GetDesc)
} IDirect3DVertexBuffer8Vtbl;

typedef struct IDirect3DTexture8Vtbl {
    SLOT(QueryInterface) SLOT(AddRef)
    COM_METHOD(ULONG, Release)(IDirect3DTexture8 *self);                                 /* 08 */
    SLOT(GetDevice) SLOT(SetPrivateData) SLOT(GetPrivateData) SLOT(FreePrivateData)
    SLOT(SetPriority) SLOT(GetPriority) SLOT(PreLoad) SLOT(GetType) SLOT(SetLOD) SLOT(GetLOD)
    SLOT(GetLevelCount) SLOT(GetLevelDesc) SLOT(GetSurfaceLevel)
    COM_METHOD(HRESULT, LockRect)(IDirect3DTexture8 *self, UINT level, D3DLOCKED_RECT *out,
                                  const RECT *rect, DWORD flags);                        /* 40 */
    COM_METHOD(HRESULT, UnlockRect)(IDirect3DTexture8 *self, UINT level);                /* 44 */
    SLOT(AddDirtyRect)
} IDirect3DTexture8Vtbl;

struct IDirect3D8             { const IDirect3D8Vtbl *lpVtbl; };
struct IDirect3DDevice8       { const IDirect3DDevice8Vtbl *lpVtbl; };
struct IDirect3DVertexBuffer8 { const IDirect3DVertexBuffer8Vtbl *lpVtbl; };
struct IDirect3DTexture8      { const IDirect3DTexture8Vtbl *lpVtbl; };

IDirect3D8 *WINAPI Direct3DCreate8(UINT sdk_version);   /* d3d8.dll */

/* ---- D3DX8 (statically linked, 0x4042f5-0x412a17) ---- */
D3DMATRIX *WINAPI D3DXMatrixPerspectiveFovLH(D3DMATRIX *out, float fovy, float aspect,
                                             float zn, float zf);                        /* 00405c86 */
D3DMATRIX *WINAPI D3DXMatrixLookAtLH(D3DMATRIX *out, const D3DVECTOR *eye,
                                     const D3DVECTOR *at, const D3DVECTOR *up);          /* 004073d9 */

#endif
