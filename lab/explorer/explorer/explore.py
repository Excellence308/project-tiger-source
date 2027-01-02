# SPDX-License-Identifier: GPL-2.0-or-later
"""Destiny explorer: load into any zone of the game, also the cut ones no activity leads to any more. README.md says how.

    explore.py --app FOLDER            the explorer (EXPLORE.bat starts this; on Linux EXPLORE-LINUX.sh, which finds the folder itself)
    explore.py --app FOLDER --check    try everything out except the game itself, and say what works on this PC
    explore.py --app FOLDER --tidy RUN  wait until the game is closed, then take that session's files away (runs by itself)
    --wayland                          Linux: leave the game's window to Wayland (then only typing works, no keys and no list)
"""
import json, math, os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)              # the release's own Python looks nowhere by itself
sys.dont_write_bytecode = True
import client, overlay, packages, release, worlds      # noqa: E402

LINUX = os.name != 'nt'
if LINUX:
    import linux, overlay_x11                            # noqa: E402
    client.Proc, client.processes, client.environment, client.ask_to_close = linux.Proc, linux.processes, linux.environment, linux.ask_to_close

VERSION = '1.4'
START = 'EXPLORE-LINUX.sh' if LINUX else 'EXPLORE.bat'
PROFILE = 'd1-explorer.env'
# The game checks a signature on the head of every package file (0xD9340, asked for at 0xD6577 when it registers its packages), and a
# changed file cannot carry one: "Problem reading game content". This line lets the check pass (mov al,1 / ret). It goes into a copy
# of the launcher's own game patch, for explorer sessions only. Addresses in that file count from 0x400000.
SIGNATURE = '''  <Metadata Name="Destiny explorer: take the changed package files of this session"
            isEnabled="true" AppVer="01.00" AppElf="eboot.bin" Author="d1-explorer" PatchVer="1.0">
    <PatchList>
      <Line Type="bytes" Address="4D9340" Value="B001C3"/>
    </PatchList>
  </Metadata>
'''
NOTE = 'd1-explorer.txt'
SPEEDS = (4, 10, 25, 60, 150, 400)    # metres a second
# numbers: the cut places 1.., then a hundred for every map with several zones, and one block for the maps with a single zone
SINGLE = 2001


def work_folder():
    if LINUX:
        return os.path.join(linux.data_home(), 'd1-explorer')
    return os.path.join(os.environ.get('LOCALAPPDATA') or os.path.expanduser('~'), 'd1-explorer')


class Log:
    """What happened, beside the start file: no paths, no names, only zones, times and states."""

    def __init__(self, path):
        self.path, self.t0 = path, time.time()
        try:
            if os.path.exists(path):
                os.replace(path, path[:-4] + '-before.log')
        except OSError:
            pass

    def __call__(self, text):
        try:
            with open(self.path, 'a', encoding='utf-8') as f:
                f.write(f'{time.strftime("%H:%M:%S")} +{time.time() - self.t0:7.1f}  {text}\n')
        except OSError:
            pass


class Place:
    def __init__(self, number, title, note, map_name, zone, world, region, via):
        self.number, self.title, self.note, self.map, self.zone, self.world, self.region, self.via = number, title, note, map_name, zone, world, region, via
        self.activity = None

    @property
    def spots(self):
        return self.zone['spots']


def load_atlas():
    with open(os.path.join(HERE, 'atlas.json'), encoding='utf-8') as f:
        atlas = json.load(f)
    # Places to stand in, read out of the game's scenery: {map: {zone: {"spots": [[x, y, z, turn], ...], "box": [...]}}}. They are not in this
    # repository, and nothing here makes them. Without the file the zones that have a start point of their own work, the others are left out.
    extra = {}
    path = os.environ.get('D1_EXPLORER_SPOTS') or os.path.join(work_folder(), 'spots.json')
    if os.path.isfile(path):
        with open(path, encoding='utf-8') as f:
            extra = json.load(f)
    for m, v in atlas['maps'].items():
        for z in v['zones']:
            e = extra.get(m, {}).get(str(z['i']), {})
            z['spots'] = e.get('spots', [])
            if e.get('box'):
                z['box'] = e['box']
    return atlas


def places(atlas, w, made):
    """Every place of the atlas this release can start, with its number, world and slice set. `made`: the changes that are in."""
    changes = {c['id']: c for c in atlas['changes']}
    changed = {c['world'] for c in changes.values()}
    zone = lambda m, i: next((z for z in atlas['maps'][m]['zones'] if z['i'] == i), None)
    out = []

    def region_of(world, map_zone):
        for region, s in sorted(w.slices.get(world, {}).items()):
            if int(s['static_bubble']) == map_zone and w.can_start(world, region):
                return region

    for n, c in enumerate(atlas['cut'], 1):
        z, via, ch = zone(c['map'], c['zone']), c.get('via'), changes.get(c.get('via'))
        if not z or not (z['points'] or z['spots']):
            continue
        way = None
        if ch and via in made:
            region = ch['region'] if ch['kind'] == 'zone' else region_of(ch['world'], c['zone'])
            way = (ch['world'], region) if region is not None and w.can_start(ch['world'], region) else None
        if not way and (not ch or ch['kind'] == 'private'):
            way, via = w.way(c['map'], c['zone'], atlas['maps'][c['map']]['prefer'], changed), None
        if way:
            out.append(Place(n, c['title'], c.get('note', ''), c['map'], z, *way, via))
    k, single = 0, SINGLE
    old = changes.get('old-moon')
    for m, v in atlas['maps'].items():
        one = len(v['zones']) == 1
        if not one:
            k += 1
        for z in v['zones']:
            if one:
                number, single = single, single + 1
            else:
                number = 100 * k + z['i'] + 1
            if not (z['points'] or z['spots']):            # nowhere to stand that we know of
                continue
            way, via = w.way(m, z['i'], v['prefer'], changed), None
            if not way and old and 'old-moon' in made and m == old['map']:
                region = region_of(old['world'], z['i'])
                way, via = (old['world'], region) if region is not None else None, 'old-moon'
            if not way:                                    # a zone only one of the changed descriptors leads to
                c = next((c for c in changes.values() if c['kind'] == 'zone' and c['id'] in made and (c['map'], c['zone']) == (m, z['i'])), None)
                if c and w.can_start(c['world'], c['region']):
                    way, via = (c['world'], c['region']), c['id']
            if way:
                out.append(Place(number, v['title'] if one else f"{v['title'].split(' (')[0]}: {z['name']}", '', m, z, *way, via))
    return out


