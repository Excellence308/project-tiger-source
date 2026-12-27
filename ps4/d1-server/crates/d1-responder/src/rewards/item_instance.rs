// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Item instances: what the server knows about one item it made (its Light, rolled perks, armour
//! stats, XP and grid), and how much of that it can write into the client's own item element.
//!
//! The client's element is `0x80801732` (184 bytes; ps4/design/items-and-gear.md section 2). The
//! fields a server fills, with their status:
//!
//! | Offset | Field | Written from |
//! |---|---|---|
//! | `+0x00` u64 | instance SOID | [`ItemInstance::id`] |
//! | `+0x18` i32 | item level | [`ClientIndex::level_for_primary`] (the client's level curves; open) |
//! | `+0x24` u16 | content index | [`ClientIndex::content_index`] (56578's item table) |
//! | `+0x38` u32 | progression points (XP) | the grid's XP |
//! | `+0x44` u16 | progression ordinal, `0xFFFF` none | [`ClientIndex::progression_ordinal`] |
//! | `+0x58` u16 | talent grid index, `0xFFFF` none | [`ClientIndex::grid_index`] |
//! | `+0x5A` 36 B | node states | the grid's active nodes (encoding below) |
//! | `+0x7E` 8 B | roll bytes | the grid's rolls, at the index each rolled node names (`item.node_state`) |
//! | `+0x98` 8 x u32 | stat values, by the definition's stat-list position | [`ClientIndex::stat_position`] |
//!
//! Node-state bytes (`+0x5A`) are the encoding `investment/talents.rs` reads from the client's own
//! readers (`0x284E10`, `0x285050`, `0x2827a0`): 0 inactive, a fixed node's byte counts its
//! activated steps. A rolled node is one of two kinds ([`NodeRoll`](super::tables::NodeRoll)): an
//! option node shows `byte % options` of its `+0x7E` byte and is active as exactly 1; an active
//! multi-step node's byte is its step + 1. Decoded from those readers, never seen on a served item,
//! so `item.node_state` stays a placeholder.
//!
//! The indices are 56578 table positions, not manifest hashes, so they come from the caller (the
//! responder builds them from `ps4/fixtures/56578/items` and the content tables). Until
//! a resolver answers, the field is left as the template has it and named in the result.
//!
//! Evidence needed to finish it: the node-state byte layout (a served instance with one node
//! toggled, read back from the client), the per-item level inverse (the global curves from tag
//! `0x80A5E244` are now in `items/stat-curves.json`, but offsets/rank/talents still matter), and
//! the order of a definition's stat list at `def+0x68`.

use anyhow::{bail, Result};

use super::store::InstanceId;
use super::talent_grid::GridState;
use super::tables::tables;
use super::Rng;

#[derive(Debug, Clone, PartialEq, Eq, serde::Serialize, serde::Deserialize)]
pub struct ItemInstance {
    pub id: InstanceId,
    pub item_hash: u32,
    /// Attack or Defense: the item's Light. 0 for items without a primary stat.
    pub primary: u32,
    pub quantity: u32,
    pub grid: Option<GridState>,
    /// Rolled armour stats: `(stat hash, value)`.
    pub stats: Vec<(u32, u32)>,
}

impl ItemInstance {
    /// Make a new instance of `item_hash` at `light`: the Light clamped to the item's own range,
    /// random perks rolled (`grid.random_roll`), armour stats rolled within their manifest range
    /// (`item.stat_roll`).
    pub fn roll(id: InstanceId, item_hash: u32, light: u32, rng: &mut Rng) -> Result<ItemInstance> {
        let Some(def) = tables().items.get(&item_hash) else { bail!("item {item_hash} is not in the manifest table") };
        if !def.instanced {
            bail!("item {item_hash} is not instanced");
        }
        let primary = if def.primary_stat == 0 {
            0
        } else if def.primary_max > 0 {
            light.clamp(def.primary_min, def.primary_max)
        } else {
            light.max(def.primary_min)
        };
        let grid = if def.talent_grid != 0 { Some(GridState::new(def.talent_grid, rng)?) } else { None };
        let stats = def.rolled_stats.iter().map(|(h, lo, hi)| (*h, rng.range(*lo, *hi))).collect();
        Ok(ItemInstance { id, item_hash, primary, quantity: 1, grid, stats })
    }
}

/// 56578 table positions the element needs. Every method may answer `None` (not known yet).
pub trait ClientIndex {
    fn content_index(&self, item_hash: u32) -> Option<u16>;
    fn progression_ordinal(&self, progression_hash: u32) -> Option<u16>;
    fn grid_index(&self, grid_hash: u32) -> Option<u16>;
    /// The element level (`+0x18`) whose curve gives `primary` for this item.
    fn level_for_primary(&self, item_hash: u32, primary: u32) -> Option<i32>;
    /// The position of `stat_hash` in the item definition's stat list (`def+0x68`), 0..8.
    fn stat_position(&self, item_hash: u32, stat_hash: u32) -> Option<usize>;
    /// Whether a level from [`level_for_primary`](Self::level_for_primary) is a curve-0 level with
    /// no quality offset, so the element's curve offset (`+0x20`) is written 0 with it.
    fn zero_curve_offset(&self) -> bool {
        false
    }
}

/// The committed 56578 item, progression and talent-grid indices. Item-specific curve offsets
/// and rolled-stat positions still need their own resolver; missing answers remain open.
pub struct ExportedIndex;
impl ClientIndex for ExportedIndex {
    fn content_index(&self, hash:u32) -> Option<u16> { crate::content::item_index(hash) }
    fn progression_ordinal(&self, hash:u32) -> Option<u16> { crate::content::progression_index(hash) }
    fn grid_index(&self, hash:u32) -> Option<u16> { crate::content::grid_index(hash) }
    // The global curves alone cannot invert an item's explicit base, quality offset,
    // progression rank and talent contributions. Keep the unresolved field visible.
    fn level_for_primary(&self, _:u32, _:u32) -> Option<i32> { None }
    fn stat_position(&self, _:u32, _:u32) -> Option<usize> { None }
}

