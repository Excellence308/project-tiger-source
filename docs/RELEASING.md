# Releasing

## Rolling tester releases (CI)

`.github/workflows/rolling-release.yml` builds the Windows tester zip and publishes it as the next patch release
(`vX.Y.Z` becomes `vX.Y.(Z+1)`), so client-side changes reach testers without a hand-made release.

- **When.** Only when a maintainer starts it (Actions > rolling-release > Run workflow, `dry_run` off). It has no timer.
  It builds only if something client-side changed since the highest `vX.Y.Z` release: the emulator build
  (`emulator-latest`; see below) is another commit than the one that release records, or this
  repository changed under `tools/launcher/`, `tools/ps4_setup/`, `linux/`, `ps4/profiles/`, `ps4/scripts/` or
  `tools/release/` since its source commit. A release without those commits recorded counts as changed. The decision is `tools/release/rolling_plan.py` (tests: `tests/test_rolling_plan.py`). The
  commits are read from the release notes (rolling releases write them there) and only for older releases from the
  `RELEASE.txt` inside the zip.
- **CI gate.** A release is built only for a `main` commit whose `ci.yml` run concluded success (job `ci-gate`).
  The order is: plan, CI gate, Windows zip, then `linux-release.yml` and `macos-release.yml` attach the Linux and
  macOS zips to the same tag. All three zips come from one commit and one emulator commit, so every platform gets the
  same launcher and the same fixes.
- **What.** The launcher (`tools/launcher/build.ps1 -Version`), the six servers (`cargo build --release`), the emulator
  from the `emulator-latest` release (below), then `tools/release/New-TesterRelease.ps1` and `SHA256SUMS.txt`. Any failed
  step means nothing is published. Build-time downloads (the pinned PowerShell and Python zips, whose SHA-256 the
  script checks, chocolatey's protoc and LLVM, the emulator asset) are fetch-only.
- **The release.** A normal release (not draft, not pre-release), created only from `main`. It is created with the notes'
  first line `rolling-pending`; the workflow then starts `linux-release` and `macos-release` for the tag (a release
  made with the workflow token does not trigger them), and only when both have started edits the first line to
  `rolling`. Ops picks up releases whose notes start with `rolling`; a release left at `rolling-pending` means a
  dispatch failed and needs a look. The notes list the reason, the emulator and source commits and the commit subjects
  (`@` is followed by a zero-width space so nobody is notified). Ops publishes the Windows zip first and adds the
  Linux and macOS zips to the same tag when they arrive.
- **macOS.** `macos-release.yml` takes `shadps4-d1-macos.zip` from the emulator release `emulator-<commit>`, else `emulator-latest`,
  and fails if that release is not of the base zip's emulator commit or has no such asset. It has no other fallback.
  The `-latest` release carries the win64, linux-appimage and macOS zips, so all three platforms get the same
  emulator commit. Windows and Linux don't wait for a Mac: the emulator's macOS zip is added to the same releases when it is
  built, and a player release that went out without one then gets its macOS zip by itself. When GitHub has no Mac free and
  cancels a job, `mac-retry.yml` starts it again, up to five times. If `macos-26` stays out of reach, start the workflow by hand
  with `-f release_tag=vX.Y.Z -f upload=true -f arm_runner=macos-15`.
- **Reaching testers.** CI uploads only to GitHub. Ops on the VPS side picks up a new `rolling` GitHub release, scans it
  and publishes it for the launcher; a tester's launcher then sees it at its next start (usually within about
  10 minutes of the release appearing).
- **Dry run.** Actions > rolling-release > Run workflow with `dry_run` on (the default) builds everything and keeps the
  zip as a workflow artifact for 7 days; nothing is published.

If the `-latest` emulator release moves while the workflow runs, the build fails on purpose; start it again to
take the new build.

The newest release is always at <https://github.com/p3n1cillin/project-tiger-source/releases/latest>; no
document names it.

## Where the emulator builds come from

The emulator's source is [`emulator/`](../emulator/). `.github/workflows/emulator.yml` builds it, and on `main` publishes the
pre-releases `emulator-latest` and `emulator-<sha7>` of this repository. They are never marked Latest and are not player
releases. It keeps the newest five `emulator-<sha7>` and every one a `vX.Y.Z` release names.
A merge made by another workflow (auto-merge) starts no push run, so pull requests that touch `emulator/`, `.gitmodules` or
`emulator.yml` are merged by hand once green (the emulator build is not a required check). `rolling-release` fails until
`emulator-latest` is up to date.

`rolling-release`, `linux-release` and `macos-release` take the emulator only from these releases, and the "Emulator commit"
of a release is a commit of this repository.

Up to v0.1.39 the emulator came from a separate fork, and the "Emulator commit" of those releases is a commit of that fork.
Their Linux and macOS zips cannot be rebuilt: the workflows fail and say so. The fork's history is kept in this repository
as `refs/archive/emulator/d1` and `refs/archive/emulator/tags/<tag>`, so the source of builds already given to players
stays available: `git fetch origin "refs/archive/emulator/*:refs/archive/emulator/*"`.

## Merging a newer upstream shadPS4

`emulator/UPSTREAM` holds the upstream commit `emulator/` is based on. With `new` set to the upstream commit to merge,
in a clean checkout:

```sh
git fetch https://github.com/shadps4-emu/shadPS4 "$(cat emulator/UPSTREAM)" "$new"
old=$(cat emulator/UPSTREAM)
ours=$(git commit-tree HEAD:emulator -p $old -m ours)
t=$(git merge-tree --write-tree --merge-base=$old $ours $new)   # exit code 1: conflicts, listed below the tree id
git rm -rq --cached emulator && git read-tree --prefix=emulator/ ${t%%$'\n'*} && git checkout -q -- emulator
git clean -fdq emulator   # files upstream removed
echo $new > emulator/UPSTREAM && git add emulator/UPSTREAM
```

After conflicts the files hold the markers: fix them and `git add` them before committing.

The merged tree brings upstream's `emulator/.gitmodules` and `emulator/.github/` back as conflicts or new files: put submodule
changes into the root [`.gitmodules`](../.gitmodules) (paths and names start with `emulator/`), take workflow changes into
`.github/workflows/emulator.yml`, and delete both from `emulator/`.

## By hand

`tools/release/New-TesterRelease.ps1` is the same assembly for a local build; its header lists the inputs.
