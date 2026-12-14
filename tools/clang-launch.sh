#!/bin/bash
# CXX_COMPILER_LAUNCHER for the game's generated code: runs the GCC command line through
# clang++ (XenonRecomp/ReXGlue's generated code is written for Clang's code generation).
# Same headers (devkitA64's libstdc++ and newlib), same ABI; links with GCC's ld as usual.
# thread_local (spdlog's, inlined into every game file) goes through libgcc's emutls, as
# clang has no -mtp=soft (libounce's __aarch64_read_tp) on AArch64.
set -e
G=${DEVKITPRO:-/opt/devkitpro}/devkitA64
# devkitA64's libstdc++ version (its include/c++/<V>), and clang++ or the newest clang++-N.
V=$(ls "$G/aarch64-none-elf/include/c++" | sort -V | tail -1)
if [ -z "${AW360_CLANG:-}" ]; then
  if command -v clang++ > /dev/null; then AW360_CLANG=clang++
  else AW360_CLANG=$(compgen -c clang++- | awk 'index($0, "clang++-") == 1 && substr($0, 9) ~ /^[0-9]+$/' |
                     sort -t- -k2 -n | tail -1)
  fi
fi
CLANG=$AW360_CLANG
# --gold-plugin: the LLVMgold.so of that clang (ThinLTO through GNU ld, CMakeLists.txt).
if [ "${1:-}" = "--gold-plugin" ]; then
  echo "$(dirname "$(readlink -f "$(command -v "$CLANG")")")/../lib/LLVMgold.so"
  exit 0
fi
shift  # the GCC compiler path
args=()
for a in "$@"; do
  case "$a" in
    -mtp=soft|-ftls-model=local-exec) ;;  # GCC-only TLS model flags
    *) args+=("$a") ;;
  esac
done
exec "$CLANG" --target=aarch64-none-elf -femulated-tls -nostdinc++ \
  -isystem "$G/aarch64-none-elf/include/c++/$V" \
  -isystem "$G/aarch64-none-elf/include/c++/$V/aarch64-none-elf" \
  -isystem "$G/aarch64-none-elf/include/c++/$V/backward" \
  -isystem "$G/aarch64-none-elf/include" \
  -Wno-unknown-warning-option -Wno-unused-command-line-argument \
  "${args[@]}"
