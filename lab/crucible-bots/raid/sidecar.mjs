// SPDX-License-Identifier: GPL-2.0-or-later
// The way in for a raid with bots: the project's script sidecar (tools/script-host/src/sidecar.mjs), with what the bots need beside
// it. Lab only. Start the servers with
//   D1_AH_SCRIPTS_SIDECAR=node <repository>/lab/crucible-bots/raid/sidecar.mjs
//   D1_AH_HARD_WIPE_BY_SCRIPTS=1
// Every line between the activity host and the sidecar goes through unchanged, but for these:
// - what stands where in the raid goes to content/generated/raid.json, which the bots read (raid_state.mjs, bodylab/raid.py)
// - a player monitor counts everybody in its volume, the player and the bots (raid_people.mjs): the client counts by identity, and
//   the bots have the player's
// - who is dead: the client reports a bot's death as the player's own. While there are bots, everybody is dead when the player is
//   down and no bot stands, or none has got him up in GIVE_UP_S
// Without bots in the game it says what the scripts say.
import { spawn } from "node:child_process";
import { existsSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { createInterface } from "node:readline";
import { fileURLToPath } from "node:url";
import { makePeople } from "./raid_people.mjs";
import { makeRaidState } from "./raid_state.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const GEN = process.env.CB_GENERATED_DIR ?? join(HERE, "..", "content", "generated");
const SIDECAR = resolve(HERE, "../../../tools/script-host/src/sidecar.mjs");
const GIVE_UP_S = 30;          // ours: so long somebody may be on the way to the player who is down
const AWAY_S = 75;             // ours: the same, when every bot that stands is in another time
const BRAINS_BACK_S = 60;      // ours: so long the brains may be silent (a restart) before the scripts' own word counts again

const note = (text) => process.stderr.write(`crucible-bots: ${text}\n`);
const raid = makeRaidState({ file: join(GEN, "raid.json"), note });
const people = makePeople({ note });

const read = { at: 0, poses: undefined };
// What the brains last wrote (bot-poses.json), read at most four times a second; undefined while they are not running.
function poses() {
    const now = Date.now();
    if (now - read.at >= 250) {
        read.at = now;
        try { read.poses = JSON.parse(readFileSync(join(GEN, "bot-poses.json"), "utf8")); } catch { read.poses = undefined; }
    }
    return read.poses && now / 1000 - (read.poses.t ?? 0) <= 3 ? read.poses : undefined;
}

export function partyDead(p) {
    if (!p) return undefined;
    if (p.you || !(p.down > 1)) return false;            // (a gate can hide a player for a moment)
    return Object.keys(p.poses ?? {}).length === 0 || p.down > (p.away ? AWAY_S : GIVE_UP_S * (p.help ? 2 : 1));
}

let botsUntil = 0;
function withBots() {
    if (poses()) botsUntil = Date.now() + BRAINS_BACK_S * 1000;
    if (Date.now() < botsUntil) return true;
    // the bots are being put into the game (bodylab/floorspot.py): one can fall before the brains' first line
    try { return Date.now() / 1000 < (JSON.parse(readFileSync(join(GEN, "bots-coming.json"), "utf8")).until ?? 0); } catch { return false; }
}

const party = { dead: false, help: false };
// The word on the party since the last tick, or undefined when nothing changed.
function partyWord() {
    withBots();
    const p = poses(), dead = partyDead(p), help = dead === false && !!p.help;
    if (help !== party.help) {
        party.help = help;
        if (help) return { type: "respawn_open" };       // a bot held the use beside the player, and he is still down
    }
    if (dead === undefined || dead === party.dead) return undefined;
    party.dead = dead;
    return { type: "all_dead", dead };
}

function main() {
    let child;
    const toHost = (m) => process.stdout.write(JSON.stringify(m) + "\n");
    const start = (hello) => {
        const file = hello.bundles_path ?? (process.env.D1_BUNDLES_DIR && join(process.env.D1_BUNDLES_DIR, `${hello.activity}.json`));
        const places = join(GEN, "bundles-export", `${hello.activity}.places.json`);
        if (file && existsSync(file) && existsSync(places)) { people.load(hello.activity, file, places); raid.load(hello.activity, file); }
        child = spawn(process.execPath, [SIDECAR], { stdio: ["pipe", "pipe", "inherit"] });
        child.on("exit", (code, signal) => process.exit(code ?? (signal ? 1 : 0)));
        createInterface({ input: child.stdout, crlfDelay: Infinity }).on("line", fromScripts);
    };
    const toScripts = (m) => { if (child.stdin.writable) child.stdin.write(JSON.stringify(m) + "\n"); };
    function fromScripts(line) {
        if (raid.on) {
            const m = JSON.parse(line);
            if (m.type === "phase") { raid.phaseIs(m.name); people.again(); }
            if (m.type === "hard_wipe_armed") raid.darkIs(!!m.armed);
            if (m.type === "rows") raid.rows(m);
            if (m.type === "all_dead") {
                if (withBots()) return;                  // (one player and one death: everybody, to the scripts)
                raid.wipeIs(m.dead);
            }
            if (m.type === "tick_done") {
                raid.write();
                const word = partyWord();
                if (word) { toHost(word); if (word.type === "all_dead") raid.wipeIs(word.dead); }
                for (const h of people.tick(poses())) { toScripts(h); raid.report(h); }
            }
        }
        process.stdout.write(line + "\n");
    }
    createInterface({ input: process.stdin, crlfDelay: Infinity }).on("line", (line) => {
        let m;
        try { m = JSON.parse(line); } catch { /* the sidecar answers it */ }
        if (!child) start(m ?? {});
        if (raid.on && m) {
            if (m.type === "player_monitor") { const count = people.report(m, poses()); if (count !== m.count) { m = { ...m, count }; line = JSON.stringify(m); } }
            raid.report(m);
        }
        child.stdin.write(line + "\n");
    }).on("close", () => child?.stdin.end());
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) main();
