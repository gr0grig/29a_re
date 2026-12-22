/*
 * secret_dll.c - 29a-6/secret/secret.c, the DLL with the "secret area", as a part of the program.
 *
 * GetProcAddress() finds these functions.  They have exactly the types that 29a-6/reader.c calls them with; the
 * browser checks that.
 */
#define DllMain secret_dll_main
#include "../29a-6/secret/secret.c"
#include "miniwin.h"

static void area_init(void)                                     { SecretAreaInit(NULL); }
static void area_tick(HWND window)                              { SecretAreaTick(window); }
static void area_key(HWND window, WPARAM key)                   { SecretAreaKey(window, (int)key); }
static void area_draw(HDC dc, int x, int y, int w, int h)       { SecretAreaDraw(dc, x, y, w, h); }
static void area_close(void)                                    { SecretAreaClose(); }

const Export port_secret_dll[] = {
    { "SecretAreaInit",  (FARPROC)area_init },
    { "SecretAreaTick",  (FARPROC)area_tick },
    { "SecretAreaKey",   (FARPROC)area_key },
    { "SecretAreaDraw",  (FARPROC)area_draw },
    { "SecretAreaClose", (FARPROC)area_close },
    { NULL, NULL }
};
