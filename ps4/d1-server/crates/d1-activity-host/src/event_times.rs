// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! When and where the public events of the patrol areas come (`D1_AH_PUBLIC_AMBIENT`), by the clock on the wall.
//!
//! Bungie never published its schedule. Where this one comes from:
//!
//! - **Players' timers** of 2014 and 2015 (<https://arkahnx.technology/destiny/>, still running; the lists of destinypublicevents.com
//!   and Destinypedia agree with it to some minutes): each area has one or two windows of four minutes in the hour, [`AREAS`]. Their
//!   notes: an event may also not come, and which kind comes changes, also to a fight that is none (two factions, Pikes).
//! - **Ours**: the minute in the window, that one in four stays away ([`COMES`]), that every kind an area has is as likely as the
//!   others, the windows of an area the timers do not have, and how long a late player still finds one ([`STAYS`]).
//!
//! The live captures of 2026 had an instance's first event 463 and 472 s after the instance started, so in them it went by the
//! instance and not by the clock. An instance here starts as its first player walks in, and lives while somebody is in it: by its own
//! age every event would come eight minutes after one's arrival, and never elsewhere.
//!
//! All of it follows from the hour and the area alone ([`slots`]): every host says the same, before and after a restart, and whoever
//! wants to know what comes where can ask without an instance.

use std::collections::HashMap;
use std::sync::Mutex;
use std::time::{Duration, Instant};

/// One patrol area: the bundle of its events, its windows (the minute of the hour each opens) and its events by kind, each with the
/// names of its rows and how many there are of them (the content's; a test holds them against the scripts).
#[derive(Debug, PartialEq, Eq)]
pub struct Area {
    pub bundle: u32,
    pub name: &'static str,
    pub windows: &'static [u64],
    pub kinds: &'static [(&'static str, &'static [(&'static str, u32)])],
}

const CREWS: &str = "Defeat the Extraction Crews";
const WARSAT: &str = "Defend the Warsat";
const WALKER: &str = "Destroy the Fallen Walker";
const TARGET: &str = "Eliminate the Target";
const VEX: &str = "Prevent Vex Sacrifices";
/// Not a public event to the players, but it comes in the place of one (their notes).
const FIGHT: &str = "The enemy is moving against each other";
/// Nor is this one.
const PIKES: &str = "A roving band of Pikes";

/// How long a window is open (players' timers).
const WINDOW: u64 = 4 * 60;
/// Open value (ours): of so many windows one stays empty.
const COMES: u64 = 4;
/// Open value (ours): who comes into an area no later than this after its event was due still has it, from its beginning.
const STAYS: u64 = 4 * 60;
/// Open value (ours): how long after an area's start its game has everything an event needs.
const SETTLED: Duration = Duration::from_secs(30);
/// The scripts' own pause after an event, until the patrol's enemies are back (`BACK`, tools/script-host/tools/story-gen/events.mjs).
const BACK: Duration = Duration::from_secs(60);
/// LAB: a fight of two factions and a band of Pikes have no objective to tell their end by, so this is how long they go on at most
/// (`STAGES`, `ROAMS` and what comes before and after them, there).
const FIGHTS: Duration = Duration::from_secs(310);

