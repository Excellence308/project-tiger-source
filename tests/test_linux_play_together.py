# SPDX-License-Identifier: GPL-2.0-or-later
"""The shared set in the Linux and macOS launcher: `hosted together` and the session a Play on Our servers starts (offline).

The relay's `peer` line is read by the extracted shell function against files in a temporary folder; the launcher's
choice of session is the extracted Python function (macOS runs the same launcher). Nothing starts a relay, an emulator or a server.
"""
import ast
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_macos_tools import _func, find_bash

REPO = Path(__file__).resolve().parents[1]
LINUX_SH = REPO / "linux" / "d1-linux.sh"
LAUNCHER = REPO / "linux" / "d1-launcher.py"
MAC_SH = REPO / "macos" / "d1-mac.sh"
BASH = find_bash()


def peer(lines, name="relay.log"):
    """What relay_peer_now prints for a run folder whose relay log holds these lines."""
    with tempfile.TemporaryDirectory() as tmp:
        run = Path(tmp)
        (run / name).write_bytes(lines.encode())
        script = _func(LINUX_SH.read_text(encoding="utf-8"), "relay_peer_now") + "\n}\n" + f'relay_peer_now "{run.as_posix()}"\n'
        r = subprocess.run([BASH, "-c", script], capture_output=True, text=True, timeout=30)
        assert r.returncode == 0, r.stderr
        return r.stdout.strip()


@unittest.skipUnless(BASH, "needs bash")
class PeerLine(unittest.TestCase):
    def test_the_relays_address_and_name_are_read(self):
        self.assertEqual(peer("d1-relay: peer address=10.78.0.1 player=Emerald_9\nd1-relay: ready session=s-1 slot=1\n"), "10.78.0.1 Emerald_9")

    def test_every_number_of_the_set_is_accepted_and_no_other(self):
        for n in range(1, 33):
            self.assertEqual(peer(f"d1-relay: peer address=10.78.0.{n} player=abc\n"), f"10.78.0.{n} abc")
        for bad in ("0", "33", "01", "100", "255"):
            self.assertEqual(peer(f"d1-relay: peer address=10.78.0.{bad} player=abc\n"), "", bad)

    def test_every_launcher_takes_every_number_the_relay_gives(self):
        most = int(re.search(r"MAX_PEERS: u8 = (\d+)", (REPO / "ps4/d1-server/crates/d1-relay/src/peer.rs").read_text(encoding="utf-8"))[1])
        for name in ("linux/d1-linux.sh", "macos/d1-mac.sh", "native/launcher/d1-native-launcher.py", "tools/ps4_setup/Start-D1ContainedBoot.ps1"):
            found = re.findall(r"peer.{1,2}address=\(?10\\\.78\\\.0\\\.(\((?:\?:)?[^()]+\))", (REPO / name).read_text(encoding="utf-8"))
            self.assertEqual(len(found), 1, name)
            self.assertEqual([n for n in range(256) if re.fullmatch(found[0], str(n))], list(range(1, most + 1)), name)

    def test_the_line_is_read_from_either_log_and_with_a_windows_line_end(self):
        self.assertEqual(peer("d1-relay: peer address=10.78.0.2 player=Guardian-2\r\n", "relay.err.log"), "10.78.0.2 Guardian-2")

    def test_a_missing_or_malformed_line_is_nothing(self):
        for text in ("", "d1-relay: ready session=s-1 slot=1\n",
                     "d1-relay: peer address=10.78.0.1\n",
                     "d1-relay: peer address=10.77.0.1 player=abc\n",
                     "d1-relay: peer address=127.78.0.2 player=abc\n",
                     "d1-relay: peer address=10.78.0.1 player=\n",
                     "d1-relay: peer address=10.78.0.1 player=seventeen_chars_xx\n",
                     "d1-relay: peer address=10.78.0.1 player=bad name\n",
                     "d1-relay: peer address=10.78.0.1 player=a;b\n",
                     "d1-relay: peer address=10.78.0.1 player=abc extra\n"):
            self.assertEqual(peer(text), "", text)


