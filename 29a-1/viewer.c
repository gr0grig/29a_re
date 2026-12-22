/*
 * 29ADATA2.DAT of 29A#1 - the "file browser" (Turbo Pascal 7, packed with UCEXE).
 *
 * Text mode shell: a pull-down menu over a full screen ANSI picture, an article
 * viewer with smooth (pixel) scrolling, a boss key, a uudecoder, a screen saver
 * and a password protected "secret" part.
 *
 * How the article viewer works: colour text memory holds 8 screens of 4000 bytes.
 * Screen 0 is the status bar + help text; screens 1..7 are a sliding window over the
 * article.  The VGA line compare register splits the display: the upper part
 * shows the article at `scroll_line`, the lower part always restarts at
 * address 0, that is, it shows screen 0.
 *
 * Addresses in comments are Ghidra addresses of analysis/unpacked/1_viewer.exe
 * (data segment = 1502).  Pascal strings were turned into C strings.
 */
#include <stdio.h>
#include <string.h>
#include "dos_compat.h"

/* ------------------------------------------------------------------------ */
/* Turbo Pascal 7 run-time library: used, not reconstructed (see README)      */
/* ------------------------------------------------------------------------ */

/* Crt unit, segment 1349 */
extern u8   tp_TextAttr;                    /* DS:52da */
extern u8   tp_CheckBreak;                  /* DS:52d4 */
extern void tp_ClrScr(void);
extern void tp_ClrEol(void);
extern void tp_GotoXY(u8 x, u8 y);          /* 1-based, off-screen positions are ignored */
extern u8   tp_WhereX(void);
extern u8   tp_WhereY(void);
extern void tp_TextColor(u8 color);
extern void tp_TextBackground(u8 color);
extern void tp_LowVideo(void);
extern void tp_HighVideo(void);
extern void tp_NormVideo(void);
extern void tp_Delay(u16 ms);
extern void tp_Sound(u16 hz);
extern void tp_NoSound(void);
extern u8   tp_KeyPressed(void);
extern u8   tp_ReadKey(void);               /* 0 = extended key, scan code follows */
extern void tp_WriteChar(u8 c);             /* Write(c)      */
extern void tp_WriteStr(const char *s);     /* Write(s)      */
extern void tp_WriteInt(long v, int width); /* Write(v:width) */
extern void tp_WriteLn(void);

/* Dos unit, segment 13ab */
typedef struct { u16 ax, bx, cx, dx, bp, si, di, ds, es, flags; } Registers;
extern void tp_Intr(u8 num, Registers *r);
extern void tp_GetTime(u16 *h, u16 *m, u16 *s, u16 *s100);
extern int  tp_FileExists(const char *path); /* FindFirst(path, Archive, sr); DosError = 0 */
extern void tp_SwapVectors(void);
extern void tp_Exec(const char *path, const char *cmdline);

/* System unit, segment 13d1 */
extern void far *tp_GetMem(u16 size);
extern void tp_FreeMem(void far *p, u16 size);
extern long tp_MaxAvail(void);
extern void tp_Halt(int code);

/* ------------------------------------------------------------------------ */

typedef enum { FALSE_ = 0, TRUE_ = 1 } Bool;

#define MAX_MENUS       7
#define MAX_ITEMS       16
#define COLS            80
#define ROWS            25
#define PAGE_CHARS      (COLS * ROWS)       /* article page: characters only */
#define SCREEN_BYTES    (PAGE_CHARS * 2)    /* video page: char + attribute  */
#define MAX_PAGES       1000
#define READ_BUF        30000
#define LINES_PER_PAGE  400                 /* scan lines per text screen    */
#define WINDOW_PAGES    7                   /* article screens kept in VRAM  */

#define VRAM(off)       ((u8 far *)MK_FP(0xB800, (off)))
#define BIOS_KBD_HEAD   ((u16 far *)MK_FP(0x0040, 0x001A))
#define BIOS_KBD_TAIL   ((u16 far *)MK_FP(0x0040, 0x001C))
#define BIOS_KBD_FLAGS  ((u8 far *)MK_FP(0x0000, 0x0417))

/* scan codes (what the int 9 hook sees) */
enum {
    SC_ESC = 0x01, SC_U = 0x16, SC_B = 0x30, SC_F1 = 0x3B,
    SC_HOME = 0x47, SC_UP = 0x48, SC_PGUP = 0x49, SC_LEFT = 0x4B, SC_RIGHT = 0x4D,
    SC_END = 0x4F, SC_DOWN = 0x50, SC_PGDN = 0x51,
    SC_RELEASE = 0x80
};
#define KEY_ENTER 0x0D
#define KEY_ESC   0x1B

/* split position in units of two scan lines */
#define SPLIT_NONE      200                 /* article over the whole screen */
#define SPLIT_STATUS    192                 /* one text row of status bar    */
#define SPLIT_HELP      112                 /* eleven rows: status bar + help */

#define SEPARATOR " - "

typedef struct {
    const char *title;                      /* string[25] */
    const char *items[MAX_ITEMS];           /* string[70] */
} Menu;

static const Menu menus[MAX_MENUS] = {      /* DS:002d titles, DS:00e3 items */
#include "data/menus.inc"
};

static const u8 main_screen[SCREEN_BYTES] = {   /* DS:2008 */
#include "data/main_screen.inc"
};

/* Alt+letter and Alt+digit scan codes, DS:0002 and DS:001c */
static const u8 alt_letter[26] = {
    0x1E,0x30,0x2E,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,
    0x31,0x18,0x19,0x10,0x13,0x1F,0x14,0x16,0x2F,0x11,0x2D,0x15,0x2C
};
static const u8 alt_digit[10] = { 0x81,0x78,0x79,0x7A,0x7B,0x7C,0x7D,0x7E,0x7F,0x80 };

static const char issue_digit = '1';                    /* DS:002c */

/* The password "29akewl": every letter is stored increased by its 1-based position (DS:1ff3). */
static const u8 password[7] = { '2'+1, '9'+2, 'a'+3, 'k'+4, 'e'+5, 'w'+6, 'l'+7 };
#define PASSWORD_LEN 7

/* extensions of the menu items above nine, DS:2fa8 */
static const char item_letter[] = "abcdefg";

/* menu state (index 0 of the arrays is unused, as in the original) */
static u8  cur_menu;                        /* DS:302d */
static u8  menu_count;                      /* DS:3fda */
static u8  box_x;                           /* DS:302e, column of the pull-down box */
static u8  box_width;                       /* DS:3fdc */
static u8  title_gap;                       /* DS:42f9, blanks between two titles */
static u8  cur_item[MAX_MENUS + 1];         /* DS:2fff */
static u8  item_count[MAX_MENUS + 1];       /* DS:3006 */
static u8  title_end[MAX_MENUS + 1];        /* DS:300e, right edge used for mouse hits */
static u8  menu_hotkey[MAX_MENUS + 1];      /* DS:3015, Alt scan codes */
static u8  item_hotkey[MAX_ITEMS + 1];      /* DS:301c, upper case letters */
static u8  box_open;                        /* DS:3031 */
static u8  quit;                            /* DS:3032 */
static u8  leave_box;                       /* DS:3033 */
static u8  password_pos;                    /* DS:3036 */

static u8  dos_screen[SCREEN_BYTES];        /* DS:3037, screen found at start-up */
static u8  dos_cursor_x, dos_cursor_y;      /* DS:52be */
static u8  dac_saved[256][3];               /* DS:3fdd */

