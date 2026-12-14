# Trishula

<img src="assets/icon-preview.png" width="160" align="right" alt="Trishula's icon: a temple trident over a red 怒">

**Asura's Wrath (Xbox 360) on the Nintendo Switch 2**, as a homebrew for
[kaiHEN](https://github.com/ouncebrew/kaihen). Trishula is a port of
[asuras-wrath-recomp](https://github.com/PauloUbirajara/asuras-wrath-recomp), the static
recompilation of the Xbox 360 game built with ReXGlue, to the Switch 2: its mantra Vulkan
renderer runs on OunceVK, its XMA audio on audren, its files on the SD card.

**No game content is included.** You need your own copy of Asura's Wrath for the Xbox 360.

> **Experimental software. Use it at your own risk.** Running homebrew on the Switch 2
> through kaiHEN is unofficial and carries risks, up to bricking the console. Trishula is
> checked to write only to the SD card, never to the console's storage, but it comes with
> no warranty of any kind (see LICENSE).

## Status (1.2)

- **30 fps**, at **720p** in handheld mode and **900p** (shown at 1080p) when started on the dock (switched
  at launch), with sound, music and saves. The frame rate is meant to hold steady at 30.
  L3 + R3 shows a frame counter. Since 1.2 the game's code runs about 10 % lighter on the
  CPU, which keeps more headroom on the dock and in big fights.
- Occasional drops and short freezes (60-150 ms) when the game streams in a new area,
  effect or line of text: they come from the game's own engine (Unreal Engine 3) and
  happen the same way on the Xbox 360 and the PS3.
- 30 fps is the limit of this port: 60 fps (docs/options.md) is out of reach on the Switch
  2, and 1080p in handheld mode costs frames.

> **Resolution: chosen once, at launch.** Started in handheld mode, the game renders at
> 720p; started on the dock, at 900p. It does **not** follow docking or undocking while you
> play: started on the dock and then undocked, it keeps rendering at 900p in handheld mode
> and slows down a lot. **Quit and restart the game after docking or undocking.** The frame
> counter (L3 + R3) shows the resolution in use (`720P` or `900P`).

### Known issues

- Tested on console through the early episodes, not yet to the end: later episodes may
  hold surprises. Reports are welcome, with `sdmc:/aw360/aw360.log` and `boot.txt`.
- The DLC install and their shaders load, but the add-on episodes have not been played on
  the Switch yet.

## What you need

- A Switch 2 running kaiHEN, and hbmenu.
- A microSD card with about 7 GB free (12 GB with the DLC).
- Your own **Asura's Wrath (Xbox 360)**: your disc image (`.iso`), or the game already
  extracted (the folder with `default.xex` and `BCGame/`).
- A PC (Windows or Linux) with the PC port,
  [asuras-wrath-recomp](https://github.com/PauloUbirajara/asuras-wrath-recomp): its
  launcher extracts the game and builds the shader cache Trishula needs.

## Installing

**Full guide: [docs/INSTALL.md](docs/INSTALL.md)** (also in
the release zip as `INSTALL.md`). The short version:

**1. Prepare the game on the PC** (once), in the PC port's launcher:

- Drop your `.iso` on its window and click *Extract*, into a folder you choose. Skip this
  if your game is already extracted.
- Optional, your DLC: install them in *Game data > DLC*.
- Build the shader cache in *Game data > Shaders*, **after** the DLC if you have them (each
  add-on brings its own shaders). It is made from your game's files, so it is not
  distributed with Trishula.

The launcher keeps its files in its *Files folder* (shown in its settings):
`Documents\asura_wrath_recomp\` on Windows, `~/.local/share/asura_wrath_recomp/` on Linux.

**2. Copy to the SD card:** the `switch` and `aw360` folders of `Trishula-1.2.0.zip` to the
root of the card, then your files:

| Copy this from the PC | To the SD card |
|---|---|
| the extracted game's content (`default.xex`, `BCGame/`, ...) | `sdmc:/aw360/game/` |
| `cache/mantra_shaders.mshc` from the Files folder | `sdmc:/aw360/cache/` |
| optional, with DLC: the `0000000000000000` folder from the Files folder | `sdmc:/aw360/user/` |

The result:

```
sdmc:/switch/Trishula.nro
sdmc:/aw360/game/default.xex                (and the rest of the game)
sdmc:/aw360/cache/mantra_shaders.mshc
sdmc:/aw360/user/0000000000000000/          optional: DLC (and saves from the PC)
```

**3. Play:** start *Trishula* from hbmenu. Quit: hold **ZL + ZR + Minus**.

Saves go to `sdmc:/aw360/user/` (the same layout as the PC port and Xenia, so they can be
copied across both ways). Trishula writes only under `sdmc:/aw360/`, never to the console's
storage.

## Options

`sdmc:/aw360/env.txt`, one `NAME=value` per line. See [docs/options.md](docs/options.md):
frame rate, render resolution, read cache, diagnostics.

## Building

On Linux (or WSL) with devkitPro's devkitA64, [ounce-devkit](https://github.com/ouncebrew)
(libounce, the switch2 portlibs with OunceVK), Clang and `glslc`:

```bash
GAME_DIR=/path/to/your/extracted/game ./setup.sh   # once: sources, patches, codegen
./build.sh                                          # build-diet/aw360.nro
```

The game code is generated from `asurawrath_manifest_diet.toml`, its calls made direct
(`tools/direct_calls.py`), built with ThinLTO (`-DAW360_LTO=OFF` to leave it out; needs the
LLVMgold.so of the clang in use) and linked with the hot functions first (`hot_functions.ld`).
Codegen variants for A/B tests (docs/codegen-ab.md): generate `generated/<dir>` from
`patches/asurawrath_manifest_<dir>.toml`, then `AW360_GEN=<dir> ./build.sh` builds
`build-<dir>/aw360.nro`.

`setup.sh` fetches asuras-wrath-recomp at the commit the patches are made for (with ReXGlue
and its third-party code), applies `patches/`, builds ReXGlue's codegen tool and generates
the game code from **your** `default.xex`. `build.sh` builds the NRO and, before packing it,
checks the ELF: `tools/nand-guard.sh` (no function that writes to the console's NAND or
system storage is linked) and no `cntvct_el0` read (kaiHEN stops a process on it).

Layout:

```
src/                 the Switch side: window, audio (audren), pads, files, frame rate
patches/             changes to ReXGlue (Switch platform) and to the recomp (mantra renderer)
                     plus the codegen manifests (asurawrath_manifest_diet.toml and variants)
include/, ffmpeg/    shims for the Switch toolchain, FFmpeg's config for its XMA decoder
third_party/         mini-SDL3 headers (the SDL3 API subset the recomp's code calls)
tools/               nand-guard, patch export, the icon's script
assets/              the icon
docs/                options and diagnostics
```

## Credits

- **asuras-wrath-recomp** by Paulo Ubirajara (MIT): the recompilation, the mantra renderer,
  the game fixes Trishula builds on.
- **ReXGlue** by Tom Clay (BSD-style, derived from **Xenia**): the Xbox 360 recompiler and
  runtime.
- **mgr-nx-deko** by tuancapoo (ReXGlue fork, BSD-3-Clause, same license and notice as
  ReXGlue): the codegen options of the A/B variants (`patches/rexglue-switch.patch`).
- **FFmpeg** (LGPL 2.1+): the XMA decoder. Its sources come from ReXGlue's copy, built as in
  `ffmpeg/`; this repository is what you need to rebuild and relink it.
- **kaiHEN** and **ounce-devkit** (libounce, OunceVK) by ouncebrew.
- Port to the Switch 2: RAMIEL.

Asura's Wrath is © CAPCOM. Trishula is a fan project, not affiliated with or endorsed by
CAPCOM or Nintendo.

## License

The code in this repository is under the MIT license ([LICENSE](LICENSE)). The patches in
`patches/` change upstream code and keep its licenses.