pub const ELEMENT_BYTES: usize = 0xB8;
const NONE16: u16 = 0xFFFF;
use crate::investment::snapshot::element::{NODE_STATES, NODE_STATE_COUNT, STEPS};
const ELEMENT_TAG: u32 = 0x8080_1732;

/// Write `inst` into a copy of `template` (a decoded `0x80801732` element). Returns the element
/// and the fields left as the template had them because the resolver could not answer.
/// The content index is required: without it the element would name the wrong item, silently.
pub fn write_element(template: &[u8], inst: &ItemInstance, index: &dyn ClientIndex) -> Result<(Vec<u8>, Vec<&'static str>)> {
    if template.len() != ELEMENT_BYTES {
        bail!("item element template is {} bytes, expected {ELEMENT_BYTES}", template.len());
    }
    let Some(content) = index.content_index(inst.item_hash) else {
        bail!("no 56578 content index for item {}", inst.item_hash);
    };
    let mut e = template.to_vec();
    let mut open = Vec::new();
    e[0x00..0x08].copy_from_slice(&inst.id.to_le_bytes());
    e[0x24..0x26].copy_from_slice(&content.to_le_bytes());
    match index.level_for_primary(inst.item_hash, inst.primary) {
        Some(level) => {
            e[0x18..0x1C].copy_from_slice(&level.to_le_bytes());
            if index.zero_curve_offset() {
                e[0x20..0x22].copy_from_slice(&0i16.to_le_bytes());
            }
        }
        None if inst.primary > 0 => open.push("level (+0x18)"),
        None => {}
    }
    // D1_ITEM_LEVEL_CAP (off by default): a dropped item is held to the cap.
    crate::investment::snapshot::element::cap_item_level(&mut e);
    let (xp, ordinal, grid) = match &inst.grid {
        None => (0, Some(NONE16), Some(NONE16)),
        Some(g) => {
            let gd = tables().grids.get(&g.grid);
            let ord = gd.and_then(|gd| index.progression_ordinal(gd.progression));
            (g.xp, ord, index.grid_index(g.grid))
        }
    };
    e[0x38..0x3C].copy_from_slice(&xp.to_le_bytes());
    match ordinal {
        Some(o) => e[0x44..0x46].copy_from_slice(&o.to_le_bytes()),
        None => open.push("progression ordinal (+0x44)"),
    }
    match grid {
        Some(gi) => e[0x58..0x5A].copy_from_slice(&gi.to_le_bytes()),
        None => open.push("talent grid index (+0x58)"),
    }
    if let Some(g) = &inst.grid {
        write_grid(&mut e, g);
    }
    for (stat, value) in &inst.stats {
        match index.stat_position(inst.item_hash, *stat).filter(|p| *p < 8) {
            Some(p) => e[0x98 + 4 * p..0x9C + 4 * p].copy_from_slice(&value.to_le_bytes()),
            None => {
                if !open.contains(&"stat values (+0x98)") {
                    open.push("stat values (+0x98)");
                }
            }
        }
    }
    Ok((e, open))
}

/// The grid's node states (`+0x5A`) and the roll bytes its nodes name (`+0x7E`).
fn write_grid(element: &mut [u8], grid: &GridState) {
    let Some(def) = tables().grids.get(&grid.grid) else { return };
    for n in &def.nodes {
        let i = usize::from(n.index);
        if let Some(s) = grid.nodes.get(i).filter(|_| i < NODE_STATE_COUNT) {
            element[NODE_STATES + i] = if s.active { n.state_byte(s.step) } else { 0 };
        }
        if let Some(b) = n.roll.and_then(|r| r.byte) {
            element[STEPS + usize::from(b)] = grid.bytes[usize::from(b)];
        }
    }
}

/// An item stored with its grid, made before the server lit them: its unlit `lit_from_start` nodes
/// are lit, and a weapon with no damage node active gets one, seeded by the instance. Anything else
/// is left alone.
fn repair_grid(element: &mut [u8]) -> Result<bool> {
    let content = u16::from_le_bytes([element[0x24], element[0x25]]);
    let Some(grid_hash) = crate::content::item_hash(content).and_then(|h| tables().items.get(&h)).map(|d| d.talent_grid) else { return Ok(false) };
    let Some(def) = tables().grids.get(&grid_hash) else { return Ok(false) };
    let grid_index = u16::from_le_bytes([element[0x58], element[0x59]]);
    if ExportedIndex.grid_index(grid_hash) != Some(grid_index) {
        return Ok(false);
    }
    let mut lit = false;
    for n in def.nodes.iter().filter(|n| n.lit_from_start && usize::from(n.index) < NODE_STATE_COUNT) {
        let at = NODE_STATES + usize::from(n.index);
        if element[at] == 0 {
            element[at] = n.state_byte(0);
            lit = true;
        }
    }
    let mut damage = def.nodes.iter().filter(|n| n.damage).map(|n| NODE_STATES + usize::from(n.index)).peekable();
    if damage.peek().is_none() || damage.any(|at| element.get(at) != Some(&0)) {
        return Ok(lit);
    }
    let grid = GridState::new(grid_hash, &mut Rng::new(u64::from_le_bytes(element[0..8].try_into()?)))?;
    for n in def.nodes.iter().filter(|n| n.damage) {
        let i = usize::from(n.index);
        let Some(s) = grid.nodes.get(i).filter(|s| s.active && i < NODE_STATE_COUNT) else { continue };
        element[NODE_STATES + i] = n.state_byte(s.step);
        // An option node takes its element from its roll byte: rolled here unless another node shares
        // it (that node's perk is one the player already sees).
        if let Some(b) = n.roll.filter(|r| r.option).and_then(|r| r.byte) {
            if def.nodes.iter().filter(|m| m.roll.is_some_and(|r| r.byte == Some(b))).count() == 1 {
                element[STEPS + usize::from(b)] = grid.bytes[usize::from(b)];
            }
        }
    }
    Ok(true)
}

