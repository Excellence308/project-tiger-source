#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# d1-linux.sh - Project Tiger on Linux: the Linux stand-in for the Windows tester flow
# (d1-tester-setup.ps1 -MakeManifest, d1-lab-net.cmd, Start-D1ContainedBoot.ps1), with the native Linux build of the
# project's shadPS4 fork. Two ways to play:
#   This PC   the servers run on this machine (run)
#   hosted    the game plays on our servers through d1-relay (hosted)
#
#   d1-linux.sh prepare [hosted]  plain ELF + served manifest from your dump (once); "prepare hosted" writes only the client patch
#   d1-linux.sh net-up [ports]    the lab network, needed by run (and hosted on an emulator without a contained network): lo alias 10.77.0.2 + hosts redirects +
#                                 ports below 1024 for ordinary programs (sudo). "net-up ports" does only the ports part.
#   d1-linux.sh net-down          undo net-up (sudo)
#   d1-linux.sh config            emulator config.json + users.json: local shadNet on (backs both up first)
#   d1-linux.sh run [orbit|mission1 [ACTIVITY]|PROFILE]  servers + activity host + emulator on This PC, as the launcher's Orbit (default)
#                                 or Mission 1 (A Guardian Rises) tile; Ctrl-C or closing the game stops all
#   d1-linux.sh host          this PC's servers with friends on them (d1-link): writes a join code to pass on to friends/code.txt in the data folder. Everybody has a Guardian there of their own
#   D1_LINK_CODE=... d1-linux.sh join   the game on a friend's PC, with their code. It only lasts while they host
#   d1-linux.sh hosted [orbit|mission1 [ACTIVITY]|tower|together]  the same on our servers: d1-relay + emulator, no local servers
#                  (together: what the launcher's Play starts, the shared server set where testers invite each other from the game's roster)
#   d1-linux.sh perfcheck         while the game runs (second terminal): where the time goes (needs perf)
#   d1-linux.sh status            what is set up and what is listening
#   d1-linux.sh store-dir [SESSION]  the folder holding the This PC Guardian for that session (the launcher's "Start over on This PC")
#   d1-linux.sh running           exit 0 when a This PC session is running (pid file or server ports), else 1
#   d1-linux.sh items-env         KEY=VALUE lines for tools/item_manager/item_manager.py (the launcher's Items button): D1_STAGING (this
#                                 script's runs folder, where it finds the newest This PC run), D1_ORACLE, D1_EBOOT, D1_GAME
#
# Per-run knobs (environment or linux.env):
#   D1_LINUX_EMU_ENV="K=V K=V"  extra emulator knobs after the profile's, e.g. "D1_FPS=30 D1_DRAW_STATS=1"
#   D1_LINUX_NET=auto|contained|lab  which network the emulator uses. auto: the emulator's own contained network when its
#                               binary has one (This PC and hosted; nothing is set up on the system), else the lab network
#                               that net-up makes
#
# Settings come from the environment or ${XDG_CONFIG_HOME:-~/.config}/ProjectTiger/linux.env (KEY=VALUE lines):
#   D1_GAME        the base dump folder (holds eboot.bin, sce_sys, packages)
#   D1_UPDATE      the update folder (default: $D1_GAME-UPDATE, or $D1_GAME-patch when only that is there)
#   D1_SRC         the project-tiger-source checkout (or the release folder that holds tools/ and ps4/)
#   D1_EMU         the folder holding the built shadps4 (the build folder)
#   D1_DATA        where generated files and run folders go (default ${XDG_DATA_HOME:-~/.local/share}/ProjectTiger/data)
#   D1_SERVER_BIN  the folder of the server programs (default $D1_SRC/ps4/d1-server/target/release)
#   D1_EMU_BIN     the emulator program when it is not $D1_EMU/shadps4: a path to a program or to a .AppImage (unpacked once
#                  into $D1_DATA/appimage/ and started from there, so stopping it stops the game)
#   D1_USE_OWN=1   inside the Linux release zip (a bin/linux/ folder next to this one's folder) the servers and the emulator of the
#                  zip are used; this keeps your own D1_SRC, D1_EMU, D1_SERVER_BIN and D1_EMU_BIN instead
#   D1_LAUNCHER_WIDTH / D1_LAUNCHER_HEIGHT   render size for config (e.g. 2560 / 1440; blank = 1920x1080); the Windows launcher's names
#                  (the older D1_WIDTH / D1_HEIGHT still work)
#   D1_FPS, D1_FULLSCREEN, D1_OVERLAY, D1_FPS_FAST_GUARD, D1_FPS_FLOOR, D1_MOUSE_*, D1_KBM_PROMPTS, D1_PC_LAYOUT, D1_PAD_KEEP_KEYBOARD, D1_TELEPORT
#                  passed on to the emulator when set (the launcher's Settings; D1_LINUX_EMU_ENV does the same by hand)
#   D1_PLAYER_NAME the Guardian name a run signs in as (3 to 16 letters, digits, _ or -; default D1Guardian): users.json user 1000's
#                  shadnet_npid is set to it at every start. The launcher passes the account's name for a hosted run
#   (This PC) the game's own character creation (race, gender, class: Titan, Hunter or Warlock, and the look) is always offered at sign-in
#                  until a Guardian has been created (D1_CREATE_IF_NEW of the responder's player store). The created Guardian is kept between
#                  sessions; the launcher's "Start over on This PC" keeps it aside and offers creation again
#   D1_LAUNCHER_ITEMS_PORT=N  hosted: a free local port (1024-65535) for the item manager on our servers; the relay client listens on 127.0.0.1:N
#                  when the server offers items and says so in RUN/relay-items.txt (N, none or cannot-bind). The launcher chooses it
#   D1_LAUNCHER_TOWER_NPCS=0  This PC: turns off "Tower characters" (the characters of all three Tower areas, on by default)
#   D1_PATROL_ENEMIES=0  This PC, Orbit: no patrol beacons, chests and nodes (and no enemies there without the mission scripts).
#                  The first start reads their groups from your own game files into $D1_DATA/content-56578 (beside the game, once)
#   D1_LAUNCHER_FPS60=1   (the older D1_FPS60=1 still works) the 60 Hz engine clock client patch (ps4/patches/CUSA00219-56578-lab-orbit-60hz.xml) instead of the stock 30 Hz one: the
#                  launcher's "Frame rate above 30 (experimental)". Off by default: above 30 the first mission's Breach -> Divide
#                  transition has a confirmed crash (project issue 662)
#
# Hosted play also needs, in ${XDG_CONFIG_HOME:-~/.config}/ProjectTiger/:
#   tester-key.txt who plays on this PC: a secret our servers know it by, one line (mode 600), made at the first Play (d1_identity.py).
#   launcher.env   a line D1_RELAY_URL=... (also looked for in $D1_SRC and the folder above this script), or set
#                  D1_LAUNCHER_RELAY_URL for one run. Without either, the address is asked of the project's API with the key,
#                  as the Windows launcher does (GET https://d1reimagined.com/api/tester/relay). The address
#                  is never printed, logged or put in a file by this script; only d1-relay's own command line carries it.
#
# Containment: nothing here talks to any service except our servers in hosted mode (through d1-relay). With the emulator's
# contained network the guest sees 10.77.0.2, the host side is 127.77.0.2, only the names in tools/ps4_setup/d1-hosts.txt resolve
# and every other destination is refused inside the emulator. Without it, the lab address and hosts redirects of net-up do the
# same job at the system's level.
set +x   # the relay address must never reach a trace: no xtrace, inherited or asked for
unset SHELLOPTS BASHOPTS BASH_XTRACEFD _d1_relay_url _d1_relay_args 2>/dev/null || true
set -euo pipefail

