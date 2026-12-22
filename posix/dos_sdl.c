/*
 * dos_sdl.c - shows the PC of common/dos_pc.c in an SDL window, the counterpart of win32/dos_win32.c.
 *
 * There are no threads.  Interrupt handlers of the program run inside the calls that wait: dos_idle(),
 * dos_sleep(), the retrace, the keyboard.  Every loop of the programs that waits for something has such a call.
 */
#define DOS_WIN32_IMPLEMENTATION
#undef main
#undef exit
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "../common/dos_pc.h"
#include "../win32/port_files.h"
#include "plat.h"
#include "posix_main.h"

extern int dos_main(int argc, char **argv) __attribute__((weak));  /* one of them: main() of the DOS program */
extern int dos_main_void(void) __attribute__((weak));

static int locked, inside;
static double next_picture;                     /* frame number */

double pc_seconds(void)         { return plat_now(); }
void   disable(void)            { locked++; }
void   enable(void)             { locked--; }

void pc_local_time(int t[4])
{
    struct timeval now;
    struct tm *l;
    time_t seconds;

    gettimeofday(&now, NULL);
    seconds = now.tv_sec;
    l = localtime(&seconds);
    t[0] = l->tm_hour;
    t[1] = l->tm_min;
    t[2] = l->tm_sec;
    t[3] = (int)(now.tv_usec / 1000);
}

static void show(void)
{
    int w, h;
    const u32 *picture = pc_picture(&w, &h);

    plat_present((const uint32_t *)picture, w, h, 1);
}

/* Pasted text becomes key presses of an American keyboard, slow enough for programs that watch the keys themselves. */
static char pasted[128];
static int  paste_length, paste_at, paste_down; /* paste_down: key that is pressed now */
static double paste_next;

static void paste_key(void)
{
    static const char *const rows[2][4] = {
        { "1234567890-=", "qwertyuiop[]", "asdfghjkl;'`", "\\zxcvbnm,./" },
        { "!@#$%^&*()_+", "QWERTYUIOP{}", "ASDFGHJKL:\"~", "|ZXCVBNM<>?" }
    };
    static const int first[4] = { 0x02, 0x10, 0x1E, 0x2B };
    static int shift;
    const char *p;
    int s, r;

    if (plat_now() < paste_next)
        return;
    paste_next = plat_now() + 0.02;
    if (paste_at == 0 && !paste_down) {         /* the keys of Ctrl+V or Shift+Insert may still be held */
        pc_key(0x1D, 0, 0, 0);
        pc_key(0x1D, 1, 0, 0);
        pc_key(0x2A, 0, 0, 0);
        pc_key(0x36, 0, 0, 0);
    }
    if (paste_down) {
        pc_key(paste_down, 0, 0, 0);
        if (shift)
            pc_key(0x2A, 0, 0, 0);
        paste_down = shift = 0;
        return;
    }
    if (paste_at == paste_length) {
        paste_at = paste_length = 0;
        return;
    }
    if (pasted[paste_at] == ' ')
        paste_down = 0x39;
    for (s = 0; s < 2; s++)
        for (r = 0; r < 4; r++)
            if (!paste_down && (p = strchr(rows[s][r], pasted[paste_at])) != NULL) {
                paste_down = first[r] + (int)(p - rows[s][r]);
                shift = s;
            }
    paste_at++;
    if (shift)
        pc_key(0x2A, 0, 1, 0);
    if (paste_down)
        pc_key(paste_down, 0, 1, 0);
}

static void handle(const PlatEvent *e)
{
    int w, h, pw, ph;

    switch (e->type) {
    case PE_KEY:
        if (e->vk == 0x0D && (e->mods & PM_ALT)) {
            if (e->down && !e->repeat)
                plat_full_screen();
            break;
        }
        pc_key(e->scan, e->extended, e->down, e->locks);
        break;
    case PE_PASTE:
        if (paste_length < (int)sizeof pasted && e->ch > 0 && e->ch < 128)
            pasted[paste_length++] = (char)e->ch;
        break;
    case PE_BLUR:
        pc_release_keys();
        break;
    case PE_MOUSE:
        plat_size(&w, &h);
        pw = w * 3 > h * 4 ? h * 4 / 3 : w;
        ph = pw * 3 / 4;
        if (pw < 1 || ph < 1)
            break;
        pc_mouse((e->x - (w - pw) / 2) * 640 / pw, (e->y - (h - ph) / 2) * 400 / ph,
                 e->button == 0 ? 0x01 : (e->button == PB_LEFT ? 0x02 : 0x08) << !(e->buttons & e->button),
                 e->button, (e->buttons & e->button) != 0);
        break;
    case PE_CLOSE:
        _exit(0);
    }
}

