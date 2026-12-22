/*
 * fileview.c - the article viewer: loads "29A#3.<menu>_<item>" and scrolls it.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "viewer.h"

#define VIEW_ROWS       18              /* text lines on the screen    */
#define VIEW_COLS       73
#define TEXT_X          4
#define TEXT_Y          6
#define MAX_HSCROLL     183
#define PAGE_STEP       17
#define LINE_TABLE_SIZE 65532U          /* 16383 far pointers          */
#define SECTION_RULE    "\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4"

#define ATTR_TEXT       0x12
#define ATTR_LITERAL    0x17            /* numbers and strings         */
#define ATTR_COMMENT    0x15
#define ATTR_EDGE_ROW   0x15            /* first and last visible line */

/* 1-based column of the buttons on the bottom line, in 16-pixel steps */
#define BUTTON_X0       0x184

/* locals of ViewFile shared with its nested procedures */
struct file_view {
    char path[STR_SIZE];                /* bp-100 */
    char section[STR_SIZE];             /* bp-300: ":name(lines below)" */
    u8  far * far *line;                /* bp-508: 1-based, length byte first */
    int section_line;                   /* bp-50a */
    int hscroll, hscroll_target;        /* bp-50c, bp-512: 1-based column */
    int top, top_target;                /* bp-50e, bp-514: first visible line */
    int old_top;                        /* bp-510 */
    int line_count;                     /* bp-51a */
    int auto_dir;                       /* bp-572: -1 or 1 */
    int auto_scroll;                    /* bp-574 */
    int auto_delay;                     /* bp-576: ms per line */
    int timer_running;                  /* bp-578 */
};

u8 syntax_highlight;                    /* DS:0002 */
char zine_dir[STR_SIZE];                /* DS:7712 */

/*
 * 1000:0e08 - one line of assembler source, columns first..last (1-based):
 * comments, strings and numbers get their own colours.
 */
static void put_asm_line(int x, int y, u8 attr, u8 attr_literal,
                         u8 attr_comment, const u8 far *line,
                         int first, int last)
{
    enum { S_NONE, S_STRING, S_WORD, S_NUMBER, S_COMMENT } state = S_NONE;
    int i, end_string;
    u8 color = attr;
    char ch;

    for (i = 1; i <= last; i++) {
        ch = i <= line[0] ? (char)line[i] : ' ';
        end_string = 0;
        if (ch == '"' || ch == '\'') {
            if (state == S_STRING)
                end_string = 1;         /* the quote itself is still coloured */
            else if (state != S_COMMENT)
                state = S_STRING;
        } else if ((ch >= '@' && ch <= 'Z') || ch == '_'
                   || (ch >= 'a' && ch <= 'z')) {
            if (state == S_NONE)
                state = S_WORD;
        } else if (ch >= '0' && ch <= '9') {
            if (state == S_NONE)
                state = S_NUMBER;
        } else if (ch == ';') {
            if (state != S_STRING)
                state = S_COMMENT;
        } else if (state != S_STRING && state != S_COMMENT) {
            state = S_NONE;
        }

        switch (state) {
        case S_NONE:
        case S_WORD:    color = attr;         break;
        case S_STRING:
        case S_NUMBER:  color = attr_literal; break;
        case S_COMMENT: color = attr_comment; break;
        }
        if (i >= first)
            put_chars(x + i - first, y, color, &ch, 1);
        if (end_string)
            state = S_NONE;
    }
}

/* 1000:1550 - '0'..'9', 'A'..: file name digit */
static char name_digit(unsigned v)
{
    return (char)(v < 10 ? '0' + v : 'A' + v - 10);
}

/*
 * 1000:1591 - looks upwards from the top line for a chapter header
 * "----------...[name]..." (the rule is made of 0xC4 characters).
 */
