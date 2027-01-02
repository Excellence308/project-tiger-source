// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! What the player is doing, for Discord: the wording, the pictures, and the one writer of
//! `D1_DISCORD_STATUS_FILE` (a small JSON file the emulator and d1native read). The responder and the
//! activity host use it when the servers run on the player's PC; on hosted servers the relay sends a
//! [`Status`] down and the relay client on the player's PC writes it.
//!
//! The file is written on change only, at most once a second, via `<path>.<pid>.tmp` renamed over
//! `<path>`; a change held back by that limit is written by a short background timer. `start` is when
//! the activity (`details`) began: a fireteam that changes size does not restart it. A failed write is
//! logged once and never touches serving.
//!
//! The small picture, the first that applies: fireteam (2 or more players); native (put on by d1native
//! itself); host (servers on this PC); solo.

pub mod names;
pub mod reset;

use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

use serde::{Deserialize, Serialize};

/// Where the pictures are (`branding/status` of the repository).
pub const IMAGES: &str = "https://cdn.jsdelivr.net/gh/p3n1cillin/project-tiger-source@main/branding/status/";

/// One status, as the file and the relay frame carry it.
#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub struct Status {
    pub details: String,
    pub state: String,
    pub large_image: String,
    pub large_text: String,
    pub small_image: String,
    pub small_text: String,
    /// Optional assignment for the local Crucible companion. Never displayed.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub pvp_fill: Option<PvpFill>,
}

#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
pub struct PvpFill {
    pub mode: String,
    pub count: u8,
    pub leader: bool,
    pub round_id: u64,
    /// The side of each bot, by its number: 0 is this player's, 1 the other. Empty without sides.
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub sides: Vec<u8>,
    /// In a mode of rounds: the round, and whether it is being played (else it is over). 0: none yet.
    #[serde(default, skip_serializing_if = "is_zero")]
    pub round: u32,
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub playing: bool,
    /// What there is to play for, by its place: whose it is, as in [`Self::sides`]; -1: nobody's; -2: not in play now.
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub goals: Vec<i8>,
}

fn is_zero(n: &u32) -> bool {
    *n == 0
}

/// The small picture of a player with no fireteam.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Badge {
    Host,
    Solo,
}

fn status(details: &str, state: String, picture: &str, meaning: &str) -> Status {
    Status {
        details: details.into(),
        state,
        large_image: format!("{IMAGES}{picture}.jpg"),
        large_text: meaning.into(),
        ..Status::default()
    }
}

impl Status {
    fn small(&mut self, picture: &str, text: String) {
        self.small_image = format!("{IMAGES}badge_{picture}.png");
        self.small_text = text;
    }

    /// Put `badge` on, unless a fireteam's is there already.
    pub fn badged(mut self, badge: Badge) -> Status {
        if self.small_image.is_empty() {
            let (picture, text) = match badge {
                Badge::Host => ("host", "Own servers"),
                Badge::Solo => ("solo", "Solo"),
            };
            self.small(picture, text.into());
        }
        self
    }
}

pub fn orbit() -> Status {
    status("Orbit", "In orbit".into(), "orbit", "In orbit")
}

/// One row of the activity table, with its world's destination.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Activity {
    pub name: String,
    pub kind: String,
    pub world: String,
    pub destination: String,
}

/// `activities.tsv` (index, hash, name, type, world) joined with `worlds.tsv` (world, ..., destination
/// in the ninth column). Header and `#` lines are skipped.
pub fn parse_tables(activities_tsv: &str, worlds_tsv: &str) -> HashMap<u16, Activity> {
    fn rows(t: &str) -> impl Iterator<Item = Vec<&str>> {
        t.lines().filter(|l| !l.starts_with('#')).map(|l| l.split('\t').collect())
    }
    let destinations: HashMap<&str, &str> = rows(worlds_tsv).filter(|f| f.len() > 8).map(|f| (f[0], f[8])).collect();
    rows(activities_tsv)
        .filter(|f| f.len() >= 4)
        .filter_map(|f| {
            let a = Activity {
                name: f[2].into(),
                kind: f[3].into(),
                world: f.get(4).copied().unwrap_or_default().into(),
                destination: f.get(4).and_then(|w| destinations.get(w)).copied().unwrap_or_default().into(),
            };
            Some((f[0].parse().ok()?, a))
        })
        .collect()
}

