# SPDX-License-Identifier: GPL-2.0-or-later
"""The opt-in Guardian creation on This PC (D1_CREATE_GUARDIAN) on Linux and macOS, and the Linux launcher's "Start over on This PC".

Offline: the creation block of each run script is cut out and run on its own (no emulator, no servers); store-dir and running are the
real subcommands of linux/d1-linux.sh with a throw-away home and data folder. Nothing here starts a game or a server.
"""
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path, PurePosixPath, PureWindowsPath
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_launcher_live_updates import L  # the launcher module, loaded with stand-in Qt classes
from test_macos_tools import find_bash

ROOT = Path(__file__).resolve().parents[1]

REPO = Path(__file__).resolve().parents[1]
LINUX_SH = REPO / "linux" / "d1-linux.sh"
MAC_SH = REPO / "macos" / "d1-mac.sh"
BASH = find_bash()


ALWAYS = "    # The game's own character creation at sign-in (see the header), always"


def creation_block(text: str) -> str:
    """The creation block as the script has it: on Linux the always-on one (from its comment to the end of its Mission 1 `if`),
    on macOS the opt-in `if [[ "${D1_CREATE_GUARDIAN:-}" == 1 ]]; then ... fi`."""
    start = text.index(ALWAYS) if ALWAYS in text else text.index('    if [[ "${D1_CREATE_GUARDIAN:-}" == 1 ]]; then')
    end = text.index("\n    fi\n", start) + len("\n    fi\n")
    return text[start:end]