pub const AREAS: &[Area] = &[
    Area {
        bundle: 0xD2C2_2DCF,
        name: "Skywatch",
        windows: &[28, 58],
        kinds: &[(WARSAT, &[("pf_event_countdown_2factions", 1)]), (FIGHT, &[("pf_event_skirmish", 1)])],
    },
    Area {
        bundle: 0x358E_BAE1,
        name: "Mothyards",
        windows: &[0, 27],
        kinds: &[
            (WARSAT, &[("pf_event_countdown_dropship_only", 2)]),
            (CREWS, &[("pf_event_dropship_multipoint_fallen", 2)]),
            (TARGET, &[("pf_event_patrol", 1)]),
        ],
    },
    Area { bundle: 0xED3C_5B0A, name: "The Steppes", windows: &[13, 44], kinds: &[(CREWS, &[("pf_event_dropship_multipoint_fallen", 2)])] },
    Area {
        bundle: 0x0EAC_8B67,
        name: "Forgotten Shore",
        windows: &[11, 40],
        kinds: &[
            (WARSAT, &[("pf_event_countdown_dropship", 1)]),
            (CREWS, &[("pf_event_dropship_multipoint_fallen", 2)]),
            (TARGET, &[("pf_event_patrol", 2)]),
            (PIKES, &[("pf_event_pike_gang", 1)]),
        ],
    },
    Area { bundle: 0x7C28_45CF, name: "The Divide", windows: &[16, 43], kinds: &[(WALKER, &[("pf_event_tank_drop", 3)])] },
    Area {
        bundle: 0x3D2F_A81A,
        name: "Rocketyard",
        windows: &[26],
        kinds: &[(TARGET, &[("pf_event_patrol", 2)]), (FIGHT, &[("pf_event_skirmish", 1)])],
    },
    Area {
        bundle: 0x2521_1ADD,
        name: "Archer's Line",
        windows: &[26, 46],
        kinds: &[(WARSAT, &[("pf_event_countdown_dropship", 3)]), (CREWS, &[("pf_event_dropship_multipoint_fallen", 1)])],
    },
    Area {
        bundle: 0xE95E_66C4,
        name: "Hellmouth",
        windows: &[37],
        kinds: &[
            (WARSAT, &[("pf_event_countdown_2factions", 1)]),
            (CREWS, &[("pf_event_dropship_multipoint_fallen", 1)]),
            (TARGET, &[("pf_event_patrol", 2)]),
        ],
    },
    Area {
        bundle: 0xC37F_F456,
        name: "Anchor of Light",
        windows: &[7],
        kinds: &[
            (WARSAT, &[("pf_event_countdown_dropship", 1), ("pf_event_countdown_dropship_only", 1)]),
            (WALKER, &[("pf_event_tank_drop", 1)]),
            (TARGET, &[("pf_event_patrol", 1)]),
        ],
    },
    Area {
        bundle: 0x5E4D_227E,
        name: "The Citadel",
        windows: &[15, 42],
        kinds: &[(TARGET, &[("pf_event_patrol", 2)]), (VEX, &[("pf_event_vex_block", 3)])],
    },
    Area {
        bundle: 0x5617_FD19,
        name: "Ember Caves",
        windows: &[34],
        kinds: &[
            (CREWS, &[("pf_event_dropship_multipoint_fallen", 1)]),
            (WALKER, &[("pf_event_tank_drop", 1)]),
            (PIKES, &[("pf_event_pike_gang", 1)]),
        ],
    },
    Area { bundle: 0x900B_8F02, name: "Ishtar Cliffs", windows: &[3, 33], kinds: &[(VEX, &[("pf_event_vex_block", 3)])] },
    Area {
        bundle: 0xA15F_3EAF,
        name: "Scablands",
        windows: &[29, 49],
        kinds: &[(WARSAT, &[("pf_event_countdown_2factions", 1)]), (TARGET, &[("pf_event_patrol", 2)])],
    },
    Area { bundle: 0xE098_4F46, name: "The Hollows", windows: &[52], kinds: &[(TARGET, &[("pf_event_patrol", 1)])] },
    // Not in the players' timers: the windows of these two are ours.
    Area { bundle: 0x6B77_9E60, name: "Ishtar Commons", windows: &[20, 50], kinds: &[(FIGHT, &[("pf_event_skirmish", 1)])] },
    Area { bundle: 0xAD07_6D44, name: "Rubicon Wastes", windows: &[10], kinds: &[(TARGET, &[("pf_event_patrol", 2)])] },
    Area {
        bundle: 0x9F54_29A5,
        name: "The Barrens",
        windows: &[2, 32],
        kinds: &[(WARSAT, &[("pf_event_countdown_dropship", 1)]), (TARGET, &[("pf_event_patrol", 2)]), (FIGHT, &[("pf_event_skirmish", 1)])],
    },
    Area {
        bundle: 0xC46E_75EF,
        name: "Buried City",
        windows: &[21],
        kinds: &[(WARSAT, &[("pf_event_countdown_dropship_only", 1)]), (TARGET, &[("pf_event_patrol", 2)])],
    },
];

