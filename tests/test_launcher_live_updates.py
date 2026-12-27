# SPDX-License-Identifier: GPL-2.0-or-later
"""The Linux launcher's background updates and client knobs (linux/d1-launcher.py), offline.

PyQt6 is not needed: the module is loaded with stand-in Qt classes, and only its pure functions are used. The same rules as the Windows
launcher (tools/launcher/src/remote_knobs.h, update.h); nothing here touches the network.
"""
import hashlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import importlib.util
import io
from itertools import product
import json
import os
import sys
import tempfile
import threading
import types
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


class _Meta(type):
    def __getattr__(cls, name):
        return _Meta(name, (), {})

    def __call__(cls, *a, **k):
        return object.__new__(cls)


def _stub(name):
    m = types.ModuleType(name)
    m.__getattr__ = lambda attr: _Meta(attr, (), {"__init__": lambda self, *a, **k: None})
    return m


def load(path=ROOT / "linux" / "d1-launcher.py"):
    saved = {k: sys.modules.get(k) for k in ("PyQt6", "PyQt6.QtCore", "PyQt6.QtGui", "PyQt6.QtNetwork", "PyQt6.QtWidgets")}
    for k in saved:
        sys.modules[k] = _stub(k)
    try:
        spec = importlib.util.spec_from_file_location("d1_launcher_under_test", path)
        mod = importlib.util.module_from_spec(spec)
        argv = sys.argv
        sys.argv = [argv[0]]
        try:
            spec.loader.exec_module(mod)
        finally:
            sys.argv = argv
        return mod
    finally:
        for k, v in saved.items():
            if v is None:
                sys.modules.pop(k, None)
            else:
                sys.modules[k] = v


L = load()


