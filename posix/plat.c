/* plat.c - see plat.h */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "plat.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#else
#include <sys/wait.h>
#endif

#define QUEUE 256

static SDL_Window   *window;
static SDL_Renderer *renderer;
static SDL_Texture  *texture;
static int           tex_w, tex_h, tex_monitor;
static PlatEvent     queue[QUEUE];
static int           head, count;

/* ------------------------------------------------------------------------ */
/* events                                                                    */
/* ------------------------------------------------------------------------ */

/* SDL scan code -> PC scan code (+0x100: with the E0 prefix), Windows virtual key */
static const struct { short sdl, pc, vk; } keys[] = {
    { SDL_SCANCODE_ESCAPE, 0x01, 0x1B }, { SDL_SCANCODE_1, 0x02, '1' }, { SDL_SCANCODE_2, 0x03, '2' },
    { SDL_SCANCODE_3, 0x04, '3' }, { SDL_SCANCODE_4, 0x05, '4' }, { SDL_SCANCODE_5, 0x06, '5' },
    { SDL_SCANCODE_6, 0x07, '6' }, { SDL_SCANCODE_7, 0x08, '7' }, { SDL_SCANCODE_8, 0x09, '8' },
    { SDL_SCANCODE_9, 0x0A, '9' }, { SDL_SCANCODE_0, 0x0B, '0' }, { SDL_SCANCODE_MINUS, 0x0C, 0xBD },
    { SDL_SCANCODE_EQUALS, 0x0D, 0xBB }, { SDL_SCANCODE_BACKSPACE, 0x0E, 0x08 }, { SDL_SCANCODE_TAB, 0x0F, 0x09 },
    { SDL_SCANCODE_Q, 0x10, 'Q' }, { SDL_SCANCODE_W, 0x11, 'W' }, { SDL_SCANCODE_E, 0x12, 'E' },
    { SDL_SCANCODE_R, 0x13, 'R' }, { SDL_SCANCODE_T, 0x14, 'T' }, { SDL_SCANCODE_Y, 0x15, 'Y' },
    { SDL_SCANCODE_U, 0x16, 'U' }, { SDL_SCANCODE_I, 0x17, 'I' }, { SDL_SCANCODE_O, 0x18, 'O' },
    { SDL_SCANCODE_P, 0x19, 'P' }, { SDL_SCANCODE_LEFTBRACKET, 0x1A, 0xDB }, { SDL_SCANCODE_RIGHTBRACKET, 0x1B, 0xDD },
    { SDL_SCANCODE_RETURN, 0x1C, 0x0D }, { SDL_SCANCODE_LCTRL, 0x1D, 0x11 }, { SDL_SCANCODE_A, 0x1E, 'A' },
    { SDL_SCANCODE_S, 0x1F, 'S' }, { SDL_SCANCODE_D, 0x20, 'D' }, { SDL_SCANCODE_F, 0x21, 'F' },
    { SDL_SCANCODE_G, 0x22, 'G' }, { SDL_SCANCODE_H, 0x23, 'H' }, { SDL_SCANCODE_J, 0x24, 'J' },
    { SDL_SCANCODE_K, 0x25, 'K' }, { SDL_SCANCODE_L, 0x26, 'L' }, { SDL_SCANCODE_SEMICOLON, 0x27, 0xBA },
    { SDL_SCANCODE_APOSTROPHE, 0x28, 0xDE }, { SDL_SCANCODE_GRAVE, 0x29, 0xC0 }, { SDL_SCANCODE_LSHIFT, 0x2A, 0x10 },
    { SDL_SCANCODE_BACKSLASH, 0x2B, 0xDC }, { SDL_SCANCODE_Z, 0x2C, 'Z' }, { SDL_SCANCODE_X, 0x2D, 'X' },
    { SDL_SCANCODE_C, 0x2E, 'C' }, { SDL_SCANCODE_V, 0x2F, 'V' }, { SDL_SCANCODE_B, 0x30, 'B' },
    { SDL_SCANCODE_N, 0x31, 'N' }, { SDL_SCANCODE_M, 0x32, 'M' }, { SDL_SCANCODE_COMMA, 0x33, 0xBC },
    { SDL_SCANCODE_PERIOD, 0x34, 0xBE }, { SDL_SCANCODE_SLASH, 0x35, 0xBF }, { SDL_SCANCODE_RSHIFT, 0x36, 0x10 },
    { SDL_SCANCODE_KP_MULTIPLY, 0x37, 0x6A }, { SDL_SCANCODE_LALT, 0x38, 0x12 }, { SDL_SCANCODE_SPACE, 0x39, 0x20 },
    { SDL_SCANCODE_CAPSLOCK, 0x3A, 0x14 }, { SDL_SCANCODE_F1, 0x3B, 0x70 }, { SDL_SCANCODE_F2, 0x3C, 0x71 },
    { SDL_SCANCODE_F3, 0x3D, 0x72 }, { SDL_SCANCODE_F4, 0x3E, 0x73 }, { SDL_SCANCODE_F5, 0x3F, 0x74 },
    { SDL_SCANCODE_F6, 0x40, 0x75 }, { SDL_SCANCODE_F7, 0x41, 0x76 }, { SDL_SCANCODE_F8, 0x42, 0x77 },
    { SDL_SCANCODE_F9, 0x43, 0x78 }, { SDL_SCANCODE_F10, 0x44, 0x79 }, { SDL_SCANCODE_NUMLOCKCLEAR, 0x45, 0x90 },
    { SDL_SCANCODE_SCROLLLOCK, 0x46, 0x91 }, { SDL_SCANCODE_KP_7, 0x47, 0x67 }, { SDL_SCANCODE_KP_8, 0x48, 0x68 },
    { SDL_SCANCODE_KP_9, 0x49, 0x69 }, { SDL_SCANCODE_KP_MINUS, 0x4A, 0x6D }, { SDL_SCANCODE_KP_4, 0x4B, 0x64 },
    { SDL_SCANCODE_KP_5, 0x4C, 0x65 }, { SDL_SCANCODE_KP_6, 0x4D, 0x66 }, { SDL_SCANCODE_KP_PLUS, 0x4E, 0x6B },
    { SDL_SCANCODE_KP_1, 0x4F, 0x61 }, { SDL_SCANCODE_KP_2, 0x50, 0x62 }, { SDL_SCANCODE_KP_3, 0x51, 0x63 },
    { SDL_SCANCODE_KP_0, 0x52, 0x60 }, { SDL_SCANCODE_KP_PERIOD, 0x53, 0x6E }, { SDL_SCANCODE_F11, 0x57, 0x7A },
    { SDL_SCANCODE_F12, 0x58, 0x7B }, { SDL_SCANCODE_KP_ENTER, 0x11C, 0x0D }, { SDL_SCANCODE_RCTRL, 0x11D, 0x11 },
    { SDL_SCANCODE_KP_DIVIDE, 0x135, 0x6F }, { SDL_SCANCODE_RALT, 0x138, 0x12 }, { SDL_SCANCODE_HOME, 0x147, 0x24 },
    { SDL_SCANCODE_UP, 0x148, 0x26 }, { SDL_SCANCODE_PAGEUP, 0x149, 0x21 }, { SDL_SCANCODE_LEFT, 0x14B, 0x25 },
    { SDL_SCANCODE_RIGHT, 0x14D, 0x27 }, { SDL_SCANCODE_END, 0x14F, 0x23 }, { SDL_SCANCODE_DOWN, 0x150, 0x28 },
    { SDL_SCANCODE_PAGEDOWN, 0x151, 0x22 }, { SDL_SCANCODE_INSERT, 0x152, 0x2D }, { SDL_SCANCODE_DELETE, 0x153, 0x2E }
};