/// An event of an area: when it is due (seconds since 1970) and which it is, by the name its rows begin with.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Slot {
    pub at: u64,
    pub kind: &'static str,
    pub event: String,
}

/// The same numbers for the same area and window anywhere (splitmix64).
struct Dice(u64);

impl Dice {
    fn below(&mut self, n: u64) -> u64 {
        self.0 = self.0.wrapping_add(0x9E37_79B9_7F4A_7C15);
        let mut z = self.0;
        z = (z ^ (z >> 30)).wrapping_mul(0xBF58_476D_1CE4_E5B9);
        z = (z ^ (z >> 27)).wrapping_mul(0x94D0_49BB_1331_11EB);
        (z ^ (z >> 31)) % n
    }
}

/// The events of `area` in the clock hour `hour` (hours since 1970), the earlier first.
pub fn slots(area: &Area, hour: u64) -> Vec<Slot> {
    area.windows
        .iter()
        .filter_map(|minute| {
            let mut dice = Dice((u64::from(area.bundle) << 32) ^ (hour * 60 + minute));
            if dice.below(COMES) == 0 {
                return None;
            }
            let at = hour * 3600 + minute * 60 + dice.below(WINDOW);
            let (kind, rows) = area.kinds[dice.below(area.kinds.len() as u64) as usize];
            let mut nth = dice.below(rows.iter().map(|r| u64::from(r.1)).sum()) as u32;
            let (name, _) = rows.iter().find(|(_, n)| nth < *n || { nth -= n; false })?;
            Some(Slot { at, kind, event: format!("{name}[{nth}]") })
        })
        .collect()
}

/// The events of all areas from `from` (seconds since 1970) for `seconds`, in the order they come.
pub fn coming(from: u64, seconds: u64) -> Vec<(&'static Area, Slot)> {
    let hours = (from / 3600).saturating_sub(1)..=(from + seconds) / 3600; // a window can go on into the next hour
    let mut all: Vec<_> = AREAS.iter().flat_map(|a| hours.clone().flat_map(move |h| slots(a, h)).map(move |s| (a, s))).collect();
    all.retain(|(_, s)| (from..from + seconds).contains(&s.at));
    all.sort_by_key(|(_, s)| s.at);
    all
}

/// LAB (`D1_SCRIPTHOST_EVENT_WAIT=60`): an area's events in turn, this many seconds after it starts and after one another; with
/// `D1_SCRIPTHOST_EVENT_KIND=vex` those alone whose rows' name has the word in it.
#[derive(Debug, Clone)]
pub struct Lab {
    pub wait: Duration,
    pub only: String,
}

impl Lab {
    pub fn from_env() -> Option<Self> {
        let set = |k: &str| std::env::var(k).unwrap_or_default().trim().to_string();
        let wait = set("D1_SCRIPTHOST_EVENT_WAIT").parse().ok()?;
        Some(Self { wait: Duration::from_secs(wait), only: set("D1_SCRIPTHOST_EVENT_KIND") })
    }

    /// One of each kind, then the second of each, and so on.
    fn turns(&self, area: &Area) -> Vec<String> {
        let rows: Vec<_> = area.kinds.iter().flat_map(|k| k.1).filter(|r| r.0.contains(&self.only)).collect();
        let most = rows.iter().map(|r| r.1).max().unwrap_or(0);
        (0..most).flat_map(|i| rows.iter().filter(move |r| i < r.1).map(move |r| format!("{}[{i}]", r.0))).collect()
    }
}

/// When each area last had an event, whichever instance of it that was.
static LAST: Mutex<Option<HashMap<u32, u64>>> = Mutex::new(None);

/// One instance's events: says when its scripts are to begin one, and which.
#[derive(Debug, Clone)]
pub struct EventCalls {
    area: Option<&'static Area>,
    lab: Option<Lab>,
    /// The scripts' start: on this process's clock, and the wall's.
    since: Option<(Instant, u64)>,
    /// The last event it called for.
    called: u64,
    turn: usize,
    /// LAB: when the next one is due.
    next: Option<Instant>,
}

