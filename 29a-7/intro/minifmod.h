/* minifmod.h - the part of the public MiniFMOD API (Firelight, XM replayer) used by the intro.
 * Statically linked third-party library: 0x412a18-0x41571b, not rewritten here.  This is a later
 * version than in the 29A #5 intro: there is no FSOUND_Init, FMUSIC_PlaySong opens waveOut. */
#ifndef MINIFMOD_H
#define MINIFMOD_H

typedef struct FMUSIC_MODULE FMUSIC_MODULE;
typedef void (*SAMPLELOADCALLBACK)(void *buff, int lenbytes, int numbits, int instno, int sampno);

void FSOUND_File_SetCallbacks(unsigned int (*open_cb)(char *name),
                              void (*close_cb)(unsigned int handle),
                              int (*read_cb)(void *buffer, int size, unsigned int handle),
                              void (*seek_cb)(unsigned int handle, int pos, signed char mode),
                              int (*tell_cb)(unsigned int handle));                         /* 00412efb */
FMUSIC_MODULE *FMUSIC_LoadSong(signed char *name, SAMPLELOADCALLBACK sampleloadcallback);  /* 00412a4d */
signed char    FMUSIC_PlaySong(FMUSIC_MODULE *mod);                                        /* 00412b76 */

#endif
