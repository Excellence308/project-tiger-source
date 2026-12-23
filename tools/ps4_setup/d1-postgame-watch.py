#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d1-postgame-watch RUN LOGS FIXTURES AH_PID: the post-game watcher for the hosted sets and This PC's Orbit (all systems).

The same cues and moments as d1-agr-postgame-watch.ps1 (the Windows twin; keep them in step). It reads this
set's own activity-host.log and, at each cue, brings the client's profile to the state postgame5.sh pushed:
  client is now in slice set 96 (the Divide)   profile: activity 164 active, XP 0
  client is now in slice set 104 (Dock 13)     profile: activity 164 active, XP 900
  the outro over (4 mission steps after "is exactly zero", or "activity 0x6e0dae89 complete")
      [complete cue only: the Breach rifle first] mission complete, XP 900, the Arcadia owned;
      the host sends the scoreboard, resends it, then advances to phase 7.

Two ways to reach those states:
  store off   the fixture profiles are copied to RUN/profile-push.bin (the responder adopts a pushed profile
              whole, which is right when there is no saved Guardian to damage).
  store on    D1_STORE=1: the fixtures would replace the tester's own Guardian in the per-player store, so the
              states go through the store's command file (D1_STORE_CONTROL) instead, and the store pushes its
              own profile to the client: `activity 164` + `xp 0`; `xp 900`; `complete 164`, then
              `give 2390487995` (the Arcadia). Equipping it at the ship slot has no store command: left out.
