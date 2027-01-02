<!-- SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Project Tiger on macOS (Apple Silicon)

## Tester release zip (start here)

`ProjectTiger-macos-<version>.zip` carries the emulator, the servers and this runner, so nothing needs building.

- A Mac with an **Apple chip** (M1 or newer) and **macOS 26 or newer**. **Intel Macs do not work.** The emulator is an x86_64 program that
  runs through Rosetta 2 (the starter offers to install it; or `softwareupdate --install-rosetta --agree-to-license`).
  With an arm64 build of the emulator ([how to build it](../emulator/documents/building-macos-arm64.md)) in `bin/macos/`, Rosetta is not needed and not installed.
- Your own decrypted PS4 dump of Destiny build **56578** (package `01.33`). No game files ship in the zip.

1. Unzip it, open Terminal and clear macOS's download mark once: `xattr -dr com.apple.quarantine <the unzipped folder>`.
   The programs are not signed, so without this Gatekeeper refuses to open them. (Or right-click `Play-macOS.command` > Open, then confirm.)
2. Double-click `Play-macOS.command`. Choose **2) First-time setup** once: it asks for the game folder, writes the client
   patch and sets the emulator up. It uses `sudo` for the network aliases (once per boot of the Mac).
3. Choose **1) Play on our servers** (hosted play on the VPS; `hosted together`, the shared server set, so you have one Guardian there). Nobody needs a key: the first Play gets this Mac an identity of its own.

Local play (the servers run on your Mac, no VPS) is `macos/d1-mac.sh prepare`, `net-up`, `config`, then `run`, as described below; the
release already points `d1-mac.sh` at `bin/macos/` (set `D1_USE_OWN=1` to use your own build instead). Maintainers: [MACOS-RELEASE.md](MACOS-RELEASE.md).

The rest of this file is the runner's own reference.

Local/contained runner and setup helper (`d1-mac.sh`) for macOS Apple Silicon running the x86_64 `shadPS4` fork build under Rosetta alongside native macOS builds of the D1 servers.

## Prerequisites

- Your own decrypted PS4 dump of Destiny build **56578** (package `01.33`). No game files ship here.
- Built server binaries in `$D1_SRC/ps4/d1-server/target/release` (`d1-responder`, `shadnet-server`, `d1-activity-host`, `d1-pkg`, `d1-oracle`).
- Built emulator (`shadps4`, branch `d1`) at `$D1_EMU`.
- `socat` for loopback ports `80`/`443` relays (`brew install socat`).
- For controllers: add **Terminal** under **System Settings -> Privacy & Security -> Input Monitoring** and restart Terminal.

## Configuration and Usage

Folders of releases before the rename are moved to the names below at the first start, with a link left at each old name
(`linux/d1-folders.sh`; nothing is copied or deleted). Going back to an older release: its network-rule removal does not know the
new `pf` anchor name (`com.apple/projecttiger`), so remove the rules with this release first.

Keys and shortcuts (the test teleport on F1 by default, the settings panel on F10 unless you changed it) are changed on the launcher's Keys page, as on Linux ([linux/README.md](../linux/README.md)).