static PlatEvent *put(int type)
{
    static PlatEvent lost;
    PlatEvent *e = count < QUEUE ? &queue[(head + count++) % QUEUE] : &lost;

    memset(e, 0, sizeof *e);
    e->type = type;
    e->mods = plat_mods();
    return e;
}

int plat_event(PlatEvent *e)
{
    if (count == 0)
        return 0;
    *e = queue[head];
    head = (head + 1) % QUEUE;
    count--;
    return 1;
}

int plat_mods(void)
{
    SDL_Keymod m = SDL_GetModState();

    return (m & KMOD_SHIFT ? PM_SHIFT : 0) | (m & KMOD_CTRL ? PM_CTRL : 0) | (m & KMOD_ALT ? PM_ALT : 0);
}

#ifdef __EMSCRIPTEN__
EM_JS(int, web_num_lock, (void), { return Module.numLock ? 1 : 0; });   /* SDL does not know it; see web/run.html */
#endif

static void put_key(const SDL_KeyboardEvent *k)
{
    SDL_Keymod m = SDL_GetModState();
    PlatEvent *e;
    unsigned i;

#ifdef __EMSCRIPTEN__
    m = (m & ~KMOD_NUM) | (web_num_lock() ? KMOD_NUM : 0);
#endif
    for (i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        if (keys[i].sdl != (int)k->keysym.scancode)
            continue;
        e = put(PE_KEY);
        e->vk = keys[i].vk;
        if (keys[i].sdl >= SDL_SCANCODE_KP_1 && keys[i].sdl <= SDL_SCANCODE_KP_PERIOD && !(m & KMOD_NUM))
            e->vk = "\x23\x28\x22\x25\x0C\x27\x24\x26\x21\x2D\x2E"[keys[i].sdl - SDL_SCANCODE_KP_1];
        e->scan = keys[i].pc & 0xFF;
        e->extended = keys[i].pc >> 8;
        e->down = k->type == SDL_KEYDOWN;
        e->repeat = k->repeat;
        e->locks = (m & KMOD_SCROLL ? 1 : 0) | (m & KMOD_NUM ? 2 : 0) | (m & KMOD_CAPS ? 4 : 0);
        return;
    }
}

