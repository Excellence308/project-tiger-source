// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! 801 (activate a talent node) and 802 (change a node's step), on the item's own element.
//!
//! The client sends them from `cui::c_talent_activation_request` slot 3 `0xA43860`, after its own
//! checks: 801 after `0x284E10` (the node exists, its level, prerequisites, exclusive set, the
//! step's requirement list and the cost), 802 after `0x286130` (the node has another step to
//! select and the step's unlock). The server repeats what it can from content:
//!
//! - the grid is the item definition's (`content -> item hash -> talentGridHash`, the manifest's
//!   node table in `rewards::tables`); the node index is the grid's node index;
//! - the grid level from the element's XP (`+0x38`) through the grid's progression;
//! - prerequisites and exclusive sets as `rewards::talent_grid::GridState` checks them;
//! - the cost: the requirement set the node's step names in content (`perks::step_cost`), picked by
//!   the element's variant byte (`+0x86`) where the step names four. Content that cannot be read
//!   refuses the 801. Subclass grids have no costs and are not read.
//!
//! **Node-state bytes** (`+0x5A`, one per node): written as the client's readers read them
//! (`0x284E10`, `0x285050`, `0x2827a0`): 0 = not active; a fixed node's byte counts its activated
//! steps (the next step to activate is the byte's value). A rolled node names its own byte at
//! `+0x7E` (`talent-grid-nodes.tsv`): an option node shows `byte % options` and is active as exactly
//! 1; a multi-step node's active byte is its step + 1, `byte % steps` saying which it will take.
//! ⚠ Decoded from the readers, never seen served:
//! `item.node_state` stays a placeholder until a served item shows it.
//!
//! **802** selects `node` within its exclusive set (D1: switching between unlocked perks is free).
//! The node must have been active before: the server remembers each item's switched-off nodes in
//! the attribute `investment.grid.<instance>` (`{node: byte}`), since the element's bytes cannot
//! say it. The live 802 (#328) spent nothing and changed the item (38 B) and the profile (20 B);
//! what the profile's 20 bytes are is open, so only the item is pushed.

use serde_json::{json, Value};

use super::snapshot::{element as el, Snapshot};
use super::{Refusal, Status};
use crate::perks::{ContentCacheLoader, GridLoader};
use crate::rewards::tables::{tables, GridDef, ItemDef};
use crate::rewards::talent_grid::{level_for_xp, Blocked, GridState, NodeState};

const SUBCLASS_BUCKET: u32 = 3_284_755_031;

pub(crate) fn item_def(content: u16) -> Option<&'static ItemDef> {
    tables().items.get(&crate::content::item_hash(content)?)
}

fn grid_of(def: &ItemDef) -> Option<&'static GridDef> {
    tables().grids.get(&def.talent_grid)
}

/// The grid state the element's bytes say.
pub(crate) fn grid_state(e: &[u8], g: &GridDef) -> GridState {
    let mut bytes = [0u8; el::STEP_COUNT];
    if let Some(b) = e.get(el::STEPS..el::STEPS + el::STEP_COUNT) {
        bytes.copy_from_slice(b);
    }
    let nodes = g.nodes.iter().map(|n| {
        let state = e.get(el::NODE_STATES + n.index as usize).copied().unwrap_or(0);
        let counted = u16::from(state.saturating_sub(1)).min(n.steps.saturating_sub(1));
        let step = match n.roll {
            Some(r) if r.option || state == 0 => match r.byte {
                Some(b) => u16::from(bytes[usize::from(b)]) % n.steps,
                None if r.option => n.steps - 1,
                None => 0,
            },
            _ => counted,
        };
        NodeState { step, active: state > 0 }
    }).collect();
    GridState { grid: g.hash, xp: el::u32_at(e, el::XP), nodes, bytes }
}

/// Charge `costs` (item content indices) from the snapshot; refuse without changing anything if short.
fn charge(s: &mut Snapshot, costs: &[(u16, u32)]) -> Result<(), Refusal> {
    let mut total = std::collections::BTreeMap::new();
    for &(c, n) in costs {
        let t: &mut u32 = total.entry(c).or_default();
        *t = t.saturating_add(n);
    }
    if let Some((&c, &n)) = total.iter().find(|&(&c, &n)| s.quantity(c) < n) {
        return Err(Refusal::new(Status::NoFunds, format!("needs {n} of content {c}, has {}", s.quantity(c))));
    }
    for &(c, n) in costs {
        s.take(c, n).map_err(|e| Refusal::new(Status::NoFunds, e))?;
    }
    Ok(())
}

