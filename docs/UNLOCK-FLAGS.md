# Unlock flags (build 56578)

The client decides what the Director shows and lets you launch from a plane of unlock flags. The
server serves them as a list of flag indices at value 2 (`D1_UNLOCK_FLAGS`, at most 50; with
`D1_STORE=1` the player store keeps its own copy, seeded from that list the first time). This page
records which flags the default list serves, what each one is for, and which flags must never be
served.

Where a meaning below says "needed by N activities" or "blocks N activities", it is read from the
game's own rules: `ps4/fixtures/56578/characters/activity-rule-programs.json` (the join and launch
expressions of all 653 activities; a row's `index` is the `index` column of
`ps4/fixtures/56578/worlds/activities.tsv`). In an expression, `[1, f]` reads flag `f` and a
following `[2, 0]` negates it, so `[[1, 3389], [2, 0]]` means "3389 must be clear". Flags no
activity rule reads were found with the requirement trace (below): the Director's own requirement
lists and display checks read them.

## The default list

`ps4/profiles/lab-base.env` and the launcher's new-Guardian route (`tools/launcher/Start-D1Session.ps1`)
serve these 36 flags. With them a Guardian can launch story missions, strikes, patrols, raids and the
Crucible, and the Director shows The Dark Below and House of Wolves as owned. 435 (the Dreadnaught and
the Taken King's activities) is left out since #726: our servers add it only for a picked activity
that needs it. With it the Director also shows the Dreadnaught.

```
98,419,433,440,830,832,833,834,1761,2480,2539,2549,2667,2668,2669,2670,3520,3527,3531,3533,3534,3535,
3536,3544,3558,3568,3587,3594,3595,3912,5015,5021,5436,5987,5998,6029
```

| Flag | What it does |
|---|---|
| 98 | Needed by 78 activities (the Crucible maps and playlists among them). |
| 418 | The game's first months. The client's own schedule (content 0x80a5e24f) turns it on on 29 August 2014 and off for good on 9 December 2014. 302 sales of twelve vendors ask for it: the first stock of Xûr, the Vanguard, the factions, the quartermasters. The Tower's Cryptarch (vendor 17) asks for it for the three mission items he takes, too (Graven Codex, Archival Files, Warmind Cell: sales 0 to 17). The Reef's Cryptarch (37) has the same sales without it, so that is where these three are handed in (#1984). Not in the list: with it all of that old stock would come back. Read from the content, not tried. |
| 419, 440 | Needed by the Cosmodrome's first activities: A Guardian Rises, Patrol the Cosmodrome, Restoration, The Dark Within, The Devils' Lair (10 rows). |
| 433 | No activity rule reads it; in the default list since October (notes/ps4-56578-blockers-2026-10-14.md). |
| 435 | Needed by 83 activities, among them every Dreadnaught activity (Patrol the Dreadnaught, The Dreadnaught, Dread Patrol, the Taken King strikes and King's Fall). Without it the Dreadnaught is empty. | **Not in the default list since #726**: our servers add it (and 128 for Vault of Glass) only for a picked activity that needs it (tools/launcher/activities.tsv), because some of that content still crashes or stalls.
| 418, 420, 430, 434 | The times of the game, turned on and off by the client's own calendar (content 0x80a5e24f): 418 from 29 August to 9 December 2014, 420 from then to 19 May 2015, 430 to 15 September 2015, and 434 from that day on, like 435. About 1,000 sales of the vendors ask for one of the first three, so the final build no longer makes them. One case players notice: Master Rahool took the Graven Codex, the Archival Files and the Warmind Cell only while 418 was on; the cryptarch at the Reef still takes them. Do not serve these. |
| 830, 833, 834 | Read together by 116 activities' join rules (Crucible, the Dreadnaught's strikes and raids among them). The Director's Dark Below requirement reads 830 and 833; with them clear it is not met. |
| 832 | The Director's Dark Below requirement. Without it The Dark Below shows "requires". |
| 1761 | The Director's Vault of Glass (Venus) and Crota's End (Moon) nodes, and nothing else in the game's data: without it the Director only hints at them (node state 2, artwork and no marker), and they cannot be selected. 1761 alone is enough: with it, and without 1638, the Vault of Glass could be picked from orbit and launched (56578, one Guardian). The Vault of Glass node takes 1638, or its own completion flag, in place of 1761; that is only read, not tried. Read from the nodes' own state lists (0x264360, 56578). Whether the raid can then be launched is still its own rule (128 for the Vault of Glass). |
| 1762 | The five challenge nodes of year 1's Prison of Elders on the Reef's map: without it they are shown and cannot be selected. Not in the list: the server adds it once level 28 is finished (completion 145, flag 291), with the four flags of the week's two arenas. |
| 2984 to 3003 | A pair for each arena of level 32 and 34 (rows 28 to 37): the even one shows its node, the odd one is in its launch rule. The client's own schedule (content 0x80a5e24f) turned them on in a round of five weeks from 19 May 2015 to September 2016; the server goes on with that round (`frontier.rs prison_flags`). |
| 2480 | The level-15 subclasses (Bladedancer, Defender, Sunsinger): each definition's unlock list reads it (opcode 1), next to its class flag (Hunter 2493, Titan 2515, Warlock 2522). Unset, they show "Requires level 15" at any level. Source: the contributor's reading of the subclass definitions (#788). A level-40 tester whose list lacked it was refused Defender (17 December). Served from level 15 with `D1_SUBCLASS_LEVELS=1`. The third subclasses (Sunbreaker, Nightstalker, Stormcaller) read only their class flag, as the starting ones do (read from their 56578 definitions, not tried in the game). |
| 2531 to 2570 | The character levels: every step of `character_level` names one (progressions, tag `0x80A5FFC4`), and the client sets those of the levels the Guardian has reached. Not in order: 2538 is level 15, 2544 level 20, 2566 level 40. Vendors' sales read them too (`ps4/fixtures/56578/vendor/vendor-sale-levels.tsv`). |
| 2539, 2549 | Levels 16 and 25. No activity rule reads them; in the default list since October. |
| 2566 | Level 40: the Elders' Sigil and the Trials Passage at their vendors, and the launch rules of the Trials, the Iron Banner and King of the Mountain (14 rows). The hosted lists and `lab-base.env` name it (King of the Mountain refused to start without it, #951); below level 40 the server leaves it out. |
| 2667 | No activity rule reads it; served with 2669 in the tested set. |
| 2668 | Needed by 146 activities: most story missions, strikes and patrols. |
| 2669 | Needed by The Dark Below's activities (Crota's End, The Undying Mind, The Wakening, Siege of the Warmind, Fist of Crota, Ritual of Sacrifice; 9 rows) and by the Director's Dark Below requirement. |
| 2670 | Needed by House of Wolves' activities (Prison of Elders, Queen's Ransom, A Kell Rising, the HoW strikes; 17 rows). |
| 3520, 3527, 3531, 3533, 3534, 3535, 3536, 3544, 3568, 3594, 3595 | The Director's DLC display: without them the expansions' missions show "requires The Dark Below / House of Wolves". |
| 3558, 3587 | No activity rule reads them; in the default list since October. |
| 3912, 5436 | No activity rule reads them; part of the tested set (removing them together with 3389 left The Dark Below unowned in one test, but that test also changed 3389). |
| 5015, 5987 | No activity rule reads them; part of the tested set. |
| 6018 | Out of the list since 0.1.48: what the Trotting Dance sets when it is acquired. It was in the list as a number of build 01.29 (that flag is 6029 in 56578), so the Emote Collection gave everybody the dance. Stores that keep it are served without it. |
| 2065 to 2082, 2090, 2091, 2118 to 2126, 2136 to 2150, 2152 to 2154, 2159 to 2165, 2167, 2168, 2666, 4145, 4357 to 4361, 5022, 5025, 6032 to 6034 | Not in any list: the account's licences, for what came with an edition, an order or a code nobody can get any more (`GONE` in `vendors/listed.rs`): 5022 is The Taken King's Collector's Edition, 6032 to 6034 the Rise of Iron orders, the others emblems, shaders, a ship, a Sparrow. Flags of kind 2 are account field [14] (`+0x5430`), which the client lays over its flags **after** the account's own list: in that list they did nothing. |
| 5021 | Needed by 117 activities (the later story missions, strikes and patrols). |
| 303 | Not in the list: byte 154 of the character's completion record, on for everybody since #2173. With it off, or with 2820 on (no item, vendor or investment table turns that one on), the Tower's node on the Director has its rewards marker. No item or vendor reads either. |
| 2211 | Not in the list: Radiant Light, until the week's reset after a Nightfall. Byte 464 of the character's completion record; the character screen shows the effect by it (`investment/radiant_light.rs`; not seen in the game yet). |
| 4810, 4811, 4812 | Not in the list: this week's allegiance, to Dead Orbit, the Future War Cult and New Monarchy. Bytes 1066 to 1068 of the character's completion record; the badge offers read them (`investment/allegiance.rs`). |
| 3916 to 3937 | Not in the list: the Iron Banner's. 3916 opens the Iron Temple with its banners up (activity 399) and Efrideet's stock, the others are the match type and the week's stock. On in the weeks the client's calendar had them, a year of 52 weeks later each time (`d1_bap::iron_banner`). |
| 361, 392 to 395, 3880, 4098, 4099, 4147, 5777, 6516, 6707, 6733 | Not in the list: the seasonal events', on while one is, each year in the week nearest to the client's own date (`d1_bap::seasons`). 6733 and 361 are the Festival of the Lost (2016, 2015), 392 and 3880 Sparrow Racing 2015 (393 to 395 its weeks), 6516, 5777 and 6707 the Dawning, 4147, 4098 and 4099 the Crimson Days. 6733, 392, 4147 and 6516 each turn the Tower's playlist (0) to a decorated Tower (3, 4, 6, 7), and vendors' quests and sales read them. 5777 is in the launch rule of Sparrow Racing (370) and 4147 in Crimson Doubles' (115): these two are also in the list of 50 while there is room. Nothing found reads 393 to 395, 3880, 4098, 4099 and 6707. |
| 360, 382, 383 | Not served: the Towers `city_tower_fol` and `city_tower_queen`. The calendar has no usable date for them (360: one week of January 2025). The queen's comes back by the clock instead (`queens_tower.rs`). |
| 4915 to 4922 | Not in the list: a rank's package waits at the Cryptarch, Dead Orbit, Eris Morn, the Future War Cult, the Gunsmith, New Monarchy, the Vanguard, the Crucible. Bytes 1170 to 1177 of the same record; without its flag the vendor does not offer the package (`investment/packages.rs`). |
| 4780, 5075 to 5077, 5086, 5159, 5161 to 5163, 6107, 6207 | Not in the list: each makes a vendor offer one quest, and the server adds it while its reason holds and the quest is neither held nor finished (`offered` in `investment/starter_quest.rs`), at once in the account's own list and in this one from the next loading. Shattered Past (a Calcified Fragment found), the three Hunger Pangs (15, 30 and 33 of them: the last asked for 45, the map places 33), Not Forged in Light (Paradox finished), A Sword Reforged (an Arc, Sol or Void Edge held; 5159 once its first quest is done), A Light in the Dark (a Jagged Purpose held), Echoes of the Past (Rise of Iron finished). The vendors' definitions name the flags; the reasons are ours, from guides of the time. |
| 1164 | Not in the list: an account flag of kind 1 (sub 705, field [10]), set once The Last Word was held (`acquired.rs`): the Gunsmith offers Jolly Holliday by it. |
| 5092, 5099, 5100, 5104, 5173, 5969 to 5976, 6291, 6784 | Always in the account's own list, and in this one while there is room, after all others (`late_offers` in `investment/starter_quest.rs`): each makes a vendor offer one quest. Blighted Worlds (a Taken War patrol line begun or done), The Court of Oryx (Regicide done), Lost and Found (The Vanguard's Hand done), A Tale of Two Guardians (the first subclass quest done), the eight Attune Memory quests (The Iron Tomb done, one at a time, another each week), We Found a Rifle (The Iron Tomb done), Saladin's part of Old Wolf, New Tricks (his mask on). The vendors' definitions name the flags; the reasons are ours. |
| 5998, 6029 | Needed by about 70 activities each, among them Rise of Iron's (The Plaguelands, Blighted Chalice, A Khvostov Rising). |

