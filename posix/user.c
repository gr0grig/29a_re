/*
 * user.c - windows, messages, dialogs and menus for posix/include/windows.h.
 *
 * The first captioned top level window fills the SDL window (or the canvas); dialogs, message boxes and menus lie on top
 * of it.  Every top level window has a surface of its own, on which its child windows draw too; compose() puts
 * them together.  There is one thread: messages are fetched, and the picture is shown, whenever somebody waits.
 */
#include "miniwin.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MAX_CLASSES 24
#define MAX_TIMERS  16
#define QUEUE_SIZE  256
#define BORDER      3                           /* of a dialog */
#define CAPTION     19
#define WM_MOUSELEAVE_ 0x02A3

static Class    classes[MAX_CLASSES];
static HWND     tops, main_wnd, focus, capture_wnd, hover, modal;
static MSG      queue[QUEUE_SIZE];
static int      queue_head, queue_count;
static int      quit, quit_code, changed, direct;
static struct { HWND w; UINT_PTR id; double due, period; } timers[MAX_TIMERS];
static POINT    mouse;
static int      mouse_buttons;
static Surface  screen;

void dirty(void)                { changed = 1; }
HWND focus_window(void)         { return focus; }
HWND captured(void)             { return capture_wnd; }
void capture(HWND w)            { capture_wnd = w; }
int  key_mods(void)             { return plat_mods(); }
void port_direct_output(void)   { direct = 1; }         /* d3d9_soft.c shows its pictures itself */

BOOL SetRect(RECT *r, int left, int top, int right, int bottom)
{
    r->left = left;
    r->top = top;
    r->right = right;
    r->bottom = bottom;
    return TRUE;
}

static int intersect(RECT *r, int l, int t, int right, int b)
{
    r->left = MAX(r->left, l);
    r->top = MAX(r->top, t);
    r->right = MIN(r->right, right);
    r->bottom = MIN(r->bottom, b);
    return r->left < r->right && r->top < r->bottom;
}

/* ------------------------------------------------------------------------ */
/* window tree                                                               */
/* ------------------------------------------------------------------------ */

static int alive(HWND w)        { return w != NULL && w->cls != NULL; }
static int client_width(HWND w) { return MAX(0, w->w - (w->bar.shown ? SCROLL_W : 0)); }

static HWND top_of(HWND w)
{
    while (w->style & WS_CHILD)
        w = w->parent;
    return w;
}

BOOL IsWindowVisible(HWND w)
{
    for (; alive(w); w = w->parent) {
        if (!(w->style & WS_VISIBLE))
            return FALSE;
        if (!(w->style & WS_CHILD))
            return TRUE;
    }
    return FALSE;
}

/* Position in the surface of the top level window */
static POINT origin(HWND w)
{
    POINT p = { 0, 0 };

    for (; w->style & WS_CHILD; w = w->parent) {
        p.x += w->x;
        p.y += w->y;
    }
    return p;
}

static HDC window_dc(HWND w, int with_bar)
{
    HWND top = top_of(w), p;
    POINT o = origin(w), q;
    RECT clip;

    SetRect(&clip, 0, 0, top->surface.w, top->surface.h);
    for (p = w; ; p = p->parent) {
        q = origin(p);
        intersect(&clip, q.x, q.y, q.x + (p == w && with_bar ? p->w : client_width(p)), q.y + p->h);
        if (!(p->style & WS_CHILD))
            break;
    }
    if (!IsWindowVisible(w) || clip.right < clip.left || clip.bottom < clip.top)
        SetRect(&clip, 0, 0, 0, 0);
    return dc_new(&top->surface, o.x, o.y, &clip);
}

HDC GetDC(HWND w)               { return alive(w) ? window_dc(w, 0) : dc_new(NULL, 0, 0, NULL); }
int ReleaseDC(HWND w, HDC dc)   { (void)w; free(dc); return 1; }

static void invalidate(HWND w, const RECT *rect, int erase)
{
    RECT r, c;
    HWND k;

    if (!alive(w) || !(w->style & WS_VISIBLE))
        return;
    if (rect != NULL)
        r = *rect;
    else
        SetRect(&r, 0, 0, client_width(w), w->h);
    if (!intersect(&r, 0, 0, client_width(w), w->h))
        return;
    if (w->invalid) {
        w->update.left = MIN(w->update.left, r.left);
        w->update.top = MIN(w->update.top, r.top);
        w->update.right = MAX(w->update.right, r.right);
        w->update.bottom = MAX(w->update.bottom, r.bottom);
    } else {
        w->update = r;
    }
    w->invalid = 1;
    w->erase |= erase;
    for (k = w->child; k != NULL; k = k->next) {        /* no window here has WS_CLIPCHILDREN */
        SetRect(&c, r.left - k->x, r.top - k->y, r.right - k->x, r.bottom - k->y);
        invalidate(k, &c, erase);
    }
}

BOOL InvalidateRect(HWND w, const RECT *rect, BOOL erase)
{
    if (w == NULL)
        for (w = tops; w != NULL; w = w->next)
            invalidate(w, NULL, TRUE);
    else
        invalidate(w, rect, erase);
    return TRUE;
}

static void invalidate_place(HWND w)            /* what is or was behind a child window */
{
    RECT r;

    if (!(w->style & WS_CHILD)) {
        dirty();
        return;
    }
    SetRect(&r, w->x, w->y, w->x + w->w, w->y + w->h);
    invalidate(w->parent, &r, TRUE);
}

BOOL GetUpdateRect(HWND w, RECT *rect, BOOL erase)
{
    (void)erase;
    if (w->invalid)
        *rect = w->update;
    else
        SetRect(rect, 0, 0, 0, 0);
    return w->invalid;
}

HDC BeginPaint(HWND w, PAINTSTRUCT *ps)
{
    int erase = w->erase;

    ps->rcPaint = w->update;
    w->invalid = w->erase = 0;
    ps->hdc = GetDC(w);
    ps->fErase = erase && SendMessageA(w, WM_ERASEBKGND, (WPARAM)ps->hdc, 0) == 0;
    return ps->hdc;
}

BOOL EndPaint(HWND w, const PAINTSTRUCT *ps) { ReleaseDC(w, ps->hdc); return TRUE; }

