# release_matrix.sh — the release variants, frank-idtech1's: "BOARD OUTPUT
# OVERCLOCK [VGA back-end]". HDMI on every board; VGA on M2 and PC (HSTX's
# DispHSTX and PIO) and M1 (PIO); composite on M2 (504 MHz only); each
# overclocked (504 MHz) and not (378, or 252 where the output wants it).
# Sourced by release.sh and tools/build_matrix.sh.
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
DUKE_CONFIGS=()
for oc in ON OFF; do
    for b in M1 M2 NA NB FZ FN Z0 PC TW AF OL; do DUKE_CONFIGS+=("$b hdmi $oc"); done
    DUKE_CONFIGS+=("M2 vga $oc hstx" "M2 vga $oc pio" "PC vga $oc hstx" "PC vga $oc pio" "M1 vga $oc pio")
done
DUKE_CONFIGS+=("M2 composite ON")
# DVI (frank-sdk's murm: plain DVI over PIO for older monitors), overclocked
for b in M1 M2 NA NB FZ FN Z0 PC TW AF OL; do DUKE_CONFIGS+=("$b dvi ON"); done
# TW's DVI at 252 as well as 378 (its top); Z0's at 378 and 252 as well as
# 504 (a number in place of ON/OFF: that clock)
DUKE_CONFIGS+=("TW dvi OFF" "Z0 dvi 378" "Z0 dvi OFF")