/// The game's own activity and world tables (build 56578), built in: a host started without
/// `D1_AH_WORLDS` (Mission 1, the Tower) still names what it serves, and serves the same worlds.
pub fn tables() -> HashMap<u16, Activity> {
    parse_tables(
        include_str!("../../../../fixtures/56578/worlds/activities.tsv"),
        include_str!("../../../../fixtures/56578/worlds/worlds.tsv"),
    )
}

/// The place a destination of our world table is, and its picture when there is one.
fn place(destination: &str) -> Option<(&'static str, Option<&'static str>)> {
    Some(match destination {
        "cosmo" => ("Cosmodrome", Some("cosmodrome")),
        "cosmo_plaguelands" => ("Plaguelands", Some("plaguelands")),
        "venus" => ("Venus", Some("venus")),
        "mars" => ("Mars", Some("mars")),
        "moon" | "moon_hive_raid1" => ("Moon", Some("moon")),
        "hiveship" => ("Dreadnought", Some("dreadnought")),
        "mercury" => ("Mercury", None),
        "reef" => ("The Reef", None),
        _ => return None,
    })
}

/// How a kind (the table's type column) is shown.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Kind {
    pub word: &'static str,
    /// The picture, and whether the place's picture replaces it.
    pub picture: &'static str,
    pub place_picture: bool,
}

/// None: a type with no rule (a test walks the whole table for that).
pub fn kind_of(kind: &str) -> Option<Kind> {
    let k = kind.strip_prefix("ACTIVITY_TYPE_").unwrap_or(kind).to_ascii_uppercase();
    let has = |w: &str| k.contains(w);
    let own = |word, picture| Some(Kind { word, picture, place_picture: false });
    let placed = |word, picture| Some(Kind { word, picture, place_picture: true });
    // the Crucible's modes come first: "Iron Banner Rift" and the like are no strikes
    if has("PVP") || ["IRON BANNER", "INFERNO", "FREELANCE", "CLASSIC", "CRIMSON"].iter().any(|w| k.starts_with(w)) {
        own("Crucible", "crucible")
    } else if has("NIGHTFALL") {
        own("Nightfall", "strike")
    } else if has("STRIKE") {
        own("Strike", "strike")
    } else if has("RAID") {
        own("Raid", "raid")
    } else if has("ARENA") {
        own("Prison of Elders", "arena")
    } else if k == "SOCIAL" {
        own("Social space", "social")
    } else if k == "EXPLORE" {
        placed("Patrol", "patrol")
    } else if has("STORY") {
        placed("Story mission", "mission")
    } else if has("QUEST") {
        placed("Quest", "mission")
    } else if k == "CREDITS" {
        own("Cinematic", "mission")
    } else if k == "-" {
        own("Activity", "mission")
    } else {
        None
    }
}

fn meaning(picture: &str) -> &'static str {
    match picture {
        "cosmodrome" => "Cosmodrome",
        "plaguelands" => "Plaguelands",
        "venus" => "Venus",
        "mars" => "Mars",
        "moon" => "Moon",
        "dreadnought" => "Dreadnought",
        "strike" => "Strike",
        "raid" => "Raid",
        "crucible" => "Crucible",
        "arena" => "Prison of Elders",
        "tower" => "The Tower",
        "social" => "Social space",
        "patrol" => "Patrol",
        _ => "Mission",
    }
}

/// The status of a player in `a` (None: an activity the tables do not know) with `fireteam` players,
/// this one included. No small picture when alone: the writer's side knows which ([`Status::badged`]).
pub fn activity(a: Option<&Activity>, fireteam: usize) -> Status {
    let known = a.and_then(|a| Some((a, kind_of(&a.kind)?)));
    let mut s = match known {
        None => status("In an activity", "Activity".into(), "mission", "Mission"),
        Some((a, k)) => {
            let at = place(&a.destination);
            let tower = k.word == "Social space" && a.world.starts_with("city_tower");
            let name = if tower { "The Tower" } else if a.name.len() < 2 || a.name == "-" { k.word } else { &a.name };
            let state = match at {
                // a Crucible's second part is its mode
                _ if k.word == "Crucible" => format!("Crucible \u{b7} {name}"),
                Some((place, _)) if !tower => format!("{} \u{b7} {place}", k.word),
                _ => k.word.into(),
            };
            let picture = match at.and_then(|p| p.1) {
                _ if tower => "tower",
                Some(p) if k.place_picture => p,
                _ => k.picture,
            };
            status(name, state, picture, meaning(picture))
        }
    };
    if fireteam >= 2 {
        s.state = format!("{} \u{b7} Fireteam of {fireteam}", s.state);
        s.small("fireteam", format!("Fireteam of {fireteam}"));
    }
    s
}

