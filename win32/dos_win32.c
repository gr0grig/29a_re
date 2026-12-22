/*
 * dos_win32.c - shows the PC of common/dos_pc.c in a window and feeds it with keys, mouse and time.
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
#include <stdlib.h>
#include <string.h>
#include "../common/dos_pc.h"
#include "port_files.h"

#define FRAME_RATE    70.086

static HWND             window;
static HANDLE           key_event;
static CRITICAL_SECTION interrupt_lock;
static LARGE_INTEGER    clock_freq, clock_start;

double pc_seconds(void)
{
    LARGE_INTEGER t;

    QueryPerformanceCounter(&t);
    return (double)(t.QuadPart - clock_start.QuadPart) / (double)clock_freq.QuadPart;
}

void pc_local_time(int t[4])
{
    SYSTEMTIME now;

    GetLocalTime(&now);
    t[0] = now.wHour;
    t[1] = now.wMinute;
    t[2] = now.wSecond;
    t[3] = now.wMilliseconds;
}

void pc_sleep(unsigned ms)     { Sleep(ms); }
void pc_key_ready(void)        { SetEvent(key_event); }
void pc_wait_key(void)         { WaitForSingleObject(key_event, 20); }

void disable(void) { EnterCriticalSection(&interrupt_lock); }
void enable(void)  { LeaveCriticalSection(&interrupt_lock); }

void dos_idle(void)            { Sleep(1); }
void dos_sleep(unsigned ms)    { Sleep(ms); }

/* ------------------------------------------------------------------------ */
/* painting                                                                  */
/* ------------------------------------------------------------------------ */

static void paint(HDC dc)
{
    BITMAPINFO info;
    RECT r;
    int w, h, x, y, cw, ch;
    const u32 *picture = pc_picture(&w, &h);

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
/* threads and window                                                        */
/* ------------------------------------------------------------------------ */

static unsigned __stdcall timer_thread(void *unused)
{
    (void)unused;
    for (;;) {
        Sleep(1);
        pc_timers();
    }
}

/* A program that ends right after printing would take its text with it. */
static void wait_before_exit(void)
{
    if (pc_text_left()) {
        SetWindowTextA(window, "Press any key");
        pc_wait_any_key();
    }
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

static int lock_keys(void)
{
    return (GetKeyState(VK_SCROLL) & 1) | (GetKeyState(VK_NUMLOCK) & 1) << 1 | (GetKeyState(VK_CAPITAL) & 1) << 2;
}

static void mouse_message(int client_x, int client_y, int events, int button_mask, int pressed)
{
    RECT r;
    int w, h;

    GetClientRect(window, &r);
    w = r.right * 3 > r.bottom * 4 ? r.bottom * 4 / 3 : r.right;
    h = w * 3 / 4;
    if (w > 0 && h > 0)
        pc_mouse((client_x - (r.right - w) / 2) * 640 / w, (client_y - (r.bottom - h) / 2) * 400 / h,
                 events, button_mask, pressed);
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
        pc_key(lparam >> 16 & 0xFF, lparam >> 24 & 1, 1, lock_keys());
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        pc_key(lparam >> 16 & 0xFF, lparam >> 24 & 1, 0, lock_keys());
        return 0;
    case WM_KILLFOCUS:
        pc_release_keys();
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
        if (LOWORD(lparam) == HTCLIENT && pc_own_pointer()) {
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

    pc_start();
    open_window(instance);
    if (window == NULL)
        return 1;
    ShowWindow(window, show);
    SetForegroundWindow(window);

    _beginthreadex(NULL, 0, timer_thread, NULL, 0, NULL);
    _beginthreadex(NULL, 0, dos_thread, NULL, 0, NULL);

    for (;;) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE))
            DispatchMessageA(&msg);
        /* a picture per frame, taken a while after the retrace, when all registers are set */
        next = frame + 0.25;
        if (pc_frame() >= next) {
            dc = GetDC(window);
            paint(dc);
            ReleaseDC(window, dc);
            frame = (long)(pc_frame() - 0.25) + 1;
            next = frame + 0.25;
        }
        next = (next - pc_frame()) * 1000 / FRAME_RATE;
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