/* mouse state, written by the driver callback */
static u8  mouse_present;                   /* DS:3fdb */
static Registers regs;                      /* DS:42dd */
static Registers old_mouse_handler;         /* DS:52c0 */
static volatile u8  mouse_moved;            /* DS:42f2 */
static volatile u8  mouse_left;             /* DS:42f3 */
static volatile u8  mouse_right;            /* DS:42f4 */
static volatile u16 mouse_x, mouse_y;       /* DS:42f5, 42f7 (pixels) */

/* article viewer state */
static u8  decrypt_article;                 /* DS:42f1 */
static u8 far *page[MAX_PAGES + 2];         /* DS:4306, 1-based */
static u16 page_count;                      /* DS:52b8 */
static u16 window_page[WINDOW_PAGES + 2];   /* DS:52a8, article page in VRAM screen n */
static u16 scroll_line;                     /* DS:52ba, first scan line displayed */
static volatile u8 scan_code;               /* DS:52bc, last byte from port 60h */
static u8 far *boss_screen;                 /* DS:4302 */
static void (*old_int9)(void);              /* DS:4306, shares the unused page[0] */

/* ------------------------------------------------------------------------ */
/* helpers                                                                   */
/* ------------------------------------------------------------------------ */

/* The original clears the BIOS keyboard buffer in line everywhere. */
static void flush_keyboard(void)
{
    *BIOS_KBD_HEAD = *BIOS_KBD_TAIL;
}

static void put_colored(u8 attr, const char *s)
{
    tp_TextAttr = attr;
    tp_WriteStr(s);
}

static void put_repeated(u8 c, int n)
{
    while (n-- > 0)
        tp_WriteChar(c);
}

static u8 upcase(u8 c)
{
    return (u8)(c >= 'a' && c <= 'z' ? c - 0x20 : c);
}

static long file_size(FILE *f)
{
    long pos = ftell(f), size;

    fseek(f, 0L, SEEK_END);
    size = ftell(f);
    fseek(f, pos, SEEK_SET);
    return size;
}

/* ------------------------------------------------------------------------ */
/* uudecode                                                                  */
/* ------------------------------------------------------------------------ */

/* 1000:0000 */
static u8 uu_value(u8 c)
{
    return (u8)((c - ' ') & 0x3F);
}

/*
 * Read(f, s) for a string[max]: stops in front of CR or ^Z and returns the length.  Like in
 * Pascal nothing is stored behind the characters read.  RTL 13d1:0929
 */
static int text_read(FILE *f, char *s, int max)
{
    int c, n = 0;

    while (n < max && (c = getc(f)) != EOF) {
        if (c == '\r' || c == 0x1A) {
            ungetc(c, f);
            break;
        }
        s[n++] = (char)c;
    }
    return n;
}

/* ReadLn(f): skips the rest of the line.  RTL 13d1:0800 */
static void text_skip_line(FILE *f)
{
    int c;

    while ((c = getc(f)) != EOF) {
        if (c == 0x1A) {
            ungetc(c, f);
            return;
        }
        if (c == '\r') {
            if ((c = getc(f)) != '\n' && c != EOF)
                ungetc(c, f);
            return;
        }
    }
}

/* Eof(f) of a text file: physical end or ^Z.  RTL 13d1:0a2f */
static int text_eof(FILE *f)
{
    int c = getc(f);

    if (c == EOF)
        return 1;
    ungetc(c, f);
    return c == 0x1A;
}

/*
 * 1000:0024  Extracts every uuencoded file of an article into the current directory.
 * Only "begin 644 " headers are recognised and only 12 characters of the name are
 * read.  A line of length 0 ends the data; the word "end" is never looked at.
 * The length byte is taken from line[0] even if the line is empty: then the previous line
 * is decoded again, and a truncated article makes the loop endless (as in the original).
 */
static void uudecode_article(const char *article)
{
    FILE *in, *out;
    char header[11], name[13], line[255];
    u8 b[3];
    int left, pos;

    in = fopen(article, "rb");
    if (in == NULL)
        return;
    while (!text_eof(in)) {
        header[text_read(in, header, 10)] = '\0';
        name[text_read(in, name, 12)] = '\0';
        text_skip_line(in);
        if (strcmp(header, "begin 644 ") != 0)
            continue;

        out = fopen(name, "wb");
        for (;;) {
            text_read(in, line, 255);
            text_skip_line(in);
            left = uu_value((u8)line[0]);
            if (left <= 0)
                break;
            for (pos = 1; left > 0; left -= 3, pos += 4) {
                const u8 *q = (const u8 *)line + pos;

                b[0] = (u8)(uu_value(q[0]) << 2 | uu_value(q[1]) >> 4);
                b[1] = (u8)(uu_value(q[1]) << 4 | uu_value(q[2]) >> 2);
                b[2] = (u8)(uu_value(q[2]) << 6 | uu_value(q[3]));
                if (left >= 3) {
                    if (out) fwrite(b, 1, 3, out);
                } else if (left == 2) {
                    if (out) fwrite(&b[0], 1, 1, out);
                } else {
                    /* original bug: the tail of a file (length mod 3) is one byte only,
                       and for a single byte it is the wrong one */
                    if (out) fwrite(&b[1], 1, 1, out);
                }
            }
        }
        if (out) fclose(out);
        tp_Sound(220);
        tp_Delay(200);
        tp_NoSound();
    }
    fclose(in);
}

/* ------------------------------------------------------------------------ */
/* "encryption" of the hidden data                                           */
/* ------------------------------------------------------------------------ */

/* 1000:02ab  Subtracts the repeated password from count bytes at buf + start. */
static void decrypt(u8 far *buf, u16 start, u16 count)
{
    u8 key[PASSWORD_LEN];
    u16 i;

    for (i = 0; i < PASSWORD_LEN; i++)
        key[i] = (u8)(password[i] - (i + 1));
    for (i = 1; i <= count; i++)
        buf[start + i - 1] = (u8)(buf[start + i - 1] - key[i % PASSWORD_LEN]);
}

/* ------------------------------------------------------------------------ */
/* cursor and mouse                                                          */
/* ------------------------------------------------------------------------ */

/* 1000:034c */
static void hide_cursor(void)
{
    regs.ax = (regs.ax & 0x00FF) | 0x0100;
    regs.cx = (regs.cx & 0x00FF) | 0x2000;
    tp_Intr(0x10, &regs);
}

/* 1000:0367 */
static void show_cursor(void)
{
    regs.ax = (regs.ax & 0x00FF) | 0x0100;
    regs.cx = 0x1E1F;
    tp_Intr(0x10, &regs);
}

/* 1000:0383 */
static void mouse_show(void)
{
    if (mouse_present) {
        regs.ax = 1;
        tp_Intr(0x33, &regs);
    }
}

/* 1000:03a1  Moves the pointer to a 0-based text cell. */
static void mouse_goto(u8 col, u8 row)
{
    if (mouse_present) {
        regs.ax = 4;
        regs.cx = (u16)(col << 3);
        regs.dx = (u16)(row << 3);
        tp_Intr(0x33, &regs);
        mouse_show();
    }
}

/* 1000:03da */
static void mouse_hide(void)
{
    if (mouse_present) {
        regs.ax = 2;
        tp_Intr(0x33, &regs);
    }
}

/* 1000:0510 */
static void mouse_detect(void)
{
    regs.ax = 0;
    tp_Intr(0x33, &regs);
    mouse_present = (u8)(regs.ax == 0xFFFF);
}

/*
 * 1000:0533  Mouse driver callback (int 33h, AX=14h, all events).  The driver enters it with
 * AX = event mask, CX = x, DX = y; the assembler prologue is expressed as parameters.
 */