LAB_IP=10.77.0.2            # the guest's own address (what the game sees)
CONTAINED_HOST=127.77.0.2   # the contained network's host side
LOW_PORT_OFFSET=20000       # guest ports 80 and 443 become 20080 and 20443 on the host (no root needed)
BEGIN='# >>> D1 local redirects (d1-linux.sh)'
END='# <<< D1 local redirects'
# The folders under their new names, moved from the old ones before anything is opened in them (d1-folders.sh). An older native launcher
# runs a copy of this script from a folder without that file: the same rule then, and no move.
_d1f="$(dirname "${BASH_SOURCE[0]}")/d1-folders.sh"
for _d1v in XDG_CONFIG_HOME XDG_DATA_HOME; do [[ -z "${!_d1v:-}" || "${!_d1v}" == /* ]] || unset "$_d1v"; done; unset _d1v
if [[ -f "$_d1f" ]]; then . "$_d1f"; d1_move_old_folders
else d1_folder() { if [[ -d "$1" && -r "$1" && -x "$1" || ! -e "$2" && ! -L "$2" || -L "$2" && "$(readlink "$2")" == "$1" ]]; then printf '%s\n' "$1"; else printf '%s\n' "$2"; fi; }; fi
unset _d1f
CONF_DIR="$(d1_folder "${XDG_CONFIG_HOME:-$HOME/.config}/ProjectTiger" "${XDG_CONFIG_HOME:-$HOME/.config}/d1reimagined")"
CONF="$CONF_DIR/linux.env"
[[ -f "$CONF" ]] && set -a && . "$CONF" && set +a
# One set of setting names on all three systems: the Windows launcher's (launcher.env). The older Linux names D1_FPS60, D1_WIDTH and
# D1_HEIGHT still work when the new one is not set, so nobody loses a setting; the new one wins when both are.
adopt_setting_names() {
    if [[ -n "${D1_LAUNCHER_FPS60:-}" ]]; then
        if [[ "$D1_LAUNCHER_FPS60" == 0 ]]; then D1_FPS60=""; else D1_FPS60=1; fi
    fi
    [[ -z "${D1_LAUNCHER_WIDTH:-}" ]] || D1_WIDTH="$D1_LAUNCHER_WIDTH"
    [[ -z "${D1_LAUNCHER_HEIGHT:-}" ]] || D1_HEIGHT="$D1_LAUNCHER_HEIGHT"
}
adopt_setting_names
# "Match my monitor" (D1_FPS=monitor, the Windows launcher's word): the cap is the monitor's refresh rate minus 3, 30 to 1000, so the present queue
# stays empty (monitorFpsCap in tools/launcher/src/session.cpp). The launcher gives the rate for each start (D1_LAUNCHER_MONITOR_HZ); without a
# known one (this script run by hand, or 0 or 1) there is no cap and the session's default stays. The emulator only ever sees a number.
resolve_monitor_fps() {
    [[ "${D1_FPS:-}" == monitor ]] || return 0
    local hz="${D1_LAUNCHER_MONITOR_HZ:-}" cap
    unset D1_FPS
    [[ "$hz" =~ ^[1-9][0-9]{0,4}$ ]] && (( hz > 1 )) || return 0
    cap=$(( hz - 3 )); (( cap >= 30 )) || cap=30; (( cap <= 1000 )) || cap=1000
    export D1_FPS="$cap"
}
resolve_monitor_fps
# The Linux release zip: this file is <root>/linux/d1-linux.sh and <root>/bin/linux/ holds the servers and the emulator (an AppImage).
# They are used unless D1_USE_OWN=1 (a developer testing their own build).
_here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [[ -f "$_here/../RELEASE.txt" && -d "$_here/../bin/linux" && "${D1_USE_OWN:-}" != 1 ]]; then
    D1_SRC="$_here/.."; D1_EMU="$_here/../bin/linux"; D1_SERVER_BIN="$_here/../bin/linux/servers"; D1_EMU_BIN=""
    [[ -f "$D1_EMU/shadPS4.AppImage" ]] && D1_EMU_BIN="$D1_EMU/shadPS4.AppImage"
fi
unset _here
D1_DATA="${D1_DATA:-$(d1_folder "${XDG_DATA_HOME:-$HOME/.local/share}/ProjectTiger/data" "${XDG_DATA_HOME:-$HOME/.local/share}/D1Reimagined")}"
D1_GAME="${D1_GAME:-}"; [[ "$D1_GAME" == /*[^/]/ ]] && D1_GAME="${D1_GAME%/}"
if [[ -z "${D1_UPDATE:-}" && ! -d "${D1_GAME:-}-UPDATE" && -d "${D1_GAME:-}-patch" ]]; then D1_UPDATE="$D1_GAME-patch"; fi
D1_UPDATE="${D1_UPDATE:-${D1_GAME:-}-UPDATE}"

# The game's packages folders for the oracle, as in PATH: the game's, then the update's. A split dump needs both: the update holds
# the newest item tables, and they point back at data only the base has.
package_dirs() {
    local d out=""
    for d in ${D1_GAME:+"$D1_GAME/packages"} ${D1_UPDATE:+"$D1_UPDATE/packages"}; do
        [[ -d "$d" ]] || continue
        if [[ "$out$d" == *:* ]]; then out="$d"; else out+="${out:+:}$d"; fi  # a ":" in a folder's name: one folder, the update's
    done
    printf '%s' "$out"
}
# Absolute, symlink-free paths: the emulator is started after a cd, so a relative one would point somewhere else.
for _v in D1_GAME D1_UPDATE D1_SRC D1_EMU D1_EMU_BIN D1_SERVER_BIN D1_DATA; do
    [[ -n "${!_v:-}" && "${!_v}" != "-UPDATE" ]] && printf -v "$_v" '%s' "$(realpath -m -- "${!_v}")"
done
unset _v
# Only an emulator program (an AppImage) and no folder: the emulator still needs a working folder, so use one under the data folder.
[[ -n "${D1_EMU_BIN:-}" && -z "${D1_EMU:-}" ]] && { D1_EMU="$D1_DATA/emulator"; mkdir -p "$D1_EMU"; }
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MACOS="$HERE/../macos"      # the Python helpers and mission1.env are shared with the macOS runner, by path
# shellcheck source=macos/voices.sh
source "$MACOS/voices.sh"
ELF="$D1_DATA/eboot-56578.elf"
MANIFEST="$D1_DATA/manifest-56578.bin"
PATCH="$D1_DATA/d1-lab-orbit-0133.xml"
PORT_START_PREV="$D1_DATA/port-start.prev"
PORT_START_FILE=/proc/sys/net/ipv4/ip_unprivileged_port_start
out=""
pids=()
# sha256 of the manifest the CUSA00219 (US) 01.33 packages give; another region's packages differ (same pin as macos/d1-mac.sh).
MANIFEST_PIN=50f2b13866773d7143f65218c3205179147406ac3d32d50c536028d9de515bb0

# Where the emulator keeps user/ (config.json, users.json, log/): the portable "user" folder in its working directory
# (the folder of the binary, where this script starts it) when that exists, else $XDG_DATA_HOME/shadPS4 (src/common/path_util.cpp).
emu_user() {
    if [[ -n "${D1_EMU:-}" && -d "$D1_EMU/user" ]]; then echo "$D1_EMU/user"
    else echo "${XDG_DATA_HOME:-$HOME/.local/share}/shadPS4"; fi
}
EMU_USER="$(emu_user)"

# sudo through an askpass helper when one is given (the launcher sets SUDO_ASKPASS), plain sudo in a terminal.
sudo() { if [[ -n "${SUDO_ASKPASS:-}" ]]; then command sudo -A "$@"; else command sudo "$@"; fi; }

say() { printf '%s\n' "$*"; }
die() { printf 'd1-linux: %s\n' "$*" >&2; exit 1; }
need() { [[ -n "${!1:-}" ]] || die "set $1 (environment or $CONF)"; }
bin_dir() { echo "${D1_SERVER_BIN:-$D1_SRC/ps4/d1-server/target/release}"; }
has_cmd() { command -v "$1" >/dev/null 2>&1; }

# A port is up when a TCP connect to it succeeds (nc -z -w 2; bash's /dev/tcp when nc is not installed).
port_up() {
    if has_cmd nc; then nc -z -w 2 "$1" "$2" >/dev/null 2>&1
    else timeout 2 bash -c ">/dev/tcp/$1/$2" >/dev/null 2>&1; fi
}
has_lab() { has_cmd ip && [[ "$(ip -4 addr show dev lo 2>/dev/null)" == *"inet $LAB_IP/"* ]]; }
has_hosts() { [[ -r /etc/hosts && "$(cat /etc/hosts)" == *"$BEGIN"* ]]; }
port_start() { cat "$PORT_START_FILE" 2>/dev/null || echo 1024; }
low_ports_ok() { (( $(port_start) <= 80 )); }
# The emulator program to start (EMU_EXE) and the file to read for its features (EMU_GREP). An AppImage is compressed, so it is
# unpacked once into $D1_DATA/appimage/<size-mtime>/; its AppRun execs the emulator, so the process we hold is the game itself.
EMU_EXE="${D1_EMU:-}/shadps4"; EMU_GREP="$EMU_EXE"
resolve_emu() {
    local b="${D1_EMU_BIN:-}" dir tmp
    if [[ -z "$b" ]]; then EMU_EXE="${D1_EMU:-}/shadps4"; EMU_GREP="$EMU_EXE"; return 0; fi
    if [[ "$b" != *.AppImage ]]; then EMU_EXE="$b"; EMU_GREP="$b"; return 0; fi
    [[ -f "$b" ]] || die "no emulator at $b"
    dir="$D1_DATA/appimage/$(stat -c '%s-%Y' "$b")"
    if [[ ! -x "$dir/AppRun" ]]; then
        say "unpacking the emulator (once)..."
        mkdir -p "$D1_DATA/appimage"; tmp="$(mktemp -d "$D1_DATA/appimage/.unpack.XXXXXX")"
        if ( cd "$tmp" && "$b" --appimage-extract >/dev/null 2>&1 ) && [[ -x "$tmp/squashfs-root/AppRun" ]]; then
            rm -rf "$dir"; mv "$tmp/squashfs-root" "$dir"; rm -rf "$tmp"
        else
            rm -rf "$tmp"; die "could not unpack $b (is it executable? chmod +x)"
        fi
    fi
    EMU_EXE="$dir/AppRun"; EMU_GREP="$dir/usr/bin/shadps4"
}
emu_has() { [[ -f "$EMU_GREP" ]] && grep -aq -- "$1" "$EMU_GREP"; }

# Which network the emulator runs on: contained (its own, no root) or lab (alias + hosts redirects, net-up).
NET=lab; OFFSET=0; HOST_IP="$LAB_IP"
MOVED_PORTS=''   # P=Q[,...]: the ports another program holds, which the relay opened elsewhere
choose_net() { # auto means contained when the emulator has it (This PC and hosted alike)
    local want="${D1_LINUX_NET:-auto}"
    case "$want" in auto|contained|lab) ;; *) say "d1-linux: D1_LINUX_NET must be auto, contained or lab" >&2; return 1 ;; esac
    if is_native_emu; then
        [[ "$want" != contained ]] || { say "d1-linux: D1_LINUX_NET=contained does not go with d1native: it has no contained network on Linux. Remove D1_LINUX_NET (d1native then uses the lab network, net-up), or play with the emulator" >&2; return 1; }
        return 0
    fi
    if [[ "$want" != lab ]] && emu_has D1_NET_CONTAINED; then
        NET=contained; HOST_IP="$CONTAINED_HOST"
        if emu_has D1_NET_LOW_PORT_OFFSET; then OFFSET="$LOW_PORT_OFFSET"; fi
    elif [[ "$want" == contained ]]; then
        say "d1-linux: this emulator has no contained network (D1_NET_CONTAINED is not in it): build the d1 branch, or unset D1_LINUX_NET" >&2
        return 1
    fi
}
# Guest ports 80 and 443 as the servers listen on the host.
p80() { echo $((80 + OFFSET)); }
p443() { echo $((443 + OFFSET)); }
# This PC: PORT[P] = the host port of each of the game's server ports P. With $1 = 1 (contained network, an emulator that reads
# D1_NET_MOVED_PORTS), one another program holds goes to the first free 20000 + P % 10000 + 100*i, as d1-relay --move-taken-ports
# does. P is the game's own port, so a moved one wins over the low-port offset. 8788 (the loadout editor's) stays.
server_ports() {
    local p h q i
    MOVED_PORTS=''; PORT=()   # a PORT from the environment would otherwise stay as element 0
    for p in 80 443 3075 4110 8080 31313 31315 32556; do
        h=$p; (( p >= 1024 )) || h=$((p + OFFSET))
        if (( $1 )) && { port_up "$HOST_IP" "$h" || port_up 127.0.0.1 "$h"; }; then
            for ((i = 1; i <= 20; i++)); do
                q=$((20000 + p % 10000 + 100 * i))
                if ! port_up "$HOST_IP" "$q" && ! port_up 127.0.0.1 "$q"; then
                    say "port $p is used by another program; Destiny uses $q instead"
                    MOVED_PORTS="${MOVED_PORTS:+$MOVED_PORTS,}$p=$q"; h=$q; break
                fi
            done
        fi
        PORT[p]=$h
    done
    PORT_8788=8788
    if [[ "${FRIENDS:-}" == host ]]; then   # beside the relay client's, which this PC's own game uses like everybody else's (Start-D1ContainedBoot.ps1)
        MOVED_PORTS=''; for p in "${!PORT[@]}"; do PORT[p]=$((p + FRIENDS_OFFSET)); done; PORT_8788=$((8788 + FRIENDS_OFFSET))
    fi
}

# -- friends on one another's PCs (d1-link; Start-D1ContainedBoot.ps1 does the same) --------------------
FRIENDS=''            # host | join
LINK_CODE=''
FRIENDS_OFFSET=22000
FRIENDS_DIR="$D1_DATA/friends"
friends_env() { # as the set of Our servers (ps4/hosting/d1-set-run, together); the Guardians are kept beside This PC's own, never in them
    local store="$FRIENDS_DIR/store"; [[ -z "$SERVE" ]] || store="$D1_TAKEOVER_STORE"
    mkdir -p "$store"
    export D1_STORE=1 D1_STORE_DIR="$store" D1_STORE_PLAYER=together-host D1_STORE_CONTROL="$1/store-control.txt" D1_MP=1 D1_MP_ONE_PLAYER=0 \
        D1_AH_SHARED_INSTANCES=1 D1_AH_DISTINCT_HOST_IDS=1 D1_AH_PUBLIC_GROW=1 D1_SOCIAL=1 D1_SOCIAL_STOCK=0 D1_CREATE_IF_NEW=1 D1_CHARACTER_SELECT=1 D1_SHADNET_PUSH=127.0.0.1:31316
    unset D1_STORE_IMPORT D1_MM_MIN_PLAYERS D1_MM_START_WAIT_S
    # Somebody was playing: straight on with the Guardian they had. The relay asks the activity host what they do, and goes back only from orbit.
    # A mission that ran goes on here (docs/the-mission-goes-on.md).
    [[ -z "$SERVE" ]] || export D1_CHARACTER_SELECT=0 D1_DISCORD_STATUS_QUERY=1 D1_AH_GOES_ON="$store/.goes-on"
}

# -- this PC's servers for the players of Our servers while those are gone (docs/players-pcs-take-over.md): d1-relay starts them and ends them
# by closing their input. Beside the running game: the same ports as with friends, a run folder and a pid file of their own, nothing asked.
SERVE=''
TAKEOVER_DIR="$D1_DATA/take-over"
cmd_serve() {
    need D1_TAKEOVER_STORE
    SERVE=1; FRIENDS=host; PIDFILE="$TAKEOVER_DIR/servers.pid"
    cmd_run orbit
}
serve_ready() { # says where they are, and waits until the client wants them no longer or one of them ends
    local p rc
    printf 'd1-servers: ready %s 127.0.0.1 %s\n' "$HOST_IP" "$FRIENDS_OFFSET"
    while true; do
        rc=0; read -r -t 5 || rc=$?
        (( rc > 128 )) || return 0
        for p in "${pids[@]}"; do kill -0 "$p" 2>/dev/null || die "a server ended; see $out/*.err.log"; done
    done
}
# What d1-relay is told about it, in TAKEOVER: no words to start the servers with when this copy has none or isn't prepared for them yet. That is
# then done beside this session, for the next one.
takeover_env() {
    local s; TAKEOVER=()
    for s in shadnet-server d1-responder d1-activity-host d1-pkg; do [[ -x "$(bin_dir)/$s" ]] || return 0; done
    if [[ ! -f "$ELF" || ! -f "$MANIFEST" ]]; then
        [[ -d "$D1_UPDATE" ]] || return 0
        nice -n 19 bash "$HERE/$(basename "${BASH_SOURCE[0]}")" prepare </dev/null >"$out/take-over-prepare.log" 2>&1 & pids+=($!)
        return 0
    fi
    TAKEOVER+=(D1_TAKEOVER_SERVE="$(python3 -I -c 'import json, sys; print(json.dumps(sys.argv[1:]))' bash "$HERE/$(basename "${BASH_SOURCE[0]}")" serve)")
}
friends_release() { local r; r="$(head -n 1 "$D1_SRC/RELEASE.txt" 2>/dev/null | sed -n 's/.*tester release \([^[:space:]]*\).*/\1/p')"; printf '%s' "${r:-dev}"; }
# Starts d1-link and waits until it is ready. Its last word when it fails is a sentence for the player.
start_link() { # $1 = the run folder, then d1-link's words
    local dir="$1" t=0 link name=D1Guardian; shift
    [[ "${D1_PLAYER_NAME:-}" =~ ^[A-Za-z0-9_-]{3,16}$ ]] && name="$D1_PLAYER_NAME"
    mkdir -p "$FRIENDS_DIR"; chmod 700 "$FRIENDS_DIR"; rm -f "$FRIENDS_DIR/code.txt"
    D1_LINK_CODE="$LINK_CODE" "$(bin_dir)/d1-link" "$@" --key-file "$FRIENDS_DIR/key.txt" --identity "$FRIENDS_DIR/identity.txt" --name "$name" --release "$(friends_release)" \
        </dev/null >"$dir/link.log" 2>"$dir/link.err.log" & link=$!; pids+=("$link")
    until grep -qx 'd1-link: ready' "$dir/link.log" 2>/dev/null; do
        if ! kill -0 "$link" 2>/dev/null || (( t++ > 300 )); then
            die "Playing with friends: $(sed -n 's/^d1-link: failed //p' "$dir/link.log" | grep . || echo 'no connection was made')"
        fi
        sleep 0.2
    done
}
friends_open() { # $1 = the run folder. This PC's servers run already: a relay server of our own before them, d1-link before that
    local i
    start_link "$1" host --relay-port 47710 --keys "$FRIENDS_DIR/keys.json" --code-file "$FRIENDS_DIR/code.txt"
    "$(bin_dir)/d1-relay" server --listen 127.0.0.1:47710 --keys "$FRIENDS_DIR/keys.json" --set "$HOST_IP,127.0.0.1" --target-port-offset "$FRIENDS_OFFSET" \
        </dev/null >"$1/relay-server.log" 2>"$1/relay-server.err.log" & pids+=($!)
    for ((i = 0; i < 50; i++)); do ! port_up 127.0.0.1 47710 || break; sleep 0.2; done
    say "The code your friends join with is in $FRIENDS_DIR/code.txt (the launcher shows it). It works as long as you play."
    say "What goes between you is encrypted. A friend's PC and yours see each other's internet address, so only give the code to people you know."
}

check_net() { # the system-level pieces the chosen network needs
    if [[ "$NET" == lab ]]; then
        has_lab || die "$LAB_IP is not on lo: run d1-linux.sh net-up"
        has_hosts || die "hosts redirects missing: run d1-linux.sh net-up"
    fi
    if (( OFFSET == 0 )) && ! low_ports_ok; then
        die "ports 80 and 443 need $PORT_START_FILE at 80 or lower (it is $(port_start)): run d1-linux.sh net-up ports"
    fi
}

# The client patch for the emulator, AppVer matched to the param.sfo it loads (as tools/ps4_setup/D1ClientPatch.ps1): another label and
# the emulator skips the whole patch.
APPVER=01.33
write_patch() { sed "s/AppVer=\"01\.00\"/AppVer=\"$APPVER\"/g" "$D1_SRC/ps4/patches/CUSA00219-56578-lab-orbit.xml" > "$PATCH"; }
# Sets APPVER and VERSION_TEXT. 0: the updated game; 3: the old 1.00 program; else it cannot be told.
read_version() {
    local out="" rc=0 label tool="$HERE/d1_ui_bridge.py"
    local native=""; ! is_native_emu || native=native
    out="$(python3 -I "$tool" "$D1_GAME" "$D1_UPDATE" "$D1_DATA/eboot-build.json" $native)" || rc=$?
    out="${out//$'\r'/}"; label="${out%%$'\n'*}"; VERSION_TEXT=""
    [[ "$out" != *$'\n'* ]] || VERSION_TEXT="${out#*$'\n'}"
    [[ ! "$label" =~ ^[0-9A-Za-z._-]{1,16}$ ]] || APPVER="$label"
    return "$rc"
}
# Stops a start of the old game before anything is launched, and makes the client patch fresh.
check_version() {
    local rc=0; read_version || rc=$?
    case "$rc" in
        0) ;;
        3) die "$VERSION_TEXT" ;;
        *) say "note: ${VERSION_TEXT:-Could not check the game version.} Starting anyway." ;;
    esac
    [[ ! -f "$PATCH" ]] || write_patch
    [[ "$rc" != 0 ]] || check_copy      # the check knows the updated game's files only
}
# Stops a start of a copy of the game that is known not to run (files missing, damaged or still encrypted), as Setup does on Windows.
check_copy() {
    local out="" rc=0 line native="" tool="$HERE/d1_ui_bridge.py"
    ! is_native_emu || native=native
    [[ -f "$D1_DATA/package-check.json" ]] || say "checking your copy of the game..."
    out="$(python3 -I "$tool" copy "$D1_GAME" "$D1_UPDATE" "$D1_DATA/package-check.json" "$(bin_dir)/d1-pkg" \
        "$D1_SRC/ps4/fixtures/56578/package-generations.txt" $native)" || rc=$?
    [[ "$rc" != 3 ]] || die "$out"
    while IFS= read -r line; do [[ -z "$line" ]] || say "WARNING: $line"; done <<<"$out"
}

