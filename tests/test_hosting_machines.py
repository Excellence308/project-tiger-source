# SPDX-License-Identifier: GPL-2.0-or-later
"""Two machines, one of them Our servers (ps4/hosting: d1-world, d1-guardians-copy, move, setup-machine), offline: each machine is a
temporary folder, ssh, systemctl and the other system programs are stand-ins, and the website is a small server with the record."""
import http.server
import importlib.machinery
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest

HOSTING = Path(__file__).resolve().parents[1] / 'ps4' / 'hosting'
linux = unittest.skipUnless(sys.platform == 'linux', 'Linux programs (GNU find, tar, stat)')


def load(name):
    loader = importlib.machinery.SourceFileLoader(name.replace('-', '_'), str(HOSTING / name))
    mod = importlib.util.module_from_spec(importlib.util.spec_from_loader(loader.name, loader))
    dont, sys.dont_write_bytecode = sys.dont_write_bytecode, True
    try:
        loader.exec_module(mod)
    finally:
        sys.dont_write_bytecode = dont
    return mod


@linux
class Rules(unittest.TestCase):
    def test_the_table(self):
        decide = load('d1-world').decide
        first = lambda epoch, left: {'machine': 'first', 'epoch': epoch, 'left': left}
        in_charge, standby, back = {'epoch': 1, 'open': True}, {'epoch': 0, 'open': False}, {'epoch': 1, 'open': True}
        second3 = {'machine': 'second', 'epoch': 3, 'left': 100}
        for what, me, rec, here, relay, peer, copied, want in (
                ('both alive: the one in charge', 'first', first(1, 150), in_charge, True, False, None, 'renew'),
                ('both alive: the standby', 'second', first(1, 150), standby, False, True, 190, 'wait'),
                ('a tick came late, the record just ran out', 'second', first(1, -5), standby, False, True, 190, 'wait'),
                ('main gone, record still good', 'second', first(1, 20), standby, False, False, 190, 'wait'),
                ('main gone, record ran out', 'second', first(1, -1), standby, False, False, 190, 'claim'),
                ('main gone, but our copy is days old', 'second', first(1, -1), standby, False, False, 99999, 'no good copy'),
                ('main gone, but we have no copy', 'second', first(1, -1), standby, False, False, None, 'no good copy'),
                ('the website does not answer, we are open', 'first', None, in_charge, True, False, None, 'wait'),
                ('the website does not answer, the other one is gone too', 'second', None, standby, False, False, 0, 'wait'),
                ('a restart of ours while the website is gone', 'first', None, in_charge, False, False, None, 'start'),
                ('the same, but the other one is open', 'first', None, in_charge, False, True, None, 'wait'),
                ('a restart of ours, nobody took over', 'first', first(1, -400), in_charge, False, False, None, 'start'),
                ('main returns and finds a higher number', 'first', second3, back, False, True, None, 'step down'),
                ('main was cut off and still runs', 'first', second3, back, True, True, None, 'step down'),
                ('the standby was opened by hand', 'first', second3, {'epoch': 3, 'open': False}, True, True, 190, 'stop'),
                ('a planned move to us', 'second', second3, standby, False, False, 185, 'take over'),
                ('a planned move to us without the copy', 'second', second3, standby, False, False, None, 'no good copy'),
                ('we took it and stopped half-way, long ago', 'second', second3, {'epoch': 1, 'open': False, 'claimed': 3}, False, False, 5000, 'take over'),
                ('no record yet', 'first', {}, standby, True, False, None, 'wait'),
                ('the website lost its newest record', 'first', first(1, 100), {'epoch': 5, 'open': True}, True, False, None, 'wait')):
            with self.subTest(what):
                self.assertEqual(decide(me, rec, here, relay, lambda: peer, copied), want)


