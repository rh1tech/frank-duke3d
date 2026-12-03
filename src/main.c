/*
 * frank-duke3d — master (RP2350B, U3): Duke Nukem 3D on one chip.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Core 0 runs the game, core 1 the scanout and the sound mixer. The board
 * is frank-sdk's (clocks, PSRAM, heap, console, reboot and hang recovery,
 * video, sound, the microSD, USB input). The console (the UART, or the USB
 * port in a -DFRANK_CONSOLE=usb build) takes commands while the game runs:
 * type `help`.
 */
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/stdio/driver.h"
#include "hardware/regs/sysinfo.h"
#include "hardware/regs/addressmap.h"

#include "frank/platform.h"
#include "frank/audio.h"
#include "frank/input.h"
#include "frank/storage.h"
#include "frank/video.h"

#include "console.h"
#include "display.h"
#include "shell.h"
#include "ff.h"
#include "frank_game.h"
#include "settings.h"
#include "driver_frank.h"

/* The game's data in PSRAM (memmap_duke.ld, frank-sdk's symbols) */
extern char __psram_bss_start__[], __psram_bss_end__[];

static bool sd_mounted;

/* frank-sdk mounts the card at "" (it retries a card caught mid-transfer by
 * a reset); again after a swap */
static bool sd_mount(void) {
    if (sd_mounted) f_unmount("");
    const FRESULT r = frank_sd_mount();
    sd_mounted = r == FR_OK;
    if (!sd_mounted) printf("sd: no microSD (%d)\n", r);
    return sd_mounted;
}

/* ---- Frame statistics and checks ---- */
static volatile uint32_t frames_shown;
static bool crc_on;

static uint32_t crc32_buf(const uint8_t *p, uint32_t n) {
    static uint32_t table[256] __attribute__((section(".psram_bss")));   /* frame CRCs (debug only): PSRAM */
    if (!table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u));
            table[i] = c;
        }
    uint32_t crc = 0xffffffffu;
    while (n--) crc = table[(crc ^ *p++) & 0xff] ^ (crc >> 8);
    return ~crc;
}

/* dumpframe=N in frank.cfg: frame N's pixels as hex, a row a line (to
 * compare with the host's FRANK_DUMP of the same frame) */
static int dump_frame = -1;

void frank_frame_shown(const uint8_t *frame) {
    if ((int)frames_shown == dump_frame) {
        static const char hx[] = "0123456789abcdef";
        char line[2 * DISPLAY_W + 8];
        for (int y = 0; y < DISPLAY_H; y++) {
            int n = snprintf(line, sizeof(line), "R%03d ", y);
            for (int x = 0; x < DISPLAY_W; x++) {
                const uint8_t v = frame[y * DISPLAY_W + x];
                line[n++] = hx[v >> 4]; line[n++] = hx[v & 15];
            }
            line[n++] = '\n'; line[n] = 0;
            fputs(line, stdout);
        }
    }
    if (crc_on)
        printf("frame %lu crc %08lx\n", (unsigned long)frames_shown,
               (unsigned long)crc32_buf(frame, DISPLAY_W * DISPLAY_H));
    if (!frames_shown) frank_boot_ok();   /* the game is up: this boot counts as good */
    frames_shown++;
    if (frank_fixed_ticks > 0) frank_timer_advance(frank_fixed_ticks);
}

/* /duke3d/frank.cfg: board options, `key=value` lines.
 *   demomenu=0   attract-mode demos without the main menu over them (benchmarks)
 *   ticks=4      deterministic: the game clock advances 4/120 s per shown frame,
 *                so every run renders the same frames (benchmarks, CRC checks)
 *   mix=3        audio mixing: bit 0 effects, bit 1 music (benchmarks)
 *   crc=1        print every shown frame's CRC-32 from boot (compare with the host)
 *   vsync=0|1    a frame is shown from the start of the next HDMI frame (60 fps,
 *                no tearing); the default, but off with ticks= (benchmarks)
 *   args=...     more command-line words for the game, e.g. a benchmark demo:
 *                args=-dbench1.dmo */
/* frank-duke: the game's folder: /duke3d with DUKE3D.GRP, or NAM (TNT Team's
 * Duke 3D total conversion, 1998) from /nam with NAM.GRP, started with -nam
 * (JFDuke3D's NAM mode): NAM when it is the only one on the card, or when
 * /duke3d/frank.cfg says game=nam. frank.cfg is the /duke3d one whenever
 * that folder is there. */
static const char *game_dir = "/duke3d";
static bool game_nam, have_duke, have_nam;

static bool cfg_says_nam(void) {
    FIL f;
    char line[64];
    bool nam = false;
    if (f_open(&f, "/duke3d/frank.cfg", FA_READ) != FR_OK) return false;
    while (f_gets(line, sizeof(line), &f))
        if (!strncmp(line, "game=", 5)) nam = !strncmp(line + 5, "nam", 3);
    f_close(&f);
    return nam;
}

static void choose_game(void) {
    FILINFO fi;
    have_duke = f_stat("/duke3d/DUKE3D.GRP", &fi) == FR_OK;
    have_nam = f_stat("/nam/NAM.GRP", &fi) == FR_OK;
    game_nam = have_nam && (!have_duke || cfg_says_nam());
    game_dir = game_nam ? "/nam" : "/duke3d";
}

