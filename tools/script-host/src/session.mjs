// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// One activity instance: a BullShcript ScriptRuntime driven by host
// messages, its outputs turned into protocol messages (PROTOCOL.md). Time
// moves only on `tick`, one script tick per message, so the same messages
// replay to the same outputs.

import { pathToFileURL } from "node:url";
import { join } from "node:path";
import { existsSync, readFileSync } from "node:fs";
import { Assist } from "./assist.mjs";
import { GateGlow } from "./gate_glow.mjs";
import { DefaultTask } from "./default_task.mjs";
import { KILLS_GATE, KillsFromAlive, creditRowKill, keyOf } from "./kills_from_alive.mjs";
import { ArenaAssist } from "./arena_assist.mjs";
import { namedCommandAtoms } from "./command_atoms.mjs";
import { keepEarlyTriggers } from "./early_triggers.mjs";
import { loadSandboxApi, runSandbox } from "./sandbox.mjs";
import { recordedTempers, withRecorded } from "./recorded_temperaments.mjs";
import { spawnPlaces } from "./spawn_places.mjs";
import { bindCues, bindDeviceReset, bindSquadReports, installNatives56578, missingNativeOf } from "./natives56578.mjs";
import { NamedMembers, comeAndGo } from "./named_members.mjs";
import { keepVerbs } from "./verb_names.mjs";
import { Carriers, carriersOn, dropsRunOn } from "./carriers.mjs";
import { ConsoleScans } from "./console_scans.mjs";
import { DoorOpens } from "./door_opens.mjs";
import { Players, installPlayerVerbs } from "./players.mjs";
import { GhostScans, installGhostScanVerbs } from "./ghost_scans.mjs";
import { RowReports, installChannelVerbs, installLeaveVerbs, installRowReportVerbs, installZoneVerbs, rowsOn, splitSquad } from "./row_reports.mjs";
import { aliasContent, annotateContent, parseBundles, standInBundles } from "./scripts.mjs";
import {
  lifetimeWirePhase,
  RUNTIME_LIFETIME_ENDED,
  types56578,
} from "./types56578.mjs";

export const PROTOCOL_VERSION = 1;

// BullShcript's own rule for incident listener fields (instance_building.ts
// INCIDENT_LISTENER_FIELD): host bookkeeping, never a row.
const INCIDENT_LISTENER = /(?:^|\.)(?:k?e?il_[^.]*|_incident_listener)$/;
export function isHostSideBinding(path) {
  return INCIDENT_LISTENER.test(path);
}
export const DEFAULT_TICK_HZ = 10;

const SharedRuntimeCache = new Map();

async function sharedRuntimeClass(bs) {
  if (!SharedRuntimeCache.has(bs.dir)) {
    const mod = await import(
      pathToFileURL(join(bs.dir, "dist/host/activity/runtime.js")).href
    );
    SharedRuntimeCache.set(bs.dir, mod.ScriptRuntime);
  }
  return SharedRuntimeCache.get(bs.dir);
}

const item = (m) => ({
  bundle: Number(m.bundle) >>> 0,
  typeIndex: Number(m.type_index ?? m.typeIndex),
});

// Off unless asked: both change what reaches the client. D1_AH_SCRIPTS_MEMBER_STATES (the host also sends its member
// reports then): seat/release generations and actor command tracking. D1_AH_SCRIPTS_PROGRESS: a direct counter
// {min,max} goes out as {current,total}, which full-game.env turns on (the HUD showed a counter with it on 56578).
const memberStates = () => process.env.D1_AH_SCRIPTS_MEMBER_STATES === "1";
const progressCounters = () => process.env.D1_AH_SCRIPTS_PROGRESS === "1";
// D1_AH_SCRIPTS_NAMED_SQUADS: squads and their named members as named_members.mjs says (content names needed).
const namedSquads = () => process.env.D1_AH_SCRIPTS_NAMED_SQUADS === "1";
// s: the longest a client's count of 0 waits for the squad's own state to say that it is finished (passZeros)
const ZERO_WAIT = 30;
// D1_AH_SCRIPTS_SQUAD_COUNTS: squad counts follow the client's own reports (named members' counts as
// named_members.mjs says; a squad with no count this placement that the client reports up, then state 1, is at 0).
const squadCounts = () => process.env.D1_AH_SCRIPTS_SQUAD_COUNTS === "1";
// OPT-IN: Prison of Elders' timed twist objects, their disarms and the follow counters (src/arena_assist.mjs).
const arenaAssist = () => process.env.D1_AH_SCRIPTS_ARENA_ASSIST === "1";
// D1_AH_SCRIPTS_SQUAD_CELLS: a squad of several cells goes out with its bodies split over them as the content has them, not
// as a sum, which the activity host sends as bodies of the first cell (row_reports.mjs, splitSquad).
const splitSquads = () => process.env.D1_AH_SCRIPTS_SQUAD_CELLS === "1";

// A thread that another one kills in the same tick: BullShcript's scheduler goes through a copy of its list
// (LuaScheduler.tick), so the killed one still ran once more when its own wait ended in that very tick (a squad came back
// in the tick that took it away for good). Off the list, a thread waits for ever.
export function stopKilledThreads(scheduler) {
  if (typeof scheduler?.remove !== "function") return;
  const remove = scheduler.remove.bind(scheduler);
  scheduler.remove = (script) => {
    remove(script);
    if (script.state !== "done" && script.state !== "failed") script.gate = { describe: () => "killed", isReady: () => false };
  };
}

export class ActivitySession {
  // options: { bs, scripts, incidents, activity, bundles?, extraBundles?,
  //   tickHz?, seed?, phaseIndex?, emit(msg), strict? }
  static async create(options) {
    const Runtime = await sharedRuntimeClass(options.bs);
    const session = new ActivitySession(options, Runtime);
    session.sandboxApi = await loadSandboxApi(options.bs);
    return session;
  }

