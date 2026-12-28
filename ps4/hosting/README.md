<!--
SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
SPDX-License-Identifier: GPL-2.0-or-later
-->
# Run "Our servers" on your own machine

This folder is the hosted server's own session machinery: the scripts and templates that turn a tester pressing Play
into a running set of servers. You can run it on your own machine with one command, change a server, restart a set, and
deploy the same files to a real host later.

It is **not** the old "This PC" mode. "This PC" is the launcher starting the servers itself with its own profile. Here the
servers start the way the hosted ones do: through the relay, a slot launcher and a per-session set runner, with the same
session templates.

**Status: everything here is offline.** The tests (`tests/test_hosting_*.py`) render every template, run the overlays on a
fake release folder, check the slot launcher's refusals in a dry run and parse every script. Nobody has yet run `up`
end to end, started a set from these scripts, built the container, or played the game against it. "Not yet verified" at
the end lists what that means.

## The pieces and how a session flows

```
 game PC                       your machine (up, or the hosted server)
 ───────                       ─────────────────────────────────────────────────────────────────────────────
 d1-relay client ──WebSocket──► d1-relay server        keys.json: key -> tester id; asks for a session
                                  │ launches a set:    D1R_SLOT D1R_TESTER D1R_SESSION D1R_ACTIVITY ... set
                                  ▼
                               d1-slot start           checks every D1R_* value (slot, tester, session, addresses,
                                  │                    store and log folders, activity, account), writes
                                  │                    <env dir>/<slot>.env, then starts the set under one of
                                  │                    systemd (d1set@<slot>.service) or a process group + pid file;
                                  │                    returns when :443 accepts or the set has ended
                                  │                    (a failed start, at once), at the latest after 280 s
                                  ▼
                               d1-set-run <slot>       one set, every time:
                                  │                      1. a self-signed certificate for the sign-on names
                                  │                      2. d1-render-env: sessions/base.env + sessions/<session>.env
                                  │                         + forced values -> server-environment.txt
                                  │                      3. overlays: a pick (d1-pick-gate, d1-activity-env), orbit's
                                  │                         scripts (d1-orbit-env), the player store, pick arming,
                                  │                         your dev override
                                  │                      4. starts, on 127.77.<slot>.2 / .1:
                                  ▼
        d1-activity-host :4110   d1-responder :80/:443   shadnet-server :31313   d1-responder (loopback)   post-game watcher
                                  ▲
                               the relay probes <slot's lab address>:443 and answers the client "ready"
```

Three sessions exist: `orbit` (a geared Guardian in orbit with the Director open), `mission1` (A Guardian Rises, hand
played, or a chosen activity from `activities.allow`) and `tower` (mission1 with the quick schedule, then the Tower).
Each tester gets their own set on their own pair of loopback addresses `127.77.<slot>.2` (the lab address, role 0) and
`127.77.<slot>.1` (loopback, role 1). The servers still tell the client `10.77.0.2`: the client's relay listens there.

| File | What it is |
|---|---|
| `up` | the one command: build, release copy, key, settings, relay |
| `d1-slot` | the relay's launch and stop command: validates, supervises |
| `d1-set-run` | runs one set |
| `d1-render-env` | renders a session's environment from `sessions/` |
| `d1-activity-env`, `d1-orbit-env`, `d1h_overlay.py` | the script-bridge overlays |
| `d1-pick-gate` | may a picked activity apply to this store? |
| `d1-together-players` | the shared set's player list (name, store folder), written by `d1-slot` |
| `d1-release` | assembles the release copy a set runs from |
| `d1-tower-areas` | the Tower's all-areas world tables (from the repo's own fixtures) |
| `d1-geared-profile` | orbit's geared profile (needs your eboot) |
| `d1-store-unlock-sync` | brings a saved account's unlock flags to the session's list, through the store's control file (backup first) |
| `d1-canary` | the headless check a staged release passes |
| `d1-retention`, `systemd/`, `install-systemd` | the hosted server's units, retention timer and sudoers rule |
| `d1-keys-pull`, `d1-recycle-idle` (+ `systemd/` timers) | hosted server only: the tester keys from the website into the relay's keys file every minute (a failed fetch keeps the last good file); sets still on an older release restart once empty (after 04:00Z: a 10-minute notice in #tester-chat first). Not installed by `install-systemd` and not used by `up`. |
| `sessions/*.env`, `activities.allow` | the session templates and the activity allowlist |
| `d1h-common.sh`, `hosting.env.example` | the settings (`D1H_*`) every script reads |
| `Containerfile`, `compose.yaml` | the container route (not yet run) |

## Quick start (Linux, or WSL2 on Windows)