static void resize_surface(HWND w)
{
    if (w->surface.pixels != NULL && w->surface.w == w->w && w->surface.h == w->h)
        return;
    free(w->surface.pixels);
    w->surface.w = MAX(w->w, 1);
    w->surface.h = MAX(w->h, 1);
    w->surface.pixels = calloc((size_t)w->surface.w * w->surface.h, 4);
}

static void send_size(HWND w)
{
    w->sized = 1;
    SendMessageA(w, WM_SIZE, SIZE_RESTORED, MAKELPARAM(client_width(w), w->h));
}

/* ------------------------------------------------------------------------ */
/* scroll bars                                                               */
/* ------------------------------------------------------------------------ */

static void bar_grip(HWND w, int *top, int *size)
{
    int track = w->h - 2 * SCROLL_W, range = w->bar.max - w->bar.page;

    *size = range <= 0 ? track : MIN(track, MAX(8, (int)((long long)track * w->bar.page / w->bar.max)));
    *top = SCROLL_W + (range <= 0 ? 0 : (int)((long long)(track - *size) * w->bar.pos / range));
}

static void draw_button_face(HDC dc, int l, int t, int r, int b, int down)
{
    dc_fill(dc, l, t, r, b, COLOR_FACE);
    if (down) {
        dc_frame(dc, l, t, r, b, COLOR_SHADOW, COLOR_SHADOW);
    } else {
        dc_frame(dc, l, t, r, b, COLOR_LIGHT, COLOR_DARK);
        dc_frame(dc, l + 1, t + 1, r - 1, b - 1, COLOR_FACE, COLOR_SHADOW);
    }
}

static void draw_bar(HWND w)
{
    HDC dc;
    int x = w->w - SCROLL_W, top, size, i;

    if (!w->bar.shown || !IsWindowVisible(w))
        return;
    dc = window_dc(w, 1);
    dc_fill(dc, x, 0, w->w, w->h, RGB(234, 231, 227));
    draw_button_face(dc, x, 0, w->w, SCROLL_W, 0);
    draw_button_face(dc, x, w->h - SCROLL_W, w->w, w->h, 0);
    for (i = 0; i < 4; i++) {
        dc_fill(dc, x + 7 - i, 6 + i, x + 8 + i, 7 + i, 0);
        dc_fill(dc, x + 7 - i, w->h - 7 - i, x + 8 + i, w->h - 6 - i, 0);
    }
    if (w->bar.max > w->bar.page) {
        bar_grip(w, &top, &size);
        draw_button_face(dc, x, top, w->w, top + size, 0);
    }
    ReleaseDC(w, dc);
}

void scroll_set(HWND w, int shown, int pos, int page, int max)
{
    int resized = shown != w->bar.shown;

    w->bar.shown = shown;
    w->bar.page = page;
    w->bar.max = max;
    w->bar.pos = MAX(0, MIN(pos, max - page));
    if (resized)
        invalidate(w, NULL, TRUE);
    draw_bar(w);
}

static void bar_to(HWND w, int pos)
{
    pos = MAX(0, MIN(pos, w->bar.max - w->bar.page));
    if (pos != w->bar.pos)
        SendMessageA(w, WM_VSCROLL, 0, pos);
}

static void bar_mouse(HWND w, int y, int down)
{
    int top, size, track = w->h - 2 * SCROLL_W;

    bar_grip(w, &top, &size);
    if (w->bar.drag) {
        if (track > size)
            bar_to(w, (int)(((long long)(y - w->bar.grip - SCROLL_W) * (w->bar.max - w->bar.page) + (track - size) / 2)
                            / (track - size)));
    } else if (down) {
        if (y < SCROLL_W)
            bar_to(w, w->bar.pos - 1);
        else if (y >= w->h - SCROLL_W)
            bar_to(w, w->bar.pos + 1);
        else if (y < top)
            bar_to(w, w->bar.pos - w->bar.page);
        else if (y >= top + size)
            bar_to(w, w->bar.pos + w->bar.page);
        else {
            w->bar.drag = 1;
            w->bar.grip = y - top;
        }
    }
}

/* ------------------------------------------------------------------------ */
/* the picture                                                               */
/* ------------------------------------------------------------------------ */

static void draw_caption(HDC dc, int l, int t, int r, const char *title)
{
    int x, k, w = r - l;

    for (x = l; x < r; x++) {
        k = (x - l) * 256 / w;
        dc_fill(dc, x, t, x + 1, t + CAPTION - 1, RGB(10 + 156 * k / 256, 36 + 166 * k / 256, 106 + 134 * k / 256));
    }
    SelectObject(dc, font_ui(1));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutA(dc, l + 3, t + 2, title, (int)strlen(title));
    draw_button_face(dc, r - 18, t + 2, r - 2, t + 16, 0);
    for (x = 0; x < 7; x++) {
        dc_fill(dc, r - 14 + x, t + 5 + x, r - 12 + x, t + 6 + x, 0);
        dc_fill(dc, r - 14 + x, t + 11 - x, r - 12 + x, t + 12 - x, 0);
    }
}

static void compose(void)
{
    int w, h, x, y, k;
    uint32_t *d, s;
    RECT all;
    HWND t;
    HDC dc;

    changed = 0;
    if (direct || main_wnd == NULL)
        return;
    plat_size(&w, &h);
    if (w < 1 || h < 1)
        return;
    if (screen.w != w || screen.h != h) {
        free(screen.pixels);
        screen.w = w;
        screen.h = h;
        screen.pixels = malloc((size_t)w * h * 4);
    }
    memset(screen.pixels, 0, (size_t)w * h * 4);
    SetRect(&all, 0, 0, w, h);
    for (t = tops; t != NULL; t = t->next) {
        if (!(t->style & WS_VISIBLE) || t->surface.pixels == NULL)
            continue;
        if (t->caption) {
            dc = dc_new(&screen, t->x, t->y, &all);
            dc_fill(dc, -BORDER, -BORDER - CAPTION, t->w + BORDER, t->h + BORDER, COLOR_FACE);
            dc_frame(dc, -BORDER, -BORDER - CAPTION, t->w + BORDER, t->h + BORDER, COLOR_FACE, COLOR_DARK);
            dc_frame(dc, 1 - BORDER, 1 - BORDER - CAPTION, t->w + BORDER - 1, t->h + BORDER - 1, COLOR_LIGHT, COLOR_SHADOW);
            draw_caption(dc, 0, -CAPTION, t->w, t->text);
            DeleteDC(dc);
        }
        for (y = MAX(0, -t->y); y < t->surface.h && y + t->y < h; y++)
            for (x = MAX(0, -t->x); x < t->surface.w && x + t->x < w; x++) {
                d = &screen.pixels[(y + t->y) * w + x + t->x];
                s = t->surface.pixels[y * t->surface.w + x];
                k = t->alpha;
                *d = k == 255 ? s : (s >> 16 & 255) * k / 255 << 16 | (s >> 8 & 255) * k / 255 << 8 | (s & 255) * k / 255;
            }
    }
    changed = 0;
    plat_present(screen.pixels, w, h, 0);
}