fn grid_attr(item: u64) -> String {
    format!("investment.grid.{item:#x}")
}

struct Target {
    element: Vec<u8>,
    def: &'static ItemDef,
    grid: &'static GridDef,
}

fn target(s: &Snapshot, item: u64) -> Result<Target, Refusal> {
    let content = s.content_of(item).ok_or_else(|| Refusal::new(Status::NotFound, format!("instance {item:#x} is not held")))?;
    let element = s.elements.get(&item).cloned().ok_or_else(|| Refusal::new(Status::NotFound, format!("instance {item:#x} has no element")))?;
    let def = item_def(content).ok_or_else(|| Refusal::new(Status::Invalid, format!("content {content} is not in the item table")))?;
    let grid = grid_of(def).ok_or_else(|| Refusal::new(Status::Invalid, format!("content {content} has no talent grid")))?;
    Ok(Target { element, def, grid })
}

/// 801: activate `node`.
pub fn activate(s: &mut Snapshot, item: u64, node: i8) -> Result<String, Refusal> {
    activate_with(s, item, node, &ContentCacheLoader)
}

fn activate_with(s: &mut Snapshot, item: u64, node: i8, content: &dyn GridLoader) -> Result<String, Refusal> {
    let t = target(s, item)?;
    let n = u16::try_from(node).ok().and_then(|i| t.grid.nodes.iter().find(|d| d.index == i))
        .ok_or_else(|| Refusal::new(Status::Invalid, format!("grid {} has no node {node}", t.grid.hash)))?;
    let at = el::NODE_STATES + n.index as usize;
    if n.index as usize >= el::NODE_STATE_COUNT {
        return Err(Refusal::new(Status::Invalid, format!("node {} is past the element's 36 node states", n.index)));
    }
    let state = t.element[at];
    let g = grid_state(&t.element, t.grid);
    // A fixed node with more steps takes its next one; anything else must not be active yet.
    let next_step = !n.is_random && state > 0 && u16::from(state) < n.steps;
    if !next_step {
        match g.can_activate(n.index).map_err(|e| Refusal::new(Status::Invalid, e.to_string()))? {
            Ok(()) => {}
            Err(Blocked::NeedsLevel(l)) => return Err(Refusal::new(Status::NotAvailable, format!("node {} needs grid level {l}", n.index))),
            Err(b) => return Err(Refusal::new(Status::NotAvailable, format!("node {}: {b:?}", n.index))),
        }
    } else {
        let level = tables().progressions.get(&t.grid.progression).map_or(0, |p| level_for_xp(p, g.xp, t.grid.max_grid_level));
        if level < n.grid_level {
            return Err(Refusal::new(Status::NotAvailable, format!("node {} needs grid level {}", n.index, n.grid_level)));
        }
    }
    // A perk the item comes with is free (an unrepaired copy still shows it unlit).
    let costs = if n.lit_from_start || t.def.bucket == SUBCLASS_BUCKET {
        Vec::new()
    } else {
        // The content step about to be activated: a fixed node's byte counts those already taken, a
        // multi-step roll takes the rolled one, an option node has one step.
        let step = match n.roll {
            Some(r) if r.option => 0,
            _ if n.is_random => step_of(&g, n.index),
            _ => u16::from(state),
        };
        let variant = t.element.get(el::VARIANT).copied().unwrap_or(0);
        crate::content::grid_index(t.grid.hash)
            .ok_or_else(|| anyhow::anyhow!("grid {} has no 56578 content row", t.grid.hash))
            .and_then(|row| crate::perks::step_cost(content, row, n.index.into(), step.into(), variant))
            .map_err(|e| Refusal::new(Status::NotAvailable, format!("refused: the cost of node {} of grid {} cannot be read from content: {e:#}", n.index, t.grid.hash)))?
    };
    charge(s, &costs)?;
    let mut e = t.element;
    let byte = if n.is_random { n.state_byte(step_of(&g, n.index)) } else { state.saturating_add(1) };
    e[at] = byte;
    s.set_element(item, e);
    Ok(format!("node {} of grid {} -> state {byte} (cost {costs:?})", n.index, t.grid.hash))
}

