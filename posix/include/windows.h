/*
 * windows.h - the part of Win32 that the readers of the issues 4 to 8 and the intro of issue 7 use.
 * Implemented by posix/kernel.c, user.c, gdi.c, controls.c and fonts.c on top of posix/plat.h.
 */
#ifndef POSIX_WINDOWS_H
#define POSIX_WINDOWS_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define WINAPI
#define CALLBACK
#define __cdecl
#define TRUE  1
#define FALSE 0
#define MAX_PATH 260

typedef int           BOOL, INT;
typedef unsigned char BYTE, *LPBYTE;
typedef uint16_t      WORD;
typedef int16_t       SHORT;
typedef uint32_t      DWORD, *LPDWORD, COLORREF, MMRESULT;
typedef int32_t       LONG, HRESULT;
typedef unsigned int  UINT;
typedef void          VOID, *LPVOID, *PVOID;
typedef char         *LPSTR;
typedef const char   *LPCSTR;
typedef intptr_t      LONG_PTR, INT_PTR, LPARAM, LRESULT;
typedef uintptr_t     DWORD_PTR, UINT_PTR, WPARAM;
typedef void         *HANDLE, *HINSTANCE, *HMODULE, *HGLOBAL, *HGDIOBJ, *HBRUSH, *HPEN, *HFONT, *HBITMAP, *HPALETTE;
typedef const void   *HRSRC, *HICON, *HCURSOR;
typedef int           HFILE;
typedef struct Wnd   *HWND;
typedef struct Dc    *HDC;
typedef struct Menu_ *HMENU;
typedef union LARGE_INTEGER { long long QuadPart; } LARGE_INTEGER;
typedef struct POINT { LONG x, y; } POINT;
typedef struct RECT  { LONG left, top, right, bottom; } RECT;

typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef INT_PTR (*DLGPROC)(HWND, UINT, WPARAM, LPARAM);
typedef void    (*FARPROC)(void);

#define LOWORD(l) ((WORD)((uintptr_t)(l) & 0xFFFF))
#define HIWORD(l) ((WORD)((uintptr_t)(l) >> 16 & 0xFFFF))
#define MAKELPARAM(a, b) ((LPARAM)(int32_t)((uint32_t)(WORD)(a) | (uint32_t)(WORD)(b) << 16))
#define MAKEWPARAM(a, b) ((WPARAM)((uint32_t)(WORD)(a) | (uint32_t)(WORD)(b) << 16))
#define ZeroMemory(p, n)    memset(p, 0, n)
#define CopyMemory(d, s, n) memcpy(d, s, n)
#define lstrcpyA            strcpy
#define FAILED(hr)          ((hr) < 0)

/* ---- kernel ---- */
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define HFILE_ERROR          (-1)
#define INVALID_FILE_SIZE    0xFFFFFFFFu
#define GENERIC_READ         0x80000000u
#define GENERIC_WRITE        0x40000000u
#define FILE_SHARE_READ      1
#define OPEN_EXISTING        3
#define FILE_ATTRIBUTE_NORMAL 0x80
#define OF_READ              0
#define PAGE_READONLY        2
#define PAGE_READWRITE       4
#define FILE_MAP_WRITE       2
#define FILE_MAP_READ        4
#define MEM_COMMIT           0x1000
#define MEM_RESERVE          0x2000
#define MEM_RELEASE          0x8000
typedef struct OFSTRUCT { char szPathName[128]; } OFSTRUCT;

HANDLE  CreateFileA(LPCSTR name, DWORD access, DWORD share, void *security, DWORD how, DWORD flags, HANDLE t);
HFILE   OpenFile(LPCSTR name, OFSTRUCT *of, UINT style);
BOOL    ReadFile(HANDLE file, void *buffer, DWORD size, DWORD *done, void *overlapped);
DWORD   GetFileSize(HANDLE file, DWORD *high);
HANDLE  CreateFileMappingA(HANDLE file, void *security, DWORD protect, DWORD high, DWORD low, LPCSTR name);
void   *MapViewOfFile(HANDLE mapping, DWORD access, DWORD high, DWORD low, size_t size);
BOOL    UnmapViewOfFile(const void *base);
BOOL    CloseHandle(HANDLE handle);
void   *VirtualAlloc(void *address, size_t size, DWORD type, DWORD protect);
BOOL    VirtualFree(void *address, size_t size, DWORD type);
DWORD   GetCurrentDirectoryA(DWORD size, char *buffer);
UINT    GetPrivateProfileIntA(LPCSTR section, LPCSTR key, int value, LPCSTR file);
DWORD   GetPrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR value, char *out, DWORD size, LPCSTR file);
BOOL    WritePrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR value, LPCSTR file);
HMODULE LoadLibraryA(LPCSTR name);
BOOL    FreeLibrary(HMODULE module);
HMODULE GetModuleHandleA(LPCSTR name);
FARPROC GetProcAddress(HMODULE module, LPCSTR name);
LPSTR   GetCommandLineA(void);
DWORD   GetTickCount(void);
DWORD   GetCurrentThreadId(void);
void    Sleep(DWORD ms);
BOOL    QueryPerformanceCounter(LARGE_INTEGER *value);
BOOL    QueryPerformanceFrequency(LARGE_INTEGER *value);

