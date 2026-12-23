# SPDX-License-Identifier: GPL-2.0-or-later
"""The tiger dispatcher delegates to child fixtures, never the game or real checks."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PWSH = shutil.which("pwsh")


@unittest.skipUnless(PWSH, "PowerShell 7 is not installed")
class TigerCliTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="tiger test ")
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        shutil.copyfile(ROOT / "tiger.ps1", self.root / "tiger.ps1")
        setup = self.root / "tools" / "ps4_setup" / "d1-tester-setup.ps1"
        setup.parent.mkdir(parents=True)
        self.private = str(Path("C:/") / "Users" / "Example Tester" / "Game Files").replace("/", chr(92))
        row = json.dumps({"check": "packages", "ok": False, "detail": self.private, "fix": self.private})
        setup.write_text(
            "param([switch]$Json)\n"
            f"[Console]::Error.WriteLine('{self.private}'); [Console]::Out.WriteLine('{self.private}')\n"
            f"Write-Warning '{self.private}'\n"
            f"if ($Json) {{ '{{\"servers\":\"hosted\"}}'; '{row}' }} else {{ '{self.private}' }}; exit 13\n",
            encoding="utf-8",
        )
        self.check = self.root / "tools" / "check.py"
        self.check.write_text(
            "import json, sys\nprint(json.dumps(sys.argv[1:]))\n"
            "print('child stderr', file=sys.stderr)\nsys.exit(7)\n",
            encoding="utf-8",
        )

    def run_cli(self, *args, env=None, entry=None):
        return subprocess.run(
            [PWSH, "-NoProfile", "-File", str(entry or self.root / "tiger.ps1"), *args],
            cwd=self.root.parent, capture_output=True, text=True, timeout=30, env=env,
        )

    def test_doctor_json_preserves_output_and_exit(self):
        result = self.run_cli("doctor", "--json")
        self.assertEqual(result.returncode, 13, result.stderr)
        rows = [json.loads(line) for line in result.stdout.splitlines()]
        self.assertIn({"servers": "hosted"}, rows)
        self.assertIn({"check": "packages", "ok": False}, rows)
        for tool in ("python", "cargo", "node", "protoc"):
            self.assertTrue(any(r.get("check") == tool and isinstance(r["ok"], bool) for r in rows))
        self.assertNotIn("Example Tester", result.stdout + result.stderr)

    def test_doctor_text_preserves_output_and_exit(self):
        result = self.run_cli("doctor")
        self.assertEqual(result.returncode, 13, result.stderr)
        self.assertIn("servers: hosted", result.stdout)
        self.assertIn("packages: not ready", result.stdout)
        self.assertNotIn("Example Tester", result.stdout + result.stderr)

    def test_check_title_with_spaces_and_child_status(self):
        if not (shutil.which("python") or shutil.which("python3")):
            self.skipTest("No Python executable on PATH")
        result = self.run_cli("check", "--title", "area: title with spaces")
        self.assertEqual(result.returncode, 7, result.stderr)
        self.assertEqual(json.loads(result.stdout), ["--title", "area: title with spaces"])
        self.assertIn("child stderr", result.stderr)
        self.assertIn("check --scripts", result.stderr)

    def test_check_python_forwards_mode(self):
        if not (shutil.which("python") or shutil.which("python3")):
            self.skipTest("No Python executable on PATH")
        result = self.run_cli("check", "--python")
        self.assertEqual(result.returncode, 7, result.stderr)
        self.assertEqual(json.loads(result.stdout), ["--python"])

    def test_case_normalization(self):
        if not (shutil.which("python") or shutil.which("python3")):
            self.skipTest("No Python executable on PATH")
        result = self.run_cli("check", "--RUST")
        self.assertEqual(result.returncode, 7, result.stderr)
        self.assertEqual(json.loads(result.stdout), ["--rust"])

    def test_native_failure_is_not_overridden_by_parent_preferences(self):
        if not (shutil.which("python") or shutil.which("python3")):
            self.skipTest("No Python executable on PATH")
        wrapper = self.root / "wrapper.ps1"
        wrapper.write_text(
            "$PSNativeCommandUseErrorActionPreference = $true\n"
            "& (Join-Path $PSScriptRoot 'tiger.ps1') check --python\n"
            "exit $LASTEXITCODE\n", encoding="utf-8",
        )
        result = self.run_cli(entry=wrapper)
        self.assertEqual(result.returncode, 7, result.stderr)

    @unittest.skipUnless(os.name == "nt" and shutil.which("powershell"), "requires Windows PowerShell 5.1")
    def test_desktop_redirected_stderr_keeps_exit_and_following_output(self):
        self.check.write_text("import sys\nprint('first', file=sys.stderr, flush=True)\n"
                              "print('last', flush=True)\nsys.exit(7)\n", encoding="utf-8")
        wrapper = self.root / "desktop.ps1"
        wrapper.write_text("$ErrorActionPreference = 'Stop'\n"
                           "& (Join-Path $PSScriptRoot 'tiger.ps1') check --python *> (Join-Path $PSScriptRoot 'out.txt')\n"
                           "exit $LASTEXITCODE\n", encoding="utf-8")
        result = subprocess.run([shutil.which("powershell"), "-NoProfile", "-ExecutionPolicy", "Bypass",
                                 "-File", str(wrapper)], capture_output=True, timeout=30)
        self.assertEqual(result.returncode, 7, result.stderr)
        output = (self.root / "out.txt").read_text(encoding="utf-16")
        self.assertIn("first", output)
        self.assertIn("last", output)
        self.assertNotIn(str(self.root), output)
        self.assertNotIn("tiger.ps1", output)
        self.assertEqual(set(output.splitlines()), {"first", "last"})

    def test_scripts_dispatch_cwd_and_exit(self):
        script_root = self.root / "tools" / "script-host"
        script_root.mkdir()
        (script_root / "package.json").write_text("{}", encoding="utf-8")
        bin_dir = self.root / "bin"
        bin_dir.mkdir()
        if os.name == "nt":
            stub = bin_dir / "npm.cmd"
            stub.write_text(
                "@echo off\n"
                "echo %1\n"
                "cd\n"
                "echo npm-stub-error 1>&2\n"
                "exit /b 9\n", encoding="utf-8",
            )
        else:
            stub = bin_dir / "npm"
            stub.write_text(
                '#!/bin/sh\nprintf "%s\\n" "$1"\npwd\n'
                'echo npm-stub-error >&2\nexit 9\n', encoding="utf-8",
            )
            stub.chmod(0o755)
        env = dict(os.environ, PATH=str(bin_dir) + os.pathsep + os.environ["PATH"])
        result = self.run_cli("check", "--scripts", env=env)
        self.assertEqual(result.returncode, 9, result.stderr)
        lines = result.stdout.strip().splitlines()
        self.assertEqual(lines[0], "test")
        self.assertEqual(Path(lines[1]).resolve(), script_root.resolve())
        self.assertIn("npm-stub-error", result.stderr)

    @unittest.skipUnless(os.name == "nt", "Windows command fixtures")
    def test_failed_python_probe_and_fallback(self):
        bins = self.root / "bin"
        bins.mkdir()
        env = dict(os.environ, PATH=str(bins))
        (bins / "python.cmd").write_text("@echo off\necho Python 3.99\nexit /b 1\n")
        def ready():
            lines = self.run_cli("doctor", "--json", env=env).stdout.splitlines()
            return next(r["ok"] for r in map(json.loads, lines) if r.get("check") == "python")
        self.assertFalse(ready())
        self.assertEqual(self.run_cli("check", "--python", env=env).returncode, 2)
        (bins / "python3.cmd").write_text('@echo off\nif "%~1"=="--version" (echo Python 3.99 & exit /b 0)\nexit /b 11\n')
        self.assertTrue(ready())
        self.assertEqual(self.run_cli("check", "--python", env=env).returncode, 11)
        (self.root / "tools" / "tiger_dev.py").write_text("# fixture")
        for subcommand in ("test", "knobs", "script", "log"):
            self.assertEqual(self.run_cli(subcommand, env=env).returncode, 11)

    def test_missing_python_and_npm(self):
        script_root = self.root / "tools" / "script-host"
        script_root.mkdir()
        (script_root / "package.json").write_text("{}", encoding="utf-8")
        empty_bin = self.root / "empty-bin"
        empty_bin.mkdir()
        env = dict(os.environ, PATH=str(empty_bin))
        for args, word in ((("check",), "Python not found"),
                           (("check", "--scripts"), "npm not found")):
            result = self.run_cli(*args, env=env)
            self.assertEqual(result.returncode, 2, result.stderr)
            self.assertIn(word, result.stderr)

    def test_dangerous_or_unsupported_arguments_are_refused(self):
        for args in (("doctor", "-MakeManifest"), ("play", "orbit"),
                     ("check", "--unknown"), ("check", "--python", "--rust"),
                     ("check", "--title"), ("check", "--python", "--title", "area: test")):
            with self.subTest(args=args):
                result = self.run_cli(*args)
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertFalse(result.stdout.strip())

    def test_uppercase_test_dispatch(self):
        (self.root / "tools" / "tiger_dev.py").write_text(
            "import sys\nprint(' '.join(sys.argv[1:]))\n", encoding="utf-8")
        result = self.run_cli("TEST", "release")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), "test release")

    def test_missing_checker_is_reported(self):
        self.check.unlink()
        result = self.run_cli("check")
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("Contributor checker missing", result.stderr)


if __name__ == "__main__":
    unittest.main()
