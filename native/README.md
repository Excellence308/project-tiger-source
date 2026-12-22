# d1native

A standalone loader (Linux, and Windows in progress) for the Destiny 1 PS4 executable (`eboot.bin`, v1.33). It's a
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
F10 opens a settings panel. Known problems: native 1440p (use FSR instead), some squares in
the picture, and the minimap / some HUD textures.

On Windows (21 Dec): it builds with MinGW-w64 (`build-win.ps1`), renders the title screen through
Vulkan, and reaches Orbit on Our servers through the relay. The Windows launcher runs it with Settings >
"Run without the emulator (experimental)", from the release's `bin/native/` (d1native under the emulator's file name, with `SDL3.dll`,
`libssl-3.dll` and `libcrypto-3.dll`); it takes the emulator's `-p PATCH -g eboot.bin` command line and logs to `user/log/shad_log.txt`.
The Linux launcher (`linux/d1-launcher.py`) has no such toggle yet: `native/Play-Native.sh` is the Linux route.
Contained network on Windows: with `D1_NET_CONTAINED` (set by the launcher's boot) every host name resolves to the relay and a numeric
address that is not on this PC is refused. `D1_NET_HOSTS` is not read (all names go to the relay), and `D1_NET_LOW_PORT_OFFSET` is not
supported, so a PC where another program (often the system's HTTP service) holds port 80 or 443 on 127.77.0.2 can fail to start the relay.
`D1_PLAYER_NAME` is now also the Guardian name for direct runs (after `D1_USER_NAME`), on Linux too.

## Tested on, and what it needs

- **Windows (bring-up, `windows-port` branch):** `build-win.ps1` builds `d1native.exe` with MinGW-w64 gcc. It maps
  the eboot and both PRX modules, patches the TLS reads (the thread block comes from a Win32 TLS slot, since `gs` is the
  TEB there), binds the HLE and runs the game's init with the renderer, window/input, network and shadNet stubbed
  (`src/win_stubs.c`). Run it with `D1_GPU=null D1_NO_WINDOW=1`; `D1_STOP_AFTER_INIT=1` stops after both `module_start`
  calls. Decrypted SELF files (`eboot.bin`, `*.prx` from your own copy) load directly on both systems.
- **Linux only.** d1native is a Linux program, not a portable emulator: it maps the eboot at
  fixed addresses with `mmap`, keeps `fs` for glibc and moves the game's TLS to `gs`, and uses
  `/proc`, dma-buf and Linux signals. It does not build or run on Windows (and WSL is untested).
- **Tested only on:** one PC: Fedora, KDE Plasma (Wayland), AMD RX 6650 XT with Mesa RADV,
  32 GB RAM. Nothing else has been tried.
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
3. Point the script at d1native instead of shadPS4, in `~/.config/d1reimagined/linux.env`:

   ```
   D1_EMU_BIN=/path/to/d1native/d1native-emu.sh
   D1_PLAYER_NAME=YourGuardian
   D1_LAUNCHER_ITEMS_PORT=8778      # optional: the item manager on Our servers (F10 > Tester)
   ```

4. Start as usual: `linux/d1-linux.sh hosted orbit` (Our servers) or `linux/d1-linux.sh run`
   (This PC). The log is the run folder's `emulator.log`.
5. In game: F10 settings (frame rate, FSR, mouse, keys, overlay, tester tools), F11 fullscreen,
   F1 test teleport, F12 frame capture.

Or use the launcher: `./Play-Native.sh` (next section) does all of this from a window.

## Launcher: Project Tiger: Native

`./Play-Native.sh` opens **Project Tiger: Native**, the Project Tiger Linux launcher (from release
0.1.27, `linux/d1-launcher.py`) ported to d1native, in red. It needs python3 and PyQt6
(`sudo dnf install python3-pyqt6`). Everything the original does is there: Setup, Play on our
servers or This PC, Missions & strikes, the item manager, the Guardian name, Diagnostics and
release updates. What's different:

- **The game is d1native.** The servers, relay, patches and start script come from a Project
  Tiger release (or source checkout) on this PC. The launcher finds the newest one by itself, or
  you choose it on the Setup page. It runs that release's own `linux/d1-linux.sh`, copied to
  `~/.local/share/D1Reimagined/native/d1-linux-native.sh` with d1native set as the emulator.
  The copy is made again at each start, so it follows release updates. You can also run it from
  a terminal (`d1-linux-native.sh hosted orbit`).
- **Setup** has a **Build d1native** step (gcc and make, plus SDL3, Vulkan and OpenSSL at run
  time) instead of the emulator's settings.
- **Settings > Display / Controls** edit d1native's own `~/.local/share/d1native/settings.ini`
  (the same file as the in-game F10 panel). A previous `D1N_FULLSCREEN` choice in
  `native.env` remains the fallback until you save a window mode. The shadPS4 fork's settings in `linux.env` are left
  alone for the original launcher, and aren't passed to d1native.
- The launcher selects the 60 Hz clock patch. The display cap comes from F10.
- On Wayland the native launcher asks SDL to try Wayland first and X11 second.
  Explicit `SDL_VIDEO_DRIVER` or legacy `SDL_VIDEODRIVER` settings take precedence.
  Fallback happens during SDL video initialization. If window or Vulkan setup fails
  later, restart the launcher with `SDL_VIDEO_DRIVER=x11`. The client log reports
  which backend SDL selected.
- The Linux adapter requests Feral GameMode for the client through `gamemoderun`
  when available. Set `D1_GAMEMODE=0` to skip the wrapper. An existing GameMode
  preload is preserved and never added twice.
- The server's client knobs (switches for the shadPS4 fork) are off, and **Send report** is gone,
  because d1native's problems aren't the project's. Copy report still works.
- **Update** updates the Project Tiger release folder (servers, relay, patches); d1native isn't
  changed by it.

Your linux.env, tester key, Guardian name and game folders are shared with the original
launcher, so both keep working side by side. `launcher/` is GPL-2.0-or-later, like the Project
Tiger source it comes from (`launcher/LICENSE`).

## Build (Fedora)

```
sudo dnf install gcc make python3 SDL3
make
# optional: readable function names instead of NIDs in the logs
make NAMES=/path/to/project-tiger-shadps4/src/core/aerolib/aerolib.inl
# optional link-time optimization for d1native
make -j LTO=-flto=auto
```

The Linux build uses GNU Make 4.3 or later for grouped generator outputs.
Object dependencies track headers, compiler flags and the selected names file.
Run `make` without `LTO` to return to the default build.

## Run

```
./d1native /path/to/CUSA00219
```

- The argument is the folder that holds `eboot.bin`, `sce_module/` and the game data
  (`/app0`).
- If the update and the base game are in separate folders, point the argument at the
  update folder and set `D1_BASE=/path/to/base/folder`. Files that are missing from the
  update are then read from the base folder, including `sce_module/`.
- Writable data goes to `~/.local/share/d1native/` (`/data`, `/temp0`, `/download0`,
  saves). You can pass a different folder as the second argument.

Useful environment variables:

| variable | effect |
|---|---|
| `D1_TIMEOUT=60` | stop after 60 s and print the summary (useful when the game just waits) |
| `D1_VERBOSE=2` | log every call to every stub, not just the first |
| `D1_VERBOSE=0` | quieter: no file or thread logging |
| `D1_TIMER_RES=0` | Windows: leave the system timer at 15.6 ms (default raises it to 0.5 ms and opts out of power throttling) |
| `D1_WAIT_STATS=1` | log blocked time per HLE wait site and thread with the other stats (`[waitsite]`, `[waitthread]`); on Windows `[cpu]` lists per-thread CPU too |
| `D1_USER_NAME=...` | the PSN name the game sees (default "Guardian") |

## Window and controls

d1native opens a window through SDL3, loaded at runtime, and shows the game's picture in it
(`D1_GPU=null` shows the old info screen instead: live status, the controller state as the game
sees it, and the last 40 log lines). It takes keyboard and mouse input. A
gamepad is picked up automatically (hot-plug works) and doesn't need window focus.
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
| emotes | arrow keys | d-pad |

**F10** opens the settings panel (keys and mouse go to the panel while it is open):
- **Video**: frame rate (30 / 60 / 72 / 120 / 144 / 240 / Max), the frame-rate guard, FSR 1 and
  its sharpening, fullscreen, a custom field of view (50-120 degrees; scope zoom is kept).
- **Mouse**: look sensitivity, the multiplier while aiming, menu cursor speed, invert vertical look,
  and mouse play on or off.
- **Audio**: volume.
- **Controls**: every action's two keys: click one and press the new key (Esc cancels), right-click
  clears it, "Restore default keys" puts the layout back. A key already on another action moves.
- **Overlay**: a stats box in the top-right corner: FPS, or FPS, frame times, 1% low, the game's
  ticks per second, game speed and the frame rate cap. Ticks per second and game speed
  use a rolling three-second average, updated twice a second.
- **Tester**: the Guardian's position; **Teleport forward** (1 to 30 m along the facing, also on
  **F1**; for testing, it moves the physics body and both transform positions together); **Open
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

F10 saves choices in `<user dir>/settings.ini` (`~/.local/share/d1native`). Sliders save on
release or panel close. F11 changes window mode for the current session only.
With interpolation, Max (`fps = 0`) uncaps presentation and keeps the simulation tick rate fixed.
The Linux adapter drops the shared shadPS4 profile's `D1_FPS` so the saved cap survives relaunch.
When running d1native directly, environment variables (`D1_FPS`, `D1_FSR`, `D1_FSR_SHARPNESS`, `D1_FPS_GUARD`, `D1_MOUSE_LOOK_SENS`,
`D1_MOUSE_ADS_SENS`, `D1_MOUSE_INVERT_Y`, `D1_MOUSE=0`) still win over the file when set. Text uses
the system's sans-serif font (fontconfig).

The mouse reaches the game where its own code reads it (Project Tiger's findings): the menu cursor
update (eboot+0x985d00) moves the cursor by the mouse, and the look update (eboot+0x91c7dc) adds the
mouse to player 0's look rates, scaled by the frame's time. The mouse gets no aim assist (as on
Destiny 2's PC mouse); a controller keeps the console's. F11 toggles fullscreen, F12 captures a frame.

Closing the window stops the game and prints the summary.

## Network (Project Tiger This PC servers)

d1native uses real Linux sockets, and an HTTP/HTTPS client that loads the system OpenSSL
(`libssl.so.3`) at runtime. Names resolve through the system resolver, so it uses Project
Tiger's **lab network**:
- `d1-linux.sh net-up` puts 10.77.0.2 on `lo` and adds the `/etc/hosts` redirects (sudo). The
  address is gone after a reboot, so run it again then.
- The game is told it has the address in `D1_GUEST_IP`, which defaults to 10.77.0.2.
- PSN is "signed in" and the network is "up"; the game gets those callbacks.
- shadNet (PSN's stand-in) signs the Guardian in, as below.

To use the This PC servers, let `d1-linux.sh` start them and run d1native in place of the
emulator:

```
D1_EMU_BIN=$HOME/Projects/Destiny1Native/d1native/d1native-emu.sh  path/to/project-tiger-source/linux/d1-linux.sh run
```

`d1native-emu.sh` takes the client patch (`-p`) and the game folder (`-g`) that d1-linux.sh
passes. It runs d1native on `<game>-UPDATE`, or on `D1_UPDATE` if you set it, with the base
game as `D1_BASE`. The output goes to the run folder's `emulator.log`.

`D1_PATCHES=a.xml:b.xml` applies game patches in the shadPS4 XML format. `D1_PATCH_SKIP=60 Hz,outer cadence,elapsed-time`
leaves out the patches whose names contain any of those texts. The lab-orbit patch
includes a fix for the Graphics Heartbeat crash, and turns on Destiny's retail log on stdout:
the lines without a `[...]` prefix.

## Multiplayer: shadNet and Play together (beta)

Project Tiger 0.1.29's **Play together** puts testers on one shared server set. They see each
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
    listed in F10 > Tester > Fireteam, with Join and Ignore buttons. Joining gives the game the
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
- **Starting it**: in the launcher, Settings > Servers > **Play together (beta)**
  (`D1_LAUNCHER_PLAY_TOGETHER=1` in linux.env). Play (orbit) then starts `hosted together`.
  The release's `d1-linux.sh` has no `together` session on Linux yet, so the launcher's start
  script adds one: the session name, the relay's peer line (exporting `D1_NET_SELF` and that
  player's name) and the Windows launcher's message when the server can't do it. Missions and
  the Tower are unchanged.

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
- `D1_SDR_BITS=10` requests packed RGB10A2 with the sRGB nonlinear color space on
  a 10-bit SDR desktop. Gamma correction, FSR and overlay upload use the selected
  precision. The original display buffer remains 8-bit. The default and fallback
  are 8-bit SDR. Check the actual window format in the Vulkan startup log.
- On Wayland, `D1_SCANOUT_PACE=1` requests two fullscreen swapchain images
  so Vulkan image availability can pace direct scanout. With two images
  there is no extra sleep on focus loss. If the driver supplies more than
  two, a fallback spaces presents by one output refresh interval when
  focused and two when unfocused. Check the actual image count in the
  swapchain log. Windowed mode uses the usual image count without the
  fallback. This setting leaves simulation timing and the saved FPS cap alone.
  If Vulkan cannot supply an image within 100 ms during fullscreen scanout,
  the renderer requests a fresh swapchain and retries the pending frame once.
  Recovery is limited to one rebuild per second. A timeout never counts as a
  successful present. The `[present]` log separates acquisition from CPU overlay work.
- `[pacing]` reports successful host Vulkan present intervals over roughly 10 seconds.
  The 1% low is the reciprocal of the mean of the longest 1% of intervals. Long stalls count.
  The overlay uses a rolling history of up to 240 intervals under one second.
  At full history its 1% low reflects the two longest intervals in that history.
  `[pacing-detail]` counts intervals over 18, 20 and 25 ms and reports the standard
  deviation of intervals measured at Vulkan present entry and return. For intervals
  over 20 ms it also reports mean command CPU time, upload size, vertex and index
  buffer invalidations and pipeline wait time.
  `[pacing-path]` measures the interval between consecutive tagged flips at game
  submission (GNM) and at the video queue. For the worst interval, compare the
  gaps at submission, video enqueue, present entry and return to see where the
  spacing changed. Each number measures the distance between the same two frames.
  Missing or out-of-order timestamps invalidate the pair.
  The 1% low line ranks the same valid pairs independently at each stage. Compare
  GNM with video enqueue to see changes during recording, then compare readiness
  after acquire and UI preparation with return. The latter includes any pacing
  wait, lock contention, copy, submit and presentation. Different pairs can
  contribute to each low. The main `[pacing]` line still includes untagged frames.
  `[slow-frames]` totals pipeline waits, translation and uploads for those same flips.
  `[frame-work]` compares mean draws, upload volume and command thread CPU time per flip
  across the whole window and its slowest 1%. Use draw counts and bytes to check whether
  two runs had comparable workloads.
  `[slow-flip]` breaks down the longest interval and shows the work recorded for that flip.
  Both this line and the per-frame means in `[present]` split the wait for the renderer
  draw lock from the wait for the Vulkan queue lock. At a batch yield, a waiting
  presenter gets the draw lock before recording resumes.
  Recording can run ahead of presentation. Command buffer elapsed time includes translation,
  uploads and pipeline waits, so these numbers overlap. The upload timer excludes time blocked
  on pipelines when closing a pass. It still includes CPU preparation and command recording.
  The shader module log reports the excluded time as a subset of total pipeline waits.
  On Linux the command thread CPU
  time covers all work between queued flips and excludes time asleep or descheduled.
  This field stays zero without a dedicated Linux command thread.
  When Linux exposes scheduler statistics, `[frame-work]` also reports how long
  that thread was runnable while waiting for a CPU. Parentheses give valid samples
  over total flips. A zero with no valid samples means unavailable. This covers
  the entire interval between queued flips, including work outside command buffers.
- On Linux, `D1_GPU_SCHED_SPLIT=1` samples the command thread's scheduler counters
  again at the first command of a tagged submission. For the worst flip,
  `[frame-work]` separates elapsed time from game submission to first command
  and from there to video enqueue. The two runnable delays cover different
  boundaries. The first starts at the previous flip's scheduler sample and can
  include other work. The second ends before taking the video queue lock.
  The slowest 1% report gives mean runnable delays over valid samples only,
  with a count showing how many frames supplied both counters.
- `[frame-pattern]` compares each frame with the previous frame and with the
  frame two places back. Sustained alternation gives correlations near -1 and
  +1 respectively. A flat series reports zero. Check command CPU, draws and
  uploads alongside pacing and return intervals. Waits alone can alternate.
  `[frame-ticks]` compares consecutive views built on the same simulation tick
  with those built one tick apart, even without mouse movement. The log shows
  how many pairs were classified and how often adjacent pairs switched groups.
  Missing or zero ticks, clock resets, skips and window boundaries break the
  sequence. The tick identifies the view's clock sample, and does not measure simulation CPU time.
- With immediate presentation on Linux, the capped display timer can sleep for
  part of its final wait. The game checks the deadline for the last 500 microseconds.
  If a wakeup uses up that margin, the timer skips sleep for the next second's
  worth of eligible waits. `[pacer]` reports sleep counts, time asleep and late
  wakeups. Set `D1_PACER_SLEEP=0` to disable this. Uncapped frames never sleep here.
- `D1_PRESENT_PACE=1` enables experimental smoothing for capped, non-FIFO
  presentation on Linux. Early frames can wait after image acquisition and UI
  preparation, before taking renderer locks. The requested wait is limited to
  1/16 of a frame or 1 ms, whichever is shorter. Late wakeups trigger a one-second
  backoff. The estimate resets on cap changes and discontinuities. Queued frames,
  pipeline stalls and untagged flips skip the wait. Check `[present-pace]` and
  the pacing field in `[input-stages]` for added delay. Disabled by default.
- `D1_PRESENT_PACE=2` tracks game submission cadence and estimates how long
  work takes to reach the same pre-lock point. It lets late frames through and
  holds early frames for up to 1/8 of a frame or 2 ms, whichever is shorter.
- `D1_PRESENT_PACE=3` advances a separate delivery deadline by one frame period.
  It adjusts the margin using recent variation in frame readiness, up to 250 µs
  at 60 FPS. It shares mode 2's wait limit and skips the wait for late frames, queued work
  and pipeline stalls. A missed wake suspends pacing for one second.
  All modes can trade input latency for steadier delivery. The limit applies
  to the requested wait. Scheduler delays can make the actual wait longer.
  Compare missed wakes and maximum wait with 1% lows and software input latency.
- On Linux, `D1_READY_STATS=1` with `D1_PRESENT_PACE=3` compares each eligible
  frame's readiness after image acquisition and overlay preparation with the
  previous presentation target plus one period, before adjusting or sleeping.
  `[frame-ready]` groups successful presentations by on-time and late arrivals.
  A jump in game submission timing resets the prediction and gets a separate
  group. Queued frames, pipeline waits and frames without a prior prediction
  are excluded. These are software timings, independent of GPU completion and scanout.
  The command breakdown requires `D1_GPU_SCHED_SPLIT=1`. The guest breakdown
  requires a matching view and flip gate. Each reports its own sample count.
  Gate sleep is part of the gate duration. The diagnostic adds no waits.
- On Linux, `D1_FIRST_BATCH_US=1000` lets a capped renderer submit the first
  batch of draws at a pass boundary after 1000 microseconds of recording.
  The GPU can start those passes while the CPU records the rest of the frame.
  This is an optional threshold in microseconds, with at most one early split
  per flip. It requires a timeline semaphore and normal draw batching.
  Setting `D1_BATCH_DRAWS=0` disables both kinds of split. Capture, GPU
  profiling and synchronous command execution also disable the early split.
  Check `[draw] first batch` for cumulative submissions and skipped boundaries. Extra
  submissions can increase CPU overhead. Unset by default.
- On Linux, `D1_MOUSE_REFRESH=1` samples pending mouse motion again after
  the first-person view copy and before the world view is distributed. It
  requires capped rendering, first-person hooks and late latching. If the mouse
  lock is busy or the simulation has advanced, the original prediction stands.
  `[mouse-refresh]` counts changed predictions and fallbacks. Use
  `[input-latency]` to check the resulting software delay. Disabled by default.
- `[input-latency]` reports median and p95 software delay for first-person mouse look
  on Linux. Each sample starts at the SDL motion handler, follows the newest motion
  applied to the late camera view, and ends when Vulkan returns from presenting that
  frame. The two stage percentiles are independent. Read the total directly.
  Device polling, time before SDL handles the event, scanout and display processing
  are outside this measurement. A queued frame may still be replaced before scanout.
  Repeated motion timestamps and unmatched frames are skipped. Zero samples provide
  no latency estimate. Check the `[interp]` timing line at startup and move the mouse
  in first person with late latching enabled.
- `[input-stages]` follows the same flip from the late view to the return from
  presentation. The first line gives means for samples with a complete timeline.
  The second follows the single slowest view-to-return sample. Work queue time
  includes earlier command buffers ahead of the flip. Video queue time includes
  waiting for the presentation thread. These are host timings, so GPU work may
  overlap them. A missing stage excludes that sample from the breakdown only.
- On Linux, `[input-guest]` breaks down the time from the late view to the game's
  GNM submission on build 56578. X and Y are the game's render jobs. Queue time
  starts when the game publishes the flip record and ends when its consumer
  takes it. The counter gate follows dequeue. The mean and the slowest complete
  view-to-GNM sample use only frames with all markers in order. Check the
  coverage count before interpreting them. Time before the prior Y6 tail is
  already included in the X5 to X6 interval. A newer view built before submission
  indicates overlapping work. It does not establish how long a frame was visible.
- On Linux build 56578, `[input-gate]` reports how much of the X5 to X6 interval
  overlaps the previous flip's counter wait and how much of the current wait the
  game spends in sleep calls. The prior flip is matched by submission, counter
  address and target value. For matches flushed before the wait, the log splits
  time into consecutive stages from GNM submission through the first command
  buffer, end-of-pipe decode, flush return and the start of the wait. The interrupt
  split covers a single timeline interrupt observed during the wait and separates
  event delivery from the subsequent counter check. Busy timing locks can leave
  gaps in this breakdown. Neither decode nor flush return establishes when the
  GPU wrote the counter. A graphics interrupt
  prompts a recheck of the game's counter within the original sleep deadline.
  The guest still checks the counter before submission. Set `D1_SUBMIT_WAKE=0`
  to compare with the original sleeps.
- On Linux, `D1_LATE_EXTRACT=1` experiments with sampling the camera and mouse
  later during uncapped, immediate presentation. With native mouse look active,
  two consecutive world frames that slept on the counter can defer the next
  X2 view build. The scheduler reserves time for extraction and can wake early
  when the previous flip clears its counter check. This is off by default and
  inactive with a display cap. Compare `[extract]` waits alongside input latency,
  throughput and frame pacing in the same scene.
- `D1_LATE_EXTRACT=2` also accounts for the time between the previous graphics
  submission and the game observing its completion counter. Two consecutive
  sleeping waits must match the submission, counter address and target value.
  The scheduler subtracts the slower measured frame preparation time from the
  shorter interval. It can use up to two thirds of the remaining time to sample
  the view later. Both waits together request at most half a simulation tick.
  This experiment can reduce input age at the cost of throughput if the next
  frame takes longer to build. Check `[extract]` for holds after the counter
  became ready and how often they exhausted the reserve. The same restrictions
  as mode 1 apply. Leave the variable unset to disable both experiments.
- `[interp]` counts moving particle attachment positions blended across simulation ticks
  and the number of eligible samples, including stationary ones. Build 56578 uses the
  camera packet's fractional tick on the extracted copy. Multi-point and double-buffered
  systems keep their original transforms. Set `D1_NO_EMITTER_INTERP=1` to compare.
- `[draw]` counts whole-image barriers saved when successive color writes target
  disjoint array layers. Sampling, copies and reuse of a layer still synchronize.
- `[draw] target sampling` counts color target transitions that wait only at the
  fragment shader and later reads that need a wider visibility scope. This lets
  vertex work proceed while earlier color writes finish. Set
  `D1_WIDE_SAMPLE_BARRIERS=1` to include vertex shaders in the initial dependency.
- `[draw] depth sampling` counts fragment-only transitions for depth targets outside
  the attachment set, subsequent scope widenings and draws sampling native stencil
  when every active stencil operation keeps its value. `D1_WIDE_DEPTH_BARRIERS=1`
  restores the wider dependency for depth alone. `D1_WIDE_SAMPLE_BARRIERS=1`
  covers both color and depth. `D1_CONSERVATIVE_STENCIL=1` treats nonzero stencil
  write masks as potential writes even when all operations are KEEP.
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
- `src/input.c`: SDL3 window, keyboard/mouse/gamepad to PS4 pad
- `src/gpu_capture.c`: frame capture (F12)
- `src/gcn.c`: GCN decoder and disassembler
- `src/gcn_translate.c`, `src/spirv.c`: GCN to SPIR-V shader translator
- `src/vk.c`: Vulkan device, window presentation, guest memory import
- `src/render.c`: renderer front end (live shader translation, logging for the next steps)
- `src/draw.c`: draw execution (targets, pipelines, descriptors, GCN state -> Vulkan)
- `tools/`: gcndis, gcnxlate, xlate_vktest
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
  samples that image, so post-processing works. A failed target lookup is retried on the
  next draw. The target resolution log counts draws with failed lookups separately from
  draws with no bound target and draws with outputs disabled. A partial failure can
  still leave a drawable attachment. Unbound draw counts distinguish disabled
  formats from missing addresses for both color and depth.
- **Other textures** are read from game memory, untiled on the CPU and uploaded (BC formats stay
  compressed). Each sampled image contains only the mip levels and array layers
  its view exposes. Changes to sampling hints reuse the upload. Depth modes 0 through 5 and display modes 9 and 10 use the Liverpool tile
  equations. Thin modes 13 and 14 retain the optimized untiler. Synthetic address tests
  cover these layouts. The minimap and HUD still need in-game verification.
  Known CPU and GPU writes invalidate overlapping uploads even when their sampled
  checksum stays the same. The CPU fills staging space before closing the previous pass
  so pending builds can run during untiling. Transfers stay outside the render pass.
  A full staging ring and spill pool allow one retry per draw.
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
    D1_VK_TEST=1       the CPU paints a moving test pattern into each display buffer before it
                       is shown (checks game memory -> Vulkan -> window)
    D1_VK_DEVICE=name  pick a GPU by part of its name
    D1_TEX_CENSUS=1    log which texture formats and tile modes the game uses (slower)
    D1_NO_XLATE=1      skip live shader translation (and drawing)
    D1_NO_DRAW=1       translate shaders, but don't execute draws
- `D1_NO_SHADOW=1`: no private copies of descriptor tables (orders the writes on the GPU instead; slower).
- `D1_GPU_SYNC=1`: run submitted command buffers on the game's thread instead of the GPU thread.
- `D1_NO_PIPELINE_CACHE=1`: don't load or save compiled pipelines in `~/.cache/d1native/pipelines.bin`.
- `D1_TEX_FILL=r,g,b,a`: colour (0..1) of the stand-in for textures that can't be read (default 0.5,0.5,0.5,1).
- `D1_NO_TEX=1`: don't read textures from game memory (everything uses the stand-in, as before).
- `D1_HLE_TRACE=1`: every X press writes a `[trace]` report to the log 6 s later, listing the system functions the game started calling after the press (for finding what a menu action waits on). Costs some frame rate.

- `D1_CAPTURE_ALL_TEX=1`: a frame capture (F12) saves every texture the frame samples (up to 1 GB), not just a few of each kind. Captures stay on your machine.
- Vulkan validation: with `vulkan-validation-layers` installed, `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation` makes the driver report misuse in the log (slow; for diagnosis only).
- `D1_TEX_BUDGET_MB=n`: GPU memory for textures before the least recently used are dropped (default: about three quarters of the GPU's memory after leaving 1.5 GB free, between 1 and 6 GB).

## Frame capture (graphics groundwork)

Press **F12** in the window to capture the next frame's GPU work, or set `D1_CAPTURE_FRAME=N`
to capture frame N. Captures go to `~/.local/share/d1native/captures/<time>-f<frame>/`
(or `D1_CAPTURE_DIR`):

- `summary.txt`: packet counts, the frame's passes (render-target changes) and shader counts
- `draws.txt`: every draw and dispatch with its shaders, user data, render targets, depth and viewport
- `shaders.txt` and `shaders/`: every shader the frame used, as the game's GCN binaries
- `streams.txt` and `streams.bin`: every command stream, raw
- `targets/*.alpha.pgm`: the alpha channel of each colour snapshot
- `targets/*.stencil.pgm`: the 8-bit stencil of each depth snapshot, raw values at full size
- `D1_STENCIL_ONES=1` (test only): shaders that read the stencil as a texture see every bit
  set, to tell a wrong stencil apart from a wrong light
- `D1_NO_DIRECT_DS_COPY=1` forces the staging buffer path for transfers between
  color and depth or stencil. With Vulkan maintenance8 enabled the renderer copies
  supported format pairs directly. Other pairs and older drivers keep the buffer
  path. The depth/stencil transfer log estimates the skipped staging reads and
  writes from the copy extents. It does not measure physical memory bandwidth.
- `D1_FULL_TARGET_COPIES=1` refreshes the entire cached region and stencil images
  and restores alias copies before full depth clears. By default the renderer
  tracks writes to each aspect and copies only the affected rectangle. New images
  and gaps in write tracking still require full copies. The `[draw] target copies`
  line counts refreshes skipped or narrowed and estimates the copy payload saved.
- `D1_CAPTURE_COUNT=N` (up to 16): F12 records N frames in a row, one folder each
- `D1_NO_WRITEBACK=1`: don't copy linear render targets back into game memory
- `D1_NO_HUGEPAGES=1`: don't ask for 2 MiB pages for GPU memory (each GPU submission then costs
  the graphics driver several milliseconds of page checks)
- `D1_NO_AUDIO=1`: no sound (the game's audio output becomes a silent sink, as before)
- `D1_NO_TEX3D=1`: don't upload 3D (volume) textures; shaders see a grey stand-in, as before
- `D1_SYNC_IRQ=1`: at each end-of-frame interrupt, the GPU thread waits for the GPU before going on
  (the old way). By default the interrupt is raised by a separate thread once the GPU is done, and
  the GPU thread records the next frame meanwhile.
- `D1_SYNC_PIPELINES=1`: build each new pipeline on the GPU thread when a draw first needs it (the
  calling thread waits during compilation). By default two to four workers can compile
  independent pipelines concurrently. Where the pipeline state is already known,
  compilation starts before texture binding, including for full-size 2D target samples
  that cannot require a crop variant. After a miss the renderer checks for unfinished
  jobs every 256 draws. While a job is outstanding it can prepare up to 2048 draws
  within the same pass, then records them in order before a clear or pass end. Capture and
  full GPU profiling keep immediate binding. Cold compiles can still stall a frame.
  `[draw] pipeline overlap` counts groups with multiple pending jobs.
  The renderer shares a Vulkan module across byte-identical translations while keeping
  guest descriptor metadata separate. The shader module log counts these reuses.
  The four most recently resolved pipelines are referenced directly in the
  renderer's table. Growing the table clears those references. Comparisons
  include the shader handles and all pipeline state, excluding tail padding.
  Worker builds and first-use waits are also split by colour, colour with depth and
  depth-only passes. Wait times include joins on unfinished replay jobs.
  `[draw] pipeline lookahead` reports groups extended beyond the first checkpoint,
  extra draws and jobs, time spent before draining, and how often the queue filled.
  This time includes preparation and does not measure time saved. The slow-flip log
  includes time blocked on pipelines for the longest present interval.
  Depth-only draws omit the pixel stage when it cannot discard pixels or write depth.
- Linux remembers up to 2048 pipelines that took at least 1 ms to build or made a
  draw wait at least 1 ms. Learning includes synchronous driver time for cache
  probes and fallback builds. The log separates that time from worker waits.
  Replay and learning each have a 96 MiB recipe budget
  with a limit of 1 MiB of shader code per pipeline. The reader accepts both
  v1 and v2. Earlier v2 readers stop at their own size or record limit.
  New saves store identical shader code once per
  stage and reference it from later recipes. The prewarm log reports the number
  of saved recipes, their file size, the space saved by sharing and how many
  candidates the save skipped for space. Skipped candidates may include duplicates.
  On later launches one background worker starts replay, with a second helper on
  systems with at least eight logical CPUs. A draw during cache loading can build
  its own pipeline without cancelling unrelated work. The prewarm log counts ready
  hits separately from builds still running when requested. When space is tight,
  previously used recipes alternate with newly learned waits. An exact match requested
  before its replay starts counts as used even if the driver satisfies it immediately.
  Builds that finished
  while the renderer did other work have lower priority than visible stalls.
  A match requires identical pipeline state and translated shaders.
  The first encounter can still stall. The private local file
  `pipelines.bin.warm` sits beside the driver cache and includes translated SPIR-V.
  Keep both files local. `D1_NO_PIPELINE_PREWARM=1` disables replay and learning.
  The synchronous and no-cache modes also disable prewarming. During play the renderer
  saves the driver cache after successful builds that allowed compilation. Cache hits
  alone can wait until exit.
- For comparisons, keep the same Vulkan device, driver and enabled features.
  The startup `[vk] pipeline cache` line includes the cache UUID and maintenance8
  setting. A matching UUID and a large file can still accompany recompilation
  after a feature change. Check `[draw] pipeline cache feedback` for application
  cache hits among valid driver reports and for probes requiring compilation.
  Linux allows one writer per cache directory. Other instances can read the
  cache. New saves include a size and checksum where extended attributes are
  supported. If the driver returns a smaller cache, the previous file is kept
  locally as `pipelines.bin.previous`.
- `D1_SYNC_SHADERS=1` disables paired shader translation. On multicore Linux hosts, when
  both stages need translating, a worker can start the pixel shader alongside the vertex
  shader. For indirect images the renderer checks the worker's assumed image types
  against live descriptors and retries mismatches synchronously. Guest descriptor
  reads and shader publication stay on the renderer thread. Translation completes
  before the draw reaches pipeline creation.
- Linux can reuse shader dataflow analysis across launches when `libxxhash.so.0` provides
  XXH3. The private file `d1native-translation/analysis.bin` under the user cache directory
  holds up to 16 MiB of analysis results. The renderer still decodes instructions, resolves
  live descriptors and generates SPIR-V. The translation analysis log separates disk hits
  from total hits. Set `D1_NO_TRANSLATION_CACHE=1` to disable learning and reuse.
- `D1_TEX_WORKERS=0|1|2` sets the number of Linux helpers for large tiled texture uploads.
  The default is one on hosts with 4 to 7 logical CPUs, two with 8 or more, otherwise zero.
  Helpers reuse an existing private DMA snapshot or read a copy of complete tile rows
  (up to 32 MiB of reusable storage). They finish before the renderer submits the
  upload. Zero keeps detiling on the renderer thread.
  Aligned thin textures can use streaming stores on SSE2. Large elements with complete
  cache lines can bypass the worker snapshot and write directly into the staging buffer.
  A full staging ring first reclaims completed timeline submissions. A burst can use
  up to one additional ring of mapped pages across all in-flight batches. The slow-flip
  log separates overflow bytes from uploads deferred after exhausting that space.
  Run `make check-pacing` from `native/` for synthetic renderer tests with Vulkan headers.
- The command processor handles short shader and context register writes together.
  It still checks register bounds, tracks pixel shader input changes and honors
  waits between the constant and draw engines. After `make check-pacing`, run
  `build/gpu_commands_test --bench` for synthetic command streams with a stub
  renderer. The timings cover thread CPU time, excluding Vulkan work.
- The renderer can postpone starting a pass when a previous use of that target
  and pipeline needed a texture transition after the first few draws. It can
  also postpone a full depth-only clear. Compatible texture transitions then
  run before the pass starts, keeping the draws in their original order.
  `[draw] pass reuse` counts avoided splits, their render areas and the draws
  queued at pass start. The pixel count describes render areas, not memory
  traffic saved. Set `D1_NO_PASS_MERGE=1` to disable this optimization.
- Repeated taps on the same cropped image in one shader block can share the
  crop rectangle. The first tap checks the mask before loading the rectangle.
  Each tap still uses its own coordinates and gradients. `D1_NO_CROP_REUSE=1`
  restores separate checks and loads. Switching can require compilation of
  affected shader variants on first use.
- `D1_NO_FLATTEN=1`: shaders read descriptor tables from game memory through per-dump copies (the
  old way). By default each draw copies just the table entries its shaders load (as shadPS4 does);
  buffers in command streams or in table-dump memory are copied when the draw is recorded.
  Compatible loads share a table lookup within a draw. Each draw rereads the guest
  data and checks the full bytes and dependencies before reusing a block in its
  batch. A CPU buffer holds the original descriptor words for comparisons,
  up to one shadow slot (16 MiB). This avoids reading GPU-mapped memory and
  allocating storage per entry. Clearing the 16 KiB index once per active
  batch can cost more for very small batches. Active command-stream buffers
  bypass the V# lookup, so a lower V# hit count alone does not indicate more copies.
- `D1_FLAT_DUMP=copy`: with flattening, also keep a private copy of every table dump and point
  user data at it (the old way; slower). `D1_FLAT_DUMP=copy-noredirect`: the copies without the
  pointing (a diagnostic). `D1_FLAT_DUMP=0`: don't track table dumps at all (the title screen breaks).
  By default each dump's place is remembered; a buffer a draw reads there is copied at the draw,
  and a dump that user data points at is copied once, when the first draw points at it.
  The renderer checks the latest pending dumps first. The `[draw]` log reports how often
  this avoids updating the full index. A page filter skips VRAM overlap scans only when
  it rules out every page in the range.
- When a write invalidates several cached vertex or index buffer spans, the renderer
  compacts their sorted index once for the range. It keeps the index order across
  hash table rebuilds. GPU storage remains unavailable for reuse until the last
  submission that referenced it has completed.
- `D1_SHADOW_SCALE=1` keeps the original directional shadow map dimensions and 3×3 filter.
  The fit still uses finer scale steps and whole-texel snapping where supported.
  Add `D1_SHADOW_FILTER=0` to keep the original fit at native resolution.
  The default (`2`) doubles each dimension after the renderer has matched a complete
  fit, depth clear and shadow filter pass. It enables the game's scale and texel snapping
  and updates the filter grid in private per-draw constants. This costs four times the
  depth texels and can increase GPU time. The renderer keeps native sizing when descriptor
  copies or flattening are unavailable. Look for `[shadow] directional depth` in the log.
- Doubled directional shadows use quarter-octave scale steps and whole-texel origin snapping.
  The filter transitions from the original 3×3 tent to a 5×5 tent when the fitted
  texel footprint exceeds the depth comparison width. This adds texture reads on
  coarse cascades. `D1_SHADOW_FILTER=0` keeps the previous power-of-two scale steps
  and 3×3 filter at the selected map resolution. This fallback also applies when
  the extended push constant layout is unavailable or UV cropping is disabled.
- `D1_SHADOW_PROF=1` logs Vulkan timestamps for directional depth passes at the selected
  shadow scale. Compare `[shadow-prof]` intervals with similar pass and draw counts in
  the same scene. The timing excludes the later shadow filter.
- `D1_GPU_PROF=sample` times one randomly selected pass per group of 16, across frame
  boundaries. It uses the same completion timestamps and pipeline settings as
  `timing` and takes precedence over `D1_SHADOW_PROF`. The `[gpu-sample]` log scales
  each bucket's sampled time by 16 to estimate milliseconds per frame. Use several
  intervals to rank frequent passes. Rare passes can be missed, and GPU work can
  overlap between passes. The detailed table tracks up to 1024 combinations of
  first pixel shader, target dimensions and format per reporting interval.
- `[gpu-display]` reports GPU completion intervals for VideoOut compute and the
  final transfer, grouped by direct, gamma and FSR paths. It samples every 16th
  frame in `sample` mode and every frame in `timing` and full profiling modes.
  These intervals can include waits for rendering or the window image. The
  profiler reads completed slots after their ordinary frame fence.
- With `sample` or `timing`, `[gpu-passes]` includes every valid timestamp pair,
  even if the detailed table filled up. It separates passes with no draws,
  depth-only draws, one draw with color attachments and multiple draws with
  color attachments. Counts are actual observations. Only the time estimate
  is scaled in sampling mode. A single draw can cover any part of the target.
- `D1_GPU_PROF=timing` measures all render passes with Vulkan completion timestamps.
  It keeps normal pipeline creation and draw batching. The first pixel shader labels
  each pass, which can also include other shaders. Compare similar scenes with the
  same mode, since queries can affect throughput. `D1_GPU_PROF=1` uses the full
  profiler, which measures from the top of the pipeline and requests executable
  statistics when supported. This can cause pipeline cache misses. Both modes
  take precedence over `D1_SHADOW_PROF`.
- `D1_RESOLUTION=1440p` (or `4k`): the game renders at 2560x1440 (3840x2160) instead of 1920x1080.
  The game sizes its display buffers, full-screen targets and memory pools from a few constants
  in the eboot (the places the Project Tiger shadPS4 fork changes); each is checked for the
  shipped value first, and with any mismatch nothing changes. Applies from the start of the game.
  4K needs more GPU memory and is the less tested of the two.
- `D1_CRASH_GUARDS=0`: leave out the null-pointer guards in the entity-bucket update loop (eboot+0x4cd7ea, a mid-mission crash with fault address 0x8) and the two handle-slot lookups that share its pattern (eboot+0x336b67, eboot+0xd2348). With them on, a null entry is skipped the way the game skips an empty one; the log says `[guard] ... caught a null pointer` when one fires.
- Queued render jobs in 56578 check the resolved object's full handle before
  reading its transform. An empty or recycled table slot skips just that entry.
  The guard log counts stale handles. `D1_CRASH_GUARDS=0` disables this check.
- Ground probes: by default every character ground probe casts at once instead of spawning a background job (a job that finished late wrote into a recycled record: crashes at eboot+0xc5a2a9, +0x4d2ebf, +0x20f30c). `D1_GROUND_CAST_INLINE=0` keeps the jobs; a guard on the late store (eboot+0x20f34f) stays on with `D1_CRASH_GUARDS`.
- GPU memory from the graphics driver: the Vulkan device is made before the game's first direct-memory map, and every direct map is allocated by the driver (CPU-cached system memory, exported as a dma-buf and mapped at the game's address). The game's own memory imported into Vulkan (the old way) made the amdgpu kernel driver re-walk all ~3.4 GB of it on every GPU submission. The log says `[vk] the game's GPU memory comes from the graphics driver` and `[vk] guest GPU memory: N maps (X MiB, Y MiB of it driver memory)`. `D1_DMEM=host` goes back to the old way; so does a driver that can't export dma-bufs, or a failed check of the first map (each logged).
- GPU memory in 2 MiB pages (only with `D1_DMEM=host`): the graphics driver re-checks every page of the game's GPU memory on each submission, so every minute the log reports how much of it sits in 2 MiB pages (`[mem] GPU memory: ...`). Below 80%, d1native gathers it into 2 MiB pages in the background (MADV_COLLAPSE, Linux 6.1+; at most every 5 minutes). `D1_NO_COLLAPSE=1` leaves it alone.
- `D1_FPS=N` (30..240): the game's frame rate, set at boot. Without it the patch file decides (60 with the lab-orbit 60 Hz patch, 30 without). Above 60 the 60 Hz patch's 60 fps cap on the present deadline is undone. The log shows `[rate] frame rate N` at start and, every 10 s, `[rate] last 10 s: ... frames/s, the engine at N ticks/s took X a second, game time Y x real`: game time below 1.00x means the engine can't simulate that many ticks a second there and the game runs in slow motion.
- `D1_TEST_PUSH=1` (lab): 40 s after the game registers its web API push callbacks, hands it a friend push and then a presence push from a made-up friend, to exercise those callbacks when nobody else is online.
- `D1_FPS_GUARD=1` / `0`: when game time falls below real time, lower the rate to what the engine achieves, and try higher again after 10 s at real time. On by default above 60, off at 60 and below.
- Rules the game counts in 30 Hz ticks are scaled to the rate (on by default; `D1_RATE_RULES=0` leaves them alone): the jump's hold boost and its 10-tick press buffer (at 60 a normal press jumped 15-19% higher than on PS4), the ground window after leaving a ledge, and weapon shot intervals at rates that aren't multiples of 30. `D1_RECOIL_FIX=0` keeps the recoil the 60 Hz patch gives (about double the PS4's).
- `D1_FLIP_IMMEDIATE=0`: present on a fixed 60 Hz timer as before. By default each frame is presented as it arrives, so the game's own pacing reaches the screen (the timer was 60.00 Hz against the game's 59.94, which dropped a frame every ~17 s, and capped every rate at 60).
- `D1_FSR=0`: turn off FSR 1 upscaling. By default, when the window (fullscreen on a 1440p monitor, say) is larger than the game's 1080p picture, the picture is upscaled with AMD FidelityFX Super Resolution 1 (EASU edge-aware upscale, then RCAS sharpening) instead of a plain smooth stretch. `D1_FSR_SHARPNESS` sets the sharpening in stops: 0 is sharpest, 0.25 the default, 1-2 softer. The log shows `[vk] swapchain WxH` and `[vk] FSR output WxH` when it is in use.
- `D1_FULLSCREEN=1` (any value but 0/false/no/off/windowed, so the launcher's `borderless` works; `D1N_FULLSCREEN` is the same setting under its own name): start in fullscreen (borderless, at the desktop's resolution). **F11** in the
  window switches between fullscreen and a window at any time. The picture is scaled to the
  window, keeping its shape (black bars if the shapes differ).
- `D1_NO_DEPTH_BOUNDS=1`: leave out the depth bounds test (the game limits its lights to a depth range
  with it; without it, light and shadow show as rectangles).
- `D1_SPARROW_GUARD=0`: leave out the guard for the null write at eboot+0x7423df when a Sparrow is
  summoned (found by the Project Tiger shadPS4 fork; on by default for build 56578).
- `D1_SYNC_DMA=1`: DMA copies (the game's GPU memory copies and fills) stop and wait for the GPU,
  then run on the CPU (the old way). By default they run on the GPU in order with the draws; the
  `[draw] DMA copies:` line in the log counts them.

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
- Straight-line shaders become straight-line SPIR-V. Shaders with branches run as a block
  dispatcher (a loop around a switch), which handles any control flow.
- The fetch shader is inlined at its `s_swappc`.

Tools:

    ./gcnxlate <capture>              translate every shader, write <capture>/spirv/*.spv,
                                      and check each one with spirv-val (Fedora: spirv-tools)
    GCNX_COLF=5 ./gcnxlate <capture>  set SPI_SHADER_COL_FORMAT for captured pixel shaders
    make check-xlate                  run all synthetic Vulkan pixel tests, including
                                      64-bit shifts, half rounding and packed exports
    make xlate_vktest && ./xlate_vktest
                                      draw with hand-written GCN shaders on your GPU and
                                      check every pixel (needs vulkan-loader-devel)
    XLATE_EXPORT=5 ./xlate_vktest    test UNORM16 exports (4 for FP16, 6 for SNORM16)
    ./xlate_vktest <capture>          build a Vulkan pipeline from every captured shader
