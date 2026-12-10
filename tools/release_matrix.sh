# release_matrix.sh — the release variants, frank-idtech1's: "BOARD OUTPUT
# OVERCLOCK [VGA back-end]". HDMI on every board; VGA on M2 and PC (HSTX's
# DispHSTX and PIO) and M1 (PIO); composite on M2 (504 MHz only); each
# at 504 MHz (overclocked) only (a number for OVERCLOCK: that clock). The UKTailwind (TW) is left out: frank-sdk marks it
# unstable, and it runs neither clock's image (378 MHz is its top).
# Sourced by release.sh and tools/build_matrix.sh.
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
DUKE_CONFIGS=()
# Heavy game: 504 MHz only. It is not playable at 252 MHz, so no 252 (or
# 378) MHz image is ever released.
for mhz in 504; do
    for b in M1 M2 NA NB FZ FN Z0 PC AF OL; do DUKE_CONFIGS+=("$b hdmi $mhz" "$b dvi $mhz"); done
    DUKE_CONFIGS+=("M2 vga $mhz hstx" "M2 vga $mhz pio" "PC vga $mhz hstx" "PC vga $mhz pio" "M1 vga $mhz pio")
done
DUKE_CONFIGS+=("M2 composite ON")
