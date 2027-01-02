#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# make-linux-release.sh: turn a Windows tester release into the Linux release zip.
#
#   make-linux-release.sh --base <release folder or .zip> --servers <dir> --appimage <file> [--out <zip>]
#
#   --base      the normal (Windows) release. Everything in it is kept except the Windows-only parts.
#   --servers   Linux builds of d1-activity-host, d1-link, d1-oracle, d1-pkg, d1-relay, d1-responder, shadnet-server
#   --appimage  the shadPS4 AppImage built from this repository's emulator/
#   --linux-src folder with d1-linux.sh, d1-folders.sh, d1-launcher.py, d1_identity.py and d1_ui_bridge.py (default: the folder this script is in)
#   --ui-dist   the built launcher screen (tools/launcher/ui: npm ci && npm run build, its dist folder): the same React UI the Windows
#               launcher shows. Required unless --allow-missing; it goes to linux/ui/.
#   --emulator-commit the commit the AppImage was built from; it must be the one the base's RELEASE.txt names
#                     ("Emulator commit ...: <sha>"), and it goes into the "Linux build" line
#   --native    d1native built from native/ of the base's source commit (needs --native-commit); it goes to native/d1native, with
#               native/d1native.release naming that commit, and so does libd1fsr3.so (FSR 3.1) when it lies beside it. Required when the base has native/, unless --allow-missing.
#   --native-commit the commit --native was built from; it must be the one the base's RELEASE.txt names ("Source commit ...: <sha>")
#   --emulator-note   free text for a "Linux emulator" line (e.g. which release the AppImage came from)
#   --allow-missing   build a skeleton without servers or AppImage (for layout checks only; never publish it)
#
# Dropped from the base: Destiny.exe, bin/pwsh, bin/shadPS4, bin/servers/*.exe.
# Added: linux/ (d1-linux.sh, d1-folders.sh, d1-launcher.py, d1_identity.py, d1_ui_bridge.py, ui/), bin/linux/servers/, bin/linux/shadPS4.AppImage,
#        native/d1native + native/d1native.release, Play-Linux.sh, LINUX-RELEASE.md. RELEASE.txt gains a "Linux build" line (line 1 stays as it was,
#        because d1-linux.sh reads the release version from it). SHA256SUMS.txt is regenerated.
# No game files, keys or credentials are ever copied: the script refuses if it finds any.
# (help: lines 4-27)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
base=""; servers=""; appimage=""; out=""; lsrc="$HERE"; ui=""; allow=0; enote=""; ecommit=""; native=""; ncommit=""; node=""
while [[ $# -gt 0 ]]; do
    case "$1" in --base|--servers|--appimage|--out|--linux-src|--emulator-note|--emulator-commit|--ui-dist|--native|--native-commit|--node)
        [[ $# -ge 2 ]] || { echo "make-linux-release: $1 needs a value (see --help)" >&2; exit 2; } ;; esac
    case "$1" in
        --base) base="$2"; shift 2 ;; --servers) servers="$2"; shift 2 ;; --appimage) appimage="$2"; shift 2 ;;
        --out) out="$2"; shift 2 ;; --linux-src) lsrc="$2"; shift 2 ;; --allow-missing) allow=1; shift ;; --emulator-note) enote="$2"; shift 2 ;;
        --emulator-commit) ecommit="$2"; shift 2 ;; --ui-dist) ui="$2"; shift 2 ;;
        --native) native="$2"; shift 2 ;; --native-commit) ncommit="$2"; shift 2 ;; --node) node="$2"; shift 2 ;;
        -h|--help) sed -n '4,27p' "$0"; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
die() { echo "make-linux-release: $*" >&2; exit 1; }
[[ -n "$base" ]] || die "--base is required"
for f in d1-linux.sh d1-folders.sh d1-launcher.py d1_identity.py d1_ui_bridge.py; do [[ -f "$lsrc/$f" ]] || die "missing $lsrc/$f"; done
[[ $allow -eq 1 || -f "$ui/index.html" ]] || die "--ui-dist <the built tools/launcher/ui dist folder> is required"
need_bins=(d1-activity-host d1-link d1-oracle d1-pkg d1-relay d1-responder shadnet-server)
[[ -z "$node" ]] || need_bins+=(d1-world-geometry)
if [[ $allow -eq 0 ]]; then
    [[ -d "$servers" ]] || die "--servers <dir> is required"
    for b in "${need_bins[@]}"; do [[ -x "$servers/$b" ]] || die "missing or not executable: $servers/$b"; done
    [[ -f "$appimage" ]] || die "--appimage <file> is required"
