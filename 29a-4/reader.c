/*
 * 29A issue #4 - reader (29A-4.EXE, a GUI-subsystem program that opens its own console).
 * Reconstructed from 29A-4.EXE (Visual C++ 6, not packed), SHA-1
 * 0069d2992918c2d46db8b8a92d0ae6509958655c.  The same file ships
 * in the "29a-4s" (Spanish) package.
 *
 * 80x50 text screen with a menu tree (CONFIG\ARTICLES.INI) over an ANSI picture
 * (CONFIG\29A.ANS) or an animation, an article viewer with search and keyword
 * colouring (CONFIG\COLORnn.INI), MP3 music, and a hidden quiz that opens
 * CONFIG\SECRET.29A.
 *
 * Command line: -music:on|off -animation:on|off -mouse:on|off
 *               -srccolor:on|off -volume:NN
 */
#define XAUDIO_SDK_32
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "xaudio_api.h"

#define ISSUE_TITLE    "29A zine issue #4"
#define SONG_FILE      "SONG.MP3"

#define SCREEN_W       80
#define SCREEN_H       50
#define SCREEN_CELLS   (SCREEN_W * SCREEN_H)

#define MAX_MENUS      256
#define MAX_ITEMS      256
#define MENU_ITEMS     128
#define MENU_LEVELS    32
#define SUBMENU_EXIT   (-1)

#define VIEW_W         78               /* article window without the frame */
#define VIEW_H         48
#define FIND_MAX       52
#define MAX_KEYWORDS   1000

#define ATTR_BOX       0x3f
#define ATTR_FIELD     0xf0
#define ATTR_SELECTED  0x70
#define ATTR_FRAME     0x0a
#define ATTR_TITLE     0xa0
#define ATTR_TEXT      0x0f
#define ATTR_FOUND     0xc0             /* OR-ed to matches of "Find" */
#define CELL_EOL       ((char)0xff)     /* end-of-line mark in article text */

#define QUIZ_LENGTH    20
#define QUIZ_FAILED    0x29a

typedef struct Menu {                   /* 0x210 bytes */
    int x, y, w, count;
    int items[MENU_ITEMS];
} Menu;

typedef struct MenuItem {               /* 0x308 bytes */
    char title[256];
    char file[256];
    char colors[256];                   /* colour definition file or "*" */
    int  submenu;                       /* 0: article, -1: exit, n: menu n */
    int  tab;
} MenuItem;

typedef struct Cell { char ch, attr; } Cell;            /* article text */

typedef struct Keyword { const char *text; int length; char attr; } Keyword;

typedef struct QuizItem { const char *question, *answer[3]; int correct; } QuizItem;

#include "quiz.inc"

/* The sequence "2 9 a <space> 2 0 0 0" typed in the menu, digits and "a" on the
   numeric keypad (see on_menu_key), starts the quiz. */
enum { SECRET_NONE = 0, SECRET_QUIZ = 8 };

/* ---- options, 0040c030 ---- */
static int music_on = 1;                /* 0040c030 */
static int animation_on = 1;            /* 0040c034 */
static int mouse_on = 1;                /* 0040c038 */
static int source_color_on = 1;         /* 0040c03c */
static int volume = 50;                 /* 0040c040 */
static volatile int running = 1;        /* 0040c044 */
static int animation_kind = 2;          /* 0040c048 */
static int animation_frames = 10;       /* 0040c04c */

/* ---- article ---- */
static int     keyword_count;                   /* 0040d6d0 */
static Keyword keywords[MAX_KEYWORDS];          /* 0040d6d8 */
static int     find_length;                     /* 00469bc0 */
static char    find_text[FIND_MAX + 4];         /* 00469bc4 */
static char    article_title[260];              /* 00469bfc */
static int     scroll_x, scroll_y;              /* 00469d48, 00469d4c */
static int     text_width, text_lines;          /* 00469d50, 00469d54 */
static int     article_size;                    /* 00469d58 */
static Cell   *text_cells;                      /* 00469d60 */
static int     help_visible;                    /* 00469d64 */
static int     find_dialog;                     /* 00469d68 */
static int     loading;                         /* 00469d6c */
static int     found;                           /* 00469d70 */
static int     in_article;                      /* 00469d74 */

/* ---- menus ---- */
static Menu     menus[MAX_MENUS];               /* 004105b8 */
static MenuItem items[MAX_ITEMS];               /* 004315b8 */
static int      open_menu[MENU_LEVELS];         /* 00461db8 */
static int      selected[MENU_LEVELS];          /* 00461e38 */
static int      menu_level;                     /* 00461eb8 */

/* ---- screen ---- */
static int       loading_phase;                 /* 00461ebc */
static CHAR_INFO ansi_screen[SCREEN_CELLS];     /* 00461ec0 */
static CHAR_INFO screen[SCREEN_CELLS];          /* 00465d40: composed here, then copied */
static HANDLE    console_in;                    /* 00469d24 */
static HANDLE    console_a, console_b;          /* 00469d28, 00469d2c */
static HANDLE   *back_console;                  /* 00469d30 */
static HWND      console_window;                /* 00469d00 */
static HANDLE    input_thread;                  /* 00469d20 */
static int       ansi_size;                     /* 00469d5c */

/* ---- others ---- */
static HKEY  console_key;                       /* 00469d38 */
static DWORD old_full_screen, old_window_size, old_buffer_size;    /* 00469d18, 14, 10 */
static DWORD size_full_screen, size_window_size, size_buffer_size; /* 00469d0c, 08, 04 */
static volatile int volume_changed;             /* 00469d1c */
static XA_Player **player;                      /* 00469d34 */
static int   secret_state;                      /* 00469d3c */
static int   quiz_index, quiz_errors;           /* 00469d40, 00469d44 */

/* ------------------------------------------------------------------ */
/* drawing                                                            */
/* ------------------------------------------------------------------ */

static CHAR_INFO *cell_at(int x, int y) { return &screen[y * SCREEN_W + x]; }

static void put(int x, int y, unsigned char ch, WORD attr)
{
    cell_at(x, y)->Char.AsciiChar = (char)ch;
    cell_at(x, y)->Attributes = attr;
}

