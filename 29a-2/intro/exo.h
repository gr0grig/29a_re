/*
 * exo.h - "EXOMOTION 1.9 (c) 1997-1998 by Khroma / EXOBIT": 2D part of the
 * engine used by the 29A #2 intro.
 *
 * Reconstructed from a PMODE/W flat image built with Watcom C++ 10.x.  The
 * original is C++; here a class is a struct plus Class_Method(self, ...)
 * functions, and the only virtual functions (Render and Command of CEffect)
 * go through a table of function pointers, at the same offset (+0x10) as the
 * compiler generated vtable pointer.
 *
 * Every structure is byte packed, as in the original (see the size checks at
 * the end of the file).  Addresses in comments are those of the image, which
 * is linked at 0x10000.
 */
#ifndef EXO_H
#define EXO_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dos_compat.h"

#pragma pack(push, 1)

/* ------------------------------------------------------------------ time */

/* The timer callback runs at 70 Hz and adds TIMER_STEP to the clock, so one
 * clock unit is one tick of the PC's 1.193181 MHz timer. */
#define TIMER_STEP      0x4295              /* 1193181 / 70 */
#define SECONDS_PER_TICK 8.380957865483651e-07f   /* 1 / 1193181 */

void Timer_Tick(void);
void Timer_Reset(void);
int  Timer_Now(void);

/* --------------------------------------------------------------- CArray<T> */

/* What the template instances differ in: the element size and the element
 * constructor / destructor. */
typedef struct CArrayType {
    int   size;
    void (*construct)(void *item);
    void (*destroy)(void *item);
} CArrayType;

typedef struct CArray {
    int   count;
    int   capacity;
    int   grow;             /* elements added when full */
    int   grow_count;       /* grow doubles every second reallocation */
    int   initial_grow;
    char *data;
} CArray;                                   /* 0x18 bytes */

void CArray_Construct(CArray *self, const CArrayType *type, int capacity);
void CArray_Destruct(CArray *self, const CArrayType *type);
void CArray_Clear(CArray *self, const CArrayType *type);
int  CArray_Add(CArray *self, const CArrayType *type, const void *item);

/* ----------------------------------------------------------------- CError */

/* Base of every class that can fail: "[ClassName] " + index of the message. */
typedef struct CError {
    char               name[64];
    int                error;               /* -1 = none */
    const char *const *messages;
} CError;                                   /* 0x48 bytes */

void        CError_Construct(CError *self, const char *cls, const char *const *msg);
const char *CError_Text(const CError *self);

typedef struct POINT {
    int x, y;
} POINT;

/* ------------------------------------------------------------------- CMap */

enum { MAP_GRAY8 = 0, MAP_555 = 1, MAP_565 = 2, MAP_RGB24 = 3, MAP_RGB32 = 4 };

typedef struct CMap {
    int   width;
    int   height;
    int   format;           /* MAP_xxx */
    int   levels;           /* always 1: mip levels were never used */
    int   pitch;            /* bytes per line */
    int   bytespp;
    void *data[8];
    char  name[64];
} CMap;                                     /* 0x78 bytes */

void CMap_Construct(CMap *self);
void CMap_Destruct(CMap *self);
void CMap_Free(CMap *self);
int  CMap_BytesPerPixel(CMap *self, int format);
int  CMap_LoadJpeg(CMap *self, const char *name, int width, int height, int format);
int  CMap_Create(CMap *self, const char *name, int width, int height, int format,
                 void *data);
void CMap_Convert(CMap *self, int gray, const u8 *src);
void CMap_ToGray8(CMap *self, int gray, const u8 *src);
void CMap_To565(CMap *self, int gray, const u8 *src);
void CMap_To24(CMap *self, int gray, const u8 *src);
int  CMap_Resize(CMap *self, int src_w, int src_h, int gray, const u8 *src, u8 **out);
void CMap_Gradient(CMap *self, const u8 corners[12]);
int  CMap_Fill(CMap *self, const u16 *colour);
int  CMap_CopyRect(CMap *self, const CMap *src, const POINT *pos);

/* --------------------------------------------------------------- CMapList */

typedef struct CMapList {
    CError base;
    CArray maps;            /* of CMap */
} CMapList;                                 /* 0x60 bytes */

struct CWindow;

