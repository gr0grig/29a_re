/* tinyptc_win32.c - TinyPTC (the pixel buffer library of the issue 5 intro) on GDI instead of DirectDraw */
#include <windows.h>
#include <mmsystem.h>
#include "../29a-5/intro/tinyptc.h"

#define FRAME_RATE 60           /* the original waited for the retrace of the full screen mode */

static HWND window;
static BITMAPINFO info;
static const void *picture;
static LARGE_INTEGER freq, next_frame;

static void paint(HDC dc)
{
    RECT r;
    int w, h, x, y;

    GetClientRect(window, &r);
    w = r.right * 3 > r.bottom * 4 ? r.bottom * 4 / 3 : r.right;
    h = w * 3 / 4;
    x = (r.right - w) / 2;
    y = (r.bottom - h) / 2;
    if (x > 0) {
        PatBlt(dc, 0, 0, x, r.bottom, BLACKNESS);
        PatBlt(dc, x + w, 0, r.right - x - w, r.bottom, BLACKNESS);
    }
    if (y > 0) {
        PatBlt(dc, 0, 0, r.right, y, BLACKNESS);
        PatBlt(dc, 0, y + h, r.right, r.bottom - y - h, BLACKNESS);
    }
    if (picture == NULL || w <= 0)
        return;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchDIBits(dc, x, y, w, h, 0, 0, info.bmiHeader.biWidth, -info.bmiHeader.biHeight, picture, &info,
                  DIB_RGB_COLORS, SRCCOPY);
}

static LRESULT CALLBACK window_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    PAINTSTRUCT ps;

    switch (msg) {
    case WM_PAINT:
        BeginPaint(w, &ps);
        paint(ps.hdc);
        EndPaint(w, &ps);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_KEYDOWN:
        if (wparam != VK_ESCAPE)
            return 0;
        /* fall through */
    case WM_CLOSE:
        ptc_close();
        ExitProcess(0);             /* as in the original: the caller is never told */
    }
    return DefWindowProcA(w, msg, wparam, lparam);
}

int ptc_open(char *title, int width, int height)
{
    WNDCLASSA wc;
    RECT work, r;
    int h;

    SetProcessDPIAware();
    timeBeginPeriod(1);
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.lpszClassName = title;
    RegisterClassA(&wc);

    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;

    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    h = (work.bottom - work.top) * 3 / 4 / height * height;     /* a whole multiple of the picture */
    if (h < height)
        h = height;
    SetRect(&r, 0, 0, h * width / height, h);
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    window = CreateWindowA(title, title, WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           work.left + (work.right - work.left - (r.right - r.left)) / 2,
                           work.top + (work.bottom - work.top - (r.bottom - r.top)) / 2,
                           r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&next_frame);
    return window != NULL;
}

int ptc_update(void *buffer)
{
    LARGE_INTEGER now;
    HDC dc;
    MSG msg;

    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE))
        DispatchMessageA(&msg);
    picture = buffer;
    dc = GetDC(window);
    paint(dc);
    ReleaseDC(window, dc);

    next_frame.QuadPart += freq.QuadPart / FRAME_RATE;
    for (;;) {
        QueryPerformanceCounter(&now);
        if (now.QuadPart >= next_frame.QuadPart)
            break;
        Sleep((next_frame.QuadPart - now.QuadPart) * 1000 / freq.QuadPart > 1);
    }
    if (now.QuadPart - next_frame.QuadPart > freq.QuadPart / 10)
        next_frame = now;                                       /* too slow, or the window was dragged */
    return 1;
}

void ptc_close(void)
{
    if (window != NULL)
        ShowWindow(window, SW_HIDE);
}
