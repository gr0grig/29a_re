/*
 * xaudio_win32.c - the functions of xaudio.dll (Xaudio MP3 SDK) that the readers import, on top of MCI.
 * An MCI device belongs to the thread that opened it, so all commands run in one worker thread that also
 * has a message queue, which the MP3 driver needs.  No notifications are sent; the readers ignore them.
 */
#include <windows.h>
#include <mmsystem.h>
#include <process.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "xaudio_api.h"

struct XA_Player {
    HANDLE thread;
    DWORD  thread_id;
    HANDLE ready;                               /* set when the thread takes messages */
    int    loop, volume;                        /* volume: 0-100 */
    int    opened;
};

/* thread messages: the codes of the SDK, whatever its version */
enum { DO_OPEN = WM_APP, DO_PLAY, DO_STOP, DO_CLOSE, DO_VOLUME };

static unsigned __stdcall worker(void *param)
{
    XA_Player *p = param;
    char command[MAX_PATH + 64];
    MSG msg;

    PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE);                /* creates the queue */
    SetEvent(p->ready);
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        switch (msg.hwnd == NULL ? msg.message : 0) {
        case DO_OPEN:
            if (p->opened)
                mciSendStringA("close song", NULL, 0, NULL);
            _snprintf(command, sizeof command, "open \"%s\" type mpegvideo alias song", (char *)msg.lParam);
            command[sizeof command - 1] = '\0';
            p->opened = mciSendStringA(command, NULL, 0, NULL) == 0;
            free((void *)msg.lParam);
            break;
        case DO_VOLUME:
            p->volume = (int)msg.wParam;
            /* fall through */
        case DO_PLAY:
            if (!p->opened)
                break;
            sprintf(command, "setaudio song volume to %d", p->volume * 10);
            mciSendStringA(command, NULL, 0, NULL);
            if (msg.message == DO_PLAY)
                mciSendStringA(p->loop ? "play song repeat" : "play song", NULL, 0, NULL);
            break;
        case DO_STOP:
            if (p->opened)
                mciSendStringA("stop song", NULL, 0, NULL);
            break;
        case DO_CLOSE:
            if (p->opened)
                mciSendStringA("close song", NULL, 0, NULL);
            p->opened = 0;
            break;
        default:
            DispatchMessageA(&msg);
        }
    }
    if (p->opened)
        mciSendStringA("close song", NULL, 0, NULL);
    return 0;
}

int player_new_ext(XA_Player **player, void *win32_window, int options)
{
    XA_Player *p = calloc(1, sizeof *p);

    (void)win32_window; (void)options;
    *player = NULL;
    if (p == NULL)
        return -1;
    p->volume = 100;
    p->ready = CreateEventA(NULL, FALSE, FALSE, NULL);
    p->thread = (HANDLE)_beginthreadex(NULL, 0, worker, p, 0, (unsigned *)&p->thread_id);
    if (p->thread == NULL) {
        CloseHandle(p->ready);
        free(p);
        return -1;
    }
    WaitForSingleObject(p->ready, INFINITE);
    CloseHandle(p->ready);
    *player = p;
    return 0;
}

int player_new(XA_Player **player, void *win32_window) { return player_new_ext(player, win32_window, 0); }

int player_delete(XA_Player *player)
{
    if (player == NULL)
        return -1;
    PostThreadMessageA(player->thread_id, WM_QUIT, 0, 0);
    WaitForSingleObject(player->thread, 3000);
    CloseHandle(player->thread);
    free(player);
    return 0;
}

int control_message_send(XA_Player *player, int code, ...)
{
    va_list args;
    int message = 0, a = 0;
    LPARAM l = 0;

    if (player == NULL)
        return -1;
    va_start(args, code);
    switch (code) {
    case XA_MSG_COMMAND_PLAY:        message = DO_PLAY; break;
    case XA_MSG_COMMAND_STOP:        message = DO_STOP; break;
    case XA_MSG_COMMAND_INPUT_CLOSE: message = DO_CLOSE; break;
    case XA_MSG_COMMAND_INPUT_OPEN:
        message = DO_OPEN;
        l = (LPARAM)_strdup(va_arg(args, const char *));        /* the readers reuse their buffers */
        break;
    case XA_MSG_SET_PLAYER_MODE:
#ifdef XAUDIO_SDK_32
        player->loop = va_arg(args, int) == 5;
#endif
        break;
#ifdef XAUDIO_SDK_32
    case XA_MSG_SET_OUTPUT_VOLUME:
        va_arg(args, int);                                      /* balance: always the centre */
        a = va_arg(args, int);
        message = DO_VOLUME;
        break;
#endif
    }
    va_end(args);
    if (message)
        PostThreadMessageA(player->thread_id, message, a, l);
    return 0;
}

int control_win32_params_to_message(XA_Player *player, XA_Message *message, unsigned int msg,
                                    unsigned int wparam, long lparam)
{
    (void)player; (void)message; (void)msg; (void)wparam; (void)lparam;
    return -1;
}

long xaudio_get_api_version(int api_id) { (void)api_id; return 0x030200; }
long xaudio_get_version(int id)         { (void)id; return 0x030800; }
