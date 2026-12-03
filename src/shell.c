/*
 * frank-duke3d — the boot shell, in the style of Duke's first game (Duke
 * Nukum, 1991): the 16 EGA colours on black, a bold 8x8 font, DUKE NUKEM 3D
 * in camouflage letters on a grey bevelled plate, the boot log in a box
 * framed in red, and Duke running along a stone floor under it, firing now
 * and then: his shots go PEW;
 * and the error screens (no SD card, missing game data, a fatal game error),
 * drawn into the frame on screen with their own palette until the game
 * shows its first frame. The sprite and the lettering are this port's own.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Duke runs in the scanout's frame callback, on core 1, so he keeps going
 * while core 0 is busy: once a frame in core 1's loop, not in the scanout's
 * interrupt (drawing him takes longer than a line, and the scanout dropped
 * lines: no picture). Its code and data are in SRAM all the same (no wait
 * for the flash or for PSRAM while core 0 loads). It draws only in the
 * strip between the box and the footer, where core 0 never writes, and
 * erases by drawing the background again (bg() is a function of the
 * position: no copy of the screen).
 */
#include "shell.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "pico/stdlib.h"

#include "display.h"
#include "font6x8.h"

#ifndef FRANK_DUKE_VERSION
#define FRANK_DUKE_VERSION "?"
#endif
#ifndef FRANK_BOARD_NAME
#define FRANK_BOARD_NAME "?"
#endif
#ifndef FRANK_BOARD_ID
#define FRANK_BOARD_ID "?"   /* frank-sdk's target: M2, NA, ... (the name is too long for a line) */
#endif

#define W DISPLAY_W
#define H DISPLAY_H

/* the EGA colours, by their numbers */
enum {
    E_BLACK, E_BLUE, E_GREEN, E_CYAN, E_RED, E_MAGENTA, E_BROWN, E_LGRAY,
    E_DGRAY, E_LBLUE, E_LGREEN, E_LCYAN, E_LRED, E_LMAGENTA, E_YELLOW, E_WHITE,
    E_SKIN, E_SKIN2,   /* and two skin tones for Duke */
    E_NCOL
};
/* what the log and the error screens use */
#define C_BG E_BLACK
#define C_TEXT E_WHITE
#define C_HI E_YELLOW
#define C_ERR E_LRED
#define C_DIM E_LGRAY
#define C_PANEL E_BLACK
#define C_ERRBAR E_RED
#define C_WHITE E_WHITE

/* layout (320x200) */
#define PLATE_Y0 4       /* the title plate */
#define PLATE_Y1 40
#define TITLE_Y 10       /* 8 rows at 3x: to 33 */
#define PX0 12           /* the log's box */
#define PY0 45
#define PX1 (W - 12)
#define PY1 141          /* Duke's 24 rows and a bob between it and the floor */
#define FRAME 4          /* its frame */
#define RUN_Y0 PY1       /* Duke's strip */
#define FLOOR_Y 166      /* the floor's top row; his feet on the row above */
#define FOOT_Y0 172      /* the footer */
#define CW 8             /* the bold font's cell */
#define TX0 (PX0 + FRAME + 4)
#define TX1 (PX1 - FRAME - 4)
#define SUB_Y (PY0 + FRAME + 3)
#define SEP1_Y (SUB_Y + 19)
#define LOG_BOTTOM (PY1 - FRAME - 2)
#define LOG_COLS ((TX1 - TX0) / CW)

static uint8_t *scr;
static int log_y0, log_rows, log_col, log_row;
static uint32_t shown_us;
bool shell_active;


/* ---- The background (core 0 draws it once, core 1 again behind Duke) ---- */

static uint8_t __not_in_flash_func(bg)(int x, int y) {
    if (y >= FOOT_Y0 || y < FLOOR_Y) return E_BLACK;
    /* the floor: grey stone blocks, 16x3, every other row offset by 8 */
    const int r = y - FLOOR_Y;
    if (r == 0) return E_WHITE;
    if (r == 3 || r == FOOT_Y0 - FLOOR_Y - 1) return E_DGRAY;
    const int off = (r > 3) ? 8 : 0;
    if (((x + off) & 15) == 0) return E_DGRAY;
    return E_LGRAY;
}

/* ---- Duke (core 1, in the frame callback) ---- */

/* 16x24, facing right: four frames of a run. Y hair, y its shade, S skin,
 * s its shade, K black, R red top, r its light, B jeans, b their light,
 * G blaster, g its dark, N boots, W white. In flash; core 1 reads the copy
 * run_start makes in PSRAM. */
