// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! The starter quest: "A Hunter/Titan/Warlock Rises", held from the first sign-on at step 0
//! ("Escape the Cosmodrome") and advanced to step 1 by A Guardian Rises' completion
//! (`D1_QUEST_STARTER=1`, default off; on in full-game and on our servers since 17 Dec).
//!
//! In the original a quest is one instanced quest-step item in a Quests slot (bucket `0x25`, character
//! scope; read from `vendor::BUCKETS`, the 01.29 measurement of slots 290-321, which is open on 56578
//! until a lab run shows the item in the Quests tab). The step is
//! identified only by the item's content index; the client finds the questline and the step's
//! position itself. Advancing is a server push: the old step is deleted (a deleted item, the slot
//! cleared), then the next step's instance is given. Here both ride the one `Snapshot` the other
//! investment services use (`give_instance`, `remove_instance`), so the push is the deletion, the
//! new item, then the profile.
//!
//! Which item is a step comes from the manifest (`rewards/tables/quests.tsv`: questline hash,
//! position) and the content index from `item-content-index.tsv`; no step is assumed to follow its
//! predecessor in the index. A step that cannot be resolved gives nothing and says why.
//!
//! The original gives step 0 at creation: 5981 in the live A Guardian Rises capture's grant for a new Warlock is, in that
//! build's (51539) own item list, the first step of A Warlock Rises (`starting-kit-retail.tsv`). Ours follows the created
//! Guardian's save, and a Guardian who signs on without it gets it then.
//! ⚠ Two models exist for quests; this uses the Snapshot (instances in the profile), never the legacy
//! `store::PlayerStore` objective counters: the original sends step swaps, not counters.
//!
//! `D1_QUEST_VALUES=1` (default off) serves every held questline's step as an unlock value, so the
//! vendor offers the step's turn-in, and ends the step on it. Which value is a line's and which
//! interaction turns a step in come from the vendors' own definitions (`quest-lines.tsv`,
//! `quest-turnins.tsv`, `d1-oracle vendor-sales write --quests-out`). A turn-in is refused unless
//! its other conditions hold against what the server serves, pays the step's rewards as a bounty's
//! turn-in does, and after a line's last step leaves nothing held.
//!
//! With the same knob a step ends when the mission or strike its own text names is finished
//! (`quest-missions.tsv`; no line's last step is one).
//!
//! A turn-in's sale is the step's reward, given free. A step several vendors turn in ends after the
//! last visit. Finished lines are remembered ([`DONE`]) and read as -1. The values are written into the
//! profile too, which the client reads after every push (503/205 only on travel: #1366, #1942).
//! The story lines no vendor offers start by themselves ([`STARTS`]).
//!
//! What this does not do (next work): counted steps (kills, patrols, items) do not end. Nothing in the
//! manifest's objective definitions names a counter's source.

use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::sync::{Mutex, OnceLock};

use serde_json::Value;

use super::snapshot::{element as el, Snapshot};
use super::store_io::{self, Committed};
use super::{Refusal, Status};
use crate::player_store::{create_if_new, profile_push_file, view, Identity, Store};

/// The responder knob: unset, empty or anything but `1` is off.
pub const KNOB: &str = "D1_QUEST_STARTER";

pub fn enabled() -> bool {
    std::env::var(KNOB).is_ok_and(|v| v.trim() == "1") && crate::player_store::enabled()
}

/// The character attribute that records the grant (no second grant).
const ATTR: &str = "investment.starter_quest";

/// A Guardian Rises, the activity index (the table's `164`, as `vendor::SIGNON_BACKFILL_ACTIVITY`).
pub const A_GUARDIAN_RISES: u16 = 164;

/// `(class, the questline's root item)`: the root's content index (`item-content-index.tsv`:
/// 7862 / 7854 / 7870). `class_type`: 0 Titan, 1 Hunter, 2 Warlock.
pub const ROOTS: [(u32, u16); 3] = [(0, 7862), (1, 7854), (2, 7870)];

/// One step's end: `(class, step, the activity whose completion ends it)`. Only rows with
/// evidence: step 0's objective is to reach a ship and leave for the City, which is A Guardian
/// Rises' last objective (FIND THE SHIP).
pub const STEP_ENDS: [(u32, u32, u16); 3] =
    [(0, 0, A_GUARDIAN_RISES), (1, 0, A_GUARDIAN_RISES), (2, 0, A_GUARDIAN_RISES)];

/// The responder knob for quest progress (the 503/205 unlock values and the turn-in): off unless `1`.
pub const VALUES_KNOB: &str = "D1_QUEST_VALUES";

pub fn values_enabled() -> bool {
    std::env::var(VALUES_KNOB).is_ok_and(|v| v.trim() == "1")
}

/// The character attribute with the hashes of the questlines it has finished.
const DONE: &str = "investment.quests_done";
/// The character attribute with the step each dropped line was at. The original's Abandoned Quests kiosk gives that one back.
/// Ours does ([`at_kiosk`]), but for the lines whose value the Director needs ([`crate::frontier::decides`]): those their giver has again, or
/// they come back with the next quest change.
const DROPPED: &str = "investment.quests_dropped";
/// The character attribute with the visits made of steps several vendors turn in: `line:step` -> objective bits.
const VISITS: &str = "investment.quest_visits";
/// Where the profile object keeps the character's unlock values: s32 by slot (`quest-lines.tsv`).
const PROFILE_VALUES: usize = 0x5DC0;

