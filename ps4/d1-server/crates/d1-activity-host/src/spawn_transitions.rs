// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! The spawn point a mission names for its start and for the areas the host moves the party to.
//!
//! An area holds several named sets of spawn points (`insertion-points.tsv`, from the packages). The client picks the set
//! whose name the server sends: beside the start region in `global_activity_state`, and in the group's slice-set request.
//! Without a name it takes `default`, which in an area several missions share can be another mission's place (King of the
//! Mountain started at the summit, where its last fight is). `spawn-transitions.tsv` holds the names we know.

use std::collections::HashMap;
use std::sync::OnceLock;

/// FNV-1 of the empty name: the client takes the area's default spawn points.
pub const UNNAMED: u32 = 0x811C_9DC5;

const TABLE: &str = include_str!("../../../../fixtures/56578/worlds/spawn-transitions.tsv");

fn table() -> &'static HashMap<(&'static str, &'static str), u32> {
    static T: OnceLock<HashMap<(&'static str, &'static str), u32>> = OnceLock::new();
    T.get_or_init(|| {
        TABLE
            .lines()
            .filter(|l| !l.starts_with('#'))
            .filter_map(|l| {
                let mut f = l.split('\t');
                let key = (f.next()?, f.next()?);
                Some((key, u32::from_str_radix(f.next()?.strip_prefix("0x")?, 16).ok()?))
            })
            .collect()
    })
}

/// The spawn point the mission starts at.
pub fn start(world: &str) -> Option<u32> {
    table().get(&(world, "start")).copied()
}

/// The spawn point a script phase names for its move, by the FNV-1 of the phase's name. Two phases of one area can name
/// different points (the Heart's arena in The Black Garden, after its cutscene).
pub fn phase(world: &str, name_hash: u32) -> Option<u32> {
    table().iter().find(|((w, p), _)| *w == world && p.starts_with("phase:") && fnv1(&p[6..]) == name_hash).map(|(_, h)| *h)
}

/// `D1_AH_SCRIPTS_START_POINT=INDEX:HASH[,...]` (lab, beside `D1_AH_SCRIPTS_START_PHASE`): the spawn point a run that starts
/// at a later script phase lands on, by its name's hash. Each checkpoint of a raid has its own in one and the same area
/// (the Gorgons' start and their exit in Vault of Glass), and the area's first or unnamed set is whichever comes.
/// It holds for the activity's landing with or without a later start phase, and only with `D1_AH_SPAWN_TRANSITIONS=1`.
pub fn start_point(activity: u16) -> Option<u32> {
    static T: OnceLock<HashMap<u16, u32>> = OnceLock::new();
    T.get_or_init(|| parse_start_points(&std::env::var("D1_AH_SCRIPTS_START_POINT").unwrap_or_default())).get(&activity).copied()
}

fn parse_start_point(pair: &str) -> Option<(u16, u32)> {
    let (index, hash) = pair.split_once(':')?;
    let hash = hash.trim();
    let hash = hash.strip_prefix("0x").or_else(|| hash.strip_prefix("0X")).unwrap_or(hash);
    Some((index.trim().parse().ok()?, u32::from_str_radix(hash, 16).ok()?))
}

fn parse_start_points(text: &str) -> HashMap<u16, u32> {
    text.split(',')
        .map(str::trim)
        .filter(|pair| !pair.is_empty())
        .filter_map(|pair| {
            let entry = parse_start_point(pair);
            if entry.is_none() {
                tracing::warn!("D1_AH_SCRIPTS_START_POINT: {pair:?} is not ACTIVITY:HASH (a spawn point's name hash, hexadecimal): left out");
            }
            entry
        })
        .collect()
}

fn fnv1(name: &str) -> u32 {
    name.bytes().fold(UNNAMED, |h, b| h.wrapping_mul(0x0100_0193) ^ u32::from(b))
}

/// The spawn point for a host move into slice set `region`.
pub fn area(world: &str, region: u32) -> Option<u32> {
    table().get(&(world, region.to_string().as_str())).copied()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_later_start_names_its_own_point() {
        let t = parse_start_points("12:0xF8658987, 13:e2207c3b,14,x:1,15:zz");
        assert_eq!((t.len(), t.get(&12), t.get(&13)), (2, Some(&0xF865_8987), Some(&0xE220_7C3B)));
        assert!(parse_start_points("").is_empty());
    }

    const POINTS: &str = include_str!("../../../../fixtures/56578/worlds/insertion-points.tsv");
    const SETS: &str = include_str!("../../../../fixtures/56578/worlds/slice-sets.tsv");
    const ACTIVITIES: &str = include_str!("../../../../fixtures/56578/worlds/activities.tsv");

    fn rows(t: &'static str) -> impl Iterator<Item = Vec<&'static str>> {
        t.lines().filter(|l| !l.starts_with('#')).map(|l| l.split('\t').collect())
    }

    /// Every name is a spawn point the packages hold in the very area it is sent for, and a known name hashes to its value.
    #[test]
    fn every_name_is_a_spawn_point_of_its_area() {
        let mut n = 0;
        for r in rows(TABLE).skip(1).filter(|r| r.len() == 5) {
            let (world, set, hash, name) = (r[0], r[1], r[2], r[3]);
            let set = if set == "start" {
                rows(ACTIVITIES).find(|a| a[4] == world).unwrap_or_else(|| panic!("{world}: no activity"))[5]
            } else {
                set
            };
            // A phase's area is its script's `@phase(name, area)`.
            let area = set.strip_prefix("phase:").map(|p| script_area(world, p));
            let holds = |s: &Vec<&str>| rows(POINTS).any(|p| p[0] == s[7] && p[1] == s[8] && p[2].split(',').any(|h| h.starts_with(hash)));
            let mut sets = rows(SETS).filter(|s| s[0] == world && area.map_or(s[1] == set, |a| u32::from_str_radix(&s[5][2..], 16) == Ok(a)));
            assert!(sets.any(|s| holds(&s)), "{world} {set}: {hash} is not a spawn point there");
            if name != "-" {
                assert_eq!(format!("0x{:08x}", fnv1(name)), hash, "{name}");
            }
            n += 1;
        }
        assert_eq!(n, table().len(), "a malformed or doubled row");
    }

    /// The region hash of the area the script plays `phase` in.
    fn script_area(world: &str, phase: &str) -> u32 {
        let f = format!("{}/../../../scripts/56578/{world}/es/{world}/{world}.es", env!("CARGO_MANIFEST_DIR"));
        let es = std::fs::read_to_string(&f).unwrap_or_else(|e| panic!("{f}: {e}"));
        let line = es.lines().find(|l| l.starts_with(&format!("@phase(\"{phase}\""))).unwrap_or_else(|| panic!("{world}: no phase {phase}"));
        let area = line.split([',', ')']).nth(1).unwrap_or_else(|| panic!("{line}")).trim().trim_matches('"');
        area.strip_prefix("0x").map_or_else(|| fnv1(area), |h| u32::from_str_radix(h, 16).unwrap())
    }

    #[test]
    fn a_phase_names_its_own_spawn_point() {
        let hopdown = fnv1("phase_lowergarden_hopdown");
        assert_eq!(phase("act_mars_m07_lowergarden", hopdown), Some(fnv1("m07_hopdown")));
        assert_eq!(phase("mission_pug", hopdown), None);
    }

    #[test]
    fn a_mission_without_a_name_has_none() {
        assert!(start("mission_pug").is_some());
        assert_eq!(area("mission_pug", 8), start("mission_pug"));
        assert_eq!(start("city_tower_default1"), None);
        assert_eq!(area("mission_pug", 0), None);
    }
}