static const char *cfg_path(void) {
    static char p[24];
    FILINFO fi;
    const bool duke_dir = f_stat("/duke3d", &fi) == FR_OK;
    snprintf(p, sizeof(p), "%s/frank.cfg", duke_dir ? "/duke3d" : game_dir);
    return p;
}

int frank_demo_menu = 1;
int frank_vsync = 1;
static bool memlog_on;
static char cfg_args[96];

static void load_frank_cfg(void) {
    FIL f;
    char line[64];
    int vsync_cfg = -1;
    if (f_open(&f, cfg_path(), FA_READ) != FR_OK) return;
    while (f_gets(line, sizeof(line), &f)) {
        int v;
        if (sscanf(line, "demomenu=%d", &v) == 1) frank_demo_menu = v;
        if (sscanf(line, "ticks=%d", &v) == 1) frank_fixed_ticks = v;
        if (sscanf(line, "crc=%d", &v) == 1) crc_on = v != 0;
        if (sscanf(line, "dumpframe=%d", &v) == 1) dump_frame = v;
        if (sscanf(line, "vsync=%d", &v) == 1) vsync_cfg = v;
        settings_cfg_line(line);   /* the F12 menu's settings */
        if (sscanf(line, "memlog=%d", &v) == 1) memlog_on = v != 0;
        if (!strncmp(line, "args=", 5)) {
            strncpy(cfg_args, line + 5, sizeof(cfg_args) - 1);
            cfg_args[strcspn(cfg_args, "\r\n")] = 0;
        }
        if (sscanf(line, "mix=%d", &v) == 1) { extern volatile uint32_t frank_mix_mask; frank_mix_mask = (uint32_t)v; }
    }
    f_close(&f);
    frank_vsync = vsync_cfg >= 0 ? vsync_cfg != 0 : frank_fixed_ticks <= 0;
    printf("frank.cfg: demomenu=%d ticks=%d vsync=%d\n", frank_demo_menu, frank_fixed_ticks, frank_vsync);
}

/* Demo benchmark: average fps of each demo as it ends (demo.cpp marks). */
static uint32_t demo_frames0, demo_io0;
static uint64_t demo_t0;
extern volatile uint32_t frank_io_us;

void frank_demo_mark(int start, const char *level) {
    const uint64_t now = time_us_64();
    if (start) {
        demo_frames0 = frames_shown;
        demo_t0 = now;
        demo_io0 = frank_io_us;
        printf("demo %s: start\n", level);
        return;
    }
    const uint32_t n = frames_shown - demo_frames0;
    const uint64_t us = now - demo_t0;
    printf("demo %s: %lu frames in %lu.%01lu s = %lu.%01lu fps (microSD %lu ms)\n", level, (unsigned long)n,
           (unsigned long)(us / 1000000u), (unsigned long)(us / 100000u % 10u),
           (unsigned long)(us ? (uint64_t)n * 1000000u / us : 0),
           (unsigned long)(us ? (uint64_t)n * 10000000u / us % 10u : 0),
           (unsigned long)((frank_io_us - demo_io0) / 1000u));
}

/* ---- Console ---- */
static struct { int code; uint64_t up_at; } tapped[8];

static void cmd_key(int argc, char **argv) {
    if (argc < 2) { printf("key <scancode hex> [down|up|tap]\n"); return; }
    const int code = (int)strtol(argv[1], NULL, 16);
    const char *how = argc > 2 ? argv[2] : "tap";
    if (!strcmp(how, "down")) frank_key_event(code, 1);
    else if (!strcmp(how, "up")) frank_key_event(code, 0);
    else {
        frank_key_event(code, 1);
        for (int i = 0; i < 8; i++)
            if (!tapped[i].code) { tapped[i].code = code; tapped[i].up_at = time_us_64() + 100000; break; }
    }
}

/* memlog: every 10 s, how the PSRAM heap and the game's resource cache
 * stand (hunting slow out-of-memory). */
extern void frank_resource_totals(int *locked, int *purgeable);

/* The largest block malloc can give now (binary search, 4 KB steps). */
static uint32_t heap_largest(void) {
    uint32_t lo = 0, hi = 8u << 20;
    while (hi - lo > 4096) {
        const uint32_t mid = (lo + hi) / 2;
        void *p = malloc(mid);
        if (p) { free(p); lo = mid; } else hi = mid;
    }
    return lo;
}

static void memlog_report(void) {
    int locked, purgeable;
    frank_resource_totals(&locked, &purgeable);
    printf("memlog t=%lu s: largest free block %lu KB | res locked %d KB purgeable %d KB\n",
           (unsigned long)(time_us_64() / 1000000u), (unsigned long)(heap_largest() >> 10),
           locked >> 10, purgeable >> 10);
    frank_heap_report();
}

static void cmd_memlog(int argc, char **argv) {
    memlog_on = !(argc > 1 && !strcmp(argv[1], "off"));
    memlog_report();
}

/* Rates over the last 2 s, updated by frank_service(). */
static uint32_t game_fps_x10, hdmi_fps;
static bool stat_on;

