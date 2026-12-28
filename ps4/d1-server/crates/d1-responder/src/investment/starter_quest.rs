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
//! ⚠ The **first sign-on grant is a stand-in of ours**: the original's grant moment is in no capture.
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
}

/// The story lines no vendor offers, and what each follows (ours, from the lines' own order; The Taken
/// King's levels are those of `story-frontier.tsv`: its first mission opens at 25, and from 34 the line
/// counts as finished so that what follows it is open; held, it would close that again).
const STARTS: [(u32, After); 4] = [
    (0x1aa5_b459, After::Starter),                     // Nothing Left but the Fall
    (0x79eb_42ad, After::Done(&[168, 169, 607])),      // Against the Hive, after The Dark Within
    (0x3fe5_f79c, After::Done(&[180, 181, 522, 580])), // Fruit of the Garden, after Chamber of Night
    (0xfa11_fcd2, After::Levels(25, 34, &[273, 274, 547, 598])), // The Taken King; Regicide
];

/// The most items [`settle`] can give at once: each line above, and a class line's start and its level step.
pub(super) const STARTS_MAX: usize = STARTS.len() + 3;

/// Each class's own quest, `(class, the line to 30, the line to 40)`: the first follows the starter quest,
/// the second the first.
const LEGENDS: [(u32, u32, u32); 3] = [(0, 0x0e19_2786, 0xa746_8999), (1, 0x3e94_52a2, 0x212b_ec2d), (2, 0x5550_e80f, 0x56b4_51f0)];
/// The levels their even steps ask for ("Reach Level 4."); each odd step is the talk after it.
const LEGEND_LEVELS: [u32; 5] = [4, 10, 15, 20, 30];
const LEGEND_LAST: u32 = 40;

/// shortcut: steps of those lines nothing here sees the end of (a talk no vendor has an interaction for,
/// two visits to the Reef, the return to the Tower) are passed over, until arrivals are handled.
const PASSED: [(u32, u32); 4] = [(0x79eb_42ad, 0), (0x3fe5_f79c, 1), (0x3fe5_f79c, 5), (0x3fe5_f79c, 11)];

const LINES: &str = include_str!("../../../../../fixtures/56578/vendor/quest-lines.tsv");
const TURN_INS: &str = include_str!("../../../../../fixtures/56578/vendor/quest-turnins.tsv");
const MISSIONS: &str = include_str!("../../../../../fixtures/56578/vendor/quest-missions.tsv");