impl EventCalls {
    pub fn new(bundles: &[u32], lab: Option<Lab>) -> Self {
        let area = AREAS.iter().find(|a| bundles.contains(&a.bundle));
        Self { area, lab, since: None, called: 0, turn: 0, next: None }
    }

    /// The event that is to begin now (`unix`: the wall's clock, seconds since 1970), once. To be asked from the scripts' start on.
    pub fn due(&mut self, now: Instant, unix: u64) -> Option<Slot> {
        let area = self.area?;
        let (since, came) = *self.since.get_or_insert((now, unix));
        if let Some(lab) = &self.lab {
            if now < *self.next.get_or_insert(since + lab.wait) {
                return None;
            }
            let turns = lab.turns(area);
            let event = turns.get(self.turn % turns.len().max(1))?.clone();
            self.turn += 1;
            // The others until this one is over.
            self.next = Some(now + if ["pf_event_skirmish", "pf_event_pike_gang"].iter().any(|e| event.starts_with(e)) { FIGHTS + BACK + lab.wait } else { Duration::from_secs(86_400) });
            return Some(Slot { at: unix, kind: "in turn (D1_SCRIPTHOST_EVENT_WAIT)", event });
        }
        if now.saturating_duration_since(since) < SETTLED {
            return None;
        }
        let hour = unix / 3600;
        let slot = (hour.saturating_sub(1)..=hour).flat_map(|h| slots(area, h)).find(|s| (s.at..s.at + STAYS).contains(&unix) && s.at != self.called)?;
        self.called = slot.at;
        let mut last = LAST.lock().ok()?;
        let had = last.get_or_insert_with(HashMap::new).insert(area.bundle, slot.at);
        // Who comes late to one that others already had does not get it again.
        (slot.at >= came || had != Some(slot.at)).then_some(slot)
    }

    /// The event is over.
    pub fn over(&mut self, now: Instant) {
        if let Some(lab) = &self.lab {
            self.next = Some(now + BACK + lab.wait);
        }
    }
}