static const char duke_src[4][24][17] = {
    {
        "....YYYYYY......",
        "...YYYYYYYY.....",
        "...yYYYYYYY.....",
        "...yySSSSSS.....",
        "...ySKKKKKKK....",
        "....SSKKSKKS....",
        "....SSSSSSSs....",
        "....SSSSKKSs....",
        ".....sSSSSs.....",
        "....RRSSSSRRKKKK",
        "...SRRrRRRRRSGGG",
        "..SSRRrRRRRSSGgW",
        "..SsRRRRRRRRKKgK",
        "..S.RRRRRRRR....",
        "..s.KKKKYKKK....",
        "....BBBBBBBB....",
        "....BBBbBBBB....",
        "...BBBB..BBBB...",
        "..BBBB....BBBB..",
        "..BBB......BBB..",
        ".BBB........BBB.",
        ".BBB.........BB.",
        "NNNN........NNNN",
        "NNNN.........NNN",
    },
    {
        "....YYYYYY......",
        "...YYYYYYYY.....",
        "...yYYYYYYY.....",
        "...yySSSSSS.....",
        "...ySKKKKKKK....",
        "....SSKKSKKS....",
        "....SSSSSSSs....",
        "....SSSSKKSs....",
        ".....sSSSSs.....",
        "....RRSSSSRRKKKK",
        "...SRRrRRRRRSGGG",
        "..SSRRrRRRRSSGgW",
        "..SsRRRRRRRRKKgK",
        "..S.RRRRRRRR....",
        "..s.KKKKYKKK....",
        "....BBBBBBBB....",
        "....BBBbBBB.....",
        ".....BBBBBB.....",
        ".....BBBBBB.....",
        ".....BBBBB......",
        "......BBBB......",
        "......BBBB......",
        ".....NNNNNN.....",
        ".....NNNNNN.....",
    },
    {
        "....YYYYYY......",
        "...YYYYYYYY.....",
        "...yYYYYYYY.....",
        "...yySSSSSS.....",
        "...ySKKKKKKK....",
        "....SSKKSKKS....",
        "....SSSSSSSs....",
        "....SSSSKKSs....",
        ".....sSSSSs.....",
        "....RRSSSSRRKKKK",
        "...SRRrRRRRRSGGG",
        "..SSRRrRRRRSSGgW",
        "..SsRRRRRRRRKKgK",
        "..S.RRRRRRRR....",
        "..s.KKKKYKKK....",
        "....BBBBBBBB....",
        "....BBBbBBBB....",
        "...BBBB..BBBB...",
        "...BBB....BBBB..",
        "..BBB......BBBB.",
        "..BBB.......BBB.",
        ".BBB.........BBB",
        "NNNN.........NNN",
        "NNN..........NNN",
    },
    {
        "....YYYYYY......",
        "...YYYYYYYY.....",
        "...yYYYYYYY.....",
        "...yySSSSSS.....",
        "...ySKKKKKKK....",
        "....SSKKSKKS....",
        "....SSSSSSSs....",
        "....SSSSKKSs....",
        ".....sSSSSs.....",
        "....RRSSSSRRKKKK",
        "...SRRrRRRRRSGGG",
        "..SSRRrRRRRSSGgW",
        "..SsRRRRRRRRKKgK",
        "..S.RRRRRRRR....",
        "..s.KKKKYKKK....",
        "....BBBBBBBB....",
        "....BBBbBBBB....",
        ".....BBBBBBBB...",
        ".....BBBB.BBBB..",
        ".....BBBB..BBB..",
        "......BBB..NNN..",
        "......BBB..NN...",
        ".....NNNN.......",
        ".....NNNN.......",
    },
};
/* What core 1 draws from, in SRAM (it runs in the scanout's interrupt: a
 * read from PSRAM there, while core 0 loads from the card, stalled it long
 * enough to drop lines, and the scanout came out of step for good: 74 Hz,
 * no picture): the frames 4 bits a pixel, a code into duke_pal (0: clear);
 * the body (rows 0-15) is the same in every frame, the legs (16-23) not. */
static uint8_t duke_body[16][8];
static uint8_t duke_legs[4][8][8];
static uint8_t duke_pal[16];

