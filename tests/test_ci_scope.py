# SPDX-License-Identifier: GPL-2.0-or-later
"""Which CI jobs a pull request may skip: only those that never read a file it changes."""
import re
import runpy
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCOPE = runpy.run_path(str(ROOT / ".github/scripts/ci_scope.py"))


def skipped(*paths):
    return {job for job, skip in SCOPE["skips"](list(paths)).items() if skip}


class CiScope(unittest.TestCase):
    def test_a_job_is_skipped_only_when_no_changed_file_concerns_it(self):
        self.assertEqual(skipped("native/src/vk.c", "docs/STATUS.md", "tests/test_x.py"), {"rust", "scripts", "launcher"})
        self.assertEqual(skipped("ps4/scripts/56578/moon_raid_1/es/a.es"), {"launcher"})
        self.assertEqual(skipped("ps4/d1-server/crates/d1-relay/src/ws.rs"), {"scripts", "launcher"})
        self.assertEqual(skipped("tools/launcher/src/json.cpp"), {"rust", "scripts"})
        self.assertEqual(skipped("tools/launcher/src/json.cpp", "ps4/d1-server/Cargo.lock"), {"scripts"})

    def test_folders_read_by_another_group_still_run_it(self):
        self.assertEqual(skipped("tools/script-host/src/session.mjs"), {"launcher"})  # d1-activity-host replays scripts through it
        self.assertEqual(skipped("branding/logo.ico"), set())  # in the launcher's destiny.rc
        self.assertEqual(skipped("tools/ps4_setup/d1-worlds.mjs"), set())  # imported by the script tests
        self.assertEqual(skipped("tools/check.py"), set())  # runs the Rust tests on Windows

    def test_everything_else_runs_everything(self):
        for paths in ([], [".github/workflows/ci.yml", "native/a.c"], ["README.md"], ["ps4/profiles/full-game.env"], ["nativeX/a.c"],
                      ["ps4/fixtures/56578/incidents-56578.tsv"]):
            self.assertFalse(skipped(*paths), paths)

    def test_the_workflow_uses_every_group_and_skips_no_matrix_job(self):
        text = (ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8")
        jobs = dict(re.findall(r"^  ([\w-]+):\n(.*?)(?=^  [\w-]+:\n|\Z)", text, re.S | re.M))
        for job in SCOPE["UNREAD"]:
            self.assertIn(f"skip_{job}: ${{{{ steps.scope.outputs.skip_{job} }}}}", jobs["inputs"])
        gated = {name: body for name, body in jobs.items() if re.search(r"^    if: .*outputs\.skip_", body, re.M)}
        self.assertEqual(set(gated), {"rust-workspace", "rust-workspace-windows", "clippy", "script-host", "launcher-ui", "launcher-cpp"})
        for name, body in gated.items():
            self.assertIn("needs: inputs\n    if: always() && !cancelled() && needs.inputs.outputs.skip_", body, name)
            self.assertNotIn("matrix:", body, name)  # a skipped matrix job never reports its required checks

        # The package matrix must still report both names. Only skip individual
        # steps, and run all the work if the base revision gave no decision.
        package = jobs["rust-package-tools"]
        self.assertIn("needs: inputs\n    if: always() && !cancelled()\n", package)
        self.assertIn("os: [ubuntu-latest, windows-latest]", package)
        steps = package.split("\n      - ")[1:]
        self.assertIn("if: needs.inputs.outputs.skip_rust == 'true'", steps[0])
        self.assertIn("working-directory: .", steps[0])
        self.assertEqual(len(steps[1:]), 4)
        for step in steps[1:]:
            self.assertIn("if: needs.inputs.outputs.skip_rust != 'true'", step)

    def test_package_and_tracer_changes_still_run_rust(self):
        for path in ("ps4/d1-trace/Cargo.lock", "ps4/d1-trace/src/lib.rs",
                     "ps4/d1-server/crates/d1-pkg/src/lib.rs", "ps4/d1-server/crates/d1-run/src/lib.rs",
                     "ps4/capture-rig/builds.json", ".github/workflows/ci.yml"):
            self.assertNotIn("rust", skipped("native/src/draw.c", path), path)


if __name__ == "__main__":
    unittest.main()