  constructor(options, Runtime) {
    const { bs, scripts, incidents } = options;
    this.bs = bs;
    this.api = bs.api;
    this.scripts = scripts;
    this.incidents = incidents;
    this.emit = options.emit;
    this.types = types56578(this.api.ActivityBundleItemType);
    this.stubs = installNatives56578(bs, (line) => this.log(line));
    installZoneVerbs(bs);
    installLeaveVerbs(bs);
    installChannelVerbs(bs);
    installGhostScanVerbs(bs);
    if (rowsOn()) installRowReportVerbs(bs);
    installPlayerVerbs(bs);
    this.activity =
      scripts.activity(options.activity) ??
      (options.stub && options.bundles ? scripts.stubActivity(options.activity) : undefined);
    if (!this.activity) {
      throw new Error(`no script starts activity ${options.activity}`);
    }
    this.tickHz = options.tickHz ?? DEFAULT_TICK_HZ;
    this.now = 0;
    this.ticks = 0;
    this.phaseIndex = options.phaseIndex ?? 0;
    this.players = undefined;
    this.soloKey = undefined;
    this.skips = new Map();
    this.changes = [];
    // Match acknowledgements to the command and incarnation this session actually issued.
    this.actorCommands = new Map();
    // Keep seat generations across wipes so a previously committed seat image cannot match a new action.
    this.passengerCommands = new Map();
    this.out = [];
    this.missing = new Map();
    this.stubHits = new Map();
    this.rowGaps = new Map();
    this.lifetime = undefined;
    this.endedSent = false;
    this.hardWipeArmed = false;
    this.allDead = false;
    this.activeBundles = undefined;

    if (options.bundles) {
      this.bundles = parseBundles(options.bundles);
      this.standIn = false;
      this.bundleNotes = [];
      // The scripts' own declarations name each Encounter row's archetype.
      const twins = standInBundles(scripts, this.activity, this.types, {
        extra: this.bundles.map((t) => t.bundle),
      });
      const n = annotateContent(this.bundles, twins.bundles, this.types);
      if (n > 0) this.bundleNotes.push(`content: ${n} Encounter rows take their archetype from the scripts`);
      const aliases = aliasContent(this.bundles, twins.bundles, this.api.fnv1);
      if (aliases > 0) this.bundleNotes.push(`content: ${aliases} script members bound to the one content row their name prefixes`);
      if (this.activity.synthesized) {
        this.bundleNotes.push(`no script starts ${this.activity.name}: a start-only stub on its content bundles`);
      }
    } else {
      const made = standInBundles(scripts, this.activity, this.types, {
        extra: options.extraBundles ?? [],
      });
      this.bundles = made.bundles;
      this.standIn = true;
      this.bundleNotes = made.notes;
    }
    keepVerbs(options.bs, this.bundles);
    this.namedMembers = namedSquads() && !this.standIn ? new NamedMembers(this.bundles, this.types) : undefined;
    if (this.namedMembers) this.bundleNotes.push(`named members: ${this.namedMembers.size} members of squads in the content`);
    const scriptByTag = new Map();
    for (const tag of this.bundles) {
      const file = scripts.scriptForBundle(tag.bundle, this.activity.destination);
      if (file && scripts.classDecl(file.path)?.chunk) {
        scriptByTag.set(tag.tag >>> 0, scripts.scriptTagOf(file.path));
      }
    }
    const rootSchema = scripts.schemaOf(this.activity.root);
    this.phaseRowOf = new Map(
      (rootSchema?.members ?? [])
        .filter((m) => m.kind === "class_instance")
        .map((m) => [m.type, m.name])
    );
    this.closure = scripts.closure([
      this.activity.root,
      ...this.bundles
        .map((t) => scripts.scriptForBundle(t.bundle, this.activity.destination)?.path)
        .filter(Boolean),
    ]);
    // OPT-IN (D1_SCRIPTS_KILLS_FROM_ALIVE): kills derived from squad_alive drops; undefined (nothing changes) unless asked for.
    this.kills = options.killsFromAlive ? this.makeKills(options.killsGate) : undefined;
    // OPT-IN (D1_AH_SCRIPTS_ARENA_ASSIST): undefined (nothing changes) unless asked for, and for a world with none of its rows.
    this.arena = arenaAssist() && !this.standIn
      ? new ArenaAssist({
          bundles: this.bundles,
          types: this.types,
          itemKey: this.api.itemKey,
          fnv1: this.api.fnv1,
          reportObjectAlive: (row, alive) => this.runtime.reportObjectAlive(row, alive),
          log: (line) => this.log(line),
        })
      : undefined;
    if (this.arena && !this.arena.active) this.arena = undefined;
    // OPT-IN (D1_SCRIPTS_DEFAULT_TASK): a default task for placed squads that have an objective and no task; undefined (nothing changes) unless asked for.
    // OPT-IN (D1_SCRIPTS_DEFAULT_OBJECTIVE = "1" | "base"): the same hook also gives a placed squad with no objective one (and so a task, whether or not the task knob is on).
    // OPT-IN (D1_SCRIPTS_NEAREST_ORDERS): precomputed nearest-area orders (tools/nearest-orders.mjs), through the same hook.
    // OPT-IN (D1_SCRIPTS_KNOWN_ORDERS): the orders squads are known to be placed with, ahead of every rule above, through the same hook.
    this.defaultTask = (options.defaultTask || options.defaultObjective || options.nearestOrders || options.knownOrders) && !this.standIn
      ? new DefaultTask({
          bundles: this.bundles,
          first: false, // rule "first" is our guess and sent squads to the wrong room (src/default_task.mjs)
          fnv1: this.api.fnv1,
          log: (line) => this.log(line),
          objectiveMode: options.defaultObjective || undefined,
          known: options.knownOrders,
          orders: options.nearestOrders,
          publicArea: this.activity.name.startsWith("ambient_"),
          tasks: Boolean(options.defaultTask),
          types: this.types,
        })
      : undefined;
    // Missing = no client count this placement. A value records whether any
    // count was positive. Only incoming squad_alive messages populate this:
    // assist also calls reportSquadAlive directly with synthetic counts.
    this.squadReports = new Map();
    // LAB ONLY: what the assist synthesised for a squad (item key -> true). Never the client's.
    this.assistReports = new Map();
    // What the generated waits read (natives56578.mjs held_down(), reports_flowing()): when a squad that was reported alive was
    // reported at 0 (key -> script seconds; a count above 0 or a new placement drops it), and whether any squad has been reported alive since
    // the world began (a hard wipe starts it again). Only incoming squad_alive messages set them, never the assist.
    this.squadDown = new Map();
    this.squadLost = new Map(); // of a public event's squads: how many each lost since its placement
    this.eventCalls = { due: null }; // the public event the host wants to begin (public_event), until its script hears of it
    this.eventSaid = new Map(); // `objective:incident` -> how often the game said it while a public event was on (event_incident)
    this.bodyReports = new Set(); // named members (item keys) the client has said something of
    this.placedBodies = new Map(); // squad or member -> its last placement (forgetBody)
    this.reportFlow = { on: false };
    // For a named member who falls with his squad (natives56578.mjs), by squad key: when it was last reported above 0 since its
    // placement, and since when it has been at 0 with its bundle active all that time. By actor key: when the script last placed
    // the member ("placed"), what the client last said of him since ("alive"), and when it said that he, alive until then, has
    // no unit ("diedAt"). And by squad key: the client's own last count, and when the script last placed the squad.
    this.squadUp = new Map();
    this.memberDown = new Map();
    this.members = new Map();
    // Squads and named members the scripts took away themselves (natives56578.mjs).
    this.gone = new Set();
    this.goneMembers = new Map();
    this.lastCounts = new Map();
    this.squadPlaced = new Map();
    // Player monitors (item keys) the client has reported anyone in: what was_entered() answers. A hard wipe forgets them.
    this.entered = new Set();
    // Bundles the host has made active (active_bundles: the slice sets any client has been in; the host does not say which), what
    // area_entered() answers. `passed`: those every player is in or beyond now (the last message's; it shrinks when somebody goes
    // back), what area_passed() answers. A hard wipe empties both. The lab assist's own activations are not in them.
    this.areas = new Set();
    this.passed = new Set();
    // Squads the client never gave a live count but whose record state it reported (squad_state): key -> "up" after a state 2 or 3,
    // "down" after a later state 1. Only for squads with no squad_alive at all; a squad with counts is decided by its counts.
    this.stateOnly = new Map();
    this.squadStates = new Map(); // squad -> its last state from the client
    this.zeros = new Map(); // squad -> a count of 0 that waits for that state (passZeros)
    // D1_AH_SCRIPTS_SQUAD_COUNTS: per squad, since its latest placedAt: did the client report it up (state 2 or 3), and
    // did it send a count. Key -> {placedAt, up, counted}.
    this.sincePlaced = new Map();
    this.cells = splitSquads() ? this.squadCells() : undefined;
    // OPT-IN (D1_SCRIPTS_RECORDED_TEMPERS).
    this.tempers = options.recordedTempers ? recordedTempers(this.activity.name) : undefined;
    // With the generations off no member row may go out that did not before.
    this.gateGlow = comeAndGo() ? new GateGlow(this.bundles, this.types) : undefined;
    this.runtime = new Runtime({
      bundles: /^ambient_/.test(this.activity.name) ? this.bundles.map((t) => this.pointsAtObjects(t)) : this.bundles,
      clock: { activityTicks: () => this.now },
      log: (line) => this.log(line),
      // The activity host encodes only the reference of navPoints[0]; the export has no positions, so none are given.
      navPoints: this.bundles.flatMap((t) =>
        t.rows.filter((r) => r.typeId === this.types.NavPoint).map((r) => ({ bundle: t.bundle, typeIndex: r.typeIndex }))
      ),
      onActivityComplete: () => this.activityComplete(),
      onActivityFlag: (hash, active) => {
        this.who?.everybody(hash, active);
        this.out.push({ active, hash: hash >>> 0, type: "activity_flag" });
      },
      onItemChange: (change) => {
        if (change.kind === "passenger" && memberStates()) change = this.passengerChange(change);
        if (change.kind === "squad") change = splitSquad(change, this.cells?.get(this.api.itemKey(change.item.bundle, change.item.typeIndex)));
        change = this.rowReports?.outgoing(change) ?? change;
        this.changes.push(this.defaultTask ? this.defaultTask.apply(change) : change);
        this.kills?.onChange(change, this.types.Squad);
        this.newBodies(change);
        this.rowReports?.changed(change);
        this.who?.changed(change);
        if (change.kind === "squad" && change.state?.placedAt != null) {
          const key = this.api.itemKey(change.item.bundle, change.item.typeIndex);
          const { placedAt } = change.state;
          if (this.squadLost.get(key)?.placedAt !== placedAt) this.squadLost.set(key, { placedAt, count: 0 });
        }
        if (change.kind === "squad" && squadCounts() && change.state?.placedAt != null) {
          const key = this.api.itemKey(change.item.bundle, change.item.typeIndex);
          if (this.sincePlaced.get(key)?.placedAt !== change.state.placedAt) {
            this.sincePlaced.set(key, { placedAt: change.state.placedAt, up: false, down: false, counted: false });
            this.zeros.delete(key); // it was about those before
            this.namedMembers?.placed(change.item);
          }
        }
        if (change.kind === "actor" && memberStates()) {
          const key = this.api.itemKey(change.item.bundle, change.item.typeIndex);
          const command = change.state.commandScript;
          if (change.state.placed === false || change.state.enabled === false) {
            this.actorCommands.delete(key);
          } else if (command) {
            const generation = change.state.incarnation ?? 1;
            const previous = this.actorCommands.get(key);
            if (previous && previous.generation !== generation) {
              const record = this.runtime?.world.at(key);
              if (record) delete record.actorCommandScript;
            }
            this.actorCommands.set(key, {
              generation,
              cookie: command.cookie,
              wireCookie: command.cookie & 0x7fffffff,
              length: command.atoms.length,
              reportedPc: previous?.generation === generation && previous.cookie === command.cookie ? previous.reportedPc : undefined,
            });
          } else if (change.state.incarnation !== undefined && this.actorCommands.get(key)?.generation !== change.state.incarnation) {
            this.actorCommands.delete(key);
          }
        }
      },
      onItemsCleared: (items) => {
        for (const row of items) {
          this.rowReports?.forget(row);
          this.who?.forget(row);
          this.carriers?.forget(row);
          if (row.typeId === this.types.Actor) {
            this.actorCommands.delete(this.api.itemKey(row.bundle, row.typeIndex));
            this.members.delete(this.api.itemKey(row.bundle, row.typeIndex));
          }
          if (row.typeId === this.types.Squad) {
            this.squadReports.delete(this.api.itemKey(row.bundle, row.typeIndex));
            this.assistReports.delete(this.api.itemKey(row.bundle, row.typeIndex));
            this.squadDown.delete(this.api.itemKey(row.bundle, row.typeIndex));
            this.squadUp.delete(this.api.itemKey(row.bundle, row.typeIndex));
            this.memberDown.delete(this.api.itemKey(row.bundle, row.typeIndex));
            this.lastCounts.delete(this.api.itemKey(row.bundle, row.typeIndex));
            this.squadStates.delete(this.api.itemKey(row.bundle, row.typeIndex));
            this.zeros.delete(this.api.itemKey(row.bundle, row.typeIndex));
            this.stateOnly.delete(this.api.itemKey(row.bundle, row.typeIndex));
          }
        }
        this.kills?.onCleared(items);
        for (const row of items) this.gateGlow?.forget(row);
        this.defaultTask?.reset();
        this.consoles?.cleared(items);
        this.out.push({ items: items.map((i) => ({ ...i })), type: "rows_cleared" });
      },
      onPhaseStarted: (decl) => this.phaseStarted(decl),
      phaseProgress: {
        read: () => this.phaseIndex,
        write: (index) => {
          this.phaseIndex = index;
        },
      },
      players: () => this.playerList(),
      scriptFor: (tag) => scriptByTag.get(tag >>> 0),
      scripts: scripts.scriptSource(),
      seed: options.seed,
      squadPlacedByDefault: () => false,
      tickSeconds: 1 / this.tickHz,
      types: this.types,
    });
    // Without generations (public areas) a new wave says nothing to the client by itself: the count must not run on.
    if (carriersOn() && process.env.D1_AH_SCRIPTS_SQUAD_GENERATION === "1") dropsRunOn(this.runtime);
    // The Ghost comes back at every console (src/console_scans.mjs).
    this.consoles = this.standIn ? undefined : new ConsoleScans(bs, this.runtime, this.bundles, this.types,
      this.closure.map((path) => scripts.byPath.get(path)?.text ?? ""), (line) => this.log(line));
    this.doors = this.standIn || process.env.D1_AH_SCRIPTS_DEVICE_ROWS !== "1" ? undefined
      : new DoorOpens(bs, this.runtime, this.bundles, this.types, this.activity.name, (line) => this.log(line));
    this.spawnFrom = spawnPlaces(this.api.itemKey, this.types.Squad); // squad key -> the squad whose spawn places it uses
    bindSquadReports(this.runtime, this.squadReports, this.api.itemKey, this.assistReports, {
      spawnFrom: this.spawnFrom,
      down: this.squadDown, lost: this.squadLost, said: this.eventSaid, calls: this.eventCalls, up: this.squadUp, memberDown: this.memberDown, members: this.members, lastCounts: this.lastCounts, zeros: this.zeros, squadPlaced: this.squadPlaced, entered: this.entered, areas: this.areas, passed: this.passed, flow: this.reportFlow, stateOnly: this.stateOnly, gone: this.gone, goneMembers: this.goneMembers, named: this.namedMembers,
      publicArea: /^ambient_/.test(this.activity.name),
    });
    bindDeviceReset(this.runtime);
    bindCues(this.runtime);
    this.who = new Players({
      itemKey: this.api.itemKey,
      keys: () => this.playerList().map((p) => p.characterKey),
      out: (message) => this.out.push(message),
      runtime: this.runtime,
      types: this.types,
    });
    this.scans = new GhostScans(this.runtime, this.bundles, this.api.itemKey);
    // Only in the activities of D1_AH_SCRIPTS_ROWS_ACTIVITIES: what the client reports of a row beyond what BullShcript keeps,
    // a killed thread that runs no more, and a player who lives again (lives()).
    if (rowsOn()) {
      stopKilledThreads(this.runtime.scheduler);
      this.rowReports = new RowReports(this.runtime, this.types, this.api.itemKey, this.namedMembers, this.bundles);
      // A member placed anew with its squad: what was reported of the one before says nothing of it.
      if (this.namedMembers) this.namedMembers.onPlaced = (bundle, typeIndex) => this.rowReports.members.delete(this.api.itemKey(bundle, typeIndex));
    }
    // OPT-IN (D1_AH_SCRIPTS_CARRIERS): what a carrier drops is carried until the client says that the drop is done.
    this.carriers = carriersOn() && this.namedMembers
      ? new Carriers(this.types, this.namedMembers, { reset: (row) => this.runtime.reportActorDropAck(row, 0, false) })
      : undefined;
    if (this.carriers) {
      this.rowReports.onPlacing = (row, verb) => this.carriers.placed(row, verb);
      this.rowReports.onPutDown = (row, squad) => this.carriers.puts(row, squad, this.now / this.tickHz);
    }
    this.letGo = [];
    // OPT-IN (D1_SCRIPTS_EARLY_TRIGGERS): unset, nothing is installed.
    this.earlyTriggers = options.earlyTriggers ? keepEarlyTriggers(this.runtime, (line) => this.log(line)) : undefined;
    // LAB ONLY (D1_AH_SCRIPTS_ASSIST): unset, nothing is installed.
    this.assist = options.assist ? new Assist(this, options.assist) : undefined;
  }