/* ---- resources ---- */
#define MAKEINTRESOURCEA(id) ((LPSTR)(uintptr_t)(WORD)(id))
#define RT_BITMAP  MAKEINTRESOURCEA(2)
#define RT_ICON    MAKEINTRESOURCEA(3)
#define RT_MENU    MAKEINTRESOURCEA(4)
#define RT_DIALOG  MAKEINTRESOURCEA(5)
#define RT_RCDATA  MAKEINTRESOURCEA(10)
HRSRC   FindResourceA(HMODULE module, LPCSTR name, LPCSTR type);
HGLOBAL LoadResource(HMODULE module, HRSRC resource);
void   *LockResource(HGLOBAL data);
DWORD   SizeofResource(HMODULE module, HRSRC resource);

/* ---- GDI ---- */
#define RGB(r, g, b) ((COLORREF)((BYTE)(r) | (BYTE)(g) << 8 | (DWORD)(BYTE)(b) << 16))
#define SRCCOPY   0x00CC0020u
#define SRCPAINT  0x00EE0086u
#define BLACKNESS 0x00000042u
#define TRANSPARENT 1
#define OPAQUE      2
#define RASTERCAPS  38
#define RC_PALETTE  0x100
#define PS_COSMETIC 0
#define BS_SOLID    0
#define DEFAULT_CHARSET 1
#define DT_CENTER     1
#define DT_VCENTER    4
#define DT_WORDBREAK  0x10
#define DT_SINGLELINE 0x20
#define DT_CALCRECT   0x400
#define DT_NOPREFIX   0x800
#define DT_HIDEPREFIX 0x100000
typedef struct RGBQUAD { BYTE rgbBlue, rgbGreen, rgbRed, rgbReserved; } RGBQUAD;
typedef struct PALETTEENTRY { BYTE peRed, peGreen, peBlue, peFlags; } PALETTEENTRY;
typedef struct LOGPALETTE { WORD palVersion, palNumEntries; PALETTEENTRY palPalEntry[1]; } LOGPALETTE;
typedef struct BITMAP {
    LONG bmType, bmWidth, bmHeight, bmWidthBytes;
    WORD bmPlanes, bmBitsPixel;
    void *bmBits;
} BITMAP;
typedef struct LOGBRUSH { UINT lbStyle; COLORREF lbColor; uintptr_t lbHatch; } LOGBRUSH;
typedef struct LOGFONTA {
    LONG lfHeight, lfWidth, lfEscapement, lfOrientation, lfWeight;
    BYTE lfItalic, lfUnderline, lfStrikeOut, lfCharSet, lfOutPrecision, lfClipPrecision, lfQuality, lfPitchAndFamily;
    char lfFaceName[32];
} LOGFONTA;

