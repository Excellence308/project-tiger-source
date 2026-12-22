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

    def test_settings_are_saved_under_the_new_names_and_the_old_ones_leave_the_file(self):
        self.assertIn('for _new, older in SETTING_NAMES:\n            upd[older] = ""', LAUNCHER)
        self.assertIn('self.f["D1_LAUNCHER_FPS60"] = Switch()', LAUNCHER)
        self.assertIn('upd["D1_LAUNCHER_WIDTH"], upd["D1_LAUNCHER_HEIGHT"]', LAUNCHER)


class SameNamesAsWindows(unittest.TestCase):
    def test_the_windows_launcher_uses_these_names(self):
        for new, _old in NAMES:
            self.assertIn(new, WINDOWS, new)


if __name__ == "__main__":
    unittest.main()
