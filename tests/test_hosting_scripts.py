# SPDX-License-Identifier: GPL-2.0-or-later
"""ps4/hosting offline: the shell side. Nothing is started and nothing is written outside a temporary folder.

- Every shell script parses (`bash -n`) and has LF endings (a CRLF script fails on Linux).
- d1-slot's dry run checks every input the relay hands it and starts nothing: a bad slot, tester, session, address,
  store or log folder, activity or account is refused.
- `up --dry-run` says what it would do and creates nothing.
- install-systemd renders the unit files; with the hosted server's layout they equal what runs there.
- The relay flags the unit and `up` use exist in the relay's README; the launcher's own words match the README.
- No private strings in ps4/hosting.
Tests that need bash skip with a printed reason when bash is missing or cannot see the checkout's paths.
"""
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[1]
HOSTING = REPO / 'ps4' / 'hosting'
SHELL = ['d1-slot', 'd1-set-run', 'd1-release', 'd1-retention', 'd1-tower-areas', 'd1-canary', 'install-systemd',
         'd1h-common.sh', 'up', 'move', 'setup-machine']
PYTHON = ['d1-render-env', 'd1-activity-env', 'd1-orbit-env', 'd1-pick-gate', 'd1-geared-profile', 'd1h_overlay.py',
          'd1-store-unlock-sync', 'd1-keys-pull', 'd1-recycle-idle', 'd1-guardians-sync', 'd1-guardians-copy', 'd1-world',
          'd1-friends-sync', 'd1-status-push', 'd1-bug-link', 'd1_sessions.py']


def find_bash():
    exe = shutil.which('bash')
    if not exe:
        return None, 'bash is not installed'
    try:
        r = subprocess.run([exe, '-c', 'echo "$D1H_PROBE"'], capture_output=True, text=True, timeout=60,
                           env={**os.environ, 'D1H_PROBE': 'yes'}, cwd=HOSTING)
    except OSError as e:
        return None, f'bash does not run ({e})'
    if r.stdout.strip() != 'yes':
        return None, 'this bash does not pass the environment through (WSL launcher?)'
    return exe, ''


BASH, WHY = find_bash()
needs_bash = unittest.skipUnless(BASH, f'bash unavailable: {WHY}')
_SETTINGS = tempfile.TemporaryDirectory()
EMPTY_SETTINGS = Path(_SETTINGS.name, 'hosting.env').as_posix()   # a trusted (own, mode 0600) settings file
Path(EMPTY_SETTINGS).write_text('', encoding='utf-8')
os.chmod(EMPTY_SETTINGS, 0o600)


def sh(*args, env=None, cwd=HOSTING):
    e = {k: v for k, v in os.environ.items() if not k.startswith(('D1H_', 'D1R_', 'D1_'))}
    e.update(env or {})
    return subprocess.run([BASH, *args], capture_output=True, text=True, env=e, cwd=cwd, timeout=120)


class DeployStagesFirst(unittest.TestCase):
    """The deploy job asks d1-release to stage, by the name d1-release reads: with another name it publishes at once,
    before the canary (seen on the hosted server, 21 Dec)."""

    def test_the_deploy_job_and_d1_release_use_the_same_names(self):
        deploy = (HOSTING / 'deploy' / 'd1-autodeploy').read_text(encoding='utf-8')
        release = (HOSTING / 'd1-release').read_text(encoding='utf-8')
        calls = re.findall(r'^((?:\w+=\S* )*)/srv/d1/slots/d1-release\b', deploy, re.M)
        self.assertEqual(len(calls), 1)
        self.assertIn('D1H_RELEASE_STAGE=1', calls[0].split())
        for word in calls[0].split():
            self.assertIn('${' + word.split('=')[0] + ':-', release)

    def test_going_live_rebuilds_the_tower_tables(self):
        """They are made from the release's fixtures: the hosted server served ten days old ones (seen 23 Dec)."""
        for script in ('deploy/d1-autodeploy', 'd1-release'):
            text = (HOSTING / script).read_text(encoding='utf-8')
            after = re.split(r'(?m)^.*mv -T \S+\.new"? \S+.*$', text)[-1].splitlines()[1]
            self.assertRegex(after, r'^\s*(D1H_SRC=\$SRC )?\S+/d1-tower-areas"? ', script)

    @needs_bash
    def test_a_release_that_is_not_promoted_is_removed(self):
        deploy = (HOSTING / 'deploy' / 'd1-autodeploy').read_text(encoding='utf-8')
        line = re.search(r"^\[\[ -e \$NEW \]\] \|\| trap .* EXIT$", deploy, re.M).group(0)
        for live, there_before, kept in (('aaa', False, False), ('bbb', False, True), ('aaa', True, True)):
            with self.subTest(live=live, there_before=there_before), tempfile.TemporaryDirectory(dir=HOSTING) as d:
                new = Path(d) / 'bbb'
                if there_before:
                    new.mkdir()
                script = f'live_rev() {{ echo {live}; }}\nH7=bbb; NEW=./bbb\n{line}\nmkdir -p "$NEW"; exit 0\n'
                subprocess.run([BASH, '-c', script], cwd=d, check=True, timeout=60)
                self.assertEqual(new.is_dir(), kept)