static void far mouse_event(u16 events, u16 x, u16 y)
{
    disable();
    mouse_y = y;
    mouse_x = x;
    mouse_moved = (u8)((events & 0x01) != 0);
    if (events & 0x02) mouse_left = 1;
    if (events & 0x04) mouse_left = 0;
    if (events & 0x08) mouse_right = 1;
    if (events & 0x10) mouse_right = 0;
    enable();
}

/* ------------------------------------------------------------------------ */
/* screen saver                                                              */
/* ------------------------------------------------------------------------ */

static void draw_menu_bar(void);
static void draw_box(void);
static void restore_background(void);

#define SAVER_FROM_END  0x0F95L             /* position in 29ADATA1.DAT, from its end */
#define SAVER_SIZE      0x0A0B

/*
 * 1000:0413  Runs the screen saver: a .COM program hidden behind the intro in 29ADATA1.DAT
 * (data/plasma.c).
 * It is copied to 29Adata4.dat, executed and erased.
 */
static void run_screen_saver(void)
{
    FILE *in, *out;
    void far *buf;

    while (mouse_left)
        ;
    mouse_hide();
    buf = tp_GetMem(READ_BUF);
    in = fopen("29Adata1.dat", "rb");
    out = fopen("29Adata4.dat", "wb");
    if (in && out) {                        /* the original does not check */
        fseek(in, file_size(in) - SAVER_FROM_END, SEEK_SET);
        fread(buf, 1, SAVER_SIZE, in);
        fwrite(buf, 1, SAVER_SIZE, out);
    }
    if (in) fclose(in);
    if (out) fclose(out);

    tp_SwapVectors();
    tp_Exec("29Adata4.dat", "");
    tp_SwapVectors();
    remove("29Adata4.dat");
    tp_FreeMem(buf, READ_BUF);

    hide_cursor();
    restore_background();
    draw_menu_bar();
    draw_box();
    mouse_show();
}

/* ------------------------------------------------------------------------ */
/* VGA                                                                       */
/* ------------------------------------------------------------------------ */

/* 1000:057f  int 9 hook: remembers the scan code, keeps the BIOS buffer empty. */
static void interrupt keyboard_isr(void)
{
    scan_code = inportb(0x60);
    flush_keyboard();
    old_int9();
}

/* 1000:05b5 */
static void wait_retrace(void)
{
    while (inportb(0x3DA) & 8)
        ;
    while (!(inportb(0x3DA) & 8))
        ;
}

/* 1000:05c6  Split screen: below scan line 2*half_line the display restarts at address 0. */
static void set_split(u8 half_line)
{
    u16 line = (u16)(half_line << 1);

    outportb(0x3D4, 0x07);                  /* overflow: line compare bit 8 -> bit 4 */
    outportb(0x3D5, (inportb(0x3D5) & 0xEF) | ((line >> 4) & 0x10));
    outportb(0x3D4, 0x09);                  /* max scan line: bit 9 -> bit 6 (always 0 here) */
    outportb(0x3D5, inportb(0x3D5) & 0xBF);
    outport(0x3D4, 0x18 | ((line & 0xFF) << 8));
}

/* 1000:060a */
static void set_start_address(u16 addr)
{
    outport(0x3D4, 0x0C | (addr & 0xFF00));
    outport(0x3D4, 0x0D | ((addr & 0x00FF) << 8));
}

/* 1000:0627 */
static void set_row_scan(u8 line)
{
    outport(0x3D4, 0x08 | (line << 8));
}

/* 1000:063e  Shows scroll_line, synchronised with the retrace. */
static void show_scroll_position(void)
{
    while (inportb(0x3DA) & 8)
        ;
    set_start_address((u16)((scroll_line >> 4) * COLS));
    while (!(inportb(0x3DA) & 8))
        ;
    set_row_scan((u8)(scroll_line & 15));
}

/* 1000:0671  The same without waiting. */
static void show_scroll_position_now(void)
{
    set_start_address((u16)((scroll_line >> 4) * COLS));
    set_row_scan((u8)(scroll_line & 15));
}

/* ------------------------------------------------------------------------ */
/* loading an article                                                        */
/* ------------------------------------------------------------------------ */

/* variables that the nested procedure shares with load_article() */
typedef struct {
    FILE *f;
    u8 far *buf;                            /* DS:42fa */
    u16 pos, size;
    u8  done;
} ArticleReader;

/* 1000:0694 (nested in load_article) */
static void next_char(ArticleReader *r)
{
    r->pos++;
    if (r->pos >= r->size) {
        if (ftell(r->f) < file_size(r->f)) {
            r->size = (u16)fread(r->buf, 1, READ_BUF, r->f);
            r->pos = 0;
        } else
            r->done = TRUE_;
    }
}

#define SECRET_TEXT_FROM_END 0x3DDDL        /* position in 29ADATA3.DAT, from its end */

/*
 * 1000:0712  Reads a text file and cuts it into pages of 80x25 characters.
 * The name "secret.txt" stands for the encrypted text at the end of 29ADATA3.DAT.
 *
 * Original bugs, kept: `size` is decremented after the first read, so the last byte of
 * the first buffer is lost (harmless at the end of a file, one lost character per
 * article above 30000 bytes); a line of exactly 80 or more characters loses the 81st one.
 */
static void load_article(const char *name)
{
    ArticleReader r;
    u8 far *work;
    u16 n;
    u8 row, col, c;

    r.done = FALSE_;
    if (strcmp(name, "secret.txt") == 0) {
        r.f = fopen("29Adata3.dat", "rb");
        if (r.f) fseek(r.f, file_size(r.f) - SECRET_TEXT_FROM_END, SEEK_SET);
    } else
        r.f = fopen(name, "rb");
    if (r.f == NULL)                        /* cannot happen: the caller checked */
        return;

    r.buf = (u8 far *)tp_GetMem(READ_BUF);
    r.size = (u16)fread(r.buf, 1, READ_BUF, r.f);
    if (decrypt_article) {
        work = (u8 far *)tp_GetMem(0xFFFF);
        memmove(work, r.buf, r.size);
        decrypt(work, 0, r.size);
        memmove(r.buf, work, r.size);
        tp_FreeMem(work, 0xFFFF);
    }
    r.size--;
    r.pos = 0;

    for (n = 1; !r.done && n <= MAX_PAGES; n++) {
        if (tp_MaxAvail() < PAGE_CHARS)
            break;
        page[n] = (u8 far *)tp_GetMem(PAGE_CHARS);
        memset(page[n], ' ', PAGE_CHARS);
        for (row = 0; !r.done && row < ROWS; row++) {
            col = 0;
            c = r.buf[r.pos];
            next_char(&r);
            while (c != '\r' && col < COLS && !r.done) {
                if (c < ' ')
                    c = '.';
                page[n][row * COLS + col] = c;
                c = r.buf[r.pos];
                next_char(&r);
                col++;
            }
            if (c == '\r')
                next_char(&r);              /* skips the LF */
        }
    }
    tp_FreeMem(r.buf, READ_BUF);
    fclose(r.f);

    page_count = n;
    if (page_count > 1)
        page_count--;
}

/* 1000:0985  Copies an article page to video memory, light grey on black. */
static void show_page(const u8 far *text, u16 vram_offset)
{
    u8 far *dst = VRAM(vram_offset);
    int i;

    for (i = 0; i < PAGE_CHARS; i++) {
        *dst++ = *text++;
        *dst++ = 0x07;
    }
}