/* ------------------------------------------------------------------------ */
/* input                                                                     */
/* ------------------------------------------------------------------------ */

static void post(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    MSG *m;

    if (queue_count == QUEUE_SIZE || !alive(w))
        return;
    m = &queue[(queue_head + queue_count++) % QUEUE_SIZE];
    memset(m, 0, sizeof *m);
    m->hwnd = w;
    m->message = msg;
    m->wParam = wparam;
    m->lParam = lparam;
    m->pt = mouse;
}

/* The enabled window at a place of its parent's client area.  Labels let the mouse through. */
static HWND child_at(HWND w, int x, int y)
{
    HWND k;

    for (k = w->child; k != NULL; k = k->next)
        if ((k->style & (WS_VISIBLE | WS_DISABLED)) == WS_VISIBLE && strcasecmp(k->cls->name, "STATIC") != 0 &&
            x >= k->x && x < k->x + k->w && y >= k->y && y < k->y + k->h)
            return child_at(k, x - k->x, y - k->y);
    return w;
}

static HWND window_at(int x, int y)
{
    HWND t, found = NULL;

    for (t = tops; t != NULL; t = t->next)
        if ((t->style & WS_VISIBLE) && x >= t->x && x < t->x + t->w && y >= t->y && y < t->y + t->h)
            found = t;
    if (found == NULL || (modal != NULL && found != modal))
        return NULL;
    return child_at(found, x - found->x, y - found->y);
}

static void mouse_event(const PlatEvent *e)
{
    static double last_time;
    static POINT last;
    static int last_button;
    static HWND last_wnd;
    HWND w, t;
    POINT o;
    int down = (e->buttons & e->button) != 0, twice, x, y;
    UINT msg;
    WPARAM keys = (e->buttons & PB_LEFT ? MK_LBUTTON : 0) | (e->buttons & PB_RIGHT ? MK_RBUTTON : 0) |
                  (e->mods & PM_SHIFT ? MK_SHIFT : 0) | (e->mods & PM_CTRL ? MK_CONTROL : 0);

    mouse.x = e->x;
    mouse.y = e->y;
    mouse_buttons = e->buttons;
    w = alive(capture_wnd) ? capture_wnd : window_at(e->x, e->y);
    if (hover != w) {
        if (alive(hover))
            post(hover, WM_MOUSELEAVE_, 0, 0);
        hover = w;
    }
    if (w == NULL) {
        t = modal;
        if (t != NULL && e->button == PB_LEFT && down && t->caption && e->x >= t->x + t->w - 18 && e->x < t->x + t->w &&
            e->y >= t->y - CAPTION && e->y < t->y)
            post(t, WM_CLOSE, 0, 0);
        else if (t != NULL && down && strcmp(t->cls->name, "#menu") == 0)
            post(t, WM_CLOSE, 0, 0);
        return;
    }
    o = origin(w);
    t = top_of(w);
    x = e->x - t->x - o.x;
    y = e->y - t->y - o.y;
    if (w->bar.shown && (w->bar.drag || (x >= client_width(w) && capture_wnd == NULL))) {
        if (e->button == PB_LEFT && !down) {
            w->bar.drag = 0;
            capture(NULL);
        } else if (w->bar.drag || (e->button == PB_LEFT && down)) {
            bar_mouse(w, y, down && e->button);
            if (w->bar.drag)
                capture(w);
        }
        return;
    }
    if (e->button == 0) {
        post(w, WM_MOUSEMOVE, keys, MAKELPARAM(x, y));
        return;
    }
    msg = e->button == PB_LEFT ? WM_LBUTTONDOWN : WM_RBUTTONDOWN;
    if (down) {
        twice = w == last_wnd && e->button == last_button && plat_now() - last_time < 0.5 &&
                abs(e->x - last.x) <= 4 && abs(e->y - last.y) <= 4;
        last_wnd = twice ? NULL : w;
        last_button = e->button;
        last_time = plat_now();
        last = mouse;
        post(w, msg + (twice && !w->cls->own ? 2 : 0), keys, MAKELPARAM(x, y));
    } else {
        post(w, msg + 1, keys, MAKELPARAM(x, y));
    }
}

static HWND key_target(void)
{
    HWND w = alive(focus) ? focus : modal != NULL ? modal : main_wnd;

    return modal != NULL && alive(w) && top_of(w) != modal ? modal : w;
}

static void system_menu(void);

static void gather(void)
{
    PlatEvent e;
    LPARAM data;
    int w, h;
    HWND t;

    while (plat_event(&e)) {
        switch (e.type) {
        case PE_KEY:
            if (modal == NULL && e.down && (e.vk == VK_F10 || (e.vk == VK_SPACE && (e.mods & PM_ALT)))) {
                system_menu();
                break;
            }
            if (e.vk == VK_RETURN && (e.mods & PM_ALT)) {
                if (e.down && !e.repeat)
                    plat_full_screen();
                break;
            }
            data = 1 | e.scan << 16 | e.extended << 24 | (e.down ? 0 : 3 << 30);
            post(key_target(), (e.mods & PM_ALT ? WM_SYSKEYDOWN : WM_KEYDOWN) + !e.down, e.vk, data);
            break;
        case PE_CHAR:
            if (e.ch < 256)
                post(key_target(), WM_CHAR, e.ch, 1);
            break;
        case PE_PASTE:                          /* not where letters are commands */
            t = key_target();
            if (alive(t) && strcasecmp(t->cls->name, "EDIT") == 0 && e.ch < 256)
                post(t, WM_CHAR, e.ch, 1);
            break;
        case PE_MOUSE:
            mouse_event(&e);
            break;
        case PE_WHEEL:
            t = window_at(mouse.x, mouse.y);
            if (t == NULL || !t->bar.shown)
                t = key_target();
            post(t, WM_MOUSEWHEEL, MAKEWPARAM(0, e.wheel * 40), MAKELPARAM(mouse.x, mouse.y));
            break;
        case PE_SIZE:
            plat_size(&w, &h);
            if (alive(main_wnd) && w > 0 && h > 0 && (main_wnd->w != w || main_wnd->h != h)) {
                main_wnd->w = w;
                main_wnd->h = h;
                resize_surface(main_wnd);
                if (main_wnd->style & WS_VISIBLE)
                    send_size(main_wnd);
                invalidate(main_wnd, NULL, TRUE);
            }
            dirty();
            break;
        case PE_CLOSE:
            if (modal != NULL)
                post(modal, WM_CLOSE, 0, 0);
            else
                post(main_wnd, WM_SYSCOMMAND, SC_CLOSE, 0);
            break;
        }
    }
}

