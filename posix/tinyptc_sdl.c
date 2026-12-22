/* tinyptc_sdl.c - TinyPTC (the pixel buffer library of the issue 5 intro) on SDL, see win32/tinyptc_win32.c */
#include "../29a-5/intro/tinyptc.h"
#include "plat.h"

#define FRAME_RATE 60

static int picture_w, picture_h;
static double next_frame;

int ptc_open(char *title, int width, int height)
{
    picture_w = width;
    picture_h = height;
    next_frame = plat_now();
    return plat_open(title, 800, 600);
}

int ptc_update(void *buffer)
{
    PlatEvent e;
    double left;

    while (plat_event(&e))
        if (e.type == PE_CLOSE || (e.type == PE_KEY && e.down && e.vk == 0x1B))
            exit(0);                            /* as in the original: the caller is never told */
    plat_present(buffer, picture_w, picture_h, 1);
    next_frame += 1.0 / FRAME_RATE;
    left = next_frame - plat_now();
    if (left < -0.1)
        next_frame = plat_now();
    plat_yield_until(next_frame);
    return 1;
}

void ptc_close(void) { }
