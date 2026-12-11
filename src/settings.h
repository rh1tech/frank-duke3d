/*
 * frank-duke3d — the settings (F12): the board's own (sound output, volume,
 * stereo, the mouse's scale and y axis, vsync, an fps counter), saved in
 * /duke3d/frank.cfg; the window that edits them and the game's own settings
 * is src/game/frmenu.c.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FRANK_SETTINGS_H
#define FRANK_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The board's settings, as frank.cfg has them */
typedef struct {
    int audio;    /* settings_out_name(): HDMI, the I2S DAC (the Next: its codec's outputs) */
    int volume;   /* 0..10, 10 = unity */
    int stereo;   /* 0 stereo, 1 swapped, 2 mono */
    int mouse;    /* the mouse's scale in tenths: 1..30 */
    int invert;   /* the mouse's y axis inverted */
    int showfps;
    int tvpal;    /* composite: PAL (1) or NTSC (0), from the next start */
} settings_t;

/* A frank.cfg line: the menu's keys (audio=, volume=, stereo=, mouse=,
 * mouseinvert=, showfps=, tvpal=); vsync= is main.c's. */
void settings_cfg_line(const char *line);
/* The loaded settings into the hardware (sound output, volume, stereo). */
void settings_apply(void);
settings_t *settings_board(void);
/* frank.cfg's lines for the board's settings rewritten, the others kept */
void settings_save(void);
/* From the input poll: after DEL at power-on (DVI), the sound off HDMI */
void settings_dvi_check(void);

/* The sound outputs of this board */
int settings_out_count(void);
const char *settings_out_name(int i);
bool settings_out_ok(int i);   /* the board (this build) has it */

/* F12, a gamepad's Select+Start: open the menu at the next handleevents. */
void settings_request(void);
bool settings_requested(void);
bool settings_is_open(void);
/* While the menu is open the game's key events (Build scancodes, from USB
 * and the console's `key`) come here instead. */
void settings_key(int code, int down);
/* The next key for the menu (with repeat for the arrows, a gamepad's d-pad
 * and buttons as keys), or -1 */
int settings_next_key(void);
/* The menu, modal; `poll` reads USB and the console (frlayer.c). */
void settings_run(void (*poll)(void));
/* frmenu.c: the window */
void frmenu_run(void (*poll)(void));

/* For frlayer.c: mouse speed in tenths (10 = 1.0x), the y axis inverted,
 * the fps counter on. */
int settings_mouse_tenths(void);
bool settings_mouse_invert(void);
bool settings_show_fps(void);

/* 6x8 text into an 8-bit 320-wide frame, colour index `c`. */
void settings_text(uint8_t *fb, int x, int y, const char *s, uint8_t c);

#ifdef __cplusplus
}
#endif

#endif
