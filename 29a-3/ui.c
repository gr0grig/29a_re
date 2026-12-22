/*
 * ui.c - menus, windows, clock and dialogs of the 29A#3 viewer.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "viewer.h"

/* 1000:0031 - two wide digits */
static char *wide_two_digits(char *dst, unsigned v)
{
    sprintf(dst, "%02u", v);
    dst[0] -= G_DIGIT_SHIFT;
    dst[1] -= G_DIGIT_SHIFT;
    return dst;
}

/*
 * 1000:043a - top right corner: the clock or, while Ctrl is held or the mouse
 * is over it, the free memory.
 */
void draw_status(void)
{
    char s[STR_SIZE], h[4], m[4], c[4], *p;
    union REGS r;

    if ((shift_state() & 0x0500)
        || (mouse_x / 8 >= 68 && mouse_x / 8 < 76 && mouse_y / 16 == 1)) {
        sprintf(s, "%16lu", (unsigned long)mem_avail());
        if (mem_avail() > 1000)
            sprintf(s, "%16lu \x1C", (unsigned long)(mem_avail() / 1000));
        if (mem_avail() > 1000000L)
            sprintf(s, "%16lu \x1B", (unsigned long)(mem_avail() / 1000000L));
        for (p = s; *p; p++)
            if (*p >= '0' && *p <= '9')
                *p -= G_DIGIT_SHIFT;
        put_str(77 - (int)strlen(s), 2, 0x39, s);
    } else {
        r.h.ah = 0x2C;                  /* Dos.GetTime */
        int86(0x21, &r, &r);
        sprintf(s, "%s:%s:%s", wide_two_digits(h, r.h.ch),
                wide_two_digits(m, r.h.cl), wide_two_digits(c, r.h.dh));
        put_str(69, 2, 0x39, s);
    }
}

/* 1000:061c */
void draw_menu_bar(void)
{
    char tmp[STR_SIZE], text[STR_SIZE + 2], *name;
    int i, x, p;
    u8 attr;

    put_str(3, 3, 0x49, fill_str(tmp, ' ', 75));
    x = 4;
    for (i = 1; i <= (int)menu_count; i++) {
        name = menu_name[i];
        menu_x[i] = x;
        attr = i == (int)cur_menu ? 0x5B : 0x49;
        sprintf(text, " %s ", strip_tilde(tmp, name));
        put_str(x, 3, attr, text);
        p = hotkey_pos(name);
        if (p)
            put_chars(x + p, 3, (u8)((attr & 0xF8) + 6), name + p, 1);
        put_str(x + 1, 4, 0x0D,
                fill_str(tmp, i == (int)cur_menu ? G_SHADOW_SEL : G_SHADOW,
                         visible_len(name) + 1));
        x += visible_len(name) + 2;
    }
}

/* 1000:07a2 - window with a title bar in attr1, a body in attr2 and a shadow */
void draw_window(int x1, int y1, int x2, int y2, u8 attr1, u8 attr2,
                 const char *title)
{
    char fill[STR_SIZE], line[STR_SIZE + 4];
    int width = x2 - x1 + 1, y;

    sprintf(line, G_CLOSE_BOX "%s", fill_str(fill, ' ', width - 3));
    put_str(x1, y1, attr1, line);
    put_str((x1 + x2 + 1 - (int)strlen(title)) / 2, y1, attr1, title);
    put_str(x2 + 1, y1 + 1, 0x0D, "\xB0\xB0");
    sprintf(line, G_LEFT "%s" G_RIGHT, fill_str(fill, ' ', width - 2));
    for (y = y1 + 1; y <= y2 - 1; y++) {
        put_str(x1, y, attr2, line);
        put_str(x2 + 1, y + 1, 0x0D, "\xB0\xB0");
    }
    /* the original draws the last body line once more here */
    sprintf(line, "\xC2%s\xC7", fill_str(fill, '\xC3', width - 2));
    put_str(x1, y2, attr2, line);
    put_str(x1 + 2, y2 + 1, 0x0D, fill_str(fill, G_SHADOW, width));
}

/* 1000:096b - the open menu with all its items */
void draw_dropdown(void)
{
    char fill[STR_SIZE], tmp[STR_SIZE], line[2 * STR_SIZE], *item;
    int m = cur_menu, i, x, p, width;
    u8 attr;

    item_count[m] = 1;
    while (item_count[m] < MAX_ITEMS    /* no such check in the original */
           && menu_item[m][item_count[m] + 1][0])
        item_count[m]++;
    width = 0;
    for (i = 1; i <= (int)item_count[m]; i++)
        if (visible_len(menu_item[m][i]) + 2 > width)
            width = visible_len(menu_item[m][i]) + 2;
    drop_width[m] = width;

    x = menu_x[m] - 1;
    while (x + width + 2 > 78)
        x--;
    drop_x[m] = x;

    draw_window(x, 5, x + width + 1, item_count[m] + 6, 0x4B, 0x4B, "test");
    sprintf(line, "\xC0%s\xCC", fill_str(fill, '\xC1', width));
    put_str(x, 5, 0x4B, line);          /* covers the title */

    for (i = 1; i <= (int)item_count[m]; i++) {
        item = menu_item[m][i];
        attr = i == (int)cur_item[m] ? 0x28 : 0x48;
        attr += item_visited[m][i] == 1 ? 5 : 1;
        if (strcmp(item, "-") == 0) {
            sprintf(line, "\xC9%s\xCB", fill_str(fill, '\xCA', width));
            put_str(x, i + 5, 0x4B, line);
        } else {
            sprintf(line, " %s%s", strip_tilde(tmp, item),
                    fill_str(fill, ' ', width - visible_len(item) - 1));
            put_str(x + 1, i + 5, attr, line);
        }
        p = hotkey_pos(item);
        if (p)
            put_chars(x + 1 + p, i + 5, (u8)((attr & 0xF8) + 6), item + p, 1);
    }
}

