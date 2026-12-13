# Installing Trishula

> **Experimental software. Use it at your own risk.** Running homebrew on the Switch 2
> through kaiHEN is unofficial and carries risks, up to bricking the console. Trishula
> writes only to the SD card, never to the console's storage, but it comes with no
> warranty of any kind.

## Requirements

- Switch 2 with kaiHEN and hbmenu.
- Free space on the SD card: ~7 GB (~12 GB with the DLC).
- Your own **Asura's Wrath (Xbox 360)**: a disc image (`.iso`) or the extracted game
  (`default.xex`, `BCGame/`, ...). Optional: your own DLC packages.
- A Windows or Linux PC, used once to prepare the game files and the shader cache.

## 1. Prepare the files on the PC

The preparation is done with the PC port's launcher,
[asuras-wrath-recomp](https://github.com/PauloUbirajara/asuras-wrath-recomp).

**Use release [v0.4.9](https://github.com/PauloUbirajara/asuras-wrath-recomp/releases/tag/v0.4.9)**:
it is the version Trishula is built on, and the shader cache must come from the same
version (another one may write a cache format Trishula rejects). Get
`asuras-wrath-recomp-9c46c3f-windows-x86_64.exe` (Windows; needs the
[VC++ Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe)) or
`asuras-wrath-recomp-9c46c3f-linux-x86_64.AppImage` (Linux).

In the launcher, everything happens under **Game data**:

1. **Folders**: drop the `.iso` on the window (or *Disc image...*), check the **Extract to**
   path, then **Extract**. When done, *Game folder* shows **default.xex found**. With an
   already extracted game, drop its folder instead.
2. **DLC** (optional): **Add a package...** for each package, or **Add a folder...** for a
   folder of them. Each shows *Added: loads with the game*.
3. **Shaders**: **Build (about 10 minutes)** until it shows **Ready (... MB)**. A stopped
   build resumes with *Continue the build*. If DLC were added after the build, run **Add
   the DLC shaders** as well.

Where the files end up:

| File | Location on the PC |
|---|---|
| Extracted game | the *Extract to* folder of step 1 |
| `mantra_shaders.mshc` | `<Files folder>/cache/` (Shaders tab > *Open the folder*) |
| DLC (and PC saves) | `<Files folder>/0000000000000000/` |

The *Files folder* defaults to `Documents\asura_wrath_recomp\` on Windows and
`~/.local/share/asura_wrath_recomp/` on Linux (Game data > Folders shows it).

## 2. Set up the SD card

From `Trishula-1.1.0.zip`, copy the `switch/` and `aw360/` folders to the root of the SD
card (the other files are documentation). Then add your files:

| Source | Destination |
|---|---|
| content of the extracted game folder | `sdmc:/aw360/game/` (`default.xex` directly in it) |
| `mantra_shaders.mshc` | `sdmc:/aw360/cache/` |
| `0000000000000000/` (DLC only) | `sdmc:/aw360/user/` |

Expected layout:

```
sdmc:/
├── switch/Trishula.nro
└── aw360/
    ├── game/default.xex, BCGame/, ...
    ├── cache/mantra_shaders.mshc
    ├── user/0000000000000000/      DLC, saves (created on first save otherwise)
    └── env.txt                     optional, see options.md
```

A card reader is recommended: the game is thousands of files, slow to copy over MTP.

## 3. Run

Start **Trishula.nro** from hbmenu (under kaiHEN, hbmenu lists homebrew by file name).
Started on the dock, it renders at 900p, shown at 1080p; in handheld mode, at 720p (the mode is picked at
launch: restart after docking or undocking). **L3 + R3** shows a frame counter.

> **Resolution: chosen once, at launch.** Started in handheld mode, the game renders at
> 720p; started on the dock, at 900p. It does **not** follow docking or undocking while you
> play: started on the dock and then undocked, it keeps rendering at 900p in handheld mode
> and slows down a lot. **Quit and restart the game after docking or undocking.** The frame
> counter (L3 + R3) shows the resolution in use (`720P` or `900P`).

The first launch takes longer while the shader cache loads. Quit: hold **ZL + ZR + Minus**.

Saves are written to `sdmc:/aw360/user/`, in the same layout as the PC port and Xenia: the
`0000000000000000/` folder can be copied between the two to carry on a game.

## Troubleshooting

| Symptom | Check |
|---|---|
| Not listed in hbmenu | `sdmc:/switch/Trishula.nro` |
| Error at launch | `sdmc:/aw360/game/default.xex` exists (not in a sub-folder) |
| Heavy stutter | `sdmc:/aw360/cache/mantra_shaders.mshc` is present and built with v0.4.9 |
| DLC episodes missing | `0000000000000000/` is in `sdmc:/aw360/user/`, shaders rebuilt after adding the DLC |
| Crash | report it with `sdmc:/aw360/aw360.log` and `sdmc:/aw360/boot.txt` |

Options (frame rate, resolution, read cache, diagnostics): [options.md](options.md). The
defaults are the recommended settings; 30 fps is the limit of this port.
