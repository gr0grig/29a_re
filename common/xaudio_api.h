/*
 * Minimal declarations for the Xaudio MP3 SDK (xaudio.dll) - third-party.
 * Only what the 29A readers import.  The numbering of the control messages
 * changed between SDK 3.2 (issues 4, 5) and 3.8 (issues 6, 7, 8).
 * Names marked (?) are inferred from use, the SDK headers were not available.
 */
#ifndef XAUDIO_API_H
#define XAUDIO_API_H

typedef struct XA_Player XA_Player;

typedef struct XA_Message {
    int code;
    union {
        unsigned char b[16];
        long          l[4];
    } data;
} XA_Message;

#ifdef XAUDIO_SDK_32
enum {
    XA_MSG_COMMAND_PLAY        = 3,
    XA_MSG_COMMAND_STOP        = 5,
    XA_MSG_COMMAND_INPUT_OPEN  = 7,
    XA_MSG_COMMAND_INPUT_CLOSE = 8,
    XA_MSG_SET_PLAYER_MODE     = 0x1d,  /* (?) argument 5: loop playback */
    XA_MSG_SET_OUTPUT_VOLUME   = 0x30   /* balance, pcm level, master level */
};
#else
enum {
    XA_MSG_COMMAND_PLAY        = 4,
    XA_MSG_COMMAND_STOP        = 6,
    XA_MSG_COMMAND_INPUT_OPEN  = 8,
    XA_MSG_COMMAND_INPUT_CLOSE = 9,
    XA_MSG_SET_PLAYER_MODE     = 0x22,  /* (?) argument 1    */
    XA_MSG_SET_PRIORITY        = 0x45   /* (?) argument 0x20 */
};
#endif

#define XA_WIN32_MSG_BASE 0x9000        /* window messages posted by the player */

int  player_new(XA_Player **player, void *win32_window);
int  player_new_ext(XA_Player **player, void *win32_window, int options);
int  player_delete(XA_Player *player);
int  control_message_send(XA_Player *player, int code, ...);
int  control_win32_params_to_message(XA_Player *player, XA_Message *message,
                                     unsigned int msg, unsigned int wparam, long lparam);
long xaudio_get_api_version(int api_id);        /* SDK 3.2 */
long xaudio_get_version(int id);                /* SDK 3.8 */

#endif
