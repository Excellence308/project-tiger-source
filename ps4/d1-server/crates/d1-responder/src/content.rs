// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Numeric 56578 exports shared by the store and rewards. No private inputs at runtime.

use std::collections::BTreeMap;
use std::sync::OnceLock;

use serde::Deserialize;

struct Indices {
    by_index: BTreeMap<u16, u32>,
    by_hash: BTreeMap<u32, u16>,
    progressions: BTreeMap<u32, u16>,
    grids: BTreeMap<u32, u16>,
}

fn indices() -> &'static Indices {
    static TABLE: OnceLock<Indices> = OnceLock::new();
    TABLE.get_or_init(|| {
        let mut t = Indices {
            by_index: BTreeMap::new(),
            by_hash: BTreeMap::new(),
            progressions: BTreeMap::new(),
            grids: BTreeMap::new(),
        };
        for l in include_str!("../../../../fixtures/56578/items/item-content-index.tsv")
            .lines()
            .filter(|l| !l.starts_with('#') && !l.starts_with("item_hash") && !l.is_empty())
        {
            let f: Vec<_> = l.split('\t').collect();
            let h =
                u32::from_str_radix(f[0].trim_start_matches("0x"), 16).expect("exported item hash");
            let i = f[1].parse().expect("exported item index");
            assert!(t.by_index.insert(i, h).is_none());
            assert!(t.by_hash.insert(h, i).is_none());
        }
        for l in include_str!("../../../../fixtures/56578/progression/progression-index.tsv")
            .lines()
            .filter(|l| !l.starts_with('#') && !l.starts_with("index") && !l.is_empty())
        {
            let (i, h) = l.split_once('\t').expect("exported progression row");
            assert!(t
                .progressions
                .insert(h.parse().unwrap(), i.parse().unwrap())
                .is_none());
        }
        for l in include_str!("../../../../fixtures/56578/items/talent-grid-index.tsv")
            .lines()
            .filter(|l| !l.starts_with('#') && !l.starts_with("index") && !l.is_empty())
        {
            let (i, h) = l.split_once('\t').expect("exported talent-grid row");
            let i: u16 = i.parse().expect("exported talent-grid index");
            assert_ne!(i, u16::MAX, "reserved absent grid index");
            assert!(t.grids.insert(h.parse().expect("exported talent-grid hash"), i).is_none());
        }
        t
    })
}

pub fn item_hash(index: u16) -> Option<u32> {
    indices().by_index.get(&index).copied()
}
pub fn item_index(hash: u32) -> Option<u16> {
    indices().by_hash.get(&hash).copied()
}
/// The level the item's own definition asks for to wear it; 0 = it states none.
pub fn level_to_wear(index: u16) -> u32 {
    item_hash(index).and_then(|h| crate::rewards::tables::tables().items.get(&h)).map_or(0, |d| d.required_level)
}
/// Whether the item is an engram. One for a weapon lies in that weapon's bucket, but it is no weapon: it is never
/// equipped and opens no slot.
pub fn is_engram(index: u16) -> bool {
    item_hash(index).and_then(|h| crate::rewards::tables::tables().items.get(&h)).is_some_and(|d| d.is_engram())
}
/// Content index `index` is an item the results screen shows ([`crate::rewards::tables::ItemDef::is_shown_as_reward`]).
pub fn is_shown_as_reward(index: u16) -> bool {
    item_hash(index).and_then(|h| crate::rewards::tables::tables().items.get(&h)).is_some_and(|d| d.is_shown_as_reward())
}
pub fn progression_index(hash: u32) -> Option<u16> {
    indices().progressions.get(&hash).copied()
}
/// The manifest hash of a progression by its runtime index.
pub fn progression_hash(index: u16) -> Option<u32> {
    indices().progressions.iter().find(|(_, i)| **i == index).map(|(h, _)| *h)
}
pub fn grid_index(hash: u32) -> Option<u16> {
    indices().grids.get(&hash).copied()
}

