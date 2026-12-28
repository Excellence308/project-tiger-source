# SPDX-License-Identifier: GPL-2.0-or-later
"""What the game is doing now, for the mod's helpers: which session folder is the live one, which
activity the client launched, what kind of activity it is. Read from the app's own files only, with fallbacks, so an
update that changes one of them turns a feature off with a message instead of breaking the session.

  run_folder()      the live session's folder and its control file. The app's own d1paths.staging() first (the
                    launcher's runs live under it: <staging>/<kind>/<run>/server.env), then the old fixed folder
  launched(folder)  (hash, index) of the activity the client launched: the run folder's launched-activity.txt (the
                    stock responder writes it: D1_ACTIVITY_FOLLOW_FILE in the app's lab-base profile), else the
                    activity host's own log line 'the client launched activity hash 0x... = index N'
  status(folder)    the servers' Discord status file (details = the activity's name), or {}
  kind_of(world, launched_hash)
                    'crucible', 'strike', 'raid', 'arena' (Prison of Elders), 'story', 'patrol', 'racing' or None:
                    from the app's own world table (the game's activity types), then the launcher's list, then the
                    world's name
Mod only. No local paths: every location comes from mod.json and the app."""
import glob, json, os, re, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
MOD = os.path.dirname(HERE)


def app_dir():
    cfg = json.load(open(os.path.join(MOD, 'mod.json'), encoding='utf-8'))
    return os.path.normpath(os.path.join(MOD, cfg.get('d1reimagined_app', '../..')))


def run_roots():
    """Linux and macOS: the folder the start scripts (d1-linux.sh, d1-mac.sh) keep their runs in: from the file the running game writes to, which is in one, else
    where the scripts have it (D1_DATA)."""
    import guest
    if guest.WINDOWS:
        return []
    out, log = [], guest.log_path(guest.find())
    if os.path.basename(log) == 'emulator.log':
        out.append(os.path.dirname(os.path.dirname(log)))
    share = os.path.expanduser('~/Library/Application Support') if guest.MAC else os.environ.get('XDG_DATA_HOME') or os.path.expanduser('~/.local/share')
    data = [os.environ['D1_DATA']] if os.environ.get('D1_DATA') else [os.path.join(share, 'ProjectTiger', 'data'), os.path.join(share, 'D1Reimagined')]
    return out + [os.path.join(d, 'runs') for d in data]


def staging_dirs():
    """Folders the session folders may live under, best first (each a 'staging' root: <root>/<kind>/<run>/)."""
    if os.path.isdir(os.environ.get('D1_RUN_STAGING') or ''):
        return [os.environ['D1_RUN_STAGING']]
    out = []
    try:
        sys.path.insert(0, os.path.join(app_dir(), 'tools', 'ps4_setup'))
        import d1paths
        out.append(str(d1paths.staging()))
    except BaseException:  # noqa: BLE001 (d1paths exits when nothing names the folder)
        pass
    out += run_roots()
    out.append(os.path.join(app_dir(), 'ps4', 'cfw-staging'))      # the repository's own (lab.run_folder)
    seen, keep = set(), []
    for d_ in out:
        k_ = os.path.normcase(os.path.normpath(d_))
        if k_ not in seen and os.path.isdir(d_):
            seen.add(k_)
            keep.append(d_)
    return keep


def run_folder():
    """(folder, control file) of the newest session, or (None, None)."""
    cands = []
    for root_ in staging_dirs():
        cands += glob.glob(os.path.join(root_, '*', '*', 'server.env'))
    if not cands:
        return None, None
    env_ = max(cands, key=os.path.getmtime)
    ctl_ = None
    try:
        for line in open(env_, encoding='utf-8', errors='replace'):
            if line.startswith('D1_AH_CONTROL_FILE='):
                ctl_ = line.split('=', 1)[1].strip()
    except OSError:
        pass
    folder = os.path.dirname(env_)
    return (os.path.dirname(folder) if os.path.basename(folder) == 'profile' else folder), ctl_       # (<run>/profile/server.env on Linux and macOS)


