/*
 * 29A#2.EXE - loader of the second issue (Turbo Pascal 7, 2832 bytes).
 *
 *   29A#2 [i] [m] [s]      i = do not play the intro
 *                          m = enable the mouse in the browser
 *                          s = disable smooth scrolling
 */
#include <string.h>
#include "dos_compat.h"

/* Turbo Pascal 7 run-time library (System and Dos units), not reconstructed */
extern int  tp_ParamCount(void);                              /* 1025:048d */
extern void tp_ParamStr(int n, char *s);                      /* 1025:043e */
extern void tp_SwapVectors(void);                             /* 1017:0099 */
extern void tp_Exec(const char *path, const char *cmdline);   /* 1017:0000 */
extern void tp_Halt(int code);                                /* 1025:0116 */

/* 'Y' = option at its default, 'N' = switch given.  DS:0051..0053 */
static char mouse_option;
static char intro_option;
static char scroll_option;

/* 1000:0029 */
int main(void)
{
    char param[256];
    char cmdline[4];
    int i;

    mouse_option = 'Y';
    intro_option = 'Y';
    scroll_option = 'Y';
    for (i = 1; i <= tp_ParamCount(); i++) {
        tp_ParamStr(i, param);
        if (strcmp(param, "m") == 0 || strcmp(param, "M") == 0)
            mouse_option = 'N';             /* the browser reads 'N' as "mouse on" */
        if (strcmp(param, "s") == 0 || strcmp(param, "S") == 0)
            scroll_option = 'N';
        if (strcmp(param, "i") == 0 || strcmp(param, "I") == 0)
            intro_option = 'N';
    }

    if (intro_option == 'Y') {
        tp_SwapVectors();
        tp_Exec("29adata1.dat", "");
        tp_SwapVectors();
    }

    cmdline[0] = mouse_option;
    cmdline[1] = ' ';
    cmdline[2] = scroll_option;
    cmdline[3] = '\0';
    tp_SwapVectors();
    tp_Exec("29adata2.dat", cmdline);
    tp_SwapVectors();
    tp_Halt(0);
    return 0;
}
