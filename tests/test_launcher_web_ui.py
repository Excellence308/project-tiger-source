# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Windows launcher's React UI on Linux and macOS (linux/d1-launcher.py, linux/d1_ui_bridge.py), offline.

The bridge contract is tools/launcher/ui/src/bridge/messages.ts: this reads it, so a new ClientAction or a changed message shape
that the Python host does not follow fails here. PyQt6 is not needed (the launcher module is loaded with stand-in Qt classes);
nothing opens a window, a socket to the network or a game.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
import urllib.request
from pathlib import Path
from unittest.mock import MagicMock, patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(ROOT / "linux"))
from test_macos_tools import find_bash  # noqa: E402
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
        self.assertEqual(set(ts_union("HostMessage")), {"init", "state/update", "state/info", "state/display", "state/controls", "state/game", "state/keys", "state/servers", "state/friends", "state/clan", "state/events"})
        got = {
            "InitState": json.loads(B.init_message("1.2.3", "Tester release 1.2.3", True, "hosted"))["payload"],
            "UpdateState": json.loads(B.update_message("updating", "download", 5, 10, "1.2.4"))["payload"],
            "InfoState": json.loads(B.info_message("a", "b", "c", "d", True, 1, "Setup", "Setup needed", "Find the game", "hint", "this-pc", [1]))["payload"],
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
        keys = json.loads(B.keys_message(B.default_keys(), {}, True))["payload"]
        self.assertEqual(set(keys), ts_fields("KeysState"))
        self.assertEqual(set(keys["actions"][0]), set(re.findall(r"(\w+):", re.search(r"export interface KeyAction \{(.*?)\}", TS).group(1))))
        game = json.loads(B.game_message({}, True, False))["payload"]
        self.assertEqual(set(game), ts_fields("GameSettings") | {"unsupported", "saved", "error"})
        self.assertEqual(set(B.GAME_KEYS), ts_fields("GameSettings"))
        self.assertLessEqual(set(game["unsupported"]), set(re.findall(r'"(\w+)"', re.search(r"GAME_UNSUPPORTED = \[(.*?)\]", TS).group(1))))
        known = set(re.findall(r'"(\w+)"', re.search(r"DISPLAY_UNSUPPORTED = \[(.*?)\]", TS).group(1)))
        for names in B.DISPLAY_UNSUPPORTED.values():
            self.assertLessEqual(set(names), known)
        friends = json.loads(B.friends_message(200, b'{"friends":[],"incoming":[],"outgoing":[]}'))["payload"]
        self.assertEqual(set(friends), ts_fields("FriendsUpdate"))

    def test_the_ts_enums_are_the_ones_the_host_accepts(self):
        self.assertEqual(tuple(re.findall(r'"([^"]+)"', re.search(r"export type PlayMode = (.*?);", TS).group(1))), B.MODES)
        for ts, py in (("StartSession", B.SESSIONS), ("FriendsOp", B.FRIEND_OPS), ("ClanOp", B.CLAN_OPS)):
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
        self.assertEqual(self.ok(type="home/play", payload={"mode": "this-pc", "session": "mission1"})["session"], "mission1")
        for bad in ({"mode": "test"}, {"mode": "modded-this-pc"}, {"mode": "this-pc", "session": "nope"}, {"mode": "ours", "session": "orbit"}):
            self.bad(type="home/play", payload=bad)

    def test_tools_friends_external_and_the_rest(self):
        self.ok(type="tools/teleport", payload={"enabled": False})
        self.bad(type="tools/teleport", payload={"enabled": "yes"})
        self.ok(type="friends/action", payload={"op": "refresh"})
        self.ok(type="friends/action", payload={"op": "request", "name": "Emerald_9"})
        self.bad(type="friends/action", payload={"op": "request", "name": "x"})
        self.bad(type="friends/action", payload={"op": "request"})
        self.bad(type="friends/action", payload={"op": "block", "name": "Emerald_9"})
        self.ok(type="clan/action", payload={"op": "create", "name": "Night Owls", "tag": "OWL"})
        self.ok(type="clan/action", payload={"op": "leave"})
        self.bad(type="clan/action", payload={"op": "../internal"})
        self.bad(type="clan/action", payload={"op": "create", "name": "Night Owls", "tag": "OWLSX"})
        self.ok(type="open/external", payload={"target": "logs-folder"})
        self.bad(type="open/external", payload={"target": "https://example.invalid"})
        for t in ("ui/ready", "update/retry", "window/close", "tools/open-items", "tools/open-tim"):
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

    def test_a_copy_of_the_game_that_cannot_run_is_named_before_the_start(self):
        elf = bytes.fromhex("7f454c46020101090000000000000000" "10fe3e0001000000") + bytes(30) + (56).to_bytes(2, "little") + bytes(8)
        self_head = bytes.fromhex("4f153d1d00010112" "0101") + bytes(14) + (1).to_bytes(2, "little") + bytes(6)
        with tempfile.TemporaryDirectory() as tmp:
            game, update, table, cache = Path(tmp) / "G", Path(tmp) / "G-UPDATE", Path(tmp) / "table.txt", Path(tmp) / "cache.json"
            table.write_text("# note\n0059 01\n", encoding="utf-8")

            def check(tool=""):
                return B.game_copy_check(str(game), str(update), str(cache), tool, str(table))
            (game / "packages").mkdir(parents=True)
            self.assertIn("no package files", check()[0])
            (game / "packages" / "ps4_a_0059_0.pkg").write_bytes(b"x")
            self.assertIn("ps4_client_bootstrap_unp4_0.pkg, ps4_ui_startup_unp4_0.pkg", check()[0])
            (update / "packages").mkdir(parents=True)
            for name in B.START_PACKAGES:
                (update / "packages" / name).write_bytes(b"x")
            self.assertIn("no sce_module folder", check()[0])
            (game / "sce_module").mkdir()
            (game / "sce_module" / "libc.prx").write_bytes(self_head + bytes(32) + elf)
            self.assertIn("libscefios2.prx is missing", check()[0])
            (game / "sce_module" / "libSceFios2.prx").write_bytes(b"encrypted" * 20)
            self.assertIn("not fully decrypted", check()[0])
            (update / "sce_module").mkdir()
            (update / "sce_module" / "libSceFios2.prx").write_bytes(elf)        # the update's file takes the base's place
            self.assertEqual(B.game_copy_check(str(game), "", str(cache), "", str(table))[0], "")      # Settings names no update folder: found by its name
            stop, notes = check()
            self.assertEqual((stop, len(notes)), ("", 2))
            self.assertIn("could not be checked", notes[0])      # no d1-pkg here
            self.assertIn("1 of the game's package files are missing", notes[1])
            (game / "packages" / "ps4_a_0059_1.pkg").write_bytes(b"x")
            for unused in ("G-patch", "elsewhere"):      # folders this start does not load from are not judged
                (Path(tmp) / unused / "sce_module").mkdir(parents=True)
                (Path(tmp) / unused / "sce_module" / "libc.prx").write_bytes(b"encrypted" * 20)
            unchecked = ["The contents of the game's package files could not be checked."]
            self.assertEqual(B.game_copy_check(str(game), str(Path(tmp) / "elsewhere"), str(cache), "", str(table)), ("", unchecked))
            with patch.object(B, "module_ok", return_value=None):
                self.assertIn("could not be read just now (first: libc.prx)", check()[1][0])
            (Path(tmp) / "elsewhere" / "eboot.bin").write_bytes(b"x")
            self.assertIn("missing from the packages folder",      # d1native runs the folder Settings names, not G-UPDATE
                          B.game_copy_check(str(game), str(Path(tmp) / "elsewhere"), str(cache), "", str(table), native=True)[0])
            done = subprocess.CompletedProcess([], 1, "DAMAGED ps4_a_0059_1.pkg\n", "")
            with patch.object(B.subprocess, "run", return_value=done), patch.object(B.os, "access", return_value=True):
                self.assertIn("1 of 5 game package files are damaged: ps4_a_0059_1.pkg", check("tool")[0])
                self.assertFalse(cache.exists())
            with patch.object(B.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, "", "")) as run, \
                    patch.object(B.os, "access", return_value=True):
                self.assertEqual((check("tool"), check("tool"), run.call_count), (("", []), ("", []), 1))       # looked into once
            (Path(tmp) / "G-UPDATE.zar").write_bytes(b"x")
            self.assertEqual(B.game_copy_check(str(game), "", str(cache), "", str(table)), ("", []))

    def test_the_maintenance_notice_reads_as_on_windows(self):
        self.assertEqual(B.parse_notice('{"version": 1, "start": 1000, "message": " Back soon. "}'), (1000, "Back soon."))
        self.assertEqual(B.parse_notice('{"version": 1, "message": "Back soon."}'), (0, "Back soon."))
        self.assertEqual(B.parse_notice('{"version": 1, "message": "Back at 10\\u00a0am"}'), (0, "Back at 10\u00a0am"))
        for bad in ("x", "[]", '{"version": 1}', '{"version": 2, "message": "a"}', '{"version": true, "message": "a"}', '{"version": 1, "message": ""}',
                    '{"version": 1, "start": -1, "message": "a"}', '{"version": 1, "start": 1.5, "message": "a"}',
                    '{"version": 1, "message": "a\\nb"}', '{"version": 1, "message": "a\\u202eb"}', '{"version": 1, "message": "%s"}' % ("a" * 201)):
            self.assertIsNone(B.parse_notice(bad), bad)
        n = (10000, "Back soon.")
        for now, text in ((10000 - 30, "18:00, in less than a minute"), (10000 - 61, "18:00, in 2 min"), (10000 - 3600, "18:00, in 1 h"),
                          (10000 - 3660, "18:00, in 1 h 1 min"), (10000 - 90000, "18:00, in 1 d 1 h"), (10000, "now"), (10299, "now")):
            self.assertEqual(B.notice_banner(n, now, "18:00"), f"Back soon. ({text})")
        self.assertEqual(B.notice_banner((0, "Back soon."), 5), "Back soon.")
        self.assertEqual((B.notice_banner(n, 10300), B.notice_banner(None, 0), B.notice_file_text(n, 10300)), ("", "", ""))
        self.assertEqual(B.notice_file_text(n, 9000), "v1\n10000\nBack soon.\n")
        with tempfile.TemporaryDirectory() as d:
            moved = Path(d) / "take-over" / "moved"
            self.assertEqual(B.notice_file_text(None, 0, Path(d)), "")
            moved.parent.mkdir()
            for text, want in (("v1\n0\nOn a player's PC.\n", "v1\n0\nOn a player's PC.\n"), ("", "")):
                moved.write_text(text, encoding="utf-8")
                self.assertEqual(B.notice_file_text(None, 0, Path(d)), want)
        self.assertEqual(B.rotation_text('{"items":[{"kind":"Strike","name":"A"},{"name":"B"}]}'), "Strike: A; B")
        self.assertEqual(B.rotation_text('{"week_start":"2026-12-15T00:00","items":[]}'), "Rotation not published yet (week of 2026-12-15)")
        self.assertEqual(B.site_api_url("https://example.invalid/a/b?c", "/api/x", lambda u: True), "https://example.invalid/api/x")
        self.assertEqual(B.site_api_url("https://example.invalid/a", "/api/x", lambda u: False), "")

    def test_how_the_connection_is(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(B.connection_text(d), "")
            log = Path(d) / "relay.log"
            for text, want in (("d1-relay: ready session=s slot=1\n", ""), ("d1-relay: connection Good\n", "Connection: Good."),
                               ("d1-relay: connection Good\nd1-relay: connection Bad: no answer\n", "Connection: Bad (no answer)."), ("d1-relay: connection Fine\n", "")):
                log.write_text(text, encoding="utf-8")
                self.assertEqual(B.connection_text(d), want)

    def test_clan_answers(self):
        p = json.loads(B.clan_message(200, b'{"clan":null,"invites":[],"clans":[]}'))["payload"]
        self.assertEqual(set(p), ts_fields("ClanUpdate"))
        self.assertEqual(json.loads(B.clan_message(400, b'{"error":"You are in no clan."}'))["payload"], {"error": "You are in no clan."})
        self.assertIn("no connection", json.loads(B.clan_message(0, b""))["payload"]["error"])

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

    def test_play_on_our_servers_and_this_pc(self):
        for act, local, session in (({"mode": "ours"}, False, None), ({"mode": "this-pc"}, True, "orbit"), ({"mode": "this-pc", "session": "mission1"}, True, "mission1")):
            w = self.fake()
            w.set_servers = lambda mode, w=w: L.Launcher.set_servers(w, mode)
            with patch.dict(os.environ):
                w.set_ui_mode = lambda mode, w=w: L.Launcher.set_ui_mode(w, mode)
                L.Launcher.ui_home_play(w, {"type": "home/play", **act})
                self.assertEqual(os.environ["D1_LAUNCHER_SERVERS"], act["mode"])      # the start script and the game go by it
            (w.rb_local if local else w.rb_hosted).setChecked.assert_called_once_with(True)
            w.qs.setValue.assert_called_once_with("servers", "local" if local else "hosted")
            self.assertEqual([c.args for c in w.session.findData.call_args_list], [(session,)] if session else [])
            w.on_play.assert_called_once_with()

    def test_mission_sandbox_command(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.assertIsNone(L.sandbox_command(root, {}, 7, mac=False))
            for f in ("bin/linux/node/node", "bin/macos/node/arm64/node", "tools/script-host/tools/launch.mjs"):
                (root / f).parent.mkdir(parents=True, exist_ok=True)
                (root / f).write_text("")
            with patch.dict(os.environ, {"D1_NODE": ""}):
                got = L.sandbox_command(root, {"D1_GAME": "/g", "D1_UPDATE": "/u"}, 7, mac=False)
                self.assertEqual(got[1:], [str(root / "tools/script-host/tools/launch.mjs"), "--parent", "7", "--game", "/g", "--update", "/u"])
                self.assertEqual(got[0], str(root / "bin/linux/node/node"))
                self.assertEqual(L.sandbox_command(root, {}, 7, mac=True, machine="arm64")[0], str(root / "bin/macos/node/arm64/node"))

    def test_the_tools_work_whatever_the_last_play_was_on(self):
        for mode in B.MODES:
            w = self.fake(f={}, ui_mode=mode)
            with patch.object(L, "write_env") as we:
                L.Launcher.ui_tools_teleport(w, {"enabled": True})
                L.Launcher.ui_tools_open_items(w, {})
                L.Launcher.ui_tools_open_tim(w, {})
                L.Launcher.ui_tools_open_sandbox(w, {})
                L.Launcher.ui_home_open(w, {"target": "activities"})
            self.assertTrue(we.called and w.on_items.called and w.on_tim.called and w.open_sandbox.called and w.open_activities.called, mode)

    def test_a_picked_mission_starts_on_this_pc_whatever_was_chosen(self):
        w = self.fake()
        w.blockers.return_value = []
        L.Launcher.play_activity(w, 9)
        w.set_servers.assert_called_once_with("this-pc")
        w.start_play.assert_called_once_with("mission1", 9)
        w.plan.side_effect = lambda _hosted: []
        L.Launcher.start_play(w, "mission1", 9)
        w.script_cmd.assert_called_with("run", "mission1", "9")
        L.Launcher.start_play(w, "together")
        w.script_cmd.assert_called_with("hosted", "together")
        self.assertGreater(w.hosted_items_port, 0)      # TIM comes along at every start on Our servers

    def test_tim_is_on_both_and_giving_items_is_this_pcs(self):
        for local, tim, page in ((False, True, "tim/"), (True, True, "tim/"), (True, False, "")):
            w = self.fake(items_url="http://127.0.0.1:5/")
            w.rb_local.isChecked.return_value = local
            w.hosted_items_state.return_value = ("ok", "http://127.0.0.1:5/")
            with patch.object(L, "QDesktopServices") as browser, patch.object(L, "QUrl", side_effect=str):
                L.Launcher.on_items(w, tim=tim)
            browser.openUrl.assert_called_once_with("http://127.0.0.1:5/" + page)
            L.Launcher.refresh_items_button(w)
            w.items_btn.setVisible.assert_called_with(local)

    def test_on_macos_the_network_step_is_planned_while_the_players_addresses_are_missing(self):
        every = "".join(f"\tinet 127.78.0.{n} netmask 0xffffffff\n" for n in range(1, 13))
        for listed, want in (("\tinet 127.0.0.1 netmask 0xff000000\n", "todo"), (every, "na")):
            w = self.fake()
            w.rb_hosted.isChecked.return_value = True
            with patch.object(L, "MAC", True), patch.object(L, "emu_contained", return_value=(True, True)), \
                    patch.object(L.subprocess, "run", return_value=MagicMock(stdout=listed)), patch.object(L, "read_env", return_value={}), \
                    patch.object(L, "missing_tools", return_value=[]), patch.object(L, "servers_built", return_value=True), \
                    patch.object(L, "prepared", return_value=True), patch.object(L, "config_done", return_value=True):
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

    def test_home_open_takes_exactly_the_six_targets(self):
        for good in B.HOME_TARGETS:
            self.assertEqual(B.parse_action(json.dumps({"type": "home/open", "payload": {"target": good}}))[1], "", good)
        self.assertEqual(len(B.HOME_TARGETS), 6)
        for bad in ("discord", "updates", "", None, 5, "Settings"):
            self.assertIsNone(B.parse_action(json.dumps({"type": "home/open", "payload": {"target": bad}}))[0], bad)
        self.assertIsNone(B.parse_action('{"type": "home/open"}')[0])
        w = self.fake()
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
                ({"result": "key_refused"}, "error", L.UNKNOWN_GUARDIAN),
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
        self.assertIn(f'"{L.RENAME_BLOCKED}"', cpp)                                # the same words on Windows
        self.assertIn(f'"{L.UNKNOWN_GUARDIAN}"', (ROOT / "tools" / "launcher" / "include" / "d1l" / "hosted.h").read_text(encoding="utf-8"))
        self.assertEqual([f for f in ts_fields("ServersState") if "key" in f.lower()], [])

    def test_the_first_play_gets_its_own_identity_and_a_refused_one_asks_who_is_playing(self):
        with patch.object(L.d1_identity, "own", return_value=(self.KEY, 200, "")), patch.object(L, "account_request", return_value={"result": "no_account"}) as asked:
            self.assertEqual(self.thread_answer()["result"], "no_account")
            asked.assert_called_once_with("GET", self.KEY, "", "")
        for status, result in ((0, "unreachable"), (403, "key_refused"), (429, "too_many"), (503, "paused"), (-1, "unreachable")):
            with patch.object(L.d1_identity, "own", return_value=("", status, "Why not.")), patch.object(L, "account_request") as asked:
                ans = self.thread_answer()
            self.assertEqual((ans["result"], L.failed_text(ans)), (result, "Why not."))
            asked.assert_not_called()
        w = self.fake(queue=[])
        L.Launcher.on_account(w, {"result": "key_refused", "message": "Ask us."})
        self.assertEqual(w.who_is_playing.call_args.args[0], "Ask us.")
        w.who_is_playing.call_args.args[1]()
        w.check_account.assert_called_once_with()

    def thread_answer(self):
        th = MagicMock(args=("GET", "", "", ""))
        L.AccountThread.run(th)
        return th.done.emit.call_args.args[0]

    def test_another_key_forgets_the_account_and_drops_an_answer_that_is_on_its_way(self):
        other = self.KEY[:-1] + "8"
        ada, bob = ({"name": n, "account": "a0123456789ab"} for n in ("Ada_1", "Bob_2"))
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            for name, value in (("CONF_DIR", d), ("KEYFILE", d / "tester-key.txt"), ("ACCOUNT_FILE", d / "account.json"), ("ACCOUNT_BEFORE", d / "account-before.json")):
                p = patch.object(L, name, value)
                p.start()
                self.addCleanup(p.stop)
            keep = lambda key: L.d1_identity.store(L.KEYFILE, key)
            keep(self.KEY)
            L.write_account_cache(ada)
            w = self.fake(queue=[])
            w.identity_changed = lambda: L.Launcher.identity_changed(w)
            w.rb_local.isChecked.return_value = False
            w.ui_get_servers = lambda *a, **kw: L.Launcher.ui_get_servers(w, *a, **kw)
            w.set_account = lambda acct: L.write_account_cache(acct)
            answers = []
            w.ui_call = lambda fn, args, then: answers.append(then)
            L.Launcher.ui_rename_guardian(w, {"name": "Bob_2"})                    # asked with the first key
            w.sign_in = lambda: (keep(other), w.identity_changed(), "")[2]
            L.Launcher.ui_sign_in(w, {})
            self.assertEqual((self.shown(w)["guardian"], self.shown(w)["notice"]), ("", "You are signed in."))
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
                    L.Launcher.check_account(w)
                    keep(key)
                    w.on_account.reset_mock()
                    thread.return_value.done.connect.call_args.args[0]({"result": "ok", "account": bob})
                    self.assertEqual(w.on_account.called, goes_on)

    def test_only_a_missing_name_stops_a_play_the_servers_cannot_check(self):
        ans = {"result": "unreachable", "status": 0}
        for saved, starts in (({"name": "Ada_1", "account": "a0123456789ab"}, True), (None, False)):
            w = self.fake()
            with patch.object(L, "read_account_cache", return_value=saved), patch.object(L, "QMessageBox") as box:
                L.Launcher.on_account(w, ans)
            self.assertEqual((w.start_play.called, box.called), (starts, not starts))

    def test_start_over_sets_this_pcs_guardian_aside_after_the_page_asked(self):
        for bad in ({}, {"confirmed": False}, {"confirmed": 1}, {"confirmed": "true"}):
            self.assertIsNone(B.parse_action(json.dumps({"type": "settings/start-over", "payload": bad}))[0], bad)
        for bad in ({"confirmed": True}, {"confirmed": True, "server": "elsewhere"}):
            self.assertIsNone(B.parse_action(json.dumps({"type": "settings/start-over", "payload": bad}))[0], bad)
        act, why = B.parse_action(json.dumps({"type": "settings/start-over", "payload": {"confirmed": True, "server": "this-pc"}}))
        self.assertEqual(why, "")
        with tempfile.TemporaryDirectory() as tmp, patch.object(L.Path, "home", return_value=Path(tmp)):
            store = Path(tmp) / ".project-tiger" / "player-store"
            other = Path(tmp) / ".project-tiger" / "player-store-test"          # the old Test one stays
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
            self.assertEqual(self.shown(w)["notice"], f"Done. Your Guardian is kept in ~/.project-tiger/{aside.name}. The next Play there opens character creation.")
            self.assertNotIn(tmp, str(w.say.call_args_list))

    def test_start_over_asks_the_same_question_everywhere(self):
        cpp = re.sub(r'"\s*\n\s*"', "", (ROOT / "tools/launcher/src/hosted.cpp").read_text(encoding="utf-8"))
        for words in (L.RESET_OLD_SERVER, L.RESET_FAILED, "Your name and friends stay. An operator can undo this.",
                      "Check your internet connection and try again.", "Close it, wait a minute and try again.", "in the last 24 hours. Try again in "):
            self.assertIn(words, cpp)
        page = " ".join((ROOT / "tools/launcher/ui/src/screens/ServersScreen.tsx").read_text(encoding="utf-8").split())
        self.assertIn(" ".join(L.hosted_start_over_ask().replace("on Our servers", "on {where}").split()), page)
        self.assertIn(L.START_OVER_ASK.replace("on This PC", "on {where}"), page)
        self.assertIn(L.START_OVER_ASK, cpp)

    def test_start_over_on_a_hosted_server_asks_that_server_and_shows_its_answer(self):
        w = self.servers_window()
        w.proc, w.queue = None, []
        w.reset_blocked = lambda: L.Launcher.reset_blocked(w)
        w.start_over_hosted = lambda *a: L.Launcher.start_over_hosted(w, *a)
        w.ui_call = lambda fn, args, then: then(fn(*args))
        with patch.object(L, "read_key", return_value="d1t_x"), patch.object(L, "read_env", return_value={}), \
                patch.object(L, "reset_hosted_guardian", return_value=("", "Already today.")) as asked:
            L.Launcher.ui_start_over(w, {"server": "ours"})
        asked.assert_called_once_with("d1t_x", "")
        self.assertEqual(self.shown(w)["error"], "Already today.")
        w.proc = object()                                     # a game this launcher started is running
        with patch.object(L, "read_key", return_value="d1t_x"), patch.object(L, "reset_hosted_guardian") as asked:
            L.Launcher.ui_start_over(w, {"server": "ours"})
        asked.assert_not_called()
        self.assertEqual((self.shown(w)["error"], self.shown(w)["resetWhy"]), ("Close the game first.", "Close the game first."))

    def test_every_refusal_of_a_hosted_start_over_is_in_plain_words(self):
        say = lambda status, body=b"": L.reset_text(status, body)
        self.assertEqual(say(200, b'{"result":"ok"}')[1], "")
        for status in (200, 403, 404, 405, 426):                  # a server that does not know the call says nothing else
            self.assertEqual(say(status, b"Method Not Allowed"), ("", "Starting over is not available on this server yet."), status)
        for status, body, words in ((0, b"", "Can't reach Our servers"), (401, b"", "do not know the Guardian"), (409, b'{"result":"session_open"}', "still connected"),
                                    (429, b'{"result":"already_reset","retry":3601}', "Try again in 2 hours."),
                                    (500, b'{"result":"failed"}', "unchanged"), (502, b"", "status 502")):
            self.assertIn(words, say(status, body)[1], status)

    def test_start_over_asks_our_servers_relay(self):
        calls = []

        def answer(url, key, body=None):
            calls.append((url, body))
            return (200, b'{"relay_url":"wss://ours.example/relay/v1"}') if body is None else (200, b'{"result":"ok"}')
        with tempfile.TemporaryDirectory() as tmp, patch.object(L, "CONF_DIR", Path(tmp)), patch.object(L, "HERE", Path(tmp) / "x"), \
                patch.object(L, "key_request", side_effect=answer), patch.dict(L.os.environ, {}, clear=True):
            self.assertTrue(L.reset_hosted_guardian("d1t_x", "")[0])
        self.assertEqual(calls, [(L.RELAY_API, None), ("https://ours.example/relay/v1", b'{"server": "ours"}')])

    GAME = {"discord": True, "direct": False, "native": True, "towerNpcs": False, "noIdleKick": True, "ascendToLight": True, "startItems": True}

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
            self.assertEqual((first["discord"], first["native"], first["towerNpcs"], first["startItems"]), (False, False, True, True))      # an older D1_DISCORD=0 is off
            self.assertEqual(conf.read_text(encoding="utf-8").splitlines()[:2], ["D1_LAUNCHER_LANGUAGE=4", "D1_FPS=120"])
            w.refresh_all.assert_called()                   # without the emulator needs the Network step

    def test_macos_greys_the_switches_its_script_does_not_read(self):
        mac = (ROOT / "macos" / "d1-mac.sh").read_text(encoding="utf-8")
        gone = json.loads(B.game_message({}, True, L.native_folder({}) is not None))["payload"]["unsupported"]
        for what, name in (("native", "D1_LAUNCHER_NATIVE"), ("towerNpcs", "D1_LAUNCHER_TOWER_NPCS"), ("noIdleKick", "D1_LAUNCHER_NO_IDLE_KICK"),
                           ("ascendToLight", "D1_LAUNCHER_ASCEND_TO_LIGHT")):
            self.assertEqual(what in gone, name not in mac, what)
        self.assertEqual(json.loads(B.game_message({}, True, True))["payload"]["unsupported"], [])

    def test_the_item_manager_comes_with_a_play_on_this_pc_without_any_setting(self):
        for label, setting, running, want in (("Play: local servers, orbit", None, False, True), ("Play: local servers, orbit", "", False, True),
                                              ("Play: local servers, orbit", "0", False, False), ("Play: local servers, orbit", None, True, False),
                                              ("Play: project's servers, orbit", None, False, False)):
            w = self.fake(queue=[(label, ["x"])], items_url="http://127.0.0.1:8777/", drive_anyway="", player_name="", items_proc=None)
            state = {"up": running}
            w.items_running.side_effect = lambda: state["up"]
            w.start_items.side_effect = lambda quiet: state.update(up=quiet)
            w.auto_items.side_effect = lambda: L.Launcher.auto_items(w)
            w.screen.return_value = None
            env = {} if setting is None else {"D1_LAUNCHER_START_ITEMS": setting}
            with patch.object(L, "QProcess"), patch.object(L, "QProcessEnvironment") as qenv, patch.object(L, "read_env", return_value=env), \
                    patch.object(L, "client_knobs_for_start", return_value={}):
                L.Launcher.next_step(w)
                told = {c.args[0]: c.args[1] for c in qenv.systemEnvironment.return_value.insert.call_args_list}
            self.assertEqual(w.start_items.called, want, (label, setting, running))
            self.assertEqual(told.get("D1_ITEMS_URL"), "http://127.0.0.1:8777" if want or running else None, (label, setting, running))
        for quiet in (True, False):             # it ends with the game; one the player opened stays
            w = self.fake(current_label="Play: local servers, orbit", queue=[], on_done=None, stopping=True, items_quiet=quiet)
            w.items_running.return_value = True
            L.Launcher.on_finished(w, 0, None)
            self.assertEqual(w.stop_items.called, quiet)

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

        with patch.object(L, "read_key", return_value="KEY"):
            L.Launcher.ui_clan_action(w, {"op": "create", "name": "Night Owls", "tag": "OWL"})
        self.assertEqual(w.ui_call.call_args.args[:2], (L.clan_call, ("KEY", "create", "Night Owls", "OWL")))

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

    def test_an_update_is_checked_against_the_platforms_own_checksum_list(self):
        names = [f"{kind}-{plat}{end}" for plat in ("linux", "macos") for kind, end in (("ProjectTiger", "-1.2.3.zip"), ("SHA256SUMS", ".txt"))]
        release = json.dumps({"tag_name": "v1.2.3", "assets": [{"name": n, "browser_download_url": f"https://example.com/{n}"} for n in names]})
        for system, plat in (("linux", "linux"), ("darwin", "macos")):
            with self.subTest(system=system):
                with patch.object(sys, "platform", system):
                    m = load()
                info = m.parse_latest_release(release)
                self.assertEqual(info["zip_name"], f"ProjectTiger-{plat}-1.2.3.zip")
                self.assertEqual(info["sums_url"], f"https://example.com/SHA256SUMS-{plat}.txt")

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


class Keys(unittest.TestCase):
    """Settings > Keys: the launcher's own key files, lent to the emulator for a start (linux/d1_ui_bridge.py, d1-linux.sh, d1-mac.sh)."""
    CPP = (ROOT / "tools" / "launcher" / "src" / "bindings.cpp").read_text(encoding="utf-8")

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.own, self.emu = Path(tmp.name) / "conf" / "input", Path(tmp.name) / "emu" / "input_config"

    def files(self):
        return {f.name: f.read_text() for f in self.emu.iterdir()} if self.emu.exists() else {}

    def test_the_tables_and_the_files_text_are_the_windows_launchers(self):
        unquote = lambda text: "".join(json.loads(f'"{x}"') for x in re.findall(r'"((?:[^"\\]|\\.)*)"', text))
        between = lambda a, b: self.CPP[self.CPP.index(a) + len(a):self.CPP.index(b, self.CPP.index(a) + len(a))]
        rows = re.findall(r'\{"(\w+)", "([^"]+)", "(\w+)", "(\w+)", (?:nullptr|"(\w+)")\}', between("bindActions() {", "return actions;"))
        self.assertEqual([(i, label, key, tuple(c for c in (one, two) if c)) for i, label, key, one, two in rows], list(B.KEY_ACTIONS))
        self.assertEqual(tuple(re.findall(r'\{"(\w+)", "(\w+)"\}', between("kExtras[] = {", "};"))), B.KEY_EXTRAS)
        labels = {k: json.loads(f'"{v}"') for k, v in re.findall(r'\{"(\w+)", "((?:[^"\\]|\\.)*)"\}', between("kLabels[] = {", "};"))}
        for reserved in ("delete", "kpplus", "kpminus"):
            self.assertIn(f'name != "{reserved}"', self.CPP)
            del labels[reserved]
        self.assertEqual({k: v for k, v in B.KEY_LABELS.items() if len(k) > 1 and not re.fullmatch(r"kp\d", k)}, labels)
        self.assertEqual(unquote(between("std::string writeBindingsIni(", "std::vector<std::string> used;")), B.KEYS_HEAD)
        body = self.CPP[self.CPP.index("std::string writeBindingsIni("):self.CPP.index("std::string writePromptLabelsIni(")]
        self.assertEqual(unquote(body[body.index('"\\n# Controller'):]), B.KEYS_TAIL)
        for line in re.findall(r'"([^"]*\\n)"', between("std::string writePromptLabelsIni(", "return out;"))[:3]:
            self.assertIn(line.replace("\\n", "\n"), B.prompts_ini(B.default_keys()))

    def test_the_page_saves_the_launchers_own_files_and_the_defaults_leave_none(self):
        w = MagicMock()
        w.ui_get_keys = lambda *a, **kw: L.Launcher.ui_get_keys(w, *a, **kw)
        shown = lambda: json.loads(w.ui_send.call_args.args[0])["payload"]
        keys = {**B.default_keys(), "jump": "sidebuttonback", "reload": "lbracket", "super": "backspace"}
        with patch.object(L, "KEYS_DIR", self.own), patch.object(L, "read_env", return_value={"D1_PC_LAYOUT": "0"}), patch.object(L, "native_folder", return_value=None):
            act, why = B.parse_action(json.dumps({"type": "settings/save-keys", "payload": {"keys": {**keys, "extra": "f8"}}}))
            self.assertEqual(why, "")
            L.Launcher.ui_save_keys(w, act)
            self.assertEqual({a["id"]: a["key"] for a in shown()["actions"]}, keys)
            self.assertEqual((shown()["saved"], shown()["error"], shown()["pcLayout"], shown()["native"]), (True, "", False, False))
            ini, prompts = ((self.own / n).read_text() for n in B.KEY_FILES)
            self.assertIn("cross = sidebuttonback    # d1l:jump\n", ini)
            self.assertIn("l1 = backspace    # d1l:super\nr1 = backspace    # d1l:super\n", ini)
            self.assertNotIn("circle = backspace", ini)            # an extra gives way to a binding
            self.assertIn("E002=\nE003=1\n", prompts)              # a bracket cannot be a label
            with patch.object(B.os, "replace", side_effect=OSError(28, "full")):
                L.Launcher.ui_save_keys(w, act)
            self.assertEqual((shown()["saved"], shown()["error"]), (False, "The key bindings could not be written."))
            L.Launcher.ui_save_keys(w, {"keys": {**B.default_keys(), "panel": "f12", "screenshot": "f10"}})
            ini = (self.own / B.KEY_FILES[0]).read_text()
            self.assertIn("\nhotkey_d1_panel = f12    # d1l:panel\n", ini)
            self.assertNotIn("hotkey_d1_teleport", ini)            # a shortcut at its default has no line
            lost = {**B.default_keys(), "screenshot": "q", "grenade": "f11", "fullscreen": "unmapped"}
            act, why = B.parse_action(json.dumps({"type": "settings/save-keys", "payload": {"keys": lost}}))
            self.assertEqual(why, "")
            L.Launcher.ui_save_keys(w, act)
            ini = (self.own / B.KEY_FILES[0]).read_text()
            self.assertIn("\nhotkey_capture_frame = q    # d1l:screenshot\n", ini)
            self.assertIn("\nhotkey_fullscreen = unmapped    # d1l:fullscreen\n", ini)
            self.assertNotIn("hotkey_screenshot_with_overlays", ini)
            self.assertEqual(B.read_keys(self.own), lost)
            L.Launcher.ui_save_keys(w, {"keys": {**B.default_keys(), "panel": "q", "jump": "f10"}})
            self.assertIn("\nhotkey_show_fps = unmapped\n", (self.own / B.KEY_FILES[0]).read_text())
            L.Launcher.ui_save_keys(w, {"keys": {**B.default_keys(), "panel": "q"}})
            self.assertNotIn("hotkey_show_fps", (self.own / B.KEY_FILES[0]).read_text())
            L.Launcher.ui_save_keys(w, {"keys": lost})
            for bad in ({**lost, "panel": "unmapped"}, {**lost, "jump": "unmapped"}, {**lost, "panel": "sidebuttonback"}, {**lost, "teleport": "mousewheelup"}):
                self.assertIsNone(B.parse_action(json.dumps({"type": "settings/save-keys", "payload": {"keys": bad}}))[0], bad)
            L.Launcher.ui_save_keys(w, {"keys": B.default_keys()})
            self.assertFalse(any((self.own / n).exists() for n in B.KEY_FILES))
        for bad in ({**keys, "jump": "f4"}, {**keys, "jump": "q\nl1 = w"}, {"jump": "q"}, "q"):
            self.assertIsNone(B.parse_action(json.dumps({"type": "settings/save-keys", "payload": {"keys": bad}}))[0], bad)

    def test_enter_and_esc_reach_the_web_home_and_belong_to_the_window_elsewhere(self):
        for web, page, window in ((None, 0, True), (object(), 0, False), (object(), 2, True)):
            w = MagicMock(web=web, window_keys=[MagicMock(), MagicMock()])
            w.tabs.currentIndex.return_value = page
            L.Launcher.share_keys(w)
            for shortcut in w.window_keys:
                shortcut.setEnabled.assert_called_once_with(window)

    def test_a_start_borrows_the_keys_and_the_emulators_own_come_back(self):
        pc, prompts = B.KEY_FILES
        B.lend_keys(self.own, self.emu)                            # no keys of the launcher's: nothing is made or changed
        self.assertEqual(self.files(), {})
        mine = {**B.default_keys(), "jump": "x"}
        B.save_keys(self.own, mine)
        self.emu.mkdir(parents=True)
        (self.emu / pc).write_text("cross = z  # set with F10\n")
        before = self.files()
        for killed in (False, True):                               # the second start finds what a killed one left
            B.lend_keys(self.own, self.emu)
            self.assertEqual((self.files()[pc], self.files()[prompts]), (B.keys_ini(mine), B.prompts_ini(mine)))
            if killed:
                B.lend_keys(self.own, self.emu)
        B.save_keys(self.own, B.default_keys())                    # back at the defaults after a kill: the next start still puts them back
        B.lend_keys(self.own, self.emu)
        self.assertEqual(self.files(), before)
        # a file that was not there, changed by hand after a kill, is the player's
        B.save_keys(self.own, mine)
        (self.emu / pc).unlink()
        B.lend_keys(self.own, self.emu)
        (self.emu / pc).write_text("cross = y\n")
        B.return_keys(self.emu)
        self.assertEqual(self.files(), {pc: "cross = y\n"})

    @unittest.skipUnless(find_bash(), "needs bash")
    def test_both_start_scripts_lend_them_and_give_them_back(self):
        B.save_keys(self.own, {**B.default_keys(), "jump": "x"})
        for script in ("linux/d1-linux.sh", "macos/d1-mac.sh"):
            text = (ROOT / script).read_text(encoding="utf-8")
            funcs = text[text.index("keys_tool() {"):text.index("\n}\n", text.index("\nreturn_keys() {")) + 3]
            for layout, lent in (("", True), ("1", True), ("0", False)):
                code = (f'set -euo pipefail\nsay() {{ echo "$*"; }}\npython3() {{ "{Path(sys.executable).as_posix()}" "$@"; }}\nHERE="{(ROOT / script).parent.as_posix()}"; EMU_USER="{self.emu.parent.as_posix()}"; CONF_DIR=/nowhere\n'
                        f'D1_LAUNCHER_INPUT_DIR="{self.own.as_posix()}"; D1_PC_LAYOUT="{layout}"\n' + funcs +
                        'return_keys\nlend_keys\n[[ -f "$EMU_USER/input_config/d1-pc.ini" ]] && echo lent\nreturn_keys\nls "$EMU_USER/input_config" 2>/dev/null || true\n')
                r = subprocess.run([find_bash(), "-c", code], capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL)
                self.assertEqual((r.returncode, r.stdout.split()), (0, ["lent"] if lent else []), (script, layout, r.stderr))
            for start in re.findall(r"\n    apply_language\n(.*)\n", text):
                self.assertIn("lend_keys", start)
            self.assertEqual(len(re.findall(r"kill -9 \"\$p\" 2>/dev/null \|\| true; done\n +return_keys\n", text)), text.count("cleanup() {"))


if __name__ == "__main__":
    unittest.main()