static void put_text(const char *s, int type)   /* UTF-8; PE_CHAR or PE_PASTE */
{
    const unsigned char *p = (const unsigned char *)s;
    int c, more;

    while (*p) {
        c = *p++;
        more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (more)
            c &= 0x3F >> more;
        while (more-- > 0 && *p)
            c = c << 6 | (*p++ & 0x3F);
        if (type == PE_PASTE && c < ' ')         /* one line */
            break;
        put(type)->ch = c;
    }
}

static void put_mouse(int x, int y, int button, int buttons)
{
    PlatEvent *e = put(PE_MOUSE);

    e->x = x;
    e->y = y;
    e->button = button;
    e->buttons = buttons;
}

static int held;                                /* PB_xxx */

static void redraw(void)
{
    SDL_Rect r = { 0, 0, tex_w, tex_h };
    int w, h;

    if (renderer == NULL || texture == NULL)
        return;
    SDL_GetRendererOutputSize(renderer, &w, &h);
    if (tex_monitor) {
        r.w = w * 3 > h * 4 ? h * 4 / 3 : w;
        r.h = r.w * 3 / 4;
        r.x = (w - r.w) / 2;
        r.y = (h - r.h) / 2;
    }
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, &r);
    SDL_RenderPresent(renderer);
}

#ifdef __EMSCRIPTEN__
/* SDL cannot use the clipboard of a browser.  web/run.html collects pasted text. */
EM_JS(int, web_pasted, (void), { return Module.pasted && Module.pasted.length ? Module.pasted.shift() : 0; });
EM_JS(void, web_copy, (const char *text), {
    navigator.clipboard?.writeText(UTF8ToString(text)).catch((error) => console.warn(String(error)));
});
#else
static int is_paste(const SDL_KeyboardEvent *k)
{
    SDL_Keymod m = SDL_GetModState();

    return (k->keysym.scancode == SDL_SCANCODE_V && (m & KMOD_CTRL) && !(m & KMOD_ALT)) ||
           (k->keysym.scancode == SDL_SCANCODE_INSERT && (m & KMOD_SHIFT));
}
#endif

static void fetch(void)
{
    SDL_Event s;
    int b;

#ifdef __EMSCRIPTEN__
    while (count < QUEUE / 2 && (b = web_pasted()) != 0)
        put(PE_PASTE)->ch = b;
#endif

    while (SDL_PollEvent(&s)) {
        switch (s.type) {
        case SDL_QUIT:
            put(PE_CLOSE);
            break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
#ifndef __EMSCRIPTEN__
            if (is_paste(&s.key)) {
                char *text = s.type == SDL_KEYDOWN && !s.key.repeat ? SDL_GetClipboardText() : NULL;
                if (text != NULL)
                    put_text(text, PE_PASTE);
                SDL_free(text);
                break;
            }
#endif
            put_key(&s.key);
            break;
        case SDL_TEXTINPUT:
            put_text(s.text.text, PE_CHAR);
            break;
        case SDL_MOUSEMOTION:
            put_mouse(s.motion.x, s.motion.y, 0, held);
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            b = s.button.button == SDL_BUTTON_LEFT ? PB_LEFT : s.button.button == SDL_BUTTON_RIGHT ? PB_RIGHT : 0;
            if (b == 0)
                break;
            held = s.type == SDL_MOUSEBUTTONDOWN ? held | b : held & ~b;
            put_mouse(s.button.x, s.button.y, b, held);
            break;
        case SDL_MOUSEWHEEL:
            b = s.wheel.y;
            if (b == 0)
                b = s.wheel.preciseY > 0 ? 1 : s.wheel.preciseY < 0 ? -1 : 0;
            put(PE_WHEEL)->wheel = b * 3;
            break;
        case SDL_WINDOWEVENT:
            if (s.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                put(PE_SIZE);
                redraw();
            } else if (s.window.event == SDL_WINDOWEVENT_EXPOSED) {
                redraw();
            } else if (s.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                put(PE_BLUR);
            }
            break;
        }
    }
}

