/*
 * loader.c - 29A#3.EXE, the starter of 29A issue 3.
 *
 *   29A#3 [i]
 *
 * Runs the intro (29ADATA1.DAT) unless "i" is given, then the viewer
 * (29ADATA2.DAT) with the menu script name in front of the user's arguments.
 * Both .DAT files are DOS executables.  Errors of Exec are ignored.
 */
#include <process.h>
#include <string.h>
#include "dos_compat.h"

#ifdef _MSC_VER
#define spawnl _spawnl
#endif

static int run_intro = 1;               /* typed constant, DS:0002 */

/*
 * 1010:0000 - Dos.Exec: INT 21h/4B00h with the command tail passed as is.
 * The original brackets each call with Dos.SwapVectors (1010:0099).
 */
static int exec_program(const char *path, const char *tail)
{
    return (int)spawnl(P_WAIT, path, path, tail, (char *)0);
}

/* 1000:002e */
int main(int argc, char **argv)
{
    char tail[256], viewer_tail[300];
    int i;

    /* the original copies the raw command tail from PSP:80h */
    tail[0] = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "i") == 0 || strcmp(argv[i], "I") == 0)
            run_intro = 0;
        strcat(tail, " ");
        strcat(tail, argv[i]);
    }
    if (run_intro)
        exec_program("29adata1.dat", tail);
    strcpy(viewer_tail, " @29ADATA3.DAT ");
    strcat(viewer_tail, tail);
    exec_program("29ADATA2.DAT", viewer_tail);
    return 0;
}
