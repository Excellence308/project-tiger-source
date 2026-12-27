// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Story mission items: the token a mission gives once per character, which a Tower sale takes (The Last Array's Ancient
//! Recording buys a heavy weapon at the Gunsmith). The missions and their evidence are in
//! `fixtures/56578/progression/mission-items.tsv`; `vendor::hand_out_mission_items` gives what is due.

use serde_json::Value;

use crate::store::{self, CharacterId, PlayerStore};
use crate::vendors::Refusal;

const TABLE: &str = include_str!("../../../../../fixtures/56578/progression/mission-items.tsv");

/// The character attribute that keeps the tokens already given: `[hash, ..]`. Absent in older records: none yet.
pub const ATTR_GIVEN: &str = "rewards.mission_items";

/// The table's rows in story order: `(activity indices, token hash)`.
pub fn table() -> Vec<(Vec<u16>, u32)> {
    TABLE
        .lines()
        .filter(|l| !l.is_empty() && !l.starts_with('#'))
        .map(|l| {
            let mut f = l.split('\t');
            let mut next = || f.next().expect("mission-items.tsv: a column is missing");
            let activities = next().split(',').map(|a| a.parse().expect("mission-items.tsv: an activity index")).collect();
            (activities, next().parse().expect("mission-items.tsv: a token hash"))
        })
        .collect()
}

/// The tokens `attribute` ([`ATTR_GIVEN`]) keeps.
pub fn given(attribute: Option<&Value>) -> Vec<u32> {
    attribute.and_then(Value::as_array).into_iter().flatten().filter_map(Value::as_u64).map(|h| h as u32).collect()
}

/// The tokens of the completed missions that were never given.
pub fn due(completed: impl Fn(u16) -> bool, given: &[u32]) -> Vec<u32> {
    table().into_iter().filter(|(a, token)| !given.contains(token) && a.iter().any(|a| completed(*a))).map(|(_, token)| token).collect()
}

/// The quest mission (Bound by Fire, A Ranger Found, Bottle the Arc) and the subclass it gives. Each subclass has two
/// definitions; inferred: these are the quest's rewards, because only they name sources (The Taken King, Quest) in
/// Bungie's manifest, and their twins (hash +1, or -1 for Nightstalker) name none.
const THIRD_SUBCLASS: [(u16, u32); 3] = [(248, 21_395_672), (247, 4_143_670_657), (249, 1_256_644_900)];

/// The third subclasses of the completed missions that were never given, whatever the Guardian's class.
pub fn subclasses_due(completed: impl Fn(u16) -> bool, given: &[u32]) -> Vec<u32> {
    THIRD_SUBCLASS.into_iter().filter(|(a, s)| completed(*a) && !given.contains(s)).map(|(_, s)| s).collect()
}

