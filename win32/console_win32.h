/*
 * console_win32.h - a window with an 80x50 text screen
 *
 * Stands in for the full screen console of the issue 4 reader: neither the size nor the mouse can be relied
 * on in today's consoles.  Uses the console structures, so that the reader stays as it is.
 */
#ifndef CONSOLE_WIN32_H
#define CONSOLE_WIN32_H
#include <windows.h>

#define CONSOLE_W 80
#define CONSOLE_H 50

BOOL console_open(const char *title, BOOL mouse);
void console_close(void);
void console_show(const CHAR_INFO *cells);              /* CONSOLE_W * CONSOLE_H */
BOOL console_read(INPUT_RECORD *input, DWORD timeout);  /* FALSE: nothing within the time */
#endif
