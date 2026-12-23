# SPDX-License-Identifier: GPL-2.0-or-later
"""Settings > "Match my monitor" (D1_FPS=monitor) on Linux and macOS, offline: the start scripts turn it into a number as the Windows launcher
does (monitorFpsCap and resolveMonitorFps in tools/launcher/src/session.cpp)."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_macos_tools import _func, find_bash

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = [(ROOT / p).read_text(encoding="utf-8") for p in ("linux/d1-linux.sh", "macos/d1-mac.sh")]
LAUNCHER = (ROOT / "linux" / "d1-launcher.py").read_text(encoding="utf-8")
BASH = find_bash()


@unittest.skipUnless(BASH, "needs bash")
class MonitorRate(unittest.TestCase):
    def game_sees(self, text, fps, hz):
        """D1_FPS in the game's environment, after the script's own lines and a profile with the default 60."""
        sets = "".join(f"export {k}={v!r}\n" for k, v in (("D1_FPS", fps), ("D1_LAUNCHER_MONITOR_HZ", hz)) if v is not None)
        code = ("set -euo pipefail\n" + sets + _func(text, "resolve_monitor_fps") + "\n}\nresolve_monitor_fps\nexport_discord_knobs() { :; }\n" + _func(text, "apply_emu_env")
                 + "\n}\napply_emu_env emulator.env\nprintenv D1_FPS\n")
        env = {k: v for k, v in os.environ.items() if not k.startswith("D1_")}
        with tempfile.TemporaryDirectory() as tmp:          # a real file, by its name: the Windows runner's bash has no /dev/stdin
            (Path(tmp) / "emulator.env").write_text("D1_FPS=60\n", encoding="utf-8", newline="\n")
            r = subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30, cwd=tmp, env=env, stdin=subprocess.DEVNULL)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout.strip()

    def test_the_cap_is_the_refresh_rate_minus_3(self):
        for text in SCRIPTS:
            for hz, cap in (("144", "141"), ("60", "57"), ("165", "162"), ("24", "30"), ("2", "30"), ("5000", "1000")):
                self.assertEqual(self.game_sees(text, "monitor", hz), cap, hz)

    def test_an_unknown_rate_leaves_the_default_and_the_word_never_reaches_the_game(self):
        for text in SCRIPTS:
            for hz in (None, "", "0", "1", "-1", "59.94", "x", "144; echo 9"):
                self.assertEqual(self.game_sees(text, "monitor", hz), "60", hz)

    def test_other_choices_do_not_look_at_the_monitor(self):
        for text in SCRIPTS:
            for fps, want in (("120", "120"), ("0", "0"), (None, "60")):
                self.assertEqual(self.game_sees(text, fps, "144"), want)


class Wiring(unittest.TestCase):
    def test_the_scripts_resolve_it_right_after_the_settings_file(self):
        for text in SCRIPTS:
            self.assertLess(text.index('. "$CONF"'), text.index("\nresolve_monitor_fps\n"))
            self.assertLess(text.index("\nresolve_monitor_fps\n"), text.index("\napply_emu_env() {"))

    def test_the_launcher_offers_it_and_gives_the_rate(self):
        self.assertIn('("Match my monitor", "monitor")', LAUNCHER)
        self.assertIn('env.insert("D1_LAUNCHER_MONITOR_HZ", str(round(self.screen().refreshRate())))', LAUNCHER)


if __name__ == "__main__":
    unittest.main()
