/*
 * gate_game.c - the game that guards the secret part of 29A#2, "Coded by GriYo / 29A".
 *
 * Original: an .EXE written in assembler, 5785 bytes at offset 7028 of 29ADATA3.DAT (encrypted
 * there); the viewer extracts it to 29ADATA4.DAT and executes it.  A Breakout clone: 100
 * bricks, one ball, one life.  Cursor left/right moves the paddle, ESC gives up.
 *
 * DOS exit code: 1 when all bricks are gone (the viewer then opens the secret part), otherwise 0.
 *
 * Video: VGA 320x400, 256 colours, unchained (4 planes), two pages at A000 and A800.
 * Addresses in comments are offsets in the load image.
 */
#include <string.h>
#include "dos_compat.h"

#include "gate_data.inc"

#define BYTES_PER_ROW   80
#define PAGE_WORDS      0x4000
#define BRICK_ROWS      10
#define BRICK_COLS      10
#define BRICKS          (BRICK_ROWS * BRICK_COLS)
#define PADDLE_MAX_X    0x120
#define PADDLE_WIDTH    32
#define BALL_MAX_X      0x138

/* key state bits, 0485 */
#define KEY_UP      0x01                    /* up, down and space are recorded but not used */
#define KEY_DOWN    0x02
#define KEY_LEFT    0x04
#define KEY_RIGHT   0x08
#define KEY_SPACE   0x10
#define KEY_ESC     0x20

static u16 draw_segment = 0xA000;           /* 0483, the hidden page */
static volatile u8 keys;                    /* 0485 */
static u8  ball_lost;                       /* 0486 */
static void (*old_int9)(void);              /* 0487 */

static s16 ball_x = 0xA0, ball_y = 0xC8;    /* 0493, 0495 */
static s16 ball_dx = 1, ball_dy = 4;        /* 0497, 0499 */
static s16 paddle_x = 0x90, paddle_y = 0x180;   /* 049b, 049d */
static u8  bricks_hit;                      /* 049f */
static u8  brick[BRICKS];                   /* 04b9, colour 1..5, 0 = gone */

/* The channel 0 counter of the timer chip serves as the random generator. */
static u8 random_bits(u8 mask)
{
    return (u8)(inportb(0x40) & mask);
}

/* 00af */
static void clear_video(void)
{
    int plane;

    for (plane = 0; plane < 4; plane++)     /* the VGA writes to all four at once */
        memset(dos_vga_plane(plane), 0, 0x10000);
}

static void modify_register(u16 port, u8 index, u8 and_mask, u8 or_mask)
{
    outportb(port, index);
    outportb(port + 1, (u8)((inportb(port + 1) & and_mask) | or_mask));
}

/* 0068  Mode 13h turned into 320x400 with four planes. */
static void set_video_mode(void)
{
    union REGS r;

    r.x.ax = 0x0013;
    int86(0x10, &r, &r);
    modify_register(0x3CE, 0x05, 0xEF, 0x00);       /* no odd/even addressing */
    modify_register(0x3CE, 0x06, 0xFD, 0x00);
    modify_register(0x3C4, 0x04, 0xF7, 0x04);       /* chain-4 off */
    clear_video();
    modify_register(0x3D4, 0x09, 0x70, 0x00);       /* no line doubling: 400 lines */
    modify_register(0x3D4, 0x14, 0xBF, 0x00);       /* byte addressing */
    modify_register(0x3D4, 0x17, 0xFF, 0x40);
}

static void set_text_mode(void)
{
    union REGS r;

    r.x.ax = 0x0003;
    int86(0x10, &r, &r);
}

/* 046a */
static void set_palette(void)
{
    int i;

    outportb(0x3C8, 0);
    for (i = 0; i < 256 * 3; i++)
        outportb(0x3C9, palette[i] >> 2);
}

/* 0111 */
static void wait_retrace(void)
{
    while (inportb(0x3DA) & 8)
        ;
    while (!(inportb(0x3DA) & 8))
        ;
}

/* 00bf  Shows the page just drawn and clears the other one for the next frame. */
static void flip_pages(void)
{
    int plane;

    outport(0x3C4, 0x0F02);                 /* write to all planes */
    if (draw_segment == 0xA000) {
        outport(0x3D4, 0x000C);             /* display start 0000 */
        wait_retrace();
        draw_segment = 0xA800;
    } else {
        outport(0x3D4, 0x800C);             /* display start 8000 */
        wait_retrace();
        draw_segment = 0xA000;
    }
    for (plane = 0; plane < 4; plane++)
        memset(dos_vga_plane(plane) + ((draw_segment - 0xA000) << 4), 0, PAGE_WORDS * 2);
}