/* ------------------------------------------------------------------------ */
/* window                                                                    */
/* ------------------------------------------------------------------------ */

static void close_all(void) { SDL_Quit(); }

void plat_init(void)
{
    static int done;

    if (done)
        return;
    done = 1;
    SDL_SetHint("SDL_EMSCRIPTEN_ASYNCIFY", "0");        /* SDL shall not wait on its own */
    SDL_SetHint("SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR", "0");
    SDL_SetHint("SDL_NO_SIGNAL_HANDLERS", "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        exit(1);
    }
    atexit(close_all);
}

int plat_open(const char *title, int width, int height)
{
    plat_init();
    if (window != NULL)
        return 1;
#ifdef __EMSCRIPTEN__
    {
        double w, h;                            /* the canvas fills the page */
        if (emscripten_get_element_css_size("#canvas", &w, &h) == EMSCRIPTEN_RESULT_SUCCESS && w >= 1 && h >= 1) {
            width = (int)w;
            height = (int)h;
        }
    }
#endif
    window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height,
                              SDL_WINDOW_RESIZABLE);
    if (window != NULL)
        renderer = SDL_CreateRenderer(window, -1, 0);
    if (renderer == NULL) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 0;
    }
    SDL_StartTextInput();
    return 1;
}

void plat_title(const char *title)      { if (window) SDL_SetWindowTitle(window, title); }

void plat_show(int visible)
{
    if (window == NULL)
        return;
    if (visible) {
        SDL_ShowWindow(window);
        SDL_RaiseWindow(window);
        redraw();
    } else {
        SDL_HideWindow(window);
    }
}

void plat_size(int *width, int *height)
{
    *width = *height = 0;
    if (window != NULL)
        SDL_GetWindowSize(window, width, height);
}

void plat_full_screen(void)
{
    if (window != NULL)
        SDL_SetWindowFullscreen(window, SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP ? 0
                                        : SDL_WINDOW_FULLSCREEN_DESKTOP);
}

void plat_copy(const char *text)
{
#ifdef __EMSCRIPTEN__
    web_copy(text);
#else
    SDL_SetClipboardText(text);
#endif
}

void plat_cursor(int visible)           { SDL_ShowCursor(visible ? SDL_ENABLE : SDL_DISABLE); }

void plat_present(const uint32_t *pixels, int width, int height, int monitor)
{
    if (renderer == NULL || width <= 0 || height <= 0)
        return;
    if (texture == NULL || tex_w != width || tex_h != height || tex_monitor != monitor) {
        if (texture != NULL)
            SDL_DestroyTexture(texture);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, monitor ? "linear" : "nearest");
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, width, height);
        tex_w = width;
        tex_h = height;
        tex_monitor = monitor;
        if (texture == NULL)
            return;
    }
    SDL_UpdateTexture(texture, NULL, pixels, width * 4);
    redraw();
}

/* ------------------------------------------------------------------------ */
/* time                                                                      */
/* ------------------------------------------------------------------------ */

double plat_now(void)
{
    static Uint64 start;
    Uint64 t = SDL_GetPerformanceCounter();

    if (start == 0)
        start = t;
    return (double)(t - start) / (double)SDL_GetPerformanceFrequency();
}

#ifdef PLAT_TEST
/* For automatic tests: PLAT_SCRIPT="w500 k1c s/tmp/a.ppm c100,50 q".  w = wait (ms), k = press a key (scan code in
 * hex, 1xx = with the E0 prefix), t / p = type / paste a text, c / r / d / C = left, right, double click,
 * click with Ctrl, n = Num Lock on, s = picture, q = quit. */
static void click(int x, int y, int button)
{
    put_mouse(x, y, 0, 0);
    put_mouse(x, y, button, button);
    put_mouse(x, y, button, 0);
}

