#!/bin/bash
# Packs a release: dist/Trishula-<version>.zip, laid out as the SD card's root.
#   switch/Trishula.nro           the homebrew (kaiHEN's hbmenu shows the file name)
#   aw360/game/, aw360/cache/     empty, with a note on what goes there (the user's own files)
#   aw360/env.txt.example         the options, commented
#   README.txt, LICENSE.txt, THIRD-PARTY-NOTICES.md
# No game content, shader cache or DLC: each user supplies their own.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VERSION=$(grep -oP 'nacptool --create "[^"]*" "[^"]*" "\K[^"]+' "$ROOT/build.sh")
NRO=$ROOT/build-nonvol/aw360.nro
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
# 3D rendering height: 720 (default) or 1080 (sharper, much slower; with AW360_WINDOW=1080).
#MANTRA_RENDER_SCALE=1080
#AW360_WINDOW=1080
# MB of game files kept in memory (default 192, 0 = off).
#AW360_READ_CACHE_MB=192
EOF
cp "$ROOT/LICENSE" "$STAGE/LICENSE.txt"
cp "$ROOT/docs/THIRD-PARTY-NOTICES.md" "$ROOT/docs/RELEASE-NOTES.md" "$STAGE/"
cat > "$STAGE/README.txt" <<EOF
Trishula $VERSION - Asura's Wrath (Xbox 360) on the Nintendo Switch 2 (kaiHEN)

No game content is included: you need your own copy of the game.

EXPERIMENTAL SOFTWARE, USE IT AT YOUR OWN RISK. Running homebrew on the Switch 2 through
kaiHEN is unofficial and carries risks, up to bricking the console. Trishula writes only to
the SD card, never to the console's storage, but it comes with no warranty of any kind.

Performance: 720p at 30 fps, meant to hold steady. Occasional drops and short freezes come
from the game's own engine and happen on the Xbox 360 and the PS3 too. 720p/30 is the limit
of this port: image quality and frame rate cannot be raised.

1. Copy everything in this zip to the root of your SD card.
2. Put your extracted game in sdmc:/aw360/game/ (default.xex, BCGame/, ...).
3. Put your shader cache (mantra_shaders.mshc, built with the PC port from your game)
   in sdmc:/aw360/cache/.
4. Optional, your DLC: install them with the PC port's launcher (Game data > DLC), rebuild
   the shader cache, and copy the 0000000000000000 folder of its Files folder to
   sdmc:/aw360/user/.
5. Start "Trishula" from hbmenu. Quit: hold ZL + ZR + Minus.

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