@needs_bash
@unittest.skipIf(os.name == 'nt', 'd1-release is a Linux script')
class ReleaseCopy(unittest.TestCase):
    def test_the_patrols_runner_starts_from_the_release_copy(self):
        """The activity host starts it beside the release's own fixtures (script_bridge.rs `Patrols::find`)."""
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'bin').mkdir()
            for b in ('d1-responder', 'd1-activity-host', 'shadnet-server', 'd1-oracle'):
                (d / 'bin' / b).write_text('', encoding='utf-8')
            env = {'D1H_ENV_FILE': EMPTY_SETTINGS, 'D1H_ROOT': str(d / 'root'), 'D1H_SRC': str(REPO), 'D1H_TARGET_DIR': str(d / 'bin'),
                   'D1H_RELEASE_REV': 'test', 'D1H_RELEASE_STAGE': '1', 'D1H_RELEASE_NEEDS_EBOOT': '0'}
            tiger = os.environ.get('D1_TIGER_DIR', '')
            built = bool(shutil.which('node')) and os.path.isfile(os.path.join(tiger, 'node_modules', 'typescript', 'bin', 'tsc'))
            if built:
                env.update(D1H_TIGER=tiger, D1H_NODE=shutil.which('node'))
            r = sh('./d1-release', env=env)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            engine = d / 'root' / 'releases' / 'test' / 'repo' / 'tools' / 'script-host' / 'third_party' / 'tiger'
            if built:  # the copy's own changes are in what runs, and nothing points back at the checkout
                js = engine / 'packages' / 'bullshcript' / 'dist' / 'host' / 'build' / 'instance_building.js'
                self.assertIn('Project Tiger', js.read_text(encoding='utf-8'))
                self.assertFalse((engine / 'node_modules').exists())
            repo = d / 'root' / 'releases' / 'test' / 'repo'
            fixtures = repo / 'ps4' / 'fixtures' / '56578'
            self.assertTrue((fixtures / 'worlds').is_dir() and (fixtures / 'scripts' / 'patrol-activities.txt').is_file())
            runner = repo / 'lab' / 'script-runner' / 'sidecar.py'
            r = subprocess.run([sys.executable, str(runner)], input='{"type":"no such message"}\n', capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stderr)


