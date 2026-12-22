/* tinyptc.h - public API of TinyPTC (Glenn Fiedler), DirectDraw back end.
 * Statically linked third-party library: 0x4013c0-0x401f2f, not rewritten here. */
#ifndef TINYPTC_H
#define TINYPTC_H

int  ptc_open(char *title, int width, int height);  /* 00401950 */
int  ptc_update(void *buffer);                       /* 00401d70: 0x00RRGGBB pixels, pumps messages, flips */
void ptc_close(void);                                /* 00401eb0: called by the library on ESC / WM_CLOSE */

#endif
