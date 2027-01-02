#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Mission scripts for a This PC session, on Windows, Linux and macOS.

    d1-this-pc-scripts.py --node NODE --run FOLDER --game GAME [--update UPDATE] [--oracle D1-ORACLE --eboot ELF] [--activity INDEX] --out PROFILE

Reads the mission rows from the player's own copy when they are not there yet (tools/script-host/tools/launch.mjs --prepare:
the Mission sandbox's folder, one copy for both), then writes PROFILE: the [server] and [sidecar] lines that go after
tools/launcher/session-base.env, which has the scripts off. The values are the hosted ones: ps4/hosting/d1-orbit-env itself
makes them, and what our servers keep in sessions/base.env comes from ps4/profiles/full-game.env.

With --oracle and --eboot (Windows and macOS; d1-linux.sh does the same itself) it also reads what the patrols' beacons, chests and
material nodes need (lab/script-runner/tools/worldexport.py), once, beside the game: no start waits for it. Without it a patrol has its
enemies only.

With --activity the game starts in that story mission, strike or raid (the launcher's Missions & strikes), as a dev key's picked mission does on
our servers: ps4/hosting/d1-activity-env makes the values, and a ready-made Guardian plays it. The player's own are not loaded or changed.

Exit 3 with one line "Mission scripts: off ..." when anything is missing: the session then plays on session-base.env alone.
"""
import argparse
import importlib.util
import json
import os
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
HOSTING = REPO / 'ps4' / 'hosting'
SCRIPT_KEYS = re.compile(r'D1_AH_SCRIPTS\w*|D1_SCRIPTS_DIR(_FOR)?|D1_TIGER_DIR|D1_BUNDLES_DIR')
# The bridge's other [server] knobs, which session-base.env has off with it.
ALSO = ('D1_AH_OBJECTIVE_INCOMING_MODE', 'D1_AH_HARD_WIPE', 'D1_AH_HARD_WIPE_EVERYWHERE', 'D1_AH_PUBLIC_AMBIENT')


# linux/d1-linux.sh says the same
PATROLS_COME = ('Patrols: their beacons and chests are read from your copy of the game while you play, only this first time. '
                'If a patrol has none yet, go to orbit and start it again a little later.')


class Off(Exception):
    pass


def full_game():
    """{(section, key): raw value} of the full-game profile."""
    spec = importlib.util.spec_from_file_location('d1_profile', REPO / 'macos' / 'd1-profile.py')
    reader = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(reader)
    knobs = {}
    reader.read(REPO / 'ps4' / 'profiles' / 'full-game.env', knobs, [])
    return knobs


def prepare(node, game, update):
    """The folders of the rows and of the script libraries, from the sandbox's own setup."""
    launch = REPO / 'tools' / 'script-host' / 'tools' / 'launch.mjs'
    if not Path(node).is_file() or not launch.is_file():
        raise Off('this folder has no Node program for them. Download the release again.')
    command = [str(node), str(launch), '--prepare', '--game', game] + (['--update', update] if update else [])
    try:
        r = subprocess.run(command, stdout=subprocess.PIPE, stdin=subprocess.DEVNULL, timeout=1800)
    except (OSError, subprocess.TimeoutExpired) as e:
        raise Off(f'the bundled Node did not finish ({type(e).__name__}).') from None
    try:
        got = json.loads(r.stdout.decode('utf-8', 'replace').strip().splitlines()[-1])
    except (ValueError, IndexError):
        raise Off(f'the bundled Node did not run (exit {r.returncode}).') from None
    if 'error' in got:
        raise Off(got['error'])
    return got


def hosted_overlay(node, run, got, tool, *rest):
    env = {k: v for k, v in os.environ.items() if not k.startswith('D1H_')}
    env.update(D1H_REPO=str(REPO), D1H_NODE=str(node), D1H_TIGER=got['tiger'], D1H_BUNDLES=got['bundles'])
    r = subprocess.run([sys.executable, '-X', 'utf8', '-I', str(HOSTING / tool), str(REPO), str(run), *rest],
                       capture_output=True, encoding='utf-8', errors='replace', env=env)
    if r.returncode:
        raise Off((r.stderr.strip().splitlines() or [f'{tool} failed'])[-1])
    return dict(line.split('=', 1) for line in r.stdout.splitlines())


def ready_made_guardian():
    """The Guardian a picked mission is played with: only a new one, who has not finished A Guardian Rises, is sent into a mission by the game
    at sign-in. Armed and in a full set, as in ps4/hosting/d1-set-run (pick-arm, mission-gear), and with no player store."""
    c = '${FIXTURES}/characters'
    gear, grant = f'{c}/roster-mission-gear', f'{c}/grants/profile-mission-gear-th.bin'
    return {**dict.fromkeys(('D1_STORE', 'D1_STORE_CONTROL', 'D1_CREATE_IF_NEW', 'D1_CHARACTER_SELECT', 'D1_CHARACTER_USER_DATA', 'D1_GUARDIANS',
                             'D1_AH_SENSOR_AUTHORITY_ACTIVITIES', 'D1_AH_UNARMED_UNTIL_PHASE'), ''),
            'D1_MP_ONE_PLAYER': '1', 'D1_SHARED_GEAR_LIGHT': '385', 'D1_PROFILE_FILE': grant, 'D1_INVENTORY': f'{c}/inventory-mission-gear',
            'D1_ROSTER_DIR': gear, 'D1_LOOT_GRANT_ROSTER': gear, 'D1_LOOT_GRANT_AT_SIGNIN': '0x827dbaf0',
            'D1_LOOT_GRANT': f'0x827dbaf0=0xd100000000000401:{c}/grants/khvostov-3598.bin|{grant}'}


def knobs(node, run, got, activity=0):
    """{(section, key): value}: values may hold the profile's own ${PLACEHOLDERS}."""
    out = {(s, k): v for (s, k), v in full_game().items()
           if s == 'sidecar' or (s == 'server' and (k.startswith('D1_AH_SCRIPTS') or k in ALSO))}
    pick = ('d1-activity-env', str(activity), str(HOSTING / 'sessions' / 'mission1.env')) if activity else ('d1-orbit-env', os.devnull)
    for k, v in hosted_overlay(node, run, got, *pick).items():
        script = SCRIPT_KEYS.fullmatch(k)
        if (script or activity) and k.startswith('D1_'):  # D1R_…: d1-set-run's own
            out['sidecar' if script and not k.startswith('D1_AH_SCRIPTS') else 'server', k] = v
    # Quoted: a player's folder can have a blank in its path.
    out['server', 'D1_AH_SCRIPTS_SIDECAR'] = f'"{node}" "{REPO / "tools" / "script-host" / "src" / "sidecar.mjs"}"'
    # A Guardian Rises plays on its step list, as on our servers (new_guardian_env in ps4/hosting/d1-set-run).
    if activity:
        out.update({('server', k): v for k, v in ready_made_guardian().items()})
    else:
        out['server', 'D1_AH_SCRIPTS_SKIP'] = '164'
    # The game's F10 > Tester shows where the mission is and moves it on. These servers are the player's own.
    out['server', 'D1_SANDBOX'] = '1'
    out['sidecar', 'D1_SCRIPTS_STATE'] = out['emulator', 'D1_MISSION_STATE'] = '${RUN}/mission-state'
    out['emulator', 'D1_MISSION_CONTROL'] = '${RUN}/ah-control.txt'
    return out


def patrols(oracle, eboot, game, update, bundles, run):
    """The folder of the patrols' export, beside the rows' own. What is not in it yet is read while the game runs, a planet at a time, and
    the activity host finds it there when a patrol starts: until then that one has enemies only."""
    out, log = Path(bundles).parent / 'patrols', run / 'patrol-content.log'
    packages = os.pathsep.join(str(p) for p in (Path(d) / 'packages' for d in (game, update) if d) if p.is_dir())
    tool = REPO / 'lab' / 'script-runner' / 'tools' / 'worldexport.py'
    # Windows: the launcher ends every process of a session with it. Elsewhere it watches the runner that called this.
    beside = {'creationflags': subprocess.BELOW_NORMAL_PRIORITY_CLASS | subprocess.CREATE_NO_WINDOW} if os.name == 'nt' else {}
    until = [] if os.name == 'nt' else ['--with', str(os.getppid())]
    try:
        with open(log, 'w', encoding='utf-8') as f:
            subprocess.Popen([sys.executable, '-X', 'utf8', '-I', str(tool), *until, oracle, eboot, str(out), packages],
                             stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT, **beside)
        done = out / 'export.txt'
        if not done.is_file() or done.read_text(encoding='utf-8', errors='replace').startswith('some of the worlds'):
            print(PATROLS_COME, flush=True)
    except OSError as e:
        print(f'Patrols: beacons and chests could not be read from your copy of the game ({e}).', flush=True)
    return str(out)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--node', required=True)
    ap.add_argument('--run', type=Path, required=True)
    ap.add_argument('--game', required=True)
    ap.add_argument('--update', default='')
    ap.add_argument('--oracle', default='')
    ap.add_argument('--eboot', default='')
    ap.add_argument('--activity', type=int, default=0)
    ap.add_argument('--out', type=Path, required=True)
    a = ap.parse_args(argv)
    sys.stdout.reconfigure(errors='backslashreplace')
    try:
        a.out.unlink(missing_ok=True)
        a.run.mkdir(parents=True, exist_ok=True)
        got = prepare(a.node, a.game, a.update)
        values = knobs(a.node, a.run, got, a.activity)
        if a.oracle and a.eboot:
            values['server', 'D1_AH_PUBLIC_PATROL_CONTENT'] = patrols(a.oracle, a.eboot, a.game, a.update, got['bundles'], a.run)
        lines = ['# Generated by tools/ps4_setup/d1-this-pc-scripts.py: the mission scripts, with our servers\' values.']
        for section in ('server', 'sidecar', 'emulator'):
            lines += ['', f'[{section}]'] + [f'?{k}={v}' for (s, k), v in values.items() if s == section]
        a.out.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    except Exception as e:   # whatever it is, the session starts without them and the launcher says so
        print(f'Mission scripts: off for this session. {e}', flush=True)
        return 3
    print('Mission scripts: on', flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
