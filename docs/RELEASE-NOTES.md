# Trishula 1.0.0

First release: Asura's Wrath (Xbox 360) on the Nintendo Switch 2, as a kaiHEN homebrew,
built on asuras-wrath-recomp (commit 9c46c3f) and ReXGlue.

## What's in it

- The full game, rendered by the mantra Vulkan renderer on OunceVK: 30 fps at 720p in
  handheld mode.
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

See the README: tested through the early episodes, the add-on episodes not yet played on
the Switch, kaiHEN's hbmenu shows "Unknown author", crashes show only the generic error
screen.

## Install

Unzip `Trishula-1.0.0.zip` to the root of the SD card, then follow its README.txt. No game
content is included: you need your own copy of the game and its shader cache.
