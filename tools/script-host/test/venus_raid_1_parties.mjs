// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What a made-up party does in each part of the raid, as plain functions of the made-up client's world (venus_raid_1_client.mjs).
// Each maker returns a function to call once a tick; it forgets everything when the party was wiped.
const fresh = (make) => { let f, seen = -1; return (w) => { if (w.wiped !== seen) { seen = w.wiped; f = make(w); } f(w); }; };

// The opening: nobody stands on a plate until the Vex take one; then somebody goes there, kills the Praetorian and wins it back.
// kps Vex shot a second, a Praetorian on his way to a plate first when `keen` (else by chance); walks: seconds to a lost plate.
const PLATES = { left: 1, right: 1, center: 1 };
// A plate is the party's while its device says so and its timer has filled.
export const plateOurs = (w, s) => {
  const o = w.up(`${s}_switch_pillar.o_altar`); if (!o) return false;
  const seen = (w.plates ??= {})[s] ??= {}, m = /^run ([\d.]+)s x(-?[\d.]+)/.exec(o.tm ?? "");
  if (seen.tm !== o.tm || seen.dev !== (o.dev ?? 0) > 0.15) { seen.tm = o.tm; seen.dev = (o.dev ?? 0) > 0.15; seen.at = w.now; }
  return !!m && Number(m[2]) > 0 && (o.dev ?? 0) > 0.05 && (o.dev ?? 0) < 0.15 && (w.now - seen.at) / 10 >= Number(m[1]) / Number(m[2]);
};
export const opening = ({ kps = 0.5, keen = true, walks = 4, stats = {} } = {}) => { let acc = 0; const lostAt = {}; return (w) => {
  if (w.phase !== "landing_phase01" || w.now < 60) return;
  for (const s of Object.keys(PLATES)) {
    const o = w.up(`${s}_switch_pillar.o_altar`), mine = plateOurs(w, s);
    if (!mine && lostAt[s] === undefined && (o?.dev ?? 0) > 0.05) { lostAt[s] = w.now; stats.lost = (stats.lost ?? 0) + 1; }
    if (mine) lostAt[s] = undefined;
    w.monitor(`${s}_switch_pillar.pm_volume`, lostAt[s] !== undefined && w.now - lostAt[s] > walks * 10 ? 1 : 0);
  }
  const open = (w.up("vex_infinity_portal_gate")?.dev ?? 0) >= 0.5;                                          // they stand there a while, then go in
  if (open) { w.doorAt ??= w.now; w.monitor("landing_phase01.pm_phase00_gate_open", w.now - w.doorAt < 80 ? 1 : 0); }
  acc += kps / 10;
  while (acc >= 1) {
    acc -= 1;
    const all = w.alive((n) => !/cloud/.test(n)); if (!all.length) continue;
    const boss = keen ? all.filter((s) => /_leader$/.test(s.row.name)).sort((a, b) => w.toGo(a, a.alive[0]) - w.toGo(b, b.alive[0]))[0] : undefined;
    w.kill(boss && w.random() < 0.5 ? boss : all[Math.floor(w.random() * all.length)]);
  }
}; };
// The way to the Well.
export const corridor = () => { let at; return (w) => { if (w.phase !== "bridge_phase00") return; at ??= w.now; if (w.now === at + 200) w.monitor("bridge_phase00.pm_bridge00_encounter", 1); }; };

// A Conflux was lost: its blast is on everybody.
const blast = (w) => [...w.hopOns.values()].some((h) => /ho_blast$/.test(h.row.name) && h.state.players);

// The Confluxes against a party that kills kps Vex a second, the nearest to a block first; lose: nobody until a Conflux was lost once.
export const conflux = ({ kps = 0.6, lose = false, stats = {} } = {}) => fresh((w0) => {
  let acc = 0, back = w0.wiped ? w0.now + 150 : undefined;
  return (w) => {
  if (w.phase !== "bridge_phase01") return;
  if (back && !w.dead && w.now >= back) { back = undefined; w.monitor("bridge_phase00.pm_bridge00_encounter", 1); }
  if (blast(w)) { if (!w.dead) stats.lost = (stats.lost ?? 0) + 1; w.dead = true; }
  if (w.dead || (lose && !stats.lost)) return;
  if (w.now % 100 === 0) for (const side of ["left", "right"]) w.monitor(`pm_defense_deathsquad_${side}`, w.random() < 0.3 ? 1 : 0);
  stats.most = Math.max(stats.most ?? 0, w.alive((n) => /bridge_lvl/.test(n)).reduce((n, s) => n + s.alive.length, 0));
  acc += kps / 10;
  while (acc >= 1) {
    acc -= 1;
    const march = w.alive((n) => n.startsWith("sq_bridge_lvl")).map((s) => [Math.min(...s.alive.map((m) => w.toGo(s, m))), s]).sort((a, b) => a[0] - b[0]);
    const other = w.alive((n) => /panic|deathsquad/.test(n));
    const s = march.length && (march[0][0] < 12 || !other.length || w.random() < 0.6) ? march[0][1] : other[0];
    if (s) w.kill(s);
  }
};
});

