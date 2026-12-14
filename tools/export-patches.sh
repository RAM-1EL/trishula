#!/bin/bash
# Saves the port's changes to the upstream checkout into patches/ (commit them with the rest):
#   rexglue-switch.patch            thirdparty/rexglue (staged and unstaged, vs its HEAD)
#   aw360-app.patch                 src/ (mantra renderer, game fixes), vs its HEAD
#   asurawrath_manifest_nonvol.toml the codegen manifest the game code is generated from
#   asurawrath_manifest_diet*.toml  A/B variants with mgr-nx-deko's generator options
# setup.sh replays them on a fresh checkout.
set -e
here="$(cd "$(dirname "$0")/.." && pwd)"
aw="${AW360_UPSTREAM:-$here/upstream/asuras-wrath-recomp}"
[ -d "$aw" ] || aw="$here/../_etude/aw360"
git -C "$aw/thirdparty/rexglue" diff HEAD > "$here/patches/rexglue-switch.patch"
git -C "$aw" diff HEAD -- src > "$here/patches/aw360-app.patch"
cp "$aw/asurawrath_manifest_nonvol.toml" "$here/patches/"
# A/B codegen variants (AW360_GEN=<dir> ./build.sh), when present.
for v in dietb diet; do
  if [ -f "$aw/asurawrath_manifest_$v.toml" ]; then cp "$aw/asurawrath_manifest_$v.toml" "$here/patches/"; fi
done
wc -l "$here"/patches/*
