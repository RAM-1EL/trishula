#!/bin/bash
# Builds Trishula (build-nonvol/aw360.nro) for the Switch 2 under kaiHEN. nand-guard and the
# cntvct_el0 check run on the ELF before elf2nro. Run ./setup.sh once first.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")" && pwd)
# AW360_GEN=<dir> builds generated/<dir> (an A/B codegen variant) in build-<dir>.
GEN=${AW360_GEN:-nonvol}
B=$ROOT/build-$GEN
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH=$DEVKITPRO/tools/bin:$DEVKITPRO/devkitA64/bin:$PATH

[ -f "$B/build.ninja" ] || cmake -S "$ROOT" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/libounce/cmake/Switch2.cmake" -DAW360_GEN="$GEN"
ninja -C "$B" -k 0 -j"${JOBS:-12}" aw360

"$ROOT/tools/nand-guard.sh" "$B/aw360.elf"
if aarch64-none-elf-objdump -d "$B/aw360.elf" | grep -qP '\tmrs\t.*cntvct_el0'; then
    echo "build.sh: cntvct_el0 read in aw360.elf: kaiHEN kills the process on it" >&2
    exit 1
fi
# Trishula: the name in hbmenu; assets/icon.jpg (tools/make-icon.py) its icon.
nacptool --create "Trishula: Asura's Wrath (360)" "RAMIEL" "1.1.0" "$B/aw360.nacp"
# nacptool fills languages 0-11 only: copy them into 12-15 (Korean, Chinese, Brazilian
# Portuguese), else a console set to one of those shows "Unknown author".
python3 -I -c '
import sys
p = sys.argv[1]; d = bytearray(open(p, "rb").read())
for i in range(12, 16): d[i * 0x300:(i + 1) * 0x300] = d[0:0x300]
open(p, "wb").write(d)' "$B/aw360.nacp"
elf2nro "$B/aw360.elf" "$B/aw360.nro" --nacp="$B/aw360.nacp" --icon="$ROOT/assets/icon.jpg"
ls -la "$B/aw360.nro"
