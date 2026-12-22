/*
 * viewer.c - main program of the 29A#3 viewer (29ADATA2.DAT).
 *
 * Command lines:
 *   @<menu script>                 normal use, started by 29A#3.EXE
 *   tn_Z9fqAS9Q89JgD <in> <out>    add an encryption layer to a text file
 *   oMFavHQuB3SquYDx <in> <out>    remove a layer
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "viewer.h"

#define PARAM_ENCRYPT  "tn_Z9fqAS9Q89JgD"
#define PARAM_DECRYPT  SCRIPT_MAGIC
#define EXIT_CHANGE_VIEWER 0x7B     /* item option 'c': not used by the script */
#define VIRTUAL_SCREEN_SIZE 0x1000
#define MIN_MEMORY     300000L

static int exit_code;               /* DS:0004 */

/* 1000:283e */
void fatal(const char *msg)
{
    set_video_mode(3);
    printf("%s\n", msg);
    exit(1);
}

/*
 * 1000:2741 - the ExitProc installed while the viewer runs: reports Turbo
 * Pascal run-time errors.  error_addr is relative to the program start.
 */
void report_runtime_error(int code, unsigned seg, unsigned off,
                          unsigned cs, unsigned ds, unsigned ss)
{
    set_video_mode(3);
    printf("viewer 1.00/Beta4/DOS caused a run-time error #%d at %04X:%04X\n",
           code, seg, off);
    printf("  CSEG=%04X DSEG=%04X SSEG=%04X\n", cs, ds, ss);
    printf("please report to Z0MBiE <zloebuchij_zasrakomondohooy@usa.net>\n");
    exit(exit_code);
}

static void redraw_all(void)
{
    draw_background(1);
    draw_menu_bar();
    draw_dropdown();
    refresh_screen();
}

/* part of 1000:3093 - everything up to the main loop */
static void init(int argc, char **argv)
{
    char name[16], ext[16];
    size_t n;
    int i;

    cipher_init();
    if (argc > 1 && strcmp(argv[1], PARAM_ENCRYPT) == 0)
        crypt_file(argc > 2 ? argv[2] : "", argc > 3 ? argv[3] : "",
                   CRYPT_ENCRYPT);
    if (argc > 1 && strcmp(argv[1], PARAM_DECRYPT) == 0)
        crypt_file(argc > 2 ? argv[2] : "", argc > 3 ? argv[3] : "",
                   CRYPT_DECRYPT);
    if (argc < 2 || argv[1][0] != '@')
        fatal("You are not allowed to run this viewer directly.");
    load_menu(argv[1] + 1);

    mouse_init();
    cur_menu = 1;
    for (i = 1; i <= (int)menu_count; i++)
        cur_item[i] = 1;
    memset(item_visited, 0, sizeof item_visited);
    memcpy(current_palette, color_sets[2], sizeof color_sets[2]);

    file_split(argv[0], zine_dir, name, ext);
    n = strlen(zine_dir);
    if (n && zine_dir[n - 1] != '\\')
        strcat(zine_dir, "\\");

    /* all output goes to a paragraph-aligned block instead of B800 */
    if (max_avail() < VIRTUAL_SCREEN_SIZE)
        fatal("error: Not enough memory");
    real_screen_seg = screen_seg;
    screen_seg = (u16)FP_SEG(malloc(VIRTUAL_SCREEN_SIZE));
    video_init();

    redraw_all();
    fade_to(63);
    if (mem_avail() < MIN_MEMORY) {
        draw_window(20, 11, 60, 17, 0x39, 0x6B, "Warning");
        put_str(23, 14, 0x6B, " Not enogh memory - 300k required");
        put_str(23, 15, 0x6B, "Some files will be viewed partially");
        refresh_screen();
        wait_key_or_click();
    }
}

/*
 * Mouse over the menu bar or the open menu moves the selection.
 * Returns 1 if something is under the pointer.
 */