/// Put one `token` into `chr`'s mission items, as `give` does: `Ok(false)` when one is held already, a refusal when
/// there is no room (it stays due).
pub fn hand_out<S: PlayerStore + Clone>(s: &mut S, t: &crate::tables::Tables, chr: CharacterId, token: u32) -> Result<bool, Refusal> {
    let held = crate::content::item_index(token).is_some_and(|content| {
        t.items.get(&content).is_some_and(|row| store::count(s, store::owner_of(row.bucket, chr), row.bucket, content) > 0)
    });
    if held {
        return Ok(false);
    }
    crate::vendors::purchase::give(s, t, chr, token, 1).map(|_| true)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::store::tests::{memory, CHR};
    use crate::store::{count, owner_of};
    use crate::vendors::purchase::{buy, BuyOptions};
    use crate::vendors::testing::{market, WEDNESDAY};
    use crate::vendors::Clock;

    #[test]
    fn a_token_is_due_once_and_either_difficulty_earns_it() {
        let recording = 1_455_055_453;
        assert_eq!(due(|a| a == 172, &[]), [recording]);
        assert_eq!(due(|a| a == 173, &[]), [recording]);
        assert!(due(|a| a == 172 || a == 173, &[recording]).is_empty());
        assert!(due(|_| false, &[]).is_empty());
        assert_eq!(given(Some(&serde_json::json!([recording]))), [recording]);
        assert!(given(None).is_empty());
    }

    #[test]
    fn a_third_subclass_is_due_once_after_its_own_mission() {
        let t = crate::tables::tables();
        assert!(subclasses_due(|_| false, &[]).is_empty());
        for (class, (mission, hash)) in THIRD_SUBCLASS.into_iter().enumerate() {
            assert_eq!(subclasses_due(|a| a == mission, &[]), [hash]);
            assert!(subclasses_due(|a| a == mission, &[hash]).is_empty());
            let content = crate::content::item_index(hash).unwrap();
            assert_eq!(crate::player_store::subclass_class(content), Some(class as u8));
            assert_eq!(t.items[&content].bucket, 0x06);
        }
    }

    #[test]
    fn a_full_bucket_keeps_the_token_due_and_a_held_one_is_not_doubled() {
        let t = crate::tables::tables();
        let mut s = memory();
        let all: Vec<u32> = table().into_iter().map(|r| r.1).collect();
        let gave: Vec<bool> = all.iter().map(|&h| hand_out(&mut s, t, CHR, h).is_ok()).collect();
        assert_eq!(gave.iter().filter(|g| **g).count(), 10, "the mission bucket's ten slots");
        assert_eq!(hand_out(&mut s, t, CHR, all[0]).unwrap(), false);
    }

    /// Every token a sale takes (the three that are traded for included): a level 20 Guardian of each class holding one
    /// is offered every sale meant for the class, pays exactly that token and gets the item.
    #[test]
    fn every_mission_item_sale_delivers_to_every_class() {
        let (t, m) = (crate::tables::tables(), market());
        let mission = |content: u16| t.items.get(&content).is_some_and(|r| r.bucket == 0x0f);
        let mut tokens: Vec<u16> = table().into_iter().map(|r| crate::content::item_index(r.1).unwrap()).collect();
        let traded: Vec<u16> = m.sales.values().filter(|s| mission(s.item) && s.costs.iter().any(|c| tokens.contains(&c.0))).map(|s| s.item).collect();
        for item in traded {
            if !tokens.contains(&item) {
                tokens.push(item);
            }
        }
        assert_eq!(tokens.len(), 18);
        let mut failed = std::collections::BTreeSet::new();
        for class in 0..3u8 {
            for &token in &tokens {
                let hash = crate::content::item_hash(token).unwrap();
                let mut sales: Vec<_> = m.sales.iter().filter(|(_, s)| s.costs.iter().any(|c| c.0 == token && c.1 > 0)).collect();
                sales.sort_by_key(|(k, _)| **k);
                sales.retain(|(_, s)| t.items.get(&s.item).is_none_or(|r| r.class == class || r.class == 3));
                assert!(!sales.is_empty(), "class {class}: nothing sells for {hash}");
                for (&(vendor, sale), sold) in sales {
                    let mut s = memory();
                    s.characters[0].class = class;
                    s.characters[0].level = 20;
                    hand_out(&mut s, t, CHR, hash).unwrap();
                    let held = |s: &crate::store::MemoryStore, content: u16, bucket: u8| count(s, owner_of(bucket, CHR), bucket, content);
                    let before = held(&s, sold.item, sold.bucket);
                    let clock = Clock { unix: WEDNESDAY, stamp: 1 };
                    // No stock check, as served (`D1_SOCIAL_STOCK` off): the rotation is our stand-in, not the client's screen.
                    match buy(&mut s, &m, CHR, vendor, sale, clock, BuyOptions { check_stock: false, refund_window: None }) {
                        Ok(p) => {
                            assert_eq!(held(&s, token, 0x0f), 0, "{vendor}.{sale} takes one token");
                            let delivered = held(&s, p.item.content, p.bucket) > 0;
                            let chosen = p.item.content == sold.item && held(&s, sold.item, sold.bucket) > before;
                            if !(chosen || (t.sealed_engrams.contains_key(&sold.item) && delivered)) {
                                failed.insert(format!("{vendor}.{sale} item {} class {class}: {}", sold.item, p.what));
                            }
                        }
                        Err(e) => {
                            failed.insert(format!("{vendor}.{sale} item {} class {class}: {}", sold.item, e.why));
                        }
                    }
                }
            }
        }
        assert!(failed.is_empty(), "{} sales do not deliver: {failed:#?}", failed.len());
    }

    /// The heavy weapon the Ancient Recording buys opens the heavy slot, as a dropped one does.
    #[test]
    fn the_first_heavy_weapon_from_the_gunsmith_opens_the_slot() {
        let (t, m) = (crate::tables::tables(), market());
        let token = crate::content::item_index(1_455_055_453).unwrap();
        let (&(vendor, sale), _) = m.sales.iter().filter(|(_, s)| s.costs.iter().any(|c| c.0 == token)).min_by_key(|(k, _)| **k).unwrap();
        let mut s = memory();
        s.characters[0].level = 20;
        hand_out(&mut s, t, CHR, 1_455_055_453).unwrap();
        assert_eq!(s.completion(CHR, 614), 0);
        buy(&mut s, &m, CHR, vendor, sale, Clock { unix: WEDNESDAY, stamp: 1 }, BuyOptions { check_stock: true, refund_window: None }).unwrap();
        assert_eq!(s.completion(CHR, 614), 2);
    }
}
