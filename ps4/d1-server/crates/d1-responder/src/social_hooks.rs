// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! ⭐ Stream I's wire hooks: the glue between the investment messages and the social services.
//! Everything here is behind `D1_SOCIAL=1` (default off: the lab's routes behave as before).
//!
//! | Message | With `D1_SOCIAL=1` |
//! |---|---|
//! | 901 buy | `vendors::purchase::buy` (rules, decodes, bounties, Armsday) instead of `vendor::apply` |
//! | 402 dismantle | as before; with `D1_DISMANTLE_PLACEHOLDER=1` too, the labelled placeholder yields |
//! | 403 equip | `inventory_ops::equip` (one exotic, class gear) |
//! | 404 unequip | `inventory_ops::unequip` |
//! | 405 transfer | `inventory_ops::transfer`, its direction from where the item is (the u8s are open) |
//! | 902 buyback | `vendors::sell::buyback` (the Vault) |
//! | 903 sell | `vendors::sell::sell` (the Vault, the Postmaster; others refuse) |
//! | 905 refund | `vendors::refund::refund` over the purchase state's refund records |
//!
//! The services run on a `store::WireStore` of `vendor.rs`'s purchase state (`vendor::with_wire_store`),
//! which is published like a purchase, so the player store (#307, `D1_STORE=1`) persists the profile,
//! the account and the refund records through `note_vendor`. What the served objects can't hold
//! (XP and reputation from rewards, objective progress) waits in a side [`MemoryStore`];
//! [`bridge_progressions`] hands XP and reputation to the player store (`add_xp`,
//! `add_reputation`). That is the whole adapter between the two traits.

use std::collections::{BTreeMap, HashMap};
use std::sync::Mutex;

use crate::store::{Character, MemoryStore, Receipt, WireStore};
use crate::vendor::{RefundRequest, Sale, SellRequest};
use crate::vendors::{purchase::BuyOptions, Clock, Market};

pub fn enabled() -> bool {
    std::env::var("D1_SOCIAL").is_ok_and(|v| v == "1")
}

fn env_num<T: std::str::FromStr>(k: &str, d: T) -> T {
    std::env::var(k).ok().and_then(|v| v.parse().ok()).unwrap_or(d)
}

/// BAP message ids of the clan service (`client_to_bap_clan_request` and its response, from the
/// client's RTTI via `d1_bap::message_name`). There is no clan service behind them.
pub const CLAN_MSG_IDS: [u16; 2] = [44, 45];

/// `D1_CLAN_STUB=1`: log the clan messages the responder receives. Recognition only: how the
/// message is answered (or dropped) is the BAP conversation's, unchanged by this knob.
pub fn clan_stub_enabled() -> bool {
    std::env::var("D1_CLAN_STUB").is_ok_and(|v| v == "1")
}

/// The `stub:` line for a received BAP message type, if it is a clan message.
pub fn clan_stub_line(msg_type: u16) -> Option<String> {
    CLAN_MSG_IDS.contains(&msg_type).then(|| {
        format!("stub: clan request {msg_type} ({}) - no clan service", d1_bap::message_name(msg_type).unwrap_or("?"))
    })
}

/// Log a clan message when `D1_CLAN_STUB=1`; a no-op for every other id and with the knob off.
pub fn note_clan_stub(msg_type: u16) {
    if clan_stub_enabled() {
        if let Some(line) = clan_stub_line(msg_type) {
            tracing::warn!("{line}");
        }
    }
}

/// The side stores (bounty progress, Armsday counters, XP waiting for the player store), one per
/// character: stream O3, so two players served by one responder (`D1_MP=1`) keep their own.
static SIDE: Mutex<std::collections::BTreeMap<u64, MemoryStore>> = Mutex::new(std::collections::BTreeMap::new());

/// The character whose side store the current work uses (the connection's own under `D1_MP=1`).
fn side_key() -> u64 {
    crate::env_soid("D1_CHARACTER_SOID", 0xD100_0000_0000_0101)
}

/// The served character: `D1_CHARACTER_SOID`, class `D1_CHARACTER_CLASS` (default 0, the served
/// Titan) and level `D1_CHARACTER_LEVEL` (default 40, the geared Guardian's). [`wire_store`] takes the
/// profile's own class and, with the player store, its own level.
pub fn served_character() -> Character {
    Character {
        id: crate::env_soid("D1_CHARACTER_SOID", 0xD100_0000_0000_0101),
        race: 0, gender: 1,
        class: env_num("D1_CHARACTER_CLASS", 0),
        level: env_num("D1_CHARACTER_LEVEL", 40),
        customization: Vec::new(),
    }
}

