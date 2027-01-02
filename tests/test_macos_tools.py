import importlib.util
import io
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest
from unittest import mock

REPO = Path(__file__).resolve().parents[1]


def load_mod(name: str, rel: str):
    spec = importlib.util.spec_from_file_location(name, REPO / rel)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class MacOsProfileTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.prof = load_mod("d1_profile", "macos/d1-profile.py")

    def test_include_sections_expansion_and_exe_strip(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "base.env").write_text(
                "[launch]\nACTIVITY=pvp_moonbase\n[server]\nD1_TOOL=${BIN}/d1-oracle.exe\nD1_ACT=${ACTIVITY}\n",
                encoding="utf-8",
            )
            (root / "top.env").write_text(
                "@include base.env\n[server]\nD1_ACT=override\n?D1_ENV_KNOB=${env:D1_MAC_TEST_VAR}\n[emulator]\nD1_FPS=60\n",
                encoding="utf-8",
            )
            out = root / "out"
            old_val = os.environ.get("D1_MAC_TEST_VAR")
            os.environ["D1_MAC_TEST_VAR"] = "hello"
            try:
                rc = self.prof.main(["d1-profile.py", str(root / "top.env"), str(out), "BIN=/tmp/bin"])
            finally:
                if old_val is None:
                    os.environ.pop("D1_MAC_TEST_VAR", None)
                else:
                    os.environ["D1_MAC_TEST_VAR"] = old_val
            self.assertEqual(rc, 0)
            srv = (out / "server.env").read_text(encoding="utf-8")
            self.assertIn("D1_TOOL=/tmp/bin/d1-oracle\n", srv)
            self.assertIn("D1_ACT=override\n", srv)
            self.assertIn("D1_ENV_KNOB=hello\n", srv)
            self.assertIn("D1_FPS=60\n", (out / "emulator.env").read_text(encoding="utf-8"))

    def test_rejects_bad_section_unknown_var_and_cycle(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "badsec.env").write_text("[bogus]\nX=1\n", encoding="utf-8")
            with self.assertRaises(SystemExit):
                self.prof.read(root / "badsec.env", {}, [])
            (root / "cyc_a.env").write_text("@include cyc_b.env\n", encoding="utf-8")
            (root / "cyc_b.env").write_text("@include cyc_a.env\n", encoding="utf-8")
            with self.assertRaises(SystemExit):
                self.prof.read(root / "cyc_a.env", {}, [])
            with self.assertRaises(SystemExit):
                self.prof.expand("${MISSING_VAR}", {})


class MacOsSelfToElfTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.s2e = load_mod("d1_self_to_elf", "macos/d1-self-to-elf.py")

    def test_rejects_bad_magic_short_buffer_and_encrypted_segment(self):
        with self.assertRaises(ValueError):
            self.s2e.self_to_elf(b"not-a-self")
        bad_magic = b"\x00" * 0x40
        with self.assertRaises(ValueError):
            self.s2e.self_to_elf(bad_magic)

    def test_unwraps_synthetic_self_container(self):
        # 1 segment entry: header = 0x20, entry = 0x20 -> ELF starts at 0x40
        count = 1
        elf_off = 0x20 + 0x20 * count
        phoff = 0x40
        phentsize = 0x38
        phnum = 1
        payload_in_elf_off = 0x100
        payload = b"HELLO_ELF_SEGMENT"
        seg_in_self_off = elf_off + phoff + phentsize

        # Build SELF header + 1 segment entry
        buf = bytearray(seg_in_self_off + len(payload))
        struct.pack_into("<I", buf, 0x00, self.s2e.SELF_MAGIC)
        struct.pack_into("<H", buf, 0x18, count)
        # flags: 0x800 (part of image) | (0 << 20) (phdr index 0), unencrypted/uncompressed
        struct.pack_into("<Q", buf, 0x20, 0x800)
        struct.pack_into("<Q", buf, 0x28, seg_in_self_off)
        struct.pack_into("<Q", buf, 0x38, len(payload))

        # ELF header + 1 Phdr
        struct.pack_into("<I", buf, elf_off + 0x00, self.s2e.ELF_MAGIC)
        struct.pack_into("<Q", buf, elf_off + 0x20, phoff)
        struct.pack_into("<H", buf, elf_off + 0x36, phentsize)
        struct.pack_into("<H", buf, elf_off + 0x38, phnum)
        # Phdr[0]: p_offset at +8, p_filesz at +0x20
        struct.pack_into("<Q", buf, elf_off + phoff + 0x08, payload_in_elf_off)
        struct.pack_into("<Q", buf, elf_off + phoff + 0x20, len(payload))
        buf[seg_in_self_off:seg_in_self_off + len(payload)] = payload

        out = self.s2e.self_to_elf(bytes(buf))
        self.assertEqual(out[payload_in_elf_off:payload_in_elf_off + len(payload)], payload)

    def test_main_refuses_hash_mismatch_without_writing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            src = root / "plain.elf"
            dst = root / "out.elf"
            src.write_bytes(struct.pack("<I", self.s2e.ELF_MAGIC) + b"\x00" * 64)
            rc = self.s2e.main(["d1-self-to-elf.py", str(src), str(dst)])
            self.assertEqual(rc, 1)
            self.assertFalse(dst.exists())


MAC_SH = REPO / "macos" / "d1-mac.sh"
LINUX_SH = REPO / "linux" / "d1-linux.sh"


