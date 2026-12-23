// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Native Rust perk, subclass ability, and derived armor stat derivation.
//!
//! Replaces the `python3 tools/item_manager/rebuild_perks.py` subprocess with in-process
//! derivation using:
//! * the embedded 56578 stat curves (`crate::content::stat_curves()`), and
//! * the owned 56578 talent grid blobs (table `0x80A5E227` and each grid's definition),
//!   read from the content cache and cached in memory.
//!
//! Layout provenance: build 56578 content structures documented in
//! `tools/ps4_setup/d1-talent-grid.py` and `tools/item_manager/rebuild_perks.py`.

use std::collections::{BTreeMap, HashMap, HashSet};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex, OnceLock};

pub const GRID_TABLE_TAG: u32 = 0x80A5_E227;
/// The requirement sets: what a talent node step costs to activate.
pub const REQUIREMENT_TABLE_TAG: u32 = 0x80A5_E242;
pub const NO_SET: u32 = 0x811C_9DC5;
pub const NO_ABILITY: u8 = 0xFF;
pub const ABILITY_SLOTS: usize = 5;
pub const TAG_ABILITY_LIST: u32 = 0x8080_18E8;
pub const TAG_STEP_LIST: u32 = 0x8080_16DE;
pub const TAG_STAT_LIST: u32 = 0x8080_1787;
pub const TAG_PERK_LIST: u32 = 0x8080_4628;
const TAG_SET_LIST: u32 = 0x8080_45F1;
const TAG_REQUIREMENT_LIST: u32 = 0x8080_16F7;
const NODE_SIZE: usize = 0x40;
const STEP_SIZE: usize = 0x90;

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
        std::env::temp_dir().join("d1-content-cache")
    }

    fn mem_cache() -> &'static Mutex<HashMap<u32, Arc<Vec<u8>>>> {
        static C: OnceLock<Mutex<HashMap<u32, Arc<Vec<u8>>>>> = OnceLock::new();
        C.get_or_init(Default::default)
    }
}

impl ContentCacheLoader {
    /// A blob is kept in memory only once it parsed.
    fn load(tag: u32, extract: bool) -> anyhow::Result<Arc<Vec<u8>>> {
        if let Some(hit) = Self::mem_cache().lock().ok().and_then(|c| c.get(&tag).cloned()) {
            return Ok(hit);
        }
        let dir = Self::cache_dir();
        let bytes = if extract {
            disk_entry(&dir, tag)?
        } else {
            let path = dir.join(format!("{tag:08x}.bin"));
            cached(&path, |b| parses(tag, b), |_| anyhow::bail!("content entry {tag:#010x} is not cached yet"))?
        };
        let arc = Arc::new(bytes);
        if let Ok(mut c) = Self::mem_cache().lock() {
            c.insert(tag, Arc::clone(&arc));
        }
        Ok(arc)
    }
}

impl GridLoader for ContentCacheLoader {
    fn load_entry(&self, tag: u32) -> anyhow::Result<Arc<Vec<u8>>> {
        Self::load(tag, true)
    }
}

/// What is already extracted, and nothing more: for the equip path, which must not wait on the
/// oracle (up to a minute for each entry).
pub struct CachedContent;

impl GridLoader for CachedContent {
    fn load_entry(&self, tag: u32) -> anyhow::Result<Arc<Vec<u8>>> {
        ContentCacheLoader::load(tag, false)
    }
}

/// Whether `b` reads as the entry `tag` names: the grid or requirement table, else a grid definition.
fn parses(tag: u32, b: &[u8]) -> anyhow::Result<()> {
    if tag == REQUIREMENT_TABLE_TAG {
        let last = u64_le(b, 8).and_then(|count| usize::try_from(count.checked_sub(1)?).ok());
        return requirement_set(b, last.ok_or_else(|| anyhow::anyhow!("the requirement table has no rows"))?).map(drop);
    }
    if tag != GRID_TABLE_TAG {
        return parse_grid_nodes(b).map(drop);
    }
    let last = u64_le(b, 8)
        .and_then(|count| u16::try_from(count.checked_sub(1)?).ok())
        .ok_or_else(|| anyhow::anyhow!("the grid table has no usable row count"))?;
    definition_tag(b, last).map(drop)
}

/// `<dir>/<tag>.bin`, extracted by the oracle when it is not there yet.
fn disk_entry(dir: &Path, tag: u32) -> anyhow::Result<Vec<u8>> {
    std::fs::create_dir_all(dir)?;
    cached(&dir.join(format!("{tag:08x}.bin")), |b| parses(tag, b), |out| {
        let mut cmd = crate::oracle_proc::Command::new(&crate::vendor::oracle_path());
        cmd.args(["oodle", "entry", "--tag", &format!("{tag:#010x}"), "-o"]).arg(out);
        let run = cmd.output()?;
        anyhow::ensure!(
            run.status.success(),
            "could not extract content entry {tag:#010x}: {}",
            String::from_utf8_lossy(&run.stderr).trim()
        );
        Ok(())
    })
}

