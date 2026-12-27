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
//! What this does not do (next work): counted steps (kills, patrols, items) do not end. Nothing in the
//! manifest's objective definitions names a counter's source. Turn-ins that carry a sale are not handled.

use std::collections::HashMap;
use std::sync::{Mutex, OnceLock};

use serde_json::Value;

use super::snapshot::Snapshot;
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

const LINES: &str = include_str!("../../../../../fixtures/56578/vendor/quest-lines.tsv");
const TURN_INS: &str = include_str!("../../../../../fixtures/56578/vendor/quest-turnins.tsv");
const MISSIONS: &str = include_str!("../../../../../fixtures/56578/vendor/quest-missions.tsv");

/// The generated tables, 56578.
struct Quests {
    /// The unlock value index of a questline, by its hash.
    values: HashMap<u32, u16>,
    /// `(vendor, interaction)` -> `(questline hash, the step it turns in, its other conditions)`.
    turn_ins: HashMap<(u8, i16), (u32, u32, &'static str)>,
    /// `(questline hash, step)` -> the activities whose completion ends it (any one).
    missions: HashMap<(u32, u32), Vec<u16>>,
}

fn quests() -> &'static Quests {
    static Q: OnceLock<Quests> = OnceLock::new();
    Q.get_or_init(|| {
        // Comment and column-name lines do not parse as rows.
        let rows = |text: &'static str| text.lines().filter(|l| !l.starts_with('#')).map(|l| l.split('\t').collect::<Vec<_>>());
        let hash = |s: &str| -> Option<u32> { u32::from_str_radix(s.strip_prefix("0x")?, 16).ok() };
        Quests {
            values: rows(LINES).filter_map(|f| Some((hash(f.first()?)?, f.get(1)?.parse::<u16>().ok()?))).collect(),
            turn_ins: rows(TURN_INS)
                .filter_map(|f| Some(((f.first()?.parse::<u8>().ok()?, f.get(1)?.parse::<i16>().ok()?), (hash(f.get(2)?)?, f.get(3)?.parse::<u32>().ok()?, *f.get(4)?))))
                .collect(),
            missions: rows(MISSIONS)
                .filter_map(|f| Some(((hash(f.first()?)?, f.get(1)?.parse::<u32>().ok()?), f.get(2)?.split(',').filter_map(|a| a.parse().ok()).collect())))
                .collect(),
        }
    })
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

/// The held steps as the client reads them: a vendor's turn-in is offered at `100 * (step + 1)`.
fn values_of(s: &Snapshot) -> Vec<(u16, u32)> {
    let steps = &crate::rewards::tables::tables().quests;
    let mut out: Vec<(u16, u32)> = quest_slots(s)
        .filter_map(|(content, _)| {
            let def = steps.get(&crate::content::item_hash(content)?)?;
            let step = u32::try_from(def.position).ok()?;
            Some((*quests().values.get(&def.questline)?, 100 * (step + 1)))
        })
        .collect();
    out.sort_unstable();
    out.dedup_by_key(|v| v.0);
    out
}

/// `(content index, instance)` of every item in the Quests slots.
fn quest_slots(s: &Snapshot) -> impl Iterator<Item = (u16, u64)> + '_ {
    let (first, count, _) = crate::vendor::bucket(0x25).unwrap_or_default();
    (first..first + count).filter_map(move |slot| {
        let (content, instance, ..) = s.profile_slot(slot);
        (instance != 0).then_some((content, instance))
    })
}

/// The unlock values of the character the current connection plays; none with the knob off.
pub fn unlock_values() -> Vec<(u16, u32)> {
    if !values_enabled() {
        return Vec::new();
    }
    crate::player_store::view(|s| {
        let profile = s.chr().profile_object.clone()?;
        let class_type = crate::player_store::guardian_class(Some(&profile)).unwrap_or(0).into();
        Some(values_of(&Snapshot { profile, class_type, ..Default::default() }))
    }).flatten().unwrap_or_default()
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
    Ok((!notes.is_empty()).then(|| notes.join("; ")))
}

/// How many quest steps name `activity`.
fn ended_by(activity: u16) -> usize {
    quests().missions.values().filter(|m| m.contains(&activity)).count()
}

fn has_next(line: u32, step: u32) -> bool {
    crate::rewards::tables::tables().quests.values().any(|q| q.questline == line && q.position == step as i32 + 1)
}