/* ------------------------------------------------------------------------ */
/* article viewer: status bar and scrolling                                  */
/* ------------------------------------------------------------------------ */

static void help_line(const char *key, const char *what)
{
    put_colored(0x1E, key);
    put_colored(0x17, what);
    tp_WriteLn();
}

/*
 * 1000:0bb2  Fills VRAM screens 1..7 with the first pages, uncovers them by moving the
 * split line down, draws the status bar and the help text on screen 0 and hooks int 9.
 */
static void open_viewer(void)
{
    FILE *f;
    int i;

    for (i = 1; i <= WINDOW_PAGES; i++)
        if (i <= (int)page_count) {
            show_page(page[i], (u16)(i * SCREEN_BYTES));
            window_page[i] = (u16)i;
        }
    scan_code = 0;
    set_split(0);
    scroll_line = LINES_PER_PAGE;
    show_scroll_position();
    for (i = 0; i <= SPLIT_NONE; i++) {
        if ((i & 7) == 7)
            wait_retrace();
        set_split((u8)i);
    }

    tp_TextAttr = 0x1F;
    tp_ClrScr();
    tp_WriteStr("  Pag[");
    tp_WriteInt(1L, 4);
    tp_WriteStr("] Of[");
    tp_WriteInt((long)page_count, 4);
    tp_WriteStr("]  ");
    put_colored(0x4F, "P\030");      put_colored(0x1F, " ");
    put_colored(0x4F, "P\031");      put_colored(0x1F, " ");
    put_colored(0x4F, "\030\030");   put_colored(0x1F, " ");
    put_colored(0x4F, "\031\031");
    put_colored(0x1E, "   +29A+   ");
    put_colored(0x4F, " UUdecode "); put_colored(0x1F, " ");
    put_colored(0x4F, " Boss ");     put_colored(0x1F, " ");
    put_colored(0x4F, " F1: Help "); put_colored(0x1F, " ");
    put_colored(0x4F, " Exit ");
    tp_WriteLn();

    tp_TextAttr = 0x1F;
    put_repeated('-', 79);
    tp_WriteLn();
    tp_WriteStr(" KEYS :           ");
    help_line("\030, \033",               "  -  Scroll up.");
    help_line("                  \031, \032", "  -  Scroll down.");
    help_line("               Page-up", "  -  Page up.");
    help_line("             Page-down", "  -  Page down.");
    help_line("                  Home", "  -  Go to start.");
    help_line("                   End", "  -  Go to end.");
    help_line("                     B", "  -  Boss Key.");
    help_line("                     U", "  -  UUdecode.");
    help_line("                   ESC", "  -  Exit.");
    tp_TextAttr = 0x00;
    set_split(SPLIT_STATUS);

    /* the boss screen: PANIC.BIN when the reader supplies one, else the DOS screen */
    boss_screen = (u8 far *)tp_GetMem(SCREEN_BYTES);
    f = fopen("PANIC.BIN", "rb");
    if (f != NULL) {
        fread(boss_screen, 1, SCREEN_BYTES, f);
        fclose(f);
    } else
        memcpy(boss_screen, dos_screen, SCREEN_BYTES);

    old_int9 = getvect(9);
    setvect(9, (void (*)(void))keyboard_isr);
}

/* 1000:10f4  Scrolls by one text line (16 scan lines), `step` scan lines per frame. */
static void smooth_scroll(int step, int direction)
{
    u16 target = (u16)(scroll_line + direction * 16);

    do {
        scroll_line = (u16)(scroll_line + direction * step);
        show_scroll_position();
    } while (scroll_line != target);
}

/* 1000:113b */
static void update_page_number(void)
{
    tp_GotoXY(7, 1);
    tp_TextAttr = 0x1F;
    tp_WriteInt((long)window_page[scroll_line / LINES_PER_PAGE], 4);
    tp_WriteStr("] Of[");
    tp_WriteInt((long)page_count, 4);
}

/*
 * 1000:1196  One line towards the start.  On a page boundary the neighbour screen is
 * loaded first; at screen 1 the view jumps to screen 7, which receives the same page.
 */
static void scroll_up(u8 step)
{
    u16 n;

    if (scroll_line % LINES_PER_PAGE == 0) {
        n = scroll_line / LINES_PER_PAGE;
        if (window_page[n] > 1) {
            if (n == 1) {
                window_page[7] = window_page[1];
                show_page(page[window_page[7]], 7 * SCREEN_BYTES);
                scroll_line = 7 * LINES_PER_PAGE;
                show_scroll_position_now();
                window_page[6] = (u16)(window_page[1] - 1);
                show_page(page[window_page[6]], 6 * SCREEN_BYTES);
            } else if (window_page[n - 1] != window_page[n] - 1) {
                window_page[n - 1] = (u16)(window_page[n] - 1);
                show_page(page[window_page[n - 1]], (u16)((n - 1) * SCREEN_BYTES));
            }
            smooth_scroll(step, -1);
        }
    } else
        smooth_scroll(step, -1);
    update_page_number();
}

/* 1000:1290  One line towards the end, the mirror image of scroll_up(). */
static void scroll_down(u8 step)
{
    u16 n;

    if (scroll_line % LINES_PER_PAGE == 0) {
        n = scroll_line / LINES_PER_PAGE;
        if (window_page[n] < page_count) {
            if (n == 7) {
                window_page[1] = window_page[7];
                show_page(page[window_page[1]], 1 * SCREEN_BYTES);
                scroll_line = 1 * LINES_PER_PAGE;
                show_scroll_position_now();
                window_page[2] = (u16)(window_page[1] + 1);
                show_page(page[window_page[2]], 2 * SCREEN_BYTES);
            } else if (window_page[n + 1] != window_page[n] + 1) {
                window_page[n + 1] = (u16)(window_page[n] + 1);
                show_page(page[window_page[n + 1]], (u16)((n + 1) * SCREEN_BYTES));
            }
            smooth_scroll(step, 1);
        }
    } else
        smooth_scroll(step, 1);
    update_page_number();
}

static void page_up(void)
{
    int i;

    for (i = 1; i <= 24; i++)
        scroll_up(8);
}

static void page_down(void)
{
    int i;

    for (i = 1; i <= 24; i++)
        scroll_down(8);
}

/* F1: slides the split line up over the help text and waits for the release of the key. */
static void show_help(void)
{
    int i;

    while (mouse_left)
        ;
    mouse_hide();
    for (i = SPLIT_STATUS; i >= SPLIT_HELP; i--) {
        if (i % 3 == 0)
            wait_retrace();
        set_split((u8)i);
    }
    while ((scan_code == (SC_F1 | SC_RELEASE) || scan_code == SC_F1) && !mouse_left)
        ;
    for (i = SPLIT_HELP; i <= SPLIT_STATUS; i++) {
        set_split((u8)i);
        if (i % 5 == 0)
            wait_retrace();
    }
    scan_code = 0;
    mouse_show();
}

/* B: shows the boss screen until another key or the left button is pressed. */
static void show_boss_screen(void)
{
    u8 far *saved;
    u16 saved_line;

    while (mouse_left)
        ;
    mouse_hide();
    set_split(SPLIT_NONE);
    saved = (u8 far *)tp_GetMem(SCREEN_BYTES);
    memmove(saved, VRAM(0), SCREEN_BYTES);
    memmove(VRAM(0), boss_screen, SCREEN_BYTES);
    saved_line = scroll_line;
    scroll_line = 0;
    show_scroll_position();
    while ((scan_code == SC_B || scan_code == (SC_B | SC_RELEASE)) && !mouse_left)
        ;
    memmove(VRAM(0), saved, SCREEN_BYTES);
    scroll_line = saved_line;
    show_scroll_position();
    tp_FreeMem(saved, SCREEN_BYTES);
    set_split(SPLIT_STATUS);
    mouse_show();
    while (mouse_left)
        ;
    scan_code = 0;
}

