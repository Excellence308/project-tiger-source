#!/usr/bin/env node
// SPDX-FileCopyrightText: Copyright 2027 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Plays recordings of real runs (D1_SCRIPTS_RECORD, src/recorder.mjs) against the scripts of this checkout, as fast as it
// goes. Recordings are private: they and what this prints of them stay out of the repository and of pull requests.
//
//   recordings.mjs FILE [--json]          where the original stood still, and whether these scripts get past it
//   recordings.mjs all FOLDER [--json]    every recording: what stood still and goes on now, what went on and stands still now
//   recordings.mjs keep FILE [NAME]       from now on a test: into D1_RECORDINGS_DIR, which test/recordings.test.mjs plays
//   recordings.mjs from-log LOG FOLDER    recordings rebuilt from an activity-host.log (src/recording_from_log.mjs)
//
// Needs the content export (D1_BUNDLES_DIR) and BullShcript (D1_TIGER_DIR or the built third_party/tiger).
//
// Once the recorded play ends, or no longer fits what changed scripts ask for, a simulated player (sandbox_client.mjs)
// goes on. So "past it with the recorded play" is proof for the scripts; "past it with a simulated player" says only that
// the step can be finished by a client that answers everything.

import { execFile } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, writeFileSync } from "node:fs";
import { availableParallelism } from "node:os";
import { basename, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { hashOf, inputs, knobsOf, readRecording, Recorder } from "../src/recorder.mjs";
import { eventsOf, missionsOf, parseHostLog, rebuild } from "../src/recording_from_log.mjs";
import { SimClient } from "../src/sandbox_client.mjs";
import { bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { Sidecar } from "../src/sidecar.mjs";

const SELF = fileURLToPath(import.meta.url);
const ROOT = fileURLToPath(new URL("../../../", import.meta.url));
const OWN = join(ROOT, "ps4/scripts/56578");
const ACTIVITIES = join(ROOT, "ps4/fixtures/56578/scripts/activities.txt");
const STOOD = 300; // s: a last step this long that never ended stood still
const GO_ON = 1200; // s the simulated player gets

// The folder of an activity's scripts: its own, or that of the world the server's table gives it.
function scriptsOf(activity) {
  const SCRIPTS = process.env.D1_REPLAY_SCRIPTS || OWN; // other scripts than this checkout's: an older one's ps4/scripts/56578
  if (existsSync(join(SCRIPTS, activity))) return join(SCRIPTS, activity);
  const row = readFileSync(ACTIVITIES, "utf8").split(/\r?\n/).map((l) => l.trim().split(/\s+/)).find((l) => l[1] === activity);
  return join(SCRIPTS, row?.find((w) => w.startsWith("world="))?.slice(6) ?? activity);
}

async function open(hello, knobs) {
  // The session's modules read their knobs from the environment itself.
  for (const k of Object.keys(knobsOf(process.env))) delete process.env[k];
  Object.assign(process.env, knobs);
  const said = [];
  const sidecar = new Sidecar({ env: { ...process.env, D1_SCRIPTS_DIR: scriptsOf(hello.activity), D1_SCRIPTS_DIR_FOR: "", D1_SCRIPTS_RECORD: "" }, logLua: false, write: (m) => said.push(m) });
  await sidecar.line(JSON.stringify(hello));
  if (!sidecar.session) throw new Error(said.find((m) => m.type === "error")?.text ?? "the session did not start");
  return sidecar.session;
}

// The steps of a run from what the sidecar said: [{ name, from, to, wipes }] in seconds, and how it ended.
class Course {
  steps = [];
  errors = [];
  end = null;
  said(m, t) {
    const last = this.steps.at(-1);
    if (m.type === "phase" && m.name !== last?.name) this.steps.push({ name: m.name, from: t, to: t, wipes: 0 });
    else if (m.type === "all_dead" && last) last.wipes++;
    else if (m.type === "activity_complete" || m.type === "ended") this.end ??= t;
    else if (m.type === "error") this.errors.push(m.text.split("\n")[0]);
  }
  at(t) {
    if (this.steps.length > 0 && this.end === null) this.steps.at(-1).to = t;
  }
}

export async function replay(path, { goOn = GO_ON } = {}) {
  const { head, lines } = readRecording(path);
  const [hello] = lines;
  const hz = hello.tick_hz ?? 10;
  const was = new Course();
  let t = 0;
  for (const line of lines) {
    if (line.ticks) t += line.ticks / hz;
    was.at(t);
    if (line.out) was.said({ ...line, type: line.out }, t);
  }
  const began = Date.now();
  const session = await open(hello, head.env);
  const client = new SimClient(session, { slices: readBundlesFile(bundlesPathFor(hello.activity, process.env)).slices });
  const now = new Course();
  const waits = () => client.threads().filter((x) => !x.waitingOn.startsWith("until time")).map((x) => `${x.name}: ${x.waitingOn}`);
  // The longest the scripts waited for the same things, cues of music and lines left out.
  const still = { seconds: 0 };
  let same = { text: "", from: 0 };
  const watch = () => {
    if (client.tickNo % hz !== 0 || now.end !== null) return;
    const list = waits().filter((w) => !w.startsWith("seq_cue_"));
    const text = list.join("\n");
    if (text !== same.text) same = { text, from: client.t };
    else if (text && client.t - same.from > still.seconds) Object.assign(still, { seconds: Math.round(client.t - same.from), from: Math.round(same.from), step: now.steps.at(-1)?.name, waits: list });
  };
  let atEnd;
  try {
    // While the recording plays, the simulated player only watches.
    const { areas, later } = client;
    client.areas = client.later = () => {};
    let recorded = true;
    client.input = (msg) => {
      let out;
      try {
        out = session.handle(msg);
      } catch (error) {
        now.said({ type: "error", text: `${msg.type}: ${error.message}` });
        return;
      }
      for (const m of out) now.said(m, client.t);
      client.observe(out);
      if (recorded && msg.type === "squad_alive") {
        const key = [...client.squads.keys()].find((k) => k === `0x${(msg.bundle >>> 0).toString(16).padStart(8, "0")}/1/${msg.type_index}`);
        if (key) client.setSquad(key, { alive: msg.count, state: msg.count > 0 ? "alive" : "dead" });
      }
    };
    for (const msg of inputs(lines.slice(1))) {
      if (msg.type === "players") client.party = Math.max(1, msg.players.length);
      if (msg.type === "tick") client.tickNo++;
      client.input(msg);
      now.at(client.t);
      if (msg.type === "tick") watch();
    }
    atEnd = { step: now.steps.at(-1)?.name, steps: now.steps.length, end: now.end, t: client.t, waits: waits() };
    if (now.end === null && goOn > 0) {
      recorded = false;
      Object.assign(client, { areas, later });
      for (const [key, s] of [...client.squads]) {
        const { row, bundle } = client.rows.get(key) ?? {};
        if (row && (s.state === "alive" || s.state === "placed")) client.stand(key, { bundle, typeId: row.typeId, typeIndex: row.typeIndex }, s.alive || s.want);
      }
      for (const [key, s] of client.state) if (s.playing && client.rows.get(key)?.kind === "film") later.call(client, 2, () => client.filmDone(key));
      client.progressAt = client.t;
      client.run(client.t + goOn);
      now.at(client.t);
    }
  } finally {
    client.close();
  }
  const hash = lines.find((l) => l.out === "scripts")?.hash;
  return { ...verdict({ was, now, atEnd }), world: hello.activity, scripts: hash === undefined ? "rebuilt from a log, its scripts unknown" : hash === hashOf(session.scripts) ? "the same scripts as then" : "other scripts than then", seconds: Math.round(t), ms: Date.now() - began, original: was, again: now, still, atEnd };
}

// What `now` says of `was`. Steps are compared by name: changed scripts may have others between them.
export function verdict({ was, now, atEnd }) {
  const last = was.steps.at(-1);
  if (!last || now.steps.length === 0 || last.name === "patrol") return { then: "went on", step: null, seconds_there: 0, now: "goes on", at: null }; // a patrol has no steps to stand in
  const wiped = (last?.wipes ?? 0) >= 3;
  const stood = was.end === null && last !== undefined && (wiped || last.to - last.from >= STOOD || was.errors.length > 0);
  const passed = (steps, end) => end !== null || (steps.some((s) => s.name === last?.name) && steps.at(-1).name !== last.name);
  const reached = (steps, end) => end !== null || (was.end === null && steps.some((s) => s.name === last?.name));
  const during = now.steps.slice(0, atEnd.steps);
  const [alone, helped] = (stood ? [passed(during, atEnd.end), passed(now.steps, now.end)] : [reached(during, atEnd.end), reached(now.steps, now.end)]);
  return {
    then: stood ? "stood" : "went on",
    step: last?.name ?? null,
    seconds_there: last ? Math.round(last.to - last.from) : 0,
    now: alone ? "goes on" : helped ? "goes on with a simulated player" : "stands",
    at: now.steps.at(-1)?.name ?? null,
  };
}

const line = (file, r) => `${basename(file)}: then ${r.then}${r.then === "stood" ? ` ${r.seconds_there} s in ${r.step}` : ""}; now ${r.now}${r.now === "stands" ? ` in ${r.at}` : ""}`;

const isRecording = (f) => /\.jsonl(\.gz)?$/.test(f);

// Each in a process of its own: the knobs live in the environment, and one that hangs takes no other with it.
export async function replayAll(folder, jobs = Math.max(1, Math.floor(availableParallelism() / 2))) {
  const files = readdirSync(folder).filter(isRecording).sort();
  const results = {};
  const next = async () => {
    for (let f = files.shift(); f !== undefined; f = files.shift()) {
      const file = f;
      results[file] = await new Promise((done) => execFile(process.execPath, [SELF, join(folder, file), "--json"], { maxBuffer: 1 << 26, timeout: 600_000 },
        (error, out) => done(error ? { then: "?", now: "failed", error: String(error.stderr ?? error.message).trim().split("\n").at(-1) ?? "" } : JSON.parse(out))));
    }
  };
  await Promise.all(Array.from({ length: jobs }, next));
  return results;
}

async function main([verb, a, b, ...rest]) {
  const json = [a, b, ...rest].includes("--json");
  const say = (text) => process.stdout.write(`${text}\n`);
  if (verb === "from-log") {
    mkdirSync(b, { recursive: true });
    const log = parseHostLog(readFileSync(a, "utf8"));
    const knobs = knobsOf(Object.fromEntries(existsSync(join(a, "../server-environment.txt"))
      ? readFileSync(join(a, "../server-environment.txt"), "utf8").split("\n").map((l) => [l.slice(0, l.indexOf("=")), l.slice(l.indexOf("=") + 1)]) : []));
    for (const run of missionsOf(log)) {
      try {
        const hello = { type: "hello", proto: 1, build: "56578", activity: run.world, tick_hz: 10 };
        const probe = await open(hello, knobs);
        const events = eventsOf(log, run, { bundles: new Set(probe.bundles.map((x) => x.bundle >>> 0)) });
        hello.seed = events.seed;
        const session = await open(hello, knobs);
        const record = new Recorder(b, { env: knobs, now: () => log[run.line].at, say });
        record.input(hello);
        rebuild(events, { handle: (m) => session.handle(m), record, members: events.members, slices: readBundlesFile(bundlesPathFor(run.world, process.env)).slices });
        record.flush(true);
        say(`${basename(record.path)}: ${events.length} reports`);
      } catch (error) {
        say(`${run.world}: not rebuilt: ${error.message}`);
      }
    }
  } else if (verb === "keep") {
    const dir = process.env.D1_RECORDINGS_DIR;
    if (!dir) throw new Error("keep wants D1_RECORDINGS_DIR, a private folder outside the repository");
    if (resolve(dir).startsWith(resolve(ROOT))) throw new Error("recordings are private: D1_RECORDINGS_DIR must be outside the repository");
    mkdirSync(dir, { recursive: true });
    const to = join(dir, b ? `${b}.jsonl${a.endsWith(".gz") ? ".gz" : ""}` : basename(a));
    readRecording(a);
    copyFileSync(a, to);
    say(`kept as ${to}`);
  } else if (verb === "all") {
    const results = await replayAll(a);
    const before = join(a, "last-results.json");
    const last = existsSync(before) ? JSON.parse(readFileSync(before, "utf8")) : {};
    writeFileSync(before, JSON.stringify(Object.fromEntries(Object.entries(results).map(([f, r]) => [f, { now: r.now, still: r.still?.seconds ?? 0 }]))));
    if (json) return say(JSON.stringify(results));
    const list = (title, pick) => {
      const hits = Object.entries(results).filter(([f, r]) => pick(r, last[f]));
      say(`${title}: ${hits.length}`);
      for (const [f, r] of hits) say(`  ${r.error ? `${f}: ${r.error}` : line(f, r)}`);
    };
    list("stood still then, goes on now", (r) => r.then === "stood" && r.now === "goes on");
    list("stood still then, goes on now with a simulated player only", (r) => r.then === "stood" && r.now.endsWith("player"));
    list("still stands still", (r) => r.then === "stood" && r.now === "stands");
    list("went on then, stands still now", (r) => r.then === "went on" && r.now === "stands");
    list("worse than at the last round", (r, l) => l && ((["stands", "failed"].includes(r.now) && !["stands", "failed"].includes(l.now)) || (r.still?.seconds ?? 0) > Math.max(120, 1.5 * l.still)));
    list("could not be played", (r) => r.now === "failed");
    say(`${Object.keys(results).length} recordings`);
    if (Object.values(results).some((r) => r.now === "failed" || (r.then === "went on" && r.now === "stands"))) process.exitCode = 1;
  } else {
    const r = await replay(verb);
    if (json) return say(JSON.stringify(r));
    say(line(verb, r));
    say(`  ${r.seconds} s of play in ${(r.ms / 1000).toFixed(1)} s; ${r.scripts}`);
    for (const [name, course] of [["then", r.original], ["now", r.again]]) {
      say(`  ${name}: ${course.steps.map((s) => `${s.name} ${Math.round(s.to - s.from)} s${s.wipes ? ` (${s.wipes} wipes)` : ""}`).join(", ")}${course.end !== null ? ", complete" : ""}`);
      for (const e of new Set(course.errors)) say(`    error: ${e}`);
    }
    if (r.still.seconds >= 60) {
      say(`  longest wait for the same: ${r.still.seconds} s from ${r.still.from} s on, in ${r.still.step}`);
      for (const w of r.still.waits) say(`    ${w}`);
    }
    if (r.now !== "goes on" || r.then === "stood") for (const w of r.atEnd.waits) say(`  at the recording's end it waits: ${w}`);
  }
  return undefined;
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) await main(process.argv.slice(2));
