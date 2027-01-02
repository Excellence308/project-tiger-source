#!/usr/bin/env node
// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The mission-script sidecar: one process per activity instance, JSON lines
// on stdin (host -> sidecar) and stdout (sidecar -> host), a human log on
// stderr. PROTOCOL.md is the contract.
//
//   node tools/script-host/src/sidecar.mjs
//
// Environment: D1_SCRIPTS_DIR (the script folder, unless `hello` names one),
// D1_BULLSHCRIPT_DIR or D1_TIGER_DIR (the BullShcript checkout),
// D1_SCRIPT_HOST_LOG=quiet|lua (stderr detail; default: no Lua notes),
// D1_SCRIPTS_RECORD=<dir> (all the mission was told, for tools/recordings.mjs; off when unset),
// D1_SCRIPTS_TRACE_CALLS=1 (a short trace of object, interact and squad calls on stderr; off when unset).

import { readFarm } from "./server_farm.mjs";
import { createInterface } from "node:readline";
import { assistFromEnv } from "./assist.mjs";
import { CallTrace, callTraceEnv } from "./call_trace.mjs";
import { loadBullshcript } from "./bullshcript.mjs";
import { IncidentTable } from "./incidents.mjs";
import { defaultObjectiveEnv } from "./default_objective.mjs";
import { defaultTaskEnv, knownOrdersEnv, nearestOrdersEnv, readOrders } from "./default_task.mjs";
import { killsFromAliveEnv, killsGateEnv } from "./kills_from_alive.mjs";
import { earlyTriggersEnv } from "./early_triggers.mjs";
import { recordedTempersEnv } from "./recorded_temperaments.mjs";
import { guessAreaBundles, modScripts, ScriptSet, scriptsDirFromEnv, synthesiseLifetimeBinders } from "./scripts.mjs";
import {
  ActivitySession,
  bundlesPathFor,
  DEFAULT_TICK_HZ,
  PROTOCOL_VERSION,
  raidPlaces,
  readBundlesFile,
} from "./session.mjs";

// The sidecar's state machine over one input stream. `write` takes each
// output message; `logLua` says whether Lua notes go out as `log` messages.
export class Sidecar {
  constructor({ write, env = process.env, logLua = true }) {
    this.write = write;
    this.env = env;
    this.logLua = logLua;
    // OPT-IN (D1_SCRIPTS_TRACE_CALLS), read once: undefined when off, so nothing is picked or sent.
    this.trace = callTraceEnv(env) ? new CallTrace() : undefined;
    this.session = undefined;
    this.scriptSets = new Map();
    this.reloads = 0;
    this.last = new Map(); // the host's latest `hello`, `players` and `active_bundles`: what a reloaded mission is told again
  }