fn step_of(state: &GridState, index: u16) -> u16 {
    state.nodes.get(usize::from(index)).map_or(0, |n| n.step)
}

/// `D1_TALENT_802_PRELEVELED=1`: accept an 802 for a node with no switched-off record.
fn preleveled_802() -> bool {
    std::env::var("D1_TALENT_802_PRELEVELED").is_ok_and(|v| v == "1")
}

/// The pre-leveled 802 rule: the item has XP, the grid level reaches the node, its prerequisites are
/// active, and it is a switch (an exclusive peer is active), never a free first activation.
fn preleveled_switch_ok(e: &[u8], g: &GridDef, n: &crate::rewards::tables::NodeDef) -> bool {
    if el::u32_at(e, el::XP) == 0 {
        return false;
    }
    let active = |i: u16| e.get(el::NODE_STATES + i as usize).is_some_and(|b| *b > 0);
    grid_state(e, g).level().unwrap_or(0) >= n.grid_level && n.prerequisites.iter().all(|p| active(*p)) && n.exclusive_with.iter().any(|x| active(*x))
}

/// 802: make `node` the selected one of its exclusive set.
pub fn change_step(s: &mut Snapshot, item: u64, node: i8) -> Result<String, Refusal> {
    let t = target(s, item)?;
    let n = u16::try_from(node).ok().and_then(|i| t.grid.nodes.iter().find(|d| d.index == i))
        .ok_or_else(|| Refusal::new(Status::Invalid, format!("grid {} has no node {node}", t.grid.hash)))?;
    if n.index as usize >= el::NODE_STATE_COUNT {
        return Err(Refusal::new(Status::Invalid, format!("node {} is past the element's 36 node states", n.index)));
    }
    let mut kept: serde_json::Map<String, Value> = s.attribute(&grid_attr(item)).and_then(Value::as_object).cloned().unwrap_or_default();
    let mut e = t.element;
    let at = el::NODE_STATES + n.index as usize;
    if e[at] > 0 {
        return Err(Refusal::new(Status::NotAvailable, format!("node {} is already selected", n.index)));
    }
    let byte = if let Some(b) = kept.remove(&n.index.to_string()).and_then(|v| v.as_u64()) {
        b
    } else if preleveled_802() && preleveled_switch_ok(&e, t.grid, n) {
        // Pre-leveled items (fixture/granted gear) carry one active node per exclusive set in the
        // element bytes and no 801 history in `investment.grid.<item>`. Unsourced: no note or
        // capture shows the live server accepting this, so it is behind D1_TALENT_802_PRELEVELED.
        u64::from(n.state_byte(step_of(&grid_state(&e, t.grid), n.index)))
    } else {
        return Err(Refusal::new(Status::NotAvailable, format!("node {} was never activated (801 first)", n.index)));
    };
    for &x in &n.exclusive_with {
        let xa = el::NODE_STATES + x as usize;
        if x as usize >= el::NODE_STATE_COUNT || e[xa] == 0 {
            continue;
        }
        kept.insert(x.to_string(), json!(e[xa]));
        e[xa] = 0;
    }
    e[at] = if n.roll.is_some_and(|r| r.option) { 1 } else { byte.clamp(1, 255) as u8 };
    s.set_element(item, e);
    s.set_attribute(&grid_attr(item), Value::Object(kept));
    Ok(format!("node {} selected in grid {} (free)", n.index, t.grid.hash))
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::investment::snapshot::tests::{snapshot, with_instance};
    use crate::perks::synthetic::{content, Entries};
    use crate::rewards::currencies::{GLIMMER, WEAPON_PARTS};

    const WEAPON_BUCKETS: [u32; 3] = [1_498_876_634, 2_465_295_065, 953_998_645];

    fn held(hash: u32) -> u16 {
        crate::content::item_index(hash).unwrap()
    }

    /// Content where every step of every node of `content_index`'s grid names `sets`.
    fn priced(content_index: u16, sets: &[u16], rows: &[&[(u16, u32)]]) -> Entries {
        let grid = item_def(content_index).and_then(grid_of).unwrap();
        content(crate::content::grid_index(grid.hash).unwrap(), &vec![vec![sets.to_vec(); 8]; 36], rows)
    }

    /// 801 against content where every node costs 500 Glimmer and 10 Weapon Parts.
    fn activate(s: &mut Snapshot, item: u64, node: i8) -> Result<String, Refusal> {
        let Some(index) = s.content_of(item) else { return super::activate(s, item, node) };
        activate_with(s, item, node, &priced(index, &[0], &[&[(held(GLIMMER), 500), (held(WEAPON_PARTS), 10)]]))
    }

    /// A weapon whose grid has a node available at grid level 0 and a pair of exclusive nodes.
    fn weapon() -> Option<(u16, &'static GridDef, u16, (u16, u16))> {
        let t = tables();
        let mut defs: Vec<_> = t.items.values().filter(|d| d.instanced && d.talent_grid != 0 && WEAPON_BUCKETS.contains(&d.bucket)).collect();
        defs.sort_by_key(|d| d.hash);
        defs.into_iter().find_map(|d| {
            let content = crate::content::item_index(d.hash)?;
            crate::content::bucket_of(content)?;
            let g = t.grids.get(&d.talent_grid)?;
            let free = g.nodes.iter().find(|n| !n.is_random && !n.auto_unlocks && n.grid_level == 0 && n.prerequisites.is_empty() && n.exclusive_with.is_empty() && (n.index as usize) < 36)?;
            let pair = g.nodes.iter().find_map(|n| {
                let x = *n.exclusive_with.first()?;
                let o = &g.nodes[x as usize];
                (!n.is_random && !o.is_random && n.prerequisites.is_empty() && o.prerequisites.is_empty() && n.grid_level == 0 && o.grid_level == 0
                    && !n.auto_unlocks && !o.auto_unlocks && (n.index as usize) < 36 && (x as usize) < 36).then_some((n.index, x))
            })?;
            Some((content, g, free.index, pair))
        })
    }

    fn funded(content: u16, soid: u64) -> Snapshot {
        let mut s = snapshot();
        let parts = crate::content::item_index(WEAPON_PARTS).unwrap();
        s.give(crate::content::item_index(GLIMMER).unwrap(), 1_000, 25_000).unwrap();
        s.give(parts, 25, 200).unwrap();
        with_instance(&mut s, content, soid, vec![0; el::BYTES]);
        s.log.clear();
        s
    }

    #[test]
    fn an_801_charges_what_content_says_and_sets_the_node() {
        let Some((content, _, node, _)) = weapon() else { panic!("no weapon with a free level-0 node in the tables") };
        let mut s = funded(content, 0x401);
        activate(&mut s, 0x401, node as i8).unwrap();
        assert_eq!(s.quantity(869), 500, "500 Glimmer spent");
        assert_eq!(s.quantity(crate::content::item_index(WEAPON_PARTS).unwrap()), 15, "10 Weapon Parts spent");
        assert_eq!(s.elements[&0x401][el::NODE_STATES + node as usize], 1);
        // The live 801's push: account (Glimmer), profile (materials), then the item.
        assert_eq!(s.log, vec![super::super::snapshot::Touch::Account, super::super::snapshot::Touch::Profile, super::super::snapshot::Touch::Item(0x401)]);
        // Not again (a single-step node), and nothing is spent by the refusal.
        let before = s.clone();
        let r = activate(&mut s, 0x401, node as i8);
        if r.is_err() {
            assert_eq!(s, before);
        }
    }

    #[test]
    fn an_801_on_a_perk_the_item_comes_with_is_free() {
        let (content, node) = tables()
            .items
            .values()
            .filter_map(|d| {
                let n = tables().grids.get(&d.talent_grid)?.nodes.iter().find(|n| n.lit_from_start)?;
                Some((crate::content::item_index(d.hash)?, n.index))
            })
            .min()
            .expect("an item with a perk of its own");
        let mut s = snapshot();
        with_instance(&mut s, content, 0x401, vec![0; el::BYTES]);
        s.log.clear();
        activate(&mut s, 0x401, node as i8).unwrap();
        assert_eq!(s.elements[&0x401][el::NODE_STATES + node as usize], 1);
        assert_eq!(s.log, vec![super::super::snapshot::Touch::Item(0x401)], "nothing charged");
    }

    /// A multi-step node is stored as its rolled step + 1; an option node as 1, its option being its
    /// own roll byte's.
    #[test]
    fn an_801_stores_each_kind_of_rolled_node() {
        let content = crate::content::item_index(2_203_146_286).unwrap(); // Event Horizon
        let g = item_def(content).and_then(grid_of).unwrap();
        // Node 5 is multi-step with no byte; node 0 an option node on byte 1.
        let mut s = funded(content, 0x401);
        activate(&mut s, 0x401, 5).unwrap();
        assert_eq!(s.elements[&0x401][el::NODE_STATES + 5], 1);
        let n = &g.nodes[0];
        assert_eq!(n.roll, Some(crate::rewards::tables::NodeRoll { option: true, byte: Some(1) }));
        let e = s.elements.get_mut(&0x401).unwrap();
        e[el::STEPS + 1] = 7;
        e[el::XP..el::XP + 4].copy_from_slice(&10_000_000u32.to_le_bytes());
        activate(&mut s, 0x401, 0).unwrap();
        let e = &s.elements[&0x401];
        assert_eq!(e[el::NODE_STATES], 1);
        assert_eq!(grid_state(e, g).nodes[0], NodeState { step: 7 % n.steps, active: true });
        // A multi-step node with a byte takes byte % steps, stored + 1.
        let (grid, node, byte) = tables()
            .grids
            .values()
            .find_map(|g| g.nodes.iter().find_map(|n| n.roll.filter(|r| !r.option).and_then(|r| r.byte).map(|b| (g, n, b))))
            .expect("a multi-step node with a byte");
        let mut e = vec![0u8; el::BYTES];
        e[el::STEPS + usize::from(byte)] = 1;
        let step = grid_state(&e, grid).nodes[usize::from(node.index)].step;
        assert_eq!((step, node.state_byte(step)), (1, 2));
        e[el::NODE_STATES + usize::from(node.index)] = 1;
        assert_eq!(grid_state(&e, grid).nodes[usize::from(node.index)].step, 0, "active: the state byte says");
    }

    #[test]
    fn a_short_wallet_or_a_missing_node_changes_nothing() {
        let Some((content, g, node, _)) = weapon() else { panic!("no weapon") };
        let mut s = snapshot();
        with_instance(&mut s, content, 0x401, vec![0; el::BYTES]);
        let before = s.clone();
        assert_eq!(activate(&mut s, 0x401, node as i8).unwrap_err().status, Status::NoFunds);
        assert_eq!(s, before);
        assert_eq!(activate(&mut s, 0x401, g.nodes.len() as i8 + 1).unwrap_err().status, Status::Invalid);
        assert_eq!(activate(&mut s, 0x999, node as i8).unwrap_err().status, Status::NotFound);
    }

    #[test]
    fn an_802_switches_between_exclusive_nodes_for_free() {
        let Some((content, _, _, (a, b))) = weapon() else { panic!("no weapon") };
        let mut s = funded(content, 0x401);
        activate(&mut s, 0x401, a as i8).unwrap();
        // b is exclusive with the active a: the client would not send an 801 for it, nor do we take one.
        assert!(activate(&mut s, 0x401, b as i8).is_err());
        // b was never active, so it cannot be selected yet.
        assert_eq!(change_step(&mut s, 0x401, b as i8).unwrap_err().status, Status::NotAvailable);
        // Switch a off by selecting it again: refused (it is selected).
        assert!(change_step(&mut s, 0x401, a as i8).is_err());
        // Simulate b unlocked earlier and switched off (the attribute 802 keeps), then switch to it.
        s.set_attribute(&grid_attr(0x401), json!({ b.to_string(): 1 }));
        let glimmer = s.quantity(869);
        s.log.clear();
        change_step(&mut s, 0x401, b as i8).unwrap();
        assert_eq!(s.quantity(869), glimmer, "802 is free");
        let e = &s.elements[&0x401];
        assert_eq!((e[el::NODE_STATES + b as usize], e[el::NODE_STATES + a as usize]), (1, 0));
        assert_eq!(s.log, vec![super::super::snapshot::Touch::Item(0x401)], "the item only");
        // And back to a.
        change_step(&mut s, 0x401, a as i8).unwrap();
        assert_eq!(s.elements[&0x401][el::NODE_STATES + a as usize], 1);
    }

    /// D1_TALENT_802_PRELEVELED is process-wide: tests that read or set it take this lock.
    static KNOB: std::sync::Mutex<()> = std::sync::Mutex::new(());

    fn set_xp(s: &mut Snapshot, item: u64, xp: u32) {
        s.elements.get_mut(&item).unwrap()[el::XP..el::XP + 4].copy_from_slice(&xp.to_le_bytes());
    }

    #[test]
    fn an_802_for_a_pre_leveled_node_is_refused_unless_the_knob_is_on() {
        let _g = KNOB.lock().unwrap_or_else(|e| e.into_inner());
        let Some((content, _, _, (a, b))) = weapon() else { panic!("no weapon") };
        let mut s = funded(content, 0x401);
        activate(&mut s, 0x401, a as i8).unwrap();
        set_xp(&mut s, 0x401, 100_000);

        // Knob off (default): the old refusal holds even though the item has XP.
        std::env::remove_var("D1_TALENT_802_PRELEVELED");
        assert_eq!(change_step(&mut s, 0x401, b as i8).unwrap_err().status, Status::NotAvailable);
        assert_eq!(s.elements[&0x401][el::NODE_STATES + a as usize], 1, "nothing changed");

        // Knob on, 0 XP: still refused.
        std::env::set_var("D1_TALENT_802_PRELEVELED", "1");
        let mut zero = funded(content, 0x402);
        activate(&mut zero, 0x402, a as i8).unwrap();
        assert_eq!(change_step(&mut zero, 0x402, b as i8).unwrap_err().status, Status::NotAvailable);

        // Knob on, XP and an active exclusive peer: accepted, free, the peer is remembered.
        let glimmer = s.quantity(869);
        s.log.clear();
        change_step(&mut s, 0x401, b as i8).unwrap();
        std::env::remove_var("D1_TALENT_802_PRELEVELED");
        assert_eq!(s.quantity(869), glimmer, "802 is free");
        let e = &s.elements[&0x401];
        assert_eq!((e[el::NODE_STATES + b as usize], e[el::NODE_STATES + a as usize]), (1, 0));
        assert_eq!(s.log, vec![super::super::snapshot::Touch::Item(0x401)], "the item only");
        assert_eq!(s.attribute(&grid_attr(0x401)).and_then(|v| v.get(a.to_string())).and_then(Value::as_u64), Some(1));
    }

    #[test]
    fn the_pre_leveled_802_is_never_a_free_activation() {
        let _g = KNOB.lock().unwrap_or_else(|e| e.into_inner());
        let Some((content, g, free, (a, b))) = weapon() else { panic!("no weapon") };
        std::env::set_var("D1_TALENT_802_PRELEVELED", "1");

        // No exclusive peer active: a node of the pair is refused (it would be a free 801).
        let mut s = funded(content, 0x401);
        set_xp(&mut s, 0x401, 100_000);
        assert_eq!(change_step(&mut s, 0x401, b as i8).unwrap_err().status, Status::NotAvailable);
        // A node with no exclusive set at all is refused too.
        assert_eq!(change_step(&mut s, 0x401, free as i8).unwrap_err().status, Status::NotAvailable);
        assert_eq!(s.elements[&0x401][el::NODE_STATES..el::NODE_STATES + el::NODE_STATE_COUNT], [0u8; el::NODE_STATE_COUNT]);

        // A switch to a node above the item's grid level is refused: give peer `a` an active byte
        // and a high-level exclusive node, where the grid has one.
        let high = g.nodes.iter().find(|n| n.grid_level > 0 && !n.exclusive_with.is_empty() && (n.index as usize) < el::NODE_STATE_COUNT
            && n.exclusive_with.iter().all(|x| (*x as usize) < el::NODE_STATE_COUNT));
        if let Some(high) = high {
            let mut low = funded(content, 0x402);
            let mut e = low.elements[&0x402].clone();
            e[el::NODE_STATES + high.exclusive_with[0] as usize] = 1;
            low.set_element(0x402, e);
            set_xp(&mut low, 0x402, 1);
            assert!(grid_state(&low.elements[&0x402], g).level().unwrap_or(0) < high.grid_level);
            assert_eq!(change_step(&mut low, 0x402, high.index as i8).unwrap_err().status, Status::NotAvailable);
        }
        std::env::remove_var("D1_TALENT_802_PRELEVELED");
        let _ = a;
    }

    #[test]
    fn a_glimmer_only_cost_charges_glimmer_only_and_a_free_step_nothing() {
        let Some((content, _, node, _)) = weapon() else { panic!("no weapon") };
        let mut s = funded(content, 0x401);
        activate_with(&mut s, 0x401, node as i8, &priced(content, &[0], &[&[(held(GLIMMER), 50)]])).unwrap();
        assert_eq!((s.quantity(869), s.quantity(held(WEAPON_PARTS))), (950, 25));
        let mut s = funded(content, 0x401);
        activate_with(&mut s, 0x401, node as i8, &priced(content, &[], &[])).unwrap();
        assert_eq!(s.log, vec![super::super::snapshot::Touch::Item(0x401)], "nothing charged");
    }

    #[test]
    fn several_materials_are_all_taken_or_none() {
        let Some((content, _, node, _)) = weapon() else { panic!("no weapon") };
        let spinmetal = held(2_882_093_969);
        let c = priced(content, &[0], &[&[(held(GLIMMER), 400), (held(WEAPON_PARTS), 5), (spinmetal, 5)]]);
        let mut s = funded(content, 0x401);
        let before = s.clone();
        assert_eq!(activate_with(&mut s, 0x401, node as i8, &c).unwrap_err().status, Status::NoFunds);
        assert_eq!(s, before);
        s.give(spinmetal, 7, 200).unwrap();
        activate_with(&mut s, 0x401, node as i8, &c).unwrap();
        assert_eq!((s.quantity(869), s.quantity(held(WEAPON_PARTS)), s.quantity(spinmetal)), (600, 20, 2));
    }

    #[test]
    fn the_elements_variant_byte_picks_one_of_four_sets() {
        let Some((content, _, node, _)) = weapon() else { panic!("no weapon") };
        let rows: Vec<[(u16, u32); 1]> = (1..=4).map(|n| [(held(GLIMMER), n)]).collect();
        let rows: Vec<&[(u16, u32)]> = rows.iter().map(|r| &r[..]).collect();
        let c = priced(content, &[0, 1, 2, 3], &rows);
        for variant in 0..=4u8 {
            let mut s = funded(content, 0x401);
            s.elements.get_mut(&0x401).unwrap()[el::VARIANT] = variant;
            let before = s.clone();
            let r = activate_with(&mut s, 0x401, node as i8, &c);
            if variant < 4 {
                r.unwrap();
                assert_eq!(s.quantity(869), 999 - u32::from(variant));
            } else {
                assert_eq!(r.unwrap_err().status, Status::NotAvailable);
                assert_eq!(s, before);
            }
        }
    }

    #[test]
    fn content_that_cannot_be_read_refuses_the_801() {
        let Some((content, _, node, _)) = weapon() else { panic!("no weapon") };
        let mut s = funded(content, 0x401);
        let before = s.clone();
        let r = activate_with(&mut s, 0x401, node as i8, &Entries(Default::default())).unwrap_err();
        assert!(r.why.contains("cannot be read from content"), "{}", r.why);
        assert_eq!(s, before);
    }

    #[test]
    fn subclass_nodes_are_free_without_content() {
        let t = tables();
        let (index, node) = t
            .items
            .values()
            .filter(|d| d.bucket == SUBCLASS_BUCKET)
            .filter_map(|d| {
                let n = t.grids.get(&d.talent_grid)?.nodes.iter().find(|n| !n.is_random && n.grid_level == 0 && n.prerequisites.is_empty() && n.exclusive_with.is_empty() && n.index < 36)?;
                Some((crate::content::item_index(d.hash)?, n.index))
            })
            .min()
            .expect("a subclass with a level-0 node");
        let mut s = snapshot();
        with_instance(&mut s, index, 0x401, vec![0; el::BYTES]);
        s.log.clear();
        activate_with(&mut s, 0x401, node as i8, &Entries(Default::default())).unwrap();
        assert_eq!(s.log, vec![super::super::snapshot::Touch::Item(0x401)], "nothing charged");
    }
}
