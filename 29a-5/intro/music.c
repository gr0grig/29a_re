/* music.c - MiniFMOD wrapper (a C++ class without data members in the original).
 * The module is read through "file" callbacks that work on the embedded XM image. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "minifmod.h"
#include "music.h"

typedef struct MemFile {
    int                  length;
    int                  pos;
    const unsigned char *data;
} MemFile;

static FMUSIC_MODULE       *g_module;       /* 004c69e0 */
static int                  g_song_size;    /* 004c69e4 */
static const unsigned char *g_song_data;    /* 004c69e8 */

/* 004012e0: the name is ignored, there is only one "file" */
static unsigned int memopen(char *name)
{
    MemFile *f = (MemFile *)calloc(sizeof *f, 1);

    (void)name;
    f->length = g_song_size;
    f->pos    = 0;
    f->data   = g_song_data;
    return (unsigned int)f;
}

/* 00401310.  The original also frees the data pointer, although it is static (as in the MiniFMOD
 * sample, where it comes from a resource); a modern heap ends the program for that. */
static void memclose(unsigned int handle)
{
    MemFile *f = (MemFile *)handle;

    free(f);
}

/* 00401330 */
static int memread(void *buffer, int size, unsigned int handle)
{
    MemFile *f = (MemFile *)handle;

    if (f->pos + size >= f->length)
        size = f->length - f->pos;
    memcpy(buffer, f->data + f->pos, size);
    f->pos += size;
    return size;
}

/* 00401370 */
static void memseek(unsigned int handle, int pos, signed char mode)
{
    MemFile *f = (MemFile *)handle;

    if (mode == SEEK_SET)
        f->pos = pos;
    else if (mode == SEEK_CUR)
        f->pos += pos;
    else if (mode == SEEK_END)
        f->pos = f->length;         /* the offset is ignored */
    if (f->pos > f->length)
        f->pos = f->length;
}

/* 004013b0 */
static int memtell(unsigned int handle)
{
    return ((MemFile *)handle)->pos;
}

/* 00401240 (constructor) */
void Music_Load(const unsigned char *data, int size)
{
    FSOUND_File_SetCallbacks(memopen, memclose, memread, memseek, memtell);
    g_song_size = size;
    g_song_data = data;
    if (!FSOUND_Init(44100, 0)) {
        printf("Error upon initialization\n");
        return;
    }
    /* 004c69ec, the "file name", is an empty string */
    g_module = FMUSIC_LoadSong((signed char *)"", NULL);
    if (g_module == NULL)
        printf("Error loading song\n");
}

/* 004012d0: (re)starts the song from the beginning */
void Music_Play(void)
{
    FMUSIC_PlaySong(g_module);
}