@needs_bash
class DeployScriptsSync(unittest.TestCase):
    """The deploy job's script sync, run on its own with the server's folders replaced by temporary ones."""

    def test_nothing_is_installed_without_the_flag_and_the_deploy_job_never_replaces_itself(self):
        deploy = (HOSTING / 'deploy' / 'd1-autodeploy').read_text(encoding='utf-8')
        block = deploy[deploy.index('HS=$NEW/repo/ps4/hosting\n'):deploy.index('ln -sfn $NEW /srv/d1/current.new &&')]
        for real, temp in (('SL=/srv/d1/slots; SD=/etc/systemd/system; SB=/usr/local/sbin', 'SL=slots; SD=units; SB=sbin'),
                           ('flag=/etc/d1-autodeploy.scripts-sync', 'flag=flag')):
            self.assertEqual(block.count(real), 1)
            block = block.replace(real, temp)
        python = shlex.quote(Path(sys.executable).as_posix())
        head = (f'python3() {{ {python} "$@"; }}\nfeed() {{ echo "$*"; }}\nsystemctl() {{ echo "systemctl $*"; }}\n'
                'NEW=new; H7=abc1234; can=can\n')
        sources = {'d1-set-run': '#!/bin/bash\n:\n', 'd1-render-env': '#!/usr/bin/env python3\n',
                   'activities.allow': '164\n', 'sessions/base.env': '', 'systemd/d1-retention.timer': '[Timer]\n',
                   'deploy/d1-autodeploy': '#!/bin/bash\n:\n'}
        for flag in (False, True):
            with self.subTest(flag=flag), tempfile.TemporaryDirectory() as t:
                root = Path(t)
                for name, text in sources.items():
                    p = root / 'new' / 'repo' / 'ps4' / 'hosting' / name
                    p.parent.mkdir(parents=True, exist_ok=True)
                    p.write_bytes(text.encode())
                for d in ('slots', 'units', 'sbin'):
                    (root / d).mkdir()
                if flag:
                    (root / 'flag').write_bytes(b'')
                r = subprocess.run([BASH, '-c', head + block], cwd=t, capture_output=True, text=True, timeout=60)
                self.assertEqual(r.returncode, 0, r.stderr)
                installed = sorted(p.relative_to(root).as_posix() for d in ('slots', 'units', 'sbin')
                                   for p in (root / d).iterdir())
                if flag:
                    self.assertEqual(installed, ['slots/activities.allow', 'slots/d1-render-env', 'slots/d1-set-run',
                                                 'units/d1-retention.timer'], r.stdout + r.stderr)
                    self.assertIn('result=scripts_synced', r.stdout)
                    self.assertIn('systemctl daemon-reload', r.stdout)
                else:
                    self.assertEqual(installed, [])
                    self.assertIn('result=scripts_drift', r.stdout)


class Syntax(unittest.TestCase):
    def test_files_use_lf_endings_and_carry_a_licence_line(self):
        for name in SHELL + PYTHON + ['activities.allow', 'Containerfile', 'compose.yaml', 'hosting.env.example'] + \
                [str(p.relative_to(HOSTING)) for p in (HOSTING / 'sessions').glob('*.env')] + \
                [str(p.relative_to(HOSTING)).replace('\\', '/') for p in (HOSTING / 'systemd').rglob('*') if p.is_file()]:
            with self.subTest(name):
                data = (HOSTING / name).read_bytes()
                self.assertNotIn(b'\r', data)
                self.assertIn(b'SPDX-License-Identifier: GPL-2.0-or-later', data[:400])

    def test_python_scripts_parse(self):
        import ast
        for name in PYTHON:
            with self.subTest(name):
                ast.parse((HOSTING / name).read_text(encoding='utf-8'))

    @needs_bash
    def test_shell_scripts_pass_bash_n(self):
        for name in SHELL:
            with self.subTest(name):
                r = sh('-n', name)
                self.assertEqual(r.returncode, 0, r.stderr)