def run_block(block: str, session: str, create: str | None, src: str) -> dict:
    """Run the block with the variables the scripts have at that point and return the D1_* environment it leaves."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("D1_")}
    if create is not None:
        env["D1_CREATE_GUARDIAN"] = create
    code = f'want={session}; set -- {session}; out=/run; D1_SRC="$1"; {block}\nenv | grep "^D1_" | sort'
    r = subprocess.run([BASH, "-c", code.replace('D1_SRC="$1"', f'D1_SRC="{src}"'), "x", session], capture_output=True, text=True, env=env,
                       stdin=subprocess.DEVNULL, timeout=60)
    assert r.returncode == 0, r.stderr
    got = dict(line.split("=", 1) for line in r.stdout.splitlines() if "=" in line)
    got.pop("D1_CREATE_GUARDIAN", None)   # the input, not something the block set
    return got


@unittest.skipUnless(BASH, "no bash to run the scripts' creation block")
class CreationBlockTests(unittest.TestCase):
    def check(self, script: Path, always: bool = False):
        text = script.read_text(encoding="utf-8")
        block = creation_block(text)
        with tempfile.TemporaryDirectory() as src:
            for session in ("orbit", "mission1"):
                with self.subTest(script=script.name, session=session):
                    # The same isolated opt-in environment is the oracle for every off value.
                    on = run_block(block, session, "1", src)
                    if always:   # Linux offers creation on every This PC run: D1_CREATE_GUARDIAN changes nothing
                        for create in (None, "", "0"):
                            self.assertEqual(run_block(block, session, create, src), on, f"create={create!r}")
                    else:
                        for create in (None, "", "0"):   # creation off: the environment is unchanged
                            self.assertEqual(run_block(block, session, create, src), {}, f"create={create!r}")
                    self.assertEqual(on.get("D1_CREATE_IF_NEW"), "1")
                    if session == "mission1":   # the Mission 1 session has no store of its own: it gets the Orbit session's knobs
                        for k in ("D1_STORE", "D1_CREATION_FLAGS", "D1_STORE_CONTROL", "D1_CHARACTER_USER_DATA"):
                            self.assertIn(k, on)
                    else:
                        self.assertEqual(set(on), {"D1_CREATE_IF_NEW"})

    def test_linux(self):
        self.check(LINUX_SH, always=True)

    def test_macos(self):
        self.check(MAC_SH)

    def test_create_if_new_is_set_only_in_that_block(self):
        for script in (LINUX_SH, MAC_SH):
            text = script.read_text(encoding="utf-8")
            code = [l for l in text.replace(creation_block(text), "").splitlines() if not l.lstrip().startswith("#")]
            self.assertFalse([l for l in code if "D1_CREATE_IF_NEW" in l], script.name)


@unittest.skipUnless(BASH, "no bash to run d1-linux.sh")
class StoreDirAndRunningTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = Path(self.tmp.name)
        self.home, self.data = t / "home", t / "data"
        shim = t / "shim"
        shim.mkdir()
        # d1-linux.sh calls python3; give it one that is this interpreter where the machine has none
        (shim / "python3").write_text(f'#!/bin/sh\nexec "{Path(sys.executable).as_posix()}" "$@"\n', encoding="utf-8", newline="\n")
        (shim / "python3").chmod(0o755)
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("D1_")}
        self.env.update(PATH=f"{shim.as_posix()}{os.pathsep}{os.environ['PATH']}", HOME=self.home.as_posix(), D1_SRC=REPO.as_posix(),
                        D1_DATA=self.data.as_posix(), XDG_CONFIG_HOME=(t / "cfg").as_posix())
        self.default = f"{self.home.as_posix()}/.d1reimagined/player-store"

    def tearDown(self):
        self.tmp.cleanup()

    def sh(self, *args, **env):
        return subprocess.run([BASH, str(LINUX_SH), *args], capture_output=True, text=True, env={**self.env, **env}, stdin=subprocess.DEVNULL, timeout=60)

    def test_orbit_and_mission1_use_the_responders_default_unless_the_environment_names_one(self):
        for session in ("orbit", "mission1"):
            r = self.sh("store-dir", session)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertTrue(r.stdout.strip().endswith("/.d1reimagined/player-store"), r.stdout)
        # a session's profile that unsets the folder (the Orbit tile's does) is not overridden by the environment of the launcher
        self.assertTrue(self.sh("store-dir", "orbit", D1_STORE_DIR="/x/env-store").stdout.strip().endswith("/.d1reimagined/player-store"))
        self.assertEqual(self.sh("store-dir", "mission1", D1_STORE_DIR="/x/env-store").stdout.strip(), "/x/env-store")

    def test_a_profile_that_sets_its_own_folder_wins_over_the_environment(self):
        prof = Path(self.tmp.name) / "own.env"
        prof.write_text("[server]\nD1_STORE=1\nD1_STORE_DIR=${STAGING}/player-store-own\n", encoding="utf-8", newline="\n")
        r = self.sh("store-dir", prof.as_posix(), D1_STORE_DIR="/x/env-store")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.strip(), f"{self.data.as_posix()}/staging/player-store-own")

    def test_running_sees_the_servers_ports(self):
        self.assertEqual(self.sh("running").returncode, 1)
        s = socket.socket()
        try:
            try:
                s.bind(("127.0.0.1", 4110))
            except OSError:
                self.skipTest("port 4110 is in use here")
            s.listen(1)
            self.assertEqual(self.sh("running").returncode, 0)
        finally:
            s.close()


class StartOverTests(unittest.TestCase):
    """Launcher.on_start_over_local with a stand-in window: which folder moves, and when it must not."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.shown = []
        shown, answer = self.shown, {"yes": True}
        self.answer = answer

        class Box:
            class StandardButton:
                Yes, No = 1, 2          # flags, as Qt's are

            @staticmethod
            def information(_w, title, text): shown.append(("info", text))

            @staticmethod
            def warning(_w, title, text): shown.append(("warn", text))

            @staticmethod
            def question(_w, title, text, buttons, default):
                shown.append(("ask", text))
                answer["asked"] = (buttons, default)
                return 1 if answer["yes"] else 2

        self.saved = (L.QMessageBox, L.local_store_dir, L.local_session_running)
        L.QMessageBox = Box
        self.store = Path(self.tmp.name) / "player-store"
        L.local_store_dir = lambda script, session: self.store
        L.local_session_running = lambda script: False
        self.win = types.SimpleNamespace(proc=None, items_proc=None, script=Path("d1-linux.sh"), say=lambda *_: None,
                                         set_banner=lambda *_: None, session=types.SimpleNamespace(currentData=lambda: "auto"),
                                         f={"D1_CREATE_GUARDIAN": types.SimpleNamespace(value=lambda: "1")})

    def tearDown(self):
        L.QMessageBox, L.local_store_dir, L.local_session_running = self.saved
        self.tmp.cleanup()

    def start_over(self):
        L.Launcher.on_start_over_local(self.win)

    def asides(self):
        return [p for p in self.store.parent.iterdir() if p.name.startswith("player-store.")]

    def test_moves_the_folder_the_script_names_aside(self):
        self.store.mkdir()
        (self.store / "account-1.json").write_text("{}", encoding="utf-8")
        self.start_over()
        self.assertFalse(self.store.exists())
        (aside,) = self.asides()
        self.assertTrue((aside / "account-1.json").is_file())   # nothing deleted

    def test_says_so_when_no_guardian_is_saved(self):
        self.start_over()
        self.assertEqual([k for k, _ in self.shown], ["info"])
        self.assertIn("No Guardian", self.shown[0][1])
        self.assertEqual(self.asides(), [])

    def test_declining_moves_nothing(self):
        self.store.mkdir()
        (self.store / "a").write_text("x", encoding="utf-8")
        self.answer["yes"] = False
        self.start_over()
        self.assertTrue((self.store / "a").is_file())
        self.assertEqual(self.answer["asked"], (1 | 2, 2))      # Yes and No, and Enter is No: it keeps the Guardian

    def test_refuses_while_any_session_runs(self):
        self.store.mkdir()
        (self.store / "a").write_text("x", encoding="utf-8")
        L.local_session_running = lambda script: True   # d1-linux.sh running: a run from a terminal counts too
        self.start_over()
        self.assertTrue((self.store / "a").is_file())
        self.assertEqual([k for k, _ in self.shown], ["info"])

    def test_refuses_while_the_launchers_own_run_goes(self):
        self.store.mkdir()
        (self.store / "a").write_text("x", encoding="utf-8")
        self.win.proc = object()
        self.start_over()
        self.assertTrue((self.store / "a").is_file())
        # what the player can do about it, in the same words as on Windows
        said = self.shown[-1][1]
        self.assertEqual(said, "Close the game first. If you opened the item manager, close Destiny and open it again.")
        self.assertIn(f'"{said}"', (ROOT / "tools" / "launcher" / "src" / "destiny_main.cpp").read_text(encoding="utf-8"))

    def test_the_kept_folder_is_named_from_the_home_folder_on_every_system(self):
        for kind, home, inside, outside in ((PurePosixPath, "/h/player", "/h/player/.d1reimagined/player-store.1", "/mnt/x/player-store.1"),
                                            (PureWindowsPath, r"C:\h\player", r"C:\h\player\.d1reimagined\player-store.1", r"D:\x\player-store.1")):
            with mock.patch.object(L.Path, "home", return_value=kind(home)):
                self.assertIn(" ~/.d1reimagined/player-store.1. ", L.start_over_done(kind(inside)))
                self.assertIn(f" {outside}. ", L.start_over_done(kind(outside)))
                self.assertIn(f" {home}2", L.start_over_done(kind(home + "2") / "s"))          # a name that only begins like it is not inside

    def test_unknown_store_is_reported_not_guessed(self):
        L.local_store_dir = lambda script, session: None
        self.start_over()
        self.assertEqual([k for k, _ in self.shown], ["warn"])


