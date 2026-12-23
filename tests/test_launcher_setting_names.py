# SPDX-License-Identifier: GPL-2.0-or-later
"""One set of setting names on all three systems (the Display group): the Windows launcher's D1_LAUNCHER_FPS60, D1_LAUNCHER_WIDTH and
D1_LAUNCHER_HEIGHT. Linux's older D1_FPS60, D1_WIDTH and D1_HEIGHT are still read, so nobody loses a setting. Offline.
"""
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_macos_tools import _func, find_bash

ROOT = Path(__file__).resolve().parents[1]
SH = (ROOT / "linux" / "d1-linux.sh").read_text(encoding="utf-8")
LAUNCHER = (ROOT / "linux" / "d1-launcher.py").read_text(encoding="utf-8")
WINDOWS = (ROOT / "tools" / "launcher" / "Start-D1Session.ps1").read_text(encoding="utf-8")
BASH = find_bash()
NAMES = (("D1_LAUNCHER_FPS60", "D1_FPS60"), ("D1_LAUNCHER_WIDTH", "D1_WIDTH"), ("D1_LAUNCHER_HEIGHT", "D1_HEIGHT"))


def script_sees(env):
    """(D1_FPS60, D1_WIDTH, D1_HEIGHT) after adopt_setting_names, for a settings environment like this one."""
    sets = "".join(f"{k}={shlex.quote(v)}\n" for k, v in env.items())
    code = sets + _func(SH, "adopt_setting_names") + '\n}\nadopt_setting_names\nprintf "%s|%s|%s" "${D1_FPS60-}" "${D1_WIDTH-}" "${D1_HEIGHT-}"\n'
    r = subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30, env={"PATH": "/usr/bin:/bin"})
    assert r.returncode == 0, r.stderr
    return tuple(r.stdout.split("|"))


def launcher_read_env(text):
    """read_env of d1-launcher.py on a settings file with this text (no release folder)."""
    start = LAUNCHER.index("SETTING_NAMES = (")
    end = LAUNCHER.index("def write_env(")
    with tempfile.TemporaryDirectory() as tmp:
        conf = Path(tmp) / "linux.env"
        conf.write_text(text, encoding="utf-8")
        ns = {"shlex": shlex, "CONF": conf, "REL": None}
        exec(LAUNCHER[start:end], ns)
        return ns["read_env"]()


@unittest.skipUnless(BASH, "needs bash")
class ScriptNames(unittest.TestCase):
    def test_the_older_names_still_work(self):
        self.assertEqual(script_sees({"D1_FPS60": "1", "D1_WIDTH": "2560", "D1_HEIGHT": "1440"}), ("1", "2560", "1440"))

    def test_the_windows_names_are_adopted(self):
        self.assertEqual(script_sees({"D1_LAUNCHER_FPS60": "1", "D1_LAUNCHER_WIDTH": "2560", "D1_LAUNCHER_HEIGHT": "1440"}), ("1", "2560", "1440"))

    def test_the_new_name_wins_when_both_are_there(self):
        self.assertEqual(script_sees({"D1_LAUNCHER_WIDTH": "1280", "D1_WIDTH": "2560", "D1_LAUNCHER_HEIGHT": "720", "D1_HEIGHT": "1440"})[1:], ("1280", "720"))
        self.assertEqual(script_sees({"D1_LAUNCHER_FPS60": "0", "D1_FPS60": "1"})[0], "")           # the Windows rule: 0 is off, anything else on
        self.assertEqual(script_sees({"D1_LAUNCHER_FPS60": "yes"})[0], "1")

    def test_nothing_set_stays_unset(self):
        self.assertEqual(script_sees({}), ("", "", ""))


class LauncherNames(unittest.TestCase):
    def test_a_file_from_before_is_read_under_the_new_names(self):
        env = launcher_read_env("D1_FPS60=1\nD1_WIDTH=2560\nD1_HEIGHT=1440\n")
        self.assertEqual((env["D1_LAUNCHER_FPS60"], env["D1_LAUNCHER_WIDTH"], env["D1_LAUNCHER_HEIGHT"]), ("1", "2560", "1440"))

    def test_a_new_name_in_the_file_is_not_overwritten_by_an_old_one(self):
        env = launcher_read_env("D1_LAUNCHER_WIDTH=1280\nD1_WIDTH=2560\n")
        self.assertEqual(env["D1_LAUNCHER_WIDTH"], "1280")

    def test_the_60hz_switch_reads_the_same_in_the_launcher_and_in_the_script(self):
        for text in ("D1_LAUNCHER_FPS60=yes", "D1_LAUNCHER_FPS60=1", "D1_LAUNCHER_FPS60=0", "D1_LAUNCHER_FPS60=", "D1_FPS60=1", "D1_FPS60=yes", "D1_FPS60=0",
                     "D1_LAUNCHER_FPS60=0\nD1_FPS60=1", "D1_LAUNCHER_FPS60=\nD1_FPS60=1", ""):
            on = launcher_read_env(text + "\n").get("D1_LAUNCHER_FPS60") == "1"       # what the switch shows
            if BASH:
                env = dict(line.split("=", 1) for line in text.splitlines())
                self.assertEqual(on, script_sees(env)[0] == "1", repr(text))        # client_patch takes the 60 Hz patch for 1 only
        self.assertEqual(launcher_read_env("D1_LAUNCHER_FPS60=yes\n")["D1_LAUNCHER_FPS60"], "1")

    def test_a_save_writes_both_names_so_an_older_launcher_keeps_the_settings(self):
        ns = {}
        exec(LAUNCHER[LAUNCHER.index("SETTING_NAMES = ("):LAUNCHER.index("def read_env(")], ns)
        saved = ns["with_older_names"]({"D1_LAUNCHER_FPS60": "1", "D1_LAUNCHER_WIDTH": "2560", "D1_LAUNCHER_HEIGHT": "1440", "D1_FPS": "120"})
        for new, old in NAMES:
            self.assertEqual(saved[old], saved[new], old)
        self.assertEqual(saved["D1_FPS"], "120")
        off = ns["with_older_names"]({"D1_LAUNCHER_FPS60": "", "D1_LAUNCHER_WIDTH": "", "D1_LAUNCHER_HEIGHT": ""})
        self.assertTrue(all(off[old] == "" for _new, old in NAMES))            # off and the default size remove both lines: the old one cannot bring it back
        self.assertEqual(ns["with_older_names"]({"D1_GAME": "x"}), {"D1_GAME": "x"})      # a write of something else touches neither
        self.assertIn("write_env(with_older_names(upd))", LAUNCHER)


class SameNamesAsWindows(unittest.TestCase):
    def test_the_windows_launcher_uses_these_names(self):
        for new, _old in NAMES:
            self.assertIn(new, WINDOWS, new)


class NetworkName(unittest.TestCase):
    def test_the_network_setting_has_the_name_each_platforms_script_reads(self):
        line = next(l for l in LAUNCHER.splitlines() if l.startswith("NET_KEY = "))
        for mac, script in ((False, SH), (True, (ROOT / "macos" / "d1-mac.sh").read_text(encoding="utf-8"))):
            key = eval(line.split("=", 1)[1].split("#")[0], {"MAC": mac})
            self.assertIn('local want="${%s:-auto}"' % key, script)
        self.assertIn("self.f[NET_KEY] = QComboBox()", LAUNCHER)  # the settings window saves under that name


if __name__ == "__main__":
    unittest.main()