uint32_t frank_game_fps_x10(void) { return game_fps_x10; }

static void cmd_fps(int argc, char **argv) {
    printf("fps: game %lu.%lu, hdmi %lu\n", (unsigned long)(game_fps_x10 / 10),
           (unsigned long)(game_fps_x10 % 10), (unsigned long)hdmi_fps);
}

static void cmd_stat(int argc, char **argv) {
    stat_on = !(argc > 1 && !strcmp(argv[1], "off"));
}

static void cmd_crc(int argc, char **argv) {
    crc_on = !(argc > 1 && !strcmp(argv[1], "off"));
}

static void cmd_ticks(int argc, char **argv) {
    frank_fixed_ticks = argc > 1 ? atoi(argv[1]) : 0;
    printf("timer: %s\n", frank_fixed_ticks ? "fixed ticks per frame" : "real time");
}

static void cmd_mem(int argc, char **argv) {
    extern char __bss_end__[], __StackLimit[];
    printf("psram: bss %lu KB; sram after .bss %lu bytes\n",
           (unsigned long)((__psram_bss_end__ - __psram_bss_start__) >> 10),
           (unsigned long)(__StackLimit - __bss_end__));
    frank_heap_report();
}

static void cmd_ls(int argc, char **argv) {
    if (!sd_mounted && !sd_mount()) return;
    FFDIR dir;
    FILINFO fi;
    const char *path = argc > 1 ? argv[1] : ".";
    if (f_opendir(&dir, path) != FR_OK) { printf("ls: cannot open %s\n", path); return; }
    while (f_readdir(&dir, &fi) == FR_OK && fi.fname[0])
        printf("%10lu %s%s\n", (unsigned long)fi.fsize, fi.fname, (fi.fattrib & AM_DIR) ? "/" : "");
    f_closedir(&dir);
}

/* sdput <bytes> <path>: save what tools/sd_put.sh staged over SWD in
 * frank_sd_stage (its address from the ELF; read uncached: the debugger
 * wrote around the cache). */
#define SD_STAGE_MAX (64u * 1024u)
uint8_t frank_sd_stage[SD_STAGE_MAX] __attribute__((section(".psram_bss"), used));
#define SD_STAGE ((const uint8_t *)((uintptr_t)frank_sd_stage - FRANK_PSRAM_BASE + FRANK_PSRAM_NOCACHE))

static void cmd_sdput(int argc, char **argv) {
    if (argc < 3) { printf("sdput <bytes> <path>\n"); return; }
    const uint32_t n = (uint32_t)strtoul(argv[1], NULL, 0);
    if (n > SD_STAGE_MAX) { printf("ERR sdput: at most %u bytes\n", SD_STAGE_MAX); return; }
    FIL f;
    UINT put = 0;
    if (f_open(&f, argv[2], FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { printf("ERR sdput: cannot create %s\n", argv[2]); return; }
    const FRESULT r = f_write(&f, SD_STAGE, n, &put);
    f_close(&f);
    printf("sdput: %s %lu bytes crc %08lx%s\n", argv[2], (unsigned long)put,
           (unsigned long)crc32_buf(SD_STAGE, n), (r == FR_OK && put == n) ? "" : " WRITE FAILED");
}

static void cmd_snd(int argc, char **argv) {
    extern volatile uint32_t opl_frank_ticks, opl_frank_writes, opl_frank_frames;
    extern volatile uint32_t frank_pcm_wait_us, frank_pcm_locks;
    printf("mixer lock: %lu locks by the game, %lu us waiting\n", (unsigned long)frank_pcm_locks,
           (unsigned long)frank_pcm_wait_us);
    printf("music: %lu ticks, %lu OPL writes, %lu frames\n", (unsigned long)opl_frank_ticks,
           (unsigned long)opl_frank_writes, (unsigned long)opl_frank_frames);
    printf("sound: %s, %lu frames played, %u free in the ring\n", frank_audio_name(),
           (unsigned long)frank_audio_consumed(), frank_audio_free());
    printf("scanout: %s, %lu frames\n", frank_video_backend(), (unsigned long)display_frames());
}

static void cmd_mix(int argc, char **argv) {
    extern volatile uint32_t frank_mix_mask;
    if (argc > 1) frank_mix_mask = (uint32_t)atoi(argv[1]);
    printf("mix: effects %s, music %s\n", (frank_mix_mask & 1) ? "on" : "off",
           (frank_mix_mask & 2) ? "on" : "off");
}

/* sdcrc <path>: read a whole file, print its CRC-32 and the speed. */
static void cmd_sdcrc(int argc, char **argv) {
    if (argc < 2) { printf("sdcrc <path>\n"); return; }
    FIL f;
    if (f_open(&f, argv[1], FA_READ) != FR_OK) { printf("ERR sdcrc: cannot open %s\n", argv[1]); return; }
    static uint32_t table[256] __attribute__((section(".psram_bss")));   /* console only: PSRAM */
    if (!table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u));
            table[i] = c;
        }
    static uint8_t buf[8192] __attribute__((section(".psram_bss")));
    uint32_t crc = 0xffffffffu, total = 0;
    UINT got;
    const uint64_t t0 = time_us_64();
    while (f_read(&f, buf, sizeof(buf), &got) == FR_OK && got) {
        for (UINT i = 0; i < got; i++) crc = table[(crc ^ buf[i]) & 0xff] ^ (crc >> 8);
        total += got;
    }
    const uint64_t us = time_us_64() - t0;
    f_close(&f);
    printf("sdcrc: %s %lu bytes crc %08lx, %lu KB/s\n", argv[1], (unsigned long)total,
           (unsigned long)~crc, (unsigned long)(us ? (uint64_t)total * 1000u / us : 0));
}

