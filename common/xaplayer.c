/*
 *                        issue 5     issues 6, 7   issue 8
 *   window procedure     004037f0    00401000      0040288c
 *   constructor          00403880    00401090      00402914
 *   create hidden window (inlined)   00401120      00402a14
 *   destructor           00403970    00401240      00402988
 *   message dispatcher   004039a0    00401330      00402b2c
 *
 * Issue 5 differs slightly: it uses the fixed class name "Xaudio Hidden Window
 * Class", never unregisters it, and leaves the object alive without a player on
 * a version mismatch.  Compile it with XAUDIO_SDK_32.
 */
#include <stdio.h>
#include <stdlib.h>
#include "xaplayer.h"

static void ignore_message(XaPlayer *self, const XA_Message *message)
{
    (void)self; (void)message;
}

static LRESULT CALLBACK hidden_window_proc(HWND window, UINT msg, WPARAM wparam, LPARAM lparam)
{
    XaPlayer *self = (XaPlayer *)GetWindowLongPtrA(window, GWLP_USERDATA);
    XA_Message message;

    if (self != NULL && msg >= XA_WIN32_MSG_BASE &&
        control_win32_params_to_message(self->player, &message, msg, wparam, lparam) == 0) {
        self->on_message(self, &message);
        return 0;
    }
    return DefWindowProcA(window, msg, wparam, lparam);
}

static int version_matches(void)
{
#ifdef XAUDIO_SDK_32
    long version = xaudio_get_api_version(2);
    return (version & 0xffff00) == 0x030200;
#else
    long version = xaudio_get_version(2);
    return (version & 0xffff00) == 0x030800;
#endif
}

static int create_hidden_window(XaPlayer *self)
{
    WNDCLASSA wc;

    if (!version_matches()) {
        MessageBoxA(NULL, "Xaudio DLL API version mismatch", "Xaudio Error",
                    MB_ICONHAND | MB_SETFOREGROUND | MB_TOPMOST);
        return 0;                       /* 3.8 wrapper: throws XaudioException */
    }
#ifdef XAUDIO_SDK_32
    self->class_name = "Xaudio Hidden Window Class";
#else
    self->class_name = malloc(14);
    if (self->class_name == NULL)
        return 0;                       /* 3.8 wrapper: throws XaudioException */
    sprintf(self->class_name, "XaWrW%08x", (unsigned)GetCurrentThreadId());
#endif
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = hidden_window_proc;
    wc.hInstance = self->instance;
    wc.lpszClassName = self->class_name;
    RegisterClassA(&wc);

    self->window = CreateWindowExA(0, self->class_name, "Xaudio Hidden Window", 0,
                                   0, 0, 0, 0, NULL, NULL, self->instance, NULL);
    if (self->window != NULL)
        SetWindowLongPtrA(self->window, GWLP_USERDATA, (LONG_PTR)self);
    return 1;
}

XaPlayer *xaplayer_new(HINSTANCE instance)
{
    XaPlayer *self = calloc(1, sizeof *self);

    if (self == NULL)
        return NULL;
    self->on_message = ignore_message;
    self->instance = instance;
    if (!create_hidden_window(self)) {
#ifdef XAUDIO_SDK_32
        return self;                    /* the reader goes on, silently */
#else
        /* The original throws here and nobody catches it: the program dies. */
        abort();
#endif
    }
    if (player_new(&self->player, &self->window) != 0)
        self->player = NULL;
    return self;
}

void xaplayer_delete(XaPlayer *self)
{
    if (self == NULL)
        return;
    DestroyWindow(self->window);
#ifndef XAUDIO_SDK_32
    UnregisterClassA(self->class_name, self->instance);
    free(self->class_name);
#endif
    if (self->player != NULL)
        player_delete(self->player);
    free(self);
}
