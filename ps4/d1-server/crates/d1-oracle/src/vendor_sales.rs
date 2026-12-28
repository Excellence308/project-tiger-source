// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! ⭐ The **vendor sale table**: what each vendor sells and what it costs, read from content.
//!
//! A purchase arrives as investment 901 (`0x80801777` = `{u8 vendor, i16 sale, u64}`), and the
//! client names nothing else: the server has to know which item sale `N` of vendor `V` is and what
//! it costs. That is content, so it is generated here from the owned packages, like
//! [`crate::item_index`]:
//!
//! ```text
//! d1-oracle vendor-sales write     # capture-rig/builds/<build>/vendor-sales.tsv
//! ```
//!
//! # Layout `[C]` content · `[O]` live (sense69, 30 Oct 2026)
//!
//! - The vendor table (tag [`VENDOR_TABLE_TAG`]): `u64 count @+0x20`, then `count` rows of 24 bytes
//!   from `+0x30`: `{u32 vendor hash @+0; u32 vendor definition tag @+0x10}`. The row index is the
//!   901 request's vendor (row 6 = the Guardian Outfitter, vendor hash `0x080760B4`).
//! - A vendor definition: the sale list `{u64 count @+0x28; u64 rel @+0x30}` → list header
//!   (`{u64 count, u32 class}`) at `0x30 + rel`, elements `0x70` bytes from header `+0x10`. The
//!   element index is the 901 request's sale index.
//! - The level the item is sold at: `i32 @+0x28` (0 = the item's own). The vendor screen builds its
//!   preview from it (`0x277530` -> `0x26E3D0`, level at `0x2706D0`), with the definition's own curve offset.
//! - A sale element: the item's content index `u16 @+0x3C`; the cost list `{u64 count @+0x18;
//!   u64 rel @+0x20}` → header at `+0x20 + rel`, cost elements 8 bytes from header `+0x10`:
//!   `{u32 quantity @+0; u16 content index @+4}` (a two-cost sale of Xûr's: 30 of 872 and 25 of 6189).
//!
//! Measured: the Outfitter's sale 23 is Command (content 840) for 570 Glimmer (content 869), and
//! sale 24 Crypto Shift (841) for 570. Those are the two purchases the client sent as
//! `{6, 23, …}` and `{6, 24, …}`. The vendor screen's price check (`0x26D6E0`, called at `0xA23FA7`)
//! reads the cost's content index from the same record (`+0xC` from the record the client holds).
//!
//! # Buckets
//!
//! Where an item is kept is its definition's own bucket ordinal, **`+0x88`**, and `+0x8B` set means
//! an instanced item (an instance object with its own SOID). The client's price check uses the same
//! byte (`0x26D6E0` with bucket `0xFF`), and the packaged definition carries it at the same offset as
//! the live one (Glimmer `0x1F`, the Command emblem `0x19` + instanced, the Khvostov `0x02`). The
//! table records both for every item and cost, so a server applying a purchase needs no packages.

use crate::error::{OracleError, Result};

/// The vendor table's content tag (`investment_globals` vendor lookup `0x58AB80`).
pub const VENDOR_TABLE_TAG: u32 = 0x80A5_FFCF;
/// Row stride of the vendor table.
pub const VENDOR_ROW: usize = 24;
/// Stride of a sale element.
pub const SALE_ELEMENT: usize = 0x70;
/// Stride of a cost element.
pub const COST_ELEMENT: usize = 8;
/// Default output, relative to the d1preservation tree.
pub const DEFAULT_PATH: &str = "capture-rig/builds/later-56578/vendor-sales.tsv";

/// One row of the vendor table.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Vendor {
    pub index: usize,
    pub hash: u32,
    pub tag: u32,
}

/// One item a vendor sells.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Sale {
    pub index: usize,
    pub content_index: u16,
    /// The level it is sold at (`+0x28`); 0 = the item's own.
    pub item_level: u32,
    /// `(content index, quantity)` of each cost.
    pub costs: Vec<(u16, u32)>,
}

/// An item definition's storage: bucket ordinal (`+0x88`) and instanced flag (`+0x8B`).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Storage {
    pub bucket: u8,
    pub instanced: bool,
}

