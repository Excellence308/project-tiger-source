// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! The Cryptarch: decoding an engram.
//!
//! In the client's sale table a decode is a 901 purchase like any other. Master Rahool's "Decode
//! Engram" categories (three Cryptarch rows: Tower, Reef, Felwinter Peak) hold one sale per engram
//! kind, priced in the engram itself; sale 52 of vendor 17 is item 4690 for one engram 4870 in
//! bucket 8 (Gauntlets). The sold item is a stand-in the server replaced with the decoded gear.
//!
//! Rules (each a fact of the game, or labelled):
//! - The engram is the price: it leaves its bucket (an engram sits in the slot it decodes into).
//! - The result goes to the sold item's bucket, for the character's class (manifest classType, or
//!   any-class items), at the sold item's tier (manifest tierType: an Exotic Engram gives an exotic).
//! - ⚠ STAND-IN: the outcome pool. The live servers chose from loot tables that no data holds; here
//!   the candidates are every equippable, instanced item of that bucket, tier and class in the
//!   client's item table, picked at random with a seed from the engram's instance and the character.
//! - ⚠ STAND-IN: the result's Light. Rise of Iron decoded near the Guardian's best Light for the
//!   slot; here it is the best Light held in that bucket (0 where the store does not know Light).
//! - No room in the bucket: NoInventorySpace (the engram stays).

use super::purchase::Purchase;
use super::{refuse, Market, Refusal, Status};
use crate::store::{self, CharacterId, Item, Owner, PlayerStore};
use crate::tables::{ItemAction, Tables};
use crate::vendor::Sale;

/// Engram items (manifest itemType 8).
const ITEM_TYPE_ENGRAM: u8 = 8;

/// The candidates an engram of `tier` for `bucket` decodes into, for `class`.
pub fn pool(t: &Tables, bucket: u8, tier: u8, class: u8) -> Vec<u16> {
    let mut v: Vec<u16> = t.items.iter().filter(|(_, r)| {
        r.bucket == bucket && r.tier == tier && (r.class == class || r.class == 3) && r.equippable() && r.instanced()
            && r.item_type != ITEM_TYPE_ENGRAM && r.action != ItemAction::Decrypt
    }).map(|(c, _)| *c).collect();
    v.sort_unstable();
    v
}

fn guide_pool(engram: u16, tier: u8, class: u8) -> Option<Vec<u16>> {
    let hash = crate::content::item_hash(engram)?;
    let slot = crate::rewards::tables::tables().items.get(&hash)?.bucket;
    let tier = d1_loadout::model::Tier::from_tier_type(u32::from(tier));
    let mut v: Vec<u16> = crate::rewards::engrams::guide_pool(hash, tier, slot, u32::from(class))?
        .into_iter().filter_map(crate::content::item_index).collect();
    v.sort_unstable();
    v.dedup();
    Some(v)
}

/// `D1_ENGRAM_SOURCES`: on with `1` (unset, empty or `0`: off).
pub fn engram_sources_on() -> bool {
    std::env::var("D1_ENGRAM_SOURCES").is_ok_and(|v| v.trim() == "1")
}

/// [`pool`] limited to what the engram could give in the original (`D1_ENGRAM_SOURCES`): the Cryptarch Guide's
/// list for a Legendary or Exotic engram ([`crate::rewards::engrams::guide_pool`]). For the others, the items
/// sharing a manifest source (sourceHashes) with the engram. An engram with no sources, or whose sources
/// no item of that bucket, tier and class shares (the generic engrams), keeps the items with a source some
/// engram has (so no raid-only item) or no source at all; only if that leaves nothing does the plain
/// [`pool`] stay.
pub fn pool_for_engram(t: &Tables, engram: u16, bucket: u8, tier: u8, class: u8) -> Vec<u16> {
    if let Some(v) = guide_pool(engram, tier, class) {
        return v;
    }
    let all = pool(t, bucket, tier, class);
    if let Some(es) = t.sources.get(&engram) {
        let own: Vec<u16> = all.iter().copied().filter(|c| t.sources.get(c).is_some_and(|s| s.iter().any(|h| es.contains(h)))).collect();
        if !own.is_empty() {
            return own;
        }
    }
    let any = t.engram_sources();
    let keep: Vec<u16> = all.iter().copied().filter(|c| t.sources.get(c).is_none_or(|s| s.iter().any(|h| any.contains(h)))).collect();
    if keep.is_empty() { all } else { keep }
}