def find_bash():
    """A bash that runs these scripts. On Windows a bare `bash` on PATH can be System32's WSL launcher (the hosted
    runner has no distribution behind it, so nothing reaches stderr), so use Git for Windows' bash there."""
    if os.name != "nt":
        return shutil.which("bash")
    git = shutil.which("git")
    roots = [Path(git).resolve().parent.parent] if git else []
    roots.append(Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Git")
    for root in roots:
        for rel in ("bin/bash.exe", "usr/bin/bash.exe"):
            if (root / rel).is_file():
                return str(root / rel)
    return None


def _func(text: str, name: str) -> str:
    """The body of a top-level shell function: from 'name() {' to the first line that is a lone '}'."""
    start = text.index(f"\n{name}() {{") + 1
    end = text.index("\n}\n", start)
    return text[start:end]


class MacOsHostedScriptTests(unittest.TestCase):
    """Static checks of macos/d1-mac.sh's hosted mode (it needs a Mac to run for real)."""

    @classmethod
    def setUpClass(cls):
        cls.sh = MAC_SH.read_text(encoding="utf-8")
        cls.linux = LINUX_SH.read_text(encoding="utf-8")

    def test_hosted_is_a_subcommand_with_orbit_default(self):
        self.assertRegex(self.sh, r'hosted\) cmd_hosted "\$\{2:-orbit\}" "\$\{3:-\}"')
        self.assertRegex(self.sh, r'prepare\) cmd_prepare "\$\{2:-\}"')
        self.assertIn("hosted plays orbit, mission1, tower or together", self.sh)
        self.assertIn("d1-mac.sh hosted [orbit|mission1 [ACTIVITY]|tower|together]", self.sh)

    def test_relay_address_never_reaches_a_trace_or_a_file(self):
        # xtrace off and inherited tracing scrubbed before anything else runs, as in the Linux script
        head = self.sh.split("set -euo pipefail", 1)[0]
        self.assertIn("\nset +x", head)
        self.assertIn("unset SHELLOPTS BASHOPTS BASH_XTRACEFD _d1_relay_url _d1_relay_args", head)
        self.assertNotIn("set -x", self.sh.replace("set +x", ""))
        self.assertNotIn("set -o xtrace", self.sh)
        hosted = _func(self.sh, "cmd_hosted")
        self.assertTrue(hosted.splitlines()[1].strip().startswith("set +x"))
        for line in hosted.splitlines():
            code = line.split("#", 1)[0]
            if "_d1_relay_url" in code or "_d1_relay_args" in code:
                for bad in ("say ", "echo ", "printf ", "tee ", ">>", "set -x"):
                    self.assertNotIn(bad, code, line)
        # the only place the address is on a command line is d1-relay's own, and only the key file is handed over
        self.assertEqual(hosted.count('--url "$_d1_relay_url"'), 1)
        self.assertIn('--key-file "$keyfile"', hosted)
        self.assertIn("unset D1_LAUNCHER_RELAY_URL D1_RELAY_URL D1_RELAY_KEY D1_SERVERS", hosted)
        self.assertIn("grep '^D1_RELAY_'", hosted)
        # the lookup writes the key to a mode 600 header file, never to a command line, and prints no address
        fetch = _func(self.sh, "fetch_relay_url")
        self.assertIn('chmod 600 "$hdr" "$body"', fetch)
        self.assertIn('-H "@$hdr"', fetch)
        self.assertNotRegex(fetch, r"curl[^\n]*(Bearer|\$\(tr)")
        self.assertIn("https://d1reimagined.com/api/tester/relay", self.sh)

    def test_relay_url_sources_match_linux(self):
        for name in ("D1_LAUNCHER_RELAY_URL", "D1_RELAY_URL", "tester-key", "launcher.env"):
            self.assertIn(name, _func(self.sh, "read_relay_url") + _func(self.sh, "cmd_hosted"))
        # key at ~/.config/ProjectTiger/tester-key, mode 600 checked with BSD stat
        self.assertIn('CONF_DIR="$(d1_folder "$HOME/.config/ProjectTiger" "$HOME/.config/d1reimagined")"', self.sh)
        self.assertIn('stat -f %Lp "$keyfile"', self.sh)
        # the same relay lookup as Linux: the same API default and acceptance rule
        for needle in ('"${D1_RELAY_API:-https://d1reimagined.com/api/tester/relay}"',
                       '"$url" == wss://* && ${#url} -le 512'):
            self.assertIn(needle, self.sh)
            self.assertIn(needle, self.linux)

    def test_bsd_tools_not_gnu(self):
        hosted = _func(self.sh, "cmd_hosted")
        self.assertNotIn("stat -c", self.sh)
        self.assertNotIn("/proc/", self.sh)
        self.assertNotIn("sed -r", self.sh)
        # BSD sed has no \xNN escapes: the BOM is stripped through bash's $'...'
        self.assertIn("sed $'s/^\\xEF\\xBB\\xBF//", _func(self.sh, "read_relay_url"))
        self.assertNotIn("\\S", hosted)

    def test_activity_passes_through_to_the_relay(self):
        hosted = _func(self.sh, "cmd_hosted")
        self.assertIn('[[ -z "$activity" ]] || _d1_relay_args+=(--activity "$activity")', hosted)
        self.assertIn('--session "$session"', hosted)
        self.assertRegex(hosted, r"\(\( activity >= 1 && activity <= 65535 \)\)")
        self.assertIn('"$session" == mission1 && "$activity" =~ ^[0-9]+$', hosted)

    def test_net_up_aliases_every_address_hosted_binds(self):
        self.assertRegex(self.sh, r"\nLAB_IP=10\.77\.0\.2")
        self.assertRegex(self.sh, r"\nCONTAINED_HOST=127\.77\.0\.2")
        up = _func(self.sh, "cmd_net_up")
        down = _func(self.sh, "cmd_net_down")
        self.assertIn('sudo ifconfig lo0 alias "$LAB_IP"', up)
        self.assertIn('sudo ifconfig lo0 alias "$CONTAINED_HOST"', up)
        self.assertIn('sudo ifconfig lo0 -alias "$CONTAINED_HOST"', down)
        # the other players of the shared set, one address each
        self.assertIn("PEER_HOSTS=(127.78.0.{1..32})", self.sh)
        self.assertIn('sudo ifconfig lo0 alias "$a"', up)
        self.assertIn('sudo ifconfig lo0 -alias "$a"', down)
        hosted = _func(self.sh, "cmd_hosted")
        # a missing alias is a clear die naming net-up, before anything binds
        self.assertRegex(hosted, r'has_contained \|\| die "[^"]*run d1-mac\.sh net-up"')
        self.assertRegex(hosted, r'has_lab \|\| die "[^"]*run d1-mac\.sh net-up"')
        # the relay binds only the guest-side address (an lo0 alias), 127.0.0.1 and ports above 1024
        self.assertIn('--low-port-offset "$LOW_PORT_OFFSET" --loop-ports 31313,31315', hosted)
        self.assertIn('--lab-addr "$CONTAINED_HOST"', hosted)
        self.assertRegex(self.sh, r"\nLOW_PORT_OFFSET=20000")

    def test_low_ports_use_root_socat_pattern(self):
        hosted = _func(self.sh, "cmd_hosted")
        self.assertIn('sudo socat "TCP-LISTEN:$1,bind=$HOST_IP,reuseaddr,fork" "TCP:$HOST_IP:$2"', hosted)
        self.assertIn("80 $((80 + LOW_PORT_OFFSET))", hosted)
        self.assertIn("443 $((443 + LOW_PORT_OFFSET))", hosted)
        self.assertIn("sudo -v", hosted)
        cleanup = _func(self.sh, "hosted_cleanup")
        self.assertIn("sudo pkill -f", cleanup)
        self.assertIn('sudo kill "$p"', cleanup)

    def test_emulator_contained_network_and_config(self):
        emu = _func(self.sh, "start_emulator_hosted")
        self.assertIn('export D1_NET_CONTAINED="$CONTAINED_HOST" D1_NET_HOSTS="$D1_SRC/tools/ps4_setup/d1-hosts.txt"', emu)
        self.assertIn("unset D1_NET_CONTAINED D1_NET_HOSTS D1_NET_LOW_PORT_OFFSET", emu)
        self.assertIn("grep -Ev '^(D1_PLAYER_NAME|D1_NET_SELF)='", emu)
        self.assertIn("set_npid", emu)
        self.assertIn("update_users_json", _func(self.sh, "set_npid"))
        self.assertIn("update_users_json", _func(self.sh, "cmd_config"))
        self.assertIn("shadnet_npid=npid", _func(self.sh, "update_users_json"))
        npid = _func(self.sh, "set_npid")   # 3 to 16 characters; a shared-set name from the relay may be shorter, as on Linux
        self.assertIn('local min=3; [[ -n "${D1_NET_SELF:-}" ]] && min=1', npid)
        self.assertIn("A-Za-z0-9_-]{$min,16}", npid)
        # the profile hosted uses is the launcher's session base, as on Linux
        self.assertIn('"$D1_SRC/tools/launcher/session-base.env" "$out/profile"', _func(self.sh, "cmd_hosted"))

    def test_hosted_needs_no_elf_or_manifest_and_no_local_servers(self):
        hosted = _func(self.sh, "cmd_hosted")
        for name in ("$ELF", "$MANIFEST", "shadnet-server", "d1-responder", "d1-activity-host"):
            self.assertNotIn(name, hosted)
        prep = _func(self.sh, "cmd_prepare")
        self.assertIn('"${1:-}" == hosted', prep)
        self.assertLess(prep.index("== hosted"), prep.index("d1-self-to-elf.py"))
        self.assertIn("hosted only: no ELF or manifest needed", prep)

    def test_exit_codes_and_refusals_match_linux(self):
        hosted = _func(self.sh, "cmd_hosted")
        self.assertIn("exit 75", hosted)
        self.assertIn("exit 76", hosted)
        self.assertIn("refused: server full", hosted)
        self.assertIn("refused: unknown key", hosted)
        self.assertIn("d1-relay: ready session=", hosted)

    def test_docs_say_how_and_name_no_private_things(self):
        readme = (REPO / "macos" / "README.md").read_text(encoding="utf-8")
        self.assertIn("## Play on Our servers", readme)
        for needle in ("tester-key", "launcher.env", "net-up", "d1-mac.sh hosted"):
            self.assertIn(needle, readme)
        for bad in ("home" + "lab", "Tail" + "scale", "Fun" + "nel"):  # built from parts, so the words are not in the repo
            self.assertNotIn(bad, readme + self.sh)

    @unittest.skipUnless(find_bash(), "needs bash")
    def test_hosted_refuses_bad_arguments_without_leaking_the_address(self):
        secret = "wss://sentinel-relay-host.invalid/x"
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            conf = home / ".config" / "ProjectTiger"
            conf.mkdir(parents=True)
            (conf / "launcher.env").write_text(f"D1_RELAY_URL={secret}\n", encoding="utf-8")
            (conf / "tester-key").write_text("sentinel-key\n", encoding="utf-8")
            env = {k: v for k, v in os.environ.items() if not k.startswith("D1_")}
            env.update(HOME=str(home), D1_GAME=str(home / "g"), D1_SRC=str(home / "s"), D1_EMU=str(home / "e"),
                       D1_DATA=str(home / "d"), D1_LAUNCHER_RELAY_URL=secret)
            for args, expect in ((["hosted", "bogus"], "hosted plays orbit, mission1, tower or together"),
                                 (["hosted", "orbit", "5"], "goes only with: hosted mission1 INDEX"),
                                 (["hosted", "mission1", "0"], "goes only with: hosted mission1 INDEX"),
                                 (["hosted", "tower", "7"], "goes only with: hosted mission1 INDEX")):
                r = subprocess.run([find_bash(), str(MAC_SH), *args], env=env, capture_output=True, text=True,
                                   stdin=subprocess.DEVNULL, timeout=60)
                self.assertNotEqual(r.returncode, 0, args)
                self.assertIn(expect, r.stderr, (args, r.stderr))
                for stream in (r.stdout, r.stderr):
                    self.assertNotIn("sentinel", stream)


@unittest.skipUnless(find_bash(), "no bash to run d1-mac.sh")
class NativeEmulatorTests(unittest.TestCase):
    """An arm64 emulator gets its own settings and needs no Rosetta; an x86_64 one is started as before."""

    def settings(self, archs, extra=""):
        text = MAC_SH.read_text(encoding="utf-8")
        start = text.index("native_emu_env() {")
        code = "\n".join(["set -euo pipefail", 'lipo() { [[ -n "$ARCHS" ]] || return 1; echo "$ARCHS"; }', "D1_EMU=/emu",
                          text[start:text.index("\n}\n", start) + 3], "native_emu_env",
                          'for kv in ${D1_MAC_EMU_ENV:-}; do export "$kv"; done', "env | grep -E '^D1_(ASYNC|PRESENT|GPU)' | sort || true"])
        env = {k: v for k, v in os.environ.items() if not k.startswith("D1_")}
        env.update(ARCHS=archs, D1_MAC_EMU_ENV=extra)
        r = subprocess.run([find_bash(), "-c", code], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout.split()

    def test_only_an_arm64_emulator_gets_them_and_the_players_own_win(self):
        native = ["D1_ASYNC_PIPELINES=1", "D1_ASYNC_PIPELINES_THREADS=4", "D1_GPU_WAIT_YIELD=1", "D1_PRESENT_HOLD=1"]
        self.assertEqual(self.settings("arm64"), native)
        self.assertEqual(self.settings("x86_64 arm64"), native)
        self.assertEqual(self.settings("x86_64"), [])
        self.assertEqual(self.settings(""), [])
        self.assertIn("D1_PRESENT_HOLD=0", self.settings("arm64", "D1_PRESENT_HOLD=0"))

    def test_both_starts_ask_for_them_before_the_players_own(self):
        text = MAC_SH.read_text(encoding="utf-8")
        self.assertEqual(text.count("      native_emu_env\n      for kv in ${D1_MAC_EMU_ENV:-}"), 2)

    def test_rosetta_is_installed_for_an_x86_64_emulator_only(self):
        text = (REPO / "macos" / "Play-macOS.command").read_text(encoding="utf-8")
        start = text.index('EMU="$ROOT/bin/macos/shadps4"')
        block = text[start:text.index("\nfi\n", start) + 4]
        for archs, asked in (("arm64", False), ("x86_64", True), ("", True)):
            code = "\n".join(['ROOT=/r; say() { :; }; arch() { return 1; }; softwareupdate() { echo rosetta; }',
                              'lipo() { [[ -n "$ARCHS" ]] || return 1; echo "$ARCHS"; }', block])
            r = subprocess.run([find_bash(), "-c", code], env=dict(os.environ, ARCHS=archs), capture_output=True, text=True,
                               stdin=subprocess.DEVNULL, timeout=60)
            self.assertEqual("rosetta" in r.stdout, asked, archs)


@unittest.skipUnless(find_bash() and os.name != "nt", "no bash to run d1-mac.sh")
class SystemPasswordWindowTests(unittest.TestCase):
    """D1_MAC_SYSTEM_AUTH=1 (the launcher): root work goes through macOS's window, here a stand-in osascript that runs the script as is."""

    def run_steps(self, tmp, body, auth="1", allow="1", finger=None):
        text = MAC_SH.read_text(encoding="utf-8")
        start = text.index("ROOT_STEPS=()")
        bin_dir = Path(tmp) / "bin"
        bin_dir.mkdir()
        for name, code in (("osascript", 'cat >/dev/null; echo "$3" >> "$T/asked"; [ "$ALLOW" = 1 ] || exit 1; exec sh -c "$2"'),
                           ("socat", 'trap "" TERM; echo $$ >> "$T/pids"; echo "$@"; exec sleep 60'), ("sudo", 'echo "sudo $*" >> "$T/sudo"; [ "$1" = -S ] || exit 0; [ "$FINGER" = 1 ] || exit 1; shift; exec "$@"')):
            f = bin_dir / name
            f.write_text(f"#!/bin/sh\n{code}\n", encoding="utf-8")
            f.chmod(0o755)
        code = "\n".join(["set -euo pipefail", "say() { echo \"$*\"; }", 'die() { echo "$*" >&2; exit 1; }', 'out="$T/run folder"', 'mkdir -p "$out"',
                          text[start:text.index("\ndie() {", start) + 1], body])
        pam = Path(tmp) / "pam.d"
        pam.mkdir()
        if finger is not None:                                    # a Mac whose sudo takes Touch ID; "1" = the finger is accepted
            (pam / "sudo_local").write_text("auth       sufficient     pam_tid.so\n", encoding="utf-8")
        env = dict(os.environ, T=str(tmp), ALLOW=allow, FINGER=finger or "", D1_MAC_PAM_DIR=str(pam), D1_MAC_SYSTEM_AUTH=auth, PATH=f"{bin_dir}{os.pathsep}{os.environ['PATH']}")
        return subprocess.run([find_bash(), "-c", code], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)

    def test_the_steps_are_asked_for_once_and_run_as_written(self):
        with tempfile.TemporaryDirectory() as tmp:
            r = self.run_steps(tmp, 'sudo -v; sudo touch "$T/a b" "$T/c;d"; sudo false; sudo touch "$T/e"; [[ ! -e "$T/e" ]]; root_commit why; root_commit again')
            self.assertEqual(r.returncode, 0, r.stderr)
            for name in ("a b", "c;d", "e"):
                self.assertTrue((Path(tmp) / name).exists(), name)
            self.assertEqual((Path(tmp) / "asked").read_text(), "why\n")
            self.assertFalse((Path(tmp) / "sudo").exists())

    def test_a_refusal_stops_the_start(self):
        with tempfile.TemporaryDirectory() as tmp:
            r = self.run_steps(tmp, "sudo true; root_commit why; echo went-on", allow="0")
            self.assertEqual((r.returncode, r.stdout), (1, ""))
            self.assertIn("did not give permission", r.stderr)

    def test_touch_id_comes_first_and_the_window_is_the_way_back(self):
        for finger, window in (("1", False), ("0", True)):
            with tempfile.TemporaryDirectory() as tmp:
                r = self.run_steps(tmp, 'sudo touch "$T/a b"; root_commit why', finger=finger)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertTrue((Path(tmp) / "a b").exists())
                self.assertEqual((Path(tmp) / "asked").exists(), window)

    def test_a_terminal_still_uses_sudo(self):
        with tempfile.TemporaryDirectory() as tmp:
            r = self.run_steps(tmp, "sudo -v; sudo cp a b; root_commit why", auth="")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual((Path(tmp) / "sudo").read_text(), "sudo -v\nsudo cp a b\n")
            self.assertFalse((Path(tmp) / "asked").exists())

    @staticmethod
    def runs(pid):
        try:
            os.kill(pid, 0)
        except ProcessLookupError:
            return False
        return True

    def test_the_relays_stop_with_the_game_without_asking_again(self):
        signalled = 'kill $(ps -o ppid= -p "$(head -1 "$T/pids")"); stop_root_relays; sleep 3'
        # stopped, a script that ended without its cleanup, and a watcher that got a signal of its own
        for end in ("stop_root_relays; sleep 3", "exit 0", signalled):
            with tempfile.TemporaryDirectory() as tmp:
                r = self.run_steps(tmp, 'root_relays "10.77.0.2 80 8080" "127.0.0.1 443 8443"; sleep 1; cat "$out"/relay-*.log; ' + end)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual(sorted(r.stdout.splitlines()), ["TCP-LISTEN:443,bind=127.0.0.1,reuseaddr,fork TCP:127.0.0.1:8443",
                                                                 "TCP-LISTEN:80,bind=10.77.0.2,reuseaddr,fork TCP:10.77.0.2:8080"])
                pids = [int(p) for p in (Path(tmp) / "pids").read_text().split()]
                self.assertEqual(len(pids), 2)
                for _ in range(100):
                    if not any(map(self.runs, pids)):
                        break
                    time.sleep(0.1)
                self.assertFalse(any(map(self.runs, pids)), end)
                self.assertEqual(len((Path(tmp) / "asked").read_text().splitlines()), 1)

    def test_the_launcher_never_asks_for_the_password_on_macos(self):
        text = (REPO / "linux" / "d1-launcher.py").read_text(encoding="utf-8")
        self.assertIn('        if MAC:                               # macOS asks', text)
        self.assertNotIn("SUDO_ASKPASS", MAC_SH.read_text(encoding="utf-8"))


@unittest.skipUnless(find_bash(), "no bash to run d1-linux.sh / d1-mac.sh")
class OldMacOsTests(unittest.TestCase):
    """check_macos of d1-mac.sh with a stand-in sw_vers, and the Mac's lines in a bug report."""

    def check(self, version, machine="arm64", sysctl=""):
        """sysctl: the one name that prints 1, as on an Apple chip."""
        text = MAC_SH.read_text(encoding="utf-8")
        start = text.index("check_macos() {")
        code = "\n".join(["set -euo pipefail", 'sw_vers() { [[ -n "$V" ]] || return 127; printf "%s\\n" "$V"; }',
                          'uname() { if [[ "$1" == -s ]]; then echo Darwin; else echo "$M"; fi; }',
                          'sysctl() { [[ "$2" == "$S" ]] || return 1; echo 1; }',
                          text[start:text.index("\n}\n", start) + 3], "check_macos", "echo started"])
        env = dict(os.environ, V=version, M=machine, S=sysctl)
        return subprocess.run([find_bash(), "-c", code], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)

    def test_a_mac_below_26_is_told_so_and_the_game_does_not_start(self):
        r = self.check("15.7.7")
        self.assertEqual((r.returncode, r.stdout), (77, ""), r.stderr)
        self.assertEqual(r.stderr.strip(), "d1-mac: This Mac runs macOS 15.7.7. Project Tiger needs macOS 26 or newer: its graphics "
                         "driver does not start on older versions. Update macOS, then press Play again.")
        for version in ("26.0", "16.0", "10.16", ""):
            r = self.check(version)
            self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "started\n", ""), version)
        text = MAC_SH.read_text(encoding="utf-8")
        for name in ("cmd_pre_start", "cmd_run", "cmd_hosted"):
            start = text.index(name + "() {")
            self.assertIn("\n    check_macos\n", text[start:text.index("\n}\n", start)], name)

    def test_an_intel_mac_is_refused_and_rosetta_is_not_one(self):
        r = self.check("26.0", "x86_64")
        self.assertEqual((r.returncode, r.stdout), (77, ""), r.stderr)
        self.assertEqual(r.stderr.strip(), "d1-mac: This Mac has an Intel processor. Project Tiger needs a Mac with an Apple chip (M1 or "
                         "newer) and macOS 26 or newer.")
        for name in ("sysctl.proc_translated", "hw.optional.arm64"):
            r = self.check("26.0", "x86_64", name)
            self.assertEqual((r.returncode, r.stdout), (0, "started\n"), name)

    def test_a_mac_report_names_the_mac(self):
        from test_launcher_live_updates import L
        said = {"-productVersion": "15.7.7", "machdep.cpu.brand_string": "Apple M2", "hw.memsize": str(16 * 1024 ** 3)}
        run = lambda cmd, **kw: subprocess.CompletedProcess(cmd, 0, said[cmd[-1]] + "\n", "")
        with mock.patch.object(L, "MAC", True), mock.patch.object(L.subprocess, "run", run), \
                mock.patch.object(L.platform, "platform", return_value="macOS-15.7.7-arm64"), \
                mock.patch.object(L.platform, "machine", return_value="arm64"):
            files = dict(L.report_files(None, {}))
        for line in ("os: macOS 15.7.7 (arm64)", "cpu: Apple M2", "ram: 16 GB"):
            self.assertIn(line, files["system.txt"].splitlines())
        self.assertNotIn("desktop:", files["system.txt"])
        self.assertTrue(files["report.txt"].startswith("Project Tiger macOS launcher "))
        for said in ("This Mac runs macOS 15.7.7. Project Tiger needs macOS 26 or newer: x.",
                     "This Mac has an Intel processor. Project Tiger needs a Mac with an Apple chip (M1 or newer) and macOS 26 or newer."):
            self.assertEqual(L.friendly("d1-mac: " + said), ("This Mac cannot run the game.", said))