/// Read `path`, or have `extract` write it first: into a name of its own beside it, renamed once
/// `parses` takes it, so a failed or interrupted extraction never leaves a part file under the tag.
/// A file there that does not parse is extracted again.
fn cached(
    path: &Path,
    parses: impl Fn(&[u8]) -> anyhow::Result<()>,
    extract: impl FnOnce(&Path) -> anyhow::Result<()>,
) -> anyhow::Result<Vec<u8>> {
    if let Some(bytes) = std::fs::read(path).ok().filter(|b| parses(b).is_ok()) {
        return Ok(bytes);
    }
    static NEXT: AtomicU64 = AtomicU64::new(0);
    let tmp = path.with_extension(format!("{}-{}.tmp", std::process::id(), NEXT.fetch_add(1, Ordering::Relaxed)));
    let got = extract(&tmp).and_then(|()| {
        let bytes = std::fs::read(&tmp)?;
        parses(&bytes).map_err(|e| e.context(format!("the extracted entry {}", path.display())))?;
        std::fs::rename(&tmp, path)?;
        Ok(bytes)
    });
    if got.is_err() {
        let _ = std::fs::remove_file(&tmp);
    }
    got
}

fn le<const N: usize>(b: &[u8], off: usize) -> Option<[u8; N]> {
    b.get(off..off.checked_add(N)?)?.try_into().ok()
}

fn u16_le(b: &[u8], off: usize) -> Option<u16> {
    le(b, off).map(u16::from_le_bytes)
}

fn u32_le(b: &[u8], off: usize) -> Option<u32> {
    le(b, off).map(u32::from_le_bytes)
}

fn u64_le(b: &[u8], off: usize) -> Option<u64> {
    le(b, off).map(u64::from_le_bytes)
}

fn f32_le(b: &[u8], off: usize) -> Option<f32> {
    le(b, off).map(f32::from_le_bytes)
}

/// Look up a grid's definition tag in the `0x80A5E227` grid table blob.
pub fn definition_tag(table: &[u8], grid: u16) -> anyhow::Result<u32> {
    let count = u64_le(table, 8).ok_or_else(|| anyhow::anyhow!("grid table too short for count"))?;
    let rel = u64_le(table, 0x10).ok_or_else(|| anyhow::anyhow!("grid table too short for offset"))?;
    anyhow::ensure!(u64::from(grid) < count, "grid {grid} is outside the table ({count} rows)");
    let rows = (8usize + 0x18usize)
        .checked_add(usize::try_from(rel)?)
        .ok_or_else(|| anyhow::anyhow!("grid table offset overflow"))?;
    let at = rows
        .checked_add(0x18 * usize::from(grid) + 0x10)
        .ok_or_else(|| anyhow::anyhow!("grid table offset overflow"))?;
    u32_le(table, at).ok_or_else(|| anyhow::anyhow!("grid {grid} row past end of table"))
}

/// Where the self-relative pointer at `at` points.
fn pointed(d: &[u8], at: usize) -> anyhow::Result<usize> {
    u64_le(d, at)
        .and_then(|rel| at.checked_add(usize::try_from(rel).ok()?))
        .filter(|&to| to <= d.len())
        .ok_or_else(|| anyhow::anyhow!("bad pointer at {at:#x}"))
}

/// The `stride`-byte entries of the list at `at`: a 16-byte header (count, tag), then the entries.
fn list(d: &[u8], at: usize, count: u64, tag: u32, stride: usize) -> anyhow::Result<impl Iterator<Item = &[u8]>> {
    anyhow::ensure!(u64_le(d, at) == Some(count) && u32_le(d, at + 8) == Some(tag), "no list of {count} {tag:#010x} at {at:#x}");
    let bytes = usize::try_from(count)
        .ok()
        .and_then(|c| c.checked_mul(stride))
        .and_then(|len| d.get(at.checked_add(16)?..at.checked_add(16)?.checked_add(len)?))
        .ok_or_else(|| anyhow::anyhow!("the list at {at:#x} runs past the entry"))?;
    Ok(bytes.chunks_exact(stride))
}

/// The requirement sets of step `step` of node `node`, as rows of the requirement table: none
/// (free), one, or four of which the element's variant byte picks.
pub fn step_sets(d: &[u8], node: usize, step: usize) -> anyhow::Result<Vec<u16>> {
    let nodes = parse_grid_nodes(d)?;
    let n = nodes.get(node).ok_or_else(|| anyhow::anyhow!("the grid definition has no node {node}"))?;
    // `parse_grid_nodes` has checked the node array; `n.steps` is where its step list starts.
    let header = 0x28 + usize::try_from(u64_le(d, 0x18).unwrap_or(0))? + NODE_SIZE * node;
    let steps = u64_le(d, header + 0x18).unwrap_or(0);
    anyhow::ensure!((step as u64) < steps, "node {node} has no step {step} ({steps} steps)");
    let at = step
        .checked_mul(STEP_SIZE)
        .and_then(|o| n.steps.checked_add(0x10)?.checked_add(o))
        .filter(|&at| at.checked_add(STEP_SIZE).is_some_and(|end| end <= d.len()))
        .ok_or_else(|| anyhow::anyhow!("node {node} step {step} lies past the definition"))?;
    let count = u64_le(d, at + 0x20).unwrap_or(0);
    match count {
        0 => Ok(Vec::new()),
        1 | 4 => Ok(list(d, pointed(d, at + 0x28)?, count, TAG_SET_LIST, 2)?.filter_map(|e| u16_le(e, 0)).collect()),
        _ => anyhow::bail!("node {node} step {step} names {count} requirement sets"),
    }
}

