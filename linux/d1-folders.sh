#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright 2026 Project Tiger contributors
# The folders the Linux and macOS launchers keep: which one is used, and the one-time move from the old names.
# Sourced by d1-linux.sh, d1-mac.sh and Play-macOS.command; run directly (the Python launchers) it only moves.
# Also test_guardian and mission_scripts, which both runners call. Works with bash 3.2 under set -euo pipefail.

# A relative XDG folder is ignored, as the XDG spec says.
for _d1v in XDG_CONFIG_HOME XDG_DATA_HOME; do [[ -z "${!_d1v:-}" || "${!_d1v}" == /* ]] || unset "$_d1v"; done; unset _d1v

# A folder that can be opened: not a file, not a link that leads nowhere.
d1_usable() { [[ -d "$1" && -r "$1" && -x "$1" ]]; }
# d1_ours OLD NEW: OLD is a link whose target is exactly NEW, as d1_move_folder makes it.
d1_ours() { [[ -L "$1" && "$(readlink "$1")" == "$2" ]]; }
# d1_folder NEW OLD: NEW if it can be opened, else OLD if anything is there (also a link that leads nowhere today, unless it is our own),
# else NEW (tools/ps4_setup/d1paths.py user_folder, tests/folder_states.txt).
d1_folder() { if d1_usable "$1" || [[ ! -e "$2" && ! -L "$2" ]] || d1_ours "$2" "$1"; then printf '%s\n' "$1"; else printf '%s\n' "$2"; fi; }

d1_device() { stat -c %d "$1" 2>/dev/null || stat -f %d "$1" 2>/dev/null || true; }
d1_link() { [[ ! -e "$2" && ! -L "$2" ]] && ln -s "$1" "$2" 2>/dev/null; }  # never into a folder that appeared there

# Renames OLD to NEW and leaves a link at OLD, so saved paths and an older launcher keep working on the same data. Only a rename on one
# drive: nothing is copied, merged or deleted. An OLD that is itself a link (or another drive's mount point) stays as it is.
# Without an OLD the link is made all the same (at every start), so a move cut short before it and a new player's data are found by an
# older launcher too; with "make" a new player gets the NEW folder for it.
d1_move_folder() { # OLD NEW [make]
    local old="$1" new="$2" parent
    if d1_ours "$old" "$new"; then [[ -e "$new" || -L "$new" ]] || mkdir -p "$new" 2>/dev/null || true; return 0; fi
    if [[ ! -e "$old" && ! -L "$old" ]]; then
        [[ -e "$new" || -L "$new" || "${3:-}" != make ]] || mkdir -p "$new" 2>/dev/null || return 0
        if d1_usable "$new" && mkdir -p "$(dirname "$old")" 2>/dev/null && d1_link "$new" "$old"; then d1_moved+=("left a link at $old to $new"); fi
        return 0
    fi
    [[ -d "$old" && ! -L "$old" ]] || return 0
    if [[ -e "$new" || -L "$new" ]]; then
        if d1_usable "$new"; then d1_moved+=("both $old and $new exist: $new is used, $old is left as it is")
        else d1_moved+=("$new is not a folder that can be opened, so $old stays in use"); fi
        return 0
    fi
    parent="$(dirname "$new")"
    if ! mkdir -p "$parent" 2>/dev/null || [[ "$(d1_device "$old")" != "$(d1_device "$parent/.")" ]] || [[ -L "$old" || -e "$new" || -L "$new" ]] || ! mv "$old" "$new" 2>/dev/null; then
        d1_moved+=("$old could not be moved, so it stays in use")
    elif d1_link "$new" "$old"; then
        d1_moved+=("moved $old to $new and left a link at the old name")
    elif [[ ! -e "$old" && ! -L "$old" ]] && mv "$new" "$old" 2>/dev/null; then
        d1_moved+=("$old could not be linked, so it stays in use")
    else
        d1_moved+=("moved $old to $new; no link could be left at the old name")
    fi
}

d1_move_old_folders() {
    local share="${XDG_DATA_HOME:-${HOME:-}/.local/share}" data base log line
    # Not as another user (sudo): the folders would end up owned by it. Not under Git Bash: its ln copies instead of linking.
    [[ -n "${HOME:-}" && -O "$HOME" && "${OSTYPE:-}" != msys* && "${OSTYPE:-}" != cygwin* ]] || return 0
    # Two launchers at once: one moves, the other waits a few seconds at most and then uses what d1_folder finds. A lock left by a
    # killed run is removed after two minutes, for the next start.
    local lock="$HOME/.project-tiger.lock" tries=0
    while ! mkdir "$lock" 2>/dev/null; do
        if [[ -n "$(find "$lock" -maxdepth 0 -mmin +2 2>/dev/null)" ]]; then rmdir "$lock" 2>/dev/null || true; return 0; fi
        [[ -d "$lock" && $tries -lt 5 ]] || return 0
        tries=$((tries + 1)); sleep 1
    done
    d1_moved=()
    for base in "$HOME/.config" "${XDG_CONFIG_HOME:-}"; do
        [[ -z "$base" ]] || d1_move_folder "$base/d1reimagined" "$base/ProjectTiger" make
    done
    data="$share"; [[ "${OSTYPE:-}" != darwin* ]] || data="$HOME/Library/Application Support"
    d1_move_folder "$data/D1Reimagined" "$data/ProjectTiger/data" make
    [[ "$share" == "$HOME/.local/share" ]] || d1_move_folder "$HOME/.local/share/d1reimagined" "$HOME/.local/share/ProjectTiger/launcher"
    d1_move_folder "$share/d1reimagined" "$share/ProjectTiger/launcher" make
    d1_move_folder "$HOME/.d1reimagined" "$HOME/.project-tiger" make
    rmdir "$lock" 2>/dev/null || true
    [[ ${#d1_moved[@]} -gt 0 ]] || return 0
    # The launcher's event log; each thing is written once.
    log="$(d1_folder "$share/ProjectTiger/launcher" "$share/d1reimagined")"
    mkdir -p "$log" 2>/dev/null || return 0
    log="$log/launcher-events.log"
    for line in "${d1_moved[@]}"; do
        grep -qF -- "$line" "$log" 2>/dev/null && continue
        printf 'folders: %s\n' "$line" >&2
        printf '%s %s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ)" "$line" >>"$log" || true
    done
}

# This PC has one set of Guardians. A player who only has the one of the former Test choice goes on with a copy of it: their Test folder
# stays as it is. Not after "Start over" (it leaves player-store.<time>): that player wants a new one.
test_guardian() {
    local s; s="$(d1_folder "$HOME/.project-tiger" "$HOME/.d1reimagined")/player-store"
    ! compgen -G "$s/account-*.json" >/dev/null && ! compgen -G "$s.*" >/dev/null && compgen -G "$s-test/account-*.json" >/dev/null || return 0
    if mkdir -p "$s" && cp -Rp "$s-test/." "$s/"; then echo "Your Test Guardian on This PC is now your Guardian here."
    else rm -f "$s"/account-*.json; echo "Your Test Guardian on This PC could not be copied; it is still in $s-test."; fi
}

# mission_scripts PROFILE FOLDER NODE [OPTION ...]: reads the mission rows from the player's copy when needed and writes FOLDER/this-pc.env, PROFILE with
# the mission scripts on (tools/ps4_setup/d1-this-pc-scripts.py). Returns 1, after a line that says why, when they stay off.
mission_scripts() {
    local rc=0
    D1_SANDBOX_DATA="$D1_DATA/sandbox" python3 -I "$D1_SRC/tools/ps4_setup/d1-this-pc-scripts.py" --node "${D1_NODE:-$3}" --run "$2" \
        --game "$D1_GAME" "--update=${D1_UPDATE:-}" --out "$2/mission-scripts.env" "${@:4}" || rc=$?
    if [[ $rc != 0 ]]; then
        [[ $rc == 3 ]] || echo "Mission scripts: off for this session. Their setup stopped (exit $rc)."   # 3: it said why itself
        return 1
    fi
    { printf '@include %s\n' "$1"; cat "$2/mission-scripts.env"; } > "$2/this-pc.env"
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    set -euo pipefail
    d1_move_old_folders
fi
