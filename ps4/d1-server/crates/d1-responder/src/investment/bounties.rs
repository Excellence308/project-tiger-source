// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! 402 `inventory_perform_item_action` with action 1 on a bounty: the turn-in.
//!
//! The live Tower capture (#328, 1113-1117 s) turned in three bounties this way: a 402
//! `{I {flag 1, instance, content}, action 1}` on the bounty, then one family-4 push carrying **the
//! bounty deleted, one 15-byte item update for each of the 10 equipped items** (their XP share) and
//! the profile, then the reply, whose value is **0** (402's replies carry 0, unlike the others).
//! Action 1 on gear is the dismantle; the action index is per item definition.
//!
//! Served here (behind `D1_SOCIAL=1`, the player store on):
//! - the item must be a held bounty or quest step (`tables::bounties`, stream I's manifest table);
//! - completion: when the player store keeps a record of it (`PlayerStore::bounties`), its
//!   objectives must be complete; ⚠ when it keeps none (progress was never reported to it), the
//!   client's own check stands, and the turn-in says so;
//! - rewards: "Experience" into the character's level (the profile, `progression::add_xp`) and, at
//!   `grid.xp_share`, into each equipped item that has a talent grid (element `+0x38`); the
//!   "… Reputation" pseudo-items into the store's reputation; real items into their buckets;
//! - a quest step gives the questline's next step.

use d1_bap::investment_ops::ItemSelector;

use super::snapshot::{element as el, Snapshot, Touch};
use super::{Refusal, Status};
use crate::bounties::{reward_progression, EXPERIENCE};
use crate::tables::BountyRow;

/// The action index a bounty's turn-in sends (#328).
pub const TURN_IN: i32 = 1;

pub fn is_bounty(content: u16) -> bool {
    crate::tables::tables().bounties.contains_key(&content)
}

/// The order of the live turn-in push: the deletion, the item updates, then the account and the profile.
pub(super) fn live_order(log: &mut [Touch]) {
    log.sort_by_key(|t| match t {
        Touch::Deleted(_) => 0,
        Touch::Item(_) => 1,
        Touch::Account => 2,
        Touch::Profile => 3,
    });
}

/// The `objective` control command (#1228): objective `slot` of a bounty's or quest step's element set
/// to `value` (absolute, at most its completion value). A refusal changes nothing.
pub fn set_objective(content: u16, element: &mut [u8], slot: usize, value: u32) -> Result<(), String> {
    let def = crate::tables::tables().bounties.get(&content).ok_or_else(|| format!("{content} is not a bounty or quest step"))?;
    let &(_, need) = def.objectives.get(slot).filter(|_| slot < el::OBJECTIVE_COUNT)
        .ok_or_else(|| format!("{content} has no objective {slot} ({} objectives)", def.objectives.len()))?;
    if value > need {
        return Err(format!("{value} is above objective {slot}'s completion value {need}"));
    }
    if element.len() != el::BYTES {
        return Err(format!("the element is {} bytes, not {}", element.len(), el::BYTES));
    }
    el::set_i32(element, el::OBJECTIVES + 4 * slot, value as i32);
    Ok(())
}

/// One more on objective `slot`, up to its completion value. False when it was there already.
pub fn count_objective(content: u16, element: &mut [u8], slot: usize) -> Result<bool, String> {
    if element.len() != el::BYTES || slot >= el::OBJECTIVE_COUNT {
        return Err(format!("no objective {slot} in an element of {} bytes", element.len()));
    }
    let now = el::u32_at(element, el::OBJECTIVES + 4 * slot);
    let need = crate::tables::tables().bounties.get(&content).and_then(|b| b.objectives.get(slot)).map_or(0, |o| o.1);
    if now >= need {
        return Ok(false);
    }
    set_objective(content, element, slot, now + 1).map(|()| true)
}

/// Objectives a Crucible win counts for, by what the game's own text asks: "Win a Crucible match in any
/// playlist" (three versions of Live Fire Exercise) and "Win 7 matches" (Making an Impact). No field of the
/// definitions says what an objective counts, so each one is listed by hand (#1228).
const CRUCIBLE_WIN: [u32; 4] = [2638480528, 3729355702, 2174491944, 3754062310];
/// "Complete 3 matches in the Trials of Osiris" (Trial Run), won or lost.
const TRIALS_MATCH: [u32; 1] = [2344906230];

/// The bounties and quest steps one finished Crucible match counts for, as (item, objective slot), from the
/// host's outcome word (`crucible:won:place=1:trials=3-1`).
/// shortcut: a Private Match counts too, until the host's outcome says it was one.
pub fn crucible_counts(source: &str) -> Vec<(u16, usize)> {
    let mut words = source.split(':');
    if words.next() != Some("crucible") {
        return Vec::new();
    }
    let won = words.next() == Some("won");
    let trials = words.any(|w| w.starts_with("trials="));
    let counts = |o: &u32| (won && CRUCIBLE_WIN.contains(o)) || (trials && TRIALS_MATCH.contains(o));
    let mut out: Vec<(u16, usize)> = crate::tables::tables().bounties.iter()
        .flat_map(|(&c, b)| b.objectives.iter().enumerate().filter(|(_, (o, _))| counts(o)).map(move |(slot, _)| (c, slot)))
        .collect();
    out.sort_unstable();
    out
}

