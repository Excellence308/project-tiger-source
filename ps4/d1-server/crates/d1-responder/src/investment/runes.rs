// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! The runes of the Court of Oryx: one is taken when it is presented at a statue ([`spend`]), and a victory charges the next
//! ones ([`won`]).
//!
//! From the manifest: a Stolen and an Antiquated Rune come uncharged, "a rune that grows in power as you summon and banish
//! enemies" with the runes of the tier below, and each has one objective of 3 ([`CHARGED`]); the charged ones are items of
//! their own, in stacks. Which rune opens which statue is in the items as well (the flag each gives whoever holds it), so the
//! client offers the statue only to somebody who has one.
//!
//! A victory also brings the first of the week's three Dreadnaught bounties ([`BOUNTIES`]), and each one turned in the next.
//!
//! Known of the original: a Stolen Rune comes from the first tier and an Antiquated one from the second, "a chance". Ours:
//! how good the chance is, and that everybody who took part has their rune charged, not the summoner alone.

use super::snapshot::{element as el, Snapshot};
use super::store_io;

/// The uncharged rune, the charged one it becomes, how many victories it takes, and the tier they are won in.
pub const CHARGED: [(u32, u32, u32, u32); 2] = [(2_620_224_196, 342_707_700, 3, 1), (2_906_158_273, 342_707_703, 3, 2)];
/// Out of 1000 (ours): that somebody without an uncharged rune finds one, and for the summoner.
const FOUND: [u32; 2] = [500, 1000];

/// The Dreadnaught's sixteen bounties, by what they pay: 250, 500 and 750 reputation with Crota's Bane, the last the Challenges of
/// the Court. No vendor of the build has them. Known of the original (Destiny Wiki, "Bounty"): one sequence a week, the first for
/// taking part in the Court, each next one for the one before. Ours: that a sequence has one of each, and which.
const BOUNTIES: [std::ops::RangeInclusive<u16>; 3] = [8052..=8058, 8059..=8064, 8065..=8067];
/// The week the last sequence began in.
const SEQUENCE: &str = "investment.court_bounties";

/// One of the sequence's `step`, unless the character already has one of any step.
fn bounty(s: &mut Snapshot, step: usize, template: &[u8]) -> Option<String> {
    let of: Vec<u16> = BOUNTIES.get(step)?.clone().collect();
    if BOUNTIES.into_iter().flatten().any(|c| !s.instances_of(c).is_empty()) {
        return None;
    }
    let one = of[(s.minted.first()? % of.len() as u64) as usize];
    Some(super::starter_quest::new_step(s, one, template).map_or_else(|e| format!("no Dreadnaught bounty: {e}"), |_| format!("the Dreadnaught bounty {one}")))
}

/// The week's first bounty, for who took part in a victory. With no room for it, the next victory brings it.
fn first_bounty(s: &mut Snapshot, week: u64, template: &[u8]) -> Option<String> {
    if s.attribute(SEQUENCE).and_then(|w| w.as_u64()) == Some(week) {
        return None;
    }
    let note = bounty(s, 0, template)?;
    if BOUNTIES[0].clone().any(|c| !s.instances_of(c).is_empty()) {
        s.set_attribute(SEQUENCE, week.into());
    }
    Some(note)
}

/// The sequence's next bounty, when `content` of it was turned in.
pub(super) fn next_bounty(s: &mut Snapshot, content: u16, template: &[u8]) -> Option<String> {
    let step = BOUNTIES.iter().position(|b| b.contains(&content))?;
    bounty(s, step + 1, template)
}

fn content(hash: u32) -> Result<u16, String> {
    crate::content::item_index(hash).ok_or_else(|| format!("item {hash} is not in this build"))
}

/// One victory in `tier`, for what the snapshot's character carries. `found`: a rune is given to somebody who has none.
fn charge(s: &mut Snapshot, tier: u32, found: bool, template: &[u8]) -> Result<Option<String>, String> {
    let Some(&(empty, full, need, _)) = CHARGED.iter().find(|r| r.3 == tier) else { return Ok(None) };
    let (empty, full) = (content(empty)?, content(full)?);
    if let Some(&held) = s.instances_of(empty).first() {
        let mut e = s.elements.get(&held).cloned().ok_or("the rune's element was not read")?;
        let victories = el::u32_at(&e, el::OBJECTIVES) + 1;
        if victories < need {
            el::set_i32(&mut e, el::OBJECTIVES, victories as i32);
            s.set_element(held, e);
            return Ok(Some(format!("rune {empty}: {victories} of {need} victories")));
        }
        let cap = crate::tables::tables().items.get(&full).map_or(1, |i| i.max_stack);
        s.give(full, 1, cap)?;
        s.remove_instance(held)?;
        return Ok(Some(format!("rune {empty} is charged: 1 of {full}")));
    }
    if !found {
        return Ok(None);
    }
    super::starter_quest::new_step(s, empty, template)?;
    Ok(Some(format!("an uncharged rune, {empty}")))
}

