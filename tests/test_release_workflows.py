# SPDX-License-Identifier: GPL-2.0-or-later
"""Shape of the release workflows: rolling-release.yml, linux-release.yml, macos-release.yml.

What these protect (audit findings H2, H4, M1, M7 --locked, M17):
  - a rolling release is only built and published when the CI workflow concluded success on the exact commit (job ci-gate),
    with an explicit, default-off override that the release notes record;
  - the Linux and macOS zip workflows run only for tester releases (tag vX.Y.Z, no pre-release) and skip with a notice
    otherwise; the macOS one also skips when the emulator release has no shadps4-d1-macos.zip;
  - every cargo build in the three uses --locked.

The checks read the workflow text, so they need no PyYAML and cannot skip on CI. When PyYAML is importable the files are
also parsed. The ci-gate script is run under bash with a stub `gh` (skipped only where bash is missing, never on Linux CI)."""
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WF = ROOT / ".github" / "workflows"
FILES = {n: WF / f"{n}.yml" for n in ("rolling-release", "linux-release", "macos-release")}
TEXT = {n: p.read_text(encoding="utf-8") for n, p in FILES.items()}


def job_block(text: str, job: str) -> str:
    """The text of one top-level job (two-space indented key under jobs:)."""
    m = re.search(rf"^  {re.escape(job)}:\n(.*?)(?=^  [A-Za-z0-9_-]+:\n|\Z)", text, re.S | re.M)
    assert m, f"no job {job}"
    return m.group(1)


def step_script(block: str, step_name: str) -> str:
    """The `run: |` script of the step with that name, dedented."""
    i = block.index(f"- name: {step_name}")
    j = block.index("run: |\n", i)
    lines = []
    for line in block[j + len("run: |\n"):].split("\n"):
        if line.strip() and not line.startswith("          "):
            break
        lines.append(line[10:])
    return "\n".join(lines) + "\n"


