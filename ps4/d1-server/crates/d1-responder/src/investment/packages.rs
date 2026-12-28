// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! 904 `vendor_interact`: claim a rank-up or faction package at its vendor, turn in at the
//! Gunsmith, and the vendors' other "Rewards" sales.
//!
//! **The request** (`0x808019EE`): `{vendor, a, b, sale}`. The item request handler (`0xA29D30`,
//! action 10) fills them from its `+0x60` (the vendor row), `+0x70`, `+0x72` and `+0x54` (the sale
//! index, as for a 901). The live Tower capture (#328) sent `{13, 5, 0, 114}` (Dead Orbit's
//! package), `{11, 19, 0, 211}` (the Warlock Vanguard's rank-up package), `{25, 2, 0, 242}` (the
//! Gunsmith's weapon-test turn-in) and `{22, 20, 0, -1}` (a Shipwright freebie). `a` is the
//! interaction and `b` the reply picked in it: a quest offer has two, and a decline sent 1 (#1392).
//!
//! **The sale** is the vendor's own (`vendor-sales.tsv`): Dead Orbit's 114 and the Warlock
//! Vanguard's 211 are their faction's **Package** item (client bucket `0x13`, free; in the
//! manifest a "Rewards" category hidden from purchase, `tooltipStyle` package), the Gunsmith's 242
//! a "Turn in" reward (bucket `0x12`).
//!
//! **A package** opens straight into the inventory, never the Postmaster (#328):
//! - eligibility: the vendor's progression rank, as the player store keeps it
//!   (`PlayerStore::reputation`), less the packages of that progression already claimed
//!   (`investment.packages.<progression>`): one package a rank;
//! - contents ([`package_contents`]): **500 Glimmer** (both live packages; `package.glimmer`
//!   stand-in), **one gear item** from the package vendor's sales (the manifest's "Guaranteed
//!   Item"), for the character's class, seeded by character, progression and rank
//!   (`package.pick`, stand-in: the live servers rolled it), and for a faction package (not the
//!   Vanguard's or the Crucible's) **4 Motes of Light** (the Dead Orbit package, one capture;
//!   `package.motes` stand-in). The capture's "+4 of material slot 6" is not named, so not given.
//! - the push, as live: account (Glimmer), profile (Motes, the item's slot), the new item.
//!
//! **Any other Rewards sale** (the Gunsmith's turn-in) gives its item into its bucket. ⚠ Which
//! test weapon the turn-in consumes is open (the live push deleted one), so none is taken.
//! **`sale = -1`** (the Shipwright's freebie): which item it gives is open; refused.

use serde_json::json;

use super::snapshot::Snapshot;
use super::{Refusal, Status};
use crate::rewards::currencies::{GLIMMER, MOTE_OF_LIGHT};

/// Stand-ins, labelled (see the module note).
pub const PACKAGE_GLIMMER: u32 = 500;
pub const FACTION_PACKAGE_MOTES: u32 = 4;
/// The package token's client bucket: reward pseudo-items, granted and never kept.
const TEMPORARY: u8 = 0x13;
pub(crate) const GEAR_BUCKETS: [u8; 8] = [0x02, 0x03, 0x04, 0x07, 0x08, 0x09, 0x0a, 0x0b];

fn sales() -> &'static std::collections::HashMap<(u8, u16), crate::vendor::Sale> {
    static S: std::sync::OnceLock<std::collections::HashMap<(u8, u16), crate::vendor::Sale>> = std::sync::OnceLock::new();
    S.get_or_init(|| crate::vendor::parse_sales(include_str!("../../../../../fixtures/56578/vendor/vendor-sales.tsv")))
}

