/*
 * frank-duke3d — the board's settings (F12): what frank.cfg keeps of them,
 * the sound output they choose, and the keys of the menu while it is open.
 * The window itself is src/game/frmenu.c, drawn with the game's own art.
 *
 * Keys: Up/Down choose, Left/Right change, Enter opens or does, Esc goes
 * back, F12 closes. A gamepad: the d-pad, A (Enter), B (Esc), Start (close);
 * Select+Start opens the menu.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "settings.h"

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "font6x8.h"
#include "driver_frank.h"
#include "frank/audio.h"
#include "frank/video.h"
#include "frank/input.h"

#define PSRAM_BSS __attribute__((section(".psram_bss")))

/* main.c */
extern int frank_vsync;
void frank_cfg_update(const char *const *keys, int nkeys, const char *lines);

/* ---- The settings ---- */

/* The outputs (frank/audio.h: one at a time), in frank.cfg's audio= order;
 * those this board (this build) has are offered. A codec (TLV320: the
 * Next, FRANK Z0, the Fruit Jam) drives its headphones, its speaker or
 * both; a PCM5122 HAT only where the board file has one (probing its I2C
 * may disturb the PS/2 port on the Z0: frank-idtech1). */
static const char *const out_names[] = {
    "HDMI",
#if FRANK_AUDIO_I2S_DAC_TLV320DAC3100
    "Both",
#else
    "I2S DAC",
#endif
    "Phones", "Speaker", "PWM", "DAC HAT",
};
static const int out_kinds[] = {
    FRANK_AUDIO_HDMI, FRANK_AUDIO_I2S, FRANK_AUDIO_HEADPHONES, FRANK_AUDIO_SPEAKER,
    FRANK_AUDIO_PWM, FRANK_AUDIO_HAT,
};
#define N_OUT ((int)(sizeof(out_names) / sizeof(out_names[0])))

int settings_out_count(void) { return N_OUT; }
const char *settings_out_name(int i) { return i >= 0 && i < N_OUT ? out_names[i] : "?"; }
bool settings_out_ok(int i) {
    if (i < 0 || i >= N_OUT) return false;
    if (out_kinds[i] == FRANK_AUDIO_HAT) {
#ifdef FRANK_HAS_AUDIO_HAT
        return true;
#else
        return false;
#endif
    }
#if FRANK_VIDEO_OUT_VGA || FRANK_VIDEO_OUT_COMPOSITE
    if (out_kinds[i] == FRANK_AUDIO_HDMI) return false;   /* no HDMI to carry it */
#endif
    return frank_audio_available((frank_audio_out_t)out_kinds[i]);
}

static settings_t cfg PSRAM_BSS, cfg_saved PSRAM_BSS;
static bool cfg_loaded PSRAM_BSS;

/* The board's DAC (or PWM, the codec, the HAT) by default, HDMI only on a
 * board with none: with the sound off HDMI the picture is plain DVI, which
 * every monitor shows (frank-sdk) */
static int default_out(void) {
    for (int i = 0; i < N_OUT; i++)
        if (out_kinds[i] != FRANK_AUDIO_HDMI && settings_out_ok(i)) return i;
    return 0;
}

static bool hdmi_loaded;   /* frank.cfg had the sound on HDMI */