@unittest.skipUnless(BASH, "needs bash")
class MovedPorts(unittest.TestCase):
    """The relay's "moved P=Q" lines become D1_NET_MOVED_PORTS for the game, on Linux and macOS alike."""

    def test_the_moved_lines_end_in_the_games_environment(self):
        for path, start in ((LINUX_SH, "start_emulator"), (LINUX_SH.parents[1] / "macos" / "d1-mac.sh", "start_emulator_hosted")):
            sh = path.read_text(encoding="utf-8")
            setting = next(line for line in _func(sh, start).splitlines() if "D1_NET_MOVED_PORTS=" in line)
            with tempfile.TemporaryDirectory() as tmp:
                (Path(tmp) / "relay.log").write_bytes(b"d1-relay: moved 80=20180\r\nd1-relay: moved 8080=28180\nd1-relay: moved x=1\n")
                for log, want in ((tmp, "80=20180,8080=28180"), (tmp + "/none", "unset")):
                    script = ('set -u\nsay() { echo "$*"; }\n' + _func(sh, "take_moved_ports") + "\n}\n"
                              + f'export D1_NET_MOVED_PORTS=1=2\ntake_moved_ports "{Path(log).as_posix()}"\n{setting}\n'
                              + 'echo "env=${D1_NET_MOVED_PORTS:-unset}"\n')
                    r = subprocess.run([BASH, "-c", script], capture_output=True, text=True, timeout=30)
                    self.assertEqual(r.returncode, 0, r.stderr)
                    self.assertEqual(r.stdout.splitlines()[-1], f"env={want}", path.name)
                    if log == tmp:
                        self.assertIn("port 8080 is used by another program; Destiny uses 28180 instead", r.stdout)

    def test_this_pc_moves_held_ports_by_the_games_own_port(self):
        sh = LINUX_SH.read_text(encoding="utf-8")
        script = ('set -u\nPORT=3000\nsay() { echo "$*"; }\nOFFSET=20000; HOST_IP=127.77.0.2\n'
                  'port_up() { case "$2" in 20080|8080|28180) return 0 ;; esac; return 1; }\n'
                  + _func(sh, "server_ports") + '\n}\nserver_ports 1\necho "$MOVED_PORTS ${PORT[80]} ${PORT[443]} ${PORT[8080]}${PORT[0]:-}"\n'
                  'server_ports 0\necho "off=$MOVED_PORTS ${PORT[80]} ${PORT[8080]}"\n')
        r = subprocess.run([BASH, "-c", script], capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.splitlines()[-2:], ["80=20180,8080=28280 20180 20443 28280", "off= 20080 8080"])

    def test_the_flag_is_passed_only_for_an_emulator_that_knows_the_variable(self):
        for path in (LINUX_SH, LINUX_SH.parents[1] / "macos" / "d1-mac.sh"):
            hosted = _func(path.read_text(encoding="utf-8"), "cmd_hosted")
            lines = [line for line in hosted.splitlines() if "--move-taken-ports" in line]
            self.assertEqual(len(lines), 1, path.name)
            self.assertIn('"$NET" == contained', lines[0])
            self.assertIn("emu_has D1_NET_MOVED_PORTS", lines[0])


