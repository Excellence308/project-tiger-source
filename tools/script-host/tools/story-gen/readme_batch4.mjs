// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The READMEs of the fourth batch of story missions (The World's Grave, Chamber of Night, A Stranger's Call, Eye of a Gate Lord).
// The replay figures are the test's own output (offline, script seconds).
import path from "node:path";
import { OUT, write } from "../strike-gen/lib.mjs";

const HEAD = "<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->\n<!-- SPDX-License-Identifier: GPL-2.0-or-later -->\n";
const TABLE = (head, rows) => `| ${head.join(" | ")} |\n|${head.map(() => "---").join("|")}|\n${rows.map((r) => `| ${r.join(" | ")} |`).join("\n")}\n`;
const LIST = (items) => items.map((x) => `- ${x}`).join("\n");
const COMMON_NOT_WRITTEN = "Checkpoints and rewards: not in the rows.";

function readme(m) {
  const { world, title, activity } = m;
  return `${HEAD}# ${world}: the project's own ${title} script (build 56578)

BullShcript source for the story mission ${title} (world \`${world}\`; activity ${activity} and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. ${m.origin ?? "It is not Bungie's script: the repo holds no script for this world."} The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with \`D1_SCRIPTS_DIR_FOR=${world}=<this folder>\`. It is written the way the strikes were (#506,
\`tools/script-host/tools/strike-gen\`) and the way the other story missions were (#515, #519); the generator is \`tools/script-host/tools/story-gen\` (\`${m.spec}\`).

Offline results only: the replay below is a unit test (\`tools/script-host/test/story_batch4.test.mjs\`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| \`es/${world}/${world}.es\` | the root: the phases in order, their slice regions, the lifetime start |
| \`es/${world}/${world}/${world}_missionN.esp\` | one file per phase (objectives, triggers, the flow of the phase) |
${m.encLayout}| \`es/${world}/*.esu\` | small classes for rows that come in groups (the phase objective and its variants, ${m.extraClass}) |

## The binder is written from the rows

The world's own group (\`0x4786c0e0\`, 21 rows: the lifetime, its timer, the scoreboard, \`players[0..15]\` and \`hard_wipe_globals\`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (\`synthesiseLifetimeBinders\` in
\`tools/script-host/src/scripts.mjs\`); the sidecar logs \`synthesised a lifetime binder for bundle 0x4786c0e0\`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (phase membership comes from row-name prefixes; type-60 phase rows, trigger firing and cinematic state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
\`# open value: ours\` in the script).

${m.provenance}

${m.sources ?? "**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred."}

## Bundle names

Every group id of the export is the FNV-1 of a file name. ${m.names}

${TABLE(["Bundle", "Group id", "What it holds"], m.bundles)}
${m.regionCheck}

## Phases and objectives

Order is ${m.orderLabel}. The objectives of a phase are listed in the order one run of the live capture shows them.

${TABLE(["#", "Phase row", "Region (slice set)", "Objectives (row group)", "Encounter", "The phase"], m.phases)}
${m.regionNote}

## Offline replay against the content export (synthetic, the lab assist's 20 s release; script seconds)

${m.replay}. Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (${m.members} of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

- 15 s: how long an objective's incoming and completion lines may hold it (\`*_objective*.esu\`, \`*_goto*.esu\`). Open value, placeholder of ours.
${m.bossNote ?? `- 30 s: how long a boss's \`is_alive()\` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.`}
${m.openValues}
## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
${m.openList}
Everything the scripts do about them is ours and labelled so above.

## Not written

${LIST(m.notWritten)}

## Running it

\`\`\`sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch4.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
\`\`\`

The compile tests need only BullShcript; the replays skip, saying so, without \`D1_BUNDLES_DIR\`.
`;
}

