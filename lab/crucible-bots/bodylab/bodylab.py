# SPDX-License-Identifier: GPL-2.0-or-later
# ADDRESS PROVENANCE: every eboot address, offset and code site in this file is for build 56578 (the 01.33 eboot).
# Source: unverified. Read from the client's code in live lab sessions (emulator a5784ec); no Ghidra export or
# capture backs them yet. Re-derive before trusting them (see README.md).
"""Body lab (crucible-bots): boot into Rusted Lands ONCE, then try Guardian-body variants live, in seconds.

    body-lab.bat          (or: py -3 bodylab.py, or py -3 bodylab.py --attach when you are already in the map)

The enemy definition the squads spawn from (0x80E661E6, the copied Fallen/Hive combatant) is already loaded in
the game's memory. Each variant in bodylab/variants/ is that definition with some of its parts swapped for your
Guardian's. `use` writes a variant over the loaded definition (only if what is in memory is one of the known
variants, so it never writes over anything unexpected); `s` spawns a fresh wave from it. A variant that crashes
the game is recorded in bodylab/bodylab-log.txt BEFORE the spawn, so after a crash the log says which one did it.

Commands:
    v               list the variants (and which one is in memory now)
    use N           put variant N into memory (number or name prefix)
    s [count] [row] spawn a new wave (count per squad, default 1; row = one squad row 3..9, default all)
    t N [count]     test: use N, then spawn one squad (row 3) and watch 12 s
    x               despawn every squad member (sends the squad rows back without a wave)
    sweep [from]    for every single-part variant: use, spawn, wait, DESPAWN, wait (a crash names its variant)
    dup             make the squads spawn YOUR Guardian's own definition (0x80A6A06C) instead, then spawn row 3
    undup           put the enemy definition back in the squad specs
    guardian        add a second Guardian (your character) live: the game's own add-player call, no reload
    go [row]        move your Guardian 4 m from a bot of that squad row (default 3; `t` does it by itself)
    w               watch the squads for 10 s
    probe           which definition and parts the live enemies are built from (bodylab/probe.json)
    q               quit (the game keeps running)
"""
import json, math, os, struct, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(MOD, 'lab'))
sys.path.insert(0, os.path.join(MOD, 'director'))
import lab  # noqa: E402
import goto  # noqa: E402  (go: move your Guardian next to a bot)
import session  # noqa: E402  (what the host is told)
import phantom  # noqa: E402  (a second Guardian through the player pipeline)
import actions  # noqa: E402  (player actions for the second Guardian)
import brain  # noqa: E402  (the bot's brain)
import shot  # noqa: E402  (game window screenshots)
sys.path.insert(0, os.path.join(MOD, 'perf'))
import sampler  # noqa: E402  (passive frame timing: perf/frames-log.txt)

LOG = os.path.join(HERE, 'bodylab-log.txt')
DEF_TAG = 0x80E661E6  # 56578 eboot address, unverified
GROUP = 0x41D61611  # 56578 eboot address, unverified
FRAME = 0xC2DACAF7  # 56578 eboot address, unverified
VDIR = os.path.join(HERE, 'variants')


def say(m=''):
    if m.startswith('SPAWNING') or m.startswith('DESPAWNING'):
        sampler.label('body lab: ' + m.split(' (')[0])
    line = f'{time.strftime("%H:%M:%S")} {m}'
    print(line)
    with open(LOG, 'a', encoding='utf-8') as f:
        f.write(line + '\n')
        f.flush()
        os.fsync(f.fileno())


def variants():
    if not os.path.exists(os.path.join(VDIR, 'variants.json')):     # the lab's own files, for the enemy bodies alone: never in the repository
        return []
    meta = json.load(open(os.path.join(VDIR, 'variants.json')))
    out = []
    for name in sorted(meta):
        out.append((name, open(os.path.join(VDIR, name + '.bin'), 'rb').read(), meta[name]))
    return out


def def_object(game):
    obj = lab.resident(game, DEF_TAG)
    if not obj:
        raise SystemExit(f'the enemy definition {DEF_TAG:#x} is not loaded (is the enemy content on, and are you in Rusted Lands?)')
    return obj


def positions(vs):
    """Word offsets where any variant differs from the original: the only words the lab ever touches. The loaded
    definition differs from the package bytes elsewhere (the loader fixes some fields up in memory), so the lab
    compares and writes only these."""
    orig = vs[0][1]
    return sorted({k for _, d, _ in vs[1:] for k in range(0, len(orig), 4) if d[k:k + 4] != orig[k:k + 4]})


def current(game, vs):
    obj = def_object(game)
    live = game.p.read(obj, len(vs[0][1]))
    pos = positions(vs)
    for i, (name, data, _) in enumerate(vs):
        if all(live[k:k + 4] == data[k:k + 4] for k in pos):
            return i, obj
    bad = [k for k in pos if all(live[k:k + 4] != d[k:k + 4] for _, d, _ in vs)]
    return None, (obj, bad)