cmd_prepare() {
    need D1_GAME; need D1_SRC
    mkdir -p "$D1_DATA"
    read_version || true      # only the patch's label here: a start is what refuses the old game
    write_patch
    say "ok: client patch $PATCH ($(grep -c "AppVer=\"$APPVER\"" "$PATCH") sections)"
    if [[ "${1:-}" == hosted ]]; then say "hosted only: no ELF or manifest needed (our servers have their own)"; return 0; fi
    [[ -d "$D1_UPDATE" ]] || die "no update folder at $D1_UPDATE (set D1_UPDATE)"
    local pkg; pkg="$(bin_dir)/d1-pkg"
    [[ -x "$pkg" ]] || die "build the servers first: cd $D1_SRC/ps4/d1-server && cargo build --release"
    # The 01.33 executable is the update's; fall back to the base's for a merged dump.
    local eboot="$D1_UPDATE/eboot.bin"; [[ -f "$eboot" ]] || eboot="$D1_GAME/eboot.bin"
    python3 -I "$MACOS/d1-self-to-elf.py" "$eboot" "$ELF"
    say "building the served manifest (can take a while)..."
    "$pkg" --dir "$D1_GAME/packages" --dir "$D1_UPDATE/packages" manifest --allow-overflow -o "$MANIFEST.tmp"
    mv "$MANIFEST.tmp" "$MANIFEST"
    local sha; sha="$(sha256sum "$MANIFEST" | cut -d' ' -f1)"
    if [[ "$sha" == "$MANIFEST_PIN" ]]; then say "ok: manifest matches the pinned 56578 manifest"
    elif grep -aqs CUSA00219 "$D1_GAME/sce_sys/param.sfo"; then
        say "WARNING: your copy of the game does not look complete: its package list differs from a full CUSA00219 01.33 copy. The game will probably crash after 'Preparing'. Copy the game and its update again, then prepare again (manifest sha256 $sha)."
    else say "NOTE: manifest sha256 $sha differs from the CUSA00219 pin (expected for another region's packages; tell the developer)"; fi
}

hosts_names() { awk '/^[[:space:]]*127\.0\.0\.1[[:space:]]/ {print $2}' "$D1_SRC/tools/ps4_setup/d1-hosts.txt" | awk '!seen[$0]++'; }

write_hosts() { # $1 = target address, or empty to remove the block
    local tmp
    # A start marker with no end marker (hand-edited): removing "up to the end" would cut the rest of the file. Refuse.
    if grep -qxF "$BEGIN" /etc/hosts && ! grep -qxF "$END" /etc/hosts; then
        die "/etc/hosts has the '$BEGIN' line but no '$END' line; not changed. Fix it by hand (backups: /etc/hosts.d1-backup-*)"
    fi
    tmp="$(mktemp)"
    awk -v b="$BEGIN" -v e="$END" '$0==b{s=1;next} $0==e{s=0;next} !s' /etc/hosts > "$tmp"
    if [[ -n "$1" ]]; then
        { echo "$BEGIN"; hosts_names | while read -r n; do printf '%-11s %s\n' "$1" "$n"; done; echo "$END"; } >> "$tmp"
    fi
    sudo cp /etc/hosts "/etc/hosts.d1-backup-$(date +%Y%m%d-%H%M%S)"
    # keep the three newest backups
    ls -1t /etc/hosts.d1-backup-* 2>/dev/null | tail -n +4 | while read -r old; do sudo rm -f -- "$old"; done
    sudo cp "$tmp" /etc/hosts; rm -f "$tmp"   # cp keeps the file's own owner, mode and SELinux label
    if has_cmd resolvectl; then sudo resolvectl flush-caches 2>/dev/null || true; fi
}

# Ports 80 and 443 for ordinary programs: one sysctl, kept until reboot or net-down. The previous value is saved to put back.
ports_up() {
    mkdir -p "$D1_DATA"
    if ! low_ports_ok; then
        [[ -s "$PORT_START_PREV" ]] || port_start > "$PORT_START_PREV"
        sudo sysctl -w net.ipv4.ip_unprivileged_port_start=80 >/dev/null
    fi
}
ports_down() {
    if [[ -s "$PORT_START_PREV" ]]; then
        sudo sysctl -w "net.ipv4.ip_unprivileged_port_start=$(cat "$PORT_START_PREV")" >/dev/null && rm -f "$PORT_START_PREV"
    fi
}

cmd_net_up() {
    if [[ "${1:-}" == ports ]]; then ports_up; say "ok: ports below 1024 are open to ordinary programs (now $(port_start); undo: d1-linux.sh net-down)"; return 0; fi
    need D1_SRC; has_cmd ip || die "the ip command (iproute2) is needed"
    has_lab || sudo ip addr add "$LAB_IP/32" dev lo
    write_hosts "$LAB_IP"
    ports_up
    say "ok: $LAB_IP on lo, $(hosts_names | wc -l | tr -d ' ') names -> $LAB_IP, ports below 1024 open (undo: d1-linux.sh net-down)"
}

cmd_net_down() {
    if has_lab; then sudo ip addr del "$LAB_IP/32" dev lo; fi
    if has_hosts; then write_hosts ""; fi
    ports_down
    say "ok: lab address, redirects and the port setting removed"
}

# Sign user 1000 in to the local shadNet in $EMU_USER/users.json under $1 (default D1Guardian). Creates the file with
# the fork's default four-user layout (UserManager::CreateDefaultUsers in src/core/user_manager.cpp, matching
# Update-D1EmulatorUsers in tools/ps4_setup/D1Paths.ps1) when missing; keeps every other user and key when present.
# Prints "created", "updated" or "unchanged" and never prints the Guardian name.
update_users_json() {
    local npid="${1:-D1Guardian}"
    mkdir -p "$EMU_USER"
    python3 -I - "$EMU_USER/users.json" "$npid" <<'PY'
import json, pathlib, sys
p, npid = pathlib.Path(sys.argv[1]), sys.argv[2]
exists = p.exists()
if exists:
    try:
        u = json.loads(p.read_text(encoding="utf-8-sig"))
    except json.JSONDecodeError as e:
        raise SystemExit(f"{p} is not valid JSON ({e}); not changed")
    if not isinstance(u, dict):
        raise SystemExit(f"{p} is not a JSON object; not changed")
else:
    u = {
        "Users": {
            "commit_hash": "",
            "user": [
                {
                    "user_id": 1000 + i,
                    "user_color": i + 1,
                    "user_name": f"shadPS4-{i + 1}" if i else "shadPS4",
                    "player_index": i + 1,
                    "shadnet_npid": "",
                    "shadnet_password": "",
                    "shadnet_token": "",
                    "shadnet_email": "",
                    "shadnet_enabled": False,
                    "np_country": "us",
                    "np_language": "en",
                    "np_age": 30,
                    "np_date_of_birth": "1994-01-01",
                }
                for i in range(4)
            ],
        }
    }
users_obj = u.get("Users")
user_list = users_obj.get("user") if isinstance(users_obj, dict) else None
target = next((e for e in user_list if isinstance(e, dict) and e.get("user_id") == 1000), None) if isinstance(user_list, list) else None
if target is None:
    raise SystemExit(f"{p} has no user 1000; not changed")
# "d1-local" is a fixed local-only placeholder for the loopback shadNet, not a secret
want = dict(shadnet_enabled=True, shadnet_npid=npid, shadnet_password="d1-local")
changed = not exists
for k, v in want.items():
    if target.get(k) != v or type(target.get(k)) is not type(v):
        target[k] = v
        changed = True
if not changed:
    print("unchanged")
else:
    p.write_text(json.dumps(u, indent=4) + "\n", encoding="utf-8")
    print("updated" if exists else "created")
PY
}

cmd_config() {
    need D1_SRC
    # A current shadPS4 is CLI-only and writes no config until it plays a game: start from an empty one (the emulator fills in
    # its own defaults for every key that is missing).
    mkdir -p "$EMU_USER"
    [[ -f "$EMU_USER/config.json" ]] || { echo '{}' > "$EMU_USER/config.json"; say "created an empty $EMU_USER/config.json"; }
    local stamp; stamp="$(date +%Y%m%d-%H%M%S)"
    cp "$EMU_USER/config.json" "$EMU_USER/config.json.d1-backup-$stamp"
    [[ -f "$EMU_USER/users.json" ]] && cp "$EMU_USER/users.json" "$EMU_USER/users.json.d1-backup-$stamp"
    local npid=D1Guardian   # the Guardian's name, as the launcher passes it: 3 to 16 letters, digits, _ or -
    [[ "${D1_PLAYER_NAME:-}" =~ ^[A-Za-z0-9_-]{3,16}$ ]] && npid="$D1_PLAYER_NAME"
    D1_WIDTH="${D1_WIDTH:-}" D1_HEIGHT="${D1_HEIGHT:-}" python3 -I - "$EMU_USER" "$D1_SRC/tools/ps4_setup/shadps4-config.d1.json" <<'PY'
import json, os, sys, pathlib
user, tmpl = pathlib.Path(sys.argv[1]), json.load(open(sys.argv[2]))
cfg_p = user / "config.json"; cfg = json.loads(cfg_p.read_text(encoding="utf-8-sig"))
for sec, kv in tmpl.items():
    cfg.setdefault(sec, {}).update(kv)
w, h = os.environ.get("D1_WIDTH", ""), os.environ.get("D1_HEIGHT", "")
if w.isdigit() and h.isdigit() and (int(w), int(h)) != (1920, 1080):
    cfg["D1Video"] = {**cfg.get("D1Video", {}), "width": int(w), "height": int(h)}   # F10's field of view and the rest stay; the render-size route (apply_emu_env sets D1_VIDEO=1)
    print(f"ok: render size {w}x{h} (D1Video in config.json)")
else:
    for k in ("width", "height"):
        cfg.get("D1Video", {}).pop(k, None)
gen = cfg.get("General", {})
for k in tmpl.get("Network", {}):   # the network keys live in Network only
    gen.pop(k, None)
cfg_p.write_text(json.dumps(cfg, indent=4) + "\n", encoding="utf-8")
print("ok: config.json network keys set (local shadNet 127.0.0.1:31313, UPnP off)")
for home in range(1000, 1004):   # skips the first-run Save Migration question
    for sub in ("savedata", "trophy", "inputs"):
        (user / "home" / str(home) / sub).mkdir(parents=True, exist_ok=True)
PY
    local ustate; ustate="$(update_users_json "$npid")"
    if [[ "$ustate" == created ]]; then
        say "ok: created users.json; user 1000 signs in to the local shadNet"
    else
        say "ok: users.json user 1000 signs in to the local shadNet"
    fi
    say "backups: $EMU_USER/*.d1-backup-$stamp"
}

# Stop what this script started, by exact PID only.
cleanup() {
    trap - EXIT INT TERM HUP
    local p
    [[ "$(head -n 1 "$PIDFILE" 2>/dev/null)" != "$$" ]] || rm -f "$PIDFILE"   # only this run's own file
    say "stopping: ${pids[*]:-}"
    for p in "${pids[@]:-}"; do [[ -n "$p" ]] && kill "$p" 2>/dev/null || true; done
    sleep 1
    for p in "${pids[@]:-}"; do [[ -n "$p" ]] && kill -9 "$p" 2>/dev/null || true; done
    return_keys
    [[ -z "$out" ]] || say "run folder: $out"
}
# A signal ends the script (the EXIT trap then runs cleanup once); without the exit, a Ctrl-C would stop the cleanup's
# victims and then carry on with the start.
install_traps() {
    trap cleanup EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    trap 'exit 129' HUP
}

