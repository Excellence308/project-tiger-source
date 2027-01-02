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
import unittest
from pathlib import Path
from unittest.mock import patch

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
                sent = self.rfile.read(int(self.headers.get("Content-Length") or 0))
                test.seen.append((self.command, self.path, self.headers.get("Authorization", ""), *([json.loads(sent)] if sent else [])))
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
        I.API = f"http://127.0.0.1:{site.server_port}/tester"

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
        self.assertEqual(self.seen, [("POST", "/tester/new", "")])                 # once: the saved one is used from then on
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

    LOGIN = {"name": "Ada_Acc", "password": "a long pass phrase"}

    def account(self, op, *answers):
        self.answers = list(answers)
        return I.account(self.file, op, *(self.LOGIN.values() if op in ("create", "sign-in") else ()))

    def kept(self):
        return sorted(I.read(p) for p in self.file.parent.glob("tester-key-before*.txt"))

    def test_creating_an_account_is_for_the_guardian_of_this_pc(self):
        made = {"name": "Ada_Acc", "recovery": "AAAAA-BBBBB-CCCCC-DDDDD-EEEEE-F"}
        self.assertEqual(self.account("create", (200, {"key": KEY, "tester": "t01234567"}), (200, made)), ("", made))
        self.assertEqual(self.seen, [("POST", "/tester/new", ""), ("POST", "/account/create", "Bearer " + KEY, self.LOGIN)])
        self.assertEqual(I.read(self.file), KEY)
        self.assertEqual(self.account("create", (409, {"error": "taken", "message": "That name is taken."}))[0], "That name is taken.")
        self.assertIn("does not understand", self.account("create", (200, {"name": "Ada_Acc"}))[0])

    def test_signing_in_keeps_this_pcs_own_guardian_and_signing_out_brings_it_back(self):
        I.store(self.file, KEY)
        self.assertEqual(self.account("sign-in", (200, {"name": "Ada_Acc", "key": OTHER, "kept": True}))[0], "")
        self.assertEqual((self.seen, I.read(self.file), self.kept()), ([("POST", "/account/sign-in", "Bearer " + KEY, self.LOGIN)], OTHER, [KEY]))
        self.assertEqual(self.account("", (200, {"name": "Ada_Acc"})), ("", {"name": "Ada_Acc"}))
        self.assertEqual(self.account("sign-out", (200, {"name": None}))[0], "")
        self.assertEqual((I.read(self.file), self.kept()), (KEY, []))

    def test_a_key_that_is_kept_never_replaces_another_one(self):
        I.store(self.file, KEY)
        I.set_aside(self.file)
        I.store(self.file, OTHER)
        third = KEY[:-1] + "7"
        self.assertEqual(self.account("sign-in", (200, {"name": "Ada_Acc", "key": third, "kept": True}))[0], "")
        self.assertEqual((I.read(self.file), self.kept()), (third, sorted([KEY, OTHER])))

    def test_a_dead_key_and_a_pc_without_one(self):
        self.assertEqual(self.account("sign-in", (200, {"name": "Ada_Acc", "key": OTHER, "kept": False}))[0], "")
        self.assertEqual((self.seen[0][2], I.read(self.file), self.kept()), ("", OTHER, []))
        self.assertEqual(self.account("", (401, {"error": "key_invalid", "message": "x"})), ("", {"name": None}))
        self.assertEqual(self.account("sign-out", (200, {"name": None}))[0], "")
        self.assertFalse(self.file.exists())
        self.assertEqual(I.account(self.file), ("", {"name": None}))         # nothing is asked, and no key is made by looking

    def test_what_goes_wrong_leaves_the_guardian_alone(self):
        I.store(self.file, KEY)
        for status, body, words in ((401, {"error": "wrong", "message": "Don't belong together."}, "belong together"), (503, {"message": "Not yet."}, "Not yet."),
                                    (200, {"name": "Ada_Acc", "key": "d1t_short"}, "does not understand"), (302, {}, "status 302")):
            self.assertIn(words, self.account("sign-in", (status, body))[0])
        before = I.store
        self.addCleanup(setattr, I, "store", before)
        I.store = lambda *a: (_ for _ in ()).throw(OSError("full"))
        self.assertEqual(self.account("sign-in", (200, {"name": "Ada_Acc", "key": OTHER, "kept": True}))[0], I.NO_ROOM)
        self.assertEqual((I.read(self.file), self.kept()), (KEY, []))
        I.API = "http://127.0.0.1:9/tester"
        self.assertEqual(self.account("sign-in")[0], I.OFFLINE)

    def test_the_terminal_menu(self):
        said = {"name": "Ada_Acc", "key": OTHER, "kept": False}
        with patch("builtins.input", side_effect=["s", "Ada_Acc"]), patch.object(I.getpass, "getpass", return_value=self.LOGIN["password"]):
            self.answers = [(200, said)]
            code, out = self.run_main("account")
        self.assertEqual((code, self.seen[-1][3]), (0, self.LOGIN))
        self.assertIn(I.SIGNED_IN, out)
        self.assertNotIn(self.LOGIN["password"], out)
        with patch("builtins.input", side_effect=["y"]):
            self.answers = [(200, {"name": "Ada_Acc"}), (200, {"name": None})]
            self.assertIn(I.OUT_NEW, self.run_main("account")[1])

    def test_the_words_are_the_same_on_windows(self):
        header = (ROOT / "tools/launcher/include/d1l/hosted.h").read_text(encoding="utf-8")
        for py, cpp in (("TITLE", "kLoginTitle"), ("ABOUT", "kLoginAbout"), ("OTHER", "kLoginOther"), ("CODE", "kLoginCode"), ("LOST", "kLoginLost"), ("SIGNED_IN", "kLoginDone"),
                        ("MANAGE", "kLoginManage"), ("OUT_BACK", "kLoginOutBack"), ("OUT_NEW", "kLoginOutNew"), ("WEBSITE", "kLoginWebsite"), ("CHOICE", "kLoginChoice")):
            self.assertIn(f'{cpp} = "{getattr(I, py)}";', header)
        for name in ("linux/d1-launcher.py", "linux/d1_identity.py", "native/launcher/d1-native-launcher.py", "macos/Play-macOS.command", "tools/launcher/src/hosted.cpp",
                     "tools/launcher/src/destiny_main.cpp", "tools/launcher/src/destiny_settings.cpp", "tools/launcher/src/account_ui.cpp", "tools/launcher/ui/src/screens/ServersScreen.tsx"):
            self.assertNotRegex((ROOT / name).read_text(encoding="utf-8"), "(?i)sign.?in with discord", name)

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
