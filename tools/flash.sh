#!/bin/bash
# frank-duke3d — flash a firmware with picotool, with nobody at the
# board (frank-ecat's and frank-carmageddon's flash.sh): the running firmware
# is sent "~BOOT~" (frank-sdk's console protocol) on the debug probe's UART
# (bench.conf MASTER_PROBE) and on the board's own CDC ports (a
# -DFRANK_CONSOLE=usb build) and reboots into BOOTSEL; then the image is
# loaded, verified and started. A board already in BOOTSEL is flashed at
# once. Over SWD (a wedged board): tools/flash_swd.sh.
#
# Usage: tools/flash.sh [build dir]   (default build/m2-uart: ./build.sh M2 -DFRANK_CONSOLE=uart)
# Environment: CONSOLE=/dev/cu.usbmodemXXXX (default: the probe's UART and
# the board's CDC ports)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-2.0-or-later

set -u
cd "$(dirname "$0")/.."
TARGET=frank-duke3d
DIR=${1:-${BUILD_DIR:-build/m2-uart}}
UF2=$(ls "$DIR"/*_${TARGET}_*.uf2 2>/dev/null | head -1)
[ -f "$UF2" ] || { echo "no $DIR/<board>_${TARGET}_<output>_<MHz>.uf2: run ./build.sh" >&2; exit 1; }
source "$(dirname "$0")/bench.conf"

# "info" fails on a half-written image too, so the device answering is what counts
in_bootsel() { ! timeout 5 picotool info 2>&1 | grep -q "No accessible RP"; }

if ! in_bootsel; then
    # the board's CDC ports, and the UART of its debug probe (pid 000C)
    ports=${CONSOLE:-$(python3 -c "import serial.tools.list_ports as l; print(' '.join(p.device for p in l.comports() if p.vid == 0x2E8A and (p.pid != 0x000C or p.serial_number == '$MASTER_PROBE')))")}
    for port in $ports; do
        [ -e "$port" ] || continue
        timeout 3 python3 -c "import serial,time,sys; s=serial.Serial(sys.argv[1],115200,timeout=0.2); s.write(b'~BOOT~'); s.flush(); time.sleep(1.0)" "$port" 2>/dev/null
    done
    echo "waiting for BOOTSEL..."
    for _ in $(seq 1 60); do in_bootsel && break; sleep 2; done
fi
in_bootsel || { echo "the board is not in BOOTSEL" >&2; exit 1; }
# Load and verify, then a separate reboot: "load -x" restarts the chip in a
# way that, on FRANK Next, sometimes faults in the SDK's clock setup at boot
# (runtime_init_clocks); "picotool reboot" does not.
timeout 240 picotool load -v "$UF2" 2>&1 | tr '\r' '\n' | grep -v "^Loading\|^Verifying\|^$" | tail -3
# start it: picotool's reboot; SWD_RESET=1: a reset over SWD through the
# master's Debug Probe instead (a cold start: FRANK Next's boot after a warm
# restart from BOOTSEL faulted now and then before frank-sdk, DEV.md)
PROBE=${PROBE:-$MASTER_PROBE}
if [ "${SWD_RESET:-0}" = 1 ] && timeout 20 openocd -f interface/cmsis-dap.cfg -c "adapter serial $PROBE" -c "adapter speed 1000" \
        -f target/rp2350.cfg -c init -c "reset run" -c exit >/dev/null 2>&1; then
    echo "started (SWD reset)"
else
    picotool reboot 2>&1 | tail -1
fi