/* 004036f0: double-line box with an optional title in the top line */
static void draw_box(int x, int y, int w, int h, const char *title)
{
    int left = title == NULL ? 0 : (int)strlen(title);
    int row, col;

    for (row = y; row < y + h; row++)
        for (col = x; col < x + w; col++) {
            unsigned char ch = ' ';
            WORD attr = ATTR_BOX;
            if (row == y && left > 0 && col > x + 1) {
                ch = *title++;
                left--;
                attr = ATTR_FIELD;
            } else if (row == y || row == y + h - 1) {
                ch = 0xcd;
            } else if (col == x || col == x + w - 1) {
                ch = 0xba;
            }
            put(col, row, ch, attr);
        }
    cell_at(x, y)->Char.AsciiChar = (char)0xc9;
    cell_at(x + w - 1, y)->Char.AsciiChar = (char)0xbb;
    cell_at(x, y + h - 1)->Char.AsciiChar = (char)0xc8;
    cell_at(x + w - 1, y + h - 1)->Char.AsciiChar = (char)0xbc;
}

/* 00403840: characters only, the attributes stay */
static void draw_text(int x, int y, const char *text)
{
    CHAR_INFO *c = cell_at(x, y);
    while (*text != '\0')
        (c++)->Char.AsciiChar = *text++;
}

/* 00403870 */
static void draw_menu(int menu, int level)
{
    const Menu *m = &menus[menu];
    int i, col;

    draw_box(m->x, m->y, m->w, m->count + 2, NULL);
    for (i = 0; i < m->count; i++) {
        draw_text(m->x + 1, m->y + 1 + i, items[m->items[i]].title);
        if (items[m->items[i]].submenu > 0)
            cell_at(m->x + m->w - 2, m->y + 1 + i)->Char.AsciiChar = '>';
        if (i == selected[level])
            for (col = m->x + 1; col < m->x + m->w - 1; col++)
                cell_at(col, m->y + 1 + i)->Attributes = ATTR_SELECTED;
    }
}

/* Background animations; green on black, one new picture per frame */

static WORD random_green(void) { return (rand() & 1) ? 0x0a : 0x02; }

/* 00403990: assembler snippets.  XOR is listed twice in the original too. */
static int animate_mnemonics(void)
{
    static const char words[50][4] = {
        "MOV", "ADD", "SUB", "XOR", "AND", "XOR", "OR ", "NOT", "DEC", "INC",
        "EAX", "EBX", "ECX", "EDX", "ESI", "EDI", "EBP", "LEA", "ROL", "ROR",
        "POP", "+00", "0FF", "PE ", "MZ ", "RET", "JMP", "JNZ", "JNE", "JC ",
        "JNC", "EQU", "DB ", "00h", "FFh", "AL ", "AH ", "BL ", "BH ", "CL ",
        "CH ", "DL ", "DH ", "INT", "03h", "21h", "13h", "DW ", "DD ", "DUP"
    };
    int pos = 0, i, r;
    WORD attr;

    do {
        attr = random_green();
        if (rand() & 1)
            attr |= 2;                          /* no effect */
        r = rand() & 0x7f;
        for (i = 0; i < 4; i++, pos++) {
            int word = r < 50 && pos - i < SCREEN_CELLS - 4;    /* decided at i == 0 */
            screen[pos].Char.AsciiChar = word && i < 3 ? words[r][i] : ' ';
            screen[pos].Attributes = word ? attr : 2;
        }
    } while (pos < SCREEN_CELLS);
    return 1;
}

static int animate_two_chars(char a, char b)
{
    int i, r;
    for (i = 0; i < SCREEN_CELLS; i++) {
        r = rand() & 3;
        screen[i].Char.AsciiChar = r == 0 ? a : r == 1 ? b : ' ';
        screen[i].Attributes = random_green();
    }
    return 1;
}

/* 00403c60 */
static int animate_blocks(void) { return animate_two_chars((char)0xb0, (char)0xb1); }
/* 00403d60 */
static int animate_bits(void) { return animate_two_chars('0', '1'); }

/* 00403cb0: hex digits in vertical stripes */
static int animate_hex(void)
{
    int column = rand() & 7, period = (rand() & 7) + 1, i;
    for (i = 0; i < SCREEN_CELLS; i++) {
        screen[i].Char.AsciiChar = "0123456789ABCDEF"[rand() & 15];
        screen[i].Attributes = column > 3 ? 0x0a : 0x02;
        if (++column >= period)
            column = 0;
    }
    return 1;
}

/* 00405740 */
static void draw_ansi_background(void)
{
    int i;
    for (i = 0; i < SCREEN_CELLS; i++)
        screen[i] = ansi_screen[i];
}

/* 00404590: article text, frame and scroll bar */
static void draw_article(void)
{
    int row, col, i, thumb;

    for (row = 0; row < VIEW_H; row++)
        for (col = 0; col < VIEW_W; col++) {
            const Cell *c = &text_cells[text_width * (scroll_y + row) + scroll_x + col];
            put(col + 1, row + 1, c->ch == CELL_EOL ? ' ' : c->ch,
                (WORD)(source_color_on ? (short)c->attr : 7));
        }

    put(0, 0, 0xda, ATTR_FRAME);
    put(1, 0, 0xc4, ATTR_FRAME);
    put(2, 0, ' ', ATTR_TITLE);
    for (col = 3, i = 0; article_title[i] != '\0'; i++)
        put(col++, 0, article_title[i], ATTR_TITLE);
    put(col++, 0, ' ', ATTR_TITLE);
    for (; col < SCREEN_W - 1; col++)
        put(col, 0, 0xc4, ATTR_FRAME);
    put(col, 0, 0xbf, ATTR_FRAME);

    put(0, 49, 0xc0, ATTR_FRAME);
    for (col = 1; col <= VIEW_W; col++)
        put(col, 49, 0xc4, ATTR_FRAME);
    put(79, 49, 0xd9, ATTR_FRAME);

    thumb = scroll_y * 46 / text_lines + 2;
    if (scroll_y + VIEW_H >= text_lines)
        thumb = 47;
    for (row = 1; row <= VIEW_H; row++) {
        put(0, row, 0xb3, ATTR_FRAME);
        if (row == 1)
            put(79, row, '-', ATTR_TITLE);
        else if (row == VIEW_H)
            put(79, row, '+', ATTR_TITLE);
        else
            put(79, row, row == thumb ? 0xfe : 0xb3, ATTR_FRAME);
    }
}