@unittest.skipUnless(find_bash() and os.name != "nt", "runs the start scripts")
class StoreDirTests(unittest.TestCase):
    """d1-linux.sh and d1-mac.sh store-dir: where the This PC session keeps the Guardian, from the real profile."""

    def test_the_default_folder_on_both_and_creation_is_open_there(self):
        with tempfile.TemporaryDirectory() as tmp:
            env = {"PATH": os.environ["PATH"], "HOME": tmp, "D1_SRC": str(ROOT), "D1_GAME": tmp}
            for script in ("linux/d1-linux.sh", "macos/d1-mac.sh"):
                r = subprocess.run([find_bash(), str(ROOT / script), "store-dir", "orbit"], capture_output=True, text=True, timeout=60, env=env)
                self.assertEqual((r.returncode, r.stdout.strip()), (0, f"{tmp}/.d1reimagined/player-store"), (script, r.stderr))
                r = subprocess.run([find_bash(), str(ROOT / script), "store-dir", "orbit"], capture_output=True, text=True, timeout=60, env={**env, "D1_STORE_SUFFIX": "-test"})
                self.assertEqual(r.stdout.strip(), f"{tmp}/.d1reimagined/player-store-test", script)
            out = Path(tmp) / "profile"
            subprocess.run([sys.executable, "-I", str(ROOT / "macos" / "d1-profile.py"), str(ROOT / "tools/launcher/session-base.env"), str(out), f"REPO={ROOT}", "FIXTURES=/f",
                            f"PROFILES={ROOT}/ps4/profiles", "RUN=/r", "BIN=/b", "STAGING=/s", "ROOT=/x", "TOOLS=/t", "WORKSPACE=/w"], check=True, capture_output=True, timeout=60)
            server = (out / "server.env").read_text(encoding="utf-8").splitlines()
            # with no Guardian saved the servers offer the game's character creation: this is what Start over counts on, on all three systems
            self.assertIn("D1_CREATE_IF_NEW=1", server)
            self.assertIn("D1_STORE=1", server)
            # and that Guardian plays A Guardian Rises as on Our servers (new_guardian_env in ps4/hosting/d1-set-run)
            hosting = ROOT / "ps4" / "hosting"
            mission = (hosting / "sessions" / "mission1.env").read_text(encoding="utf-8").splitlines()
            (authority,) = re.findall(r"D1_AH_SENSOR_AUTHORITY_ACTIVITIES=([\d,]+)", (hosting / "d1-set-run").read_text(encoding="utf-8"))
            self.assertIn(f"D1_AH_SENSOR_AUTHORITY_ACTIVITIES={authority}", server)
            for key in ("D1_LOOT_GRANT", "D1_LOOT_GRANT_ROSTER", "D1_AH_MISSION_STEPS", "D1_AH_SENSOR_AUTHORITY"):
                (want,) = [x for x in mission if x.startswith(key + "=")]
                self.assertIn(want.replace("${FIXTURES}", "/f"), server)
            self.assertIn("D1_CREATED_FIXTURES=/f/characters", server)

    def test_both_scripts_start_the_post_game_watch_beside_an_orbit_session(self):
        for script in (LINUX_SH, MAC_SH):
            text = script.read_text(encoding="utf-8")
            run = text[text.index("\ncmd_run() {"):]
            run = run[:run.index("\n}\n")]
            self.assertIn('d1-postgame-watch.py" "$out" "$out" "$D1_SRC/ps4/fixtures/56578" "$ah_pid"', run, script.name)


