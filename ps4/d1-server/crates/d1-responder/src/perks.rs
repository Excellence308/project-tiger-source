// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Native Rust perk, subclass ability, and derived armor stat derivation.
//!
//! Replaces the `python3 tools/item_manager/rebuild_perks.py` subprocess and its 12 s
//! `PERK_JOIN_DELAY` with in-process derivation using:
//! * the embedded 56578 stat curves (`crate::content::stat_curves()`), and
//! * the owned 56578 talent grid blobs (table `0x80A5E227` and each grid's definition),
//!   read from the content cache and cached in memory.
//!
//! Layout provenance: build 56578 content structures documented in
//! `tools/ps4_setup/d1-talent-grid.py` and `tools/item_manager/rebuild_perks.py`.

use std::collections::{BTreeMap, HashMap, HashSet};
use std::path::PathBuf;
use std::sync::{Arc, Mutex, OnceLock};

pub const GRID_TABLE_TAG: u32 = 0x80A5_E227;
pub const NO_SET: u32 = 0x811C_9DC5;
pub const NO_ABILITY: u8 = 0xFF;
pub const ABILITY_SLOTS: usize = 5;
pub const TAG_ABILITY_LIST: u32 = 0x8080_18E8;
pub const TAG_STEP_LIST: u32 = 0x8080_16DE;
pub const TAG_STAT_LIST: u32 = 0x8080_1787;
pub const TAG_PERK_LIST: u32 = 0x8080_4628;
const NODE_SIZE: usize = 0x40;

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ItemGridInput {
    pub grid: u16,
    /// `(node_index, state_byte)` for every active node (state byte > 0).
    pub active: Vec<(usize, u8)>,
    pub roll: [u8; 8],
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct StatItemInput {
    pub eq_idx: usize,
    pub grid: ItemGridInput,
    pub level: i32,
    pub curve_off: i16,
}

/// What an equipment slot held when snapshotted from the store.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum SlotInput<T> {
    Empty,
    Ready(T),
    Failed,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct NativePerkSpecs {
    pub subclass: SlotInput<ItemGridInput>,
    pub primary: SlotInput<ItemGridInput>,
    pub special: SlotInput<ItemGridInput>,
    pub heavy: SlotInput<ItemGridInput>,
    pub armor: Vec<(usize, SlotInput<StatItemInput>)>,
}

/// Output of native perk/ability/stat derivation, ready to write into decoded `f0t1` and `f3`.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DerivedPerks {
    /// `(slot_index, ability_row, [16 option hashes])`.
    pub rows: Option<Vec<(usize, u8, [u32; 16])>>,
    pub char_perks: Vec<u16>,
    pub primary: Option<Vec<u16>>,
    pub special: Option<Vec<u16>>,
    pub heavy: Option<Vec<u16>>,
    pub stats: Vec<(u8, u32)>,
    pub derived: Vec<usize>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum RollKind {
    Option,
    Multi,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct NodeRoll {
    kind: RollKind,
    byte: i8,
    choices: usize,
}

#[derive(Clone, Debug)]
pub struct GridNode {
    pub index: usize,
    pub steps: usize,
    pub end: usize,
    pub set: u32,
    roll: Option<NodeRoll>,
}

/// Source of raw 56578 content entry blobs by tag (`0x80A5E227` and grid definitions).
pub trait GridLoader {
    fn load_entry(&self, tag: u32) -> anyhow::Result<Arc<Vec<u8>>>;
}

/// Default loader: reads from in-memory cache -> disk `content-cache/<tag:08x>.bin` ->
/// extracts once via served `d1-oracle oodle entry` on a cold cache miss (never spawns Python).
pub struct ContentCacheLoader;

impl ContentCacheLoader {
    fn cache_dir() -> PathBuf {
        if let Some(d) = std::env::var_os("D1_CONTENT_CACHE").filter(|v| !v.is_empty()) {
            return PathBuf::from(d);
        }
        if let Some(d) = std::env::var_os("D1_STAGING").filter(|v| !v.is_empty()) {
            return PathBuf::from(d).join("content-cache");
        }
        if let Some(d) = std::env::var_os("D1_ORACLE_WORKDIR").filter(|v| !v.is_empty()) {
            return PathBuf::from(d).join("content-cache");
        }
        std::env::temp_dir().join("d1-content-cache")
    }

    fn mem_cache() -> &'static Mutex<HashMap<u32, Arc<Vec<u8>>>> {
        static C: OnceLock<Mutex<HashMap<u32, Arc<Vec<u8>>>>> = OnceLock::new();
        C.get_or_init(Default::default)
    }
}

impl GridLoader for ContentCacheLoader {
    fn load_entry(&self, tag: u32) -> anyhow::Result<Arc<Vec<u8>>> {
        if let Some(hit) = Self::mem_cache().lock().ok().and_then(|c| c.get(&tag).cloned()) {
            return Ok(hit);
        }
        let dir = Self::cache_dir();
        let path = dir.join(format!("{tag:08x}.bin"));
        let bytes = if path.is_file() {
            std::fs::read(&path)?
        } else {
            std::fs::create_dir_all(&dir)?;
            let oracle = crate::vendor::oracle_path();
            let mut cmd = crate::oracle_proc::Command::new(&oracle);
            cmd.args(["oodle", "entry", "--tag", &format!("{tag:#010x}"), "-o"])
                .arg(&path);
            let out = cmd.output()?;
            if !out.status.success() || !path.is_file() {
                anyhow::bail!(
                    "could not extract content entry {tag:#010x}: {}",
                    String::from_utf8_lossy(&out.stderr).trim()
                );
            }
            std::fs::read(&path)?
        };
        let arc = Arc::new(bytes);
        if let Ok(mut c) = Self::mem_cache().lock() {
            c.insert(tag, Arc::clone(&arc));
        }
        Ok(arc)
    }
}

fn u16_le(b: &[u8], off: usize) -> Option<u16> {
    Some(u16::from_le_bytes(b.get(off..off + 2)?.try_into().ok()?))
}

fn u32_le(b: &[u8], off: usize) -> Option<u32> {
    Some(u32::from_le_bytes(b.get(off..off + 4)?.try_into().ok()?))
}

fn u64_le(b: &[u8], off: usize) -> Option<u64> {
    Some(u64::from_le_bytes(b.get(off..off + 8)?.try_into().ok()?))
}

fn f32_le(b: &[u8], off: usize) -> Option<f32> {
    Some(f32::from_le_bytes(b.get(off..off + 4)?.try_into().ok()?))
}

/// Look up a grid's definition tag in the `0x80A5E227` grid table blob.
pub fn definition_tag(table: &[u8], grid: u16) -> anyhow::Result<u32> {
    let count = u64_le(table, 8).ok_or_else(|| anyhow::anyhow!("grid table too short for count"))?;
    let rel = u64_le(table, 0x10).ok_or_else(|| anyhow::anyhow!("grid table too short for offset"))?;
    anyhow::ensure!(u64::from(grid) < count, "grid {grid} is outside the table ({count} rows)");
    let rows = (8usize + 0x18usize)
        .checked_add(usize::try_from(rel)?)
        .ok_or_else(|| anyhow::anyhow!("grid table offset overflow"))?;
    let at = rows + 0x18 * usize::from(grid) + 0x10;
    u32_le(table, at).ok_or_else(|| anyhow::anyhow!("grid {grid} row past end of table"))
}

fn node_roll(d: &[u8], n: usize) -> Option<NodeRoll> {
    let count = u64_le(d, n + 0x18)?;
    let pointer = u64_le(d, n + 0x28)?;
    let byte = if pointer != 0 {
        let at = (n + 0x28).checked_add(usize::try_from(pointer).ok()?)?;
        *d.get(at)? as i8
    } else {
        -1
    };
    if count == 1 {
        let steps_rel = usize::try_from(u64_le(d, n + 0x20)?).ok()?;
        let opt_at = (n + 0x20).checked_add(steps_rel)?.checked_add(0x10)?;
        let options = u32_le(d, opt_at)? as usize;
        (options > 1).then_some(NodeRoll { kind: RollKind::Option, byte, choices: options })
    } else if pointer != 0 && count > 1 {
        Some(NodeRoll { kind: RollKind::Multi, byte, choices: usize::try_from(count).ok()? })
    } else {
        None
    }
}

/// Parse the nodes of a talent grid definition blob.
pub fn parse_grid_nodes(d: &[u8]) -> anyhow::Result<Vec<GridNode>> {
    let count = usize::try_from(
        u64_le(d, 0x10).ok_or_else(|| anyhow::anyhow!("grid definition too short for node count"))?,
    )?;
    let rel = usize::try_from(
        u64_le(d, 0x18).ok_or_else(|| anyhow::anyhow!("grid definition too short for nodes offset"))?,
    )?;
    let first = 0x18usize
        .checked_add(rel)
        .and_then(|v| v.checked_add(0x10))
        .ok_or_else(|| anyhow::anyhow!("grid node array offset overflow"))?;
    let mut nodes = Vec::with_capacity(count);
    for i in 0..count {
        let n = first + NODE_SIZE * i;
        let steps_rel = usize::try_from(
            u64_le(d, n + 0x20).ok_or_else(|| anyhow::anyhow!("grid node {i} truncated"))?,
        )?;
        let steps = (n + 0x20)
            .checked_add(steps_rel)
            .ok_or_else(|| anyhow::anyhow!("grid node {i} steps offset overflow"))?;
        let set = u32_le(d, n + 0x38).ok_or_else(|| anyhow::anyhow!("grid node {i} missing set"))?;
        nodes.push(GridNode { index: i, steps, end: d.len(), set, roll: node_roll(d, n) });
    }
    let mut starts: Vec<usize> = nodes.iter().map(|n| n.steps).collect();
    starts.sort_unstable();
    for n in &mut nodes {
        n.end = starts.iter().copied().find(|&s| s > n.steps).unwrap_or(d.len()).min(d.len());
    }
    Ok(nodes)
}

fn lists_in(blob: &[u8], start: usize, end: usize) -> Vec<(u32, usize, usize)> {
    let mut found = Vec::new();
    let mut o = start;
    let limit = end.min(blob.len());
    while o + 12 <= limit {
        if let (Some(count), Some(tag)) = (u64_le(blob, o), u32_le(blob, o + 8)) {
            if (tag >> 16) == 0x8080 && count > 0 && count < 64 {
                found.push((tag, o + 16, count as usize));
            }
        }
        o += 4;
    }
    found
}

fn roll_step(node: &GridNode, roll_bytes: &[u8; 8], state_byte: Option<u8>) -> usize {
    let Some(r) = node.roll else { return 0 };
    if r.choices == 0 {
        return 0;
    }
    if r.kind == RollKind::Multi {
        if let Some(st) = state_byte.filter(|&s| s > 0) {
            return (usize::from(st) - 1).min(r.choices - 1);
        }
    }
    if r.byte < 0 {
        return if r.kind == RollKind::Option { r.choices - 1 } else { 0 };
    }
    let idx = r.byte as usize;
    if idx < roll_bytes.len() {
        usize::from(roll_bytes[idx]) % r.choices
    } else {
        0
    }
}

fn dedup_perks(plist: &[u16], limit: usize) -> Vec<u16> {
    let mut out = Vec::new();
    let mut seen = HashSet::new();
    for &p in plist {
        if p != 256 && seen.insert(p) && out.len() < limit {
            out.push(p);
        }
    }
    out
}

fn perks_from_parsed(
    d: &[u8],
    nodes: &[GridNode],
    input: &ItemGridInput,
    limit: usize,
) -> Vec<u16> {
    let states: HashMap<usize, u8> = input.active.iter().copied().collect();
    let mut collected = Vec::new();
    for n in nodes {
        if !states.contains_key(&n.index) {
            continue;
        }
        let s0 = n.steps;
        let s1 = n.end.min(d.len());
        let mut steps_cnt = 1usize;
        let mut perk_lists: Vec<Vec<u16>> = Vec::new();
        let mut p = s0;
        while p + 8 <= s1 {
            if let Some(t) = u32_le(d, p) {
                if t == TAG_STEP_LIST && p >= 8 {
                    if let Some(c) = u64_le(d, p - 8) {
                        steps_cnt = c as usize;
                    }
                } else if t == TAG_PERK_LIST && p >= 8 {
                    if let Some(cnt) = u64_le(d, p - 8).map(|c| c as usize) {
                        if cnt > 0 && cnt < 64 && p + 8 + cnt * 2 <= s1 {
                            let perks: Vec<u16> = (0..cnt)
                                .filter_map(|k| u16_le(d, p + 8 + k * 2))
                                .collect();
                            perk_lists.push(perks);
                        }
                    }
                }
            }
            p += 4;
        }
        if perk_lists.is_empty() {
            continue;
        }
        let step_idx = roll_step(n, &input.roll, states.get(&n.index).copied());
        let chosen = if steps_cnt > 1 && perk_lists.len() == steps_cnt {
            &perk_lists[step_idx]
        } else if perk_lists.len() == 1 {
            &perk_lists[0]
        } else if step_idx < perk_lists.len() {
            &perk_lists[step_idx]
        } else {
            &perk_lists[0]
        };
        collected.extend_from_slice(chosen);
    }
    dedup_perks(&collected, limit)
}

fn abilities_from_parsed(
    d: &[u8],
    nodes: &[GridNode],
    active: &[usize],
) -> anyhow::Result<Vec<(usize, u8, Vec<u32>)>> {
    for &i in active {
        anyhow::ensure!(i < nodes.len(), "active node index {i} out of range (0..{})", nodes.len());
    }
    let mut rows: HashMap<usize, u8> = HashMap::new();
    let mut options: Vec<(u32, u8)> = Vec::new();
    for &i in active {
        let n = &nodes[i];
        for (ltag, at, count) in lists_in(d, n.steps, n.end) {
            if ltag != TAG_ABILITY_LIST {
                continue;
            }
            for k in 0..count {
                let e = at + 16 * k;
                if e + 16 > d.len() {
                    break;
                }
                let option = u32_le(d, e).unwrap_or(NO_SET);
                let target = d[e + 4];
                let row = d[e + 0xB];
                let slot = u32_le(d, e + 0xC).unwrap_or(u32::MAX) as usize;
                if row != NO_ABILITY && slot < ABILITY_SLOTS {
                    rows.entry(slot).or_insert(row);
                }
                if option != NO_SET && target != NO_ABILITY {
                    options.push((option, target));
                }
            }
        }
    }
    let mut out = Vec::with_capacity(ABILITY_SLOTS);
    for s in 0..ABILITY_SLOTS {
        let row = rows.get(&s).copied().unwrap_or(NO_ABILITY);
        let opts: Vec<u32> = options.iter().filter(|&&(_, r)| r == row).map(|&(o, _)| o).take(16).collect();
        out.push((s, row, opts));
    }
    Ok(out)
}

fn ability_options_from_parsed(d: &[u8], nodes: &[GridNode], active: &[usize]) -> Vec<(u32, u8)> {
    let mut out = Vec::new();
    for &i in active {
        let Some(n) = nodes.get(i) else { continue };
        for (ltag, at, count) in lists_in(d, n.steps, n.end) {
            if ltag != TAG_ABILITY_LIST {
                continue;
            }
            for k in 0..count {
                let e = at + 16 * k;
                if e + 5 > d.len() {
                    break;
                }
                let option = u32_le(d, e).unwrap_or(NO_SET);
                let target = d[e + 4];
                if option != NO_SET && target != NO_ABILITY {
                    out.push((option, target));
                }
            }
        }
    }
    out
}

fn merge_item_options(slots: &mut [(usize, u8, Vec<u32>)], pairs: &[(u32, u8)]) {
    for (_, row, opts) in slots.iter_mut() {
        for &(option, target) in pairs {
            if target == *row && !opts.contains(&option) && opts.len() < 16 {
                opts.push(option);
            }
        }
    }
}

/// Piecewise-linear curve interpolation matching `rebuild_perks.py::interp_curve`.
pub fn interp_curve(points: &[[i32; 2]], x: f64) -> f64 {
    if points.is_empty() {
        return 0.0;
    }
    if x <= f64::from(points[0][0]) {
        return f64::from(points[0][1]);
    }
    for pair in points.windows(2) {
        let (x0, y0) = (f64::from(pair[0][0]), f64::from(pair[0][1]));
        let (x1, y1) = (f64::from(pair[1][0]), f64::from(pair[1][1]));
        if x <= x1 {
            if x1 == x0 {
                return y1;
            }
            let t = (x - x0) / (x1 - x0);
            return y0 + t * (y1 - y0);
        }
    }
    f64::from(points[points.len() - 1][1])
}

/// Per-stat slot weight fractions from `stat-curves.json`: `stat_idx -> (eq_idx -> weight / total)`.
fn stat_slot_scales() -> HashMap<u8, HashMap<usize, f64>> {
    let mut out = HashMap::new();
    for curve in crate::content::stat_curves() {
        if curve.slot_weights.is_empty() {
            continue;
        }
        let total: f64 = curve.slot_weights.iter().map(|w| f64::from(w[1])).sum();
        if total > 0.0 {
            let map: HashMap<usize, f64> = curve
                .slot_weights
                .iter()
                .map(|w| (usize::from(w[0] >> 8), f64::from(w[1]) / total))
                .collect();
            out.insert(curve.index, map);
        }
    }
    out
}

fn curve_points(stat_idx: u8) -> Option<&'static [[i32; 2]]> {
    crate::content::stat_curves()
        .iter()
        .find(|c| c.index == stat_idx && !c.points.is_empty())
        .map(|c| c.points.as_slice())
}

