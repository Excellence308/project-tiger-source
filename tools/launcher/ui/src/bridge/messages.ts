// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later

export type UpdatePhase = "checking" | "updating" | "failed" | "restarting" | "done";
export type UpdateStep = "download" | "verify" | "unpack" | "install" | "restart";

export interface InitState {
  version: string;
  releaseLabel: string;
  testerMode: boolean;
  serversMode: "hosted" | "local";
  serversPage: boolean;  // this install can choose its servers: Settings has the Servers page
}

export interface UpdateState {
  phase: UpdatePhase;
  step: UpdateStep;
  done: number;
  total: number;
  progressPct: number;
  target: string;
  failure: string;
  title: string;
  detail: string;
}

// The home's info panels: an empty string means "not available" (the host has no endpoint for it yet).
export interface InfoState {
  rotation: string;
  players: string;
  status: string;
  news: string;
  teleport: boolean;  // D1_TELEPORT in the launcher settings (Test tools)
  setup: string;          // the Setup button's text; "" outside a tester release (no Setup, Send report or Save report buttons)
  setupState: string;     // the Setup pill ("Setup needed", "Ready: our servers"...)
  setupNext: string;      // the Setup step Play runs first; "" when Play starts the game
  setupHint: string;
  activitiesWhy: string;  // why Missions & strikes is off; "" when it is on
  language: number;   // the game language (PS4 system language id) the launcher writes to the emulator for each session; 1 = English
  languages?: number[]; // the language ids this copy of the game has data for; absent when the host cannot tell (every shipped language is offered)
}

// The languages Destiny 1 shipped, by PS4 system language id, each named in its own language.
export const LANGUAGES: { id: number; name: string }[] = [
  { id: 1, name: "English" },
  { id: 2, name: "Français" },
  { id: 3, name: "Español" },
  { id: 4, name: "Deutsch" },
  { id: 5, name: "Italiano" },
  { id: 0, name: "日本語" },
  { id: 17, name: "Português (Brasil)" },
];

// The Display settings, as launcher.env (linux.env, mac.env) has them. The page sends the whole group back in settings/save-display.
export interface DisplaySettings {
  width: number;        // the render size
  height: number;
  fullscreen: "" | "off" | "borderless" | "exclusive";  // "" keeps the emulator's own setting
  fps: number;          // -2 the monitor's rate, -1 the default, 0 uncapped, else 10 to 1000
  guard: number;        // keep game speed: 0 off, 1 quick guard, 2 keep game speed
  floorFps: number;     // the lowest frame rate with a guard: 0 the default (30), else 10 to 60
  showFps: boolean;
  fps60: boolean;       // the 60 Hz game clock (experimental)
}
// What this system's start script does not apply yet: the page leaves those choices out.
export const DISPLAY_UNSUPPORTED = ["size", "fps60"] as const;
export type DisplayUnsupported = (typeof DISPLAY_UNSUPPORTED)[number];
export interface DisplayState extends DisplaySettings {
  unsupported?: DisplayUnsupported[];  // absent: every choice is applied
  saved: boolean;       // this message answers a save that worked
  error: string;        // why a save did not work; "" otherwise
}