/// Row `set` of the requirement table: `(item content index, quantity)`, all of them.
pub fn requirement_set(d: &[u8], set: usize) -> anyhow::Result<Vec<(u16, u32)>> {
    let count = u64_le(d, 8).ok_or_else(|| anyhow::anyhow!("requirement table too short"))?;
    anyhow::ensure!((set as u64) < count, "requirement set {set} is outside the table ({count} rows)");
    let row = set
        .checked_mul(16)
        .and_then(|o| pointed(d, 0x10).ok()?.checked_add(0x10)?.checked_add(o))
        .filter(|&row| row < d.len())
        .ok_or_else(|| anyhow::anyhow!("requirement set {set} lies past the table"))?;
    let head = pointed(d, row + 8)?;
    let entries = u64_le(d, head).ok_or_else(|| anyhow::anyhow!("requirement set {set} is truncated"))?;
    if entries == 0 {
        return Ok(Vec::new());
    }
    Ok(list(d, pointed(d, head + 8)?, entries, TAG_REQUIREMENT_LIST, 12)?
        .filter_map(|e| Some((u16_le(e, 0)?, u32_le(e, 4)?)))
        .collect())
}

/// What activating step `step` of node `node` of grid row `grid` costs an element whose variant byte
/// is `variant`, as `(item content index, quantity)`. Empty = free.
pub fn step_cost(loader: &dyn GridLoader, grid: u16, node: usize, step: usize, variant: u8) -> anyhow::Result<Vec<(u16, u32)>> {
    let definition = loader.load_entry(definition_tag(&loader.load_entry(GRID_TABLE_TAG)?, grid)?)?;
    let sets = step_sets(&definition, node, step)?;
    let set = match sets[..] {
        [] => return Ok(Vec::new()),
        [only] => only,
        _ => *sets.get(usize::from(variant)).ok_or_else(|| anyhow::anyhow!("variant {variant} is past the step's four requirement sets"))?,
    };
    requirement_set(&loader.load_entry(REQUIREMENT_TABLE_TAG)?, usize::from(set))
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
    anyhow::ensure!(
        count.checked_mul(NODE_SIZE).and_then(|n| n.checked_add(first)).is_some_and(|end| end <= d.len()),
        "grid definition: {count} nodes do not fit {} bytes",
        d.len()
    );
    let mut nodes = Vec::with_capacity(count);
    for i in 0..count {
        let n = first + NODE_SIZE * i;
        let steps_rel = usize::try_from(
            u64_le(d, n + 0x20).ok_or_else(|| anyhow::anyhow!("grid node {i} truncated"))?,
        )?;
        let steps = (n + 0x20)
            .checked_add(steps_rel)
            .filter(|&at| at <= d.len())
            .ok_or_else(|| anyhow::anyhow!("grid node {i} steps lie past the definition"))?;
        let _ = u32_le(d, n + 0x38).ok_or_else(|| anyhow::anyhow!("grid node {i} missing set"))?;
        nodes.push(GridNode { index: i, steps, end: d.len(), roll: node_roll(d, n) });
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
) -> anyhow::Result<Vec<u16>> {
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
        // The range rebuild_perks.py scans, here and in `stat_lists`.
        while p + 8 < s1 {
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
            perk_lists
                .get(step_idx)
                .ok_or_else(|| anyhow::anyhow!("grid node {}: roll {step_idx} is past its {steps_cnt} steps", n.index))?
        } else if perk_lists.len() == 1 {
            &perk_lists[0]
        } else if step_idx < perk_lists.len() {
            &perk_lists[step_idx]
        } else {
            &perk_lists[0]
        };
        collected.extend_from_slice(chosen);
    }
    Ok(dedup_perks(&collected, limit))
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

/// A node's stat lists `(stat, roll slot, min, max)`, as rebuild_perks.py reads them: a list may run
/// past the node's end, never past the blob's.
fn stat_lists(d: &[u8], s0: usize, s1: usize) -> anyhow::Result<Vec<Vec<(u8, u8, f32, f32)>>> {
    let mut lists = Vec::new();
    let mut p = s0;
    while p + 8 < s1 {
        if u32_le(d, p) == Some(TAG_STAT_LIST) && p >= 8 {
            let count = u64_le(d, p - 8).unwrap_or(u64::MAX);
            let entries = usize::try_from(count)
                .ok()
                .and_then(|c| c.checked_mul(16))
                .and_then(|bytes| bytes.checked_add(p + 8))
                .and_then(|end| d.get(p + 8..end))
                .ok_or_else(|| anyhow::anyhow!("a stat list of {count} entries runs past the definition"))?;
            lists.push(
                entries
                    .chunks_exact(16)
                    .map(|e| {
                        let packed = u32_le(e, 12).unwrap_or(0);
                        let (fmin, fmax) = (f32_le(e, 4).unwrap_or(0.0), f32_le(e, 8).unwrap_or(0.0));
                        ((packed & 0xFF) as u8, ((packed >> 8) & 0xFF) as u8, fmin, fmax)
                    })
                    .collect(),
            );
        }
        p += 4;
    }
    Ok(lists)
}

fn derive_item_stats(
    slot_scales: &HashMap<u8, HashMap<usize, f64>>,
    item: &StatItemInput,
    parsed: Option<(&[u8], &[GridNode])>,
) -> anyhow::Result<Option<BTreeMap<u8, u32>>> {
    let eff_level = f64::from(item.level) + (f64::from(item.curve_off) / 10.0).clamp(-10.0, 25.0);
    let (Some(armor_slots), Some(def_points)) = (slot_scales.get(&5), curve_points(1)) else { return Ok(None) };
    if !armor_slots.contains_key(&item.eq_idx) {
        return Ok(None);
    }
    let mut totals = BTreeMap::new();
    totals.insert(1u8, interp_curve(def_points, eff_level).round_ties_even().max(0.0) as u32);

    let Some((d, nodes)) = parsed else {
        return Ok(Some(totals));
    };
    if item.grid.grid == 0xFFFF || item.grid.active.is_empty() {
        return Ok(Some(totals));
    }
    let states: HashMap<usize, u8> = item.grid.active.iter().copied().collect();
    for n in nodes {
        if !states.contains_key(&n.index) {
            continue;
        }
        let s0 = n.steps;
        let s1 = n.end.min(d.len());
        let stat_lists = stat_lists(d, s0, s1)?;
        if stat_lists.is_empty() {
            continue;
        }
        let step_idx = roll_step(n, &item.grid.roll, states.get(&n.index).copied());
        let chosen = if step_idx < stat_lists.len() { &stat_lists[step_idx] } else { &stat_lists[0] };
        for &(stat_idx, roll_slot, fmin, fmax) in chosen {
            if !matches!(stat_idx, 5..=7) {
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
                f64::from(fmin) + (f64::from(fmax) - f64::from(fmin)) * (f64::from(item.grid.roll[usize::from(roll_slot)]) / 255.0)
            } else {
                f64::from(fmin)
            };
            let budget = curve_points(stat_idx).map_or(0.0, |pts| interp_curve(pts, eff_level)) * scale;
            let val = (budget * weight).round_ties_even().max(0.0) as u32;
            *totals.entry(stat_idx).or_insert(0) += val;
        }
    }
    Ok(Some(totals))
}

fn subclass_stats_from_parsed(
    d: &[u8],
    nodes: &[GridNode],
    input: &ItemGridInput,
) -> anyhow::Result<BTreeMap<u8, u32>> {
    let mut totals = BTreeMap::from([(2u8, 0u32), (3u8, 0u32), (4u8, 0u32)]);
    if input.grid == 0xFFFF || input.active.is_empty() {
        return Ok(totals);
    }
    let states: HashMap<usize, u8> = input.active.iter().copied().collect();
    for n in nodes {
        if !states.contains_key(&n.index) {
            continue;
        }
        let s0 = n.steps;
        let s1 = n.end.min(d.len());
        let stat_lists = stat_lists(d, s0, s1)?;
        if stat_lists.is_empty() {
            continue;
        }
        let step_idx = roll_step(n, &input.roll, states.get(&n.index).copied());
        let chosen = if step_idx < stat_lists.len() { &stat_lists[step_idx] } else { &stat_lists[0] };
        for &(key, roll_slot, fmin, fmax) in chosen {
            if let Some(slot) = totals.get_mut(&key) {
                let weight = if usize::from(roll_slot) < 8 {
                    f64::from(fmin) + (f64::from(fmax) - f64::from(fmin)) * (f64::from(input.roll[usize::from(roll_slot)]) / 255.0)
                } else {
                    f64::from(fmin)
                };
                *slot += weight.round_ties_even().max(0.0) as u32;
            }
        }
    }
    Ok(totals)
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
            char_perks_raw.extend(perks_from_parsed(d, nodes, sub, 32)?);
        }
    }

    for (_, slot) in &specs.armor {
        let SlotInput::Ready(item) = slot else { continue };
        if item.grid.grid != 0xFFFF && !item.grid.active.is_empty() {
            let (d, nodes) = cache.get(item.grid.grid)?;
            char_perks_raw.extend(perks_from_parsed(d, nodes, &item.grid, 32)?);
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
                derive_item_stats(&slot_scales, item, Some((d, nodes)))?
            } else {
                derive_item_stats(&slot_scales, item, None)?
            };
            if let Some(stats) = got {
                derived_items.push(item.eq_idx);
                for (k, v) in stats {
                    *agg.entry(k).or_insert(0) += v;
                }
            }
        }
        if let SlotInput::Ready(sub) = &specs.subclass {
            // No grid: Armor, Agility and Recovery are written as 0, as rebuild_perks.py does.
            agg.extend(if sub.grid == 0xFFFF {
                subclass_stats_from_parsed(&[], &[], sub)?
            } else {
                let (d, nodes) = cache.get(sub.grid)?;
                subclass_stats_from_parsed(d, nodes, sub)?
            });
        }
    }

    let mut weapon_perks = |slot: &SlotInput<ItemGridInput>| -> anyhow::Result<Option<Vec<u16>>> {
        match slot {
            SlotInput::Ready(w) => {
                if w.grid == 0xFFFF || w.active.is_empty() {
                    Ok(Some(Vec::new()))
                } else {
                    let (d, nodes) = cache.get(w.grid)?;
                    perks_from_parsed(d, nodes, w, 16).map(Some)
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

    #[test]
    fn a_failed_extraction_leaves_no_file_and_a_bad_file_is_extracted_again() {
        let dir = std::env::temp_dir().join(format!("d1-entry-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("80a5e227.bin");
        let whole = |b: &[u8]| {
            anyhow::ensure!(b == b"whole", "damaged");
            Ok(())
        };
        fn part(out: &Path) -> anyhow::Result<()> {
            Ok(std::fs::write(out, b"half")?)
        }
        assert!(cached(&path, whole, |out| part(out).and_then(|()| anyhow::bail!("killed"))).is_err());
        assert!(cached(&path, whole, part).is_err(), "does not parse");
        assert_eq!(std::fs::read_dir(&dir).unwrap().count(), 0);
        for bad in [&b""[..], b"half"] {
            std::fs::write(&path, bad).unwrap();
            assert_eq!(cached(&path, whole, |out| Ok(std::fs::write(out, b"whole")?)).unwrap(), b"whole");
        }
        assert_eq!(cached(&path, whole, |_| anyhow::bail!("already cached")).unwrap(), b"whole");
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn damaged_blobs_are_errors() {
        let derive = |def: Vec<u8>, state: u8| {
            let loader = MemLoader(HashMap::from([
                (GRID_TABLE_TAG, Arc::new(make_grid_table(&[(0, 0x80AA_0001)]))),
                (0x80AA_0001, Arc::new(def)),
            ]));
            let item = ItemGridInput { grid: 0, active: vec![(0, state)], roll: [0; 8] };
            let specs = NativePerkSpecs {
                subclass: SlotInput::Ready(item),
                primary: SlotInput::Empty,
                special: SlotInput::Empty,
                heavy: SlotInput::Empty,
                armor: vec![(1, SlotInput::Ready(StatItemInput {
                    eq_idx: 1,
                    grid: ItemGridInput { grid: 0, active: vec![(0, state)], roll: [0; 8] },
                    level: 40,
                    curve_off: 0,
                }))],
            };
            derive_native(&specs, &loader, true)
        };
        for huge in [1u64 << 40, 1 << 60] {
            let mut def = make_grid_def(&[(&[0u8; 0x18], 1, None)]);
            def[0x10..0x18].copy_from_slice(&huge.to_le_bytes());
            assert!(parse_grid_nodes(&def).is_err(), "node count {huge}");

            let mut step = vec![0u8; 0x18];
            append_stat_list(&mut step, &[(2, 255, 1.0, 1.0)]);
            step[0x18..0x20].copy_from_slice(&huge.to_le_bytes());
            assert!(derive(make_grid_def(&[(&step, 1, None)]), 1).is_err(), "stat count {huge}");
        }
        // A roll of five choices on a node with two steps.
        let mut step = vec![0u8; 0x18];
        append_step_list(&mut step, 2);
        append_perk_list(&mut step, &[101]);
        append_perk_list(&mut step, &[202]);
        let def = make_grid_def(&[(&step, 5, Some(1))]);
        assert!(derive(def.clone(), 2).is_ok());
        assert!(derive(def, 5).is_err());
    }

    struct DirLoader(PathBuf);
    impl GridLoader for DirLoader {
        fn load_entry(&self, tag: u32) -> anyhow::Result<Arc<Vec<u8>>> {
            disk_entry(&self.0, tag).map(Arc::new)
        }
    }

    /// Runs `rebuild_perks.py`'s `main` once for each argument list on stdin, one JSON line each.
    const PARITY_DRIVER: &str = "
import contextlib, importlib.util, io, json, sys
spec = importlib.util.spec_from_file_location('rebuild_perks', sys.argv[1])
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)
for args in json.load(sys.stdin):
    sys.argv, out = ['rebuild_perks', *args], io.StringIO()
    try:
        with contextlib.redirect_stdout(out):
            tool.main()
        print(out.getvalue().strip())
    except (Exception, SystemExit) as error:
        print(json.dumps({'error': str(error)}))
";

    /// The command line the responder gave the tool for these inputs.
    fn tool_args(specs: &NativePerkSpecs) -> Vec<String> {
        let spec = |g: &ItemGridInput| {
            let active: Vec<String> = g.active.iter().map(|(i, state)| format!("{i}={state}")).collect();
            let roll: String = g.roll.iter().map(|b| format!("{b:02x}")).collect();
            format!("{}:{}:{roll}", g.grid, active.join(","))
        };
        let mut args = vec!["--armor-ability-options".to_string()];
        for (flag, slot) in [("--subclass", &specs.subclass), ("--primary", &specs.primary),
                             ("--special", &specs.special), ("--heavy", &specs.heavy)] {
            if let SlotInput::Ready(g) = slot {
                args.extend([flag.to_string(), spec(g)]);
            }
        }
        for (_, slot) in &specs.armor {
            if let SlotInput::Ready(item) = slot {
                let stat = format!("{}:{}:{}:{}", item.eq_idx, spec(&item.grid), item.level, item.curve_off);
                args.extend(["--item".to_string(), spec(&item.grid), "--stat-item".to_string(), stat]);
            }
        }
        args
    }

    /// Parity with `tools/item_manager/rebuild_perks.py` on every talent grid of the owned game.
    /// Needs `D1_PKGDIR` (the packages), `D1_ORACLE`, `D1_EBOOT` and Python (`D1_PYTHON`); extracted
    /// entries are kept in `D1_STAGING`'s content cache, else in a temp folder.
    #[test]
    fn native_derivation_matches_rebuild_perks_py_on_real_grids() {
        use std::io::Write;
        let missing: Vec<&str> = ["D1_PKGDIR", "D1_ORACLE", "D1_EBOOT"].into_iter().filter(|k| std::env::var_os(k).is_none()).collect();
        if !missing.is_empty() {
            eprintln!("SKIP: set {} to compare with rebuild_perks.py", missing.join(", "));
            return;
        }
        let staging = std::env::var_os("D1_STAGING").map_or_else(|| std::env::temp_dir().join("d1-perk-parity"), PathBuf::from);
        let loader = DirLoader(staging.join("content-cache"));
        let table = loader.load_entry(GRID_TABLE_TAG).unwrap();
        let grids: Vec<u16> = include_str!("../../../../fixtures/56578/items/talent-grid-index.tsv")
            .lines()
            .filter_map(|l| l.split_whitespace().next()?.parse().ok())
            .collect();
        let mut cases = Vec::new();
        // Grids with ability rows (subclasses), with ability options only (exotic armour), and by perk count.
        let (mut subclasses, mut options, mut rich) = (Vec::new(), Vec::new(), Vec::new());
        for (n, &grid) in grids.iter().enumerate() {
            let blob = loader.load_entry(definition_tag(&table, grid).unwrap()).unwrap();
            let nodes = parse_grid_nodes(&blob).unwrap().len().min(36);
            let roll = std::array::from_fn(|k| (n * 7 + k * 37) as u8);
            let every = ItemGridInput { grid, active: (0..nodes).map(|i| (i, 1 + (i % 3) as u8)).collect(), roll };
            let parsed = parse_grid_nodes(&blob).unwrap();
            let all: Vec<usize> = every.active.iter().map(|&(i, _)| i).collect();
            let has_rows = abilities_from_parsed(&blob, &parsed, &all).unwrap().iter().any(|(_, row, _)| *row != NO_ABILITY);
            let targets: HashSet<u8> = ability_options_from_parsed(&blob, &parsed, &all).iter().map(|&(_, row)| row).collect();
            if has_rows {
                subclasses.push(every.clone());
            } else if !targets.is_empty() {
                options.push((every.clone(), targets));
            }
            rich.push((perks_from_parsed(&blob, &parsed, &every, 32).map_or(0, |p| p.len()), every));
            // Every node, then every other one.
            for step in [1, 2] {
                let item = ItemGridInput { grid, active: (0..nodes).step_by(step).map(|i| (i, 1 + (i % 3) as u8)).collect(), roll };
                let armor = StatItemInput { eq_idx: [1, 2, 3, 4, 5, 11, 16][n % 7], grid: item.clone(), level: 40, curve_off: 37 };
                cases.push(NativePerkSpecs {
                    subclass: SlotInput::Ready(item.clone()),
                    primary: SlotInput::Ready(item),
                    special: SlotInput::Empty,
                    heavy: SlotInput::Empty,
                    armor: vec![(armor.eq_idx, SlotInput::Ready(armor))],
                });
            }
        }
        // Several armour pieces at once: stats summed, the 32-perk cap, options from two pieces, other
        // levels and curve offsets.
        rich.sort_by_key(|(count, _)| std::cmp::Reverse(*count));
        assert!(!subclasses.is_empty() && options.len() > 1, "no subclass or option grids found");
        let mut two_pieces = 0;
        for n in 0..options.len().max(24) {
            let sub = &subclasses[n % subclasses.len()];
            let d = loader.load_entry(definition_tag(&table, sub.grid).unwrap()).unwrap();
            let nodes = parse_grid_nodes(&d).unwrap();
            let all: Vec<usize> = sub.active.iter().map(|&(i, _)| i).collect();
            let rows: HashSet<u8> = abilities_from_parsed(&d, &nodes, &all).unwrap().iter().map(|&(_, row, _)| row).collect();
            let pair = [&options[n % options.len()], &options[(n + 1) % options.len()]];
            two_pieces += usize::from(pair.iter().all(|(_, targets)| !targets.is_disjoint(&rows)));
            let pieces = pair.iter().map(|(g, _)| g.clone()).chain((0..5).map(|k| rich[(n + k) % 40].1.clone()));
            let armor = [1, 2, 3, 4, 5, 11, 16]
                .into_iter()
                .zip(pieces)
                .map(|(eq_idx, grid)| {
                    let (level, curve_off) = ([1, 20, 40, 60][n % 4], [0, -150, 37, 300, -37][n % 5]);
                    (eq_idx, SlotInput::Ready(StatItemInput { eq_idx, grid, level, curve_off }))
                })
                .collect();
            cases.push(NativePerkSpecs {
                subclass: SlotInput::Ready(sub.clone()),
                primary: SlotInput::Empty,
                special: SlotInput::Empty,
                heavy: SlotInput::Ready(rich[n % 40].1.clone()),
                armor,
            });
        }
        let mut no_grid = cases[0].clone();
        no_grid.subclass = SlotInput::Ready(ItemGridInput { grid: 0xFFFF, active: Vec::new(), roll: [0; 8] });
        cases.push(no_grid);

        let tool = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../../tools/item_manager/rebuild_perks.py");
        let mut child = std::process::Command::new(crate::player_store::python_command())
            .args(["-I", "-c", PARITY_DRIVER])
            .arg(tool)
            .env("D1_STAGING", &staging)
            .stdin(std::process::Stdio::piped())
            .stdout(std::process::Stdio::piped())
            .spawn()
            .unwrap();
        let argv: Vec<Vec<String>> = cases.iter().map(tool_args).collect();
        child.stdin.take().unwrap().write_all(&serde_json::to_vec(&argv).unwrap()).unwrap();
        let out = child.wait_with_output().unwrap();
        assert!(out.status.success());
        let replies: Vec<serde_json::Value> = String::from_utf8_lossy(&out.stdout).lines().map(|l| serde_json::from_str(l).unwrap()).collect();
        assert_eq!(replies.len(), cases.len());

        let (mut compared, mut with_rows, mut with_perks, mut with_stats, mut capped) = (0, 0, 0, 0, 0);
        let mut differ = Vec::new();
        for ((specs, args), py) in cases.iter().zip(&argv).zip(&replies) {
            let native = match derive_native(specs, &loader, true) {
                Ok(d) if py["error"].is_null() => d,
                Ok(_) => {
                    differ.push(format!("{args:?}: only the tool failed: {}", py["error"]));
                    continue;
                }
                Err(e) => {
                    if py["error"].is_null() {
                        differ.push(format!("{args:?}: only the native side failed: {e:#}"));
                    }
                    continue;
                }
            };
            // The tool may list more than the 16 options an ability row holds.
            let rows = native.rows.as_ref().map(|rows| {
                rows.iter()
                    .map(|(slot, row, words)| serde_json::json!({ "slot": slot, "row": row,
                        "options": words.iter().filter(|&&w| w != 0).map(|w| format!("{w:#010x}")).collect::<Vec<_>>() }))
                    .collect::<Vec<_>>()
            });
            let mut py_rows = py["slots"].clone();
            for row in py_rows.as_array_mut().into_iter().flatten() {
                if let Some(options) = row["options"].as_array_mut() {
                    options.truncate(16);
                }
            }
            let stats: serde_json::Map<String, serde_json::Value> =
                native.stats.iter().map(|(k, v)| (k.to_string(), serde_json::json!(v))).collect();
            let got = serde_json::json!([rows, native.char_perks, native.primary, native.special, native.heavy, stats, native.derived]);
            let want = serde_json::json!([py_rows, py["char_perks"], py["primary_perks"], py["special_perks"], py["heavy_perks"],
                                          py["char_stats"], py["derived_items"]]);
            if got != want {
                differ.push(format!("{args:?}: native {got} tool {want}"));
            }
            compared += 1;
            capped += usize::from(native.char_perks.len() == 32);
            with_rows += usize::from(native.rows.as_ref().is_some_and(|r| r.iter().any(|(_, row, _)| *row != NO_ABILITY)));
            with_perks += usize::from(!native.char_perks.is_empty());
            with_stats += usize::from(native.stats.iter().any(|&(k, v)| k >= 5 && v > 0));
        }
        eprintln!("parity: {compared} of {} cases compared; {with_rows} with ability rows, {with_perks} with perks, {with_stats} with rolled stats, {capped} at the 32-perk cap, {two_pieces} with two option pieces", cases.len());
        assert!(differ.is_empty(), "{} differ, first: {:#?}", differ.len(), &differ[..differ.len().min(3)]);
        assert!(with_rows > 0 && with_perks > 0 && with_stats > 0 && compared > grids.len(), "the comparison was vacuous");
    }
}

/// Synthetic content in the layouts above, for the tests here and the 801's.
#[cfg(test)]
pub(crate) mod synthetic {
    use super::*;

    pub(crate) struct Entries(pub HashMap<u32, Arc<Vec<u8>>>);

    impl GridLoader for Entries {
        fn load_entry(&self, tag: u32) -> anyhow::Result<Arc<Vec<u8>>> {
            self.0.get(&tag).cloned().ok_or_else(|| anyhow::anyhow!("no content entry {tag:#010x}"))
        }
    }

    pub(crate) fn put(b: &mut Vec<u8>, at: usize, bytes: &[u8]) {
        if b.len() < at + bytes.len() {
            b.resize(at + bytes.len(), 0);
        }
        b[at..at + bytes.len()].copy_from_slice(bytes);
    }

    fn pointer(b: &mut Vec<u8>, at: usize, to: usize) {
        put(b, at, &((to - at) as u64).to_le_bytes());
    }

    /// Appends a list and points the field at `at` to it.
    fn push_list(b: &mut Vec<u8>, at: usize, tag: u32, entries: &[Vec<u8>]) {
        let head = b.len();
        pointer(b, at, head);
        put(b, head, &(entries.len() as u64).to_le_bytes());
        put(b, head + 8, &u64::from(tag).to_le_bytes());
        for e in entries {
            let end = b.len();
            put(b, end, e);
        }
    }

    /// A grid definition: per node, per step, the requirement rows it names.
    pub(crate) fn definition(nodes: &[Vec<Vec<u16>>]) -> Vec<u8> {
        let first = 0x40;
        let mut b = vec![0u8; first + NODE_SIZE * nodes.len()];
        put(&mut b, 0x10, &(nodes.len() as u64).to_le_bytes());
        put(&mut b, 0x18, &((first - 0x28) as u64).to_le_bytes());
        for (i, steps) in nodes.iter().enumerate() {
            let n = first + NODE_SIZE * i;
            put(&mut b, n + 0x18, &(steps.len() as u64).to_le_bytes());
            let start = b.len();
            pointer(&mut b, n + 0x20, start);
            b.resize(start + 0x10 + STEP_SIZE * steps.len(), 0);
            for (k, sets) in steps.iter().enumerate() {
                let at = start + 0x10 + STEP_SIZE * k;
                put(&mut b, at + 0x20, &(sets.len() as u64).to_le_bytes());
                if !sets.is_empty() {
                    let entries: Vec<_> = sets.iter().map(|s| s.to_le_bytes().to_vec()).collect();
                    push_list(&mut b, at + 0x28, TAG_SET_LIST, &entries);
                }
            }
        }
        b
    }

    /// The requirement table: per row, `(content index, quantity)`.
    pub(crate) fn requirements(rows: &[&[(u16, u32)]]) -> Vec<u8> {
        let mut b = vec![0u8; 0x40 + 16 * rows.len()];
        put(&mut b, 8, &(rows.len() as u64).to_le_bytes());
        pointer(&mut b, 0x10, 0x30);
        for (i, row) in rows.iter().enumerate() {
            let head = b.len();
            pointer(&mut b, 0x40 + 16 * i + 8, head);
            put(&mut b, head, &(row.len() as u64).to_le_bytes());
            b.resize(head + 16, 0);
            if !row.is_empty() {
                let entries: Vec<_> = row
                    .iter()
                    .map(|&(item, n)| [u32::from(item).to_le_bytes(), n.to_le_bytes(), 1u32.to_le_bytes()].concat())
                    .collect();
                push_list(&mut b, head + 8, TAG_REQUIREMENT_LIST, &entries);
            }
        }
        b
    }

    /// A grid table whose row `grid` names `tag`.
    pub(crate) fn grid_table(grid: u16, tag: u32) -> Vec<u8> {
        let mut b = vec![0u8; 0x20 + 0x18 * (usize::from(grid) + 1)];
        put(&mut b, 8, &(u64::from(grid) + 1).to_le_bytes());
        put(&mut b, 0x20 + 0x18 * usize::from(grid) + 0x10, &tag.to_le_bytes());
        b
    }

    /// The three entries one grid's costs are read from.
    pub(crate) fn content(grid: u16, nodes: &[Vec<Vec<u16>>], rows: &[&[(u16, u32)]]) -> Entries {
        const TAG: u32 = 0x8099_0001;
        Entries(HashMap::from([
            (GRID_TABLE_TAG, Arc::new(grid_table(grid, TAG))),
            (TAG, Arc::new(definition(nodes))),
            (REQUIREMENT_TABLE_TAG, Arc::new(requirements(rows))),
        ]))
    }
}

#[cfg(test)]
mod cost_tests {
    use super::synthetic::{content, definition, put, requirements};
    use super::*;

    const ROWS: &[&[(u16, u32)]] = &[&[(10, 50)], &[(10, 400), (11, 5), (12, 5)], &[(13, 1)], &[(14, 1)], &[(15, 1)], &[]];

    #[test]
    fn a_step_costs_the_requirement_set_it_names() {
        // Node 0: free, one set, four sets. Node 1: an empty set.
        let c = content(3, &[vec![vec![], vec![1], vec![1, 2, 3, 4]], vec![vec![5]]], ROWS);
        let cost = |node, step, variant| step_cost(&c, 3, node, step, variant).map_err(|e| e.to_string());
        assert_eq!(cost(0, 0, 0), Ok(vec![]));
        assert_eq!(cost(0, 1, 9), Ok(vec![(10, 400), (11, 5), (12, 5)]), "one set: whatever the variant");
        for (variant, want) in [(0, ROWS[1]), (1, ROWS[2]), (2, ROWS[3]), (3, ROWS[4])] {
            assert_eq!(cost(0, 2, variant), Ok(want.to_vec()));
        }
        assert!(cost(0, 2, 4).is_err());
        assert_eq!(cost(1, 0, 0), Ok(vec![]));
        assert!(cost(0, 3, 0).is_err(), "no such step");
        assert!(cost(2, 0, 0).is_err(), "no such node");
    }

    #[test]
    fn bad_content_is_an_error_not_a_panic() {
        assert!(step_cost(&content(0, &[vec![vec![6]]], ROWS), 0, 0, 0, 0).is_err(), "a set past the table");
        assert!(step_cost(&content(0, &[vec![vec![0, 1]]], ROWS), 0, 0, 0, 0).is_err(), "two sets");
        let good = definition(&[vec![vec![0]]]);
        let step = 0x40 + NODE_SIZE + 0x10;
        for bad in [u64::MAX, good.len() as u64, 1] {
            let mut d = good.clone();
            put(&mut d, step + 0x28, &bad.to_le_bytes());
            assert!(step_sets(&d, 0, 0).is_err(), "pointer {bad:#x}");
        }
        let table = requirements(ROWS);
        for at in [8, 0x10, 0x48] {
            let mut t = table.clone();
            put(&mut t, at, &u64::MAX.to_le_bytes());
            assert!(parses(REQUIREMENT_TABLE_TAG, &t).is_err() || requirement_set(&t, 0).is_err(), "at {at:#x}");
        }
        for len in 0..table.len() {
            let _ = requirement_set(&table[..len], 1);
        }
        for len in 0..good.len() {
            assert!(step_sets(&good[..len], 0, 0).is_err(), "cut at {len}");
        }
        parses(REQUIREMENT_TABLE_TAG, &table).unwrap();
    }

    /// Needs the owned content: `D1_CONTENT_CACHE` with the entries, or `D1_PKGDIR`, `D1_ORACLE` and
    /// `D1_EBOOT` to extract them.
    #[test]
    fn the_games_own_node_costs() {
        let set = |k: &str| std::env::var_os(k).is_some();
        let cached = std::env::var_os("D1_CONTENT_CACHE").is_some_and(|d| Path::new(&d).join(format!("{REQUIREMENT_TABLE_TAG:08x}.bin")).is_file());
        if !cached && !["D1_PKGDIR", "D1_ORACLE", "D1_EBOOT"].into_iter().all(set) {
            eprintln!("SKIP: set D1_CONTENT_CACHE, or D1_PKGDIR, D1_ORACLE and D1_EBOOT, to read the game's node costs");
            return;
        }
        use crate::rewards::currencies::{GLIMMER, WEAPON_PARTS};
        let held = |hash| crate::content::item_index(hash).unwrap();
        let cost = |grid, node| step_cost(&ContentCacheLoader, crate::content::grid_index(grid).unwrap(), node, 0, 0).unwrap();
        assert_eq!(cost(426_241_699, 0), [(held(GLIMMER), 250), (held(WEAPON_PARTS), 2)]);
        assert_eq!(cost(1_043_661_638, 2), [(held(GLIMMER), 400), (held(WEAPON_PARTS), 5), (held(2_882_093_969), 5)]);
        assert_eq!(cost(1_830_627_146, 0), [(held(GLIMMER), 50)]);
    }
}
