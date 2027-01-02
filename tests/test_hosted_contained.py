# SPDX-License-Identifier: GPL-2.0-or-later
"""Hosted servers on the emulator's contained network (the hosted servers, "the VPS"), offline.

Stand-ins only: a relay, an emulator and the Windows network cmdlets are doubles; nothing here starts the real emulator, a server,
the relay to the hosted servers or any network setup, and nothing touches the machine's firewall, hosts file or adapters.

  * the capability test (the ASCII string D1_NET_CONTAINED in the exe) on stand-in exes, also across a read-block edge;
  * the mode rule (launcher.env D1_SERVERS, else hosted in tester mode, local in the lab) for the session and the tester setup;
  * the relay's address in no output, receipt, generated profile, dry run or error text, only d1-relay's own command line;
  * the contained boot against the stand-ins: which gates run for a contained-capable and for an older emulator, the relay's
    --lab-addr, the environment the emulator gets, the listener scope, and a missing confirmation line stopping the emulator by pid;
  * the relay's exact refusals (server full 75, unknown key 76) ending Start-D1Session.ps1, for orbit and mission1, with nothing left;
  * the hosted check lists of d1-tester-setup.ps1 -Json.
"""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
SETUP = REPO / 'tools' / 'ps4_setup'
SESSION = REPO / 'tools' / 'launcher' / 'Start-D1Session.ps1'
BOOT = SETUP / 'Start-D1ContainedBoot.ps1'
TESTER_SETUP = SETUP / 'd1-tester-setup.ps1'
PWSH = shutil.which('pwsh')
WINDOWS = sys.platform == 'win32'
CSC = Path(os.environ.get('SystemRoot', r'C:\Windows')) / 'Microsoft.NET' / 'Framework64' / 'v4.0.30319' / 'csc.exe'
SENTINEL = 'wss://sentinel-relay.example/ws-9f3a1c'

# The plain ws:// grammar (loopback only), the same list and results as hosted_tests.cpp (parseLocalRelay) and client.rs (url_allowed).
WS_ACCEPT = ['ws://127.0.0.1:8475/relay/v1', 'ws://127.0.0.1:8475', 'ws://localhost/relay/v1', 'ws://[::1]:8475/relay/v1', 'WS://LOCALHOST/x',
             'ws://[::1]:80/x', 'ws://127.0.0.1:00080/x', 'ws://127.0.0.1:65535/x']
WS_REJECT = ['ws://localhost?x@evil', 'ws://127.0.0.1:0/x', 'ws://127.0.0.1:65536/x', 'ws://127.0.0.1:99999/x', 'ws://127.0.0.1:+80/x',
             'ws://127.0.0.1:/x', 'ws://127.0.0.1/a b', ' ws://127.0.0.1/x', 'ws://127.0.0.1@evil.example/', 'ws://127.0.0.1.evil.example/x',
             'ws://[::ffff:127.0.0.1]/x', 'ws://2130706433/x', 'ws://127.0.0.2/x', 'ws://10.11.12.5:8475/relay/v1', 'ws://relay.example/relay/v1',
             'ws://0.0.0.0:8475/relay/v1', 'ws://127.0.0.1/a\\b', 'ws://[::1/x', 'http://127.0.0.1/x', '', 'ws://127.0.0.1/' + 'a' * 498]
WS_LONGEST_OK = 'ws://127.0.0.1/' + 'a' * 497
KEY = 'd1t_0123456789ABCDEFGHJKMNPQRSTV'   # placeholder shape only; the tests write it to a throwaway file
NEEDLE = b'D1_NET_CONTAINED'
EMU_REFS = ('System.Windows.Forms.dll', 'System.Drawing.dll')

RELAY_CS = r'''
using System; using System.IO; using System.Threading;
class P { static int Main(string[] a) {
  string f = Environment.GetEnvironmentVariable("FAKE_ARGS");
  if (!string.IsNullOrEmpty(f)) File.WriteAllText(f, string.Join(" ", a) + "\n");
  string e = Environment.GetEnvironmentVariable("FAKE_RELAY_ENV");
  if (!string.IsNullOrEmpty(e)) File.WriteAllText(e, "url_in_env=" + (Environment.GetEnvironmentVariable("D1_LAUNCHER_RELAY_URL") != null) + "\n");
  string mode = Environment.GetEnvironmentVariable("FAKE_MODE") ?? "ready";
  if (mode == "full") { Console.WriteLine("d1-relay: refused: server full"); return 3; }
  if (mode == "key") { Console.WriteLine("d1-relay: refused: unknown key"); return 3; }
  if (mode == "other") { Console.WriteLine("d1-relay: refused: tester key not accepted"); return 3; }
  if (mode == "unknownsession") { Console.WriteLine("d1-relay: refused: unknown session"); return 3; }
  string peer = Environment.GetEnvironmentVariable("FAKE_PEER");
  if (!string.IsNullOrEmpty(peer)) Console.WriteLine(peer);
  if (Environment.GetEnvironmentVariable("FAKE_MOVED") == "1" && string.Join(" ", a).Contains("--move-taken-ports")) Console.WriteLine("d1-relay: moved 8080=28180");
  Console.WriteLine("d1-relay: ready session=s-4242 slot=3");
  Thread.Sleep(120000); return 0; } }
'''
# The stand-in emulator opens an invisible top-level window (FAKE_EMU_WINDOW=0: none) before it does anything else, as the real one has a
# window by the time it logs its network, writes standard error (FAKE_EMU_STDERR) and ends with FAKE_EMU_EXIT (a signed 32-bit code).
EMU_CS = r'''
using System; using System.IO; using System.Threading; using System.Windows.Forms;
class P { [STAThread] static int Main(string[] a) {
  string dir = AppDomain.CurrentDomain.BaseDirectory;
  Form form = null;
  if (Environment.GetEnvironmentVariable("FAKE_EMU_WINDOW") != "0") {
    form = new Form(); form.FormBorderStyle = FormBorderStyle.None; form.Opacity = 0;
    form.StartPosition = FormStartPosition.Manual; form.Location = new System.Drawing.Point(-32000, -32000); form.Size = new System.Drawing.Size(1, 1);
    form.Show(); Application.DoEvents();
  }
  string err = Environment.GetEnvironmentVariable("FAKE_EMU_STDERR");
  if (!string.IsNullOrEmpty(err)) Console.Error.WriteLine(err);
  string seen = Environment.GetEnvironmentVariable("FAKE_EMU_SEEN");
  if (!string.IsNullOrEmpty(seen)) {
    string t = "pid=" + System.Diagnostics.Process.GetCurrentProcess().Id + "\n";
    foreach (string k in new string[] { "D1_NET_CONTAINED", "D1_NET_HOSTS", "D1_GUEST_IP", "D1_LAUNCHER_RELAY_URL", "D1_LAUNCHER_STATUS_FILE", "D1_NET_SELF", "D1_NET_LOW_PORT_OFFSET", "D1_NET_MOVED_PORTS" })
      t += k + "=" + (Environment.GetEnvironmentVariable(k) ?? "<unset>") + "\n";
    File.WriteAllText(seen, t);
  }
  Directory.CreateDirectory(Path.Combine(dir, "user", "log"));
  if (Environment.GetEnvironmentVariable("FAKE_EMU_LINE") == "1") {
    string v = Environment.GetEnvironmentVariable("D1_NET_CONTAINED") ?? "none";
    File.AppendAllText(Path.Combine(dir, "user", "log", "shad_log.txt"),
      "[2026-12-07 00:00:00.000] <Info> core/net/d1_contained.cpp:1: D1 contained network: 10.77.0.2 -> " + v + ", 3 names, everything else refused\n");
  }
  int life; if (!int.TryParse(Environment.GetEnvironmentVariable("FAKE_EMU_LIFE_MS"), out life)) life = 3000;
  DateTime end = DateTime.UtcNow.AddMilliseconds(life);
  while (DateTime.UtcNow < end) { Application.DoEvents(); Thread.Sleep(20); }
  int code; if (!int.TryParse(Environment.GetEnvironmentVariable("FAKE_EMU_EXIT"), out code)) code = 0;
  return code; } }
'''

# A stand-in local server: writes its command line beside itself, one file per process, and waits to be stopped.
SERVER_CS = r'''
using System; using System.IO; using System.Threading;
class P { static int Main(string[] a) {
  var me = System.Diagnostics.Process.GetCurrentProcess();
  File.WriteAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, me.ProcessName + "-" + me.Id + ".args"), string.Join(" ", a));
  Thread.Sleep(120000); return 0; } }
'''

