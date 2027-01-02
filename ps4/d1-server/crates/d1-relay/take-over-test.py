#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Real d1-relay processes over the internet: three players with a game running, Our servers killed under them, then the host. Before that Our servers move to another machine, which the website names.

    take-over-test.py path/to/d1-relay

Then a cold start: nobody runs, Our servers are down, and the players come one after the other. On Windows the host's servers are started by the
release's own start script (Start-D1Session.ps1), with stand-ins for the game and for the three server programs.

The games here are programs that hold a connection to the client's local port for as long as they run and sign in again on it after a loss, and
the servers answer with who they are and who they were asked by. Needs the internet (the players find each other through iroh's relays).
Linux (port 443 of a loopback address: as root, or with net.ipv4.ip_unprivileged_port_start=0) and Windows. docs/players-pcs-take-over.md"""
import hashlib, http.server, json, os, re, shutil, socket, subprocess, sys, tempfile, threading, time
from pathlib import Path

PACE, T0 = 1.0, time.time()
WINDOWS, REPO = os.name == "nt", Path(__file__).resolve().parents[4]
PORTS = (443, 4110)


def say(text):
    print(f"{time.time() - T0:6.1f} {text}", flush=True)


def serve(name, addrs, offset):
    """A set of game servers: every connection is told who answers."""
    def one(c):
        with c:
            while (line := c.recv(100)):
                c.sendall(f"{name}:{line.decode()}".encode())

    def accept(s):
        while True:
            threading.Thread(target=one, args=(s.accept()[0],), daemon=True).start()

    for a in addrs:
        for p in PORTS:
            s = socket.socket()
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            s.bind((a, p + offset))
            s.listen()
            threading.Thread(target=accept, args=(s,), daemon=True).start()


if sys.argv[1] == "servers":                              # a host's own, started by its client
    _, _, name, at, offset, doing = sys.argv
    serve(name, [at], int(offset))

    def status():                                         # what the activity host says the player does
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.bind((at, 4110 + int(offset)))
        while True:
            s.sendto(json.dumps({"status": {"details": Path(doing).read_text()}}).encode(), s.recvfrom(4096)[1])

    threading.Thread(target=status, daemon=True).start()
    ids = json.loads((Path(os.environ["D1_TAKEOVER_STORE"]) / "identities.json").read_text())
    print("d1-servers: ready", at, at, offset, flush=True)
    sys.stdin.read()                                      # the client is gone, or hosts no longer
    sys.exit()

if sys.argv[1] == "set":                                  # Our servers'
    serve("ours", ["127.99.1.2", "127.99.1.1"], 0)
    while True:
        time.sleep(60)

RELAY, DIR = os.path.abspath(sys.argv[1]), Path(tempfile.mkdtemp(prefix="take-over-"))


STAND_IN = r'''
using System; using System.IO; using System.Net; using System.Net.Sockets; using System.Text; using System.Threading;
static class StandIn {   // shadnet-server, d1-responder and d1-activity-host: listen where the real ones are told to, and answer with who they are
    static string After(string[] a, string k) { int i = Array.IndexOf(a, k); return i < 0 ? "" : a[i + 1]; }
    static void Listen(IPEndPoint at) {
        var l = new TcpListener(at); l.ExclusiveAddressUse = true; l.Start();
        new Thread(() => { while (true) { var c = l.AcceptTcpClient(); new Thread(() => { try { using (c) { var s = c.GetStream(); var b = new byte[100]; int n;
            while ((n = s.Read(b, 0, 100)) > 0) { var w = Encoding.ASCII.GetBytes(Environment.GetEnvironmentVariable("TAKE_OVER_NAME") + ":" + Encoding.ASCII.GetString(b, 0, n)); s.Write(w, 0, w.Length); } } } catch { } }).Start(); } }).Start();
    }
    static void Main(string[] a) {
        var at = After(a, "--bind");
        if (at.Contains(":")) { var w = at.Split(':'); Listen(new IPEndPoint(IPAddress.Parse(w[0]), int.Parse(w[1]))); }
        else foreach (var p in (After(a, "--http-ports") + "," + After(a, "--tls-ports")).Split(',')) Listen(new IPEndPoint(IPAddress.Parse(at), int.Parse(p)));
        if (a[0] != "serve") Thread.Sleep(-1);
        var e = new IPEndPoint(IPAddress.Parse(at.Split(':')[0]), int.Parse(at.Split(':')[1])); var u = new UdpClient(e);
        while (true) { try { var from = new IPEndPoint(IPAddress.Any, 0); u.Receive(ref from);
            var w = Encoding.UTF8.GetBytes("{\"status\":{\"details\":\"" + File.ReadAllText(Environment.GetEnvironmentVariable("TAKE_OVER_DOING")) + "\"}}"); u.Send(w, w.Length, from); } catch (SocketException) { } }
    }
}
'''


def windows_install():
    """A PC with the release on it, as tests/test_tester_mode.py makes one: the words its session gives d1-relay, and its environment."""
    sys.path.insert(0, str(REPO / "tests"))
    from test_tester_mode import Layout, knob_names
    pc = Layout(DIR / "pc")
    (DIR / "s.cs").write_text(STAND_IN)
    csc = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
    subprocess.run([csc, "/nologo", f"/out:{DIR / 's.exe'}", DIR / "s.cs"], check=True)
    for name in ("shadnet-server", "d1-responder", "d1-activity-host"):
        (pc.bin / f"{name}.exe").write_bytes((DIR / "s.exe").read_bytes() + knob_names() + b" D1_STORE_IMPORT ")
    with open(pc.emu / "shadPS4.exe", "ab") as f:
        f.write(b" D1_NET_CONTAINED D1_NET_HOSTS D1_NET_MOVED_PORTS D1_NET_SELF ")
    words = [shutil.which("pwsh"), "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(REPO / "tools/launcher/Start-D1Session.ps1"), "-Session", "orbit", "-Name", "take-over"]
    return words, pc.env(LOCALAPPDATA=str(DIR / "pc/local"), TAKE_OVER_DOING=str(DIR / "doing"))


class Ours:
    def __init__(self, port):
        self.port, self.proc, self.store = port, None, DIR / "store/together"
        self.store.mkdir(parents=True)
        keys, players = [], {}
        for i, n in enumerate(("Ana", "Bob", "Cyd", "Dan"), 5):
            keys.append({"tester": n.lower(), "key_sha256": hashlib.sha256(f"key-of-{n}".encode()).hexdigest(), "account": "a" + f"{i:012x}", "name": n})
            at = 0xD101000000000000 | i << 12
            players[n] = {"account": hex(at | 1), "character": hex(at | 0x101), "profile": hex(at | 0x201)}
            (self.store / f"account-{at | 1:016x}.json").write_text(json.dumps({"schema": 1, "account_soid": hex(at | 1), "revision": 7, "player": n}))
        (self.store / "identities.json").write_text(json.dumps({"schema": 1, "allocated": 9, "players": players}))
        (DIR / "keys.json").write_text(json.dumps({"keys": keys}))
        (self.store / "raid-checkpoints.json").write_text(json.dumps({"checkpoints": [[0xD101000000006101, 7, 2, "x", 9], [0xD101000000009101, 7, 1, "x", 9]], "looted": []}))
        (self.store / ".goes-on").mkdir()
        self.run = self.store / ".goes-on/1-1-0.jsonl"     # the mission Ana and Cyd are in, as the activity host keeps it
        seats = [{"identity": "00" * 24 + (0xD101000000000101 | i << 12).to_bytes(8, "little").hex() + "00" * 8, "at": [24, 1]} for i in (5, 7)]
        self.run.write_text('{"v":1,"activity":90,"seed":7}\n' + json.dumps({"world": {"seats": seats}}, separators=(",", ":")) + "\n")
        (DIR / "on").write_text("")
        (DIR / "doing").write_text("Dust Palace")
        self.players = players

    def start(self):
        self.set = subprocess.Popen([sys.executable, os.path.abspath(__file__), "set"])
        self.proc = subprocess.Popen(
            [RELAY, "server", "--listen", f"127.0.0.1:{self.port}", "--keys", DIR / "keys.json", "--launch-cmd", "exit 0", "--store-root", DIR / "store",
             "--log-root", DIR / "logs", "--addr-template", "127.99.{slot}.2", "--loop-template", "127.99.{slot}.1", "--sentinel-addr", "192.0.2.1"],     # not checked: CI's Windows has a web server on every address of its own
            env={**os.environ, "D1R_TAKEOVER_FILE": str(DIR / "on")}, stdout=open(DIR / "ours.log", "a"), stderr=subprocess.STDOUT)

    def kill(self):
        for p in (self.proc, self.set):
            p.kill()
            p.wait()


class Player:
    def __init__(self, n, name, score, url, me=None):
        self.name, self.dir, self.port, self.gone = name, DIR / name, 30000 + n * 1000, False
        self.dir.mkdir(exist_ok=True)
        (self.dir / "key").write_text(f"key-of-{name}")
        me = me or INSTALL[0] or [sys.executable, os.path.abspath(__file__), "servers", name, f"127.99.{100 + n}.2", "22000", str(DIR / "doing")]
        env = {**INSTALL[1], "TAKE_OVER_NAME": name, "D1_LAUNCHER_RELAY_API": f"http://127.0.0.1:{site.server_port}/", "D1_DIRECT": "1", "D1_TAKEOVER_DIR": str(self.dir / "take"), "D1_TAKEOVER_SERVE": json.dumps(me if score else []),
               "D1_TAKEOVER_PACE": str(int(PACE * 1000)), "D1_TAKEOVER_SCORE": str(score)}
        self.log = self.dir / "client.log"
        self.proc = subprocess.Popen(
            [RELAY, "client", "--url", url, "--key-file", self.dir / "key", "--install-id", name, "--release", "1", "--session", "together",
             "--lab-addr", f"127.98.{n}.2", "--loop-addr", f"127.98.{n}.1", "--port-offset", str(self.port), "--peer-net", f"127.{80 + n}"],
            env=env, stdout=open(self.log, "w"), stderr=subprocess.STDOUT)
        self.at, self.on, self.sign_ins = (f"127.98.{n}.2", 443 + self.port), None, 0
        threading.Thread(target=self.game, daemon=True).start()

    def game(self):
        """One process for the whole test, like the real one: it only ever sees its connection break."""
        while not self.gone:
            try:
                with socket.create_connection(self.at, 3) as s:
                    s.settimeout(5)
                    first = True
                    while True:
                        s.sendall(self.name.encode())
                        got = s.recv(100).decode()
                        if not got.endswith(":" + self.name):
                            break
                        self.sign_ins += first
                        first, self.on = False, got.split(":")[0]
                        time.sleep(0.3)
            except OSError:
                pass
            self.on = None
            time.sleep(0.3)

    def kill(self):
        self.gone = True                                  # its servers end with it: their input closes
        self.proc.kill()
        self.proc.wait()

    def numbers(self):
        return set(re.findall(r"10\.78\.0\.\d+", self.log.read_text()))


def until(what, ok, most=240 if WINDOWS else 90):
    end = time.time() + most
    while not ok():
        if time.time() > end:
            print("--- Our servers\n" + "\n".join((DIR / "ours.log").read_text(errors="replace").splitlines()[-15:]))
            for p in players:
                print(f"--- {p.name}: on {p.on}\n" + "\n".join(p.log.read_text(errors="replace").splitlines()[-25:]))
            for f in sorted(DIR.glob("*/take/servers.log")) + sorted((DIR / "pc").glob("**/full-game/*/**/*.log")) + sorted((DIR / "pc").glob("**/receipt.json")):
                print(f"--- {f.name}\n" + f.read_text(errors="replace")[-6000:])
            sys.exit(f"FAILED: {what}")
        time.sleep(0.1)
    say("OK " + what)


class Site(http.server.BaseHTTPRequestHandler):
    """The website's /api/tester/relay: where Our servers are, for whoever has a key."""
    url, asked = "", 0

    def do_GET(self):
        ok = self.headers["Authorization"].startswith("Bearer key-of-") and self.headers["X-Again"] == "1"
        Site.asked += 1
        self.send_response(200 if ok else 401)
        self.end_headers()
        self.wfile.write(json.dumps({"relay_url": Site.url} if ok else {}).encode())

    def log_message(self, *_):
        pass


site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
threading.Thread(target=site.serve_forever, daemon=True).start()
INSTALL = windows_install() if WINDOWS else (None, dict(os.environ))
with socket.socket() as s, socket.socket() as s2:
    s.bind(("127.0.0.1", 0))
    s2.bind(("127.0.0.1", 0))
    free, second = s.getsockname()[1], s2.getsockname()[1]
ours = Ours(free)
ours.start()
time.sleep(1)
players = [Player(1, "Ana", 50, f"ws://127.0.0.1:{free}/relay/v1"), Player(2, "Bob", 90, f"ws://127.0.0.1:{free}/relay/v1"),
           Player(3, "Cyd", 70, f"ws://127.0.0.1:{free}/relay/v1")]
ana, bob, cyd = players
try:
    until("all three play on Our servers", lambda: all(p.on == "ours" for p in players))
    company = lambda p: json.loads((p.dir / "take/company.json").read_text())["players"] if (p.dir / "take/company.json").exists() else []
    until("each knows the others, and has their own Guardian", lambda: all(
        len(company(p)) == 3 and json.loads((p.dir / "take/guardian.json").read_text())["player"] == p.name if (p.dir / "take/guardian.json").exists() else False for p in players))
    before = {p.name: p.numbers() for p in players}
    kept = lambda p: (p.dir / "take/run.jsonl").read_text() if (p.dir / "take/run.jsonl").exists() else None
    until("who is in the mission has its record", lambda: kept(ana) == kept(cyd) == ours.run.read_text())
    with open(ours.run, "a") as f:
        f.write('{"ticks":[1,10]}\n')
    until("and what it grows by", lambda: kept(ana) == kept(cyd) == ours.run.read_text())
    assert kept(bob) is None, "the mission of others"

    ours.kill()
    Site.url, ours.port, free = f"ws://127.0.0.1:{second}/relay/v1", second, second
    ours.start()
    say("Our servers move to another machine")
    until("all three play there", lambda: all("another machine" in p.log.read_text() and p.on == "ours" for p in players))
    assert not any("player's PC" in p.log.read_text() for p in players), "a player's PC took over"

    ours.kill()
    say("Our servers are killed under the running games")
    until("everybody plays on Bob's PC, the strongest", lambda: all(p.on == "Bob" for p in players))
    store = bob.dir / "take/store"
    assert json.loads((store / "identities.json").read_text())["players"] == {n: i for n, i in ours.players.items() if n != "Dan"}, "other ids"
    assert len(list(store.glob("account-*.json"))) == 3, "a Guardian is missing"
    assert json.loads((store / "raid-checkpoints.json").read_text())["checkpoints"] == [[0xD101000000006101, 7, 2, "x", 9]], "the raid"

    assert [f.read_text() for f in (store / ".goes-on").glob("*.jsonl")] == [ours.run.read_text()], "the mission does not go on at Bob's"

    bob.kill()
    say("Bob's PC is gone")
    until("Cyd's PC takes over, and Ana is there", lambda: cyd.on == ana.on == "Cyd")
    assert [f.read_text() for f in (cyd.dir / "take/store/.goes-on").glob("*.jsonl")] == [ours.run.read_text()], "nor at Cyd's"

    ours.start()
    say("Our servers are back")
    time.sleep(15 * PACE)
    assert cyd.on == ana.on == "Cyd", "taken out of a strike"
    say("OK nobody is taken out of their strike")
    (DIR / "doing").write_text("Orbit")
    until("both play on Our servers again", lambda: cyd.on == ana.on == "ours")
    for p in players:
        assert len(before[p.name]) == 1 and p.numbers() == before[p.name], f"{p.name}'s number changed: {before[p.name]} {p.numbers()}"
    assert all("key-of-" not in f.read_text(errors="replace") for f in DIR.rglob("*.log")), "a key in a log"
    for p in (ana, cyd):
        p.kill()
    time.sleep(13)                                        # a killed client may come back: the server keeps its place for 10 s (ws::HOLD)
    players[:] = [Player(4, "Dan", 50, f"ws://127.0.0.1:{free}/relay/v1", ["false"])]
    until("Dan plays on Our servers", lambda: players[0].on == "ours" and len(company(players[0])) == 1)
    ours.kill()
    say("Our servers are killed, and Dan's PC can't start any")
    time.sleep(40 * PACE)
    ours.start()
    until("Dan is back on Our servers", lambda: players[0].on == "ours", 30)
    players.pop().kill()
    ours.kill()
    say(f"OK no game and no client was restarted; sign-ins: Ana {ana.sign_ins}, Cyd {cyd.sign_ins}")

    say("Everybody has gone, and Our servers are down. Ana starts first; her PC can't host")
    url = f"ws://127.0.0.1:{free}/relay/v1"
    waits = lambda p: "d1-relay: waiting" in p.log.read_text().splitlines()
    players.append(Player(1, "Ana", 0, url))
    until("Ana waits", lambda: waits(players[0]))
    players.append(Player(4, "Dan", 0, url))              # was never there with anybody
    until("Dan waits", lambda: waits(players[1]))
    time.sleep(20 * PACE)
    assert all(p.proc.poll() is None and p.on is None for p in players), "gave up, or plays somewhere"
    say("Bob starts. He had gone before the others last played on Our servers")
    players.append(Player(2, "Bob", 90, url))
    ana, dan, bob = players
    until("Ana and Bob play on Bob's PC", lambda: ana.on == bob.on == "Bob")
    assert dan.on is None, "a stranger got in"
    ours.start()
    until("all three play on Our servers", lambda: all(p.on == "ours" for p in players))
    for p in players:
        lines = [x for x in p.log.read_text().splitlines() if x.startswith("d1-relay: ")]
        assert lines.count("d1-relay: waiting") == 1 and sum(x.startswith("d1-relay: ready") for x in lines) == 1, lines
    assert all("key-of-" not in f.read_text(errors="replace") for f in DIR.rglob("*.log")), "a key in a log"
    say("PASSED")
finally:
    for p in players:
        if not p.gone:
            p.kill()
    ours.kill()
