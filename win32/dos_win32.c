/*
 * dos_win32.c - a small PC for the DOS programs of the issues 1-4: VGA, BIOS, DOS calls, keyboard,
 * mouse and timers.  Only what these programs use is there.
 *
 * Threads:
 *   start-up thread   window, painting (once per 70 Hz frame), INT 9 and mouse callbacks
 *   DOS thread        the program itself, dos_main()
 *   timer thread      BIOS tick counter, INT 15h/83h waits, INT 70h
 * Interrupt handlers of the program run in the first and third thread while the interrupt lock is held;
 * disable()/enable() take the same lock.
 */
#define DOS_WIN32_IMPLEMENTATION
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <process.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "../common/dos_compat.h"
#include "font8x8.h"
#include "port_files.h"

/* The English font of the issue 3 viewer serves as the ROM font.  Renamed: that viewer has it too. */
#define font_english  rom_font
#define font_russian  rom_font_unused1
#define font_graphics rom_font_unused2
#define font_extra    rom_font_unused3
#include "../29a-3/data/viewer_fonts.inc"

extern int dos_main(int argc, char **argv);

#define FRAME_RATE    70.086            /* VGA, 400 lines */
#define RETRACE_PART  0.06              /* share of a frame that is vertical retrace */
#define TICK_RATE     18.2065
#define RTC_RATE      1024.0

/* ------------------------------------------------------------------------ */
/* time and locking                                                          */
/* ------------------------------------------------------------------------ */

static CRITICAL_SECTION interrupt_lock;
static LARGE_INTEGER    clock_freq, clock_start;

static double now_seconds(void)
{
    LARGE_INTEGER t;

    QueryPerformanceCounter(&t);
    return (double)(t.QuadPart - clock_start.QuadPart) / (double)clock_freq.QuadPart;
}

static double now_frames(void)          /* n.0 is the start of a retrace */
{
    return now_seconds() * FRAME_RATE;
}

void disable(void) { EnterCriticalSection(&interrupt_lock); }
void enable(void)  { LeaveCriticalSection(&interrupt_lock); }

void dos_idle(void)            { Sleep(1); }
void dos_sleep(unsigned ms)    { Sleep(ms); }

static void sleep_until_frame(double frame)
{
    double left;

    while ((left = (frame - now_frames()) / FRAME_RATE) > 0)
        Sleep(left > 0.002 ? (DWORD)(left * 1000 - 1) : left > 0.0003 ? 1 : 0);
}

void dos_wait_retrace(int frames)
{
    static double last;
    double t = now_frames();

    last += frames;
    if (last < t - frames || last > t + frames)     /* late, or the first call */
        last = (double)(long)t + 1;
    sleep_until_frame(last);
}

/* ------------------------------------------------------------------------ */
/* memory                                                                    */
/* ------------------------------------------------------------------------ */

static u8 memory[0x110000];
static u8 plane[4][0x10000];

#define BIOS8(off)   memory[0x400 + (off)]
#define BIOS16(off)  (*(volatile u16 *)&memory[0x400 + (off)])
#define BIOS32(off)  (*(volatile u32 *)&memory[0x400 + (off)])

#define FIRST_HANDLE_SEG 0xF000
#define MAX_HANDLES      0x0800
static const void *handle[MAX_HANDLES];
static int handle_count, handle_next;

static u8 seq[8], crtc[32], gfx[16];    /* VGA registers */
static u8 seq_index, crtc_index, gfx_index;

static int chained(void) { return seq[4] & 8; }

/* Text modes address the planes in pairs; a program that loads fonts switches that off. */
static int planar(void) { return !chained() && (seq[4] & 4); }

void *MK_FP(unsigned seg, unsigned off)
{
    unsigned address;
    int p = 0;

    seg &= 0xFFFF;
    off &= 0xFFFF;
    if (seg >= FIRST_HANDLE_SEG && seg - FIRST_HANDLE_SEG < (unsigned)handle_count)
        return (u8 *)handle[seg - FIRST_HANDLE_SEG] + off;
    address = (seg << 4) + off;
    if (address >= 0xA0000 && address < 0xB0000 && planar()) {
        /* unchained: the lowest plane that is enabled for writing */
        while (p < 3 && !(seq[2] >> p & 1))
            p++;
        return &plane[p][address - 0xA0000];
    }
    return &memory[address];
}

unsigned FP_SEG(const void *p)
{
    int i;

    if (p == NULL)
        return 0;
    for (i = 0; i < handle_count; i++)
        if (handle[i] == p)
            return FIRST_HANDLE_SEG + i;
    i = handle_next;
    handle_next = (handle_next + 1) % MAX_HANDLES;
    if (handle_count < MAX_HANDLES)
        handle_count++;
    handle[i] = p;
    return FIRST_HANDLE_SEG + i;
}

unsigned FP_OFF(const void *p) { (void)p; return 0; }

u8 *dos_vga_plane(int n) { return plane[n & 3]; }

/* ------------------------------------------------------------------------ */
/* VGA registers                                                             */
/* ------------------------------------------------------------------------ */

static u8   dac[256][3];
static u8   dac_read, dac_write, dac_read_part, dac_write_part;
static u8   attribute[16];              /* text colour -> DAC register */
static u8   border;                     /* DAC register of the overscan */
static int  blink_enabled;
static int  graphics;                   /* 0: text, 1: 256 colours, 2: dos_show_frame565() */
static u32  frame565[640 * 480];        /* already converted */
static int  frame565_w, frame565_h;

/* The display start is latched when a retrace begins: keep the previous value for the running frame. */
static u16  start_now, start_before;
static long start_written;              /* frame of the last change */

static void write_crtc(u8 index, u8 v)
{
    long f;

    index &= 31;
    if (index == 0x0C || index == 0x0D) {
        disable();
        f = (long)now_frames();
        if (f != start_written)
            start_before = start_now;
        start_written = f;
        start_now = index == 0x0C ? (u16)((start_now & 0xFF) | v << 8) : (u16)((start_now & 0xFF00) | v);
        enable();
    }
    crtc[index] = v;
}

