/*
 * secret.c - CONFIG\SECRET.DLL of 29A issues 6 and 7 (internal name SecretArea.dll).
 *
 * The "secret area" of the magazine: a puzzle in the manner of "Theseus and the
 * Minotaur".  The red disc (you, "a virus") must leave the maze, the black disc
 * (the "antivirus") makes two steps after each of yours, horizontally if it can.
 * Every one of the 15 computers gives one letter of the password that opens the
 * encrypted article CONFIG\SDATA.29A.  Nothing here touches files or the network.
 *
 * Keys: arrows - move, D - skip a move, R - restart, N / P - next / previous level.
 *
 * The original is packed with ASProtect (unregistered); addresses are those of the
 * unpacked image, base 10000000h.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define LEVEL_COUNT      15
#define MAX_CELLS        128
#define TITLE_HEIGHT     20
#define LINE_HEIGHT      15
#define SECOND_STEP_MS   300

#define COLOR_GRID       RGB(0xc5, 0xfa, 0xff)
#define COLOR_WALL       RGB(0, 0, 0)
#define COLOR_PLAYER     RGB(0xff, 0, 0)
#define COLOR_ANTIVIRUS  RGB(0, 0, 0)

/* bits of a cell */
#define WALL_TOP     1
#define WALL_BOTTOM  2
#define WALL_LEFT    4
#define WALL_RIGHT   8

enum { EXIT_TOP_BOTTOM = 0, EXIT_LEFT_RIGHT = 1 };

/* 0a4h bytes; coordinates are 1-based */
typedef struct Level {
    int  width, height;
    unsigned char walls[MAX_CELLS];
    int  player_x, player_y;            /* 88h */
    int  antivirus_x, antivirus_y;      /* 90h */
    int  exit_x, exit_y;                /* 98h: the cell in front of the exit */
    unsigned char exit_side;            /* a0h */
    unsigned char letter;               /* a1h: one letter of the password */
} Level;

#include "levels.inc"

static unsigned solved = 0xffffffff;    /* 10009a40: bit per level; -1: show the intro */
static int   level_index;               /* 1000ca78 */
static int   intro_shown;               /* 1000ca7c */
static DWORD second_step_time;          /* 1000ca80: 0 or the tick of the first step */
static int   antivirus_x, antivirus_y;  /* 1000cde0, 1000cde4: 0-based */
static int   player_x, player_y;        /* 1000cde8, 1000cdec */
static int   exit_x, exit_y;            /* 1000cdf0, 1000cdf4 */

static int has_wall(const Level *level, int x, int y, int wall)
{
    return (level->walls[x * level->height + y] & wall) == wall;
}

/* 10001000 */
static void draw_line(HDC dc, int x0, int y0, int x1, int y1, COLORREF color)
{
    LOGBRUSH brush;
    HPEN pen;
    HGDIOBJ old_pen;

    brush.lbStyle = BS_SOLID;
    brush.lbColor = color;
    pen = ExtCreatePen(PS_COSMETIC, 1, &brush, 0, NULL);
    old_pen = SelectObject(dc, pen);
    MoveToEx(dc, x0, y0, NULL);
    LineTo(dc, x1, y1);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

/* 10001080 */
static void draw_disc(HDC dc, int x, int y, int size, COLORREF color)
{
    LOGBRUSH brush;
    HPEN pen;
    HBRUSH fill;
    HGDIOBJ old_pen, old_fill;

    brush.lbStyle = BS_SOLID;
    brush.lbColor = color;
    pen = ExtCreatePen(PS_COSMETIC, 1, &brush, 0, NULL);
    fill = CreateBrushIndirect(&brush);
    old_pen = SelectObject(dc, pen);
    old_fill = SelectObject(dc, fill);
    Ellipse(dc, x, y, x + size, y + size);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_fill);
    DeleteObject(pen);
    DeleteObject(fill);
}

/* 10001120 */
static void draw_centered(HDC dc, int y, int x, int width, int height, const char *text)
{
    RECT rect;

    rect.left = x;
    rect.right = x + width;
    rect.top = y;
    rect.bottom = y + height;
    DrawTextA(dc, text, -1, &rect, DT_CENTER);
}