// The Oracles: 4 to 9 s for one, and miss of them are missed; who is marked goes into the well.
export const oracles = ({ miss = 0.05, stats = {} } = {}) => fresh((w0) => {
  let acc = 0, marked = false, back = w0.wiped ? w0.now + 150 : undefined; const plan = new Map();
  return (w) => {
  if (w.phase !== "bridge_phase02") return;
  if (back && !w.dead && w.now >= back) { back = undefined; w.monitor("bridge_phase00.pm_bridge00_encounter", 1); }
  if (w.dead) { plan.clear(); return; }
  for (const o of w.objects.values()) if (/^vex_security_.*_destruct$/.test(o.row?.name ?? "") && o.present && o.alive) {
    const k = `${o.row.name}:${o.incarnation}`;
    if (!plan.has(k)) { plan.set(k, w.random() < miss ? Infinity : w.now + 40 + Math.floor(50 * w.random())); stats.seen = (stats.seen ?? 0) + 1; }
    if (w.now >= plan.get(k)) w.destroy(o.row.name);
  }
  // marked: into the well within 4 s; the Ritual takes who is still marked 8 s into it
  const hop = [...w.objects.values()].some((o) => /_hop_on$/.test(o.row?.name ?? "") && o.present);
  if (hop && !marked) { marked = w.now; stats.missed = (stats.missed ?? 0) + 1; w.say("PARTY", "marked"); }
  if (!hop) marked = false;
  const well = w.up("venus_raid_pit_p2.o_well");
  if (marked && well && w.now - marked > 40 && w.now - marked < 80) { w.monitor("venus_raid_pit_p2.pm_medium", 1); } else w.monitor("venus_raid_pit_p2.pm_medium", 0);
  acc += 0.5 / 10;
  while (acc >= 1) { acc -= 1; const s = w.alive((n) => /sniper|phase02|minotaur/.test(n)); if (s.length) w.kill(s[Math.floor(w.random() * s.length)]); }
};
});

// The Templar: his shield broken 30-45 s after it is up, somebody in the circle with chance block, need seconds of him without it.
const T = "venus_raid_ultra_hydra_teleport", shield = "ho_ultra_hydra_shield", relic = "bridge_phase03.venus_raid_relic_1.o_relic";
export const templar = ({ block = 0.7, need = 90, stats = {} } = {}) => fresh(() => {
  let hurt = 0, breakAt, acc = 0, t0; const plan = new Map(), circle = new Map();
  return (w) => {
  if (w.phase !== "bridge_phase03" || w.dead) return;
  t0 ??= w.now;
  const t = w.now - t0;
  if (t === 100) w.hold(relic, true);
  if (t === 700) w.hold(relic, false);
  if (t === 730) w.hold(relic, true);
  const boss = w.actors.get(w.row(2, "sq_ultra_hydra__boss").key);
  const h = [...w.hopOns.values()].find((x) => x.row.name === shield && x.row.bundle === w.row(2, "sq_ultra_hydra__boss").bundle);
  if (h?.active && h.state.once && !breakAt) breakAt = w.now + 300 + Math.floor(150 * w.random());
  if (breakAt && w.now >= breakAt && h?.active) { w.strip(shield); breakAt = undefined; }
  if (boss?.placed && !boss.dead && !boss.lateUntil && h && !h.active && t > 200) stats.hurt = hurt += 0.1;
  if (boss?.placed && !boss.dead && hurt >= need) { w.say("PARTY", `the Templar is dead (${hurt.toFixed(0)} s exposed)`); w.kill([...w.squads.values()].find((s) => s.row.name === "sq_ultra_hydra")); }
  for (let i = 0; i < 5; i++) {
    const c = w.up(`${T}[${i}].no_teleport_indicator`);
    if (c && circle.get(i)?.inc !== c.incarnation) circle.set(i, { inc: c.incarnation, at: w.random() < block ? w.now + 30 + Math.floor(40 * w.random()) : Infinity });
    w.monitor(`${T}[${i}].pm_teleport_area`, c && w.now >= circle.get(i).at ? 1 : 0);
  }
  for (const o of w.objects.values()) if (/^oracle\[\d\]._destruct$/.test(o.row?.name ?? "") && o.present && o.alive) {
    const k = `${o.row.name}:${o.incarnation}`;
    if (!plan.has(k)) plan.set(k, w.random() < 0.1 ? Infinity : w.now + 40 + Math.floor(50 * w.random()));
    if (w.now >= plan.get(k)) w.destroy(o.row.name);
  }
  acc += 0.4 / 10;
  while (acc >= 1) { acc -= 1; const s = w.alive((n) => /boss_adds|minotaur_adds/.test(n)); if (s.length) w.kill(s[Math.floor(w.random() * s.length)]); }
};
});