/// `D1_BOUNTY_COUNTS`: on with `1` (unset, empty or anything else: off).
pub fn counts_on() -> bool {
    std::env::var("D1_BOUNTY_COUNTS").is_ok_and(|v| v.trim() == "1")
}

/// The store's record of the item's objectives, when it keeps one: an incomplete one refuses, a
/// complete one is recorded as turned in.
pub(super) fn record_completion(s: &mut Snapshot, content: u16, b: &BountyRow, notes: &mut Vec<String>) -> Result<(), Refusal> {
    let hash = crate::content::item_hash(content).unwrap_or(0);
    match s.bounties.get(&hash) {
        Some((progress, completed)) => {
            let done = *completed || b.objectives.iter().enumerate().all(|(i, &(_, need))| progress.get(i).copied().unwrap_or(0) >= need);
            if !done {
                return Err(Refusal::new(Status::NotAvailable, format!("bounty {content}: objectives {progress:?} of {:?}", b.objectives)));
            }
            s.bounties_done.push(hash);
        }
        None => notes.push("no progress record in the store: the client's completion check stands".to_string()),
    }
    Ok(())
}

/// A turned-in item's rewards, into `s`; what could not be given is noted. False: a reward's bucket is full.
pub(super) fn pay(s: &mut Snapshot, rewards: &[(u16, u32)], curves: Option<&crate::progression::Curves>, template: &[u8], notes: &mut Vec<String>) -> bool {
    let t = crate::tables::tables();
    let mut room = true;
    for &(reward, amount) in rewards {
        match reward_progression(t, reward) {
            Some(EXPERIENCE) => {
                match curves {
                    Some(c) => match crate::progression::add_xp(&mut s.profile, c, amount) {
                        Ok(g) => {
                            s.touch(Touch::Profile);
                            notes.push(format!("+{amount} XP (level {} -> {})", g.level_before, g.level_after));
                        }
                        Err(e) => notes.push(format!("+{amount} XP not applied: {e}")),
                    },
                    None => notes.push(format!("+{amount} XP not applied: no curves")),
                }
                let share = (u64::from(amount) * u64::from(crate::rewards::placeholders::XP_SHARE_PER_MILLE) / 1000) as u32;
                for id in s.equipped() {
                    let Some(mut e) = s.elements.get(&id).cloned() else { continue };
                    if el::u16_at(&e, el::GRID) == 0xFFFF {
                        continue;
                    }
                    let xp = el::u32_at(&e, el::XP).saturating_add(share);
                    el::set_i32(&mut e, el::XP, xp as i32);
                    s.set_element(id, e);
                }
            }
            Some(p) if t.progressions.contains_key(&p) => {
                s.reputation_grants.push((t.progressions[&p].name.clone(), amount));
                notes.push(format!("+{amount} {}", t.progressions[&p].name));
            }
            Some(p) => notes.push(format!("progression {p}: no curve, skipped")),
            None => {
                let instanced = super::talents::item_def(reward).is_some_and(|d| d.instanced);
                // An amount of 0 on anything but an instanced item is a display entry: no empty stack.
                if amount == 0 && !instanced {
                    continue;
                }
                let r = if instanced {
                    s.give_instance(reward, template.to_vec()).map(|soid| format!("{reward} as {soid:#x}"))
                } else {
                    let cap = crate::content::item_hash(reward).map_or(u32::MAX, crate::rewards::currencies::cap);
                    s.give(reward, amount, cap).map(|n| format!("{n} of {reward}"))
                };
                room &= !r.as_ref().is_err_and(|e| e.ends_with(" is full"));
                notes.push(r.unwrap_or_else(|e| format!("{reward}: {e}")));
            }
        }
    }
    room
}