@needs_bash
class SlotDryRun(unittest.TestCase):
    GOOD = {'D1R_SLOT': '3', 'D1R_TESTER': 'talice', 'D1R_SESSION': 'orbit', 'D1R_LAB_ADDR': '127.77.3.2',
            'D1R_LOOP_ADDR': '127.77.3.1', 'D1R_STORE_DIR': '/nowhere/store/talice', 'D1R_LOG_DIR': '/nowhere/logs/talice/s1',
            'D1H_STORE_ROOT': '/nowhere/store', 'D1H_LOG_ROOT': '/nowhere/logs', 'D1H_ENV_DIR': '/nowhere/set-env',
            'D1H_ENV_FILE': EMPTY_SETTINGS, 'D1H_SUPERVISOR': 'process'}

    def start(self, **change):
        env = {**self.GOOD, **change}
        env = {k: v for k, v in env.items() if v is not None}
        return sh('./d1-slot', 'start', '--dry-run', env=env)

    def test_a_good_request_is_accepted_and_starts_nothing(self):
        r = self.start()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('dry run: would start slot 3 tester=talice session=orbit', r.stdout)
        self.assertIn('nothing written or started', r.stdout)

    def test_every_session_is_offered_and_others_are_not(self):
        for s in ('orbit', 'mission1', 'tower'):
            with self.subTest(s):
                self.assertEqual(self.start(D1R_SESSION=s).returncode, 0)
        for s in ('base', 'nosuch', 'Orbit', '', 'a/b'):
            with self.subTest(s):
                r = self.start(D1R_SESSION=s)
                self.assertEqual(r.returncode, 2, r.stdout)

    def test_the_shared_set_is_offered_under_its_own_store(self):
        r = self.start(D1R_SESSION='together', D1R_TESTER='together', D1R_STORE_DIR='/nowhere/store/together',
                       D1R_LOG_DIR='/nowhere/logs/together/s1')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('session=together', r.stdout)

    def test_where_there_are_dev_keys_only_they_get_a_set_of_their_own(self):
        shared = dict(D1R_SESSION='together', D1R_TESTER='together', D1R_STORE_DIR='/nowhere/store/together', D1R_LOG_DIR='/nowhere/logs/together/s1')
        for dev, ask, code in (('tlab*', {}, 3), ('tlab*', dict(D1R_SESSION='mission1'), 3), ('tal*', {}, 0), ('tlab*', shared, 0)):
            with self.subTest(dev=dev, **ask):
                r = self.start(D1H_DEV_TESTERS=dev, **ask)
                self.assertEqual(r.returncode, code, r.stdout + r.stderr)
                self.assertEqual('would start' in r.stdout, code == 0)
        for gone in ('test-together', 'modded'):
            self.assertEqual(self.start(D1R_SESSION=gone).returncode, 2, gone)

    def test_bad_inputs_are_refused(self):
        bad = {
            'slot 0': dict(D1R_SLOT='0'), 'slot above the maximum': dict(D1R_SLOT='33'), 'slot not a number': dict(D1R_SLOT='x'),
            'slot missing': dict(D1R_SLOT=None), 'tester upper case': dict(D1R_TESTER='Talice'),
            'tester with a slash': dict(D1R_TESTER='a/b'), 'tester empty': dict(D1R_TESTER=''),
            'tester too long': dict(D1R_TESTER='t' * 33),
            'lab address of another slot': dict(D1R_LAB_ADDR='127.77.4.2'), 'loop address wrong': dict(D1R_LOOP_ADDR='127.0.0.1'),
            'store folder of another tester': dict(D1R_STORE_DIR='/nowhere/store/tbob'),
            'store folder outside the root': dict(D1R_STORE_DIR='/elsewhere/talice'),
            'log folder outside the root': dict(D1R_LOG_DIR='/elsewhere/talice/s1'),
            'log folder of another tester': dict(D1R_LOG_DIR='/nowhere/logs/tbob/s1'),
            'log folder too deep': dict(D1R_LOG_DIR='/nowhere/logs/talice/s1/x'),
            'activity on orbit': dict(D1R_ACTIVITY='168'),
            'activity not a number': dict(D1R_SESSION='mission1', D1R_ACTIVITY='x1'),
            'activity not offered': dict(D1R_SESSION='mission1', D1R_ACTIVITY='99999'),
            'account without a name': dict(D1R_ACCOUNT='a0123456789ab', D1R_STORE_DIR='/nowhere/store/a0123456789ab'),
            'account malformed': dict(D1R_ACCOUNT='A0123456789AB', D1R_NPID='abc', D1R_STORE_DIR='/nowhere/store/A0123456789AB'),
            'start without an account': dict(D1R_START='fresh'),
            'account store folder missing': dict(D1R_ACCOUNT='a0123456789ab', D1R_NPID='abc'),
        }
        for what, change in bad.items():
            with self.subTest(what):
                r = self.start(**change)
                self.assertEqual(r.returncode, 2, f'{what}: {r.stdout}{r.stderr}')
                self.assertIn('d1-slot:', r.stderr)
                self.assertNotIn('would start', r.stdout)

    def test_an_offered_activity_and_an_account_are_accepted(self):
        self.assertEqual(self.start(D1R_SESSION='mission1', D1R_ACTIVITY='168').returncode, 0)
        r = self.start(D1R_ACCOUNT='a0123456789ab', D1R_NPID='Guardian-1', D1R_START='geared',
                       D1R_STORE_DIR='/nowhere/store/a0123456789ab')
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_a_public_tier_gets_together_only(self):
        self.assertEqual(self.start(D1R_TIER='tester', D1R_SESSION='mission1').returncode, 0)
        r = self.start(D1R_TIER='public', D1R_SESSION='together', D1R_TESTER='together',
                       D1R_STORE_DIR='/nowhere/store/together', D1R_LOG_DIR='/nowhere/logs/together/s1')
        self.assertEqual(r.returncode, 0, r.stderr)
        for what, change in {'orbit': {}, 'mission1': dict(D1R_SESSION='mission1'), 'tower': dict(D1R_SESSION='tower'),
                             'activity': dict(D1R_ACTIVITY='168')}.items():
            with self.subTest(what):
                r = self.start(D1R_TIER='public', **change)
                self.assertEqual(r.returncode, 3, r.stdout + r.stderr)
                self.assertIn('not available on Our servers', r.stderr)
        self.assertEqual(self.start(D1R_TIER='vip').returncode, 2)

    def test_usage_errors(self):
        self.assertEqual(sh('./d1-slot', env=self.GOOD).returncode, 2)
        self.assertEqual(sh('./d1-slot', 'restart', env=self.GOOD).returncode, 2)
        r = sh('./d1-slot', 'stop', '--dry-run', env=self.GOOD)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('would stop slot 3', r.stdout)
        self.assertEqual(sh('./d1-slot', 'start', '--dry-run', env={**self.GOOD, 'D1H_SUPERVISOR': 'nonsense'}).returncode, 2)

    def test_the_activity_list_matches_what_the_relay_reads(self):
        entries = [l.split('#')[0].split() for l in (HOSTING / 'activities.allow').read_text(encoding='utf-8').splitlines()]
        idx = [e[0] for e in entries if e]
        self.assertTrue(all(re.fullmatch(r'[0-9]{1,5}', i) for i in idx), 'a first field that is not a decimal index')
        self.assertEqual(len(idx), len(set(idx)), 'a duplicate index')
        # The relay refuses an index that is not listed ("activity not offered"), so every pick of the launcher must be.
        rows = (REPO / 'tools' / 'launcher' / 'activities.tsv').read_text(encoding='utf-8').splitlines()
        offered = [r.split('\t')[0] for r in rows if r[:1].isdigit()]
        self.assertGreater(len(offered), 60)
        self.assertEqual([i for i in offered if i not in idx], [], 'offered by the launcher, refused by the server')


