// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! `D1_CUSTOM_ITEMS`: items a player put together (`lab/item-maker`). `1`: `custom-items.json` in the player store's folder;
//! anything else is the file. Unset, or without a file, nothing changes. The items are a mod the player switches on: they
//! count only while the file says `"on": true`.
//!
//! The file says, for single items by their instance id, what the two loadout objects (the peer view `0x808017FD` and the
//! character object) say differently from what the item's own definition gives: the model, the colours, more perks, other
//! numbers in the weapon's stat table, more options for an ability, and which of the game's sparrows a sparrow is. A shader's
//! colours go on through the armour it is worn over (`player_store::dye_armour_with_shader`). All of it lies in fields the
//! server fills for every item anyway, so the client is told nothing it does not know: a perk is one of the game's own perk
//! numbers, a model one of its art arrangements. The item itself (its element, its talent grid, what its page shows) stays as it is.
//!
//! ```json
//! {"on": true, "items": {"0xd10000000001003a": {"model": 1229, "dyes": [[5, 310], [6, 311]], "perks": [436, 436], "stats": {"4": 100},
//!            "character_perks": [104], "options": [[1234567, 3]]},
//!                        "0xd10000000001003b": {"object": 207, "dyes": [[14, 3956]]}}}
//! ```
//!
//! The file is read again when it changes. One that does not read is reported and nothing in it counts. An item with a model,
//! dye or weapon stat that the game's own item tables do not have is reported and left out ([`Known`]): other players receive them.

use std::collections::{BTreeMap, BTreeSet};
use std::path::{Path, PathBuf};
use std::sync::{Mutex, OnceLock};
use std::time::SystemTime;

use serde_json::Value;

use crate::perks::{ABILITY_SLOTS, EVERY_ABILITY_OPTIONS, NO_ABILITY, NO_SET};

/// The entries of the character's perk table and of each weapon's; a free one holds [`NO_PERK`].
pub const CHARACTER_PERKS: usize = 32;
pub const WEAPON_PERKS: usize = 16;
const NO_PERK: u16 = 256;
/// Peer view: ability rows (68 bytes each: the row's number, then 16 option hashes), the options that count for every
/// ability, the character's perks and the three weapons' (`player_store::apply_derived_perks`).
const ROWS_AT: usize = 0x40;
const ROW_BYTES: usize = 68;
const ROW_OPTIONS: usize = 16;
const EVERY_ABILITY_AT: usize = 0x194;
const CHARACTER_PERKS_AT: usize = 0x798;
const WEAPON_PERKS_AT: usize = 0x7D8;
/// The first equipped entry that is a weapon (primary, special, heavy).
const FIRST_WEAPON: usize = 6;
const ENTRY_BYTES: usize = 64;

/// What one item says differently. An empty one changes nothing.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Custom {
    /// The art arrangement (the 3D model), entry `+0x0C`.
    pub model: Option<u16>,
    /// A sparrow's object record, entry `+0x0A`: its body and the way it drives.
    pub object: Option<u16>,
    /// `(channel, dye)`: replaces the item's own dye of that channel, or is added.
    pub dyes: Vec<(u8, u16)>,
    /// Perks that count while this weapon is the one in hand. The same one twice stands there twice.
    pub perks: Vec<u16>,
    /// Perks that count while the item is worn, as an armour piece's do.
    pub character_perks: Vec<u16>,
    /// `(option hash, ability row)`: how exotic armour changes an ability; row `0xFF` is every ability.
    pub options: Vec<(u32, u8)>,
    /// Weapon stat key -> value, over the item's own.
    pub stats: BTreeMap<u8, u32>,
}

/// The numbers the game's own item tables hold (`player_store::known_item_numbers`).
#[derive(Debug, Default)]
pub struct Known {
    pub models: BTreeSet<u16>,
    pub channels: BTreeSet<u8>,
    pub dyes: BTreeSet<u16>,
    /// Weapon stat key -> the largest value any gun has.
    pub stats: BTreeMap<u8, u32>,
}