/* 00404780 */
static void draw_help(void)
{
    static const char *const menu_help[] = {
        "             Esc - Exit",
        "              F1 - Help On/Off",
        "              F2 - Animation ON/OFF",
        "           1-9/0 - Volume ( 1=Min 9=Max 0=Off )",
        "         Up/Down - Select article",
        "      Left/Right - Open/Close menu item"
    };
    static const char *const find_help[] = {
        "             Esc - Cancel search",
        "             Del - Delete character",
        "           Enter - Search",
        "              F1 - Help On/Off",
        "              F2 - Article color ON/OFF",
        "         Up/Down - Scroll line",
        "      Left/Right - Horizontal scroll",
        " PageUp/PageDown - Scroll page"
    };
    static const char *const article_help[] = {
        "             Esc - Exit article",
        "              F1 - Help On/Off",
        "              F2 - Article color ON/OFF",
        "              F3 - Find",
        "              F4 - Find next",
        "           1-9/0 - Volume ( 1=Min 9=Max 0=Off )",
        "         Up/Down - Scroll line",
        "      Left/Right - Horizontal scroll",
        " PageUp/PageDown - Scroll page"
    };
    int i;

    if (!in_article) {
        draw_box(2, 39, 50, 8, "Help");
        for (i = 0; i < 6; i++)
            draw_text(3, 40 + i, menu_help[i]);
    } else if (find_dialog) {
        draw_box(28, 37, 50, 10, "Help");
        for (i = 0; i < 8; i++)
            draw_text(29, 38 + i, find_help[i]);
    } else {
        draw_box(28, 2, 50, 11, "Help");
        for (i = 0; i < 9; i++)
            draw_text(29, 3 + i, article_help[i]);
    }
}

/* 00404930 */
static void draw_find_dialog(void)
{
    int col;
    draw_box(12, 21, 56, 6, "Find");
    draw_text(13, 25, "Enter string to find and press ENTER ( Esc to cancel )");
    for (col = 14; col < 14 + FIND_MAX; col++)
        cell_at(col, 23)->Attributes = ATTR_FIELD;
    draw_text(14, 23, find_text);
}

/* 00404980 */
static void draw_loading(void)
{
    char text[12];
    sprintf(text, "Loading %c ", "|/-\\"[loading_phase & 3]);
    draw_box(33, 22, 14, 3, NULL);
    draw_text(35, 23, text);
    loading_phase++;
}

/* 00401a30 */
static void draw_quiz(const QuizItem *q)
{
    draw_box(5, 15, 70, 20, "Secret area!!!");
    draw_text(7, 19, "Answer to the following questions...");
    draw_text(7, 21, q->question);
    draw_text(7, 24, q->answer[0]);
    draw_text(7, 25, q->answer[1]);
    draw_text(7, 26, q->answer[2]);
}

/* 004049e0 */
static void draw_quiz_failed(void)
{
    char word[16], text[256];
    draw_box(35, 20, 25, 7, NULL);
    strcpy(word, "Error");
    if (quiz_errors > 1)
        strcat(word, "s");
    sprintf(text, "You made %d %s...", quiz_errors, word);
    draw_text(37, 22, text);
    draw_text(37, 24, "Press ESC to continue");
}

/* ------------------------------------------------------------------ */
/* ANSI picture                                                       */
/* ------------------------------------------------------------------ */

/* one SGR parameter list; bold survives between sequences, background does not */
static void ansi_colors(const int *param, int count, int *fg, int *bg, WORD *bold)
{
    int t;

    *bg = 0;
    for (; count > 0; count--, param++)
        switch (*param) {
        case 0:  *bold = 0;                     /* fall through */
        case 37: *fg = 7; break;
        case 1:  *bold = FOREGROUND_INTENSITY; break;
        case 7:  t = *fg; *fg = *bg; *bg = t; break;
        case 30: *fg = 0; break;
        case 31: *fg = 4; break;
        case 32: *fg = 2; break;
        case 33: *fg = 6; break;
        case 34: *fg = 1; break;
        case 35:                                /* sic: magenta shown as cyan */
        case 36: *fg = 3; break;
        case 40: *bg = 0; break;
        case 41: *bg |= 0x40; break;
        case 42: *bg |= 0x20; break;
        case 43: *bg |= 0x60; break;
        case 44: *bg |= 0x10; break;
        case 45:                                /* sic */
        case 46: *bg |= 0x30; break;
        case 47: *bg |= 0x70; break;
        }
}

/* 00405240: renders into ansi_screen; coordinates of ESC[y;xH are used as 0-based */
static void parse_ansi(const unsigned char *text)
{
    int pos, x = 0, y = 0, saved_x = 0, saved_y = 0;
    int fg = 7, bg = 0;                 /* fg is uninitialised in the original */
    WORD bold = 0;                      /* same */
    char number[8];                     /* sic: no overflow check */
    int param[16], params, n;
    BOOL in_sequence;

    for (pos = 0; pos < SCREEN_CELLS; pos++) {
        screen[pos].Char.AsciiChar = ' ';
        screen[pos].Attributes = 0x0f;
    }
    pos = 0;
    while (pos < ansi_size) {
        if (text[pos] != 0x1b) {
            if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H) {
                ansi_screen[y * SCREEN_W + x].Char.AsciiChar = (char)text[pos];
                ansi_screen[y * SCREEN_W + x].Attributes = (WORD)(fg | bold | bg);
            }
            pos++;
            if (++x >= SCREEN_W) {
                x = 0;
                y++;
            }
            continue;
        }
        if (text[++pos] != '[')
            continue;
        pos++;
        n = params = 0;
        for (in_sequence = TRUE; in_sequence; pos++) {
            unsigned char c;
            if (pos >= ansi_size)
                return;
            c = text[pos];
            if (c >= '0' && c <= '9') {
                number[n++] = c;
                continue;
            }
            switch (c) {
            case ';':
                number[n] = '\0';
                param[params++] = number[0] == '\0' ? 0 : atoi(number);
                n = 0;
                break;
            case 'A': number[n] = '\0'; y -= number[0] == '\0' ? 1 : atoi(number); in_sequence = FALSE; break;
            case 'B': number[n] = '\0'; y += number[0] == '\0' ? 1 : atoi(number); in_sequence = FALSE; break;
            case 'C': number[n] = '\0'; x += number[0] == '\0' ? 1 : atoi(number); in_sequence = FALSE; break;
            case 'D': number[n] = '\0'; x -= number[0] == '\0' ? 1 : atoi(number); in_sequence = FALSE; break;
            case 'H':
            case 'f':
                number[n] = '\0';
                x = number[0] == '\0' ? 0 : atoi(number);
                y = param[0];
                in_sequence = FALSE;
                break;
            case 'm':
                number[n] = '\0';
                param[params++] = number[0] == '\0' ? 0 : atoi(number);
                ansi_colors(param, params, &fg, &bg, &bold);
                in_sequence = FALSE;
                break;
            case 's': saved_x = x; saved_y = y; in_sequence = FALSE; break;
            case 'u': x = saved_x; y = saved_y; in_sequence = FALSE; break;
            }
        }
    }
}