class FailedPlayReportTests(unittest.TestCase):
    def test_a_full_drive_is_said_in_full_and_the_next_play_starts_anyway(self):
        line = "d1-mac: Drive / is almost full: 12 MB free. Destiny needs at least 1 GB there for its data. Free some space first, or press Play again to try anyway."
        self.assertEqual(L.friendly(line), ("Not enough free space to start.", line.split(": ", 1)[1]))
        w = unittest.mock.Mock(current_label="Play: local servers, orbit", stopping=False, queue=[], problem=L.friendly(line),
                               drive_anyway="")
        with unittest.mock.patch.object(L, "QMessageBox") as box:
            L.Launcher.on_finished(w, 77, None)
        self.assertEqual(w.drive_anyway, ";/|for its data;")
        box.question.assert_not_called()     # not a failed session to report
        box.warning.assert_called_once()

    def test_failed_to_start_is_handled_without_a_finished_signal(self):
        process = types.SimpleNamespace(errorString=lambda: "command not found")
        launcher = types.SimpleNamespace(
            proc=process, current_label="Play: This PC", play_output="",
            say=lambda _: None, on_finished=unittest.mock.Mock(),
        )
        errors = types.SimpleNamespace(FailedToStart=0)
        with patch.object(L, "QProcess", types.SimpleNamespace(ProcessError=errors)):
            L.Launcher.on_process_error(launcher, process, errors.FailedToStart)
        launcher.on_finished.assert_called_once_with(1, None)
        self.assertIn("command not found", launcher.play_output)

    def test_report_uses_only_the_failed_attempts_run_folder(self):
        old = Path("old-run")
        current = Path("current-run")
        launcher = types.SimpleNamespace(run_dirs=lambda: [current, old], play_output="failed to start")
        with patch.object(L, "SendReportDialog") as dialog:
            launcher.play_run_folder = str(current)
            L.Launcher.report_failed_play(launcher, 3)
            dialog.assert_called_once_with(
                launcher, [current], current, description="The game session ended with exit code 3.", launcher_log="failed to start",
            )
            dialog.return_value.exec.assert_called_once_with()
            dialog.reset_mock()
            launcher.play_run_folder = None
            L.Launcher.report_failed_play(launcher, 3)
            dialog.assert_called_once_with(
                launcher, [], None, description="The game session ended with exit code 3.", launcher_log="failed to start",
            )

    def test_launcher_output_is_scrubbed_before_it_is_added(self):
        facts = {"os": "test", "release": "", "emulator_rev": "", "cpu": "", "ram_gb": 0}
        with patch.object(L, "build_report", return_value="summary"), patch.object(L, "pc_facts", return_value=facts):
            files = dict(L.report_files(None, {}, launcher_log="relay wss://relay.example/test"))
        self.assertIn("launcher-start.log", files)
        self.assertNotIn("relay.example", files["launcher-start.log"])

    def test_scrub_removes_web_addresses_and_ips_but_keeps_loopback(self):
        out = L.scrub("lookup said HTTP 502: https://host.example/x at 203.0.113.7:443, local 127.0.0.1:8080, v1.2.3")
        self.assertNotIn("host.example", out)
        self.assertNotIn("203.0.113.7", out)
        self.assertIn("127.0.0.1:8080", out)
        self.assertIn("v1.2.3", out)

    def test_run_folder_is_read_when_process_output_splits_the_line(self):
        chunks = iter([b"run fol", b"der: current-run"])
        launcher = types.SimpleNamespace(
            proc=types.SimpleNamespace(readAllStandardOutput=lambda: next(chunks)),
            current_label="Play: project's servers", output_line="", play_output="",
            play_run_folder=None, watch=None, refresh_runs=lambda: None, say=lambda _: None,
        )
        L.Launcher.on_output(launcher)
        self.assertIsNone(launcher.play_run_folder)
        L.Launcher.on_output(launcher, final=True)
        self.assertEqual(launcher.play_run_folder, "current-run")
        self.assertEqual(launcher.play_output, "run folder: current-run")

    def test_report_correlates_only_a_valid_session_from_its_hosted_run(self):
        with tempfile.TemporaryDirectory() as tmp:
            hosted = Path(tmp) / "20261218-160000-hosted"
            hosted.mkdir()
            log = hosted / "relay.log"
            log.write_text("d1-relay: ready session=host.example slot=1\n")
            self.assertIsNone(L.report_relay_session(hosted))
            log.write_text("d1-relay: ready session=abcdef012-0003 slot=1\n")
            self.assertEqual(L.report_relay_session(hosted), "abcdef012-0003")
            local = hosted.with_name("20261218-160000")
            hosted.rename(local)
            self.assertIsNone(L.report_relay_session(local))

    def test_previewed_startup_report_reaches_a_local_test_endpoint(self):
        posted = []

        class Handler(BaseHTTPRequestHandler):
            def do_POST(self):
                posted.append((self.headers, self.rfile.read(int(self.headers["Content-Length"]))))
                self.send_response(201)
                self.end_headers()
                self.wfile.write(b'{"id":"test-report"}')

        with HTTPServer(("127.0.0.1", 0), Handler) as server:
            thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True)
            thread.start()
            try:
                address = f"http://127.0.0.1:{server.server_port}/api/reports"
                metadata = '{"schema":1,"relay_session":"abcdef012-0003"}'
                report, _ = L.make_report_zip([("report.txt", "summary"), ("launcher-start.log", "failed startup")])
                with patch.dict(os.environ, {L.REPORT_ENV: address, "NO_PROXY": "127.0.0.1"}):
                    self.assertEqual(L.post_report(metadata, report), ("created", "test-report"))
            finally:
                server.shutdown()
                thread.join(timeout=5)
        self.assertEqual(len(posted), 1)
        headers, body = posted[0]
        self.assertNotIn("Authorization", headers)
        self.assertIn(metadata.encode(), body)
        self.assertIn(report, body)
        with zipfile.ZipFile(io.BytesIO(report)) as archive:
            self.assertEqual(archive.read("launcher-start.log"), b"failed startup")


ALL = {"D1_GROUND_CAST_INLINE", "D1_OTHER", "D1_BADVAL", "D1_UPDATE_API", "D1_NUM", "D1_GOOD", "D1_DATA_DIR", "D1_COLON", "D1_LAUNCHER_X",
       "D1_SERVER_ADDR", "D1_MY_KEY", "D1_A", "D1_B", "D1_OK", "D1_V", *(f"D1_K{i}" for i in range(70)), "d1_low"}   # everything the tests use is allowed:
# the other rules (key, value, deny, limit, version) are what most tests exercise; the allow list has its own tests below


def pk(text, allowed=None):
    return L.parse_client_knobs(text, ALL if allowed is None else allowed)


def rk(fetched, cached, allowed=None):
    return L.resolve_client_knobs(fetched, cached, ALL if allowed is None else allowed)


def doc(env, version=1, **extra):
    return json.dumps({"version": version, "env": env, **extra})


