/*
 * frank-duke3d — jfaudiolib PCM driver: MultiVoc mixes 16-bit stereo on
 * core 1 into frank-sdk's sound ring (frank/audio.h: the I2S DAC or codec,
 * or HDMI).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Core 1 runs the HDMI scanout in interrupts and nothing else, so its idle
 * loop does the mixing (driver_frank_service): whenever the ring has room for
 * a division, MultiVoc's callback mixes the next one. The game changes voices
 * from core 0 under PCM_Lock, a hardware spinlock shared with the mixer.
 *
 * Everything is mixed at the OPL's rate (49716 Hz) and goes to I2S as it is;
 * HDMI plays 44.1 kHz, so for it the divisions are stepped 49716/44100 a
 * frame with linear interpolation (frank-idtech1's pump_hdmi). The volume is
 * applied on the way into the ring. The output is opened and switched on
 * core 0 (frank-sdk: the I2S interrupt belongs to the calling core, never
 * the video's), with the mixer held off meanwhile.
 */
#include "driver_frank.h"

#include <string.h>

#include "pico/stdlib.h"
#include "hardware/sync.h"

#include "frank/audio.h"

/* opl_frank.c (built apart: its Apogee headers clash with jfaudiolib's) */
void opl_frank_mix(int16_t *pcm, uint32_t frames);
#define OPL_SAMPLE_RATE 49716
#define HDMI_RATE 44100

static int ErrorCode;
static int Initialised;
static int Playing;

static char *MixBuffer;
static int MixBufferSize;
static int MixBufferCount;
static int MixBufferCurrent;
static void (*MixCallBack)(void);
static int MixRate = 22050;

/* Not an interrupt-masking lock: core 1 holds it for a whole division's mix,
 * far longer than the HDMI scanout's interrupt may wait. Nothing touches
 * MultiVoc from an interrupt, so masking is not needed. */
static spin_lock_t *mix_lock;

/* The output (core 0 opens and switches it, core 1 feeds it) */
static volatile int out_kind = -1;         /* frank_audio_init's answer, -1: none */
static volatile bool out_hold, out_busy;   /* the mixer kept off / inside its loop */
static volatile uint32_t out_volume = 128; /* 256ths */
static volatile int out_stereo;            /* 0 stereo, 1 swapped, 2 mono */
static uint32_t mix_pos;                   /* 16.16 frames into the playing division */
static uint32_t mix_step = 1u << 16;       /* 16.16 division frames per output frame */

int driver_frank_open(int out, int fallback) {
    out_hold = true;
    __dmb();
    while (out_busy) tight_loop_contents();
    const bool again = out_kind >= 0;
    int got = -1;
    if (out >= 0) {
        const uint32_t rate = out == FRANK_AUDIO_HDMI ? HDMI_RATE : OPL_SAMPLE_RATE;
        got = again ? frank_audio_switch((frank_audio_out_t)out, rate) : frank_audio_init((frank_audio_out_t)out, rate);
    }
    if (got < 0 && fallback >= 0 && fallback != out) {
        const uint32_t rate = fallback == FRANK_AUDIO_HDMI ? HDMI_RATE : OPL_SAMPLE_RATE;
        got = (again || out >= 0) ? frank_audio_switch((frank_audio_out_t)fallback, rate)
                                  : frank_audio_init((frank_audio_out_t)fallback, rate);
    }
    out_kind = got;
    mix_step = got == FRANK_AUDIO_HDMI ? (uint32_t)(((uint64_t)OPL_SAMPLE_RATE << 16) / HDMI_RATE) : 1u << 16;
    __dmb();
    out_hold = false;
    return got;
}

int driver_frank_output(void) { return out_kind; }

void driver_frank_set_volume(uint32_t vol256) { out_volume = vol256 > 256 ? 256 : vol256; }

void driver_frank_set_stereo(int mode) { out_stereo = mode; }

int FrankDrv_GetError(void) { return ErrorCode; }

const char *FrankDrv_ErrorString(int ErrorNumber) {
    (void)ErrorNumber;
    return "FRANK sound";
}

int FrankDrv_PCM_Init(int *mixrate, int *numchannels, int *samplebits, void *initdata) {
    (void)initdata;
    if (!mix_lock) mix_lock = spin_lock_init(spin_lock_claim_unused(true));
    /* Mix what the DAC plays: 16-bit stereo; the rate the game asks for. */
    *numchannels = 2;
    *samplebits = 16;
    /* Everything runs at the OPL's own rate, so music needs no resampler;
     * MultiVoc resamples the game's 11/22 kHz effects anyway. */
    *mixrate = OPL_SAMPLE_RATE;
    MixRate = *mixrate;
    Initialised = 1;
    return 0;
}

void FrankDrv_PCM_Shutdown(void) {
    FrankDrv_PCM_StopPlayback();
    Initialised = 0;
}

