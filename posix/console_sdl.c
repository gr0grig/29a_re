/* console_sdl.c - the 80x50 text screen of the issue 4 reader, see win32/console_win32.h */
#include "../win32/console_win32.h"
#include "../common/vga_fonts.inc"
#include "plat.h"

#define PIXELS_W (CONSOLE_W * 8)
#define PIXELS_H (CONSOLE_H * 8)

static CHAR_INFO shown[CONSOLE_W * CONSOLE_H];
static uint32_t pixels[PIXELS_W * PIXELS_H];
static int mouse_enabled;

BOOL console_open(const char *title, BOOL mouse)
{
    mouse_enabled = mouse;
    return plat_open(title, 960, 720);
}

void console_close(void) { }

void console_show(const CHAR_INFO *cells)
{
    static const uint32_t color[16] = {
        0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
        0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF
    };
    static int drawn;
    const unsigned char *glyph;
    const CHAR_INFO *c;
    uint32_t *p;
    int cell, x, y;

    if (drawn && memcmp(shown, cells, sizeof shown) == 0)
        return;
    drawn = 1;
    memcpy(shown, cells, sizeof shown);
    for (cell = 0; cell < CONSOLE_W * CONSOLE_H; cell++) {
        c = &shown[cell];
        glyph = rom_font8x8[(unsigned char)c->Char.AsciiChar];
        p = pixels + cell / CONSOLE_W * 8 * PIXELS_W + cell % CONSOLE_W * 8;
        for (y = 0; y < 8; y++, p += PIXELS_W)
            for (x = 0; x < 8; x++)
                p[x] = color[glyph[y] & 0x80 >> x ? c->Attributes & 15 : c->Attributes >> 4 & 15];
    }
    plat_present(pixels, PIXELS_W, PIXELS_H, 1);
}

static void key_record(INPUT_RECORD *input, int vk, int scan, int c)
{
    KEY_EVENT_RECORD *k = &input->Event.KeyEvent;

    input->EventType = KEY_EVENT;
    k->bKeyDown = TRUE;
    k->wRepeatCount = 1;
    k->wVirtualKeyCode = (WORD)vk;
    k->wVirtualScanCode = (WORD)scan;
    k->uChar.AsciiChar = (char)c;
}

static int read_mouse(const PlatEvent *e, INPUT_RECORD *input)
{
    static double last;
    static int last_button;
    MOUSE_EVENT_RECORD *m = &input->Event.MouseEvent;
    int w, h, pw, ph, x, y;

    plat_size(&w, &h);
    pw = w * 3 > h * 4 ? h * 4 / 3 : w;
    ph = pw * 3 / 4;
    x = e->x - (w - pw) / 2;
    y = e->y - (h - ph) / 2;
    if (!mouse_enabled || x < 0 || y < 0 || x >= pw || y >= ph)
        return 0;
    input->EventType = MOUSE_EVENT;
    m->dwMousePosition.X = (SHORT)(x * CONSOLE_W / pw);
    m->dwMousePosition.Y = (SHORT)(y * CONSOLE_H / ph);
    m->dwButtonState = (e->buttons & PB_LEFT ? FROM_LEFT_1ST_BUTTON_PRESSED : 0) |
                       (e->buttons & PB_RIGHT ? RIGHTMOST_BUTTON_PRESSED : 0);
    m->dwEventFlags = e->button == 0 ? MOUSE_MOVED : 0;
    if (e->button != 0 && (e->buttons & e->button)) {
        if (e->button == last_button && plat_now() - last < 0.5) {
            m->dwEventFlags = DOUBLE_CLICK;
            last_button = 0;
        } else {
            last_button = e->button;
        }
        last = plat_now();
    }
    return 1;
}

/* The character of a key is an event of its own behind it, but the reader wants both in one record.  So a key that may
 * have one is held back until its character, another event, or the next call without any event comes. */
BOOL console_read(INPUT_RECORD *input, DWORD timeout)
{
    static PlatEvent held, e;
    static int holding, waited, have;           /* have: e is not dealt with yet */

    if (timeout > 0)
        plat_yield((int)timeout);
    memset(input, 0, sizeof *input);
    for (;;) {
        if (!have && !(have = plat_event(&e))) {
            if (!holding || !waited++)
                return FALSE;
            holding = 0;
            key_record(input, held.vk, held.scan, 0);
            return TRUE;
        }
        if (holding && (e.type == PE_CHAR || (e.type == PE_KEY && e.down))) {
            holding = 0;
            key_record(input, held.vk, held.scan, e.type == PE_CHAR && e.ch < 256 ? e.ch : 0);
            have = e.type != PE_CHAR;
            return TRUE;
        }
        have = 0;
        switch (e.type) {
        case PE_CLOSE:
            input->EventType = FOCUS_EVENT;
            return TRUE;
        case PE_CHAR:
            if (e.ch > 255)
                break;
            key_record(input, 0, 0, e.ch);
            return TRUE;
        case PE_PASTE:                          /* the password "29A 2000" wants the digits of the number pad */
            if (e.ch > 255)
                break;
            key_record(input, e.ch >= '0' && e.ch <= '9' ? VK_NUMPAD0 + e.ch - '0' : e.ch >= 'a' && e.ch <= 'z' ? e.ch - 32 :
                              e.ch == ' ' || (e.ch >= 'A' && e.ch <= 'Z') ? e.ch : 0, 0, e.ch);
            return TRUE;
        case PE_KEY:
            if (!e.down)
                break;
            if (e.vk == VK_RETURN && (e.mods & PM_ALT)) {
                if (!e.repeat)
                    plat_full_screen();
                break;
            }
            if (e.vk == VK_SPACE || (e.vk >= '0' && e.vk <= 'Z') || (e.vk >= VK_NUMPAD0 && e.vk < VK_F1) || e.vk >= 0xBA) {
                held = e;
                holding = 1;
                waited = 0;
                break;
            }
            key_record(input, e.vk, e.scan, e.vk <= VK_ESCAPE ? e.vk : 0);
            return TRUE;
        case PE_MOUSE:
            if (read_mouse(&e, input))
                return TRUE;
            break;
        }
    }
}

/* The rest of <windows.h> that this reader needs from user.c */
void Sleep(DWORD ms) { plat_yield((int)ms); }

int MessageBoxA(HWND parent, LPCSTR text, LPCSTR title, UINT type)
{
    (void)parent; (void)type;
    fprintf(stderr, "%s: %s\n", title, text);
    return IDOK;
}

BOOL SetLayeredWindowAttributes(HWND w, COLORREF key, BYTE alpha, DWORD flags)
{
    (void)w; (void)key; (void)alpha; (void)flags;
    return FALSE;
}
