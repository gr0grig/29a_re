/*
 * 29A#1.EXE - loader of the first issue (Turbo Pascal 7, 3488 bytes).
 *
 * Plays the intro (29ADATA1.DAT), waits for a key and starts the file browser
 * (29ADATA2.DAT).  Any command line argument skips the intro.
 */
#include <windows.h>
#include <stdlib.h>
#include "../win32/port_files.h"

/*
 * 1000:001b  The original executes 29ADATA1.DAT and 29ADATA2.DAT, two DOS programs; the ones of
 * this build are called intro.exe and viewer.exe.  After the intro it takes the key that ended it
 * out of the keyboard buffer, which has no counterpart here.
 */
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    (void)instance; (void)previous; (void)command_line; (void)show;
    port_enter_issue_folder();
    if (__argc < 2)
        port_run_program("intro.exe", "");
    port_run_program("viewer.exe", "");
    return 0;
}