/// `at` as a time of the day (UTC), for the log.
pub fn clock(at: u64) -> String {
    format!("{:02}:{:02} UTC", at / 3600 % 24, at / 60 % 60)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::{BTreeMap, BTreeSet};

    const HOUR: u64 = 500_000;

    #[test]
    fn an_areas_events_are_the_ones_its_scripts_have() {
        let scripts = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../scripts/56578");
        let mut theirs = BTreeMap::new();
        for world in ["ambient_cosmo", "ambient_moon", "ambient_venus", "ambient_mars"] {
            for f in std::fs::read_dir(scripts.join(format!("{world}/es/{world}/{world}"))).unwrap() {
                let text = std::fs::read_to_string(f.unwrap().path()).unwrap();
                if !text.contains("script sc_public_events()") {
                    continue;
                }
                let bundle = text.split("@activity_bundle(0x").nth(1).and_then(|t| u32::from_str_radix(&t[..8], 16).ok()).unwrap();
                let events: BTreeSet<_> = text.lines().filter(|l| l.ends_with(".is_due():")).filter_map(|l| l.trim().strip_prefix("if ")?.split_once("].").map(|e| format!("{}]", e.0))).collect();
                theirs.insert(bundle, events);
            }
        }
        let ours: BTreeMap<_, BTreeSet<_>> = AREAS
            .iter()
            .map(|a| (a.bundle, a.kinds.iter().flat_map(|k| k.1).flat_map(|(name, n)| (0..*n).map(move |i| format!("{name}[{i}]"))).collect()))
            .collect();
        assert_eq!(ours, theirs);
    }

    #[test]
    fn events_come_in_their_windows_most_of_the_time_and_any_kind_of_an_area() {
        let hours = 400;
        for a in AREAS {
            let all: Vec<_> = (HOUR..HOUR + hours).flat_map(|h| slots(a, h)).collect();
            let share = all.len() as f64 / (hours as usize * a.windows.len()) as f64;
            assert!((0.65..0.85).contains(&share), "{}: {share}", a.name);
            assert!(all.iter().all(|s| a.windows.iter().any(|w| (s.at % 3600 + 3600 - w * 60) % 3600 < WINDOW)), "{}", a.name);
            let kinds: BTreeSet<_> = all.iter().map(|s| s.kind).collect();
            assert_eq!(kinds.len(), a.kinds.len(), "{}", a.name);
            let events: BTreeSet<_> = all.iter().map(|s| &s.event).collect();
            assert_eq!(events.len(), a.kinds.iter().flat_map(|k| k.1).map(|r| r.1 as usize).sum::<usize>(), "{}: each place", a.name);
        }
        let day = coming(HOUR * 3600, 86_400);
        assert!(day.windows(2).all(|w| w[0].1.at <= w[1].1.at));
        assert_eq!(day, coming(HOUR * 3600, 86_400), "the same whenever one asks");
        assert_ne!(slots(&AREAS[1], HOUR), slots(&AREAS[1], HOUR + 1), "not every hour the same");
    }

    /// Asks `calls` every second from `from` to `to`; the clock of the process is the wall's here.
    fn ask(calls: &mut EventCalls, zero: Instant, from: u64, to: u64) -> Vec<(u64, String)> {
        (from..to).filter_map(|t| calls.due(zero + Duration::from_secs(t - HOUR * 3600), t).map(|s| (t, s.event))).collect()
    }

    #[test]
    fn an_instance_begins_what_is_due_and_a_late_player_finds_what_nobody_had() {
        let (zero, area) = (Instant::now(), &AREAS[0]);
        let s = (HOUR + 1..).find_map(|h| slots(area, h).into_iter().next()).unwrap();
        let calls = || EventCalls::new(&[7, area.bundle], None);
        let there = ask(&mut calls(), zero, s.at - 100, s.at + 600);
        assert_eq!(there, [(s.at, s.event.clone())], "once, when it is due");
        assert_eq!(ask(&mut calls(), zero, s.at + 100, s.at + 600), [], "it was held already");
        // The next one of the area, with nobody there when it was due.
        let next = (s.at / 3600..).flat_map(|h| slots(area, h)).find(|n| n.at > s.at).unwrap();
        assert_eq!(ask(&mut calls(), zero, next.at + STAYS, next.at + 900), [], "too late");
        assert_eq!(ask(&mut calls(), zero, next.at + 60, next.at + 900), [(next.at + 90, next.event)], "as soon as the area stands");
        assert_eq!(ask(&mut EventCalls::new(&[7], None), zero, s.at - 100, s.at + 600), [], "an area without events");
    }

    #[test]
    fn in_the_lab_they_come_in_turn_and_of_one_kind_if_wanted() {
        let zero = Instant::now();
        let area = AREAS.iter().find(|a| a.name == "The Citadel").unwrap();
        let run = |only: &str| {
            let mut calls = EventCalls::new(&[area.bundle], Some(Lab { wait: Duration::from_secs(60), only: only.into() }));
            let mut out = Vec::new();
            for t in 0..1000u64 {
                if let Some(s) = calls.due(zero + Duration::from_secs(t), HOUR * 3600 + t) {
                    out.push((t, s.event));
                    calls.over(zero + Duration::from_secs(t + 100));
                }
            }
            out
        };
        let named = |n: &[(u64, &str)]| n.iter().map(|(t, e)| (*t, e.to_string())).collect::<Vec<_>>();
        assert_eq!(run("")[..3], named(&[(60, "pf_event_patrol[0]"), (280, "pf_event_vex_block[0]"), (500, "pf_event_patrol[1]")]));
        assert_eq!(run("vex")[..2], named(&[(60, "pf_event_vex_block[0]"), (280, "pf_event_vex_block[1]")]));
        assert_eq!(run("walker"), [], "it has none");
        // Nothing says that a fight of two factions or a band of Pikes is over: the next one waits until it is, also if somebody plays
        // another objective.
        let mut calls = EventCalls::new(&[0x6B77_9E60], Some(Lab { wait: Duration::from_secs(60), only: String::new() }));
        let begins: Vec<_> = (0..1000u64).filter(|t| calls.due(zero + Duration::from_secs(*t), HOUR * 3600 + t).is_some()).collect();
        assert_eq!(begins, [60, 60 + 310 + 60 + 60, 60 + 2 * 430]);
    }
}
