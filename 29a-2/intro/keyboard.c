/*
 * keyboard.c - INT 9 handler and key input, 20324-20417.  Hand written
 * assembler in the original; the module may come from another library
 * (UNCERTAIN), it is small enough to be kept here.
 */
#include "exo.h"
#ifndef __WATCOMC__
#define outp(port, v) outportb(port, v)
#define inp(port)     inportb(port)
#define _dos_getvect  getvect
#define _dos_setvect  setvect
#endif

#define KEYS 128

enum { SC_CTRL = 0x1d, SC_LSHIFT = 0x2a, SC_RSHIFT = 0x36, SC_ALT = 0x38 };
enum { SHIFT_SHIFT = 1, SHIFT_ALT = 2, SHIFT_CTRL = 4 };

/* 53de0 - scan code to character, normal and shifted.  Keys without an ASCII
 * code get private values below 0x20: Esc is 0x0e, F1-F10 are 1-0x0a. */
static const u8 s_normal[KEYS] = {
    0x00, 0x0e,  '1',  '2',  '3',  '4',  '5',  '6',  '7',  '8',  '9',  '0',  '-',  '=', 0x10, 0x0f,
     'q',  'w',  'e',  'r',  't',  'y',  'u',  'i',  'o',  'p',  '[',  ']', 0x0d, 0x00,  'a',  's',
     'd',  'f',  'g',  'h',  'j',  'k',  'l',  ';', 0x27,  '`', 0x00, 0x5c,  'z',  'x',  'c',  'v',
     'b',  'n',  'm',  ',',  '.',  '/', 0x00,  '*', 0x00, 0x20, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05,
    0x06, 0x07, 0x08, 0x09, 0x0a, 0x00, 0x00, 0x13, 0x19, 0x15,  '-', 0x17,  '5', 0x18,  '+', 0x14,
    0x1a, 0x16, 0x11, 0x12, 0x00, 0x00, 0x00, 0x0b, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const u8 s_shifted[KEYS] = {                 /* 53e60 */
    0x00, 0x0e,  '!',  '@',  '#',  '$',  '%',  '^',  '&',  '*',  '(',  ')',  '_',  '+', 0x10, 0x0f,
     'Q',  'W',  'E',  'R',  'T',  'Y',  'U',  'I',  'O',  'P',  '{',  '}', 0x0d, 0x00,  'A',  'S',
     'D',  'F',  'G',  'H',  'J',  'K',  'L',  ':',  '"',  '~', 0x00,  '|',  'Z',  'X',  'C',  'V',
     'B',  'N',  'M',  '<',  '>',  '?', 0x00,  '*', 0x00, 0x20, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05,
    0x06, 0x07, 0x08, 0x09, 0x0a, 0x00, 0x00, 0x13, 0x19, 0x15,  '-', 0x17,  '5', 0x18,  '+', 0x14,
    0x1a, 0x16, 0x11, 0x12, 0x00, 0x00, 0x00, 0x0b, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static volatile u8 s_down[KEYS];            /* 53ca4 - 1 while the key is held */
static volatile u8 s_hit[KEYS];             /* 53d24 - 1 once it was pressed */
static volatile u8 s_char;                  /* 53da5 */
static volatile u8 s_shift;                 /* 53da6 - SHIFT_xxx */
volatile u8        g_key_ready;             /* 53da7 */
static void      (*s_old_int9)(void);       /* 53da8 */

/* 20324 - does not chain to the BIOS handler */
static void interrupt Keyboard_Isr(void)
{
    u8 code = (u8)inp(0x60);
    int key = code & 0x7f;
    int pressed = !(code & 0x80);
    int shift;
    u8 c;

    s_down[key] = (u8)pressed;
    s_hit[key] |= (u8)pressed;
    if (pressed) {
        shift = s_down[SC_LSHIFT] | s_down[SC_RSHIFT];
        c = shift ? s_shifted[key] : s_normal[key];
        if (c) {
            s_char = c;
            g_key_ready = 1;
            s_shift = (u8)((s_down[SC_CTRL] << 1 | s_down[SC_ALT]) << 1 | shift);
        }
    }
    outp(0x20, 0x20);
}

/* 20394 */
void Keyboard_Install(void)
{
    s_old_int9 = _dos_getvect(9);
    _dos_setvect(9, Keyboard_Isr);
    Keyboard_Flush();
}

/* 203d3 */
void Keyboard_Remove(void)
{
    _dos_setvect(9, s_old_int9);
}

/* 203e2 - waits for a key: character | shift state << 8 */
int Keyboard_GetKey(void)
{
    while (!g_key_ready)
        dos_idle();
    g_key_ready = 0;
    return s_char | s_shift << 8;
}

/* 203f9 - s_hit is cleared too (64 dwords from s_down) */
void Keyboard_Flush(void)
{
    int i;

    for (i = 0; i < KEYS; i++)
        s_down[i] = s_hit[i] = 0;
    s_shift = 0;
    g_key_ready = 0;
}