void pump_wait(int ms)
{
    if (changed)
        compose();
    plat_yield(ms);
    gather();
}

void Sleep(DWORD ms) { pump_wait((int)ms); }

/* ------------------------------------------------------------------------ */
/* messages                                                                  */
/* ------------------------------------------------------------------------ */

LRESULT SendMessageA(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    return alive(w) ? w->proc(w, msg, wparam, lparam) : 0;
}

LRESULT CallWindowProcA(WNDPROC proc, HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    return proc(w, msg, wparam, lparam);
}

static HWND to_paint(HWND w)
{
    HWND f = NULL;

    for (; w != NULL && f == NULL; w = w->next) {
        if (!(w->style & WS_VISIBLE))
            continue;
        f = w->invalid ? w : to_paint(w->child);
    }
    return f;
}

static int next_message(MSG *m, int remove)
{
    double now;
    HWND w;
    int i;

    gather();
    if (queue_count > 0) {
        *m = queue[queue_head];
        if (remove) {
            queue_head = (queue_head + 1) % QUEUE_SIZE;
            queue_count--;
        }
        return 1;
    }
    memset(m, 0, sizeof *m);
    m->pt = mouse;
    if (quit) {
        m->message = WM_QUIT;
        m->wParam = quit_code;
        if (remove)
            quit = 0;
        return 1;
    }
    w = to_paint(tops);
    if (w != NULL) {
        m->hwnd = w;
        m->message = WM_PAINT;
        return 1;
    }
    now = plat_now();
    for (i = 0; i < MAX_TIMERS; i++) {
        if (!alive(timers[i].w) || timers[i].due > now)
            continue;
        if (remove)
            timers[i].due = now + timers[i].period;
        m->hwnd = timers[i].w;
        m->message = WM_TIMER;
        m->wParam = timers[i].id;
        return 1;
    }
    return 0;
}

BOOL PeekMessageA(MSG *m, HWND w, UINT first, UINT last, UINT remove)
{
    (void)w; (void)first; (void)last;
    if (next_message(m, remove == PM_REMOVE))
        return TRUE;
    if (remove == PM_NOREMOVE)                  /* the readers look for messages all the time */
        pump_wait(4);
    return FALSE;
}

BOOL GetMessageA(MSG *m, HWND w, UINT first, UINT last)
{
    (void)w; (void)first; (void)last;
    while (!next_message(m, 1))
        pump_wait(8);
    return m->message != WM_QUIT;
}

BOOL TranslateMessage(const MSG *m) { (void)m; return TRUE; }     /* characters are posted by gather() */

LRESULT DispatchMessageA(const MSG *m)
{
    LRESULT result;

    if (!alive(m->hwnd))
        return 0;
    result = SendMessageA(m->hwnd, m->message, m->wParam, m->lParam);
    if (m->message == WM_PAINT && alive(m->hwnd)) {
        /* The issue 5 reader paints its tree without BeginPaint(); Windows sends it WM_PAINT for ever. */
        m->hwnd->invalid = m->hwnd->erase = 0;
        draw_bar(m->hwnd);
    }
    return result;
}

void PostQuitMessage(int code)
{
    quit = 1;
    quit_code = code;
}

BOOL UpdateWindow(HWND w)
{
    MSG m;

    if (IsWindowVisible(w) && w->invalid) {
        memset(&m, 0, sizeof m);
        m.hwnd = w;
        m.message = WM_PAINT;
        DispatchMessageA(&m);
    }
    return TRUE;
}

UINT_PTR SetTimer(HWND w, UINT_PTR id, UINT ms, void *proc)
{
    int i, slot = -1;

    (void)proc;
    for (i = 0; i < MAX_TIMERS; i++) {
        if (timers[i].w == w && timers[i].id == id)
            slot = i;
        else if (slot < 0 && !alive(timers[i].w))
            slot = i;
    }
    if (slot < 0)
        return 0;
    timers[slot].w = w;
    timers[slot].id = id;
    timers[slot].period = MAX(ms, 15) / 1000.0;         /* Windows has no shorter ones */
    timers[slot].due = plat_now() + timers[slot].period;
    return id;
}

BOOL KillTimer(HWND w, UINT_PTR id)
{
    int i;

    for (i = 0; i < MAX_TIMERS; i++)
        if (timers[i].w == w && timers[i].id == id)
            timers[i].w = NULL;
    return TRUE;
}

/* ------------------------------------------------------------------------ */
/* windows                                                                   */
/* ------------------------------------------------------------------------ */

static Class *find_class(const char *name)
{
    int i;

    for (i = 0; i < MAX_CLASSES; i++)
        if (classes[i].proc != NULL && strcasecmp(classes[i].name, name) == 0)
            return &classes[i];
    return NULL;
}

void register_control(const char *name, WNDPROC proc, COLORREF back, int has_back)
{
    Class *c = find_class(name);
    int i;

    for (i = 0; c == NULL && i < MAX_CLASSES; i++)
        if (classes[i].proc == NULL)
            c = &classes[i];
    if (c == NULL)
        return;
    memset(c, 0, sizeof *c);
    snprintf(c->name, sizeof c->name, "%s", name);
    c->proc = proc;
    c->back = back;
    c->has_back = has_back;
}