# The pid file of this run: line 1 is this script's pid, then the pids it started. It lets a later run tell a leftover
# (the script is gone) from a live run, and stop only those pids.
PIDFILE="$D1_DATA/servers.pid"
write_pidfile() { mkdir -p "$D1_DATA"; { echo "$$"; printf '%s\n' "${pids[@]:-}"; } > "$PIDFILE"; }
# True when $1 is alive and its command line mentions $2 (a recycled pid is not ours).
pid_is() { [[ -r "/proc/$1/cmdline" ]] && [[ "$(tr '\0' ' ' < "/proc/$1/cmdline" 2>/dev/null)" == *"$2"* ]]; }
stop_leftovers() { # $1 = the servers' folder
    [[ -s "$PIDFILE" ]] || return 0
    local owner p list=()
    owner="$(head -n 1 "$PIDFILE")"
    if [[ "$owner" =~ ^[0-9]+$ ]] && pid_is "$owner" "d1-linux.sh"; then
        die "another d1-linux.sh run is going (pid $owner): close its game window or press Ctrl-C there first"
    fi
    while IFS= read -r p; do
        [[ "$p" =~ ^[0-9]+$ && "$p" != "$owner" ]] && pid_is "$p" "$1/" && list+=("$p")
    done < <(tail -n +2 "$PIDFILE")
    if (( ${#list[@]} )); then
        say "stopping leftovers of an earlier run (pids ${list[*]})"
        kill "${list[@]}" 2>/dev/null || true
        sleep 2
    fi
    rm -f "$PIDFILE"
}

# The Guardian name this run signs in as: D1_PLAYER_NAME when it is 3 to 16 letters, digits, _ or -, else D1Guardian (what D1Paths.ps1
# -Npid does on Windows). It goes into the emulator's users.json (user 1000) at every start (creating users.json when missing and
# ensuring user 1000 signs in to the local shadNet); the name is never printed.
set_npid() {
    local npid=D1Guardian
    # a name from the relay seat (D1_NET_SELF set) is used as it is, even when it has 1 or 2 characters
    local min=3; [[ -n "${D1_NET_SELF:-}" ]] && min=1
    [[ "${D1_PLAYER_NAME:-}" =~ ^[A-Za-z0-9_-]{$min,16}$ ]] && npid="$D1_PLAYER_NAME"
    update_users_json "$npid" >/dev/null || say "note: the Guardian name could not be set in users.json"
}

# The client patch to start with: $PATCH, or with D1_FPS60=1 the 60 Hz one made the same way (AppVer matched the same way).
client_patch() {
    if [[ "${D1_FPS60:-}" == 1 ]]; then
        local src="$D1_SRC/ps4/patches/CUSA00219-56578-lab-orbit-60hz.xml" dst="$D1_DATA/d1-lab-orbit-60hz-0133.xml"
        if [[ -f "$src" ]] && sed "s/AppVer=\"01\.00\"/AppVer=\"$APPVER\"/g" "$src" > "$dst"; then echo "$dst"; return 0; fi
        echo "no 60 Hz client patch in this release: playing at the stock 30 Hz clock" >&2
    fi
    echo "$PATCH"
}

# Starts the emulator (background; its pid is $EMU_PID) with the profile's knobs. $1 = run folder, $2 = a file of KEY=VALUE lines.
# The launcher's game language (D1_LAUNCHER_LANGUAGE: a PS4 system language id): General.console_language of the emulator's config.json, set
# before each start, only when it differs. Written through a temporary file in the same folder (config.json.bak is kept once). Nothing set, or a
# config.json that does not parse or whose General is not an object: the file stays as it is.
apply_language() {
    [[ "${D1_LAUNCHER_LANGUAGE:-}" =~ ^(0|1|2|3|4|5|17)$ && -f "$EMU_USER/config.json" ]] || return 0
    python3 -I - "$EMU_USER/config.json" "$D1_LAUNCHER_LANGUAGE" <<'PY' || say "game language: config.json was left as it is"
import json, os, shutil, sys, tempfile
path, lang = sys.argv[1], int(sys.argv[2])
with open(path, encoding="utf-8-sig") as f:
    cfg = json.load(f)
gen = cfg.setdefault("General", {})
if not isinstance(cfg, dict) or not isinstance(gen, dict):
    sys.exit(1)
if gen.get("console_language") == lang:
    sys.exit(0)
gen["console_language"] = lang
if not os.path.exists(path + ".bak"):
    shutil.copy2(path, path + ".bak")
fd, tmp = tempfile.mkstemp(dir=os.path.dirname(path), prefix=".config.", suffix=".tmp")
with os.fdopen(fd, "w", encoding="utf-8") as f:
    json.dump(cfg, f, indent=4, ensure_ascii=False)
    f.write("\n")
os.replace(tmp, path)
PY
}

# The launcher's own key bindings (Settings, Keys) go into the emulator's input_config for this start; its own files come back at the end, or at the
# next start after a kill. Nothing happens without bindings, with the PC layout off or for the native game (it has keys of its own).
keys_tool() {
    local tool="$HERE/d1_ui_bridge.py"
    [[ -f "$tool" ]] || tool="$HERE/../linux/d1_ui_bridge.py"
    python3 -I "$tool" "$@"
}
lend_keys() {
    keys_lent=1
    [[ "${D1_PC_LAYOUT:-}" != 0 ]] || { return_keys; return 0; }      # what a killed start left still goes back
    keys_tool lend-keys "${D1_LAUNCHER_INPUT_DIR:-$CONF_DIR/input}" "$EMU_USER/input_config" || say "WARNING: your key bindings could not be applied"
}
return_keys() {
    [[ -n "${keys_lent:-}" ]] || return 0
    keys_lent=""
    keys_tool return-keys "$EMU_USER/input_config" || say "WARNING: the emulator's own key file could not be put back; the next start tries again"
}

# The profile's emulator knobs ($1), then the Discord ones: every start of the game goes through here. The launcher's Settings are already in the environment and win over them (an empty one is skipped).
apply_emu_env() {
    local n kv k v chosen=()
    for n in D1_FPS D1_FULLSCREEN D1_OVERLAY D1_FPS_FAST_GUARD D1_FPS_FLOOR D1_MOUSE_LOOK_SENS D1_MOUSE_ADS_SENS \
             D1_MOUSE_INVERT_Y D1_KBM_PROMPTS D1_PC_LAYOUT D1_MOUSE_LOOK D1_MOUSE_BUTTONS D1_MOUSE_CURSOR D1_PAD_KEEP_KEYBOARD D1_TELEPORT; do
        [[ -n "${!n:-}" ]] && chosen+=("$n=${!n}")
    done
    while IFS= read -r kv; do
        [[ -n "$kv" ]] || continue; k="${kv%%=*}"; v="${kv#*=}"
        if [[ -z "$v" ]]; then unset "$k"; else export "$k=$v"; fi
    done < "$1"
    for kv in ${chosen[@]+"${chosen[@]}"}; do export "$kv"; done
    # The PC layout off takes its mouse layers with it, as on Windows (the profile turns them on).
    [[ "${D1_PC_LAYOUT:-}" != 0 ]] || unset D1_MOUSE_CURSOR D1_MOUSE_BUTTONS D1_MOUSE_LOOK D1_PAD_KEEP_KEYBOARD D1_KBM_PROMPTS
    export D1_VIDEO=1   # the in-game F10 panel at every render size, whatever the profile says, as on Windows
    export_discord_knobs
}

# Discord rich presence (#474; the Windows launcher's Start-D1Session.ps1): the emulator shows "Project Tiger" with the session as its state
# line. On unless the Settings switch "Show what I'm playing in Discord" (D1_LAUNCHER_DISCORD=0) is off; a D1_DISCORD, D1_DISCORD_STATE or
# D1_DISCORD_APP_ID of the tester's own wins. An emulator build without these knobs ignores them. The state is named after the session
# (orbit, Play together: "In orbit"; Mission 1: the picked activity's name from tools/launcher/activities.tsv, else "A Guardian Rises"; the Tower).
discord_state() { # $1 = the session, $2 = the activity index (Mission 1 only); prints the state line, or nothing for a session that has none
    local name=""
    case "${1:-}" in
        orbit|together) printf '%s\n' "In orbit" ;;
        tower) printf '%s\n' "The Tower" ;;
        mission1)
            if [[ "${2:-}" =~ ^[0-9]+$ && -f "${D1_SRC:-}/tools/launcher/activities.tsv" ]]; then
                name="$(awk -F'\t' -v i="$2" '$1 == i { sub(/\r$/, "", $3); print $3; exit }' "$D1_SRC/tools/launcher/activities.tsv" 2>/dev/null)"
            fi
            printf '%s\n' "${name:-A Guardian Rises}" ;;
    esac
}
export_discord_knobs() { # the session and activity of the caller (cmd_hosted's $session and $activity, cmd_run's $want)
    if [[ "${D1_LAUNCHER_DISCORD:-}" == 0 ]]; then export D1_DISCORD=0
    elif [[ -z "${D1_DISCORD:-}" ]]; then export D1_DISCORD=1; fi
    if [[ -z "${D1_DISCORD_STATE:-}" ]]; then
        local state; state="$(discord_state "${session:-${want:-}}" "${activity:-}")"
        [[ -z "$state" ]] || export D1_DISCORD_STATE="$state"
    fi
}

start_emulator() {
    local run="$1" envfile="$2" patch
    patch="$(client_patch)"
    set_npid
    touch "$run/emu-started"
    apply_language
    is_native_emu || lend_keys
    ( cd "$D1_EMU"
      apply_emu_env "$envfile"
      # d1native-emu.sh looks for the update itself (<game>-UPDATE) unless it is told: this script may have found <game>-patch.
      if is_native_emu; then export D1_UPDATE; fi
      # The native game offers bots on This PC (cmd_run); on hosted servers it only plays those the server puts in a
      # Crucible match. It starts them itself (native/src/d1bots.c).
      unset D1_BOTS_PYTHON D1_BOTS_SCRIPT D1_BOTS_SERVER_FILL
      if is_native_emu; then
          [[ "${THIS_PC:-}" == 1 ]] || export D1_BOTS_SERVER_FILL=1
          export D1_BOTS_PYTHON=python3 D1_BOTS_SCRIPT="$D1_SRC/lab/crucible-bots/bodylab/matchbots.py"
      fi
      # Its button prompts have a setting of their own (F10), so the launcher's switch being off must be said: nothing set means that one decides.
      # The render size goes to it by its own name (the emulator's is in config.json); one the tester set by hand wins.
      [[ -z "${native_start:-}" ]] || export D1_KBM_PROMPTS="${D1_KBM_PROMPTS:-0}" D1_RESOLUTION="${D1_RESOLUTION:-${D1_WIDTH:-1920}x${D1_HEIGHT:-1080}}"
      [[ "${D1_LAUNCHER_SERVERS:-}" == this-pc ]] || unset D1_TELEPORT      # the F10 teleport is for This PC only (from the settings file and the environment alike)
      # On a Wayland desktop with the NVIDIA driver the emulator's window can fail ("Failed to create swapchain:
      # ErrorSurfaceLostKHR"); X11 (XWayland) works. The tester's own SDL_VIDEODRIVER, or D1_LINUX_EMU_ENV, wins.
      if [[ -z "${SDL_VIDEODRIVER:-}" && "${XDG_SESSION_TYPE:-}" == wayland && -n "${DISPLAY:-}" && -d /proc/driver/nvidia ]]; then
          export SDL_VIDEODRIVER=x11
      fi
      for kv in ${D1_LINUX_EMU_ENV:-}; do [[ "$kv" == *=* ]] && export "$kv"; done
      export D1_GUEST_IP="$LAB_IP"
      if [[ "$NET" == contained ]]; then
          # The emulator reads D1_NET_HOSTS as a plain path; it fails closed (refuses everything) on a bad value.
          export D1_NET_CONTAINED="$CONTAINED_HOST" D1_NET_HOSTS="$D1_SRC/tools/ps4_setup/d1-hosts.txt"
          if (( OFFSET > 0 )); then export D1_NET_LOW_PORT_OFFSET="$OFFSET"; else unset D1_NET_LOW_PORT_OFFSET; fi
      else
          unset D1_NET_CONTAINED D1_NET_HOSTS D1_NET_LOW_PORT_OFFSET
      fi
      if [[ -n "${MOVED_PORTS:-}" ]]; then export D1_NET_MOVED_PORTS="$MOVED_PORTS"; else unset D1_NET_MOVED_PORTS; fi
      env | grep -E '^(D1_|VK_|SDL_)' | grep -Ev '^(D1_PLAYER_NAME|D1_NET_SELF)=' | sort > "$run/emulator-environment.txt"
      exec "$EMU_EXE" --show-fps -p "$patch" -g "$D1_GAME/eboot.bin" ) \
        >"$run/emulator.log" 2>&1 &
    EMU_PID=$!
    pids+=("$EMU_PID")
}

# "d1-relay: moved P=Q" lines (before `ready`): sets MOVED_PORTS and says each one.
take_moved_ports() { # $1 = the run folder
    local m
    MOVED_PORTS=''
    for m in $(sed -n 's/^d1-relay: moved \([0-9]\{1,5\}=[0-9]\{1,5\}\)[[:space:]]*$/\1/p' "$1/relay.log" 2>/dev/null); do
        say "port ${m%=*} is used by another program; Destiny uses ${m#*=} instead"
        MOVED_PORTS="${MOVED_PORTS:+$MOVED_PORTS,}$m"
    done
}

# The emulator's processor time (1/100 s) and read calls so far, from its /proc folder; 0 for what cannot be read.
emu_work() { # $1 = /proc/<pid>
    local s reads
    local -a f
    s="$(cat "$1/stat" 2>/dev/null || true)"
    read -r -a f <<<"${s##*) }" || true      # after the name: state first, utime and stime are the 12th and 13th
    reads="$(awk '$1 == "syscr:" { print $2 }' "$1/io" 2>/dev/null || true)"
    echo "$(( ${f[11]:-0} + ${f[12]:-0} )) ${reads:-0}"
}
# The start's deadline, in seconds after the start, as Get-D1BusyDeadline of Start-D1ContainedBoot.ps1: 30 s from now when the
# emulator worked since the last look, never later than 9 minutes (the relay ends an unused session at 10); else the one it had.
busy_deadline() { # $1 = the deadline, $2 = now, $3 = 1 when it worked
    local next=$(( $2 + 30 ))
    (( next <= 540 )) || next=540
    if (( $3 && next > $1 )); then echo "$next"; else echo "$1"; fi
}

# The emulator must say it has the contained network, or it is stopped (its own refusals would otherwise go unseen).
# Before that line it reads every saved shader, which takes minutes from a cold disk, so a working one gets more than 120 s.
confirm_contained() { # $1 = run folder; waits 120 s, up to 540 while the emulator works
    # The host address must end there: 127.77.0.2 is not 127.77.0.20.
    local run="$1" t=0 log="$EMU_USER/log/shad_log.txt"
    local start=$SECONDS deadline=120 look=10 said=0 work cpu=0 reads=0 c r
    local want="D1 contained network: ${LAB_IP//./\\.} -> ${CONTAINED_HOST//./\\.}([^0-9]|\$)"
    while :; do
        if grep -qE "$want" "$run/emulator.log" 2>/dev/null ||
           { [[ "$log" -nt "$run/emu-started" ]] && grep -qE "$want" "$log" 2>/dev/null; }; then
            say "ok: the emulator confirms its contained network ($LAB_IP -> $CONTAINED_HOST)"; return 0
        fi
        kill -0 "$EMU_PID" 2>/dev/null || die "the emulator exited before it confirmed its contained network; see $run/emulator.log"
        t=$(( SECONDS - start ))
        if (( t >= look )); then
            look=$(( t + 10 ))
            read -r c r <<<"$(emu_work "/proc/$EMU_PID")"
            work=0; (( c - cpu >= 100 || r - reads >= 20 )) && work=1
            cpu=$c reads=$r
            deadline="$(busy_deadline "$deadline" "$t" "$work")"
            if (( deadline > 120 && ! said )); then said=1; say "the emulator is still preparing its graphics"; fi
        fi
        (( t < deadline )) || break
        sleep 1
    done
    kill "$EMU_PID" 2>/dev/null || true
    die "the emulator did not confirm its contained network in $t s and was stopped; see $run/emulator.log"
}

# One watcher for cleanup to stop. Keep a byte offset instead of recounting the whole log.
watch_progress() { # $1 = emulator log
    python3 -I - "$1" "$EMU_PID" "$$" <<'PY' &
import os, re, sys, time

path, emulator, launcher = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
progress = re.compile(rb"Entering state '[^'\n]*'|for reason 'error\.[a-z_]+'")
block = 64 * 1024
previous = None
offset, partial, suffix = 0, b"", b""
while os.getppid() == launcher:
    try:
        os.kill(emulator, 0)
    except OSError:
        break
    try:
        with open(path, "rb", buffering=0) as log:
            current = os.fstat(log.fileno())
            # The same file can be truncated and grow past our offset between polls.
            # Check a short suffix on changes, without reading anything when idle.
            same = previous is not None and os.path.samestat(previous, current) and current.st_size >= offset
            if same and (current.st_size != offset or current.st_mtime_ns != previous.st_mtime_ns):
                log.seek(offset - len(suffix))
                same = log.read(len(suffix)) == suffix
            if not same:
                offset, partial, suffix = 0, b"", b""
            previous = current
            log.seek(offset)
            while offset < current.st_size:
                chunk = log.read(min(block, current.st_size - offset))
                if not chunk:
                    break
                offset += len(chunk)
                suffix = (suffix + chunk[-64:])[-64:]
                data = partial + chunk
                end = data.rfind(b"\n") + 1
                # Wait for complete lines. On an oversized line drain complete
                # matches and keep one block of overlap for a split token.
                keep = max(end, len(data) - block)
                if b"Entering state '" in data or b"for reason 'error." in data:
                    for match in progress.finditer(data, 0, end if keep == end else len(data)):
                        sys.stdout.buffer.write(match[0] + b"\n")
                        keep = max(keep, match.end())
                partial = data[keep:]
            sys.stdout.buffer.flush()
    except FileNotFoundError:
        previous = None
    except OSError:
        pass  # Log temporarily unreadable. Retry from the last successful read.
    time.sleep(2)
PY
    pids+=($!)
}

