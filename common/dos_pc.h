/*
 * dos_pc.h - between the emulated PC (dos_pc.c) and the platform that shows it: win32/dos_win32.c or
 * posix/dos_sdl.c.
 */
#ifndef DOS_PC_H
#define DOS_PC_H
#include "dos_compat.h"

/* --- the platform has these --- */
double pc_seconds(void);                /* since the start of the program */
void   pc_sleep(unsigned ms);           /* 0: only let others run */
void   pc_local_time(int t[4]);         /* hour, minute, second, millisecond */
void   pc_key_ready(void);              /* a key was put into the BIOS buffer ... */
void   pc_wait_key(void);               /* ... this waits for it, 20 ms at most */
/* and dos_idle, dos_sleep, dos_speaker, dos_hide_window, disable, enable of win32/dos_win32.h */

/* --- the PC has these --- */
extern int dos_main(int argc, char **argv);     /* main() of the DOS program */
void   pc_start(void);
void   pc_timers(void);                 /* to be called about every millisecond */
double pc_frame(void);                  /* number of the running frame; .0 = start of its retrace */
const u32 *pc_picture(int *width, int *height); /* 0x00RRGGBB, to be shown 4:3 */
void   pc_key(int code, int extended, int pressed, int locks);  /* scan code; 1 Scroll, 2 Num, 4 Caps Lock */
void   pc_release_keys(void);
void   pc_mouse(int x, int y, int events, int button_mask, int pressed);        /* 640 x 400; events: INT 33h/0Ch */
int    pc_own_pointer(void);            /* the program draws its own mouse pointer, or needs none */
int    pc_text_left(void);              /* text was printed in the current mode; empties the key buffer */
void   pc_wait_any_key(void);
#endif
