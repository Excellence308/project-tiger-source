# SPDX-License-Identifier: GPL-2.0-or-later
"""The item manager's hosted mode (D1_ITEMS_HOSTED=1): one per tester session on a shared host.

Offline checks: a real server on an ephemeral port in this process, and the program started as a process
for the refusals. Nothing here needs the game, the oracle or the network."""
import builtins
import gzip
import http.client
import importlib.util
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from http.server import ThreadingHTTPServer
from pathlib import Path
from unittest import mock

REPO = Path(__file__).resolve().parents[1]
SCRIPT = REPO / "tools" / "item_manager" / "item_manager.py"
DISABLED = {"ok": False, "error": "not available on Our servers"}
HOSTED_NAMES = ("D1_STORE_DIR", "D1_STORE_CONTROL", "D1_PROFILE_PUSH_FILE", "D1_ITEM_MANAGER_DATA",
                "D1_ITEM_MANAGER_BIND", "D1_ITEM_MANAGER_PORT", "D1_ORACLE", "D1_EBOOT")


def load_item_manager():
    spec = importlib.util.spec_from_file_location("item_manager", SCRIPT)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def hosted_env(tmp, port="8777", bind="127.0.0.1"):
    """The six settings a host gives, in folders under `tmp`; the control and push files sit outside the store and data folders."""
    tmp = Path(tmp).resolve()  # the control and push files may have no link in their path
    for d in ("store", "run", "game"):
        (tmp / d).mkdir(exist_ok=True)
    for f in ("oracle", "eboot.elf"):
        (tmp / "game" / f).write_bytes(b"x")
    return {"D1_ORACLE": str(tmp / "game" / "oracle"), "D1_EBOOT": str(tmp / "game" / "eboot.elf"),
            "D1_ITEMS_HOSTED": "1", "D1_STORE_DIR": str(tmp / "store"), "D1_STORE_CONTROL": str(tmp / "run" / "store-control.txt"),
            "D1_PROFILE_PUSH_FILE": str(tmp / "run" / "profile-push.bin"), "D1_ITEM_MANAGER_DATA": str(tmp / "data"),
            "D1_ITEM_MANAGER_BIND": bind, "D1_ITEM_MANAGER_PORT": port}


def clean_env():
    """This process's environment without anything that would steer the item manager."""
    env = dict(os.environ)
    for k in list(env):
        if k.startswith(("D1_ITEM", "D1_STORE", "D1_PROFILE", "D1_RESPONDER", "D1_ORACLE", "D1_EBOOT", "D1_DIM")):
            del env[k]
    return env


def distinct_stamps():
    """time.strftime that never gives the same stamp twice (the backups are named by the second)."""
    real, count = time.strftime, iter(range(10**6))
    return lambda fmt, *a: real(fmt, *a) + f"-{next(count)}"


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def run_script(env, *args):
    return subprocess.run([sys.executable, "-I", str(SCRIPT), "--no-browser", *args], env=env, capture_output=True, text=True,
                          timeout=60, stdin=subprocess.DEVNULL)