// The walk and the Labyrinth. unseen: nobody is seen; kill: a Gorgon sees the party and is killed in time, then a second; die: it is not.
export const gorgons = ({ how = "unseen" } = {}) => fresh((w0) => {
  const G = "venus_raid_cavern_harpy_patrol", C2 = "pit_phase00.pm_cavern02_encounter"; let start, walk, out;
  return (w) => {
  if (w.phase === "pit_phase01") {
    walk ??= w.now;
    if (w.now >= walk + 300) w.monitor(C2, 2);
    if (w.now >= walk + 500) w.monitor(C2, 6, true);
  }
  if (w.phase !== "pit_phase00" || w.dead) return;
  start ??= w.now + (w0.wiped ? 100 : 0);
  const t = w.now - start, now = how === "die" && w0.diedHere ? "kill" : how;
  const see = (i, at) => { if (t === at) w.engage(`${G}[${i}].sq_harpy_patrol`); };
  const slay = (i, at) => { if (t === at) w.kill(`${G}[${i}].sq_harpy_patrol`); };
  if (now === "kill") { see(0, 200); slay(0, 280); see(3, 400); slay(3, 480); }
  if (now === "die") { see(2, 200); if (t === 300) { w.dead = true; w0.diedHere = true; } }
  if (t >= 900 && !out) { out = w.now; w.trigger("pt_chasm"); }
};
});

// The jump: somebody lands after a minute, everybody after a minute and a half.
export const jump = () => { let at; return (w) => {
  if (w.phase !== "throne_phase00") return;
  at ??= w.now; const t = w.now - at;
  if (t === 50) w.trigger("pt_chasm");
  if (t === 250) w.trigger("pt_chasm_alt");
  if (t === 600) w.monitor("throne_phase00.pm_chasm_end", 1);
  if (t === 900) w.monitor("throne_phase00.pm_chasm_end", 6, true);
}; };

// The Gatekeepers. hold: a Guardian stands on both pillars; leave: the pillar of the past is left alone after its gates opened;
// seize: nobody guards it for a while either; lose: nobody shoots the last stand's marchers until the Conflux was lost once.
export const gatekeepers = ({ kps = 0.8, how = "hold", lose = false, stats = {} } = {}) => fresh((w0) => {
  const G = 0x51804887, R = 0xe815dc7f;
  let start, acc = 0; const hydraHp = {}, carry = {};
  const boss = (w, name) => { const r = w.row(2, name, G); const a = w.actors.get(r.key); return a?.placed && !a.dead && !a.lateUntil; };
  return (w) => {
  if (w.phase !== "throne_phase01") return;
  if (blast(w)) { if (!w.dead) stats.lost = (stats.lost ?? 0) + 1; w.dead = true; }
  if (w.dead) return;
  start ??= w.now;
  const open = (g) => !!w.up(g + "._source_a");
  // the hydras: half a minute of fire each, the inner two once somebody can be inside
  for (const [n, gate] of [["sq_present_hydra__hydra"], ["sq_future_hydra__hydra", "vex_raid_time_gate_future_a"], ["sq_past_hydra__hydra", "vex_raid_time_gate_past_a"]]) {
    if (!boss(w, n) || (gate && !open(gate))) continue;
    if (gate) w.engage(n.replace("__hydra", ""));
    hydraHp[n] = (hydraHp[n] ?? 300) - 1;
    if (hydraHp[n] <= 0) w.kill([...w.squads.values()].find((s) => s.row.name === n.replace("__hydra", "") && s.row.bundle === G));
  }
  // the pillars, each once lit (0.1), from 5 s after
  for (const side of ["past", "future"]) {
    const altar = w.up(`${side}_pillar.o_altar`);
    const lit = altar && Math.abs((altar.dev ?? 0) - 0.1) < 0.01;
    const alone = (how === "leave" || (how === "seize" && w.now - start < 1100)) && side === "past" && open("vex_raid_time_gate_past_a");
    w.monitor(`${side}_pillar.pm_volume`, lit && !alone && w.now - start > 200 ? 1 : 0, false, R);
    const relic = w.up(`${side}_relic.o_relic`);
    if (relic) {
      const c = (carry[side] ??= { at: w.now });
      const t = w.now - c.at;
      if (t === 60) w.hold(`${side}_relic.o_relic`, true);
      if (t === 200) w.zone(`${side}_relic.relic_monitor`, 1, G);
    }
  }
  acc += kps / 10;
  while (acc >= 1) {
    acc -= 1;
    const s = w.alive((n, q) => (q.row.bundle === G || q.row.bundle === R) && !/hydra|cloud|warpgate/.test(n) && !(how === "seize" && n.startsWith("sq_p_past") && w.now - start < 1300)
      && !(lose && !stats.lost && /^sq_final_(past|future|present)/.test(n)));
    stats.most = Math.max(stats.most ?? 0, s.reduce((n, x) => n + x.alive.length, 0));
    if (s.length) w.kill(s[Math.floor(w.random() * s.length)]);
  }
};
});

