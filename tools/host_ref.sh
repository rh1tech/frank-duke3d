#!/usr/bin/env bash
# frank-duke3d — the Mac reference build: the same game and engine code as
# the firmware (NB_SMALL, classic renderer), headless, deterministic.
#
#   tools/host_ref.sh build              build third_party/jfduke3d/duke3d
#   tools/host_ref.sh demo DEMO [LOG]    play DEMO (in the data dir) with fixed
#                                        ticks; frame CRCs and the frame count to LOG
#   tools/host_ref.sh record DEMO KEYS   record DEMO on episode $VOL (default 1),
#                                        level $LEVEL (default 1), skill 2, from
#                                        scripted keys (FRANK_KEYS syntax)
#
# DATA: the game data directory (default gamedata/atomic: DUKE3D.GRP), with a
# duke3d.cfg that sets 320x200 and the sound off (written if missing).
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
DATA=${DATA:-$ROOT/gamedata/atomic}
DUKE=$ROOT/third_party/jfduke3d/duke3d

build() {
    # the engine and the audio library first: the game's Makefile only builds
    # them when they are missing
    local opts="PLATFORM=DARWIN NB_SMALL=1 NETCODE=0 WITHOUT_GTK=1 USE_POLYMOST=0 USE_OPENGL=0 USE_ASM=0 RELEASE=1"
    make -C third_party/jfduke3d/jfbuild $opts -j8 libengine.a 2>&1 | grep -E " error|Error " || true
    make -C third_party/jfduke3d/jfaudiolib $opts -j8 libjfaudiolib.a 2>&1 | grep -E " error|Error " || true
    rm -f "$DUKE"
    make -C third_party/jfduke3d PLATFORM=DARWIN NB_SMALL=1 NETCODE=0 WITHOUT_GTK=1 \
        USE_POLYMOST=0 USE_OPENGL=0 USE_ASM=0 -j8 duke3d 2>&1 | grep -E " error|Error " || true
    test -x "$DUKE"
}

config() {
    [ -f "$DATA/duke3d.cfg" ] || printf '[Screen Setup]\nScreenMode = 0\nScreenWidth = 320\nScreenHeight = 200\nScreenBPP = 8\n\n[Sound Setup]\nFXDevice = -1\nMusicDevice = -1\n' > "$DATA/duke3d.cfg"
}

case "${1:-}" in
build)
    build
    ;;
demo)
    demo=$2; log=${3:-$ROOT/build/host_${demo%.dmo}.log}
    mkdir -p "$(dirname "$log")"; config
    (cd "$DATA" && FRANK_HEADLESS=1 FRANK_TICKS=4 FRANK_CRC=1 FRANK_DEMO_ONCE=1 FRANK_QUIT_AT=100000 \
        "$DUKE" -nosetup "-d$demo" > "$log" 2>&1) || true
    grep "^demo" "$log" || { echo "no demo result, see $log"; exit 1; }
    ;;
record)
    # the game always records to demo1.dmo; renamed to DEMO afterwards
    demo=$2; keys=$3; config
    last=$(echo "$keys" | tr ',' '\n' | cut -d: -f1 | sort -n | tail -1)
    rm -f "$DATA/demo1.dmo"
    (cd "$DATA" && FRANK_HEADLESS=1 FRANK_TICKS=4 FRANK_QUIT_AT=$((last + 100)) FRANK_KEYS="$keys" \
        "$DUKE" -nosetup -v${VOL:-1} -l${LEVEL:-1} -s2 -r > /dev/null 2>&1) || true
    mv "$DATA/demo1.dmo" "$DATA/$demo"
    ls -l "$DATA/$demo"
    ;;
*)
    sed -n 2,14p "$0"; exit 1
    ;;
esac
