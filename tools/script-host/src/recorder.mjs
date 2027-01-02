// SPDX-FileCopyrightText: Copyright 2027 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// D1_SCRIPTS_RECORD=<dir> (off when unset; the sidecar then never loads this file): all a running mission was told, as
// <dir>/<activity>.<start>.<process id>.jsonl, so that tools/recordings.mjs can run it again. One run replays exactly
// (PROTOCOL.md), so what the sidecar reads is enough. PROTOCOL.md "Recordings" has the format.
// Who plays is not in it: player keys become p1, p2, …, and no path or knob that holds one is kept.

import { createHash } from "node:crypto";
import { appendFileSync, mkdirSync, readdirSync, readFileSync, statSync } from "node:fs";
import { join } from "node:path";
import { gunzipSync } from "node:zlib";

const RUN_MOST = 4 << 20; // bytes of one run: over four hours (measured: 5 to 16 KB a minute)
const DIR_MOST = 16 << 20; // bytes of one folder (one set of servers)
const KNOB = /^D1_(?:AH_)?SCRIPTS?_/;
const SAID = new Set(["phase", "activity_complete", "all_dead", "hard_wipe_armed", "ended", "error"]);

// The knobs the scripts read, without the folders: those are the replaying checkout's own.
export function knobsOf(env) {
  return Object.fromEntries(Object.entries(env).filter(([k, v]) => KNOB.test(k) && /^[\w.,:-]+$/.test(v)).sort());
}

// A hash of the world's script texts: the same one means the same scripts.
export function hashOf(scripts) {
  const hash = createHash("sha256");
  for (const [path, file] of [...(scripts?.byPath ?? [])].sort(([a], [b]) => (a < b ? -1 : 1))) hash.update(`${path}\n${file.text}\n`);
  return hash.digest("hex").slice(0, 12);
}

export class Recorder {
  constructor(dir, { env = process.env, say = () => {}, now = Date.now } = {}) {
    Object.assign(this, { dir, env, say, now });
    this.names = new Map(); // player key -> "p1"
    this.text = "";
    this.bytes = 0;
    this.ticks = undefined; // the ticks since the last other message, folded
    this.wrote = 0;
  }

  // Nothing here may stop the mission: the first failure is said once and ends the recording.
  safely(run) {
    if (this.over) return;
    try {
      run();
    } catch (error) {
      this.over = true;
      this.say(`D1_SCRIPTS_RECORD: no recording from here on (${error.code ?? error.message})`);
    }
  }

  name(key) {
    if (!this.names.has(key)) this.names.set(key, `p${this.names.size + 1}`);
    return this.names.get(key);
  }

  // `msg` with the players' keys replaced, wherever it holds one.
  nameless(msg) {
    const out = { ...msg };
    if (out.key !== undefined) out.key = this.name(String(out.key));
    if (Array.isArray(out.keys)) out.keys = out.keys.map((k) => this.name(String(k)));
    if (Array.isArray(out.players)) out.players = out.players.map((p) => ({ ...p, key: this.name(String(p.key)) }));
    return out;
  }

  put(line) {
    this.text += `${JSON.stringify(line)}\n`;
  }

  fold() {
    if (this.ticks) this.put(this.ticks);
    this.ticks = undefined;
  }

  // A message from the host, before the session has it.
  input(msg) {
    this.safely(() => {
      if (msg.type === "hello") {
        if (this.path) return; // a reload's second hello
        mkdirSync(this.dir, { recursive: true });
        const size = readdirSync(this.dir).reduce((sum, f) => sum + statSync(join(this.dir, f)).size, 0);
        if (size > DIR_MOST) throw new Error(`${this.dir} is full`);
        this.path = join(this.dir, `${String(msg.activity).replace(/\W/g, "_")}.${this.now()}.${process.pid}.jsonl`);
        this.put({ rec: 1, at: Math.floor(this.now() / 60000) * 60, env: knobsOf(this.env) });
        const { scripts_dir, bundles_path, incidents_path, tiger_dir, bullshcript_dir, ...rest } = msg;
        this.put(rest);
        return;
      }
      if (!this.path || !/^\w+$/.test(msg.type) || msg.type === "farm_positions" || msg.type === "wrath_companions") return;
      if (msg.type !== "tick") {
        this.fold();
        this.put(this.nameless(msg));
        return;
      }
      const t = this.ticks;
      const step = t && (Number(msg.now) - t.now) / t.ticks;
      if (t && (t.ticks === 1 || step === t.step)) Object.assign(t, { ticks: t.ticks + 1, step });
      else {
        this.fold();
        this.ticks = { ticks: 1, now: Number(msg.now), step: 1 };
      }
    });
  }

  // A message to the host: only what says how the run went.
  output(msg) {
    if (!SAID.has(msg.type)) return;
    this.safely(() => {
      this.fold();
      const { type, index, name, text } = msg;
      // an error's text can hold a path of this computer
      this.put({ out: type, index, name, text: text?.replace(/(?:file:\/\/)?(?:[A-Za-z]:)?[\\/][^\s:)]*[\\/]/g, "") });
    });
  }

  // After each message; once a second it is written, so a run that is killed loses no more than that.
  flush(force = false) {
    if (!force && this.now() - this.wrote < 1000) return;
    this.safely(() => {
      this.fold();
      if (!this.path || this.text === "") return;
      this.wrote = this.now();
      this.bytes += this.text.length;
      appendFileSync(this.path, this.text, { mode: 0o640 });
      this.text = "";
      if (this.bytes > RUN_MOST) throw new Error("this run is at its most");
    });
  }

  scripts(set) {
    this.safely(() => this.put({ out: "scripts", hash: hashOf(set) }));
  }
}

// { head, lines } of a recording, gzipped or not; a last line that a crash cut off is left out.
export function readRecording(path) {
  let data = readFileSync(path);
  if (data[0] === 0x1f && data[1] === 0x8b) data = gunzipSync(data);
  const lines = [];
  for (const text of data.toString("utf8").split("\n")) {
    try {
      if (text) lines.push(JSON.parse(text));
    } catch {
      break;
    }
  }
  const head = lines.shift();
  if (head?.rec !== 1 || lines[0]?.type !== "hello") throw new Error(`${path} is not a recording`);
  return { head, lines };
}

// The host's messages of a recording's lines, with each tick by itself.
export function* inputs(lines) {
  for (const line of lines) {
    if (line.out) continue;
    if (line.ticks === undefined) yield line;
    else for (let i = 0; i < line.ticks; i++) yield { type: "tick", now: line.now + i * line.step };
  }
}
