# SPDX-License-Identifier: GPL-2.0-or-later
"""Keep the three distributed setup sources in sync with their Cargo bin sources.

Both paths are intentional: tools/ps4_setup/README.md advertises source copies,
while CI compiles the crate entry points. Do not require Cargo or private inputs.
"""
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
TOOLS = ("d1-byte-scan.rs", "d1-pkg-header-audit.rs", "d1-platform.rs")


def same_source(a, b):
    # The crate tree forces LF; a Windows checkout can give the setup tools CRLF.
    # Preserve all other bytes, including spaces, BOMs and the final newline.
    return a.replace(b"\r\n", b"\n") == b.replace(b"\r\n", b"\n")


class SetupToolParity(unittest.TestCase):
    def test_setup_sources_match_cargo_bins(self):
        for name in TOOLS:
            setup = Path("tools/ps4_setup") / name
            cargo = Path("ps4/d1-server/crates/d1-pkg/src/bin") / name
            with self.subTest(tool=name):
                self.assertTrue(same_source((ROOT / setup).read_bytes(), (ROOT / cargo).read_bytes()),
                                f"source drift: compare {setup} with {cargo}")

    def test_only_checkout_line_endings_are_ignored(self):
        self.assertTrue(same_source(b"first\r\nlast\r\n", b"first\nlast\n"))
        self.assertFalse(same_source(b"first\r\nchanged\r\n", b"first\nlast\n"))
        self.assertFalse(same_source(b"last", b"last\n"))
