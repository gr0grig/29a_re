/* window.c - window class wrapper and message pump. */
#include <string.h>
#include "intro.h"

/* 0040419d (constructor) */
Window *Window_Create(const char *class_name, WNDPROC wndproc)
{
    Window *w = (Window *)NEW(sizeof *w);
    WNDCLASSEXA wc;

    if (w == NULL)
        return NULL;
    if (class_name == NULL)
        class_name = "wndclassdefault";
    strcpy(w->class_name, class_name);

    wc.cbSize        = sizeof wc;
    wc.style         = CS_CLASSDC;
    wc.lpfnWndProc   = wndproc;
    wc.cbClsExtra    = 0;
    wc.cbWndExtra    = 0;
    wc.hInstance     = GetModuleHandleA(NULL);
    wc.hIcon         = NULL;
    wc.hCursor       = NULL;
    wc.hbrBackground = NULL;
    wc.lpszMenuName  = NULL;
    wc.hIconSm       = NULL;
    wc.lpszClassName = w->class_name;
    RegisterClassExA(&wc);
    return w;
}

/* 00404213, 00404233 */
void Window_Destroy(Window *w)
{
    Mem_Free(w);
}

/* 0040423a */
HWND Window_Open(Window *w, const char *title, int width, int height)
{
    RECT work, r;
    int h;

    /* the largest multiple of a third of the picture that leaves some room on the desktop */
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    h = (work.bottom - work.top) * 3 / 4 / (height / 3) * (height / 3);
    if (h < height)
        h = height;
    SetRect(&r, 0, 0, h * width / height, h);
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    return CreateWindowExA(0, w->class_name, title, WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           work.left + (work.right - work.left - (r.right - r.left)) / 2,
                           work.top + (work.bottom - work.top - (r.bottom - r.top)) / 2,
                           r.right - r.left, r.bottom - r.top,
                           NULL, NULL, GetModuleHandleA(NULL), NULL);
}

/* 00404276: handles at most one message */
int Window_PumpMessage(void)
{
    MSG msg;

    memset(&msg, 0, sizeof msg);
    if (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return msg.message == WM_QUIT ? -1 : 0;
}
