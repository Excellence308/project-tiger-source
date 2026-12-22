# SPDX-License-Identifier: GPL-2.0-or-later
"""F10 and the Linux native launcher share settings.ini. No Qt, servers or game needed."""
import os
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_launcher_live_updates import load
from test_macos_tools import _func, find_bash

REPO = Path(__file__).resolve().parents[1]
LAUNCHER = REPO / "linux" / "d1-launcher.py"
LINUX_SH = REPO / "linux" / "d1-linux.sh"
NATIVE_WRAPPER = REPO / "native" / "launcher" / "d1-native-launcher.py"
NATIVE_EMU = REPO / "native" / "d1native-emu.sh"
BASH = find_bash()


class NativeSettingsTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        app = self.app = load(LAUNCHER)
        app.enable_native(Path(__file__).resolve().parents[1] / "native")
        app.CONF_DIR = Path(tmp.name)
        app.CONF = app.CONF_DIR / "linux.env"
        app.NATIVE_CONF = app.CONF_DIR / "native.env"
        app.D1N_SETTINGS = app.CONF_DIR / "settings.ini"

        # The Qt stand-ins skip widget construction. Use the real page methods
        # and choice values, with no button graphics or post-save setup work.
        page = self.page = app.Launcher()
        page.nf = {k: app.PillChoice([]) for k in ("fps", "stats", "fullscreen")}
        for choice in page.nf.values():
            choice.buttons = []
        page.f = {}
        page.tiger_edit = Mock()
        page.tiger_edit.text.return_value = ""
        page.tabs = Mock()
        page.release_pill = Mock()
        for name in ("load_what_works", "say", "set_banner", "refresh_all", "ensure_script"):
            setattr(page, name, Mock())

    def test_reopen_refreshes_f10_choices_and_save_only_writes_edits(self):
        self.app.write_ini({"fps": "60", "stats": "0", "key.1": "12 0"})
        self.page.go(2)
        self.assertEqual(self.page.nf["fps"].value(), "60")
        self.page.go(0)
        self.app.write_ini({"fps": "120", "stats": "2"})
        self.page.go(2)
        self.assertEqual(self.page.nf["fps"].value(), "120")
        self.assertEqual(self.page.nf["stats"].value(), "2")

        # F10 changes the rate again while the launcher page is still open.
        self.app.write_ini({"fps": "144", "teleport_distance": "12.000"})
        self.page.nf["stats"].set_value("1")
        self.page.save_settings()
        self.assertEqual(self.app.read_ini(), {
            "fps": "144", "stats": "1", "key.1": "12 0", "teleport_distance": "12.000",
        })

    def test_f10_window_mode_overrides_legacy_choice_and_default_clears_both(self):
        self.app.write_native({"D1N_FULLSCREEN": "1"})
        self.page.go(2)
        self.assertEqual(self.page.nf["fullscreen"].value(), "1")
        self.app.write_ini({"fullscreen": "0"})
        self.page.go(2)
        self.assertEqual(self.page.nf["fullscreen"].value(), "0")
        self.page.nf["fullscreen"].set_value("")
        self.page.save_settings()
        self.assertNotIn("fullscreen", self.app.read_ini())
        self.assertNotIn("D1N_FULLSCREEN", self.app.read_native())

    def test_native_wrapper_is_thin_delegator_without_fork_or_script_patching(self):
        text = NATIVE_WRAPPER.read_text(encoding="utf-8")
        self.assertLess(len(text.splitlines()), 120)
        self.assertIn("--native", text)
        self.assertIn("d1-launcher.py", text)
        self.assertNotIn("native_script", text)
        self.assertNotIn("d1-linux-native.sh", text)

    def test_d1native_emu_has_no_developer_paths_or_launch_time_make(self):
        text = NATIVE_EMU.read_text(encoding="utf-8")
        self.assertNotIn("Projects/project-tiger-shadps4", text)
        self.assertNotIn("make -C", text.split("exit 1")[0])
        self.assertIn("--capabilities", text)