CMapList *CMapList_Construct(CMapList *self);
void      CMapList_Destruct(CMapList *self);
void      CMapList_Clear(CMapList *self);
CMap     *CMapList_Load(CMapList *self, const char *name, int w, int h, int format);
CMap     *CMapList_FromWindow(CMapList *self, const char *name, struct CWindow *win);
CMap     *CMapList_Create(CMapList *self, const char *name, int w, int h, int format,
                          void *data);

/* ----------------------------------------------------------------- CVideo */

typedef struct VbeInfo {                    /* INT 10h AX=4F00h */
    char signature[4];
    u16  version;           /* 0x0102, 0x0200 ... */
    u32  oem_string;        /* seg:off */
    u32  capabilities;
    u32  mode_list;         /* seg:off, words, 0xffff terminated */
    u16  total_memory;      /* 64 KB units */
    u8   reserved[0x200 - 0x14];
} VbeInfo;

typedef struct VbeModeInfo {                /* INT 10h AX=4F01h */
    u16 attributes;         /* bit 0 supported, bit 7 linear frame buffer */
    u8  win_a, win_b;
    u16 win_granularity;    /* KB */
    u16 win_size;
    u16 win_a_seg, win_b_seg;
    u32 win_func;
    u16 pitch;
    u16 width, height;
    u8  char_w, char_h;
    u8  planes;
    u8  bpp;
    u8  misc[0x28 - 0x1a];
    u32 lfb_physical;
    u8  reserved[0x100 - 0x2c];
} VbeModeInfo;

typedef struct VideoMode {
    u16 width, height;      /* 0xffff = no mode */
    u8  bpp;
    u8  bytespp;
    int mode;
    int old_mode;           /* restored at exit; -1 = nothing to restore */
    int linear;
    u16 pitch;
    int frame_size;
    int reserved;
    int display_start;
    u8  bank;               /* current 64 KB bank */
    u8  bank_shift;         /* 64 KB bank -> window granularity units */
    int frames;
    u8 *framebuffer;
} VideoMode;                                /* 0x2a bytes */

typedef struct CVideo {
    CError       base;
    int          split_pending; /* the last pointer crosses a bank */
    u8          *split_buffer;  /* 16 lines */
    int          split_start;   /* offset in the first bank */
    int          split_end;     /* offset in the second one */
    int          prepared;
    int          active;
    int          tweak;         /* CRTC double scan: 480 -> 240 lines */
    VideoMode   *mode;
    VbeInfo     *vbe;
    VbeModeInfo *mode_info;
} CVideo;                                   /* 0x70 bytes */

int     CVideo_FrameCount(const CVideo *self);
CVideo *CVideo_Construct(CVideo *self);
void    CVideo_Destruct(CVideo *self);
int     CVideo_Setup(CVideo *self, unsigned bpp);
int     CVideo_Init(CVideo *self, int w, int h, int bpp, int linear, int tweak);
int     CVideo_Prepare(CVideo *self, int mode, int linear, int tweak);
void    CVideo_SetMode(CVideo *self);
void    CVideo_Restore(CVideo *self);
void    CVideo_EndFrame(CVideo *self);
void    CVideo_Clear(CVideo *self);
u8     *CVideo_GetPtr(CVideo *self, int x, int y, int lines);

/* -------------------------------------------------------------- CDatabase */

#define DB_MAGIC      0xdbefUL
#define DB_MAX_FILES  0x100
#define DB_NAME_LEN   14

typedef struct DbEntry {
    char name[DB_NAME_LEN];
    int  size;
} DbEntry;                                  /* 0x12 bytes */

typedef struct DbHeader {
    u32      magic;
    int      max_files;
    int      count;
    u32      reserved1, reserved2;
    u16      reserved3;     /* the first 0x16 bytes are the file header */
    DbEntry *entries;
    FILE    *file;
    int      is_open;
    char     filename[14];
} DbHeader;                                 /* 0x30 bytes */

#define DB_HEADER_SIZE 0x16

typedef struct CDatabase {
    CError    base;
    DbHeader *header;
} CDatabase;                                /* 0x4c bytes */

CDatabase *CDatabase_Construct(CDatabase *self);
void       CDatabase_Destruct(CDatabase *self);
int        CDatabase_Open(CDatabase *self, const char *filename);
int        CDatabase_Close(CDatabase *self);
int        CDatabase_Read(CDatabase *self, const char *name, void *buf, int size,
                          int offset);
int        CDatabase_FileSize(CDatabase *self, const char *name);
int        CDatabase_AddFile(CDatabase *self, const char *name);
int        CDatabase_DeleteFile(CDatabase *self);