/// `D1_DECODE_AT_GUARDIAN_LIGHT`: on with `1` (unset, empty or `0`: off).
fn decode_at_guardian_light() -> bool {
    std::env::var("D1_DECODE_AT_GUARDIAN_LIGHT").is_ok_and(|v| v.trim() == "1")
}

/// A decode's Light from the Guardian's Light `basis`: at or above the basis (`light.at_or_above`), never
/// above the engram tier's decrypt cap (`light.decode_cap.*`: Rare 365, Legendary 390, Exotic 400) or the
/// Light cap, and up to `SPREAD_ABOVE_BASIS` higher (`light.spread`, a placeholder), chosen from `seed`.
/// These are the rules `rewards::light` already labels; the slow zone near a cap is not applied here.
pub fn guardian_decode_light(basis: u32, tier: u8, seed: u64) -> u32 {
    use crate::rewards::{light, placeholders};
    let cap = light::decode_cap(d1_loadout::model::Tier::from_tier_type(u32::from(tier)))
        .map_or(light::LIGHT_CAP, |(c, _)| c)
        .min(light::LIGHT_CAP);
    let base = basis.min(cap);
    let up = (cap - base).min(placeholders::SPREAD_ABOVE_BASIS);
    base + if up > 0 { ((seed >> 7) % u64::from(up + 1)) as u32 } else { 0 }
}

pub fn decode<S: PlayerStore + Clone>(s: &mut S, m: &Market, chr: CharacterId, vendor: u8, sale: u16, sold: &Sale) -> Result<Purchase, Refusal> {
    let c = super::purchase::character(s, chr)?;
    let Some(&(engram, q, eb)) = sold.costs.first() else {
        return refuse(Status::NotAvailable, format!("decode sale {vendor}.{sale} has no engram price"));
    };
    let mut work = s.clone();
    let owner = store::owner_of(eb, chr);
    let Some((eslot, held)) = store::find_content(&work, owner, eb, engram) else {
        return refuse(Status::NoFunds, format!("no engram {engram} in bucket {eb:#x}"));
    };
    store::take(&mut work, owner, eb, engram, q.max(1)).map_err(|e| Refusal { status: Status::NoFunds, why: e })?;
    let p = open(&mut work, m, &c, engram, sold.item, sold.bucket, Some((held.instance, eslot as u64)))?;
    *s = work;
    Ok(Purchase { what: format!("decoded at vendor {vendor} sale {sale}: {}", p.what), ..p })
}

/// `pool` without the gear that requires a level above `level`; unchanged when nothing else is in it.
fn wearable(pool: Vec<u16>, level: u32) -> Vec<u16> {
    let items = &crate::rewards::tables::tables().items;
    let requires = |c: &u16| crate::content::item_hash(*c).and_then(|h| items.get(&h)).map_or(0, |r| r.required_level);
    let keep: Vec<u16> = pool.iter().copied().filter(|c| requires(c) <= level).collect();
    if keep.is_empty() { pool } else { keep }
}