fn derive_item_stats(
    slot_scales: &HashMap<u8, HashMap<usize, f64>>,
    item: &StatItemInput,
    parsed: Option<(&[u8], &[GridNode])>,
) -> Option<BTreeMap<u8, u32>> {
    let eff_level = f64::from(item.level) + (f64::from(item.curve_off) / 10.0).clamp(-10.0, 25.0);
    let armor_slots = slot_scales.get(&5)?;
    let def_points = curve_points(1)?;
    if !armor_slots.contains_key(&item.eq_idx) {
        return None;
    }
    let mut totals = BTreeMap::new();
    totals.insert(1u8, interp_curve(def_points, eff_level).round_ties_even().max(0.0) as u32);

    let Some((d, nodes)) = parsed else {
        return Some(totals);
    };
    if item.grid.grid == 0xFFFF || item.grid.active.is_empty() {
        return Some(totals);
    }
    let states: HashMap<usize, u8> = item.grid.active.iter().copied().collect();
    for n in nodes {
        if !states.contains_key(&n.index) {
            continue;
        }
        let s0 = n.steps;
        let s1 = n.end.min(d.len());
        let mut stat_lists: Vec<Vec<(u8, u8, f32, f32)>> = Vec::new();
        let mut p = s0;
        while p + 8 <= s1 {
            if u32_le(d, p) == Some(TAG_STAT_LIST) && p >= 8 {
                if let Some(cnt) = u64_le(d, p - 8).map(|c| c as usize) {
                    if p + 8 + cnt * 16 <= s1 {
                        let mut entries = Vec::with_capacity(cnt);
                        for k in 0..cnt {
                            let e = p + 8 + k * 16;
                            let fmin = f32_le(d, e + 4).unwrap_or(0.0);
                            let fmax = f32_le(d, e + 8).unwrap_or(0.0);
                            let packed = u32_le(d, e + 12).unwrap_or(0);
                            entries.push(((packed & 0xFF) as u8, ((packed >> 8) & 0xFF) as u8, fmin, fmax));
                        }
                        stat_lists.push(entries);
                    }
                }
            }
            p += 4;
        }
        if stat_lists.is_empty() {
            continue;
        }
        let step_idx = roll_step(n, &item.grid.roll, states.get(&n.index).copied());
        let chosen = if step_idx < stat_lists.len() { &stat_lists[step_idx] } else { &stat_lists[0] };
        for &(stat_idx, roll_slot, fmin, fmax) in chosen {
            if !matches!(stat_idx, 5 | 6 | 7) {
                continue;
            }
            let scale = slot_scales
                .get(&stat_idx)
                .and_then(|m| m.get(&item.eq_idx))
                .copied()
                .unwrap_or(0.0);
            if scale <= 0.0 {
                continue;
            }
            let weight = if usize::from(roll_slot) < 8 {
                f64::from(fmin) + f64::from(fmax - fmin) * (f64::from(item.grid.roll[usize::from(roll_slot)]) / 255.0)
            } else {
                f64::from(fmin)
            };
            let budget = curve_points(stat_idx).map_or(0.0, |pts| interp_curve(pts, eff_level)) * scale;
            let val = (budget * weight).round_ties_even().max(0.0) as u32;
            *totals.entry(stat_idx).or_insert(0) += val;
        }
    }
    Some(totals)
}

