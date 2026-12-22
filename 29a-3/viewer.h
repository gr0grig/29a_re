/*
 * viewer.h - shared declarations of the 29A#3 reader ("viewer 1.00/Beta4/DOS"
 * by Z0MBiE).  The original is Borland Pascal 7; Pascal strings became
 * NUL-terminated C strings here, except the file lines, which keep their
 * leading length byte.
 */
#ifndef VIEWER_H
#define VIEWER_H

#include "dos_compat.h"

#define MAX_MENUS    10             /* "max. 10 horizontal entries" */
#define MAX_ITEMS    20             /* "max. 20 vertical entries"   */
#define STR_SIZE     256            /* Pascal string: up to 255 characters */

/* ---- keyboard: INT 16h/10h codes (scan code << 8 | ASCII) ---- */
#define KEY_ESC         0x011B
#define KEY_ENTER       0x1C0D
#define KEY_GREY_ENTER  0xE00D
#define KEY_SPACE       0x3920
#define KEY_F1          0x3B00
#define KEY_ALT_X       0x2D00
#define KEY_GREY_PLUS   0x4E2B
#define KEY_GREY_MINUS  0x4A2D
#define KEY_UP          0x4800
#define KEY_DOWN        0x5000
#define KEY_LEFT        0x4B00
#define KEY_RIGHT       0x4D00
#define KEY_HOME        0x4700
#define KEY_END         0x4F00
#define KEY_PGUP        0x4900
#define KEY_PGDN        0x5100
#define KEY_CTRL_LEFT   0x7300
#define KEY_CTRL_RIGHT  0x7400
#define KEY_CTRL_HOME   0x7700
#define KEY_CTRL_END    0x7500
#define KEY_CTRL_PGUP   0x8400
#define KEY_CTRL_PGDN   0x7600
#define KEY_GREY        0x00E0      /* low byte of the grey cursor keys */

/* ---- glyphs of the private "graphics" font (font 1, colours 8..15) ---- */
#define G_DIGIT_SHIFT  0x20         /* '0'..'9' -> 0x10..0x19: wide digits */
#define G_SHADOW       '\xB0'
#define G_SHADOW_SEL   '\xB3'
#define G_LEFT         "\xB6"       /* window frame, left and right side */
#define G_RIGHT        "\xC8"
#define G_THUMB        "\xBC"       /* scroll bar */
#define G_MORE_LEFT    "\xA0"       /* text continues to the left/right */
#define G_MORE_RIGHT   "\xCD"
#define G_CLOSE_BOX    "\xC4\xC5\xC6"
#define G_CURSOR       0x90         /* 0x90..0x98: 3x3 cells of the pointer */

/* ---- rtl.c: Turbo Pascal RTL equivalents and small helpers ---- */
extern u8 timer_flag;                                   /* DS:7510 */
u16  read_key(void);
int  key_pressed(void);
u16  shift_state(void);
void timer_start(unsigned ms);
void timer_wait(void);
char *fill_str(char *dst, char c, int n);
char *str_upper(char *dst, const char *src);
char *strip_tilde(char *dst, const char *src);
int  visible_len(const char *s);
int  hotkey_pos(const char *s);
u32  mem_avail(void);                                   /* System.MemAvail */
u32  max_avail(void);                                   /* System.MaxAvail */
void file_split(const char *path, char *dir, char *name, char *ext);
void set_video_mode(u8 mode);
u32  bios_ticks(void);
s32  round_real(double v);

/* ---- video.c ---- */
extern u16 screen_seg;              /* where put_str() writes (SegB800)    */
extern u16 real_screen_seg;         /* the real B800                       */
extern u8  current_palette[17 * 3];
extern const u8 color_sets[4][9 * 3];
extern u8  fade_mode, fade_level;
extern const u8 font_english[4096], font_russian[4096];
extern u8 font_graphics[4096];         /* mouse.c patches 0x90..0x98 */
extern const u8 font_extra[4][4096];
extern const u8 *font_ptr[2];
#define FADE_BLACK   0              /* level 0 = black                     */
#define FADE_WHITE   1              /* level 0 = white                     */
#define FADE_FLAT    2              /* all colours 63-level (white->black) */
#define FONT_HEIGHT  16

void put_str(int x, int y, u8 attr, const char *s);
void put_chars(int x, int y, u8 attr, const char *s, int n);
void put_str_tilde(int x, int y, u8 attr, u8 attr2, const char *s);
void load_font(int slot, int height, const u8 *font);
void set_palette(void);
void fade_to(u8 level);
void video_init(void);

/* ---- mouse.c ---- */
extern int  mouse_x, mouse_y, mouse_buttons;
extern u8  mouse_active;            /* moved or pressed since last refresh */
extern u8  mouse_present;
void mouse_init(void);
void refresh_screen(void);

/* ---- ui.c ---- */
void draw_status(void);
void draw_menu_bar(void);
void draw_window(int x1, int y1, int x2, int y2, u8 attr1, u8 attr2,
                 const char *title);
void draw_dropdown(void);
void draw_background(int full);
void boss_mode(void);
void wait_key_or_click(void);
void wait_buttons_up(void);
void about_box(void);

/* ---- cipher.c ---- */
extern const char SCRIPT_MAGIC[];   /* first line of every encrypted layer */
#define CRYPT_ENCRYPT 1
#define CRYPT_DECRYPT 2
void cipher_init(void);
void cipher_encrypt_line(char *s);
void cipher_decrypt_line(char *s);
void crypt_file(const char *in, const char *out, int mode);

/* ---- menu.c ---- */
extern u16 menu_count, cur_menu;
extern char *menu_name[MAX_MENUS + 1];                  /* all 1-based */
extern char *menu_item[MAX_MENUS + 1][MAX_ITEMS + 1];
extern u16 item_count[MAX_MENUS + 1], cur_item[MAX_MENUS + 1];
extern u16 item_visited[MAX_MENUS + 1][MAX_ITEMS + 1];
extern int menu_x[MAX_MENUS + 1], drop_x[MAX_MENUS + 1],
           drop_width[MAX_MENUS + 1];
void load_menu(const char *file_name);
const char *item_options(int menu, int item);

/* ---- fileview.c ---- */
extern u8  syntax_highlight;
extern char zine_dir[STR_SIZE];
void view_file(void);

/* ---- viewer.c ---- */
void fatal(const char *msg);
#endif