  // The squad rows' import identifiers (the content export's importIdent), by item key.
  makeKills(gate) {
    const idents = new Map();
    for (const tag of this.bundles) {
      for (const row of tag.rows) {
        if (row.typeId === this.types.Squad && row.importIdent !== undefined && row.importIdent !== 0) {
          idents.set(keyOf({ bundle: tag.bundle, typeIndex: row.typeIndex }), Number(row.importIdent) >>> 0);
        }
      }
    }
    return new KillsFromAlive({
      // If BullShcript's internals have changed, say so and fall back to its own route: a mission must not stop on this.
      creditRow: (key, ident) => {
        try {
          creditRowKill(this.runtime, key, ident);
        } catch (error) {
          this.log(`kills-from-alive: ${key} not credited to its row (${error.message}); reported by identifier instead`);
          this.runtime.reportSquadKill(ident);
        }
      },
      identOf: (key) => idents.get(key),
      kill: (details) => this.runtime.reportKill(details),
      log: (text) => this.log(text),
      // The host's own count of the rows carrying an identifier (the rows creditSharedKill chooses between).
      sharedBy: (ident) => this.runtime.identSquads().get(ident)?.size ?? 0,
      squadKill: (ident) => this.runtime.reportSquadKill(ident),
      ...(gate ? { gate: KILLS_GATE } : {}),
    });
  }