static uint8_t duke_colour(char c) {
    switch (c) {
    case 'Y': return E_YELLOW;
    case 'y': return E_BROWN;
    case 'S': return E_SKIN;
    case 's': return E_SKIN2;
    case 'K': return E_BLACK;
    case 'R': return E_RED;
    case 'r': return E_LRED;
    case 'B': return E_BLUE;
    case 'b': return E_LBLUE;
    case 'G': return E_LGRAY;
    case 'g': return E_DGRAY;
    case 'N': return E_BROWN;
    case 'W': return E_WHITE;
    default: return 0xff;      /* transparent */
    }
}

#define DUKE_W 16
#define DUKE_H 24
#define DUKE_Y (FLOOR_Y - DUKE_H)
#define SHOT_Y (DUKE_Y + 11)   /* the blaster's muzzle (W) */

static struct {
    int x, step, frame;         /* his left column (may be off screen), the run */
    int shot_x, shot_on;        /* a shot in flight */
    int pew;                    /* frames of "PEW!" left */
    int pew_x;
    uint32_t t;
} run;
static uint8_t pew_font[4][8];   /* P E W ! (from the font): in SRAM, as above */
static uint8_t *volatile run_scr;

static bool __not_in_flash_func(in_strip)(int x, int y) {
    return (unsigned)x < W && y >= RUN_Y0 && y < FOOT_Y0;
}

static void __not_in_flash_func(duke_draw)(uint8_t *f, int x0, int frame, bool erase) {
    const int bob = (frame & 1) ? -1 : 0;   /* up a pixel when the legs pass */
    for (int r = 0; r < DUKE_H; r++) {
        const uint8_t *row = r < 16 ? duke_body[r] : duke_legs[frame][r - 16];
        const int y = DUKE_Y + r + bob;
        for (int c = 0; c < DUKE_W; c++) {
            const int x = x0 + c;
            if (!in_strip(x, y)) continue;
            const uint8_t code = (row[c >> 1] >> ((c & 1) * 4)) & 15;
            if (!code) continue;
            f[y * W + x] = erase ? bg(x, y) : duke_pal[code];
        }
    }
    /* the lifted body leaves its old top row: put the sky back there */
    if (erase || !bob)
        for (int c = 0; c < DUKE_W; c++)
            if (in_strip(x0 + c, DUKE_Y - 1)) f[(DUKE_Y - 1) * W + x0 + c] = bg(x0 + c, DUKE_Y - 1);
}

static void __not_in_flash_func(shot_draw)(uint8_t *f, int x0, bool erase) {
    for (int i = 0; i < 6; i++)
        for (int d = 0; d < 1; d++)
            if (in_strip(x0 + i, SHOT_Y + d))
                f[(SHOT_Y + d) * W + x0 + i] = erase ? bg(x0 + i, SHOT_Y + d) : (i >= 4 ? E_WHITE : E_LCYAN);
}

#define PEW_Y (DUKE_Y + 3)
static void __not_in_flash_func(pew_draw)(uint8_t *f, int x0, bool erase) {
    for (int ch = 0; ch < 4; ch++)
        for (int r = 0; r < 8; r++)
            for (int k = 0; k < 7; k++) {
                const uint8_t g = pew_font[ch][r];
                if (!((g | g >> 1) & (0x80 >> k))) continue;   /* bold */
                const int x = x0 + ch * 8 + k, y = PEW_Y + r;
                if (in_strip(x, y)) f[y * W + x] = erase ? bg(x, y) : E_YELLOW;
            }
}

static void __not_in_flash_func(run_frame)(void) {
    uint8_t *f = run_scr;
    if (!f) return;
    run.t++;
    /* the shot: 6 pixels a frame */
    if (run.shot_on) {
        shot_draw(f, run.shot_x, true);
        run.shot_x += 6;
        if (run.shot_x >= W) run.shot_on = 0;
        else shot_draw(f, run.shot_x, false);
    }
    if (run.pew && --run.pew == 0) pew_draw(f, run.pew_x, true);
    /* Duke: half a pixel a frame, a new leg frame every 6 */
    if ((run.t & 1) == 0) {
        duke_draw(f, run.x, run.frame, true);
        run.x++;
        if (run.x >= W) run.x = -DUKE_W - 20;
        if (++run.step >= 3) { run.step = 0; run.frame = (run.frame + 1) & 3; }
        duke_draw(f, run.x, run.frame, false);
        /* now and then a shot */
        if ((run.t % 170u) == 0 && !run.shot_on && !run.pew && run.x > 0 && run.x < W - 90) {
            run.shot_on = 1;
            run.shot_x = run.x + DUKE_W + 1;
            run.pew = 40;
            run.pew_x = run.x + DUKE_W + 4;
            pew_draw(f, run.pew_x, false);
        }
    }
}