/// Where the client keeps items, by content index: the client bucket ordinal (`BUCKETS` in
/// `vendor.rs`).
struct Buckets {
    /// From the item definitions themselves (`def+0x88`), as `vendor-sales.tsv` and the starting
    /// kit export them: every sold item and every price item.
    by_content: BTreeMap<u16, u8>,
    /// Manifest `bucketHash` -> ordinal, derived from the rows above: each item with an ordinal
    /// gives one pair, and a manifest bucket is kept only when all its pairs agree.
    by_manifest: BTreeMap<u32, u8>,
}

fn buckets() -> &'static Buckets {
    static TABLE: OnceLock<Buckets> = OnceLock::new();
    TABLE.get_or_init(|| {
        let mut by_content = BTreeMap::new();
        let hex = |s: &str| u8::from_str_radix(s.trim_start_matches("0x"), 16).ok();
        for l in include_str!("../../../../fixtures/56578/vendor/vendor-sales.tsv").lines() {
            if l.starts_with('#') || l.starts_with("vendor") {
                continue;
            }
            let f: Vec<&str> = l.split('\t').collect();
            if f.len() < 7 {
                continue;
            }
            if let (Ok(c), Some(b)) = (f[3].parse::<u16>(), hex(f[4])) {
                by_content.insert(c, b);
            }
            for cost in f[6].split(',').filter(|c| *c != "-") {
                let p: Vec<&str> = cost.split(':').collect();
                if let (Some(Ok(c)), Some(Some(b))) = (p.first().map(|c| c.parse::<u16>()), p.get(2).map(|b| hex(b))) {
                    by_content.insert(c, b);
                }
            }
        }
        for class in default_gear() {
            for i in class.items.iter().chain(&class.alternate_items) {
                by_content.entry(i.index).or_insert(i.bucket);
            }
        }
        let mut pairs: BTreeMap<u32, Option<u8>> = BTreeMap::new();
        for (&c, &b) in &by_content {
            let Some(def) = item_hash(c).and_then(|h| crate::rewards::tables::tables().items.get(&h)) else { continue };
            let e = pairs.entry(def.bucket).or_insert(Some(b));
            if *e != Some(b) {
                *e = None; // disagreeing rows: no derived ordinal for this manifest bucket
            }
        }
        let by_manifest = pairs.into_iter().filter_map(|(m, b)| Some((m, b?))).collect();
        Buckets { by_content, by_manifest }
    })
}

/// The client bucket ordinal content index `index` is kept in: its own definition's (where it is
/// sold or priced, or in the starting kit), else its manifest bucket's derived ordinal, else the client
/// item table's (`items.tsv`). `None` when none is known.
pub fn bucket_of(index: u16) -> Option<u8> {
    let b = buckets();
    if let Some(o) = b.by_content.get(&index) {
        return Some(*o);
    }
    let def = item_hash(index).and_then(|h| crate::rewards::tables::tables().items.get(&h));
    def.and_then(|d| b.by_manifest.get(&d.bucket).copied())
        .or_else(|| crate::tables::tables().items.get(&index).map(|i| i.bucket).filter(|b| crate::vendor::bucket(*b).is_some()))
}

#[derive(Deserialize)]
pub struct DefaultGearItem {
    pub index: u16,
    pub bucket: u8,
    pub instanced: bool,
}

#[derive(Deserialize)]
pub struct DefaultGearClass {
    pub class: u8,
    pub items: Vec<DefaultGearItem>,
    pub alternate_items: Vec<DefaultGearItem>,
}

pub fn default_gear() -> &'static [DefaultGearClass] {
    static GEAR: OnceLock<Vec<DefaultGearClass>> = OnceLock::new();
    GEAR.get_or_init(|| {
        #[derive(Deserialize)]
        struct Table {
            data: Vec<DefaultGearClass>,
        }
        let t: Table = serde_json::from_str(include_str!(
            "../../../../fixtures/56578/characters/starting-kit-lists.json"
        ))
        .expect("exported default gear");
        t.data
    })
}

pub fn default_gear_item(index: u16, class: u8) -> Option<&'static DefaultGearItem> {
    let c = default_gear().iter().find(|c| c.class == class)?;
    c.items
        .iter()
        .chain(&c.alternate_items)
        .find(|i| i.index == index)
}

