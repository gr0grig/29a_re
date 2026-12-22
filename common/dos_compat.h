/*
 * dos_compat.h - lets the reconstructed 16-bit DOS sources be read and
 * syntax-checked by a modern compiler.  With Borland C++ / Open Watcom the
 * real <dos.h>/<conio.h> are used; with anything else the few DOS primitives
 * needed are only declared (such a build can be compiled, not linked/run).
 */
#ifndef DOS_COMPAT_H
#define DOS_COMPAT_H

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned long  u32;
typedef signed char    s8;
typedef signed short   s16;
typedef signed long    s32;

#if defined(__TURBOC__) || defined(__WATCOMC__)
#include <dos.h>
#include <conio.h>
#else
#define far
#define near
#define huge
#define interrupt
union REGS {
    struct { u16 ax, bx, cx, dx, si, di, cflag, flags; } x;
    struct { u8 al, ah, bl, bh, cl, ch, dl, dh; } h;
};
struct SREGS { u16 es, cs, ss, ds; };
int   int86(int n, union REGS *in, union REGS *out);
int   int86x(int n, union REGS *in, union REGS *out, struct SREGS *s);
void *MK_FP(unsigned seg, unsigned off);
unsigned FP_SEG(const void *p);
unsigned FP_OFF(const void *p);
u8    inportb(unsigned port);
void  outportb(unsigned port, unsigned v);
u16   inport(unsigned port);
void  outport(unsigned port, unsigned v);
void  disable(void);
void  enable(void);
void  (*getvect(int n))(void);
void  setvect(int n, void (*isr)(void));
#endif
#endif