  send(msg) {
    this.record?.output(msg);
    // Older hosts reject unknown messages. They can still run the encounter.
    if (msg.type === "wrath_cache" && !this.wrathCache) return;
    // After a reload the scripts begin anew, but the client's activity doesn't: its lifetime never goes back to the start.
    if (this.reloads > 0 && msg.type === "rows") {
      const changes = msg.changes.filter((c) => c.kind !== "lifetime" || c.wire?.phase !== 1);
      if (changes.length === 0) return;
      msg = { ...msg, changes };
    }
    // Lua notes only when asked; stub calls and unanswered natives always.
    // The assist's lines (lab, synthetic) always go out so the host can count them, and the orders' lines, which say who was sent where,
    // and what a script itself prints: which squad a wait still hangs on.
    const assisted = msg.type === "log" && typeof msg.text === "string" && /^(?:⚠ ASSIST|assist \(lab|sandbox: |default-(?:task|objective): |lua print |doors: |Server Farm|Wrath plate accepted$)/.test(msg.text);
    // The call trace goes out as its own message type, which the process prints on stderr and never puts on the wire.
    const traced = msg.type === "log" ? this.trace?.pick(msg.text) : undefined;
    if (traced !== undefined) this.write({ text: traced, type: "trace" });
    if (msg.type === "log" && !this.logLua && !msg.stub && !msg.missing && !assisted) {
      return;
    }
    this.write(msg);
  }

  error(text, fatal = false) {
    this.record?.output({ text, type: "error" });
    this.write({ fatal, text, type: "error" });
  }

  async scriptSet(bs, dir, sharedDir) {
    const key = sharedDir ? `${dir}|${sharedDir}` : dir;
    if (!this.scriptSets.has(key)) {
      this.scriptSets.set(
        key,
        sharedDir
          ? ScriptSet.fromDirWithShared(bs.api, dir, sharedDir, (t) => this.write({ text: t, type: "log" }))
          : ScriptSet.fromDir(bs.api, dir)
      );
    }
    return this.scriptSets.get(key);
  }

  // The world's scripts from a mod (D1_SCRIPTS_MOD), or the normal ones when the mod is missing or broken.
  async modSet(bs, mod, normal, activity, sharedDir) {
    let { problem } = mod;
    if (mod.dir) {
      try {
        const set = await this.scriptSet(bs, mod.dir, sharedDir);
        if (set.errorsByPath.size > normal.errorsByPath.size) {
          const [path, errors] = [...set.errorsByPath].find(([p]) => !normal.errorsByPath.has(p)) ?? [...set.errorsByPath][0];
          problem = `${path}:${errors[0]}`;
        } else if (normal.activity(activity) && !set.activity(activity)) problem = `no script in it starts ${activity}`;
        else {
          this.write({ text: `D1_SCRIPTS_MOD: ${activity} runs the mod's scripts in ${mod.dir}`, type: "log" });
          return set;
        }
      } catch (error) {
        problem = error.message;
      }
    }
    this.write({ text: `D1_SCRIPTS_MOD not used, ${activity} runs its normal scripts: ${problem}`, type: "log" });
    return normal;
  }

  async hello(msg) {
    if (msg.proto !== undefined && Number(msg.proto) !== PROTOCOL_VERSION) {
      return this.error(`protocol ${msg.proto} not supported (this is ${PROTOCOL_VERSION})`, true);
    }
    if (msg.build !== undefined && String(msg.build) !== "56578") {
      return this.error(`build ${msg.build} not supported (56578 only)`, true);
    }
    this.wrathCache = msg.activity === "raid_promise" && msg.wrath_cache === true;
    if (msg.log === "lua") this.logLua = true;
    const env = { ...this.env };
    if (msg.tiger_dir) env.D1_TIGER_DIR = msg.tiger_dir;
    if (msg.bullshcript_dir) env.D1_BULLSHCRIPT_DIR = msg.bullshcript_dir;
    const bs = await loadBullshcript(env);
    const dir = msg.scripts_dir ?? scriptsDirFromEnv(env, msg.activity);
    if (!dir) {
      return this.error("no script folder: set D1_SCRIPTS_DIR or send scripts_dir", true);
    }
    // An activity's own folder (D1_SCRIPTS_DIR_FOR) borrows the shared binders from D1_SCRIPTS_DIR.
    const main = env.D1_SCRIPTS_DIR;
    const sharedDir = !msg.scripts_dir && main && main !== dir ? main : undefined;
    if (!msg.scripts_dir && !main && env.D1_SCRIPTS_DIR_FOR) {
      // An activity's own folder may rely on the shared binders (bs/activities/common) of the main
      // folder; without D1_SCRIPTS_DIR they are not loaded. This is a log line, not an error: the
      // generated world folders carry no shared folder to point at, a server that hosts many worlds
      // from one environment cannot name one, and the lifetime binders are synthesised below when
      // missing. Reporting it as an error made every such set look failed in tester reports.
      this.write({
        text:
          `D1_SCRIPTS_DIR_FOR loads ${msg.activity} from ${dir} without D1_SCRIPTS_DIR: ` +
          "no shared binders (bs/activities/common, es/utility_scripts) are added",
        type: "log",
      });
    }
    let scripts = await this.scriptSet(bs, dir, sharedDir);
    const mod = msg.scripts_dir ? undefined : modScripts(msg.activity, env);
    if (mod) scripts = await this.modSet(bs, mod, scripts, msg.activity, main);
    const incidents = IncidentTable.load(msg.incidents_path);
    const bundlesPath = msg.bundles_path ?? bundlesPathFor(msg.activity, env);
    const bundles = msg.bundles ?? (bundlesPath ? readBundlesFile(bundlesPath) : undefined);
    // A world group with only a lifetime and its timer gets a binder written from the rows.
    if (bundles) {
      const synth = synthesiseLifetimeBinders(scripts, bundles);
      scripts = synth.scripts;
      for (const text of synth.notes) this.write({ text, type: "log" });
    }
    // No script starts it: a start-only stub on the content bundles, when there are some.
    const activity = scripts.activity(msg.activity) ?? (bundles ? scripts.stubActivity(msg.activity) : undefined);
    if (!activity) {
      return this.error(`no script starts activity ${msg.activity} (and no content bundles for a start-only stub)`, true);
    }
    const extraBundles =
      msg.extra_bundles === "guess" ? guessAreaBundles(scripts, activity) : (msg.extra_bundles ?? []);
    // LAB ONLY: D1_AH_SCRIPTS_ASSIST=SECONDS (empty = off); see assist.mjs.
    const { assist, problems } = assistFromEnv(env);
    for (const text of problems) this.error(text);
    let nearestOrders;
    const table = nearestOrdersEnv(env);
    try {
      nearestOrders = table && readOrders(table);
    } catch (error) {
      this.error(`D1_SCRIPTS_NEAREST_ORDERS: ${error.message}`);
    }
    let knownOrders;
    const knownTable = knownOrdersEnv(env);
    try {
      knownOrders = knownTable && readOrders(knownTable);
    } catch (error) {
      this.error(`D1_SCRIPTS_KNOWN_ORDERS: ${error.message}`);
    }
    let farmLayout;
    if (msg.activity === "raid_promise" && env.D1_WRATH_FARM) {
      try { farmLayout = readFarm(env.D1_WRATH_FARM); }
      catch (error) { this.write({type:"log",text:"Server Farm map unavailable: "+error.message}); }
    }
    this.session = await ActivitySession.create({
      farmLayout,
      localFarmTeam: Boolean(env.D1_WRATH_STATE_DIR),
      activity: msg.activity,
      activityHash: msg.activity_hash,
      interactionPlaces: msg.activity === "raid_promise" && !msg.bundles ? raidPlaces(bundlesPath) : undefined,
      assist,
      bs,
      bundles,
      defaultObjective: defaultObjectiveEnv(env),
      defaultTask: defaultTaskEnv(env),
      nearestOrders,
      emit: (m) => this.send(m),
      extraBundles,
      incidents,
      knownOrders,
      earlyTriggers: earlyTriggersEnv(env),
      recordedTempers: recordedTempersEnv(env),
      killsFromAlive: killsFromAliveEnv(env),
      killsGate: killsGateEnv(env),
      phaseIndex: msg.phase_index,
      scripts,
      seed: msg.seed,
      stub: activity.synthesized === true,
      tickHz: msg.tick_hz ?? DEFAULT_TICK_HZ,
      week: msg.week,
    });
    const loaded = this.session.loaded();
    loaded.extra_bundles = extraBundles;
    loaded.incidents = incidents.source;
    this.send(loaded);
    // OPT-IN (D1_SCRIPTS_STATE=<dir>): where the mission is, for the sandbox's live view. Off: not even loaded.
    this.live = undefined;
    if (env.D1_SCRIPTS_STATE) {
      try {
        const { LiveState, sayWhere } = await import("./live_state.mjs");
        this.live = new LiveState(env.D1_SCRIPTS_STATE, this.session, msg.activity, (note) => this.write({ text: note, type: "log" }));
        sayWhere(env);
      } catch (error) {
        this.write({ text: `D1_SCRIPTS_STATE not used: ${error.message}`, type: "log" });
      }
    }
  }

  // `sandbox reload [N]` (D1_SANDBOX): reads the mission's scripts again and goes on with them at phase N (without one, at
  // the phase that runs), in the world as it is: nobody leaves, the server and the game stay. Scripts that can't be read or
  // don't compile change nothing; the ones that run go on.
  async reload(args) {
    const say = (text) => this.send({ text: `sandbox: ${text}`, type: "log" });
    const { live, session: old } = this;
    const count = old.activity.phases.length;
    const index = args.length === 0 ? old.runtime.phaseIndex : /^\d{1,9}$/.test(args[0]) ? Number(args[0]) : NaN;
    if (args.length > 1 || !(index >= 0)) return say(`reload wants nothing or a phase number, 0 to ${count - 1}`);
    const said = [];
    const { write, scriptSets } = this;
    this.write = (msg) => said.push(msg);
    this.scriptSets = new Map();
    let problem;
    try {
      await this.hello({ ...this.last.get("hello"), phase_index: index });
      const broken = said.find((m) => m.type === "loaded")?.compile_errors ?? [];
      const known = new Set(old.scripts.compileErrors(old.closure).map((e) => JSON.stringify(e)));
      problem = said.find((m) => m.type === "error")?.text ?? broken.map((e) => JSON.stringify(e)).find((e) => !known.has(e));
      if (!problem && index >= this.session.activity.phases.length) problem = `the mission has ${this.session.activity.phases.length} phases`;
    } catch (error) {
      problem = error.message;
    } finally {
      this.write = write;
    }
    if (problem) {
      Object.assign(this, { live, scriptSets, session: old });
      return say(`reload refused, the scripts that run go on: ${problem}`);
    }
    // What the old scripts placed in this phase goes, as at a wipe; then the new ones begin.
    const fresh = this.session;
    const rows = (messages) => messages.filter((m) => m.type === "rows");
    const out = [...rows(old.handle({ type: "hard_wipe" })), ...rows(old.handle({ args: ["clear", "all"], type: "sandbox" }))];
    fresh.takeOver(old);
    out.push(...fresh.handle({ type: "start" }).filter((m) => m.type !== "ready"));
    fresh.countOnFrom(old);
    for (const type of ["players", "active_bundles"]) if (this.last.has(type)) out.push(...fresh.handle(this.last.get(type)));
    for (const key of old.who.keys()) out.push(...fresh.handle({ key, type: "player_spawned" }));
    this.reloads += 1;
    for (const msg of out) {
      this.live?.output(msg);
      this.send(msg);
    }
    this.live?.flush();
    return say(`scripts reloaded, phase ${index} (${fresh.activity.phases[index].name}) started`);
  }

  // OPT-IN (D1_SCRIPTS_RECORD=<dir>): the run's recording, for tools/recordings.mjs. Off: not even loaded.
  // A public area's own run has no steps to stand still in.
  async startRecord(activity) {
    if (!this.env.D1_SCRIPTS_RECORD || this.record || String(activity).startsWith("ambient_")) return;
    const { Recorder } = await import("./recorder.mjs");
    this.record = new Recorder(this.env.D1_SCRIPTS_RECORD, { env: this.env, say: (text) => this.write({ text, type: "log" }) });
  }

  // One input line. Returns false once the stream should end.
  async line(text) {
    if (text.trim() === "") {
      return true;
    }
    let msg;
    try {
      msg = JSON.parse(text);
    } catch (error) {
      this.error(`not JSON: ${error.message}`);
      return true;
    }
    try {
      if (["hello", "players", "active_bundles"].includes(msg.type)) this.last.set(msg.type, msg);
      if (msg.type === "hello") await this.startRecord(msg.activity);
      this.record?.input(msg);
      if (msg.type === "hello") {
        await this.hello(msg);
        this.record?.scripts(this.session?.scripts);
        return true;
      }
      if (msg.type === "end") {
        this.write({ type: "bye" });
        return false;
      }
      if (!this.session) {
        this.error(`${msg.type} before hello`);
        return true;
      }
      if (msg.type === "sandbox" && msg.args?.[0] === "reload") {
        await this.reload(msg.args.slice(1).map(String));
        return true;
      }
      this.live?.input(msg);
      for (const out of this.session.handle(msg)) {
        this.live?.output(out);
        this.send(out);
      }
      this.live?.flush();
    } catch (error) {
      // A hello that throws (BullShcript missing, an unreadable bundles file, a script that does
      // not load) means the session did not start: fatal, as PROTOCOL.md says, so the host
      // halts with the reason instead of waiting for a `loaded` that never comes (integration
      // review, finding 17). Later failures leave the session running.
      this.error(`${msg.type}: ${error.stack ?? error.message}`, msg.type === "hello");
    } finally {
      this.record?.flush(msg.type === "end");
    }
    return true;
  }
}

async function main() {
  const mode = process.env.D1_SCRIPT_HOST_LOG ?? "";
  const sidecar = new Sidecar({
    logLua: mode === "lua",
    write: (msg) => {
      if (msg.type === "trace") {
        process.stderr.write(`script-host: ${msg.text}\n`);
        return;
      }
      process.stdout.write(`${JSON.stringify(msg)}\n`);
      if (mode !== "quiet" && (msg.type === "error" || msg.type === "phase" || msg.type === "ended")) {
        process.stderr.write(`script-host: ${msg.type} ${msg.text ?? msg.name ?? ""}\n`);
      }
    },
  });
  process.on("exit", () => sidecar.record?.flush(true));
  const rl = createInterface({ crlfDelay: Number.POSITIVE_INFINITY, input: process.stdin });
  for await (const text of rl) {
    if (!(await sidecar.line(text))) {
      break;
    }
  }
  rl.close();
}

const self = process.argv[1]?.replaceAll("\\", "/");
if (self && import.meta.url.endsWith(self.slice(self.lastIndexOf("/")))) {
  await main();
}