static void run_stop(void) {
    display_set_frame_task(NULL);
    run_scr = NULL;
}

static void run_start(uint8_t *f) {
    /* pack the frames (in flash, a letter a pixel) for core 1 */
    static const char codes[] = "YySsKRrBbGgNW";     /* duke_pal[1..] */
    for (int i = 0; codes[i]; i++) duke_pal[i + 1] = duke_colour(codes[i]);
    for (int fr = 0; fr < 4; fr++)
        for (int r = 0; r < DUKE_H; r++)
            for (int c = 0; c < DUKE_W; c++) {
                const char *k = strchr(codes, duke_src[fr][r][c]);
                const uint8_t code = (k && duke_src[fr][r][c] != '.') ? (uint8_t)(k - codes + 1) : 0;
                uint8_t *b = r < 16 ? &duke_body[r][c >> 1] : &duke_legs[fr][r - 16][c >> 1];
                if (fr && r < 16) continue;                  /* the body: frame 0's */
                *b = (uint8_t)((*b & ~(15 << ((c & 1) * 4))) | code << ((c & 1) * 4));
            }
    static const char pew[4] = { 'P', 'E', 'W', '!' };
    for (int i = 0; i < 4; i++) memcpy(pew_font[i], font6x8[pew[i] - 32], 8);
    if (!run.t) run.x = 24;        /* where he starts on the first screen */
    run.shot_on = 0;
    run.pew = 0;
    run_scr = f;
    display_set_frame_task(run_frame);
}

/* ---- Drawing ---- */

static void fill(int x0, int y0, int x1, int y1, uint8_t c) {
    for (int y = y0; y < y1; y++) memset(scr + y * W + x0, c, (size_t)(x1 - x0));
}

static void put(int x, int y, uint8_t c) {
    if ((unsigned)x < W && (unsigned)y < H) scr[y * W + x] = c;
}

static uint8_t pal_rgb[256 * 3];

static void palette(void) {
    static const uint8_t ega[E_NCOL * 3] = {
        0, 0, 0,       0, 0, 170,     0, 170, 0,     0, 170, 170,
        170, 0, 0,     170, 0, 170,   170, 85, 0,    170, 170, 170,
        85, 85, 85,    85, 85, 255,   85, 255, 85,   85, 255, 255,
        255, 85, 85,   255, 85, 255,  255, 255, 85,  255, 255, 255,
        250, 182, 128, 196, 120, 80,
    };
    memset(pal_rgb, 0, sizeof(pal_rgb));
    memcpy(pal_rgb, ega, sizeof(ega));
    display_set_palette(pal_rgb, 0, 256);
    display_palette_sync();   /* the screen is drawn without a present */
}

/* A row of the 6x8 font a pixel bolder: each stroke widened to the right,
 * but never into a one-pixel gap (m's 10101 stayed a solid block) */
static uint8_t bold_row(uint8_t b) {
    return (uint8_t)(b | ((b >> 1) & ~(b << 1)));
}

/* the bold font: the 6x8 one with every stroke a pixel wider, in 8x8 cells */
static void glyph(int x, int y, char ch, uint8_t c) {
    if (x < 0 || x + 7 > W || y < 0 || y + 8 > H) return;   /* off the screen: not drawn */
    unsigned u = (unsigned char)ch;
    const uint8_t *g = font6x8[(u >= 32 && u < 127) ? u - 32 : '?' - 32];
    for (int r = 0; r < 8; r++) {
        const uint8_t b = bold_row(g[r]);
        for (int k = 0; k < 7; k++)
            if (b & (0x80 >> k)) scr[(y + r) * W + x + k] = c;
    }
}

static void text(int x, int y, const char *s, uint8_t c) {
    for (; *s; s++, x += CW) glyph(x, y, *s, c);
}

static void text_center(int y, const char *s, uint8_t c) {
    text((W - CW * (int)strlen(s) + 1) / 2, y, s, c);
}

/* The title: the bold font at 2x wide, 3x high, filled with camouflage
 * (green, brown, light green patches), a black outline two pixels thick. */
