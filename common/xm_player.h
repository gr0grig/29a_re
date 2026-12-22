/* xm_player.h - FastTracker II module player with waveOut output */
#ifndef XM_PLAYER_H
#define XM_PLAYER_H

typedef struct XmSong XmSong;

XmSong *xm_load(const void *data, int size);        /* NULL if it is no XM; the data is copied */
XmSong *xm_load_file(const char *name);
void    xm_free(XmSong *song);

/* Mixing without a sound card: rewinds; renders 16-bit stereo frames, returns how many (fewer at the
 * end of a song that is not looped). */
void    xm_rewind(XmSong *song, int loop);
int     xm_render(XmSong *song, short *out, int frames);
#define XM_RATE 44100

/* One song at a time is played in a thread of its own. */
int     xm_play(XmSong *song, int loop);            /* from the beginning; 0 without a sound card */
void    xm_stop(void);
#endif