class StartTests(unittest.TestCase):
    def test_hosted_refuses_to_start_without_each_setting(self):
        for name in HOSTED_NAMES:
            with self.subTest(missing=name), tempfile.TemporaryDirectory() as tmp:
                env = clean_env()
                env.update(hosted_env(tmp, port=str(free_port())))
                del env[name]
                r = run_script(env)
                self.assertNotEqual(r.returncode, 0)
                self.assertIn(name, r.stderr)
                self.assertEqual(len(r.stderr.strip().splitlines()), 1, r.stderr)

    def test_hosted_refuses_invalid_settings(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = hosted_env(tmp, port=str(free_port()))
            cases = {
                "D1_STORE_DIR": str(Path(tmp) / "missing"),
                "D1_STORE_CONTROL": str(Path(tmp) / "nowhere" / "control.txt"),
                "D1_PROFILE_PUSH_FILE": base["D1_STORE_CONTROL"],
                "D1_ITEM_MANAGER_PORT": "70000",
                "D1_ITEM_MANAGER_DATA": "relative-data",
                "D1_ORACLE": str(Path(tmp) / "game" / "missing"),
                "D1_EBOOT": "relative-eboot",
            }
            for name, value in cases.items():
                with self.subTest(name=name):
                    env = clean_env()
                    env.update(base)
                    env[name] = value
                    r = run_script(env)
                    self.assertNotEqual(r.returncode, 0)
                    self.assertEqual(len(r.stderr.strip().splitlines()), 1, r.stderr)
            self.assertFalse((Path(tmp) / "data").exists(), "a refused start creates nothing")

    def test_bad_bind_refuses_in_every_mode(self):
        for value in ("0.0.0.0", "localhost", "::1", "10.0.0.1", "128.0.0.1", "127.0.0.1/8", " 127.0.0.1", "", "127.1", "1.2.3"):
            for hosted in (False, True):
                with self.subTest(bind=value, hosted=hosted), tempfile.TemporaryDirectory() as tmp:
                    env = clean_env()
                    if hosted:
                        env.update(hosted_env(tmp, port=str(free_port())))
                    env["D1_ITEM_MANAGER_BIND"] = value
                    r = run_script(env)
                    self.assertNotEqual(r.returncode, 0)
                    self.assertIn("D1_ITEM_MANAGER_BIND", r.stderr)
                    self.assertNotIn("Traceback", r.stderr)

    def test_bind_address_accepts_loopback_only(self):
        im = load_item_manager()
        with mock.patch.dict(os.environ, clean_env(), clear=True):
            self.assertEqual(im.bind_address(), "127.0.0.1")
            for ok in ("127.0.0.1", "127.0.0.2", "127.255.255.254"):
                with mock.patch.dict(os.environ, {"D1_ITEM_MANAGER_BIND": ok}):
                    self.assertEqual(im.bind_address(), ok)

    def test_hosted_start_serves_on_the_bind_address_and_reports_hosted(self):
        port = free_port()
        with tempfile.TemporaryDirectory() as tmp:
            env = clean_env()
            env.update(hosted_env(tmp, port=str(port), bind="127.0.0.2"))
            p = subprocess.Popen([sys.executable, "-I", str(SCRIPT), "--no-browser"], env=env, stdout=subprocess.DEVNULL,
                                 stderr=subprocess.PIPE, stdin=subprocess.DEVNULL)
            try:
                status = None
                for _ in range(100):
                    if p.poll() is not None:
                        break
                    try:
                        c = http.client.HTTPConnection("127.0.0.2", port, timeout=5)
                        c.request("GET", "/api/status", headers={"Host": f"127.0.0.1:{port}"})
                        status = json.loads(c.getresponse().read())
                        break
                    except OSError:
                        time.sleep(0.3)
                self.assertIsNotNone(status, "did not start: " + (p.stderr.read().decode() if p.poll() is not None else ""))
                self.assertIs(status["hosted"], True)
                self.assertEqual(set(status["disabled"]), {"names-download", "icons", "player-name", "clan"})
                # the bind address is not an allowed Host
                c = http.client.HTTPConnection("127.0.0.2", port, timeout=5)
                c.request("GET", "/api/status", headers={"Host": f"127.0.0.2:{port}"})
                self.assertEqual(c.getresponse().status, 403)
                self.assertTrue((Path(tmp) / "data").is_dir(), "the data folder is created")
            finally:
                p.terminate()
                p.wait(timeout=20)
                p.stderr.close()


class ServerCase(unittest.TestCase):
    """A hosted (or default) item manager in this process, on an ephemeral port."""
    hosted = True

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(os.path.realpath(self.tmp.name))  # the long name: Windows temp folders have a short one too
        env = clean_env()
        if self.hosted:
            env.update(hosted_env(self.root))
        else:
            env["D1_ITEM_MANAGER_DATA"] = str(self.root / "data")
            env["D1_STORE_DIR"] = str(self.root / "store")
            (self.root / "store").mkdir()
        patcher = mock.patch.dict(os.environ, env, clear=True)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.im = load_item_manager()
        self.store = self.root / "store"
        (self.root / "data").mkdir(exist_ok=True)
        os.makedirs(self.im.WORK, exist_ok=True)
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), self.im.Handler)
        threading.Thread(target=self.server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        self.port = self.server.server_port
        p = mock.patch.object(self.im, "PORT", self.port)
        p.start()
        self.addCleanup(p.stop)

    def call(self, method, path, body=None, headers=None, raw=None):
        h = {"Host": f"127.0.0.1:{self.port}"}
        if method == "POST":
            h["Content-Type"] = "application/json"
        h.update(headers or {})
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=20)
        try:
            data = raw if raw is not None else (None if body is None else json.dumps(body).encode())
            c.request(method, path, body=data, headers=h)
            r = c.getresponse()
            payload = r.read()
            try:
                return r.status, json.loads(payload)
            except ValueError:
                return r.status, payload
        finally:
            c.close()

    def account(self, characters=None):
        rec = {"revision": 1, "characters": characters if characters is not None else {"c1": {}}}
        (self.store / "account-d100000000000001.json").write_text(json.dumps(rec), encoding="utf-8")


class HostedItemTests(ServerCase):
    def catalog(self, *encodings, status=200):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=20)
        try:
            c.putrequest("GET", "/api/items", skip_accept_encoding=True)
            for value in encodings:
                c.putheader("Accept-Encoding", value)
            c.endheaders()
            r = c.getresponse()
            body = r.read()
            self.assertEqual(r.status, status)
            self.assertEqual(r.getheader("Vary"), "Accept-Encoding")
            self.assertEqual(r.getheader("Cache-Control"), "no-store")
            self.assertEqual(r.getheader("Content-Type"), "application/json")
            self.assertEqual(r.getheader("Content-Length"), str(len(body)))
            return r.getheader("Content-Encoding"), body
        finally:
            c.close()

    def test_items_negotiate_the_same_sorted_json(self):
        a = dict(bucket=None, tier=3, name="A", icon_file="")
        b = dict(bucket=1, tier=1, name="Blå", icon_file="b.png", banner_file="banner.png")
        self.im.ITEMS.update({1: a, 2: b})
        expected = json.dumps([dict(b, icon="b.png", banner="banner.png"), dict(a, icon="", banner="")]).encode()
        for fields in ((), ("",), ("identity",), ("br, notgzip",), ("gzip;q=0, *",), ("gzip; q=0.2, identity;q=0.7",),
                       ("gzip;q=invalid",), ("*;q=0, identity",), ("gzip;q=0.000", "gzip")):
            self.assertEqual(self.catalog(*fields), (None, expected), fields)
        for fields in (("gzip, deflate, br",), ("br", "GZip; Q=0.5"), ("x-gzip",), ("*",), ("*;q=0, gzip",)):
            encoding, body = self.catalog(*fields)
            self.assertEqual(encoding, "gzip", fields)
            self.assertEqual(gzip.decompress(body), expected)
        for field in ("*;q=0", "identity;q=0, gzip;q=0", "br, identity;q=0"):
            self.assertEqual(self.catalog(field, status=406), (None, b""))

    def test_only_items_are_compressed(self):
        with mock.patch.object(self.im, "guardian", return_value={"name": "private"}):
            self.assertEqual(self.call("GET", "/api/guardian", headers={"Accept-Encoding": "gzip"}), (200, {"name": "private"}))

    def test_reload_publishes_a_whole_catalog_and_replaces_the_compressed_copy(self):
        old = dict(bucket=1, tier=1, name="old", icon_file="")
        self.im.ITEMS[1] = old
        before = self.catalog("identity")

        def load():
            # A reader arriving while the new names are loading still gets the whole old list.
            self.assertEqual(self.catalog("identity"), before)
            self.assertEqual(gzip.decompress(self.catalog("gzip")[1]), before[1])
            return {1: dict(old, name="new")}

        with mock.patch.object(self.im, "load_items", load), mock.patch.object(gzip, "compress", wraps=gzip.compress) as compress:
            self.catalog("gzip")
            self.im.reload_items()
            after = self.catalog("identity")[1]
            self.assertEqual(json.loads(after)[0]["name"], "new")
            self.assertEqual(gzip.decompress(self.catalog("gzip")[1]), after)
            self.assertEqual(compress.call_count, 2)

    def test_dropped_connection_does_not_trigger_a_second_write(self):
        with mock.patch.object(self.im.Handler, "_send", side_effect=BrokenPipeError) as send:
            with self.assertRaises(ConnectionResetError):
                self.catalog("gzip")
            send.assert_called_once()
        self.assertEqual(gzip.decompress(self.catalog("gzip")[1]), b"[]")