/* 10001170 */
static void clear_white(HDC dc, int left, int top, int right, int bottom)
{
    LOGBRUSH brush;
    HPEN pen;
    HBRUSH fill;
    HGDIOBJ old_pen, old_fill;

    brush.lbStyle = BS_SOLID;
    brush.lbColor = RGB(0xff, 0xff, 0xff);
    pen = ExtCreatePen(PS_COSMETIC, 1, &brush, 0, NULL);
    fill = CreateBrushIndirect(&brush);
    old_pen = SelectObject(dc, pen);
    old_fill = SelectObject(dc, fill);
    Rectangle(dc, left, top, right, bottom);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_fill);
    DeleteObject(pen);
    DeleteObject(fill);
}

/* 100015b0 */
static void text_out(HDC dc, int x, int y, const char *text)
{
    TextOutA(dc, x, y, text, (int)strlen(text));
}

/* 100018e0 */
static void draw_grid(HDC dc, int x, int y, int cell_w, int cell_h)
{
    const Level *level = &levels[level_index];
    int i;

    for (i = 0; i <= level->width; i++)
        draw_line(dc, x + i * cell_w, y, x + i * cell_w, y + level->height * cell_h, COLOR_GRID);
    for (i = 0; i <= level->height; i++)
        draw_line(dc, x, y + i * cell_h, x + level->width * cell_w, y + i * cell_h, COLOR_GRID);
}

/* 10001980 */
static void draw_walls(HDC dc, int x, int y, int cell_w, int cell_h)
{
    const Level *level = &levels[level_index];
    int cx, cy;

    for (cx = 0; cx < level->width; cx++) {
        for (cy = 0; cy < level->height; cy++) {
            int left = x + cx * cell_w, right = x + (cx + 1) * cell_w;
            int top = y + cy * cell_h, bottom = top + cell_h;

            if (has_wall(level, cx, cy, WALL_TOP))
                draw_line(dc, left, top, right, top, COLOR_WALL);
            if (has_wall(level, cx, cy, WALL_LEFT))
                draw_line(dc, left, top, left, bottom, COLOR_WALL);
            if (has_wall(level, cx, cy, WALL_BOTTOM))
                draw_line(dc, left, bottom, right, bottom, COLOR_WALL);
            if (has_wall(level, cx, cy, WALL_RIGHT))
                draw_line(dc, right, top, right, bottom, COLOR_WALL);
        }
    }
}

/* 10001b10 */
static void draw_piece(HDC dc, int x, int y, unsigned cell_w, unsigned cell_h, int cx, int cy,
                       COLORREF color)
{
    draw_disc(dc, x + cell_w * cx + cell_w / 6 + 1, y + cell_h * cy + cell_h / 6 + 1,
              cell_w * 2 / 3, color);
}

/* 10001b80: the corridor outside the maze.  sic: cell_w and cell_h are mixed up in
 * places, which does not show because both are always equal. */
static void draw_exit(HDC dc, int x, int y, int cell_w, int cell_h, int cx, int cy)
{
    int from, to;

    if (levels[level_index].exit_side != EXIT_TOP_BOTTOM) {
        if (cx == 0) {
            from = x - cell_w;
            to = x;
        } else {
            from = x + (cx + 1) * cell_w;
            to = x + (cx + 2) * cell_h;
        }
        draw_line(dc, from, y + cy * cell_h, to, y + cy * cell_h, COLOR_WALL);
        draw_line(dc, from, y + (cy + 1) * cell_h, to, y + (cy + 1) * cell_h, COLOR_WALL);
    } else {
        if (cy == 0) {
            from = y - cell_h;
            to = y;
        } else {
            from = y + (cy + 2) * cell_h;
            to = y + (cy + 1) * cell_h;
        }
        draw_line(dc, x + cx * cell_w, from, x + cx * cell_h, to, COLOR_WALL);
        draw_line(dc, x + (cx + 1) * cell_w, from, x + (cx + 1) * cell_h, to, COLOR_WALL);
    }
}

static int is_solved(void)
{
    return (solved & (1u << level_index)) != 0;
}

static int is_caught(void)
{
    return antivirus_x == player_x && antivirus_y == player_y;
}

