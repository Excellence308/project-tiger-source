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
import json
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


def step_script(block: str, step_name: str, indent: int = 10) -> str:
    """The `run: |` script of the step with that name, dedented."""
    i = block.index(f"- name: {step_name}")
    j = block.index("run: |\n", i)
    lines = []
    for line in block[j + len("run: |\n"):].split("\n"):
        if line.strip() and not line.startswith(" " * indent):
            break
        lines.append(line[indent:])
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
                       "emulator-latest moved", "PowerShell-7.7.0-win-x64.zip", "python-3.14.11-embed-amd64.zip",
                       "-PwshZip ci-pwsh.zip -PythonZip ci-python.zip"):
            self.assertIn(needle, build)
        self.assertIn("sha256sum -c SHA256SUMS.txt", job_block(self.text, "publish"))

    def test_native_bundle_is_built_pinned_and_passed(self):
        # The launcher's "Run without the emulator" needs bin/native in the zip (0.1.34 shipped without it).
        build = job_block(self.text, "build")
        for needle in ("-NativeExe ci-d1native.exe -SdlZip ci-sdl3.zip", "native/build-win.ps1", "SDL3-3.4.22-win32-x64.zip",
                       "bin/native/SDL3.dll", "bin/native/shadPS4.exe"):
            self.assertIn(needle, build)
        # downloads that are built from are pinned: the MinGW zip by SHA-256, the headers by commit
        self.assertRegex(build, r"\$mingwSha = '[0-9a-f]{64}'")
        self.assertRegex(build, r"\$vkCommit = '[0-9a-f]{40}'")
        self.assertIn("is not the pinned", build)

    def test_the_linux_zip_gets_a_ready_built_d1native(self):
        # SteamOS and Bazzite have no C headers: without it "Run without the emulator" cannot start there.
        job = job_block(TEXT["linux-release"], "linux-zip")
        for needle in ("make -C native", '--native native/d1native --native-commit "$(git rev-parse HEAD)"', 'test -x "$d/native/d1native"',
                       "GLIBC_2.35"):
            self.assertIn(needle, job)

    @unittest.skipUnless(find_bash(), "needs bash")
    def test_the_linux_job_still_builds_a_tag_from_before_the_ready_built_d1native(self):
        job = job_block(TEXT["linux-release"], "linux-zip")
        build = step_script(job, "Build the native game (d1native), so that players need no compiler")
        assemble = step_script(job, "Assemble")
        stubs = 'curl() { echo CURL; return 1; }\nmake() { echo MAKE; return 1; }\ngit() { echo abc; }\nsha256sum() { :; }\n'
        for new in (False, True):
            with self.subTest(new=new), tempfile.TemporaryDirectory() as tmp:
                (Path(tmp) / "linux").mkdir()
                (Path(tmp) / "linux" / "make-linux-release.sh").write_text(
                    'printf "%s\\n" "$@" > args\n' + ("# --native-commit)\n" if new else ""), newline="\n")
                def run(script):
                    return subprocess.run([find_bash(), "-e", "-c", stubs + script], cwd=tmp, capture_output=True, text=True, timeout=30,
                                          stdin=subprocess.DEVNULL)
                r = run(build)
                if new:
                    self.assertIn("CURL", r.stdout)
                else:
                    self.assertEqual(r.returncode, 0, r.stderr)
                    self.assertNotIn("CURL", r.stdout)
                r = run(assemble)
                self.assertEqual(r.returncode, 0, r.stderr)
                args = (Path(tmp) / "args").read_text().split("\n")
                self.assertEqual("--native" in args, new, args)

    def test_rolling_build_never_takes_githubs_latest(self):
        # The site publishes a rolling build after its checks and marks it Latest then; before that, GitHub's Latest
        # page must not offer it (testers installed an unreleased build from there, #1357).
        publish = job_block(self.text, "publish")
        self.assertIn("--latest=false", publish)
        self.assertNotRegex(publish, r"--latest(?!=false)")
        self.assertNotIn("--prerelease", publish)   # linux-release.yml skips pre-releases

    def test_release_launcher_has_the_webview_home(self):
        build = job_block(self.text, "build")
        self.assertIn("build.ps1 -Version $env:VERSION -WebViewUi", build)   # #1365: else no pages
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
        self.assertIn('mactag="emulator-${EMULATOR_COMMIT:0:7}"', publish)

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
        self.assertIn('"emulator-${commit:0:7}"', gate)   # emulator-<commit> first, -latest after, as the zip job does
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
            tag = "v" + rp.next_version(["v0.1.18", "v0.1.19", "deps-tiger-trim-82c57cb", "emulator-latest", "emulator-82c57cb"])
            plan_tag = rp.TAG_RE
        finally:
            sys.path.pop(0)
        self.assertEqual(tag, "v0.1.20")
        pattern = re.compile(r"^v[0-9]+\.[0-9]+\.[0-9]+$")
        self.assertEqual(plan_tag.pattern, r"^v(\d+)\.(\d+)\.(\d+)$")
        self.assertRegex(tag, pattern)
        for other in ("deps-tiger-trim-82c57cb", "emulator-latest", "emulator-82c57cb", "weekly-2026-12-13", "rolling-pending", "v0.1", "v0.1.19-rc1"):
            self.assertNotRegex(other, pattern)


