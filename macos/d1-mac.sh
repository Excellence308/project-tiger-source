#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# d1-mac.sh - Project Tiger on macOS (Apple Silicon): the macOS stand-in for the Windows tester flow
# (d1-tester-setup.ps1 -MakeManifest, d1-lab-net.cmd, Start-D1ContainedBoot.ps1 -LabIp 10.77.0.2).
#
# Two ways to play:
#   This PC   the servers run on this Mac (run)
#   hosted    the game plays on our servers through d1-relay (hosted)
#
#   d1-mac.sh prepare [hosted]  plain ELF + served manifest from your dump (once); "prepare hosted" writes only the client patch
#   d1-mac.sh net-up     lo0 aliases 10.77.0.2 (the lab address), 127.77.0.2 (the contained network's host side) and 127.78.0.1-32
#                        (the other players in the shared set) + hosts
#                        redirects (sudo, once per boot of the Mac; needs brew install socat)
#   d1-mac.sh net-down   undo net-up (sudo)
#   d1-mac.sh config     emulator config.json + users.json: local shadNet on (backs both up first)
#   d1-mac.sh run [orbit|mission1 [ACTIVITY]|PROFILE]  servers + activity host + emulator, as the launcher's Orbit
#                        (default) or Mission 1 (A Guardian Rises) tile; Ctrl-C or closing the game stops all
#   d1-mac.sh hosted [orbit|mission1 [ACTIVITY]|tower|together]  the same on our servers: d1-relay + emulator, no local servers
#   d1-mac.sh tune fast [WxH]  speed settings in config.json: asynchronous, quieter logging and a lower
#                        internal resolution (default 1280x720); tune default puts them back; tune show
#   d1-mac.sh items-env  KEY=VALUE lines for tools/item_manager/item_manager.py (the launcher's Items button)
#   d1-mac.sh perfcheck  while the game runs (second Terminal tab): where the time goes, saved to the run folder
#
# Per-run knobs (environment or mac.env):
#   D1_MAC_EMU_ENV="K=V K=V"  extra emulator knobs after the profile's, e.g. "D1_FPS=30 D1_DRAW_STATS=1"
#   D1_MAC_NET=auto|contained|lab  which network hosted uses. auto: the emulator's own contained network when its binary has one,
#                        else the lab network that net-up makes
#
# Controllers: add Terminal to System Settings > Privacy & Security > Input Monitoring, then quit and
# reopen Terminal. Without it macOS hands no gamepad to the emulator.
#   d1-mac.sh status     what is set up and what is listening
#
# Settings come from the environment or ~/.config/ProjectTiger/mac.env (KEY=VALUE lines):
#   D1_GAME     the base dump folder (holds eboot.bin, sce_sys, packages)
#   D1_UPDATE   the update folder (default: $D1_GAME-UPDATE, or $D1_GAME-patch when only that is there)
#   D1_SRC      the project-tiger-source checkout
#   D1_EMU      the folder holding the built shadps4 (build-d1)
#   D1_DATA     where generated files and run folders go (default ~/Library/Application Support/ProjectTiger/data)
#   D1_PLAYER_NAME  the Guardian name a run signs in as (3 to 16 letters, digits, _ or -; default D1Guardian): users.json user
#               1000's shadnet_npid is set to it by config and at every hosted start
#   D1_CREATE_GUARDIAN=1  on This PC the game's own character creation (race, gender, class, look) at sign-in, until a Guardian has been
#               created, instead of the ready-made Titan (the responder's D1_CREATE_IF_NEW; the same opt-in as linux/d1-linux.sh)
#
# Hosted play also needs, in ~/.config/ProjectTiger/:
#   tester-key.txt who plays on this PC: a secret our servers know it by, one line (mode 600), made at the first Play (d1_identity.py).
#   launcher.env   a line D1_RELAY_URL=... (also looked for in $D1_SRC and the folder above this script), or set
#                  D1_LAUNCHER_RELAY_URL for one run. Without either, the address is asked of the project's API with the key,
#                  as the Windows launcher does (GET https://d1reimagined.com/api/tester/relay). The address
#                  is never printed, logged or put in a file by this script; only d1-relay's own command line carries it.
#
# Containment note: the Windows setup also firewalls the emulator off the internet. This script does
# the redirects and the lab address only (pf is not used: on macOS it dropped the lab address's traffic). Nothing here talks to
# any public service: every Destiny/PSN name in d1-hosts.txt resolves to the lab address. In hosted mode nothing talks to any
# service except our servers (through d1-relay). With the emulator's contained network the guest sees 10.77.0.2, the host side is
# 127.77.0.2 (an lo0 alias: macOS, unlike Linux, carries only 127.0.0.1 on lo0 until net-up adds it), only the names in
# tools/ps4_setup/d1-hosts.txt resolve and every other destination is refused inside the emulator.
set +x   # the relay address must never reach a trace: no xtrace, inherited or asked for
unset SHELLOPTS BASHOPTS BASH_XTRACEFD _d1_relay_url _d1_relay_args 2>/dev/null || true
set -euo pipefail

LAB_IP=10.77.0.2            # the guest's own address (what the game sees)
CONTAINED_HOST=127.77.0.2   # the contained network's host side
LOW_PORT_OFFSET=20000       # d1-relay listens for the guest's ports 80 and 443 at 20080 and 20443 (no root for the relay)
BEGIN='# >>> D1 local redirects (d1-mac.sh)'
END='# <<< D1 local redirects'
# The folders under their new names, moved from the old ones before anything is opened in them (d1-folders.sh, beside this file in a
# release and in ../linux in the source tree).
_d1f="$(dirname "$0")/d1-folders.sh"; [[ -f "$_d1f" ]] || _d1f="$(dirname "$0")/../linux/d1-folders.sh"
. "$_d1f"; d1_move_old_folders; unset _d1f
CONF_DIR="$(d1_folder "$HOME/.config/ProjectTiger" "$HOME/.config/d1reimagined")"
CONF="$CONF_DIR/mac.env"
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
D1_DATA="${D1_DATA:-$(d1_folder "$HOME/Library/Application Support/ProjectTiger/data" "$HOME/Library/Application Support/D1Reimagined")}"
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
EMU_USER="$HOME/Library/Application Support/shadPS4"
HERE="$(cd "$(dirname "$0")" && pwd)"
# The macOS release zip: this file is <root>/macos/d1-mac.sh and <root>/bin/macos/ holds the emulator (shadps4 and its Vulkan
# files) and bin/macos/servers/ the six servers. They are used unless D1_USE_OWN=1 (a developer testing their own build).
if [[ -f "$HERE/../RELEASE.txt" && -d "$HERE/../bin/macos" && "${D1_USE_OWN:-}" != 1 ]]; then
    D1_SRC="$(cd "$HERE/.." && pwd)"; D1_EMU="$D1_SRC/bin/macos"; D1_SERVER_BIN="$D1_EMU/servers"
fi
ELF="$D1_DATA/eboot-56578.elf"
MANIFEST="$D1_DATA/manifest-56578.bin"
PATCH="$D1_DATA/d1-lab-orbit-0133.xml"
PF_ANCHOR=com.apple/projecttiger
PF_OLD_ANCHOR=com.apple/d1reimagined   # releases before the rename
PF_TOKEN="$D1_DATA/pf-token"
out=""
pids=()
root_pids=()
# Ports 80 and 443 need root on macOS; root socat relays forward them to the unprivileged responders.
RELAYS=("80 8080" "443 8443")
MANIFEST_PIN=50f2b13866773d7143f65218c3205179147406ac3d32d50c536028d9de515bb0

