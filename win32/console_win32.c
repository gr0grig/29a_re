/* console_win32.c - see console_win32.h */
#include "console_win32.h"
#include <windowsx.h>
#include "font8x8.h"

#define PIXELS_W    (CONSOLE_W * 8)
#define PIXELS_H    (CONSOLE_H * 8)
#define QUEUE_SIZE  64
#define WM_SHOW_CELLS (WM_APP + 1)

static HWND     window;
static HANDLE   thread, ready, input_event;
static BOOL     mouse_enabled, full_screen;
static WINDOWPLACEMENT placement;
static CRITICAL_SECTION lock;                   /* cells, queue */
static CHAR_INFO shown[CONSOLE_W * CONSOLE_H];
static INPUT_RECORD queue[QUEUE_SIZE];
static int      queue_head, queue_count;
static unsigned char font[256][8];
static unsigned pixels[PIXELS_W * PIXELS_H];    /* window thread only */

static void put_input(const INPUT_RECORD *input)
{
    EnterCriticalSection(&lock);
    if (queue_count < QUEUE_SIZE)
        queue[(queue_head + queue_count++) % QUEUE_SIZE] = *input;
    LeaveCriticalSection(&lock);
    SetEvent(input_event);
}

static RECT picture_rect(HWND wnd)              /* 4:3, centred */
{
    RECT r;
    int w, h;

    GetClientRect(wnd, &r);
    w = r.right;
    h = r.bottom;
    if (w * 3 > h * 4)
        w = h * 4 / 3;
    else
        h = w * 3 / 4;
    r.left = (r.right - w) / 2;
    r.top = (r.bottom - h) / 2;
    r.right = r.left + w;
    r.bottom = r.top + h;
    return r;
}

static void put_mouse(HWND wnd, LPARAM where, DWORD buttons, DWORD flags)
{
    INPUT_RECORD input;
    RECT r = picture_rect(wnd);
    POINT p;

    p.x = GET_X_LPARAM(where);
    p.y = GET_Y_LPARAM(where);
    if (!mouse_enabled || !PtInRect(&r, p))
        return;
    ZeroMemory(&input, sizeof input);
    input.EventType = MOUSE_EVENT;
    input.Event.MouseEvent.dwMousePosition.X = (SHORT)((p.x - r.left) * CONSOLE_W / (r.right - r.left));
    input.Event.MouseEvent.dwMousePosition.Y = (SHORT)((p.y - r.top) * CONSOLE_H / (r.bottom - r.top));
    input.Event.MouseEvent.dwButtonState = buttons;
    input.Event.MouseEvent.dwEventFlags = flags;
    put_input(&input);
}

static void put_key(WPARAM key, LPARAM data)
{
    INPUT_RECORD input;
    BYTE state[256];
    WORD c = 0;

    ZeroMemory(&input, sizeof input);
    input.EventType = KEY_EVENT;
    input.Event.KeyEvent.bKeyDown = TRUE;
    input.Event.KeyEvent.wRepeatCount = 1;
    input.Event.KeyEvent.wVirtualKeyCode = (WORD)key;
    input.Event.KeyEvent.wVirtualScanCode = (WORD)(data >> 16 & 0xFF);
    GetKeyboardState(state);
    if (ToAscii((UINT)key, (UINT)(data >> 16 & 0xFF), state, &c, 0) == 1)
        input.Event.KeyEvent.uChar.AsciiChar = (char)c;
    put_input(&input);
}

