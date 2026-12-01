#!/bin/bash
#
# frank-duke3d — Duke Nukem 3D for RP2350
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# https://github.com/rh1tech/frank-duke3d
# SPDX-License-Identifier: GPL-2.0-or-later
#
# release.sh — build the release firmware.
#
# Usage: ./release.sh [VERSION] [--publish]
#   VERSION    e.g. "1.00"; asked for when omitted (default: the next minor)
#   --publish  also tag vVERSION, push the tag and create a GitHub release
#              with the UF2s (gh CLI); without it the files stay in release/
#
# Output: release/m2_frank-duke3d_A_BB.uf2  (Murmulator / FRANK M2)
#         release/na_frank-duke3d_A_BB.uf2  (FRANK Next rev A, the master chip)
#         release/nb_frank-duke3d_A_BB.uf2  (FRANK Next rev B, the master chip)
#         release/c2_frank-duke3d_A_BB.uf2  (FRANK Core 2, the master chip)
# All on frank-sdk (the board's clocks and PSRAM timing from its boards/*.yaml),
# the USB port a keyboard/mouse/gamepad host, the console on the UART.
# The M2 build runs on hardware; NA, NB and C2 are built, not run.
# No game data is included: the player copies DUKE3D.GRP (Atomic Edition,
# registered or shareware) to /duke3d on the SD card.
#

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
NC='\033[0m'

# Build matrix: "FRANK_BOARD:prefix"
BUILD_MATRIX=(
    "M2:m2_"
    "NA:na_"
    "NB:nb_"
    "C2:c2_"
)

PUBLISH=0
ARGS=()
for a in "$@"; do
    case "$a" in
        --publish) PUBLISH=1 ;;
        *) ARGS+=("$a") ;;
    esac
done

if [ -z "$PICO_SDK_PATH" ] || [ ! -f "$PICO_SDK_PATH/pico_sdk_init.cmake" ]; then
    export PICO_SDK_PATH="$HOME/pico/pico-sdk"
fi

VERSION_FILE="version.txt"
if [[ -f "$VERSION_FILE" ]]; then
    read -r LAST_MAJOR LAST_MINOR < "$VERSION_FILE"
else
    LAST_MAJOR=1
    LAST_MINOR=0
fi
NEXT_MINOR=$((LAST_MINOR + 1))
NEXT_MAJOR=$LAST_MAJOR
if [[ $NEXT_MINOR -ge 100 ]]; then
    NEXT_MAJOR=$((NEXT_MAJOR + 1))
    NEXT_MINOR=0
fi

echo ""
echo -e "${CYAN}frank-duke3d release builder${NC}"
echo -e "Last version: ${YELLOW}${LAST_MAJOR}.$(printf '%02d' $LAST_MINOR)${NC}"
echo -e "Variants:     ${CYAN}${#BUILD_MATRIX[@]}${NC} (M2, Next rev A and B, Core 2)"
echo ""