_LAUNCH_RE = re.compile(r'the client launched activity hash (0x[0-9a-fA-F]+) = index (\d+)')


def launched(folder=None):
    """(hash, index or None, source) of the activity the client launched in this session, or (None, None, why)."""
    folder = folder or run_folder()[0]
    if not folder:
        return None, None, 'no session folder found'
    f_ = os.path.join(folder, 'launched-activity.txt')
    try:
        parts_ = open(f_, encoding='utf-8').read().split()
        if parts_:
            return int(parts_[0], 0), (int(parts_[1]) if len(parts_) > 1 and parts_[1].isdigit() else None), 'launched-activity.txt'
    except (OSError, ValueError):
        pass
    for log_ in (os.path.join(folder, 'boot', 'activity-host.log'), os.path.join(folder, 'activity-host.log')):
        try:
            with open(log_, 'rb') as fh_:
                fh_.seek(0, 2)
                n_ = fh_.tell()
                fh_.seek(max(0, n_ - 4_000_000))
                t_ = fh_.read().decode('utf-8', 'replace')
        except OSError:
            continue
        m_ = None
        for m_ in _LAUNCH_RE.finditer(t_):
            pass
        if m_:
            return int(m_.group(1), 16), int(m_.group(2)), 'the activity host log'
    return None, None, 'neither launched-activity.txt nor an activity-host launch line in the session folder'


def status(folder=None):
    folder = folder or run_folder()[0]
    try:
        return json.load(open(os.path.join(folder, 'discord-status.json'), encoding='utf-8'))
    except (OSError, ValueError, TypeError):
        return {}


def crucible_mode(hash_):
    """The Crucible mode row a launched playlist hash plays (crucible.json), or None."""
    try:
        d_ = json.load(open(os.path.join(app_dir(), 'ps4', 'fixtures', '56578', 'activities', 'crucible.json'), encoding='utf-8'))
    except (OSError, ValueError):
        return None
    pl_ = next((p_ for p_ in d_.get('playlists', []) if p_.get('hash') == hash_), None)
    if pl_ is None:
        return None
    return next((m_ for m_ in d_.get('modes', []) if m_.get('id') == pl_.get('mode')), None)


def launcher_rows():
    """The launcher's 'Missions & strikes' table: {identifier (world): (index, kind, name)}."""
    rows_ = {}
    try:
        for line in open(os.path.join(app_dir(), 'tools', 'launcher', 'activities.tsv'), encoding='utf-8'):
            if line.startswith('#') or not line.strip():
                continue
            c_ = line.rstrip('\n').split('\t')
            if len(c_) >= 4 and c_[0].isdigit():
                rows_[c_[3]] = (int(c_[0]), c_[1], c_[2])
    except OSError:
        pass
    return rows_


_WT = {}


def world_table():
    """The app's own world table (ps4/fixtures/56578/worlds/activities.tsv, made from the game's activity
    definitions): [(index, hash, name, type, world)]. Cached."""
    if 'rows' not in _WT:
        rows_ = []
        try:
            for line in open(os.path.join(app_dir(), 'ps4', 'fixtures', '56578', 'worlds', 'activities.tsv'), encoding='utf-8'):
                if line.startswith('#') or line.startswith('index\t'):
                    continue
                c_ = line.rstrip('\n').split('\t')
                if len(c_) >= 5 and c_[0].isdigit():
                    try:
                        rows_.append((int(c_[0]), int(c_[1], 16), c_[2], c_[3], c_[4]))
                    except ValueError:
                        continue
        except OSError:
            pass
        _WT['rows'] = rows_
    return _WT['rows']


