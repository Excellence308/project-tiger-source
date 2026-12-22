// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! Sensor lists used by world tables, mission steps and live control commands.
//!
//! A list may override the launch authority with `@authority MACHINE[,SEQ[,APPLIED]]`
//! and lifetime phase with `@phase N` (-1 through 14, the four-bit bias-1 wire enum).
//! All three callers must honour it: the local machine can change on a slice crossing.

use anyhow::{bail, Context, Result};
use d1_oracle::sensor::{SensorAuthority, SensorClientRef, SensorPhaseUpdate};

/// Clone the launch parameters, replace the clients and apply list-local settings.
/// The lifetime record is emitted separately by the sensor encoder, so exclude its
/// duplicate from the list. Team selection only changes player-bundle A values.
pub fn params_for_list(
    base: &SensorPhaseUpdate,
    group: u32,
    team: i32,
    text: &str,
) -> Result<SensorPhaseUpdate> {
    let mut params = base.clone();
    params.name_hash = group;
    params.clients.clear();
    // The lifetime record's sub differs between worlds (3 in the Highway and First Light, 2 in
    // the Tower). A list naming exactly one lifetime row for `group` names the record; with
    // none the launch sub stands. The patrols' groups have two. With several, the lowest is taken
    // unless the launch sub is one of them: inferred from a live capture of another build (51539),
    // where Patrol the Cosmodrome held 3 at 0x0EC11855/0x10/180 and 0 at 182. On 56578 the six
    // patrol worlds load with it (pat93f to pat97f, pat424f). A frame whose lifetime name is
    // absent from the world is not applied (sense56: 1 of 100 Tower clients delivered under sub 3).
    let lifetime_subs: Vec<i16> = text
        .lines()
        .filter_map(|l| SensorClientRef::parse_line(l.split('#').next().unwrap_or("").trim()))
        .filter(|c| c.name_hash == group && c.name_i8 == base.name_i8)
        .map(|c| c.name_sub)
        .collect();
    if !lifetime_subs.contains(&params.name_sub) {
        if let Some(sub) = lifetime_subs.iter().min() {
            params.name_sub = *sub;
        }
    }
    let mut authority_seen = false;
    let mut phase_seen = false;
    for (index, line) in text.lines().enumerate() {
        let line = line.split('#').next().unwrap_or("").trim();
        if line.split_whitespace().next() == Some("@authority") {
            if authority_seen {
                bail!("duplicate @authority on line {}", index + 1);
            }
            authority_seen = true;
            let value = line.trim_start_matches("@authority").trim();
            params.authority = Some(
                parse_authority(value)
                    .with_context(|| format!("@authority on line {}", index + 1))?,
            );
        } else if line.split_whitespace().next() == Some("@phase") {
            if phase_seen {
                bail!("duplicate @phase on line {}", index + 1);
            }
            phase_seen = true;
            let value = line.trim_start_matches("@phase").trim();
            let phase: i8 = value
                .parse()
                .with_context(|| format!("@phase on line {}: want -1..14", index + 1))?;
            if !(-1..=14).contains(&phase) {
                bail!("@phase on line {}: want -1..14", index + 1);
            }
            params.phase = phase;
        } else if let Some(mut client) = SensorClientRef::parse_line(line) {
            if client.name_hash == group
                && client.name_i8 == params.name_i8
                && client.name_sub == params.name_sub
            {
                continue;
            }
            if let Some((0x8080_22A5, image)) = client.a_value.as_mut() {
                if image.len() >= 0x3C {
                    image[0x38..0x3C].copy_from_slice(&team.to_le_bytes());
                }
            }
            params.clients.push(client);
        }
    }
    Ok(params)
}

/// The lifetime phase a list names itself with `@phase N`, if it does. [`params_for_list`] falls
/// back to the launch phase (`D1_AH_SENSOR_PHASE`) without one; the script bridge does not (it
/// starts every world at the live hosts' first value, 0).
pub fn listed_phase(text: &str) -> Option<i8> {
    text.lines()
        .map(|l| l.split('#').next().unwrap_or("").trim())
        .find(|l| l.split_whitespace().next() == Some("@phase"))
        .and_then(|l| l.trim_start_matches("@phase").trim().parse().ok())
        .filter(|p| (-1..=14).contains(p))
}