pub fn turn_in(s: &mut Snapshot, item: ItemSelector, curves: Option<&crate::progression::Curves>, template: &[u8]) -> Result<String, Refusal> {
    let t = crate::tables::tables();
    let content = s.content_of(item.instance).ok_or_else(|| Refusal::new(Status::NotFound, format!("instance {:#x} is not held", item.instance)))?;
    let b = t.bounties.get(&content).ok_or_else(|| Refusal::new(Status::Invalid, format!("{content} is not a bounty or quest step")))?;
    let mut notes = Vec::new();
    record_completion(s, content, b, &mut notes)?;
    s.remove_instance(item.instance).map_err(|e| Refusal::new(Status::NotFound, e))?;
    pay(s, &b.rewards, curves, template, &mut notes);
    if let Some(next) = b.next {
        match s.give_instance(next, template.to_vec()) {
            Ok(soid) => notes.push(format!("next step {next} as {soid:#x}")),
            Err(e) => notes.push(format!("next step {next}: {e}")),
        }
    }
    live_order(&mut s.log);
    Ok(format!("bounty {content} turned in: {}", notes.join("; ")))
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::investment::snapshot::tests::{equip, snapshot, with_instance};

    fn bounty() -> (u16, u32) {
        let t = crate::tables::tables();
        let mut k: Vec<_> = t.bounties.iter().filter(|(c, b)| b.item_type == 4 && b.next.is_none() && crate::content::bucket_of(**c).is_some()
            && b.rewards.iter().any(|r| reward_progression(t, r.0) == Some(EXPERIENCE))).collect();
        k.sort_by_key(|(c, _)| **c);
        let (c, b) = k[0];
        (*c, b.rewards.iter().find(|r| reward_progression(t, r.0) == Some(EXPERIENCE)).unwrap().1)
    }

    #[test]
    fn a_turn_in_deletes_the_bounty_and_shares_its_xp_in_the_live_order() {
        // `snapshot`'s grid test sets D1_ENGRAM_SOURCES, which gives the grid-less item here a grid.
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let (content, xp) = bounty();
        let mut s = snapshot();
        with_instance(&mut s, content, 0x501, vec![0; el::BYTES]);
        let mut gridded = vec![0; el::BYTES];
        el::set_i32(&mut gridded, el::GRID, 7);
        with_instance(&mut s, 3598, 0x401, gridded);
        let mut plain = vec![0; el::BYTES];
        plain[el::GRID..el::GRID + 2].copy_from_slice(&0xFFFFu16.to_le_bytes());
        with_instance(&mut s, 3598, 0x402, plain);
        equip(&mut s, 6, 0x401);
        equip(&mut s, 7, 0x402);
        let what = turn_in(&mut s, ItemSelector { instanced: true, instance: 0x501, index: content as i16 }, None, &[0; el::BYTES]).unwrap();
        assert!(what.contains("client's completion check"), "{what}");
        assert_eq!(s.locate(0x501), None);
        assert_eq!(el::u32_at(&s.elements[&0x401], el::XP), xp, "the gridded item gains the share");
        assert_eq!(el::u32_at(&s.elements[&0x402], el::XP), 0, "an item with no grid does not");
        assert_eq!(s.log.first(), Some(&Touch::Deleted(0x501)));
        assert_eq!(s.log[1], Touch::Item(0x401));
        assert_eq!(s.log.last(), Some(&Touch::Profile));
    }

    #[test]
    fn an_objective_is_set_in_its_four_bytes_only() {
        // Quick Drops: one objective, 30.
        let was = vec![0xAB; el::BYTES];
        let mut e = was.clone();
        for (slot, value) in [(0, 31), (1, 0), (8, 0)] {
            assert!(set_objective(7616, &mut e, slot, value).is_err(), "{slot} {value}");
        }
        assert!(set_objective(7616, &mut [0; 4], 0, 1).is_err(), "not an element");
        assert_eq!(e, was);
        set_objective(7616, &mut e, 0, 7).unwrap();
        let mut want = was;
        want[0x98..0x9C].copy_from_slice(&7i32.to_le_bytes());
        assert_eq!(e, want);
    }

    #[test]
    fn a_crucible_result_counts_for_the_bounties_that_ask_for_it() {
        let items = |s: &str| crucible_counts(s).into_iter().map(|(c, _)| c).collect::<Vec<_>>();
        assert_eq!(items("crucible:won:place=1"), vec![7473, 7571, 7592, 7799]);
        assert_eq!(items("crucible:lost:place=2:trials=2-3"), vec![7493]);
        assert_eq!(items("crucible:won:place=1:trials=5-2"), vec![7473, 7493, 7571, 7592, 7799]);
        for none in ["crucible:lost:mercy:place=6", "strike:won", ""] {
            assert!(items(none).is_empty(), "{none}");
        }
        // Making an Impact: 7 wins, then no more.
        let mut e = vec![0; el::BYTES];
        for _ in 0..7 {
            assert!(count_objective(7571, &mut e, 0).unwrap());
        }
        assert!(!count_objective(7571, &mut e, 0).unwrap());
        assert_eq!(el::u32_at(&e, el::OBJECTIVES), 7);
    }

    #[test]
    fn an_incomplete_record_or_gear_is_refused() {
        let (content, _) = bounty();
        let mut s = snapshot();
        with_instance(&mut s, content, 0x501, vec![0; el::BYTES]);
        s.bounties.insert(crate::content::item_hash(content).unwrap(), (vec![0], false));
        let before = s.clone();
        let sel = ItemSelector { instanced: true, instance: 0x501, index: content as i16 };
        assert_eq!(turn_in(&mut s, sel, None, &[]).unwrap_err().status, Status::NotAvailable);
        assert_eq!(s, before);
        s.bounties.insert(crate::content::item_hash(content).unwrap(), (vec![], true));
        turn_in(&mut s, sel, None, &[]).unwrap();
        assert_eq!(s.bounties_done, vec![crate::content::item_hash(content).unwrap()]);
        assert!(!is_bounty(3598));
    }
}
