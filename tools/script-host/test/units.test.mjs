// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The pieces that need no runtime: the lifetime mapping, the incident
// catalogue, the unanswered-native log parser.

import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { IncidentTable, KNOWN_56578 } from "../src/incidents.mjs";
import { missingNativeOf } from "../src/natives56578.mjs";
import { scriptsDirFromEnv } from "../src/scripts.mjs";
import {
  LIFETIME_WIRE_PHASE,
  lifetimeWirePhase,
  RUNTIME_LIFETIME_ACTIVE,
  RUNTIME_LIFETIME_CINEMATIC_HOLD,
  types56578,
} from "../src/types56578.mjs";
import { ActivitySession } from "../src/session.mjs";
import { SYNTHETIC_TSV } from "./synthetic.mjs";

describe("lifetime wire phase", () => {
  it("maps the runtime's states to 56578's decoded values (#304)", () => {
    assert.equal(lifetimeWirePhase(0), 1);
    assert.equal(lifetimeWirePhase(2), 3);
    assert.equal(lifetimeWirePhase(3), 4);
    assert.equal(lifetimeWirePhase(5), 6);
    assert.equal(lifetimeWirePhase(6), 8);
  });
  it("says null for a state with no evidence", () => {
    assert.equal(lifetimeWirePhase(4), null);
    assert.equal(lifetimeWirePhase(7), null);
    assert.ok(Object.isFrozen(LIFETIME_WIRE_PHASE));
  });
  it("adds 56578's type 39 to 01.29's table without changing the rest", () => {
    const t = types56578({ Lifetime: 16, Squad: 1 });
    assert.deepEqual(t, { Lifetime: 16, NewUserExperience: 39, Squad: 1 });
  });
});

describe("incident catalogue", () => {
  it("knows the four ids resolved from the 56578 registry without a file", () => {
    const t = new IncidentTable();
    assert.equal(t.idOf("activity_complete"), 965);
    assert.equal(t.resolve({ id: 891 }).name, "cinematic_finished");
    assert.equal(t.resolve({ name_hash: "0x7352dafe" }).id, 1726);
    assert.equal(Object.keys(KNOWN_56578).length, 4);
  });
  it("parses Codex's TSV layout (#306) both ways", () => {
    const t = IncidentTable.parse(SYNTHETIC_TSV);
    assert.equal(t.resolve({ id: 1200 }).hash, 0xd4a3f1b2);
    assert.equal(t.resolve({ name: "test_pickup" }).id, 1200);
    assert.equal(t.resolve({ name_hash: 0x12345678 }).id, 7);
    assert.equal(t.resolve({ id: 7 }).name, undefined, "uncracked names stay unnamed");
    assert.equal(t.resolve({ id: 5 }), undefined);
  });
  it("hashes a name it has no row for, when given fnv1", () => {
    const t = new IncidentTable();
    const got = t.resolve({ name: "x" }, () => 0xabc);
    assert.deepEqual(got, { hash: 0xabc, id: undefined, name: "x" });
  });
  it("refuses a file that is not a catalogue", () => {
    assert.throws(() => IncidentTable.parse("a\tb\n1\t2\n"), /not an incident catalogue/);
  });
});

describe("unanswered natives in the runtime log", () => {
  it("reads BullShcript's unbound and unknown notes", () => {
    assert.deepEqual(missingNativeOf("lua phase.sq_x:frob(1, 2) (unbound)"), {
      method: "frob",
      on: "phase.sq_x",
      why: "unbound",
    });
    assert.equal(missingNativeOf("lua a.b:is_x() (unknown, false)").method, "is_x");
    assert.equal(missingNativeOf("lua lifetime_timer:get_y() (unbound, 0)").method, "get_y");
    assert.equal(missingNativeOf("lua thread main start"), undefined);
  });
});

describe("script folder per activity", () => {
  const env = { D1_SCRIPTS_DIR: "base", D1_SCRIPTS_DIR_FOR: " act_a = other/a ;act_b=;bad" };
  it("names another folder for one activity (D1_SCRIPTS_DIR_FOR)", () => {
    assert.equal(scriptsDirFromEnv(env, "act_a"), "other/a");
  });
  it("keeps D1_SCRIPTS_DIR for the others, an empty entry and no activity", () => {
    assert.equal(scriptsDirFromEnv(env, "act_c"), "base");
    assert.equal(scriptsDirFromEnv(env, "act_b"), "base");
    assert.equal(scriptsDirFromEnv(env), "base");
    assert.equal(scriptsDirFromEnv({}, "act_a"), undefined);
  });
});