class HostedServerTests(ServerCase):
    def test_host_and_origin_checks(self):
        port = self.port
        self.assertEqual(self.call("GET", "/api/status")[0], 200)
        self.assertEqual(self.call("GET", "/api/status", headers={"Host": f"localhost:{port}"})[0], 200)
        for host in ("evil.example:%d" % port, f"127.0.0.2:{port}", "127.0.0.1", ""):
            self.assertEqual(self.call("GET", "/api/status", headers={"Host": host})[0], 403, host)
            self.assertEqual(self.call("POST", "/api/select", {}, headers={"Host": host})[0], 403, host)
        self.assertEqual(self.call("POST", "/api/select", {})[0], 200)
        self.assertEqual(self.call("POST", "/api/select", {}, headers={"Origin": f"http://127.0.0.1:{port}"})[0], 200)
        self.assertEqual(self.call("POST", "/api/select", {}, headers={"Origin": f"http://localhost:{port}"})[0], 200)
        for origin in ("http://evil.example", f"http://127.0.0.2:{port}", f"https://127.0.0.1:{port}", "null", f"http://127.0.0.1:{port + 1}"):
            self.assertEqual(self.call("POST", "/api/select", {}, headers={"Origin": origin})[0], 403, origin)
        # every other state-changing method: the same checks, and nothing done
        for method in ("PUT", "PATCH", "DELETE"):
            self.assertEqual(self.call(method, "/api/keep", {}, headers={"Origin": "http://evil.example"})[0], 403)
            self.assertEqual(self.call(method, "/api/keep", {}, headers={"Origin": f"http://127.0.0.1:{port}"})[0], 405)
        self.assertFalse((self.root / "data" / "saved-guardian").exists())

    def test_host_may_carry_the_relay_clients_local_port(self):
        """The browser's Host is 127.0.0.1:<the relay client's port>, not the port this server listens on."""
        other = self.port + 1 if self.port < 65535 else self.port - 1
        for host in (f"127.0.0.1:{other}", f"localhost:{other}", "127.0.0.1:1", "localhost:65535"):
            self.assertEqual(self.call("GET", "/api/status", headers={"Host": host})[0], 200, host)
            self.assertEqual(self.call("POST", "/api/select", {}, headers={"Host": host})[0], 200, host)
        # an Origin must carry the port of the request's own Host
        host = f"127.0.0.1:{other}"
        for origin in (f"http://127.0.0.1:{other}", f"http://localhost:{other}"):
            self.assertEqual(self.call("POST", "/api/select", {}, headers={"Host": host, "Origin": origin})[0], 200, origin)
        for origin in (f"http://127.0.0.1:{self.port}", f"http://127.0.0.1:{other + 1}", f"https://127.0.0.1:{other}", "http://evil.example",
                       f"http://127.0.0.1.evil.example:{other}", "null"):
            self.assertEqual(self.call("POST", "/api/select", {}, headers={"Host": host, "Origin": origin})[0], 403, origin)
            self.assertEqual(self.call("PUT", "/api/keep", {}, headers={"Host": host, "Origin": origin})[0], 403, origin)
        self.assertEqual(self.call("PUT", "/api/keep", {}, headers={"Host": host, "Origin": f"http://127.0.0.1:{other}"})[0], 405)

    def test_host_names_that_are_not_exactly_the_two_are_refused(self):
        for host in ("127.0.0.1.evil.example:8777", "localhost.evil.example:8777", "evil.example:8777", "127.0.0.1", "localhost", "127.0.0.1:",
                     "127.0.0.1:0", "127.0.0.1:65536", "127.0.0.1:099", "127.0.0.1:123456", "127.0.0.1:80a", "127.0.0.1.:8777", "localhost.:8777",
                     "[::1]:8777", "::1", "127.0.0.2:8777", "0.0.0.0:8777", "LOCALHOST:8777", "user@127.0.0.1:8777", ""):
            self.assertEqual(self.call("GET", "/api/status", headers={"Host": host})[0], 403, repr(host))
            self.assertEqual(self.call("POST", "/api/select", {}, headers={"Host": host})[0], 403, repr(host))

    def raw_answer(self, method, headers, body):
        """The whole answer to a request, read a moment after the server is done with the connection."""
        with socket.create_connection(("127.0.0.1", self.port), timeout=20) as s:
            s.sendall(f"{method} /api/select HTTP/1.1\r\n{headers}\r\n".encode() + body)
            time.sleep(0.3)
            got = b""
            while part := s.recv(65536):
                got += part
            return got

    def test_a_refused_request_is_read_so_its_answer_arrives(self):
        """A connection closed with the body unread is reset, and the client can lose the answer (seen on Windows)."""
        left, finish = [], self.im.Handler.finish

        def look(handler):
            handler.connection.setblocking(False)
            try:
                left.append(len(handler.rfile.read1(65536) or b""))
            except OSError:
                left.append(0)
            handler.connection.setblocking(True)
            finish(handler)

        patcher = mock.patch.object(self.im.Handler, "finish", look)
        patcher.start()
        self.addCleanup(patcher.stop)
        body = b"x" * 4096
        here = f"Host: 127.0.0.1:{self.port}\r\nContent-Length: {len(body)}\r\n"
        for method, headers, code in (("POST", f"Host: evil.example\r\nContent-Length: {len(body)}\r\n", 403),
                                      ("POST", here + "Content-Type: text/plain\r\n", 415), ("PUT", here, 405)):
            got = self.raw_answer(method, headers, body)
            self.assertIn(f" {code} ".encode(), got.split(b"\r\n")[0])
            self.assertTrue(got.endswith(b"}"), "the whole answer")
        self.assertEqual(left, [0, 0, 0], "nothing is left unread when the connection closes")

    def test_a_refused_request_that_sends_no_body_is_answered_soon(self):
        start = time.monotonic()
        self.assertIn(b" 403 ", self.raw_answer("POST", "Host: evil.example\r\nContent-Length: 50\r\n", b""))
        self.assertLess(time.monotonic() - start, 5)

    def test_a_post_must_be_json_in_hosted_mode(self):
        for ctype in ("text/plain", "application/x-www-form-urlencoded", "multipart/form-data; boundary=x", "", "application/jsonx", "text/json"):
            h = {"Content-Type": ctype} if ctype else {"Content-Type": ""}
            self.assertEqual(self.call("POST", "/api/select", raw=b"{}", headers=h)[0], 415, ctype)
        for ctype in ("application/json", "Application/JSON", "application/json; charset=utf-8", " application/json ;charset=UTF-8"):
            self.assertEqual(self.call("POST", "/api/select", {}, headers={"Content-Type": ctype})[0], 200, ctype)
        # Host and Origin are checked first
        self.assertEqual(self.call("POST", "/api/select", raw=b"{}", headers={"Content-Type": "text/plain", "Origin": "http://evil.example"})[0], 403)

    def test_a_missing_host_header_is_refused(self):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=20)
        try:
            c.putrequest("GET", "/api/status", skip_host=True)
            c.endheaders()
            self.assertEqual(c.getresponse().status, 403)
        finally:
            c.close()

    def test_status_lists_what_is_off(self):
        status = self.call("GET", "/api/status")[1]
        self.assertIs(status["hosted"], True)
        self.assertEqual(sorted(status["disabled"]), ["clan", "icons", "names-download", "player-name"])

    def test_disabled_routes_answer_403_json(self):
        for path in ("/icon/abc.png", "/icon/", "/icon/..%2f..%2fsecret.png", "/icon/../../x"):
            self.assertEqual(self.call("GET", path), (403, DISABLED), path)
        self.account()
        before = (self.store / "account-d100000000000001.json").read_bytes()
        for path in ("/api/names/fetch", "/api/player-name", "/api/name"):
            self.assertEqual(self.call("POST", path, {"name": "Someone", "clan": "X"}), (403, DISABLED), path)
            self.assertEqual(self.call("POST", path, raw=b"not json"), (403, DISABLED), path)
        self.assertEqual((self.store / "account-d100000000000001.json").read_bytes(), before, "the store file is the responder's")
        self.assertFalse((self.store / "guardian-name.json").exists())
        self.assertEqual(self.im.apply_clan(), (False, "not available on Our servers"))
        with self.assertRaises(self.im.Refused):
            self.im.set_name("Clan", "CL")
        self.assertEqual(self.im.get_player_name(), "")
        with self.assertRaises(self.im.Refused):
            self.im.set_player_name("Someone")

    def test_restore_refuses_every_name_that_is_not_a_saved_file(self):
        guardians = self.store / "guardians"
        guardians.mkdir()
        (guardians / "1700000000-before-swap.json").write_text("{}", encoding="utf-8")
        (self.root / "outside.json").write_text("{}", encoding="utf-8")
        (self.store / "account-d100000000000001.json").write_text("{}", encoding="utf-8")
        bad = ["..", ".", "../account-d100000000000001.json", "../../outside.json", "..\\..\\outside.json", "a/b.json",
               "/etc/passwd", str(self.root / "outside.json"), "", None, 5, ["x.json"], {"a": 1}, "missing.json", "x.json\x00",
               ".hidden.json", "1700000000-before-swap.json/"]
        try:
            os.symlink(self.root / "outside.json", guardians / "9-link.json")
            bad.append("9-link.json")
        except (OSError, NotImplementedError):
            pass
        for name in bad:
            code, r = self.call("POST", "/api/guardians/restore", {"file": name})
            self.assertEqual(code, 200 if isinstance(name, str) else 400, name)
            self.assertIs(r.get("ok", False), False, (name, r))
            self.assertFalse((self.store / "guardian-swap.json").exists(), name)
        code, r = self.call("POST", "/api/guardians/restore", {"file": "1700000000-before-swap.json"})
        self.assertEqual((code, r.get("ok")), (200, True), r)
        self.assertEqual(json.loads((self.store / "guardian-swap.json").read_text(encoding="utf-8")),
                         {"file": "1700000000-before-swap.json"})

    def test_select_refuses_names_the_store_does_not_have(self):
        self.account({"c1": {}, "Hunter-2": {}})
        for key in ("../c1", "..", "c1/", "nobody", 5, ["c1"], {"k": 1}, "x" * 200, "c1\x00"):
            code, r = self.call("POST", "/api/select", {"key": key})
            self.assertIs(r.get("ok", False), False, (key, r))
            self.assertIsNone(self.im.SELECTED["key"])
        self.assertEqual(self.call("POST", "/api/select", {"key": "hunter-2"})[1], {"ok": True, "selected": "hunter-2"})
        self.assertEqual(self.call("POST", "/api/select", {"key": ""})[1], {"ok": True, "selected": None})

    def test_body_cap(self):
        cap = 256 * 1024
        self.assertEqual(cap, self.im.MAX_BODY)
        fits = b" " * (cap - 2) + b"{}"
        self.assertEqual(self.call("POST", "/api/select", raw=fits)[0], 200)
        code, r = self.call("POST", "/api/select", raw=fits + b" ")
        self.assertEqual((code, r["error"]), (413, "request too large"))
        self.assertEqual(self.call("POST", "/api/select", raw=b" " * (3 * cap))[0], 413)
        self.assertEqual(self.call("POST", "/api/select", raw=b"{}", headers={"Origin": "http://evil.example"})[0], 403)
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        c.putrequest("POST", "/api/select", skip_host=True)
        c.putheader("Host", f"127.0.0.1:{self.port}")
        c.putheader("Content-Type", "application/json")
        c.putheader("Content-Length", "-5")
        c.endheaders()
        self.assertEqual(c.getresponse().status, 400)
        c.close()

    def test_responder_running_is_the_alive_file(self):
        im = self.im
        with mock.patch.object(im, "_proc_responder", side_effect=AssertionError("/proc scanned")), \
                mock.patch.object(im.subprocess, "run", side_effect=AssertionError("a process started")):
            self.assertTrue(im.responder_running(), "no alive file named: running as long as this runs")
            alive = self.root / "run" / "alive"
            with mock.patch.dict(os.environ, {"D1_RESPONDER_ALIVE_FILE": str(alive)}):
                self.assertFalse(im.responder_running())
                self.assertFalse(im.servers_may_run())
                alive.write_text("", encoding="utf-8")
                self.assertTrue(im.responder_running())

    def test_nothing_is_looked_for_and_nothing_connects(self):
        im = self.im
        staging = self.root / "data" / "staging" / "run1"
        staging.mkdir(parents=True)
        (staging / "server.env").write_text("D1_STORE_CONTROL=/elsewhere/c\nD1_PROFILE_PUSH_FILE=/elsewhere/p\n"
                                            "D1_ORACLE=/elsewhere/oracle\nD1_STORE=1\n", encoding="utf-8")
        import icon_net
        import manifest_fetch
        boom = AssertionError("a network helper was called")
        real_connect = socket.socket.connect

        def only_loopback(sock, address):
            if not (isinstance(address, tuple) and str(address[0]).startswith("127.")):
                raise AssertionError(f"connect to {address}")
            return real_connect(sock, address)
        real_create, real_info = socket.create_connection, socket.getaddrinfo

        def create_loopback(address, *a, **k):
            if not str(address[0]).startswith("127."):
                raise AssertionError(f"create_connection to {address}")
            return real_create(address, *a, **k)

        def info_loopback(host, *a, **k):
            if host not in ("127.0.0.1", None):
                raise AssertionError(f"name lookup of {host}")
            return real_info(host, *a, **k)
        patches = [mock.patch.object(manifest_fetch, "fetch", side_effect=boom),
                   mock.patch.object(icon_net, "real_address", side_effect=boom),
                   mock.patch.object(icon_net, "Connection", side_effect=boom),
                   mock.patch.object(icon_net, "get_icon", side_effect=boom),
                   mock.patch.object(socket, "create_connection", create_loopback),
                   mock.patch.object(socket, "getaddrinfo", info_loopback),
                   mock.patch.object(socket.socket, "connect", only_loopback),
                   mock.patch.object(im, "_discover_run_files", side_effect=AssertionError("run folder looked for")),
                   mock.patch.object(im, "_find_run", side_effect=AssertionError("run folder looked for"))]
        for p in patches:
            p.start()
            self.addCleanup(p.stop)
        self.assertEqual(os.path.realpath(im._store_dir()), os.path.realpath(self.store))  # short and long Windows names
        self.assertEqual(im._control_path(), str(self.root / "run" / "store-control.txt"))
        self.assertEqual(im._push_path(), str(self.root / "run" / "profile-push.bin"))
        self.assertNotEqual(im._oracle_path(), "/elsewhere/oracle")
        self.assertEqual(im._eboot_choice()[1] == "run D1_EBOOT", False)
        self.assertTrue(im.session_has_store())
        self.assertFalse(im.ensure_names(say=lambda *_: None))
        self.assertIn("Our servers", im.NAMES_STATUS["message"])
        self.assertFalse(im.lazy_icon("0123abcd.png"))
        for method, path in (("GET", "/icon/0123abcd.png"), ("POST", "/api/names/fetch"), ("POST", "/api/player-name"),
                             ("GET", "/api/items"), ("GET", "/api/status")):
            self.assertIn(self.call(method, path, {} if method == "POST" else None)[0], (200, 403), path)
        self.assertEqual(self.call("GET", "/icon/0123abcd.png")[0], 403)

    def test_confinement_check(self):
        im = self.im
        for ok in (self.store / "account-x.json", self.root / "data" / "work" / "a.bin", self.root / "data" / "new" / "deeper" / "f",
                   self.root / "run" / "store-control.txt", self.root / "run" / "profile-push.bin",
                   self.root / "run" / "profile-push.bin.tmp", self.root / "run" / "profile-push.item", self.root / "run" / "profile-push.soid"):
            self.assertEqual(im.W(str(ok)), str(ok))
        for bad in (self.root / "elsewhere.txt", self.store / ".." / "elsewhere.txt", self.root / "data" / ".." / ".." / "x",
                    self.root / "run" / "other.txt", self.root / "run" / "profile-push.bin.prev", self.root / "run" / "profile-push.evil",
                    Path(self.tmp.name).parent / "x", self.root / "storeX" / "f", self.root / "dataX"):
            with self.assertRaises(im.Refused, msg=str(bad)):
                im.W(str(bad))
        outside = self.root / "outside"
        outside.mkdir()
        try:
            os.symlink(outside, self.store / "linkdir")
            os.symlink(outside / "f", self.root / "data" / "linkfile")
            os.symlink(outside / "f", self.root / "run" / "profile-push.item")
        except (OSError, NotImplementedError):
            self.skipTest("symbolic links cannot be made here")
        for bad in (self.store / "linkdir" / "f", self.root / "data" / "linkfile", self.root / "run" / "profile-push.item"):
            with self.assertRaises(im.Refused, msg=str(bad)):
                im.W(str(bad))
        self.assertIsNotNone(im.data_tree_problem())

    def test_every_write_stays_in_the_session(self):
        """Run each writing path with the write calls recorded; every target is inside the store or data folder or is a named file."""
        im = self.im
        self.account({"c1": {}})
        (self.store / "guardians").mkdir()
        (self.store / "guardians" / "1-a.json").write_text("{}", encoding="utf-8")
        wrote = []
        real_open, real_replace, real_copy2 = builtins.open, os.replace, __import__("shutil").copy2
        real_makedirs, real_remove, real_copytree = os.makedirs, os.remove, __import__("shutil").copytree

        def mode_writes(mode):
            return any(c in mode for c in "wax+")

        def rec_open(file, mode="r", *a, **k):
            if isinstance(file, (str, os.PathLike)) and mode_writes(str(mode)):
                wrote.append(os.fspath(file))
            return real_open(file, mode, *a, **k)

        def rec_replace(src, dst, *a, **k):
            wrote.extend([os.fspath(src), os.fspath(dst)])
            return real_replace(src, dst, *a, **k)

        def rec_copy2(src, dst, *a, **k):
            wrote.append(os.fspath(dst))
            return real_copy2(src, dst, *a, **k)

        def rec_makedirs(name, *a, **k):
            wrote.append(os.fspath(name))
            return real_makedirs(name, *a, **k)

        def rec_remove(path, *a, **k):
            wrote.append(os.fspath(path))
            return real_remove(path, *a, **k)

        def rec_copytree(src, dst, *a, **k):
            wrote.append(os.fspath(dst))
            return real_copytree(src, dst, *a, **k)

        def fake_oracle(args):
            out = args[args.index("--out") + 1] if "--out" in args else args[args.index("--out-obj") + 1]
            with real_open(out, "wb") as f:
                f.write(bytes(im.ELEMENT_BYTES))
            return im._Ran("IDENTICAL", 0)

        stub = mock.Mock()
        stub.ensure_progressions_present = lambda obj: None
        obj = bytearray(im.PROFILE_BYTES)
        for s in range(340):
            obj[im.SLOTS + 32 * s:im.SLOTS + 32 * s + 2] = b"\xff\xff"
        with mock.patch.dict(sys.modules, {"dress_guardian": stub}), mock.patch.object(im.time, "sleep"), \
                mock.patch.object(im, "_oracle", fake_oracle), \
                mock.patch.object(builtins, "open", rec_open), mock.patch.object(os, "replace", rec_replace), \
                mock.patch.object(im.shutil, "copy2", rec_copy2), mock.patch.object(os, "makedirs", rec_makedirs), \
                mock.patch.object(os, "remove", rec_remove), mock.patch.object(im.shutil, "copytree", rec_copytree):
            im.control("set-xp 1")
            im.encode(im.PROFILE_TAG, bytes(im.PROFILE_BYTES), "profile")
            im.next_soid({"characters": {"c1": {"items": []}}}, obj)
            im.choose_saved_guardian("1-a.json")
            for tag in ("pre-equip", "pre-clan", "pre-talent", "pre-x"):
                im.backup_store(tag)
            with mock.patch.object(im.time, "strftime", distinct_stamps()):
                im.keep()
                im.keep()
            self.assertTrue(im.push(obj, (0x123, bytes(im.ELEMENT_BYTES)), "x")["ok"])
        self.assertGreater(len(wrote), 10)
        roots = [os.path.realpath(self.store), os.path.realpath(self.root / "data")]
        named = {os.path.realpath(self.root / "run" / n) for n in
                 ("store-control.txt", "profile-push.bin", "profile-push.bin.tmp", "profile-push.item", "profile-push.soid")}
        for path in wrote:
            real = os.path.realpath(path)
            self.assertTrue(real in named or any(real == r or real.startswith(r + os.sep) for r in roots), path)
        self.assertTrue(any(p.endswith("profile-push.item") for p in wrote))
        self.assertTrue(any(p.endswith("state.json") for p in wrote))
        self.assertLessEqual(len(list((self.root / "data" / "saved-guardian-backups").iterdir())), 3 * 5)

    def test_at_most_three_backups_of_a_kind_the_newest_by_name_and_links_not_followed(self):
        im = self.im
        self.account()
        secret = self.root / "secret.json"
        secret.write_text('{"secret": true}', encoding="utf-8")
        linked = True
        try:
            os.symlink(secret, self.store / "link.json")
        except (OSError, NotImplementedError):
            linked = False
        root = self.root / "data" / "saved-guardian-backups"
        # the folder's own modified time says nothing: make the newest by name the oldest by mtime
        for n in range(1, 7):
            for tag in ("pre-equip", "pre-clan"):
                (root / f"{tag}-2026010{n}-000000").mkdir(parents=True)
                os.utime(root / f"{tag}-2026010{n}-000000", (1_000_000 - n, 1_000_000 - n))
        im.backup_store("pre-equip")
        for tag in ("pre-equip", "pre-clan"):
            names = sorted(p.name for p in root.iterdir() if p.name.startswith(tag + "-"))
            self.assertEqual(names[-1][-15:], "20260106-000000" if tag == "pre-clan" else names[-1][-15:])
            self.assertEqual(len(names), 3, names)
        self.assertTrue(any(p.name.startswith("pre-equip-2026") and p.name > "pre-equip-20260106" for p in root.iterdir()))
        for d in root.iterdir():
            if (d / "account-d100000000000001.json").is_file() and linked:
                self.assertFalse((d / "link.json").exists())
        # keep(): a backup of the saved copy has the old files' modified times; the one just made must survive
        saved = self.root / "data" / "saved-guardian"
        saved.mkdir(parents=True)
        (saved / "account.json").write_text("{}", encoding="utf-8")
        os.utime(saved / "account.json", (1000, 1000))
        for n in range(1, 6):
            (root / f"2026010{n}-000000").mkdir()
            os.utime(root / f"2026010{n}-000000", (2_000_000_000, 2_000_000_000))
        with mock.patch.object(im.time, "strftime", lambda fmt: "20991231-235959"):
            im.keep()
        plain = sorted(p.name for p in root.iterdir() if p.name[:1].isdigit())
        self.assertEqual(plain, ["20260104-000000", "20260105-000000", "20991231-235959"])
        self.assertEqual((root / "20991231-235959" / "account.json").read_text(encoding="utf-8"), "{}")
        if linked:
            self.assertFalse((saved / "link.json").exists())

    def test_xp_is_a_32_bit_number_and_a_full_control_file_is_busy(self):
        self.account()
        for value in (-1, 2 ** 32, "x", "1e3", 5.5, None, True, [1], {"v": 1}, "9" * 400):
            code, r = self.call("POST", "/api/xp", {"kind": "guardian", "value": value})
            self.assertEqual((code, r["ok"]), (400, False), value)
        # No responder consumes this test's commands. Run all retry checks without
        # sleeping and check exactly what the requests left in the control file.
        with mock.patch.object(self.im, "time", wraps=time) as clock:
            clock.sleep.return_value = None
            for value in (0, 2 ** 32 - 1, "7"):
                code, r = self.call("POST", "/api/xp", {"kind": "guardian", "value": value})
                self.assertEqual(code, 200, (value, r))
        ctrl = self.root / "run" / "store-control.txt"
        self.assertEqual(ctrl.read_text().splitlines(), ["set-xp 0", f"set-xp {2 ** 32 - 1}", "set-xp 7"])
        ctrl.write_bytes(b"x" * (64 * 1024 + 1))
        with mock.patch.object(self.im, "responder_running", lambda: True):
            with self.assertRaises(self.im.Busy):
                self.im.control("set-xp 1")
        with mock.patch.object(self.im, "require_signed_in", lambda rec: "c1"):
            self.assertEqual(self.call("POST", "/api/xp", {"kind": "guardian", "value": 5}), (503, {"ok": False, "error": "server busy"}))
        self.assertEqual(ctrl.stat().st_size, 64 * 1024 + 1, "nothing appended")

    def test_unexpected_errors_and_messages_carry_no_paths(self):
        import contextlib
        import io
        im = self.im
        secret = str(self.root / "secret-place" / "x")
        err = io.StringIO()
        with mock.patch.object(im, "guardian", side_effect=RuntimeError(f"broke at {secret} " + os.environ["D1_STORE_DIR"])), \
                contextlib.redirect_stderr(err):
            self.assertEqual(self.call("GET", "/api/guardian"), (500, {"ok": False, "error": "internal error"}))
        with mock.patch.object(im, "keep", side_effect=KeyError(secret)), contextlib.redirect_stderr(err):
            self.assertEqual(self.call("POST", "/api/keep", {}), (500, {"ok": False, "error": "internal error"}))
        self.assertIn("RuntimeError", err.getvalue())  # the detail is on stderr
        self.assertEqual(self.call("POST", "/api/keep", raw=b"{not json"), (400, {"ok": False, "error": "bad request"}))
        # a message the program wrote on purpose, with a location in it
        code, r = self.call("GET", "/api/guardian")  # no Guardian saved yet
        self.assertNotIn(str(self.root), json.dumps(r))
        with mock.patch.object(im, "read_store", side_effect=im.Refused(f"cannot read {self.store}/account-x.json or C:\\work\\a\\b")):
            code, r = self.call("GET", "/api/guardian")
        text = json.dumps(r)
        self.assertNotIn(str(self.store), text)
        self.assertNotIn("work", text)
        self.assertIn("<path>", text)
        self.assertEqual(im._say("plain words, and/or more"), "plain words, and/or more")

    def test_talent_slots_are_bounded(self):
        for slot in (-1, 340, 10 ** 9):
            self.assertIn("no such slot", self.call("GET", f"/api/talents?slot={slot}")[1]["error"])
            self.assertEqual(self.call("POST", "/api/talent", {"slot": slot, "node": 0})[1], {"ok": False, "error": "no such slot"})
        self.assertIn("no such slot", self.call("GET", "/api/talents?slot=abc")[1]["error"])

    def test_the_lock_is_not_held_while_a_response_is_sent(self):
        im = self.im
        seen = []
        real = im.Handler._send

        def watch(handler, *args, **kwargs):
            seen.append(im.LOCK.locked() or im._ITEMS_LOCK.locked())
            return real(handler, *args, **kwargs)
        with mock.patch.object(im.Handler, "_send", watch):
            self.call("POST", "/api/select", {})
            self.call("POST", "/api/keep", {})
            self.call("GET", "/api/guardian")
            self.call("GET", "/api/characters")
            self.call("GET", "/api/items", headers={"Accept-Encoding": "gzip"})
        self.assertEqual(seen, [False] * 5)

    def test_a_stuck_codec_is_stopped(self):
        im = self.im

        class Stuck:
            def __init__(self):
                self.release = threading.Event()
                self.stdin = mock.Mock()
                self.stdout = mock.Mock(readline=lambda: (self.release.wait(10), "")[1])

            def poll(self):
                return 0 if self.release.is_set() else None

            def kill(self):
                self.release.set()
        stuck = Stuck()
        started = time.time()
        with mock.patch.object(im, "ORACLE_TIMEOUT", 0.3), mock.patch.object(im, "_plain_eboot", lambda: "x"), \
                mock.patch.dict(im._SERVE, {"proc": None, "eboot": None}), mock.patch.object(im.subprocess, "Popen", lambda *a, **k: stuck):
            with self.assertRaises(im.Refused) as ctx:
                im._served(["object"])
        self.assertLess(time.time() - started, 5)
        self.assertIn("too long", str(ctx.exception))
        with mock.patch.object(im, "ORACLE_TIMEOUT", 7), mock.patch.object(im, "_served", lambda argv: None), \
                mock.patch.object(im, "_plain_eboot", lambda: "x"), mock.patch.object(im.subprocess, "run") as run:
            im._oracle(["a"])
        self.assertEqual(run.call_args.kwargs["timeout"], 7)

    def test_children_never_write_bytecode_and_have_a_timeout(self):
        im = self.im
        with mock.patch.object(im.subprocess, "run") as fake, mock.patch.dict(os.environ):
            im._harden_children()
            im.subprocess.run([sys.executable, "-I", "tool.py", "1"])
            im.subprocess.run(["oracle", "serve"], timeout=5)
            self.assertEqual(os.environ["PYTHONDONTWRITEBYTECODE"], "1")
        first, second = fake.call_args_list
        self.assertEqual(first.args[0][:3], [sys.executable, "-B", "-I"])
        self.assertEqual(first.kwargs["timeout"], 30)
        self.assertEqual((second.args[0], second.kwargs["timeout"]), (["oracle", "serve"], 5))

    def test_paths_config_is_not_the_users_and_links_in_control_path_refuse(self):
        im = self.im
        self.assertTrue(os.environ["D1_PATHS_CONFIG"].startswith(os.environ["D1_ITEM_MANAGER_DATA"]))
        self.assertFalse(os.path.exists(os.environ["D1_PATHS_CONFIG"]))
        with mock.patch.dict(os.environ, {"D1_ITEM_MANAGER_PORT": "8777"}), mock.patch.object(im, "PORT", 8777):
            self.assertIsNone(im.hosted_problem())
            try:
                os.symlink(self.root / "run", self.root / "runlink", target_is_directory=True)
            except (OSError, NotImplementedError):
                self.skipTest("symbolic links cannot be made here")
            for name, file in (("D1_STORE_CONTROL", "store-control.txt"), ("D1_PROFILE_PUSH_FILE", "profile-push.bin")):
                with mock.patch.dict(os.environ, {name: str(self.root / "runlink" / file)}):
                    self.assertIn("link", im.hosted_problem())

    def test_writes_are_atomic_through_one_temporary_name(self):
        im = self.im
        obj = bytearray(im.PROFILE_BYTES)
        for s in range(340):
            obj[im.SLOTS + 32 * s:im.SLOTS + 32 * s + 2] = b"\xff\xff"
        stub = mock.Mock(ensure_progressions_present=lambda o: None)
        replaced = []
        real = os.replace
        with mock.patch.dict(sys.modules, {"dress_guardian": stub}), mock.patch.object(im.time, "sleep"), \
                mock.patch.object(im, "encode", lambda tag, o, name: b"E" + name.encode()), \
                mock.patch.object(os, "replace", lambda a, b: (replaced.append((os.path.basename(a), os.path.basename(b))), real(a, b))[1]):
            im.push(obj, (0x77, bytes(im.ELEMENT_BYTES)), "x")
        self.assertEqual(replaced, [("profile-push.bin.tmp", "profile-push.item"), ("profile-push.bin.tmp", "profile-push.soid"),
                                    ("profile-push.bin.tmp", "profile-push.bin")])
        self.assertEqual((self.root / "run" / "profile-push.soid").read_text(encoding="utf-8"), "0x77")
        self.assertFalse((self.root / "run" / "profile-push.bin.tmp").exists())