You need `bash` 4.4 or newer, `python3`, `openssl`, `setsid` (util-linux), a Rust toolchain (`cargo`) and, for
`d1-oracle`, libclang (`LIBCLANG_PATH` if it is not found). Running as root, or one setting once, lets the responder bind
ports 80 and 443: `sudo sysctl -w net.ipv4.ip_unprivileged_port_start=80`. Nothing else needs root and nothing needs systemd.

```sh
# your own files, see "Inputs you bring" (all optional for a first look; --dry-run says what is missing)
export D1_EBOOT=<your eboot.elf>  D1_MANIFEST=<your manifest .bin>
ps4/hosting/up --dry-run     # says what it would do and what is missing; writes nothing
ps4/hosting/up               # builds, assembles the release copy, makes the key, runs the relay (Ctrl-C stops everything)
```

`up` does, in order: checks tools and loopback; builds `d1-responder d1-activity-host shadnet-server d1-oracle` with one
cargo call (as the hosted server does) and `d1-relay` with another; assembles `<home>/root/releases/<rev>` like
`d1-release` and points `<home>/root/current` at it; builds the Tower tables; makes **one** tester key the first time
(`<home>/tester-key.txt`, mode 0600, never printed) and the relay's `keys.json` (the key's SHA-256 only); writes
`<home>/hosting.env`; prints what to give the client; then runs the relay in the foreground on `127.0.0.1:8475`. `<home>`
is `$XDG_STATE_HOME/d1-hosting` (else `~/.local/state/d1-hosting`); `--home DIR` changes it. Other options: `--tester ID`,
`--listen ADDR:PORT`, `--max-sets N`, `--build` / `--no-build`, `--release` (publish a new release copy), `--dev` (see
below), `--stop-sets`.

`up` always supervises sets as plain process groups (`D1H_SUPERVISOR=process`): `d1-slot` starts `d1-set-run` under
`setsid` in a clean environment (only `PATH`, `HOME`, `LANG` and `D1H_ENV_FILE`: nothing from your shell, such as
`D1_STORE`, reaches the servers, as with the systemd unit), keeps `<slot>.pid` (the pid and its start time), and stops it by
signalling the whole group, only after checking that the pid's start time and command line still match (a reused pid is
never signalled; a stale file is removed). There are no memory or CPU limits in that mode. A relay killed with SIGKILL
leaves its sets running: stop them with `ps4/hosting/up --stop-sets` (`--dry-run` lists what it would stop).

`--listen` takes any address, but the relay speaks plain WebSocket: keep it on `127.0.0.1`, or inside the container whose
published port is `127.0.0.1` (`compose.yaml`). `up` warns about any other address.

**Loopback addresses.** The sets bind `127.77.<slot>.1` and `.2` and the relay probes them. Linux answers on the whole
`127.0.0.0/8`, so there is nothing to set up. macOS has only `127.0.0.1`: use the container, or add the aliases
(`sudo ifconfig lo0 alias 127.77.<n>.1 up` and `.2`, for each slot). Native Windows is not supported: use WSL2 or the
container.

### Container (Windows, macOS) - not yet run

```sh
docker compose -f ps4/hosting/compose.yaml up --build
```

`Containerfile` and `compose.yaml` run the same `up` inside a Linux container, with the repository mounted at `/repo`,
cargo's output and `up`'s state in volumes, your own inputs mounted read-only from `D1_HOSTING_INPUTS` (a folder outside
the repository), and only `127.0.0.1:8475` published. Nobody has built this image. To take the key out, copy it to a folder
outside the repository (`docker compose -f ps4/hosting/compose.yaml cp hosting:/state/tester-key.txt <folder>`); it is a
secret.

## Inputs you bring

The repository holds no game material. These files come from your own copy of the game and never go into git, a backup
that leaves your machine, or a log. `up` takes them from environment variables; the scripts read the `D1H_*` setting in
the right-hand column.

