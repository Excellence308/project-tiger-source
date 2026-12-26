# SPDX-License-Identifier: GPL-2.0-or-later
"""ps4/hosting offline: the process supervisor, the settings-file trust rule and d1-set-run's dry run.

Nothing here starts a game server. The supervisor tests start a harmless stand-in script for the set runner
(D1H_SET_RUN_BIN, a test-only variable) and stop it again; they need Linux (/proc, setsid) and skip with a printed
reason elsewhere. d1-set-run's dry run renders the environment and prints the commands it would start.
"""
import json
import os
import re
import shlex
import signal
from pathlib import Path
import shutil
import socket
import stat
import subprocess
import tempfile
import threading
import time
import unittest

REPO = Path(__file__).resolve().parents[1]
HOSTING = REPO / 'ps4' / 'hosting'


def find_bash():
    exe = shutil.which('bash')
    if not exe:
        return None, 'bash is not installed'
    r = subprocess.run([exe, '-c', 'echo "$D1H_PROBE"'], capture_output=True, text=True, timeout=60,
                       env={**os.environ, 'D1H_PROBE': 'yes'}, cwd=HOSTING)
    return (exe, '') if r.stdout.strip() == 'yes' else (None, 'this bash does not pass the environment through')


BASH, WHY = find_bash()
LINUX = os.path.isdir('/proc/self') and shutil.which('setsid') is not None
needs_bash = unittest.skipUnless(BASH, f'bash unavailable: {WHY}')
PY3 = bool(BASH) and subprocess.run([BASH, '-c', 'python3 -c 1'], capture_output=True, cwd=HOSTING).returncode == 0
needs_python3 = unittest.skipUnless(PY3, 'python3 is not available inside bash')
needs_linux = unittest.skipUnless(BASH and LINUX, 'needs Linux with /proc and setsid (and bash)')
_SETTINGS = tempfile.TemporaryDirectory()
EMPTY_SETTINGS = Path(_SETTINGS.name, 'hosting.env').as_posix()   # a trusted (own, mode 0600) settings file
Path(EMPTY_SETTINGS).write_text('', encoding='utf-8')
os.chmod(EMPTY_SETTINGS, 0o600)


def sh(*args, env=None):
    e = {k: v for k, v in os.environ.items() if not k.startswith(('D1H_', 'D1R_', 'D1_'))}
    e.update(env or {})
    return subprocess.run([BASH, *args], capture_output=True, text=True, env=e, cwd=HOSTING, timeout=120)


def proc_start(pid):
    stat_ = Path(f'/proc/{pid}/stat').read_text()
    return stat_.rsplit(') ', 1)[1].split()[19]


def alive(pid):
    try:
        os.kill(pid, 0)
        return Path(f'/proc/{pid}/stat').read_text().rsplit(') ', 1)[1].split()[0] != 'Z'
    except (OSError, FileNotFoundError):
        return False


def wait_for(cond, seconds=15):
    end = time.time() + seconds
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.1)
    return False


@needs_bash
class SettingsTrust(unittest.TestCase):
    def source(self, envfile):
        r = sh('-c', '. ./d1h-common.sh; echo "$D1H_ROOT"', env={'D1H_ENV_FILE': envfile})
        return r.stdout.strip(), r.stderr

    def test_a_file_you_own_is_honoured_and_one_others_can_write_is_not(self):
        with tempfile.TemporaryDirectory() as t:
            f = Path(t) / 'hosting.env'
            f.write_text('D1H_ROOT=/trusted/root\n', encoding='utf-8')
            os.chmod(f, 0o600)
            self.assertEqual(self.source(f.as_posix())[0], '/trusted/root')
            os.chmod(f, 0o666)
            if os.name == 'nt' or stat.S_IMODE(os.stat(f).st_mode) & 0o022 == 0:
                self.skipTest('this file system cannot hold a group/world-writable mode')
            r = sh('-c', '. ./d1h-common.sh; echo "$D1H_ROOT"', env={'D1H_ENV_FILE': f.as_posix()})
            self.assertEqual(r.returncode, 2, 'a file others can write is an error, not a fall back to defaults')
            self.assertEqual(r.stdout.strip(), '')
            self.assertIn('not trusted', r.stderr)

    def decision_results(self, function, cases):
        # One bash startup; each decision still runs in its own subshell.
        # NUL framing keeps stdout, stderr and exit status separate per case.
        script = ['D1H_FUNCS_ONLY=1 . ./d1h-common.sh || exit 1']
        for args, *_ in cases:
            call = shlex.join([function, *map(str, args)])
            script.append(r"""( """ + call + r""" ); printf '\0%d\0' "$?"; printf '\0' >&2""")
        result = sh('-c', '\n'.join(script))
        self.assertEqual(result.returncode, 0, result.stderr)
        out, err = result.stdout.split('\0'), result.stderr.split('\0')
        self.assertEqual(len(out), 2 * len(cases) + 1)
        self.assertEqual(len(err), len(cases) + 1)
        return [(int(out[2*i+1]), out[2*i].strip(), err[i]) for i in range(len(cases))]

    def test_the_owner_and_mode_decision_with_made_up_values(self):
        cases = [
            ((0, 644, 1000), True), ((1000, 600, 1000), True), ((1000, 755, 1000), True),
            ((1001, 600, 1000), False), ((1000, 664, 1000), False), ((1000, 646, 1000), False),
            ((1000, 666, 1000), False), ((0, 666, 1000), False), ((0, 620, 1000), False),
            (('', 600, 1000), False), ((1000, 'rw', 1000), False),
        ]
        for (args, expected), (code, _, _) in zip(cases, self.decision_results('d1h_owner_mode_ok', cases)):
            with self.subTest(args=args):
                self.assertEqual(code, 0 if expected else 1)

    def test_the_supervisor_decision_with_made_up_values(self):
        cases = [
            (('auto', 1000, '', 1), 0, 'systemd', ''), (('auto', 1000, '', 0), 0, 'process', ''),
            (('auto', 0, '', 0), 0, 'process', ''), (('auto', 1000, 'svc', 0), 0, 'process', ''),
            (('auto', 0, 'svc', 0), 2, '', 'd1set@'), (('auto', 0, 'svc', 1), 0, 'systemd', ''),
            (('process', 0, 'svc', 0), 0, 'process', ''), (('systemd', 1000, '', 0), 0, 'systemd', ''),
            (('bogus', 1000, '', 1), 2, '', 'D1H_SUPERVISOR'),
        ]
        for (args, code, out, err), got in zip(cases, self.decision_results('d1h_supervisor_pick', cases)):
            with self.subTest(args=args):
                self.assertEqual(got[:2], (code, out))
                if err:
                    self.assertIn(err, got[2])
                else:
                    self.assertEqual(got[2], '')

    def test_the_trust_rule_rejects_a_symlinked_settings_file(self):
        with tempfile.TemporaryDirectory() as t:
            real = Path(t) / 'real.env'
            real.write_text('D1H_ROOT=/via/link\n', encoding='utf-8')
            os.chmod(real, 0o600)
            link = Path(t) / 'link.env'
            try:
                os.symlink(real, link)
            except (OSError, NotImplementedError):
                self.skipTest('cannot make a symlink here')
            r = sh('-c', '. ./d1h-common.sh', env={'D1H_ENV_FILE': link.as_posix()})
            self.assertEqual(r.returncode, 2, r.stdout)
            self.assertIn('not trusted', r.stderr)

    def test_the_trust_rule_is_about_the_owner_not_about_sudo(self):
        text = (HOSTING / 'd1h-common.sh').read_text(encoding='utf-8')
        self.assertNotIn('SUDO_USER', text.replace('Under `sudo up`', ''))
        self.assertIn('id -ru', text)

    def test_the_sudoers_rule_does_not_keep_the_settings_path(self):
        env_keep = [l for l in (HOSTING / 'systemd' / 'sudoers.d1-relay.in').read_text(encoding='utf-8').splitlines()
                    if l.startswith('Defaults')]
        self.assertTrue(env_keep)
        self.assertNotIn('D1H_ENV_FILE', env_keep[0])

    def test_the_sudoers_rule_keeps_every_variable_the_relay_sets(self):
        env_keep = [l for l in (HOSTING / 'systemd' / 'sudoers.d1-relay.in').read_text(encoding='utf-8').splitlines()
                    if l.startswith('Defaults')][0]
        kept = set(re.findall(r'D1R_[A-Z_]+', env_keep))
        sets_rs = (HOSTING.parent / 'd1-server' / 'crates' / 'd1-relay' / 'src' / 'sets.rs').read_text(encoding='utf-8')
        body = sets_rs.split('fn hook_env(', 1)[1].split('#[cfg(test)]', 1)[0]
        sent = set(re.findall(r'"(D1R_[A-Z_]+)"', body))
        self.assertIn('D1R_TIER', sent)
        self.assertEqual(sent - kept, set(), 'sudo would strip these before d1-slot sees them')

    def test_d1_slot_refuses_an_untrusted_settings_file(self):
        with tempfile.TemporaryDirectory() as t:
            f = Path(t) / 'hosting.env'
            f.write_text('', encoding='utf-8')
            os.chmod(f, 0o666)
            if os.name == 'nt' or stat.S_IMODE(os.stat(f).st_mode) & 0o022 == 0:
                self.skipTest('this file system cannot hold a group/world-writable mode')
            env = {'D1R_SLOT': '3', 'D1R_TESTER': 'talice', 'D1R_SESSION': 'orbit', 'D1R_LAB_ADDR': '127.77.3.2',
                   'D1R_LOOP_ADDR': '127.77.3.1', 'D1R_STORE_DIR': '/nowhere/store/talice',
                   'D1R_LOG_DIR': '/nowhere/logs/talice/s1', 'D1H_ENV_FILE': f.as_posix()}
            for tool, args in (('./d1-slot', ('start', '--dry-run')), ('./d1-release', ()), ('./d1-tower-areas', ())):
                with self.subTest(tool):
                    r = sh(tool, *args, env=env)
                    self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
                    self.assertIn('not trusted', r.stderr)
                    self.assertNotIn('would start', r.stdout)

    def test_a_missing_settings_file_named_by_the_caller_is_an_error_too(self):
        r = sh('-c', '. ./d1h-common.sh', env={'D1H_ENV_FILE': '/nonexistent/hosting.env'})
        self.assertEqual(r.returncode, 2)

    def test_hosted_example_pins_what_the_hosted_server_needs(self):
        text = (HOSTING / 'hosting.env.hosted.example').read_text(encoding='utf-8')
        for k in ('D1H_SUPERVISOR=systemd', 'D1H_SRV_USER=', 'D1H_SRV_GROUP=', 'D1H_REPORT_GROUP=', 'D1H_DEV_TESTERS=',
                  'D1H_SCRIPTS_OVERRIDE_DIR=', 'D1H_FLAGS_DIR='):
            self.assertIn(k, text)
        self.assertIn('<lab key pattern>', text)
        self.assertNotIn('are the hosted', (HOSTING / 'hosting.env.example').read_text(encoding='utf-8').split('Plain NAME', 1)[1][:400])