def find_bash():
    if os.name != "nt":
        return shutil.which("bash")
    git = shutil.which("git")
    roots = [Path(git).resolve().parent.parent] if git else []
    roots.append(Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Git")
    for root in roots:
        for rel in ("bin/bash.exe", "usr/bin/bash.exe"):
            if (root / rel).is_file():
                return str(root / rel)
    return None


class Parse(unittest.TestCase):
    def test_files_are_sane(self):
        for name, text in TEXT.items():
            self.assertNotIn("\t", text, f"{name}: tab characters")
            self.assertRegex(text, rf"(?m)^name: {name}$")
        try:
            import yaml
        except ImportError:
            return   # the text checks below still run
        for name, text in TEXT.items():
            doc = yaml.safe_load(text)
            self.assertIn("jobs", doc, name)
            self.assertTrue(doc.get("on", doc.get(True)), name)

    def test_inputs_never_pasted_into_scripts(self):
        for name, text in TEXT.items():
            for m in re.finditer(r"run: \|\n(.*?)(?=\n      - |\n  [\w-]+:\n|\Z)", text, re.S):
                self.assertNotIn("${{", m.group(1), f"{name}: an expression inside a run script")


class RollingGate(unittest.TestCase):
    text = TEXT["rolling-release"]

    def test_gate_job_reads_ci_for_the_exact_commit(self):
        gate = job_block(self.text, "ci-gate")
        self.assertIn("actions/workflows/ci.yml/runs?head_sha=$GITHUB_SHA", gate)
        self.assertIn("actions: write", gate)
        self.assertIn("gh workflow run ci.yml --ref", gate)
        self.assertIn("sleep", gate)   # bounded wait for a run that is still going
        self.assertIn("exit 1", gate)

    def test_gh_has_a_repository_in_jobs_without_a_checkout(self):
        # The gate and publish jobs have no checkout; "gh workflow run" there needs GH_REPO, or it ends
        # with "not a git repository" and no release is made (the 15 Dec scheduled run).
        head = self.text.split("\njobs:", 1)[0]
        self.assertIn("GH_REPO: ${{ github.repository }}", head)

    def test_build_and_publish_need_the_gate(self):
        self.assertRegex(job_block(self.text, "build"), r"needs: \[plan, ci-gate\]")
        self.assertRegex(job_block(self.text, "publish"), r"needs: \[plan, ci-gate, build\]")
        for job in ("build", "publish"):
            self.assertNotRegex(job_block(self.text, job), r"always\(\)|!cancelled\(\)",
                                f"{job} must not run past a failed gate")

    def test_override_is_manual_default_off_and_recorded(self):
        self.assertRegex(self.text, r"skip_ci_gate: \{[^}]*type: boolean, default: false \}")
        self.assertIn("EMERGENCY", self.text)
        gate = job_block(self.text, "ci-gate")
        self.assertIn("github.event_name == 'workflow_dispatch' && inputs.skip_ci_gate", gate)
        publish = job_block(self.text, "publish")
        self.assertIn("CI GATE OVERRIDDEN", publish)
        self.assertIn("needs.ci-gate.outputs.overridden", publish)

    def test_existing_gates_kept(self):
        self.assertIn("refs/heads/main", job_block(self.text, "publish"))
        self.assertIn("!(github.event_name == 'workflow_dispatch' && inputs.dry_run)", job_block(self.text, "publish"))
        build = job_block(self.text, "build")
        for needle in ("New-TesterRelease.ps1", "-Version $env:VERSION", "SHA256SUMS.txt does not match the zip",
                       "d1-latest moved", "PowerShell-7.7.0-win-x64.zip", "python-3.14.11-embed-amd64.zip",
                       "-PwshZip ci-pwsh.zip -PythonZip ci-python.zip"):
            self.assertIn(needle, build)
        self.assertIn("sha256sum -c SHA256SUMS.txt", job_block(self.text, "publish"))

    def test_native_bundle_is_built_pinned_and_passed(self):
        # The launcher's "Run without the emulator" needs bin/native in the zip (0.1.34 shipped without it).
        build = job_block(self.text, "build")
        for needle in ("-NativeExe ci-d1native.exe -SdlZip ci-sdl3.zip", "native/build-win.ps1", "SDL3-3.4.8-win32-x64.zip",
                       "bin/native/SDL3.dll", "bin/native/shadPS4.exe"):
            self.assertIn(needle, build)
        # downloads that are built from are pinned: the MinGW zip by SHA-256, the headers by commit
        self.assertRegex(build, r"\$mingwSha = '[0-9a-f]{64}'")
        self.assertRegex(build, r"\$vkCommit = '[0-9a-f]{40}'")
        self.assertIn("is not the pinned", build)

    def test_rolling_build_never_takes_githubs_latest(self):
        # The site publishes a rolling build after its checks and marks it Latest then; before that, GitHub's Latest
        # page must not offer it (testers installed an unreleased build from there, #1357).
        publish = job_block(self.text, "publish")
        self.assertIn("--latest=false", publish)
        self.assertNotRegex(publish, r"--latest(?!=false)")
        self.assertNotIn("--prerelease", publish)   # linux-release.yml skips pre-releases

    def test_release_launcher_has_the_webview_home(self):
        build = job_block(self.text, "build")
        self.assertIn("build.ps1 -Version $env:VERSION -WebViewUi", build)   # #1365: else no Test server choice
        self.assertIn("actions/setup-node@", build)

    def test_only_publish_can_write(self):
        self.assertEqual(re.findall(r"(?m)^permissions:\n  contents: read\n", self.text), ["permissions:\n  contents: read\n"])
        for job in ("plan", "build"):
            self.assertNotIn("permissions:", job_block(self.text, job))
        self.assertNotIn("contents: write", job_block(self.text, "ci-gate"))
        self.assertEqual(len(re.findall(r"actions: write", self.text)), 2)   # ci-gate (start CI) and publish (start the zips)

    def test_macos_is_not_started_without_its_emulator_asset(self):
        publish = job_block(self.text, "publish")
        self.assertIn("shadps4-d1-macos.zip", publish)
        self.assertIn('if [ "$mac" = start ]; then start macos-release.yml; fi', publish)
        self.assertIn("macOS: not built", publish)
        self.assertIn('mactag="d1-${EMULATOR_COMMIT:0:7}"', publish)

    def test_half_published_release_is_flagged(self):
        publish = job_block(self.text, "publish")
        self.assertIn("if: ${{ failure() }}", publish)
        self.assertIn("INCOMPLETE", publish)
        self.assertIn("issues: write", publish)


@unittest.skipUnless(find_bash(), "bash is not installed")
class GateScript(unittest.TestCase):
    """Runs the ci-gate script under bash with a stub `gh`.

    `answers` are the successive replies to the "newest ci.yml run for this commit" query (`status|conclusion|url`, empty = no
    run; the last one repeats). `dispatched` is the head_sha of the run the dispatch created (empty = none seen)."""

    @classmethod
    def setUpClass(cls):
        cls.script = step_script(job_block(TEXT["rolling-release"], "ci-gate"), "CI must have passed on this exact commit")

    def run_gate(self, answers, *, dispatched="", dry_run="false", override="false", max_wait="0", no_run_wait="0", dispatch_wait="1"):
        sha = "a" * 40
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / "answers").write_text("".join(a + "\n" for a in answers), encoding="utf-8", newline="\n")
            (d / "dispatched").write_text(dispatched.replace("SHA", sha), encoding="utf-8", newline="\n")
            stub = d / "gh"
            stub.write_text(
                '#!/usr/bin/env bash\n'
                'if [ "$1" = workflow ]; then echo "$*" >> "$STUB_DIR/dispatch-calls"; exit 0; fi\n'
                'case "$*" in\n'
                '  *event=workflow_dispatch*) cat "$STUB_DIR/dispatched"; exit 0 ;;\n'
                'esac\n'
                'f="$STUB_DIR/answers"; n="$STUB_DIR/n"; i=$(cat "$n" 2>/dev/null || echo 0)\n'
                'total=$(wc -l < "$f"); [ "$i" -ge "$total" ] && i=$((total - 1))\n'
                '[ "$total" -gt 0 ] && sed -n "$((i + 1))p" "$f"\n'
                'echo $((i + 1)) > "$n"\n', encoding="utf-8", newline="\n")
            stub.chmod(stub.stat().st_mode | stat.S_IEXEC)
            out = d / "out.txt"
            summary = d / "summary.txt"
            for f in (out, summary):
                f.write_text("", encoding="utf-8")
            posix = lambda p: str(p).replace("\\", "/")   # noqa: E731
            env = dict(os.environ, STUB_DIR=posix(d), GITHUB_OUTPUT=posix(out), GITHUB_STEP_SUMMARY=posix(summary),
                       GITHUB_REPOSITORY="o/r", GITHUB_SHA=sha, GITHUB_REF_NAME="main", DRY_RUN=dry_run, OVERRIDE=override,
                       CI_GATE_POLL_SECONDS="0", CI_GATE_MAX_WAIT_MINUTES=max_wait, CI_GATE_NO_RUN_WAIT_SECONDS=no_run_wait,
                       CI_GATE_DISPATCH_WAIT_SECONDS=dispatch_wait)
            env["PATH"] = posix(d) + (os.pathsep if os.name != "nt" else ":") + env.get("PATH", "")
            sh = d / "gate.sh"
            sh.write_text(self.script, encoding="utf-8", newline="\n")
            r = subprocess.run([find_bash(), posix(sh)], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
            calls = d / "dispatch-calls"
            return r, out.read_text(encoding="utf-8"), (calls.read_text(encoding="utf-8") if calls.exists() else "")

    def test_existing_success_passes_without_dispatch(self):
        r, out, calls = self.run_gate(["completed|success|https://x/1"])
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("state=success", out)
        self.assertIn("overridden=false", out)
        self.assertEqual(calls, "")

    def test_failure_cancelled_empty_conclusion_fail_closed_without_dispatch(self):
        for answer in ("completed|failure|https://x/1", "completed|cancelled|https://x/1", "completed||https://x/1"):
            r, out, calls = self.run_gate([answer])
            self.assertEqual(r.returncode, 1, (answer, r.stdout, r.stderr))
            self.assertIn("No release", r.stdout + r.stderr)
            self.assertEqual(calls, "", "a finished run must never be answered with a new dispatch")
        self.assertIn("state=unknown", out)   # an empty conclusion is its own state, the URL does not shift into it

    def test_no_run_starts_ci_and_passes_on_success(self):
        r, out, calls = self.run_gate(["", "completed|success|https://x/2"], dispatched="SHA")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("state=success", out)
        self.assertIn("workflow run ci.yml --ref main", calls)

    def test_no_run_starts_ci_and_fails_on_failure(self):
        r, out, calls = self.run_gate(["", "completed|failure|https://x/2"], dispatched="SHA")
        self.assertEqual(r.returncode, 1)
        self.assertIn("state=failure", out)
        self.assertTrue(calls)

    def test_dispatched_run_for_another_commit_fails_with_a_clear_message(self):
        r, out, calls = self.run_gate([""], dispatched="b" * 40)
        self.assertEqual(r.returncode, 1)
        self.assertIn("moved", r.stdout + r.stderr)
        self.assertIn("Start the release again for the new head", r.stdout + r.stderr)
        self.assertIn("state=moved", out)

    def test_dispatch_never_seen_fails_closed(self):
        r, out, calls = self.run_gate([""], dispatched="")
        self.assertEqual(r.returncode, 1)
        self.assertIn("state=dispatch-not-seen", out)

    def test_pull_request_only_history_counts_as_no_run(self):
        # the query drops pull_request runs, so a history of only those reaches the gate as "no run": CI is started
        gate = job_block(TEXT["rolling-release"], "ci-gate")
        self.assertIn('select(.event != "pull_request")', gate)
        r, out, calls = self.run_gate(["", "completed|success|https://x/3"], dispatched="SHA")
        self.assertEqual(r.returncode, 0)
        self.assertTrue(calls)

    def test_still_running_waits_then_passes_or_times_out(self):
        r, out, calls = self.run_gate(["in_progress||https://x/1", "completed|success|https://x/1"], max_wait="1")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("state=success", out)
        self.assertEqual(calls, "", "a run that is still going must never be answered with a dispatch")
        r, out, calls = self.run_gate(["in_progress||https://x/1"], max_wait="0")
        self.assertEqual(r.returncode, 1)
        self.assertIn("state=running", out)
        self.assertEqual(calls, "")

    def test_override_and_dry_run_never_dispatch_or_wait(self):
        r, out, calls = self.run_gate(["completed|failure|https://x/1"], override="true")
        self.assertEqual(r.returncode, 0)
        self.assertIn("overridden=true", out)
        r, out, calls = self.run_gate([""], override="true")
        self.assertEqual((r.returncode, calls), (0, ""))
        self.assertIn("state=none", out)
        r, out, calls = self.run_gate([""], dry_run="true")
        self.assertEqual((r.returncode, calls), (0, ""))
        self.assertIn("overridden=false", out)


class TesterReleaseOnly(unittest.TestCase):
    def test_linux_gate(self):
        text = TEXT["linux-release"]
        gate = job_block(text, "gate")
        self.assertIn(r"^v[0-9]+\.[0-9]+\.[0-9]+$", gate)
        self.assertIn('"$PRERELEASE" != true', gate)
        self.assertIn("::notice::Skipped", gate)
        zip_job = job_block(text, "linux-zip")
        self.assertIn("needs: gate", zip_job)
        self.assertIn("needs.gate.outputs.run == 'true'", zip_job)
        self.assertRegex(job_block(text, "attach"), r"needs: linux-zip")

    def test_macos_gate(self):
        text = TEXT["macos-release"]
        gate = job_block(text, "gate")
        self.assertIn(r"^v[0-9]+\.[0-9]+\.[0-9]+$", gate)
        self.assertIn("shadps4-d1-macos.zip", gate)
        self.assertIn('"d1-${commit:0:7}"', gate)   # d1-<commit> first, d1-latest after, as the zip job does
        self.assertIn("::notice::Skipped", gate)
        first = job_block(text, "macos-servers-build")
        self.assertIn("needs: gate", first)
        self.assertIn("needs.gate.outputs.run == 'true'", first)
        # everything else hangs off that job, so a skip skips the run without failing it
        self.assertIn("needs: macos-servers-build", job_block(text, "macos-servers"))
        self.assertIn("needs: macos-servers", job_block(text, "macos-zip"))
        self.assertIn("needs: macos-zip", job_block(text, "macos-smoke"))
        self.assertRegex(job_block(text, "attach"), r"needs: \[macos-zip, macos-smoke\]")

    def test_tag_pattern_is_what_rolling_creates(self):
        # the rolling plan names tags vX.Y.Z (rolling_plan.py next_version); the gates match exactly that
        sys.path.insert(0, str(ROOT / "tools" / "release"))
        try:
            import rolling_plan as rp
            tag = "v" + rp.next_version(["v0.1.18", "v0.1.19", "deps-tiger-trim-82c57cb"])
            plan_tag = rp.TAG_RE
        finally:
            sys.path.pop(0)
        self.assertEqual(tag, "v0.1.20")
        pattern = re.compile(r"^v[0-9]+\.[0-9]+\.[0-9]+$")
        self.assertEqual(plan_tag.pattern, r"^v(\d+)\.(\d+)\.(\d+)$")
        self.assertRegex(tag, pattern)
        for other in ("deps-tiger-trim-82c57cb", "weekly-2026-12-13", "rolling-pending", "v0.1", "v0.1.19-rc1"):
            self.assertNotRegex(other, pattern)


class Locked(unittest.TestCase):
    def test_cargo_is_locked(self):
        for name, text in TEXT.items():
            self.assertNotIn("RUST_TOOLCHAIN", text, name)   # the toolchain follows CI, not a release-only pin
            for line in text.split("\n"):
                if re.search(r"\bcargo (build|test|run)\b", line) and not line.lstrip().startswith("#"):
                    self.assertIn("--locked", line, f"{name}: cargo without --locked: {line.strip()}")


if __name__ == "__main__":
    unittest.main()