## The list of 50 and the profile's list

The client takes flags from several places. The list above (responses 503 and 205) holds 50. With `D1_STORY_FRONTIER=1` each open
mission needs a place in it, and a Guardian of level 34 and up missed as many as twelve missions. So `D1_PROFILE_UNLOCKS=1`
puts the 20 flags only the Director's cards read (`IN_PROFILE` in `frontier.rs`) into the character's profile: field [15] has a
list of 20 (`+0x7054` a count, then `{i16 flag, u8 state}`). The client lays it over its flags in pass 0 of `0x28BC60`, in the
full build (`0x28DE90`) and in the short one (`0x28C4D0`, passes 12, 3, 1 and 0). The account's own list (field [12], 64 places,
pass 5) is no use for them: the short build leaves it out, and with the flags only there the game offered the expansions for sale
(lab, 30 December 2026).

The profile's list does not open the map's missions, though: below level 25, where the client does not yet turn 2549 on by itself,
every unfinished mission of the first campaigns was greyed out (lab, level 6, 2 January 2027). So the list of 50 has the flag of
each of those missions that is next (`CAMPAIGN` in `frontier.rs`), in the order of their quest lines.

## What vendors list their sales by

A vendor's definition has conditions for when the client lists a sale at all, beside those for buying it. With `D1_SOCIAL=1` the
frontier adds two such flags when there is room after the missions: 4146 (the Gunsmith's Foundry Orders, Wednesday to Sunday
09:00 UTC, as in the client's calendar until June 2016) and 1763 (Petra's bounties, once The Taken War: Petra is done). Neither
has been seen working in the game.