#[derive(Deserialize)]
pub struct StatCurve {
    pub index: u8,
    pub hash: u32,
    #[cfg_attr(not(test), allow(dead_code))]
    pub flags: u32,
    #[cfg_attr(not(test), allow(dead_code))]
    pub points: Vec<[i32; 2]>,
    pub quality_points: Vec<(i32, f32)>,
    #[cfg_attr(not(test), allow(dead_code))]
    pub slot_weights: Vec<[u16; 2]>,
}

pub fn stat_curves() -> &'static [StatCurve] {
    static CURVES: OnceLock<Vec<StatCurve>> = OnceLock::new();
    CURVES.get_or_init(|| {
        #[derive(Deserialize)]
        struct Table {
            data: Vec<StatCurve>,
        }
        let t: Table = serde_json::from_str(include_str!(
            "../../../../fixtures/56578/items/stat-curves.json"
        ))
        .expect("exported stat curves");
        for (i, curve) in t.data.iter().enumerate() {
            assert_eq!(usize::from(curve.index), i, "exported curve ordinals");
        }
        t.data
    })
}

/// The client's clamped piecewise-linear sampling, including duplicate x coordinates.
fn sample(points: &[(i32, f32)], x: f32) -> Option<f32> {
    if !x.is_finite() {
        return None;
    }
    let (first, last) = (points.first()?, points.last()?);
    if x <= first.0 as f32 {
        return Some(first.1);
    }
    if x >= last.0 as f32 {
        return Some(last.1);
    }
    for pair in points.windows(2) {
        let (a, b) = (pair[0], pair[1]);
        if x >= a.0 as f32 && x < b.0 as f32 {
            let fraction = (x - a.0 as f32) / (b.0 - a.0) as f32;
            // Client 0x915E0: a + t*(b-a), using single precision.
            return Some(a.1 + fraction * (b.1 - a.1));
        }
    }
    None
}

impl StatCurve {
    pub fn quality(&self, x: f32) -> Option<f32> {
        sample(&self.quality_points, x)
    }
    /// The number a page shows for a copy at `level`, its quality added; the slot weights left out.
    pub fn shown(&self, level: i32, quality_index: i16) -> Option<u32> {
        let points: Vec<_> = self.points.iter().map(|p| (p[0], p[1] as f32)).collect();
        let quality = self.quality(f32::from(quality_index)).unwrap_or(0.0);
        sample(&points, level as f32 + quality).map(|v| v.round().max(0.0) as u32)
    }
    /// The integer curve after quality has been added to the primary instance input. This is
    /// the primary, base-only part of 0x281A20, not a complete rolled/talented item calculation.
    /// Also an equipped item's Light for `D1_LIGHT_FROM_GEAR` (player_store::gear_light, curve 0).
    pub fn primary(&self, input: i32, quality_index: i16) -> Option<u32> {
        if self.flags != 0 && !self.slot_weights.is_empty() {
            return None; // an equipment slot is required for a weighted stat
        }
        let quality = if self.quality_points.is_empty() {
            0.0
        } else {
            self.quality(f32::from(quality_index))?
        };
        let points: Vec<_> = self.points.iter().map(|p| (p[0], p[1] as f32)).collect();
        let v = sample(&points, input as f32 + quality)?;
        (v >= 0.0 && v <= u32::MAX as f32).then_some(v as u32)
    }
}

/// Invert the exported 56578 Light curve (`stat-curves.json` index 0, hash `2_391_494_160`) to the
/// equivalent rating level `x` for a displayed Light value `y`: piecewise-linear over `points`
/// (`[0, 3], [1, 5], [20, 100], [40, 200], [45, 250], [50, 300], [60, 400], [70, 500], [80, 600]`).
pub fn level_for_light(light: u32) -> Option<f32> {
    let curve = light_curve()?;
    let pts = &curve.points;
    let first = *pts.first()?;
    let last = *pts.last()?;
    let y = light as f32;
    if y <= first[1] as f32 {
        return Some(first[0] as f32);
    }
    if y >= last[1] as f32 {
        return Some(last[0] as f32);
    }
    for w in pts.windows(2) {
        let (x0, y0) = (w[0][0] as f32, w[0][1] as f32);
        let (x1, y1) = (w[1][0] as f32, w[1][1] as f32);
        if y <= y1 {
            if (y1 - y0).abs() < f32::EPSILON {
                return Some(x1);
            }
            return Some(x0 + (y - y0) / (y1 - y0) * (x1 - x0));
        }
    }
    Some(last[0] as f32)
}