enum After {
    Starter,
    Line(u32),
    Done(&'static [u16]),
    /// From this level, below the next, or once one of these is done.
    Levels(u32, u32, &'static [u16]),
    /// One of these items is held.
    Holds(&'static [u32]),
    /// The subclass with this talent grid is worn and its super bought ([`PATHS`]).
    Super(u32),
}

/// The story lines no vendor offers, and what each follows (ours, from the lines' own order; The Taken
/// King's levels are those of `story-frontier.tsv`: its first mission opens at 25, and from 34 the line
/// counts as finished so that what follows it is open; held, it would close that again).
const STARTS: [(u32, After); 7] = [
    (0x1aa5_b459, After::Starter),                     // Nothing Left but the Fall
    (0x79eb_42ad, After::Done(&[168, 169, 607])),      // Against the Hive, after The Dark Within
    (0x3fe5_f79c, After::Done(&[180, 181, 522, 580])), // Fruit of the Garden, after Chamber of Night
    (0xfa11_fcd2, After::Levels(25, 34, &[273, 274, 547, 598])), // The Taken King; Regicide
    (HUSK_LINE, After::Holds(&super::husk::HUSKS_3)),  // The Crux of Darkness
    // Beauty in Destruction: the steps of Echoes of the Past call themselves `gjallarhorn_start`, and no vendor offers this one.
    (0x0e16_1b98, After::Line(ECHOES)),
    // Songs from the Void, whose first step brings a schematic nothing gives: ours, with a Thunderlord. Zavala offers Hymns of Fire after it.
    (0x1342_b22e, After::Holds(&[57_660_787, 3_191_797_831])),
];

const ECHOES: u32 = 0xded2_3b60;
const CULT_GHOST: u32 = 1_793_988_604;

/// The quest of each of the first six subclasses, by its talent grid: no vendor offers them. That one starts as its super is bought
/// is Project Golden Age's reading (a capture shows it for the Striker). In all six the super is the one node of row 0, column 3.
const PATHS: [(u32, u32); 6] = [
    (0xe823_4878, 4_027_063_972), // Striker
    (0xe13b_35d2, 1_457_455_054), // Defender
    (0x9ecf_24a9, 4_105_408_709), // Gunslinger
    (0xd15f_114e, 1_354_605_290), // Bladedancer
    (0xfc26_5f1f, 2_164_667_995), // Voidwalker
    (0x36c4_1ba0, 329_013_260),   // Sunsinger
];
/// "Complete the Path": every node of the subclass is bought.
const PATH_FULL: u32 = 5;

/// Rise of Iron, which starts as one of its first mission's activities ends, King of the Mountain. Zavala offers it after that mission,
/// but only while its value is 0, and from level 40 the lists say it is finished (`story-frontier.tsv`), which keeps the raid and the
/// Plaguelands open to everybody. Held, its own step counts, and they wait for its end as in the original; given up, they are open again.
/// So it never starts from what is finished already, and no Guardian loses them without playing that mission.
const RISE_OF_IRON: (u32, [u16; 3]) = (0x1854_6b24, [387, 388, 601]);

/// The year 3 Husk's quest, whose first step ends when the Husk becomes Eidolon Ally ([`upgraded`]).
const HUSK_LINE: u32 = 0xe1db_58b6;

/// The most items [`settle`] can give at once: each line above, a class line's start and its level step,
/// a subclass's start and its full grid, [`PASSED_REWARDS`], [`BUYS`], [`ARMSDAY`], [`WEEKDAYS`] [`TWO_GUARDIANS`]' level and three SIVA Engines.
pub(super) const STARTS_MAX: usize = STARTS.len() + 6 + BUYS.len() + ARMSDAY.len() + WEEKDAYS.len() + PASSED_REWARDS.len() + 1 + 3;

/// Each class's own quest, `(class, the line to 30, the line to 40)`: the first follows the starter quest,
/// the second the first.
const LEGENDS: [(u32, u32, u32); 3] = [(0, 0x0e19_2786, 0xa746_8999), (1, 0x3e94_52a2, 0x212b_ec2d), (2, 0x5550_e80f, 0x56b4_51f0)];
/// The levels their even steps ask for ("Reach Level 4."); each odd step is the talk after it.
const LEGEND_LEVELS: [u32; 5] = [4, 10, 15, 20, 30];
const LEGEND_LAST: u32 = 40;

/// The steps that ask for an item a vendor sells, `(line, step, item)`: "Acquire an Elders' Sigil from Variks" (Return to the
/// Prison) and "Purchase a "generous donation" for Tex Mechanica" (the line of The First Curse). Held, it ends them.
const BUYS: [(u32, u32, u32); 2] = [(0x14f7_f490, 2, 3595264322), (0x33c9_1451, 2, 2016212094)];

/// The steps that wait for an Armsday, a Wednesday (A Sword Reforged, one line for each element).
const ARMSDAY: [(u32, u32); 3] = [(0x6785_42a6, 2), (0xcc78_8bcf, 2), (0xfaf4_9cd8, 2)];
/// The others that wait for a day of the week, `(line, step, how many days it is before a Thursday)`: Imprecation for an Armsday, twice,
/// and Jolly Holliday for the weekly reset on a Tuesday.
const WEEKDAYS: [(u32, u32, u64); 3] = [(0x2865_0f19, 2, WEDNESDAY), (0x2865_0f19, 6, WEDNESDAY), (JOLLY_HOLLIDAY, 8, 2)];
const WEDNESDAY: u64 = 1;
const JOLLY_HOLLIDAY: u32 = 0x33c9_1451;

/// Blighted Worlds, whose one step is done with The Taken War on Earth, Venus and Mars.
const BLIGHTED_WORLDS: (u32, [u32; 3]) = (0x1b57_d5ce, [0x9471_2b7f, 0x851c_4765, 0xa395_c859]);
/// A Tale of Two Guardians; its step 3 asks for level 40.
const TWO_GUARDIANS: u32 = 0x4a05_3b0d;
/// Attune Memory of Jolder, Silimar, Felwinter, Timur, Skorri, Perun, Radegast and Gheleon: the flags 5969 to 5976 in that order.
const ARTIFACTS: [u32; 8] = [0xac39_b704, 0xac39_b705, 0xac39_b702, 0xac39_b703, 0xac39_b700, 0xac39_b701, 0xac39_b70e, 0xac39_b707];
/// Those Memories themselves, in the same order.
const MEMORIES: [u32; 8] = [0x9f45_2016, 0x9f45_2015, 0x9f45_2014, 0x9f45_2013, 0x9f45_2012, 0x9f45_2011, 0x9f45_2010, 0x9f45_201f];
/// Old Wolf, New Tricks; Saladin takes its first step with 6784.
const OLD_WOLF: u32 = 0x5f6f_cfa9;
/// The character attribute with the Unix second each of them was first seen: `line` -> time.
const WAITS: &str = "investment.quest_waits";

/// shortcut: steps of those lines nothing here sees the end of (a talk no vendor has an interaction for,
/// two visits to the Reef, the return to the Tower, the braziers of the Iron Temple) are passed over, until arrivals are handled.
const PASSED: [(u32, u32); 5] = [(RISE_OF_IRON.0, 3), (0x79eb_42ad, 0), (0x3fe5_f79c, 1), (0x3fe5_f79c, 5), (0x3fe5_f79c, 11)];

/// The weapons a step's own scene gives, which no content of the step and no sale names: `(line, step, item, level, the character
/// attribute that says it was given)`. Which step gives which is from the wikis of the time (Destinypedia, for Thorn the Fandom
/// one); the level is the one the weapon collection has for it (vendor-sales.tsv, vendor 42; that the scene's is the same is ours).
/// Fruit of the Garden's "A Hero's Return" lists a primary weapon, which the Stranger gives at the Tower.
const PASSED_REWARDS: [(u32, u32, u32, i32, &str); 5] = [
    (0x3fe5_f79c, 11, 261_727_865, super::packages::NO_SALE, "investment.strangers_rifle"), // The Stranger's Rifle
    (RISE_OF_IRON.0, 10, 1_623_420_384, 52, "investment.young_wolfs_howl"), // The Iron Tomb: The Young Wolf's Howl
    (0x0e16_1b98, 8, 3_564_229_425, 52, "investment.gjallarhorn"), // Beauty in Delivery: Gjallarhorn
    (0x2614_73d0, 2, 1_758_882_169, 52, "investment.khvostov"), // A Khvostov Rising: Khvostov 7G-0X
    (LIGHT_IN_THE_DARK, 4, 3_904_467_563, 52, "investment.thorn"), // Where It Began, the line's last step: Thorn
];

const LINES: &str = include_str!("../../../../../fixtures/56578/vendor/quest-lines.tsv");
const TURN_INS: &str = include_str!("../../../../../fixtures/56578/vendor/quest-turnins.tsv");
const STEP_XP: &str = include_str!("../../../../../fixtures/56578/vendor/quest-xp.tsv");
const MISSIONS: &str = include_str!("../../../../../fixtures/56578/vendor/quest-missions.tsv");

/// The generated tables, 56578.
struct Quests {
    /// The unlock value index of a questline, by its hash.
    values: HashMap<u32, u16>,
    /// The flag by which the kiosk has the line's step; none for a line it never has.
    abandoned: HashMap<u32, u16>,
    /// The line's slot in the profile's values ([`PROFILE_VALUES`]); none for an account's line.
    slots: HashMap<u32, usize>,
    /// `(vendor, interaction)` -> `(questline hash, the step it turns in, its other conditions, the sales
    /// it offers one of, the step's objective it is)`.
    turn_ins: HashMap<(u8, i16), (u32, u32, &'static str, Vec<i32>, usize)>,
    /// `questline hash` -> `(step, how far its value is ahead of 100 * (step + 1))`: five lines skip a number.
    ahead: HashMap<u32, BTreeMap<u32, u32>>,
    /// `(questline hash, step)` -> the activities whose completion ends it: any one of each mission named.
    missions: HashMap<(u32, u32), Vec<Vec<u16>>>,
    /// The step item's hash -> the experience and the `(progression, reputation)` it pays when it ends.
    pays: HashMap<u32, (u32, Vec<(u32, u32)>)>,
}

fn quests() -> &'static Quests {
    static Q: OnceLock<Quests> = OnceLock::new();
    Q.get_or_init(|| {
        // Comment and column-name lines do not parse as rows.
        let rows = |text: &'static str| text.lines().filter(|l| !l.starts_with('#')).map(|l| l.split('\t').collect::<Vec<_>>());
        let hash = |s: &str| -> Option<u32> { u32::from_str_radix(s.strip_prefix("0x")?, 16).ok() };
        let values: HashMap<u32, u16> = rows(LINES).filter_map(|f| Some((hash(f.first()?)?, f.get(1)?.parse::<u16>().ok()?))).collect();
        let (mut turn_ins, mut ahead) = (HashMap::new(), HashMap::<u32, BTreeMap<u32, u32>>::new());
        for f in rows(TURN_INS) {
            let row = || Some((f.first()?.parse::<u8>().ok()?, f.get(1)?.parse::<i16>().ok()?, hash(f.get(2)?)?, f.get(3)?.parse::<u32>().ok()?, *f.get(4)?, f.get(5)?.split(',').filter_map(|n| n.parse().ok()).collect()));
            let Some((vendor, a, line, by_value, conditions, sales)) = row() else { continue };
            let (step, objective) = values.get(&line).and_then(|v| objective_step(line, *v, by_value, conditions)).unwrap_or((by_value, 0));
            turn_ins.insert((vendor, a), (line, step, conditions, sales, objective));
            ahead.entry(line).or_default().insert(step, 100 * by_value.saturating_sub(step));
        }
        Quests {
            pays: rows(STEP_XP).filter_map(|f| {
                let pair = |p: &str| p.split_once(':').and_then(|(h, n)| Some((h.parse().ok()?, n.parse().ok()?)));
                Some((hash(f.first()?)?, (f.get(1)?.parse().ok()?, f.get(3)?.split(',').filter_map(pair).collect())))
            }).collect(),
            values,
            abandoned: rows(LINES).filter_map(|f| Some((hash(f.first()?)?, f.get(3)?.parse::<u16>().ok()?))).collect(),
            slots: rows(LINES).filter_map(|f| Some((hash(f.first()?)?, f.get(2)?.parse::<usize>().ok()?))).collect(),
            turn_ins,
            ahead,
            missions: rows(MISSIONS)
                .filter_map(|f| Some(((hash(f.first()?)?, f.get(1)?.parse::<u32>().ok()?), f.get(2)?.split(';').map(|m| m.split(',').filter_map(|a| a.parse().ok()).collect()).collect())))
                .collect(),
        }
    })
}

/// The `(step, objective of it)` a turn-in's first condition names: `v<index>=0`, the line's objectives
/// numbered through all its steps after the line's own value. `by_value` when that step has it.
fn objective_step(line: u32, value: u16, by_value: u32, conditions: &str) -> Option<(u32, usize)> {
    let index: usize = conditions.split(',').next()?.strip_prefix('v')?.strip_suffix("=0")?.parse().ok()?;
    let mut left = index.checked_sub(usize::from(value) + 1)?;
    let mut found = None;
    for (step, count) in objective_counts(line).into_iter().enumerate() {
        if left < count.max(1) && (found.is_none() || step as u32 == by_value) {
            found = Some((step as u32, left));
        }
        let Some(rest) = left.checked_sub(count) else { break };
        left = rest;
    }
    found
}

/// How many objectives each step of `line` has, by position.
fn objective_counts(line: u32) -> Vec<usize> {
    let of: BTreeMap<i32, usize> = crate::rewards::tables::tables().quests.values()
        .filter(|q| q.questline == line && q.position >= 0).map(|q| (q.position, q.objectives.len())).collect();
    of.into_values().collect()
}

/// The value the client reads for `line` at `step`. The First Firewall's place on the map asks for The Sleeper Stirs at 0
/// (`story-nodes.tsv`), so its first step, which sends there, reads 0 ([`super::sleeper::offer`] keeps it from being offered again).
fn value_at(line: u32, step: u32) -> u32 {
    if super::sleeper::first_mission((line, step)).is_some() {
        return 0;
    }
    let ahead = quests().ahead.get(&line).and_then(|a| a.range(..=step).next_back()).map_or(0, |a| *a.1);
    100 * (step + 1) + ahead
}

/// The questlines the character has finished.
fn done(s: &Snapshot) -> BTreeSet<u32> {
    s.attribute(DONE).and_then(Value::as_array).map(|a| a.iter().filter_map(|h| u32::try_from(h.as_u64()?).ok()).collect()).unwrap_or_default()
}

pub(super) fn is_done(s: &Snapshot, line: u32) -> bool {
    done(s).contains(&line)
}

fn mark_done(s: &mut Snapshot, line: u32) {
    let mut all = done(s);
    if all.insert(line) {
        s.set_attribute(DONE, all.into_iter().collect::<Vec<_>>().into());
    }
}

/// The objectives of `line`'s `step` already visited, as bits.
fn visits(s: &Snapshot, line: u32, step: u32) -> u64 {
    s.attribute(VISITS).and_then(|v| v.get(format!("{line}:{step}"))?.as_u64()).unwrap_or(0)
}

/// Whether a turn-in condition holds against what the server serves: `v<index>=<n>` an unlock value
/// (0 when not served), `f<index>` / `!f<index>` an unlock flag. Anything else is unchecked: false.
fn holds(condition: &str, values: &[(u16, u32)], flags: &[u16]) -> bool {
    let flag = |f: &str| f.parse::<u16>().ok().map(|f| flags.contains(&f));
    if let Some(f) = condition.strip_prefix("!f") {
        return flag(f) == Some(false);
    }
    if let Some(f) = condition.strip_prefix('f') {
        return flag(f) == Some(true);
    }
    let Some((index, want)) = condition.strip_prefix('v').and_then(|c| c.split_once('=')) else { return false };
    let (Ok(index), Ok(want)) = (index.parse::<u16>(), want.parse::<u32>()) else { return false };
    values.iter().find(|v| v.0 == index).map_or(0, |v| v.1) == want
}

/// The first of a row's other conditions (`-`: none) that does not hold.
fn unmet(conditions: &'static str, s: &Snapshot) -> Option<&'static str> {
    let (values, flags) = (values_of(s), served_flags());
    conditions.split(',').find(|c| *c != "-" && !holds(c, &values, &flags))
}

/// The unlock flags 503 and 205 serve: the store's list or `D1_UNLOCK_FLAGS`, else the default ten.
pub(crate) fn served_flags() -> Vec<u16> {
    crate::player_store::unlock_flag_spec()
        .map(|l| l.split(',').filter_map(|f| f.trim().parse().ok()).collect())
        .unwrap_or_else(|| d1_bap::UNLOCK_FLAGS_56578.to_vec())
}

/// Every held `(questline hash, step)`.
fn held_steps(s: &Snapshot) -> impl Iterator<Item = (u32, u32)> + '_ {
    let steps = &crate::rewards::tables::tables().quests;
    quest_slots(s).filter_map(|(content, _)| {
        let def = steps.get(&crate::content::item_hash(content)?)?;
        Some((def.questline, u32::try_from(def.position).ok()?))
    })
}

/// The lines as the client reads them: a held step's value ([`value_at`]; the visits made of it as 1),
/// then -1 for each finished line.
fn values_of(s: &Snapshot) -> Vec<(u16, u32)> {
    let mut out: Vec<(u16, u32)> = Vec::new();
    for (line, step) in held_steps(s) {
        let Some(&value) = quests().values.get(&line) else { continue };
        out.push((value, value_at(line, step)));
        let first = value + 1 + objective_counts(line).iter().take(step as usize).sum::<usize>() as u16;
        let seen = visits(s, line, step);
        out.extend((0..64).filter(|n| seen >> n & 1 == 1).map(|n| (first + n, 1)));
    }
    out.extend(at_kiosk(s).filter_map(|(line, step)| Some((*quests().values.get(&line)?, value_at(line, step)))));
    let held = out.len();
    out.extend(done(s).iter().filter_map(|l| Some((*quests().values.get(l)?, u32::MAX))));
    out[..held].sort_unstable();
    let mut seen = BTreeSet::new();
    out.retain(|v| seen.insert(v.0));
    out
}

/// The held and finished lines' values into the profile. A line given up that the kiosk does not have goes back to 0.
fn write_values(s: &mut Snapshot) {
    let values: HashMap<u16, u32> = values_of(s).into_iter().collect();
    for (line, &slot) in &quests().slots {
        let at = PROFILE_VALUES + 4 * slot;
        let Some(was) = s.profile.get(at..at + 4).map(|b| i32::from_le_bytes([b[0], b[1], b[2], b[3]])) else { continue };
        let now = match quests().values.get(line).and_then(|v| values.get(v)) {
            Some(v) => *v as i32,
            None if was >= 100 => 0,
            None => continue,
        };
        if now != was {
            s.profile[at..at + 4].copy_from_slice(&now.to_le_bytes());
            s.touch(super::snapshot::Touch::Profile);
        }
    }
}

/// The lines that ask for a mission again, so having done it before does not count: Variations on a Theme, and the three Hunger Pangs,
/// each of which asks for a harder version with an enemy of its own.
const AGAIN: [u32; 4] = [0xf8c7_d88d, 0x906c_d700, 0x906c_d701, 0x906c_d702];

fn any_done(s: &Snapshot, activities: &[u16]) -> bool {
    activities.iter().any(|a| s.completions.contains(a))
}

/// `line`'s `step` asks for a mission the character has finished. In the original the quest is what opens the mission; here the
/// Director shows them all, so it may well be done before the quest is taken. A step with a reward of its own is played for it.
fn mission_done(s: &Snapshot, line: u32, step: u32) -> bool {
    !AGAIN.contains(&line) && own_rewards(line, step).is_empty() && quests().missions.get(&(line, step)).is_some_and(|m| m.iter().all(|m| any_done(s, m)))
}

/// What a step's own list gives, `(content index, amount)`; the amount 0 is a preview of the line's.
fn own_rewards(line: u32, step: u32) -> Vec<(u16, u32)> {
    let row = line_step(line, step).ok().and_then(|c| crate::tables::tables().bounties.get(&c));
    row.map(|b| b.rewards.iter().copied().filter(|r| r.1 > 0).collect()).unwrap_or_default()
}

/// The first step of `line` at or after `step` that is still to do: not [`PASSED`], its mission not finished.
pub(super) fn next_open(s: &Snapshot, line: u32, step: u32) -> u32 {
    (step..).find(|n| !PASSED.contains(&(line, *n)) && !mission_done(s, line, *n)).unwrap_or(step)
}

/// The held steps whose mission was finished before the quest was taken end. As many as there are new items for; the rest with
/// the next [`settle`].
fn end_done_missions(s: &mut Snapshot, template: &[u8]) -> Vec<String> {
    let steps = &crate::rewards::tables::tables().quests;
    let done: Vec<(u32, u64, u32)> = quest_slots(s)
        .filter_map(|(content, instance)| {
            let def = steps.get(&crate::content::item_hash(content)?)?;
            Some((def.questline, instance, u32::try_from(def.position).ok()?))
        })
        .filter(|(line, _, step)| mission_done(s, *line, *step))
        .take(s.minted.len())
        .collect();
    done.into_iter().map(|(line, instance, step)| swap(s, line, instance, step, template).unwrap_or_else(|e| e)).collect()
}

/// The story lines that start by themselves and are due ([`STARTS`]), each once: at the step after the
/// last mission of it the character has finished, so nobody is sent back.
fn start_lines(s: &mut Snapshot, template: &[u8]) -> Vec<String> {
    let mut notes = Vec::new();
    let class = s.class_type;
    let own = LEGENDS.iter().find(|l| l.0 == class);
    let legends = own.into_iter().flat_map(|l| [(l.1, After::Starter), (l.2, After::Line(l.1))]).collect::<Vec<_>>();
    let paths = PATHS.map(|(line, grid)| (line, After::Super(grid)));
    for (line, after) in STARTS.iter().chain(&legends).chain(&paths) {
        let line = *line;
        let due = match after {
            After::Line(l) => is_done(s, *l),
            After::Starter => starter_line(s.class_type).is_some_and(|l| is_done(s, l)),
            After::Done(any) => any.iter().any(|a| s.completions.contains(a)),
            After::Levels(from, below, any) => crate::progression::character_level(&s.profile).is_some_and(|l| (*from..*below).contains(&l))
                || any.iter().any(|a| s.completions.contains(a)),
            After::Super(grid) => worn_grid(s, *grid).is_some_and(|bought| bought(&|n| n.row == 0 && n.column == 3)),
            After::Holds(any) => any.iter().any(|h| crate::content::item_index(*h).is_some_and(|c| !s.instances_of(c).is_empty())),
        };
        if !due || is_done(s, line) || held_line(s, line).is_some() || at_kiosk(s).any(|k| k.0 == line) {
            continue;
        }
        notes.push(start_line(s, line, template));
    }
    // A dropped line that no vendor gives (the first quest, one from a chest or an item) comes back by itself.
    let dropped: Vec<u32> = s.attribute(DROPPED).and_then(Value::as_object).into_iter().flat_map(|all| all.keys().filter_map(|l| l.parse().ok())).collect();
    for line in dropped.into_iter().filter(|l| !super::packages::offered(*l)) {
        if at_kiosk(s).all(|k| k.0 != line) && !is_done(s, line) && held_line(s, line).is_none() {
            notes.push(start_line(s, line, template));
        }
    }
    notes
}

/// Gives `line` at the step after the last of its missions that is finished.
fn start_line(s: &mut Snapshot, line: u32, template: &[u8]) -> String {
    let last = quests().missions.iter().filter(|(k, m)| k.0 == line && m.iter().all(|m| any_done(s, m))).map(|(k, _)| k.1).max();
    let step = next_open(s, line, last.map_or(0, |n| n + 1).max(dropped_at(s, line)));
    match line_step(line, step).and_then(|c| new_step(s, c, template)) {
        Ok(soid) => format!("quest {line:#010x} starts at step {step} as {soid:#x}"),
        Err(e) => format!("quest {line:#010x} not started: {e}"),
    }
}

/// The held steps that ask for an item the character holds end ([`BUYS`]).
fn end_bought_steps(s: &mut Snapshot, template: &[u8]) -> Vec<String> {
    let mut notes = Vec::new();
    for (line, step, item) in BUYS {
        let Some((instance, _)) = held_line(s, line).filter(|h| h.1 == step) else { continue };
        let held = crate::content::item_index(item).is_some_and(|c| s.quantity(c) > 0 || !s.instances_of(c).is_empty());
        if held {
            notes.push(swap(s, line, instance, step, template).unwrap_or_else(|e| e));
        }
    }
    notes
}

/// The current player bought something: a step of [`BUYS`] may end, queued as [`on_completed`]'s swap is.
pub fn on_bought() {
    if !enabled() || !values_enabled() {
        return;
    }
    let run = || -> anyhow::Result<Option<String>> {
        let _turn = crate::vendor::between_ops();
        let _one = LOCK.lock().map_err(|_| anyhow::anyhow!("lock poisoned"))?;
        let before = store_io::load(&[], STARTS_MAX)?;
        let mut after = before.clone();
        let mut notes = end_bought_steps(&mut after, &store_io::template());
        if notes.is_empty() {
            return Ok(None);
        }
        settle(&mut after, &store_io::template(), &mut notes);
        let note = notes.join("; ");
        queue(crate::players::current(), store_io::commit(&before, &after, &note)?);
        Ok(Some(note))
    };
    match run() {
        Ok(None) => {}
        Ok(Some(n)) => tracing::warn!("      ⭐ {n}"),
        Err(e) => tracing::warn!("      ⛔ quest: a purchase was not counted: {e:#}"),
    }
}

/// Whether all nodes `of` a kind are bought in the worn subclass with the talent grid `grid`; `None`: another one is worn.
fn worn_grid(s: &Snapshot, grid: u32) -> Option<impl Fn(&dyn Fn(&crate::rewards::tables::NodeDef) -> bool) -> bool + '_> {
    let worn = s.equipped().into_iter().find(|i| s.content_of(*i).and_then(super::talents::item_def).is_some_and(|d| d.talent_grid == grid))?;
    let (element, def) = (s.elements.get(&worn)?, crate::rewards::tables::tables().grids.get(&grid)?);
    Some(move |of: &dyn Fn(&crate::rewards::tables::NodeDef) -> bool| {
        def.nodes.iter().filter(|n| of(n)).all(|n| element.get(el::NODE_STATES + n.index as usize).is_some_and(|b| *b > 0))
    })
}

/// A node of a subclass was bought: its quest starts, or its step "Complete the Path" ends.
pub(super) fn subclass_bought(s: &mut Snapshot, item: u64, template: &[u8]) -> String {
    let grid = s.content_of(item).and_then(super::talents::item_def).map_or(0, |d| d.talent_grid);
    let mut notes = Vec::new();
    if enabled() && PATHS.iter().any(|p| p.1 == grid) {
        settle(s, template, &mut notes);
    }
    notes.iter().map(|n| format!("; {n}")).collect()
}

/// The held steps end that ask for a whole subclass, for other lines, or for a day of the week since they were first seen (`now`: Unix seconds).
/// shortcut: the day is seen at the next quest change, mission end or sign-on.
fn end_waits(s: &mut Snapshot, template: &[u8], now: u64) -> Vec<String> {
    // the week's reset, 09:00 UTC; the first day of 1970 was a Thursday
    let days = |t: u64, before: u64| t.saturating_sub(9 * 3600) / 86_400 + before;
    let mut ended: Vec<(u32, u32)> = PATHS.iter().filter(|p| worn_grid(s, p.1).is_some_and(|bought| bought(&|n| n.column > 0))).map(|p| (p.0, PATH_FULL)).collect();
    let mut seen = s.attribute(WAITS).and_then(Value::as_object).cloned().unwrap_or_default();
    let before = seen.clone();
    let waiting: Vec<_> = ARMSDAY.map(|(line, step)| (line, step, WEDNESDAY)).into_iter().chain(WEEKDAYS)
        .filter(|w| held_line(s, w.0).is_some_and(|h| h.1 == w.1)).collect();
    seen.retain(|key, _| waiting.iter().any(|w| w.0.to_string() == *key));
    for (line, step, day) in waiting {
        let since = seen.entry(line.to_string()).or_insert(now.into()).as_u64().unwrap_or(now);
        if day == WEDNESDAY && days(now, day) % 7 == 0 || days(now, day) / 7 > days(since, day) / 7 {
            ended.push((line, step));
        }
    }
    if BLIGHTED_WORLDS.1.iter().all(|l| is_done(s, *l)) {
        ended.push((BLIGHTED_WORLDS.0, 0));
    }
    if seen != before {
        s.set_attribute(WAITS, seen.into());
    }
    let held: Vec<_> = ended.into_iter().filter_map(|(line, step)| Some((line, step, held_line(s, line).filter(|h| h.1 == step)?.0))).collect();
    held.into_iter().map(|(line, step, instance)| swap(s, line, instance, step, template).unwrap_or_else(|e| e)).collect()
}

/// The unlock flags by which a vendor offers a quest that the client does not set itself. What each stands for is ours, read from the
/// offers' conditions and from guides of the time; none is known from the content.
pub(crate) fn offer_flags(s: &Store) -> Vec<u16> {
    let c = s.chr();
    let Some(profile) = c.profile_object.clone().filter(|_| values_enabled()) else { return Vec::new() };
    let attributes = c.attributes.iter().filter(|(k, _)| *k == DONE).map(|(k, v)| (k.clone(), v.clone())).collect();
    offered(&Snapshot { profile, attributes, completions: c.completions.keys().copied().collect(), ..Default::default() })
}

/// Jagged Purpose, and the quest Eris gives for it, A Light in the Dark (Thorn).
const JAGGED_PURPOSE: u32 = 246_897_088;
const LIGHT_IN_THE_DARK: u32 = 0x7a5c_38f9;

/// The Jagged Purpose the held quest was given for. That she takes it is ours: nothing else does, and its text only says that
/// she may have interest. In [`settle`], so that who already has both loses it too.
fn hand_over_purpose(s: &mut Snapshot) -> Option<String> {
    let purpose = crate::content::item_index(JAGGED_PURPOSE)?;
    let given = s.quantity(purpose) > 0 && (held_line(s, LIGHT_IN_THE_DARK).is_some() || is_done(s, LIGHT_IN_THE_DARK));
    given.then(|| s.take(purpose, s.quantity(purpose)).map_or_else(|e| e, |()| "the Jagged Purpose is Eris's".into()))
}

/// Whether a bounty may give `item`: of a Jagged Purpose one, and none once its quest is held or done.
pub(super) fn of_use(s: &Snapshot, item: u16) -> bool {
    crate::content::item_hash(item) != Some(JAGGED_PURPOSE)
        || s.quantity(item) == 0 && held_line(s, LIGHT_IN_THE_DARK).is_none() && !is_done(s, LIGHT_IN_THE_DARK)
}

/// The Court of Oryx, and Eris's free rune for it: she offers the rune while 5099 is off (vendor 30, interaction 16).
const COURT_OF_ORYX: u32 = 0xeb11_efd6;
fn rune_key() -> String {
    crate::vendors::purchase::free_key(30, 44)
}

/// The Calcified Fragments the Dreadnaught's map has.
const PLACED: usize = 33;

/// The same for the quests whose flags nothing else here sets, a group for each: last in the list, so that they take no mission's place.
/// All of these reasons are ours, except The Vanguard's Hand, which the offer itself asks for.
pub(crate) fn late_offers(s: &Store, now: u64) -> Vec<Vec<u16>> {
    let c = s.chr();
    let Some(profile) = c.profile_object.clone().filter(|_| values_enabled()) else { return Vec::new() };
    let attributes = c.attributes.iter().filter(|(k, _)| *k == DONE || **k == rune_key()).map(|(k, v)| (k.clone(), v.clone())).collect();
    offered_late(&Snapshot { profile, attributes, completions: c.completions.keys().copied().collect(), ..Default::default() }, now)
}

fn offered_late(s: &Snapshot, now: u64) -> Vec<Vec<u16>> {
    let finished = |name: &str| crate::tables::tables().activities.values().any(|a| a.name == name && s.completions.contains(&a.index));
    let open = |line: u32| !is_done(s, line) && held_line(s, line).is_none();
    let (regicide, iron_tomb) = (finished("Regicide"), finished("The Iron Tomb"));
    let of = [
        (vec![5092], BLIGHTED_WORLDS.0, BLIGHTED_WORLDS.1.iter().any(|l| !open(*l))),
        (vec![5099, 5100], COURT_OF_ORYX, regicide),
        (vec![5104], 0x6b20_67f5, is_done(s, 0x2add_f94e)),     // Lost and Found, after The Vanguard's Hand
        (vec![6291], 0x2614_73d0, iron_tomb),                   // We Found a Rifle
        (vec![5173], TWO_GUARDIANS, starter_line(s.class_type).is_some_and(|l| is_done(s, l))),
    ];
    let mut out: Vec<_> = of.into_iter().filter(|(_, line, due)| *due && open(*line)).map(|f| f.0).collect();
    // The rune was given: without this she offers it for good and answers nothing.
    if s.attribute(&rune_key()).is_some() && !open(COURT_OF_ORYX) {
        out.push(vec![5099]);
    }
    // One Artifact at a time, another each week: of those the Guardian has, if there is one.
    let mut left: Vec<u16> = (5969..).zip(ARTIFACTS).filter(|(_, line)| !is_done(s, *line)).map(|f| f.0).collect();
    let has = |flag: &u16| crate::content::item_index(MEMORIES[usize::from(flag - 5969)]).is_some_and(|c| !s.instances_of(c).is_empty());
    if left.iter().any(has) {
        left.retain(has);
    }
    if iron_tomb && !left.is_empty() && ARTIFACTS.iter().all(|l| held_line(s, *l).is_none()) {
        out.push(vec![left[(now / (7 * 86_400)) as usize % left.len()]]);
    }
    if held_line(s, OLD_WOLF).is_some_and(|h| h.1 == 0) && super::counts::has_on(s, "saladin") {
        out.push(vec![6784]);
    }
    out
}

fn offered(s: &Snapshot) -> Vec<u16> {
    let finished = |name: &str| crate::tables::tables().activities.values().any(|a| a.name == name && s.completions.contains(&a.index));
    let holds = |item: u32| crate::content::item_index(item).is_some_and(|c| (0..super::snapshot::PROFILE_SLOTS).any(|n| s.profile_slot(n).0 == c));
    // the fifty Calcified Fragments' bytes (`calcified-fragments.tsv`)
    let first = crate::progression::layout::COMPLETIONS + 1081;
    let fragments = s.profile.get(first..first + 50).map_or(0, |b| b.iter().filter(|f| **f == 2).count());
    let edges = [4_100_639_361, 4_100_639_360, 4_100_639_363]; // Arc, Sol and Void Edge
    let mut of = vec![
        (6207, ECHOES, finished("The Iron Tomb")),
        (5086, 0x3d10_fc52, finished("Paradox") && !holds(CULT_GHOST)), // Not Forged in Light: the ghost is handed in first
        (6107, LIGHT_IN_THE_DARK, holds(JAGGED_PURPOSE)),
        (4780, 0xb7f9_ada8, fragments > 0),       // Shattered Past
        (5075, AGAIN[1], fragments >= 15),
        (5076, AGAIN[2], fragments >= 30),
        // In the original 45: of the fifty the map places 33 (`calcified-fragments.tsv`), so all of those is ours.
        (5077, AGAIN[3], fragments >= PLACED),
    ];
    // A Sword Reforged: first for any of the three swords, then the line of its element.
    // shortcut: the 280 Attack the guides name is not asked for.
    let sharpened = is_done(s, 0x9219_0b3e);
    for ((flag, sword), line) in [5161, 5162, 5163].into_iter().zip(edges).zip(ARMSDAY.map(|a| a.0)) {
        of.push((flag, line, holds(sword)));
        of.push((5159, line, sharpened && holds(sword)));
    }
    let mut out: Vec<u16> = of.into_iter().filter(|(_, line, due)| *due && !is_done(s, *line) && held_line(s, *line).is_none()).map(|f| f.0).collect();
    out.sort_unstable();
    out.dedup();
    out
}

/// The held steps that ask for a level the character has end.
/// shortcut: seen at the next quest change, mission end or sign-on, not at the level-up itself.
fn end_level_steps(s: &mut Snapshot, template: &[u8]) -> Vec<String> {
    let (class, level) = (s.class_type, crate::progression::character_level(&s.profile).unwrap_or(0));
    let mut notes = Vec::new();
    for (line, need) in LEGENDS.iter().filter(|l| l.0 == class)
        .flat_map(|l| LEGEND_LEVELS.iter().enumerate().map(|(n, need)| ((l.1, 2 * n as u32), *need)).chain([((l.2, 0), LEGEND_LAST), ((TWO_GUARDIANS, 3), LEGEND_LAST)]))
    {
        let Some((instance, _)) = held_line(s, line.0).filter(|h| h.1 == line.1 && level >= need) else { continue };
        notes.push(swap(s, line.0, instance, line.1, template).unwrap_or_else(|e| e));
    }
    notes
}

/// After any quest change: the lines now due are started and the values written.
pub(super) fn settle(s: &mut Snapshot, template: &[u8], notes: &mut Vec<String>) {
    if !values_enabled() {
        return;
    }
    notes.extend(start_lines(s, template));
    notes.extend(end_level_steps(s, template));
    notes.extend(end_bought_steps(s, template));
    notes.extend(end_waits(s, template, crate::player_store::unix_now()));
    notes.extend(pay_passed(s, template));
    notes.extend(hand_over_purpose(s));
    notes.extend(end_done_missions(s, template));
    notes.extend(super::siva::supply(s, template));
    super::sleeper::offer(s);
    write_values(s);
    super::bounties::live_order(&mut s.log);
}

/// [`PASSED_REWARDS`], once each, to who is past the step; with no room for one the next [`settle`] tries again.
fn pay_passed(s: &mut Snapshot, template: &[u8]) -> Vec<String> {
    PASSED_REWARDS.iter().filter_map(|&(line, step, item, level, paid)| {
        let past = is_done(s, line) || held_line(s, line).is_some_and(|h| h.1 > step);
        if !past || s.attribute(paid).is_some() {
            return None;
        }
        let content = crate::content::item_index(item)?;
        let soid = s.give_reward(content, super::packages::at_level(template, content, level)).ok()?;
        s.set_attribute(paid, true.into());
        Some(format!("quest {line:#010x}: step {step}'s reward {item} given as {soid:#x}"))
    }).collect()
}

/// `(content index, instance)` of every item in the Quests slots.
fn quest_slots(s: &Snapshot) -> impl Iterator<Item = (u16, u64)> + '_ {
    bucket_slots(s, 0x25)
}

/// The activities the quest steps held in this profile ask for.
pub(crate) fn asked_missions(profile: &[u8]) -> Vec<u16> {
    let s = Snapshot { profile: profile.to_vec(), ..Default::default() };
    let steps = &crate::rewards::tables::tables().quests;
    let held = quest_slots(&s).filter_map(|(content, _)| steps.get(&crate::content::item_hash(content)?)).map(|d| (d.questline, d.position as u32));
    held.flat_map(|at| quests().missions.get(&at).into_iter().flatten().flatten().copied().chain(super::sleeper::first_mission(at))).collect()
}

/// Every step that asks for a mission: what its line's value reads at that step, and the mission.
#[cfg(test)]
pub(crate) fn asking() -> Vec<((u16, u32), u16)> {
    let of = quests().missions.iter().flat_map(|(at, m)| m.iter().flatten().map(|a| (*at, *a)));
    of.chain(super::sleeper::first_mission((super::sleeper::LINE, 0)).map(|a| ((super::sleeper::LINE, 0), a)))
        .filter_map(|((line, step), a)| Some(((*quests().values.get(&line)?, value_at(line, step)), a))).collect()
}

pub(super) fn bucket_slots(s: &Snapshot, bucket: u8) -> impl Iterator<Item = (u16, u64)> + '_ {
    let (first, count, _) = crate::vendor::bucket(bucket).unwrap_or_default();
    (first..first + count).filter_map(move |slot| {
        let (content, instance, ..) = s.profile_slot(slot);
        (instance != 0).then_some((content, instance))
    })
}

