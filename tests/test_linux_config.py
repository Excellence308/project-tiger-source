# SPDX-License-Identifier: GPL-2.0-or-later
"""First-run emulator configuration (config.json, users.json, set_npid, status) in linux/d1-linux.sh and macos/d1-mac.sh.

Offline: runs the real `config` and `status` subcommands and the extracted `update_users_json` + `set_npid` functions
against a temporary HOME / XDG_DATA_HOME. Nothing starts an emulator or a server.
"""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_macos_tools import _func, find_bash, load_mod
from test_launcher_live_updates import load

REPO = Path(__file__).resolve().parents[1]
LINUX_SH = REPO / "linux" / "d1-linux.sh"
MAC_SH = REPO / "macos" / "d1-mac.sh"
BASH = find_bash()
WANT_USER_1000 = {
    "shadnet_enabled": True,
    "shadnet_npid": "D1Guardian",
    "shadnet_password": "d1-local",
}
EXPECTED_DEFAULT_KEYS = {
    "user_id",
    "user_color",
    "user_name",
    "player_index",
    "shadnet_npid",
    "shadnet_password",
    "shadnet_token",
    "shadnet_email",
    "shadnet_enabled",
    "np_country",
    "np_language",
    "np_age",
    "np_date_of_birth",
}


def bash_path(p: Path) -> str:
    """An absolute path as bash writes it: the scripts ignore an XDG folder that does not start with "/" (Git Bash: C:/x is /c/x)."""
    s = p.as_posix()
    return f"/{s[0].lower()}{s[2:]}" if s[1:2] == ":" else s


def make_env(tmp: Path) -> dict:
    shim = tmp / "shim"
    shim.mkdir(exist_ok=True)
    # Give bash a python3 pointing at this test interpreter (needed on Windows Git Bash runners).
    py3 = shim / "python3"
    if not py3.exists():
        py3.write_text(f'#!/bin/sh\nexec "{Path(sys.executable).as_posix()}" "$@"\n', encoding="utf-8", newline="\n")
        py3.chmod(0o755)
    env = {k: v for k, v in os.environ.items() if not k.startswith("D1_")}
    env.update(
        PATH=f"{shim.as_posix()}{os.pathsep}{os.environ['PATH']}",
        HOME=(tmp / "home").as_posix(),
        XDG_CONFIG_HOME=bash_path(tmp / "cfg"),
        XDG_DATA_HOME=bash_path(tmp / "xdg_data"),
        D1_SRC=REPO.as_posix(),
        D1_DATA=(tmp / "data").as_posix(),
    )
    return env


def run_set_npid(script: Path, emu_user: Path, env: dict, player_name: str | None = None):
    text = script.read_text(encoding="utf-8")
    snippet = "\n".join([
        "set -euo pipefail",
        "say() { printf '%s\\n' \"$*\"; }",
        f'EMU_USER="{emu_user.as_posix()}"',
        _func(text, "update_users_json"),
        "}",
        _func(text, "set_npid"),
        "}",
        "set_npid",
    ])
    run_env = dict(env)
    if player_name is None:
        run_env.pop("D1_PLAYER_NAME", None)
    else:
        run_env["D1_PLAYER_NAME"] = player_name
    return subprocess.run(
        [BASH, "-c", snippet],
        capture_output=True,
        text=True,
        env=run_env,
        stdin=subprocess.DEVNULL,
        timeout=60,
    )


def make_sfo(app_ver: str) -> bytes:
    """A param.sfo holding APP_VER only (built here: no game file)."""
    keys, value = b"APP_VER\0", app_ver.encode() + b"\0"
    head = struct.pack("<4sIIII", b"\0PSF", 0x101, 36, 36 + len(keys), 1)
    return head + struct.pack("<HHIII", 0, 0x0204, len(value), 8, 0) + keys + value


PROGRAMS = {"new": b"56578.17.04.12.1251", "old": b"41375.14.07.03.1501", None: b""}
STOCK_PATCH = '<Metadata AppVer="01.00">\n'