has_lab() { [[ "$(ifconfig lo0)" == *"inet $LAB_IP "* ]]; }
has_contained() { [[ "$(ifconfig lo0)" == *"inet $CONTAINED_HOST "* ]]; }
# The shared set: d1-relay stands in for each other player at 127.78.0.<1-32>.
PEER_HOSTS=(127.78.0.{1..32})
has_ip() { [[ "$(ifconfig lo0)" == *"inet $1 "* ]]; }
# This start's own address in the shared set ($1 = 10.78.0.N): the emulator binds every guest socket to 127.78.0.N.
need_own_address() {
    local a="127.78.0.${1##*.}"
    has_ip "$a" || die "$a is not on lo0 (your address in the shared set): run d1-mac.sh net-up, then start again"
}
has_hosts() { [[ "$(cat /etc/hosts)" == *"$BEGIN"* ]]; }
# A port is up when a TCP connect to it succeeds (macOS nc: -z scan only, -G connect timeout).
port_up() { nc -z -G 2 "$1" "$2" >/dev/null 2>&1; }
say() { printf '%s\n' "$*"; }
# Plain sudo in a terminal. The launcher sets D1_MAC_SYSTEM_AUTH=1: macOS asks in its own window, and neither the launcher nor this
# script sees the password. Each approval runs one shell script as root, so there the sudo lines are collected and root_commit runs them.
ROOT_STEPS=(); AUTH_PID=''; RELAY_FLAG=''
system_auth() { [[ "${D1_MAC_SYSTEM_AUTH:-}" == 1 ]]; }
sudo() {
    if ! system_auth; then command sudo "$@"; return; fi
    case "$1" in -v) return 0 ;; -n) return 1 ;; esac
    local step; printf -v step '%q ' "$@"; ROOT_STEPS+=("$step")
}
# Touch ID: macOS never offers it in the window below, only through sudo, on a Mac whose owner turned pam_tid on. Without a terminal
# (setsid) and with an empty -S input, this sudo can ask for a finger but never for a password (pam_tid shows nothing under sudo -A).
touch_id_root() {
    grep -qsE '^auth[[:space:]].*pam_tid' "${D1_MAC_PAM_DIR:-/etc/pam.d}"/sudo "${D1_MAC_PAM_DIR:-/etc/pam.d}"/sudo_local || return 1
    local rc=0
    perl -MPOSIX=setsid -e 'setsid(); exec @ARGV or exit 1' sudo -S sh -c "$1" </dev/null >/dev/null 2>&1 &
    AUTH_PID=$!; wait "$AUTH_PID" || rc=$?
    AUTH_PID=''; return "$rc"
}
as_root() { # $1 = what the window says, $2 = the shell script. In the background, so a Stop does not wait for the window.
    local rc=0
    ! touch_id_root "$2" || return 0
    osascript - "$2" "$1" <<'EOF' >/dev/null &
on run argv
    do shell script (item 1 of argv) with prompt (item 2 of argv) with administrator privileges
end run
EOF
    AUTH_PID=$!; wait "$AUTH_PID" || rc=$?
    AUTH_PID=''; return "$rc"
}
root_commit() { # $1 = what the window says
    system_auth && (( ${#ROOT_STEPS[@]} )) || return 0
    local script; script="$(printf '%s\n' "${ROOT_STEPS[@]}")"; ROOT_STEPS=()
    as_root "$1" "$script"$'\nexit 0' || die "macOS did not give permission. Press Play again and allow it."
}
# The port relays of a system_auth start, "ADDRESS PORT TARGET" each. The root script that starts them also stops them, once this
# script has ended or stop_root_relays removed the flag file: stopping never asks again, and a closed window leaves none behind.
root_relays() {
    local spec a socat script="p=''; "
    socat="$(command -v socat)"; RELAY_FLAG="$out/relays-on"; : > "$RELAY_FLAG"
    for spec in "$@"; do
        read -r -a a <<<"$spec"
        script+="$(printf '%q ' "$socat" "TCP-LISTEN:${a[1]},bind=${a[0]},reuseaddr,fork" "TCP:${a[0]}:${a[2]}")"
        script+="</dev/null >$(printf '%q' "$out/relay-${a[0]}-${a[1]}.log") 2>&1 & p=\"\$p \$!\"; "
    done
    script+="while kill -0 $$ 2>/dev/null && [ -e $(printf '%q' "$RELAY_FLAG") ]; do sleep 0.5; done; for x in \$p; do pkill -P \$x; kill \$x; done; sleep 1; for x in \$p; do kill -9 \$x; done"
    as_root "Project Tiger wants to open ports 80 and 443 on this Mac for the game." "(trap : HUP INT QUIT TERM; $script) </dev/null >/dev/null 2>&1 &" ||
        die "macOS did not give permission. Press Play again and allow it."
}
stop_root_relays() {
    [[ -z "$AUTH_PID" ]] || kill "$AUTH_PID" 2>/dev/null || true
    [[ -z "$RELAY_FLAG" ]] || rm -f "$RELAY_FLAG"
}
die() { printf 'd1-mac: %s\n' "$*" >&2; exit 1; }
need() { [[ -n "${!1:-}" ]] || die "set $1 (environment or $CONF)"; }
bin_dir() { echo "${D1_SERVER_BIN:-$D1_SRC/ps4/d1-server/target/release}"; }

# The client patch for the emulator, AppVer matched to the param.sfo it loads (as tools/ps4_setup/D1ClientPatch.ps1): another label and
# the emulator skips the whole patch.
APPVER=01.33
write_patch() { sed "s/AppVer=\"01\.00\"/AppVer=\"$APPVER\"/g" "$D1_SRC/ps4/patches/CUSA00219-56578-lab-orbit.xml" > "$PATCH"; }
# Sets APPVER and VERSION_TEXT. 0: the updated game; 3: the old 1.00 program; else it cannot be told.
read_version() {
    local out="" rc=0 label tool="$HERE/d1_ui_bridge.py"
    [[ -f "$tool" ]] || tool="$HERE/../linux/d1_ui_bridge.py"      # the source tree; a release has it next to this file
    out="$(python3 -I "$tool" "$D1_GAME" "$D1_UPDATE" "$D1_DATA/eboot-build.json")" || rc=$?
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
    local out="" rc=0 line tool="$HERE/d1_ui_bridge.py"
    [[ -f "$tool" ]] || tool="$HERE/../linux/d1_ui_bridge.py"
    [[ -f "$D1_DATA/package-check.json" ]] || say "checking your copy of the game..."
    out="$(python3 -I "$tool" copy "$D1_GAME" "$D1_UPDATE" "$D1_DATA/package-check.json" "$(bin_dir)/d1-pkg" \
        "$D1_SRC/ps4/fixtures/56578/package-generations.txt")" || rc=$?
    [[ "$rc" != 3 ]] || die "$out"
    while IFS= read -r line; do [[ -z "$line" ]] || say "WARNING: $line"; done <<<"$out"
}

cmd_prepare() { # $1 = hosted: only the client patch
    need D1_GAME; need D1_SRC
    if [[ "${1:-}" == hosted ]]; then
        mkdir -p "$D1_DATA"
        read_version || true      # only the patch's label here: a start is what refuses the old game
        write_patch
        say "ok: client patch $PATCH ($(grep -c "AppVer=\"$APPVER\"" "$PATCH") sections)"
        say "hosted only: no ELF or manifest needed (our servers have their own)"; return 0
    fi
    [[ -d "$D1_UPDATE" ]] || die "no update folder at $D1_UPDATE (set D1_UPDATE)"
    local pkg; pkg="$(bin_dir)/d1-pkg"
    [[ -x "$pkg" ]] || die "build the servers first: cd $D1_SRC/ps4/d1-server && cargo build --release"
    mkdir -p "$D1_DATA"
    # The 01.33 executable is the update's; fall back to the base's for a merged dump.
    local eboot="$D1_UPDATE/eboot.bin"; [[ -f "$eboot" ]] || eboot="$D1_GAME/eboot.bin"
    python3 -I "$HERE/d1-self-to-elf.py" "$eboot" "$ELF"
    say "building the served manifest (can take a while)..."
    "$pkg" --dir "$D1_GAME/packages" --dir "$D1_UPDATE/packages" manifest --allow-overflow -o "$MANIFEST.tmp"
    mv "$MANIFEST.tmp" "$MANIFEST"
    local sha; sha="$(shasum -a 256 "$MANIFEST" | cut -d' ' -f1)"
    if [[ "$sha" == "$MANIFEST_PIN" ]]; then say "ok: manifest matches the pinned 56578 manifest"
    elif grep -aqs CUSA00219 "$D1_GAME/sce_sys/param.sfo"; then
        say "WARNING: your copy of the game does not look complete: its package list differs from a full CUSA00219 01.33 copy. The game will probably crash after 'Preparing'. Copy the game and its update again, then prepare again (manifest sha256 $sha)."
    else say "NOTE: manifest sha256 $sha differs from the CUSA00219 pin (expected for another region's packages; tell the developer)"; fi
    read_version || true
    write_patch
    say "ok: client patch $PATCH ($(grep -c "AppVer=\"$APPVER\"" "$PATCH") sections)"
}

# shellcheck source=macos/voices.sh
source "$(dirname "${BASH_SOURCE[0]}")/voices.sh"

hosts_names() { awk '/^[[:space:]]*127\.0\.0\.1[[:space:]]/ {print $2}' "$D1_SRC/tools/ps4_setup/d1-hosts.txt" | awk '!seen[$0]++'; }

write_hosts() { # $1 = target address, or empty to remove the block
    local tmp; tmp="$(mktemp)"
    awk -v b="$BEGIN" -v e="$END" '$0==b{s=1;next} $0==e{s=0;next} !s' /etc/hosts > "$tmp"
    if [[ -n "$1" ]]; then
        { echo "$BEGIN"; hosts_names | while read -r n; do printf '%-11s %s\n' "$1" "$n"; done; echo "$END"; } >> "$tmp"
    fi
    sudo cp /etc/hosts "/etc/hosts.d1-backup-$(date +%Y%m%d-%H%M%S)"
    sudo cp "$tmp" /etc/hosts; sudo rm -f "$tmp"
    sudo dscacheutil -flushcache; sudo killall -HUP mDNSResponder 2>/dev/null || true
}

pf_off() { # remove the old pf rule and release the pf enable this script took (if any)
    for a in "$PF_ANCHOR" "$PF_OLD_ANCHOR"; do sudo pfctl -a "$a" -F all >/dev/null 2>&1 || true; done
    if [[ -s "$PF_TOKEN" ]]; then sudo pfctl -X "$(cat "$PF_TOKEN")" >/dev/null 2>&1 || true; rm -f "$PF_TOKEN"; fi
}