// The Controls settings. The page sends the whole group back in settings/save-controls.
export interface ControlsSettings {
  pcLayout: boolean;    // keys, mouse look and the mouse in menus
  kbmPrompts: boolean;  // keyboard keys in the game's prompts (experimental; only with the PC layout)
  invertY: boolean;
  lookSens: string;     // a plain number above 0 and up to 100 ("0.6"); "" is the default
  adsSens: string;
}
export interface ControlsState extends ControlsSettings {
  saved: boolean;
  error: string;
}
// The Game settings. The page sends the whole group back in settings/save-game.
export interface GameSettings {
  discord: boolean;     // show what I'm playing in Discord
  native: boolean;      // run without the emulator (experimental)
  towerNpcs: boolean;   // the characters of all three Tower areas on This PC
  startItems: boolean;  // the item manager starts with a Test server Play on This PC
}
// What this install or system does not have: the page leaves those switches out (native without its files; on macOS also towerNpcs).
export const GAME_UNSUPPORTED = ["native", "towerNpcs"] as const;
export type GameUnsupported = (typeof GAME_UNSUPPORTED)[number];
export interface GameState extends GameSettings {
  unsupported?: GameUnsupported[];  // absent: everything is there
  saved: boolean;
  error: string;
}
// The Servers page. Its actions apply at once; each is answered with this. It never carries the tester key, masked or not: only whether one is saved.
export interface ServersState {
  servers: "hosted" | "local";  // what Setup prepares and the older screens use; each Play on the home chooses its own
  thisPcWhy: string;    // why This PC cannot be chosen; "" when it can
  keySaved: boolean;    // a tester key is saved on this computer
  guardian: string;     // the Guardian's name on our servers; "" until there is one
  renameWhy: string;    // why the name cannot be changed now; "" when it can
  notice: string;       // what just worked
  error: string;        // what just did not
}
export const guardianNameOk = (name: string): boolean => /^[A-Za-z0-9_-]{3,16}$/.test(name);
export function sensitivityOk(text: string): boolean {
  return text === "" || (text.length <= 12 && /^(\d+\.?\d*|\.\d+)$/.test(text) && Number(text) > 0 && Number(text) <= 100);
}

export interface Friend { name: string; online: boolean }
// The server's friends answer; on a failure only `error` is set and the UI keeps the lists it has.
export interface FriendsUpdate {
  friends?: Friend[];
  incoming?: string[];
  outgoing?: string[];
  error: string;
}

export type PlayMode = "ours" | "this-pc" | "test" | "test-this-pc";
export type TestSession = "orbit" | "mission1" | "tower";
export type FriendsOp = "refresh" | "request" | "accept" | "decline" | "remove";
// The screens the old home's buttons opened. "activities" (Missions & strikes) is for the Test server only.
export const HOME_TARGETS = ["settings", "setup", "report-send", "report-save", "activities", "known-issues"] as const;
export type HomeTarget = (typeof HOME_TARGETS)[number];

export type HostMessage =
  | { type: "init"; payload: InitState }
  | { type: "state/update"; payload: UpdateState }
  | { type: "state/info"; payload: InfoState }
  | { type: "state/display"; payload: DisplayState }
  | { type: "state/controls"; payload: ControlsState }
  | { type: "state/game"; payload: GameState }
  | { type: "state/servers"; payload: ServersState }
  | { type: "state/friends"; payload: FriendsUpdate };

export type ClientAction =
  | { type: "ui/ready" }
  | { type: "update/retry" }
  | { type: "home/play"; payload: { mode: PlayMode; session?: TestSession | "test-together"; activity?: number } }
  | { type: "home/open"; payload: { target: HomeTarget } }
  | { type: "settings/set-language"; payload: { id: number } }
  | { type: "settings/get-display" }
  | { type: "settings/save-display"; payload: DisplaySettings }
  | { type: "settings/get-controls" }
  | { type: "settings/save-controls"; payload: ControlsSettings }
  | { type: "settings/get-game" }
  | { type: "settings/save-game"; payload: GameSettings }
  | { type: "settings/get-servers" }
  | { type: "settings/save-key"; payload: { key: string } }  // one way: the host checks and keeps it, and never sends it back
  | { type: "settings/set-servers"; payload: { servers: "hosted" | "local" } }
  | { type: "settings/rename-guardian"; payload: { name: string } }
  | { type: "settings/start-over"; payload: { confirmed: true } }  // only after the page's own "are you sure"
  | { type: "tools/teleport"; payload: { enabled: boolean } }
  | { type: "tools/open-items" }
  | { type: "friends/action"; payload: { op: FriendsOp; name?: string } }
  | { type: "window/close" }
  | { type: "open/external"; payload: { target: "discord" | "logs-folder" | "data-folder" } };

const phases = new Set<UpdatePhase>(["checking", "updating", "failed", "restarting", "done"]);
const steps = new Set<UpdateStep>(["download", "verify", "unpack", "install", "restart"]);
const stringFields = ["version", "releaseLabel"] as const;
const updateStrings = ["target", "failure", "title", "detail"] as const;
const infoStrings = ["rotation", "players", "status", "news", "setup", "setupState", "setupNext", "setupHint", "activitiesWhy"] as const;
const updateNumbers = ["done", "total", "progressPct"] as const;

