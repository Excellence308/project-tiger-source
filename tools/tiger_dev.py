# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline contributor commands. Never forward child output or raw log lines."""
import io
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
AREAS = {"cli": "test_tiger_cli.py", "release": "test_rolling_plan.py", "scripts": "test_scripts_table.py"}
KNOB = re.compile(r"D1_[A-Z0-9_]+")
# Literal getters only: references in prose and test assertions are not readers.
GETTER = re.compile(r"""(?:\b(?:var|var_os|getenv|env_flag|env_on|GetEnvironmentVariable[AW]?)\(\s*(?:L)?["']|(?:process\.env\.|\$env:))(D1_[A-Z0-9_]+)""")
LOG_WORDS = re.compile(r"\b(error|warn(?:ing)?|fatal|panic|timeout)\b", re.I)


def quiet(args, **kwargs):
    return subprocess.run(args, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL, check=False, **kwargs).returncode


def run_test(area):
    if area not in AREAS:
        raise ValueError("Test areas: " + ", ".join(AREAS))
    if not (ROOT / "tests" / AREAS[area]).is_file():
        raise ValueError("Selected test module is missing.")
    # Remove inherited private input pointers; these areas do not need them.
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("D1_")}
    code = quiet([sys.executable, "-IB", "-m", "unittest", "discover", "-s", "tests", "-p", AREAS[area]], env=env)
    print(f"{area} offline tests: " + ("successful exit (optional tests may skip)" if not code else "failed"))
    return code


def log_summary(file):
    if file.is_symlink() or not stat.S_ISREG(file.stat().st_mode):
        raise ValueError("Select an ordinary log file.")
    counts = dict.fromkeys(("error", "warning", "fatal", "panic", "timeout"), 0)
    lines = 0
    with file.open("rb") as src:
        if os.fstat(src.fileno()).st_size > 64 * 1024 * 1024:
            raise ValueError("Log exceeds the summary limit (64 MiB).")
        bom = src.peek(3)[:3]
        codec = "utf-16" if bom.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
        with io.TextIOWrapper(src, encoding=codec, errors="replace") as stream:
            while line := stream.readline(1024 * 1024 + 1):
                if len(line) > 1024 * 1024 or src.tell() > 64 * 1024 * 1024:
                    raise ValueError("Log exceeds the summary limit (64 MiB or 1M characters per line).")
                if "\0" in line:
                    raise ValueError("Unsupported binary log; use UTF-8 or BOM-marked UTF-16 text.")
                lines += 1
                categories = {w.lower() for w in LOG_WORDS.findall(line)}
                for category in {"warning" if c == "warn" else c for c in categories}:
                    counts[category] += 1
    print(f"{lines} lines; " + "; ".join(f"{k}: {v}" for k, v in counts.items()))


def committed_profile(name):
    result = subprocess.run(["git", "show", "HEAD:ps4/profiles/" + name], cwd=ROOT, capture_output=True)
    if result.returncode:
        raise ValueError("Cannot read the committed profile.")
    return result.stdout.decode("utf-8")


def profile_map(name, stack=()):
    if name in stack or name not in {"baseline.env", "full-game.env", "lab-base.env"}:
        raise ValueError("Unsupported profile include or cycle.")
    result, comment = {}, ""
    for line in committed_profile(name).splitlines():
        line = line.strip()
        if line.startswith("#"):
            comment = line.lstrip("# ").strip()
            continue
        if line.startswith("@include "):
            result.update(profile_map(line.split()[1], (*stack, name)))
        elif m := re.fullmatch(r"(\??)(D1_[A-Z0-9_]+)=(.*)", line):
            result[m[2]] = (m[3], comment, bool(m[1]))
        comment = ""
    return result


def reader_index():
    # Search tracked source at HEAD only. Report repository-relative reader locations, not source lines.
    args = ["git", "grep", "-nI", "-E", "D1_[A-Z0-9_]+", "HEAD", "--", ":(glob)**/src/**/*.rs",
            ":(glob)**/src/**/*.c", ":(glob)**/src/**/*.mjs", ":(glob)**/src/**/*.cpp",
            ":(exclude,glob)**/test*/**", ":(exclude,glob)**/node_modules/**"]
    result = subprocess.run(args, cwd=ROOT, capture_output=True, check=False)
    if result.returncode not in (0, 1):
        raise ValueError("Cannot index tracked source readers.")
    refs = {}
    for raw in result.stdout.decode("utf-8", "replace").splitlines():
        m = re.fullmatch(r"HEAD:([^:]+):([0-9]+):(.*)", raw)
        if m:
            for name in GETTER.findall(m[3]):
                refs.setdefault(name, []).append(f"{m[1]}:{m[2]}")
    return refs