cmd_net_up() {
    need D1_SRC
    has_lab || sudo ifconfig lo0 alias "$LAB_IP" netmask 255.255.255.255
    has_contained || sudo ifconfig lo0 alias "$CONTAINED_HOST" netmask 255.255.255.255
    local a; for a in "${PEER_HOSTS[@]}"; do has_ip "$a" || sudo ifconfig lo0 alias "$a" netmask 255.255.255.255; done
    write_hosts "$LAB_IP"
    pf_off   # an earlier version used pf for port 80; pf drops the lab address's traffic, so it is removed
    root_commit "Project Tiger wants to set up its network addresses on this Mac."
    { has_lab && has_contained && has_hosts; } || die "the network addresses were not set: run d1-mac.sh net-up again"
    command -v socat >/dev/null || say "NOTE: install socat for the port 80/443 relays: brew install socat"
    say "ok: $LAB_IP and $CONTAINED_HOST on lo0, $(hosts_names | wc -l | tr -d ' ') names -> $LAB_IP (undo: d1-mac.sh net-down)"
}

cmd_net_down() {
    need D1_SRC
    ! has_lab || sudo ifconfig lo0 -alias "$LAB_IP"
    ! has_contained || sudo ifconfig lo0 -alias "$CONTAINED_HOST"
    local a; for a in "${PEER_HOSTS[@]}"; do ! has_ip "$a" || sudo ifconfig lo0 -alias "$a"; done
    write_hosts ""
    pf_off
    root_commit "Project Tiger wants to remove its network addresses from this Mac."
    say "ok: lab and contained addresses and redirects removed"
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
for k in tmpl.get("Network", {}):   # the network keys live in Network only (d1/README.md)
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

# Refuses a start on an Intel Mac (the emulator ends at once there) and below macOS 26 (the graphics driver does not start and the game
# window just closes). A shell under Rosetta says x86_64 on an Apple chip too, so sysctl is asked. A version that cannot be read is let
# through. Exit 77, as check_drives.
check_macos() {
    if [[ "$(uname -s)" == Darwin && "$(uname -m)" == x86_64 && "$(PATH="$PATH:/usr/sbin" sysctl -n sysctl.proc_translated 2>/dev/null)" != 1 &&
          "$(PATH="$PATH:/usr/sbin" sysctl -n hw.optional.arm64 2>/dev/null)" != 1 ]]; then
        printf 'd1-mac: %s\n' "This Mac has an Intel processor. Project Tiger needs a Mac with an Apple chip (M1 or newer) and macOS 26 or newer." >&2
        exit 77
    fi
    local v; v="$(sw_vers -productVersion 2>/dev/null)" || v=""
    [[ "${v%%.*}" =~ ^[0-9]+$ ]] && [[ "$v" != 10.16* ]] && (( ${v%%.*} < 16 )) || return 0     # 15 was followed by 26, which calls itself 16 or 10.16 to older programs
    printf 'd1-mac: This Mac runs macOS %s. Project Tiger needs macOS 26 or newer: its graphics driver does not start on older versions. Update macOS, then press Play again.\n' "$v" >&2
    exit 77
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
        printf 'd1-mac: %s\n' "$full" >&2
        exit 77
    fi
}

# The launchers ask for this first, before any step of a Play (one-time setup included): the macOS version, old run folders out, then
# the drive check.
cmd_pre_start() {
    check_macos
    local tool="$HERE/d1_ui_bridge.py"
    [[ -f "$tool" ]] || tool="$HERE/../linux/d1_ui_bridge.py"
    python3 -I "$tool" clean "$D1_DATA" || say "old session folders: the clean-up did not run"
    check_drives
}

cmd_run() {
    need D1_GAME; need D1_SRC; need D1_EMU
    check_macos
    check_drives
    check_version
    local bin; bin="$(bin_dir)"
    local want="${1:-orbit}"      # the session (the relay loop below reuses $1)
    # run mission1 INDEX: a story mission, strike or raid from activities.tsv. It starts as Orbit does, with its own scripts and Guardian; what is for
    # an Orbit or Mission 1 session only (the Tower's characters, the patrols, the post-game screens) stays off.
    local session="$want" activity="${2:-}"
    [[ -z "$activity" ]] || { [[ "$want" == mission1 && "$activity" =~ ^[0-9]+$ ]] || die "an activity index goes only with: run mission1 INDEX"; want=pick; }
    for f in "$ELF" "$MANIFEST" "$PATCH"; do [[ -f "$f" ]] || die "missing $f: run d1-mac.sh prepare"; done
    voice_manifest
    for s in shadnet-server d1-responder; do [[ -x "$bin/$s" ]] || die "missing $bin/$s: cargo build --release"; done
    has_lab || die "$LAB_IP is not on lo0: run d1-mac.sh net-up"
    has_hosts || die "hosts redirects missing: run d1-mac.sh net-up"
    [[ ! -s "$PF_TOKEN" ]] || die "the old pf rule is still active: run d1-mac.sh net-up again (it removes it)"
    command -v socat >/dev/null || die "socat is needed for the port 80/443 relays: brew install socat"
    system_auth || say "sudo is needed for the two port relays (80 and 443 need root on macOS):"
    sudo -v || die "sudo refused"
    # Leftovers of an earlier run that ended without its cleanup (Terminal closed, Mac slept): only
    # this project's own servers and relays, matched by their exact program names and arguments.
    local stale=""
    pgrep -f "socat TCP-LISTEN:(80|443),bind=($LAB_IP|127\.0\.0\.1)" >/dev/null && stale="relays"
    pgrep -f "$bin/(d1-responder|shadnet-server|d1-activity-host)" >/dev/null && stale="$stale servers"
    if [[ -n "$stale" ]]; then
        say "stopping leftovers of an earlier run:$stale"
        if [[ "$stale" == relays* ]]; then
            sudo pkill -9 -f "socat TCP-LISTEN:(80|443),bind=($LAB_IP|127\.0\.0\.1)" 2>/dev/null || true   # -9: a relay run by root was seen to outlive a plain kill
            root_commit "Project Tiger wants to stop what an earlier game left running."
        fi
        pkill -f "$bin/(d1-responder|shadnet-server|d1-activity-host)" 2>/dev/null || true
        sleep 2
    fi
    local busy="" a p who
    for a in "$LAB_IP" 127.0.0.1; do for p in 80 443 8080 8443 8788 3075 31313 31315 32556; do
        port_up "$a" "$p" || continue
        # the program's name where lsof can see it (a program of the same user)
        who="$(PATH="$PATH:/usr/sbin" lsof -nP -iTCP:"$p" -sTCP:LISTEN -Fpc 2>/dev/null | awk '/^p/ { pid = substr($0, 2) } /^c/ && !n++ { print " (" substr($0, 2) ", pid " pid ")" }')" || who=""
        busy="$busy $a:$p$who"
    done; done
    [[ -z "$busy" ]] || die "server ports already in use:$busy (an earlier run still going? pkill -f d1-responder; pkill -f shadnet-server)"

    out="$D1_DATA/runs/$(date -u +%Y%m%d-%H%M%S)"; mkdir -p "$out/uploads" "$out/character-transcripts"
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

    # The canonical responder knobs (Start-D1ContainedBoot.ps1, tester mode, -LabIp).
    export D1_REPO="$D1_SRC" D1_BUILDS="$D1_SRC/ps4/capture-rig/builds.json" D1_BUILD=later-56578
    export D1_ACCOUNT_SOID=0xD100000000000001 D1_CHARACTER_SOID=0xD100000000000101 D1_503_SOID=1
    export D1_CHARACTER_LIFECYCLE=1 D1_PUSH_CHARACTER=1 D1_PUSH_FAMILY=4,3 D1_PUSH_AT=echo D1_ACTIVITY_HOST=0
    export D1_IP="$LAB_IP" D1_BAP_IP="$LAB_IP" D1_CLIENT_IP="$LAB_IP" D1_MANIFEST_FILE="$MANIFEST" D1_EBOOT="$ELF"
    export D1_UPLOAD_DIR="$out/uploads" D1_CHARACTER_TRANSCRIPT_DIR="$out/character-transcripts"
    unset D1_PROFILE_FILE
    export D1_RESPONDER_LOG_TIME=1   # timestamps in the responder logs

    # The launch profile (d1-full-game.ps1's format), as Destiny.exe's Orbit session serves it, plus the
    # activity host's own knobs (Start-D1ContainedBoot.ps1 -ActivityHost). The profile's lines win.
    local profile="${want/#pick/orbit}"
    case "$profile" in
        orbit) profile="$D1_SRC/tools/launcher/session-base.env" ;;   # the launcher's Orbit tile
        mission1) profile="$HERE/mission1.env" ;;                       # the launcher's Mission 1 tile
    esac
    [[ -f "$profile" ]] || profile="$D1_SRC/ps4/profiles/$1"
    [[ -f "$profile" ]] || die "no profile '$1' (orbit, mission1, or a profile file)"
    mkdir -p "$D1_DATA/staging/sensor-cache"
    if [[ "$want" == orbit || -n "$activity" ]]; then
        if mission_scripts "$profile" "$out" "$D1_SRC/bin/macos/node/$(uname -m)/node" --oracle "$bin/d1-oracle" --eboot "$ELF" ${activity:+--activity "$activity"}; then profile="$out/this-pc.env"
        elif [[ -n "$activity" ]]; then die "This mission cannot start: see the line above."; fi
    fi
    [[ "$want" != mission1 ]] || say "Mission scripts: off for this session. Mission 1 and the Tower play without them: start Orbit for the other missions."
    python3 -I "$HERE/d1-profile.py" "$profile" "$out/profile" REPO="$D1_SRC" FIXTURES="$D1_SRC/ps4/fixtures/56578" \
        PROFILES="$D1_SRC/ps4/profiles" RUN="$out" BIN="$bin" STAGING="$D1_DATA/staging" ROOT="$D1_DATA" \
        TOOLS="$D1_DATA/tools" WORKSPACE="$D1_DATA" || die "the profile could not be read"
    ACTIVITY="$(awk -F= '$1=="ACTIVITY"{print substr($0, index($0,"=")+1)}' "$out/profile/launch.env")"
    export D1_ACTIVITY_HOST=1 D1_AH_HOST_TOKEN=0xD1A0000000000001 D1_AH_HOST_TEXT=d1ah-d1a0000000000001 D1_AH_PORT=4110
    [[ -n "$ACTIVITY" ]] && export D1_AH_ACTIVITY="$ACTIVITY"
    cat "$out/profile/sidecar.env" >> "$out/profile/server.env"   # the activity host hands its environment on to the script host
    local kv k v
    while IFS= read -r kv; do
        [[ -n "$kv" ]] || continue; k="${kv%%=*}"; v="${kv#*=}"
        if [[ -z "$v" ]]; then unset "$k"; else export "$k=$v"; fi
    done < "$out/profile/server.env"
    # What a perk costs is read from the game's packages through the oracle (and kept in the content cache), as d1-linux.sh sets both
    [[ -z "${D1_ORACLE:-}" ]] && export D1_ORACLE="$bin/d1-oracle"
    if [[ -z "${D1_PKGDIR:-}" ]]; then
        D1_PKGDIR="$(package_dirs)"; [[ -z "$D1_PKGDIR" ]] || export D1_PKGDIR
    fi
    # Settings "Never kick for inactivity" and "Year 1 gear can reach your Light", as Start-D1Session.ps1 (This PC only)
    if [[ "${D1_LAUNCHER_NO_IDLE_KICK:-0}" != 0 ]]; then export D1_INACTIVITY_MS=2147483647 D1_SOCIAL_INACTIVITY_MS=2147483647; fi
    if [[ "${D1_LAUNCHER_ASCEND_TO_LIGHT:-0}" != 0 ]]; then export D1_ASCEND_TO_LIGHT=1; fi
    [[ -n "${D1_STORE_DIR:-}" ]] || test_guardian
    # D1_CREATE_GUARDIAN=1: the game's own character creation at sign-in, until a Guardian has been created, instead of the ready-made
    # Titan (the same opt-in as linux/d1-linux.sh; the responder's D1_CREATE_IF_NEW; after the profile, so its lines cannot turn it off)
    if [[ "${D1_CREATE_GUARDIAN:-}" == 1 ]]; then
        export D1_CREATE_IF_NEW=1
        # The Mission 1 session has no player store: it gets the Orbit session's store knobs (ps4/profiles/full-game.env)
        if [[ "$want" == mission1 ]]; then
            export D1_STORE=1 D1_REWARDS=1 D1_CREATION_FLAGS=content D1_STORE_CONTROL="$out/store-control.txt" D1_CHARACTER_USER_DATA=1 D1_QUEST_STARTER=1 D1_QUEST_VALUES=1 D1_BOUNTY_COUNTS=1 D1_STORY_FRONTIER=1 D1_PROFILE_UNLOCKS=1
            [[ -f "$D1_SRC/ps4/fixtures/56578/characters/starting-kit-retail.tsv" ]] && export D1_STARTING_KIT="$D1_SRC/ps4/fixtures/56578/characters/starting-kit-retail.tsv"
        fi
    fi
    # A ready-made Guardian needs a session-local store for the tutorial cache too.
    if [[ "$want" == mission1 && "${D1_CREATE_GUARDIAN:-}" != 1 ]]; then
        export D1_STORE=1 D1_REWARDS=1 D1_STORE_CONTROL="$out/store-control.txt" D1_STORE_DIR="${D1_STORE_DIR:-$out/tutorial-store}"
    fi
    # Settings "Tower characters" (on unless D1_LAUNCHER_TOWER_NPCS=0): the characters of all three Tower areas in an Orbit or Mission 1 session, as the
    # Windows launcher does (tools/launcher/Start-D1Session.ps1). A copy of the mission folder gets a list made by d1-tower-npcs.py and
    # the session's world table names that list for the two Tower rows. A failure costs the extra characters, never the session.
    if [[ ( "$want" == orbit || "$want" == mission1 ) && "${D1_LAUNCHER_TOWER_NPCS:-1}" != 0 ]]; then
        tower_npcs "$out" "$want" || say "Tower characters: not set up (the Tower keeps only its first area's characters)"
    fi
    env | grep -E '^D1_' | sort > "$out/server-environment.txt"

    cleanup() {
        trap - EXIT INT TERM
        say "stopping: ${pids[*]:-}"
        for p in "${pids[@]:-}"; do [[ -n "$p" ]] && kill "$p" 2>/dev/null || true; done
        stop_root_relays
        for p in "${root_pids[@]:-}"; do [[ -n "$p" ]] && sudo kill "$p" 2>/dev/null || true; done
        sudo pkill -f "socat TCP-LISTEN:(80|443),bind=($LAB_IP|127\.0\.0\.1)" 2>/dev/null || true
        sleep 1
        for p in "${pids[@]:-}"; do [[ -n "$p" ]] && kill -9 "$p" 2>/dev/null || true; done
        return_keys
        say "run folder: $out"
    }
    trap cleanup EXIT INT TERM

    "$bin/shadnet-server" --bind 127.0.0.1:31313 </dev/null >"$out/shadnet.log" 2>"$out/shadnet.err.log" & pids+=($!)
    "$bin/d1-responder" --bind "$LAB_IP" --http-ports 8080,31315,8788 --tls-ports 8443,32556 --cert "$out/tls.crt" --key "$out/tls.key" </dev/null \
        >"$out/responder.log" 2>"$out/responder.err.log" & pids+=($!)
    # The loopback responder: the emulator's own WebAPI and anything the game still sends to 127.0.0.1.
    ( unset D1_STORE D1_STORE_DIR D1_STORE_PLAYER D1_STORE_CONTROL D1_MP D1_REWARDS D1_AH_PUBLIC_INSTANCES_FILE
      exec "$bin/d1-responder" --bind 127.0.0.1 --http-ports 8080,31315,8788 --tls-ports 8443,32556 --cert "$out/tls.crt" --key "$out/tls.key" </dev/null \
        >"$out/responder-loopback.log" 2>"$out/responder-loopback.err.log" ) & pids+=($!)

    local a r specs=()
    for a in "$LAB_IP" 127.0.0.1; do for r in "${RELAYS[@]}"; do
        set -- $r
        if system_auth; then specs+=("$a $1 $2"); continue; fi
        sudo socat "TCP-LISTEN:$1,bind=$a,reuseaddr,fork" "TCP:$a:$2" </dev/null \
            >"$out/relay-$a-$1.log" 2>&1 & root_pids+=($!)
    done; done
    ! system_auth || root_relays "${specs[@]}"
    local ah_args=(serve --bind "$LAB_IP:4110"); [[ -n "$ACTIVITY" ]] && ah_args+=(--activity "$ACTIVITY")
    "$bin/d1-activity-host" "${ah_args[@]}" </dev/null >"$out/activity-host.log" 2>"$out/activity-host.err.log" & pids+=($!)
    local ah_pid=$!
    say "waiting for the servers and the activity host (up to 30 minutes: a mission schedule is encoded first; a progress line every 10 s)..."
    local ok=0 t=0 seen443=""
    while (( t < 1800 )); do
        if port_up "$LAB_IP" 8443 && port_up 127.0.0.1 8443 && port_up 127.0.0.1 31313 &&
           port_up "$LAB_IP" 443 && port_up "$LAB_IP" 80 && port_up "$LAB_IP" 4110; then ok=1; break; fi
        for p in "${pids[@]}"; do kill -0 "$p" 2>/dev/null || die "a server exited early; see $out/*.err.log"; done
        local logged; logged="$(grep -c "listening" "$out/responder.log" 2>/dev/null || true)"
        if [[ -z "$seen443" && "$(cat "$out/responder.log" 2>/dev/null)" == *"listening https://$LAB_IP:8443"* ]]; then seen443=$t; fi
        if [[ -n "$seen443" ]] && (( t - seen443 >= 15 )) && ! port_up "$LAB_IP" 8443; then
            for x in "$LAB_IP 443" "$LAB_IP 8443" "$LAB_IP 80" "$LAB_IP 8080" "$LAB_IP 4110" "127.0.0.1 31313" "127.0.0.1 443"; do
                port_up $x && say "  up:   $x" || say "  DOWN: $x"
            done
            diagnose "$out"
            die "the responder says it listens on $LAB_IP:8443 (since ${seen443}s) but connections fail; send the diagnostics above"
        fi
        (( t < 60 ? t % 10 == 0 : t % 60 == 0 )) && say "  ${t}s: responder lines saying listening: $logged; $LAB_IP:8443 $(port_up "$LAB_IP" 8443 && echo up || echo down); activity host :4110 $(port_up "$LAB_IP" 4110 && echo up || echo "down (a cold host builds its codecs first)")"
        sleep 1; t=$((t + 1))
    done
    if [[ $ok != 1 ]]; then
        for x in "$LAB_IP 443" "$LAB_IP 8443" "$LAB_IP 80" "$LAB_IP 8080" "$LAB_IP 4110" "127.0.0.1 31313" "127.0.0.1 443"; do
            port_up $x && say "  up:   $x" || say "  DOWN: $x"
        done
        diagnose "$out"
        die "servers not reachable after ${t}s; send the lines above and: tail -n 20 \"$out/responder.log\""
    fi
    say "servers up after ${t}s."
    # A Guardian Rises' post-game screens in an Orbit session, as on Our servers. It ends with the activity host.
    if [[ "$want" == orbit ]]; then
        python3 -I "$D1_SRC/tools/ps4_setup/d1-postgame-watch.py" "$out" "$out" "$D1_SRC/ps4/fixtures/56578" "$ah_pid" \
            </dev/null >>"$out/postgame-watch.err.log" 2>&1 & pids+=($!)
    fi
    # The game gets the CPU first when the activity host or the responders are busy at the same time.
    for p in "${pids[@]}"; do renice -n 10 -p "$p" >/dev/null 2>&1 || true; done
    say "servers up (shadNet, responders, activity host for ${ACTIVITY:-its default}). Starting the game; press X at the title."
    apply_language
    lend_keys
    local patch; patch="$(client_patch)"
    ( cd "$D1_EMU"
      apply_emu_env "$out/profile/emulator.env"
      [[ "${D1_LAUNCHER_SERVERS:-}" == this-pc ]] || unset D1_TELEPORT      # the F10 teleport is for This PC only (from the settings file and the environment alike)
      # macOS: read gamepads as HID devices (needs Terminal in Input Monitoring); Apple's Game Controller
      # framework registered an Xbox Elite Series 2 but passed none of its input. Override with SDL_JOYSTICK_MFI=1.
      export SDL_JOYSTICK_MFI="${SDL_JOYSTICK_MFI:-0}"
      native_emu_env
      for kv in ${D1_MAC_EMU_ENV:-}; do [[ "$kv" == *=* ]] && export "$kv"; done
      echo "d1-mac: Vulkan driver: KosmicKrisp (bundled)"
      # Mods that are not for our servers (mod.json "servers") may run here: these servers are This PC's
      export D1_MODS_SERVER=this-pc
      # Bots: the client without the emulator starts them itself (native/src/d1bots.c)
      unset D1_BOTS_PYTHON D1_BOTS_SCRIPT D1_BOTS_SERVER_FILL
      if emu_has D1_BOTS_SCRIPT; then
          export D1_BOTS_PYTHON=python3 D1_BOTS_SCRIPT="$D1_SRC/lab/crucible-bots/bodylab/matchbots.py" D1_SHAD_LOG="$out/emulator.log"
      fi
      env | grep -E '^(D1_|VK_)' | sort > "$out/emulator-environment.txt"
      D1_GUEST_IP="$LAB_IP" exec ./shadps4 --show-fps -p "$patch" -g "$D1_GAME/eboot.bin" ) \
        >"$out/emulator.log" 2>&1 & local emu=$!; pids+=($emu)
    # Progress, as the game logs it.
    tail -n +1 -F "$out/emulator.log" 2>/dev/null | grep --line-buffered -oE "(Entering state '[^']*'|for reason 'error\.[a-z_]+')" &
    pids+=($!)
    wait "$emu" || true
}

