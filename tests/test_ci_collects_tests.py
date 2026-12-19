# SPDX-License-Identifier: GPL-2.0-or-later
"""Every test file in the tree is run by a command in .github/workflows/ci.yml, and can fail.

An audit found tests that existed and ran nowhere: pytest-style functions under `unittest discover`, a test
directory missing from the loop, a Node test in no command, launcher C++ tests built by no job. This checks the
workflow text against the files, so the next one fails here instead of going unnoticed. A file that needs
private inputs does not belong in the allowlist: it skips without them and is still collected. The allowlist is
for files that CI cannot run at all."""
import ast
import os
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CI = ROOT / ".github" / "workflows" / "ci.yml"
SKIP_DIRS = {".git", ".venv", "node_modules", "target", "build", "dist", "__pycache__", ".generated"}
# Archived research, never run (kept for history; see lab/history/README).
ARCHIVE = ("lab/history/",)
# Test files that no CI command runs, each with the reason. Empty on purpose.
ALLOWLIST = {}


def all_test_files():
    for base, dirs, files in os.walk(ROOT):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for name in files:
            path = Path(base) / name
            rel = path.relative_to(ROOT).as_posix()
            if rel.startswith(ARCHIVE) or rel in ALLOWLIST:
                continue
            yield rel


def ci_text():
    return CI.read_text(encoding="utf-8")


def python_test_dirs():
    """The directories the Linux and Windows jobs hand to `unittest discover`: they must be the same list."""
    text = ci_text()
    linux = re.search(r"for dir in ([^;\n]+); do", text)
    windows = re.search(r"foreach \(\$dir in @\(([^)]*)\)\)", text)
    assert linux and windows, "the python jobs no longer loop over test directories"
    a = linux.group(1).split()
    b = [x.strip().strip("'") for x in windows.group(1).split(",")]
    return a, b


class CiCollectsTests(unittest.TestCase):
    def test_both_python_jobs_run_the_same_directories(self):
        a, b = python_test_dirs()
        self.assertEqual(sorted(a), sorted(b))
        for d in a:
            self.assertTrue((ROOT / d).is_dir(), d)

    def test_every_python_test_file_is_in_a_discovered_directory(self):
        covered = set(python_test_dirs()[0])
        for rel in all_test_files():
            name = rel.rsplit("/", 1)[-1]
            if name.startswith("test_") and name.endswith(".py"):
                self.assertIn(rel.rsplit("/", 1)[0] if "/" in rel else ".", covered,
                              f"{rel} is in no directory the CI python jobs discover")

    def test_python_test_files_use_unittest(self):
        # `unittest discover` never collects a bare `def test_*` function (pytest style): it would never run.
        for rel in all_test_files():
            name = rel.rsplit("/", 1)[-1]
            if not (name.startswith("test_") and name.endswith(".py")):
                continue
            tree = ast.parse((ROOT / rel).read_text(encoding="utf-8"), filename=rel)
            bare = [n.name for n in tree.body if isinstance(n, ast.FunctionDef) and n.name.startswith("test")]
            self.assertEqual(bare, [], f"{rel}: module-level test functions are not collected by unittest: {bare}")
            cases = [n for n in ast.walk(tree) if isinstance(n, ast.ClassDef)
                     and any("TestCase" in ast.unparse(b) for b in n.bases)]
            self.assertTrue(cases, f"{rel} defines no unittest.TestCase, so CI collects nothing from it")

    def test_node_test_files_are_run(self):
        text = ci_text()
        for rel in all_test_files():
            if rel.endswith(".mjs") and rel.startswith("tests/"):
                self.assertIn(f"node --test {rel}", text, f"{rel} is in no CI command")
            elif rel.startswith("tools/script-host/test/") and rel.endswith(".test.mjs"):
                self.assertRegex(text, r"working-directory: tools/script-host\n\s+env:[\s\S]*?run: node --test\n",
                                 "the script-host job no longer runs `node --test`")
            elif rel.startswith("tools/launcher/ui/src/") and re.search(r"\.test\.tsx?$", rel):
                self.assertIn("npm test", text, f"{rel}: the launcher-ui job no longer runs `npm test`")

    def test_launcher_cpp_tests_are_built_and_run(self):
        cmake = (ROOT / "tools/launcher/CMakeLists.txt").read_text(encoding="utf-8")
        for rel in all_test_files():
            if rel.startswith("tools/launcher/tests/") and rel.endswith("_tests.cpp"):
                stem = rel.rsplit("/", 1)[-1][:-4]
                self.assertIn(f"add_test(NAME {stem} COMMAND {stem})", cmake, f"{rel} is not a ctest test")
        self.assertRegex(ci_text(), r"launcher-cpp:[\s\S]*?build\.ps1 -Test", "no CI job builds the launcher with -Test")

    def test_ci_installs_pyyaml(self):
        # The workflow-shape tests (test_gitlab_ci.py, test_macos_release.py) fail, not skip, on CI without it.
        reqs = (ROOT / "requirements.txt").read_text(encoding="utf-8").lower()
        self.assertRegex(reqs, r"(?m)^pyyaml\b", "requirements.txt must install PyYAML for the workflow-shape tests")


if __name__ == "__main__":
    unittest.main()