fi
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
if [[ -f "$base" ]]; then
    zipabs="$(cd "$(dirname "$base")" && pwd)/$(basename "$base")"
    mkdir "$work/in"; ( cd "$work/in" && unzip -q "$zipabs" )
    # a zip may hold one top folder: step into it
    n=$(find "$work/in" -mindepth 1 -maxdepth 1 | wc -l)
    if [[ $n -eq 1 && -d "$(find "$work/in" -mindepth 1 -maxdepth 1)" && ! -f "$work/in/RELEASE.txt" ]]; then
        src="$(find "$work/in" -mindepth 1 -maxdepth 1)"; else src="$work/in"; fi
else src="$base"; fi
[[ -f "$src/RELEASE.txt" ]] || die "$src has no RELEASE.txt: not a release"
ver="$(head -n1 "$src/RELEASE.txt" | sed -E 's/^Project Tiger tester release //')"
# the AppImage must be of the release's own emulator commit
bcommit="$(sed -n 's/^Emulator commit ([^)]*): *\([0-9a-f]\{7,40\}\).*/\1/p' "$src/RELEASE.txt" | head -n1)"
if [[ -n "$ecommit" ]]; then
    [[ -n "$bcommit" ]] || die "the base's RELEASE.txt names no emulator commit to check --emulator-commit against"
    n=${#bcommit}; (( ${#ecommit} < n )) && n=${#ecommit}
    [[ "${ecommit:0:n}" == "${bcommit:0:n}" ]] || die "--emulator-commit $ecommit is not the release's emulator commit $bcommit"
elif [[ $allow -eq 0 ]]; then
    echo "make-linux-release: note: no --emulator-commit; the AppImage is not checked against the release's emulator commit ${bcommit:-?}" >&2
fi
# the ready-built native game must be of the release's own source commit (d1-linux.sh compares the marker with RELEASE.txt)
scommit="$(sed -n 's/^Source commit ([^)]*): *\([0-9a-f]\{7,40\}\).*/\1/p' "$src/RELEASE.txt" | head -n1)"
if [[ -n "$native" ]]; then
    [[ -f "$native" && -f "$src/native/Makefile" ]] || die "--native needs a built d1native and a base with native/"
    [[ -n "$scommit" && -n "$ncommit" && "$ncommit" == "$scommit"* ]] || die "--native-commit ${ncommit:-(none)} is not the release's source commit ${scommit:-(none)}"
elif [[ $allow -eq 0 && -f "$src/native/Makefile" ]]; then
    die "--native <d1native> is required: the base has the native game"
fi
name="ProjectTiger-linux-${ver}"
dst="$work/$name"
mkdir "$dst"
# copy everything except the Windows-only parts and anything that must not ship
( cd "$src" && tar -cf - --exclude=./Destiny.exe --exclude=./bin/pwsh --exclude=./bin/shadPS4 --exclude=./bin/servers --exclude=./bin/node \
      --exclude=./SHA256SUMS.txt --exclude='*.pkg' --exclude=eboot.bin --exclude='*.key' --exclude='tester-key*' . ) | ( cd "$dst" && tar -xf - )
# the base was packed on Windows, which keeps no run permission: without it the launcher hides "Run without an emulator"
find "$dst" -name '*.sh' -exec chmod 755 {} +
# the native game is built from native/ here and takes ../mods
[[ ! -f "$dst/native/Makefile" || -f "$dst/mods/chat/mod.json" ]] || die "the base has the native game but no mods/chat"
# refuse to ship anything that looks like game data or a credential
bad=$(find "$dst" \( -name 'eboot.bin' -o -name 'sku_config.txt' -o -name '*.pkg' -o -name 'tester-key*' -o -name 'install-id*' \) | head -5)
[[ -z "$bad" ]] || die "refusing to ship: $bad"
if [[ -n "$native" ]]; then
    install -m 755 "$native" "$dst/native/d1native"
    printf '%s\n' "$scommit" > "$dst/native/d1native.release"
    # FSR 3.1 (native/fsr31/build.sh) and AMD's licence, when they were built beside it
    for f in libd1fsr3.so libd1fsr3.LICENSE.txt; do [[ ! -f "$(dirname "$native")/$f" ]] || install -m 644 "$(dirname "$native")/$f" "$dst/native/$f"; done
fi
mkdir -p "$dst/linux" "$dst/bin/linux/servers"
install -m 755 "$lsrc/d1-linux.sh" "$dst/linux/d1-linux.sh"
install -m 755 "$lsrc/d1-folders.sh" "$dst/linux/d1-folders.sh"
install -m 644 "$lsrc/d1-launcher.py" "$dst/linux/d1-launcher.py"
install -m 644 "$lsrc/d1_ui_bridge.py" "$dst/linux/d1_ui_bridge.py"
install -m 644 "$lsrc/d1_identity.py" "$dst/linux/d1_identity.py"
install -m 755 "$lsrc/d1-bootstrap.sh" "$dst/linux/d1-bootstrap.sh"
if [[ -f "$ui/index.html" ]]; then mkdir -p "$dst/linux/ui" && cp -R "$ui/." "$dst/linux/ui/"; fi
if [[ $allow -eq 0 ]]; then
    find "$dst/bin/linux" -name 'PLACEHOLDER.txt' -delete
    for b in "${need_bins[@]}"; do install -m 755 "$servers/$b" "$dst/bin/linux/servers/$b"; done
    install -m 755 "$appimage" "$dst/bin/linux/shadPS4.AppImage"
else
    echo "placeholder: put the Linux server builds here" > "$dst/bin/linux/servers/PLACEHOLDER.txt"
    echo "placeholder: put shadPS4.AppImage in bin/linux/" > "$dst/bin/linux/PLACEHOLDER.txt"
fi
# the mission sandbox: a base that carries it needs this platform's Node (and d1-world-geometry among the servers)
if [[ -n "$node" ]]; then
    python3 -I "$HERE/../tools/release/pack_sandbox.py" "$dst" --node "linux-x64=$node" >/dev/null || die "the sandbox's Node could not be packed"
elif [[ $allow -eq 0 && -d "$dst/third-party/Blam-Network_tiger" ]]; then
    die "the base has the mission sandbox: --node <node-v*-linux-x64.tar.gz> is required"
fi
cat > "$dst/Play-Linux.sh" <<'PLAY'
#!/usr/bin/env bash
# Starts the Project Tiger launcher on Linux. The first start installs what it needs (Python, PyQt6, system libraries) by itself.
cd "$(dirname "$0")" || exit 1
bash linux/d1-bootstrap.sh linux/d1-launcher.py "$@"
rc=$?
[[ $rc -ne 0 && -t 0 ]] && read -r -p "Press Return to close. " _
exit $rc
PLAY
chmod 755 "$dst/Play-Linux.sh"
# what this script adds must hold no tester key (the base's own test fixtures use obviously fake ones)
if grep -rIlE 'd1t_[0-9A-HJKMNP-TV-Z]{32}' "$dst/linux" "$dst/Play-Linux.sh" "$lsrc/LINUX-RELEASE.md" 2>/dev/null; then die "a tester key is in the Linux files"; fi
[[ -f "$lsrc/LINUX-RELEASE.md" ]] && install -m 644 "$lsrc/LINUX-RELEASE.md" "$dst/LINUX-RELEASE.md"
# RELEASE.txt: keep line 1, note the Linux build after it
{ head -n1 "$src/RELEASE.txt"; echo "Linux build: $(date -u +%Y-%m-%dT%H:%M:%SZ) (make-linux-release.sh)${ecommit:+, emulator commit $ecommit}"; [[ -n "$enote" ]] && echo "Linux emulator: $enote"; tail -n +2 "$src/RELEASE.txt"; } > "$dst/RELEASE.txt"
( cd "$dst" && find . -type f ! -name SHA256SUMS.txt -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS.txt )
[[ -n "$out" ]] || out="$PWD/$name.zip"
case "$out" in /*) ;; *) out="$PWD/$out" ;; esac
rm -f "$out"; ( cd "$work" && zip -qr -X "$out" "$name" )
echo "wrote $out ($(du -h "$out" | cut -f1)), $(unzip -Z1 "$out" | wc -l) entries"
[[ $allow -eq 1 ]] && echo "NOTE: skeleton only (--allow-missing): no servers, no emulator. Do not publish."
exit 0