/// The vendor's quest offers (`vendor-quests.tsv`): `(vendor, interaction)` -> questline item hash.
fn offers() -> &'static std::collections::HashMap<(u8, i16), u32> {
    static S: std::sync::OnceLock<std::collections::HashMap<(u8, i16), u32>> = std::sync::OnceLock::new();
    S.get_or_init(|| {
        include_str!("../../../../../fixtures/56578/vendor/vendor-quests.tsv").lines()
            .filter(|l| !l.starts_with('#') && !l.starts_with("vendor"))
            .filter_map(|l| {
                let mut f = l.split('\t');
                let (v, a, h) = (f.next()?.parse().ok()?, f.next()?.parse().ok()?, f.next()?);
                Some(((v, a), u32::from_str_radix(h.trim_start_matches("0x"), 16).ok()?))
            })
            .collect()
    })
}

/// Whether a character of `class` may take the sale (a package has no class of its own).
pub(super) fn sale_fits(vendor: u8, sale: u16, class: u32) -> bool {
    sales().get(&(vendor, sale)).is_some_and(|r| (r.bucket == TEMPORARY && !r.instanced) || !r.instanced || class_fits(r.item, class))
}

/// The three packages of the starter quest: Titan's Field Issue, Hunter's Cache, Warlock's Initiation.
const STARTER_PACKAGES: [u16; 3] = [3437, 3438, 3439];

/// What a quest's sale puts in the bag: its item, or what is in the package.
/// shortcut: a package's contents are in no game file. The starter's "set of plate, and a stash of Glimmer"
/// is the cheapest of each armour piece the same vendor sells the class; any other package gives nothing.
fn quest_gifts(vendor: u8, sale: u16, class: u32) -> Vec<(u16, u32)> {
    let Some(row) = sales().get(&(vendor, sale)) else { return Vec::new() };
    if row.bucket != TEMPORARY || row.instanced {
        return vec![(row.item, u32::from(!row.instanced))];
    }
    if !STARTER_PACKAGES.contains(&row.item) {
        return Vec::new();
    }
    let piece = |bucket: u8| {
        sales().iter().filter(|(k, r)| k.0 == vendor && r.bucket == bucket && r.instanced && class_fits(r.item, class))
            .min_by_key(|(k, r)| (r.costs.first().map_or(u32::MAX, |c| c.1), k.1)).map(|(_, r)| (r.item, 0))
    };
    (0x07..=0x0a).filter_map(piece).chain(crate::content::item_index(GLIMMER).map(|g| (g, PACKAGE_GLIMMER))).collect()
}

/// Accepting a quest in a vendor's conversation: the questline's first step, once.
fn accept_quest(s: &mut Snapshot, vendor: u8, a: i16, line: u32, template: &[u8]) -> Result<String, Refusal> {
    use super::starter_quest as q;
    if let Some((instance, step)) = q::held_line(s, line) {
        return Ok(format!("vendor {vendor} interaction {a}: questline {line:#x} already held (step {step}, {instance:#x}); nothing given"));
    }
    if q::is_done(s, line) {
        return Ok(format!("vendor {vendor} interaction {a}: questline {line:#x} is finished; nothing given"));
    }
    let content = match q::line_step(line, 0) {
        Ok(c) => c,
        Err(e) => return Ok(format!("vendor {vendor} interaction {a}: questline {line:#x} not given: {e}")),
    };
    let soid = q::new_step(s, content, template).map_err(|e| Refusal::new(Status::NoRoom, e))?;
    super::bounties::live_order(&mut s.log);
    Ok(format!("vendor {vendor} interaction {a}: questline {line:#x} step 0 ({content}) given as {soid:#x}"))
}

/// What a package gives: `(content, amount)` stacks and gear items (content indices).
#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct Contents {
    pub stacks: Vec<(u16, u32)>,
    pub gear: Vec<u16>,
    pub rules: Vec<&'static str>,
}

fn class_fits(content: u16, class: u32) -> bool {
    super::talents::item_def(content).is_some_and(|d| d.class_type == 3 || d.class_type == class)
}