pub fn wire_store(account: BTreeMap<u16, (u16, u32)>, account_instances: BTreeMap<u16, u64>, profile: Vec<u8>, next_soid: u64) -> WireStore {
    let side = SIDE.lock().ok().and_then(|mut g| g.remove(&side_key())).unwrap_or_else(MemoryStore::new);
    // The class is the Guardian's own (its equipped subclass): the default made every Guardian a Titan.
    let mut character = served_character();
    character.class = crate::player_store::guardian_class(Some(&profile)).unwrap_or(character.class);
    // The level too: the knob's 40 let every Guardian buy what it was too low for (#1229).
    // A profile with no level entry says nothing about the level (it would read as 1).
    let level = crate::player_store::current_store().and_then(|m| {
        let s = m.lock().ok()?;
        s.chr().summary.as_ref().filter(|m| m.progressions.contains_key(&crate::progression::CHARACTER_LEVEL_INDEX)).map(|m| m.level)
    });
    character.level = level.unwrap_or(character.level);
    WireStore { character, account, account_instances, profile, next_soid, side }
}

pub fn keep_side(side: MemoryStore) {
    if let Ok(mut g) = SIDE.lock() {
        g.insert(side_key(), side);
    }
}

/// The player store's refund record as a receipt (buckets from the sale table).
pub fn receipt_from(r: &crate::player_store::Refund, sales: &HashMap<(u8, u16), Sale>) -> Receipt {
    let sale = sales.get(&(r.vendor, r.sale));
    let bucket_of = |ci: u16| sale.and_then(|s| s.costs.iter().find(|c| c.0 == ci)).map(|c| c.2).unwrap_or(0x1f);
    Receipt {
        vendor: r.vendor, sale: r.sale,
        item: if r.instance != 0 { crate::store::Item::instanced(r.item, r.instance, 0) } else { crate::store::Item::stack(r.item, 1) },
        bucket: sale.map(|s| s.bucket).unwrap_or(0),
        costs: r.costs.iter().map(|&(c, q)| (c, q, bucket_of(c))).collect(),
        bought: r.bought, expires: r.expires,
    }
}

pub fn refund_from(r: &Receipt) -> crate::player_store::Refund {
    crate::player_store::Refund {
        vendor: r.vendor, sale: r.sale, item: r.item.content, instance: r.item.instance,
        costs: r.costs.iter().map(|&(c, q, _)| (c, q)).collect(), bought: r.bought, expires: r.expires,
    }
}

/// Stock is enforced only with `D1_SOCIAL_STOCK=1`: how the client learns a vendor's current stock
/// is not on the wire yet (the vendor screens list the whole catalogue today), so a server-side
/// rotation must not refuse what the client shows.
pub fn buy_options(refund_window: Option<u64>) -> BuyOptions {
    BuyOptions { check_stock: std::env::var("D1_SOCIAL_STOCK").is_ok_and(|v| v == "1"), refund_window }
}

pub fn market(sales: &HashMap<(u8, u16), Sale>) -> Market<'_> {
    Market::new(crate::tables::tables(), sales)
}

pub fn clock(stamp: u64) -> Clock {
    let unix = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0);
    Clock { unix, stamp }
}

/// The labelled placeholder dismantle yields, with `D1_SOCIAL=1` and `D1_DISMANTLE_PLACEHOLDER=1`.
pub fn placeholder_yields(content: u16) -> Option<Vec<(u16, u32, u8)>> {
    if !enabled() || !std::env::var("D1_DISMANTLE_PLACEHOLDER").is_ok_and(|v| v == "1") {
        return None;
    }
    let y = yields_of(content);
    (!y.is_empty()).then_some(y)
}