def pick(vs, arg):
    if arg.isdigit() and int(arg) < len(vs):
        return int(arg)
    for i, (name, _, _) in enumerate(vs):
        if name.startswith(arg):
            return i
    raise ValueError(f'no variant {arg!r} (v lists them)')


def use(game, vs, i):
    obj = def_object(game)
    live = game.p.read(obj, len(vs[0][1]))
    pos = positions(vs)
    name, data, meta = vs[i]
    if meta.get('live_unsafe'):
        say(f'variant {name}: not written live ({meta["live_unsafe"]})')
        return False
    alien = [k for k in pos if all(live[k:k + 4] != d[k:k + 4] for _, d, _ in vs)]
    if alien:
        say(f'{len(alien)} of the {len(pos)} swap words hold something no variant has (first at +{alien[0]:#x}:'
            f' {live[alien[0]:alien[0] + 4].hex()}): not writing. Is the normal enemy package (v16) the one in the game?')
        return False
    n = 0
    for k in pos:
        if live[k:k + 4] != data[k:k + 4]:
            game.p.write(obj + k, data[k:k + 4])
            n += 1
    after = game.p.read(obj, len(data))
    ok = all(after[k:k + 4] == data[k:k + 4] for k in pos)
    say(f'variant {i} {name} in memory ({n} words written, {len(meta["swaps"])} Guardian parts){"" if ok else " -- VERIFY FAILED"}')
    return ok


SPECS = (0x80E661D2, 0x80E661D3)   # the squad specs (class 0x808012D9) that name the enemy definition | 56578, unverified
SPEC_AT = (0xE0, 0x240, 0x3A0)       # where each names it
PLAYER_DEF = 0x80A6A06C  # 56578 eboot address, unverified
# already known to crash in the lab: the base part and 0x80CD0D6E (null fields), 0x80CD18A9 (too big to swap live)
SKIP_SWEEP = ('809de53a', '80cd0d6e', '80cd18a9')


def set_specs(game, want):
    have_any = {DEF_TAG, PLAYER_DEF}
    n = 0
    for spec in SPECS:
        obj = lab.resident(game, spec)
        if not obj:
            say(f'squad spec {spec:#x} not loaded'); return False
        for at in SPEC_AT:
            cur = struct.unpack('<I', game.p.read(obj + at, 4))[0]
            if cur not in have_any:
                say(f'squad spec {spec:#x}+{at:#x} holds {cur:#x}, not a definition this lab knows: not writing'); return False
    for spec in SPECS:
        obj = lab.resident(game, spec)
        for at in SPEC_AT:
            game.p.write(obj + at, struct.pack('<I', want)); n += 1
    say(f'squad specs now spawn {want:#x} ({n} references)')
    return True