/// A package's contents for `vendor`'s progression at `rank`, for a character of `class`.
pub fn package_contents(vendor: u8, rank: u32, character: u64, class: u32) -> Contents {
    let t = crate::tables::tables();
    let mut c = Contents::default();
    let Some(v) = t.vendors.get(&vendor) else { return c };
    if let Some(g) = crate::content::item_index(GLIMMER) {
        c.stacks.push((g, PACKAGE_GLIMMER));
        c.rules.push("package.glimmer");
    }
    let package_vendors = crate::vendors::reputation::package_vendors(t, v.progression);
    let faction = package_vendors.iter().filter_map(|i| t.vendors.get(i)).all(|p| !p.name.contains("Vanguard") && !p.name.contains("Crucible"));
    if faction && !package_vendors.is_empty() {
        if let Some(m) = crate::content::item_index(MOTE_OF_LIGHT) {
            c.stacks.push((m, FACTION_PACKAGE_MOTES));
            c.rules.push("package.motes");
        }
    }
    let mut pool: Vec<u16> = package_vendors.iter().flat_map(|&pv| {
        let mut k: Vec<_> = sales().iter().filter(|((sv, _), s)| *sv == pv && s.instanced && GEAR_BUCKETS.contains(&s.bucket)).map(|((_, n), s)| (*n, s.item)).collect();
        k.sort();
        k.into_iter().map(|(_, i)| i)
    }).filter(|i| class_fits(*i, class)).collect();
    pool.dedup();
    if !pool.is_empty() {
        let seed = character ^ (u64::from(v.progression) << 20) ^ u64::from(rank);
        let k = crate::vendors::pick(seed, pool.len(), 1)[0];
        c.gear.push(pool[k]);
        c.rules.push("package.pick");
    }
    c
}

/// Whether `content` is a package opened from the inventory (a "Mystery Bag", or a weapon and ornament bundle).
pub fn is_bag(content: u16) -> bool {
    let t = crate::tables::tables();
    t.bundles.contains_key(&content) || t.packages.get(&content).is_some_and(|p| p.1)
}

/// One thing a package can give: `(content, quantity, instanced)`.
type Prize = (u16, u32, bool);

/// The sale `n` of `vendor` as a prize, if a character of `class` can use it.
fn prize(vendor: u8, n: u16, class: u32) -> Option<Prize> {
    let t = crate::tables::tables();
    let s = sales().get(&(vendor, n))?;
    let fits = t.items.get(&s.item).is_none_or(|i| i.class == 3 || u32::from(i.class) == class);
    fits.then(|| (s.item, t.rules.get(&(vendor, n)).map_or(1, |r| r.quantity), s.instanced))
}

/// What opening the bag `content` gives, from its preview vendor's categories: everything under a
/// "Guaranteed ... (All)" title, and one pick from each other "Guaranteed" list (a "continued" one is the
/// rest of the first list): a Treasure of Ages has two such lists, so it gives two items. A vendor
/// with neither "Guaranteed" nor "Possible" titles (the emote bags) is one list. A sale that is a group ("Armor of Ages") is picked, then one of its own.
/// A weapon and ornament bundle gives both of its items (`bundles.tsv`).
/// "Possible" extras are not given: their odds are unknown. Picks are uniform and seeded
/// (`package.pick`, stand-in: the live servers rolled it). Empty: nothing is guaranteed.
fn bag_contents(content: u16, class: u32, seed: u64) -> Vec<Prize> {
    let t = crate::tables::tables();
    if let Some(&(weapon, ornament)) = t.bundles.get(&content) {
        return vec![(weapon, 1, true), (ornament, 1, false)];
    }
    let Some(&(v, true)) = t.packages.get(&content) else { return Vec::new() };
    let listed: Vec<(u16, &str)> = (0..t.vendors.get(&v).map_or(0, |v| v.sales)).map(|n| (n, t.category_title(v, n))).collect();
    let guaranteed = listed.iter().any(|(_, c)| c.starts_with("Guaranteed"));
    if !guaranteed && listed.iter().any(|(_, c)| c.starts_with("Possible")) {
        return Vec::new();
    }
    let mut out = Vec::new();
    // One entry a list, each its choices; the list of a sale's category.
    let mut lists: Vec<Vec<Vec<Prize>>> = Vec::new();
    let mut list_of = std::collections::HashMap::new();
    for &(n, title) in &listed {
        if guaranteed && !title.starts_with("Guaranteed") {
            continue;
        }
        if title.contains("(All)") {
            out.extend(prize(v, n, class));
            continue;
        }
        let group = sales().get(&(v, n)).and_then(|s| t.packages.get(&s.item));
        let of_this: Vec<Prize> = match group {
            Some(&(g, false)) => (0..t.vendors.get(&g).map_or(0, |g| g.sales)).filter_map(|k| prize(g, k, class)).collect(),
            _ => prize(v, n, class).into_iter().collect(),
        };
        let continues = !guaranteed || title.to_lowercase().contains("(cont");
        let k = *list_of.entry(t.rules.get(&(v, n)).map(|r| r.category)).or_insert_with(|| {
            if lists.is_empty() || !continues {
                lists.push(Vec::new());
            }
            if continues { 0 } else { lists.len() - 1 }
        });
        if !of_this.is_empty() {
            lists[k].push(of_this);
        }
    }
    for (k, choices) in lists.iter().enumerate().filter(|(_, c)| !c.is_empty()) {
        let seed = seed ^ ((k as u64) << 56);
        let list = &choices[crate::vendors::pick(seed, choices.len(), 1)[0]];
        out.push(list[crate::vendors::pick(!seed, list.len(), 1)[0]]);
    }
    out
}