describe("cinematic-hold VM/host lockstep", () => {
  function makeStubSession(endKind) {
    const lifetimeItem = { bundle: 0x4786c0e0, typeId: 16, typeIndex: 3 };
    const cine0 = { bundle: 0x2fe7dbe6, typeId: 6, typeIndex: 0 };
    const cine1 = { bundle: 0x2fe7dbe6, typeId: 6, typeIndex: 1 };
    const vmLifetime = { joinFlag: true, state: 0 };
    const s = Object.create(ActivitySession.prototype);
    s.api = {
      fnv1: (str) => str.length,
      itemKey: (b, idx) => `${b}:${idx}`,
      sliceRegionHash: (str) => str.length,
    };
    s.activity = {
      phases: [
        { name: "phase0", slice: "s0" },
        { name: "phase1", slice: "s1" },
        { name: "phase2", slice: "s2" },
      ],
    };
    s.phaseRowOf = new Map();
    s.endKind = endKind;
    s.changes = [];
    s.out = [];
    s.playingCinematics = new Set();
    s.lifetime = undefined;
    s.lifetimeItem = undefined;
    s.lifetimeState = undefined;
    s.phaseStartedInStep = false;
    s.cinematicStartedInStep = false;
    s.endedSent = false;
    s.hardWipeArmed = false;
    s.allDead = false;
    s.runtime = {
      activityEnded: false,
      allPlayersDead: false,
      hardWipeArmed: false,
      itemState: { lifetime: () => vmLifetime },
      objects: [],
      phaseIndex: 0,
      world: { at: () => ({ lifetime: vmLifetime }) },
      writer: {
        // Mimics BullShcript's dedup: only emits a lifetime change when vmLifetime.state changes.
        lifetimeState: (item, next) => {
          if (vmLifetime.state !== next) {
            vmLifetime.state = next;
            s.changes.push({ item, kind: "lifetime", state: { ...vmLifetime } });
          }
        },
      },
    };
    return { cine0, cine1, lifetimeItem, s, vmLifetime };
  }

  it("releases cinematic hold in lockstep with the VM on a gameplay phase and re-holds on a later cinematic", () => {
    const { cine0, cine1, lifetimeItem, s, vmLifetime } = makeStubSession("gameplay");

    // Phase 0 plays cine0 and enters cinematic hold (3 -> wire 4).
    s.runtime.phaseIndex = 0;
    s.phaseStarted("phase0");
    s.runtime.writer.lifetimeState(lifetimeItem, RUNTIME_LIFETIME_CINEMATIC_HOLD);
    s.changes.push({ item: cine0, kind: "cinematic", state: { playing: { startedAt: 10 } } });
    s.collect();
    const out0 = s.flush();
    assert.equal(vmLifetime.state, RUNTIME_LIFETIME_CINEMATIC_HOLD);
    assert.equal(s.lifetime, RUNTIME_LIFETIME_CINEMATIC_HOLD);
    assert.equal(out0[0].changes.find((c) => c.kind === "lifetime").wire.phase, 4);

    // cine0 finishes and Phase 1 begins with no cinematic playing -> VM + wire exit hold 3 -> 2 (wire 3).
    s.changes.push({ item: cine0, kind: "cinematic", state: {} });
    s.runtime.phaseIndex = 1;
    s.phaseStarted("phase1");
    s.collect();
    const out1 = s.flush();
    assert.equal(vmLifetime.state, RUNTIME_LIFETIME_ACTIVE, "VM lifetime exited cinematic hold");
    assert.equal(s.lifetime, RUNTIME_LIFETIME_ACTIVE);
    const lt1 = out1[0].changes.find((c) => c.kind === "lifetime");
    assert.ok(lt1, "wire emitted lifetime 4 -> 3 row");
    assert.equal(lt1.state.state, RUNTIME_LIFETIME_ACTIVE);
    assert.equal(lt1.wire.phase, 3);

    // Phase 2 starts a later cinematic (cine1) -> VM sees 2 !== 3 and re-enters hold (wire 4).
    s.runtime.phaseIndex = 2;
    s.phaseStarted("phase2");
    s.runtime.writer.lifetimeState(lifetimeItem, RUNTIME_LIFETIME_CINEMATIC_HOLD);
    s.changes.push({ item: cine1, kind: "cinematic", state: { playing: { startedAt: 99 } } });
    s.collect();
    const out2 = s.flush();
    assert.equal(vmLifetime.state, RUNTIME_LIFETIME_CINEMATIC_HOLD, "VM re-entered hold for later cinematic");
    assert.equal(s.lifetime, RUNTIME_LIFETIME_CINEMATIC_HOLD);
    const lt2 = out2[0].changes.find((c) => c.kind === "lifetime");
    assert.ok(lt2, "wire re-emitted lifetime 3 -> 4 for the later phase cinematic");
    assert.equal(lt2.wire.phase, 4);
  });

  it("keeps cinematic hold across phases for cinematic-only activities", () => {
    const { cine0, lifetimeItem, s, vmLifetime } = makeStubSession("cinematic");
    s.runtime.writer.lifetimeState(lifetimeItem, RUNTIME_LIFETIME_CINEMATIC_HOLD);
    s.changes.push({ item: cine0, kind: "cinematic", state: { playing: { startedAt: 10 } } });
    s.collect();
    s.flush();

    s.changes.push({ item: cine0, kind: "cinematic", state: {} });
    s.runtime.phaseIndex = 1;
    s.phaseStarted("phase1");
    s.collect();
    const out = s.flush();
    assert.equal(vmLifetime.state, RUNTIME_LIFETIME_CINEMATIC_HOLD);
    assert.equal(
      out.filter((m) => m.type === "rows").flatMap((m) => m.changes).filter((c) => c.kind === "lifetime").length,
      0,
      "cinematic-only activity stays in hold"
    );
  });
});