  log(line) {
    const stub = /^stub56578 (.*?):(\w+) /.exec(line);
    if (stub) {
      this.stubHits.set(stub[2], (this.stubHits.get(stub[2]) ?? 0) + 1);
    }
    let missing = missingNativeOf(line);
    if (missing && this.bs.nativeRegistry.lookup(missing.method)) {
      // A verb BullShcript has, answering "unknown" for a row it cannot
      // place: a binding gap (stand-in bundles, or content missing a row).
      this.rowGaps.set(missing.method, (this.rowGaps.get(missing.method) ?? 0) + 1);
      missing = undefined;
    }
    if (missing) {
      const entry = this.missing.get(missing.method) ?? { calls: 0, on: new Set() };
      entry.calls += 1;
      entry.on.add(missing.on);
      this.missing.set(missing.method, entry);
    }
    const msg = { text: line, type: "log" };
    if (stub) msg.stub = stub[2];
    if (missing) msg.missing = missing.method;
    this.out.push(msg);
  }

  playerList() {
    if (this.players) {
      return this.players;
    }
    return this.soloKey === undefined
      ? []
      : [{ characterKey: this.soloKey, powerLevel: undefined, ready: true }];
  }

  // Reply to hello: what will run.
  loaded() {
    const a = this.activity;
    return {
      activity: a.name,
      bundles: this.bundles.map((t) => ({
        bundle: t.bundle,
        path: t.path,
        rows: t.rows.length,
        tag: t.tag,
      })),
      compile_errors: this.scripts.compileErrors(this.closure),
      drives_lifetime: this.scripts.drivesLifetime(this.closure),
      notes: this.bundleNotes,
      phases: a.phases.map((p, index) => ({
        index,
        name: p.name,
        name_hash: p.hash >>> 0,
        slice: p.slice,
        slice_hash: this.api.sliceRegionHash(p.slice) >>> 0,
      })),
      proto: PROTOCOL_VERSION,
      script_tags: this.runtime.scriptTags,
      stand_in: this.standIn,
      start: {
        region_spawn_transitions: a.start.regionSpawnTransitions ?? {},
        spawn_transition: a.start.spawnTransition,
        start_phase: a.start.startPhase?.name,
        start_slice: a.start.startSlice,
        time_of_day: a.start.timeOfDay,
      },
      stub: a.stub,
      tick_hz: this.tickHz,
      type: "loaded",
    };
  }

  start() {
    this.runtime.start();
    this.assist?.scan();
    this.collect();
    this.out.unshift({
      drives_lifetime: this.scripts.drivesLifetime(this.closure),
      script_tags: this.runtime.scriptTags,
      stubs: [...this.stubs],
      type: "ready",
      // BullShcript keeps incident listeners host-side by design (they count
      // incidents for an import identifier and have no row in any bundle; the
      // content export confirms it), so they are listed apart, not as gaps.
      host_side: this.runtime.unresolvedBindings.filter((p) => this.hostSide(p)),
      unresolved: this.runtime.unresolvedBindings.filter((p) => !this.hostSide(p) && !this.rowReports?.boundHere.has(p) && !this.scans.bound.has(p)),
    });
  }

  // Bindings no bundle row backs by design: incident listeners (BullShcript's
  // rule) and members declared `activity_flag`, which are flags on the players
  // bound by identifier (BullShcript names only `_activity_flag` fields so; the
  // content export has no row for either).
  hostSide(path) {
    if (isHostSideBinding(path)) return true;
    if (!this.activityFlagMembers) {
      this.activityFlagMembers = new Set();
      for (const p of this.closure) {
        for (const m of this.scripts.schemaOf(p)?.members ?? []) {
          if (m.type === "activity_flag") this.activityFlagMembers.add(m.name);
        }
      }
    }
    return this.activityFlagMembers.has(path.slice(path.lastIndexOf(".") + 1));
  }

  phaseStarted(decl) {
    const name = this.phaseRowOf.get(decl) ?? decl;
    const authored = this.activity.phases.find((p) => p.name === name);
    this.doors?.phase(name);
    this.out.push({
      decl,
      index: this.runtime.phaseIndex,
      name,
      name_hash: this.api.fnv1(name) >>> 0,
      slice: authored?.slice,
      slice_hash:
        authored?.slice === undefined
          ? undefined
          : this.api.sliceRegionHash(authored.slice) >>> 0,
      type: "phase",
    });
  }

  activityComplete() {
    const known = this.incidents.byName.get("activity_complete");
    this.out.push({
      id: known?.id,
      name: "activity_complete",
      name_hash: known?.hash ?? this.api.fnv1("activity_complete") >>> 0,
      type: "activity_complete",
    });
  }

  // A public event's marker hangs on an object of it (nav_point_activate): the client finds where one stands by its reference
  // (56578 0x109880), as with a nav point's below, and the export has no places.
  pointsAtObjects(tag) {
    const { bundle } = tag;
    const rows = tag.rows.map((r) => (r.typeId !== this.types.Object || r.objectPosition ? r
      : { ...r, objectPosition: { ref: { bundle, typeId: r.typeId, typeIndex: r.typeIndex } } }));
    return { ...tag, rows };
  }

  // The runtime sends seat/release actions. Build 56578 applies a fresh generation for each.
  passengerChange(change) {
    const key = this.api.itemKey(change.item.bundle, change.item.typeIndex);
    const generation = (this.passengerCommands.get(key)?.generation ?? 0) + 1;
    const passenger = change.state.passenger ?? null;
    this.passengerCommands.set(key, { generation, passenger, reported: false });
    return {
      ...change,
      state: { generation, passenger },
    };
  }

  // A carrier let these go: the scripts' own state of the squads no longer has them carried either.
  land(changes) {
    const { state } = this.runtime.context ?? {};
    for (const { item, kind } of changes) {
      const held = kind === "squad" ? state?.squad(item) : undefined;
      if (held?.carried) state.setSquad(item, { ...held, carried: false });
    }
    this.letGo.push(...changes);
  }