void midas_timers(void) __attribute__((weak));  /* posix/midas_sdl.c: the timer callback of the issue 2 intro */

static void service(void)
{
    PlatEvent e;
    double frame;

    if (inside || locked > 0)                   /* an interrupt handler waits */
        return;
    inside = 1;
    while (plat_event(&e))
        handle(&e);
    if (paste_length > 0)
        paste_key();
    pc_timers();
    if (midas_timers)
        midas_timers();
    frame = pc_frame();
    if (frame >= next_picture) {                /* a while after the retrace, when all registers are set */
        plat_cursor(!pc_own_pointer());
        show();
        next_picture = (double)(long)(frame - 0.25) + 1.25;
    }
    inside = 0;
}

void pc_sleep(unsigned ms)
{
    double end = plat_now() + ms / 1000.0;
    int left;

    do {                                        /* in short pieces: the timer runs at 1024 Hz */
        left = (int)((end - plat_now()) * 1000);
        plat_yield(left > 4 ? 4 : left > 0 ? left : 0);
        service();
    } while (plat_now() + 0.0005 < end);
}

void dos_idle(void)             { pc_sleep(1); }
void dos_sleep(unsigned ms)     { pc_sleep(ms); }
void pc_key_ready(void)         { }
void pc_wait_key(void)          { pc_sleep(4); }

void dos_hide_window(int hide)  { plat_show(!hide); }

/* ------------------------------------------------------------------------ */
/* speaker                                                                   */
/* ------------------------------------------------------------------------ */

static volatile int tone_left;                  /* sound frames */
static double tone_step, tone_phase;

static void speaker(void *user, int *mix, int frames)
{
    int i, v;

    (void)user;
    for (i = 0; i < frames && tone_left > 0; i++, tone_left--) {
        v = tone_phase < 0.5 ? 3000 : -3000;
        mix[i * 2] += v;
        mix[i * 2 + 1] += v;
        tone_phase += tone_step;
        tone_phase -= (int)tone_phase;
    }
}

void dos_speaker(unsigned divisor, unsigned ms)
{
    if (divisor != 0) {
        plat_sound(PLAT_SPEAKER, NULL, NULL);
        tone_step = 1193182.0 / divisor / PLAT_RATE;
        tone_left = (int)(ms * (PLAT_RATE / 1000.0));
        plat_sound(PLAT_SPEAKER, speaker, NULL);
    }
    pc_sleep(ms);
}

/* ------------------------------------------------------------------------ */
/* start                                                                     */
/* ------------------------------------------------------------------------ */

/* The last picture stays until a key is pressed if the program ended with a text. */
static void leave(int code) __attribute__((noreturn));
static void leave(int code)
{
    if (pc_text_left()) {
        plat_title("Press any key");
        pc_wait_any_key();
    }
    fflush(NULL);
    exit(code);
}

/* exit() of the DOS programs, see posix_prefix.h: waiting is not possible any more in an atexit() function */
void dos_exit(int code)         { leave(code); }

int main(int argc, char **argv)
{
    static char program[2048];
    const char *folder = plat_program_folder();
    const char *base = strrchr(argv[0], '/') ? strrchr(argv[0], '/') + 1 : argv[0];
    char title[256], issue[128];
    size_t n;

    port_argc = argc;
    port_argv = argv;
    port_enter_issue_folder();
    snprintf(issue, sizeof issue, "%s", port_issue());
    snprintf(title, sizeof title, "%s %s", issue, base);
    (void)folder;

    /* argv[0] of a DOS program is a path in the magazine's folder */
    if (getcwd(program, sizeof program - 300) == NULL)
        strcpy(program, ".");
    n = strlen(program);
    snprintf(program + n, sizeof program - n, "\\%s.exe", base);
    argv[0] = program;

    plat_init();
    if (!plat_open(title, 960, 720))
        return 1;
    pc_start();
    leave(dos_main != NULL ? dos_main(argc, argv) : dos_main_void());
    return 0;
}