/* Status bar buttons, `col` is the column that was clicked. */
static void click_status_bar(u16 col)
{
    if (col == 0x16 || col == 0x17) {               /* "P^" */
        while (mouse_left)
            page_up();
    } else if (col == 0x19 || col == 0x1A) {        /* "Pv" */
        while (mouse_left)
            page_down();
    } else if (col == 0x1C || col == 0x1D)          /* "^^" */
        scroll_up(4);
    else if (col >= 0x2C && col <= 0x35)
        scan_code = SC_U;
    else if (col >= 0x37 && col <= 0x3C)
        scan_code = SC_B;
    else if (col >= 0x3E && col <= 0x47)
        scan_code = SC_F1;
    else if (col >= 0x49 && col <= 0x4E)
        scan_code = SC_ESC;
    else
        while (mouse_left)                          /* "vv" and any other column */
            scroll_down(4);
}

/* 1000:138d  Shows an article until ESC is pressed. */
static void view_article(const char *name)
{
    u8 saved_screen[SCREEN_BYTES];
    int i;

    load_article(name);
    mouse_hide();
    memmove(saved_screen, VRAM(0), SCREEN_BYTES);
    open_viewer();
    mouse_goto(0, 0);

    do {
        if (mouse_moved) {
            /* keep the pointer on row 0: VRAM screen 0 is the status bar */
            if (mouse_y >= 8)
                mouse_goto((u8)(mouse_x >> 3), 0);
            mouse_moved = 0;
        }
        while (mouse_right)
            scroll_up(4);
        if (mouse_left)
            click_status_bar((u16)(mouse_x >> 3));

        switch (scan_code) {
        case SC_UP:
        case SC_LEFT:
            scroll_up(4);
            break;
        case SC_PGUP:
            page_up();
            break;
        case SC_DOWN:
        case SC_RIGHT:
            scroll_down(4);
            break;
        case SC_PGDN:
            page_down();
            break;
        case SC_HOME:
            window_page[1] = 1;
            show_page(page[1], 1 * SCREEN_BYTES);
            scroll_line = 1 * LINES_PER_PAGE;
            show_scroll_position();
            break;
        case SC_END:
            window_page[7] = page_count;
            show_page(page[page_count], 7 * SCREEN_BYTES);
            scroll_line = 7 * LINES_PER_PAGE;
            show_scroll_position();
            break;
        case SC_F1:
            show_help();
            break;
        case SC_B:
            show_boss_screen();
            break;
        case SC_U:
            uudecode_article(name);
            while (mouse_left)
                ;
            scan_code = 0;
            break;
        }
    } while (scan_code != SC_ESC);

    setvect(9, old_int9);
    for (i = 1; i <= (int)page_count; i++)
        tp_FreeMem(page[i], PAGE_CHARS);
    tp_FreeMem(boss_screen, SCREEN_BYTES);
    memmove(VRAM(0), saved_screen, SCREEN_BYTES);
    for (i = SPLIT_NONE; i >= 0; i--) {
        if ((i & 7) == 7)
            wait_retrace();
        set_split((u8)i);
    }
    flush_keyboard();
}

/* ------------------------------------------------------------------------ */
/* the secret part                                                           */
/* ------------------------------------------------------------------------ */

#define SECRET_ANSI_FROM_END 0xB905L        /* position in 29ADATA3.DAT, from its end */
#define SECRET_ANSI_SIZE     0x7B28
#define GATE_FROM_END        0x058AL        /* position in 29ADATA1.DAT, from its end */

/* 1000:17ab  Reads the (still encrypted) ANSI animation. */
static void load_secret_ansi(u8 far **buf, u16 *size)
{
    FILE *f;

    *buf = (u8 far *)tp_GetMem(0xFFFF);
    *size = 0;
    f = fopen("29Adata3.dat", "rb");
    if (f == NULL)
        return;
    fseek(f, file_size(f) - SECRET_ANSI_FROM_END, SEEK_SET);
    *size = (u16)fread(*buf, 1, SECRET_ANSI_SIZE, f);
    fclose(f);
}

/*
 * 1000:182a  Calls a .COM image loaded at segment:0100.  The program returns with RETF and a
 * result in AL.  The original pushes its own return address, loads DS and ES with the
 * segment, clears the general registers (BP too) and "returns" into the image; the
 * stack stays that of the browser.
 */
static u8 call_com_image(u16 segment)
{
    u8 (far *entry)(void) = (u8 (far *)(void))MK_FP(segment, 0x0100);

    return entry();
}

/* FIFO of ANSI parameters: a linked list of 5-byte heap blocks */
typedef struct ParamNode {
    u8 value;
    struct ParamNode far *next;
} ParamNode;

/* 1000:1acd */
static void param_push(ParamNode far **head, u8 value)
{
    ParamNode far *node = (ParamNode far *)tp_GetMem(sizeof(ParamNode));
    ParamNode far *p;

    node->value = value;
    node->next = NULL;
    if (*head == NULL) {
        *head = node;
        return;
    }
    for (p = *head; p->next != NULL; p = p->next)
        ;
    p->next = node;
}

/* 1000:1b5e */
static u8 param_pop(ParamNode far **head)
{
    ParamNode far *node = *head;
    u8 value = node->value;

    *head = node->next;
    tp_FreeMem(node, sizeof(ParamNode));
    return value;
}

/* The author's mapping of ANSI colours: yellow and white are the bright ones. */
static const u8 ansi_color[8] = { 0, 4, 2, 14, 1, 5, 3, 15 };

/* ESC [ ... m */
static void ansi_set_attributes(ParamNode far **params, u8 *fg, u8 *bg, u8 *intensity)
{
    u8 n;

    while (*params != NULL) {
        n = param_pop(params);
        switch (n) {
        case 0:
            tp_TextAttr = 0x0F;
            *bg = 0;
            *fg = 15;
            *intensity = 1;
            tp_LowVideo();
            break;
        case 1:
            *intensity = 2;
            tp_HighVideo();
            break;
        case 4:
            *intensity = 0;
            tp_NormVideo();
            break;
        case 5:
            tp_TextColor((u8)(*fg + 0x80)); /* blink; undone by TextColor() below */
            break;
        case 7:
            *fg = 0;
            *bg = 15;
            tp_NormVideo();
            break;
        case 8:
            tp_TextColor(*bg);              /* undone below as well */
            break;
        default:
            if (n >= 30 && n <= 37)
                *fg = ansi_color[n - 30];
            else if (n >= 40 && n <= 47)
                *bg = ansi_color[n - 40];
            break;
        }
        tp_TextColor(*fg);
        tp_TextBackground(*bg);
        if (*intensity == 1)
            tp_LowVideo();
        else if (*intensity == 2)
            tp_HighVideo();
    }
}

/*
 * 1000:1ce3  Plays an ANSI file, about 10 characters per millisecond.
 * The initial values of fg and intensity are not set by the original (stack garbage);
 * they are only read after an "m" sequence.
 */