diagnose() { # $1 = run folder
    say "--- diagnostics (also saved to $1/diagnostics.txt)"
    { set +e +o pipefail
        echo "# processes (STAT: R/S running, T stopped)"
        ps -o pid,stat,etime,command -p "$(IFS=,; echo "${pids[*]}")" 2>&1 | cut -c1-160
        echo "# sockets macOS lists for 443 / 8080 / 31313"
        netstat -an -p tcp 2>/dev/null | grep -i listen | grep -E "[.:](80|443|8080|8443|31313)[[:space:]]" | cut -c1-120
        echo "# open files per server (limit: $(ulimit -n))"
        for p in "${pids[@]}"; do echo "$p: $(lsof -p "$p" 2>/dev/null | wc -l | tr -d ' ') open"; done
        echo "# connects"
        for x in "$LAB_IP 443" "$LAB_IP 8443" "$LAB_IP 80" "$LAB_IP 8080" "127.0.0.1 443" "127.0.0.1 31313"; do
            echo "nc $x: $(nc -vz -G 3 $x 2>&1 | tail -n 1)"
        done
        echo "curl http://$LAB_IP:8080/ : $(curl -s -o /dev/null -w '%{http_code}' --max-time 4 "http://$LAB_IP:8080/" 2>&1; echo " exit=$?")"
        echo "# pf"
        sudo -n pfctl -s info 2>/dev/null | grep -i status || echo "(pf status needs sudo)"
        echo "# network filters / VPNs"
        systemextensionsctl list 2>/dev/null | grep -i -E "network|filter|vpn" | cut -c1-160 || true
        scutil --nc list 2>/dev/null | grep -i connected | cut -c1-160 || true
    } 2>&1 | tee "$1/diagnostics.txt" || true
}