diagnose() { # $1 = run folder
    say "--- diagnostics (also saved to $1/diagnostics.txt)"
    { set +e +o pipefail
        echo "# processes (STAT: R/S running, T stopped)"
        ps -o pid,stat,etime,args -p "$(IFS=,; echo "${pids[*]}")" 2>&1 | cut -c1-160
        echo "# sockets listening on 80 / 443 / 8080 / 31313 and the contained ports"
        has_cmd ss && ss -ltn 2>/dev/null | grep -E "[.:](80|443|8080|8443|20080|20443|31313)[[:space:]]" | cut -c1-120
        echo "# net: $NET, host $HOST_IP, offset $OFFSET; unprivileged port start $(port_start); open files limit $(ulimit -n)"
        echo "# connects"
        local x
        for x in "$HOST_IP ${PORT[80]:-$(p80)}" "$HOST_IP ${PORT[443]:-$(p443)}" "$HOST_IP ${PORT[4110]:-4110}" "127.0.0.1 ${PORT[31313]:-31313}" "127.0.0.1 ${PORT[31315]:-31315}"; do
            # shellcheck disable=SC2086 # the pair is two words
            port_up $x && echo "up:   $x" || echo "DOWN: $x"
        done
        echo "curl http://$HOST_IP:${PORT[80]:-$(p80)}/ : $(curl -s -o /dev/null -w '%{http_code}' --max-time 4 "http://$HOST_IP:${PORT[80]:-$(p80)}/" 2>&1; echo " exit=$?")"
    } 2>&1 | tee "$1/diagnostics.txt" || true
}

# The launch profile file for a session name (orbit, mission1, a profile file or a name in ps4/profiles); shared by run and store-dir.
pick_profile() {
    local want="$1" profile
    case "$want" in
        orbit) profile="$D1_SRC/tools/launcher/session-base.env" ;;   # the launcher's Orbit tile
        mission1) profile="$MACOS/mission1.env" ;;                      # the launcher's Mission 1 tile
        *) profile="$want" ;;
    esac
    [[ -f "$profile" ]] || profile="$D1_SRC/ps4/profiles/$want"
    [[ -f "$profile" ]] || die "no profile '$want' (orbit, mission1, or a profile file)"
    printf '%s' "$profile"
}
# Resolves profile $1 into folder $2 (launch.env, server.env, ...). $3 = the server binaries' folder, $4 = the run folder (RUN).
read_profile() {
    python3 -I "$MACOS/d1-profile.py" "$1" "$2" REPO="$D1_SRC" FIXTURES="$D1_SRC/ps4/fixtures/56578" \
        PROFILES="$D1_SRC/ps4/profiles" RUN="$4" BIN="$3" STAGING="$D1_DATA/staging" ROOT="$D1_DATA" \
        TOOLS="$D1_DATA/tools" WORKSPACE="$D1_DATA" || die "the profile could not be read"
}

# Tower characters (#1091): the orbit and mission1 sessions' world tables name the Tower North hand list only, so the plaza's and the hangar's
# vendors are missing when they go to the Tower. Same steps as Start-D1Session.ps1: copy the fixtures' mission folder to the staging folder, make the
# all-areas list and the table that names it (and starts on the plaza) with tools/ps4_setup/d1-tower-npcs.py, and set D1_AH_WORLD_TABLE and
# D1_AH_SENSOR_AUTHORITY. Returns 1 (and sets nothing) when anything is missing or fails.
tower_npcs() { # $1 = the run folder, $2 = orbit or mission1 (whose table differs)
    local tool="$D1_SRC/tools/ps4_setup/d1-tower-npcs.py" fix="$D1_SRC/ps4/fixtures/56578" stage="$D1_DATA/staging/launcher"
    local list=sensor-clients-city_tower_all-areas.txt option=--orbit-table name=world-table-cine-live.txt
    [[ "$2" == mission1 ]] && option=--world-table name=world-table-tower.txt
    local table="$D1_DATA/staging/launcher/mission/$name"
    [[ -f "$tool" ]] || { say "Tower characters: $tool is missing (update the checkout)"; return 1; }
    [[ -d "$fix/mission" ]] || return 1
    rm -rf "$stage/mission"; mkdir -p "$stage" || return 1
    cp -r "$fix/mission" "$stage/mission" || return 1
    python3 -I "$tool" --out "$stage/mission/$list" "$option" "$table" --fixtures "$fix" >"$1/tower-npcs.log" 2>&1 || { say "Tower characters: d1-tower-npcs.py failed (see $1/tower-npcs.log)"; return 1; }
    export D1_AH_WORLD_TABLE="$table" D1_AH_SENSOR_AUTHORITY=3,1,0
}

# Refuses a start when the drive of the data folder, of the emulator or of the home folder has less than 1 GB free (on Windows: preflight.cpp).
# Exit 77: the launcher starts anyway at the next Play, for what was refused (D1_DRIVE_ANYWAY=";mount|use;..."; a passed check
# forgets it). A free space that cannot be read is skipped.
check_drives() {
    local pair use dir out free mount note="drive check:" full="" short="" seen="|"
    for pair in "for its data|$D1_DATA" "for its data|$D1_DATA/runs" "to run|${D1_EMU:-}" "home|${HOME:-}"; do
        use="${pair%%|*}"; dir="${pair#*|}"
        while [[ ! -e "$dir" && "$dir" == */?* ]]; do dir="${dir%/*}"; done
        out="$(df -Pk "$dir" 2>/dev/null | awk 'NR==2 && match($0, /-?[0-9]+ +[0-9]+% +/) { split(substr($0, RSTART), a, " "); print a[1]; print substr($0, RSTART + RLENGTH) }')" || out=""
        free="${out%%$'\n'*}"; mount="${out#*$'\n'}"
        if [[ ! "$free" =~ ^[0-9]+$ ]]; then note="$note $dir free space not readable, skipped ($use);"; continue; fi
        if [[ "$use" == home ]]; then       # the home folder (settings, logs): only when it is on a drive of its own
            [[ "$seen" != *"|$mount|"* ]] || continue
            use="to run"
        fi
        seen="$seen$mount|"
        note="$note $mount $((free / 1024)) MB free ($use);"
        (( free < 1048576 )) || continue
        short=1
        [[ -n "$full" || "${D1_DRIVE_ANYWAY:-}" == *";$mount|$use;"* ]] ||
            full="Drive $mount is almost full: $((free / 1024)) MB free. Destiny needs at least 1 GB there $use. Free some space first, or press Play again to try anyway."
    done
    if [[ -z "$short" ]]; then say "$note -> ok"
    elif [[ -z "$full" ]]; then say "$note -> refused before; Play pressed again, starting anyway"
    else
        say "$note -> refused"
        printf 'd1-linux: %s\n' "$full" >&2
        exit 77
    fi
}

# The launchers ask for this first, before any step of a Play (one-time setup included): old run folders out, then the drive check.
cmd_pre_start() {
    local tool="$HERE/d1_ui_bridge.py"
    python3 -I "$tool" clean "$D1_DATA" || say "old session folders: the clean-up did not run"
    check_drives
}

# Patrol enemies: each public area runs its own ambient script (ps4/scripts/56578/ambient_*) in lab/script-runner, which needs nothing
# but Python, and a patrol's own host the beacons' terminals (patrol_*). No mission is in their table: missions play as without this.
PATROLS_COME="Patrols: their beacons and chests are read from your copy of the game while you play, only this first time. If a patrol has none yet, go to orbit and start it again a little later."
patrol_enemies() { # $1 = the run folder, $2 = the servers' folder
    local fix="$D1_SRC/ps4/fixtures/56578" runner="$D1_SRC/lab/script-runner" content="$D1_DATA/content-56578" w pkgs="" dirs=""
    local worlds=(patrol_deltas_com01 ambient_cosmo patrol_accel_com01 ambient_moon patrol_shat_com01 ambient_venus patrol_plains_com01 ambient_mars hiveship_patrols_1 ambient_hiveship plaguelands_patrol ambient_cosmo_plaguelands)
    [[ -f "$runner/tools/worldexport.py" ]] || { say "Patrol enemies: $runner is missing (update the checkout)"; return 1; }
    [[ -x "$2/d1-oracle" ]] || { say "Patrol enemies: $2/d1-oracle is missing (cd $D1_SRC/ps4/d1-server && cargo build --release)"; return 1; }
    [[ "$runner" != *[[:space:]]* ]] || { say "Patrol enemies: the path of $D1_SRC has a space, which the activity host cannot start the scripts from"; return 1; }
    for w in "$D1_GAME/packages" "${D1_UPDATE:-}/packages"; do [[ -d "$w" ]] && pkgs="$pkgs${pkgs:+:}$w"; done
    # Beside the game, a world at a time; the servers look for a world's files when it starts. Not one of this script's own jobs: its end
    # is not a server's. It ends with this script.
    ( python3 -I "$runner/tools/worldexport.py" --with $$ "$2/d1-oracle" "$ELF" "$content" "$pkgs" "${worlds[@]}" </dev/null >"$1/patrol-content.log" 2>&1 & )
    case "$(head -n 1 "$content/export.txt" 2>/dev/null)" in ""|"some of the worlds") say "$PATROLS_COME" ;; esac
    # With the mission scripts on, the enemies run in their script host; only the beacons need this content and its runner.
    if [[ "${D1_AH_SCRIPTS:-}" == 1 ]]; then export D1_AH_PUBLIC_AMBIENT=1 D1_AH_PUBLIC_PATROL_CONTENT="$content"; return 0; fi
    for w in "${worlds[@]}"; do dirs="$dirs${dirs:+:}$D1_SRC/ps4/scripts/56578/$w"; done
    echo "# no scripted mission (d1-linux.sh, D1_PATROL_ENEMIES)" >"$1/patrol-activities.txt"
    # D1_AH_PUBLIC_AMBIENT: the enemies, and the patrols of patrol-activities.txt with the beacons' missions
    export D1_AH_PUBLIC_AMBIENT=1 D1_AH_SCRIPTS=1 D1_AH_SCRIPTS_SIDECAR="python3 $runner/sidecar.py" D1_AH_SCRIPTS_ACTIVITIES="$1/patrol-activities.txt"
    export D1_AH_SCRIPTS_SLICE_LISTS="$1/patrol-activities.txt"   # else the missions' step lists, several files, are read as one
    export D1_AH_SCRIPTS_START_DELAY=10 D1_AH_SCRIPTS_INCIDENTS="$fix/incidents-56578.tsv" D1_AH_SCRIPTS_SLICE_STATES="$fix/scripts/slice-states.tsv"
    export D1_SCRIPTS_DIR="$dirs" D1_BUNDLES_DIR="$content" D1_SCRIPTS_KNOWN_ORDERS=1 D1_SCRIPTS_NEAREST_ORDERS=1
    # A patrol's own host has the beacons' terminals: a list for each public area, and which object a player used. As in full-game.env.
    export D1_AH_SCRIPTS_PUBLIC_START_LIST=1 D1_AH_SCRIPTS_RELIST_PUBLIC_SLICES=1 D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES=1
    export D1_AH_SCRIPTS_INTERACTABLE=1 D1_AH_SCRIPTS_LIST_RETRY=10
    # Its missions: the kills made in the public areas, who stands at a place to survey, and objectives with a counter and a waypoint.
    export D1_AH_SCRIPTS_PUBLIC_INCIDENTS=1 D1_AH_SCRIPTS_PLAYER_MONITOR=1
    export D1_AH_OBJECTIVE_INCOMING_MODE=2 D1_AH_OBJECTIVE_NO_PATH_HINT=1
    export D1_AH_SCRIPTS_CARRIERS=1   # the public areas' dropships bring their squads
}

