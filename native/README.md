# d1native

A standalone loader for Linux and Windows for the Destiny 1 PS4 executable (`eboot.bin`, v1.33). It's a
personal research tool and the first step of a native port. No emulator is involved, and
nothing from the game is included: it runs your own copy of the game.

It does the following:

- maps `eboot.bin`, `sce_module/libSceFios2.prx` and `sce_module/libc.prx` at the same
  addresses Project Tiger uses (0x400000, 0x80000000, 0x80968000), so addresses in your
  emulator patches mean the same thing here
- binds every import:
  - first to a native implementation in `src/hle_*.c`
  - then to the game's own `libc.prx` / Fios2 exports
  - otherwise to a logging stub that returns 0
- applies the ~76k relocations and rewrites the 2,542 `mov reg, fs:[0]` TLS reads to `gs:`
  (Linux keeps `fs` for glibc; the game's thread block lives behind `gs`)
- runs `module_start` for Fios2 and libc, then jumps to the game's entry point on a real
  Linux thread. Game code runs directly on your CPU, and every PS4 thread is a real host thread.

Where it is now: the game boots to orbit and plays (patrols and story missions on Project
Tiger's servers, Our servers or This PC) through its own Vulkan renderer: the game's GCN
shaders are translated to SPIR-V, textures are untiled and uploaded, and the picture can be
upscaled with FSR 1. Sound plays through SDL3. The game runs at 30 or 60 Hz (with fixes for
recoil, jumping and the ground probes at 60), keyboard and mouse work alongside a controller, and
F10 (unless you changed it) opens a settings panel. Interpolated rendering (simulate at 30 Hz, draw faster) is there but off
by default. F10 > Video raises the render size to 1440p or 4K (4K is not tried yet).

On Windows it builds with MinGW-w64 (`build-win.ps1`) and plays story missions on the Test server (22 Dec). The Windows launcher runs it with Settings >
"Run without the emulator (experimental)", from the release's `bin/native/` (d1native under the emulator's file name, with `SDL3.dll`,
`libssl-3.dll` and `libcrypto-3.dll`); it takes the emulator's `-p PATCH -g eboot.bin` command line and logs to `user/log/shad_log.txt`.
The Linux launcher (`linux/d1-launcher.py`) has the same toggle when the source has this `native/` folder: Settings >
"Run without the emulator (experimental)" (`D1_LAUNCHER_NATIVE=1`). The Linux release zip brings `d1native` ready-built (glibc 2.35 or
newer), so it needs no compiler or system headers. From a source checkout, Play builds d1native
(`make d1native`, only what changed; the first time can take a minute; the output is in `~/.local/share/ProjectTiger/data/d1native-build.log`)
and starts it through `d1native-emu.sh` with the 60 Hz client patch. It uses the lab network (the Network step), not a contained one: only the names in
`tools/ps4_setup/d1-hosts.txt` are redirected, and nothing else is blocked. The setting does not change what `native/Play-Native.sh` runs.
It works on Our servers, the Test server and This PC. `native/Play-Native.sh` is the separate native launcher.
Contained network on Windows: with `D1_NET_CONTAINED` (set by the launcher's boot) every host name resolves to the relay and a numeric
address that is not on this PC is refused. `D1_NET_HOSTS` is not read (all names go to the relay), and `D1_NET_LOW_PORT_OFFSET` is not
supported, so a PC where another program (often the system's HTTP service) holds port 80 or 443 on 127.77.0.2 can fail to start the relay.
`D1_NET_MOVED_PORTS=P=Q[,P=Q...]` (set by the boot from the relay's `moved` lines, when another program holds one of the
ports) sends the game's connections and datagrams for the relay's port P to Q, the http library and shadNet included, and shows P
in the other direction. Decimal, up to 16 entries, no P or Q twice; only with the contained network, and a bad value stops the start.
`D1_PLAYER_NAME` is now also the Guardian name for direct runs (after `D1_USER_NAME`), on Linux too.

## CPU-only synthetic draw measurement

From this directory on Linux, with GCC and no game data:

```sh
cc -O2 -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o /tmp/draw_frontend_bench tools/draw_frontend_bench.c src/gcn.c src/gcn_translate.c src/spirv.c -pthread -lm
/tmp/draw_frontend_bench
```

The first measurement drives the real two-stage draw front end with invented registers and
translated programs, ending at a recording stub. The reported signature is order dependent.
The remaining numbers are separate probes, **not** an additive frame breakdown. Address decode
is not PM4 packet processing. The inline descriptor probe is not descriptor-set allocation.
No upload, Vulkan command recording, real driver latency, render result or mission FPS is measured.
Use the same compiler, flags and machine for comparisons. `shader_reuse_test.c` builds with the
same command after substituting the test's name for the benchmark's in both places.

**Ordering boundary:** Parallel preparation must not reorder a target's writes relative to reads
or a pass boundary; image layout transitions, DMA and writebacks must stay ordered with accesses
they make visible. A label must follow its preceding work, and a flip cannot publish until that
work completes. Pools, descriptors, uploaded buffers and views cannot be reused or destroyed
before their last submission completes. The synthetic sink exercises none of these lifetime
constraints. Its order signature is not permission to parallelize command recording.

## Incremental Linux builds

For short edit and debug cycles, run `make -j6 d1native-dev` in this directory. It builds
`./d1native-dev` with `-Og` and no link-time or profile-guided optimisation. The first build
compiles the client. Later edits rebuild the affected objects and link without optimising
the whole program again. The normal launcher still uses `./d1native`. Use that optimised
build for performance measurements.

## Profile-guided builds

The renderer's recording thread is CPU-bound, and a build optimised from a profile of real play helps it. Set
`D1_PGO_DIR` to a folder outside the repository, then:

1. `.\build-win.ps1 -Pgo gen` (Linux: `make PGO=gen`), and play the scenes that matter. The profile is written every
   `D1_PGO_FLUSH_SECS` seconds (default 20, `0` only at a normal exit), so ending the game from outside loses at most
   that much. Expect this build to be slower.
2. `.\build-win.ps1 -Pgo use` (Linux: `make PGO=use`). Gather again after the sources change; `gen` and `use` must run in the same checkout (the profile files are named after the
   object paths).

A build without the switch is a plain `-O3` build with link-time optimisation (`-NoLto` / `make LTO=` turns that off).

## Tested on, and what it needs

- **Windows:** `build-win.ps1` builds `d1native.exe` with MinGW-w64 gcc. The game's thread block comes from a Win32 TLS
  slot there, since `gs` is the TEB. `D1_GPU=null D1_NO_WINDOW=1` runs it without a picture; `D1_STOP_AFTER_INIT=1` stops
  after both `module_start` calls. Decrypted SELF files (`eboot.bin`, `*.prx` from your own copy) load directly on both systems.
- **Linux:** it maps the eboot at fixed addresses with `mmap`, keeps `fs` for glibc and moves the game's TLS to `gs`, and
  uses `/proc`, dma-buf and Linux signals. WSL is untested.
- **Tested on:** Fedora with KDE Plasma (Wayland) and an AMD RX 6650 XT (Mesa RADV), and Windows 11 with an NVIDIA RTX 2060
  SUPER. macOS is not supported.
- **CPU:** x86-64 with AVX, BMI1 and F16C (what the PS4's Jaguar has; the game's own code runs
  directly on your CPU). The eboot doesn't appear to use the AMD-only SSE4a instructions, so
  Intel CPUs should be fine, but that's untested.
- **Vulkan 1.2+ with** `VK_EXT_external_memory_host` (required), a geometry shader, and
  ideally `VK_EXT_external_memory_dma_buf` + `VK_KHR_external_memory_fd` (the faster
  driver-owned game memory; without them it falls back to the old way by itself, and
  `D1_DMEM=host` forces that). NVIDIA (proprietary or NVK) and Intel are untested: the shader
  translator was only ever checked against RADV, so expect rendering differences there.
- **Packages:** gcc, make, python3, SDL3 (runtime), the system OpenSSL 3 (`libssl.so.3`),
  fontconfig (for the panel's font). Fedora: `sudo dnf install gcc make python3 SDL3 openssl fontconfig`.
- **The game:** your own copy of CUSA00219 with update 1.33 (build 56578). Nothing from the game is
  included, and frame captures or logs stay on your machine.

## Quick start with Project Tiger (Linux)

1. Set up Project Tiger's Linux side as usual (`linux/d1-linux.sh`, its `linux.env`, the 60 Hz
   lab-orbit patch if you want 60 fps).
2. `make` in this folder (or let `d1native-emu.sh` build it on the first start).
3. Point the script at d1native instead of shadPS4, in `~/.config/ProjectTiger/linux.env`:

   ```
   D1_EMU_BIN=/path/to/project-tiger-source/native/d1native-emu.sh
   D1_PLAYER_NAME=YourGuardian
   D1_LAUNCHER_ITEMS_PORT=8778      # optional: the item manager on Our servers (F10 > Tester)
   ```

   If you run the Linux release ZIP rather than the source checkout, set `D1_USE_OWN=1`
   in the same file. This also keeps your own `D1_SRC`, `D1_EMU` and `D1_SERVER_BIN`;
   configure those for your build instead of relying on the ZIP defaults.

4. Start as usual: `linux/d1-linux.sh hosted orbit` (Our servers) or `linux/d1-linux.sh run`
   (This PC). The log is the run folder's `emulator.log`.
5. In game, by default: F10 settings (frame rate, FSR, mouse, keys, overlay, tester tools), F11 fullscreen,
   F1 test teleport (Test servers only), F12 screenshot
   (saved in `screenshots` in the game's user folder).

Or use the launcher: `./Play-Native.sh` (next section) does all of this from a window.

## Launcher: Project Tiger: Native

`./Play-Native.sh` opens **Project Tiger: Native**, the Project Tiger Linux launcher (from release
0.1.27, `linux/d1-launcher.py`) ported to d1native, in red. It needs python3 and PyQt6
(`sudo dnf install python3-pyqt6`). Everything the original does is there: Setup, Play on our
servers or This PC, the item manager, the Guardian name, Diagnostics and
release updates. What's different:

- **The game is d1native.** The servers, relay, patches and start script come from a Project
  Tiger release (or source checkout) on this PC. The launcher finds the newest one by itself, or
  you choose it on the Setup page. It runs that release's own `linux/d1-linux.sh`, copied to
  `~/.local/share/ProjectTiger/data/native/d1-linux-native.sh` with d1native set as the emulator.
  The copy is made again at each start, so it follows release updates. You can also run it from
  a terminal (`d1-linux-native.sh hosted orbit`).
- **Setup** has a **Build d1native** step (gcc and make, plus SDL3, Vulkan and OpenSSL at run
  time) instead of the emulator's settings.
- **Settings > Display / Controls** edit d1native's own `~/.local/share/d1native/settings.ini`
  (the same file as the in-game settings panel, F10 unless you changed it; KBM keybindings are also stored in Destiny 2
  `~/.local/share/d1native/cvars.xml` format). A previous `D1N_FULLSCREEN` choice in
  `native.env` remains the fallback until you save a window mode. The shadPS4 fork's settings in `linux.env` are left
  alone for the original launcher, and aren't passed to d1native.
- The launcher selects the 60 Hz clock patch. The settings panel sets the frame rate.
- The server's client knobs (switches for the shadPS4 fork) are off, and **Send report** is gone,
  because d1native's problems aren't the project's. Copy report still works.
- **Update** updates the Project Tiger release folder (servers, relay, patches). A release that brings
  d1native ready-built replaces that too; one you built yourself isn't changed.

Your linux.env, tester key, Guardian name and game folders are shared with the original
launcher, so both keep working side by side. `launcher/` is GPL-2.0-or-later, like the Project
Tiger source it comes from (`launcher/LICENSE`).

## Build (Fedora)

```
sudo dnf install gcc make python3 SDL3
make
# optional: readable function names instead of NIDs in the logs
make clean && make NAMES=../emulator/src/core/aerolib/aerolib.inl
```

## Run

```
./d1native /path/to/CUSA00219
```

- The argument is the folder that holds `eboot.bin`, `sce_module/` and the game data
  (`/app0`).
- If the update and the base game are in separate folders, point the argument at the
  update folder and set `D1_BASE=/path/to/base/folder`. Files that are missing from the
  update are then read from the base folder, including `sce_module/`.
- Writable data goes to the user dir, `~/.local/share/d1native/` (on Windows `%LOCALAPPDATA%\d1native\`) (`/data`, `/temp0`, `/download0`,
  saves). You can pass a different folder as the second argument.

Useful environment variables:

| variable | effect |
|---|---|
| `D1_TIMEOUT=60` | stop after 60 s and print the summary (useful when the game just waits) |
| `D1_VERBOSE=2` | log every call to every stub, not just the first |
| `D1_VERBOSE=0` | quieter: no file or thread logging |
| `SDL_VIDEODRIVER=x11\|wayland` | Linux: the window system SDL uses (`SDL_VIDEO_DRIVER` works too). The Linux launcher's default is native Wayland in a Wayland session, and X11 (XWayland) with the NVIDIA driver |
| `D1_GPU_CORE=0` | Windows: let the drawing thread share its core. By default, with at least 8 fast cores on one cache, it has one to itself and the rest of the program uses the others (measured in one run, switching every 20 s: about 67 instead of 64 fps) |
| `D1_TIMER_RES=0` | Windows: leave the system timer at 15.6 ms (default raises it to 0.5 ms and opts out of power throttling) |
| `D1_WAIT_STATS=1` | log blocked time per HLE wait site and thread with the other stats (`[waitsite]`, `[waitthread]`); on Windows `[cpu]` lists per-thread CPU too |
| `D1_NO_EARLYZ_OPT=1` | pixel shaders that change EXEC and export can discard again, so no early depth test for them (for A/B; not exactly the old behaviour: which shaders change EXEC is still worked out the new way) |
| `D1_GPU_WINDOW=0` | keep per-draw data and the address table in system memory, instead of the part of the GPU's memory the CPU can write |
| `D1_DIRECT_VSHARP=1` | shaders read vertices and constants in the game's memory by device address, without the address table, and only inside a buffer's declared size (off by default). Does nothing while the geometry cache is on (the Windows default), and not for the map `D1_GPU_MIRROR` keeps |
| `D1_DYNAMIC_VBUF_FMT=1` | shaders work out a vertex buffer's format while they run, so that a new format needs no new translation (off by default: each vertex attribute costs more, not measured on slower cards yet) |
| `D1_GEO_CACHE=<MB>` | Windows: how much of the GPU's memory keeps the pages draws read vertices and constants from, instead of fetching them from system memory every draw (default a fifth of it, at most 1024; `0`: off). Index buffers are bound from it too (`D1_GEO_INDEX=0`: from system memory). `[geo]` in the log every 10 s |
| `D1_GPU_MIRROR=1` / `0` | Keep the game's largest map (the 2 GB the levels stream into) in the GPU's own memory instead of sharing it: the pages draws read are copied there before each batch. By default on Windows PCs with less than 12 GB of RAM and more than 5 GB of GPU memory, where the game's 3.4 GB don't fit in what Windows lets the GPU share. `[mirror]` in the log every 10 s |
| `D1_GPU_PASSES=1` | log which render passes take the GPU's time (`[gpupass]`, with the other stats); `2` adds each pass's indices drawn, input vertices, vertex shader runs, primitives after clipping and fragment shader runs; `3` sums the time per pixel shader instead (more marks, so the total is a little higher) |
| `D1_PROF=1` | (Windows) sample what the recording thread runs (`d1 GPU draws`; `d1 GPU` with `D1_DRAW_SPLIT=0`) and log the busiest places (`[prof]`); `2` also writes every sample to `prof.txt` in the data folder: `python tools/prof_report.py prof.txt d1native.exe` sums them per function, `--lines` per source line, `--last N` for the last N windows of 10 s |
| `D1_FRAME_TIMELINE=1` | log a per-frame timeline every 5 s (`[timeline]`): median and p95 of the game's flip calls, GPU-thread busy and idle time, queue submit to GPU done, present, and the stage that limits the frame interval |
| `D1_DRAW_SPLIT=0` | one thread instead of two between the game's command buffers and Vulkan. By default `d1 GPU` reads the command buffers, tables and shaders, `d1 GPU draws` records, submits and signals, in the same order. That helps when this work limits the frame rate (`[timeline]` names the GPU thread), not the graphics card. `[split]` in the log every 10 s says how often the first had to wait for the second |
| `D1_DRAW_SPLIT_AB=1` | turn the second thread on and off every 20 s in one run, to compare: `[split]` logs the frame rate of each stretch, and `[timeline]` lines say `split on`, `split off` or `split changed` |
| `D1_DRAW_SPLIT_CHECK=1` | with both threads: read every draw a second time the way it is read without the split, and count the ones that differ (`[split] compared ...`). Slow |
| `D1_COMPUTE=1` | run the game's compute shaders (experimental, off by default: none are run, only the SDK image copy). Each dispatch is waited for, so it is slow. A dispatch with anything not supported is not run at all and is named once in the log (`[compute]`) |
| `D1_FEEDBACK_LOOP=1` | with `VK_EXT_attachment_feedback_loop_layout`: tell the driver when a draw samples a colour or depth buffer it also writes (experimental, off by default) |
| `D1_PRESENT=immediate\|fifo\|mailbox` | choose the present mode (default mailbox, else immediate, else FIFO) |
| `D1_PROMPTS_DEBUG=1` | show each button icon in the game's prompts as its code, e.g. `[E002]`, to find out which button it is |
| `D1_USER_NAME=...` | the PSN name the game sees (default "Guardian") |
| `D1_GAMEMODE=0` | Linux: `d1native-emu.sh` starts the game without `gamemoderun` (by default it asks for [GameMode](https://github.com/FeralInteractive/gamemode) when `gamemoderun` is installed) |

## Window and controls

d1native opens a window through SDL3, loaded at runtime, and shows the game's picture in it
(`D1_GPU=null` shows the old info screen instead: live status, the controller state as the game
sees it, and the last 40 log lines). It takes keyboard and mouse input. A
gamepad is picked up automatically and doesn't need window focus. By default only the first
gamepad SDL lists is tried. Set `D1_PAD_TRY_ALL=1` to try the others in order if it cannot be
opened. This changes discovery only; it is not a fix for a freeze when a controller is plugged in.
`D1_NO_WINDOW=1` runs without a window.

Keyboard and mouse follow Destiny 2's PC defaults wherever D1 has the same action (the layout
Project Tiger documents in d1/PC-CONTROLS.md). Keys press the pad buttons the game reads, so the
game's own tap / hold rules and the super's two-button chord work as on the console.

| action | keys / mouse | pad |
|---|---|---|
| move | W A S D | left stick |
| look | mouse (raw, the same turn per count at any frame rate) | right stick |
| jump / confirm | Space, Enter | cross |
| sprint | Left Shift | L3 |
| crouch / back | Left Ctrl, Backspace, Mouse 5 | circle |
| reload / interact | R, E, Mouse 4 | square |
| melee | C | R1 |
| grenade | Q | L1 |
| super | F | L1 + R1 |
| switch weapon | 1, 2, mouse wheel | triangle |
| heavy weapon | hold 3 or ` | hold triangle |
| fire / aim | left / right mouse button (confirm / back in menus) | R2 / L2 |
| R3 | middle mouse button | R3 |
| character screen | I, or Esc in play (Esc is back in menus) | Options |
| Ghost / Director | Tab, M | touchpad |
| L2 and R2 in menus | Z and X, or the keys set for Aim and Fire | L2, R2 |
| triangle with no key on either weapon action | V (it can be held, unlike the wheel) | triangle |
| emotes | arrow keys | d-pad |
| Vehicle primary fire | your Fire key (left mouse button) | R2 |
| Vehicle boost | your Aim key (right mouse button) | L2 |
| Vehicle brake / roll | your Sprint key (Left Shift), on unarmed vehicles | R2 |
| Vehicle dodge left | optional extra key (double-tap Move left always dodges) | L1 |
| Vehicle dodge right | optional extra key (double-tap Move right always dodges) | R1 |
| Exit vehicle | your Jump key (Space); with none that can be held, your Interact or Reload key | square |
| Sparrow horn | F | circle |
| Sword light attack | your Fire key (left mouse button) | R1 |
| Sword heavy attack | your Aim key (right mouse button) | R2 |
| Sword block | your Melee key (C) | L2 |

The vehicle rows apply while you ride, the sword rows while you hold a sword or relic. Until you set one of them in
F10, it follows the key you have for the action named in its row, and it never takes a key you move with. While riding
a vehicle, on-foot combat keys (Q, C, R, E, Left Ctrl, 1-3, and Super on F) do not leak into vehicle controls; double-tapping your
Move left / Move right keys always side-dodges like Destiny 2 PC, even when the optional dodge keys are unbound.

**Shortcuts** are keys too, changed in the same place (F10 > Controls > Shortcuts) and saved in `settings.ini`:

| shortcut | default |
|---|---|
| Teleport forward (Test servers) | F1 |
| Settings panel | F10 |
| Fullscreen | F11 |
| Screenshot | F12 |
| Join fireteam invitation (hold) | Y |
| Ignore fireteam invitation | N |

A shortcut takes two keys, of the keyboard or mouse 4 / 5 (not Esc). The first four do only the shortcut, even if a
game action has the key too; a key moves only from another shortcut. So F1 is the teleport on the Test servers, where
I still opens the character screen, and F1 and I both open it everywhere else. The settings panel always has a key:
clearing it or giving its only key to another shortcut brings F10 back. Join and Ignore apply while an invitation shows.

**F10** (by default) opens the settings panel (keys and mouse go to the panel while it is open):
- **Video**: render size (from the next start; the launcher's, when it gives one), frame rate (30 / 60 / 72 / 120 / 144, applied at once; with interpolation also 240 and
  Max), the frame-rate guard, "Interpolated rendering" (from the next launch), FSR 1 and
  its sharpening, fullscreen, a custom field of view (50-120 degrees; scope zoom is kept).
- **Mouse**: look sensitivity, the multiplier while aiming, menu cursor speed, invert vertical look,
  and mouse play on or off.
- **Audio**: volume.
- **Controls**: every action's two keys: click one and press the new key (Esc cancels), right-click
  clears it, "Restore default keys" puts the layout back. A key already on another action that is used at the same time (on foot,
  on a vehicle, with a sword) moves.
  **Button prompt icons** (above the keys): pictures of your keys and of the mouse, such as
  "Hold E to ..." and a left click for Select in menus, or the controller's icons. *Auto (last used)* follows
  whichever you touched last; prompts in menus change at once, ones in the world the next time they
  appear. The other two keep to the keyboard and mouse or to the controller.
  Icons with no key of their own keep the controller's picture.
  The Project Tiger launcher's "Keyboard keys in the game's prompts" (Controls) decides when it starts
  d1native: off is the controller's buttons, on is the choice made here (*Auto (last used)* if that was the
  controller). `D1_KBM_PROMPTS=0` or `1` does the same by hand.
- **Overlay**: a stats box in the top-right corner: FPS, or FPS, frame times, 1% low, the game's
  ticks per second, the frame rate and a graph of the last 240 frame times (0 to 50 ms, with a line
  at the set rate). `D1_OVERLAY=1` turns the full box on: the Windows launcher and the emulator's Linux
  launcher set it with "Show the frame rate".
- **Tester**: the Guardian's position; **Teleport forward** (1 to 30 m along the facing, also on
  **F1** by default; for testing, it moves the physics body and both transform positions together; there only
  with `D1_TELEPORT=1`, which the Windows launcher and `linux/d1-linux.sh` pass on the Test servers alone; `Play-Native.sh`
  has no Test server, so it has no teleport); **Open
  item manager** opens this session's item manager in the browser, once something answers there:
  - Our servers: the server runs the session's item manager and the relay client carries it to
    `127.0.0.1:<D1_LAUNCHER_ITEMS_PORT>`. The launcher picks that port; from a terminal
    (`d1-linux.sh hosted orbit`) put `D1_LAUNCHER_ITEMS_PORT=8778` (any free port 1024-65535) in
    `linux.env`. d1native takes the port from `D1_ITEMS_URL` (set by the script when the relay was
    listening at the start) or the run folder's `relay-items.txt` (a late start or a reconnect),
    and says when the server isn't offering items or the port is taken.
  - This PC: the launcher's Items button starts it on `D1_ITEM_MANAGER_PORT` or 8777.
- **Exit game** (click twice) and **Close**.

A connected controller and the keyboard and mouse work together: each stick and trigger takes
whichever is pushed further.

F10 saves general choices in `<user dir>/settings.ini` and KBM keybindings in Destiny-2-format
`<user dir>/cvars.xml` (`~/.local/share/d1native`, mirrored to `settings.ini` as a fallback; note
that 0.1.37 and earlier builds do not read `key.26`+ or mouse bind codes from `settings.ini`).
In cursor menus the arrow keys also move the cursor, unless you move with them, `F` dismantles,
discards, or abandons items and bounties (Square), `Q` compares items (R2), Interact (`E`) shows
damage types (L2), holding Shift for a moment locks or unlocks hovered items (R3, separate from in-world
Highlight Player), holding Ctrl toggles Hide Menu on Inspect screens (L3; neither when the key is another
action's), and a hold-triangle prompt such as the results screen's Continue is held with
the right mouse button. Sliders save on
release or panel close. The fullscreen key (F11) changes window mode for the current session only.
What a launcher or the environment sets (`D1_FPS`, `D1_FPS_GUARD`, `D1_NATIVE_INTERP`, `D1_PRESENT_PACE`, `D1_MOUSE_REFRESH`, `D1_FSR`, `D1_FSR_SHARPNESS`,
`D1_MOUSE_LOOK_SENS`, `D1_MOUSE_ADS_SENS`, `D1_MOUSE_INVERT_Y`, `D1_MOUSE`, `D1_OVERLAY`, `D1_KBM_PROMPTS`, `D1_FULLSCREEN`)
and F10 changes too: a new value from the environment wins, and F10's choice stays while the environment says the same as at
the last start (noted in `settings.ini` as `env.<name>`). A fresh `settings.ini` takes the environment's values; one from an
earlier version keeps its own. Text uses
the system's sans-serif font (fontconfig; Segoe UI on Windows).

The mouse reaches the game where its own code reads it (Project Tiger's findings): the menu cursor
update (eboot+0x985d00) moves the cursor by the mouse, and the look update (eboot+0x91c7dc) adds the
mouse to player 0's look rates, scaled by the frame's time. The mouse gets no aim assist (as on
Destiny 2's PC mouse); a controller keeps the console's. F11 (by default) toggles fullscreen.
F12 (by default) saves a screenshot of the window as `screenshots/<date>_<time>.png` in the user folder
(`~/.local/share/d1native/`, on Windows `%LOCALAPPDATA%\d1native\`; a `.bmp` with SDL older than 3.4).

### Mods

Mods are extras such as text chat (see `../mods/README.md`). Every mod is off until you switch it on.
**F10 > Mods** lists them with their switches and settings. While a mod's text box is open the keyboard types
into it and the game gets no keys or mouse; F10 still opens the panel and a controller keeps playing.

The game takes the mods in the `mods` folder beside the program (every release has it there; a build in this
checkout takes `../mods`). The files there are not checked for changes. Switches and settings are saved in
`mods.json` in the game's user folder, beside `settings.ini`, so updates keep them. Some mods only run on some
servers. Which these are the launchers say in `D1_LAUNCHER_SERVERS` (`this-pc` and `test-this-pc`: This PC, `test`: the Test
server, anything else or nothing: Our servers); `D1_MODS_SERVER` (`our`, `test` or `this-pc`) goes before it. Only a build made
with `-DD1MOD_DEV` (the tests) also takes `D1_MODS_DIR` and `D1_MODS_STATE`.

The Button icons mod chooses the controller whose buttons stand in the game's prompts in place of the DualShock 4's: Xbox 360, Xbox One or
PS3. `src/d1prompts.c` puts them where it puts the keys, in texts, in prompts in the world and in place of the button textures, and only while
a controller was used last (or F10 > Controls says "Controller"). The pictures are lines and letters in `src/d1padart.h`, drawn anew for every size.
Which one stands for which button of the game comes from `src/pad_map.h`, the table `src/input.c` reads the controller by, so a picture always shows
the button to press. Another controller is another table in `d1padart.h` and its name in the mod's `mod.json`; `pad_icons_test sheet.ppm` draws them all.
A `[prompts]` line in the log says whose buttons are shown. Nobody has seen it in the game yet.

Two things of the game itself reach a mod through `src/d1abilities.c`: your own element (from the subclass you wear, read
only) and the colour of your own grenade and melee boxes, which is the game's again when the mod is off. Nothing on
disk or in the game's code changes. The log has a `[mods]` line when the element changes.

A mod can also take the cooldown off the player's own sprint, through `src/d1sprint.c` (the No sprint cooldown mod). A sprint uses up a
charge in five seconds, and an empty one has to fill up before the next sprint. The artifact Memory of Jolder gives the sprint ability an
option with which nothing is used up. The player's sprint gets that same option, with the game's own function for it, and loses it again when
the mod is off. No code of the game is changed; if one of those functions isn't the expected one, the log says
`[sprint] unexpected code` and the cooldown stays. `[sprint]` lines say when it goes and when it is back.

A mod can also take the player from a social space to an activity, through `src/d1travel.c` (the Tower travel mod). The game has no
launch from there, but it does go from a mission to the next one by itself: the activity to come stands in a record, the fireteam's goal
becomes orbit, and orbit launches what the record names at once. The same is done with the player's pick, with the game's own functions and only
after its own checks. No code of the game is changed; if one of those functions isn't the expected one, the log says
`[travel] unexpected code` and nothing is launched. `[travel]` lines say where it goes, or why not.

Chat needs a shadNet sign-in (below) to a server that passes messages on. It stays shut on the title and
loading screens. The game log has `[mods]` lines for what runs and where the player is.

### Interpolated rendering (off by default)

`D1_NATIVE_INTERP=1`, or "Interpolated rendering" in the settings panel (F10 unless you changed it; from the next launch; `D1_NATIVE_INTERP` wins over the
switch), keeps the simulation at 30 Hz, on the game's elapsed-time clock, and caps only the display:
`D1_FPS` 30..240, or 0 / "Max" for uncapped. The renderer blends the camera, first-person and world
poses and material time between ticks, and resets that history on a cut or a change of owner. The
PS4's own recoil, jump, ground and weapon rules are left as they are. The mouse then uses the game's
keyboard-and-mouse look for player 0 (no aim assist, zoom accounted for; a controller keeps the
game's stick response). If the game's code isn't what the hooks expect, the log says so and
everything works as with it off.

- `D1_SIM_FPS=60`: simulate 60 ticks a second instead of 30.
- `D1_LATE_LATCH=0`: don't turn the drawn view by the mouse motion the next tick hasn't taken yet.
- `D1_LATE_LATCH_3P=0`: the same for third-person cameras only (the Tower, swords, Sparrows, supers), which turn around the Guardian.
- `D1_WALL_ALPHA=0`: place each frame between two ticks by the game's own fraction, not by the clock since the last tick.
- `D1_PRESENT_PACE=1..3` (default `0`, off; also "Even frame pacing" in F10 while interpolation is on, from the next launch): pace capped, non-FIFO presents (`1` early, `2` deadline,
  `3` adaptive). A frame is never held past one capped period after the previous one.
- `D1_PACER_SLEEP=1` (default off): sleep through part of the 3 ms busy-spin of the capped outer display loop.
- `D1_MOUSE_REFRESH=1` (default off; also in F10 while interpolation is on, from the next launch): when capped with late latching, read the pending mouse again at the
  first-person view switch.
- `D1_LATE_EXTRACT=1` or `2` (Linux, default off): defer the split-path view build to sample the camera
  later (`2` aims at the next counter check, `1` at the slower of two recent frames). The view's job thread sleeps for it, at most 25 ms or one simulation tick per view.
- `D1_SUBMIT_WAKE=1` (Linux, default off): recheck the submit counter on graphics interrupts.
- `D1_HUD_PROJ_SYNC=0`: enemy names and health bars keep their tick positions, and (Linux) the HUD job doesn't wait for the frame's camera.
- `D1_NO_EMITTER_INTERP=1`: particle attachments keep their tick positions (for A/B).
- `D1_NO_CLOTH_INTERP=1`: cloth is not held to the simulation's 30 steps a second and blended between them; it runs as before (for A/B).
- `D1_NO_WIND_FIX=1`: material time may step back at a tick and tree wind gusts are rolled every rendered frame, as before (for A/B).
- `D1_NO_WC_GATE=1`: `world_controller_update` is not gated to simulation ticks; it runs every rendered frame as before (for A/B).
- `D1_CLOTH_TICK_DT=1` (default off; only without interpolation): the cloth solver steps by the tick's length too, not by its own 1/30 s.

The `[interp]` lines at start say which hooks went in. `make check-interp` runs the pose, preview,
display-pacer, input-timing and settings checks on made-up records.

Closing the window stops the game and prints the summary.

## Network (Project Tiger This PC servers)

d1native uses real Linux sockets, and an HTTP/HTTPS client that loads the system OpenSSL
(`libssl.so.3`) at runtime. Names resolve through the system resolver, so it uses Project
Tiger's **lab network**:
- `d1-linux.sh net-up` puts 10.77.0.2 on `lo` and adds the `/etc/hosts` redirects (sudo). The
  address is gone after a reboot, so run it again then.
- The game is told it has the address in `D1_GUEST_IP`, which defaults to 10.77.0.2.
- A socket the game binds to "any" (or listens on unbound) stays off your network: it takes that address
  (127.0.0.1 where this PC doesn't have it), this player's address with `D1_NET_SELF`, or the one beside the
  relay with `D1_NET_REDIRECT`.
- PSN is "signed in" and the network is "up"; the game gets those callbacks.
- shadNet (PSN's stand-in) signs the Guardian in, as below.

To use the This PC servers, let `d1-linux.sh` start them and run d1native in place of the
emulator:

```
# From the root of the source checkout, after configuring linux.env as above:
./linux/d1-linux.sh run
```

`d1native-emu.sh` takes the client patch (`-p`) and the game folder (`-g`) that d1-linux.sh
passes. It runs d1native on `<game>-UPDATE` (or `<game>-patch`), or on `D1_UPDATE` if you set it, with
the base game as `D1_BASE`. The output goes to the run folder's `emulator.log`.

`D1_PATCHES=a.xml:b.xml` applies game patches in the shadPS4 XML format. `D1_PATCH_SKIP=60 Hz,outer cadence,elapsed-time`
leaves out the patches whose names contain any of those texts. The lab-orbit patch
includes a fix for the Graphics Heartbeat crash, and turns on Destiny's retail log on stdout:
the lines without a `[...]` prefix.

## Multiplayer: shadNet and the shared set (beta)

Our servers put testers on one shared server set. They see each
other in the roster, invite each other from the game's own menu, and launch missions as a
fireteam. Destiny's managed session is the PSN Session web API over HTTP. Its invitations
arrive as web API push events over shadNet, and the games talk to each other over UDP through
the relay. NpMatching2 is not used. d1native does its side of this:

- **shadNet client** (`src/shadnet.c`, our own code speaking shadNet's protocol). At start it
  connects to `127.0.0.1:31313` (the relay carries it on our servers; `d1-linux.sh` runs it on
  This PC). It signs in as the Guardian (`D1_USER_NAME`), fetches the web API token and keeps
  listening for notifications. Log lines start with `[shadnet]`. Without a server it keeps
  trying quietly in the background. `D1_SHADNET=0` turns it off, `D1_SHADNET_SERVER=host:port`
  moves it.
- **Web API**: every request carries `Authorization: Bearer <token>`, which names the player
  to the session web API (who creates, joins, invites). Push events (an invitation, a friend's
  presence) go to the game's registered push callbacks, on the game's thread.
- **Invitations**:
  - **Receiving**: a notice appears in the top-left corner ("Ada invited you to their
    fireteam"). Hold **Y** to join, press **N** to ignore. It goes after a minute, but stays
    listed in the settings panel's Tester > Fireteam (F10 unless you changed it), with Join and Ignore buttons. Joining gives the game the
    system event SESSION_INVITATION, which opens its own join screens.
  - **Sending**: the roster's "Invite" (the invitation dialog, with the people the game chose)
    goes straight to the web API. There is no friend picker for the "choose people" form; that
    one ends as cancelled.
- **Peer addresses**: with `D1_NET_SELF=10.78.0.N`, set from the relay's
  `d1-relay: peer address=... player=...` line, the game is player N:
  - It is told 10.78.0.N is its address.
  - Its sockets bind `127.78.0.N` on this PC.
  - Other players' 10.78.x.y map to `127.78.x.y`, where the relay stands in for them
    (UDP 2001, 2002 and 3074).
  - Every HTTP request carries `X-D1-Net-Self: 10.78.0.N`.
  - `D1_NET_PEER_NET=127.n` moves the block on this PC.
- **Starting it**: our servers are multiplayer only, so every Play on them in the launcher
  starts `hosted together`, and you have one Guardian there. A release's `d1-linux.sh` without a
  `together` session gets one added by the launcher's start script: the session name, the relay's
  peer line (exporting `D1_NET_SELF` and that player's name) and the message when the server
  can't do it.

Tested here against the project's `shadnet-server`:
- sign-in, token, both push kinds, the invitation event, the multipart invitation request and
  the bearer header (to a stub);
- peer address mapping between two loopback sockets.

Not yet tested in the game, or between two PCs.

## Reading the output

- `[stub] lib::function ... <- first call`: the game called something not implemented yet.
  This is the to-do list, in the order the game needs it.
- `[thread]`, `[fs]`, `[pad]`, `[hle]`: what the game is doing.
- `[status]` every 5 s: frame rate (completed flips), thread count and the last file opened.
- `[dialog]`: system dialogs the game tried to show, with their text or error code. They
  are answered immediately, since there's no UI to show them in.
- On a crash you get the faulting thread, the address as `eboot.bin+0x...` and a rough
  stack.
- If the game stops itself, it writes its own crash report. The summary prints its
  `halt information` line, which states the reason in the original developer's own words.
- Everything is also saved to `~/.local/share/d1native/d1native-report.txt`.

## Layout

- `src/loader.c`: ELF/SCE loading, import binding, relocation, TLS patch, crash handler,
  entry
- `src/stub.S`: logging stub trampoline target, and `d1_call_guest`, which starts guest
  code on a terminal frame. Destiny walks frame pointers to build call stacks, and on a PS4
  that walk ends at a zero return address.
- `src/hle_kernel.c`: libkernel / libScePosix (threads, mutexes, condition variables,
  semaphores, event flags, memory, time, files)
- `src/hle_system.c`: libc-internal, user/system service, pad, AppContent, DiscMap, rwlocks
- `src/hle_av.c`: audio out (SDL3) and Ajm contexts
- `src/hle_gpu.c`: PM4 command processor, GNM driver calls, video out and flips
- `src/input.c`, `src/pad_map.h`: SDL3 window, keyboard/mouse/gamepad to PS4 pad
- `src/d1prompts.c`, `src/d1padart.h`: keys, mouse buttons and other controllers' buttons in the game's prompts; the pictures of the latter
- `src/gpu_capture.c`: frame capture (F12 with `D1_CAPTURE_KEY=1`)
- `src/gcn.c`: GCN decoder and disassembler
- `src/gcn_translate.c`, `src/spirv.c`: GCN to SPIR-V shader translator
- `src/vk.c`: Vulkan device, window presentation, guest memory import
- `src/render.c`: renderer front end (live shader translation, logging for the next steps)
- `src/draw.c`: draw execution (targets, pipelines, descriptors, GCN state -> Vulkan)
- `tools/`: gcndis, gcnxlate, xlate_vktest, lock_test (the Windows locks)
- `src/shadnet.c`: the shadNet client (sign-in, web API token, notifications)
- `src/hle_net.c`: sockets, epoll, resolver, NetCtl, NP sign-in state, HTTP/HTTPS client
- `d1native-emu.sh`: runs d1native from Project Tiger's `d1-linux.sh` (`run` or `hosted`)
- `launcher/`, `Play-Native.sh`: Project Tiger: Native, the launcher (GPL-2.0-or-later)
- `gen_hle.py`: builds the NID table from `HLE(lib)` / `HLE(lib, name)` /
  `HLE(lib, "NID")` markers

To implement a stubbed function, add it to one of the `hle_*.c` files with an `HLE(...)`
marker on the line above, then run `make`.

## Renderer (in progress)

d1native opens a Vulkan window on your GPU and executes the game's draws with the translated
shaders (`src/draw.c`). What works and what doesn't yet:

- **Render targets and depth buffers** are Vulkan images, found by guest address. The display
  buffer the game flips is shown in the window. A texture whose address is a render target
  samples that image, so post-processing works.
- **Other textures** are read from game memory, untiled on the CPU and uploaded (BC formats stay
  compressed). The macro-tiled modes (0-4, 10 and 14) are untiled in `src/gcn_tile.c`; `tools/gcn_tile_test.c` checks it.
- **State:** blending, depth test/write, culling, viewport and scissor, depth clears. Rect lists
  (full-screen passes) go through a small generated geometry shader, quad lists become triangles.
- **Timing:** draws run when the game could see their results: at end-of-pipe signals, at the
  end of each submission, and before the command stream overwrites memory an earlier draw
  still reads.

What else runs:

- **GPU memory:** each direct-memory map the game makes is allocated by the graphics driver and
  mapped at the game's address (`D1_DMEM=host`: ordinary private memory imported into Vulkan), so the GPU reads it in place with no copies. A GPU page table (16 KiB pages) maps each
  of the game's addresses to the right import.
- **Live shader translation:** every vertex and pixel shader the game draws with is translated
  to SPIR-V and cached. Every 10 seconds the log shows how many translated and the draw count.
  Any instruction that isn't supported yet is named.

Settings (environment variables):

    D1_GPU=null        no Vulkan: the old info screen
    D1_NO_ERROR_BOX=1  no error boxes, for unattended runs: the log line and the exit status stay. Without it the game
                       says in a box when it has to stop, for example when the graphics card stops responding
    D1_LAUNCHER_LANGUAGE=id  the game's language, a PS4 id (0 Japanese, 1 English, 2 French, 3 Spanish, 4 German,
                       5 Italian, 17 Portuguese); the launchers' Settings write it, default 1
    D1_VK_DEVICE=name  pick a GPU by part of its name
    D1_NO_XLATE=1      skip live shader translation (and drawing)
- `D1_LOADS_ONE_LOOKUP=0`: shaders read the page table twice and pick an address per word for every load of
  several words, instead of once when the words are on one page (for A/B).
- `D1_DROP_IDLE_PS=0`: depth-only draws keep a pixel shader that neither discards nor writes depth (for A/B).
- `D1_PIPE_WAIT=1`: a draw whose pipeline is still being built waits for it instead of being skipped: nothing
  missing from the picture, but the game stalls on new shaders. Off by default.
- `D1_NO_PIPELINE_CACHE=1`: don't load or save compiled pipelines in `~/.cache/d1native/pipelines.bin` (Windows: `%LOCALAPPDATA%\d1native\pipelines.bin`).
- `D1_HLE_TRACE=1`: every X press writes a `[trace]` report to the log 6 s later, listing the system functions the game started calling after the press (for finding what a menu action waits on). Costs some frame rate.

- `D1_CAPTURE_ALL_TEX=1`: a frame capture saves every texture the frame samples (up to 1 GB), not just the icons (up to 256x256) and a few of each other kind. Captures stay on your machine.
- Vulkan validation: with `vulkan-validation-layers` installed, `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation` makes the driver report misuse in the log (slow; for diagnosis only).
- `D1_TEX_BUDGET_MB=n`: GPU memory for textures before the least recently used are dropped (default: about three quarters of the GPU's memory after leaving 1.5 GB free, between 1 and 6 GB).

## Frame capture (graphics groundwork)

With `D1_CAPTURE_KEY=1`, the screenshot key (**F12** by default) captures the next frame's GPU work instead of taking a screenshot.
Or set `D1_CAPTURE_FRAME=N` to capture frame N. Captures go to `<user dir>/captures/<time>-f<frame>/`
(or `D1_CAPTURE_DIR`):

- `summary.txt`: packet counts, the frame's passes (render-target changes) and shader counts
- `draws.txt`: every draw and dispatch with its shaders, user data, render targets, depth and viewport
- `shaders.txt` and `shaders/`: every shader the frame used, as the game's GCN binaries
- `streams.txt` and `streams.bin`: every command stream, raw
- `targets/*.alpha.pgm`: the alpha channel of each colour snapshot
- `targets/*.stencil.pgm`: the 8-bit stencil of each depth snapshot, raw values at full size
- `D1_CAPTURE_COUNT=N` (up to 16): a capture records N frames in a row, one folder each
- `D1_SHOT_EVERY=N`: every N seconds the picture in the window is saved as `shot-001.ppm` and so on in the user folder
- `D1_NO_WRITEBACK=1`: don't copy linear render targets back into game memory
- `D1_DESC_CACHE=0`: a draw reuses a descriptor set only from the draw right before, not any set of the batch with the
  same textures and samplers.
- `D1_BIND_CACHE=0`: every draw binds its pipeline, descriptor set and index buffer, not only those that differ from
  the draw before.
- `D1_LABEL_DEFER=0`: end the render pass for every fence label in the command stream. By default a label inside a pass
  is written when the pass ends (the barriers above must be on).
- `D1_LAZY_BARRIER=0`: restart the open render pass at a flush in the game's command stream. By default the pass goes
  on, and the full barrier is added only before a draw that samples a target the flush covers. `D1_GPU_PASSES` logs
  what ended passes.
- `D1_GAME_SYNC=0`: a full GPU barrier after every render pass, instead of only where the game's command stream flushes or waits
- `D1_NO_HUGEPAGES=1`: don't ask for 2 MiB pages for GPU memory (each GPU submission then costs
  the graphics driver several milliseconds of page checks)
- `D1_NO_AUDIO=1`: no sound (the game's audio output becomes a silent sink, as before)
- `D1_SYNC_IRQ=1`: at each end-of-frame interrupt, the GPU thread waits for the GPU before going on
  (the old way). By default the interrupt is raised by a separate thread once the GPU is done, and
  the GPU thread records the next frame meanwhile.
- `D1_SYNC_PIPELINES=1`: build each new pipeline on the GPU thread when a draw first needs it (the
  old way: the game stops while the driver compiles). By default new ones are built on worker
  threads and the draws that need them are skipped until they're ready.
- `D1_NO_EDS3=1`: disable `VK_EXT_extended_dynamic_state3` dynamic color blend and write-mask state (bake blend state into pipelines instead).
- `D1_NO_GPL=1`: disable `VK_EXT_graphics_pipeline_library` stage-library caching and fast linking (build monolithic pipelines instead).
- `D1_EDS3=1`, `D1_GPL=1`: use them on AMD and Intel too. Without these only NVIDIA cards do, the only ones they were tried on.
- `D1_LOAD_PRECOMP=1`: translate the shaders of each package while it loads and build their pipeline libraries before the first draw
  that needs them, for fewer hitches with a cold cache. Off unless set: it hooks the game's loading in seven places, and the libraries
  stay in memory until the game closes. It needs pipeline libraries (NVIDIA, or `D1_GPL=1`). `D1_PRECOMP_THREADS=N` (1..4, 2 if not set)
  translate.
- Descriptor tables: each draw copies just the table entries its shaders load (as shadPS4 does);
  buffers in command streams or in table-dump memory are copied when the draw is recorded, and a
  table dump that user data points at is copied once, when the first draw points at it.
- Render size (the settings panel, F10 unless you changed it, > Video, or the launchers' render size, which reaches d1native as `D1_RESOLUTION` and
  then wins over F10): the game renders at 2560x1440 (`D1_RESOLUTION=1440p`) or 3840x2160 (`4k`) instead of 1920x1080.
  The game sizes its display buffers, full-screen targets and memory pools from a few constants
  in the eboot (the places the Project Tiger shadPS4 fork changes); each is checked for the
  shipped value first, and with any mismatch nothing changes. Applies from the start of the game.
  Above 1080p the interface keeps its 1080p layout and the Director's nodes are placed for the new
  size (both found and first fixed in that fork).
  4K needs more GPU memory and is the less tested of the two.
- `D1_CRASH_GUARDS=0`: leave out the null-pointer guards in the entity-bucket update loop (eboot+0x4cd7ea, a mid-mission crash with fault address 0x8) and the two handle-slot lookups that share its pattern (eboot+0x336b67, eboot+0xd2348). With them on, a null entry is skipped the way the game skips an empty one; the log says `[guard] ... caught a null pointer` when one fires.
- `D1_CRASH_GUARDS` also covers the render guards (the fork's): a stale node in the per-frame cull loop (eboot+0x935322), a stale id array when a world is left (eboot+0x7d6aa6), an unregistered slice set on loading (eboot+0x3458d3) and the game's call-stack capture following a bad link (eboot+0x5d2ef..0x6494e). A guard whose bytes do not match is left out and the `[guard] render guards` line says NOT FOUND.
- `D1_HITCH_HALT=1`: keep the game's own halt after a long pause. The game watches its jobs, and one that stood still for about 30 s made it write a report and stop itself (the thread `BLOCK_DETECT`, eboot+0xb40799). By default it writes the report and carries on, as the emulator does under the project's launchers. `D1_CRASH_GUARDS=0` keeps the halt too.
- Ammo Synthesis (the fork's): using one fills that ammunition on your own Guardian; `[ammo]` in the log. `D1_AMMO_SYNTHESIS=0` turns it off.
- Doors: an order also reaches a device the game holds as not active, and such a door opens for who comes near (the Exclusion Zone's garage door and the first door of The Coming War stayed shut); `D1_DEVICE_ORDERS_ALL=0` (or `D1_CRASH_GUARDS=0`) keeps the game's skip (eleven places from eboot+0x5d18c4 to +0x5d3eda, and +0x404178).
- Ground probes: by default every character ground probe casts at once instead of spawning a background job (a job that finished late wrote into a recycled record: crashes at eboot+0xc5a2a9, +0x4d2ebf, +0x20f30c). `D1_GROUND_CAST_INLINE=0` keeps the jobs; a guard on the late store (eboot+0x20f34f) stays on with `D1_CRASH_GUARDS`.
- GPU memory from the graphics driver: the Vulkan device is made before the game's first direct-memory map, and every direct map is allocated by the driver (CPU-cached system memory, exported as a dma-buf and mapped at the game's address). The game's own memory imported into Vulkan (the old way) made the amdgpu kernel driver re-walk all ~3.4 GB of it on every GPU submission. The log says `[vk] the game's GPU memory comes from the graphics driver` and `[vk] guest GPU memory: N maps (X MiB, Y MiB of it driver memory)`. `D1_DMEM=host` goes back to the old way; so does a driver that can't export dma-bufs, or a failed check of the first map (each logged).
- GPU memory in 2 MiB pages (only with `D1_DMEM=host`): the graphics driver re-checks every page of the game's GPU memory on each submission, so every minute the log reports how much of it sits in 2 MiB pages (`[mem] GPU memory: ...`). Below 80%, d1native gathers it into 2 MiB pages in the background (MADV_COLLAPSE, Linux 6.1+; at most every 5 minutes). `D1_NO_COLLAPSE=1` leaves it alone.
- `D1_FPS=N` (30..240): the game's frame rate, set at boot. Without it the patch file decides (60 with the lab-orbit 60 Hz patch, 30 without). Above 60 the 60 Hz patch's 60 fps cap on the present deadline is undone. The log shows `[rate] frame rate N` at start and, every 10 s, `[rate] last 10 s: ... frames/s, the engine at N ticks/s took X a second, game time Y x real`: game time below 1.00x means the engine can't simulate that many ticks a second there and the game runs in slow motion.
- `D1_TEST_PUSH=1` (lab): 40 s after the game registers its web API push callbacks, hands it a friend push and then a presence push from a made-up friend, to exercise those callbacks when nobody else is online.
- `D1_FPS_GUARD=0` / `1` / `2`: what happens when the PC can't hold the frame rate (no effect with interpolation; in F10 "Do nothing", "Lower the rate", "Follow the picture"). 1, the default: when game time falls below real time, lower the rate to what the engine achieves, and try higher again after 10 s at real time. 2 (new, not yet the default): the frame limit stays, and while fewer frames are drawn the game takes one step a frame, with the step's length following the frames drawn, down to 30. Under 30 drawn it paces 30, two steps a frame, as rule 1 does (real time down to 15), and tries the limit again after 10 s at 30. At a time scale other than 1 it leaves the game as it is. The log shows `[rate] frame limit L: the clock steps N a second`. 0: off. The launcher's switch is off (0) or on (1); F10 has all three.
- Rules the game counts in 30 Hz ticks are scaled to the rate (on by default; `D1_RATE_RULES=0` leaves them alone): the jump's hold boost and its 10-tick press buffer (at 60 a normal press jumped 15-19% higher than on PS4), the ground window after leaving a ledge, weapon shot intervals at rates that aren't multiples of 30, and the times in a grenade throw, which the game keeps in single bytes (at 144 the grenade never left the hand). The loading spinner and the menu cursor's smoothing follow real time too, with or without interpolation, and so does the cloth step (`D1_CLOTH_FIX=0` alone leaves that one). `D1_RECOIL_FIX=0` keeps the recoil the 60 Hz patch gives (about double the PS4's).
- `D1_CLOCK_CONTINUITY=0`: let a live frame-rate change (F10, the FPS guard) move the game's elapsed time, as it did before. By default time of day and the time already elapsed on running timers stay as they were. Timers the game stores as a deadline tick, or compares as raw tick counts, still run faster or slower after a change.
- `D1_FLIP_IMMEDIATE=0`: present on a fixed 60 Hz timer as before. By default each frame is presented as it arrives, so the game's own pacing reaches the screen (the timer was 60.00 Hz against the game's 59.94, which dropped a frame every ~17 s, and capped every rate at 60).
- `D1_FSR=0`: turn off FSR 1 upscaling. By default, when the window (fullscreen on a 1440p monitor, say) is larger than the game's 1080p picture, the picture is upscaled with AMD FidelityFX Super Resolution 1 (EASU edge-aware upscale, then RCAS sharpening) instead of a plain smooth stretch. `D1_FSR_SHARPNESS` sets the sharpening in stops: 0 is sharpest, 0.25 the default, 1-2 softer. The log shows `[vk] swapchain WxH` and `[vk] FSR output WxH` when it is in use.
- `D1_FULLSCREEN=1` (any value but 0/false/no/off/windowed, so the launcher's `borderless` works; `D1N_FULLSCREEN` is the same setting under its own name): start in fullscreen (borderless, at the desktop's resolution). **F11** in the
  window switches between fullscreen and a window at any time. The picture is scaled to the
  window, keeping its shape (black bars if the shapes differ).
- `D1_NO_DEPTH_BOUNDS=1`: leave out the depth bounds test (the game limits its lights to a depth range
  with it; without it, light and shadow show as rectangles).
- `D1_SPARROW_GUARD=0`: leave out the guard for the null write at eboot+0x7423df when a Sparrow is
  summoned (found by the Project Tiger shadPS4 fork; on by default for build 56578).
- `D1_FLIP_AHEAD=n` (default 1): a flip is reported done to the game once the GPU has finished the frame n flips back, so the game can build at most n frames ahead of the GPU. 0 is the strictest (the game waits for each frame to be drawn; lower frame rate).
- `D1_FLIP_EARLY=1`: report flips done as soon as they are queued, with no limit (the old behaviour). Only for comparing.

Safety limits against GPU hangs (which make the kernel reset the graphics card): a translated
shader's control-flow loop stops after 65536 passes, and draws of more than 64M vertices
(instances included) are skipped with a log line.

If the GPU takes more than 2 s on a batch, the log gets a `[draw] GPU still busy after 2 s` line
naming the batch's draws and the shaders of its last and biggest draws (the driver resets a GPU
stuck for about 10 s).

Every 10 seconds the log has a `[cpu]` line: CPU use of the busiest threads (100% = one full core).
A thread near 100% is what limits the frame rate.
- `D1_CAPTURE_DRAWS=first-last` (or one number): also snapshot the targets after each of
  those draws (numbered as in draws.txt), not just at the end of each pass
- `memory.txt` and `memory.bin`: 512 bytes at each pointer in a draw's user data (descriptor
  tables and constants) as that draw saw them, plus the constant buffers (V#) those tables and
  the user data point at (lines marked `CB`, up to 4 KB each)

A capture contains the game's own shader code. Keep it on your machine.

### Reading the shaders: gcndis

`make` also builds `gcndis`, a disassembler for the PS4 GPU's shader code (GCN, Sea Islands):

    ./gcndis ~/.local/share/d1native/captures/<capture>            every shader in a capture
    ./gcndis path/to/PS_0123456789.bin                              one shader
    ./gcndis --census <capture>                                     which instructions are used
    ./gcndis --check <capture>                                      decode everything, report problems

The decoder in `src/gcn.c` is the front end of the shader translator.

### Shader translator: GCN to SPIR-V

`src/gcn_translate.c` turns the game's GCN vertex and pixel shaders into Vulkan SPIR-V.
`src/spirv.c` writes the SPIR-V itself, with no GLSL step and no compiler library.
How it works:

- Each GCN lane becomes one shader invocation. Lane masks (`exec`, `vcc`, compare results)
  are kept as "this lane's bit", so the game's mask arithmetic runs unchanged.
- Memory reads (constants, descriptor tables, vertex data) use the guest address plus a
  device-address offset passed in push constants. Each stage's user SGPRs come in push
  constants too.
- Textures and samplers need real Vulkan descriptors. The translator traces each T# and S#
  back to where it came from (user data, then a chain of loads) and reports that trace. This
  includes descriptors the compiler spilled into VGPR lanes. The renderer will bind the
  descriptor found at that location.
- Straight-line shaders become straight-line SPIR-V. Branches that only skip some code (what the game's compiler makes of
  an `if`) become ifs; `D1_SHADER_IFS=0` turns that off. Shaders with other branches run as a block dispatcher (a loop
  around a switch), which handles any control flow.
- The fetch shader is inlined at its `s_swappc`.

Tools:

    ./gcnxlate <capture>              translate every shader, write <capture>/spirv/*.spv,
                                      and check each one with spirv-val (Fedora: spirv-tools)
    make xlate_vktest && ./xlate_vktest
                                      draw with hand-written GCN shaders on your GPU and
                                      check every pixel (needs vulkan-loader-devel)
    ./xlate_vktest <capture>          build a Vulkan pipeline from every captured shader
