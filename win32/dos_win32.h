/*
 * dos_win32.h - the DOS and PC hardware services used by the issues 1-4, on top of Win32.
 *
 * The DOS program runs in its own thread with its original main() (renamed dos_main by the build).
 * The window belongs to the start-up thread, which turns the emulated VGA state into a picture and
 * keyboard and mouse messages into interrupts.  See win32/README.md.
 */
#ifndef DOS_WIN32_H
#define DOS_WIN32_H
#include <stdio.h>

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

/* Segment:offset addresses.  Real segments lead to 1 MB of emulated memory; pointers of the C
 * program are given a segment of their own (0xF000 and up) with offset 0. */
void *MK_FP(unsigned seg, unsigned off);
unsigned FP_SEG(const void *p);
unsigned FP_OFF(const void *p);

u8    inportb(unsigned port);
void  outportb(unsigned port, unsigned v);
u16   inport(unsigned port);
void  outport(unsigned port, unsigned v);
void  disable(void);                    /* interrupt lock: handlers run in other threads */
void  enable(void);
void  (*getvect(int n))(void);
void  setvect(int n, void (*isr)(void));

/* --- not in DOS: additions for the port --- */
void  dos_idle(void);                   /* to be called in loops that wait for an interrupt */
void  dos_wait_retrace(int frames);     /* 70 Hz frame limiter */
void  dos_sleep(unsigned ms);
void  dos_speaker(unsigned divisor, unsigned ms);   /* timer channel 2 on the PC speaker; waits */
void  dos_teletype(u8 c);               /* INT 10h/0Eh */
u8   *dos_vga_plane(int plane);         /* 64 KB of one plane of the unchained modes */
void  dos_mouse_pixel(int *x, int *y, int *buttons);    /* in 640x400 coordinates */
void  dos_show_frame565(const u16 *pixels, int width, int height);  /* high colour picture */

void  dos_hide_window(int hide);

/* Console output of the programs goes to the emulated text screen. */
int   dos_printf(const char *format, ...);
int   dos_putchar(int c);
#ifndef DOS_WIN32_IMPLEMENTATION
#define printf  dos_printf
#undef  putchar
#define putchar dos_putchar
#endif
#endif