/* 10001d30 */
static void draw_title(HDC dc, int y, int x, int width, int height)
{
    char text[100];

    if (is_solved())
        sprintf(text, "Computer %d Cracked!!!! Code=%c", level_index + 1, levels[level_index].letter);
    else if (is_caught())
        sprintf(text, "Computer %d You lose!", level_index + 1);
    else
        sprintf(text, "Computer %d", level_index + 1);
    draw_centered(dc, y, x, width, height, text);
}

/* 10001de0: one step of the antivirus towards the player; 0 if it cannot come closer */
static int antivirus_step(void)
{
    const Level *level = &levels[level_index];

    if (player_x < antivirus_x && !has_wall(level, antivirus_x, antivirus_y, WALL_LEFT)) {
        antivirus_x--;
        return 1;
    }
    if (antivirus_x < player_x && !has_wall(level, antivirus_x + 1, antivirus_y, WALL_LEFT)
            && !has_wall(level, antivirus_x, antivirus_y, WALL_RIGHT)) {
        antivirus_x++;
        return 1;
    }
    if (antivirus_y < player_y && !has_wall(level, antivirus_x, antivirus_y + 1, WALL_TOP)
            && !has_wall(level, antivirus_x, antivirus_y, WALL_BOTTOM)) {
        antivirus_y++;
        return 1;
    }
    if (player_y < antivirus_y && !has_wall(level, antivirus_x, antivirus_y, WALL_TOP)) {
        antivirus_y--;
        return 1;
    }
    return 0;
}

/* 10001ef0 */
static void restart_level(HWND window)
{
    const Level *level = &levels[level_index];

    player_x = level->player_x - 1;
    player_y = level->player_y - 1;
    antivirus_x = level->antivirus_x - 1;
    antivirus_y = level->antivirus_y - 1;
    exit_x = level->exit_x - 1;
    exit_y = level->exit_y - 1;
    InvalidateRect(window, NULL, FALSE);
}

/* the player stands outside the maze, right behind the exit cell (inlined) */
static int is_player_out(void)
{
    const Level *level = &levels[level_index];

    if (level->exit_side == EXIT_TOP_BOTTOM)
        return player_x == exit_x && player_y == (exit_y == 0 ? -1 : level->height);
    return player_y == exit_y && player_x == (exit_x == 0 ? -1 : level->width);
}

/* 100015e0 */
static void on_key(HWND window, int key)
{
    const Level *level = &levels[level_index];
    int turn_made = 0, moved = 0;

    if (!is_caught() && !is_solved() && second_step_time == 0) {
        switch (key) {
        case VK_UP:
            if (!has_wall(level, player_x, player_y, WALL_TOP)) {
                player_y--;
                moved = 1;
            }
            break;
        case VK_DOWN:
            if ((player_y == level->height - 1
                    || !has_wall(level, player_x, player_y + 1, WALL_TOP))
                    && !has_wall(level, player_x, player_y, WALL_BOTTOM)) {
                player_y++;
                moved = 1;
            }
            break;
        case VK_LEFT:
            if (!has_wall(level, player_x, player_y, WALL_LEFT)) {
                player_x--;
                moved = 1;
            }
            break;
        case VK_RIGHT:
            if ((player_x == level->width - 1
                    || !has_wall(level, player_x + 1, player_y, WALL_LEFT))
                    && !has_wall(level, player_x, player_y, WALL_RIGHT)) {
                player_x++;
                moved = 1;
            }
            break;
        case 'D':
            turn_made = 1;
            break;
        }
        if (moved) {
            turn_made = 1;
            InvalidateRect(window, NULL, FALSE);
        }
    }
    if (key == 'N' && level_index < LEVEL_COUNT - 1) {
        level_index++;
        on_key(window, 'R');
    } else if (key == 'P' && level_index > 0) {
        level_index--;
        on_key(window, 'R');
    } else if (key == 'R') {
        restart_level(window);
    }

    /* sic: intro_shown is never reset, so every key forgets the solved levels */
    if (intro_shown) {
        solved = 0;
        InvalidateRect(window, NULL, FALSE);
    }
    if (is_player_out())
        solved |= 1u << level_index;
    if (turn_made && !is_solved()) {
        if (antivirus_step())
            second_step_time = GetTickCount();
        InvalidateRect(window, NULL, FALSE);
    }
}