cmd_run() {
    need D1_GAME; need D1_SRC; [[ -n "$SERVE" ]] || need D1_EMU
    check_drives
    [[ -n "$SERVE" ]] || ! native_wanted || native_prepare
    check_version
    local bin; bin="$(bin_dir)"
    [[ -n "$SERVE" ]] || resolve_emu
    for f in "$ELF" "$MANIFEST" "$PATCH"; do [[ -f "$f" ]] || die "missing $f: run d1-linux.sh prepare"; done
    voice_manifest
    for s in shadnet-server d1-responder d1-activity-host; do [[ -x "$bin/$s" ]] || die "missing $bin/$s: cd $D1_SRC/ps4/d1-server && cargo build --release"; done
    [[ -n "$SERVE" || -x "$EMU_EXE" ]] || die "no emulator at $EMU_EXE: build the emulator (linux/README.md)"
    has_cmd openssl || die "openssl is needed (a short-lived certificate for the sign-on names)"
    if [[ -n "$SERVE" ]]; then NET=contained; HOST_IP="$CONTAINED_HOST"; else choose_net || exit 1; fi   # only the relay server beside them talks to them
    [[ -n "$SERVE" || "$NET" != contained ]] || say "NOTE: This PC on the emulator's contained network is new on Linux; D1_LINUX_NET=lab (after net-up) is the older route."
    [[ -n "$SERVE" ]] || { check_net; rm -f "$TAKEOVER_DIR/moved"; }   # what an earlier session on Our servers left
    # Leftovers of an earlier run that ended without its cleanup (terminal closed): only the pids that run wrote down.
    stop_leftovers "$bin"
    local move=0
    if [[ -z "$SERVE" && "$NET" == contained ]] && emu_has D1_NET_MOVED_PORTS; then move=1; fi
    server_ports "$move"
    local busy="" a p who
    for a in "$HOST_IP" 127.0.0.1; do for p in "${PORT[@]}" "$PORT_8788"; do
        port_up "$a" "$p" || continue
        # the program's name where ss can see it (a program of the same user)
        who="$(ss -ltnpH "sport = :$p" 2>/dev/null | sed -n 's/.*users:(("\([^"]*\)",pid=\([0-9]*\).*/ (\1, pid \2)/p' | head -n 1)" || who=""
        busy="$busy $a:$p$who"
    done; done
    [[ -z "$busy" ]] || die "server ports already in use:$busy (another program holds them; nothing was stopped: close it, or the other run, and start again)"

    out="$D1_DATA/runs/$(date -u +%Y%m%d-%H%M%S)"
    if [[ -n "$SERVE" ]]; then out="$TAKEOVER_DIR/run"; rm -rf "$out"; fi   # not the newest run: that one is the game's
    mkdir -p "$out/uploads" "$out/character-transcripts"
    # A short-lived lab certificate for the sign-on names (the client does not pin it).
    cat > "$out/cert.cnf" <<EOF
[req]
distinguished_name=dn
x509_extensions=ext
prompt=no
[dn]
CN=signon.deadorbit.net
[ext]
subjectAltName=DNS:signon.deadorbit.net,DNS:signon.gravityshavings.net,DNS:www1.signon.deadorbit.net,DNS:www1.signon.gravityshavings.net
EOF
    openssl req -x509 -newkey rsa:2048 -nodes -days 2 -config "$out/cert.cnf" \
        -keyout "$out/tls.key" -out "$out/tls.crt" >/dev/null 2>&1 || die "certificate generation failed"

    # The canonical responder knobs (Start-D1ContainedBoot.ps1, tester mode, -LabIp). The addresses are the guest's view.
    export D1_REPO="$D1_SRC" D1_BUILDS="$D1_SRC/ps4/capture-rig/builds.json" D1_BUILD=later-56578
    export D1_ACCOUNT_SOID=0xD100000000000001 D1_CHARACTER_SOID=0xD100000000000101 D1_503_SOID=1
    export D1_CHARACTER_LIFECYCLE=1 D1_PUSH_CHARACTER=1 D1_PUSH_FAMILY=4,3 D1_PUSH_AT=echo D1_ACTIVITY_HOST=0
    export D1_IP="$LAB_IP" D1_BAP_IP="$LAB_IP" D1_CLIENT_IP="$LAB_IP" D1_MANIFEST_FILE="$MANIFEST" D1_EBOOT="$ELF"
    export D1_UPLOAD_DIR="$out/uploads" D1_CHARACTER_TRANSCRIPT_DIR="$out/character-transcripts"
    unset D1_PROFILE_FILE
    export D1_RESPONDER_LOG_TIME=1   # timestamps in the responder logs

    # The launch profile (d1-full-game.ps1's format), as Destiny.exe's Orbit session serves it, plus the
    # activity host's own knobs (Start-D1ContainedBoot.ps1 -ActivityHost). The profile's lines win.
    local want="${1:-orbit}" profile
    # run mission1 INDEX: a story mission, strike or raid from activities.tsv. It starts as Orbit does, with its own scripts and Guardian; what is for
    # an Orbit or Mission 1 session only (the Tower's characters, the patrols, the post-game screens) stays off.
    local session="$want" activity="${2:-}"
    [[ -z "$activity" ]] || { [[ "$want" == mission1 && "$activity" =~ ^[0-9]+$ ]] || die "an activity index goes only with: run mission1 INDEX"; want=pick; }
    profile="$(pick_profile "${want/#pick/orbit}")"
    mkdir -p "$D1_DATA/staging/sensor-cache"
    if [[ "$want" == orbit || -n "$activity" ]]; then
        if mission_scripts "$profile" "$out" "$D1_SRC/bin/linux/node/node" ${activity:+--activity "$activity"}; then profile="$out/this-pc.env"
        elif [[ -n "$activity" ]]; then die "This mission cannot start: see the line above."; fi
    fi
    [[ "$want" != mission1 ]] || say "Mission scripts: off for this session. Mission 1 and the Tower play without them: start Orbit for the other missions."
    read_profile "$profile" "$out/profile" "$bin" "$out"
    ACTIVITY="$(awk -F= '$1=="ACTIVITY"{print substr($0, index($0,"=")+1)}' "$out/profile/launch.env")"
    export D1_ACTIVITY_HOST=1 D1_AH_HOST_TOKEN=0xD1A0000000000001 D1_AH_HOST_TEXT=d1ah-d1a0000000000001 D1_AH_PORT=4110
    [[ -n "$ACTIVITY" ]] && export D1_AH_ACTIVITY="$ACTIVITY"
    cat "$out/profile/sidecar.env" >> "$out/profile/server.env"   # the activity host hands its environment on to the script host
    local kv k v
    while IFS= read -r kv; do
        [[ -n "$kv" ]] || continue; k="${kv%%=*}"; v="${kv#*=}"
        if [[ -z "$v" ]]; then unset "$k"; else export "$k=$v"; fi
    done < "$out/profile/server.env"
    # Equipping a subclass (item manager) rebuilds the peer card's abilities with item_manager/talent_node.py; without these the
    # server logs "subclass abilities not rebuilt (D1_TALENT_NODE_TOOL is unset)" and the old subclass's abilities stay. These are not
    # conditional: Windows This PC sets the same for every run (D1_TALENT_NODE_TOOL: tools/launcher/session-base.env:20,
    # D1_ORACLE: tools/launcher/Start-D1Session.ps1:536; macOS mission1.env:51). Fedora has no plain `python`, and the helper reads the
    # game's packages and the oracle like the item manager does, so D1_PYTHON and D1_PKGDIR are the Linux ways of the same setup.
    if [[ -z "${D1_TALENT_NODE_TOOL:-}" && -f "$D1_SRC/tools/item_manager/talent_node.py" ]]; then
        export D1_TALENT_NODE_TOOL="$D1_SRC/tools/item_manager/talent_node.py"
    fi
    export D1_PYTHON="${D1_PYTHON:-python3}"
    [[ -z "${D1_ORACLE:-}" ]] && export D1_ORACLE="$(bin_dir)/d1-oracle"
    if [[ -z "${D1_PKGDIR:-}" ]]; then
        D1_PKGDIR="$(package_dirs)"; [[ -z "$D1_PKGDIR" ]] || export D1_PKGDIR
    fi
    # The game's own character creation at sign-in (see the header), always: after the profile, so the profile's lines cannot turn it off
    export D1_CREATE_IF_NEW=1
    # Settings "Never kick for inactivity" and "Year 1 gear can reach your Light", as Start-D1Session.ps1 (This PC only)
    if [[ -z "${SERVE:-}" && "${D1_LAUNCHER_NO_IDLE_KICK:-0}" != 0 ]]; then export D1_INACTIVITY_MS=2147483647 D1_SOCIAL_INACTIVITY_MS=2147483647; fi
    if [[ -z "${SERVE:-}" && "${D1_LAUNCHER_ASCEND_TO_LIGHT:-0}" != 0 ]]; then export D1_ASCEND_TO_LIGHT=1; fi
    [[ -n "$SERVE" || -n "${D1_STORE_DIR:-}" ]] || test_guardian
    # The Mission 1 session has no player store (the ready-made tutorial Guardian is served from files); creation needs the store, so
    # that session gets the same store knobs as the Orbit session (ps4/profiles/full-game.env). Its tutorial files seed the store's
    # first sign-on, then the created look and the class's starting kit are applied over them.
    if [[ "$want" == mission1 ]]; then
        export D1_STORE=1 D1_REWARDS=1 D1_CREATION_FLAGS=content D1_STORE_CONTROL="$out/store-control.txt" D1_CHARACTER_USER_DATA=1 D1_QUEST_STARTER=1 D1_QUEST_VALUES=1 D1_BOUNTY_COUNTS=1 D1_STORY_FRONTIER=1 D1_PROFILE_UNLOCKS=1
        [[ -f "$D1_SRC/ps4/fixtures/56578/characters/starting-kit-retail.tsv" ]] && export D1_STARTING_KIT="$D1_SRC/ps4/fixtures/56578/characters/starting-kit-retail.tsv"
    fi
    # Settings "Tower characters" (on unless D1_LAUNCHER_TOWER_NPCS=0): the characters of all three Tower areas in an Orbit or Mission 1 session, as the
    # Windows launcher does (tools/launcher/Start-D1Session.ps1). A copy of the mission folder gets a list made by d1-tower-npcs.py and
    # the session's world table names that list for the two Tower rows. A failure costs the extra characters, never the session.
    if [[ ( "$want" == orbit || "$want" == mission1 ) && "${D1_LAUNCHER_TOWER_NPCS:-1}" != 0 ]]; then
        tower_npcs "$out" "$want" || say "Tower characters: not set up (the Tower keeps only its first area's characters)"
    fi
    if [[ "$want" == orbit && "${D1_PATROL_ENEMIES:-1}" != 0 ]]; then
        patrol_enemies "$out" "$bin" || say "Patrol enemies: off for this session"
    fi
    [[ "$FRIENDS" != host ]] || friends_env "$out"
    env | grep -E '^D1_' | sort > "$out/server-environment.txt"

    install_traps

    # Every server listens on the host side of the network: HOST_IP (the lab address, or the contained 127.77.0.2),
    # with the game's ports 80 and 443 at p80/p443 (moved up by the offset in the contained network: no root).
    local mp=() web=()
    if [[ "$FRIENDS" == host ]]; then mp=(--identity-mode per-client --push-bind 127.0.0.1:31316); web=(--npid together-host --webapi-bind "127.0.0.1:${PORT[31315]}"); fi
    "$bin/shadnet-server" --bind "127.0.0.1:${PORT[31313]}" "${mp[@]}" </dev/null >"$out/shadnet.log" 2>"$out/shadnet.err.log" & pids+=($!)
    "$bin/d1-responder" --bind "$HOST_IP" --http-ports "${PORT[80]},${PORT[8080]},${PORT[31315]},$PORT_8788" --tls-ports "${PORT[443]},${PORT[32556]}" --bap-port "${PORT[3075]}" "${web[@]}" \
        --cert "$out/tls.crt" --key "$out/tls.key" </dev/null >"$out/responder.log" 2>"$out/responder.err.log" & pids+=($!)
    # The loopback responder: the emulator's own WebAPI and anything the game still sends to 127.0.0.1. With friends the one responder answers there too.
    if [[ "$FRIENDS" != host ]]; then ( unset D1_STORE D1_STORE_DIR D1_STORE_PLAYER D1_STORE_CONTROL D1_MP D1_REWARDS D1_AH_PUBLIC_INSTANCES_FILE
      exec "$bin/d1-responder" --bind 127.0.0.1 --http-ports "${PORT[80]},${PORT[8080]},${PORT[31315]},$PORT_8788" --tls-ports "${PORT[443]},${PORT[32556]}" --bap-port "${PORT[3075]}" \
        --cert "$out/tls.crt" --key "$out/tls.key" </dev/null >"$out/responder-loopback.log" 2>"$out/responder-loopback.err.log" ) & pids+=($!); fi
    local ah_args=(serve --bind "$HOST_IP:${PORT[4110]}"); [[ -n "$ACTIVITY" ]] && ah_args+=(--activity "$ACTIVITY")
    "$bin/d1-activity-host" "${ah_args[@]}" </dev/null >"$out/activity-host.log" 2>"$out/activity-host.err.log" & pids+=($!)
    local ah_pid=$!
    write_pidfile
    say "waiting for the servers and the activity host (up to 30 minutes: a mission schedule is encoded first; a progress line every 10 s)..."
    local ok=0 t=0 seen="" x
    while (( t < 1800 )); do
        if port_up "$HOST_IP" "${PORT[443]}" && port_up "$HOST_IP" "${PORT[80]}" && port_up 127.0.0.1 "${PORT[31313]}" &&
           port_up 127.0.0.1 "${PORT[31315]}" && port_up "$HOST_IP" "${PORT[4110]}"; then ok=1; break; fi
        for p in "${pids[@]}"; do kill -0 "$p" 2>/dev/null || die "a server exited early; see $out/*.err.log"; done
        if [[ -z "$seen" && "$(cat "$out/responder.log" 2>/dev/null)" == *"listening https://$HOST_IP:${PORT[443]}"* ]]; then seen=$t; fi
        if [[ -n "$seen" ]] && (( t - seen >= 15 )) && ! port_up "$HOST_IP" "${PORT[443]}"; then
            diagnose "$out"
            die "the responder says it listens on $HOST_IP:${PORT[443]} (since ${seen}s) but connections fail; send the diagnostics above"
        fi
        (( t < 60 ? t % 10 == 0 : t % 60 == 0 )) && say "  ${t}s: $HOST_IP:${PORT[443]} $(port_up "$HOST_IP" "${PORT[443]}" && echo up || echo down); activity host :${PORT[4110]} $(port_up "$HOST_IP" "${PORT[4110]}" && echo up || echo "down (a cold host builds its codecs first)")"
        sleep 1; t=$((t + 1))
    done
    if [[ $ok != 1 ]]; then
        diagnose "$out"
        die "servers not reachable after ${t}s; send the lines above and: tail -n 20 \"$out/responder.log\""
    fi
    say "servers up after ${t}s."
    # A Guardian Rises' post-game screens in an Orbit session, as on Our servers. It ends with the activity host.
    if [[ "$want" == orbit ]]; then
        python3 -I "$D1_SRC/tools/ps4_setup/d1-postgame-watch.py" "$out" "$out" "$D1_SRC/ps4/fixtures/56578" "$ah_pid" \
            </dev/null >>"$out/postgame-watch.err.log" 2>&1 & pids+=($!)
        write_pidfile
    fi
    # The game gets the CPU first when the activity host or the responders are busy at the same time.
    for p in "${pids[@]}"; do renice -n 10 -p "$p" >/dev/null 2>&1 || true; done
    if [[ -n "$SERVE" ]]; then serve_ready; return; fi
    if [[ "$FRIENDS" == host ]]; then
        friends_open "$out"
        D1_LAUNCHER_RELAY_URL=ws://127.0.0.1:47710/relay/v1 cmd_hosted together
        return
    fi
    say "servers up (shadNet, responders, activity host for ${ACTIVITY:-its default}; network: $NET). Starting the game; press X at the title."
    local THIS_PC=1
    start_emulator "$out" "$out/profile/emulator.env"
    if [[ "$NET" == contained ]]; then confirm_contained "$out"; fi
    watch_progress "$out/emulator.log"
    wait "$EMU_PID" || true
}

# -- hosted: d1-relay stands in for the servers ------------------------------------------------------
# The relay's address, from the environment (D1_LAUNCHER_RELAY_URL) or launcher.env's D1_RELAY_URL (last line wins; blanks and a
# BOM tolerated). Printed, logged or written nowhere by this script.
read_relay_url() {
    local u="${D1_LAUNCHER_RELAY_URL:-}" f
    # The config folder first, then the release root (the tester folder), then the folder above this script.
    for f in "$CONF_DIR/launcher.env" "${D1_SRC:-/nonexistent}/launcher.env" "$HERE/../launcher.env"; do
        [[ -z "$u" && -f "$f" ]] || continue
        u="$(sed 's/^\xEF\xBB\xBF//; s/\r$//' "$f" |
             awk -F= '{k=$1; gsub(/^[ \t]+|[ \t]+$/, "", k)} k=="D1_RELAY_URL"{v=substr($0, index($0,"=")+1); gsub(/^[ \t]+|[ \t]+$/, "", v)} END{print v}')"
    done
    printf '%s' "$u"
}

# The address from the project's API with this PC's secret (the Windows launcher does the same: tools/launcher/src/hosted_win.cpp). The key
# goes in a header file (mode 600), never on a command line. The address is printed nowhere; only d1-relay's command line carries it.
RELAY_API="${D1_RELAY_API:-https://d1reimagined.com/api/tester/relay}"
fetch_relay_url() { # $1 = the key file
    local hdr body code msg url
    has_cmd curl || die "curl is needed to ask the project's API for the relay address"
    hdr="$(mktemp)"; body="$(mktemp)"; chmod 600 "$hdr" "$body"
    printf 'Authorization: Bearer %s\n' "$(tr -d '[:space:]' < "$1")" > "$hdr"
    code="$(curl -sS --max-time 20 -H "@$hdr" -o "$body" -w '%{http_code}' "$RELAY_API" 2>/dev/null || echo 000)"
    rm -f "$hdr"
    case "$code" in
        200) url="$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1])).get("relay_url",""))' "$body" 2>/dev/null || true)"
             rm -f "$body"
             [[ "$url" == wss://* && ${#url} -le 512 && "$url" != *[[:space:]\"\']* ]] || die "the project's API answered, but not with a usable relay address"
             printf '%s' "$url" ;;
        401|403|429|503)
             msg="$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1])).get("message",""))' "$body" 2>/dev/null || true)"
             rm -f "$body"
             die "the relay lookup said HTTP $code${msg:+: $msg}" ;;
        *)   rm -f "$body"; die "the relay lookup failed (HTTP $code): is the network up?" ;;
    esac
}

# The item manager on our servers: the relay client (--items-port N) listens on 127.0.0.1:N once the server offers items, and prints one line
# after `ready`: "d1-relay: items port=N", "d1-relay: items not offered" or "d1-relay: items cannot bind". relay-items.txt in the run folder
# says it as exactly N, none or cannot-bind (the launcher reads it), and is rewritten only when it changes (a reconnect can change it).
# Prints what it says now ("" when the relay has said nothing yet).
relay_items_now() { # $1 = the run folder
    local l
    l="$(cat "$1/relay.log" "$1/relay.err.log" 2>/dev/null | grep -E '^d1-relay: items (port=[0-9]+|not offered|cannot bind)[[:space:]]*$' | tail -n 1 || true)"
    case "$l" in
        *"port="*) l="${l#*port=}"; printf '%s' "${l//[[:space:]]/}" ;;
        *"cannot bind"*) printf 'cannot-bind' ;;
        *"not offered"*) printf 'none' ;;
    esac
}
relay_items_sync() { # $1 = the run folder
    local v old=""; v="$(relay_items_now "$1")"
    [[ -n "$v" ]] || return 0
    [[ -f "$1/relay-items.txt" ]] && old="$(head -n 1 "$1/relay-items.txt" 2>/dev/null || true)"
    [[ "$old" == "$v" ]] || printf '%s\n' "$v" > "$1/relay-items.txt"
}

