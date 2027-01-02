// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! 402 `inventory_perform_item_action` on a bounty: the turn-in.
//!
//! The live Tower capture (#328, 1113-1117 s) turned in three bounties this way: a 402
//! `{I {flag 1, instance, content}, action 1}` on the bounty, then one family-4 push carrying **the
//! bounty deleted, one 15-byte item update for each of the 10 equipped items** (their XP share) and
//! the profile, then the reply, whose value is **0** (402's replies carry 0, unlike the others).
//!
//! **That number is no action** (56578): the client's item request (`0xA29D30`, its actions 3 and 4) sends the quantity its
//! profile slot holds (`0xA82CFA`: entry `+0x10`), which is what the server wrote there. "Abandon" and the turn-in are one
//! request, so the item's own objectives tell them apart ([`progress`]): all full is a turn-in, one short is dropped.
//!
//! Served here (behind `D1_SOCIAL=1`, the player store on):
//! - the item must be a held bounty or quest step (`tables::bounties`, stream I's manifest table);
//! - completion: when the player store keeps a record of it (`PlayerStore::bounties`), its
//!   objectives must be complete; ⚠ when it keeps none (progress was never reported to it), the
//!   client's own check stands, and the turn-in says so;
//! - rewards: "Experience" into the character's level (the profile, `progression::add_xp`) and, at
//!   `grid.xp_share`, into each equipped item that has a talent grid (element `+0x38`); the
//!   "… Reputation" pseudo-items into the store's reputation; real items into their buckets;
//! - the gear the client only names ("Legendary Weapon") from `bounty-gear.tsv`;
//! - a quest step gives the questline's next step.

use d1_bap::investment_ops::ItemSelector;

use super::snapshot::{element as el, Snapshot, Touch};
use super::{Refusal, Status};
use crate::bounties::{reward_progression, EXPERIENCE};
use crate::tables::BountyRow;

/// The number of the original's turn-ins (#328): the quantity of a held instance, 1 there.
pub const TURN_IN: i32 = 1;

pub fn is_bounty(content: u16) -> bool {
    crate::tables::tables().bounties.contains_key(&content)
}

/// Whether every objective of a bounty's or quest step's `element` is full, as the client shows it. `None`: nobody can tell,
/// as the element is unread, the step has no objectives, or nothing here counts one that is short.
pub fn progress(content: u16, element: &[u8]) -> Option<bool> {
    let b = crate::tables::tables().bounties.get(&content)?;
    if element.len() != el::BYTES || !(1..=el::OBJECTIVE_COUNT).contains(&b.objectives.len()) {
        return None;
    }
    let mut short = b.objectives.iter().enumerate().filter(|(i, o)| el::u32_at(element, el::OBJECTIVES + 4 * i) < o.1).peekable();
    if short.peek().is_none() {
        return Some(true);
    }
    short.all(|(i, o)| super::counts::counted_here(o.0) || super::starter_quest::ends_here(content, i)).then_some(false)
}

/// Drop an unfinished bounty or quest step: it goes, nothing is paid. A quest is given again at the step it was dropped at.
pub fn abandon(s: &mut Snapshot, item: ItemSelector) -> Result<String, Refusal> {
    let content = s.content_of(item.instance).ok_or_else(|| Refusal::new(Status::NotFound, format!("instance {:#x} is not held", item.instance)))?;
    s.remove_instance(item.instance).map_err(|e| Refusal::new(Status::NotFound, e))?;
    super::starter_quest::dropped(s, content);
    live_order(&mut s.log);
    Ok(format!("{content} abandoned unfinished: nothing paid"))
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

/// The objectives of a bounty, a quest step or a Field Test weapon: `(objective, completion value)`.
pub(super) fn objectives(content: u16) -> Option<&'static Vec<(u32, u32)>> {
    let t = crate::tables::tables();
    t.bounties.get(&content).map(|b| &b.objectives).or_else(|| t.field_tests.get(&content))
        .or_else(|| (content == super::elders::SIGIL).then(super::elders::objectives))
}