@needs_bash
class UpDryRun(unittest.TestCase):
    def test_up_dry_run_writes_nothing(self):
        with tempfile.TemporaryDirectory() as t:
            home = Path(t).as_posix() + '/home'
            r = sh('./up', '--dry-run', '--home', home)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn('dry run', r.stdout)
            self.assertFalse(os.path.exists(home), 'a dry run must create nothing')
            self.assertNotIn('d1t_', r.stdout + r.stderr, 'the key is never printed')

    def test_up_names_a_missing_executable_as_a_blocker(self):
        # Seen in a real run: without the executable every set ended with "activity host exited before listening".
        with tempfile.TemporaryDirectory() as t:
            r = sh('./up', '--dry-run', '--home', Path(t).as_posix() + '/home')
            self.assertRegex(r.stdout + r.stderr, r'MISSING: D1_EBOOT is not set or not readable')
            self.assertIn('no session would start', r.stdout + r.stderr)

    def test_up_refuses_bad_options(self):
        self.assertEqual(sh('./up', '--dry-run', '--tester', 'Bad Name').returncode, 2)
        self.assertEqual(sh('./up', '--dry-run', '--max-sets', '0').returncode, 2)
        self.assertEqual(sh('./up', '--dry-run', '--listen', 'nowhere').returncode, 2)
        self.assertEqual(sh('./up', '--nonsense').returncode, 2)


