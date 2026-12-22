/*
 * XaPlayer - C rendering of the C++ wrapper (XaudioPlayer / hidden-window
 * player) that ships with the Xaudio SDK and is compiled into the readers.
 */
#ifndef XAPLAYER_H
#define XAPLAYER_H
#include <windows.h>
#include "xaudio_api.h"

typedef struct XaPlayer {
    /* In the original this is a vtable with one empty virtual method per
       notification code; no reader overrides any of them. */
    void     (*on_message)(struct XaPlayer *self, const XA_Message *message);
    XA_Player *player;
    HWND       window;
    HINSTANCE  instance;
    char      *class_name;
} XaPlayer;

XaPlayer *xaplayer_new(HINSTANCE instance);     /* NULL if xaudio.dll mismatches */
void      xaplayer_delete(XaPlayer *self);

#endif