class ClientKnobs(unittest.TestCase):
    def test_good_document_and_ignored_fields(self):
        k = pk(doc({"D1_GROUND_CAST_INLINE": "1", "D1_OTHER": ""}, other=[1]))
        self.assertTrue(k["usable"])
        self.assertEqual(k["accepted"], [("D1_GROUND_CAST_INLINE", "1"), ("D1_OTHER", "")])
        self.assertEqual(k["dropped"], [])

    def test_bad_entries_are_dropped_one_by_one_without_the_value(self):
        k = pk(doc({"d1_low": "1", "D1_BADVAL": "a b", "D1_UPDATE_API": "http://x", "D1_NUM": 1, "D1_GOOD": "yes",
                                      "D1_DATA_DIR": "x", "D1_COLON": "a:b", "D1_LAUNCHER_X": "1", "D1_SERVER_ADDR": "1", "D1_MY_KEY": "1"}))
        self.assertEqual(k["accepted"], [("D1_GOOD", "yes")])
        self.assertEqual(len(k["dropped"]), 9)
        self.assertFalse(any("a b" in d or "http://x" in d for d in k["dropped"]))

    def test_every_denied_word_and_name(self):
        for key in ("D1_UPDATE_API", "D1_CLIENT_KNOBS_URL", "D1_NO_REMOTE_KNOBS", "D1_NO_UPDATE_CHECK", "D1_EMU_PATH", "D1_X_DIR", "D1_ROOT",
                    "D1_REPO", "D1_RELAY_URL", "D1_BOOT_HOST", "D1_A_ADDR", "D1_TESTER_KEY", "D1_AUTH_TOKEN", "D1_RUN_EXE", "D1_PRE_CMD"):
            self.assertIsNotNone(L.knob_key_problem(key), key)
        for key in ("D1_GROUND_CAST_INLINE", "D1_A", "D1_" + "A" * 60):
            self.assertIsNone(L.knob_key_problem(key), key)
        for key in ("D1_" + "A" * 61, "D1_", "D1_a", "D2_A", "D1_A-B", "D1_A\n"):
            self.assertIsNotNone(L.knob_key_problem(key), key)

    def test_values(self):
        ok = lambda v: pk(doc({"D1_V": v}))["accepted"] == [("D1_V", v)]
        self.assertTrue(ok("") and ok("Ab_0.1,2+4-5") and ok("a" * 64))
        for bad in ("a" * 65, "a b", "a:b", "a/b", "a=b", "a\n", '"'):
            self.assertFalse(ok(bad), bad)

    def test_over_the_limit_and_version(self):
        k = pk(doc({f"D1_K{i}": "1" for i in range(70)}))
        self.assertEqual((len(k["accepted"]), len(k["dropped"])), (64, 6))
        for v in (2, 0, "1", 1.5, True, None):
            self.assertFalse(pk(doc({"D1_A": "1"}, version=v))["usable"], v)
        for text in ("", "nope", "[]", '{"version":1}', '{"version":1,"env":[]}'):
            self.assertFalse(pk(text)["usable"], text)

    def test_cached_fallback(self):
        good, cached = doc({"D1_A": "1"}), doc({"D1_B": "2"})
        k, src, write, _ = rk(good, cached)
        self.assertEqual((src, write, k["accepted"]), ("server", good, [("D1_A", "1")]))
        k, src, write, _ = rk("", cached)
        self.assertEqual((src, write, k["accepted"]), ("cache", "", [("D1_B", "2")]))
        k, src, write, notes = rk(doc({"D1_A": "1"}, version=2), cached)   # unusable answer: the cache stays
        self.assertEqual((src, write), ("cache", ""))
        self.assertTrue(notes)
        self.assertEqual(rk("", "")[1], "none")
        k, src, _, _ = rk("", doc({"D1_UPDATE_API": "https://evil.example", "D1_OK": "1"}))   # a cache is checked again
        self.assertEqual((src, k["accepted"]), ("cache", [("D1_OK", "1")]))

    def test_precedence(self):
        applied, skipped = L.apply_knob_precedence([("D1_A", "1"), ("D1_B", "2"), ("D1_C", "")], lambda k: k in ("D1_B", "D1_C"))
        self.assertEqual((applied, skipped), ([("D1_A", "1")], ["D1_B", "D1_C"]))

    def test_the_address(self):
        env = {k: os.environ.pop(k, None) for k in (L.KNOBS_URL_ENV, L.UPDATE_ENV)}
        try:
            self.assertEqual(L.knobs_url(), "https://d1reimagined.com/api/client-knobs")
            os.environ[L.UPDATE_ENV] = "http://127.0.0.1:8080/api/releases/latest"
            self.assertEqual(L.knobs_url(), "http://127.0.0.1:8080/api/client-knobs")
            os.environ[L.KNOBS_URL_ENV] = "http://localhost:9/k"
            self.assertEqual(L.knobs_url(), "http://localhost:9/k")
            os.environ[L.KNOBS_URL_ENV] = "http://example.com/k"
            self.assertEqual(L.knobs_url(), "")
        finally:
            for k, v in env.items():
                os.environ.pop(k, None)
                if v is not None:
                    os.environ[k] = v

    def test_start_applies_the_tester_set_knobs_last(self):
        names = ("knobs_cache_path", "fetch_client_knobs_text", "read_env", "allow_file_path")
        saved = {k: getattr(L, k) for k in names}
        self.addCleanup(lambda: [setattr(L, k, v) for k, v in saved.items()])
        with tempfile.TemporaryDirectory() as t:
            cache = Path(t) / "cache.json"
            cache.write_text(doc({"D1_A": "1", "D1_B": "2"}))
            L.knobs_cache_path = lambda: cache
            L.fetch_client_knobs_text = lambda url: ""
            L.read_env = lambda: {"D1_B": "mine"}
            allow = Path(t) / "allow"
            allow.write_text("D1_A\nD1_B\n")
            L.allow_file_path = lambda: allow
            said = []
            self.assertEqual(L.client_knobs_for_start(said.append), {"D1_A": "1"})
            self.assertTrue(any("D1_A" in s and "applied" in s for s in said))
            self.assertFalse(any("=1" in s for s in said))
            allow.unlink()                                               # no allow file: nothing is applied
            said = []
            self.assertEqual(L.client_knobs_for_start(said.append), {})
            self.assertTrue(any("allow" in x for x in said))
            os.environ[L.KNOBS_OFF_ENV] = "1"
            try:
                self.assertEqual(L.client_knobs_for_start(), {})
            finally:
                del os.environ[L.KNOBS_OFF_ENV]