DEFAULT_VERSION="${NEXT_MAJOR}.$(printf '%02d' $NEXT_MINOR)"
if [[ ${#ARGS[@]} -gt 0 ]]; then
    INPUT_VERSION="${ARGS[0]}"
    echo -e "Version (from command line): ${CYAN}${INPUT_VERSION}${NC}"
else
    read -p "Enter version [default: $DEFAULT_VERSION]: " INPUT_VERSION
    INPUT_VERSION=${INPUT_VERSION:-$DEFAULT_VERSION}
fi

if [[ "$INPUT_VERSION" == *"."* ]]; then
    MAJOR="${INPUT_VERSION%%.*}"
    MINOR="${INPUT_VERSION##*.}"
else
    read -r MAJOR MINOR <<< "$INPUT_VERSION"
fi
MINOR=$((10#$MINOR))
MAJOR=$((10#$MAJOR))
if [[ $MAJOR -lt 0 || $MINOR -lt 0 || $MINOR -ge 100 ]]; then
    echo -e "${RED}Error: bad version ${INPUT_VERSION}${NC}"
    exit 1
fi

VERSION="${MAJOR}_$(printf '%02d' $MINOR)"
VERSION_DOT="${MAJOR}.$(printf '%02d' $MINOR)"
echo -e "${GREEN}Building release version: ${VERSION_DOT}${NC}"
echo "$MAJOR $MINOR" > "$VERSION_FILE"

RELEASE_DIR="$SCRIPT_DIR/release"
mkdir -p "$RELEASE_DIR"
BUILD_DIR="$SCRIPT_DIR/build/release"

SUCCEEDED=()
FAILED=()
for ENTRY in "${BUILD_MATRIX[@]}"; do
    IFS=':' read -r BOARD PREFIX <<< "$ENTRY"
    OUTPUT_NAME="${PREFIX}frank-duke3d_${VERSION}.uf2"
    echo ""
    echo -e "${CYAN}Building: $OUTPUT_NAME${NC}"
    rm -rf "$BUILD_DIR"
    mkdir -p "$BUILD_DIR"
    B=$(echo "$BOARD" | tr A-Z a-z)
    if cmake -S . -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DFRANK_BOARD="$BOARD" > "$BUILD_DIR/../release-cmake.log" 2>&1 &&
       cmake --build "$BUILD_DIR" > "$BUILD_DIR/../release-build.log" 2>&1 &&
       [[ -f "$BUILD_DIR/${B}_frank-duke3d.uf2" ]]; then
        cp "$BUILD_DIR/${B}_frank-duke3d.uf2" "$RELEASE_DIR/$OUTPUT_NAME"
        echo -e "  ${GREEN}ok${NC} -> release/$OUTPUT_NAME"
        SUCCEEDED+=("$OUTPUT_NAME")
    else
        echo -e "  ${RED}failed${NC} (see build/release-*.log)"
        FAILED+=("$BOARD")
    fi
done
[[ ${#FAILED[@]} -eq 0 ]] && rm -rf "$BUILD_DIR"

echo ""
for FNAME in "${SUCCEEDED[@]}"; do
    ls -la "$RELEASE_DIR/$FNAME" | awk '{printf "  %-40s (%s bytes)\n", $9, $5}'
done
echo -e "Version: ${CYAN}${VERSION_DOT}${NC}"
if [[ ${#FAILED[@]} -gt 0 ]]; then
    echo -e "${RED}${#FAILED[@]} variant(s) failed${NC}"
    exit 1
fi

if [[ $PUBLISH -eq 1 ]]; then
    TAG="v${VERSION_DOT}"
    NOTES="$RELEASE_DIR/notes_${VERSION}.md"
    cat > "$NOTES" <<NOTES_EOF
Duke Nukem 3D (3D Realms, 1996) on one RP2350 with 8 MB of PSRAM: HDMI video, sound on HDMI or the board's DAC, OPL music, USB keyboard, mouse and gamepad, the F12 settings in the game's own look. Built on [frank-sdk](https://github.com/rh1tech/frank-sdk).

**Firmware**

| File | Board |
|---|---|
| \`${SUCCEEDED[0]}\` | Murmulator / FRANK M2 |
| \`${SUCCEEDED[1]}\` | FRANK Next rev A, the master chip |
| \`${SUCCEEDED[2]}\` | FRANK Next rev B, the master chip |
| \`${SUCCEEDED[3]}\` | FRANK Core 2, the master chip |

The M2 build is tested on hardware; the FRANK Next and Core 2 builds are not run yet.

**Install**

1. Hold BOOTSEL, plug the board in and copy its firmware to the RP2350 drive (or \`picotool load -f FILE.uf2\`).
2. Copy DUKE3D.GRP (Atomic Edition 1.4/1.5, registered 1.3d or shareware) to \`/duke3d\` on the SD card (FAT32 or exFAT); DUKE.RTS is optional.
3. Start the board. F12 (or a gamepad's Select+Start) opens the settings.

No game data is included.
NOTES_EOF
    git add "$VERSION_FILE"
    git commit -m "Release ${VERSION_DOT}" -- "$VERSION_FILE" || true
    git tag -a "$TAG" -m "frank-duke3d ${VERSION_DOT}"
    git push origin HEAD "$TAG"
    gh release create "$TAG" "${SUCCEEDED[@]/#/$RELEASE_DIR/}" --title "frank-duke3d ${VERSION_DOT}" --notes-file "$NOTES"
    echo -e "${GREEN}Published ${TAG}${NC}"
fi