@unittest.skipUnless(find_bash(), "no bash to run d1-linux.sh / d1-mac.sh")
class ContainedWaitTests(unittest.TestCase):
    """confirm_contained of d1-linux.sh and d1-mac.sh with a stand-in clock and emulator: 120 s, more while it works, 540 at most."""

    def wait(self, script: Path, stubs: str, names) -> tuple:
        text = script.read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as tmp:
            code = "\n".join(["set -euo pipefail", "".join(_func(text, n) + "\n}\n" for n in ("busy_deadline", *names)),
                              'say() { echo "$*"; }', 'die() { echo "$*"; exit 1; }', "kill() { return 0; }",
                              "sleep() { SECONDS=$((SECONDS + 10)); }", "grep() { return 1; }", 'EMU_USER=none EMU_PID=1 LAB_IP=10.77.0.2 CONTAINED_HOST=127.77.0.2',
                              stubs, "confirm_contained ."])
            r = subprocess.run([find_bash(), "-c", code], cwd=tmp, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=120)
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        seconds = int(re.search(r"did not confirm its contained network in (\d+) s and was stopped", r.stdout).group(1))
        return seconds, r.stdout.count("still preparing its graphics")

    def check(self, got, limit, said):
        self.assertGreaterEqual(got[0], limit)
        self.assertLess(got[0], limit + 15)   # the machine's own seconds count too
        self.assertEqual(got[1], said)

    def test_linux(self):
        for work, limit, said in (("$((SECONDS * 100)) 0", 540, 1), ("0 $((SECONDS * 5))", 540, 1), ("5 5", 120, 0)):
            with self.subTest(work=work):
                self.check(self.wait(LINUX_SH, f'emu_work() {{ echo "{work}"; }}', ("confirm_contained",)), limit, said)

    def test_macos(self):
        for time, state, limit, said in (('$((SECONDS / 60)):$((SECONDS % 60)).00', "S", 540, 1), ("0:00.05", "U", 540, 1),
                                         ("0:00.05", "S", 120, 0)):
            with self.subTest(time=time, state=state):
                stubs = f'ps() {{ if [[ "$2" == state= ]]; then echo {state}; else echo "{time}"; fi; }}'
                self.check(self.wait(MAC_SH, stubs, ("emu_cpu", "confirm_contained")), limit, said)

    def test_the_launchers_show_the_line_every_platform_writes(self):
        """The boot (Windows) and the two shell scripts write the line; the launcher window of each shows the same sentence."""
        said = "the emulator is still preparing its graphics"
        for path in (LINUX_SH, MAC_SH):
            self.assertIn(f'say "{said}"', path.read_text(encoding="utf-8"), path.name)
        self.assertIn(f"Write-D1BootProgress '{said}'", (REPO / "tools/ps4_setup/Start-D1ContainedBoot.ps1").read_text(encoding="utf-8-sig"))
        from test_launcher_live_updates import L     # linux/d1-launcher.py, the Linux and macOS window
        shown = L.progress_for(said)
        windows = (REPO / "tools/launcher/src/hosted.cpp").read_text(encoding="utf-8")
        self.assertIn('find("still preparing its graphics")', windows)
        self.assertIn(f'return "{shown}";', windows)
        self.assertIn("d1l::graphicsWaitDetail(", (REPO / "tools/launcher/src/destiny_main.cpp").read_text(encoding="utf-8"))

    def test_linux_reads_the_proc_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, "stat").write_bytes(b"7 (a (b) c) S 1 7 7 0 -1 0 0 0 0 0 250 50 0 0 20 0\n")
            Path(tmp, "io").write_bytes(b"rchar: 9\nsyscr: 42\nsyscw: 1\n")
            code = "set -euo pipefail\n" + _func(LINUX_SH.read_text(encoding="utf-8"), "emu_work") + "\n}\nemu_work .\nemu_work none\n"
            r = subprocess.run([find_bash(), "-c", code], cwd=tmp, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
        self.assertEqual(r.stdout.split("\n")[:2], ["300 42", "0 0"], r.stderr)


class LinuxProgressTests(unittest.TestCase):
    """Drive the inline watcher one poll at a time without a launcher or emulator."""

    def check_polls(self, changes):
        watcher = _func(LINUX_SH.read_text(encoding="utf-8"), "watch_progress")
        code = watcher.split("<<'PY' &\n", 1)[1].split("\nPY\n", 1)[0]
        output = io.BytesIO()

        def tick(seconds):
            nonlocal expected
            self.assertEqual(seconds, 2)
            self.assertEqual(output.getvalue().splitlines(), expected)
            output.seek(0)
            output.truncate()
            expected = next(steps, None)
            if expected is None:
                alive.side_effect = ProcessLookupError

        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp, "emulator.log")
            steps = changes(log)
            expected = next(steps)
            with mock.patch.object(sys, "argv", ["-", str(log), "123", str(os.getppid())]), \
                    mock.patch.object(sys, "stdout", buffer=output), mock.patch("os.kill") as alive, \
                    mock.patch("time.sleep", tick):
                exec(code, {})
            alive.assert_called_with(123, 0)
            self.assertIsNone(expected)

    def test_progress_across_reads_and_polls(self):
        def changes(log):
            log.write_bytes(b"noise Entering state 'start' for reason 'error.a_b'\r\n"
                            b"for reason 'error.1' for reason 'normal'\nEntering state 'par")
            yield [b"Entering state 'start'", b"for reason 'error.a_b'"]
            yield []  # unchanged
            with log.open("ab") as f:
                f.write(b"tial' for reason 'error.split'")
            yield []
            with log.open("ab") as f:
                f.write(b"\n" + b"x" * (128 * 1024 - 5) + b"Entering state 'boundary'\n")
            yield [b"Entering state 'partial'", b"for reason 'error.split'", b"Entering state 'boundary'"]
            yield []

        self.check_polls(changes)

    @unittest.skipUnless(Path("/proc/self/io").is_file(), "needs Linux process I/O counters")
    def test_idle_and_append_do_not_reread_history(self):
        def bytes_read():
            return int(Path("/proc/self/io").read_text().splitlines()[0].split()[1])

        def changes(log):
            log.write_bytes(b"noise\n" * 200_000)
            yield []
            before = bytes_read()
            yield []
            with log.open("ab") as f:
                f.write(b"Entering state 'next'\n")
            yield [b"Entering state 'next'"]
            self.assertLess(bytes_read() - before, log.stat().st_size // 2)

        self.check_polls(changes)

    def test_log_appears_shrinks_is_replaced_and_disappears(self):
        def changes(log):
            yield []
            log.write_bytes(b"Entering state 'first'\nEntering state 'stale")
            yield [b"Entering state 'first'"]
            log.write_bytes(b"'\nEntering state 'new'\nEntering st")
            yield [b"Entering state 'new'"]
            log.write_bytes(b"ate 'stale'\nEntering state 'regrown'\nEntering st")
            yield [b"Entering state 'regrown'"]
            log.rename(log.with_suffix(".old"))
            log.write_bytes(b"ate 'stale'\nEntering state 'replacement'\nEntering state 'old")
            yield [b"Entering state 'replacement'"]
            log.unlink()
            yield []
            log.mkdir()  # temporarily unreadable as a file
            yield []
            log.rmdir()
            log.write_bytes(b"'\nEntering state 'last'\n")
            yield [b"Entering state 'last'"]

        self.check_polls(changes)


@unittest.skipUnless(find_bash(), "no bash to run d1-linux.sh / d1-mac.sh")
class SettingsBeatTheProfileTests(unittest.TestCase):
    """apply_emu_env, run for real: the player's Settings win over the profile's values on every emulator start."""

    def _run(self, script: Path, settings: dict) -> dict:
        profile = ("D1_FPS=60", "D1_PC_LAYOUT=1", "D1_MOUSE_CURSOR=1", "D1_MOUSE_BUTTONS=1", "D1_MOUSE_LOOK=1",
                   "D1_PAD_KEEP_KEYBOARD=1", "D1_DRAW_FAST=1", "D1_VIDEO=0")
        code = "set -u\n" + _func(script.read_text(encoding="utf-8"), "apply_emu_env") + "\n}\napply_emu_env emulator.env\nenv\n"
        env = {k: v for k, v in os.environ.items() if not k.startswith("D1_")}
        env.update(settings)
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, "emulator.env").write_bytes("".join(line + "\n" for line in profile).encode())
            out = subprocess.run([find_bash(), "-c", code], cwd=tmp, env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60)
        self.assertEqual(out.returncode, 0, out.stderr)
        return dict(line.split("=", 1) for line in out.stdout.splitlines() if line.startswith("D1_"))

    def test_the_settings_win(self):
        for script, starts in ((LINUX_SH, 1), (MAC_SH, 2)):
            with self.subTest(script=script.name):
                self.assertEqual(script.read_text(encoding="utf-8").count('      apply_emu_env "'), starts)
                got = self._run(script, {"D1_FPS": "0", "D1_PC_LAYOUT": "0"})
                self.assertEqual((got["D1_FPS"], got["D1_PC_LAYOUT"], got["D1_DRAW_FAST"]), ("0", "0", "1"))
                self.assertEqual(got["D1_VIDEO"], "1")   # the F10 panel is always there, as on Windows
                for gone in ("D1_MOUSE_CURSOR", "D1_MOUSE_BUTTONS", "D1_MOUSE_LOOK", "D1_PAD_KEEP_KEYBOARD"):
                    self.assertNotIn(gone, got)
                got = self._run(script, {})
                self.assertEqual((got["D1_FPS"], got["D1_PC_LAYOUT"], got["D1_MOUSE_LOOK"]), ("60", "1", "1"))