impl Known {
    /// What of `c` no item of the game has. Perks are not looked at: no table of the game's perk numbers is committed.
    fn wrong(&self, c: &Custom) -> Option<String> {
        if let Some(m) = c.model.filter(|m| !self.models.contains(m)) {
            return Some(format!("no model {m}"));
        }
        if let Some((ch, d)) = c.dyes.iter().find(|(ch, d)| !self.channels.contains(ch) || !self.dyes.contains(d)) {
            return Some(format!("no dye {d} on channel {ch}"));
        }
        let over = c.stats.iter().find(|(k, v)| self.stats.get(k).is_none_or(|most| *v > most));
        over.map(|(k, v)| format!("no weapon has {v} in stat {k}"))
    }

    fn keep(&self, items: &mut BTreeMap<u64, Custom>) {
        items.retain(|id, c| match self.wrong(c) {
            Some(why) => {
                tracing::warn!("      ⛔ custom items: {id:#x} is left out: {why}");
                false
            }
            None => true,
        });
    }
}

/// Where the parts of a loadout object lie that depend on which of the two it is.
#[derive(Clone, Copy)]
pub struct Places {
    /// The equipment list.
    pub equipment: usize,
    /// The three weapon stat tables.
    pub weapon_stats: [usize; 3],
    /// How much further on everything lies than in the peer view.
    pub shift: usize,
}

fn list<T>(item: &Value, key: &str, most: usize, read: impl Fn(&Value) -> Option<T>) -> anyhow::Result<Vec<T>> {
    let Some(v) = item.get(key).filter(|v| !v.is_null()) else { return Ok(Vec::new()) };
    let all = v.as_array().ok_or_else(|| anyhow::anyhow!("{key} is not a list"))?;
    anyhow::ensure!(all.len() <= most, "{key} has {} entries, {most} is the most", all.len());
    all.iter().map(|x| read(x).ok_or_else(|| anyhow::anyhow!("{key}: {x} is not one"))).collect()
}

fn number<T: TryFrom<u64>>(v: &Value) -> Option<T> {
    T::try_from(v.as_u64()?).ok()
}

fn pair<A: TryFrom<u64>, B: TryFrom<u64>>(v: &Value) -> Option<(A, B)> {
    match v.as_array()?.as_slice() {
        [a, b] => Some((number(a)?, number(b)?)),
        _ => None,
    }
}

fn parse_item(v: &Value) -> anyhow::Result<Custom> {
    let mut stats = BTreeMap::new();
    if let Some(all) = v.get("stats").filter(|s| !s.is_null()) {
        for (k, n) in all.as_object().ok_or_else(|| anyhow::anyhow!("stats is not an object"))? {
            let key = k.parse::<u8>().ok().filter(|k| *k != 0xFF).ok_or_else(|| anyhow::anyhow!("stats: {k:?} is not a stat"))?;
            stats.insert(key, number(n).ok_or_else(|| anyhow::anyhow!("stats: {n} is not a value"))?);
        }
    }
    let perk = |x: &Value| number::<u16>(x).filter(|p| *p != NO_PERK);
    let one = |key: &str| v.get(key).filter(|m| !m.is_null()).map(|m| number(m).ok_or_else(|| anyhow::anyhow!("{key}: {m} is not one"))).transpose();
    Ok(Custom {
        model: one("model")?,
        object: one("object")?,
        dyes: list(v, "dyes", 6, pair)?,
        perks: list(v, "perks", WEAPON_PERKS, perk)?,
        character_perks: list(v, "character_perks", CHARACTER_PERKS, perk)?,
        options: list(v, "options", ROW_OPTIONS, pair)?,
        stats,
    })
}