static void show_ansi(const u8 far *text, u16 size)
{
    ParamNode far *params = NULL;
    u8 in_escape = FALSE_, in_quotes = FALSE_;
    u8 number = 0, c, x, y;
    u8 saved_x = 1, saved_y = 1;
    u8 fg = 7, bg = 0, intensity = 0;
    u16 i, tick = 1;

    tp_TextAttr = 0;
    tp_ClrScr();
    tp_GotoXY(1, 1);
    for (i = 1; i <= size; i++) {
        if (tick == 10) {
            tick = 1;
            tp_Delay(1);
        } else
            tick++;
        c = text[i - 1];

        if (!in_escape) {
            if (c == 0x1B && text[i] == '[') {
                in_escape = TRUE_;
                number = 0;
                i++;
            } else if (c == 0x1A)
                break;
            else
                tp_WriteChar(c);
            continue;
        }
        if (in_quotes && c == '"') {
            in_quotes = FALSE_;
            continue;
        }
        if (c >= '0' && c <= '9') {
            number = (u8)(number * 10 + (c - '0'));
            continue;
        }

        switch (c) {
        case ';':
            param_push(&params, number);
            number = 0;
            break;
        case 'm':
            in_escape = FALSE_;
            param_push(&params, number);
            ansi_set_attributes(&params, &fg, &bg, &intensity);
            break;
        case 'H':
        case 'f':
            in_escape = FALSE_;
            if (params != NULL)
                tp_GotoXY(number, param_pop(&params));
            else
                tp_GotoXY(1, 1);
            break;
        case 'A':
            in_escape = FALSE_;
            if (tp_WhereY() != 1)
                tp_GotoXY(tp_WhereX(), (u8)(tp_WhereY() - (number ? number : 1)));
            break;
        case 'B':                           /* the limits 80 and 25 are swapped in B and C */
            in_escape = FALSE_;
            if (tp_WhereY() != 80)
                tp_GotoXY(tp_WhereX(), (u8)(tp_WhereY() + (number ? number : 1)));
            break;
        case 'C':
            in_escape = FALSE_;
            if (tp_WhereX() != 25)
                tp_GotoXY((u8)(tp_WhereX() + (number ? number : 1)), tp_WhereY());
            break;
        case 'D':
            in_escape = FALSE_;
            if (tp_WhereX() != 1)
                tp_GotoXY((u8)(tp_WhereX() - (number ? number : 1)), tp_WhereY());
            break;
        case 'J':
            in_escape = FALSE_;
            if (number == 2)
                tp_ClrScr();
            break;
        case 'K':
            in_escape = FALSE_;
            tp_ClrEol();
            break;
        case 's':
            in_escape = FALSE_;
            x = tp_WhereX();
            y = tp_WhereY();
            saved_x = x;
            saved_y = y;
            break;
        case 'u':
            in_escape = FALSE_;
            tp_GotoXY(saved_x, saved_y);
            break;
        case 'h':
        case 'l':
        case 'n':
            in_escape = FALSE_;
            break;
        case 'p':
            in_escape = FALSE_;
            while (params != NULL)
                param_pop(&params);
            break;
        case '"':
            in_quotes = TRUE_;
            break;
        }
    }
}

/* Runs the lights of the keyboard (Scroll, Num, Caps) until a key is pressed. */
static void animate_keyboard_leds(void)
{
    u8 led = 1;
    volatile u16 pause;

    while (!tp_KeyPressed()) {
        outportb(0x60, 0xED);
        for (pause = 0x200; pause != 0; pause--)
            ;
        outportb(0x60, led);
        led = (u8)(led << 1);
        if (led == 8)
            led = 1;
        tp_Delay(200);
    }
}

/*
 * 1000:1892  The secret part, entered by typing the password in the menu or by a click on the
 * pi sign of the picture with Ctrl and Shift held down.
 *
 * First a slot machine game has to be won (data/jackpot.c); then an ANSI animation, an
 * optional program SECRET.BIN (not distributed) and a hidden article are shown.
 */
static void secret_part(void)
{
    FILE *f;
    u8 far *image;
    u8 far *ansi;
    u16 size;

    mouse_hide();
    password_pos = 1;
    f = fopen("29Adata1.dat", "rb");
    if (f == NULL)
        return;                             /* the mouse pointer stays hidden */
    fseek(f, file_size(f) - GATE_FROM_END, SEEK_SET);
    image = (u8 far *)tp_GetMem(0xFFFF);
    size = (u16)fread(image + 0x100, 1, 0xFA00, f);
    decrypt(image, 0x100, size);
    fclose(f);

    tp_TextAttr = 0x07;
    tp_ClrScr();
    tp_GotoXY(20, 20);
    if (call_com_image((u16)FP_SEG(image)) == 0) {      /* jackpot */
        while (!tp_KeyPressed())
            ;
        flush_keyboard();

        load_secret_ansi(&ansi, &size);     /* the first block is never released */
        image = ansi;
        decrypt(image, 0, size);
        show_ansi(image, size);
        animate_keyboard_leds();
        flush_keyboard();

        f = fopen("secret.bin", "rb");
        if (f != NULL) {
            tp_TextAttr = 0x07;
            tp_ClrScr();
            tp_GotoXY(20, 20);
            size = (u16)fread(image + 0x100, 1, 0xFA00, f);
            decrypt(image, 0x100, size);
            fclose(f);
            call_com_image((u16)FP_SEG(image));
        }

        decrypt_article = TRUE_;
        view_article("secret.txt");
        decrypt_article = FALSE_;
    } else {
        while (!tp_KeyPressed())
            ;
        flush_keyboard();
    }
    restore_background();
    draw_menu_bar();
    draw_box();
    tp_FreeMem(image, 0xFFFF);
    mouse_show();
}

/* ------------------------------------------------------------------------ */
/* menu                                                                      */
/* ------------------------------------------------------------------------ */

/* 1000:1bb1 (nested in wait_event)  Alarm time = now + 5 minutes. */
static void set_alarm(u16 *h, u16 *m, u16 *s, u16 *s100)
{
    tp_GetTime(h, m, s, s100);
    *m += 5;
    if (*m > 59) {
        *m -= 60;
        if (*h == 23)
            *h = 0;
        else
            (*h)++;
    }
}

#define CP437_PI 0xE3

/*
 * 1000:1c12  Waits for a key or a mouse event.  Starts the screen saver after five idle minutes
 * or by a click on the '#' at the right end of the menu bar.
 */
static void wait_event(void)
{
    u16 alarm_h, alarm_m, alarm_s, alarm_s100;
    u16 h, m, s, s100;

    set_alarm(&alarm_h, &alarm_m, &alarm_s, &alarm_s100);
    do {
        tp_GetTime(&h, &m, &s, &s100);
        if (h == alarm_h && m == alarm_m && s == alarm_s) {
            run_screen_saver();
            set_alarm(&alarm_h, &alarm_m, &alarm_s, &alarm_s100);
        }
        if (mouse_left) {
            u16 col = (u16)(mouse_x >> 3), row = (u16)(mouse_y >> 3);

            if (*VRAM(row * 160 + col * 2) == CP437_PI
                && (*BIOS_KBD_FLAGS & 0x04) && (*BIOS_KBD_FLAGS & 0x03))
                secret_part();
            if ((mouse_x >> 3) == 79 && (mouse_y >> 3) == 1)
                run_screen_saver();
        }
    } while (!tp_KeyPressed() && !mouse_moved && !mouse_left && !mouse_right);
}

static u8 with_color(u8 attr, u8 fg)
{
    return (u8)((attr & 0xF0) + fg);
}