/* 1000:0d38 - desktop; full also draws the pattern in the lower right corner */
void draw_background(int full)
{
    char tmp[STR_SIZE];
    u16 far *p = (u16 far *)MK_FP(screen_seg, 0);
    int i;

    for (i = 0; i < 80 * 25; i++)
        p[i] = 0x02B0;
    put_str(3, 2, 0x39, G_CLOSE_BOX);
    put_str(6, 2, 0x39, "                                29A #3"
                        "                          \x12  \x19  \x1B ");
    draw_status();
    put_str(78, 3, 0x0D, "\xB0\xB0");
    put_str(5, 4, 0x0D, fill_str(tmp, G_SHADOW, 75));
    draw_menu_bar();
    if (full)
        for (i = 0; i < 6; i++)         /* 1, 3, 5 ... 11 cells wide */
            put_str(80 - 2 * i, 20 + i, 0x0D,
                    fill_str(tmp, G_SHADOW, 2 * i + 1));
}

/* 1000:0df0 - black screen until F1 is pressed again */
void boss_mode(void)
{
    fade_to(0);
    while (read_key() != KEY_F1)
        ;
    fade_to(63);
}

/* the loop "draw the clock, refresh, until no button is down" */
void wait_buttons_up(void)
{
    do {
        draw_status();
        refresh_screen();
    } while (mouse_buttons);
}

static int is_close_key(u16 key)
{
    return key == KEY_ENTER || key == KEY_GREY_ENTER || key == KEY_ESC
           || key == KEY_SPACE;
}

/* 1000:0f93 */
void wait_key_or_click(void)
{
    wait_buttons_up();
    for (;;) {
        draw_status();
        refresh_screen();
        if (mouse_buttons)
            break;
        if (key_pressed() && is_close_key(read_key()))
            break;
    }
    wait_buttons_up();
}

/* 1000:2266 - "About" box with a colour wave running over the 29A logo */
void about_box(void)
{
    static const u8 wave[8] = { 1, 5, 2, 3, 4, 3, 2, 5 };       /* DS:73e6 */
    u8 far *attr;
    s32 ticks;
    int x, y;

    draw_background(1);
    draw_menu_bar();
    draw_window(20, 9, 60, 18, 0x39, 0x5B, "About");
    put_str(29, 11, 0x5E, "\xD3\xD0\xD0\xD0\xD0\xD0\xB8 "
                          "\xD4\xD0\xD0\xD0\xD0\xD0\xB8 "
                          "\xD4\xD0\xD0\xD0\xD0\xD0\xB8");
    put_str(29, 12, 0x5C, "     \xD0\xBA \xD0\xD0   \xD0\xBA "
                          "\xD0\xD0   \xD0\xBA");
    put_str(29, 13, 0x5B, "\xD4\xD0\xD0\xD0\xD0\xD0\xB9 "
                          "\xD5\xD0\xD0\xD0\xD0\xD0\xBA "
                          "\xD0\xD0\xD0\xD0\xD0\xD0\xBA");
    put_str(29, 14, 0x5A, "\xD0\xD0           \xD0\xBA \xD0\xBA   \xD0\xBA");
    put_str(29, 15, 0x59, "\xD5\xD0\xD0\xD0\xD0\xD0\xB7 "
                          "\xD3\xD0\xD0\xD0\xD0\xD0\xB9 \xD7\xBB   \xD7\xBB");
    put_str(21, 17, 0x5B, "              RELEASE #3               ");
    refresh_screen();
    wait_buttons_up();

    for (;;) {
        ticks = (s32)bios_ticks();
        for (x = 29; x <= 51; x++)
            for (y = 11; y <= 16; y++) {
                attr = (u8 far *)MK_FP(screen_seg,
                                       (y - 1) * 160 + (x - 1) * 2 + 1);
                *attr = (u8)((*attr & 0xF8)
                        + wave[round_real(fabs(sin((x + ticks - y) / 100.0)
                                               * 10.0)) % 8]);
            }
        draw_status();
        refresh_screen();
        if (mouse_buttons)
            break;
        if (key_pressed() && is_close_key(read_key()))
            break;
    }
    wait_buttons_up();
}