class UnlockSync(unittest.TestCase):
    """d1-store-unlock-sync: a saved account's unlock flags follow the session's list through the store's control file."""

    def run_sync(self, flags, target, extra=None):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        root = Path(t.name)
        store = root / 'store' / 'player1'
        store.mkdir(parents=True)
        if flags is not None:
            (store / 'account-0000000000000001.json').write_text(json.dumps({'account': {'unlock_flags': flags}}),
                                                                  encoding='utf-8')
        for name, text in (extra or {}).items():
            (store / name).write_text(text, encoding='utf-8')
        control = root / 'store-control.txt'
        env = {k: v for k, v in os.environ.items() if not k.startswith('D1H_')}
        r = subprocess.run([sys.executable, str(HOSTING / 'd1-store-unlock-sync'), str(store), str(control), target],
                           capture_output=True, text=True, env=env, timeout=60)
        return r, control, root

    def test_equal_flags_write_nothing(self):
        r, control, root = self.run_sync([3, 1, 2], '1,2,3')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('flags already match', r.stdout)
        self.assertFalse(control.exists())
        self.assertFalse((root / 'store' / '.sync-backups').exists())

    def test_no_account_file_writes_nothing(self):
        r, control, _ = self.run_sync(None, '1,2')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse(control.exists())

    @unittest.skipUnless(shutil.which('tar'), 'tar is not installed')
    def test_a_difference_is_queued_once_with_a_backup_beside_the_store(self):
        r, control, root = self.run_sync([1, 9], '1,2,3')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(control.read_text(encoding='utf-8'), 'unlock -9 +2 +3\n')
        backups = list((root / 'store' / '.sync-backups').glob('player1-*.tgz'))
        self.assertEqual(len(backups), 1)
        self.assertIn('queued unlock -9 +2 +3', r.stdout)
        self.assertNotIn(str(root), r.stdout, 'the set log line names the backup file, not a path')

    def test_an_unreadable_account_is_left_alone(self):
        r, control, _ = self.run_sync(None, '1,2', extra={'account-0000000000000002.json': '{not json'})
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('left alone', r.stdout)
        self.assertFalse(control.exists())

    def test_only_the_owners_account_is_compared(self):
        # A store also holds the accounts of players who joined; the control line is taken by the owner's account alone.
        other = json.dumps({'account': {'unlock_flags': [7, 8]}})
        ids = json.dumps({'players': {'player1': {'account': '0x0000000000000001'}}})
        r, control, root = self.run_sync([1, 2, 3], '1,2,3', extra={'account-0000000000000009.json': other,
                                                                    'identities.json': ids})
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('flags already match', r.stdout)
        self.assertFalse(control.exists())
        self.assertFalse((root / 'store' / '.sync-backups').exists())

    def test_several_accounts_without_an_owner_entry_are_left_alone(self):
        other = json.dumps({'account': {'unlock_flags': [7, 8]}})
        r, control, _ = self.run_sync([1], '1,2', extra={'account-0000000000000009.json': other})
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('2 accounts and no owner entry', r.stdout)
        self.assertFalse(control.exists())

    @unittest.skipUnless(shutil.which('tar'), 'tar is not installed')
    def test_the_owners_difference_is_queued_even_beside_other_accounts(self):
        other = json.dumps({'account': {'unlock_flags': [1, 2, 3]}})
        ids = json.dumps({'players': {'player1': {'account': '0x0000000000000001'}}})
        r, control, _ = self.run_sync([1, 9], '1,2,3', extra={'account-0000000000000009.json': other,
                                                              'identities.json': ids})
        self.assertEqual(control.read_text(encoding='utf-8'), 'unlock -9 +2 +3\n')

    def test_wrong_arguments_are_a_usage_error(self):
        r = subprocess.run([sys.executable, str(HOSTING / 'd1-store-unlock-sync')], capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 2)