def knobs(name):
    profiles = {p: profile_map(p) for p in ("full-game.env", "baseline.env", "lab-base.env")}
    refs = reader_index()
    names = set(refs).union(*profiles.values())
    if name is None:
        print("\n".join(sorted(names)))
        return
    if name not in names or not KNOB.fullmatch(name):
        raise ValueError("Unknown setting in the checked profiles and literal source readers.")
    print(name)
    for profile, values in profiles.items():
        if name not in values:
            print(f"{profile}: not set")
        else:
            value, comment, optional = values[name]
            condition = " (only if target supports it)" if optional else ""
            print(f"{profile}: {value or '(unset)'}{condition}" + (f" | {comment}" if comment else ""))
    print("Literal reader(s): " + (", ".join(refs.get(name, ())) or "not located; may be indirect or external"))


def script(world):
    if not re.fullmatch(r"[a-z][a-z0-9_]{0,100}", world):
        raise ValueError("Use a world identifier, not a path.")
    if not all(os.environ.get(k) for k in ("D1_BUNDLES_DIR", "D1_SCRIPTS_DIR")) or not shutil.which("node"):
        raise ValueError("Offline replay requires Node, D1_BUNDLES_DIR and D1_SCRIPTS_DIR.")
    # Reject mismatched internal names: the generator uses that name for its output folder.
    exports = Path(os.environ["D1_BUNDLES_DIR"]).resolve()
    restored = Path(os.environ["D1_SCRIPTS_DIR"]).resolve()
    with (exports / (world + ".json")).open(encoding="utf-8") as src:
        data = json.load(src)
    if not isinstance(data, dict) or data.get("world") != world:
        raise ValueError("Export world does not match the selection.")
    del data
    with tempfile.TemporaryDirectory(prefix="tiger-replay-") as tmp:
        gen = Path(tmp) / "generated"
        result = Path(tmp) / "summary.json"
        if quiet([sys.executable, "-IB", "tools/ps4_setup/d1-script-base.py", "--world", world,
                  "--exports", str(exports), "--restored", str(restored), "--out", str(gen)]):
            raise ValueError("Offline generation failed.")
        replay_env = dict(os.environ, D1_BUNDLES_DIR=str(exports), D1_SCRIPTS_DIR=str(restored))
        if quiet(["node", "tools/script-host/tools/replay-generated.mjs", str(gen), "--only", world,
                  "--seconds", "600", "--assist", "20", "--json", str(result)], env=replay_env):
            raise ValueError("Offline replay failed; check the local compiler and inputs.")
        rows = json.loads(result.read_text(encoding="utf-8"))
        if not isinstance(rows, list) or len(rows) != 1 or not isinstance(rows[0], dict):
            raise ValueError("Offline replay did not produce one result.")
        row = rows[0]
        if row.get("world") != world or any(type(row.get(k)) is not int or row[k] < 0
                                           for k in ("compile_errors", "phases", "phases_reached")):
            raise ValueError("Offline replay returned an invalid result.")
        ok = row.get("complete") is True and row["compile_errors"] == 0 and row["phases"] > 0
        print(f"Assisted offline replay: {row['phases_reached']}/{row['phases']} phases; "
              f"{row['compile_errors']} compile errors; " + ("complete." if ok else "incomplete."))
        return 0 if ok else 1


def main(args):
    if len(args) == 2 and args[0] == "test":
        return run_test(args[1])
    if len(args) in (1, 2) and args[0] == "knobs":
        knobs(args[1] if len(args) == 2 else None)
    elif len(args) == 2 and args[0] == "log":
        if args[1].replace(chr(92), "/").startswith("//"):
            raise ValueError("Use a local ordinary log file.")
        log_summary(Path(args[1]))
    elif len(args) == 2 and args[0] == "script":
        return script(args[1])
    else:
        raise ValueError("Expected test <area>, knobs [name], script <world>, or log <file>.")
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stderr.reconfigure(encoding="utf-8")
    try:
        sys.exit(main(sys.argv[1:]))
    except (OSError, UnicodeError, subprocess.SubprocessError, json.JSONDecodeError):
        print("Cannot read the offline inputs or run the selected tool.", file=sys.stderr)
        sys.exit(2)
    except ValueError as error:
        print(error, file=sys.stderr)
        sys.exit(2)