| Input | What it is | How you get it | Setting | Without it |
|---|---|---|---|---|
| `D1_EBOOT` | the plain ELF of the build-56578 executable; the servers read it as their codec | `tools/ps4_setup/d1-tester-setup.ps1 -MakeManifest` writes it from your dump (PowerShell; written for Windows, not run on Linux by us), checked against the pinned hash. `ps4/BOOTSTRAP.md` section 1 describes the dump itself | `D1H_EBOOT` | nothing starts: the activity host builds its message codec from it and stops without it, so `up` reports it as missing and stops before step 3. (Seen in a real run: without it every session ended with "activity host exited before listening".) |
| `D1_MANIFEST` | the served content manifest `later-56578-full_en.bin` | the same `d1-tester-setup.ps1 -MakeManifest` runs `d1-pkg manifest` over your packages and checks the pin. `ps4/BOOTSTRAP.md` 3a has the Linux command | `D1H_MANIFEST` | sets start, but the responder serves a 2-byte manifest and the client cannot sign in (`RESPONDER-KNOBS.md`) |
| `D1_NODE` | Node 22, for the mission-script sidecar | your package manager; `up` falls back to `node` on `PATH` | `D1H_NODE` | script overlays are skipped (below) |
| `D1_TIGER_DIR` | a built checkout of Blam Network's tiger (MIT) with BullShcript built | `npm install`, then `npm run build -w @blamnetwork/bullshcript` (`tools/ps4_setup/README.md`, "for the script bridge") | `D1H_TIGER` | script overlays are skipped |
| `<D1H_PRIVATE>/staging/content-cache/` | pre-extracted content entries (`<tag>.bin`) the talent-grid tool reads, so a new Guardian's subclass and the items the item manager gives get their own talent grid (the item manager needs the definition of every grid in table `80a5e227`), and the responder reads what a perk costs from (table `80a5e242`; without `80a5e242.bin` every weapon and armour perk is refused) | `tools/ps4_setup/d1-talent-grid.py` (`entry()`) writes them there itself: when `D1_ORACLE`, `D1_PKGDIR`, `D1_BUILDS` and `D1_BUILD` are set it runs `d1-oracle oodle entry` on your game packages on demand and keeps the result in `D1_STAGING/content-cache`; with any grid it also writes `80a5e242.bin`. A cache filled before that has no `80a5e242.bin`: add it by running the tool once more. Filling the folder is your side of it: run the tool with `D1_STAGING` set to `<D1H_PRIVATE>/staging` and `D1_PKGDIR` set to your packages (a set's sandbox cannot write under `D1H_PRIVATE`, so the set only reads what is there) | `D1H_PRIVATE` | a new Guardian keeps the copied talent grid, and the responder logs why |
| `D1_BUNDLES_DIR` | the private content-bundle export (`<world>.json` per world) | no tool in this repository writes it: `tools/ps4_setup/d1-bundle-rows.mjs` reads your packages into rows (CSV) but not this export, and neither `tools/content_capture` nor `ps4/capture-rig` makes it. A maintainer makes it; ask | `D1H_BUNDLES` | script overlays are skipped |

When the last three are missing, `up` sets `D1H_SCRIPTS_OPTIONAL=1`: a set starts without its script overlay and says so
in `set.log` (an orbit set's Director worlds then run without their scripts; a mission1 pick plays plain mission1). On the
hosted server the variable is 0 and a missing input refuses the set.

The item and talent tools (`tools/item_manager/{talent_node,grids,item_manager}.py`, `tools/ps4_setup/{d1paths,d1-talent-grid,d1-character-fixup}.py`)
and `items.tsv` are copied into each release by `d1-release`; the session template points the responder at them
(`D1_TALENT_NODE_TOOL`, `D1_PYTHON`, `D1_STAGING`, `D1_ITEM_MANAGER_DATA` under `<D1H_CACHE_ROOT>/item-manager`, which `up`
creates and the tmpfiles rule makes for the service user).

Made for you from the repository's own fixtures, no game files: the Tower tables (`d1-tower-areas`, into
`<D1H_PRIVATE>/tower-areas`) and the activity host's sensor-frame cache (`<D1H_CACHE_ROOT>/sensor-cache`, filled as sets
run). The project's own mission scripts (`ps4/scripts/56578/<world>`) ship in the release copy.

## Connecting the launcher

`up` prints the relay's address (`ws://127.0.0.1:8475/relay/v1`) and the key file. What can use them today:

- **The launcher window cannot be pointed at another relay.** It asks the project's website for the relay address with
  your key (`tools/launcher/include/d1l/hosted.h:62`, `kRelayEndpoint`), and only takes an answer that starts with `wss://`
  (`tools/launcher/src/hosted.cpp:269`, `relayUrlOk`). Nothing in the launcher reads another endpoint from a setting or an
  environment variable.
- **`tools/launcher/Start-D1Session.ps1`** (the script the launcher runs) takes the address from `D1_LAUNCHER_RELAY_URL` in
  its environment, else from `launcher.env`'s `D1_RELAY_URL` (`Start-D1Session.ps1:239-243`; `launcher.env` is read at
  `:153`), with `D1_SERVERS=hosted` in `launcher.env`. The key is the file `tester-key.txt` in the launcher's data folder
  (`tools/launcher/README.md`, the hosted-servers table). I found no `wss://` check on that path, and `d1-relay client` only
  uses TLS for `wss://` addresses (`ps4/d1-server/crates/d1-relay/src/client.rs:255`), so a `ws://` address should work.
  Not tried.
- **The relay client directly**: `d1-relay client --url ws://127.0.0.1:8475/relay/v1 --key-file <key file> --install-id <uuid> --release local --session orbit`
  (`ps4/d1-server/crates/d1-relay/README.md`, "Client").

### Not yet

- Pointing the launcher window at a local relay: it needs a launcher change (a relay-address setting or environment
  variable that replaces the website request and accepts `ws://` for loopback). That is the next task.