  // Item changes become one `rows` message; then the derived signals.
  collect() {
    if (this.namedMembers) this.changes.push(...this.namedMembers.due(this.runtime.now));
    if (this.carriers) this.land(this.carriers.overdue(this.now / this.tickHz));
    if (this.changes.length > 0 || this.letGo.length > 0) {
      this.arena?.apply(this.changes);
      if (this.namedMembers) {
        for (const line of this.namedMembers.apply(this.changes, this.runtime.now)) this.log(line);
      }
      if (this.carriers) this.changes = [...this.letGo.splice(0), ...this.carriers.apply(this.changes, this.now / this.tickHz)];
      const changes = this.changes.map((change) => {
        const spawnFrom = change.kind === "squad" && change.item && this.spawnFrom?.get(this.api.itemKey(change.item.bundle, change.item.typeIndex));
        if (spawnFrom) change = { ...change, state: { ...change.state, spawnFrom } };
        // Here, after named_members.mjs has said which squads are placed.
        if (change.kind === "squad" && this.tempers) return withRecorded(change, this.tempers);
        if (change.kind === "playerObjective" && change.state.progress && progressCounters()) {
          const { progress: { min, max }, ...state } = change.state;
          if (!state.progressItem && Number.isInteger(min) && Number.isInteger(max)
              && min >= -0x80000000 && min <= 0x7fffffff && max >= 0 && max <= 0x7fffffff) {
            state.progress = { current: min, total: max };
          }
          return { ...change, state };
        }
        if (change.kind === "actor") {
          return namedCommandAtoms(change);
        }
        if (change.kind === "loot") {
          // The host matches pickup incidents against this; it is not part of the row.
          const object = [...this.runtime.objects].find((o) => o.row && keyOf(o.row) === keyOf(change.item));
          const material = object && (this.runtime.importIdentOf(object.row) ?? object.boundIdentifier);
          return material === undefined ? change : { ...change, wire: { material } };
        }
        if (change.kind !== "lifetime") {
          return change;
        }
        this.lifetime = change.state.state;
        return {
          ...change,
          wire: { phase: lifetimeWirePhase(change.state.state) },
        };
      });
      this.changes = [];
      this.gateGlow?.saw(changes, this.now / this.tickHz);
      // rows go before whatever the same step said about phases and ends
      this.out.unshift({ changes, type: "rows" });
    }
    const glow = this.gateGlow?.due(this.now / this.tickHz) ?? [];
    if (glow.length > 0) this.out.push({ changes: glow, type: "rows" }); // after the squads it follows
    const armed = this.runtime.hardWipeArmed === true;
    if (armed !== this.hardWipeArmed) {
      this.hardWipeArmed = armed;
      this.out.push({ armed, type: "hard_wipe_armed" });
    }
    const dead = this.runtime.allPlayersDead === true;
    if (dead !== this.allDead) {
      this.allDead = dead;
      this.out.push({ dead, type: "all_dead" });
    }
    if (
      !this.endedSent &&
      (this.lifetime === RUNTIME_LIFETIME_ENDED || this.runtime.activityEnded)
    ) {
      this.endedSent = true;
      this.out.push({ type: "ended" });
    }
  }

  // The squads of more than one cell: the bodies each cell has in the content.
  squadCells() {
    const cells = new Map();
    for (const tag of this.bundles) {
      for (const row of tag.rows ?? []) {
        if (row.typeId === this.types.Squad && row.cells?.length > 1) cells.set(this.api.itemKey(tag.bundle, row.typeIndex), row.cells.map(Number));
      }
    }
    return cells;
  }

  // The squad an actor row is counted with, as BullShcript has it: the Squad row before it in its bundle.
  squadKeyOf(row) {
    let squad;
    for (const entry of this.bundles.find((t) => t.bundle >>> 0 === row.bundle >>> 0)?.rows ?? []) {
      if (entry.typeId === this.types.Squad) squad = entry.typeIndex;
      else if (entry.typeId === this.types.Actor && entry.typeIndex === row.typeIndex) break;
    }
    return squad === undefined ? undefined : this.api.itemKey(row.bundle, squad);
  }

  // Whether the bundle's area is one the host has active (all of them until it names a set).
  bundleActive(bundle) {
    return this.activeBundles?.has(bundle >>> 0) ?? true;
  }

  // Only time in an active area counts towards a member's fall with his squad: it starts again when the area is back. A death
  // report is taken back if its area is left within 2 s of it.
  restartInactive() {
    for (const down of this.memberDown.values()) down.at = this.bundleActive(down.bundle) ? (down.at ?? this.runtime.now) : undefined;
    for (const said of this.members.values()) if (said.diedAt !== undefined && this.runtime.now - said.diedAt < 2 && !this.bundleActive(said.bundle)) said.diedAt = undefined;
  }

  // at: when the client said so
  countedAlive(row, count, at) {
    this.arena?.squadAlive(row, count);
    this.squadAlive(row, count, at);
  }

  // The counts of 0 that may go to the scripts now (of one squad: its state just said so). The client's count reads 0 while members still
  // stand: as they spawn, and as one of several dies. In 40 logs of Our servers (December 2026) it came back above 0 some 4,800 times, 2,800
  // of them after more than 3 s, and the ogre of Chamber of Night read 0 for 12 s before it fell. The squad's own state is 2 or 3 as long as
  // it fights and 1 when it is finished: so a 0 waits for that, but no longer than ZERO_WAIT (about 60 squads of 14,000 never got there; of
  // the counts that came back, 99 % did within it).
  passZeros(only) {
    for (const [key, { row, at }] of this.zeros) {
      if (only !== undefined ? key !== only : (this.squadStates.get(key) === 2 || this.squadStates.get(key) === 3) && this.runtime.now - at < ZERO_WAIT) continue;
      this.zeros.delete(key);
      if (only === undefined && this.runtime.now - at >= ZERO_WAIT) this.log(`squad count: ${key} is at 0 after ${ZERO_WAIT} s, its state never said finished`);
      this.countedAlive(row, 0, at);
    }
  }

  // A count of 0 does not hold while a named member of the squad last reported alive (named_members.mjs).
  heldCount(row, count) {
    return this.namedMembers && squadCounts() ? this.namedMembers.squadCount(row, count) : count;
  }

  // Runs one host message; returns the messages it produced, in order.
  // The client's count for a squad (squad_alive), or one taken from its own reports (D1_AH_SCRIPTS_SQUAD_COUNTS).
  squadAlive(row, rawCount, at = this.runtime.now) {
    const r = this.runtime;
    const count = this.heldCount(row, rawCount);
    const key = this.api.itemKey(row.bundle, row.typeIndex);
    this.lastCounts.set(key, rawCount);
    const since = this.sincePlaced.get(key);
    if (since && count > 0) since.counted = true;
    const wasAlive = this.squadReports.get(key) === true;
    // A squad with a live count is decided by its counts from now on, even if its state came first (squad_state below).
    this.stateOnly.delete(key);
    // The report is written first: a count that rises from 0 reads as a new placement to the squad's body bookkeeping (natives56578.mjs
    // drops the history then), and the client's own report must stay in it.
    // A squad that stood (state 2 or 3, then 1) and was never counted above 0 (killed before its first live report) was there: its 0 is a
    // death, not "not spawned yet". One body stands in for it, or no wait that is never carried on would end.
    const stood = count === 0 && since?.down === true && !since.counted;
    if (stood) r.reportSquadAlive(row, 1);
    r.reportSquadAlive(row, count);
    this.squadReports.set(key, count > 0 || wasAlive || stood);
    if (count > 0) {
      this.squadUp.set(key, this.runtime.now);
      this.memberDown.delete(key);
    } else if (this.squadUp.has(key) && !this.memberDown.has(key)) {
      // no start time while the area is not active (restartInactive)
      this.memberDown.set(key, { at: this.bundleActive(row.bundle) ? at : undefined, bundle: row.bundle >>> 0 });
    }
    if (count > 0) {
      this.reportFlow.on = true;
      this.squadDown.delete(key);
    } else if ((wasAlive || stood) && !this.squadDown.has(key)) {
      if (stood) this.reportFlow.on = true;
      this.squadDown.set(key, at);
    }
    this.kills?.onAlive(keyOf(row), count, this.now / this.tickHz);
  }

