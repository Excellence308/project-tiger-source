// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The READMEs of the fourteenth batch of story missions (A March of Fire, A Ranger Lost, A Khvostov Rising, Shadow Call and Knock Knock).
// None of the five has a live capture of its objectives (Shadow Call and Knock Knock have one that backs only the start slice). The replay figures are the test's own output (offline, script seconds).
import path from "node:path";
import { OUT, write } from "../strike-gen/lib.mjs";

const HEAD = "<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->\n<!-- SPDX-License-Identifier: GPL-2.0-or-later -->\n";
const TABLE = (head, rows) => `| ${head.join(" | ")} |\n|${head.map(() => "---").join("|")}|\n${rows.map((r) => `| ${r.join(" | ")} |`).join("\n")}\n`;
const LIST = (items) => items.map((x) => `- ${x}`).join("\n");
const COMMON_NOT_WRITTEN = "Checkpoints and rewards: not in the rows.";
const VALUES_COMMON = "- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`). Open value, placeholder of ours.\n- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.\n";
const NOT_PUBLIC = "The squad and object rows the scripts place are rows of the 56578 export, in bundles served in the world's own slice sets; the bundles the world shares with other worlds or serves publicly are not mission content and are not written.";

function readme(m) {
  const { world, title, activity } = m;
  return `${HEAD}# ${world}: the project's own ${title} script (build 56578)

BullShcript source for the quest ${title} (world \`${world}\`; activity ${activity}). It is **ours**: written for this
project from the rows of the content export. It is not Bungie's script: the repo holds no script for this world.
The activity host starts it with its own start-only stub otherwise. It is the mission's own folder: load it with \`D1_SCRIPTS_DIR_FOR=${world}=<this folder>\`. It is
written the way the strikes were (#506, \`tools/script-host/tools/strike-gen\`) and the way the other story missions were (#515, #519, #530); the generator is
\`tools/script-host/tools/story-gen\` (\`${m.spec}\`).

Offline results only: the replay below is a unit test (\`tools/script-host/test/story_batch14.test.mjs\`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

${m.capture ?? `## There is no capture behind this script

**No live capture of this world exists** (no run of the live capture, Xbox 360, build 51539, covers it). So nothing is taken from one: the order of the phases and objectives,
the start slice, the squad assignments and every wait below are inferred from the row names, the bundle structure and the slice sets (the way #530 did for King of the Mountain,
The Plaguelands and The Iron Tomb), and the way to confirm them is a lab run.`}

${m.startNote}

## Layout

| Path | What it is |
|---|---|
| \`es/${world}/${world}.es\` | the root: the phases in order, their slice regions, the lifetime start |
| \`es/${world}/${world}/${world}_missionN.esp\` | one file per phase (objectives, triggers, the flow of the phase) |
| \`es/${world}/${world}/bundle_*.es\` | one file per encounter bundle (${m.encCount}), named for its group id (no name found for any) |
| \`es/${world}/*.esu\` | small classes for rows that come in groups (${m.classes}) |

## The binder is written from the rows

The world's own group (\`0x4786c0e0\`, 21 rows: the lifetime, its timer, the scoreboard, \`players[0..15]\` and \`hard_wipe_globals\`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (\`synthesiseLifetimeBinders\` in
\`tools/script-host/src/scripts.mjs\`); the sidecar logs \`synthesised a lifetime binder for bundle 0x4786c0e0\`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **inferred** = a reading of ours from the row names, the bundle structure and the slice sets the bundles are served in, with the way to confirm it (a lab run);
**ours** = an arrangement we chose; **open value** = a number that no row or source gives, a placeholder of ours (each is marked \`# open value: ours\` in the script).
${m.captureLabel ?? "Nothing is labelled capture: there is none."}

${m.provenance}

${NOT_PUBLIC}

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. ${m.names}

${TABLE(["Bundle", "Group id", "What it holds"], m.bundles)}
${m.regionCheck}

## Phases and objectives

Order is inferred (above): ${m.orderLabel}. The objectives of a phase are listed in the order of the phase files.

${TABLE(["#", "Phase row", "Region (slice set)", "Objectives (row group)", "Encounter", "The phase"], m.phases)}
${m.regionNote}

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

${m.replay}. Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (${m.members} of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts and the phase files declare is placed (its rows change in the replay; every element of an array and every member of a class instance), and that the objectives are announced in the order of the phase files.

## Values that are not content rows

${VALUES_COMMON}${m.openValues}
## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives (there is no capture), failure and retry, checkpoints and rewards are in the rows only as names.
${m.openList}
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger or a monitor whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

${LIST(m.notWritten)}

## Running it

\`\`\`sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch14.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
\`\`\`

The compile tests need only BullShcript; the replays skip, saying so, without \`D1_BUNDLES_DIR\`.
`;
}

const JOIN = (flag, cls) => `**Joining it:** the activity's join rule needs flag ${flag} (read from \`activity-rule-programs.json\`; that the flag means ${cls} is an inference). Run it with a ${cls} character.`;

