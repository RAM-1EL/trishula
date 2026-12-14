#!/bin/bash
# Builds Trishula (build-diet/aw360.nro) for the Switch 2 under kaiHEN. nand-guard and the
# cntvct_el0 check run on the ELF before elf2nro. Run ./setup.sh once first.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")" && pwd)
# AW360_GEN=<dir> builds generated/<dir> in build-<dir>: diet (default), dietb, nonvol (1.1.0).
GEN=${AW360_GEN:-diet}
B=$ROOT/build-$GEN
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH=$DEVKITPRO/tools/bin:$DEVKITPRO/devkitA64/bin:$PATH

[ -f "$B/build.ninja" ] || cmake -S "$ROOT" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/libounce/cmake/Switch2.cmake" -DAW360_GEN="$GEN"
ninja -C "$B" -k 0 -j"${JOBS:-12}" aw360

"$ROOT/tools/nand-guard.sh" "$B/aw360.elf"
DIS=$(aarch64-none-elf-objdump -d --no-show-raw-insn "$B/aw360.elf" | grep -P '\t(mrs|msr)\t' || true)
if grep -q 'cntvct_el0' <<< "$DIS"; then
    echo "build.sh: cntvct_el0 read in aw360.elf: kaiHEN kills the process on it" >&2
    exit 1
fi
# Native TLS: the thread pointer is not in tpidr_el0 here (-mtp=soft, emulated TLS in the game
# code); an LTO link without -emulated-tls would put such reads in.
if grep -qP '\ttpidr_el0$|, *tpidr_el0$' <<< "$DIS"; then
    echo "build.sh: tpidr_el0 access in aw360.elf (native TLS)" >&2
    exit 1
fi
# The start-up code must stay at the start of .text (hot_functions.ld puts sections first).
if [ "$(aarch64-none-elf-nm "$B/aw360.elf" | awk '$3 == "_start" {print $1}')" != "0000000000000000" ]; then
    echo "build.sh: _start is not at address 0" >&2
    exit 1
fi
# A hook is a strong sub_X in the app; tools/direct_calls.py must have known it, else some
# generated calls go straight to __imp__sub_X and skip the hook.
UP=${AW360_UPSTREAM:-$ROOT/upstream/asuras-wrath-recomp}
[ -d "$UP" ] || UP=$ROOT/../_etude/aw360
HOOKED=$UP/generated/$GEN/hooked.txt
if [ -f "$HOOKED" ]; then
  missing=$(aarch64-none-elf-nm "$B/aw360.elf" | awk '$2 == "T" && $3 ~ /^sub_8/ {print $3}' |
            sort -u | comm -23 - <(sort -u "$HOOKED"))
  if [ -n "$missing" ]; then
    echo "build.sh: hooks unknown to tools/direct_calls.py (rerun it): $missing" >&2
    exit 1
  fi
fi
# Trishula: the name in hbmenu; assets/icon.jpg (tools/make-icon.py) its icon.
nacptool --create "Trishula: Asura's Wrath (360)" "RAMIEL" "1.2.0" "$B/aw360.nacp"
# nacptool fills languages 0-11 only: copy them into 12-15 (Korean, Chinese, Brazilian
# Portuguese), else a console set to one of those shows "Unknown author".
python3 -I -c '
import sys
p = sys.argv[1]; d = bytearray(open(p, "rb").read())
for i in range(12, 16): d[i * 0x300:(i + 1) * 0x300] = d[0:0x300]
open(p, "wb").write(d)' "$B/aw360.nacp"
elf2nro "$B/aw360.elf" "$B/aw360.nro" --nacp="$B/aw360.nacp" --icon="$ROOT/assets/icon.jpg"
ls -la "$B/aw360.nro"