def give_rows(all_places, rows):
    """One activity row for every different start; places beyond the rows are left out. Returns {activity: (world, slice set)}."""
    by, rows = {}, list(rows)
    for p in all_places:
        key = (p.world, p.region)
        if key not in by and rows:
            by[key] = rows.pop(0)
        p.activity = by.get(key)
    return {a: key for key, a in by.items()}


class Session:
    """The files of one explorer session: made before the start, taken away when the game is closed."""

    def __init__(self, rel, log, work=None):
        self.rel, self.log, self.work = rel, log, work or work_folder()
        self.record = os.path.join(self.work, 'session.json')
        self.profile = os.path.join(rel.launcher, PROFILE)
        self.state = {}

    def load(self):
        try:
            with open(self.record, encoding='utf-8') as f:
                self.state = json.load(f)
        except (OSError, ValueError):
            self.state = {}
        return self.state

    def save(self):
        os.makedirs(self.work, exist_ok=True)
        with open(self.record + '.new', 'w', encoding='utf-8') as f:
            json.dump(self.state, f, indent=1)
        os.replace(self.record + '.new', self.record)

    # -- the changed copies of small game packages -----------------------------------------------------------------------
    def make_changes(self, atlas, w, say, mods=None):
        """Every change of the atlas that works on this PC: into the emulator's mods folder. Returns the ids that are in."""
        mods = mods or self.rel.mods
        files, made, wrong = {}, [], []
        tmp = os.path.join(self.work, 'content')
        os.makedirs(tmp, exist_ok=True)
        try:
            for c in atlas['changes']:
                try:
                    if c['kind'] == 'zone':
                        s = w.slices[c['world']][c['region']]
                        tag, now = int(s['descriptor'], 16), None
                        old = self.rel.content(tag, os.path.join(tmp, 'entry.bin'))
                        now = packages.zone_descriptor(old, c['zone'])
                    else:
                        tag = int(w.worlds[c['world']]['scenario_tag'], 16)
                        old = self.rel.content(tag, os.path.join(tmp, 'entry.bin'))
                        now = packages.scenario_private(old)
                        if c['kind'] == 'map':
                            now = packages.scenario_on_map(now, w.map_of(c['world']), c['map'], int(w.worlds[c['world']]['static_world'], 16))
                    pid, entry = packages.tag_parts(tag)
                    files.setdefault(pid, {})[entry] = now
                    made.append((c['id'], pid))
                except (packages.PackageError, release.ReleaseError, KeyError, OSError, subprocess.SubprocessError) as e:
                    wrong.append((c, str(e)))
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
        placed, bad = {}, {}
        for pid, entries in files.items():
            try:
                src = packages.newest(self.rel.package_folders(), pid)
                data = packages.Package(src).replaced(entries)
                dst = os.path.join(mods, 'packages', os.path.basename(src))
                if os.path.exists(dst) and packages.sha1(dst) not in self.state.get('files', {}).values():
                    raise packages.PackageError('another mod has a changed copy of the same package')
                self.own_folder(os.path.join(mods, 'packages'))
                with open(dst, 'wb') as f:
                    f.write(data)
                placed[dst] = packages.sha1(dst)
                self.state.setdefault('files', {}).update(placed)
                self.save()
            except (packages.PackageError, OSError) as e:
                bad[pid] = str(e)
        if placed:
            note = os.path.join(mods, NOTE)
            with open(note, 'w', encoding='utf-8') as f:
                f.write('The files in packages were put here by the Destiny explorer for one session. They go away by themselves when the game is\n'
                        'closed (or the next time the explorer runs). The game folder itself was not changed. This folder can be deleted at any time\n'
                        'while the game is closed.\n')
            self.state['files'][note] = packages.sha1(note)
            self.save()
        by = {c['id']: c for c in atlas['changes']}
        wrong += [(by[i], bad[pid]) for i, pid in made if pid in bad]
        for c, why in wrong:
            self.log(f'change {c["id"]} left out: {why}')
            say(f'  left out: {c["what"]} ({why})')
        return [i for i, pid in made if pid not in bad]

    def own_folder(self, path):
        """Make a folder and remember which ones were not there before, so that they can go again."""
        new = []
        while path and not os.path.isdir(path):
            new.append(path)
            path = os.path.dirname(path)
        for p in reversed(new):
            os.mkdir(p)
        self.state['folders'] = new + [f for f in self.state.get('folders', []) if f not in new]

    # -- the profile and the settings of the start -----------------------------------------------------------------------
    def include(self):
        return 'session-base.env'

    def make_patch(self, lines):
        """The launcher's own game patch with one line more. Your frame rate setting decides which one, as in a normal start."""
        with open(self.rel.client_patch(self.fps60()), encoding='utf-8') as f:
            text = f.read()
        i = text.rfind('</Patch>')
        if i < 0:
            raise release.ReleaseError('the game patch of this release looks different: the explorer needs an update')
        path = os.path.join(self.work, 'client-patch.xml')
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text[:i] + lines + text[i:])
        return path

    def make_profile(self, tables):
        text = ('# Written by the Destiny explorer for one session; it goes away when the game is closed.\n'
                f'@include {self.include()}\n\n[launch]\n'
                '# the launcher\'s own game patch and one line that lets the game take this session\'s changed package files\n'
                f'CLIENT_PATCH={self.make_patch(SIGNATURE)}\n\n[server]\n'
                '# the release\'s own world tables, with activity rows that lead to the zones of the explorer\n'
                f'?D1_AH_WORLDS={tables}\n?D1_AH_WORLDS_ACTIVITIES=all\n?D1_AH_WORLDS_PRIVATE_START=0\n'
                '# no mission script runs (as in every release)\n?D1_AH_SCRIPTS=\n')
        with open(self.profile, 'w', encoding='utf-8', newline='\r\n') as f:
            f.write(text)
        self.state.setdefault('files', {})[self.profile] = packages.sha1(self.profile)
        self.save()

    @staticmethod
    def own_settings():
        own = os.path.join(release.user_folder(os.environ.get('APPDATA', '')), 'launcher.env')
        if not os.path.isfile(own):
            return []
        with open(own, encoding='utf-8-sig', errors='replace') as f:
            return [l.rstrip('\r\n') for l in f]

    def fps60(self):
        """Does your launcher ask for more than 30 pictures a second? (It has a game patch of its own for that.)"""
        v = ''
        for l in self.own_settings():
            m = re.match(r'\s*D1_LAUNCHER_FPS60\s*=\s*(.*?)\s*$', l)
            v = m.group(1) if m else v
        return v not in ('', '0')

    def make_settings(self):
        """A copy of your launcher settings for this start, with the servers on this PC (yours stay as they are). The frame rate
        switch stays out: with it the launcher's script would put its own game patch in the place of ours, which has it already."""
        out = r'\s*(D1_SERVERS|D1_RELAY_URL|D1_LOCAL_RELAY_URL|D1_LAUNCHER_NATIVE|D1_LAUNCHER_FPS60)\s*='
        lines = [l for l in self.own_settings() if not re.match(out, l)]
        path = os.path.join(self.work, 'launcher.env')
        with open(path, 'w', encoding='utf-8') as f:
            f.write('\n'.join([*lines, 'D1_SERVERS=local', '']))
        return path

    def command(self, run, settings, dry=False):
        return [self.rel.pwsh(), '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', os.path.join(self.rel.launcher, 'Start-D1Session.ps1'),
                '-Session', 'orbit', '-Name', run, '-Settings', settings, '-Profile', self.profile, *(['-DryRun'] if dry else [])]

    def environment(self):
        """What the launcher gives its start script: that it is This PC."""
        env = {k: v for k, v in os.environ.items() if k.upper() not in ('D1_LAUNCHER_PROFILE', 'D1_LAUNCHER_NATIVE', 'D1_LAUNCHER_SERVERS', 'D1_SHADPS4')}
        return dict(env, D1_LAUNCHER_SERVERS='this-pc')

    # -- and away again ------------------------------------------------------------------------------------------------
    def tidy(self):
        """Take away what this session put down: only files that are still exactly the explorer's own."""
        self.load()
        left = {}
        for path, sha in self.state.get('files', {}).items():
            try:
                if os.path.isfile(path) and packages.sha1(path) == sha:
                    os.remove(path)
            except OSError:
                left[path] = sha
        for folder in self.state.get('folders', []):
            try:
                os.rmdir(folder)
            except OSError:
                pass
        for n in ('worlds', 'content'):
            shutil.rmtree(os.path.join(self.work, n), ignore_errors=True)
        for n in ('launcher.env', 'start.log', 'client-patch.xml'):
            try:
                os.remove(os.path.join(self.work, n))
            except OSError:
                pass
        if left:
            self.state = {'files': left}
            self.save()
        elif os.path.exists(self.record):
            os.remove(self.record)
        self.state = {} if not left else self.state
        return not left


