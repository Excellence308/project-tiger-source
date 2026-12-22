# Roadmap: from here to the whole game

Updated 20 December 2026. **Update this file in the same pull request as any change that moves a
milestone.** [`docs/STATUS.md`](../../docs/STATUS.md) has the evidence, row by row.
[`docs/COVERAGE.md`](../../docs/COVERAGE.md) lists every Year 3 system. [`TODO.md`](TODO.md) is the work queue.

The goal is all of Destiny 1 as it stood in Year 3 (Rise of Iron), playable on PS4 build 56578 through
the project's shadPS4 build and local servers:
- every story mission, strike, raid and patrol;
- Crucible;
- fireteams;
- every class, subclass, ability and weapon;
- the Tower and its vendors;
- progression;
- persistence.

It must behave as the original did for a human player, with values from the game's own data or from
live-server captures. **The complete game is not playable yet.**

The words used below:
- **in game**: seen in a lab run on build 56578; the cited note names the run.
- **offline**: unit tests, static exports or synthetic responses only.

The old August version of this file (boot gates up to orbit) is in git history. Every gate in it is
now passed.

## Where we are

| Milestone | State | What is left |
|---|---|---|
| **1. Boot to orbit and the Tower** | **Done, in game.**<ul><li>Sign-on, character select and orbit (run base1).</li><li>Creating a Titan, Hunter or Warlock (runs new1 to new6).</li><li>The Director, which launches Restoration (sense125).</li><li>Tower North with vendors and purchases ([purchase notes](../../notes/ps4-56578-vendor-purchase-2026-10-30.md)).</li><li>The whole Tower: the lab walker takes a Guardian from Tower North into the plaza and down to the hangar level. The client changes area twice and each area's characters go live, 49 squads in three groups (tc4, tc5; lab walker on chosen waypoints; [Tower areas](../../notes/ps4-56578-tower-areas-2026-12-03.md)).</li></ul>Run ids and notes are in STATUS. | Persistence of a created character across restarts is unverified. Selling, refunds (Eververse only) and mark prices. The plaza and hangar characters are a stand-in list (`d1-tower-npcs.py`). In the plaza and its Vanguard room, Lord Shaxx's, Eris Morn's, Arcite 99-40's and Ikora Rey's screens and the Exotic Armor Blueprints kiosk open, and on the hangar level Xûr's and the Emote Collection kiosk (tc7 to tc17, [Tower areas](../../notes/ps4-56578-tower-areas-2026-12-03.md)). |
| **2. Emulator: speed, resolution, loading** | **Mostly done, in game.** Rebased onto upstream shadPS4 9e69bc0b (fork PR 19). The lab runs fork `d1` 5fc3a74b (deployed 6 December; fork #30: the Europe and Japan title ids get the D1 behaviour when the loaded executable passes the 56578 build check; US regression run rg297 whole, on the code-identical PR build ba17f00f). `d1` is now 45029954 with fork #29 (Discord status file, the 01.33 display version, a zero frame record for the game's signal handler, guest fault logging), not yet deployed. Fork #26 (3 December) ends the fiber frame chain, fixing the crash in the game's stack walk at mission complete and on Tower arrival (ec1, tc1 to tc5). Fork #25 adds three contributor knobs: the menu cursor under the mouse, a frame-rate guard and keyboard prompts.<ul><li>Frame rate, one run (vm3, emulator 8c12f69f), AGR hangar spawn at 1080p on the test PC (RTX 2060 SUPER): uncapped about 110–120 fps sustained and 176 peak, with `D1_OUTER_CADENCE_FOLLOW=1` and the 60 Hz patch.</li><li>1440p and 4K render at their size (vd2, vd3, vd5).</li><li>Load time: boot to the hangar phase took 105 s in run hr4 (emulator c6eb4bcb), against 207 s in hr3. The server's stand-in waits are cut; the game's own I/O was about 9 s of hr3's 207 s.</li></ul> PC QoL knobs: fullscreen, FSR/RCAS, overlay, focus mute, present mode, ADS on the right mouse button. | The colour-LUT fix (`D1_LUT_ONCE`) breaks colours at 1080p, so it stays off. The Ghost over the palm (F54). Character rendering (F47). Heavier scenes than the hangar are unmeasured since the rebase. Vulkan device loss early in a session (an NVIDIA driver event 153 each time, five runs): first-time pipeline compiles are not the cause, since dl558 and dl88 lost the device with their pipelines cached (6 December). |
| **3. A Guardian Rises, start to finish** | **Partial, in game.** Both halves run on the real 56578 scripts:<ul><li>to the hangar (agr19 to agr24);</li><li>from the last phase through the completion, rewards, CONTINUE, the reveal and Tower North (gh64; since the crash fix, with no crash in six runs, ec1 and tc1 to tc5).</li></ul>A hand-played run has a self-advancing schedule (#437). | No single run plays the hangar fight through: the unattended fighter dies there in some runs. See milestone 6. |
| **4. Story missions** | **Endings in game; story missions complete with lab assist only (not played missions): eighteen by 5 December, and on 6 December fifteen runs on the project's own scripts, then eight more that evening and the four Rise of Iron missions that night.**<ul><li>12 to 14 December, testers on Our servers (0.1.13 to 0.1.18; the status word for each mission is in docs/STATUS.md, taken from the testers' mission notes as re-sent on 14 December): two story missions have been finished by a tester, Fist of Crota and The Wakening (the second by teleporting through shut doors). Most others load and stall at an early objective, with doors that stay shut and enemies that stand still. #862 makes the story generator open the route doors and give squads their orders for 51 worlds; it is live on Our servers and not yet seen in game. Squad tracking for The Dark Within and The Warmind (#868) is live; a lab run with assist only exists and a real kill is not yet seen in game. Last Rites and Lost to Light are not covered by #868. The Restoration start position (#876) and holding a host teleport request until the client arrives (#880, #883) are live and not yet seen in game. Eight Venus and Mars missions (184, 187, 189, 193, 214, 218, 223, 235; #805) crashed on load; seven of them now start without waypoint markers on Our servers (new sessions) and the testers' notes show them played to a stall, with "go to" steps still finishing in the two newest notes (Queen's Ransom, The Archive); The Coming War still crashes after a short walk. The cause is found: the marker's map area is not in the set the server announces to the game. The proper fix is in progress. The rewards screen of a picked mission cannot be left (#808): those sessions run without a player store, so no completion is recorded; End session in the launcher is the way out. Fear's Embrace and Bad Blood are in the Missions & strikes list after #859, which was merged after 0.1.18, so they ship in the next release and 0.1.18 testers do not have them.</li><li>10 December: eleven quests that only had a start-only stub now have the project's own scripts (#691; order inferred from the row names, labelled). Five of them ran completes with lab assist only (not a played mission) (nobody played them): Fear's Embrace, Shadows at Twilight, A Symbol of Honor, Beauty in Delivery and Bad Blood (qb11a, qb11c, qb12a, qb12b, qb12d). The Archon-Slayer ran its three phases and the script completed it, but the run ended before the results screen (qb12c). The quest stubs went from 37 to 26 (#693).</li><li>6 December night: the four Rise of Iron missions on the project's own scripts (King of the Mountain, The Plaguelands, Download Complete and The Iron Tomb; runs rs387, rs391, rs393, rs395) ran completes with lab assist only (not a played mission); their permission gate needs flag 2566 as well as 435 and 128 (gate probes pg387r1/pg387r2), and which unlock sets 2566 in the game's data is still open. Lost to Light (230) and The Coming War (234) ran without the assist: their scripts started (234 reached its second phase) but nothing completes without a player or the assist (cn230, cn234).</li><li>6 December evening: Hangar Stakes (229), launched by the client from the Director by pad, played to its end on the client's own cinematic incidents with no lab assist acting in its part of the run (dc166c, after a Restoration with the assist; emulator fork d1 5fc3a74b). The host sends its completion when the script starts; only the end waits on the client. Eight more runs on the project's own scripts went whole with the assist: Chamber of Night on retry (os180b), Restoration, Fist of Crota, The Silent Fang, Wolves' Gambit, A Guardian Rises, Ritual of Sacrifice and The Walls Come Down (os166, os207, os220, os223, os164, os213, os389). The unlock clock is on in the full-game test (#537).</li><li>6 December: 15 more story missions ran whole in game on the project's own scripts with the synthetic lab assist (nobody played them; os168, os170, os172, os174, os176, os178, os184, os187, os191, os193, os198, os209, os211, os275, os277); the 16th (Chamber of Night, os180) never reached the game because the emulator stopped during graphics setup, a retry is due. 38 story missions have scripts of the project's own (#529 added Restoration, Fist of Crota, The Silent Fang and Wolves' Gambit); #530 added the last seven (A Guardian Rises, Ritual of Sacrifice and the five Rise of Iron missions; offline, six of them without a capture, their order inferred from the row names), so every story world now has a script of the project's own.</li><li>5 December evening: 34 story missions now have scripts of the project's own (#515, #519 to #524, #526, #527), each in the order one run of the live capture shows; two of them ran whole in game on those scripts with the lab assist, Shrine of Oryx (os182) and The Archive (os189), the first story missions to finish on scripts that are in this repository.</li><li>5 December: the first story scripts of the project's own, Shrine of Oryx and The Archive (#515, order from the live captures, offline). Scripts of the project's own now exist for every story mission, including Ishtar Collective, Scourge of Winter, The Buried City and Siege of the Warmind.</li><li>Restoration's first objective, where the Ghost deploys at the crash site (rst25), and its ending (rst29).</li><li>4 December: started at their last phase with the start-phase knob, 14 story missions ran their own scripted completion to the full rewards screen and CONTINUE. Seven did it alone: A Kell Rising, The Ruling House, A Stranger's Call, Eye of a Gate Lord, The Silent Fang, Wolves' Gambit and The Garden's Spire. Seven needed the lab assist: The Warmind, The Last Array, The Dark Within, The Dark Beyond, Chamber of Night, Fist of Crota and The Black Garden ([notes](../../notes/ps4-56578-mission-endings-2026-12-04.md)).</li><li>Eighteen missions ran whole, from phase 0 to their completion and CONTINUE, with the lab assist releasing player-only waits: The Dark Within (mw168), The Dark Beyond (mw174), Chamber of Night (mw180), The Black Garden (mw204), The Wolves' Gambit (mw223d) and A Kell Rising (me214y, 22 releases; completion from the host log, no frame), A Stranger's Call (mw184, 7), The Garden's Spire (mw200, 19), The Warmind (mw170, 6), The Ruling House (mw216c, 13), Eye of a Gate Lord (mw193b, 8), The Silent Fang (mw220b, 29), The Last Array (mw172b, 29) and The World's Grave (mw176b, 13). The last two needed #502; a real player would still stall at a collect-loot wait until the host reports real pickups. The assist is synthetic, so these were not played missions. Four more ran whole on 5 December, with the scripts held 60 s after the client's first player-row sense: Queen's Ransom (mw218h, 32 releases), A Rising Tide (mw202h, 21), Exclusion Zone (mw196h, 18) and Fist of Crota (mw207h45, mw207h45b, mw207h150; then mw207fix and mw207fix2 from #504 with only its default 60 s start delay (full-game.env value), no extra lab hold, 14 releases each). One earlier Wolves' Gambit run died of a 19.8 s host-loop stall, not a script wait (mw223c).</li><li>Cayde's Stash ran whole to its rewards screen and CONTINUE (cs1), and The Dreadnaught reached its phase 3 (dn1), once the permission gate's flags were seeded in the lab store.</li><li>The Speaker (spk3, spk7) and The Awoken (awk5) cinematics play.</li></ul> | <ul><li>The class quests need a class flag to load: Bottle the Arc was refused at the permission gate without flag 2516 (qb11b, 10 December), and A Ranger Found and Bound by Fire need 2487 and 2509. That these are Warlock, Hunter and Titan checks is inferred from the pairs (258, 265 and 264 share them); they need a lab character of each class, or the flag as a labelled lab stand-in.</li><li>Root cause of Fist of Crota's crash, found 5 December: the mission scripts started while the client was still loading. The crash at eboot+0x4cd7ea (corruption in the client's character-physics deferred queue) followed the first player-row sense, which arrives during slice loading, starting the scripts about 1 s later, so phase-0 squads went live mid-load. Fist of Crota crashed 7 of 7 times that way before reaching in_world, and ran whole every time the start was held (45, 60 and 150 s, and from #504). #504 stops the first sense from starting the scripts (`D1_AH_SCRIPTS_START_ON_SENSE`, default off), so the start waits for `D1_AH_SCRIPTS_START_DELAY` (60 s in full-game.env). No wire signal marks the end of client loading, so the timer is a stand-in. This is consistent with the 4 December last-phase crashes of Queen's Ransom and Exclusion Zone, which happened on the lab's start-phase path: in lab start-phase runs the crash came 1 to 4 s after the scripts started, while the client was still in physics_join. Started from phase 0 with the hold, both ran whole, and so did A Rising Tide. The lab knob that teleports the client (#497) crashed Vault of Glass phase 4 in 10 of 11 runs, 0 of 3 without; those runs used the start-phase path ([notes](../../notes/ps4-56578-whole-runs-2026-12-05.md)).</li><li>Mars strike The Undying Mind (82) crashes in world even with the hold (mw82h; access violation at the crash-reporter frame).</li><li>The permission gate ("lacking permissions") is read in game. King's Fall, Cayde's Stash and The Dreadnaught pass with flag 435; Vault of Glass with 128; Wrath of the Machine needs none ([permission gate](../../notes/ps4-56578-permission-gate-2026-12-04.md)). The flags are seeded in lab stores; how a real account earns them is open.</li><li>About 30 activities have 56578 scripts; the rest need theirs written.</li><li>The host does not yet report the client's real loot pickups; the assist stands in for collect-loot waits.</li><li>Each mission still needs a player who can walk and fight it.</li></ul> |
| **5. Strikes, raids, patrol, public events** | **Seventeen strike activities (fifteen distinct strikes) and four raids completes with lab assist only (not a played mission) (nobody played the encounters); every strike world and all four raids scripted.**<ul><li>5 December afternoon: every strike world now has a script of the project's own (#511 to #514; eight checked against the live captures in #514). The Wretched Eye, Sepiks Perfected and The Abomination Heist ran whole in game (sn90, sn91, sn92). The Taken King and reworked strikes are refused by the client's permission gate (the URCHIN error) before any script runs; the gate asks for unlock flag 435 (the flag King's Fall needs). With it, six of the eight capture-corrected strikes ran whole on 5 December: Echo Chamber, The Sunless Cell, Shield Brothers, Fallen S.A.B.E.R. and the Taken King Shadow Thief and Will of Crota (sp297 to sp561); Blighted Chalice crashed in phase 3 and The Nexus lost the GPU device. 6 December, offline (eboot read): the client turns 435 and 128 on itself from a dated schedule in its content, compared against a clock the server sends in the unlock object of the 503/205 replies; our server sends that clock as zero, so no dated unlock applies. Sending the real time there is next, then a gate read with no seeded flag (prompted by research another D1 project shared with us; [notes](../../notes/ps4-56578-unlock-clock-2026-12-06.md)).</li><li>Crota's End ran whole in game from our authored script: phases 0 to 5 (the Hellmouth descent, the abyss maze, the Lens bridge, hall and council, the finale), its scripted completion, the rewards screen and CONTINUE (ce1, 71 assist lines; frame checked). The first raid to finish in game; nobody fought it.</li><li>Wrath of the Machine ran whole, phases 0 to 9 (foundry, nest, nest boss, nest exit, horizon cinematic, horizon, horizon trench, guard caves, guard, guard boss), with 77 assist releases (wotmh1, 5 December). The second raid to finish in game. In the lab client's case (it does not walk), every phase (0 to 9) ran in another bubble than the client's slice, and it still completed.</li><li>King's Fall (kfh3, run 20261205-094522Z) and Vault of Glass (vogh3, run 20261205-103519Z) each ran whole in game on 5 December: every phase in order (King's Fall nine, ring_of_blood to oryx_boss; Vault of Glass ten, landing_phase01 to throne_phase02), to the results screen and CONTINUE, with no crash. A synthetic lab assist did the encounter mechanics (136 and 57 releases): these are not hand-played encounters.</li><li>All four raids have 56578 scripts written from their content rows and cited mechanics: King's Fall (#483), Crota's End (#485, #489), Wrath of the Machine (#487) and Vault of Glass (#488). Each completes offline.</li><li>The Shadow Thief (mw84b), The Summoning Pits (me83b), The Devils' Lair (mw78h, 33 releases, 5 December) and The Nexus (wh85, 23 releases, 5 December) ran whole from phase 0 to the rewards screen and CONTINUE with the lab assist.</li><li>The Shadow Thief and The Devils' Lair ran their scripted completion from their last phase to the rewards screen and CONTINUE (4 December).</li><li>Four more strikes with scripts authored in #506 ran whole on 5 December, from phase 0 to the rewards screen and CONTINUE, with no crash, using the lab assist (synthetic, nobody played them): The Will of Crota (st79, 58 releases), Dust Palace (st80, 44), Cerberus Vae III (st81, 37) and Winter's Run (st86, 45).</li><li>Live-capture fixtures: start slice sets for most activities (#419, #425); Vault of Glass: public start 224, darkness zones, checkpoints and a capture sequence (#428); Crota's End; patrol and public-event captures (#328).</li><li>7 December: the six patrol worlds load in game: Cosmodrome, Moon, Venus, Mars, Dreadnaught and Plaguelands (pat93f, pat96f, pat97f, pat95f, pat94f, pat424f; build 56578, emulator 5725c5eb, server 445555e2; frames checked). They were started by a lab shortcut, not from the Director, nobody moved, and no enemies, beacons or public events were seen ([notes](../../notes/ps4-56578-patrol-worlds-2026-12-07.md)).</li></ul> | Mars strike 82 crashes in world even with the hold (mw82h). Bungie's wipe in a darkness zone is built behind `D1_AH_HARD_WIPE`, offline only (#442). The raid scripts follow the content rows; encounter values the rows do not give are labelled open values (for example 15 s and 30 s limits). The earlier raid "silent exits" (vogh1, kfh1, and the repeats kfh2, vogh2) were the lab launcher's own 25-minute session limit, not the game or the server; the limit is now set per run, and kfh3 and vogh3 ran whole with it. Earlier Vault of Glass phase-0 restarts came from the client's 20.5 s host-silence rule after host-loop stalls of 27 to 44 s; after the lab moved the host's status file off the slow disk neither raid restarted, in one run each (consistent, not proof). The Coming War (235) needs player flag 435 to pass the permission gate; its whole run wh235b ended on a Vulkan device loss in phase 1, retry pending. Siege of the Warmind (209) crashed at eboot+0x4cd7ea on 5 December (the deferred-command handle-pool release family, seen on a fault-dump test emulator in wh209t); the testers' notes now report it plays partly and stalls at its final encounter, with no crash. On 5 December eight activities (178, 182, 187, 189, 191, 198, 209, 211) still had only a start-only stub; all of them now have scripts of the project's own and have run whole with lab assist only (not played missions). The host does not yet report real loot pickups. |
| **6. A player that plays** (lab bot for unattended runs and testing) | **Partial, in game.**<ul><li>The smooth walker beat the old walker (nr1, #426).</li><li>The game's own AI nav mesh is decoded and the walker plans over it (#430). Over the hangar legs the mesh route matched the hand route and, at a 1.2 m margin, beat it on the return (6.5 s against 7.6 s, no recovery; nm4, nm5).</li><li>The host writes its live mission state (#427). The goal loop reads it, skips cutscenes, and walks recorded phase routes where the server names no position. A Guardian Rises ran from the start to phase 3 (Enter the Wall, then the Breach's weapon trigger) in gc4 and gc5.</li><li>The walker crosses the whole Tower over its nav mesh in seven legs (tc4, tc5). The plan allows no gap crossings to the plaza and crossings of at most 2 m below it; with the default 4 m limit it stalled (tc3).</li></ul> | <ul><li>The AI nav mesh has no polygons inside the Wall or on player-only climbs. The terrain collision is decoded, but the Wall's model collision is only placed at runtime (a live physics-world read is next).</li><li>The probe pairs trigger-volume refs with the wrong boxes.</li><li>The goal loop's nav-point mapping is unproven.</li><li>Combat: enemy types, shields, ammo and supers are not decoded.</li></ul> |
| **7. Classes, subclasses, abilities, weapons** | **Partial.** In game:<ul><li>each class's starter gear (new1 to new6);</li><li>the Striker's ability rows ([#134](https://github.com/p3n1cillin/project-tiger-source/issues/134));</li><li>the Khvostov fires and kills, and shows its sight reticle (gh40, gh41);</li><li>equipping ([equip notes](../../notes/ps4-56578-equip-2026-11-01.md));</li><li>dismantling (sense125).</li></ul> | Other subclasses and node choice, ammo and stat fidelity, the other weapon archetypes, exotics. |
| **8. Progression and persistence** | **Partial.** In game: level-1 fixtures (level1-run2; not the default), and account settings persist (set2, set3; #387).<ul><li>10 December, on our servers with a lab key and the 0.1.11 release: a created Guardian survives restarts (#699). A new account gets character creation and then A Guardian Rises (sg1, sga1). A returning account with A Guardian Rises unfinished goes back into it with the same Guardian, without creation (sg3, sgb1). After a server-side start over, creation is offered again (sg4c).</li><li>An account name chosen by the tester reaches the game. On sgb1 the login reply issued the account's name, and the client's account-id lookup carried it; the name on a nameplate in game is not yet seen.</li><li>Character select for a returning account is behind `D1_CHARACTER_SELECT` (#704, off by default, offline only). With it off, a returning account goes straight to its activity.</li></ul> | XP from the game's curves (900 is a placeholder), Light, reputation, three characters per account, and character select for a returning account seen in game. |
| **9. Multiplayer: fireteams and Crucible** | **In progress, beta in game.** Play together on Our servers was seen on 19 December (two games on one PC played Restoration together; #1180, #1187, #1189). Not yet two separate PCs, a finished mission together, or strangers meeting in public areas and the Tower (#1246). From live captures:<ul><li>a mission is hosted by the leader's console with a public instance beside it;</li><li>members join it;</li><li>peers form a mesh with no relay;</li><li>one Vault of Glass capture shows five members hosted by the leader (build 51539; #428 note).</li></ul> | Offline: a Crucible match host (lifecycle, scoreboard, zone captures) with unit tests on fake clients; it still lacks team assignment and the map and playlist launch fields. Two separate PCs, strangers in the Tower, peer sessions, Crucible matchmaking and private matches. Each peer needs its own account record. |
| **10. Release** | **Started: tester builds are made by CI, started by hand** (the [newest release](https://github.com/p3n1cillin/project-tiger-source/releases/latest) is always the current build). A maintainer starts each one; CI builds it after the CI gate, with Windows, Linux and macOS zips of the same commit (#850, [RELEASING.md](../../docs/RELEASING.md)); the launcher applies an update at its next start (#851).<ul><li>0.1.18 (13 December): server-side checks before a deploy (#855) and the cutscene exit fix (#854).</li><li>0.1.17 (12 December): emulator fork `d1` `a5784eca`; client knobs sent by the server (#851); the host moves the client out of a cutscene area to the next phase's area (#847).</li><li>0.1.16 (12 December): the first macOS build, Apple Silicon only (#814); End session for Missions & strikes (#820); the redesigned Linux launcher (#810); a fix for the Eye of a Gate Lord load crash (#805), switched off again in 0.1.17 because it stalled other missions (#852).</li><li>0.1.15 (12 December): the first build named Project Tiger (#750, #755); privacy switches for reports and Discord presence (#797); a memory check before a start; Light from your gear (#762).</li></ul>Releases up to 0.1.14 are on the [releases page](https://github.com/p3n1cillin/project-tiger-source/releases), and their checks are in this file's git history. Tester releases are zips of our source and our own prebuilt programs; testers bring their own dump of build 56578. [TESTING.md](../../docs/TESTING.md) is the guide, and known issues are in [KNOWN-ISSUES.md](../../docs/KNOWN-ISSUES.md). | A run on a fresh PC, the load crashes (#805, #556, #604), and the Director's generated worlds from a release. |

## Next, in order

1. **The Venus load crash (#805).** Confirm which client lookup faults with a crash dump of the caller, then hold
   each objective's waypoint until the client is in its area, and check The Archive and Eye of a Gate Lord in game.
2. **Story missions a tester can finish.** Check #862's open doors and squad objectives in game on Shrine of Oryx,
   The Wakening and Chamber of Night. Let a picked mission's rewards screen go on (#808) by giving pick sessions a
   player store. Fix the wrong starts (Restoration's early move to the hangar, Last Rites, Fist of Crota, Lost to
   Light).
3. **Unlock flags the way the game set them.** Send the server clock in the unlock object (field [1] of 80801941 in
   the 503 and 205 replies; it is zero today), so the client's own schedule turns on The Taken King and Vault of Glass
   access (flags 435 and 128). Then a gate read on King's Fall and the Vault with no seeded flag, and a fresh tester
   character reaching them. King of the Mountain starts since 17 December (flag 2566 #1124, start in its cutscene's area #1121; lab run kotm-b on our servers: cutscene, then in control at Vostok Observatory; not played further).
   Then the Nightfall and Heroic modifiers as launch variables, and the weekly rotation.
4. **Crucible.** Team assignment and the map and playlist launch for one Control match, then a two-client native
   match. Arming the two-client harness needs the owner's review first.
5. **Navigation and combat that survive** (milestone 6). A walk mesh where the AI mesh has none. Enemy state from
   memory. Then A Guardian Rises played through in one unattended run.
6. **Emulator stability.** The Vulkan device loss (The Dark Within), the area-change crash family (eboot+0x4cd7ea),
   and Blighted Chalice's crash in phase 3.
7. **Tester release 0.2** with region support and every story script, and a run on a fresh PC.
8. **Bungie's architecture as the spec.** Checkpoint relaunch from `insertion_point` incidents, and live captures
   replayed against our host as conformance tests.

## Known problems to fix

Every problem testers have reported, or that a lab run showed, as of 14 Dec 2026, with its GitHub issue.
Grouped by area. A line leaves this list when a tester confirms the fix in game.

### Missions (story)

- A Guardian Rises: the Khvostov room in the Wall stays dark ~1 min, then the rifle objective lags ~20 s (#554)
- A Guardian Rises: ~7 Fallen skiffs stack up outside the Wall, with heavy lag (#555)
- Mission 1 (AGR): Dock 13 -> The Steppes invisible exit barrier softlock (#634)
- A Guardian Rises: the camera faces down in the opening, so the Ghost is not seen before the player gets control; Ghost's scan scene inside the Wall is missing (a tester, 16 Dec)
- The Dark Within: the mission does not end after the Wizard (#804) (closed 14 Dec: a tester confirmed the fix)
- The World's Grave: loads and plays partway, then can't progress past midway (#806) (progress confirmed by testers; doors and scan console fix awaiting a retest)
- The Wakening: Crota and the Wakers never spawn (mission still finishes) (#807)
- Last Rites and Lost to Light: enemies are reported as a type the server cannot read, so kills are not tracked (#912)
- Public areas in missions often have no enemies or objects (#913)
- Several missions: objectives complete on their own or are skipped (#914)
- Ghost dialogue stops after the opening line in most missions (#915)
- Enemy ships do not follow their paths or despawn and can appear inside walls (#916)
- Buffs and debuffs from missions are not applied (A Dark Burden, Last Rites invisibility, Grasp of the King, Crota's jump block) (#917)
- A new tester launched into orbit got the shared Titan with no character creation; now such an orbit set plays character creation and A Guardian Rises first (#1145, seen on Our servers 18 Dec: creation offered, own Titan)
- Enemies teleporting to another room (The Ruling House, The Coming War, The Dark Within, Shrine of Oryx): our default-task guess sent squads to the first room; off for every mission (#1144); a tester saw enemies stay put in The Coming War on 18 Dec
- The Dark Within: Ghost's Wizard lines are missing (#918) (the enemy places were fixed in #1081; a tester saw them right in game on 16 Dec and finished the mission)
- The Wakening: Temple of Crota outside door stays shut, few enemies before the boss room, two acolytes stuck (#919)
- Shrine of Oryx: a tester reached the reactor on 16 Dec, but "find the shrine" never ended and the baron came late (#920) (script fix: offline only, not seen in game)
- The Dark Beyond: the first objective "track the guardian" never advances (#921)
- The Sword of Crota: first objective "find the hellmouth ritual site" never updates (#922)
- The Warmind: the Ghost never finishes scanning the vehicle grid (#923)
- The Last Array: stops at the first kill objective (no enemies in Skywatch) (#924)
- Restoration (#925): #1049 replaced timed progression with player actions and fight gates. #1140 moves the map marker to after the second scan. That scan still needs a full in-game retest.
- Fist of Crota: the player starts in the wrong place (on a roof) (#926)
- Fist of Crota: Blade of Crota pre-spawned, Sardok spawns too early, darkness zone missing (#927)
- Siege of the Warmind: doors closed, Omnigul does not teleport away, final enemies missing (#928)
- A Stranger's Call: the conflux never spawns (#929)
- The Ishtar Collective: stalls at "eliminate the fallen" (#930)
- The Archive: stalls at "kill all fallen" (#931)
- Eye of a Gate Lord: the mission does not end after the boss, which appears too early (#932)
- A Kell Rising: cannot ride the heavy pike and enemies spawn too far ahead (#933)
- Queen's Ransom: no prompt at the lift controls, no enemies in the Citadel (#934)
- Wolves' Gambit: wrong spawn, no first objective, no enemies in Templar's Well (#935)
- Scourge of Winter: the Kell's guard never spawns (#936)
- Exclusion Zone: the first door has no interact prompt (#937)
- The Buried City: the first objective does not update at The Hollows (#938)
- The Garden's Spire: the scan terminal has no interact prompt (#939)
- A Rising Tide: the first objective "reach the scablands" never updates (#940)
- The Black Garden: stops at "head to the gate" in the valley (a tester, 16 Dec, with #1083): the server never sent the game that place; the list is now sent (D1_AH_SCRIPTS_RELIST_PUBLIC_SLICES, on since 17 Dec; seen in a lab run 16 Dec); "enter the gate" is not reached yet; the entrance portal and the public-area enemies are also open (#941); 17-18 Dec: the "destroy the Vex" stall is fixed (#1143, a tester saw it progress); the gate rises after its defenders in our script (#1146) but a tester on that build still saw no gate, cause open
- Regicide: the starting rupture is inactive and its portal does not open (#942)
- The Silent Fang: closed gate between the breach and the gateway, enemies missing (#943)
- Cayde's Stash: wrong waypoint, walking the route does not update the objective (#944)
- Paradox: the first objective completes itself, the vault door stays shut, no Taken spawn (#945)
- The Dreadnaught: stops at "disarm the weapon"; blights and prompts absent (#946)
- The Promethean Code: no Taken in The Mine, bunker doors shut (#947)
- Last Rites: loads in the wrong place with no waypoints (#948)
- Lost to Light: wrong spawn, Baxx never taken, doors closed (#949)
- The Walls Come Down and Download Complete: start in the wrong place (#950)
- Tenebrous Tunnels (activity 225) has no mission script (#955)
- Blighted Coven (activity 261) has no mission script (#956)
- A New Den (activity 256) has no mission script (#957)
- Knock Knock (activity 246) has no mission script (#958)
- The Prime's Path (activity 244) has no mission script (#959)
- A Guardian Rises: smaller fidelity gaps (Wall lighting, pipe-crawl enemy, intro skip camera) (#962)
- Gold chests do not appear or cannot be opened (#979)

### Strikes and raids

- Fallen S.A.B.E.R.: the Warsat never spawns (#819)
- The Shadow Thief (Taken King): the ketch teleporter does not work, Temple doors shut (#952)
- Shield Brothers: the waypoint leads to a closed door (#953)

### Crashes

- A Guardian Rises: crash after meleeing a Vandal among the crates (once; did not reproduce) (#556)
- crash: guest faults at eboot+0x7423df (sparrow) and eboot+0xf89613 (Cosmodrome) (#604)
- Mission 1: crash in the tunnel towards the Divide above 30 fps (retest on 0.1.10) (#662)
- crash: physics linearcast job runs on a reused job record after the entity-bucket guard (eboot+0x20f35b / 0x20f30c) (#666)
- crash: orbit on one laptop at eboot+0x573be6 (activity reward tracker?), 84–87 s in (#670)
- crash on load: The Ishtar Collective and Eye of a Gate Lord (Venus), during physics join (#805) (loads again without waypoint markers; the real fix is still open)
- The Coming War: the game crashes soon after loading in (#905)
- The Wakening: black-screen crash when the Circle of Bones area loads (#906)
- Vulkan device loss (presenter assertion) during The Dark Within (#907)
- Fist of Crota: crash while fighting Sardok (#908)
- Every mission crashes a few seconds after the splash screen (one tester) (#909)
- Crash at KERNELBASE+0x6055c (new site, seen once in 24 hours) (#910)
- Strike 288 sometimes returns to the title with error "chicken" (#954)
- The Will of Crota (first version), Cerberus Vae III: no waypoints; Dust Palace: no objective shown at the start (a tester, 16 Dec): our strike scripts never switch the waypoints on
- Cerberus Vae III: no enemies seen on the way in (a tester, 16 Dec)
- A Guardian Rises: black world after the first cutscene (sound works) (#960)
- A Guardian Rises after creating a second new Guardian (#961): starts in the lab on our servers, up to the first rifle (17 December, run ng-f; #1126, #1128). The rest of the mission and the Tower from there are not tested. The new Guardian takes the old one's place; the server keeps a copy

### Gear and progression

- expansions: The Dark Below and House of Wolves show as DLC-required (#683)
- Missions & strikes: Light shows 385 but plays under 200, so Rise of Iron and Summoner's Circle enemies cannot be damaged (#966)
- Special and heavy weapon slots are padlocked (#967)
- A new Hunter or Warlock gets the preset Titan's gear and subclass (#968)
- Weapon and armour perks (#972): #1148 requests a rebuild after an item manager talent swap. #1149 adds armour ability options to subclass ability rows. These paths are enabled for new hosted sessions and in the full-game This PC profile. Nighthawk should fire one Golden Gun shot. Bones of Eao should add a jump. Both effects await in-game confirmation.
- Tower NPCs and vendors do not open on our servers (#973)
- Bounties do not count progress (tester notes, 16-18 Dec). In the code, `record_progress` (d1-responder `bounties.rs`) is called only from its tests, so nothing in play advances a bounty; and how the 56578 client receives objective progress is not decoded (docs/COVERAGE.md). Next: trace one held bounty from pickup through one qualifying event to what the client shows, then wire it. The starter quest moves by swapping its step item (#1078), which needs no counter.

### Director and Orbit

- Tower: Mission Complete -> CONTINUE does nothing, or Tower North loads for minutes (#688)
- Missions & strikes: no way to leave the Activity Rewards screen after a mission (#808)
- One Plaguelands mission refuses to start ("no access to this activity") (#951)
- Orbit Director shows the wrong set of activity nodes (#975)
- Missions are level-gated from Orbit: is the gate value right? (#976). Lab run 17 Dec: a level 2 Guardian with A Guardian Rises done launches The Silent Fang (level 18) and then Restoration from the Director in one session

### Launcher and setup

- launcher: after a game crash, buttons respond only to repeated quick presses (#811)
- Linux: the Windows zip under Proton closes about 5 seconds after start (#911)
- This PC setup: Windows network provider errors can block virtual adapter setup (#981). Setup Check now reports provider errors separately from a missing adapter (offline test).
- This PC: the check reports the network is missing although an adapter exists on Windows 10 (#982). Retest the updated diagnostic on the reported system.
- Windows Smart App Control blocks the relay program (#984)
- First start fails to get configuration files (#988)
- The launcher does not find game files from a digital copy (no param.sfo) (#989)
- Network tab names old files after an auto-update; the named captain despawns after going back to Dock 13 (#990)

### This PC parity

- The Sparrow summons only once equipped in the item manager (#964; since #1158, tester-confirmed 18 Dec)
- No XP or levelling on our servers (#969)
- Item manager works only on This PC, not on our servers (#970)
- Weapon and armour textures uncoloured and scope zoom wrong on our servers (#971)
- Tower from the Director on This PC: the hangar-stakes overlay does not play (#974)

### Servers

- Relay waits the full 300 s after the server set already exited (#983)
- A share of runs refuse to start (17 of 117 in 24 hours) (#991)
- CI: the "workflows (pull_request)" check keeps failing on a contributor's pull requests (#994)

### Emulator and display

- PC controls: keyboard and mouse for D1 on PC (#113)
- Tester feedback 7–9 Dec: smaller problems (#663) (umbrella)
- F10 panel: graphics settings and the render-size change do not persist after a restart (#684)
- Activity Rewards: the mouse cursor freezes while the inventory is open (#685)
- F10 field of view also widens cutscenes (#686)
- Ghost left lying face down after summoning the Sparrow with the Ghost out (#812)
- Ghost is held out, floating or inside the player at spawn (#963)
- The ship does not render in orbit or during transitions (#965)
- Roster card toggle must default to on or the card shows black (#977)
- The Ghost's light does not work in dark areas (#978)
- Subtitles do not show (#980)
- Frame rate above the refresh rate caps at the refresh rate (#985)
- Recoil grows above 30 fps; a render size of 2560x1440 misplaces planets in the Director (#986)
- Keyboard and mouse: firing stops movement keys and the in-game cursor does not follow the mouse (#987)
- Orbit: nameplate emblem turns black while the character screen is open (#995)
- Orbit: the three weapon tiles show a loading circle for a few seconds after opening the character screen (#996)

## How to keep this file honest

- A milestone moves only on evidence: a run id, build 56578 and the emulator commit for in-game claims,
  or the tests for offline ones.
- Live-capture values are build 51539 test targets, not 56578 constants. Say which.
- If a claim here and a note disagree, the later note wins. Fix this file in the same PR.
