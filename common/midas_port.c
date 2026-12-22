/*
 * midas_port.c - the calls of the MIDAS sound system that the intros of the issues 1 (version 0.5) and 2
 * (version 1.1) make, on top of xm_player.c.  There is nothing to configure any more: the system picks the device.
 */
#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include "../posix/plat.h"
#endif
#include "dos_compat.h"
#include "../29a-1/intro_midas.h"
#include "../29a-2/intro/thirdpty.h"
#include "xm_player.h"

/* --- issue 1 --- */

int midasSDNumber = -1;

void midasSetDefaults(void)     { }
void midasDetectSoundCard(void) { midasSDNumber = MIDAS_SD_NO_SETUP; }      /* skips the setup screen */
int  midasConfig(void)          { return 1; }
void midasInit(void)            { }
void midasClose(void)           { xm_stop(); }

int gmpLoadXM(const char *file_name, int add_to_sd, void *sample_process, gmpModule **module)
{
    (void)add_to_sd; (void)sample_process;
    *module = (gmpModule *)xm_load_file(file_name);
    return *module == NULL;
}

void midasPlayModule(gmpModule *module, int effect_channels)
{
    (void)effect_channels;
    xm_play((XmSong *)module, 1);
}

void midasStopModule(gmpModule *module) { (void)module; xm_stop(); }
int  gmpFreeModule(gmpModule *module)   { xm_free((XmSong *)module); return 0; }

/* --- issue 2 --- */

static MIDAStimerCallback timer_callback;
static double timer_rate;                       /* Hz */
static volatile long timer_running;

int         MIDASgetLastError(void)         { return 0; }
const char *MIDASgetErrorMessage(int error) { (void)error; return "no sound"; }
int         MIDASstartup(void)              { return 1; }
int         MIDASdetectSoundCard(void)      { return 1; }
int         MIDASinit(void)                 { return 1; }
int         MIDASconfig(void)               { return 1; }

/* The demo clock: `rate` calls a second on the average, whatever the granularity of Sleep(). */
#ifdef _WIN32
static unsigned __stdcall timer_thread(void *unused)
{
    LARGE_INTEGER freq, start, now;
    double calls = 0, due;

    (void)unused;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    while (timer_running) {
        Sleep(1);
        QueryPerformanceCounter(&now);
        due = (double)(now.QuadPart - start.QuadPart) / (double)freq.QuadPart * timer_rate;
        for (; calls < due; calls++)
            timer_callback();
    }
    return 0;
}
#else
static double timer_start, timer_calls;

void midas_timers(void)                         /* called by posix/dos_sdl.c while the program waits */
{
    double due = (plat_now() - timer_start) * timer_rate;

    for (; timer_running && timer_calls < due; timer_calls++)
        timer_callback();
}
#endif

int MIDASsetTimerCallbacks(unsigned rate_mhz, int display_sync, MIDAStimerCallback pre_vr,
                           MIDAStimerCallback imm_vr, MIDAStimerCallback in_vr)
{
    (void)display_sync; (void)imm_vr; (void)in_vr;
    timer_callback = pre_vr;
    timer_rate = rate_mhz / 1000.0;
#ifdef _WIN32
    if (pre_vr != NULL && InterlockedExchange(&timer_running, 1) == 0)
        CloseHandle((HANDLE)_beginthreadex(NULL, 0, timer_thread, NULL, 0, NULL));
#else
    if (pre_vr != NULL && !timer_running) {
        timer_start = plat_now();
        timer_calls = 0;
        timer_running = 1;
    }
#endif
    return 1;
}

int MIDASclose(void)
{
    timer_running = 0;
    xm_stop();
    return 1;
}

/* 0 makes the intro report an error and go on without music, as the original does */
MIDASmodule MIDASloadModule(char *filename) { return xm_load_file(filename); }

MIDASmodulePlayHandle MIDASplayModule(MIDASmodule m, int loop)
{
    xm_play((XmSong *)m, loop);
    return 1;                                   /* also without a sound card: the picture goes on */
}

int MIDASstopModule(MIDASmodulePlayHandle h) { (void)h; xm_stop(); return 1; }
int MIDASfreeModule(MIDASmodule m)           { xm_free((XmSong *)m); return 1; }