static int select_by_mouse(void)
{
    int i, col = mouse_x / 8, m = cur_menu;

    if (mouse_y >= 0x20 && mouse_y < 0x30)
        for (i = 1; i <= (int)menu_count; i++)
            if (col >= menu_x[i]
                && col < menu_x[i] + visible_len(menu_name[i])) {
                cur_menu = (u16)i;
                return 1;
            }
    if (mouse_y >= 0x50 && col >= drop_x[m] && col < drop_x[m] + drop_width[m]) {
        i = mouse_y / 16 - 5 + 1;
        if (i > (int)item_count[m]      /* tested second in the original */
            || strcmp(menu_item[m][i], "-") == 0)
            return 0;
        cur_item[m] = (u16)i;
        return 1;
    }
    return 0;
}

/* runs the selected item; returns 1 to leave the program */
static int activate_item(void)
{
    char action = item_options(cur_menu, cur_item[cur_menu])[0];

    if (action >= 'i' && action <= 'l') {
        fade_to(0);
        memcpy(current_palette, color_sets[action - 'i'], sizeof color_sets[0]);
        fade_to(63);
    } else if (action == 'a') {
        about_box();
    } else if (action == 'x') {
        return 1;
    } else if (action == 'c') {
        exit_code = EXIT_CHANGE_VIEWER;
        return 1;
    } else {
        view_file();
    }
    return 0;
}

static void move_item(int step)
{
    int m = cur_menu, n = item_count[m];

    do
        cur_item[m] = (u16)((cur_item[m] + step + n - 1) % n + 1);
    while (strcmp(menu_item[m][cur_item[m]], "-") == 0);
}

/* returns 1 if the hot key belongs to the item already selected */
static int press_hotkey(char c)
{
    char key[2], mark[2];
    int m = cur_menu, i, p;

    key[0] = c;
    key[1] = mark[1] = 0;
    for (i = 1; i <= (int)item_count[m]; i++) {
        p = hotkey_pos(menu_item[m][i]);
        if (!p)
            continue;
        mark[0] = menu_item[m][i][p];
        str_upper(mark, mark);
        str_upper(key, key);
        if (key[0] != mark[0])
            continue;
        if (cur_item[m] == (u16)i)
            return 1;
        cur_item[m] = (u16)i;
        break;
    }
    return 0;
}

/* main menu key; returns 1 to run the current item, 2 to leave */
static int menu_key(u16 key)
{
    if ((key & 0xFF) == KEY_GREY)
        key &= 0xFF00;
    switch (key) {
    case KEY_ESC:
    case KEY_ALT_X:
        return 2;
    case KEY_ENTER:
    case KEY_GREY_ENTER:
        return 1;
    case KEY_F1:
        boss_mode();
        break;
    case KEY_RIGHT:
        cur_menu = (u16)((cur_menu - 1 + menu_count + 1) % menu_count + 1);
        break;
    case KEY_LEFT:
        cur_menu = (u16)((cur_menu - 1 + menu_count - 1) % menu_count + 1);
        break;
    case KEY_UP:
        move_item(-1);
        break;
    case KEY_DOWN:
        move_item(1);
        break;
    case KEY_PGUP:
    case KEY_HOME:
        cur_item[cur_menu] = 1;
        break;
    case KEY_PGDN:
    case KEY_END:
        cur_item[cur_menu] = item_count[cur_menu];
        break;
    default:
        return press_hotkey((char)key);
    }
    return 0;
}

/* 1000:3093 */
int main(int argc, char **argv)
{
    int run, hit, cmd;

    init(argc, argv);
    for (;;) {
        redraw_all();
        run = 0;
        do {
            draw_status();
            refresh_screen();
            hit = mouse_active && select_by_mouse();
            if (hit && mouse_buttons)
                run = 1;
        } while (!hit && !key_pressed());

        if (!run && key_pressed()) {
            cmd = menu_key(read_key());
            if (cmd == 2)
                break;
            run = cmd;
        }
        if (run && activate_item())
            break;
    }

    fade_mode = FADE_WHITE;             /* flash to white, then to black */
    fade_to(0);
    fade_mode = FADE_FLAT;
    fade_to(63);
    set_video_mode(3);
    return exit_code;
}