# Play together: the relay says which address and Guardian name this tester has in the shared set, in one line before `ready`:
# "d1-relay: peer address=10.78.0.<1-32> player=<NAME>". Prints "ADDRESS NAME", or nothing when the line is missing or not that shape
# (an older relay says none; the address and the name are never taken from anything looser).
relay_peer_now() { # $1 = the run folder
    local l
    l="$(cat "$1/relay.log" "$1/relay.err.log" 2>/dev/null | grep -E '^d1-relay: peer address=' | head -n 1 || true)"
    l="${l%$'\r'}"; l="${l%"${l##*[![:space:]]}"}"
    [[ "$l" =~ ^d1-relay:\ peer\ address=(10\.78\.0\.([1-9]|[12][0-9]|3[0-2]))\ player=([A-Za-z0-9_-]{1,16})$ ]] || return 0
    printf '%s %s\n' "${BASH_REMATCH[1]}" "${BASH_REMATCH[3]}"
}
TOGETHER_UNSUPPORTED="Our servers can't do Play together yet. Try again later."

# Settings "Run without the emulator (experimental)" (D1_LAUNCHER_NATIVE=1), as on Windows: d1native (the native/ folder of the source) stands in for
# the emulator, on the project's servers and on This PC alike. native/d1native-emu.sh takes the emulator's command line
# and runs d1native. The Linux release zip brings it ready-built (native/d1native; native/d1native.release names the source commit). A source
# checkout builds it here when it is not built yet or its sources changed (make decides), so the first start takes a while.
# A native start always takes the 60 Hz client patch (it carries the unsigned-manifest flag Our servers need, and d1native sets the rate on it).
# d1native has no contained network on Linux: the lab network (net-up) is used (choose_net).
# The separate native launcher (native/Play-Native.sh) runs a copy of this script with its own d1native-emu.sh as D1_EMU_BIN and the same
# linux.env: that start is a native one already and native_wanted leaves it alone.
is_native_emu() { [[ "${D1_EMU_BIN:-}" == */d1native-emu.sh ]]; }
native_files() { [[ -f "$D1_SRC/native/Makefile" && -x "$D1_SRC/native/d1native-emu.sh" ]]; }
native_wanted() { [[ "${D1_LAUNCHER_NATIVE:-}" == 1 ]] && ! is_native_emu; }
# The release's own ready-built d1native: the commit in its marker is the one RELEASE.txt names. A source checkout has neither.
native_ready() {
    local m="$D1_SRC/native/d1native.release" c
    [[ -f "$m" && -f "$D1_SRC/native/d1native" && -f "$D1_SRC/RELEASE.txt" ]] || return 1
    c="$(sed -n 's/^Source commit ([^)]*): *\([0-9a-f]\{7,40\}\).*/\1/p' "$D1_SRC/RELEASE.txt" | head -n 1)"
    [[ -n "$c" && "$(head -n 1 "$m")" == "$c" ]]
}

# d1native opens SDL3, Vulkan and OpenSSL itself (dlopen, the names in native/src), so ldd cannot see them: the loader is asked for each.
can_load() { # true when the loader finds one of these names
    local so said
    for so in "$@"; do said="$(LD_PRELOAD="$so" cat /dev/null 2>&1)" && [[ "$said" != *"cannot be preloaded"* ]] && return 0; done
    return 1
}
native_libs() { # stops the start, before any server, when one of them is missing
    local miss=""
    can_load libSDL3.so.0 libSDL3.so || miss+=$'\n  libSDL3.so.0: SDL3 (Fedora: SDL3, Arch: sdl3, Debian and Ubuntu 25.04 on: libsdl3-0; Ubuntu 22.04 and 24.04 have no package)'
    can_load libvulkan.so.1 libvulkan.so || miss+=$'\n  libvulkan.so.1: the Vulkan loader (Fedora: vulkan-loader, Arch: vulkan-icd-loader, Debian and Ubuntu: libvulkan1)'
    can_load libssl.so.3 libssl.so || miss+=$'\n  libssl.so.3: OpenSSL 3 (Fedora: openssl-libs, Arch: openssl, Debian and Ubuntu: libssl3)'
    [[ -z "$miss" ]] || die "Run without the emulator: d1native needs libraries this system does not have:$miss
Install them, or turn it off in Settings to play with the emulator."
}

# make in its own process group, so that a stop (the launcher's Stop, Ctrl-C) ends the compilers too: install_traps comes later in the start.
# The lock is held by make as well: a build that outlived its script (kill -9) still keeps a second one out of the folder.
native_build() { # $1 = the native folder, $2 = the log
    local pid="" rc=0 lock=""
    if has_cmd flock; then
        exec {lock}>"$D1_DATA/d1native-build.lock"
        flock -n "$lock" || die "Run without the emulator: an earlier build of d1native is still running. Wait a minute and press Play again."
    fi
    trap 'native_build_stop "$pid" 130' INT
    trap 'native_build_stop "$pid" 143' TERM
    trap 'native_build_stop "$pid" 129' HUP
    set -m
    make -C "$1" -j"$(nproc 2>/dev/null || echo 2)" d1native </dev/null >"$2" 2>&1 & pid=$!
    set +m
    wait "$pid" || rc=$?
    trap - INT TERM HUP
    [[ -z "$lock" ]] || exec {lock}>&-
    return "$rc"
}
native_build_stop() { # $1 = make's process group, $2 = the exit code
    trap - INT TERM HUP
    say "stopping the d1native build"
    if [[ -n "$1" ]]; then kill -TERM -- "-$1" 2>/dev/null || true; wait "$1" 2>/dev/null || true; fi
    exit "$2"
}

native_prepare() { # sets D1_EMU_BIN and D1_FPS60 for this start; without native files the emulator is used; stops when the build fails
    local nd="$D1_SRC/native" c miss=()
    if ! native_files; then     # a release zip on the same linux.env: Settings does not show the switch there, so it must not stop Play
        say "Run without the emulator: not used, this install has no native files ($nd); Play uses the emulator"
        return 0
    fi
    native_libs
    for c in gcc make python3; do has_cmd "$c" || miss+=("$c"); done
    if native_ready; then       # never make: this system may have no compiler or C headers (SteamOS, Bazzite)
        local lost; lost="$(ldd "$nd/d1native" 2>&1 | grep 'not found' || true)"
        [[ -z "$lost" ]] || die "Run without the emulator: the ready-built d1native cannot start on this system, something it needs is missing:
$lost
Turn it off in Settings to play with the emulator."
        say "d1native: using the one this release brings ready-built"
    elif (( ${#miss[@]} )); then
        [[ -x "$nd/d1native" ]] ||
            die "Run without the emulator: building d1native needs ${miss[*]}. Fedora: sudo dnf install gcc make python3 SDL3 openssl fontconfig vulkan-loader-devel"
        say "NOTE: d1native could not be checked or rebuilt (missing: ${miss[*]}): starting the one built $(date -r "$nd/d1native" '+%Y-%m-%d %H:%M' 2>/dev/null || echo earlier), which may be older than this source"
    else
        say "d1native: checking the build (the first time can take a minute)..."
        local log="$D1_DATA/d1native-build.log"; mkdir -p "$D1_DATA"
        if ! native_build "$nd" "$log"; then
            tail -n 15 "$log" >&2
            die "Run without the emulator: building d1native failed (the whole output is in $log). A missing header like ctype.h means this system has no C headers (SteamOS, Bazzite): the Linux release zip brings d1native ready-built. A missing vulkan/vulkan.h means a -devel package (Fedora: vulkan-loader-devel). Or turn off Run without the emulator in Settings to play with the emulator."
        fi
    fi
    [[ -x "$nd/d1native" ]] || die "Run without the emulator: d1native is not built in $nd"
    D1_EMU_BIN="$nd/d1native-emu.sh"; D1_FPS60=1; native_start=1
    say "d1native stands in for the emulator (Settings: Run without the emulator)"
}

cmd_hosted() { # $1 = orbit | mission1 | tower | together, $2 = an activity index (mission1 only)
    set +x
    need D1_GAME; need D1_SRC; need D1_EMU
    check_drives
    local session="${1:-orbit}" activity="${2:-}" bin; bin="$(bin_dir)"
    ! native_wanted || native_prepare
    resolve_emu
    check_version
    # tower: on our servers the Tower is Mission 1's own start; the hosted set plays it and goes on to the Tower. Start-D1Session.ps1
    # (hostedTower, relay session = -Session) gives the relay --session tower and the same session-base.env emulator profile.
    # together: what the launcher's Play starts, an Orbit session in the shared server set (the relay's --session together; the same emulator profile).
    case "$session" in orbit|mission1|tower|together) ;; *) die "hosted plays orbit, mission1, tower or together" ;; esac
    if [[ -n "$activity" ]]; then
        [[ "$session" == mission1 && "$activity" =~ ^[0-9]+$ ]] && (( activity >= 1 && activity <= 65535 )) ||
            die "an activity index (1-65535, tools/launcher/activities.tsv) goes only with: hosted mission1 INDEX"
    fi
    [[ -f "$PATCH" ]] || die "missing $PATCH: run d1-linux.sh prepare hosted"
    [[ -x "$bin/d1-relay" ]] || die "missing $bin/d1-relay: cd $D1_SRC/ps4/d1-server && cargo build --release"
    [[ -x "$EMU_EXE" ]] || die "no emulator at $EMU_EXE: build the emulator (linux/README.md)"

    # The secret is only checked for being there: it is never printed, logged or copied; the relay gets the file's path.
    local keyfile="" f key1
    if [[ -n "$FRIENDS" ]]; then keyfile="$FRIENDS_DIR/key.txt"; fi   # d1-link's (host: there already)
    if [[ "$FRIENDS" == join ]]; then out="$D1_DATA/runs/$(date -u +%Y%m%d-%H%M%S)-link"; mkdir -p "$out"; install_traps; start_link "$out" join --port 47711; fi
    [[ -n "$keyfile" ]] || for f in "$CONF_DIR/tester-key.txt" "$CONF_DIR/tester-key"; do [[ -f "$f" ]] && { keyfile="$f"; break; }; done
    [[ -n "$keyfile" ]] || keyfile="$CONF_DIR/tester-key.txt"
    f="$HERE/d1_identity.py"; [[ -f "$f" ]] || f="$HERE/../linux/d1_identity.py"
    python3 -I "$f" "$keyfile" || die "no Guardian on this PC yet"   # none saved: it gets one of its own
    IFS= read -r key1 < "$keyfile" || true
    [[ -n "${key1//[[:space:]]/}" ]] || die "the sign-in file is empty: $keyfile"
    unset key1
    [[ "$(stat -c %a "$keyfile" 2>/dev/null)" =~ ^[0-7]00$ ]] || say "NOTE: $keyfile can be read by other users: chmod 600 it"
    local _d1_relay_url; _d1_relay_url="$(read_relay_url)"
    local ask=""   # the relay client asks there again when the address is dead; never for an address set by hand
    if [[ -z "$_d1_relay_url" ]]; then _d1_relay_url="$(fetch_relay_url "$keyfile")"; ask="$RELAY_API"; fi
    [[ -n "$_d1_relay_url" ]] || die "no relay address: add D1_RELAY_URL=... to $CONF_DIR/launcher.env, or set D1_LAUNCHER_RELAY_URL for one run"
    # Nothing else may carry the address, the key or an ambient D1_SERVERS/D1_RELAY_* setting on to the emulator.
    unset D1_LAUNCHER_RELAY_URL D1_RELAY_URL D1_RELAY_KEY D1_SERVERS D1_NET_SELF
    local v; for v in $(compgen -e | grep '^D1_RELAY_' || true); do unset "$v"; done

    # The install id: one lowercase UUIDv4 line, made once and kept. The release: RELEASE.txt's first line, when there is one.
    local idfile="$CONF_DIR/install-id" id="" release="" rel
    [[ -f "$idfile" ]] && IFS= read -r id < "$idfile" || true
    if ! [[ "$id" =~ ^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$ ]]; then
        id="$(cat /proc/sys/kernel/random/uuid)"
        mkdir -p "$CONF_DIR"; printf '%s\n' "$id" > "$idfile"
    fi
    for rel in "$D1_SRC/RELEASE.txt" "$HERE/../RELEASE.txt"; do
        if [[ -f "$rel" ]]; then release="$(head -n 1 "$rel" | sed -n 's/.*tester release \([^[:space:]]*\).*/\1/p')"; break; fi
    done

    choose_net hosted || exit 1
    # With the lab network the relay listens on the lab address (its default), as the Windows boot does without a contained emulator.
    check_net
    if pgrep -x shadps4 >/dev/null || { [[ "$FRIENDS" != host ]] && pgrep -x d1-relay >/dev/null; }; then
        die "a game or relay is already running (close the game window and wait a few seconds)"
    fi

    out="$D1_DATA/runs/$(date -u +%Y%m%d-%H%M%S)-hosted"; mkdir -p "$out"
    mkdir -p "$D1_DATA/staging"
    python3 -I "$MACOS/d1-profile.py" "$D1_SRC/tools/launcher/session-base.env" "$out/profile" REPO="$D1_SRC" \
        FIXTURES="$D1_SRC/ps4/fixtures/56578" PROFILES="$D1_SRC/ps4/profiles" RUN="$out" BIN="$bin" STAGING="$D1_DATA/staging" \
        ROOT="$D1_DATA" TOOLS="$D1_DATA/tools" WORKSPACE="$D1_DATA" || die "the profile could not be read"
    install_traps

    local _d1_relay_args=(client --url "$_d1_relay_url" --key-file "$keyfile" --install-id "$id" --release "$release" --session "$session")
    if [[ "$NET" == contained ]]; then _d1_relay_args+=(--lab-addr "$CONTAINED_HOST" --loop-ports 31313,31315); fi
    if (( OFFSET > 0 )); then _d1_relay_args+=(--low-port-offset "$OFFSET"); fi
    [[ -z "$activity" ]] || _d1_relay_args+=(--activity "$activity")
    # A port another program holds: the relay opens a free one instead, for an emulator that can be told.
    if [[ "$NET" == contained ]] && emu_has D1_NET_MOVED_PORTS; then _d1_relay_args+=(--move-taken-ports); fi
    # The launcher's port for the item manager on our servers (D1_LAUNCHER_ITEMS_PORT); an old answer in this folder is never this relay's.
    local items_port="${D1_LAUNCHER_ITEMS_PORT:-}"
    [[ "$items_port" =~ ^[0-9]{4,5}$ ]] && (( items_port >= 1024 && items_port <= 65535 )) || items_port=""
    unset D1_LAUNCHER_ITEMS_PORT D1_ITEMS_URL
    rm -f "$out/relay-items.txt"
    [[ -z "$items_port" ]] || _d1_relay_args+=(--items-port "$items_port")
    # The Discord status of a hosted session: the relay writes it into the file the emulator reads. Written with the Settings switch off too: the Crucible bots read it, and the game then tells Discord nothing (D1_DISCORD=0).
    local statusfile; statusfile="$(sed -n 's/^D1_DISCORD_STATUS_FILE=//p' "$out/profile/emulator.env" | tail -n 1)"
    # The address is on d1-relay's own command line and nowhere else.
    # The Settings switch "Connect straight to other players" (D1_LAUNCHER_DIRECT, on unless 0).
    local direct=1; [[ "${D1_LAUNCHER_DIRECT:-}" != 0 ]] || direct=0
    local TAKEOVER=(); [[ "$session" != together || -n "$FRIENDS" ]] || { takeover_env; rm -f "$TAKEOVER_DIR/moved"; export D1_TAKEOVER_DIR="$TAKEOVER_DIR"; }   # the native game reads it too
    env "${TAKEOVER[@]}" D1_LAUNCHER_RELAY_API="$ask" D1_DISCORD_STATUS_FILE="$statusfile" D1_DIRECT="$direct" "$bin/d1-relay" "${_d1_relay_args[@]}" </dev/null >"$out/relay.log" 2>"$out/relay.err.log" & local relay=$!; pids+=("$relay")
    unset _d1_relay_url _d1_relay_args
    say "connecting to our servers (the first start of a session can take a few minutes)..."
    local t=0 line="" bad="" waiting=""
    while (( t < 300 )); do
        line="$(grep -hE '^d1-relay: ready session=\S+ slot=[0-9]+[[:space:]]*$' "$out/relay.log" "$out/relay.err.log" 2>/dev/null | head -n 1 || true)"
        [[ -z "$line" ]] || break
        bad="$(grep -hE '^d1-relay: (refused: |cannot bind )' "$out/relay.log" "$out/relay.err.log" 2>/dev/null | head -n 1 || true)"
        if [[ -z "$bad" ]] && ! kill -0 "$relay" 2>/dev/null; then
            bad="d1-relay exited before it was ready"
        fi
        if [[ -n "$bad" ]]; then
            case "$bad" in
                *"refused: unknown session"*) [[ "$session" != together ]] || die "$TOGETHER_UNSUPPORTED"; die "Hosted servers: $bad" ;;
                *"refused: server full"*) say "Hosted servers: $bad"; say "The servers are full or being updated: wait a while and start again."; exit 75 ;;
                *"refused: unknown key"*) say "Hosted servers: $bad"; say "Our servers do not know the Guardian on this PC. Press Play in the launcher: it asks whether to sign in or to start new."; exit 76 ;;   # as Start-D1ContainedBoot.ps1:108
                *"cannot bind"*) die "Hosted servers: $bad (a port below 1024 needs: d1-linux.sh net-up ports; or a build with the contained network)" ;;
                *) die "Hosted servers: $bad (the relay's own lines are in $out/relay.log and relay.err.log; they may name our servers, so do not post them as they are)" ;;
            esac
        fi
        # Our servers don't answer: d1-relay goes on trying, and looks for a player's PC. No time limit while that is so, and one line about it.
        if grep -qx 'd1-relay: waiting' "$out/relay.log" 2>/dev/null; then
            [[ -n "$waiting" ]] || say "Our servers don't answer. You get in by yourself as soon as they, or another player's PC, can take you."
            waiting=1; t=0
        fi
        sleep 1; t=$((t + 1))
    done
    [[ -n "$line" ]] || die "Hosted servers: d1-relay was not ready after ${t}s"
    if [[ "$session" == together ]]; then
        # The relay named this tester's address and Guardian name in the shared set before `ready`; none (an older relay) stops the start.
        local peer; peer="$(relay_peer_now "$out")"
        [[ -n "$peer" ]] || die "$TOGETHER_UNSUPPORTED"
        export D1_NET_SELF="${peer%% *}" D1_PLAYER_NAME="${peer#* }"    # the game's address there; the name it signs in as (set_npid)
    fi
    take_moved_ports "$out"
    say "relay ready (${line#d1-relay: ready }; network: $NET). Starting the game; press X at the title."
    if [[ -n "$items_port" ]]; then
        # The items line follows `ready` at once; none within 2 s (an older relay client prints no line) means none.
        local i=0 got=""
        while (( i < 20 )); do got="$(relay_items_now "$out")"; [[ -z "$got" ]] || break; sleep 0.1; i=$((i + 1)); done
        if [[ -z "$got" ]]; then printf 'none\n' > "$out/relay-items.txt"; else relay_items_sync "$out"; fi
        # The game's F10 "Open TIM" gets its address only when the relay is listening on the chosen port by now.
        [[ "$got" == "$items_port" ]] && export D1_ITEMS_URL="http://127.0.0.1:$items_port"
        # A reconnect to a server that stopped offering items turns the answer into none.
        ( while kill -0 "$relay" 2>/dev/null; do sleep 5; relay_items_sync "$out"; done ) & pids+=($!)
    fi
    start_emulator "$out" "$out/profile/emulator.env"
    if [[ "$NET" == contained ]]; then confirm_contained "$out"; fi
    watch_progress "$out/emulator.log"
    wait "$EMU_PID" || true
}