if LINUX:
    class Session(linux.Files, Session):
        """The same on Linux, where the release's start script wants some of these files another way."""


def prepare(rel, log, say, session, mods=None):
    """Tables, changed packages and profile of a session. Returns the places that can be reached."""
    atlas = load_atlas()
    w = worlds.Worlds(rel.worlds)
    say('Getting the zones ready (from your own game files) ...')
    made = session.make_changes(atlas, w, say, mods)
    every = places(atlas, w, made)
    picks = give_rows(every, worlds.carriers(w, worlds.busy_rows(rel.app)))
    changes = {c['id']: c for c in atlas['changes']}
    tables = os.path.join(session.work, 'worlds')
    worlds.session_tables(w, picks, tables, {changes[i]['world'] for i in made if changes[i]['kind'] in ('map', 'private')})
    session.make_profile(tables)
    session.state['places'] = {str(p.number): p.activity for p in every if p.activity is not None}
    session.state['made'] = made
    session.save()
    have = [p for p in every if p.activity is not None]
    log(f'{len(made)} of {len(atlas["changes"])} changes in; {len(have)} places on {len(picks)} activity rows; {len(every) - len(have)} without a row')
    say(f'  {len(have)} places are ready, {sum(1 for p in have if p.number < 100)} of them cut or unfinished ones.')
    return atlas, w, have


SETUP = ('  How to fix it: start Play-Linux.sh, choose This PC, press Play and let it do its one-time setup.\n'
         '  When the game has shown its first picture, close it. README.md says more.') if LINUX else (
         '  How to fix it, once:\n'
         '    1. Open Project Tiger (Destiny.exe), choose This PC and press Play.\n'
         '    2. If it says that something is not set up: open Setup there, press "Set up everything" (Windows asks for permission\n'
         '       once) and press Play again.\n'
         '    3. When the game has shown its first picture, close it and start the explorer.\n'
         '  README.md says more.')


def ready(session, settings, say, log, ask=False):
    """Is Project Tiger set up for the servers on this PC? Says what is missing. True when nothing is known to stand in the way.
    On Linux with `ask`: what the release's own script can do about it is done here, once you agree."""
    try:
        missing = session.rel.not_ready(settings)
    except (OSError, subprocess.SubprocessError) as e:
        log(f'the setup check could not be asked: {type(e).__name__}')
        return True
    if missing is None:
        log('the release has no setup check')
        return True
    if not missing:
        return True
    log('not set up: ' + ', '.join(m[0] for m in missing))
    say('\nProject Tiger is not ready for the servers on this PC:')
    for words in dict.fromkeys(m[1] + (f': {m[2]}' if LINUX and m[2] else '') for m in missing):
        say(f'  * {words}')
    if LINUX and ask and session.rel.put_right(missing, say):
        log('set up from here')
        return ready(session, settings, say, log)
    say(SETUP)
    return False


def why_not(session, settings):
    """The launcher script's own dry run starts nothing and names what is missing. (On Linux: the last words of the start itself.)"""
    if LINUX:
        return 1, '', session.reasons()
    r = subprocess.run(session.command('explorer-check', settings, dry=True), capture_output=True, env=session.environment(), cwd=session.rel.app,
                       creationflags=release.NO_WINDOW if os.name == 'nt' else 0, timeout=240)
    text = re.sub(r'\x1b\[[0-9;]*m', '', (r.stdout + b'\n' + r.stderr).decode('utf-8', 'replace'))
    bad = [l.strip() for l in text.splitlines() if re.search(r'^\s*- |NOT READY|is in \[|missing|not found|MISSING|Exception|throw', l)]
    return r.returncode, text, bad


# -- your Guardian, and a game the launcher has started ----------------------------------------------------------------------------
def answer(text, possible):
    """What you typed, one of `possible`; the first one when you just press Enter (or when nobody can type)."""
    while True:
        try:
            t = input(text).strip().lower()
        except EOFError:
            t = ''
        if t[:1] in possible or not t:
            return t[:1] or possible[0]


def whose_guardian(rel, log):
    there = rel.has_guardian()
    log(f'a Guardian is there: {"yes" if there else "no"}')
    print('You play with your Guardian on This PC.' if there else 'There is no Guardian on This PC yet: the game lets you make one and begins with its\n'
          'first mission, as always. The explorer can take you places as soon as you are in orbit.')


