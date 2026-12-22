/*
 * loader.c - 29A#3.EXE, the starter of 29A issue 3.
 *
 *   29A#3 [i]
 *
 * Runs the intro (29ADATA1.DAT) unless "i" is given, then the viewer
 * (29ADATA2.DAT) with the menu script name in front of the user's arguments.
 * Both .DAT files are DOS executables; in this build they are intro.exe and viewer.exe.  Errors of
 * Exec are ignored.
 */
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "../win32/port_files.h"

static int run_intro = 1;               /* typed constant, DS:0002 */

/* 1000:002e */
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    char tail[256], viewer_tail[300];
    int i;

    (void)instance; (void)previous; (void)command_line; (void)show;
    port_enter_issue_folder();
    /* the original copies the raw command tail from PSP:80h */
    tail[0] = 0;
    for (i = 1; i < __argc; i++) {
        if (_stricmp(__argv[i], "i") == 0)
            run_intro = 0;
        if (strlen(tail) + strlen(__argv[i]) + 2 > sizeof tail)
            break;
        strcat(tail, " ");
        strcat(tail, __argv[i]);
    }
    if (run_intro)
        port_run_program("intro.exe", tail);
    strcpy(viewer_tail, "@29ADATA3.DAT ");
    strcat(viewer_tail, tail);
    port_run_program("viewer.exe", viewer_tail);
    return 0;
}