static void run_script(void)
{
    static const char *p;
    static double next;
    static int started;
    char word[300];
    int n = 0, x, y, w, h;
    SDL_KeyboardEvent k;
    unsigned i;

    if (!started) {
        started = 1;
        p = getenv("PLAT_SCRIPT");
        next = 0;
    }
    if (p == NULL || window == NULL || plat_now() < next)
        return;
    while (*p == ' ')
        p++;
    if (*p == '\0')
        return;
    while (*p && *p != ' ' && n < 299)
        word[n++] = *p++;
    word[n] = '\0';
    next = plat_now() + 0.03;
    switch (word[0]) {
    case 'w':
        next = plat_now() + atoi(word + 1) / 1000.0;
        break;
    case 'k':
        n = (int)strtol(word + 1, NULL, 16);
        for (i = 0; i < sizeof keys / sizeof keys[0]; i++)
            if (keys[i].pc == n) {
                memset(&k, 0, sizeof k);
                k.keysym.scancode = keys[i].sdl;
                k.type = SDL_KEYDOWN;
                put_key(&k);
                k.type = SDL_KEYUP;
                put_key(&k);
            }
        break;
    case 't':
        put_text(word + 1, PE_CHAR);
        break;
    case 'C':                                   /* click with the Ctrl key */
        SDL_SetModState(KMOD_LCTRL);
        if (sscanf(word + 1, "%d,%d", &x, &y) == 2)
            click(x, y, PB_LEFT);
        SDL_SetModState(KMOD_NONE);
        break;
    case 'n':                                   /* Num Lock on */
        SDL_SetModState(KMOD_NUM);
        break;
    case 'p':                                   /* paste a text */
        put_text(word + 1, PE_PASTE);
        break;
    case 'c':
    case 'r':
    case 'd':
        if (sscanf(word + 1, "%d,%d", &x, &y) == 2) {
            click(x, y, word[0] == 'r' ? PB_RIGHT : PB_LEFT);
            if (word[0] == 'd')
                click(x, y, PB_LEFT);
        }
        break;
    case 's':
        SDL_GetRendererOutputSize(renderer, &w, &h);
        {
            unsigned char *data = malloc(w * h * 3);
            FILE *f = fopen(word + 1, "wb");

            redraw();
            SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_RGB24, data, w * 3);
            if (f != NULL) {
                fprintf(f, "P6\n%d %d\n255\n", w, h);
                fwrite(data, 3, w * h, f);
                fclose(f);
            }
            free(data);
        }
        break;
    case 'q':
        put(PE_CLOSE);
        break;
    }
}
#endif

#ifdef __EMSCRIPTEN__
/* Browsers make every timer wait 4 ms or longer; a message to oneself comes back at once. */
EM_ASYNC_JS(void, web_turn, (void), {
    if (!Module.turn) {
        Module.turn = new MessageChannel();
        Module.turn.port1.onmessage = () => { const done = Module.turned; Module.turned = null; if (done) done(); };
    }
    await new Promise((resolve) => { Module.turned = resolve; Module.turn.port2.postMessage(0); });
});
#endif

void plat_yield(int ms)
{
#ifdef __EMSCRIPTEN__
    double end = plat_now() + ms / 1000.0;

    if (ms >= 4)
        emscripten_sleep(ms);
    else
        do
            web_turn();
        while (plat_now() < end);
#else
    double end = plat_now() + ms / 1000.0;

    while (ms > 20 && plat_now() < end - 0.02 && window != NULL) {      /* stay responsive */
        SDL_Delay(10);
        fetch();
    }
    ms = (int)((end - plat_now()) * 1000 + 0.5);
    if (ms > 0)
        SDL_Delay(ms);
#endif
    fetch();
#ifdef PLAT_TEST
    run_script();
#endif
}

void plat_yield_until(double seconds)
{
    double left;

    do {
        left = seconds - plat_now();
        plat_yield(left > 0.006 ? (int)(left * 1000) - 5 : left > 0.001 ? 1 : 0);
    } while (plat_now() < seconds);
}

/* ------------------------------------------------------------------------ */
/* sound                                                                     */
/* ------------------------------------------------------------------------ */

static SDL_AudioDeviceID device;
static struct { PlatSource source; void *user; } sources[PLAT_SOURCES];