def ours(session):
    """Is the running game the one of the last explorer start? Its servers read the explorer's tables. (A note about a start is not enough: it
    stays behind when the PC went off, and the launcher may have started a game since.)"""
    if not session.state.get('run'):
        return False
    tables = [client.environment(pid).get('D1_AH_WORLDS') for pid in client.running(('d1-activity-host',))]
    return bool(tables) and all(t is None or os.path.normcase(t).startswith(os.path.normcase(session.work)) for t in tables)


def take_over(rel, log):
    """A game is running that the launcher started. The explorer's files have to be there from the first moment, so it has to start the game
    itself: closes it, if you agree. False: leave it alone."""
    env = {}
    for pid in client.running(('d1-responder', 'd1-activity-host')):
        env = env or client.environment(pid)
    log('a game runs that the explorer did not start' + ('' if env else ', not on this PC\'s servers'))
    print('The game is already running, started by the launcher'
          + ('.' if env else ' on the project\'s servers. The explorer needs the servers on this PC.')
          + '\nThe explorer has to start the game itself, because its files must be there from the beginning.'
          + (' It starts it\nthe same way, with the same Guardian.' if env else ''))
    if answer('Close the game now and start it again with the explorer? y or n, then Enter: ', 'ny') != 'y':
        print('Nothing was changed. You can close the game yourself and start the explorer then.')
        return False
    print('Closing the game ...' if client.ask_to_close(rel) else 'The explorer cannot close it. Please close the game yourself; it goes on from here by itself.')
    if not wait_closed(30, seen=True, most=180):
        print('The game (or its servers) is still running. Close it, wait half a minute and start the explorer again.')
        return False
    print('It is closed.')
    return True


# -- the window ------------------------------------------------------------------------------------------------------------------
class Console:
    """Lines may come at any time while you type: what you have typed so far is drawn again below them."""
    PROMPT = '> '

    def __init__(self):
        self.typed = ''
        try:
            import ctypes, msvcrt
            self.keys = msvcrt
            # a click into the window must not stop the explorer (Windows' "quick edit" holds a program while text is marked)
            k, mode = ctypes.WinDLL('kernel32'), ctypes.c_uint()
            k.GetStdHandle.restype = ctypes.c_void_p
            h = ctypes.c_void_p(k.GetStdHandle(-10))
            if k.GetConsoleMode(h, ctypes.byref(mode)):
                k.SetConsoleMode(h, (mode.value & ~0x40) | 0x80)
        except (ImportError, OSError):
            self.keys = self.keys if hasattr(self, 'keys') else linux.Keys() if LINUX else None

    def say(self, *lines):
        sys.stdout.write('\r' + ' ' * (len(self.PROMPT) + len(self.typed)) + '\r')
        for l in lines:
            sys.stdout.write(l + '\n')
        sys.stdout.write(self.PROMPT + self.typed)
        sys.stdout.flush()

    def poll(self):
        """A finished line, or None."""
        while self.keys and self.keys.kbhit():
            c = self.keys.getwch()
            if c in '\x00\xe0':
                self.keys.getwch()
            elif c == '\x03':
                raise KeyboardInterrupt
            elif c == '\r':
                line, self.typed = self.typed.strip(), ''
                sys.stdout.write('\n')
                return line
            elif c == '\b':
                if self.typed:
                    self.typed = self.typed[:-1]
                    sys.stdout.write('\b \b')
            elif c.isprintable() and len(self.typed) < 60:
                self.typed += c
                sys.stdout.write(c)
            sys.stdout.flush()


HELP = '''
  Type here                                   In the game (keyboard)
    a number     go to that place               Delete     the list of places, right in the game
    a word       look for places                Home       fly on / off (stick or WASD where you look,
    list         the cut places again                      jump = up, crouch = down)
    maps         all maps                       Page Up    fly faster        Page Down  slower
    where        where you are now              End        jump to the next spot of this zone
    orbit        back to orbit                  Insert     remember this spot (End visits it too)
    quit         close the explorer

  Places load from orbit. If you are somewhere else already, the explorer takes you there through orbit.
'''


class Menu:
    """The list of places inside the game: a page for the cut places, one for every map, one for the maps with a single zone."""
    ROWS = 14
    FOOT = 'Up / Down  choose      Left / Right  other map      Enter  go there      Delete  close'

    def __init__(self, have, maps):
        self.pages = [('Cut and unfinished places', [p for p in have if p.number < 100])]
        self.pages += [(v['title'].split(' (')[0], [p for p in have if p.map == m and 100 <= p.number < SINGLE]) for m, v in maps.items()]
        self.pages += [('Crucible and single maps', [p for p in have if p.number >= SINGLE])]
        self.pages = [(t, ps) for t, ps in self.pages if ps]
        self.page = self.row = self.top = 0
        self.typed, self.open = '', False

    def find(self, number):
        return next(((i, k) for i, (_, ps) in enumerate(self.pages) for k, p in enumerate(ps) if p.number == number), None)

    def key(self, name):
        """One key of the list. Returns the place to go to, once Enter was pressed on one."""
        ps = self.pages[self.page][1]
        if name.isdigit() or name == 'back':
            self.typed = self.typed[:-1] if name == 'back' else (self.typed + name)[-4:]
            at = self.find(int(self.typed)) if self.typed else None
            if at:
                self.page, self.row = at
        elif name == 'enter':
            if self.typed and not self.find(int(self.typed)):
                return None
            self.typed, self.open = '', False
            return ps[self.row]
        else:
            self.typed = ''
            if name in ('left', 'right'):
                self.page, self.row = (self.page + (1 if name == 'right' else -1)) % len(self.pages), 0
            elif name in ('up', 'down'):
                self.row = (self.row + (1 if name == 'down' else -1)) % len(ps)
            elif name in ('pageup', 'pagedown'):
                self.row = max(0, min(len(ps) - 1, self.row + (self.ROWS - 1) * (1 if name == 'pagedown' else -1)))
            elif name == 'close':
                self.open = False
        return None

    def content(self, state):
        """What the window over the game shows (overlay.Overlay.sheet_is)."""
        if not self.open:
            return None
        title, ps = self.pages[self.page]
        self.top = max(0, min(max(self.top, self.row - self.ROWS + 1), self.row, max(0, len(ps) - self.ROWS)))
        rows = [(p.number, p.title if p.number < 100 or p.number >= SINGLE else p.zone['name'], 'on foot' if p.zone['points'] else 'floating')
                for p in ps[self.top:self.top + self.ROWS]]
        first = {'orbit': 'It loads as soon as you press Enter.', 'start': 'It loads as soon as you are in orbit.', 'loading': 'It loads as soon as you are in orbit.'} \
            .get(state, 'It takes you there through orbit, by itself.')
        if self.typed and not self.find(int(self.typed)):
            first = f'There is no place {self.typed}.'
        more = f'   {self.top + 1} - {self.top + len(rows)} of {len(ps)}' if len(ps) > self.ROWS else ''
        return {'title': title + more, 'number': f'number: {self.typed}_' if self.typed else 'or type a number', 'typed': bool(self.typed), 'rows': rows,
                'pick': self.row - self.top, 'foot': [first, self.FOOT], 'lines': self.ROWS}