WORD RegisterClassA(const WNDCLASSA *wc)
{
    register_control(wc->lpszClassName, wc->lpfnWndProc, wc->hbrBackground ? ((Brush *)wc->hbrBackground)->color : 0,
                     wc->hbrBackground != NULL);
    if (find_class(wc->lpszClassName) == NULL)
        return 0;
    find_class(wc->lpszClassName)->own = 1;
    return 1;
}

WORD RegisterClassExA(const WNDCLASSEXA *wc)
{
    WNDCLASSA a;

    memset(&a, 0, sizeof a);
    a.lpfnWndProc = wc->lpfnWndProc;
    a.hbrBackground = wc->hbrBackground;
    a.lpszClassName = wc->lpszClassName;
    return RegisterClassA(&a);
}

BOOL UnregisterClassA(LPCSTR name, HINSTANCE instance) { (void)name; (void)instance; return TRUE; }

static void link_last(HWND *list, HWND w)
{
    while (*list != NULL)
        list = &(*list)->next;
    *list = w;
    w->next = NULL;
}

static void unlink_window(HWND w)
{
    HWND *list = w->style & WS_CHILD ? &w->parent->child : &tops;

    for (; *list != NULL; list = &(*list)->next)
        if (*list == w) {
            *list = w->next;
            break;
        }
}

HWND CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h,
                     HWND parent, HMENU menu, HINSTANCE instance, void *param)
{
    HWND n;
    Class *c;

    (void)instance; (void)param;
    register_controls();
    c = find_class(cls);
    if (c == NULL)
        return NULL;
    n = calloc(1, sizeof *n);
    n->cls = c;
    n->proc = c->proc;
    n->style = style & ~WS_VISIBLE;
    n->ex = ex;
    n->parent = parent;
    n->id = (int)(intptr_t)menu;
    n->text = strdup(title);
    n->alpha = 255;
    n->x = x;
    n->y = y;
    n->w = w;
    n->h = h;
    if (style & WS_CHILD) {
        link_last(&parent->child, n);
    } else {
        if (c->own && (style & WS_CAPTION) == WS_CAPTION) {     /* the caption and frame are not ours */
            n->w = MAX(w - 8, 1);
            n->h = MAX(h - 27, 1);
            n->x = n->y = 0;
        }
        link_last(&tops, n);
        resize_surface(n);
    }
    if (SendMessageA(n, WM_CREATE, 0, 0) == -1) {
        DestroyWindow(n);
        return NULL;
    }
    if (style & WS_CHILD)
        send_size(n);
    if (style & WS_VISIBLE)
        ShowWindow(n, SW_SHOW);
    return n;
}

static void destroy_tree(HWND w)
{
    HWND k, next;

    SendMessageA(w, WM_DESTROY, 0, 0);
    for (k = w->child; k != NULL; k = next) {
        next = k->next;
        destroy_tree(k);
    }
    if (focus == w)
        focus = NULL;
    if (capture_wnd == w)
        capture_wnd = NULL;
    if (hover == w)
        hover = NULL;
    if (main_wnd == w)
        main_wnd = NULL;
    free(w->surface.pixels);
    free(w->text);
    w->surface.pixels = NULL;
    w->text = NULL;
    w->cls = NULL;                              /* dead; the handle stays valid for alive() */
}

BOOL DestroyWindow(HWND w)
{
    if (!alive(w))
        return FALSE;
    if (w->style & WS_VISIBLE)
        invalidate_place(w);
    destroy_tree(w);
    unlink_window(w);
    return TRUE;
}

BOOL ShowWindow(HWND w, int show)
{
    int was, on = show != SW_HIDE;

    if (!alive(w))
        return FALSE;
    was = (w->style & WS_VISIBLE) != 0;
    if (show == SW_SHOWMINIMIZED && !(w->style & WS_CHILD)) {
        w->iconic = 1;
        w->style &= ~WS_VISIBLE;
        dirty();
        SendMessageA(w, WM_SIZE, SIZE_MINIMIZED, 0);
        return was;
    }
    if (on && w->iconic && show != SW_SHOW) {
        w->iconic = 0;
        w->sized = 0;
    }
    if (on == was)
        return was;
    if (on) {
        if (!(w->style & WS_CHILD) && w->cls->own && (w->style & WS_CAPTION) == WS_CAPTION && main_wnd == NULL) {
            main_wnd = w;
            if (!plat_open(w->text, w->w, w->h))
                exit(1);
            plat_size(&w->w, &w->h);
            resize_surface(w);
        }
        w->style |= WS_VISIBLE;
        if (!(w->style & WS_CHILD) && !w->sized)
            send_size(w);
        invalidate(w, NULL, TRUE);
        if (w == main_wnd && focus == NULL)
            SetFocus(w);
    } else {
        w->style &= ~WS_VISIBLE;
        invalidate_place(w);
        if (focus != NULL && (w->style & WS_CHILD) && !IsWindowVisible(focus))
            SetFocus(w->parent);
    }
    dirty();
    return was;
}

BOOL EnableWindow(HWND w, BOOL enable)
{
    int was;

    if (!alive(w))
        return FALSE;
    was = (w->style & WS_DISABLED) != 0;
    if (enable)
        w->style &= ~WS_DISABLED;
    else
        w->style |= WS_DISABLED;
    if (was == !enable)
        return was;
    SendMessageA(w, WM_ENABLE, enable, 0);
    if (!enable && focus == w)
        SetFocus(NULL);
    return was;
}

HWND SetFocus(HWND w)
{
    HWND old = focus;

    if (w == old)
        return old;
    focus = w;
    if (alive(old))
        SendMessageA(old, WM_KILLFOCUS, (WPARAM)w, 0);
    if (alive(w))
        SendMessageA(w, WM_SETFOCUS, (WPARAM)old, 0);
    return old;
}

BOOL BringWindowToTop(HWND w) { (void)w; return TRUE; }

BOOL SetWindowPos(HWND w, HWND after, int x, int y, int width, int height, UINT flags)
{
    int resized = 0;

    (void)after;
    if (!alive(w))
        return FALSE;
    if ((w->style & WS_VISIBLE) && !(flags & SWP_NOREDRAW))
        invalidate_place(w);
    if (!(flags & SWP_NOMOVE)) {
        w->x = x;
        w->y = y;
    }
    if (!(flags & SWP_NOSIZE)) {
        width = MAX(width, 0);
        height = MAX(height, 0);
        resized = w->w != width || w->h != height;
        w->w = width;
        w->h = height;
    }
    if (resized) {
        if (!(w->style & WS_CHILD))
            resize_surface(w);
        send_size(w);
    }
    if ((w->style & WS_VISIBLE) && !(flags & SWP_NOREDRAW))
        invalidate_place(w);
    return TRUE;
}