/// A quest-step item's element (family 4/3 `0x80801732`): `template` with the SOID (`+0x00`), the
/// content index (`+0x24`) and "no talent grid" (`+0x58` = `0xFFFF`). The Level (`+0x18`), the
/// equip minimum (`+0x1C`) and the progression ordinal (`+0x44`) stay as the template has them
/// (⚠ whether a quest item needs a real ordinal at `+0x44` is open). Only quest steps use it:
/// [`write_element`] stays the one writer of every other item kind.
pub fn quest_step_element(template: &[u8], soid: u64, content: u16) -> Result<Vec<u8>> {
    if template.len() != ELEMENT_BYTES {
        bail!("item element template is {} bytes, expected {ELEMENT_BYTES}", template.len());
    }
    let mut e = template.to_vec();
    e[0x00..0x08].copy_from_slice(&soid.to_le_bytes());
    e[0x24..0x26].copy_from_slice(&content.to_le_bytes());
    e[0x58..0x5A].copy_from_slice(&NONE16.to_le_bytes());
    Ok(e)
}

/// Fill the talent grid of an element that says "no grid" (`+0x58` = `0xFFFF`) when the item's
/// definition has one: the fields [`write_element`] writes for a granted item (grid index,
/// progression ordinal, XP 0), plus the node states of a new instance at XP 0 (every `autoUnlocks`
/// node available at its level and the damage node, active) and its roll bytes. A weapon that
/// has its grid only gets the unlit nodes it should come with ([`repair_grid`]). `element` is a decoded `0x80801732` image.
/// Returns `None` and leaves `element` untouched when there is nothing to do or the fill cannot be
/// complete (unknown content, item already has a grid, no grid in the definition, the grid or its
/// index missing, an active node past the 36 node-state bytes); else the fields still open.
pub fn fill_absent_grid(element: &mut [u8], index: &dyn ClientIndex) -> Result<Option<Vec<&'static str>>> {
    if element.len() != ELEMENT_BYTES {
        bail!("item element is {} bytes, expected {ELEMENT_BYTES}", element.len());
    }
    if u16::from_le_bytes([element[0x58], element[0x59]]) != NONE16 {
        return Ok(repair_grid(element)?.then(Vec::new));
    }
    let content = u16::from_le_bytes([element[0x24], element[0x25]]);
    let Some(item_hash) = crate::content::item_hash(content) else { return Ok(None) };
    let Some(grid_hash) = tables().items.get(&item_hash).map(|d| d.talent_grid).filter(|g| *g != 0) else { return Ok(None) };
    let Some(def) = tables().grids.get(&grid_hash) else { return Ok(None) };
    if index.grid_index(grid_hash).is_none() {
        return Ok(None);
    }
    // Seeded by the instance.
    let id = u64::from_le_bytes(element[0..8].try_into()?);
    let grid = GridState::new(grid_hash, &mut Rng::new(id))?;
    let active: Vec<usize> = grid.nodes.iter().enumerate().filter(|(_, n)| n.active).map(|(i, _)| i).collect();
    if active.iter().any(|i| *i >= NODE_STATE_COUNT) {
        return Ok(None);
    }
    let level18 = [element[0x18], element[0x19], element[0x1A], element[0x1B]];
    let inst = ItemInstance {
        id,
        item_hash,
        primary: 0,
        quantity: 1,
        grid: Some(grid),
        stats: Vec::new(),
    };
    let (mut e, mut open) = write_element(element, &inst, index)?;
    // The level and stats belong to the served item, not to this fill.
    e[0x18..0x1C].copy_from_slice(&level18);
    if def.progression == 0 {
        e[0x44..0x46].copy_from_slice(&NONE16.to_le_bytes());
        open.retain(|f| *f != "progression ordinal (+0x44)");
    }
    element.copy_from_slice(&e);
    Ok(Some(open))
}

/// The element (wire-encoded) of a subclass as a new Guardian has it: its own grid, XP 0 and only the
/// `autoUnlocks` nodes active, whatever the copied element had (`D1_SUBCLASS_LEVELS`).
pub fn fresh_subclass(wire: &[u8]) -> Result<Vec<u8>> {
    let mut e = d1_rsat::decode(ELEMENT_TAG, wire)?.object;
    reset_grid(&mut e, &ExportedIndex)?;
    Ok(d1_rsat::encode(ELEMENT_TAG, &e)?.payload)
}

fn reset_grid(element: &mut [u8], index: &dyn ClientIndex) -> Result<()> {
    if element.len() != ELEMENT_BYTES {
        bail!("item element is {} bytes, expected {ELEMENT_BYTES}", element.len());
    }
    element[0x58..0x5A].copy_from_slice(&NONE16.to_le_bytes());
    element[NODE_STATES..NODE_STATES + NODE_STATE_COUNT].fill(0);
    if fill_absent_grid(element, index)?.is_none() {
        bail!("the item's definition has no talent grid");
    }
    Ok(())
}

/// `D1_ITEM_GRIDS_ON_SERVE=1`: weapons and armour held without a talent grid get it as they are served.
pub fn grids_on_serve() -> bool {
    std::env::var("D1_ITEM_GRIDS_ON_SERVE").is_ok_and(|v| v == "1")
}