/// The items of the file's text, by instance id; none while it is not switched on (`"on": true`). A mistake is an error either way.
pub fn parse(text: &str) -> anyhow::Result<BTreeMap<u64, Custom>> {
    let v: Value = serde_json::from_str(text.trim_start_matches('\u{feff}'))?;
    let items = v["items"].as_object().ok_or_else(|| anyhow::anyhow!("no \"items\""))?;
    let items: BTreeMap<u64, Custom> = items
        .iter()
        .map(|(id, item)| {
            let soid = id.strip_prefix("0x").and_then(|h| u64::from_str_radix(h, 16).ok()).filter(|s| *s != 0);
            let soid = soid.ok_or_else(|| anyhow::anyhow!("{id:?} is not an instance id (0x...)"))?;
            Ok((soid, parse_item(item).map_err(|e| anyhow::anyhow!("{id}: {e:#}"))?))
        })
        .collect::<anyhow::Result<_>>()?;
    Ok(if v["on"] == true { items } else { BTreeMap::new() })
}

fn read(path: &Path) -> anyhow::Result<BTreeMap<u64, Custom>> {
    match std::fs::read_to_string(path) {
        Ok(text) => parse(&text),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(BTreeMap::new()),
        Err(e) => Err(e.into()),
    }
}

/// The file the knob names; `store` gives the player store's folder.
fn file(knob: Option<&str>, store: impl Fn() -> Option<PathBuf>) -> Option<PathBuf> {
    match knob.map(str::trim) {
        None | Some("" | "0") => None,
        Some("1") => store().map(|d| d.join("custom-items.json")),
        Some(path) => Some(PathBuf::from(path)),
    }
}

/// The file of `D1_CUSTOM_ITEMS`, there or not.
fn named() -> Option<PathBuf> {
    file(std::env::var("D1_CUSTOM_ITEMS").ok().as_deref(), || crate::player_store::Config::from_env().map(|c| c.dir))
}

/// Whether there is such a file: without one, nothing is done differently.
pub fn in_use() -> bool {
    named().is_some_and(|p| p.is_file())
}

/// The items of `D1_CUSTOM_ITEMS` as the file has them now; none when it is not set.
pub fn current() -> BTreeMap<u64, Custom> {
    type Kept = Option<(PathBuf, Option<(SystemTime, u64)>, BTreeMap<u64, Custom>)>;
    static KEPT: OnceLock<Mutex<Kept>> = OnceLock::new();
    let Some(path) = named() else {
        return BTreeMap::new();
    };
    let stamp = std::fs::metadata(&path).ok().and_then(|m| Some((m.modified().ok()?, m.len())));
    let mut kept = KEPT.get_or_init(Default::default).lock().unwrap_or_else(|e| e.into_inner());
    if let Some((p, s, items)) = kept.as_ref() {
        if *p == path && *s == stamp {
            return items.clone();
        }
    }
    let mut items = read(&path).unwrap_or_else(|e| {
        tracing::warn!("      ⛔ custom items: {} is not used ({e:#})", path.display());
        BTreeMap::new()
    });
    if !items.is_empty() {
        crate::player_store::known_item_numbers().keep(&mut items);
    }
    *kept = Some((path, stamp, items.clone()));
    items
}

fn u16_at(b: &[u8], at: usize) -> u16 {
    u16::from_le_bytes([b[at], b[at + 1]])
}

/// Put `more` into the free places of a perk table; what does not fit is left out. Returns how many went in.
fn add_perks(table: &mut [u8], more: &[u16]) -> usize {
    let mut free = (0..table.len() / 2).filter(|k| u16_at(table, 2 * k) == NO_PERK).collect::<Vec<_>>().into_iter();
    let mut n = 0;
    for p in more {
        let Some(k) = free.next() else { break };
        table[2 * k..2 * k + 2].copy_from_slice(&p.to_le_bytes());
        n += 1;
    }
    n
}

/// Put option hashes into the free places (0 or the hash of nothing) of an option list.
fn add_options(list: &mut [u8], more: impl Iterator<Item = u32>) {
    let mut at = 0;
    for option in more {
        while at + 4 <= list.len() && ![0, NO_SET].contains(&u32::from_le_bytes(list[at..at + 4].try_into().unwrap())) {
            at += 4;
        }
        if at + 4 > list.len() {
            return;
        }
        list[at..at + 4].copy_from_slice(&option.to_le_bytes());
    }
}

