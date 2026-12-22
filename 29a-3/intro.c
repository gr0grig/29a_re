/*
 * intro.c - 29ADATA1.DAT, the intro of 29A issue 3, by Z0MBiE.
 *
 * The original is a hand-written 16-bit .COM file (386 + FPU).  A "29A" logo
 * made of 2997 points turns in 3D and leaves a fading trail, the member list
 * scrolls over it on a sine wave and 300 stars fly out of the centre.
 * VGA mode 13h, 320x200, two off-screen buffers.
 *
 *   /c  continuous execution        /s  screensaver: any key exits
 *   /q  use maximum PC speed        /2  slow PC mode: no trail
 *   /a  author and size info        /?  show the help text (after the demo)
 *
 * Without /q a frame lasts 20 ticks of the 1024 Hz RTC interrupt INT 70h.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dos_compat.h"

#define SCREEN_W     320
#define SCREEN_H     200
#define SCREEN_SIZE  ((unsigned)SCREEN_W * SCREEN_H)

#define LOGO_POINTS  2997
#define LOGO_COLORS  7                  /* palette ramps 1..7 */
#define SCHEMES      5
#define STARS        300
#define STAR_COLOR   6
#define NAME_LINES   17
#define NAME_LEN     15
#define NAME_ROWS    (NAME_LINES * 16)
#define FIX          1024               /* scale of sines, >> 10 */
#define PI           3.14159265358979323846

#define FRAME_TICKS      20             /* RTC ticks (1/1024 s) per frame */
#define RTC_TIMEOUT      3              /* BIOS ticks before /q is forced */
#define RTC_WAIT_HI      10             /* 10 * 65536 us event wait       */
#define FRAME_LOOP_START 0x400

struct logo_point { s16 x, y; u8 group; };              /* 5 bytes, packed */
struct star { s16 x, dx, y, dy; u16 start; };
struct name_line { u8 indent; char text[NAME_LEN + 1]; };

#include "data/intro_data.inc"          /* logo_points, star_init, intro_font */

/* 0a99 - indent in pixels and text */
static const struct name_line names[NAME_LINES] = {
    {  0, "   29A Team:   " },
    {  0, "               " },
    {  8, "    Darkman    " },
    {  0, "     GriYo     " },
    {  8, " Jacky Qwerty  " },
    {  8, "Mental Driller " },
    {  0, "    Reptile    " },
    {  0, "    SoPinky    " },
    {  0, "     Super     " },
    {  0, "      TCP      " },
    {  0, "     Vecna     " },
    {  8, " VirusBuster   " },
    {  8, "    Z0MBiE     " },
    {  0, "               " },
    {  0, "               " },
    {  0, "               " },
    {  0, "               " }
};

/* 0bbf - target colours: seven reds, seven greens, seven blues */
static const u8 color_scheme[SCHEMES][3 * LOGO_COLORS] = {
    {  5,  6,  7,  8,  9, 10, 20,
      10, 20, 30, 40, 40, 50, 60,
      63, 63, 63, 63, 63, 63, 63 },
    { 63, 55, 40, 45, 30, 35, 20,
      63, 55, 40, 45, 30, 35, 20,
      63, 55, 40, 45, 30, 35, 20 },
    { 63, 63, 63, 63, 63, 63, 63,
       5,  6,  7,  8,  9, 10, 20,
      10, 20, 30, 40, 40, 50, 60 },
    {  5,  6,  7,  8,  9, 10, 20,
      63, 63, 63, 63, 63, 63, 63,
      10, 20, 30, 40, 40, 50, 60 },
    { 63, 50, 63, 63, 55, 59, 45,
      50, 63, 55, 63, 63, 45, 63,
      10, 20, 30, 10, 20, 30, 10 }
};

/* what one frame adds to the angles and the distance until frame "end" */
struct phase {
    u16 end;
    s8  da, db, dc, dz;
    u8  additive;                       /* add to the trail or overwrite it */
};

