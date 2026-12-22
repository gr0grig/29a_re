/*
 * dos_compat.h - the few DOS primitives the 16-bit sources use.  Borland C++ and Open Watcom have
 * them in <dos.h>/<conio.h>; everywhere else they come from win32/dos_win32.c, which emulates the
 * hardware in a window.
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
#include "../win32/dos_win32.h"
#endif
#endif