class AllowList(unittest.TestCase):
    ALLOW = ROOT / "tools" / "launcher" / "remote-knobs.allow"
    BANNED = ("PATH", "DIR", "ROOT", "REPO", "URL", "API", "HOST", "ADDR", "KEY", "TOKEN", "EXE", "CMD", "FILE", "LOG", "DUMP", "HOME", "SCRIPT",
              "PORT", "SERVERS", "RELAY", "UPLOAD", "PLAYTRACE", "PLAYER", "TRACE", "BIN", "EBOOT", "SRC", "DATA")

    def test_parsing(self):
        names = L.parse_allow_list("\ufeff# c\nD1_ONE   # #73 why\r\n  D1_TWO\t\nnot a key\nd1_low\nD1_UPDATE_API\nD1_BAD-KEY\n\n#D1_C\n")
        self.assertEqual(names, {"D1_ONE", "D1_TWO"})
        self.assertEqual(L.parse_allow_list(""), set())

    def test_a_knob_not_on_the_list_is_dropped_as_not_allowed(self):
        text = doc({"D1_ONE": "1", "D1_TWO": "x", "D1_SERVERS": "hosted", "D1_PLAYTRACE": "1"})
        k = L.parse_client_knobs(text, {"D1_ONE", "D1_TWO"})
        self.assertEqual(k["accepted"], [("D1_ONE", "1"), ("D1_TWO", "x")])
        self.assertEqual(len(k["dropped"]), 2)
        self.assertTrue(all("not allowed" in d for d in k["dropped"]))
        none = L.parse_client_knobs(text, set())               # a missing file allows nothing
        self.assertTrue(none["usable"] and none["accepted"] == [] and len(none["dropped"]) == 4)
        k, src, _, _ = L.resolve_client_knobs("", text, {"D1_ONE"})   # an old cache is held to today's list
        self.assertEqual((src, k["accepted"]), ("cache", [("D1_ONE", "1")]))
        k = L.parse_client_knobs(doc({"D1_ONE": "a b", "D1_UPDATE_API": "1"}), {"D1_ONE", "D1_UPDATE_API"})   # the second layer still applies
        self.assertEqual((k["accepted"], len(k["dropped"])), ([], 2))

    def test_a_key_listed_twice_the_first_counts(self):
        k = L.parse_client_knobs('{"version":1,"env":{"D1_ONE":"1","D1_ONE":"2"}}', {"D1_ONE"})
        self.assertEqual(k["accepted"], [("D1_ONE", "1")])
        self.assertEqual(len(k["dropped"]), 1)

    def test_the_shipped_allow_file(self):
        text = self.ALLOW.read_text(encoding="utf-8")
        names = L.parse_allow_list(text)
        self.assertGreaterEqual(len(names), 8)
        for must in ("D1_GROUND_CAST_INLINE", "D1_CAST_OUT_GUARD", "D1_STALE_NODE_GUARD", "D1_HANDLE_UNHOOK_GUARD", "D1_DEVICE_ORDERS_ALL"):
            self.assertIn(must, names)
        lines = [ln for ln in text.splitlines() if ln.strip() and not ln.startswith("#")]
        self.assertEqual(len(lines), len(names))                   # every name line parsed, none ignored
        for ln in lines:
            self.assertIn("# ", ln, ln)                              # each carries its reason
        for n in names:
            self.assertRegex(n, r"D1_[A-Z0-9_]{1,60}")
            self.assertFalse(n.startswith("D1_LAUNCHER_"), n)
            self.assertIsNone(L.knob_key_problem(n), n)
            for w in self.BANNED:
                self.assertNotIn(w, n, n)
            self.assertFalse(n.endswith("_OUT"), n)                  # "OUT" as a word is a file output (CAST_OUT_GUARD is a guard)