static void find_section(struct file_view *v)
{
    int i, a, b, len;
    const u8 far *p;
    char s[STR_SIZE], *open, *close;

    v->section[0] = 0;
    for (i = v->top; i >= 1; i--) {
        p = v->line[i];
        len = p[0];
        memcpy(s, p + 1, len);
        s[len] = 0;
        if (memcmp(s, SECTION_RULE, 10) != 0)
            continue;
        open = strchr(s, '[');
        close = strchr(s, ']');
        if (!open || !close)
            continue;
        v->section_line = i;
        a = (int)(open - s) + 1;
        b = (int)(close - s);
        if (b < a)
            b = a;
        sprintf(v->section, ":%.*s(%d)", b - a, s + a, v->top - i);
        break;
    }
}

/* 1000:1096 */
static void draw_file(struct file_view *v)
{
    char s[2 * STR_SIZE], tmp[STR_SIZE], percent[STR_SIZE],
         dir[STR_SIZE], name[16], ext[16];
    const u8 far *p;
    int i, y, pos, len, n;

    /* title: file name, chapter and position */
    put_str(3, 5, 0x39, G_CLOSE_BOX);
    file_split(v->path, dir, name, ext);
    strcat(strcpy(s, name), ext);
    if (v->section[0])
        strcat(s, str_upper(tmp, v->section));
    strcat(s, "  ");
    while ((len = (int)strlen(s)) < 72) {       /* centre */
        if (len & 1) {
            memmove(s + 1, s, len + 1);
            s[0] = ' ';
        } else {
            strcat(s, " ");
        }
    }
    s[strlen(s) - 5] = 0;
    if (v->line_count - VIEW_ROWS <= 0)
        strcpy(percent, "100");
    else
        sprintf(percent, "%3ld", (long)floor(   /* Str() rounds half up */
                (v->top - 1) / (double)(v->line_count - VIEW_ROWS) * 100.0
                + 0.5));
    strcat(strcat(s, percent), "% ");
    put_str(6, 5, 0x39, s);

    /* frame and shadow */
    put_str(78, 6, 0x0D, "\xB0\xB0");
    sprintf(s, G_LEFT "%s" G_RIGHT, fill_str(tmp, ' ', VIEW_COLS));
    for (y = 6; y <= 23; y++) {
        put_str(3, y, 0x1B, s);
        put_str(78, y + 1, 0x0D, "\xB0\xB0");
        put_str(78, 6, 0x0D, "\xB0\xB0");
    }
    put_str_tilde(3, 24, 0x39, 0x3E,
                  "  ~ESC~/~ENTER~=Exit  ~F1~=BossMode  synta~X~(asm)  "
                  "font: ~E~nglish ~R~ussian ~1~ ~2~ ~3~ ~4~  ");
    put_str(5, 25, 0x0D, fill_str(tmp, G_SHADOW, 75));

    /* scroll bar */
    for (i = 0; i < VIEW_ROWS; i++)
        if (v->line_count <= VIEW_ROWS)
            put_str(78, i + 6, 0x0B, G_THUMB);
        else
            put_str(78, i + 6, 0x0D, "\xB0");
    if (v->line_count > VIEW_ROWS)
        for (i = 0; i < VIEW_ROWS; i++) {
            pos = (int)round_real((v->top - 1 + i)
                                  / (double)(v->line_count - 1) * 17.0);
            if ((u8)pos <= 17)
                put_str(78, pos + 6, 0x0B, G_THUMB);
        }

    /* text */
    for (i = 1; i <= VIEW_ROWS && v->top + i - 1 <= v->line_count; i++) {
        p = v->line[v->top + i - 1];
        memset(tmp, 0, sizeof tmp);
        n = p[0] - v->hscroll + 1;
        if (n > VIEW_COLS + 1)
            n = VIEW_COLS + 1;
        if (n > 0)
            memcpy(tmp, p + v->hscroll, n);
        put_str(77, i + 5, 0x1B, n <= VIEW_COLS ? G_RIGHT : G_MORE_RIGHT);
        put_str(3, i + 5, 0x1B, v->hscroll == 1 ? G_LEFT : G_MORE_LEFT);
        if (i == 1 || i == VIEW_ROWS)
            put_chars(TEXT_X, i + 5, ATTR_EDGE_ROW, tmp, VIEW_COLS);
        else if (!syntax_highlight)
            put_chars(TEXT_X, i + 5, ATTR_TEXT, tmp, VIEW_COLS);
        else
            put_asm_line(TEXT_X, i + 5, ATTR_TEXT, ATTR_LITERAL, ATTR_COMMENT,
                         p, v->hscroll, v->hscroll + VIEW_COLS - 1);
    }

    /* mouse buttons */
    put_str(49, 22, 0x1B, " \x80 \x81 \x82 \x83 \x84 \x85 \x86 \x87 \x88"
                          " \x89 \x8A \x8B \x8C ");
}