#define T_SX 2
#define T_SY 3
static bool title_bit(const char *s, int n, int tx, int ty) {
    if (tx < 0 || ty < 0 || ty >= 8 * T_SY || tx >= n * CW * T_SX) return false;
    const int ci = tx / (CW * T_SX), k = (tx % (CW * T_SX)) / T_SX;
    if (k >= 7) return false;
    const uint8_t *g = font6x8[(unsigned char)s[ci] - 32];
    const uint8_t b = bold_row(g[ty / T_SY]);
    return (b & (0x80 >> k)) != 0;
}

static uint8_t camo(int x, int y) {
    /* patches: a coarse 5x4 grid with jagged edges */
    uint32_t h = (uint32_t)((x + ((y >> 1) & 1)) / 5) * 0x9e3779b1u ^ (uint32_t)((y + ((x >> 2) & 1)) / 4) * 0x85ebca77u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 13;
    switch (h % 7u) {
    case 0: case 1: case 2: return E_GREEN;
    case 3: case 4: return E_BROWN;
    case 5: return E_LGREEN;
    default: return E_BLACK;
    }
}

static void title(const char *s, int x0) {
    const int n = (int)strlen(s), tw = n * CW * T_SX, th = 8 * T_SY;
    for (int ty = -2; ty < th + 2; ty++)
        for (int tx = -2; tx < tw + 2; tx++) {
            const int x = x0 + tx, y = TITLE_Y + ty;
            if (title_bit(s, n, tx, ty)) {
                const uint8_t c = camo(x, y);
                put(x, y, c == E_BLACK ? E_GREEN : c);
                continue;
            }
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++)
                    if (title_bit(s, n, tx + dx, ty + dy)) { put(x, y, E_BLACK); goto next; }
        next:;
        }
}

/* the title's plate: light grey with a white top-left bevel and a dark
 * grey bottom-right one */
static void plate(int x0, int x1) {
    fill(x0, PLATE_Y0, x1, PLATE_Y1, E_LGRAY);
    fill(x0, PLATE_Y0, x1, PLATE_Y0 + 2, E_WHITE);
    fill(x0, PLATE_Y0, x0 + 2, PLATE_Y1, E_WHITE);
    fill(x0, PLATE_Y1 - 2, x1, PLATE_Y1, E_DGRAY);
    fill(x1 - 2, PLATE_Y0, x1, PLATE_Y1, E_DGRAY);
}

static void separator(int y) {
    fill(TX0, y, TX1, y + 1, E_RED);
}

/* the log's box: black, framed in yellow, red, red, yellow */
static void panel(void) {
    fill(PX0, PY0, PX1, PY1, E_YELLOW);
    fill(PX0 + 1, PY0 + 1, PX1 - 1, PY1 - 1, E_LRED);
    fill(PX0 + 2, PY0 + 2, PX1 - 2, PY1 - 2, E_RED);
    fill(PX0 + 3, PY0 + 3, PX1 - 3, PY1 - 3, E_YELLOW);
    fill(PX0 + FRAME, PY0 + FRAME, PX1 - FRAME, PY1 - FRAME, C_PANEL);
}

