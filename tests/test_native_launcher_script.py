# SPDX-License-Identifier: GPL-2.0-or-later
"""Generated d1-linux-native.sh script behavior in native/launcher/d1-native-launcher.py (offline).

No Qt, servers, emulator, or game files needed. Shell syntax and runtime checks run with POSIX bash
and skip cleanly on Windows or when bash is unavailable.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_launcher_live_updates import load

REPO = Path(__file__).resolve().parents[1]
LAUNCHER = REPO / "native" / "launcher" / "d1-native-launcher.py"
BASH = None if os.name == "nt" else shutil.which("bash")
UNSET_SENTINEL = "__D1_SDL_UNSET__"


class NativeScriptWaylandSdlTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        app = self.app = load(LAUNCHER)
        app.CONF_DIR = root / "cfg"
        app.CONF = app.CONF_DIR / "linux.env"
        app.NATIVE_CONF = app.CONF_DIR / "native.env"
        app.D1N_SETTINGS = app.CONF_DIR / "settings.ini"
        app.write_native({"D1N_TIGER": REPO.as_posix()})

        script, err = app.native_script(env={"D1_DATA": (root / "data").as_posix()})
        self.assertIsNone(err)
        self.assertIsNotNone(script)
        self.assertTrue(script.is_file())
        self.script = script
        self.text = script.read_text(encoding="utf-8")

    def _native_block(self):
        start = self.text.index(self.app.NATIVE_SCRIPT_MARK)
        end = self.text.index("# <<< Project Tiger: Native", start)
        return self.text[start:end + len("# <<< Project Tiger: Native")]

    def _run_native_block_sdl(self, env_vars, nvidia=False):
        # A stand-in for the driver folder, so the host's own GPU doesn't decide the result.
        driver = self.script.parent / "nvidia-driver"
        if nvidia:
            driver.mkdir(exist_ok=True)
        block = self._native_block()
        self.assertIn("-d /proc/driver/nvidia", block)
        block = block.replace("/proc/driver/nvidia", driver.as_posix() if nvidia else driver.as_posix() + "-absent")
        snippet = "\n".join([
            "set -euo pipefail",
            block,
            f'"{BASH}" -c \'printf "%s" "${{SDL_VIDEODRIVER-{UNSET_SENTINEL}}}"\'',
        ])
        env = {"PATH": os.environ.get("PATH", "/usr/bin:/bin")}
        env.update(env_vars)
        r = subprocess.run(
            [BASH, "-c", snippet],
            capture_output=True,
            text=True,
            env=env,
            stdin=subprocess.DEVNULL,
            timeout=30,
        )
        self.assertEqual(r.returncode, 0, r.stderr)
        return None if r.stdout == UNSET_SENTINEL else r.stdout

    def test_generated_script_places_wayland_sdl_block_before_nvidia_x11_fallback(self):
        block = self._native_block()
        self.assertIn('if [[ -n "${WAYLAND_DISPLAY:-}" && -z "${SDL_VIDEODRIVER:-}" ]]; then', block)
        self.assertIn('export SDL_VIDEODRIVER="${SDL_VIDEO_DRIVER:-wayland,x11}"', block)
        self.assertLess(
            self.text.index('export SDL_VIDEODRIVER="${SDL_VIDEO_DRIVER:-wayland,x11}"'),
            self.text.index("export SDL_VIDEODRIVER=x11"),
        )

    @unittest.skipUnless(BASH, "needs POSIX bash")
    def test_generated_script_passes_bash_syntax_check(self):
        r = subprocess.run(
            [BASH, "-n", str(self.script)],
            capture_output=True,
            text=True,
            stdin=subprocess.DEVNULL,
            timeout=30,
        )
        self.assertEqual(r.returncode, 0, r.stderr)

    @unittest.skipUnless(BASH, "needs POSIX bash")
    def test_wayland_session_exports_wayland_x11_by_default(self):
        self.assertEqual(
            self._run_native_block_sdl({"WAYLAND_DISPLAY": "wayland-1"}),
            "wayland,x11",
        )

    @unittest.skipUnless(BASH, "needs POSIX bash")
    def test_wayland_session_respects_explicit_sdl_video_driver(self):
        self.assertEqual(
            self._run_native_block_sdl({"WAYLAND_DISPLAY": "wayland-1", "SDL_VIDEO_DRIVER": "x11"}),
            "x11",
        )

    @unittest.skipUnless(BASH, "needs POSIX bash")
    def test_wayland_session_respects_explicit_sdl_videodriver_override(self):
        self.assertEqual(
            self._run_native_block_sdl({"WAYLAND_DISPLAY": "wayland-1", "SDL_VIDEODRIVER": "x11"}),
            "x11",
        )
        self.assertEqual(
            self._run_native_block_sdl({
                "WAYLAND_DISPLAY": "wayland-1",
                "SDL_VIDEODRIVER": "x11",
                "SDL_VIDEO_DRIVER": "wayland",
            }),
            "x11",
        )

    @unittest.skipUnless(BASH, "needs POSIX bash")
    def test_nvidia_leaves_the_choice_to_the_release_script(self):
        self.assertIsNone(self._run_native_block_sdl({"WAYLAND_DISPLAY": "wayland-1"}, nvidia=True))
        self.assertEqual(
            self._run_native_block_sdl({"WAYLAND_DISPLAY": "wayland-1", "SDL_VIDEO_DRIVER": "wayland"}, nvidia=True),
            "wayland",
        )

    @unittest.skipUnless(BASH, "needs POSIX bash")
    def test_x11_session_leaves_sdl_videodriver_unset(self):
        self.assertIsNone(self._run_native_block_sdl({}))
        self.assertIsNone(self._run_native_block_sdl({"WAYLAND_DISPLAY": ""}))


if __name__ == "__main__":
    unittest.main()