static void cfg_defaults(void) {
    cfg.audio = default_out();
    cfg.volume = 5;
    cfg.stereo = 0;
    cfg.mouse = 10;
    cfg.invert = 0;
    cfg.showfps = 0;
    cfg.tvpal = 0;
    cfg_loaded = true;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

settings_t *settings_board(void) {
    if (!cfg_loaded) cfg_defaults();
    return &cfg;
}

void settings_cfg_line(const char *line) {
    int v;
    if (!cfg_loaded) cfg_defaults();
    if (sscanf(line, "audio=%d", &v) == 1) {
        cfg.audio = clampi(v, 0, N_OUT - 1);
        hdmi_loaded = out_kinds[cfg.audio] == FRANK_AUDIO_HDMI;
    }
    if (sscanf(line, "volume=%d", &v) == 1) cfg.volume = clampi(v, 0, 10);
    if (sscanf(line, "stereo=%d", &v) == 1) cfg.stereo = clampi(v, 0, 2);
    if (sscanf(line, "mouse=%d", &v) == 1) cfg.mouse = clampi(v, 1, 30);
    if (sscanf(line, "mouseinvert=%d", &v) == 1) cfg.invert = v != 0;
    if (sscanf(line, "showfps=%d", &v) == 1) cfg.showfps = v != 0;
    if (sscanf(line, "tvpal=%d", &v) == 1) cfg.tvpal = v != 0;
}

int settings_mouse_tenths(void) { return cfg_loaded ? cfg.mouse : 10; }
bool settings_mouse_invert(void) { return cfg_loaded && cfg.invert; }
bool settings_show_fps(void) { return cfg_loaded && cfg.showfps; }

static int opened_for = -1;   /* the cfg.audio the output was opened for */

void settings_apply(void) {
    if (!cfg_loaded) cfg_defaults();
    driver_frank_set_volume((uint32_t)(cfg.volume * 256 / 10));
    driver_frank_set_stereo(cfg.stereo);
    if (cfg.audio != opened_for) {
        /* what the board has, else its own choice (frank-sdk's AUTO), which
         * then is the setting */
        const int got = driver_frank_open(settings_out_ok(cfg.audio) ? out_kinds[cfg.audio] : -1, FRANK_AUDIO_AUTO);
        if (!settings_out_ok(cfg.audio))
            for (int i = 0; i < N_OUT; i++)
                if (out_kinds[i] == got && settings_out_ok(i)) { cfg.audio = i; break; }
        opened_for = cfg.audio;
        printf("sound: %s\n", got >= 0 ? frank_audio_name() : "no output");
    }
}

void settings_save(void) {
    static const char *const keys[] = { "audio=", "volume=", "stereo=", "mouse=", "mouseinvert=", "showfps=", "vsync=", "tvpal=" };
    char lines[192];
    snprintf(lines, sizeof(lines), "audio=%d\nvolume=%d\nstereo=%d\nmouse=%d\nmouseinvert=%d\nshowfps=%d\nvsync=%d\ntvpal=%d\n",
             cfg.audio, cfg.volume, cfg.stereo, cfg.mouse, cfg.invert, cfg.showfps, frank_vsync, cfg.tvpal);
    frank_cfg_update(keys, (int)(sizeof(keys) / sizeof(keys[0])), lines);
}

/* DEL held at power-on (frank-sdk: plain DVI this boot, no HDMI sound): the
 * sound back to the default and saved, so the next boots start in DVI too */
void settings_dvi_check(void) {
    static bool done;
    if (done || !frank_video_dvi_forced()) return;
    done = true;
    if (out_kinds[cfg.audio] == FRANK_AUDIO_HDMI) {
        cfg.audio = default_out();
        settings_apply();
    }
    if (hdmi_loaded) {
        hdmi_loaded = false;
        settings_save();
        printf("sound: DEL at power-on: %s, saved\n", out_names[cfg.audio]);
    }
}

/* ---- The menu's keys ---- */

/* Build scancodes */
#define K_UP 0xc8
#define K_DOWN 0xd0
#define K_LEFT 0xcb
#define K_RIGHT 0xcd
#define K_ENTER 0x1c
#define K_ESC 0x01
#define K_F12 0x58

static struct {
    bool requested, open;
    int queue[16];
    int qhead, qtail;
    int held, held_next;
    uint32_t pad_prev;
} M PSRAM_BSS;

void settings_request(void) { M.requested = true; }
bool settings_requested(void) { return M.requested; }
bool settings_is_open(void) { return M.open; }

static void push(int code) {
    const int n = (M.qhead + 1) % 16;
    if (n != M.qtail) { M.queue[M.qhead] = code; M.qhead = n; }
}

void settings_key(int code, int down) {
    const int now = (int)to_ms_since_boot(get_absolute_time());
    if (down) {
        push(code);
        if (code == K_UP || code == K_DOWN || code == K_LEFT || code == K_RIGHT) {
            M.held = code;
            M.held_next = now + 350;
        }
    } else if (code == M.held) {
        M.held = 0;
    }
}

/* a gamepad: the d-pad and A/B/Start as keys, on their edges */
static void poll_gamepad(void) {
    const uint32_t now = frank_input_pad(0);
    static const struct { uint32_t bit; int code; } map[] = {
        { FRANK_PAD_UP, K_UP }, { FRANK_PAD_DOWN, K_DOWN }, { FRANK_PAD_LEFT, K_LEFT }, { FRANK_PAD_RIGHT, K_RIGHT },
        { FRANK_PAD_SOUTH, K_ENTER },   /* A */
        { FRANK_PAD_EAST, K_ESC },      /* B */
        { FRANK_PAD_START, K_F12 },
    };
    for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        const bool on = now & map[i].bit, was = M.pad_prev & map[i].bit;
        if (on != was) settings_key(map[i].code, on);
    }
    M.pad_prev = now;
}

int settings_next_key(void) {
    poll_gamepad();
    if (M.qtail != M.qhead) {
        const int k = M.queue[M.qtail];
        M.qtail = (M.qtail + 1) % 16;
        return k;
    }
    const int now = (int)to_ms_since_boot(get_absolute_time());
    if (M.held && now >= M.held_next) {   /* key repeat */
        M.held_next = now + 90;
        return M.held;
    }
    return -1;
}

void settings_run(void (*poll)(void)) {
    if (!cfg_loaded) cfg_defaults();
    M.requested = false;
    M.open = true;
    M.qhead = M.qtail = 0;
    M.held = 0;
    M.pad_prev = frank_input_pad(0);   /* Select+Start, still held, are no keys */
    cfg_saved = cfg;
    const int vsync_saved = frank_vsync;
    frmenu_run(poll);
    if (memcmp(&cfg, &cfg_saved, sizeof(cfg)) || frank_vsync != vsync_saved) settings_save();
    M.open = false;
}

/* ---- Text for the fps counter (frlayer.c) ---- */

void settings_text(uint8_t *fb, int x, int y, const char *s, uint8_t c) {
    for (; *s; s++, x += 6) {
        if (*s == '\n') break;
        const unsigned u = (unsigned char)*s;
        const uint8_t *g = font6x8[(u >= 32 && u < 127) ? u - 32 : '?' - 32];
        for (int r = 0; r < 8; r++)
            for (int k = 0; k < 6; k++)
                if ((g[r] & (0x80 >> k)) && (unsigned)(x + k) < 320 && (unsigned)(y + r) < 200)
                    fb[(y + r) * 320 + x + k] = c;
    }
}
