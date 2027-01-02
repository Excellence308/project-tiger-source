# SPDX-License-Identifier: GPL-2.0-or-later
"""What is different on Linux (EXPLORE-LINUX.sh): the release, the files of a session, the running game, the terminal.

The project's own script linux/d1-linux.sh starts everything, as the Linux launcher (Play-Linux.sh) does for the servers on this PC. It takes a
launch profile, but makes the emulator's game patch itself, from two files of the release. So a session gets a folder of links to
the release in which only those two files are copies with the explorer's lines, a data folder of links to yours, and a copy of
your settings that names both. The release, your data folder and your settings stay as they are.

The game is a child of the explorer: most kernels let a program look into another one only when it has started it
(kernel.yama.ptrace_scope = 1, Arch's and CachyOS's way too). No administrator rights are needed for that.
"""
import collections, ctypes, json, os, re, select, shlex, shutil, signal, socket, struct, subprocess, sys

import client, release

SCRIPT = os.path.join('linux', 'd1-linux.sh')
NEEDED = (SCRIPT, os.path.join('tools', 'launcher', 'session-base.env'), os.path.join('ps4', 'fixtures', '56578', 'worlds', 'activities.tsv'))
LAB_IP, HOSTS_MARK = '10.77.0.2', '# >>> D1 local redirects'            # d1-linux.sh net-up: its address on lo, its block in /etc/hosts
TOOLS = {'openssl': 'openssl', 'ip': 'iproute2', 'awk': 'gawk', 'sed': 'sed', 'sudo': 'sudo'}      # program: its package on Arch
HERE = os.path.dirname(os.path.abspath(__file__))


def data_home():
    return os.environ.get('XDG_DATA_HOME') or os.path.expanduser('~/.local/share')


def config_home():
    return os.environ.get('XDG_CONFIG_HOME') or os.path.expanduser('~/.config')


def own_settings():
    return os.path.join(release.user_folder(config_home()), 'linux.env')


# -- where the release is ------------------------------------------------------------------------------------------------------
def is_app(path):
    return bool(path) and all(os.path.isfile(os.path.join(path, n)) for n in NEEDED)


def app_in(path):
    """The folder itself, or the release folder in it (the zip unpacks to ProjectTiger-linux-<version>)."""
    if not path or not os.path.isdir(path):
        return None
    if is_app(path):
        return os.path.realpath(path)
    try:
        inner = [os.path.join(path, n) for n in os.listdir(path) if re.search(r'tiger|d1reimagined|^app$', n, re.I)]
    except OSError:
        return None
    return newest([p for p in inner if is_app(p)])


def newest(paths):
    return os.path.realpath(max(paths, key=lambda p: os.path.getmtime(os.path.join(p, SCRIPT)))) if paths else None


def find_app(ask=True):
    """The Linux release: the one used last, the folders around the explorer, your settings, the usual places; else it asks."""
    keep = os.path.join(data_home(), 'd1-explorer', 'app.txt')
    tries = []
    try:
        with open(keep, encoding='utf-8') as f:
            tries.append(f.readline().strip())
    except OSError:
        pass
    d = HERE
    while d != os.path.dirname(d):
        d = os.path.dirname(d)
        tries.append(d)
    tries.append(sourced().get('D1_SRC'))
    app = next((a for a in map(app_in, tries) if a), None)
    if not app:                                             # the newest one in the usual places, one folder deep
        home, found = os.path.expanduser('~'), []
        for root in (home, *(os.path.join(home, n) for n in ('Downloads', 'Desktop', 'Games', 'games', 'Documents')), '/opt'):
            try:
                found += [app_in(os.path.join(root, n)) for n in os.listdir(root) if not n.startswith('.')]
            except OSError:
                pass
        app = newest([a for a in found if a])
    while not app:
        if not ask or not sys.stdin.isatty():
            raise release.ReleaseError('the Linux release of Project Tiger was not found: start with  bash EXPLORE-LINUX.sh --app FOLDER')
        print('Where is Project Tiger? Type (or drag here) its folder, the one with Play-Linux.sh, and press Enter.')
        typed = input('Folder: ').strip()
        if not typed:
            raise release.ReleaseError('no folder given')
        try:
            typed = shlex.split(typed)[0]
        except (ValueError, IndexError):
            pass
        app = app_in(os.path.expanduser(typed.removeprefix('file://')))
        if not app:
            print('That is not the Linux release of Project Tiger (the folders linux, tools and ps4 belong in it).\n')
    try:
        os.makedirs(os.path.dirname(keep), exist_ok=True)
        with open(keep, 'w', encoding='utf-8') as f:
            f.write(app + '\n')
    except OSError:
        pass
    return app