/// The exported 56578 Light curve: `stat-curves.json` index 0, hash `2_391_494_160`.
fn light_curve() -> Option<&'static StatCurve> {
    stat_curves().iter().find(|c| c.index == 0 || c.hash == 2_391_494_160)
}

/// The item definition's own curve offset, in tenths of a level (`item-art-arrangement.tsv`); 0 when it has none.
pub fn curve_offset(content: u16) -> i16 {
    static TABLE: OnceLock<BTreeMap<u16, i16>> = OnceLock::new();
    TABLE.get_or_init(|| {
        include_str!("../../../../fixtures/56578/items/item-art-arrangement.tsv")
            .lines()
            .filter_map(|l| {
                let f: Vec<&str> = l.split('\t').collect();
                Some((f.first()?.parse().ok()?, f.get(6)?.parse().ok()?))
            })
            .collect()
    })
    .get(&content)
    .copied()
    .unwrap_or(0)
}

/// `D1_DROP_LIGHT`: items Our servers create carry the Light they were given instead of the item
/// template's fixed level. Unset, empty or `0`: off (the template's level, as before).
pub fn drop_light_enabled() -> bool {
    std::env::var("D1_DROP_LIGHT").map(|v| !matches!(v.trim(), "" | "0")).unwrap_or(false)
}

/// `D1_SHARED_GEAR_LIGHT` (#966): with no player store (the shared Guardian of a picked mission), a served weapon,
/// armour, Ghost or artifact element gets the item level of this Light. The game takes combat Light from the
/// equipped gear, whatever the profile's Light override shows. Unset or 0: as it is.
pub fn shared_gear_element(wire: Vec<u8>) -> Vec<u8> {
    let light = std::env::var("D1_SHARED_GEAR_LIGHT").ok().and_then(|v| v.trim().parse().ok()).unwrap_or(0);
    if light == 0 || crate::player_store::current_store().is_some() {
        return wire;
    }
    gear_element_at(&wire, light).unwrap_or_else(|e| {
        tracing::warn!("      ⛔ D1_SHARED_GEAR_LIGHT: an item keeps its level: {e:#}");
        wire
    })
}

/// An encoded gear element at the item level for `light`, curve offset 0; anything else unchanged.
fn gear_element_at(wire: &[u8], light: u32) -> anyhow::Result<Vec<u8>> {
    use crate::investment::snapshot::element as el;
    const ELEMENT: u32 = 0x8080_1732;
    let mut item = d1_rsat::decode(ELEMENT, wire)?.object;
    anyhow::ensure!(item.len() >= el::CONTENT + 2, "the decoded element is {} bytes", item.len());
    let gear = bucket_of(el::u16_at(&item, el::CONTENT)).is_some_and(|b| STARTER_GEAR_BUCKETS.contains(&b));
    let Some(level) = level_for_drop_light(light).filter(|_| gear) else { return Ok(wire.to_vec()) };
    el::set_i32(&mut item, el::LEVEL, level);
    item[el::CURVE_OFFSET..el::CURVE_OFFSET + 2].fill(0);
    Ok(d1_rsat::encode(ELEMENT, &item)?.payload)
}

/// `D1_STARTER_ITEM_LEVEL` (1..=40): the item level of a new Guardian's gear. Unset or anything
/// else: off (the item template's 40).
pub fn starter_item_level() -> Option<i32> {
    starter_level_value(std::env::var("D1_STARTER_ITEM_LEVEL").ok().as_deref())
}

fn starter_level_value(v: Option<&str>) -> Option<i32> {
    v?.trim().parse().ok().filter(|n| (1..=40).contains(n))
}

/// The buckets whose items are a Guardian's gear: weapons, armour, Ghost and artifact.
pub(crate) const STARTER_GEAR_BUCKETS: [u8; 10] = [0x02, 0x03, 0x04, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0E, 0x24];