/* 0144  int 9 handler; the BIOS handler is not called. */
static void interrupt keyboard_isr(void)
{
    u8 code = inportb(0x60), control = inportb(0x61), bit;

    outportb(0x61, control | 0x80);         /* acknowledge the key */
    outportb(0x61, control);
    outportb(0x20, 0x20);

    switch (code & 0x7F) {
    case 0x48: bit = KEY_UP;    break;
    case 0x50: bit = KEY_DOWN;  break;
    case 0x4B: bit = KEY_LEFT;  break;
    case 0x4D: bit = KEY_RIGHT; break;
    case 0x39: bit = KEY_SPACE; break;
    case 0x01:
        if (code == 0x01)                   /* the release of ESC is ignored */
            keys |= KEY_ESC;
        return;
    default:
        return;
    }
    if (code & 0x80)
        keys &= (u8)~bit;
    else
        keys |= bit;
}

/* 01d9, 01e9  Draws a sprite of 4*width x height pixels, one plane after the other. */
static void draw_sprite(int x, int y, int width, int height, const u8 *pixels)
{
    u8 far *dst;
    int plane, row, col;

    for (plane = 0; plane < 4; plane++, x++) {
        outport(0x3C4, 0x02 | (0x0100 << (x & 3)));
        dst = (u8 far *)MK_FP(draw_segment, y * BYTES_PER_ROW + (x >> 2));
        for (row = 0; row < height; row++) {
            for (col = 0; col < width; col++, pixels++)
                if (*pixels != 0)
                    dst[col] = *pixels;
            dst += BYTES_PER_ROW;
        }
    }
}

/* 0451  Random colours. */
static void create_bricks(void)
{
    int i;
    u8 color;

    for (i = 0; i < BRICKS; i++) {
        do
            color = random_bits(7);
        while (color == 0 || color >= 6);
        brick[i] = color;
    }
}

/* 03fa */
static void draw_bricks(void)
{
    int row, col;
    u8 color;

    for (row = 0; row < BRICK_ROWS; row++)
        for (col = 0; col < BRICK_COLS; col++) {
            color = brick[row * BRICK_COLS + col];
            if (color != 0)
                draw_sprite(col * 32, row * 16, 8, 16, brick_sprite[color - 1]);
        }
}

/* 0244 */
static void do_paddle(void)
{
    draw_sprite(paddle_x, paddle_y, 8, 16, paddle_sprite);
    if (keys & KEY_LEFT)
        paddle_x -= 4;
    else if (keys & KEY_RIGHT)
        paddle_x += 4;
    if (paddle_x < 0)
        paddle_x = 0;
    if (paddle_x > PADDLE_MAX_X)
        paddle_x = PADDLE_MAX_X;
}

/* Changes the horizontal speed by -1, 0 or +1. */
static void disturb_ball(void)
{
    ball_dx += random_bits(1);
    ball_dx -= random_bits(1);
}

/* 02a3  Draws and moves the ball; walls, paddle and the bottom. */
static void do_ball(void)
{
    int middle;

    draw_sprite(ball_x, ball_y, 2, 12, ball_sprite);
    ball_x += ball_dx;
    ball_y += ball_dy;

    if (ball_x < 0) {
        ball_dx = -ball_dx;
        ball_x = 0;
    }
    if (ball_x > BALL_MAX_X) {
        ball_dx = -ball_dx;
        ball_x = BALL_MAX_X;
    }
    if (ball_y < 0) {
        ball_dy = -ball_dy;
        ball_y = 0;
        disturb_ball();
        return;
    }
    if (ball_y <= 0x172)
        return;
    if (ball_y > 0x182) {
        ball_lost = 0xFF;
        return;
    }
    middle = ball_x + 4;
    if (middle >= paddle_x && middle <= paddle_x + PADDLE_WIDTH) {
        ball_dy = -ball_dy;
        disturb_ball();
    }
}

/* 036c  Only the brick under the upper left corner of the ball is tested. */
static void hit_bricks(void)
{
    int row = ball_y >> 4, offset;
    u8 *b;

    if (row >= BRICK_ROWS)
        return;
    b = &brick[row * BRICK_COLS + (ball_x >> 5)];
    if (*b == 0)
        return;
    *b = 0;
    bricks_hit++;

    /* near the left or right edge of a brick the ball is also thrown back sideways */
    offset = (ball_x + 4) & 0x1F;
    if (offset <= 8) {
        if (ball_dx >= 0)
            ball_dx = -ball_dx;
    } else if (offset >= 0x18) {
        if (ball_dx <= 0) {
            ball_dx = -ball_dx;
            disturb_ball();
        }
    }
    ball_dy = -ball_dy;
}

/* 0000 */
int main(void)
{
    int exit_code;

    set_video_mode();
    set_palette();
    old_int9 = getvect(9);                  /* 011f */
    setvect(9, (void (*)(void))keyboard_isr);
    create_bricks();

    for (;;) {                              /* 0012 */
        draw_bricks();
        do_ball();
        do_paddle();
        hit_bricks();
        flip_pages();
        if ((keys & KEY_ESC) || ball_lost == 0xFF) {
            exit_code = 0;
            break;
        }
        if (bricks_hit == BRICKS) {
            exit_code = 1;
            break;
        }
    }

    set_text_mode();
    setvect(9, old_int9);                   /* 0139 */
    return exit_code;
}
