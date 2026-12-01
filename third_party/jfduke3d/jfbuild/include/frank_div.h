/* frank-duke: 64-by-32 signed division for divscale()/scale() on the board.
 * The Cortex-M33 divides 32 bits in hardware, libgcc's 64-by-64 division
 * (__aeabi_ldivmod) is a slow loop. When the quotient fits in 32 bits (what
 * Build always assumes: the x86 idiv faults otherwise) it is the long
 * division of Hacker's Delight (divlu) on 16-bit digits; else, and for a
 * zero divisor, the plain 64-bit division, so every result is the same.
 * One copy, in SRAM (engine.c): inlined at every divscale it took 22 KB. */
#ifndef FRANK_DIV_H
#define FRANK_DIV_H
#include <stdint.h>

int32_t frank_div64_32(int64_t n, int32_t d);   /* engine.c, in SRAM */
#endif
