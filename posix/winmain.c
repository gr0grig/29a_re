/* winmain.c - start of the programs that have a WinMain() */
#include <windows.h>
#include "plat.h"

int main(int argc, char **argv)
{
    static char line[2048];
    int i;

    port_argc = argc;
    port_argv = argv;
    for (i = 1; i < argc; i++) {
        if (strlen(line) + strlen(argv[i]) + 2 > sizeof line)
            break;
        if (i > 1)
            strcat(line, " ");
        strcat(line, argv[i]);
    }
    return WinMain((HINSTANCE)1, NULL, line, SW_SHOWNORMAL);
}
