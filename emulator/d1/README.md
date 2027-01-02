# shadPS4 for Project Tiger

This is the shadPS4 build the [Project Tiger](https://github.com/p3n1cillin/project-tiger-source)
project uses to run Destiny (PS4, CUSA00219, build 56578 / 01.33) against its own servers. It is
upstream shadPS4 **v0.19.0** ("tagged 0.19.0 release") plus the commits
on the `d1` branch and a few later upstream fixes picked onto it (the "Upstream" rows below). Everything here is GPL-2.0-or-later, like upstream.

Nothing in this repository is game data. You need your own legally dumped copy of the game and
your own console's system modules; see "What is not here" below.

## The changes

Each change is a commit on `d1` (most arrive as a numbered pull request), with the reason in its message (`git log e3f60ad4..d1`, the "tagged 0.19.0 release" commit).

| Area | Commit subject | Why Destiny needs it |
|---|---|---|
| Networking | net: a real guest address, and TCP sendmsg/recvmsg on Windows | The stock IP probe yields 127.0.0.1 in a contained lab, which Destiny rejects; multi-buffer sends on TCP silently sent 0 bytes on Windows and the client's network job spun until it halted. |
| shadNet | shadnet: retry the startup probe and allow 10 s per attempt | Under boot load the 3 s probe sometimes missed the local server's handshake and disabled networking for the run. |
| CPU | cpu_patches: do not JIT-decode an unreadable guest address | About half of world loads crashed inside the instruction decoder. |
| Shaders | shader: V_CMP_CLASS_F32 with a single NaN kind | Destiny's shaders test QuietNaN alone, which hit UNREACHABLE. |
| Graphics | texture cache: Destiny's colour-grading LUT keeps all its slices | Without it, shadows are crushed and blue-tinted and lit areas blow out (the whole look of the game depends on this LUT). |
| Audio | audio: D1_AUDIO_TAP writes the game's own audio for recordings | Progress clips carry game audio only, never a microphone. |
| Frame rate | D1_FPS holds Destiny's frame rate at a setting, guarded to real time (and follow-ups: tick limit, uncapped probe, time scale) | The game's simulation runs at a fixed rate; holding a chosen rate without it running fast or slow needs the clock's ticks and time scale set together. |
| Frame rate | D1_FLIP_RATE overrides the title's requested flip rate | Destiny asks for a 30 Hz flip; this lets a 60 Hz display show every vblank. |
| Frame rate | d1: uncapped frame rate above a fixed 60 Hz simulation (D1_INTERP, D1_FLIP_IMMEDIATE) (#39) | Renders above the simulation rate without speeding the game up. |
| Frame rate | d1: the jump's hold count, buffer and curve sampling follow the rate (and the airborne ground window, hold boost) | Jump height and feel stay the same at any frame rate. |
| Frame rate | d1: in-game video settings, jump and rifle timing at any rate (#6) | The F10 video panel, and weapon timing that follows the rate. |
| Frame rate | d1: recoil above 30 fps and an opt-in item cap (#67) | Weapon kick matches the 30 fps game at higher rates. |
| Frame rate | d1: the launcher's max fps caps presents with frame smoothing on (#91); d1: one frame-rate counter while D1 video is on (#92) | The launcher's fps limit holds with smoothing, and the stats overlay shows a single counter. |
| Wide views | d1: wide views: a 2048-high view follows a taller render height too (with D1_TRACE_WIDTH and D1_TRACE_COVER diagnostics) | Views fixed at 2048 pixels otherwise stay small when the render size is larger. |
| Input | d1: D1_MOUSE_CURSOR, D1_MOUSE_LOOK, D1_MOUSE_BUTTONS | The PC mouse moves the menu cursor, turns the camera and presses buttons. |
| Input | d1: D1_KBM feeds the engine's own PC keyboard layer; D1_KBM_MAP rebinds it | The engine already has a keyboard layer; it is filled in and can be rebound. |
| Input | d1: keys pressed after a mouse click reach the game with the PC layout (#20) | Keyboard input kept working after a click. |
| Input | d1: contributor fixes (cursor under the pointer, engine-following frame guard, keyboard prompts) (#25) | Contributor fixes to the mouse cursor, frame guard and keyboard prompts. |
| Input | d1: mouse fixes: menu cursor at screen edges, aim latch, chorded buttons (#41) | Menu cursor, aim and chorded buttons behave with a mouse. |
| Input | d1: F presses L1 and R1 together for Super (#65) | Super needs both buttons at once. |
| Input | d1: Backspace skips cutscenes in the PC layout (circle), and the controls list says how (#60) | Cutscenes can be skipped from the keyboard. |
| Input | d1: pass keys through overlays with D1_VIDEO=0 and guard null Sparrow write (#43) | Keys reach the game through overlays; a null component write no longer crashes. |
| Input | d1: AMD block-format fallback, stale-node guard, master volume, no input while unfocused (#56) | Window focus no longer sends input to the game; AMD cards get a texture format fallback; a stale-node crash guard. |
| Input | d1: PC client: fatal-path stability, hitch halt knob, audio sync, PC layout with raw mouse look (#9) | The PC keyboard-and-mouse layout and host-paced audio. |
| Input | d1: play trace recorder and replay, Linux/macOS mouse, F1 test teleport (#54) | Repeatable input for testing, and the mouse on Linux and macOS. |
| Input | video: implement IsReadablePtr on Linux so the FOV slider works (#57) | The field-of-view slider works on Linux. |
| Settings | d1: F10 settings panel with tabs: field of view, FSR, mouse, key rebinding, stats overlay (#35) | Video and input settings in the game. |
| Settings | d1: maintenance notice over the game, and a Tester tab in the F10 panel (#74); d1: a Report a problem button in the F10 panel (#76) | The launcher can show a notice in game, and testers can send a report with a screenshot. |
| Settings | d1: the network settings live in the Network section (#28) | Network keys sit in the Network section of the config. |
| Settings | d1: Discord presence status file, 01.33 display version, guest signal frame and guest fault logging (#29) | Project Tiger's Discord presence shows the mission; the game reports 01.33; guest signal handlers and faults are logged. |
| Settings | discord: D1_DISCORD shows a Project Tiger presence (#27) | Discord rich presence for the project. |
| Networking | d1: contained network, so play on our servers needs no network setup (#32) | The emulator reaches one local relay and nothing else, with no adapter or hosts-file change. |
| Networking | d1: D1_NET_DIAG logs each socket's receive and send activity; it keeps the socket error code its callers read | Diagnoses network jobs that stall. |
| Networking | d1: flush the log right after the contained network lines (#42) | The contained-network lines survive a crash. |
| Networking | d1: contained network moves guest ports below 1024 by D1_NET_LOW_PORT_OFFSET (Wine/Proton) (#49) | Low guest ports cannot be bound without privileges there. |
| Networking | d1: contained network: use another host port when one is taken (D1_NET_MOVED_PORTS) | Another program on a player's PC can hold a port the relay needs (8080 mostly). |
| Networking | net: contained network on 127.0.0.1 with a host-port allow-list (Macs) (#66) | macOS has no extra loopback addresses by default. |
| Networking | net: fireteam invitations and an address per player (#77); d1: an invitation is a corner notification, then the game's own dialog (#83); d1: teleport works for a fireteam guest too (#82) | Fireteam invitations and joining work in the contained network. |
| Networking | d1: fstat falls back when the host handle query fails (Proton start fatal) (#61) | Start-up failed under Proton. |
| Networking | np_party: log the party callback stub once (#94) | Stops a repeated log line. |
| Stability | fiber: end a new fiber's frame-pointer chain with a zero record (the 0x5d3c0 crash) (#26) | The game's call-stack capture ran off the end of a fiber's stack. |
| Stability | d1: an exiting thread keeps its stack until its host thread has ended (#33); d1: a log file that can't be opened no longer aborts shadPS4 (#36) | Two host crashes. |
| Stability | d1: an unhandled fault writes d1_crash.txt with the faulting thread's stack (#40) | Crash reports carry the stack. |
| Stability | d1: guard null entity-bucket pointer at eboot+0x4cd7ea (#45); null guards for the handle-slot crashes at eboot+0x336B67 and +0xD2348 (#55) | Crashes in the game's entity and handle code. |
| Stability | d1: frame-rate guard skips game pointers that aren't mapped (#48); guard the title's call-stack capture across host frames (#50); expand guest-fault thread and queue diagnostics (#51) | Crashes and diagnostics in the frame guard, call-stack capture and guest faults. |
| Stability | d1: crash guards (handle unhook, cast out), ImGui input lock, hidden start (#59); crash guards for the European and Japanese versions (#84) | More crashes in the game's own code, in every region's build. |
| Stability | d1: the D1 fixes for every known Destiny 1 region, gated on the 56578 executable (#30) | The fixes apply to each region's executable. |
| Stability | d1: cast character ground probes at once, no background job (#73) | A physics job was a source of stalls. |
| Stability | tests: skip bind-to-any where the third loopback address is missing (#72); d1: teleport: read and write game memory on Linux (#71) | A test skip, and the F10 teleport on Linux. |
| Graphics | d1: a guest stencil clear honours the stencil write mask (D1_STENCIL_CLEAR_MASK) (#16) | The sight reticle. |
| Graphics | d1: real occlusion queries behind D1_OCCLUSION (#14), counting only the draws inside a query (#15), occlusion queries stop holding up the frame (#85) | Lens flares and glare no longer show through walls, without a GPU wait on every query. |
| Graphics | d1: a 2D array copied into a volume writes only its own slices (colour-grading LUT) (#37) | Completes the colour-grading LUT fix. |
| Graphics | d1: 8-bit sRGB images stored as Unorm with shader-side conversion (NVIDIA) (#38) | Some NVIDIA drivers mishandled the format. |
| Graphics | d1: D1_ANISOTROPY=N forces anisotropic filtering on mipmapped textures (#34) | Sharper textures at an angle. |
| Graphics | d1: lens flare counts no longer stop the frame (#89); d1: the Director's map is right above 1080p (#88) | Frame stalls and the map's size above 1080p. |
| Graphics | d1: a slice set without a record has an empty content mask (#79); d1: name the picture copy in the crash file (#78); d1: a vertex input the mesh does not have no longer loses the GPU (#80); d1: name the draw that lost the GPU, and end instead of freezing (#81) | GPU-loss crashes and their reports. |
| Performance | d1: cheaper per-draw CPU path (D1_DRAW_STATS, D1_DRAW_FAST, D1_GPU_WAIT_YIELD) (#7) | Less CPU time per draw. |
| Performance | d1: speed-ups, scope zoom, Exit game, unlock-flag probe (#58) | Faster drawing and a game-exit button. |
| Performance | vulkan: an option to build pipelines in the background (#86) | Pipeline compiles no longer freeze the frame. |
| Performance | build: Windows builds use a recorded speed profile (#87) | Profile-guided Windows builds. |
| Audio | d1: the audio tap writes silence for gaps so it tracks wall-clock time (#18) | Recordings stay in time with the game. |
| Gameplay | d1: using an Ammo Synthesis fills the ammunition (#90) | The item refills the ammunition it names. |
| Gameplay | d1: test-only Teleport forward in the F10 panel (D1_TELEPORT) (#52) | A tester tool. |
| Start | d1: retry the backing memory allocation when Windows is briefly out of resources | Starts died with "Insufficient system resources". |
| Start | d1: a hanging hardware query no longer stops the start | Starts hung while reading the processor for the log. |
| Input | d1: the pause key is off unless D1_PAUSE_KEY=1 | F9 froze the game with nothing on screen. |
| Screenshots | d1: D1_SCREENSHOT_TOAST=0 saves screenshots without the notification, off the draw scheduler (#17) | Lab runs take screenshots without a hitch. |
| Upstream | d1: move onto upstream 7508495b with the PC QoL, frame-rate and log fixes (#19) | The fork was rebased onto a newer shadPS4. |
| Upstream | upstream: texture GC race, mapped-range walk and sx_lock fixes (#93) | Three shadPS4 fixes picked from upstream (#5820, #5796, #5821). |
| CI | ci: green d1 push builds and a rolling d1-latest pre-release (#46); ci: d1-latest runs again after the repository rename (#69); ci: macOS build runs again with the newer sccache (#70); ci: d1-latest carries the macOS build too (#95) | `d1-latest` carries Windows, Linux and macOS builds. |
| Docs | d1: contributor guide, pull request template and AGENTS.md; d1: document the CI-tested Linux build (#47); README credits and live progress badge (#1) | Documentation. |

## Building

### Prebuilt binaries

Every push to `main` of [project-tiger-source](https://github.com/p3n1cillin/project-tiger-source) that changes `emulator/`
and builds and passes its tests (Windows, Linux and macOS) replaces the
[`emulator-latest` pre-release](https://github.com/p3n1cillin/project-tiger-source/releases/tag/emulator-latest):
`shadps4-d1-win64.zip` (`shadPS4.exe`), `shadps4-d1-linux-appimage.zip` (the AppImage),
`shadps4-d1-macos.zip` and `SHA256SUMS.txt`. It is the emulator only. Project Tiger's tester releases
(started by a maintainer) bundle this emulator for Windows, Linux and macOS with the servers and
the launcher; they come from [project-tiger-source](https://github.com/p3n1cillin/project-tiger-source/releases).

### Windows (the reference setup)

Requirements: Visual Studio 2022 Build Tools (C++ workload and Windows SDK), CMake 3.24 or newer,
Ninja, and LLVM/clang-cl (the reference build uses LLVM 23.1.3). The emulator is the `emulator/` folder of
project-tiger-source; clone that repository with submodules:

```
git clone --recursive -c core.longpaths=true https://github.com/p3n1cillin/project-tiger-source.git
cd project-tiger-source\emulator
d1\Build-D1ShadPS4.cmd
```

`Build-D1ShadPS4.cmd [source-dir] [build-dir]` reads `LLVM_BIN`, `VCVARS` and `NINJA_DIR` from the
environment when your tools are not in the default places, and builds Release with Discord RPC and
the updater turned off (a lab binary must not reach the network by itself). The result is
`build-d1\shadPS4.exe`.

### The speed profile (profile-guided optimisation)

The Windows builds are compiled with a recording of which code the game uses most,
`d1/pgo/windows.profdata` (function names and counts of the emulator's own code, nothing of the game).
A function that has changed since the recording is compiled as usual, so the profile never needs to match
exactly; record a new one after large changes to the drawing code. To record: build with
`-DD1_PGO=generate` using the same LLVM version as CI's clang-cl, play with `LLVM_PROFILE_FILE` set to a
file name, close the game window, then `llvm-profdata merge -sparse -o d1/pgo/windows.profdata *.profraw`.

### Linux

CI (`.github/workflows/emulator.yml`) builds `emulator/` on Ubuntu 24.04 on pushes and pull requests that change it, once with Clang 19
(`linux-sdl`, which also makes the AppImage) and once with GCC 14 (`linux-sdl-gcc`). These are the
packages and commands those jobs use, so they are the tested set. For other distributions, see
upstream's `documents/building-linux.md`.

Packages (Ubuntu 24.04). Clang 19 comes from apt.llvm.org:

```
wget -O - https://apt.llvm.org/llvm-snapshot.gpg.key | sudo apt-key add -
sudo add-apt-repository 'deb http://apt.llvm.org/noble/ llvm-toolchain-noble-19 main'
sudo apt-get update
sudo apt install -y git cmake build-essential clang-19 mold libx11-dev libxext-dev libwayland-dev \
    libdecor-0-dev libxkbcommon-dev libglfw3-dev libgles2-mesa-dev libfuse2 libasound2-dev \
    libpulse-dev libopenal-dev libudev-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev
```

For GCC instead, install `gcc-14` in place of `clang-19` and skip the apt.llvm.org lines.

Build with Clang:

```
git clone --recursive https://github.com/p3n1cillin/project-tiger-source.git
cd project-tiger-source/emulator
cmake -S . -B build-d1 -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-19 -DCMAKE_CXX_COMPILER=clang++-19 \
    -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=mold -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=mold \
    -DENABLE_DISCORD_RPC=ON -DENABLE_UPDATER=OFF
cmake --build build-d1 --parallel $(nproc)
```

With GCC, use `-DCMAKE_C_COMPILER=gcc-14 -DCMAKE_CXX_COMPILER=g++-14`. The result is
`build-d1/shadps4`. CI also adds `-DCMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE=ON` and ccache, which
are optional. A build from this repository has the updater off anyway (`CMakeLists.txt`
turns it off for anything but upstream's `main`).

The Windows-only parts of the D1 mouse and keyboard code (`src/core/d1_native_mouse.cpp`) sit behind
`_WIN32`, so they are left out of the Linux build. The Linux build has been compiled and unit-tested in CI. It has not yet been
run against the game.

## Settings

Start shadPS4 once so it writes `user/config.json`, then change these keys (everything else stays
at upstream's defaults). `config.d1.json` in this folder lists exactly these values. The network keys live in
the `Network` section: the emulator reads them from `General` only to migrate an old file, and only when
`Network` does not have them yet, and saving removes them from `General`.

| Key | Value | Why |
|---|---|---|
| `Network.shad_net_enabled` | `true` | The game's PSN-side calls go to the project's local shadNet server. |
| `Network.shadnet_server` | `127.0.0.1:31313` | The project's `shadnet-server` (in project-tiger-source). Never the public shadNet server. |
| `Network.shadnet_webapi_server` | `http://127.0.0.1:31315` | Same, for the web API. |
| `Network.connected_to_network` | `true` | The game signs on to the project's local servers. |
| `Network.enable_upnp` | `false` | Nothing should open ports on your router. |
| `Vulkan.pipeline_cache_enabled` | `true` | Much shorter loads after the first run. |
| `GPU.window_width` / `window_height` | `1920` / `1080` | For recordings; any size works for play. |
| `GPU.internal_screen_width` / `internal_screen_height` | `1920` / `1080` | The display resolution the game is told. |

The keyboard bindings the project's input scripts expect are upstream's defaults
(`user/input_config/default.ini`): cross `kp2`, circle `kp6`, square `kp4`, triangle `kp8`,
L2 `e`, R2 `o`, left stick `w a s d`, right stick `i j k l`.

## Environment variables

All are off unless set. None of them changes behaviour that upstream games rely on.

| Variable | Effect |
|---|---|
| `D1_PAUSE_KEY=1` | Default off. The pause hotkey (`hotkey_pause`, F9) pauses the game. Without it the hotkey is ignored, because a paused game shows no sign of it and Windows may end it as not responding. A paused game can always be resumed. |
| `D1_VIDEO=0` | Disables the D1 56578 settings panel. F10 opens "Destiny Settings" during gameplay when enabled and the build matches. **Video**: frame rate 30/60/100/144/240/uncapped (live) and 1080p/1440p/4K (next start); a custom field of view of 50-120 degrees (live; first-person scope zoom and sprint widening scale from it, cinematics and character creation keep the game's own); AMD FSR 1 with RCAS sharpening and its amount (live, saved to the emulator's own `fsr_enabled`/`rcas_enabled`/`rcas_attenuation`). **Mouse**: look sensitivity, aiming multiplier and invert (live, with `D1_MOUSE_LOOK=1`; `D1_MOUSE_LOOK_SENS`, `D1_MOUSE_ADS_SENS` and `D1_MOUSE_INVERT_Y` win when set). **Audio**: a Master volume slider 0-100, the emulator's own `volume_slider` (live, saved with the emulator's settings; the game's own volume settings still apply). **Controls**: rebinds keys in the active input file ([PC-CONTROLS.md](PC-CONTROLS.md)). **Overlay**: a stats overlay (FPS, or also 1% lows, frame times, game tick rate and a graph). While open the panel frees the mouse and draws its own pointer. The overlay owns input while open. Choices persist under `D1Video` in `user/config.json`; its writer preserves every other byte. `D1_FPS` overrides the saved rate at boot for diagnostics. Resolution uses the native surface/display allocation patches and experimental wide views described in the source project's resolution note. |
| `D1_NATIVE_VIDEO_DIR=<private-directory>` | Selects the native Settings → Display directory on 56578 when D1 Video is enabled. Without an override, installing the generated directory as `d1-native-video` under the emulator's user directory enables the controls on ordinary launches. Generate it with the source project's `d1-cui-video.py`, using the authored Helmet group for `--template-group` and `--existing-group`, `--group-title Display`, and the decoded English string inputs. This keeps the Helmet setting and adds Frame Rate and Resolution with the same persistence and restart behavior as F10. The loader compares original decoded tags before applying candidate data. Added labels are English. The separate `--graph` mode remains experimental. Keep generated files and original game inputs private. |
| `D1_NATIVE_VIDEO_TRACE=1` | With the native-settings experiment, logs a bounded set of string lookup results and invalid candidate entry addresses. Uses matched 56578 instructions and leaves lookup results unchanged; avoids attaching an exception debugger during menu loading. Off by default. |
| `D1_PLAYTRACE=<path>` | Default off. Records a d1-playtrace v1 text file (pad 0, the D1 PC layer's mouse and Esc actions, mouse motion, frame times, the local Guardian's position, and events) at `D1_PLAYTRACE_HZ` (default 30, clamped 5-60) to `<path>`; no screen, audio, text entry or account data. `D1_PLAYTRACE_MAX_MB` (default 200) caps the size. See [PLAYTRACE.md](PLAYTRACE.md). |
| `D1_PADREPLAY=<trace>` | Default off. Feeds a play trace's samples into pad 0 and the D1 PC layer by time (open loop) in place of live input, until the trace ends. `D1_PLAYTRACE_SELFTEST=1` writes and re-parses 10 synthetic trace lines at the first pad read and logs the result. |
| `D1_DISCORD=1` | Discord rich presence for the project: "Project Tiger" with the project's mark, and the time since the game started. It starts even with the emulator's own `discord_rpc_enabled` off; without it, upstream's presence (title and store cover) runs only when that setting is on. The emulator talks only to the Discord app on this PC, over its local pipe; Discord itself fetches the image. `D1_DISCORD_STATE=TEXT` adds a second line (up to 127 bytes). `D1_DISCORD_APP_ID=ID` (17 to 20 digits) uses another Discord application, whose name Discord shows as "Playing <name>"; the default is the Project Tiger application (id 1564403399628423330), whose art assets are `logo`, `orbit`, `mission` and `tower`. `D1_DISCORD_STATUS_FILE=PATH` follows a status file the servers or launcher write (see below). |
| `D1_GUEST_SIGNAL_FRAME=0` | Default on. Guest signal and exception handlers (`sceKernelInstallExceptionHandler`, `sigaction`) are entered through a trampoline that pushes a zero frame record, so the game's 64-deep rbp-chain stack walk (eboot+0x5d3c0 in build 56578) stops at the handler instead of running into host frames and faulting. `0` keeps the old direct call. Each distinct (signal, rip) pair is logged once, at most 20 lines a run: `D1 guest signal: sig={} si_addr={} rip={} handler={} default={}`. On Windows an access violation that reaches the guest handler also logs the real data address, once per rip: `D1 guest fault: rip={} access={read|write|exec} addr={} rax={} rbx={} rcx={} rdx={} rsi={} rdi={} rbp={} rsp={} r12={} r13={} r15={}` (`si_addr` still carries the rip). If the same (signal, rip) is dispatched again, the handler returned without fixing it, and `D1 guest fault repeats at rip={} sig={} (the guest handler returned without fixing it)` is logged once. Both share the 20-line cap. |
| `D1_GUEST_FAULT_DUMP=1` | Default off. Windows only. For the first guest access violation at each rip (same dedup and 20-line cap as `D1 guest fault`), also logs memory read through a committed-and-readable check (`unreadable` if not): `D1 guest fault dump: {label} @{addr}: {hex}` with 64 bytes at rdx+rcx-0x40, rdx+rcx and rdx+rcx+0x40 (labels `block n-1`, `block n`, `block n+1`), `D1 guest fault dump: pending @{addr}: {count}` for the dword at r15+0x18000, `entry {i}` (64 bytes at r15+i*0x600, i below min(count, 16)), `rsi` and `r13` (64 bytes each). The register roles are those at eboot+0x4cd7ea in build 56578. At the first dumped fault of the process it also logs `D1 guest fault thread: {name} rip= rsp= rdi= r12=` for every other guest thread (up to 64, suspended one at a time, logged after all are resumed; `in producer 0x4d12b0..0x4d15d0` when rip is inside the build 56578 queue producer, relative to the eboot base printed in a `D1 guest fault thread: N of M threads read, eboot base=` line), then sleeps 50 ms and logs `rsi after 50ms` and `pending after 50ms` for the faulting entry. The snapshot and the 50 ms wait run on the faulting thread before the guest's own handler, so this knob changes fault timing: a diagnostic, never a default. |
| `D1_GUEST_IP=a.b.c.d` | The guest's own IP address. Used only if it belongs to this machine; otherwise a UDP route probe picks it (nothing is sent). With `D1_NET_CONTAINED` it is the address shown to the guest (default `10.77.0.2`) and needs no adapter. |
| `D1_NET_CONTAINED=127.x.y.z` | Default off, nothing changes. The emulator reaches one relay on this PC and nothing else, with no virtual adapter, hosts-file entries or firewall rules. The value `B` must be in 127.0.0.0/8 and not 127.0.0.1 unless `D1_NET_HOST_PORTS` is set (Destiny rejects 127.0.0.1 as its own or a server address, so the guest is shown `V`, `D1_GUEST_IP`, default 10.77.0.2). A guest connect, send or sendmsg to `V` goes to `B` on the same port; to 127.0.0.1 it is unchanged; to anything else (other IPv4, IPv6, broadcast, multicast) it fails with a network-unreachable error and nothing is sent. A guest bind to any address or `V` binds on the host to a third loopback address `G` (`B` with the last octet 1, or 3 or 4 when that would be 127.0.0.1 or `B`), so it never clashes with the relay's listeners on `B` and never listens on a real adapter; sockets never bound send from `G` too. `B` and `G` are shown to the guest as `V` (recvfrom, recvmsg, accept, getpeername, getsockname; a socket bound to any address and not connected still shows 0.0.0.0). A guest bind to any other address, multicast joins, UPnP and opening links fail or do nothing. Names resolve only through `D1_NET_HOSTS` (to `V`), `localhost` and IPv4 literals; every other name fails as host not found without a DNS query. The emulator's own clients (shadNet, the HTTP library, the server probe) may reach only a loopback literal, `localhost`, `V`, or a `D1_NET_HOSTS` name, connected to `B`; anything else fails at once as offline. If the value is invalid, or `D1_GUEST_IP` or `D1_NET_HOSTS` is, one error is logged and all guest and emulator network traffic is refused (internal socket pairs and wake handles still work). Logs one line at start (`D1 contained network: 10.77.0.2 -> 127.77.0.2, 55 names, everything else refused`) and one warning per distinct refused destination, at most 64, then `more refused destinations not shown`. The relay must listen on `B` for the guest-facing ports and on 127.0.0.1 for the emulator's own services. |
| `D1_NET_HOST_PORTS=p,q,...` | With `D1_NET_CONTAINED`: up to 16 decimal ports (1..65535, whitespace allowed): the only host ports, after `D1_NET_LOW_PORT_OFFSET`, the guest may reach on `B`; a connect or send to any other port is refused like any other destination. Required when `D1_NET_CONTAINED=127.0.0.1` (for machines whose only loopback address is 127.0.0.1, such as Macs under Wine): then a guest connect to 127.0.0.1 is held to the same list. `G` is 127.0.0.1 too (a Mac has no other loopback address), so guest sockets share the user's localhost: a guest bind to any address, `V` or 127.0.0.1 goes to 127.0.0.1 and is refused only for a non-zero port in the list or 31313 (the relay's own listeners); other fixed ports are allowed because the game's own are not known, and may clash with another local program. Optional with any other 127/8 address, where unset changes nothing. Set but invalid: the contained network fails closed. |
| `D1_NET_MOVED_PORTS=P=Q,...` | With `D1_NET_CONTAINED`: up to 16 pairs of decimal ports (1..65535, whitespace allowed, no `P` or `Q` twice), for relay ports another program holds; the boot scripts set it from what the relay client reports. A guest connect or datagram to port `P` at the relay's address goes to host port `Q` instead of `P` or `P` plus `D1_NET_LOW_PORT_OFFSET`, the source the guest sees (recvfrom, getpeername, accept) shows `P` again, and the HTTP library's URLs use `Q`. `Q` is allowed by `D1_NET_HOST_PORTS` when `P` is. Unset or blank changes nothing. Set but invalid: the contained network fails closed. |
| `D1_NET_HOSTS=PATH` | With `D1_NET_CONTAINED`: a text file of `127.0.0.1 name` lines (`#` comments, several names per line allowed) in the format of the project's `d1-hosts.txt`. The names (case-insensitive, optional trailing dot) resolve to `V` for the guest and are reachable for the emulator's own clients at `B`. Set but unreadable: the contained network fails closed. Ignored without `D1_NET_CONTAINED`. |
| `D1_STALE_NODE_GUARD=0` | Default on for 56578. The per-frame cull loop's node reader (eboot+0x935310, reads at +0x28 via eboot+0x935322 and +0x935341) can be handed a dangling node pointer after repeated slice-set changes; when the 0x30 bytes at the pointer are unreadable it reads a zeroed sink instead and takes its own flag-not-1 path. The first pointer is always the ground probe's own shape, never a node, so it gets the sink without a lookup. `0` keeps the crash. Logs an install line, up to 5 `unreadable node` warnings, and once after 60 s the number of checks (`D1 stale-node guard: N checks in 60 s (N/s)`). |
| `D1_HANDLE_UNHOOK_GUARD=0` | Default on for 56578. The handle-unhook function (eboot+0x7d6a20) loads each id of an object's array at eboot+0x7d6aa6; after a world change a stale object can point that array at unmapped memory (orbit crashes at eboot+0x7D6AA6). When the 4 bytes are unreadable it reads the invalid-handle id 0xFFFFFFFF instead (nothing to unhook) and ends the loop after that pass. `0` keeps the crash. Logs an install line and up to 5 `unreadable id array` warnings. |
| `D1_CAST_OUT_GUARD=0` | Default on for 56578. The physics cast job (eboot+0x20f2d0) ends by storing its result through `[context+8]` (eboot+0x20f35b); the context (built at 0x4d3bc0, `[context+8]` = context+0x16c) was seen with that field overwritten by two packed floats after the job was spawned (the #666 crash and the #662 Breach to Divide crash above 30 fps). When the loaded pointer is neither zero nor context+0x16c, it is zeroed so the game's own null test skips the store. `0` keeps the crash. Logs an install line and up to 5 `bad out pointer` warnings. |
| `D1_GROUND_CAST_INLINE=0` | Default on for 56578. A character's ground probe (enqueue eboot+0x4d12b0) takes a record from a 64-record pool and either casts at once (0x4d2b40, the path its stack records already take) or spawns the linear-cast job 0x20f2d0 into the record. The drain (0x4cd6a0) reads the record without waiting for that job, and the next frame clears the record and hands it out again, so a job that ends late writes its hit count into a fresh, empty collector: counts of 18 to 23 over its capacity of 16 with zeroed entries, then the faults at eboot+0x4d2ebf, +0x20f30c and +0xc5a2a9 (and the store `D1_CAST_OUT_GUARD` catches). It came within one to five minutes once many characters move, as in the Reef with its people's idles playing. At eboot+0x4d14fd (`cmp byte [rbp-0x679],0`, then `je` to the job) the zero flag is cleared after the compare, so every probe casts at once on its own thread; the record is still left for the drain, which reads it as before. `0` keeps the background jobs. Logs an install line. |
| `D1_DEVICE_ORDERS_ALL=0` | Default on for 56578. The game leaves a device whose bit in the active-entity table is clear out of every order: device groups (eboot+0x5d18c4, +0x5d1924, +0x5d1984), doors that open for who comes near (+0x5d2ca6, +0x5d2e48, +0x5d2f4b), one device (+0x5d3dba, +0x5d3e4a, +0x5d3eda), an object's own order (+0x404178) and a device's whole state (+0x5d33ce). Map-placed doors have that bit clear on our hosts, at times from the start and at times after the area is loaded again: the Exclusion Zone's garage door and the first door of The Coming War stayed shut. These jumps (`jae` after `bt ecx,eax`) become nops. `0` keeps them. Logs an install line. |
| `D1_FOCUS_INPUT_GATE=0` | Default on in D1 mode (56578 with D1 Video enabled). Keyboard presses, mouse presses, wheel and motion are ignored while the game window lacks input focus, so typing in another window cannot reach the game; releases still pass, a physical gamepad is unaffected, and a replay's injected input always passes. `0` turns the gate off (the lab posts keys to an unfocused window). Logs the choice once and each focus change. |
| `D1_VOLUME_SLICES=0..3` | How a render target over the colour-grading LUT is handled. Default 3 (a fresh 2D image, the fix); 1 and 2 are earlier experiments; 0 is upstream's handling of that case. The other LUT fixes (expanding, extending the predecessor) are always on. |
| `D1_LUT_ONCE=1` | Off by default. Once the colour-grading LUT is known to be a 3D volume at its address, the render target's 2D array is created at the volume's full depth (32 layers), so the per-slice requests find it instead of growing it one layer at a time (31 image creates and 31 copies a frame without it). Logs once when it takes effect, and `D1 LUT: N expansions in 10 s` every 10 s with or without it. |
| `D1_AUDIO_TAP=DIR` | While `DIR/rec.flag` exists, every audio port writes its float samples to `DIR/port<N>-<rate>-<channels>-<unix ms>.f32`. The project's `tools/ps4_setup/d1-record.py` creates the flag, captures the window and muxes the clip. Gaps in the game's output longer than 100 ms are written as silence so the file tracks wall-clock time; `D1_AUDIO_TAP_PAD=0` turns that off. |
| `D1_MOUSE_PROBE=1` | Detours the menu cursor update (56578, 0x985D00) and logs the UI root and cursor position at the first hits; changes nothing. Proves the detour framework (`InstallD1Detour`). |
| `D1_MOUSE_BUTTONS=1` | Mouse buttons merged into player 0's controls after pad selection (56578, 0x9284EF): in menus left = cross, right = circle; in gameplay left = R2 (fire), right = L2 (aim), middle = R3, Mouse4 = square, Mouse5 = circle. The pad keeps working. |
| `D1_KBM=1` | The game's own PC keyboard layer (56578, builder 0x926965): the 104 keys are written in the engine's order to the key table after the mouse state, and the layer is enabled, so the engine reads the keyboard with its own bindings. Seen in a Moon match: W walked the Guardian forward with W unmapped in the pad config (10 m in 2 s, the same as the stick); R switched to the special weapon. Keys the pad config also maps act twice. |
| `D1_KBM_MAP=R=E,1=R` | Rebinds the keyboard layer: each `HOST=ENGINE` pair makes the host key press that engine key instead of its own (key names as in `EngineKeyNames`, any case; a host key may be named more than once). The engine's own keys are a developer layout, read from its KBM builder (0x926910): Space = cross (jump), Q = circle (crouch), E = square (reload / interact), R = triangle (weapon), T / G / X / C = d-pad up / down / left / right (wave, sit and dance seen), End = L2 (aim), Ins = R2 (fire), PgDn = Options (character menu), PgUp = touchpad (Ghost menu), B = R3, WASD move, arrows look. Z, F, V and U J K N M showed nothing when tapped or held (no sprint, grenade, melee or super found yet). So `R=E,E=E` puts reload on R and keeps interact on E. |
| `D1_MOUSE_LOOK=1` | Also mouse look in gameplay: the PC mouse's movement is added to player 0's look rates at the 56578 look site (0x91C7DC), scaled by the frame time, so a hand movement turns the camera by the same angle at any frame rate. It reads raw input (SDL relative mode, Windows raw input: no pointer acceleration), switched on while no menu cursor is up and the window has focus. `D1_MOUSE_LOOK_SENS`, `D1_MOUSE_ADS_SENS` (while aiming) and `D1_MOUSE_INVERT_Y=1` tune it; `D1_MOUSE_RAW=0` keeps the earlier route that re-centres the system cursor. No reticle friction is added for the mouse ([PC-CONTROLS.md](PC-CONTROLS.md)). |
| `D1_MOUSE_CURSOR=1` | The menu cursor follows the host mouse while the game window has focus (Windows). `D1_MOUSE_SENS` scales it (default 1, the engine's own unscaled rate). |
| `D1_FLIP_IMMEDIATE=1` | Presents each submitted flip as it arrives instead of on a vblank, while the vblank counter and events keep the configured `vblank_frequency` (or `D1_FPS`'s `AppliedRate()` when standalone without `D1_INTERP`). Destiny 56578 times its loading and menu animations by vblanks: at a 240 Hz vblank they ran fast, and flips tied to a 60 Hz vblank capped the frame rate at 60. Off by default. |
| `D1_INTERP=1` | Renders above the fixed 60 Hz simulation (56578, [d1_frame_time.cpp](../src/core/d1_frame_time.cpp)). Needs the 60 Hz time-control patch and the "engine elapsed-time ticks, fixed-clock override off" patch (disabled automatically if the override byte is still on so simulation cannot speed up). Turns the outer deadline off (0x594A8E) and presents flips immediately while keeping vblank at configured `vblank_frequency` (keep 60). The camera director runs every frame with wall time; cloth, fades and UI clock get real frame units. `D1_INTERP_CAMERA=1\|2` (or first char `1`/`2` in `user/d1-interp-camera.txt` at boot) enables the view/getter/shader-time interpolation detours; default `0` avoids those detours. In `user/d1-interp-camera.txt`, `H` restores engine `h` and `U` disables unit fixes live. `D1_FPS=N` (10-1000) only caps presents a second (the simulation keeps its fixed rate); `0` or unset is uncapped. Logs a `D1_INTERP 5 s:` line with its counters. Off by default. |
| `D1_INTERP_FOLLOW_TICK=1` | Test, with `D1_INTERP`: the camera follows only on frames with a simulation tick. Between ticks the camera moved on while a Sparrow stood still, which may be its jitter above 30 fps (p3n1cillin/project-tiger-source#1235). Turning with the right stick may then step at 60 Hz. Not yet tried in the game. |
| `D1_FLIP_RATE=N` | Replaces the flip rate the title requests (Destiny asks for 1: every second vblank, 30 Hz). `0` flips on every vblank, for the 60 Hz engine-clock patch. Unset keeps the title's rate. |
| `D1_RATE_RULES=0` | Disables the build-56578 timing detours. With the rules enabled, weapons with a whole-tick 30 Hz shot interval can distribute rounding across a burst at fractional tick rates, the loading spinner turns at 30 Hz wall time and the gamepad menu cursor smoothing follows real time (with or without `D1_INTERP`). |
| `D1_DUMP_DIR=DIR` | Creating `DIR.flag` dumps every texture sampled in the next ~0.2 s (raw, linear, in draw order) plus `events.txt`. |
| `D1_TEX_SURVEY=1` | Logs each shader's distinct texture shapes and the render targets each pixel shader writes, once. |
| `D1_TRACE_IMAGE=<hex address>` | Traces the texture cache's lookups, creation, expansion and freeing at that address. |
| `D1_META_RUN=1` | Still runs a compute dispatch over memory once registered as HTILE (diagnostic). |
| `D1_STENCIL_CLEAR_MASK=1` | F53: a guest stencil clear (`stencil_clear_enable`) whose front write mask is not 0xFF is drawn through that mask (compare always, REPLACE, reference = clear value) instead of clearing the whole attachment. It and `D1_STENCIL_CLEAR_LOG=1` log the first 64 such draws' register values at error level (`D1_STENCIL_CLEAR`). |
| `D1_ANISOTROPY=N` | Unset by default (the game's filtering). N = 2-16: linear mip-capable samplers (`max_lod > 0`) get N-times anisotropic filtering (this also applies when bound to a single-mip image); depth reads (shadow maps), point-sampled data, and samplers with `mip_filter == None` or `max_lod <= 0` keep the game's. After eFMann's shadPS4-Bloodborne-DLSS-FSR. ([sampler.cpp](../src/video_core/texture_cache/sampler.cpp)) |
| `D1_SCREENSHOT_TOAST=0` | Screenshots are saved and logged without the "Saved screenshot" notification, and written off the draw scheduler (lab runs take one every few seconds). Unset, nothing changes. |
| `D1_DRAW_FAST=0` | Restores upstream's draw path. By default (on), a graphics pipeline, vertex input layout, vertex buffer or index buffer bind that repeats what the current Vulkan command buffer already has is not recorded again, the graphics pipeline lookup compares the key with the last one before hashing it, and the scheduler doesn't query the GPU timeline before a draw when no deferred operation can be due. Each is exact by the Vulkan rules (the remembered state is forgotten on every new command buffer and after the blit helper binds its own pipelines); see "Measuring the draw path". |
| `D1_GPU_WAIT_YIELD=1` | Experimental, off by default. A guest wait on the GPU command processor (WAIT_REG_MEM, a memory semaphore, a rewind, the CE/DE counters) that has spun 256 times yields the thread's time slice on each further spin, so a long wait leaves the core to the game's threads. It may also delay noticing the wait's end, so check it with `D1_DRAW_STATS` ("guest wait spins") and the frame rate before using it. |
| `D1_DRAW_STATS=1` | Logs the draw path's CPU cost once a second (see "Measuring the draw path"), then three more lines: `D1 frame split` (where the GPU command thread's wall time goes: idle, guest waits, draws, submits, fences, finish), `D1 draw phases` (the resources and record phases split into sub-phases) and `D1 guest faults` (`InvalidateMemory` on the thread that faults), and every 5 s `D1 threads` (CPU use of the busiest process threads; Windows only). Its timers add about 0.1 us to each draw plus about 0.3 us for the sub-phase marks, so compare runs with the same setting. |
| `D1_TEX_MEMO=1` | Off by default (experimental). Each colour or depth target lookup remembers which cached image the guest descriptor resolved to (texture lookups, restructured upstream into `PrepareTextures`/`BindTextures`, are not memoised), so the next draw with the same descriptor skips building the image description (format, tiling, mip layout) and the texture cache's page-table search. Only exact matches are remembered, and all of them are forgotten whenever the texture cache registers or unregisters an image, so a remembered lookup returns what a fresh one would. A remembered T# also skips the address and format checks it passed the first time (not while `D1_TEX_SURVEY=1` is on). `D1_TRACE_IMAGE` doesn't see remembered lookups. Measure with `D1_DRAW_STATS=2` ("tex lookup", "targets", "texture memo"). In the mission (2026-11-07) it hit 95% of texture and 98% of target lookups, took a draw from 5.0 to 4.55 us and the frame rate from 36 to 40 FPS. |
| `D1_GPU_THREADS=2` | Off by default (experimental). Splits the GPU command path over two threads: the command processor thread still decodes PM4 and resolves pipelines, buffers and textures, but each draw's Vulkan commands (push constants and descriptors, pipeline, vertex and index binds, dynamic state, barriers, rendering begin and end, the draw) go as self-contained copies into a lock-free queue, and a second thread (`shadPS4:GpuRecorder`) records them into the same command buffer in the same order ([d1_recorder.h](../src/video_core/renderer_vulkan/d1_recorder.h)). That moves the driver's ~0.85 us of a ~4.2 us draw off the thread that limits the frame rate. Anything that records directly (uploads, copies, clears, dispatches, submits) first waits until the queue is empty and records directly until the next draw, so the command buffer always has one writer. `D1_DRAW_STATS=2` shows the remaining cost per step and "recorder waits" (how often direct recording had to wait). The recording thread spins between draws, so it keeps one hardware thread busy while the game renders. With `D1_GPU_PRIORITY=1` it also runs at the highest priority. |
| `D1_RECORD_COPIES=1` | Off by default (experimental, needs `D1_GPU_THREADS=2`). The recording thread also makes each draw's copies of read-only guest data (constants, geometry that changes) into the stream buffer; the command processor only reserves the space. Before every packet that lets the game see GPU progress or changes guest memory (end-of-pipe and end-of-shader events, release-mem, write-data, DMA, copy-data, semaphores, dispatches, CE RAM dumps), the command processor waits for the recording thread, so the game can't reuse that memory before it is copied. Register writes, draws, index and instance state, control flow, CE/DE counters and waits don't wait. If anything flickers or shows stale constants (objects in the wrong place for a frame), turn this off first. |
| `D1_GEOMETRY_ARENA=1` | Off by default (experimental). Vertex and index ranges up to 16 KB were copied from guest memory into the stream buffer for every draw (~0.9 us of a ~4 us draw in the Tower, which draws ~9,000 times a frame), though most meshes never change. With this on, such a range is uploaded into the buffer cache's arena the first time it is drawn; the arena's page tracking write-protects it, and while the CPU leaves it alone later draws bind it in place with no copy. A 4 KB page the CPU rewrites after its upload (UI, particles) goes back to the per-draw copy for good, so it costs one write fault and one upload at most. Uploads end the current render pass, so the first frames in a new area may hitch slightly. |
| `D1_GPU_SPLIT=1` | Off by default (experimental). Splits the GPU command processor in two: the decoder thread parses PM4 and runs ahead, and a second thread (`shadPS4:GpuExecutor`) runs the draws (`DrawIndex2`, `DrawIndexOffset2`, `DrawIndexAuto`) with its own copy of the registers, updated in packet order with the registers the decoder wrote (each write site reports what it changed; every 2,048 updates the decoder compares what it sent with its registers and sends and logs any register it missed). Any packet that uses the rasterizer otherwise or lets the game see GPU progress or changed guest memory (events, labels, DMA, CE RAM dumps, dispatches, indirect draws, predication, submits, commands) first waits until the second thread has run everything sent, then runs as before. While the decoder parses or waits on the game, queued draws keep running. Combine with `D1_GPU_THREADS=2`. If rendering breaks, look for "changed without being forwarded" in the log, and turn this off. |
| `D1_LUT_FAST=1` | Off by default (experimental). Destiny rebuilds its colour-grading LUT every frame as a 2D array grown one layer per draw; each step (the grow path in `FindImage`) creates a larger image, copies the old layers in and frees the old one (~4.5% of the draw thread in the Tower). The new image was also uploaded from guest memory first, though the copy and the next draw overwrite all of it; with this on that upload is skipped (the image takes the old one's GPU-modified state). If colours or dark areas look wrong (black or blue-tinted shadows), turn it off. |
| `D1_DEFER_TRANSFERS=1` | Off by default (experimental; with `D1_GPU_THREADS=2`). Buffer copies, fills and updates, image uploads and image-to-image copies (the colour-grading LUT's grow chain) made while a draw is being prepared (vertex, index and constant data, new textures) are queued to the recording thread with the draw's own commands. Without it each one first waits for the recording thread to finish (or records what it has queued on the draw thread), about 55,000 times a second in the Tower. ([vk_runtime.cpp](../src/video_core/renderer_vulkan/vk_runtime.cpp)) |
| `D1_CONST_SYNC_RANGE=1` | Off by default (experimental; with `D1_GPU_SPLIT=1` and `D1_RECORD_COPIES=1`). Before a CE RAM dump (the game's descriptor tables and constants, ~37,000 a second in the Tower) or a graphics DMA is written to guest memory, the execution thread waited for the recording thread to make every copy it had queued, in case one read that memory. It now waits only when a queued copy reads the range being written. ([buffer_cache.cpp](../src/video_core/buffer_cache/buffer_cache.cpp)) |
| `D1_PROC_PROFILE=1` | Diagnostics, off by default. Samples where every thread of the process is (the game's own threads included) about 1,000 times a second and writes `d1_proc_profile_N.txt` (N = 0-3, a new one every 20 s) in the working directory: per thread, the most frequent instruction addresses as emulator image offsets (`emu+`, for the map file), guest addresses (`guest`; the eboot's load address is in the log) or module offsets. Sampling suspends each thread briefly, so frame rates are a little lower while it runs. ([d1_proc_profile.cpp](../src/video_core/renderer_vulkan/d1_proc_profile.cpp)) |
| `D1_SUBMIT_RUN_AHEAD=1` | Off by default (experimental). `sceGnmSubmitDone` (once a frame) blocked the next submit until the command processor had run everything submitted so far. Destiny submits from its job threads under a mutex, so the other job threads stalled behind it while the previous frame was still being drawn: the game and the GPU took turns (Tower: ~25% CPU, ~20% GPU, job threads 60% blocked on that mutex). With it the next frame's submits queue behind the previous ones; the game waits for the GPU through its own end-of-pipe labels, as on the console. Not with `copy_gpu_buffers`. ([gnmdriver.cpp](../src/core/libraries/gnmdriver/gnmdriver.cpp)) |
| `D1_DEFER_DYNAMIC_STATE=1` | Off by default (experimental; with `D1_GPU_THREADS=2`). Each draw's viewports, scissors, depth, stencil, primitive, line and blend state are computed on the recording thread from a copy of the ~1 KB of registers they read, instead of on the draw thread (~0.17 us a draw in the Tower). The recording thread keeps its own dynamic state; each side marks the other's as stale when it records. ([vk_rasterizer.cpp](../src/video_core/renderer_vulkan/vk_rasterizer.cpp)) |
| `D1_PIPELINE_AHEAD=1` | Off by default (experimental; with `D1_GPU_SPLIT=1`). A third thread (`GpuLookup`) between the GPU command decoder and the execution thread applies the forwarded register writes to its own registers and looks up each draw's pipeline (shader programs, specialization, pipeline key; ~0.6 us a draw) on them, and sends the pipeline and the stages' per-draw state (flattened user data, user data, program base, vertex V#s) on with the draw; the execution thread draws with its own copies of the stages. The lookup thread writes CE RAM dumps to guest memory in order, so the lookups see the descriptor tables of their draw; the bytes they replace are kept (`d1_undo.h`) and put back into what the execution, recording and upload threads copy from guest memory for earlier draws, and the caches are told of each write in order. A graphics DMA drains both threads. ([vk_rasterizer.cpp](../src/video_core/renderer_vulkan/vk_rasterizer.cpp), [liverpool.cpp](../src/video_core/amdgpu/liverpool.cpp)) |
| `D1_ASYNC_PIPELINES=1` | Off by default (experimental). A new graphics pipeline froze the frame while the driver built it (`vkCreateGraphicsPipelines`, tens of milliseconds a pipeline when a scene loads). With it on, that one call runs on a worker pool for draws with a depth buffer and at least one colour target; the draw is left out until the pipeline is ready (it then draws as normal). Depth-only passes, full-screen passes without depth, one-off renders, compute and pipeline-cache warm-up still compile in line, because leaving those out could damage a result that is kept. The rest of the pipeline's setup (layouts, shader info, user data) stays on the calling thread. A pipeline created for the first time holds the frame for up to `D1_ASYNC_PIPELINES_WAIT_MS` (default 2) before its draw is left out. Logs "built in the background" once per pipeline and the number of draws left out at most every 10 s. ([vk_pipeline_cache.cpp](../src/video_core/renderer_vulkan/vk_pipeline_cache.cpp), [vk_graphics_pipeline.cpp](../src/video_core/renderer_vulkan/vk_graphics_pipeline.cpp), [d1_async_pipelines.cpp](../src/video_core/renderer_vulkan/d1_async_pipelines.cpp)) |
| `D1_ASYNC_PIPELINES_THREADS=N` | The size of the `D1_ASYNC_PIPELINES` worker pool (below-normal priority). Default max(1, min(4, hardware threads / 4)). |
| `D1_ASYNC_PIPELINES_WAIT_MS=N` | How long a first creation under `D1_ASYNC_PIPELINES=1` waits for the driver before its draw is left out. Default 2; 0 leaves it out at once. |
| `D1_LABEL_DEFER=1` | Off by default (experimental; with `D1_GPU_THREADS=2` and `D1_RECORD_COPIES=1`). An end-of-pipe label without an interrupt and a WRITE_DATA are written by the recording thread after the copies queued before them, instead of the execution thread first waiting for the recording thread (~8,000 times a second in the Tower, ~6% of the execution thread). Labels with an interrupt and flips stay on the execution thread (their handlers may present, which waits for the recording thread); a flip first waits for the labels the recording thread has to write. ([liverpool.cpp](../src/video_core/amdgpu/liverpool.cpp), [vk_rasterizer.h](../src/video_core/renderer_vulkan/vk_rasterizer.h)) |
| `D1_OCCLUSION_QUEUE=0` | Default on (with `D1_OCCLUSION=1` and `D1_GPU_THREADS=2`). Destiny takes about 50 occlusion dumps a frame in the Tower. They run in order on the execution thread and are written before the next label, after one wait for the GPU, as the hardware does. 0 drains both threads and waits at each dump, as before. Hosted Tower, RTX 2060 SUPER, same spot: median 54 to 59 fps. ([vk_rasterizer.cpp](../src/video_core/renderer_vulkan/vk_rasterizer.cpp)) |
| `D1_DEPTH_SHARED=1` | Off by default (experimental). Destiny samples its depth buffer while the same buffer is bound as a depth-read-only (stencil-writing) attachment, draw after draw; the two uses took different layouts, so every switch was a barrier that ended the render pass (~33,000 a second in the Tower). Both now use the general layout with the union of their access, which needs no barrier between them; a depth-writing pass still transitions with a barrier. Whole-image states only. ([vk_rasterizer.cpp](../src/video_core/renderer_vulkan/vk_rasterizer.cpp)) |
| `D1_LUT_INPLACE=1` | Off by default (experimental; with `D1_LUT_FAST=1`). The colour-grading LUT's grow chain (one array layer more per draw, every frame) made a new image and copied the old layers in at each step - a copy, its transitions and a render pass break each (~20,000 transitions a second in the Tower). The image is now made with room for as many layers as it is wide (the LUT is 32x32x32) and grown in place: same Vulkan image, larger info, re-registered, no copy. The chain's matching is unchanged. ([texture_cache.cpp](../src/video_core/texture_cache/texture_cache.cpp)) |
| `D1_LABEL_PREDICT=1` | Off by default (experimental; with `D1_GPU_SPLIT=1`). A graphics WAIT_REG_MEM on a label that an end-of-pipe event already sent to the execution thread will write, with a value that passes the test, does not wait: everything after it runs on that thread after the event. Destiny waits on its own end-of-pipe labels ~180 times a frame in the Tower; ~300 of those waits a second (each ~2.4 ms) let the execution thread run dry while the decoder waited for it (~70% of the decoder's time). ([liverpool.cpp](../src/video_core/amdgpu/liverpool.cpp)) |
| `D1_FRAME_TRACE=1` | Diagnostics, off by default. Every 10 s records one second of timestamped events from every thread (guest GPU submits, flips and presents, the guest's equeue, semaphore and sleep waits, the decoder's WAIT_REG_MEMs, drains and idle time, end-of-pipe events, the GPU threads' idle time) to `d1_frame_trace_N.json` (N = 0-5) in the working directory, in Chrome's trace event format (Perfetto opens it). ([d1_trace.cpp](../src/common/d1_trace.cpp)) |
| `D1_REC_SPIN=N` | How many pauses the recording and execution threads (`D1_GPU_THREADS`, `D1_GPU_SPLIT`) spin when idle before they sleep (default 8192, ~100 us). Spinning keeps them ready, but on an 8-core CPU it takes cycles from the game's own threads; with `D1_GPU_WAIT_YIELD=1` and `512` the Tower ran 5-9 FPS faster. |
| `D1_RING_BATCH=1` | Off by default (experimental; with `D1_GPU_THREADS=2`). The execution thread published each command for the recording thread on its own: a locked store on a cache line the recording thread polls, ~10 a draw and ~500,000 a second in the Tower, and the recording thread went idle between commands that often. With it a draw's commands are published together when the draw is complete (or every 16 KiB); a wait for the recording thread publishes at once as before. ([d1_recorder.h](../src/video_core/renderer_vulkan/d1_recorder.h)) |
| `D1_GEOMETRY_MEMO=1` | Off by default (experimental; with `D1_DRAW_FAST=1` and `D1_GEOMETRY_ARENA=1`). About half of the Tower's draws bind the vertex and index buffers the draw before them bound; each still sorted and merged its ranges and looked them up in the buffer cache, to then skip the bind. With it a draw whose guest buffers equal the last draw's skips the lookups when the last draw bound them all in place in the arena on the same command buffer and, since then, no memory was marked CPU-modified, no arena was made and no buffer write was noted. ([vk_rasterizer.cpp](../src/video_core/renderer_vulkan/vk_rasterizer.cpp)) |
| `D1_ASYNC_UPLOAD=1` | Off by default (needs `D1_RECORD_COPIES=1`). A texture upload of 64 KB or more copies guest memory into its staging buffer on one of two worker threads instead of the draw thread. The staging range is not reused before the GPU has run the submit; submits, and every point where the recording thread's queued copies are waited for (before the game can see GPU progress), wait for these too. In the Tower it took the upload hitches (draws over 2 ms in texture binding) from 34 to 1. |
| `D1_GPU_PROFILE=1` | Diagnostic (Windows). Samples the GPU command processor thread's and the recording thread's call stacks about 1,000 times a second and writes the functions they were in (leaf, inclusive, and for samples in other modules the calling function) as offsets into the executable to `%APPDATA%\shadPS4\log\d1_profile_gpu.txt` and `d1_profile_recorder.txt` every 10 s. Link with `/MAP` and match the offsets against the map file to name them. |
| `D1_GPU_FAULT=1` | Diagnostic, off by default. With `VK_NV_device_diagnostic_checkpoints` every draw and dispatch sets a checkpoint pointing at a record (pipeline, vertex and fragment or compute shader hashes, kind, vertex or index count, instances, submit number, index buffer guest address, type and offset, up to 4 vertex buffers' guest address and size) in a 65,536-entry ring. When the device is lost the log and `d1_crash.txt` name the last records the GPU reached, per pipeline stage. `2` also waits for the GPU before every draw (very slow), so the newest record is the one that lost the device. Without the knob, a lost device still reports `VK_EXT_device_fault`'s description, fault addresses and vendor infos when the driver offers it. ([d1_device_fault.cpp](../src/video_core/renderer_vulkan/d1_device_fault.cpp)) |
| `D1_ARENA_CHUNK_KB=N` | Off by default (experimental). The buffer cache backs guest memory on the GPU (sparse residency) one 16 KB block at a time, and each new block allocates device memory, binds it and copies page-table entries, ending the current render pass. Walking into a new area of the Tower did that ~100 times a second, and those were the seconds with the 3-15 ms draws (31 of 187 one-second windows). With `N` (a power of two, e.g. `1024`) the whole aligned N KB chunk around a request becomes resident at once. Residency is never released, so it only costs device memory. |
| `D1_GPU_PRIORITY=1` | Off by default (experimental). Runs the GPU command processor thread at the highest Windows thread priority. In heavy scenes that thread limits the frame rate (`D1_DRAW_STATS`: "GPU thread ~90% in calls") while the game keeps a thread busy on every core, so its time slices are worth more than theirs. Check the frame rate and game smoothness both ways. |
| `D1_FAST_LOCKS=1` | Off by default (Windows). Every guest pthread mutex was a Win32 mutex object: two system calls for each lock/unlock pair. With it a mutex is an atomic word locked in user space, spinning briefly and then waiting with `WaitOnAddress` only when another thread holds it. After eFMann's shadPS4-Bloodborne-DLSS-FSR. ([mutex.cpp](../src/core/libraries/kernel/sync/mutex.cpp)) |
| `D1_EXACT_PROTECT=1` | Off by default. A buffer protection change was one call over the whole stretch between changed pages, re-protecting the pages in between that were already right, and Windows' cost is per page. With it only runs of pages whose protection changes are passed. After eFMann's shadPS4-Bloodborne-DLSS-FSR. ([page_manager.cpp](../src/video_core/page_manager.cpp)) |
| `D1_STREAM_UNTRACKED=1` | Off by default (experimental). Read-only buffers up to 16 KB (constants, small vertex and index data) are copied into the stream buffer for each draw. Only the CPU writes that buffer and the GPU only reads it, so the barrier tracking of those reads (a write-range check per binding and a read range added per constant buffer, thousands per submit) can never ask for a barrier; with this on it is skipped. Measure with `D1_DRAW_STATS=2` ("buffers", "vertex", "index", "reset"). |
| `D1_PC_LAYOUT=1` | The PC keyboard-and-mouse layout ([PC-CONTROLS.md](PC-CONTROLS.md)): Destiny 2's PC keys where D1 has the action, pressing the pad buttons the game reads (`user/input_config/d1-pc.ini`, written on first use, remappable, F8 reloads), plus `D1_MOUSE_CURSOR`, `D1_MOUSE_BUTTONS` and `D1_MOUSE_LOOK`, Esc (back in menus, the character screen in play) and `D1_PAD_KEEP_KEYBOARD`. |
| `D1_PAD_KEEP_KEYBOARD=1` | When player 1's controller is unplugged, its slot stays connected and driven by the keyboard, as at a start with no controller, instead of disconnecting. Default with `D1_PC_LAYOUT=1`; `0` keeps upstream's disconnect. |
| `D1_AUDIO_SYNC=1` | Audio output paced by the host device, as the console's hardware paces `sceAudioOutOutput`, instead of a wall-clock schedule: the stream holds about two game buffers (43 ms), so the clocks can't drift into a cleared backlog (a drop) or an empty queue (crackle), and the backlog limit counts the downmixed stream's own bytes (upstream compared 8-channel bytes with the stereo stream, allowing up to 341 ms of audio lag for Destiny). |
| `D1_EXCEPTION_HANDLERS=0` | Keeps `sceKernelInstallExceptionHandler` / `sceKernelRemoveExceptionHandler` unresolved for titles that import them from `libkernel_exception`. By default they are registered there (and `_sigaction` in libkernel): Destiny's fault handlers are installed, and its fatal-error path removes its SIGILL handler and ends on ud2 as on the console, rather than calling the stubs. |
| `D1_CLEAN_EXIT=0` | Default for CUSA00219 (`1` forces it for others): an unhandled guest exception, including the game's own fatal-error ud2 (logged as such), ends the process with the exception code after the log is flushed, instead of passing it to Windows error reporting. |
| `D1_CRASH_FILE=0` | Default on: writes the first unhandled fault's exception code, registers, and stack backtrace directly to `user/log/d1_crash.txt` on Windows before teardown. Set `0` to disable. |
| `D1_IMGUI_INPUT_LOCK=0` | Default on: one mutex serialises ImGui's input-event queue between the main thread (`ProcessEvent`) and the present thread (`NewFrame`); without it the two grow and free the same vector and corrupt the heap (`0xC0000374` in `AddMousePosEvent`). Set `0` for upstream's unlocked behaviour. |
| `D1_HIDDEN_START=0` | Default on: the game window is created hidden and shown once the HLE libraries (the Vulkan presenter: instance, device, swapchain, caches) are built, just before the event loop starts. That build runs on the thread that owns the window and took 17-47 s or more on some NVIDIA PCs; a visible window that is not pumping messages for 5 s is ghosted as "Not Responding" and testers closed it. `0` keeps upstream's visible-from-the-start window. |
| `D1_RECOIL_FIX=0` | Default on for 56578: recoil above 30 fps matches the 30 fps game. The weapon kick (0x900AD0) scales each pass by time step ÷ the engine tick, with strengths set per 30 Hz tick, so on the 60 Hz clock every 1/60 s got a whole 30 Hz tick's kick and recoil about doubled (probe: 0.05 pitch a second at 30, up to 0.18 at 60). The time step is scaled by tick × 30 before that division, so each kick per second matches the 30 fps game's kick at any frame rate. Nothing changes at the stock clock. On by default because it only corrects the frame-rate option above 30 fps. One probe session (11 Dec) still showed a larger peak offset at 60 (0.18 against 0.12 at 30), from something other than the kick's sampling, so recoil above 30 fps is closer to the 30 fps game but not yet identical. `D1_RECOIL_PROBE=1` logs the look and recoil numbers once a second. ([d1_recoil.cpp](../src/core/d1_recoil.cpp)) |
| `D1_FLAG_PROBE=1` | Diagnostic, off by default. Logs each distinct unlock-flag read (flag, value 0 or 2, calling address) from the two flag readers 0x28CFB0 / 0x28CFE0. `D1_FLAG_TRACE_FILE=<path>`: when that file appears it is deleted and, for `D1_FLAG_TRACE_SECS` seconds (default 3), every flag read is logged, repeats included, together with every requirement result from 0x28E530 (the evaluator all 68 requirement sites use) as `requirement met` / `requirement NOT MET (site ...)`. The flag reads just above a NOT MET line are the ones that requirement tested, so a click in the Director shows exactly which flag blocks an activity. |
| `D1_HITCH_HALT=0` | The game's hitch detector (thread BLOCK_DETECT, 0x92A3D0) halts it with RELEASE_VHALT when a watched job stalls past its limit. That never happens on a console, but on a loaded PC it can. With `0` it takes its report-only branch instead and the game carries on with its own recovery (cine-live10: a 53 s stall under disk load, then the halt during the repair). `1` only logs each stall. Unset: no detour, the game halts as on the console. |
| `D1_SPARROW_NULL_GUARD=0` | Default on for build 56578: redirects a null component write (`mov byte [r13+0xc],1` at `eboot+0x7423df` when `r13 == 0` after component lookup `0x3090d0`) on Sparrow summon to a scratch sink instead of faulting with `0xC0000005`. Set `0` to keep the unguarded write. |
| `D1_ENTITY_BUCKET_NULL_GUARD=0` | Default on for build 56578: skips a pending entity-bucket item update (`eboot+0x4cd7ea..0x4cd7fa`) when the resolved bucket pointer `rdi` is null (`0`) instead of faulting at `and rbx,[rdi+rax+8]` (`0xC0000005`). Set `0` to keep the unguarded read. |
| `D1_HANDLE_SLOT_NULL_GUARD=0` | Default on for build 56578: two more handle-to-slot lookup users. At `eboot+0x336b67` a null page pointer `rdi` skips the entry (loop increment `0x336c60`, loop index `rbx` reloaded from `[rbp-80]`); at `eboot+0xd2348` a null object `rcx` takes the function's own cleared-slot path (`0xd234d`) instead of faulting. Set `0` to keep the crashes. |
| `D1_OVERLAY_KEYS=1` | With `D1_PC_LAYOUT=1`, key and mouse presses reach the game even while an ImGui window reports that it wants input, unless the Video panel is open or an overlay is taking text. A mouse click left ImGui claiming the keyboard, so the next key presses (moving while firing) never reached the pad until pressed again. `1` restores the earlier behaviour. |
| `D1_MOUSE_CURSOR_ABS=1` | With `D1_MOUSE_CURSOR` (or `D1_PC_LAYOUT`): the menu cursor is placed where the host pointer is, instead of moving by the mouse's travel, so the game's circle stays under the Windows pointer and a click lands on what is under it. The cursor's coordinate space is the game's render size; `D1_MOUSE_CURSOR_SPACE=WxH` replaces it. |
| `D1_MOUSE_CURSOR_SPACE=WxH` | The game's menu-cursor coordinate space for `D1_MOUSE_CURSOR_ABS`; the game's render size when unset. |
| `D1_MOUSE_CURSOR_RECENTRE=1` | With `D1_MOUSE_CURSOR` (or `D1_PC_LAYOUT`) and without `D1_MOUSE_CURSOR_ABS`: while the game window has focus, the hidden Windows pointer goes back to the window's centre after each menu-cursor update. The menu cursor moves by the pointer's travel, so a pointer stopped at a screen edge stopped the game's cursor short of its own edge and parts of a menu were out of reach unless the mouse moved fast. |
| `D1_MOUSE_AIM_LATCH=1` | With `D1_MOUSE_BUTTONS` (or `D1_PC_LAYOUT`): ignores echoes of this layer's own previous frame write when checking whether the pad holds an action (while `frames < 255`), preventing latched aim/fire after spawn or Ghost exit. |
| `D1_INPUT_BATCH=0\|1` | Batches keyboard/input updates per controller pass (`BeginBatch`/`EndBatch`) so multi-output chords (such as Super on `L1+R1`) reach the game in a single pad state. Defaults on with `D1_PC_LAYOUT=1`, off otherwise. |
| `D1_FPS_FAST_GUARD=1\|2` | With a fixed `D1_FPS` (not uncapped). In busy scenes the engine takes 10-15% fewer ticks than whatever rate is held, so a guard that lowers the rate to what was achieved walks it down to its floor while game time still runs slow (on the owner's PC: 50 ran at 38, 36 at 32, 30 at 28, 26 at 22, 21 at 18). `2`: the pacing keeps the setting and the clock (tick length, ticks a second) follows the ticks taken in the last second, so game time stays real time without lowering the frame rate. `1`: a quicker version of the standard guard (samples four times a second, steps down within about half a second, ignores stalls, retries higher after 8 s). Both log how far game time was from real time every 30 s. |
| `D1_FPS_FLOOR=N` | With `D1_FPS_FAST_GUARD`: the lowest rate (10-60, default 30) held or followed; under it the game slows down instead of taking longer time steps. |
| `D1_FPS_SNAP=1` | off | With a held `D1_FPS` of 45 or more (not with `D1_INTERP`): when the rate is not a divisor of the display's refresh, hold the nearest divisor at or above it within 25% (60 on a 144 Hz display holds 72), so every frame lasts the same whole number of refreshes. 60 on 144 Hz otherwise alternates 13.9 and 20.8 ms frames. Game time stays real. Rates under 45, rates with no such divisor (60 on 165 Hz) and an unknown refresh are left alone. Logs `D1_FPS_SNAP:` when it changes the rate. |
| `D1_CLOTH_FIX=0` | on (56578) | The cloth solve (capes, robes) loads a constant 0.0333 s step at 0x7F2585 and 0x7F258F, written for 30 Hz. With a held `D1_FPS` above 30 the cloth then ran at N/30 of real speed and broke. The step is now the clock's tick length when that is shorter, so 30 and below keep the game's value. Skipped under `D1_INTERP` (its own detours cover the same loads). `0` keeps the old step. ([d1_frame_rate.cpp](../src/core/d1_frame_rate.cpp)) |
| `D1_KBM_PROMPTS=1` | EXPERIMENTAL. Keyboard labels such as `[Esc]` in place of the controller button icons in the game's prompts, by rewriting icon parts of the string tables as the game looks them up (56578 lookup `0x8D5170`, payload `0x8D534C`). Defaults follow the PC layout (cross Enter, circle Esc, square R, triangle 1, R2 LMB, L2 RMB, L1 Q, R1 C, Options I, right stick Mouse, left stick WASD); `user/input_config/d1-kbm-prompts.ini` lines `E000=Enter` override them. A button that is a string by itself (the marks beside the menu tabs) gets the bare key, since the screen gives it one glyph's width. Icons drawn as graphics (the CONTINUE hold button, the controller diagrams) are not text and stay. |
| `D1_KBM_PROMPTS_DEBUG=1` | Labels every button icon with its code, e.g. `[E005]`, to identify it. |
| `D1_STACKWALK_GUARD=0` | Default on for supported build-56578 regions. The game's call-stack capture (`0x5D260`) follows saved-rbp links until a return address is zero and never checks the link itself; when the game's own fault handler is called from emulator code, the chain reaches a host frame and the capture can read an unreadable link at `0x5D3C0`, crashing the crash report. An unreadable link is taken as the end of the stack and the first few are logged with the frame chain. Set `0` to leave those faults alone. |
| `D1_ITEM_LEVEL_CAP=<n>` | Off unless set (opt-in; `60` gives Attack/Defense 400). The cap is our choice, not a limit in the game's data: the stat curve continues past 60. Year 1 upgrade and element nodes add a talent quality on top of an item's level (412 to 440 seen); the game's own result (0x286890) is lowered so level + quality never passes the cap, for every weapon and armour piece. The responder's knob of the same name caps the stored level. `D1_QUALITY_PROBE=1` logs each item's talent-quality bonus. ([d1_item_cap.cpp](../src/core/d1_item_cap.cpp)) |

## PC display options

All are off or unset unless a variable is set; unset keeps upstream's setting from the config. A set variable overrides the config at start-up (it is applied to the game-specific layer of upstream's own setting, `src/core/d1_qol.cpp`).

| Variable | Default | Effect |
|---|---|---|
| `D1_FULLSCREEN=off\|borderless\|exclusive` | unset (upstream's `full_screen` / `full_screen_mode`) | Starts windowed, borderless fullscreen (`Fullscreen (Borderless)`) or exclusive fullscreen (`Fullscreen`). Upstream's fullscreen hotkey (`hotkey_fullscreen`, F11 by default, rebindable in the input config) switches between windowed and the chosen mode; this fork adds no second hotkey. |
| `D1_FSR=0\|1` | unset (`fsr_enabled`) | FSR 1 upscaling in the presenter off or on. |
| `D1_FSR2=0\|1` | unset (`fsr2_enabled`) | Experimental: FSR 2 temporal upscaling in the presenter off or on. It follows the camera's movement only (the game has no motion vectors), so moving objects and the first-person weapon can blur or leave trails. The FSR 1 path is used for any frame an input is missing from; F10 says which. |
| `D1_RCAS=0\|1` | unset (`rcas_enabled`) | RCAS sharpening off or on. |
| `D1_RCAS_STRENGTH=F` | unset (`rcas_attenuation`, 0.25) | Sets `rcas_attenuation` (0.0 to 3.0, as upstream's slider). It is an attenuation: 0.0 is the sharpest, larger is softer. |
| `D1_OVERLAY=0\|1\|2` | unset (`show_fps_counter`) | With D1 video on, sets the D1 Stats overlay (top-left) for the session without saving: `1` at least FPS (a saved Full stays), `2` FPS plus graph, `0` off. Upstream's "Video Info" counter and its F10 pin are never drawn then. Without D1 video, `1` shows upstream's fps counter and adds a frame-time line (average and 95th percentile over the last second, from present timestamps). It logs one `D1_OVERLAY:` line every 5 s. |
| `D1_FOCUS_MUTE=1` | off | Mutes the game's audio output while the window is unfocused and restores it on focus. The game keeps running (not paused), so its hitch detector does not fire. |
| `D1_FPS=display` | unset | Uses the display's refresh rate (SDL's current display mode, rounded, clamped to 30..240, 60 when unknown) as the `D1_FPS` preset, logged as `D1_FPS=display:`. `D1_FPS=0` still means uncapped. |
| `D1_PRESENT_MODE=mailbox\|fifo\|immediate` | unset (`present_mode`, Mailbox) | The swapchain's present mode. `fifo` is for variable-refresh (G-Sync / FreeSync) displays and for v-sync. |

## Measuring the draw path

Destiny is draw-heavy. The game's renderer talks (Tatarchuk, GDC 2015 and 2017; SIGGRAPH 2013 and 2014;
Genova, GDC 2015) describe many small command buffers per view and render stage, 3,100-9,000 shader
techniques a frame, each gear piece drawn about five times, and the same state re-bound at the start
of each command buffer. The emulator turns every one of those draws into Vulkan commands on a single
thread, the GPU command processor. When its CPU cost per draw times the draws in a frame exceeds the
frame time, the frame rate falls while the host GPU waits.

`D1_DRAW_STATS=1` logs one line a second (`Lib_VideoOut`, info, like `D1_FPS`, so a filter such as
`*:Info Render_Vulkan:Error` still shows it):

```
D1 draw stats: 182000 draws/s (0 indirect), 2400 dispatches/s, 120 submits/s, 60 guest submits/s
with 3500 command buffers/s; 2.81 us a call (pipeline 0.92, resources 1.20, record 0.69), slowest
450 us; GPU thread 52% in calls; skipped binds: ...; guest wait spins 0/s (0 yields)
```

(The numbers above show the format, not a measurement.)

- **GPU thread N% in calls**: the share of wall time the command processor spends inside draws and
  dispatches. Near 100%, the draw path limits the frame rate, and frame time is about draws a frame
  times the cost of a call.
- **The phases**: *pipeline* builds the pipeline key, picks each shader's permutation and finds the
  pipeline (a first-time compile shows up as the slowest call); *resources* finds render targets,
  buffers, textures and samplers in the caches; *record* covers barriers, the rendering scope,
  vertex and index buffers, descriptors, dynamic state and the draw itself.
- **Command buffers/s** counts the guest's indirect buffers; **guest wait spins** count how often a
  guest wait (WAIT_REG_MEM, a memory semaphore, a rewind, the CE/DE counters) was found
  unsatisfied, each a spin of the GPU thread.
- **Skipped binds** and **pipeline memo** say how often `D1_DRAW_FAST` found the state already
  bound (0% with `D1_DRAW_FAST=0`).

### Telling guest-bound, GPU-thread-bound and draw-bound apart

The extra lines are shares of wall time on the GPU command thread unless said otherwise:

- `D1 frame split`: **idle** is the thread asleep waiting for work (`wakes`, and `depth avg`, the
  submits queued at a wake); **guest-wait** is resumes that only re-tested a wait that was already
  spinning (`regmem`, `sema`, `rewind`, `cede` for the CE/DE counter diff, `ceonce`), plus
  `volabel`, the sleep in a video-out label wait; **draw** excludes the submits inside it;
  **submit** is `Scheduler::SubmitExecution` with the mean wait for and hold of the submit mutex and
  the rate; **fence/onsubmit** is `OnFence` (downloads) and the end-of-batch work; **finish** is
  a `Scheduler::Finish` (a CPU wait for the GPU) and its rate; **other** is the rest of the time
  inside resumed tasks (PM4 parsing, register writes, memory copies); **loop** is outside any task
  (queue handling, locks). The presenter's wait for and hold of the same mutex follow.
- `D1 draw phases`: mean us a draw per sub-phase (dispatches excluded). The barrier flush is its
  own entry; `renderstate` is `PrepareRenderState`, `bindtextures` also holds the tail of
  `BindResources`, `draw` also holds the pipeline bind and the occlusion query.
- `D1 guest faults`: calls and time of `InvalidateMemory`, which a guest write fault runs on the
  faulting thread; the texture cache part includes its lock wait.
- `D1 threads`: CPU as a share of one core per thread (`name/tid`); a game thread near 100% is
  pegged.

`D1_DRAW_STATS=2` adds a `D1 draw steps (us a call)` line that splits a call into its steps:
*pipeline*, *targets* (colour and depth target lookups), *user data*, *buffers* (buffer cache,
including the per-draw copy of small read-only buffers into the stream buffer), *tex lookup* (T# to
cached image), *tex bind* (view, upload check, layout transition), *samplers*, *begin rendering*
(attachments), *vertex*, *index*, *barriers*, *descriptors* (push constants and the push
descriptor set), *dynamic* (dynamic state), *begin pass*, *draw* (pipeline bind and the draw
command) and *reset*; then how many buffers (and bytes), textures and samplers a call binds, and
the `D1_TEX_MEMO` hit rates. The steps of a draw sum to about the call's total; dispatches only
pass through some of them. The line ends with how the command processor thread spends the rest of
its time: idle (waiting for the game to submit) and submitting (the rest is packet processing
and guest waits); and each draw over
2 ms is logged as a `D1 slow draw` line with the steps that took the time.

### What D1_DRAW_FAST saves, and the A/B in the game

Per draw it can save one `vkCmdBindPipeline`, one `vkCmdSetVertexInputEXT`, a vertex and an index
buffer bind (each only when it repeats the command buffer's state), one
`vkGetSemaphoreCounterValue` (whenever no deferred operation can be due), and the hash and map
probe of a ~380-byte pipeline key on a memo hit. The bench in `tests/test_d1_draw_perf.cpp`
(`--bench`) puts the filters at about 1-12 ns each and the lookup at 68 ns against 31 ns behind the
memo, with runs of eight draws per pipeline. What the driver no longer records is worth more:
about 0.1-0.4 us a draw is the estimate. If a draw costs 2-4 us on the command processor (the stats
give the real figure), that is roughly 5-15% of its time. These are estimates from the code and the
bench, not game measurements. The frame
rate only rises where the command processor is the limit (**GPU thread** near 100%).

The native test, on the same build:

1. Same scene and setting both times: for example a fixed checkpoint of A Guardian Rises or the
   Tower plaza, standing still for 60 s after the load settles, with `D1_FPS` fixed (60) or
   uncapped (`D1_FPS=0`), and nothing heavy running on the machine.
2. Run with `D1_DRAW_STATS=1 D1_DRAW_FAST=0`, then with `D1_DRAW_STATS=1` only.
3. Compare the medians of the stats lines (**us a call**, its **record** phase, **GPU thread %**)
   with the frame rate: the emulator's FPS counter, `D1_FPS`'s "uncapped: N frames/s" lines, and
   its "ran at N ticks/s" lines (fewer of them, or a higher held rate, at the same setting).
4. Look for rendering differences between the two runs (none are expected; one would mean a
   bind the filters should not have skipped, and `D1_DRAW_FAST=0` is the workaround).

## How it fits together

The rest of the environment lives in
[project-tiger-source](https://github.com/p3n1cillin/project-tiger-source):

- `ps4/BOOTSTRAP.md`: the whole setup, from your own console dump to a first boot;
- `ps4/d1-server`: the Rust servers the game talks to (`d1-responder`, `d1-activity-host`,
  `shadnet-server`, ...);
- `tools/ps4_setup`: the Windows launch, pad, walk and recording scripts
  (`Start-D1ContainedBoot.ps1`, `d1-lab-served.ps1`, `d1-agr-run.ps1`, `d1-pad.ps1`,
  `d1-walk.py`, `d1-record.py`);
- `notes/`: what works, what does not, and how each fix was found.

## What is not here

- **The game.** Dump your own copy from a console you own (`ps4/capture-rig/CFW-DUMP-RUNBOOK.md`
  in project-tiger-source). No game files, patches of game files, or extracted assets are ever
  committed to either repository.
- **System modules and firmware.** shadPS4 loads some system libraries from `user/sys_modules`;
  they come from your own console as well.
- **Keys of any kind.** None are needed beyond what your own dump contains, and none are accepted
  in contributions.

## Credits

Everything outside the `d1` commits is the work of the [shadPS4 Emulator Project](https://github.com/shadps4-emu/shadPS4)
and its contributors, including shadNet, its PSN replacement, which grew out of the rpcsn Project's
RPCN. This build only adds the Destiny-specific fixes listed above. The services and research it
runs against build on aknumbers' [Destiny 1 Preservation Project](https://gitlab.com/aknumbers).
Everyone whose work Project Tiger uses is named in
[CREDITS.md](https://github.com/p3n1cillin/project-tiger-source/blob/main/CREDITS.md).

## Contributing

1. Fork project-tiger-source, branch from `main`, and make one fix per pull request. Mark fork-local code with a `D1` comment
   so it stays easy to find when rebasing onto a newer upstream. Put behaviour that could affect other
   games behind a `D1_*` variable, and add it to the table above.
2. Build it (above) and check the fix in the game: say what you saw before and after, in which scene,
   on which GPU and OS. The pull request template asks for exactly that.
3. CI builds every pull request that changes `emulator/` on Windows and Linux (macOS after the merge) and checks `clang-format`. A maintainer
   reviews it; merges are squashed, so each fix stays one commit.

Rendering, stability and performance problems that also happen on upstream shadPS4 belong
[upstream](https://github.com/shadps4-emu/shadPS4), and fixes that aren't Destiny-specific are worth
sending there too, following its [CONTRIBUTING.md](../CONTRIBUTING.md) (including its A.I. rules).
Project-wide tasks and research live in
[project-tiger-source](https://github.com/p3n1cillin/project-tiger-source/issues). Working with an AI
agent? Point it at [AGENTS.md](../AGENTS.md).

## Maintenance notice and Tester tab

These are inert unless the launcher sets the variables. All four are read once, from the
environment the emulator starts in.

| Variable | Effect |
|---|---|
| `D1_NOTICE_FILE=PATH` | A small UTF-8 text file the launcher writes atomically (temporary file, then rename). While it holds a valid notice, a banner shows at the top centre of the game (panel open or not) and in the F10 panel's header. Unset or empty: nothing happens. |
| `D1_MARK_FILE=PATH` | Enables F10 > Tester > "Mark this moment": appends one line per click to this file (below). Unset: the button is disabled. |
| `D1_ITEMS_URL=URL` | Enables F10 > Tester > "Open item manager", which opens this URL in the system browser. Only `http://127.0.0.1:<port>` and `http://localhost:<port>` (optionally followed by a path, query or fragment) are opened. Unset: disabled ("Not available in this session"). |
| `D1_REPORT_REQUEST=PATH` | Enables F10 > Tester > "Report a problem". A press asks for a screenshot (as the Screenshot button), writes `PATH.tmp` and renames it over `PATH` with one JSON object: `{"schema":1,"requested_unix_ms":<ms>,"note":"<mark note>","position":[x,y,z] or null,"screenshot_requested":true}`, and also marks the moment when `D1_MARK_FILE` is set. Unset: the button is not shown ("In-game reports need the launcher."). |
| `D1_REPORT_RESULT=PATH` | The launcher's answer, once a second at most while a report waits: `{"schema":1,"requested_unix_ms":<same>,"ok":true,"id":"R-XXXXXXXX","message":"..."}`. Used only when `requested_unix_ms` matches (0, sent when the launcher could not read the timestamp, also counts); the panel shows "Report sent: <id>" or "Report not sent: <message>" and deletes the file. No answer in 60 s: "No answer from the launcher." |
| `D1_LAUNCHER_SERVERS=TEXT` | Shown read-only in the Tester tab's "This session" block (first 60 characters) as the server mode. Unset: the line is not shown. |

The Tester tab is always present. It has screenshot buttons (the same as F12 and Alt+F12), a stats
overlay switch (the same setting as the Overlay tab), the player position with a copy button (when
it can be read), the mark note, the report button (with `D1_REPORT_REQUEST`), the item manager button, teleport (still needs `D1_TELEPORT=1`;
shown disabled otherwise), session information (emulator commit, game serial and version, whether
`D1_PLAYTRACE` is recording, frame rate, servers) and a list of the default hotkeys. The panel
reopens on the tab that was open when it was closed (this run only; nothing is saved).

### Notice file format (`D1_NOTICE_FILE`)

```
v1
1796352000
Servers go down for an update. Back in about 20 minutes.
```

- Line 1: `v1`.
- Line 2: unix time in seconds (UTC) at which the maintenance starts, or `0` for a notice with no time.
- Line 3: the message, at most 200 bytes, one line.
- Anything else (another version, a non-numeric line 2, longer text, control characters, extra
  lines) makes the emulator ignore the file and log one warning per distinct content. A missing or
  empty file is no notice.
- The file is read by a background thread once a second; a file that is missing for one read is
  kept (a rename can leave it unreadable for a moment), two reads in a row remove the notice.
- With a time, the banner counts down ("in 12 min", "in 45 s", then "now") and disappears 5 minutes
  after the start time. Without a time it stays until the file is removed or emptied.
- A toast is queued when a notice appears or its time or text changes, and again at 10 min, 5 min
  and 1 min before the start (a notice that appears with 3 minutes left gets no 10 or 5 minute
  toast).

### Mark file format (`D1_MARK_FILE`)

One line per mark, UTF-8, appended:

```
v1<TAB>unix_ms<TAB>x<TAB>y<TAB>z<TAB>free text
```

`x`, `y`, `z` are the Guardian's position in metres with three decimals, or empty when the position
cannot be read (the same read as the teleport; build 56578 only). The free text is the note typed in
the panel: printable ASCII only, tabs and newlines removed, at most 120 characters.

## Discord status file (`D1_DISCORD_STATUS_FILE`)

With `D1_DISCORD=1` and `D1_DISCORD_STATUS_FILE=<path>`, the emulator checks the file every 5 s on a
background thread and rereads it only when its modification time or size changes. The file is a UTF-8
JSON object that the servers or launcher write atomically (temporary file, then rename). Every field
is optional:

```json
{"details": "A Guardian Rises", "state": "Story mission · Cosmodrome, Earth",
 "large_image": "mission", "large_text": "Project Tiger",
 "small_image": "logo", "small_text": "Project Tiger tester build",
 "start": 1796352000, "updated": 1796352000123}
```

- `details` and `state` are cut to 127 bytes. `D1_DISCORD_STATE` stays the second line until a status
  file has been read.
- `large_image` and `small_image` are asset keys of the application: `logo`, `orbit`, `mission`,
  `tower`. Without `large_image` the default is `logo` (the default application) or the project mark
  URL (a custom `D1_DISCORD_APP_ID`).
- `start` is unix seconds for the elapsed timer; 0 or absent keeps the game start time. `updated`
  is ignored by the emulator.
- A missing or unparsable file keeps the last good presence and logs a warning at most every 5 minutes.

## Displayed game version

The window title and the "App Version" log line show the larger of param.sfo's `APP_VER` and `VERSION` when both are `NN.NN` (for example `APP_VER` 01.00 with `VERSION` 01.33 is shown as 01.33); patch and compat matching keep using `APP_VER`.
