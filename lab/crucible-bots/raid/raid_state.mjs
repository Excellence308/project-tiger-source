// SPDX-License-Identifier: GPL-2.0-or-later
// raid_state.mjs - what stands where in the raid right now, for the bots.
//
// The raid's sidecar (sidecar.mjs) sees everything the raid's scripts make (rows) and everything the game reports back. This keeps the part a
// raider would see - which Conflux is lit, which Oracles are up, whether the Templar has his shield, which pillar waits
// for somebody - by the rows' own names, and writes it to content/generated/raid.json (at most 4 times a second, and
// every 2 s as a sign of life). The bots' raid sense (bodylab/raid.py) reads it; the rules live there, not here.
import { existsSync, readFileSync, renameSync, writeFileSync } from "node:fs";

const KIND = { squad: 1, member: 2, object: 4, sequence: 5, hopOn: 24, zone: 27, monitor: 28 };
// the boss's own casts, by name hash (FNV-1), as the scripts give them: script 0x18C23237, argument
const CASTS = new Map([[0xbf11d00f, "past"], [0x14d9d952, "future"], [0x3ca5f7f6, "expulsion"], [0x5f0a4b88, "detain"]]);

// the opening's plates
const PLATE = /^(left|right|center)_switch_pillar\.o_altar$/;