def spawn(game, gen, count, row=None):
    local, cl = game.clients()
    run, control = lab.run_folder()
    lines = [f'# matchmaking-bots body lab: gen {gen} count {count} row {row}']
    picked = []
    for c in cl:
        line = f'{c["h"]:#010x} {c["kind"]:#x} {c["sub"]} {int(c["A"] != 0xFFFFFFFF)} {int(c["B"] != 0xFFFFFFFF)}'
        if c['kind'] == 1 and c['A'] == lab.SQUAD_A and c['h'] == GROUP and lab.mine(c, local) and (row is None or c['sub'] == row):
            line += f' 0x8080071E {lab.squad_image(gen, count)}'
            picked.append(c['sub'])
        lines.append(line)
    if not picked:
        say('no squad rows to spawn (p in lab.py lists them)')
        return
    lst = os.path.join(run, 'crucible-bots-bodylab.txt')
    open(lst, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
    session.order(control, f'clients {FRAME:#x} {lst}\n')
    say(f'spawn gen {gen}: {count} per squad, rows {picked}')


def despawn(game):
    local, cl = game.clients()
    run, control = lab.run_folder()
    lines = ['# matchmaking-bots body lab: every squad row without a wave (despawn)']
    for c in cl:
        lines.append(f'{c["h"]:#010x} {c["kind"]:#x} {c["sub"]} {int(c["A"] != 0xFFFFFFFF)} {int(c["B"] != 0xFFFFFFFF)}')
    lst = os.path.join(run, 'crucible-bots-bodylab.txt')
    open(lst, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
    session.order(control, f'clients {FRAME:#x} {lst}\n')
    say('despawn sent')


def cycle(game, vs, i, gen):
    """use variant i, spawn row 3, watch, despawn, watch: True if the game is still alive."""
    if not use(game, vs, i):
        return False
    say(f'SPAWNING with variant {vs[i][0]} (if the game dies now, this one crashed on spawn)')
    spawn(game, gen, 1, 3)
    lab.watch(game, 12)
    say(f'DESPAWNING variant {vs[i][0]} (if the game dies now, this one crashed on removal)')
    despawn(game)
    lab.watch(game, 8)
    lab.Game()  # raises if the game is gone
    say(f'variant {vs[i][0]}: survived spawn and removal')
    return True


def probe(game):
    import director
    director.HERE = HERE
    director.probe_entities(game)
    p = json.load(open(os.path.join(HERE, 'probe.json')))
    defs = {}
    for e in p.get('enemies', []):
        defs[e['definition']] = defs.get(e['definition'], 0) + 1
    say(f'probe: enemies by definition {defs} (details: bodylab/probe.json)')


def after_spawn(game, name):
    """After `t`: record what the new bots are built from and put you next to one, so you can look at it."""
    try:
        with open(os.path.join(HERE, f'parts-{name}.json'), 'w', encoding='utf-8') as f:
            json.dump(goto.dump_row(game, 3), f, indent=1)
        rows = goto.probe_row(game, 3)
        with open(os.path.join(HERE, f'probe-{name}.json'), 'w', encoding='utf-8') as f:
            json.dump(rows, f, indent=1)
        say(f'{name}: {len(rows)} bot(s) with a body in row 3; Guardian parts on the first: '
            f'{rows[0]["guardian_parts"] if rows else "-"} (bodylab/probe-{name}.json)')
        if rows:
            say(goto.go(game, 3))
    except Exception as exc:  # noqa: BLE001
        say(f'{name}: could not probe/move ({exc})')


def no_afk(game):
    """Switch off the client's inactivity kick (error.inactivity_timed_out, reason 0x12): the in-world prerequisite
    0x7608C0 asks 0x75F890(.., 0x12, timeout) with timeout = s32 [[0x2693DF8] + 0xD0 + 8] (ms; 0x34E340 returns the
    block); 0x75F890 adds 60 s of grace. Unattended runs have nobody on the pad, so the kick came ~1 min in."""
    try:
        blk = game.p.u(game.base + 0x2693DF8, 'Q')
        if not blk:
            say('no-afk: tunables block not there yet')
            return
        a = blk + 0xD0 + 8
        old = game.p.u(a, 'i')
        if old != 0x7FFFFFFF:
            game.p.write(a, struct.pack('<i', 0x7FFFFFFF))
            say(f'no-afk: inactivity timeout {old} ms -> off')
    except OSError as exc:
        say(f'no-afk: {exc}')


def main():
    open(LOG, 'a').close()
    say('body lab start')
    if '--attach' not in sys.argv:
        os.environ['CB_NO_DIRECTOR'] = '1'
        r = subprocess.run([sys.executable, '-u', os.path.join(MOD, 'quick', 'quick_test.py'), '135', '--no-spawn'])
        if r.returncode:
            sys.exit('Could not get into the map.')
        time.sleep(5)
    game = lab.Game()
    no_afk(game)
    subprocess.run([sys.executable, '-u', os.path.join(HERE, 'noafk.py')])   # + the prerequisite hook
    sampler.start(game, 'body lab')
    vs = variants()
    try:   # the enemy definition matters only for the enemy-body commands; the Guardian commands work without it
        if not vs:
            raise SystemExit('there are no variants here')
        obj = def_object(game)
        open(os.path.join(HERE, 'live-def.bin'), 'wb').write(game.p.read(obj, len(vs[0][1])))
        cur, info = current(game, vs)
        say(f'{len(vs)} variants, {len(positions(vs))} swap words; in memory now: '
            f'{vs[cur][0] if cur is not None else f"unknown ({len(info[1])} swap words differ)"} (copy: bodylab/live-def.bin)')
    except SystemExit as exc:
        say(f'(enemy definition not loaded: {exc}; enemy-body commands will not work)')
    gen = int(time.time()) % 100000 * 10 + 7
    print(__doc__.split('Commands:')[1])
    # --do "cmd1;cmd2": run these commands, then end (unattended: auto-guardian.bat)
    script = None
    if '--do' in sys.argv:
        script = [c.strip() for c in sys.argv[sys.argv.index('--do') + 1].split(';') if c.strip()] + ['q']
    while True:
        try:
            if script is not None:
                line = script.pop(0)
                say(f'(auto) body> {line}')
                cmd = line.replace(':', ' ').split()
            else:
                cmd = input('body> ').split()
        except EOFError:
            break
        if not cmd:
            continue
        no_afk(game)
        try:
            if cmd[0] == 'q':
                break
            elif cmd[0] in ('v', 'use', 's', 't') and not vs:
                say(f'{cmd[0]}: an enemy-body command, and there are no variants here (bodylab/variants)')
            elif cmd[0] == 'v':
                cur, _ = current(game, vs)
                for i, (name, _, meta) in enumerate(vs):
                    print(f'  {i:2} {"*" if i == cur else " "} {name}  ({len(meta["swaps"])} parts)')
            elif cmd[0] == 'use':
                use(game, vs, pick(vs, cmd[1]))
            elif cmd[0] == 's':
                count = int(cmd[1]) if len(cmd) > 1 else 1
                row = int(cmd[2]) if len(cmd) > 2 else None
                cur, _ = current(game, vs)
                say(f'SPAWNING with variant {vs[cur][0] if cur is not None else "?"} (if the game dies now, this one crashed)')
                gen += 1
                spawn(game, gen, count, row)
                lab.watch(game, 12)
            elif cmd[0] == 't':
                i = pick(vs, cmd[1])
                count = int(cmd[2]) if len(cmd) > 2 else 1
                if use(game, vs, i):
                    say(f'SPAWNING with variant {vs[i][0]} (if the game dies now, this one crashed)')
                    gen += 1
                    spawn(game, gen, count, 3)
                    lab.watch(game, 12)
                    say(f'variant {vs[i][0]}: survived the spawn')
                    after_spawn(game, vs[i][0])
            elif cmd[0] == 'x':
                despawn(game)
                lab.watch(game, 8)
            elif cmd[0] == 'sweep':
                start = int(cmd[1]) if len(cmd) > 1 else 0
                for i, (name, _, meta) in enumerate(vs):
                    if i < start or len(meta['swaps']) != 1 or any(k in name for k in SKIP_SWEEP):
                        continue
                    gen += 1
                    if not cycle(game, vs, i, gen):
                        break
                use(game, vs, 0)
                say('sweep done')
            elif cmd[0] == 'dup':
                if set_specs(game, PLAYER_DEF):
                    say('SPAWNING your Guardian definition (if the game dies now, dup crashed)')
                    gen += 1
                    spawn(game, gen, 1, 3)
                    lab.watch(game, 12)
                    say('dup: survived the spawn')
            elif cmd[0] == 'undup':
                set_specs(game, DEF_TAG)
            elif cmd[0] == 'guardian':
                # a second Guardian, live: the client's own add-player call on the sim thread (phantom.add_live)
                # wait for YOUR Guardian's body first (21:20: the unattended run got here while it was still spawning)
                t_w = time.time()
                while time.time() - t_w < 180:
                    try:
                        p0 = phantom.players(game)['players'][0]
                        if isinstance(p0.get('position'), list):
                            break
                    except (OSError, IndexError):
                        pass
                    time.sleep(2)
                else:
                    raise OSError('your Guardian has no body after 3 minutes; not adding a second one')
                if time.time() - t_w > 1:
                    say(f'  your Guardian has a body after {time.time() - t_w:.0f} s; settling 8 s')
                    time.sleep(8)
                st = phantom.players(game)
                say('second Guardian (live add): ' + phantom.line(st))
                used = int(st['bits'], 16)
                have = next((r['i'] for r in st['players'] if r['i'] > 0 and r['active']), None)
                report = {'before': st}
                if have is not None:
                    index = have
                    say(f'  player {index} already exists (added earlier); giving it your character')
                else:
                    index = next(i for i in range(1, 20) if not used >> i & 1)
                    rec, src, cands = phantom.build_record(game)
                    say(f'  record for player {index}: {src}')
                    report.update({'source': src, 'record': rec.hex(), 'candidates': cands})
                    report['result'] = phantom.add_live(game, index, rec, say)
                report['index'] = index
                r1 = phantom.player0(game) + index * phantom.STRIDE
                if game.p.u(r1 + 0x1660, 'I') == 0xFFFFFFFF:
                    report['dress'] = phantom.dress(game, index, say)
                if game.p.u(r1 + 0x644, 'I') == 0xFFFFFFFF:
                    report['spawn'] = phantom.spawn_body(game, index, say)
                seen, t0, poked, body = None, time.time(), False, None
                while time.time() - t0 < 30:
                    try:
                        st = phantom.players(game)
                        cur = phantom.line(st)
                        me = next((r for r in st['players'] if r['i'] == index), None)
                        if me and isinstance(me.get('position'), list):
                            body = me['position']
                        elif False:
                            r = phantom.player0(game) + index * phantom.STRIDE
                            game.p.write(r + 0x0C, struct.pack('<I', game.p.u(r + 0x0C, 'I') | 3))
                            poked = True
                            say(f'  no body after 4 s: set player {index} spawn word (+0x0C |= 3)')
                    except OSError as exc:
                        cur = f'read failed ({exc})'
                    if cur != seen:
                        say('  ' + cur)
                        seen = cur
                    if body:
                        break
                    time.sleep(1)
                report['after'] = st
                with open(os.path.join(HERE, 'guardian.json'), 'w', encoding='utf-8') as f:
                    json.dump(report, f, indent=1)
                if body:
                    goto.move_player_to(game, body)
                    say(f'SECOND GUARDIAN has a body at {body}: moved you 4 m from it')
                else:
                    say('no body for the second Guardian (bodylab/guardian.json has every gate)')
            elif cmd[0] == 'discover':
                st = phantom.players(game)
                idx = next((r['i'] for r in st['players'] if r['i'] > 0 and r['active']), None)
                if idx is None:
                    say('discover: no second player (run guardian first)')
                else:
                    actions.discover(game, idx, say)
                    say('discover: done (bodylab/actions-discovery.json)')
            elif cmd[0] == 'fireeye':
                # fireeye[:bot[:target]]: bot shoots at target from its own eye; target drops -> fire-eye.json
                import firetest
                st = phantom.players(game)
                live_ = [r['i'] for r in st['players'] if r['i'] > 0 and r['active'] and r['unit_644'] not in (0, 0xFFFFFFFF)]
                b_ = int(cmd[1]) if len(cmd) > 1 else (live_[0] if live_ else None)
                t_ = int(cmd[2]) if len(cmd) > 2 else 0
                if b_ is None:
                    say('fireeye: no bot with a body')
                else:
                    firetest.fire_eye(game, b_, say, target=t_)
            elif cmd[0] == 'inventory':
                # inventory: objects that point at players 0..2's units (weapons?) -> inventory.json
                import firetest
                firetest.inventory(game, say)
            elif cmd[0] == 'nresp':
                # nresp:N: kill bot N (drop under the map) and let the GAME respawn it (action +0x34.. bytes)
                import firetest
                firetest.native_respawn(game, int(cmd[1]) if len(cmd) > 1 else 1, say)
            elif cmd[0] == 'handles':
                # handles[:a[:b]]: object handles in two players' units side by side (shared = same object)
                import firetest
                firetest.compare_handles(game, say, int(cmd[1]) if len(cmd) > 1 else 0, int(cmd[2]) if len(cmd) > 2 else 1)
            elif cmd[0] == 'kill':
                # kill:N: drop bot N under the map (tests respawn)
                import firetest
                firetest.drop(game, int(cmd[1]) if len(cmd) > 1 else 1)
                say(f'kill: dropped player {cmd[1] if len(cmd) > 1 else 1} under the map')
            elif cmd[0] == 'p0log':
                # p0log[:SECS]: your action + fire control every 50 ms (with the R2 pad replay) -> p0log.json
                import firetest
                firetest.p0log(game, say, float(cmd[1]) if len(cmd) > 1 else 30.0)
            elif cmd[0] == 'showfire':
                # showfire[:bot]: bot in front of your camera, firing; shot-showfire-*.bmp
                import firetest
                firetest.showfire(game, int(cmd[1]) if len(cmd) > 1 else 1, say)
            elif cmd[0] == 'ammocmp':
                # ammocmp[:bot]: values your weapons have that the bot's lack -> ammo-compare.json
                import firetest
                firetest.ammo_compare(game, say, 0, int(cmd[1]) if len(cmd) > 1 else 1)
            elif cmd[0] == 'giveammo':
                # giveammo[:bot]: copy them into the bot's objects (all bots with bodies when no index)
                import firetest
                st = phantom.players(game)
                targets_ = [int(cmd[1])] if len(cmd) > 1 else [r['i'] for r in st['players'] if r['i'] > 0 and r['active'] and r['unit_644'] not in (0, 0xFFFFFFFF)]
                for t_ in targets_:
                    try:
                        firetest.give_ammo(game, say, t_)
                    except OSError as exc:
                        say(f'giveammo: bot {t_}: {exc}')
            elif cmd[0] == 'ammoreport':
                import firetest
                firetest.ammo_report(game, say)
            elif cmd[0] == 'p0ammo':
                import firetest
                firetest.p0ammo(game, say, float(cmd[1]) if len(cmd) > 1 else 40.0)
            elif cmd[0] == 'ammoprobe':
                import firetest
                firetest.ammo_probe(game, say)
            elif cmd[0] == 'ammodrain':
                import firetest
                firetest.ammodrain(game, int(cmd[1]) if len(cmd) > 1 else 1, say)
            elif cmd[0] == 'ammohunt':
                import firetest
                firetest.ammohunt(game, int(cmd[1]) if len(cmd) > 1 else 1, say)
            elif cmd[0] == 'ammopath':
                import firetest
                firetest.ammo_path(game, say, int(cmd[1]) if len(cmd) > 1 else 1)
            elif cmd[0] == 'deathwatch':
                import firetest
                firetest.deathwatch(game, say, float(cmd[1]) if len(cmd) > 1 else 300.0)
            elif cmd[0] == 'bodyteam':
                # bodyteam:A:B  -> bodies of team-A bots (brain.team_of 0) get team slot A, team-B bots slot B
                a_, b2_ = int(cmd[1]), int(cmd[2])
                phantom.BODY_TEAM_FN = lambda i, a_=a_, b2_=b2_: a_ if brain.team_of(i) == 0 else b2_
                say(f'  bodyteam: team A bodies slot {a_}, team B bodies slot {b2_}')
            elif cmd[0] == 'gameteams':
                # gameteams:A:B  -> game team bytes for brain team A / B (default 0:1; 0:0 = everyone friendly)
                brain.GAME_TEAM = {0: int(cmd[1]), 1: int(cmd[2])}
                say(f'  gameteams: {brain.GAME_TEAM}')
            elif cmd[0] == 'teams':
                import firetest
                firetest.teams(game, say)
            elif cmd[0] == 'setteam':
                import firetest
                firetest.setteam(game, int(cmd[1]), int(cmd[2]), say)
            elif cmd[0] == 'localize':
                import firetest
                firetest.localize(game, int(cmd[1]) if len(cmd) > 1 else 2, say)
            elif cmd[0] == 'teamprobe':
                # teamprobe: unit bytes that split players from enemy squad units (spawn a wave first: s)
                import firetest
                firetest.teamprobe(game, say)
            elif cmd[0] in ('trigdiff', 'trigdiff2'):
                # trigdiff [bot]: does +0x30 fire? ammo-style counters in the bot's own objects (trig-diff.json)
                import firetest
                st = phantom.players(game)
                live_ = [r['i'] for r in st['players'] if r['i'] > 0 and r['active'] and r['unit_644'] not in (0, 0xFFFFFFFF)]
                idx = (live_[0] if live_ else None) if cmd[0] == 'trigdiff2' or len(cmd) < 2 else int(cmd[1])
                if idx is None:
                    say('trigdiff: no bot with a body')
                else:
                    if cmd[0] == 'trigdiff2':      # trigdiff2[:OFFSET hex]: which action float fires (default 0x30)
                        firetest.trigdiff2(game, live_[0], say, off=int(cmd[1], 16) if len(cmd) > 1 else 0x30,
                                           held=[int(x, 16) for x in cmd[2:]])
                    else:
                        firetest.trigdiff(game, idx, say)
            elif cmd[0] == 'trig':
                # trig [bot]: your camera turns to the bot; the bot holds each trigger candidate (shot-trig-*.bmp)
                import firetest
                st = phantom.players(game)
                live_ = [r['i'] for r in st['players'] if r['i'] > 0 and r['active'] and r['unit_644'] not in (0, 0xFFFFFFFF)]
                idx = int(cmd[1]) if len(cmd) > 1 else (live_[0] if live_ else None)
                if idx is None:
                    say('trig: no bot with a body')
                else:
                    say(f'trig: {firetest.visual(game, idx, say)}')
            elif cmd[0] == 'firetest':
                # firetest [bot]: hold each action flag bit while the bot aims at you; diff for shots (fire-test.json)
                import firetest
                st = phantom.players(game)
                live_ = [r['i'] for r in st['players'] if r['i'] > 0 and r['active'] and r['unit_644'] not in (0, 0xFFFFFFFF)]
                idx = int(cmd[1]) if len(cmd) > 1 else (live_[0] if live_ else None)
                if idx is None:
                    say('firetest: no bot with a body')
                else:
                    firetest.run(game, idx, say)
                    say('firetest: done (bodylab/fire-test.json)')
            elif cmd[0] == 'probe-act':
                st = phantom.players(game)
                idx = next((r['i'] for r in st['players'] if r['i'] > 0 and r['active']), None)
                if idx is not None:
                    actions.probe(game, idx, say)
                    say('probe-act: done (bodylab/probe-act.json)')
            elif cmd[0] == 'idle-probe':
                # which words in the input records (eboot 0x273ED40, 4 x 0x2A0) and the local-player block
                # ([0x273EB28], 4 x 0x1A0) grow while nobody touches the pad: the inactivity timer candidates
                p_, b_ = game.p, game.base
                regions = {'input': (b_ + 0x273ED40, 0xA80), 'local': (p_.u(b_ + 0x273EB28, 'Q'), 0x680)}
                snaps = []
                for _ in range(4):
                    snaps.append({k: p_.read(a_, n_) for k, (a_, n_) in regions.items()})
                    time.sleep(2)
                out_ = {}
                for k in regions:
                    grow = []
                    for o_ in range(0, regions[k][1], 4):
                        vs_ = [struct.unpack_from('<I', s_[k], o_)[0] for s_ in snaps]
                        fs_ = [struct.unpack_from('<f', s_[k], o_)[0] for s_ in snaps]
                        if vs_[0] != vs_[-1]:
                            grow.append([hex(o_), [hex(v) for v in vs_], [round(f, 3) for f in fs_]])
                    out_[k] = grow
                with open(os.path.join(HERE, 'idle-probe.json'), 'w') as f_:
                    json.dump(out_, f_, indent=1)
                say(f'idle-probe: {len(out_["input"])} changing words in input records, {len(out_["local"])} in local block')
            elif cmd[0] == 'brain':
                st = phantom.players(game)
                idx = next((r['i'] for r in st['players'] if r['i'] > 0 and r['active']), None)
                if idx is None:
                    say('brain: no bot player')
                else:
                    secs = float(cmd[1]) if len(cmd) > 1 else 60
                    say(f'brain: driving player {idx} for {secs:.0f} s')
                    import threading
                    res_ = {}
                    th_ = threading.Thread(target=lambda: res_.setdefault('log', brain.Single(game, idx, say).run(secs)))
                    th_.start()
                    k_ = 0
                    while th_.is_alive():
                        th_.join(20)
                        if th_.is_alive():
                            k_ += 1
                            try:
                                shot.save(os.path.join(HERE, f'shot-brain-{k_}.bmp'))
                            except OSError as exc:
                                say(f'shot: {exc}')
                    log_ = res_.get('log', [])
                    with open(os.path.join(HERE, 'brain-log.json'), 'w') as f_:
                        json.dump(log_, f_, indent=1)
                    moved = (math.dist(log_[0]['pos'], log_[-1]['pos']) if len(log_) > 1 else 0)
                    say(f'brain: done, {len(log_)} samples, moved {moved:.1f} m net (bodylab/brain-log.json)')
            elif cmd[0] == 'shot':
                name = cmd[1] if len(cmd) > 1 else time.strftime('%H%M%S')
                try:
                    say('shot: ' + shot.save(os.path.join(HERE, f'shot-{name}.bmp')))
                except OSError as exc:
                    say(f'shot: {exc}')
            elif cmd[0] == 'bots':
                # bots N: make sure players 1..N exist with bodies (each one: add -> dress -> body)
                n_ = int(cmd[1]) if len(cmd) > 1 else 1
                t_w = time.time()   # your own body first (01:15: 'bots' ran while you were still spawning)
                while time.time() - t_w < 180:
                    try:
                        if isinstance(phantom.players(game)['players'][0].get('position'), list):
                            break
                    except (OSError, IndexError):
                        pass
                    time.sleep(2)
                if time.time() - t_w > 1:
                    time.sleep(8)
                # 22:05: each bot starts at a learned spawn point of its team's side (no drop + 10 s rebuilds later)
                spots_ = {}
                try:
                    import spawnmap as _sm, brain as _br
                    sm_ = _sm.SpawnMap()
                    if len(sm_.spawns) >= 4:
                        me_ = phantom.players(game)['players'][0].get('position')
                        pts_ = sorted((s_[:3] for s_ in sm_.spawns), key=lambda q: math.dist(q[:2], me_[:2]) if isinstance(me_, list) else 0)
                        half_ = len(pts_) // 2
                        mine_, theirs_ = pts_[:half_], pts_[half_:]
                        # never your own spot (a bot was once built on you), and each side's spots in turn
                        if isinstance(me_, list):
                            mine_ = [q for q in mine_ if math.dist(q[:2], me_[:2]) >= 6] or mine_
                        k_ = {0: 0, 1: 0}
                        for i2_ in range(1, n_ + 1):
                            tm_ = 0 if _br.team_of(i2_) == 0 else 1
                            side_ = mine_ if tm_ == 0 else theirs_
                            spots_[i2_] = side_[k_[tm_] % len(side_)]
                            k_[tm_] += 1
                        # 05:45: the spawn map is Rusted Lands'. In any other world (a strike) its points are
                        # meaningless and a body built at one would fall out of the world: only use spots near you
                        if isinstance(me_, list) and min(math.dist(q[:2], me_[:2]) for q in pts_) > 120:
                            say('bots: not on the spawn-map world (nearest learned spawn > 120 m): placing near you')
                            spots_ = {}
                except Exception as exc_:  # noqa: BLE001
                    say(f'bots: no spawn spots ({exc_}); placing near you')
                # with no learned spawns on a
                # map (First Light) every bot was built ON you, 11 bodies in one spot. Spread them: the map's learned
                # floor (spawnmap floor points) first, your team near you and theirs far, 4 m apart and 6 m from you;
                # else a ring around you.
                if not spots_:
                    try:
                        me_ = phantom.players(game)['players'][0].get('position')
                        import spawnmap as _sm, brain as _br
                        # only in a Crucible match (CB_TEAM_MODE, matchbots): PvE bots are your fireteam and stay by you
                        fl_ = [v[:3] for v in _sm.SpawnMap().floor.values()] if isinstance(me_, list) and os.environ.get('CB_TEAM_MODE') else []
                        fl_ = [q for q in fl_ if 6 <= math.dist(q[:2], me_[:2]) <= 150 and abs(q[2] - me_[2]) < 12]
                        fl_.sort(key=lambda q: math.dist(q[:2], me_[:2]))
                        def pick_(cands, k):
                            out = []
                            for q in cands:
                                if all(math.dist(q[:2], o[:2]) >= 4 for o in out):
                                    out.append(q)
                                if len(out) >= k:
                                    break
                            return out
                        n0_ = sum(1 for i2_ in range(1, n_ + 1) if _br.team_of(i2_) == 0)
                        mine_ = pick_(fl_, n0_)
                        theirs_ = pick_(list(reversed(fl_)), n_ - n0_)
                        if len(mine_) >= n0_ and len(theirs_) >= n_ - n0_:
                            a_, b_ = iter(mine_), iter(theirs_)
                            for i2_ in range(1, n_ + 1):
                                spots_[i2_] = list(next(a_) if _br.team_of(i2_) == 0 else next(b_))
                            say(f'bots: spread over the learned floor ({len(fl_)} points), not on you')
                        elif isinstance(me_, list):
                            r_ = max(3.5, 0.55 * n_)          # about 3 m between bots
                            for i2_ in range(1, n_ + 1):
                                ang_ = 2 * math.pi * i2_ / n_
                                spots_[i2_] = [me_[0] + r_ * math.cos(ang_), me_[1] + r_ * math.sin(ang_), me_[2] + 0.3]
                            say(f'bots: no learned floor on this map yet: a ring {r_:.1f} m around you, not on you')
                            # one of the five was put beside the ledge you stood on, and fell to his death
                            if os.environ.get('CB_MAP_KEY') and not os.environ.get('CB_TEAM_MODE'):
                                try:
                                    import floorspot
                                    for i2_, q_ in enumerate(floorspot.ring(me_, n_, os.environ['CB_MAP_KEY'], r_), 1):
                                        spots_[i2_] = q_
                                    say('bots: each on floor of the walking map: ' + ' '.join('[%.1f, %.1f, %.1f]' % tuple(q_) for q_ in spots_.values()))
                                except (OSError, KeyError, ValueError, IndexError) as exc_:
                                    say(f'bots: the ring is not checked for floor ({exc_})')
                    except Exception as exc_:  # noqa: BLE001
                        say(f'bots: could not spread the bots ({exc_}); placing near you')
                if os.environ.get('CB_MAP_KEY') and not os.environ.get('CB_TEAM_MODE'):
                    try:
                        import floorspot
                        floorspot.coming(os.environ['CB_MAP_KEY'], n_)
                    except OSError as exc_:
                        say(f'bots: bots-coming.json not written ({exc_})')
                if os.environ.get('CB_SHARED_BOTS') == '1':   # bots every player sees: players of the fireteam's session
                    import together
                    try:
                        together.play_along(game, lab.run_folder()[1], n_, say, at=spots_)
                    except OSError as exc:
                        say(f'bots: {exc}')
                    say('bots: ' + phantom.line(phantom.players(game)))
                    continue
                for i_ in range(1, n_ + 1):
                    st_ = phantom.players(game)
                    rec_ = next((r for r in st_['players'] if r['i'] == i_), None)
                    if rec_ and rec_['active'] and rec_['unit_644'] not in (0, 0xFFFFFFFF):
                        continue
                    if rec_ and rec_['active']:
                        # 04:36: an existing bot without a body (an enemy killed it): building it a body crashed
                        # the game (0x65B7F2) four times tonight. Leave it; only brand-new players get bodies here.
                        say(f'bots: player {i_} exists without a body: not rebuilt (crash risk)')
                        continue
                    try:
                        phantom.add_bot(game, say, i_, at=spots_.get(i_))
                    except OSError as exc:
                        say(f'bots: player {i_}: {exc}')
                        break
                say('bots: ' + phantom.line(phantom.players(game)))
            elif cmd[0] in ('brains', 'brainshp', 'brainsdw', 'brainsdn'):
                # brains SECS: every bot gets a brain; even players are team A (with you, player 0), odd team B
                secs = float(cmd[1]) if len(cmd) > 1 else 60
                st_ = phantom.players(game)
                # every active bot, with a body or not (dead ones get rebuilt by run_team after 6 s)
                bots_ = [r['i'] for r in st_['players'] if r['i'] > 0 and r['active']]
                say(f'brains: {bots_} for {secs:.0f} s')
                if not bots_:
                    continue
                watch_ = None
                if cmd[0] == 'brainshp':     # + watch for fields that drop and regenerate (shield / health)
                    import firetest          # brainshp:SECS[:FOCUS]: watch FOCUS (default players 0-2)
                    if len(cmd) > 2:
                        brain.FOCUS = int(cmd[2])
                        watch_ = firetest.HpWatch(game, players=(int(cmd[2]),))
                    else:
                        watch_ = firetest.HpWatch(game)
                if cmd[0] == 'brainsdn':     # + down watch: what drops to 0 when a (local) bot goes down
                    import firetest
                    watch_ = firetest.DownWatch(game, players=tuple(bots_))
                if cmd[0] == 'brainsdw':     # + death watch; team B hunts you so your deaths show the dead fields
                    import firetest
                    watch_ = firetest.DeathWatch(game)
                    brain.FOCUS = int(cmd[2]) if len(cmd) > 2 else 0
                log_ = brain.run_team(game, bots_, say, secs, shot_every=20, shot_dir=HERE, shot_fn=shot.save, watch=watch_)
                with open(os.path.join(HERE, 'brains-log.json'), 'w') as f_:
                    json.dump(log_, f_, indent=1)
                say(f'brains: done ({len(log_)} samples; bodylab/brains-log.json)')
            elif cmd[0] == 'wait':
                time.sleep(float(cmd[1]) if len(cmd) > 1 else 5)
            elif cmd[0] == 'parts':
                row = int(cmd[1]) if len(cmd) > 1 else 3
                rows = goto.dump_row(game, row)
                with open(os.path.join(HERE, f'parts-row{row}.json'), 'w', encoding='utf-8') as f:
                    json.dump(rows, f, indent=1)
                say(f'row {row}: {len(rows)} member(s); bodylab/parts-row{row}.json')
            elif cmd[0] == 'go':
                say(goto.go(game, int(cmd[1]) if len(cmd) > 1 else 3))
            elif cmd[0] == 'w':
                lab.watch(game, 10)
            elif cmd[0] == 'probe':
                probe(game)
            else:
                print(__doc__.split('Commands:')[1])
        except (OSError, ValueError) as exc:
            say(f'{exc}')
            if isinstance(exc, OSError):
                try:
                    game = lab.Game()
                except SystemExit as e:
                    say(f'the game is gone ({e})')
                    break
    say('body lab end')


if __name__ == '__main__':
    main()