@unittest.skipUnless(BASH, "no bash to run d1-linux.sh / d1-mac.sh")
class GameVersionTests(unittest.TestCase):
    """A start refuses the old 1.00 program, and labels the client patch with the APP_VER of the param.sfo that is loaded."""

    @classmethod
    def setUpClass(cls):
        cls.bridge = load_mod("d1_ui_bridge_version", "linux/d1_ui_bridge.py")

    def layout(self, tmp: Path, folders: dict) -> None:
        """folder name -> (APP_VER, program). APP_VER: bytes are written as the param.sfo as they are; None: no param.sfo."""
        for name, (version, program) in folders.items():
            (tmp / name / "sce_sys").mkdir(parents=True)
            (tmp / name / "eboot.bin").write_bytes(b"\x7fELF " + PROGRAMS[program] + b".evil")
            if version is not None:
                (tmp / name / "sce_sys" / "param.sfo").write_bytes(version if isinstance(version, bytes) else make_sfo(version))

    def good_copy(self, folder: Path) -> None:
        """What the start scripts' check of the copy needs beside eboot.bin (made up here: no game file)."""
        module = (bytes.fromhex("7f454c46020101090000000000000000" "10fe3e0001000000") + bytes(30) + (56).to_bytes(2, "little") + bytes(8))
        for sub, names in (("packages", self.bridge.START_PACKAGES), ("sce_module", self.bridge.REQUIRED_MODULES)):
            (folder / sub).mkdir()
            for name in names:
                (folder / sub / name).write_bytes(module)

    OLD = ("01.00", "old")
    # folders, D1_UPDATE (a folder name or ""), native, state, patch label, words that must be in the message
    CASES = (
        ({"app0": OLD, "app0-UPDATE": ("01.33", "new")}, "", False, "ok", "01.33", ()),
        ({"app0": OLD, "app0-patch": ("01.33", "new")}, "", False, "ok", "01.33", ()),
        ({"app0": ("01.33", "new")}, "", False, "ok", "01.33", ()),                      # a merged copy
        ({"app0": ("01.00", "new")}, "", False, "ok", "01.00", ()),                      # merged, with the old label
        ({"app0": OLD, "app0-UPDATE": (None, "new")}, "", False, "ok", "01.00", ()),      # an update without its own param.sfo
        ({"app0": OLD}, "", False, "bad", "01.00",
         ("old 1.00 version, not 01.33", "Rename your update folder to 'app0-UPDATE' and put it next to 'app0'")),
        ({"app0": OLD, "my update": ("01.33", "new")}, "my update", False, "bad", "01.00", ("'my update' is not used", "'app0-UPDATE'")),
        ({"app0": OLD, "app0-UPDATE": (None, "old"), "app0-patch": ("01.33", "new")}, "", False, "bad", "01.00", ("'app0-UPDATE' is used",)),
        ({"app0": OLD, "my update": ("01.33", "new")}, "my update", True, "ok", "01.33", ()),      # d1native runs the folder D1_UPDATE names
        ({"app0": OLD}, "", True, "bad", "01.00", ("not 01.33",)),
        ({"app0": ("01.33", None)}, "", False, "ok", "01.33", ()),                       # neither build string: the label decides
        ({"app0": ("01.00", None)}, "", False, "unknown", "01.00", ("could not be checked",)),
        ({"app0": (None, None)}, "", False, "unknown", "", ("Could not read",)),
        ({"app0": (b"not an sfo", None)}, "", False, "unknown", "", ("Could not read",)),
    )

    def test_the_version_the_start_would_use(self):
        for folders, update, native, state, label, words in self.CASES:
            with self.subTest(folders=folders, update=update, native=native), tempfile.TemporaryDirectory() as tmp:
                t = Path(tmp)
                self.layout(t, folders)
                got, text, version = self.bridge.game_version_check(str(t / "app0"), str(t / update) if update else "", native)
                self.assertEqual((got, version), (state, label), text)
                for w in words:
                    self.assertIn(w, text)

    def state(self, t: Path, game="app0", update="", native=False):
        return self.bridge.game_version_check(str(t / game), str(t / update) if update else "", native)

    def test_overlays_are_named_after_the_game_path_as_given(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp).resolve()
            self.layout(t, {"real": self.OLD, "app0-UPDATE": ("01.33", "new")})
            try:
                os.symlink(t / "real", t / "app0", target_is_directory=True)
            except OSError:
                self.skipTest("cannot make a symlink here")
            self.assertEqual(self.state(t)[0], "ok")
            r = self.run_script(t, MAC_SH, "hosted")      # the macOS script never resolves D1_GAME
            self.assertNotIn("not 01.33", r.stderr)

    def test_an_update_archive_or_a_mods_program_is_never_refused(self):
        for extra, label in (("app0-UPDATE.zar", ""), ("app0-patch.zar", ""), ("app0-mods.zar", "01.00"), ("app0-mods/eboot.bin", "01.00")):
            with self.subTest(extra=extra), tempfile.TemporaryDirectory() as tmp:
                t = Path(tmp)
                self.layout(t, {"app0": self.OLD})
                (t / extra).parent.mkdir(exist_ok=True)
                (t / extra).write_bytes(b"x")
                state, text, version = self.state(t)
                self.assertEqual((state, version), ("unknown", label), text)
                r = self.run_script(t, LINUX_SH, "hosted")
                self.assertIn("Starting anyway", r.stdout, r.stderr)

    def test_a_missing_or_old_update_folder_in_settings_is_named_as_such(self):
        for folders in ({}, {"elsewhere": ("01.00", "old")}):
            with self.subTest(folders=folders), tempfile.TemporaryDirectory() as tmp:
                t = Path(tmp)
                self.layout(t, {"app0": self.OLD, "app0-UPDATE": ("01.33", "new"), **folders})
                state, text, _v = self.state(t, update="elsewhere", native=True)
                self.assertEqual(state, "bad")
                self.assertEqual(text, "The update folder in Settings is missing or old. Clear it, or pick 'app0-UPDATE'.")

    def test_the_launcher_judges_a_d1native_emulator_program_like_the_script(self):
        module = load()
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(module, "MAC", False), mock.patch.object(module, "REL", None):
            t = Path(tmp)
            self.layout(t, {"app0": self.OLD, "my update": ("01.33", "new")})
            env = {"D1_GAME": str(t / "app0"), "D1_UPDATE": str(t / "my update"), "D1_DATA": str(t / "data")}
            self.assertIn("not 01.33", module.version_problem(env))
            self.assertEqual(module.version_problem({**env, "D1_EMU_BIN": str(t / "native" / "d1native-emu.sh")}), "")
            # and with Run without the emulator on, whichever servers are chosen
            with mock.patch.object(module, "native_folder", lambda _env: t):
                self.assertEqual(module.version_problem({**env, "D1_LAUNCHER_NATIVE": "1"}), "")

    def run_script(self, t: Path, script: Path, cmd: str, update: str = ""):
        env = make_env(t)
        env.update(D1_GAME=str(t / "app0"), D1_SRC=str(t / "src"), D1_EMU=str(t / "emu"), D1_DATA=str(t / "data"))
        if update:
            env["D1_UPDATE"] = str(t / update)
        return subprocess.run([BASH, str(script), cmd], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)

    def test_the_program_is_found_across_chunks_and_kept_until_the_file_changes(self):
        with tempfile.TemporaryDirectory() as tmp:
            eboot, cache = Path(tmp) / "eboot.bin", str(Path(tmp) / "data" / "eboot-build.json")
            eboot.write_bytes(b"\0" * ((4 << 20) - 5) + PROGRAMS["new"])
            self.assertEqual(self.bridge.eboot_build(str(eboot), cache), "56578.17.04.12.1251")
            before = eboot.stat()
            eboot.write_bytes(b"\0" * before.st_size)
            os.utime(eboot, ns=(before.st_atime_ns, before.st_mtime_ns))
            self.bridge._eboot_builds.clear()
            self.assertEqual(self.bridge.eboot_build(str(eboot), cache), "56578.17.04.12.1251")      # from the file
            os.utime(eboot, ns=(before.st_atime_ns, before.st_mtime_ns + 10**9))
            self.assertEqual(self.bridge.eboot_build(str(eboot), cache), "")

    def test_both_start_scripts_stop_a_copy_that_cannot_run(self):
        for script, cmd in ((LINUX_SH, "hosted"), (LINUX_SH, "run"), (MAC_SH, "hosted"), (MAC_SH, "run")):
            with self.subTest(script=script.name, cmd=cmd), tempfile.TemporaryDirectory() as tmp:
                t = Path(tmp)
                self.layout(t, {"app0": ("01.33", "new")})
                self.good_copy(t / "app0")
                (t / "app0" / "sce_module" / self.bridge.REQUIRED_MODULES[0]).write_bytes(b"encrypted" * 20)
                r = self.run_script(t, script, cmd)
                self.assertNotEqual(r.returncode, 0)
                self.assertIn("not fully decrypted", r.stderr)

    def test_both_start_scripts_stop_the_old_game_and_label_the_patch(self):
        for folders, update, native, state, label, _words in self.CASES:
            if native:
                continue
            for script, cmd in ((LINUX_SH, "hosted"), (LINUX_SH, "run"), (MAC_SH, "hosted"), (MAC_SH, "run")):
                with self.subTest(script=script.name, cmd=cmd, folders=folders), tempfile.TemporaryDirectory() as tmp:
                    t = Path(tmp)
                    self.layout(t, folders)
                    self.good_copy(t / "app0")
                    (t / "src" / "ps4" / "patches").mkdir(parents=True)
                    (t / "src" / "ps4" / "patches" / "CUSA00219-56578-lab-orbit.xml").write_text(STOCK_PATCH)
                    (t / "data").mkdir()
                    patch = t / "data" / "d1-lab-orbit-0133.xml"
                    patch.write_text("stale")
                    r = self.run_script(t, script, cmd, update)
                    self.assertNotEqual(r.returncode, 0)      # every case ends here: nothing else is set up
                    self.assertEqual("not 01.33." in r.stderr, state == "bad", r.stderr)
                    self.assertEqual("Starting anyway" in r.stdout, state == "unknown", r.stdout + r.stderr)
                    if state != "bad":
                        self.assertIn("missing ", r.stderr)      # went on to the next check
                        self.assertEqual(patch.read_text(), STOCK_PATCH.replace("01.00", label or "01.33"))