int FrankDrv_PCM_BeginPlayback(char *BufferStart, int BufferSize, int NumDivisions,
                               void (*CallBackFunc)(void)) {
    if (!Initialised) return -1;
    FrankDrv_PCM_StopPlayback();
    FrankDrv_PCM_Lock();
    MixBuffer = BufferStart;
    MixBufferSize = BufferSize;
    MixBufferCount = NumDivisions;
    MixBufferCurrent = 0;
    MixCallBack = CallBackFunc;
    /* Prime the first division, as the SDL driver does. */
    MixCallBack();
    mix_pos = 0;
    FrankDrv_PCM_Unlock();
    Playing = 1;
    return 0;
}

void FrankDrv_PCM_StopPlayback(void) {
    if (!Playing) return;
    FrankDrv_PCM_Lock();
    Playing = 0;
    FrankDrv_PCM_Unlock();
}

/* Bench: microseconds core 0 (the game) spent waiting for the mixer. */
volatile uint32_t frank_pcm_wait_us, frank_pcm_locks;

void FrankDrv_PCM_Lock(void) {
    if (!mix_lock) return;
    if (get_core_num() == 0) {
        frank_pcm_locks++;
        if (!spin_try_lock_unsafe(mix_lock)) {
            const uint32_t t0 = time_us_32();
            spin_lock_unsafe_blocking(mix_lock);
            frank_pcm_wait_us += time_us_32() - t0;
        }
        return;
    }
    spin_lock_unsafe_blocking(mix_lock);
}

void FrankDrv_PCM_Unlock(void) {
    if (!mix_lock) return;
    spin_unlock_unsafe(mix_lock);
}

/* Bench (console `mix`): bit 0 effects, bit 1 music. */
volatile uint32_t frank_mix_mask = 3;

/* Bench test tone (console `tone`): a sine added to the mix. */
static volatile uint32_t tone_step, tone_left;
static uint32_t tone_phase;

void driver_frank_tone(uint32_t hz, uint32_t ms) {
    tone_step = (uint32_t)(((uint64_t)hz << 32) / (uint32_t)MixRate);
    tone_left = (uint32_t)((uint64_t)MixRate * ms / 1000u);
}

static void add_tone(int16_t *pcm, uint32_t frames) {
    static int16_t sine[256];
    if (!sine[64])
        for (int i = 0; i < 256; i++) {
            /* integer sine by a quarter-wave parabola: good enough for a bench tone */
            int x = i & 127, y = x * (128 - x);              /* 0..4096 */
            sine[i] = (int16_t)((i < 128 ? 1 : -1) * y * 4); /* +-16384 */
        }
    for (uint32_t i = 0; i < frames && tone_left; i++, tone_left--) {
        const int16_t v = sine[tone_phase >> 24];
        tone_phase += tone_step;
        pcm[2 * i] = v;
        pcm[2 * i + 1] = v;
    }
}

/* The next division: MultiVoc's, the music added */
static void next_division(void) {
    FrankDrv_PCM_Lock();
    MixCallBack();
    if (++MixBufferCurrent >= MixBufferCount) MixBufferCurrent = 0;
    FrankDrv_PCM_Unlock();
    int16_t *d = (int16_t *)(MixBuffer + MixBufferCurrent * MixBufferSize);
    if (!(frank_mix_mask & 1)) memset(d, 0, (size_t)MixBufferSize);
    if (frank_mix_mask & 2) opl_frank_mix(d, (uint32_t)MixBufferSize / 4u);
    if (tone_left) add_tone(d, (uint32_t)MixBufferSize / 4u);
}

/* Core 1's idle loop: keep the ring topped up. Returns true if it mixed. */
bool driver_frank_service(void) {
    if (!Playing || !MixCallBack || out_hold || out_kind < 0) return false;
    out_busy = true;
    __dmb();
    if (out_hold) {
        out_busy = false;
        return false;
    }
    bool did = false;
    const uint32_t frames = (uint32_t)MixBufferSize / 4u, end = frames << 16;
    const uint32_t step = mix_step;
    const int vol = (int)out_volume, stereo = out_stereo;
    uint32_t out[64];
    while (Playing && frank_audio_free() >= 64) {
        for (int k = 0; k < 64; k++) {
            if (mix_pos >= end) {
                next_division();
                mix_pos -= end;
            }
            const int16_t *d = (const int16_t *)(MixBuffer + MixBufferCurrent * MixBufferSize);
            const uint32_t i = mix_pos >> 16;
            int l = d[i * 2], r = d[i * 2 + 1];
            if (step != 1u << 16 && i + 1 < frames) {
                const int f = (int)((mix_pos & 0xffff) >> 1);
                l += ((d[i * 2 + 2] - l) * f) >> 15;
                r += ((d[i * 2 + 3] - r) * f) >> 15;
            }
            l = (l * vol) >> 8;
            r = (r * vol) >> 8;
            if (stereo == 1) {
                const int t = l;
                l = r;
                r = t;
            } else if (stereo == 2) {
                l = r = (l + r) >> 1;
            }
            out[k] = (uint16_t)l | (uint32_t)(uint16_t)r << 16;
            mix_pos += step;
        }
        frank_audio_write(out, 64);
        did = true;
    }
    out_busy = false;
    return did;
}