/// The file's contents for `s`, begun at `start` (unix seconds), updated at `updated_ms`.
pub fn render(s: &Status, start: u64, updated_ms: u64) -> String {
    let mut v = serde_json::json!(s);
    v["start"] = start.into();
    v["updated"] = updated_ms.into();
    v.to_string()
}

/// Write `text` to `<path>.<pid>.tmp` (each process its own temp file: the responder and the host
/// share the path), then rename it over `path`. A failed rename removes our temp file. A reader
/// holding the file open (a sharing violation, or access denied on Windows) is an error like any
/// other: the writer keeps the change and tries again.
pub fn write_atomic(path: &Path, text: &str) -> std::io::Result<()> {
    let mut tmp = path.as_os_str().to_owned();
    tmp.push(format!(".{}.tmp", std::process::id()));
    let tmp = PathBuf::from(tmp);
    std::fs::write(&tmp, text.as_bytes())?;
    std::fs::rename(&tmp, path).inspect_err(|_| {
        let _ = std::fs::remove_file(&tmp);
    })
}

/// The most often the file is rewritten.
pub const MIN_INTERVAL: Duration = Duration::from_secs(1);
/// Tries per change (one a second from the timer) before giving up until the next change.
pub const MAX_ATTEMPTS: u32 = 5;

fn unix_now() -> (u64, u64) {
    let d = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default();
    (d.as_secs(), d.as_millis() as u64)
}

/// The throttled, change-only writer.
pub struct Writer {
    path: PathBuf,
    current: Option<Status>,
    start: u64,
    last_write: Option<Instant>,
    pending: bool,
    warned: bool,
    /// A background timer is waiting to write a held change.
    timer: bool,
    /// Failed tries of the change being written.
    attempts: u32,
}

impl Writer {
    pub fn new(path: PathBuf) -> Self {
        Self { path, current: None, start: 0, last_write: None, pending: false, warned: false, timer: false, attempts: 0 }
    }

    /// The writer of `D1_DISCORD_STATUS_FILE`; None when it is unset or empty.
    pub fn from_env() -> Option<Arc<Mutex<Writer>>> {
        let path = std::env::var_os("D1_DISCORD_STATUS_FILE").filter(|p| !p.to_string_lossy().trim().is_empty())?;
        Some(Arc::new(Mutex::new(Writer::new(path.into()))))
    }

    /// Show `s`. Nothing happens when it is what is already shown. A change inside [`MIN_INTERVAL`]
    /// of the last write is held; the return value is how long until it may be written, when the
    /// caller must arrange a `flush` then (`set_shared` does).
    pub fn set(&mut self, s: Status, now: Instant) -> Option<Duration> {
        if self.current.as_ref() != Some(&s) {
            if self.current.as_ref().map(|c| &c.details) != Some(&s.details) {
                self.start = unix_now().0;
            }
            self.current = Some(s);
            self.pending = true;
            self.attempts = 0;
        }
        self.flush(now)
    }

    /// Write a held change when the interval allows; else say how long to wait.
    pub fn flush(&mut self, now: Instant) -> Option<Duration> {
        if !self.pending {
            return None;
        }
        if let Some(t) = self.last_write {
            let since = now.duration_since(t);
            if since < MIN_INTERVAL {
                return Some(MIN_INTERVAL - since);
            }
        }
        let Some(s) = &self.current else { return None };
        self.last_write = Some(now);
        let text = render(s, self.start, unix_now().1);
        match write_atomic(&self.path, &text) {
            Ok(()) => {
                self.pending = false;
                self.attempts = 0;
                None
            }
            Err(e) => {
                if !self.warned {
                    self.warned = true;
                    tracing::warn!("D1_DISCORD_STATUS_FILE {}: {e} (retried; nothing else is affected)", self.path.display());
                }
                // Keep the change: the next set or flush, or the timer, tries again.
                self.attempts += 1;
                if self.attempts >= MAX_ATTEMPTS {
                    self.pending = false;
                    self.attempts = 0;
                    None
                } else {
                    Some(MIN_INTERVAL)
                }
            }
        }
    }
}

