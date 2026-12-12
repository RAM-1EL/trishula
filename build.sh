#!/bin/bash
# Builds aw360.nro (Switch 2, kaiHEN). nand-guard and the cntvct_el0 check run on the ELF
# before elf2nro.   ./build.sh [base|trace]
#   (default) game code from generated/nonvol: ctr/xer/reserved/cr and r14-r31/f14-f31 kept in
#             C++ locals, in build-nonvol/. Episode 1 at 27-30 fps (2026-12-11).
#   base      generated/default, the same without r14-r31: HANGS AT BOOT every time (main thread
#             polls a state nobody sets), cause not found yet. Kept to investigate. In build/.
#   trace     REX_VIEW_TRACE build of the default code, in build-trace/.
#   plain     the default code with heap accesses outside loops made plain, not volatile
#             (tools/plain-heap.py writes generated/plain from generated/nonvol), in build-plain/.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")" && pwd)
B=$ROOT/build-nonvol; OPT=OFF; GEN=nonvol
if [ "${1:-}" = base ]; then B=$ROOT/build; GEN=default; fi
if [ "${1:-}" = trace ]; then B=$ROOT/build-trace; OPT=ON; GEN=default; fi
if [ "${1:-}" = plain ]; then
    B=$ROOT/build-plain; GEN=plain
    python3 -I "$ROOT/tools/plain-heap.py" "$ROOT/../_etude/aw360/generated/nonvol" \
        "$ROOT/../_etude/aw360/generated/plain"
fi
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH=$DEVKITPRO/tools/bin:$DEVKITPRO/devkitA64/bin:$PATH

[ -f "$B/build.ninja" ] || cmake -S "$ROOT" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/libounce/cmake/Switch2.cmake" -DAW360_VIEW_TRACE=$OPT -DAW360_GEN=$GEN
ninja -C "$B" -k 0 -j"${JOBS:-12}" aw360

"$ROOT/../tools/nand-guard.sh" "$B/aw360.elf"
if aarch64-none-elf-objdump -d "$B/aw360.elf" | grep -qP '\tmrs\t.*cntvct_el0'; then
    echo "build.sh: cntvct_el0 read in aw360.elf: kaiHEN kills the process on it" >&2
    exit 1
fi
# Trishula: the name in hbmenu; assets/icon.jpg (tools/make-icon.py) its icon.
nacptool --create "Trishula: Asura's Wrath (360)" "RAMIEL" "0.9.0" "$B/aw360.nacp"
elf2nro "$B/aw360.elf" "$B/aw360.nro" --nacp="$B/aw360.nacp" --icon="$ROOT/assets/icon.jpg"
ls -la "$B/aw360.nro"