/* ---------------------------------------------------------------- CEffect */

struct CEffect;

/* Commands understood by CEffect itself; the others are per class. */
enum {
    CMD_START_NOW = 0,      /* p1: new end time, or 0 */
    CMD_STOP_NOW  = 1,
    CMD_RESET     = 2,      /* restart the elapsed time counter */
    CMD_SEQUENCE  = 3,      /* p1: SeqValue, sent by CSequencer */
    CMD_SET_START = 4,
    CMD_SET_END   = 5
};

typedef struct CEffectVtbl {
    int (*render)(struct CEffect *self);
    int (*command)(struct CEffect *self, int cmd, void *p1, void *p2, int p3);
} CEffectVtbl;

typedef struct CEffect {
    int                start;   /* active while start <= now <= end */
    int                end;
    struct CWindow    *window;
    int                last;    /* time of the previous frame */
    const CEffectVtbl *vtbl;
} CEffect;                                  /* 0x14 bytes */

/* What a sequencer hands to its target for the current instant. */
typedef struct SeqValue {
    const void *from;       /* value of the current key */
    const void *to;         /* value of the next one */
    float       t;          /* 0..1 between them */
    int         param;      /* which parameter of the effect */
} SeqValue;

CEffect *CEffect_Construct(CEffect *self, struct CWindow *win, int start, int end);
void     CEffect_Destruct(CEffect *self);
int      CEffect_Command(CEffect *self, int cmd, void *p1, void *p2, int p3);
int      CEffect_Elapsed(CEffect *self);
void     CEffect_ResetTime(CEffect *self);
int      CEffect_Render(CEffect *self);

#define EFFECT_COMMAND(e, cmd, p1, p2) \
    (((CEffect *)(e))->vtbl->command((CEffect *)(e), (cmd), (void *)(p1), (void *)(p2), 0))

/* ---------------------------------------------------------------- CWindow */

enum {
    WIN_PRIVATE = 0,        /* own buffer, never shown by itself */
    WIN_BUFFERED = 1,       /* own buffer, copied to the screen when complete */
    WIN_DIRECT = 2,         /* draws straight into video memory */
    WIN_MAP = 3             /* rectangle of a CMap */
};

#define WIN_MAX_EFFECTS 16

typedef struct CWindow {
    CError   base;
    int      x0, y0, x1, y1;    /* inclusive */
    int      width, height;
    int      bpp;
    int      pitch;
    int      bytespp;
    u8      *buffer;
    int      unused1;
    int      mode;              /* WIN_xxx */
    int      unused2, unused3;
    CMap    *map;               /* WIN_MAP */
    CEffect *effects[WIN_MAX_EFFECTS];
    int      attached;
    int      presented;         /* effects done in this frame */
} CWindow;                                  /* 0xcc bytes */

CWindow *CWindow_Construct(CWindow *self, const POINT *p0, const POINT *p1, int bpp,
                           int mode, CMap *map);
void     CWindow_Destruct(CWindow *self);
u8      *CWindow_GetPtr(CWindow *self, const POINT *pos, int lines);
int      CWindow_Attach(CWindow *self, CEffect *effect);
int      CWindow_Detach(CWindow *self, CEffect *effect);
int      CWindow_Present(CWindow *self, CEffect *effect);
int      CWindow_Blit(CWindow *self);

/* ---------------------------------------------------------------- CEngine */

#define MAX_EFFECTS 64

/* The scheduler: the program calls it "CEngine" in its messages. */
typedef struct CEngine {
    CEffect *effects[MAX_EFFECTS];
    int      unused;
} CEngine;                                  /* 0x104 bytes */

CEngine *CEngine_Construct(CEngine *self);
int      CEngine_Frame(CEngine *self);
void     CEngine_Clear(CEngine *self);
int      CEngine_Add(CEngine *self, CEffect *effect);
int      CEngine_Remove(CEngine *self, CEffect *effect, int destroy);
void     CEngine_Start(CEngine *self);

/* ------------------------------------------------- CBaseSeq / CSequencer */

#define SEQ_MAX_KEYS 64

typedef struct CBaseSeq {
    CError base;
    int    index;           /* current interval */
    int    loop;            /* 0 stop at the last key, 1 wrap */
    int    mode;            /* always 0 */
    int    count;
    float *times;           /* length of every interval, in seconds */
    int    unused;
    float  elapsed;         /* inside the current interval */
} CBaseSeq;                                 /* 0x64 bytes */