/* Reading the status register is how the programs wait.  When a value comes up a third time in a row
 * the thread sleeps until it changes; the change is then always reported, however late it is. */
static u8 read_status(void)
{
    static u8 last = 0xFF;
    static int repeats;
    double t = now_frames(), phase = t - (long)t;
    u8 v = phase < RETRACE_PART ? 9 : 0;

    if (v != last) {
        repeats = 0;
    } else if (++repeats >= 2) {
        sleep_until_frame((long)t + (v ? RETRACE_PART : 1.0));
        v ^= 9;
        repeats = 0;
    }
    last = v;
    return v;
}

/* ------------------------------------------------------------------------ */
/* video modes                                                               */
/* ------------------------------------------------------------------------ */

static u8 font8x8[256][8];              /* for text in graphics modes */

static void set_dac(int i, int r, int g, int b)
{
    dac[i][0] = (u8)r;
    dac[i][1] = (u8)g;
    dac[i][2] = (u8)b;
}

/* The BIOS palettes: 64 EGA colours in text mode, the "hue wheel" in mode 13h. */
static void default_palette(int text)
{
    static const u8 grey[16] = { 0, 5, 8, 11, 14, 17, 20, 24, 28, 32, 36, 40, 45, 50, 56, 63 };
    static const u8 ramp[9][5] = {
        { 0, 16, 31, 47, 63 }, { 31, 39, 47, 55, 63 }, { 45, 49, 54, 58, 63 },
        { 0, 7, 14, 21, 28 }, { 14, 17, 21, 24, 28 }, { 20, 22, 24, 26, 28 },
        { 0, 4, 8, 12, 16 }, { 8, 10, 12, 14, 16 }, { 11, 12, 13, 15, 16 }
    };
    int i, k, r, g, b, up, down;

    memset(dac, 0, sizeof dac);
    if (text) {
        for (i = 0; i < 64; i++)
            set_dac(i, (i >> 2 & 1) * 42 + (i >> 5 & 1) * 21, (i >> 1 & 1) * 42 + (i >> 4 & 1) * 21,
                    (i & 1) * 42 + (i >> 3 & 1) * 21);
        return;
    }
    for (i = 0; i < 16; i++) {
        k = i & 8 ? 21 : 0;
        r = (i & 4 ? 42 : 0) + k;
        g = (i & 2 ? (i == 6 ? 21 : 42) : 0) + k;       /* 6 is brown */
        b = (i & 1 ? 42 : 0) + k;
        set_dac(i, r, g, b);
        set_dac(16 + i, grey[i], grey[i], grey[i]);
    }
    for (i = 0; i < 9 * 24; i++) {
        k = i % 24;
        up = ramp[i / 24][k % 4];
        down = ramp[i / 24][4 - k % 4];
        r = g = b = ramp[i / 24][0];
        switch (k / 4) {
        case 0: b = ramp[i / 24][4]; r = up; break;
        case 1: r = ramp[i / 24][4]; b = down; break;
        case 2: r = ramp[i / 24][4]; g = up; break;
        case 3: g = ramp[i / 24][4]; r = down; break;
        case 4: g = ramp[i / 24][4]; b = up; break;
        case 5: b = ramp[i / 24][4]; g = down; break;
        }
        set_dac(32 + i, r, g, b);
    }
}

static int printed;                     /* dos_printf() was used in the current mode */

static void set_cursor(int col, int row)
{
    BIOS8(0x50) = (u8)col;
    BIOS8(0x51) = (u8)row;
}

static void set_mode(int mode)
{
    int i;

    disable();
    printed = 0;
    BIOS8(0x49) = (u8)mode;
    BIOS16(0x4A) = mode == 0x13 ? 40 : 80;
    BIOS16(0x4E) = 0;
    BIOS8(0x84) = 24;
    BIOS16(0x85) = mode == 0x13 ? 8 : 16;
    BIOS16(0x60) = 0x0D0E;              /* cursor shape */
    set_cursor(0, 0);

    memset(crtc, 0, sizeof crtc);
    crtc[0x07] = 0x1F;                  /* line compare = 3FF: no split screen */
    crtc[0x18] = 0xFF;
    start_now = start_before = 0;
    for (i = 0; i < 16; i++)
        attribute[i] = (u8)(mode == 0x13 ? i : i == 6 ? 20 : i < 8 ? i : i + 48);
    border = 0;
    blink_enabled = 1;
    default_palette(mode != 0x13);
    seq[2] = 0x0F;
    seq[3] = 0;
    if (mode == 0x13) {
        crtc[0x09] = 0x41;
        crtc[0x13] = 40;
        seq[4] = 0x0E;
        memset(&memory[0xA0000], 0, 0x10000);
        memset(plane, 0, sizeof plane);
        graphics = 1;
    } else {
        crtc[0x09] = 0x4F;
        crtc[0x13] = 40;
        seq[2] = 0x03;
        seq[4] = 0x02;
        for (i = 0; i < 256; i++)
            memcpy(&plane[2][i * 32], &rom_font[i * 16], 16);
        for (i = 0; i < 0x8000; i += 2) {
            memory[0xB8000 + i] = ' ';
            memory[0xB8001 + i] = 7;
        }
        graphics = 0;
    }
    enable();
}

void dos_show_frame565(const u16 *pixels, int width, int height)
{
    int i, n = width * height;
    u32 p;

    if (n > sizeof frame565 / sizeof frame565[0])
        return;
    disable();
    for (i = 0; i < n; i++) {
        p = pixels[i];
        frame565[i] = (p >> 11) * 255 / 31 << 16 | (p >> 5 & 63) * 255 / 63 << 8 | (p & 31) * 255 / 31;
    }
    frame565_w = width;
    frame565_h = height;
    printed = 0;
    graphics = 2;
    enable();
}

/* ------------------------------------------------------------------------ */
/* painting                                                                  */
/* ------------------------------------------------------------------------ */

#define MAX_W 720
#define MAX_H 480
static u32  picture[MAX_W * MAX_H];
static HWND window;

static int mouse_visible, mouse_col, mouse_row; /* text pointer, cell in video memory */