static void SDLCALL sound_callback(void *unused, Uint8 *stream, int len)
{
    static int mix[4096 * 2];
    short *out = (short *)stream;
    int frames = len / 4, n, i;

    (void)unused;
    while (frames > 0) {
        n = frames > 4096 ? 4096 : frames;
        memset(mix, 0, n * 2 * sizeof(int));
        for (i = 0; i < PLAT_SOURCES; i++)
            if (sources[i].source != NULL)
                sources[i].source(sources[i].user, mix, n);
        for (i = 0; i < n * 2; i++)
            *out++ = (short)(mix[i] > 32767 ? 32767 : mix[i] < -32768 ? -32768 : mix[i]);
        frames -= n;
    }
}

int plat_sound(int slot, PlatSource source, void *user)
{
    static int tried;
    SDL_AudioSpec want;

    if (!tried && source != NULL) {
        tried = 1;
        plat_init();
        memset(&want, 0, sizeof want);
        want.freq = PLAT_RATE;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
#ifdef __EMSCRIPTEN__
        want.samples = 4096;                    /* the page may be busy with a picture */
#else
        want.samples = 1024;
#endif
        want.callback = sound_callback;
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0)
            device = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
        if (device != 0)
            SDL_PauseAudioDevice(device, 0);
    }
    if (device == 0)
        return 0;
    SDL_LockAudioDevice(device);
    sources[slot].source = source;
    sources[slot].user = user;
    SDL_UnlockAudioDevice(device);
    return 1;
}

static void beep_source(void *user, int *mix, int frames)
{
    int *left = user, i;
    short v;

    for (i = 0; i < frames && *left > 0; i++, --*left) {
        v = *left / 25 & 1 ? 2500 : -2500;      /* 880 Hz */
        mix[i * 2] += v;
        mix[i * 2 + 1] += v;
    }
}

void plat_beep(void)
{
    static int left;

    plat_sound(PLAT_SPEAKER, NULL, NULL);
    left = PLAT_RATE / 10;
    plat_sound(PLAT_SPEAKER, beep_source, &left);
}

/* ------------------------------------------------------------------------ */
/* other programs                                                            */
/* ------------------------------------------------------------------------ */

const char *plat_program_folder(void)
{
#ifdef __EMSCRIPTEN__
    return "/program/";
#else
    static char folder[1024];
    ssize_t n;

    if (folder[0] == '\0') {
        n = readlink("/proc/self/exe", folder, sizeof folder - 1);
        folder[n > 0 ? n : 0] = '\0';
        if (strrchr(folder, '/') != NULL)
            strrchr(folder, '/')[1] = '\0';
        else
            strcpy(folder, "./");
    }
    return folder;
#endif
}

#ifdef __EMSCRIPTEN__
/* Another program is another page in a frame on top of this one; see web/shell.html. */
EM_ASYNC_JS(int, web_run, (const char *program, const char *arguments), {
    return await Module.runProgram(UTF8ToString(program), UTF8ToString(arguments));
});

EM_JS(void, web_open, (const char *url), { window.open(UTF8ToString(url), "_blank", "noopener"); });

int plat_run(const char *program, const char *arguments)
{
    SDL_Event s;
    int code;

    if (device != 0)
        SDL_PauseAudioDevice(device, 1);
    code = web_run(program, arguments);
    if (device != 0)
        SDL_PauseAudioDevice(device, 0);
    while (SDL_PollEvent(&s))
        ;
    held = 0;
    return code;
}

void plat_open_url(const char *url)     { web_open(url); }
#else
int plat_run(const char *program, const char *arguments)
{
    char path[2048], line[1024], *argv[32], *p;
    int argc = 1, status = 0;
    pid_t pid, done;

    snprintf(path, sizeof path, "%s%s", plat_program_folder(), program);
    snprintf(line, sizeof line, "%s", arguments);
    argv[0] = path;
    for (p = strtok(line, " "); p != NULL && argc < 31; p = strtok(NULL, " "))
        argv[argc++] = p;
    argv[argc] = NULL;
    if (access(path, X_OK) != 0)
        return -1;
    fflush(NULL);
    pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        execv(path, argv);
        _exit(127);
    }
    while ((done = waitpid(pid, &status, WNOHANG)) == 0) {
        if (window != NULL) {
            SDL_PumpEvents();
            SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
        }
        SDL_Delay(20);
    }
    return done == pid && WIFEXITED(status) && WEXITSTATUS(status) != 127 ? WEXITSTATUS(status) : -1;
}

void plat_open_url(const char *url)     { SDL_OpenURL(url); }
#endif
