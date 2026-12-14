#!/bin/bash
# Prepares the sources Trishula builds from (once, or after an upstream update):
#   1. asuras-wrath-recomp (PauloUbirajara) at the commit our patches are made for, with
#      its submodules (ReXGlue and its third-party code);
#   2. our patches (patches/): ReXGlue's Switch platform, the mantra renderer's changes;
#   3. ReXGlue's codegen tool (built for this Linux machine) and the game code generated
#      from YOUR default.xex (patches/asurawrath_manifest_diet.toml), then direct calls
#      (tools/direct_calls.py) and the AArch64 vector and trap rewrites (tools/vmx_post.py).
#
#   GAME_DIR=/path/to/extracted/game ./setup.sh
#
# GAME_DIR is your own extracted copy of the game (the folder with default.xex). Nothing of
# the game is downloaded or stored here: the generated code is made from your file.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")" && pwd)
UP=$ROOT/upstream/asuras-wrath-recomp
AW_URL=https://github.com/PauloUbirajara/asuras-wrath-recomp.git
AW_COMMIT=9c46c3f4c1e71c364358e04d597a41a597c1b381

: "${GAME_DIR:?set GAME_DIR to your extracted game folder (the one with default.xex)}"
[ -f "$GAME_DIR/default.xex" ] || { echo "setup.sh: no default.xex in $GAME_DIR" >&2; exit 1; }

if [ ! -d "$UP/.git" ]; then
  git clone "$AW_URL" "$UP"
fi
git -C "$UP" checkout -q "$AW_COMMIT"
git -C "$UP" submodule update --init --recursive

# Our changes, on a clean tree (a second run starts over from the pinned commits).
git -C "$UP/thirdparty/rexglue" reset -q --hard
git -C "$UP/thirdparty/rexglue" clean -qfd
git -C "$UP" checkout -q -- src
git -C "$UP/thirdparty/rexglue" apply --index "$ROOT/patches/rexglue-switch.patch"
git -C "$UP" apply "$ROOT/patches/aw360-app.patch"
cp "$ROOT"/patches/asurawrath_manifest_*.toml "$UP/"
ln -sfn "$(cd "$GAME_DIR" && pwd)" "$UP/extracted"

# The codegen tool (host build of ReXGlue), then the game code (generated/diet). Its preset
# asks for clang/clang++ by those names: CC/CXX if set, else them, else the newest clang-N.
find_clang() {  # find_clang clang|clang++
  if command -v "$1" > /dev/null; then echo "$1"; return; fi
  compgen -c "$1-" | awk -v p="$1-" 'index($0, p) == 1 && substr($0, length(p) + 1) ~ /^[0-9]+$/' |
    sort -t- -k2 -n | tail -1
}
CC=${CC:-$(find_clang clang)}
CXX=${CXX:-$(find_clang clang++)}
[ -n "$CC" ] && [ -n "$CXX" ] || { echo "setup.sh: clang not found (set CC and CXX)" >&2; exit 1; }
cd "$UP/thirdparty/rexglue"
cmake --preset linux-amd64 -DCMAKE_C_COMPILER="$CC" -DCMAKE_CXX_COMPILER="$CXX"
cmake --build --preset linux-amd64-release --target rexglue
cd "$UP"
TOOL=thirdparty/rexglue/out/linux-amd64/Release/rexglue  # the preset is multi-config
[ -x "$TOOL" ] || TOOL=thirdparty/rexglue/out/linux-amd64/rexglue
"$TOOL" codegen asurawrath_manifest_diet.toml
# Calls to functions no hook replaces go straight to __imp__sub_X (inlinable).
python3 -I "$ROOT/tools/direct_calls.py" generated/diet "$ROOT/src" "$ROOT/include" src \
    thirdparty/rexglue/src thirdparty/rexglue/include --hooked-out generated/diet/hooked.txt
# Guest vector byte reversals and mask-table shuffles as NEON, ppc_trap cold.
python3 -I "$ROOT/tools/vmx_post.py" --gen generated/diet
echo "setup.sh: done. Now ./build.sh"