fn write_dyes(entry: &mut [u8], dyes: &[(u8, u16)]) {
    let own = (0..6).map(|k| (entry[0x28 + 4 * k], u16_at(entry, 0x2A + 4 * k))).filter(|d| d.0 != 0xFF);
    let mut all: Vec<(u8, u16)> = own.map(|(ch, d)| (ch, dyes.iter().find(|x| x.0 == ch).map_or(d, |x| x.1))).collect();
    all.extend(dyes.iter().filter(|d| !all.iter().any(|o| o.0 == d.0)).copied().collect::<Vec<_>>());
    crate::player_store::write_entry_dyes(entry, &all);
}

/// Write what the worn items of `items` say into one loadout object. `fresh`: its perk tables and ability rows were just made
/// anew from the items' own grids. Only then are perks and options added, or every call would add them once more.
/// Returns one line for each item that had something to say.
pub fn apply(items: &BTreeMap<u64, Custom>, obj: &mut [u8], places: Places, fresh: bool) -> Vec<String> {
    let mut notes = Vec::new();
    let end = places.weapon_stats[2] + 16 * 8;
    if items.is_empty() || obj.len() < end || obj.len() < places.equipment + 20 * ENTRY_BYTES {
        return notes;
    }
    for index in 0..20 {
        let at = places.equipment + ENTRY_BYTES * index;
        let soid = u64::from_le_bytes(obj[at..at + 8].try_into().unwrap());
        let Some(c) = (soid != 0).then(|| items.get(&soid)).flatten() else { continue };
        let entry = &mut obj[at..at + ENTRY_BYTES];
        if let Some(m) = c.model {
            entry[0x0C..0x0E].copy_from_slice(&m.to_le_bytes());
        }
        // Only on the sparrow's own place, and only an object some sparrow of the game has.
        if let Some(o) = c.object.filter(|o| index == crate::player_store::VEHICLE_ENTRY && crate::player_store::is_vehicle_object(*o)) {
            entry[0x0A..0x0C].copy_from_slice(&o.to_le_bytes());
        }
        if !c.dyes.is_empty() {
            write_dyes(entry, &c.dyes);
        }
        let weapon = index.checked_sub(FIRST_WEAPON).filter(|w| *w < 3);
        let mut added = 0;
        if let Some(w) = weapon {
            let table = &mut obj[places.weapon_stats[w]..places.weapon_stats[w] + 16 * 8];
            for (key, value) in &c.stats {
                let row = table.chunks_exact(8).position(|r| r[0] == *key).or_else(|| table.chunks_exact(8).position(|r| r[0] == 0xFF));
                if let Some(r) = row {
                    table[8 * r..8 * r + 8].copy_from_slice(&[*key, 0, 0, 0, 0, 0, 0, 0]);
                    table[8 * r + 4..8 * r + 8].copy_from_slice(&value.to_le_bytes());
                }
            }
            if fresh {
                let t = WEAPON_PERKS_AT + places.shift + 2 * WEAPON_PERKS * w;
                added += add_perks(&mut obj[t..t + 2 * WEAPON_PERKS], &c.perks);
            }
        }
        if fresh {
            let t = CHARACTER_PERKS_AT + places.shift;
            added += add_perks(&mut obj[t..t + 2 * CHARACTER_PERKS], &c.character_perks);
            for s in 0..ABILITY_SLOTS {
                let r = ROWS_AT + places.shift + ROW_BYTES * s;
                let row = obj[r];
                let mine = c.options.iter().filter(|o| row != NO_ABILITY && o.1 == row).map(|o| o.0);
                add_options(&mut obj[r + 4..r + 4 + 4 * ROW_OPTIONS], mine);
            }
            let e = EVERY_ABILITY_AT + places.shift;
            add_options(&mut obj[e..e + 4 * EVERY_ABILITY_OPTIONS], c.options.iter().filter(|o| o.1 == NO_ABILITY).map(|o| o.0));
        }
        notes.push(format!("entry {index}: custom item {soid:#x}, {added} perks added"));
    }
    notes
}

#[cfg(test)]
mod tests {
    use super::*;