class EmulatorSource(unittest.TestCase):
    """The emulator comes from this repository's emulator-* releases, and nowhere else."""
    EMU = (WF / "emulator.yml").read_text(encoding="utf-8")
    OTHER = "was not built from this repository's emulator/"

    def test_every_workflow_takes_this_repository_s_emulator_releases(self):
        for name, text in TEXT.items():
            self.assertNotRegex(text, r"EMULATOR_REPO|emulator_repo|EMULATOR_TAG_PREFIX|\bd1-latest\b|\"d1-\$", name)
            self.assertIn("emulator-latest", text, name)

    def test_no_workflow_script_or_tool_names_the_old_repository(self):
        # test sources keep the old wording of published releases' notes
        r = subprocess.run(["git", "ls-files", "-z", ".github", "linux", "macos", "native", "tools"], cwd=ROOT,
                           capture_output=True, check=True, stdin=subprocess.DEVNULL)
        names = [n for n in r.stdout.decode().split("\0") if n and "/tests/" not in n]
        self.assertIn("tools/release/New-TesterRelease.ps1", names)
        old = re.compile(rb"(project-tiger|d1reimagined)-shadps4")
        self.assertEqual([n for n in names if (ROOT / n).is_file() and old.search((ROOT / n).read_bytes())], [])

    def gate(self, label, want, commit_release):
        script = step_script(job_block(TEXT["macos-release"], "gate"), "Only tester releases with a macOS emulator build get a macOS zip")
        stub = ('gh() { case "$*" in\n'
                f'  *"--json body"*) echo "Emulator commit ({label}): abc1234def" ;;\n'
                f'  "release view {want} "*"--json assets"*) echo shadps4-d1-macos.zip ;;\n'
                f'  "release view emulator-abc1234 "*) return {0 if commit_release else 1} ;;\n'
                '  *) return 1 ;;\n'
                'esac; }\n')
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ, RELEASE_TAG="v0.1.40", EMULATOR_TAG="", GITHUB_REPOSITORY="o/r", GITHUB_OUTPUT="out")
            r = subprocess.run([find_bash(), "-e", "-c", stub + script], cwd=tmp, env=env, capture_output=True, text=True,
                               timeout=30, stdin=subprocess.DEVNULL)
            out = Path(tmp) / "out"
            return r, out.read_text().strip() if out.exists() else ""

    @unittest.skipUnless(find_bash(), "needs bash")
    def test_the_macos_gate_asks_for_the_release_of_the_commit_or_latest(self):
        for commit_release, want in ((True, "emulator-abc1234"), (False, "emulator-latest")):
            with self.subTest(want=want):
                r, out = self.gate("project-tiger-source, emulator/", want, commit_release)
                self.assertEqual((r.returncode, out), (0, "run=true"), r.stdout + r.stderr)

    @unittest.skipUnless(find_bash(), "needs bash")
    def test_a_release_of_another_emulator_repository_is_not_rebuilt(self):
        r, out = self.gate("another-fork, branch x", "emulator-latest", False)
        self.assertEqual((r.returncode, out), (1, ""), r.stdout + r.stderr)
        self.assertIn(self.OTHER, r.stdout)
        for name, job in (("linux-release", "linux-zip"), ("macos-release", "macos-zip")):
            script = step_script(job_block(TEXT[name], job), "Fetch the Windows base zip; read its version and emulator commit")
            for label, code in (("another-fork, branch x", 1), ("project-tiger-source, emulator/", 0)):
                stub = ('gh() { :; }\n'
                        'unzip() { case "$1" in -Z1) echo RELEASE.txt ;; *) printf '
                        f'"Project Tiger tester release 1.2.3\\nEmulator commit ({label}): abc1234def\\n" ;; esac; }}\n')
                with self.subTest(name=name, label=label), tempfile.TemporaryDirectory() as tmp:
                    r = subprocess.run([find_bash(), "-e", "-c", stub + script], cwd=tmp, capture_output=True, text=True,
                                       timeout=30, stdin=subprocess.DEVNULL,
                                       env=dict(os.environ, RELEASE_TAG="v1.2.3", GITHUB_REPOSITORY="o/r", GITHUB_OUTPUT="out"))
                    self.assertEqual(r.returncode, code, r.stdout + r.stderr)
                    self.assertEqual(self.OTHER in r.stdout, bool(code))

    def test_emulator_builds_are_never_latest_or_a_player_release(self):
        publish = job_block(self.EMU, "publish")
        creates = [line for line in publish.split("\n") if "gh release create" in line]
        self.assertEqual(len(creates), 2)
        for line in creates:
            self.assertRegex(line, r'create "?emulator-')
            self.assertIn('--target "$GITHUB_SHA" --prerelease --latest=false', line)
        for asset in ("win64", "linux-appimage", "macos"):
            self.assertIn(f"shadps4-d1-{asset}.zip", publish)
        self.assertIn("github.ref == 'refs/heads/main'", publish)
        publish, mac = self.EMU.split("\n  publish:\n")[1].split("\n  publish-macos:\n")
        self.assertEqual([self.EMU.count("contents: write"), publish.count("contents: write"), mac.count("contents: write")], [2, 1, 1])
        # Windows and Linux never wait for a Mac; its job only adds to the emulator's releases
        self.assertNotIn("macos-sdl", publish)
        self.assertIn("needs: [get-info, publish, macos-sdl]", mac)
        self.assertNotIn("gh release create", mac)

    @unittest.skipUnless(find_bash(), "needs bash")
    def test_pruning_keeps_the_newest_five_and_what_a_player_release_names(self):
        script = step_script(job_block(self.EMU, "publish"), "Prune old emulator-<sha7> releases", indent=8)
        rows = "".join(f"2026-12-{i:02d}T00:00:00Z emulator-000000{i}\\n" for i in range(1, 9))
        stub = ('set -e -o pipefail\n'
                'gh() { case "$*" in\n'
                '  api*"^v[0-9]"*) echo "Emulator commit (x): 0000002abc" ;;\n'
                f'  api*) printf "{rows}" ;;\n'
                '  "release delete "*) echo "$3" >> deleted ;;\n'
                'esac; }\n')
        with tempfile.TemporaryDirectory() as tmp:
            r = subprocess.run([find_bash(), "-c", stub + script], cwd=tmp, capture_output=True, text=True, timeout=30,
                               stdin=subprocess.DEVNULL, env=dict(os.environ, GH_REPO="o/r"))
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual((Path(tmp) / "deleted").read_text().split(), ["emulator-0000003", "emulator-0000001"])


