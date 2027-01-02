#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Play-macOS.command: double-click to start Project Tiger on a Mac with an Apple chip and macOS 26 or newer.
# A small menu around macos/d1-mac.sh: your game folder once, then play on our servers (the VPS).
# Nothing here prints or logs your sign-in or the servers' address.
set +x
ROOT="$(cd "$(dirname "$0")" && pwd)"
SH="$ROOT/macos/d1-mac.sh"
[[ -f "$SH" ]] || SH="$ROOT/d1-mac.sh"   # started from inside macos/
# The folders under their new names (moved from the old ones once), before anything is read from them.
FOLDERS="$(dirname "$SH")/d1-folders.sh"; [[ -f "$FOLDERS" ]] || FOLDERS="$(dirname "$SH")/../linux/d1-folders.sh"
. "$FOLDERS"; d1_move_old_folders
CONF_DIR="$(d1_folder "$HOME/.config/ProjectTiger" "$HOME/.config/d1reimagined")"
CONF="$CONF_DIR/mac.env"
KEY="$CONF_DIR/tester-key.txt"; [[ -f "$KEY" || ! -f "$CONF_DIR/tester-key" ]] || KEY="$CONF_DIR/tester-key"
WHO="$(dirname "$SH")/d1_identity.py"; [[ -f "$WHO" ]] || WHO="$(dirname "$SH")/../linux/d1_identity.py"
# A downloaded zip is quarantined; the program inside is not signed. Clear the mark on this folder (harmless when it is not set).
xattr -dr com.apple.quarantine "$ROOT" 2>/dev/null || true
cd "$ROOT" || exit 1
say() { printf '%s\n' "$*"; }
pause() { read -r -p "Press Return to go back to the menu. " _; }

if [[ "$(uname -s)" != Darwin ]]; then say "This starter is for macOS."; exit 1; fi
# An x86_64 emulator runs through Rosetta 2; an arm64 one does not need it (an Intel Mac passes this test; d1-mac.sh refuses it at Play)
EMU="$ROOT/bin/macos/shadps4"
if ! lipo -archs "$EMU" 2>/dev/null | grep -qw arm64 && ! arch -x86_64 /usr/bin/true 2>/dev/null; then
    say "Installing Rosetta 2 (the emulator needs it; it asks for your password once)..."
    softwareupdate --install-rosetta --agree-to-license || say "Rosetta 2 did not install. Later: softwareupdate --install-rosetta --agree-to-license"
fi

# The same launcher window as Windows and Linux (the React screen in Qt's web engine); the text menu below is the fallback without it.
LAUNCHER="$ROOT/macos/d1-launcher.py"; [[ -f "$LAUNCHER" ]] || LAUNCHER="$ROOT/d1-launcher.py"
BOOT="$(dirname "$LAUNCHER")/d1-bootstrap.sh"
if [[ -f "$LAUNCHER" && -f "$BOOT" ]]; then
    bash "$BOOT" "$LAUNCHER" "$@"        # installs Python and the window's libraries by itself, then starts it (returns only on a failure)
    say "The launcher window could not start. Until it does, this text menu does the same things."
fi

have_game() { grep -q '^D1_GAME=' "$CONF" 2>/dev/null || [[ -n "${D1_GAME:-}" ]]; }
set_game() {
    say "Drag your decrypted Destiny dump folder (the one holding eboot.bin and sce_sys) into this window, then press Return."
    read -r -p "Game folder: " g
    g="${g%\"}"; g="${g#\"}"; g="${g%\'}"; g="${g#\'}"; g="${g%% }"; g="${g//\\ / }"
    [[ -f "$g/eboot.bin" ]] || { say "No eboot.bin in that folder."; return 1; }
    mkdir -p "$CONF_DIR"; touch "$CONF"
    grep -v '^D1_GAME=' "$CONF" > "$CONF.new" || true
    printf 'D1_GAME=%q\n' "$g" >> "$CONF.new"; mv "$CONF.new" "$CONF"
    say "Saved."
}
need_setup() {
    have_game || set_game
}
play() { # $1.. = arguments of: d1-mac.sh hosted
    need_setup || { pause; return; }
    local out rc re='d1-mac: Drive (.+) is almost full: .* there (for its data|to run)\.'
    out="$("$SH" pre-start 2>&1)"; rc=$?
    say "$out"
    [[ "$out" != *"-> ok"* ]] || unset D1_DRIVE_ANYWAY
    # a drive is almost full: the next Play starts anyway, for that one
    if (( rc == 77 )) && [[ "$out" =~ $re ]]; then export D1_DRIVE_ANYWAY="${D1_DRIVE_ANYWAY:-;}${BASH_REMATCH[1]}|${BASH_REMATCH[2]};"; fi
    (( rc != 0 )) || "$SH" hosted "$@"
    pause
}

while true; do
    clear 2>/dev/null || true
    say "Project Tiger (macOS)"
    say ""
    say "  1) Play on our servers"
    say "  2) First-time setup (once): prepare, network, emulator settings"
    say "  3) Set the game folder"
    say "  4) Project Tiger account (only to play your Guardian on another PC too)"
    say "  5) Start new: another Guardian on this Mac"
    say "  6) Status"
    say "  q) Quit"
    read -r -p "> " c
    case "$c" in
        1) play together ;;
        2) need_setup && { "$SH" prepare hosted && "$SH" net-up && "$SH" config; }; pause ;;
        3) set_game; pause ;;
        4) python3 -I "$WHO" "$KEY" account; pause ;;
        5) python3 -I "$WHO" "$KEY" new; pause ;;
        6) "$SH" status; pause ;;
        q|Q) exit 0 ;;
    esac
done