  handle(msg) {
    this.out = [];
    const r = this.runtime;
    switch (msg.type) {
      case "start":
        this.start();
        return this.flush();
      case "tick": {
        if (msg.now !== undefined) {
          this.now = Number(msg.now);
        }
        this.passZeros();
        r.tick();
        this.rowReports?.lateTimers();
        this.consoles?.tick(this.endedSent || r.activityEnded);
        this.doors?.tick();
        this.assist?.scan();
        this.ticks += 1;
        this.collect();
        const assisted = this.arena?.tick(r.now) ?? [];
        if (assisted.length > 0) this.out.push({ changes: assisted, type: "rows" });
        const done = { now: this.now, ticks: this.ticks, time: r.now, type: "tick_done" };
        if (msg.threads) {
          done.threads = r.debugSnapshot().threads;
        }
        this.out.push(done);
        return this.flush(false);
      }
      case "active_bundles":
        // the lab assist's own activations (assist.mjs activateHeldBack) stay on
        this.activeBundles = new Set([
          ...(msg.bundles ?? []).map((b) => Number(b) >>> 0),
          ...(this.assist?.extraBundles ?? []),
        ]);
        r.setActiveBundles(this.activeBundles);
        this.restartInactive();
        for (const b of msg.bundles ?? []) this.areas.add(Number(b) >>> 0);
        // the host's word of now, not a sum; a message without `passed` speaks of a lone client: where it is, everybody is
        this.passed.clear();
        for (const b of msg.passed ?? msg.bundles ?? []) this.passed.add(Number(b) >>> 0);
        break;
      case "event_start":
      case "event_stop":
        this.publicEvent(msg);
        break;
      case "players":
        this.players = (msg.players ?? []).map((p) => ({
          characterKey: String(p.key),
          powerLevel: p.power,
          ready: p.ready ?? false,
          teamIndex: p.team,
        }));
        break;
      case "player_joined":
        r.notePlayerJoined(String(msg.key));
        break;
      case "player_left":
        r.notePlayerLeft(String(msg.key));
        break;
      case "player_spawned":
        this.spawned(msg.key === undefined ? undefined : String(msg.key));
        break;
      case "player_died":
        r.reportPlayerDied(String(msg.key));
        this.who.died(msg.key);
        break;
      case "player_respawned":
        r.reportPlayerRespawned(String(msg.key));
        this.who.lives(msg.key);
        break;
      case "trigger":
        this.earlyTriggers?.fired(this.api.itemKey(item(msg).bundle, item(msg).typeIndex));
        this.who.trips(item(msg), msg.key);
        r.reportTriggerFired(item(msg));
        break;
      case "cinematic_finished":
        r.reportCinematicFinished(item(msg));
        break;
      case "cinematic_skipped":
        this.skipped(msg);
        break;
      case "incident":
        this.incident(msg);
        break;
      case "squad_alive": {
        const row = item(msg);
        const key = this.api.itemKey(row.bundle, row.typeIndex);
        const count = Number(msg.count);
        // (a squad with a tally of its own counts what it lost: its 0 is one)
        if (count === 0 && squadCounts() && this.lastCounts.get(key) > 0 && !r.world.at(key)?.tally) {
          if (this.zeros.has(key)) break;
          this.zeros.set(key, { row, at: r.now });
          // a kill goes with the count as it came: its incident is seconds old at most (kills_from_alive.mjs)
          this.kills?.onAlive(keyOf(row), this.heldCount(row, 0), this.now / this.tickHz);
          break;
        }
        this.zeros.delete(key);
        this.countedAlive(row, count);
        break;
      }
      case "squad_state": {
        // A squad's record state (host: script_bridge.rs SquadState). In one tester run on Our servers (15 Dec) eight squads that
        // also reported counts showed state 1 only at or just after their last count fell to 0, never while a member stood, and a
        // boss squad that never reported a count went 2, 3, then 1 as it was killed. So, for a squad with NO count from the client:
        // a state 1 after a state 2 or 3 is taken as "reported alive, then reported at 0", and held_down() then measures it as usual.
        // A state 2 or 3 after that stands it back up. For squads with counts it only ends a waiting 0 (passZeros).
        const row = item(msg);
        const key = this.api.itemKey(row.bundle, row.typeIndex);
        const state = Number(msg.state);
        this.squadStates.set(key, state);
        if (state !== 2 && state !== 3) this.passZeros(key);
        this.rowReports?.take(msg, row);
        // D1_AH_SCRIPTS_SQUAD_COUNTS: a squad placed again (Devil's Lair's second rushers, sq_objective_fallen02e) went
        // state 2, 3, then 1 with no count at all for that placement, and the refinery waited on it at "2 of 3". The
        // client's own state 1 after 2 or 3 is "was up, now none" (as below for squads that never had a count): with no
        // count since the squad's latest placement it goes in as the client's count of 0.
        const since = squadCounts() ? this.sincePlaced.get(key) : undefined;
        if (since && (state === 2 || state === 3)) since.up = true;
        const zero = Boolean(since && state === 1 && since.up && !since.counted);
        if (since) since.down = zero;
        // The state is taken as before, then (D1_AH_SCRIPTS_SQUAD_COUNTS) the client's count of 0 from it.
        stateOnly: {
          // squad_alive drops the stateOnly entry, so this leaves every squad that has a count (in any message order) to its counts.
          if (this.squadReports.has(key) && !this.stateOnly.has(key)) break stateOnly;
          if (state === 2 || state === 3) {
            if (this.stateOnly.get(key) === "down") {
              // Remove only the zero inferred below. Without a client count, reads fall back to the placed roster.
              const record = r.world.at(key);
              if (record?.squadAlive === 0) delete record.squadAlive;
              this.log(`squad ${key}: state ${state} again after state 1 (no count from the client): standing`);
            }
            this.stateOnly.set(key, "up");
            this.squadDown.delete(key);
          } else if (state === 1 && this.stateOnly.get(key) === "up") {
            this.stateOnly.set(key, "down");
            r.reportSquadAlive(row, 0);
            this.squadReports.set(key, true);
            this.reportFlow.on = true;
            if (!this.squadDown.has(key)) this.squadDown.set(key, this.runtime.now);
            this.log(`squad ${key}: no live count from the client; its state went to 1 after 2 or 3: taken as down (squad_state)`);
          }
        }
        if (zero) {
          this.log(`squad ${key}: state 1 after 2 or 3 with no count above 0 since its placement: the client's count of 0 from it`);
          this.squadAlive(row, 0);
        }
        break;
      }
      case "squad_combat":
        r.reportSquadCombatCount(item(msg), Number(msg.count));
        break;
      case "squad_tally":
        r.reportSquadTally(item(msg), (msg.tally ?? []).map(Number));
        break;
      case "squad_lost":
        Object.assign(this.squadLost.get(this.api.itemKey(item(msg).bundle, item(msg).typeIndex)) ?? {}, { count: Number(msg.count) });
        break;
      case "public_event":
        this.eventCalls.due = String(msg.name);
        break;
      case "event_incident":
        this.eventSaid.set(`${this.api.itemKey(item(msg).bundle, item(msg).typeIndex)}:${msg.name_hash >>> 0}`, Number(msg.count));
        break;
      case "squad_kill":
        r.reportSquadKill(Number(msg.ident) >>> 0, msg.at);
        break;
      case "kill":
        r.reportKill(msg.details ?? {});
        break;
      case "object_alive":
        r.reportObjectAlive(item(msg), Boolean(msg.alive));
        break;
      case "ghost_scan":
        this.scans.take(msg, item(msg));
        break;
      case "squad_at_area":
      case "squad_engaged":
      case "hop_on":
      case "object_held":
      case "monitor_all":
      case "actor_events":
      case "actor_shield":
        if (msg.type === "object_held") this.who.holds(msg, item(msg));
        this.rowReports?.take(msg, item(msg));
        break;
      case "player_monitor":
        r.reportPlayerMonitor(item(msg), Number(msg.count));
        if (Number(msg.count) > 0) this.entered.add(this.api.itemKey(item(msg).bundle, item(msg).typeIndex));
        break;
      case "health":
        r.reportHealth(item(msg), Number(msg.current), Number(msg.max));
        break;
      case "objective_count":
        r.reportObjectiveCount(item(msg), Number(msg.slot ?? 0), Number(msg.count));
        break;
      case "actor_bound":
        r.reportActorBound(item(msg), Boolean(msg.flag7), Boolean(msg.flag8));
        this.bodyReports.add(this.api.itemKey(item(msg).bundle, item(msg).typeIndex));
        break;
      case "actor_health":
        r.reportActorHealth(item(msg), Number(msg.fraction));
        this.bodyReports.add(this.api.itemKey(item(msg).bundle, item(msg).typeIndex));
        break;
      case "actor_drop_ack":
        if (this.carriers) msg.drop_id = this.carriers.scriptsDrop(item(msg), msg.drop_id);
        r.reportActorDropAck(item(msg), msg.drop_id, Boolean(msg.in_progress));
        if (this.carriers) this.land(this.carriers.ack(item(msg), msg.drop_id, Boolean(msg.in_progress)));
        break;
      case "squad_drop_ack":
        if (this.carriers) this.land(this.carriers.putAck(item(msg), Number(msg.drop_id), Boolean(msg.in_progress)));
        break;
      case "actor_standing":
        r.reportActorStanding(item(msg), msg.epoch, Boolean(msg.standing));
        break;
      case "actor_command_script":
        r.reportActorCommandScript(item(msg), {
          cookieRunning: msg.cookie_running,
          heartbeat: msg.heartbeat,
          pcReached: msg.pc_reached,
        });
        break;
      case "actor_state": {
        const row = item(msg);
        if (this.namedMembers) msg.generation = this.namedMembers.scriptsOwn(row, msg.generation);
        // What the client says of the member himself stands above his squad's count (generation 0: an earlier one's report).
        if (typeof msg.failed === "boolean" && Number.isInteger(msg.generation) && msg.generation > 0) {
          const key = this.api.itemKey(row.bundle, row.typeIndex);
          const last = this.members.get(key);
          // A death said in an area that is not active is none: a unit that streams out is reported the same way.
          const diedAt = msg.failed ? (last?.alive ? (this.bundleActive(row.bundle) ? this.runtime.now : undefined) : last?.diedAt) : undefined;
          this.members.set(key, { placed: last?.placed ?? 0, alive: !msg.failed, diedAt, squad: this.squadKeyOf(row), bundle: row.bundle >>> 0 });
        }
        // A named member's own report is also its bound state for is_bound(), which reads only actor_bound, a
        // report the host does not send: failed set = no unit (flag7), not set = bound (flag8). The client set
        // failed when Devil's Lair's captain and each of its shanks died (56578, emulator bec4647), and only then.
        if (memberStates() && typeof msg.failed === "boolean" && Number.isInteger(msg.generation) && msg.generation > 0) {
          r.reportActorBound(row, msg.failed, !msg.failed);
          this.bodyReports.add(this.api.itemKey(row.bundle, row.typeIndex));
        }
        if (memberStates() && typeof msg.failed === "boolean" && Number.isInteger(msg.generation) && msg.generation > 0) {
          this.rowReports?.member(row, !msg.failed);
        }
        if (this.namedMembers && typeof msg.failed === "boolean") {
          const again = this.namedMembers.reportMember(row, Number.isInteger(msg.generation) && msg.generation > 0 && !msg.failed);
          if (again && squadCounts()) {
            // The member went down after its squad's client count of 0 (named_members.mjs): that count goes in again.
            this.log(`squad ${again.bundle}:${again.typeIndex}: its member went down after its count of 0: counted again`);
            this.squadAlive(again, 0);
          }
        }
        const command = this.actorCommands.get(this.api.itemKey(row.bundle, row.typeIndex));
        if (command && msg.generation === command.generation && msg.cookie === command.wireCookie
            && msg.failed === false && Number.isInteger(msg.pc) && msg.pc >= 0 && msg.pc <= command.length
            && msg.pc >= (command.reportedPc ?? 0)) {
          command.reportedPc = msg.pc;
          // The heartbeat goes up while an atom runs: without it BullShcript takes a script that stays 6 s on its first
          // atom (a long flight, a cast) for one that never started, and starts it over. A host that sends none leaves
          // the runtime's existing value as it was.
          const heartbeat = Number.isInteger(msg.heartbeat) ? msg.heartbeat : undefined;
          r.reportActorCommandScript(row, { cookieRunning: command.cookie, heartbeat, pcReached: msg.pc });
        }
        break;
      }
      case "passenger_state": {
        const row = item(msg);
        const key = this.api.itemKey(row.bundle, row.typeIndex);
        const command = this.passengerCommands.get(key);
        const passenger = msg.passenger;
        const expected = command?.passenger;
        const matches = expected === null ? passenger === null
          : expected && passenger && expected.bundle === passenger.bundle
            && expected.typeId === passenger.typeId && expected.typeIndex === passenger.typeIndex;
        if (command && command.generation === msg.generation && matches && !command.reported) {
          command.reported = true;
          this.log(`passenger ${key}: generation ${msg.generation} reported ${msg.passenger === null ? "empty" : "occupied"}`);
        }
        break;
      }
      case "device":
        r.reportDeviceSense(item(msg), {
          position: Number(msg.position),
          positionStamp: Number(msg.position_stamp ?? 0),
        });
        break;
      case "interactable": {
        const sense = { used: Boolean(msg.used), usedStamp: Number(msg.used_stamp ?? 0) };
        r.reportInteractableSense(item(msg), sense);
        this.consoles?.interactable(item(msg), sense);
        break;
      }
      case "capturable":
        r.reportCapturableSense(item(msg), msg.sense ?? {});
        break;
      case "faction":
        r.reportFactionSense(item(msg), Number(msg.faction));
        break;
      case "safe_zone":
        r.reportSafeZone(item(msg), Number(msg.inside));
        break;
      case "interaction": {
        const names = new Set((msg.names ?? []).map((n) => Number(n) >>> 0));
        this.interaction(names, this.who.who(msg.key));
        const report = () => r.reportInteraction((n) => names.has(n >>> 0));
        if (this.consoles) this.consoles.interaction(report);
        else report();
        break;
      }
      case "loot": {
        const materials = new Set((msg.materials ?? []).map((n) => Number(n) >>> 0));
        r.reportLootGathered((n) => materials.has(n >>> 0));
        break;
      }
      case "hard_wipe":
        this.actorCommands.clear();
        for (const command of this.passengerCommands.values()) command.reported = true;
        this.squadReports.clear();
        this.assistReports.clear();
        this.squadDown.clear();
        this.squadUp.clear();
        this.memberDown.clear();
        this.members.clear();
        this.gone.clear();
        this.goneMembers.clear();
        this.lastCounts.clear();
        this.squadPlaced.clear();
        this.stateOnly.clear();
        this.squadStates.clear();
        this.zeros.clear();
        this.reportFlow.on = false;
        this.entered.clear();
        this.areas.clear(); // everyone respawns behind; an area counts again when the host next reports it
        this.passed.clear();
        this.namedMembers?.wiped();
        this.earlyTriggers?.wiped();
        this.consoles?.forget();
        this.who.wiped();
        for (const key of this.bodyReports) this.forgetBody(key);
        this.rowReports?.members.clear(); // a member that fell before the wipe is not down for good
        this.gateGlow?.clear();
        r.resetCurrentPhase();
        this.kills?.reset();
        this.arena?.reset();
        break;
      case "sandbox":
        // D1_SANDBOX: the host only sends it with the knob on; runSandbox checks every word and never throws.
        runSandbox(this, Array.isArray(msg.args) ? msg.args : []);
        break;
      case "snapshot":
        this.out.push({ snapshot: r.debugSnapshot(), type: "snapshot" });
        break;
      default:
        this.out.push({ text: `unknown message type ${msg.type}`, type: "error" });
        return this.flush(false);
    }
    this.collect();
    return this.flush();
  }