// Atheon: miss is the chance that an Oracle is not shot in time, need the seconds of Time's Vengeance he takes; nobody: his ability
// sends nobody away.
export const atheon = ({ miss = 0, need = 45, nobody = false, stats = {} } = {}) => fresh(() => {
  const A = 0xe9b6f45d, R = 0xe815dc7f;
  let hurt = 0, acc = 0, sentAt, sentTo, homeAt; const plan = new Map(); const sendings = (stats.sendings ??= []);
  return (w) => {
  if (w.phase !== "throne_phase02" || w.dead) return;
  const boss = w.actors.get(w.row(2, "sq_ultra_minotaur__boss", A).key);
  const cast = boss?.atoms?.[0];
  // teleport_past / teleport_future take effect a moment after the cast starts
  if (cast?.atom === "ability" && boss.csAt !== sentAt) { sentAt = boss.csAt; sentTo = cast.argument === 0xbf11d00f ? "past" : "future"; homeAt = undefined; sendings.push(`${w.t().trim()} ${sentTo}`); }
  if (sentTo && w.now === sentAt + 4 && !nobody) w.monitor(`pm_${sentTo}`, 3, false, A);
  const gate = sentTo && w.up(`vex_raid_time_gate_${sentTo}_a._source_a`);
  for (const side of ["past", "future"]) {
    const altar = w.up(`${side}_pillar.o_altar`);
    w.monitor(`${side}_pillar.pm_volume`, altar && Math.abs((altar.dev ?? 0) - 0.1) < 0.01 && side === sentTo ? 1 : 0, false, R);
  }
  let left = 0;
  for (const o of w.objects.values()) if (/^ultra_minotaur_oracle_\w+\[\d\]\._destruct$/.test(o.row?.name ?? "") && o.present && o.alive) {
    left += 1; const k = `${o.row.name}:${o.incarnation}`;
    if (!plan.has(k)) plan.set(k, w.random() < miss ? Infinity : w.now + 35 + Math.floor(40 * w.random()));
    if (w.now >= plan.get(k)) w.destroy(o.row.name);
  }
  const v = [...w.hopOns.values()].find((h) => h.row.name === "ho_paradox_boss");
  const vengeance = v?.state.filter && w.byKey.get(`${v.state.filter.bundle >>> 0}:${v.state.filter.typeIndex}`)?.name === "of_boss";
  if (vengeance && sentTo && gate && homeAt === undefined) homeAt = w.now + 25;
  if (homeAt && w.now === homeAt) w.monitor(`pm_${sentTo}`, 0, false, A);
  if (vengeance && boss?.placed && !boss.dead && !boss.lateUntil) { stats.hurt = hurt += 0.1; if (hurt >= need) { w.say("PARTY", "Atheon is dead"); w.kill([...w.squads.values()].find((s) => s.row.name === "sq_ultra_minotaur")); } }
  const doom = [...w.hopOns.values()].find((h) => h.row.name === "ho_prophecy_of_doom" && h.row.bundle === A);
  if (doom?.active && !w.dead && w.armed) { w.dead = true; for (const s of ["past", "future"]) w.monitor(`pm_${s}`, 0, false, A); sentTo = undefined; }
  acc += 0.5 / 10;
  while (acc >= 1) { acc -= 1; const s = w.alive((n) => /harpy_adds|enrage_adds|past_adds|future_adds/.test(n)); if (s.length) w.kill(s[Math.floor(w.random() * s.length)]); }
};
});
