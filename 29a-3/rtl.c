/*
 * rtl.c - keyboard, BIOS timer and string helpers of the 29A#3 viewer.
 */
#include <ctype.h>
#include <math.h>
#include <string.h>
#include "viewer.h"

u8 timer_flag;

/* 1000:0000 */
u16 read_key(void)
{
    union REGS r;

    r.h.ah = 0x10;
    int86(0x16, &r, &r);
    return r.x.ax;
}

/* 1000:0005 */
int key_pressed(void)
{
    union REGS r;

    r.h.ah = 0x11;
    int86(0x16, &r, &r);
    return !(r.x.flags & 0x40);         /* ZF clear: a key is waiting */
}

/* 1000:0012 - extended shift state; AH bit 0 = left Ctrl, bit 2 = right Ctrl */
u16 shift_state(void)
{
    union REGS r;

    r.h.ah = 0x12;
    int86(0x16, &r, &r);
    return r.x.ax;
}

/* 1000:0017 */
char *fill_str(char *dst, char c, int n)
{
    n &= 0xFF;
    memset(dst, c, n);
    dst[n] = 0;
    return dst;
}

/* 1000:0079 */
char *str_upper(char *dst, const char *src)
{
    char *d = dst;

    while ((*d = *src++) != 0) {
        if (*d >= 'a' && *d <= 'z')
            *d -= 0x20;
        d++;
    }
    return dst;
}

/* 1000:013a - drops the first '~' (the hot-key mark) */
char *strip_tilde(char *dst, const char *src)
{
    char *p;

    strcpy(dst, src);
    p = strchr(dst, '~');
    if (p)
        memmove(p, p + 1, strlen(p));
    return dst;
}

/* 1000:019e */
int visible_len(const char *s)
{
    char tmp[STR_SIZE];

    return (int)strlen(strip_tilde(tmp, s));
}

/* Pos('~', s): 1-based position of the hot-key mark, 0 if there is none
 * (an inline Pos() call everywhere in the original) */
int hotkey_pos(const char *s)
{
    const char *p = strchr(s, '~');

    return p ? (int)(p - s) + 1 : 0;
}

/* 1000:0233 - INT 15h/83h event wait: bit 7 of timer_flag is set after ms */
void timer_start(unsigned ms)
{
    union REGS r;
    struct SREGS s;
    u32 us = (u32)ms * 1000;

    r.x.ax = 0x8301;                    /* cancel a pending wait */
    int86(0x15, &r, &r);
    r.x.ax = 0x8300;
    r.x.cx = (u16)(us >> 16);
    r.x.dx = (u16)us;
    r.x.bx = (u16)FP_OFF(&timer_flag);
    s.es = (u16)FP_SEG(&timer_flag);
    timer_flag = 0;
    int86x(0x15, &r, &r, &s);
}

/* 1000:025a */
void timer_wait(void)
{
    union REGS r;

    while (!(*(volatile u8 *)&timer_flag & 0x80))
        dos_idle();
    r.x.ax = 0x8301;
    int86(0x15, &r, &r);
    timer_flag = 0;
}

/* inline in the original */
void set_video_mode(u8 mode)
{
    union REGS r;

    r.x.ax = mode;
    int86(0x10, &r, &r);
}

u32 bios_ticks(void)
{
    return *(volatile u32 far *)MK_FP(0x40, 0x6C);
}

/* 13a4:0d89, System.Round: FISTP in the default round-to-even mode */
s32 round_real(double v)
{
    double f = floor(v), d = v - f;

    if (d > 0.5 || (d == 0.5 && fmod(f, 2.0) != 0.0))
        f += 1.0;
    return (s32)f;
}

/*
 * Replacements for three Turbo Pascal library routines (not disassembled from
 * the program, written after their documented behaviour).
 */
#if defined(__TURBOC__)
#include <alloc.h>
u32 mem_avail(void) { return farcoreleft(); }
u32 max_avail(void) { return farcoreleft(); }
#elif defined(__WATCOMC__)
#include <malloc.h>
u32 mem_avail(void) { return (u32)_memavl(); }
u32 max_avail(void) { return (u32)_memmax(); }
#else                                           /* Win32: the size of a DOS PC is reported */
u32 mem_avail(void) { return 0x80000UL; }
u32 max_avail(void) { return 0x80000UL; }
#endif

/* Dos.FSplit: "C:\DIR\NAME.EXT" -> "C:\DIR\", "NAME", ".EXT" */
void file_split(const char *path, char *dir, char *name, char *ext)
{
    const char *p, *base = path, *dot;

    for (p = path; *p; p++)
        if (*p == '\\' || *p == ':')
            base = p + 1;
    dot = strchr(base, '.');
    if (dot == NULL)
        dot = p;
    memcpy(dir, path, base - path);
    dir[base - path] = 0;
    memcpy(name, base, dot - base);
    name[dot - base] = 0;
    strcpy(ext, dot);
}
