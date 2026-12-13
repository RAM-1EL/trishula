# Trishula 1.1.0

Faster on the dock, sharper on the TV.

## Changes

> **Resolution: chosen once, at launch.** Started in handheld mode, the game renders at
> 720p; started on the dock, at 900p. It does **not** follow docking or undocking while you
> play: started on the dock and then undocked, it keeps rendering at 900p in handheld mode
> and slows down a lot. **Quit and restart the game after docking or undocking.** The frame
> counter (L3 + R3) shows the resolution in use (`720P` or `900P`).

- **Dock: 900p, shown at 1080p.** Started on the dock, Trishula renders at 900p and
  outputs 1080p; in handheld mode it stays at 720p. The mode is read at launch: restart
  after docking or undocking. A full 1080p render (`MANTRA_RENDER_SCALE=1080` and
  `AW360_WINDOW=1080`) drops to about 15 fps in the heaviest scenes; 900p holds 30.
  `AW360_DOCK_1080=0` keeps 720p on the dock.
- **Steady 30 fps on the dock where it dropped to about 25** (the title sequence with the
  fleet, among others): textures that don't change are no longer hashed in full every
  frame. The render thread spent about 40% of its time there, and the dock's CPU is
  slower than in handheld mode. Textures the game rewrites are still checked every time
  (no stale or flickering textures).
- **Movies decoded natively** (FFmpeg's Bink decoder, as on the PC port): about 40% less
  CPU time than the game's recompiled decoder. `ASURA_BINK=0` goes back to it.
- **Frame counter (L3 + R3)** now shows the frame-rate limit, the render resolution and
  the CPU and GPU clocks, e.g. `30.0/30 900P C998 G1007` (the clocks are only read).
- **env.txt is forgiving:** a Notepad BOM, spaces, indented comments and an `env.txt.txt`
  name all work, and `boot.txt` lists the settings it read.

Measured in handheld mode over 8.5 minutes of play: 98.9% of frames at 30 fps, no freeze
over 160 ms after the start-up loading.

## Upgrading from 1.0.0

Replace `sdmc:/switch/Trishula.nro`. Nothing else changes on the SD card.

# Trishula 1.0.0

First release: Asura's Wrath (Xbox 360) on the Nintendo Switch 2, as a kaiHEN homebrew,
built on asuras-wrath-recomp (commit 9c46c3f) and ReXGlue.

> **Experimental software. Use it at your own risk.** Running homebrew on the Switch 2
> through kaiHEN is unofficial and carries risks, up to bricking the console. Trishula is
> checked to write only to the SD card, never to the console's storage, but it comes with
> no warranty of any kind (see LICENSE).

## What's in it

- The full game, rendered by the mantra Vulkan renderer on OunceVK: 720p at a steady
  30 fps in handheld mode. Occasional drops come from the game's own engine (the same on
  the Xbox 360 and the PS3); 720p/30 is the limit of this port.
- XMA audio and music (FFmpeg's decoder) through audren.
- Saves on the SD card, written in one go (no freeze when saving), compatible with the PC
  port and Xenia (`sdmc:/aw360/user/`).
- DLC support (install them with the PC port's launcher).
- A read cache for the game files and a background writer for logs and the pipeline cache,
  to keep the SD card out of the frame.
- Options in `sdmc:/aw360/env.txt`: frame rate, render resolution, read cache, diagnostics.

## Safety

Trishula writes only under `sdmc:/aw360/`. Every build is checked: no function that writes
to the console's NAND or system storage is linked, and no `cntvct_el0` read.

## Known issues

Tested through the early episodes, not yet to the end; the add-on episodes not yet played
on the Switch.

## Install

Unzip `Trishula-1.0.0.zip` to the root of the SD card, then follow its README.txt. No game
content is included: you need your own copy of the game and its shader cache.