class Explorer:
    def __init__(self, rel, log, session, atlas, have, w):
        self.rel, self.log, self.session, self.atlas, self.w = rel, log, session, atlas, w
        self.have = {p.number: p for p in have}
        self.con, self.game = Console(), None
        self.lay = overlay.Overlay() if not LINUX else overlay_x11.Overlay() if session.x11 else linux.NoOverlay()
        self.say = self.con.say
        self.want, self.sent, self.here = None, None, None    # the place waiting for orbit; the one sent (place, time); the one we are in
        self.state, self.orbit_since, self.next_look = 'start', 0.0, 0.0
        self.flying, self.speed, self.ticks, self.spot = False, 1, None, -1
        self.down, self.added, self.told, self.number = set(), 0, set(), None
        self.began, self.gone = time.monotonic(), 0
        self.menu = Menu(have, atlas['maps'])
        self.own_file = os.path.join(session.work, 'my-spots.json')
        try:
            with open(self.own_file, encoding='utf-8') as f:
                self.own = json.load(f)
        except (OSError, ValueError):
            self.own = {}

    # -- lists -------------------------------------------------------------------------------------------------------------
    def list_cut(self):
        out = ['', '  CUT AND UNFINISHED PLACES']
        for p in self.have.values():
            if p.number < 100:
                out.append(f'  {p.number:4}  {p.title:<44} {p.note}')
        gone = sum(1 for c in self.atlas['cut'] for z in self.atlas['maps'][c['map']]['zones'] if z['i'] == c['zone'] and not (z['points'] or z['spots']))
        if gone:
            out += ['', f'  {gone} more have no start point of their own. They need a file of places to stand in (spots.json, README.md).']
        self.say(*out, '', '  Type a number and press Enter. "maps" shows every map of the game, "help" the keys.')

    def list_maps(self):
        out, line, arenas = ['', '  ALL MAPS (type a name to see its zones)'], '   ', 0
        names = []
        for m, v in self.atlas['maps'].items():
            n = sum(1 for p in self.have.values() if p.map == m and p.number >= 100)
            if n and v['title'].startswith('Crucible: '):
                arenas += 1
            elif n:
                names.append(v['title'] + (f' [{n} zones]' if n > 1 else ''))
        for item in names + ([f'Crucible [{arenas} maps]'] if arenas else []):
            if len(line) + len(item) > 110:
                out.append(line)
                line = '   '
            line += f' {item},'
        self.say(*out, line.rstrip(','))

    def find(self, text):
        t = text.lower()
        maps = [m for m, v in self.atlas['maps'].items() if t == m or v['title'].lower().split(' (')[0] == t]
        hit = [p for p in self.have.values() if (p.map in maps if maps else t in p.title.lower() or t in self.atlas['maps'][p.map]['title'].lower())]
        if not hit:
            return self.say(f'  Nothing called "{text}". "maps" shows all maps.')
        self.say('', *(f'  {p.number:4}  {p.title:<44} {p.note}' for p in hit[:60]), *(['  ... and more'] if len(hit) > 60 else []))

    # -- going there -------------------------------------------------------------------------------------------------------
    def choose(self, number):
        p = self.have.get(number)
        if not p:
            return self.say(f'  There is no place {number}.')
        self.want = p
        self.log(f'chosen {p.number} {p.title} ({p.world} slice set {p.region}, activity {p.activity})')
        if self.state == 'orbit':
            self.tell(f'Loading {p.title} ...')
        elif self.state in ('start', 'loading'):
            self.tell(f'{p.title}: loads as soon as you are in orbit')
        elif self.to_orbit():
            self.tell(f'Through orbit to {p.title} ...', 12)
        else:
            self.tell(f'{p.title}: go to orbit in the game, then it loads by itself')

    def to_orbit(self):
        try:
            self.game.recall()
        except client.GameError as e:
            self.log(f'no way to orbit: {e}')
            return False
        self.log('back to orbit')
        return True

    def tell(self, text, seconds=5):
        self.say('  ' + text)
        self.lay.show(text, seconds)

    def scenario_of(self, p):
        return int(self.w.worlds[p.world]['scenario_tag'], 16)

    def step(self):
        """Look at the game once: about twenty times a second."""
        now = time.monotonic()
        g = self.game
        if g is None:
            if now < self.next_look:
                return True
            self.next_look = now + 1.0
            self.game = g = client.Client.find(self.rel.shad_log)
            if g:
                self.log('the game is there')
            self.gone = 0 if g or client.Client.why != 'closed' else self.gone + 1
            if self.gone > 10:
                self.log('the game was closed while it was starting')
                return False
            if LINUX and client.Client.shut and 'shut' not in self.told:
                self.told.add('shut')
                self.log(client.Client.why)
                self.say(f'  {client.Client.why}.', '  To allow it until the next restart of the PC, type this in another terminal; it goes on by itself then:',
                         '      sudo sysctl kernel.yama.ptrace_scope=0')
            if not g and now - self.began > 600 and 'lost' not in self.told:
                self.told.add('lost')
                self.log(f'not found in ten minutes: {client.Client.why}')
                self.say(f'  The game runs, but the explorer does not find its way into it: {client.Client.why}.')
            return True
        if not g.p.alive():
            self.log('the game is closed')
            return False
        try:
            self.look(g, now)
        except client.GameError as e:
            if str(e) not in self.told:
                self.told.add(str(e))
                self.log(f'({e})')
        return True

    def look(self, g, now):
        seen = None
        if g.block:
            g.beat()
            seen = g.seen()
            if self.ticks is None or seen['time'] - self.ticks[1] > 1.0:
                if self.ticks and seen['ticks'] != self.ticks[0]:
                    self.rate = (seen['ticks'] - self.ticks[0]) / (seen['time'] - self.ticks[1])
                    if self.flying:
                        g.fly(True, self.metres())
                self.ticks = (seen['ticks'], seen['time'])
        body = seen['state'] != 0 if seen else g.in_world()
        n = g.state()
        if n != self.number:
            self.number = n
            self.log(f'the game: {g.state_name(n) if n >= 0 else "no state"}')
        if n == client.ORBIT:
            self.orbit(g, now)
        elif n == client.IN_WORLD and body:
            if self.state == 'dead' and self.here:
                self.state = 'world'
                self.log('back in the world' + (f' at {[round(v, 1) for v in seen["at"]]}' if seen else ''))
            elif self.state != 'world':
                self.arrive(g, g.scenario(), seen)
        else:
            if self.state == 'world' and n == client.IN_WORLD:
                self.log('no body in the world')            # a death: he comes back to the same place
                self.state = 'dead'
            elif n != client.IN_WORLD:
                if self.state == 'world' or self.state == 'dead':
                    self.here = None
                self.state = 'loading' if self.sent else 'start' if self.state == 'start' else 'loading'
            if self.sent:
                self.loading(g, now, g.scenario())
        p = self.sent[0] if self.sent else self.here
        if p and not p.zone['points'] and n != client.ORBIT and g.scenario() == self.scenario_of(p):
            self.start_point(g, p)                         # the list is emptied with every change of the world: look again and again

    def hang_in(self, g):
        """The lines for flying go in once the game stands in orbit (or in a world): not while it is still starting."""
        if g.block or 'flight' in self.told:
            return
        self.told.add('flight')
        try:
            g.install()
            self.log('the flight is in')
        except (client.GameError, OSError, ValueError) as e:
            self.log(f'no flight: {e}')
            self.say(f'  Flying is not possible this time: {e}. Everything else works.')

    def orbit(self, g, now):
        if self.state != 'orbit':
            self.state, self.orbit_since, self.here = 'orbit', now, None
        if now - self.orbit_since > 2:
            self.hang_in(g)
        if self.sent and now - self.sent[1] > 45:
            self.log(f'{self.sent[0].title}: back in orbit without arriving')
            self.tell(f'{self.sent[0].title} did not load: you are back in orbit.', 10)
            self.sent = None
        if self.want is None and not self.sent and 'orbit' not in self.told:
            self.told.add('orbit')
            self.tell('You are in orbit. Close all menus and press Delete: that opens the list of places.' if not self.lay.why else
                      'You are in orbit. Type the number of a place here.', 15)
        if self.want and now - self.orbit_since > (3 if 'orbit-once' in self.told else 8):
            self.told.add('orbit-once')
            self.send(g, now)

    def loading(self, g, now, scenario):
        p, t = self.sent
        if now - t > 240 and 'slow' not in self.told:
            self.told.add('slow')
            self.log(f'{p.title}: nothing after four minutes (scenario {scenario and hex(scenario)}, wanted {self.scenario_of(p):#x})')
            self.tell(f'{p.title} does not seem to load. Go back to orbit, or close the game and try another one.', 12)

    def send(self, g, now):
        p, self.want = self.want, None
        try:
            if g.block:
                g.off()
                self.flying = False
            g.launch(p.activity)
        except client.GameError as e:
            self.want, self.orbit_since = p, now       # not ready yet: again in a few seconds
            if str(e) not in self.told:
                self.told.add(str(e))
                self.log(f'not sent yet: {e}')
            return
        self.sent, self.added = (p, now), 0
        self.told.discard('slow')
        self.log(f'sent to {p.number} {p.title}')
        self.tell(f'Loading {p.title} ...', 10)
        if not p.zone['points'] and g.block:           # nowhere to stand for certain: arrive hovering
            self.flying, self.speed = True, 1
            g.fly(True, self.metres())

    def start_point(self, g, p):
        s = p.spots[0]
        turn = math.radians(s[3]) if len(s) > 3 else 0.0
        if g.add_spawn((s[0], s[1], s[2] + 0.2), (0.0, 0.0, math.sin(turn / 2), math.cos(turn / 2))):
            self.added += 1
            if self.added <= 3:
                self.log(f'start point added at {s[:3]} ({len(g.spawn_points())} in the list)')

    def arrive(self, g, scenario, seen):
        self.hang_in(g)
        p = self.sent[0] if self.sent else None
        self.state, self.spot = 'world', 0
        at = [round(v, 1) for v in seen['at']] if seen else None
        if p and scenario == self.scenario_of(p):
            self.here = p
            self.log(f'in the world: {p.title}, {time.monotonic() - self.sent[1]:.0f} s after the start, at {at}')
            if self.lay.why:
                how = 'you hover here (type fly to walk, next for the next spot)' if self.flying else 'type fly to fly, next for the next spot'
            else:
                how = 'you hover here: Home = walk, End = next spot, Delete = list' if self.flying else 'Home = fly, End = next spot, Delete = list'
            self.tell(f'{p.title}: {how}', 10)
        else:
            self.here = None
            self.log(f'in the world, not by the explorer (scenario {scenario and hex(scenario)}) at {at}')
        self.sent = None

    # -- flying and spots ----------------------------------------------------------------------------------------------------
    rate = 60.0

    def metres(self):
        return SPEEDS[self.speed] / max(20.0, min(240.0, self.rate))

    def zone_now(self, at):
        """The atlas zone around a place on this map: the smallest outline box that holds it, else the one we loaded."""
        best = None
        for z in self.atlas['maps'][self.here.map]['zones']:
            b = z.get('box')
            if b and all(b[i] <= at[i] <= b[i + 3] for i in range(3)):
                size = (b[3] - b[0]) * (b[4] - b[1]) * (b[5] - b[2])
                if best is None or size < best[0]:
                    best = (size, z)
        return best[1] if best else self.here.zone

    def key(self, name):
        g = self.game
        if not g or not g.block:
            return
        if self.state != 'world':
            return
        if name == 'fly':
            self.flying = not self.flying
            g.fly(self.flying, self.metres())
            self.log(f'fly {"on" if self.flying else "off"}')
            self.tell(f'Flying, {SPEEDS[self.speed]} m/s' if self.flying else 'Walking')
        elif name in ('faster', 'slower'):
            self.speed = max(0, min(len(SPEEDS) - 1, self.speed + (1 if name == 'faster' else -1)))
            if self.flying:
                g.fly(True, self.metres())
            self.tell(f'{SPEEDS[self.speed]} m/s' + ('' if self.flying else ' (Home = fly)'))
        elif name in ('next', 'remember') and self.here is None:
            self.tell('Spots work in places the explorer took you to')
        elif name == 'next':
            at = g.seen()['at']
            z = self.zone_now(at)
            spots = [s[:3] for s in z['spots']] + self.own.get(f'{self.here.map}/{z["i"]}', [])
            if not spots:
                self.tell('No spots known here. Fly to one and remember it')
                return
            self.spot = (self.spot + 1) % len(spots)
            if len(spots) > 1 and math.dist(spots[self.spot], at) < 3:
                self.spot = (self.spot + 1) % len(spots)
            s = spots[self.spot]
            if not z['points'] and not self.flying and self.spot < len(z['spots']):
                self.flying = True
                g.fly(True, self.metres())
            g.go((s[0], s[1], s[2] + 0.3))
            self.log(f'spot {self.spot + 1} of {len(spots)} in zone {z["i"]}: {s}')
            self.tell(f'Spot {self.spot + 1} of {len(spots)}')
        elif name == 'remember':
            at = [round(v, 1) for v in g.seen()['at']]
            z = self.zone_now(at)
            self.own.setdefault(f'{self.here.map}/{z["i"]}', []).append(at)
            with open(self.own_file, 'w', encoding='utf-8') as f:
                json.dump(self.own, f)
            self.log(f'remembered {at} in zone {z["i"]}')
            self.tell('Remembered. End visits it too')

    KEYS = {0x24: 'fly', 0x21: 'faster', 0x22: 'slower', 0x23: 'next', 0x2D: 'remember', 0x2E: 'menu'}

    def hot_keys(self):
        """Home, Page Up/Down, End, Insert and Delete, while the game's window is in front; and the keys of the list."""
        if not self.game or not self.lay.in_front(self.game.p.pid):
            self.down.clear()
            return
        for code, name in self.KEYS.items():
            if self.lay.pressed(code):
                if code not in self.down:
                    self.down.add(code)
                    if name == 'menu':
                        self.menu.open, self.menu.typed = not self.menu.open, ''
                    elif not self.menu.open:
                        self.key(name)
            else:
                self.down.discard(code)
        for name in self.lay.keys():
            p = self.menu.key(name) if self.menu.open else None
            if p:
                self.choose(p.number)
        self.lay.sheet_is(self.menu.content(self.state))

    # -- typed lines -----------------------------------------------------------------------------------------------------------
    def typed(self, line):
        """False: close the explorer."""
        t = line.lower()
        if not t:
            return True
        if t.isdigit():
            self.choose(int(t))
        elif t in ('quit', 'exit', 'q'):
            return False
        elif t in ('help', 'keys', '?'):
            self.say(HELP)
        elif t in ('list', 'cut'):
            self.list_cut()
        elif t == 'maps':
            self.list_maps()
        elif t in ('fly', 'next', 'faster', 'slower', 'remember'):
            self.key(t)
        elif t == 'orbit':
            self.want = None
            if self.state not in ('world', 'dead'):
                self.say('  You are not in a place.')
            else:
                self.tell('Back to orbit ...' if self.to_orbit() else 'Go to orbit in the game, the normal way')
        elif t == 'where':
            s = self.game.seen() if self.game and self.game.block else None
            if self.state == 'world' and s:
                name = f'{self.here.title}, zone {self.zone_now(s["at"])["i"]}' if self.here else 'a place the explorer did not load'
                self.say(f'  {name}, at {", ".join(f"{v:.0f}" for v in s["at"])}')
            else:
                self.say({'orbit': '  In orbit.', 'loading': '  Loading.', 'start': '  Not in orbit yet.', 'dead': '  Waiting to come back.'}.get(self.state, '  In the world.'))
        else:
            self.find(line)
        return True

    def run(self):
        self.list_cut()
        if self.lay.why:
            self.log(f'no keys and no list in the game: {self.lay.why}')
            self.say(f'  The keys and the list in the game do not work this time ({self.lay.why}). Typing here does everything: "help".')
        try:
            while self.step():
                self.hot_keys()
                self.lay.pump()
                line = self.con.poll()
                if line is not None and not self.typed(line):
                    return 'quit'
                time.sleep(0.05 if self.state != 'world' else 0.03)
            return 'closed'
        except KeyboardInterrupt:
            return 'quit'
        finally:
            self.lay.close()
            if self.game:
                try:
                    if self.game.p.alive():
                        self.game.remove()
                except client.GameError as e:
                    self.log(f'taking the flight off again: {e}')
                self.game.p.close()