QUIET_FILTER="*:warning Tty:info Core:info Frontend:info Config:info Lib.VideoOut:info"

cmd_tune() { # $1 = fast | default | show, $2 = WxH for fast
    [[ -f "$EMU_USER/config.json" ]] || die "no $EMU_USER/config.json yet: run the emulator once"
    local w=1280 h=720
    if [[ "$1" == fast && -n "$2" ]]; then
        [[ "$2" =~ ^([0-9]+)x([0-9]+)$ ]] || die "tune fast WxH, e.g. 1600x900"
        w="${BASH_REMATCH[1]}"; h="${BASH_REMATCH[2]}"
    fi
    case "$1" in fast|default) cp "$EMU_USER/config.json" "$EMU_USER/config.json.d1-backup-$(date +%Y%m%d-%H%M%S)" ;; show) ;;
        *) die "tune fast [WxH] | tune default | tune show" ;; esac
    python3 -I - "$EMU_USER/config.json" "$1" "$w" "$h" "$QUIET_FILTER" <<'PY'
import json, sys, pathlib
p, mode, w, h, quiet = pathlib.Path(sys.argv[1]), sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5]
cfg = json.loads(p.read_text())
log, gpu = cfg.setdefault("Log", {}), cfg.setdefault("GPU", {})
if mode == "fast":
    # Every log line was written twice (Terminal and shad_log.txt) on the game's own threads.
    log.update(sync=False, filter=quiet, skip_duplicate=True)
    gpu.update(internal_screen_width=w, internal_screen_height=h)
elif mode == "default":
    log.update(sync=True, filter="")
    gpu.update(internal_screen_width=1920, internal_screen_height=1080)
if mode != "show":
    p.write_text(json.dumps(cfg, indent=4) + "\n")
print(f"log: sync={log.get('sync', True)} filter={log.get('filter', '') or '(everything at info)'}")
print(f"render resolution: {gpu.get('internal_screen_width')}x{gpu.get('internal_screen_height')} "
      f"(window {gpu.get('window_width')}x{gpu.get('window_height')}); present mode {gpu.get('present_mode', 'Mailbox')}")
print(f"pipeline cache: {cfg.get('Vulkan', {}).get('pipeline_cache_enabled')}")
PY
}

# An arm64 emulator (no Rosetta) wants these on top of the profile's settings: effects compiled beside the game instead of in its way,
# a frame that is ready early held for its turn, and a wait for the GPU that gives the core away. D1_MAC_EMU_ENV comes after and wins.
native_emu_env() {
    lipo -archs "$D1_EMU/shadps4" 2>/dev/null | grep -qw arm64 || return 0
    export D1_ASYNC_PIPELINES=1 D1_ASYNC_PIPELINES_THREADS=4 D1_PRESENT_HOLD=1 D1_GPU_WAIT_YIELD=1
}

# -- hosted: d1-relay stands in for the servers ------------------------------------------------------
# The emulator program and the network hosted runs on. contained: the emulator's own (guest 10.77.0.2, host side 127.77.0.2, an lo0
# alias from net-up); lab: 10.77.0.2 on lo0 and the hosts redirects of net-up. HOST_IP is where the relay listens for the guest's
# ports; RELAY80 says whether root socat relays carry the guest's 80 and 443 to the relay's 20080 and 20443 (a program that is not
# root cannot bind a specific address below 1024 on macOS, so the relay always listens above and the emulator or socat bridges).
NET=lab; HOST_IP="$LAB_IP"; EMU_OFFSET=0; RELAY80=1
MOVED_PORTS=''   # P=Q[,...]: the ports another program holds, which the relay opened elsewhere
emu_has() { [[ -f "$D1_EMU/shadps4" ]] && grep -aq -- "$1" "$D1_EMU/shadps4"; }
choose_net() {
    local want="${D1_MAC_NET:-auto}"
    case "$want" in auto|contained|lab) ;; *) say "d1-mac: D1_MAC_NET must be auto, contained or lab" >&2; return 1 ;; esac
    if [[ "$want" != lab ]] && emu_has D1_NET_CONTAINED; then
        NET=contained; HOST_IP="$CONTAINED_HOST"
        if emu_has D1_NET_LOW_PORT_OFFSET; then EMU_OFFSET="$LOW_PORT_OFFSET"; RELAY80=0; fi
    elif [[ "$want" == contained ]]; then
        say "d1-mac: this emulator has no contained network (D1_NET_CONTAINED is not in it): build the d1 branch, or unset D1_MAC_NET" >&2
        return 1
    fi
}

