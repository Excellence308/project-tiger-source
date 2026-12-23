# SPDX-License-Identifier: GPL-2.0-or-later
"""No game, launcher, network or real exports: all replay dependencies are stand-ins."""
import contextlib
import importlib.util
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("tiger_dev", ROOT / "tools/tiger_dev.py")
cli = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cli)


class ContributorTools(unittest.TestCase):
    def test_log_outputs_counts_only_even_with_sensitive_text(self):
        with tempfile.TemporaryDirectory() as t:
            f = Path(t) / "private.log"
            for codec in ("utf-8", "utf-16"):
                f.write_text("WARNING: warn ExampleUser player=123456789\nERROR /private/file timeout\n", encoding=codec)
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    self.assertEqual(cli.main(["log", str(f)]), 0)
                self.assertEqual(out.getvalue(), "2 lines; error: 1; warning: 1; fatal: 0; panic: 0; timeout: 1\n")

    def test_readiness_and_release_areas_do_not_dispatch_unrecognised_commands(self):
        with patch.object(cli, "quiet", return_value=7) as child, patch.dict(os.environ, D1_FAKE_SECRET="private"):
            with self.assertRaises(ValueError):
                cli.main(["test", "../unsafe"])
            child.assert_not_called()
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(cli.main(["test", "release"]), 7)
            args = child.call_args.args[0]
            self.assertEqual(args[-1], "test_rolling_plan.py")
            self.assertNotIn("D1_FAKE_SECRET", child.call_args.kwargs["env"])

    def test_relative_replay_inputs_are_resolved_before_generator_changes_directory(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            (root / "bundles").mkdir()
            (root / "scripts").mkdir()
            (root / "bundles" / "sample.json").write_text('{"world":"sample"}', encoding="utf-8")
            old = Path.cwd()
            try:
                os.chdir(root)
                with patch.dict(os.environ, D1_BUNDLES_DIR="bundles", D1_SCRIPTS_DIR="scripts"), patch.object(
                    cli.shutil, "which", return_value="node"
                ), patch.object(cli, "quiet", side_effect=[0, 1]) as child:
                    with self.assertRaisesRegex(ValueError, "Offline replay failed"):
                        cli.script("sample")
                    args = child.call_args_list[0].args[0]
                    replay_env = child.call_args_list[1].kwargs["env"]
                    self.assertEqual(Path(replay_env["D1_BUNDLES_DIR"]), root / "bundles")
                    self.assertEqual(Path(replay_env["D1_SCRIPTS_DIR"]), root / "scripts")
                    self.assertEqual(Path(args[args.index("--exports") + 1]), root / "bundles")
                    self.assertEqual(Path(args[args.index("--restored") + 1]), root / "scripts")
            finally:
                os.chdir(old)

    def test_isolated_cli_writes_utf8_on_both_redirected_streams(self):
        # Force a legacy encoding even when the host environment defaults to UTF-8.
        probe = """
import runpy, sys
for stream in (sys.stdout, sys.stderr):
    stream.reconfigure(encoding="ascii", errors="backslashreplace")
try:
    runpy.run_path(sys.argv[1], run_name="__main__")
finally:
    for stream in (sys.stdout, sys.stderr):
        print(chr(0x2603), file=stream)
"""
        result = subprocess.run([sys.executable, "-IB", "-c", probe, str(ROOT / "tools/tiger_dev.py")],
                                capture_output=True, check=False)
        self.assertEqual(result.returncode, 2)  # no command supplied
        for output in (result.stdout, result.stderr):
            self.assertIn(chr(0x2603), output.decode("utf-8").splitlines())

    def test_profiles_inherit_and_override_without_reading_process_settings(self):
        data = {"lab-base.env": "[server]\n# base\n?D1_TEST=0\n",
                "baseline.env": "@include lab-base.env\n", "full-game.env": "@include lab-base.env\n# enabled\nD1_TEST=1\n"}
        with patch.object(cli, "committed_profile", side_effect=data.__getitem__), patch.object(cli, "reader_index", return_value={"D1_TEST": ["src/example.c:7"]}):
            out = io.StringIO()
            with contextlib.redirect_stdout(out), patch.dict(os.environ, D1_TEST="private"):
                cli.main(["knobs", "D1_TEST"])
            self.assertIn("full-game.env: 1 | enabled", out.getvalue())
            self.assertIn("baseline.env: 0 (only if target supports it) | base", out.getvalue())
            self.assertIn("lab-base.env: 0 (only if target supports it) | base", out.getvalue())
            self.assertIn("src/example.c:7", out.getvalue())
            self.assertNotIn("private", out.getvalue())

    def test_offline_script_fails_closed_and_uses_one_temporary_world(self):
        with tempfile.TemporaryDirectory() as t, patch.dict(os.environ, D1_BUNDLES_DIR=t, D1_SCRIPTS_DIR=t), patch.object(cli.shutil, "which", return_value="node"):
            world = "sample_world"
            export = Path(t) / (world + ".json")
            export.write_text('{"world":"../outside"}', encoding="utf-8")
            with patch.object(cli, "quiet") as child, self.assertRaises(ValueError):
                cli.main(["script", world])
            child.assert_not_called()
            export.write_text(json.dumps({"world": world}), encoding="utf-8")
            errors = 0
            def fake(args, **kwargs):
                if "--json" in args:
                    Path(args[-1]).write_text(json.dumps([{"world": world, "phases": 2, "phases_reached": 2,
                                                           "compile_errors": errors, "complete": True}]), encoding="utf-8")
                return 0
            with patch.object(cli, "quiet", side_effect=fake) as child, contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(cli.main(["script", world]), 0)
            self.assertEqual(child.call_count, 2)
            errors = 1
            with patch.object(cli, "quiet", side_effect=fake), contextlib.redirect_stdout(io.StringIO()) as failed:
                self.assertEqual(cli.main(["script", world]), 1)
            self.assertIn("1 compile errors; incomplete.", failed.getvalue())
            self.assertIn("--world", child.call_args_list[0].args[0])
            replay = child.call_args_list[1].args[0]
            self.assertIn("--only", replay)
            self.assertFalse(Path(replay[-1]).exists(), "temporary replay result remained")
            self.assertIn("Assisted offline replay", out.getvalue())
            with patch.object(cli, "quiet", return_value=1), self.assertRaises(ValueError):
                cli.main(["script", world])