@needs_bash
class UpDryRun(unittest.TestCase):
    def test_the_dry_run_lists_every_step_even_with_blockers(self):
        with tempfile.TemporaryDirectory() as t:
            home = Path(t).as_posix() + '/home'
            r = sh('./up', '--dry-run', '--home', home, env={'PATH': os.environ['PATH']})
            self.assertEqual(r.returncode, 0, r.stderr)
            for n in range(1, 7):
                self.assertIn(f'up: step {n}:', r.stdout)
            self.assertIn('would: exec the relay', r.stdout)
            self.assertIn('would: create', r.stdout)
            self.assertFalse(os.path.exists(home))
            self.assertNotIn('d1t_', r.stdout + r.stderr)

    def test_stop_sets_in_a_dry_run_stops_nothing(self):
        with tempfile.TemporaryDirectory() as t:
            home = Path(t).as_posix() + '/home'
            envdir = Path(t) / 'set-env'
            envdir.mkdir(parents=True)
            (envdir / '4.env').write_text("D1R_SLOT=4\n", encoding='utf-8')
            (Path(home)).mkdir()
            (Path(home) / 'hosting.env').write_text(f'D1H_ENV_DIR={envdir.as_posix()}\n', encoding='utf-8')
            os.chmod(Path(home) / 'hosting.env', 0o600)
            r = sh('./up', '--dry-run', '--stop-sets', '--home', home)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn('would: stop slot 4', r.stdout)
            self.assertTrue((envdir / '4.env').exists())

    def up_settings(self, home, **extra):
        return sh('./up', '--home', home, '--tester', 'tdev', '--max-sets', '3',
                  env={'D1H_TEST': '1', 'D1H_UP_ONLY': 'settings', 'PATH': os.environ['PATH'], 'HOME': os.environ.get('HOME', '/tmp'), **extra})

    @unittest.skipIf(os.name == 'nt', 'needs POSIX file modes')
    def test_up_replaces_a_settings_file_that_fails_the_trust_rule_and_checks_the_result(self):
        with tempfile.TemporaryDirectory() as t:
            home = Path(t) / 'home'
            r = self.up_settings(home.as_posix())
            self.assertEqual(r.returncode, 0, r.stderr)
            f = home / 'hosting.env'
            self.assertEqual(stat.S_IMODE(os.stat(f).st_mode), 0o600)
            self.assertIn('D1H_MAX_SLOTS=3', f.read_text(encoding='utf-8'))
            self.assertEqual(sh('-c', '. ./d1h-common.sh; echo "$D1H_MAX_SLOTS"', env={'D1H_ENV_FILE': f.as_posix()}).stdout.strip(), '3')
            # what a second run by another owner leaves behind: a file the rule rejects (made group/world writable here)
            os.chmod(f, 0o666)
            if stat.S_IMODE(os.stat(f).st_mode) & 0o022 == 0:
                self.skipTest('this file system cannot hold a group/world-writable mode')
            self.assertEqual(sh('-c', '. ./d1h-common.sh', env={'D1H_ENV_FILE': f.as_posix()}).returncode, 2)
            old = os.stat(f).st_ino
            r = self.up_settings(home.as_posix())
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertNotEqual(os.stat(f).st_ino, old, 'the file is replaced, not rewritten in place')
            self.assertEqual(stat.S_IMODE(os.stat(f).st_mode), 0o600)
            self.assertEqual(sh('-c', '. ./d1h-common.sh; echo "$D1H_MAX_SLOTS"', env={'D1H_ENV_FILE': f.as_posix()}).stdout.strip(), '3')
            self.assertEqual([p.name for p in home.glob('.hosting.env.*')], [], 'no temporary file is left')
            # a symlink in its place is replaced by a plain file, not followed
            elsewhere = Path(t) / 'elsewhere.env'
            elsewhere.write_text('keep\n', encoding='utf-8')
            f.unlink()
            os.symlink(elsewhere, f)
            r = self.up_settings(home.as_posix())
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertFalse(f.is_symlink())
            self.assertEqual(elsewhere.read_text(encoding='utf-8'), 'keep\n')

    @unittest.skipIf(os.name == 'nt', 'needs POSIX file modes')
    def test_stop_sets_refuses_an_untrusted_settings_file(self):
        with tempfile.TemporaryDirectory() as t:
            home = Path(t) / 'home'
            home.mkdir()
            f = home / 'hosting.env'
            f.write_text('D1H_ENV_DIR=/nowhere\n', encoding='utf-8')
            os.chmod(f, 0o666)
            if stat.S_IMODE(os.stat(f).st_mode) & 0o022 == 0:
                self.skipTest('this file system cannot hold a group/world-writable mode')
            r = sh('./up', '--stop-sets', '--home', home.as_posix())
            self.assertEqual(r.returncode, 1)
            self.assertIn('not trusted', r.stderr)

    def test_the_home_is_made_absolute(self):
        r = sh('./up', '--dry-run', '--home', 'relative/./a/../home')
        self.assertRegex(r.stdout, r'step 3: create /[^ ]*/relative/home ')
        self.assertNotIn('..', r.stdout.split('step 3:', 1)[1].split('\n', 1)[0])
        r = sh('./up', '--dry-run', '--home', 'x y/home')
        self.assertRegex(r.stdout, r'step 3: create /[^\n]*/x y/home ', 'a blank in the home survives')

    def test_up_does_not_use_readlink_dash_m(self):
        text = (HOSTING / 'up').read_text(encoding='utf-8')
        self.assertNotIn('readlink -m', text)
        self.assertNotIn('readlink -f', text)