/// What 503/205 have to say of the playing character's quests beside `story`, the mission table's values.
/// The client writes those lists over the profile's values (its sources run from 12 down to 0: the
/// profile is 7, the lists 6 and 5) and asks for them on travel only, so a line the profile speaks for
/// is left out: served, it would keep the old step until the next travel (#1366, #1942).
pub fn serve_values(story: &mut Vec<(u16, u32)>) {
    if !values_enabled() {
        return;
    }
    let held = crate::player_store::view(|s| {
        let profile = s.chr().profile_object.clone()?;
        let class_type = crate::player_store::guardian_class(Some(&profile)).unwrap_or(0).into();
        let attributes = s.chr().attributes.iter().filter(|(k, _)| [DONE, DROPPED, VISITS].contains(&k.as_str())).map(|(k, v)| (k.clone(), v.clone())).collect();
        Some(values_of(&Snapshot { profile, class_type, attributes, ..Default::default() }))
    }).flatten().unwrap_or_default();
    beside(story, held);
}

fn beside(story: &mut Vec<(u16, u32)>, held: Vec<(u16, u32)>) {
    let in_profile: BTreeSet<u16> = quests().slots.keys().filter_map(|l| quests().values.get(l).copied()).collect();
    story.retain(|v| !held.iter().any(|h| h.0 == v.0));
    story.extend(held.into_iter().filter(|v| !in_profile.contains(&v.0)));
    story.sort_unstable();
}

/// The content index of step `step` (0-based) of `class`'s starter questline, by the manifest's
/// own position, never by index arithmetic.
pub fn step_content(class: u32, step: u32) -> Result<u16, String> {
    let root = ROOTS.iter().find(|r| r.0 == class).ok_or_else(|| format!("class {class} has no starter questline"))?.1;
    let line = crate::content::item_hash(root).ok_or_else(|| format!("questline root {root} has no item hash"))?;
    line_step(line, step)
}

/// The content index of step `step` of the questline whose item hash is `line`.
pub(super) fn line_step(line: u32, step: u32) -> Result<u16, String> {
    let def = crate::rewards::tables::tables().quests.values()
        .find(|q| q.questline == line && q.position == step as i32)
        .ok_or_else(|| format!("questline {line} lists no step at position {step}"))?;
    crate::content::item_index(def.hash).ok_or_else(|| format!("step {} (hash {}) has no content index", step, def.hash))
}

/// Every step of the questline `line` that exists, by position, with its content index when it has one.
fn line_steps(line: u32) -> Vec<u16> {
    (0..).map_while(|n| line_step(line, n).ok()).collect()
}

/// An item of questline `line` the character holds: `(instance, step)`.
pub(super) fn held_line(s: &Snapshot, line: u32) -> Option<(u64, u32)> {
    let steps = line_steps(line);
    let found = quest_slots(s).find_map(|(content, instance)| {
        let step = steps.iter().position(|c| *c == content)?;
        Some((instance, step as u32))
    });
    found
}

/// The questline hash of `class`'s starter quest.
pub(super) fn starter_line(class: u32) -> Option<u32> {
    crate::content::item_hash(ROOTS.iter().find(|r| r.0 == class)?.1)
}

/// An item of `class`'s starter questline the character holds: `(instance, step)`.
pub fn held(s: &Snapshot, class: u32) -> Option<(u64, u32)> {
    held_line(s, starter_line(class)?)
}

pub(super) fn new_step(s: &mut Snapshot, content: u16, template: &[u8]) -> Result<u64, String> {
    let soid = s.minted.first().copied().unwrap_or(0);
    let element = crate::rewards::item_instance::quest_step_element(template, soid, content).map_err(|e| format!("{e:#}"))?;
    s.give_instance(content, element)
}

/// The first sign-on grant (our stand-in): step 0 of the character's class into the first free
/// Quests slot, once. `agr_done`: A Guardian Rises is completed, so step 1 is given instead. Nothing happens when the grant was made before, when the character already holds an item
/// of the questline (that is recorded as the grant), or when step 0 cannot be resolved (`Err`).
pub fn grant_first(s: &mut Snapshot, template: &[u8], agr_done: bool) -> Result<String, String> {
    if s.attribute(ATTR).is_some() {
        return Ok("starter quest: already granted".into());
    }
    let class = s.class_type;
    let step0 = step_content(class, 0).map_err(|e| format!("starter quest: class {class}: {e}; nothing granted"))?;
    // A Guardian Rises is done: the character is past step 0 and is given step 1 directly.
    let (n, content) = if agr_done {
        (1, step_content(class, 1).map_err(|e| format!("starter quest: class {class}: {e}; nothing granted"))?)
    } else {
        (0, step0)
    };
    if let Some((instance, step)) = held(s, class) {
        s.set_attribute(ATTR, Value::String("held".into()));
        return Ok(format!("starter quest: step {step} is held as {instance:#x}; recorded"));
    }
    let soid = new_step(s, content, template).map_err(|e| format!("starter quest: step {n} ({content}) not given: {e}"))?;
    super::bounties::live_order(&mut s.log);
    s.set_attribute(ATTR, Value::String("granted".into()));
    Ok(format!("starter quest: step {n} ({content}) given as {soid:#x}"))
}

/// The swap: `activity` completed. Every held step that [`STEP_ENDS`] or, with `missions`, its own
/// text ends with it is deleted and the next one given (the freed slot is the first free one, so it
/// is reused). `Ok(None)`: nothing to advance. A step's own reward is paid (Blighted Chalice's sword); with no room for it
/// the step stays, to be played again.
pub fn advance(s: &mut Snapshot, activity: u16, missions: bool, template: &[u8]) -> Result<Option<String>, String> {
    let steps = &crate::rewards::tables::tables().quests;
    let starter = starter_line(s.class_type);
    let ended: Vec<(u32, u64, u32)> = quest_slots(s)
        .filter_map(|(content, instance)| {
            let def = steps.get(&crate::content::item_hash(content)?)?;
            let (line, step) = (def.questline, u32::try_from(def.position).ok()?);
            let by_row = starter == Some(line) && STEP_ENDS.contains(&(s.class_type, step, activity));
            let by_text = missions && quests().missions.get(&(line, step)).is_some_and(|m| {
                m.iter().any(|m| m.contains(&activity)) && m.iter().all(|m| m.contains(&activity) || any_done(s, m))
            });
            (by_row || by_text).then_some((line, instance, step))
        })
        .collect();
    let mut notes = Vec::new();
    if missions {
        notes.extend(one_of_two(s, activity));
    }
    for (line, instance, step) in ended {
        let mut after = s.clone();
        notes.push(swap(&mut after, line, instance, step, template)?);
        let element = |c| super::packages::at_level(template, c, super::packages::NO_SALE);
        if super::bounties::pay(&mut after, &own_rewards(line, step), store_io::curves().as_ref(), &element, &mut notes) {
            *s = after;
        } else {
            notes.push("no room for the reward: the step stays".into());
        }
    }
    if missions {
        super::sleeper::finished(s, activity, template, &mut notes);
        let (line, first) = RISE_OF_IRON;
        if first.contains(&activity) && values_enabled() && !is_done(s, line) && held_line(s, line).is_none() {
            notes.push(start_line(s, line, template));
        }
    }
    settle(s, template, &mut notes);
    Ok((!notes.is_empty()).then(|| notes.join("; ")))
}

/// The first of the missions a held step names is finished: its objective is, and the step waits for the other.
fn one_of_two(s: &mut Snapshot, activity: u16) -> Vec<String> {
    let mut notes = Vec::new();
    for (content, instance) in quest_slots(s).collect::<Vec<_>>() {
        let Some(named) = held_step(content).and_then(|at| quests().missions.get(&at)).filter(|m| m.len() > 1) else { continue };
        let Some(n) = named.iter().position(|m| m.contains(&activity)) else { continue };
        let Some(mut e) = s.elements.get(&instance).cloned() else { continue };
        if super::bounties::set_objective(content, &mut e, n, 1).is_ok() {
            s.set_element(instance, e);
            notes.push(format!("quest step {content}: mission {} of {}", n + 1, named.len()));
        }
    }
    notes
}

/// `weapon` is about to become the next one: a year 3 Husk ends the first step of its quest, started here if it was not yet.
pub(super) fn upgraded(s: &mut Snapshot, weapon: u32, template: &[u8]) -> String {
    if !values_enabled() || !super::husk::HUSKS_3.contains(&weapon) {
        return String::new();
    }
    let mut notes = Vec::new();
    settle(s, template, &mut notes);
    if let Some((instance, step)) = held_line(s, HUSK_LINE).filter(|h| h.1 == 0) {
        notes.push(swap(s, HUSK_LINE, instance, step, template).unwrap_or_else(|e| e));
        settle(s, template, &mut notes);
    }
    notes.iter().map(|n| format!("; {n}")).collect()
}

/// The most items the quest steps that name `activity` can give: the next step each, and their own rewards.
fn ended_by(activity: u16) -> usize {
    quests().missions.iter().filter(|(_, m)| m.iter().flatten().any(|a| *a == activity)).map(|(k, _)| 1 + own_rewards(k.0, k.1).len()).sum()
}

fn has_next(line: u32, step: u32) -> bool {
    crate::rewards::tables::tables().quests.values().any(|q| q.questline == line && q.position == step as i32 + 1)
}

/// The objectives of `line`'s `step` that vendors turn in, as bits.
fn visit_mask(line: u32, step: u32) -> u64 {
    quests().turn_ins.values().filter(|t| t.0 == line && t.1 == step).fold(0, |m, t| m | 1 << t.4.min(63))
}

/// Whether a vendor or a mission ends objective `slot` of the quest step `content`.
pub(super) fn ends_here(content: u16, slot: usize) -> bool {
    values_enabled() && held_step(content).is_some_and(|at| visit_mask(at.0, at.1) >> slot.min(63) & 1 == 1 || quests().missions.contains_key(&at))
}

/// The quest step `content` was dropped: the kiosk has it from now on, or its giver offers it again.
pub(super) fn dropped(s: &mut Snapshot, content: u16) {
    let Some((line, step)) = held_step(content) else { return };
    let mut all = s.attribute(DROPPED).and_then(Value::as_object).cloned().unwrap_or_default();
    all.insert(line.to_string(), step.into());
    s.set_attribute(DROPPED, all.into());
    if let Some(mut all) = s.attribute(VISITS).and_then(Value::as_object).cloned() {
        all.remove(&format!("{line}:{step}"));
        s.set_attribute(VISITS, all.into());
    }
    if values_enabled() {
        write_values(s);
    }
}

/// Abandoned Quests, in the Tower: it has a line at its step while the line's value says that step and its flag is on.
pub(crate) const KIOSK: u8 = 34;

/// The dropped `(line, step)`s the kiosk has.
fn at_kiosk(s: &Snapshot) -> impl Iterator<Item = (u32, u32)> + '_ {
    let all = s.attribute(DROPPED).and_then(Value::as_object).filter(|_| values_enabled());
    all.into_iter().flatten().filter_map(|(line, step)| Some((line.parse::<u32>().ok()?, step.as_u64()? as u32))).filter(|&(line, _)| {
        let q = quests();
        q.abandoned.contains_key(&line) && q.values.get(&line).is_some_and(|v| !crate::frontier::decides(*v)) && !is_done(s, line) && held_line(s, line).is_none()
    })
}

/// The character's quests and what it noted of them, without the rest.
fn quests_of(s: &Store) -> Option<Snapshot> {
    let profile = s.chr().profile_object.clone()?;
    let attributes = s.chr().attributes.iter().filter(|(k, _)| [DONE, DROPPED].contains(&k.as_str())).map(|(k, v)| (k.clone(), v.clone())).collect();
    Some(Snapshot { profile, attributes, ..Default::default() })
}

/// The flags of the lines that wait at the kiosk.
pub(crate) fn kiosk_flags(s: &Store) -> Vec<u16> {
    quests_of(s).map(|q| at_kiosk(&q).filter_map(|k| quests().abandoned.get(&k.0).copied()).collect()).unwrap_or_default()
}

