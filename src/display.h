/*
 * frank-duke3d — the game's 320x200 8-bit screen (frank-sdk's video).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Two 320x200 frame buffers in SRAM: the game draws into the back buffer and
 * display_present() swaps them at the start of the next output frame, so the
 * scanout never shows a half-drawn picture and nothing is copied. The image
 * is frank-sdk's 640x480p60: every pixel doubled both ways, 200 rows
 * letterboxed in 240.
 */
#ifndef FRANK_DISPLAY_H
#define FRANK_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#define DISPLAY_W 320
#define DISPLAY_H 200

/* Start the output; its interrupts run on core 1, which calls `idle1` (may
 * be NULL) in a loop between them. */
bool display_init(bool (*idle1)(void));
/* The buffer to draw the next frame into. */
uint8_t *display_backbuffer(void);
/* Show the back buffer from the next frame on. With `wait`, return only once
 * it is on screen (the old front buffer is then free to draw into). */
void display_present(bool wait);
/* Show the back buffer from the next row on (no waiting; a frame may show a
 * tear) and return the new back buffer, which held the previous picture. */
uint8_t *display_flip(void);
/* Palette entries as 8-bit R, G, B triplets; takes effect at the next frame
 * once the last palette given is shown (else from a later present). */
void display_set_palette(const uint8_t *rgb, int first, int count);
/* Wait until the palette set last is handed to the output (screens drawn
 * without a present: the shell). */
void display_palette_sync(void);
/* The buffer on screen now (the boot shell draws into it directly). */
uint8_t *display_front(void);
/* Called on core 1 at the start of every output frame (interrupt context,
 * must live in RAM), NULL for none. */
void display_set_vsync_hook(void (*hook)(void));
/* frank-duke: `task` runs once a frame on core 1, outside the interrupt
 * (anything longer than a few microseconds); NULL stops it */
void display_set_frame_task(void (*task)(void));
/* Frames sent to the output so far. */
uint32_t display_frames(void);

#endif
