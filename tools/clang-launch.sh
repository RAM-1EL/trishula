#!/bin/bash
# CXX_COMPILER_LAUNCHER for the game's generated code: runs the GCC command line through
# clang++ (XenonRecomp/ReXGlue's generated code is written for Clang's code generation).
# Same headers (devkitA64's libstdc++ and newlib), same ABI; links with GCC's ld as usual.
# thread_local (spdlog's, inlined into every game file) goes through libgcc's emutls, as
# clang has no -mtp=soft (libounce's __aarch64_read_tp) on AArch64.
set -e
G=${DEVKITPRO:-/opt/devkitpro}/devkitA64
V=16.1.0
CLANG=${AW360_CLANG:-clang++-20}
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