/// What opening the sealed `engram` gives: `opened` (the manifest's "decrypt" item) names the tier, and the
/// rolled item goes into `bucket`. `held` is the instance and slot of an engram that was held; None for
/// one a Cryptarch sells, which opens as it is bought.
pub fn open<S: PlayerStore + Clone>(
    work: &mut S, m: &Market, c: &store::Character, engram: u16, opened: u16, bucket: u8, held: Option<(u64, u64)>,
) -> Result<Purchase, Refusal> {
    let chr = c.id;
    let soid = work.mint_soid();
    let (instance, eslot) = held.unwrap_or((soid, 0));
    let tier = m.t.items.get(&opened).map(|r| r.tier).unwrap_or(0);
    let candidates = if engram_sources_on() { pool_for_engram(m.t, engram, bucket, tier, c.class) } else { pool(m.t, bucket, tier, c.class) };
    let candidates = wearable(candidates, c.level);
    if candidates.is_empty() {
        return refuse(Status::UnknownError, format!("no tier-{tier} item for bucket {bucket:#x}, class {}", c.class));
    }
    let seed = instance ^ chr.rotate_left(17) ^ (u64::from(engram) << 40) ^ eslot;
    let content = candidates[super::pick(seed, candidates.len(), 1)[0]];
    // Our stand-in Light (the 1:1 decode rules are a later change); the element carries it under D1_DROP_LIGHT.
    let mut light = work.slots(Owner::Character(chr), bucket).iter().flatten().map(|i| i.light).max().unwrap_or(0);
    // D1_DECODE_AT_GUARDIAN_LIGHT=1 (off by default): the Guardian's own Light from the equipped gear is the
    // basis instead (needs D1_LIGHT_FROM_GEAR=1 and the player store; otherwise the stand-in above stays).
    if decode_at_guardian_light() {
        if let Some(basis) = crate::player_store::gear_light_now() {
            light = guardian_decode_light(basis, tier, seed);
        }
    }
    if crate::content::drop_light_enabled() {
        let level = crate::player_store::level_now().unwrap_or(40);
        light = crate::content::band_drop_light(content, light, level, crate::player_store::gear_light_now);
    }
    let item = Item::instanced(content, soid, light);
    let slot = store::give(work, Owner::Character(chr), bucket, item.clone(), 1)
        .map_err(|e| Refusal { status: Status::NoInventorySpace, why: e })?;
    Ok(Purchase {
        what: format!("engram {engram} opened into {content} (tier {tier}, one of {} candidates) -> bucket {bucket:#x} slot {slot}", candidates.len()),
        item, bucket, slot, receipt: None,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::store::tests::CHR;
    use crate::store::{count, give};
    use crate::vendors::purchase::{buy, BuyOptions};
    use crate::vendors::testing::{market, rich, WEDNESDAY};
    use crate::vendors::Clock;

    #[test]
    fn an_exotic_engram_decodes_into_an_exotic_gauntlet_for_the_class() {
        let m = market();
        let mut s = rich();
        give(&mut s, Owner::Character(CHR), 0x08, Item::instanced(4870, 0xE1, 0), 1).unwrap();
        let p = buy(&mut s, &m, CHR, 17, 52, Clock { unix: WEDNESDAY, stamp: 1 }, BuyOptions::default()).unwrap();
        assert_eq!(count(&s, Owner::Character(CHR), 0x08, 4870), 0, "the engram is spent");
        let r = crate::tables::tables().items[&p.item.content];
        assert_eq!((r.bucket, r.tier), (0x08, 6));
        assert!(r.class == 0 || r.class == 3, "a Titan's or any class's");
        assert_ne!(p.item.content, 4690, "the sold stand-in is replaced");
    }

    /// The Cryptarch's engrams for Legendary Marks open as they are bought: 4739 itself can never be decrypted.
    #[test]
    fn a_bought_engram_opens_at_once() {
        let m = market();
        let mut s = rich();
        give(&mut s, Owner::Account, 0x23, Item::stack(4548, 0), 200).unwrap();
        let before = count(&s, Owner::Account, 0x23, 4548);
        let p = buy(&mut s, &m, CHR, 17, 46, Clock { unix: WEDNESDAY, stamp: 1 }, BuyOptions { check_stock: false, ..Default::default() }).unwrap();
        assert_eq!(before - count(&s, Owner::Account, 0x23, 4548), 135, "the price is paid");
        let r = crate::tables::tables().items[&p.item.content];
        assert_eq!((r.bucket, r.tier), (0x03, 5), "a Legendary special weapon");
        assert_ne!(r.item_type, 8, "not an engram");
        assert_eq!(count(&s, Owner::Character(CHR), 0x03, 4739), 0);
    }

    #[test]
    fn a_decode_carries_the_basis_light_into_its_element() {
        let m = market();
        let mut s = rich();
        give(&mut s, Owner::Character(CHR), 0x08, Item::instanced(4870, 0xE1, 0), 1).unwrap();
        give(&mut s, Owner::Character(CHR), 0x08, Item::instanced(4690, 0xE2, 330), 1).unwrap();
        let p = buy(&mut s, &m, CHR, 17, 52, Clock { unix: WEDNESDAY, stamp: 1 }, BuyOptions::default()).unwrap();
        assert_eq!(p.item.light, 330, "the best Light held in the bucket");
        let mut tpl = vec![0u8; 0xB8];
        tpl[0x18..0x1C].copy_from_slice(&40i32.to_le_bytes());
        let id = |i: &[u8]| Ok(i.to_vec());
        let level = |v: &[u8]| i32::from_le_bytes(v[0x18..0x1C].try_into().unwrap());
        let (_, on) = crate::vendor::item_sidecar_lit(&tpl, p.item.instance, p.item.content, p.item.light, true, id).unwrap();
        assert_eq!(level(&on), crate::content::level_for_drop_light(330).unwrap());
        let (_, off) = crate::vendor::item_sidecar_lit(&tpl, p.item.instance, p.item.content, p.item.light, false, id).unwrap();
        assert_eq!(level(&off), 40);
    }

    #[test]
    fn a_decode_at_the_guardians_light_stays_between_the_basis_and_the_tier_cap() {
        for seed in 0..200u64 {
            let l = guardian_decode_light(300, 5, seed * 977);
            assert!((300..=300 + crate::rewards::placeholders::SPREAD_ABOVE_BASIS).contains(&l), "{l}");
            assert_eq!(guardian_decode_light(400, 5, seed), 390, "a Legendary decrypts to 390 at most");
            assert_eq!(guardian_decode_light(400, 4, seed), 365, "a Rare to 365");
            assert!((396..=400).contains(&guardian_decode_light(396, 6, seed)), "an Exotic up to 400");
            assert!(guardian_decode_light(500, 6, seed) <= 400, "never above the Light cap");
        }
        assert!(guardian_decode_light(0, 5, 3) <= crate::rewards::placeholders::SPREAD_ABOVE_BASIS, "a basis of 0 stays near 0");
    }

    #[test]
    fn decoding_without_the_engram_is_refused() {
        let m = market();
        let mut s = rich();
        let e = buy(&mut s, &m, CHR, 17, 52, Clock { unix: WEDNESDAY, stamp: 1 }, BuyOptions::default()).unwrap_err();
        assert_eq!(e.status, Status::NoFunds);
    }

    /// #1395: a low-level Guardian's green engram opens into gear it can equip.
    #[test]
    fn an_engram_opens_into_gear_the_guardian_can_equip() {
        let requires = |c: &u16| crate::rewards::tables::tables().items[&crate::content::item_hash(*c).unwrap()].required_level;
        let all = pool(crate::tables::tables(), 2, 3, 0);
        let low = wearable(all.clone(), 2);
        assert!(!low.is_empty() && low.len() < all.len() && low.iter().all(|c| requires(c) <= 2));
        assert_eq!(wearable(all.clone(), 40), all, "level 40: every one");
        let high: Vec<u16> = all.into_iter().filter(|c| requires(c) > 2).collect();
        assert_eq!(wearable(high.clone(), 2), high, "nothing to equip: the pool as it was");
    }

    #[test]
    fn every_decode_sale_has_a_pool_for_some_class() {
        let t = crate::tables::tables();
        let m = market();
        let mut empty = 0;
        for (&(v, s), _) in &t.decode_sales {
            let sold = &m.sales[&(v, s)];
            let tier = t.items.get(&sold.item).map(|r| r.tier).unwrap_or(0);
            if (0..3).all(|c| pool(t, sold.bucket, tier, c).is_empty()) {
                empty += 1;
            }
        }
        // Some decode sales are materials or consumables (no gear pool); most must have one.
        assert!(empty * 4 < t.decode_sales.len(), "{empty} of {} decode sales have no pool", t.decode_sales.len());
    }

    /// Legacy and Sublime engrams (their content indexes, from the manifest) open their own boxes, and an Exotic
    /// class item engram nothing (a tester decoded the Mark of Oblivion, 20 December).
    #[test]
    fn named_engrams_open_their_own_pools_and_exotic_class_items_never_come() {
        let t = crate::tables::tables();
        let pools = &crate::rewards::tables::tables().engram_pools;
        let mut named = 0;
        for p in pools.iter().filter(|p| !p.engrams.is_empty()) {
            for engram in p.engrams.iter().filter_map(|h| crate::content::item_index(*h)) {
                let r = &t.items[&engram];
                for class in 0..3 {
                    for c in pool_for_engram(t, engram, r.bucket, r.tier, class) {
                        assert!(p.items.contains(&crate::content::item_hash(c).unwrap()), "{} gave {c}", p.slug);
                        named += 1;
                    }
                }
            }
        }
        assert!(named > 0);
        let marks = d1_loadout::model::Slot::ClassItem.bucket_hash();
        let exotic = crate::rewards::tables::tables().items.values().filter(|d| d.is_engram() && d.bucket == marks && d.tier == d1_loadout::model::Tier::Exotic);
        for e in exotic.filter_map(|d| crate::content::item_index(d.hash)) {
            assert!((0..3).all(|c| pool_for_engram(t, e, t.items[&e].bucket, 6, c).is_empty()));
        }
    }

    /// A Legendary primary-weapon engram (manifest hash 197430987, from the manifest, a test target).
    #[test]
    fn a_legendary_primary_engram_decodes_only_into_the_guides_pool_with_a_grid() {
        use crate::rewards::item_instance::{fill_absent_grid, ExportedIndex, ELEMENT_BYTES};
        let t = crate::tables::tables();
        let engram = crate::content::item_index(197430987).expect("the engram is in the item table");
        let guide = &crate::rewards::tables::tables().engram_pools.iter().find(|p| p.slug == "legendary-primary-engram").expect("its pool").items;
        let crota = crate::content::item_index(437329200);
        for class in 0..3 {
            let old = pool(t, 2, 5, class);
            let new = pool_for_engram(t, engram, 2, 5, class);
            assert!(!new.is_empty() && new.len() < old.len(), "class {class}: {} of {}", new.len(), old.len());
            assert!(crota.is_none_or(|c| !new.contains(&c)), "Word of Crota is not an engram drop");
            for c in &new {
                assert!(crate::content::item_hash(*c).is_some_and(|h| guide.contains(&h)), "{c} is not in the guide's pool");
                let mut e = vec![0u8; ELEMENT_BYTES];
                e[0x24..0x26].copy_from_slice(&c.to_le_bytes());
                e[0x44..0x46].copy_from_slice(&0xFFFFu16.to_le_bytes());
                e[0x58..0x5A].copy_from_slice(&0xFFFFu16.to_le_bytes());
                assert!(fill_absent_grid(&mut e, &ExportedIndex).unwrap().is_some(), "{c} has no talent grid to give");
            }
        }
        // Knob off: the stand-in pool is the old one, raid weapons included.
        assert!(crota.is_some_and(|c| pool(t, 2, 5, 0).contains(&c) || pool(t, 2, 5, 1).contains(&c) || pool(t, 2, 5, 2).contains(&c)));
    }

    #[test]
    fn an_engram_without_sources_gives_no_item_only_a_non_engram_source_has() {
        let t = crate::tables::tables();
        let any = t.engram_sources();
        let (&engram, _) = t.items.iter().find(|(c, r)| r.item_type == 8 && r.tier == 5 && r.bucket == 2 && !t.sources.contains_key(c)).expect("a source-less engram");
        for class in 0..3 {
            for c in pool_for_engram(t, engram, 2, 5, class) {
                assert!(t.sources.get(&c).is_none_or(|s| s.iter().any(|h| any.contains(h))));
            }
        }
    }

    #[test]
    fn no_rare_or_legendary_engram_gives_word_of_crota() {
        let t = crate::tables::tables();
        let crota = crate::content::item_index(437329200).expect("Word of Crota is in the item table");
        let mut checked = 0;
        // Every decode sale of a Rare or Legendary engram, as decode() pools it (the sale's bucket and tier).
        for r in t.engrams.values().filter(|r| r.tier == 4 || r.tier == 5) {
            let Some(bucket) = r.bucket else { continue };
            for class in 0..3 {
                let p = pool_for_engram(t, r.engram, bucket, r.tier, class);
                assert!(!p.contains(&crota), "engram {} class {class}", r.engram);
                checked += usize::from(!p.is_empty());
            }
        }
        assert!(checked > 0);
    }
}