@unittest.skipUnless(BASH and sys.platform != "win32", "needs POSIX bash")
class CapabilitiesAndShellContractTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.tmp = Path(self._tmp.name)

    def _write_exec(self, name, content):
        p = self.tmp / name
        p.write_text(content, encoding="utf-8")
        p.chmod(p.stat().st_mode | stat.S_IXUSR)
        return p

    def test_launcher_emu_contained_prefers_capabilities_and_falls_back_for_legacy_shadps4(self):
        app = load(LAUNCHER)
        app._contained_cache.clear()
        # 1. Structured --capabilities client (no D1_NET_CONTAINED string anywhere in file).
        cap_bin = self._write_exec("d1native", "#!/bin/sh\nif [ \"$1\" = \"--capabilities\" ]; then printf 'contained-net\\nlow-port-offset\\n'; exit 0; fi\nexit 1\n")
        self.assertEqual(app.emu_contained({"D1_CLIENT": "d1native", "D1_EMU_BIN": str(cap_bin)}), (True, True))

        # 2. Capabilities with only contained-net.
        cap_only = self._write_exec("cap-only", "#!/bin/sh\nif [ \"$1\" = \"--capabilities\" ]; then printf 'contained-net\\n'; exit 0; fi\nexit 1\n")
        self.assertEqual(app.emu_contained({"D1_CLIENT": "d1native", "D1_EMU_BIN": str(cap_only)}), (True, False))

        # 3. Legacy shadps4 binary: --capabilities exits non-zero, falls back to byte-grep.
        legacy = self._write_exec("shadps4", "#!/bin/sh\n# legacy D1_NET_CONTAINED D1_NET_LOW_PORT_OFFSET\nexit 2\n")
        self.assertEqual(app.emu_contained({"D1_CLIENT": "shadps4", "D1_EMU_BIN": str(legacy)}), (True, True))

        # 4. d1native binary without --capabilities does NOT byte-grep.
        old_native = self._write_exec("d1native-old", "#!/bin/sh\n# D1_NET_CONTAINED\nexit 2\n")
        self.assertEqual(app.emu_contained({"D1_CLIENT": "d1native", "D1_EMU_BIN": str(old_native)}), (False, False))

    def test_d1native_emu_capabilities_passthrough_and_missing_binary_error(self):
        d = self.tmp / "nat"
        d.mkdir()
        emu = d / "d1native-emu.sh"
        emu.write_text(NATIVE_EMU.read_text(encoding="utf-8"), encoding="utf-8")
        emu.chmod(0o755)
        # Missing d1native: --capabilities fails cleanly, normal run prints actionable error without running make.
        r_cap = subprocess.run([BASH, str(emu), "--capabilities"], check=False, capture_output=True, text=True, timeout=10)
        self.assertNotEqual(r_cap.returncode, 0)
        r_run = subprocess.run([BASH, str(emu), "-g", str(self.tmp / "eboot.bin")], check=False, capture_output=True, text=True, timeout=10)
        self.assertNotEqual(r_run.returncode, 0)
        self.assertIn("is not built", r_run.stderr)

        # Present d1native: --capabilities passes straight through.
        stub = d / "d1native"
        stub.write_text("#!/bin/sh\nif [ \"$1\" = \"--capabilities\" ]; then printf 'contained-net\\nlow-port-offset\\n'; exit 0; fi\nexit 1\n", encoding="utf-8")
        stub.chmod(0o755)
        r_ok = subprocess.run([BASH, str(emu), "--capabilities"], check=False, capture_output=True, text=True, timeout=10)
        self.assertEqual(r_ok.returncode, 0, r_ok.stderr)
        self.assertEqual(r_ok.stdout.splitlines(), ["contained-net", "low-port-offset"])

    def test_linux_sh_choose_net_and_declarative_tower_npcs(self):
        sh_text = LINUX_SH.read_text(encoding="utf-8")
        stub = self._write_exec("d1native-cap", "#!/bin/sh\nif [ \"$1\" = \"--capabilities\" ]; then printf 'contained-net\\nlow-port-offset\\n'; exit 0; fi\nexit 1\n")
        snippet = "\n".join([
            "set -euo pipefail",
            "say() { printf '%s\\n' \"$*\"; }",
            "has_cmd() { command -v \"$1\" >/dev/null 2>&1; }",
            "D1_CLIENT=d1native",
            "LAB_IP=10.77.0.2; CONTAINED_HOST=127.77.0.2; LOW_PORT_OFFSET=20000",
            "NET=lab; OFFSET=0; HOST_IP=\"$LAB_IP\"",
            f'EMU_EXE="{stub.as_posix()}"; EMU_GREP="$EMU_EXE"',
            "EMU_CAPS_EXE=''; EMU_CAPS_PROBED=0; EMU_CAPS_OUT=''",
            "emu_has() { [[ -f \"$EMU_GREP\" ]] && grep -aq -- \"$1\" \"$EMU_GREP\"; }",
            _func(sh_text, "probe_client_caps"), "}",
            _func(sh_text, "client_has_cap"), "}",
            _func(sh_text, "choose_net"), "}",
            _func(sh_text, "tower_npcs"), "}",
            "choose_net hosted",
            "tower_npcs /tmp",
            'printf "NET=%s HOST=%s OFFSET=%s TOWER=%s AUTH=%s\\n" "$NET" "$HOST_IP" "$OFFSET" "${D1_AH_TOWER_ALL_AREAS:-}" "${D1_AH_SENSOR_AUTHORITY:-}"',
        ])
        r = subprocess.run([BASH, "-c", snippet], check=False, capture_output=True, text=True, timeout=15)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.strip(), "NET=contained HOST=127.77.0.2 OFFSET=20000 TOWER=1 AUTH=3,1,0")

    def test_linux_sh_client_pid_reads_pidfile(self):
        sh_text = LINUX_SH.read_text(encoding="utf-8")
        pid_dir = self.tmp / "pids"
        pid_dir.mkdir()
        # Use our own PID with a patched pid_is check matching our own cmdline to verify PID-file priority.
        pidfile = pid_dir / "client.pid"
        pidfile.write_text(f"{os.getpid()}\n", encoding="utf-8")
        snippet = "\n".join([
            "set -euo pipefail",
            f'CLIENT_PIDFILE="{pidfile.as_posix()}"',
            "has_cmd() { return 1; }",
            "pid_is() { return 0; }",
            _func(sh_text, "client_pid"), "}",
            "client_pid",
        ])
        r = subprocess.run([BASH, "-c", snippet], check=False, capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.strip(), str(os.getpid()))
