/*
 * frank-duke3d — jfaudiolib PCM driver for the FRANK master (driver_frank.c).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef DRIVER_FRANK_H
#define DRIVER_FRANK_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int FrankDrv_GetError(void);
const char *FrankDrv_ErrorString(int ErrorNumber);
int FrankDrv_PCM_Init(int *mixrate, int *numchannels, int *samplebits, void *initdata);
void FrankDrv_PCM_Shutdown(void);
int FrankDrv_PCM_BeginPlayback(char *BufferStart, int BufferSize, int NumDivisions,
                               void (*CallBackFunc)(void));
void FrankDrv_PCM_StopPlayback(void);
void FrankDrv_PCM_Lock(void);
void FrankDrv_PCM_Unlock(void);

/* Core 1: mix into the sound ring while it has room. True if it mixed. */
bool driver_frank_service(void);
/* Core 0: open (or switch to) a frank_audio_out_t; `fallback` (or -1) if
 * the board has not got it. Returns the output in use, -1 for none. */
int driver_frank_open(int out, int fallback);
int driver_frank_output(void);
/* 256ths, 256 = unity */
void driver_frank_set_volume(uint32_t vol256);
/* 0 stereo, 1 left and right swapped, 2 mono */
void driver_frank_set_stereo(int mode);
/* Bench: replace the output with a sine for `ms` milliseconds. */
void driver_frank_tone(uint32_t hz, uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif
