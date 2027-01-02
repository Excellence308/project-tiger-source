# SPDX-License-Identifier: GPL-2.0-or-later
"""What the explorer needs to know about the installed Project Tiger release: where it is, where the game is, what it can do.

Everything is asked from the release itself (its own path resolver, its own tables), so that an update of the release
does not need an update of the explorer.
"""
import json, os, re, shutil, subprocess

import packages

NO_WINDOW = 0x08000000
NEEDED = {
    'launcher script': r'tools\launcher\Start-D1Session.ps1',
    'launch profile': r'tools\launcher\session-base.env',
    'path resolver': r'tools\ps4_setup\D1Paths.ps1',
    'world tables': r'ps4\fixtures\56578\worlds\activities.tsv',
}


class ReleaseError(Exception):
    pass


def user_folder(base, new='ProjectTiger', old='d1reimagined'):
    """`base`/`new` if it can be opened, else `base`/`old` if anything is there, else `base`/`new`: the rule of the release's own
    tools/ps4_setup/d1paths.py (tests/folder_states.txt), here because releases before the change of names do not have it."""
    now, was = os.path.join(base, new), os.path.join(base, old)
    try:
        os.scandir(now).close()
        return now
    except OSError:
        pass
    try:
        os.lstat(was)
    except (FileNotFoundError, NotADirectoryError):
        return now
    except OSError:
        return was
    try:
        to = os.readlink(was).removeprefix('\\\\?\\')
    except (OSError, ValueError):
        return was
    return now if os.path.normcase(os.path.normpath(to)) == os.path.normcase(os.path.normpath(now)) else was


def _find(app, rel):
    return os.path.join(app, *rel.split('\\'))