# The Windows network cmdlets the boot calls, as functions (a function beats a cmdlet of the same name). Each logs its name.
STUBS = r'''
function Log([string]$n) { Add-Content -LiteralPath $env:FAKE_CALLS -Value $n }
function Get-Process { [CmdletBinding()] param([Parameter(Position=0)]$Name, $Id)
    Log 'Get-Process'
    if ($PSBoundParameters.ContainsKey('Id') -or $PSBoundParameters.ContainsKey('Name')) { Microsoft.PowerShell.Management\Get-Process @PSBoundParameters } else { @() } }
function Get-NetFirewallProfile { Log 'Get-NetFirewallProfile'; foreach ($n in 'Domain','Private','Public') { [pscustomobject]@{ Name = $n; Enabled = $true } } }
function Get-NetFirewallRule { [CmdletBinding()] param([Parameter(ValueFromPipeline)]$InputObject, $PolicyStore, $Direction, $Action, $Enabled)
    process { Log 'Get-NetFirewallRule'
        if ($InputObject) { [pscustomobject]@{ Name = 'relay-allow'; DisplayName = 'D1 server - d1-relay'; Group = ''; Enabled = 'True'; Direction = 'Inbound'; Action = 'Allow'; Profile = 'Any' } }
        else { [pscustomobject]@{ Name = 'emu-block'; DisplayName = 'emu block'; Group = ''; Enabled = 'True'; Direction = 'Outbound'; Action = 'Block'; Profile = 'Any' } } } }
function Get-NetFirewallApplicationFilter { [CmdletBinding()] param([Parameter(ValueFromPipeline)]$InputObject, $PolicyStore)
    process { Log 'Get-NetFirewallApplicationFilter'
        # The long form, as the boot's (Get-Item).FullName gives it: a temp folder under an 8.3 short name (as on the CI runners) would not match.
        if ($InputObject) { [pscustomobject]@{ Program = (Get-Item -LiteralPath $env:FAKE_EMU_EXE).FullName } } else { [pscustomobject]@{ Program = (Get-Item -LiteralPath $env:FAKE_RELAY_EXE).FullName } } } }
function Get-NetFirewallPortFilter { [CmdletBinding()] param([Parameter(ValueFromPipeline)]$InputObject) process { Log 'Get-NetFirewallPortFilter'; [pscustomobject]@{ LocalPort = 'Any'; Protocol = 'TCP' } } }
function Get-NetFirewallAddressFilter { [CmdletBinding()] param([Parameter(ValueFromPipeline)]$InputObject)
    process { Log 'Get-NetFirewallAddressFilter'
        if ($InputObject.Name -eq 'emu-block') { [pscustomobject]@{ LocalAddress = 'Any'; RemoteAddress = @('0.0.0.0-10.76.255.255', '10.78.0.0-255.255.255.255', '::-ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff') } }
        else { [pscustomobject]@{ LocalAddress = @('10.77.0.2', '127.0.0.1'); RemoteAddress = @('10.77.0.0/24', '127.0.0.1') } } } }
function Get-NetIPAddress { [CmdletBinding()] param($IPAddress, $AddressFamily) Log 'Get-NetIPAddress'; [pscustomobject]@{ InterfaceIndex = 7; InterfaceAlias = 'D1 Lab' } }
function Get-NetAdapter { [CmdletBinding()] param($InterfaceIndex, [switch]$IncludeHidden) Log 'Get-NetAdapter'; [pscustomobject]@{ ComponentID = '*msloop'; InterfaceDescription = 'Microsoft KM-TEST Loopback Adapter' } }
function Get-NetRoute { [CmdletBinding()] param($InterfaceIndex, $DestinationPrefix) Log 'Get-NetRoute'; @() }
function Get-NetTCPConnection { [CmdletBinding()] param($State, $LocalPort)
    Log 'Get-NetTCPConnection'
    if ($env:FAKE_OTHER_8080) { [pscustomobject]@{ LocalAddress = '127.0.0.1'; LocalPort = 8080; OwningProcess = 987654 } }
    if ($env:FAKE_OTHER_4110) { [pscustomobject]@{ LocalAddress = '192.0.2.7'; LocalPort = 4110; OwningProcess = 987654 } }
    $relay = @(Microsoft.PowerShell.Management\Get-Process -Name 'd1-relay' -ErrorAction SilentlyContinue)
    # Local servers (stand-in d1-responder / shadnet-server): the listeners a started set would have (lab address 443, loopback 31313).
    if ($env:FAKE_OTHER_80) { [pscustomobject]@{ LocalAddress = '0.0.0.0'; LocalPort = 80; OwningProcess = 4 } }
    if ($env:FAKE_RUNNING) { foreach ($l in $env:FAKE_RUNNING -split ',') { $a, $p = $l -split ':'; [pscustomobject]@{ LocalAddress = $a; LocalPort = [int]$p; OwningProcess = 4242 } } }
    # Local servers (the stand-ins of this test's folder only): the listeners a started set would have.
    $srv = @(Microsoft.PowerShell.Management\Get-Process -Name 'd1-responder', 'd1-activity-host', 'shadnet-server' -ErrorAction SilentlyContinue |
        Where-Object { $env:FAKE_BIN -and $_.Path -like "*$($env:FAKE_BIN)*" })
    if ($env:FAKE_LISTEN_LOCAL) {
        foreach ($s in $srv) {
            $a, $p = switch ($s.ProcessName) { 'shadnet-server' { '127.0.0.1', 31313 } 'd1-activity-host' { $env:FAKE_LISTEN_LOCAL, 4110 } default { $env:FAKE_LISTEN_LOCAL, $(if ($env:FAKE_OTHER_80) { 20443 } else { 443 }) } }
            [pscustomobject]@{ LocalAddress = $a; LocalPort = [int]$p; OwningProcess = $s.Id } } }
    if ($relay.Count -and $env:FAKE_LISTEN) { foreach ($l in $env:FAKE_LISTEN -split ',') { $a, $p = $l -split ':'; [pscustomobject]@{ LocalAddress = $a; LocalPort = [int]$p; OwningProcess = $relay[0].Id } } } }
function Get-NetUDPEndpoint { [CmdletBinding()] param() Log 'Get-NetUDPEndpoint'; @() }
function Test-NetConnection { [CmdletBinding()] param($ComputerName, $Port) Log "Test-NetConnection $ComputerName"; [pscustomobject]@{ TcpTestSucceeded = $true } }
try { & $env:BOOT_SCRIPT @args } catch { "BOOT-ERROR: $($_.Exception.Message)"; exit 1 }
exit 0
'''


def run_pwsh(args, env, timeout=300):
    return subprocess.run([PWSH, '-NoProfile', '-NonInteractive', *args], capture_output=True, text=True, stdin=subprocess.DEVNULL,
                          env=env, timeout=timeout)