class Units(unittest.TestCase):
    @needs_bash
    def test_the_hosted_layout_renders_to_the_hosted_units(self):
        with tempfile.TemporaryDirectory() as t:
            out = Path(t).as_posix() + '/out'
            r = sh('./install-systemd', '--out', out, env={'D1H_ENV_FILE': EMPTY_SETTINGS, 'D1H_SLOTS_DIR': '/srv/d1/slots'})
            self.assertEqual(r.returncode, 0, r.stderr)
            if not Path(out).exists():
                self.skipTest('this bash writes to paths the test cannot see')
            sysd = Path(out) / 'etc' / 'systemd' / 'system'
            relay = (sysd / 'd1-relay.service').read_text(encoding='utf-8')
            self.assertNotRegex(relay, r'@[A-Z_]+@')
            self.assertIn('--launch-cmd "sudo /srv/d1/slots/d1-slot start" --stop-cmd "sudo /srv/d1/slots/d1-slot stop"', relay)
            self.assertIn('--keys /srv/d1-relay/keys.json', relay)
            self.assertIn('--store-root /srv/d1-relay/store --log-root /srv/d1-relay/logs', relay)
            self.assertIn('ReadWritePaths=/srv/d1-relay /run/d1set', relay)
            unit = (sysd / 'd1set@.service').read_text(encoding='utf-8')
            self.assertIn('ExecStart=/srv/d1/slots/d1-set-run %i', unit)
            self.assertIn('ReadWritePaths=/srv/d1/run /srv/d1/cache /srv/d1-relay/store /srv/d1-relay/logs', unit)
            tmpfiles = (Path(out) / 'etc' / 'tmpfiles.d' / 'd1set.conf').read_text(encoding='utf-8')
            self.assertIn('d /run/d1set 0755 root root -', tmpfiles)
            self.assertIn('d /srv/d1/cache/item-manager 0755 - - -', tmpfiles)   # no service user configured here
            sudo = (Path(out) / 'etc' / 'sudoers.d' / 'd1-relay').read_text(encoding='utf-8')
            self.assertIn('d1relay ALL=(root) NOPASSWD: /srv/d1/slots/d1-slot start, /srv/d1/slots/d1-slot stop', sudo)
            for f in sysd.rglob('*'):
                if f.is_file():
                    self.assertNotRegex(f.read_text(encoding='utf-8'), r'@[A-Z_]+@', f.name)

    @needs_bash
    def test_the_relay_unit_carries_items_port_only_with_the_items_flag(self):
        with tempfile.TemporaryDirectory() as t:
            flags = Path(t).as_posix() + '/flags'
            os.makedirs(flags)
            def relay_unit(port=None):
                out = tempfile.mkdtemp(dir=t).replace('\\', '/') + '/out'
                env = {'D1H_ENV_FILE': EMPTY_SETTINGS, 'D1H_SLOTS_DIR': '/srv/d1/slots', 'D1H_FLAGS_DIR': flags}
                if port:
                    env['D1H_ITEMS_PORT'] = port
                r = sh('./install-systemd', '--out', out, env=env)
                self.assertEqual(r.returncode, 0, r.stderr)
                p = Path(out) / 'etc' / 'systemd' / 'system' / 'd1-relay.service'
                if not p.exists():
                    self.skipTest('this bash writes to paths the test cannot see')
                return p.read_text(encoding='utf-8')
            self.assertNotIn('items', relay_unit(), 'flag off: the unit is the one that runs today')
            Path(flags, 'items.on').write_text('', encoding='utf-8')
            self.assertIn('--activities /srv/d1/slots/activities.allow --items-port 8777\n', relay_unit())
            self.assertIn('--items-port 9123\n', relay_unit('9123'))

    def test_up_turns_the_items_flag_on_and_gives_the_relay_the_port(self):
        up = (HOSTING / 'up').read_text(encoding='utf-8')
        self.assertIn('touch "$flags/items.on"', up)
        self.assertIn('[[ -e $flags/items.on ]] && items_args=(--items-port "$items_port")', up)
        self.assertIn('"D1H_ITEMS_PORT=$items_port"', up)

    def test_relay_flags_exist_in_the_relay_readme(self):
        readme = (REPO / 'ps4' / 'd1-server' / 'crates' / 'd1-relay' / 'README.md').read_text(encoding='utf-8')
        used = (HOSTING / 'up').read_text(encoding='utf-8').split('exec "$TARGET/d1-relay"', 1)[1]
        used += (HOSTING / 'systemd' / 'd1-relay.service.in').read_text(encoding='utf-8')
        flags = set(re.findall(r'(?<![\w-])(--[a-z][a-z-]+)', used))
        self.assertIn('--launch-cmd', flags)
        for flag in sorted(flags):
            self.assertIn(flag, readme, f'{flag} is not a flag of d1-relay server')

    def test_launcher_words_in_the_readme_exist_in_the_launcher(self):
        text = (HOSTING / 'README.md').read_text(encoding='utf-8')
        launcher = (REPO / 'tools' / 'launcher' / 'Start-D1Session.ps1').read_text(encoding='utf-8')
        for word in ('D1_LAUNCHER_RELAY_URL', 'D1_RELAY_URL', 'D1_SERVERS'):
            self.assertIn(word, text)
            self.assertIn(word, launcher)
        self.assertIn('Not yet', text)
        self.assertIn('tester-key.txt', text)


