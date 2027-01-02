# SPDX-License-Identifier: GPL-2.0-or-later
"""ps4/hosting offline: the session templates, the renderer and the two overlays, with a fake root and no network.

- Every session template renders with the in-repo renderer into KEY=VALUE lines with no unexpanded ${...}.
- Every D1_* knob the templates and overlays set is read by the servers' code or documented (the same corpus as
  tests/test_full_game_profile.py); the knobs that are not are listed in UNREAD below, so a new mismatch fails and a
  fixed one has to be removed from the list.
- Every fixture a template names exists in the repository.
- The overlays (d1-activity-env, d1-orbit-env) and the pick gate run against a fake release folder.
These are offline results: nothing here starts a server.
"""
import importlib.machinery
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[1]
HOSTING = REPO / 'ps4' / 'hosting'
SESSIONS = HOSTING / 'sessions'
SESSION_NAMES = ('orbit', 'mission1', 'tower')
FX = REPO / 'ps4' / 'fixtures' / '56578'
LINE = re.compile(r'^(D1_[A-Z0-9_]+|D1R_AH_ARGS|D1R_POSTGAME)=(.*)$')


def load_script(name):
    """A script without a .py extension, as a module."""
    path = str(HOSTING / name)
    loader = importlib.machinery.SourceFileLoader(name.replace('-', '_'), path)
    spec = importlib.util.spec_from_loader(loader.name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def fwd(path):
    return path.replace('\\', '/')


def names_for(root):
    root = str(root)
    return {'RUN': root + '/run', 'STAGING': root + '/run/staging', 'LOGS': root + '/logs', 'STORE': root + '/store',
            'REPO': root + '/repo', 'FIXTURES': root + '/repo/ps4/fixtures/56578', 'BIN': root + '/bin',
            'PRIVATE': root + '/private'}


def render_cli(session, names, env=None):
    args = [sys.executable, '-I', str(HOSTING / 'd1-render-env'), session] + [f'{k}={v}' for k, v in names.items()]
    e = {k: v for k, v in os.environ.items() if not k.startswith('D1')}
    e.update(env or {})
    return subprocess.run(args, capture_output=True, text=True, env=e, timeout=60)


ITEM_KNOBS = ('D1_FIXTURES', 'D1_ORACLE_WORKDIR', 'D1_TALENT_NODE_TOOL', 'D1_PYTHON', 'D1_STAGING',
              'D1_ITEM_MANAGER_DATA', 'D1_ITEM_MANAGER_NO_FETCH')


class Render(unittest.TestCase):
    def test_the_three_sessions_exist(self):
        found = sorted(p.stem for p in SESSIONS.glob('*.env') if p.stem != 'base')
        self.assertEqual(found, sorted(SESSION_NAMES + ('together',)))  # it only offers the shared set, which renders as orbit

    def test_every_session_renders_to_key_value_lines(self):
        for session in SESSION_NAMES:
            with self.subTest(session=session):
                r = render_cli(session, names_for('/fake'))
                self.assertEqual(r.returncode, 0, r.stderr)
                lines = r.stdout.splitlines()
                self.assertGreater(len(lines), 40)
                for line in lines:
                    self.assertRegex(line, LINE, line)
                    self.assertNotIn('${', line)
                env = dict(l.split('=', 1) for l in lines)
                self.assertEqual(len(env), len(lines), 'a key is rendered twice')
                for k in ('D1_IP', 'D1_BAP_IP', 'D1_CLIENT_IP'):
                    self.assertEqual(env[k], '10.77.0.2')
                self.assertEqual(env['D1_ACTIVITY_HOST'], '1')
                self.assertEqual(env['D1_AH_PORT'], '4110')
                self.assertEqual(env['D1_LIVE_PERK_REBUILD'], '1')
                self.assertEqual(env['D1_ARMOR_ABILITY_OPTIONS'], '1')
                self.assertTrue(env['D1_UPLOAD_DIR'].startswith('/fake/logs/'))
                self.assertTrue(env['D1_AH_SENSOR_CACHE'].endswith('/cache/sensor-cache'))

    def test_an_orbit_set_has_every_activity_host_knob_the_full_game_switches_on(self):
        # d1-orbit-env brings D1_AH_SCRIPTS* itself; any other knob has to be in the templates too, or the servers go without.
        profile = (REPO / 'ps4' / 'profiles' / 'full-game.env').read_text(encoding='utf-8')
        on = set(re.findall(r'^(D1_AH_(?!SCRIPTS)[A-Z0-9_]+)=.', profile, re.M))
        r = render_cli('orbit', names_for('/srv/x'))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('D1_AH_RAID_CHECKPOINTS', on)
        self.assertEqual(sorted(on - set(re.findall(r'^([A-Z0-9_]+)=.', r.stdout, re.M))), [])

    def test_the_inputs_you_bring_are_forced_from_the_settings(self):
        env = {'D1H_EBOOT': '/mine/eboot.elf', 'D1H_MANIFEST': '/mine/manifest.bin', 'D1H_CACHE_ROOT': '/mine/cache'}
        out = dict(l.split('=', 1) for l in render_cli('orbit', names_for('/fake'), env).stdout.splitlines())
        self.assertEqual(out['D1_EBOOT'], '/mine/eboot.elf')
        self.assertEqual(out['D1_MANIFEST_FILE'], '/mine/manifest.bin')
        self.assertEqual(out['D1_AH_SENSOR_CACHE'], '/mine/cache/sensor-cache')

    def test_the_renderer_refuses_what_it_should(self):
        mod = load_script('d1-render-env')
        with tempfile.TemporaryDirectory() as t:
            tmp = Path(t)
            for name, body in {'unknown name': 'D1_X=${NOPE}\n', 'not a knob': 'PATH=/bin\n', 'no equals': 'D1_X\n',
                               'control character': 'D1_X=a\x01b\n', 'windows path': 'D1_X=a\\b\n'}.items():
                with self.subTest(name):
                    (tmp / 'base.env').write_text(body, encoding='utf-8')
                    (tmp / 'x.env').write_text('', encoding='utf-8')
                    old = mod.SESSIONS
                    mod.SESSIONS = str(tmp)
                    try:
                        with self.assertRaises(SystemExit):
                            mod.render('x', names_for('/fake'))
                    finally:
                        mod.SESSIONS = old
        with self.assertRaises(SystemExit):
            mod.render('Bad Name', names_for('/fake'))
        self.assertNotEqual(render_cli('orbit', {k: v for k, v in names_for('/fake').items() if k != 'BIN'}).returncode, 0)

    def test_every_variable_a_template_uses_is_a_name_the_set_runner_passes(self):
        allowed = {'RUN', 'STAGING', 'LOGS', 'STORE', 'REPO', 'FIXTURES', 'BIN', 'PRIVATE', 'CACHE'}
        passed = re.findall(r'\b([A-Z]+)="?\$', (HOSTING / 'd1-set-run').read_text(encoding='utf-8').split('d1-render-env', 1)[1].split('> "$RUN', 1)[0])
        self.assertEqual(set(passed), allowed, 'd1-set-run must pass exactly the names the templates may use')
        for f in SESSIONS.glob('*.env'):
            body = '\n'.join(l for l in f.read_text(encoding='utf-8').splitlines() if not l.lstrip().startswith('#'))
            self.assertLessEqual(set(re.findall(r'\$\{([A-Za-z]+)\}', body)), allowed, f.name)


class Templates(unittest.TestCase):
    def test_wrath_profile_includes_all_raid_activities(self):
        table = (FX / "scripts" / "activities.txt").read_text(encoding="utf-8")
        picks = {row[0] for line in table.splitlines()
                 if len(row := line.split()) >= 2 and row[1] == "raid_promise"}
        self.assertTrue(picks)
        profile = (REPO / "ps4/profiles/full-game.env").read_text(encoding="utf-8")
        rows = re.search(r"^D1_AH_SCRIPTS_ROWS_ACTIVITIES=(.+)$", profile, re.MULTILINE)
        self.assertIsNotNone(rows)
        for index in sorted(picks):
            with self.subTest(index=index):
                self.assertIn(index, rows.group(1).split(","))

    def test_fixtures_the_templates_name_exist(self):
        missing = []
        for f in sorted(SESSIONS.glob('*.env')):
            for n, line in enumerate(f.read_text(encoding='utf-8').splitlines(), 1):
                for rel in re.findall(r'\$\{FIXTURES\}/([A-Za-z0-9_./-]+)', line):
                    if not (FX / rel).exists():
                        missing.append(f'{f.name}:{n}: {rel}')
                for rel in re.findall(r'\$\{REPO\}/([A-Za-z0-9_./-]+)', line):
                    if not (REPO / rel).exists() and not rel.startswith('ps4/generated/'):
                        missing.append(f'{f.name}:{n}: {rel}')
        self.assertEqual(missing, [], 'fixtures named by a session template are not in the repository')

    # Knobs a template or overlay sets that no server code reads: a finding for the maintainers, never hidden. The
    # source of truth is the same as tests/test_full_game_profile.py's: the servers' Rust code for the responder and
    # activity host, the script sidecar's code for D1_SCRIPTS_*. Empty today (nothing is dead); keep the table exact:
    # the test fails for a new entry AND for a stale one.
    UNREAD = {}
    # Read by the hosting scripts themselves, not by a server.
    READ_BY_HOSTING = {'D1_ACTIVITY_HOST': 'd1-set-run'}

    def test_every_knob_is_read_by_the_code(self):
        def corpus(*globs):
            out = []
            for g in globs:
                for p in REPO.glob(g):
                    if p.is_file() and not any(part in ('target', 'node_modules') for part in p.parts):
                        out.append(p.read_text(encoding='utf-8', errors='replace'))
            return '\n'.join(out)
        code = corpus('ps4/d1-server/crates/**/*.rs', 'tools/script-host/**/*.mjs', 'tools/item_manager/*.py',
                      'tools/ps4_setup/d1paths.py')
        knobs = {}
        for f in SESSIONS.glob('*.env'):
            for line in f.read_text(encoding='utf-8').splitlines():
                m = LINE.match(line)
                if m and m.group(1).startswith('D1_'):
                    knobs.setdefault(m.group(1), f.name)
        for name in ('d1-activity-env', 'd1-orbit-env', 'd1-set-run'):
            for k in re.findall(r'\bD1_[A-Z0-9_]*[A-Z0-9]\b', (HOSTING / name).read_text(encoding='utf-8')):
                knobs.setdefault(k, name)
        # Same Unicode word boundaries as the per-knob searches, in a single pass.
        references = set(re.findall(r'\bD1_[A-Z0-9_]+\b', code))
        unread = {}
        for k, where in knobs.items():
            if k in references:
                continue
            if k in self.READ_BY_HOSTING:
                self.assertIn(k, (HOSTING / self.READ_BY_HOSTING[k]).read_text(encoding='utf-8'))
                continue
            unread[k] = where
        self.assertEqual(unread, self.UNREAD)
        self.assertGreater(len(knobs), 100)

    def test_the_item_tool_knobs_are_set_and_the_tools_are_in_the_release(self):
        base = {}
        for line in (SESSIONS / 'base.env').read_text(encoding='utf-8').splitlines():
            m = LINE.match(line)
            if m:
                base[m.group(1)] = m.group(2)
        self.assertEqual(
            {k: base.get(k) for k in ITEM_KNOBS},
            {'D1_FIXTURES': '${FIXTURES}', 'D1_ORACLE_WORKDIR': '${REPO}',
             'D1_TALENT_NODE_TOOL': '${REPO}/tools/item_manager/talent_node.py', 'D1_PYTHON': 'python3',
             'D1_STAGING': '${PRIVATE}/staging', 'D1_ITEM_MANAGER_DATA': '${CACHE}/item-manager',
             'D1_ITEM_MANAGER_NO_FETCH': '1'})
        for session in SESSION_NAMES:   # no session sets one of them differently
            for line in (SESSIONS / f'{session}.env').read_text(encoding='utf-8').splitlines():
                m = LINE.match(line)
                if m and m.group(1) in ITEM_KNOBS:
                    self.fail(f'{session}.env overrides {m.group(1)}')
        release = (HOSTING / 'd1-release').read_text(encoding='utf-8')
        # Every module of the folder is copied (the item manager imports its neighbours when it starts).
        self.assertIn('"$SRC"/tools/item_manager/*.py', release)
        for rel in ('tools/item_manager/index.html',
                    'tools/ps4_setup/d1paths.py', 'tools/ps4_setup/d1-talent-grid.py', 'tools/ps4_setup/d1-character-fixup.py',
                    'ps4/d1-server/crates/d1-responder/data/social/items.tsv'):
            self.assertTrue((REPO / rel).is_file(), rel)
            self.assertIn(rel, release)

    # Settings a template points at a place the servers write to (by name), and the ones that must be there.
    WRITABLE = re.compile(r'(UPLOAD_DIR|TRANSCRIPT_DIR|FOLLOW_FILE|PUSH_FILE|CONTROL_FILE|INSTANCES_FILE|SENSOR_CACHE|'
                          r'ITEM_MANAGER_DATA|STORE_DIR|LOG_DIR|_OUT|DUMP)')

    def test_every_writable_path_a_template_sets_is_under_the_units_read_write_paths(self):
        unit = (HOSTING / 'systemd' / 'd1set@.service.in').read_text(encoding='utf-8')
        rw = re.search(r'^ReadWritePaths=(.*)$', unit, re.M).group(1).split()
        self.assertEqual(rw, ['@RUN_ROOT@', '@CACHE_ROOT@', '@STORE_ROOT@', '@LOG_ROOT@'])
        # the fake roots the units' placeholders stand for; a slot's own folders are below them
        roots = {'@RUN_ROOT@': '/fake/run', '@CACHE_ROOT@': '/fake/cache', '@STORE_ROOT@': '/fake/store', '@LOG_ROOT@': '/fake/logs'}
        allowed = [roots[r] + '/' for r in rw]
        names = {**names_for('/fake'), 'RUN': '/fake/run/slot1', 'STAGING': '/fake/run/slot1/staging'}
        seen = set()
        for session in SESSION_NAMES:
            r = render_cli(session, names, {'D1H_CACHE_ROOT': '/fake/cache'})
            self.assertEqual(r.returncode, 0, r.stderr)
            for line in r.stdout.splitlines():
                k, v = line.split('=', 1)
                if self.WRITABLE.search(k) and v.startswith('/'):
                    seen.add(k)
                    self.assertTrue(any(v.startswith(a) for a in allowed), f'{session}: {k}={v} is outside {rw}')
        self.assertTrue({'D1_UPLOAD_DIR', 'D1_CHARACTER_TRANSCRIPT_DIR', 'D1_ITEM_MANAGER_DATA', 'D1_AH_SENSOR_CACHE',
                         'D1_ACTIVITY_FOLLOW_FILE'} <= seen, seen)
        # what is read-only stays out of the writable list: the staging folder is under the private inputs
        self.assertNotRegex('D1_STAGING', self.WRITABLE.pattern)

    def test_the_hosted_post_game_watcher_is_the_repos_own_tool(self):
        self.assertTrue((REPO / 'tools' / 'ps4_setup' / 'd1-postgame-watch.py').is_file())
        self.assertIn('tools/ps4_setup/d1-postgame-watch.py', (HOSTING / 'd1-set-run').read_text(encoding='utf-8'))
        self.assertIn('tools/ps4_setup/d1-postgame-watch.py', (HOSTING / 'd1-release').read_text(encoding='utf-8'))
        self.assertFalse((HOSTING / 'd1-postgame-watch').exists(), 'one implementation: the repo has the tool')


class FakeRelease(unittest.TestCase):
    """A release folder with just what the overlays read, and fake script inputs."""

    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        t = Path(cls._tmp.name)
        cls.cur, cls.rundir = t / 'cur', t / 'run'
        repo = cls.cur / 'repo'
        (repo / 'ps4' / 'fixtures' / '56578' / 'scripts').mkdir(parents=True)
        (repo / 'ps4' / 'profiles').mkdir(parents=True)
        (repo / 'tools' / 'script-host' / 'src').mkdir(parents=True)
        (repo / 'tools' / 'script-host' / 'src' / 'sidecar.mjs').write_text('', encoding='utf-8')
        (repo / 'ps4' / 'fixtures' / '56578' / 'scripts' / 'activities.txt').write_text(
            '# index world\n164 act_a\n180 act_b\n999 act_without_scripts\n', encoding='utf-8')
        (repo / 'ps4' / 'profiles' / 'full-game.env').write_text(
            '[launch]\nD1_AH_SCRIPTS=0\n[server]\nD1_AH_SCRIPTS=1\nD1_AH_SCRIPTS_SIDECAR=${NODE} sidecar.mjs\nD1_AH_PUBLIC_HOST=1\n'
            'D1_AH_WORLDS=${FIXTURES}/worlds\nD1_OTHER=1\n[sidecar]\nD1_AH_SCRIPTS_X=2\n', encoding='utf-8')
        for w in ('act_a', 'act_b'):
            (repo / 'ps4' / 'scripts' / '56578' / w).mkdir(parents=True)
        cls.rundir.mkdir()
        cls.node = t / 'node'; cls.node.write_text('', encoding='utf-8')
        cls.tiger = t / 'tiger'; (cls.tiger / 'packages' / 'bullshcript' / 'dist').mkdir(parents=True)
        cls.bundles = t / 'bundles'; cls.bundles.mkdir()
        cls.rendered = t / 'rendered.txt'
        cls.rendered.write_text('D1_UNLOCK_FLAGS=98,419\n', encoding='utf-8')
        cls.override = t / 'override'; (cls.override / 'act_a').mkdir(parents=True)

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def env(self, **extra):
        e = {k: v for k, v in os.environ.items() if not k.startswith('D1')}
        e.update(D1H_NODE=str(self.node), D1H_TIGER=str(self.tiger), D1H_BUNDLES=str(self.bundles),
                 D1H_PRIVATE=str(self.rundir / 'private'))
        e.update(extra)
        return e

    def overlay(self, name, *args, **env):
        r = subprocess.run([sys.executable, '-I', str(HOSTING / name), str(self.cur), str(self.rundir), *args],
                           capture_output=True, text=True, env=self.env(**env), timeout=60)
        return r, dict(l.split('=', 1) for l in r.stdout.splitlines())

    def test_activity_overlay(self):
        r, out = self.overlay('d1-activity-env', '180', str(self.rendered))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(out['D1_AH_ACTIVITY_REMAP'], '164:180')
        self.assertEqual(out['D1_UNLOCK_FLAGS'], '98,419,435,128')
        self.assertEqual(out['D1_AH_SCRIPTS'], '1')
        self.assertEqual(out['D1_AH_PUBLIC_HOST'], '1')
        self.assertNotIn('D1_OTHER', out, 'only the worlds, public and scripts lines are taken')
        self.assertNotIn('D1_AH_SCRIPTS_X', out, 'only the [server] section is read')
        self.assertTrue(fwd(out['D1_SCRIPTS_DIR']).endswith('/act_b'))
        self.assertEqual(out['D1_AH_MISSION_STEPS'], '')
        self.assertEqual(out['D1_AH_SCRIPTS_ASSIST'], '')
        self.assertTrue(out['D1_AH_SCRIPTS_SIDECAR'].startswith(str(self.node)))

    def test_the_releases_own_script_engine_goes_before_the_checkout(self):
        own = self.cur / 'repo' / 'tools' / 'script-host' / 'third_party' / 'tiger'
        for name, args in (('d1-activity-env', ['180']), ('d1-orbit-env', [])):
            _, out = self.overlay(name, *args, str(self.rendered))
            self.assertEqual(out['D1_TIGER_DIR'], str(self.tiger), name)
        (own / 'packages' / 'bullshcript' / 'dist').mkdir(parents=True)
        try:
            for name, args in (('d1-activity-env', ['180']), ('d1-orbit-env', [])):
                _, out = self.overlay(name, *args, str(self.rendered))
                self.assertEqual(out['D1_TIGER_DIR'], str(own), name)
        finally:
            shutil.rmtree(own)

    def test_the_overlays_keep_the_profiles_script_settings(self):
        # Our servers kept two old values of their own, which no lab run used any more.
        real = (REPO / 'ps4' / 'profiles' / 'full-game.env').read_text(encoding='utf-8')
        server = re.search(r'(?ms)^\[server\]$(.*?)^\[', real).group(1)
        want = {k: v for k, v in re.findall(r'(?m)^(D1_AH_SCRIPTS\w*)=(.*)$', server) if '/' not in v}  # not the file paths
        self.assertGreater(len(want), 20)
        profile = self.cur / 'repo' / 'ps4' / 'profiles' / 'full-game.env'
        before = profile.read_text(encoding='utf-8')
        profile.write_text(real, encoding='utf-8')
        try:
            for name, args in (('d1-activity-env', ['180']), ('d1-orbit-env', [])):
                r, out = self.overlay(name, *args, str(self.rendered))
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual({k: out.get(k) for k, v in want.items() if out.get(k) != v}, {}, name)
        finally:
            profile.write_text(before, encoding='utf-8')

    def test_activity_overlay_names_the_ambient_worlds_only_with_their_knob(self):
        profile = self.cur / 'repo' / 'ps4' / 'profiles' / 'full-game.env'
        ambient = self.cur / 'repo' / 'ps4' / 'scripts' / '56578' / 'ambient_x'
        before = profile.read_text(encoding='utf-8')
        ambient.mkdir()
        try:
            _, out = self.overlay('d1-activity-env', '180', str(self.rendered))
            self.assertNotIn('ambient_x', out['D1_SCRIPTS_DIR_FOR'])
            profile.write_text(before.replace('[server]\n', '[server]\nD1_AH_PUBLIC_AMBIENT=1\n'), encoding='utf-8')
            _, out = self.overlay('d1-activity-env', '180', str(self.rendered))
            dirs = dict(x.split('=', 1) for x in out['D1_SCRIPTS_DIR_FOR'].split(';'))
            self.assertEqual(sorted(dirs), ['act_b', 'ambient_x'])
            self.assertTrue(fwd(dirs['ambient_x']).endswith('/ambient_x'))
        finally:
            profile.write_text(before, encoding='utf-8')
            ambient.rmdir()

    def test_activity_overlay_refusals(self):
        r, _ = self.overlay('d1-activity-env', '12345', str(self.rendered))
        self.assertEqual(r.returncode, 2, 'an index outside the scripts table')
        r, _ = self.overlay('d1-activity-env', '999', str(self.rendered))
        self.assertEqual(r.returncode, 2, 'a world with no script folder')
        r, _ = self.overlay('d1-activity-env', 'x', str(self.rendered))
        self.assertEqual(r.returncode, 2)
        r, _ = self.overlay('d1-activity-env', '180', str(self.rendered), D1H_BUNDLES=str(self.rundir / 'none'))
        self.assertEqual(r.returncode, 4, 'a missing input you bring is exit 4 (D1H_SCRIPTS_OPTIONAL tolerates it)')

    def test_scripts_override_is_for_dev_keys_only(self):
        _, out = self.overlay('d1-activity-env', '164', str(self.rendered), D1H_SCRIPTS_OVERRIDE_DIR=str(self.override),
                              D1H_DEV_TESTERS='tdev*', D1R_TESTER='tother')
        self.assertTrue(fwd(out['D1_SCRIPTS_DIR']).endswith('/act_a') and 'override' not in out['D1_SCRIPTS_DIR'])
        _, out = self.overlay('d1-activity-env', '164', str(self.rendered), D1H_SCRIPTS_OVERRIDE_DIR=str(self.override),
                              D1H_DEV_TESTERS='tdev*', D1R_TESTER='tdev1')
        self.assertIn('override', out['D1_SCRIPTS_DIR'])
        (self.override / 'act_a' / '.testers').write_text('', encoding='utf-8')
        try:
            _, out = self.overlay('d1-activity-env', '164', str(self.rendered), D1H_SCRIPTS_OVERRIDE_DIR=str(self.override),
                                  D1R_TESTER='tother')
            self.assertIn('override', out['D1_SCRIPTS_DIR'], 'a .testers flag opens it to everyone')
        finally:
            (self.override / 'act_a' / '.testers').unlink()

    def test_orbit_overlay_takes_the_override_like_activity_sets(self):
        def dirs(**env):
            r, out = self.overlay('d1-orbit-env', str(self.rendered), D1H_SCRIPTS_OVERRIDE_DIR=str(self.override), **env)
            self.assertEqual(r.returncode, 0, r.stderr)
            return dict(x.split('=', 1) for x in out['D1_SCRIPTS_DIR_FOR'].split(';'))
        self.assertNotIn('override', dirs(D1H_DEV_TESTERS='tdev*', D1R_TESTER='together')['act_a'])
        self.assertIn('override', dirs(D1H_DEV_TESTERS='tdev*', D1R_TESTER='tdev1')['act_a'])
        (self.override / 'act_a' / '.testers').write_text('', encoding='utf-8')
        try:
            self.assertIn('override', dirs(D1R_TESTER='together')['act_a'], 'a .testers flag opens it to the shared set')
        finally:
            (self.override / 'act_a' / '.testers').unlink()

    def test_orbit_overlay(self):
        r, out = self.overlay('d1-orbit-env', str(self.rendered))
        self.assertEqual(r.returncode, 0, r.stderr)
        worlds = dict(w.split('=', 1) for w in out['D1_SCRIPTS_DIR_FOR'].split(';'))
        self.assertEqual(sorted(worlds), ['act_a', 'act_b'])
        self.assertEqual(out['D1_SCRIPTS_DIR'], '')
        self.assertEqual(out['D1_AH_ACTIVITY_REMAP'], '')
        filtered = Path(out['D1_AH_SCRIPTS_ACTIVITIES'])
        rows = [l.split()[:2] for l in filtered.read_text(encoding='utf-8').splitlines() if l and not l.startswith('#')]
        self.assertEqual(rows, [['164', 'act_a'], ['180', 'act_b']], 'rows whose world has no folder are cut')
        r, _ = self.overlay('d1-orbit-env', str(self.rendered), D1H_NODE=str(self.rundir / 'no-node'))
        self.assertEqual(r.returncode, 4)


class PickGate(unittest.TestCase):
    def gate(self, store):
        return subprocess.run([sys.executable, '-I', str(HOSTING / 'd1-pick-gate'), str(store)], capture_output=True, text=True)

    def test_gate(self):
        with tempfile.TemporaryDirectory() as t:
            store = Path(t)
            self.assertEqual(self.gate(store / 'absent').returncode, 1)
            self.assertEqual(self.gate(store).returncode, 1, 'no store yet')
            acc = store / 'account-a1.json'
            acc.write_text('not json', encoding='utf-8')
            self.assertEqual(self.gate(store).returncode, 1)
            acc.write_text(json.dumps({'characters': {'0xd100000000000101': {'completions': {}}}}), encoding='utf-8')
            self.assertEqual(self.gate(store).returncode, 1, 'prologue not completed')
            acc.write_text(json.dumps({'characters': {'0xd100000000000101': {'completions': {'164': 1}}}}), encoding='utf-8')
            r = self.gate(store)
            self.assertEqual((r.returncode, r.stdout.startswith('applied')), (0, True))
            two = {'0xd100000000000101': {'completions': {'164': 1}}, '0xd100000000000111': {'completions': {}}}
            acc.write_text(json.dumps({'characters': two, 'playing': '0xd100000000000111'}), encoding='utf-8')
            self.assertEqual(self.gate(store).returncode, 1, "the second Guardian's prologue counts when that one plays")
            acc.write_text(json.dumps({'characters': two}), encoding='utf-8')
            self.assertEqual(self.gate(store).returncode, 0)

    def test_a_reset_asked_for_and_not_applied_holds(self):
        with tempfile.TemporaryDirectory() as t:
            store = Path(t) / 'talice'
            store.mkdir()
            done = {'characters': {'0xd100000000000101': {'completions': {'164': 1}}}}
            (store / 'account-a1.json').write_text(json.dumps(done), encoding='utf-8')
            asked = Path(t) / '.reset' / 'talice' / 'talice'
            asked.parent.mkdir(parents=True)
            asked.write_text('100\n', encoding='utf-8')
            r = self.gate(store)
            self.assertEqual((r.returncode, r.stdout.strip()), (1, 'held: Guardian reset asked for'))
            (store / '.reset-applied-talice').write_text('100\n', encoding='utf-8')
            self.assertEqual(self.gate(store).returncode, 0, 'applied')


if __name__ == '__main__':
    unittest.main()