cmd_perfcheck() {
    local pid run rep
    has_cmd perf || die "perfcheck needs perf (Fedora: sudo dnf install perf; Ubuntu: sudo apt install linux-tools-generic)"
    pid="$(pgrep -x shadps4 | head -n 1)" || die "the game is not running: start it with run or hosted, get into the game, then run perfcheck from a second terminal"
    run="$(ls -dt "$D1_DATA"/runs/*/ 2>/dev/null | head -n 1)"; run="${run%/}"
    [[ -n "$run" ]] || die "no run folder under $D1_DATA/runs"
    rep="$run/perfcheck-$(date +%H%M%S).txt"
    say "measuring for about 15 s; keep playing (move around) while it runs..."
    { set +e +o pipefail
        echo "# GPU / driver lines from the log"
        grep -iE "Vulkan (instance|device|api)|GPU|driver" "$run/emulator.log" | head -n 6 | cut -c1-200
        echo "# busiest processes (%CPU: 100 = one core)"
        ps -A -o pid,%cpu,rss,comm --sort=-%cpu | head -n 10
        echo "# shadps4 threads above 3% of a core"
        ps -L -o tid,%cpu,comm -p "$pid" | awk 'NR==1{print; next} $2+0>=3'
        echo "# where shadps4's time goes (perf, 10 s; heaviest first)"
        if perf record -o "$run/perf.data" -F 99 -g -p "$pid" -- sleep 10 >/dev/null 2>&1; then
            perf report -i "$run/perf.data" --stdio --no-children --sort symbol 2>/dev/null | grep -v '^#' | grep -v '^$' | head -n 30
        else
            echo "perf could not attach (the kernel may need: sudo sysctl kernel.perf_event_paranoid=1)"
        fi
    } 2>&1 | tee "$rep"
    say "saved: $rep"
}

# What tools/item_manager/item_manager.py needs to find this script's runs and the game's data (the launcher's Items button reads it;
# by hand: env $(d1-linux.sh items-env) python3 tools/item_manager/item_manager.py). Only KEY=VALUE lines, nothing secret.
cmd_items_env() {
    need D1_SRC
    printf 'D1_STAGING=%s\nD1_ORACLE=%s\nD1_EBOOT=%s\n' "$D1_DATA/runs" "$(bin_dir)/d1-oracle" "$ELF"
    [[ -z "${D1_GAME:-}" ]] || printf 'D1_GAME=%s\n' "$D1_GAME"
    # The oracle refuses to start without its build registry, and the item manager's talent-grid helper (a subclass's abilities, a weapon's
    # perks) runs it: without these a subclass it gives has no talent grid ("the item has no talent grid"), so its abilities cannot follow.
    printf 'D1_REPO=%s\nD1_BUILDS=%s\nD1_BUILD=later-56578\n' "$D1_SRC" "$D1_SRC/ps4/capture-rig/builds.json"
    local packages; packages="$(package_dirs)"
    [[ -z "$packages" ]] || printf 'D1_PKGDIR=%s\n' "$packages"
}

# Where the This PC servers keep the Guardian for session $1 (orbit by default): the session's profile D1_STORE_DIR (the full-game profile
# sets its own; an empty one unsets it), else D1_STORE_DIR of the environment, else the responder's default. The launcher's "Start over on This PC".
cmd_store_dir() {
    need D1_SRC
    local tmp dir="" found=0 kv
    tmp="$(mktemp -d)"
    read_profile "$(pick_profile "${1:-orbit}")" "$tmp/profile" "$(bin_dir)" "$tmp" >/dev/null
    while IFS= read -r kv; do
        if [[ "${kv%%=*}" == D1_STORE_DIR ]]; then found=1; dir="${kv#*=}"; dir="${dir%$'\r'}"; fi
    done < "$tmp/profile/server.env"
    rm -rf "$tmp"
    (( found )) || dir="${D1_STORE_DIR:-}"
    printf '%s\n' "${dir:-$(d1_folder "$HOME/.project-tiger" "$HOME/.d1reimagined")/player-store}"
}

# Exit 0 when a This PC session is running, from any source (this script's pid file, or one of our servers), else 1. Another program
# on one of our ports is not a session. The kernel cuts a process name to 15 characters.
cmd_running() {
    local owner
    if [[ -s "$PIDFILE" ]]; then
        owner="$(head -n 1 "$PIDFILE")"
        if [[ "$owner" =~ ^[0-9]+$ ]] && pid_is "$owner" "d1-linux.sh"; then exit 0; fi
    fi
    if grep -qxE 'd1-responder|shadnet-server|d1-activity-hos' /proc/[0-9]*/comm 2>/dev/null; then exit 0; fi
    exit 1
}

cmd_status() {
    has_cmd ip || say "note: the ip command is missing (iproute2)"
    has_lab && say "lab address: $LAB_IP on lo" || say "lab address: not set (only needed without the contained network)"
    has_hosts && say "hosts redirects: present" || say "hosts redirects: missing (only needed without the contained network)"
    say "ports below 1024 for ordinary programs: $( low_ports_ok && echo yes || echo "no (start $(port_start))" ) (only needed for the lab network)"
    resolve_emu 2>/dev/null || true
    if [[ -n "${D1_EMU:-}" && -f "$EMU_EXE" ]]; then
        choose_net 2>/dev/null || true
        say "emulator: $EMU_EXE; network: $NET$( (( OFFSET > 0 )) && echo ", ports 80/443 at +$OFFSET" )"
    else
        say "emulator: not found (set D1_EMU to the folder holding shadps4; linux/README.md says how to build it)"
    fi
    local cfg_st="config.json missing" usr_st="users.json missing"
    [[ -f "$EMU_USER/config.json" ]] && cfg_st="config.json present"
    [[ -f "$EMU_USER/users.json" ]] && usr_st="users.json present"
    say "emulator user folder: $EMU_USER ($cfg_st, $usr_st$( [[ -f "$EMU_USER/config.json" && -f "$EMU_USER/users.json" ]] || echo "; run d1-linux.sh config" ))"
    local f; for f in "$ELF" "$MANIFEST" "$PATCH"; do [[ -f "$f" ]] && say "ok: $f" || say "missing: $f"; done
    local kf="missing"; for f in "$CONF_DIR/tester-key.txt" "$CONF_DIR/tester-key"; do [[ -s "$f" ]] && kf="present"; done
    local ru="asked of the project's API"; [[ -n "$(read_relay_url)" ]] && ru="set in launcher.env"   # only whether it is there, never its value
    say "hosted play: sign-in $kf; relay address $ru; d1-relay $( [[ -n "${D1_SRC:-}" && -x "$(bin_dir)/d1-relay" ]] && echo built || echo "not built" )"
    local a p
    for a in "$LAB_IP" "$CONTAINED_HOST" 127.0.0.1; do for p in 80 443 4110 8080 20080 20443 31313 31315 32556; do
        port_up "$a" "$p" && say "listening: $a:$p"
    done; done; true
}

case "${1:-}" in
    prepare) cmd_prepare "${2:-}" ;; net-up) cmd_net_up "${2:-}" ;; net-down) cmd_net_down ;;
    config) cmd_config ;; run) cmd_run "${2:-}" "${3:-}" ;; hosted) cmd_hosted "${2:-orbit}" "${3:-}" ;;
    status) cmd_status ;; pre-start) cmd_pre_start ;; perfcheck) cmd_perfcheck ;; items-env) cmd_items_env ;;
    serve) cmd_serve ;;
    host) FRIENDS=host; cmd_run orbit ;;
    join) FRIENDS=join; LINK_CODE="${D1_LINK_CODE:-}"; unset D1_LINK_CODE; export D1_LAUNCHER_RELAY_URL=ws://127.0.0.1:47711/relay/v1; cmd_hosted together ;;
    store-dir) cmd_store_dir "${2:-}" ;; running) cmd_running ;;
    *) sed -n '3,20p' "$0"; exit 2 ;;
esac
