// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The READMEs of the sixth batch of story missions (The Coming War, Enemy of My Enemy, The Ruling House, Paradox).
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
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with \`D1_SCRIPTS_DIR_FOR=${world}=<this folder>\`. It is written the way the strikes were (#506,
\`tools/script-host/tools/strike-gen\`) and the way the other story missions were (#515, #519); the generator is \`tools/script-host/tools/story-gen\` (\`${m.spec}\`).

Offline results only: the replay below is a unit test (\`tools/script-host/test/story_batch6.test.mjs\`) on the content export, with no emulator, no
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

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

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
- 30 s: how long a boss's \`is_alive()\` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.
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
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch6.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
\`\`\`

The compile tests need only BullShcript; the replays skip, saying so, without \`D1_BUNDLES_DIR\`.
`;
}

const WAR = {
  world: "mission_darksnow",
  title: "The Coming War",
  activity: 235,
  spec: "darksnow.mjs",
  extraClass: "the cutscene",
  encLayout: "| `es/mission_darksnow/mission_darksnow/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |\n",
  provenance: `**The start slice is \`capture\`: slice set 25** (\`stronghold\`), which matches the fixture.

**The slice sequence is \`capture\`:** one run of the live capture shows 25, 24, 8, 0 and, once the activity is complete, 1 (\`stronghold\` is slice sets 24 and 25, \`base\` 8, \`airfield\` 0 and 1). The objective order in that run is \`capture\`: the enter-base objective in 24; the investigate-base objective in 24 and then 8; the kill-the-Taken objective in 8 (the reveal trigger crossing just before it); the airfield goto in 8 and then 0; the exfil in 0; then the activity completes. One cinematic plays in slice 25 before the first objective and one after completion; which cinematic each is is not observed.

**The phase order is \`capture\` where objectives show it, and the type-60 order of the phase rows (intro, stronghold, enter base, reveal, airfield goto, exfil) agrees with it.** The outro phase (\`outro_cine_airfield_phase\`) is **inferred**: that run shows the activity complete before the outro cinematic, so the script completes the activity as the outro starts and plays the cinematic after (the cinematic's identity is inferred from the phase's name). The opening cinematic's phase (\`intro_cine_stronghold_phase\`) is likewise inferred from its name and its place in the type-60 order.

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The stronghold's two squads (the back anchor, the running Cabal) in slice 24; the base's squads in the order that run shows them after slice 8 is entered (the visage and psion squads, the Taken knight, the door phalanx, hall and playfight squads, the hall phalanxes and anchors), split by us into three groups; the airfield's squads after slice 0 is entered, in four groups in that order. The trip-mine objective never activates in that run and is not scripted.`,
  names: "The world's group id (`0x36d8d7e5` in the world table) is not a bundle of this export; no name was found for any of the mission's bundles, so the root names the phase bundle by its group id and each encounter is a file named for its group id. `0x1702136e` holds the dialogue and music sequences (34 rows) and is not written.",
  bundles: [
    ["`0xc07cc82c`", "`0xc07cc82c`", "the seven phase rows (type 60), their objectives, triggers and volumes (60 rows; no name found)"],
    ["`bundle_b38f4748`", "`0xb38f4748`", "the stronghold: its squads, the crashed-ship objects and sequences (109 rows)"],
    ["`bundle_0e747941`", "`0x0e747941`", "the base: the psion, knight, hall and playfight squads, the lures, the portals (198 rows)"],
    ["`bundle_15823806`", "`0x15823806`", "the airfield: the elevator, bridge and playfight squads, the carrier prefab (145 rows)"],
  ],
  regionCheck: "The regions `airfield` (0 and 1, one hash for both), `base` 8 and `stronghold` (24 and 25, one hash for both) each equal the region hash of those slice sets.",
  orderLabel: "`capture` except the two cinematic phases, which are inferred (above)",
  phases: [
    ["1", "`intro_cine_stronghold_phase`", "`stronghold` (25, the start)", "none", "none", "ready; the opening cinematic (inferred)"],
    ["2", "`kill_cabal_stronghold_phase`", "`stronghold` (24)", "enter the base (goto)", "`bundle_b38f4748`", "the two stronghold squads, then the trigger"],
    ["3", "`enter_base_phase`", "`stronghold` (24, then 8)", "investigate the base (goto)", "`bundle_0e747941`", "the two lures, then the trigger. A lure (`specops_base_lures`) floats at its place and flees as somebody is inside its own volume: the first one's positions 0 and 1 and the second one's 0 are recorded, the volumes are content, the second one's 1, the moment they appear and the 3.5 s until they are taken away are ours"],
    ["4", "`taken_reveal_base_phase`", "`base` (8)", "kill the Taken", "`bundle_0e747941`", "the reveal trigger, then the visage of Oryx (first in the capture; that he comes 10 s before the others is ours, nothing waits on him and how he leaves is not written), then the knight and the four psion squads, done once the knight is dead (ours; the knight is a named boss with a health bar, Syrok, Word of Oryx, and the step ends when it dies: footage of the original, order and presence only. It is never carried on)"],
    ["5", "`goto_airfield_phase`", "`base` (8, then 0)", "goto the airfield", "`bundle_0e747941`", "the hall squads, phalanxes and anchors, then the trigger (the capture crosses the next phase's fly-in trigger about 6 s before this one; the phase arms its trigger as it starts and a fire within the 10 s before that still counts (an older one is forgotten), so either order works)"],
    ["6", "`exfil_airfield_phase`", "`airfield` (0)", "exfil (goto)", "`bundle_15823806`", "the four airfield groups; the fly-in trigger (the capture crosses it first, before the goto trigger of the previous phase) and the exfil trigger; the party's ship (`ci_159_sep_entry`) flies in at the fly-in trigger; nothing waits on a squad"],
    ["7", "`outro_cine_airfield_phase`", "`airfield` (0 and 1)", "none", "none", "`set_activity_complete()`, the outro cinematic (inferred), the lifetime's `end_game()`, at once"],
  ],
  regionNote: "Regions: a phase's region is the slice its first objective is served in in that run (the cinematic phases take the slice they play in).",
  replay: "`kill_cabal_stronghold_phase` begins at 21 s, `enter_base_phase` 44, `taken_reveal_base_phase` 66, `goto_airfield_phase` 110, `exfil_airfield_phase` 133, `outro_cine_airfield_phase` 178, `activity_complete` at 178 s with 9 assists (the first phase begins at 0 s)",
  members: 108,
  openValues: "- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). A wait on a trigger or a health reading that could hang is capped (the caps are ours). Not seen in game yet.\n- The three lines on the way to the investigate objective (`phm_dks_990_070`, `_090`, `_100`) are stopped as it ends, as in one recording. In the content each is held back (its mode is \"postpone\") until a player is in the volume of its name, and the client checks no age for such a line (read from the 56578 client's code): left on, one that was missed could be said in the middle of the Taken reveal, which is fought in the same room. Ours: the stop of `_100`, whose place is at the door, waits 3.4 s more, its length, so that it does not cut the line. Not heard in game.\n- `phm_dks_990_050` is started when the goto to the base comes up, not when it is done as in the recording: ours. In the content the client holds it back (\"postpone\") until a player is in the volume of its name, at the end of the stronghold right before that goto's own. Its recorded stop, as the goto is done, is not written: it could cut the line. That a held line waits for its place is inferred, and it was not heard in game.\n- Which squads each objective counts, and that the knight squad is what the kill objective counts, are ours.\n",
  openList: "Open: which cinematic each of the two is; the trip-mine objective (never activates in that run); the conditions of the triggers; when the original starts and ends the ship's scene (`ci_159_sep_entry`: what it shows is content, its start at the fly-in trigger is inferred from the names, its end as the outro's film begins is ours); the wipe-players hop-on (never used).",
  notWritten: [
    "The dialogue and music sequences (`0x1702136e`) and the objectives' own incoming and completion lines beyond waiting on them.",
    "The phase bundle's two ghost links, the cinematic `ci_154a_sto`, the trip-mine objective and its mine object and nav point, the wipe-players hop-on, the return-to-orbit overrides, the nav points.",
    "The stronghold's other squads (mid, anchor, ledge, below-ledge, dropship, scare tactics, crawlers), its objects, sequences, triggers, command scripts and firing areas.",
    "The base's ambush, back-hall, portal and casualty squads, its strobes (light objects of the lures' prefab) and its doors; the airfield's interior and second bridge psion squads, its blight and carrier prefabs and its doors.",
    "The squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

const ENEMY = {
  world: "mission_omen",
  title: "Enemy of My Enemy",
  activity: 254,
  spec: "omen.mjs",
  extraClass: "no other class",
  encLayout: "| `es/mission_omen/mission_omen/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |\n",
  provenance: `**The start slice is \`capture\`: slice set 8**, which matches the fixture. It is a slice whose region name was not found, so the script writes its region hash \`0x2C0A62EE\`.

**The slice sequence is \`capture\`:** one run of the live capture shows 8, 96, 152 (\`hold\` is 96, \`wall\` 152). The objective order in that run is \`capture\`: weaken the Cabal and enter the ship in 8; use the computer in 8 and then 96; the goto to the Wall in 96 and then 152; scout the wall, scout the rupture, scan the first statue and scan the other statues in 152; approach, contain and enter the rupture in 152; defeat the gatekeeper in 152; then the activity completes. The activate-rupture phase's own approach, contain and enter objectives never activate in that run and are not scripted. The type-60 order of the phase rows in that run is \`capture\`.

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The Cabal ship's squads in the order that run shows them (the initial Cabal and Hive squads, the thralls, the drop troops, the dropship, the reinforcements, then the miniboss and advance fodder); the hold's squads, served on the entry to 96; the Wall's squads, served on the entry to 152, in the order that run shows them, split by us over the four objective groups. The boss fodder squads are read as the six \`_sq_hive_boss_fodder_*\` squads that do not name a Taken thrall (open).

**The doors and the gateway are ordered as one run of the live capture orders them;** where this script has no event of its own for an order (the stern door, the bow door's opening) the moment is inferred and the script says so. Closing orders on anything that blocks the way are not written, so that nobody is shut out. Most are device rows (type 22), sent only with \`D1_AH_SCRIPTS_DEVICE_ROWS=1\`.`,
  names: "The phase bundle is the world's own name; no name was found for the three squad bundles of the visited slices, so each is a file named for its group id. `0x9368148a` holds the mission's dialogue and music sequences (26 rows) and is not written; the bundles of the slices the party never visits (`0x9e35e180`, `0x92fe2532`, `0x7be54fcf`, `0x307f4d66`, `0xf5e6b957`, `0xe617722b`, `0xe57d6be6` and the ones beside them) are not used. `0x3fb99687`, served in 152, holds the bow door.",
  bundles: [
    ["`mission_omen`", "`0xc4a08a41`", "the six phase rows (type 60), their objectives, triggers and volumes (128 rows)"],
    ["`bundle_66bd8c9f`", "`0x66bd8c9f`", "the Cabal ship: the Cabal and Hive squads, the dropship, the hop-ons (94 rows)"],
    ["`bundle_1c988963`", "`0x1c988963`", "the hold: the front, mid and final room squads, the terminal (80 rows)"],
    ["`bundle_14d44d70`", "`0x14d44d70`", "the Wall: the Rocksteady, the Hive squads, the statues, the echo boss, the gateway (298 rows)"],
    ["`bundle_3fb99687`", "`0x3fb99687`", "the bow door (6 rows)"],
  ],
  regionCheck: "The regions `hold` 96 and `wall` 152 each equal the region hash of that slice set, and `0x2C0A62EE` is that of slice set 8 (a slice whose name was not found).",
  orderLabel: "`capture`",
  phases: [
    ["1", "`goto_hold_phase`", "`0x2C0A62EE` (8, the start)", "weaken the Cabal, enter the ship", "`bundle_66bd8c9f`", "ready; the ship fight until the four initial Cabal squads are dead (ours), then the miniboss; the start-next-phase trigger"],
    ["2", "`use_hold_computer_phase`", "`0x2C0A62EE` (8, then 96)", "use the computer", "`bundle_1c988963`", "the hold's squads, done once they are dead (ours)"],
    ["3", "`goto_wall_phase`", "`hold` (96, then 152)", "goto the wall", "none", "the wall monitor's count; three triggers declared"],
    ["4", "`activate_rupture_phase`", "`wall` (152)", "scout the wall, scout the rupture, scan the first statue, scan the other statues", "`bundle_14d44d70`", "the wall squads; the entry and retreat triggers; the statue trigger; a wait (open value, ours)"],
    ["5", "`contain_rupture_phase`", "`wall` (152)", "approach, contain, enter the rupture", "`bundle_14d44d70`", "the gate trigger; the portal thralls, done once dead (ours); the enter trigger"],
    ["6", "`kill_gatekeeper_phase`", "`wall` (152)", "defeat the gatekeeper", "`bundle_14d44d70`", "the echo and the boss fodder, done once the echo is dead (ours); the echo's entrance performance (the content's key 0xD6EA3EF0, `boss_performance`); `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice its first objective is served in in that run.",
  replay: "`use_hold_computer_phase` begins at 46 s, `goto_wall_phase` 70, `activate_rupture_phase` 93, `contain_rupture_phase` 175, `kill_gatekeeper_phase` 246, `activity_complete` at about 272 s with 11 assists (the first phase begins at 0 s)",
  members: 119,
  openValues: "- 300 s: the longest wait for the scan of the terminal and of each statue, so that a scan the game never reports does not stop the mission. Open value, placeholder of ours.\n- 3 s: the wait before the activity completes. Open value, ours.\n- Which squads each objective counts, which trigger ends which objective (read from the row names) and that the echo is the gatekeeper are ours.\n- The two lines on the Cabal ship: `_seq_enter_cabal_ship` as its door is reached, `_seq_scan_cabal_terminal` once the terminal is scanned. The recording shows the rows starting; which moment each belongs to is inferred from the transcript (destinypedia) and the rows' lengths.\n",
  openList: "Open: what weakens the Cabal; what using the computer is; the three never-active objectives of the activate-rupture phase; the wall trigger and the Rocksteady's death trigger (no volume row); the open-breech-door trigger and the phase's other rows with no phase prefix; the conditions of every trigger.",
  notWritten: [
    "The dialogue and music sequences (`0x9368148a`) and the objectives' own incoming and completion lines beyond waiting on them. The Wall bundle's own sequence row `seq_rupture_denial` (name hash 1986483010, in the content export) is not cued either: a recording of the original has the row, but no step of ours is its moment, so the scripts never play it.",
    "The hold-to-breach and hold-to-wall door devices, the taken lure object and device, the music score, the nav points and action points, the open-breech-door trigger and volume (no phase prefix).",
    "The ship's second-tier squads (`_t2`), the rearguard phalanx, the invulnerability and half-damage hop-ons and filters, the dropship's command scripts.",
    "The hold's front-room psions and nook fodder, the mid room's catwalk anchor, the room triggers.",
    "The Wall's gateway prefab's other objects (its device and object are written, and the push volumes a recording of the original has from the moment the wall's area loads: `_o_gateway_push_1`, `_o_gateway_push_2` and `_o_gateway_extended_push[0..3]`), the blight objects, the explosive thrall and the other Taken thralls, the cheese punish squads other than the one under the portal, the boss knights, the second-tier squads, the wall trigger, the Rocksteady's death trigger, the thrall trackers and the portal anchors' spawn information.",
    "The squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

const HOUSE = {
  world: "mission_pact",
  title: "The Ruling House",
  activity: 216,
  spec: "pact.mjs",
  extraClass: "no other class",
  encLayout: "| `es/mission_pact/mission_pact/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for any) |\n",
  provenance: `**The start slice is \`capture\`: slice set 120** (\`hive_shore\`), which matches the fixture.

**The slice sequence is \`capture\`:** one run of the live capture shows 120, 152, 160 and 32 (\`hive_shore\` is 120, \`refinery\` 152, \`command\` 32). Slice 160 is a transit slice whose content comes from a public host and is not written. The objective order in that run is \`capture\`: the two shore objectives in 120; the refinery objective in 152; the first command objective in 152 and again in 32; the kill objective in 32; then the activity completes. The phase's other objectives (\`obj_m7_o2a\`, \`obj_m7_o3a\`) never activate in that run and are not scripted. The type-60 order of the phase rows (shore, refinery, command, boss) is \`capture\`; the last phase (\`phase_command_end\`) is **inferred** (it has no row but its own).

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The shore's squads in the order that run shows them (the Hive entrance thrall, then the cave squads); the refinery's eight; the command centre's rooms, then the adds and the three bosses in the order that run shows them. The three bosses are read as the kill objective.

**The refinery's servitor and the lines of the two servitors.** That run does not show the refinery's \`sq_fallen_servitor\` change, but the content has it with a spawn trigger of its own (\`pt_servitor_spawn\`), so it is placed there; that the trigger places it is inferred from its name. Ours: it also comes once the rest of the refinery's fight is over, and no objective waits on it. A recording of the original starts or stops most of the mission's lines as a \`sq_fallen_servitor\` falls, some 0.7 s and some 1.7 or 2.1 s after. Three bundles have a squad of that name. The first group is read as the shore's servitor and the second as the refinery's (inferred): the content ties \`servitor_a_done_dialog\` to the area \`hive_shore\` and \`servitor_b_done_dialog\` to \`refinery\`. The other lines each have a volume of their own on the way, and the client holds a started line back until a player is in it (read from the content's mode, not seen in game).`,
  names: "The phase bundle is the world's own name; no name was found for the three encounter bundles of the visited slices, so each is a file named for its group id. The unvisited slices' bundles (for example `0x51f665ba`) are not used. One squad of the shore (`sq_hive_entrance_thrall01`) cannot be placed with `place()` in the offline host (see below).",
  bundles: [
    ["`mission_pact`", "`0x0f0a7e94`", "the five phase rows (type 60), their objectives, triggers and volumes, the dialogue rows (100 rows)"],
    ["`bundle_99f4fbfa`", "`0x99f4fbfa`", "the hive shore: the Fallen and Hive squads of the road, the entrance and the cave (103 rows)"],
    ["`bundle_61b048de`", "`0x61b048de`", "the refinery: the Fallen and Hive strikes, pods, runners and guards (57 rows)"],
    ["`bundle_66c01eb9`", "`0x66c01eb9`", "the command centre: the rooms, the adds, the three captains (205 rows)"],
  ],
  regionCheck: "The regions `command` 32, `hive_shore` 120 and `refinery` 152 each equal the region hash of that slice set.",
  orderLabel: "`capture` except the last phase, which is inferred (above)",
  phases: [
    ["1", "`phase_hive_shore`", "`hive_shore` (120, the start)", "o1a (goto), o1b", "`bundle_99f4fbfa`", "ready; the entrance thrall, the trigger; the cave squads, done once dead (ours)"],
    ["2", "`phase_refinery`", "`refinery` (152)", "o2b", "`bundle_61b048de`", "the refinery squads, done once dead (ours)"],
    ["3", "`phase_command`", "`refinery` (152, then 32)", "o3b (goto)", "`bundle_66c01eb9`", "the rooms, done once dead (ours); then the trigger"],
    ["4", "`phase_command_boss`", "`command` (32)", "kill generic", "`bundle_66c01eb9`", "the adds and bosses in the order one run of the live capture shows, done once the three bosses are dead (ours)"],
    ["5", "`phase_command_end`", "`command` (32)", "none (inferred)", "none", "a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice its first objective is served in in that run.",
  replay: "`phase_refinery` begins at 46 s, `phase_command` 70, `phase_command_boss` 115, `phase_command_end` 140, `activity_complete` at about 143 s with 6 assists (the first phase begins at 0 s)",
  members: 88,
  openValues: "- 3 s: the wait before the activity completes. Open value, ours.\n- Which squads each objective counts and that the three bosses are what the kill objective counts are ours.\n- `sq_hive_entrance_thrall01` is put down with `respawn()`: its `place()` fails in the offline host with \"Attempt to call a table value\" (every other squad of the bundle places; `respawn()` puts the same bodies down). Open: why; the script says so.\n\n- Open (live capture, 51539): the last two cave squads (`sq_fallen_cave04a`, then `sq_fallen_cave04b`) change about 33 s after the first cave squads and 7 to 9 s before the client reports `pt_fallen_cave_04_spawn`, so that trigger is not what places them; what does is not known. They are placed with the other cave squads (no trigger gate, no timer guessed).",
  openList: "Open: what the two shore objectives complete on; what the triggers gate; the squad whose `place()` fails offline; the dialogue and cue sequences; the transit slice's content.",
  notWritten: [
    "The dialogue and music of the phase bundle beyond the recorded cues (`tools/script-host/tools/strike-gen/sequences.tsv`) and the objectives' own incoming and completion lines beyond waiting on them.",
    "The fallback and transition volumes, the action points, the per-phase globals, the nav points.",
    "The shore's Fallen pike guards, dropship and entrance squads, the Hive road, entrance front and back squads, the shrieker and cave 01 squads, the despawn monitors and control point sets.",
    "The refinery's runner monitors.",
    "The command centre's second-tier squads (`sq_t2_*`), the sword vandals, the ammo adds, the wave announce sequences, the monitors, the flee performances, the kill volumes.",
    "The squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

const PARADOX = {
  world: "mission_paradox",
  title: "Paradox",
  activity: 259,
  spec: "paradox.mjs",
  extraClass: "the objective class for rows with no phase prefix",
  encLayout: "| `es/mission_paradox/mission_paradox/bundle_*.es` | one file per encounter bundle, named for its group id (no name found for either) |\n",
  provenance: `**The start slice is \`capture\`: slice set 224**, which matches the fixture. It is a slice whose region name was not found, so the script writes its region hash \`0x4623E38F\`. The world is shared by activity 259 and its secret variant, activity 260; this script is the 259 path.

**The slice sequence is \`capture\`:** one run of the live capture shows 224, 16, 128, 136 (\`baby_ruins\` is 16, \`raid_bridge\` 128, \`raid_pit\` 136). The objective order in that run is \`capture\`: open the vault, then explore the vault (224, the second until 128); destroy the Taken (128); kill the boss and scan the remains (136); then the activity completes. The phase triggers show the phase order: the baby ruins trigger on entering 16, the destination trigger, the bridge's gate trigger, the pit trigger on entering 136. The secret objective and the secret chest objective are reached only in the secret variant (slice 144) and are not scripted (open, with that evidence).

**Phases without an observable objective are inferred.** The chase (\`pit_chase_phase\`), boss (\`pit_boss_phase\`), scan (\`pit_scan_phase\`) and buffer phases are placed from the type-60 order and their names (the chase from the wave-4 chase trigger, the boss and scan from their objectives); the buffer phase has nothing observable and ends the activity by our choice. The two throne phases are the secret variant's and are not scripted.

**The five story objectives' rows carry no phase prefix** (\`open_vault_objective._player_objective\`, not \`<phase>.open_vault_objective...\`): they belong to no phase by name. The script declares each in a phase file (the vault objectives in the first phase, the others in the phase their names say) and the host binds a phase member under the phase's name and then bare; the placement is ours.

**The squads are the ones one run of the live capture shows change; which phase and objective each belongs to is ours.** The bridge's six steps in the order that run shows them, placed one step at a time; the pit's squads in the order that run shows them. The squads of the vault's and the baby ruins' bundles never change in that run and are not placed. The vault's bundle is written for its gate trigger alone: that it finishes the first objective is inferred from the row names (reaching the baby ruins finishes it too, and the vault's gate is opened then), and the scan listens for an interaction carrying the ghost link's row name (inferred, not seen; \`D1_AH_SCRIPTS_INTERACTABLE\` on).`,
  names: "The phase bundle is the world's own name; no name was found for the three encounter bundles of the visited slices, so each is a file named for its group id. The secret variant's bundle (`0xed748528`, slice 144) and the bundles of the other slices are not used.",
  bundles: [
    ["`mission_paradox`", "`0x36f21793`", "the phase rows (type 60), their objectives, triggers and volumes, the dialogue rows (96 rows)"],
    ["`bundle_795379bc`", "`0x795379bc`", "the vault: its gate trigger"],
    ["`bundle_f93d2241`", "`0xf93d2241`", "the bridge: the three waves and the blight spawners (178 rows)"],
    ["`bundle_f9440ab9`", "`0xf9440ab9`", "the pit: the boss, the four waves, the shield generators (129 rows)"],
  ],
  regionCheck: "The regions `baby_ruins` 16, `raid_bridge` 128 and `raid_pit` 136 each equal the region hash of that slice set, and `0x4623E38F` is that of slice set 224 (a slice whose name was not found).",
  orderLabel: "`capture` for the first four phases, inferred for the rest (above)",
  phases: [
    ["1", "`goto_baby_ruins_phase`", "`0x4623E38F` (224, the start)", "open the vault, explore the vault", "`bundle_795379bc`", "ready; the gate trigger (inferred) or the baby ruins trigger; then the baby ruins trigger"],
    ["2", "`goto_bridge_phase`", "`baby_ruins` (16)", "none", "none", "the destination trigger"],
    ["3", "`bridge_phase`", "`raid_bridge` (128)", "destroy the Taken", "`bundle_f93d2241`", "the six wave steps one at a time (ours); the gate trigger"],
    ["4", "`goto_pit_phase`", "`raid_bridge` (128)", "none", "none", "the pit trigger"],
    ["5", "`pit_chase_phase`", "`raid_pit` (136)", "none (inferred)", "`bundle_f9440ab9`", "starts the waves 1 to 3 one at a time (ours), then wave 4 at the chase trigger; ends as the boss is there"],
    ["6", "`pit_boss_phase`", "`raid_pit` (136)", "kill the boss (inferred place)", "`bundle_f9440ab9`", "done once the waves and the boss squad are dead (ours)"],
    ["7", "`pit_scan_phase`", "`raid_pit` (136)", "scan the remains (inferred place)", "none", "the ghost link's scan (seen in a lab game), or 300 s (open value, ours)"],
    ["8", "`throne_secret_phase`", "`raid_pit` (136)", "the secret objective, in activity 260 only", "`bundle_ed748528`", "ends at once unless all three Ghosts are found; the throne's trigger, then its waves"],
    ["9", "`throne_chest_phase`", "`raid_pit` (136)", "the secret chest objective, in activity 260 only", "`bundle_ed748528`", "ends at once likewise; the chest opened, or 180 s (open value, ours)"],
    ["10", "`buffer_phase`", "`raid_pit` (136)", "none (inferred)", "none", "a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice the phase is entered in in that run.",
  replay: "`goto_bridge_phase` begins at 45 s, `bridge_phase` 66, `goto_pit_phase` 215, `pit_chase_phase` 237, `pit_boss_phase` 379, `pit_scan_phase` 382, `buffer_phase` 444, `activity_complete` at about 447 s with 18 assists (the first phase begins at 0 s)",
  members: 77,
  openValues: "- 300 s: how long the scan of the remains waits for a Ghost before it finishes anyway. Open value, placeholder of ours.\n- 3 s: the wait before the activity completes. Open value, ours.\n- That the bridge's waves and the pit's waves are sequential, which phase holds each wave, and that the boss squad is what the kill objective counts are ours.\n",
  openList: "Open: whether the vault's gate trigger is what opens the vault; whether the client shows and reports the ghost link; whether the secret path plays as written (activity 260; not yet seen in a game); the pit floor trigger (no phase prefix); the conditions of every trigger; the cinematics; the buffer phase.",
  notWritten: [
    "The dialogue and music sequences beyond the recorded cues (`tools/script-host/tools/strike-gen/sequences.tsv`), the objectives' own incoming and completion lines beyond waiting on them.",
    "The pit floor trigger.",
    "The bridge's blight spawners and spawn points, the blocker and blight objects, the monitor, the volumes and the AI objective (the vault's gate, the bridge door, the Taken area effect and the pit's door are ordered; the device rows need D1_AH_SCRIPTS_DEVICE_ROWS=1); the vault's squads and gate performance (`0x795379bc`) and the baby ruins' squad (`0xa83a643e`).",
    "The pit's wave 2 to 4 boss and spawn squads, the detain applicator, the weakness hop-on, the blight spawners, the boss performance, look trigger and chase points, the AI objective.",
    "The squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

export function readmesBatch6() {
  for (const m of [WAR, ENEMY, HOUSE, PARADOX]) write(path.join(OUT, m.world, "README.md"), readme(m));
}