class Site:
    """The record as website/worker/world.mjs keeps it (its own tests are website/tests/world.test.mjs), and each machine's address."""

    def __init__(self, roots):
        self.record, self.down, self.now = None, False, 0.0   # now: added to the website's clock
        site = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def reply(self, status, body):
                data = json.dumps(body).encode()
                self.send_response(status)
                self.send_header('Content-Length', str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def do_GET(self):
                if self.path.startswith('/relay/'):
                    root = roots[self.path[7:]]
                    return self.reply(200 if (root / 'relay.up').exists() else 502, {})
                self.world({})

            def do_PUT(self):
                self.world(json.loads(self.rfile.read(int(self.headers['Content-Length']))))

            def world(self, b):
                if site.down or self.headers.get('Authorization') != 'Bearer feed':
                    return self.reply(500, {})
                r, now, ok = site.record, time.time() + site.now, True
                if b:
                    mine = r and r['machine'] == b['machine'] and r['epoch'] == b['epoch']
                    took = b['do'] == 'claim' and (not r or r['epoch'] == b['epoch'] and r['until'] < now and r['machine'] != b['machine'])
                    ok = bool(took if b['do'] == 'claim' else mine)
                    if ok:
                        site.record = {'machine': b.get('to', b['machine']), 'epoch': b['epoch'] + (b['do'] != 'renew'), 'until': now + 180}
                r = site.record
                self.reply(200 if ok else 409, {'record': r and {'machine': r['machine'], 'epoch': r['epoch'], 'left': round(r['until'] - now)},
                                                'addresses': {m: f'{site.url}/relay/{m}' for m in roots}})
        self.server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.url = f'http://127.0.0.1:{self.server.server_port}'
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def close(self):
        self.server.shutdown()
        self.server.server_close()


def journal(*lines):
    return ''.join(json.dumps({'__REALTIME_TIMESTAMP': str(int(at * 1e6)), 'MESSAGE': list(f'\x1b[2mINFO\x1b[0m d1_relay::server: {text}'.encode())}) + '\n' for at, text in lines)


def start(tester, session, slot=1, install='pc-1'):
    return f'session start tester={tester} session={session} log_session={session} name=together slot={slot} install={install} release=0.1.50 launcher=0.1.50'


@linux
class WhoPlays(unittest.TestCase):
    def read(self, *lines):
        sys.path.insert(0, str(HOSTING))
        self.addCleanup(sys.path.remove, str(HOSTING))
        return load('d1_sessions.py').read(journal(*lines).splitlines())

    def test_the_relays_journal_says_who_plays(self):
        got = self.read((1, start('ann', 's0')), (5, 'd1-relay server listening on 127.0.0.1:8475'), (10, start('ann', 's1')), (11, start('bob', 's2', 2, '')),
                        (20, 'session end tester=ann session=s1 end=PeerClose(1000)'), (21, 'session end tester=eve session=gone end=Closed'))
        self.assertEqual([(s['tester'], s['slot'], s['install'], s['started'], s['ended']) for s in got],
                         [('ann', 1, 'pc-1', 1, 5), ('ann', 1, 'pc-1', 10, 20), ('bob', 2, '', 11, None)])

    def test_a_report_gets_its_sessions_and_the_shared_sets_log(self):
        played = self.read((1000, start('ann', 's1')), (3000, 'session end tester=ann session=s1 end=Closed'), (3100, start('ann', 's2')), (3100, start('ann', 's3', 1, 'pc-2')),
                           (3100, start('bob', 's4', 1, 'pc-3')), (9000, start('ann', 's5')))
        link = load('d1-bug-link')
        with tempfile.TemporaryDirectory() as d:
            link.LOGS = d
            for name, text in (('together/a', '1970-01-01T00:10:00Z start slot=1 tester=together\n1970-01-01T00:51:40Z stop slot=1\n'), ('together/b', '1970-01-01T00:51:39Z start slot=1 tester=together\n'),
                               ('together/c', '1970-01-01T00:10:00Z start slot=2 tester=together\n'), ('ann/s2', '')):
                Path(d, name).mkdir(parents=True)
                Path(d, name, 'set.log').write_text(text)
            at = '1970-01-01T01:00:00Z'
            got = link.find([{'id': 'R-1', 'at': at, 'testers': [], 'install': 'pc-1', 'session': None}, {'id': 'B-1', 'at': at, 'testers': ['bob']}, {'id': 'B-2', 'at': at, 'testers': []}], played)
        self.assertEqual({i: [(s['session'], sorted(s['log_dirs'])) for s in v] for i, v in got.items()},
                         {'R-1': [('s1', ['together/a']), ('s2', ['ann/s2', 'together/a', 'together/b'])], 'B-1': [('s4', ['together/a', 'together/b'])], 'B-2': []})

    def test_the_logs_of_a_session_on_the_other_machine_are_brought_here(self):
        link, sessions = load('d1-bug-link'), self.read((time.time() - 9000, start('ann', 's1')))
        with tempfile.TemporaryDirectory() as d:
            here, there = Path(d, 'here'), Path(d, 'there')
            here.mkdir()
            (there / 'ann/s1').mkdir(parents=True)
            (there / 'ann/s1/set.log').write_text('x')
            report = {'id': 'R-1', 'at': '2027-01-07T10:00:00Z', 'testers': []}
            found = {'R-1': [{**sessions[0], 'log_dirs': ['ann/s1', '../../etc']}]}
            link.REPORTS, link.LOGS, link.asked, link.d1_sessions.sessions = d, str(here), lambda: [report], lambda days: []
            link.os.environ['D1W_PEER_SSH'] = 'second'
            self.addCleanup(link.os.environ.pop, 'D1W_PEER_SSH')

            def gone(*a, **k):
                raise subprocess.TimeoutExpired('ssh', 1)
            link.other = gone
            link.main()
            self.assertEqual(list(Path(d, 'links').iterdir()), [], 'asked again the next time')
            link.other = lambda command, **how: json.dumps(found).encode() if command.endswith(' find') else \
                subprocess.run(['bash', '-c', command.replace(str(here), str(there))], capture_output=True, check=True).stdout
            link.main()
            self.assertEqual((here / 'ann/s1/set.log').read_text(), 'x')
            self.assertEqual(json.loads(Path(d, 'links/R-1.json').read_text())['testers'], ['ann'])


# What runs a command "on" a machine: its folder takes the place of /. Reads the folder from $ROOT.
AS = r'''#!/bin/bash
export D1H_STORE_ROOT=$ROOT/srv/d1-relay/store D1W_COPIES=$ROOT/srv/d1-copies D1W_STATE=$ROOT/var/lib/d1-world/state.json D1W_HOLD=$ROOT/run/d1-world.hold \
  D1W_TOKEN_FILE=$ROOT/etc/d1-relay/keys-feed.token D1W_HEALTH=$SITE/relay/$(basename $ROOT) D1W_RETRY=0 D1W_COPY_KEY=none
exec bash -c "$(sed -E "s#(^|[ =<(])/(srv|etc|run)/#\1$ROOT/\2/#g" <<<"$1")"
'''
# ssh [options] <machine> <command>: the copy key (-i) gets its one program, whatever was asked for.
SSH = r'''#!/bin/bash
key=0; while [[ $1 == -* ]]; do case $1 in -i) key=1; shift 2;; -o) shift 2;; *) shift;; esac; done
[[ -e $MACHINES/$1/gone ]] && exit 255
export ROOT=$MACHINES/$1; shift; cmd=$*
if [[ $key == 1 ]]; then export SSH_ORIGINAL_COMMAND=$cmd; cmd="/srv/d1/slots/d1-guardians-copy serve"; fi
exec as "$cmd"
'''
SYSTEMCTL = r'''#!/bin/bash
echo "$*" >> $ROOT/systemctl.log
case "$*" in "start d1-relay.service") touch $ROOT/relay.up;; "stop d1-relay.service") rm -f $ROOT/relay.up;; "is-active -q d1-relay.service") [[ -e $ROOT/relay.up ]];; esac
'''


@linux
class Machines(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.bin = self.tmp / 'bin'
        self.bin.mkdir()
        for name, text in (('as', AS), ('ssh', SSH), ('systemctl', SYSTEMCTL)):
            self.program(name, text)
        self.roots = {m: self.tmp / m for m in ('first', 'second')}
        self.site = Site(self.roots)
        self.addCleanup(self.site.close)
        for m, root in self.roots.items():
            for d in ('etc/d1-relay', 'run', 'srv/d1/slots', 'srv/d1/relay', 'srv/d1/releases/abc1234', 'srv/d1-relay/store'):
                (root / d).mkdir(parents=True)
            self.write(root / 'etc/d1-relay/keys-feed.token', 'feed\n')
            self.write(root / 'etc/d1-relay/site.env', f'D1_SITE_INTERNAL_API={self.site.url}/api/internal/\n')
            self.write(root / 'etc/d1-relay/world.env', f'D1W_MACHINE={m}\n' + ('D1W_PEER_SSH=second\n' if m == 'first' else ''))
            self.write(root / 'srv/d1/relay/d1-relay', 'relay')
            (root / 'srv/d1/current').symlink_to('releases/abc1234')
            for f in ('d1-world', 'd1-guardians-copy'):
                shutil.copy(HOSTING / f, root / 'srv/d1/slots')
        self.store = self.roots['first'] / 'srv/d1-relay/store'
        self.save('0000000000000001', 20)
        self.write(self.store / 'together/identities.json', '{"owners": {}}')
        (self.store / '.reset').mkdir()
        (self.roots['first'] / 'relay.up').touch()

    def program(self, name, text):
        self.write(self.bin / name, text)
        (self.bin / name).chmod(0o755)

    def write(self, path, text):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def save(self, account, level, root='first'):
        """As the responder saves: whole under another name, then renamed."""
        path = self.roots[root] / f'srv/d1-relay/store/together/account-{account}.json'
        self.write(path.with_suffix('.json.tmp'), json.dumps({'level': level}))
        path.with_suffix('.json.tmp').replace(path)

    def level(self, account, root):
        return json.loads((self.roots[root] / f'srv/d1-relay/store/together/account-{account}.json').read_text())['level']

    def run_on(self, machine, command, check=True, **env):
        root = self.roots[machine]
        r = subprocess.run([self.bin / 'as', f'set -a; . /etc/d1-relay/site.env; . /etc/d1-relay/world.env; set +a; {command}'], capture_output=True, text=True,
                           timeout=60, env={'PATH': f'{self.bin}:/usr/bin:/bin:/usr/sbin:/sbin', 'HOME': str(self.tmp), 'ROOT': str(root), 'MACHINES': str(self.tmp),
                                            'SITE': self.site.url, **env})
        if check:
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r

    def tick(self, machine):
        return self.run_on(machine, '/srv/d1/slots/d1-world tick').stdout.strip()

    def copy(self, op='sync', check=True):
        return self.run_on('first', f'/srv/d1/slots/d1-guardians-copy {op}', check)

    def move(self, *args, check=True):
        r = self.run_on('first', f'D1M_FROM=$ROOT D1M_HERE=as D1M_WAIT=0 D1M_TRIES=2 bash {HOSTING}/move {" ".join(args)}', check)
        return r

    def open_on(self):
        return [m for m, r in self.roots.items() if (r / 'relay.up').exists()]

    def copies(self, machine='second'):
        return sorted((self.roots[machine] / 'srv/d1-copies').glob('2*'))

    # ---- the copy

    def test_a_copy_holds_what_changed_and_shares_the_rest(self):
        self.save('0000000000000002', 5)
        self.copy('push')
        self.write(self.store / 'together/account-0000000000000003.json.tmp', '{"half')
        self.save('0000000000000001', 21)
        (self.store / 'together/account-0000000000000002.json').rename(self.store / 'together/account-0000000000000002.json.pre-reset-1')
        self.copy('push')
        old, new = self.copies()
        a = 'files/together/account-0000000000000001.json'
        self.assertEqual([json.loads((c / a).read_text())['level'] for c in (old, new)], [20, 21])
        ids = 'files/together/identities.json'
        self.assertEqual((old / ids).stat().st_ino, (new / ids).stat().st_ino)
        self.assertEqual(sorted(p.name for p in (new / 'files/together').iterdir()),
                         ['account-0000000000000001.json', 'account-0000000000000002.json.pre-reset-1', 'identities.json'])
        self.assertTrue((new / 'files/.reset').is_dir())
        self.copy('push')
        self.assertEqual(len(self.copies()), 2, 'nothing changed: no new copy')
        self.assertEqual(self.copy('digest store').stdout, self.run_on('second', '/srv/d1/slots/d1-guardians-copy digest').stdout)

    def test_a_torn_save_or_a_lost_connection_keeps_the_good_one(self):
        self.copy('push')
        self.write(self.store / 'together/account-0000000000000001.json', '{"level": 2')
        self.write(self.store / 'together/account-0000000000000009.json', '{')
        self.assertIn('2 save(s) were not whole', self.copy('push').stderr)
        last = self.copies()[-1] / 'files/together'
        self.assertEqual(json.loads((last / 'account-0000000000000001.json').read_text())['level'], 20)
        self.assertFalse((last / 'account-0000000000000009.json').exists())
        self.save('0000000000000001', 30)
        self.copy('push')
        self.assertEqual(json.loads((self.copies()[-1] / 'files/together/account-0000000000000001.json').read_text())['level'], 30)
        n = len(self.copies())
        r = self.run_on('second', 'printf \'{"list": {".": [448, "a", "a"], "x": [384, "a", "a", 99, 1]}, "sent": ["x"]}\\nshort\' | /srv/d1/slots/d1-guardians-copy receive', False)
        self.assertNotEqual(r.returncode, 0)
        r = self.run_on('second', 'printf \'{"list": {"../x": [384, "a", "a", 1, 1]}, "sent": ["../x"]}\\nx\' | /srv/d1/slots/d1-guardians-copy receive', False)
        self.assertIn('outside the store', r.stderr)
        self.assertEqual(len(self.copies()), n)

    def test_an_empty_store_is_never_sent(self):
        self.copy('push')
        shutil.rmtree(self.store)
        self.store.mkdir()
        self.assertNotEqual(self.copy('push', False).returncode, 0)
        self.assertEqual(len(self.copies()), 1)

    def test_the_copy_key_does_nothing_else(self):
        for asked in ('adopt', 'aside', 'push', 'bash', ''):
            r = self.run_on('second', '/srv/d1/slots/d1-guardians-copy serve', False, SSH_ORIGINAL_COMMAND=asked)
            self.assertIn('not allowed', r.stderr)
        r = self.run_on('second', 'echo {} | /srv/d1/slots/d1-guardians-copy serve', False, SSH_ORIGINAL_COMMAND='send')
        self.assertIn('not in charge', r.stderr)

    def test_which_copies_stay(self):
        self.copy('push')
        root = self.roots['second'] / 'srv/d1-copies'
        only = self.copies()[0]
        for day in range(1, 21):
            for hour in (1, 2):
                shutil.copytree(only, root / f'202501{day:02}T{hour:02}0000')
        self.save('0000000000000001', 50)
        self.copy('push')
        names = [p.name for p in self.copies()]
        self.assertIn('20250120T010000', names)       # an hour of the last 24 kept
        self.assertNotIn('20250105T020000', names)    # older than 14 days with a copy
        self.assertLessEqual(len(names), 3 + 24 + 14)
        # d1-retention: after 30 days all of them go, but the newest only when no new ones come.
        for p in self.copies():
            os.utime(p, (1, 1))
        last = self.copies()[-1]
        shutil.copy(HOSTING / 'd1h-common.sh', self.roots['second'] / 'srv/d1/slots')
        shutil.copy(HOSTING / 'd1-retention', self.roots['second'] / 'srv/d1/slots')
        retention = lambda: self.run_on('second', 'D1H_LOG_ROOT=/srv/none D1H_SESSION_MAP=/srv/none /srv/d1/slots/d1-retention')
        retention()
        self.assertEqual(self.copies(), [last])
        os.utime(root / 'synced', (1, 1))
        retention()
        self.assertEqual(self.copies(), [])

    # ---- the record

    def claim(self):
        self.run_on('first', '/srv/d1/slots/d1-world claim')

    def test_the_standby_takes_over_and_the_main_comes_back(self):
        self.claim()
        self.copy('sync')
        self.assertEqual((self.tick('first'), self.tick('second')), ('', ''))
        # Both alive, the website gone: nothing changes, however long.
        self.site.down = True
        self.assertEqual((self.tick('first'), self.tick('second'), self.open_on()), ('', '', ['first']))
        self.site.down = False
        # The record ran out (the main can't reach the website) but the main still answers.
        self.site.now = 400
        self.assertEqual(self.tick('second'), '')
        # The main is gone. Its record is renewed first, so for three minutes nothing happens.
        self.tick('first')
        (self.roots['first'] / 'relay.up').unlink()
        self.assertEqual(self.tick('second'), '')
        self.site.now += 200
        self.assertEqual(self.tick('second'), 'd1-world: take over')
        self.assertEqual((self.open_on(), self.level('0000000000000001', 'second'), self.site.record['epoch']), (['second'], 20, 2))
        self.save('0000000000000001', 25, 'second')
        # The main starts again with the website gone: it sees the other one open, and stays closed.
        self.site.down = True
        self.assertEqual((self.tick('first'), self.open_on()), ('', ['second']))
        self.site.down = False
        self.assertEqual((self.tick('first'), self.open_on()), ('d1-world: step down', ['second']))
        aside = list((self.roots['first'] / 'srv/d1-relay/store-aside').iterdir())
        self.assertEqual(len(aside), 1)
        self.assertTrue((aside[0] / 'together/account-0000000000000001.json').exists())
        self.assertEqual(list(self.store.iterdir()), [])
        # Now it is the standby: it fetches the copies.
        self.copy('sync')
        self.assertEqual(json.loads((self.copies('first')[-1] / 'files/together/account-0000000000000001.json').read_text())['level'], 25)

    def test_no_copy_no_take_over(self):
        self.claim()
        self.site.now = 400
        (self.roots['first'] / 'relay.up').unlink()
        self.assertEqual((self.tick('second'), self.open_on()), ('d1-world: no good copy', []))

    # ---- the move

    def test_the_move_and_the_way_back(self):
        self.write(self.roots['first'] / 'srv/d1/slots/takeover.on', '')
        self.copy('push')
        r = self.move()
        self.assertIn('Nothing changed', r.stdout)
        self.assertEqual((self.site.record, self.open_on()), (None, ['first']))
        r = self.move('--go')
        self.assertEqual((self.open_on(), self.level('0000000000000001', 'second')), (['second'], 20), r.stdout)
        self.assertFalse((self.roots['first'] / 'run/d1-world.hold').exists())
        self.assertFalse((self.roots['first'] / 'srv/d1/slots/signin-pause').exists())
        self.assertTrue((self.roots['first'] / 'srv/d1/slots/takeover.on').exists())
        self.assertNotIn(self.site.url + '/relay', r.stdout + r.stderr, 'no address is shown')
        self.save('0000000000000001', 33, 'second')
        timers = lambda m: [x for x in (self.roots[m] / 'systemctl.log').read_text().splitlines() if 'd1-status-push.timer' in x and not x.startswith('cat')]
        self.assertEqual((timers('first'), timers('second')), (['disable --now d1-status-push.timer'], ['enable --now d1-status-push.timer']))
        self.move('--go')
        self.assertEqual((self.open_on(), self.level('0000000000000001', 'first'), self.site.record['epoch']), (['first'], 33, 3))
        self.assertEqual((self.tick('first'), self.tick('second')), ('', ''))

    def test_a_move_that_fails_opens_the_old_machine_again(self):
        self.program('sleep', '#!/bin/bash\n[[ $1 == 0 ]] && touch $ROOT/../second/srv/d1/slots/broken\nexec /bin/sleep $1\n')
        # The last copy does not arrive whole: the other side answers with another digest.
        copy = self.roots['second'] / 'srv/d1/slots/d1-guardians-copy'
        text = copy.read_text().replace("    elif op == 'digest':", "    elif op == 'digest' and Path(__file__).with_name('broken').exists():\n        print('other')\n    elif op == 'digest':")
        copy.write_text(text)
        (self.roots['first'] / 'srv/d1/slots/d1-guardians-copy').write_text(text)
        r = self.move('--go', check=False)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn('do not hold the same Guardians', r.stderr)
        self.assertEqual((self.open_on(), self.site.record['machine']), (['first'], 'first'))
        self.assertFalse((self.roots['first'] / 'srv/d1/slots/signin-pause').exists())

    def test_a_target_that_does_not_open_gives_it_back(self):
        self.program('systemctl', SYSTEMCTL.replace('touch $ROOT/relay.up', '[[ $ROOT == */second ]] || touch $ROOT/relay.up'))
        self.assertNotEqual(self.move('--go', check=False).returncode, 0)
        self.assertEqual(self.open_on(), [])
        self.site.now = 200
        self.assertEqual((self.tick('first'), self.open_on(), self.level('0000000000000001', 'first')), ('d1-world: take over', ['first'], 20))

    # ---- the new machine

    def test_setup_fills_an_empty_machine_and_only_what_is_missing_the_second_time(self):
        first, new = self.roots['first'], self.tmp / 'third'
        for name, text in {'dpkg': 'exit 1', 'apt-get': 'echo "$*" >> $ROOT/apt.log', 'getent': 'exit 1', 'groupadd': '', 'useradd': '', 'nft': '', 'sshd': '',
                           'systemd-run': '', 'visudo': '', 'systemd-tmpfiles': '', 'systemd-analyze': '', 'curl': '', 'ip': 'echo "x dev e src 203.0.113.5 uid 0"',
                           'id': '[[ $1 == -u ]] && echo 0',
                           'ssh-keygen': 'while [[ $1 != -f ]]; do shift; done; echo private > $2; echo "ssh-ed25519 AAAA copy" > $2.pub',
                           'install': 'a=(); while (($#)); do case $1 in -o|-g) shift 2;; *) a+=("$1"); shift;; esac; done; exec /usr/bin/install "${a[@]}"'}.items():
            self.program(name, '#!/bin/bash\n' + text + '\n')
        for m, ident in ((first, 'aaa'), (new, 'bbb')):
            self.write(m / 'etc/machine-id', ident)
            self.write(m / 'etc/os-release', 'ID=debian\nVERSION_ID="13"\n')
        for f in ('eboot/later.elf', 'manifests/m.bin', 'node22/bin/node', 'third-party/tiger/a b.js', 'private/item-names/names.json', 'private/backups/old.tgz',
                  'private/scripts-aside/x', 'private/lab-9/x', 'releases/abc1234/bin/d1-responder', 'releases/old0000/bin/d1-responder', 'relay/REVISION', 'slots/d1-slot',
                  'slots/d1-slot.bak-1', 'slots/sessions/together.env', 'slots/sessions/together.env.bak-1', 'slots/chat.on', 'slots/signin-pause', 'home/secret'):
            self.write(first / 'srv/d1' / f, f)
        self.write(first / 'srv/d1/slots/d1-canary', '#!/bin/bash\necho canary passed\n')
        (first / 'srv/d1/slots/d1-canary').chmod(0o755)
        (first / 'srv/d1/node22/bin/npm').symlink_to('node')
        (first / 'srv/d1/private/item-names').chmod(0o750)
        self.write(first / 'srv/d1/relay/d1-relay', '#!/bin/bash\n')
        (first / 'srv/d1/relay/d1-relay').chmod(0o755)
        self.write(first / 'srv/d1-relay/keys.json', '{"keys": []}')
        self.write(first / 'etc/d1-hosting.env', 'D1H_SRV_USER=d1srv\n')
        self.write(first / 'etc/d1-relay/admin.token', 'admin')
        for f in ('d1-status-push', 'd1_sessions.py'):
            shutil.copy(HOSTING / f, first / 'srv/d1/slots')
        self.write(first / 'var/lib/d1-autodeploy/deploys.jsonl', '{}\n')
        for u in ('d1-status-push.timer', 'd1-bug-link.timer', 'd1-relay.service', 'd1-relay.service.bak-1', 'd1-relay.service.d/pause.conf', 'd1set@.service', 'd1-keys-pull.timer'):
            self.write(first / 'etc/systemd/system' / u, u)
        self.write(first / 'etc/sudoers.d/d1-relay', 'rule')
        self.write(first / 'etc/tmpfiles.d/d1set.conf', 'd')
        run = lambda *a, check=True: self.run_on('first', f'D1M_FROM=$ROOT D1M_TO={new} D1M_FREE_KB=1 bash {HOSTING}/setup-machine third --name play.example.invalid {" ".join(a)}', check)
        # The feed of the keys is the website's: here the unit "runs" by writing the count.
        self.program('systemctl', SYSTEMCTL.replace('esac', '"start d1-keys-pull.service") echo {} > $ROOT/srv/d1-relay/keys.count;; esac'))
        r = run(check=False)
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)   # nft prints no rules here, so that line says so
        self.assertEqual([x for x in r.stdout.splitlines() if '  NOT ' in x], ["  NOT   only ssh and the players' port are open: nftables is not active"], r.stdout + r.stderr)
        self.assertIn('not open to players', r.stdout)
        self.assertIn('1 players on the shared server', r.stdout)
        have = {p.relative_to(new).as_posix() for p in new.rglob('*') if p.is_file() or p.is_symlink()}
        for f in ('eboot/later.elf', 'node22/bin/npm', 'third-party/tiger/a b.js', 'private/item-names/names.json', 'releases/abc1234/bin/d1-responder', 'slots/chat.on',
                  'slots/d1-world', 'slots/d1-status-push', 'slots/d1_sessions.py', 'slots/sessions/together.env', 'relay/d1-relay', 'current'):
            self.assertIn('srv/d1/' + f, have)
        self.assertNotIn('etc/systemd/system/d1-bug-link.timer', have, 'reports stay where they arrive')
        self.assertLessEqual({'etc/systemd/system/d1-status-push.timer', 'var/lib/d1-autodeploy/deploys.jsonl', 'etc/d1-hosting.env', 'etc/d1-relay/admin.token', 'etc/d1-relay/keys-feed.token', 'srv/d1-relay/keys.json', 'etc/systemd/system/d1-world.timer',
                              'etc/systemd/system/d1-relay.service.d/pause.conf', 'etc/sudoers.d/d1-relay'}, have)
        self.assertEqual([f for f in have if 'bak' in f or 'backups' in f or 'aside' in f or 'lab-9' in f or 'old0000' in f or 'home/' in f or 'pause' in f.rsplit('/', 1)[-1]
                          and not f.endswith('.conf') or f.endswith('copy.key')], [])
        self.assertEqual((new / 'srv/d1/private/item-names').stat().st_mode & 0o777, 0o750)
        self.assertEqual((new / 'srv/d1-relay').stat().st_mode & 0o7777, 0o2771, 'the settings left the folders as they were')
        self.assertEqual(os.readlink(new / 'srv/d1/current'), '/srv/d1/releases/abc1234')
        self.assertIn('bind 203.0.113.5', (new / 'etc/caddy/Caddyfile').read_text())
        self.assertIn('tcp dport { 22, 443 } accept', (new / 'etc/nftables.conf').read_text())
        keys = (new / 'root/.ssh/authorized_keys').read_text()
        self.assertEqual(keys, 'command="/srv/d1/slots/d1-guardians-copy serve",restrict ssh-ed25519 AAAA copy\n')
        log = (new / 'systemctl.log').read_text()
        self.assertNotRegex(log, r'(start|enable|restart)\b.*(d1-relay\.service|d1-world)')
        self.assertNotRegex((first / 'systemctl.log').read_text(), r'start|stop|enable|disable')
        # Again: a flag and a setting changed there stay, a file that was cut off is sent again, nothing else is.
        (new / 'srv/d1/slots/chat.on').write_text('mine')
        (new / 'etc/d1-hosting.env').write_text('D1H_SRV_USER=other\n')
        (new / 'srv/d1/eboot/later.elf').write_text('la')
        (new / 'systemctl.log').unlink()
        r = run(check=False)
        self.assertRegex(r.stdout, r'\n  1 of \d+ files and folders to send')
        self.assertEqual([(new / f).read_text() for f in ('srv/d1/slots/chat.on', 'etc/d1-hosting.env', 'srv/d1/eboot/later.elf', 'root/.ssh/authorized_keys')],
                         ['mine', 'D1H_SRV_USER=other\n', 'eboot/later.elf', keys])
        self.assertNotIn('restart caddy', (new / 'systemctl.log').read_text())
        self.write(new / 'etc/machine-id', 'aaa')
        self.assertIn('that is this machine', run(check=False).stderr)


if __name__ == '__main__':
    unittest.main()