class HostedTogether(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sh = LINUX_SH.read_text(encoding="utf-8")
        cls.hosted = cls.sh[cls.sh.index("\ncmd_hosted() {"):]

    def test_together_is_a_hosted_session_with_the_relays_own_session_name(self):
        self.assertIn("orbit|mission1|tower|together) ;;", self.hosted)
        self.assertIn('--session "$session"', self.hosted)
        self.assertIn("d1-linux.sh hosted [orbit|mission1 [ACTIVITY]|tower|together]", self.sh)

    def test_an_ambient_address_never_reaches_the_emulator(self):
        self.assertIn("D1_RELAY_KEY D1_SERVERS D1_NET_SELF", self.hosted)
        # set from the relay's line only, and only for together
        self.assertEqual(self.hosted.count("D1_NET_SELF="), 1)
        block = self.hosted[self.hosted.index('if [[ "$session" == together ]]; then'):]
        self.assertIn('export D1_NET_SELF="${peer%% *}" D1_PLAYER_NAME="${peer#* }"', block.split("fi\n", 1)[0])

    def test_no_peer_line_or_an_unknown_session_stops_the_start_with_the_plain_message(self):
        self.assertIn("Our servers can't do Play together yet. Try again later.", self.sh)
        self.assertIn('[[ -n "$peer" ]] || die "$TOGETHER_UNSUPPORTED"', self.hosted)
        self.assertIn('*"refused: unknown session"*) [[ "$session" != together ]] || die "$TOGETHER_UNSUPPORTED"', self.hosted)

    def test_the_address_is_not_printed(self):
        for line in self.hosted.splitlines():
            if "peer" in line and ("say " in line or "echo " in line):
                self.fail(line)


class LauncherPlay(unittest.TestCase):
    def test_every_play_on_our_servers_is_the_shared_set_and_a_mission_starts_on_this_pc(self):
        for path in (LAUNCHER, REPO / "native" / "launcher" / "d1-native-launcher.py"):
            text = path.read_text(encoding="utf-8")
            self.assertEqual(text.count('self.start_play("together")'), 3, path.name)      # the three good answers about the account
            self.assertIn('hosted = session == "together"', text)
            self.assertIn('self.start_play("mission1", index)', text)
            self.assertNotIn("PLAY_TOGETHER", text)      # a settings file that still holds the old key is simply not read
            self.assertNotIn("Play together (beta)", text)


class NativeAndFallbackWindow(unittest.TestCase):
    def test_no_button_offers_an_activity_that_would_start_plain_orbit(self):
        for path in (LAUNCHER, REPO / "native" / "launcher" / "d1-native-launcher.py"):
            self.assertNotIn("act_btn", path.read_text(encoding="utf-8"), path.name)


@unittest.skipUnless(BASH, "needs bash")
class MacOwnAddress(unittest.TestCase):
    def check(self, aliases, peer_address):
        """need_own_address of d1-mac.sh with a stand-in ifconfig on PATH that lists these lo0 addresses."""
        sh = MAC_SH.read_text(encoding="utf-8")
        has_ip = next(line for line in sh.splitlines() if line.startswith("has_ip() {"))
        script = "\n".join(['PATH="$PWD:$PATH"', 'die() { echo "$*"; exit 1; }', has_ip,
                            _func(sh, "need_own_address") + "\n}", f"need_own_address {peer_address}", "echo started"])
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp) / "ifconfig"
            stub.write_bytes(("#!/bin/sh\n" + "".join(f"echo ' inet {a} netmask 0xffffffff'\n" for a in aliases)).encode())
            os.chmod(stub, 0o755)
            r = subprocess.run([BASH, "-c", script], cwd=tmp, capture_output=True, text=True, timeout=30)
        return r.returncode, r.stdout

    def test_a_missing_own_address_stops_the_start_and_names_net_up(self):
        code, out = self.check(["127.0.0.1", "127.78.0.1", "127.78.0.12"], "10.78.0.2")
        self.assertEqual(code, 1, out)
        self.assertIn("127.78.0.2 is not on lo0", out)
        self.assertIn("d1-mac.sh net-up", out)
        self.assertNotIn("started", out)

    def test_the_own_address_is_enough_and_a_longer_number_is_not_it(self):
        self.assertEqual(self.check(["127.0.0.1", "127.78.0.2"], "10.78.0.2"), (0, "started\n"))
        self.assertEqual(self.check(["127.78.0.12"], "10.78.0.1")[0], 1)


class MacTogether(unittest.TestCase):
    def test_macos_hosted_takes_the_shared_set_the_same_way(self):
        mac, linux = MAC_SH.read_text(encoding="utf-8"), LINUX_SH.read_text(encoding="utf-8")
        self.assertEqual(_func(mac, "relay_peer_now"), _func(linux, "relay_peer_now"))
        hosted = _func(mac, "cmd_hosted")
        self.assertIn("orbit|mission1|tower|together) ;;", hosted)
        self.assertIn('export D1_NET_SELF="${peer%% *}" D1_PLAYER_NAME="${peer#* }"', hosted)
        self.assertIn("D1_RELAY_KEY D1_SERVERS D1_NET_SELF", hosted)
        self.assertIn('die "$TOGETHER_UNSUPPORTED"', hosted)
        menu = (REPO / "macos" / "Play-macOS.command").read_text(encoding="utf-8")
        self.assertIn("play together ;;", menu)
        for solo in ("play orbit", "play mission1", "play tower"):
            self.assertNotIn(solo, menu)


class NativeRebuild(unittest.TestCase):
    def test_source_files_from_the_future_ask_for_one_build_only(self):
        tree = ast.parse((REPO / "native" / "launcher" / "d1-native-launcher.py").read_text(encoding="utf-8"))
        fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "native_built")
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            (home / "Makefile").write_text("")
            (home / "d1native").write_text("")
            ns = {"D1N_HOME": home, "os": os, "time": time, "native_ready": lambda: False}
            exec(compile(ast.Module([fn], []), "native_built", "exec"), ns)
            os.utime(home / "Makefile", (time.time() + 5 * 3600,) * 2)   # unpacked five hours west of its maker
            os.utime(home / "d1native", (time.time() - 60,) * 2)
            self.assertEqual(ns["native_built"](), "stale")
            os.utime(home / "d1native", (time.time() + 1,) * 2)   # built
            self.assertEqual(ns["native_built"](), "ok")


if __name__ == "__main__":
    unittest.main()
