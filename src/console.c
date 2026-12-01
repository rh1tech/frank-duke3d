/*
 * frank-duke3d — the line console, on frank-sdk's (the UART, or the USB CDC
 * port in a -DFRANK_CONSOLE=usb build).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Every command answers with a final line starting "OK" or "ERR" so a host
 * script can wait for completion without knowing the command's output.
 *
 * The bytes come from frank_console_poll(), which acts on frank-sdk's
 * protocol itself ("~BOOT~", "~RST~", its "~C ...~" built-ins). A command is
 * a plain line ("key 58 tap"), as the bench tools send it, or "~C key 58
 * tap~" (frank-sdk's MCP); both run from the table below. The bytes of a
 * "~...~" sequence are left out of the plain line.
 *
 * On the UART the received bytes are taken by its interrupt at once into a
 * 512-byte ring, which a stdio driver of its own hands to getchar (and so to
 * frank_console_poll): the console is polled once a game frame, and the
 * UART's 32-byte FIFO, under 3 ms at 115200, lost the end of every longer
 * command ("cfg set ...").
 */
#include "console.h"

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/stdio/driver.h"
#include "hardware/irq.h"
#include "hardware/uart.h"

#include "frank/platform.h"

#define LINE_MAX 256
#define ARGS_MAX 12

static void run_line(const console_cmd_t *cmds, char *line) {
    char *argv[ARGS_MAX];
    int argc = 0;
    /* Words, or "quoted strings" (file names with spaces). */
    for (char *p = line; *p && argc < ARGS_MAX;) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        char *end;
        if (*p == '"') {
            argv[argc++] = ++p;
            end = strchr(p, '"');
        } else {
            argv[argc++] = p;
            end = p + strcspn(p, " \t");
        }
        if (!end || !*end) break;
        *end = 0;
        p = end + 1;
    }
    if (!argc)
        return;
    if (!strcmp(argv[0], "help")) {
        for (const console_cmd_t *c = cmds; c->name; c++)
            printf("  %-8s %s\n", c->name, c->help);
        printf("OK\n");
        return;
    }
    for (const console_cmd_t *c = cmds; c->name; c++) {
        if (!strcmp(argv[0], c->name)) {
            c->fn(argc, argv);
            printf("OK %s\n", c->name);
            return;
        }
    }
    printf("ERR unknown command '%s'\n", argv[0]);
}

#if !FRANK_CONSOLE_USB && defined(PICO_DEFAULT_UART)
#define CON_UART UART_INSTANCE(PICO_DEFAULT_UART)
static volatile uint8_t rx_buf[512];
static volatile uint32_t rx_head, rx_tail;

static void rx_isr(void) {
    while (uart_is_readable(CON_UART)) {
        const uint8_t ch = (uint8_t)uart_getc(CON_UART);
        if (rx_head - rx_tail < sizeof rx_buf) rx_buf[rx_head++ % sizeof rx_buf] = ch;
    }
}

static int rx_in_chars(char *buf, int len) {
    int n = 0;
    while (n < len && rx_tail != rx_head) buf[n++] = (char)rx_buf[rx_tail++ % sizeof rx_buf];
    return n ? n : PICO_ERROR_NO_DATA;
}

static stdio_driver_t rx_driver = { .in_chars = rx_in_chars };
#endif

void console_init(void) {
#if !FRANK_CONSOLE_USB && defined(PICO_DEFAULT_UART)
#if PICO_DEFAULT_UART_RX_PIN == 45
    /* frank-sw: FRANK Next's GP45 (UART0 RX) is shared with the ESP8266
     * through a mux, and its chatter garbled the commands (and the replies
     * took core 0 over at start-up): the UART only transmits there */
    hw_clear_bits(&uart_get_hw(CON_UART)->cr, UART_UARTCR_RXE_BITS);
#else
    stdio_set_driver_enabled(&rx_driver, true);
    const int irq = PICO_DEFAULT_UART ? UART1_IRQ : UART0_IRQ;
    irq_set_exclusive_handler(irq, rx_isr);
    irq_set_enabled(irq, true);
    uart_set_irq_enables(CON_UART, true, false);
#endif
#endif
}

static const console_cmd_t *the_cmds;
static char line[LINE_MAX];
static size_t line_n;

/* One received character into the line; a complete line runs. */
static void console_char(int ch) {
    static bool in_seq;   /* inside a "~...~" of frank-sdk's protocol */
    if (ch == '~') {
        in_seq = !in_seq;
        return;
    }
    if (in_seq) return;
    if (ch == '\r' || ch == '\n') {
        line[line_n] = 0;
        printf("\n");
        const size_t n = line_n;
        line_n = 0;
        if (n) run_line(the_cmds, line);
        printf("> ");
    } else if ((ch == 8 || ch == 127) && line_n) {
        line_n--;
    } else if (ch >= 32 && line_n < LINE_MAX - 1) {
        line[line_n++] = (char)ch;
    }
}

/* frank-amiga: the characters received so far, without waiting (a modal
 * screen's own loop, ui/menu.c, keeps the console going so). A command
 * that runs from here must not call this again. */
static void console_cmd(const char *l) {
    static char buf[LINE_MAX];
    strncpy(buf, l, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    run_line(the_cmds, buf);
}

void console_service(void) {
    static bool busy;
    if (!the_cmds || busy) return;
    busy = true;
    frank_console_poll(console_char, console_cmd);
    busy = false;
}

void console_set_commands(const console_cmd_t *cmds) {
    the_cmds = cmds;
}
