/* mmsystem.h - the multimedia timer; the only callback of the readers does nothing, so it is not called */
#include <windows.h>
#define TIME_PERIODIC 1
#define timeSetEvent(delay, resolution, callback, user, flags) ((void)(callback), (void)(user), (MMRESULT)1)
#define timeKillEvent(id) ((void)(id))