/// A served item (one element, wire-encoded, as the fixtures hold it) with its absent grid filled
/// in by [`fill_absent_grid`] when [`grids_on_serve`]. Anything that does not hold (the knob off, no
/// grid to fill, the build's codec cannot read the element, the element does not re-encode to what
/// was given, the filled one does not decode back to what was written) serves the original bytes.
pub fn served_with_grid(wire: Vec<u8>) -> Vec<u8> {
    if !grids_on_serve() {
        return wire;
    }
    or_as_it_is(fill_wire(&wire, true), wire)
}

/// [`served_with_grid`] without the knob (`D1_ENGRAM_SOURCES` gives a decoded item its grid).
pub fn with_grid(wire: Vec<u8>) -> Vec<u8> {
    or_as_it_is(fill_wire(&wire, false), wire)
}

fn or_as_it_is(filled: Result<Option<(Vec<u8>, Vec<&'static str>)>>, wire: Vec<u8>) -> Vec<u8> {
    match filled {
        Ok(Some((filled, open))) => {
            tracing::warn!("      D1_ITEM_GRIDS_ON_SERVE: item given its grid ({} -> {} B); open: {}", wire.len(), filled.len(), open.join(", "));
            filled
        }
        Ok(None) => wire,
        Err(e) => {
            tracing::warn!("      D1_ITEM_GRIDS_ON_SERVE: item served as it is: {e}");
            wire
        }
    }
}

fn fill_wire(wire: &[u8], gear_only: bool) -> Result<Option<(Vec<u8>, Vec<&'static str>)>> {
    let mut image = d1_rsat::decode(ELEMENT_TAG, wire)?.object;
    if gear_only && !crate::vendor::takes_perks(u16::from_le_bytes([image[0x24], image[0x25]])) {
        return Ok(None);
    }
    if d1_rsat::encode(ELEMENT_TAG, &image)?.payload != wire {
        bail!("the element does not re-encode to the served bytes");
    }
    let Some(open) = fill_absent_grid(&mut image, &ExportedIndex)? else { return Ok(None) };
    let filled = d1_rsat::encode(ELEMENT_TAG, &image)?.payload;
    if d1_rsat::decode(ELEMENT_TAG, &filled)?.object != image {
        bail!("the filled element does not decode back to what was written");
    }
    Ok(Some((filled, open)))
}

#[cfg(test)]
mod tests {
    use super::*;
    use d1_loadout::model::Tier;

    struct Known;
    impl ClientIndex for Known {
        fn content_index(&self, _: u32) -> Option<u16> {
            Some(3598)
        }
        fn progression_ordinal(&self, _: u32) -> Option<u16> {
            Some(12)
        }
        fn grid_index(&self, _: u32) -> Option<u16> {
            Some(345)
        }
        fn level_for_primary(&self, _: u32, _: u32) -> Option<i32> {
            Some(40)
        }
        fn stat_position(&self, _: u32, stat: u32) -> Option<usize> {
            Some((stat % 3) as usize)
        }
    }
    struct Unknown;
    impl ClientIndex for Unknown {
        fn content_index(&self, _: u32) -> Option<u16> {
            Some(1)
        }
        fn progression_ordinal(&self, _: u32) -> Option<u16> {
            None
        }
        fn grid_index(&self, _: u32) -> Option<u16> {
            None
        }
        fn level_for_primary(&self, _: u32, _: u32) -> Option<i32> {
            None
        }
        fn stat_position(&self, _: u32, _: u32) -> Option<usize> {
            None
        }
    }

    fn legendary_armour() -> u32 {
        let mut v: Vec<_> = tables()
            .items
            .values()
            .filter(|d| d.tier == Tier::Legendary && d.instanced && d.talent_grid != 0 && !d.rolled_stats.is_empty() && d.primary_max == 400)
            .map(|d| d.hash)
            .collect();
        v.sort();
        v[0]
    }

    /// D1_ITEM_LEVEL_CAP: unset, `write_element` keeps the level the index gives (75 here, above 60);
    /// with the knob at 60 it is held to 60.
    #[test]
    fn a_written_element_is_capped_only_with_the_knob() {
        struct High;
        impl ClientIndex for High {
            fn content_index(&self, _: u32) -> Option<u16> {
                Some(3598)
            }
            fn progression_ordinal(&self, _: u32) -> Option<u16> {
                None
            }
            fn grid_index(&self, _: u32) -> Option<u16> {
                None
            }
            fn level_for_primary(&self, _: u32, _: u32) -> Option<i32> {
                Some(75)
            }
            fn stat_position(&self, _: u32, _: u32) -> Option<usize> {
                None
            }
        }
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let inst = ItemInstance::roll(7, legendary_armour(), 420, &mut Rng::new(1)).unwrap();
        let level = |e: &[u8]| i32::from_le_bytes(e[0x18..0x1C].try_into().unwrap());
        std::env::remove_var("D1_ITEM_LEVEL_CAP");
        let (e, _) = write_element(&vec![0u8; ELEMENT_BYTES], &inst, &High).unwrap();
        assert_eq!(level(&e), 75, "knob unset: left untouched");
        std::env::set_var("D1_ITEM_LEVEL_CAP", "60");
        let (e, _) = write_element(&vec![0u8; ELEMENT_BYTES], &inst, &High).unwrap();
        assert_eq!(level(&e), 60);
        std::env::remove_var("D1_ITEM_LEVEL_CAP");
    }

    /// The unlocks of the original (footage of 2014: no icons at level 1; the grenade is offered at
    /// level 2), for every class's two first subclasses and its third.
    #[test]
    fn a_fresh_subclass_has_only_its_base_nodes_and_offers_one_at_level_2() {
        use super::super::talent_grid::GridState;
        for content in (708u16..=713).chain([4322, 4324, 4326]) {
            let mut e = vec![0u8; ELEMENT_BYTES];
            e[0x24..0x26].copy_from_slice(&content.to_le_bytes());
            e[0x38..0x3C].copy_from_slice(&5000u32.to_le_bytes());
            e[NODE_STATES..NODE_STATES + 14].fill(1);
            reset_grid(&mut e, &ExportedIndex).unwrap();
            let g = &tables().grids[&tables().items[&crate::content::item_hash(content).unwrap()].talent_grid];
            let active: Vec<u16> = (0..NODE_STATE_COUNT as u16).filter(|i| e[NODE_STATES + *i as usize] == 1).collect();
            let base: Vec<u16> = g.nodes.iter().filter(|n| n.auto_unlocks).map(|n| n.index).collect();
            assert_eq!(active, base, "subclass {content}");
            assert_eq!(e[0x38..0x3C], [0; 4], "subclass {content}: XP 0");
            assert_ne!(e[0x44..0x46], [0xFF; 2], "subclass {content}: its XP can grow");
            let offered = |xp: u32| {
                let mut s = GridState::new(g.hash, &mut Rng::new(0)).unwrap();
                s.add_xp(xp).unwrap();
                g.nodes.iter().filter(|n| matches!(s.can_activate(n.index), Ok(Ok(())))).map(|n| n.grid_level).collect::<Vec<_>>()
            };
            if content > 713 {
                // The third subclass's curve needs no XP up to level 5: its first four are there to choose at once.
                assert_eq!(offered(0).into_iter().collect::<std::collections::BTreeSet<_>>(), (2..=5).collect(), "subclass {content}");
                continue;
            }
            assert_eq!(offered(0), [] as [u32; 0], "subclass {content} at level 1");
            assert_eq!(offered(899), [] as [u32; 0]);
            assert_eq!(offered(900), [2], "subclass {content} at level 2");
        }
    }

    #[test]
    fn a_rolled_instance_stays_inside_its_definition() {
        let hash = legendary_armour();
        let def = &tables().items[&hash];
        for seed in 0..50 {
            let i = ItemInstance::roll(7, hash, 420, &mut Rng::new(seed)).unwrap();
            assert_eq!(i.primary, def.primary_max);
            for ((h, v), (dh, lo, hi)) in i.stats.iter().zip(&def.rolled_stats) {
                assert_eq!(h, dh);
                assert!((*lo..=*hi).contains(v));
            }
            assert_eq!(i.grid.as_ref().unwrap().grid, def.talent_grid);
        }
        assert_eq!(ItemInstance::roll(7, hash, 0, &mut Rng::new(1)).unwrap().primary, def.primary_min);
        assert!(ItemInstance::roll(7, crate::rewards::currencies::GLIMMER, 0, &mut Rng::new(1)).is_err());
    }

    #[test]
    fn starter_weapon_grids_are_written_from_the_export() {
        for (hash, grid_hash, ordinal) in [(0x1CBA_8A98, 0xFD2A_FFAD, 279), (0xC941_04A0, 1_363_610_267, 286)] {
            let inst = ItemInstance::roll(7, hash, 5, &mut Rng::new(1)).unwrap();
            assert_eq!(inst.grid.as_ref().unwrap().grid, grid_hash);
            let grid = ExportedIndex.grid_index(grid_hash).expect("56578 starter weapon grid");
            assert_eq!(grid, ordinal);
            let (e, open) = write_element(&vec![0xAA; ELEMENT_BYTES], &inst, &ExportedIndex).unwrap();
            assert_eq!(u16::from_le_bytes(e[0x58..0x5A].try_into().unwrap()), grid);
            assert!(!open.contains(&"talent grid index (+0x58)"));
            // Neither manifest grid supplies a progression hash. The existing progression
            // export cannot answer hash 0; retain and report this gap instead of inventing one.
            assert_eq!(tables().grids[&grid_hash].progression, 0);
            assert_eq!(ExportedIndex.progression_ordinal(0), None);
            assert!(open.contains(&"progression ordinal (+0x44)"));
            assert!(open.contains(&"level (+0x18)"));
        }
        assert_eq!(ExportedIndex.grid_index(0), None);
        assert_eq!(ExportedIndex.level_for_primary(0xC941_04A0, 5), None);
    }

    #[test]
    fn served_khvostov_sentinel_is_preserved_until_the_writer_resolves_it() {
        use std::path::Path;
        let Some(eboot) = std::env::var_os("D1_EBOOT") else {
            eprintln!("SKIP: set D1_EBOOT to the owned 56578 executable");
            return;
        };
        let Some(repo) = std::env::var_os("D1_REPO") else {
            eprintln!("SKIP: set D1_REPO to the repository root");
            return;
        };
        assert!(Path::new(&eboot).is_file());
        let wire = std::fs::read(Path::new(&repo).join("ps4/fixtures/56578/characters/grants/khvostov-3598.bin")).unwrap();
        let decoded = d1_rsat::decode(0x8080_1732, &wire).unwrap();
        assert_eq!(decoded.object.len(), ELEMENT_BYTES);
        assert_eq!(u16::from_le_bytes(decoded.object[0x24..0x26].try_into().unwrap()), ExportedIndex.content_index(0x1CBA_8A98).unwrap());
        let grid_hash = tables().items[&0x1CBA_8A98].talent_grid;
        let served_grid = u16::from_le_bytes(decoded.object[0x58..0x5A].try_into().unwrap());
        let exported_grid = ExportedIndex.grid_index(grid_hash).unwrap();
        // The served fixture uses the absent sentinel. This comparison establishes the
        // writer's output, not that a client needs the ordinal to render the weapon.
        assert_eq!(served_grid, NONE16);
        assert_eq!(exported_grid, 279);
        assert_ne!(served_grid, exported_grid);
        let inst = ItemInstance::roll(7, 0x1CBA_8A98, 5, &mut Rng::new(1)).unwrap();
        let (written, open) = write_element(&decoded.object, &inst, &ExportedIndex).unwrap();
        assert_eq!(u16::from_le_bytes(written[0x58..0x5A].try_into().unwrap()), exported_grid);
        assert!(!open.contains(&"talent grid index (+0x58)"));
    }

    #[test]
    fn element_fields_land_at_their_offsets() {
        let inst = ItemInstance::roll(0xD100_0000_0000_1301, legendary_armour(), 385, &mut Rng::new(3)).unwrap();
        let template = vec![0xAAu8; ELEMENT_BYTES];
        let (e, open) = write_element(&template, &inst, &Known).unwrap();
        assert_eq!(u64::from_le_bytes(e[0..8].try_into().unwrap()), inst.id);
        assert_eq!(i32::from_le_bytes(e[0x18..0x1C].try_into().unwrap()), 40);
        assert_eq!(u16::from_le_bytes([e[0x24], e[0x25]]), 3598);
        assert_eq!(u32::from_le_bytes(e[0x38..0x3C].try_into().unwrap()), inst.grid.as_ref().unwrap().xp);
        assert_eq!(u16::from_le_bytes([e[0x44], e[0x45]]), 12);
        assert_eq!(u16::from_le_bytes([e[0x58], e[0x59]]), 345);
        let g = inst.grid.as_ref().unwrap();
        for n in &tables().grids[&g.grid].nodes {
            let s = g.nodes[usize::from(n.index)];
            assert_eq!(e[0x5A + usize::from(n.index)], if s.active { n.state_byte(s.step) } else { 0 }, "node {}", n.index);
        }
        assert!(open.is_empty(), "{open:?}");

        let (e, open) = write_element(&template, &inst, &Unknown).unwrap();
        assert_eq!(&e[0x18..0x1C], &[0xAA; 4]);
        assert!(open.contains(&"level (+0x18)") && open.contains(&"talent grid index (+0x58)"));
        assert!(write_element(&template[1..], &inst, &Known).is_err());
    }

    /// An item whose definition has an indexed grid with at least one `autoUnlocks` node at XP 0.
    fn item_with_auto_nodes() -> u32 {
        let mut v: Vec<_> = tables()
            .items
            .values()
            .filter(|d| d.talent_grid != 0 && ExportedIndex.content_index(d.hash).is_some() && ExportedIndex.grid_index(d.talent_grid).is_some())
            .filter(|d| GridState::new(d.talent_grid, &mut Rng::new(0)).is_ok_and(|g| g.nodes.iter().any(|n| n.active)))
            .map(|d| d.hash)
            .collect();
        v.sort();
        v[0]
    }

    fn absent(item: u32) -> Vec<u8> {
        let mut e = vec![0u8; ELEMENT_BYTES];
        e[0..8].copy_from_slice(&0xD100_0000_0000_0301u64.to_le_bytes());
        e[0x18..0x1C].copy_from_slice(&7i32.to_le_bytes());
        e[0x24..0x26].copy_from_slice(&ExportedIndex.content_index(item).unwrap().to_le_bytes());
        e[0x44..0x46].copy_from_slice(&NONE16.to_le_bytes());
        e[0x58..0x5A].copy_from_slice(&NONE16.to_le_bytes());
        e
    }

    #[test]
    fn an_absent_grid_is_filled_from_the_definition() {
        let item = item_with_auto_nodes();
        let grid_hash = tables().items[&item].talent_grid;
        let template = absent(item);
        let mut e = template.clone();
        let open = fill_absent_grid(&mut e, &ExportedIndex).unwrap().expect("filled");
        assert_eq!(u16::from_le_bytes([e[0x58], e[0x59]]), ExportedIndex.grid_index(grid_hash).unwrap());
        assert_eq!(u32::from_le_bytes(e[0x38..0x3C].try_into().unwrap()), 0);
        let progression = tables().grids[&grid_hash].progression;
        let ordinal = u16::from_le_bytes([e[0x44], e[0x45]]);
        match ExportedIndex.progression_ordinal(progression) {
            Some(o) if progression != 0 => assert_eq!(ordinal, o),
            _ => assert_eq!(ordinal, NONE16),
        }
        // Node states: set exactly where GridState::new makes a node active (1, or a damage node's
        // rolled step + 1); nothing else changes.
        let want = GridState::new(grid_hash, &mut Rng::new(9)).unwrap();
        let active: Vec<usize> = want.nodes.iter().enumerate().filter(|(_, n)| n.active).map(|(i, _)| i).collect();
        assert!(!active.is_empty());
        for i in 0..NODE_STATE_COUNT {
            let steps = tables().grids[&grid_hash].nodes.iter().find(|n| usize::from(n.index) == i && n.roll.is_some_and(|r| !r.option)).map_or(1, |n| n.steps as u8);
            let got = e[0x5A + i];
            assert!(if active.contains(&i) { (1..=steps).contains(&got) } else { got == 0 }, "node {i}: {got}");
        }
        for (at, (a, b)) in template.iter().zip(&e).enumerate() {
            let touched = matches!(at, 0x38..=0x3B | 0x44..=0x45 | 0x58..=0x59) || (0x5A..0x86).contains(&at);
            assert!(touched || a == b, "byte {at:#x} changed");
        }
        assert!(!open.contains(&"talent grid index (+0x58)") && !open.contains(&"node states (+0x5A, +0x7E)"));
        // Filling again is a no-op: the item now has its grid.
        let before = e.clone();
        assert!(fill_absent_grid(&mut e, &ExportedIndex).unwrap().is_none());
        assert_eq!(e, before);
    }

    #[test]
    fn an_element_that_needs_no_fill_is_left_alone() {
        let item = item_with_auto_nodes();
        // Already has a grid.
        let mut e = absent(item);
        e[0x58..0x5A].copy_from_slice(&5u16.to_le_bytes());
        let before = e.clone();
        assert!(fill_absent_grid(&mut e, &ExportedIndex).unwrap().is_none());
        assert_eq!(e, before);
        // The definition has no grid.
        let plain = tables().items.values().filter(|d| d.talent_grid == 0 && ExportedIndex.content_index(d.hash).is_some()).map(|d| d.hash).min().unwrap();
        let mut e = absent(plain);
        let before = e.clone();
        assert!(fill_absent_grid(&mut e, &ExportedIndex).unwrap().is_none());
        assert_eq!(e, before);
        // Content index not in the item table.
        let mut e = absent(item);
        e[0x24..0x26].copy_from_slice(&u16::MAX.to_le_bytes());
        let before = e.clone();
        assert!(fill_absent_grid(&mut e, &ExportedIndex).unwrap().is_none());
        assert_eq!(e, before);
        // A grid index the resolver cannot answer: nothing half written.
        let mut e = absent(item);
        let before = e.clone();
        assert!(fill_absent_grid(&mut e, &Unknown).unwrap().is_none());
        assert_eq!(e, before);
        assert!(fill_absent_grid(&mut vec![0u8; 10], &ExportedIndex).is_err());
    }

    #[test]
    fn the_served_item_level_survives_a_resolver_that_answers_it() {
        let item = item_with_auto_nodes();
        let mut e = absent(item);
        assert!(fill_absent_grid(&mut e, &Known).unwrap().is_some());
        assert_eq!(i32::from_le_bytes(e[0x18..0x1C].try_into().unwrap()), 7);
    }

    #[test]
    fn served_khvostov_is_filled_and_round_trips_the_codec() {
        use std::path::Path;
        let Some(eboot) = std::env::var_os("D1_EBOOT") else {
            eprintln!("SKIP: set D1_EBOOT to the owned 56578 executable");
            return;
        };
        let Some(repo) = std::env::var_os("D1_REPO") else {
            eprintln!("SKIP: set D1_REPO to the repository root");
            return;
        };
        assert!(Path::new(&eboot).is_file());
        let wire = std::fs::read(Path::new(&repo).join("ps4/fixtures/56578/characters/grants/khvostov-3598.bin")).unwrap();
        let (filled, open) = fill_wire(&wire, true).unwrap().expect("the served khvostov has no grid, its definition has one");
        assert_ne!(filled, wire);
        assert!(!open.contains(&"talent grid index (+0x58)"));
        let before = d1_rsat::decode(ELEMENT_TAG, &wire).unwrap().object;
        let after = d1_rsat::decode(ELEMENT_TAG, &filled).unwrap().object;
        let grid_hash = tables().items[&0x1CBA_8A98].talent_grid;
        assert_eq!(u16::from_le_bytes([after[0x58], after[0x59]]), ExportedIndex.grid_index(grid_hash).unwrap());
        // 279: the Khvostov grid's position in the exported 56578 grid index (the same value content.rs checks).
        assert_eq!(u16::from_le_bytes([after[0x58], after[0x59]]), 279);
        assert_eq!(u32::from_le_bytes(after[0x38..0x3C].try_into().unwrap()), 0);
        assert_eq!(u16::from_le_bytes([after[0x24], after[0x25]]), u16::from_le_bytes([before[0x24], before[0x25]]));
        let want = GridState::new(grid_hash, &mut Rng::new(0)).unwrap();
        for (i, n) in want.nodes.iter().enumerate() {
            assert_eq!(after[0x5A + i], u8::from(n.active), "node {i}");
        }
        assert!(want.nodes.iter().any(|n| n.active), "the fixture's grid has a node to activate at XP 0");
        // Everything outside the filled fields is what was served.
        for at in 0..ELEMENT_BYTES {
            let filled_field = matches!(at, 0x38..=0x3B | 0x44..=0x45 | 0x58..=0x59) || (0x5A..0x86).contains(&at);
            assert!(filled_field || before[at] == after[at], "byte {at:#x} changed");
        }
        // Idempotent: a filled item is served as it is.
        assert!(fill_wire(&filled, true).unwrap().is_none());
    }

    /// Both writers give a weapon the element its data allows. Hashes and damage node positions are
    /// read from the manifest: Event Horizon (Arc, Solar or Void; node 5), a Legendary with one
    /// fixed element, and a kinetic Legendary.
    #[test]
    fn a_granted_weapon_has_an_element_its_data_allows() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner()); // D1_ITEM_LEVEL_CAP must stay unset
        let states = |e: &[u8]| e[NODE_STATES..NODE_STATES + NODE_STATE_COUNT].to_vec();
        let granted = |hash: u32, id: u64| {
            let inst = ItemInstance::roll(id, hash, 300, &mut Rng::new(id)).unwrap();
            states(&write_element(&[0u8; ELEMENT_BYTES], &inst, &ExportedIndex).unwrap().0)
        };
        let bought = |hash: u32, id: u64| {
            let mut e = absent(hash);
            e[0..8].copy_from_slice(&id.to_le_bytes());
            fill_absent_grid(&mut e, &ExportedIndex).unwrap().expect("filled");
            e
        };
        // Three elements: the node holds the rolled step + 1, and every one of them comes up.
        for path in [&granted as &dyn Fn(u32, u64) -> Vec<u8>, &|h, id| states(&bought(h, id))] {
            let seen: std::collections::BTreeSet<u8> = (1..100).map(|id| path(2_203_146_286, id)[5]).collect();
            assert_eq!(seen.into_iter().collect::<Vec<_>>(), [1, 2, 3]);
        }
        // One element: its one step.
        let single = 1_397_524_040;
        let at = tables().grids[&tables().items[&single].talent_grid].nodes.iter().find(|n| n.column == -1).unwrap().index as usize;
        assert_eq!((granted(single, 7)[at], bought(single, 7)[NODE_STATES + at]), (1, 1));
        // Kinetic: its auto-unlocked nodes and nothing else, from a reward as from a vendor.
        let kinetic = 23_851_077;
        let def = &tables().grids[&tables().items[&kinetic].talent_grid];
        let grid = GridState::new(def.hash, &mut Rng::new(7)).unwrap();
        for e in [granted(kinetic, 7), states(&bought(kinetic, 7))] {
            for n in &def.nodes {
                let i = usize::from(n.index);
                assert_eq!(e[i] != 0, grid.nodes[i].active, "node {i}");
            }
        }
        // An option damage node: state exactly 1, its element the roll byte it names.
        let option = 120_524_975;
        let n = tables().grids[&tables().items[&option].talent_grid].nodes.iter().find(|n| n.damage).unwrap();
        let byte = usize::from(n.roll.and_then(|r| r.byte).unwrap());
        let seen: std::collections::BTreeSet<u8> = (1..100)
            .map(|id| {
                let e = bought(option, id);
                assert_eq!(e[NODE_STATES + usize::from(n.index)], 1);
                e[STEPS + byte] % n.steps as u8
            })
            .collect();
        assert_eq!(seen.into_iter().collect::<Vec<_>>(), [0, 1, 2]);
        // Stored with its grid and no element (made before): repaired once, then left alone.
        let mut stored = bought(2_203_146_286, 9);
        let element = stored[NODE_STATES + 5];
        stored[NODE_STATES + 5] = 0;
        assert!(fill_absent_grid(&mut stored, &ExportedIndex).unwrap().is_some());
        assert_eq!(stored[NODE_STATES + 5], element);
        assert!(fill_absent_grid(&mut stored, &ExportedIndex).unwrap().is_none());
    }

    /// An Exotic's own perk (free, not `autoUnlocks` in the manifest): lit on a new copy, and lit at
    /// sign-in on a stored one without touching anything else.
    #[test]
    fn an_exotics_own_perk_is_lit_on_new_and_stored_copies() {
        let (def, grid) = tables()
            .items
            .values()
            .filter(|d| d.tier == Tier::Exotic && ExportedIndex.content_index(d.hash).is_some())
            .filter_map(|d| Some((d, tables().grids.get(&d.talent_grid)?)))
            .filter(|(d, g)| ExportedIndex.grid_index(d.talent_grid).is_some() && g.nodes.iter().any(|n| n.lit_from_start))
            .min_by_key(|(d, _)| d.hash)
            .expect("an Exotic with a perk of its own");
        let perk = NODE_STATES + usize::from(grid.nodes.iter().find(|n| n.lit_from_start).unwrap().index);
        let mut new = absent(def.hash);
        fill_absent_grid(&mut new, &ExportedIndex).unwrap().expect("filled");
        assert_eq!(new[perk], 1);
        // Stored before: the perk dark, and a choice of the player's own on another node.
        let other = grid.nodes.iter().find(|n| !n.lit_from_start && !n.auto_unlocks && !n.damage).unwrap();
        let mut stored = new.clone();
        stored[NODE_STATES + usize::from(other.index)] = 1;
        stored[perk] = 0;
        let mut want = stored.clone();
        want[perk] = 1;
        assert!(fill_absent_grid(&mut stored, &ExportedIndex).unwrap().is_some());
        assert_eq!(stored, want);
        assert!(fill_absent_grid(&mut stored, &ExportedIndex).unwrap().is_none());
    }

    /// The quest-step element writes its four fields and nothing else; a weapon's or armour's
    /// element is still `write_element`'s own (the template with its fixed set of fields written),
    /// byte for byte.
    #[test]
    fn a_quest_step_element_differs_from_the_template_in_three_fields_and_gear_is_unchanged() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner()); // D1_ITEM_LEVEL_CAP must stay unset
        let mut template = vec![0x5Au8; ELEMENT_BYTES];
        template[0x44..0x46].copy_from_slice(&7u16.to_le_bytes());
        let q = quest_step_element(&template, 0xD100_0000_0000_0901, 7855).unwrap();
        for at in 0..ELEMENT_BYTES {
            let written = matches!(at, 0x00..=0x07 | 0x24..=0x25 | 0x58..=0x59);
            assert!(written || q[at] == template[at], "byte {at:#x} changed");
        }
        assert_eq!(u64::from_le_bytes(q[0..8].try_into().unwrap()), 0xD100_0000_0000_0901);
        assert_eq!(u16::from_le_bytes([q[0x24], q[0x25]]), 7855);
        assert_eq!(u16::from_le_bytes([q[0x58], q[0x59]]), 0xFFFF, "no talent grid");
        assert_eq!(u16::from_le_bytes([q[0x44], q[0x45]]), 7, "+0x44 is the template's");
        assert!(quest_step_element(&template[..10], 1, 1).is_err());
        // A weapon and an armour piece through write_element: the template with exactly the fields
        // write_element has always written (SOID, content, level, XP, ordinal, grid index), nothing more.
        let t = tables();
        for hash in [legendary_armour(), 0x1CBA_8A98] {
            let def = &t.items[&hash];
            if !def.instanced {
                continue;
            }
            let inst = ItemInstance { id: 0x4242, item_hash: hash, primary: 0, quantity: 1, grid: None, stats: Vec::new() };
            let (e, _) = write_element(&template, &inst, &Known).unwrap();
            let mut want = template.clone();
            want[0..8].copy_from_slice(&0x4242u64.to_le_bytes());
            want[0x24..0x26].copy_from_slice(&3598u16.to_le_bytes());
            want[0x18..0x1C].copy_from_slice(&40i32.to_le_bytes());
            want[0x38..0x3C].fill(0);
            want[0x44..0x46].copy_from_slice(&NONE16.to_le_bytes());
            want[0x58..0x5A].copy_from_slice(&NONE16.to_le_bytes());
            assert_eq!(e, want, "item {hash:#x}");
        }
    }
}
