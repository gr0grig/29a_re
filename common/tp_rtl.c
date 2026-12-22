/*
 * tp_rtl.c - the part of the Turbo Pascal 7 run-time library (System, Crt, Dos) that the viewers of
 * the issues 1 and 2 call.  Text goes straight to the emulated video memory, as with DirectVideo.
 */
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define plat_beep() MessageBeep(MB_OK)
#else
#include "../posix/plat.h"
#endif
#include <stdlib.h>
#include <string.h>
#include "dos_compat.h"
#include "dos_pc.h"

typedef struct { u16 ax, bx, cx, dx, bp, si, di, ds, es, flags; } Registers;

u8 tp_TextAttr = 7;
u8 tp_CheckBreak = 1;

#define COLS 80
#define ROWS 25
#define CELL(x, y)  ((u8 *)MK_FP(0xB800, (((y) - 1) * COLS + (x) - 1) * 2))
#define CURSOR_X    (*(u8 *)MK_FP(0x40, 0x50))      /* 0-based, as the BIOS keeps it */
#define CURSOR_Y    (*(u8 *)MK_FP(0x40, 0x51))

static void blank(int x, int y)
{
    u8 *cell = CELL(x, y);

    cell[0] = ' ';
    cell[1] = tp_TextAttr;
}

void tp_GotoXY(u8 x, u8 y)
{
    if (x >= 1 && x <= COLS && y >= 1 && y <= ROWS) {
        CURSOR_X = (u8)(x - 1);
        CURSOR_Y = (u8)(y - 1);
    }
}

u8 tp_WhereX(void) { return (u8)(CURSOR_X + 1); }
u8 tp_WhereY(void) { return (u8)(CURSOR_Y + 1); }

void tp_ClrScr(void)
{
    int x, y;

    for (y = 1; y <= ROWS; y++)
        for (x = 1; x <= COLS; x++)
            blank(x, y);
    tp_GotoXY(1, 1);
}

void tp_ClrEol(void)
{
    int x;

    for (x = tp_WhereX(); x <= COLS; x++)
        blank(x, tp_WhereY());
}

void tp_TextColor(u8 c)
{
    if (c & 0xF0)
        c = (u8)((c & 15) | 0x80);
    tp_TextAttr = (u8)((tp_TextAttr & 0x70) | c);
}

void tp_TextBackground(u8 c) { tp_TextAttr = (u8)((tp_TextAttr & 0x8F) | (c & 7) << 4); }
void tp_LowVideo(void)       { tp_TextAttr &= 0xF7; }
void tp_HighVideo(void)      { tp_TextAttr |= 8; }
void tp_NormVideo(void)      { tp_TextAttr = 7; }

static void line_feed(void)
{
    int x;

    if (tp_WhereY() < ROWS) {
        CURSOR_Y++;
        return;
    }
    memmove(CELL(1, 1), CELL(1, 2), COLS * 2 * (ROWS - 1));
    for (x = 1; x <= COLS; x++)
        blank(x, ROWS);
}

void tp_WriteChar(u8 c)
{
    u8 *cell;

    switch (c) {
    case 7:
        plat_beep();
        return;
    case 8:
        if (CURSOR_X > 0)
            CURSOR_X--;
        return;
    case 10:
        line_feed();
        return;
    case 13:
        CURSOR_X = 0;
        return;
    }
    cell = CELL(tp_WhereX(), tp_WhereY());
    cell[0] = c;
    cell[1] = tp_TextAttr;
    if (++CURSOR_X >= COLS) {
        CURSOR_X = 0;
        line_feed();
    }
}

void tp_WriteStr(const char *s) { while (*s) tp_WriteChar((u8)*s++); }
void tp_WriteLn(void)           { tp_WriteChar(13); tp_WriteChar(10); }

void tp_WriteInt(long v, int width)
{
    char s[40];

    _snprintf(s, sizeof s, "%*ld", width, v);
    tp_WriteStr(s);
}

/* The PC speaker: a tone is played by the Delay() that follows Sound(). */
static u16 tone;

void tp_Sound(u16 hz)  { tone = hz; }
void tp_NoSound(void)  { tone = 0; }

void tp_Delay(u16 ms)
{
    if (tone >= 19)
        dos_speaker((unsigned)(1193181L / tone), ms);
    else
        dos_sleep(ms);
}

static int extended_key = -1;

u8 tp_KeyPressed(void)
{
    union REGS r;

    if (extended_key >= 0)
        return 1;
    r.h.ah = 0x01;
    int86(0x16, &r, &r);
    return !(r.x.flags & 0x40);
}

u8 tp_ReadKey(void)
{
    union REGS r;
    int c;

    if (extended_key >= 0) {
        c = extended_key;
        extended_key = -1;
        return (u8)c;
    }
    r.h.ah = 0;
    int86(0x16, &r, &r);
    if (r.h.al == 0)
        extended_key = r.h.ah;
    return r.h.al;
}

void tp_Intr(u8 num, Registers *t)
{
    union REGS r;
    struct SREGS s = { 0, 0, 0, 0 };

    r.x.ax = t->ax; r.x.bx = t->bx; r.x.cx = t->cx; r.x.dx = t->dx;
    r.x.si = t->si; r.x.di = t->di; r.x.flags = t->flags; r.x.cflag = 0;
    s.es = t->es;
    s.ds = t->ds;
    int86x(num, &r, &r, &s);
    t->ax = r.x.ax; t->bx = r.x.bx; t->cx = r.x.cx; t->dx = r.x.dx;
    t->si = r.x.si; t->di = r.x.di; t->flags = r.x.flags;
    t->es = s.es;
}

void tp_GetTime(u16 *h, u16 *m, u16 *s, u16 *s100)
{
    int t[4];

    pc_local_time(t);
    *h = (u16)t[0];
    *m = (u16)t[1];
    *s = (u16)t[2];
    *s100 = (u16)(t[3] / 10);
}

int  tp_FileExists(const char *path) { return _access(path, 0) == 0; }
void tp_SwapVectors(void)            { }
void *tp_GetMem(u16 size)            { return calloc(1, size + 16); }
void tp_FreeMem(void *p, u16 size)   { (void)size; free(p); }
long tp_MaxAvail(void)               { return 0x7FFFFFFFL; }
void tp_Halt(int code)               { exit(code); }

void tp_ParamStr(int n, char *s)
{
    s[0] = '\0';
    if (n < __argc)
        strncat(s, __argv[n], 255);
}

char *tp_StrNew(const char *s)       { return *s ? _strdup(s) : NULL; }
void tp_StrDispose(char *s)          { free(s); }