/// What an item gives back: `(content, quantity, bucket)`. Nothing for an engram, which is decrypted. Gear and Silver Dust items by
/// [`crate::rewards::currencies::dismantle_yield`], which goes by the item's tier when its own reward set
/// has no row (most Year 1 and event gear); anything else by its set's row alone.
fn yields_of(content: u16) -> Vec<(u16, u32, u8)> {
    let items = &crate::tables::tables().items;
    if items.get(&content).is_some_and(|r| r.action == crate::tables::ItemAction::Decrypt) {
        return Vec::new();
    }
    let def = crate::content::item_hash(content).and_then(|h| crate::rewards::tables::tables().items.get(&h));
    let by_tier: Vec<_> = def.map(crate::rewards::currencies::dismantle_yield).unwrap_or_default().into_iter()
        .filter_map(|(hash, n, _)| {
            let ci = crate::content::item_index(hash)?;
            Some((ci, n, items.get(&ci)?.bucket))
        })
        .collect();
    if !by_tier.is_empty() {
        return by_tier;
    }
    items.get(&content).map(|r| crate::inventory_ops::placeholder_yields(r.reward_set).to_vec()).unwrap_or_default()
}

/// A decoded request.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Op {
    Unequip(u64),
    /// 405 `0x808018ce` {u8, u8, u64, i16, i32}: the two u8s are not identified.
    Transfer { a: u8, b: u8, instance: u64, content: i16, quantity: i32 },
    /// 902 `0x8080180d` {bool, u64, i16} + i16 (read as the vendor).
    Buyback { instanced: bool, instance: u64, content: i16, vendor: i16 },
    Sell(SellRequest),
    Refund(RefundRequest),
}

fn le_u64(o: &[u8], at: usize) -> u64 {
    o.get(at..at + 8).map(|b| u64::from_le_bytes(b.try_into().unwrap())).unwrap_or(0)
}
fn le_i16(o: &[u8], at: usize) -> i16 {
    o.get(at..at + 2).map(|b| i16::from_le_bytes([b[0], b[1]])).unwrap_or(0)
}

/// Read a decoded request object (`d1-oracle object --decode-file … --out-obj`). The offsets of 404
/// (one u64) and 903 are the codec's (round trips); those of 405 and 902 assume the codec's natural
/// alignment, as 903's turned out to have: ⚠ to confirm with `d1-oracle object --tag <tag>` round
/// trips once a run sends one.
pub fn parse(id: u16, obj: &[u8]) -> Option<Op> {
    Some(match id {
        404 => Op::Unequip(le_u64(obj, 0)),
        405 => Op::Transfer {
            a: *obj.first()?, b: *obj.get(1)?, instance: le_u64(obj, 8), content: le_i16(obj, 0x10),
            quantity: obj.get(0x14..0x18).map(|b| i32::from_le_bytes(b.try_into().unwrap())).unwrap_or(0),
        },
        902 => Op::Buyback { instanced: *obj.first()? != 0, instance: le_u64(obj, 8), content: le_i16(obj, 0x10), vendor: le_i16(obj, 0x18) },
        903 => Op::Sell(crate::vendor::sell_request(obj)?),
        _ => return None,
    })
}

/// Decode a request body: 905 from the bitstream, the others through the client's codec.
pub fn decode(id: u16, oracle: &str, req: &[u8]) -> anyhow::Result<Op> {
    if id == 905 {
        return crate::vendor::refund_request(req).map(Op::Refund).ok_or_else(|| anyhow::anyhow!("905: {} bytes is too short", req.len()));
    }
    let tag = match id {
        404 => "0x8080189a",
        405 => "0x808018ce",
        902 => "0x8080180d",
        903 => "0x80801734",
        _ => anyhow::bail!("{id} is not a social message"),
    };
    let obj = crate::vendor::decode_object(oracle, tag, req, &format!("social-{id}"))?;
    let op = parse(id, &obj).ok_or_else(|| anyhow::anyhow!("{id}: a short object ({} bytes)", obj.len()))?;
    tracing::warn!("      ⭐ SOCIAL ({id}) decoded: {op:?}");
    Ok(op)
}

