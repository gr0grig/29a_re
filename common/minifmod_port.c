/* minifmod_port.c - the MiniFMOD calls of the intros of the issues 5 and 7, on top of xm_player.c */
#include <stdio.h>
#include <stdlib.h>
#include "../29a-5/intro/minifmod.h"
#include "xm_player.h"

static uintptr_t (*file_open)(char *name);
static void (*file_close)(uintptr_t handle);
static int  (*file_read)(void *buffer, int size, uintptr_t handle);
static void (*file_seek)(uintptr_t handle, int pos, signed char mode);
static int  (*file_tell)(uintptr_t handle);

void FSOUND_File_SetCallbacks(uintptr_t (*open_cb)(char *name), void (*close_cb)(uintptr_t handle),
                              int (*read_cb)(void *buffer, int size, uintptr_t handle),
                              void (*seek_cb)(uintptr_t handle, int pos, signed char mode),
                              int (*tell_cb)(uintptr_t handle))
{
    file_open = open_cb;
    file_close = close_cb;
    file_read = read_cb;
    file_seek = seek_cb;
    file_tell = tell_cb;
}

signed char FSOUND_Init(int mixrate, int vcmmode)
{
    (void)mixrate; (void)vcmmode;
    return 1;
}

FMUSIC_MODULE *FMUSIC_LoadSong(signed char *name, SAMPLELOADCALLBACK sampleloadcallback)
{
    uintptr_t handle = file_open((char *)name);
    XmSong *song = NULL;
    void *data;
    int size;

    (void)sampleloadcallback;                   /* always NULL here */
    if (handle == 0)
        return NULL;
    file_seek(handle, 0, SEEK_END);
    size = file_tell(handle);
    file_seek(handle, 0, SEEK_SET);
    data = malloc(size > 0 ? size : 1);
    if (data != NULL) {
        size = file_read(data, size, handle);
        song = xm_load(data, size);
        free(data);
    }
    file_close(handle);
    return (FMUSIC_MODULE *)song;
}

signed char FMUSIC_PlaySong(FMUSIC_MODULE *mod)
{
    return (signed char)xm_play((XmSong *)mod, 1);
}