class DefaultModeTests(ServerCase):
    hosted = False

    def test_local_catalog_stays_uncompressed(self):
        self.assertEqual(self.call("GET", "/api/items", headers={"Accept-Encoding": "gzip"}), (200, []))

    def test_a_post_needs_no_content_type_outside_hosted_mode(self):
        for ctype in ("text/plain", "application/x-www-form-urlencoded", ""):
            self.assertEqual(self.call("POST", "/api/select", raw=b"{}", headers={"Content-Type": ctype})[0], 200, ctype)

    def test_default_mode_is_what_it_was(self):
        im = self.im
        self.assertFalse(im.HOSTED)
        self.assertEqual(im.bind_address(), "127.0.0.1")
        self.assertEqual(im.BACKUP_KEEP, 10)
        status = self.call("GET", "/api/status")[1]
        self.assertIs(status["hosted"], False)
        self.assertEqual(status["disabled"], [])
        self.assertEqual(self.call("GET", "/icon/0123abcd.png")[0], 404)  # not the hosted 403
        self.assertEqual(im.W("/anywhere/at/all"), "/anywhere/at/all")
        self.assertIs(im.NO_FETCH(), False)
        with mock.patch.object(im, "_discover_run_files", return_value={"D1_STORE_CONTROL": "from-run"}):
            self.assertEqual(im._run_files(), {"D1_STORE_CONTROL": "from-run"})
        self.assertEqual(self.call("PUT", "/api/keep", {})[0], 501)

    def test_body_cap_applies_in_default_mode_too(self):
        cap = 256 * 1024
        self.assertEqual(self.call("POST", "/api/select", raw=b" " * (cap - 2) + b"{}")[0], 200)
        self.assertEqual(self.call("POST", "/api/select", raw=b" " * (cap + 1))[0], 413)

    def test_default_mode_restore_and_select_as_before(self):
        guardians = self.store / "guardians"
        guardians.mkdir()
        (guardians / "any name.json").write_text("{}", encoding="utf-8")
        self.assertEqual(self.call("POST", "/api/guardians/restore", {"file": "any name.json"})[1]["ok"], True)
        self.assertEqual(self.call("POST", "/api/select", {"key": "whatever"})[1], {"ok": True, "selected": "whatever"})
        self.im.SELECTED["key"] = None


if __name__ == "__main__":
    unittest.main()