HDC      GetDC(HWND window);
int      ReleaseDC(HWND window, HDC dc);
HDC      CreateCompatibleDC(HDC dc);
BOOL     DeleteDC(HDC dc);
HBITMAP  CreateCompatibleBitmap(HDC dc, int width, int height);
HGDIOBJ  SelectObject(HDC dc, HGDIOBJ object);
BOOL     DeleteObject(HGDIOBJ object);
int      GetObjectA(HGDIOBJ object, int size, void *out);
UINT     GetDIBColorTable(HDC dc, UINT first, UINT count, RGBQUAD *out);
HPALETTE CreatePalette(const LOGPALETTE *palette);
HPALETTE CreateHalftonePalette(HDC dc);
HPALETTE SelectPalette(HDC dc, HPALETTE palette, BOOL background);
UINT     RealizePalette(HDC dc);
int      GetDeviceCaps(HDC dc, int index);
int      GetClipBox(HDC dc, RECT *rect);
BOOL     BitBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, DWORD rop);
BOOL     StretchBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh, DWORD rop);
HBRUSH   CreateSolidBrush(COLORREF color);
HBRUSH   CreateBrushIndirect(const LOGBRUSH *brush);
HPEN     ExtCreatePen(DWORD style, DWORD width, const LOGBRUSH *brush, DWORD count, const DWORD *dashes);
HFONT    CreateFontIndirectA(const LOGFONTA *font);
int      FillRect(HDC dc, const RECT *rect, HBRUSH brush);
BOOL     Rectangle(HDC dc, int left, int top, int right, int bottom);
BOOL     Ellipse(HDC dc, int left, int top, int right, int bottom);
BOOL     MoveToEx(HDC dc, int x, int y, POINT *old);
BOOL     LineTo(HDC dc, int x, int y);
COLORREF SetTextColor(HDC dc, COLORREF color);
COLORREF SetBkColor(HDC dc, COLORREF color);
int      SetBkMode(HDC dc, int mode);
BOOL     TextOutA(HDC dc, int x, int y, LPCSTR text, int length);
int      DrawTextA(HDC dc, LPCSTR text, int length, RECT *rect, UINT format);
BOOL     DrawIcon(HDC dc, int x, int y, HICON icon);

/* ---- user ---- */
#define WM_CREATE        0x0001
#define WM_DESTROY       0x0002
#define WM_SIZE          0x0005
#define WM_SETFOCUS      0x0007
#define WM_KILLFOCUS     0x0008
#define WM_ENABLE        0x000A
#define WM_SETTEXT       0x000C
#define WM_GETTEXT       0x000D
#define WM_PAINT         0x000F
#define WM_CLOSE         0x0010
#define WM_QUIT          0x0012
#define WM_ERASEBKGND    0x0014
#define WM_SHOWWINDOW    0x0018
#define WM_GETMINMAXINFO 0x0024
#define WM_SETFONT       0x0030
#define WM_GETFONT       0x0031
#define WM_NOTIFY        0x004E
#define WM_KEYDOWN       0x0100
#define WM_KEYUP         0x0101
#define WM_CHAR          0x0102
#define WM_SYSKEYDOWN    0x0104
#define WM_SYSKEYUP      0x0105
#define WM_INITDIALOG    0x0110
#define WM_COMMAND       0x0111
#define WM_SYSCOMMAND    0x0112
#define WM_TIMER         0x0113
#define WM_VSCROLL       0x0115
#define WM_MOUSEMOVE     0x0200
#define WM_LBUTTONDOWN   0x0201
#define WM_LBUTTONUP     0x0202
#define WM_LBUTTONDBLCLK 0x0203
#define WM_RBUTTONDOWN   0x0204
#define WM_RBUTTONUP     0x0205
#define WM_RBUTTONDBLCLK 0x0206
#define WM_MOUSEWHEEL    0x020A
#define WM_USER          0x0400

#define MK_LBUTTON 1
#define MK_RBUTTON 2
#define MK_SHIFT   4
#define MK_CONTROL 8

#define VK_BACK   0x08
#define VK_TAB    0x09
#define VK_RETURN 0x0D
#define VK_SHIFT  0x10
#define VK_CONTROL 0x11
#define VK_MENU   0x12
#define VK_ESCAPE 0x1B
#define VK_SPACE  0x20
#define VK_PRIOR  0x21
#define VK_NEXT   0x22
#define VK_END    0x23
#define VK_HOME   0x24
#define VK_LEFT   0x25
#define VK_UP     0x26
#define VK_RIGHT  0x27
#define VK_DOWN   0x28
#define VK_DELETE 0x2E
#define VK_NUMPAD0  0x60
#define VK_NUMPAD1  0x61
#define VK_NUMPAD2  0x62
#define VK_NUMPAD3  0x63
#define VK_NUMPAD4  0x64
#define VK_NUMPAD5  0x65
#define VK_NUMPAD6  0x66
#define VK_NUMPAD7  0x67
#define VK_NUMPAD8  0x68
#define VK_NUMPAD9  0x69
#define VK_ADD      0x6B
#define VK_SUBTRACT 0x6D
#define VK_F1     0x70
#define VK_F2     0x71
#define VK_F3     0x72
#define VK_F4     0x73
#define VK_F10    0x79