CBaseSeq *CBaseSeq_Construct(CBaseSeq *self);
void      CBaseSeq_Destruct(CBaseSeq *self);
int       CBaseSeq_Init(CBaseSeq *self, int loop, int mode);
void      CBaseSeq_Free(CBaseSeq *self);
int       CBaseSeq_AddKey(CBaseSeq *self, float time);
int       CBaseSeq_Advance(CBaseSeq *self, float dt, int *from, int *to, float *t);

typedef struct SeqKey {
    float       time;       /* seconds; -1 ends the track */
    const void *value;
} SeqKey;

typedef struct SeqDef {
    int           loop;
    const SeqKey *track;
    void         *effect;   /* a CEffect */
    int           param;
} SeqDef;

enum { CMD_SEQ_DEFINE = 6 };    /* p1: SeqDef; p2: 0 intervals, 1 absolute times */

typedef struct CSequencer {
    CEffect       base;
    CError        err;
    CBaseSeq      seq;
    SeqDef        def;
    const SeqKey *track;
} CSequencer;                               /* 0xd4 bytes */

CSequencer *CSequencer_Construct(CSequencer *self, CWindow *win, int start, int end);
void        CSequencer_Destruct(CEffect *self);
int         CSequencer_Command(CEffect *self, int cmd, void *p1, void *p2, int p3);
int         CSequencer_Render(CEffect *self);

/* -------------------------------------------------------------- CRotozoom */

enum {                          /* CRotozoom: commands and sequence parameters */
    CMD_ROTO_MAPS = 6,          /* p1 texture (256x256), p2 mask (window size) */
    CMD_ROTO_SPIN = 7, CMD_ROTO_ZOOM_SPEED = 8, CMD_ROTO_CENTRE = 9,
    CMD_ROTO_THRESHOLD = 10,
    ROTO_SEQ_TEXTURE = 0, ROTO_SEQ_MASK, ROTO_SEQ_SPIN, ROTO_SEQ_ZOOM,
    ROTO_SEQ_SPEED_X, ROTO_SEQ_SPEED_Y
};

/* Per 4x4 block entry of the mask table. */
typedef struct RotoBlock {
    void (*draw)(void);
    int    unused;
} RotoBlock;

typedef struct CRotozoom {
    CEffect    base;
    CError     err;
    CMap      *texture;
    CMap      *mask;
    RotoBlock *blocks;
    float      angle;
    float      spin;            /* radians per second */
    float      zoom;            /* texels per pixel */
    float      zoom_speed;      /* set, never used */
    float      threshold;       /* of the mask, 0..1 */
    float      speed_x, speed_y;
    int        centre_x, centre_y;
    int        unused;
    int        polarity;        /* mask: 1 bright, 0 dark pixels are visible */
} CRotozoom;                                /* 0x94 bytes */

CRotozoom *CRotozoom_Construct(CRotozoom *self, CWindow *win, int start, int end,
                               int polarity);
void       CRotozoom_Destruct(CEffect *self);
int        CRotozoom_Command(CEffect *self, int cmd, void *p1, void *p2, int p3);
void       CRotozoom_BuildBlocks(CRotozoom *self);
int        CRotozoom_Render(CEffect *self);
void       CRotozoom_Draw(CRotozoom *self, const POINT *size, const int dy[2],
                          const int dx[2], int start[2]);

/* ------------------------------------------------------------------ CFade */

enum {                          /* CFade: commands and sequence parameters */
    CMD_FADE_SOURCE = 6, CMD_FADE_SOURCE2 = 7, CMD_FADE_COLOUR = 8,
    CMD_FADE_AMOUNT = 9, CMD_FADE_CROSS = 10, CMD_FADE_LIGHT = 11,
    FADE_SEQ_SOURCE = 0, FADE_SEQ_SOURCE2, FADE_SEQ_COLOUR, FADE_SEQ_AMOUNT,
    FADE_SEQ_CROSS, FADE_SEQ_LIGHT
};
enum { FADE_COLOUR = 0, FADE_CROSS = 1, FADE_ADD = 2 };

/* width is in pixels, even */
typedef void (*FadeLineFn)(u16 *dst, const u16 *src, const u16 *src2, int width);