static void paint_text(void)
{
    long frame = (long)now_frames();
    u16 start = frame > start_written ? start_now : start_before;
    int split = crtc[0x18] | (crtc[0x07] & 0x10) << 4 | (crtc[0x09] & 0x40) << 3;
    int height = (crtc[0x09] & 31) + 1;
    int scan = crtc[0x08] & 31;
    int blink_off = blink_enabled && (frame / 32 & 1);
    int font_a = (seq[3] >> 2 & 3) | (seq[3] >> 3 & 4);     /* attribute bit 3 set */
    int font_b = (seq[3] & 3) | (seq[3] >> 2 & 4);
    int cursor = -1;
    unsigned address = start, a;
    u32 color[256], ink, paper;
    u32 *out = picture;
    int y, col, x;
    const u8 *font[2];
    u8 c, at, bits;

    font[0] = &plane[2][(font_b & 3) * 0x4000 + (font_b >> 2) * 0x2000];
    font[1] = &plane[2][(font_a & 3) * 0x4000 + (font_a >> 2) * 0x2000];
    for (x = 0; x < 256; x++)
        color[x] = (u32)(dac[x][0] << 2 | dac[x][0] >> 4) << 16 | (u32)(dac[x][1] << 2 | dac[x][1] >> 4) << 8
                 | (u32)(dac[x][2] << 2 | dac[x][2] >> 4);
    if (!(BIOS8(0x61) & 0x20) && (frame / 16 & 1))
        cursor = BIOS8(0x51) * 80 + BIOS8(0x50);

    for (y = 0; y < 400; y++) {
        for (col = 0; col < 80; col++) {
            a = (address + col) & 0x3FFF;
            c = memory[0xB8000 + a * 2];
            at = memory[0xB8001 + a * 2];
            if (mouse_visible && a == (unsigned)(mouse_row * 80 + mouse_col))
                at ^= 0x77;
            bits = font[at >> 3 & 1][c * 32 + scan];
            if (a == (unsigned)cursor && scan >= (BIOS8(0x61) & 31) && scan <= (BIOS8(0x60) & 31))
                bits = 0xFF;
            ink = color[attribute[at & 15]];
            if (blink_enabled) {
                paper = color[attribute[at >> 4 & 7]];
                if ((at & 0x80) && blink_off)
                    ink = paper;
            } else
                paper = color[attribute[at >> 4]];
            for (x = 0x80; x != 0; x >>= 1)
                *out++ = bits & x ? ink : paper;
            *out++ = c >= 0xC0 && c <= 0xDF && (bits & 1) ? ink : paper;    /* ninth dot */
        }
        if (++scan >= height) {
            scan = 0;
            address += 80;
        }
        if (y == split) {
            address = 0;
            scan = 0;
        }
    }
}

static void paint_graphics(int *width, int *height)
{
    u32 color[256];
    u16 start = (long)now_frames() > start_written ? start_now : start_before;
    int x, y, a, repeat;

    for (x = 0; x < 256; x++)
        color[x] = (u32)(dac[x][0] << 2 | dac[x][0] >> 4) << 16 | (u32)(dac[x][1] << 2 | dac[x][1] >> 4) << 8
                 | (u32)(dac[x][2] << 2 | dac[x][2] >> 4);
    *width = 320;
    if (chained()) {
        *height = 200;
        for (x = 0; x < 320 * 200; x++)
            picture[x] = color[memory[0xA0000 + x]];
        return;
    }
    *height = 400;
    repeat = (crtc[0x09] & 31) + 1;
    for (y = 0; y < 400; y++)
        for (x = 0; x < 320; x++) {
            a = (start + y / repeat * 80 + (x >> 2)) & 0xFFFF;
            picture[y * 320 + x] = color[plane[x & 3][a]];
        }
}