    const PEER: Places = Places { equipment: 0x218, weapon_stats: [0x8B8, 0x938, 0x9B8], shift: 0 };
    const CHARACTER: Places = Places { equipment: 0x250, weapon_stats: [0x8F0, 0x970, 0x9F0], shift: 0x38 };

    /// A loadout object with item 0x10 in entry 7 (special) and 0x20 in entry 1, one perk in each table, two ability rows.
    fn object(p: Places) -> Vec<u8> {
        let mut o = vec![0u8; 0xB00];
        for k in 0..CHARACTER_PERKS + 3 * WEAPON_PERKS {
            o[CHARACTER_PERKS_AT + p.shift + 2 * k..][..2].copy_from_slice(&NO_PERK.to_le_bytes());
        }
        o[CHARACTER_PERKS_AT + p.shift..][..2].copy_from_slice(&7u16.to_le_bytes());
        o[WEAPON_PERKS_AT + p.shift + 32..][..2].copy_from_slice(&8u16.to_le_bytes());
        for t in p.weapon_stats {
            o[t..t + 128].chunks_exact_mut(8).for_each(|r| r[0] = 0xFF);
        }
        o[p.weapon_stats[1]] = 4;
        o[p.weapon_stats[1] + 4] = 50;
        for s in 0..ABILITY_SLOTS {
            o[ROWS_AT + p.shift + ROW_BYTES * s] = [3, 5, NO_ABILITY, NO_ABILITY, NO_ABILITY][s];
        }
        o[ROWS_AT + p.shift + 4..][..4].copy_from_slice(&99u32.to_le_bytes());
        for (index, soid) in [(7usize, 0x10u64), (1, 0x20)] {
            let at = p.equipment + 64 * index;
            crate::player_store::write_equipment_entry(&mut o[at..at + 64], soid, 1, 2, 3);
            crate::player_store::write_entry_dyes(&mut o[at..at + 64], &[(5, 50), (6, 60)]);
        }
        o
    }

    fn perks(o: &[u8], at: usize, n: usize) -> Vec<u16> {
        (0..n).map(|k| u16_at(o, at + 2 * k)).filter(|p| *p != NO_PERK).collect()
    }

