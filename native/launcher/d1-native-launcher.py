#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Thin entry point for Project Tiger: Native.

Delegates to the unified Linux launcher (`linux/d1-launcher.py --native`) so both
`shadps4` and `d1native` share one implementation with no forked GUI or runtime
shell-script patching.
"""
import os
import shlex
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
D1N_HOME = HERE.parent
CONF_DIR = Path.home() / ".config" / "d1reimagined"


def _read_kv(path, key):
    try:
        lines = path.read_text(encoding="utf-8").splitlines()
    except OSError:
        return ""
    for line in lines:
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        if k.strip() != key:
            continue
        try:
            parts = shlex.split(v)
            return parts[0] if parts else ""
        except ValueError:
            return v.strip()
    return ""


def find_linux_launcher():
    """Locate the unified linux/d1-launcher.py from this checkout or configured Project Tiger folder."""
    candidates = [
        D1N_HOME.parent / "linux" / "d1-launcher.py",
    ]
    for conf, key in ((CONF_DIR / "native.env", "D1N_TIGER"), (CONF_DIR / "linux.env", "D1_SRC")):
        val = _read_kv(conf, key)
        if val:
            candidates.append(Path(val) / "linux" / "d1-launcher.py")
    for cand in candidates:
        if cand.is_file():
            return cand.resolve()
    return None


def main(argv=None):
    args = list(sys.argv[1:] if argv is None else argv)
    launcher = find_linux_launcher()
    if launcher is None:
        sys.stderr.write(
            "d1-native-launcher: could not locate linux/d1-launcher.py.\n"
            "Run from a Project Tiger checkout, or set D1N_TIGER in ~/.config/d1reimagined/native.env.\n"
        )
        return 1
    cmd = [sys.executable, str(launcher), "--native", "--d1n-home", str(D1N_HOME), *args]
    os.execv(sys.executable, cmd)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