/// The generated tables, 56578.
struct Quests {
    /// The unlock value index of a questline, by its hash.
    values: HashMap<u32, u16>,
    /// The line's slot in the profile's values ([`PROFILE_VALUES`]); none for an account's line.
    slots: HashMap<u32, usize>,
    /// `(vendor, interaction)` -> `(questline hash, the step it turns in, its other conditions, the sales
    /// it offers one of, the step's objective it is)`.
    turn_ins: HashMap<(u8, i16), (u32, u32, &'static str, Vec<i32>, usize)>,
    /// `questline hash` -> `(step, how far its value is ahead of 100 * (step + 1))`: five lines skip a number.
    ahead: HashMap<u32, BTreeMap<u32, u32>>,
    /// `(questline hash, step)` -> the activities whose completion ends it (any one).
    missions: HashMap<(u32, u32), Vec<u16>>,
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
            values,
            slots: rows(LINES).filter_map(|f| Some((hash(f.first()?)?, f.get(2)?.parse::<usize>().ok()?))).collect(),
            turn_ins,
            ahead,
            missions: rows(MISSIONS)
                .filter_map(|f| Some(((hash(f.first()?)?, f.get(1)?.parse::<u32>().ok()?), f.get(2)?.split(',').filter_map(|a| a.parse().ok()).collect())))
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

/// The value the client reads for `line` at `step`.
fn value_at(line: u32, step: u32) -> u32 {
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
fn served_flags() -> Vec<u16> {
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
    let held = out.len();
    out.extend(done(s).iter().filter_map(|l| Some((*quests().values.get(l)?, u32::MAX))));
    out[..held].sort_unstable();
    let mut seen = BTreeSet::new();
    out.retain(|v| seen.insert(v.0));
    out
}

/// The held and finished lines' values into the profile. A line given up goes back to 0.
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

/// The first step of `line` at or after `step` that is not [`PASSED`].
fn not_passed(line: u32, step: u32) -> u32 {
    (step..).find(|n| !PASSED.contains(&(line, *n))).unwrap_or(step)
}

/// The story lines that start by themselves and are due ([`STARTS`]), each once: at the step after the
/// last mission of it the character has finished, so nobody is sent back.
fn start_lines(s: &mut Snapshot, template: &[u8]) -> Vec<String> {
    let mut notes = Vec::new();
    let class = s.class_type;
    let own = LEGENDS.iter().find(|l| l.0 == class);
    let legends = own.into_iter().flat_map(|l| [(l.1, After::Starter), (l.2, After::Line(l.1))]).collect::<Vec<_>>();
    for (line, after) in STARTS.iter().chain(&legends) {
        let line = *line;
        let due = match after {
            After::Line(l) => is_done(s, *l),
            After::Starter => starter_line(s.class_type).is_some_and(|l| is_done(s, l)),
            After::Done(any) => any.iter().any(|a| s.completions.contains(a)),
            After::Levels(from, below, any) => crate::progression::character_level(&s.profile).is_some_and(|l| (*from..*below).contains(&l))
                || any.iter().any(|a| s.completions.contains(a)),
        };
        if !due || is_done(s, line) || held_line(s, line).is_some() {
            continue;
        }
        let last = quests().missions.iter().filter(|(k, m)| k.0 == line && m.iter().any(|a| s.completions.contains(a))).map(|(k, _)| k.1).max();
        let step = not_passed(line, last.map_or(0, |n| n + 1));
        let given = line_step(line, step).and_then(|c| new_step(s, c, template));
        notes.push(match given {
            Ok(soid) => format!("quest {line:#010x} starts at step {step} as {soid:#x}"),
            Err(e) => format!("quest {line:#010x} not started: {e}"),
        });
    }
    notes
}

/// The held steps that ask for a level the character has end.
/// shortcut: seen at the next quest change, mission end or sign-on, not at the level-up itself.
fn end_level_steps(s: &mut Snapshot, template: &[u8]) -> Vec<String> {
    let (class, level) = (s.class_type, crate::progression::character_level(&s.profile).unwrap_or(0));
    let mut notes = Vec::new();
    for (line, need) in LEGENDS.iter().filter(|l| l.0 == class)
        .flat_map(|l| LEGEND_LEVELS.iter().enumerate().map(|(n, need)| ((l.1, 2 * n as u32), *need)).chain([((l.2, 0), LEGEND_LAST)]))
    {
        let Some((instance, _)) = held_line(s, line.0).filter(|h| h.1 == line.1 && level >= need) else { continue };
        notes.push(swap(s, line.0, instance, line.1, template).unwrap_or_else(|e| e));
    }
    notes
}

/// After any quest change: the lines now due are started and the values written.
fn settle(s: &mut Snapshot, template: &[u8], notes: &mut Vec<String>) {
    if !values_enabled() {
        return;
    }
    notes.extend(start_lines(s, template));
    notes.extend(end_level_steps(s, template));
    write_values(s);
    super::bounties::live_order(&mut s.log);
}

/// `(content index, instance)` of every item in the Quests slots.
fn quest_slots(s: &Snapshot) -> impl Iterator<Item = (u16, u64)> + '_ {
    bucket_slots(s, 0x25)
}

fn bucket_slots(s: &Snapshot, bucket: u8) -> impl Iterator<Item = (u16, u64)> + '_ {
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
        let attributes = s.chr().attributes.iter().filter(|(k, _)| [DONE, VISITS].contains(&k.as_str())).map(|(k, v)| (k.clone(), v.clone())).collect();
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
fn starter_line(class: u32) -> Option<u32> {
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
/// is reused). `Ok(None)`: nothing to advance. Nothing is paid: the rewards these steps list have the
/// amount 0, a preview of the line's (both missions of The Nightstalker's Trail list the subclass).
pub fn advance(s: &mut Snapshot, activity: u16, missions: bool, template: &[u8]) -> Result<Option<String>, String> {
    let steps = &crate::rewards::tables::tables().quests;
    let starter = starter_line(s.class_type);
    let ended: Vec<(u32, u64, u32)> = quest_slots(s)
        .filter_map(|(content, instance)| {
            let def = steps.get(&crate::content::item_hash(content)?)?;
            let (line, step) = (def.questline, u32::try_from(def.position).ok()?);
            let by_row = starter == Some(line) && STEP_ENDS.contains(&(s.class_type, step, activity));
            let by_text = missions && quests().missions.get(&(line, step)).is_some_and(|m| m.contains(&activity));
            (by_row || by_text).then_some((line, instance, step))
        })
        .collect();
    let mut notes = Vec::new();
    for (line, instance, step) in ended {
        notes.push(swap(s, line, instance, step, template)?);
    }
    settle(s, template, &mut notes);
    Ok((!notes.is_empty()).then(|| notes.join("; ")))
}

/// How many quest steps name `activity`.
fn ended_by(activity: u16) -> usize {
    quests().missions.values().filter(|m| m.contains(&activity)).count()
}

fn has_next(line: u32, step: u32) -> bool {
    crate::rewards::tables::tables().quests.values().any(|q| q.questline == line && q.position == step as i32 + 1)
}

/// The objectives of `line`'s `step` that vendors turn in, as bits.
fn visit_mask(line: u32, step: u32) -> u64 {
    quests().turn_ins.values().filter(|t| t.0 == line && t.1 == step).fold(0, |m, t| m | 1 << t.4.min(63))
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

/// A vendor's turn-in of a held step: its conditions checked, the step swapped, its rewards paid with
/// `gifts` (what the sale taken holds: content, amount) and its completion recorded. A step several
/// vendors turn in is swapped at the last visit. `Ok(None)`: the interaction turns in nothing held.
pub fn turn_in(s: &mut Snapshot, vendor: u8, a: i16, gifts: &[(u16, u32)], template: &[u8]) -> Result<Option<String>, Refusal> {
    let Some(&(line, step, conditions, _, objective)) = quests().turn_ins.get(&(vendor, a)) else { return Ok(None) };
    let Some((instance, _)) = held_line(s, line).filter(|h| h.1 == step) else { return Ok(None) };
    if let Some(c) = unmet(conditions, s) {
        let why = format!("quest {line:#010x} step {step}: condition {c} of vendor {vendor} interaction {a} does not hold or cannot be checked; not advanced");
        return Err(Refusal::new(Status::NotAvailable, why));
    }
    let content = s.content_of(instance).unwrap_or_default();
    let row = crate::tables::tables().bounties.get(&content);
    let mut after = s.clone();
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
    rewards.extend(gifts.iter().filter(|g| !own.iter().any(|r| r.0 == g.0 && (r.1 > 0 || instanced(g.0)))));
    if !super::bounties::pay(&mut after, &rewards, store_io::curves().as_ref(), template, &mut notes) {
        return Err(Refusal::new(Status::NoRoom, notes.join("; ")));
    }
    settle(&mut after, template, &mut notes);
    super::bounties::live_order(&mut after.log);
    *s = after;
    Ok(Some(notes.join("; ")))
}

/// The held step is deleted and the next one given; after the line's last step there is none and the
/// line is recorded as finished.
fn swap(s: &mut Snapshot, line: u32, instance: u64, step: u32, template: &[u8]) -> Result<String, String> {
    let step_after = if values_enabled() { not_passed(line, step + 1) } else { step + 1 };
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
    super::bounties::live_order(&mut s.log);
    Ok(format!("quest {line:#010x}: step {step} {instance:#x} deleted, {given}"))
}

/// The starter quest's two equip steps, `(step, whether a weapon ends it)`.
const EQUIP_STEPS: [(u32, bool); 2] = [(3, false), (5, true)];

/// `content` was equipped: the starter quest's step that asks for a new weapon or piece of armour ends.
/// shortcut: any weapon or armour does, the step does not remember which one it gave.
fn equipped(s: &mut Snapshot, content: u16, template: &[u8]) -> Result<Option<String>, String> {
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
/// Who the sign-on grant concerns: the player and the class the served Guardian has, so a new
/// character of another class on the same identity is granted its own.
type Key = (Option<Identity>, u32);
/// Keys whose sign-on grant is settled (granted, refused with a reason, or given up).
static SETTLED: Mutex<Vec<Key>> = Mutex::new(Vec::new());
/// Tries used so far, by key.
static ATTEMPTS: Mutex<Vec<(Key, u32)>> = Mutex::new(Vec::new());
/// Keys that saw A Guardian Rises complete in this process (the store records the completion a
/// moment after the swap, so a grant that runs between them must not hand out step 0).
static AGR_SEEN: Mutex<Vec<Key>> = Mutex::new(Vec::new());
/// One at a time: the grant's and the swap's read-check-commit never interleave.
static LOCK: Mutex<()> = Mutex::new(());
/// Our own retry budget (not a value from the game): the store's profile is decoded a second or two
/// after sign-on, and the connection's idle tick retries every 250 ms.
const MAX_ATTEMPTS: u32 = 240;

fn key() -> Key {
    // The Guardian's own class, as `store_io::load` reads it: the default made every Guardian a Titan.
    let class = crate::player_store::view(|s| crate::player_store::guardian_class(s.chr().profile_object.as_deref())).flatten();
    (crate::players::current(), class.unwrap_or(0).into())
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
}

fn queue(who: Option<Identity>, c: Committed) {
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
    take_for(k.0)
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

/// `adds` (instance, content, what each objective gains) counted on the held items, up to each objective's
/// completion value. A quest step whose objectives are all full then ends, unless a vendor takes it in.
fn counted(s: &mut Snapshot, adds: &[(u64, u16, Vec<(usize, u32)>)], template: &[u8]) -> Result<Option<String>, String> {
    let mut notes = Vec::new();
    for (instance, content, gains) in adds {
        let Some(need) = crate::tables::tables().bounties.get(content).map(|b| &b.objectives) else { continue };
        let Some(mut e) = s.elements.get(instance).cloned() else { continue };
        let now = |e: &[u8], slot: usize| el::u32_at(e, el::OBJECTIVES + 4 * slot);
        let mut changed = false;
        for &(slot, n) in gains {
            let (was, full) = (now(&e, slot), need[slot].1);
            if was < full {
                let is = was.saturating_add(n).min(full);
                super::bounties::set_objective(*content, &mut e, slot, is)?;
                notes.push(format!("{content} objective {slot}: {is} of {full}"));
                changed = true;
            }
        }
        if !changed {
            continue;
        }
        let ends = need.iter().enumerate().all(|(slot, o)| now(&e, slot) >= o.1);
        s.set_element(*instance, e);
        let step = held_step(*content).filter(|(line, step)| ends && values_enabled() && visit_mask(*line, *step) == 0);
        if let Some((line, step)) = step {
            notes.push(swap(s, line, *instance, step, template)?);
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
    let run = || -> anyhow::Result<Option<String>> {
        let adds = |profile: Vec<u8>| -> Vec<(u64, u16, Vec<(usize, u32)>)> {
            let s = Snapshot { profile, ..Default::default() };
            [0x1a, 0x25].into_iter().flat_map(|b| bucket_slots(&s, b))
                .map(|(content, instance)| (instance, content, super::counts::counts(content, event, &at)))
                .filter(|a| !a.2.is_empty()).collect()
        };
        let Some(profile) = crate::player_store::view(|s| s.chr().profile_object.clone()).flatten() else { return Ok(None) };
        if adds(profile).is_empty() {
            return Ok(None);
        }
        let _turn = crate::vendor::between_ops();
        let _one = LOCK.lock().map_err(|_| anyhow::anyhow!("lock poisoned"))?;
        let held = crate::player_store::view(|s| s.chr().profile_object.clone()).flatten().map(adds).unwrap_or_default();
        let before = store_io::load(&held.iter().map(|a| a.0).collect::<Vec<_>>(), held.len() + STARTS_MAX)?;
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
    if !enabled() || by_text == 0 && !starts && !STEP_ENDS.iter().any(|e| e.2 == activity) {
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
        let before = store_io::load(&[], by_text.max(1) + STARTS_MAX)?;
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
                let what = counted(&mut s, &one(objectives - 1, 1), &T).unwrap().unwrap();
                if content == 8599 {
                    assert!(what.contains("(8600) given"), "{what}");
                    assert_eq!(s.content_of(0x501), None);
                } else {
                    assert_eq!(s.content_of(0x501), Some(content), "{what}");
                    assert_eq!(counted(&mut s, &one(0, 1), &T).unwrap(), None, "full: nothing changes");
                }
            }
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
    fn one_strike_moves_on_every_quest_that_names_it() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let saber = 72;
        let both: Vec<_> = quests().missions.iter().filter(|(_, m)| m.contains(&saber)).map(|(k, _)| *k).collect();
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

    #[test]
    fn every_mission_step_exists_and_names_an_activity() {
        assert!(quests().missions.len() > 60);
        for (&(line, step), activities) in &quests().missions {
            // Ending a line's last step would leave nothing held, and the vendor would offer the line again.
            assert!(line_step(line, step).is_ok() && has_next(line, step), "{line:#x} step {step}");
            assert!(!activities.is_empty(), "{line:#x} step {step}");
            let content = line_step(line, step).unwrap();
            let paid = crate::tables::tables().bounties.get(&content).is_some_and(|b| b.rewards.iter().any(|r| r.1 > 0));
            assert!(!paid, "{line:#x} step {step} lists a real reward, which `advance` does not pay");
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
                        s.completions.insert(m[0]);
                        advance(&mut s, m[0], true, &T).unwrap().unwrap();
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
        with_knobs(|| for (line, _) in &STARTS {
            let mut s = as_class(1);
            let first = not_passed(*line, 0);
            crate::investment::snapshot::tests::with_instance(&mut s, line_step(*line, first).unwrap(), 0x77F, vec![0; el::BYTES]);
            for _ in 0..line_steps(*line).len() {
                let Some((_, step)) = held_line(&s, *line) else { break };
                s.minted = (0..12).map(|i| 0x7000 + u64::from(step) * 16 + i).collect();
                match quests().missions.get(&(*line, step)) {
                    Some(m) => {
                        s.completions.insert(m[0]);
                        advance(&mut s, m[0], true, &T).unwrap().unwrap();
                    }
                    None => { talk(&mut s, *line); }
                }
            }
            assert!(is_done(&s, *line), "{line:#x} stops at {:?}", held_line(&s, *line));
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
