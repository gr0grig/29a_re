/*
 * dementia.c - the screen effect of the virus Dementia.4207, shown by "Run Payload" (key G) of the 29A#2
 * viewer.  Original: a .COM program of 977 bytes at offset 0 of 29ADATA3.DAT (encrypted there).
 *
 * One text screen, unpacked from 898 bytes, until a key is pressed.
 */
#include "dos_compat.h"
#include "dementia_data.inc"

/* 0100 */
int main(void)
{
    union REGS r;
    u16 far *cell = (u16 far *)MK_FP(0xB800, 0);
    u8 far *screen = (u8 far *)MK_FP(0xB800, 0);
    u8 far *dst = screen, far *from;
    int i, count;

    r.x.ax = 0x0003;
    int86(0x10, &r, &r);
    for (i = 0; i < 80 * 25; i++)
        cell[i] = 0x0720;

    /* FF n lo hi: copy n bytes from that offset of the screen; FF FF: a single FF */
    for (i = 0; i < (int)sizeof packed; i++) {
        if (packed[i] != 0xFF) {
            *dst++ = packed[i];
            continue;
        }
        count = packed[++i];
        if (count == 0xFF) {
            *dst++ = 0xFF;
            continue;
        }
        from = screen + (packed[i + 1] | packed[i + 2] << 8);
        i += 2;
        while (count-- > 0)
            *dst++ = *from++;
    }

    r.h.ah = 0;
    int86(0x16, &r, &r);
    return 0;
}
