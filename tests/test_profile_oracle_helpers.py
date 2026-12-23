# SPDX-License-Identifier: GPL-2.0-or-later
"""Contract shared by both profile tool entry points. No executable is started."""
import importlib.util
import os
from pathlib import Path
from unittest import TestCase, mock

TOOLS = Path(__file__).resolve().parents[1] / "tools" / "ps4_setup"


def load(name, filename):
    spec = importlib.util.spec_from_file_location(name, TOOLS / filename)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class OracleHelpers(TestCase):
    def test_both_tools_share_path_and_runner(self):
        for filename in ("d1-character-fixup.py", "d1-profile-completions.py"):
            mod = load("oracle_fixture", filename)
            import d1paths
            self.assertIs(mod.run, d1paths.run_oracle)
            self.assertIs(mod.oracle, d1paths.oracle_path)
            with mock.patch.dict(os.environ, {"D1_ORACLE": "fake binary"}), mock.patch.object(
                d1paths.subprocess, "run", return_value=mock.Mock(returncode=0, stdout="stdout\n")
            ) as call:
                self.assertEqual(mod.run("object", "one argument"), "stdout\n")
                call.assert_called_once_with(["fake binary", "object", "one argument"], capture_output=True, text=True)
            with mock.patch.dict(os.environ, {"D1_ORACLE": ""}), mock.patch.object(
                d1paths, "workspace", return_value=Path("fixture")
            ), mock.patch.object(d1paths.subprocess, "run", return_value=mock.Mock(
                returncode=4, stdout="previous" + "o"*400, stderr="previous" + "e"*400
            )) as call, self.assertRaises(SystemExit) as error:
                mod.run("object")
            self.assertEqual(call.call_args.args[0], [str(Path("fixture/d1-server/target/release/d1-oracle.exe")), "object"])
            self.assertEqual(str(error.exception), "d1-oracle object failed: " + "o"*400 + " " + "e"*400)