/// The Light of a dropped or bought item (`D1_DROP_LIGHT`), held to the item's own primary band. Below level 40
/// gear with no band and no Light takes the Guardian's gear Light (at least 1), when known, instead of the item
/// template's level 40. An unknown Light (0, as a vendor sells) is the least the item can have.
pub fn band_drop_light(content: u16, light: u32, character_level: u32, gear_light: impl FnOnce() -> Option<u32>) -> u32 {
    let Some(d) = item_hash(content).and_then(|h| crate::rewards::tables::tables().items.get(&h)) else { return light };
    if d.primary_max > 0 {
        light.clamp(d.primary_min.min(d.primary_max), d.primary_max)
    } else if light == 0 && character_level < 40 && bucket_of(content).is_some_and(|b| STARTER_GEAR_BUCKETS.contains(&b)) {
        gear_light().map_or(light, |g| g.max(1))
    } else {
        light
    }
}

/// The least Light `content` can have in the manifest; 0 for an item with no Light of its own.
pub fn least_light(content: u16) -> u32 {
    item_hash(content).and_then(|h| crate::rewards::tables::tables().items.get(&h)).map_or(0, |d| d.primary_min.min(d.primary_max))
}

/// The element level (`+0x18`, with curve offset `+0x20` = 0) for an item created at `light`: the
/// smallest whole level whose Light-curve (index 0) value is at least `light`. This is the exact
/// inverse of the curve's integer sampling ([`StatCurve::primary`]); [`level_for_light`] is the
/// fractional rating level and is not what an element stores. A Light above the curve's last point
/// gives that point's level (the highest the curve reaches); 0 (Light not known) gives `None`.
pub fn level_for_drop_light(light: u32) -> Option<i32> {
    if light == 0 {
        return None;
    }
    let curve = light_curve()?;
    let top = curve.points.last()?[0];
    let mut level = level_for_light(light)?.ceil() as i32;
    // The float inverse may land one step off; settle on the smallest level that reaches `light`.
    while level > 0 && curve.primary(level - 1, 0).is_some_and(|v| v >= light) {
        level -= 1;
    }
    while level < top && curve.primary(level, 0).is_none_or(|v| v < light) {
        level += 1;
    }
    Some(level.min(top))
}

/// The Light-curve value of element level `level`: what [`level_for_drop_light`] inverts.
pub fn level_primary(level: i32) -> Option<u32> {
    light_curve()?.primary(level, 0)
}