function record(value: unknown): Record<string, unknown> | null {
  return typeof value === "object" && value !== null && !Array.isArray(value)
    ? value as Record<string, unknown>
    : null;
}

function validStrings(value: Record<string, unknown>, fields: readonly string[]): boolean {
  return fields.every((field) => typeof value[field] === "string");
}

export function parseHostMessage(value: unknown): HostMessage | null {
  const message = record(value);
  const payload = record(message?.payload);
  if (!message || !payload || typeof message.type !== "string") return null;
  if (message.type === "init") {
    return validStrings(payload, stringFields) &&
      typeof payload.testerMode === "boolean" && typeof payload.serversPage === "boolean" &&
      (payload.serversMode === "hosted" || payload.serversMode === "local")
      ? { type: "init", payload: payload as unknown as InitState }
      : null;
  }
  if (message.type === "state/update") {
    return phases.has(payload.phase as UpdatePhase) &&
      steps.has(payload.step as UpdateStep) &&
      validStrings(payload, updateStrings) &&
      updateNumbers.every((field) => typeof payload[field] === "number" && Number.isFinite(payload[field]))
      ? { type: "state/update", payload: payload as unknown as UpdateState }
      : null;
  }
  if (message.type === "state/info") {
    const languagesOk = payload.languages === undefined || (Array.isArray(payload.languages) && payload.languages.every((id) => LANGUAGES.some((l) => l.id === id)));
    return validStrings(payload, infoStrings) && typeof payload.teleport === "boolean" && typeof payload.language === "number" && languagesOk ? { type: "state/info", payload: payload as unknown as InfoState } : null;
  }
  if (message.type === "state/display") {
    const whole = (["width", "height", "fps", "guard", "floorFps"] as const).every((field) => Number.isInteger(payload[field]));
    const flags = (["showFps", "fps60", "saved"] as const).every((field) => typeof payload[field] === "boolean");
    const known = payload.unsupported === undefined ||
      (Array.isArray(payload.unsupported) && payload.unsupported.every((u) => (DISPLAY_UNSUPPORTED as readonly unknown[]).includes(u)));
    return whole && flags && known && typeof payload.error === "string" && ["", "off", "borderless", "exclusive"].includes(payload.fullscreen as string)
      ? { type: "state/display", payload: payload as unknown as DisplayState }
      : null;
  }
  if (message.type === "state/controls") {
    const flags = (["pcLayout", "kbmPrompts", "invertY", "saved"] as const).every((field) => typeof payload[field] === "boolean");
    return flags && validStrings(payload, ["lookSens", "adsSens", "error"]) ? { type: "state/controls", payload: payload as unknown as ControlsState } : null;
  }
  if (message.type === "state/game") {
    const flags = (["discord", "native", "towerNpcs", "startItems", "saved"] as const).every((field) => typeof payload[field] === "boolean");
    const known = payload.unsupported === undefined ||
      (Array.isArray(payload.unsupported) && payload.unsupported.every((u) => (GAME_UNSUPPORTED as readonly unknown[]).includes(u)));
    return flags && known && typeof payload.error === "string" ? { type: "state/game", payload: payload as unknown as GameState } : null;
  }
  if (message.type === "state/servers") {
    return (payload.servers === "hosted" || payload.servers === "local") && typeof payload.keySaved === "boolean" && validStrings(payload, ["thisPcWhy", "guardian", "renameWhy", "notice", "error"])
      ? { type: "state/servers", payload: payload as unknown as ServersState }
      : null;
  }
  if (message.type === "state/friends") {
    if (typeof payload.error !== "string") return null;
    const friends = Array.isArray(payload.friends) ? payload.friends : null;
    const lists = [payload.incoming, payload.outgoing];
    if (friends === null) return { type: "state/friends", payload: { error: payload.error } };
    const ok = friends.every((f) => { const r = record(f); return r && typeof r.name === "string" && typeof r.online === "boolean"; }) &&
      lists.every((l) => Array.isArray(l) && l.every((n) => typeof n === "string"));
    return ok ? { type: "state/friends", payload: payload as unknown as FriendsUpdate } : null;
  }
  return null;
}