The rest go into the account's own list (field [12], `vendors/listed.rs`), which the game reads for flags of kind 0 and 3 only: its
own fields for kind 1 (acquired, [10]) and kind 2 (licences, [14]) are laid over it afterwards (`0x28BC60`, passes 5, 4, 3). Not
seen in the game yet: 5602 and 3223 (the rank packages of Variks and Petra, while one waits), 3285 (Petra's Etheric Light
donation), 776 with one flag for each of Xûr's lists on his weekend (without 776 he lists all of them), 6691 to 6694 (Zavala's
SIVA Crisis bounties), 5804, 5810, 5842 and 5871 (Lord Shaxx's bounties of one match type each), one of each of Tyra Karn's
three lists of artifacts (5985 to 5992) and 6929 (Shiro-4's trade of Age of Triumph ornaments). Which of a list a week has is
ours. 5600 and 5601 offer Variks' two packages for the Challenge of the Elders (`investment/elders.rs`). The flag of a hand-in is on while the
character holds the item (ours, `investment/hand_ins.rs`): 4703 to 4707 (the first year's Exotic weapon bounties), 4791 (the Elder Cipher:
Variks' choice of weapon), 4817 (the Cult Ghost), 6044 to 6046 (Siege Engine Tech, Vosik Core, Aksis Core). So are 5106 to 5109 (the four relics of
the Sleeper Simulant) and 4768 (its core): in the list of 50 they stayed on until the next loading, and the Gunsmith kept asking.

## "Collect Reward" over a vendor

The mark is a row of message list `0x80A5FFF2` (`vendor_story_*`), shown in the Tower (1634) for as long as the character holds a
mission item of the first year: the item turns on its flag, 2249 to 2267 (`0x80A5E36A`), and the vendor's sale for it asks for
the same flag. Three of these items are taken by the Reef's Cryptarch only (418, above), but marked the Tower's: the Graven Codex
(2259, which marks the Vanguard too), the Archival Files (2265) and the Warmind Cell (2252). So in the Tower the account's own
list has these three with state 1, off, while the item is held (`listed::off_in_the_tower`). Not seen in the game yet.

## The week's modifiers

With `D1_MODIFIER_FLAGS=1` the responder adds the flags of the week as the live game has it (`activities/live-weeks.tsv`): the modifiers
(Nightfall 3417 to 3435, 7161, 7162; Heroic strikes 3436 to 3453; weekly story 6832 to 6849; Challenge of the Elders 5478 to
5495), the Nightfall's strike (3461 to 3471, 5496, 5639, 5732 to 5736, 6550 to 6552), the Elders' bosses (5452 to 5477), the story
list (6852 to 6856), the featured raid (6921 to 6924) and the weekly Crucible playlist (5806, 5812, 5859, 5862, 5884), so that the
Director's cards list them. The container holds 50 flags. Where they don't all fit, with the clock served (`D1_UNLOCK_CLOCK`), the flags the client's own
schedule leaves on for good (419, 433, 440 and 5998 of the default list) are left out to make room, and a group that does not
fit whole is not shown. See [the modifiers note](../notes/ps4-56578-modifiers-2026-12-28.md).

## Never serve these

Each ban comes as a pair, one flag from each of two ranges, and each activity's rule wants both of
its pair clear.

| Flags | Blocks | Seen as |
|---|---|---|
| 3389, 305 | All patrols (Cosmodrome, Venus, Mars, Moon, Dreadnaught, Plaguelands) | "banned" on the patrol node |
| 3390, 307 | Raids and the Prison of Elders / Challenge of the Elders (13 rows) | |
| 3391, 308 | The Tower, Vestian Outpost, Iron Temple, The Lighthouse | the Tower will not load |
| 3392, 309 | Story missions (86 rows) | "banned" on story missions; the expansions show "requires" |
| 3393, 310 | Strikes and strike playlists (25 rows) | strikes will not launch |
| 3874 | The Crucible (78 rows) | Crucible ban |
| 2838 | Read every frame by a settings check (0x546F20); when set, sign-in sends the Guardian into A Guardian Rises instead of orbit | |

For local testing only, the launcher's This PC profiles also serve flag 3914, which makes The Lighthouse selectable without a flawless Trials Passage. The hosted-session flag lists do not include it; a flawless Passage still opens the Lighthouse there.

The same profiles serve flag 2161, which the Heart of the Foundation emblem's own definition asks for (a redemption-code emblem; a This PC run let it be equipped). Hosted sessions do not.

The launcher's new-Guardian route served 305 and 3389 (added in October so the Director's Earth page
showed its nodes, before the patrol rule was read; see notes/ps4-56578-patrol-worlds-2026-12-07.md),
so a created Guardian was banned from every patrol. The default list above serves neither.

## Not covered

- **The Plaguelands' story missions do not show** with this list, although their rules pass (they
  need 5021, 5998 and 6029, and 309 / 3392 clear). Rise of Iron offers its missions through its
  quest line, so the missing piece is probably the quest, not a flag.
- **Ownership.** The client also has offer keys (docs: `ps4/design/signon-and-entitlement.md`). With
  no add-on packages it finds only the base game's. The flags above are enough for the Director and
  for launching; nothing here grants an offer key.

## An existing player store

The store keeps the list it was seeded with. A flag that joins the default list later is served to an existing Guardian as well
(since the raids' 1761, which older Guardians lacked); a flag that was cleared for it stays cleared. To change an
existing Guardian's list while the game runs, append one line to the run's `store-control.txt` (it applies from the next sign-in):

```
unlock -3389 -305 -309 -3392 -307 -310 +435 +830 +832 +833 +1761 +2667 +2669 +3912 +5015 +5436 +5987
```

## Finding a flag yourself

The emulator's `D1_FLAG_PROBE=1` logs flag reads. With `D1_FLAG_TRACE_FILE=<path>` (and
`D1_FLAG_TRACE_SECS=20`), creating that file at the Director logs every flag read and every
requirement result for 20 s: a `requirement NOT MET (site ...)` line follows the flag reads that
requirement made. See the emulator's `d1/README.md`.