/* 1000:21cc  Draws rows 1-3 (menu titles) and 23-25 (magazine title). */
static void draw_menu_bar(void)
{
    const char *p;
    u8 i;

    mouse_hide();
    tp_GotoXY(1, 1);
    tp_TextAttr = 0x09;
    put_repeated(0xDC, 80);
    put_colored(0x1B, "   ");
    for (i = 1; i <= menu_count; i++) {
        if (i == cur_menu) {
            box_x = tp_WhereX();
            tp_TextAttr = 0x3F;
        }
        for (p = menus[i - 1].title; *p; p++)
            if (*p == '~')
                tp_TextAttr = with_color(tp_TextAttr, 14);
            else {
                tp_WriteChar((u8)*p);
                tp_TextAttr = with_color(tp_TextAttr, 15);
            }
        tp_TextAttr = 0x1B;
        put_repeated(' ', title_gap);
    }
    while (tp_WhereY() == 2 && tp_WhereX() <= 79)
        tp_WriteChar(' ');
    tp_GotoXY(80, 2);
    tp_WriteChar('#');
    tp_TextAttr = 0x08;
    put_repeated(0xDF, 80);

    tp_GotoXY(1, 23);
    tp_TextAttr = 0x09;
    put_repeated(0xDC, 80);
    put_colored(0x1E, "                                 29A Magazine"
                      "                                   ");
    tp_TextAttr = 0x08;
    put_repeated(0xDF, 79);
    VRAM(0x0F9E)[0] = 0xDF;                 /* the last cell, without scrolling the screen */
    VRAM(0x0F9E)[1] = tp_TextAttr;
    mouse_show();
}

/* 1000:2415  Draws the pull-down box of the current menu, if one is open. */
static void draw_box(void)
{
    const Menu *menu;
    const char *text;
    u8 i, j, n, len;

    if (!box_open || cur_menu >= menu_count)
        return;
    menu = &menus[cur_menu - 1];
    n = item_count[cur_menu];

    mouse_hide();
    box_width = 0;
    for (i = 1; i <= n; i++) {
        len = (u8)strlen(menu->items[i - 1]);
        if (strchr(menu->items[i - 1], '~') != NULL)
            len--;
        if (len > box_width)
            box_width = len;
    }
    if (box_x + box_width > 78)
        box_x = (u8)(78 - box_width);

    tp_GotoXY(box_x, 4);
    tp_TextAttr = 0x19;
    tp_WriteChar(0xDB);
    put_repeated(0xDF, box_width);
    tp_WriteChar(0xDB);

    if (strcmp(menu->items[cur_item[cur_menu] - 1], SEPARATOR) == 0)
        cur_item[cur_menu]++;

    for (i = 1; i <= n; i++) {
        text = menu->items[i - 1];
        len = (u8)strlen(text);
        tp_GotoXY(box_x, (u8)(i + 4));
        tp_TextAttr = 0x19;
        tp_WriteChar(0xDB);
        tp_TextAttr = (u8)(cur_item[cur_menu] == i ? 0x4F : 0x1F);
        if (strcmp(text, SEPARATOR) == 0)
            put_repeated(0xC4, box_width);
        else
            for (j = 1; j <= box_width; j++)
                if (j > len)
                    tp_WriteChar(' ');
                else if (text[j - 1] == '~') {
                    item_hotkey[i] = upcase((u8)text[j]);
                    tp_TextAttr = with_color(tp_TextAttr, 14);
                } else {
                    tp_WriteChar((u8)text[j - 1]);
                    tp_TextAttr = with_color(tp_TextAttr, 15);
                }
        if (strchr(text, '~') != NULL)
            tp_WriteChar(' ');              /* makes up for the invisible '~' */
        tp_TextAttr = 0x19;
        tp_WriteChar(0xDB);
        tp_TextAttr = 0x10;                 /* shadow */
        tp_WriteChar(0xDB);
    }

    tp_GotoXY(box_x, (u8)(n + 5));
    tp_TextAttr = 0x19;
    tp_WriteChar(0xDB);
    put_repeated(0xDC, box_width);
    tp_WriteChar(0xDB);
    tp_TextAttr = 0x10;
    tp_WriteChar(0xDB);
    tp_GotoXY((u8)(box_x + 2), (u8)(n + 6));
    put_repeated(0xDB, box_width + 1);
    mouse_show();
}

/* 1000:28a8  Repaints rows 4-22 of the picture, which removes the box. */
static void restore_background(void)
{
    mouse_hide();
    memmove(VRAM(0x01E0), main_screen + 0x01E0, 0x0BE0);
    mouse_show();
}

static void box_loop(void);

/* 1000:28cf  Selects a menu title with the mouse (row 1). */
static void mouse_on_menu_bar(void)
{
    u8 col = (u8)(mouse_x >> 3), row = (u8)(mouse_y >> 3);
    u8 i;

    if (row != 1)
        return;
    /* the original has no upper limit and walks into the hot key tables on the far right;
       every index above menu_count is ignored below, so the limit changes nothing */
    for (i = 1; i <= menu_count && (int)col > (int)title_end[i] - (int)title_gap; i++)
        ;
    if (i == menu_count) {                  /* "Exit" */
        if (cur_menu != i) {
            restore_background();
            cur_menu = i;
            draw_menu_bar();
        }
        if (mouse_left) {
            leave_box = TRUE_;
            quit = TRUE_;
        }
    } else if (i < menu_count) {
        if (cur_menu == i && box_open)
            return;
        restore_background();
        cur_menu = i;
        draw_menu_bar();
        if (box_open)
            draw_box();
        else {
            box_open = TRUE_;
            draw_box();
            leave_box = FALSE_;
            do {
                mouse_moved = 0;
                box_loop();
            } while (!leave_box);
        }
    }
}

/*
 * 1000:29b1  File name of a menu item: "29A#1" and ".<menu>_<item>", items above nine are
 * lettered from 'a'.  (The original also counts the non-separator items, unused.)
 */
static void article_name(char *base, char *ext, u8 menu, u8 item)
{
    char *p;

    strcpy(base, "29A#");
    base[4] = issue_digit;
    base[5] = '\0';

    p = ext;
    *p++ = '.';
    *p++ = (char)('0' + menu);
    *p++ = '_';
    *p++ = (char)(item < 10 ? '0' + item : item_letter[item - 10]);
    *p = '\0';
}

static void select_menu(u8 menu)
{
    cur_menu = menu;
    restore_background();
    draw_menu_bar();
    draw_box();
}