/// Runs `edit` on what the current player holds, saves it and queues the push, as `starter_quest::on_counted` does. `held`: the
/// items it reads the elements of.
fn change(held: &[u32], edit: impl FnOnce(&mut Snapshot) -> Result<Option<String>, String>) -> anyhow::Result<Option<String>> {
    let _turn = crate::vendor::between_ops();
    let _one = super::starter_quest::LOCK.lock().map_err(|_| anyhow::anyhow!("lock poisoned"))?;
    let own = crate::player_store::view(|s| s.chr().profile_object.clone()).flatten();
    let profile = own.ok_or_else(|| anyhow::anyhow!("the store has no decoded profile"))?;
    let s = Snapshot { profile, ..Default::default() };
    let instances: Vec<u64> = held.iter().filter_map(|h| crate::content::item_index(*h)).flat_map(|c| s.instances_of(c)).collect();
    let before = store_io::load(&instances, 2)?; // a rune and a bounty
    let mut after = before.clone();
    let Some(note) = edit(&mut after).map_err(anyhow::Error::msg)? else { return Ok(None) };
    let committed = store_io::commit(&before, &after, &note)?;
    super::starter_quest::queue(crate::players::current(), committed);
    Ok(Some(note))
}

/// So many of a stack are gone from what the current player carries. Refused, with nothing changed, when they do not have
/// them.
pub fn spend(item: u32, n: u32) -> anyhow::Result<String> {
    let what = content(item).map_err(anyhow::Error::msg)?;
    let note = change(&[], |s| s.take(what, n).map(|()| Some(format!("spent {n} of {what} ({item})"))))?;
    Ok(note.unwrap_or_default())
}

/// The current player took part in a victory of the Court's `tier`.
pub fn won(tier: u32, summoner: bool, rng: &mut crate::rewards::Rng) -> anyhow::Result<Option<String>> {
    let found = rng.chance(FOUND[usize::from(summoner)]);
    let held: Vec<u32> = CHARGED.iter().filter(|r| r.3 == tier).map(|r| r.0).collect();
    let week = super::allegiance::week_of(crate::player_store::unix_now());
    change(&held, |s| {
        let template = store_io::template();
        let notes: Vec<String> = charge(s, tier, found, &template)?.into_iter().chain(first_bounty(s, week, &template)).collect();
        Ok((!notes.is_empty()).then(|| notes.join("; ")))
    })
}

#[cfg(test)]
mod tests {
    use super::super::snapshot::tests::snapshot;
    use super::*;

    const STOLEN: u32 = CHARGED[0].0;

    fn holds(s: &Snapshot, hash: u32) -> (usize, u32) {
        let c = content(hash).unwrap();
        (s.instances_of(c).len(), s.quantity(c))
    }

    #[test]
    fn the_runes_and_what_charges_them_are_the_builds_own() {
        for (empty, full, need, _) in CHARGED {
            let of = |h| crate::tables::tables().items.get(&content(h).unwrap()).unwrap();
            assert!(of(empty).flags & crate::tables::FLAG_INSTANCED != 0 && of(full).max_stack == 250);
            // Each asks for the rune it becomes: its objective's hash is that item's, and so many of it.
            assert_eq!(crate::tables::tables().bounties.get(&content(empty).unwrap()).map(|b| b.objectives.clone()).unwrap_or(vec![(full, need)]), [(full, need)]);
        }
    }

    #[test]
    fn a_week_has_one_sequence_of_three_bounties() {
        let bounties = &crate::tables::tables().bounties;
        for (step, pays) in [250, 500, 750].into_iter().enumerate() {
            assert!(BOUNTIES[step].clone().all(|c| bounties[&c].rewards.iter().any(|r| r.1 == pays)), "{step}");
        }
        let blank = vec![0u8; el::BYTES];
        let mut s = snapshot();
        s.minted = (0xD100_0000_0000_0901..0xD100_0000_0000_0909).collect();
        let held = |s: &Snapshot| BOUNTIES.into_iter().flatten().filter(|c| !s.instances_of(*c).is_empty()).collect::<Vec<u16>>();
        assert!(first_bounty(&mut s, 7, &blank).is_some());
        for step in BOUNTIES {
            let [one] = held(&s)[..] else { panic!("{:?}", held(&s)) };
            assert!(step.contains(&one));
            assert_eq!(first_bounty(&mut s, 8, &blank), None, "one at a time");
            let instance = s.instances_of(one)[0];
            let item = d1_bap::investment_ops::ItemSelector { instanced: true, instance, index: one as i16 };
            crate::investment::bounties::turn_in(&mut s, item, None, &blank).unwrap();
        }
        assert!(held(&s).is_empty());
        assert_eq!(first_bounty(&mut s, 7, &blank), None, "one sequence a week");
        assert!(first_bounty(&mut s, 8, &blank).is_some());
    }

    #[test]
    fn three_victories_of_the_tier_below_charge_a_rune() {
        let mut s = snapshot();
        s.minted = vec![0xD100_0000_0000_0901];
        let blank = vec![0u8; el::BYTES];
        assert_eq!(charge(&mut s, 1, false, &blank).unwrap(), None, "none held and none found");
        assert!(charge(&mut s, 1, true, &blank).unwrap().is_some());
        assert_eq!((holds(&s, STOLEN), holds(&s, CHARGED[0].1)), ((1, 0), (0, 0)));
        for want in [1, 2] {
            assert_eq!(charge(&mut s, 2, false, &blank).unwrap(), None, "the second tier charges the other rune");
            charge(&mut s, 1, true, &blank).unwrap();
            assert_eq!(el::u32_at(&s.elements[&0xD100_0000_0000_0901], el::OBJECTIVES), want);
        }
        charge(&mut s, 1, true, &blank).unwrap();
        assert_eq!((holds(&s, STOLEN), holds(&s, CHARGED[0].1)), ((0, 0), (0, 1)));
        assert_eq!(charge(&mut s, 3, true, &blank).unwrap(), None);
    }
}