/* 031d - a chain of compares in the original */
static const struct phase script[] = {
    { 0x0400,  0, -4,  0,  1, 0 },
    { 0x0500,  0,  0,  4,  0, 0 },
    { 0x0600,  4,  0,  0,  0, 0 },
    { 0x0700,  0,  4,  0,  0, 0 },
    { 0x0800,  0,  0,  4,  0, 1 },
    { 0x0900,  4,  0,  0,  0, 1 },
    { 0x0A00,  0,  4,  0,  0, 1 },
    { 0x0B00,  4,  4,  4,  0, 0 },
    { 0x0C00,  4,  4,  4,  0, 1 },
    { 0x0D00,  8,  2,  2,  0, 0 },
    { 0x0E00,  8,  2,  2,  0, 1 },
    { 0x0F00,  2,  8,  2,  0, 0 },
    { 0x1000,  2,  8,  2,  0, 1 },
    { 0x1100,  2,  2,  8,  0, 0 },
    { 0x1200,  2,  2,  8,  0, 1 },
    { 0x1300,  8,  7,  6,  0, 0 },
    { 0x1400,  6,  7,  8,  0, 1 }
};
#define SCRIPT_LEN (sizeof script / sizeof script[0])

static const char msg_help[] =
    "29A #3 intro. Greetings to all virmakers!\r\n\r\n"
    "  /c - continuous execution\r\n"
    "  /s - screensaver mode (any key to exit)\r\n"
    "  /q - use maximum PC speed\r\n"
    "  /2 - slow-PC mode\r\n\r\n"
    "  /? - show this message\r\n$";
static const char msg_memory[] = "- not enough memory\r\n$";
static const char msg_rtc[] =
    "- warning! INT 70h management failed. demo executed in \"quick\" mode\r\n$";
static const char msg_author[] =
    "programmed by Z0MBiE/29A\r\n"
    "code  size:   2454 bytes\r\n"
    "idata size:  20873 bytes\r\n"
    "req.memory:    152 kb\r\n$";

static u8 opt_slow_pc, opt_no_help = 1, opt_quick, opt_any_key,
          opt_continuous;               /* 0c2c, 0c2d, 0c2e, 0c30, 0c31 */
static u8 rtc_failed;                   /* 0c2f */
static u8 stars_frozen;                 /* 0c32: never set */

static volatile u8  key_hit;            /* 0ddc */
static volatile u8  rtc_wait_done;      /* 0a96: bit 7 set by the BIOS */
static volatile u32 rtc_ticks;          /* 0c3a */
#if defined(__TURBOC__) || defined(__WATCOMC__)
typedef void (interrupt far *isr_t)();
#else
typedef void (*isr_t)(void);
#endif
static isr_t old_int70, old_int09;

static u32 frame;                       /* 5c6d */
static u32 star_frame;                  /* 0c33 */
static s32 angle_a, angle_b, angle_c;   /* 0c3e, 0c42, 0c46: 1024 = 2 pi */
static s32 distance = -1024;            /* 0c52 */
static s32 sin_a, cos_a, sin_b, cos_b, sin_c, cos_c;        /* 5c55.. */
static u8  additive;                    /* 0ddd */
static u8  scheme_index = 2;            /* 0ba9 */
static u8  ramp_color[3 * LOGO_COLORS] = {                  /* 0baa */
    63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63,
    63, 63, 63, 63, 63, 63, 63, 63, 63, 63
};
static s8  fade_level, fade_step = 1;   /* 0c37, 0c38 */
static u8  finished;                    /* 0c39 */
static s16 names_scroll = -512;         /* 0a97 */
static u8  palette[768];                /* 5c72; colours 16..31 stay black */
static struct star stars[STARS];

static u8 far trail[SCREEN_SIZE];       /* segment FS: logo and its trail */
static u8 far page[SCREEN_SIZE];        /* segment GS: composed frame     */

static void print_dos(const char *s)    /* INT 21h/09h */
{
    while (*s != '$')
        putchar(*s++);
}