@unittest.skipUnless(find_bash(), "needs bash")
class TestServerStoreTests(unittest.TestCase):
    """The Test server on This PC has its own Guardian (D1_STORE_SUFFIX=-test from the launcher) on Linux and macOS, as on Windows."""

    def test_the_servers_get_the_folder_with_the_suffix_and_this_pc_keeps_its_own(self):
        for script in (LINUX_SH, MAC_SH):
            text = script.read_text(encoding="utf-8")
            (line,) = [x for x in text.splitlines() if "D1_STORE_SUFFIX" in x and "export D1_STORE_DIR=" in x]
            run = text[text.index("\ncmd_run() {"):]
            self.assertLess(run.index('done < "$out/profile/server.env"'), run.index(line), script.name)      # after the profile, which unsets D1_STORE_DIR
            self.assertLess(run.index(line), run.index("/d1-responder\" --bind"), script.name)               # before the servers start
            for before, want in (("", "/h/.d1reimagined/player-store"), ("D1_STORE_DIR=/other/store", "/other/store")):
                for suffix in ("", "-test"):
                    code = f'set -euo pipefail\nHOME=/h\n{before}\nD1_STORE_SUFFIX="{suffix}"\n{line}\nprintf "%s" "${{D1_STORE_DIR:-unset}}"\n'
                    r = subprocess.run([find_bash(), "-c", code], capture_output=True, text=True, timeout=30, stdin=subprocess.DEVNULL)
                    self.assertEqual((r.returncode, r.stdout), (0, want + suffix if suffix else (want if before else "unset")), (script.name, r.stderr))


if __name__ == "__main__":
    unittest.main()