/* 00405170 */
static BOOL load_ansi(const char *name)
{
    HANDLE file = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    unsigned char *text;
    DWORD done;
    BOOL ok = FALSE;

    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    ansi_size = GetFileSize(file, NULL);
    if (ansi_size != 0 &&
        (text = VirtualAlloc(NULL, ansi_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) != NULL) {
        if (ReadFile(file, text, ansi_size, &done, NULL) && done == (DWORD)ansi_size) {
            parse_ansi(text);
            ok = TRUE;
        }
        VirtualFree(text, 0, MEM_RELEASE);      /* here and below: original flags 0xc000 */
    }
    CloseHandle(file);
    return ok;
}

/* ------------------------------------------------------------------ */
/* menu file                                                          */
/* ------------------------------------------------------------------ */

/*
 * 00403db0: CONFIG\ARTICLES.INI has five lines per item; empty lines are skipped:
 *   title / number of the menu it belongs to / tab size / colour file or "*" / path
 * Path "*" makes a submenu (numbered 1, 2, ... in file order), "#" the exit item.
 */
static BOOL load_menus(void)
{
    char line[256], title[256], colors[256], *out;
    HANDLE file;
    DWORD size, done;
    char *text, *p;
    int i, left, field = 0, menu = 0, tab = 7, item = 0, submenus = 0;

    for (i = 0; i < MAX_MENUS; i++) {
        memset(&menus[i], 0, sizeof menus[i]);
        menus[i].x = 2;
        menus[i].y = 2;
    }
    for (i = 0; i < MAX_ITEMS; i++) {
        items[i].title[0] = '\0';
        items[i].file[0] = '\0';
        items[i].submenu = 0;
    }
    file = CreateFileA("CONFIG\\ARTICLES.INI", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    size = GetFileSize(file, NULL);
    if (size == 0 || (text = VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) == NULL) {
        CloseHandle(file);
        return FALSE;
    }
    if (!ReadFile(file, text, size, &done, NULL) || done != size) {
        VirtualFree(text, 0, MEM_RELEASE);
        CloseHandle(file);
        return FALSE;
    }

    p = text;
    out = line;
    for (left = size; left > 0; ) {
        if (*p != '\r' && *p != '\n') {
            *out++ = *p++;
            left--;
            continue;
        }
        *out = '\0';
        out = line;
        while (*p == '\n' || *p == '\r') {
            p++;
            left--;
        }
        switch (field) {
        case 0: strcpy(title, line);  field = 1; break;
        case 1: menu = atoi(line);    field = 2; break;
        case 2: tab = atoi(line);     field = 3; break;
        case 3: strcpy(colors, line); field = 4; break;
        case 4:
            if (menus[menu].w < (int)strlen(title) + 4)
                menus[menu].w = (int)strlen(title) + 4;
            strcpy(items[item].title, title);
            strcpy(items[item].colors, colors);
            items[item].tab = tab;
            if (line[0] == '*')
                items[item].submenu = ++submenus;
            else if (line[0] == '#')
                items[item].submenu = SUBMENU_EXIT;
            else
                strcpy(items[item].file, line);
            menus[menu].items[menus[menu].count++] = item++;
            field = 0;
            break;
        }
    }
    VirtualFree(text, 0, MEM_RELEASE);
    CloseHandle(file);
    menu_level = 0;
    memset(open_menu, 0, sizeof open_menu);
    memset(selected, 0, sizeof selected);
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* source colouring                                                   */
/* ------------------------------------------------------------------ */

/* 00405140 */
static BOOL same_char(char a, char b)
{
    if (a >= 'a' && a <= 'z') a -= 0x20;
    if (b >= 'a' && b <= 'z') b -= 0x20;
    return a == b;
}

static BOOL is_word_char(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == '_' || (c >= 'a' && c <= 'z');
}

/* 00404fb0: colours each line from the first occurrence of the text to its end */
static void color_to_end_of_line(const char *text, int length, char attr)
{
    int line, col, i;

    for (line = 0; line < text_lines; line++) {
        Cell *c = &text_cells[line * text_width];
        BOOL hit = FALSE;
        for (col = 0; col < text_width - length && c->ch != CELL_EOL; col++, c++) {
            if (!hit) {
                for (i = 0; i < length && same_char(c[i].ch, text[i]); i++)
                    ;
                hit = i == length;
            }
            if (hit)
                c->attr = attr;
        }
    }
}

/* 00404d30 */
static void add_keyword(const char *text, int length, char attr)
{
    keywords[keyword_count].text = text;
    keywords[keyword_count].length = length;
    keywords[keyword_count].attr = attr;
    keyword_count++;
}

/* 00404d70: whole words, not case sensitive; text already coloured is left alone */
static void color_keywords(void)
{
    int i, k, left, last = 0, length;
    BOOL swapped, matched;
    Cell *c, *end;

    /* bubble sort by first letter; the order is not used afterwards */
    if (keyword_count > 1) {
        last = keyword_count - 1;
        do {
            swapped = FALSE;
            for (i = 0; i < last; i++)
                if (keywords[i].text[0] > keywords[i + 1].text[0]) {
                    Keyword t = keywords[i];
                    keywords[i] = keywords[i + 1];
                    keywords[i + 1] = t;
                    swapped = TRUE;
                }
        } while (swapped);
    }

    c = text_cells;
    for (left = text_width * text_lines - keywords[last].length - 1; left > 0; left--, c++) {
        while (is_word_char(c->ch) || c->ch == '@') {
            length = 0;
            for (end = c; is_word_char(end->ch); end++)
                length++;
            matched = FALSE;
            for (k = 0; k < keyword_count; k++) {
                if (keywords[k].length != length)
                    continue;
                for (i = 0; i < length && same_char(c[i].ch, keywords[k].text[i]); i++)
                    ;
                if (i < length || is_word_char(c[i].ch) || c[i].ch == '@')
                    continue;
                for (i = 0; i < length; i++, c++, left--)
                    if (c->attr == ATTR_TEXT)
                        c->attr = keywords[k].attr;
                matched = TRUE;         /* sic: the loop goes on behind the word */
            }
            if (!matched) {
                c = end + 1;
                left -= length + 1;
            }
            if (left < 1)
                return;
        }
    }
}

/*
 * 00404b80: colour definition file.
 *   # comment
 *   0,<attr>,<len>,<text><len>,<text>...*      text up to the end of the line
 *   2,<attr>,<len>,<text>,<len>,<text>...*     keywords
 *   $                                          end of file
 * <attr> and <len> are single characters, value = character - '0'.
 */
static void color_article(const char *name)
{
    HANDLE file, mapping;
    const char *base, *p, *q;
    int length;
    char attr;

    file = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return;
    mapping = CreateFileMappingA(file, NULL, PAGE_READONLY, 0, 0, NULL);
    if (mapping == NULL) {
        CloseHandle(file);
        return;
    }
    base = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    if (base == NULL) {
        CloseHandle(mapping);
        CloseHandle(file);
        return;
    }
    for (p = base; *p != '$'; ) {
        switch (*p) {
        case '#':
            while (*p != '$' && *p != '\n')
                p++;
            break;
        case '0':
            if (*++p != ',')
                break;
            attr = p[1] - '0';
            p += 2;
            if (*p != ',')
                break;
            p++;
            while (*p != '*') {
                length = *p++ - '0';
                if (*p != ',')
                    break;
                p++;
                color_to_end_of_line(p, length, attr);
                p += length;
            }
            break;
        case '1':
            break;                      /* sic: not advanced, endless loop */
        case '2':
            if (*++p != ',')
                break;
            attr = p[1] - '0';
            p += 2;
            if (*p != ',')
                break;
            do {
                length = p[1] - '0';
                p += 2;
                if (*p != ',')
                    break;
                q = p + 1;
                add_keyword(q, length, attr);
                p = q + length;
            } while (*p != '*');
            break;
        default:
            p++;
        }
    }
    color_keywords();
    UnmapViewOfFile(base);
    CloseHandle(mapping);
    CloseHandle(file);
}

/* ------------------------------------------------------------------ */
/* article                                                            */
/* ------------------------------------------------------------------ */

/* Skips a run of CR/LF; three or more characters count as n / 2 line ends */
static int skip_line_ends(const unsigned char **p, int *left)
{
    int n = 0;
    while (**p == '\r' || **p == '\n') {        /* sic: may run past the end */
        (*p)++;
        (*left)--;
        n++;
    }
    return n < 3 ? 1 : n / 2;
}

/* 00404230 */
static BOOL open_article(const char *name, const char *title, const char *colors, int tab, BOOL encoded)
{
    HANDLE file, mapping;
    unsigned char *base;
    const unsigned char *p;
    int i, left, x, y;

    file = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;                           /* sic: "Loading" stays on the screen */
    article_size = GetFileSize(file, NULL);
    if (article_size == 0) {
        CloseHandle(file);
        return FALSE;
    }
    mapping = CreateFileMappingA(file, NULL, PAGE_READWRITE, 0, 0, NULL);
    if (mapping == NULL) {
        CloseHandle(file);
        return FALSE;
    }
    base = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, 0);
    if (base == NULL) {
        CloseHandle(mapping);
        CloseHandle(file);
        return FALSE;
    }
    /* SECRET.29A has the nibbles of each byte swapped.  The view is writable, so
       the file itself is decoded the first time; hence the test of byte one. */
    if (encoded && base[0] == 0x72)
        for (i = 0; i < article_size; i++)
            base[i] = (unsigned char)(base[i] >> 4 | base[i] << 4);

    /* first pass: size of the text */
    x = 0;
    text_lines = 0;
    text_width = 0;
    for (p = base, left = article_size; left > 0; ) {
        if (*p == '\n' || *p == '\r') {
            if (x > text_width)
                text_width = x;
            text_lines += skip_line_ends(&p, &left);
            x = 0;
        } else {
            x = *p == '\t' ? (x / tab + 1) * tab : x + 1;
            p++;
            left--;
        }
    }
    if (text_lines < 52)
        text_lines = 52;
    if (text_width < 82)
        text_width = 82;

    text_cells = VirtualAlloc(NULL, text_width * text_lines * sizeof(Cell),
                              MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (text_cells == NULL) {
        UnmapViewOfFile(base);
        CloseHandle(mapping);
        CloseHandle(file);
        return FALSE;
    }
    keyword_count = 0;
    memset(keywords, 0, sizeof keywords);
    for (i = 0; i < text_width * text_lines; i++) {
        text_cells[i].ch = ' ';
        text_cells[i].attr = 0;
    }

    /* second pass: the text itself */
    x = y = 0;
    for (p = base, left = article_size; left > 0; ) {
        if (*p == '\n' || *p == '\r') {
            int lines = skip_line_ends(&p, &left);
            text_cells[text_width * y + x].ch = CELL_EOL;
            y += lines;
            x = 0;
        } else if (*p == '\t') {
            x = (x / tab + 1) * tab;
            p++;
            left--;
        } else {
            text_cells[text_width * y + x].ch = (char)*p++;
            text_cells[text_width * y + x].attr = ATTR_TEXT;
            x++;
            left--;
        }
    }
    strcpy(article_title, title);
    scroll_x = scroll_y = 0;
    UnmapViewOfFile(base);
    CloseHandle(mapping);
    CloseHandle(file);
    if (*colors != '*')
        color_article(colors);
    loading = 0;
    in_article = 1;
    return TRUE;
}

/* 004050c0: scroll to the first highlighted match at or below a line.
   sic: near the end of a short article line - 47 is negative and the next frame
   reads in front of the text buffer. */
static void show_match(int line)
{
    int col;

    for (; line < text_lines; line++)
        for (col = 0; col < text_width; col++)
            if (text_cells[line * text_width + col].attr & 0xf0) {
                if (scroll_y < line)
                    scroll_y = line < text_lines - 51 ? line : line - 47;
                return;
            }
}

/* 00405090 */
static void clear_matches(void)
{
    int i;
    for (i = 0; i < text_width * text_lines; i++)
        text_cells[i].attr &= 0x0f;
}

/* 00404aa0: highlight all matches, then show the first one */
static void find_all(void)
{
    int length, left, i;
    Cell *c;

    clear_matches();
    length = (int)strlen(find_text);
    find_dialog = 0;
    found = 0;
    if (length != 0) {
        c = text_cells;
        for (left = text_width * text_lines - length; left > 0; left--, c++) {
            for (i = 0; find_text[i] != '\0' && same_char(c[i].ch, find_text[i]); i++)
                ;
            if (find_text[i] == '\0') {
                for (i = 0; i < length; i++, c++, left--)
                    c->attr |= ATTR_FOUND;
                found = 1;
            }
        }
    }
    show_match(scroll_y);
}

static void close_article(void)
{
    if (text_cells != NULL)
        VirtualFree(text_cells, 0, MEM_RELEASE);        /* sic: pointer is kept */
    in_article = 0;
}

/* ------------------------------------------------------------------ */
/* input thread                                                       */
/* ------------------------------------------------------------------ */

static void set_volume_key(int key)
{
    volume = (key - '0') * 10;
    volume_changed = 1;
}

static void menu_back(void)
{
    if (menu_level > 0)
        menu_level--;
}

/* Enter, Right or left click (inlined twice in the original) */
static void activate_item(void)
{
    const Menu *m = &menus[open_menu[menu_level]];
    const MenuItem *it = &items[m->items[selected[menu_level]]];
    int y = m->y + 1;

    if (it->submenu == 0) {
        loading = 1;
        loading_phase = 0;
        open_article(it->file, it->title, it->colors, it->tab, FALSE);
    } else if (it->submenu == SUBMENU_EXIT) {
        running = 0;
    } else {
        Menu *sub = &menus[it->submenu];
        menu_level++;
        open_menu[menu_level] = it->submenu;
        selected[menu_level] = 0;
        if (sub->count + y > SCREEN_H)
            y = 47 - sub->count;
        sub->x = m->x + m->w - 2;
        sub->y = y;
    }
}

static void on_menu_mouse(const MOUSE_EVENT_RECORD *mouse)
{
    int level, mx = mouse->dwMousePosition.X, my = mouse->dwMousePosition.Y;

    if (!mouse_on)
        return;
    for (level = menu_level; level >= 0; level--) {
        const Menu *m = &menus[open_menu[level]];
        if (mx < m->x + 1 || mx > m->x + m->w - 1 || my < m->y + 1 || my > m->y + m->count)
            continue;
        if (level == menu_level)
            selected[level] = my - m->y - 1;
        if (mouse->dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED) {
            menu_level = level;
            selected[level] = my - m->y - 1;
            activate_item();
            break;
        }
    }
    if (mouse->dwButtonState & RIGHTMOST_BUTTON_PRESSED)
        menu_back();
}

/* 00402cb0 */
static void on_menu_input(const INPUT_RECORD *input)
{
    int key;

    if (input->EventType == MOUSE_EVENT) {
        on_menu_mouse(&input->Event.MouseEvent);
        return;
    }
    if (input->EventType != KEY_EVENT || !input->Event.KeyEvent.bKeyDown)
        return;
    key = input->Event.KeyEvent.wVirtualKeyCode;
    switch (key) {
    case VK_RETURN:
    case VK_RIGHT:
        activate_item();
        break;
    case VK_ESCAPE:
        if (menu_level < 1)
            running = 0;
        else
            menu_level--;
        break;
    case VK_LEFT:
        menu_back();
        break;
    case VK_UP:
        if (--selected[menu_level] < 0)
            selected[menu_level] = menus[open_menu[menu_level]].count - 1;
        break;
    case VK_DOWN:
        if (++selected[menu_level] == menus[open_menu[menu_level]].count)
            selected[menu_level] = 0;
        break;
    case '0': case '1': case '2': case '3': case '4':
    case '5': case '6': case '7': case '8': case '9':
        set_volume_key(key);
        break;
    case VK_F1:
        help_visible = !help_visible;
        break;
    case VK_F2:
        animation_on = !animation_on;
        break;

    /* hidden sequence */
    case VK_NUMPAD2:
        if (secret_state == 0)
            secret_state = 1;
        else if (secret_state == 4)
            secret_state = 5;
        break;
    case VK_NUMPAD9:
        if (secret_state == 1)
            secret_state = 2;
        break;
    case 'A':
    case VK_NUMPAD1:                    /* 0x61, certainly meant as 'a' */
        if (secret_state == 2)
            secret_state = 3;
        break;
    case VK_SPACE:
        if (secret_state == 3)
            secret_state = 4;
        break;
    case VK_NUMPAD0:
        if (secret_state > 4)
            secret_state++;
        if (secret_state == SECRET_QUIZ)
            quiz_index = quiz_errors = 0;
        break;
    default:
        secret_state = SECRET_NONE;
    }
}

static void scroll_to(int line)
{
    if (line > text_lines - VIEW_H)
        line = text_lines - VIEW_H;
    scroll_y = line < 0 ? 0 : line;
}

static void type_find_char(char c)
{
    if (find_length < FIND_MAX) {
        find_text[find_length++] = c;
        find_text[find_length] = '\0';
    }
}

/* 004031f0 */
static void on_article_input(const INPUT_RECORD *input)
{
    const KEY_EVENT_RECORD *k = &input->Event.KeyEvent;
    const MOUSE_EVENT_RECORD *mouse = &input->Event.MouseEvent;

    if (input->EventType == MOUSE_EVENT) {
        if (!mouse_on)
            return;
        if (mouse->dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED) {
            if (mouse->dwMousePosition.X == 79) {               /* '-' and '+' */
                if (mouse->dwMousePosition.Y == 1)
                    scroll_to(scroll_y - VIEW_H);
                else if (mouse->dwMousePosition.Y == VIEW_H)
                    scroll_to(scroll_y + VIEW_H);
            }
        } else if (mouse->dwButtonState & RIGHTMOST_BUTTON_PRESSED) {
            if (find_dialog)
                find_dialog = 0;
            else
                close_article();
        }
        return;
    }
    if (input->EventType != KEY_EVENT || !k->bKeyDown)
        return;
    switch (k->wVirtualKeyCode) {
    case VK_BACK:
    case VK_DELETE:
        if (find_dialog && find_length > 0)
            find_text[--find_length] = '\0';
        break;
    case VK_RETURN:
        if (find_dialog)
            find_all();
        break;
    case VK_ESCAPE:
        if (find_dialog)
            find_dialog = 0;
        else
            close_article();
        break;
    case VK_PRIOR: scroll_to(scroll_y - VIEW_H); break;
    case VK_NEXT:  scroll_to(scroll_y + VIEW_H); break;
    case VK_UP:    scroll_to(scroll_y - 1); break;
    case VK_DOWN:  scroll_to(scroll_y + 1); break;
    case VK_HOME:  scroll_y = 0; break;
    case VK_END:   scroll_y = text_lines - VIEW_H; break;
    case VK_LEFT:
        if (--scroll_x < 0)
            scroll_x = 0;
        break;
    case VK_RIGHT:
        if (++scroll_x > text_width - VIEW_W)
            scroll_x = text_width - VIEW_W;
        break;
    case '0': case '1': case '2': case '3': case '4':
    case '5': case '6': case '7': case '8': case '9':
        if (find_dialog)
            type_find_char(k->uChar.AsciiChar);
        else
            set_volume_key(k->wVirtualKeyCode);
        break;
    case VK_F1:
        help_visible = !help_visible;
        break;
    case VK_F2:
        source_color_on = !source_color_on;
        break;
    case VK_F3:
        if (!find_dialog) {
            find_text[0] = '\0';
            find_length = 0;
            find_dialog = 1;
        }
        break;
    case VK_F4:
        if (!find_dialog && found)
            show_match(scroll_y + 1);
        break;
    default:
        if (find_dialog && k->uChar.AsciiChar >= ' ' && k->uChar.AsciiChar <= 'z')
            type_find_char(k->uChar.AsciiChar);
    }
}

/* 00403550 */
static void on_quiz_input(const INPUT_RECORD *input)
{
    int key = input->Event.KeyEvent.wVirtualKeyCode;

    if (input->EventType == KEY_EVENT && input->Event.KeyEvent.bKeyDown) {
        if (key == VK_ESCAPE) {
            secret_state = SECRET_NONE;
        } else if (key >= '1' && key <= '3') {
            if (quiz_index != QUIZ_FAILED && quiz[quiz_index].correct != key - '0')
                quiz_errors++;
            quiz_index++;
            MessageBeep(MB_OK);
        }
    }
    if (quiz_index == QUIZ_LENGTH) {
        if (quiz_errors == 0) {
            secret_state = SECRET_NONE;
            quiz_index = 0;
            loading = 1;
            loading_phase = 0;
            open_article(".\\CONFIG\\SECRET.29A", "Secret article", "*", 5, TRUE);
        } else {
            quiz_index = QUIZ_FAILED;
        }
    }
}

/* 00404190.  WaitForSingleObject with timeout 0: this thread is a busy loop. */
static DWORD WINAPI input_loop(LPVOID unused)
{
    INPUT_RECORD input;
    DWORD count;

    (void)unused;
    while (running) {
        if (WaitForSingleObject(console_in, 0) != WAIT_OBJECT_0)
            continue;
        ReadConsoleInputA(console_in, &input, 1, &count);
        if (count != 1)
            continue;
        if (secret_state == SECRET_QUIZ)
            on_quiz_input(&input);
        else if (!in_article)
            on_menu_input(&input);
        else
            on_article_input(&input);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* console, music, options                                            */
/* ------------------------------------------------------------------ */

/* 00403670 */
static BOOL clear_console(HANDLE console, WORD attr)
{
    COORD origin = { 0, 0 };
    DWORD done;

    return FillConsoleOutputAttribute(console, attr, SCREEN_CELLS, origin, &done) && done == SCREEN_CELLS &&
           FillConsoleOutputCharacterA(console, ' ', SCREEN_CELLS, origin, &done) && done == SCREEN_CELLS;
}

/* inlined for each of the two buffers */
static BOOL setup_buffer(HANDLE console)
{
    CONSOLE_CURSOR_INFO cursor = { 100, FALSE };
    CONSOLE_SCREEN_BUFFER_INFO info;
    COORD size = { SCREEN_W, SCREEN_H };

    return SetConsoleCursorInfo(console, &cursor) &&
           SetConsoleScreenBufferSize(console, size) &&
           GetConsoleScreenBufferInfo(console, &info) &&
           SetConsoleWindowInfo(console, TRUE, &info.srWindow) &&
           clear_console(console, 7);
}

/* 00402860 */
static BOOL open_console(void)
{
    if (!AllocConsole())
        return FALSE;
    console_in = GetStdHandle(STD_INPUT_HANDLE);
    if (console_in != INVALID_HANDLE_VALUE &&
        (console_a = GetStdHandle(STD_OUTPUT_HANDLE)) != INVALID_HANDLE_VALUE &&
        SetConsoleMode(console_in, ENABLE_PROCESSED_INPUT | (mouse_on ? ENABLE_MOUSE_INPUT : 0)) &&
        SetConsoleTitleA(ISSUE_TITLE) &&
        setup_buffer(console_a) &&
        (console_b = CreateConsoleScreenBuffer(GENERIC_READ | GENERIC_WRITE, 0, NULL,
                                               CONSOLE_TEXTMODE_BUFFER, NULL)) != INVALID_HANDLE_VALUE &&
        setup_buffer(console_b))
        return TRUE;
    FreeConsole();
    return FALSE;
}

static void send_volume(void)
{
    /* balance 50 (centre), pcm level, master level */
    control_message_send(*player, XA_MSG_SET_OUTPUT_VOLUME, 50, volume, volume);
}

static void new_player(void)
{
    player = calloc(1, sizeof *player);         /* C++ object with one member */
    if (player_new(player, NULL) != 0)
        *player = NULL;
}

static void start_music(void)
{
    new_player();
    control_message_send(*player, XA_MSG_SET_PLAYER_MODE, 5);
    send_volume();
    control_message_send(*player, XA_MSG_COMMAND_INPUT_OPEN, SONG_FILE);
    control_message_send(*player, XA_MSG_COMMAND_PLAY);
}

/* main loop part: react to the volume keys */
static void update_music(void)
{
    if (player == NULL) {
        if (volume > 0) {
            new_player();
            control_message_send(*player, XA_MSG_COMMAND_INPUT_OPEN, SONG_FILE);
            control_message_send(*player, XA_MSG_SET_PLAYER_MODE, 5);
            control_message_send(*player, XA_MSG_COMMAND_PLAY);
            send_volume();
        }
    } else if (volume == 0) {
        control_message_send(*player, XA_MSG_COMMAND_STOP);
        music_on = 0;
    } else {
        if (!music_on)                          /* sic: never set back to 1 */
            control_message_send(*player, XA_MSG_COMMAND_PLAY);
        send_volume();
    }
    volume_changed = 0;
}

/* 00402af0 */
static void shut_down(void)
{
    if (text_cells != NULL)
        VirtualFree(text_cells, 0, MEM_RELEASE);
    if (music_on && player != NULL) {
        control_message_send(*player, XA_MSG_COMMAND_STOP);
        control_message_send(*player, XA_MSG_COMMAND_INPUT_CLOSE);
        if (*player != NULL)
            player_delete(*player);
    }
    FreeConsole();
}

/* 00402b50 */
static void parse_options(const char *p)
{
    char option[16];                    /* sic: no length check, not initialised */
    char *out;

    option[0] = '\0';
    while (*p != '\0') {
        if (*p == '-') {
            out = option;
            for (p++; *p != '\0' && *p != ' '; p++)
                *out++ = *p;
            *out = '\0';
        }
        if (_stricmp(option, "music:on") == 0)      music_on = 1;
        if (_stricmp(option, "music:off") == 0)     music_on = 0;
        if (_stricmp(option, "animation:on") == 0)  animation_on = 1;
        if (_stricmp(option, "animation:off") == 0) animation_on = 0;
        if (_stricmp(option, "mouse:on") == 0)      mouse_on = 1;
        if (_stricmp(option, "mouse:off") == 0)     mouse_on = 0;
        if (_stricmp(option, "srccolor:off") == 0)  source_color_on = 0;
        if (_stricmp(option, "srccolor:on") == 0)   source_color_on = 1;
        if (_strnicmp(option, "volume:", 7) == 0)   volume = atoi(option + 7);
        p++;                            /* sic: steps over the NUL after a last option */
    }
}

/* One of the two DOS intros, chosen at random; waits for its end */
static void run_intro(void)
{
    char command[] = "INTRO1.COM";
    STARTUPINFOA startup;
    PROCESS_INFORMATION process;

    ZeroMemory(&startup, sizeof startup);
    startup.cb = sizeof startup;
    if (GetTickCount() & 1)
        command[5] = '2';
    if (CreateProcessA(NULL, command, NULL, NULL, FALSE,
                       CREATE_NEW_PROCESS_GROUP | CREATE_SEPARATE_WOW_VDM, NULL, NULL, &startup, &process))
        WaitForSingleObject(process.hProcess, INFINITE);
}

static BOOL replace_dword(const char *name, DWORD value, DWORD *old, DWORD *size)
{
    DWORD type = REG_DWORD;

    *size = sizeof(DWORD);
    if (RegQueryValueExA(console_key, name, NULL, &type, (BYTE *)old, size) != ERROR_SUCCESS)
        return FALSE;
    RegSetValueExA(console_key, name, 0, type, (BYTE *)&value, *size);
    return TRUE;
}

/* NT: make new consoles full screen 80x50 through HKCU\Console, restored at exit */
static void set_console_defaults(void)
{
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Console", 0, KEY_ALL_ACCESS, &console_key) != ERROR_SUCCESS)
        return;                         /* sic: console_key is not reset here */
    if (!replace_dword("FullScreen", 1, &old_full_screen, &size_full_screen) ||
        !replace_dword("WindowSize", 0x800050, &old_window_size, &size_window_size) ||
        !replace_dword("ScreenBufferSize", 0x800050, &old_buffer_size, &size_buffer_size)) {
        RegCloseKey(console_key);       /* values changed so far are not restored */
        console_key = NULL;
    }
}

static void restore_console_defaults(void)
{
    if (console_key == NULL)
        return;
    RegSetValueExA(console_key, "FullScreen", 0, REG_DWORD, (BYTE *)&old_full_screen, size_full_screen);
    RegSetValueExA(console_key, "WindowSize", 0, REG_DWORD, (BYTE *)&old_window_size, size_window_size);
    RegSetValueExA(console_key, "ScreenBufferSize", 0, REG_DWORD, (BYTE *)&old_buffer_size, size_buffer_size);
    RegCloseKey(console_key);
}

static void compose_menu_screen(void)
{
    int level;

    if (!animation_on) {
        draw_ansi_background();
    } else {
        switch (animation_kind) {
        case 0: animate_mnemonics(); break;
        case 1: animate_blocks(); break;
        case 2: animate_hex(); break;
        case 3: animate_bits(); break;
        }
        if (--animation_frames < 1) {
            animation_kind = rand() & 3;
            animation_frames = (rand() & 15) + 1;
        }
    }
    level = 0;
    do {
        draw_menu(open_menu[level], level);
    } while (++level <= menu_level);
    if (secret_state == SECRET_QUIZ) {
        if (quiz_index == QUIZ_FAILED)
            draw_quiz_failed();
        else if (quiz_index < QUIZ_LENGTH)
            draw_quiz(&quiz[quiz_index]);
    }
}

/* 00401000; 00401a90 (decoding of the quiz strings) is not needed here.  That
   function has a harmless slip: question 3 is decoded while the length of
   question 4 is tested. */
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    OSVERSIONINFOA os;
    COORD size = { SCREEN_W, SCREEN_H }, origin = { 0, 0 };
    SMALL_RECT region;
    DWORD thread_id;
    int frame = 0;

    (void)instance; (void)previous; (void)command_line; (void)show;
    os.dwOSVersionInfoSize = sizeof os;
    if (!GetVersionExA(&os))
        return -1;
    parse_options(GetCommandLineA());
    run_intro();
    if (os.dwPlatformId == VER_PLATFORM_WIN32_NT)
        set_console_defaults();
    if (!open_console())
        return -1;                      /* sic: the registry is not restored */
    if (music_on)
        start_music();
    if (!load_menus() || !load_ansi("CONFIG\\29A.ANS")) {
        shut_down();
        return -1;
    }
    back_console = &console_b;
    srand((unsigned)time(NULL));
    input_thread = CreateThread(NULL, 0, input_loop, NULL, 0, &thread_id);
    if (input_thread == NULL) {
        shut_down();
        return -1;
    }
    if (os.dwPlatformId == VER_PLATFORM_WIN32_NT && os.dwMajorVersion < 5) {
        SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        SetThreadPriority(input_thread, THREAD_PRIORITY_TIME_CRITICAL);
    }
    console_window = FindWindowA(NULL, ISSUE_TITLE);
    if (console_window != NULL) {
        ShowWindow(console_window, SW_SHOW);
        SetFocus(console_window);
    }
    if (os.dwPlatformId == VER_PLATFORM_WIN32_WINDOWS) {        /* Alt+Enter: full screen */
        keybd_event(VK_MENU, 0x45, 0, 0);
        keybd_event(VK_RETURN, 0x45, 0, 0);
        keybd_event(VK_RETURN, 0x45, KEYEVENTF_KEYUP, 0);
        keybd_event(VK_MENU, 0x45, KEYEVENTF_KEYUP, 0);
    }

    while (running) {
        if (volume_changed)
            update_music();
        if (!in_article) {
            compose_menu_screen();
        } else {
            draw_article();
            if (find_dialog)
                draw_find_dialog();
        }
        if (help_visible)
            draw_help();
        if (loading)
            draw_loading();
        region.Left = 0;
        region.Top = 0;
        region.Right = SCREEN_W - 1;
        region.Bottom = SCREEN_H - 1;
        WriteConsoleOutputA(*back_console, screen, size, origin, &region);
        SetConsoleActiveScreenBuffer(*back_console);
        if (++frame == 1) {
            back_console = &console_a;
        } else {
            frame = 0;
            back_console = &console_b;
        }
    }
    WaitForSingleObject(input_thread, INFINITE);
    CloseHandle(input_thread);
    shut_down();
    restore_console_defaults();
    return 0;
}
