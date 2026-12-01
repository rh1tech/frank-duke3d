/*
 * frank-duke3d — the line console (on frank-sdk's).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FRANK_CONSOLE_H
#define FRANK_CONSOLE_H

typedef struct {
    const char *name;
    void (*fn)(int argc, char **argv);
    const char *help;
} console_cmd_t;

/* After frank_init(): the UART's receive interrupt (see console.c). */
void console_init(void);
/* The table console_service() runs commands from. */
void console_set_commands(const console_cmd_t *cmds);
/* Runs the commands received so far, without waiting (from a modal loop). */
void console_service(void);

#endif