/// The `objective` control command (#1228): objective `slot` of a bounty's or quest step's element set
/// to `value` (absolute, at most its completion value). A refusal changes nothing.
pub fn set_objective(content: u16, element: &mut [u8], slot: usize, value: u32) -> Result<(), String> {
    let def = objectives(content).ok_or_else(|| format!("{content} is not a bounty, a quest step or a Field Test weapon"))?;
    let &(_, need) = def.get(slot).filter(|_| slot < el::OBJECTIVE_COUNT)
        .ok_or_else(|| format!("{content} has no objective {slot} ({} objectives)", def.len()))?;
    if value > need {
        return Err(format!("{value} is above objective {slot}'s completion value {need}"));
    }
    if element.len() != el::BYTES {
        return Err(format!("the element is {} bytes, not {}", element.len(), el::BYTES));
    }
    el::set_i32(element, el::OBJECTIVES + 4 * slot, value as i32);
    Ok(())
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

/// `amount` experience with Radiant Light's share.
fn lit(s: &Snapshot, amount: u32) -> u32 {
    super::radiant_light::raised(amount, super::radiant_light::per_cent(|k| s.attribute(k)))
}

/// `amount` experience for the character.
fn character_xp(s: &mut Snapshot, amount: u32, curves: Option<&crate::progression::Curves>) -> Result<String, String> {
    let amount = lit(s, amount);
    let g = crate::progression::add_xp(&mut s.profile, curves.ok_or("no curves")?, amount).map_err(|e| e.to_string())?;
    s.touch(Touch::Profile);
    Ok(format!("+{amount} XP (level {} -> {})", g.level_before, g.level_after))
}

/// Per mille of a turned-in bounty's experience each equipped weapon and piece of armour gains; the subclass gains all of it.
/// Measured in the original by Project Golden Age (2,500 gave 500).
const BOUNTY_GEAR_PER_MILLE: u32 = 200;

/// `amount` experience for the equipped subclass, `per_mille` of it for each other equipped item.
fn gear_xp(s: &mut Snapshot, amount: u32, per_mille: u32) {
    let amount = lit(s, amount);
    for id in s.equipped() {
        let Some(mut e) = s.elements.get(&id).cloned() else { continue };
        if el::u16_at(&e, el::GRID) == 0xFFFF {
            continue;
        }
        let subclass = crate::player_store::SUBCLASS_GRIDS.iter().any(|g| g.contains(&el::u16_at(&e, el::GRID)));
        let share = if subclass { amount } else { (u64::from(amount) * u64::from(per_mille) / 1000) as u32 };
        let xp = el::u32_at(&e, el::XP).saturating_add(super::husk::element_gain(&e, share, &[]));
        el::set_i32(&mut e, el::XP, xp as i32);
        s.set_element(id, e);
    }
}

/// What an ended quest step pays: experience to the character and the subclass, none to the other gear, and reputation.
pub(super) fn pay_step(s: &mut Snapshot, amount: u32, reputation: &[(u32, u32)], curves: Option<&crate::progression::Curves>) -> String {
    let mut done = String::new();
    for (p, n) in reputation {
        if let Some(p) = crate::tables::tables().progressions.get(p) {
            s.reputation_grants.push((p.name.clone(), *n));
            done += &format!("; +{n} {}", p.name);
        }
    }
    if amount == 0 {
        return done;
    }
    done += &character_xp(s, amount, curves).map_or_else(|e| format!("; +{amount} XP not applied: {e}"), |d| format!("; {d}"));
    for id in s.equipped() {
        let Some(mut e) = s.elements.get(&id).cloned() else { continue };
        if crate::player_store::SUBCLASS_GRIDS.iter().any(|g| g.contains(&el::u16_at(&e, el::GRID))) {
            let xp = el::u32_at(&e, el::XP).saturating_add(lit(s, amount));
            el::set_i32(&mut e, el::XP, xp as i32);
            s.set_element(id, e);
        }
    }
    done
}

/// A Mote of Light's experience, for the character and the equipped gear. Refused (nothing changes) without curves.
pub(super) fn mote_xp(s: &mut Snapshot, curves: Option<&crate::progression::Curves>) -> Result<String, Refusal> {
    let done = character_xp(s, super::MOTE_XP, curves).map_err(|e| Refusal::new(Status::NotAvailable, format!("no experience for it: {e}")))?;
    gear_xp(s, super::MOTE_XP, 1000);
    Ok(done)
}

/// A turned-in item's rewards, into `s`, an item as `element` makes it; what could not be given is noted. False: a reward's bucket is full.
pub(super) fn pay(s: &mut Snapshot, rewards: &[(u16, u32)], curves: Option<&crate::progression::Curves>, element: &dyn Fn(u16) -> Vec<u8>, notes: &mut Vec<String>) -> bool {
    let t = crate::tables::tables();
    let mut room = true;
    for &(reward, amount) in rewards {
        // "Legendary Marks" and other display items stand for the currency of that name.
        let real = crate::content::item_hash(reward).and_then(|h| crate::rewards::tables::tables().reward_display.get(&h));
        let reward = real.and_then(|h| crate::content::item_index(*h)).unwrap_or(reward);
        match reward_progression(t, reward) {
            Some(EXPERIENCE) => {
                match character_xp(s, amount, curves) {
                    Ok(done) => notes.push(done),
                    Err(e) => notes.push(format!("+{amount} XP not applied: {e}")),
                }
                gear_xp(s, amount, BOUNTY_GEAR_PER_MILLE);
            }
            Some(p) if t.progressions.contains_key(&p) => {
                s.reputation_grants.push((t.progressions[&p].name.clone(), amount));
                notes.push(format!("+{amount} {}", t.progressions[&p].name));
            }
            Some(p) => notes.push(format!("progression {p}: no curve, skipped")),
            None => {
                let instanced = super::talents::item_def(reward).is_some_and(|d| d.instanced);
                // An amount of 0 on anything but an instanced item is a display entry: no empty stack. A Trials tier is a package:
                // `bounty-gear.tsv` has what is in it, and nothing opens the item itself.
                if (amount == 0 && !instanced) || TIERS.contains(&reward) {
                    continue;
                }
                if reward == LEGENDARY_ENGRAM {
                    room &= give_engrams(s, amount, element(reward), notes);
                    continue;
                }
                // "Unknown Rewards", "Legendary Weapon": words for the screen. Their one hidden slot was full from the second one on, and
                // the quest stuck (the ten steps of Outbreak Prime's; "Return to Shiro-4", a tester's report, 2 January 2027).
                if matches!(crate::content::bucket_of(reward), Some(crate::store::HIDDEN | crate::store::TEMPORARY)) {
                    notes.push(format!("{reward}: only shown"));
                    continue;
                }
                let r = if let Some(old) = first_ship(s, reward) {
                    super::husk::become_next(s, old, crate::rewards::ARCADIA_SERVICED).map(|()| format!("the first ship {old:#x} is repaired"))
                } else if instanced {
                    s.give_reward(reward, element(reward)).map(|soid| format!("{reward} as {soid:#x}"))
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

/// The quest reward "Legendary Engram" that the client shows.
const LEGENDARY_ENGRAM: u16 = 4380;

/// `amount` Legendary engrams as an enemy drops them, each for another slot. False: no room for all.
fn give_engrams(s: &mut Snapshot, amount: u32, element: Vec<u8>, notes: &mut Vec<String>) -> bool {
    use crate::rewards::engrams::{engram_for, SLOTS};
    let first = s.minted.first().map_or(0, |m| *m as usize % SLOTS.len());
    let mut left = amount;
    for slot in SLOTS.iter().cycle().skip(first).take(SLOTS.len()) {
        if left == 0 {
            break;
        }
        let Some(engram) = engram_for(d1_loadout::model::Tier::Legendary, slot.bucket_hash()).and_then(crate::content::item_index) else { continue };
        if let Ok(soid) = s.give_instance(engram, element.clone()) {
            notes.push(format!("engram {engram} as {soid:#x}"));
            left -= 1;
        }
    }
    if left > 0 {
        notes.push(format!("no room for {left} engrams"));
    }
    left == 0
}

/// The Guardian's damaged ship, when `reward` is the same one repaired: it is that ship, not a second one.
fn first_ship(s: &Snapshot, reward: u16) -> Option<u64> {
    let index = crate::content::item_index;
    (index(crate::rewards::ARCADIA_SERVICED) == Some(reward)).then(|| s.instances_of(index(crate::rewards::ARCADIA_CLASS_JUMPSHIP)?).first().copied()).flatten()
}

/// The Trials' Bronze, Silver and Gold Tier.
const TIERS: [u16; 3] = [4806, 4807, 4808];

/// The gear of a bounty or quest step whose reward the client only names ("Legendary Weapon", "Unknown Rewards"), from
/// `bounty-gear.tsv`. Without room for it nothing is turned in, so it can be tried again.
pub(super) fn pay_gear(s: &mut Snapshot, content: u16, instance: u64, template: &[u8], notes: &mut Vec<String>) -> Result<(), Refusal> {
    let Some(options) = crate::tables::tables().bounty_gear.get(&content) else { return Ok(()) };
    let mut rng = crate::rewards::Rng::new(s.character ^ instance.rotate_left(32));
    for of_pick in options.chunk_by(|a, b| a.pick == b.pick) {
        if !rng.chance(of_pick[0].chance * 10) {
            continue;
        }
        let mut at = rng.range(1, of_pick.iter().map(|o| o.weight).sum());
        let Some(o) = of_pick.iter().find(|o| { let hit = at <= o.weight; at = at.saturating_sub(o.weight); hit }) else { continue };
        let mut items = if o.items.is_empty() { exotics() } else { o.items.clone() };
        items.retain(|i| crate::tables::tables().items.get(i).is_some_and(|d| d.class == 3 || u32::from(d.class) == s.class_type));
        items.retain(|i| super::starter_quest::of_use(s, *i));
        let Some(&item) = rng.pick(&items) else { continue };
        if crate::tables::tables().items.get(&item).is_some_and(|d| d.instanced()) {
            let soid = s.give_reward(item, template.to_vec()).map_err(|e| Refusal::new(Status::NoRoom, e))?;
            notes.push(format!("gear {item} as {soid:#x}"));
        } else {
            let cap = crate::content::item_hash(item).map_or(u32::MAX, crate::rewards::currencies::cap);
            let n = s.give(item, rng.range(o.min, o.max), cap).map_err(|e| Refusal::new(Status::NoRoom, e))?;
            notes.push(format!("{n} of {item}"));
        }
    }
    Ok(())
}

/// The items of the Exotic engrams.
fn exotics() -> Vec<u16> {
    crate::rewards::tables::tables().engram_pools.iter().filter(|p| p.tier == d1_loadout::model::Tier::Exotic && !p.legacy)
        .flat_map(|p| &p.items).filter_map(|h| crate::content::item_index(*h)).collect()
}

pub fn turn_in(s: &mut Snapshot, item: ItemSelector, curves: Option<&crate::progression::Curves>, template: &[u8]) -> Result<String, Refusal> {
    let t = crate::tables::tables();
    let content = s.content_of(item.instance).ok_or_else(|| Refusal::new(Status::NotFound, format!("instance {:#x} is not held", item.instance)))?;
    let b = t.bounties.get(&content).ok_or_else(|| Refusal::new(Status::Invalid, format!("{content} is not a bounty or quest step")))?;
    let mut notes = Vec::new();
    record_completion(s, content, b, &mut notes)?;
    s.remove_instance(item.instance).map_err(|e| Refusal::new(Status::NotFound, e))?;
    pay(s, &b.rewards, curves, &|_| template.to_vec(), &mut notes);
    pay_gear(s, content, item.instance, template, &mut notes)?;
    if let Some(next) = b.next {
        match s.give_instance(next, template.to_vec()) {
            Ok(soid) => notes.push(format!("next step {next} as {soid:#x}")),
            Err(e) => notes.push(format!("next step {next}: {e}")),
        }
    }
    notes.extend(super::runes::next_bounty(s, content, template));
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
    fn the_repaired_ship_is_the_first_one_not_a_second() {
        let [damaged, repaired] = [crate::rewards::ARCADIA_CLASS_JUMPSHIP, crate::rewards::ARCADIA_SERVICED].map(|h| crate::content::item_index(h).unwrap());
        let paid = |s: &mut Snapshot| pay(s, &[(repaired, 1)], None, &|_| vec![0; el::BYTES], &mut Vec::new());
        let mut s = snapshot();
        with_instance(&mut s, damaged, 0x501, vec![0; el::BYTES]);
        assert!(paid(&mut s));
        assert_eq!((s.instances_of(damaged), s.instances_of(repaired)), (vec![], vec![0x501]));
        // Who scrapped it gets one.
        let mut s = snapshot();
        s.minted = vec![0x900];
        assert!(paid(&mut s));
        assert_eq!(s.instances_of(repaired), [0x900]);
    }

    #[test]
    fn standings_and_marks_named_otherwise_are_paid_too() {
        // Queen's Ambassador, one of Variks's, one of the Iron Banner's, and one that pays 25 "Legendary Marks".
        for (content, standing, marks) in [(7768, Some(("r1_s3_factions_queen", 125)), 0), (7695, Some(("r1_s3_factions_fallen", 250)), 0),
            (7716, Some(("faction_event_iron_banner", 750)), 25), (7563, None, 25)] {
            let (mut s, mut notes) = (snapshot(), Vec::new());
            pay(&mut s, &crate::tables::tables().bounties[&content].rewards, None, &|_| vec![0; el::BYTES], &mut notes);
            assert_eq!(s.reputation_grants, standing.map(|(p, n)| (p.to_string(), n)).into_iter().collect::<Vec<_>>(), "{content}: {notes:?}");
            assert_eq!(s.quantity(crate::content::item_index(crate::rewards::currencies::LEGENDARY_MARKS).unwrap()), marks, "{content}: {notes:?}");
        }
    }

    #[test]
    fn a_weekly_bounty_pays_its_gear_and_waits_for_room() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        for (content, options) in &crate::tables::tables().bounty_gear {
            for item in options.iter().flat_map(|o| &o.items).copied().chain(exotics()) {
                assert!(crate::content::bucket_of(item).is_some(), "{content}: {item} has no bucket");
            }
        }
        // Point and Shoot: an auto rifle, every time.
        let content = 7812;
        let rifles = &crate::tables::tables().bounty_gear[&content][0].items;
        let turn = |s: &mut Snapshot| turn_in(s, ItemSelector { instanced: true, instance: 0x501, index: content as i16 }, None, &[0; el::BYTES]);
        let mut s = snapshot();
        with_instance(&mut s, content, 0x501, vec![0; el::BYTES]);
        let mut full = s.clone();
        let what = turn(&mut s).unwrap();
        assert!(rifles.iter().any(|r| what.contains(&format!("gear {r} as "))), "{what}");
        full.minted.clear();
        assert_eq!(turn(&mut full).unwrap_err().status, Status::NoRoom);
        // A Hunt for Glory: weapons, Exotics and coins all come up.
        let mut kinds = std::collections::BTreeSet::new();
        for instance in 1..200u64 {
            let (mut s, mut notes) = (snapshot(), Vec::new());
            s.minted = vec![0x900, 0x901, 0x902];
            pay_gear(&mut s, 7720, instance, &[0; el::BYTES], &mut notes).unwrap();
            let first = notes[0].split(' ').nth(1).unwrap().to_string();
            kinds.insert(if first == "of" { 2 } else if exotics().contains(&first.parse().unwrap()) { 1 } else { 0 });
        }
        assert_eq!(kinds.len(), 3, "{kinds:?}");
    }

    /// The two Trials bounties claimed in 56578, and a quest step: finished, an objective short, and not to be told.
    #[test]
    fn only_full_objectives_are_finished() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let knobs = ["D1_BOUNTY_COUNTS", super::super::starter_quest::VALUES_KNOB].map(|k| (k, std::env::var_os(k)));
        knobs.iter().for_each(|k| std::env::set_var(k.0, "1"));
        for content in [7569, 7795, 8585, 8586] {
            let needs: Vec<u32> = crate::tables::tables().bounties[&content].objectives.iter().map(|o| o.1).collect();
            let mut e = vec![0; el::BYTES];
            for (i, need) in needs.iter().enumerate() {
                assert_eq!(progress(content, &e), Some(false), "{content}: objective {i} is open");
                set_objective(content, &mut e, i, *need).unwrap();
            }
            assert_eq!(progress(content, &e), Some(true), "{content}");
            assert_eq!(progress(content, &[]), None, "{content}: no element");
        }
        // Nothing here counts what 7843 asks for.
        assert_eq!(progress(7843, &vec![0; el::BYTES]), None);
        for (k, v) in knobs {
            v.map_or_else(|| std::env::remove_var(k), |v| std::env::set_var(k, v));
        }
    }

    /// Every Trials bounty that names gear or a tier pays from its pool: Year 3 for the gear, Year 2 in the tiers, for the class.
    #[test]
    fn a_trials_bounty_pays_its_gear_or_its_tier() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        for (content, tier) in [(7559, 4806), (7560, 4806), (7561, 4806), (7562, 4806), (7568, 4807), (7569, 4808), (7794, 0), (7795, 0)] {
            let mut gear = std::collections::BTreeSet::new();
            for instance in 0x501..0x541u64 {
                let mut s = snapshot();
                s.minted = vec![0x900, 0x901, 0x902];
                with_instance(&mut s, content, instance, vec![0; el::BYTES]);
                let what = turn_in(&mut s, ItemSelector { instanced: true, instance, index: content as i16 }, None, &[0; el::BYTES]).unwrap();
                assert!(tier == 0 || (s.quantity(3124) > 0 && s.quantity(889) > 0 && s.quantity(tier) == 0), "{content}: {what}");
                let got: Vec<u16> = what.split("gear ").skip(1).map(|g| g.split(' ').next().unwrap().parse().unwrap()).collect();
                assert!(got.len() <= 1 && (tier == 4806 || got.len() == 1), "{content}: {what}");
                for g in got {
                    let d = crate::investment::talents::item_def(g).unwrap();
                    assert!(d.class_type == 3 || d.class_type == s.class_type, "{content}: {g}");
                    gear.insert(g);
                }
            }
            let years = if tier == 0 { 5700..6400 } else { 5100..5600 };
            assert!(gear.len() > 2 && gear.iter().all(|g| years.contains(g)), "{content}: {gear:?}");
        }
    }

    #[test]
    fn shiros_bounties_give_one_jagged_purpose() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let shard = crate::content::item_index(246_897_088).unwrap();
        let mut s = snapshot();
        let given = (1..400u64).filter(|i| {
            let mut notes = Vec::new();
            pay_gear(&mut s, 7705 + (i % 11) as u16, *i, &[0; el::BYTES], &mut notes).unwrap();
            !notes.is_empty()
        }).count();
        assert_eq!((given, s.quantity(shard)), (1, 1), "never a second while one is held");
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
        assert_eq!(el::u32_at(&s.elements[&0x401], el::XP), xp / 5, "the gridded item gains the share");
        assert_eq!(el::u32_at(&s.elements[&0x402], el::XP), 0, "an item with no grid does not");
        assert_eq!(s.log.first(), Some(&Touch::Deleted(0x501)));
        assert_eq!(s.log[1], Touch::Item(0x401));
        assert_eq!(s.log.last(), Some(&Touch::Profile));
    }

    #[test]
    fn a_motes_experience_reaches_the_equipped_gear_and_needs_the_curves() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let mut s = snapshot();
        let mut gridded = vec![0; el::BYTES];
        el::set_i32(&mut gridded, el::GRID, 7);
        el::set_i32(&mut gridded, el::XP, 250);
        with_instance(&mut s, 3598, 0x401, gridded);
        equip(&mut s, 6, 0x401);
        let before = s.clone();
        assert!(mote_xp(&mut s, None).is_err());
        assert_eq!(s, before, "refused: nothing given");
        let what = mote_xp(&mut s, Some(&crate::progression::Curves::load())).unwrap();
        assert!(what.starts_with("+1000 XP"), "{what}");
        assert_ne!(s.profile, before.profile, "the character's progress");
        assert_eq!(el::u32_at(&s.elements[&0x401], el::XP), 1250);
        assert_eq!(s.log, vec![Touch::Profile, Touch::Item(0x401)]);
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
