/*
 * menu.c - parser of the menu script (29ADATA3.DAT, given on the command line
 * as "@29ADATA3.DAT").
 *
 *   ; comment
 *   mainmenu
 *    {
 *      ~Title            '~' marks the hot key of a top level entry
 *         {
 *           item|opts    options: see item_options(); "-" is a separator
 *         }
 *    }
 *
 * Every line is decrypted once per SCRIPT_MAGIC line met so far, then blanks
 * and TABs are trimmed at both ends.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "viewer.h"

enum parse_state {
    PS_OUTSIDE,                     /* waiting for "mainmenu" */
    PS_KEYWORD,                     /* "mainmenu" seen, waiting for "{" */
    PS_MENUS,                       /* titles of the menu bar */
    PS_ITEMS                        /* items of the last menu */
};

static char empty[] = "";

u16 menu_count, cur_menu;
char *menu_name[MAX_MENUS + 1];
char *menu_item[MAX_MENUS + 1][MAX_ITEMS + 1];
u16 item_count[MAX_MENUS + 1], cur_item[MAX_MENUS + 1];
u16 item_visited[MAX_MENUS + 1][MAX_ITEMS + 1];
int menu_x[MAX_MENUS + 1], drop_x[MAX_MENUS + 1], drop_width[MAX_MENUS + 1];

/* 1000:28d7 */
static void syntax_error(const char *file_name, long line_no, const char *line)
{
    char msg[2 * STR_SIZE + 40];

    sprintf(msg, "syntax error in %s(%ld): %s", file_name, line_no, line);
    fatal(msg);
}

static int is_blank(char c)
{
    return c == ' ' || c == '\t';
}

static void trim(char *s)
{
    char *p = s;
    size_t n;

    while (is_blank(*p))
        p++;
    memmove(s, p, strlen(p) + 1);
    n = strlen(s);
    while (n > 0 && is_blank(s[n - 1]))
        s[--n] = 0;
}

/*
 * 1000:2941 + GetMem/Move - stores "name|options" as "name\0options\0" (or
 * "name\0"), so the name is a C string and the options follow it.
 */
static char *store_entry(const char *line)
{
    size_t len = strlen(line);
    char *copy = (char *)malloc(len + 2), *bar;

    strcpy(copy, line);
    copy[len + 1] = 0;              /* only for entries without options */
    bar = strchr(copy, '|');
    if (bar)
        *bar = 0;
    return copy;
}

const char *item_options(int menu, int item)
{
    return menu_item[menu][item] + strlen(menu_item[menu][item]) + 1;
}

/* 1000:29dc */
void load_menu(const char *file_name)
{
    FILE *f;
    char line[STR_SIZE], msg[STR_SIZE + 20];
    enum parse_state state = PS_OUTSIDE;
    int layers = 0, i, j;
    long line_no = 0;

    for (i = 0; i <= MAX_MENUS; i++) {          /* typed constants, DS:709a */
        menu_name[i] = empty;
        for (j = 0; j <= MAX_ITEMS; j++)
            menu_item[i][j] = empty;
    }

    f = fopen(file_name, "r");
    if (!f) {
        sprintf(msg, "file not found: %s", file_name);
        fatal(msg);
    }
    while (fgets(line, sizeof line, f)) {
        line_no++;
        line[strcspn(line, "\r\n")] = 0;
        for (i = 1; i <= layers; i++)
            cipher_decrypt_line(line);
        trim(line);

        if (strcmp(line, SCRIPT_MAGIC) == 0) {
            layers++;
            line_no--;
            continue;
        }
        if (line[0] == ';' || line[0] == 0)
            continue;

        if (strcmp(line, "mainmenu") == 0) {
            if (state != PS_OUTSIDE)
                syntax_error(file_name, line_no, line);
            state = PS_KEYWORD;
        } else if (strcmp(line, "{") == 0) {
            if (state == PS_KEYWORD)
                state = PS_MENUS;
            else if (state == PS_MENUS)
                state = PS_ITEMS;
            else
                syntax_error(file_name, line_no, line);
        } else if (strcmp(line, "}") == 0) {
            if (state == PS_ITEMS)
                state = PS_MENUS;
            else if (state == PS_MENUS)
                state = PS_OUTSIDE;
            else
                syntax_error(file_name, line_no, line);
        } else if (state == PS_MENUS) {
            if (++menu_count > MAX_MENUS)
                syntax_error(file_name, line_no, line);
            item_count[menu_count] = 0;
            menu_name[menu_count] = store_entry(line);
        } else if (state == PS_ITEMS) {
            if (++item_count[menu_count] > MAX_ITEMS)
                syntax_error(file_name, line_no, line);
            menu_item[menu_count][item_count[menu_count]] = store_entry(line);
        } else {
            syntax_error(file_name, line_no, line);
        }
    }
    fclose(f);
}