def kind_of_type(type_):
    """The bots' kind for one activity type of the world table (ACTIVITY_TYPE_STRIKE, ARENA, PVP_MAYHEM_CLASH...)."""
    t_ = (type_ or '').upper()
    if 'RACING' in t_:
        return 'racing'                     # Sparrow Racing: no bots that drive
    if 'PVP' in t_ or any(w_ in t_ for w_ in ('IRON BANNER', 'INFERNO', 'FREELANCE', 'CLASSIC', 'CRIMSON', 'DOUBLES')):
        return 'crucible'
    if 'STRIKE' in t_ or 'NIGHTFALL' in t_:
        return 'strike'
    if 'RAID' in t_:
        return 'raid'
    if 'ARENA' in t_:
        return 'arena'                      # Prison of Elders, Challenge of the Elders
    if 'EXPLORE' in t_:
        return 'patrol'
    if 'CINEMATIC' in t_ or 'CREDITS' in t_ or 'SOCIAL' in t_:
        return None
    if 'STORY' in t_ or t_.startswith('QUEST'):
        return 'story'
    return None


def kind_of(world, launched_hash=None):
    """'crucible', 'strike', 'raid', 'arena', 'story', 'patrol', 'racing' or None for a loaded world: the launched
    activity's own type when its row names this world (or no world), else the types of every activity played there."""
    if not world:
        return None
    rows_ = world_table()
    if launched_hash is not None:
        r_ = next((r_ for r_ in rows_ if r_[1] == launched_hash), None)
        if r_ is not None and r_[4] in (world, '-'):
            k_ = kind_of_type(r_[3])
            if k_:
                return k_
        if crucible_mode(launched_hash) is not None:
            return 'crucible'
    if world.startswith('pvp_'):
        return 'crucible'
    kinds_ = [kind_of_type(r_[3]) for r_ in rows_ if r_[4] == world]
    for k_ in ('strike', 'raid', 'arena', 'story', 'patrol', 'crucible', 'racing'):
        if k_ in kinds_:
            return k_
    row_ = launcher_rows().get(world)
    if row_:
        return row_[1]
    w_ = world.lower()                      # a world the tables do not name: by its name
    if 'raid' in w_:
        return 'raid'
    if 'portal' in w_ or w_.startswith('strike_'):
        return 'strike'
    if w_.startswith('arena'):
        return 'arena'
    if w_.startswith('patrol') or 'patrol' in w_:
        return 'patrol'
    if w_.startswith(('act_', 'mission_', 'quest_')):
        return 'story'
    return None


def activity_name(world, launched_hash=None):
    rows_ = world_table()
    if launched_hash is not None:
        r_ = next((r_ for r_ in rows_ if r_[1] == launched_hash), None)
        if r_ is not None and r_[2] not in ('', '-'):
            return r_[2]
    cand_ = [r_ for r_ in rows_ if r_[4] == world and r_[2] not in ('', '-')]
    # the plain activity's name before a variant's (a strike's own row before its Nightfall or weekly rows)
    cand_.sort(key=lambda r_: (0 if r_[3] in ('ACTIVITY_TYPE_STRIKE_PLAYLIST', 'ACTIVITY_TYPE_STRIKE', 'ARENA',
                                               'ACTIVITY_TYPE_RAID', 'ACTIVITY_TYPE_EXPLORE', 'ACTIVITY_TYPE_STORY') else 1, r_[0]))
    return cand_[0][2] if cand_ else world


FIRETEAM = {'strike': 3, 'raid': 6, 'arena': 3, 'story': 3, 'patrol': 3}


if __name__ == '__main__':
    f_, c_ = run_folder()
    print('staging roots:', staging_dirs())
    print('session folder:', f_, 'control file:', c_)
    print('launched:', launched(f_))
    print('status:', status(f_))


def order(control, text, wait=1.0):
    """Adds lines to the control file of the match's host. The host takes the file away and deletes it whenever it has seen it, and in that moment
    Windows lets nobody open it (6v6, 28 Dec: one kill reported just then ended all the brains). OSError when it stays shut for `wait` seconds."""
    end = time.monotonic() + wait
    while True:
        try:
            with open(control, 'a', encoding='utf-8') as f:
                f.write(text)
            return
        except PermissionError:
            if time.monotonic() > end:
                raise
            time.sleep(0.01)
