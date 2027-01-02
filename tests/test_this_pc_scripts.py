#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Mission scripts on This PC (tools/ps4_setup/d1-this-pc-scripts.py): the hosted values, and off without breaking the start. Offline, made-up inputs."""
import contextlib
import importlib.util
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from test_macos_tools import find_bash

REPO = Path(__file__).resolve().parents[1]
HOSTING = REPO / 'ps4' / 'hosting'
TOOL = REPO / 'tools' / 'ps4_setup' / 'd1-this-pc-scripts.py'
PWSH = shutil.which('pwsh')
spec = importlib.util.spec_from_file_location('d1_this_pc_scripts', TOOL)
T = importlib.util.module_from_spec(spec)
spec.loader.exec_module(T)

# What the script bridge and its script host read.
SCRIPT_KNOB = re.compile(r'D1_AH_SCRIPTS\w*|D1_SCRIPTS_\w+|D1_AH_HARD_WIPE|D1_AH_OBJECTIVE_\w+|D1_AH_SENSOR_AUTHORITY\w*|D1_AH_MISSION_STEPS'
                         r'|D1_AH_STRIKE_PLAYLISTS|D1_AH_PLAYLIST_ACTIVITIES|D1_AH_PUBLIC_GROW|D1_AH_WORLDS\w*')


def lines(text):
    return {k: v for k, v in re.findall(r'(?m)^\??(D1_\w+)=(.*)$', text)}