const ROCK = {
  world: "quest_rock",
  title: "A March of Fire",
  activity: "264",
  spec: "rock.mjs",
  classes: "the cutscene class, the interaction class, the Vex cloud class and the objective classes",
  encCount: "two",
  startNote: `The world has 28 slice sets, each a region of its own (\`plaza\` is two of them, 120 and 121); our world table starts the world in slice set 0 (\`ps4/fixtures/56578/scripts/activities.txt\`, activity 264: \`start=0\`, a stand-in) and the script starts in \`plaza\`, the region of slice set 121, whose state hash is the FNV-1 of \`phase_opening_cri\` (inferred: a state belongs to the mission phase it is named for). The two encounter bundles are each served in one slice set only (engineering, 56; dig_site, 40). The world table is not changed in this change; with no capture, which slice set a party really starts in is not known.

${JOIN(2509, "Titan")}`,
  provenance: `**The phases** are the six type-60 rows (\`phase_opening_cri\`, \`phase_engineering_goto\`, \`phase_engineering_get_cache\`, \`phase_dig_site_goto\`, \`phase_dig_site_kill_vex\`, \`phase_dig_site_scan\`). The export lists the dig site's phases as kill_vex, scan, goto; their order here is read from the objectives' names (find the Sunbreakers, kill the Vex, scan the Titan) (inferred from the names only; the export's objective rows are in another order), and is inferred. There is no end phase row: the last phase completes the activity (ours). **The objectives** are \`pf_obj_travel_to_st\`, \`pf_obj_find_antenna\`, \`pf_obj_find_sunbreakers\`, \`pf_obj_kill_vex\` and \`pf_obj_scan_titan\` (each with an incoming and a completion line and no trigger of its own); the opening phase has none.

**The squads** are the two encounter bundles': \`0x7e4ce41d\` (engineering: eight squads, two player triggers with volumes, the antenna and its interaction) with the get-cache phase and \`0xff87b71e\` (the dig site: nine squads, three Vex clouds, two triggers with volumes, the dead Titan and its interaction) with the three dig site phases. Which squad belongs to which step is inferred from the names: each group waits for the trigger of its own name where one exists. The order of the groups is ours.`,
  names: "The phase bundle is the world's own name (`quest_rock`: the FNV-1 of that name is the bundle's group id); no name was found for the two encounter bundles, so each is a file named for its group id. The regions `plaza`, `engineering` and `dig_site` are the FNV-1 names of the region hashes.",
  bundles: [
    ["`quest_rock`", "`0x428729e3`", "the phase rows (type 60), the five objectives, the opening cinematic, the dig site's monitors and the action points (42 rows)"],
    ["(`0xaaaa42df`)", "`0xaaaa42df`", "the dialogue sequences and the music (6 rows); not written"],
    ["`bundle_7e4ce41d`", "`0x7e4ce41d`", "slice set 56: the engineering, 8 squads, the antenna's interaction, triggers and firing areas (66 rows)"],
    ["`bundle_ff87b71e`", "`0xff87b71e`", "slice set 40: the dig site, 9 squads, 3 Vex clouds, the dead Titan's interaction, triggers and firing areas (65 rows)"],
  ],
  regionCheck: "The regions `plaza` (slice sets 120 and 121), `engineering` (56) and `dig_site` (40) equal the region hashes of those slice sets.",
  orderLabel: "the phase names and the objectives' names",
  phases: [
    ["1", "`phase_opening_cri`", "`plaza` (120 and 121; 121 is the start)", "none", "none", "ready; the opening cinematic `pf_135b_wal`"],
    ["2", "`phase_engineering_goto`", "`engineering` (56)", "`pf_obj_travel_to_st`", "none", "the phase's trigger `pt_engineering`, bound to its location (inferred)"],
    ["3", "`phase_engineering_get_cache`", "`engineering`", "`pf_obj_find_antenna`", "`bundle_7e4ce41d`", "the antenna's squads, the upstairs squads on their trigger, the antenna used (ours), the squads that leave on their trigger (inferred)"],
    ["4", "`phase_dig_site_goto`", "`dig_site` (40)", "`pf_obj_find_sunbreakers`", "`bundle_ff87b71e`", "the way in on the staircase and downstairs triggers (inferred); the monitor `pm_apex`, bound to `tv_apex` (inferred)"],
    ["5", "`phase_dig_site_kill_vex`", "`dig_site`", "`pf_obj_kill_vex`", "`bundle_ff87b71e`", "the pit, the hydra and the ambush squads in groups, then the three Vex clouds (ours)"],
    ["6", "`phase_dig_site_scan`", "`dig_site`", "`pf_obj_scan_titan`", "`bundle_ff87b71e`", "the dead Titan's interaction used (ours); a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: the world has 28 slice sets; the phases use three of them.",
  replay: "`phase_engineering_goto` begins at 21 s, `phase_engineering_get_cache` 44, `phase_dig_site_goto` 174, `phase_dig_site_kill_vex` 280, `phase_dig_site_scan` 384, `activity_complete` at about 409 s with 20 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s)",
  members: 55,
  openValues: "- 3 s: the pause before the end. Open value, ours.\n- The order of the squad groups, which trigger or monitor each waits for, that the antenna and the dead Titan are used and that the objectives wait on them, and the order of the dig site's phases are ours.\n",
  openList: "Open: everything about the order and the slices (the way to confirm it is a lab run); what the two engineering triggers and the dig site's volumes do; what completes the antenna and the scan in the real mission; the conditions of every trigger and monitor.",
  notWritten: [
    "The dialogue bundle and the music, the objectives' own incoming and completion lines beyond waiting on them, the action points and the nav points.",
    "The engineering door and its monitor, the leaving despawn trigger, the vex block and the dig site door objects, the two enemy objectives, the goblin and hydra actor rows and the clouds' members, the teleport point set, the 15 dynamic and five explosive objects, the cover point set.",
    "The firing areas and influencer sets, the squad groups (the rows list no children), the kill volumes and the globals.",
    COMMON_NOT_WRITTEN,
  ],
};

const RANGER_LOST = {
  world: "quest_scissors",
  title: "A Ranger Lost",
  activity: "265",
  spec: "scissors.mjs",
  classes: "the cutscene class, the interaction class and the objective classes",
  encCount: "one",
  startNote: `The world has 28 slice sets (a slice set 169 is added beside 168 for the opening: both are \`southern_tides\`); our world table starts the world in slice set 0 (\`ps4/fixtures/56578/scripts/activities.txt\`, activity 265: \`start=0\`, a stand-in) and the script starts in \`southern_tides\`, the region of slice set 169, whose state hash is the FNV-1 of \`phase_opening_cri\` (inferred: a state belongs to the mission phase it is named for). The one encounter bundle is served in slice set 104 (\`northern_tides\`) only. The world table is not changed in this change; with no capture, which slice set a party really starts in is not known.

${JOIN(2487, "Hunter")}`,
  provenance: `**The phases** are the five type-60 rows (\`phase_opening_cri\`, \`phase_northerntides_goto\`, \`phase_northerntides_track\`, \`phase_northerntides_kill\`, \`phase_northerntides_gate\`); the order is ours, inferred from their names (the export's row order is kill, goto, track, gate, opening; its objective rows are kill, ghost, tvo, goto). There is no end phase row: the last phase completes the activity (ours). **The objectives** are \`pf_obj_northerntides_goto\` (an incoming and a completion line and a trigger with no volume row, bound to the phase's \`northern_tides\` location), \`pf_obj_northerntides_tvo\` (a trigger with its volume), \`pf_obj_northerntides_kill\` and \`pf_obj_northerntides_ghost\` (an incoming and a completion line, no trigger); the opening phase has none.

**The squads** are the encounter bundle's (\`0xe33925e9\`, served in slice set 104: 17 squads, four of the steps and six ambush squads with their six clouds, the dead Ghost's interaction and one monitor with its volume) with the kill and gate phases. Which squad belongs to which step is inferred from the names: the last ambush squad waits for the monitor \`pm_ambush06_spawn\` of its own name. The order of the groups is ours. The world's second own bundle (\`0x0c9a43ed\`: six dialogue sequences, the music, two triggers with volumes and a monitor) is served in every slice set and is not written.`,
  names: "The phase bundle is the world's own name (`quest_scissors`: the FNV-1 of that name is the bundle's group id); no name was found for the encounter bundle, so it is a file named for its group id. The regions `southern_tides` and `northern_tides` are the FNV-1 names of the region hashes.",
  bundles: [
    ["`quest_scissors`", "`0x7f205ec1`", "the phase rows (type 60), the four objectives, the opening cinematic and the nav points (33 rows)"],
    ["(`0x0c9a43ed`)", "`0x0c9a43ed`", "six dialogue sequences, the music, two triggers with volumes and a monitor (14 rows); not written"],
    ["`bundle_e33925e9`", "`0xe33925e9`", "slice set 104: the Northern Tides, 17 squads, the dead Ghost's interaction, a monitor and kill volumes (75 rows)"],
  ],
  regionCheck: "The regions `southern_tides` (slice sets 168 and 169) and `northern_tides` (104) equal the region hashes of those slice sets.",
  orderLabel: "the phase names (not the export's row order)",
  phases: [
    ["1", "`phase_opening_cri`", "`southern_tides` (168 and 169; 169 is the start)", "none", "none", "ready; the opening cinematic `pf_135a_wil`"],
    ["2", "`phase_northerntides_goto`", "`northern_tides` (104)", "`pf_obj_northerntides_goto`", "none", "the objective's own trigger, bound to the `northern_tides` location (inferred)"],
    ["3", "`phase_northerntides_track`", "`northern_tides`", "`pf_obj_northerntides_tvo`", "none", "the objective's trigger and volume (inferred)"],
    ["4", "`phase_northerntides_kill`", "`northern_tides`", "`pf_obj_northerntides_kill`", "`bundle_e33925e9`", "the steps squads, the ambush in three groups, the last on its monitor (inferred)"],
    ["5", "`phase_northerntides_gate`", "`northern_tides`", "`pf_obj_northerntides_ghost`", "`bundle_e33925e9`", "the dead Ghost's interaction used (ours); a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: the world has 28 slice sets; the phases use two of them.",
  replay: "`phase_northerntides_goto` begins at 21 s, `phase_northerntides_track` 44, `phase_northerntides_kill` 66, `phase_northerntides_gate` 196, `activity_complete` at about 222 s with 10 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s)",
  members: 38,
  openValues: "- 3 s: the pause before the end. Open value, ours.\n- The order of the squad groups, which monitor the last ambush squad waits for, that the Ghost is used and that the objective waits on it are ours.\n",
  openList: "Open: everything about the order and the slices (the way to confirm it is a lab run); what the track and goto triggers do; what completes the gate in the real mission; the conditions of every trigger and monitor.",
  notWritten: [
    "The dialogue bundle and the second bundle's sequences and triggers, the music, the objectives' own incoming and completion lines beyond waiting on them, the nav points.",
    "The enemy objective and its side gate, the Vex warpgate prefab (a squad, its gate squad and an animated object), the guards fallback volume, the kill volumes, the clouds' members, the squad in slice set 168 (`0x2f79b0c7`).",
    "The firing areas and influencer sets, the squad groups (the rows list no children) and the globals.",
    COMMON_NOT_WRITTEN,
  ],
};

const KHVOSTOV = {
  world: "mission_memory",
  title: "A Khvostov Rising",
  activity: "458",
  spec: "memory.mjs",
  classes: "the objective classes",
  encCount: "four",
  startNote: "The world has 26 slice sets, each a region of its own (the four the phases use are `hangar`, 80, `graveyard`, 56, `breach`, 16 and `highway`, 88); our world table starts the world in slice set 0 (`ps4/fixtures/56578/scripts/activities.txt`, activity 458: `start=0`, a stand-in) and the script starts in `hangar`. Each encounter bundle is served in one slice set only. The world table is not changed in this change; with no capture, which slice set a party really starts in is not known.",
  provenance: `**The phases** are the five type-60 rows (\`phase_hinthangar\`, \`phase_hintgraveyard\`, \`phase_hintbreach\`, \`phase_combatbreach\`, \`phase_hinthighway\`); the order is ours, inferred from the names and the mission's story order (hangar, graveyard, breach, combat, highway); it is not the export's row order, which is hintgraveyard, combatbreach, hinthangar, hinthighway, hintbreach. \`phase_combatbreach\` is placed in \`breach\` (inferred from its rows). There is no end phase row: the last phase completes the activity (ours). **The objectives** are \`pobj_hinthangar\`; \`pobj_gotograveyard\`, \`pobj_chasecaptain\`; \`pobj_goto_breach\`, \`pobj_hintbreach\`; \`pobj_combatbreach\`, \`pobj_stashbreach\`; \`pobj_gotorail\` and \`pobj_storm_ketch\` (each with an incoming and a completion line and no trigger of its own). The export lists the highway's two as storm_ketch and gotorail; their order here (gotorail first) is read from their names and is ours.

**The squads** are the four encounter bundles' (one per region, each served in its own slice set only): \`0x82e0ce44\` (the hangar: five squads), \`0xdc87362c\` (the graveyard: ten squads), \`0xd04b35d2\` (the breach: 25 squads written) and \`0x3d46de1e\` (the highway: 17 squads and two player triggers with volumes). Which squad belongs to which step is inferred from the names; the phases' own triggers (\`pt_breach_*\`, \`pt_rail\`) and the highway bundle's (\`pt_dropship\`, \`pt_gangplank\`) are waited on for the steps that carry their names. The order of the groups is ours.`,
  names: "The phase bundle is the world's own name (`mission_memory`: the FNV-1 of that name is the bundle's group id); no name was found for the four encounter bundles, so each is a file named for its group id. The regions `hangar`, `graveyard`, `breach` and `highway` are the FNV-1 names of the region hashes.",
  bundles: [
    ["`mission_memory`", "`0xd1a3a8d1`", "the phase rows (type 60), the ten objectives, the objects, the sequences, the triggers and volumes (94 rows)"],
    ["(`0xf0e87875`)", "`0xf0e87875`", "the music (1 row); not written"],
    ["`bundle_82e0ce44`", "`0x82e0ce44`", "slice set 80: the hangar, 5 squads (29 rows)"],
    ["`bundle_dc87362c`", "`0xdc87362c`", "slice set 56: the graveyard, 10 squads (69 rows)"],
    ["`bundle_d04b35d2`", "`0xd04b35d2`", "slice set 16: the breach, the squads, the dropships and their path points (157 rows)"],
    ["`bundle_3d46de1e`", "`0x3d46de1e`", "slice set 88: the highway and the ketch, 17 squads, two triggers (94 rows)"],
  ],
  regionCheck: "The regions `hangar` (slice set 80), `graveyard` (56), `breach` (16) and `highway` (88) equal the region hashes of those slice sets.",
  orderLabel: "the phase names, the objectives' names and the mission's story order (not the export's row order)",
  phases: [
    ["1", "`phase_hinthangar`", "`hangar` (80, the start)", "`pobj_hinthangar`", "`bundle_82e0ce44`", "ready; the five hangar squads one after the other; the Ghost's pulse and the beacon (ours)"],
    ["2", "`phase_hintgraveyard`", "`graveyard` (56)", "`pobj_gotograveyard`, `pobj_chasecaptain`", "`bundle_dc87362c`", "the ruins, the street and the captain in groups (ours)"],
    ["3", "`phase_hintbreach`", "`breach` (16)", "`pobj_goto_breach`, `pobj_hintbreach`", "`bundle_d04b35d2`", "the room trigger; the blood and boss triggers (inferred); the fake boss and the servitors"],
    ["4", "`phase_combatbreach`", "`breach`", "`pobj_combatbreach`, `pobj_stashbreach`", "`bundle_d04b35d2`", "the ambush in four waves and the captain; the stash and its trigger (inferred)"],
    ["5", "`phase_hinthighway`", "`highway` (88)", "`pobj_gotorail`, `pobj_storm_ketch`", "`bundle_3d46de1e`", "the way to the rail and the rail trigger (inferred); the reinforcements and the ketch on their triggers (inferred); a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: the world has 26 slice sets; the phases use four of them.",
  replay: "`phase_hintgraveyard` begins at 106 s, `phase_hintbreach` 198, `phase_combatbreach` 265, `phase_hinthighway` 390, `activity_complete` at about 600 s with 30 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s)",
  members: 105,
  openValues: "- 3 s: the pause before the end. Open value, ours.\n- The order of the squad groups and of the highway's two objectives, which trigger each step waits for, that the stash and the Siva scan follow the steps written, are ours.\n",
  openList: "Open: everything about the order and the slices (the way to confirm it is a lab run); what the breach's three triggers, the stash trigger and the rail trigger do; the conditions of every trigger and monitor.",
  notWritten: [
    "The music bundle, the sequences of every phase (the Ghost's lines, the rail lean, the boss warnings), the objectives' own incoming and completion lines beyond waiting on them, the monitors and the nav points.",
    "The interactable objects of the hangar, the graveyard, the Siva scan and the rail, the highway barrier, the eleven Siva areas of denial, the enemy objectives, the captain's boss actor, the escape timer, the ketch door device, the nanite swarm hop-on, the pilots and the dropship path points, the two test squads and the two trickle respawn squads.",
    "The firing areas and influencer sets, the squad groups (the rows list no children) and the globals.",
    COMMON_NOT_WRITTEN,
  ],
};

const CAPTURE = `## What the capture backs

There is one live capture of this world (Xbox 360, build 51539, batch 2026-11b); it backs only the world's identity and its start slice (slice set 8: \`ps4/fixtures/56578/worlds/activities.tsv\`, \`start=8\`, source \`capture\`). No objective timeline was taken from it (Xbox 360 layouts do not decode with the 56578 schema, and none was tried): the order of the phases and objectives, the squad assignments and every wait below are inferred from the row names, the bundle structure and the slice sets, and the way to confirm them is a lab run.`;
const CAPTURE_LABEL = "The start slice is labelled capture (the world table's, from the live capture); nothing else is.";

const HELIUM = {
  world: "quest_helium",
  title: "Shadow Call",
  activity: "243",
  spec: "helium.mjs",
  classes: "the objective class",
  encCount: "one",
  capture: CAPTURE,
  captureLabel: CAPTURE_LABEL,
  startNote: "The world has 22 slice sets; the one phase is played in slice set 8, the capture's start slice, whose region hash (`0x69f9e3f6`) has no name we found, so the script writes the hash. The world table already starts the activity there.\n\nJoining it: the join rule was not read for this folder.",
  provenance: "**The phase** is the one type-60 row (`helium_ball_main_phase`) and its objective `helium_main_ball_objective` (rows: the objective, an incoming and a completion line, no trigger). The phase is the whole mission.\n\n**The squads** are the ball bundle's (`0x45b25feb`, served in slice set 8 only: 19 Taken and Hive squads, the two bosses among them). Which squad belongs to which floor and the order of the six groups are ours (inferred from the names); each group is placed once the one before is dead. None of the bundle's floor triggers is waited on, so the phase cannot stall on a trigger that never fires.",
  names: "The phase bundle is the world's own name (`quest_helium`: the FNV-1 of that name is the bundle's group id); no name was found for the encounter bundle, so it is a file named for its group id. The region of slice set 8 has no name we found: the script writes its hash.",
  bundles: [
    ["`quest_helium`", "`0x683d842a`", "the phase row (type 60), the objective, the gantry arm object and the marked-void hop-on (8 rows)"],
    ["(`0xbe7daf71`)", "`0xbe7daf71`", "three dialogue sequences (cdm_hel_*); not written"],
    ["`bundle_45b25feb`", "`0x45b25feb`", "slice set 8: the ball, 19 squads, the floor triggers and their volumes, firing areas (158 rows)"],
  ],
  regionCheck: "The region `0x69f9e3f6` is the region hash of slice set 8 (no name found).",
  orderLabel: "one phase, six squad groups in the order of the names",
  phases: [
    ["1", "`helium_ball_main_phase`", "`0x69f9e3f6` (8, the start)", "`helium_main_ball_objective`", "`bundle_45b25feb`", "ready; the six groups, each after the one before is dead (ours); a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: the world has 22 slice sets; the phase uses one of them.",
  replay: "`activity_complete` at about 130 s with 6 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s and logs no phase message)",
  members: 23,
  openValues: "- 3 s: the pause before the end. Open value, ours.\n- The groups of squads, their order and which squads are the bosses are ours.\n",
  openList: "Open: everything about the order and the groups (the way to confirm it is a lab run); what the floor triggers do; what completes the objective in the real mission.",
  notWritten: [
    "The dialogue bundle and the music, the objective's own incoming and completion lines beyond waiting on them.",
    "The gantry arm object, the marked-void hop-on, the bundle's chest and spawn objects, the Taken effect device, the Hive announce sequence, the floor triggers and volumes, the boss cell member, the seven wizard prefabs, the four thrall squad groups, the AI objective, the ball location, the action point and the kill volume.",
    "The public events the world's other slice sets serve, the firing areas and influencer sets and the globals.",
    COMMON_NOT_WRITTEN,
  ],
};

const KNOCK = {
  world: "quest_lithium",
  title: "Knock Knock",
  activity: "246",
  spec: "lithium.mjs",
  classes: "the three quest wave classes and the objective classes",
  encCount: "one",
  capture: CAPTURE,
  captureLabel: CAPTURE_LABEL,
  startNote: "The world has 29 slice sets. The first two phases are played in slice set 8, the capture's start slice (region hash `0x6d64aa42`, no name found: the script writes the hash); the third in `mesa` (112). Which region a goto phase is played in is not in the rows: ours.\n\nJoining it: the join rule was not read for this folder.",
  provenance: "**The phases** are the three type-60 rows (`lithium_rubicon_goto_phase`, `lithium_mesa_goto_phase`, `lithium_mesa_main_phase`); the order is ours, read from the names (the export lists them main, mesa goto, rubicon goto).\n\n**The squads** are the mesa bundle's (`0x75bb76f0`, served in slice set 112 only: the boss `sq_spider_boss` and four waves of the quest encounter, dotted rows `quest_encounter_*.<array>[i]`). The waves go one after the other and the boss is placed once the phase's boss trigger has fired or the waves are dead, whichever is first (ours). The rubicon bundle (slice set 160, its own encounter and boss) is not placed: no phase row names it.",
  names: "The phase bundle is the world's own name (`quest_lithium`: the FNV-1 of that name is the bundle's group id); no name was found for the mesa bundle, so it is a file named for its group id. The region `mesa` is the region hash of slice set 112; slice set 8's has no name we found.",
  bundles: [
    ["`quest_lithium`", "`0xe879375c`", "the phase rows (type 60), the three objectives, their triggers, volumes and nav points, the boss trigger and the mesa monitor (29 rows)"],
    ["(`0x525631ef`)", "`0x525631ef`", "five sequences (msm_lit_*); not written"],
    ["`bundle_75bb76f0`", "`0x75bb76f0`", "slice set 112: the mesa, the boss, four quest waves, spawners, dropships, door lock, firing areas (134 rows)"],
  ],
  regionCheck: "The region `mesa` equals the region hash of slice set 112, and `0x6d64aa42` that of slice set 8.",
  orderLabel: "the phase names (not the export's row order)",
  phases: [
    ["1", "`lithium_rubicon_goto_phase`", "`0x6d64aa42` (8, the start)", "`lithium_goto_rubicon_objective`", "none", "ready; the objective's trigger and volume (inferred)"],
    ["2", "`lithium_mesa_goto_phase`", "`0x6d64aa42` (8)", "`lithium_goto_mesa_objective`", "none", "the objective's trigger and volume (inferred)"],
    ["3", "`lithium_mesa_main_phase`", "`mesa` (112)", "`lithium_main_mesa_objective`", "`bundle_75bb76f0`", "the four waves in order, then the boss on `pt_boss_trig_phase` or the waves dead (ours); a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: the world has 29 slice sets; the phases use two of them.",
  replay: "`lithium_mesa_goto_phase` begins at 23 s, `lithium_mesa_main_phase` 46, `activity_complete` at about 93 s with 7 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s and logs no phase message)",
  members: 34,
  openValues: "- 3 s: the pause before the end. Open value, ours.\n- The order of the waves, the boss trigger's role and where the goto phases are played are ours.\n",
  openList: "Open: everything about the order and the slices (the way to confirm it is a lab run); what the two goto triggers and the boss trigger do; what completes the mesa in the real mission; whether the Rubicon encounter belongs to this mission.",
  notWritten: [
    "The sequences bundle and the music, the objectives' own incoming and completion lines beyond waiting on them, the nav points beyond announcing them.",
    "The rubicon bundle (slice set 160: its encounter, boss and shared prefab), the waves' spawner squads, the three dropship spawners, the door lock and its trigger, the AI objective, the mesa monitor, location and action point.",
    "The public events the world's other slice sets serve, the firing areas and influencer sets and the globals.",
    COMMON_NOT_WRITTEN,
  ],
};

const APOLLO = {
  world: "quest_apollo",
  title: "Tenebrous Tunnels",
  activity: "225",
  spec: "apollo.mjs",
  classes: "the warp gate class and the objective classes",
  encCount: "five",
  capture: CAPTURE,
  captureLabel: CAPTURE_LABEL,
  startNote: "The world has 29 slice sets, each a region of its own; the five the phases use are `transit` (192, the capture's start slice), `lobby` (96), `subway` (176), `catacombs` (32) and `uppergarden` (200). The world table already starts the activity in slice set 192.\n\nJoining it: the join rule was not read for this folder.",
  provenance: "**The phases** are the seven type-60 rows (`transit_phase`, `lobby_a_phase`, `lobby_b_phase`, `subway_phase`, `catacombs_phase`, `uppergarden_phase`, `uppergarden_scan_phase`); the order is ours, read from the names and the story's geography (the export lists them in no order). The four objectives' rows carry no phase prefix, so which phase announces which is ours: `track_taken_objective` in transit, `chase_shade_objective` in the catacombs, `kill_taken_objective` in the upper garden and `scan_gate_objective` in the scan.\n\n**The squads** are the five encounter bundles' (one per region, each served in its own slice set only): `0x4e9dfa65` (transit: three squads), `0xc9515940` (lobby: two encounters), `0xd2857cbb` (subway: ten squads), `0x19c643d9` (catacombs: the Shade and twelve chase squads) and `0xfa1c069f` (upper garden: the Shade, the boss, turrets, three waves and the warp gate's squad). The groups and their order are ours. Where a phase has a trigger, the wait is the trigger OR the phase's squads dead (ours), so no goto wait stalls on a trigger that never fires; the scan has no trigger or other evidence and is held for 10 s (open value, ours).",
  names: "The phase bundle is the world's own name (`quest_apollo`: the FNV-1 of that name is the bundle's group id); no name was found for the five encounter bundles, so each is a file named for its group id. The regions are named for the phase rows and equal the region hashes of their slice sets.",
  bundles: [
    ["`quest_apollo`", "`0x1364ecdd`", "the phase rows (type 60), the four objectives, the phase triggers and volumes, nav points and dialogue sequences (50 rows)"],
    ["`bundle_4e9dfa65`", "`0x4e9dfa65`", "slice set 192: transit, 3 squads (14 rows)"],
    ["`bundle_c9515940`", "`0xc9515940`", "slice set 96: lobby, 15 squads, a polyp, two triggers (75 rows)"],
    ["`bundle_d2857cbb`", "`0xd2857cbb`", "slice set 176: subway, 10 squads, a trigger (112 rows)"],
    ["`bundle_19c643d9`", "`0x19c643d9`", "slice set 32: catacombs, the Shade and 12 squads, six triggers (84 rows)"],
    ["`bundle_fa1c069f`", "`0xfa1c069f`", "slice set 200: upper garden, the Shade, the boss, turrets, three waves, the warp gate (91 rows)"],
  ],
  regionCheck: "The regions `transit` (192), `lobby` (96), `subway` (176), `catacombs` (32) and `uppergarden` (200) equal the region hashes of those slice sets.",
  orderLabel: "the phase names and the regions' geography",
  phases: [
    ["1", "`transit_phase`", "`transit` (192, the start)", "`track_taken_objective`", "`bundle_4e9dfa65`", "ready; the forward squads, then the rear squad; the trigger `lobby_trigger` or the squads dead"],
    ["2", "`lobby_a_phase`", "`lobby` (96)", "none", "`bundle_c9515940`", "the first encounter; `end_trigger` (bound to `end_volume`) or the squads dead"],
    ["3", "`lobby_b_phase`", "`lobby`", "none", "`bundle_c9515940`", "the second encounter; `subway_trigger` or the squads dead"],
    ["4", "`subway_phase`", "`subway` (176)", "none", "`bundle_d2857cbb`", "the lead thrall, primary and anchor, thrall squads; the two catacombs triggers or the squads dead"],
    ["5", "`catacombs_phase`", "`catacombs` (32)", "`chase_shade_objective`", "`bundle_19c643d9`", "the Shade and five chase groups, each after the one before is dead (ours)"],
    ["6", "`uppergarden_phase`", "`uppergarden` (200)", "`kill_taken_objective`", "`bundle_fa1c069f`", "the Shade and turrets, three waves, the boss"],
    ["7", "`uppergarden_scan_phase`", "`uppergarden`", "`scan_gate_objective`", "`bundle_fa1c069f`", "the warp gate's squad; a 10 s hold and a 3 s wait (open values, ours); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: the world has 29 slice sets; the phases use five of them.",
  replay: "`lobby_a_phase` begins at 23 s, `lobby_b_phase` 44, `subway_phase` 64, `catacombs_phase` 85, `uppergarden_phase` 193, `uppergarden_scan_phase` 279, `activity_complete` at about 294 s with 20 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s and logs no phase message)",
  members: 84,
  openValues: "- 10 s: the hold of the scan objective, whose end the rows do not give. Open value, ours.\n- 3 s: the pause before the end. Open value, ours.\n- The order and grouping of the squads, which objective belongs to which phase and what each trigger does are ours.\n",
  openList: "Open: everything about the order and the groups (the way to confirm it is a lab run); what completes the gate scan; the conditions of every trigger.",
  notWritten: [
    "The dialogue sequences and the music, the objectives' own incoming and completion lines beyond waiting on them, the nav points, the ghost link of the scan.",
    "The lobby's polyp, the Taken effect objects, the AI objectives, the squad groups and utility prefabs, the Shade's teleport points and trigger, the chase and thrall triggers, the kill volumes and the background blights.",
    "The public events the world's other slice sets serve, the firing areas and influencer sets and the globals.",
    COMMON_NOT_WRITTEN,
  ],
};

const NITROGEN = {
  world: "quest_nitrogen",
  title: "Blood in the Garden",
  activity: "253",
  spec: "nitrogen.mjs",
  classes: "the objective classes",
  encCount: "one",
  capture: CAPTURE,
  captureLabel: CAPTURE_LABEL,
  startNote: "The world has 29 slice sets; the goto phase is played in `uppergarden` (200, the capture's start slice: the world table already starts the activity there) and the main phase in `lowergarden` (104).\n\nJoining it: the join rule was not read for this folder.",
  provenance: "**The phases** are the two type-60 rows (`nitrogen_lower_garden_goto_phase`, `nitrogen_lower_garden_main_phase`); the order is ours, read from the names (the export lists the main phase first).\n\n**The squads** are the garden bundle's (`0x1e92ac86`, served in slice set 104 only: 25 praetorian, 25 vip and 25 goblin squads, five reinforce spawner squads and the final boss). Five waves of five of each kind, each after the one before is dead, then the boss, are ours. The goto phase has no squad or other evidence besides its trigger, so its wait is the trigger alone (it would stall in game if the trigger never fires).",
  names: "The phase bundle is the world's own name (`quest_nitrogen`: the FNV-1 of that name is the bundle's group id); no name was found for the encounter bundle, so it is a file named for its group id. The regions `uppergarden` and `lowergarden` equal the region hashes of slice sets 200 and 104.",
  bundles: [
    ["`quest_nitrogen`", "`0x12face9e`", "the two phase rows (type 60), the two objectives, the goto trigger, volume and nav point, kill volumes and the lower garden door (20 rows)"],
    ["`bundle_1e92ac86`", "`0x1e92ac86`", "slice set 104: the lower garden, 81 squads, the boss, the door, a monitor and firing areas (200 rows)"],
  ],
  regionCheck: "The regions `uppergarden` (slice set 200) and `lowergarden` (104) equal the region hashes of those slice sets.",
  orderLabel: "the phase names (not the export's row order)",
  phases: [
    ["1", "`nitrogen_lower_garden_goto_phase`", "`uppergarden` (200, the start)", "`nitrogen_goto_lower_garden_objective`", "none", "ready; the objective's trigger and volume (inferred)"],
    ["2", "`nitrogen_lower_garden_main_phase`", "`lowergarden` (104)", "`nitrogen_main_lower_garden_objective`", "`bundle_1e92ac86`", "five waves, then the boss (ours); a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: the world has 29 slice sets; the phases use two of them.",
  replay: "`nitrogen_lower_garden_main_phase` begins at 23 s, `activity_complete` at about 153 s with 7 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s and logs no phase message)",
  members: 92,
  openValues: "- 3 s: the pause before the end. Open value, ours.\n- The waves' size and order, and whether the vip squads are enemies, are ours.\n",
  openList: "Open: everything about the order and the waves (the way to confirm it is a lab run); what the goto trigger does.",
  notWritten: [
    "The music, the objectives' own incoming and completion lines beyond waiting on them, the nav point beyond announcing it.",
    "The squads' member rows, the lower garden monitor, teleport point and location, the AI objective, the squad groups (the rows list no children), the phase's action point and kill volumes, the lower garden door of the phase bundle.",
    "The public events the world's other slice sets serve, the firing areas and influencer sets and the globals.",
    COMMON_NOT_WRITTEN,
  ],
};

const SPARK = {
  world: "quest_paper",
  title: "A Spark in Shadow",
  activity: "258",
  spec: "paper.mjs",
  classes: "the cutscene class, the warp gate class and the objective classes",
  encCount: "two",
  startNote: "The world has 30 slice sets; the script starts in `lobby`, the region of slice set 97, whose state hash is the FNV-1 of `opening_cri_phase` (inferred: a state belongs to the mission phase it is named for). The world table starts the activity there (`ps4/fixtures/56578/scripts/activities.txt`, activity 258: `start=97`, source `first phase state`; it was slice set 0, a stand-in). The subway phases are played in `subway` (176).\n\nJoining it: the join rule was not read for this folder.",
  provenance: "**The phases** are the five type-60 rows (`opening_cri_phase`, `goto_lobby_phase`, `goto_subway_phase`, `subway_action_phase`, `subway_boss_phase`); the order is ours, read from the names (the export lists subway_action before goto_subway). The lobby fight is placed in the goto_subway phase because the phase's sequence is `_seq_disciples_spawn` (ours).\n\n**The squads** are the two encounter bundles' (`0x65f8d907`, served in slice set 96: the lobby's front and main squads; `0xd1806916`, served in 176: the subway's two encounters and a warp gate) and the boss's squads, which are rows of the phase bundle. Where a phase has a trigger, the wait is the trigger OR the phase's squads dead (ours), so no goto wait stalls on a trigger that never fires. The boss fight has no trigger wait: its squads are placed as the phase starts (ours).",
  names: "The phase bundle is the world's own name (`quest_paper`: the FNV-1 of that name is the bundle's group id); no name was found for the two encounter bundles, so each is a file named for its group id. The regions `lobby` and `subway` equal the region hashes of slice sets 96 and 97, and 176.",
  bundles: [
    ["`quest_paper`", "`0x941b9b76`", "the phase rows (type 60), the four objectives, the cinematic, the phase triggers, the boss's squads and arc objects (130 rows)"],
    ["`bundle_65f8d907`", "`0x65f8d907`", "slice set 96: the lobby, 21 squads, five monitors, firing areas (107 rows)"],
    ["`bundle_d1806916`", "`0xd1806916`", "slice set 176: the subway, 15 squads, a warp gate, three monitors (67 rows)"],
  ],
  regionCheck: "The regions `lobby` (slice sets 96 and 97) and `subway` (176) equal the region hashes of those slice sets.",
  orderLabel: "the phase names (not the export's row order)",
  phases: [
    ["1", "`opening_cri_phase`", "`lobby` (96 and 97; 97 is the start)", "none", "none", "ready; the opening cinematic `pf_135c_mag`"],
    ["2", "`goto_lobby_phase`", "`lobby`", "`pf_obj_goto_lobby`", "`bundle_65f8d907`", "the front squads; `pt_lobby` (bound to the lobby location) or the squads dead"],
    ["3", "`goto_subway_phase`", "`lobby`", "`pf_obj_goto_subway`", "`bundle_65f8d907`", "the main fight in groups; `pt_subway` (bound to the subway location) or the squads dead"],
    ["4", "`subway_action_phase`", "`subway` (176)", "`pf_obj_find_vekron`", "`bundle_d1806916`", "the two encounters and the warp gate; `pt_complete_subway_action_phase` (bound to its volume) or the squads dead"],
    ["5", "`subway_boss_phase`", "`subway`", "`pf_obj_kill_vekron`", "none (the phase's own rows)", "Vekron, his fodder, the minotaur and the clouds placed together; the boss's fall; a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: the world has 30 slice sets; the phases use two of them.",
  replay: "`goto_lobby_phase` begins at 21 s, `goto_subway_phase` 58, `subway_action_phase` 80, `subway_boss_phase` 103, `activity_complete` at about 148 s with 13 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s and logs no phase message)",
  members: 67,
  openValues: "- 3 s: the pause before the end. Open value, ours.\n- 30 s: how long the boss is waited on to stand before its fall is (the shared helper). Ours.\n- The order and grouping of the squads, which phase holds the lobby fight and what each trigger does are ours.\n",
  openList: "Open: everything about the order and the groups (the way to confirm it is a lab run); what the boss start trigger does; the conditions of every trigger.",
  notWritten: [
    "The music, the objectives' own incoming and completion lines beyond waiting on them, the phases' sequences and action points.",
    "The lobby's vex gate and arc effect objects, the AI objectives, the monitors and volumes of both bundles, the squad groups and pilots, the boss phase's arc objects, teleport checks and AI sequence, the invincible warp gate object and its filter.",
    "The public events the world's other slice sets serve, the firing areas and influencer sets and the globals.",
    COMMON_NOT_WRITTEN,
  ],
};

const FIREWALL = {
  world: "quest_radium",
  title: "The First Firewall",
  activity: "263",
  spec: "radium.mjs",
  classes: "the objective classes",
  encCount: "two",
  capture: CAPTURE,
  captureLabel: CAPTURE_LABEL,
  startNote: "The world has 22 slice sets; the first phase is played in slice set 88, the capture's start slice (region hash `0xe9d33edc`, no name found, so the script writes the hash; the world table already starts the activity there). The ball phase is played in `ball` (8) and the last in `rasputin` (136).\n\nJoining it: the join rule was not read for this folder.",
  provenance: "**The phases** are the three type-60 rows (`phase_radium_intro`, `phase_radium_main`, `phase_radium_boss`); the order is ours, read from the names and the objectives' (the export lists main, boss, intro).\n\n**The squads** are the two encounter bundles' (`0x8cde803a`, served in slice set 8: six squads of the ball; `0xc2348fd9`, served in 136: 36 minion squads in five waves a to e, and the doors). The groups and the waves' order are ours. The main phase's wait is its trigger OR the ball's squads dead (ours); the intro phase has no squad or other evidence, so its wait is the trigger alone (it would stall in game if the trigger never fires).",
  names: "No name was found for the phase bundle (group `0x869be095`; the root names it by the id) or for the two encounter bundles, so each encounter is a file named for its group id. The regions `ball` and `rasputin` equal the region hashes of slice sets 8 and 136.",
  bundles: [
    ["(`0x869be095`)", "`0x869be095`", "the phase rows (type 60), the three objectives, their triggers, volumes and nav points (27 rows)"],
    ["(`0x1a6154a3`)", "`0x1a6154a3`", "three music and light sequences, Rasputin's hall trigger and four volumes (9 rows); not written"],
    ["`bundle_8cde803a`", "`0x8cde803a`", "slice set 8: the ball, 6 squads, a monitor (21 rows)"],
    ["`bundle_c2348fd9`", "`0xc2348fd9`", "slice set 136: Rasputin, 36 minion squads, 14 spawner squads, doors, a console, nav points (187 rows)"],
  ],
  regionCheck: "The regions `ball` (slice set 8) and `rasputin` (136) equal the region hashes of those slice sets.",
  orderLabel: "the phase names and the objectives' names (not the export's row order)",
  phases: [
    ["1", "`phase_radium_intro`", "`0xe9d33edc` (88, the start)", "`sp_objective_goto_terminal`", "none", "ready; the objective's trigger and volume (inferred)"],
    ["2", "`phase_radium_main`", "`ball` (8)", "`sp_objective_goto`", "`bundle_8cde803a`", "the gantry and staging squads, then the ball's; the trigger or the squads dead"],
    ["3", "`phase_radium_boss`", "`rasputin` (136)", "`sp_objective_kill`", "`bundle_c2348fd9`", "five waves of minions (ours); a 3 s wait (open value, ours); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: the world has 22 slice sets; the phases use three of them.",
  replay: "`phase_radium_main` begins at 23 s, `phase_radium_boss` 46, `activity_complete` at about 156 s with 9 assist releases in that replay (the placeholder assist's own output; the first phase begins at 0 s and logs no phase message)",
  members: 62,
  openValues: "- 3 s: the pause before the end. Open value, ours.\n- The order of the phases and waves, and what the console and Rasputin's core do, are ours.\n",
  openList: "Open: everything about the order and the waves (the way to confirm it is a lab run); what the intro trigger does; what ends the real fight (the console is not written).",
  notWritten: [
    "The music and light sequences, the objectives' own incoming and completion lines beyond waiting on them, the nav points beyond announcing them.",
    "The squad members, the 14 spawner squads, the 15 spawn objects, the console and its filter, the core lights, the controls, the wizard, boss and ogre spawn objects, the Hive announce sequence, the monitors, triggers and volumes, the AI objectives and squad groups.",
    "The public events the world's other slice sets serve, the firing areas and influencer sets and the globals.",
    COMMON_NOT_WRITTEN,
  ],
};

export function readmesBatch14() {
  for (const m of [ROCK, RANGER_LOST, KHVOSTOV, HELIUM, KNOCK, APOLLO, NITROGEN, SPARK, FIREWALL]) write(path.join(OUT, m.world, "README.md"), readme(m));
}
