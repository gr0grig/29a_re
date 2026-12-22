/*
 * plat.h - window, input, sound and time for Linux and the browser, on top of SDL2.
 *
 * Everything runs in one thread.  Whoever waits calls plat_yield(); that is when events are fetched and, in the
 * browser, when the page gets its turn (Asyncify).  Only the sound callbacks run elsewhere on Linux.
 */
#ifndef PLAT_H
#define PLAT_H
#include <stdint.h>

enum { PE_NONE, PE_KEY, PE_CHAR, PE_MOUSE, PE_WHEEL, PE_SIZE, PE_BLUR, PE_CLOSE, PE_PASTE };
enum { PB_LEFT = 1, PB_RIGHT = 2 };             /* mouse buttons */
enum { PM_SHIFT = 1, PM_CTRL = 2, PM_ALT = 4 }; /* modifiers */

typedef struct PlatEvent {
    int type;
    int vk, scan, extended, down, repeat;       /* PE_KEY: Windows key code, PC scan code */
    int mods, locks;                            /* PM_xxx; 1 Scroll, 2 Num, 4 Caps Lock */
    int ch;                                     /* PE_CHAR; PE_PASTE: a character of a pasted text; Unicode */
    int x, y, button, buttons;                  /* PE_MOUSE: button = changed one (0: moved), buttons = held */
    int wheel;                                  /* PE_WHEEL: lines, up = positive */
} PlatEvent;

void   plat_init(void);
int    plat_open(const char *title, int width, int height);     /* one window; 0 = failed */
void   plat_title(const char *title);
void   plat_show(int visible);
void   plat_size(int *width, int *height);
void   plat_full_screen(void);                  /* toggles */
void   plat_cursor(int visible);
/* Shows a picture of 0x00RRGGBB pixels: 4:3 as large as possible, or 1:1 from the top left corner. */
void   plat_present(const uint32_t *pixels, int width, int height, int monitor);

double plat_now(void);                          /* seconds */
void   plat_yield(int ms);                      /* waits that long */
void   plat_yield_until(double seconds);        /* precisely; at least one turn for the others */
int    plat_event(PlatEvent *e);                /* 0: none left */
int    plat_mods(void);

/* Sound: 44100 Hz stereo.  A source adds its samples to `mix`. */
#define PLAT_RATE 44100
enum { PLAT_MUSIC, PLAT_SPEAKER, PLAT_SOURCES };
typedef void (*PlatSource)(void *user, int *mix, int frames);
int    plat_sound(int slot, PlatSource source, void *user);     /* NULL removes it; 0 = no sound card */
void   plat_beep(void);

void   plat_open_url(const char *url);
void   plat_copy(const char *text);             /* to the clipboard, UTF-8 */
int    plat_run(const char *program, const char *arguments);    /* other program of the build; exit code or -1 */
const char *plat_program_folder(void);          /* with a slash at the end */
#endif