def alive(pid):
    r = subprocess.run(['tasklist', '/FI', f'PID eq {pid}', '/NH', '/FO', 'CSV'], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    return f'"{pid}"' in r.stdout


def compile_exe(src, out, capable=False, refs=()):
    cs = out.with_suffix('.cs')
    cs.write_text(src)
    r = subprocess.run([str(CSC), '/nologo', '/target:exe', *[f'/r:{x}' for x in refs], f'/out:{out}', str(cs)],
                       capture_output=True, text=True, stdin=subprocess.DEVNULL)
    assert r.returncode == 0, r.stdout + r.stderr
    data = out.read_bytes()
    assert NEEDLE not in data, 'the stand-in names the contained network by accident'
    if capable:
        out.write_bytes(data + b'\0' + NEEDLE + b'\0')
    return out


@unittest.skipUnless(PWSH and WINDOWS and CSC.exists(), 'needs pwsh and the .NET Framework compiler on Windows (stand-in exes)')
class Base(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tools = tempfile.TemporaryDirectory()
        t = Path(cls._tools.name)
        cls.relay_exe = compile_exe(RELAY_CS, t / 'd1-relay.exe')
        cls.emu_plain = compile_exe(EMU_CS, t / 'emu-plain.exe', refs=EMU_REFS)
        cls.emu_capable = compile_exe(EMU_CS, t / 'emu-capable.exe', capable=True, refs=EMU_REFS)
        cls.emu_moving = t / 'emu-moving.exe'
        cls.emu_moving.write_bytes(cls.emu_capable.read_bytes() + b'D1_NET_MOVED_PORTS\0')

    @classmethod
    def tearDownClass(cls):
        cls._tools.cleanup()


@unittest.skipUnless(PWSH and WINDOWS, 'pwsh on Windows')
class Capability(unittest.TestCase):
    def check(self, data):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'x.exe'
            exe.write_bytes(data)
            r = run_pwsh(['-Command', f'. "{SETUP / "D1Paths.ps1"}"; Test-D1ContainedCapable "{exe}"'], dict(os.environ))
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            return r.stdout.strip()

    def test_the_ascii_string_decides(self):
        self.assertEqual(self.check(b'MZ' + b'\0' * 100 + NEEDLE + b'\0' * 10), 'True')
        self.assertEqual(self.check(b'MZ' + b'\0' * 100 + b'D1_NET_CONTAINE' + b'\0' * 10), 'False')
        self.assertEqual(self.check(b'MZ' + b'\0' * 100 + b'd1_net_contained'), 'False')
        self.assertEqual(self.check(NEEDLE.decode().encode('utf-16-le')), 'False')   # a wide string is not it
        self.assertEqual(self.check(b''), 'False')

    def test_another_name_is_looked_for_when_given(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'x.exe'
            for data, want in ((b'MZ' + NEEDLE + b'\0D1_NET_LOW_PORT_OFFSET\0', 'True'), (b'MZ' + NEEDLE + b'\0', 'False')):
                exe.write_bytes(data)
                r = run_pwsh(['-Command', f'. "{SETUP / "D1Paths.ps1"}"; Test-D1ContainedCapable "{exe}" D1_NET_LOW_PORT_OFFSET'],
                             dict(os.environ))
                self.assertEqual((r.returncode, r.stdout.strip()), (0, want), r.stdout + r.stderr)

    def test_a_name_across_a_read_block_edge_and_in_a_large_file(self):
        block = 4 * 1024 * 1024
        for cut in (1, 8, 15):
            data = b'\x01' * (block - cut) + NEEDLE + b'\x02' * 1000
            self.assertEqual(self.check(data), 'True', cut)
        self.assertEqual(self.check(b'\x01' * (2 * block + 77) + NEEDLE), 'True')   # in the third block
        self.assertEqual(self.check(b'\x01' * (2 * block + 77)), 'False')

    def test_the_longer_name_across_a_read_block_edge(self):
        block = 4 * 1024 * 1024
        name = b'D1_NET_LOW_PORT_OFFSET'
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'x.exe'
            for cut in (1, 15, 21):
                exe.write_bytes(b'\x01' * (block - cut) + name + b'\x02' * 1000)
                r = run_pwsh(['-Command', f'. "{SETUP / "D1Paths.ps1"}"; Test-D1ContainedCapable "{exe}" D1_NET_LOW_PORT_OFFSET'],
                             dict(os.environ))
                self.assertEqual((r.returncode, r.stdout.strip()), (0, 'True'), (cut, r.stdout + r.stderr))

    def test_the_exe_is_read_once_and_not_as_text(self):
        text = (SETUP / 'D1Paths.ps1').read_text(encoding='utf-8')
        self.assertNotRegex(text, r'Get-Content[^\n]*\$ExePath')
        self.assertIn('[IO.File]::Open($ExePath', text)


@unittest.skipUnless(PWSH and WINDOWS, 'the lab scripts\' dry runs are Windows paths')
class ModeRule(unittest.TestCase):
    """Rule A: launcher.env D1_SERVERS if set and not empty, else hosted in tester mode and local in the lab; the ambient one is ignored."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.addCleanup(self._tmp.cleanup)
        self.appdata = self.tmp / 'localappdata'
        (self.appdata / 'ProjectTiger').mkdir(parents=True)
        (self.appdata / 'ProjectTiger' / 'tester-key.txt').write_text(KEY + '\n')
        self.lab = self.tmp / 'lab'
        self.lab.mkdir()
        self.game = self.tmp / 'dump'
        self.game.mkdir()

    def dry(self, settings, tester, session='orbit', env=None):
        e = {k: v for k, v in os.environ.items() if not k.startswith('D1_')}
        e.update(LOCALAPPDATA=str(self.appdata), D1_PATHS_CONFIG=str(self.tmp / 'none.json'), D1_LAUNCHER_RELAY_URL=SENTINEL)
        e['D1_ROOT'] = str(self.lab)
        if tester:
            e['D1_GAME'] = str(self.game)
            e['D1_SERVER_BIN'] = str(self.tmp / 'servers')
            (self.tmp / 'servers').mkdir(exist_ok=True)
        e.update(env or {})
        f = self.tmp / 'launcher.env'
        if settings is None:
            f.unlink(missing_ok=True)
        else:
            f.write_text(settings, encoding='utf-8')
        return run_pwsh(['-File', str(SESSION), '-Session', session, '-Name', 't-mode', '-Settings', str(f), '-DryRun'], e, timeout=300)

    def hosted(self, r):
        return 'hosted servers: d1-relay.exe client' in r.stdout

    def test_only_this_pc_sessions_ask_for_the_contained_network(self):
        for session, word in (('orbit', 'LOCAL_CONTAINED=1'), ('mission1', '-LocalContained')):
            for mode in ('local', 'hosted'):
                r = self.dry(f'D1_SERVERS={mode}\n', True, session)
                self.assertEqual(word in r.stdout, mode == 'local', (session, mode, r.stdout + r.stderr))

    def test_tester_mode_defaults_to_hosted_unless_the_file_says_otherwise(self):
        for session in ('orbit', 'mission1'):
            for settings in (None, '', 'D1_SERVERS=\n', 'D1_SERVERS=hosted\n'):
                r = self.dry(settings, True, session)
                self.assertEqual(r.returncode, 0, (session, settings, r.stdout + r.stderr))
                self.assertTrue(self.hosted(r), (session, settings))
            r = self.dry('D1_SERVERS=local\n', True, session)
            self.assertFalse(self.hosted(r), session)

    def test_the_lab_defaults_to_local_unless_the_file_says_hosted(self):
        for settings in (None, '', 'D1_SERVERS=\n', 'D1_SERVERS=local\n'):
            r = self.dry(settings, False)
            self.assertEqual(r.returncode, 0, (settings, r.stdout + r.stderr))
            self.assertFalse(self.hosted(r), settings)
        self.assertTrue(self.hosted(self.dry('D1_SERVERS=hosted\n', False)))

    def test_the_ambient_server_mode_is_ignored(self):
        r = self.dry('', True, env={'D1_SERVERS': 'local'})
        self.assertTrue(self.hosted(r))
        r = self.dry('', False, env={'D1_SERVERS': 'hosted'})
        self.assertFalse(self.hosted(r))

    def test_the_video_controls_are_on_whatever_launcher_env_says(self):
        # F10 opens the D1 Video panel at every render size; a D1_VIDEO=0 an older Settings save wrote at 1920x1080 is ignored.
        for settings in (None, '', 'D1_VIDEO=0\n', 'D1_VIDEO=1\n'):
            r = self.dry(settings, True)
            self.assertEqual(r.returncode, 0, (settings, r.stdout + r.stderr))
            self.assertRegex(r.stdout, r'(?m)^\s+\w+\s+D1_VIDEO\s+= 1$', settings)
            self.assertNotRegex(r.stdout, r'(?m)^\s+\w+\s+D1_VIDEO\s+= 0$', settings)

    def test_the_address_is_hidden_everywhere_in_a_dry_run(self):
        for session in ('orbit', 'mission1', 'tower'):
            r = self.dry('D1_SERVERS=hosted\nD1_RELAY_URL=wss://older-way.example/ws\n', True, session)
            out = r.stdout + r.stderr
            self.assertEqual(r.returncode, 0, out)
            self.assertIn('d1-relay.exe client --url (hidden) --key-file', out)
            self.assertNotIn(SENTINEL, out)
            self.assertNotIn('older-way', out)
            self.assertNotIn('sentinel-relay', out)
            self.assertNotIn('RELAY_URL', out)
            self.assertFalse((REPO / 'tools' / 'launcher' / '.generated' / 'settings-t-mode.env').exists())

    def test_an_older_launcher_env_address_still_works_when_the_launcher_gives_none(self):
        r = self.dry('D1_SERVERS=hosted\nD1_RELAY_URL=wss://older-way.example/ws\n', True, env={'D1_LAUNCHER_RELAY_URL': ''})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        r = self.dry('D1_SERVERS=hosted\n', True, env={'D1_LAUNCHER_RELAY_URL': ''})
        self.assertNotEqual(r.returncode, 0)
        self.assertIn('Hosted servers: no relay address set.', r.stdout + r.stderr)

    def test_own_local_relay_address_is_used_hidden_and_checked(self):
        # launcher.env D1_LOCAL_RELAY_URL: a loopback address is the relay's address (hidden like any other), whatever the launcher passed.
        for good in ('ws://127.0.0.1:8475/relay/v1', 'ws://localhost/relay/v1', 'ws://[::1]:8475/relay/v1', 'wss://127.0.0.1:8443/relay/v1'):
            r = self.dry('D1_SERVERS=hosted\nD1_LOCAL_RELAY_URL=' + good + '\n', True)
            out = r.stdout + r.stderr
            self.assertEqual(r.returncode, 0, (good, out))
            self.assertIn('d1-relay.exe client --url (hidden) --key-file', out)
            self.assertNotIn(good, out)
            self.assertNotIn(SENTINEL, out)
        # Anything that is not a loopback address stops the start with the one sentence; it never falls back to another relay.
        for bad in ('ws://10.11.12.20:8475/relay/v1', 'ws://relay.example.test/relay/v1', 'wss://relay.example.test/relay/v1',
                    'ws://127.0.0.1@relay.example.test/relay/v1', 'ws://127.0.0.1:99999/relay/v1', 'http://127.0.0.1/relay/v1'):
            r = self.dry('D1_SERVERS=hosted\nD1_LOCAL_RELAY_URL=' + bad + '\n', True)
            out = r.stdout + r.stderr
            self.assertNotEqual(r.returncode, 0, bad)
            self.assertIn('D1_LOCAL_RELAY_URL in launcher.env is not a local address:', out)
            self.assertNotIn('relay.example.test', out)
            self.assertNotIn('10.11.12.20', out)
        # It is the hosted path's setting: a This PC session ignores it.
        r = self.dry('D1_SERVERS=local\nD1_LOCAL_RELAY_URL=ws://10.11.12.20/x\n', True, env={'D1_LAUNCHER_RELAY_URL': ''})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def _function_text(self, path, name):
        m = re.search(r'(?ms)^function ' + re.escape(name) + r'\b.*?^}\r?$', path.read_text(encoding='utf-8'))
        self.assertTrue(m, name)
        return m.group(0)

    def _run_vectors(self, path, name, urls):
        script = self._function_text(path, name) + (
            "\n$urls = ConvertFrom-Json $env:D1_TEST_URLS\n"
            "$out = foreach ($u in $urls) { $r = & '" + name + "' $u; if ($r -is [bool]) { [string]$r } else { [string]$r } }\n"
            "ConvertTo-Json -InputObject @($out) -Compress")
        e = {k: v for k, v in os.environ.items() if not k.startswith('D1_')}
        e['D1_TEST_URLS'] = json.dumps(urls)
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / 'vectors.ps1'
            f.write_text(script, encoding='utf-8')
            r = run_pwsh(['-File', str(f)], e, timeout=120)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return json.loads(r.stdout)

    def test_the_plain_ws_grammar_is_the_same_in_both_scripts(self):
        urls = WS_ACCEPT + [WS_LONGEST_OK] + WS_REJECT
        good = len(WS_ACCEPT) + 1
        got = self._run_vectors(BOOT, 'Test-D1PlainWsAllowed', urls)
        self.assertEqual(got[:good], ['True'] * good, got)
        self.assertEqual(got[good:], ['False'] * len(WS_REJECT), got)
        got = self._run_vectors(SESSION, 'Get-D1LocalRelayProblem', urls)  # '' = fine, else the reason
        self.assertEqual(got[:good], [''] * good, got)
        self.assertTrue(all(g for g in got[good:]), got)

    def test_plain_ws_from_the_older_ways_is_loopback_only(self):
        r = self.dry('D1_SERVERS=hosted\nD1_RELAY_URL=ws://10.11.12.20:8475/relay/v1\n', True, env={'D1_LAUNCHER_RELAY_URL': ''})
        self.assertNotEqual(r.returncode, 0)
        self.assertIn('a plain ws:// relay address must be 127.0.0.1, localhost or [::1]', r.stdout + r.stderr)
        self.assertNotIn('10.11.12.20', r.stdout + r.stderr)
        r = self.dry('D1_SERVERS=hosted\n', True, env={'D1_LAUNCHER_RELAY_URL': 'ws://relay.example.test/x'})
        self.assertNotEqual(r.returncode, 0)
        r = self.dry('D1_SERVERS=hosted\nD1_RELAY_URL=ws://127.0.0.1:8475/relay/v1\n', True, env={'D1_LAUNCHER_RELAY_URL': ''})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_local_dry_run_does_not_see_the_address(self):
        a = self.dry('D1_SERVERS=local\n', True, env={'D1_LAUNCHER_RELAY_URL': ''})
        b = self.dry('D1_SERVERS=local\n', True)
        self.assertEqual(a.returncode, 0)
        self.assertEqual(re.sub(r'\d{8}-\d{6}', 'S', a.stdout), re.sub(r'\d{8}-\d{6}', 'S', b.stdout))
        self.assertNotIn(SENTINEL, b.stdout + b.stderr)


@unittest.skipUnless(PWSH and WINDOWS, 'pwsh on Windows')
class ReleaseDefault(unittest.TestCase):
    """A fresh release (RELEASE.txt at its root) with no game chosen yet is hosted already; a source checkout without a game is local."""

    def make_root(self, tmp, release):
        root = Path(tmp) / 'root'
        shutil.copytree(SETUP, root / 'tools' / 'ps4_setup')
        (root / 'ps4' / 'capture-rig').mkdir(parents=True)
        shutil.copy(REPO / 'ps4' / 'capture-rig' / 'builds.json', root / 'ps4' / 'capture-rig' / 'builds.json')
        if release:
            (root / 'RELEASE.txt').write_text('Project Tiger tester release 0.1.5' + chr(10))
        return root

    def env(self, tmp):
        e = {k: v for k, v in os.environ.items() if not k.startswith('D1_')}
        e.update(APPDATA=str(Path(tmp) / 'appdata'), D1_PATHS_CONFIG=str(Path(tmp) / 'none.json'))
        return e

    def test_mode_by_release_checkout_and_settings(self):
        for release, setting, want in ((True, '', 'hosted'), (False, '', 'local'), (True, 'local', 'local'), (False, 'hosted', 'hosted')):
            with self.subTest(release=release, setting=setting), tempfile.TemporaryDirectory() as tmp:
                root = self.make_root(tmp, release)
                r = run_pwsh(['-Command', f'. "{root / "tools" / "ps4_setup" / "D1Paths.ps1"}"; Resolve-D1ServersMode "{setting}"'], self.env(tmp))
                self.assertEqual(r.stdout.strip(), want, r.stdout + r.stderr)

    def test_a_fresh_unzip_prints_the_hosted_checks(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = self.make_root(tmp, True)
            r = run_pwsh(['-File', str(root / 'tools' / 'ps4_setup' / 'd1-tester-setup.ps1'), '-Json'], self.env(tmp))
            lines = [json.loads(l) for l in r.stdout.splitlines() if l.strip()]
            self.assertEqual(lines[0], {'servers': 'hosted'}, r.stdout + r.stderr)
            self.assertEqual([l['check'] for l in lines[1:]], TesterSetupLists.HOSTED + (['network'] if any(l['check'] == 'network' for l in lines[1:]) else []))
            self.assertEqual(r.returncode, 1)   # no game chosen yet: those checks fail, but they are the hosted ones (no network, no servers)
            print('fresh unzip:', [(l.get('check'), l.get('ok')) for l in lines[1:]])


class BootBase(Base):
    """A tester layout (tests/test_tester_mode.py's) with the stand-in relay and emulator, and the boot run against the double cmdlets."""

    def setUp(self):
        from test_tester_mode import Layout
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.addCleanup(self._tmp.cleanup)
        self.lay = Layout(self.tmp)
        shutil.copy(self.relay_exe, self.lay.bin / 'd1-relay.exe')
        self.key = self.tmp / 'tester-key.txt'
        self.key.write_text(KEY + '\n')
        self.hosts = self.tmp / 'hosts'
        self.hosts.write_text('')
        self.driver = self.tmp / 'driver.ps1'
        self.driver.write_text(STUBS, encoding='utf-8')
        self.out = self.tmp / 'run' / 'boot'
        self.out.parent.mkdir()
        self.args_file = self.tmp / 'relay-args.txt'
        self.calls = self.tmp / 'calls.txt'
        self.seen = self.tmp / 'emu-seen.txt'
        self.status = self.tmp / 'status.txt'
        self.relay_env = self.tmp / 'relay-env.txt'

    def boot(self, emu, relay_mode='ready', hosted=True, line='1', life=3000, listen='', line_seconds=4, extra_env=None, session='orbit', extra_args=(), mark_of_the_web=False):
        shutil.copy(emu, self.lay.emu / 'shadPS4.exe')
        exe = self.lay.emu / 'shadPS4.exe'
        if mark_of_the_web and WINDOWS:
            Path(f'{exe}:Zone.Identifier').write_text('[ZoneTransfer]\r\nZoneId=3\r\n', encoding='ascii')
        env = self.lay.env()
        env.update(BOOT_SCRIPT=str(BOOT), FAKE_CALLS=str(self.calls), FAKE_ARGS=str(self.args_file), FAKE_MODE=relay_mode,
                   FAKE_EMU_SEEN=str(self.seen), FAKE_EMU_LINE=line, FAKE_EMU_LIFE_MS=str(life), FAKE_LISTEN=listen,
                   FAKE_EMU_EXE=str(exe), FAKE_RELAY_EXE=str(self.lay.bin / 'd1-relay.exe'), FAKE_RELAY_ENV=str(self.relay_env),
                   D1_STAGING=str(self.tmp / 'staging'))
        if hosted:
            env.update(D1_LAUNCHER_RELAY_URL=SENTINEL, D1_LAUNCHER_STATUS_FILE=str(self.status))
        env.update(extra_env or {})
        args = ['-File', str(self.driver), '-Name', 't-boot', '-Emulator', str(exe), '-LabIp', '10.77.0.2', '-Minutes', '1', '-OperatorInput',
                '-OutDir', str(self.out), '-ServerBin', str(self.lay.bin), '-SystemHosts', str(self.hosts), '-AllowUnredirected',
                '-ContainedLineSeconds', str(line_seconds)]
        args += list(extra_args)
        if hosted:
            args += ['-Hosted', '-RelayKeyFile', str(self.key), '-RelayInstallId', '0b8f7a52-1111-4222-8333-444455556666', '-RelaySession', session]
        r = run_pwsh(args, env, timeout=300)
        return r, r.stdout + r.stderr

    def called(self):
        return set(self.calls.read_text().split('\n')) if self.calls.exists() else set()

    def receipt(self):
        return json.loads((self.out / 'receipt.json').read_text(encoding='utf-8-sig'))

    def every_file_text(self):
        for p in self.tmp.rglob('*'):
            if p.is_file() and p != self.args_file:
                yield p, p.read_bytes()

    def assert_address_only_in_relay_args(self, output):
        self.assertNotIn(SENTINEL, output)
        needle = SENTINEL.encode()
        for p, data in self.every_file_text():
            self.assertNotIn(needle, data, str(p))
            self.assertNotIn(b'sentinel-relay', data, str(p))
        self.assertIn(f'client --url {SENTINEL} --key-file', self.args_file.read_text())


class ContainedBoot(BootBase):
    def test_a_contained_capable_emulator_skips_the_network_gates_and_gets_the_contained_environment(self):
        r, out = self.boot(self.emu_capable, extra_env={'FAKE_OTHER_8080': '1'})
        self.assertEqual(r.returncode, 0, out)
        self.assertNotIn('BOOT-ERROR', out)
        calls = self.called()
        for gate in ('Get-NetFirewallProfile', 'Get-NetFirewallRule', 'Get-NetAdapter', 'Get-NetIPAddress', 'Get-NetRoute',
                     'Get-NetFirewallApplicationFilter', 'Get-NetFirewallAddressFilter'):
            self.assertNotIn(gate, calls, gate)
        self.assertNotIn('Test-NetConnection 127.77.0.2', calls)   # a bounded connect now, not Test-NetConnection
        self.assertIn('emulator start', (self.out / 'boot-progress.log').read_text())
        args = self.args_file.read_text()
        self.assertTrue(args.strip().endswith('--session orbit --lab-addr 127.77.0.2 --loop-ports 31313,31315'), args)
        seen = self.seen.read_text()
        self.assertIn('D1_NET_CONTAINED=127.77.0.2', seen)
        self.assertIn('D1_GUEST_IP=10.77.0.2', seen)
        self.assertRegex(seen, r'D1_NET_HOSTS=.*d1-hosts\.txt')
        self.assertIn('D1_LAUNCHER_RELAY_URL=<unset>', seen)
        self.assertIn('D1_LAUNCHER_STATUS_FILE=<unset>', seen)
        self.assertEqual(self.status.read_text().strip(), 'ready')
        rc = self.receipt()
        self.assertTrue(rc['containedNetworkConfirmed'])
        self.assertIn('D1 contained network: 10.77.0.2 -> 127.77.0.2', rc['containedNetworkLine'])
        self.assertEqual(rc['network']['kind'], 'contained')
        self.assertEqual(rc['hosted']['relayUrl'], '(hidden)')
        self.assertTrue((self.out / 'servers-stopped.txt').exists())

    def test_no_prepared_game_data_is_needed(self):
        # The manifest and the plain ELF are the servers' inputs; a tester on the hosted servers never makes them.
        self.lay.manifest.unlink()
        self.lay.elf.unlink()
        r, out = self.boot(self.emu_capable)
        self.assertEqual(r.returncode, 0, out)
        self.assertEqual(self.status.read_text().strip(), 'ready')
        self.assertNotIn('manifest', out.lower().replace('manifest.json', ''))

    def test_emulator_with_mark_of_the_web_starts_without_shell_execute(self):
        # Downloaded zips can carry Zone.Identifier; launching directly clears it and avoids SmartScreen hangs.
        try:
            probe = self.tmp / 'ads-probe.txt'
            probe.write_text('ok', encoding='ascii')
            Path(f'{probe}:Zone.Identifier').write_text('[ZoneTransfer]\r\nZoneId=3\r\n', encoding='ascii')
        except OSError:
            self.skipTest('NTFS alternate data streams unavailable on temp drive')
        r, out = self.boot(self.emu_capable, mark_of_the_web=True)
        self.assertEqual(r.returncode, 0, out)
        self.assertTrue(self.seen.exists(), 'the emulator never started')
        self.assertIn('emulator started', (self.out / 'boot-progress.log').read_text())
        self.assertFalse(Path(f"{self.lay.emu / 'shadPS4.exe'}:Zone.Identifier").exists())

    def test_the_whole_dry_run_is_ready_without_prepared_game_data_and_local_mode_still_asks_for_it(self):
        self.lay.manifest.unlink()
        self.lay.elf.unlink()
        from test_tester_mode import knob_names
        (self.lay.emu / 'shadPS4.exe').write_bytes(Path(self.emu_capable).read_bytes() + knob_names())
        appdata = self.tmp / 'localappdata'
        (appdata / 'ProjectTiger').mkdir(parents=True)
        (appdata / 'ProjectTiger' / 'tester-key.txt').write_text(KEY + '\n')
        settings = self.tmp / 'mode.env'
        for mode in ('hosted', 'local'):
            with self.subTest(mode=mode):
                settings.write_text(f'D1_SERVERS={mode}\n')
                env = self.lay.env(LOCALAPPDATA=str(appdata), D1_STAGING=str(self.tmp / 'staging'), D1_LAUNCHER_RELAY_URL=SENTINEL)
                r = run_pwsh(['-File', str(SESSION), '-Session', 'orbit', '-Name', 't-ready', '-Settings', str(settings), '-DryRun'], env, timeout=300)
                out = r.stdout + r.stderr
                missing = [x for x in out.splitlines() if 'MISSING' in x or x.startswith('  - ')]
                asks = any('manifest' in x or 'plain ELF' in x for x in missing)
                self.assertEqual(asks, mode == 'local', out)
                self.assertEqual('geared profile' in out, mode == 'local', out)
                if mode == 'hosted':   # what the launcher reads as "not ready": nothing of it may be there
                    self.assertEqual(missing, [], out)
                    self.assertNotIn('NOT READY', out)

    def test_the_address_is_on_the_relay_command_line_and_nowhere_else(self):
        r, out = self.boot(self.emu_capable)
        self.assertEqual(r.returncode, 0, out)
        self.assert_address_only_in_relay_args(out)
        self.assertIn('url_in_env=False', self.relay_env.read_text())   # not even the relay's environment has it

    def test_moved_ports_reach_an_emulator_that_knows_them_and_no_other(self):
        ambient = {'D1_NET_MOVED_PORTS': '1=2', 'FAKE_MOVED': '1'}
        r, out = self.boot(self.emu_moving, extra_env=ambient)
        self.assertEqual(r.returncode, 0, out)
        self.assertIn('--move-taken-ports', self.args_file.read_text())
        self.assertIn('D1_NET_MOVED_PORTS=8080=28180', self.seen.read_text())
        self.assertIn('port 8080 is used by another program; Destiny uses 28180 instead', out)

    def test_an_emulator_without_moved_ports_is_started_as_before(self):
        r, out = self.boot(self.emu_capable, extra_env={'D1_NET_MOVED_PORTS': '1=2', 'FAKE_MOVED': '1'})
        self.assertEqual(r.returncode, 0, out)
        self.assertNotIn('--move-taken-ports', self.args_file.read_text())
        self.assertIn('D1_NET_MOVED_PORTS=<unset>', self.seen.read_text())

    def test_an_older_emulator_takes_the_lab_network_as_before(self):
        r, out = self.boot(self.emu_plain)
        self.assertEqual(r.returncode, 0, out)
        self.assertNotIn('BOOT-ERROR', out)
        calls = self.called()
        for gate in ('Get-NetFirewallProfile', 'Get-NetFirewallRule', 'Get-NetAdapter', 'Get-NetIPAddress', 'Get-NetRoute'):
            self.assertIn(gate, calls, gate)
        self.assertNotIn('Test-NetConnection 10.77.0.2', calls)
        self.assertNotIn('--lab-addr', self.args_file.read_text())
        self.assertNotIn('--loop-ports', self.args_file.read_text())
        seen = self.seen.read_text()
        self.assertIn('D1_NET_CONTAINED=<unset>', seen)
        self.assertIn('D1_NET_HOSTS=<unset>', seen)
        self.assertIn('D1_GUEST_IP=10.77.0.2', seen)
        self.assertEqual(self.receipt()['network']['kind'], 'lab adapter')
        self.assert_address_only_in_relay_args(out)

    def test_an_emulator_that_is_not_contained_never_inherits_the_contained_variables(self):
        ambient = {'D1_NET_CONTAINED': '9.9.9.9', 'D1_NET_HOSTS': 'somewhere.txt'}
        r, out = self.boot(self.emu_plain, extra_env=ambient)
        self.assertEqual(r.returncode, 0, out)
        seen = self.seen.read_text()
        self.assertIn('D1_NET_CONTAINED=<unset>', seen)
        self.assertIn('D1_NET_HOSTS=<unset>', seen)
        self.assertEqual(self.status.read_text().strip(), 'ready')   # the lab network's gates were passed: ready once the emulator started

    def test_the_hosts_list_reaches_the_emulator_as_an_ascii_path_or_the_start_stops_clearly(self):
        odd = self.tmp / ('caf' + chr(0xe9) + '-' + chr(0x436) + chr(0x438))   # an e-acute and Cyrillic letters in the folder name
        odd.mkdir()
        hosts = odd / 'd1-hosts.txt'
        shutil.copy(SETUP / 'd1-hosts.txt', hosts)
        r, out = self.boot(self.emu_capable, extra_args=['-HostsList', str(hosts)])
        if r.returncode == 0:
            seen = self.seen.read_text(encoding='utf-8')
            value = re.search(r'D1_NET_HOSTS=(.*)', seen).group(1).strip()
            self.assertTrue(value.isascii(), value)
            self.assertEqual(Path(value).read_bytes(), hosts.read_bytes())
        else:
            self.assertIn('ASCII', out)
            self.assertFalse(self.seen.exists(), 'the emulator started')
            self.assertFalse(self.args_file.exists(), 'the relay started')

    def test_an_older_emulator_without_the_firewall_block_is_refused_before_anything_starts(self):
        # the gates of an older emulator still bite: no relay and no emulator when the block is missing
        stub = STUBS.replace("else { [pscustomobject]@{ Name = 'emu-block'", "elseif ($false) { [pscustomobject]@{ Name = 'emu-block'")
        self.driver.write_text(stub, encoding='utf-8')
        r, out = self.boot(self.emu_plain)
        self.assertIn('enabled outbound block for the exact emulator', out)
        self.assertFalse(self.args_file.exists())
        self.assertFalse(self.seen.exists())

    def test_local_mode_with_a_contained_capable_emulator_is_unchanged(self):
        r, out = self.boot(self.emu_capable, hosted=False, extra_env={'D1_LAUNCHER_RELAY_URL': ''})
        # local mode needs the servers (not started here: the double has none): it reaches the firewall gates, never the contained ones
        calls = self.called()
        self.assertIn('Get-NetFirewallProfile', calls)
        self.assertNotIn('D1_NET_CONTAINED', out)
        self.assertFalse(self.seen.exists() and 'D1_NET_CONTAINED=127' in self.seen.read_text())

    def test_a_missing_confirmation_line_stops_the_emulator_by_its_pid(self):
        r, out = self.boot(self.emu_capable, line='0', life=60000, line_seconds=3)
        self.assertNotEqual(r.returncode, 0, out)
        self.assertIn('the emulator did not confirm the contained network', out)
        pid = int(re.search(r'pid=(\d+)', self.seen.read_text()).group(1))
        self.assertEqual(self.receipt()['emulatorPid'], pid)
        self.assertFalse(alive(pid), 'the emulator was left running')
        relay_pid = int((self.out / 'relay.pid').read_text())
        self.assertFalse(alive(relay_pid), 'the relay was left running')
        self.assertFalse(self.receipt()['containedNetworkConfirmed'])
        self.assertTrue((self.out / 'servers-stopped.txt').exists())
        self.assertEqual(self.status.read_text().strip(), 'failed')   # the relay was up, but 'ready' waits for the network line: a failure is reported as one
        self.assert_address_only_in_relay_args(out)

    def test_a_listener_outside_loopback_and_the_contained_address_is_refused(self):
        for listen, ok in (('127.77.0.2:443,127.0.0.1:31313', True), ('127.77.0.2:443,0.0.0.0:80', False), ('10.77.0.2:443', False)):
            with self.subTest(listen=listen):
                self.setUp()
                r, out = self.boot(self.emu_capable, listen=listen)
                if ok:
                    self.assertEqual(r.returncode, 0, out)
                else:
                    self.assertIn('a server listener is outside loopback/lab', out)
                    self.assertFalse(self.seen.exists(), 'the emulator started')
                    relay_pid = int((self.out / 'relay.pid').read_text())
                    self.assertFalse(alive(relay_pid))


class LocalContainedBoot(BootBase):
    """This PC: local servers with -LocalContained. Stand-in servers and emulator; the network cmdlets are the file's doubles."""

    GATES = ('Get-NetFirewallProfile', 'Get-NetFirewallRule', 'Get-NetAdapter', 'Get-NetIPAddress', 'Get-NetRoute')

    def setUp(self):
        super().setUp()
        tools = Path(self._tools.name)
        if not (tools / 'server.exe').exists():
            compile_exe(SERVER_CS, tools / 'server.exe')
        for name in ('d1-responder', 'd1-activity-host', 'shadnet-server'):
            shutil.copy(tools / 'server.exe', self.lay.bin / f'{name}.exe')

    def local(self, emu, listen, args=('-LocalContained', '-ActivityHost'), env=None):
        r, out = self.boot(emu, hosted=False, extra_args=args,
                           extra_env={'D1_LAUNCHER_RELAY_URL': '', 'FAKE_LISTEN_LOCAL': listen, 'FAKE_BIN': self.tmp.name, **(env or {})})
        self.assertEqual(r.returncode, 0, out)
        self.assertNotIn('BOOT-ERROR', out)
        return out, [p.read_text() for p in self.lay.bin.glob('*.args')]

    def binds(self, servers):
        return sorted(re.search(r'--bind (\S+)', s).group(1) for s in servers)

    def test_the_switch_and_a_capable_emulator_use_the_contained_network(self):
        block = OldNetworkSetup.BLOCK.encode('ascii')
        self.hosts.write_bytes(block)
        out, servers = self.local(self.emu_capable, '127.77.0.2')
        for gate in self.GATES:
            self.assertNotIn(gate, self.called(), gate)
        self.assertEqual(self.binds(servers), ['127.0.0.1', '127.0.0.1:31313', '127.77.0.2', '127.77.0.2:4110'])
        self.assertFalse([s for s in servers if '--http-ports' in s or '--tls-ports' in s])
        told = (self.out / 'server-environment.txt').read_text(encoding='utf-8-sig')   # what the game is told stays the guest's view
        for knob in ('D1_IP', 'D1_BAP_IP', 'D1_CLIENT_IP'):
            self.assertIn(f'{knob}=10.77.0.2', told)
        seen = self.seen.read_text()
        self.assertIn('D1_NET_CONTAINED=127.77.0.2', seen)
        self.assertIn('D1_GUEST_IP=10.77.0.2', seen)
        rc = self.receipt()
        self.assertEqual(rc['network']['kind'], 'contained')
        self.assertTrue(rc['containedNetworkConfirmed'])
        self.assertIn('The old network setup is still on this PC', out)
        self.assertEqual(self.hosts.read_bytes(), block)

    def test_a_held_port_80_moves_both_responders(self):
        emu = self.tmp / 'emu-low.exe'
        emu.write_bytes(Path(self.emu_capable).read_bytes() + b'D1_NET_LOW_PORT_OFFSET')
        _, servers = self.local(emu, '127.77.0.2', env={'FAKE_OTHER_80': '1'})
        responders = [s for s in servers if '--cert' in s]
        self.assertEqual(len(responders), 2)
        for s in responders:
            self.assertIn('--http-ports 20080,8080,31315,8788 --tls-ports 20443,32556', s)
        self.assertIn('ports 80/443 are moved +20000', (self.out / 'boot-progress.log').read_text())

    def test_a_held_port_8080_moves_the_responders_and_tells_the_game(self):
        emu = self.tmp / 'emu-moving.exe'
        emu.write_bytes(Path(self.emu_capable).read_bytes() + b'D1_NET_LOW_PORT_OFFSET\0D1_NET_MOVED_PORTS\0')
        out, servers = self.local(emu, '127.77.0.2', env={'FAKE_OTHER_8080': '1'})
        self.assertIn('port 8080 is used by another program; Destiny uses 28180 instead', out)
        responders = [s for s in servers if '--cert' in s]
        self.assertEqual(len(responders), 2)
        for s in responders:
            self.assertIn('--http-ports 80,28180,31315,8788 --tls-ports 443,32556', s)
            self.assertNotIn('--bap-port', s)
        self.assertIn('D1_NET_MOVED_PORTS=8080=28180', self.seen.read_text())

    def test_an_older_emulator_does_not_refuse_for_4110_on_another_address(self):
        self.local(self.emu_capable, '127.77.0.2', env={'FAKE_OTHER_4110': '1'})

    def test_emulator_only_uses_the_ports_our_running_servers_listen_on(self):
        emu = self.tmp / 'emu-low.exe'
        emu.write_bytes(Path(self.emu_capable).read_bytes() + b'D1_NET_LOW_PORT_OFFSET')
        for ports, moved in (((80, 443), False), ((20080, 20443), True)):
            running = ','.join(f'127.77.0.2:{p}' for p in ports)
            self.out = self.tmp / f'run-{ports[0]}' / 'boot'
            self.out.parent.mkdir()
            self.seen.unlink(missing_ok=True)
            r, out = self.boot(emu, hosted=False, extra_args=('-LocalContained', '-NoServers'),
                               extra_env={'D1_LAUNCHER_RELAY_URL': '', 'FAKE_RUNNING': running})
            self.assertEqual(r.returncode, 0, out)
            self.assertNotIn('BOOT-ERROR', out)
            self.assertEqual('D1_NET_LOW_PORT_OFFSET=20000' in self.seen.read_text(), moved, self.seen.read_text())

    def test_the_switch_with_an_older_emulator_keeps_the_lab_network(self):
        _, servers = self.local(self.emu_plain, '10.77.0.2')
        for gate in self.GATES:
            self.assertIn(gate, self.called(), gate)
        self.assertEqual(self.binds(servers), ['10.77.0.2', '10.77.0.2:4110', '127.0.0.1', '127.0.0.1:31313'])
        self.assertIn('D1_NET_CONTAINED=<unset>', self.seen.read_text())

    def test_without_the_switch_a_capable_emulator_keeps_the_lab_network(self):
        _, servers = self.local(self.emu_capable, '10.77.0.2', args=('-ActivityHost',))
        for gate in self.GATES:
            self.assertIn(gate, self.called(), gate)
        self.assertEqual(self.binds(servers), ['10.77.0.2', '10.77.0.2:4110', '127.0.0.1', '127.0.0.1:31313'])
        self.assertIn('D1_NET_CONTAINED=<unset>', self.seen.read_text())
        self.assertNotIn('network', self.receipt())


class BootProgressStatic(unittest.TestCase):
    """Offline: reads the script text."""

    def test_no_test_netconnection_and_progress_comes_before_the_emulator_start(self):
        text = BOOT.read_text(encoding='utf-8')
        self.assertNotIn('Test-NetConnection', text)
        self.assertIn('function Write-D1BootProgress', text)
        at = text.index('function Write-D1BootProgress')
        helper = text[at:at + 300]
        self.assertIn('catch', helper)
        launch = text.index('$emu = [Diagnostics.Process]::Start($emuPsi)')
        for step in ('reachability probe start', 'reachability probe done', 'add-type win done', 'add-type forms done',
                     'emulator config start', 'emulator users done', 'emulator home done', "'emulator start'",
                     '$emuPsi.UseShellExecute = $false', 'Unblock-File -LiteralPath $exe'):
            self.assertIn(step, text[:launch], step)
        self.assertIn("'emulator start failed'", text)
        self.assertIn('ConnectAsync($target, $serverPorts.Host[443]).Wait(5000)', text)


class PlayTogether(BootBase):
    """Session 'together': the relay's peer line gives the game its address (D1_NET_SELF) and its Guardian name (users.json)."""
    PEER = 'd1-relay: peer address=10.78.0.7 player=Peer-One_2'
    NOT_YET = "Our servers can't do Play together yet. Try again later."

    def users(self):
        return json.loads((self.lay.emu / 'user' / 'users.json').read_text(encoding='utf-8-sig'))['Users']['user'][0]['shadnet_npid']

    def test_the_peer_line_is_parsed_and_passed_on(self):
        r, out = self.boot(self.emu_capable, session='together', extra_env={'FAKE_PEER': self.PEER})
        self.assertEqual(r.returncode, 0, out)
        self.assertIn('--session together ', self.args_file.read_text())
        self.assertIn('D1_NET_SELF=10.78.0.7', self.seen.read_text())
        self.assertEqual(self.users(), 'Peer-One_2')

    def test_other_sessions_never_set_the_address_or_change_the_name(self):
        r, out = self.boot(self.emu_capable, extra_env={'FAKE_PEER': self.PEER, 'D1_PLAYER_NAME': 'Usual-Name'})
        self.assertEqual(r.returncode, 0, out)
        self.assertIn('D1_NET_SELF=<unset>', self.seen.read_text())
        self.assertEqual(self.users(), 'Usual-Name')

    def test_a_missing_or_malformed_peer_line_stops_the_start(self):
        for peer in ('', 'd1-relay: peer address=10.78.0.33 player=abc', 'd1-relay: peer address=10.78.0.3 player=bad name',
                     'd1-relay: peer address=10.78.0.3 player=' + 'a' * 17, 'd1-relay: peer address=10.78.1.3 player=abc'):
            with self.subTest(peer=peer):
                self.setUp()
                r, out = self.boot(self.emu_capable, session='together', extra_env={'FAKE_PEER': peer})
                self.assertNotEqual(r.returncode, 0, out)
                self.assertIn(self.NOT_YET, out)
                self.assertFalse(self.seen.exists(), 'the emulator started')
                self.assertFalse(alive(int((self.out / 'relay.pid').read_text())))

    def test_unknown_session_says_the_same_for_together_only(self):
        r, out = self.boot(self.emu_capable, session='together', relay_mode='unknownsession')
        self.assertIn(self.NOT_YET, out)
        self.setUp()
        r, out = self.boot(self.emu_capable, relay_mode='unknownsession')
        self.assertIn('Hosted servers: d1-relay: refused: unknown session', out)


class Refusals(BootBase):
    """The relay's exact refusals end the boot with a status word; any other refusal is plain 'failed'."""

    def test_each_refusal_has_its_status_and_leaves_nothing_running(self):
        for mode, word, text in (('full', 'server-full', 'refused: server full'), ('key', 'unknown-key', 'refused: unknown key'),
                                 ('other', 'failed', 'refused: tester key not accepted')):
            with self.subTest(mode=mode):
                self.setUp()
                r, out = self.boot(self.emu_capable, relay_mode=mode)
                self.assertNotEqual(r.returncode, 0, out)
                self.assertIn(f'Hosted servers: d1-relay: {text}', out)
                self.assertEqual(self.status.read_text().strip(), word)
                self.assertFalse(self.seen.exists(), 'the emulator started')
                self.assertFalse(alive(int((self.out / 'relay.pid').read_text())))
                self.assertIn(f'Hosted servers: d1-relay: {text}', (self.tmp / 'run' / 'boot-refused.txt').read_text())
                self.assert_address_only_in_relay_args(out)


def make_repo(tmp, session_dir):
    """A copy of the scripts a session runs, to run Start-D1Session.ps1 against stand-ins for the long scripts."""
    root = Path(tmp) / 'repo'
    (root / 'tools' / 'launcher').mkdir(parents=True)
    (root / 'tools' / 'ps4_setup').mkdir(parents=True)
    shutil.copy(SESSION, root / 'tools' / 'launcher' / 'Start-D1Session.ps1')
    shutil.copy(REPO / 'tools' / 'launcher' / 'session-base.env', root / 'tools' / 'launcher')
    shutil.copy(REPO / 'tools' / 'launcher' / 'session-tower.env', root / 'tools' / 'launcher')
    shutil.copy(SETUP / 'D1Paths.ps1', root / 'tools' / 'ps4_setup')
    shutil.copy(SETUP / 'D1Sfo.ps1', root / 'tools' / 'ps4_setup')
    shutil.copy(SETUP / 'd1-geared-profile-flags.ps1', root / 'tools' / 'ps4_setup')
    shutil.copytree(REPO / 'ps4' / 'profiles', root / 'ps4' / 'profiles')
    return root


# Stand-ins for the scripts the session runs: they do what the boot does at the relay's answer (write the status file the session
# waits on) and end the way the real ones end. The real boot's own mapping is tested above, the session's mapping here.
FULL_GAME_STANDIN = r'''
param([string]$Name, [string]$Profile, [string]$Set, [switch]$DryRun)
if ($env:D1_LAUNCHER_RELAY_URL -ne $env:EXPECT_URL) { "full-game saw the wrong address" ; exit 9 }
if ($env:FAKE_STATUS) { Start-Sleep -Milliseconds 700; [IO.File]::WriteAllText($env:D1_LAUNCHER_STATUS_FILE, $env:FAKE_STATUS + "`n") }
exit 0
'''
AGR_STANDIN = r'''
param([string]$Name, [string]$Extra, [string]$UnlockFlags, [string]$Steps, [int]$Minutes, [int]$HostTimeoutSeconds, [switch]$NoAutoSkip,
      [switch]$Hosted, [string]$RelayKeyFile, [string]$RelayInstallId, [string]$RelayRelease, [string]$RelaySession)
if ($env:D1_LAUNCHER_RELAY_URL -ne $env:EXPECT_URL) { "agr saw the wrong address" ; exit 9 }
if ($env:FAKE_STATUS) { [IO.File]::WriteAllText($env:D1_LAUNCHER_STATUS_FILE, $env:FAKE_STATUS + "`n") }
exit $(if ($env:FAKE_STATUS -eq 'ready') { 0 } else { 2 })
'''


@unittest.skipUnless(PWSH and WINDOWS, 'the session script is a Windows script')
class SessionExitCodes(unittest.TestCase):
    """Start-D1Session.ps1 ends with 75 (server full) or 76 (unknown key) from the boot's status, for every session; others keep their code."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.addCleanup(self._tmp.cleanup)
        self.root = make_repo(self.tmp, None)
        (self.root / 'tools' / 'ps4_setup' / 'd1-full-game.ps1').write_text(FULL_GAME_STANDIN)
        (self.root / 'tools' / 'ps4_setup' / 'd1-agr-run.ps1').write_text(AGR_STANDIN)
        (self.root / 'tools' / 'ps4_setup' / 'd1-agr-postgame-watch.ps1').write_text('exit 0\n')
        self.appdata = self.tmp / 'localappdata'
        (self.appdata / 'ProjectTiger').mkdir(parents=True)
        (self.appdata / 'ProjectTiger' / 'tester-key.txt').write_text(KEY + '\n')
        self.game = self.tmp / 'dump'
        self.game.mkdir()
        self.fix = self.tmp / 'fixtures'
        (self.fix / 'mission').mkdir(parents=True)
        for f in ('agr-steps-hand-played.txt', 'lab-agr-quick-only-steps.txt', 'world-table-tower.txt'):
            (self.fix / 'mission' / f).write_text('x\n')
        (self.fix / 'scripts').mkdir()
        (self.fix / 'scripts' / 'activities.txt').write_text('164 act_cosmo_m0_highway start=113\n')
        (self.tmp / 'servers').mkdir()
        (self.tmp / 'staging').mkdir()
        (self.tmp / 'launcher.env').write_text('D1_SERVERS=hosted\n')

    def session(self, session, status, tower_ok=True):
        env = {k: v for k, v in os.environ.items() if not k.startswith('D1_')}
        env.update(LOCALAPPDATA=str(self.appdata), D1_PATHS_CONFIG=str(self.tmp / 'none.json'), D1_GAME=str(self.game),
                   D1_SERVER_BIN=str(self.tmp / 'servers'), D1_STAGING=str(self.tmp / 'staging'), D1_FIXTURES=str(self.fix),
                   D1_LAUNCHER_RELAY_URL=SENTINEL, EXPECT_URL=SENTINEL, FAKE_STATUS=status)
        return run_pwsh(['-File', str(self.root / 'tools' / 'launcher' / 'Start-D1Session.ps1'), '-Session', session, '-Name', 't-exit',
                         '-Settings', str(self.tmp / 'launcher.env')], env, timeout=300)

    def test_server_full_is_75_and_unknown_key_is_76_for_every_session(self):
        for session in ('orbit', 'mission1', 'tower'):
            for status, code in (('server-full', 75), ('unknown-key', 76)):
                with self.subTest(session=session, status=status):
                    r = self.session(session, status)
                    self.assertEqual(r.returncode, code, r.stdout + r.stderr)
                    self.assertNotIn(SENTINEL, r.stdout + r.stderr)

    def test_other_outcomes_keep_their_codes(self):
        r = self.session('orbit', 'ready')
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        r = self.session('orbit', 'failed')
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)   # d1-full-game returned 0, but the boot reported a failure: an error code
        r = self.session('mission1', 'failed')
        self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
        r = self.session('mission1', 'ready')
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_the_status_file_is_removed_and_a_local_session_sets_none(self):
        before = set(Path(tempfile.gettempdir()).glob('d1-hosted-status-*'))
        self.session('mission1', 'server-full')
        self.assertEqual(set(Path(tempfile.gettempdir()).glob('d1-hosted-status-*')), before)
        (self.tmp / 'launcher.env').write_text('D1_SERVERS=local\n')
        r = self.session('mission1', '')
        self.assertEqual(r.returncode, 9, r.stdout + r.stderr)   # the stand-in sees no address: a local session removes it


@unittest.skipUnless(PWSH and WINDOWS, 'the real scripts\' texts')
class Structure(unittest.TestCase):
    def test_one_table_maps_the_refusals_in_each_script(self):
        boot = BOOT.read_text(encoding='utf-8')
        session = SESSION.read_text(encoding='utf-8')
        self.assertEqual(boot.count('refused: server full'), 1)
        self.assertEqual(boot.count('refused: unknown key'), 1)
        self.assertEqual(session.count("$D1OutcomeExit['server-full'] = 75"), 1)
        self.assertEqual(session.count("$D1OutcomeExit['unknown-key'] = 76"), 1)
        self.assertEqual(len(re.findall(r'\bexit 7[56]\b', session)), 0)

    def test_the_address_is_not_a_parameter_of_any_script(self):
        for name in ('Start-D1ContainedBoot.ps1', 'd1-agr-run.ps1', 'd1-lab-served.ps1', 'd1-full-game.ps1'):
            text = (SETUP / name).read_text(encoding='utf-8')
            self.assertNotRegex(text, r'\[string\]\$RelayUrl', name)
        session = SESSION.read_text(encoding='utf-8')
        self.assertNotIn('-RelayUrl', session)
        self.assertNotIn('launch:RELAY_URL', session)

    def test_the_boot_takes_the_address_out_of_the_environment_first(self):
        text = BOOT.read_text(encoding='utf-8')
        self.assertLess(text.index('Remove-Item -Path env:D1_LAUNCHER_RELAY_URL'), text.index('$relayRun = Start-D1Relay'))
        self.assertLess(text.index('Remove-Item -Path env:D1_LAUNCHER_RELAY_URL'), text.index('$emu = [Diagnostics.Process]::Start($emuPsi)'))

    def test_the_emulator_is_never_started_without_the_block_or_the_line(self):
        text = BOOT.read_text(encoding='utf-8').replace('\r\n', '\n')
        start = text.index('$emu = [Diagnostics.Process]::Start($emuPsi)')
        gate = text.index('if ($Contained) {', start)
        self.assertLess(start, gate)
        self.assertLess(gate, text.index('$taps = 0;'))   # the line is confirmed before the emulator is left to its loop
        self.assertIn('Stop-Process -Id $emu.Id -Force', text[gate:text.index('$taps = 0;')])
        # the block gates are skipped only when the line is the gate
        self.assertIn('$Contained = [bool](($Hosted -or ($LocalContained -and $LabIp -and -not (Test-D1Wine))) -and (Test-D1ContainedCapable $exe))', text)

    def test_the_line_has_time_to_reach_the_log_file(self):
        # The emulator flushes its log only when a 4 KiB block fills; 30 s stopped warm-cache starts whose line was still in memory.
        m = re.search(r'\[int\]\$ContainedLineSeconds = (\d+)', BOOT.read_text(encoding='utf-8'))
        self.assertIsNotNone(m)
        self.assertGreaterEqual(int(m.group(1)), 90)


@unittest.skipUnless(PWSH and WINDOWS, 'pwsh on Windows')
class TesterSetupLists(unittest.TestCase):
    HOSTED = ['pwsh', 'game', 'eboot_pin', 'param_sfo', 'packages', 'modules', 'emulator', 'emulator_config', 'relay']
    LOCAL = ['pwsh', 'game', 'eboot_pin', 'param_sfo', 'packages', 'modules', 'manifest', 'eboot_elf', 'emulator', 'emulator_config', 'servers']

    def run_setup(self, lay, settings, capable, with_relay=True, hosts_text=''):
        exe = lay.emu / 'shadPS4.exe'
        exe.write_bytes(b'MZ' + (b'\0' + NEEDLE + b'\0' if capable else b'\0'))
        if with_relay:
            (lay.bin / 'd1-relay.exe').write_bytes(b'MZ')
        f = lay.tmp / 'launcher.env'
        if settings is not None:
            f.write_text(settings)
        hosts = lay.tmp / 'hosts-standin'
        hosts.write_text(hosts_text)
        r = run_pwsh(['-File', str(TESTER_SETUP), '-Json', '-Settings', str(f), '-SystemHosts', str(hosts)], lay.env())
        lines = [json.loads(l) for l in r.stdout.splitlines() if l.strip()]
        return r, lines

    def test_hosted_lists_with_a_contained_emulator_and_with_an_older_one(self):
        from test_tester_mode import Layout
        for settings in (None, 'D1_SERVERS=\n', 'D1_SERVERS=hosted\n'):
            with tempfile.TemporaryDirectory() as tmp:
                lay = Layout(tmp)
                r, lines = self.run_setup(lay, settings, capable=True)
                self.assertEqual(lines[0], {'servers': 'hosted'}, settings)
                self.assertEqual([l['check'] for l in lines[1:]], self.HOSTED, settings)
                self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
                self.assertTrue(all(l['ok'] for l in lines[1:]))
        with tempfile.TemporaryDirectory() as tmp:
            lay = Layout(tmp)
            r, lines = self.run_setup(lay, 'D1_SERVERS=hosted\n', capable=False)
            self.assertEqual([l['check'] for l in lines[1:]], self.HOSTED + ['network'])

    BLOCK = '127.0.0.1 localhost\r\n# >>> D1 local redirects (x)\r\n10.77.0.2   signon.deadorbit.net\r\n# <<< D1 local redirects\r\n'

    def test_the_old_hosts_block_is_a_warning_row_that_never_blocks(self):
        from test_tester_mode import Layout
        with tempfile.TemporaryDirectory() as tmp:
            lay = Layout(tmp)
            r, lines = self.run_setup(lay, 'D1_SERVERS=hosted\n', capable=True, hosts_text=self.BLOCK)
            old = next(l for l in lines[1:] if l['check'] == 'old_network')
            self.assertFalse(old['ok'])
            self.assertIn('no longer needs it', old['detail'])
            self.assertIn('can stop other games from signing in', old['detail'])
            self.assertIn('d1-lab-net-remove.cmd', old['fix'])
            self.assertEqual([l['check'] for l in lines[1:] if l['check'] != 'old_network'], self.HOSTED)
            self.assertEqual([l['check'] for l in lines[1:] if not l['ok']], ['old_network'])
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)   # a warning: the exit code keeps its meaning

    def test_no_old_network_row_without_the_block_or_with_an_older_emulator(self):
        from test_tester_mode import Layout
        with tempfile.TemporaryDirectory() as tmp:
            r, lines = self.run_setup(Layout(tmp), 'D1_SERVERS=hosted\n', capable=True)
            self.assertEqual([l['check'] for l in lines[1:]], self.HOSTED)
        with tempfile.TemporaryDirectory() as tmp:   # the old emulator needs that block
            r, lines = self.run_setup(Layout(tmp), 'D1_SERVERS=hosted\n', capable=False, hosts_text=self.BLOCK)
            self.assertNotIn('old_network', [l['check'] for l in lines[1:]])
        with tempfile.TemporaryDirectory() as tmp:   # This PC with a contained emulator needs no block either
            r, lines = self.run_setup(Layout(tmp), 'D1_SERVERS=local\n', capable=True, hosts_text=self.BLOCK)
            self.assertIn('old_network', [l['check'] for l in lines[1:]])

    def test_a_missing_relay_fails_its_check_with_a_fix(self):
        from test_tester_mode import Layout
        with tempfile.TemporaryDirectory() as tmp:
            lay = Layout(tmp)
            r, lines = self.run_setup(lay, None, capable=True, with_relay=False)
            relay = next(l for l in lines if l.get('check') == 'relay')
            self.assertFalse(relay['ok'])
            self.assertTrue(relay['fix'])
            self.assertEqual(r.returncode, 1)

    def test_this_pc_under_wine_fails_the_network_check_as_the_boot_refuses_it(self):
        from test_tester_mode import Layout
        with tempfile.TemporaryDirectory() as tmp:
            tools = Path(tmp) / 'repo' / 'tools'
            shutil.copytree(TESTER_SETUP.parents[1], tools, ignore=shutil.ignore_patterns('launcher', '__pycache__'))
            with (tools / 'ps4_setup' / 'D1Paths.ps1').open('a', encoding='utf-8') as f:
                f.write('\nfunction Test-D1Wine { $true }\n')
            with mock.patch(f'{__name__}.TESTER_SETUP', tools / 'ps4_setup' / TESTER_SETUP.name):
                _, lines = self.run_setup(Layout(tmp), 'D1_SERVERS=local\n', capable=True)
        net = next(l for l in lines[1:] if l['check'] == 'network')
        self.assertFalse(net['ok'])
        self.assertIn('This PC needs Windows', net['fix'])

    def test_local_checks_the_network_only_with_an_older_emulator(self):
        from test_tester_mode import Layout
        with tempfile.TemporaryDirectory() as tmp:
            lay = Layout(tmp)
            r, lines = self.run_setup(lay, 'D1_SERVERS=local\n', capable=True)
            self.assertEqual(lines[0], {'servers': 'local'})
            self.assertEqual([l['check'] for l in lines[1:]], self.LOCAL)
        with tempfile.TemporaryDirectory() as tmp:
            r, lines = self.run_setup(Layout(tmp), 'D1_SERVERS=local\n', capable=False)
            self.assertEqual([l['check'] for l in lines[1:]], self.LOCAL + ['network'])


class OldNetworkSetup(BootBase):
    """The old network setup's hosts block (d1-lab-net.ps1) and a Windows without the adapter classes, on the boot. Read only: the hosts file
    is a stand-in (-SystemHosts), the cmdlets are the file's doubles, nothing real is changed or started."""

    BLOCK = '127.0.0.1 localhost\r\n# >>> D1 local redirects (tools/contain-d1.ps1)\r\n10.77.0.2   signon.deadorbit.net\r\n# <<< D1 local redirects\r\n'

    def test_the_hosts_block_is_named_never_changed_with_the_contained_network(self):
        self.hosts.write_bytes(self.BLOCK.encode('ascii'))
        before = self.hosts.read_bytes()
        r, out = self.boot(self.emu_capable)
        self.assertEqual(r.returncode, 0, out)
        self.assertIn('The old network setup is still on this PC. Destiny no longer needs it', out)
        self.assertIn('can stop other games from signing in', out)
        self.assertIn('d1-lab-net-remove.cmd', out)
        self.assertIn('Run as administrator', out)
        self.assertTrue(self.receipt()['oldNetworkSetupInHosts'])
        self.assertEqual(self.hosts.read_bytes(), before)   # never edited

    def test_no_notice_without_the_block_or_with_the_old_emulator_that_needs_it(self):
        self.hosts.write_text('127.0.0.1 localhost\r\n')
        r, out = self.boot(self.emu_capable)
        self.assertNotIn('old network setup', out)
        self.assertNotIn('oldNetworkSetupInHosts', self.receipt())
        self.setUp()
        self.hosts.write_text(self.BLOCK)
        r, out = self.boot(self.emu_plain)
        self.assertNotIn('no longer needs it', out)

    def test_invalid_class_is_said_in_plain_words_on_the_lab_path(self):
        stub = STUBS.replace("Log 'Get-NetAdapter'; [pscustomobject]", "Log 'Get-NetAdapter'; throw 'Invalid class'; [pscustomobject]")
        self.assertNotEqual(stub, STUBS)
        self.driver.write_text(stub, encoding='utf-8')
        r, out = self.boot(self.emu_plain)
        self.assertNotEqual(r.returncode, 0, out)
        self.assertIn('This Windows cannot read its network adapters', out)
        self.assertIn('update to the current release', out)
        self.assertNotIn('Invalid class', out)
        self.assertFalse(self.seen.exists(), 'the emulator started')
        self.assertFalse(self.args_file.exists(), 'the relay started')


class RealChain(BootBase):
    """Start-D1Session.ps1 -Session mission1 through the REAL d1-agr-run.ps1 -> d1-lab-served.ps1 -> Start-D1ContainedBoot.ps1, with the
    stand-in relay refusing and the stand-in contained-capable emulator (the Windows network cmdlets are the machine's own: a contained
    boot only reads listeners). Nothing may be left running, the emulator never starts, and it must not take a minute."""

    def chain(self, mode, session='mission1', activity=0):
        import time
        (self.tmp / 'launcher.env').write_text('D1_SERVERS=hosted' + chr(10))
        appdata = self.tmp / 'localappdata'
        (appdata / 'ProjectTiger').mkdir(parents=True, exist_ok=True)
        (appdata / 'ProjectTiger' / 'tester-key.txt').write_text(KEY + chr(10))
        shutil.copy(self.emu_capable, self.lay.emu / 'shadPS4.exe')
        env = self.lay.env()
        env.update(LOCALAPPDATA=str(appdata), D1_STAGING=str(self.tmp / 'staging'), D1_LAUNCHER_RELAY_URL=SENTINEL, FAKE_MODE=mode,
                   FAKE_ARGS=str(self.args_file), FAKE_EMU_SEEN=str(self.seen), FAKE_RELAY_ENV=str(self.relay_env))
        started = time.time()
        r = run_pwsh(['-File', str(SESSION), '-Session', session, '-Name', 't-chain', '-Settings', str(self.tmp / 'launcher.env'),
                         *(['-Activity', str(activity)] if activity else [])], env, timeout=300)
        return r, r.stdout + r.stderr, time.time() - started

    def busy(self):
        r = run_pwsh(['-Command', "Get-Process shadPS4,d1-relay,d1-responder,d1-activity-host,shadnet-server -ErrorAction SilentlyContinue | ForEach-Object Id"],
                     dict(os.environ))
        return r.stdout.split()

    def test_the_real_chain_ends_with_75_and_76_in_under_a_minute_and_leaves_nothing(self):
        if self.busy():
            self.skipTest('a real emulator or server is running (pids %s): the real scripts refuse to start' % ' '.join(self.busy()))
        for mode, code in (('full', 75), ('key', 76), ('other', 2)):
            with self.subTest(mode=mode):
                self.setUp()
                r, out, secs = self.chain(mode)
                print(f'real chain {mode}: exit {r.returncode} after {secs:.1f} s')
                self.assertEqual(r.returncode, code, out)
                self.assertLess(secs, 60)
                self.assertFalse(self.seen.exists(), 'the emulator started')
                folders = list((self.tmp / 'staging' / 'contained-boot').glob('*-t-chain'))
                self.assertEqual(len(folders), 1, out)
                self.assertFalse(alive(int((folders[0] / 'relay.pid').read_text())), 'the relay was left running')
                self.assertEqual(self.busy(), [], 'a stand-in is still running')
                self.assertNotIn(SENTINEL, out)
                self.assert_address_only_in_relay_args(out)
                self.assertIn('boot-refused.txt', ' '.join(p.name for p in folders[0].iterdir()))

    def test_an_activity_reaches_the_relay_client_through_the_whole_chain(self):
        if self.busy():
            self.skipTest('a real emulator or server is running (pids %s): the real scripts refuse to start' % ' '.join(self.busy()))
        r, out, secs = self.chain('full', activity=168)
        self.assertEqual(r.returncode, 75, out)   # the stand-in relay says the server is full: the start ends there, after the relay was started
        args = self.args_file.read_text()
        self.assertIn('--session mission1 ', args)
        self.assertTrue(args.strip().endswith('--activity 168'), args)
        self.assertNotIn(SENTINEL, out)
        self.setUp()
        r, out, secs = self.chain('full')
        self.assertEqual(r.returncode, 75, out)
        self.assertNotIn('--activity', self.args_file.read_text())


class FailurePaths(unittest.TestCase):
    def test_the_boot_stops_what_it_started_by_pid_on_any_failure_before_it_reports(self):
        text = BOOT.read_text(encoding='utf-8').replace(chr(13) + chr(10), chr(10))
        trap = text[text.index('trap {'):text.index('if ($NoEmulator -and $NoServers)')]
        self.assertIn('Stop-Process -Id $emu.Id', trap)
        self.assertIn('Stop-Process -Id $sp.Id', trap)
        self.assertLess(trap.index('AppendAllText'), trap.index('Stop-Process -Id $emu.Id'))
        self.assertLess(trap.index('Stop-Process -Id $sp.Id'), trap.index('Write-D1Status'))
        self.assertNotRegex(text, r'Stop-Process -Name|taskkill')

    def test_the_trap_changes_nothing_for_local_and_lab_runs(self):
        text = BOOT.read_text(encoding='utf-8').replace(chr(13) + chr(10), chr(10))
        trap = text[text.index('trap {'):text.index('if ($NoEmulator -and $NoServers)')]
        self.assertIn('if ($Hosted -and $emu', trap)
        self.assertIn('if ($Hosted -and $sp', trap)

    def test_ready_is_reported_only_after_the_emulator_has_a_checked_network(self):
        text = BOOT.read_text(encoding='utf-8').replace(chr(13) + chr(10), chr(10))
        self.assertEqual(text.count("Write-D1Status 'ready'"), 2)
        confirmed = text.index('$receipt.containedNetworkConfirmed = $true')
        self.assertGreater(text.index("Write-D1Status 'ready'", confirmed), confirmed)
        self.assertGreater(text.index("Write-D1Status 'ready'"), text.index('$emu = [Diagnostics.Process]::Start($emuPsi)'))
        session = SESSION.read_text(encoding='utf-8')
        self.assertIn('Exit-Session 0 ($D1RelayReadySeconds + $D1EmulatorLineSeconds + 120)', session)   # test_agr_run_wait.py adds them up

    def test_agr_run_waits_longer_than_the_boot_trap_can_take(self):
        text = (SETUP / 'd1-agr-run.ps1').read_text(encoding='utf-8')
        self.assertRegex(text, r'\$servedProc\.WaitForExit\(90000\)')

    def test_agr_run_stops_the_script_it_started_by_pid_when_it_gives_up(self):
        text = (SETUP / 'd1-agr-run.ps1').read_text(encoding='utf-8')
        self.assertIn('Stop-Process -Id $servedProc.Id', text)
        self.assertNotRegex(text, r'Stop-Process -Name')


if __name__ == '__main__':
    unittest.main()
