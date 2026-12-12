#!/bin/bash
# Saves the port's changes outside this repo into patches/ (commit them with the rest):
#   rexglue-switch.patch  _etude/aw360/thirdparty/rexglue (staged and unstaged, vs its HEAD)
#   aw360-app.patch       _etude/aw360/src (mantra renderer, game fixes), vs its HEAD
# Replay: git -C <rexglue> apply patches/rexglue-switch.patch, git -C <aw360> apply ...
set -e
here="$(cd "$(dirname "$0")/.." && pwd)"
aw="$here/../_etude/aw360"
git -C "$aw/thirdparty/rexglue" diff HEAD > "$here/patches/rexglue-switch.patch"
git -C "$aw" diff HEAD -- src > "$here/patches/aw360-app.patch"
wc -l "$here"/patches/*.patch