static u8 far *new_line(const char *s, int len)
{
    u8 far *p = (u8 far *)malloc(len + 1);

    p[0] = (u8)len;
    memcpy(p + 1, s, len);
    return p;
}

/* reads the file, expanding TABs; a blank line is added at both ends */
static int read_file(struct file_view *v)
{
    static const char no_memory[] = "*** NOT ENOUGH MEMORY ***";
    char raw[STR_SIZE], text[STR_SIZE];
    FILE *f;
    int i, n;

    f = fopen(v->path, "r");
    if (!f)
        return 0;
    if (max_avail() < 0x4800) {         /* the file stays open, no message */
        v->line = 0;
        return 1;
    }
    v->line = (u8 far * far *)malloc(LINE_TABLE_SIZE);
    v->line[++v->line_count] = new_line("\0", 1);
    while (fgets(raw, sizeof raw, f)) {
        raw[strcspn(raw, "\r\n")] = 0;
        n = 0;
        for (i = 0; raw[i]; i++)
            if (raw[i] != '\t')
                text[n++] = raw[i];
            else if (n < 200)
                do
                    text[n++] = ' ';
                while (n % 8);
        if (max_avail() < 0x100) {
            v->line[++v->line_count] = new_line(no_memory,
                                                sizeof no_memory - 1);
            break;
        }
        v->line[++v->line_count] = new_line(text, n);
    }
    fclose(f);
    v->line[++v->line_count] = new_line("\0", 1);
    return 1;
}

/* options of a menu item after '|'; stops at the first unknown letter */
static void apply_options(const char *opt)
{
    for (;; opt++)
        switch (*opt) {
        case 'X': syntax_highlight = 1; break;
        case 'T': syntax_highlight = 0; break;
        case 'E': load_font(0, FONT_HEIGHT, font_english);  break;
        case 'R': load_font(0, FONT_HEIGHT, font_russian);  break;
        /* sic: '2' loads the same font as '1', the rest is shifted by one */
        case '1': load_font(0, FONT_HEIGHT, font_extra[0]); break;
        case '2': load_font(0, FONT_HEIGHT, font_extra[0]); break;
        case '3': load_font(0, FONT_HEIGHT, font_extra[1]); break;
        case '4': load_font(0, FONT_HEIGHT, font_extra[2]); break;
        default:  return;
        }
}

/*
 * Handles a click on the button row (22nd screen line).  Returns the key the
 * button stands for, 0 if no key, or -1 if nothing was hit.
 */