- A tester-facing "run your own servers" button, and the container route as a tested path.

## Try a change

1. Edit a server (`ps4/d1-server/crates/...`), a fixture, a session template (`ps4/hosting/sessions/*.env`) or a script.
2. Rebuild: `ps4/hosting/up --build` (stop the relay first with Ctrl-C), or `cargo build --release -p <crate>` in
   `ps4/d1-server` then `up --release`.
3. Restart the set: end the session in the game (the relay stops an idle set after 120 s), or `ps4/hosting/up --stop-sets`.
   A set keeps the release copy it started with; a new set gets the new one.
4. Read the set's folder, `<home>/relay/logs/<tester>/<session id>/`: `set.log` (what `d1-set-run` decided, one line each),
   `server-environment.txt` (the exact environment the servers got: the template, the overlays and the forced values),
   `responder.log`, `responder-loopback.log`, `activity-host.log`, `shadnet.log` and their `.err.log` files,
   `overlay.err.log` (why an overlay was refused), `postgame-watch.log` (what the post-game watcher did) and
   `postgame-watch.err.log` (its output and errors). The run folder with the certificate and the
   control files is `<home>/root/run/slot<N>/`.
   Connection lines in `responder.log` and `activity-host.log` carry `conn{s=<connection number> p=<player name, or ? before sign-in>}:` (the activity host never learns names, so its `p` stays `?`), so one grep for a name or `s=N` pulls a player's story.

To preview a template change without any server: `python3 ps4/hosting/d1-render-env mission1 RUN=/x/run STAGING=/x/s LOGS=/x/l STORE=/x/st REPO=/x/repo FIXTURES=/x/repo/ps4/fixtures/56578 BIN=/x/bin PRIVATE=/x/p`.

### First mission results

Release the activity host, responder and post-game watcher together.

The watcher writes `postgame[@connection] GROUP BOARD_PATH<TAB>PHASE_PATH` as one UTF-8 line.
The separator is a literal tab. The host builds both frames off the tick and sends the board
twice before phase 7, leaving at least one normal sensor interval for the UI to copy it.
A missing score, a board encoding error or a superseding mission step skips the board
and still sends phase 7. A new join discards outstanding results. A busy control file delays
publication without replaying the rewards. Keep the phase 7 file available.

The hosted watcher queues unsent store commands in memory, in cue order with their original
character targets. It retries on each poll while the host runs, independently of the results
command. Once a batch is published, a slow store cannot cause a second grant. Stopping the
watcher discards any unsent batches and logs their count.

Only the reward display comes from the sample row. The host uses the joined player key,
credited kills, death and orb creation reports, and elapsed world ticks from the first
scheduled sensor update through the final step. A PvE precision source is still unknown,
so precision and its ratio remain zero. The store owns inventory and XP. With
`D1_AH_STEP_KILLS=1` and `D1_KILL_XP` enabled, scheduled missions can use the store
forwarder even when the script sidecar is disabled. In a shared instance, the elected
physics host can report a teammate's kill. The matching member collects the credit
on its own connection before the host snapshots that player's scoreboard.

### Dev switches (all off)

`up --dev` makes the tester a **dev key** (`D1H_DEV_TESTERS=<tester>`). Every switch below applies to dev keys only, so a
normal key behaves exactly as a hosted tester does. Set them in `<home>/hosting.env`:

| Setting | Does |
|---|---|
| `D1H_DEV_ENV_FILE` | `D1_*=value` lines laid over the rendered environment (an empty value unsets the knob), e.g. a different `D1_ORACLE` |
| `D1H_RESPONDER_BIN`, `D1H_ACTIVITY_HOST_BIN` | run another build of the responder (both instances) or the activity host |
| `D1H_ACTIVITY_HOST_ENV_FILE` | extra `D1_*` lines for the activity host only; `${RUN}` and `${LOGS}` expand to the set's folders |
| `D1H_SCRIPTS_OVERRIDE_DIR` | `<world>/` folders that replace the release's scripts for that world (everyone, once `<world>/.testers` exists) |
| `.lab-only` marker | a file `sessions/<name>.lab-only` makes that session start for dev keys only (exit 3, the relay reports it) |
| `D1R_TIER` | `public` (a keyless Our servers key, `"tier":"public"` in keys.json) starts orbit or together only, one session per tester, no activity: anything else exits 3 and the relay answers "not available on Our servers". Missing or `tester` changes nothing d1-set-run logs the tier on its start line and refuses a public set with an activity or a session other than orbit or together, so no pick ever applies to public. The only non-orbit start a public key gets is the game's new-player flow: an orbit start with no finished Guardian in the store becomes mission1 (A Guardian Rises). The sudoers `env_keep` line must list every `D1R_*` name the relay sets (a test compares it with `sets.rs`) |

### Rollout flags