/// Infusion in the client's pre-display primary-stat coordinates, not displayed Attack/Defense.
/// Its floor is a sample of the Attack quality curve, not the literal table index.
pub fn infusion_gain(tier_hash: u32, diff: f32) -> Option<f32> {
    if !diff.is_finite() || diff < 0.0 {
        return None;
    }
    for l in include_str!("../../../../fixtures/56578/items/infusion.tsv")
        .lines()
        .filter(|l| !l.starts_with('#') && !l.starts_with("index") && !l.is_empty())
    {
        let f: Vec<_> = l.split('\t').collect();
        if f[1].parse::<u32>().ok()? != tier_hash {
            continue;
        }
        let rate: f32 = f[2].parse().ok()?;
        let floor_index: i16 = f[3].parse().ok()?;
        let attack = stat_curves().iter().find(|c| c.hash == 368_428_387)?;
        let floor = attack.quality(f32::from(floor_index))?;
        return Some(diff.min((diff * rate).max(floor)));
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn a_drop_below_level_40_stays_in_its_band() {
        let at = |hash| item_index(hash).unwrap();
        let gear = || Some(143);
        // The Hunter's tutorial sniper (band 5..5) and the Warlock's fusion rifle (no band).
        let (banded, free) = (at(0x3DDE_17F4), at(0x4C9E_B9C3));
        assert_eq!(band_drop_light(banded, 200, 3, gear), 5);
        assert_eq!(band_drop_light(banded, 0, 39, gear), 5);
        assert_eq!(band_drop_light(free, 0, 3, gear), 143);
        assert_eq!(band_drop_light(free, 0, 3, || None), 0);
        assert_eq!(band_drop_light(free, 90, 3, gear), 90);
        assert_eq!(band_drop_light(banded, 200, 40, gear), 5, "#2159: at level 40 too");
        assert_eq!(band_drop_light(free, 0, 40, gear), 0);
        assert_eq!(band_drop_light(banded, 0, 40, gear), 5, "a vendor's item, sold without a Light");
        for level in 1..=40 {
            assert_eq!(level_for_drop_light(level_primary(level).unwrap()), Some(level), "the tutorial grant's Light");
        }
        assert_eq!(starter_level_value(Some("1")), Some(1));
        for off in [None, Some(""), Some("0"), Some("41"), Some("x")] {
            assert_eq!(starter_level_value(off), None);
        }
    }

    #[test]
    fn every_exported_index_round_trips() {
        assert_eq!(indices().by_index.len(), 8609);
        assert_eq!(indices().progressions.len(), 252);
        assert_eq!(indices().grids.len(), 1405);
        let mut grid_indices: Vec<_> = indices().grids.values().copied().collect();
        grid_indices.sort_unstable();
        assert!(grid_indices.iter().copied().eq(0..1405));
        for (&index, &hash) in &indices().by_index {
            assert_eq!(item_index(hash), Some(index));
            assert_eq!(item_hash(index), Some(hash));
        }
        assert_eq!(progression_index(1716568313), Some(117));
        assert_eq!(grid_index(0xFD2A_FFAD), Some(279));
        assert_eq!(grid_index(1_363_610_267), Some(286));
        assert_eq!(grid_index(0), None);
        assert_eq!(item_hash(u16::MAX), None);
    }
    #[test]
    fn every_currency_has_a_client_bucket() {
        use crate::rewards::currencies::*;
        assert_eq!(bucket_of(869), Some(0x1F), "Glimmer: account slot 308");
        assert_eq!(item_index(LEGENDARY_MARKS).and_then(bucket_of), Some(0x23), "Legendary Marks: account slot 310");
        assert_eq!(item_index(VANGUARD_MARKS).and_then(bucket_of), Some(0x20));
        assert_eq!(item_index(WEAPON_PARTS).and_then(bucket_of), Some(0x05), "Materials");
        for h in [GLIMMER, LEGENDARY_MARKS, SILVER_DUST, STRANGE_COIN, MOTE_OF_LIGHT, WEAPON_PARTS, ARMOR_MATERIALS, EXOTIC_SHARD,
                  ASCENDANT_SHARD, ASCENDANT_ENERGY, VANGUARD_MARKS, CRUCIBLE_MARKS].into_iter().chain(PLANETARY) {
            let b = item_index(h).and_then(bucket_of);
            assert!(b.and_then(crate::vendor::bucket).is_some(), "item {h}: bucket {b:?}");
        }
        // The derived manifest-bucket map never contradicts an item's own bucket.
        for (&c, &b) in &buckets().by_content {
            let Some(def) = item_hash(c).and_then(|h| crate::rewards::tables::tables().items.get(&h)) else { continue };
            assert_eq!(buckets().by_manifest.get(&def.bucket), Some(&b), "content {c}");
        }
        assert!(buckets().by_manifest.len() >= 20);
    }
    #[test]
    fn infusion_uses_the_curve_floor_and_tier_rate() {
        let tier = 2127292149;
        assert_eq!(infusion_gain(tier, 10.0), Some(5.0));
        assert!((infusion_gain(tier, 1.5).unwrap() - 1.0).abs() < 0.0001);
        assert_eq!(infusion_gain(tier, 0.5), Some(0.5));
        assert_eq!(infusion_gain(4008398120, 10.0), Some(10.0));
        assert_eq!(infusion_gain(0, 10.0), None);
        let attack = stat_curves().iter().find(|c| c.hash == 368428387).unwrap();
        assert_eq!(attack.primary(40, 0), Some(200));
        assert_eq!(attack.primary(40, 10), Some(210));
    }

    #[test]
    fn drop_light_level_round_trips_within_one_curve_step() {
        let curve = stat_curves().iter().find(|c| c.index == 0).unwrap();
        for light in [200u32, 280, 300, 330, 385, 400] {
            let level = level_for_drop_light(light).expect("curve 0 present");
            let got = curve.primary(level, 0).unwrap();
            assert!(got >= light, "light={light}: level {level} gives {got}");
            let below = curve.primary(level - 1, 0).unwrap();
            assert!(below < light, "light={light}: level {} already gives {below}", level - 1);
            assert!(got - light < 10, "light={light}: level {level} gives {got}");
        }
        assert_eq!(level_for_drop_light(200), Some(40));
        assert_eq!(level_for_drop_light(0), None);
        assert_eq!(level_for_drop_light(9999), Some(80), "above the curve: its top level");
    }

    /// #966: the shared Guardian's full set, served at `D1_SHARED_GEAR_LIGHT=385`, is at least the Light the curve
    /// gives the highest activity level the launcher offers (no recommended Light is exported: activityPower is 0).
    #[test]
    fn the_shared_guardians_gear_reaches_every_launcher_activity() {
        if std::env::var_os("D1_EBOOT").is_none() {
            eprintln!("skipped: D1_EBOOT is not set (the item codec reads the executable)");
            return;
        }
        let rows = |t: &'static str| t.lines().filter(|l| !l.starts_with('#')).map(|l| l.split('\t').collect::<Vec<_>>());
        let worlds = include_str!("../../../../fixtures/56578/worlds/activities.tsv");
        let levels = include_str!("rewards/tables/activities.tsv");
        let top = rows(include_str!("../../../../../tools/launcher/activities.tsv"))
            .filter(|f| f[0] != "index")
            .map(|a| {
                let hash = rows(worlds).find(|w| w[0] == a[0]).map(|w| u32::from_str_radix(&w[1][2..], 16).unwrap()).expect("index");
                rows(levels).find(|l| l[0].parse() == Ok(hash)).map(|l| l[1].parse::<i32>().unwrap()).expect("level")
            })
            .max()
            .unwrap();
        let curve = light_curve().unwrap();
        let needed = curve.primary(top, 0).unwrap();

        let fx = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578/characters");
        let decode = |tag: u32, p: std::path::PathBuf| d1_rsat::decode(tag, &std::fs::read(p).unwrap()).unwrap().object;
        let profile = decode(0x8080_1743, fx.join("grants/profile-mission-gear-th.bin"));
        let mut files: Vec<_> = std::fs::read_dir(fx.join("inventory-mission-gear")).unwrap().map(|e| e.unwrap().path()).collect();
        files.push(fx.join("grants/khvostov-3598.bin"));
        let elements: Vec<_> = files
            .iter()
            .map(|p| d1_rsat::decode(0x8080_1732, &gear_element_at(&std::fs::read(p).unwrap(), 385).unwrap()).unwrap().object)
            .collect();
        // The client's sum (player_store::gear_light): curve 0's weights over the equip slots, an empty slot 0.
        let (mut sum, mut total) = (0, 0);
        for [key, weight] in &curve.slot_weights {
            let at = crate::progression::layout::EQUIPPED + 8 * usize::from(key >> 8);
            let soid = &profile[at..at + 8];
            total += u32::from(*weight);
            if let Some(e) = elements.iter().find(|e| &e[..8] == soid) {
                use crate::investment::snapshot::element as el;
                sum += u32::from(*weight) * curve.primary(el::i32_at(e, el::LEVEL), el::i16_at(e, el::CURVE_OFFSET)).unwrap();
            }
        }
        assert!(sum / total >= needed.max(385), "gear Light {} under {needed} (activity level {top})", sum / total);
    }

    #[test]
    fn level_for_light_inverts_exported_light_curve() {
        let cases = [
            (3u32, 0.0f32),
            (5, 1.0),
            (100, 20.0),
            (200, 40.0),
            (260, 46.0),
            (300, 50.0),
            (332, 53.2),
            (400, 60.0),
            (600, 80.0),
        ];
        for (light, want) in cases {
            let got = level_for_light(light).expect("curve 0 present");
            assert!((got - want).abs() < 1e-4, "light={light}: got {got}, want {want}");
        }
    }
}