/// Whether the kiosk has the quest step `content` for this character.
pub(crate) fn waits_at_kiosk(content: u16) -> bool {
    crate::player_store::view(quests_of).flatten().is_some_and(|q| held_step(content).is_some_and(|at| at_kiosk(&q).any(|k| k == at)))
}

/// The step at which `line` was dropped, 0 if it never was.
pub(super) fn dropped_at(s: &Snapshot, line: u32) -> u32 {
    s.attribute(DROPPED).and_then(|v| v.get(line.to_string())?.as_u64()).map_or(0, |n| n as u32)
}

/// The held instance whose objective an interaction would mark ([`turn_in`] of a step several vendors
/// turn in): its element has to be loaded.
pub(super) fn visited_instance(vendor: u8, a: i16) -> Option<u64> {
    let &(line, step, ..) = quests().turn_ins.get(&(vendor, a)).filter(|t| values_enabled() && visit_mask(t.0, t.1).count_ones() > 1)?;
    crate::player_store::view(|s| {
        let profile = s.chr().profile_object.clone()?;
        held_line(&Snapshot { profile, ..Default::default() }, line).filter(|h| h.1 == step).map(|h| h.0)
    }).flatten()
}

/// Whether interaction `a` is a turn-in that offers `sale` (-1: one that offers none).
pub(super) fn turn_in_offers(vendor: u8, a: i16, sale: i32) -> bool {
    quests().turn_ins.get(&(vendor, a)).is_some_and(|t| if t.3.is_empty() { sale == -1 } else { t.3.contains(&sale) })
}

/// The sale of a turn-in that offers exactly one.
pub(super) fn only_reward(vendor: u8, a: i16) -> Option<i32> {
    quests().turn_ins.get(&(vendor, a)).and_then(|t| if let [sale] = t.3[..] { Some(sale) } else { None })
}

/// Whether a quest step's turn-in gives this sale as its reward.
pub(crate) fn is_reward(vendor: u8, sale: u16) -> bool {
    quests().turn_ins.iter().any(|(k, t)| k.0 == vendor && t.3.contains(&i32::from(sale)))
}

/// A vendor's turn-in of a held step: its conditions checked, the step swapped, its rewards paid with
/// `gifts` (what the sale taken holds: content, amount, level shown) and its completion recorded. A step several
/// vendors turn in is swapped at the last visit. `Ok(None)`: the interaction turns in nothing held.
pub fn turn_in(s: &mut Snapshot, vendor: u8, a: i16, gifts: &[(u16, u32, i32)], template: &[u8]) -> Result<Option<String>, Refusal> {
    let Some(&(line, step, conditions, _, objective)) = quests().turn_ins.get(&(vendor, a)) else { return Ok(None) };
    let Some((instance, _)) = held_line(s, line).filter(|h| h.1 == step) else { return Ok(None) };
    if let Some(c) = unmet(conditions, s) {
        let why = format!("quest {line:#010x} step {step}: condition {c} of vendor {vendor} interaction {a} does not hold or cannot be checked; not advanced");
        return Err(Refusal::new(Status::NotAvailable, why));
    }
    let content = s.content_of(instance).unwrap_or_default();
    let row = crate::tables::tables().bounties.get(&content);
    let mut after = s.clone();
    super::sleeper::pay_frame(&mut after, line, step)?;
    let mut notes = Vec::new();
    let mask = visit_mask(line, step);
    let seen = visits(s, line, step) | 1 << objective.min(63);
    let ends = seen & mask == mask;
    if mask.count_ones() > 1 {
        let mut all = s.attribute(VISITS).and_then(Value::as_object).cloned().unwrap_or_default();
        if ends {
            all.remove(&format!("{line}:{step}"));
        } else {
            all.insert(format!("{line}:{step}"), seen.into());
        }
        after.set_attribute(VISITS, all.into());
        notes.push(format!("quest {line:#010x} step {step}: visit {} of {}", (seen & mask).count_ones(), mask.count_ones()));
        if let (false, Some(mut e)) = (ends, after.elements.get(&instance).cloned()) {
            let need = row.and_then(|b| b.objectives.get(objective)).map_or(1, |o| o.1);
            super::bounties::set_objective(content, &mut e, objective, need).map_err(|e| Refusal::new(Status::Invalid, e))?;
            after.set_element(instance, e);
        }
    } else if let Some(b) = row {
        super::bounties::record_completion(&mut after, content, b, &mut notes)?;
    }
    // The next step first, then the rewards: with no room for one of them nothing is turned in.
    if ends {
        notes.push(swap(&mut after, line, instance, step, template).map_err(|e| Refusal::new(Status::NoRoom, e))?);
    }
    let mut rewards = row.filter(|_| ends).map(|b| b.rewards.clone()).unwrap_or_default();
    // An instanced reward of the step's own list is given whatever its amount: not twice.
    let own = rewards.clone();
    let instanced = |c: u16| super::talents::item_def(c).is_some_and(|d| d.instanced);
    rewards.extend(gifts.iter().filter(|g| !own.iter().any(|r| r.0 == g.0 && (r.1 > 0 || instanced(g.0)))).map(|g| (g.0, g.1)));
    let shown = |c: u16| gifts.iter().find(|g| g.0 == c).map_or(super::packages::NO_SALE, |g| g.2);
    if !super::bounties::pay(&mut after, &rewards, store_io::curves().as_ref(), &|c| super::packages::at_level(template, c, shown(c)), &mut notes) {
        return Err(Refusal::new(Status::NoRoom, notes.join("; ")));
    }
    settle(&mut after, template, &mut notes);
    super::bounties::live_order(&mut after.log);
    *s = after;
    Ok(Some(notes.join("; ")))
}

/// The held step is deleted and the next one given; after the line's last step there is none and the
/// line is recorded as finished. What only `bounty-gear.tsv` has for the step is given too; with no room for it nothing changes.
pub(super) fn swap(s: &mut Snapshot, line: u32, instance: u64, step: u32, template: &[u8]) -> Result<String, String> {
    let mut after = s.clone();
    let done = swap_in(&mut after, line, instance, step, template)?;
    *s = after;
    Ok(done)
}

fn swap_in(s: &mut Snapshot, line: u32, instance: u64, step: u32, template: &[u8]) -> Result<String, String> {
    let step_after = if values_enabled() { next_open(s, line, step + 1) } else { step + 1 };
    let next = has_next(line, step_after - 1).then(|| line_step(line, step_after)).transpose()
        .map_err(|e| format!("quest {line:#010x}: step {step} is held, step {step_after} is unresolved ({e}); not advanced"))?;
    s.remove_instance(instance)?;
    let given = match next {
        Some(next) => format!("step {step_after} ({next}) given as {:#x}", new_step(s, next, template)?),
        None => {
            mark_done(s, line);
            "it was the last step".into()
        }
    };
    let mut gear = Vec::new();
    if let Ok(content) = line_step(line, step) {
        super::bounties::pay_gear(s, content, instance, template, &mut gear).map_err(|r| r.why)?;
    }
    let gear: String = gear.iter().map(|g| format!("; {g}")).collect();
    super::bounties::live_order(&mut s.log);
    let pays = line_step(line, step).ok().and_then(crate::content::item_hash).and_then(|h| quests().pays.get(&h));
    let paid = pays.map(|(xp, rep)| super::bounties::pay_step(s, *xp, rep, store_io::curves().as_ref())).unwrap_or_default();
    Ok(format!("quest {line:#010x}: step {step} {instance:#x} deleted, {given}{gear}{paid}"))
}

/// The starter quest's two equip steps, `(step, whether a weapon ends it)`.
const EQUIP_STEPS: [(u32, bool); 2] = [(3, false), (5, true)];

/// `content` was equipped: the starter quest's step that asks for a new weapon or piece of armour ends, and a
/// year 3 Husk's quest starts (a Husk drops in a mission, where no quest changes).
/// shortcut: any weapon or armour does, the step does not remember which one it gave.
fn equipped(s: &mut Snapshot, content: u16, template: &[u8]) -> Result<Option<String>, String> {
    if crate::content::item_hash(content).is_some_and(|h| super::husk::HUSKS_3.contains(&h)) && held_line(s, HUSK_LINE).is_none() && !is_done(s, HUSK_LINE) {
        let mut notes = Vec::new();
        settle(s, template, &mut notes);
        return Ok((!notes.is_empty()).then(|| notes.join("; ")));
    }
    let weapon = match crate::content::bucket_of(content) {
        Some(0x02..=0x04) => true,
        Some(0x07..=0x0b) => false,
        _ => return Ok(None),
    };
    let Some(line) = starter_line(s.class_type) else { return Ok(None) };
    let Some((instance, step)) = held_line(s, line).filter(|h| EQUIP_STEPS.contains(&(h.1, weapon))) else { return Ok(None) };
    let mut notes = vec![swap(s, line, instance, step, template)?];
    settle(s, template, &mut notes);
    Ok(Some(notes.join("; ")))
}

// ── the runtime ─────────────────────────────────────────────────────────────────────────────────

/// Pushes committed to the store and waiting for the player's connection, by player.
static PENDING: Mutex<Vec<(Option<Identity>, Committed)>> = Mutex::new(Vec::new());
/// Who the sign-on grant concerns: the player, the class the served Guardian has and which of the account's
/// it is, so each Guardian is granted its own.
type Key = (Option<Identity>, u32, u32);
/// Keys whose sign-on grant is settled (granted, refused with a reason, or given up).
static SETTLED: Mutex<Vec<Key>> = Mutex::new(Vec::new());
/// Tries used so far, by key.
static ATTEMPTS: Mutex<Vec<(Key, u32)>> = Mutex::new(Vec::new());
/// Keys that saw A Guardian Rises complete in this process (the store records the completion a
/// moment after the swap, so a grant that runs between them must not hand out step 0).
static AGR_SEEN: Mutex<Vec<Key>> = Mutex::new(Vec::new());
/// One at a time: the grant's and the swap's read-check-commit never interleave.
pub(super) static LOCK: Mutex<()> = Mutex::new(());
/// Our own retry budget (not a value from the game): the store's profile is decoded a second or two
/// after sign-on, and the connection's idle tick retries every 250 ms.
const MAX_ATTEMPTS: u32 = 240;

fn key() -> Key {
    // The Guardian's own class, as `store_io::load` reads it: the default made every Guardian a Titan.
    let class = crate::player_store::view(|s| crate::player_store::guardian_class(s.chr().profile_object.as_deref())).flatten();
    let made = view(|s| s.chr().made()).unwrap_or(0);
    (crate::players::current(), class.unwrap_or(0).into(), made)
}

fn settled(k: Key) -> bool {
    SETTLED.lock().is_ok_and(|s| s.contains(&k))
}

fn mark_settled(k: Key) {
    if let Ok(mut s) = SETTLED.lock() {
        s.push(k);
    }
}

/// Creation is still open: a grant now would push a profile, which counts as a Guardian, and creation
/// would never be offered again (#1391). Nothing is settled: the grant follows the creation, in its class.
fn creation_open() -> bool {
    create_if_new() && view(Store::creation_open).unwrap_or(false)
}

/// A profile edit is still on its way to the client, unencoded, in the push file or in a created look
/// that is being sent. The look's lacks the quest item and would overwrite a grant pushed ahead of it.
fn profile_in_flight() -> bool {
    create_if_new()
        && (crate::player_store::look_sending()
            || view(|s| s.chr().profile_stale).unwrap_or(false)
            || profile_push_file().is_some_and(|p| p.exists()))
}

/// Whether a push is waiting, or the sign-on grant still has to run (the connection's idle push).
pub fn waiting() -> bool {
    if !enabled() || creation_open() {
        return false;
    }
    !settled(key()) || PENDING.lock().is_ok_and(|p| p.iter().any(|(w, _)| *w == crate::players::current()))
        || wrath_ready()
}

pub(super) fn queue(who: Option<Identity>, c: Committed) {
    if let Ok(mut p) = PENDING.lock() {
        p.push((who, c));
    }
}

/// A push that did not go out goes back to the front of the queue: it is committed, never dropped.
pub fn requeue(c: Committed) {
    requeue_for(crate::players::current(), c);
}

fn requeue_for(who: Option<Identity>, c: Committed) {
    if let Ok(mut p) = PENDING.lock() {
        p.insert(0, (who, c));
    }
}

/// Another Guardian plays: what waits was made for the one before (the store has it).
pub fn forget_waiting() {
    let who = crate::players::current();
    if let Ok(mut p) = PENDING.lock() {
        p.retain(|(w, _)| *w != who);
    }
}

fn take_for(who: Option<Identity>) -> Option<Committed> {
    let mut p = PENDING.lock().ok()?;
    let at = p.iter().position(|(w, _)| *w == who)?;
    Some(p.remove(at).1)
}

/// One more try used for `k`; how many that makes.
fn tried(k: Key) -> Result<u32, String> {
    let mut a = ATTEMPTS.lock().map_err(|_| "starter quest: lock poisoned".to_string())?;
    let at = a.iter().position(|(x, _)| *x == k).unwrap_or_else(|| {
        a.push((k, 0));
        a.len() - 1
    });
    a[at].1 += 1;
    Ok(a[at].1)
}

/// The sign-on grant for the current player. `Ok(true)`: settled; `Ok(false)`: try again.
fn run_signon(k: Key) -> Result<bool, String> {
    let Ok(_turn) = crate::vendor::save_turn() else { return Ok(false) };
    let _one = LOCK.lock().map_err(|_| "starter quest: lock poisoned".to_string())?;
    // Bounded: an edit that is never pushed does not hold the grant back for good.
    if profile_in_flight() && tried(k)? < MAX_ATTEMPTS {
        return Ok(false);
    }
    // Read inside the lock: a completion that landed meanwhile is seen.
    let agr = crate::player_store::view(|s| s.chr().completions.contains_key(&A_GUARDIAN_RISES)).unwrap_or(false)
        || AGR_SEEN.lock().is_ok_and(|a| a.contains(&k));
    // The starter's step and any line that starts by itself.
    let before = match store_io::load(&[], 1 + STARTS_MAX) {
        Ok(b) => b,
        Err(e) => {
            if tried(k)? >= MAX_ATTEMPTS {
                return Err(format!("starter quest: given up, no store state ({e:#})"));
            }
            return Ok(false);
        }
    };
    let mut after = before.clone();
    let mut notes = vec![grant_first(&mut after, &store_io::template(), agr)?];
    settle(&mut after, &store_io::template(), &mut notes);
    let note = notes.join("; ");
    if after.log.is_empty() && after.attributes == before.attributes {
        tracing::warn!("      ⭐ {note}");
        return Ok(true);
    }
    let c = store_io::commit(&before, &after, &note).map_err(|e| format!("starter quest: not committed: {e:#}"))?;
    tracing::warn!("      ⭐⭐ {note}");
    queue(k.0, c);
    Ok(true)
}

/// The push due for the current player's connection (the connection calls this with the family-4
/// baseline in): the sign-on grant if it has not run, then what is queued. Delivered by the caller
/// as one family-4 delta, then [`store_io::delivered`]; a push that fails goes back with [`requeue`].
pub fn due() -> Option<Committed> {
    if !enabled() || creation_open() {
        return None;
    }
    let k = key();
    if !settled(k) {
        match tokio::task::block_in_place(|| run_signon(k)) {
            Ok(false) => {}
            Ok(true) => mark_settled(k),
            Err(e) => {
                tracing::warn!("      ⛔ {e}");
                mark_settled(k);
            }
        }
    }
    if let Some(c) = take_for(k.0) {
        return Some(c);
    }
    if settled(k) && wrath_ready() && !profile_in_flight() {
        let result = tokio::task::block_in_place(|| -> anyhow::Result<_> {
            let _turn = crate::vendor::save_turn()?;
            deliver_wrath(true)
        });
        if let Err(e) = result {
            tracing::warn!("Wrath cache delivery pending: {e:#}");
        }
        return take_for(k.0);
    }
    None
}

/// `instance` was equipped by the current player: ends the starter quest's equip step, queued as
/// [`on_completed`]'s swap is.
pub fn on_equipped(instance: u64) {
    if !enabled() || !values_enabled() {
        return;
    }
    let run = || -> anyhow::Result<Option<String>> {
        crate::player_store::wait_for_push_taken();
        let _turn = crate::vendor::save_turn()?;
        let _one = LOCK.lock().map_err(|_| anyhow::anyhow!("lock poisoned"))?;
        let before = store_io::load(&[], 1 + STARTS_MAX)?;
        let Some(content) = before.content_of(instance) else { return Ok(None) };
        let mut after = before.clone();
        let Some(note) = equipped(&mut after, content, &store_io::template()).map_err(anyhow::Error::msg)? else { return Ok(None) };
        let c = store_io::commit(&before, &after, &note)?;
        queue(crate::players::current(), c);
        Ok(Some(note))
    };
    match run() {
        Ok(None) => {}
        Ok(Some(n)) => tracing::warn!("      ⭐ {n}"),
        Err(e) => tracing::warn!("      ⛔ quest: the equip of {instance:#x} was not counted: {e:#}"),
    }
}

/// The Gunsmith's reputation for a Field Test weapon whose data is gathered: 250 (destinypedia, Banshee-44).
const FIELD_TEST: (u32, u32) = (2335631936, 250);

/// The attribute with the Gunsmith's week that the "Already Tested" marks are of.
pub(crate) const TESTS_WEEK: &str = "investment.field_tests_week";

/// The flag Petra's bounties are listed by, once her questline of The Taken War is done (its value, 958, is -1: each of the bounties asks
/// for both). ⚠ OURS: what the original set 1763 for is not known.
pub(crate) fn petras_bounties(profile: &[u8]) -> Option<u16> {
    const VALUE: u16 = 958;
    let line = quests().values.iter().find(|v| *v.1 == VALUE)?.0;
    let at = PROFILE_VALUES + 4 * quests().slots.get(line)?;
    (profile.get(at..at + 4)? == (-1i32).to_le_bytes()).then_some(1763)
}

/// The worn weapons that are Field Test weapons. (A kill names the kind of weapon, not the one: with it worn, that is it.)
fn field_tests_worn(s: &Snapshot) -> Vec<(u16, u64)> {
    s.equipped().into_iter().filter_map(|i| Some((s.content_of(i)?, i))).filter(|i| crate::tables::tables().field_tests.contains_key(&i.0)).collect()
}