static void paint(HDC dc)
{
    BITMAPINFO info;
    RECT r;
    int w, h, x, y, cw, ch;

    disable();
    if (graphics == 0) {
        paint_text();
        w = 720;
        h = 400;
    } else if (graphics == 1) {
        paint_graphics(&w, &h);
    } else {
        w = frame565_w;
        h = frame565_h;
        memcpy(picture, frame565, w * h * sizeof(u32));
    }
    enable();

    GetClientRect(window, &r);          /* 4:3 as on the monitor, black bars around it */
    cw = r.right;
    ch = r.bottom;
    if (cw <= 0 || ch <= 0)
        return;
    if (cw * 3 > ch * 4)
        cw = ch * 4 / 3;
    else
        ch = cw * 3 / 4;
    x = (r.right - cw) / 2;
    y = (r.bottom - ch) / 2;

    ZeroMemory(&info, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchDIBits(dc, x, y, cw, ch, 0, 0, w, h, picture, &info, DIB_RGB_COLORS, SRCCOPY);
    if (x > 0) {
        PatBlt(dc, 0, 0, x, r.bottom, BLACKNESS);
        PatBlt(dc, x + cw, 0, r.right - x - cw, r.bottom, BLACKNESS);
    }
    if (y > 0) {
        PatBlt(dc, 0, 0, r.right, y, BLACKNESS);
        PatBlt(dc, 0, y + ch, r.right, r.bottom - y - ch, BLACKNESS);
    }
}

/* ------------------------------------------------------------------------ */
/* interrupts and keyboard                                                   */
/* ------------------------------------------------------------------------ */

typedef void (*Isr)(void);
static Isr vector[256];
static u8  scan_code;                   /* port 60h */
static HANDLE key_event;

#define KBD_FIRST 0x1E                  /* BIOS keyboard buffer 40:1E - 40:3D */
#define KBD_END   0x3E

void (*getvect(int n))(void)            { return vector[n & 255]; }
void setvect(int n, void (*isr)(void))  { disable(); vector[n & 255] = isr; enable(); }

static void put_key(u16 key)
{
    u16 tail = BIOS16(0x1C), next = (u16)(tail + 2);

    if (next >= KBD_END)
        next = KBD_FIRST;
    if (next != BIOS16(0x1A)) {
        BIOS16(tail) = key;
        BIOS16(0x1C) = next;
        SetEvent(key_event);
    }
}

static const char plain[]   = "\0\0331234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
static const char shifted[] = "\0\033!@#$%^&*()_+\b\0QWERTYUIOP{}\r\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";

/* What the BIOS makes of a scan code (US layout, whatever the Windows layout is); 0 = nothing. */
static u16 translate_key(u8 code, int extended)
{
    static const u8 ctrl_pad[13] = { 0x77, 0x8D, 0x84, 0x8E, 0x73, 0x8F, 0x74, 0x90, 0x75, 0x91, 0x76, 0x92, 0x93 };
    u8 flags = BIOS8(0x17);
    int shift = flags & 3, ctrl = flags & 4, alt = flags & 8;
    char c;

    if (code >= 0x47 && code <= 0x53) {             /* cursor keys and numeric pad */
        c = "789-456+1230."[code - 0x47];
        if (alt)
            return (u16)(extended ? (code + 0x50) << 8 : 0);
        if (ctrl)
            return (u16)(ctrl_pad[code - 0x47] << 8 | (extended ? 0xE0 : 0));
        if (extended)
            return (u16)(code << 8 | 0xE0);
        if (c == '-' || c == '+')
            return (u16)(code << 8 | c);
        return (u16)(code << 8 | (((flags & 0x20) != 0) != (shift != 0) ? c : 0));
    }
    if (code >= 0x3B && code <= 0x44)               /* F1-F10 */
        return (u16)((code + (alt ? 0x2D : ctrl ? 0x23 : shift ? 0x19 : 0)) << 8);
    if (code == 0x57 || code == 0x58)               /* F11, F12 */
        return (u16)((code - 0x57 + (alt ? 0x8B : ctrl ? 0x89 : shift ? 0x87 : 0x85)) << 8);
    if (code >= sizeof plain - 1)
        return 0;
    if (extended && code == 0x1C)                   /* grey Enter and / */
        return alt ? 0xA600 : ctrl ? 0xE00A : 0xE00D;
    if (extended && code == 0x35)
        return alt ? 0xA400 : ctrl ? 0x9500 : 0xE02F;
    if (code == 0x0F && shift)
        return 0x0F00;
    if (alt) {
        if (code >= 0x02 && code <= 0x0D)
            return (u16)((code + 0x76) << 8);
        return (u16)(code == 0x39 ? 0x3920 : plain[code] ? code << 8 : 0);
    }
    if (ctrl) {
        c = plain[code];
        if (c >= 'a' && c <= 'z')
            return (u16)(code << 8 | (c & 0x1F));
        switch (code) {
        case 0x01: return 0x011B;
        case 0x0E: return 0x0E7F;
        case 0x1C: return 0x1C0A;
        case 0x39: return 0x3920;
        case 0x1A: return 0x1A1B;
        case 0x1B: return 0x1B1D;
        case 0x2B: return 0x2B1C;
        case 0x0F: return 0x9400;
        }
        return 0;
    }
    c = shift ? shifted[code] : plain[code];
    if ((flags & 0x40) && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
        c ^= 0x20;                                  /* Caps Lock */
    return (u16)(c ? code << 8 | (u8)c : 0);
}

/* The BIOS handler of INT 9. */
static void bios_int9(void)
{
    static int extended;
    u8 code = scan_code & 0x7F, bit = 0;
    int released = scan_code & 0x80;
    u16 key;

    if (scan_code == 0xE0) {
        extended = 1;
        return;
    }
    switch (code) {
    case 0x36: bit = 1; break;
    case 0x2A: bit = 2; break;
    case 0x1D: bit = 4; break;
    case 0x38: bit = 8; break;
    }
    if (bit) {
        if (released) BIOS8(0x17) &= ~bit; else BIOS8(0x17) |= bit;
        if (!extended && bit >= 4) {                /* left Ctrl and Alt */
            if (released) BIOS8(0x18) &= ~(bit >> 2); else BIOS8(0x18) |= bit >> 2;
        }
        if (extended && bit >= 4) {
            if (released) BIOS8(0x96) &= ~bit; else BIOS8(0x96) |= bit;
        }
    } else if (!released) {
        key = translate_key(code, extended);
        if (key)
            put_key(key);
    }
    extended = 0;
}

static void send_scan_code(u8 code)         /* interrupt lock is held */
{
    scan_code = code;
    if (vector[9])
        vector[9]();
}

static u8 key_down[256];                    /* index: scan code, +128 = extended */

static void key_message(int code, int extended, int pressed)
{
    code &= 0x7F;
    if (code == 0)
        return;
    disable();
    BIOS8(0x17) = (u8)((BIOS8(0x17) & 0x8F) | (GetKeyState(VK_SCROLL) & 1) << 4 | (GetKeyState(VK_NUMLOCK) & 1) << 5
                       | (GetKeyState(VK_CAPITAL) & 1) << 6);
    key_down[code | (extended ? 128 : 0)] = (u8)pressed;
    if (extended)
        send_scan_code(0xE0);
    send_scan_code((u8)(code | (pressed ? 0 : 0x80)));
    enable();
}

static void release_all_keys(void)
{
    int i;

    for (i = 0; i < 256; i++)
        if (key_down[i])
            key_message(i & 127, i & 128, 0);
}

static int key_waiting(void)            { return BIOS16(0x1A) != BIOS16(0x1C); }

static int peek_key(u16 *key)
{
    int found;

    disable();
    found = key_waiting();
    if (found)
        *key = BIOS16(BIOS16(0x1A));
    enable();
    return found;
}

static u16 get_key(void)
{
    u16 key;

    while (!peek_key(&key))
        WaitForSingleObject(key_event, 20);
    disable();
    if (key_waiting()) {
        BIOS16(0x1A) += 2;
        if (BIOS16(0x1A) >= KBD_END)
            BIOS16(0x1A) = KBD_FIRST;
    }
    enable();
    return key;
}

static u16 old_style_key(u16 key)       /* functions 00h/01h hide the codes of enhanced keyboards */
{
    if ((key & 0xFF) == 0xE0)
        key &= 0xFF00;
    if (key >> 8 == 0xE0)
        key = (u16)((key & 0xFF) | ((key & 0xFF) == '/' ? 0x3500 : 0x1C00));
    return key;
}

static void bios_keyboard(union REGS *r)
{
    u16 key = 0;
    u8 f = r->h.ah;

    switch (f) {
    case 0x00:
    case 0x10:
        key = get_key();
        r->x.ax = f ? key : old_style_key(key);
        break;
    case 0x01:
    case 0x11:
        if (peek_key(&key)) {
            r->x.ax = f == 0x11 ? key : old_style_key(key);
            r->x.flags &= ~0x40;
        } else {
            r->x.flags |= 0x40;
            dos_idle();                             /* the programs poll in a loop */
        }
        break;
    case 0x02:
        r->h.al = BIOS8(0x17);
        break;
    case 0x12:
        r->h.al = BIOS8(0x17);
        r->h.ah = (u8)((BIOS8(0x18) & 3) | (BIOS8(0x96) & 0x0C));
        break;
    }
}

/* ------------------------------------------------------------------------ */
/* mouse                                                                     */
/* ------------------------------------------------------------------------ */

typedef void (*MouseHandler)(u16 events, u16 x, u16 y);
static int mouse_used;                  /* INT 33h/0 was called */
static int mouse_hidden = 1;            /* the driver's counter: visible when 0 */
static int mouse_x = 320, mouse_y = 100, mouse_buttons;     /* 640 x 200 */
static int pixel_x = 320, pixel_y = 200;                    /* 640 x 400 */
static int moved_x, moved_y;
static u16 mouse_mask;
static MouseHandler mouse_handler;

static void place_text_pointer(void)
{
    mouse_col = mouse_x >> 3;
    mouse_row = mouse_y >> 3;
    mouse_visible = mouse_used && mouse_hidden <= 0;
}

static void mouse_message(int client_x, int client_y, int events, int button_mask, int pressed)
{
    RECT r;
    int w, h, x, y;

    GetClientRect(window, &r);
    w = r.right * 3 > r.bottom * 4 ? r.bottom * 4 / 3 : r.right;
    h = w * 3 / 4;
    if (w < 1 || h < 1)
        return;
    x = (client_x - (r.right - w) / 2) * 640 / w;
    y = (client_y - (r.bottom - h) / 2) * 400 / h;
    x = x < 0 ? 0 : x > 639 ? 639 : x;
    y = y < 0 ? 0 : y > 399 ? 399 : y;

    disable();
    if (events == 1 && x == pixel_x && y == pixel_y) {
        enable();
        return;                                     /* Windows sends moves without a movement */
    }
    moved_x += x - pixel_x;
    moved_y += y - pixel_y;
    pixel_x = x;
    pixel_y = y;
    mouse_x = x & ~7;                               /* text mode: whole cells */
    mouse_y = (y / 2) & ~7;
    if (pressed)
        mouse_buttons |= button_mask;
    else
        mouse_buttons &= ~button_mask;
    place_text_pointer();
    if (mouse_handler != NULL && (events & mouse_mask))
        mouse_handler((u16)(events & mouse_mask), (u16)mouse_x, (u16)mouse_y);
    enable();
}

void dos_mouse_pixel(int *x, int *y, int *buttons)
{
    disable();
    *x = pixel_x;
    *y = pixel_y;
    *buttons = mouse_buttons;
    enable();
}

static void mouse_driver(union REGS *r, struct SREGS *s)
{
    MouseHandler old;
    u16 old_mask;

    disable();
    switch (r->x.ax) {
    case 0x00:
        mouse_used = 1;
        mouse_hidden = 1;
        mouse_handler = NULL;
        mouse_mask = 0;
        r->x.ax = 0xFFFF;
        r->x.bx = 2;
        break;
    case 0x01:
        if (mouse_hidden > 0)
            mouse_hidden--;
        break;
    case 0x02:
        mouse_hidden++;
        break;
    case 0x03:
        r->x.bx = (u16)mouse_buttons;
        r->x.cx = (u16)mouse_x;
        r->x.dx = (u16)mouse_y;
        break;
    case 0x04:
        mouse_x = r->x.cx;
        mouse_y = r->x.dx;
        break;
    case 0x0B:
        r->x.cx = (u16)moved_x;
        r->x.dx = (u16)moved_y;
        moved_x = moved_y = 0;
        break;
    case 0x0C:
    case 0x14:
        old = mouse_handler;
        old_mask = mouse_mask;
        mouse_handler = s->es == 0 ? NULL : (MouseHandler)MK_FP(s->es, r->x.dx);
        mouse_mask = mouse_handler ? r->x.cx : 0;
        if (r->x.ax == 0x14) {
            r->x.cx = old_mask;
            s->es = (u16)(old ? FP_SEG((const void *)old) : 0);
            r->x.dx = 0;
        }
        break;
    }
    place_text_pointer();
    enable();
}

/* ------------------------------------------------------------------------ */
/* BIOS video, DOS and timer calls                                           */
/* ------------------------------------------------------------------------ */

static void scroll_up(int lines, int top, int left, int bottom, int right, u8 fill)
{
    int row, col;
    u8 *cell;

    if (bottom > 24) bottom = 24;
    if (right > 79) right = 79;
    if (lines == 0)
        lines = bottom - top + 1;
    for (row = top; row <= bottom; row++)
        for (col = left; col <= right; col++) {
            cell = &memory[0xB8000 + (row * 80 + col) * 2];
            if (row + lines <= bottom) {
                cell[0] = cell[lines * 160];
                cell[1] = cell[lines * 160 + 1];
            } else {
                cell[0] = ' ';
                cell[1] = fill;
            }
        }
}

static void teletype(u8 c, u8 color)
{
    int col = BIOS8(0x50), row = BIOS8(0x51), cols = BIOS16(0x4A), x, y;
    u8 *cell;

    switch (c) {
    case 7:
        return;
    case 8:
        if (col > 0)
            col--;
        break;
    case 10:
        row++;
        break;
    case 13:
        col = 0;
        break;
    default:
        if (graphics == 1) {
            for (y = 0; y < 8; y++)
                for (x = 0; x < 8; x++)
                    memory[0xA0000 + (row * 8 + y) * 320 + col * 8 + x] =
                        (u8)(font8x8[c][y] & 0x80 >> x ? color : 0);
        } else {
            cell = &memory[0xB8000 + (row * 80 + col) * 2];
            cell[0] = c;                            /* the attribute stays */
        }
        if (++col >= cols) {
            col = 0;
            row++;
        }
    }
    if (row > 24) {
        row = 24;
        if (graphics == 0)
            scroll_up(1, 0, 0, 24, 79, memory[0xB8001 + 24 * 160]);
    }
    set_cursor(col, row);
}

void dos_teletype(u8 c) { teletype(c, 7); }

static void bios_video(union REGS *r)
{
    int i;

    switch (r->h.ah) {
    case 0x00:
        set_mode(r->h.al & 0x7F);
        break;
    case 0x01:                                      /* cursor shape: 61 = first line, 60 = last */
        BIOS16(0x60) = r->x.cx;
        break;
    case 0x02:
        set_cursor(r->h.dl, r->h.dh);
        break;
    case 0x03:
        r->x.cx = BIOS16(0x60);
        r->x.dx = BIOS16(0x50);
        break;
    case 0x06:
        scroll_up(r->h.al, r->h.ch, r->h.cl, r->h.dh, r->h.dl, r->h.bh);
        break;
    case 0x09:                                      /* character and attribute, cursor stays */
        i = r->h.dl = BIOS8(0x50);
        for (i += BIOS8(0x51) * 80; r->x.cx > 0 && i < 2000; r->x.cx--, i++) {
            memory[0xB8000 + i * 2] = r->h.al;
            memory[0xB8001 + i * 2] = r->h.bl;
        }
        break;
    case 0x0E:
        teletype(r->h.al, r->h.bl);
        break;
    case 0x0F:
        r->h.al = BIOS8(0x49);
        r->h.ah = BIOS8(0x4A);
        r->h.bh = 0;
        break;
    case 0x10:
        if (r->h.al == 0x00 && r->h.bl < 16)
            attribute[r->h.bl] = r->h.bh;
        else if (r->h.al == 0x01)
            border = r->h.bh;
        else if (r->h.al == 0x03)
            blink_enabled = r->h.bl & 1;
        else if (r->h.al == 0x10)
            set_dac(r->h.bl, r->h.dh & 63, r->h.ch & 63, r->h.cl & 63);
        break;
    case 0x11:
        if (r->h.al == 0x03)
            seq[3] = r->h.bl;
        else if (r->h.al == 0x04 || r->h.al == 0x14)
            for (i = 0; i < 256; i++)
                memcpy(&plane[2][i * 32], &rom_font[i * 16], 16);
        break;
    }
}

static void dos_call(union REGS *r, struct SREGS *s)
{
    static FILE *files[8];
    SYSTEMTIME t;
    const char *p;
    u16 key;
    int i;

    r->x.cflag = 0;
    switch (r->h.ah) {
    case 0x02:
        teletype(r->h.dl, 7);
        break;
    case 0x07:
        key = old_style_key(get_key());
        r->h.al = (u8)key;
        break;
    case 0x09:
        for (p = (const char *)MK_FP(s->ds, r->x.dx); *p != '$'; p++)
            teletype((u8)*p, 7);
        break;
    case 0x2C:
        GetLocalTime(&t);
        r->h.ch = (u8)t.wHour;
        r->h.cl = (u8)t.wMinute;
        r->h.dh = (u8)t.wSecond;
        r->h.dl = (u8)(t.wMilliseconds / 10);
        break;
    case 0x3D:
        r->x.cflag = 1;
        for (i = 0; i < 8; i++)
            if (files[i] == NULL) {
                files[i] = fopen((const char *)MK_FP(s->ds, r->x.dx), "rb");
                r->x.ax = 2;                        /* "file not found" */
                if (files[i] != NULL) {
                    r->x.ax = (u16)(i + 5);
                    r->x.cflag = 0;
                }
                break;
            }
        break;
    case 0x3E:
    case 0x3F:
        i = r->x.bx - 5;
        if (i < 0 || i >= 8 || files[i] == NULL) {
            r->x.cflag = 1;
        } else if (r->h.ah == 0x3E) {
            fclose(files[i]);
            files[i] = NULL;
        } else {
            r->x.ax = (u16)fread(MK_FP(s->ds, r->x.dx), 1, r->x.cx, files[i]);
        }
        break;
    }
}

static struct { int active; double microseconds; u8 *flag; } event_wait;    /* INT 15h/83h */

static void bios_wait(union REGS *r, struct SREGS *s)
{
    if (r->h.ah != 0x83)
        return;
    disable();
    r->x.cflag = 0;
    if (r->h.al == 1) {
        event_wait.active = 0;
    } else if (event_wait.active) {
        r->x.cflag = 1;
    } else {
        event_wait.flag = (u8 *)MK_FP(s->es, r->x.bx);
        event_wait.microseconds = r->x.cx * 65536.0 + r->x.dx;
        event_wait.active = 1;
    }
    enable();
}

/* The BIOS handler of INT 70h, 1024 times a second while a wait is active. */
static void bios_int70(void)
{
    if (!event_wait.active)
        return;
    event_wait.microseconds -= 1e6 / RTC_RATE;
    if (event_wait.microseconds <= 0) {
        event_wait.active = 0;
        *(volatile u8 *)event_wait.flag |= 0x80;
    }
}

int int86x(int n, union REGS *in, union REGS *out, struct SREGS *s)
{
    union REGS r = *in;

    switch (n) {
    case 0x10: disable(); bios_video(&r); enable(); break;
    case 0x15: bios_wait(&r, s); break;
    case 0x16: bios_keyboard(&r); break;
    case 0x21: dos_call(&r, s); break;
    case 0x33: mouse_driver(&r, s); break;
    }
    *out = r;
    return r.x.ax;
}

int int86(int n, union REGS *in, union REGS *out)
{
    struct SREGS s = { 0, 0, 0, 0 };

    return int86x(n, in, out, &s);
}

/* ------------------------------------------------------------------------ */
/* ports                                                                     */
/* ------------------------------------------------------------------------ */

u8 inportb(unsigned port)
{
    u8 v;

    switch (port) {
    case 0x40:                                      /* timer chip, 1.193182 MHz */
        return (u8)~(unsigned __int64)(now_seconds() * 1193182.0);
    case 0x60:
        return scan_code;
    case 0x3C5: return seq[seq_index & 7];
    case 0x3C9:
        v = dac[dac_read][dac_read_part];
        if (++dac_read_part == 3) {
            dac_read_part = 0;
            dac_read++;
        }
        return v;
    case 0x3CF: return gfx[gfx_index & 15];
    case 0x3D5: return crtc[crtc_index & 31];
    case 0x3DA: return read_status();
    }
    return 0;
}

void outportb(unsigned port, unsigned value)
{
    u8 v = (u8)value;

    switch (port) {
    case 0x3C4: seq_index = v; break;
    case 0x3C5: seq[seq_index & 7] = v; break;
    case 0x3C7: dac_read = v; dac_read_part = 0; break;
    case 0x3C8: dac_write = v; dac_write_part = 0; break;
    case 0x3C9:
        dac[dac_write][dac_write_part] = v & 63;
        if (++dac_write_part == 3) {
            dac_write_part = 0;
            dac_write++;
        }
        break;
    case 0x3CE: gfx_index = v; break;
    case 0x3CF: gfx[gfx_index & 15] = v; break;
    case 0x3D4: crtc_index = v; break;
    case 0x3D5: write_crtc(crtc_index, v); break;
    }                                               /* 20h, 60h, 61h: nothing to do */
}

u16 inport(unsigned port) { return (u16)(inportb(port) | inportb(port + 1) << 8); }

void outport(unsigned port, unsigned v)
{
    outportb(port, v & 0xFF);
    outportb(port + 1, v >> 8 & 0xFF);
}

/* ------------------------------------------------------------------------ */
/* speaker                                                                   */
/* ------------------------------------------------------------------------ */

#define SPEAKER_RATE 22050

void dos_speaker(unsigned divisor, unsigned ms)
{
    static HWAVEOUT device;
    static HANDLE done;
    static double phase;
    WAVEFORMATEX format;
    WAVEHDR header;
    int i, count = (int)(ms * SPEAKER_RATE / 1000);
    short *samples;

    if (device == NULL) {
        ZeroMemory(&format, sizeof format);
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = SPEAKER_RATE;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 2;
        format.nAvgBytesPerSec = SPEAKER_RATE * 2;
        done = CreateEventA(NULL, FALSE, FALSE, NULL);
        if (waveOutOpen(&device, WAVE_MAPPER, &format, (DWORD_PTR)done, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR)
            device = NULL;
    }
    samples = malloc((count + 1) * sizeof(short));
    if (device == NULL || samples == NULL || divisor == 0) {
        free(samples);
        Sleep(ms);
        return;
    }
    for (i = 0; i < count; i++) {
        samples[i] = (short)(phase < 0.5 ? 3000 : -3000);
        phase += 1193182.0 / divisor / SPEAKER_RATE;
        phase -= (int)phase;
    }
    ZeroMemory(&header, sizeof header);
    header.lpData = (LPSTR)samples;
    header.dwBufferLength = count * sizeof(short);
    waveOutPrepareHeader(device, &header, sizeof header);
    if (waveOutWrite(device, &header, sizeof header) == MMSYSERR_NOERROR)
        while (!(*(volatile DWORD *)&header.dwFlags & WHDR_DONE))
            WaitForSingleObject(done, 50);
    waveOutUnprepareHeader(device, &header, sizeof header);
    free(samples);
}

/* ------------------------------------------------------------------------ */
/* console output                                                            */
/* ------------------------------------------------------------------------ */

int dos_putchar(int c)
{
    disable();
    if (graphics)
        set_mode(3);
    printed = 1;
    if (c == '\n')
        teletype('\r', 7);
    teletype((u8)c, 7);
    enable();
    return c;
}

int dos_printf(const char *format, ...)
{
    char text[2048];
    va_list args;
    int n, i;

    va_start(args, format);
    n = _vsnprintf(text, sizeof text - 1, format, args);
    va_end(args);
    text[sizeof text - 1] = '\0';
    for (i = 0; text[i]; i++)
        dos_putchar((u8)text[i]);
    return n;
}

/* ------------------------------------------------------------------------ */
/* threads and window                                                        */
/* ------------------------------------------------------------------------ */

static double midnight;                 /* now_seconds() at that time */

static void start_clock(void)
{
    SYSTEMTIME t;

    GetLocalTime(&t);
    midnight = now_seconds() - (t.wHour * 3600.0 + t.wMinute * 60.0 + t.wSecond + t.wMilliseconds / 1000.0);
    BIOS32(0x6C) = (u32)((now_seconds() - midnight) * TICK_RATE);
}

static unsigned __stdcall timer_thread(void *unused)
{
    double now;
    __int64 rtc = 0, due;

    (void)unused;
    for (;;) {
        Sleep(1);
        now = now_seconds();
        disable();
        BIOS32(0x6C) = (u32)((now - midnight) * TICK_RATE);
        due = (__int64)(now * RTC_RATE);
        if (!event_wait.active || due - rtc > 200)
            rtc = due;                              /* interrupt masked, or the PC was asleep */
        for (; rtc < due; rtc++)
            if (vector[0x70])
                vector[0x70]();
        enable();
    }
}

/* A program that ends right after printing would take its text with it. */
static void wait_before_exit(void)
{
    if (!printed)
        return;
    disable();
    BIOS16(0x1A) = BIOS16(0x1C);
    enable();
    SetWindowTextA(window, "Press any key");
    get_key();
}

static unsigned __stdcall dos_thread(void *unused)
{
    static char program[MAX_PATH * 2];
    char *base;
    int code;

    (void)unused;
    /* argv[0] of a DOS program is a path in the magazine's folder */
    GetCurrentDirectoryA(MAX_PATH, program);
    if (program[strlen(program) - 1] != '\\')
        strcat(program, "\\");
    base = strrchr(__argv[0], '\\');
    strncat(program, base ? base + 1 : __argv[0], MAX_PATH - 1);
    __argv[0] = program;

    atexit(wait_before_exit);
    code = dos_main(__argc, __argv);
    exit(code);
    return 0;
}

static void toggle_full_screen(void)
{
    static WINDOWPLACEMENT saved = { sizeof saved };
    MONITORINFO m = { sizeof m };
    LONG style = GetWindowLongA(window, GWL_STYLE);

    if (style & WS_OVERLAPPEDWINDOW) {
        GetWindowPlacement(window, &saved);
        GetMonitorInfoA(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &m);
        SetWindowLongA(window, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(window, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left,
                     m.rcMonitor.bottom - m.rcMonitor.top, SWP_FRAMECHANGED);
    } else {
        SetWindowLongA(window, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(window, &saved);
        SetWindowPos(window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
}

static LRESULT CALLBACK window_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    PAINTSTRUCT ps;
    int x = GET_X_LPARAM(lparam), y = GET_Y_LPARAM(lparam);

    switch (msg) {
    case WM_PAINT:
        BeginPaint(w, &ps);
        paint(ps.hdc);
        EndPaint(w, &ps);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (msg == WM_SYSKEYDOWN && wparam == VK_F4)
            break;
        if (msg == WM_SYSKEYDOWN && wparam == VK_RETURN) {
            if (!(lparam & 1 << 30))
                toggle_full_screen();
            return 0;
        }
        key_message(lparam >> 16 & 0xFF, lparam >> 24 & 1, 1);
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        key_message(lparam >> 16 & 0xFF, lparam >> 24 & 1, 0);
        return 0;
    case WM_KILLFOCUS:
        release_all_keys();
        return 0;
    case WM_MOUSEMOVE:
        mouse_message(x, y, 0x01, 0, 0);
        return 0;
    case WM_LBUTTONDOWN:
        SetCapture(w);
        mouse_message(x, y, 0x02, 1, 1);
        return 0;
    case WM_LBUTTONUP:
        mouse_message(x, y, 0x04, 1, 0);
        ReleaseCapture();
        return 0;
    case WM_RBUTTONDOWN:
        SetCapture(w);
        mouse_message(x, y, 0x08, 2, 1);
        return 0;
    case WM_RBUTTONUP:
        mouse_message(x, y, 0x10, 2, 0);
        ReleaseCapture();
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lparam) == HTCLIENT && (mouse_used || graphics)) {
            SetCursor(NULL);                        /* the program has its own pointer */
            return TRUE;
        }
        break;
    case WM_CLOSE:
        ExitProcess(0);
    }
    return DefWindowProcA(w, msg, wparam, lparam);
}

static void open_window(HINSTANCE instance)
{
    static char title[MAX_PATH];
    WNDCLASSA wc;
    RECT work, r;
    char path[MAX_PATH], *name, *issue;
    int h;

    /* "...\build\29a-1\viewer.exe" -> "29a-1 viewer" */
    GetModuleFileNameA(NULL, path, sizeof path);
    path[sizeof path - 1] = '\0';
    name = strrchr(path, '\\');
    *name++ = '\0';
    if (strrchr(name, '.') != NULL)
        *strrchr(name, '.') = '\0';
    issue = strrchr(path, '\\');
    _snprintf(title, sizeof title - 1, "%s %s", issue ? issue + 1 : path, name);

    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconA(NULL, (LPCSTR)IDI_APPLICATION);
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.lpszClassName = "29A DOS screen";
    RegisterClassA(&wc);

    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    h = (work.bottom - work.top) * 3 / 4 / 240 * 240;           /* 480, 720, 960 ... */
    if (h < 480)
        h = 480;
    SetRect(&r, 0, 0, h * 4 / 3, h);
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    r.right -= r.left;
    r.bottom -= r.top;
    window = CreateWindowA(wc.lpszClassName, title, WS_OVERLAPPEDWINDOW,
                           work.left + (work.right - work.left - r.right) / 2,
                           work.top + (work.bottom - work.top - r.bottom) / 2,
                           r.right, r.bottom, NULL, NULL, instance, NULL);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    MSG msg;
    HDC dc;
    long frame = 0;
    double next;
    DWORD wait;

    (void)previous; (void)command_line;
    SetProcessDPIAware();
    timeBeginPeriod(1);
    QueryPerformanceFrequency(&clock_freq);
    QueryPerformanceCounter(&clock_start);
    InitializeCriticalSection(&interrupt_lock);
    key_event = CreateEventA(NULL, FALSE, FALSE, NULL);
    port_enter_issue_folder();

    load_font8x8(font8x8);
    BIOS16(0x1A) = BIOS16(0x1C) = KBD_FIRST;
    vector[0x09] = bios_int9;
    vector[0x70] = bios_int70;
    vector[0x33] = bios_int70;                      /* anything but 0: a mouse driver is there */
    set_mode(3);
    open_window(instance);
    if (window == NULL)
        return 1;
    ShowWindow(window, show);
    SetForegroundWindow(window);

    start_clock();
    _beginthreadex(NULL, 0, timer_thread, NULL, 0, NULL);
    _beginthreadex(NULL, 0, dos_thread, NULL, 0, NULL);

    for (;;) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE))
            DispatchMessageA(&msg);
        /* a picture per frame, taken a while after the retrace, when all registers are set */
        next = frame + 0.25;
        if (now_frames() >= next) {
            dc = GetDC(window);
            paint(dc);
            ReleaseDC(window, dc);
            frame = (long)(now_frames() - 0.25) + 1;
            next = frame + 0.25;
        }
        next = (next - now_frames()) * 1000 / FRAME_RATE;
        wait = next > 1 ? (DWORD)next : 1;
        MsgWaitForMultipleObjects(0, NULL, FALSE, wait, QS_ALLINPUT);
    }
}

/* While another program of the issue runs only its window is seen. */
void dos_hide_window(int hide)
{
    ShowWindow(window, hide ? SW_HIDE : SW_SHOW);
    if (!hide)
        SetForegroundWindow(window);
}
