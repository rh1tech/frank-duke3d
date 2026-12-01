/*
 * frank-duke3d — the game's 320x200 8-bit screen, on frank-sdk's video
 * (frank/video.h: 320x240 shown 2x2 at 640x480, HDMI with its sound).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The two frame buffers are in SRAM, so the output's row callback (core 1's
 * line interrupt) returns their rows as they are: 200 rows in the middle of
 * the 240, black above and below. The swap is done in the vsync callback.
 *
 * frank_video_set_palette() waits while a palette it was given is not yet
 * shown (it is taken at the next vertical blank). The game sets one nearly
 * every frame in a fade, and the benchmarks run without vsync: a palette is
 * handed on only once the last one is out (the output's frame count moved),
 * else it is kept and handed on by the next call or the next present.
 */
#include "display.h"

#include <string.h>

#include "pico/stdlib.h"
#include "hardware/sync.h"

#include "frank/platform.h"
#include "frank/video.h"

#define TOP ((FRANK_VIDEO_H - DISPLAY_H) / 2)

static uint8_t fb[2][DISPLAY_W * DISPLAY_H] __attribute__((aligned(4)));
static volatile uint8_t front;       /* buffer on screen */
static volatile int8_t pending = -1; /* buffer to show from the next frame */

static const uint8_t *__not_in_flash_func(row_fn)(uint32_t row) {
    if (row < TOP || row >= TOP + DISPLAY_H) return NULL;   /* black */
    return fb[front] + (row - TOP) * DISPLAY_W;
}

static void (*volatile vsync_hook)(void);
/* frank-duke: work done once a frame on core 1 but outside the scanout's
 * interrupt (which must be done within a line, 32 us): the boot shell's
 * animation took longer and dropped lines, and the picture was lost */
static void (*volatile frame_task)(void);
static volatile uint32_t frame_count;

static void __not_in_flash_func(vsync_fn)(void) {
    if (pending >= 0) {
        front = (uint8_t)pending;
        pending = -1;
    }
    void (*hook)(void) = vsync_hook;
    if (hook) hook();
    frame_count++;   /* frank-duke: for the frame task (core 1's loop) */
}

static bool (*core1_idle)(void);

/* Core 1 between the output's interrupts: the frame task once a frame, then
 * the idle work (the sound mixer) */
static void __not_in_flash_func(core1_loop)(void) {
    static uint32_t task_done;
    void (*task)(void) = frame_task;
    const uint32_t n = frame_count;
    if (task && n != task_done) {
        task_done = n;
        task();
    }
    if (core1_idle) core1_idle();
}

static void core1_main(void) {
    frank_video_run(core1_loop);   /* the output's interrupt on this core */
}

/* The palette: staged here, handed to the output when it is free */
static uint8_t pal_rgb[256 * 3];
static bool pal_staged;
static uint32_t pal_frame;   /* frame_count when the output was given one */
static bool pal_given;

static void pal_flush(void) {
    if (!pal_staged) return;
    if (pal_given && frame_count == pal_frame) return;   /* the last one not shown yet */
    pal_staged = false;
    pal_given = true;
    pal_frame = frame_count;
    frank_video_set_palette(pal_rgb, 3);
}

bool display_init(bool (*idle1)(void)) {
    core1_idle = idle1;
    for (int i = 0; i < 256; i++) pal_rgb[i * 3] = pal_rgb[i * 3 + 1] = pal_rgb[i * 3 + 2] = (uint8_t)i;
    memset(fb, 0, sizeof(fb));
    frank_video_init();
    frank_video_set_row_callback(row_fn);
    frank_video_set_vsync_callback(vsync_fn);
    frank_video_set_palette(pal_rgb, 3);
    frank_launch_core1(core1_main);
    return true;
}

uint8_t *display_backbuffer(void) {
    /* While a swap is pending the back buffer is the pending one: drawing
     * into it again just updates the frame about to be shown. */
    return fb[pending >= 0 ? pending : front ^ 1];
}

void display_present(bool wait) {
    pal_flush();
    pending = (int8_t)(front ^ 1);
    if (wait)
        while (pending >= 0) tight_loop_contents();
}

uint8_t *display_front(void) {
    return fb[front];
}

void display_set_vsync_hook(void (*hook)(void)) {
    vsync_hook = hook;
}

void display_set_frame_task(void (*task)(void)) {
    frame_task = task;
}

uint8_t *display_flip(void) {
    pal_flush();
    pending = -1;
    front ^= 1;
    return fb[front ^ 1];
}

void display_set_palette(const uint8_t *rgb, int first, int count) {
    for (int i = 0; i < count && first + i < 256; i++, rgb += 3)
        memcpy(pal_rgb + (first + i) * 3, rgb, 3);
    pal_staged = true;
    pal_flush();
}

void display_palette_sync(void) {
    while (pal_staged) {
        pal_flush();
        tight_loop_contents();
    }
}

uint32_t display_frames(void) {
    return frame_count;
}
