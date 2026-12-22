// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
// The beat table (ours): a generator turns one list of beats per lane into the lane's script. A beat is
//   a number                         seconds to wait
//   ["place", sq | [sq, task], ...]  task each squad that has one, then place it (the squads go in the export's row order)
//   ["tasks", [sq, task], ...]       re-task squads already out
//   ["member", row]                  place a squad member row on its own
//   ["dropin", pilot, sq | [sq, task], ...]  task each squad, then lower it by the pilot's cloud (the drop is its placement)
//   ["landed", pilot]                wait until the pilot has set its squads down
//   ["remove", sq, ...]              take placed squads away (a cloud once it is empty)
//   ["down", sq | /re/, ...]         wait until the squads, each placed by now, have been reported alive and have fallen (the shared wait)
//   ["downOpt", ...]                 the same, but a squad that was never placed counts as done (squads that only some routes place)
//   ["thin", sq, size, n]            wait until the squad, once reported alive, is down by n of size
//   ["trig", trigger]                wait for the party to reach the trigger (no cap: the squads must not come with nobody there)
//   ["reset", trigger, ...]          clear triggers
//   ["prop", obj, "create" | "delete" | number]
//   ["flag", name]                   set a bool of the encounter
//   ["wake", script]                 start another lane
//   ["raw", text]                    a line of script as it stands
// The task hashes, the gaps and the trigger-to-squad relations of the tables are the 56578 reference notes'; the rest is ours.

export const PRELUDE = `# A squad down by n of its size (ours: counted only once the client reported it alive).
def thinned(sq, size, n):
    return sq.was_reported_alive() and sq.alive_count() <= size - n`;

const placedFlag = (sq) => `placed_${sq.replace(/\W/g, "_")}`;

function rankOf(e) {
  if (!e._rank) {
    e._rank = new Map();
    e.rows.rows.forEach((r, i) => { if (!e._rank.has(r.name)) e._rank.set(r.name, i); });
  }
  return e._rank;
}

function flag(e, name) {
  if (!e.bools.some((b) => b.startsWith(`${name} =`))) e.bools.push(`${name} = false`);
}

const pairs = (e, args) => {
  const r = rankOf(e);
  return args.map((a) => (Array.isArray(a) ? a : [a, null])).sort((x, y) => (r.get(x[0]) ?? 0) - (r.get(y[0]) ?? 0));
};

const names = (e, args) => args.flatMap((a) => (a instanceof RegExp ? e.rows.bases(1, a) : [a]));

export function beats(e, list, ind = "    ") {
  const out = [];
  const put = (s) => out.push(...String(s).split("\n"));
  for (const b of list) {
    if (typeof b === "number") { put(`sleep(${b})`); continue; }
    const [kind, ...a] = b;
    switch (kind) {
      case "place":
        for (const [sq, t] of pairs(e, a)) {
          e.sq(sq);
          flag(e, placedFlag(sq));
          if (t) put(`${sq}.set_task("${t}")`);
          put(`${sq}.place()`);
          put(`${placedFlag(sq)} = true`);
        }
        break;
      case "tasks":
        for (const [sq, t] of pairs(e, a)) { e.sq(sq); put(`${sq}.set_task("${t}")`); }
        break;
      case "member": put(`${a[0]}.place()`); break;
      case "dropin":
        for (const [sq, t] of pairs(e, a.slice(1))) {
          e.sq(sq);
          flag(e, placedFlag(sq));
          if (t) put(`${sq}.set_task("${t}")`);
          put(`${a[0]}.drop_squad(${sq})`);
          put(`sleep_until(not ${a[0]}.is_dropping())`);
          put(`${placedFlag(sq)} = true`);
        }
        break;
      case "landed": put(`sleep_until(not ${a[0]}.is_dropping())`); break;
      case "remove": for (const sq of a) put(`${sq}.remove()`); break;
      case "down":
      case "downOpt": {
        const sqs = names(e, a);
        const one = (sq) => (kind === "down" ? `${placedFlag(sq)} and ${e.D(sq)}` : `(not ${placedFlag(sq)} or ${e.D(sq)})`);
        sqs.forEach((sq) => flag(e, placedFlag(sq)));
        put(`sleep_until(${sqs.map(one).join(" and ")})`);
        break;
      }
      case "thin":
        flag(e, placedFlag(a[0]));
        put(`sleep_until(${placedFlag(a[0])})`);
        put(`sleep_until(thinned(${a[0]}, ${a[1]}, ${a[2]}))`);
        break;
      case "trig": put(`sleep_until(${a[0]}.is_triggered())`); break;
      case "reset": for (const t of a) put(`${t}.reset()`); break;
      case "prop":
        if (a[1] === "create") put(`${a[0]}.create()`);
        else if (a[1] === "delete") put(`${a[0]}.delete_object()`);
        else put(`${a[0]}.set_device_position(${a[1]})`);
        break;
      case "flag": flag(e, a[0]); put(`${a[0]} = true`); break;
      case "wake": put(`${a[0]}.wake()`); break;
      case "raw": put(a[0]); break;
      default: throw new Error(`beat ${kind}`);
    }
  }
  return out.join(`\n${ind}`);
}

// One lane: a script that walks its beats.
export const lane = (e, name, list) => `script ${name}():\n    ${beats(e, list)}`;
