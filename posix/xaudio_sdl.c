/* xaudio_sdl.c - the functions of xaudio.dll that the readers import, see common/xaudio_api.h: minimp3 and SDL */
#include <stdarg.h>
#include <windows.h>
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#include "vendor/minimp3.h"
#include "xaudio_api.h"
#include "plat.h"

struct XA_Player {
    unsigned char *file;
    int size, pos;
    mp3dec_t decoder;
    short pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    int count, rate, channels;                  /* of the decoded frame */
    double at;                                  /* read position in it */
    int loop, volume, playing;
};

static int next_frame(XA_Player *p)
{
    mp3dec_frame_info_t info;
    int rewound = 0;

    for (;;) {
        p->count = p->pos < p->size ? mp3dec_decode_frame(&p->decoder, p->file + p->pos, p->size - p->pos, p->pcm, &info) : 0;
        if (p->pos < p->size && info.frame_bytes > 0) {
            p->pos += info.frame_bytes;
            if (p->count > 0) {
                p->rate = info.hz;
                p->channels = info.channels;
                return 1;
            }
            continue;                           /* a tag */
        }
        if (!p->loop || rewound)
            return 0;
        rewound = 1;
        p->pos = 0;
        mp3dec_init(&p->decoder);
    }
}

static void mp3_source(void *user, int *mix, int frames)
{
    XA_Player *p = user;
    int i;

    while (frames-- > 0 && p->playing) {
        while (p->at >= p->count) {
            p->at -= p->count;
            if (!next_frame(p)) {
                p->playing = 0;
                return;
            }
        }
        i = (int)p->at * p->channels;
        *mix++ += p->pcm[i] * p->volume / 100;
        *mix++ += p->pcm[i + p->channels - 1] * p->volume / 100;
        p->at += (double)p->rate / PLAT_RATE;
    }
}

static void rewind_song(XA_Player *p)
{
    p->pos = p->count = 0;
    p->at = 0;
    mp3dec_init(&p->decoder);
}

static void open_song(XA_Player *p, const char *name)
{
    FILE *f = fopen(name, "rb");

    free(p->file);
    p->file = NULL;
    p->size = 0;
    if (f != NULL) {
        fseek(f, 0, SEEK_END);
        p->size = (int)ftell(f);
        rewind(f);
        p->file = malloc(p->size + 1);
        p->size = p->file != NULL ? (int)fread(p->file, 1, p->size, f) : 0;
        fclose(f);
    }
    rewind_song(p);
}

int player_new(XA_Player **player, void *win32_window)
{
    (void)win32_window;
    *player = calloc(1, sizeof **player);
    if (*player == NULL)
        return -1;
    (*player)->volume = 100;
    return 0;
}

int player_new_ext(XA_Player **player, void *win32_window, int options)
{
    (void)options;
    return player_new(player, win32_window);
}

int player_delete(XA_Player *player)
{
    if (player == NULL)
        return -1;
    plat_sound(PLAT_MUSIC, NULL, NULL);
    free(player->file);
    free(player);
    return 0;
}

int control_message_send(XA_Player *player, int code, ...)
{
    va_list args;

    if (player == NULL)
        return -1;
    va_start(args, code);
    switch (code) {
    case XA_MSG_COMMAND_INPUT_OPEN:
        plat_sound(PLAT_MUSIC, NULL, NULL);
        player->playing = 0;
        open_song(player, va_arg(args, const char *));
        break;
    case XA_MSG_COMMAND_PLAY:
        player->playing = player->size > 0;
        plat_sound(PLAT_MUSIC, mp3_source, player);
        break;
    case XA_MSG_COMMAND_STOP:
    case XA_MSG_COMMAND_INPUT_CLOSE:
        plat_sound(PLAT_MUSIC, NULL, NULL);
        player->playing = 0;
        rewind_song(player);
        break;
    case XA_MSG_SET_PLAYER_MODE:
#ifdef XAUDIO_SDK_32
        player->loop = va_arg(args, int) == 5;
#endif
        break;
#ifdef XAUDIO_SDK_32
    case XA_MSG_SET_OUTPUT_VOLUME:
        va_arg(args, int);                      /* balance: always the centre */
        player->volume = va_arg(args, int);
        break;
#endif
    }
    va_end(args);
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
