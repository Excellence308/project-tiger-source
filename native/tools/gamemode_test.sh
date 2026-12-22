#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Exercise the launcher with no game, installed GameMode or session bus.
set -eu
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/client dir" "$tmp/game dir-UPDATE" "$tmp/bin"
cp "$(dirname "$0")/../d1native-emu.sh" "$tmp/client dir/"
touch "$tmp/game dir-UPDATE/eboot.bin"
for tool in bash dirname; do ln -s "$(type -P "$tool")" "$tmp/bin/$tool"; done

# Give ld.so inert libraries, even when the host has GameMode installed.
cc -shared -fPIC -x c /dev/null -o "$tmp/libgamemodeauto.so.0"
ln -s libgamemodeauto.so.0 "$tmp/libgamemodeauto.so"
ln -s libgamemodeauto.so.0 "$tmp/libgamemodeauto.so.backup"
cat > "$tmp/client dir/d1native" <<'EOF'
#!/bin/bash
set -eu
[[ $$ == "$expected_pid" && $# == 1 && $1 == "game dir-UPDATE" ]]
[[ $D1_BASE == "game dir" && $D1_PATCHES == "patch file" ]]
[[ ! -v D1_FPS && $D1_FPS60 == 1 ]]
[[ ${wrapped:-0} == "$expected_wrap" && $LD_PRELOAD == "$expected_preload" ]]
exit 42
EOF
chmod +x "$tmp/client dir/d1native"

check_launch() (
    cd "$tmp"
    expected_wrap="$1" preload="$2"
    shift 2
    # exec through env so the stand-in can check that the PID survived.
    exec env -i HOME="$tmp" PATH="$tmp/bin" LD_LIBRARY_PATH="$tmp" LD_PRELOAD="$preload" \
        D1_USER_NAME=test D1_FPS=60 D1_FPS60=1 expected_pid="$BASHPID" \
        expected_wrap="$expected_wrap" expected_preload="$preload" "$@" \
        "./client dir/d1native-emu.sh" --show-fps -p "patch file" -g "game dir/eboot.bin"
)
check_status() {
    local status=0
    check_launch "$@" || status=$?
    [[ $status == 42 ]] || { echo "launcher test failed ($status): $*" >&2; exit 1; }
}
check_status 0 ""
cat > "$tmp/bin/gamemoderun" <<'EOF'
#!/bin/bash
export wrapped=1
exec "$@"
EOF
chmod +x "$tmp/bin/gamemoderun"
check_status 1 ""
check_status 0 "" D1_GAMEMODE=0
check_status 0 "libgamemodeauto.so.0"
check_status 0 "libgamemodeauto.so.backup:./libgamemodeauto.so libgamemodeauto.so.backup"
check_status 1 "libgamemodeauto.so.backup"
echo "GameMode launcher tests passed"