Files in `D1H_FLAGS_DIR` (the scripts' own folder on the hosted server; `<home>/flags` for `up`, which creates
`store-lab.on` and `items.on`):

| Flag | Effect |
|---|---|
| `store-lab.on` | the player store exists: mission1 sets for every key (saved Guardians), every session for dev keys |
| `pick-orbit.on` | the Tower session is an Orbit set (`store-saved-orbit.on` counts, not `store-saved-tower.on`); a Missions and Strikes pick by a Guardian who has finished A Guardian Rises starts in orbit, and the player picks missions in the Director one after another (the raids, Echo Chamber and King of the Mountain, which the map does not offer, stay one-mission picks); use it with `store-saved-orbit.on`. A new Guardian plays A Guardian Rises first |
| `store-saved-orbit.on`, `store-saved-tower.on` | orbit or tower sets of a tester whose store shows A Guardian Rises completed keep the saved Guardian (no creation there) |
| `new-guardian-orbit.on` | an orbit set of a saved Guardian can also make a new one, who plays A Guardian Rises first; a mission1 set without a pick starts there too. `new-guardian-orbit-lab.on`: dev keys only |
| `store-pick.on` | the store stays on in sets that play a picked activity (otherwise they run on the shared fixture Guardian, armed from sign-in) |
| `pick-arm.off` | revert a store-off pick to the plain tutorial profile |
| `mission-gear.off` | a store-off pick's shared Guardian wears the tutorial gear only, not a full set (#966) |
| `items.on` | every set with a store also runs one hosted item manager (below); the relay is given `--items-port` (`up` passes it when the flag exists, `install-systemd` renders it into the relay unit when the flag exists at render time). Absent: nothing changes anywhere |
| `chat.on` | the chat mod's server side in `together` and `test-together` (below). Absent: nothing changes |

### The item manager of a set (`items.on`)

With the flag, `d1-set-run` starts `tools/item_manager/item_manager.py` of the release copy for every set that has a store (not
for a store-off set, a pick set included), as `env -i` with only `PATH`, `HOME=<run folder>` and: `D1_ITEMS_HOSTED=1`, `D1_STORE_DIR`
(the set's store folder), `D1_STORE_CONTROL` and `D1_PROFILE_PUSH_FILE` (the two files the set's responder is given),
`D1_ITEM_MANAGER_DATA` (`<cache root>/item-manager/<store folder name>`, mode 700: one tester's backups are never visible to another),
`D1_ITEM_MANAGER_BIND` (the set's loopback address, the one the relay's items stream connects to), `D1_ITEM_MANAGER_PORT`
(`D1H_ITEMS_PORT`, default 8777, the same number as the relay's `--items-port`), `D1_ORACLE`, `D1_EBOOT`, `D1_FIXTURES`,
`D1_ITEM_MANAGER_NO_FETCH=1`, `D1_DIM_MANIFEST_DIR` (`<D1H_PRIVATE>/item-names`, when both files are there) and `D1_RESPONDER_ALIVE_FILE` (`<run folder>/responder.alive`, which exists while the set runs). Logs: `item-manager.log`
and `item-manager.err.log` beside `set.log`, which says `started item-manager pid=...`, or `item manager: not started (<reason>)` (no eboot, a bad
path ...). Like the post-game watcher, it is not part of the set's lifetime: its exit never stops the servers. The set unit's sandbox
already writes `<cache root>` (the data folder is below it), so it needs no new path.

A set never downloads the public item names. Fetch them once (about 3 MB, checksum-checked), readable by the service user:
`python3 tools/item_manager/manifest_fetch.py <D1H_PRIVATE>/item-names`. Without them `set.log` says `no item names`, every item
shows as a number and a search by name finds nothing.

What the item manager's README lists as the operator's part (`tools/item_manager/README.md`, "Operator must"), and what the kit does:
`ProtectHome`, `ProtectSystem=strict`, `PrivateTmp`, `NoNewPrivileges`, `MemoryMax` and `TasksMax` are in the set unit; the release copy is
read-only for the service user only if you make it so (`d1-release` as root does: `root:<group>`, no write). NOT done by the kit:
a separate uid per set (or a firewall rule on the owner uid) and `IPAddressDeny=any` with `IPAddressAllow=localhost` on the set unit. Until
those are in place another set's process of the same user can reach this port on a neighbour's loopback address, so turn `items.on` on
only where you accept that.

### Chat in the shared sets (`chat.on`, or `chat-test.on` for the Test servers' set alone)

Needs a release whose `shadnet-server`, `d1-responder` and `d1-relay` have it: restart the relay service with the new binary,
which is what vouches for each player (port 31317, never opened for a client). With an older relay nobody can chat on these
sets (`D1_CHAT_VOUCHED=1`): names could be faked and mutes walked around.

* Each set adds `shadnet-server --seat-bind <loopback>:31317 --mod-forward <loopback>:31318` and `D1_CHAT=1`, and serves
  the web API once more on `<loopback>:31319` for the relay. With `chat.on`, `d1-slot` (root) makes a new secret at
  each start of a shared set, `<D1H_ENV_DIR>/<slot>.seat`, owned by the relay's account (`D1H_RELAY_USER`, here
  `d1relay`; unset: the owner of `D1H_STORE_ROOT`), group `d1srv` (`D1H_SRV_GROUP`), mode 0640, so the relay (`--seat-dir`) and the set can both read
  it and nobody else can write it. Without it the set runs as usual and nobody is vouched for. A player whose game signs in under another name than the relay's still plays, but has no chat.
* Fireteam chat (`/f`), `/invite`, `/pull` and `/goto` count only the sessions a player made or joined over their own
  relay connection, because the web API takes the name in a request on trust.
* `<D1H_PRIVATE>/chat-roles.tsv` (optional, read again as it changes): one row per title, `tester<TAB>title<TAB>admin 0|1`;
  `tester` is the key's tester id in `keys.json`. Readable by the set's user.
* `<D1H_STORE_ROOT>/.chat/` must belong to `d1srv`, mode 0700, or mutes and reports are not saved. The set cannot make
  it in a store root owned by `d1relay`, and `d1-slot` does not make it as root (the relay could point the name
  elsewhere), so make it once: `install -d -o d1srv -g d1srv -m 0700 <D1H_STORE_ROOT>/.chat`. In it: `state-together.json` and `state-test-together.json` (mutes),
  `reports/` (`/report` files, at most 200: read and delete them) and `hub/` (the sets' sockets, through which global lines
  and mutes cross). A set that is not running misses a mute made meanwhile.
* `/join` answers "Joining isn't open yet" for ordinary players unless `D1_CHAT_JOIN=1`; it is left off until a lab run
  shows what a closed fireteam does. Admins' `/pull` and `/goto` work either way, and they do **not** check whether the
  player moved is loading or in a raid fight: the server does not know either. Use them only when you know they are not.

### Reset my Guardian

The launcher's "Start over" on Our servers or the Test server is `POST /relay/v1` on the relay's own address
(`Authorization: Bearer <tester key>`, body `{"server":"ours"|"test"}`; the front must pass `POST` to the relay).
`ok` means the request is recorded: the Guardian is set aside when a server next loads or saves that player. If that
rename fails the old Guardian stays and the responder's log says `was NOT applied`; the player is not told.

The launchers' Play on Our servers is always the shared `together` set, so "ours" resets only that set's Guardian; the
pick gate is not run for it. A key is answered `not_available` where another player's name (a second PC's `name-2`, or a
tester id) is the same as its own, and `session_open` while any key of its account is in a game.