class Misc(unittest.TestCase):
    def test_versions_are_ascii_digits_only(self):
        self.assertEqual(L.parse_version("0.1.9"), (0, 1, 9))
        self.assertIsNone(L.parse_version("\u0661.2.3"))           # an Arabic-Indic digit

    def test_the_knobs_fetch_is_held_to_three_seconds(self):
        import threading as _th
        import time as _t
        saved = (L._fetch_client_knobs_text, L.KNOBS_TIMEOUT)
        L.KNOBS_TIMEOUT = 0.3
        # The slow fetch answers only once the test lets it, after the timeout has been checked: a fixed sleep could
        # end first on a stalled CI runner and make the late answer look on time.
        release = _th.Event()
        L._fetch_client_knobs_text = lambda url: (release.wait(30), "late")[1]
        try:
            began = _t.monotonic()
            self.assertEqual(L.fetch_client_knobs_text("https://example.invalid/k"), "")
            self.assertLess(_t.monotonic() - began, 1.5)
            release.set()
            L._fetch_client_knobs_text = lambda url: "quick"
            self.assertEqual(L.fetch_client_knobs_text("https://example.invalid/k"), "quick")
            self.assertEqual(L.fetch_client_knobs_text(""), "")
        finally:
            release.set()
            L._fetch_client_knobs_text, L.KNOBS_TIMEOUT = saved


class SwapJournal(unittest.TestCase):
    launchers = (L, load(ROOT / "native" / "launcher" / "d1-native-launcher.py"))
    rels = ("a", "bin/new", "bin/old", "z")
    original = {"a": b"old a", "bin/old": b"old tool"}
    version = "0.1.9"

    class Crash(BaseException):                       # leave the journal for the next start
        pass

    def prepare(self, root, launcher):
        upd = root / ".update"
        tree, backup = upd / self.version / "tree", upd / ("backup-" + self.version)
        backup.mkdir(parents=True)
        for rel in self.rels:
            (tree / rel).parent.mkdir(parents=True, exist_ok=True)
            (tree / rel).write_bytes(b"new " + rel.encode())
            if rel in self.original:
                (root / rel).parent.mkdir(parents=True, exist_ok=True)
                (root / rel).write_bytes(self.original[rel])
        moves = launcher.plan_swap(self.rels, lambda rel: "file" if rel in self.original else "no")
        return moves, tree, backup, upd / "swap-journal.json"

    def check_restored(self, root, tree, backup, journal):
        self.assertFalse(journal.exists())
        for rel in self.rels:
            self.assertEqual((tree / rel).read_bytes(), b"new " + rel.encode())
            self.assertFalse((backup / rel).exists())
            if rel in self.original:
                self.assertEqual((root / rel).read_bytes(), self.original[rel])
            else:
                self.assertFalse((root / rel).exists())

    def test_one_atomic_journal_before_the_first_move(self):
        for launcher in self.launchers:
            with self.subTest(launcher=launcher.__file__), tempfile.TemporaryDirectory() as t:
                root = Path(t)
                moves, tree, backup, journal = self.prepare(root, launcher)
                published = []
                replace = os.replace

                def publish(src, dst):
                    replace(src, dst)
                    if dst == journal:
                        published.append(json.loads(journal.read_text()))
                    else:
                        self.assertEqual(len(published), 1)

                with patch.object(os, "replace", publish):
                    launcher.run_swap(moves, root, tree, backup, journal, self.version)
                self.assertEqual(len(published), 1)
                # Older readers blindly undo the indicated prefix. Never uninstall an untouched original.
                self.assertEqual(published[0]["moves"], [["backup", "a"], ["install", "bin/new"], ["backup", "bin/old"], ["install", "z"]])
                self.assertEqual(published[0]["done"], len(self.rels))
                self.assertFalse(journal.exists())
                for rel in self.rels:
                    self.assertEqual((root / rel).read_bytes(), b"new " + rel.encode())
                for rel, data in self.original.items():
                    self.assertEqual((backup / rel).read_bytes(), data)

    def test_failure_or_crash_on_either_side_of_each_rename(self):
        for launcher, after, failure in product(self.launchers, (False, True), (OSError, self.Crash)):
            for i in range(len(self.original) + len(self.rels)):
                with self.subTest(launcher=launcher.__file__, move=i, after=after, failure=failure), tempfile.TemporaryDirectory() as t:
                    root = Path(t)
                    moves, tree, backup, journal = self.prepare(root, launcher)
                    move = launcher._move

                    def interrupt(kind, rel, *args):
                        if [kind, rel] == moves[i]:
                            if after:
                                move(kind, rel, *args)
                            raise failure()
                        move(kind, rel, *args)

                    with patch.object(launcher, "_move", interrupt):
                        with self.assertRaises(self.Crash if failure is self.Crash else launcher.UpdateError):
                            launcher.run_swap(moves, root, tree, backup, journal, self.version)
                    if failure is self.Crash:
                        self.assertEqual(launcher.recover_interrupted(root), self.version)
                    self.check_restored(root, tree, backup, journal)
                    self.assertEqual(launcher.recover_interrupted(root), "")

    def test_old_progress_journal_includes_one_possible_rename_in_flight(self):
        for launcher, done, in_flight in product(self.launchers, range(len(self.original) + len(self.rels) + 1), (0, 1)):
            with self.subTest(launcher=launcher.__file__, done=done, in_flight=in_flight), tempfile.TemporaryDirectory() as t:
                root = Path(t)
                moves, tree, backup, journal = self.prepare(root, launcher)
                journal.write_text(json.dumps(dict(moves=moves, done=done, new=str(tree), backup=str(backup), version=self.version)))
                for kind, rel in moves[:done + in_flight]:
                    launcher._move(kind, rel, root, tree, backup)
                self.assertEqual(launcher.recover_interrupted(root), self.version)
                self.check_restored(root, tree, backup, journal)

    def test_invalid_move_rejects_the_whole_journal_before_undoing_anything(self):
        for launcher, bad in product(self.launchers, (["other", "a"], ["install"], ["backup", 3], ["install", "../user"])):
            with self.subTest(launcher=launcher.__file__, bad=bad), tempfile.TemporaryDirectory() as t:
                root = Path(t)
                moves, tree, backup, journal = self.prepare(root, launcher)
                journal.write_text(json.dumps(dict(moves=[bad, moves[-1]], done=2, new=str(tree), backup=str(backup), version=self.version)))
                with patch.object(launcher, "rollback") as rollback:
                    self.assertEqual(launcher.recover_interrupted(root), "")
                    rollback.assert_not_called()
                self.check_restored(root, tree, backup, journal)