/// Open one of the stack of bags `content`. Nothing is taken unless everything it gives has a
/// place: an `Err` leaves `s` as it was.
pub fn open(s: &mut Snapshot, content: u16, template: &[u8]) -> Result<String, Refusal> {
    let mut after = s.clone();
    let what = open_in(&mut after, content, template)?;
    *s = after;
    Ok(what)
}

fn open_in(s: &mut Snapshot, content: u16, template: &[u8]) -> Result<String, Refusal> {
    let key = format!("investment.opened.{content}");
    let opened = s.attribute(&key).and_then(|x| x.as_u64()).unwrap_or(0);
    let prizes = bag_contents(content, s.class_type, s.character ^ (u64::from(content) << 20) ^ opened);
    if prizes.is_empty() {
        return Err(Refusal::new(Status::NotAvailable, format!("package {content}: nothing is listed as guaranteed")));
    }
    // Taken first: the last of a stack frees the slot its contents may need.
    s.take(content, 1).map_err(|e| Refusal::new(Status::NoFunds, e))?;
    let mut given = Vec::new();
    for (item, quantity, instanced) in prizes {
        if instanced {
            let soid = s.give_instance(item, template.to_vec()).map_err(|e| Refusal::new(Status::NoRoom, e))?;
            given.push(format!("{item} as {soid:#x}"));
        } else {
            let cap = crate::content::item_hash(item).map_or(u32::MAX, crate::rewards::currencies::cap);
            let cap = crate::tables::tables().items.get(&item).map_or(cap, |i| cap.min(i.max_stack));
            let n = s.give(item, quantity, cap).map_err(|e| Refusal::new(Status::NoRoom, e))?;
            if n < quantity {
                return Err(Refusal::new(Status::NoRoom, format!("content {item}: the stack is full")));
            }
            given.push(format!("{n} of {item}"));
        }
    }
    s.set_attribute(&key, json!(opened + 1));
    Ok(format!("package {content} opened: {} [package.pick]", given.join(", ")))
}

fn claimed_key(progression: u32) -> String {
    format!("investment.packages.{progression}")
}