/// The two extra Tower area bundles (plaza/underwatch and hangar) appended to the Tower North
/// hand list when `D1_AH_TOWER_ALL_AREAS=1` is enabled (matching `tools/ps4_setup/d1-tower-npcs.py`).
pub const TOWER_ALL_AREAS_BUNDLES: [u32; 2] = [0x80c7_a31a, 0x80c7_a2ee];
/// Tower North's record group in `sensor-clients-city_tower_default1-squads.txt`.
pub const TOWER_NORTH_GROUP: u32 = 0x8d3f_1166;
/// Authority setting required for the all-areas Tower cast when no explicit `D1_AH_SENSOR_AUTHORITY`
/// was configured.
pub const TOWER_ALL_AREAS_AUTHORITY: &str = "3,1,0";

/// `D1_AH_TOWER_ALL_AREAS=1`: expand `city_tower_default1` world-table rows in memory with the
/// plaza and hangar records from `worlds/bundles.tsv` instead of cloning and patching fixtures on disk.
pub fn tower_all_areas_enabled() -> bool {
    std::env::var("D1_AH_TOWER_ALL_AREAS").is_ok_and(|v| v.trim() == "1")
}

/// Locate `worlds/bundles.tsv` for `D1_AH_TOWER_ALL_AREAS=1`: checks `D1_AH_WORLDS/bundles.tsv`
/// first, then `<world_table_dir>/../worlds/bundles.tsv`.
pub fn resolve_tower_bundles_tsv(world_table_path: &str) -> Option<std::path::PathBuf> {
    if let Ok(dir) = std::env::var("D1_AH_WORLDS") {
        let p = std::path::Path::new(&dir).join("bundles.tsv");
        if p.is_file() {
            return Some(p);
        }
    }
    let parent = std::path::Path::new(world_table_path).parent()?;
    let sibling = parent.join("../worlds/bundles.tsv");
    if sibling.is_file() {
        return Some(sibling);
    }
    None
}

/// Expand the Tower North sensor-client hand list with the plaza (`0x80c7a31a`) and hangar
/// (`0x80c7a2ee`) records from `worlds/bundles.tsv`, giving each appended squad (kind `0x1`)
/// the same diagnostic record tail as Tower North's squads (exact Rust equivalent of
/// `tools/ps4_setup/d1-tower-npcs.py`).
pub fn expand_tower_all_areas(hand_list: &str, bundles_tsv: &str) -> Result<String> {
    use std::collections::HashSet;
    let mut lines: Vec<String> = Vec::new();
    let mut have: HashSet<(u32, u8, i16)> = HashSet::new();
    let mut squad_tail: Option<String> = None;

    for raw_line in hand_list.lines() {
        let line = raw_line.trim_end_matches('\r');
        lines.push(line.to_string());
        let code = line.split('#').next().unwrap_or("").trim();
        let parts: Vec<&str> = code.split_whitespace().collect();
        if parts.len() >= 5 {
            let parse_hex_or_dec = |s: &str| -> Option<u32> {
                match s.strip_prefix("0x").or_else(|| s.strip_prefix("0X")) {
                    Some(h) => u32::from_str_radix(h, 16).ok(),
                    None => s.parse().ok(),
                }
            };
            if let (Some(group), Some(kind), Ok(idx)) = (
                parse_hex_or_dec(parts[0]),
                parse_hex_or_dec(parts[1]).and_then(|k| u8::try_from(k).ok()),
                parts[2].parse::<i16>(),
            ) {
                have.insert((group, kind, idx));
                if squad_tail.is_none()
                    && group == TOWER_NORTH_GROUP
                    && kind == 1
                    && parts[3] == "1"
                    && parts[4] == "1"
                    && parts.len() >= 7
                {
                    squad_tail = Some(parts[5..].join(" "));
                }
            }
        }
    }

    let tail = squad_tail.ok_or_else(|| {
        anyhow::anyhow!("no Tower North squad record found in hand list to derive squad tail")
    })?;

    for raw_row in bundles_tsv.lines() {
        let row = raw_row.trim_end_matches('\r');
        if row.is_empty() || row.starts_with('#') || row.starts_with("bundle_tag\t") {
            continue;
        }
        let cols: Vec<&str> = row.split('\t').collect();
        if cols.len() < 4 {
            continue;
        }
        let bundle_tag = match cols[0].strip_prefix("0x").or_else(|| cols[0].strip_prefix("0X")) {
            Some(h) => u32::from_str_radix(h, 16).ok(),
            None => cols[0].parse().ok(),
        };
        let Some(bundle_tag) = bundle_tag.filter(|t| TOWER_ALL_AREAS_BUNDLES.contains(t)) else {
            continue;
        };
        let group = match cols[1].strip_prefix("0x").or_else(|| cols[1].strip_prefix("0X")) {
            Some(h) => u32::from_str_radix(h, 16).with_context(|| format!("bad group {:?}", cols[1]))?,
            None => cols[1].parse().with_context(|| format!("bad group {:?}", cols[1]))?,
        };
        lines.push(format!(
            "# D1_AH_TOWER_ALL_AREAS: bundle {bundle_tag:#010x} (group {group:#010x}, bubble {}) from worlds/bundles.tsv",
            cols[2]
        ));
        for rec in cols[3].split_whitespace() {
            let p: Vec<&str> = rec.split(':').collect();
            if p.len() != 3 || p[2].len() != 2 {
                bail!("unexpected record {rec:?} in worlds/bundles.tsv");
            }
            let kind: u8 = p[0].parse().with_context(|| format!("bad record kind in {rec:?}"))?;
            let idx: i16 = p[1].parse().with_context(|| format!("bad record index in {rec:?}"))?;
            if !have.insert((group, kind, idx)) {
                continue;
            }
            let ab = p[2].as_bytes();
            let mut out = format!(
                "{group:#010x} {kind:#x} {idx} {} {}",
                ab[0] as char, ab[1] as char
            );
            if kind == 1 {
                out.push(' ');
                out.push_str(&tail);
            }
            lines.push(out);
        }
    }

    let mut joined = lines.join("\n");
    joined.push('\n');
    Ok(joined)
}

