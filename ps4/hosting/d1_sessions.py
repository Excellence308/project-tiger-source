# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Who plays and who played, from the relay's own journal (what it writes: crates/d1-relay/src/server.rs, "session start", "session end").
Needs no database, so it is right on whichever machine the relay runs. As root, or a user who may read that journal."""
import json, re, subprocess

COLOUR = re.compile(r'\x1b\[[0-9;]*m')
START = re.compile(r'session start tester=(?P<tester>\S+) session=(?P<session>\S+) .*?name=(?P<name>\S+) slot=(?P<slot>\d+)(?: install=(?P<install>\S*))?.*? release=(?P<release>\S*)')
END = re.compile(r'session end tester=\S+ session=(\S+)')


def read(lines):
    """Journal lines (-o json), oldest first -> a dict per session: tester, session, name, slot, install, release, started, ended (None: still on)."""
    out = {}
    for line in lines:
        j = json.loads(line)
        text, at = j.get('MESSAGE') or '', int(j['__REALTIME_TIMESTAMP']) / 1e6
        text = COLOUR.sub('', bytes(text).decode('utf-8', 'replace') if isinstance(text, list) else text)   # a line with colours comes as bytes
        if m := START.search(text):
            out[m['session']] = {**m.groupdict(), 'slot': int(m['slot']), 'started': at, 'ended': None}
        elif (m := END.search(text)) and m[1] in out:
            out[m[1]]['ended'] = at
        elif 'server listening' in text:   # a new start of the relay: nobody of before is connected
            for s in out.values():
                s['ended'] = s['ended'] or at
    return list(out.values())


def sessions(days=1):
    r = subprocess.run(['journalctl', '-u', 'd1-relay.service', '-o', 'json', '--output-fields=MESSAGE', '--no-pager', '--since', f'-{days}d',
                        '-g', 'session (start|end)|server listening'], capture_output=True, text=True, timeout=60)
    if r.returncode and r.stderr.strip():   # without a match it ends with 1 and says nothing
        raise OSError('the relay journal could not be read')
    return read(r.stdout.splitlines())


def playing():
    return [s for s in sessions() if not s['ended']]
