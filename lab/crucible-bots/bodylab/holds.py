# SPDX-License-Identifier: GPL-2.0-or-later
"""Which places of a raid the bots should hold now (its plates), for brain.py's hold jobs.

mod.json "holds" names, per world, the rows that say so:
  "while"   object row: the place wants holding while the script has this object in the world
  "until"   object row: no place of this entry wants holding once this one is in the world
  "volume"  trigger volume row: the place itself
  "names"   the values {p} takes in "while" and "volume" (one place each)
  "want"    bots per place

Whether an object is in the world comes from the script host's call trace in the live session's activity host log
(D1_SCRIPTS_TRACE_CALLS=1 when the session starts). The volumes' boxes come from the tables d1-mission-objects.py makes
from your own packages (<D1_OBJECTS_OUT>/tables/<world>__*.tsv). Without either, no place is held. The result goes to
content/generated/holds.json, on your own PC only. Reads files; never touches the game."""
import ast, csv, glob, json, os, re, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.dirname(HERE)
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import session  # noqa: E402

OBJECT_RE = re.compile(r'trace: (\S+) t4#\d+ object (present|absent) gen ')
LOADED_RE = re.compile(r'script bridge: \S+ scripts loaded ')
KIND_VOLUME = 0x3a


def specs(world, mod=MOD):
    """The places mod.json names for a world: [{name, volume, while, until, want}], {p} filled in."""
    try:
        rows_ = json.load(open(os.path.join(mod, 'mod.json'), encoding='utf-8')).get('holds', {}).get(world, [])
    except (OSError, ValueError):
        return []
    return [{'name': r_['volume'].replace('{p}', p_), 'while': r_['while'].replace('{p}', p_), 'until': r_.get('until'),
             'want': int(r_.get('want', 1))} for r_ in rows_ for p_ in r_.get('names', [''])]


def objects_dir():
    """d1-mission-objects.py's output folder, or None."""
    if os.environ.get('D1_OBJECTS_OUT'):
        return os.environ['D1_OBJECTS_OUT']
    try:
        sys.path.insert(0, os.path.join(session.app_dir(), 'tools', 'ps4_setup'))
        import d1paths
        return str(d1paths.root() / 'private' / 'mission-objects')
    except BaseException:  # noqa: BLE001 (d1paths exits when nothing names the folder)
        return None


def boxes(world, folder):
    """{volume row name: ((min x, y, z), (max x, y, z))} from the world's tables."""
    out = {}
    for path_ in glob.glob(os.path.join(glob.escape(folder), 'tables', world + '__*.tsv')) if folder else []:
        with open(path_, encoding='utf-8') as f_:
            for r_ in csv.DictReader(f_, delimiter='\t', quoting=csv.QUOTE_NONE):
                if int(r_['kind'], 16) == KIND_VOLUME and r_['box_centre']:
                    c_, h_ = ast.literal_eval(r_['box_centre']), ast.literal_eval(r_['box_half'])
                    out[r_['name']] = (tuple(a - b for a, b in zip(c_, h_)), tuple(a + b for a, b in zip(c_, h_)))
    return out


class Trace:
    """The objects the script has in the world, followed through a growing log."""

    def __init__(self):
        self.path, self.at, self.rest, self.present = None, 0, b'', {}

    def read(self, path):
        try:
            if path != self.path or os.path.getsize(path) < self.at:
                self.path, self.at, self.rest, self.present = path, 0, b'', {}
            with open(path, 'rb') as f_:
                f_.seek(self.at)
                new_ = f_.read()
        except OSError:
            return
        self.at += len(new_)
        *lines_, self.rest = (self.rest + new_).split(b'\n')
        for line_ in lines_:
            t_ = line_.decode('utf-8', 'replace')
            if LOADED_RE.search(t_):
                self.present.clear()                # the host starts an activity's scripts: an empty world again
            m_ = OBJECT_RE.search(t_)
            if m_:
                self.present[m_.group(1)] = m_.group(2) == 'present'


def up(places, present, box):
    """The places that want holding now, as brain.py reads them."""
    return [{'name': s_['name'], 'box': box[s_['name']], 'want': s_['want']} for s_ in places
            if s_['name'] in box and present.get(s_['while']) and not (s_['until'] and present.get(s_['until']))]


class Holds:
    def __init__(self, world, say, out, mod=MOD, folder=None, log=None):
        self.world, self.say, self.out, self.log, self.fixed = world, say, out, log, log is not None
        self.places = specs(world, mod)
        self.trace, self.last, self.wrote, self.looked = Trace(), None, 0.0, -99.0
        self.box = boxes(world, folder or objects_dir()) if self.places else {}
        gone_ = [s_['name'] for s_ in self.places if s_['name'] not in self.box]
        if gone_:
            say(f'holds: no box for {", ".join(gone_)}: run tools/ps4_setup/d1-mission-objects.py {world}')

    def tick(self, now):
        """Read what is new in the log; write holds.json on a change, and once a minute while something is held."""
        if not self.box:
            return
        if not self.fixed and now - self.looked >= 5.0:
            self.looked = now
            folder_ = session.run_folder()[0]
            self.log = os.path.join(folder_, 'boot', 'activity-host.log') if folder_ else None
        if not self.log:
            return
        self.trace.read(self.log)
        up_ = up(self.places, self.trace.present, self.box)
        if up_ == self.last and not (up_ and now - self.wrote >= 60.0):
            return
        if up_ != self.last:
            self.say('holds: up now: ' + (', '.join(h_['name'] for h_ in up_) or 'none'))
        try:
            os.makedirs(os.path.dirname(self.out), exist_ok=True)
            with open(self.out + '.tmp', 'w', encoding='utf-8') as f_:
                json.dump({'t': time.time(), 'world': self.world, 'holds': up_}, f_)
            os.replace(self.out + '.tmp', self.out)
            self.last, self.wrote = up_, now
        except OSError:
            pass                                    # read by the brain at this moment: written on the next tick