/// Read [`Storage`] from a definition entry.
pub fn parse_storage(def: &[u8]) -> Result<Storage> {
    let b = def.get(0x8B).ok_or_else(|| {
        OracleError::Shape(format!("an item definition of {} bytes has no +0x8B", def.len()))
    })?;
    Ok(Storage { bucket: def[0x88], instanced: *b != 0 })
}

pub(crate) fn u64_at(b: &[u8], o: usize) -> Result<u64> {
    b.get(o..o + 8)
        .map(|s| u64::from_le_bytes(s.try_into().unwrap()))
        .ok_or_else(|| OracleError::Shape(format!("read past the end at {o:#x} ({} bytes)", b.len())))
}

pub(crate) fn u32_at(b: &[u8], o: usize) -> Result<u32> {
    b.get(o..o + 4)
        .map(|s| u32::from_le_bytes(s.try_into().unwrap()))
        .ok_or_else(|| OracleError::Shape(format!("read past the end at {o:#x} ({} bytes)", b.len())))
}

pub(crate) fn u16_at(b: &[u8], o: usize) -> Result<u16> {
    b.get(o..o + 2)
        .map(|s| u16::from_le_bytes(s.try_into().unwrap()))
        .ok_or_else(|| OracleError::Shape(format!("read past the end at {o:#x} ({} bytes)", b.len())))
}

/// `{u64 count @field; u64 rel @field+8}` → (count, first element offset). The list header sits at
/// `field + 8 + rel` and carries the same count; elements start 0x10 after it.
pub(crate) fn list(b: &[u8], field: usize) -> Result<(usize, usize)> {
    let count = u64_at(b, field)? as usize;
    if count == 0 {
        return Ok((0, 0));
    }
    let rel = u64_at(b, field + 8)? as i64;
    let header = (field + 8).checked_add_signed(isize::try_from(rel).map_err(|_| {
        OracleError::Shape("list displacement overflows".into())
    })?).ok_or_else(|| OracleError::Shape("list header escapes the entry".into()))?;
    let again = u64_at(b, header)? as usize;
    if again != count {
        return Err(OracleError::Shape(format!(
            "list at {field:#x}: count {count} but its header at {header:#x} says {again}"
        )));
    }
    Ok((count, header + 0x10))
}

/// Parse the vendor table entry.
pub fn parse_vendor_table(b: &[u8]) -> Result<Vec<Vendor>> {
    let count = u64_at(b, 0x20)? as usize;
    if 0x30 + count * VENDOR_ROW > b.len() {
        return Err(OracleError::Shape(format!("{count} vendor rows do not fit in {} bytes", b.len())));
    }
    (0..count)
        .map(|i| {
            let r = 0x30 + i * VENDOR_ROW;
            Ok(Vendor { index: i, hash: u32_at(b, r)?, tag: u32_at(b, r + 0x10)? })
        })
        .collect()
}

/// Parse one vendor definition's sale list.
pub fn parse_vendor(b: &[u8]) -> Result<Vec<Sale>> {
    let (count, first) = list(b, 0x28)?;
    (0..count)
        .map(|i| {
            let e = first + i * SALE_ELEMENT;
            let content_index = u16_at(b, e + 0x3C)?;
            let (n, c0) = list(b, e + 0x18)?;
            let costs = (0..n)
                .map(|k| {
                    let c = c0 + k * COST_ELEMENT;
                    Ok((u16_at(b, c + 4)?, u32_at(b, c)?))
                })
                .collect::<Result<Vec<_>>>()?;
            Ok(Sale { index: i, content_index, item_level: u32_at(b, e + 0x28)?, costs })
        })
        .collect()
}

/// The storage of every content index the sales name (items and costs), from their definitions.
pub fn read_storage(
    content: &mut crate::oodle::Content,
    index: &crate::item_index::IndexTable,
    vendors: &[(Vendor, Vec<Sale>)],
) -> Result<std::collections::BTreeMap<u16, Storage>> {
    let mut wanted = std::collections::BTreeSet::new();
    for (_, sales) in vendors {
        for s in sales {
            wanted.insert(s.content_index);
            wanted.extend(s.costs.iter().map(|(c, _)| *c));
        }
    }
    let mut out = std::collections::BTreeMap::new();
    for ci in wanted {
        let Some((_, tag)) = index.by_index(ci) else { continue };
        let (_, _, _, def) = content.entry_bytes_for_tag(tag)?;
        out.insert(ci, parse_storage(&def)?);
    }
    Ok(out)
}