  // What the client last said of a named member's body (health, second health, bound) says nothing of the next one: it goes
  // at a hard wipe and when the member is placed again, until the client reports the new body.
  forgetBody(key) {
    const record = this.runtime?.world.at(key);
    if (record) {
      delete record.actorHealth;
      delete record.actorBound;
    }
    this.rowReports?.shields.delete(key);
  }

  // A squad placed again, or a named member with a new incarnation.
  newBodies(change) {
    if (change.kind !== "squad" && change.kind !== "actor") return;
    const now = change.kind === "squad" ? change.state?.placedAt : change.state?.incarnation;
    if (now === undefined || now === null) return;
    const key = this.api.itemKey(change.item.bundle, change.item.typeIndex);
    const last = this.placedBodies.get(key);
    this.placedBodies.set(key, now);
    if (last === undefined || last === now) return;
    if (change.kind === "actor") return this.forgetBody(key);
    this.squadMembers ??= this.namedMembers ?? new NamedMembers(this.bundles, this.types);
    for (const index of this.squadMembers.squads.get(`${change.item.bundle >>> 0}:${change.item.typeIndex}`)?.members ?? []) {
      this.forgetBody(this.api.itemKey(change.item.bundle, index));
    }
  }

  // One public event (PROTOCOL.md "Public events"): its bundle's threads
  // start or stop running, the rest of the active set unchanged. An event
  // runs from its own bundle's scripts, so this is the bundle's switch; the
  // rows the event left are kept (no 56578 evidence says they reset).
  publicEvent(msg) {
    const bundle = Number(msg.bundle) >>> 0;
    const start = msg.type === "event_start";
    const reply = { bundle, event_id: msg.event_id, type: "event" };
    if (!this.bundles.some((t) => t.bundle === bundle)) {
      this.out.push({ ...reply, reason: "the activity loads no such bundle", state: "refused" });
      return;
    }
    const active = new Set(this.activeBundles ?? this.bundles.map((t) => t.bundle));
    if (start) active.add(bundle);
    else {
      active.delete(bundle);
      // a stop the host asks for beats the lab assist's own activation of the bundle
      if (this.assist?.extraBundles.delete(bundle)) {
        this.log(`assist (lab, synthetic): bundle ${bundle.toString(16)} stopped by the host; no longer kept active`);
      }
    }
    this.activeBundles = active;
    this.runtime.setActiveBundles(active);
    this.restartInactive();
    this.out.push({ ...reply, state: start ? "started" : "stopped" });
  }