# The relay's address, from the environment (D1_LAUNCHER_RELAY_URL) or launcher.env's D1_RELAY_URL (last line wins; blanks and a
# BOM tolerated). Printed, logged or written nowhere by this script.
read_relay_url() {
    local u="${D1_LAUNCHER_RELAY_URL:-}" f
    # The config folder first, then the source/release root, then the folder above this script.
    for f in "$CONF_DIR/launcher.env" "${D1_SRC:-/nonexistent}/launcher.env" "$HERE/../launcher.env"; do
        [[ -z "$u" && -f "$f" ]] || continue
        u="$(LC_ALL=C sed $'s/^\xEF\xBB\xBF//; s/\r$//' "$f" |
             awk -F= '{k=$1; gsub(/^[ \t]+|[ \t]+$/, "", k)} k=="D1_RELAY_URL"{v=substr($0, index($0,"=")+1); gsub(/^[ \t]+|[ \t]+$/, "", v)} END{print v}')"
    done
    printf '%s' "$u"
}

# The address from the project's API with this PC's secret (the Windows launcher does the same: tools/launcher/src/hosted_win.cpp). The key
# goes in a header file (mode 600), never on a command line. The address is printed nowhere; only d1-relay's command line carries it.
RELAY_API="${D1_RELAY_API:-https://d1reimagined.com/api/tester/relay}"
fetch_relay_url() { # $1 = the key file
    local hdr body code msg url
    command -v curl >/dev/null || die "curl is needed to ask the project's API for the relay address"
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

# The Guardian name this run signs in as: D1_PLAYER_NAME when it is 3 to 16 letters, digits, _ or -, else D1Guardian. It goes into
# the emulator's users.json (user 1000) at every hosted start (creating users.json when missing and ensuring user 1000 signs in to
# the local shadNet); the name is never printed.
set_npid() {
    local npid=D1Guardian
    # a name from the relay seat (D1_NET_SELF set) is used as it is, even when it has 1 or 2 characters
    local min=3; [[ -n "${D1_NET_SELF:-}" ]] && min=1
    [[ "${D1_PLAYER_NAME:-}" =~ ^[A-Za-z0-9_-]{$min,16}$ ]] && npid="$D1_PLAYER_NAME"
    update_users_json "$npid" >/dev/null || say "note: the Guardian name could not be set in users.json"
}

hosted_cleanup() { # stops what hosted started, by exact PID; the root relays by PID and by their exact command line
    trap - EXIT INT TERM HUP
    local p
    say "stopping: ${pids[*]:-}"
    for p in ${pids[@]+"${pids[@]}"}; do [[ -n "$p" ]] && kill "$p" 2>/dev/null || true; done
    stop_root_relays
    for p in ${root_pids[@]+"${root_pids[@]}"}; do [[ -n "$p" ]] && sudo kill "$p" 2>/dev/null || true; done
    sudo pkill -f "socat TCP-LISTEN:(80|443),bind=$HOST_IP,reuseaddr,fork TCP:$HOST_IP:200(80|43)" 2>/dev/null || true
    sleep 1
    for p in ${pids[@]+"${pids[@]}"}; do [[ -n "$p" ]] && kill -9 "$p" 2>/dev/null || true; done
    return_keys
    [[ -z "$out" ]] || say "run folder: $out"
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
# "d1-relay: moved P=Q" lines (before `ready`): sets MOVED_PORTS and says each one.
take_moved_ports() { # $1 = the run folder
    local m
    MOVED_PORTS=''
    for m in $(sed -n 's/^d1-relay: moved \([0-9]\{1,5\}=[0-9]\{1,5\}\)[[:space:]]*$/\1/p' "$1/relay.log" 2>/dev/null); do
        say "port ${m%=*} is used by another program; Destiny uses ${m#*=} instead"
        MOVED_PORTS="${MOVED_PORTS:+$MOVED_PORTS,}$m"
    done
}
TOGETHER_UNSUPPORTED="Our servers can't do Play together yet. Try again later."

cmd_hosted() { # $1 = orbit | mission1 | tower | together, $2 = an activity index (mission1 only)
    set +x
    need D1_GAME; need D1_SRC; need D1_EMU
    check_macos
    check_drives
    check_version
    local session="${1:-orbit}" activity="${2:-}" bin; bin="$(bin_dir)"
    # tower: on our servers the Tower is Mission 1's own start; the hosted set plays it and goes on to the Tower (relay --session tower).
    # together: what the launcher's Play starts, an Orbit session in the shared server set (the relay's --session together).
    case "$session" in orbit|mission1|tower|together) ;; *) die "hosted plays orbit, mission1, tower or together" ;; esac
    if [[ -n "$activity" ]]; then
        [[ "$session" == mission1 && "$activity" =~ ^[0-9]+$ ]] && (( activity >= 1 && activity <= 65535 )) ||
            die "an activity index (1-65535, tools/launcher/activities.tsv) goes only with: hosted mission1 INDEX"
    fi
    [[ -f "$PATCH" ]] || die "missing $PATCH: run d1-mac.sh prepare hosted"
    [[ -x "$bin/d1-relay" ]] || die "missing $bin/d1-relay: cd $D1_SRC/ps4/d1-server && cargo build --release"
    [[ -x "$D1_EMU/shadps4" ]] || die "no emulator at $D1_EMU/shadps4: build the emulator (branch d1)"

    # The secret is only checked for being there: it is never printed, logged or copied; the relay gets the file's path.
    local keyfile="" f key1
    for f in "$CONF_DIR/tester-key.txt" "$CONF_DIR/tester-key"; do [[ -f "$f" ]] && { keyfile="$f"; break; }; done
    [[ -n "$keyfile" ]] || keyfile="$CONF_DIR/tester-key.txt"
    f="$HERE/d1_identity.py"; [[ -f "$f" ]] || f="$HERE/../linux/d1_identity.py"
    python3 -I "$f" "$keyfile" || die "no Guardian on this PC yet"   # none saved: it gets one of its own
    IFS= read -r key1 < "$keyfile" || true
    [[ -n "${key1//[[:space:]]/}" ]] || die "the sign-in file is empty: $keyfile"
    unset key1
    [[ "$(stat -f %Lp "$keyfile" 2>/dev/null)" =~ ^[0-7]00$ ]] || say "NOTE: $keyfile can be read by other users: chmod 600 it"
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
        id="$(uuidgen | tr 'A-F' 'a-f')"
        mkdir -p "$CONF_DIR"; printf '%s\n' "$id" > "$idfile"
    fi
    for rel in "$D1_SRC/RELEASE.txt" "$HERE/../RELEASE.txt"; do
        if [[ -f "$rel" ]]; then release="$(head -n 1 "$rel" | sed -n 's/.*tester release \([^[:space:]]*\).*/\1/p')"; break; fi
    done

    choose_net || exit 1
    if [[ "$NET" == lab ]]; then
        has_lab || die "$LAB_IP is not on lo0: run d1-mac.sh net-up"
        has_hosts || die "hosts redirects missing: run d1-mac.sh net-up"
    else
        has_contained || die "$CONTAINED_HOST is not on lo0 (macOS carries only 127.0.0.1 there): run d1-mac.sh net-up"
    fi
    if (( RELAY80 )); then
        command -v socat >/dev/null || die "socat is needed for the port 80/443 relays: brew install socat"
        system_auth || say "sudo is needed for the two port relays (80 and 443 need root on macOS):"
        sudo -v || die "sudo refused"
    fi
    if pgrep -x shadps4 >/dev/null || pgrep -x d1-relay >/dev/null; then
        die "a game or relay is already running (close the game window and wait a few seconds)"
    fi
    if (( RELAY80 )); then   # leftovers of an earlier hosted run that ended without its cleanup: this project's own relays only
        if pgrep -f "socat TCP-LISTEN:(80|443),bind=$HOST_IP,reuseaddr,fork TCP:$HOST_IP:200(80|43)" >/dev/null; then
            sudo pkill -9 -f "socat TCP-LISTEN:(80|443),bind=$HOST_IP,reuseaddr,fork TCP:$HOST_IP:200(80|43)" 2>/dev/null || true   # -9: a relay run by root was seen to outlive a plain kill
            root_commit "Project Tiger wants to stop what an earlier game left running."
        fi
    fi

    out="$D1_DATA/runs/$(date -u +%Y%m%d-%H%M%S)-hosted"; mkdir -p "$out"
    mkdir -p "$D1_DATA/staging"
    python3 -I "$HERE/d1-profile.py" "$D1_SRC/tools/launcher/session-base.env" "$out/profile" REPO="$D1_SRC" \
        FIXTURES="$D1_SRC/ps4/fixtures/56578" PROFILES="$D1_SRC/ps4/profiles" RUN="$out" BIN="$bin" STAGING="$D1_DATA/staging" \
        ROOT="$D1_DATA" TOOLS="$D1_DATA/tools" WORKSPACE="$D1_DATA" || die "the profile could not be read"
    trap hosted_cleanup EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    trap 'exit 129' HUP

    local _d1_relay_args=(client --url "$_d1_relay_url" --key-file "$keyfile" --install-id "$id" --release "$release" --session "$session")
    # The relay listens above 1024 for the guest's 80 and 443 (see choose_net). On the contained network its host side is 127.77.0.2
    # and the loopback side carries only the game's shadNet ports; the lab network's loopback side does too, as a program that is
    # not root cannot bind 127.0.0.1:80 or :443 here.
    _d1_relay_args+=(--low-port-offset "$LOW_PORT_OFFSET" --loop-ports 31313,31315)
    if [[ "$NET" == contained ]]; then _d1_relay_args+=(--lab-addr "$CONTAINED_HOST"); fi
    [[ -z "$activity" ]] || _d1_relay_args+=(--activity "$activity")
    # A port another program holds: the relay opens a free one instead, for an emulator that can be told. Not beside the socat
    # relays: they forward to the fixed 20080 and 20443.
    if [[ "$NET" == contained ]] && (( ! RELAY80 )) && emu_has D1_NET_MOVED_PORTS; then _d1_relay_args+=(--move-taken-ports); fi
    # The Discord status of a hosted session: the relay writes it into the file the emulator reads. Written with the Settings switch off too: the Crucible bots read it, and the game then tells Discord nothing (D1_DISCORD=0).
    local statusfile; statusfile="$(sed -n 's/^D1_DISCORD_STATUS_FILE=//p' "$out/profile/emulator.env" | tail -n 1)"
    # The address is on d1-relay's own command line and nowhere else.
    # The Settings switch "Connect straight to other players" (D1_LAUNCHER_DIRECT, on unless 0).
    local direct=1; [[ "${D1_LAUNCHER_DIRECT:-}" != 0 ]] || direct=0
    # a Mac goes on with another player's PC (docs/players-pcs-take-over.md), but doesn't run the servers for others
    D1_LAUNCHER_RELAY_API="$ask" D1_TAKEOVER_DIR="$D1_DATA/take-over" D1_DISCORD_STATUS_FILE="$statusfile" D1_DIRECT="$direct" "$bin/d1-relay" ${_d1_relay_args[@]+"${_d1_relay_args[@]}"} </dev/null >"$out/relay.log" 2>"$out/relay.err.log" & local relay=$!; pids+=("$relay")
    unset _d1_relay_url _d1_relay_args
    if (( RELAY80 )); then
        local r specs=()
        for r in "80 $((80 + LOW_PORT_OFFSET))" "443 $((443 + LOW_PORT_OFFSET))"; do
            set -- $r
            if system_auth; then specs+=("$HOST_IP $1 $2"); continue; fi
            sudo socat "TCP-LISTEN:$1,bind=$HOST_IP,reuseaddr,fork" "TCP:$HOST_IP:$2" </dev/null \
                >"$out/relay-$HOST_IP-$1.log" 2>&1 & root_pids+=($!)
        done
        ! system_auth || root_relays "${specs[@]}"
    fi
    say "connecting to our servers (the first start of a session can take a few minutes)..."
    local t=0 line="" bad="" waiting=""
    while (( t < 300 )); do
        line="$(grep -hE '^d1-relay: ready session=[^[:space:]]+ slot=[0-9]+[[:space:]]*$' "$out/relay.log" "$out/relay.err.log" 2>/dev/null | head -n 1 || true)"
        [[ -z "$line" ]] || break
        bad="$(grep -hE '^d1-relay: (refused: |cannot bind )' "$out/relay.log" "$out/relay.err.log" 2>/dev/null | head -n 1 || true)"
        if [[ -z "$bad" ]] && ! kill -0 "$relay" 2>/dev/null; then
            bad="d1-relay exited before it was ready"
        fi
        if [[ -n "$bad" ]]; then
            case "$bad" in
                *"refused: server full"*) say "Hosted servers: $bad"; say "The servers are full or being updated: wait a while and start again."; exit 75 ;;
                *"refused: unknown key"*) say "Hosted servers: $bad"; say "Our servers do not know the Guardian on this PC. Press Play in the launcher: it asks whether to sign in with Discord or to start new."; exit 76 ;;
                *"refused: unknown session"*) [[ "$session" != together ]] || die "$TOGETHER_UNSUPPORTED"; die "Hosted servers: $bad" ;;
                *"cannot bind"*) die "Hosted servers: $bad (is the address on lo0? run d1-mac.sh net-up)" ;;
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
        need_own_address "${peer%% *}"
        export D1_NET_SELF="${peer%% *}" D1_PLAYER_NAME="${peer#* }"    # the game's address there; the name it signs in as (set_npid)
    fi
    take_moved_ports "$out"
    say "relay ready (${line#d1-relay: ready }; network: $NET). Starting the game; press X at the title."
    start_emulator_hosted "$out" "$out/profile/emulator.env"
    if [[ "$NET" == contained ]]; then confirm_contained "$out"; fi
    watch_progress "$out/emulator.log"
    wait "$EMU_PID" || true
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
# The launcher's own key bindings (Settings, Keys) go into the emulator's input_config for this start; its own files come back at the end, or at the
# next start after a kill. Nothing happens without bindings, with the PC layout off.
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