@needs_bash
class SlotChildEnvironment(unittest.TestCase):
    def test_the_child_environment_is_an_allow_list(self):
        env = {'D1R_SLOT': '3', 'D1R_TESTER': 'talice', 'D1R_SESSION': 'orbit', 'D1R_LAB_ADDR': '127.77.3.2',
               'D1R_LOOP_ADDR': '127.77.3.1', 'D1R_STORE_DIR': '/nowhere/store/talice',
               'D1R_LOG_DIR': '/nowhere/logs/talice/s1', 'D1H_STORE_ROOT': '/nowhere/store', 'D1H_LOG_ROOT': '/nowhere/logs',
               'D1H_ENV_DIR': '/nowhere/set-env', 'D1H_ENV_FILE': EMPTY_SETTINGS, 'D1H_SUPERVISOR': 'process',
               'D1_STORE': '1', 'D1_RELAY_KEY': 'secret-in-your-shell', 'D1_EBOOT': '/mine'}
        r = sh('./d1-slot', 'start', '--dry-run', env=env)
        self.assertEqual(r.returncode, 0, r.stderr)
        line = [l for l in r.stdout.splitlines() if 'child environment' in l][0]
        self.assertNotIn('D1_', line.replace('D1H_ENV_FILE', ''))
        for name in ('PATH', 'HOME', 'LANG', 'D1H_ENV_FILE'):
            self.assertIn(name, line.split(':', 1)[1].split(), f'{name} must be in the child environment listing')
        self.assertNotIn('D1H_STORE_ROOT', line, 'only the settings file carries D1H_ settings to the child')
        self.assertNotIn('secret', r.stdout)

    def test_process_mode_refuses_d1h_settings_that_the_child_would_not_see(self):
        env = {'D1R_SLOT': '3', 'D1R_TESTER': 'talice', 'D1R_SESSION': 'orbit', 'D1R_LAB_ADDR': '127.77.3.2',
               'D1R_LOOP_ADDR': '127.77.3.1', 'D1R_STORE_DIR': '/nowhere/store/talice',
               'D1R_LOG_DIR': '/nowhere/logs/talice/s1', 'D1H_STORE_ROOT': '/nowhere/store', 'D1H_LOG_ROOT': '/nowhere/logs',
               'D1H_ENV_DIR': '/nowhere/set-env', 'D1H_SUPERVISOR': 'process'}
        r = sh('./d1-slot', 'start', '--dry-run', env=env)
        self.assertEqual(r.returncode, 2, r.stdout)
        self.assertIn('D1H_ENV_FILE is not set', r.stderr)
        self.assertIn('D1H_STORE_ROOT', r.stderr)
        self.assertNotIn('would start', r.stdout)
        # with a settings file it goes on; under systemd the unit reads the settings, so no file is needed
        self.assertEqual(sh('./d1-slot', 'start', '--dry-run', env={**env, 'D1H_ENV_FILE': EMPTY_SETTINGS}).returncode, 0)
        self.assertEqual(sh('./d1-slot', 'start', '--dry-run', env={**env, 'D1H_SUPERVISOR': 'systemd'}).returncode, 0)

    def test_the_lost_settings_decision_with_made_up_values(self):
        def lost(sup, file, *names):
            r = sh('-c', 'D1H_FUNCS_ONLY=1 . ./d1h-common.sh; d1h_lost_settings "$@"', '_', sup, file, *names)
            return r.returncode == 0, r.stdout.strip()
        self.assertEqual(lost('process', '', 'D1H_ROOT', 'D1H_ENV_DIR'), (True, 'D1H_ROOT D1H_ENV_DIR'))
        self.assertEqual(lost('process', '/some/file', 'D1H_ROOT')[0], False)
        self.assertEqual(lost('process', '')[0], False, 'nothing set: nothing lost')
        self.assertEqual(lost('systemd', '', 'D1H_ROOT')[0], False)


def reserved_port(case):
    # #1425 Reserve a closed port throughout the wait. A wildcard HTTPS listener cannot answer it.
    sock = socket.socket()
    case.addCleanup(sock.close)
    sock.bind(('127.77.2.2', 0))
    return str(sock.getsockname()[1])


