/*
 * thirdpty.h - the parts of the statically linked third-party libraries that
 * the authors' code calls.  None of this code is reconstructed; the address
 * ranges are in README.md.  In this version win32/midas_win32.c stands in for MIDAS; libjpeg
 * and the DPMI helpers are not needed (see jpegmem.c and video.c).
 */
#ifndef THIRDPTY_H
#define THIRDPTY_H

/* --- MIDAS Digital Audio System (Housemarque), cdecl ---------------------- */
typedef void *MIDASmodule;
typedef unsigned MIDASmodulePlayHandle;
typedef void (*MIDAStimerCallback)(void);

int         MIDASgetLastError(void);                            /* 1d9e0 */
const char *MIDASgetErrorMessage(int error);                    /* 1d9e8 */
int         MIDASstartup(void);                                 /* 1da1c */
int         MIDASdetectSoundCard(void);                         /* 1dafc */
int         MIDASinit(void);                                    /* 1db18 */
int         MIDASclose(void);                                   /* 1dcf8 */
int         MIDASsetTimerCallbacks(unsigned rate_mhz, int display_sync,
                MIDAStimerCallback pre_vr, MIDAStimerCallback imm_vr,
                MIDAStimerCallback in_vr);                      /* 1dea0 */
MIDASmodule MIDASloadModule(char *filename);                    /* 1e1b0 */
MIDASmodulePlayHandle MIDASplayModule(MIDASmodule m, int loop); /* 1e4bc */
int         MIDASstopModule(MIDASmodulePlayHandle h);           /* 1e4dc */
int         MIDASfreeModule(MIDASmodule m);                     /* 1e62c */
int         MIDASconfig(void);                                  /* 1fd8c */

#endif