/// A vendor's turn-in of a held step: its conditions checked, the step swapped, its rewards paid and
/// its completion recorded. `Ok(None)`: the interaction turns in nothing that is held.
pub fn turn_in(s: &mut Snapshot, vendor: u8, a: i16, template: &[u8]) -> Result<Option<String>, Refusal> {
    let Some(&(line, step, conditions)) = quests().turn_ins.get(&(vendor, a)) else { return Ok(None) };
    let Some((instance, _)) = held_line(s, line).filter(|h| h.1 == step) else { return Ok(None) };
    if let Some(c) = unmet(conditions, s) {
        let why = format!("quest {line:#010x} step {step}: condition {c} of vendor {vendor} interaction {a} does not hold or cannot be checked; not advanced");
        return Err(Refusal::new(Status::NotAvailable, why));
    }
    let content = s.content_of(instance).unwrap_or_default();
    let row = crate::tables::tables().bounties.get(&content);
    let mut after = s.clone();
    let mut notes = Vec::new();
    if let Some(b) = row {
        super::bounties::record_completion(&mut after, content, b, &mut notes)?;
    }
    // The next step first, then the rewards: with no room for one of them nothing is turned in.
    notes.insert(0, swap(&mut after, line, instance, step, template).map_err(|e| Refusal::new(Status::NoRoom, e))?);
    if let Some(b) = row {
        if !super::bounties::pay(&mut after, &b.rewards, store_io::curves().as_ref(), template, &mut notes) {
            return Err(Refusal::new(Status::NoRoom, notes.join("; ")));
        }
        super::bounties::live_order(&mut after.log);
    }
    *s = after;
    Ok(Some(notes.join("; ")))
}

