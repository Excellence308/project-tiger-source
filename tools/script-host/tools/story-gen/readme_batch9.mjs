// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The READMEs of the ninth batch of story missions (Restoration, Fist of Crota, The Silent Fang, Wolves' Gambit).
// The replay figures are the test's own output (offline, script seconds).
import path from "node:path";
import { OUT, write } from "../strike-gen/lib.mjs";

const HEAD = "<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->\n<!-- SPDX-License-Identifier: GPL-2.0-or-later -->\n";
const TABLE = (head, rows) => `| ${head.join(" | ")} |\n|${head.map(() => "---").join("|")}|\n${rows.map((r) => `| ${r.join(" | ")} |`).join("\n")}\n`;
const LIST = (items) => items.map((x) => `- ${x}`).join("\n");
const COMMON_NOT_WRITTEN = "Checkpoints and rewards: not in the rows.";
const VALUES_COMMON = "- 15 s: how long an objective's incoming and completion lines may hold it (`*_objective*.esu`, `*_goto*.esu`). Open value, placeholder of ours.\n- 30 s: how long a boss's `is_alive()` is waited on before its death is (so a boss killed before it is seen standing does not hang a phase). Ours.\n";
const EXPORT_NOTE = "The squad and object rows the scripts place are rows of the 56578 export; every one of them is served in that run by the mission host unless a row below says a public instance served it.";

function readme(m) {
  const { world, title, activity } = m;
  return `${HEAD}# ${world}: the project's own ${title} script (build 56578)

BullShcript source for the story mission ${title} (world \`${world}\`; activity ${activity} and the activities that name the same world). It is **ours**: written for this
project from the rows of the content export, with its start slice, phase and objective order and slice sequence taken from one run of the live capture (Xbox 360, build 51539) of this
same world. It is not Bungie's script: the repo holds no script for this world. The activity host starts it with its own start-only
stub otherwise. It is the mission's own folder: load it with \`D1_SCRIPTS_DIR_FOR=${world}=<this folder>\`. It is written the way the strikes were (#506,
\`tools/script-host/tools/strike-gen\`) and the way the other story missions were (#515, #519); the generator is \`tools/script-host/tools/story-gen\` (\`${m.spec}\`).

Offline results only: the replay below is a unit test (\`tools/script-host/test/story_batch9.test.mjs\`) on the content export, with no emulator, no
client and no player. Nothing here says the mission works in game.

## Layout

| Path | What it is |
|---|---|
| \`es/${world}/${world}.es\` | the root: the phases in order, their slice regions, the lifetime start |
| \`es/${world}/${world}/${world}_missionN.esp\` | one file per phase (objectives, triggers, the flow of the phase) |
| \`es/${world}/${world}/bundle_*.es\` | one file per encounter bundle, named for its group id (no name found for any) |
| \`es/${world}/*.esu\` | small classes for rows that come in groups (the phase objective and its variants, ${m.extraClass}) |

## The binder is written from the rows

The world's own group (\`0x4786c0e0\`, 21 rows: the lifetime, its timer, the scoreboard, \`players[0..15]\` and \`hard_wipe_globals\`; its name was not found among the names tried) is
not in this folder. The script host writes the binder in memory from the rows (\`synthesiseLifetimeBinders\` in
\`tools/script-host/src/scripts.mjs\`); the sidecar logs \`synthesised a lifetime binder for bundle 0x4786c0e0\`. No other file is needed to load this folder.

## Provenance of each thing

Labels: **row** = a row of the 56578 content export (a name, a type, an index); **capture** = one run of the live capture (Xbox 360, build 51539) of this same world:
its values are test targets, not constants, and no timing is taken from it (every row it serves exists in the export; type-60 phase rows and trigger state are never on its wire);
**ours** = an arrangement we chose; **inferred** = a reading of ours with the way to confirm it; **open value** = a number that no row or source gives, a placeholder of ours (each is marked
\`# open value: ours\` in the script).

${m.provenance}

${EXPORT_NOTE}

**No community source was consulted.** Every flow below is read from row names and is labelled ours or inferred.

## Bundle names

Every group id of the export is the FNV-1 of a file name. ${m.names}

${TABLE(["Bundle", "Group id", "What it holds"], m.bundles)}
${m.regionCheck}

## Phases and objectives

Order is ${m.orderLabel}. The objectives of a phase are listed in the order one run of the live capture shows them.

${TABLE(["#", "Phase row", "Region (slice set)", "Objectives (row group)", "Encounter", "The phase"], m.phases)}
${m.regionNote}

## Offline replay against the content export (synthetic, the offline replay's assist release (20 s, ours, a test value); script seconds)

${m.replay}. Most of it is assist waits where a player would be the real wait. This is a unit test on the content export, not a play.
The test also checks that every declared member (${m.members} of them) is a row of its bundle with the row type of its native type, that the phases begin once each in the order above, that the start region holds the start slice, that every squad and object the encounter scripts declare is placed (its rows change in the replay; every element of an array and every member of a prefab instance), and that the objectives are announced in the order one run of the live capture shows.

## Values that are not content rows

${VALUES_COMMON}${m.openValues}
## Not observable (open)

Sequences, music and cinematic playback, trigger conditions, what causes a transition, counters, the objectives one run of the live capture never shows, failure and retry, checkpoints and rewards are in neither the rows nor the capture.
${m.openList}
Everything the scripts do about them is ours and labelled so above. Where a section waits on a trigger whose condition is inferred, it would stall in game if the trigger never fires.

## Not written

${LIST(m.notWritten)}

## Running it

\`\`\`sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> D1_TIGER_DIR=<BullShcript checkout> node --test test/story_batch9.test.mjs
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs        # regenerates this folder and its siblings, byte for byte
\`\`\`

The compile tests need only BullShcript; the replays skip, saying so, without \`D1_BUNDLES_DIR\`.
`;
}

