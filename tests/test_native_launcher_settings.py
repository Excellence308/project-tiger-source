# SPDX-License-Identifier: GPL-2.0-or-later
"""F10 and the Linux native launcher share settings.ini. No Qt, servers or game needed."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock

from test_launcher_live_updates import load

LAUNCHER = Path(__file__).resolve().parents[1] / "native" / "launcher" / "d1-native-launcher.py"


class NativeSettingsTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        app = self.app = load(LAUNCHER)
        app.CONF_DIR = Path(tmp.name)
        app.CONF = app.CONF_DIR / "linux.env"
        app.NATIVE_CONF = app.CONF_DIR / "native.env"
        app.D1N_SETTINGS = app.CONF_DIR / "settings.ini"

        # The Qt stand-ins skip widget construction. Use the real page methods
        # and choice values, with no button graphics or post-save setup work.
        page = self.page = app.Launcher()
        page.nf = {k: app.PillChoice([]) for k in ("fps", "stats", "fullscreen")}
        for choice in page.nf.values():
            choice.buttons = []
        page.f = {}
        page.tiger_edit = Mock()
        page.tiger_edit.text.return_value = ""
        page.tabs = Mock()
        page.release_pill = Mock()
        for name in ("load_what_works", "say", "set_banner", "refresh_all", "ensure_script"):
            setattr(page, name, Mock())

    def test_another_tester_key_forgets_the_account_and_reports_go_on_hiding_its_name(self):
        app, page = self.app, self.page
        for name, file in (("KEYFILE", "tester-key.txt"), ("ACCOUNT_FILE", "account.json"), ("ACCOUNT_BEFORE", "account-before.json")):
            setattr(app, name, app.CONF_DIR / file)
        page.key_edit = page.play_key = page.key_state = page.guardian_label = Mock()
        key = "d1t_ABCDEFGHJKMNPQRSTVWXYZ0123456789"
        edit = app.QLineEdit()

        def save(text):
            edit.text = lambda: text
            page.save_key(edit)
            return (app.read_account_cache() or {}).get("name")

        save(key)
        app.write_account_cache({"name": "Ada_1", "account": "a0123456789ab"})
        self.assertEqual(save(key), "Ada_1")            # the same key again
        self.assertIsNone(save(key[:-1] + "8"))
        self.assertEqual(app.scrub("Ada_1 joined"), "(hidden) joined")

    def test_reopen_refreshes_f10_choices_and_save_only_writes_edits(self):
        self.app.write_ini({"fps": "60", "stats": "0", "key.1": "12 0"})
        self.page.go(2)
        self.assertEqual(self.page.nf["fps"].value(), "60")
        self.page.go(0)
        self.app.write_ini({"fps": "120", "stats": "2"})
        self.page.go(2)
        self.assertEqual(self.page.nf["fps"].value(), "120")
        self.assertEqual(self.page.nf["stats"].value(), "2")

        # F10 changes the rate again while the launcher page is still open.
        self.app.write_ini({"fps": "144", "teleport_distance": "12.000"})
        self.page.nf["stats"].set_value("1")
        self.page.save_settings()
        self.assertEqual(self.app.read_ini(), {
            "fps": "144", "stats": "1", "key.1": "12 0", "teleport_distance": "12.000",
        })

    def test_f10_window_mode_overrides_legacy_choice_and_default_clears_both(self):
        self.app.write_native({"D1N_FULLSCREEN": "1"})
        self.page.go(2)
        self.assertEqual(self.page.nf["fullscreen"].value(), "1")
        self.app.write_ini({"fullscreen": "0"})
        self.page.go(2)
        self.assertEqual(self.page.nf["fullscreen"].value(), "0")
        self.page.nf["fullscreen"].set_value("")
        self.page.save_settings()
        self.assertNotIn("fullscreen", self.app.read_ini())
        self.assertNotIn("D1N_FULLSCREEN", self.app.read_native())

    def test_hosted_guardian_reset_responses_and_relay_lookup(self):
        app = self.app
        ok, err = app.reset_text("ours", 200, b'{"result":"ok"}')
        self.assertIn("Our servers", ok)
        self.assertEqual(err, "")
        ok, err = app.reset_text("test", 409, b'{"result":"session_open"}')
        self.assertEqual(ok, "")
        self.assertIn("the Test server", err)
        ok, err = app.reset_text("ours", 429, b'{"result":"already_reset","retry":7200}')
        self.assertEqual(ok, "")
        self.assertIn("2 hours", err)
        ok, err = app.reset_text("ours", 404, b"")
        self.assertEqual(ok, "")
        self.assertEqual(err, app.RESET_OLD_SERVER)
        self.assertIn("Our servers", app.hosted_start_over_ask("ours"))

        (app.CONF_DIR / "launcher.env").write_text(
            "D1_RELAY_URL=wss://relay.example/relay/v1\nD1_TEST_RELAY_URL=wss://test.example/relay/v1\n",
            encoding="utf-8",
        )
        self.assertEqual(app.read_test_relay(), "wss://test.example/relay/v1")
        self.assertEqual(app.reset_relay_url("ours", "d1t_key", ""), ("wss://relay.example/relay/v1", ""))
        self.assertEqual(app.reset_relay_url("test", "d1t_key", ""), ("wss://test.example/relay/v1", ""))