/* INT 15h/83h: starts an event wait, which keeps the RTC interrupt running */
static void rtc_wait_start(void)
{
    union REGS r;
    struct SREGS s;

    r.x.ax = 0x8301;                    /* cancel the previous one */
    int86(0x15, &r, &r);
    r.x.ax = 0x8300;
    r.x.cx = RTC_WAIT_HI;
    r.x.dx = 0;
    r.x.bx = (u16)FP_OFF((const void *)&rtc_wait_done);
    s.es = (u16)FP_SEG((const void *)&rtc_wait_done);
    rtc_wait_done = 0;
    int86x(0x15, &r, &r, &s);
}

/* 0267 - INT 9: the scan code is swallowed */
static void interrupt keyboard_isr(void)
{
    u8 scan = inportb(0x60);

    if (opt_any_key || scan == 1)       /* 1 = Esc */
        key_hit = 1;
    outportb(0x20, 0x20);
}

/* 0282 - INT 70h: counts ticks and renews the event wait when it expires */
static void interrupt rtc_isr(void)
{
    rtc_ticks++;
    (*old_int70)();
    if (rtc_wait_done)
        rtc_wait_start();
}

static s32 round_near(double v)         /* FISTP */
{
    double f = floor(v), d = v - f;

    if (d > 0.5 || (d == 0.5 && fmod(f, 2.0) != 0.0))
        f += 1.0;
    return (s32)f;
}

/* 02b3 */
static void compute_sines(void)
{
    sin_a = round_near(sin(angle_a * PI / 512) * FIX);
    cos_a = round_near(cos(angle_a * PI / 512) * FIX);
    sin_b = round_near(sin(angle_b * PI / 512) * FIX);
    cos_b = round_near(cos(angle_b * PI / 512) * FIX);
    sin_c = round_near(sin(angle_c * PI / 512) * FIX);
    cos_c = round_near(cos(angle_c * PI / 512) * FIX);
}

/* first half of 031d - moves the logo along the script */
static void advance_script(void)
{
    const struct phase *p;
    u32 f = frame + 1;

    if ((f & 0x7F) == 0)
        scheme_index = (u8)((scheme_index + 1) % SCHEMES);

    for (p = script; p < script + SCRIPT_LEN && f >= p->end; p++)
        ;
    if (p < script + SCRIPT_LEN) {
        angle_a += p->da;
        angle_b += p->db;
        angle_c += p->dc;
        distance += p->dz;
        additive = p->additive;
    } else if (opt_continuous) {
        f = FRAME_LOOP_START;
    } else {                            /* 0x1400: turn back and fly away */
        if (f >= 0x1800)
            fade_step = -1;
        if (f < 0x1900) {
            angle_a--;
            angle_b--;
            angle_c--;
            distance--;
            additive = (u8)((f >> 8) & 1);      /* 0x15xx and 0x17xx */
        }
    }
    frame = f;
}

/*
 * Prepares the trail buffer: cleared in slow-PC mode, otherwise every pixel
 * loses some of its 32 levels and keeps its 3-bit ramp number until it is
 * black.  The
 * original loop runs over twice the size of the buffer (32000 dwords) and its
 * 16-bit pointer wraps at 64K, so all but the last 5 lines fade by two levels.
 */
#define FADE_TWICE (2 * 64000UL - 65536UL)

static void fade_trail(void)
{
    unsigned i, pass;

    if (opt_slow_pc) {
        memset(trail, 0, SCREEN_SIZE);
        return;
    }
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < (pass ? (unsigned)FADE_TWICE : SCREEN_SIZE); i++)
            trail[i] = (u8)(trail[i] & 0x1F ? trail[i] - 1 : 0);
}