static int click_button(struct file_view *v)
{
    int x = mouse_x;

    if (mouse_y < 0x14C || mouse_y >= 0x164)
        return -1;
    if (x + 5 >= 0x1C4 && x + 5 < 0x1D4) {      /* between the two arrows */
        v->auto_scroll ^= 1;
        return 0;
    }
    if (x >= 0x224 && x < 0x234)
        return KEY_GREY_PLUS;
    if (x >= 0x234 && x < 0x244)
        return KEY_GREY_MINUS;
    v->auto_scroll = 0;
    if (x >= BUTTON_X0 && x < 0x194)
        return KEY_CTRL_PGUP;
    if (x >= 0x194 && x < 0x1A4)
        return KEY_PGUP;
    if (x >= 0x1A4 && x < 0x1B4)
        return KEY_UP;
    if (x >= 0x1B4 && x < 0x1C4) {
        v->auto_dir = -1;
        v->auto_scroll = 1;
        return 0;
    }
    if (x + 5 >= 0x1D4 && x + 5 < 0x1E4) {
        v->auto_dir = 1;
        v->auto_scroll = 1;
        return 0;
    }
    if (x >= 0x1E4 && x < 0x1F4)
        return KEY_DOWN;
    if (x >= 0x1F4 && x < 0x204)
        return KEY_PGDN;
    if (x >= 0x204 && x < 0x214)
        return KEY_CTRL_PGDN;
    if (x >= 0x214 && x < 0x224)
        return 0x2D78;                          /* 'x' */
    if (x >= 0x244 && x < 0x254)
        return KEY_ESC;
    return -1;
}

/* the key switch of the viewer; returns 1 to leave it */
static int handle_key(struct file_view *v, u16 key)
{
    if ((key & 0xFF) == KEY_GREY)
        key &= 0xFF00;                  /* both cursor blocks are equal */
    switch (key) {
    case KEY_ESC:
    case KEY_ENTER:
    case KEY_GREY_ENTER:
    case KEY_ALT_X:
        return 1;
    case 0x1265: case 0x1245:           /* e, E */
        load_font(0, FONT_HEIGHT, font_english);
        break;
    case 0x1372: case 0x1352:           /* r, R */
        load_font(0, FONT_HEIGHT, font_russian);
        break;
    case 0x0231: case 0x0332: case 0x0433: case 0x0534:         /* 1..4 */
        load_font(0, FONT_HEIGHT, font_extra[(key & 0xFF) - '1']);
        break;
    case KEY_GREY_PLUS:
        v->auto_delay -= 20;
        break;
    case KEY_GREY_MINUS:
        v->auto_delay += 20;
        break;
    case 0x2D78: case 0x2D58:           /* x, X */
        syntax_highlight = !syntax_highlight;
        break;
    case KEY_F1:
        boss_mode();
        break;
    case KEY_UP:
        v->top_target = v->top - 1;
        break;
    case KEY_DOWN:
        v->top_target = v->top + 1;
        break;
    case KEY_RIGHT:
        v->hscroll_target = v->hscroll + 1;
        break;
    case KEY_LEFT:
        v->hscroll_target = v->hscroll - 1;
        break;
    case KEY_CTRL_RIGHT:
        v->hscroll_target = v->hscroll + 10;
        break;
    case KEY_CTRL_LEFT:
        v->hscroll_target = v->hscroll - 10;
        break;
    case KEY_PGDN:
        v->top_target = v->top + PAGE_STEP;
        break;
    case KEY_PGUP:
        v->top_target = v->top - PAGE_STEP;
        break;
    case KEY_HOME:
        v->hscroll_target = v->hscroll = 1;
        break;
    case KEY_END:
        v->hscroll_target = v->hscroll = 20;
        break;
    case KEY_CTRL_PGUP:
    case KEY_CTRL_HOME:
        v->top_target = v->top = 1;
        break;
    case KEY_CTRL_PGDN:
    case KEY_CTRL_END:
        v->top_target = v->top = v->line_count - VIEW_ROWS + 1;
        break;
    }
    return 0;
}

/*
 * Moves one step towards the targets (this is the smooth scrolling) and keeps
 * the position inside the file.  The targets themselves are not limited: past
 * the end of the file the page is just redrawn until the next key.
 */
