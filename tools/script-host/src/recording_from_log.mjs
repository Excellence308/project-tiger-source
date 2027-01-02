// SPDX-FileCopyrightText: Copyright 2027 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A recording (recorder.mjs) made from an activity-host.log, for faults from before there were recordings. It is a
// reconstruction: the log has no ticks (one per 0.1 s is assumed), names the areas and not the bundles, and says nothing of
// kills and deeds on a patrol. tools/recordings.mjs says how far such a recording follows the original.

const ROW = String.raw`0x([0-9a-f]+)\/0x([0-9a-f]+)\/(\d+)`;
const LINE = /^(\S+Z)\s+\w+ (?:conn\{s=(\d+) [^}]*\}: )?d1_activity_host(?:::(\w+))?: (?:⭐ )?(.*)$/;
const SPAWNED = new Set([566, 2014]);
const DIED = 2079;
const TRIGGER = 3403; // has a line of its own, with the trigger's name
const FILM = new Map([[891, "cinematic_finished"], [1726, "cinematic_skipped"]]);

export function parseHostLog(text) {
  const out = [];
  for (const raw of text.split("\n")) {
    const m = LINE.exec(raw.replace(/\x1b\[[0-9;]*m/g, ""));
    if (m) out.push({ at: Date.parse(m[1]), conn: m[2], from: m[3] ?? "", text: m[4] });
  }
  return out;
}

// The missions a log has: [{ world, index, conn, line, instance }], public areas' own runs left out.
export function missionsOf(log) {
  const runs = [];
  const instance = new Map();
  log.forEach(({ conn, text }, line) => {
    const shared = /^shared instance (0x[0-9a-f]+): slot \d+/.exec(text);
    if (shared) instance.set(conn, shared[1]);
    const m = /^script bridge: activity (\d+) is (\w+) .*starting its sidecar/.exec(text);
    if (m && !m[2].startsWith("ambient_")) runs.push({ world: m[2], index: Number(m[1]), conn, line, instance: instance.get(conn) });
  });
  return runs;
}

// What the host told the scripts of `run`, as [{ t (s since the scripts' start), msg | said | squad | incident | area }], in order.
export function eventsOf(log, run, { bundles }) {
  const conns = new Set([run.conn]);
  const account = new Map();
  const mine = new Set();
  const left = new Set();
  const out = [];
  let start;
  let hold; // the clock stands while the client is moved
  let held = 0;
  let wiped = false;
  const lastOf = new Map();
  for (let i = 0; i < log.length; i++) {
    const { at, conn, from, text } = log[i];
    let m;
    if ((m = /^connection \d+ is account (0x[0-9a-f]+)/.exec(text))) {
      account.set(conn, m[1]);
      if (conns.has(conn)) mine.add(m[1]);
    }
    if (run.instance && text.startsWith(`shared instance ${run.instance}: slot `)) {
      conns.add(conn);
      if (account.has(conn)) mine.add(account.get(conn));
    }
    if (i < run.line) continue;
    if (conns.has(conn) && /closed by the client|^shared instance .*connection \d+ left/.test(text)) {
      left.add(conn);
      if ([...conns].every((c) => left.has(c))) break;
    }
    const mission = conns.has(conn);
    const party = mission || mine.has(account.get(conn));
    if (mission && /scripts start \(/.test(text)) start ??= at;
    const t = start === undefined ? 0 : (at - start - held - (hold === undefined ? 0 : at - hold)) / 1000;
    const push = (e) => out.push({ t, ...e });
    const row = (k = 1) => ({ bundle: Number.parseInt(m[k], 16), type_index: Number(m[k + 2]) });
    const once = (msg) => {
      // the same report by two of the party's connections
      const id = JSON.stringify(msg);
      if (at - (lastOf.get(id) ?? -Infinity) < 500) return;
      lastOf.set(id, at);
      push({ msg });
    };
    if (from === "sense" && party && (m = new RegExp(`^squad ${ROW} live members -?\\d+ -> (\\d+)`).exec(text))) {
      if (bundles.has(Number.parseInt(m[1], 16))) push({ squad: row(), live: Number(m[4]) });
    } else if (from === "state" && party && (m = new RegExp(`^player trigger ${ROW} reported`).exec(text))) {
      if (bundles.has(Number.parseInt(m[1], 16))) once({ type: "trigger", ...row() });
    } else if (from === "state" && mission && (m = /^incident (\d+) reported by the client/.exec(text))) push({ incident: Number(m[1]), conn });
    else if (from === "state" && party && (m = /^public instance .*: incidents \[([\d, ]+)\] → mission/.exec(text))) {
      for (const id of m[1].split(", ")) push({ incident: Number(id), conn });
    } else if (from === "state" && party && (m = /^public instance .*: interaction (0x[0-9a-f]+) → mission/.exec(text))) {
      push({ use: { type: "interaction", names: [Number(m[1])] }, conn });
    } else if (from === "state" && mission && (m = /^client is now in slice set (\d+)/.exec(text))) push({ area: Number(m[1]) });
    if (from !== "script_bridge" || !mission) continue;
    if ((m = /^script bridge: \w+ mission phase (\d+) "(\w+)"/.exec(text))) {
      // The scripts begin their step again once they are told of the wipe.
      if (wiped) push({ msg: { type: "hard_wipe" } });
      wiped = false;
      push({ said: { type: "phase", index: Number(m[1]), name: m[2] } });
    } else if (/the scripts report every player dead/.test(text)) push({ said: { type: "all_dead" } });
    else if (/hard wipe: reset list/.test(text)) wiped = true;
    else if (/^script bridge: \w+ complete; host incidents/.test(text)) push({ said: { type: "activity_complete" } });
    else if (/the script clock holds until it arrives/.test(text)) hold ??= at;
    else if (/the script clock runs again/.test(text) && hold !== undefined) {
      held += at - hold;
      hold = undefined;
    } else if (/player-row sense .*: ready/.test(text)) push({ ready: true });
    else if ((m = /: random seed (\d+)$/.exec(text))) out.seed = Number(m[1]);
    else if ((m = new RegExp(`^script bridge: player monitor ${ROW} count \\d+ -> (\\d+)`).exec(text))) push({ msg: { type: "player_monitor", ...row(), count: Number(m[4]) } });
    else if ((m = new RegExp(`^squad ${ROW} sense state (\\d+)`).exec(text))) push({ msg: { type: "squad_state", ...row(), state: Number(m[4]) } });
    else if ((m = new RegExp(`^squad ${ROW} generation \\d+: lost \\[([^\\]]*)\\], (-?\\d+) at its area, engaged (\\w+)`).exec(text))) {
      push({ squad: row(), lost: m[4].split(",").filter(Boolean).map(Number), atArea: Math.max(0, Number(m[5])), engaged: m[6] === "true" });
    } else if ((m = new RegExp(`^member ${ROW} state: incarnation (-?\\d+), script cookie (-?\\d+) at atom (-?\\d+), failed (\\w+)`).exec(text))) {
      push({ msg: { type: "actor_state", ...row(), generation: Number(m[4]), cookie: Number(m[5]), pc: Number(m[6]), failed: m[7] === "true" } });
    } else if ((m = new RegExp(`^member ${ROW} (second )?health ([\\d.]+)`).exec(text))) push({ msg: { type: m[4] ? "actor_shield" : "actor_health", ...row(), fraction: Number(m[5]) } });
    else if ((m = new RegExp(`^member ${ROW} drop (\\d+) (taken|done)`).exec(text))) push({ msg: { type: "actor_drop_ack", ...row(), drop_id: Number(m[4]), in_progress: m[5] === "taken" } });
    else if ((m = new RegExp(`^member ${ROW} events 0b([01]+) of \\[([^\\]]+)\\]`).exec(text))) push({ msg: { type: "actor_events", ...row(), counts: m[5].split(",").map(Number), fired: Number.parseInt(m[4], 2) } });
    else if ((m = new RegExp(`^device ${ROW} (?:is at|goes to) ([\\d.]+), counter (-?\\d+)`).exec(text))) push({ msg: { type: "device", ...row(), position: Number(m[4]), position_stamp: Number(m[5]) } });
    else if ((m = new RegExp(`^hop-on ${ROW} is on (something|nothing)`).exec(text))) push({ msg: { type: "hop_on", ...row(), active: m[4] === "something" } });
    else if ((m = new RegExp(`^ghost link ${ROW} epoch (-?\\d+): (not )?scanned`).exec(text))) push({ msg: { type: "ghost_scan", ...row(), done: !m[5], epoch: Number(m[4]) } });
    else if ((m = /^object .*: Object(Alive|Held) \{ bundle: (\d+), type_index: (\d+), (?:alive|held): (\w+)/.exec(text))) {
      const on = m[4] === "true";
      push({ msg: { type: m[1] === "Alive" ? "object_alive" : "object_held", bundle: Number(m[2]), type_index: Number(m[3]), ...(m[1] === "Alive" ? { alive: on } : { held: on }) } });
    } else if ((m = /^script bridge: interaction 0x([0-9a-f]+) at (?:Some\(\[([^\]]+)\]\)|None) by /.exec(text))) {
      const hash = Number.parseInt(m[1], 16);
      push({ use: { type: "interaction", names: hash ? [hash] : [], ...(m[2] ? { at: m[2].split(",").map(Number) } : {}) }, conn });
    }
  }
  out.members = conns;
  return out;
}

const keyOf = ({ bundle, type_index }) => `${bundle}/${type_index}`;

// Writes the run into `record` (a Recorder) while `handle` runs it: how many of a squad stand, and which film plays, only
// the scripts' own answers say. `slices`: the content's areas, [{ slice_set, bundles }].
export function rebuild(events, { handle, record, slices, members }) {
  const roster = new Map(); // squad -> bodies as the scripts placed it last
  const films = new Map();
  const told = new Set(); // squads whose losses are known: their own live count is not passed on
  const been = new Set();
  let ticks = 0;
  const give = (msg) => {
    record.input(msg);
    for (const m of handle(msg)) {
      for (const { item, kind, state = {} } of m.type === "rows" ? m.changes : []) {
        const key = `${item.bundle}/${item.typeIndex}`;
        if (kind === "squad") roster.set(key, state.roster ?? []);
        if (kind === "cinematic") state.playing ? films.set(key, { bundle: item.bundle, type_index: item.typeIndex }) : films.delete(key);
      }
    }
  };
  const label = (conn) => `p${[...members].indexOf(conn) + 1 || 1}`;
  const roll = (ready) => give({ type: "players", players: [...members].map((c, slot) => ({ key: label(c), slot, ready })) });
  const area = (set) => {
    const here = slices.find((s) => s.slice_set === set)?.bundles ?? [];
    for (const b of here) been.add(b);
    if (here.length > 0) give({ type: "active_bundles", bundles: here, passed: [...been] });
  };
  let started = false;
  const early = [];
  const each = (e) => {
    if (e.said) record.output(e.said);
    else if (e.msg) give(e.msg);
    else if (e.use) give({ ...e.use, key: label(e.conn) });
    else if (e.ready) roll(true);
    else if (e.area !== undefined) area(e.area);
    else if (e.squad && e.live !== undefined) {
      if (!told.has(keyOf(e.squad))) give({ type: "squad_alive", ...e.squad, count: e.live });
    } else if (e.squad) {
      give({ type: "squad_at_area", ...e.squad, count: e.atArea });
      give({ type: "squad_engaged", ...e.squad, engaged: e.engaged });
      const cells = roster.get(keyOf(e.squad)) ?? [];
      if (!cells.some((n) => n > 0)) return;
      told.add(keyOf(e.squad));
      const lost = cells.map((n, i) => Math.min(n, e.lost[i] ?? 0));
      give({ type: "squad_tally", ...e.squad, tally: lost });
      give({ type: "squad_alive", ...e.squad, count: cells.reduce((a, n, i) => a + n - lost[i], 0) });
    } else if (SPAWNED.has(e.incident)) give({ type: "player_spawned", key: label(e.conn) });
    else if (e.incident === DIED) give({ type: "player_died", key: label(e.conn) });
    else if (FILM.has(e.incident)) {
      if (films.size === 1) give({ type: FILM.get(e.incident), ...[...films.values()][0], key: label(e.conn) });
    } else if (e.incident !== undefined && e.incident !== TRIGGER) give({ type: "incident", id: e.incident });
  };
  for (const e of events) {
    if (e.t <= 0) {
      // before the start the host holds back all but where the client is
      if (e.area !== undefined) early.unshift(e);
      else if (!e.said) early.push(e);
      continue;
    }
    if (!started) {
      started = true;
      roll(false);
      for (const a of early.filter((x) => x.area !== undefined).slice(0, 1)) area(a.area);
      give({ type: "start" });
      early.filter((x) => x.area === undefined).forEach(each);
    }
    for (; ticks < Math.floor(e.t * 10); ticks++) give({ type: "tick", now: ticks + 1 });
    each(e);
  }
}