@unittest.skipUnless(BASH, "no bash to run d1-linux.sh / d1-mac.sh")
class FullDriveTests(unittest.TestCase):
    """check_drives, run for real with a stand-in df."""

    def run_check(self, script: Path, data_kb, emu_kb, anyway="", runs_kb=None, home_kb=""):
        code = "\n".join([
            "set -euo pipefail",
            "say() { printf '%s\\n' \"$*\"; }",
            'df() { local kb=$EMU_KB at=/mnt/emu; [[ "$2" != "$D1_DATA" ]] || { kb=$DATA_KB; at="/mnt/my data"; }',
            '  [[ "$2" != "$D1_DATA/runs" ]] || { kb=$RUNS_KB; at=/mnt/runs; }',
            '  [[ "$2" != "$HOME" || -z "$HOME_KB" ]] || { kb=$HOME_KB; at=/mnt/home; }',
            '  [[ -n "$kb" ]] || return 1; printf "Filesystem 1024-blocks Used Available Capacity Mounted on\\n/dev/x 9 9 %s 99%% %s\\n" "$kb" "$at"; }',
            _func(script.read_text(encoding="utf-8"), "check_drives"),
            "}",
            "check_drives",
            "echo started",
        ])
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "runs").mkdir()
            (Path(tmp) / "home").mkdir()
            env = dict(os.environ, D1_DATA=".", D1_EMU="..", DATA_KB=str(data_kb), EMU_KB=str(emu_kb), D1_DRIVE_ANYWAY=anyway,
                       RUNS_KB=str(data_kb if runs_kb is None else runs_kb), HOME="./home", HOME_KB=str(home_kb))
            return subprocess.run([BASH, "-c", code], cwd=tmp, env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)

    def test_the_mac_menu_can_try_anyway_on_a_volume_named_drive(self):
        menu = (REPO / "macos" / "Play-macOS.command").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp) / "stub.sh"
            stub.write_text("\n".join([
                "#!/bin/sh",
                '[ "$1" = pre-start ] || { echo "hosted ran"; exit 0; }',
                'case "$D1_DRIVE_ANYWAY" in *";/Volumes/My Drive|for its data;"*) echo "drive check: -> refused before"; exit 0 ;; esac',
                'echo "drive check: /Volumes/My Drive 12 MB free (for its data); -> refused"',
                'echo "d1-mac: Drive /Volumes/My Drive is almost full: 12 MB free. Destiny needs at least 1 GB there for its data." >&2',
                "exit 77", ""]), encoding="utf-8", newline="\n")
            stub.chmod(0o755)
            code = "\n".join(["say() { printf '%s\\n' \"$*\"; }", "pause() { :; }", "need_setup() { :; }", "SH=./stub.sh",
                              _func(menu, "play"), "}", "play", "play"])
            env = {k: v for k, v in os.environ.items() if not k.startswith("D1_")}
            r = subprocess.run([BASH, "-c", code], cwd=tmp, env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
        self.assertEqual(r.stdout.count("hosted ran"), 1, r.stdout + r.stderr)

    def test_an_almost_full_drive_stops_the_start(self):
        for script, name in ((LINUX_SH, "d1-linux"), (MAC_SH, "d1-mac")):
            with self.subTest(script=name):
                r = self.run_check(script, 12 * 1024, 5 << 20)
                self.assertEqual(r.returncode, 77, r.stderr)
                self.assertEqual(r.stderr.strip(), f"{name}: Drive /mnt/my data is almost full: 12 MB free. Destiny needs at least 1 GB there "
                                 "for its data. Free some space first, or press Play again to try anyway.")
                self.assertNotIn("started", r.stdout)
                r = self.run_check(script, 1 << 20, 0)
                self.assertIn("Drive /mnt/emu is almost full: 0 MB free. Destiny needs at least 1 GB there to run.", r.stderr)
                for args, said in (((1 << 20, 1 << 20), "-> ok"), (("", 1 << 20), "not readable, skipped"),
                                   ((0, 0, ";/mnt/my data|for its data;/mnt/runs|for its data;/mnt/emu|to run;"), "starting anyway")):
                    r = self.run_check(script, *args)
                    self.assertEqual((r.returncode, r.stderr), (0, ""), args)
                    self.assertIn(said, r.stdout)
                    self.assertEqual(len(r.stdout.splitlines()), 2, r.stdout)   # one log line, then the start goes on
                # the session folders on their own drive; an accepted refusal covers only its own drive
                r = self.run_check(script, 5 << 20, 5 << 20, runs_kb=1024)
                self.assertIn("Drive /mnt/runs is almost full: 1 MB free.", r.stderr)
                r = self.run_check(script, 0, 0, ";/mnt/my data|for its data;", runs_kb=5 << 20)
                self.assertIn("Drive /mnt/emu is almost full", r.stderr)
                r = self.run_check(script, 5 << 20, 5 << 20, home_kb=2048)      # the home folder on a drive of its own
                self.assertIn("Drive /mnt/home is almost full: 2 MB free. Destiny needs at least 1 GB there to run.", r.stderr)
                text = script.read_text(encoding="utf-8")
                for cmd in ("cmd_run", "cmd_hosted"):
                    self.assertIn("\n    check_drives\n", _func(text, cmd))


class OldRunTests(unittest.TestCase):
    """clean_old_runs (d1_ui_bridge.py) on a made-up tree, and the order: clean-up and drive check before anything of a Play."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.tmp = Path(self._tmp.name)
        self.bridge = load_mod("d1_ui_bridge_clean", "linux/d1_ui_bridge.py")
        self.runs = self.tmp / "data" / "runs"
        self.names = [f"202601{day:02d}-000000" + ("-hosted" if day % 2 else "") for day in range(1, 15)]
        for name in self.names + ["content-cache", "my-run"]:
            (self.runs / name).mkdir(parents=True)
            (self.runs / name / "a.log").write_bytes(b"x" * 10)
        (self.runs / self.names[1] / "boot-refused.txt").write_text("no")
        at = time.time() - 600                                           # one time for all, so "changed last" is what a test sets
        for p in self.runs.rglob("*"):
            os.utime(p, (at, at))
        self.env = {"HOME": str(self.tmp / "home")}

    def clean(self, free, days=2, env=None, release=True):
        root = self.tmp / ("release" if release else "checkout")
        root.mkdir(exist_ok=True)
        if release:
            (root / "RELEASE.txt").write_text("tester release")
        return self.bridge.clean_old_runs(self.tmp / "data", self.env if env is None else env, free=free, now=time.time() + days * 86400,
                                          root=root)

    def touch(self, name, ahead=3600):
        at = time.time() + ahead
        os.utime(self.runs / name / "a.log", (at, at))

    def test_a_source_checkout_and_a_linked_runs_folder_are_left_alone(self):
        before = self.left()
        self.assertIn("not a release", self.clean(0, release=False))
        with mock.patch.object(Path, "is_symlink", lambda p: p.name == "runs"):
            self.assertIn("removed 0,", self.clean(0))
        self.assertEqual(self.left(), before)

    def test_the_run_changed_last_stays_and_the_runs_drive_counts(self):
        self.touch(self.names[0])                                        # a clock set back: the oldest name, changed last
        usage = lambda path: mock.Mock(free=1 << 30 if Path(path).name == "runs" else 50 << 30)
        with mock.patch.object(self.bridge.shutil, "disk_usage", usage):
            self.assertIn("removed 9,", self.clean(None))               # little space on the runs' drive: 3, refused, changed last
        self.assertLessEqual({self.names[0], self.names[1], *self.names[11:]}, self.left())

    def left(self):
        return {p.name for p in self.runs.iterdir()}

    def test_a_clock_set_back_keeps_this_sessions_run(self):
        run = self.runs / "20250601-000000"
        run.mkdir()
        (run / "a.log").write_bytes(b"x")
        then = time.mktime((2025, 6, 1, 0, 0, 0, 0, 0, -1))
        os.utime(run / "a.log", (then, then))
        os.utime(run, (then, then))
        self.assertNotIn("removed 0,", self.clean(1 << 30, days=(then + 3600 - time.time()) / 86400))
        self.assertIn(run.name, self.left())

    def test_old_runs_go_and_the_rest_stays(self):
        outside = self.tmp / "outside"
        outside.mkdir()
        (outside / "keep.txt").write_text("keep")
        try:
            os.symlink(outside, self.runs / "20250101-000000", target_is_directory=True)
            os.symlink(outside, self.runs / self.names[0] / "link", target_is_directory=True)
        except OSError:
            pass                                                       # no right to make links here
        self.assertEqual(self.clean(50 << 30, days=0), "old session folders: removed 0, 0 MB")       # all changed today
        self.touch(self.names[-1])                                       # the newest is also the one changed last
        self.assertIn("removed 3,", self.clean(50 << 30))
        self.assertLessEqual({*self.names[4:], self.names[1], "content-cache", "my-run"}, self.left())
        self.assertFalse(self.left() & {self.names[0], self.names[2], self.names[3]})
        self.assertIn("removed 7,", self.clean(1 << 30, days=0))       # little space: the newest 3 and the refused start
        self.assertLessEqual({*self.names[11:], self.names[1]}, self.left())
        self.assertNotIn(self.names[10], self.left())
        self.assertTrue((outside / "keep.txt").is_file())

    def test_a_lab_or_developer_workspace_is_left_alone(self):
        config = self.tmp / "home" / ".config" / "ProjectTiger"
        config.mkdir(parents=True)
        before = self.left()
        for env in ({**self.env, "D1_ROOT": "x"}, {**self.env, "D1_STAGING": "x"}, {**self.env, "D1_WORKSPACE": "x"}):
            self.assertIn("left alone", self.clean(0, env=env))
        for text in ('{"workspace": "w"}', '{"staging": "s"}', "not json"):
            (config / "paths.json").write_text(text)
            self.assertIn("left alone", self.clean(0))
        self.assertEqual(self.left(), before)

    def test_the_launchers_ask_before_anything_else(self):
        for script in (LINUX_SH, MAC_SH):
            text = script.read_text(encoding="utf-8")
            body = _func(text, "cmd_pre_start")
            self.assertLess(body.index('clean "$D1_DATA"'), body.index("check_drives"))
            self.assertIn("pre-start) cmd_pre_start ;;", text)
            for cmd in ("cmd_run", "cmd_hosted"):                      # the scripts a lab may use never clean
                self.assertNotIn("pre_start", _func(text, cmd))
        launcher = (REPO / "linux" / "d1-launcher.py").read_text(encoding="utf-8")
        self.assertIn('items.insert(0, ("Free space check", self.script_cmd("pre-start")))', launcher)
        menu = (REPO / "macos" / "Play-macOS.command").read_text(encoding="utf-8")
        self.assertLess(menu.index('"$SH" pre-start'), menu.index('"$SH" hosted "$@"'))

    def test_the_windows_launcher_checks_before_it_starts_pwsh(self):
        main = (REPO / "tools" / "launcher" / "src" / "destiny_main.cpp").read_text(encoding="utf-8")
        body = main[main.index("std::wstring preflight(d1l::Session"):]
        self.assertLess(body.index("driveGate(root)"), body.index("localChecks(root, pwsh)"))
        gate = main[main.index("std::wstring driveGate("):main.index("std::wstring preflight(d1l::Session")]
        self.assertLess(gate.index("removeOldRuns"), gate.index("drivePreflight"))
        boot = (REPO / "tools" / "ps4_setup" / "Start-D1ContainedBoot.ps1").read_text(encoding="utf-8")
        self.assertIn("if ((Get-Date) -ge $nextSnap -and $Name -notmatch '^play-\\d{8}-\\d{6}$')", boot)     # pictures of the window: lab runs only
        self.assertIn('try { $bmp = New-Object Drawing.Bitmap', boot)     # short of memory: the picture is skipped, the session goes on


@unittest.skipUnless(BASH, "no bash to run d1-linux.sh / d1-mac.sh")
class EmulatorConfigCreationTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.tmp = Path(self._tmp.name)
        self.env = make_env(self.tmp)
        self.linux_user = self.tmp / "xdg_data" / "shadPS4"
        self.mac_user = self.tmp / "home" / "Library" / "Application Support" / "shadPS4"

    def run_sh(self, script: Path, *args, **extra_env):
        env = dict(self.env)
        env.update(extra_env)
        return subprocess.run(
            [BASH, str(script), *args],
            capture_output=True,
            text=True,
            env=env,
            stdin=subprocess.DEVNULL,
            timeout=60,
        )

    def assert_default_users_schema(self, users_path: Path, expected_npid: str = "D1Guardian"):
        data = json.loads(users_path.read_text(encoding="utf-8"))
        self.assertEqual(set(data), {"Users"})
        self.assertEqual(set(data["Users"]), {"commit_hash", "user"})
        self.assertEqual(data["Users"]["commit_hash"], "")
        users = data["Users"]["user"]
        self.assertEqual([u["user_id"] for u in users], [1000, 1001, 1002, 1003])
        for i, u in enumerate(users):
            self.assertEqual(set(u), EXPECTED_DEFAULT_KEYS)
            self.assertEqual(u["user_color"], i + 1)
            self.assertEqual(u["player_index"], i + 1)
            self.assertEqual(u["user_name"], f"shadPS4-{i + 1}" if i else "shadPS4")
            self.assertEqual(u["np_country"], "us")
            self.assertEqual(u["np_language"], "en")
            self.assertEqual(u["np_age"], 30)
            self.assertEqual(u["np_date_of_birth"], "1994-01-01")
            self.assertEqual(u["shadnet_token"], "")
            self.assertEqual(u["shadnet_email"], "")
        u0 = users[0]
        self.assertIs(u0["shadnet_enabled"], True)
        self.assertEqual(u0["shadnet_npid"], expected_npid)
        self.assertEqual(u0["shadnet_password"], "d1-local")
        for u in users[1:]:
            self.assertIs(u["shadnet_enabled"], False)
            self.assertEqual(u["shadnet_npid"], "")
            self.assertEqual(u["shadnet_password"], "")

    def test_fresh_config_creates_config_and_users_json_on_linux_and_macos(self):
        tmpl = json.loads((REPO / "tools" / "ps4_setup" / "shadps4-config.d1.json").read_text(encoding="utf-8"))
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            with self.subTest(platform=label):
                r = self.run_sh(script, "config")
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertNotIn("no users.json yet", r.stdout)
                self.assertIn("created users.json", r.stdout)

                cfg = json.loads((emu_user / "config.json").read_text(encoding="utf-8"))
                for sec, kv in tmpl.items():
                    for k, v in kv.items():
                        self.assertEqual(cfg[sec][k], v)
                self.assert_default_users_schema(emu_user / "users.json")

                for uid in range(1000, 1004):
                    for sub in ("savedata", "trophy", "inputs"):
                        self.assertTrue((emu_user / "home" / str(uid) / sub).is_dir())

    def test_config_respects_valid_player_name_and_never_prints_it(self):
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            with self.subTest(platform=label):
                secret_name = "My_Guard-7"
                r = self.run_sh(script, "config", D1_PLAYER_NAME=secret_name)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertNotIn(secret_name, r.stdout + r.stderr)
                self.assert_default_users_schema(emu_user / "users.json", expected_npid=secret_name)

                # Invalid names fall back to D1Guardian.
                r2 = self.run_sh(script, "config", D1_PLAYER_NAME="bad name!")
                self.assertEqual(r2.returncode, 0, r2.stderr)
                self.assert_default_users_schema(emu_user / "users.json", expected_npid="D1Guardian")

    def test_config_preserves_existing_users_and_keys_and_backs_up_users_json(self):
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            with self.subTest(platform=label):
                emu_user.mkdir(parents=True, exist_ok=True)
                doc = {
                    "Users": {
                        "commit_hash": "abc1234",
                        "extra": 7,
                        "user": [
                            {
                                "user_id": 1000,
                                "user_name": "Me",
                                "user_color": 3,
                                "shadnet_enabled": False,
                                "shadnet_npid": "",
                                "shadnet_password": "",
                                "custom": "keep",
                            },
                            {"user_id": 1001, "user_name": "Other", "shadnet_enabled": False},
                        ],
                    },
                    "Other": {"a": 1},
                }
                users_p = emu_user / "users.json"
                # Also verify UTF-8 BOM input is tolerated.
                users_p.write_text("\ufeff" + json.dumps(doc), encoding="utf-8")

                r = self.run_sh(script, "config")
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertIn("ok: users.json user 1000 signs in to the local shadNet", r.stdout)
                self.assertTrue(list(emu_user.glob("users.json.d1-backup-*")))

                got = json.loads(users_p.read_text(encoding="utf-8"))
                expect = json.loads(json.dumps(doc))
                expect["Users"]["user"][0].update(WANT_USER_1000)
                self.assertEqual(got, expect)

    def test_config_rejects_invalid_users_json_or_missing_user_1000_without_overwriting(self):
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            emu_user.mkdir(parents=True, exist_ok=True)
            users_p = emu_user / "users.json"
            for case, raw in (
                ("malformed", '{"Users": '),
                ("not-object", "[]"),
                ("no-user-1000", json.dumps({"Users": {"commit_hash": "", "user": [{"user_id": 1001}]}})),
            ):
                with self.subTest(platform=label, case=case):
                    users_p.write_text(raw, encoding="utf-8")
                    r = self.run_sh(script, "config")
                    self.assertNotEqual(r.returncode, 0, r.stdout)
                    self.assertEqual(users_p.read_text(encoding="utf-8"), raw)

    def test_set_npid_creates_heals_and_renames_users_json(self):
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            with self.subTest(platform=label):
                users_p = emu_user / "users.json"
                self.assertFalse(users_p.exists())

                # 1. Missing users.json: created with user 1000 signed in under D1_PLAYER_NAME.
                r = run_set_npid(script, emu_user, self.env, "AlphaOne")
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual(r.stdout.strip(), "")
                self.assertNotIn("AlphaOne", r.stdout + r.stderr)
                self.assert_default_users_schema(users_p, expected_npid="AlphaOne")

                # 2. Same name again: file bytes stay unchanged.
                before = users_p.read_bytes()
                r2 = run_set_npid(script, emu_user, self.env, "AlphaOne")
                self.assertEqual(r2.returncode, 0, r2.stderr)
                self.assertEqual(users_p.read_bytes(), before)

                # 3. Case-only rename is written.
                r3 = run_set_npid(script, emu_user, self.env, "alphaone")
                self.assertEqual(r3.returncode, 0, r3.stderr)
                self.assert_default_users_schema(users_p, expected_npid="alphaone")

                # 4. Existing unconfigured users.json (shadnet_enabled=False, blank password) is healed at launch.
                broken = json.loads(users_p.read_text(encoding="utf-8"))
                broken["Users"]["user"][0].update(shadnet_enabled=False, shadnet_npid="", shadnet_password="")
                users_p.write_text(json.dumps(broken, indent=4) + "\n", encoding="utf-8")
                r4 = run_set_npid(script, emu_user, self.env, "BetaTwo")
                self.assertEqual(r4.returncode, 0, r4.stderr)
                self.assert_default_users_schema(users_p, expected_npid="BetaTwo")

    def test_linux_status_reports_config_and_users_json_state(self):
        # Avoid 2 s TCP connect timeouts per port to unreachable 10.77.0.2 during status's listener loop.
        nc_shim = self.tmp / "shim" / "nc"
        nc_shim.write_text("#!/bin/sh\nexit 1\n", encoding="utf-8", newline="\n")
        nc_shim.chmod(0o755)
        self.addCleanup(nc_shim.unlink, missing_ok=True)

        r_before = self.run_sh(LINUX_SH, "status")
        self.assertEqual(r_before.returncode, 0, r_before.stderr)
        self.assertIn("config.json missing, users.json missing; run d1-linux.sh config", r_before.stdout)
        self.assertNotIn("start the emulator once", r_before.stdout)

        r_cfg = self.run_sh(LINUX_SH, "config")
        self.assertEqual(r_cfg.returncode, 0, r_cfg.stderr)

        r_after = self.run_sh(LINUX_SH, "status")
        self.assertEqual(r_after.returncode, 0, r_after.stderr)
        self.assertIn("config.json present, users.json present)", r_after.stdout)

    def test_linux_config_uses_portable_user_dir_when_present_and_sets_render_size(self):
        emu_dir = self.tmp / "emu"
        portable_user = emu_dir / "user"
        portable_user.mkdir(parents=True)

        r = self.run_sh(LINUX_SH, "config", D1_EMU=emu_dir.as_posix(), D1_WIDTH="2560", D1_HEIGHT="1440")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse((self.linux_user / "users.json").exists())
        self.assert_default_users_schema(portable_user / "users.json")
        cfg = json.loads((portable_user / "config.json").read_text(encoding="utf-8"))
        self.assertEqual(cfg["D1Video"], {"width": 2560, "height": 1440})
        # what the F10 panel saved survives the next start, at either size
        cfg["D1Video"]["fov"] = 90
        (portable_user / "config.json").write_text(json.dumps(cfg), encoding="utf-8")
        for size, want in ((("2560", "1440"), {"width": 2560, "height": 1440, "fov": 90}), (("1920", "1080"), {"fov": 90})):
            r = self.run_sh(LINUX_SH, "config", D1_EMU=emu_dir.as_posix(), D1_WIDTH=size[0], D1_HEIGHT=size[1])
            self.assertEqual(r.returncode, 0, r.stderr)
            cfg = json.loads((portable_user / "config.json").read_text(encoding="utf-8"))
            self.assertEqual(cfg["D1Video"], want)


if __name__ == "__main__":
    unittest.main()