class Hygiene(unittest.TestCase):
    """The same checks as .github/scripts/check_pr.py, over every file in ps4/hosting, plus this area's own words."""

    # Generic shapes only: this file must not itself hold anything private. The three words the area must not use are
    # assembled from halves, so the test does not contain them either.
    WORDS = [a + b for a, b in (('home', 'lab'), ('tail', 'scale'), ('fun', 'nel'))]
    # A tester id as the website makes them (a "t", then eight lowercase letters and digits with a digit among them);
    # ids the repository's own fixtures use may be listed here.
    TESTER_ID = re.compile(r'\bt(?=[a-z]*\d)[a-z0-9]{8}\b')
    ALLOWED_IDS = set()
    DATED = re.compile(r'\b[0-3]?\d (?:jan|feb|mar|apr|may|jun|jul|aug|sep|oct|nov|dec)[a-z]* 20\d\d\b|\b[0-3]?\d (?:jan|feb|mar|apr|may|jun|jul|aug|sep|oct|nov|dec)\b', re.I)
    ADDRESS = re.compile(r'(?<![\w.])(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})(?![\w.])')

    def files(self):
        return [p for p in HOSTING.rglob('*') if p.is_file() and '__pycache__' not in p.parts]

    def test_no_private_strings(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location('check_pr', REPO / '.github' / 'scripts' / 'check_pr.py')
        check_pr = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(check_pr)
        self.assertGreater(len(self.files()), 25)
        found = []
        for p in self.files():
            text = p.read_text(encoding='utf-8')
            rel = p.relative_to(HOSTING).as_posix()
            for w in self.WORDS:
                if w in text.lower():
                    found.append(f'{rel}: a word this area must not use')
            for m in self.TESTER_ID.finditer(text):
                if m.group(0) not in self.ALLOWED_IDS:
                    found.append(f'{rel}: a tester id shape {m.group(0)!r}')
            m = self.DATED.search(text)
            if m:
                found.append(f'{rel}: a dated comment {m.group(0)!r}')
            for pat, what in check_pr.SECRETS:
                if pat.search(text):
                    found.append(f'{rel}: {what}')
            for pat in (check_pr.PERSONAL, check_pr.LAB_PATH):
                m = pat.search(text)
                if m:
                    found.append(f'{rel}: {m.group(0)!r}')
            for m in self.ADDRESS.finditer(text):
                a = m.group(0)
                if not (a.startswith(('127.', '10.77.0.', '192.0.2.')) or a == '0.0.0.0'):
                    found.append(f'{rel}: address {a}')
            if re.search(r'https?://(?!127\.0\.0\.1|localhost|\$name|sh\.rustup\.rs|github\.com/Blam|api\.github\.com/repos/\$REPO/|d1reimagined\.com/api/internal/tester-keys)', text):
                found.append(f'{rel}: a URL')
        self.assertEqual(found, [])


if __name__ == '__main__':
    unittest.main()


class KeysPull(unittest.TestCase):
    def test_a_keyless_players_tier_reaches_the_relay(self):
        """Without its tier the relay would read a public key as a tester's."""
        with tempfile.TemporaryDirectory() as d:
            feed, out, token = Path(d, 'feed.json'), Path(d, 'keys.json'), Path(d, 'token')
            token.write_text('x')
            feed.write_text(json.dumps({'keys': [{'key_sha256': 'a' * 64, 'tester': 'pub', 'tier': 'public'},
                                                 {'key_sha256': 'b' * 64, 'tester': 'tst'}]}))
            text = (HOSTING / 'd1-keys-pull').read_text(encoding='utf-8')
            for old, new in (('https://d1reimagined.com/api/internal/tester-keys', feed.as_uri()),
                             ('/srv/d1-relay/keys.json', out.as_posix()), ('/etc/d1-relay/keys-feed.token', token.as_posix())):
                self.assertIn(old, text)
                text = text.replace(old, new)
            script = Path(d, 'pull.py')
            script.write_text(text, encoding='utf-8')
            r = subprocess.run([sys.executable, '-I', str(script)], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stderr)
            keys = json.loads(out.read_text())['keys']
        self.assertEqual([k.get('tier') for k in keys], ['public', None])
