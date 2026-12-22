#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Run d1native in place of the emulator from Project Tiger's linux/d1-linux.sh (This PC mode):
#
#   D1_EMU_BIN=/path/to/d1native/d1native-emu.sh  /path/to/project-tiger-source/linux/d1-linux.sh run
#
# d1-linux.sh starts the servers, then runs this script as "<emulator> --show-fps -p PATCH -g GAME/eboot.bin".
# We take the client patch and the game folder from that and start d1native on the update folder,
# with the base game as D1_BASE. Its output lands in the run folder's emulator.log.
here="$(cd "$(dirname "$0")" && pwd)"
# d1-linux.sh exports the shadPS4 profile after the native launcher clears
# linux.env. Keep its clock patch, but let settings.ini choose the display cap.
unset D1_FPS
patch=""; game=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        -p) patch="$2"; shift 2 ;;
        -g) game="$2"; shift 2 ;;
        *) shift ;;
    esac
done
base="$(dirname "$game")"
upd="${D1_UPDATE:-$base-UPDATE}"
[[ -f "$upd/eboot.bin" ]] || upd="$base"
export D1_BASE="$base" D1_PATCHES="${D1_NATIVE_PATCHES:-$patch}"
# The Guardian name: the servers key the account on it, so use the one the launcher gives the emulator.
# D1_PLAYER_NAME (linux.env / the launcher), else user 1000's shadnet_npid in the emulator's users.json.
if [[ -z "${D1_USER_NAME:-}" ]]; then
    if [[ "${D1_PLAYER_NAME:-}" =~ ^[A-Za-z0-9_-]{3,16}$ ]]; then
        export D1_USER_NAME="$D1_PLAYER_NAME" D1_USER_NAME_FROM="D1_PLAYER_NAME"
    else
        for uj in "${D1_EMU:+$D1_EMU/user/users.json}" "${XDG_DATA_HOME:-$HOME/.local/share}/shadPS4/users.json"; do
            [[ -n "$uj" && -f "$uj" ]] || continue
            n="$(python3 -I -c 'import json,sys
for e in json.load(open(sys.argv[1])).get("Users",{}).get("user",[]):
    if e.get("user_id")==1000 and e.get("shadnet_npid"): print(e["shadnet_npid"]); break' "$uj" 2>/dev/null)"
            if [[ "$n" =~ ^[A-Za-z0-9_-]{3,16}$ ]]; then export D1_USER_NAME="$n" D1_USER_NAME_FROM="the emulator's users.json"; break; fi
        done
    fi
else
    export D1_USER_NAME_FROM="D1_USER_NAME"
fi
# not built (a fresh copy of the folder, or after "make clean")? build it now, with readable names
# if the emulator source is next to this project
if [[ ! -x "$here/d1native" ]]; then
    names=""
    for n in "${D1_NATIVE_NAMES:-}" "$HOME/Projects/project-tiger-shadps4/src/core/aerolib/aerolib.inl" \
             "$here/../../project-tiger-shadps4/src/core/aerolib/aerolib.inl"; do
        [[ -n "$n" && -f "$n" ]] && { names="$n"; break; }
    done
    echo "d1native-emu: d1native is not built in $here; building it now"
    make -C "$here" ${names:+NAMES="$names"} || { echo "d1native-emu: the build failed (see above)"; exit 1; }
fi
echo "d1native-emu: game $upd (base $base), patch ${D1_PATCHES:-none}, guest IP ${D1_GUEST_IP:-10.77.0.2}"
# Only wrap the client. An outer gamemoderun may already have added the
# library by name or path to the space- or colon-separated preload list.
gamemode_preload='(^|[/:[:space:]])libgamemodeauto\.so(\.[0-9]+)*($|[:[:space:]])'
if [[ ${D1_GAMEMODE:-1} != 0 && ! ${LD_PRELOAD:-} =~ $gamemode_preload ]]; then
    if runner="$(type -P gamemoderun)" && [[ -x "$runner" ]]; then
        echo "d1native-emu: requesting GameMode via gamemoderun"
        exec "$runner" "$here/d1native" "$upd"
    fi
    echo "d1native-emu: gamemoderun unavailable, continuing without GameMode"
fi
exec "$here/d1native" "$upd"