    const FILE: &str = r#"{"on": true, "items": {
        "0x10": {"model": 1229, "dyes": [[6, 61], [7, 70]], "perks": [436, 436], "stats": {"4": 100, "9": 1}},
        "0x20": {"character_perks": [104], "options": [[11, 3], [11, 3], [12, 255], [13, 9]], "stats": {"4": 1}}}}"#;

    #[test]
    fn both_objects_say_what_the_item_says() {
        let items = parse(FILE).unwrap();
        for p in [PEER, CHARACTER] {
            let mut o = object(p);
            let notes = apply(&items, &mut o, p, true);
            assert_eq!(notes.len(), 2);
            let gun = &o[p.equipment + 64 * 7..][..64];
            assert_eq!((u16_at(gun, 8), u16_at(gun, 10), u16_at(gun, 12)), (1, 2, 1229), "the item and its object stay, the model is the other one");
            assert_eq!((gun[0x28], u16_at(gun, 0x2A), gun[0x2C], u16_at(gun, 0x2E), gun[0x30], u16_at(gun, 0x32), gun[0x34]), (5, 50, 6, 61, 7, 70, 0xFF));
            assert_eq!(perks(&o, WEAPON_PERKS_AT + p.shift + 32, 16), [8, 436, 436], "behind its own, and twice when asked for twice");
            assert_eq!(perks(&o, WEAPON_PERKS_AT + p.shift, 16), Vec::<u16>::new(), "the other weapons have none of it");
            assert_eq!(perks(&o, CHARACTER_PERKS_AT + p.shift, 32), [7, 104]);
            let t = &o[p.weapon_stats[1]..][..128];
            assert_eq!((t[0], t[4], t[8], t[12], t[16]), (4, 100, 9, 1, 0xFF));
            assert!(o[p.weapon_stats[0]..][..128].chunks_exact(8).all(|r| r[0] == 0xFF), "an armour piece has no weapon stats");
            let words = |at: usize, n: usize| (0..n).map(|k| u32::from_le_bytes(o[at + 4 * k..][..4].try_into().unwrap())).collect::<Vec<_>>();
            assert_eq!(words(ROWS_AT + p.shift + 4, 4), [99, 11, 11, 0]);
            assert_eq!(words(ROWS_AT + p.shift + ROW_BYTES + 4, 2), [0, 0]);
            assert_eq!(words(EVERY_ABILITY_AT + p.shift, 2), [12, 0]);
        }
    }

    #[test]
    fn a_sparrow_rides_like_another_and_nothing_else_does() {
        let sparrow = crate::player_store::VEHICLE_ENTRY;
        for p in [PEER, CHARACTER] {
            let at = p.equipment + 64 * sparrow;
            let ride = |object: u16, instance: &str| {
                let mut o = object_with_sparrow(p);
                let text = format!(r#"{{"on": true, "items": {{"{instance}": {{"object": {object}, "dyes": [[14, 9]], "character_perks": [55]}}}}}}"#);
                apply(&parse(&text).unwrap(), &mut o, p, true);
                o
            };
            let o = ride(53, "0x30");
            assert_eq!((u16_at(&o, at + 8), u16_at(&o, at + 10), u16_at(&o, at + 12)), (2011, 53, 0xFFFF));
            assert_eq!((o[at + 0x28], u16_at(&o, at + 0x2A), o[at + 0x2C]), (14, 9, 0xFF));
            assert_eq!(perks(&o, CHARACTER_PERKS_AT + p.shift, 32), [7, 55]);
            for no_vehicle in [0, 1, 0xFFFF] {
                assert_eq!(u16_at(&ride(no_vehicle, "0x30"), at + 10), 52, "{no_vehicle}: its own stays");
            }
            let gun = ride(53, "0x10");
            assert_eq!(u16_at(&gun, p.equipment + 64 * 7 + 10), 2, "a gun keeps its object");
        }
    }

    fn object_with_sparrow(p: Places) -> Vec<u8> {
        let mut o = object(p);
        let at = p.equipment + 64 * crate::player_store::VEHICLE_ENTRY;
        crate::player_store::write_equipment_entry(&mut o[at..at + 64], 0x30, 2011, 52, 0xFFFF);
        crate::player_store::write_entry_dyes(&mut o[at..at + 64], &[(14, 3956)]);
        o
    }

    #[test]
    fn perks_are_added_to_new_tables_only() {
        let items = parse(FILE).unwrap();
        let mut o = object(PEER);
        apply(&items, &mut o, PEER, true);
        let once = o.clone();
        apply(&items, &mut o, PEER, false);
        assert_eq!(o, once, "a second time over the same tables changes nothing");
    }

    #[test]
    fn a_full_table_takes_no_more() {
        let items = parse(&format!(r#"{{"on": true, "items": {{"0x10": {{"perks": {:?}}}}}}}"#, vec![5; 16])).unwrap();
        let mut o = object(PEER);
        apply(&items, &mut o, PEER, true);
        assert_eq!(perks(&o, WEAPON_PERKS_AT + 32, 16).len(), 16);
        assert_eq!(perks(&o, WEAPON_PERKS_AT + 64, 16), Vec::<u16>::new(), "the next weapon's table is not touched");
    }

    #[test]
    fn no_items_and_other_items_change_nothing() {
        let o = object(PEER);
        for items in [BTreeMap::new(), parse(r#"{"on": true, "items": {"0x99": {"model": 1}}}"#).unwrap()] {
            let mut n = o.clone();
            assert!(apply(&items, &mut n, PEER, true).is_empty());
            assert_eq!(n, o);
        }
        let mut short = vec![0u8; 100];
        assert!(apply(&parse(FILE).unwrap(), &mut short, PEER, true).is_empty());
    }

    #[test]
    fn a_file_with_a_mistake_says_where() {
        for (text, says) in [
            ("[]", "items"),
            (r#"{"items": {"16": {}}}"#, "instance id"),
            (r#"{"items": {"0x1": {"perks": [256]}}}"#, "0x1: perks"),
            (r#"{"items": {"0x1": {"perks": [70000]}}}"#, "perks"),
            (r#"{"items": {"0x1": {"perks": [1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1]}}}"#, "16 is the most"),
            (r#"{"items": {"0x1": {"dyes": [[5]]}}}"#, "dyes"),
            (r#"{"items": {"0x1": {"object": 70000}}}"#, "object"),
            (r#"{"items": {"0x1": {"stats": {"255": 1}}}}"#, "stats"),
        ] {
            let e = format!("{:#}", parse(text).unwrap_err());
            assert!(e.contains(says), "{text}: {e}");
        }
        assert_eq!(parse(r#"{"on": true, "items": {"0x1": {}}}"#).unwrap()[&1], Custom::default());
    }

    #[test]
    fn only_a_file_switched_on_counts() {
        for switch in ["", r#""on": false,"#, r#""on": 1,"#, r#""on": "true","#, r#""on": null,"#] {
            let text = format!(r#"{{{switch} "items": {{"0x1": {{"model": 9}}}}}}"#);
            assert!(parse(&text).unwrap().is_empty(), "{text}");
        }
        assert_eq!(parse(r#"{"on": true, "items": {"0x1": {"model": 9}}}"#).unwrap()[&1].model, Some(9));
    }

    #[test]
    fn a_number_the_game_does_not_have_leaves_the_item_out() {
        let known = crate::player_store::known_item_numbers();
        let model = *known.models.iter().next().expect("the committed art table");
        let (ch, dye) = (*known.channels.iter().next().unwrap(), *known.dyes.iter().next().unwrap());
        let (&stat, &most) = known.stats.iter().next().unwrap();
        assert!(!known.models.contains(&0xFFFF) && !known.dyes.contains(&0xFFFF));
        let text = format!(
            r#"{{"on": true, "items": {{"0x1": {{"model": {model}, "dyes": [[{ch}, {dye}]], "stats": {{"{stat}": {most}}}}},
                "0x2": {{"model": 65535}}, "0x3": {{"dyes": [[{ch}, 65535]]}}, "0x4": {{"dyes": [[254, {dye}]]}},
                "0x5": {{"stats": {{"{stat}": {}}}}}, "0x6": {{"stats": {{"254": 1}}}}}}}}"#,
            most + 1
        );
        let mut items = parse(&text).unwrap();
        known.keep(&mut items);
        assert_eq!(items.keys().copied().collect::<Vec<_>>(), [1]);
    }

    #[test]
    fn the_knob_names_the_file() {
        let store = || Some(PathBuf::from("store"));
        for off in [None, Some(""), Some("0"), Some(" 0 ")] {
            assert_eq!(file(off, store), None);
        }
        assert_eq!(file(Some("1"), store), Some(PathBuf::from("store").join("custom-items.json")));
        assert_eq!(file(Some("1"), || None), None, "no store, no items");
        assert_eq!(file(Some("mine.json"), store), Some(PathBuf::from("mine.json")));
    }

    #[test]
    fn the_file_is_read_again_when_it_changes() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let path = std::env::temp_dir().join(crate::vendor::unique_name("d1-custom-items"));
        std::env::set_var("D1_CUSTOM_ITEMS", &path);
        assert!(current().is_empty(), "no file yet");
        assert!(!in_use(), "the knob alone changes nothing");
        std::fs::write(&path, r#"{"on": true, "items": {"0x10": {}, "0x20": {}}}"#).unwrap();
        assert!(in_use());
        assert_eq!(current().len(), 2);
        // another length than before: two writes within one tick of the system clock have the same time
        std::fs::write(&path, r#"{"on": true, "items": {"0x30": {"perks": [9, 10]}}}"#).unwrap();
        assert_eq!(current()[&0x30].perks, [9, 10]);
        std::fs::write(&path, "not json").unwrap();
        assert!(current().is_empty());
        std::env::remove_var("D1_CUSTOM_ITEMS");
        assert!(current().is_empty());
        let _ = std::fs::remove_file(&path);
    }
}
