# SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Windows launcher's React UI on Linux and macOS (linux/d1-launcher.py, linux/d1_ui_bridge.py), offline.

The bridge contract is tools/launcher/ui/src/bridge/messages.ts: this reads it, so a new ClientAction or a changed message shape
that the Python host does not follow fails here. PyQt6 is not needed (the launcher module is loaded with stand-in Qt classes);
nothing opens a window, a socket to the network or a game.
"""
import json
import os
import re
import sys
import tempfile
import unittest
import urllib.request
from pathlib import Path
from unittest.mock import MagicMock, patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(ROOT / "linux"))
from test_launcher_live_updates import load  # noqa: E402
import d1_ui_bridge as B  # noqa: E402

TS = (ROOT / "tools" / "launcher" / "ui" / "src" / "bridge" / "messages.ts").read_text(encoding="utf-8")
L = load()


def ts_union(name):
    body = re.search(rf"export type {name} =\n((?:  \|.*\n)+)", TS).group(1)
    return re.findall(r'\{ type: "([^"]+)"', body)


def ts_fields(name):
    body = re.search(rf"export interface {name} \{{(.*?)\n\}}", TS, re.S).group(1)
    return set(re.findall(r"^\s*(\w+)\??:", body, re.M))


class Contract(unittest.TestCase):
    def test_every_client_action_has_a_handler_on_the_launcher(self):
        actions = ts_union("ClientAction")
        self.assertGreaterEqual(len(actions), 8)
        self.assertEqual(set(actions), set(B.HANDLERS), "messages.ts and d1_ui_bridge.HANDLERS differ")
        for kind, method in B.HANDLERS.items():
            self.assertTrue(callable(getattr(L.Launcher, method, None)), f"{kind}: Launcher.{method} is missing")

    def test_host_messages_have_the_fields_messages_ts_declares(self):
        self.assertEqual(set(ts_union("HostMessage")), {"init", "state/update", "state/info", "state/display", "state/controls", "state/game", "state/servers", "state/friends"})
        got = {
            "InitState": json.loads(B.init_message("1.2.3", "Tester release 1.2.3", True, "hosted"))["payload"],
            "UpdateState": json.loads(B.update_message("updating", "download", 5, 10, "1.2.4"))["payload"],
            "InfoState": json.loads(B.info_message("a", "b", "c", "d", True, 1, "Setup", "Setup needed", "Find the game", "hint", "why", [1]))["payload"],
        }
        for name, payload in got.items():
            self.assertEqual(set(payload), ts_fields(name), name)
        display = json.loads(B.display_message({}))["payload"]
        self.assertEqual(set(display), ts_fields("DisplaySettings") | {"unsupported", "saved", "error"})
        self.assertEqual(set(B.display_from_env({})), ts_fields("DisplaySettings"))
        controls = json.loads(B.controls_message({}))["payload"]
        self.assertEqual(set(controls), ts_fields("ControlsSettings") | {"saved", "error"})
        self.assertEqual(set(B.controls_from_env({})), ts_fields("ControlsSettings"))
        self.assertEqual(set(json.loads(B.servers_message("hosted", "", True))["payload"]), ts_fields("ServersState"))
        game = json.loads(B.game_message({}, True, False, mac=True))["payload"]
        self.assertEqual(set(game), ts_fields("GameSettings") | {"unsupported", "saved", "error"})
        self.assertEqual(set(B.GAME_KEYS), ts_fields("GameSettings"))
        self.assertEqual(game["unsupported"], re.findall(r'"(\w+)"', re.search(r"GAME_UNSUPPORTED = \[(.*?)\]", TS).group(1)))
        known = set(re.findall(r'"(\w+)"', re.search(r"DISPLAY_UNSUPPORTED = \[(.*?)\]", TS).group(1)))
        for names in B.DISPLAY_UNSUPPORTED.values():
            self.assertLessEqual(set(names), known)
        friends = json.loads(B.friends_message(200, b'{"friends":[],"incoming":[],"outgoing":[]}'))["payload"]
        self.assertEqual(set(friends), ts_fields("FriendsUpdate"))

    def test_the_ts_enums_are_the_ones_the_host_accepts(self):
        for ts, py in (("PlayMode", B.MODES), ("TestSession", B.SESSIONS), ("FriendsOp", B.FRIEND_OPS)):
            self.assertEqual(set(re.findall(r'"([^"]+)"', re.search(rf"export type {ts} = (.*);", TS).group(1))), set(py), ts)
        self.assertEqual(set(re.findall(r'"([^"]+)"', re.search(r'target: ("discord".*?)\}', TS).group(1))), set(B.EXTERNAL))


class Actions(unittest.TestCase):
    def ok(self, **a):
        act, why = B.parse_action(json.dumps(a))
        self.assertEqual(why, "")
        return act

    def bad(self, **a):
        act, why = B.parse_action(json.dumps(a))
        self.assertIsNone(act)
        return why

    def test_play(self):
        self.assertEqual(self.ok(type="home/play", payload={"mode": "ours"})["mode"], "ours")
        self.assertEqual(self.ok(type="home/play", payload={"mode": "test", "session": "mission1", "activity": 12})["activity"], 12)
        self.bad(type="home/play", payload={"mode": "other"})
        self.bad(type="home/play", payload={"mode": "test", "session": "orbit", "activity": 3})
        self.bad(type="home/play", payload={"mode": "test", "session": "mission1", "activity": 70000})
        self.bad(type="home/play", payload={"mode": "test", "session": "nope"})

    def test_tools_friends_external_and_the_rest(self):
        self.ok(type="tools/teleport", payload={"enabled": False})
        self.bad(type="tools/teleport", payload={"enabled": "yes"})
        self.ok(type="friends/action", payload={"op": "refresh"})
        self.ok(type="friends/action", payload={"op": "request", "name": "Emerald_9"})
        self.bad(type="friends/action", payload={"op": "request", "name": "x"})
        self.bad(type="friends/action", payload={"op": "request"})
        self.bad(type="friends/action", payload={"op": "block", "name": "Emerald_9"})
        self.ok(type="open/external", payload={"target": "logs-folder"})
        self.bad(type="open/external", payload={"target": "https://example.invalid"})
        for t in ("ui/ready", "update/retry", "window/close", "tools/open-items"):
            self.ok(type=t)
        self.assertIn("unknown action", self.bad(type="evil/run"))
        self.assertIsNone(B.parse_action("not json")[0])


class Messages(unittest.TestCase):
    def test_secrets_never_reach_the_page(self):
        self.assertEqual(B.sanitize("connect to wss://relay.example/x"), "[redacted]")
        self.assertEqual(B.sanitize("key d1t_ABCDEF"), "[redacted]")
        self.assertEqual(json.loads(B.update_message("failed", failure="wss://r.example"))["payload"]["failure"], "[redacted]")

    def test_update_wording_and_progress(self):
        p = json.loads(B.update_message("updating", "download", 50, 200, "0.2.0"))["payload"]
        self.assertEqual((p["progressPct"], p["title"]), (25, "Updating to 0.2.0..."))
        self.assertIn("50 B of 200 B", p["detail"])
        self.assertEqual(json.loads(B.update_message("restarting", "restart"))["payload"]["progressPct"], 100)
        self.assertEqual(json.loads(B.update_message("failed", failure=""))["payload"]["detail"], "The update could not finish. Try again or close Destiny.")

    def test_info_texts(self):
        self.assertEqual(B.players_text('{"online": 1}'), "1 player online")
        self.assertEqual(B.players_text('{"online": 7}'), "7 players online")
        self.assertEqual(B.players_text('{"online": -1}'), "")
        self.assertEqual(B.players_text("x"), "")
        self.assertEqual(B.rotation_text('{"items":[{"kind":"Strike","name":"A"},{"name":"B"}]}'), "Strike: A; B")
        self.assertEqual(B.rotation_text('{"week_start":"2026-12-15T00:00","items":[]}'), "Rotation not published yet (week of 2026-12-15)")
        self.assertEqual(B.site_api_url("https://example.invalid/a/b?c", "/api/x", lambda u: True), "https://example.invalid/api/x")
        self.assertEqual(B.site_api_url("https://example.invalid/a", "/api/x", lambda u: False), "")

    def test_friends_answers(self):
        body = json.dumps({"friends": [{"name": "Emerald_9", "online": True}, {"name": "x", "online": True}], "incoming": ["Bob_12", "no way"], "outgoing": []})
        p = json.loads(B.friends_message(200, body.encode()))["payload"]
        self.assertEqual((p["friends"], p["incoming"], p["outgoing"], p["error"]), ([{"name": "Emerald_9", "online": True}], ["Bob_12"], [], ""))
        self.assertEqual(set(json.loads(B.friends_message(0, b""))["payload"]), {"error"})
        self.assertIn("no connection", json.loads(B.friends_message(0, b""))["payload"]["error"])
        self.assertEqual(json.loads(B.friends_message(404, b'{"error":"No such Guardian"}'))["payload"]["error"], "No such Guardian")
        self.assertIn("status 500", json.loads(B.friends_message(500, b"{}"))["payload"]["error"])
        self.assertIn("not understand", json.loads(B.friends_message(200, b'{"friends":1}'))["payload"]["error"])


class Host(unittest.TestCase):
    """Each ClientAction handler of the launcher, on a stand-in window."""

    def fake(self, **kw):
        w = MagicMock()
        w.proc, w.ui_update, w.web, w.ui_up = None, None, object(), True
        w.__dict__.update(kw)
        return w

    def test_ui_ready_sends_init_then_the_info(self):
        w = self.fake()
        w.rb_local.isChecked.return_value = True
        w.release_text.return_value = "Tester release 1.2.3"
        w.ui_info_message.return_value = "INFO"
        with patch.object(L, "installed_version", return_value=(1, 2, 3)):
            L.Launcher.ui_ready(w, {})
        init = json.loads(w.ui_send.call_args_list[0].args[0])
        self.assertEqual((init["type"], init["payload"]["serversMode"], init["payload"]["version"]), ("init", "local", "1.2.3"))
        w.ui_push.assert_called_once()

    def test_play_ours_this_pc_and_test(self):
        for mode, local in (("ours", False), ("this-pc", True)):
            w = self.fake()
            w.session.count.return_value = 0
            L.Launcher.ui_home_play(w, {"type": "home/play", "mode": mode})
            (w.rb_local if local else w.rb_hosted).setChecked.assert_called_once_with(True)
            w.on_play.assert_called_once()
        w = self.fake()
        w.session.count.return_value = 0
        with patch.object(L, "read_test_relay", return_value="wss://test.example/r"):
            L.Launcher.ui_home_play(w, {"type": "home/play", "mode": "test", "session": "mission1", "activity": 9})
        self.assertEqual(w.test_relay, "wss://test.example/r")
        w.play_activity.assert_called_once_with(9)
        w.on_play.assert_not_called()

    def test_play_together_is_the_hosted_test_servers_only(self):
        ask = lambda mode, **more: B.parse_action(json.dumps({"type": "home/play", "payload": {"mode": mode, "session": "test-together", **more}}))
        self.assertEqual(ask("test")[1], "")
        self.assertEqual(ask("test-this-pc")[1], "unknown session")
        self.assertNotEqual(ask("test", activity=9)[1], "")
        w = self.fake()
        w.session.count.return_value = 0
        with patch.object(L, "read_test_relay", return_value=""):
            L.Launcher.ui_home_play(w, {"type": "home/play", "mode": "test", "session": "test-together"})
        w.rb_hosted.setChecked.assert_called_once_with(True)
        w.on_play.assert_called_once_with(shared="test-together")
        self.assertEqual(L.play_session("test-together", True, True), "test-together")   # the test server keeps it

    def test_test_this_pc_is_local_with_its_own_guardian_and_the_play_modes_are_not(self):
        w = self.fake()
        w.session.count.return_value = 0
        L.Launcher.ui_home_play(w, {"type": "home/play", "mode": "test-this-pc", "session": "tower"})
        w.rb_local.setChecked.assert_called_once_with(True)
        w.set_ui_mode.assert_called_once_with("test-this-pc")
        self.assertEqual(B.parse_action(json.dumps({"type": "home/play", "payload": {"mode": "test-this-pc", "session": "tower"}}))[1], "")
        for mode, suffix in (("test-this-pc", "-test"), ("ours", None), ("this-pc", None), ("test", None)):
            w = self.fake()
            L.Launcher.set_ui_mode(w, mode)
            self.assertEqual(os.environ.get("D1_STORE_SUFFIX"), suffix)
        os.environ.pop("D1_STORE_SUFFIX", None)

    def test_test_only_actions_are_refused_in_the_play_modes_and_allowed_in_the_test_modes(self):
        for mode, allowed in (("ours", False), ("this-pc", False), ("test", True), ("test-this-pc", True), (None, True)):
            w = self.fake(f={})
            w.ui_mode = mode
            w.test_allowed = lambda w=w: L.Launcher.test_allowed(w)
            with patch.object(L, "write_env") as we:
                L.Launcher.ui_tools_teleport(w, {"enabled": True})
                L.Launcher.ui_tools_open_items(w, {})
            self.assertEqual((we.called, w.on_items.called), (allowed, allowed), mode)
        w = self.fake()
        w.ui_mode, w.test_actions = "ours", [MagicMock()]
        L.Launcher.set_ui_mode(w, "this-pc")
        w.test_actions[0].setVisible.assert_called_with(False)
        L.Launcher.set_ui_mode(w, "test")
        w.test_actions[0].setVisible.assert_called_with(True)
        # a session or an activity in a Play mode is dropped: it plays Orbit
        w = self.fake()
        w.session.count.return_value = 0
        L.Launcher.ui_home_play(w, {"type": "home/play", "mode": "ours", "session": "mission1", "activity": 9})
        w.play_activity.assert_not_called()

    def test_a_numbered_activity_on_test_this_pc_is_refused_with_the_windows_message(self):
        w = self.fake()
        w.activities = []
        w.session.count.return_value = 0
        with patch.object(L, "QMessageBox") as box:
            L.Launcher.ui_home_play(w, {"type": "home/play", "mode": "test-this-pc", "session": "mission1", "activity": 9})
        self.assertIn("This PC cannot start them", box.information.call_args.args[2])
        w.on_play.assert_not_called()
        w.play_activity.assert_not_called()

    def test_an_activity_pick_starts_on_the_test_server_before_any_play_too(self):
        for mode in (None, "test"):
            w = self.fake(proc=None, activities=[(9,)])
            w.ui_mode = mode
            w.blockers.return_value = []
            w.set_ui_mode = lambda m, w=w: setattr(w, "ui_mode", m)
            with patch.object(L, "read_test_relay", return_value="wss://test.example/r"), patch.object(L, "read_key", return_value=""):
                L.Launcher.play_activity(w, 9)
            self.assertEqual((w.ui_mode, w.test_relay, w.activity), ("test", "wss://test.example/r", 9), mode)
            w.start_play.assert_called_once_with(True, "mission1")
            self.assertEqual(L.play_session("mission1", True, w.ui_mode in B.TEST_MODES), "mission1")   # so the activity is kept

    def test_a_server_full_retry_goes_to_the_same_server(self):
        w = self.fake(stopping=False, full_retries=1, queue=[], play_relay="wss://test.example/r", test_relay="")
        L.Launcher.retry_play(w, ("Play: project's servers, mission1", []))
        self.assertEqual(w.test_relay, "wss://test.example/r")
        w.enqueue.assert_called_once()

    def test_on_macos_the_network_step_is_planned_while_the_players_addresses_are_missing(self):
        every = "".join(f"\tinet 127.78.0.{n} netmask 0xffffffff\n" for n in range(1, 13))
        for listed, want in (("\tinet 127.0.0.1 netmask 0xff000000\n", "todo"), (every, "na")):
            w = self.fake()
            w.rb_hosted.isChecked.return_value = True
            with patch.object(L, "MAC", True), patch.object(L, "emu_contained", return_value=(True, True)), \
                    patch.object(L.subprocess, "run", return_value=MagicMock(stdout=listed)), patch.object(L, "read_env", return_value={}), \
                    patch.object(L, "missing_tools", return_value=[]), patch.object(L, "servers_built", return_value=True), \
                    patch.object(L, "prepared", return_value=True), patch.object(L, "config_done", return_value=True), \
                    patch.object(L, "key_saved", return_value=True):
                self.assertEqual(L.Launcher.step_state(w)["network"][0], want)

    def test_play_is_ignored_while_something_runs(self):
        w = self.fake(proc=object())
        L.Launcher.ui_home_play(w, {"type": "home/play", "mode": "ours"})
        w.on_play.assert_not_called()

    def test_the_payload_cannot_overwrite_the_validated_type_and_an_unknown_type_is_a_no_op(self):
        act, why = B.parse_action(json.dumps({"type": "window/close", "payload": {"type": "tools/open-items"}}))
        self.assertEqual((act["type"], why), ("window/close", ""))
        w = self.fake()
        with patch.object(B, "parse_action", return_value=({"type": "nope"}, "")):
            L.Launcher.ui_receive(w, "{}")
        w.say.assert_called_once()

    def test_the_bridge_only_runs_on_our_own_loopback_origin(self):
        self.assertIn('location.origin !== "__ORIGIN__"', B.SHIM)

    def test_home_open_takes_exactly_the_six_targets_and_activities_is_test_only(self):
        for good in B.HOME_TARGETS:
            self.assertEqual(B.parse_action(json.dumps({"type": "home/open", "payload": {"target": good}}))[1], "", good)
        self.assertEqual(len(B.HOME_TARGETS), 6)
        for bad in ("discord", "updates", "", None, 5, "Settings"):
            self.assertIsNone(B.parse_action(json.dumps({"type": "home/open", "payload": {"target": bad}}))[0], bad)
        self.assertIsNone(B.parse_action('{"type": "home/open"}')[0])
        for mode, called in (("ours", False), ("this-pc", False), ("test", True), (None, True)):
            w = self.fake(ui_mode=mode)
            w.test_allowed = lambda w=w: L.Launcher.test_allowed(w)
            L.Launcher.ui_home_open(w, {"target": "activities"})
            self.assertEqual(w.open_activities.called, called, mode)
        w = self.fake(ui_mode="ours")
        w.test_allowed = lambda w=w: L.Launcher.test_allowed(w)
        L.Launcher.ui_home_open(w, {"target": "report-save"})
        L.Launcher.ui_home_open(w, {"target": "setup"})
        self.assertTrue(w.copy_report.called)
        w.go.assert_called_once_with(1)

    def test_the_language_is_the_launcher_knob_and_only_shipped_ids_are_accepted(self):
        for good in (0, 1, 2, 3, 4, 5, 17):
            self.assertEqual(B.parse_action(json.dumps({"type": "settings/set-language", "payload": {"id": good}}))[1], "", good)
        for bad in (6, -1, "5", True, None):
            self.assertIsNone(B.parse_action(json.dumps({"type": "settings/set-language", "payload": {"id": bad}}))[0], bad)
        w = self.fake()
        with patch.object(L, "write_env") as we:
            L.Launcher.ui_set_language(w, {"id": 5})
        we.assert_called_once_with({"D1_LAUNCHER_LANGUAGE": "5"})
        self.assertEqual(json.loads(B.info_message(language=5))["payload"]["language"], 5)
        self.assertEqual(json.loads(B.info_message(language=99))["payload"]["language"], 1)

    def saving(self):
        w = self.fake()
        w.save_page = lambda upd: L.Launcher.save_page(w, upd)
        return w

    KEY = "d1t_ABCDEFGHJKMNPQRSTVWXYZ0123456789"

    def servers_window(self, account=None, key=KEY):
        w = self.fake(queue=[])
        w.rb_local.isChecked.return_value = False
        w.ui_get_servers = lambda *a, **kw: L.Launcher.ui_get_servers(w, *a, **kw)
        for p in (patch.object(L, "read_account_cache", return_value=account), patch.object(L, "read_key", return_value=key)):
            p.start()
            self.addCleanup(p.stop)
        return w

    def shown(self, w):
        return json.loads(w.ui_send.call_args.args[0])["payload"]

    def test_the_servers_choice_is_kept_and_waits_for_the_game(self):
        for bad in ("test", None, 1):
            self.assertIsNone(B.parse_action(json.dumps({"type": "settings/set-servers", "payload": {"servers": bad}}))[0], bad)
        w = self.servers_window()
        L.Launcher.ui_set_servers(w, {"servers": "local"})
        w.rb_local.setChecked.assert_called_once_with(True)
        w.qs.setValue.assert_called_once_with("servers", "local")
        self.assertEqual(self.shown(w)["notice"], "Saved.")
        w = self.servers_window()
        w.proc = object()
        L.Launcher.ui_set_servers(w, {"servers": "local"})
        w.rb_local.setChecked.assert_not_called()
        self.assertEqual(self.shown(w)["error"], "Stop the game first.")

    def test_the_guardian_name_is_changed_with_the_saved_key_which_stays_on_the_host(self):
        for bad in ("ab", "Ada Two", self.KEY, 5, None):
            self.assertIsNone(B.parse_action(json.dumps({"type": "settings/rename-guardian", "payload": {"name": bad}}))[0], bad)
        ada = {"name": "Ada_1", "account": "a0123456789ab"}
        for ans, field, text in (
                ({"result": "ok", "account": {**ada, "name": "Bob"}}, "notice", "Name changed."),
                ({"result": "rejected", "message": "That name is taken."}, "error", "That name is taken."),
                ({"result": "rejected", "message": "no " + self.KEY}, "error", "[redacted]"),
                ({"result": "key_refused"}, "error", "The servers did not accept your tester key. Save the right one under Tester key."),
                ({"result": "too_many", "retry": 2, "status": 429}, "error", "You have asked too many times in a row. Try again in 2 minutes."),
                (None, "error", "Can't reach d1reimagined.com. Check your internet connection and try again.")):
            w = self.servers_window(ada)
            w.ui_call = lambda fn, args, then, a=ans: (self.assertEqual((fn, args), (L.account_request, ("PUT", self.KEY, "Bob"))), then(a))
            L.Launcher.ui_rename_guardian(w, {"name": "Bob"})
            self.assertEqual(self.shown(w)[field], text)
            self.assertEqual(w.set_account.called, bool(ans) and ans["result"] == "ok")
            for call in w.ui_send.call_args_list + w.say.call_args_list:              # neither the page nor the log ever gets the key
                self.assertNotIn("d1t_", str(call))
            self.assertNotIn("Bob", str(w.say.call_args_list))                       # nor the log the name

    def test_without_a_saved_key_the_name_box_is_off_and_says_why(self):
        w = self.servers_window({"name": "Ada_1", "account": "a0123456789ab"}, key="")
        L.Launcher.ui_get_servers(w)
        self.assertEqual((self.shown(w)["guardian"], self.shown(w)["renameWhy"]), ("Ada_1", L.RENAME_BLOCKED))
        L.Launcher.ui_rename_guardian(w, {"name": "Bob"})
        w.ui_call.assert_not_called()
        self.assertEqual(self.shown(w)["error"], L.RENAME_BLOCKED)
        cpp = (ROOT / "tools" / "launcher" / "src" / "destiny_main.cpp").read_text(encoding="utf-8")
        self.assertIn("app.accountKeyChanges != d1_hosted::keyChanges()", cpp[cpp.index("void accountDone(unsigned gen, bool put) {"):cpp.index("// The GET before a hosted Play.")])
        for words in (L.RENAME_BLOCKED, "The servers did not accept your tester key. Save the right one under Tester key."):          # the same words on Windows
            self.assertIn(f'"{words}"', cpp)
        self.assertEqual([f for f in ts_fields("ServersState") if "key" in f.lower() or "mask" in f.lower()], ["keySaved"])       # yes or no, nothing of the key

    def test_a_new_key_goes_to_the_key_file_and_nowhere_else(self):
        for bad in ({}, {"key": 5}, {"key": None}):
            act, why = B.parse_action(json.dumps({"type": "settings/save-key", "payload": bad}))
            self.assertEqual((act, why), (None, "settings/save-key requires payload.key"))
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / "conf" / "tester-key.txt"
            with patch.object(L, "CONF_DIR", file.parent), patch.object(L, "KEYFILE", file), patch.object(L, "ACCOUNT_FILE", file.with_name("none")):
                other = self.KEY[:-1] + "8"
                for pasted, kept in ((f"`{self.KEY.lower()}`\n", self.KEY), (f"\u201c{other}\u201d", other), (other[:-1], other), ("", other)):
                    w = self.fake(queue=[])
                    w.rb_local.isChecked.return_value = False
                    w.ui_get_servers = lambda *a, w=w, **kw: L.Launcher.ui_get_servers(w, *a, **kw)
                    act, why = B.parse_action(json.dumps({"type": "settings/save-key", "payload": {"key": pasted}}))
                    self.assertEqual(why, "")
                    with patch.object(L, "read_account_cache", return_value=None):
                        L.Launcher.ui_save_key(w, act)
                    self.assertEqual(file.read_text(), kept + "\n")                     # a refused one leaves the old key
                    if os.name == "posix":
                        self.assertEqual(file.stat().st_mode & 0o777, 0o600)
                    self.assertEqual([p.name for p in file.parent.iterdir()], [file.name])
                    ok = L.key_problem(pasted) == ""
                    self.assertEqual((self.shown(w)["keySaved"], self.shown(w)["notice"], self.shown(w)["error"], w.key_changed.called),
                                     (True, "Your key is saved." if ok else "", L.key_problem(pasted), ok))
                    for call in w.ui_send.call_args_list + w.say.call_args_list:
                        self.assertNotIn(self.KEY[4:30], str(call).upper())
                with patch.object(L.os, "replace", side_effect=OSError(28, "full")):
                    self.assertEqual(L.store_key(self.KEY), "Destiny could not keep your key on this PC.")
                self.assertEqual((file.read_text(), [p.name for p in file.parent.iterdir()]), (other + "\n", [file.name]))

    def test_another_key_forgets_the_account_and_drops_an_answer_that_is_on_its_way(self):
        other = self.KEY[:-1] + "8"
        ada, bob = ({"name": n, "account": "a0123456789ab"} for n in ("Ada_1", "Bob_2"))
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            for name, value in (("CONF_DIR", d), ("KEYFILE", d / "tester-key.txt"), ("ACCOUNT_FILE", d / "account.json"), ("ACCOUNT_BEFORE", d / "account-before.json")):
                p = patch.object(L, name, value)
                p.start()
                self.addCleanup(p.stop)
            self.assertEqual(L.store_key(self.KEY), "")
            L.write_account_cache(ada)
            self.assertEqual(L.store_key(self.KEY.lower()), "")                    # the same key again: the name stays
            self.assertEqual(L.read_account_cache()["name"], "Ada_1")
            w = self.fake(queue=[])
            w.rb_local.isChecked.return_value = False
            w.ui_get_servers = lambda *a, **kw: L.Launcher.ui_get_servers(w, *a, **kw)
            w.set_account = lambda acct: L.write_account_cache(acct)
            answers = []
            w.ui_call = lambda fn, args, then: answers.append(then)
            L.Launcher.ui_rename_guardian(w, {"name": "Bob_2"})                    # asked with the first key
            L.Launcher.ui_save_key(w, {"key": other})
            self.assertEqual((self.shown(w)["guardian"], self.shown(w)["notice"]), ("", "Your key is saved."))
            sent = w.ui_send.call_count
            answers[0]({"result": "ok", "account": bob})
            self.assertEqual((w.ui_send.call_count, L.read_account_cache()), (sent, None))
            self.assertEqual(L.scrub("Ada_1 joined"), "(hidden) joined")           # earlier logs still hold the name
            L.Launcher.ui_rename_guardian(w, {"name": "Bob_2"})                    # asked with the key that is saved
            answers[1]({"result": "ok", "account": bob})
            self.assertEqual((self.shown(w)["guardian"], self.shown(w)["notice"]), ("Bob_2", "Name changed."))
            self.assertEqual(L.scrub("Ada_1 and Bob_2"), "(hidden) and (hidden)")
            # the account asked for by a Play is dropped in the same way
            with patch.object(L, "AccountThread") as thread:
                for key, goes_on in ((other, True), (self.KEY, False)):
                    L.Launcher.check_account(w, "orbit")
                    self.assertEqual(L.store_key(key), "")
                    w.on_account.reset_mock()
                    thread.return_value.done.connect.call_args.args[0]({"result": "ok", "account": bob})
                    self.assertEqual(w.on_account.called, goes_on)

    def test_what_is_wrong_with_a_key_is_said_in_the_same_words_on_windows(self):
        cpp = (ROOT / "tools" / "launcher" / "src" / "hosted.cpp").read_text(encoding="utf-8")
        words = cpp[cpp.index("std::string keyProblemText("):]
        words = re.findall(r'KeyProblem::(\w+): return "([^"]+)"', words[:words.index("\n}")])
        body = self.KEY[4:]
        cases = {"Empty": " `` ", "WrongStart": "hello", "TooShort": "d1t", "TooLong": self.KEY + "0", "BadCharacter": "d1t_U" + body[1:]}
        self.assertEqual({k: L.key_problem(v) for k, v in cases.items()}, dict(words))
        self.assertEqual(L.key_problem(self.KEY.lower()), "")

    def test_automatic_play_is_orbit_and_only_a_missing_name_stops_a_play_the_servers_cannot_check(self):
        w = self.fake(ui_mode="this-pc")
        w.rb_hosted.isChecked.return_value = False
        w.session.currentData.return_value = "auto"
        w.blockers.return_value = []
        L.Launcher.on_play(w)
        w.start_play.assert_called_once_with(False, "orbit")
        ans = {"result": "unreachable", "status": 0}
        for saved, starts in (({"name": "Ada_1", "account": "a0123456789ab"}, True), (None, False)):
            w = self.fake()
            with patch.object(L, "read_account_cache", return_value=saved), patch.object(L, "QMessageBox") as box:
                L.Launcher.on_account(w, ans, "orbit")
            self.assertEqual((w.start_play.called, box.called), (starts, not starts))

    def test_start_over_sets_this_pcs_guardian_aside_after_the_page_asked(self):
        for bad in ({}, {"confirmed": False}, {"confirmed": 1}, {"confirmed": "true"}):
            self.assertIsNone(B.parse_action(json.dumps({"type": "settings/start-over", "payload": bad}))[0], bad)
        act, why = B.parse_action(json.dumps({"type": "settings/start-over", "payload": {"confirmed": True}}))
        self.assertEqual(why, "")
        with tempfile.TemporaryDirectory() as tmp, patch.object(L.Path, "home", return_value=Path(tmp)):
            store = Path(tmp) / ".d1reimagined" / "player-store"
            other = Path(tmp) / ".d1reimagined" / "player-store-test"          # the Test server's own on This PC stays
            for d in (store, other):
                d.mkdir(parents=True)
                (d / "account-1.json").write_text("{}")
            for running, moved in ((True, False), (False, True)):
                w = self.servers_window()
                w.items_proc = None
                with patch.object(L, "local_session_running", return_value=running), patch.object(L, "local_store_dir", return_value=store) as where:
                    L.Launcher.ui_start_over(w, act)
                self.assertEqual(store.exists(), not moved)
                self.assertEqual(bool(self.shown(w)["error"]), not moved)
            where.assert_called_once_with(w.script, "orbit")
            (aside,) = store.parent.glob("player-store.*")
            self.assertTrue((aside / "account-1.json").is_file() and (other / "account-1.json").is_file())
            self.assertEqual(self.shown(w)["notice"], f"Done. Your Guardian is kept in ~/.d1reimagined/{aside.name}. The next Play on This PC opens character creation.")
            self.assertNotIn(tmp, str(w.say.call_args_list))

    def test_start_over_asks_the_same_question_everywhere(self):
        words = " ".join(L.START_OVER_ASK.split())
        for path in ("tools/launcher/src/destiny_main.cpp", "tools/launcher/ui/src/screens/ServersScreen.tsx"):
            self.assertIn(words, " ".join((ROOT / path).read_text(encoding="utf-8").split()), path)

    GAME = {"discord": True, "native": True, "towerNpcs": False, "startItems": True}

    def test_game_values_survive_the_settings_file_and_leave_the_other_lines(self):
        for key in B.GAME_KEYS:
            for bad in (1, "1", None):
                self.assertIsNone(B.parse_action(json.dumps({"type": "settings/save-game", "payload": {**self.GAME, key: bad}}))[0], (key, bad))
        with tempfile.TemporaryDirectory() as tmp:
            conf = Path(tmp) / "linux.env"
            conf.write_text("D1_LAUNCHER_LANGUAGE=4\nD1_FPS=120\nD1_DISCORD=0\n", encoding="utf-8")
            w = self.saving()
            w.ui_get_game = lambda *a, **kw: L.Launcher.ui_get_game(w, *a, **kw)
            with patch.object(L, "CONF", conf), patch.object(L, "CONF_DIR", Path(tmp)), patch.object(L, "REL", None):
                w.ui_get_game({})
                for want in (self.GAME, {k: not v for k, v in self.GAME.items()}):
                    act, why = B.parse_action(json.dumps({"type": "settings/save-game", "payload": want}))
                    self.assertEqual(why, "")
                    L.Launcher.ui_save_game(w, act)
                    p = json.loads(w.ui_send.call_args.args[0])["payload"]
                    self.assertEqual({k: p[k] for k in B.GAME_KEYS}, want)
                    self.assertEqual((p["saved"], p["error"]), (True, ""))
            first = json.loads(w.ui_send.call_args_list[0].args[0])["payload"]
            self.assertEqual((first["discord"], first["native"], first["towerNpcs"], first["startItems"]), (False, False, True, False))      # an older D1_DISCORD=0 is off
            self.assertEqual(conf.read_text(encoding="utf-8").splitlines()[:2], ["D1_LAUNCHER_LANGUAGE=4", "D1_FPS=120"])
            w.refresh_all.assert_called()                   # without the emulator needs the Network step

    def test_macos_leaves_out_the_switches_its_script_does_not_read(self):
        mac = (ROOT / "macos" / "d1-mac.sh").read_text(encoding="utf-8")
        gone = json.loads(B.game_message({}, True, L.native_folder({}) is not None, mac=True))["payload"]["unsupported"]
        for what, name in (("native", "D1_LAUNCHER_NATIVE"), ("towerNpcs", "D1_LAUNCHER_TOWER_NPCS")):
            self.assertEqual(what in gone, name not in mac, what)
        self.assertEqual(json.loads(B.game_message({}, True, True))["payload"]["unsupported"], [])

    def test_the_item_manager_starts_by_itself_only_with_a_test_server_play_on_this_pc(self):
        for mode, setting, running, want in (("test-this-pc", "1", False, True), ("test-this-pc", "", False, False), ("test-this-pc", "1", True, False),
                                             ("test", "1", False, False), ("ours", "1", False, False), ("this-pc", "1", False, False)):
            w = self.fake()
            w.session.count.return_value = 0
            w.items_running.return_value = running
            order = []
            w.set_ui_mode.side_effect = lambda m: order.append("mode")          # sets D1_STORE_SUFFIX: the item manager must open the test Guardian
            w.start_items.side_effect = lambda quiet: order.append("items")
            w.on_play.side_effect = lambda **kw: order.append("play")
            with patch.object(L, "read_env", return_value={"D1_LAUNCHER_START_ITEMS": setting}), patch.object(L, "read_test_relay", return_value=""):
                L.Launcher.ui_home_play(w, {"type": "home/play", "mode": mode, "session": "orbit"})
            self.assertEqual(order, ["mode", "items", "play"] if want else ["mode", "play"], (mode, setting, running))

    CONTROLS = {"pcLayout": True, "kbmPrompts": True, "invertY": True, "lookSens": "1.5", "adsSens": "0.6"}

    def test_controls_actions_are_checked_like_the_windows_host_checks_them(self):
        def why(**kw):
            return B.parse_action(json.dumps({"type": "settings/save-controls", "payload": {**self.CONTROLS, **kw}}))[1]
        for good in ("1.5", "", ".5", "2.", "100"):
            self.assertEqual(why(lookSens=good), "", good)
        for bad in ("0", "101", "-1", "\n1", "1\n", " 1", "0x1", "1e1", "1.2.3", ".", "0.0000000000001", "\u0661", 1, None):
            self.assertNotEqual(why(lookSens=bad), "", repr(bad))
        self.assertNotEqual(why(pcLayout=1), "")
        self.assertIsNone(B.parse_action(json.dumps({"type": "settings/save-controls"}))[0])

    def test_controls_values_survive_the_settings_file(self):
        for change in ({}, {"pcLayout": False, "kbmPrompts": False}, {"kbmPrompts": False, "invertY": False}, {"lookSens": "", "adsSens": ""}):
            p = {**self.CONTROLS, **change}
            self.assertEqual(B.controls_from_env({k: v for k, v in B.controls_to_env(p).items() if v}), p, change)
        self.assertEqual(B.controls_from_env({}), {"pcLayout": True, "kbmPrompts": False, "invertY": False, "lookSens": "", "adsSens": ""})
        self.assertFalse(B.controls_from_env({"D1_PC_LAYOUT": "0", "D1_KBM_PROMPTS": "1"})["kbmPrompts"])

    def test_saving_controls_keeps_every_other_line(self):
        with tempfile.TemporaryDirectory() as tmp:
            conf = Path(tmp) / "linux.env"
            conf.write_text("D1_LAUNCHER_LANGUAGE=4\nD1_FPS=120\nD1_PC_LAYOUT=0\n", encoding="utf-8")
            w = self.saving()
            with patch.object(L, "CONF", conf), patch.object(L, "CONF_DIR", Path(tmp)), patch.object(L, "REL", None):
                L.Launcher.ui_save_controls(w, {"type": "settings/save-controls", **self.CONTROLS})
            p = json.loads(w.ui_send.call_args.args[0])["payload"]
            self.assertEqual(p, {**self.CONTROLS, "saved": True, "error": ""})
            lines = conf.read_text(encoding="utf-8").splitlines()
            self.assertEqual(lines[:2], ["D1_LAUNCHER_LANGUAGE=4", "D1_FPS=120"])
            self.assertNotIn("D1_PC_LAYOUT=0", lines)
            w.load_settings.assert_called_once()

    def test_the_scripts_hand_every_controls_key_to_the_emulator(self):
        for script in (ROOT / "linux" / "d1-linux.sh", ROOT / "macos" / "d1-mac.sh"):
            text = script.read_text(encoding="utf-8")
            body = text[text.index("apply_emu_env() {"):]
            body = body[:body.index("done")]
            for key in B.controls_to_env(self.CONTROLS):
                self.assertRegex(body, rf"\b{key}\b", script.name)

    DISPLAY = {"width": 2560, "height": 1440, "fullscreen": "borderless", "fps": 120, "guard": 2, "floorFps": 40, "showFps": True, "fps60": True}

    def test_display_actions_are_checked_like_the_windows_host_checks_them(self):
        def why(**kw):
            return B.parse_action(json.dumps({"type": "settings/save-display", "payload": {**self.DISPLAY, **kw}}))[1]
        self.assertEqual(why(), "")
        for good in ({"fps": -2}, {"fps": -1}, {"fps": 0}, {"fps": 1000}, {"fullscreen": ""}, {"guard": 0, "floorFps": 0}):
            self.assertEqual(why(**good), "", good)
        for bad in ({"fps": 5}, {"fps": 1001}, {"fps": 60.5}, {"fps": "60"}, {"fps": None}, {"fps": True}, {"fps": -3}, {"width": 100}, {"height": 5000},
                    {"fullscreen": "window\nD1_X=1"}, {"fullscreen": ["off"]}, {"guard": 3}, {"floorFps": 61}, {"showFps": 1}, {"fps60": None}):
            self.assertNotEqual(why(**bad), "", bad)
        self.assertIsNone(B.parse_action(json.dumps({"type": "settings/save-display"}))[0])

    def test_display_values_survive_the_settings_file(self):
        for change in ({}, {"width": 1920, "height": 1080}, {"fps": -2}, {"fps": -1}, {"fps": 0}, {"guard": 0, "floorFps": 0}, {"showFps": False, "fps60": False}, {"fullscreen": ""}):
            p = {**self.DISPLAY, **change}
            self.assertEqual(B.display_from_env({k: v for k, v in B.display_to_env(p).items() if v}), p, change)
        # what the page cannot show reads as the default, never as an error
        odd = B.display_from_env({"D1_FPS": "screen", "D1_LAUNCHER_WIDTH": "x", "D1_FULLSCREEN": "?", "D1_FPS_FAST_GUARD": "9", "D1_FPS_FLOOR": "5"})
        self.assertEqual(odd, B.display_from_env({}))
        self.assertEqual(B.display_from_env({"D1_FPS": "5"})["fps"], -1)

    def test_saving_display_keeps_every_other_line_and_answers_with_what_was_saved(self):
        with tempfile.TemporaryDirectory() as tmp:
            conf = Path(tmp) / "linux.env"
            conf.write_text("# mine\nD1_LAUNCHER_LANGUAGE=4\nD1_WIDTH=3840\nD1_HEIGHT=2160\nD1_FPS=60\n", encoding="utf-8")
            w = self.saving()
            with patch.object(L, "CONF", conf), patch.object(L, "CONF_DIR", Path(tmp)), patch.object(L, "REL", None):
                L.Launcher.ui_get_display(w, {})
                L.Launcher.ui_save_display(w, {"type": "settings/save-display", **self.DISPLAY})
            before, after = (json.loads(c.args[0])["payload"] for c in w.ui_send.call_args_list)
            self.assertEqual((before["width"], before["fps"], before["saved"]), (3840, 60, False))
            self.assertEqual({k: after[k] for k in self.DISPLAY}, self.DISPLAY)
            self.assertEqual((after["saved"], after["error"]), (True, ""))
            lines = conf.read_text(encoding="utf-8").splitlines()
            self.assertEqual(lines[:2], ["# mine", "D1_LAUNCHER_LANGUAGE=4"])
            self.assertLessEqual({"D1_LAUNCHER_WIDTH=2560", "D1_WIDTH=2560", "D1_LAUNCHER_HEIGHT=1440", "D1_HEIGHT=1440", "D1_FPS60=1"}, set(lines))     # both names
            w.load_settings.assert_called_once()             # the older Settings window must not save the old values back
            w.apply_render_size.assert_called_once()

    def test_a_display_save_that_fails_says_so(self):
        w = self.saving()
        with patch.object(L, "read_env", return_value={}), patch.object(L, "write_env", side_effect=PermissionError(13, "Permission denied")):
            L.Launcher.ui_save_display(w, {"type": "settings/save-display", **self.DISPLAY})
        p = json.loads(w.ui_send.call_args.args[0])["payload"]
        self.assertEqual((p["saved"], p["error"], p["width"]), (False, "The settings file could not be written.", 1920))
        w.apply_render_size.assert_not_called()

    def test_macos_leaves_out_what_its_script_does_not_read(self):
        mac = (ROOT / "macos" / "d1-mac.sh").read_text(encoding="utf-8")
        gone = json.loads(B.display_message({}, mac=True))["payload"]["unsupported"]
        for what, name in (("size", "WIDTH"), ("fps60", "FPS60")):
            self.assertEqual(what in gone, f"D1_LAUNCHER_{name}" not in mac, f"{what}: d1-mac.sh and DISPLAY_UNSUPPORTED differ")

    def test_teleport_is_the_settings_knob(self):
        w = self.fake(f={})
        with patch.object(L, "write_env") as we:
            L.Launcher.ui_tools_teleport(w, {"enabled": True})
        we.assert_called_once_with({"D1_TELEPORT": "1"})
        w.ui_push.assert_called_once()

    def test_items_close_retry_and_external(self):
        w = self.fake()
        L.Launcher.ui_tools_open_items(w, {})
        w.on_items.assert_called_once()
        L.Launcher.ui_window_close(w, {})
        w.close.assert_called_once()
        w = self.fake(ui_update={"info": {"v": 1}, "args": {"phase": "failed"}})
        L.Launcher.ui_update_retry(w, {})
        w.ui_update_start.assert_called_once_with({"v": 1})
        w = self.fake(ui_update={"info": {}, "args": {"phase": "updating"}})
        L.Launcher.ui_update_retry(w, {})
        w.ui_update_start.assert_not_called()
        w = self.fake()
        with patch.object(L, "QDesktopServices") as ds:
            L.Launcher.ui_open_external(w, {"target": "discord"})
            ds.openUrl.assert_not_called()

    def test_friends_without_a_key_is_not_available_and_with_one_calls_the_server(self):
        w = self.fake()
        with patch.object(L, "read_key", return_value=""):
            L.Launcher.ui_friends_action(w, {"op": "refresh"})
        self.assertIn("no connection", json.loads(w.ui_send.call_args.args[0])["payload"]["error"])
        w = self.fake()
        with patch.object(L, "read_key", return_value="KEY"):
            L.Launcher.ui_friends_action(w, {"op": "request", "name": "Emerald_9"})
        self.assertEqual(w.ui_call.call_args.args[:2], (L.friends_call, ("KEY", "request", "Emerald_9")))

    def test_a_message_goes_through_the_dispatch_table(self):
        w = self.fake()
        w.ui_window_close = MagicMock()
        L.Launcher.ui_receive(w, json.dumps({"type": "window/close"}))
        w.ui_window_close.assert_called_once()
        L.Launcher.ui_receive(w, json.dumps({"type": "nope"}))
        w.say.assert_called()


class Platform(unittest.TestCase):
    def test_macos_drives_d1_mac_sh(self):
        with patch.object(sys, "platform", "darwin"):
            m = load()
        self.assertEqual((m.PLAT, m.SCRIPT_NAME, m.CONF.name), ("macos", "d1-mac.sh", "mac.env"))
        self.assertEqual(m.linux_zip_names((1, 2, 3))[0], "ProjectTiger-macos-1.2.3.zip")
        self.assertEqual(L.linux_zip_names((1, 2, 3))[0], f"ProjectTiger-{L.PLAT}-1.2.3.zip")

    def test_the_built_ui_is_served_over_loopback(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "index.html").write_text("<html>ui</html>")
            (Path(tmp) / "assets").mkdir()
            (Path(tmp) / "assets" / "app.js").write_text("x=1")
            self.assertEqual(B.find_dist(Path(tmp).parent / "nothing-here"), None)
            srv, port = B.serve_dist(tmp)
            try:
                self.assertEqual(urllib.request.urlopen(f"http://127.0.0.1:{port}/").read(), b"<html>ui</html>")
                self.assertEqual(urllib.request.urlopen(f"http://127.0.0.1:{port}/assets/app.js").read(), b"x=1")
            finally:
                srv.shutdown()
                srv.server_close()


if __name__ == "__main__":
    unittest.main()
