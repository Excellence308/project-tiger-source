<!-- SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Project Tiger on Linux

`d1-linux.sh` runs the game on Linux with a native Linux build of the project's shadPS4 fork. It is the Linux
counterpart of the Windows tester flow and of [the macOS runner](../macos/README.md). It plays two ways:

- **This PC** (`run`): the servers run on your machine, as **This PC** does on Windows.
- **Hosted** (`hosted`): the game plays on our servers (the VPS) through `d1-relay`.

It reuses the macOS helpers by path (`macos/d1-profile.py`, `macos/d1-self-to-elf.py`, `macos/mission1.env`), so keep the
`macos/` folder next to `linux/`. Nothing here talks to any service except our servers in hosted mode. Read [TESTING.md](../docs/TESTING.md) first: what
works, what to report and what never to post.

This is a first Linux version written from the project's own sources. The pieces that only a Linux machine can prove are listed
under [What is not proven yet](#what-is-not-proven-yet).

## What you need

- Your own decrypted PS4 dump of Destiny build **56578** (package `01.33`), as in TESTING.md. No game files ship here.
- A Vulkan driver for your GPU (Mesa on AMD and Intel, the vendor driver on NVIDIA). `vulkaninfo` should list your GPU.
- `bash`, `python3`, `openssl`, `curl`, and `nc` (optional: bash's own `/dev/tcp` is used without it). For the lab network
  fallback below, `ip` (iproute2) and `sudo`.
- The emulator, built from the fork's `d1` branch (next section).
- The server programs (see "Server programs"). Hosted play needs only `d1-relay`.
- For hosted play: nothing more. At the first Play the launcher gets this PC an identity of its own; nobody types a key.

## Build the emulator

Build [emulator/](../emulator/), the project's shadPS4. The steps are its
own [documents/building-linux.md](../emulator/documents/building-linux.md) (Clang 23 is the recommended compiler; GCC 14 also builds); this is the short form.

Fedora (KDE or any spin):

```sh
sudo dnf install ninja-build clang git cmake libatomic alsa-lib-devel \
    pipewire-jack-audio-connection-kit-devel openal-soft-devel \
    openssl-devel libevdev-devel libudev-devel libXext-devel \
    libXcursor-devel libXi-devel libXrandr-devel libXScrnSaver-devel \
    vulkan-devel vulkan-validation-layers libpng-devel libuuid-devel
```

Ubuntu and Debian (24.04: the default `clang` is older than the Clang 23 the project uses, so add the LLVM 23 repository
from apt.llvm.org first, as the fork's document describes):

```sh
sudo apt install build-essential clang-23 git cmake libasound2-dev \
    libpulse-dev libopenal-dev libssl-dev zlib1g-dev libedit-dev \
    libudev-dev libevdev-dev libsdl2-dev libjack-dev libsndio-dev \
    libvulkan-dev vulkan-validation-layers libpng-dev
```

Then, for either:

```sh
git clone --recursive https://github.com/p3n1cillin/project-tiger-source.git   # or, in your clone: git submodule update --init --recursive
cd project-tiger-source/emulator
cmake -S . -B build/ -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++   # clang-23 and clang++-23 on Ubuntu
cmake --build ./build --parallel
```

Use a Release build: a Debug build is far too slow to play. If the machine freezes while building, drop `--parallel`. The
result is `build/shadps4`; point `D1_EMU` at the `build` folder. The other distributions the fork's document lists (Arch,
openSUSE, Nix, distrobox for immutable systems such as Kinoite or SteamOS) work the same way.

An emulator build from the `d1` branch has the **contained network** this script prefers (see below). **Mouse look on Linux
needs an emulator build that includes the Linux mouse change**; without it use a controller or keyboard.

### Where the emulator keeps its settings

The emulator uses a portable `user/` folder in its working directory when one exists, and otherwise
`${XDG_DATA_HOME:-~/.local/share}/shadPS4` (the fork's `src/common/path_util.cpp`). `d1-linux.sh` starts it from the folder
`D1_EMU` names, so a `user/` folder you create there makes the emulator portable and the script follows it. Run the emulator
once by itself so it writes its `config.json`, then run `config`.

## Server programs

The servers are Rust programs. Build them once (this script never builds anything):

```sh
cd ps4/d1-server && cargo build --release
```

That makes `shadnet-server`, `d1-responder`, `d1-activity-host`, `d1-pkg` and `d1-relay` in `ps4/d1-server/target/release`.
If you have them prebuilt elsewhere, set `D1_SERVER_BIN` to that folder.

## Settings

The folders of releases before the rename are moved to the names below at the first start, with a link left at each old name
(`d1-folders.sh`). Nothing is copied or deleted; a folder that cannot be moved stays in use where it is.

Environment variables or `${XDG_CONFIG_HOME:-~/.config}/ProjectTiger/linux.env` (`KEY=VALUE` lines):

| Key | Meaning |
|---|---|
| `D1_GAME` | the base dump folder (holds `eboot.bin`, `sce_sys`, `packages`) |
| `D1_UPDATE` | the update folder (default: `$D1_GAME-UPDATE`, or `$D1_GAME-patch`) |
| `D1_SRC` | this repository (or the release folder that holds `tools/` and `ps4/`) |
| `D1_EMU` | the folder holding the built `shadps4` (with only `D1_EMU_BIN` set, `$D1_DATA/emulator` is used) |
| `D1_DATA` | generated files and run folders (default `${XDG_DATA_HOME:-~/.local/share}/ProjectTiger/data`) |
| `D1_SERVER_BIN` | the server programs, if not `$D1_SRC/ps4/d1-server/target/release` |
| `D1_EMU_BIN` | the emulator program, if not `$D1_EMU/shadps4`: a program or a `.AppImage` (unpacked once into `$D1_DATA/appimage/`) |
| `D1_USE_OWN` | `1`: inside the Linux release zip, keep your own `D1_SRC`, `D1_EMU`, `D1_SERVER_BIN` and `D1_EMU_BIN` (see below) |

The emulator only loads an update folder named `<game folder>-UPDATE` (or `-patch`) next to the game folder. A start stops with the folder to
rename when the program that would run is the old 1.00 one (the version label alone never stops it). Nothing is renamed or moved for you.
A start also stops, and says what to copy again, when package or module files the game needs to start are missing, damaged or still
encrypted: the same check as the Windows Setup. The packages are read once per copy (`package-check.json` in the data folder).
| `D1_LAUNCHER_WIDTH`, `D1_LAUNCHER_HEIGHT` | render size for `config` (blank is 1920x1080); the Windows launcher's names. The older `D1_WIDTH`, `D1_HEIGHT` still work. The launcher writes both, so an older launcher on the same file keeps the size and the 60 Hz clock; the new names win when they differ, so a change made in an older launcher is not picked up here |
| `D1_FPS`, `D1_FULLSCREEN`, `D1_OVERLAY`, `D1_FPS_FAST_GUARD`, `D1_FPS_FLOOR`, `D1_MOUSE_*`, `D1_KBM_PROMPTS`, `D1_PC_LAYOUT`, `D1_PAD_KEEP_KEYBOARD` | passed on to the emulator when set (what `d1-launcher.py` writes; `D1_LINUX_EMU_ENV` does the same by hand) |
| `D1_LAUNCHER_FPS60` | (the Windows name; `0` or blank is off, anything else on; the older `D1_FPS60=1` still works) the 60 Hz engine clock client patch instead of the stock 30 Hz one (the launcher's "Frame rate above 30 (experimental)"; the first mission's Breach to Divide transition can crash above 30, issue 662) |
| `D1_SCRIPTHOST_EVENT_WAIT` | For testing: `60` has an area's public events come in turn, 60 s after you walk in and after one another, not by the clock. `D1_SCRIPTHOST_EVENT_KIND=vex` with it: only those whose rows' name has the word in it (`dropship`, `countdown`, `tank`, `patrol`, `vex`, `skirmish`, `pike`, `taken`) |
| `D1_PATROL_ENEMIES` | `0` turns this off (with the mission scripts on, only the beacons, chests and nodes). Enemies on patrol in a This PC Orbit session (Cosmodrome, Moon, Venus, Mars, Dreadnaught), five of the public events (the extraction crews, the Warsat, the Fallen Walker, the target, the Vex's sacrifices), the fight of two factions, the band of Pikes, the Taken's invasions, and patrol beacons that give kill, collect, VIP, scan and race missions and surveys (Cosmodrome, Moon, Venus, Mars). The first start reads the beacons, the chests and, without the mission scripts, the enemy groups from your own game files into `$D1_DATA/content-56578` while you play, a planet at a time (once; the log is `patrol-content.log` in the run folder); a patrol started after that has them |
| `D1_FPS=monitor` | "Match my monitor": the monitor's refresh rate minus 3 (30 to 1000), as on Windows. The launcher gives the rate at each start (`D1_LAUNCHER_MONITOR_HZ`, the monitor its window is on); run by hand without it, the default rate stays |
| `D1_LINUX_EMU_ENV` | extra emulator knobs for one run, e.g. `"D1_FPS=30"` |
| `SDL_VIDEODRIVER` | the emulator window's video driver. On a Wayland desktop with the NVIDIA driver (and XWayland running) a start sets `x11` itself, because the window can fail there ("Failed to create swapchain: ErrorSurfaceLostKHR"); set it yourself (e.g. `wayland`) to choose |
| `D1_LINUX_NET` | `auto` (default: contained when the emulator has it, else lab), `contained` or `lab`; see below |
| `D1_PLAYER_NAME` | your Guardian's name (3 to 16 letters, digits, `_` or `-`; default `D1Guardian`): `config` and every start put it in `users.json` as the name the emulator signs in with. The launcher passes the name of your account on the project's servers for hosted runs |

## Play on This PC

```sh
./linux/d1-linux.sh prepare          # once: your ELF, the served manifest, the client patch (minutes)
./linux/d1-linux.sh config           # once: turns the local shadNet on in config.json / users.json (backs them up)
./linux/d1-linux.sh run              # Orbit; or: run mission1
```

`run` starts the servers and the activity host, waits for them (a mission's first start can take many minutes while its
schedule is encoded; it prints a line every 10 s), starts the game and stops everything when you close it or press Ctrl-C.
A folder for the run, with every log, is under `$D1_DATA/runs/`. Press X at the title.

`status` shows what is set up. Run it first when something is off.

## Play on our servers

```sh
./linux/d1-linux.sh prepare hosted   # once: writes only the client patch (no ELF or manifest: our servers have their own)
./linux/d1-linux.sh config           # once
./linux/d1-linux.sh hosted           # Orbit; or: hosted mission1 [ACTIVITY], hosted tower, hosted together
```

Our servers are multiplayer only: in the launcher every Play on them is `hosted together`, the Windows launcher's
`Start-D1Session.ps1 -Session together`, so you have one Guardian there. It is Orbit in the shared server set, where the testers invite each
other from the game's own roster; a Tower, Mission 1 or activity pick starts the same.
The relay client runs with `--session together` and says, before `ready`, which address and Guardian name you have in the set
(`d1-relay: peer address=10.78.0.<1-32> player=<NAME>`). The script hands the address to the emulator as `D1_NET_SELF` and signs in
with that name; neither is printed. If the line is missing or not that shape, or the relay does not know the session, the start stops with
"Our servers can't do Play together yet. Try again later." It needs the emulator build that ships with 0.1.29. This is offline-tested only.

`hosted tower` is the Windows launcher's Tower session: on our servers the Tower is Mission 1's own start (the hosted set plays
a short Mission 1, then Activity Rewards, hold CONTINUE, Tower North). The Windows launcher gives the relay `--session tower`
and the same emulator profile as the other sessions (`tools/launcher/Start-D1Session.ps1` `hostedTower`, the relay session is
`-Session`; `Start-D1ContainedBoot.ps1` takes tower as a relay session). The steps file `lab-agr-quick-only-steps.txt` and the
post-game watch belong to local servers (`d1-agr-run.ps1`) and are not used: the hosted servers run their own copy.

Put these in `${XDG_CONFIG_HOME:-~/.config}/ProjectTiger/`:

- `tester-key.txt` (or the older `tester-key`): the secret our servers know this PC by, one line, mode 600. `linux/d1_identity.py` makes it
  at the first Play. It is never printed or copied; `d1-relay` gets the file's path (`--key-file`).
- `launcher.env` (optional): a line `D1_RELAY_URL=...`. Without one, the script asks the project's API for the address with
  that secret, as the Windows launcher does (`GET https://d1reimagined.com/api/tester/relay`, the secret in a mode 600 header file,
  never on a command line). The script also looks for a `launcher.env` in `D1_SRC` and in the
  folder above `linux/`. You can instead set `D1_LAUNCHER_RELAY_URL` for one run. The script never prints, logs or writes this address. Only `d1-relay`'s own command line
  carries it (as on Windows), and the script takes it, the key and any `D1_RELAY_*` setting out of the environment before the
  emulator starts. `d1-relay`'s own logs in the run folder can name our servers: do not post `relay.log` or `relay.err.log` as
  they are.

How it starts (the same as the Windows boot, `tools/ps4_setup/Start-D1ContainedBoot.ps1 -Hosted`): no local server starts.
`d1-relay client --url ... --key-file ... --install-id ... --release ... --session orbit|mission1|tower` listens on the game's local
ports and carries them to our servers. The script waits for its `ready` line (up to 5 minutes for a cold set) and shows
its exact refusals (`server full`, `unknown key`, a port it could not bind), then starts the emulator on the contained network.
The install id is a UUID made once in `install-id` beside it. The release is the first line of `RELEASE.txt`
when the folder has one.

On a full set, `hosted` ends with exit code 75: wait a little and start again. An unknown key ends with 76 (the launcher's codes).

## The network: the emulator's own contained network, or the lab network

**Decision: This PC (`run`) and hosted play use the emulator's own contained network when it has one, and then nothing is set up
on the system. This PC on it is new on Linux and has not been tried in the game; `D1_LINUX_NET=lab` (after `net-up`) is the older
route.** The emulator (fork `src/core/net/d1_contained.cpp`, `d1_contained.h`) shows the game `10.77.0.2`, reaches the servers
on `127.77.0.2` (all of `127.0.0.0/8` is loopback on Linux, so no alias is needed), resolves only the names in
`tools/ps4_setup/d1-hosts.txt` (no `/etc/hosts` change) and refuses every other destination. With
`D1_NET_LOW_PORT_OFFSET` it moves the game's ports 80 and 443 to 20080 and 20443 on the host, which is why no root, no
`socat` and no `sysctl` are needed. The Windows boot already does this for hosted play and under Wine/Proton
(`Start-D1ContainedBoot.ps1`: the contained network, `Get-D1LowPortOffset` = 20000) and refuses the lab network there.

The script reads the emulator's binary for `D1_NET_CONTAINED` and `D1_NET_LOW_PORT_OFFSET` and chooses:

| Emulator | Network | Needs root |
|---|---|---|
| has both | contained, 80/443 at +20000 | no |
| has `D1_NET_CONTAINED` only | contained, ports 80 and 443 as they are | `net-up ports` once |
| neither (an older build) | the lab network: `10.77.0.2` on `lo` and `/etc/hosts` redirects | `net-up` once |

An emulator that also reads `D1_NET_MOVED_PORTS` gets one more thing on the contained network: when another program holds one
of the server ports, the relay (`--move-taken-ports`), or on This PC the script itself, opens a free one, says which, and the
game is told. This PC's 8788 (the loadout editor's) does not move.

That table is `run` and `hosted` with `auto`. `D1_LINUX_NET=contained` insists on the first two rows; `D1_LINUX_NET=lab` forces
the last one. macOS This PC (`macos/d1-mac.sh run`) still uses the lab network.

### `net-up` and `net-down` (the lab network)

```sh
./linux/d1-linux.sh net-up           # sudo: the lab address on lo, the hosts redirects, ports below 1024
./linux/d1-linux.sh net-down         # puts it all back
```

`net-up` adds `10.77.0.2/32` to `lo` (`ip addr add`, checked with `ip -4 addr show dev lo`), adds a marked block to
`/etc/hosts` (a backup `/etc/hosts.d1-backup-*` is made each time; `resolvectl flush-caches` runs when it exists) and sets
`net.ipv4.ip_unprivileged_port_start=80`, remembering the old value for `net-down`.

**Ports 80 and 443: the sysctl, not root relays.** Ports below 1024 need either root or that sysctl. The script uses the
sysctl: one command at `net-up`, nothing running as root while you play, no `socat` to install, no leftover root process after a
crash, and a reboot undoes it anyway (the Windows boot's own hint for Wine is the same sysctl). The cost is that, until
`net-down` or a reboot, any local program may bind ports 80 to 1023: on a single-user machine that is the lesser trade. If you
would rather not change it, build the emulator from the `d1` branch and use the contained network; or run your own root
`socat` relays from 80/443 to other ports, which this script does not do.

## Other commands

- `perfcheck`, from a second terminal while the game runs: GPU lines, busiest threads and where the time goes. It needs `perf`
  (Fedora `sudo dnf install perf`; Ubuntu `sudo apt install linux-tools-generic`) and may need
  `sudo sysctl kernel.perf_event_paranoid=1`.
- `D1_LINUX_EMU_ENV="D1_FPS=30"` sets emulator knobs for a run. Your own Vulkan driver choice (`VK_DRIVER_FILES`) is yours to
  set in the environment.

## The Linux release zip

A Linux release zip is the normal release with the Windows-only parts swapped for Linux ones (`linux/LINUX-RELEASE.md`): the
emulator is `bin/linux/shadPS4.AppImage` and the servers are in `bin/linux/servers/`. When `linux/` sits next to a
`RELEASE.txt` and a `bin/linux/` folder, `d1-linux.sh` uses those and needs only `D1_GAME`; `D1_USE_OWN=1` keeps your own settings
instead. `d1-launcher.py`, a Qt window laid out like the Windows launcher, runs the same commands. The home screen has the Play card ("Automatic" signs in to Orbit;
where a new Guardian starts is up to the game and the servers), the "What works now" card (`tools/launcher/what-works.txt` of the release) and a row of buttons: **Options**, **Setup**
(with how many checks pass), **Copy report** (keys and addresses removed), **Send report...**, **Items**, **Known issues** and
**Diagnostics** (pick a run, open its folder, clean up, check for updates). The gear opens Options too. Enter plays from the home screen.

- **Send report...** sends a bug report to the project after you press **Send**
  (`POST https://d1reimagined.com/api/reports`, a JSON `meta` part and one zip). After a Play failure the launcher also offers to open
  this dialog with the failed run selected and its recent startup output included. The dialog has a box for what happened, an optional contact,
  the run to include (default: the newest), the list of files, **Open the zip** to look at exactly what goes out, and the notice that logs can
  contain details about the PC. The zip holds `report.txt`, `system.txt`, the run's allowed logs and, for a failed start, `launcher-start.log`
  (an allow-list,
  at most 25 MB: the largest logs are left out first and `report.txt` says so). Tester keys, `wss://` addresses, install ids, the home folder,
  the user name, the PC name and the Guardian name are removed from every text, including the description. The meta carries the release and
  emulator commit, OS, CPU, RAM, GPU (from the emulator log), the time, your text and contact, and an install id: a random UUID made once in
  `~/.local/share/ProjectTiger/launcher/install-id.txt`. The key is never sent and no Authorization header is used. When the server cannot be reached
  the dialog offers to keep the report in `~/.local/share/ProjectTiger/launcher/pending-reports/`; the next start tries again (3 tries in all) and says
  when one was sent. `D1_REPORT_API` points the launcher at a test server (plain http only to 127.0.0.1 or localhost).
- **Updates** (release folders only): at start the launcher asks `https://d1reimagined.com/api/releases/latest` whether a newer release
  exists and shows **Update to X.Y.Z** in the top bar. The button asks first, then downloads `ProjectTiger-linux-X.Y.Z.zip`, checks its
  SHA-256 against `SHA256SUMS-linux.txt` (and the digest the release lists, if any), unpacks it into `.update/`, checks every file against the
  release's own `SHA256SUMS.txt`, and swaps the files in one by one, keeping each old file in `.update/backup-X.Y.Z/`. If a step fails, or the
  launcher is cut off, the files are put back (at the next start for a cut-off). While one launcher updates the folder, a second one leaves the
  update alone (a lock on the folder). Never written: `bin/linux/user/`, `linux.env`,
  `tester-key.txt`, `config.json`, `paths.json`, `launcher.env`; files the new release does not have are left alone. Paths outside the release,
  symlinks and a zip that holds another version than announced are refused. The launcher restarts when it is done; an update is not offered
  while the game or the item manager runs. **Check for updates** (Diagnostics) asks on demand; Advanced has "Don't look for updates at start"
  (`D1_NO_UPDATE_CHECK=1`, also read from the environment). `D1_UPDATE_API` points at a test server. A release whose Linux zip is not attached yet
  is not offered. The unpacked emulator of the old AppImage (`$D1_DATA/appimage/<size-time>/`) is deleted after an update.
  **In the background:** while the launcher runs it looks for a newer release every 30 minutes, give or take up to 5, and downloads, checks
  (the same checks) and unpacks it into `update-staging/<tag>/` without touching the install; `update-staging/ready.json`
  (`{"tag", "dir", "sha256"}`) is written last, and the banner says "Update <tag> ready: applies next time you start". At the next start,
  before the window, a staged release that is newer, whose zip still has its SHA-256 and whose files still match the release's own
  SHA256SUMS.txt is swapped in with no prompt and the launcher restarts; anything else staged is deleted. `D1_NO_UPDATE_CHECK=1` turns
  this off too.
- **Client knobs from the server.** Before each Play the launcher asks `https://d1reimagined.com/api/client-knobs` (3 s; `D1_CLIENT_KNOBS_URL`
  sets the address, `D1_NO_REMOTE_KNOBS=1` turns it off) for `{"version": 1, "env": {"D1_KNOB": "1"}}` and adds the accepted knobs to the
  game's environment. A key must be on the release's `tools/launcher/remote-knobs.allow` (crash-guard and fix switches only; a missing file allows nothing; anything else is dropped as "not allowed"). Keys are `D1_[A-Z0-9_]{1,60}`, values `[A-Za-z0-9_.,+-]{0,64}`, at most 64; names with PATH, DIR, ROOT, REPO, URL, API, HOST, ADDR,
  KEY, TOKEN, EXE or CMD, `D1_LAUNCHER_*` and the update and knob switches are never taken. A knob you set (environment or `linux.env`) wins.
  The last good document is kept in `client-knobs.cache.json` and used when the server cannot be reached. The applied keys (never values) go
  to the launcher's log pane.

- **Options** (Display, Controls, Servers, Advanced) writes `~/.config/ProjectTiger/linux.env`. Display: render size, window mode, frame rate target,
  Keep game speed with its lowest frame rate, the frame counter, the 60 Hz option and the **Test teleport** (testing only; the switch names your key, F1 by default: a Teleport forward
  button in the game's settings panel (F10 unless you changed it), for getting past stuck doors while testing missions; it sets `D1_TELEPORT=1`). Controls: the PC layout, keyboard prompts, invert Y and the mouse
  sensitivities. Servers: Our servers or This PC, where Play starts on This PC (Orbit, Mission 1), **Project Tiger account** (a name and a password, never needed to play: your Guardian on another PC, and the website's players' pages) and your Guardian name.
  On This PC the game's own character creation always opens at
  sign-in until a Guardian exists (race, gender, class: Titan, Hunter or Warlock, and the look), and the Guardian is saved between sessions with its class's
  starting gear (the responder's `D1_CREATE_IF_NEW`, set by `d1-linux.sh` for every This PC run; the old "Guardian on This PC" choice and
  `D1_CREATE_GUARDIAN` are gone). An account has up to three Guardians with one vault: **Start over on This PC** puts all of them
  aside (the folder the session's servers use, as `d1-linux.sh store-dir` (`d1-mac.sh store-dir`) says, with `.<time>` added; nothing is deleted) so creation is offered again, for another class. It refuses while a This PC session is running, whoever started it (`d1-linux.sh running`). **Tower characters** (on by default, `D1_LAUNCHER_TOWER_NPCS=0` turns it off) places the characters of all three Tower areas in a This PC Orbit session
  (`tools/ps4_setup/d1-tower-npcs.py`; a failure costs only the extra characters), and **Start the item manager with the game** (on by default, `D1_LAUNCHER_START_ITEMS=0` turns it off)
  starts the item manager with every Play on This PC and ends it with the game, as on Windows, without opening the page (F10 > Tester does). Advanced: the game and update folders and the developer options. There is no key-binding page on
  Linux yet.
- **Setup** has the game folder and the checks (tools, folders, servers, game files, network, emulator settings, ports), each
  with a Run button, and **Set up everything**.
- On the project's servers Play first asks for your account: the Guardian name other players see (and "Start fresh" or "Jump in" the first time), as the
  Windows launcher does; Options > Servers > Change name... changes it.
- **Missions & strikes** (This PC only; experimental) lists the story missions, strikes and raids of `tools/launcher/activities.tsv` and plays the
  chosen one with a ready-made Guardian: `d1-linux.sh run mission1 INDEX`.
- **Items** on This PC starts `tools/item_manager/item_manager.py` with the launcher's own `python3` (the tool needs nothing else)
  and opens its page, `http://127.0.0.1:8777`, in your browser: look at and change what your Guardian carries while the game runs (`d1-linux.sh
  items-env` tells it where this script's runs and the game's data are). The first start downloads the item names. It ends when the launcher closes.
  On our servers the button works while a session runs and the server offers items: the launcher picks a free port on `127.0.0.1` and gives it to
  `d1-linux.sh hosted` as `D1_LAUNCHER_ITEMS_PORT`, which passes it to the relay client (`--items-port`) and writes the relay's answer to
  `relay-items.txt` in the run folder (the port, `none` or `cannot-bind`). The button opens `http://127.0.0.1:<port>` only when the answer is the chosen port;
  otherwise it is greyed out and its tooltip says why. The settings panel's "Open TIM" and "Give items" get `D1_ITEMS_URL` under the same condition, decided once at the start; on This PC it gets the address of the one that came with the game.

An AppImage is unpacked once and started through its own `AppRun`, which execs the emulator, so closing the game or pressing
Ctrl-C ends the emulator itself. A Linux emulator is built against the glibc of the machine that built it: use the AppImage
from the project's CI, not one built on a rolling distribution, or it may refuse to start on older systems.

## What is not proven yet

Written from the project's sources and checked only statically (`bash -n`, and `status` on a machine with nothing set up).
Not yet run on a Linux desktop by us: `prepare`, `config`, `run` and `hosted` with the contained network, the lab-network
fallback, and `perfcheck`. If you are the first to run one, say so in your report with the output of `status`, the emulator's
commit, your distribution and GPU, and the run folder's `emulator.log` with game material removed.

## Undo

`net-down` (if you used `net-up`). The files the script wrote are in `$D1_DATA`; `config` left backups beside `config.json`
and `users.json` (`*.d1-backup-*`). Your dump was never changed.

## The same launcher screen as Windows

`d1-launcher.py` shows the React screen of the Windows launcher (`tools/launcher/ui`, built with `npm ci && npm run build`) in Qt's web
engine: the same choice (Our servers, This PC), the same pages, friends and This PC's tools.
Click **Play** (`Play-Linux.sh`): the first start installs what it needs by itself (`linux/d1-bootstrap.sh`). It uses a Python 3.10 or newer if the system
has one, else downloads a pinned python-build-standalone build (checked against a SHA-256 in the script); makes a venv in
`${XDG_DATA_HOME:-~/.local/share}/ProjectTiger` with pinned `PyQt6` and `PyQt6-WebEngine` (kept on later starts, redone only when the pins change); and installs
the system libraries the web engine and the emulator load (NSS, libxkbcommon, a Vulkan loader and so on) through the distro's package manager (apt, dnf, pacman
or zypper) after one permission prompt (pkexec, or sudo in a terminal). With no prompt available or a package manager it does not know, it prints the package
list and carries on. The emulator's AppImage unpacks itself (`APPIMAGE_EXTRACT_AND_RUN=1`), so FUSE is not needed. `D1_LAUNCHER_SELFTEST=1 ./Play-Linux.sh`
exits 0 once the page reports `ui/ready` (1 after 60 s). The release zip carries the built files in `linux/ui/` (a source checkout uses `tools/launcher/ui/dist`);
`d1_ui_bridge.py` is the host side of the page's bridge (`tools/launcher/ui/src/bridge/messages.ts`), served from `127.0.0.1` and open to nothing else.
Without PyQt6-WebEngine, or without the built files, the older widget window opens and says what to install.
Discord rich presence is on by default, as on Windows: `d1-linux.sh` gives the emulator `D1_DISCORD=1` and a `D1_DISCORD_STATE` named after the session ("In orbit" for Orbit and Play together, the picked activity's name from `tools/launcher/activities.tsv` or "A Guardian Rises" for Mission 1, "The Tower"). Settings > "Show what I'm playing in Discord" (`D1_LAUNCHER_DISCORD=0` turns it off); your own `D1_DISCORD`, `D1_DISCORD_STATE` or `D1_DISCORD_APP_ID` in `linux.env` wins. The presence itself is drawn by the emulator, and Discord's own activity sharing must be on; an emulator build without these knobs ignores them. `macos/d1-mac.sh` does the same. While you play, the line follows what you are doing (the activity and its place, and your fireteam's size in an activity), on This PC and on the hosted servers; d1native shows it too.

Players' PCs connect straight to each other where they can (less delay); each then sees the other's internet address. Settings > "Connect straight to other players" (`D1_LAUNCHER_DIRECT=0` turns it off; the relay client gets it as `D1_DIRECT`). The same switch is for going on with a player's PC when Our servers are down ([how](../docs/players-pcs-take-over.md)).

The game language (Settings: English, French, Spanish, German, Italian, Japanese, Portuguese (Brazil)) is `D1_LAUNCHER_LANGUAGE` in `linux.env`; each start writes it to the emulator's `General.console_language`. The voices of This PC follow it (`macos/voices.sh`). The home screen lists only the languages your copy of the game has data for: the launcher reads the 2-byte locale in the header of each `.pkg` in the game's and the update's `packages` folders (`d1_ui_bridge.package_languages`; the locale codes are those of `ps4/d1-server/crates/d1-pkg/src/manifest.rs`). The first scan reads about two thousand headers, so it runs on a worker thread and the list reaches the page when it is ready (all seven until then). When it cannot tell (no game folder yet, the base `packages` folder missing, empty or with an unreadable package) it sends no list and all seven are offered; an unreadable update folder only adds nothing. A saved language the copy lacks stays in the list, marked "(not in your copy of the game)". The hosted servers need nothing per language: no server crate reads the console language.

**Options** on the home screen opens the settings pages of the web UI, the same as on Windows: Display (render size, window mode, frame rate, keep game speed, the counter, the 60 Hz clock), Controls (the PC layout, key prompts, invert look, the sensitivities), Keys (a key, side button or wheel turn per action; see below), Game (Discord, without the emulator, Tower characters, never kick for inactivity, Year 1 gear, the item manager), and Servers (the servers choice, the tester key, the Guardian name and, for This PC, Start over; each applies at once; removing a saved key is in **Other settings**). Each saves only its own keys in `linux.env` (`mac.env` on macOS); **Other settings** opens the Qt Settings page for the rest. A choice a start script does not apply would be left out (`d1_ui_bridge.DISPLAY_UNSUPPORTED`; none is today), and one this release lacks is greyed.

The keys of the **Keys** page are kept in `~/.config/ProjectTiger/input/` (`d1-pc.ini` and `d1-kbm-prompts.ini`, the files the Windows launcher writes). A start copies them into the emulator's `input_config` and puts the emulator's own files back when the game ends, or at the next start after a kill. With every key at its default there is nothing to copy, and the keys set in the game's settings panel are used. They need the PC layout; the native game has its own keys (in its settings panel).
The page's **Shortcuts** group moves the emulator's hotkeys the same way on Linux and macOS: the test teleport (F1 by default), the settings panel (F10), fullscreen (F11), the screenshot (F12),
mouse as stick (F7) and reloading the key file (F8). Only a changed one is written, and an emulator build that does not read a name ignores it.

The test teleport reaches the game on This PC only. Setup, Settings, Diagnostics and the
report screens stay Qt pages: reach them from the **Launcher** menu. Offline checks: `tests/test_launcher_web_ui.py`. The macOS launcher is this same file
(`macos/d1-launcher.py` in the macOS zip), driving `d1-mac.sh`.

## Playing without the emulator (d1native)

Settings > "Run without the emulator (experimental)" (`D1_LAUNCHER_NATIVE=1`) is offered when the source has a `native/` folder (not in the macOS launcher). On Our servers and This PC alike, the Linux release zip starts the d1native it brings ready-built (`native/d1native`, built on Ubuntu 22.04, so glibc 2.35 or newer; `native/d1native.release` names its source commit): no compiler or headers needed, and `make` is never run. It still needs Vulkan, SDL3 and OpenSSL 3 from the system at run time; Play checks for them first and names the missing one. The zip does not bring SDL3, and Ubuntu 22.04 and 24.04 have no SDL3 package, so there the native game needs an SDL3 you install yourself (or play with the emulator). A source checkout (and a release without a matching binary) builds d1native first (`make d1native`; the first time can take a minute, and it needs gcc, make, python3 and the Vulkan development files, Fedora: `sudo dnf install gcc make python3 SDL3 openssl fontconfig vulkan-loader-devel`; the output goes to `$D1_DATA/d1native-build.log`) and then starts it in the emulator's place with the 60 Hz client patch, on the lab network (the Network step). Stop also ends a running build. A failed build stops the start. Without gcc, make or python3 an already built d1native still starts, and the log says it could not be rebuilt. Without the native files (a release zip that shares `linux.env`) Play uses the emulator, with a line in the log. **Network:** d1native has no contained network on Linux, so This PC needs the Network step with it too. Only the names in `tools/ps4_setup/d1-hosts.txt` are redirected to our servers, or to This PC's own (`/etc/hosts`, `net-up`); any other name or address the game asks for is not blocked and goes out as from any other program, where the emulator's contained network refuses it. `D1_LINUX_NET=contained` with the switch on stops with a message that says this.