/* flashcrc <bytes>: CRC-32 of the firmware as read through XIP (checks the
 * flash clock: compare with the .bin's CRC). */
static void cmd_flashcrc(int argc, char **argv) {
    const uint32_t n = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 0) : 0;
    const uint8_t *p = (const uint8_t *)0x10000000u;
    const uint32_t t0 = time_us_32();
    printf("flashcrc: %lu bytes crc %08lx (%lu us)\n", (unsigned long)n,
           (unsigned long)crc32_buf(p, n), (unsigned long)(time_us_32() - t0));
}

static void cmd_io(int argc, char **argv) {
    extern void frank_io_report(void);
    frank_io_report();
}

static void cmd_tone(int argc, char **argv) {
    const uint32_t hz = argc > 1 ? (uint32_t)atoi(argv[1]) : 1000u;
    const uint32_t ms = argc > 2 ? (uint32_t)atoi(argv[2]) * 1000u : 3000u;
    driver_frank_tone(hz, ms);
    printf("tone %lu Hz for %lu ms (replaces the game's sound)\n", (unsigned long)hz, (unsigned long)ms);
}

static void cmd_usb(int argc, char **argv) {
    frank_input_report();
}

/* Every software restart goes through frank-sdk's: core 1 stopped, the
 * PSRAM out of QPI mode and the clocks back first, or the boot ROM cannot
 * read the flash after the warm reset */
static void __attribute__((noreturn)) frank_reboot_board(void) {
    printf("rebooting\n");
    busy_wait_ms(50);   /* not sleep_ms: no timer interrupt needed (as frank-carmageddon) */
    frank_reboot_clean(false);
}

static void cmd_reboot(int argc, char **argv) {
    frank_reboot_board();
}

static void cmd_errtest(int argc, char **argv);

/* puthex <bytes> <path>: the file's bytes follow as hex on the console (the
 * development build's CDC console: tools/sd_upload.py), written to the
 * microSD; its CRC-32 printed to check */