def sourced():
    """Your settings the way d1-linux.sh reads them (it runs linux.env as shell lines)."""
    names = ('D1_SRC', 'D1_EMU', 'D1_EMU_BIN', 'D1_USE_OWN')
    code = 'set -a; [ -f "$1" ] && . "$1"; shift; for n; do printf "%s\\0" "${!n-}"; done'
    try:
        r = subprocess.run(['bash', '-c', code, 'bash', own_settings(), *names], capture_output=True, timeout=20, stdin=subprocess.DEVNULL)
        return dict(zip(names, (v.decode('utf-8', 'replace') for v in r.stdout.split(b'\0'))))
    except (OSError, subprocess.SubprocessError):
        return {}


# -- the release ---------------------------------------------------------------------------------------------------------------
class Release(release.Release):
    """release.Release, answered by the Linux release: d1-linux.sh says where everything is."""
    STARTER = 'Play-Linux.sh'

    def __init__(self, app):
        folder = os.path.abspath(app)
        gone = [n for n in NEEDED if not os.path.isfile(os.path.join(folder, n))]
        if gone:
            raise release.ReleaseError('this folder is not the Linux release of Project Tiger: it lacks ' + ', '.join(gone))
        self.folder = folder
        self.script = self.start_script = os.path.join(folder, SCRIPT)
        self._loc = self._answers = self._store = None
        self.own = sourced()
        # the release zip brings its own servers and emulator; somebody who builds them says in linux.env where they are
        self.zip = self.own.get('D1_USE_OWN') != '1' and os.path.isfile(os.path.join(folder, 'RELEASE.txt')) and os.path.isdir(os.path.join(folder, 'bin', 'linux'))
        self.app = os.path.realpath(self.answers.get('D1_REPO') or folder)
        self.worlds = os.path.join(self.app, 'ps4', 'fixtures', '56578', 'worlds')
        self.launcher = os.path.join(self.app, 'tools', 'launcher')
        self.setup = os.path.join(self.app, 'tools', 'ps4_setup')

    def run(self, *words, env=None, **more):
        return subprocess.run(['bash', self.script, *words], env=env, **more)

    @property
    def answers(self):
        """What d1-linux.sh items-env says: KEY=VALUE lines the release's own tools live on (folders, reader, plain program)."""
        if self._answers is None:
            r = self.run('items-env', capture_output=True, timeout=60, stdin=subprocess.DEVNULL)
            self._answers = dict(l.split('=', 1) for l in r.stdout.decode('utf-8', 'replace').splitlines() if re.match(r'D1_\w+=', l))
            if 'D1_STAGING' not in self._answers:
                raise release.ReleaseError('d1-linux.sh did not say where its folders are: ' + r.stderr.decode('utf-8', 'replace').strip()[-300:])
        return self._answers

    def _ask(self):
        a, emu, program = self.answers, self.own.get('D1_EMU'), self.own.get('D1_EMU_BIN')
        if self.zip:
            emu, program = os.path.join(self.folder, 'bin', 'linux'), os.path.join(self.folder, 'bin', 'linux', 'shadPS4.AppImage')
        user = os.path.join(emu or '', 'user')              # the emulator's own rule: a "user" folder beside it wins
        return {'Game': a.get('D1_GAME', ''), 'Base': a.get('D1_GAME', ''), 'Elf': a.get('D1_EBOOT', ''), 'Data': os.path.dirname(a['D1_STAGING']),
                'ServerBin': os.path.dirname(a.get('D1_ORACLE', '')), 'Emu': emu or '', 'EmuBin': program or '',
                'User': user if emu and os.path.isdir(user) else os.path.join(data_home(), 'shadPS4')}

    @property
    def loc(self):
        if self._loc is None:
            self._loc = self._ask()
        if not self._loc['Game'] or not os.path.isdir(self._loc['Game']):
            raise release.ReleaseError('Project Tiger does not know your game folder yet: start Play-Linux.sh once and choose it there')
        return self._loc

    @property
    def updates(self):
        first = self.answers.get('D1_PKGDIR', '')           # the update's packages folder when there is one
        out = [os.path.dirname(first)] if first and os.path.realpath(os.path.dirname(first)) != os.path.realpath(self.base) else []
        return out or super().updates

    @property
    def shad_log(self):
        return os.path.join(self.loc['User'], 'log', 'shad_log.txt')

    def python(self, windowless=False):
        return None                                         # the one that runs this

    def _reader(self):
        exe = self.answers.get('D1_ORACLE', '')
        if not os.path.isfile(exe):
            raise release.ReleaseError('the release has no d1-oracle, which reads the game\'s packages')
        return exe, self.answers

    def patches(self):
        """The files d1-linux.sh makes the emulator's game patch from (one for 30 pictures a second, one for more)."""
        with open(self.script, encoding='utf-8', errors='replace') as f:
            names = set(re.findall(r'ps4/patches/([\w.-]+\.xml)', f.read()))
        have = [n for n in sorted(names) if os.path.isfile(os.path.join(self.app, 'ps4', 'patches', n))]
        if not have:
            raise release.ReleaseError('the game patch of this release was not found: the explorer needs an update')
        return have

    def store(self):
        if self._store is None:
            r = self.run('store-dir', capture_output=True, timeout=60, stdin=subprocess.DEVNULL)
            lines = [l for l in r.stdout.decode('utf-8', 'replace').split('\n') if l.startswith('/')]
            self._store = lines[-1] if lines else os.path.join(release.user_folder(os.path.expanduser('~'), '.project-tiger', '.d1reimagined'), 'player-store')
        return self._store

    # -- are the servers on this PC set up? Their steps, as the launcher's Setup page has them ---------------------------------------------------
    STEPS = {'prepare': 'the game data is not prepared yet (a few minutes, once)',
             'config': 'the emulator\'s settings for the servers on this PC are not made yet (once)',
             'net-up': 'the network for the servers on this PC is not up (needed again after every restart of the PC; asks for your password)'}

    def not_ready(self, settings=None):
        """[(step, in plain words, how)]: the steps of STEPS can be done from here (put_right), the others are for you."""
        out = []
        tools = [p for p in TOOLS if not shutil.which(p, path=os.environ.get('PATH', '') + ':/usr/sbin:/sbin')]
        if tools:
            out.append(('tools', 'programs are missing: ' + ', '.join(tools), 'sudo pacman -S --needed ' + ' '.join(TOOLS[p] for p in tools)))
        scope = first_line('/proc/sys/kernel/yama/ptrace_scope')
        if scope in ('2', '3'):
            out.append(('scope', f'this kernel lets no program look into another one, not even one it started (kernel.yama.ptrace_scope is {scope})',
                        'sudo sysctl kernel.yama.ptrace_scope=1' if scope == '2' else 'it was locked at the start of the PC: set it to 1 in /etc/sysctl.d and restart'))
        loc = self.loc
        for name, path in (('the emulator', loc['EmuBin'] or os.path.join(loc['Emu'], 'shadps4')), ('the servers', os.path.join(loc['ServerBin'], 'd1-responder'))):
            if not os.path.isfile(path):
                out.append(('release', f'the release is not complete ({name} is missing)', 'unpack it again'))
        if not all(os.path.isfile(os.path.join(loc['Data'], n)) for n in ('eboot-56578.elf', 'manifest-56578.bin')):
            out.append(('prepare', self.STEPS['prepare'], ''))
        if not self._configured():
            out.append(('config', self.STEPS['config'], ''))
        if not self._network():
            out.append(('net-up', self.STEPS['net-up'], ''))
        return out

    def _configured(self):
        """Has the emulator's config.json what the release's own settings file asks for?"""
        try:
            with open(os.path.join(self.setup, 'shadps4-config.d1.json'), encoding='utf-8-sig') as f:
                want = json.load(f)
            with open(os.path.join(self.loc['User'], 'config.json'), encoding='utf-8-sig') as f:
                have = json.load(f)
            return all(have.get(part, {}).get(k) == v for part, kv in want.items() for k, v in kv.items())
        except (OSError, ValueError, AttributeError):
            return False

    @staticmethod
    def _network():
        """The three things net-up makes: its address, its names, and ports 80 and 443 for ordinary programs."""
        try:
            with socket.socket() as s:
                s.bind((LAB_IP, 0))
            with open('/etc/hosts', encoding='utf-8', errors='replace') as f:
                named = HOSTS_MARK in f.read()
        except OSError:
            return False
        return named and int(first_line('/proc/sys/net/ipv4/ip_unprivileged_port_start') or 1024) <= 80

    def put_right(self, missing, say):
        """Offers to do the missing steps with the release's own script, as its launcher does. True when they were done."""
        mine = [m[0] for m in missing if m[0] in self.STEPS]
        if not mine or len(mine) != len(missing) or not sys.stdin.isatty():
            return False
        say('\nThe explorer can do this now, with the release\'s own script: ' + ', '.join(f'd1-linux.sh {m}' for m in mine))
        if input('Do it now? [Y/n] ').strip().lower() not in ('', 'y', 'yes'):
            return False
        for m in mine:
            say(f'\n-- d1-linux.sh {m}')
            if self.run(m).returncode:
                say(f'That step did not work ("d1-linux.sh {m}", see above).')
                return False
        self._answers = self._loc = None
        return True