export function makeRaidState({ file, note = () => {} } = {}) {
    const s = { on: false, world: null, names: new Map(), phase: null, phaseAt: 0, now: 0, wipes: 0,
                objects: new Map(), squads: new Map(), hop: new Map(), mon: new Map(), zone: new Map(), held: new Map(), seq: new Map(), plates: new Map(), gone: new Map(),
                cast: null, dirty: false, wrote: 0, last: "" };
    const key = (i) => `${i.bundle >>> 0}:${i.typeIndex ?? i.type_index}`;
    s.load = (world, exportFile) => {
        s.on = false;
        if (!exportFile || !existsSync(exportFile)) return false;
        const ex = JSON.parse(readFileSync(exportFile, "utf8"));
        for (const b of ex.bundles ?? []) for (const r of b.rows ?? []) s.names.set(`${r.typeId}/${b.bundle >>> 0}:${r.typeIndex}`, r.name);
        s.world = world; s.on = true; s.dirty = true;
        note(`# raid: ${world}'s state goes to the bots (${file ?? "no file"})`);
        return true;
    };
    const nameOf = (kind, i) => s.names.get(`${kind}/${key(i)}`);
    const put = (map, name, value) => {
        const was = map.get(name);
        if (JSON.stringify(was) === JSON.stringify(value)) return;
        if (value === undefined) map.delete(name); else map.set(name, value);
        s.dirty = true;
    };
    // Whose a plate is: its device says who takes it (0.1 the party, 0.2 the Vex) and its timer how far they are. "taking" is
    // the party's, but only once the timer is full; "open" is nobody's: somebody has to stand on it.
    const plate = (side, st) => {
        const dev = st.device?.position ?? 0, run = st.objectTimer?.running;
        const who = dev > 0.15 ? "theirs" : dev <= 0.05 ? "dark" : run && run.rate > 0 ? "ours" : "open";
        const k = `${who} ${run ? `${run.startedAt} ${run.rate}` : ""}`;
        if (s.plates.get(side)?.k === k) return;
        s.plates.set(side, { k, who, full: who === "ours" ? s.now + (10 * run.seconds) / run.rate : 0 });
        s.dirty = true;
    };
    const plates = () => Object.fromEntries([...s.plates].map(([side, p]) => [side, p.who === "ours" && s.now < p.full ? "taking" : p.who]));
    // the sidecar's own changes
    s.rows = (msg) => {
        if (!s.on) return;
        for (const c of msg.changes ?? []) {
            if (!c.item || !c.state) continue;
            const st = c.state;
            if (c.kind === "object") {
                const n = nameOf(KIND.object, c.item);
                if (!n || n.startsWith("dynamic_object_candy")) continue;
                const was = s.objects.get(n);
                const up = st.present !== false && (st.incarnation ?? 1) > 0;
                // how it went stays known for a moment: an Oracle that is shot is taken away a third of a second later
                if (!up) { if (was) s.gone.set(n, { shot: !!was.dead, at: s.now }); put(s.objects, n, undefined); put(s.held, n, undefined); continue; }
                const pl = PLATE.exec(n);
                if (pl) plate(pl[1], st);
                const same = was && was.inc === (st.incarnation ?? 1);
                const run = st.objectTimer?.running;
                put(s.objects, n, { inc: st.incarnation ?? 1, dev: st.device?.position ?? (same ? was.dev : undefined),
                                    left: run && run.rate > 0 ? Math.round(run.seconds) : undefined,
                                    at: same && (!!run === (was.left !== undefined)) ? was.at : s.now, dead: same ? was.dead : undefined });
            } else if (c.kind === "squad") {
                const n = nameOf(KIND.squad, c.item);
                if (n) put(s.squads, n, { ...(s.squads.get(n) ?? {}), task: st.task });
            } else if (c.kind === "sequence") {
                const n = nameOf(KIND.sequence, c.item);
                if (n) put(s.seq, n, st.playing ? s.now : undefined);
            } else if (c.kind === "hopOn") {
                const n = nameOf(KIND.hopOn, c.item);
                if (n && !st.players && !st.filter) put(s.hop, n, undefined);
            } else if (c.kind === "actor" && st.commandScript) {
                const n = nameOf(KIND.member, c.item);
                const cs = st.commandScript;
                for (const a of cs.atoms ?? []) {
                    const what = a.atom === "ability" ? CASTS.get(Number(a.argument) >>> 0) : undefined;
                    if (n && what && (s.cast?.cookie !== cs.cookie || s.cast?.by !== n)) { s.cast = { by: n, what, at: s.now, cookie: cs.cookie }; s.dirty = true; }
                }
            }
        }
    };
    // the client's own reports, on their way to the scripts
    s.report = (m) => {
        if (!s.on) return;
        if (m.type === "tick" && typeof m.now === "number") { s.now = m.now; return; }
        if (m.type === "hard_wipe") {
            s.wipes += 1; s.cast = null;
            for (const map of [s.squads, s.hop, s.mon, s.zone, s.held, s.seq]) map.clear();
            s.dirty = true;
            return;
        }
        if (m.bundle === undefined) return;
        const at = (kind) => nameOf(kind, m);
        if (m.type === "object_alive") { const n = at(KIND.object), o = n && s.objects.get(n); if (o) put(s.objects, n, { ...o, dead: m.alive ? undefined : true }); }
        else if (m.type === "object_held") { const n = at(KIND.object); if (n) put(s.held, n, m.held ? (m.key ?? true) : undefined); }
        else if (m.type === "hop_on") { const n = at(KIND.hopOn); if (n) put(s.hop, n, m.active ? true : undefined); }
        else if (m.type === "player_monitor") { const n = at(KIND.monitor); if (n) put(s.mon, n, m.count || undefined); }
        else if (m.type === "safe_zone") { const n = at(KIND.zone); if (n) put(s.zone, n, m.inside || undefined); }
        // the client says "engaged" once for a squad and never takes it back; its state goes on: 1 calm, 2 it noticed something,
        // 3 it fights. Engaged here is now, not once: a Gorgon that calmed down (or a new one in its place) sees nobody.
        else if (m.type === "squad_alive") { const n = at(KIND.squad), q = n && s.squads.get(n); if (n) put(s.squads, n, { ...(q ?? {}), n: m.count, ...(m.count ? {} : { engaged: undefined, state: undefined }) }); }
        else if (m.type === "squad_state") { const n = at(KIND.squad), q = n && s.squads.get(n); if (n && q?.state !== m.state) put(s.squads, n, { ...(q ?? {}), state: m.state, engaged: m.state === 3 ? true : m.state === 1 ? undefined : q?.engaged }); s.urgent ||= m.state === 3 && !q?.engaged; }
        else if (m.type === "squad_engaged") {
            const n = at(KIND.squad), q = n && s.squads.get(n);
            if (n) put(s.squads, n, { ...(q ?? {}), sensed: !!m.engaged, engaged: m.engaged ? (q?.sensed ? q.engaged : true) : undefined });
            s.urgent ||= m.engaged && !q?.sensed;                                       // (a Gorgon leaves ten seconds: not a quarter of one for waiting)
        }
    };
    s.darkIs = (on) => { if (s.on && on !== s.dark) { s.dark = on; s.dirty = true; } };      // the scripts' hard wipe: nobody respawns
    s.phaseIs = (name) => { if (s.on && name && (name !== s.phase || true)) { s.phase = name; s.phaseAt = s.now; s.wiping = false; s.dirty = true; } };
    // everybody is dead: what goes away from here to the next phase is taken away, not shot (the coach's stars)
    s.wipeIs = (dead) => { if (s.on && !!dead !== !!s.wiping) { s.wiping = !!dead; s.dirty = true; } };
    s.state = () => ({
        world: s.world, dark: !!s.dark, phase: s.phase, phase_s: (s.now - s.phaseAt) / 10, wiping: !!s.wiping || undefined, now: s.now, wipes: s.wipes, cast: s.cast ? { by: s.cast.by, what: s.cast.what, ago: (s.now - s.cast.at) / 10, id: s.cast.cookie } : null,
        objects: Object.fromEntries([...s.objects].map(([n, o]) => [n, { inc: o.inc, dev: o.dev, left: o.left, up_s: (s.now - o.at) / 10, dead: o.dead }])),
        gone: Object.fromEntries([...s.gone].filter(([, g]) => s.now - g.at < 60).map(([n, g]) => [n, { shot: g.shot, ago: (s.now - g.at) / 10 }])),
        squads: Object.fromEntries([...s.squads].filter(([, q]) => (q.n ?? 0) > 0 || q.engaged)), hop: Object.fromEntries(s.hop), mon: Object.fromEntries(s.mon),
        plates: s.plates.size ? plates() : undefined, zone: Object.fromEntries(s.zone), held: Object.fromEntries(s.held), seq: Object.fromEntries([...s.seq].map(([n, t]) => [n, (s.now - t) / 10])),
    });
    s.write = (clock = Date.now()) => {
        if (!s.on || !file) return false;
        if (!(s.dirty && clock - s.wrote >= (s.urgent ? 40 : 250)) && clock - s.wrote < 2000) return false;
        s.wrote = clock; s.dirty = s.urgent = false;
        try { writeFileSync(file + ".tmp", JSON.stringify({ t: clock / 1000, ...s.state() })); renameSync(file + ".tmp", file); } catch { return false; }
        return true;
    };
    return s;
}