fn subclass_stats_from_parsed(
    d: &[u8],
    nodes: &[GridNode],
    input: &ItemGridInput,
) -> BTreeMap<u8, u32> {
    let mut totals = BTreeMap::from([(2u8, 0u32), (3u8, 0u32), (4u8, 0u32)]);
    if input.grid == 0xFFFF || input.active.is_empty() {
        return totals;
    }
    let states: HashMap<usize, u8> = input.active.iter().copied().collect();
    for n in nodes {
        if !states.contains_key(&n.index) {
            continue;
        }
        let s0 = n.steps;
        let s1 = n.end.min(d.len());
        let mut stat_lists: Vec<Vec<(u8, u8, f32, f32)>> = Vec::new();
        let mut p = s0;
        while p + 8 <= s1 {
            if u32_le(d, p) == Some(TAG_STAT_LIST) && p >= 8 {
                if let Some(cnt) = u64_le(d, p - 8).map(|c| c as usize) {
                    if p + 8 + cnt * 16 <= s1 {
                        let mut entries = Vec::with_capacity(cnt);
                        for k in 0..cnt {
                            let e = p + 8 + k * 16;
                            let fmin = f32_le(d, e + 4).unwrap_or(0.0);
                            let fmax = f32_le(d, e + 8).unwrap_or(0.0);
                            let packed = u32_le(d, e + 12).unwrap_or(0);
                            entries.push(((packed & 0xFF) as u8, ((packed >> 8) & 0xFF) as u8, fmin, fmax));
                        }
                        stat_lists.push(entries);
                    }
                }
            }
            p += 4;
        }
        if stat_lists.is_empty() {
            continue;
        }
        let step_idx = roll_step(n, &input.roll, states.get(&n.index).copied());
        let chosen = if step_idx < stat_lists.len() { &stat_lists[step_idx] } else { &stat_lists[0] };
        for &(key, roll_slot, fmin, fmax) in chosen {
            if let Some(slot) = totals.get_mut(&key) {
                let weight = if usize::from(roll_slot) < 8 {
                    f64::from(fmin) + f64::from(fmax - fmin) * (f64::from(input.roll[usize::from(roll_slot)]) / 255.0)
                } else {
                    f64::from(fmin)
                };
                *slot += weight.round_ties_even().max(0.0) as u32;
            }
        }
    }
    totals
}