/* No: the placement would go into the magazine's READER.INI, where it means nothing to the Windows version. */
BOOL GetWindowPlacement(HWND w, WINDOWPLACEMENT *placement) { (void)w; (void)placement; return FALSE; }

BOOL SetWindowTextA(HWND w, LPCSTR text) { return (BOOL)SendMessageA(w, WM_SETTEXT, 0, (LPARAM)text); }

static HWND item_of(HWND dialog, int id)
{
    HWND k;

    for (k = dialog->child; k != NULL && k->id != id; k = k->next)
        ;
    return k;
}

UINT GetDlgItemTextA(HWND dialog, int id, char *out, int size)
{
    return (UINT)SendMessageA(item_of(dialog, id), WM_GETTEXT, size, (LPARAM)out);
}

LONG_PTR GetWindowLongPtrA(HWND w, int index)
{
    if (!alive(w))
        return 0;
    return index == GWLP_WNDPROC ? (LONG_PTR)w->proc : index == GWLP_USERDATA ? w->user :
           index == GWL_EXSTYLE ? (LONG_PTR)w->ex : (LONG_PTR)w->style;
}

LONG_PTR SetWindowLongPtrA(HWND w, int index, LONG_PTR value)
{
    LONG_PTR old = GetWindowLongPtrA(w, index);

    if (!alive(w))
        return 0;
    if (index == GWLP_WNDPROC)
        w->proc = (WNDPROC)value;
    else if (index == GWLP_USERDATA)
        w->user = value;
    else if (index == GWL_EXSTYLE)
        w->ex = (DWORD)value;
    if (!(w->ex & WS_EX_LAYERED) && w->alpha != 255) {
        w->alpha = 255;
        dirty();
    }
    return old;
}

BOOL SetLayeredWindowAttributes(HWND w, COLORREF key, BYTE alpha, DWORD flags)
{
    (void)key; (void)flags;
    w->alpha = alpha;
    dirty();
    return TRUE;
}

BOOL GetClientRect(HWND w, RECT *rect)
{
    SetRect(rect, 0, 0, alive(w) ? client_width(w) : 0, alive(w) ? w->h : 0);
    return TRUE;
}

BOOL GetCursorPos(POINT *point) { *point = mouse; return TRUE; }

BOOL ScreenToClient(HWND w, POINT *point)
{
    POINT o = origin(w);
    HWND t = top_of(w);

    point->x -= o.x + t->x;
    point->y -= o.y + t->y;
    return TRUE;
}

int ShowCursor(BOOL show) { plat_cursor(show); return show ? 0 : -1; }

BOOL AdjustWindowRect(RECT *r, DWORD style, BOOL menu)  /* the inverse of what CreateWindowExA() subtracts */
{
    (void)style; (void)menu;
    r->left -= 4;
    r->top -= 23;
    r->right += 4;
    r->bottom += 4;
    return TRUE;
}

BOOL SystemParametersInfoA(UINT action, UINT param, void *out, UINT ini)
{
    (void)action; (void)param; (void)ini;
    return SetRect(out, 0, 0, 1024, 740);       /* the work area */
}

HCURSOR LoadCursorA(HINSTANCE instance, LPCSTR name) { (void)instance; (void)name; return NULL; }

LRESULT DefWindowProcA(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    PAINTSTRUCT ps;

    switch (msg) {
    case WM_PAINT:
        if (w->invalid) {
            BeginPaint(w, &ps);
            EndPaint(w, &ps);
        }
        break;
    case WM_ERASEBKGND:
        if (!w->cls->has_back)
            return 0;
        dc_fill((HDC)wparam, 0, 0, w->w, w->h, w->cls->back);
        return 1;
    case WM_SETTEXT:
        free(w->text);
        w->text = strdup((const char *)lparam);
        if (w == main_wnd)
            plat_title(w->text);
        return TRUE;
    case WM_GETTEXT:
        snprintf((char *)lparam, wparam, "%s", w->text);
        return (LRESULT)strlen((char *)lparam);
    case WM_GETFONT:
        return (LRESULT)w->font;
    case WM_SETFONT:
        w->font = (HFONT)wparam;
        break;
    case WM_SYSCOMMAND:
        if (wparam == SC_CLOSE)
            SendMessageA(w, WM_CLOSE, 0, 0);
        break;
    case WM_CLOSE:
        DestroyWindow(w);
        break;
    }
    return 0;
}

LRESULT notify(HWND w, UINT code, NMHDR *header)
{
    header->hwndFrom = w;
    header->idFrom = w->id;
    header->code = code;
    return SendMessageA(w->parent, WM_NOTIFY, w->id, (LPARAM)header);
}

/* ------------------------------------------------------------------------ */
/* dialogs                                                                   */
/* ------------------------------------------------------------------------ */

HWND focus_next(HWND dialog, HWND from, int back)
{
    HWND list[32], k;
    int n = 0, at = 0;

    for (k = dialog->child; k != NULL && n < 32; k = k->next) {
        if (!(k->style & WS_TABSTOP))
            continue;
        if (k == from)
            at = n;
        list[n++] = k;
    }
    return n == 0 ? NULL : list[from == NULL ? 0 : (at + (back ? n - 1 : 1)) % n];
}

static LRESULT dialog_window_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    if (msg == WM_CLOSE) {
        SendMessageA(w, WM_COMMAND, IDCANCEL, 0);
        return 0;
    }
    if (w->dialog_proc != NULL && w->dialog_proc(w, msg, wparam, lparam))
        return 0;
    return DefWindowProcA(w, msg, wparam, lparam);
}

