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
#   CHANGES="..." (environment): the release's changes, a Markdown list for its notes
#   --publish  also tag vVERSION, push the tag and create a GitHub release
#              with the UF2s (gh CLI); without it the files stay in release/
#
# Output: release/<board>_frank-duke3d_<output>_<MHz>_A_BB.uf2, every
# variant of tools/release_matrix.sh (frank-idtech1's boards and outputs:
# M1 M2 NA NB FZ FN Z0 PC TW AF OL on HDMI and DVI, VGA on M1/M2/PC, composite on
# M2; overclocked and not). All on frank-sdk, the USB port a
# keyboard/mouse/gamepad host. The M2 builds (HDMI, VGA, composite) run on
# hardware; the others are built, not run.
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

# Build matrix: tools/release_matrix.sh
source "$SCRIPT_DIR/tools/release_matrix.sh"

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
echo -e "Variants:     ${CYAN}${#DUKE_CONFIGS[@]}${NC} (tools/release_matrix.sh)"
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
rm -rf "$RELEASE_DIR"
mkdir -p "$RELEASE_DIR"

SUCCEEDED=()
FAILED=()
for CONFIG in "${DUKE_CONFIGS[@]}"; do
    read -r BOARD OUT OC BE <<< "$CONFIG"
    CLK=(-DDUKE_OVERCLOCK="$OC")
    [[ "$OC" =~ ^[0-9]+$ ]] && CLK=(-DDUKE_MHZ="$OC")
    ARGS=(-DFRANK_VIDEO_OUT="$OUT" "${CLK[@]}")
    [[ "$OUT" == dvi ]] && ARGS=(-DFRANK_VIDEO_OUT=hdmi -DFRANK_HDMI_BACKEND=murm "${CLK[@]}")
    [[ -n "$BE" ]] && ARGS+=(-DFRANK_VGA_BACKEND="$BE")
    echo ""
    echo -e "${CYAN}Building: $CONFIG${NC}"
    # build.sh: a fresh configure in its own directory per variant
    R=$(./build.sh "$BOARD" "${ARGS[@]}" 2>&1 | tail -1)
    UF2=${R%%:*}
    if [[ "$R" == *.uf2:* && -f "$UF2" ]]; then
        OUTPUT_NAME="$(basename "${UF2%.uf2}")_${VERSION}.uf2"
        cp "$UF2" "$RELEASE_DIR/$OUTPUT_NAME"
        echo -e "  ${GREEN}ok${NC} -> release/$OUTPUT_NAME"
        SUCCEEDED+=("$OUTPUT_NAME")
    else
        echo -e "  ${RED}failed${NC}: $R"
        FAILED+=("$CONFIG")
    fi
done

echo ""
for FNAME in "${SUCCEEDED[@]}"; do
    ls -la "$RELEASE_DIR/$FNAME" | awk '{printf "  %-60s (%s bytes)\n", $9, $5}'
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
Duke Nukem 3D (3D Realms, 1996), and NAM on its engine, on one RP2350 with 8 MB of PSRAM: HDMI, VGA or composite video, sound on HDMI or the board's DAC, OPL music, USB keyboard, mouse and gamepad, the F12 settings in the game's own look. Built on [frank-sdk](https://github.com/rh1tech/frank-sdk).

${CHANGES:+
**Changes**

${CHANGES}
}
**Firmware**

\`<board>_frank-duke3d_<output>_<MHz>_${VERSION}.uf2\`: the output is \`hdmi\`, \`dvi\` (plain DVI on PIO for older DVI monitors; the sound on the board's DAC), \`vga\` (HSTX), \`vgapio\` (VGA on PIO) or \`composite\`; 504 MHz is overclocked, 378 (or 252) is not; the UKTailwind (\`tw\`) runs 378 at most; its \`dvi\` comes at 378 and at 252, the Waveshare Z0's at 504, 378 and 252.

| Board | |
|---|---|
| \`m2\` | Murmulator 2.0 / FRANK M2 (HDMI, VGA, composite) |
| \`m1\` | Murmulator 1.x + Pico 2 (HDMI, VGA) |
| \`na\`, \`nb\` | FRANK Next rev A, rev B (the master chip) |
| \`fz\` | FRANK Z0 |
| \`fn\` | FRANK Nano |
| \`z0\` | Waveshare RP2350-PiZero |
| \`pc\` | Olimex PICO-PC + Pico 2 with PSRAM (HDMI, VGA) |
| \`tw\` | UKTailwind Pico Computer 3 |
| \`af\` | Adafruit Fruit Jam |
| \`ol\` | Olimex RP2350pc |

Every board needs 8 MB of PSRAM. The M2 builds (HDMI, VGA, composite) are tested on hardware; the others are built, not run yet.

**Install**

1. Hold BOOTSEL, plug the board in and copy the firmware for your board and output to the RP2350 drive (or \`picotool load -f FILE.uf2\`).
2. Copy DUKE3D.GRP (Atomic Edition 1.4/1.5, registered 1.3d or shareware) to \`/duke3d\` on the SD card (FAT32 or exFAT); DUKE.RTS is optional. For NAM, NAM.GRP and GAME.CON (NAM.RTS optional) go to \`/nam\`; with both games on the card the boot screen asks which one to start.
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