class Release:
    STARTER = 'Destiny.exe'

    def __init__(self, app):
        self.app = os.path.abspath(app)
        gone = [f'{what} ({rel})' for what, rel in NEEDED.items() if not os.path.isfile(_find(self.app, rel))]
        if gone:
            raise ReleaseError('this Project Tiger folder lacks: ' + ', '.join(gone))
        self.worlds = _find(self.app, r'ps4\fixtures\56578\worlds')
        self.launcher = _find(self.app, r'tools\launcher')
        self.setup = _find(self.app, r'tools\ps4_setup')
        self.start_script = os.path.join(self.launcher, 'Start-D1Session.ps1')
        self._loc = None

    @property
    def name(self):
        try:
            with open(os.path.join(self.app, 'RELEASE.txt'), encoding='utf-8', errors='replace') as f:
                return f.readline().strip() or 'Project Tiger'
        except OSError:
            return 'Project Tiger (no RELEASE.txt)'

    def pwsh(self):
        own = _find(self.app, r'bin\pwsh\pwsh.exe')
        return own if os.path.isfile(own) else 'pwsh'

    def python(self, windowless=False):
        own = _find(self.app, r'bin\python' + ('\\pythonw.exe' if windowless else '\\python.exe'))
        return own if os.path.isfile(own) else None

    def _ask(self):
        """The release's own answer to where the game, its plain program, the emulator and the run folders are."""
        q = lambda p: "'" + p.replace("'", "''") + "'"
        code = (f". {q(os.path.join(self.setup, 'D1Paths.ps1'))}; "
                "$o = [ordered]@{}; foreach ($n in 'Game','Elf','ShadPS4','Staging','ServerBin') { try { $o[$n] = [string](Get-D1Path $n) } catch { $o[$n] = '' } }; "
                f"try {{ . {q(os.path.join(self.setup, 'D1Sfo.ps1'))}; $d = Resolve-D1Dump $o['Game']; $o['Base'] = [string]$d.Base; $o['Update'] = [string]$d.Update }} catch {{ $o['Base'] = ''; $o['Update'] = '' }}; "
                "[Console]::OutputEncoding = [Text.Encoding]::UTF8; $o | ConvertTo-Json -Compress")
        r = subprocess.run([self.pwsh(), '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-Command', code],
                           capture_output=True, creationflags=NO_WINDOW if os.name == 'nt' else 0, timeout=90)
        lines = [l for l in r.stdout.decode('utf-8', 'replace').splitlines() if l.strip().startswith('{')]
        if not lines:
            raise ReleaseError('the release did not say where the game is: ' + r.stderr.decode('utf-8', 'replace').strip()[:300])
        return json.loads(lines[-1])

    @property
    def loc(self):
        if self._loc is None:
            self._loc = self._ask()
            if not self._loc.get('Game') or not os.path.isdir(self._loc['Game']):
                raise ReleaseError('Project Tiger does not know your game folder yet: start it once (Destiny.exe) and finish its setup')
        return self._loc

    @property
    def base(self):
        """The folder the emulator is started with (the base of a split dump)."""
        return (self.loc.get('Base') or self.loc['Game']).rstrip('\\/')

    @property
    def updates(self):
        """The update folder the emulator lays over it, if any (its own rule: -UPDATE, else -patch)."""
        for tail in ('-UPDATE', '-patch'):
            if os.path.isdir(self.base + tail):
                return [self.base + tail]
        return []

    def package_folders(self):
        return [os.path.join(d, 'packages') for d in [self.base, *self.updates] if os.path.isdir(os.path.join(d, 'packages'))]

    @property
    def mods(self):
        """The emulator's own folder for changed files (it wins over the game's; the game folder stays as it is)."""
        return self.base + '-mods'

    @property
    def shad_log(self):
        return os.path.join(self.loc.get('ShadPS4') or _find(self.app, r'bin\shadPS4'), 'user', 'log', 'shad_log.txt')

    def client_patch(self, fps60=False):
        """The game patch the launcher itself starts the game with: the profile's, or the 60 Hz one when your settings ask for it."""
        def look(rel, pattern):
            try:
                with open(_find(self.app, rel), encoding='utf-8', errors='replace') as f:
                    m = re.search(pattern, f.read(), re.M)
                    return m and m.group(1)
            except OSError:
                return None
        found = look(r'tools\launcher\Start-D1Session.ps1', r"launch:CLIENT_PATCH=([^'\"\s]+)") if fps60 else None
        for rel in (r'tools\launcher\session-base.env', r'ps4\profiles\full-game.env', r'ps4\profiles\lab-base.env'):
            found = found or look(rel, r'^\??CLIENT_PATCH=(\S+)\s*$')
        path = os.path.join(self.app, *re.split(r'[\\/]', found.replace('${REPO}', '').strip('\\/'))) if found else ''
        if not os.path.isfile(path):
            raise ReleaseError('the game patch of this release was not found: the explorer needs an update')
        return path

    # What the release's setup check calls its rows, in words for somebody who has never seen them. Its other rows are only hints,
    # and the emulator's settings are put right by every start.
    PROBLEMS = {
        'pwsh': 'the release is incomplete (its PowerShell is missing): unpack it again',
        'game': 'no game folder is chosen yet',
        'eboot_pin': 'the game folder does not hold the supported version of the game (build 56578)',
        'param_sfo': 'the game folder is not complete, or its update is missing',
        'packages': 'game files are missing or damaged: copy the game again',
        'modules': 'the game\'s sce_module folder is missing or damaged: copy the game again',
        'manifest': 'the game data is not prepared yet',
        'eboot_elf': 'the game data is not prepared yet',
        'emulator': 'the release is incomplete (its emulator is missing): unpack it again',
        'servers': 'the release is incomplete (its servers are missing): unpack it again',
        'network': 'the network for the servers on this PC is not set up yet, or it was set up for another folder',
    }

    def not_ready(self, settings):
        """Asks the release's own setup check about a start with the servers on this PC: [(row, in plain words, its own words)],
        empty when all is well, None when it cannot be asked. The check only looks; it changes nothing."""
        script = os.path.join(self.setup, 'd1-tester-setup.ps1')
        if not os.path.isfile(script):
            return None
        r = subprocess.run([self.pwsh(), '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', script, '-Json', '-Settings', settings],
                           capture_output=True, creationflags=NO_WINDOW if os.name == 'nt' else 0, timeout=300)
        rows = []
        for line in r.stdout.decode('utf-8', 'replace').splitlines():
            if line.strip().startswith('{'):
                try:
                    rows.append(json.loads(line))
                except ValueError:
                    pass
        rows = [q for q in rows if 'check' in q]
        if not rows:
            return None
        return [(q['check'], self.PROBLEMS[q['check']], str(q.get('detail', ''))) for q in rows if not q.get('ok') and q['check'] in self.PROBLEMS]

    def store(self):
        """The folder of your Guardian on This PC."""
        return os.path.join(user_folder(os.environ.get('LOCALAPPDATA', '')), 'player-store')

    def has_guardian(self):
        """Is there a Guardian? The servers write a file per account; a character in it is one once it was made or has done something."""
        store = self.store()
        for n in os.listdir(store) if os.path.isdir(store) else ():
            if re.fullmatch(r'account-\w+\.json', n):
                try:
                    with open(os.path.join(store, n), encoding='utf-8') as f:
                        if any(c.get(k) for c in json.load(f)['characters'].values() for k in ('created', 'played', 'completions', 'checkpoints', 'bounties')):
                            return True
                except (OSError, ValueError, KeyError, TypeError, AttributeError):
                    return True                # written some other way: not for us to say that there is none
        return False

    def _reader(self):
        """The release's reader and what it needs to be told besides the folder of the packages."""
        exe = os.path.join(self.loc.get('ServerBin') or _find(self.app, r'bin\servers'), 'd1-oracle.exe')
        if not os.path.isfile(exe):
            raise ReleaseError('the release has no d1-oracle.exe, which reads the game\'s packages')
        return exe, {'D1_EBOOT': self.loc.get('Elf') or ''}

    def _one_folder(self, package_id, beside):
        """The folder to read a package from. The reader takes one; where the update has a folder of its own, the package's files of
        both are put together in `beside` first (as links where that is possible)."""
        folders = self.package_folders()
        if len(folders) < 2:
            return folders[0]
        os.makedirs(beside, exist_ok=True)
        want = re.compile(rf'_{package_id:04x}_\d+\.pkg$', re.I)
        for d in folders:                                   # the update comes last: its file wins over one of the same name
            for n in os.listdir(d):
                if want.search(n):
                    src, dst = os.path.join(d, n), os.path.join(beside, n)
                    if os.path.lexists(dst):
                        os.remove(dst)
                    for put in (os.symlink, os.link, shutil.copyfile):
                        try:
                            put(src, dst)
                            break
                        except OSError:
                            continue
        return beside

    def content(self, tag, out):
        """A content entry's unpacked bytes, by the release's own reader (d1-oracle oodle entry), from this PC's game."""
        exe, more = self._reader()
        env = dict(os.environ, **more)
        env['D1_PKGDIR'] = self._one_folder(packages.tag_parts(tag)[0], os.path.join(os.path.dirname(out), 'packages'))
        if os.path.exists(out):
            os.remove(out)
        r = subprocess.run([exe, 'oodle', 'entry', '--tag', f'{tag:#010x}', '-o', out], capture_output=True, env=env,
                           creationflags=NO_WINDOW if os.name == 'nt' else 0, timeout=180)
        if r.returncode or not os.path.isfile(out):
            raise ReleaseError(f'd1-oracle could not read {tag:#010x}: ' + (r.stderr or r.stdout).decode('utf-8', 'replace').strip()[-300:])
        with open(out, 'rb') as f:
            return f.read()