/* 0933 - rotates one point about three axes, projects and plots it as 2x2 */
static void plot_point(s32 x, s32 y, u8 color)
{
    s32 x1, y1, z, x2, z2, y3, z3;
    s32 sx, sy;
    u16 pair = (u16)(color << 8 | color), v;
    unsigned at;
    int row;

    x1 = (x * cos_c + y * sin_c) >> 10;
    y1 = (y * cos_c - x * sin_c) >> 10;
    z = 0;
    x2 = (x1 * cos_b + z * sin_b) >> 10;
    z2 = (z * cos_b - x1 * sin_b) >> 10;
    y3 = (y1 * cos_a + z2 * sin_a) >> 10;
    z3 = ((z2 * cos_a - y1 * sin_a) >> 10) + distance;

    /* no real perspective: the size grows linearly with z */
    sy = y3 * (z3 + 1500) / 3000 + SCREEN_H / 2;
    if ((s16)sy < 6 || (s16)sy > 193)
        return;
    sx = x2 * (z3 + 1500) / 3000 + SCREEN_W / 2;
    if ((s16)sx < 6 || (s16)sx > 313)
        return;

    at = (unsigned)(sy * SCREEN_W + sx);
    for (row = 0; row < 2; row++, at += SCREEN_W) {
        v = pair;
        if (additive)                   /* 16-bit ADD: may carry over */
            v = (u16)(v + (trail[at] | trail[at + 1] << 8));
        trail[at] = (u8)v;
        trail[at + 1] = (u8)(v >> 8);
    }
}

static void draw_logo(void)
{
    const struct logo_point *p;

    for (p = logo_points; p < logo_points + LOGO_POINTS; p++)
        plot_point((s32)p->x * 2, (s32)p->y * 2,
                   (u8)((p->group + 1) * 32 + 31));
}

/* 08e3 + 08cf - ramp of n colours from black to r,g,b, dimmed by the fade */
static void build_ramp(u8 *pal, int r, int g, int b, int n)
{
    int i, c, v, to[3];

    to[0] = r;
    to[1] = g;
    to[2] = b;
    for (i = 0; i < n; i++)
        for (c = 0; c < 3; c++) {
            v = to[c] * i / n;
            if (fade_level != 63)
                v = v * fade_level / 63;
            *pal++ = (u8)v;
        }
}

/* fade in/out, one step towards the current colour scheme, DAC upload */
static void update_palette(void)
{
    int i, level = fade_level + fade_step;
    const u8 *target = color_scheme[scheme_index];

    if (level > 63) {
        level = 63;
        fade_step = 0;
    }
    if (level < 0) {
        level = 0;
        finished = 1;
    }
    fade_level = (s8)level;

    for (i = 0; i < 3 * LOGO_COLORS; i++)
        if (ramp_color[i] < target[i])
            ramp_color[i]++;
        else if (ramp_color[i] > target[i])
            ramp_color[i]--;

    build_ramp(palette, 63, 63, 63, 16);                /* text and stars */
    for (i = 0; i < LOGO_COLORS; i++)
        build_ramp(palette + (i + 1) * 32 * 3, ramp_color[i],
                   ramp_color[i + LOGO_COLORS], ramp_color[i + 2 * LOGO_COLORS],
                   32);

    outportb(0x3C8, 0);
    for (i = 0; i < 768; i++)
        outportb(0x3C9, palette[i]);
}

/* the member list, 16 pixels wide letters waving horizontally */
static void draw_names(void)
{
    const struct name_line *n;
    int y, row, i, bit;
    u8 bits, color;
    u8 far *p;

    if (frame & 1)
        if (++names_scroll >= NAME_ROWS)
            names_scroll = -1024;

    for (y = 0; y < SCREEN_H; y++) {
        row = names_scroll + y;
        if (row < 0 || row >= NAME_ROWS)
            continue;
        n = &names[row >> 4];
        color = (u8)(y <= 15 ? y : y < SCREEN_H - 16 ? 15 : SCREEN_H - 1 - y);
        p = page + (unsigned)y * SCREEN_W + 32 + n->indent
            + (int)round_near(sin(y / 10.0) * 10);
        for (i = 0; i < NAME_LEN; i++) {
            bits = intro_font[n->text[i] * 16 + (row & 15)];
            for (bit = 0; bit < 8; bit++, p += 2, bits <<= 1)
                if (bits & 0x80)
                    p[0] = p[1] = color;
        }
    }
}

