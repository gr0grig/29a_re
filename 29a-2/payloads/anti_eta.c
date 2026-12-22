/*
 * anti_eta.c - the screen effect of the virus Anti-ETA, shown by "Run Payload" (key G) of the 29A#2 viewer.
 * Original: an .EXE program of 2592 bytes at offset 3559 of 29ADATA3.DAT (encrypted there).
 *
 * Shows a picture of 160 x 100 points, twice as large, until a key is pressed.
 */
#include "dos_compat.h"
#include "antieta_data.inc"

/* 0000 */
int main(void)
{
    union REGS r;
    u8 far *vga, far *dst;
    int row, col;
    u8 color;

    r.x.ax = 0x0013;
    int86(0x10, &r, &r);
    vga = (u8 far *)MK_FP(0xA000, 0);
    for (row = 0; row < 100; row++)
        for (col = 0; col < 160; col++) {
            color = (u8)(picture[row * 20 + (col >> 3)] & 0x80 >> (col & 7) ? 7 : 0);
            dst = vga + row * 640 + col * 2;
            dst[0] = dst[1] = dst[320] = dst[321] = color;
        }
    r.h.ah = 0;
    int86(0x16, &r, &r);
    r.x.ax = 0x0003;
    int86(0x10, &r, &r);
    return 0;
}
