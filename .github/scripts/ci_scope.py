#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Prints which CI jobs a pull request cannot affect (skip_<job>=true), from the files it changes.

A job is skipped only when every changed file is in a folder that job never reads. Any other file, or no
answer from git, runs it. Pushes to main always run everything."""
import subprocess

NOBODY = ("native/", "docs/", "linux/", "macos/", "tests/")  # read by none of these jobs
UNREAD = {
    # The Rust tests read ps4/ and replay scripts through tools/script-host.
    "rust": NOBODY + ("tools/launcher/",),
    # The script tests read ps4/scripts, ps4/fixtures and tools/ps4_setup.
    "scripts": NOBODY + ("tools/launcher/", "ps4/d1-server/"),
    # The launcher builds from tools/launcher and branding/.
    "launcher": NOBODY + ("tools/script-host/", "ps4/d1-server/", "ps4/scripts/"),
}


def skips(paths):
    return {job: bool(paths) and all(p.startswith(unread) for p in paths) for job, unread in UNREAD.items()}


if __name__ == "__main__":
    # A pull request is checked out as a merge commit: its first parent is the base it is tested on.
    # Without rename detection a moved file counts at both places.
    diff = subprocess.run(["git", "diff", "--no-renames", "--name-only", "-z", "HEAD^1", "HEAD", "--"], stdout=subprocess.PIPE, check=False)
    paths = [p.decode("utf-8", "surrogateescape") for p in diff.stdout.split(b"\0") if p] if diff.returncode == 0 else []
    for job, skip in skips(paths).items():
        print(f"skip_{job}={str(skip).lower()}")