/// `adds` (instance, content, what each objective gains) counted on the held items, up to each objective's
/// completion value (0: an unfinished one starts again). A quest step whose objectives are all full then ends, unless a vendor takes it in.
pub(super) fn counted(s: &mut Snapshot, adds: &[(u64, u16, Vec<(usize, u32)>)], template: &[u8]) -> Result<Option<String>, String> {
    let mut notes = Vec::new();
    for (instance, content, gains) in adds {
        let Some(need) = super::bounties::objectives(*content) else { continue };
        let Some(mut e) = s.elements.get(instance).cloned() else { continue };
        let now = |e: &[u8], slot: usize| el::u32_at(e, el::OBJECTIVES + 4 * slot);
        let (before, noted) = (s.clone(), notes.len());
        let sigil = *content == super::elders::SIGIL;
        if sigil {
            super::elders::new_week(s, &mut e, super::allegiance::week_of(crate::player_store::unix_now()));
        }
        let mut changed = false;
        for &(slot, n) in gains {
            let (was, full) = (now(&e, slot), need[slot].1);
            if was < full {
                let best = sigil && slot == super::elders::HIGH_SCORE;
                let is = if n == 0 { 0 } else if best { was.max(n).min(full) } else { was.saturating_add(n).min(full) };
                if is == was {
                    continue;
                }
                super::bounties::set_objective(*content, &mut e, slot, is)?;
                if sigil && is == full {
                    super::elders::earned(s, slot);
                }
                notes.push(format!("{content} objective {slot}: {is} of {full}"));
                changed = true;
            }
        }
        if !changed {
            continue;
        }
        let ends = need.iter().enumerate().all(|(slot, o)| now(&e, slot) >= o.1);
        s.set_element(*instance, e);
        if ends && crate::tables::tables().field_tests.contains_key(content) {
            notes.push(format!("{content} tested{}", super::bounties::pay_step(s, 0, &[FIELD_TEST], None)));
            if let Some(sub) = crate::vendors::conditions::tested_sub(*content) {
                s.set_completion(sub);
                s.set_attribute(TESTS_WEEK, crate::vendors::armsday::week(crate::tables::tables(), d1_bap::modifier_weeks::now()).into());
            }
        }
        let step = held_step(*content).filter(|(line, step)| ends && values_enabled() && visit_mask(*line, *step) == 0);
        if let Some((line, step)) = step {
            match swap(s, line, *instance, step, template) {
                Ok(done) => notes.push(done),
                Err(e) => {
                    *s = before; // no room: the last of it is to be done again
                    notes.truncate(noted);
                    tracing::warn!("quest {line:#010x} step {step}: {e}, not counted");
                    continue;
                }
            }
            // What the next step lists too is given there, by its vendor.
            let later: Vec<u16> = own_rewards(line, step + 1).iter().map(|r| r.0).collect();
            // Some lists name a stand-in ("Legendary Weapon", "Unknown Rewards") that is no item.
            let real = |c: u16| super::talents::item_def(c).is_some() || crate::tables::tables().reward_items.contains_key(&c);
            let gifts: Vec<_> = own_rewards(line, step).into_iter().filter(|r| !later.contains(&r.0) && real(r.0)).collect();
            if !super::bounties::pay(s, &gifts, store_io::curves().as_ref(), &|c| super::packages::at_level(template, c, super::packages::NO_SALE), &mut notes) {
                *s = before; // no room: the last of it is to be done again
                notes.truncate(noted);
                tracing::warn!("quest {line:#010x} step {step}: no room for its reward, not counted");
                continue;
            }
            settle(s, template, &mut notes);
        }
    }
    super::bounties::live_order(&mut s.log);
    Ok((!notes.is_empty()).then(|| notes.join("; ")))
}

/// The questline and position of a quest step's item.
fn held_step(content: u16) -> Option<(u32, u32)> {
    let def = crate::rewards::tables::tables().quests.get(&crate::content::item_hash(content)?)?;
    Some((def.questline, u32::try_from(def.position).ok()?))
}

/// The current player did `event` (`super::counts`), in the activity `hash` or the one it is in: counted on
/// what it holds and queued as [`on_completed`]'s swap is. Nothing held asks for it: nothing is read or written.
pub fn on_counted(event: super::counts::Event, hash: u32) -> Option<String> {
    if !super::counts::on() {
        return None;
    }
    let table = &crate::tables::tables().activities;
    let now = crate::players::activity_now().and_then(|i| table.get(&i));
    let at: Vec<_> = table.values().find(|a| a.hash == hash).into_iter().chain(now).collect();
    let kills: Vec<_>;
    let event = match event {
        super::counts::Event::Kills(k) => {
            let on = crate::player_store::view(|s| super::telemetry::facts(s, crate::player_store::unix_now())).unwrap_or_default();
            kills = k.iter().cloned().map(|mut k| { k.of.extend(&on); k }).collect();
            super::counts::Event::Kills(&kills)
        }
        e => e,
    };
    let run = || -> anyhow::Result<Option<String>> {
        let adds = |profile: Vec<u8>| -> Vec<(u64, u16, Vec<(usize, u32)>)> {
            let s = Snapshot { profile, ..Default::default() };
            let worn = super::counts::Loadout::worn(&s);
            let sigil = bucket_slots(&s, 0x0f).into_iter().find(|i| i.0 == super::elders::SIGIL);
            [0x1a, 0x25].into_iter().flat_map(|b| bucket_slots(&s, b)).chain(field_tests_worn(&s)).chain(sigil)
                .map(|(content, instance)| (instance, content, super::counts::count_equipped(content, event, &at, &worn)))
                .filter(|a| !a.2.is_empty() || (matches!(event, super::counts::Event::Kills(_))
                    && super::counts::needs_loadout(a.1))).collect()
        };
        let Some(profile) = crate::player_store::view(|s| s.chr().profile_object.clone()).flatten() else { return Ok(None) };
        if adds(profile).is_empty() {
            return Ok(None);
        }
        let _turn = crate::vendor::between_ops();
        let _one = LOCK.lock().map_err(|_| anyhow::anyhow!("lock poisoned"))?;
        let mut held = crate::player_store::view(|s| s.chr().profile_object.clone()).flatten().map(adds).unwrap_or_default();
        let before = store_io::load(&held.iter().map(|a| a.0).collect::<Vec<_>>(), 4 * held.len() + STARTS_MAX)?; // the next step, and up to three rewards
        // Decode the equipped items only once, from the snapshot we will commit.
        if held.iter().any(|a| super::counts::needs_loadout(a.1)) {
            let weapons = super::counts::Loadout::equipped(&before);
            for (_, content, gains) in &mut held {
                *gains = super::counts::count_equipped(*content, event, &at, &weapons);
            }
        }
        let mut after = before.clone();
        let Some(note) = counted(&mut after, &held, &store_io::template()).map_err(anyhow::Error::msg)? else { return Ok(None) };
        let c = store_io::commit(&before, &after, &note)?;
        queue(crate::players::current(), c);
        Ok(Some(note))
    };
    match run() {
        Ok(note) => note.map(|n| format!("; {n}")),
        Err(e) => Some(format!("; {event:?} NOT counted: {e:#}")),
    }
}

/// The activity hash of the social space each account last arrived in.
static SPACES: Mutex<BTreeMap<u64, u32>> = Mutex::new(BTreeMap::new());

/// The current player arrived in the activity `hash`, as the activity host says for every social space.
pub fn on_arrived(hash: u32) -> Option<String> {
    let account = crate::players::current().unwrap_or_else(crate::players::primary).account;
    if let Ok(mut all) = SPACES.lock() {
        all.insert(account, hash);
    }
    on_counted(super::counts::Event::Medal("arrived"), hash)
}

/// The current player talked to a vendor: a step taken there that asks for coming to this place has been there already.
pub fn on_talked() -> Option<String> {
    on_counted(super::counts::Event::Medal("arrived"), last_space()?)
}

/// The activity hash of the social space the current player last arrived in.
pub fn last_space() -> Option<u32> {
    let account = crate::players::current().unwrap_or_else(crate::players::primary).account;
    SPACES.lock().ok()?.get(&account).copied()
}

/// The store's completion of `activity` (a `Complete`, `CompleteAside` or `Recomplete`), for the
/// current player: the step it ends is swapped, and the profile the completion then edits already
/// holds the swap. The push (deletion, new item, profile) is queued for the connection ahead of the
/// completion's own. The profile is adopted by the store at once and left out of the queued
/// delivery, or the later delivery would put the older profile back.
pub fn on_completed(activity: u16) -> Option<String> {
    let missions = values_enabled();
    // One new item for each quest this completion can move on.
    let by_text = if missions { ended_by(activity) } else { 0 };
    let starts = missions && STARTS.iter().any(|(_, a)| matches!(a, After::Done(any) if any.contains(&activity)));
    let sleeper = missions && super::sleeper::follows(activity);
    if !enabled() || by_text == 0 && !starts && !sleeper && !STEP_ENDS.iter().any(|e| e.2 == activity) {
        return None;
    }
    let run = || -> anyhow::Result<Option<String>> {
        let _one = LOCK.lock().map_err(|_| anyhow::anyhow!("lock poisoned"))?;
        if activity == A_GUARDIAN_RISES {
            if let Ok(mut a) = AGR_SEEN.lock() {
                if !a.contains(&key()) {
                    a.push(key());
                }
            }
        }
        let before = store_io::load(&[], by_text.max(1) + usize::from(sleeper) + STARTS_MAX)?;
        let mut after = before.clone();
        after.completions.insert(activity);
        let Some(note) = advance(&mut after, activity, missions, &store_io::template()).map_err(anyhow::Error::msg)? else { return Ok(None) };
        let c = store_io::commit(&before, &after, &note)?;
        queue(crate::players::current(), c);
        Ok(Some(note))
    };
    match run() {
        Ok(n) => n,
        Err(e) => {
            tracing::warn!("      ⛔ starter quest: the swap for activity {activity} failed: {e:#}");
            None
        }
    }
}

// Channeling the Corruption. The manifest questline and quests.tsv agree on
// the first step (An Engine Less Ordinary). The class-specific SIVA grids
// belong to later steps and are not granted by this interaction.
const WRATH_LINE: u32 = 2_020_263_354;
const WRATH_PENDING: &str = "investment.wrath_cache_pending";

fn wrath_space(profile: &[u8]) -> bool {
    crate::vendor::bucket(0x25).is_some_and(|(first, count, _)|
        Snapshot::free_profile_slot(profile, first, count).is_some())
}

// Only inspect slots for a character with an earned, undelivered cache.
// A full bucket must not keep the connection busy or reserve more IDs.
fn wrath_ready() -> bool {
    view(|s| {
        let c = s.chr();
        c.attributes.get(WRATH_PENDING) == Some(&Value::Bool(true))
            && c.profile_object.as_deref().is_some_and(wrath_space)
    }).unwrap_or(false)
}

fn start_wrath_line(s: &mut Snapshot, template: &[u8], reserve: impl FnOnce() -> Option<u64>) -> Result<Option<String>, String> {
    if held_line(s, WRATH_LINE).is_some() || is_done(s, WRATH_LINE) {
        return Ok(None);
    }
    let content = line_step(WRATH_LINE, 0)?;
    if s.minted.is_empty() {
        // Reserving advances the persistent account counter immediately.
        s.instance_slot(content)?;
        s.minted.push(reserve().ok_or("the player store is off")?);
    }
    let instance = new_step(s, content, template)?;
    super::bounties::live_order(&mut s.log);
    Ok(Some(format!("Wrath cache: quest {WRATH_LINE} step 0 ({content}) as {instance:#x}")))
}

pub fn on_wrath_cache(activity: u16) -> anyhow::Result<String> {
    // Check against the same activity list that drives the 56578 host.
    let known = include_str!("../../../../../fixtures/56578/scripts/activities.txt").lines().any(|line| {
        let mut fields = line.split_whitespace();
        fields.next().and_then(|v| v.parse::<u16>().ok()) == Some(activity) && fields.next() == Some("raid_promise")
    });
    anyhow::ensure!(known, "activity {activity} has no Wrath cache");
    anyhow::ensure!(enabled(), "Wrath cache requires the quest and player stores");
    deliver_wrath(false)
}

fn deliver_wrath(pending_only: bool) -> anyhow::Result<String> {
    let _one = LOCK.lock().map_err(|_| anyhow::anyhow!("quest lock poisoned"))?;
    // A repeated claim must not consume another item ID.
    let before = store_io::load(&[], 0)?;
    let mut after = before.clone();
    let reserve = || crate::player_store::with_store(|s| s.mint_item_soid());
    let pending = before.attribute(WRATH_PENDING) == Some(&Value::Bool(true));
    if pending_only && !pending {
        return Ok("Wrath cache: no pending claim".into());
    }
    let already = held_line(&before, WRATH_LINE).is_some() || is_done(&before, WRATH_LINE);
    if !already && !wrath_space(&before.profile) {
        let note = "Wrath cache: waiting for a free quest slot";
        if !pending {
            after.set_attribute(WRATH_PENDING, Value::Bool(true));
            store_io::commit(&before, &after, note)?;
        }
        return Ok(note.into());
    }
    let note = start_wrath_line(&mut after, &store_io::template(), reserve).map_err(anyhow::Error::msg)?
        .unwrap_or_else(|| "Wrath cache: quest already held or completed".into());
    if pending {
        after.set_attribute(WRATH_PENDING, Value::Bool(false));
    }
    if pending || !already {
        let c = store_io::commit(&before, &after, &note)?;
        if !c.changes.is_empty() {
            queue(crate::players::current(), c);
        }
    }
    Ok(note)
}