struct GridCache<'a> {
    loader: &'a dyn GridLoader,
    table: Option<Arc<Vec<u8>>>,
    parsed: HashMap<u16, (Arc<Vec<u8>>, Vec<GridNode>)>,
}

impl<'a> GridCache<'a> {
    fn new(loader: &'a dyn GridLoader) -> Self {
        Self { loader, table: None, parsed: HashMap::new() }
    }

    fn get(&mut self, grid: u16) -> anyhow::Result<&(Arc<Vec<u8>>, Vec<GridNode>)> {
        if !self.parsed.contains_key(&grid) {
            if self.table.is_none() {
                self.table = Some(self.loader.load_entry(GRID_TABLE_TAG)?);
            }
            let def_tag = definition_tag(self.table.as_ref().unwrap(), grid)?;
            let blob = self.loader.load_entry(def_tag)?;
            let nodes = parse_grid_nodes(&blob)?;
            self.parsed.insert(grid, (blob, nodes));
        }
        Ok(self.parsed.get(&grid).unwrap())
    }
}

/// Derive subclass ability rows, sandbox perk tables, and armor/subclass stats natively in Rust.
pub fn derive_native(
    specs: &NativePerkSpecs,
    loader: &dyn GridLoader,
    armor_ability_options: bool,
) -> anyhow::Result<DerivedPerks> {
    let slot_scales = stat_slot_scales();
    let mut cache = GridCache::new(loader);

    let mut slots: Option<Vec<(usize, u8, Vec<u32>)>> = None;
    let mut char_perks_raw: Vec<u16> = Vec::new();

    if let SlotInput::Ready(sub) = &specs.subclass {
        if sub.grid != 0xFFFF {
            let (d, nodes) = cache.get(sub.grid)?;
            let active_idx: Vec<usize> = sub.active.iter().map(|&(i, _)| i).collect();
            slots = Some(abilities_from_parsed(d, nodes, &active_idx)?);
            char_perks_raw.extend(perks_from_parsed(d, nodes, sub, 32));
        }
    }

    for (_, slot) in &specs.armor {
        let SlotInput::Ready(item) = slot else { continue };
        if item.grid.grid != 0xFFFF && !item.grid.active.is_empty() {
            let (d, nodes) = cache.get(item.grid.grid)?;
            char_perks_raw.extend(perks_from_parsed(d, nodes, &item.grid, 32));
            if armor_ability_options {
                if let Some(s) = slots.as_mut() {
                    let active_idx: Vec<usize> = item.grid.active.iter().map(|&(i, _)| i).collect();
                    let pairs = ability_options_from_parsed(d, nodes, &active_idx);
                    merge_item_options(s, &pairs);
                }
            }
        }
    }

    let mut agg: BTreeMap<u8, u32> = BTreeMap::from([(1, 0), (5, 0), (6, 0), (7, 0)]);
    let mut derived_items: Vec<usize> = Vec::new();
    let has_armor_items = specs.armor.iter().any(|(_, s)| matches!(s, SlotInput::Ready(_)));
    if has_armor_items {
        for (_, slot) in &specs.armor {
            let SlotInput::Ready(item) = slot else { continue };
            let got = if item.grid.grid != 0xFFFF && !item.grid.active.is_empty() {
                let (d, nodes) = cache.get(item.grid.grid)?;
                derive_item_stats(&slot_scales, item, Some((d, nodes)))
            } else {
                derive_item_stats(&slot_scales, item, None)
            };
            if let Some(stats) = got {
                derived_items.push(item.eq_idx);
                for (k, v) in stats {
                    *agg.entry(k).or_insert(0) += v;
                }
            }
        }
        if let SlotInput::Ready(sub) = &specs.subclass {
            if sub.grid != 0xFFFF {
                let (d, nodes) = cache.get(sub.grid)?;
                for (k, v) in subclass_stats_from_parsed(d, nodes, sub) {
                    agg.insert(k, v);
                }
            }
        }
    }

    let mut weapon_perks = |slot: &SlotInput<ItemGridInput>| -> anyhow::Result<Option<Vec<u16>>> {
        match slot {
            SlotInput::Ready(w) => {
                if w.grid == 0xFFFF || w.active.is_empty() {
                    Ok(Some(Vec::new()))
                } else {
                    let (d, nodes) = cache.get(w.grid)?;
                    Ok(Some(perks_from_parsed(d, nodes, w, 16)))
                }
            }
            SlotInput::Empty | SlotInput::Failed => Ok(None),
        }
    };

    let primary = weapon_perks(&specs.primary)?;
    let special = weapon_perks(&specs.special)?;
    let heavy = weapon_perks(&specs.heavy)?;

    let rows = slots.map(|v| {
        v.into_iter()
            .map(|(idx, row, opts)| {
                let mut words = [0u32; 16];
                for (k, w) in opts.into_iter().take(16).enumerate() {
                    words[k] = w;
                }
                (idx, row, words)
            })
            .collect()
    });
    let stats = if has_armor_items {
        agg.into_iter().collect()
    } else {
        Vec::new()
    };

    Ok(DerivedPerks {
        rows,
        char_perks: dedup_perks(&char_perks_raw, 32),
        primary,
        special,
        heavy,
        stats,
        derived: derived_items,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    struct MemLoader(HashMap<u32, Arc<Vec<u8>>>);
    impl GridLoader for MemLoader {
        fn load_entry(&self, tag: u32) -> anyhow::Result<Arc<Vec<u8>>> {
            self.0.get(&tag).cloned().ok_or_else(|| anyhow::anyhow!("missing tag {tag:#010x}"))
        }
    }

    /// Build a synthetic `0x80A5E227` grid table mapping `grid_index -> def_tag`.
    fn make_grid_table(entries: &[(u16, u32)]) -> Vec<u8> {
        let count = entries.iter().map(|&(g, _)| u64::from(g) + 1).max().unwrap_or(0);
        let mut buf = vec![0u8; 0x20 + 0x18 * count as usize];
        buf[8..16].copy_from_slice(&count.to_le_bytes());
        buf[0x10..0x18].copy_from_slice(&0u64.to_le_bytes()); // rows start at 0x20
        for &(g, tag) in entries {
            let at = 0x20 + 0x18 * usize::from(g) + 0x10;
            buf[at..at + 4].copy_from_slice(&tag.to_le_bytes());
        }
        buf
    }

    /// Build a synthetic talent grid definition with one or more nodes and raw step payloads.
    fn make_grid_def(node_steps: &[(&[u8], u64, Option<i8>)]) -> Vec<u8> {
        let count = node_steps.len();
        let header_end = 0x28usize; // first = 0x18 + 0 + 0x10
        let nodes_end = header_end + NODE_SIZE * count;
        let mut buf = vec![0u8; nodes_end];
        buf[0x10..0x18].copy_from_slice(&(count as u64).to_le_bytes());
        buf[0x18..0x20].copy_from_slice(&0u64.to_le_bytes());
        for (i, (payload, step_count, roll_byte)) in node_steps.iter().enumerate() {
            let n = header_end + NODE_SIZE * i;
            let steps_at = buf.len();
            buf.extend_from_slice(payload);
            buf[n + 0x18..n + 0x20].copy_from_slice(&step_count.to_le_bytes());
            buf[n + 0x20..n + 0x28].copy_from_slice(&((steps_at - (n + 0x20)) as u64).to_le_bytes());
            buf[n + 0x38..n + 0x3C].copy_from_slice(&NO_SET.to_le_bytes());
            if let Some(rb) = roll_byte {
                let ptr_at = buf.len();
                buf.push(*rb as u8);
                buf[n + 0x28..n + 0x30].copy_from_slice(&((ptr_at - (n + 0x28)) as u64).to_le_bytes());
            }
        }
        buf
    }

    fn append_perk_list(buf: &mut Vec<u8>, perks: &[u16]) {
        while buf.len() % 4 != 0 {
            buf.push(0);
        }
        buf.extend_from_slice(&(perks.len() as u64).to_le_bytes());
        buf.extend_from_slice(&TAG_PERK_LIST.to_le_bytes());
        buf.extend_from_slice(&0u32.to_le_bytes());
        for &p in perks {
            buf.extend_from_slice(&p.to_le_bytes());
        }
        while buf.len() % 4 != 0 {
            buf.push(0);
        }
    }

    fn append_step_list(buf: &mut Vec<u8>, steps: u64) {
        while buf.len() % 4 != 0 {
            buf.push(0);
        }
        buf.extend_from_slice(&steps.to_le_bytes());
        buf.extend_from_slice(&TAG_STEP_LIST.to_le_bytes());
        buf.extend_from_slice(&0u32.to_le_bytes());
    }

    fn append_ability_list(buf: &mut Vec<u8>, entries: &[(u32, u8, u8, u32)]) {
        while buf.len() % 4 != 0 {
            buf.push(0);
        }
        buf.extend_from_slice(&(entries.len() as u64).to_le_bytes());
        buf.extend_from_slice(&TAG_ABILITY_LIST.to_le_bytes());
        buf.extend_from_slice(&0u32.to_le_bytes());
        for &(opt, target, row, slot) in entries {
            let mut e = [0u8; 16];
            e[0..4].copy_from_slice(&opt.to_le_bytes());
            e[4] = target;
            e[0xB] = row;
            e[0xC..0x10].copy_from_slice(&slot.to_le_bytes());
            buf.extend_from_slice(&e);
        }
    }

    fn append_stat_list(buf: &mut Vec<u8>, entries: &[(u8, u8, f32, f32)]) {
        while buf.len() % 4 != 0 {
            buf.push(0);
        }
        buf.extend_from_slice(&(entries.len() as u64).to_le_bytes());
        buf.extend_from_slice(&TAG_STAT_LIST.to_le_bytes());
        buf.extend_from_slice(&0u32.to_le_bytes());
        for &(stat_key, roll_slot, fmin, fmax) in entries {
            buf.extend_from_slice(&0u32.to_le_bytes());
            buf.extend_from_slice(&fmin.to_le_bytes());
            buf.extend_from_slice(&fmax.to_le_bytes());
            let packed = u32::from(stat_key) | (u32::from(roll_slot) << 8);
            buf.extend_from_slice(&packed.to_le_bytes());
        }
    }

    #[test]
    fn native_derivation_computes_abilities_perks_multistep_rolls_and_stats() {
        // Subclass grid (index 10): node 0 sets ability slot 0 -> row 7 with option 0x11223344,
        // grants perk 42 (plus 256 which must be filtered), and adds +2 Armor (stat 2).
        let mut sub_step = vec![0u8; 0x18];
        append_ability_list(&mut sub_step, &[(0x1122_3344, 7, 7, 0)]);
        append_perk_list(&mut sub_step, &[42, 256, 42]);
        append_stat_list(&mut sub_step, &[(2, 255, 2.0, 2.0)]);
        let sub_blob = make_grid_def(&[(&sub_step, 1, None)]);

        // Primary weapon grid (index 20): multi-step node 0 with 2 steps (perk 101 vs perk 202),
        // rolled by roll byte 1, overridden by state byte = 2 (step index 1 -> perk 202).
        let mut weap_step = vec![0u8; 0x18];
        append_step_list(&mut weap_step, 2);
        append_perk_list(&mut weap_step, &[101]);
        append_perk_list(&mut weap_step, &[202]);
        let weap_blob = make_grid_def(&[(&weap_step, 2, Some(1))]);

        // Armor helm grid (index 30, eq_idx 1): adds perk 77, exotic ability option 0x55667788 for row 7,
        // and Intellect (stat 5) roll weight 0.5..1.0 using roll byte 0.
        let mut helm_step = vec![0u8; 0x18];
        append_perk_list(&mut helm_step, &[77, 42]); // 42 duplicates subclass perk -> deduped
        append_ability_list(&mut helm_step, &[(0x5566_7788, 7, NO_ABILITY, 0xFFFF_FFFF)]);
        append_stat_list(&mut helm_step, &[(5, 0, 0.5, 1.0)]);
        let helm_blob = make_grid_def(&[(&helm_step, 1, None)]);

        let table = make_grid_table(&[(10, 0x80AA_0010), (20, 0x80AA_0020), (30, 0x80AA_0030)]);
        let loader = MemLoader(HashMap::from([
            (GRID_TABLE_TAG, Arc::new(table)),
            (0x80AA_0010, Arc::new(sub_blob)),
            (0x80AA_0020, Arc::new(weap_blob)),
            (0x80AA_0030, Arc::new(helm_blob)),
        ]));

        let specs = NativePerkSpecs {
            subclass: SlotInput::Ready(ItemGridInput { grid: 10, active: vec![(0, 1)], roll: [0; 8] }),
            primary: SlotInput::Ready(ItemGridInput { grid: 20, active: vec![(0, 2)], roll: [0; 8] }),
            special: SlotInput::Empty,
            heavy: SlotInput::Empty,
            armor: vec![(
                1,
                SlotInput::Ready(StatItemInput {
                    eq_idx: 1,
                    grid: ItemGridInput { grid: 30, active: vec![(0, 1)], roll: [255, 0, 0, 0, 0, 0, 0, 0] },
                    level: 60,
                    curve_off: 0,
                }),
            )],
        };

        let out = derive_native(&specs, &loader, true).unwrap();
        assert_eq!(out.char_perks, vec![42, 77], "subclass + armor perks deduped and 256 filtered");
        assert_eq!(out.primary, Some(vec![202]), "multi-step state byte 2 picks step index 1");
        assert_eq!(out.special, None);
        assert_eq!(out.derived, vec![1]);

        let rows = out.rows.expect("subclass ability rows");
        assert_eq!(rows[0].0, 0);
        assert_eq!(rows[0].1, 7);
        assert_eq!(rows[0].2[0], 0x1122_3344, "subclass option");
        assert_eq!(rows[0].2[1], 0x5566_7788, "exotic armor ability option merged into matching row");

        let stats: HashMap<u8, u32> = out.stats.into_iter().collect();
        assert_eq!(stats[&1], 400, "Defense at level 60 from embedded stat-curves.json");
        assert!(stats[&5] > 0, "Intellect derived from curve 5 + helm slot weight");
        assert_eq!(stats[&2], 2, "Subclass Armor stat +2");
    }
}
