# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""linux/d1_identity.py against a stand-in for the website: nobody is asked for a key, and the secret is never printed."""
import contextlib
import http.server
import importlib.util
import io
import json
import os
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("d1_identity_test", ROOT / "linux" / "d1_identity.py")
I = importlib.util.module_from_spec(spec)
spec.loader.exec_module(I)
KEY, OTHER = "d1t_ABCDEFGHJKMNPQRSTVWXYZ0123456789", "d1t_ABCDEFGHJKMNPQRSTVWXYZ0123456788"


class Identity(unittest.TestCase):
    def setUp(self):
        self.answers, self.seen = [], []
        test = self

        class Site(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                test.seen.append((self.command, self.path, self.headers.get("Authorization", "")))
                status, body = test.answers.pop(0)
                self.send_response(status)
                self.end_headers()
                self.wfile.write(json.dumps(body).encode())
            do_POST = do_GET

            def log_message(self, *args):
                pass
        site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
        threading.Thread(target=site.serve_forever, daemon=True).start()
        self.addCleanup(site.server_close)
        self.addCleanup(site.shutdown)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.file = Path(tmp.name) / "conf" / "tester-key.txt"
        before = I.API
        self.addCleanup(setattr, I, "API", before)
        I.API = f"http://127.0.0.1:{site.server_port}"

    def run_main(self, *args):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = I.main([str(self.file), *args])
        self.assertNotIn("d1t_", out.getvalue())
        return code, out.getvalue()

    def test_the_first_play_gets_one_and_keeps_it(self):
        self.answers = [(200, {"key": KEY, "tester": "t01234567"})]
        self.assertEqual(self.run_main(), (0, ""))
        self.assertEqual(self.file.read_text(), KEY + "\n")
        if os.name == "posix":
            self.assertEqual(self.file.stat().st_mode & 0o777, 0o600)
        self.assertEqual(I.own(self.file), (KEY, 200, ""))
        self.assertEqual(self.run_main(), (0, ""))
        self.assertEqual(self.seen, [("POST", "/new", "")])                 # once: the saved one is used from then on
        self.assertEqual([p.name for p in self.file.parent.iterdir()], [self.file.name])

    def test_a_refusal_is_the_websites_sentence_and_saves_nothing(self):
        for status, body, words in ((429, {"message": "Too many.\n"}, "Too many."), (200, {"key": "d1t_short"}, "does not understand"), (502, [], "status 502")):
            self.answers = [(status, body)]
            code, said = self.run_main()
            self.assertEqual(code, 1)
            self.assertIn(words, said)
            self.assertFalse(self.file.exists())
        I.API = "http://127.0.0.1:9"
        self.assertEqual(I.own(self.file), ("", 0, I.OFFLINE))

    def sign_in(self, *answers):
        link = {"code": "ABCD-2345", "link": "https://d1reimagined.com/api/tester/link/open?c=x", "poll": "p" * 43, "interval": 2, "expires_in": 600}
        self.answers = [(200, link), *answers]
        run, until = I.SignIn(self.file), time.monotonic() + 20
        while not run.finished and time.monotonic() < until:
            time.sleep(0.05)
        return run

    def test_signing_in_sends_this_pcs_own_secret_and_saves_the_accounts(self):
        I.store(self.file, KEY)
        run = self.sign_in((202, {"status": "pending"}), (200, {"key": OTHER}))
        self.assertEqual((run.error, run.code, I.read(self.file)), ("", "ABCD-2345", OTHER))
        self.assertEqual([(m, p, a) for m, p, a in self.seen],
                         [("POST", "/link", "Bearer " + KEY), ("GET", "/link/poll", "Bearer " + "p" * 43), ("GET", "/link/poll", "Bearer " + "p" * 43)])

    def test_not_me_and_a_strange_link_leave_the_guardian_alone(self):
        I.store(self.file, KEY)
        self.assertIn("Not me", self.sign_in((403, {"error": "declined"})).error)
        self.answers = [(200, {"code": "ABCD-2345", "link": "https://example.com/", "poll": "p" * 43, "interval": 2, "expires_in": 600})]
        run = I.SignIn(self.file)
        until = time.monotonic() + 10
        while not run.finished and time.monotonic() < until:
            time.sleep(0.05)
        self.assertEqual((run.link, I.read(self.file)), ("", KEY))
        self.assertTrue(run.error)

    def test_start_new_keeps_the_old_one_beside_it(self):
        I.store(self.file, KEY)
        self.assertEqual(self.run_main("new")[0], 0)
        self.assertEqual((self.file.exists(), I.read(self.file.with_name("tester-key-before.txt"))), (False, KEY))
        self.assertEqual(self.run_main("new")[0], 0)                        # nothing saved: nothing to keep


class OneWordForEverybody(unittest.TestCase):
    def test_no_player_is_sent_for_a_key(self):
        """What a player can read in the launchers and their starters names no tester key and no /tester-key."""
        for name in ("linux/d1-launcher.py", "native/launcher/d1-native-launcher.py", "linux/d1-linux.sh", "macos/d1-mac.sh", "macos/Play-macOS.command",
                     "tools/launcher/src/hosted.cpp", "tools/launcher/src/setup.cpp", "tools/launcher/src/setup_wizard.cpp", "tools/launcher/src/destiny_settings.cpp",
                     "tools/launcher/src/destiny_main.cpp", "tools/launcher/ui/src/screens/ServersScreen.tsx", "tools/launcher/Start-D1Session.ps1", "tools/launcher/terms.txt"):
            for n, line in enumerate((ROOT / name).read_text(encoding="utf-8").splitlines(), 1):
                code = line.split("//")[0] if name.endswith((".cpp", ".tsx")) else line.split("#")[0]
                self.assertNotRegex(code, r"(?i)tester key|/tester-key(?![.\w\"])", f"{name}:{n}")


if __name__ == "__main__":
    unittest.main()