/* 100018a0: the second step of the antivirus follows 300 ms after the first */
static void on_tick(HWND window)
{
    if (second_step_time != 0 && second_step_time <= GetTickCount() - SECOND_STEP_MS) {
        antivirus_step();
        second_step_time = 0;
        InvalidateRect(window, NULL, FALSE);
    }
}

/* 100012b0 */
static void draw(HDC window_dc, int x, int y, unsigned width, int height)
{
    /* the original has 15 separate calls */
    static const char *const intro[] = {
        "You are a virus running in a network and your objective is get into the",
        "computer of the admin and steal a valuable document.",
        "But there is a problem, the computer is protected with a password and ",
        "you will not be able to reach the document until you find it.",
        "How to get the password:",
        "The password has been split into 15 parts. Each of the 15 computers on the",
        "network has its own part of the password. You must break into all of the",
        "computers to gain the complete password.",
        "For a virus like you it would be an easy task, but the system admin have",
        "installed an antivirus that will try to disinfect you, so you must try to",
        "avoid this.",
        "On completion of all the computers being infected you will have the complete",
        "password, thus gaining access to the admin computer.",
        "Good luck!",
        "Press any key to continue..."
    };
    const Level *level;
    HDC dc;
    HBITMAP bitmap;
    unsigned cols, rows, cell;
    int left, top, i;

    dc = CreateCompatibleDC(window_dc);
    if (dc == NULL)
        return;
    bitmap = CreateCompatibleBitmap(window_dc, width, height);
    if (bitmap == NULL)
        return;                                 /* sic: dc leaks */
    SelectObject(dc, bitmap);
    clear_white(dc, 0, 0, width, height);
    if (solved == 0xffffffff) {
        for (i = 0; i < 15; i++)
            text_out(dc, x, y + i * LINE_HEIGHT, intro[i]);
        intro_shown = 1;
    } else {
        /* one more column or row for the corridor behind the exit */
        level = &levels[level_index];
        cols = level->width + level->exit_side;
        rows = level->height - level->exit_side + 1;
        cell = width / cols;
        if (cell >= (unsigned)(height - TITLE_HEIGHT) / rows)
            cell = (unsigned)(height - TITLE_HEIGHT) / rows;
        left = ((width - cols * cell) >> 1) + x;
        top = ((height - rows * cell - TITLE_HEIGHT) >> 1) + TITLE_HEIGHT + y;
        if (level->exit_side == EXIT_TOP_BOTTOM && level->exit_y == 1)
            top += cell;
        else if (level->exit_side == EXIT_LEFT_RIGHT && level->exit_x == 1)
            left += cell;
        draw_grid(dc, left, top, cell, cell);
        draw_walls(dc, left, top, cell, cell);
        draw_piece(dc, left, top, cell, cell, player_x, player_y, COLOR_PLAYER);
        draw_piece(dc, left, top, cell, cell, antivirus_x, antivirus_y, COLOR_ANTIVIRUS);
        draw_exit(dc, left, top, cell, cell, exit_x, exit_y);
        draw_title(dc, x, y, width, TITLE_HEIGHT);      /* sic: x and y swapped, both are 0 */
    }
    BitBlt(window_dc, x, y, width, height, dc, 0, 0, SRCCOPY);
    DeleteDC(dc);
    DeleteObject(bitmap);
}

/* ---- exports (cdecl) ---- */

/* 10001220.  The reader calls it without an argument (00402fc8, 004031cd in 29A-6.EXE), so
 * window is whatever lies on the stack; harmless, the reader repaints by itself. */
int SecretAreaInit(HWND window)
{
    restart_level(window);
    return 1;
}

/* 10001240: called from the reader's timer */
void SecretAreaTick(HWND window)
{
    on_tick(window);
}

/* 10001250: virtual key code */
void SecretAreaKey(HWND window, int key)
{
    on_key(window, key);
}

/* 10001270 */
void SecretAreaDraw(HDC dc, int x, int y, int width, int height)
{
    draw(dc, x, y, width, height);
}

/* 100012a0 */
void SecretAreaClose(void)
{
}

/* 10001210 */
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)instance; (void)reason; (void)reserved;
    return TRUE;
}
