/* miniwin.h - between the files of the small Win32: kernel.c, user.c, gdi.c, fonts.c, controls.c */
#ifndef MINIWIN_H
#define MINIWIN_H
#include <windows.h>
#include "plat.h"

/* resources, made by rc2c.py; a program without any has the empty table of kernel.c */
typedef struct Resource { int type, id; const char *name; const void *data; unsigned size; } Resource;
typedef struct DialogItem { const char *cls, *text; int id, x, y, w, h; DWORD style; } DialogItem;
typedef struct DialogTemplate { const char *title; int w, h, count; const DialogItem *item; } DialogTemplate;
typedef struct MenuTemplate { const char *text; int id, popup, end; } MenuTemplate;  /* popup: items up to `end` */
extern const Resource port_resources[];

/* functions of a statically linked "DLL" (posix/secret_dll.c) */
typedef struct Export { const char *name; FARPROC proc; } Export;
extern const Export port_secret_dll[];

/* ---- gdi.c ---- */
typedef struct Surface { int w, h; uint32_t *pixels; } Surface;         /* 0x00RRGGBB */
enum { OBJ_BITMAP = 1, OBJ_BRUSH, OBJ_PEN, OBJ_FONT, OBJ_PALETTE };
typedef struct Object { int type; } Object;
typedef struct Bitmap { Object o; Surface s; int bits, colors; RGBQUAD palette[256]; } Bitmap;
typedef struct Brush  { Object o; COLORREF color; } Brush;              /* also a pen */
struct Dc {
    Surface *s;
    int ox, oy;                                 /* of the window in the surface */
    RECT clip;                                  /* in the surface */
    Bitmap *bitmap;
    Brush *brush, *pen;
    struct FontObject *font;
    COLORREF text, back;
    int opaque, x, y;
};
Bitmap *bitmap_new(int w, int h);
Bitmap *bitmap_load(const void *dib, unsigned size, const unsigned char *bits);
HDC     dc_new(Surface *s, int ox, int oy, const RECT *clip);
void    dc_fill(HDC dc, int l, int t, int r, int b, COLORREF color);
void    dc_dots(HDC dc, int x0, int y0, int x1, int y1, COLORREF color);        /* dotted line */
void    dc_frame(HDC dc, int l, int t, int r, int b, COLORREF top_left, COLORREF bottom_right);
void    dc_icon(HDC dc, int x, int y, int size, HICON icon);
void    dirty(void);                            /* something visible has changed */

#define COLOR_FACE      RGB(212, 208, 200)      /* the colours of Windows 2000 */
#define COLOR_LIGHT     RGB(255, 255, 255)
#define COLOR_SHADOW    RGB(128, 128, 128)
#define COLOR_DARK      RGB(64, 64, 64)
#define COLOR_SELECTION RGB(10, 36, 106)

/* ---- fonts.c ---- */
typedef struct Glyph { int left, top, w, h, advance; unsigned char *gray; } Glyph;     /* top: from the cell's top */
typedef struct FontObject {
    Object o;
    int height, ascent, average, underline;     /* underline: row below the top */
    Glyph glyph[256];                           /* code page 1252 */
} FontObject;
FontObject *font_open(const char *face, int height, int weight);        /* height as in LOGFONT */
void        font_close(FontObject *f);
FontObject *font_system(void);                  /* "System": the default of a DC */
FontObject *font_ui(int bold);                  /* Tahoma 8 */
FontObject *font_dialog(void);                  /* MS Sans Serif 8 */
int         font_width(const FontObject *f, const char *text, int length);

/* ---- user.c ---- */
typedef struct ScrollBar { int shown, pos, page, max, drag, grip; } ScrollBar;  /* max: number of lines */
typedef struct Class { char name[64]; WNDPROC proc; COLORREF back; int has_back, own; UINT style; } Class;
struct Wnd {
    Class *cls;
    HWND parent, child, next;                   /* child: the first; next: brother */
    char *text;
    DWORD style, ex;
    int x, y, w, h;                             /* in the parent's client area; w and h with the scroll bar */
    int id, enabled_loop;
    WNDPROC proc;
    LONG_PTR user;
    void *data;                                 /* of the controls */
    HFONT font;
    RECT update;
    int invalid, erase;
    Surface surface;                            /* top level windows */
    int iconic, sized, alpha, caption, no_layer;
    ScrollBar bar;
    DLGPROC dialog_proc;
    INT_PTR result;
    int ended;
};
#define SCROLL_W 16
HWND focus_window(void);
void capture(HWND w);
HWND captured(void);
int  key_mods(void);                            /* PM_xxx */
void scroll_set(HWND w, int shown, int pos, int page, int max);
void register_control(const char *name, WNDPROC proc, COLORREF back, int has_back);
void register_controls(void);                   /* controls.c */
LRESULT notify(HWND w, UINT code, NMHDR *header);       /* sends WM_NOTIFY to the parent */
HWND focus_next(HWND dialog, HWND from, int back);
void pump_wait(int ms);                         /* shows the picture and waits */
void port_direct_output(void);                  /* the program shows its pictures itself (d3d9_soft.c) */
#endif