start_emulator_hosted() {
    local run="$1" envfile="$2" patch
    patch="$(client_patch)"
    set_npid
    touch "$run/emu-started"
    apply_language
    lend_keys
    ( cd "$D1_EMU"
      apply_emu_env "$envfile"
      [[ "${D1_LAUNCHER_SERVERS:-}" == this-pc ]] || unset D1_TELEPORT      # the F10 teleport is for This PC only (from the settings file and the environment alike)
      export SDL_JOYSTICK_MFI="${SDL_JOYSTICK_MFI:-0}"   # see run: gamepads as HID devices
      native_emu_env
      for kv in ${D1_MAC_EMU_ENV:-}; do [[ "$kv" == *=* ]] && export "$kv"; done
      # On hosted servers it only plays the bots the server puts in a Crucible match (native/src/d1bots.c)
      unset D1_BOTS_PYTHON D1_BOTS_SCRIPT
      if emu_has D1_BOTS_SCRIPT; then
          export D1_BOTS_PYTHON=python3 D1_BOTS_SCRIPT="$D1_SRC/lab/crucible-bots/bodylab/matchbots.py" D1_BOTS_SERVER_FILL=1 D1_SHAD_LOG="$run/emulator.log"
      fi
      export D1_GUEST_IP="$LAB_IP"
      if [[ "$NET" == contained ]]; then
          # The emulator reads D1_NET_HOSTS as a plain path; it fails closed (refuses everything) on a bad value.
          export D1_NET_CONTAINED="$CONTAINED_HOST" D1_NET_HOSTS="$D1_SRC/tools/ps4_setup/d1-hosts.txt"
          if (( EMU_OFFSET > 0 )); then export D1_NET_LOW_PORT_OFFSET="$EMU_OFFSET"; else unset D1_NET_LOW_PORT_OFFSET; fi
      else
          unset D1_NET_CONTAINED D1_NET_HOSTS D1_NET_LOW_PORT_OFFSET
      fi
      if [[ -n "${MOVED_PORTS:-}" ]]; then export D1_NET_MOVED_PORTS="$MOVED_PORTS"; else unset D1_NET_MOVED_PORTS; fi
      env | grep -E '^(D1_|VK_|SDL_)' | grep -Ev '^(D1_PLAYER_NAME|D1_NET_SELF)=' | sort > "$run/emulator-environment.txt"
      exec ./shadps4 --show-fps -p "$patch" -g "$D1_GAME/eboot.bin" ) \
        >"$run/emulator.log" 2>&1 &
    EMU_PID=$!
    pids+=("$EMU_PID")
}

# The emulator's processor time so far in 1/100 s ("1:02.50" from ps); 0 when it cannot be read.
emu_cpu() { # $1 = its pid
    { LC_ALL=C ps -o time= -p "$1" 2>/dev/null || true; } | LC_ALL=C awk -F: '{ for (i = 1; i <= NF; i++) n = n * 60 + $i } END { printf "%d\n", n * 100 }'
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
    local start=$SECONDS deadline=120 look=10 said=0 work cpu=0 disk=0 c
    local want="D1 contained network: ${LAB_IP//./\\.} -> ${CONTAINED_HOST//./\\.}([^0-9]|\$)"
    while :; do
        if grep -qE "$want" "$run/emulator.log" 2>/dev/null ||
           { [[ "$log" -nt "$run/emu-started" ]] && grep -qE "$want" "$log" 2>/dev/null; }; then
            say "ok: the emulator confirms its contained network ($LAB_IP -> $CONTAINED_HOST)"; return 0
        fi
        kill -0 "$EMU_PID" 2>/dev/null || die "the emulator exited before it confirmed its contained network; see $run/emulator.log"
        t=$(( SECONDS - start ))
        # macOS has no cheap read counter: the state U (waiting for the disk), looked at every second, stands for reading.
        [[ "$(ps -o state= -p "$EMU_PID" 2>/dev/null || true)" != *U* ]] || disk=1
        if (( t >= look )); then
            look=$(( t + 10 ))
            c="$(emu_cpu "$EMU_PID")"
            work=0; (( c - cpu >= 100 || disk )) && work=1
            cpu=$c disk=0
            deadline="$(busy_deadline "$deadline" "$t" "$work")"
            if (( deadline > 120 && ! said )); then said=1; say "the emulator is still preparing its graphics"; fi
        fi
        (( t < deadline )) || break
        sleep 1
    done
    kill "$EMU_PID" 2>/dev/null || true
    die "the emulator did not confirm its contained network in $t s and was stopped; see $run/emulator.log"
}