/// The held step is deleted and the next one given; after the line's last step there is none.
fn swap(s: &mut Snapshot, line: u32, instance: u64, step: u32, template: &[u8]) -> Result<String, String> {
    let next = has_next(line, step).then(|| line_step(line, step + 1)).transpose()
        .map_err(|e| format!("quest {line:#010x}: step {step} is held, step {} is unresolved ({e}); not advanced", step + 1))?;
    s.remove_instance(instance)?;
    let given = match next {
        Some(next) => format!("step {} ({next}) given as {:#x}", step + 1, new_step(s, next, template)?),
        None => "it was the last step".into(),
    };
    super::bounties::live_order(&mut s.log);
    Ok(format!("quest {line:#010x}: step {step} {instance:#x} deleted, {given}"))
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
    let before = match store_io::load(&[], 1) {
        Ok(b) => b,
        Err(e) => {
            if tried(k)? >= MAX_ATTEMPTS {
                return Err(format!("starter quest: given up, no store state ({e:#})"));
            }
            return Ok(false);
        }
    };
    let mut after = before.clone();
    let note = grant_first(&mut after, &store_io::template(), agr)?;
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

/// The store's completion of `activity` (a `Complete`, `CompleteAside` or `Recomplete`), for the
/// current player: the step it ends is swapped, and the profile the completion then edits already
/// holds the swap. The push (deletion, new item, profile) is queued for the connection ahead of the
/// completion's own. The profile is adopted by the store at once and left out of the queued
/// delivery, or the later delivery would put the older profile back.
pub fn on_completed(activity: u16) -> Option<String> {
    let missions = values_enabled();
    // One new item for each quest this completion can move on.
    let by_text = if missions { ended_by(activity) } else { 0 };
    if !enabled() || by_text == 0 && !STEP_ENDS.iter().any(|e| e.2 == activity) {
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
        let before = store_io::load(&[], by_text.max(1))?;
        let mut after = before.clone();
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
    use crate::investment::snapshot::{element as el, tests::snapshot, Place, Touch};

    const T: [u8; el::BYTES] = [0; el::BYTES];

    fn as_class(class: u32) -> Snapshot {
        let mut s = snapshot();
        s.class_type = class;
        s.minted = (0..4).map(|i| 0xD100_0000_0000_0901 + i).collect();
        s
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
        let mut s = as_class(7);
        let before = s.clone();
        let why = grant_first(&mut s, &T, false).unwrap_err();
        assert!(why.contains("class 7") && why.contains("nothing granted"), "{why}");
        assert_eq!(s, before);
    }

    #[test]
    fn a_finished_agr_gives_step_1_and_a_held_step_is_not_given_again() {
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
        for class in 0..3 {
            let mut s = as_class(class);
            grant_first(&mut s, &T, false).unwrap();
            let (old, _) = held(&s, class).unwrap();
            s.log.clear();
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
            assert_eq!(rows, [(STARTER_TURN_INS[class as usize], 1)], "class {class}");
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
        let ((vendor, a), line, step) = other_line(true);
        let value = quests().values[&line];
        let mut s = as_class(1);
        grant_first(&mut s, &T, false).unwrap();
        crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, step).unwrap(), 0x779, vec![0; el::BYTES]);
        let mut want = vec![(VALUE_INDEX[1], 100), (value, 100 * (step + 1))];
        want.sort_unstable();
        assert_eq!(values_of(&s), want);
        turn_in(&mut s, vendor, a, &T).unwrap().unwrap();
        assert_eq!(held_line(&s, line).unwrap().1, step + 1);
        assert!(values_of(&s).contains(&(value, 100 * (step + 2))));
        assert_eq!(held(&s, 1).unwrap().1, 0, "the starter quest is where it was");
        let done = s.clone();
        assert_eq!(turn_in(&mut s, vendor, a, &T), Ok(None), "that step is no longer held");
        assert_eq!(s, done);
    }

    #[test]
    fn a_turn_in_of_the_last_step_leaves_nothing_held() {
        let ((vendor, a), line, step) = other_line(false);
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, step).unwrap(), 0x77A, vec![0; el::BYTES]);
        turn_in(&mut s, vendor, a, &T).unwrap().unwrap();
        assert_eq!(held_line(&s, line), None);
        assert_eq!(values_of(&s), []);
        assert_eq!(s.log[0], Touch::Deleted(0x77A));
        assert_eq!(s.minted.len(), 4, "nothing was given");
    }

    #[test]
    fn a_turn_in_with_rewards_pays_them_once_and_records_the_completion() {
        // Vendor 120, interaction 4: 1000 Vanguard reputation on a line's last step.
        let (line, step, _) = quests().turn_ins[&(120, 4)];
        let content = line_step(line, step).unwrap();
        let hash = crate::content::item_hash(content).unwrap();
        let need: Vec<u32> = crate::tables::tables().bounties[&content].objectives.iter().map(|o| o.1).collect();
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, content, 0x77B, vec![0; el::BYTES]);
        s.bounties.insert(hash, (vec![0; need.len()], false));
        let before = s.clone();
        assert!(turn_in(&mut s, 120, 4, &T).is_err(), "the record is incomplete");
        assert_eq!(s, before);
        s.bounties.insert(hash, (need, true));
        turn_in(&mut s, 120, 4, &T).unwrap().unwrap();
        assert_eq!(s.reputation_grants.iter().map(|g| g.1).collect::<Vec<_>>(), [1000]);
        assert_eq!(s.bounties_done, [hash]);
        let paid = s.clone();
        assert_eq!(turn_in(&mut s, 120, 4, &T), Ok(None));
        assert_eq!(s, paid, "paid once");
    }

    #[test]
    fn a_turn_in_with_no_room_for_its_reward_changes_nothing() {
        // `give_instance`'s grid step reads D1_ENGRAM_SOURCES.
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        // Vendor 121, interaction 0: its reward is a piece of gear.
        let (line, step, _) = quests().turn_ins[&(121, 0)];
        let content = line_step(line, step).unwrap();
        let gear = crate::tables::tables().bounties[&content].rewards.iter().map(|r| r.0)
            .find(|&r| crate::investment::talents::item_def(r).is_some_and(|d| d.instanced)).expect("an instanced reward");
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, content, 0x77E, vec![0; el::BYTES]);
        let minted = std::mem::replace(&mut s.minted, (0x9000..0x9100).collect());
        while s.give_instance(gear, T.to_vec()).is_ok() {}
        s.minted = minted;
        let before = s.clone();
        assert_eq!(turn_in(&mut s, 121, 0, &T).unwrap_err().status, Status::NoRoom);
        assert_eq!(s, before);
    }

    #[test]
    fn a_turn_in_with_a_condition_that_cannot_be_met_is_refused() {
        assert!(!holds("?21:0", &[], &[]), "a token the generator could not decode");
        assert!(holds("v797=0", &[], &[]) && !holds("v797=1", &[], &[]));
        assert!(holds("!f7604", &[], &[1]) && !holds("!f1", &[], &[1]) && holds("f1", &[], &[1]) && !holds("f2", &[], &[1]));
        // The one row that needs a flag to be set, which nothing serves.
        let (&(vendor, a), &(line, step, conditions)) =
            quests().turn_ins.iter().find(|(_, v)| v.2.starts_with('f') || v.2.contains(",f")).expect("a row with a flag");
        let mut s = as_class(1);
        crate::investment::snapshot::tests::with_instance(&mut s, line_step(line, step).unwrap(), 0x77C, vec![0; el::BYTES]);
        let before = s.clone();
        let why = turn_in(&mut s, vendor, a, &T).unwrap_err().why;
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
        for class in 0..3 {
            let (vendor, a) = STARTER_TURN_INS[class as usize];
            let mut s = as_class(class);
            assert_eq!(values_of(&s), []);
            grant_first(&mut s, &T, false).unwrap();
            assert_eq!(values_of(&s), [(VALUE_INDEX[class as usize], 100)]);
            // Step 0 is not turned in.
            assert_eq!(turn_in(&mut s, vendor, a, &T), Ok(None));
            advance(&mut s, A_GUARDIAN_RISES, false, &T).unwrap();
            assert_eq!(values_of(&s), [(VALUE_INDEX[class as usize], 200)]);
            let before = s.clone();
            let (other, other_a) = STARTER_TURN_INS[(class as usize + 1) % 3];
            assert_eq!(turn_in(&mut s, other, other_a, &T), Ok(None), "another class's vendor");
            assert_eq!(turn_in(&mut s, vendor, a + 1, &T), Ok(None));
            assert_eq!(s, before);
            let (old, _) = held(&s, class).unwrap();
            turn_in(&mut s, vendor, a, &T).unwrap().unwrap();
            assert_eq!(held(&s, class).unwrap().1, 2);
            assert_eq!(s.locate(old), None);
            assert_eq!(values_of(&s), [(VALUE_INDEX[class as usize], 300)]);
        }
        assert_eq!(step_content(0, 1), Ok(7864));
    }

    #[test]
    fn the_last_step_is_ended_by_no_completion_and_stays() {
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
}
