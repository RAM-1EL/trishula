# Options

Trishula reads `sdmc:/aw360/env.txt` at start: one `NAME=value` per line, `#` for comments.
Every option is optional; without the file the game runs as tested: 30 fps, 720p in handheld
mode and 900p (shown at 1080p) when started on the dock. Spaces, a Notepad BOM and an `env.txt.txt` name are
fine; `boot.txt` lists each setting read.

> **Resolution: chosen once, at launch.** Started in handheld mode, the game renders at
> 720p; started on the dock, at 900p. It does **not** follow docking or undocking while you
> play: started on the dock and then undocked, it keeps rendering at 900p in handheld mode
> and slows down a lot. **Quit and restart the game after docking or undocking.** The frame
> counter (L3 + R3) shows the resolution in use (`720P` or `900P`).

```
# sdmc:/aw360/env.txt
AW360_FPS=60
```

## Frame rate and resolution

| Option | Values | What it does |
|---|---|---|
| `AW360_FPS` | `30` (default), `60`, `0` | The frame-rate limit. `30` is the game's own; `60` or `0` (none) also speed up the steps the game wrote for 30 fps (QTE gauges, charges), as the PC port does. The game rarely holds 60 on the Switch 2. |
| `MANTRA_RENDER_SCALE` | `720` (default), `900`, `1080`, or a factor (`1.5`) | The 3D rendering resolution, as a height (any value of 100 or more is divided by 720) or a factor. Higher is sharper and slower. |
| `AW360_WINDOW` | `720` (default), `1080` | The output size. `1080` with `MANTRA_RENDER_SCALE=1080` renders in full HD. |
| `AW360_DOCK_1080` | `1` (default), `0` | Started on the dock, Trishula renders at 900p and shows at 1080p (the GPU runs faster there; a full 1080p render drops to about 15 fps in the heaviest scenes, 900p holds 30); handheld stays at 720p. Read at start: moving to or from the dock takes a restart. `0` keeps 720p on the dock; for a full 1080p render set `MANTRA_RENDER_SCALE=1080` and `AW360_WINDOW=1080`. `MANTRA_RENDER_SCALE` or `AW360_WINDOW` in env.txt win over it. |

In game, **L3 + R3** (both sticks pressed) shows a counter in the top-left corner, such as
`29.8/60 1080P`: frames per second, the frame-rate limit in force (`--` for none) and the
render height. Green at the limit, yellow below it, red under 25 fps.

## Movies

| Option | Values | What it does |
|---|---|---|
| `ASURA_BINK` | (unset: FFmpeg), `0` | The game's Bink movies (title background, episode previews) are decoded by FFmpeg's Bink decoder, as on the PC port: byte-identical frames, about 40% less CPU time than the game's recompiled decoder (the CPU runs slower on the dock). `0` goes back to the game's decoder. |

## Memory and files

| Option | Values | What it does |
|---|---|---|
| `AW360_READ_CACHE_MB` | `192` (default), `0` (off) | Keeps that many MB of the game's files in memory (1 MB blocks, the least recently used go first), so fights don't reread textures from the SD card. It always leaves 300 MB of memory free. |
| `AW360_UPLOAD_CACHED` | `1` (default), `0` | Vertex, index and constant data in cached GPU-visible memory: the GPU reads it about 4 times faster than uncached memory. |

## ReXGlue settings

`sdmc:/aw360/config.toml` sets ReXGlue's own settings (cvars), `name = value`, as on the PC
port. Not needed to play.

## Diagnostics

Files that turn diagnostics on when they exist (their content doesn't matter). Logs are
written in `sdmc:/aw360/`.

| File | What it gives |
|---|---|
| (always) | `aw360.log`, the runtime's log; `boot.txt`, the start-up steps. |
| `hitch-only.txt` | `hitch.txt`: for each frame over 60 ms, where the main thread was (samples, call chains), time per thread, slow file accesses, the read cache's hits. |
| `diag.txt` | Everything: thread profile every 5 s (`prof.txt`, `cpu.txt`) and `hitch.txt`. Costs some speed. |

`tools/hitch-stats.py hitch.txt` (in the source repository) sums a `hitch.txt` up: the
share of frames per frame time, the worst 1% and 0.1%, and the longest freezes.

### Texture checks

| Setting | Values | What it does |
|---|---|---|
| `MANTRA_TEXTURE_HASH_EVERY` | `8` (default), `1` to `64` | Without page-write faults on kaiHEN, textures are checked by hashing their data. One left unchanged for a while is checked in full every 8th submission (and by a quick 4 KB sample in between); one the game rewrote twice is checked every time. `1` checks every texture in full every time: slower on the dock, for testing a texture that shows stale data. |

A crash shows only kaiHEN's generic error screen: these files are the way to see what
happened.