class ThisPcScripts(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name) / 'my games'       # a blank in every path, as in many players' folders
        self.node = self.tmp / 'node'
        self.run_dir = self.tmp / 'run'
        (self.tmp / 'tiger' / 'packages' / 'bullshcript' / 'dist').mkdir(parents=True)
        (self.tmp / 'bundles').mkdir()
        self.run_dir.mkdir()
        self.node.write_text('', encoding='utf-8')
        self.got = {'tiger': str(self.tmp / 'tiger'), 'bundles': str(self.tmp / 'bundles')}

    def tool(self, prepare, *more):
        out, before = self.run_dir / 'mission-scripts.env', T.prepare
        T.prepare = prepare
        said = io.TextIOWrapper(io.BytesIO(), encoding='utf-8')
        try:
            with contextlib.redirect_stdout(said):
                code = T.main(['--node', str(self.node), '--run', str(self.run_dir), '--game', 'x', '--out', str(out), *more])
        finally:
            T.prepare = before
        said.seek(0)
        return code, said.read(), out

    def resolved(self, profile):
        out = self.tmp / 'profile'
        subprocess.run([sys.executable, '-I', str(REPO / 'macos' / 'd1-profile.py'), str(profile), str(out), f'REPO={REPO}', f"FIXTURES={REPO / 'ps4' / 'fixtures' / '56578'}",
                        f'PROFILES={REPO}/ps4/profiles', f'RUN={self.run_dir}', 'BIN=/b', 'STAGING=/s', 'ROOT=/x', 'TOOLS=/t', 'WORKSPACE=/w'], check=True, capture_output=True, timeout=60)
        return {**lines((out / 'server.env').read_text(encoding='utf-8')), **lines((out / 'sidecar.env').read_text(encoding='utf-8'))}

    def hosted(self):
        """An orbit set of a player who can make a new Guardian: base.env, orbit.env, the script overlay, new_guardian_env."""
        env = {k: v for k, v in os.environ.items() if not k.startswith('D1')}
        env.update(D1H_REPO=str(REPO), D1H_NODE=str(self.node), D1H_TIGER=self.got['tiger'], D1H_BUNDLES=self.got['bundles'])
        r = subprocess.run([sys.executable, '-X', 'utf8', '-I', str(HOSTING / 'd1-orbit-env'), str(REPO), str(self.run_dir), os.devnull],
                           capture_output=True, encoding='utf-8', env=env, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        read = lambda name: lines((HOSTING / 'sessions' / name).read_text(encoding='utf-8'))
        mission = {k: v for k, v in read('mission1.env').items() if k in ('D1_AH_MISSION_STEPS', 'D1_AH_SENSOR_AUTHORITY')}
        (skip, authority), = re.findall(r'D1_AH_SCRIPTS_SKIP=(\S+) D1_AH_SENSOR_AUTHORITY_ACTIVITIES=(\S+)', (HOSTING / 'd1-set-run').read_text(encoding='utf-8'))
        got = {**read('base.env'), **read('orbit.env'), **lines(r.stdout), **mission,
               'D1_AH_SCRIPTS_SKIP': skip, 'D1_AH_SENSOR_AUTHORITY_ACTIVITIES': authority}
        fixtures = str(REPO / 'ps4' / 'fixtures' / '56578')
        return {k: v.replace('${FIXTURES}', fixtures).replace('${RUN}', str(self.run_dir)) for k, v in got.items()}

    def test_this_pc_has_the_hosted_script_values(self):
        code, said, out = self.tool(lambda *_: self.got)
        self.assertEqual((code, said.strip()), (0, 'Mission scripts: on'))
        profile = self.run_dir / 'this-pc.env'
        profile.write_text(f"@include {REPO / 'tools' / 'launcher' / 'session-base.env'}\n{out.read_text(encoding='utf-8')}", encoding='utf-8')
        here, hosted = ({k: v.replace('\\', '/') for k, v in x.items()} for x in (self.resolved(profile), self.hosted()))
        self.assertEqual(here['D1_AH_SCRIPTS_SIDECAR'].replace('"', ''), hosted['D1_AH_SCRIPTS_SIDECAR'])    # quoted here: blanks in the path
        self.assertEqual(here['D1_AH_SCRIPTS_SIDECAR'].count('"'), 4)
        here['D1_AH_SCRIPTS_SIDECAR'] = hosted['D1_AH_SCRIPTS_SIDECAR']
        keys = {k for k in {*here, *hosted} if SCRIPT_KNOB.fullmatch(k) or k in ('D1_TIGER_DIR', 'D1_BUNDLES_DIR')}
        # Only This PC: the game's F10 page shows where the player's own mission is.
        self.assertTrue(here['D1_SCRIPTS_STATE'].endswith('/mission-state'), here['D1_SCRIPTS_STATE'])
        self.assertEqual(here['D1_SANDBOX'], '1')
        keys = set(keys) - {'D1_SCRIPTS_STATE', 'D1_SANDBOX'}
        self.assertGreater(len(keys), 60)
        self.assertEqual({k: (here.get(k, ''), hosted.get(k, '')) for k in sorted(keys) if here.get(k, '') != hosted.get(k, '')}, {}, '(This PC, hosted)')

    def test_a_picked_mission_starts_in_it_with_a_ready_made_guardian(self):
        code, said, out = self.tool(lambda *_: self.got, '--activity', '213')
        self.assertEqual((code, said.strip()), (0, 'Mission scripts: on'))
        profile = self.run_dir / 'this-pc.env'
        profile.write_text(f"@include {REPO / 'tools' / 'launcher' / 'session-base.env'}\n{out.read_text(encoding='utf-8')}", encoding='utf-8')
        here = self.resolved(profile)
        self.assertEqual(here['D1_AH_ACTIVITY_REMAP'], '164:213')
        self.assertEqual((here.get('D1_AH_SCRIPTS_SKIP', ''), here['D1_AH_MISSION_STEPS']), ('', ''))
        self.assertTrue(Path(here['D1_SCRIPTS_DIR']).is_dir())
        for key in ('D1_PROFILE_FILE', 'D1_INVENTORY', 'D1_ROSTER_DIR', 'D1_AH_WORLD_TABLE', 'D1_AH_SENSOR_CLIENTS'):
            self.assertTrue(Path(here[key]).exists(), key)
        self.assertEqual([here[k] for k in ('D1_STORE', 'D1_CHARACTER_SELECT', 'D1_GUARDIANS')], [''] * 3)      # the player's own are not touched
        # d1-full-game.ps1 refuses a profile with any other name in it, and the game does not start
        self.assertEqual([k for k in re.findall(r'(?m)^\??(\w+)=', out.read_text(encoding='utf-8')) if not k.startswith('D1_')], [])
        self.assertEqual(self.tool(lambda *_: self.got, '--activity', '99999')[0], 3)

    def test_the_patrols_content_is_read_beside_the_game_and_no_start_waits_for_it(self):
        real, content = subprocess.Popen, self.tmp / 'patrols'
        content.mkdir()
        for done, comes in ((None, True), ('some of the worlds\n', True), ('all of the worlds\n', False), ('0123abc ambient_cosmo\n438 squads\n', False), (OSError('no'), False)):
            reader, ran = mock.Mock(), []
            def popen(command, *a, **k):
                if 'worldexport.py' not in ' '.join(map(str, command)):
                    return real(command, *a, **k)
                if isinstance(done, OSError):
                    raise done
                ran.append((command, k))
                return reader
            if isinstance(done, str):
                (content / 'export.txt').write_text(done, encoding='utf-8')
            with mock.patch.object(T.subprocess, 'Popen', popen):
                rc, said, out = self.tool(lambda *_: self.got, '--oracle', 'o', '--eboot', 'e')
            self.assertEqual(rc, 0, said)      # without them the missions still play
            self.assertIn('Mission scripts: on', said)
            self.assertEqual(lines(out.read_text(encoding='utf-8'))['D1_AH_PUBLIC_PATROL_CONTENT'], str(content))
            self.assertEqual(T.PATROLS_COME in said, comes, done)
            self.assertEqual(reader.mock_calls, [], 'not waited for')
            for command, how in ran:
                self.assertEqual(command[4:], [str(REPO / 'lab' / 'script-runner' / 'tools' / 'worldexport.py'), *([] if os.name == 'nt' else ['--with', str(os.getppid())]),
                                               'o', 'e', str(content), ''])
                # none of the start's own pipes: who reads those would wait for the reader's end
                self.assertEqual((how['stdin'], how['stderr'], how['stdout'].name), (subprocess.DEVNULL, subprocess.STDOUT, str(self.run_dir / 'patrol-content.log')))
        self.assertIn(T.PATROLS_COME, (REPO / 'linux' / 'd1-linux.sh').read_text(encoding='utf-8'))
        worlds = re.search(r'local worlds=\((.*)\)', (REPO / 'linux' / 'd1-linux.sh').read_text(encoding='utf-8'))[1].split()
        listed = re.search(r'(?s)PATROLS = \((.*?)\)', (REPO / 'lab' / 'script-runner' / 'tools' / 'worldexport.py').read_text(encoding='utf-8'))[1]
        self.assertEqual(re.findall(r"'(\w+)'", listed), worlds)

    def test_a_failure_says_why_and_leaves_no_profile(self):
        def broken(*_):
            raise T.Off('Your copy of the game is incomplete.')
        (self.run_dir / 'mission-scripts.env').write_text('old', encoding='utf-8')
        for prepare, why in ((broken, 'Your copy of the game is incomplete.'), (lambda *_: {**self.got, 'bundles': str(self.tmp / 'none')}, 'missing')):
            code, said, out = self.tool(prepare)
            self.assertEqual(code, 3)
            self.assertRegex(said, r'^Mission scripts: off for this session\. .*' + re.escape(why))
            self.assertEqual(len(said.splitlines()), 1)
            self.assertFalse(out.exists())
        self.node.unlink()
        with self.assertRaisesRegex(T.Off, 'no Node program'):
            T.prepare(self.node, 'x', '')

    @unittest.skipIf(os.name == 'nt' or not find_bash(), 'needs bash and a script as a program')
    def test_the_linux_and_macos_runners_take_the_profile_or_stay_as_they_are(self):
        self.node.write_text(f"#!/bin/sh\necho '{json.dumps(self.got)}'\n", encoding='utf-8')
        self.node.chmod(0o755)
        code = f'. "{REPO}/linux/d1-folders.sh"; D1_SRC="{REPO}"; D1_DATA="{self.tmp}"; D1_GAME=x; mission_scripts /p/base.env "{self.run_dir}" "$1"'
        env = {k: v for k, v in os.environ.items() if not k.startswith('D1')}
        killed = 'python3() { return 137; }; '
        for before, node, want in (('', self.node, 0), ('', self.tmp / 'none', 1), (killed, self.node, 1)):
            r = subprocess.run([find_bash(), '-c', before + code, 'x', str(node)], capture_output=True, text=True, env=env, timeout=60)
            self.assertEqual(r.returncode, want, r.stdout + r.stderr)
            self.assertEqual(len(re.findall('(?m)^Mission scripts: off', r.stdout)), want, r.stdout)
        self.assertTrue((self.run_dir / 'this-pc.env').read_text(encoding='utf-8').startswith('@include /p/base.env\n'))
        for script in ('linux/d1-linux.sh', 'macos/d1-mac.sh'):
            text = (REPO / script).read_text(encoding='utf-8')
            self.assertRegex(text, r'"\$want" == orbit \|\| -n "\$activity" \]\]; then\n *if mission_scripts "\$profile" "\$out" "\$D1_SRC/bin/(linux|macos)/node/.*; then profile="\$out/this-pc.env"', script)
            self.assertIn('[[ "$want" != mission1 ]] || say "Mission scripts: off', text, script)

    @unittest.skipUnless(PWSH, 'pwsh is not installed')
    def test_the_windows_start_reads_the_quoted_command_as_the_host_does(self):
        _, _, out = self.tool(lambda *_: self.got)
        profile = self.run_dir / 'gen.env'
        profile.write_text(out.read_text(encoding='utf-8'), encoding='utf-8')
        env = {k: v for k, v in os.environ.items() if not k.startswith('D1_')}
        r = subprocess.run([PWSH, '-NoProfile', '-File', str(REPO / 'tools' / 'ps4_setup' / 'd1-full-game.ps1'), '-DryRun', '-Json', '-Profile', str(profile), '-Name', 't1'],
                           capture_output=True, text=True, env={**env, 'D1_ROOT': str(self.tmp / 'lab')}, timeout=180)
        plan = json.loads(r.stdout)
        inputs = {i['what']: i for i in plan['inputs']}
        self.assertEqual(inputs['node 22+ for the script sidecar']['path'], str(self.node))
        self.assertTrue(inputs['script sidecar']['ok'], inputs['script sidecar'])
        self.assertEqual([k['key'] for k in plan['knobs'] if k['section'] == 'sidecar' and k['state'] == 'dropped'], [])


if __name__ == '__main__':
    unittest.main()