The mode is decided at each profile state, and the store counts as on if ANY source says D1_STORE=1: the env var,
LOGS/server-environment.txt, RUN/server-environment.txt, RUN/store.env (what the responder itself ran with; this
process may not inherit the set's environment). D1_STORE_CONTROL comes from the same sources. If no source can be
read at all, nothing is known and no fixture profile is pushed (it would replace a saved Guardian); fixtures are
pushed only when a source was readable and the store is off. With the store on and no control file named, no profile
is touched either (it logs why); the lists still publish.
One player or several: with D1_MP=1 (same sources) the set holds several players, each on their own connection and
their own store, and each connection is its own instance of all of the above. Its states go out as `as <character>
<command>` lines, which the store runs on that player's store alone; its lists as `postgame@<connection> ...`, which
only that connection takes. The connection comes from the `conn{s=N}` of the activity-host.log lines, its account
from the host's `connection N is account 0x...` line, and the character from the responder's own `MP: connection
#.. account 0x.., ..: character 0x..` line in LOGS/responder.log. A character not found is not guessed: that
instance's store states are skipped (the lists still publish). With D1_MP off nothing changes.
Sends no input and reads no game memory. Ends when the activity host (AH_PID; on Windows, any d1-activity-host) stops."""
from collections import deque
import os, re, shutil, subprocess, sys, tempfile, time

ARCADIA_HASH = 2390487995  # the Arcadia's item hash, as the brief's `give` line names it
ACTIVITY = 164             # A Guardian Rises (index)
# The servers colour their logs, inside the `conn{s=N}` span too.
COLOURS = re.compile(r'\x1b\[[0-9;]*m')


def read_env_file(path):
    """NAME=value lines as a dict, or None if the file cannot be read."""
    out = {}
    try:
        with open(path, encoding='utf-8', errors='replace') as f:
            for line in f:
                line = line.strip()
                if line.startswith('export '):
                    line = line[7:].strip()
                k, eq, v = line.partition('=')
                if eq:
                    out[k.strip()] = v.strip().strip('"\'')
    except OSError:
        return None
    return out


def env_sources(run, logs, environ, knob):
    """The readable settings sources: the environment if it names `knob`, then the set's files."""
    sources = []
    if knob in environ:
        sources.append(environ)
    for path in (os.path.join(logs, 'server-environment.txt'), os.path.join(run, 'server-environment.txt'),
                 os.path.join(run, 'store.env')):
        got = read_env_file(path)
        if got is not None:
            sources.append(got)
    return sources


def mp_setting(run, logs, environ=None):
    """True if any source says D1_MP=1 (several players in the set, each with their own store)."""
    environ = os.environ if environ is None else environ
    return any(src.get('D1_MP', '').strip() == '1' for src in env_sources(run, logs, environ, 'D1_MP'))


def store_settings(run, logs, environ=None):
    """(known, store_on, control_path). The store is on if any source says D1_STORE=1; `known` is False only when
    no source (env var or file) could be read, so a caller must not guess the store is off."""
    environ = os.environ if environ is None else environ
    sources = env_sources(run, logs, environ, 'D1_STORE')
    known = bool(sources)
    store = any(src.get('D1_STORE', '').strip() == '1' for src in sources)
    control = ''
    for src in [environ] + sources:
        if src.get('D1_STORE_CONTROL', '').strip():
            control = src['D1_STORE_CONTROL'].strip(); break
    return known, store, control


def process_alive(pid):
    if os.name == 'nt':  # no /proc, and os.kill(pid, 0) would signal the process: by name, as the .ps1 twin does
        return b'd1-activity-host.exe' in subprocess.run(['tasklist', '/FI', 'IMAGENAME eq d1-activity-host.exe', '/NH'],
                                                         stdin=subprocess.DEVNULL, capture_output=True).stdout
    try:
        os.kill(pid, 0)
    except OSError:
        return False
    return True


class Watcher:
    def __init__(self, run, logs, fx, ah_pid, store=None, control=None, sleep=time.sleep, clock=time.monotonic,
                 alive=None, start_wait=900, taken_wait=120, poll=2, settle=3, mp=None):
        self.run, self.logs, self.fx, self.ah_pid = run, logs, fx, ah_pid
        self.fixed = None if store is None else (True, bool(store), control or '')  # tests pin the mode
        self.mp_fixed = mp
        self.pending_store = deque()
        self.published = {}
        self.next_store = 0
        self.accounts = {}  # connection -> account, from the activity host's `connection N is account` lines
        self.sleep, self.clock = sleep, clock
        self.alive = alive or (lambda: process_alive(ah_pid))
        self.taken_wait, self.poll, self.settle = taken_wait, poll, settle
        self.host_log = os.path.join(logs, 'activity-host.log')
        self.out = os.path.join(logs, 'postgame-watch.log')
        self.start_timeout = clock() + start_wait

    def mode(self):
        """(known, store_on, control), re-read at each use."""
        return self.fixed or store_settings(self.run, self.logs)

    def mp(self):
        return mp_setting(self.run, self.logs) if self.mp_fixed is None else bool(self.mp_fixed)

    def character_of(self, conn):
        """The character SOID (hex text) of the player on `conn`: its account from the host's log, the character
        the responder filed for that account. None if either is not in the logs; never guessed."""
        account = self.accounts.get(conn)
        if account is None:
            return None
        found = None
        try:
            with open(os.path.join(self.logs, 'responder.log'), encoding='utf-8', errors='replace') as f:
                for line in f:
                    line = COLOURS.sub('', line)
                    m = re.search(r'MP: connection #\d+ is .*?, account (0x[0-9a-f]+), in .*?: character (0x[0-9a-f]+)', line)
                    if m and int(m[1], 16) == account:
                        found = m[2]  # the last one: the player's latest sign-on
        except OSError:
            pass
        return found

    def note(self, text):
        with open(self.out, 'a', encoding='utf-8') as f:
            f.write(time.strftime('%H:%M:%S ') + text + '\n')

    def fixture_paths(self):
        post, ch = os.path.join(self.fx, 'postgame'), os.path.join(self.fx, 'characters')
        return {
            'xp0': os.path.join(post, 'profile-active164-xp0.draft.bin'),
            'xp900': os.path.join(post, 'profile-active164-xp900.draft.bin'),
            'owned': os.path.join(post, 'arcadia-profile-xp900-owned.draft.bin'),
            'item': os.path.join(post, 'arcadia-3517-inventory.draft.bin'),
            'rifle': os.path.join(ch, 'grants', 'khvostov-3598.bin'),
            'rifleProf': os.path.join(ch, 'grants', 'profile-tutorial-th.bin'),
        }

    def check_files(self):
        need = {
            'scoreboard': os.path.join(self.fx, 'postgame', 'agr-postgame-scoreboard-arcadia-ratio30.draft.txt'),
            'phase7': os.path.join(self.fx, 'mission', 'agr-postgame-phase7.draft.txt'),
        }
        known, store, control = self.mode()
        self.note(f'watching {self.host_log}')
        if not known:
            self.note('cannot tell whether the store is on; no profile pushed (the lists still publish)')
        elif store:
            if control:
                self.note(f'STORE MODE: D1_STORE=1; profile states go through the store control file {control}, '
                          'no profile-push.bin')
            else:
                self.note('STORE MODE: D1_STORE=1 but no D1_STORE_CONTROL is set; the saved Guardian is left alone and '
                          'no profile state is sent')
        else:
            self.note('PUSH MODE: the store is off; fixture profiles go to profile-push.bin')
        if known and not store:
            need.update(self.fixture_paths())
        for k, p in need.items():
            if k != 'scoreboard' and not os.path.exists(p):
                self.note(f'MISSING {k} : {p}; stopping'); return None
            if any(ch in p for ch in '\r\n\t'):
                self.note(f'path contains a control delimiter: {p}; stopping'); return None
        self.need = {**self.fixture_paths(), **need}
        return need

    def wait_taken(self, path, seconds, what):
        for _ in range(seconds):
            if not os.path.exists(path):
                break
            self.sleep(1)
        if os.path.exists(path):
            self.note(f'{what} NOT taken after {seconds} s')
            return False
        self.note(f'{what} taken')
        return True

    @staticmethod
    def put(src, dst):
        tmp = dst + '.tmp'
        shutil.copyfile(src, tmp); os.replace(tmp, dst)

    @staticmethod
    def write(dst, text):
        tmp = dst + '.tmp'
        with open(tmp, 'w', encoding='ascii') as f:
            f.write(text)
        os.replace(tmp, dst)

    def push_profile(self, file, what, item='', soid=''):
        if item:
            self.put(item, os.path.join(self.run, 'profile-push.item'))
            self.write(os.path.join(self.run, 'profile-push.soid'), soid + '\n')
        target = os.path.join(self.run, 'profile-push.bin')
        self.put(file, target)
        self.wait_taken(target, self.taken_wait, f'profile push ({what})')

    @staticmethod
    def publish_control(control, text):
        """Both readers rename the file to take it. Publish a complete batch only if the slot is free."""
        with tempfile.NamedTemporaryFile('w', encoding='utf-8', newline='\n', dir=os.path.dirname(control)) as tmp:
            tmp.write(text)
            tmp.flush()
            try:
                os.link(tmp.name, control)
            except FileExistsError:
                return False
        return True

    def store_state(self, lines, what, control):
        if not control:
            self.note(f'no store control file: {what} not sent'); return
        # Freeze the character and command order at the cue, including across later sign-ons.
        self.pending_store.append((control, what, lines))

    def mailbox_ready(self, channel):
        """Observe a published batch without blocking the other reader or any new cues."""
        if channel not in self.published:
            return True
        path, what, deadline = self.published[channel]
        if os.path.exists(path):
            if deadline is not None and self.clock() >= deadline:
                self.note(f'{what} NOT taken after {self.taken_wait} s')
                self.published[channel] = (path, what, None)
            return False
        del self.published[channel]
        self.note(f'{what} taken')
        if channel == 'store':
            # Give the responder time to push its profile before the next batch.
            self.next_store = self.clock() + self.settle
        return True

    def flush_store(self):
        if not self.mailbox_ready('store') or not self.pending_store or self.clock() < self.next_store:
            return
        control, what, lines = self.pending_store[0]
        if not self.publish_control(control, '\n'.join(lines) + '\n'):
            return  # another writer owns the file, retry next poll
        self.pending_store.popleft()
        self.published['store'] = (control, f'store commands ({what})', self.clock() + self.taken_wait)
        self.note(f'store control ({what}): ' + '; '.join(lines))

    def state(self, name, character=None, mp=False):
        """One profile state. In a multi-player set (`mp`) the store lines go to `character` alone, or are not sent."""
        known, store, control = self.mode()
        what = {'xp0': 'activity 164, XP 0', 'xp900': 'activity 164, XP 900',
                'owned': 'mission complete, XP 900, Arcadia owned'}[name]
        if not known:
            self.note(f'cannot tell whether the store is on; no profile pushed ({what})'); return
        if store:
            lines = {
                'xp0': [f'activity {ACTIVITY}', 'xp 0'],
                'xp900': ['xp 900'],
                'owned': [f'complete {ACTIVITY}', f'give {ARCADIA_HASH}'],
            }[name]
            if mp:
                if not character:
                    self.note(f'no character known for this connection: {what} not sent'); return
                lines = [f'as {character} {l}' for l in lines]
            self.store_state(lines, what, control)
            return
        fx = self.fixture_paths()
        for k in ('item', 'owned') if name == 'owned' else (name,):
            if not os.path.exists(fx[k]):
                self.note(f'MISSING {k} : {fx[k]}; {what} not pushed'); return
        if name == 'owned':
            self.push_profile(fx['owned'], what, fx['item'], 'd1000000000003f1')
        else:
            self.push_profile(fx[name], what)

    def rifle(self):
        known, store, _ = self.mode()
        if not known:
            self.note('cannot tell whether the store is on; no profile pushed (the Breach rifle)'); return
        if store:
            self.note('the Breach rifle grant is skipped in store mode (no item hash is pinned for it)'); return
        fx = self.fixture_paths()
        self.push_profile(fx['rifleProf'], 'the Breach rifle (skipped by the schedule)', fx['rifle'], 'd100000000000401')
        self.sleep(5)

    def publish_results(self, conn):
        # Send both paths atomically. Only the host knows when a frame has
        # actually been sent. Taking the command file only starts the encoder.
        control = os.path.join(self.run, 'ah-control.txt')
        target = '' if conn is None else f'@{conn}'
        pair = f"postgame{target} 0x4786c0e0 {self.need['scoreboard']}\t{self.need['phase7']}\n"
        if not self.publish_control(control, pair):
            return False
        # Once linked, the host owns this command. A slow take must never
        # cause a second publication after the first file disappears.
        self.published['host'] = (control, 'postgame lists', self.clock() + self.taken_wait)
        return True

    def run_loop(self):
        # This PC on Windows starts the watcher before the boot has made the run's log folder; the settings file is
        # written there before the host's log, so wait for the log before reading either.
        while not os.path.exists(self.host_log):
            if self.clock() > self.start_timeout:
                return 2
            self.sleep(self.poll)
        if self.check_files() is None:
            return 3
        mp = self.mp()
        if mp:
            self.note('D1_MP=1: each connection runs its own stages, with its own store lines and lists')
        fresh = lambda: dict(divide=False, dock=False, zero=False, after=0, quick=False, pending=False, done=False, away=False)
        insts = {}  # connection (None without D1_MP) -> that instance's stages
        seen = False
        pos, carry = 0, ''
        while True:
            is_alive = self.alive()
            lines = []
            if os.path.exists(self.host_log):
                with open(self.host_log, 'rb') as f:
                    f.seek(0, 2); size = f.tell()
                    if size > pos:
                        f.seek(pos); buf = f.read(size - pos); pos += len(buf)
                        text = carry + buf.decode('utf-8', 'replace')
                        cut = text.rfind('\n')
                        if cut >= 0:
                            lines, carry = text[:cut].split('\n'), text[cut + 1:]
                        else:
                            carry = text
            for line in lines:
                line = COLOURS.sub('', line)
                conn = None
                if mp:
                    c = re.search(r'conn\{s=(\d+)', line)
                    if not c:
                        continue
                    conn = int(c[1])
                    acct = re.search(r'connection %d is account (0x[0-9a-f]+)' % conn, line)
                    if acct:
                        self.accounts[conn] = int(acct[1], 16)
                st = insts.setdefault(conn, fresh())
                launched = re.search(r'activity follow: the client launched .* = index (\d+);', line)
                if launched:
                    # An orbit set plays other missions too, and slice sets 96 and 104 are in their worlds as well.
                    st['away'] = int(launched[1]) != ACTIVITY
                    if st['away']:
                        st.update(divide=False, dock=False, zero=False, after=0, quick=False, pending=False, done=False)
                if st['away']:
                    continue
                who = lambda: self.character_of(conn) if mp else None
                if not st['divide'] and re.search(r'client is now in slice set 96\b', line):
                    st['divide'] = True; self.note(f'the Divide{f" (connection {conn})" if mp else ""}')
                    self.state('xp0', who(), mp)
                if not st['dock'] and re.search(r'client is now in slice set 104\b', line):
                    st['dock'] = True; self.note(f'Dock 13{f" (connection {conn})" if mp else ""}')
                    self.state('xp900', who(), mp)
                if 'is exactly zero' in line:
                    if not st['zero']:
                        self.note('the last cohort reads zero' + (f' (connection {conn})' if mp else ''))
                    st['zero'] = True
                elif st['zero'] and re.search(r'mission step \d+ at ', line):
                    st['after'] += 1
                if 'activity 0x6e0dae89 complete' in line:
                    self.note('the schedule completed the mission'); st['quick'] = True
                if ((st['zero'] and st['after'] >= 4) or st['quick']) and not (st['pending'] or st['done']):
                    st['pending'] = True
                    if st['quick']:
                        self.rifle()
                    self.state('owned', who(), mp)
            # Retry each mailbox independently, even without new log lines.
            self.flush_store()
            if self.mailbox_ready('host'):
                for conn, st in insts.items():
                    if st['pending'] and self.publish_results(conn):
                        st.update(pending=False, done=True)
                        self.note('post-game lists requested' + (f' for connection {conn}' if mp else '')
                                  + '; CONTINUE (triangle held about 3 s) leaves for the Tower')
                        break
            if is_alive:
                seen = True
            elif seen:
                self.note('the activity host has stopped'); break
            elif self.clock() > self.start_timeout:
                self.note('the activity host never started'); break
            self.sleep(self.poll)
        if self.pending_store:
            self.note(f'watcher stopped with {len(self.pending_store)} unsent store batches')
        return 0


def main(argv):
    run, logs, fx, ah_pid = argv[0], argv[1], argv[2], int(argv[3])
    return Watcher(run, logs, fx, ah_pid).run_loop()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