Settings can come from the environment or `~/.config/ProjectTiger/mac.env` (`KEY=VALUE`):
- `D1_GAME`: path to base dump folder (`eboot.bin`, `sce_sys`, `packages`)
- `D1_UPDATE`: update dump folder (defaults to `${D1_GAME}-UPDATE`, or `${D1_GAME}-patch`). The emulator only loads an update with one of these two names next to the game folder; a start stops with the folder to rename when the program that would run is the old 1.00 one. Nothing is renamed or moved for you.
- `D1_SRC`: path to `project-tiger-source` checkout
- `D1_LAUNCHER_WIDTH`, `D1_LAUNCHER_HEIGHT` (render size for `config`), `D1_LAUNCHER_FPS60=1` (the 60 Hz game clock), `D1_LAUNCHER_TOWER_NPCS=0` (This PC: only Tower North's characters): as in [linux/README.md](../linux/README.md)
- `D1_EMU`: folder holding built `shadps4`
- `D1_DATA`: output folder for generated files and run folders (defaults to `~/Library/Application Support/ProjectTiger/data`)

A start also stops, and says what to copy again, when package or module files the game needs to start are missing, damaged or still
encrypted: the same check as the Windows Setup. The packages are read once per copy (`package-check.json` in the data folder).

Run order:
1. `./macos/d1-mac.sh prepare` — unwraps `eboot.bin` (`d1-self-to-elf.py`), builds `manifest-56578.bin`, and writes the Orbit patch XML. That list names the English voices; with another language chosen in Settings, `run` builds that language's list beside it once (`manifest-56578-fr.bin`).
2. `./macos/d1-mac.sh net-up` — adds `10.77.0.2` loopback alias and hosts redirects (`sudo`, once per boot).
3. `./macos/d1-mac.sh config` — backs up and configures `config.json` and `users.json` for local `shadNet`.
4. `./macos/d1-mac.sh run [orbit|mission1|PROFILE]` — resolves the profile (`d1-profile.py`), starts servers/relays, and launches `shadps4`. (`mission1.env` mirrors `tools/launcher/Start-D1Session.ps1` + `tools/ps4_setup/d1-agr-run.ps1`.)

## Play on Our servers

The game plays on our servers (the VPS) through `d1-relay`. Nothing runs locally except `d1-relay` and the emulator, and nothing talks to any service except our servers. It needs only `d1-relay` from the server programs (`cd $D1_SRC/ps4/d1-server && cargo build --release`, natively on the Mac) and the emulator.

```sh
./macos/d1-mac.sh prepare hosted   # once: writes only the client patch (no ELF or manifest: our servers have their own)
./macos/d1-mac.sh net-up           # sudo, once per boot of the Mac
./macos/d1-mac.sh config           # once: backs up and sets config.json / users.json
./macos/d1-mac.sh hosted           # Orbit; or: hosted mission1 [ACTIVITY], hosted tower, hosted together
```

`hosted tower` plays a short Mission 1, then Activity Rewards, hold CONTINUE, Tower North, as on Linux and in the Windows launcher. `hosted mission1 ACTIVITY` asks for a 56578 activity index (1 to 65535, `tools/launcher/activities.tsv`).

Put these in `~/.config/ProjectTiger/`:

- `tester-key.txt` (or the older `tester-key`): the secret our servers know this Mac by, one line, mode 600, made at the first Play. The script never prints or copies it and hands `d1-relay` the file's path (`--key-file`).
- `launcher.env` (optional): a line `D1_RELAY_URL=...`. Without one the script asks the project's API for the address with that secret, as the Windows launcher does (`GET https://d1reimagined.com/api/tester/relay`, the key in a mode 600 header file, never on a command line). It also looks for a `launcher.env` in `D1_SRC` and in the folder above `macos/`. `D1_LAUNCHER_RELAY_URL` sets it for one run. The script never prints, logs or writes the address, switches xtrace off, and takes it, the key and any `D1_RELAY_*` setting out of the environment before the emulator starts. `d1-relay`'s own logs in the run folder can name our servers: do not post `relay.log` or `relay.err.log` as they are.
- `D1_PLAYER_NAME` (in `mac.env` or the environment): the Guardian name the emulator signs in as (3 to 16 letters, digits, `_` or `-`; default `D1Guardian`), set in `users.json` at `config` and at every hosted start.

On macOS `lo0` carries only `127.0.0.1`; Linux routes all of `127.0.0.0/8`. `net-up` therefore adds `127.78.0.1` to `127.78.0.32` (where `d1-relay` stands in for the other players in the shared set), `10.77.0.2` (what the game sees) and `127.77.0.2` (the host side of the emulator's contained network), and `hosted` stops with a message naming `d1-mac.sh net-up` when one it needs is missing, this start's own `127.78.0.<n>` included (binding an address that is not on `lo0` fails with `EADDRNOTAVAIL`). The launcher window plans that step by itself.

The Windows build under CrossOver (Wine) on a Mac needs these aliases too for Our servers: `127.77.0.2` (its boot stops early with a message when that one is missing) and `127.78.0.1` to `127.78.0.32`, because the game there is also given its address in the shared set. In macOS Terminal (outside CrossOver) run once `sudo ifconfig lo0 alias 127.77.0.2 up; for n in $(seq 1 12); do sudo ifconfig lo0 alias 127.78.0.$n up; done`, then start again; repeat after each restart of the Mac. (`d1-mac.sh net-up` also adds them.)

Which network `hosted` uses is `D1_MAC_NET` (`auto`, `contained`, `lab`):

| Emulator | Network | Ports 80 and 443 |
|---|---|---|
| has `D1_NET_CONTAINED` and `D1_NET_LOW_PORT_OFFSET` | contained (`127.77.0.2`) | the emulator uses 20080 / 20443: no root |
| has `D1_NET_CONTAINED` only | contained | root `socat` relays (`brew install socat`; asks for `sudo` at the start) |
| neither (an older build) | the lab network (`10.77.0.2` and the hosts redirects of `net-up`) | root `socat` relays |

`d1-relay` always listens for the guest's ports 80 and 443 at 20080 and 20443 (`--low-port-offset 20000`: macOS lets only root bind a specific address below 1024) and for the loopback only on the shadNet ports 31313 and 31315 (`--loop-ports`). `status` shows the network, the key and whether the relay is built, never the address.

With the contained network, no `socat` relays and an emulator that reads `D1_NET_MOVED_PORTS`, a port another program holds is
moved to a free one (`--move-taken-ports`), and the script says which.

On a full set `hosted` exits with 75 (wait and start again); an unknown key exits with 76. Press X at the title. Closing the game or Ctrl-C stops the relay and the root relays.

Not yet proven on a Mac: all of the above was written from the Linux runner and the relay's own sources and checked offline only (`tests/test_macos_tools.py`). The contained network on macOS and the `socat` path have not been run.

## The launcher window

`Play-macOS.command` opens the same launcher as Windows and Linux: `d1-launcher.py` (the one file in `linux/`, copied to `macos/` in the zip) shows the
React screen of the Windows launcher from `macos/ui/` and drives `d1-mac.sh`. The first start installs what it needs by itself
(`macos/d1-bootstrap.sh`: a Python 3.10 or newer, else a pinned python-build-standalone build checked against a SHA-256; a venv in
`~/Library/Application Support/ProjectTiger` with pinned `PyQt6` and `PyQt6-WebEngine`; Rosetta 2 on Apple Silicon); if that fails the starter says why and shows its text menu instead. The launcher reads and writes `~/.config/ProjectTiger/mac.env`, the file `d1-mac.sh` reads (set the game folder on the launcher's Setup page, or keep using the menu).
Not yet run on a Mac.
