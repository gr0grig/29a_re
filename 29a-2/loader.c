/*
 * 29A#2.EXE - loader of the second issue (Turbo Pascal 7, 2832 bytes).
 *
 *   29A#2 [i] [m] [s]      i = do not play the intro
 *                          m = enable the mouse in the browser
 *                          s = disable smooth scrolling
 */
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "../win32/port_files.h"

/* 'Y' = option at its default, 'N' = switch given.  DS:0051..0053 */
static char mouse_option;
static char intro_option;
static char scroll_option;

/* 1000:0029  29ADATA1.DAT and 29ADATA2.DAT are intro.exe and viewer.exe in this build. */
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    char cmdline[4];
    int i;

    (void)instance; (void)previous; (void)command_line; (void)show;
    port_enter_issue_folder();
    mouse_option = 'Y';
    intro_option = 'Y';
    scroll_option = 'Y';
    for (i = 1; i < __argc; i++) {
        if (_stricmp(__argv[i], "m") == 0)
            mouse_option = 'N';             /* the browser reads 'N' as "mouse on" */
        if (_stricmp(__argv[i], "s") == 0)
            scroll_option = 'N';
        if (_stricmp(__argv[i], "i") == 0)
            intro_option = 'N';
    }

    if (intro_option == 'Y')
        port_run_program("intro.exe", "");

    cmdline[0] = mouse_option;
    cmdline[1] = ' ';
    cmdline[2] = scroll_option;
    cmdline[3] = '\0';
    port_run_program("viewer.exe", cmdline);
    return 0;
}