const RESTORATION = {
  world: "act_cosmo_m0_5_hangar",
  text: `${HEAD}# Restoration (activity 166, build 56578)

The \`act_cosmo_m0_5_hangar\` export supplies the objective, trigger, placement, filter, squad, task and sequence rows. The live build 51539 capture shows the opening interactions, travel from slice 56 to 104 and the six hangar squads that changed. The local Fukugen Daihon reference supplies the phase order, combat gates and pacing for build 56578. See [THIRD_PARTY.md](../../../../THIRD_PARTY.md).

| Phase | Progress required |
| --- | --- |
| \`cosmo_m0_5_phase00_delta_s\` | Use \`obj_placement_m0_5_o1\` at the crash, then \`obj_placement_m0_5_o2\` at the beacon. Each placement's exported object import identifier matches its captured activity flag. Use clears the corresponding flag. |
| \`cosmo_m0_5_phase01_hangar\` | Travel to the hangar and fire the location trigger on \`obj_m0_5_goto_hangar\`. Kill \`sq_amb_fallen_north_2\` and \`sq_amb_fallen_south_1\` after each appears. The travel objective clears when \`sq_amb_fallen_ultra\` appears. Kill the Ultra to finish the loot objective. |
| \`cosmo_m0_5_phase02_hangar\` | Clear \`sq_amb_fallen_vandal_1\`, \`sq_amb_fallen_vandal_2\` and \`sq_amb_fallen_vandal_3\`. Each squad must first register alive. After the last clear and the closing cue delay, the script calls \`set_activity_complete()\`. |

**Stand-in.** The reference finishes \`obj_m0_5_loot\` on the Ultra's loot pickup. The activity host has no Restoration pickup event for the sidecar, so the script uses the Ultra's death. The objective helpers retain a 15-second stand-in timeout for incoming and completion dialogue. Objective completion still requires the player actions above. The squad gates require a positive script-facing alive count before zero. The sidecar can initially answer from the requested roster, so the played check needs client squad reports to confirm the spawns and kills.

**Waits and what releases them (every stand-in is ours; no value is from the game).** The two placement uses and the hangar trigger are waited on until the player's own action releases them. The two ambient squads, the Ultra and the three Vandals are waited on until the client's reports release them. A squad counts as fallen only after the client reported it alive (\`was_reported_alive()\`: a count above 0 for this placement; the placed roster, which both \`alive_count()\` and \`count_at_firing_area()\` answer until a report replaces it, does not count, and a 0 reported before the squad spawned is not a kill). It has then fallen when credited kills took \`alive_count()\` to 0, or when the client's own raw count reads 0, and either has held for 3 s (a squad that spawns in stages dips to 0, and a count above 0 in that time starts the hold again; \`alive_count()\` also follows the client's report, so the two are told apart in the script line only by whether the raw count is still above 0). A squad the client reported alive is waited on for as long as it stands: it has no cap, for good. A squad the client has not reported alive within 60 s of its placement (never reported, or reported only at 0) is carried on: the wait ends and the script writes "restoration: the client never reported <squad> alive within 60 s of placing it, carrying on", so a squad the client never senses cannot hold the mission for ever. The Ultra is the exception: it is a boss and is never carried on. It holds the mission until the client has reported it alive and it has fallen, and the script says every 60 s what it waits on ("restoration: sq_amb_fallen_ultra has not been reported alive yet" or "was reported alive and has not fallen yet"). Each use of a placement is also forgotten when the placement is armed, so a use of the second placement that came before it was armed does not release its wait. The 60 s are counted from the squad's own placement: each carried-on squad has a watcher that counts them in 5 s steps against the placement it started on, and a hard wipe or a new placement starts them again from 0 (the new placement is the one the line names, and a squad that is not placed is never carried on). A squad reported alive before a wipe is waited on afresh after it, since the wipe clears its history. With the lab assist on and no real client reports, the Ultra's wait holds for ever: the assist does not answer \`was_reported_alive()\`, and the replay that exercises the assist sends one \`squad_alive\` report for the Ultra to get past it. The 3 s hold, the 60 s carry-on, the 5 s watcher step and the 60 s line interval are open values of ours.

The opening scans use the reference's dialogue pacing (1.3 s to the first objective, another 1.3 s to the first line, 27.4 s after the first scan, and 7.8 s plus 2.9 s after the second). The Ultra arrives 2.2 s after the opening squads clear. The three Vandal placements follow at intervals of 5, 0.5 and 1.3 s. The reference also supplies the Ultra's task timing (1.8 and 0.1 s after the three Vandal placements), loot dialogue timing (2.1 plus 2.9 s after the Ultra appears), music masks (3, 7 and 15), ending cues (2.1 and 1.6 s) and 30 s results duration. The live capture corroborates the spawn order. The third opening objective and other ambient squads are outside this flow.

## Load and verify

Set \`D1_SCRIPTS_DIR_FOR=act_cosmo_m0_5_hangar=<this folder>\` in This PC's full-game profile or launcher configuration and have the operator set it on a test slot on the VPS. Both use \`D1_AH_SCRIPTS_INTERACTABLE=1\` for the opening placements. Leave \`D1_AH_SCRIPTS_ASSIST\` unset for played validation.

The offline tests bind the declarations against the export and replay through \`activity_complete\`. The player-event replay feeds interaction, trigger and squad reports directly to the sidecar. A second replay exercises the synthetic assist. In-game verification is pending.

\`\`\`sh
cd tools/script-host
D1_BUNDLES_DIR=<content export> node tools/story-gen/gen.mjs
D1_BUNDLES_DIR=<content export> node --test test/story_batch9.test.mjs
\`\`\`
`,
};