/* Keys that the dialog takes before its controls */
static int dialog_key(HWND dialog, const MSG *m)
{
    HWND f = focus_window();

    if (m->message != WM_KEYDOWN)
        return 0;
    switch (m->wParam) {
    case VK_TAB:
        SetFocus(focus_next(dialog, f, key_mods() & PM_SHIFT));
        return 1;
    case VK_RETURN:
        SendMessageA(dialog, WM_COMMAND, alive(f) && strcasecmp(f->cls->name, "BUTTON") == 0 ? f->id : IDOK, 0);
        return 1;
    case VK_ESCAPE:
        SendMessageA(dialog, WM_COMMAND, IDCANCEL, 0);
        return 1;
    }
    return 0;
}

static INT_PTR run_modal(HWND w)
{
    HWND old_modal = modal, old_focus = focus;
    INT_PTR result;
    MSG m;

    if (main_wnd == NULL)                       /* an error message before there is a window */
        plat_open(w->text, 640, 480);
    modal = w;
    ShowWindow(w, SW_SHOW);
    SetFocus(focus_next(w, NULL, 0));
    while (!w->ended) {
        if (main_wnd == NULL)
            main_wnd = w;
        if (!GetMessageA(&m, NULL, 0, 0)) {
            PostQuitMessage((int)m.wParam);
            break;
        }
        if (!dialog_key(w, &m))
            DispatchMessageA(&m);
    }
    result = w->result;
    modal = old_modal;
    DestroyWindow(w);
    if (alive(old_focus))
        SetFocus(old_focus);
    return result;
}

BOOL EndDialog(HWND w, INT_PTR result)
{
    w->result = result;
    w->ended = 1;
    return TRUE;
}

static HWND new_dialog(const char *title, int w, int h, HWND owner)
{
    HWND d;

    register_control("#32770", dialog_window_proc, COLOR_FACE, 1);
    d = CreateWindowExA(0, "#32770", title, WS_POPUP | WS_CAPTION, 0, 0, w, h, owner, NULL, NULL, NULL);
    d->caption = 1;
    return d;
}

static void center(HWND d)
{
    int w, h;

    plat_size(&w, &h);
    if (w == 0)
        w = 640, h = 480;
    d->x = MAX(BORDER, (w - d->w) / 2);
    d->y = MAX(BORDER + CAPTION, (h - d->h + CAPTION) / 2);
}

INT_PTR DialogBoxParamA(HINSTANCE instance, LPCSTR name, HWND parent, DLGPROC proc, LPARAM param)
{
    const DialogTemplate *t = LoadResource(instance, FindResourceA(instance, name, RT_DIALOG));
    const DialogItem *i;
    HWND d, k;

    if (t == NULL)
        return -1;
#define DX(v) (((v) * 6 + 2) / 4)               /* dialog units of MS Sans Serif 8 */
#define DY(v) (((v) * 13 + 4) / 8)
    d = new_dialog(t->title, DX(t->w), DY(t->h), parent);
    center(d);
    for (i = t->item; i < t->item + t->count; i++) {
        k = CreateWindowExA(0, i->cls, i->text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | i->style, DX(i->x), DY(i->y),
                            DX(i->w), DY(i->h), d, (HMENU)(intptr_t)i->id, NULL, NULL);
        SendMessageA(k, WM_SETFONT, (WPARAM)font_dialog(), 0);
    }
    d->dialog_proc = proc;
    proc(d, WM_INITDIALOG, 0, param);
    return run_modal(d);
}

static INT_PTR box_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    PAINTSTRUCT ps;
    RECT r;

    (void)lparam;
    if (msg == WM_COMMAND) {
        EndDialog(w, IDOK);
        return TRUE;
    }
    if (msg != WM_PAINT)
        return FALSE;
    BeginPaint(w, &ps);
    if (w->user != 0) {                         /* the red cross or the blue i */
        LOGBRUSH b = { BS_SOLID, w->user == MB_ICONHAND ? RGB(255, 0, 0) : RGB(255, 255, 255), 0 };
        HBRUSH fill = CreateBrushIndirect(&b), old = SelectObject(ps.hdc, fill);
        Ellipse(ps.hdc, 11, 11, 43, 43);
        SelectObject(ps.hdc, old);
        DeleteObject(fill);
        if (w->user == MB_ICONHAND) {
            int i;
            for (i = 0; i < 12; i++) {
                dc_fill(ps.hdc, 20 + i, 21 + i, 23 + i, 22 + i, RGB(255, 255, 255));
                dc_fill(ps.hdc, 31 - i, 21 + i, 34 - i, 22 + i, RGB(255, 255, 255));
            }
        } else {
            dc_fill(ps.hdc, 25, 17, 29, 21, RGB(0, 0, 255));
            dc_fill(ps.hdc, 23, 23, 29, 25, RGB(0, 0, 255));
            dc_fill(ps.hdc, 25, 23, 29, 35, RGB(0, 0, 255));
            dc_fill(ps.hdc, 22, 34, 32, 36, RGB(0, 0, 255));
        }
    }
    SelectObject(ps.hdc, font_ui(0));
    SetBkMode(ps.hdc, TRANSPARENT);
    SetRect(&r, w->user != 0 ? 56 : 11, 14, w->w - 11, w->h);
    DrawTextA(ps.hdc, (const char *)w->data, -1, &r, DT_WORDBREAK);
    EndPaint(w, &ps);
    return TRUE;
}

