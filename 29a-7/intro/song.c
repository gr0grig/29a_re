/* song.c - feeds the XM module in the resources to MiniFMOD through "file" callbacks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "minifmod.h"
#include "resource.h"
#include "intro.h"

typedef struct MemFile {
    int   length;
    int   pos;
    void *data;
} MemFile;

/* 00403a0a: the name is ignored */
static unsigned int memopen(char *name)
{
    MemFile *f = (MemFile *)calloc(sizeof *f, 1);
    HRSRC res;

    (void)name;
    res       = FindResourceA(NULL, MAKEINTRESOURCEA(IDR_SONG), (LPCSTR)RT_RCDATA);
    f->data   = LockResource(LoadResource(NULL, res));
    f->length = SizeofResource(NULL, res);
    f->pos    = 0;
    return (unsigned int)f;
}

/* 00403a4e */
static void memclose(unsigned int handle)
{
    free((void *)handle);
}

/* 00403a59 */
static int memread(void *buffer, int size, unsigned int handle)
{
    MemFile *f = (MemFile *)handle;

    if (f->pos + size >= f->length)
        size = f->length - f->pos;
    memcpy(buffer, (char *)f->data + f->pos, size);
    f->pos += size;
    return size;
}

/* 00403a8e */
static void memseek(unsigned int handle, int pos, signed char mode)
{
    MemFile *f = (MemFile *)handle;

    if (mode == SEEK_SET)
        f->pos = pos;
    else if (mode == SEEK_CUR)
        f->pos += pos;
    else if (mode == SEEK_END)
        f->pos = f->length + pos;
    if (f->pos > f->length)
        f->pos = f->length;
}

/* 00403ac7 */
static int memtell(unsigned int handle)
{
    return ((MemFile *)handle)->pos;
}

/* inline in WinMain, 00403008-00403037 */
void Song_Start(void)
{
    FSOUND_File_SetCallbacks(memopen, memclose, memread, memseek, memtell);
    /* 00417114, the "file name", is "x" */
    FMUSIC_PlaySong(FMUSIC_LoadSong((signed char *)"x", NULL));
}