def first_line(path):
    try:
        with open(path, encoding='utf-8', errors='replace') as f:
            return f.readline().strip()
    except OSError:
        return ''


# -- the files of a session ----------------------------------------------------------------------------------------------------
def mirror(real, folder, *own):
    """A folder of links to all that is in `real`, except what gets a file or folder of its own here."""
    os.makedirs(folder)
    for n in os.listdir(real):
        if n not in own:
            os.symlink(os.path.join(real, n), os.path.join(folder, n))


def flight(text):
    """The flight's lines (src/fly.c, built for this) for a game patch, or '' when that patch already uses the same places."""
    with open(os.path.join(HERE, 'src', 'fly-fixed.hex')) as f:
        code = bytes.fromhex(''.join(f.read().split()))
    call = struct.pack('<i', client.TAIL - (client.SITE + 5))
    for a, v in re.findall(r'<Line\b[^>]*\bAddress="(?:0x)?([0-9A-Fa-f]+)"[^>]*\bValue="([^"]*)"', text):
        at = int(a, 16) - 0x400000
        if any(at < start + size and start < at + max(1, len(v) // 2) for start, size in ((client.SITE, 5), (client.TAIL, client.TEXT_PAGE - client.TAIL))):
            return ''
    line = '      <Line Type="bytes" Address="{:X}" Value="{}"/>\n'
    return ('  <Metadata Name="Destiny explorer: flying" isEnabled="true" AppVer="01.00" AppElf="eboot.bin" Author="d1-explorer" PatchVer="1.0">\n'
            '    <PatchList>\n' + line.format(0x400000 + client.TAIL, code.hex().upper()) + line.format(0x400000 + client.SITE + 1, call.hex().upper())
            + '    </PatchList>\n  </Metadata>\n')


class Files:
    """The parts of explore.Session that d1-linux.sh wants another way."""
    x11 = True                                               # the game as an X11 window: only then can keys and list work

    def __init__(self, rel, log, work=None):
        super().__init__(rel, log, work)
        self.src, self.data, self.config = (os.path.join(self.work, n) for n in ('release', 'data', 'config'))
        self.profile = os.path.join(self.work, 'profile.env')

    def include(self):
        return os.path.join(self.rel.launcher, 'session-base.env')

    def make_patch(self, lines):
        """The release as links, with the explorer's lines in copies of its game patch files. d1-linux.sh makes the patch from them."""
        app, names = self.rel.app, self.rel.patches()
        shutil.rmtree(self.src, ignore_errors=True)
        mirror(app, self.src, 'ps4')
        mirror(os.path.join(app, 'ps4'), os.path.join(self.src, 'ps4'), 'patches')
        folder = os.path.join(self.src, 'ps4', 'patches')
        mirror(os.path.join(app, 'ps4', 'patches'), folder, *names)
        for n in names:
            with open(os.path.join(app, 'ps4', 'patches', n), encoding='utf-8') as f:
                text = f.read()
            i, fly = text.rfind('</Patch>'), flight(text)
            if i < 0:
                raise release.ReleaseError('the game patch of this release looks different: the explorer needs an update')
            if not fly:
                self.log(f'{n}: the places of the flight are in use, it stays out')
            with open(os.path.join(folder, n), 'w', encoding='utf-8', newline='\n') as f:
                f.write(text[:i] + lines + fly + text[i:])
        return os.path.join(folder, names[0])

    def make_settings(self):
        """A copy of your linux.env for this start (yours stays as it is), and a data folder of links to yours."""
        loc, q = self.rel.loc, shlex.quote
        for n in ('runs', 'staging', 'appimage'):            # these stay shared: logs, caches, the unpacked emulator
            os.makedirs(os.path.join(loc['Data'], n), exist_ok=True)
        shutil.rmtree(self.data, ignore_errors=True)
        mine = [n for n in os.listdir(loc['Data']) if n.endswith('.xml')]
        mirror(loc['Data'], self.data, 'servers.pid', 'port-start.prev', *mine)
        lines = []
        if os.path.isfile(own_settings()):
            with open(own_settings(), encoding='utf-8', errors='replace') as f:
                lines = f.read().splitlines()
        lines += ['# from here on: the Destiny explorer, for one session', f'D1_SRC={q(self.src)}', f'D1_DATA={q(self.data)}']
        if self.rel.zip:
            lines += ['D1_USE_OWN=1', f'D1_EMU={q(loc["Emu"])}', f'D1_EMU_BIN={q(loc["EmuBin"])}', f'D1_SERVER_BIN={q(loc["ServerBin"])}']
        emu = [] if ' ' in config_home() else [f'XDG_CONFIG_HOME={config_home()}']      # the emulator and what it loads keep your own
        if self.x11 and os.environ.get('DISPLAY'):
            emu.append('SDL_VIDEODRIVER=x11')
        if emu:
            lines.append('D1_LINUX_EMU_ENV="${D1_LINUX_EMU_ENV:-} ' + ' '.join(emu) + '"')
        with open(self.rel.script, encoding='utf-8', errors='replace') as f:
            name = 'ProjectTiger' if '/.config}/ProjectTiger' in f.read() else 'd1reimagined'      # what this release's script reads
        folder = os.path.join(self.config, name)
        os.makedirs(folder, exist_ok=True)
        path = os.path.join(folder, 'linux.env')
        with open(path, 'w', encoding='utf-8') as f:
            f.write('\n'.join([*lines, '']))
        return path

    def command(self, run, settings, dry=False):
        return ['bash', self.rel.script, 'run', self.profile]

    def environment(self):
        env = {k: v for k, v in os.environ.items() if k != 'D1_LAUNCHER_NATIVE'}
        return dict(env, XDG_CONFIG_HOME=self.config, D1_LAUNCHER_SERVERS='this-pc')

    def make_ready(self):
        """The game patch, once before the start (older releases make it only when they are set up). Returns its path."""
        r = self.rel.run('prepare', 'hosted', env=self.environment(), capture_output=True, timeout=300, stdin=subprocess.DEVNULL)
        made = [os.path.join(self.data, n) for n in sorted(os.listdir(self.data)) if n.endswith('.xml')]
        if r.returncode or not made:
            raise release.ReleaseError('d1-linux.sh could not make the game patch: ' + (r.stderr or r.stdout).decode('utf-8', 'replace').strip()[-300:])
        return made[0]

    def dry_run(self):
        """[(what, does it arrive?)]: the start as far as it goes without starting anything."""
        with open(self.make_ready(), encoding='utf-8') as f:
            patch = f.read()
        out = os.path.join(self.work, 'dry')
        names = [f'{k}={v}' for k, v in dict(REPO=self.src, FIXTURES=os.path.join(self.src, 'ps4', 'fixtures', '56578'), PROFILES=os.path.join(self.src, 'ps4', 'profiles'),
                                             RUN=out, BIN=self.rel.loc['ServerBin'], STAGING=os.path.join(self.data, 'staging'), ROOT=self.data,
                                             TOOLS=os.path.join(self.data, 'tools'), WORKSPACE=self.data).items()]
        r = subprocess.run([sys.executable, '-I', os.path.join(self.rel.folder, 'macos', 'd1-profile.py'), self.profile, out, *names], capture_output=True, timeout=60)
        server = first_match(os.path.join(out, 'server.env'), 'D1_AH_WORLDS=')
        shutil.rmtree(out, ignore_errors=True)
        return [('the start script reads the explorer\'s profile', r.returncode == 0), ('it uses the explorer\'s tables', bool(server) and self.work in server),
                ('it uses the explorer\'s game patch', 'Address="4D9340"' in patch), ('flying is in it', f'Address="{0x400000 + client.TAIL:X}"' in patch)]

    def reasons(self):
        """Why a start ended: d1-linux.sh's own words."""
        try:
            with open(os.path.join(self.work, 'start.log'), encoding='utf-8', errors='replace') as f:
                lines = [l.strip() for l in f if l.strip()]
        except OSError:
            return []
        said = [l.removeprefix('d1-linux: ') for l in lines if l.startswith('d1-linux: ')]
        return said or lines[-6:]

    def tidy(self):
        done = super().tidy()
        for d in (self.src, self.data, self.config, os.path.join(self.work, 'dry')):      # links and own files: rmtree follows no links
            shutil.rmtree(d, ignore_errors=True)
        return done


def first_match(path, start):
    try:
        with open(path, encoding='utf-8') as f:
            return next((l.strip() for l in f if l.startswith(start)), None)
    except OSError:
        return None


# -- the running game ----------------------------------------------------------------------------------------------------------
class Proc:
    """Another process's memory (Linux)."""

    def __init__(self, pid):
        self.h, self.pid = None, pid
        self.born = self._stat()[1]
        try:
            self.h = os.open(f'/proc/{pid}/mem', os.O_RDWR)
        except OSError as e:
            raise client.GameError(f'Linux does not let the explorer look into the game ({e.strerror})') from e

    def _stat(self):
        try:
            with open(f'/proc/{self.pid}/stat', encoding='utf-8', errors='replace') as f:
                part = f.read().rsplit(')', 1)[1].split()
            return part[0], part[19]                         # its state, the time it was born
        except (OSError, IndexError):
            return 'X', ''

    def close(self):
        if self.h is not None:
            os.close(self.h)
            self.h = None

    def alive(self):
        state, born = self._stat()
        return self.h is not None and state not in ('X', 'Z') and born == self.born

    def read(self, at, n):
        try:
            data = os.pread(self.h, n, at)
        except (OSError, OverflowError, TypeError):
            data = b''
        if len(data) != n:
            raise client.GameError(f'reading {n} bytes at {at:#x} failed')
        return data

    def write(self, at, data):
        try:
            done = os.pwrite(self.h, bytes(data), at)
        except (OSError, OverflowError, TypeError):
            done = 0
        if done != len(data):
            raise client.GameError(f'writing {len(data)} bytes at {at:#x} failed')

    def u(self, at, fmt):
        return struct.unpack('<' + fmt, self.read(at, struct.calcsize('<' + fmt)))[0]


def processes():
    """{pid: file name} of your programs that run on this PC."""
    out, me = {}, os.getuid()
    for n in os.listdir('/proc'):
        if not n.isdigit():
            continue
        try:
            if os.stat(f'/proc/{n}').st_uid != me:
                continue
            out[int(n)] = os.path.basename(os.readlink(f'/proc/{n}/exe').removesuffix(' (deleted)'))
        except OSError:                                       # not to be asked, or gone
            try:
                with open(f'/proc/{n}/cmdline', 'rb') as f:
                    out[int(n)] = os.path.basename(f.read().split(b'\0')[0].decode('utf-8', 'replace'))
            except OSError:
                pass
    return out


def environment(pid):
    """The environment one of your programs was started with, {} when it cannot be read."""
    try:
        with open(f'/proc/{pid}/environ', 'rb') as f:
            return dict(l.split('=', 1) for l in f.read().decode('utf-8', 'replace').split('\0') if '=' in l)
    except OSError:
        return {}


def ask_to_close(rel):
    """Ends the start script of the running game, as the launcher's Stop does: it takes the game and the servers with it. False when
    it cannot be found."""
    try:
        pid = int(first_line(os.path.join(rel.loc['Data'], 'servers.pid')))
        with open(f'/proc/{pid}/cmdline', 'rb') as f:
            if os.path.basename(SCRIPT).encode() not in f.read():
                return False
        os.kill(pid, signal.SIGTERM)
        return True
    except (OSError, ValueError, TypeError, release.ReleaseError):
        return False


def stay_parent():
    """The game stays a child of the explorer even if the script that started it goes away (PR_SET_CHILD_SUBREAPER)."""
    try:
        ctypes.CDLL(None).prctl(36, 1, 0, 0, 0)
    except (OSError, AttributeError):
        pass


class NoOverlay:
    """Nothing over the game and no keys: typing does everything (--wayland)."""
    why, text, list, d = 'the game has a Wayland window', '', None, None
    show = sheet_is = pump = close = lambda self, *a, **k: None

    def in_front(self, pid):
        return False


# -- the terminal ----------------------------------------------------------------------------------------------------------------
class Keys:
    """msvcrt's kbhit and getwch for a terminal: every key at once, without waiting for Enter."""

    def __init__(self):
        import atexit, codecs, termios, tty
        self.wait, self.fd, self.open = collections.deque(), sys.stdin.fileno(), True
        self.text = codecs.getincrementaldecoder('utf-8')('ignore')
        if sys.stdin.isatty():
            old = termios.tcgetattr(self.fd)
            atexit.register(termios.tcsetattr, self.fd, termios.TCSADRAIN, old)
            tty.setcbreak(self.fd)

    def kbhit(self):
        if self.open and select.select([self.fd], [], [], 0)[0]:
            data = os.read(self.fd, 4096)
            self.open = bool(data)
            text = re.sub(r'\x1b(?:\[[0-?]*[ -/]*[@-~]|O.|.)?', '', self.text.decode(data))      # arrow keys and the like
            self.wait.extend(text.replace('\n', '\r').replace('\x7f', '\b'))
        return bool(self.wait)

    def getwch(self):
        return self.wait.popleft()