int MessageBoxA(HWND parent, LPCSTR text, LPCSTR title, UINT type)
{
    RECT r = { 0, 0, 400, 0 };
    HDC dc = dc_new(NULL, 0, 0, NULL);
    int icon = type & 0xF0, w, h;
    HWND d, k;

    SelectObject(dc, font_ui(0));
    DrawTextA(dc, text, -1, &r, DT_CALCRECT | DT_WORDBREAK);
    DeleteDC(dc);
    w = MAX(r.right + 22 + (icon ? 45 : 0), 110);
    w = MAX(w, font_width(font_ui(1), title, (int)strlen(title)) + 40);
    h = MAX(r.bottom, icon ? 32 : 0) + 14 + 12 + 23 + 11;
    d = new_dialog(title, w, h, parent);
    center(d);
    d->user = icon;
    d->data = (void *)text;
    d->dialog_proc = box_proc;
    k = CreateWindowExA(0, "BUTTON", "OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                        (w - 75) / 2, h - 34, 75, 23, d, (HMENU)IDOK, NULL, NULL);
    SendMessageA(k, WM_SETFONT, (WPARAM)font_ui(0), 0);
    if (icon == MB_ICONHAND)
        plat_beep();
    run_modal(d);
    return IDOK;
}

/* ------------------------------------------------------------------------ */
/* menus                                                                     */
/* ------------------------------------------------------------------------ */

#define MENU_MAX 16
#define MENU_ROW 17
struct Menu_ {
    int count;
    struct { char text[64]; int id, separator; HMENU sub; } item[MENU_MAX];
};
static HMENU the_system_menu;

BOOL AppendMenuA(HMENU menu, UINT flags, UINT_PTR id, LPCSTR text)
{
    if (menu->count == MENU_MAX)
        return FALSE;
    snprintf(menu->item[menu->count].text, 64, "%s", text != NULL ? text : "");
    menu->item[menu->count].id = (int)id;
    menu->item[menu->count++].separator = (flags & MF_SEPARATOR) != 0;
    return TRUE;
}

HMENU LoadMenuA(HINSTANCE instance, LPCSTR name)
{
    const MenuTemplate *t = LoadResource(instance, FindResourceA(instance, name, RT_MENU)), *u;
    HMENU menu, sub;

    if (t == NULL)
        return NULL;
    menu = calloc(1, sizeof *menu);
    for (; t->text != NULL; t = u) {
        AppendMenuA(menu, 0, t->id, t->text);
        u = t + 1;
        if (!t->popup)
            continue;
        sub = menu->item[menu->count - 1].sub = calloc(1, sizeof *sub);
        for (; u->text != NULL && !u->popup; u++)
            AppendMenuA(sub, 0, u->id, u->text);
    }
    return menu;
}

HMENU GetSubMenu(HMENU menu, int index) { return index < menu->count ? menu->item[index].sub : NULL; }

BOOL DestroyMenu(HMENU menu)
{
    int i;

    for (i = 0; i < menu->count; i++)
        free(menu->item[i].sub);
    free(menu);
    return TRUE;
}

HMENU GetSystemMenu(HWND w, BOOL revert)
{
    (void)w; (void)revert;
    if (the_system_menu == NULL) {
        the_system_menu = calloc(1, sizeof *the_system_menu);
        AppendMenuA(the_system_menu, MF_STRING, SC_CLOSE, "Close");
    }
    return the_system_menu;
}

static LRESULT menu_proc(HWND w, UINT msg, WPARAM wparam, LPARAM lparam)
{
    HMENU menu = w->data;
    int *hot = &w->iconic, i = ((short)HIWORD(lparam) - 3) / MENU_ROW, step;        /* iconic: the marked item */
    PAINTSTRUCT ps;

    switch (msg) {
    case WM_MOUSEMOVE:
    case WM_LBUTTONUP:
    case WM_LBUTTONDOWN:
        if (i < 0 || i >= menu->count || menu->item[i].separator)
            return 0;
        if (*hot != i) {
            *hot = i;
            invalidate(w, NULL, TRUE);
        }
        if (msg == WM_LBUTTONUP)
            EndDialog(w, menu->item[i].id);
        return 0;
    case WM_KEYDOWN:
    case WM_COMMAND:                            /* Enter and Escape, from dialog_key() */
        if (msg == WM_COMMAND) {
            EndDialog(w, wparam == IDOK && *hot >= 0 ? menu->item[*hot].id : 0);
        } else if (wparam == VK_DOWN || wparam == VK_UP) {
            step = wparam == VK_DOWN ? 1 : menu->count - 1;
            i = *hot >= 0 ? *hot : wparam == VK_DOWN ? menu->count - 1 : 0;
            do
                i = (i + step) % menu->count;
            while (menu->item[i].separator);
            *hot = i;
            invalidate(w, NULL, TRUE);
        }
        return 0;
    case WM_CLOSE:
        EndDialog(w, 0);
        return 0;
    case WM_PAINT:
        BeginPaint(w, &ps);
        dc_frame(ps.hdc, 0, 0, w->w, w->h, COLOR_FACE, COLOR_DARK);
        dc_frame(ps.hdc, 1, 1, w->w - 1, w->h - 1, COLOR_LIGHT, COLOR_SHADOW);
        SelectObject(ps.hdc, font_ui(0));
        SetBkMode(ps.hdc, TRANSPARENT);
        for (i = 0; i < menu->count; i++) {
            if (menu->item[i].separator) {
                dc_fill(ps.hdc, 4, 3 + i * MENU_ROW + 8, w->w - 4, 3 + i * MENU_ROW + 9, COLOR_SHADOW);
                dc_fill(ps.hdc, 4, 3 + i * MENU_ROW + 9, w->w - 4, 3 + i * MENU_ROW + 10, COLOR_LIGHT);
                continue;
            }
            if (i == *hot)
                dc_fill(ps.hdc, 3, 3 + i * MENU_ROW, w->w - 3, 3 + (i + 1) * MENU_ROW, COLOR_SELECTION);
            SetTextColor(ps.hdc, i == *hot ? RGB(255, 255, 255) : 0);
            TextOutA(ps.hdc, 20, 5 + i * MENU_ROW, menu->item[i].text, (int)strlen(menu->item[i].text));
        }
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcA(w, msg, wparam, lparam);
}

int TrackPopupMenu(HMENU menu, UINT flags, int x, int y, int reserved, HWND window, const RECT *rect)
{
    int i, width = 0, sw, sh;
    HWND w;

    (void)flags; (void)reserved; (void)rect;
    for (i = 0; i < menu->count; i++)
        width = MAX(width, font_width(font_ui(0), menu->item[i].text, (int)strlen(menu->item[i].text)));
    register_control("#menu", menu_proc, COLOR_FACE, 1);
    w = CreateWindowExA(0, "#menu", "", WS_POPUP, 0, 0, width + 42, menu->count * MENU_ROW + 6, window, NULL, NULL, NULL);
    plat_size(&sw, &sh);
    w->x = MAX(0, MIN(x, sw - w->w));
    w->y = MAX(0, MIN(y, sh - w->h));
    w->data = menu;
    w->iconic = -1;
    return (int)run_modal(w);
}

static void system_menu(void)
{
    HWND w = main_wnd;
    int id;

    if (!alive(w))
        return;
    id = TrackPopupMenu(GetSystemMenu(w, FALSE), TPM_RETURNCMD, 0, 0, 0, w, NULL);
    if (id != 0)
        post(w, WM_SYSCOMMAND, id, 0);
}