def github_script(path: Path) -> str:
    """The first actions/github-script body of a workflow, dedented."""
    text = path.read_text(encoding="utf-8")
    lines = []
    for line in text[text.index("          script: |\n"):].split("\n")[1:]:
        if line.strip() and not line.startswith(" " * 12):
            break
        lines.append(line[12:])
    return "\n".join(lines)


class EmulatorNeverStale(unittest.TestCase):
    """An auto-merge starts no push run: nothing may ship, or stay unbuilt, because of that."""
    EMU = EmulatorSource.EMU

    def run_bash(self, script, stubs, env):
        with tempfile.TemporaryDirectory() as tmp:
            r = subprocess.run([find_bash(), "-e", "-c", stubs + script], cwd=tmp, capture_output=True, text=True, timeout=30,
                               stdin=subprocess.DEVNULL, env=dict(os.environ, GITHUB_OUTPUT="out", GITHUB_STEP_SUMMARY="sum",
                                                                  GITHUB_REPOSITORY="o/r", **env))
            out = Path(tmp) / "out"
            return r, out.read_text() if out.exists() else ""

    @unittest.skipUnless(find_bash(), "needs bash")
    def test_a_release_refuses_an_emulator_older_than_its_emulator_folder(self):
        script = step_script(job_block(TEXT["rolling-release"], "plan"), "Decide")
        for differs in (True, False):
            stubs = (f'gh() {{ case "$*" in *targetCommitish*) echo {"a" * 40} ;; *) echo "{{}}" ;; esac; }}\n'
                     f'git() {{ return {int(differs)}; }}\n'
                     'python3() { echo build=false; }\njq() { echo x; }\n')
            with self.subTest(differs=differs):
                r, _ = self.run_bash(script, stubs, dict(DRY_RUN="false"))
                self.assertEqual(r.returncode, int(differs), r.stdout + r.stderr)
                self.assertEqual("run emulator.yml on main" in r.stdout, differs)

    def test_a_hand_merge_of_an_emulator_change_builds_it(self):
        push = self.EMU[self.EMU.index("  push:\n"):self.EMU.index("  pull_request:\n")]
        self.assertIn("branches: [main]", push)
        self.assertIn("paths: ['emulator/**', '.gitmodules', '.github/workflows/emulator.yml']", push)

    @unittest.skipUnless(shutil.which("node"), "needs node")
    def test_auto_merge_is_never_on_for_an_emulator_change(self):
        script = github_script(WF / "triage.yml")
        harness = """
          const [files, auto] = JSON.parse(process.argv[1]);
          const calls = [];
          const pr = { number: 1, node_id: 'n', state: 'open', draft: false, base: { ref: 'main' }, additions: 1, deletions: 0,
            labels: [{ name: 'size/XS' }], auto_merge: auto ? {} : null, user: { login: 'o' } };
          const github = { rest: { pulls: { get: async () => ({ data: pr }), listFiles: 'files' }, issues: {} },
            paginate: async () => files.map((filename) => ({ filename })),
            graphql: async (q) => calls.push(q.includes('disable') ? 'off' : 'on') };
          const context = { repo: { owner: 'o', repo: 'r' }, payload: { action: 'synchronize', pull_request: pr } };
          (async () => {
          SCRIPT
          })().then(() => console.log(JSON.stringify(calls)));
        """.replace("SCRIPT", script)
        for files, auto, calls in ((["docs/a.md"], False, '["on"]'), (["emulator/src/a.cpp"], False, "[]"),
                                   ([".gitmodules"], False, "[]"), ([".github/workflows/emulator.yml"], False, "[]"),
                                   (["docs/a.md", "emulator/x"], True, '["off"]')):
            with self.subTest(files=files, auto=auto):
                r = subprocess.run(["node", "-e", harness, "--", f"[{files!r}, {str(auto).lower()}]".replace("'", '"')],
                                   capture_output=True, text=True, timeout=30, stdin=subprocess.DEVNULL)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual(r.stdout.strip(), calls)

    @unittest.skipUnless(shutil.which("node"), "needs node")
    def test_sweep_leaves_an_approved_emulator_change_for_a_hand_merge(self):
        harness = """
          const files = JSON.parse(process.argv[1]);
          const calls = [];
          const pr = { number: 1, node_id: 'n', title: 't', draft: false, auto_merge: null, labels: [], user: { login: 'c' },
            head: { sha: 's', label: 'c:b' } };
          const lists = { pulls: [pr], reviews: [{ user: { login: 'o' }, state: 'APPROVED', commit_id: 's' }], files, none: [] };
          const github = {
            request: async () => ({ data: [] }),
            paginate: async (name) => lists[name],
            graphql: async () => calls.push('auto'),
            rest: {
              pulls: { list: 'pulls', listReviews: 'reviews', listFiles: 'files', get: async () => ({ data: { mergeable_state: 'clean' } }),
                merge: async () => calls.push('merge') },
              issues: { listComments: 'none', addLabels: async (a) => calls.push(...a.labels), removeLabel: async () => {} },
              checks: { listForRef: 'none' },
              actions: { listWorkflowRunsForRepo: async () => ({ data: { total_count: 0, workflow_runs: [] } }) },
            },
          };
          const context = { repo: { owner: 'o', repo: 'r' } };
          const core = { info() {}, warning: (m) => calls.push(m) };
          (async () => {
          SCRIPT
          })().then(() => console.log(JSON.stringify(calls)));
        """.replace("SCRIPT", github_script(WF / "sweep.yml"))
        held, merged = '["approved","maintainer merge"]', '["approved","merge"]'
        for files, calls in (([{"filename": "docs/a.md"}], merged), ([{"filename": "emulator/a.cpp"}], held),
                             ([{"filename": "docs/a.cpp", "previous_filename": "emulator/a.cpp"}], held)):
            with self.subTest(files=files):
                r = subprocess.run(["node", "-e", harness, "--", json.dumps(files)], capture_output=True, text=True, timeout=30,
                                   stdin=subprocess.DEVNULL)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual(r.stdout.strip(), calls)


class Locked(unittest.TestCase):
    def test_cargo_is_locked(self):
        for name, text in TEXT.items():
            self.assertNotIn("RUST_TOOLCHAIN", text, name)   # the toolchain follows CI, not a release-only pin
            for line in text.split("\n"):
                if re.search(r"\bcargo (build|test|run)\b", line) and not line.lstrip().startswith("#"):
                    self.assertIn("--locked", line, f"{name}: cargo without --locked: {line.strip()}")


if __name__ == "__main__":
    unittest.main()