const FIST = {
  world: "quest_bonzo_dlc01",
  title: "Fist of Crota",
  activity: 207,
  spec: "bonzo.mjs",
  extraClass: "the thrall spawner and ritual prefab classes",
  provenance: `**One run of the live capture (Xbox 360, build 51539) shows slice set 16 as the start** (\`blast\`, private), which matches the fixture.

**One run of the live capture (Xbox 360, build 51539) shows the slice sequence:** 16, 152, 120 (\`blast\` is slice set 16, \`refinery\` 152, \`hive_shore\` 120). The objective order in that run is \`capture\`: go to the grotto (active from slice 16; it completes near the move from 152 to 120); then the approach and the fight objectives of the kill phase (slice 120; both go live together; the fight completes); then the activity completes. Never crossed in that run: the phase's grotto start trigger (\`pt_grotto_start\`); it is not written (open).

**The phase order is \`capture\`.** The type-60 rows are the go-to-Bonzo phase and the kill-Bonzo phase. In that run the Omnigul, ritual and Bonzo fights all happen inside the first phase across slices 16, 152 and 120; which squads belong to which objective is ours.

**The squads are the ones one run of the live capture shows change; the order within a bundle is capture, the rest is ours.** The blast bundle (\`0xb94fb2d7\`, slice 16): the Fallen squads 4, 3, 1 and 2, the second dropship squad, the four Hive thrall spawners' squads and Omnigul's squad. The refinery bundle (\`0x478ee338\`, slice 152): the ritual prefab's acolytes, spawn of Crota and wave spawns and the five wave squads. The grotto bundle (\`0x02136f70\`, slice 120): the knight boss, the hall thrall squad with the shooters, the lake thrall squad and the two boomers. Omnigul's squad waits for her start trigger (inferred from its name; trigger firing is never on the wire). The two overlapping objectives of the kill phase are scripted one after the other (ours): the approach, then the fight.`,
  names: "The phase bundle is the world's own name; no name was found for the three encounter bundles of the visited slices, so each is a file named for its group id. The dialogue and music bundle (`0xda7309d3`) and the other slice bundles are not written.",
  bundles: [
    ["`quest_bonzo_dlc01`", "`0x9b9740c7`", "the phase rows (type 60), their objectives and triggers (19 rows)"],
    ["`bundle_b94fb2d7`", "`0xb94fb2d7`", "slice 16: the blast's Fallen, the thrall spawners, the dropships, Omnigul (165 rows)"],
    ["`bundle_478ee338`", "`0x478ee338`", "slice 152: the ritual prefab, the wave squads, the ramp and railyard triggers (55 rows)"],
    ["`bundle_02136f70`", "`0x02136f70`", "slice 120: the knight boss, the thrall and boomer squads, the cloud trap placements (73 rows)"],
  ],
  regionCheck: "The regions `blast` (slice set 16), `refinery` (152) and `hive_shore` (120) each equal the region hash of that slice set; only `blast` and `hive_shore` are used by a phase.",
  orderLabel: "`capture`",
  phases: [
    ["1", "`goto_bonzo_phase00`", "`blast` (16, the start)", "`pf_goto_grotto`", "`bundle_b94fb2d7`, `bundle_478ee338`", "ready; the blast and refinery squads on their own threads; the objective's trigger (inferred); Omnigul waits for her start trigger (inferred)"],
    ["2", "`kill_bonzo_phase01`", "`hive_shore` (120)", "`po_approach`, `po_fight` (rows of their own)", "`bundle_02136f70`", "the grotto squads; the grotto trigger (inferred); done once the knight boss's squad is dead (ours); a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice its first objective is served in in that run; slice 152 is passed through and has no phase of its own.",
  replay: "`kill_bonzo_phase01` begins at 23 s, `activity_complete` at about 68 s with 4 assist releases in that replay (the placeholder assist's own output) (the first phase begins at 0 s)",
  members: 69,
  openValues: "- 3 s: the wait before the activity completes. Open value, ours.\n- Which objective each squad belongs to, that the blast and refinery squads are placed together and not waited on, and that the knight boss's squad is what the fight counts are ours.\n",
  openList: "Open: the grotto start trigger; what completes the approach objective; the conditions of every trigger; the squads and objects no run of the capture shows change; the cinematics.",
  notWritten: [
    "The dialogue and music sequences (`0xda7309d3`), the objectives' own incoming and completion lines beyond waiting on them.",
    "The blast's first, second and third Hive squads, fifth and sixth Fallen squads, first dropship squad, the spawners' squads t03 to t05, their effect objects and sequences, the announce and laugh sequences, the invulnerable hop-on and filter, the dropship paths and the kill volume.",
    "The refinery prefab's spawner object, objective, firing areas, timer, monitor and volume.",
    "The grotto's teleport points, wizard spawn object, 28 cloud trap placements, grounded hop-on and filter and kill volumes.",
    "The squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

const FANG = {
  world: "quest_infidel",
  title: "The Silent Fang",
  activity: 220,
  spec: "infidel.mjs",
  extraClass: "the prefab classes of the highway's drops",
  provenance: `**One run of the live capture (Xbox 360, build 51539) shows slice set 96 as the start** (\`graveyard\`, public), which matches the fixture. The slice-96 content is the public instance's, not ours.

**One run of the live capture (Xbox 360, build 51539) shows the slice sequence:** 96, 24, 112 (\`graveyard\` is slice set 96, \`breach\` 24, \`highway\` 112). The objective order in that run is \`capture\`: the breach phase's cliff objective (active in 96 and shown again later: re-armed); the highway phase's cliff objective; the kill-captain objective (112); the final wave (112; announced only); then the activity completes.

**The phase order is \`capture\` for the middle two phases; the first and the last are inferred.** The type-60 rows are the graveyard phase (placed first, inferred: it has no objective and ends at once), the breach phase, the highway phase and the end phase (placed last, inferred).

**The squads are the ones one run of the live capture shows change on the mission host; which objective each belongs to is ours.** The landing squad of \`0xbf1d6e1a\` (slice 24); the skiffs and the intro A, drop A, bounce, drop B and drop C prefabs' squads of \`0xbd3354e6\` (slice 112). The kill-captain objective counts the squads up to the bounce drop and the final wave the drop B and C squads (ours; the captain's own squad is never shown to change). The final wave is announced only in that run and is scripted as announced and then done (ours; whether it went active is open). The breach trigger \`pt_bubble\` of the shared bundle \`0x4e11ec55\` (served on the entry to 24) has no volume row of its own there and is not written (open).`,
  names: "The phase bundle is the world's own name; no name was found for the two encounter bundles, so each is a file named for its group id. The shared breach bundle (`0x4e11ec55`) and the other slice bundles are not written.",
  bundles: [
    ["`quest_infidel`", "`0xa1506a45`", "the phase rows (type 60), their objectives and triggers (46 rows)"],
    ["`bundle_bf1d6e1a`", "`0xbf1d6e1a`", "slice 24: the landing squad and the bridge and corridor squads (49 rows)"],
    ["`bundle_bd3354e6`", "`0xbd3354e6`", "slice 112: the skiffs and the five drop prefabs (151 rows)"],
  ],
  regionCheck: "The regions `graveyard` (slice set 96), `breach` (24) and `highway` (112) each equal the region hash of that slice set; only `graveyard` and `highway` are used by a phase.",
  orderLabel: "`capture` except the first and last phases' places, which are inferred (above)",
  phases: [
    ["1", "`phase_graveyard`", "`graveyard` (96, the start)", "none (inferred)", "none", "ready; ends at once"],
    ["2", "`phase_breach`", "`graveyard` (96)", "`cliff_trigger_volume_objective`", "none", "the objective's trigger (inferred)"],
    ["3", "`phase_highway`", "`highway` (112)", "`cliff_trigger_volume_objective`, `kill_captain_generic_objective`, `final_wave`", "`bundle_bf1d6e1a`, `bundle_bd3354e6`", "the landing squad; the cliff trigger (inferred); the skiffs and drops one after the other, each once the one before is dead (ours)"],
    ["4", "`phase_highway_end`", "`highway` (112)", "none (inferred)", "none", "a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice its first objective is served in in that run; the slice of the highway phase's cliff objective is not stated, so the phase is in the slice its later objectives are served in (open).",
  replay: "`phase_breach` begins at 1 s, `phase_highway` 24, `phase_highway_end` 156, `activity_complete` at about 159 s with 7 assist releases in that replay (the placeholder assist's own output) (the first phase begins at 0 s)",
  members: 38,
  openValues: "- 3 s: the wait before the activity completes. Open value, ours.\n- Which objective each squad belongs to, that the drop prefabs are placed one after the other and that the objectives are done once their squads are dead are ours.\n",
  openList: "Open: the slice of the highway phase's cliff objective; what the captain's own squad does; whether the final wave goes active; the breach trigger; the conditions of every trigger; the cinematics.",
  notWritten: [
    "The dialogue and music sequences, the graveyard exit, traps, escape and highway-enter volumes, the objectives' own incoming and completion lines beyond waiting on them.",
    "The landing bundle's bridge, corridor, sniper and rear-landing squads, main squad and objective; the highway bundle's other intro squads, captain squad, dreg squads, skiff pilots' paths and placement trigger, the prefabs' objectives, monitors and volumes and the kill volumes.",
    "The shared breach bundle (`0x4e11ec55`: the breach control and gating lights, the Fallen squad, `pt_bubble` and the kill volumes).",
    "The squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

const WOLVES = {
  world: "quest_safari",
  title: "Wolves' Gambit",
  activity: 223,
  spec: "safari.mjs",
  extraClass: "the intro prefab classes",
  provenance: `**One run of the live capture (Xbox 360, build 51539) shows slice set 80 as the start** (\`headlands\`, public), which matches the fixture. The slice-80 content came from another player's public instance in that run, not ours.

**One run of the live capture (Xbox 360, build 51539) shows the slice sequence:** 80, 224, 16, 128 (\`headlands\` is slice set 80, \`warp_ruins\` 224, \`baby_ruins\` 16, \`raid_bridge\` 128). The objective order in that run is \`capture\`: the baby ruins' trough objective; the bridge phase's vault objective, trough objective and kill-captain objective (the vault objective is shown before the trough objective although its row index is higher); the boss phase's kill-all objective; then the activity completes. The overlapping objectives of the bridge phase are scripted one after the other (ours).

**The phase order is \`capture\` for the middle three phases; the first and the last are inferred.** The type-60 rows are the headlands phase (placed first, inferred: it has no objective and ends at once), the baby ruins, bridge and boss phases and the end phase (placed last, inferred).

**The squads are the ones one run of the live capture shows change on the mission host in slice 128; which objective each belongs to is ours.** The intro wave and snipe prefabs and the Fallen guards of the four outposts (the vault objective); the spear captain and the three captains' add squads (the trough objective); the left, right and intro captains with their rush squads (the kill-captain objective, done once the three captains' squads are dead); the second squads of the intro, left and right captains (the kill-all objective). The group \`0x726e51de\` is not used: its squads never change in that run and it holds rows the 56578 export lacks.`,
  names: "The phase bundle is the world's own name; no name was found for the bridge bundle, so it is a file named for its group id. The other slice bundles are not written.",
  bundles: [
    ["`quest_safari`", "`0x38ad3280`", "the phase rows (type 60), their objectives and triggers (66 rows)"],
    ["`bundle_f300fb1f`", "`0xf300fb1f`", "slice 128: the intro prefabs, the outpost guards, the captains and their adds, the vex security prefabs (235 rows)"],
  ],
  regionCheck: "The regions `headlands` (slice set 80), `warp_ruins` (224), `baby_ruins` (16) and `raid_bridge` (128) each equal the region hash of that slice set; `warp_ruins` is passed through and used by no phase.",
  orderLabel: "`capture` except the first and last phases' places, which are inferred (above)",
  phases: [
    ["1", "`phase_headlands`", "`headlands` (80, the start)", "none (inferred)", "none", "ready; ends at once"],
    ["2", "`phase_baby_ruins`", "`baby_ruins` (16)", "`trough_trigger_volume_objective`", "none", "the objective's trigger (inferred)"],
    ["3", "`phase_raid_bridge`", "`raid_bridge` (128)", "`vault_trigger_volume_objective`, `trough_trigger_volume_objective`, `kill_captain_generic_objective`", "`bundle_f300fb1f`", "the approach squads; the vault and trough triggers (inferred); the spear and captain squads; done once the captains' squads are dead (ours)"],
    ["4", "`phase_raid_bridge_boss`", "`raid_bridge` (128)", "`kill_all_generic_objective`", "`bundle_f300fb1f`", "the last three squads; done once they are dead (ours)"],
    ["5", "`phase_raid_bridge_end`", "`raid_bridge` (128)", "none (inferred)", "none", "a 3 s wait (open value, ours), then `set_activity_complete()` and the lifetime's `end_game(30)`"],
  ],
  regionNote: "Regions: a phase's region is the slice set named like its phase; slice 224 (`warp_ruins`) has no phase of its own.",
  replay: "`phase_baby_ruins` begins at 1 s, `phase_raid_bridge` 24, `phase_raid_bridge_boss` 92, `phase_raid_bridge_end` 117, `activity_complete` at about 120 s with 5 assist releases in that replay (the placeholder assist's own output) (the first phase begins at 0 s)",
  members: 55,
  openValues: "- Squad tasks, their triggers and the gaps between steps follow the 56578 reference notes (values and order only; the code and words are ours). A wait on a trigger or a health reading that could hang is capped (the caps are ours). Not seen in game yet.\n- 3 s: the wait before the activity completes. Open value, ours.\n- Which objective each squad belongs to and which squads an objective counts are ours.\n",
  openList: "Open: the slice each objective is first served in outside slice 128; what the spear captain's squad is; the conditions of every trigger; the squads no run of the capture shows change; the cinematics.",
  notWritten: [
    "The dialogue and music sequences, the objectives' own incoming and completion lines beyond waiting on them, the headlands and warp ruins volumes.",
    "The bridge bundle's dreg squads and captain squad, the finale objective, the six vex security prefabs (destruct objects, sounds, hop-ons and filters), the damage hop-on, the two filters, the main trigger and volume and the kill volumes.",
    "The Oracle navigation points and the fallback monitor and volume of the bridge phase.",
    "The squad groups (the rows list no children).",
    COMMON_NOT_WRITTEN,
  ],
};

export function readmesBatch9() {
  for (const m of [RESTORATION, FIST, FANG, WOLVES]) write(path.join(OUT, m.world, "README.md"), m.text ?? readme(m));
}