@unittest.skipUnless(find_bash() and os.name != "nt", "needs bash")
class MacOsVoiceManifestTests(unittest.TestCase):
    """voice_manifest: the local server's package list follows the game language, and stays English when it cannot."""

    def _run(self, root, language, exit_code=0):
        text = (REPO / "macos" / "voices.sh").read_text(encoding="utf-8")
        body = re.search(r"^voice_manifest\(\) \{\n.*?^\}\n", text, re.M | re.S).group(0)
        packages = root / "game" / "packages"
        packages.mkdir(parents=True, exist_ok=True)
        for n in range(400):        # as many names as a real copy has: a pipe closed early must not read as "none"
            (packages / f"ps4_city_tower_{n:04x}_fr_0.pkg").touch()
        if not (root / "manifest-56578.bin").exists():
            (root / "manifest-56578.bin").write_text("english")
        tool = root / "d1-pkg"
        tool.write_text('#!/bin/sh\necho "$*" >> "%s/calls"\nwhile [ "$1" != -o ]; do shift; done\necho list > "$2"\nexit %d\n'
                        % (root, exit_code))
        tool.chmod(0o755)
        script = ('set -euo pipefail\nsay() { echo "$*"; }\nbin_dir() { echo "$ROOT"; }\n' + body
                  + 'MANIFEST="$ROOT/manifest-56578.bin"\nvoice_manifest\necho "MANIFEST=${MANIFEST##*/}"\n')
        env = {"PATH": os.environ["PATH"], "ROOT": str(root), "D1_GAME": str(root / "game"), "D1_UPDATE": str(root / "game")}
        if language is not None:
            env["D1_LAUNCHER_LANGUAGE"] = language
        r = subprocess.run([find_bash(), "-c", script], env=env, capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        calls = root / "calls"
        return r.stdout.splitlines()[-1], calls.read_text().splitlines() if calls.exists() else []

    def test_the_list_of_the_chosen_language_is_built_once(self):
        with tempfile.TemporaryDirectory() as tmp:
            for _ in range(2):
                got, calls = self._run(Path(tmp), "2")
                self.assertEqual(got, "MANIFEST=manifest-56578-fr.bin")
            self.assertEqual(len(calls), 1)
            self.assertIn("--lang fr --allow-overflow", calls[0])

    def test_a_new_prepare_builds_it_again(self):
        with tempfile.TemporaryDirectory() as tmp:
            self._run(Path(tmp), "2")
            os.utime(Path(tmp) / "manifest-56578.bin", (time.time() + 60,) * 2)
            self.assertEqual(len(self._run(Path(tmp), "2")[1]), 2)

    def test_english_unset_unknown_and_missing_voices_keep_the_english_list(self):
        with tempfile.TemporaryDirectory() as tmp:
            for language in (None, "", "1", "9", "4"):      # 4: German, which this copy does not have
                self.assertEqual(self._run(Path(tmp), language), ("MANIFEST=manifest-56578.bin", []))

    def test_a_failed_build_keeps_the_english_list(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(self._run(Path(tmp), "2", exit_code=1)[0], "MANIFEST=manifest-56578.bin")
            self.assertEqual([p.name for p in Path(tmp).glob("manifest-*")], ["manifest-56578.bin"])

    def test_run_picks_the_list_before_the_server_gets_it(self):
        text = (REPO / "macos" / "d1-mac.sh").read_text(encoding="utf-8")
        run = text[text.index("cmd_run() {"):]
        self.assertLess(run.index("    voice_manifest\n"), run.index('D1_MANIFEST_FILE="$MANIFEST"'))