Character creation at the next sign-in needs the flags that already give a new player one: `together-new.on` for Our
servers; `store-lab.on` (and, for orbit sets, `new-guardian-orbit.on` with `pick-orbit.on`) for the Test server.

It is refused while that key has a session open, and once per account and server in 24 hours. The relay writes the
request to `<D1H_STORE_ROOT>/.reset/<store folder>/<player>` (the limit: `.reset-limit/`), so the store root must be
writable by the relay's account and readable by the sets'. Where it is not owned by that account, make both once:
`install -d -o d1relay -g d1srv -m 0755 <D1H_STORE_ROOT>/.reset <D1H_STORE_ROOT>/.reset-limit`.
Release the responder and `d1-pick-gate` first and restart every running set, then the relay: a set still running the
old responder would save the old Guardian back.

The responder that next serves or saves the player renames `account-<id>.json` and its `.prev` to
`*.pre-reset-<unix time>` and notes it in `.reset-applied-<player>`; until then the file is where it was. To undo,
wait until no set using that store folder runs, move the new `account-<id>.json` and `.prev` away and rename the
`pre-reset` files back. `identities.json`, friends, chat and roster records are not touched.

### A player's name

The shared servers file a player under their Guardian name, and that name can change. The relay writes whose it is (the
tester id behind the key, `#2` for a second PC) to `<D1H_STORE_ROOT>/.names/<store folder>/<player>`, for every key when it
starts and at each sign-in. The responder keeps that owner in `identities.json` (`owners`) and moves the player to their new
name, so they keep their Guardians; whoever takes a freed name starts their own. Where the relay does not own the store
root, make the folder once: `install -d -o d1relay -g d1srv -m 0755 <D1H_STORE_ROOT>/.names`. A Guardian reset asked for
under the old name and not applied yet is not carried over: ask again under the new one.

### Playing together

