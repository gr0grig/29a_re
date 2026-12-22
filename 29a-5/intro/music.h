/* music.h - plays an XM module that is already in memory. */
#ifndef MUSIC_H
#define MUSIC_H

void Music_Load(const unsigned char *data, int size);
void Music_Play(void);

#endif