pub fn interact(s: &mut Snapshot, vendor: i8, a: i16, b: i16, sale: i32, template: &[u8]) -> Result<String, Refusal> {
    let t = crate::tables::tables();
    let v = u8::try_from(vendor).ok().and_then(|v| t.vendors.get(&v))
        .ok_or_else(|| Refusal::new(Status::Invalid, format!("no vendor row {vendor}")))?;
    // An answer in a vendor's conversation that sells nothing (the reply's sale flag is 0 in the
    // vendor's definition): the live server acknowledged it. shortcut: a gift it may carry (one did,
    // live) is not given, until the item is known.
    use super::starter_quest as q;
    // A quest step's turn-in; the sale it names is its reward, free whatever its price.
    if b == 0 && q::values_enabled() && q::turn_in_offers(v.index, a, sale) {
        let gifts = match u16::try_from(sale) {
            Ok(n) if !sale_fits(v.index, n, s.class_type) => {
                return Err(Refusal::new(Status::NotAvailable, format!("vendor {} sale {sale} is another class's", v.index)));
            }
            Ok(n) => quest_gifts(v.index, n, s.class_type),
            Err(_) => Vec::new(),
        };
        if let Some(what) = q::turn_in(s, v.index, a, &gifts, template)? {
            return Ok(format!("vendor {} interaction {a}: {what}", v.index));
        }
    }
    if sale == -1 {
        if let Some(&line) = offers().get(&(v.index, a)) {
            // The offer's first reply accepts; any other gives nothing.
            if b != 0 {
                return Ok(format!("vendor {} interaction {a}: questline {line:#x} declined (reply {b}); nothing given", v.index));
            }
            return accept_quest(s, v.index, a, line, template);
        }
        return Ok(format!("vendor {} answer {a}/{b}: no sale", v.index));
    }
    let Ok(sale) = u16::try_from(sale) else {
        return Err(Refusal::new(Status::Invalid, format!("vendor {} interaction {a}/{b} with no sale: its table is open", v.index)));
    };
    let row = sales().get(&(v.index, sale)).ok_or_else(|| Refusal::new(Status::Invalid, format!("vendor {} has no sale {sale}", v.index)))?;
    if !row.costs.is_empty() {
        return Err(Refusal::new(Status::Invalid, format!("vendor {} sale {sale} has a price: a purchase is a 901", v.index)));
    }
    if row.bucket == TEMPORARY && !row.instanced {
        // A package: one a rank of the vendor's progression.
        let name = t.progressions.get(&v.progression).map(|p| p.name.clone())
            .ok_or_else(|| Refusal::new(Status::Invalid, format!("vendor {} has no progression", v.index)))?;
        let rank = s.reputation.get(&name).map_or(0, |r| r.1);
        let claimed = s.attribute(&claimed_key(v.progression)).and_then(|x| x.as_u64()).unwrap_or(0) as u32;
        if rank <= claimed {
            return Err(Refusal::new(Status::NotAvailable, format!("{name}: rank {rank}, {claimed} package(s) claimed")));
        }
        let c = package_contents(v.index, claimed + 1, s.character, s.class_type);
        let mut given = Vec::new();
        for &(content, n) in &c.stacks {
            let cap = crate::content::item_hash(content).map_or(u32::MAX, crate::rewards::currencies::cap);
            let g = s.give(content, n, cap).map_err(|e| Refusal::new(Status::NoRoom, e))?;
            given.push(format!("{g} of {content}"));
        }
        for &content in &c.gear {
            let soid = s.give_instance(content, template.to_vec()).map_err(|e| Refusal::new(Status::NoRoom, e))?;
            given.push(format!("{content} as {soid:#x}"));
        }
        s.set_attribute(&claimed_key(v.progression), json!(claimed + 1));
        return Ok(format!("{name} package {} (rank {rank}, interaction {a}/{b}): {} [{}]", claimed + 1, given.join(", "), c.rules.join(", ")));
    }
    // Any other free sale: its item, at its level (rewards are not held back).
    if let Some(level) = crate::progression::character_level(&s.profile) {
        if let Some(need) = crate::vendors::purchase::short_of_level(t, v.index, sale, row, level) {
            return Err(Refusal::new(Status::NotAvailable, format!("vendor {} sale {sale} requires level {need} (the character is {level})", v.index)));
        }
    }
    let what = if row.instanced {
        format!("{:#x}", s.give_instance(row.item, template.to_vec()).map_err(|e| Refusal::new(Status::NoRoom, e))?)
    } else {
        let cap = crate::content::item_hash(row.item).map_or(u32::MAX, crate::rewards::currencies::cap);
        format!("{}", s.give(row.item, 1, cap).map_err(|e| Refusal::new(Status::NoRoom, e))?)
    };
    Ok(format!("vendor {} sale {sale} (interaction {a}/{b}): item {} ({what}); the turned-in item is open", v.index, row.item))
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::investment::snapshot::tests::snapshot;
    use crate::investment::snapshot::Touch;
    const T: [u8; crate::investment::snapshot::element::BYTES] = [0; crate::investment::snapshot::element::BYTES];

    #[test]
    fn a_quest_turn_in_needs_the_knob_and_the_first_reply() {
        use super::super::starter_quest as q;
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let mut s = snapshot();
        s.class_type = 0;
        s.minted = vec![0xD100_0000_0000_0901, 0xD100_0000_0000_0902];
        q::grant_first(&mut s, &T, true).unwrap();
        let before = s.clone();
        // The knob is off: the answer sells nothing, as before.
        interact(&mut s, 9, 31, 0, -1, &T).unwrap();
        assert_eq!(s, before);
        std::env::set_var(q::VALUES_KNOB, "1");
        interact(&mut s, 9, 31, 1, -1, &T).unwrap();
        assert_eq!(s, before, "another reply");
        let what = interact(&mut s, 9, 31, 0, -1, &T).unwrap();
        std::env::remove_var(q::VALUES_KNOB);
        assert_eq!(q::held(&s, 0).map(|h| h.1), Some(2), "{what}");
    }

/// A free sale from stock is held to its level; a reward hidden from purchase is not.
    #[test]
    fn a_free_sale_is_refused_below_its_level_but_a_reward_is_not() {
        let mut s = snapshot();
        s.minted = vec![0xD100_0000_0000_0901, 0xD100_0000_0000_0902];
        crate::progression::set_progress(&mut s.profile, crate::progression::CHARACTER_LEVEL_INDEX, 0).unwrap();
        let e = interact(&mut s, 42, 0, 0, 149, &T).unwrap_err();
        assert!(e.why.contains("requires level 40"), "{}", e.why);
        interact(&mut s, 9, 0, 0, 121, &T).unwrap();
    }

    fn dead_orbit() -> Snapshot {
        let mut s = snapshot();
        s.class_type = 2;
        let name = crate::tables::tables().progressions[&crate::tables::tables().vendors[&13].progression].name.clone();
        s.reputation.insert(name, (1_500, 1));
        s
    }

    #[test]
    fn the_dead_orbit_package_opens_into_the_inventory() {
        let mut s = dead_orbit();
        let what = interact(&mut s, 13, 5, 0, 114, &[0; 0xB8]).unwrap();
        assert_eq!(s.quantity(crate::content::item_index(GLIMMER).unwrap()), 500, "{what}");
        assert_eq!(s.quantity(crate::content::item_index(MOTE_OF_LIGHT).unwrap()), 4);
        let gear = *s.elements.keys().next().expect("a gear item");
        assert!(matches!(s.locate(gear), Some(super::super::snapshot::Place::Profile { .. })), "the inventory, not the Postmaster");
        assert_ne!(super::super::snapshot::profile_bucket(match s.locate(gear) { Some(super::super::snapshot::Place::Profile { slot, .. }) => slot, _ => 0 }), Some(0x10));
        assert_eq!(s.log, vec![Touch::Account, Touch::Profile, Touch::Item(gear)], "the live order");
        // One package a rank.
        assert_eq!(interact(&mut s, 13, 5, 0, 114, &[0; 0xB8]).unwrap_err().status, Status::NotAvailable);
    }

    #[test]
    fn the_vanguard_package_has_no_motes_and_a_rank_is_needed() {
        let mut s = snapshot();
        assert_eq!(interact(&mut s, 11, 19, 0, 211, &[0; 0xB8]).unwrap_err().status, Status::NotAvailable);
        let t = crate::tables::tables();
        s.reputation.insert(t.progressions[&t.vendors[&11].progression].name.clone(), (2_000, 1));
        interact(&mut s, 11, 19, 0, 211, &[0; 0xB8]).unwrap();
        assert_eq!(s.quantity(crate::content::item_index(MOTE_OF_LIGHT).unwrap()), 0);
        assert_eq!(s.quantity(crate::content::item_index(GLIMMER).unwrap()), 500);
    }

    #[test]
    fn accepting_a_vendor_quest_gives_its_first_step_once() {
        let mut s = snapshot();
        let step = crate::content::item_index(368_163_321).expect("variations on a theme, step 0");
        let line = crate::rewards::tables::tables().quests[&368_163_321].questline;
        let declined = interact(&mut s, 9, 55, 1, -1, &[0; 0xB8]).unwrap();
        assert!(declined.contains("declined") && s.elements.is_empty(), "{declined}");
        let what = interact(&mut s, 9, 55, 0, -1, &[0; 0xB8]).unwrap();
        assert!(what.contains("given as"), "{what}");
        assert!(s.elements.len() == 1 && super::super::starter_quest::line_step(line, 0) == Ok(step), "{what}");
        assert!(super::super::starter_quest::held_line(&s, line).is_some(), "{what}");
        let before = s.log.clone();
        let again = interact(&mut s, 9, 55, 0, -1, &[0; 0xB8]).unwrap();
        assert!(again.contains("already held"), "{again}");
        assert_eq!(s.log, before);
        assert!(interact(&mut s, 9, 500, 0, -1, &[0; 0xB8]).unwrap().contains("no sale"));
    }

    #[test]
    fn every_weapon_bundle_gives_its_exotic_and_its_ornament() {
        let t = crate::tables::tables();
        assert_eq!(t.bundles.len(), 27);
        for (&bundle, &(weapon, ornament)) in &t.bundles {
            let (w, o) = (&t.items[&weapon], &t.items[&ornament]);
            assert!(w.tier == 6 && w.instanced() && GEAR_BUCKETS.contains(&w.bucket), "{bundle}: weapon {weapon}");
            assert!(o.bucket == 0x1d && !o.instanced(), "{bundle}: ornament {ornament}");
            let mut s = snapshot();
            assert_eq!(open(&mut s, bundle, &T).unwrap_err().status, Status::NoFunds, "no bundle held");
            s.give(bundle, 1, 1).unwrap();
            s.minted = vec![0xD100_0000_0000_0901];
            let what = open(&mut s, bundle, &T).unwrap();
            assert_eq!((s.quantity(bundle), s.quantity(ornament)), (0, 1), "{what}");
            assert_eq!(s.content_of(0xD100_0000_0000_0901), Some(weapon), "{what}");
        }
    }

    #[test]
    fn a_treasure_of_ages_gives_an_item_of_each_guaranteed_list_and_takes_one_from_its_stack() {
        const TREASURE: u16 = 7458;
        assert!(is_bag(TREASURE) && !is_bag(7174), "a group inside a bag is not one itself");
        let mut s = snapshot();
        s.class_type = 2;
        assert_eq!(open(&mut s, TREASURE, &T).unwrap_err().status, Status::NoFunds, "an empty stack");
        s.give(TREASURE, 2, 99).unwrap();
        s.minted = vec![0xD100_0000_0000_0901]; // one, as a use reserves
        let prizes = bag_contents(TREASURE, 2, s.character ^ (u64::from(TREASURE) << 20));
        assert_eq!(prizes.len(), 2);
        let had: Vec<u32> = prizes.iter().map(|p| s.quantity(p.0)).collect();
        let what = open(&mut s, TREASURE, &T).unwrap();
        assert_eq!(s.quantity(TREASURE), 1, "{what}");
        for (&(item, quantity, instanced), had) in prizes.iter().zip(had) {
            if instanced {
                assert_eq!(s.content_of(0xD100_0000_0000_0901), Some(item), "{what}");
            } else {
                assert_eq!(s.quantity(item), had + quantity, "{what}");
            }
        }
    }

    #[test]
    fn every_bag_gives_something_or_is_refused_whole() {
        let t = crate::tables::tables();
        for (&bag, _) in t.packages.iter().filter(|(_, p)| p.1) {
            for seed in 0..64 {
                let prizes = bag_contents(bag, seed as u32 % 3, seed);
                // Eva's Festival Treasures lists only "Possible" items.
                assert_eq!(prizes.is_empty(), t.packages[&bag].0 == 98, "bag {bag}");
                for (item, quantity, _) in prizes {
                    assert!(quantity > 0 && crate::content::bucket_of(item).and_then(crate::vendor::bucket).is_some(), "bag {bag}: {item}");
                }
            }
        }
    }

    #[test]
    fn a_continued_list_is_one_pick_and_separate_lists_are_one_each() {
        // Radiant Treasure and Treasures of the Dawning: a list and its continuation. Gifts of the Lost: two lists.
        for (bag, items) in [(6438, 1), (6622, 1), (6533, 2), (7458, 2), (4855, 1), (6396, 5)] {
            for seed in 0..64 {
                assert_eq!(bag_contents(bag, 1, seed).len(), items, "bag {bag}");
            }
        }
    }

    #[test]
    fn a_bag_with_no_room_for_its_contents_is_refused() {
        // Sparrow Toolkit: one of five instanced Sparrows (bucket 0x0d).
        let mut s = snapshot();
        s.give(5333, 1, 99).unwrap();
        let (_, count, _) = crate::vendor::bucket(0x0d).unwrap();
        for k in 0..count {
            s.minted = vec![0xD100_0000_0000_0A00 + u64::from(k)];
            s.give_instance(bag_contents(5333, 0, 0)[0].0, T.to_vec()).unwrap();
        }
        s.minted = vec![0xD100_0000_0000_0B00];
        let before = s.clone();
        assert_eq!(open(&mut s, 5333, &T).unwrap_err().status, Status::NoRoom);
        assert_eq!(s, before);
    }

    #[test]
    fn a_full_prize_stack_refuses_and_takes_nothing() {
        const TREASURE: u16 = 7458;
        let mut s = snapshot();
        s.class_type = 0;
        let (opened, item) = (0..2000u64)
            .find_map(|n| {
                let p = bag_contents(TREASURE, 0, s.character ^ (u64::from(TREASURE) << 20) ^ n)[0];
                (!p.2).then_some((n, p.0))
            })
            .expect("a stacked prize");
        s.set_attribute(&format!("investment.opened.{TREASURE}"), json!(opened));
        s.give(TREASURE, 1, 99).unwrap();
        let max = crate::tables::tables().items[&item].max_stack;
        s.give(item, max, max).unwrap();
        let before = s.clone();
        assert_eq!(open(&mut s, TREASURE, &T).unwrap_err().status, Status::NoRoom);
        assert_eq!(s, before);
    }

    #[test]
    fn a_titan_gets_no_hunter_item_from_a_group() {
        let classes = |class: u32| -> std::collections::BTreeSet<u8> {
            let t = crate::tables::tables();
            (0..3000).flat_map(|seed| bag_contents(7458, class, seed)).filter_map(|p| t.items.get(&p.0).map(|i| i.class)).collect()
        };
        assert_eq!(classes(0).into_iter().collect::<Vec<_>>(), [0, 3], "Titan and any-class only");
        assert!(classes(1).contains(&1), "a Hunter does get Hunter items");
    }

    #[test]
    fn a_turn_in_gives_its_sale_and_unknown_selectors_are_refused() {
        let mut s = snapshot();
        interact(&mut s, 25, 2, 0, 242, &[0; 0xB8]).unwrap();
        assert_eq!(s.quantity(4563), 1);
        let before = s.log.clone();
        interact(&mut s, 22, 20, 0, -1, &[0; 0xB8]).expect("an answer without a sale is acknowledged");
        assert_eq!(s.log, before, "and changes nothing");
        assert_eq!(interact(&mut s, 22, 20, 0, -2, &[0; 0xB8]).unwrap_err().status, Status::Invalid);
        assert_eq!(interact(&mut s, 25, 0, 0, 374, &[0; 0xB8]).unwrap_err().status, Status::Invalid, "a priced sale is a 901");
    }
}
