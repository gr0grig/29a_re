/*
 * ssr.c - the screen effect of the virus SSR.19834 ("Revenge"), shown by "Run Payload" (key G) of the
 * 29A#2 viewer.  Original: a .COM program of 1807 bytes at offset 977 of 29ADATA3.DAT (encrypted there).
 *
 * Three pictures in text mode, ESC leads to the next one: the word "Revenge" over a running colour wave,
 * the credits, and an alarm with a siren and a pulsing red background.
 */
#include "dos_compat.h"
#include "ssr_data.inc"

#define SC_ESC 0x01

static u16 far *screen;

/* 0103, 0109: waits until ESC is pressed and released again */
static void wait_esc_release(void)
{
    while (inportb(0x60) == SC_ESC)
        dos_idle();
}

static void hide_cursor(u16 shape)
{
    union REGS r;

    r.h.ah = 0x01;
    r.x.cx = shape;
    int86(0x10, &r, &r);
}

static void set_text_mode(void)
{
    union REGS r;

    r.x.ax = 0x0003;
    int86(0x10, &r, &r);
}

/* 0137, 01c5: letters three columns apart, the colours stay */
static void print_spaced(int cell, const char *text)
{
    for (; *text; text++, cell += 3)
        *(u8 far *)&screen[cell] = (u8)*text;
}

/* 014d-01c0  The picture: runs (~ empty, # red), pairs (d, w, !) and single cells. */
static void draw_logo(void)
{
    const u8 *p = logo;
    u16 far *cell;
    u16 fill;
    int row, n;

    for (row = 0; row < 12; row++) {
        cell = screen + (row + 6) * 80;
        for (; *p; p++)
            switch (*p) {
            case '~':
            case '#':
                fill = (u16)(*p == '~' ? 0x0000 | '~' : 0xC0B1);
                for (n = *++p; n > 0; n--)
                    *cell++ = fill;
                break;
            case ' ':  *cell++ = 0x0020; break;
            case 0xB1: *cell++ = 0xC0B1; break;
            case 'd':  *cell++ = 0xC0B1; *cell++ = 0xC0B1; break;
            case 'w':  *cell++ = 0x04DF; *cell++ = 0x04DF; break;
            case '!':  *cell++ = 0x0000; *cell++ = 0x0000; break;
            default:   *cell++ = (u16)(0x0400 | *p);
            }
        p++;
    }
}

/* 01db-0219  A wave of the 15 colours runs over the name until ESC is pressed. */
static void color_wave(void)
{
    u16 shift = 1;
    int i;
    u8 color;

    do {
        for (i = 0; i < 68; i++) {
            color = (u8)((68 - i + shift) & 15);
            ((u8 far *)&screen[0x0C8A / 2 + i])[1] = (u8)(color ? color : 1);
        }
        dos_sleep(40);                      /* three empty loops of FFFFh turns in the original */
        shift++;
    } while (inportb(0x60) != SC_ESC);
    wait_esc_release();
}

/* 025e, 028f */
static void show_credits(void)
{
#define FRAME_L "\xFA\xFA\xFA\xFA\xF9\xF9\xF9\x07\x07\x07"
#define FRAME_R "\x07\x07\x07\xF9\xF9\xF9\xFA\xFA\xFA\xFA"
    static const char *const line[4] = {    /* 0463; '#' n: skip n + 1 columns */
        FRAME_L " Revenge virus v 2.05 released at 08.08.96 " FRAME_R,
        FRAME_L " Copyright (c) 1996-97  2 Rats Techno Soft " FRAME_R,
        FRAME_L "#\x11" "Written by#\x0E" FRAME_R,
        FRAME_L "#\x0D" "Stainless Steel Rat#\x09" FRAME_R
    };
    const char *p;
    u16 far *cell;
    int i;

    set_text_mode();
    hide_cursor(0x2000);
    for (i = 0; i < 4; i++) {
        cell = screen + 0x05B0 / 2 + i * 80;
        for (p = line[i]; *p; p++)
            if (*p == '#')
                cell += *++p + 1;
            else
                *cell++ = (u16)((0x0B + i) << 8 | (u8)*p);
    }
}

/* 05b6 */
static void beep(int hz, int ms)
{
    dos_speaker((unsigned)(0x144F38L / hz), ms);
}

/* 0532 */
static void alarm(void)
{
    static const char *const line[14] = {   /* 05e7 */
        "     !!! ALARM WARNING DANGER APPROACHING !!!",
        " Hacker-fucker TSR shit or Any Virus Detected !!!",
        "  Anyone who wants to fuck Revenge is Naivnij Man",
        "      With best Wishes to E.Kaspersky !",
        " Now I'm CURELESS !!! SND Used !!! Rules !!!",
        "In future versions I will add :",
        " 1. Protected Mode Decryptor [SF0rCE]",
        "    (Web,try to emul IT :)))) )",
        " 2. UniversalAntiDetector",
        " 3. Must Die: Lamers,Webs & other...",
        " 4. And other BUGs,GLUKs & SHITs !",
        "Dis is Continue... Win95 & her lamers must die!",
        "         Searching... SEEK & DESTROY",
        "          There can be only one ..."
    };
    union REGS r;
    u16 far *cell;
    const char *p;
    int i, n, length;
    u8 red = 0;

    for (i = 0; i < 14; i++) {
        cell = screen + 0x03DE / 2 + i * 80;
        length = 1;
        for (p = line[i]; *p; p++, length++)
            *cell++ = (u16)(0x0F00 | (u8)*p);
        for (n = 0xBE - 2 * length; n > 0; n--)
            *cell++ = 0x0F20;
    }
    while (inportb(0x60) != SC_ESC) {
        beep(200, 10);
        r.x.ax = 0x1010;                    /* background: DH = red */
        r.x.bx = 0;
        r.x.cx = 0;
        r.h.dh = red;
        r.h.dl = 0;
        int86(0x10, &r, &r);
        if ((++red & 15) == 1)
            beep(300, 300);
    }
}

/* 0100 */
int main(void)
{
    screen = (u16 far *)MK_FP(0xB800, 0);
    set_text_mode();
    hide_cursor(0xFFFF);
    print_spaced(0x0218 / 2, "THIS IS");
    draw_logo();
    print_spaced(0x0C8C / 2, "OF\x09" "STAINLESS STEEL RAT");
    color_wave();
    show_credits();

    while (inportb(0x60) != SC_ESC)
        dos_idle();
    wait_esc_release();
    alarm();
    wait_esc_release();
    set_text_mode();
    return 0;
}