@needs_linux
class ProcessSupervisor(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        # a root with a blank in its name: the slot env file must survive being sourced
        self.root = Path(self._tmp.name) / 'a root with blanks'
        self.root.mkdir()
        self.envdir = self.root / 'set-env'
        self.settings = self.root / 'hosting.env'
        self.settings.write_text('', encoding='utf-8')
        os.chmod(self.settings, 0o600)
        self.standin = self.root / 'standin-set-run.sh'
        self.standin.write_text('#!/bin/bash\nenv > "$(dirname "$0")/env.out"\nsleep 120\n', encoding='utf-8')
        os.chmod(self.standin, 0o755)
        self.pidfile = self.envdir / '2.pid'
        self.env = {
            'D1R_SLOT': '2', 'D1R_TESTER': 'talice', 'D1R_SESSION': 'orbit', 'D1R_LAB_ADDR': '127.77.2.2',
            'D1R_LOOP_ADDR': '127.77.2.1', 'D1R_STORE_DIR': f'{self.root}/store/talice',
            'D1R_LOG_DIR': f'{self.root}/logs/talice/s1', 'D1H_STORE_ROOT': f'{self.root}/store',
            'D1H_LOG_ROOT': f'{self.root}/logs', 'D1H_ENV_DIR': str(self.envdir), 'D1H_ENV_FILE': str(self.settings),
            'D1H_SUPERVISOR': 'process', 'D1H_SET_RUN_BIN': str(self.standin), 'D1H_TEST': '1',
            'D1H_READY_PORT': reserved_port(self),
            'D1H_START_WAIT': '0',   # the stand-in never listens; the tests of the wait set their own
            'D1_STORE': '1', 'D1_RELAY_KEY': 'not-for-the-servers',
        }
        self.addCleanup(self.stop)

    def slot(self, action, **extra):
        return sh('./d1-slot', action, env={**self.env, **extra})

    def stop(self):
        try:
            self.slot('stop')
        except Exception:
            pass

    def test_start_runs_in_a_clean_environment_and_stop_ends_it(self):
        r = self.slot('start')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue(wait_for(lambda: (self.root / 'env.out').exists()))
        got = (self.root / 'env.out').read_text(encoding='utf-8')
        self.assertNotIn('D1_STORE', got)
        self.assertNotIn('D1_RELAY_KEY', got)
        self.assertIn('PATH=', got)
        pid, st = self.pidfile.read_text(encoding='utf-8').split()
        self.assertEqual(st, proc_start(int(pid)), 'the pid file holds the start time')
        self.assertEqual(sorted(p.name for p in self.envdir.glob('2.pid*')), ['2.pid'], 'the temporary pid file is renamed away')
        # the set does not inherit the slot's lock: another start or stop can take it while the set runs
        free = sh('-c', '. ./d1h-common.sh; d1h_lock "$D1H_ENV_DIR/2"', env={**self.env, 'D1H_LOCK_WAIT': '3'})
        self.assertEqual(free.returncode, 0, free.stderr)
        # the env file survives sourcing with blanks in the path
        out = sh('-c', f'. "{self.envdir}/2.env"; printf %s "$D1R_LOG_DIR"').stdout
        self.assertEqual(out, self.env['D1R_LOG_DIR'])
        # a second start for the same slot is refused: the slot is busy
        self.assertEqual(self.slot('start').returncode, 2)
        self.assertEqual(self.slot('stop').returncode, 0)
        self.assertTrue(wait_for(lambda: not alive(int(pid))), 'the set is gone')
        self.assertFalse(self.pidfile.exists())
        self.assertFalse((self.envdir / '2.env').exists())

    def test_a_set_that_dies_at_once_fails_the_start(self):
        self.standin.write_text('#!/bin/bash\nexit 1\n', encoding='utf-8')
        began = time.time()
        r = self.slot('start', D1H_START_WAIT='60')
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertLess(time.time() - began, 20)
        self.assertIn('ended before it answered', r.stderr)

    def test_a_slow_set_is_left_running(self):
        r = self.slot('start', D1H_START_WAIT='3')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue(alive(int(self.pidfile.read_text(encoding='utf-8').split()[0])))

    def test_start_returns_as_soon_as_the_set_answers(self):
        with socket.socket() as s:
            s.bind(('127.77.2.2', 0))
            # answers only once the set runs: its pid file is there
            answer = threading.Thread(target=lambda: wait_for(self.pidfile.exists) and s.listen(), daemon=True)
            answer.start()
            began = time.time()
            r = self.slot('start', D1H_START_WAIT='60', D1H_READY_PORT=str(s.getsockname()[1]))
            answer.join(20)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertLess(time.time() - began, 20)

    def test_a_port_another_program_holds_refuses_the_start(self):
        with socket.socket() as s:
            s.bind(('127.77.2.2', 0))
            s.listen()
            r = self.slot('start', D1H_START_WAIT='60', D1H_READY_PORT=str(s.getsockname()[1]))
        self.assertEqual(r.returncode, 2, r.stderr)
        self.assertIn('another program already answers', r.stderr)
        self.assertFalse(self.pidfile.exists())
        self.assertFalse((self.envdir / '2.env').exists())

    def test_a_stop_is_not_blocked_by_a_waiting_start(self):
        for mode in ('', 'mkdir'):
            with self.subTest(mode or 'flock'):
                extra = {'D1H_LOCK_MODE': mode, 'D1H_LOCK_WAIT': '5'}
                e = {k: v for k, v in os.environ.items() if not k.startswith(('D1H_', 'D1R_', 'D1_'))}
                e.update(self.env, D1H_START_WAIT='60', **extra)
                start = subprocess.Popen([BASH, './d1-slot', 'start'], cwd=HOSTING, stderr=subprocess.PIPE, text=True, env=e)
                self.addCleanup(start.kill)
                self.assertTrue(wait_for(self.pidfile.exists))
                r = self.slot('stop', **extra)
                self.assertEqual(r.returncode, 0, r.stderr)
                _, err = start.communicate(timeout=30)
                self.assertEqual(start.returncode, 1, err)

    def test_the_runner_stand_in_counts_only_with_d1h_test(self):
        r = sh('-c', '. ./d1h-common.sh; d1h_set_runner', env={**self.env})
        self.assertEqual(r.stdout.strip(), str(self.standin))
        r = sh('-c', '. ./d1h-common.sh; d1h_set_runner', env={**self.env, 'D1H_TEST': ''})
        self.assertEqual(r.stdout.strip(), f'{HOSTING.as_posix()}/d1-set-run', 'without D1H_TEST the real runner is used')

    def test_two_starts_of_one_slot_at_once_run_one_set(self):
        procs = [subprocess.Popen([BASH, './d1-slot', 'start'], cwd=HOSTING, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                  text=True, env={**{k: v for k, v in os.environ.items() if not k.startswith(('D1H_', 'D1R_', 'D1_'))}, **self.env})
                 for _ in range(2)]
        codes = sorted(p.wait(timeout=60) for p in procs)
        for p in procs:
            p.stdout.close(); p.stderr.close()
        self.assertEqual(codes, [0, 2], 'one start wins, the other finds the slot busy')

    def test_a_set_that_ends_by_itself_removes_its_pid_file(self):
        self.standin.write_text('#!/bin/bash\nexit 0\n', encoding='utf-8')
        self.assertEqual(self.slot('start').returncode, 0)
        self.assertTrue(wait_for(lambda: not self.pidfile.exists()), 'the wrapper removes the pid file on exit')

    def test_a_stale_pid_file_never_signals_an_unrelated_process(self):
        other = subprocess.Popen(['sleep', '120'])
        self.addCleanup(other.wait, timeout=10)
        self.addCleanup(other.kill)
        self.envdir.mkdir(parents=True, exist_ok=True)
        for what, start in (('right start time, wrong command line', proc_start(other.pid)), ('wrong start time', '1')):
            with self.subTest(what):
                self.pidfile.write_text(f'{other.pid} {start}\n', encoding='utf-8')
                (self.envdir / '2.env').write_text('D1R_TESTER=talice\n', encoding='utf-8')
                r = self.slot('stop')
                self.assertEqual(r.returncode, 0, r.stderr)
                time.sleep(0.5)
                self.assertTrue(alive(other.pid), f'{what}: an unrelated process must not be signalled')
                self.assertFalse(self.pidfile.exists(), 'a stale file is cleaned')
        # an old-format pid file (no start time) is stale too
        self.pidfile.write_text(f'{other.pid}\n', encoding='utf-8')
        self.assertEqual(self.slot('stop').returncode, 0)
        self.assertTrue(alive(other.pid))
        self.assertFalse(self.pidfile.exists())

    def test_only_the_runner_with_the_slot_as_its_own_argument_is_signalled(self):
        self.envdir.mkdir(parents=True, exist_ok=True)
        cases = {
            'same file name, another folder': [str(self.root / 'elsewhere' / self.standin.name), '2'],
            'runner followed by a longer slot': [str(self.standin), '22'],
            'slot before the runner': ['2', str(self.standin)],
            'runner and slot not adjacent': [str(self.standin), 'x', '2'],
            'runner path inside a longer argument': [str(self.standin) + '.bak', '2'],
        }
        # Block in bash itself. A separate sleep can outlive the shell and
        # hold a test runner's captured output open after the test finishes.
        def runner(*args):
            return subprocess.Popen([BASH, '-c', 'read -r _', '_', *args],
                                    stdin=subprocess.PIPE, start_new_session=True)

        def record(pid):
            self.pidfile.write_text(f'{pid} {proc_start(pid)}\n', encoding='utf-8')
            (self.envdir / '2.env').write_text('D1R_TESTER=talice\n', encoding='utf-8')

        for what, args in cases.items():
            with self.subTest(what), runner(*args) as other:
                record(other.pid)
                self.assertEqual(self.slot('stop').returncode, 0)
                other.communicate(b'ok\n', timeout=10)
                self.assertEqual(other.returncode, 0, f'{what}: must not be signalled')
                self.assertFalse(self.pidfile.exists())

        # Reap the matching child during stop. Otherwise its zombie keeps the
        # same start time in /proc for the entire TERM grace period.
        with runner(str(self.standin), '2') as other:
            record(other.pid)
            reaper = threading.Thread(target=other.wait)
            reaper.start()
            self.assertEqual(self.slot('stop').returncode, 0)
            reaper.join(timeout=10)
            self.assertEqual(other.returncode, -signal.SIGTERM, 'the matching runner is stopped')

    def test_the_argument_matcher_with_made_up_command_lines(self):
        def runs(*args):
            return sh('-c', 'D1H_FUNCS_ONLY=1 . ./d1h-common.sh; d1h_argv_runs "$@"', '_', *args).returncode == 0
        self.assertTrue(runs('/a/d1-set-run', '2', 'bash', '-c', 'x', '_', '/a/d1-set-run', '2'))
        self.assertTrue(runs('/a/d1-set-run', '2', '/a/d1-set-run', '2'))
        self.assertFalse(runs('/a/d1-set-run', '2', '/a/d1-set-run', '22'))
        self.assertFalse(runs('/a/d1-set-run', '2', '/b/d1-set-run', '2'))
        self.assertFalse(runs('/a/d1-set-run', '2', '2', '/a/d1-set-run'))
        self.assertFalse(runs('/a/d1-set-run', '2', '/a/d1-set-run'))
        self.assertFalse(runs('/a/d1-set-run', '2'))

    def lock_pair(self, extra):
        """Hold the slot lock in one process; a second one with a 1 s limit must fail, and succeed once the first ends."""
        env = {**self.env, **extra, 'D1H_LOCK_WAIT': '1'}
        self.envdir.mkdir(parents=True, exist_ok=True)
        e = {k: v for k, v in os.environ.items() if not k.startswith(('D1H_', 'D1R_', 'D1_'))}
        e.update(env)
        holder = subprocess.Popen([BASH, '-c', '. ./d1h-common.sh; d1h_lock "$D1H_ENV_DIR/2" && echo held && sleep 4'],
                                  cwd=HOSTING, stdout=subprocess.PIPE, text=True, env=e, start_new_session=True)
        def reap():
            try:
                os.killpg(holder.pid, 9)
            except OSError:
                pass
        self.addCleanup(reap)
        self.addCleanup(holder.stdout.close)
        self.assertEqual(holder.stdout.readline().strip(), 'held')
        second = subprocess.run([BASH, '-c', '. ./d1h-common.sh; d1h_lock "$D1H_ENV_DIR/2" && echo got'], cwd=HOSTING,
                                capture_output=True, text=True, env=e, timeout=30)
        self.assertNotEqual(second.returncode, 0, 'the lock is held')
        self.assertIn('could not lock', second.stderr)
        os.killpg(holder.pid, 9); holder.wait()   # the whole group: the sleep holds the flock's descriptor too
        again = subprocess.run([BASH, '-c', '. ./d1h-common.sh; d1h_lock "$D1H_ENV_DIR/2" && echo got'], cwd=HOSTING,
                               capture_output=True, text=True, env=e, timeout=30)
        self.assertEqual(again.stdout.strip(), 'got', again.stderr)

    @unittest.skipUnless(shutil.which('flock'), 'flock is not installed')
    def test_the_slot_lock_with_flock(self):
        self.lock_pair({})

    def test_the_slot_lock_without_flock_uses_a_mkdir_lock(self):
        self.lock_pair({'D1H_LOCK_MODE': 'mkdir'})   # includes taking over the lock of an owner that was killed

    def test_a_stale_pid_file_does_not_make_the_slot_busy(self):
        other = subprocess.Popen(['sleep', '120'])
        self.addCleanup(other.wait, timeout=10)
        self.addCleanup(other.kill)
        self.envdir.mkdir(parents=True, exist_ok=True)
        self.pidfile.write_text(f'{other.pid} {proc_start(other.pid)}\n', encoding='utf-8')
        r = self.slot('start')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue(alive(other.pid))


FULL_GAME = ('[launch]\nD1_AH_SCRIPTS=0\n[server]\nD1_AH_SCRIPTS=1\nD1_AH_SCRIPTS_SIDECAR=${NODE} sidecar.mjs\n'
             'D1_AH_PUBLIC_HOST=1\nD1_AH_WORLDS=${FIXTURES}/worlds\n')


@needs_linux
class SystemdStartWait(unittest.TestCase):
    """d1-slot start under systemd, with a stand-in systemctl that answers `show` from a file."""

    def start(self, show, wait):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            (root / 'show').write_text(show, encoding='utf-8')
            fake = root / 'systemctl'
            fake.write_text('#!/bin/bash\ncase $1 in show) cat "$(dirname "$0")/show";; is-active) exit 3;; esac\n',
                            encoding='utf-8')
            os.chmod(fake, 0o755)
            (root / 'hosting.env').write_text('', encoding='utf-8')
            os.chmod(root / 'hosting.env', 0o600)
            return sh('./d1-slot', 'start', env={
                'PATH': f'{t}:{os.environ["PATH"]}', 'D1R_SLOT': '2', 'D1R_TESTER': 'talice', 'D1R_SESSION': 'orbit',
                'D1R_LAB_ADDR': '127.77.2.2', 'D1R_LOOP_ADDR': '127.77.2.1', 'D1R_STORE_DIR': f'{t}/store/talice',
                'D1R_LOG_DIR': f'{t}/logs/talice/s1', 'D1H_STORE_ROOT': f'{t}/store', 'D1H_LOG_ROOT': f'{t}/logs',
                'D1H_ENV_DIR': f'{t}/set-env', 'D1H_ENV_FILE': f'{t}/hosting.env', 'D1H_SUPERVISOR': 'systemd',
                'D1H_TEST': '1', 'D1H_READY_PORT': reserved_port(self), 'D1H_START_WAIT': str(wait)})

    def test_only_a_failed_or_inactive_unit_without_a_queued_job_has_ended(self):
        for show in ('ActiveState=failed\n', 'ActiveState=inactive\nJob=\n'):
            with self.subTest(show):
                r = self.start(show, 60)
                self.assertEqual(r.returncode, 1, r.stderr)
                self.assertIn('ended before it answered', r.stderr)
        for show in ('ActiveState=activating\n', 'ActiveState=inactive\nJob=812\n', 'ActiveState=active\n', ''):
            with self.subTest(show):
                self.assertEqual(self.start(show, 2).returncode, 0)


@needs_bash
@needs_python3
class SetRunDryRun(unittest.TestCase):
    """d1-set-run --dry-run on a fake release: the store rule per session, from the rendered environment."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.t = Path(self._tmp.name) / 'a root'   # a blank in the root on purpose
        t = self.t
        repo = t / 'current' / 'repo'
        (repo / 'ps4' / 'fixtures' / '56578' / 'scripts').mkdir(parents=True)
        (repo / 'ps4' / 'fixtures' / '56578' / 'scripts' / 'activities.txt').write_text('12 act_x\n168 act_x\n', encoding='utf-8')
        (repo / 'ps4' / 'scripts' / '56578' / 'act_x').mkdir(parents=True)
        (repo / 'ps4' / 'profiles').mkdir(parents=True)
        (repo / 'ps4' / 'profiles' / 'full-game.env').write_text(FULL_GAME, encoding='utf-8')
        (repo / 'tools' / 'script-host' / 'src').mkdir(parents=True)
        (repo / 'tools' / 'script-host' / 'src' / 'sidecar.mjs').write_text('', encoding='utf-8')
        (t / 'node').write_text('', encoding='utf-8')
        (t / 'tiger' / 'packages' / 'bullshcript' / 'dist').mkdir(parents=True)
        (t / 'bundles').mkdir()
        (t / 'flags').mkdir()
        (t / 'set-env').mkdir()
        self.store = t / 'store' / 'talice'
        self.store.mkdir(parents=True)

    def completed(self, yes=True):
        chars = {'0xd100000000000101': {'completions': {'164': 1} if yes else {}}}
        (self.store / 'account-1.json').write_text(json.dumps({'characters': chars}), encoding='utf-8')

    def run_set(self, session, activity='', flags=(), tester='talice', settings_text='', tier=None, refused=False):
        t = self.t
        logs = t / 'logs' / tester / 's1'
        shutil.rmtree(logs, ignore_errors=True)
        for f in t.joinpath('flags').iterdir():
            f.unlink()
        for f in flags:
            (t / 'flags' / f).write_text('', encoding='utf-8')
        (t / 'set-env' / '1.env').write_text(
            ''.join(f'{k}={v!r}\n' for k, v in {
                'D1R_SLOT': '1', 'D1R_TESTER': tester, 'D1R_SESSION': session, 'D1R_LAB_ADDR': '127.77.1.2',
                'D1R_LOOP_ADDR': '127.77.1.1', 'D1R_STORE_DIR': self.store.as_posix(), 'D1R_LOG_DIR': logs.as_posix(),
                'D1R_ACTIVITY': activity, 'D1R_ACCOUNT': '', 'D1R_NPID': '', 'D1R_START': '',
                **({'D1R_TIER': tier} if tier else {})}.items()), encoding='utf-8')
        settings = t / 'settings.env'
        settings.write_text(settings_text, encoding='utf-8')
        os.chmod(settings, 0o600)
        env = {'D1H_ENV_FILE': settings.as_posix(), 'D1H_ENV_DIR': (t / 'set-env').as_posix(), 'D1H_CURRENT': (t / 'current').as_posix(),
               'D1H_RUN_ROOT': (t / 'run').as_posix(), 'D1H_FLAGS_DIR': (t / 'flags').as_posix(),
               'D1H_NODE': (t / 'node').as_posix(), 'D1H_TIGER': (t / 'tiger').as_posix(),
               'D1H_BUNDLES': (t / 'bundles').as_posix(), 'D1H_PRIVATE': (t / 'private').as_posix(),
               'D1H_CACHE_ROOT': (t / 'cache').as_posix(), 'D1_STORE': 'leak-from-your-shell'}
        r = sh('./d1-set-run', '1', '--dry-run', env=env)
        if refused:
            self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
            self.assertNotIn('would start', r.stdout)
            return r.stderr, (logs / 'set.log').read_text(encoding='utf-8')
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn('nothing started', r.stdout)
        text = (logs / 'server-environment.txt').read_text(encoding='utf-8')
        return dict(l.split('=', 1) for l in text.splitlines()), (logs / 'set.log').read_text(encoding='utf-8'), r.stdout

    def test_together_imports_each_players_guardian_unless_fresh(self):
        env, _, _ = self.run_set('together')
        self.assertEqual(env['D1_MP_ONE_PLAYER'], '0')   # or everyone would share one account
        self.assertTrue(env['D1_STORE_IMPORT'].endswith('1.players.tsv'), env['D1_STORE_IMPORT'])
        env, _, _ = self.run_set('together', flags=['together-fresh.on'])
        self.assertEqual(env['D1_STORE_IMPORT'], '')   # Our servers' own Guardians: no copy of the Test server's

    def test_chat_is_in_the_shared_sets_only_behind_its_flag(self):
        for session in ('together', 'test-together'):
            env, _, out = self.run_set(session, tester=session, tier='tester')
            self.assertNotIn('D1_CHAT', env)
            self.assertNotIn('--seat-bind', out)
            env, _, out = self.run_set(session, tester=session, tier='tester', flags=['chat.on'])
            self.assertEqual((env['D1_CHAT'], env['D1_CHAT_BIND']), ('1', '127.77.1.1:31318'))
            self.assertIn('--seat-bind 127.77.1.1:31317 --mod-forward 127.77.1.1:31318 --seat-secret-file ', out)
            self.assertEqual(env['D1_CHAT_SEAT_BIND'], '127.77.1.1:31319')
            self.assertTrue(env['D1_CHAT_SECRET_FILE'].endswith('1.seat'), env['D1_CHAT_SECRET_FILE'])
        for session, on in (('test-together', True), ('together', False)):
            env, _, out = self.run_set(session, tester=session, tier='tester', flags=['chat-test.on'])
            self.assertEqual(('D1_CHAT' in env, '--seat-bind' in out), (on, on), session)
        env, _, out = self.run_set('orbit', flags=['chat.on'])
        self.assertNotIn('D1_CHAT', env)
        self.assertNotIn('--seat-bind', out)

    def test_test_together_is_the_shared_set_with_testers_own_guardians_and_no_item_manager(self):
        ours, _, _ = self.run_set('together')
        flags = ['together-fresh.on', 'items.on', 'store-lab.on']
        env, log, out = self.run_set('test-together', tester='test-together', tier='tester', flags=flags)
        self.assertEqual(env['D1_MP_ONE_PLAYER'], '0')
        self.assertEqual(env['D1_STORE_DIR'], self.store.as_posix())   # the relay's own folder for this set
        self.assertTrue(env['D1_STORE_IMPORT'].endswith('1.players.tsv'), env['D1_STORE_IMPORT'])   # not about together-fresh
        self.assertEqual((env['D1_CREATE_IF_NEW'], env['D1_CHARACTER_SELECT']), ('1', '1'))
        self.assertIn('test-together: the shared set', log)
        self.assertNotIn('item-manager:', out)
        # together-new.on is Our servers' flag: test-together has it either way, and is otherwise the same server set
        new, _, _ = self.run_set('together', flags=['together-new.on'])
        same = lambda e: {k: v.replace('test-together', 'talice') for k, v in e.items() if '/logs/' not in v}
        self.assertEqual(same(env), same(new))
        self.assertNotIn('D1_CREATE_IF_NEW', ours)   # and together without its flag is as before
        for tier in ('public', None):
            with self.subTest(tier=tier):
                err, _ = self.run_set('test-together', tester='test-together', tier=tier, refused=True)
                self.assertIn('may not start', err)

    def test_mission1_with_the_store_flag_gets_the_full_store(self):
        env, log, out = self.run_set('mission1', flags=['store-lab.on'])
        self.assertEqual(env['D1_STORE'], '1')
        self.assertEqual(env['D1_CREATE_IF_NEW'], '1')
        self.assertEqual(env['D1_STORE_PLAYER'], 'talice')
        self.assertEqual(env['D1_MP_ONE_PLAYER'], '1')   # their save whatever name their game reports
        self.assertIn('store: on dir=', log)
        self.assertIn('would start:', out)
        self.assertNotIn('leak-from-your-shell', (self.t / 'logs' / 'talice' / 's1' / 'server-environment.txt').read_text(encoding='utf-8'))

    def test_a_public_set_logs_its_tier_and_never_takes_an_activity_or_a_pick(self):
        _, log, _ = self.run_set('orbit', tier='public')
        self.assertIn('tier=public', log)
        _, log, _ = self.run_set('orbit')
        self.assertIn('tier=tester', log)
        self.run_set('mission1', activity='168', tier='tester')   # a tester pick is unchanged
        for what, kw in {'activity on orbit': dict(session='orbit', activity='168'),
                         'pick on mission1': dict(session='mission1', activity='168'),
                         'mission1': dict(session='mission1'), 'tower': dict(session='tower')}.items():
            with self.subTest(what):
                err, log = self.run_set(tier='public', refused=True, flags=['pick-orbit.on', 'new-guardian-orbit.on'], **kw)
                self.assertIn('may not start', err)
                self.assertIn('refused: tier public', log)

    def test_mission1_without_the_flag_has_no_store(self):
        env, _, _ = self.run_set('mission1')
        self.assertNotIn('D1_STORE', env)

    def test_orbit_keeps_a_saved_guardian_only_with_its_flag_and_a_completed_prologue(self):
        self.completed(True)
        env, log, _ = self.run_set('orbit', flags=['store-lab.on', 'store-saved-orbit.on'])
        self.assertEqual(env['D1_STORE'], '1')
        self.assertNotIn('D1_CREATE_IF_NEW', env, 'a saved Guardian in orbit is never created there')
        self.assertIn('store: saved Guardian in orbit', log)
        env, log, _ = self.run_set('orbit', flags=['store-lab.on'])
        self.assertNotIn('D1_STORE', env)
        self.assertNotIn('store: saved', log)
        self.completed(False)
        env, _, _ = self.run_set('orbit', flags=['store-lab.on', 'store-saved-orbit.on'])
        self.assertNotIn('D1_STORE', env, 'the prologue is not completed')

    def test_tower_follows_the_same_rule(self):
        self.completed(True)
        env, _, _ = self.run_set('tower', flags=['store-lab.on'])
        self.assertNotIn('D1_STORE', env)
        env, _, _ = self.run_set('tower', flags=['store-lab.on', 'store-saved-tower.on'])
        self.assertEqual(env['D1_STORE'], '1')
        self.assertNotIn('D1_CREATE_IF_NEW', env)

    def test_a_picked_mission_runs_store_off_and_armed_from_sign_in(self):
        self.completed(True)
        env, log, _ = self.run_set('mission1', activity='168', flags=['store-lab.on'])
        self.assertEqual(env['D1_MP_ONE_PLAYER'], '1')   # no store here, but the pick's Guardian is prepared for one account
        self.assertEqual(env['D1_AH_ACTIVITY_REMAP'], '164:168')
        self.assertNotIn('D1_STORE', env)
        self.assertEqual(env['D1_LOOT_GRANT_AT_SIGNIN'], '0x827dbaf0')
        self.assertIn('store: off for pick 168', log)
        self.assertIn('armed from sign-in', log)
        env, log, _ = self.run_set('mission1', activity='168', flags=['store-lab.on', 'pick-arm.off'])
        self.assertNotIn('D1_LOOT_GRANT_AT_SIGNIN', env)
        env, log, _ = self.run_set('mission1', activity='168', flags=['store-lab.on', 'store-pick.on'])
        self.assertEqual(env['D1_STORE'], '1')
        self.assertIn('store current activity 164 queued', log)

    def test_mission_gear_flag_swaps_the_shared_guardians_fixtures(self):
        self.completed(True)
        ch = self.t / 'current' / 'repo' / 'ps4' / 'fixtures' / '56578' / 'characters'
        gear = ['D1_PROFILE_FILE', 'D1_LOOT_GRANT', 'D1_INVENTORY', 'D1_ROSTER_DIR', 'D1_LOOT_GRANT_ROSTER']
        off, _, _ = self.run_set('mission1', activity='168', flags=['store-lab.on'])
        plain, log, _ = self.run_set('mission1', activity='168', flags=['store-lab.on', 'mission-gear.on'])
        self.assertEqual({k: plain[k] for k in gear}, {k: off[k] for k in gear}, 'no fixtures in the release: unchanged')
        self.assertIn('no mission-gear fixtures', log)
        (ch / 'grants').mkdir(parents=True)
        (ch / 'grants' / 'profile-mission-gear-th.bin').write_bytes(b'')
        (ch / 'inventory-mission-gear').mkdir()
        (ch / 'roster-mission-gear').mkdir()
        env, log, _ = self.run_set('mission1', activity='168', flags=['store-lab.on'])
        self.assertEqual({k: env[k] for k in gear}, {k: off[k] for k in gear}, 'flag off: byte-identical environment')
        env, log, _ = self.run_set('mission1', activity='168', flags=['store-lab.on', 'mission-gear.on'])
        self.assertTrue(env['D1_PROFILE_FILE'].endswith('/characters/grants/profile-mission-gear-th.bin'))
        self.assertIn('khvostov-3598.bin|', env['D1_LOOT_GRANT'])
        self.assertTrue(env['D1_LOOT_GRANT'].endswith('/profile-mission-gear-th.bin'))
        self.assertTrue(env['D1_INVENTORY'].endswith('/inventory-mission-gear'))
        self.assertTrue(env['D1_ROSTER_DIR'].endswith('/roster-mission-gear'))
        self.assertTrue(env['D1_LOOT_GRANT_ROSTER'].endswith('/roster-mission-gear'))
        self.assertEqual(env['D1_LOOT_GRANT_AT_SIGNIN'], '0x827dbaf0')
        self.assertIn('mission gear', log)
        # Plain mission 1, a pick of 164 and the other sessions never take it.
        for session, activity in (('mission1', ''), ('orbit', ''), ('tower', '')):
            on, _, _ = self.run_set(session, activity=activity, flags=['store-lab.on', 'mission-gear.on'])
            base, _, _ = self.run_set(session, activity=activity, flags=['store-lab.on'])
            self.assertEqual(on, base, session)
        env, _, _ = self.run_set('mission1', activity='168', flags=['store-lab.on', 'mission-gear.on', 'pick-arm.off'])
        self.assertNotIn('D1_LOOT_GRANT_AT_SIGNIN', env)
        self.assertFalse(env['D1_PROFILE_FILE'].endswith('mission-gear-th.bin'))

    def test_a_saved_guardians_pick_starts_in_orbit(self):
        flags = ['store-lab.on', 'store-saved-orbit.on', 'pick-orbit.on']
        self.completed(True)
        env, log, _ = self.run_set('mission1', activity='168', flags=flags)
        self.assertIn('this set starts in orbit', log)
        self.assertIn('orbit: script overlay', log)
        self.assertEqual((env['D1_STORE'], env.get('D1_AH_ACTIVITY_REMAP', '')), ('1', ''))
        self.assertNotIn('starts in orbit', self.run_set('mission1', activity='12', flags=flags)[1])   # a raid: not on the map
        self.completed(False)   # a new Guardian: A Guardian Rises first
        self.assertNotIn('starts in orbit', self.run_set('mission1', activity='168', flags=flags)[1])

    def test_a_tower_set_starts_in_orbit_with_the_saved_guardian(self):
        flags = ['store-lab.on', 'store-saved-orbit.on', 'pick-orbit.on', 'new-guardian-orbit.on']
        self.completed(True)
        env, log, _ = self.run_set('tower', flags=flags)
        self.assertIn('tower: this set starts in orbit', log)
        self.assertIn('orbit: script overlay', log)
        self.assertEqual(env['D1_STORE'], '1')
        self.completed(False)   # a new Guardian: A Guardian Rises first
        self.assertIn('plays A Guardian Rises first', self.run_set('tower', flags=flags)[1])

    def test_an_orbit_set_can_make_a_new_guardian(self):
        saved = ['store-lab.on', 'store-saved-orbit.on', 'pick-orbit.on']
        new = ('D1_CREATE_IF_NEW', 'D1_CREATED_FIXTURES', 'D1_AH_SCRIPTS_SKIP', 'D1_AH_SENSOR_AUTHORITY_ACTIVITIES',
               'D1_AH_SENSOR_AUTHORITY', 'D1_AH_MISSION_STEPS', 'D1_LOOT_GRANT', 'D1_LOOT_GRANT_ROSTER')
        self.completed(True)
        mission1, log, _ = self.run_set('mission1', flags=saved)
        self.assertNotIn('starts in orbit', log)
        env, log, out = self.run_set('orbit', flags=saved)
        cines = env['D1_AH_MISSION_STEPS']
        self.assertIn('/cine-reveal-steps.txt', cines)
        self.assertEqual([k for k in new if env.get(k)], ['D1_AH_SENSOR_AUTHORITY_ACTIVITIES', 'D1_AH_SENSOR_AUTHORITY',
                                                         'D1_AH_MISSION_STEPS'], 'off: orbit\'s own')
        self.assertNotIn('d1-postgame-watch', out)
        for session in ('orbit', 'mission1'):   # a finished Guardian's plain mission1 set is an orbit set too
            env, log, out = self.run_set(session, flags=saved + ['new-guardian-orbit.on'])
            self.assertEqual([k for k in new if not env.get(k)], [], session)
            self.assertEqual((env['D1_CREATE_IF_NEW'], env['D1_AH_SCRIPTS_SKIP']), ('1', '164'))
            for k in ('D1_LOOT_GRANT', 'D1_LOOT_GRANT_ROSTER', 'D1_AH_SENSOR_AUTHORITY'):
                self.assertEqual(env[k], mission1[k], k)
            self.assertEqual(env['D1_AH_MISSION_STEPS'], mission1['D1_AH_MISSION_STEPS'])
            self.assertEqual(mission1['D1_AH_MISSION_STEPS'].split(';')[1:], cines.split(';'),
                             'the Tower arrival after the mission runs in a new Guardian\'s first session too')
            self.assertTrue(env['D1_INVENTORY'].endswith('/characters/inventory'), 'the saved Guardian keeps orbit\'s own')
            self.assertIn('orbit: script overlay', log)
            self.assertIn('d1-postgame-watch', out)
        self.completed(False)   # a new player: plain mission1, and their orbit set plays A Guardian Rises first, as mission1
        first, log, _ = self.run_set('mission1', flags=saved + ['new-guardian-orbit.on'])
        self.assertNotIn('starts in orbit', log)
        env, log, _ = self.run_set('orbit', flags=saved + ['new-guardian-orbit.on'])
        self.assertIn('so this set plays A Guardian Rises first (mission1)', log)
        self.assertEqual((env.get('D1_STORE'), env.get('D1_CREATE_IF_NEW')), ('1', '1'), 'creation, not the shared Guardian')
        self.assertEqual(env['D1_AH_MISSION_STEPS'], first['D1_AH_MISSION_STEPS'])
        self.assertNotIn('D1_STORE', self.run_set('orbit', flags=saved)[0], 'without new-guardian-orbit.on: as before')

    def test_a_pick_is_held_until_the_prologue_is_completed(self):
        self.completed(False)
        env, log, _ = self.run_set('mission1', activity='168', flags=['store-lab.on'])
        self.assertNotIn('D1_AH_ACTIVITY_REMAP', env)
        self.assertIn('playing A Guardian Rises (plain mission1)', log)
        self.assertTrue((self.t / 'logs' / 'talice' / 's1' / 'no-reuse').exists())


    ITEM_ENV = ['D1_ITEMS_HOSTED', 'D1_STORE_DIR', 'D1_STORE_CONTROL', 'D1_PROFILE_PUSH_FILE', 'D1_ITEM_MANAGER_DATA',
                'D1_ITEM_MANAGER_BIND', 'D1_ITEM_MANAGER_PORT', 'D1_ORACLE', 'D1_EBOOT', 'D1_RESPONDER_ALIVE_FILE',
                'D1_ITEM_MANAGER_NO_FETCH', 'D1_FIXTURES']

    def item_line(self, out):
        lines = [l for l in out.splitlines() if l.startswith('would start: item-manager: ')]
        return lines[0].split(': ', 2)[2] if lines else None

    def test_without_the_items_flag_there_is_no_item_manager_anywhere(self):
        _, log, out = self.run_set('mission1', flags=['store-lab.on'])
        self.assertNotIn('item-manager', out)
        self.assertNotIn('item manager', log)
        self.assertNotIn('items-port', log)

    def test_the_items_flag_gives_a_store_set_one_confined_item_manager(self):
        env, log, out = self.run_set('mission1', flags=['store-lab.on', 'items.on'])
        line = self.item_line(out)
        self.assertIsNotNone(line, out)
        words = shlex.split(line)
        self.assertEqual(words[:2], ['env', '-i'])
        given = dict(w.split('=', 1) for w in words[2:] if '=' in w and not w.startswith('/'))
        self.assertEqual(sorted(k for k in given if k.startswith('D1_')), sorted(self.ITEM_ENV))
        self.assertEqual(sorted(k for k in given if not k.startswith('D1_')), ['HOME', 'PATH'])
        self.assertEqual(given['D1_ITEMS_HOSTED'], '1')
        self.assertEqual(given['D1_ITEM_MANAGER_NO_FETCH'], '1')
        self.assertEqual(given['D1_STORE_DIR'], self.store.as_posix())
        # the same two files the set's responder is given
        self.assertEqual(given['D1_STORE_CONTROL'], env['D1_STORE_CONTROL'])
        self.assertEqual(given['D1_PROFILE_PUSH_FILE'], env['D1_PROFILE_PUSH_FILE'])
        self.assertEqual(given['D1_ORACLE'], env['D1_ORACLE'])
        self.assertEqual(given['D1_EBOOT'], env['D1_EBOOT'])
        self.assertEqual(given['D1_FIXTURES'], env['D1_FIXTURES'])
        self.assertEqual(given['HOME'], (self.t / 'run' / 'slot1').as_posix())
        # the set's own loopback address, the default port, and a data folder of this tester alone
        self.assertEqual(given['D1_ITEM_MANAGER_BIND'], '127.77.1.1')
        self.assertEqual(given['D1_ITEM_MANAGER_PORT'], '8777')
        self.assertEqual(given['D1_ITEM_MANAGER_DATA'], (self.t / 'cache' / 'item-manager' / 'talice').as_posix())
        self.assertTrue(given['D1_RESPONDER_ALIVE_FILE'].startswith((self.t / 'run' / 'slot1').as_posix()))
        self.assertEqual(words[-4:], ['python3', '-I', '-B', (self.t / 'current' / 'repo' / 'tools' / 'item_manager' / 'item_manager.py').as_posix()])
        self.assertFalse((self.t / 'cache' / 'item-manager' / 'talice').exists(), 'a dry run creates no data folder')

    @unittest.skipIf(os.name == 'nt', 'Git Bash copies instead of linking')
    def test_the_item_manager_reads_the_shared_talent_grids(self):
        text = (HOSTING / 'd1-set-run').read_text(encoding='utf-8')
        start = text.index('  if [[ -d $D1H_PRIVATE/staging/content-cache ]]; then\n')
        block = text[start:text.index('\n  fi\n', start) + 6]
        shared, data = self.t / 'private' / 'staging' / 'content-cache', self.t / 'items'
        shared.mkdir(parents=True)
        (shared / 'a.bin').write_bytes(b'1')
        cache = data / 'staging' / 'content-cache'
        for left in ('nothing', 'the copy', 'an old link'):     # 'the copy': a second session of the same player
            (data / 'staging').mkdir(parents=True, exist_ok=True)
            if left == 'an old link':
                shutil.rmtree(cache)
                cache.symlink_to(shared)
            subprocess.run([BASH, '-euc', f'D1H_PRIVATE="{self.t}/private"; ITEMS_DATA="{data}"; log() {{ echo "$*"; }}\n' + block], check=True)
            self.assertEqual((cache / 'a.bin').read_bytes(), b'1', left)
            # the item manager refuses to start on a link that leads out of its data folder (data_tree_problem)
            self.assertFalse(cache.is_symlink(), left)

    def test_the_item_names_folder_is_given_only_when_both_files_are_there(self):
        given = lambda out: dict(w.split('=', 1) for w in shlex.split(self.item_line(out)) if w.startswith('D1_'))
        names = self.t / 'private' / 'item-names'
        names.mkdir(parents=True)
        (names / 'd1-manifest-base.json.gz').write_bytes(b'x')
        _, log, out = self.run_set('mission1', flags=['store-lab.on', 'items.on'])
        self.assertNotIn('D1_DIM_MANIFEST_DIR', given(out))
        self.assertIn('item manager: no item names', log)
        (names / 'd1-manifest-strings-en.json.gz').write_bytes(b'x')
        _, log, out = self.run_set('mission1', flags=['store-lab.on', 'items.on'])
        self.assertEqual(given(out)['D1_DIM_MANIFEST_DIR'], names.as_posix())
        self.assertNotIn('no item names', log)

    def test_the_item_manager_follows_the_port_setting_and_each_tester_gets_its_own_folder(self):
        (self.t / 'store' / 'tbob').mkdir()
        store = self.store
        self.store = self.t / 'store' / 'tbob'
        _, _, out = self.run_set('mission1', flags=['store-lab.on', 'items.on'], tester='tbob', settings_text='D1H_ITEMS_PORT=9123\n')
        self.store = store
        given = dict(w.split('=', 1) for w in shlex.split(self.item_line(out)) if w.startswith('D1_'))
        self.assertEqual(given['D1_ITEM_MANAGER_PORT'], '9123')
        self.assertTrue(given['D1_ITEM_MANAGER_DATA'].endswith('/cache/item-manager/tbob'))

    def test_a_set_without_a_store_gets_no_item_manager(self):
        self.completed(True)
        _, log, out = self.run_set('mission1', flags=['items.on'])           # no store-lab.on: no store
        self.assertIsNone(self.item_line(out))
        self.assertIn('item manager: not started (this set has no store)', log)
        _, _, out = self.run_set('mission1', activity='168', flags=['store-lab.on', 'items.on'])   # a pick runs store-off
        self.assertIsNone(self.item_line(out))

    def test_a_bad_port_setting_starts_no_item_manager_and_says_why(self):
        _, log, out = self.run_set('mission1', flags=['store-lab.on', 'items.on'], settings_text='D1H_ITEMS_PORT=abc\n')
        self.assertIsNone(self.item_line(out))
        self.assertIn('item manager: not started (D1H_ITEMS_PORT is not a port number)', log)


if __name__ == '__main__':
    unittest.main()