/// Apply a decoded request to the served state.
pub fn apply(w: &mut WireStore, sales: &HashMap<(u8, u16), Sale>, op: Op) -> Result<String, String> {
    use crate::inventory_ops::{transfer, unequip, Direction};
    let t = crate::tables::tables();
    let m = market(sales);
    let chr = w.character.id;
    match op {
        Op::Unequip(i) => unequip(w, chr, i).map(|x| format!("unequip: {x}")).map_err(|e| e.to_string()),
        Op::Transfer { instance, content, quantity, a, b } => {
            // The direction from where the item is now: on the character -> the vault, else back.
            let on_character = matches!(crate::store::find_instance(w, chr, instance), Some((crate::store::Owner::Character(_), ..)));
            let dir = if instance == 0 || on_character { Direction::ToVault } else { Direction::FromVault };
            transfer(w, t, chr, dir, instance, content as u16, quantity.max(0) as u32)
                .map(|x| format!("transfer (u8s {a}, {b}): {x}")).map_err(|e| e.to_string())
        }
        Op::Buyback { instanced, instance, content, vendor } => {
            crate::vendors::sell::buyback(w, &m, chr, vendor as u8, instanced, instance, content, 0)
                .map(|x| format!("buyback: {x:?}")).map_err(|e| e.to_string())
        }
        Op::Sell(r) => crate::vendors::sell::sell(w, &m, chr, r.vendor, r.instanced, r.instance, r.content, r.quantity.max(0) as u32)
            .map(|x| format!("sell: {x:?}")).map_err(|e| e.to_string()),
        Op::Refund(r) => crate::vendors::refund::refund(w, chr, r.instance, r.content, r.stamp)
            .map(|x| format!("refund: {x:?}")).map_err(|e| e.to_string()),
    }
}

