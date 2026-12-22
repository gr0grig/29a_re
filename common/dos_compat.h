/*
 * dos_compat.h - the few DOS primitives the 16-bit sources use.  Borland C++ and Open Watcom have
 * them in <dos.h>/<conio.h>; everywhere else they come from dos_pc.c, which emulates the
 * hardware in a window.
 */
#ifndef DOS_COMPAT_H
#define DOS_COMPAT_H

typedef unsigned char  u8;
typedef unsigned short u16;
#if defined(__LP64__)           /* 64-bit Linux */
typedef unsigned int   u32;
typedef signed int     s32;
#else
typedef unsigned long  u32;
typedef signed long    s32;
#endif
typedef signed char    s8;
typedef signed short   s16;

#if defined(__TURBOC__) || defined(__WATCOMC__)
#include <dos.h>
#include <conio.h>
#else
#include "../win32/dos_win32.h"
#endif
#endif
