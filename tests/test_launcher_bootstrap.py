# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""linux/d1-bootstrap.sh: the starters run it, the release scripts ship it, its pins are well formed. Offline; nothing is downloaded."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path

from test_macos_tools import find_bash

ROOT = Path(__file__).resolve().parents[1]
BOOT = (ROOT / "linux" / "d1-bootstrap.sh").read_text(encoding="utf-8")


class Bootstrap(unittest.TestCase):
    def test_syntax(self):
        # Windows runners' plain "bash" is a WSL stub with no distribution: find_bash picks Git for Windows' bash.
        bash = find_bash()
        if not bash:
            self.skipTest("no bash")
        subprocess.run([bash, "-n"], input=BOOT.replace("\r\n", "\n"), text=True, check=True)

    def test_python_builds_are_pinned_by_sha256_for_all_four_platforms(self):
        sums = re.findall(r"^([0-9a-f]{64}) (\S+)$", BOOT, re.M)
        self.assertEqual(sorted(t for _, t in sums), ["aarch64-apple-darwin", "aarch64-unknown-linux-gnu",
                                                      "x86_64-apple-darwin", "x86_64-unknown-linux-gnu"])

    def test_every_qt_package_is_version_pinned(self):
        pins = re.search(r'^PYQT_PINS="([^"]+)"', BOOT, re.M).group(1).split()
        self.assertGreaterEqual(len(pins), 5)
        self.assertTrue(all(re.fullmatch(r"PyQt6[\w-]*==\d+(\.\d+)+", p) for p in pins), pins)

    def test_the_downloaded_python_is_checked_before_it_is_unpacked_and_never_piped_to_a_shell(self):
        self.assertLess(BOOT.index('!= "$want"') if '!= "$want"' in BOOT else BOOT.index('== "$want"'), BOOT.index("tar -xzf"))
        self.assertNotRegex(BOOT, r"\|\s*(ba)?sh\b")

    def test_starters_and_release_scripts_use_it(self):
        self.assertIn("d1-bootstrap.sh", (ROOT / "macos" / "Play-macOS.command").read_text(encoding="utf-8"))
        self.assertIn("d1-bootstrap.sh", (ROOT / "linux" / "make-linux-release.sh").read_text(encoding="utf-8"))
        self.assertIn("d1-bootstrap.sh", (ROOT / "macos" / "make-macos-release.sh").read_text(encoding="utf-8"))

    @unittest.skipUnless(os.name != "nt" and all(shutil.which(t) for t in ("bash", "zip", "unzip", "tar")), "needs bash, zip, unzip and tar")
    def test_scripts_of_a_base_packed_on_windows_can_be_run_from_the_linux_zip(self):
        with tempfile.TemporaryDirectory() as tmp:
            base, out = Path(tmp) / "base.zip", Path(tmp) / "out.zip"
            with zipfile.ZipFile(base, "w") as z:
                for name, text in (("RELEASE.txt", "Project Tiger tester release 9.9.9\n"), ("native/d1native-emu.sh", "#!/bin/bash\n"),
                                   ("native/Makefile", "all:\n"), ("mods/chat/mod.json", "{}"), ("mods/chat/main.js", "chat\n")):
                    info = zipfile.ZipInfo(name)
                    info.create_system = 0  # Windows
                    z.writestr(info, text)
            r = subprocess.run(["bash", str(ROOT / "linux" / "make-linux-release.sh"), "--base", str(base), "--allow-missing", "--out", str(out)],
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            with zipfile.ZipFile(out) as z:
                modes = {i.filename.split("/", 1)[1]: i.external_attr >> 16 for i in z.infolist()}
            self.assertEqual(modes["native/d1native-emu.sh"] & 0o777, 0o755)
            # native/d1native takes ../mods
            self.assertIn("mods/chat/main.js", modes)

    @unittest.skipUnless(os.name != "nt" and all(shutil.which(t) for t in ("bash", "zip", "unzip", "tar")), "needs bash, zip, unzip and tar")
    def test_the_ready_built_d1native_is_marked_with_the_releases_source_commit(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            base, out, built = t / "base", t / "out.zip", t / "d1native"
            (base / "native").mkdir(parents=True)
            (base / "mods" / "chat").mkdir(parents=True)
            (base / "mods" / "chat" / "mod.json").write_text("{}")
            (base / "native" / "Makefile").write_text("all:\n")
            (base / "RELEASE.txt").write_text(f"Project Tiger tester release 9.9.9\n\nSource commit (project-tiger-source): {'a' * 40}\n")
            built.write_bytes(b"native")
            (t / "libd1fsr3.so").write_bytes(b"fsr")
            (t / "libd1fsr3.LICENSE.txt").write_bytes(b"terms")
            def make(commit):
                return subprocess.run(["bash", str(ROOT / "linux" / "make-linux-release.sh"), "--base", str(base), "--allow-missing",
                                       "--native", str(built), "--native-commit", commit, "--out", str(out)], capture_output=True, text=True)
            r = make("b" * 40)
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("not the release's source commit", r.stderr)
            self.assertFalse(out.exists())
            r = make("a" * 40)
            self.assertEqual(r.returncode, 0, r.stderr)
            with zipfile.ZipFile(out) as z:
                top = z.namelist()[0].split("/")[0]
                self.assertEqual(z.read(f"{top}/native/d1native"), b"native")
                self.assertEqual(z.read(f"{top}/native/libd1fsr3.so"), b"fsr")
                self.assertEqual(z.read(f"{top}/native/libd1fsr3.LICENSE.txt"), b"terms")
                self.assertEqual(z.read(f"{top}/native/d1native.release").decode(), "a" * 40 + "\n")
                self.assertEqual(z.getinfo(f"{top}/native/d1native").external_attr >> 16 & 0o777, 0o755)

    def test_no_package_manager_prints_the_list_and_continues(self):
        self.assertIn("Please install:", BOOT)
        self.assertIn("Continuing.", BOOT)


if __name__ == "__main__":
    unittest.main()


class Gating(unittest.TestCase):
    def test_both_runners_drop_the_teleport_outside_the_test_modes_and_write_the_language_atomically(self):
        for name in ("linux/d1-linux.sh", "macos/d1-mac.sh"):
            text = (ROOT / name).read_text(encoding="utf-8")
            starts = text.count('apply_emu_env "')   # every start of the emulator
            self.assertEqual(text.count('[[ "${D1_LAUNCHER_SERVERS:-}" == this-pc ]] || unset D1_TELEPORT'), starts, name)
            self.assertIn("os.replace(tmp, path)", text, name)
            self.assertIn('gen.get("console_language") == lang', text, name)

    def test_the_python_is_unpacked_aside_and_moved_into_place(self):
        self.assertIn('mv "$tmp/unpacked" "$dir"', BOOT)