/// Read every vendor's sales out of the packages.
pub fn read(content: &mut crate::oodle::Content) -> Result<Vec<(Vendor, Vec<Sale>)>> {
    let (_, _, _, table) = content.entry_bytes_for_tag(VENDOR_TABLE_TAG)?;
    let mut out = Vec::new();
    for v in parse_vendor_table(&table)? {
        if v.tag == 0 || v.tag == 0xFFFF_FFFF {
            out.push((v, Vec::new()));
            continue;
        }
        let (_, _, _, def) = content.entry_bytes_for_tag(v.tag)?;
        let sales = parse_vendor(&def).map_err(|e| {
            OracleError::Shape(format!("vendor {} (tag {:#010x}): {e}", v.index, v.tag))
        })?;
        out.push((v, sales));
    }
    Ok(out)
}

/// The TSV: one row per sale, `vendor sale vendor_hash content_index bucket instanced costs`, costs as
/// `content:quantity:bucket` joined with `,` (`-` for none), then `item_level`. A bucket the table could not read is `-`.
pub fn render_tsv(
    vendors: &[(Vendor, Vec<Sale>)],
    storage: &std::collections::BTreeMap<u16, Storage>,
    generator: &str,
) -> String {
    let bucket = |ci: u16| storage.get(&ci).map(|s| format!("{:#04x}", s.bucket)).unwrap_or_else(|| "-".into());
    let mut s = String::new();
    s.push_str("# vendor sales: what each vendor's sale N is and costs. The 901 request names {vendor, sale}.
");
    s.push_str("# bucket = the item definition's +0x88 (where it is kept); instanced = +0x8B.
");
    s.push_str("# item_level = the level the item is sold at (sale +0x28; 0 = the item's own).
");
    s.push_str(&format!("# GENERATED by {generator} - do not hand-edit.
"));
    s.push_str("vendor	sale	vendor_hash	content_index	bucket	instanced	costs	item_level
");
    for (v, sales) in vendors {
        for sale in sales {
            let costs = if sale.costs.is_empty() {
                "-".to_string()
            } else {
                sale.costs.iter().map(|(c, q)| format!("{c}:{q}:{}", bucket(*c))).collect::<Vec<_>>().join(",")
            };
            let instanced = storage.get(&sale.content_index).map(|s| if s.instanced { "1" } else { "0" }).unwrap_or("-");
            s.push_str(&format!(
                "{}	{}	{:#010x}	{}	{}	{}	{}	{}
",
                v.index, sale.index, v.hash, sale.content_index, bucket(sale.content_index), instanced, costs, sale.item_level
            ));
        }
    }
    s
}

/// Stride of an interaction row (vendor definition `+0x38`, class `0x80801977`).
pub const INTERACTION: usize = 0x28;
/// The investment globals' tag: quest tables `{u32 item hash, u32 quest id}` in the lists at `+0x08`
/// and `+0x18` (build 56578: 184 and 190 rows).
pub const GLOBALS_TAG: u32 = 0x80A5_FFCE;

/// The quest an interaction offers: sale `-1` and condition tokens `{u32 op, i32 arg}` that START
/// with `(10, Q) (11, 0) (8, -1)` (quest Q's state is 0, not started). Later quest tokens are
/// prerequisites.
pub fn offered_quest(tokens: &[(u32, i32)], sale: i32) -> Option<u32> {
    match (sale, tokens) {
        (-1, [(10, q), (11, 0), (8, -1), ..]) => u32::try_from(*q).ok(),
        _ => None,
    }
}

/// One vendor definition's interactions: `(condition tokens `{op, arg}`, sale)`, by index.
fn parse_interactions(b: &[u8]) -> Result<Vec<(Vec<(u32, i32)>, i32)>> {
    let (count, first) = list(b, 0x38)?;
    (0..count)
        .map(|a| {
            let e = first + a * INTERACTION;
            let (n, t0) = list(b, e)?;
            let tokens = (0..n)
                .map(|k| Ok((u32_at(b, t0 + k * 8)?, u32_at(b, t0 + k * 8 + 4)? as i32)))
                .collect::<Result<Vec<_>>>()?;
            Ok((tokens, u32_at(b, e + 0x20)? as i32))
        })
        .collect()
}

/// One vendor definition's offers: `(interaction index, quest id)`.
pub fn parse_offers(b: &[u8]) -> Result<Vec<(usize, u32)>> {
    Ok(parse_interactions(b)?
        .iter()
        .enumerate()
        .filter_map(|(a, (tokens, sale))| offered_quest(tokens, *sale).map(|q| (a, q)))
        .collect())
}

/// The quest step an interaction turns in: condition tokens that START with
/// `(10, Q) (11, 100 * (step + 1)) (8, -1)`, not negated (`(2, 0)`): unlock value `Q`, the
/// questline's, is at that step. Returns `(Q, step)`. A group of sales it carries is the step's reward.
pub fn turned_in_step(tokens: &[(u32, i32)]) -> Option<(u32, u32)> {
    match tokens {
        [(10, q), (11, v), (8, -1), rest @ ..] if *v >= 100 && *v % 100 == 0 && rest.first() != Some(&(2, 0)) => {
            Some((u32::try_from(*q).ok()?, *v as u32 / 100 - 1))
        }
        _ => None,
    }
}

/// The terms of a condition that is one conjunction, in order: `v<index>=<n>` (`(10, index)
/// (11, n) (8, -1)`), `f<index>` (`(1, index)`), `!f<index>` (`(2, 0)` after it), joined by
/// `(4, -1)`. `None`: any other token or shape.
pub fn condition_terms(tokens: &[(u32, i32)]) -> Option<Vec<String>> {
    let mut stack: Vec<Vec<String>> = Vec::new();
    let mut rest = tokens;
    while !rest.is_empty() {
        rest = match rest {
            [(10, i), (11, n), (8, -1), tail @ ..] => {
                stack.push(vec![format!("v{i}={n}")]);
                tail
            }
            [(1, f), tail @ ..] => {
                stack.push(vec![format!("f{f}")]);
                tail
            }
            [(2, 0), tail @ ..] => {
                let term = stack.last_mut().filter(|t| t.len() == 1 && t[0].starts_with('f'))?;
                term[0].insert(0, '!');
                tail
            }
            [(4, -1), tail @ ..] => {
                let top = stack.pop()?;
                stack.last_mut()?.extend(top);
                tail
            }
            _ => return None,
        };
    }
    stack.pop().filter(|_| stack.is_empty())
}

/// What a turn-in needs beyond its step: the other terms (`-` for none), or `?` and the raw tokens
/// when the condition cannot be decoded (the server refuses those).
pub fn other_conditions(tokens: &[(u32, i32)]) -> String {
    match condition_terms(tokens) {
        Some(terms) if terms.len() == 1 => "-".into(),
        Some(terms) => terms[1..].join(","),
        None => format!("?{}", tokens.iter().map(|(op, arg)| format!("{op}:{arg}")).collect::<Vec<_>>().join(";")),
    }
}

/// One vendor definition's turn-ins: `(interaction index, quest id, step, other conditions, sales)`.
/// The interaction names a group of sales (`+0x48` of a sale), -1 none; the player takes one of them.
pub fn parse_turn_ins(b: &[u8]) -> Result<Vec<(usize, u32, u32, String, Vec<usize>)>> {
    let (count, first) = list(b, 0x28)?;
    let groups = (0..count).map(|i| Ok(u32_at(b, first + i * SALE_ELEMENT + 0x48)? as i32)).collect::<Result<Vec<_>>>()?;
    let of = |group: i32| (0..count).filter(|i| group >= 0 && groups[*i] == group).collect();
    Ok(parse_interactions(b)?
        .iter()
        .enumerate()
        .filter_map(|(a, (tokens, sale))| turned_in_step(tokens).map(|(q, step)| (a, q, step, other_conditions(tokens), of(*sale))))
        .collect())
}

/// The globals' quest id -> questline item hash, from both tables.
pub fn parse_quest_hashes(g: &[u8]) -> Result<std::collections::BTreeMap<u32, u32>> {
    let mut out = std::collections::BTreeMap::new();
    for field in [0x08, 0x18] {
        let (n, first) = list(g, field)?;
        for i in 0..n {
            out.insert(u32_at(g, first + i * 8 + 4)?, u32_at(g, first + i * 8)?);
        }
    }
    Ok(out)
}

/// What the vendors and the globals say about quests.
pub struct Quests {
    /// `(vendor, interaction, questline hash)` for every offer whose quest has a hash.
    pub offers: Vec<(usize, usize, u32)>,
    /// `(questline hash, unlock value index, profile slot)`: the quest id is the index the conditions
    /// read, the slot its row in the globals' second table (the character's values).
    pub lines: Vec<(u32, u32, Option<usize>)>,
    /// `(vendor, interaction, questline hash, step, other conditions, sales)` for every turn-in of a
    /// quest with a hash.
    pub turn_ins: Vec<(usize, usize, u32, u32, String, Vec<usize>)>,
}

pub fn read_quests(content: &mut crate::oodle::Content) -> Result<Quests> {
    let (_, _, _, g) = content.entry_bytes_for_tag(GLOBALS_TAG)?;
    let hashes = parse_quest_hashes(&g)?;
    let (_, _, _, table) = content.entry_bytes_for_tag(VENDOR_TABLE_TAG)?;
    let (n, first) = list(&g, 0x18)?;
    let slots = (0..n).map(|i| u32_at(&g, first + i * 8 + 4)).collect::<Result<Vec<_>>>()?;
    let mut lines: Vec<(u32, u32, Option<usize>)> = hashes.iter().map(|(q, h)| (*h, *q, slots.iter().position(|s| s == q))).collect();
    lines.sort_unstable();
    let (mut offers, mut turn_ins) = (Vec::new(), Vec::new());
    for v in parse_vendor_table(&table)? {
        if v.tag == 0 || v.tag == 0xFFFF_FFFF {
            continue;
        }
        let (_, _, _, def) = content.entry_bytes_for_tag(v.tag)?;
        let shape = |e: OracleError| OracleError::Shape(format!("vendor {} (tag {:#010x}) interactions: {e}", v.index, v.tag));
        let found = parse_offers(&def).map_err(shape)?;
        offers.extend(found.into_iter().filter_map(|(a, q)| hashes.get(&q).map(|h| (v.index, a, *h))));
        let found = parse_turn_ins(&def).map_err(shape)?;
        turn_ins.extend(found.into_iter().filter_map(|(a, q, step, c, sale)| hashes.get(&q).map(|h| (v.index, a, *h, step, c, sale))));
    }
    Ok(Quests { offers, lines, turn_ins })
}

/// The questlines TSV: `questline_hash value_index profile_slot`.
pub fn render_quest_lines_tsv(rows: &[(u32, u32, Option<usize>)], generator: &str) -> String {
    let mut s = String::from(
        "# questlines: value_index is the unlock value the vendors' conditions read for the line (100 * (step + 1) at a step).\n\
         # questline_hash = the questline item's hash (the key of rewards/tables/quests.tsv).\n\
         # profile_slot = where the character's profile keeps that value: s32 at +0x5DC0 + 4 * slot (0x28C095 reads it); `-` = not a character's.\n",
    );
    s.push_str(&format!("# GENERATED by {generator} - do not hand-edit.\n"));
    s.push_str("questline_hash\tvalue_index\tprofile_slot\n");
    for (h, v, slot) in rows {
        s.push_str(&format!("{h:#010x}\t{v}\t{}\n", slot.map_or("-".into(), |s| s.to_string())));
    }
    s
}

/// The turn-ins TSV: `vendor interaction questline_hash step conditions sales`.
pub fn render_turn_ins_tsv(rows: &[(usize, usize, u32, u32, String, Vec<usize>)], generator: &str) -> String {
    let mut s = String::from(
        "# quest turn-ins: an interaction (904 `a`) whose conditions start with the line's unlock value = 100 * (step + 1).\n\
         # step is 0-based, by that value; five lines skip a number, so the step held is the one of the objective the next condition names (unlock value of the line + 1 + objective).\n\
         # conditions: what else must hold, `v<index>=<n>` an unlock value, `f<index>` / `!f<index>` an unlock flag; `-` none, `?...` undecoded.\n\
         # sales = the vendor's sales the interaction offers with it, one of them taken (vendor-sales.tsv); `-` none.\n",
    );
    s.push_str(&format!("# GENERATED by {generator} - do not hand-edit.\n"));
    s.push_str("vendor\tinteraction\tquestline_hash\tstep\tconditions\tsales\n");
    for (v, a, h, step, conditions, sales) in rows {
        let sales = if sales.is_empty() { "-".into() } else { sales.iter().map(usize::to_string).collect::<Vec<_>>().join(",") };
        s.push_str(&format!("{v}\t{a}\t{h:#010x}\t{step}\t{conditions}\t{sales}\n"));
    }
    s
}

/// The quests TSV: `vendor interaction questline_hash`, one row per offering interaction.
pub fn render_quests_tsv(rows: &[(usize, usize, u32)], generator: &str) -> String {
    let mut s = String::from(
        "# vendor quest offers: an interaction (904 `a`) with sale -1 whose conditions start with quest Q's state = 0.\n\
         # questline_hash = the questline item's hash (the key of rewards/tables/quests.tsv).\n",
    );
    s.push_str(&format!("# GENERATED by {generator} - do not hand-edit.\n"));
    s.push_str("vendor\tinteraction\tquestline_hash\n");
    for (v, a, h) in rows {
        s.push_str(&format!("{v}\t{a}\t{h:#010x}\n"));
    }
    s
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_turn_in_is_an_interaction_at_a_step_of_the_line() {
        assert_eq!(turned_in_step(&[(10, 795), (11, 200), (8, -1), (10, 797), (11, 0), (8, -1), (4, -1)]), Some((795, 1)));
        assert_eq!(turned_in_step(&[(10, 795), (11, 0), (8, -1)]), None, "an offer");
        assert_eq!(turned_in_step(&[(10, 795), (11, 200), (8, -1), (2, 0)]), None, "not at that step");
        assert_eq!(turned_in_step(&[(10, 795), (11, 150), (8, -1)]), None);
    }

    #[test]
    fn a_turn_ins_other_conditions_are_all_kept() {
        let starter = [(10, 795), (11, 200), (8, -1), (10, 797), (11, 0), (8, -1), (1, 7604), (2, 0), (4, -1), (4, -1)];
        assert_eq!(other_conditions(&starter), "v797=0,!f7604");
        assert_eq!(other_conditions(&[(10, 795), (11, 200), (8, -1)]), "-");
        assert_eq!(other_conditions(&[(10, 795), (11, 200), (8, -1), (1, 5), (3, -1)]), "?10:795;11:200;8:-1;1:5;3:-1");
    }

    /// A vendor definition with two interactions: the first offers quest 7 (tokens start with
    /// (10,7)(11,0)(8,-1)), the second only has quest 9 as a prerequisite (state 1) and a sale.
    #[test]
    fn an_offer_starts_with_state_zero_and_a_prerequisite_is_not_one() {
        let mut b = vec![0u8; 0x400];
        let put64 = |b: &mut Vec<u8>, o: usize, v: u64| b[o..o + 8].copy_from_slice(&v.to_le_bytes());
        put64(&mut b, 0x38, 2);
        put64(&mut b, 0x40, 0x100 - 0x40);
        put64(&mut b, 0x100, 2);
        let toks: [&[(u32, i32)]; 2] = [&[(10, 7), (11, 0), (8, -1), (10, 9), (11, 1), (21, 0), (8, -1)], &[(10, 9), (11, 1), (21, 0), (8, -1)]];
        for (i, t) in toks.iter().enumerate() {
            let e = 0x110 + i * INTERACTION;
            let at = 0x200 + i * 0x80;
            put64(&mut b, e, t.len() as u64);
            put64(&mut b, e + 8, (at - (e + 8)) as u64);
            put64(&mut b, at, t.len() as u64);
            for (k, (op, arg)) in t.iter().enumerate() {
                b[at + 0x10 + k * 8..at + 0x14 + k * 8].copy_from_slice(&op.to_le_bytes());
                b[at + 0x14 + k * 8..at + 0x18 + k * 8].copy_from_slice(&arg.to_le_bytes());
            }
            b[e + 0x20..e + 0x24].copy_from_slice(&(-1i32).to_le_bytes());
        }
        assert_eq!(parse_offers(&b).unwrap(), vec![(0, 7)]);
        assert_eq!(offered_quest(&[(10, 7), (11, 0), (8, -1)], 5), None, "a sale is not an offer");
    }

    /// A synthetic vendor definition with the measured layout: two sales, the second with two costs.
    fn synthetic_vendor() -> Vec<u8> {
        let mut b = vec![0u8; 0x400];
        let put64 = |b: &mut Vec<u8>, o: usize, v: u64| b[o..o + 8].copy_from_slice(&v.to_le_bytes());
        // sale list: count 2 @0x28, rel @0x30 -> header at 0x100
        put64(&mut b, 0x28, 2);
        put64(&mut b, 0x30, 0x100 - 0x30);
        put64(&mut b, 0x100, 2);
        let first = 0x110;
        let costs_at = [0x300usize, 0x340];
        let ncost = [1u64, 2];
        for i in 0..2 {
            let e = first + i * SALE_ELEMENT;
            b[e + 0x3C..e + 0x3E].copy_from_slice(&(840u16 + i as u16).to_le_bytes());
            b[e + 0x28..e + 0x2C].copy_from_slice(&(4u32 + 2 * i as u32).to_le_bytes());
            put64(&mut b, e + 0x18, ncost[i]);
            put64(&mut b, e + 0x20, (costs_at[i] - (e + 0x20)) as u64);
            put64(&mut b, costs_at[i], ncost[i]);
            for k in 0..ncost[i] as usize {
                let c = costs_at[i] + 0x10 + k * COST_ELEMENT;
                b[c..c + 4].copy_from_slice(&(570u32 + k as u32).to_le_bytes());
                b[c + 4..c + 6].copy_from_slice(&(869u16 + k as u16).to_le_bytes());
            }
        }
        b
    }

    #[test]
    fn a_vendor_definition_parses_to_its_sales_and_costs() {
        let sales = parse_vendor(&synthetic_vendor()).unwrap();
        assert_eq!(sales.len(), 2);
        assert_eq!(sales[0], Sale { index: 0, content_index: 840, item_level: 4, costs: vec![(869, 570)] });
        assert_eq!(sales[1].content_index, 841);
        assert_eq!(sales[1].costs, vec![(869, 570), (870, 571)]);
    }

    #[test]
    fn a_header_that_disagrees_with_its_count_is_refused() {
        let mut b = synthetic_vendor();
        b[0x100..0x108].copy_from_slice(&3u64.to_le_bytes());
        assert!(parse_vendor(&b).is_err());
    }

    #[test]
    fn the_tsv_names_vendor_sale_item_buckets_and_costs() {
        let v = Vendor { index: 6, hash: 0x0807_60B4, tag: 0x80A6_61E9 };
        let s = vec![Sale { index: 23, content_index: 840, item_level: 6, costs: vec![(869, 570)] }];
        let mut st = std::collections::BTreeMap::new();
        st.insert(840, Storage { bucket: 0x19, instanced: true });
        st.insert(869, Storage { bucket: 0x1F, instanced: false });
        let t = render_tsv(&[(v, s)], &st, "test");
        assert!(t.contains("6\t23\t0x080760b4\t840\t0x19\t1\t869:570:0x1f\t6\n"), "{t}");
    }

    #[test]
    fn storage_is_definition_bytes_0x88_and_0x8b() {
        let mut d = vec![0u8; 0x90];
        d[0x88] = 0x19;
        d[0x8B] = 1;
        assert_eq!(parse_storage(&d).unwrap(), Storage { bucket: 0x19, instanced: true });
        assert!(parse_storage(&d[..0x8B]).is_err());
    }
}