class StagedUpdates(unittest.TestCase):
    def make(self, root, tag, zip_bytes=b"zip", release="0.1.9", ready=True, exe_ok=True):
        v = L.parse_release_tag(tag)
        work = Path(root) / L.STAGING / tag
        (work / "tree" / "bin").mkdir(parents=True)
        (work / L.linux_zip_names(v)[0]).write_bytes(zip_bytes)
        (work / "tree" / "RELEASE.txt").write_text(f"tester release {release}\n")
        (work / "tree" / "bin" / "tool").write_bytes(b"tool")
        sums = "".join(f"{hashlib.sha256((work / 'tree' / r).read_bytes()).hexdigest()}  {r}\n" for r in ("RELEASE.txt", "bin/tool"))
        (work / "tree" / "SHA256SUMS.txt").write_text(sums)
        if ready:
            L.write_ready(root, {"tag": tag, "dir": f"{L.STAGING}/{tag}", "sha256": hashlib.sha256(zip_bytes).hexdigest()})
        return work

    def test_ready_json(self):
        good = json.dumps({"tag": "v0.1.9", "dir": "update-staging/v0.1.9", "sha256": "a" * 64})
        self.assertEqual(L.parse_ready(good)["tag"], "v0.1.9")
        for bad in ("", "x", "{}", json.dumps({"tag": "v0.1.9-T", "dir": "update-staging/v0.1.9-T", "sha256": "a" * 64}),
                    json.dumps({"tag": "v0.1.9", "dir": "../evil", "sha256": "a" * 64}),
                    json.dumps({"tag": "v0.1.9", "dir": "update-staging/v0.1.9", "sha256": "abc"})):
            self.assertIsNone(L.parse_ready(bad), bad)

    def test_decision_order_verify_only_when_newer(self):
        asked = []
        verify = lambda r: asked.append(r) or ""
        mk = lambda tag: json.dumps({"tag": tag, "dir": f"update-staging/{tag}", "sha256": "b" * 64})
        inst = (0, 1, 8)
        self.assertEqual(L.decide_staged("", False, inst, verify)[0], "none")
        self.assertEqual(L.decide_staged("", True, inst, verify)[0], "discard")
        self.assertEqual(L.decide_staged("junk", True, inst, verify)[0], "discard")
        self.assertEqual(L.decide_staged(mk("v0.1.8"), True, inst, verify)[0], "discard")
        self.assertEqual(L.decide_staged(mk("v0.1.7"), True, inst, verify)[0], "discard")
        self.assertEqual(asked, [])
        self.assertEqual(L.decide_staged(mk("v0.1.9"), True, inst, verify)[0], "apply")
        self.assertEqual(len(asked), 1)
        self.assertEqual(L.decide_staged(mk("v0.1.9"), True, inst, lambda r: "bad files")[::2], ("discard", "bad files"))

    def test_a_verified_staging_is_kept_and_a_failed_one_is_discarded(self):
        with tempfile.TemporaryDirectory() as t:
            self.assertIsNone(L.check_staged(t, (0, 1, 8)))                       # nothing staged
            self.make(t, "v0.1.9")
            self.assertEqual(L.check_staged(t, (0, 1, 8))["tag"], "v0.1.9")
            self.assertTrue((Path(t) / L.STAGING / "v0.1.9" / "tree" / "RELEASE.txt").exists())   # checking changes nothing
            self.assertIsNone(L.check_staged(t, (0, 1, 9)))                       # caught up: dropped
            self.assertFalse((Path(t) / L.STAGING).exists())
            work = self.make(t, "v0.1.9")
            (work / L.linux_zip_names((0, 1, 9))[0]).write_bytes(b"tampered")    # the zip changed after the check
            said = []
            self.assertIsNone(L.check_staged(t, (0, 1, 8), said.append))
            self.assertFalse((Path(t) / L.STAGING).exists())
            self.assertTrue(said and "discarded" in said[0])
            work = self.make(t, "v0.1.9")
            (work / "tree" / "bin" / "tool").write_bytes(b"changed")             # the unpacked files no longer match the release's sums
            self.assertIsNone(L.check_staged(t, (0, 1, 8)))
            self.assertFalse((Path(t) / L.STAGING).exists())
            self.make(t, "v0.1.9", release="0.1.7")                               # the tree says another version
            self.assertIsNone(L.check_staged(t, (0, 1, 8)))
            self.make(t, "v0.1.9", ready=False)                                   # an unfinished download: no ready.json
            self.assertIsNone(L.check_staged(t, (0, 1, 8)))
            self.assertFalse((Path(t) / L.STAGING).exists())

    def test_staged_files_may_not_hold_user_files_or_links(self):
        with tempfile.TemporaryDirectory() as t:
            work = self.make(t, "v0.1.9")
            (work / "tree" / "linux.env").write_text("D1_X=1")
            with self.assertRaises(L.UpdateError):
                L.tree_rels(work / "tree")
            (work / "tree" / "linux.env").unlink()
            os.symlink(work / "tree" / "RELEASE.txt", work / "tree" / "link")
            with self.assertRaises(L.UpdateError):
                L.tree_rels(work / "tree")
        for rel in ("update-staging/v0.1.9/x", "Update-Staging/ready.json", "client-knobs.cache.json", "a/client-knobs.cache.json"):
            self.assertIsNone(L.rel_path_ok(rel), rel)

    def test_apply_swaps_the_staged_release_in_and_spends_the_staging(self):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            (root / "RELEASE.txt").write_text("tester release 0.1.8\n")
            (root / "bin").mkdir()
            (root / "bin" / "tool").write_bytes(b"old")
            (root / "linux.env").write_text("mine")
            self.make(t, "v0.1.9")
            ready = L.check_staged(t, (0, 1, 8))
            L.apply_staged(root, ready)
            self.assertEqual((root / "bin" / "tool").read_bytes(), b"tool")
            self.assertEqual(L.installed_version(root), (0, 1, 9))
            self.assertEqual((root / "linux.env").read_text(), "mine")
            self.assertFalse((root / L.STAGING).exists())
            self.assertEqual((root / ".update" / "backup-0.1.9" / "bin" / "tool").read_bytes(), b"old")

    def test_failed_rollback_keeps_the_backup_for_the_next_start(self):
        for launcher in SwapJournal.launchers:
            with self.subTest(launcher=launcher.__file__), tempfile.TemporaryDirectory() as t:
                root = Path(t)
                (root / "RELEASE.txt").write_text("tester release 0.1.8\n")
                (root / "bin").mkdir()
                (root / "bin" / "tool").write_bytes(b"old")
                self.make(root, "v0.1.9")
                ready = launcher.check_staged(root, (0, 1, 8))
                move = launcher._move

                def locked(kind, rel, *args):
                    if rel == "bin/tool" and kind in ("install", "unbackup"):
                        raise PermissionError("locked")
                    move(kind, rel, *args)

                with patch.object(launcher, "_move", locked), self.assertRaises(launcher.UpdateError):
                    launcher.apply_staged(root, ready)
                self.assertFalse((root / launcher.STAGING).exists())
                with patch.object(launcher, "stage_release") as stage, self.assertRaises(launcher.UpdateError):
                    launcher.do_update({"version": (0, 1, 9)}, root, None, None)
                stage.assert_not_called()
                self.assertEqual((root / ".update" / "backup-0.1.9" / "bin" / "tool").read_bytes(), b"old")
                self.assertEqual(launcher.recover_interrupted(root), "0.1.9")
                self.assertEqual((root / "bin" / "tool").read_bytes(), b"old")
                self.assertEqual(launcher.installed_version(root), (0, 1, 8))
                self.assertFalse((root / "SHA256SUMS.txt").exists())

    def test_no_staging_or_a_failed_update_leaves_startup_on_the_old_release(self):
        for launcher in SwapJournal.launchers:
            with self.subTest(launcher=launcher.__file__), tempfile.TemporaryDirectory() as t:
                root = Path(t)
                (root / "RELEASE.txt").write_text("tester release 0.1.8\n")
                log = []
                with patch.multiple(launcher, REL=root, read_env=lambda: {}), patch.dict(os.environ, D1_NO_UPDATE_CHECK=""):
                    self.assertFalse(launcher.apply_staged_at_start(log.append))
                    self.assertEqual(log, [])
                    self.assertFalse((root / ".update").exists())
                    self.make(root, "v0.1.9")
                    with patch.object(launcher, "_move", side_effect=PermissionError("locked")):
                        self.assertFalse(launcher.apply_staged_at_start(log.append))
                    self.assertIn("locked", log[-1])
                    self.assertFalse((root / launcher.STAGING).exists())
                    self.assertEqual(list((root / ".update").iterdir()), [])
                    self.assertEqual(launcher.installed_version(root), (0, 1, 8))

    def test_start_applies_before_anything_else_and_honours_the_off_switch(self):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            (root / "RELEASE.txt").write_text("tester release 0.1.8\n")
            (root / "bin").mkdir()
            (root / "bin" / "tool").write_bytes(b"old")
            self.make(t, "v0.1.9")
            saved = (L.REL, L.read_env)
            L.REL, L.read_env = root, lambda: {}
            os.environ["D1_NO_UPDATE_CHECK"] = "1"
            try:
                self.assertFalse(L.apply_staged_at_start(lambda s: None))
                self.assertTrue((root / L.STAGING / "ready.json").exists())       # left alone
                del os.environ["D1_NO_UPDATE_CHECK"]
                L.read_env = lambda: {"D1_USE_OWN": "1"}
                self.assertFalse(L.apply_staged_at_start(lambda s: None))
                L.read_env = lambda: {}
                self.assertTrue(L.apply_staged_at_start(lambda s: None))
                self.assertEqual((root / "bin" / "tool").read_bytes(), b"tool")
                self.assertFalse(L.apply_staged_at_start(lambda s: None))         # nothing left to apply
            finally:
                os.environ.pop("D1_NO_UPDATE_CHECK", None)
                L.REL, L.read_env = saved

    def test_a_corrupt_staging_never_stops_the_launcher_starting(self):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            (root / "RELEASE.txt").write_text("tester release 0.1.8\n")
            self.make(t, "v0.1.9")
            (root / L.STAGING / "ready.json").write_bytes(b"\xff\xfe\xfd")     # a cut-off write, not UTF-8
            self.assertIsNone(L.check_staged(t, (0, 1, 8)))
            self.assertFalse((root / L.STAGING).exists())
            self.make(t, "v0.1.9")
            saved = (L.REL, L.read_env, L.apply_staged)
            L.REL, L.read_env = root, lambda: {}

            def boom(*_):
                raise RuntimeError("anything at all")
            L.apply_staged = boom
            try:
                lines = []
                self.assertFalse(L.apply_staged_at_start(lines.append))
                self.assertFalse((root / L.STAGING).exists(), "discarded")
                self.assertIn("RuntimeError", lines[-1])
            finally:
                L.REL, L.read_env, L.apply_staged = saved

    def test_the_wait_between_looks_is_30_minutes_give_or_take_5(self):
        self.assertEqual(L.background_interval_seconds(0.5), 1800)
        self.assertEqual(L.background_interval_seconds(0.0), 1500)
        self.assertEqual(L.background_interval_seconds(1.0), 2100)
        for _ in range(200):
            self.assertTrue(1500 <= L.background_interval_seconds() <= 2100)


if __name__ == "__main__":
    unittest.main()