/* stars move in 1/16 pixels and are drawn only on black pixels */
static void draw_stars(void)
{
    struct star *s;
    int x, y;
    u8 far *p;

    star_frame++;
    for (s = stars; s < stars + STARS; s++) {
        if (star_frame < s->start)
            continue;
        if (!stars_frozen) {
            s->x += s->dx;
            s->y += s->dy;
        }
        if (s->x < -2560 || s->x > 2560 || s->y < -1600 || s->y >= 1600)
            s->x = s->y = 0;
        x = (s->x >> 4) + SCREEN_W / 2;
        y = (s->y >> 4) + SCREEN_H / 2;
        if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H)
            continue;
        p = page + (unsigned)y * SCREEN_W + x;
        if (*p == 0)
            *p = STAR_COLOR;
    }
}

/* 031d */
static void draw_frame(void)
{
    advance_script();
    compute_sines();
    fade_trail();
    draw_logo();
    update_palette();
    memcpy(page, trail, SCREEN_SIZE);
    draw_names();
    draw_stars();
    memcpy(MK_FP(0xA000, 0), page, SCREEN_SIZE);
}

/* waits for the end of the frame; falls back to /q if INT 70h is dead */
static void wait_frame(void)
{
    volatile u32 far *bios_ticks = (volatile u32 far *)MK_FP(0x40, 0x6C);
    u32 start = *bios_ticks;

    do {
        dos_idle();
        if (*bios_ticks - start >= RTC_TIMEOUT) {
            opt_quick = 1;
            rtc_failed = 1;
            return;
        }
    } while (rtc_ticks < FRAME_TICKS);
}

/* returns 1 for /a: print the author and quit.  Only the letter after each
 * '/' counts, the rest of the command line is ignored */
static int parse_options(const char *s)
{
    while (*s) {
        if (*s++ != '/')
            continue;
        if (*s == 0)
            break;
        switch (*s++ | 0x20) {
        case 'a': return 1;
        case '2': opt_slow_pc = 1;    break;
        case '?': opt_no_help = 0;    break;    /* '?' has bit 5 set too */
        case 'q': opt_quick = 1;      break;
        case 's': opt_any_key = 1;    break;
        case 'c': opt_continuous = 1; break;
        }
    }
    return 0;
}

static void set_mode(u16 mode)
{
    union REGS r;

    r.x.ax = mode;
    int86(0x10, &r, &r);
}

/* 0100 */
int main(int argc, char **argv)
{
    union REGS r;
    int i;

    /*
     * The original first shrinks its memory block (INT 21h/4Ah) to 2638h
     * paragraphs and prints msg_memory if that fails; it passes the size in
     * DX instead of BX, so the check does not do what was meant.
     */
    (void)msg_memory;
    for (i = 1; i < argc; i++)          /* original: raw command tail */
        if (parse_options(argv[i])) {
            print_dos(msg_author);
            return 0;
        }

    memcpy(stars, star_init, sizeof stars);
    old_int70 = getvect(0x70);
    old_int09 = getvect(0x09);
    setvect(0x70, rtc_isr);
    setvect(0x09, keyboard_isr);
    rtc_wait_start();

    set_mode(0x13);
    memset(trail, 0, SCREEN_SIZE);
    for (;;) {
        rtc_ticks = 0;
        draw_frame();
        if (!opt_quick)
            wait_frame();
        if (finished)
            break;
        if (key_hit)
            fade_step = -1;
    }

    set_mode(3);
    r.x.ax = 0x8301;
    int86(0x15, &r, &r);
    setvect(0x70, old_int70);
    setvect(0x09, old_int09);
    if (!opt_no_help)
        print_dos(msg_help);
    if (rtc_failed)
        print_dos(msg_rtc);
    return 0;
}