static void cmd_puthex(int argc, char **argv) {
#if FRANK_CONSOLE_USB
    if (argc < 3) { printf("puthex <bytes> <path>\n"); return; }
    const uint32_t n = (uint32_t)strtoul(argv[1], NULL, 10);
    FIL f;
    if (f_open(&f, argv[2], FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { printf("ERR puthex: cannot write %s\n", argv[2]); return; }
    printf("READY\n");
    static uint8_t buf[4096] __attribute__((section(".psram_bss")));   /* frank-duke: 4 KB writes (a 44 MB GRP), in PSRAM: no SRAM to spare */
    uint32_t got = 0, crc = 0xffffffffu, fill = 0;
    int hi = -1;
    uint64_t idle = time_us_64() + 5000000;
    while (got < n && time_us_64() < idle) {
        const int c = getchar_timeout_us(1000);
        if (c == PICO_ERROR_TIMEOUT) continue;
        idle = time_us_64() + 5000000;
        const int v = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1;
        if (v < 0) continue;
        if (hi < 0) { hi = v; continue; }
        buf[fill++] = (uint8_t)(hi << 4 | v);
        hi = -1;
        got++;
        if (fill == sizeof(buf) || got == n) {
            UINT put;
            f_write(&f, buf, fill, &put);
            for (uint32_t i = 0; i < fill; i++) {
                crc ^= buf[i];
                for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
            }
            fill = 0;
        }
    }
    f_close(&f);
    printf("puthex: %s %lu of %lu bytes, crc %08lx\n", argv[2], (unsigned long)got, (unsigned long)n, (unsigned long)~crc);
#else
    (void)argc; (void)argv;
    printf("ERR puthex: the development build only\n");
#endif
}

/* cat <path>: a text file on the microSD (duke3d.cfg, frank.cfg) */
static void cmd_cat(int argc, char **argv) {
    if (argc < 2) { printf("cat <path>\n"); return; }
    FIL f;
    if (f_open(&f, argv[1], FA_READ) != FR_OK) { printf("ERR cat: cannot open %s\n", argv[1]); return; }
    char line[128];
    while (f_gets(line, sizeof(line), &f)) fputs(line, stdout);
    f_close(&f);
}

/* mkdir <path>: a directory on the microSD (frank-duke: /duke3d for an upload) */
static void cmd_mkdir(int argc, char **argv) {
    if (argc < 2) { printf("mkdir <path>\n"); return; }
    const FRESULT r = f_mkdir(argv[1]);
    if (r != FR_OK && r != FR_EXIST) printf("ERR mkdir: %s (%d)\n", argv[1], (int)r);
}

static void cmd_audio(int argc, char **argv) {
    if (argc > 1) {
        static const struct { const char *name; int out; } outs[] = {
            { "hdmi", FRANK_AUDIO_HDMI }, { "i2s", FRANK_AUDIO_I2S }, { "pwm", FRANK_AUDIO_PWM },
            { "hp", FRANK_AUDIO_HEADPHONES }, { "spk", FRANK_AUDIO_SPEAKER }, { "auto", FRANK_AUDIO_AUTO },
        };
        int out = -2;
        for (unsigned i = 0; i < sizeof(outs) / sizeof(outs[0]); i++)
            if (!strcmp(argv[1], outs[i].name)) out = outs[i].out;
        if (out == -2) { printf("ERR audio: hdmi, i2s, pwm, hp, spk or auto\n"); return; }
        if (driver_frank_open(out, -1) < 0) printf("ERR audio: %s is not on this board\n", argv[1]);
    }
    printf("audio: %s\n", frank_audio_name());
}

static void cmd_menu(int argc, char **argv) {
    (void)argc; (void)argv;
    settings_request();
}

static void cmd_clk(int argc, char **argv) {
    (void)argc; (void)argv;
    frank_clocks_report();
    printf("psram: %u KB at most %u MHz\n", (unsigned)(frank_psram_size() >> 10), frank_psram_mhz_cap());
}

/* cfg [show] | cfg set <line>|<line>... | cfg rm: /duke3d/frank.cfg from the
 * console (the benchmark's settings); read at the next start */
/* frank-duke: frank.cfg with the lines starting with one of `keys` replaced
 * by `lines` (the F12 menu saving), everything else kept */
void frank_cfg_update(const char *const *keys, int nkeys, const char *lines) {
    static char keep[1024] __attribute__((section(".psram_bss")));
    const char *path = cfg_path();
    FIL f;
    size_t n = 0;
    keep[0] = 0;
    if (f_open(&f, path, FA_READ) == FR_OK) {
        char line[100];
        while (f_gets(line, sizeof(line), &f)) {
            bool ours = false;
            for (int i = 0; i < nkeys; i++)
                if (!strncmp(line, keys[i], strlen(keys[i]))) ours = true;
            const size_t l = strlen(line);
            if (!ours && n + l + 1 < sizeof(keep)) { memcpy(keep + n, line, l + 1); n += l; }
        }
        f_close(&f);
    }
    if (n && keep[n - 1] != '\n' && n + 1 < sizeof(keep)) { keep[n++] = '\n'; keep[n] = 0; }
    if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { printf("settings: cannot write %s\n", path); return; }
    UINT put;
    f_write(&f, keep, (UINT)n, &put);
    f_write(&f, lines, (UINT)strlen(lines), &put);
    f_close(&f);
    printf("settings: saved to %s\n", path);
}

void frank_restart(void) { frank_reboot_board(); }

static void cmd_cfg(int argc, char **argv) {
    FIL f;
    const char *path = cfg_path();
    if (argc >= 3 && !strcmp(argv[1], "set")) {
        if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { printf("ERR cfg: cannot write %s\n", path); return; }
        for (int i = 2; i < argc; i++) {
            for (const char *c = argv[i]; *c; c++) f_putc(*c == '|' ? '\n' : *c, &f);
            f_putc(i + 1 < argc ? ' ' : '\n', &f);
        }
        f_close(&f);
    } else if (argc >= 2 && !strcmp(argv[1], "rm")) {
        f_unlink(path);
        return;
    }
    if (f_open(&f, path, FA_READ) != FR_OK) { printf("(no %s)\n", path); return; }
    char line[96];
    while (f_gets(line, sizeof(line), &f)) printf("  %s", line);
    f_close(&f);
}

static const console_cmd_t cmds[] = {
    { "key",    cmd_key,    "key <scancode hex> [down|up|tap]: Build scancode (c8 up, 1d ctrl, 39 space, 1c enter, 01 esc)" },
    { "fps",    cmd_fps,    "game and HDMI frames per second (last 2 s)" },
    { "stat",   cmd_stat,   "stat [off]: print fps and memory every 2 s" },
    { "crc",    cmd_crc,    "crc [off]: print each shown frame's CRC-32" },
    { "ticks",  cmd_ticks,  "ticks <n>: timer advances n/120 s per frame (0 = real time)" },
    { "memlog", cmd_memlog, "memlog [off]: heap, sound arena and resource cache every 10 s" },
    { "mem",    cmd_mem,    "memory use" },
    { "ls",     cmd_ls,     "ls [path]: list a directory on the microSD" },
    { "usb",    cmd_usb,    "what the input sees: keyboards, mice, pads" },
    { "snd",    cmd_snd,    "music and audio counters" },
    { "audio",  cmd_audio,  "audio [hdmi|i2s|hp|spk|auto]: the sound output now (frank-sdk's switch)" },
    { "mix",    cmd_mix,    "mix <0-3>: bench, bit 0 effects, bit 1 music" },
    { "sdcrc",  cmd_sdcrc,  "sdcrc <path>: CRC-32 and read speed of a file on the microSD" },
    { "flashcrc", cmd_flashcrc, "flashcrc <bytes>: CRC-32 of the firmware read back from flash" },
    { "io",     cmd_io,     "microSD reads by file since boot" },
    { "errtest", cmd_errtest, "errtest sd|data|game: show an error screen, restart after 8 s" },
    { "tone",   cmd_tone,   "tone [Hz] [s]: a test sine on the sound output (default 1000 Hz, 3 s)" },
    { "sdput",  cmd_sdput,  "sdput <bytes> <path>: save the file tools/sd_put.sh staged (64 KB max)" },
    { "cfg",    cmd_cfg,    "cfg [show] | cfg set <line>|<line>... | cfg rm: /duke3d/frank.cfg (read at the next start)" },
    { "puthex", cmd_puthex, "puthex <bytes> <path>: receive a file as hex on the USB console (tools/sd_upload.py)" },
    { "mkdir",  cmd_mkdir,  "mkdir <path>: make a directory on the microSD" },
    { "cat",    cmd_cat,    "cat <path>: print a text file from the microSD" },
    { "menu",   cmd_menu,   "open the settings menu (F12)" },
    { "clk",    cmd_clk,    "clocks, the flash and PSRAM timing (and the flash timing found at boot)" },
    { "reboot", cmd_reboot, "restart the master" },
    { NULL, NULL, NULL },
};

/* Called by the game from handleevents(): console commands and key taps. */
void frank_service(void) {
    frank_watchdog_feed();
    frank_crumb_tick();
    console_set_commands(cmds);
    console_service();
    const uint64_t now = time_us_64();
    static uint64_t last;
    static uint32_t last_frames, last_hdmi;
    if (now - last >= 2000000) {
        const uint32_t f = frames_shown, h = display_frames();
        game_fps_x10 = (uint32_t)((uint64_t)(f - last_frames) * 10000000u / (now - last));
        hdmi_fps = (uint32_t)((uint64_t)(h - last_hdmi) * 1000000u / (now - last));
        last = now;
        last_frames = f;
        last_hdmi = h;
        if (stat_on) {
            printf("stat: ");
            cmd_fps(0, NULL);
        }
    }
    static uint64_t memlog_last;
    if (memlog_on && now - memlog_last >= 10000000) {
        memlog_last = now;
        memlog_report();
    }
    for (int i = 0; i < 8; i++)
        if (tapped[i].code && now >= tapped[i].up_at) {
            frank_key_event(tapped[i].code, 0);
            tapped[i].code = 0;
        }
}

/* ---- Boot: SD card, game data, errors ---- */

/* What the game needs in /duke3d: the group file (Atomic Edition 1.4/1.5,
 * registered 1.3d or shareware); DUKE.RTS (the remote ridicule sounds) is
 * optional. */
static const char *const required_files[] = {
    "DUKE3D.GRP",
};
/* NAM: its GRP has the scripts it includes, the main one (GAME.CON) is a
 * file of its own; NAM.RTS is optional */
static const char *const nam_files[] = { "NAM.GRP", "GAME.CON" };
#define N_REQUIRED (sizeof(required_files) / sizeof(required_files[0]))

/* Missing files in /duke3d, listed into `out` (NULL: just count). */
static int missing_files(char *out, size_t out_size) {
    int n = 0;
    size_t len = 0;
    if (out && out_size) out[0] = 0;
    const unsigned nreq = game_nam ? 2 : N_REQUIRED;
    for (unsigned i = 0; i < nreq; i++) {
        char path[32];
        FILINFO fi;
        const char *const name = game_nam ? nam_files[i] : required_files[i];
        snprintf(path, sizeof(path), "%s/%s", game_dir, name);
        if (f_stat(path, &fi) == FR_OK && fi.fsize > 0) continue;
        n++;
        if (out && len + 16 < out_size)
            len += (size_t)snprintf(out + len, out_size - len, "%s ", name);
    }
    return n;
}

/* Waiting on an error screen: USB, the console and a key. */
static bool any_key(void) {
    frank_watchdog_feed();
    frank_input_poll();
    console_set_commands(cmds);
    console_service();
    frank_key_t ev;
    bool key = false;
    while (frank_input_key(&ev))
        if (ev.down) key = true;
    return key;
}

static void wait_for_sd(void) {
    if (sd_mount()) return;
    shell_error("NO SD CARD", "Waiting for the card...");
    shell_printf("Insert a FAT32 or exFAT microSD card with the Duke Nukem 3D data in:\n");
    shell_highlight("  /duke3d/DUKE3D.GRP (Atomic Edition, registered or shareware),\n  /duke3d/DUKE.RTS (optional)");
    while (!sd_mount()) {
        const uint64_t until = time_us_64() + 1000000;
        while (time_us_64() < until) any_key();
    }
    shell_welcome();
    shell_printf("SD card mounted.\n");
}

static void wait_for_data(void) {
    static char list[400];
    int n = missing_files(list, sizeof(list));
    if (!n) return;
    shell_error("NO GAME DATA", "Waiting for the files...");
    shell_printf("Copy DUKE3D.GRP (Duke Nukem 3D Atomic Edition, registered or shareware) to /duke3d on the card. Missing:\n");
    shell_highlight("%s\n", list);
    /* The card may be swapped meanwhile: mount again each time. */
    while (n) {
        const uint64_t until = time_us_64() + 2000000;
        while (time_us_64() < until) any_key();
        n = sd_mount() ? (choose_game(), missing_files(NULL, 0)) : (int)N_REQUIRED;
    }
    shell_welcome();
    shell_printf("Game data found.\n");
}

/* frank-duke: the card has Duke and NAM: which one, on the welcome screen.
 * Up/Down (or D/N) and Enter on a USB keyboard, a gamepad's d-pad and A or
 * Start, or the console's `key` (c8, d0, 1c); the last one chosen is
 * selected first (frank.cfg's game=). */
extern char keystatus[256];

static bool ask_game(void) {
    static const char *const items[2] = { "Duke Nukem 3D", "NAM" };
    static const char *const hint = "Up/Down, Enter";
    int sel = cfg_says_nam() ? 1 : 0;
    uint32_t pad_was = frank_input_pad(0);
    bool chosen = false;
    shell_choice("Which game?", items, 2, sel, hint);
    while (!chosen) {
        frank_watchdog_feed();
        frank_input_poll();
        console_set_commands(cmds);
        console_service();
        int move = 0;
        frank_key_t ev;
        while (frank_input_key(&ev)) {
            if (!ev.down) continue;
            if (ev.key == 0x52) move = -1;                       /* up */
            else if (ev.key == 0x51) move = 1;                   /* down */
            else if (ev.key == 0x07) { sel = 0; chosen = true; } /* D */
            else if (ev.key == 0x11) { sel = 1; chosen = true; } /* N */
            else if (ev.key == 0x28 || ev.key == 0x58 || ev.key == 0x2c) chosen = true;
        }
        const uint32_t pad = frank_input_pad(0), pressed = pad & ~pad_was;
        pad_was = pad;
        if (pressed & FRANK_PAD_UP) move = -1;
        if (pressed & FRANK_PAD_DOWN) move = 1;
        if (pressed & (FRANK_PAD_SOUTH | FRANK_PAD_START)) chosen = true;
        /* the console's `key` (Build scancodes) */
        if (keystatus[0xc8]) { keystatus[0xc8] = 0; move = -1; }
        if (keystatus[0xd0]) { keystatus[0xd0] = 0; move = 1; }
        if (keystatus[0x1c]) { keystatus[0x1c] = 0; chosen = true; }
        if (move) {
            sel = (sel + move + 2) % 2;
            shell_choice("Which game?", items, 2, sel, hint);
        }
    }
    shell_choice("Which game?", items, 2, sel, NULL);
    static const char *const keys[] = { "game=" };
    frank_cfg_update(keys, 1, sel ? "game=nam\n" : "game=duke\n");
    return sel == 1;
}

/* A fatal game error (ThrowError): its message on the error screen until a
 * key, then a restart. */
void frank_fatal(const char *msg) {
    shell_error("GAME ERROR", "Press any key to restart");
    shell_errorf("%s\n", msg);
    while (!any_key()) tight_loop_contents();
    frank_reboot_board();
}

/* frank-sw: the console's last output, kept for the stop screen: the
 * release has no USB console and its UART is not always read, so the reason
 * for an exit (the SDK's panic(), the game's message boxes and errors) is
 * shown with it. In PSRAM: SRAM is short. */
#define TAIL_BYTES 1024u
static char tail_buf[TAIL_BYTES] __attribute__((section(".psram_bss")));
static uint32_t tail_pos;   /* bytes written, ever */

static void tail_out_chars(const char *buf, int len) {
    for (int i = 0; i < len; i++) tail_buf[tail_pos++ & (TAIL_BYTES - 1u)] = buf[i];
}
static stdio_driver_t tail_driver = { .out_chars = tail_out_chars };

/* The last `lines` lines of it, onto the error screen. */
static void show_tail(int lines) {
    const uint32_t end = tail_pos, avail = end < TAIL_BYTES ? end : TAIL_BYTES;
    uint32_t start = end;
    int seen = 0;
    while (start > end - avail) {
        const char c = tail_buf[(start - 1u) & (TAIL_BYTES - 1u)];
        if (c == '\n' && start != end && ++seen > lines) break;
        start--;
    }
    static char out[TAIL_BYTES + 1] __attribute__((section(".psram_bss")));   /* the stop screen only: PSRAM */
    uint32_t n = 0;
    for (uint32_t i = start; i < end && n < TAIL_BYTES; i++) {
        const char c = tail_buf[i & (TAIL_BYTES - 1u)];
        if (c != '\r') out[n++] = c;
    }
    out[n] = 0;
    shell_errorf("%s", out);
}

/* exit(): the game's Quit, or a panic. Restart (a panic shows a screen). */
void __attribute__((noreturn)) _exit(int status) {
    if (status != 0) {
        shell_error("SYSTEM ERROR", "Press any key to restart");
        shell_errorf("The firmware stopped (status %d). The console's last lines:\n", status);
        show_tail(8);
        while (!any_key()) tight_loop_contents();
    }
    frank_reboot_board();
}

/* errtest sd|data|game: show an error screen (bench: screenshots), then
 * restart after 8 s. */
static void cmd_errtest(int argc, char **argv) {
    const char *what = argc > 1 ? argv[1] : "game";
    if (!strcmp(what, "sd")) {
        shell_error("NO SD CARD", "Waiting for the card...");
        shell_printf("Insert a FAT32 or exFAT microSD card with the Duke Nukem 3D data in:\n");
        shell_highlight("  /duke3d/DUKE3D.GRP (Atomic Edition, registered or shareware),\n  /duke3d/DUKE.RTS (optional)");
    } else if (!strcmp(what, "data")) {
        shell_error("NO GAME DATA", "Waiting for the files...");
        shell_printf("Copy DUKE3D.GRP (Duke Nukem 3D Atomic Edition, registered or shareware) to /duke3d on the card. Missing:\n");
        shell_highlight("DUKE3D.GRP\n");
    } else {
        shell_error("GAME ERROR", "Press any key to restart");
        shell_errorf("cache1d.c: Out of memory!\n");
    }
    const uint64_t until = time_us_64() + 8000000;
    while (time_us_64() < until) tight_loop_contents();
    frank_reboot_board();
}

/* frank-duke: the game reads some memory it allocated before writing it,
 * so a cold start (PSRAM random) played a demo differently from a restart
 * (PSRAM as the last run left it) and from the host (fresh pages are zero):
 * the free heap is cleared once, before the game allocates */
static void heap_clear(void) {
    const uint32_t n = heap_largest();
    void *p = n ? malloc(n) : NULL;
    if (!p) return;
    memset(p, 0, n);
    free(p);
}

int main(void) {
    frank_init("frank-duke3d", FRANK_DUKE_VERSION);
    stdio_set_driver_enabled(&tail_driver, true);   /* for the stop screen */
    console_init();
    frank_watchdog_start(16000);   /* fed from the game's event loop and its file reads */
    printf("\n\nfrank-duke3d " FRANK_DUKE_VERSION " on " FRANK_BOARD_NAME " (%s %s)\n", __DATE__, __TIME__);
    heap_clear();

#if FRANK_VIDEO_OUT_COMPOSITE
    /* composite: PAL or NTSC is set before the output starts, so frank.cfg's
     * tvpal= is read first, if the card is there (the settings, F12) */
    if (sd_mount()) {
        FIL f;
        char line[64];
        choose_game();
        if (f_open(&f, cfg_path(), FA_READ) == FR_OK) {
            while (f_gets(line, sizeof(line), &f))
                if (!strncmp(line, "tvpal=", 6)) settings_cfg_line(line);
            f_close(&f);
        }
    }
    frank_video_set_composite_pal(settings_board()->tvpal != 0);
#endif
    if (!display_init(driver_frank_service)) printf("video: init failed\n");
    shell_welcome();
    shell_printf("frank-duke3d %s on %s, RP2350%s\n", FRANK_DUKE_VERSION, FRANK_BOARD_NAME,
                 (*(io_ro_32 *)(SYSINFO_BASE + SYSINFO_PACKAGE_SEL_OFFSET) & 1) ? "A" : "B");
    if (!frank_psram_size()) {
        shell_error("NO PSRAM", "The game needs 8 MB of PSRAM");
        shell_errorf("No PSRAM answered on this board.\n");
        for (;;) any_key();
    }
    shell_printf("PSRAM: %lu KB free for the game.\n",
                 (unsigned long)((FRANK_PSRAM_BASE + frank_psram_size() - (uint32_t)__psram_bss_end__) >> 10));
    frank_input_init();
#if FRANK_USB_HOST
    shell_printf("USB host started: keyboard, mouse, gamepad.\n");
#else
    shell_printf("USB: the development console (no keyboard).\n");
#endif
    wait_for_sd();
    choose_game();
    if (have_duke && have_nam) {   /* both on the card: the player picks */
        game_nam = ask_game();
        game_dir = game_nam ? "/nam" : "/duke3d";
    }
    wait_for_data();
    shell_printf("SD card: %s holds the game data.\n", game_dir);
    f_chdir(game_dir);
    load_frank_cfg();
    settings_apply();   /* the F12 menu's sound settings: the output opens here, on core 0 */
    shell_highlight(game_nam ? "Starting NAM...\n" : "Starting Duke Nukem 3D...\n");
    shell_end(2000);

    /* the game's command line: frank.cfg's args= words after the defaults */
    static const char *argv[16] = { "duke3d", "-nosetup" };
    int argc = 2;
    if (game_nam) {
        argv[argc++] = "-nam";
        argv[argc++] = "-xGAME.CON";   /* NAM's main script (JFDuke3D's NAM mode wants nam.con) */
    }
    for (char *w = strtok(cfg_args, " \t"); w && argc < 15; w = strtok(NULL, " \t")) argv[argc++] = w;
    argv[argc] = NULL;
    if (cfg_args[0]) printf("game arguments from frank.cfg: %d\n", argc - 2);
    const int r = frank_game_main(argc, argv);
    printf("game exited (%d)\n", r);
    frank_reboot_board();
}