def the_release(app):
    return linux.Release(app) if LINUX else release.Release(app)


def no_paths(line):
    return re.sub(r'(?<![\w.])/[^\s/]+/\S+' if LINUX else r'[A-Za-z]:\\\S+', '<path>', line)


def tidy_later(app, run):
    """A helper without a window: it waits until the game is closed and then takes the files of this session away."""
    rel = the_release(app)
    exe = rel.python(windowless=True) or sys.executable
    flags = 0x08000000 | 0x00000200 if os.name == 'nt' else 0       # no window, a group of its own
    subprocess.Popen([exe, os.path.join(HERE, 'explore.py'), '--app', app, '--tidy', run], creationflags=flags, close_fds=True, start_new_session=LINUX,
                     stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def read_line(path):
    try:
        with open(path, encoding='utf-8') as f:
            return f.readline().strip()
    except OSError:
        return ''


def wait_closed(first=1200, seen=False, most=None):
    """Until the emulator and the servers are gone (and have been there at all, at most `first` seconds long; `seen`: they have).
    False when they are still there after `most` seconds."""
    t0, gone = time.monotonic(), 0
    while True:
        up = bool(client.running())
        seen, gone = seen or up, 0 if up else gone + 1
        if gone >= 4 and (seen or time.monotonic() - t0 > first):
            return True
        if most and time.monotonic() - t0 > most:
            return False
        time.sleep(3)


def check(rel, log):
    """Everything but the game itself, in a folder of its own; nothing goes near the game or its mods folder."""
    print(f'{rel.name}\ngame packages: {len(os.listdir(rel.package_folders()[0]))} files; update folder: {"yes" if rel.updates else "no"}')
    work = os.path.join(work_folder(), 'check')
    session = Session(rel, log, work)
    try:
        atlas, w, have = prepare(rel, log, print, session, mods=os.path.join(work, 'mods'))
        for f in session.state.get('files', {}):
            if f.endswith('.pkg'):
                p = packages.Package(f)
                print(f'  {os.path.basename(f)}: patch {p.patch}, {len(p.raw)} bytes, reads back')
        settings = session.make_settings()
        fine = ready(session, settings, print, log)
        print('Project Tiger is set up for the servers on this PC: ' + ('yes' if fine else 'NO (see above)'))
        print('a Guardian on This PC: ' + ('yes' if rel.has_guardian() else 'not yet'))
        if LINUX:
            rows = session.dry_run()
            for what, well in rows:
                print(f'  {what}: ' + ('yes' if well else 'NO'))
            good = fine and all(well for _, well in rows)
            print(f'\nAll good: {START} can start the game.' if good else '\nNot ready yet, see above.')
            return good
        code, text, bad = why_not(session, settings)
        ours = [l for l in text.splitlines() if 'D1_AH_WORLDS=' in l or 'D1_AH_WORLDS ' in l]
        print(f'the launcher\'s dry run ended with {code}' + ('' if code == 0 else ': ' + '; '.join(bad[:6])))
        patch = any('client-patch.xml' in l and 'd1-explorer' in l for l in text.splitlines())
        print('  uses the explorer\'s tables: ' + ('yes' if any('d1-explorer' in l for l in ours) else 'NO'))
        print('  uses the explorer\'s game patch: ' + ('yes' if patch else 'NO'))
        good = fine and code == 0 and patch and any('d1-explorer' in l for l in ours)
        print(f'\nAll good: {START} can start the game.' if good else '\nNot ready yet, see above.')
        return good
    finally:
        session.tidy()
        shutil.rmtree(work, ignore_errors=True)


def main():
    args = sys.argv[1:]
    app = args[args.index('--app') + 1] if '--app' in args else linux.find_app()
    app = linux.app_in(app) or app if LINUX else app
    rel = the_release(app)
    if '--tidy' in args:
        wait_closed()
        old = Session(rel, lambda t: None)
        if old.load().get('run') == args[args.index('--tidy') + 1]:      # a newer session looks after itself
            old.tidy()
        return 0
    beside = os.path.dirname(HERE)
    log = Log(os.path.join(beside if os.access(beside, os.W_OK) else work_folder(), 'explorer.log'))
    log(f'explorer {VERSION}, {rel.name}')
    if '--check' in args:
        return 0 if check(rel, log) else 1
    print(f'Destiny explorer {VERSION}    {rel.name}\n')
    session = Session(rel, log)
    session.load()
    if LINUX:
        if os.geteuid() == 0:
            print('Start the explorer as yourself, not as root or with sudo: it has to find your game and your settings.')
            return 1
        session.x11 = '--wayland' not in args
        linux.stay_parent()
    if client.running() and not ours(session) and not take_over(rel, log):
        return 1
    if client.running():
        if LINUX and not client.Client.find(rel.shad_log):
            print(f'The game of the last explorer start is still running, but the explorer cannot go on with it: {client.Client.why}.\n'
                  + ('Only the program that started a game may do that. Close the game, then start the explorer again.' if client.Client.shut else ''))
            return 1
        print('The game of the last explorer start is still running: going on with it.')
        atlas, w = load_atlas(), worlds.Worlds(rel.worlds)
        have = places(atlas, w, session.state.get('made', []))
        rows = session.state.get('places', {})
        for p in have:
            p.activity = rows.get(str(p.number))
        have = [p for p in have if p.activity is not None]
    else:
        if session.state and not session.tidy():
            print('Files of the last session are still in use. Wait a moment and start the explorer again.')
            return 1
        rel.loc                                    # where the game is; says so when it is not set up yet
        os.makedirs(session.work, exist_ok=True)
        whose_guardian(rel, log)
        settings = session.make_settings()
        known = os.path.join(session.work, 'ready.txt')          # this release has started from this folder before: no need to ask again
        if LINUX or read_line(known) != f'{rel.name} | {rel.app}':      # Linux: its network is gone after every restart of the PC
            print('Checking that Project Tiger is set up ...' if LINUX else 'First start with this release: checking that Project Tiger is set up for it ...')
            if not ready(session, settings, print, log, ask=True):
                session.tidy()
                return 1
            if LINUX:
                settings = session.make_settings()               # what was set up just now belongs into it
        atlas, w, have = prepare(rel, log, print, session)
        run = 'explorer-' + time.strftime('%Y%m%d-%H%M%S')
        session.state['run'] = run
        session.save()
        if LINUX:
            session.make_ready()
        print('Starting the servers and the game ...')
        with open(os.path.join(session.work, 'start.log'), 'wb') as out:
            starter = subprocess.Popen(session.command(run, settings), cwd=rel.app, env=session.environment(), stdin=subprocess.DEVNULL, stdout=out,
                                       stderr=subprocess.STDOUT, creationflags=release.NO_WINDOW if os.name == 'nt' else 0, start_new_session=LINUX)
        tidy_later(app, run)
        t0 = time.monotonic()
        while not client.running(('shadps4',)):
            code = starter.poll()
            if code not in (None, 0) or LINUX and code == 0 or time.monotonic() - t0 > (2000 if LINUX else 900):
                log(f'the start ended with {code}')
                print('\nThe game did not start.')
                try:
                    for l in why_not(session, settings)[2][:10]:
                        print('  ' + l)
                        log('  ' + no_paths(l))
                except (OSError, subprocess.SubprocessError) as e:
                    log(f'no reason found: {e}')
                if ready(session, settings, print, log):
                    print(f'Does This PC work when you start it with the launcher ({rel.STARTER})? If not, try that first.')
                if not client.running():
                    session.tidy()
                return 1
            time.sleep(1)
        log(f'the emulator is up after {time.monotonic() - t0:.0f} s')
        with open(known, 'w', encoding='utf-8') as f:
            f.write(f'{rel.name} | {rel.app}\n')
        print('The game is starting. Its window can stay empty for five minutes: that is normal.\n'
              'Then choose your Guardian as always and wait in orbit. You can already type a number here.')
    e = Explorer(rel, log, session, atlas, have, w)
    how = e.run()
    if how == 'quit' and client.running():
        print('\nThe explorer is closed; the game goes on. Its files are taken away when you close the game.'
              + (' To explore again, close the game first.' if LINUX else ''))
    else:
        print('\nThe game is closed. Taking the session\'s files away ...')
        wait_closed(30, seen=True)
        print('Done.' if session.tidy() else 'Some files are still in use; they go away the next time the explorer runs.')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (release.ReleaseError, worlds.TableError, packages.PackageError) as e:
        print(f'\n{e}')
        sys.exit(1)