#[cfg(test)]
pub(crate) fn check_deferred_cache(first: bool, claim: impl Fn() -> String) {
    let (_, count, _) = crate::vendor::bucket(0x25).unwrap();
    if first {
        let before = store_io::load(&[], usize::from(count)).unwrap();
        let mut full = before.clone();
        while wrath_space(&full.profile) {
            let content = step_content(full.class_type, 0).unwrap();
            new_step(&mut full, content, &store_io::template()).unwrap();
        }
        store_io::commit(&before, &full, "fill test quest slots").unwrap();
        let next = view(|s| s.record.account.next_item_soid);
        for _ in 0..2 {
            assert!(claim().contains("waiting for a free quest slot"));
        }
        assert_eq!(view(|s| s.record.account.next_item_soid), next);
    }
    let before = store_io::load(&[], 0).unwrap();
    assert_eq!(before.attribute(WRATH_PENDING), Some(&Value::Bool(true)));
    assert!(held_line(&before, WRATH_LINE).is_none());
    mark_settled(key());
    assert!(!waiting());
    if !first {
        let mut after = before.clone();
        let instance = held(&after, after.class_type).unwrap().0;
        after.remove_instance(instance).unwrap();
        store_io::commit(&before, &after, "release a test quest slot").unwrap();
        assert!(waiting());
        let rt = tokio::runtime::Builder::new_multi_thread().worker_threads(1).build().unwrap();
        rt.block_on(async {
            assert!(!due().unwrap().changes.is_empty());
            assert!(due().is_none());
        });
        let saved = store_io::load(&[], 0).unwrap();
        assert_eq!(saved.attribute(WRATH_PENDING), Some(&Value::Bool(false)));
        assert_eq!(held_line(&saved, WRATH_LINE).unwrap().1, 0);
        assert!(!waiting());
        assert!(claim().contains("already held"));
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::investment::snapshot::{tests::{snapshot, with_instance}, Place, Touch};

    const T: [u8; el::BYTES] = [0; el::BYTES];

    fn as_class(class: u32) -> Snapshot {
        let mut s = snapshot();
        s.class_type = class;
        s.minted = (0..4).map(|i| 0xD100_0000_0000_0901 + i).collect();
        s
    }

    #[test]
    fn wrath_cache_starts_only_step_zero_once_per_character() {
        assert!(on_wrath_cache(A_GUARDIAN_RISES).is_err());
        assert_eq!(line_step(WRATH_LINE, 0).unwrap(), 8448);
        let mut full = as_class(1);
        let (_, count, _) = crate::vendor::bucket(crate::content::bucket_of(8448).unwrap()).unwrap();
        full.minted = (0..count).map(|i| 0xD100_0000_0000_0A01 + u64::from(i)).chain(full.minted).collect();
        for _ in 0..count {
            new_step(&mut full, step_content(1, 0).unwrap(), &T).unwrap();
        }
        let before = full.profile.clone();
        assert!(start_wrath_line(&mut full, &T, || None).is_err());
        assert_eq!(full.profile, before);
        assert_eq!(full.minted.len(), 4);
        // The player store loads this snapshot with no preallocated IDs.
        // A failed claim must not spend one from the account sequence.
        full.minted.clear();
        let mut reserved = false;
        let result = start_wrath_line(&mut full, &T, || {
            reserved = true;
            Some(0xD100_0000_0000_0B01)
        });
        assert!(result.unwrap_err().contains("full"));
        assert!(!reserved, "full quest bucket reserved an account item ID");
        assert!(full.minted.is_empty());
        assert_eq!(full.profile, before);
        full.remove_instance(0xD100_0000_0000_0A01).unwrap();
        let next = 0xD100_0000_0000_0B01;
        assert!(start_wrath_line(&mut full, &T, || Some(next)).unwrap().is_some());
        assert_eq!(held_line(&full, WRATH_LINE), Some((next, 0)));
        assert!(start_wrath_line(&mut full, &T, || panic!("duplicate reservation")).unwrap().is_none());
        for class in 0..3 {
            let mut s = as_class(class);
            assert!(start_wrath_line(&mut s, &T, || None).unwrap().is_some());
            assert_eq!(held_line(&s, WRATH_LINE).unwrap().1, 0);
            assert!(start_wrath_line(&mut s, &T, || None).unwrap().is_none());
            let mut done = as_class(class);
            mark_done(&mut done, WRATH_LINE);
            assert!(start_wrath_line(&mut done, &T, || None).unwrap().is_none());
            let mut later = as_class(class);
            new_step(&mut later, line_step(WRATH_LINE, 2).unwrap(), &T).unwrap();
            assert!(start_wrath_line(&mut later, &T, || None).unwrap().is_none());
        }
    }

    #[test]
    fn a_counted_step_ends_when_its_last_objective_is_full_and_a_bounty_waits_for_its_turn_in() {
        with_knobs(|| {
            // Eternal Vigilance: 3 patrols on each of six destinations; Anti-Splicer: 10 in the Plaguelands.
            for (content, objectives, need) in [(8599u16, 6, 3), (7709, 1, 10)] {
                let mut s = as_class(0);
                with_instance(&mut s, content, 0x501, T.to_vec());
                let one = |slot, n| [(0x501, content, vec![(slot, n)])];
                for slot in 0..objectives - 1 {
                    counted(&mut s, &one(slot, 9), &T).unwrap().unwrap();
                }
                counted(&mut s, &one(objectives - 1, need - 1), &T).unwrap().unwrap();
                assert_eq!(el::u32_at(&s.elements[&0x501], el::OBJECTIVES), if objectives > 1 { need } else { need - 1 }, "not above the need");
                assert_eq!(s.content_of(0x501), Some(content), "one is missing");
                if objectives == 1 {
                    counted(&mut s, &one(0, 0), &T).unwrap().unwrap();
                    assert_eq!(el::u32_at(&s.elements[&0x501], el::OBJECTIVES), 0, "a death in the middle");
                    assert_eq!(counted(&mut s, &one(0, 0), &T).unwrap(), None, "nothing to take back");
                    counted(&mut s, &one(0, need - 1), &T).unwrap().unwrap();
                }
                let what = counted(&mut s, &one(objectives - 1, 1), &T).unwrap().unwrap();
                if content == 8599 {
                    assert!(what.contains("(8600) given"), "{what}");
                    assert_eq!(s.content_of(0x501), None);
                } else {
                    assert_eq!(s.content_of(0x501), Some(content), "{what}");
                    assert_eq!(counted(&mut s, &one(0, 1), &T).unwrap(), None, "full: nothing changes");
                    assert_eq!(counted(&mut s, &one(0, 0), &T).unwrap(), None, "and a death takes nothing from what is done");
                }
            }
        });
    }

    #[test]
    fn a_field_test_weapon_counts_while_it_is_worn_and_pays_the_gunsmith_once() {
        with_knobs(|| {
            use super::super::counts::{counts, Event};
            // Häkke Test-A, 25 Cabal with an auto rifle; a kill of a Cabal (Major) with one.
            const RIFLE: u16 = 4994;
            let mut s = as_class(0);
            with_instance(&mut s, RIFLE, 0x501, T.to_vec());
            assert!(field_tests_worn(&s).is_empty(), "in the bag");
            let at = crate::investment::snapshot::EQUIPPED + 8 * crate::vendor::equipped_index(0x02).unwrap();
            s.profile[at..at + 8].copy_from_slice(&0x501u64.to_le_bytes());
            assert_eq!(field_tests_worn(&s), [(RIFLE, 0x501)]);
            let incident = |all: &[&str]| {
                let mut v = Vec::new();
                for w in all {
                    v.push((1..2000).find(|i| super::super::counts::words(&[*i]).any(|x| x == *w)).unwrap_or_else(|| panic!("{w}")));
                }
                v
            };
            let kill = |all: &[&str]| [super::super::husk::Kills { of: incident(all), count: 24, playlist: 0 }];
            assert!(counts(RIFLE, Event::Kills(&kill(&["hive", "auto_rifle"])), &[]).is_empty());
            let gains = counts(RIFLE, Event::Kills(&kill(&["cabal", "auto_rifle"])), &[]);
            assert_eq!(gains, [(0, 24)]);
            counted(&mut s, &[(0x501, RIFLE, gains.clone())], &T).unwrap().unwrap();
            assert!(s.reputation_grants.is_empty(), "24 of 25");
            counted(&mut s, &[(0x501, RIFLE, gains.clone())], &T).unwrap().unwrap();
            assert_eq!(s.reputation_grants, [("r1_s4_factions_gunsmith".to_string(), 250)]);
            assert_eq!(counted(&mut s, &[(0x501, RIFLE, gains)], &T).unwrap(), None, "full: nothing more");
            assert_eq!(s.reputation_grants.len(), 1);
            // "Already Tested" until the Gunsmith's next week.
            let sub = crate::vendors::conditions::tested_sub(RIFLE).unwrap();
            assert_eq!(s.profile[crate::progression::layout::COMPLETIONS + sub], 2);
            assert!(s.attribute(TESTS_WEEK).is_some());
            assert!(crate::tables::tables().field_tests.keys().all(|c| crate::vendors::conditions::tested_sub(*c).is_some()));
            crate::vendors::conditions::forget_tests(&mut s.profile);
            assert_eq!(s.profile[crate::progression::layout::COMPLETIONS + sub], 0);
        });
    }

    #[test]
    fn petras_bounties_open_when_her_questline_is_done() {
        let line = quests().values.iter().find(|v| *v.1 == 958).unwrap().0;
        let mut profile = as_class(0).profile;
        assert_eq!(petras_bounties(&profile), None);
        let at = PROFILE_VALUES + 4 * quests().slots[line];
        profile[at..at + 4].copy_from_slice(&(-1i32).to_le_bytes());
        assert_eq!(petras_bounties(&profile), Some(1763));
    }

    /// The Crux of Darkness starts with a year 3 Husk in hand, and its steps nobody turns in end by what was done.
    #[test]
    fn the_husks_quest_follows_the_weapon() {
        with_knobs(|| {
            let content = |step| line_step(HUSK_LINE, step).unwrap();
            let husk = super::super::husk::HUSKS_3[2];
            let mut s = as_class(0);
            settle(&mut s, &T, &mut Vec::new());
            assert!(held_line(&s, HUSK_LINE).is_none(), "no Husk, no quest");
            with_instance(&mut s, crate::content::item_index(husk).unwrap(), 0x401, T.to_vec());
            assert!(equipped(&mut s, crate::content::item_index(husk).unwrap(), &T).unwrap().is_some());
            assert_eq!(held_line(&s, HUSK_LINE).map(|h| h.1), Some(0));
            assert_eq!(equipped(&mut s, crate::content::item_index(husk).unwrap(), &T), Ok(None), "once");
            upgraded(&mut s, husk, &T);
            assert_eq!(held_line(&s, HUSK_LINE).map(|h| h.1), Some(1), "to the Speaker");

            let table = &crate::tables::tables().activities;
            let mut s = as_class(0);
            with_instance(&mut s, content(3), 0x501, T.to_vec());
            use super::super::counts::{counts, Event};
            assert!(counts(content(3), Event::Encounter("crota"), &[&table[&16]]).is_empty(), "level 33 is not the 390 Light one");
            for (event, at) in [(Event::Encounter("the-abyss"), 620), (Event::Finished, 561), (Event::Encounter("crota"), 624)] {
                assert_eq!(held_line(&s, HUSK_LINE).map(|h| h.1), Some(3));
                counted(&mut s, &[(0x501, content(3), counts(content(3), event, &[&table[&at]]))], &T).unwrap().unwrap();
            }
            assert_eq!(held_line(&s, HUSK_LINE).map(|h| h.1), Some(4), "back to Eris");
        });
    }

    #[test]
    fn a_quest_step_lives_in_the_quests_bucket() {
        assert_eq!(crate::content::bucket_of(7855), Some(0x25));
        // What the table says (the 01.29 measurement; open on 56578 until a lab run).
        let (_, count, scope) = crate::vendor::bucket(0x25).unwrap();
        assert_eq!((scope, count > 0), (0, true));
    }

    #[test]
    fn each_class_resolves_its_steps_from_the_manifest_and_agrees_with_the_turn_in_table() {
        let t = crate::tables::tables();
        for (class, root) in ROOTS {
            let steps = ROOTS.iter().find(|r| r.0 == class).and_then(|r| crate::content::item_hash(r.1)).map(line_steps).unwrap_or_default();
            assert_eq!(steps.len(), 7, "class {class}");
            for pair in steps.windows(2) {
                assert_eq!(t.bounties[&pair[0]].next, Some(pair[1]), "class {class}: the 402 turn-in's next step");
                assert_eq!(t.bounties[&pair[0]].questline, Some(root));
            }
        }
        assert_eq!(step_content(1, 0), Ok(7855));
        assert_eq!(step_content(1, 1), Ok(7856));
        assert_eq!(step_content(2, 0), Ok(7871));
        assert_eq!(crate::content::item_hash(step_content(0, 0).unwrap()), Some(2_425_003_314));
        assert!(step_content(3, 0).is_err());
        assert!(step_content(1, 9).is_err());
    }

    #[test]
    fn an_ended_step_pays_its_experience_to_the_guardian_and_the_subclass_only() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let steps = &crate::rewards::tables::tables().quests;
        assert!(quests().pays.len() > 200 && quests().pays.iter().all(|(h, (xp, rep))| steps.contains_key(h) && (*xp > 0 || !rep.is_empty())));
        // Escape the Cosmodrome: 500, noted by the swap.
        let mut s = as_class(0);
        grant_first(&mut s, &T, false).unwrap();
        assert!(advance(&mut s, A_GUARDIAN_RISES, false, &T).unwrap().unwrap().contains("+500 XP"));
        let (mut s, ids) = (as_class(0), [0x701u64, 0x702]);
        for (i, (id, grid)) in ids.into_iter().zip([130u16, 200]).enumerate() {
            let at = crate::progression::layout::EQUIPPED + 8 * i;
            s.profile[at..at + 8].copy_from_slice(&id.to_le_bytes());
            let mut e = vec![0; el::BYTES];
            e[el::GRID..el::GRID + 2].copy_from_slice(&grid.to_le_bytes());
            s.elements.insert(id, e);
        }
        super::super::bounties::pay_step(&mut s, 500, &[(3_233_510_749, 50)], None);
        assert_eq!(s.reputation_grants, [("faction_fotc_vanguard".to_string(), 50)]);
        assert_eq!(ids.map(|id| el::u32_at(&s.elements[&id], el::XP)), [500, 0], "the subclass, not the weapon");
    }

    #[test]
    fn a_new_guardian_is_given_step_0_of_its_class_once() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        for class in 0..3 {
            let mut s = as_class(class);
            let step0 = step_content(class, 0).unwrap();
            let what = grant_first(&mut s, &T, false).unwrap();
            assert!(what.contains("given as"), "{what}");
            let first = crate::vendor::bucket(0x25).unwrap().0;
            let (instance, step) = held(&s, class).expect("the step is in a Quests slot");
            assert_eq!(step, 0);
            assert!(matches!(s.locate(instance), Some(Place::Profile { slot, bucket: 0x25 }) if slot == first));
            assert_eq!(s.content_of(instance), Some(step0));
            let e = &s.elements[&instance];
            assert_eq!(el::u16_at(e, el::CONTENT), step0);
            assert_eq!(el::u16_at(e, el::GRID), 0xFFFF, "no talent grid");
            assert_eq!(u64::from_le_bytes(e[0..8].try_into().unwrap()), instance);
            assert_eq!(s.log, vec![Touch::Item(instance), Touch::Profile], "the item, then the profile");
            assert_eq!(s.attribute(ATTR), Some(&Value::String("granted".into())));
            // No second grant: not even after the step is gone.
            let after_first = s.clone();
            assert!(grant_first(&mut s, &T, false).unwrap().contains("already granted"));
            assert_eq!(s, after_first);
        }
    }

    #[test]
    fn the_item_level_fields_come_from_the_template_and_are_not_hashes() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let mut template = [0u8; el::BYTES];
        template[el::LEVEL..el::LEVEL + 4].copy_from_slice(&1i32.to_le_bytes());
        let mut s = as_class(1);
        grant_first(&mut s, &template, false).unwrap();
        let (instance, _) = held(&s, 1).unwrap();
        let e = &s.elements[&instance];
        let hash = crate::content::item_hash(7855).unwrap();
        for at in [0x18, 0x1C] {
            let v = el::u32_at(e, at);
            assert_eq!(v, el::u32_at(&template, at), "+{at:#x} is the template's");
            assert_ne!(v, hash, "+{at:#x} is not the item hash");
            assert!(v < 0x1_0000, "+{at:#x} = {v:#x} is a level or a minimum, not a hash");
        }
    }

    #[test]
    fn a_class_whose_step_cannot_be_resolved_gets_nothing_and_a_reason() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let mut s = as_class(7);
        let before = s.clone();
        let why = grant_first(&mut s, &T, false).unwrap_err();
        assert!(why.contains("class 7") && why.contains("nothing granted"), "{why}");
        assert_eq!(s, before);
    }

    #[test]
    fn a_finished_agr_gives_step_1_and_a_held_step_is_not_given_again() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let mut s = as_class(1);
        let before = s.clone();
        assert!(grant_first(&mut s, &T, true).unwrap().contains("step 1"));
        let (_, step) = held(&s, 1).unwrap();
        assert_eq!(step, 1, "A Guardian Rises is done: step 1 directly");
        assert_ne!(s, before);
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, 7857, 0x777, vec![0; el::BYTES]);
        assert!(grant_first(&mut s, &T, false).unwrap().contains("step 2 is held"));
        assert!(s.log.is_empty(), "nothing is pushed");
        assert_eq!(held(&s, 1), Some((0x777, 2)));
        assert_eq!(s.minted.len(), 4, "no instance was minted for it");
    }

    #[test]
    fn a_guardian_rises_swaps_step_0_for_step_1_in_the_same_slot_deletion_first() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        for class in 0..3 {
            let mut s = as_class(class);
            grant_first(&mut s, &T, false).unwrap();
            let (old, _) = held(&s, class).unwrap();
            s.log.clear();
            s.given.clear();
            // Another activity changes nothing.
            assert_eq!(advance(&mut s, 165, false, &T), Ok(None));
            assert!(s.log.is_empty());
            let what = advance(&mut s, A_GUARDIAN_RISES, false, &T).unwrap().unwrap();
            assert!(what.contains("step 0") && what.contains("step 1"), "{what}");
            let first = crate::vendor::bucket(0x25).unwrap().0;
            let (new, step) = held(&s, class).unwrap();
            assert_eq!(step, 1);
            assert_ne!(new, old);
            assert_eq!(s.locate(old), None);
            assert!(matches!(s.locate(new), Some(Place::Profile { slot, bucket: 0x25 }) if slot == first), "the slot is reused");
            assert_eq!(s.content_of(new), Some(step_content(class, 1).unwrap()));
            assert_eq!(s.log[0], Touch::Deleted(old), "the deletion leads the push");
            assert_eq!(s.log[1], Touch::Item(new));
            assert!(!s.elements.contains_key(&old));
            // Step 1 does not end with it: a second completion changes nothing.
            let done = s.clone();
            assert_eq!(advance(&mut s, A_GUARDIAN_RISES, false, &T), Ok(None));
            assert_eq!(s, done);
        }
    }

    const VALUE_INDEX: [u16; 3] = [795, 787, 803];
    const STARTER_TURN_INS: [(u8, i16); 3] = [(9, 31), (10, 25), (11, 26)];

    #[test]
    fn the_generated_tables_hold_the_starter_rows() {
        let q = quests();
        for class in 0..3 {
            let line = starter_line(class).unwrap();
            assert_eq!(q.values[&line], VALUE_INDEX[class as usize]);
            let rows: Vec<_> = q.turn_ins.iter().filter(|(_, v)| v.0 == line).map(|(k, v)| (*k, v.1)).collect();
            assert_eq!(q.turn_ins[&STARTER_TURN_INS[class as usize]].2, ["v797=0,!f7604", "v789=0,!f7603", "v805=0,!f7605"][class as usize]);
            assert!(rows.contains(&(STARTER_TURN_INS[class as usize], 1)), "class {class}");
            let mut steps: Vec<u32> = rows.iter().map(|r| r.1).collect();
            steps.sort_unstable();
            assert_eq!(steps, [1, 2, 4, 6], "class {class}: the talk, the cache, Banshee-44's weapon, the ship");
        }
    }

    /// A line that is not a starter's, with a turn-in of `step` that has (or has not) a next step.
    fn other_line(has_next: bool) -> ((u8, i16), u32, u32) {
        let mut rows: Vec<_> = quests().turn_ins.iter().filter(|(_, v)| !v.2.contains(",f") && !v.2.starts_with('f')).map(|(k, v)| (*k, v.0, v.1)).collect();
        rows.sort_unstable();
        let t = crate::rewards::tables::tables();
        rows.into_iter().find(|(_, line, step)| {
            (0..3).all(|c| starter_line(c) != Some(*line))
                && quests().values.contains_key(line)
                && line_step(*line, *step).is_ok()
                && t.quests.values().any(|q| q.questline == *line && q.position == *step as i32 + 1) == has_next
                && (!has_next || line_step(*line, *step + 1).is_ok())
        }).expect("such a turn-in")
    }

    #[test]
    fn another_line_is_advanced_through_its_turn_in_and_two_lines_get_two_values() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let ((vendor, a), line, step) = other_line(true);
        let value = quests().values[&line];
        let mut s = as_class(1);
        grant_first(&mut s, &T, false).unwrap();
        crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, step).unwrap(), 0x779, vec![0; el::BYTES]);
        let mut want = vec![(VALUE_INDEX[1], 100), (value, 100 * (step + 1))];
        want.sort_unstable();
        assert_eq!(values_of(&s), want);
        turn_in(&mut s, vendor, a, &[], &T).unwrap().unwrap();
        assert_eq!(held_line(&s, line).unwrap().1, step + 1);
        assert!(values_of(&s).contains(&(value, 100 * (step + 2))));
        assert_eq!(held(&s, 1).unwrap().1, 0, "the starter quest is where it was");
        let done = s.clone();
        assert_eq!(turn_in(&mut s, vendor, a, &[], &T), Ok(None), "that step is no longer held");
        assert_eq!(s, done);
    }

    #[test]
    fn a_quest_taken_at_one_vendor_can_be_turned_in_at_the_next_at_once() {
        with_knobs(|| {
            let line = 0x9219_0b3d; // A Broken Will: vendor 30 gives it, Lord Shaxx (21) takes its first step
            let mut s = as_class(1);
            crate::investment::packages::interact(&mut s, 30, 39, 0, -1, &T).unwrap();
            assert_eq!(held_line(&s, line).unwrap().1, 0);
            let at = PROFILE_VALUES + 4 * quests().slots[&line];
            assert_eq!(s.profile[at..at + 4], 100i32.to_le_bytes(), "the client reads the line's value here");
            turn_in(&mut s, 21, 21, &[], &T).unwrap().unwrap();
            assert_eq!(held_line(&s, line).unwrap().1, 1);
        });
    }

    /// The sale Lord Shaxx (21) names for 25 Hadium Flakes and 10 Motes of Light is an item the item table doesn't know, and was
    /// refused as another class's. Eris (30) has one more, and vendors 17 and 21 one each without a price.
    #[test]
    fn a_hand_in_of_materials_takes_them_and_gives_the_next_step_alone() {
        with_knobs(|| for (vendor, a, sale) in [(21u8, 18i16, 94i32), (30, 17, 31), (17, 0, 39), (21, 23, 93)] {
            let (line, step, ..) = quests().turn_ins[&(vendor, a)];
            let costs = &crate::investment::packages::sale_costs(vendor, sale);
            for class in 0..3 {
                let mut s = as_class(class);
                crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, step).unwrap(), 0x779, vec![0; el::BYTES]);
                for &(c, n) in costs {
                    s.give(c, n.saturating_sub(1 + s.quantity(c)), 999).unwrap();
                }
                let ask = |s: &mut Snapshot| crate::investment::packages::interact(s, vendor as i8, a, 0, sale, &T);
                if !costs.is_empty() {
                    let before = s.clone();
                    assert_eq!(ask(&mut s).unwrap_err().status, Status::NoFunds, "vendor {vendor} sale {sale}");
                    assert_eq!(s, before);
                }
                for &(c, n) in costs {
                    s.give(c, n - s.quantity(c), 999).unwrap();
                }
                let minted = s.minted.len();
                ask(&mut s).unwrap();
                assert_eq!(held_line(&s, line).map(|h| h.1), line_step(line, step + 1).ok().map(|_| step + 1));
                assert!(costs.iter().all(|&(c, _)| s.quantity(c) == 0), "the materials are taken");
                assert!(minted - s.minted.len() <= 1, "nothing but the next step");
            }
        });
    }

    #[test]
    fn a_turn_in_of_the_last_step_leaves_nothing_held() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let ((vendor, a), line, step) = other_line(false);
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, step).unwrap(), 0x77A, vec![0; el::BYTES]);
        turn_in(&mut s, vendor, a, &[], &T).unwrap().unwrap();
        assert_eq!(held_line(&s, line), None);
        assert_eq!(values_of(&s), [(quests().values[&line], u32::MAX)], "and the line reads as finished");
        assert_eq!(s.log[0], Touch::Deleted(0x77A));
        assert_eq!(s.minted.len(), 4, "nothing was given");
    }

    #[test]
    fn a_turn_in_with_rewards_pays_them_once_and_records_the_completion() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        // Vendor 120, interaction 4: 1000 Vanguard reputation on a line's last step.
        let (line, step, ..) = quests().turn_ins[&(120, 4)];
        let content = line_step(line, step).unwrap();
        let hash = crate::content::item_hash(content).unwrap();
        let need: Vec<u32> = crate::tables::tables().bounties[&content].objectives.iter().map(|o| o.1).collect();
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, content, 0x77B, vec![0; el::BYTES]);
        s.bounties.insert(hash, (vec![0; need.len()], false));
        let before = s.clone();
        assert!(turn_in(&mut s, 120, 4, &[], &T).is_err(), "the record is incomplete");
        assert_eq!(s, before);
        s.bounties.insert(hash, (need, true));
        turn_in(&mut s, 120, 4, &[], &T).unwrap().unwrap();
        assert_eq!(s.reputation_grants.iter().map(|g| g.1).collect::<Vec<_>>(), [1000]);
        assert_eq!(s.bounties_done, [hash]);
        let paid = s.clone();
        assert_eq!(turn_in(&mut s, 120, 4, &[], &T), Ok(None));
        assert_eq!(s, paid, "paid once");
    }

    /// Shiro-4 refused it for good: its "Legendary Engram" had a hidden slot, which another shown reward was in.
    #[test]
    fn this_corrupted_land_pays_two_engrams() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, 8477, 0x77E, vec![0; el::BYTES]);
        crate::investment::snapshot::tests::with_instance(&mut s, 799, 0x77F, vec![0; el::BYTES]);
        let what = turn_in(&mut s, 120, 4, &[], &T).unwrap().expect("the step is done");
        assert_eq!(what.matches("engram ").count(), 2, "{what}");
        assert_eq!(s.given.iter().filter(|i| s.content_of(**i).is_some_and(|c| crate::tables::tables().items[&c].item_type == 8)).count(), 2);
    }

    /// No quest step puts a reward that is only shown into the hidden slot.
    #[test]
    fn outbreak_primes_steps_leave_the_hidden_slot_free() {
        let mut s = as_class(1);
        for step in 8448..=8457 {
            let b = &crate::tables::tables().bounties[&step];
            assert!(super::super::bounties::pay(&mut s, &b.rewards, None, &|_| T.to_vec(), &mut Vec::new()), "{step}");
        }
        assert!(s.instance_slot(799).is_ok());
    }

    #[test]
    fn a_turn_in_with_no_room_for_its_reward_changes_nothing() {
        // `give_instance`'s grid step reads D1_ENGRAM_SOURCES.
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        // Vendor 121, interaction 0: its reward is a piece of gear.
        let (line, step, ..) = quests().turn_ins[&(121, 0)];
        let content = line_step(line, step).unwrap();
        let gear = crate::tables::tables().bounties[&content].rewards.iter().map(|r| r.0)
            .find(|&r| crate::investment::talents::item_def(r).is_some_and(|d| d.instanced)).expect("an instanced reward");
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, content, 0x77E, vec![0; el::BYTES]);
        let minted = std::mem::replace(&mut s.minted, (0x9000..0x9100).collect());
        while s.give_instance(gear, T.to_vec()).is_ok() {}
        s.minted = minted;
        let before = s.clone();
        assert_eq!(turn_in(&mut s, 121, 0, &[], &T).unwrap_err().status, Status::NoRoom);
        assert_eq!(s, before);
    }

    #[test]
    fn a_turn_in_with_a_condition_that_cannot_be_met_is_refused() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        assert!(!holds("?21:0", &[], &[]), "a token the generator could not decode");
        assert!(holds("v797=0", &[], &[]) && !holds("v797=1", &[], &[]));
        assert!(holds("!f7604", &[], &[1]) && !holds("!f1", &[], &[1]) && holds("f1", &[], &[1]) && !holds("f2", &[], &[1]));
        // The one row that needs a flag to be set, which nothing serves.
        let (&(vendor, a), &(line, step, conditions, ..)) =
            quests().turn_ins.iter().find(|(_, v)| v.2.starts_with('f') || v.2.contains(",f")).expect("a row with a flag");
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, step).unwrap(), 0x77C, vec![0; el::BYTES]);
        let before = s.clone();
        let why = turn_in(&mut s, vendor, a, &[], &T).unwrap_err().why;
        assert!(why.contains("condition f"), "{conditions}: {why}");
        assert_eq!(s, before);
    }

    #[test]
    fn a_line_longer_than_16_steps_is_held_at_its_last() {
        let t = crate::rewards::tables::tables();
        let last = t.quests.values().filter(|q| q.questline == 0x2548_8dc9).map(|q| q.position).max().unwrap() as u32;
        assert!(last >= 16);
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, line_step(0x2548_8dc9, last).unwrap(), 0x77D, vec![0; el::BYTES]);
        assert_eq!(held_line(&s, 0x2548_8dc9), Some((0x77D, last)));
    }

    #[test]
    fn the_class_vendor_turns_in_step_1_and_nothing_else_does() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        for class in 0..3 {
            let (vendor, a) = STARTER_TURN_INS[class as usize];
            let mut s = as_class(class);
            assert_eq!(values_of(&s), []);
            grant_first(&mut s, &T, false).unwrap();
            assert_eq!(values_of(&s), [(VALUE_INDEX[class as usize], 100)]);
            // Step 0 is not turned in.
            assert_eq!(turn_in(&mut s, vendor, a, &[], &T), Ok(None));
            advance(&mut s, A_GUARDIAN_RISES, false, &T).unwrap();
            assert_eq!(values_of(&s), [(VALUE_INDEX[class as usize], 200)]);
            let before = s.clone();
            let (other, other_a) = STARTER_TURN_INS[(class as usize + 1) % 3];
            assert_eq!(turn_in(&mut s, other, other_a, &[], &T), Ok(None), "another class's vendor");
            assert_eq!(turn_in(&mut s, vendor, a + 1, &[], &T), Ok(None));
            assert_eq!(s, before);
            let (old, _) = held(&s, class).unwrap();
            turn_in(&mut s, vendor, a, &[], &T).unwrap().unwrap();
            assert_eq!(held(&s, class).unwrap().1, 2);
            assert_eq!(s.locate(old), None);
            assert_eq!(values_of(&s), [(VALUE_INDEX[class as usize], 300)]);
        }
        assert_eq!(step_content(0, 1), Ok(7864));
    }

    #[test]
    fn the_last_step_is_ended_by_no_completion_and_stays() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        // Step 6 (7861): no row in STEP_ENDS ends it (the Tower actions are next work).
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, 7861, 0x778, vec![0; el::BYTES]);
        let before = s.clone();
        assert_eq!(advance(&mut s, A_GUARDIAN_RISES, false, &T), Ok(None));
        assert_eq!(s, before);
    }

    /// The Sunbreakers' Challenge: two missions, then Zavala.
    const SUNBREAKER: u32 = 4_234_197_745;

    /// Shield Brothers, then a visit; and the line whose strikes are to be done again.
    #[test]
    fn a_mission_finished_before_the_quest_was_taken_counts() {
        const BEACHHEAD: u32 = 0xcbe6_5078;
        with_knobs(|| {
            let mut s = as_class(1);
            s.minted = (0x9000..0x9010).collect();
            crate::investment::snapshot::tests::with_instance(&mut s, line_step(BEACHHEAD, 0).unwrap(), 0x77D, vec![0; el::BYTES]);
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(held_line(&s, BEACHHEAD).unwrap().1, 0, "the strike is not done");
            s.completions.insert(294);
            assert_eq!((next_open(&s, BEACHHEAD, 0), next_open(&s, AGAIN[0], 0)), (1, 0));
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(held_line(&s, BEACHHEAD).unwrap().1, 1);
            s.completions.insert(quests().missions[&(AGAIN[0], 0)][0][0]);
            assert_eq!(next_open(&s, AGAIN[0], 0), 0);
        });
    }

    fn subclass_of(grid: u32) -> &'static crate::rewards::tables::ItemDef {
        crate::rewards::tables::tables().items.values().find(|i| i.talent_grid == grid && i.bucket == 3_284_755_031).unwrap()
    }

    /// The Path of the Striker starts with the super and its sixth step ends with the last node; every first subclass has both.
    #[test]
    fn a_subclass_brings_its_quest() {
        with_knobs(|| for (line, grid) in PATHS {
            let def = subclass_of(grid);
            let content = crate::content::item_index(def.hash).unwrap();
            let nodes = &crate::rewards::tables::tables().grids[&grid].nodes;
            let supers: Vec<_> = nodes.iter().filter(|n| n.row == 0 && n.column == 3).collect();
            assert_eq!(supers.len(), 1, "{line:#x}");
            let mut s = as_class(def.class_type as u32);
            s.minted = (0x9000..0x9020).collect();
            with_instance(&mut s, content, 0x500, vec![0; el::BYTES]);
            crate::investment::snapshot::tests::equip(&mut s, 0, 0x500);
            subclass_bought(&mut s, 0x500, &T);
            assert_eq!(held_line(&s, line), None, "its super is not bought");
            s.elements.get_mut(&0x500).unwrap()[el::NODE_STATES + supers[0].index as usize] = 1;
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(held_line(&s, line).unwrap().1, 0);
            let (old, _) = held_line(&s, line).unwrap();
            s.remove_instance(old).unwrap();
            new_step(&mut s, line_step(line, PATH_FULL).unwrap(), &T).unwrap();
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(held_line(&s, line).unwrap().1, PATH_FULL, "nodes are missing");
            for n in nodes {
                s.elements.get_mut(&0x500).unwrap()[el::NODE_STATES + n.index as usize] = 1;
            }
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(held_line(&s, line).unwrap().1, PATH_FULL + 1);
        });
    }

    #[test]
    fn an_armsday_ends_the_wait_for_the_alloys() {
        with_knobs(|| {
            const DAY: u64 = 86_400;
            let monday = 1_798_448_400 - 1_798_448_400 % DAY + 12 * 3600;
            let monday = (0..7).map(|n| monday + n * DAY).find(|t| (t / DAY + 3) % 7 == 0).unwrap();
            let start = || {
                let mut s = as_class(0);
                s.minted = (0x9000..0x9010).collect();
                with_instance(&mut s, line_step(ARMSDAY[0].0, 2).unwrap(), 0x501, vec![0; el::BYTES]);
                s
            };
            let step = |s: &Snapshot| held_line(s, ARMSDAY[0].0).unwrap().1;
            let mut s = start();
            for (days, is) in [(0, 2), (1, 2), (3, 3)] {
                end_waits(&mut s, &T, monday + days * DAY);
                assert_eq!(step(&s), is, "{days} days after the Monday");
            }
            let mut s = start();
            end_waits(&mut s, &T, monday + 2 * DAY);
            assert_eq!(step(&s), 3, "taken on a Wednesday");
        });
    }

    #[test]
    fn the_last_steps_that_had_no_end_have_one() {
        with_knobs(|| {
            const DAY: u64 = 86_400;
            let held_at = |line: u32, step: u32| {
                let mut s = as_class(0);
                s.minted = (0x9000..0x9020).collect();
                with_instance(&mut s, line_step(line, step).unwrap(), 0x501, vec![0; el::BYTES]);
                s
            };
            // Day 0 was a Thursday: the reset after it is on day 5, a Tuesday.
            let mut s = held_at(JOLLY_HOLLIDAY, 8);
            for (day, is) in [(20_000 - 20_000 % 7, 8), (20_000 - 20_000 % 7 + 4, 8), (20_000 - 20_000 % 7 + 5, 9)] {
                end_waits(&mut s, &T, day * DAY + 12 * 3600);
                assert_eq!(held_line(&s, JOLLY_HOLLIDAY).unwrap().1, is, "day {day}");
            }
            let mut s = held_at(BLIGHTED_WORLDS.0, 0);
            for (n, line) in BLIGHTED_WORLDS.1.into_iter().enumerate() {
                end_waits(&mut s, &T, 0);
                assert!(held_line(&s, BLIGHTED_WORLDS.0).is_some(), "{n} of three done");
                mark_done(&mut s, line);
            }
            end_waits(&mut s, &T, 0);
            assert!(held_line(&s, BLIGHTED_WORLDS.0).is_none() && is_done(&s, BLIGHTED_WORLDS.0));
        });
    }

    #[test]
    fn a_counted_step_pays_what_it_lists_once() {
        with_knobs(|| {
            let mut paid = 0;
            for (line, step) in [(TWO_GUARDIANS, 0), (TWO_GUARDIANS, 1), (TWO_GUARDIANS, 2)] {
                let mut s = as_class(0);
                s.minted = (0x9000..0x9020).collect();
                let content = line_step(line, step).unwrap();
                with_instance(&mut s, content, 0x501, vec![0; el::BYTES]);
                let gains = crate::tables::tables().bounties[&content].objectives.iter().enumerate().map(|(n, o)| (n, o.1)).collect::<Vec<_>>();
                let before = s.clone();
                counted(&mut s, &[(0x501, content, gains)], &T).unwrap().unwrap();
                assert_eq!(held_line(&s, line).unwrap().1, step + 1);
                for (item, _) in own_rewards(line, step).into_iter().filter(|r| super::super::talents::item_def(r.0).is_some()) {
                    if !own_rewards(line, step + 1).iter().any(|r| r.0 == item) {
                        assert!(s.quantity(item) > before.quantity(item) || s.given.iter().any(|i| s.content_of(*i) == Some(item)), "step {step}: {item}");
                        paid += 1;
                    }
                }
            }
            assert!(paid > 0);
        });
    }

    #[test]
    fn the_late_offers_come_with_their_reason_and_one_artifact_at_a_time() {
        with_knobs(|| {
            let done = |name: &str| crate::tables::tables().activities.values().find(|a| a.name == name).unwrap().index;
            let mut s = as_class(0);
            assert!(offered_late(&s, 0).is_empty());
            s.completions.insert(done("Regicide"));
            assert_eq!(offered_late(&s, 0), [vec![5099, 5100]]);
            mark_done(&mut s, COURT_OF_ORYX);
            assert!(offered_late(&s, 0).is_empty(), "her rune is still to come");
            s.set_attribute(&rune_key(), true.into());
            assert_eq!(offered_late(&s, 0), [vec![5099]], "given: not offered again");
            s.attributes.remove(&rune_key());
            s.completions.insert(done("The Iron Tomb"));
            assert_eq!(offered_late(&s, 0), [vec![6291], vec![5969]]);
            assert_eq!(offered_late(&s, 7 * 86_400)[1], [5970], "another week");
            mark_done(&mut s, ARTIFACTS[0]);
            assert_eq!(offered_late(&s, 0)[1], [5970], "never one that is done");
            with_instance(&mut s, crate::content::item_index(MEMORIES[6]).unwrap(), 0x500, vec![0; el::BYTES]);
            assert_eq!(offered_late(&s, 0)[1], [5975], "the one that is owned first");
            with_instance(&mut s, line_step(ARTIFACTS[3], 0).unwrap(), 0x501, vec![0; el::BYTES]);
            assert_eq!(offered_late(&s, 0), [vec![6291]], "one is held");
        });
    }

    #[test]
    fn a_quest_is_offered_once_its_reason_is_there_and_no_longer_when_it_is_held() {
        with_knobs(|| {
            let mut s = as_class(0);
            s.minted = (0x9000..0x9010).collect();
            assert!(offered(&s).is_empty());
            let tomb = crate::tables::tables().activities.values().find(|a| a.name == "The Iron Tomb").unwrap().index;
            s.completions.insert(tomb);
            assert_eq!(offered(&s), [6207]);
            new_step(&mut s, line_step(ECHOES, 1).unwrap(), &T).unwrap();
            assert!(offered(&s).is_empty());
            for (n, flags) in [(1, vec![4780]), (15, vec![4780, 5075]), (45, vec![4780, 5075, 5076, 5077])] {
                let first = crate::progression::layout::COMPLETIONS + 1081;
                s.profile[first..first + n].fill(2);
                assert_eq!(offered(&s), flags);
            }
            s.profile[crate::progression::layout::COMPLETIONS + 1081..][..50].fill(0);
            with_instance(&mut s, crate::content::item_index(4_100_639_360).unwrap(), 0x502, vec![0; el::BYTES]);
            assert_eq!(offered(&s), [5162], "a Sol Edge");
            mark_done(&mut s, 0x9219_0b3e);
            assert_eq!(offered(&s), [5159, 5162]);
        });
    }

    #[test]
    fn eris_takes_the_jagged_purpose_for_her_quest() {
        with_knobs(|| {
            let purpose = crate::content::item_index(JAGGED_PURPOSE).unwrap();
            let mut s = as_class(0);
            s.minted = (0x9000..0x9010).collect();
            assert!(of_use(&s, purpose));
            s.give(purpose, 1, 1).unwrap();
            assert!(offered(&s) == [6107] && !of_use(&s, purpose), "never a second");
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(s.quantity(purpose), 1, "kept until the quest is taken");
            let what = crate::investment::packages::interact(&mut s, 30, 36, 0, -1, &T).unwrap();
            assert!(held_line(&s, LIGHT_IN_THE_DARK).is_some() && s.quantity(purpose) == 0, "{what}");
            assert!(offered(&s).is_empty() && !of_use(&s, purpose));
        });
    }

    #[test]
    fn a_step_ends_when_the_mission_its_text_names_is_finished() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let mut s = as_class(0);
        crate::investment::snapshot::tests::with_instance(&mut s, line_step(SUNBREAKER, 0).unwrap(), 0x779, vec![0; el::BYTES]);
        let before = s.clone();
        assert_eq!(advance(&mut s, 264, false, &T), Ok(None), "the knob is off");
        assert_eq!(advance(&mut s, 248, true, &T), Ok(None), "the second step's mission");
        assert_eq!(s, before);
        advance(&mut s, 264, true, &T).unwrap().unwrap(); // A March of Fire
        assert_eq!(held_line(&s, SUNBREAKER).unwrap().1, 1);
        advance(&mut s, 248, true, &T).unwrap().unwrap(); // Bound by Fire
        assert_eq!(held_line(&s, SUNBREAKER).unwrap().1, 2);
    }

    #[test]
    fn a_mission_step_pays_its_own_reward_once() {
        const MALOK: (u32, u32) = (0xbbe6_286a, 3);
        with_knobs(|| {
            let mut s = as_class(0);
            crate::investment::snapshot::tests::with_instance(&mut s, line_step(MALOK.0, MALOK.1).unwrap(), 0x779, vec![0; el::BYTES]);
            s.completions.insert(340);
            assert_eq!(next_open(&s, MALOK.0, MALOK.1), MALOK.1, "played again for the sword");
            s.minted = (0x9001..0x9010).collect();
            advance(&mut s, 340, true, &T).unwrap().unwrap();
            let sword = own_rewards(MALOK.0, MALOK.1)[0].0;
            assert_eq!((held_line(&s, MALOK.0).unwrap().1, s.instances_of(sword).len()), (4, 1));
            advance(&mut s, 340, true, &T).unwrap();
            assert_eq!(s.instances_of(sword).len(), 1);
        });
    }

    #[test]
    fn one_strike_moves_on_every_quest_that_names_it() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let saber = 72;
        let both: Vec<_> = quests().missions.iter().filter(|(_, m)| m.iter().flatten().any(|a| *a == saber)).map(|(k, _)| *k).collect();
        assert_eq!((both.len(), ended_by(saber)), (2, 2));
        let mut s = as_class(0);
        for (i, &(line, step)) in both.iter().enumerate() {
            crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, step).unwrap(), 0x780 + i as u64, vec![0; el::BYTES]);
        }
        s.minted = vec![0x9001, 0x9002];
        advance(&mut s, saber, true, &T).unwrap().unwrap();
        for (line, step) in both {
            assert_eq!(held_line(&s, line).unwrap().1, step + 1, "{line:#x}");
        }
        assert!(s.minted.is_empty());
    }

    /// Our servers: "A Hero's Return" is passed over, and its weapon was never given (29 Dec); nor was any at The Iron Tomb (2 Jan).
    /// A vendor turns in no step of a line while it was abandoned: that flag is the kiosk's.
    #[test]
    fn the_kiosks_flag_is_the_one_every_turn_in_asks_to_be_off() {
        let q = quests();
        assert_eq!(q.abandoned.len(), 130);
        for (line, _, conditions, ..) in q.turn_ins.values() {
            let off = format!("!f{}", q.abandoned[line]);
            assert!(conditions.split(',').any(|c| c == off), "{line:#010x}: {conditions}");
        }
        assert!(crate::frontier::decides(q.values[&RISE_OF_IRON.0]), "closes the Plaguelands while its value is a step's");
    }

    /// "Legendary Weapon" and the like of a quest step are words: each step has what stands for them, and keeps its place without room.
    #[test]
    fn a_step_gives_what_its_words_stand_for() {
        let gear = &crate::tables::tables().bounty_gear;
        for content in [8407, 8417, 8525, 8527, 8556, 8559, 8570] {
            let (line, step) = held_step(content).unwrap();
            for class in 0..3 {
                let mut s = as_class(class);
                s.minted = (1..9).map(|n| 0xD100_0000_0000_0A00 + n).collect();
                let held = new_step(&mut s, content, &T).unwrap();
                let what = swap(&mut s, line, held, step, &T).unwrap();
                let got = gear[&content][0].items.iter().filter(|c| s.quantity(**c) > 0 || !s.instances_of(**c).is_empty()).count();
                assert_eq!(got, 1, "{content}, class {class}: {what}");
            }
            let mut s = as_class(0);
            s.minted = vec![0xD100_0000_0000_0A01];
            let held = new_step(&mut s, content, &T).unwrap();
            let before = s.clone();
            if swap(&mut s, line, held, step, &T).is_err() {
                assert_eq!(s, before, "{content}");
            }
        }
    }

    #[test]
    fn who_is_past_a_step_has_the_weapon_of_its_scene_once() {
        for (line, step, item, _, _) in PASSED_REWARDS {
            let weapon = crate::content::item_index(item).unwrap();
            let count = |s: &Snapshot| bucket_slots(s, crate::content::bucket_of(weapon).unwrap()).filter(|h| h.0 == weapon).count();
            let at = |step| {
                let mut s = as_class(0);
                crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, step).unwrap(), 0x780, vec![0; el::BYTES]);
                s.minted = vec![0x9001, 0x9002];
                s
            };
            assert!(pay_passed(&mut at(step), &T).is_empty(), "{line:#x}: still to do");
            if has_next(line, step) {
                let mut s = at(step + 1);
                assert_eq!(pay_passed(&mut s, &T).len(), 1, "{line:#x}");
                assert_eq!((count(&s), pay_passed(&mut s, &T).len()), (1, 0));
                let mut full = at(step + 1);
                full.minted.clear();
                assert!(pay_passed(&mut full, &T).is_empty());
                full.minted = vec![0x9003];
                assert_eq!(pay_passed(&mut full, &T).len(), 1, "given later when it could not be now");
            }
            let mut done = as_class(0);
            done.minted = vec![0x9004];
            mark_done(&mut done, line);
            assert_eq!((pay_passed(&mut done, &T).len(), count(&done)), (1, 1), "{line:#x}");
        }
    }

    #[test]
    fn every_mission_step_exists_and_names_an_activity() {
        assert!(quests().missions.len() > 60);
        for (&(line, step), activities) in &quests().missions {
            // Ending a line's last step would leave nothing held, and the vendor would offer the line again.
            assert!(line_step(line, step).is_ok() && has_next(line, step), "{line:#x} step {step}");
            assert!(activities.iter().all(|m| !m.is_empty()), "{line:#x} step {step}");
        }
    }

    #[test]
    fn a_push_that_did_not_go_out_is_put_back_and_due_again() {
        let who = None;
        let a = Committed { changes: Vec::new(), profile: Some(vec![1]) };
        let b = Committed { changes: Vec::new(), profile: Some(vec![2]) };
        queue(who, a);
        queue(who, b);
        let first = take_for(who).unwrap();
        assert_eq!(first.profile, Some(vec![1]));
        // The delivery failed: it goes back in front of the one behind it.
        requeue_for(who, first);
        assert_eq!(take_for(who).unwrap().profile, Some(vec![1]), "the same push is due again");
        assert_eq!(take_for(who).unwrap().profile, Some(vec![2]));
        assert!(take_for(who).is_none());
    }

    #[test]
    fn nothing_is_granted_while_creation_is_open() {
        use crate::player_store::{offers_creation, Sources, TEST_STORE};
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let id = Identity { account: 0xD101_0000_0AAA_A001, character: 0xD101_0000_0AAA_A101, profile: 0xD101_0000_0AAA_A201 };
        let src = Sources::default();
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(Store::in_memory(id, &src))));
        TEST_STORE.with(|t| t.set(Some(m)));
        std::env::remove_var("D1_CREATE_IF_NEW");
        assert!(!creation_open(), "knob off: as before");
        std::env::set_var("D1_CREATE_IF_NEW", "1");
        // Two sign-ons: withheld, and creation still offered after each.
        for _ in 0..2 {
            assert!(creation_open());
            assert_eq!(offers_creation(), Some(true));
        }
        m.lock().unwrap().begin_created(&src);
        assert!(creation_open(), "501 answered, the look not saved yet");
        m.lock().unwrap().finish_created();
        assert!(!creation_open(), "created: the grant is due");
        // The created look's profile goes to the client first.
        assert!(!profile_in_flight());
        m.lock().unwrap().chr_mut().profile_stale = true;
        assert!(profile_in_flight());
        // A record with a real Guardian, from before the `created` mark: as before.
        m.lock().unwrap().chr_mut().created = false;
        m.lock().unwrap().chr_mut().played = true;
        assert!(!creation_open());
        std::env::remove_var("D1_CREATE_IF_NEW");
        TEST_STORE.with(|t| t.set(None));
    }

    #[test]
    fn the_knob_is_off_unless_set_to_1() {
        // The test environment does not set it; nothing is due, nothing waits.
        assert!(!enabled());
        assert!(due().is_none());
        assert!(!waiting());
        assert_eq!(on_completed(A_GUARDIAN_RISES), None);
    }

    /// Every interaction that turns in what is held, once each, as a player would click them.
    fn talk(s: &mut Snapshot, line: u32) -> String {
        let step = held_line(s, line).expect("held").1;
        let ((vendor, a), sales) = quests().turn_ins.iter().filter(|(_, t)| t.0 == line && t.1 == step)
            .map(|(k, t)| (*k, t.3.clone())).min().unwrap_or_else(|| panic!("{line:#x} step {step} has no turn-in"));
        // The game shows the sales of the player's class.
        let sale = sales.into_iter().find(|n| crate::investment::packages::sale_fits(vendor, *n as u16, s.class_type)).unwrap_or(-1);
        s.minted = (0..12).map(|i| 0xD100_0000_0001_0000 + u64::from(step) * 16 + u64::from(line) * 4096 + i).collect();
        crate::investment::packages::interact(s, vendor as i8, a, 0, sale, &T).unwrap()
    }

    fn profile_value(s: &Snapshot, line: u32) -> i32 {
        let at = PROFILE_VALUES + 4 * quests().slots[&line];
        i32::from_le_bytes(s.profile[at..at + 4].try_into().unwrap())
    }

    /// With the knobs a new Guardian's quests need.
    fn with_knobs(run: impl FnOnce()) {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let was = std::env::var(VALUES_KNOB).ok();
        std::env::set_var(VALUES_KNOB, "1");
        let r = std::panic::catch_unwind(std::panic::AssertUnwindSafe(run));
        match was {
            Some(v) => std::env::set_var(VALUES_KNOB, v),
            None => std::env::remove_var(VALUES_KNOB),
        }
        r.unwrap_or_else(|e| std::panic::resume_unwind(e));
    }

    #[test]
    fn a_new_guardian_plays_the_starter_quest_and_the_first_story_line_to_the_end() {
        with_knobs(|| for class in 0..3 {
            let mut s = as_class(class);
            let line = starter_line(class).unwrap();
            grant_first(&mut s, &T, false).unwrap();
            advance(&mut s, A_GUARDIAN_RISES, true, &T).unwrap().unwrap();
            assert_eq!(profile_value(&s, line), 200, "the profile says step 1");
            talk(&mut s, line);
            let had = s.elements.len();
            talk(&mut s, line);
            assert_eq!(s.elements.len(), had + 4, "class {class}: a set of armour, the step swapped");
            assert_eq!(held_line(&s, line).unwrap().1, 3);
            let of = |b: std::ops::RangeInclusive<u8>| (0..u16::MAX).find(|c| crate::content::bucket_of(*c).is_some_and(|x| b.contains(&x))).unwrap();
            let (weapon, armour) = (of(2..=4), of(7..=11));
            assert_eq!(equipped(&mut s, weapon, &T), Ok(None), "the armour step");
            equipped(&mut s, armour, &T).unwrap().unwrap();
            talk(&mut s, line);
            equipped(&mut s, weapon, &T).unwrap().unwrap();
            talk(&mut s, line);
            assert_eq!((held_line(&s, line), profile_value(&s, line)), (None, -1), "finished");
            assert!(values_of(&s).contains(&(quests().values[&line], u32::MAX)));

            // The next line starts with it, and runs to its end.
            let story = STARTS[0].0;
            assert_eq!(held_line(&s, story).unwrap().1, 0);
            for _ in 0..11 {
                let step = held_line(&s, story).unwrap().1;
                match quests().missions.get(&(story, step)) {
                    Some(m) => {
                        for m in m {
                            assert_eq!(held_line(&s, story).unwrap().1, step, "every mission it names is asked for");
                            s.completions.insert(m[0]);
                            advance(&mut s, m[0], true, &T).unwrap().unwrap();
                        }
                    }
                    None => { talk(&mut s, story); }
                }
            }
            assert!(is_done(&s, story) && held_line(&s, story).is_none());
            assert_eq!(held_line(&s, STARTS[1].0).unwrap().1, 1, "The Dark Within started Against the Hive, past the talk nobody has");
        });
    }

    #[test]
    fn every_line_that_starts_by_itself_can_be_finished() {
        with_knobs(|| for line in STARTS.iter().map(|l| &l.0).chain([&RISE_OF_IRON.0]).chain(PATHS.iter().map(|p| &p.0)) {
            let path = PATHS.iter().find(|p| p.0 == *line);
            let mut s = as_class(path.map_or(1, |p| subclass_of(p.1).class_type as u32));
            let first = next_open(&s, *line, 0);
            crate::investment::snapshot::tests::with_instance(&mut s, line_step(*line, first).unwrap(), 0x77F, vec![0; el::BYTES]);
            for _ in 0..line_steps(*line).len() {
                let Some((_, step)) = held_line(&s, *line) else { break };
                s.minted = (0..12).map(|i| 0x7000 + u64::from(step) * 16 + i).collect();
                match quests().missions.get(&(*line, step)) {
                    Some(m) => {
                        for m in m {
                            assert_eq!(held_line(&s, *line).unwrap().1, step, "every mission it names is asked for");
                            s.completions.insert(m[0]);
                            advance(&mut s, m[0], true, &T).unwrap().unwrap();
                        }
                    }
                    // The Husk's quest: its weapon, then its raid and strike (`the_husks_quest_follows_the_weapon`).
                    None if *line == HUSK_LINE && [0, 3].contains(&step) => {
                        let (instance, _) = held_line(&s, *line).unwrap();
                        swap(&mut s, *line, instance, step, &T).unwrap();
                    }
                    None if PATHS.iter().any(|p| p.0 == *line) && step == PATH_FULL => {
                        let (instance, _) = held_line(&s, *line).unwrap();
                        swap(&mut s, *line, instance, step, &T).unwrap();
                    }
                    // What it counts, each objective by a row of its own.
                    None if visit_mask(*line, step) == 0 => {
                        let (instance, content) = (held_line(&s, *line).unwrap().0, line_step(*line, step).unwrap());
                        let goals = super::super::bounties::objectives(content).unwrap();
                        assert!(goals.iter().all(|o| super::super::counts::is_listed(o.0)), "{line:#x} step {step}");
                        let full = goals.iter().enumerate().map(|(slot, o)| (slot, o.1)).collect();
                        counted(&mut s, &[(instance, content, full)], &T).unwrap().unwrap();
                    }
                    None => { talk(&mut s, *line); }
                }
            }
            assert!(is_done(&s, *line), "{line:#x} stops at {:?}", held_line(&s, *line));
        });
    }

    /// Who holds The Sleeper Stirs from before signs on with 100 at its first step: it goes to 0, which opens The First Firewall.
    #[test]
    fn the_first_step_of_the_sleeper_reads_zero() {
        with_knobs(|| {
            let mut s = as_class(0);
            let line = crate::investment::sleeper::LINE;
            new_step(&mut s, line_step(line, 0).unwrap(), &T).unwrap();
            let at = PROFILE_VALUES + 4 * quests().slots[&line];
            s.profile[at..at + 4].copy_from_slice(&100i32.to_le_bytes());
            settle(&mut s, &T, &mut Vec::new());
            assert!(held_line(&s, line).is_some_and(|h| h.1 == 0));
            assert_eq!((profile_value(&s, line), value_at(line, 1)), (0, 200));
        });
    }

    /// Who finished King of the Mountain before keeps what the lists open; playing it again brings the quest, past what was played.
    #[test]
    fn rise_of_iron_starts_with_its_first_mission_only() {
        with_knobs(|| for played in [&[][..], &[389], &[389, 391]] {
            let mut s = as_class(0);
            let line = RISE_OF_IRON.0;
            s.completions.extend([387].iter().chain(played));
            settle(&mut s, &T, &mut Vec::new());
            assert!(held_line(&s, line).is_none() && !values_of(&s).iter().any(|v| v.0 == quests().values[&line]));
            s.minted = (0x9000..0x9100).collect();
            advance(&mut s, 387, true, &T).unwrap().unwrap();
            let step = held_line(&s, line).unwrap().1;
            assert_eq!(step, [1, 2, 7][played.len()], "{played:?}");
            assert!(profile_value(&s, line) >= 100 * (step as i32 + 1), "the vendors read its step");
            advance(&mut s, 387, true, &T).unwrap();
            assert_eq!(held_line(&s, line).unwrap().1, step, "once");
        });
    }

    #[test]
    fn the_class_quests_follow_the_level() {
        with_knobs(|| for (class, first, last) in LEGENDS {
            let mut s = as_class(class);
            s.minted = (0x9000..0x9100).collect();
            mark_done(&mut s, starter_line(class).unwrap());
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(held_line(&s, first).unwrap().1, 0, "class {class}: level 1 waits");
            crate::progression::add_xp(&mut s.profile, &crate::progression::Curves::load(), 100_000_000).unwrap();
            settle(&mut s, &T, &mut Vec::new());
            for step in [1, 3, 5, 7, 9] {
                assert_eq!(held_line(&s, first).unwrap().1, step, "class {class}");
                talk(&mut s, first);
            }
            assert_eq!(held_line(&s, last).unwrap().1, 1, "class {class}: level 40 is there already");
            talk(&mut s, last);
            assert!(is_done(&s, first) && is_done(&s, last));
        });
    }

    #[test]
    fn a_step_that_asks_for_a_bought_item_ends_once_it_is_held() {
        with_knobs(|| for (line, step, item) in BUYS {
            let mut s = as_class(1);
            s.minted = (0x9000..0x9100).collect();
            new_step(&mut s, line_step(line, step).unwrap(), &T).unwrap();
            assert!(end_bought_steps(&mut s, &T).is_empty(), "{line:#x}: nothing bought");
            let content = crate::content::item_index(item).unwrap();
            if crate::tables::tables().items[&content].instanced() {
                s.give_instance(content, T.to_vec()).unwrap();
            } else {
                s.give(content, 1, 1).unwrap();
            }
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(held_line(&s, line).unwrap().1, step + 1, "{line:#x}");
        });
    }

    #[test]
    fn a_guardian_past_a_story_line_is_not_sent_back() {
        with_knobs(|| {
            let mut s = as_class(1);
            s.completions = [168, 174, 176].into();
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(held_line(&s, 0x79eb_42ad).unwrap().1, 4, "after The World's Grave");
            assert_eq!(held_line(&s, 0x1aa5_b459), None, "the starter quest is not finished");
            let before = s.clone();
            settle(&mut s, &T, &mut Vec::new());
            assert_eq!(s, before, "once");
        });
    }

    #[test]
    fn a_step_three_vendors_turn_in_ends_at_the_last_visit() {
        with_knobs(|| {
            let line = 0x2548_8dc9; // House of Wolves: Variks, Petra, Brother Vance
            let mut s = as_class(1);
            crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, 0).unwrap(), 0x780, vec![0; el::BYTES]);
            let mut rows: Vec<_> = quests().turn_ins.iter().filter(|(_, t)| t.0 == line && t.1 == 0).map(|(k, _)| *k).collect();
            rows.sort_unstable();
            assert_eq!(rows.len(), 3);
            for (n, (vendor, a)) in rows.iter().enumerate() {
                assert_eq!(held_line(&s, line).unwrap().1, 0);
                turn_in(&mut s, *vendor, *a, &[], &T).unwrap().unwrap();
                if n < 2 {
                    assert!(turn_in(&mut s, *vendor, *a, &[], &T).is_err(), "each vendor once");
                    assert_eq!(values_of(&s).iter().filter(|v| v.1 == 1).count(), n + 1);
                }
            }
            assert_eq!(held_line(&s, line).unwrap().1, 1);
        });
    }

    #[test]
    fn the_lists_of_503_and_205_leave_a_held_line_to_the_profile() {
        let (ttk, story_only) = (quests().values[&0xfa11_fcd2], 9_999);
        let mut served = vec![(ttk, u32::MAX), (story_only, 5)];
        beside(&mut served, vec![(ttk, 200), (ttk + 1, 1)]);
        assert_eq!(served, [(ttk + 1, 1), (story_only, 5)], "the visit has no place in the profile");
    }

    #[test]
    fn a_line_that_skips_a_number_is_held_at_the_step_its_objective_names() {
        // Rise of Iron: vendor 121's interaction 7 reads 900 for "A New Path", the eighth step.
        let t = &quests().turn_ins[&(121, 7)];
        assert_eq!((t.0, t.1, value_at(t.0, t.1)), (0x1854_6b24, 7, 900));
        assert_eq!(value_at(t.0, 2), 300);
        for (k, t) in &quests().turn_ins {
            assert!(line_step(t.0, t.1).is_ok() || line_steps(t.0).is_empty(), "{k:?} names no step");
        }
    }
}
