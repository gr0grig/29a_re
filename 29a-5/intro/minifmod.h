/* minifmod.h - the part of the public MiniFMOD API (Firelight, XM replayer) used by the intro.
 * Statically linked third-party library: 0x402790-0x4057f1, not rewritten here. */
#ifndef MINIFMOD_H
#define MINIFMOD_H
#include <stdint.h>

typedef struct FMUSIC_MODULE FMUSIC_MODULE;
typedef struct FSOUND_SAMPLE FSOUND_SAMPLE;
typedef void (*SAMPLELOADCALLBACK)(void *buff, int lenbytes, int numbits, int instno, int sampno);

void FSOUND_File_SetCallbacks(uintptr_t (*open_cb)(char *name),
                              void (*close_cb)(uintptr_t handle),
                              int (*read_cb)(void *buffer, int size, uintptr_t handle),
                              void (*seek_cb)(uintptr_t handle, int pos, signed char mode),
                              int (*tell_cb)(uintptr_t handle));                         /* 00402dcb */
signed char    FSOUND_Init(int mixrate, int vcmmode);                                      /* 00402ada */
FMUSIC_MODULE *FMUSIC_LoadSong(signed char *name, SAMPLELOADCALLBACK sampleloadcallback);  /* 0040288e */
signed char    FMUSIC_PlaySong(FMUSIC_MODULE *mod);                                        /* 00402967 */

#endif