const GRAVE = {
  world: "act_moon_m3_lowercitadel",
  origin: "It is not Bungie's script: the repo holds no script for this world; the restored sets were read for the values, order and timings named in the paragraph on the community source below, and nothing of their structure, wording or code is copied.",
  sources: "**One community source:** the Strength chamber's squads, tasks, delays and the scan's timeline (the 56578 script), and the Hall of Wisdom's and the Lower Citadel's squads, tasks, volumes and order (the older 41375 script, the only one of the two that has them) follow the reference notes (credited in CREDITS.md; see THIRD_PARTY.md) as values, order and timings in our own words; the structure, the helper scripts and the wording are ours, and the ships of the four Moon worlds fly through one shared helper (`moon_ship.mjs`). Those timings come from one retail capture. Where the reference has a wait on a volume or on a squad it is uncapped here too. Stand-ins (ours): the task of the strength cutter's Knights (the reference writes the name `deck`, which is not one of the bundle's nine tasks in the export, so they take the task the reference gives the strength side's waves and hall, `0xE60B0F71`), and the kill objective's end by the objective volume `pt_obj`. Every other flow below is read from row names and is labelled ours or inferred.",
  title: "The World's Grave",
  activity: 176,
  spec: "moon_m3.mjs",
  extraClass: "the Strength interaction",
  encLayout: "| `es/act_moon_m3_lowercitadel/act_moon_m3_lowercitadel/enc_*.es` | one file per encounter bundle, named for its bundle |\n",
  provenance: `**The start slice is \`capture\`: slice set 8** (\`accelerator\`), which matches the fixture. The activity table's private start (24) is never seen in that run.

**The slice sequence is \`capture\`:** one run of the live capture shows 8, 104, 40, 88 (\`accelerator\`, \`wisdom\`, \`lowercitadel\`, \`strength\`). The objective order in that run is \`capture\`: the Wisdom goto is served in 8 and 104 and again in 40; the ultra trigger and the loot in 40; the Strength goto in 40 and again in 88; the kill, the interaction and the defence in 88; then the activity completes. Phase membership comes from the row-name prefixes. The type-60 phase order phase_wisdom, phase_lowercitadel, phase_strength, phase_strength_b is \`capture\`.

**The last phase is inferred.** \`phase_strength_complete\` has no objective and no other row; it is placed after the defence.

**The squads are the ones one run of the live capture shows activate; which objective each belongs to is ours.** The bridge's thrall, then wizard, squads (slice 104); the Lower Citadel's eight steps in the order that run shows (the Wisdom drop's cutter with its pilot, the Strength transport, the Wisdom drop, the Strength drop, the arena with its minions, the Wisdom transport, the second arena minions, the second Strength wave; slice 40); and the Strength bundle's squads on the entry to 88 (the cave, guards, stairs, pushes and the first two exploders), with its four objects and \`sq_m3_rear\` during the interaction and the defence. Where and when each is placed, and what must die, is ours.`,
  names: "The phase bundle is the world's own name; the three encounters matched a name (`enc_strength_m3`, and `enc_wisdom_amb1` and `enc_lowercitadel_amb1`, the ambient bundles of the two regions); the other bundles of the world hold no name found. `e2388efa` holds the mission's sequences (31 rows) and is not written.",
  bundles: [
    ["`act_moon_m3_lowercitadel`", "`0x952f313e`", "the five phase rows (type 60), their objectives, triggers and volumes (64 rows)"],
    ["`enc_wisdom_amb1`", "`0x61b7ee6b`", "the Wisdom landing, hub, reactor and bridge squads (82 rows)"],
    ["`enc_lowercitadel_amb1`", "`0x651ac41f`", "the Lower Citadel: the arena, the drops, the transports and waves (103 rows)"],
    ["`enc_strength_m3`", "`0x7da1d578`", "Strength: the cave, the guards, the pushes, the exploders, the gate objects (141 rows)"],
  ],
  regionCheck: "The regions `accelerator` 8, `lowercitadel` 40, `strength` 88 and `wisdom` 104 each equal the region hash of that slice set, which is the check that a match is not a hash coincidence.",
  orderLabel: "`capture` except the last phase, which is inferred (above)",
  phases: [
    ["1", "`phase_wisdom`", "`accelerator` (8, the start)", "goto the Lower Citadel", "`enc_wisdom_amb1`", "ready, the bridge squads, then the goto"],
    ["2", "`phase_lowercitadel`", "`lowercitadel` (40)", "ultra trigger, loot", "`enc_lowercitadel_amb1`", "the trigger, then the loot once the key is picked up, or 30 s after the arena is dead (stand-in, ours)"],
    ["3", "`phase_strength`", "`lowercitadel` (40)", "goto Strength, kill", "`enc_strength_m3`", "the goto, then the kill once the squads are dead or a player has reached the objective volume `pt_obj` (stand-in, ours); two music triggers declared"],
    ["4", "`phase_strength_b`", "`strength` (88)", "interact, defend", "`enc_strength_m3`", "the placement object, used once; then the defence, a timed scan that ends when the console's device position reaches 1 (the 56578 reference; only its 90 s length is ours), which completes the activity"],
    ["5", "`phase_strength_complete`", "`strength` (88)", "none (inferred)", "none", "nothing (the activity is completed by the defence phase, as in the 56578 reference); the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice its first objective is served in in that run.",
  replay: "`phase_wisdom` begins at 0 s, `phase_lowercitadel` 23, `phase_strength` 69, `phase_strength_b` 115, `phase_strength_complete` 233, `activity_complete` at about 232 s with 8 assists",
  members: 65,
  openValues: "- The defence is the reference's timed scan: its steps, waves and gaps are the 56578 script's, the console reaches 1 about 77 s after the use and the objective ends when it does (the reference's own end condition, a device position); no squad is waited on.\n- The route doors and gates (`o_door*`, `o_gate*`) go to device position 1 when the first phase that lists their encounter starts its objective (`open_doors`), and each encounter's squads are pointed at its one AI objective (`set_objective`), with a task when one task of that objective is named for the squad (`set_task`, FNV-1 of the squad's name without `sq_`). Stand-ins, ours: what opens a door and what gives a squad its objective is not in the rows.\n- `o_m3_doors` is opened with the four gates (a route door by its row; ours). The scan console `o_m3_console_scan` is created with the interaction and moved by the scan script once a player has used the placement object, through the reference's own positions (0.3, then 1).\n- Which squads each objective counts, and where and when each is placed, are ours (one run of the live capture shows them activate and says no more).\n",
  openList: "Open: whether the client drops the key and reports its pickup (not yet seen in game); what the interaction's console does; the squads that run does not show change; the music and the wave announcements.",
  notWritten: [
    "The mission's dialogue and music sequences (the sequence bundle `e2388efa`, the music triggers' effect) and the objectives' own incoming and completion lines beyond waiting on them.",
    "The interaction's encounter binding, the climax trigger group and its volume, the wave announcement sequence and every nav point.",
    "The squads that run does not show change: the landing, hub and reactor squads, the rest of the bridge, the cutter, the wormway, the halls and first waves, the cave ledge, hall, annex, tower and bridge squads, the exploders 3 and 4, the shrieker and the remaining pushes.",
    "The gate and door objects beyond the four placed, the spawn and despawn triggers and monitors, the firing areas and the squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

const NIGHT = {
  world: "act_moon_m5_strength",
  origin: "It is not Bungie's script: the repo holds no script for this world; the restored sets were read for the values, order and timings named in the paragraph on the community source below, and nothing of their structure, wording or code is copied.",
  sources: "**One community source:** the approach's squads, tasks, delays, the cutter's flight and drop, and the thrall rushes (the 56578 script) follow the reference notes (credited in CREDITS.md; see THIRD_PARTY.md) as values, order and timings in our own words; the structure, the helper scripts and the wording are ours, and the ships of the four Moon worlds fly through one shared helper (`moon_ship.mjs`). Those timings come from one retail capture. The chamber, the Ghost's lines and the Hellmouth are not taken from it. The approach's waits on volumes are uncapped; the wait for the cutter to be gone keeps a 120 s safety net of ours. Every other flow below is read from row names and is labelled ours or inferred.",
  title: "Chamber of Night",
  activity: 180,
  spec: "moon_m5.mjs",
  extraClass: "the cutscene, the button and its placement, the kill objective, the ritual's anomaly",
  encLayout: "| `es/act_moon_m5_strength/act_moon_m5_strength/*.es` | one file per encounter bundle (`enc_strength_m5.es` by its name, the three unnamed ones `bundle_<group id>.es`) |\n",
  provenance: `**The start slice is \`capture\`: slice set 16** (\`hellmouth\`), which matches the fixture.

**The slice sequence is \`capture\`:** one run of the live capture shows 16, 48, 24, 25, 24, 88 (\`hellmouth\`, \`moonbase\`, \`launchtubes\` for 24 and 25, \`strength\`). The objective order in that run is \`capture\`: the Hellmouth interaction in 16; the launch tubes goto in 16, 48 and 24; the cinematic trigger in 24; the Strength goto in 24; the ritual trigger, then the kill, with the jammer appearing while the kill is still counting (the two overlap), then the button, in 88; then the activity completes.

**The cinematic phase is inferred:** slice 25 is the cinematic; the phase row \`phase_cinematic\` (the door device and the cinematic, no objective) is placed there, between the launch tubes and the Strength goto. The type-60 order phase_2_hellmouth, phase_goto_launchtubes, phase_3_launchtubes, phase_goto_strength, phase_strength_start, phase_4_strength, phase_strength_complete is \`capture\`.

**The squads of the approach are the ones one run of the live capture shows activate; which objective each belongs to is ours.** The launch tubes squads served in slice 24 during the Strength goto, in the order that run shows (the court, tube and end squads); the cave ledge and hall squads on the entry to 88 and the Strength thralls later. **The chamber follows one capture-timed run of the project's own** (Authored from one capture run: its structure and order are used where the live capture agrees, and every timing in it is an open value, marked so in the scripts): the phases and their regions as the live capture walks them (the goto to Strength stays in \`launchtubes\`, the party walks to 88), \`@hard_wipe()\` on the two chamber phases, the rush gate on its trigger, the three wizards, the anomaly, the kill objective bound to the wizards' import identifier, the waves with their gate moves, announce sequences and music masks, the jammer, the button bound to the identifier its binding row gives, the Ghost's lines and the music and the ending. The Lower Citadel and Wisdom bundles (\`651ac41f\`, \`61b7ee6b\`) are not served in that run and are not placed.`,
  names: "The phase bundle is the world's own name; one encounter matched a name (`enc_strength_m5`); the launch tubes (`0x43f9e8c3`) and the ritual (`0xd53aaa20`) hold no name found, so each is a file named for its group id. `f385d0ca` holds the mission's sequences (37 rows) and is written as `bundle_f385d0ca.es`: the Ghost's lines and the music.",
  bundles: [
    ["`act_moon_m5_strength`", "`0x916e81ae`", "the eight phase rows (type 60), their objectives, triggers and volumes (75 rows)"],
    ["`bundle_43f9e8c3`", "`0x43f9e8c3`", "the launch tubes: the court, hold-point, gate, tube and end squads (167 rows; no name found)"],
    ["`enc_strength_m5`", "`0x7da1d57e`", "Strength: the cave, the annex, the thralls, the gate objects (74 rows)"],
    ["`bundle_d53aaa20`", "`0xd53aaa20`", "the chamber: the dark ritual, the waves, the gates, the anomaly (114 rows; no name found)"],
    ["`bundle_f385d0ca`", "`0xf385d0ca`", "the Ghost's lines and the music: 24 sequences, two locations, nine volumes (37 rows; no name found)"],
  ],
  regionCheck: "The regions `hellmouth` 16, `launchtubes` 24 and 25 (one region hash for both) and `strength` 88 each equal the region hash of that slice set, which is the check that a match is not a hash coincidence.",
  orderLabel: "`capture` except the cinematic phase, which is inferred (above)",
  phases: [
    ["1", "`phase_2_hellmouth`", "`hellmouth` (16, the start)", "multiple interaction", "`bundle_f385d0ca`", "ready, a pause, the objective; done when the Ghost's last Hellmouth line has ended (capped), then a pause (open values)"],
    ["2", "`phase_goto_launchtubes`", "`hellmouth` (16)", "goto the launch tubes", "none", "the goto"],
    ["3", "`phase_3_launchtubes`", "`launchtubes` (24)", "cinematic trigger", "`bundle_f385d0ca`", "a pause, the trigger; the launch tubes lines stop"],
    ["4", "`phase_cinematic`", "`launchtubes` (25)", "none (inferred)", "`bundle_43f9e8c3`", "its gates open, a pause, the cinematic, until it is done"],
    ["5", "`phase_goto_strength`", "`launchtubes` (24)", "goto Strength", "`bundle_43f9e8c3`, `bundle_f385d0ca`", "ready after the cinematic, the Ghost's line, the eleven squads, then the goto"],
    ["6", "`phase_strength_start`", "`strength` (88)", "ritual trigger", "`enc_strength_m5`", "hard wipe; the two entry squads, then the trigger"],
    ["7", "`phase_4_strength`", "`strength` (88)", "kill, jammer", "`bundle_d53aaa20`, `enc_strength_m5`", "hard wipe; the wizards, the kill objective (three kills of the wizards' identifier), then the waves and the jammer until the last wave is dead"],
    ["8", "`phase_strength_complete`", "`strength` (88)", "button", "`bundle_d53aaa20`, `bundle_f385d0ca`", "the button, used once; the ending (line, music, shard, line, ascent music), then `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice its first objective is served in in that run.",
  replay: "`phase_2_hellmouth` begins at 0 s, `phase_goto_launchtubes` 102, `phase_3_launchtubes` 126, `phase_cinematic` 152, `phase_goto_strength` 176, `phase_strength_start` 201, `phase_4_strength` 224, `phase_strength_complete` 437, `activity_complete` at about 494 s with 13 assists, and only because that replay sends one `squad_alive` report for the ogre once it is placed: the lab assist does not answer `was_reported_alive()`, so with the assist on and no real client reports the ogre's wait (a boss: no carry-on) holds for ever; `test/chamber_of_night.test.mjs` also plays it with no assist and only the messages the activity host sends (with `D1_SCRIPTS_KILLS_FROM_ALIVE` on it completes; with it off it stalls at the kill objective)",
  members: 121,
  openValues: "- Every pause marked `open value: from one capture run` (the Hellmouth lead, the launch tubes and cinematic pauses, the rush gate's pause, the waves' pauses, the music's pauses, the ending's pauses, the shard's steps) comes from one capture-timed run of the project's own, and is a test target, not a constant. Where the rows allow it the script waits on a sequence's `is_done()` (the Ghost's lines, whose durations are the export's) or on a squad's death and the number is only the pause after it.\n- Which task of the chamber's AI objective each wave squad is given, and which squad is retasked when, is one capture-timed run's reading: the ten tasks are the export's, the choice is open. The generator checks that each is a task of the objective.\n- The first objective waits on the Ghost's last Hellmouth line (a game condition, capped at 120 s, ours) and then a pause; no player condition is known for it. The capture-timed run clears it by the clock; this script does not copy that clock.\n- The device positions the anomaly's objects take (0.5 when the first wizard falls, 1 when the shard is used) are extrapolated from another mission's reading of a device (the Breach), not read from these objects. The gates take 1 to open and 0 to shut.\n- The route doors and gates of the approach and the launch tubes (`o_gate*`) go to device position 1 when the first phase that lists their encounter starts its objective (`open_doors`), each encounter's squads are pointed at its one AI objective (`set_objective`), with a task when one task of that objective is named for the squad (`set_task`, FNV-1 of the squad's name without `sq_`). Stand-ins, ours: what opens them and what gives them their task is not in the rows. `o_m3_doors` is left closed (unknown).\n- The rush gate moves when its trigger fires; if that trigger is never reported it moves when the ritual starts (stand-in, ours).\n- The kill objective counts the wizards' deaths; the activity host does not send kills, so it needs `D1_SCRIPTS_KILLS_FROM_ALIVE=1` in the sidecar (see `tools/script-host/README.md`: a derivation from enemy-status reports, not the client's kill report). The button needs `D1_AH_SCRIPTS_INTERACTABLE` on the activity host.\n",
  openList: "Open: what the Hellmouth interactions are and what completes that objective; what the door device does in the cinematic; every pause from the capture-timed run; the task of each wave squad; the squads that run does not show change.",
  notWritten: [
    "Dialogue lines no phase starts (`seq_d_o1_s03`, `s05`, `s06`, `s07`, `s09`, `seq_d_o2_s02`, `s04`, `s052`) and the nine volumes beside them; checkpoints.",
    "The Hellmouth interaction's four binding rows, the climax trigger group's volume and the hazard filter; the lasers, ghosts, orb, explosion and damage void objects of the chamber.",
    "The squads that run does not show change: in the launch tubes bundle the other court, hold-point, gate and end squads; in the Strength bundle the cave thrall, the annex ogre and the cutter; in the chamber bundle `sq_thrall`, `sq_thrall_intro`, `sq_thrall_exploders_a2` and `_b3` and `sq_minibosses_tier2`; the Lower Citadel and Wisdom bundles (not served in that run).",
    "The triggers and monitors of the approach and the launch tubes, the firing areas and the squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

const STRANGER = {
  world: "act_venus_m01_engineering",
  origin: "The entrance and sensor behaviour also draws on the 56578 reference.",
  sources: "The 56578 reference gives the scan lengths, interaction, dialogue order, hard wipes and overlapping objectives. Its encounter implementation is missing. See THIRD_PARTY.md.",
  bossNote: "There is no boss gate in the entrance.",
  title: "A Stranger's Call",
  activity: 184,
  spec: "venus_m01.mjs",
  extraClass: "the cutscene, the interaction and the per-placement squad wait",
  encLayout: "| `es/act_venus_m01_engineering/act_venus_m01_engineering/bundle_529d4bdc.es` | entrance dialogue |\n| `es/act_venus_m01_engineering/act_venus_m01_engineering/enc_entrance_m01.es` | the entrance encounter, named for its bundle |\n| `es/act_venus_m01_engineering/act_venus_m01_engineering/bundle_22859cf8.es` | the sensors' encounter (no name found; the file is named for its group id) |\n",
  provenance: `**The start slice is \`capture\`: slice set 161** (the intro cinematic; \`shattered_coast\` is the region hash of 160 and 161), which matches the fixture.

**The slice sequence is \`capture\`:** one run of the live capture shows 161, 24, 160, 64, 65 (\`shattered_coast\`, a slice with no name found, \`shattered_coast\`, \`entrance\`, \`entrance\`; 65 is the outro). The objective order in that run is \`capture\`: the first sensor in 24; the second sensor in 160; the academy goto in 160 and 64; the Vex block, kill the Vex and resist the Vex in 64, the last two overlapping (resist turns on as kill winds down and they end together); then slice 65 and the activity completes.

**The first and last phases are inferred.** \`phase_shattered_coast_intro\` (the intro cinematic row, \`pf_112_vnr\`) is placed first because that run starts in the intro cinematic's slice, and \`phase_engineering_outro\` (the outro cinematic row, \`pf_113_str\`) last because it is the slice the run ends in. The type-60 order of the others is \`capture\`. The root-level trigger \`pt_in_baby_shat\` and its location \`baby_shat\` belong to no phase and are not written.

**The placement order comes from one capture.** The sequential gates are ours: the encounter's clearance rules are not in our data.
We assign the marchers and middle wave to conflux clearance and the last three waves to entrance clearance.
One observation (session ending 0041) showed \`sq_cloud02\` alive throughout the middle wait. Excluding every cloud is an open value, ours. All seven still spawn.
At each release the script names any earlier or current cloud still reported standing.

| Wait | Release | Placed without gating |
|---|---|---|
| Scan | Player uses \`pf_vex_block\` | \`sq_dummies\` |
| Ghost after use | \`md_vn01_020_60\` finishes, then \`md_vn01_020_70\` finishes alongside the first march | |
| March 1 | \`sq_march01\` | \`sq_cloud01\` |
| March 2 | \`sq_march02\` | |
| March 3 | \`sq_march03\` | |
| Middle | \`sq_mid_snipers\`, \`sq_mid_goblins\`, \`sq_anchor\`, \`sq_center01\` | \`sq_cloud05\`, \`sq_cloud02\` |
| Right | \`sq_def_center01\`, \`sq_def_center02\`, \`sq_right_ledge_sniper\` | \`sq_cloud03\`, \`sq_right_ledge_cloud\` |
| Left | \`sq_left_ledge_sniper\` | \`sq_left_ledge_cloud\` |
| Anchors | \`sq_def_anchor01\`, \`sq_def_anchor02\` | \`sq_cloud04\` |
| Entrance | Defence gates clear and at least one defence squad has fallen | |
| Closing | After entrance clearance, end Kill the Vex, pause 1 s, end Resist, pause 6 s (1 + 5), wait for \`md_vn01_020_100\` to finish | |

**Each listed fighter has its own wait.** Ours, open values. A positive client report removes the cap. The raw count must then hold at zero for 3 s to filter brief dips.
A positive reading resets the hold. Credited kills alone cannot override a positive count.
With no positive report (silence or zero only), carry that squad once at 60 s from its own placement to avoid waiting forever for a missing spawn.
The phase polls every script tick (10 Hz in the bridge). Hard wipes discard the phase and its counters. Re-placement starts a full allowance.
Requiring a confirmed defence fall is ours, to prevent an entirely silent defence from winning on time alone. Late reports still work.
The 15 s limits are ours. An incoming line ends or reaches its limit before activation. The completion line starts **after** completion and only delays clearing the display.

**Offline checks.** Run \`node --test test/venus_m01_conflux.test.mjs\` from the script host with the export.
The direct replays use no assist. For activity 184 on This PC and Our servers use the same generated world and enable \`D1_SCRIPT_HOST_LOG=lua\` for the check.
Look for \`venus: waiting\`, the per-squad reason, \`still standing\` for any live clouds, and \`venus: released\`. Verify both objectives overlap and the closing line precedes the outro.`,
  names: "The phase bundle is the world's own name; the entrance encounter matched a name (`enc_entrance_m01`); the other bundles of the world hold no name found. `29cbd99a` holds loot candy objects (not written) and `38ec3ea6` monitors and dig site squads only (not written).",
  bundles: [
    ["`act_venus_m01_engineering`", "`0x7b7ae5f8`", "the six phase rows (type 60), their objectives, triggers, volumes and the two cinematics (51 rows)"],
    ["`bundle_22859cf8`", "`0x22859cf8`", "the sensors: the two terminals (`pf_sensor01`, `pf_sensor02`: an object and its filter each), the cage objects, the patrol beacons (105 rows)"],
    ["`bundle_529d4bdc`", "`0x529d4bdc`", "entrance dialogue among 39 rows"],
    ["`enc_entrance_m01`", "`0x288128f1`", "the entrance: the marchers, the clouds, the defensive waves, the Vex block (151 rows)"],
  ],
  regionCheck: "The regions `shattered_coast` (160 and 161) and `entrance` (64 and 65) each equal the region hash of those slice sets (one hash for both), and `0x8E80D8BE` is that of slice set 24, which is the check that a match is not a hash coincidence.",
  orderLabel: "`capture` except the first and last phases, which are inferred (above)",
  phases: [
    ["1", "`phase_shattered_coast_intro`", "`shattered_coast` (161, the start)", "none", "none", "ready, then the intro cinematic until it is done (inferred first)"],
    ["2", "`phase_shattered_coast_sensors`", "`0x8E80D8BE` (24)", "sensor 1, sensor 2", "`bundle_22859cf8`", "each terminal is armed as its objective is announced and the objective waits for a player to use it (the interact prompt; the activity-flag filter form, as the conflux), then the Ghost's scan wait, 54 s and 40 s (the 56578 reference timing; stand-in: that the scan follows the use and whether the player must stay are not observed), then the objective's completion line"],
    ["3", "`phase_entrance_goto`", "`shattered_coast` (160)", "enter the academy", "none", "the phase's trigger (`pt_entrance`)"],
    ["4", "`phase_entrance_vex_conflux`", "`entrance` (64)", "Vex block, Kill the Vex", "`enc_entrance_m01`", "Place the model and dummies with the scan. Use starts the two lines and the fight. Announce Kill the Vex after the second line and keep it active into defence."],
    ["5", "`phase_entrance_resist_vex`", "`entrance` (64)", "Resist the Vex", "`enc_entrance_m01`", "Start the objective with the first defensive group. Finish both combat objectives after clearance, then play the closing dialogue."],
    ["6", "`phase_engineering_outro`", "`entrance` (65)", "none (inferred)", "none", "the outro cinematic, a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice its first objective is served in in that run (the intro and outro: the slices of their cinematics).",
  replay: "With synthetic squad reports and assisted player actions, the intro starts at 0 s, the sensors at 21, the academy approach at 161, conflux at 184, defence at 228 and the outro at 254. The activity completes at about 277 s",
  members: 60,
  openValues: "- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). The two 20 s waits on a trigger are the reference's; no other wait on a trigger, a health reading or a line is capped. Not seen in game yet.\n- 54 s and 40 s: how long the Ghost's scan runs after a sensor terminal is used, the 56578 reference notes' timing (one reference). Stand-in: that the scan follows the use, and whether the player must stay for it, are not observed; each wait starts after the objective's incoming line has finished (up to 15 s), so completion is a little later than in the reference. An optional reminder line before the second sensor and a closing line are not rows of this bundle and are not written.\n- The Vex block is done by a player using the conflux (the reference completes it on the block's interactable); the marching squads no longer end it. Ours: the interaction is the activity-flag filter form (an object, a filter and an interactable).\n- 3 s: the wait before the activity completes. Open value, ours.\n- Ours, inferred from names and the prompt without a model. Create `o_vex_block_network_a` when arming the block. The dummy placement and mapping of captured squads to waves are also ours.\n",
  openList: "The original wave triggers and clearance rules, any requirement to stay near the sensors and the squads absent from the capture remain open.",
  notWritten: [
    "Music and dialogue beyond the three entrance lines and the objectives' own sequences.",
    "The sensors' own bundle beyond the two terminals (the cage objects, the patrol beacons and the rest), the phase's globals, the nav points and action points, the kill and resist volumes, `pt_in_baby_shat` and its location `baby_shat`.",
    "The door hack prefab, the minotaur, the tier 2 anchors, the squad members, the marchers' control point paths, the spawn volumes and action point, the candy objects and the dig-site bundle.",
    "The squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

const EYE = {
  world: "act_venus_m07_northern_tides",
  title: "Eye of a Gate Lord",
  activity: 193,
  spec: "venus_m07.mjs",
  extraClass: "the mega warpgate, the boss pillar's altar",
  encLayout: "| `es/act_venus_m07_northern_tides/act_venus_m07_northern_tides/enc_*.es` | one file per encounter bundle, named for its bundle |\n",
  provenance: `**The start slice is \`capture\`: slice set 24**, which matches the fixture. It is a slice whose region name was not found, so the script writes its region hash \`0x8E80D8BE\`.

**The slice sequence is \`capture\`:** one run of the live capture shows 24, 72, 32, 224, 168, 104 (\`complex\` is 32, \`southern_tides\` 168, \`northern_tides\` 104; 24, 72 and 224 have no name found). The objective order in that run is \`capture\`: the Vex node scan in 24, 72 and 32; the goto to the Northern Tides in 32, 224 and 168; the ascent of the steps in 168 and 104; the summon of the Gatekeeper and its kill in 104; then the activity completes (the mega warpgate object changes just before).

**The last phase is inferred.** \`phase_northern_tides_outro\` has no objective and no other row; it is placed after the boss. The type-60 order of the others is \`capture\`.

**The squads are the ones one run of the live capture shows activate; which objective each belongs to is ours.** The vex-gate pocket's squads in the order that run shows, served on the entry to 168 during the goto; and the boss bundle's in slice 104 in order (the first transition squad as the ascent starts, the hills, the boss with its invincible hop-on near the kill, the adds, the hobgoblins). Which trigger starts which group is read from the names (ours). The harpies and snipers of the boss and hill groups, the fourth boss goblin squad, the back transition squad and the bottom hill squad did not change in that run and are not placed.`,
  names: "The phase bundle is the world's own name; both encounters matched a name (`enc_south_tides_m07` and `enc_north_tides_m07`); the other bundles of the world hold no name found. `3854b365` holds the mission's sequences (37 rows) and is not written.",
  bundles: [
    ["`act_venus_m07_northern_tides`", "`0xd6817c89`", "the five phase rows (type 60), their objectives, triggers and volumes (50 rows)"],
    ["`enc_south_tides_m07`", "`0x0b2207ec`", "the vex-gate pocket: the pocket and gate squads, the warp gates (135 rows)"],
    ["`enc_north_tides_m07`", "`0xe2e79d8e`", "the boss group: the transition, the hills, the boss, the adds, the hobgoblins, the mega warpgate (152 rows)"],
  ],
  regionCheck: "The regions `complex` 32, `southern_tides` 168 and `northern_tides` 104 each equal the region hash of that slice set, and `0x8E80D8BE` is that of slice set 24, which is the check that a match is not a hash coincidence.",
  orderLabel: "`capture` except the last phase, which is inferred (above)",
  phases: [
    ["1", "`phase_complex_scan_node`", "`0x8E80D8BE` (24, the start)", "Vex node scan", "none", "ready, then a wait (open value, ours)"],
    ["2", "`phase_southern_tides_goto`", "`complex` (32)", "goto the Northern Tides", "`enc_south_tides_m07`", "the pocket squads behind their triggers, then the goto"],
    ["3", "`phase_northern_tides_ascend_steps`", "`southern_tides` (168)", "ascend the steps", "`enc_north_tides_m07`", "the transition squad and the hills; the phase's trigger (`pt_top_stairs`)"],
    ["4", "`phase_northern_tides_boss`", "`northern_tides` (104)", "summon, kill the Gatekeeper", "`enc_north_tides_m07`", "the altar and a wait (open value, ours); the boss, adds and hobgoblins, done once the boss is dead (ours); the warpgate"],
    ["5", "`phase_northern_tides_outro`", "`northern_tides` (104)", "none (inferred)", "none", "a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice its first objective is served in in that run.",
  replay: "`phase_complex_scan_node` begins at 0 s, `phase_southern_tides_goto` 13, `phase_northern_tides_ascend_steps` 36, `phase_northern_tides_boss` 58, `phase_northern_tides_outro` 95, `activity_complete` at about 98 s with 9 assists",
  members: 73,
  openValues: "- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). A wait on a trigger or a health reading that could hang is capped (the caps are ours). Not seen in game yet.\n- 10 s (twice): the Vex node scan and the summon of the Gatekeeper: nothing in the rows or the capture says what completes them. Open value, placeholder of ours.\n- 3 s: the wait before the activity completes. Open value, ours.\n- Which squads each objective counts, which trigger starts which group, and what kills the Gatekeeper are ours.\n",
  openList: "Open: what a scan needs; what summons the Gatekeeper; the invincible hop-on; the squads that run does not show change.",
  notWritten: [
    "The mission's dialogue and music sequences (the sequence bundle `3854b365`), the roar sequence and the objectives' own incoming and completion lines beyond waiting on them.",
    "The Vex node's encounter binding, the boss pillar's AI objective, volume, firing area and monitor, the bubble and pillar monitors, the respawn trigger group and its volume, the nav points and action points.",
    "The invincible hop-on (`ho_invincible`) and the boss and clear filters, the warpgate's squad and its member, the minotaur roar object, the kill volumes, the candy objects.",
    "The squads that run does not show change: the pocket and gate snipers and reinforcements, the north tides snipers and hydra and the warp gate prefabs; the boss and hill harpies and snipers, the fourth boss goblin squad, the back transition squad and the bottom hill squad.",
    "The squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

export function readmesBatch4() {
  for (const m of [GRAVE, NIGHT, STRANGER, EYE]) write(path.join(OUT, m.world, "README.md"), readme(m));
}
