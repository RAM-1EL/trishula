#!/bin/bash
# Packs a release: dist/Trishula-<version>.zip, laid out as the SD card's root.
#   switch/Trishula.nro           the homebrew (kaiHEN's hbmenu shows the file name)
#   aw360/game/, aw360/cache/     empty, with a note on what goes there (the user's own files)
#   aw360/env.txt.example         the options, commented
#   README.txt, INSTALL.md, options.md, RELEASE-NOTES.md, LICENSE.txt,
#   THIRD-PARTY-NOTICES.md
# No game content, shader cache or DLC: each user supplies their own.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VERSION=$(grep -oP 'nacptool --create "[^"]*" "[^"]*" "\K[^"]+' "$ROOT/build.sh")
NRO=$ROOT/build-${AW360_GEN:-diet}/aw360.nro
[ -f "$NRO" ] || { echo "make-release.sh: build first (./build.sh)" >&2; exit 1; }
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/switch" "$STAGE/aw360/game" "$STAGE/aw360/cache"
cp "$NRO" "$STAGE/switch/Trishula.nro"
cat > "$STAGE/aw360/game/PUT-YOUR-GAME-HERE.txt" <<'EOF'
Copy your own extracted Asura's Wrath (Xbox 360) here: default.xex, BCGame/, ...
EOF
cat > "$STAGE/aw360/cache/PUT-YOUR-SHADER-CACHE-HERE.txt" <<'EOF'
Copy mantra_shaders.mshc here: the shader cache built from your game by the PC port
(asuras-wrath-recomp's launcher, Game data > Shaders). With DLC, build it after installing them.
EOF
cat > "$STAGE/aw360/env.txt.example" <<'EOF'
# Trishula options: rename this file env.txt to use it. One NAME=value per line.
# Frame-rate limit: 30 (the game's own, default), 60, or 0 (none).
#AW360_FPS=60
# Started on the dock: 900p shown at 1080p; handheld: 720p. Picked at launch only:
# restart the game after docking or undocking (900p in handheld mode is slow). AW360_DOCK_1080=0 keeps 720p on the dock.
#AW360_DOCK_1080=0
# 3D rendering height, forced: 720, 900 or 1080 (with AW360_WINDOW=1080; 1080 drops frames in heavy scenes).
#MANTRA_RENDER_SCALE=1080
#AW360_WINDOW=1080
# MB of game files kept in memory (default 192, 0 = off).
#AW360_READ_CACHE_MB=192
EOF
cp "$ROOT/LICENSE" "$STAGE/LICENSE.txt"
cp "$ROOT/docs/THIRD-PARTY-NOTICES.md" "$ROOT/docs/RELEASE-NOTES.md" "$STAGE/"
cp "$ROOT/docs/INSTALL.md" "$ROOT/docs/options.md" "$STAGE/"
cat > "$STAGE/README.txt" <<EOF
Trishula $VERSION - Asura's Wrath (Xbox 360) on the Nintendo Switch 2 (kaiHEN)

No game content is included: you need your own copy of the game.

EXPERIMENTAL SOFTWARE, USE IT AT YOUR OWN RISK. Running homebrew on the Switch 2 through
kaiHEN is unofficial and carries risks, up to bricking the console. Trishula writes only to
the SD card, never to the console's storage, but it comes with no warranty of any kind.

Performance: 30 fps, meant to hold steady; 720p in handheld mode, 900p (shown at 1080p) when started on the
dock. Occasional drops and short freezes come from the game's own engine and happen on the
Xbox 360 and the PS3 too. 30 fps is the limit of this port. L3 + R3 shows a frame counter.

IMPORTANT, RESOLUTION: it is chosen once, when the game starts, from where the console is.
Started in handheld mode: 720p. Started on the dock: 900p. It does NOT change if you dock or
undock while playing: started on the dock and then taken off it, the game keeps rendering at
900p in handheld mode and slows down a lot. Quit and restart the game after docking or
undocking. The frame counter (L3 + R3) shows the resolution in use (720P or 900P).

Full install guide: INSTALL.md (in this zip). The short version:

You need: a Switch 2 running kaiHEN and hbmenu, about 7 GB free on the SD card (12 GB with the DLC), your own
Asura's Wrath (Xbox 360) disc image or extracted game, and a PC with the PC port,
asuras-wrath-recomp (github.com/PauloUbirajara/asuras-wrath-recomp).

1. On the PC, in the PC port's launcher:
   - drop your .iso on its window and click Extract (skip if already extracted);
   - optional: install your DLC in Game data > DLC;
   - build the shader cache in Game data > Shaders (after the DLC, if any).
   Its files are in its Files folder: Documents\asura_wrath_recomp\ on Windows,
   ~/.local/share/asura_wrath_recomp/ on Linux.

2. Copy the switch and aw360 folders of this zip to the root of the SD card, then copy:
   - the extracted game (default.xex, BCGame/, ...)      -> sdmc:/aw360/game/
   - cache/mantra_shaders.mshc from the Files folder     -> sdmc:/aw360/cache/
   - optional, DLC: the 0000000000000000 folder from
     the Files folder                                    -> sdmc:/aw360/user/

3. Start "Trishula" from hbmenu. Quit: hold ZL + ZR + Minus.

Saves: sdmc:/aw360/user/. Options: sdmc:/aw360/env.txt (see env.txt.example).
Trishula writes only under sdmc:/aw360/, never to the console's storage.

Asura's Wrath is (c) CAPCOM. Trishula is a fan project, not affiliated with or endorsed by
CAPCOM or Nintendo. Port by RAMIEL. Code: MIT (LICENSE.txt); third-party code:
THIRD-PARTY-NOTICES.md.
EOF
mkdir -p "$ROOT/dist"
OUT=$ROOT/dist/Trishula-$VERSION.zip
rm -f "$OUT"
(cd "$STAGE" && zip -qr "$OUT" .)
unzip -l "$OUT"
