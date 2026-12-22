/*
 * 29A#1.EXE - loader of the first issue (Turbo Pascal 7, 3488 bytes).
 *
 * Plays the intro (29ADATA1.DAT), waits for a key and starts the file browser
 * (29ADATA2.DAT).  Any command line argument skips the intro.
 */
#include "dos_compat.h"

/* Turbo Pascal 7 run-time library (System, Dos and Crt units), not reconstructed */
extern int  tp_ParamCount(void);                              /* 1072:048d */
extern void tp_Exec(const char *path, const char *cmdline);   /* 1068:0000 */
extern char tp_ReadKey(void);                                 /* 1006:031a */
extern void tp_Halt(int code);                                /* 1072:0116 */

/* 1000:001b */
int main(void)
{
    /* the Pascal source has no SwapVectors() around these two calls */
    if (tp_ParamCount() == 0) {
        tp_Exec("29Adata1.dat", "");
        tp_ReadKey();
    }
    tp_Exec("29Adata2.dat", "");
    tp_Halt(0);
    return 0;
}