/// Whether a list names its own launch authority (`@authority`).
pub fn lists_authority(text: &str) -> bool {
    text.lines()
        .map(|l| l.split('#').next().unwrap_or("").trim())
        .any(|l| l.split_whitespace().next() == Some("@authority"))
}

pub fn parse_authority(value: &str) -> Result<SensorAuthority> {
    let fields: Vec<&str> = value.split(',').map(str::trim).collect();
    if !(1..=3).contains(&fields.len()) || fields.iter().any(|f| f.is_empty()) {
        bail!("want MACHINE[,SEQ[,APPLIED]]");
    }
    let machine: u8 = fields[0].parse().context("machine must fit u8")?;
    let seq: u16 = fields
        .get(1)
        .unwrap_or(&"1")
        .parse()
        .context("sequence must fit u16")?;
    let applied = match fields.get(2).copied().unwrap_or("1") {
        "0" => false,
        "1" => true,
        _ => bail!("applied must be 0 or 1"),
    };
    Ok(SensorAuthority::all_to_with(machine, seq, applied))
}

/// A file named in a world table or mission-step list: a relative name is taken from the listing
/// file's own folder, so a list and its sensor files can be kept together (`ps4/fixtures/`).
pub fn listed_path(listing: &str, entry: &str) -> std::path::PathBuf {
    let entry = std::path::Path::new(entry);
    match std::path::Path::new(listing).parent() {
        Some(dir) if entry.is_relative() => dir.join(entry),
        _ => entry.to_path_buf(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn listed_paths_resolve_next_to_the_list() {
        assert_eq!(
            listed_path("fixtures/mission/steps.txt", "step1.txt"),
            std::path::Path::new("fixtures/mission").join("step1.txt")
        );
        let absolute = if cfg!(windows) { r"C:\lists\step1.txt" } else { "/lists/step1.txt" };
        assert_eq!(listed_path("fixtures/mission/steps.txt", absolute), std::path::Path::new(absolute));
        assert_eq!(listed_path("steps.txt", "step1.txt"), std::path::Path::new("step1.txt"));
    }

    // Synthetic configuration, with no captured client data or executable needed.
    fn base() -> SensorPhaseUpdate {
        SensorPhaseUpdate {
            gen: 7,
            name_hash: 42,
            name_i8: 16,
            name_sub: 3,
            phase: 3,
            tail: Some((8, 9)),
            clients: vec![SensorClientRef::parse_line("42 1 0 1 0").unwrap()],
            authority: Some(SensorAuthority::all_to_with(3, 1, false)),
        }
    }

    #[test]
    fn list_authority_replaces_launch_authority_without_changing_lifetime() {
        let base = base();
        let p = params_for_list(
            &base,
            99,
            -1,
            "# Divide-like synthetic list\n @authority 12, 2, 0 # transfer pending\n99 1 4 1 0\n",
        )
        .unwrap();
        assert_eq!(
            p.authority,
            Some(SensorAuthority::all_to_with(12, 2, false))
        );
        assert_eq!((p.name_hash, p.name_i8, p.name_sub), (99, 16, 3));
        assert_eq!((p.gen, p.phase, p.tail), (base.gen, base.phase, base.tail));
        assert_eq!(p.clients.len(), 1);
        assert_eq!(p.clients[0].name_sub, 4);
        assert_eq!(
            base.authority,
            Some(SensorAuthority::all_to_with(3, 1, false))
        );
    }

    #[test]
    fn missing_override_keeps_launch_authority_and_excludes_lifetime_duplicate() {
        let base = base();
        let p = params_for_list(&base, 99, 0, "99 16 3 1 0\n99 16 4 1 0\n").unwrap();
        assert_eq!(p.authority, base.authority);
        assert_eq!(p.clients.len(), 1);
        assert_eq!(p.clients[0].name_sub, 4);
    }

    #[test]
    fn a_single_lifetime_row_sets_the_record_sub() {
        // The Tower's lifetime record is sub 2; the launch default is 3.
        let p = params_for_list(&base(), 99, 0, "99 16 2 1 0 # lifetime\n99 12 4 1 1\n").unwrap();
        assert_eq!((p.name_hash, p.name_i8, p.name_sub), (99, 16, 2));
        assert_eq!(p.clients.len(), 1);
        assert_eq!(p.clients[0].name_i8, 12);
        // Another group's kind-16 row is an ordinary client and does not move the record.
        let p = params_for_list(&base(), 99, 0, "7 16 2 1 0\n").unwrap();
        assert_eq!((p.name_sub, p.clients.len()), (3, 1));
        // Without a lifetime row the launch sub stands.
        assert_eq!(
            params_for_list(&base(), 99, 0, "99 1 4 1 0")
                .unwrap()
                .name_sub,
            3
        );
    }

    #[test]
    fn authority_optional_fields_have_the_documented_defaults() {
        for (line, seq, applied) in [
            ("@authority 12", 1, true),
            ("@authority\t12,2", 2, true),
            ("@authority 12,2,0", 2, false),
        ] {
            let p = params_for_list(&base(), 99, 0, line).unwrap();
            assert_eq!(
                p.authority,
                Some(SensorAuthority::all_to_with(12, seq, applied))
            );
        }
    }

    #[test]
    fn malformed_authority_never_silently_falls_back_or_truncates() {
        for value in [
            "", "256", "-1", "12,65536", "12,no", "12,2,no", "12,2,2", "12,", "12,,0", "12,2,0,1",
        ] {
            let error =
                params_for_list(&base(), 99, 0, &format!("@authority {value}")).unwrap_err();
            assert!(error.to_string().contains("line 1"), "{value}: {error}");
        }
        assert!(params_for_list(&base(), 99, 0, "@authority 12\n@authority 3").is_err());
    }

    #[test]
    fn both_team_frames_patch_only_the_bundle_team() {
        let image = vec![0xABu8; 0x40];
        let hex: String = image.iter().map(|b| format!("{b:02x}")).collect();
        let list = format!("99 12 0 1 0 0x808022a5 {hex}\n99 4 1 1 0 0x808007d9 {hex}");
        for team in [0i32, -1] {
            let p = params_for_list(&base(), 99, team, &list).unwrap();
            let bundle = &p.clients[0].a_value.as_ref().unwrap().1;
            assert_eq!(&bundle[..0x38], &image[..0x38]);
            assert_eq!(&bundle[0x38..0x3C], &team.to_le_bytes());
            assert_eq!(&bundle[0x3C..], &image[0x3C..]);
            assert_eq!(&p.clients[1].a_value.as_ref().unwrap().1, &image);
        }
    }

    #[test]
    fn phase_override_applies_to_the_generated_lifetime_entry() {
        let b = base();
        let p =
            params_for_list(&b, 99, -1, "@phase 7 # postgame\n99 16 3 1 0\n99 1 4 1 0\n").unwrap();
        assert_eq!(p.phase, 7);
        assert_eq!((p.gen, p.tail, &p.authority), (b.gen, b.tail, &b.authority));
        assert_eq!(p.clients.len(), 1);
        assert_eq!(p.clients[0].name_sub, 4);
        assert_eq!(b.phase, 3);
        for phase in [-1, 0, 14] {
            assert_eq!(
                params_for_list(&b, 99, -1, &format!("@phase {phase}"))
                    .unwrap()
                    .phase,
                phase
            );
        }
    }

    /// The live hosts stepped a cinematic world's lifetime phase 0 -> 1 -> 4 and played each
    /// cinematic at 4, then 6 (notes/d1-live-speaker-timeline-2026-11-05.md). Our lists must say so,
    /// and name the world's lifetime record (sub 3), or the host's launch phase (3) goes out instead.
    #[test]
    fn the_cinematic_lists_carry_the_live_lifetime_phases() {
        let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
            .join("../../../fixtures/56578/mission");
        for world in ["cine_reveal", "cine_speaker", "cine_awoken"] {
            let play: &[&str] = match world {
                "cine_reveal" => &["cine_reveal-play-0.txt"],
                "cine_speaker" => &["cine_speaker-play.txt"],
                _ => &["cine_awoken-play-0.txt", "cine_awoken-play-1.txt"],
            };
            let mut lists = vec![
                (format!("sensor-clients-{world}-live.txt"), 0),
                (format!("{world}-phase-1.txt"), 1),
            ];
            lists.extend(play.iter().map(|f| (f.to_string(), 4)));
            lists.push((format!("{world}-done.txt"), 6));
            lists.push((format!("{world}-end.txt"), 8));
            for (file, phase) in lists {
                let text = std::fs::read_to_string(dir.join(&file))
                    .unwrap_or_else(|e| panic!("{file}: {e}"));
                let p = params_for_list(&base(), 0x4786_C0E0, -1, &text)
                    .unwrap_or_else(|e| panic!("{file}: {e:#}"));
                assert_eq!((p.phase, p.name_sub), (phase, 3), "{file}");
                assert!(
                    !p.clients
                        .iter()
                        .any(|c| c.name_hash == 0x4786_C0E0 && c.name_i8 == 16 && c.name_sub == 3),
                    "{file}: the lifetime record is the phase entry, not a client"
                );
            }
        }
    }

    #[test]
    fn mission_board_replaces_the_sample_score_but_keeps_the_reward() {
        use crate::scoreboard_rows as sr;
        let text = include_str!("../../../../fixtures/56578/postgame/agr-postgame-scoreboard-arcadia-ratio30.draft.txt");
        let mut p = params_for_list(&base(), 0x4786_C0E0, -1, text).unwrap();
        let board = |p: &SensorPhaseUpdate| p.clients.iter().filter_map(|c| c.a_value.as_ref())
            .find(|v| v.0 == sr::TAG).unwrap().1.clone();
        let template = board(&p);
        let score = sr::MissionScore { kills: 13, deaths: 1, orbs_created: 4 };
        let result = sr::MissionResult { player: [9; 8], score, ticks: 4321, host: 678 };
        result.apply(&mut p).unwrap();
        let b = board(&p);
        let row = sr::PLAYER_ROWS;
        let stat = |index: usize| {
            let off = row + sr::ROW_STATS + index * 4;
            f32::from_le_bytes(b[off..off + 4].try_into().unwrap())
        };
        assert_eq!(&b[row..row + 8], &result.player);
        assert_eq!((stat(0), stat(20), stat(22)), (13.0, 1.0, 1.0));
        assert_eq!(stat(21), 4.0);
        assert_eq!((stat(4), stat(18)), (0.0, 0.0));
        let rewards = row + sr::ROW_REWARD_COUNT..row + sr::PLAYER_STRIDE;
        assert_eq!(b[rewards.clone()], template[rewards]);
        assert_eq!(&b[sr::CLOCK_TICKS..sr::CLOCK_TICKS + 4], &result.ticks.to_le_bytes());
        assert_eq!(&b[sr::CLOCK_HOST..sr::CLOCK_HOST + 8], &result.host.to_le_bytes());
    }

    #[test]
    fn both_personal_results_and_phase_encode_with_stamp_positions() {
        use crate::codec::SchemaCodec;
        use crate::scoreboard_rows::{MissionResult, MissionScore};
        if !crate::eboot_or_skip("postgame sensor frames") {
            return;
        }
        let board = include_str!("../../../../fixtures/56578/postgame/agr-postgame-scoreboard-arcadia-ratio30.draft.txt");
        let phase = include_str!("../../../../fixtures/56578/mission/agr-postgame-phase7.draft.txt");
        let mut p = params_for_list(&base(), 0x4786_C0E0, -1, board).unwrap();
        let score = MissionScore { kills: 8, deaths: 1, orbs_created: 2 };
        MissionResult { player: [7; 8], score, ticks: 900, host: 123 }.apply(&mut p).unwrap();
        let phase = params_for_list(&base(), 0x4786_C0E0, -1, phase).unwrap();
        assert_eq!((p.phase, phase.phase), (3, 7));
        for frame in [p, phase] {
            let wire = SchemaCodec::build_sensor_aside(&frame).unwrap();
            assert!(SchemaCodec::sensor_stamp_bit(&wire).unwrap() < wire.len() * 8);
        }
    }

    #[test]
    fn malformed_phase_is_rejected_instead_of_ignored_or_wrapped() {
        for value in ["", "15", "-2", "256", "no", "7 8"] {
            let error = params_for_list(&base(), 99, -1, &format!("@phase {value}")).unwrap_err();
            assert!(error.to_string().contains("line 1"), "{value}: {error}");
        }
        assert!(params_for_list(&base(), 99, -1, "@phase 7\n@phase 3").is_err());
    }

    #[test]
    fn a_list_names_its_phase_and_authority_or_does_not() {
        assert_eq!(listed_phase("# x\n @phase 0 # the live first value\n99 1 4 1 0"), Some(0));
        assert_eq!(listed_phase("99 1 4 1 0\n# @phase 4"), None, "a comment is not a phase");
        assert_eq!(listed_phase("99 1 4 1 0"), None, "params_for_list's launch phase is not the list's");
        assert!(lists_authority("@authority 12"));
        assert!(!lists_authority("# @authority 12\n99 1 4 1 0"));
    }

    #[test]
    fn tower_all_areas_expands_plaza_and_hangar_squads_from_bundles_tsv() {
        let hand = include_str!("../../../../fixtures/56578/mission/sensor-clients-city_tower_default1-squads.txt");
        let bundles = include_str!("../../../../fixtures/56578/worlds/bundles.tsv");
        let expanded = expand_tower_all_areas(hand, bundles).unwrap();
        let before = params_for_list(&base(), 0x40ae_bf90, 0, hand).unwrap();
        let after = params_for_list(&base(), 0x40ae_bf90, 0, &expanded).unwrap();
        assert!(after.clients.len() > before.clients.len(), "expanded list adds plaza and hangar records");
        let plaza_squads = after.clients.iter().filter(|c| c.name_hash == 0x8cc3_1436 && c.name_i8 == 1 && c.a_value.is_some()).count();
        let hangar_squads = after.clients.iter().filter(|c| c.name_hash == 0x19d4_3443 && c.name_i8 == 1 && c.a_value.is_some()).count();
        assert_eq!(plaza_squads, 18, "plaza/underwatch squads from bundle 0x80c7a31a");
        assert_eq!(hangar_squads, 16, "hangar squads from bundle 0x80c7a2ee");
    }
}