typedef struct CFade {
    CEffect    base;
    CError     err;
    CMap      *source;
    CMap      *source2;
    u8         colour[3];       /* blue, green, red */
    int        light_only;      /* driven by "light": skip the frame if it is 0 */
    int        mode;            /* FADE_xxx */
    float      amount;          /* towards colour */
    float      cross;           /* towards source2 */
    float      light;           /* gain of source added to the window */
    FadeLineFn line;
} CFade;                                    /* 0x7f bytes */

CFade *CFade_Construct(CFade *self, CWindow *win, int start, int end);
void   CFade_Destruct(CEffect *self);
int    CFade_Command(CEffect *self, int cmd, void *p1, void *p2, int p3);
int    CFade_Render(CEffect *self);
void   CFade_BuildTables(CFade *self);
void   CFade_DrawLines(CFade *self);

/* ----------------------------------------------------------------- CNoise */

enum {                          /* CNoise: commands and sequence parameters */
    CMD_NOISE_LEVEL = 6, CMD_NOISE_SOURCE = 7, CMD_NOISE_COLOUR = 8,
    NOISE_SEQ_LEVEL = 0, NOISE_SEQ_SOURCE, NOISE_SEQ_COLOUR
};

typedef struct CNoise {
    CEffect base;
    CError  err;
    float   level;
    CMap   *source;
    u8      colour[3];          /* blue, green, red */
    u8     *own_table;          /* always 0, see CNoise_Destruct */
} CNoise;                                   /* 0x6b bytes */

CNoise *CNoise_Construct(CNoise *self, CWindow *win, int start, int end);
void    CNoise_Destruct(CEffect *self);
int     CNoise_Command(CEffect *self, int cmd, void *p1, void *p2, int p3);
int     CNoise_Render(CEffect *self);
void    CNoise_BuildRamp(CNoise *self);
void    CNoise_Randomize(CNoise *self);

#pragma pack(pop)

/* --------------------------------------------------------------- C3dsrdr */

struct CEngine3D;

typedef struct C3dsrdr {
    CError base;
} C3dsrdr;                                  /* 0x48 bytes */

C3dsrdr *C3dsrdr_Construct(C3dsrdr *self);
int      C3dsrdr_Load(C3dsrdr *self, struct CEngine3D *engine, const char *filename);

/* ----------------------------------------------------------------- system */

extern CVideo    *g_video;
extern CDatabase *g_database;
extern CEngine   *g_engine;
extern CMapList  *g_maplist;
extern C3dsrdr   *g_3ds_reader;

int System_Init(const char *database, int setup_music, int setup_video);
int System_Shutdown(void);
int System_Run(void);

/* keyboard.c */
void Keyboard_Install(void);
void Keyboard_Remove(void);
void Keyboard_Flush(void);
int  Keyboard_GetKey(void);
extern volatile u8 g_key_ready;

/* jpegmem.c */
u8 *Jpeg_Decode(const void *src, int size, int *width, int *height, int *gray);

/* 16.16 helpers, 20d80 and 20d87 */
int Fixed_Mul(int a, int b);
int Fixed_Div(int a, int b);

/* In place strlwr of the original run time library (20aac).  The name
 * comparisons really lower-case both strings, constants included. */
int Name_Equal(const char *a, const char *b);

#define EXO_SIZE_CHECK(type, size) typedef char check_##type[sizeof(type) == (size) ? 1 : -1]
EXO_SIZE_CHECK(CArray, 0x18);
EXO_SIZE_CHECK(CError, 0x48);
EXO_SIZE_CHECK(CMap, 0x78);
EXO_SIZE_CHECK(CMapList, 0x60);
EXO_SIZE_CHECK(VbeInfo, 0x200);
EXO_SIZE_CHECK(VbeModeInfo, 0x100);
EXO_SIZE_CHECK(VideoMode, 0x2a);
EXO_SIZE_CHECK(CVideo, 0x70);
EXO_SIZE_CHECK(DbEntry, 0x12);
EXO_SIZE_CHECK(DbHeader, 0x30);
EXO_SIZE_CHECK(CDatabase, 0x4c);
EXO_SIZE_CHECK(CEffect, 0x14);
EXO_SIZE_CHECK(CWindow, 0xcc);
EXO_SIZE_CHECK(CEngine, 0x104);
EXO_SIZE_CHECK(CBaseSeq, 0x64);
EXO_SIZE_CHECK(CSequencer, 0xd4);
EXO_SIZE_CHECK(CRotozoom, 0x94);
EXO_SIZE_CHECK(CFade, 0x7f);
EXO_SIZE_CHECK(CNoise, 0x6b);

#endif
