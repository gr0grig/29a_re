/* intro.h - classes of the 29A #7 intro.
 *
 * The original is C++.  Every class has a vtable that holds just the virtual destructor; here the
 * objects are plain structs with X_Create / X_Destroy functions.  The vtable pointer (offset 0)
 * is left out, the offsets in the comments are the original ones. */
#ifndef INTRO_H
#define INTRO_H

#include <windows.h>
#include "d3d9_port.h"

/* ---- memtrack.c: debug allocator (operator new/delete with __FILE__ and __LINE__) ---- */
void *Mem_Alloc(size_t size, const char *file, int line);
void  Mem_Free(void *p);
void  Mem_Report(void);
#define NEW(size) Mem_Alloc((size), __FILE__, __LINE__)

/* ---- timer.c ---- */
typedef struct Timer { LARGE_INTEGER stamp[1]; } Timer;     /* +08, number of slots unknown */
void Timer_Start(Timer *t, int slot);

/* ---- window.c ---- */
typedef struct Window { char class_name[80]; } Window;      /* +04, sizeof == 0x54 */
Window *Window_Create(const char *class_name, WNDPROC wndproc);
void    Window_Destroy(Window *w);
HWND    Window_Open(Window *w, const char *title, int width, int height);
int     Window_PumpMessage(void);                           /* -1 after WM_QUIT, else 0 */

/* ---- display.c: Direct3D device and camera ---- */
typedef struct Display {                                    /* sizeof == 0x14 */
    BYTE              ready;            /* +04 */
    IDirect3D9       *d3d;              /* +08 */
    IDirect3DDevice9 *device;           /* +0c */
    HWND              hwnd;             /* +10 */
} Display;
Display          *Display_Create(void);
void              Display_Destroy(Display *d);
BYTE              Display_IsReady(const Display *d);
BYTE              Display_SetWindow(Display *d, HWND hwnd);
BYTE              Display_Init(Display *d, BYTE fullscreen);
IDirect3DDevice9 *Display_GetDevice(const Display *d);
BYTE              Display_SetCamera(Display *d, const D3DVECTOR *eye, const D3DVECTOR *at);

/* ---- lights.c ---- */
#define MAX_LIGHTS 25
enum { LIGHT_FREE = 0, LIGHT_FLICKER = 2, LIGHT_BLINK = 3 };

typedef struct LightSlot {                                  /* sizeof == 0x70 */
    D3DLIGHT9 light;                    /* +00 */
    int       mode;                     /* +68 LIGHT_xxx */
    float     intensity;                /* +6c */
} LightSlot;

typedef struct Lights {                                     /* sizeof == 0xaf8 */
    LightSlot         slot[MAX_LIGHTS]; /* +04 */
    IDirect3DDevice9 *device;           /* +af4 */
} Lights;
Lights *Lights_Create(void);
void    Lights_Destroy(Lights *l);
void    Lights_Init(Lights *l);
void    Lights_Update(Lights *l);

/* ---- particles.c ---- */
#define MAX_PARTICLES 128

#define PF_ALIVE    0x01
#define PF_FADE     0x02    /* intensity drops by `fade` per frame, dies at 0 */
#define PF_FALL     0x04    /* light gravity */
#define PF_FALL2    0x08    /* stronger gravity */
#define PF_DIM      0x20    /* colour is scaled by a constant intensity */
#define PF_WANDER   0x40    /* random horizontal acceleration */
#define PF_SPARKLE  0x80    /* flickers, then turns into PF_FADE */

typedef struct Particle {                                   /* sizeof == 0x2c */
    DWORD     flags;                    /* +00 PF_xxx */
    D3DVECTOR pos;                      /* +04 */
    D3DVECTOR vel;                      /* +10 */
    D3DCOLOR  color;                    /* +1c */
    int       life;                     /* +20 frames left, 0 = no limit */
    float     intensity;                /* +24 */
    float     fade;                     /* +28 */
} Particle;

typedef struct Particles {                                  /* sizeof == 0x1610 */
    int                     visible;    /* +0004 */
    Particle                item[MAX_PARTICLES];    /* +0008 */
    IDirect3DVertexBuffer9 *vertices;   /* +1608 */
    IDirect3DTexture9      *texture;    /* +160c */
} Particles;
Particles *Particles_Create(void);
void       Particles_Destroy(Particles *p);
void       Particles_Init(Particles *p);
void       Particles_Update(Particles *p);
void       Particles_Draw(Particles *p);
int        Particles_Add(Particles *p, const Particle *src);

/* ---- engine.c: scene, credits, noise and the frame loop body ---- */
typedef struct Engine {                                     /* sizeof == 0x2c */
    IDirect3DVertexBuffer9 *scene_vb;       /* +04 */
    IDirect3DVertexBuffer9 *titles_vb;      /* +08 */
    IDirect3DVertexBuffer9 *noise_vb;       /* +0c */
    IUnknown               *unused;         /* +10 released if set, never set */
    int                     vertex_count;   /* +14 */
    int                     triangle_count; /* +18 */
    IDirect3DDevice9       *device;         /* +1c */
    IDirect3DTexture9      *scene_tex;      /* +20 */
    IDirect3DTexture9      *titles_tex;     /* +24 */
    IDirect3DTexture9      *noise_tex;      /* +28 */
} Engine;
Engine *Engine_Create(void);
void    Engine_Destroy(Engine *e);
BYTE    Engine_SetDevice(Engine *e, IDirect3DDevice9 *device);
BYTE    Engine_Init(Engine *e);
BYTE    Engine_LoadModel(Engine *e, WORD resource_id);
void    Engine_RenderFrame(Engine *e);
BYTE    LoadTextureResource(WORD resource_id, IDirect3DTexture9 **texture);

/* ---- song.c ---- */
void Song_Start(void);

/* ---- main.c: global objects ---- */
extern Engine    *g_engine;         /* 00418d7c */
extern Timer      g_timer;          /* 00418d80 */
extern Display   *g_display;        /* 00418e08 */
extern Particles *g_particles;      /* 00418e0c */
extern Window    *g_window;         /* 00418e10 */
extern Lights    *g_lights;         /* 00418e18 */
extern D3DVECTOR  g_camera_eye;     /* 00417098 */
extern D3DVECTOR  g_camera_target;  /* 00418d70 */

#endif