#define WS_OVERLAPPEDWINDOW 0x00CF0000u
#define WS_POPUP      0x80000000u
#define WS_CHILD      0x40000000u
#define WS_VISIBLE    0x10000000u
#define WS_DISABLED   0x08000000u
#define WS_CAPTION    0x00C00000u
#define WS_VSCROLL    0x00200000u
#define WS_SYSMENU    0x00080000u
#define WS_TABSTOP    0x00010000u
#define WS_EX_LAYERED 0x00080000u
#define DS_MODALFRAME 0x80
#define DS_CENTER     0x0800
#define SS_BITMAP     0x0E
#define BS_CENTER     0x300
#define BS_DEFPUSHBUTTON 1
#define ES_MULTILINE  0x0004
#define ES_PASSWORD   0x0020
#define ES_AUTOHSCROLL 0x0080
#define ES_READONLY   0x0800
#define CS_VREDRAW 1
#define CS_HREDRAW 2
#define CS_CLASSDC 0x40
#define GWLP_WNDPROC  (-4)
#define GWL_STYLE     (-16)
#define GWL_EXSTYLE   (-20)
#define GWLP_USERDATA (-21)
#define LWA_ALPHA 2

#define SW_HIDE          0
#define SW_SHOWNORMAL    1
#define SW_SHOWMINIMIZED 2
#define SW_SHOW          5
#define SW_RESTORE       9
#define SIZE_RESTORED  0
#define SIZE_MINIMIZED 1
#define SWP_NOSIZE     1
#define SWP_NOMOVE     2
#define SWP_NOZORDER   4
#define SWP_NOREDRAW   8
#define SWP_NOACTIVATE 16
#define SPI_GETWORKAREA 48
#define PM_NOREMOVE 0
#define PM_REMOVE   1
#define IDC_ARROW   MAKEINTRESOURCEA(32512)
#define IMAGE_BITMAP        0
#define LR_LOADFROMFILE     0x10
#define LR_DEFAULTSIZE      0x40
#define LR_CREATEDIBSECTION 0x2000

#define MB_OK              0
#define MB_ICONHAND        0x10
#define MB_ICONINFORMATION 0x40
#define MB_SYSTEMMODAL     0x1000
#define MB_SETFOREGROUND   0x10000
#define MB_TOPMOST         0x40000
#define IDOK     1
#define IDCANCEL 2
#define MF_STRING    0
#define MF_SEPARATOR 0x800
#define TPM_RETURNCMD 0x100
#define SC_CLOSE 0xF060

typedef struct MSG { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; } MSG;
typedef struct PAINTSTRUCT { HDC hdc; BOOL fErase; RECT rcPaint; } PAINTSTRUCT;
typedef struct MINMAXINFO { POINT ptReserved, ptMaxSize, ptMaxPosition, ptMinTrackSize, ptMaxTrackSize; } MINMAXINFO;
typedef struct NMHDR { HWND hwndFrom; UINT_PTR idFrom; UINT code; } NMHDR;
typedef struct WINDOWPLACEMENT { UINT length, flags, showCmd; RECT rcNormalPosition; } WINDOWPLACEMENT;
typedef struct WNDCLASSA {
    UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance;
    HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName, lpszClassName;
} WNDCLASSA;
typedef struct WNDCLASSEXA {
    UINT cbSize, style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance;
    HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName, lpszClassName; HICON hIconSm;
} WNDCLASSEXA;

WORD    RegisterClassA(const WNDCLASSA *wc);
WORD    RegisterClassExA(const WNDCLASSEXA *wc);
BOOL    UnregisterClassA(LPCSTR name, HINSTANCE instance);
HWND    CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h,
                        HWND parent, HMENU menu, HINSTANCE instance, void *param);
