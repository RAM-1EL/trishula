# Installing Trishula, step by step

This guide assumes nothing: follow it in order and you will be playing in about 30 minutes
(most of it is waiting for copies and for the shader build).

> **Experimental software. Use it at your own risk.** Running homebrew on the Switch 2
> through kaiHEN is unofficial and carries risks, up to bricking the console. Trishula
> writes only to the SD card, never to the console's storage, but it comes with no
> warranty of any kind.

## What you need before starting

- A **Switch 2 with kaiHEN** working, and you know how to open **hbmenu** (the homebrew
  menu) with it.
- The Switch 2's **microSD card** and a way to plug it into your PC (a card reader).
  Free space: about **7 GB**, or **12 GB** with the DLC.
- **Your own Asura's Wrath for the Xbox 360**, as a disc image (an `.iso` file) dumped from
  your disc. Trishula does not include the game and nobody can give it to you.
- Optional: **your own DLC** (the add-on episodes), dumped from your Xbox 360.
- A **PC** with Windows 10/11 or Linux.

You will use the PC once, to prepare three things the Switch needs: the game's files, the
**shader cache** (a file that lets the game draw without stuttering) and, if you have them,
the DLC.

---

## Part 1: on the PC

### Step 1: download the PC port

Trishula is built on the PC port of the game, **asuras-wrath-recomp**. Its launcher does
the preparation work.

1. Open https://github.com/PauloUbirajara/asuras-wrath-recomp/releases/tag/v0.4.9
   (version **v0.4.9**: the one Trishula is made for. A newer version may make a shader
   cache Trishula can't read.)
2. Under **Assets** (click *Show all assets* if needed), download:
   - Windows: `asuras-wrath-recomp-9c46c3f-windows-x86_64.exe`
   - Linux: `asuras-wrath-recomp-9c46c3f-linux-x86_64.AppImage`
3. Put the file in a folder of its own, for example `C:\AsuraPC\` or `~/AsuraPC/`.

On Windows you may also need Microsoft's
[Visual C++ Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe): install it if
the program complains about a missing `.dll`.

### Step 2: start the launcher

- Windows: double-click the `.exe`. If Windows says *"Windows protected your PC"*, click
  **More info**, then **Run anyway** (the program isn't signed, that's normal for homebrew).
- Linux: right-click the `.AppImage` > Properties > allow it to run as a program (or
  `chmod +x` it), then double-click it.

A window opens: that's the launcher. On the left there is a menu: **Game data**,
**Controls**, **Settings**, ...

### Step 3: extract the game

1. Click **Game data** on the left, then the **Folders** tab at the top.
2. Drag your `.iso` file from your file explorer and **drop it on the launcher's window**.
   (Or click **Disc image...** and pick it.)
3. An **Extract to** line appears, with the folder the game will go into. **Note this
   folder**: you will copy it to the SD card later. Change it with **Browse...** if you
   want it somewhere else.
4. Click **Extract** and wait until it's done (a few minutes).
5. The **Game folder** line now shows that folder, with **default.xex found** under it.

Already have the game extracted (a folder with `default.xex` and `BCGame` inside)? Skip the
extraction: drop that folder on the window instead.

### Step 4 (optional): add your DLC

Skip this step if you have no DLC.

1. Still in **Game data**, open the **DLC** tab.
2. Click **Add a package...** and pick one of your DLC files (or **Add a folder...** for a
   folder holding several). Do it for each DLC.
3. Each one shows **Added: loads with the game** once installed.

### Step 5: build the shader cache

1. In **Game data**, open the **Shaders** tab.
2. Under **Shader cache** it says **Missing**. Click **Build (about 10 minutes)**.
3. Wait: a counter shows *"... of ... shaders"*. You can leave the PC alone; if you have
   to stop, **Stop the build** and later **Continue the build** picks up where it stopped.
4. When it's done, it says **Ready (... MB)**.
5. If you added DLC after building, the tab shows **Add the DLC shaders**: click it and
   wait again.

### Step 6: find the files to copy

1. Still in the **Shaders** tab, under **Location**, click **Open the folder**. A window
   opens on a folder named `cache`, with a file **`mantra_shaders.mshc`** in it: that's
   your shader cache.
2. Go **up one folder** (to the folder that holds `cache`): that's the launcher's **Files
   folder**. If you installed DLC, there is a folder **`0000000000000000`** (sixteen zeros)
   in it: that's your DLC.

Usually the Files folder is `Documents\asura_wrath_recomp\` on Windows and
`~/.local/share/asura_wrath_recomp/` on Linux.

You can close the launcher. (You can also play the game on the PC with **Play**, it's a
good way to check your game works.)

---

## Part 2: the SD card

Turn the Switch 2 off, take out the microSD card and put it in the PC's card reader. Use a
card reader: copying thousands of small files over a cable or an app is slow and can fail.

### Step 7: copy Trishula

1. Unzip **`Trishula-1.0.0.zip`** (right-click > Extract all).
2. Copy the two folders **`switch`** and **`aw360`** to the **root** of the SD card (the top
   level, not into another folder). Accept merging `switch` with the one already there.
   The other files of the zip (this guide, the licenses...) don't need to go on the card.

The card now has `switch/Trishula.nro` and an `aw360` folder with `game` and `cache` in it.

### Step 8: copy your files

| Copy this | Into this folder on the SD card |
|---|---|
| **The content** of the extracted game folder (step 3): `default.xex`, `BCGame`, and everything else next to them | `aw360/game/` |
| `mantra_shaders.mshc` (step 6) | `aw360/cache/` |
| Only with DLC: the whole `0000000000000000` folder (step 6) | `aw360/user/` (create the `user` folder) |

Copy the **content** of the game folder, not the folder itself: `default.xex` must be
directly in `aw360/game/`, not in `aw360/game/something/`.

The two `PUT-...-HERE.txt` files can stay or be deleted, it doesn't matter.

### Check before putting the card back

```
SD card
├── switch
│   └── Trishula.nro
└── aw360
    ├── game
    │   ├── default.xex
    │   ├── BCGame
    │   └── ...
    ├── cache
    │   └── mantra_shaders.mshc
    └── user                      (only with DLC)
        └── 0000000000000000
```

---

## Part 3: play

1. Put the card back in the Switch 2 and turn it on.
2. Start kaiHEN and open **hbmenu** as usual.
3. Pick **Trishula.nro** (hbmenu may show "Unknown author": that's normal under kaiHEN).
4. The first start takes a little longer (loading the shader cache). Then the game starts.

**To quit**: hold **ZL + ZR + Minus**.

Your saves are in `aw360/user/` on the SD card. They are compatible with the PC port: you
can copy the `0000000000000000` folder back and forth between the PC's Files folder and
`aw360/user/` to carry on your game on either.

---

## If something goes wrong

| What you see | What to check |
|---|---|
| Trishula isn't in hbmenu | `Trishula.nro` must be in the `switch` folder at the root of the card. |
| An error right at start | `aw360/game/default.xex` must exist (not in a sub-folder). |
| The game stutters a lot | `aw360/cache/mantra_shaders.mshc` is missing, or was made by another version of the PC port (use v0.4.9, step 1). |
| The DLC episodes don't show | The `0000000000000000` folder must be in `aw360/user/`, and the shaders rebuilt after adding the DLC (step 5). |
| A crash | Send `aw360/aw360.log` and `aw360/boot.txt` from the SD card with your report. |

Options (frame rate, resolution...) are explained in [options.md](options.md). Defaults are
the best settings: 720p at 30 fps is the limit of this port.