/// Hand the rewards' XP and reputation to the player store (`D1_STORE=1`); kept in the side store
/// otherwise. Then the profile push carries them to the client (`player_store::push_profile`).
/// XP the store can't take yet (its profile isn't decoded) goes back to the side store for the
/// next bridge rather than being dropped; reputation waits in the store itself.
pub fn bridge_progressions() {
    let pending: Vec<((u64, u32), u32)> = {
        let Ok(mut g) = SIDE.lock() else { return };
        let Some(side) = g.get_mut(&side_key()) else { return };
        if side.progressions.is_empty() || crate::player_store::current_store().is_none() {
            return;
        }
        side.progressions.drain().collect()
    };
    let t = crate::tables::tables();
    let mut kept = Vec::new();
    let mut earned = Vec::new();
    let level = crate::player_store::level_now();
    // XP edits the profile: not while another change works on a copy of it. The callers are ops, which may wait.
    let turn = crate::vendor::wait_save_turn();
    for ((chr, hash), amount) in pending {
        let r = crate::player_store::with_store(|s| {
            if hash == crate::bounties::EXPERIENCE {
                s.add_xp(amount).map(|g| format!("{g:?}"))
            } else if let Some(p) = t.progressions.get(&hash) {
                Ok(s.add_reputation(&p.name, amount))
            } else {
                Ok(format!("⛔ progression {hash} has no curve"))
            }
        });
        if !matches!(r, Some(Ok(_))) {
            kept.push(((chr, hash), amount));
        } else if hash == crate::bounties::EXPERIENCE {
            earned.push(amount);
        }
        tracing::warn!("      ⭐ SOCIAL rewards -> player store: {amount} of {hash}: {r:?}");
    }
    drop(turn); // the subclass XP pushes, which waits for the client
    if !earned.is_empty() {
        if let Err(e) = crate::player_store::cards_follow_level(level) {
            tracing::warn!("      the cards' level not changed: {e:#}");
        }
    }
    for amount in earned {
        crate::player_store::earn_subclass_xp(amount);
    }
    if !kept.is_empty() {
        if let Ok(mut g) = SIDE.lock() {
            let side = g.entry(side_key()).or_default();
            for (key, amount) in kept {
                *side.progressions.entry(key).or_default() += amount;
            }
        }
    }
    // Off this thread: the callers hold the vendor state's lock, and the push waits (up to 120 s)
    // for the vendor's own push to be delivered, which needs that lock.
    let who = crate::players::current();
    std::thread::spawn(move || crate::players::run_as(who, || {
        if let Err(e) = crate::player_store::push_profile("social rewards: XP and reputation") {
            tracing::warn!("      ⛔ SOCIAL rewards: the profile push failed ({e:#})");
        }
    }));
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Every weapon and piece of armour the game offers to dismantle gives something back, unless the
    /// client names no reward set for it (the Gunsmith's free test weapons).
    #[test]
    fn all_gear_gives_its_materials_back() {
        let items = &crate::tables::tables().items;
        let gear = |b: u8| matches!(b, 0x02..=0x04 | 0x07..=0x0b);
        let (mut with_row, mut by_tier, mut without) = (0, 0, Vec::new());
        for (&ci, r) in items.iter().filter(|(_, r)| gear(r.bucket) && r.action == crate::tables::ItemAction::Shard && r.reward_set >= 0) {
            match (crate::inventory_ops::placeholder_yields(r.reward_set).is_empty(), yields_of(ci).is_empty()) {
                (_, true) => without.push((ci, r.tier, r.reward_set)),
                (true, false) => by_tier += 1,
                (false, false) => with_row += 1,
            }
        }
        assert!(without.len() < 10, "nothing back: {without:?}");
        assert!(with_row > 1500 && by_tier > 1500, "{with_row} by their own set, {by_tier} by their tier");
        let test_weapon = items.iter().find(|(_, r)| r.bucket == 0x02 && r.tier == 2 && r.reward_set == -1).unwrap();
        assert!(yields_of(*test_weapon.0).is_empty());
        let paid: Vec<_> = items.iter().filter(|(ci, r)| r.action == crate::tables::ItemAction::Decrypt && !yields_of(**ci).is_empty()).collect();
        assert!(paid.is_empty(), "engrams are decrypted, not dismantled: {paid:?}");
    }

    /// The served store's level is the player store's: a low Guardian is refused, a level 40 gets as
    /// far as the price.
    #[test]
    fn a_sale_is_refused_by_the_guardians_own_level() {
        use crate::player_store::{Identity, Store, Summary, TEST_STORE};
        use crate::vendors::Status;
        let sales = crate::vendors::testing::market().sales.clone();
        let m = market(&sales);
        let t = crate::tables::tables();
        let &(vendor, sale) = t.rules.iter()
            .filter(|(k, r)| r.required_level <= 40 && sales.get(k).is_some_and(|s| !s.costs.is_empty() && crate::vendors::purchase::short_of_level(t, k.0, k.1, s, 5).is_some()))
            .min_by_key(|(k, _)| **k).unwrap().0;
        let id = Identity { account: 0xD100_0000_0000_0001, character: 0xD100_0000_0000_0101, profile: 0xD100_0000_0000_0201 };
        let store: &'static _ = Box::leak(Box::new(Mutex::new(Store::in_memory(id, &Default::default()))));
        TEST_STORE.with(|s| s.set(Some(store)));
        let entry = BTreeMap::from([(crate::progression::CHARACTER_LEVEL_INDEX, 0)]);
        // With no level entry the summary's 1 is not the Guardian's level.
        let none = (1, BTreeMap::new(), 40, Status::NoFunds);
        for (stored, progressions, level, status) in [(5, entry.clone(), 5, Status::NoProgression), (40, entry, 40, Status::NoFunds), none] {
            store.lock().unwrap().chr_mut().summary = Some(Summary { level: stored, progressions, ..Default::default() });
            let mut w = wire_store(Default::default(), Default::default(), vec![0; 0x10000], 1);
            assert_eq!(w.character.level, level);
            let chr = w.character.id;
            let opts = BuyOptions { check_stock: false, refund_window: None };
            let e = crate::vendors::purchase::buy(&mut w, &m, chr, vendor, sale, clock(1), opts).unwrap_err();
            assert_eq!(e.status, status, "{}", e.why);
        }
        TEST_STORE.with(|s| s.set(None));
    }

    /// A Year 1 rare weapon and Legendary helmet name sets with no row of their own: Weapon Parts for the
    /// one, Armor Materials and no Marks for the other.
    #[test]
    fn gear_without_a_row_of_its_own_gives_its_tiers() {
        let items = &crate::tables::tables().items;
        let of = |bucket: u8, tier: u8, set: i32| {
            let ci = items.iter().filter(|(_, r)| (r.bucket, r.tier, r.reward_set) == (bucket, tier, set)).map(|(c, _)| *c).min().unwrap();
            yields_of(ci)
        };
        assert_eq!(of(0x02, 4, 186), [(1604, 1, 0x05)]);
        assert_eq!(of(0x07, 5, 174), [(4556, 3, 0x05)]);
        assert_eq!(of(0x07, 5, 730), [(4548, 3, 0x23), (4556, 3, 0x05)]);
        assert_eq!(of(0x24, 5, 732), [], "Legendary artifacts: no amount is known");
    }

    #[test]
    fn rewards_xp_waits_for_the_save_in_progress() {
        use crate::player_store::{Identity, PlayerStore, Sources, Store, TEST_STORE};
        let id = Identity { account: 0xD101_0000_0BBB_C001, character: 0xD101_0000_0BBB_C101, profile: 0xD101_0000_0BBB_C201 };
        let mut store = Store::in_memory(id, &Sources::default());
        store.chr_mut().profile_object = Some(vec![0; crate::progression::layout::OBJECT_BYTES]);
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(store)));
        let xp = || m.lock().unwrap().xp();
        let before = xp();
        crate::players::run_as(Some(id), || {
            TEST_STORE.with(|t| t.set(Some(m)));
            SIDE.lock().unwrap().entry(side_key()).or_insert_with(MemoryStore::new)
                .progressions.insert((id.character, crate::bounties::EXPERIENCE), 100);
            let held = std::sync::Barrier::new(2);
            std::thread::scope(|t| {
                let holder = t.spawn(|| {
                    crate::players::run_as(Some(id), || {
                        let _turn = crate::vendor::wait_save_turn();
                        held.wait();
                        std::thread::sleep(std::time::Duration::from_millis(100));
                        xp()
                    })
                });
                held.wait();
                bridge_progressions();
                assert_eq!(holder.join().unwrap(), before, "nothing was paid while the turn was held");
            });
            TEST_STORE.with(|t| t.set(None));
        });
        assert_ne!(xp(), before);
    }

    #[test]
    fn requests_parse_at_the_codec_offsets() {
        let mut o = vec![0u8; 0x20];
        o[0] = 1;
        o[1] = 2;
        o[8..16].copy_from_slice(&0xD100_0000_0000_030Bu64.to_le_bytes());
        o[0x10..0x12].copy_from_slice(&3598i16.to_le_bytes());
        o[0x14..0x18].copy_from_slice(&5i32.to_le_bytes());
        assert_eq!(parse(405, &o), Some(Op::Transfer { a: 1, b: 2, instance: 0xD100_0000_0000_030B, content: 3598, quantity: 5 }));
        o[0x18..0x1A].copy_from_slice(&7i16.to_le_bytes());
        assert_eq!(parse(902, &o), Some(Op::Buyback { instanced: true, instance: 0xD100_0000_0000_030B, content: 3598, vendor: 7 }));
        assert_eq!(parse(404, &0x30Bu64.to_le_bytes()), Some(Op::Unequip(0x30B)));
        assert_eq!(parse(501, &o), None);
    }

    #[test]
    fn refund_records_round_trip_as_receipts() {
        let sales = crate::tables::fixture_sales();
        let r = crate::player_store::Refund { vendor: 12, sale: 60, item: 4490, instance: 0x601, costs: vec![(873, 500)], bought: 10, expires: 910 };
        let rc = receipt_from(&r, sales);
        assert_eq!(rc.bucket, 0x1c);
        assert_eq!(rc.costs, vec![(873, 500, 0x22)], "Silver goes back to its bucket");
        assert_eq!(refund_from(&rc), r);
    }

    /// A transfer on the served state: the rifle goes to the vault and back by two 405s.
    #[test]
    fn a_405_moves_the_item_by_where_it_is() {
        let mut w = crate::store::tests::wire();
        w.character = served_character();
        let chr = w.character.id;
        crate::store::give(&mut w, crate::store::Owner::Character(chr), 0x02, crate::store::Item::instanced(3598, 0x30b, 0), 1).unwrap();
        let sales = crate::tables::fixture_sales();
        let op = Op::Transfer { a: 0, b: 0, instance: 0x30b, content: 3598, quantity: 0 };
        apply(&mut w, sales, op.clone()).unwrap();
        assert_eq!(w.account_instances.get(&20), Some(&0x30b));
        apply(&mut w, sales, op).unwrap();
        assert!(w.account_instances.is_empty());
    }

    #[test]
    fn clan_messages_are_recognised_and_named_and_nothing_else() {
        assert_eq!(
            clan_stub_line(44).as_deref(),
            Some("stub: clan request 44 (client_to_bap_clan_request) - no clan service")
        );
        assert!(clan_stub_line(45).unwrap().contains("client_to_bap_clan_response"));
        assert_eq!(clan_stub_line(46), None, "nat punch is not a clan message");
        assert_eq!(clan_stub_line(36), None, "friends are not clans");
    }
}