/* 1000:2af8  Handles one event while a pull-down box is open. */
static void box_loop(void)
{
    char base[16], ext[16], path[32];
    u16 key = 0;                            /* not initialised by the original */
    u8 col, row, i, n;

    box_open = TRUE_;
    wait_event();
    if (mouse_moved || mouse_left || mouse_right) {
        mouse_on_menu_bar();
        col = (u8)(mouse_x >> 3);
        row = (u8)(mouse_y >> 3);
        if (col >= box_x && col < box_x + box_width
            && row > 3 && row < item_count[cur_menu] + 4) {
            cur_item[cur_menu] = (u8)(row - 3);
            if (mouse_left || mouse_right)
                key = KEY_ENTER;
            else
                draw_box();
        }
        mouse_moved = 0;
    } else {
        key = upcase(tp_ReadKey());
        if (key == 0) {
            key = tp_ReadKey();
            for (i = 1; i <= menu_count; i++)
                if (menu_hotkey[i] == key) {
                    cur_menu = i;
                    draw_menu_bar();
                    key = 0;
                    restore_background();
                    if (cur_menu < menu_count)
                        draw_box();
                    else {
                        quit = TRUE_;
                        leave_box = TRUE_;
                    }
                    break;
                }
        } else
            for (i = 1; i <= item_count[cur_menu]; i++)
                if (item_hotkey[i] == key) {
                    cur_item[cur_menu] = i;
                    draw_box();
                    key = KEY_ENTER;
                    break;
                }
    }

    /* Characters and scan codes are not told apart: 'P', 'H', 'M' and 'K' are arrows too. */
    n = item_count[cur_menu];
    switch (key) {
    case SC_DOWN:
        if (cur_item[cur_menu] == n)
            cur_item[cur_menu] = 1;
        else
            cur_item[cur_menu]++;
        draw_box();
        break;
    case KEY_ENTER:
        if (cur_menu == menu_count) {
            leave_box = TRUE_;
            quit = TRUE_;
            break;
        }
        article_name(base, ext, cur_menu, cur_item[cur_menu]);
        strcpy(path, base);
        strcat(path, ext);
        if (tp_FileExists(path))
            view_article(path);
        select_menu(cur_menu);
        break;
    case SC_UP:
        if (cur_item[cur_menu] == 1)
            cur_item[cur_menu] = n;
        else {
            cur_item[cur_menu]--;
            if (strcmp(menus[cur_menu - 1].items[cur_item[cur_menu] - 1], SEPARATOR) == 0)
                cur_item[cur_menu]--;
        }
        draw_box();
        break;
    case SC_RIGHT:
        select_menu((u8)(cur_menu == menu_count ? 1 : cur_menu + 1));
        break;
    case SC_LEFT:
        select_menu((u8)(cur_menu == 1 ? menu_count : cur_menu - 1));
        break;
    case KEY_ESC:
        box_open = FALSE_;
        leave_box = TRUE_;
        restore_background();
        draw_menu_bar();
        break;
    }
}

/* 1000:2e34  Handles one key while no box is open; the password is recognised here. */
static void menu_bar_loop(void)
{
    u8 key, i;

    box_open = FALSE_;
    do {
        wait_event();
        if (mouse_moved || mouse_left || mouse_right)
            mouse_on_menu_bar();
    } while (!tp_KeyPressed() && !quit);
    if (quit)
        return;

    key = tp_ReadKey();
    if (key == password[password_pos - 1] - password_pos)
        password_pos++;
    else if (key == password[0] - 1)
        password_pos = 2;
    else
        password_pos = 1;
    if (password_pos > PASSWORD_LEN)
        secret_part();

    if (key == 0) {
        key = tp_ReadKey();
        for (i = 1; i <= menu_count; i++)
            if (menu_hotkey[i] == key) {
                cur_menu = i;
                draw_menu_bar();
                key = KEY_ENTER;
            }
    }

    switch (key) {
    case SC_DOWN:
    case KEY_ENTER:
        if (cur_menu == menu_count)
            quit = TRUE_;
        else {
            box_open = TRUE_;
            draw_box();
            leave_box = FALSE_;
            do
                box_loop();
            while (!leave_box);
        }
        break;
    case SC_RIGHT:
        cur_menu = (u8)(cur_menu == menu_count ? 1 : cur_menu + 1);
        draw_menu_bar();
        break;
    case SC_LEFT:
        cur_menu = (u8)(cur_menu == 1 ? menu_count : cur_menu - 1);
        draw_menu_bar();
        break;
    case KEY_ESC:
        quit = TRUE_;
        break;
    }
}

/* ------------------------------------------------------------------------ */
/* palette fades and start-up                                                */
/* ------------------------------------------------------------------------ */

/* 1000:2f95  64 steps from the current palette up to the saved one. */
static void fade_in(void)
{
    int step, color, j;
    u8 rgb[3];

    for (step = 1; step <= 64; step++) {
        wait_retrace();
        for (color = 0; color <= 255; color++) {
            outportb(0x3C7, color);
            for (j = 0; j < 3; j++)
                rgb[j] = inportb(0x3C9);
            for (j = 0; j < 3; j++)
                if (rgb[j] < dac_saved[color][j])
                    rgb[j]++;
            outportb(0x3C8, color);
            for (j = 0; j < 3; j++)
                outportb(0x3C9, rgb[j]);
        }
    }
}

/* 1000:3063  64 steps down to black. */
static void fade_out(void)
{
    int step, color, j;
    u8 rgb[3];

    for (step = 1; step <= 64; step++) {
        wait_retrace();
        for (color = 0; color <= 255; color++) {
            outportb(0x3C7, color);
            for (j = 0; j < 3; j++)
                rgb[j] = inportb(0x3C9);
            for (j = 0; j < 3; j++)
                if (rgb[j] > 0)
                    rgb[j]--;
            outportb(0x3C8, color);
            for (j = 0; j < 3; j++)
                outportb(0x3C9, rgb[j]);
        }
    }
}

/* Part of main: counts menus and items, computes the layout and the Alt hot keys. */
static void init_menus(void)
{
    const char *title;
    const char *p;
    u8 i, n, total = 0;

    menu_count = 0;
    for (i = 1; i <= MAX_MENUS && menus[i - 1].title != NULL; i++) {
        total = (u8)(total + strlen(menus[i - 1].title));
        menu_count++;
        menu_hotkey[i] = 0;
    }
    title_gap = (u8)((80 - total) / (menu_count + 1));
    title_end[0] = 4;

    for (i = 1; i <= menu_count; i++) {
        title = menus[i - 1].title;
        cur_item[i] = 1;
        for (n = 0; n < MAX_ITEMS && menus[i - 1].items[n] != NULL; n++)
            ;
        item_count[i] = n;
        title_end[i] = (u8)(strlen(title) + title_end[i - 1] + title_gap);
        p = strchr(title, '~');
        if (p != NULL)
            title_end[i]--;
        if (p != NULL && p[1] != '\0') {
            if (p[1] >= '0' && p[1] <= '9')
                menu_hotkey[i] = alt_digit[p[1] - '0'];
            else
                menu_hotkey[i] = alt_letter[upcase((u8)p[1]) - 'A'];
        }
    }
}

/* 1000:3118 */
int main(void)
{
    int i, j;

    tp_CheckBreak = 0;
    decrypt_article = FALSE_;
    dos_cursor_x = tp_WhereX();
    dos_cursor_y = tp_WhereY();
    memmove(dos_screen, VRAM(0), SCREEN_BYTES);
    tp_ClrScr();
    for (i = 0; i <= 255; i++) {
        outportb(0x3C7, i);
        for (j = 0; j < 3; j++)
            dac_saved[i][j] = inportb(0x3C9);
    }
    for (i = 0; i <= 255; i++) {
        outportb(0x3C8, i);
        for (j = 0; j < 3; j++)
            outportb(0x3C9, 0);
    }
    hide_cursor();
    password_pos = 1;
    tp_ClrScr();
    memmove(VRAM(0), main_screen, SCREEN_BYTES);

    init_menus();
    cur_menu = 1;
    quit = FALSE_;
    draw_menu_bar();
    mouse_detect();
    mouse_goto(0, 1);

    regs.ax = 0x14;                         /* exchange the event handler */
    regs.cx = 0xFFFF;
    regs.es = (u16)FP_SEG((const void *)mouse_event);
    regs.dx = (u16)FP_OFF((const void *)mouse_event);
    tp_Intr(0x33, &regs);                   /* also called without a mouse */
    old_mouse_handler = regs;

    fade_in();
    do
        menu_bar_loop();
    while (!quit);
    fade_out();

    tp_Intr(0x33, &old_mouse_handler);
    mouse_hide();
    show_cursor();
    tp_GotoXY(dos_cursor_x, dos_cursor_y);
    memmove(VRAM(0), dos_screen, SCREEN_BYTES);
    fade_in();
    tp_Halt(0);
    return 0;
}