  spawned(key) {
    if (this.players) {
      for (const p of this.players) {
        if (key === undefined || p.characterKey === key) {
          p.ready = true;
        }
      }
    } else if (this.soloKey === undefined) {
      this.soloKey = key ?? "0";
    }
    this.runtime.reportPlayerSpawned();
    this.lives(key);
  }

  // Who spawns is not dead any more. The host sends a respawn as `player_spawned` too, never as `player_respawned`;
  // without this a player's first death counts for the rest of the run, and a second one is never seen. It changes when
  // `all_dead` is said, so it is kept to the activities it was seen in (rowsOn).
  lives(key) {
    this.who.lives(key);
    if (!this.rowReports) return;
    for (const k of key === undefined ? this.playerList().map((p) => p.characterKey) : [key]) {
      this.runtime.reportPlayerRespawned(k);
    }
  }

  // A skip request ends the cinematic once every player present asked (one
  // player: at once). The host may decide otherwise and send
  // cinematic_finished itself.
  skipped(msg) {
    const at = item(msg);
    const k = `${at.bundle}:${at.typeIndex}`;
    const keys = this.skips.get(k) ?? new Set();
    keys.add(String(msg.key ?? "0"));
    this.skips.set(k, keys);
    const players = this.playerList();
    if (players.length === 0 || players.every((p) => keys.has(p.characterKey))) {
      this.skips.delete(k);
      this.runtime.reportCinematicFinished(at);
    }
  }

  // Somebody used an object: by its name, or, where it has none, the one that is open to him (its row's name joins `names`).
  interaction(names, player) {
    const rows = this.bundles.flatMap((t) =>
      t.rows
        .filter((r) => r.typeId === this.types.Object && (names.has(r.importIdent >>> 0) || names.has(r.nameHash >>> 0)))
        .map((r) => this.api.itemKey(t.bundle, r.typeIndex))
    );
    if (names.size === 0) {
      if (!this.rowReports) return; // whose object it was is only known where the scripts open them to single players
      const used = this.who.usedBy(player);
      const row = used && this.runtime.nameHashOf({ bundle: used.item.bundle, typeId: used.item.typeId, typeIndex: used.item.typeIndex });
      if (row === undefined) {
        this.log(`an interaction names no object, and none is open to ${player}: not passed on`);
        return;
      }
      names.add(row >>> 0);
      rows.push(used.key);
    }
    for (const key of rows) this.who.used(key, player);
  }

  incident(msg) {
    const found = this.incidents.resolve(msg, this.api.fnv1);
    if (!found) {
      this.out.push({ text: `incident ${JSON.stringify(msg)} not in the catalogue`, type: "error" });
      return;
    }
    switch (found.name) {
      case "player_spawned":
        this.spawned(msg.key === undefined ? undefined : String(msg.key));
        return;
      case "player_resurrected":
      case "self_resurrection":
        // without a name, with one player it can only be that one
        if (msg.key !== undefined || this.playerList().length === 1) this.lives(msg.key === undefined ? undefined : String(msg.key));
        break;
      case "cinematic_finished":
        if (msg.bundle !== undefined) {
          this.runtime.reportCinematicFinished(item(msg));
          return;
        }
        break;
      case "cinematic_skip":
        if (msg.bundle !== undefined) {
          this.skipped(msg);
          return;
        }
        break;
      default:
        break;
    }
    this.who.incident(found.hash >>> 0, msg.key);
    this.arena?.incident(found.name);
    if (found.name === "kill") this.kills?.onKillIncident(this.now / this.tickHz);
    this.runtime.reportClientIncident(found.hash >>> 0);
  }

  flush(withMarker = false) {
    const out = this.out;
    this.out = [];
    if (withMarker) {
      out.push({ type: "done" });
    }
    return out;
  }

  // Native names the scripts called that nothing answered, with counts;
  // and the 56578 stubs they called.
  missingNatives() {
    return [...this.missing].map(([method, e]) => ({
      calls: e.calls,
      method,
      on: [...e.on].slice(0, 5),
    }));
  }

  // LAB ONLY: the conditions the assist released (empty when it is off).
  assistList() {
    return this.assist ? this.assist.assists.map((a) => ({ ...a })) : [];
  }

  rowGapCalls() {
    return [...this.rowGaps].map(([method, calls]) => ({ calls, method }));
  }

  stubCalls() {
    return [...this.stubHits].map(([method, calls]) => ({ calls, method }));
  }
}

// Reads a content export file (the private ActivityBundleTag[] JSON, or
// tools/export-bundles.mjs's per-world document).
export function readBundlesFile(path) {
  return JSON.parse(readFileSync(path, "utf8"));
}

// The export for an activity under D1_BUNDLES_DIR (`<dir>/<world>.json`, the
// world being the activity's own name), when one is there.
export function bundlesPathFor(activity, env = process.env) {
  const dir = env.D1_BUNDLES_DIR;
  if (!dir || !activity) return undefined;
  const path = join(dir, `${activity}.json`);
  return existsSync(path) ? path : undefined;
}
