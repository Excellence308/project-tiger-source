// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { describe, expect, it } from "vitest";
import { HOME_TARGETS, parseHostMessage } from "./messages";

const update = {
  phase: "updating",
  step: "download",
  done: 50,
  total: 100,
  progressPct: 50,
  target: "0.1.10",
  failure: "",
  title: "Updating to 0.1.10...",
  detail: "Downloading the update...",
};

describe("parseHostMessage", () => {
  it("accepts the typed update and init messages", () => {
    expect(parseHostMessage({ type: "state/update", payload: update })).toEqual({ type: "state/update", payload: update });
    const init = { version: "0.1.9", releaseLabel: "Tester release 0.1.9", testerMode: true, serversMode: "hosted", serversPage: true };
    expect(parseHostMessage({ type: "init", payload: init })).toEqual({ type: "init", payload: init });
  });

  it("rejects malformed, unknown, and non-finite messages", () => {
    expect(parseHostMessage(null)).toBeNull();
    expect(parseHostMessage({ type: "state/home", payload: {} })).toBeNull();
    expect(parseHostMessage({ type: "state/update", payload: { ...update, phase: "idle" } })).toBeNull();
    expect(parseHostMessage({ type: "state/update", payload: { ...update, done: Number.NaN } })).toBeNull();
    expect(parseHostMessage({ type: "init", payload: { serversMode: "hosted" } })).toBeNull();
  });
});

describe("home messages", () => {
  it("accepts info and friends answers, keeps the error-only form, and rejects bad shapes", () => {
    const info = { rotation: "", players: "", status: "", news: "x", teleport: true, teleportKey: "F1", language: 5, setup: "Setup", setupState: "", setupNext: "", setupHint: "", playMode: "" };
    expect(parseHostMessage({ type: "state/info", payload: info })).toEqual({ type: "state/info", payload: info });
    expect(parseHostMessage({ type: "state/info", payload: { ...info, teleport: "yes" } })).toBeNull();
    expect(parseHostMessage({ type: "state/info", payload: { ...info, language: "it" } })).toBeNull();
    expect(parseHostMessage({ type: "state/info", payload: { ...info, setupNext: 1 } })).toBeNull();
    expect(parseHostMessage({ type: "state/info", payload: { ...info, languages: [1, 17] } })).toEqual({ type: "state/info", payload: { ...info, languages: [1, 17] } });
    expect(parseHostMessage({ type: "state/info", payload: { ...info, languages: [] } })).not.toBeNull();
    expect(parseHostMessage({ type: "state/info", payload: { ...info, languages: [1, 99] } })).toBeNull();
    expect(parseHostMessage({ type: "state/info", payload: { ...info, languages: "en" } })).toBeNull();
    const ok = { friends: [{ name: "Ada", online: true }], incoming: ["Bob"], outgoing: [], error: "" };
    expect(parseHostMessage({ type: "state/friends", payload: ok })).toEqual({ type: "state/friends", payload: ok });
    expect(parseHostMessage({ type: "state/friends", payload: { error: "No." } })).toEqual({ type: "state/friends", payload: { error: "No." } });
    expect(parseHostMessage({ type: "state/friends", payload: { ...ok, friends: [{ name: 1 }] } })).toBeNull();
  });
});

describe("state/display", () => {
  it("accepts the settings with and without unsupported choices and rejects bad shapes", () => {
    const d = { width: 1920, height: 1080, fullscreen: "", fps: -1, guard: 0, floorFps: 0, showFps: false, fps60: false, saved: false, error: "" };
    expect(parseHostMessage({ type: "state/display", payload: d })).toEqual({ type: "state/display", payload: d });
    expect(parseHostMessage({ type: "state/display", payload: { ...d, unsupported: ["size", "fps60"] } })).not.toBeNull();
    for (const bad of [{ unsupported: ["sound"] }, { width: "1920" }, { fps: 59.5 }, { fullscreen: "window" }, { saved: 1 }, { error: null }]) {
      expect(parseHostMessage({ type: "state/display", payload: { ...d, ...bad } })).toBeNull();
    }
  });
});

describe("state/controls", () => {
  it("accepts the settings and rejects bad shapes", () => {
    const c = { pcLayout: true, kbmPrompts: false, invertY: false, lookSens: "", adsSens: "0.6", saved: false, error: "" };
    expect(parseHostMessage({ type: "state/controls", payload: c })).toEqual({ type: "state/controls", payload: c });
    for (const bad of [{ pcLayout: "1" }, { lookSens: 1 }, { saved: undefined }, { error: 5 }]) {
      expect(parseHostMessage({ type: "state/controls", payload: { ...c, ...bad } })).toBeNull();
    }
  });
});

describe("state/keys", () => {
  it("takes a key per action that has a name, and nothing else", () => {
    const jump = { id: "jump", label: "Jump", key: "q", defaultKey: "space", shortcut: false };
    const k = { actions: [jump], names: { space: "Space", q: "Q" }, pcLayout: true, native: false, saved: false, error: "" };
    expect(parseHostMessage({ type: "state/keys", payload: k })).toEqual({ type: "state/keys", payload: k });
    for (const bad of [{ actions: [] }, { actions: [{ ...jump, key: "f8" }] }, { actions: [{ ...jump, label: 1 }] }, { actions: ["jump"] }, { names: null }, { names: { space: 1, q: "Q" } }, { native: "no" }, { error: null }]) {
      expect(parseHostMessage({ type: "state/keys", payload: { ...k, ...bad } })).toBeNull();
    }
  });
});

describe("state/game", () => {
  it("accepts the settings and rejects bad shapes", () => {
    const g = { discord: true, direct: true, native: false, towerNpcs: true, noIdleKick: false, ascendToLight: false, startItems: false, saved: false, error: "" };
    expect(parseHostMessage({ type: "state/game", payload: g })).toEqual({ type: "state/game", payload: g });
    expect(parseHostMessage({ type: "state/game", payload: { ...g, unsupported: ["native"] } })).not.toBeNull();
    for (const bad of [{ discord: "1" }, { direct: undefined }, { unsupported: ["discord"] }, { startItems: undefined }, { noIdleKick: undefined }, { ascendToLight: undefined }, { error: 5 }]) {
      expect(parseHostMessage({ type: "state/game", payload: { ...g, ...bad } })).toBeNull();
    }
  });
});

describe("state/servers", () => {
  it("accepts the page's state and rejects bad shapes", () => {
    const s = { servers: "hosted", thisPcWhy: "", guardian: "Ada", renameWhy: "", resetWhy: "", notice: "", error: "" };
    expect(parseHostMessage({ type: "state/servers", payload: s })).toEqual({ type: "state/servers", payload: s });
    for (const bad of [{ servers: "test" }, { guardian: null }, { error: 1 }, { thisPcWhy: undefined }]) {
      expect(parseHostMessage({ type: "state/servers", payload: { ...s, ...bad } })).toBeNull();
    }
  });
});

describe("home/open targets", () => {
  it("are exactly the six the hosts accept", () => {
    expect([...HOME_TARGETS]).toEqual(["settings", "setup", "report-send", "report-save", "activities", "known-issues"]);
  });
});