# Progress as the game logs it, polled (no tail -F, so no orphan to clean up).
watch_progress() { # $1 = emulator log
    ( local n=0 m
      while kill -0 "$EMU_PID" 2>/dev/null; do
          m="$(wc -l < "$1" 2>/dev/null | tr -d ' ' || echo 0)"
          if (( m > n )); then tail -n +$((n + 1)) "$1" | grep -oE "(Entering state '[^']*'|for reason 'error\.[a-z_]+')" || true; n="$m"; fi
          sleep 2
      done ) &
    pids+=($!)
}

cmd_perfcheck() {
    local pid run rep
    need D1_EMU
    pid="$(pgrep -x shadps4 | head -n 1)" || die "the game is not running: start it with run, get into the mission, then run perfcheck from a second Terminal tab"
    run="$(ls -dt "$D1_DATA"/runs/*/ 2>/dev/null | head -n 1)"; run="${run%/}"
    [[ -n "$run" ]] || die "no run folder under $D1_DATA/runs"
    rep="$run/perfcheck-$(date +%H%M%S).txt"
    say "measuring for about 15 s; keep playing (move around) while it runs..."
    { set +e +o pipefail
        echo "# builds (both should be release builds)"
        echo "shadps4: $(grep -E '^CMAKE_BUILD_TYPE' "$D1_EMU/CMakeCache.txt" 2>/dev/null || echo 'no CMakeCache.txt next to it') / $(lipo -archs "$D1_EMU/shadps4" 2>/dev/null)"
        find "$D1_EMU" -name intro-buildoptions.json -path '*kosmickrisp*' 2>/dev/null | head -n 1 | while read -r j; do
            python3 -I -c 'import json,sys; o={x["name"]:x["value"] for x in json.load(open(sys.argv[1]))}; print("KosmicKrisp (Mesa):", {k:o.get(k) for k in ("buildtype","optimization","debug","b_ndebug")})' "$j"
        done
        echo "Vulkan driver file: $(lipo -archs "$D1_EMU/libvulkan_kosmickrisp.dylib" 2>/dev/null)"
        echo "# GPU / driver lines from the log"
        grep -iE "kosmickrisp|Apple M[0-9]|Vulkan (instance|device|api)" "$run/emulator.log" | head -n 6 | cut -c1-200
        echo "# hitch watchdog (EU fix): $(grep -m1 -oE 'D1 hitch detector: [^;]*' "$run/emulator.log" || echo 'no line yet')"
        echo "# power"
        pmset -g | grep -iE "lowpowermode|powermode"; pmset -g batt | head -n 2; pmset -g therm | grep -i limit
        echo "# busiest processes (%CPU: 100 = one core)"
        ps -A -o pid,%cpu,rss,comm -r | head -n 10
        echo "# shadps4 threads above 3% of a core"
        ps -M -p "$pid" | awk 'NR==1{print; next} {for(i=1;i<=NF;i++) if($i ~ /^[0-9]+\.[0-9]+$/){ if($i+0>=3) print; break }}'
        echo "# log volume"
        local a b
        a=$(stat -f %z "$run/emulator.log"); sleep 5; b=$(stat -f %z "$run/emulator.log")
        echo "emulator output: $(( (b - a) / 5 )) bytes/s ($(( b / 1048576 )) MB so far); shadPS4 log folder: $(du -sh "$EMU_USER/log" 2>/dev/null | cut -f1)"
        echo "most frequent lines in the last 2000:"
        tail -n 2000 "$run/emulator.log" | sed -E 's/^\[[^]]*\] *//; s/[0-9a-fx]{4,}/#/g' | cut -c1-110 | sort | uniq -c | sort -rn | head -n 8
        echo "# draw stats (only with D1_MAC_EMU_ENV=\"D1_DRAW_STATS=1\")"
        grep -E "D1 (draw|frame split|draw phases|guest faults)" "$run/emulator.log" | tail -n 8 | cut -c1-400
        echo "# where shadps4's time goes (sample, 5 s; heaviest call stacks first)"
        if sample "$pid" 5 -file "$run/sample.txt" >/dev/null 2>&1; then
            awk '/Sort by top of stack/{f=1} f' "$run/sample.txt" | head -n 30
            echo "(full call tree: $run/sample.txt)"
        else
            echo "sample could not attach (run it as: sudo sample $pid 5 -file sample.txt)"
        fi
    } 2>&1 | tee "$rep"
    say "saved: $rep"
}

cmd_status() {
    has_lab && say "lab address: $LAB_IP on lo0" || say "lab address: not set"
    has_contained && say "contained network host side: $CONTAINED_HOST on lo0" || say "contained network host side: $CONTAINED_HOST not set (run net-up; hosted needs it)"
    has_hosts && say "hosts redirects: present" || say "hosts redirects: missing"
    [[ -s "$PF_TOKEN" ]] && say "old pf rule: STILL ACTIVE (run net-up to remove it)" || say "old pf rule: none (good)"
    command -v socat >/dev/null && say "socat: installed" || say "socat: missing (brew install socat)"
    for f in "$ELF" "$MANIFEST" "$PATCH"; do [[ -f "$f" ]] && say "ok: $f" || say "missing: $f"; done
    if [[ -n "${D1_EMU:-}" && -f "$D1_EMU/shadps4" ]]; then
        choose_net 2>/dev/null || true
        say "emulator: $D1_EMU/shadps4; network for hosted: $NET$( (( EMU_OFFSET > 0 )) && echo ", ports 80/443 at +$EMU_OFFSET" )"
    fi
    local kf="missing"; for f in "$CONF_DIR/tester-key.txt" "$CONF_DIR/tester-key"; do [[ -s "$f" ]] && kf="present"; done
    local ru="asked of the project's API"; [[ -n "$(read_relay_url)" ]] && ru="set in launcher.env"   # only whether it is there, never its value
    say "hosted play: sign-in $kf; relay address $ru; d1-relay $( [[ -n "${D1_SRC:-}" && -x "$(bin_dir)/d1-relay" ]] && echo built || echo "not built" )"
    local a p
    for a in "$LAB_IP" 127.0.0.1; do for p in 80 443 8080 8443 31313 31315 32556; do
        port_up "$a" "$p" && say "listening: $a:$p"
    done; done; true
}

# What tools/item_manager/item_manager.py needs to find this script's runs and the game's data (the launcher's Items button reads it;
# by hand: env $(d1-mac.sh items-env) python3 tools/item_manager/item_manager.py). Only KEY=VALUE lines, nothing secret.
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

# Where the This PC servers keep the Guardian: the session's profile D1_STORE_DIR (an empty one unsets it), else the environment's, else the
# responder's default. The launcher's "Start over on This PC" (as d1-linux.sh store-dir).
cmd_store_dir() {
    need D1_SRC
    local tmp dir="" found=0 kv profile
    case "${1:-orbit}" in
        orbit) profile="$D1_SRC/tools/launcher/session-base.env" ;; mission1) profile="$HERE/mission1.env" ;; *) die "store-dir: orbit or mission1" ;;
    esac
    tmp="$(mktemp -d)"
    python3 -I "$HERE/d1-profile.py" "$profile" "$tmp/profile" REPO="$D1_SRC" FIXTURES="$D1_SRC/ps4/fixtures/56578" PROFILES="$D1_SRC/ps4/profiles" RUN="$tmp" \
        BIN="$(bin_dir)" STAGING="$D1_DATA/staging" ROOT="$D1_DATA" TOOLS="$D1_DATA/tools" WORKSPACE="$D1_DATA" >/dev/null || { rm -rf "$tmp"; die "the profile could not be read"; }
    while IFS= read -r kv; do
        if [[ "${kv%%=*}" == D1_STORE_DIR ]]; then found=1; dir="${kv#*=}"; dir="${dir%$'\r'}"; fi
    done < "$tmp/profile/server.env"
    rm -rf "$tmp"
    (( found )) || dir="${D1_STORE_DIR:-}"
    printf '%s\n' "${dir:-$(d1_folder "$HOME/.project-tiger" "$HOME/.d1reimagined")/player-store}"
}

# Exit 0 when a This PC session is running, from any source (its servers), else 1.
cmd_running() {
    local p
    for p in d1-responder shadnet-server d1-activity-host; do if pgrep -x "$p" >/dev/null 2>&1; then exit 0; fi; done
    exit 1
}

case "${1:-}" in
    prepare) cmd_prepare "${2:-}" ;; net-up) cmd_net_up ;; net-down) cmd_net_down ;;
    config) cmd_config ;; run) cmd_run "${2:-}" "${3:-}" ;; hosted) cmd_hosted "${2:-orbit}" "${3:-}" ;; status) cmd_status ;; pre-start) cmd_pre_start ;;
    tune) cmd_tune "${2:-show}" "${3:-}" ;; perfcheck) cmd_perfcheck ;;
    store-dir) cmd_store_dir "${2:-}" ;; running) cmd_running ;; items-env) cmd_items_env ;;
    *) sed -n '3,28p' "$0"; exit 2 ;;
esac