/// Set `s` on a shared writer; a held change is written by a short-lived background thread once the
/// second is up, so the latest state always reaches the file within about [`MIN_INTERVAL`].
pub fn set_shared(w: &Arc<Mutex<Writer>>, s: Status) {
    let Ok(mut g) = w.lock() else { return };
    let wait = g.set(s, Instant::now());
    if let (Some(d), false) = (wait, g.timer) {
        g.timer = true;
        drop(g);
        let w = w.clone();
        std::thread::spawn(move || {
            let mut d = d;
            loop {
                std::thread::sleep(d + Duration::from_millis(5));
                let Ok(mut g) = w.lock() else { return };
                match g.flush(Instant::now()) {
                    Some(again) => d = again,
                    None => {
                        g.timer = false;
                        return;
                    }
                }
            }
        });
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const ACTIVITIES: &str = include_str!("../../../../fixtures/56578/worlds/activities.tsv");
    const WORLDS: &str = include_str!("../../../../fixtures/56578/worlds/worlds.tsv");

    fn tmpdir(tag: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("d1-status-{tag}-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    fn named(details: &str) -> Status {
        Status { details: details.into(), ..Status::default() }
    }

    fn read(path: &Path) -> serde_json::Value {
        serde_json::from_str(&std::fs::read_to_string(path).unwrap()).unwrap()
    }

    #[test]
    fn every_activity_of_the_table_gets_a_status() {
        let table = tables();
        let rows = ACTIVITIES.lines().filter(|l| l.split('\t').next().is_some_and(|f| f.parse::<u16>().is_ok())).count();
        assert_eq!(table.len(), rows);
        for (i, a) in &table {
            assert!(kind_of(&a.kind).is_some(), "activity {i} {:?}: kind {:?} has no rule", a.name, a.kind);
            for fireteam in [1, 6] {
                let s = activity(Some(a), fireteam);
                // Discord wants 2 to 128 bytes; the emulator cuts at 127
                for t in [&s.details, &s.state, &s.large_text, &s.large_image] {
                    assert!((2..=127).contains(&t.len()), "activity {i}: {t:?}");
                }
                assert!(s.large_image.starts_with(IMAGES) && s.badged(Badge::Solo).small_image.len() <= 127);
            }
        }
        assert!(kind_of("SOMETHING_NEW").is_none());
    }

    #[test]
    fn every_picture_named_is_in_the_repository() {
        let dir = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../../branding/status");
        let table = parse_tables(ACTIVITIES, WORLDS);
        let mut urls: Vec<String> = table.values().map(|a| activity(Some(a), 1).large_image).collect();
        urls.extend([orbit().large_image, activity(None, 2).small_image]);
        urls.extend([Badge::Host, Badge::Solo].map(|b| orbit().badged(b).small_image));
        for u in urls {
            assert!(dir.join(u.strip_prefix(IMAGES).unwrap()).is_file(), "{u}");
        }
    }

    #[test]
    fn the_wording() {
        let a = |name: &str, kind: &str, world: &str, destination: &str| {
            Activity { name: name.into(), kind: kind.into(), world: world.into(), destination: destination.into() }
        };
        let show = |x: &Activity, n: usize| {
            let s = activity(Some(x), n);
            (s.details, s.state, s.large_image.trim_start_matches(IMAGES).to_string())
        };
        let t = |d: &str, s: &str, p: &str| (d.to_string(), s.to_string(), p.to_string());
        assert_eq!(show(&a("Dust Palace", "Strike", "x", "mars"), 3), t("Dust Palace", "Strike \u{b7} Mars \u{b7} Fireteam of 3", "strike.jpg"));
        assert_eq!(show(&a("The Dark Beyond", "ACTIVITY_TYPE_STORY", "x", "moon"), 1), t("The Dark Beyond", "Story mission \u{b7} Moon", "moon.jpg"));
        assert_eq!(show(&a("Patrol Venus", "ACTIVITY_TYPE_EXPLORE", "x", "venus"), 1), t("Patrol Venus", "Patrol \u{b7} Venus", "venus.jpg"));
        assert_eq!(show(&a("King's Fall", "ACTIVITY_TYPE_RAID", "x", "hiveship"), 6).1, "Raid \u{b7} Dreadnought \u{b7} Fireteam of 6");
        assert_eq!(show(&a("Control", "ACTIVITY_TYPE_PVP_DOM", "-", ""), 1), t("Control", "Crucible \u{b7} Control", "crucible.jpg"));
        assert_eq!(show(&a("Tower", "ACTIVITY_TYPE_SOCIAL", "city_tower_fol", "city_tower"), 1), t("The Tower", "Social space", "tower.jpg"));
        assert_eq!(show(&a("A Spark", "QUEST", "x", ""), 1), t("A Spark", "Quest", "mission.jpg"));
        let solo = activity(Some(&a("Control", "PVP_2V2", "-", "")), 1);
        assert!(solo.small_image.is_empty() && solo.badged(Badge::Host).small_image.ends_with("badge_host.png"));
        // a fireteam's badge is never replaced
        assert!(activity(None, 2).badged(Badge::Host).small_image.ends_with("badge_fireteam.png"));
        assert_eq!(orbit().state, "In orbit");
        // the real tables: the Tower, and a place taken from the world's destination
        let table = parse_tables(ACTIVITIES, WORLDS);
        assert_eq!(activity(table.get(&0), 1).details, "The Tower");
        assert!(table.values().any(|x| x.destination == "cosmo"));
    }

    #[test]
    fn file_has_the_contract_keys_and_is_atomic() {
        let dir = tmpdir("atomic");
        let path = dir.join("status.json");
        let mut w = Writer::new(path.clone());
        w.set(orbit().badged(Badge::Host), Instant::now());
        let v = read(&path);
        for key in ["details", "state", "large_image", "large_text", "small_image", "small_text"] {
            assert!(!v[key].as_str().unwrap().is_empty(), "{key}");
        }
        assert!(v["start"].as_u64().unwrap() > 0 && v["updated"].as_u64().unwrap() > 0);
        assert_eq!(std::fs::read_dir(&dir).unwrap().count(), 1, "no temp file is left");
        std::fs::remove_dir_all(&dir).ok();
    }

    #[test]
    fn change_only_at_most_once_a_second_and_the_start_follows_the_activity() {
        let dir = tmpdir("throttle");
        let path = dir.join("s.json");
        let mut w = Writer::new(path.clone());
        let t0 = Instant::now();
        w.set(named("AA"), t0);
        std::fs::remove_file(&path).unwrap();
        w.set(named("AA"), t0 + Duration::from_secs(5)); // unchanged: no write
        assert!(!path.exists());
        w.start = 1;
        let mut same = named("AA");
        same.state = "Fireteam of 2".into();
        w.set(same, t0 + Duration::from_millis(5100));
        assert_eq!(read(&path)["start"], 1, "same activity: same start");
        std::fs::remove_file(&path).unwrap();
        w.set(named("CC"), t0 + Duration::from_millis(5200)); // within 1 s: held
        assert!(!path.exists());
        assert!(w.flush(t0 + Duration::from_millis(5500)).is_some());
        assert_eq!(w.flush(t0 + Duration::from_millis(6200)), None);
        assert!(read(&path)["start"].as_u64().unwrap() > 1);
        std::fs::remove_dir_all(&dir).ok();
    }

    #[test]
    fn a_failed_write_is_retried_and_gives_up_after_five_tries() {
        let dir = tmpdir("retry");
        let path = dir.join("sub").join("s.json"); // the folder does not exist yet
        let mut w = Writer::new(path.clone());
        let t0 = Instant::now();
        assert_eq!(w.set(named("AA"), t0), Some(MIN_INTERVAL));
        std::fs::create_dir_all(dir.join("sub")).unwrap();
        assert_eq!(w.flush(t0 + Duration::from_millis(1100)), None);
        assert!(path.exists(), "the retry wrote the kept change");
        let mut bad = Writer::new(dir.join("missing").join("s.json"));
        let mut t = t0;
        bad.set(named("AA"), t);
        let mut waits = 1;
        loop {
            t += Duration::from_millis(1100);
            if bad.flush(t).is_none() {
                break;
            }
            waits += 1;
            assert!(waits < 10);
        }
        assert_eq!(waits, 4, "five failed tries in all");
        assert!(!bad.pending && bad.warned);
        std::fs::remove_dir_all(&dir).ok();
    }

    #[test]
    fn a_held_change_reaches_the_file_within_about_a_second() {
        let dir = tmpdir("deferred");
        let path = dir.join("s.json");
        let w = Arc::new(Mutex::new(Writer::new(path.clone())));
        set_shared(&w, named("AA"));
        set_shared(&w, named("BB")); // inside the second: held, timer armed
        set_shared(&w, named("CC")); // still held: the latest wins
        assert_eq!(read(&path)["details"], "AA");
        let t = Instant::now();
        while read(&path)["details"] != "CC" {
            assert!(t.elapsed() < Duration::from_millis(2500), "CC never arrived");
            std::thread::sleep(Duration::from_millis(20));
        }
        std::fs::remove_dir_all(&dir).ok();
    }
}