BOOL    DestroyWindow(HWND window);
LRESULT DefWindowProcA(HWND window, UINT msg, WPARAM wparam, LPARAM lparam);
LRESULT CallWindowProcA(WNDPROC proc, HWND window, UINT msg, WPARAM wparam, LPARAM lparam);
LRESULT SendMessageA(HWND window, UINT msg, WPARAM wparam, LPARAM lparam);
BOOL    PeekMessageA(MSG *msg, HWND window, UINT first, UINT last, UINT remove);
BOOL    GetMessageA(MSG *msg, HWND window, UINT first, UINT last);
BOOL    TranslateMessage(const MSG *msg);
LRESULT DispatchMessageA(const MSG *msg);
void    PostQuitMessage(int code);
UINT_PTR SetTimer(HWND window, UINT_PTR id, UINT ms, void *proc);
BOOL    KillTimer(HWND window, UINT_PTR id);
BOOL    ShowWindow(HWND window, int show);
BOOL    UpdateWindow(HWND window);
BOOL    IsWindowVisible(HWND window);
BOOL    EnableWindow(HWND window, BOOL enable);
HWND    SetFocus(HWND window);
BOOL    BringWindowToTop(HWND window);
BOOL    SetWindowPos(HWND window, HWND after, int x, int y, int w, int h, UINT flags);
BOOL    GetWindowPlacement(HWND window, WINDOWPLACEMENT *placement);
BOOL    SetWindowTextA(HWND window, LPCSTR text);
UINT    GetDlgItemTextA(HWND dialog, int id, char *out, int size);
LONG_PTR GetWindowLongPtrA(HWND window, int index);
LONG_PTR SetWindowLongPtrA(HWND window, int index, LONG_PTR value);
#define GetWindowLongA(w, i)    ((LONG)GetWindowLongPtrA(w, i))
#define SetWindowLongA(w, i, v) ((LONG)SetWindowLongPtrA(w, i, v))
BOOL    SetLayeredWindowAttributes(HWND window, COLORREF key, BYTE alpha, DWORD flags);
BOOL    GetClientRect(HWND window, RECT *rect);
BOOL    InvalidateRect(HWND window, const RECT *rect, BOOL erase);
BOOL    GetUpdateRect(HWND window, RECT *rect, BOOL erase);
HDC     BeginPaint(HWND window, PAINTSTRUCT *ps);
BOOL    EndPaint(HWND window, const PAINTSTRUCT *ps);
BOOL    GetCursorPos(POINT *point);
BOOL    ScreenToClient(HWND window, POINT *point);
int     ShowCursor(BOOL show);
BOOL    SetRect(RECT *rect, int left, int top, int right, int bottom);
BOOL    AdjustWindowRect(RECT *rect, DWORD style, BOOL menu);
#define MulDiv(a, b, c) ((int)(((long long)(a) * (b) + (c) / 2) / (c)))        /* not for negative numbers */
BOOL    SystemParametersInfoA(UINT action, UINT param, void *out, UINT ini);
HICON   LoadIconA(HINSTANCE instance, LPCSTR name);
HCURSOR LoadCursorA(HINSTANCE instance, LPCSTR name);
HANDLE  LoadImageA(HINSTANCE instance, LPCSTR name, UINT type, int w, int h, UINT flags);
INT_PTR DialogBoxParamA(HINSTANCE instance, LPCSTR name, HWND parent, DLGPROC proc, LPARAM param);
BOOL    EndDialog(HWND dialog, INT_PTR result);
int     MessageBoxA(HWND parent, LPCSTR text, LPCSTR title, UINT type);
BOOL    MessageBeep(UINT type);
HMENU   LoadMenuA(HINSTANCE instance, LPCSTR name);
HMENU   GetSubMenu(HMENU menu, int index);
HMENU   GetSystemMenu(HWND window, BOOL revert);
BOOL    AppendMenuA(HMENU menu, UINT flags, UINT_PTR id, LPCSTR text);
BOOL    DestroyMenu(HMENU menu);
int     TrackPopupMenu(HMENU menu, UINT flags, int x, int y, int reserved, HWND window, const RECT *rect);
#define SetProcessDPIAware() ((void)0)

/* ---- console structures (issue 4) ---- */
#define KEY_EVENT    1
#define MOUSE_EVENT  2
#define FOCUS_EVENT  16
#define MOUSE_MOVED  1
#define DOUBLE_CLICK 2
#define FROM_LEFT_1ST_BUTTON_PRESSED 1
#define RIGHTMOST_BUTTON_PRESSED     2
#define FOREGROUND_INTENSITY 8
typedef struct COORD { SHORT X, Y; } COORD;
typedef struct CHAR_INFO { union { WORD UnicodeChar; char AsciiChar; } Char; WORD Attributes; } CHAR_INFO;
typedef struct KEY_EVENT_RECORD {
    BOOL bKeyDown; WORD wRepeatCount, wVirtualKeyCode, wVirtualScanCode;
    union { WORD UnicodeChar; char AsciiChar; } uChar;
    DWORD dwControlKeyState;
} KEY_EVENT_RECORD;
typedef struct MOUSE_EVENT_RECORD {
    COORD dwMousePosition; DWORD dwButtonState, dwControlKeyState, dwEventFlags;
} MOUSE_EVENT_RECORD;
typedef struct INPUT_RECORD {
    WORD EventType;
    union { KEY_EVENT_RECORD KeyEvent; MOUSE_EVENT_RECORD MouseEvent; } Event;
} INPUT_RECORD;

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show);
#endif