static void toggle_full_screen(HWND wnd)
{
    MONITORINFO monitor;

    full_screen = !full_screen;
    if (full_screen) {
        placement.length = sizeof placement;
        GetWindowPlacement(wnd, &placement);
        monitor.cbSize = sizeof monitor;
        GetMonitorInfoA(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), &monitor);
        SetWindowLongPtrA(wnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(wnd, HWND_TOP, monitor.rcMonitor.left, monitor.rcMonitor.top,
                     monitor.rcMonitor.right - monitor.rcMonitor.left,
                     monitor.rcMonitor.bottom - monitor.rcMonitor.top, SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrA(wnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPlacement(wnd, &placement);
        SetWindowPos(wnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
}

static void paint(HWND wnd, HDC dc)
{
    static const unsigned color[16] = {
        0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
        0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF
    };
    BITMAPINFO info;
    RECT r = picture_rect(wnd), all;
    CHAR_INFO *c;
    unsigned *p, ink, paper;
    const unsigned char *glyph;
    int cell, x, y;

    EnterCriticalSection(&lock);
    for (cell = 0; cell < CONSOLE_W * CONSOLE_H; cell++) {
        c = &shown[cell];
        glyph = font[(unsigned char)c->Char.AsciiChar];
        ink = color[c->Attributes & 15];
        paper = color[c->Attributes >> 4 & 15];
        p = pixels + cell / CONSOLE_W * 8 * PIXELS_W + cell % CONSOLE_W * 8;
        for (y = 0; y < 8; y++, p += PIXELS_W)
            for (x = 0; x < 8; x++)
                p[x] = glyph[y] & 0x80 >> x ? ink : paper;
    }
    LeaveCriticalSection(&lock);

    ZeroMemory(&info, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = PIXELS_W;
    info.bmiHeader.biHeight = -PIXELS_H;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    GetClientRect(wnd, &all);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchDIBits(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, 0, 0, PIXELS_W, PIXELS_H,
                  pixels, &info, DIB_RGB_COLORS, SRCCOPY);
    ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);
    FillRect(dc, &all, GetStockObject(BLACK_BRUSH));
}

static LRESULT CALLBACK window_proc(HWND wnd, UINT message, WPARAM wp, LPARAM lp)
{
    PAINTSTRUCT ps;
    INPUT_RECORD input;
    DWORD buttons = (wp & MK_LBUTTON ? FROM_LEFT_1ST_BUTTON_PRESSED : 0) |
                    (wp & MK_RBUTTON ? RIGHTMOST_BUTTON_PRESSED : 0);

    switch (message) {
    case WM_SHOW_CELLS:
        InvalidateRect(wnd, NULL, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        InvalidateRect(wnd, NULL, FALSE);
        return 0;
    case WM_PAINT:
        BeginPaint(wnd, &ps);
        paint(wnd, ps.hdc);
        EndPaint(wnd, &ps);
        return 0;
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN) {
            toggle_full_screen(wnd);
            return 0;
        }
        break;
    case WM_SYSCHAR:
        if (wp == VK_RETURN)
            return 0;
        break;
    case WM_KEYDOWN:
        put_key(wp, lp);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
        put_mouse(wnd, lp, buttons, 0);
        return 0;
    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDBLCLK:
        put_mouse(wnd, lp, buttons, DOUBLE_CLICK);
        return 0;
    case WM_MOUSEMOVE:
        put_mouse(wnd, lp, buttons, MOUSE_MOVED);
        return 0;
    case WM_CLOSE:                              /* the reader ends with a FOCUS_EVENT, see console_read */
        ZeroMemory(&input, sizeof input);
        input.EventType = FOCUS_EVENT;
        put_input(&input);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(wnd, message, wp, lp);
}

static DWORD WINAPI window_thread(LPVOID title)
{
    WNDCLASSA wc;
    RECT r = { 0, 0, 960, 720 }, area;
    MSG msg;

    ZeroMemory(&wc, sizeof wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = window_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.hIcon = LoadIconA(NULL, (LPCSTR)IDI_APPLICATION);
    wc.lpszClassName = "TextScreen";
    RegisterClassA(&wc);
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &area, 0);
    if (r.bottom - r.top > area.bottom - area.top) {
        r.left = r.top = 0;
        r.right = 640;
        r.bottom = 480;
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    }
    OffsetRect(&r, (area.left + area.right - r.left - r.right) / 2, (area.top + area.bottom - r.top - r.bottom) / 2);
    window = CreateWindowExA(0, "TextScreen", title, WS_OVERLAPPEDWINDOW, r.left, r.top,
                             r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    if (window != NULL) {
        ShowWindow(window, SW_SHOWNORMAL);
        SetForegroundWindow(window);
    }
    SetEvent(ready);
    while (window != NULL && GetMessageA(&msg, NULL, 0, 0) > 0)
        DispatchMessageA(&msg);
    return 0;
}

BOOL console_open(const char *title, BOOL mouse)
{
    InitializeCriticalSection(&lock);
    ready = CreateEventA(NULL, TRUE, FALSE, NULL);
    input_event = CreateEventA(NULL, FALSE, FALSE, NULL);
    mouse_enabled = mouse;
    load_font8x8(font);
    thread = CreateThread(NULL, 0, window_thread, (LPVOID)title, 0, NULL);
    if (thread == NULL)
        return FALSE;
    WaitForSingleObject(ready, INFINITE);
    return window != NULL;
}

void console_close(void)
{
    if (thread == NULL)
        return;
    if (window != NULL)
        PostThreadMessageA(GetThreadId(thread), WM_QUIT, 0, 0);
    WaitForSingleObject(thread, 2000);
    CloseHandle(thread);
    thread = NULL;
}

void console_show(const CHAR_INFO *cells)
{
    BOOL changed;

    EnterCriticalSection(&lock);
    changed = memcmp(shown, cells, sizeof shown) != 0;
    if (changed)
        CopyMemory(shown, cells, sizeof shown);
    LeaveCriticalSection(&lock);
    if (changed)
        PostMessageA(window, WM_SHOW_CELLS, 0, 0);
}

BOOL console_read(INPUT_RECORD *input, DWORD timeout)
{
    BOOL found;

    WaitForSingleObject(input_event, timeout);
    EnterCriticalSection(&lock);
    found = queue_count > 0;
    if (found) {
        *input = queue[queue_head];
        queue_head = (queue_head + 1) % QUEUE_SIZE;
        queue_count--;
    }
    if (queue_count > 0)
        SetEvent(input_event);
    LeaveCriticalSection(&lock);
    return found;
}