static void footer(const char *hint) {
    char line[64];
    if (hint) {
        text_center(FOOT_Y0 + 1, hint, C_HI);
    } else {
        const unsigned sys = (unsigned)(clock_get_hz(clk_sys) / 1000000);
        const unsigned psram = sys / ((qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >> QMI_M1_TIMING_CLKDIV_LSB);
        const unsigned flash = sys / ((qmi_hw->m[0].timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB);
        snprintf(line, sizeof(line), "%s CPU %u PSRAM %u FLASH %u", FRANK_BOARD_ID, sys, psram, flash);
        text_center(FOOT_Y0 + 1, line, E_LGRAY);
    }
    text_center(FOOT_Y0 + 10, "Port (c) 2026 Mikhail Matveev", E_WHITE);
    text_center(FOOT_Y0 + 19, "github.com/rh1tech/frank-duke3d", E_LCYAN);
}

/* The whole screen; with an error, a red bar over the log. */
static void screen(const char *error, const char *hint) {
    run_stop();
    scr = display_front();
    palette();
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) scr[y * W + x] = bg(x, y);
    static const char name[] = "DUKE NUKEM 3D";
    const int tw = (int)(sizeof(name) - 1) * CW * T_SX - T_SX;
    const int tx0 = (W - tw) / 2;
    plate(tx0 - 10, tx0 + tw + 10);
    title(name, tx0);
    panel();
    text_center(SUB_Y, "FRANK-DUKE3D " FRANK_DUKE_VERSION " FOR RP2350", E_LRED);
    text_center(SUB_Y + 9, "(C) 1996 3D REALMS", E_LGRAY);
    separator(SEP1_Y);
    log_y0 = SEP1_Y + 3;
    if (error) {
        fill(TX0, log_y0, TX1, log_y0 + 11, C_ERRBAR);
        text_center(log_y0 + 2, error, C_WHITE);
        log_y0 += 13;
    }
    log_rows = (LOG_BOTTOM - log_y0) / 9;
    log_col = log_row = 0;
    footer(hint);
    run_start(scr);
    shell_active = true;
}

void shell_welcome(void) {
    screen(NULL, NULL);
    shown_us = time_us_32();
}

void shell_error(const char *title_text, const char *hint) {
    screen(title_text, hint);
}

void shell_end(unsigned min_ms) {
    while (time_us_32() - shown_us < min_ms * 1000u) tight_loop_contents();
}

/* The game's first frame: hand the screen and the palette over. */
void shell_release(const uint8_t *game_rgb) {
    if (!shell_active) return;
    run_stop();
    scr = NULL;
    shell_active = false;
    if (game_rgb) display_set_palette(game_rgb, 0, 256);
}

/* ---- The log ---- */

static void log_scroll(void) {
    /* the log's columns only: around the box are the title and Duke */
    for (int y = log_y0; y < log_y0 + 9 * (log_rows - 1); y++)
        memmove(scr + y * W + TX0, scr + (y + 9) * W + TX0, (size_t)(TX1 - TX0));
    fill(TX0, log_y0 + 9 * (log_rows - 1), TX1, log_y0 + 9 * log_rows, C_PANEL);
    log_row = log_rows - 1;
}

static void log_newline(void) {
    log_col = 0;
    if (++log_row >= log_rows) log_scroll();
}

static void log_putc(char ch, uint8_t c) {
    if (ch == '\n') { log_newline(); return; }
    if (ch == '\r') {
        log_col = 0;
        fill(TX0, log_y0 + log_row * 9, TX1, log_y0 + log_row * 9 + 9, C_PANEL);
        return;
    }
    if (log_col >= LOG_COLS) log_newline();
    const int x = TX0 + log_col * CW, y = log_y0 + log_row * 9;
    fill(x, y, x + CW, y + 9, C_PANEL);
    glyph(x, y, ch, c);
    log_col++;
}

static void log_text(uint8_t c, const char *buf) {
    if (!scr) return;
    for (const char *s = buf; *s;) {     /* word wrap */
        if (*s != ' ' && *s != '\n' && *s != '\r') {
            int n = 0;
            while (s[n] && s[n] != ' ' && s[n] != '\n' && s[n] != '\r') n++;
            if (log_col > 0 && log_col + n > LOG_COLS) log_newline();
            while (n--) log_putc(*s++, c);
        } else {
            if (*s == ' ' && log_col >= LOG_COLS) log_newline();
            else log_putc(*s, c);
            s++;
        }
    }
}

static void log_vprint(uint8_t c, const char *fmt, va_list ap) {
    char buf[256];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    fputs(buf, stdout);
    log_text(c, buf);
}

void shell_puts_quiet(const char *s) {
    log_text(C_DIM, s);
}

void shell_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    log_vprint(C_TEXT, fmt, ap);
    va_end(ap);
}

void shell_highlight(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    log_vprint(C_HI, fmt, ap);
    va_end(ap);
}

void shell_errorf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    log_vprint(C_ERR, fmt, ap);
    va_end(ap);
}

/* frank-duke: a choice in the log's box (which game, when the card has
 * both): `title`, then the items, the selected one marked and highlighted,
 * a hint under them. Drawn again for every change; the log goes on below
 * it afterwards. */
void shell_choice(const char *title, const char *const *items, int n, int sel, const char *hint) {
    if (!scr) return;
    fill(TX0, log_y0, TX1, log_y0 + 9 * log_rows, C_PANEL);
    int y = log_y0;
    text(TX0, y, title, C_TEXT);
    y += 12;
    for (int i = 0; i < n; i++, y += 10) {
        if (i == sel) text(TX0 + 8, y, ">", C_HI);
        text(TX0 + 24, y, items[i], i == sel ? C_HI : C_DIM);
    }
    if (hint) text(TX0, y + 4, hint, C_DIM);
    log_row = (y + 14 - log_y0) / 9;
    if (log_row >= log_rows) log_row = log_rows - 1;
    log_col = 0;
}