The relay's `together` session is one shared set for everybody who picks it (`sessions/together.env` makes it offered). `d1-set-run`
runs it as an orbit set with its own store (`D1H_STORE_ROOT/together`), the shared-instance and social knobs, and ShadNet in
per-client identity mode with invitations pushed to the games. At each start `d1-slot` lists every key's player name and store
folder (`d1-together-players`, from the relay's `keys.json`; `D1H_KEYS_FILE` if it is not `<D1H_STORE_ROOT>/../keys.json`) and the
set imports a copy of each Guardian; their own stores are only read. Accounts made while it runs join at its next start.

`test-together` (`sessions/test-together.env`) is the same thing for the Test servers: a second set with its own players,
store (`D1H_STORE_ROOT/test-together`) and logs, for tester keys only (`d1-slot` and `d1-set-run` refuse any other tier).
It ignores `together-fresh.on` and `together-new.on`: each player starts from a copy of their own Test server Guardian,
and makes a new one when they have none. Like `together` it takes one slot and runs no item manager, which edits one
store per set and could not keep players out of each other's Guardians. `D1R_PAUSE_FILE` holds off starts of it too.

## Settings

Every script sources `d1h-common.sh`, which reads `/etc/d1-hosting.env`, or the file named by `D1H_ENV_FILE` when that
file is a plain file (a symlinked settings file is not accepted) owned by root or by you and not writable by its group or
others. A `D1H_ENV_FILE` that fails this is an error: the script stops and says why, it never falls back to defaults.
`up` writes the file under a temporary name and renames it over the old one, so it is always owned by whoever ran `up`
(a later `sudo ps4/hosting/up` replaces a file left by a first run as you), then checks the result with the same rule. The relay's `sudo d1-slot` path never carries
`D1H_ENV_FILE` (the sudoers rule does not keep it), so on a real host it reads `/etc/d1-hosting.env` only.
In process mode a set starts from a clean environment (`env -i`), so `d1-slot` refuses to start when `D1H_*` settings are
set in your shell but `D1H_ENV_FILE` is not: put them in a settings file.

`hosting.env.example` lists every setting with its default. **The defaults are neutral, not the hosted server's
configuration**: the folders are the hosted server's usual ones (`/srv/d1`, `/srv/d1-relay`, `/run/d1set`), but no service
account, no pinned supervisor, no dev keys and no script override folder are set, which is right for a local machine. The
hosted server sets what `hosting.env.hosted.example` lists. With `D1H_SUPERVISOR=auto`, root with `D1H_SRV_USER` set and
no `d1set@` unit is an error, never a quiet fall back to plain processes.

## How the hosted server differs

- **Supervision:** systemd, `d1set@<slot>.service` per slot (memory 2G, 3G for activity sets; CPU 400%; the unit has
  `BindsTo=d1-relay.service`, so no set outlives the relay), the servers as the `d1srv` account, the relay as `d1relay`,
  and a sudoers rule that lets the relay run `d1-slot start|stop` only. `install-systemd` renders those files from
  `systemd/` (`--out DIR` only renders them). The accounts and groups (`d1relay`, `d1srv`, `d1reports`, `d1relayadmin`)
  are not created by anything here.
- **A release copy per commit.** `d1-release` assembles `<D1H_RELEASES>/<rev>` (the four binaries, the fixtures,
  scripts, profiles, the script sidecar, the patrols' script runner, the post-game watcher, orbit's geared profile), flips `current`, and keeps the
  three newest. Running sets keep the release they started with. The host builds each merged commit, stages it
  (`D1H_RELEASE_STAGE=1`), runs a **canary** (`d1-canary`: the binaries run, the tower environment's activity host listens on
  `127.77.99.2:4110` without a panic, and the scripts of three key activities load), then flips; it watches the next
  three sets and rolls back on a panic. The polling, the CI check and the rollback watch are `deploy/d1-autodeploy`.
- **The keys.** The hosted relay's keys file is a feed from the project's website (keys with accounts, names and start
  modes); `up` writes one fixed key. Retention (`d1-retention`, daily by timer): logs 30 days, stores 90 days after the
  last play.
- **The relay's own flags** on the hosted server: `--max-sets 5`, an admin listener with a token, a front that does TLS.
  `up` uses `--max-sets 2` and no admin listener.

## Not yet verified

- **Run once, on one machine** (Ubuntu under WSL 2, as an ordinary user with the sysctl above, process supervisor):
  `up` built the servers, assembled a release copy with the geared profile, wrote the settings and the key and started
  the relay; `d1-relay client` then reached `d1-relay: ready` for `mission1`, `orbit` and `tower` in turn, each set's
  `set.log` showing the activity host listening and shadnet, the responder and its loopback copy started; `up
  --stop-sets` left no server process. The first activity-host line matched the hosted server's. No game client was
  connected: nothing here says what a player sees.
- **The item manager of a set, run once the same way**: with `items.on`, a `mission1` set logged `started item-manager`,
  and through `d1-relay client --items-port` its page loaded, `/api/status` answered `"hosted": true`, a POST that was
  not JSON got 415 and a foreign Host got 403; the data folder was the tester's own, mode 700; `up --stop-sets` left no
  item manager. No Guardian was edited and no game client was connected.
- Not run: `install-systemd` and the systemd supervisor, `d1-canary`, `d1-retention`, a second set at the same time,
  the script sidecar (no Node inputs were given), and any run as root.
- The container route is unbuilt.
- The supervisor tests use a stand-in for the set runner (`D1H_SET_RUN_BIN`, honoured only with `D1H_TEST=1`).
- In-game behaviour of any of this: none claimed.

## Moving the hosted server to these scripts

1. Copy `ps4/hosting` over the slots folder (or point the unit at it) and write `/etc/d1-hosting.env` from
   `hosting.env.hosted.example`, with the real dev-key pattern and the dev files at their current paths. The rollout flag
   files stay where they are (`D1H_FLAGS_DIR`).
2. Render the units with `install-systemd --out DIR` and diff them against `/etc/systemd/system` before installing. The
   rendered relay unit carries `--activities <slots>/activities.allow`; the live unit sets the allowlist another way
   (that part of the live unit was not in the files this was ported from), so keep whichever the host uses, and keep the
   admin listener flags as they are. The memory and CPU limits in the set unit are the hosted server's current settings,
   adjustable, not a measured requirement.
3. The release copy must carry `tools/ps4_setup/d1-postgame-watch.py` (the repo's own tool replaces the host's copy of the
   watcher): publish a new release with `d1-release`.
4. `d1-tower-areas` rebuilds `<D1H_PRIVATE>/tower-areas` (`d1-release` and `d1-autodeploy` run it at every publish; all
   releases share these tables, so a rollback keeps them, and scripts from before 23 December need one run by hand); the templates now name `${PRIVATE}/tower-areas` and
   `${CACHE}/sensor-cache`.
5. The Items button (flag `items.on`): publish a release (it now carries `tools/item_manager/index.html`), add `D1H_ITEMS_PORT=8777`
   to `/etc/d1-hosting.env` (optional, that is the default), create the flag file `items.on` in `D1H_FLAGS_DIR`, re-render
   with `install-systemd --out DIR` and check that the only change to `d1-relay.service` is ` --items-port 8777` at the end of
   `ExecStart`, install it, and restart the relay in a quiet moment: restarting it ends every running set (the set units are
   bound to it). Sets started before the restart have no item manager; a launcher whose relay does not offer items keeps its
   Items button greyed. To turn it off again: remove `items.on`, re-render, restart the relay.
6. The deploy job (`deploy/d1-autodeploy`) stays on the host and should call `d1-release` (with `D1H_RELEASE_STAGE=1`) and
   `d1-canary <staged release>`. The tester-key feed puller (`d1-keys-pull` and its timer) also stays host-side: `up` writes one
   fixed key instead.

## Left out on purpose

The hosted server's lab experiments are in `d1-set-run` behind flag files (all off without them, and dev keys only):
`orbit-agr-steps.lab`, `store-pick-lab.on`, `store-activity-clear.on`, `lab-direct-pick.on`, `ah-frames-lab.on`,
`pick-arm-extra.env` with `pick-arm-extra.testers`, the `*-lab.on` variants of `pick-orbit` and
`new-guardian-orbit`, the `.recomplete-pending` and `.restore-activity164` marker files of a store, and the candidate
`d1-activity-env.next` overlay. Two helper scripts they call are not in this folder yet, so those two experiments do
nothing without them: `d1-store-new` (agr-steps) and `d1-recomplete-watch` (the pick-uncomplete experiment).

Not ported: the candidate post-game watcher (`d1-postgame-watch.next`; the watcher now ships in the release), the lab
binary and environment files of the hosted server (use the `D1H_*` dev switches), and the rule naming one tester id as a
lab key (use `D1H_DEV_TESTERS`).

## Deploy (`deploy/`)

Host-side scripts of the hosted server, kept here so the host can deploy this folder from `main`:

- `d1-autodeploy`: every few minutes, builds the newest green commit on `main`, stages it, runs a headless canary, syncs
  `sessions/*.env`, flips `current`, then watches the next three sets and rolls back on a panic.
  `/etc/d1-autodeploy.mode` is `dry`, `live` or `off`. While `/etc/d1-autodeploy.scripts-sync` exists it also installs
  the commit's slot scripts, `activities.allow` and the friends-sync and retention units (without it, the deploy feed
  only lists what differs). It replaces `d1-autodeploy`, `d1-deploy` and `d1-rollback` themselves only if that file
  has a line `self`.
- `d1-deploy`: the same build and publish by hand, for one commit (`--dry-run` only resolves it).
- `d1-rollback`: points `current` at the previous release (or the one named); running sets are untouched.