static void scroll_step(struct file_view *v)
{
    if (v->auto_delay < 20)
        v->auto_delay = 20;
    if (v->auto_delay > 10000)
        v->auto_delay = 10000;
    if (v->hscroll < v->hscroll_target)
        v->hscroll++;
    if (v->hscroll > v->hscroll_target)
        v->hscroll--;
    if (v->top < v->top_target)
        v->top++;
    if (v->top > v->top_target)
        v->top--;
    if (v->top < 1)
        v->top = 1;
    if (v->top > v->line_count - VIEW_ROWS + 1)
        v->top = v->line_count - VIEW_ROWS + 1;
    if (v->hscroll < 1)
        v->hscroll = 1;
    if (v->hscroll > MAX_HSCROLL)
        v->hscroll = MAX_HSCROLL;
    if (v->line_count <= VIEW_ROWS)
        v->top = v->old_top;
}

/*
 * Waits for something to do.  Returns 1 if the viewer must be closed,
 * otherwise *key is the key to handle or 0.
 */
static int wait_event(struct file_view *v, int *key)
{
    int col, row, hit, close, over;

    *key = 0;
    do {
        draw_status();
        refresh_screen();
        close = 0;
        if (mouse_active) {
            col = mouse_x / 8;
            row = mouse_y / 16;
            over = col >= 2 && col <= 4 && row >= 4 && row <= 5;
            if (over && mouse_buttons)
                close = 1;
            put_str(3, 5, over ? 0x3E : 0x39, G_CLOSE_BOX);
            refresh_screen();
        }
        if (mouse_active && (mouse_buttons & 1)) {
            wait_buttons_up();
            hit = click_button(v);
            if (hit >= 0) {
                *key = hit;
                return close;
            }
        }
        if (mouse_buttons & 2)
            close = 1;
        if (close)
            return 1;
        if (v->hscroll != v->hscroll_target || v->top != v->top_target)
            return 0;
        if (!v->auto_scroll) {
            v->timer_running = 0;
        } else if (!v->timer_running) {
            timer_start(v->auto_delay);
            v->timer_running = 1;
        } else if (timer_flag) {
            timer_wait();
            v->timer_running = 0;
            v->top_target += v->auto_dir;
            if (v->line_count - VIEW_ROWS < v->top_target)
                v->auto_scroll = 0;
            return 0;
        }
    } while (!key_pressed());
    return 0;
}

/* 1000:174b - shows the current menu item */
void view_file(void)
{
    static struct file_view v;
    char msg[2 * STR_SIZE];
    int half, i, key;

    item_visited[cur_menu][cur_item[cur_menu]] = 1;
    apply_options(item_options(cur_menu, cur_item[cur_menu]));
    sprintf(v.path, "%s29A#3.%c_%c", zine_dir, name_digit(cur_menu),
            name_digit(cur_item[cur_menu]));
    v.section[0] = 0;
    v.line_count = 0;
    if (!read_file(&v)) {
        sprintf(msg, "File not found: %s", v.path);
        half = (int)strlen(msg) / 2;
        draw_window(40 - half - 2, 11, half + 40 + 1, 16, 0x39, 0x6B, "Error");
        put_str(40 - half, 14, 0x6B, msg);
        refresh_screen();
        wait_key_or_click();
        return;
    }
    if (!v.line)
        return;

    v.top = v.top_target = 1;
    v.hscroll = v.hscroll_target = 1;
    v.auto_scroll = 0;
    v.auto_dir = 1;
    v.auto_delay = 100;
    wait_buttons_up();

    for (;;) {
        find_section(&v);
        draw_background(0);
        draw_menu_bar();
        draw_file(&v);
        refresh_screen();
        if (wait_event(&v, &key))
            break;
        v.old_top = v.top;
        if (!key && key_pressed()) {
            v.auto_scroll = 0;
            key = read_key();
        }
        if (key && handle_key(&v, (u16)key))
            break;
        scroll_step(&v);
    }

    wait_buttons_up();
    for (i = v.line_count; i >= 1; i--)
        free((void *)v.line[i]);
    free((void *)v.line);
}
