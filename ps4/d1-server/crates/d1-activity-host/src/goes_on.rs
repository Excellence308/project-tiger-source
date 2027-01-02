// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later

//! The mission goes on: what a running mission needs to be built again by another activity host (docs/the-mission-goes-on.md).
//!
//! A mission's scripts are deterministic: the same lines in give the same rows out (tools/script-host/PROTOCOL.md). So the
//! record of a run is the lines its host sent them, ticks as ranges, and beside them the little the host alone knows
//! ([`World`]). One file per run in the folder `D1_AH_GOES_ON` names (unset: nothing is written or read), only ever appended to,
//! one JSON value a line. Whoever holds the file can go on with the run ([`claim`]).

use std::collections::{BTreeMap, HashSet};
use std::io::Write;
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::Duration;

use serde::{Deserialize, Serialize};
use serde_json::Value;

use crate::scoreboard_rows::MissionScore;
use crate::script_bridge::HostMsg;

const VERSION: u32 = 1;
/// How long a run without a host is kept: the players have to be back by then.
const KEPT: Duration = Duration::from_secs(30 * 60);
/// Everybody is gone from a run this long before its host ended: they left, and were not cut off.
const LEFT: u64 = 20;
/// The longest run gone on with, in ticks (six hours), and the most players of one.
const LONGEST: u64 = 6 * 3600 * 10;
const MOST: usize = 12;
/// Ticks waiting at most for the next write.
const TICKS: u64 = 10;
/// Touched while a host runs, so that the next one knows when it ended.
const ALIVE: &str = "alive";

/// The first line: how the scripts were started.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Head {
    pub v: u32,
    pub activity: u16,
    pub seed: u32,
    pub week: Option<u32>,
    pub phase_index: Option<u32>,
}

impl Head {
    pub fn new(activity: u16, seed: u32, week: Option<u32>, phase_index: Option<u32>) -> Self {
        Self { v: VERSION, activity, seed, week, phase_index }
    }
}

/// A player, in the order of their slots.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct Seat {
    /// The 40 bytes of the join, in hex.
    pub identity: String,
    /// The slice set the player is in and the spawn point to come back to there.
    pub at: Option<(u32, u32)>,
    /// The scripts' tick at which the player's connection ended: one that ended just before the record does was cut off too.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub gone: Option<u64>,
}

/// What the host knows beside the scripts. Written as the changes to what was written before.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct World {
    /// The running phase, by which a replay is checked.
    pub phase: Option<u32>,
    pub lifetime: i8,
    /// The slice set whose list is served.
    pub list: Option<u32>,
    pub start_relisted: bool,
    pub seats: Vec<Seat>,
    /// Per squad (`group:index`) its wave and who fell, per cell.
    pub lost: BTreeMap<String, (u64, Vec<i64>)>,
    /// The named members who fell, with the incarnation that did.
    pub dead: BTreeMap<String, u32>,
    pub score: BTreeMap<String, MissionScore>,
    pub wiped: bool,
    pub special_weapon: bool,
}

#[derive(Serialize, Deserialize)]
#[serde(untagged)]
enum Line {
    Ticks { ticks: (u64, u64) },
    World { world: Value },
    /// Unix time: the last player's connection ended.
    Left { left: u64 },
    Msg(HostMsg),
}

/// The change from `old` to `new` as [`merge`] applies it; `None` without one.
fn change(old: &Value, new: &Value) -> Option<Value> {
    match (old, new) {
        (a, b) if a == b => None,
        (Value::Object(a), Value::Object(b)) => {
            let set = b.iter().filter_map(|(k, v)| Some((k.clone(), change(a.get(k).unwrap_or(&Value::Null), v)?)));
            let gone = a.keys().filter(|k| !b.contains_key(*k)).map(|k| (k.clone(), Value::Null));
            Some(Value::Object(set.chain(gone).collect()))
        }
        _ => Some(new.clone()),
    }
}

fn merge(into: &mut Value, change: Value) {
    match (into, change) {
        (Value::Object(a), Value::Object(b)) => {
            for (k, v) in b {
                match v {
                    Value::Null => drop(a.remove(&k)),
                    v => merge(a.entry(k).or_insert(Value::Null), v),
                }
            }
        }
        (a, b) => *a = b,
    }
}

fn unix() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs())
}

/// The records this process writes: nobody else goes on with them.
static OPEN: Mutex<Option<HashSet<PathBuf>>> = Mutex::new(None);

fn open_set<T>(f: impl FnOnce(&mut HashSet<PathBuf>) -> T) -> T {
    f(OPEN.lock().unwrap_or_else(|e| e.into_inner()).get_or_insert_with(HashSet::new))
}

/// The record of a run that is going.
pub struct Journal {
    path: PathBuf,
    file: std::fs::File,
    buffer: Vec<u8>,
    ticks: Option<(u64, u64)>,
    world: Value,
    failed: bool,
}

impl Journal {
    pub fn create(dir: &Path, head: &Head) -> std::io::Result<Self> {
        use std::sync::atomic::{AtomicU32, Ordering};
        static N: AtomicU32 = AtomicU32::new(0);
        std::fs::create_dir_all(dir)?;
        let name = format!("{}-{}-{}.jsonl", unix(), std::process::id(), N.fetch_add(1, Ordering::Relaxed));
        let mut j = Self::open(dir.join(name), Value::Null)?;
        j.put(head);
        Ok(j)
    }

    fn open(path: PathBuf, world: Value) -> std::io::Result<Self> {
        let mut options = std::fs::OpenOptions::new();
        options.create(true).append(true);
        #[cfg(unix)]
        std::os::unix::fs::OpenOptionsExt::mode(&mut options, 0o640); // the relay, another user of the same group, hands it to its players
        let file = options.open(&path)?;
        open_set(|s| s.insert(path.clone()));
        Ok(Self { path, file, buffer: Vec::new(), ticks: None, world, failed: false })
    }

    fn put(&mut self, line: &impl Serialize) {
        if serde_json::to_writer(&mut self.buffer, line).is_ok() {
            self.buffer.push(b'\n');
        }
    }

    fn put_ticks(&mut self) {
        if let Some(ticks) = self.ticks.take() {
            self.put(&Line::Ticks { ticks });
        }
    }

    /// The scripts were sent `msg`.
    pub fn sent(&mut self, msg: &HostMsg) {
        if let HostMsg::Tick { now } = *msg {
            match self.ticks.as_mut().filter(|t| t.1 + 1 == now) {
                Some(t) => t.1 = now,
                None => {
                    self.put_ticks();
                    self.ticks = Some((now, now));
                }
            }
        } else {
            self.put_ticks();
            self.put(msg);
        }
    }

    /// Whether a write is due: something happened, or a second has passed.
    pub fn due(&self) -> bool {
        !self.failed && (!self.buffer.is_empty() || self.ticks.is_some_and(|(a, b)| b - a + 1 >= TICKS))
    }

    /// Write what came since the last time, with what changed in the host's own part.
    pub fn write(&mut self, world: &World) {
        self.put_ticks();
        let now = serde_json::to_value(world).unwrap_or(Value::Null);
        if let Some(world) = change(&self.world, &now) {
            self.put(&Line::World { world });
            self.world = now;
        }
        self.flush();
    }

    fn flush(&mut self) {
        if let Err(e) = self.file.write_all(&self.buffer) {
            // A record with a hole in it must not be gone on with.
            tracing::warn!("the mission goes on: {} can't be written ({e}); this run has no record", self.path.display());
            self.failed = true;
            let _ = std::fs::remove_file(&self.path);
        }
        self.buffer.clear();
    }

    /// The run is over: there is nothing to go on with.
    pub fn over(self) {
        let _ = std::fs::remove_file(&self.path);
    }
}

impl Drop for Journal {
    /// The last player is gone: for good, or because the whole set is being stopped; the next host can tell by the time.
    fn drop(&mut self) {
        if !self.failed && self.path.exists() {
            self.put_ticks();
            self.put(&Line::Left { left: unix() });
            self.flush();
        }
        open_set(|s| s.remove(&self.path));
    }
}

/// What the scripts are told again, in order.
#[derive(Clone, Debug, PartialEq)]
pub enum Step {
    Ticks(u64, u64),
    Msg(HostMsg),
}

/// A run to go on with.
pub struct Record {
    path: PathBuf,
    pub head: Head,
    pub steps: Vec<Step>,
    pub world: World,
    written: Value,
    left: Option<u64>,
}

impl Record {
    /// Reads a record; what a cut-off write left at its end is taken off the file.
    fn read(path: &Path) -> Result<Self, String> {
        let text = std::fs::read(path).map_err(|e| e.to_string())?;
        let whole = text.iter().rposition(|b| *b == b'\n').map_or(0, |n| n + 1);
        let mut lines = std::str::from_utf8(&text[..whole]).map_err(|e| e.to_string())?.lines();
        let head: Head = serde_json::from_str(lines.next().ok_or("empty")?).map_err(|e| e.to_string())?;
        if head.v != VERSION {
            return Err(format!("version {}", head.v));
        }
        let (mut steps, mut written, mut left) = (Vec::new(), Value::Null, None);
        for line in lines {
            left = None; // somebody went on with it after that
            match serde_json::from_str(line).map_err(|e| format!("{e}: {line:.100}"))? {
                Line::Ticks { ticks: (a, b) } => steps.push(Step::Ticks(a, b)),
                Line::World { world } => {
                    if written.is_null() {
                        written = Value::Object(Default::default());
                    }
                    merge(&mut written, world);
                }
                Line::Left { left: at } => left = Some(at),
                Line::Msg(m) => steps.push(Step::Msg(m)),
            }
        }
        let world: World = serde_json::from_value(written.clone()).map_err(|e| e.to_string())?;
        // On a player's PC the file came from another one.
        let (mut at, mut ticks) = (0, 0);
        for step in &steps {
            if let Step::Ticks(a, b) = *step {
                ticks += b.saturating_sub(a);
                if a <= at && at > 0 || b < a || b > u32::MAX.into() || ticks > LONGEST {
                    return Err(format!("ticks {a} to {b} after {at}"));
                }
                at = b;
            }
        }
        if world.seats.len() > MOST {
            return Err(format!("{} players", world.seats.len()));
        }
        if whole < text.len() {
            let file = std::fs::OpenOptions::new().write(true).open(path).map_err(|e| e.to_string())?;
            file.set_len(whole as u64).map_err(|e| e.to_string())?;
        }
        Ok(Self { path: path.to_owned(), head, steps, world, written, left })
    }

    pub fn last_tick(&self) -> Option<u64> {
        self.steps.iter().rev().find_map(|s| if let Step::Ticks(_, b) = s { Some(*b) } else { None })
    }

    /// The same record, written on.
    pub fn go_on(&self) -> std::io::Result<Journal> {
        Journal::open(self.path.clone(), self.written.clone())
    }

    /// It can't be gone on with.
    pub fn give_up(&self) {
        let _ = std::fs::remove_file(&self.path);
    }
}

fn records(dir: &Path) -> Vec<PathBuf> {
    let files = std::fs::read_dir(dir).into_iter().flatten().flatten().map(|f| f.path());
    files.filter(|p| p.extension().is_some_and(|e| e == "jsonl") && !open_set(|s| s.contains(p))).collect()
}

/// When this host started (`start`): who leaves a run later than that left it, and begins anew.
static STARTED: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(u64::MAX);

/// The newest run without a host that the player with this identity was in; only of `activity`, if that is given.
pub fn claim(dir: &Path, activity: Option<u16>, identity: &[u8]) -> Option<Record> {
    let key = crate::row_encoders::player_key_of_identity(identity)?;
    let mine = |r: &Record| r.world.seats.iter().filter(|s| s.gone.is_none_or(|at| at + 10 * LEFT >= r.last_tick().unwrap_or(0))).any(|s| unhex(&s.identity).and_then(|i| crate::row_encoders::player_key_of_identity(&i)) == Some(key));
    let started = STARTED.load(std::sync::atomic::Ordering::Relaxed);
    let mut paths = records(dir);
    paths.sort();
    paths.iter().rev().find_map(|path| match Record::read(path) {
        Ok(r) => (activity.is_none_or(|a| a == r.head.activity) && r.last_tick().is_some() && r.left.is_none_or(|at| at <= started) && mine(&r)).then_some(r),
        Err(e) => {
            tracing::warn!("the mission goes on: {} can't be read: {e}", path.display());
            let _ = std::fs::remove_file(path);
            None
        }
    })
}

/// Takes away what nobody goes on with: runs everybody had left since `since` and well before their host ended at `ended`, and old ones.
fn sweep(dir: &Path, since: u64, ended: u64) {
    for path in records(dir) {
        let age = path.metadata().and_then(|m| m.modified()).ok().and_then(|t| t.elapsed().ok()).unwrap_or_default();
        let left = Record::read(&path).ok().and_then(|r| r.left);
        if age > KEPT || left.is_some_and(|at| at > since && at + LEFT < ended) {
            let _ = std::fs::remove_file(path);
        }
    }
}

/// `D1_AH_GOES_ON`: where the records are; unset or empty: off.
pub fn folder() -> Option<PathBuf> {
    std::env::var_os("D1_AH_GOES_ON").filter(|d| !d.is_empty()).map(PathBuf::from)
}

/// At the host's start, and from then on: the folder is kept in order.
pub fn start() {
    let Some(dir) = folder() else { return };
    let alive = dir.join(ALIVE);
    let ended = alive.metadata().and_then(|m| m.modified()).ok().and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok());
    if let Err(e) = std::fs::create_dir_all(&dir) {
        return tracing::warn!("the mission goes on: no folder {} ({e})", dir.display());
    }
    let started = unix();
    STARTED.store(started, std::sync::atomic::Ordering::Relaxed);
    sweep(&dir, 0, ended.map_or(0, |d| d.as_secs()));
    tracing::info!("⭐ the mission goes on: {} run(s) to go on with", records(&dir).len());
    std::thread::spawn(move || {
        loop {
            let _ = std::fs::write(&alive, b"");
            sweep(&dir, started, unix());
            std::thread::sleep(Duration::from_secs(5));
        }
    });
}

pub fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

pub fn unhex(text: &str) -> Option<Vec<u8>> {
    (text.len() % 2 == 0 && text.is_ascii()).then(|| (0..text.len()).step_by(2).map(|i| u8::from_str_radix(&text[i..i + 2], 16).ok()).collect())?
}

#[cfg(test)]
mod tests {
    use super::*;

    fn dir(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("goes-on-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        d
    }

    fn seat(n: u8) -> Seat {
        Seat { identity: hex(&[n; 40]), at: Some((25, 1)), gone: None }
    }

    #[test]
    fn a_record_says_what_was_sent_and_what_changed() {
        let d = dir("says");
        let head = Head::new(165, 7, None, None);
        let mut j = Journal::create(&d, &head).unwrap();
        j.sent(&HostMsg::Start);
        (1..=12).for_each(|now| j.sent(&HostMsg::Tick { now }));
        assert!(j.due());
        let mut w = World { seats: vec![seat(1)], lost: BTreeMap::from([("1:2".into(), (0, vec![1, 0]))]), ..Default::default() };
        j.write(&w);
        assert!(!j.due());
        j.sent(&HostMsg::Tick { now: 13 });
        j.sent(&HostMsg::HardWipe);
        j.sent(&HostMsg::Tick { now: 20 });
        (w.lost, w.phase) = (BTreeMap::new(), Some(3));
        j.write(&w);
        assert!(claim(&d, None, &[1; 40]).is_none(), "its host still runs");
        let path = j.path.clone();
        drop(j);
        std::fs::OpenOptions::new().append(true).open(&path).unwrap().write_all(b"{\"ticks\":[21,").unwrap();
        assert!(claim(&d, Some(164), &[1; 40]).is_none() && claim(&d, None, &[2; 40]).is_none());
        let r = claim(&d, Some(165), &[1; 40]).unwrap();
        let steps = vec![Step::Msg(HostMsg::Start), Step::Ticks(1, 12), Step::Ticks(13, 13), Step::Msg(HostMsg::HardWipe), Step::Ticks(20, 20)];
        assert_eq!((&r.head, &r.steps, &r.world), (&head, &steps, &w));
        assert!(r.left.is_some());

        // The next host writes on behind the last whole line, and a run that is over leaves nothing.
        let mut j = r.go_on().unwrap();
        j.sent(&HostMsg::Tick { now: 21 });
        j.write(&w);
        assert_eq!(Record::read(&path).unwrap().last_tick(), Some(21));
        assert!(Record::read(&path).unwrap().left.is_none());
        j.over();
        assert!(!path.exists());
        std::fs::remove_dir_all(d).unwrap();
    }

    #[test]
    fn whose_connection_ended_first_was_cut_off_too() {
        let d = dir("first");
        let mut j = Journal::create(&d, &Head::new(165, 7, None, None)).unwrap();
        j.sent(&HostMsg::Tick { now: 1 });
        let gone = |n, at| Seat { gone: Some(at), ..seat(n) };
        (2..=1000).for_each(|now| j.sent(&HostMsg::Tick { now }));
        j.write(&World { seats: vec![seat(1), gone(2, 980), gone(3, 700)], ..Default::default() });
        drop(j);
        assert!(claim(&d, None, &[2; 40]).is_some(), "a moment before the others");
        assert!(claim(&d, None, &[3; 40]).is_none(), "left the mission long before");
        std::fs::remove_dir_all(d).unwrap();
    }

    #[test]
    fn who_left_in_peace_does_not_come_back_to_the_mission() {
        let d = dir("left");
        let head = Head::new(165, 7, None, None);
        let mut j = Journal::create(&d, &head).unwrap();
        j.sent(&HostMsg::Tick { now: 1 });
        j.write(&World { seats: vec![seat(1)], ..Default::default() });
        drop(j);
        sweep(&d, 0, unix());
        assert!(claim(&d, None, &[1; 40]).is_some(), "the host ended with its players' connections");
        sweep(&d, unix() + 1, unix() + LEFT + 2);
        assert!(claim(&d, None, &[1; 40]).is_some(), "from the host before this one");
        sweep(&d, 0, unix() + LEFT + 2);
        assert!(claim(&d, None, &[1; 40]).is_none(), "the host went on for longer without them");
        std::fs::remove_dir_all(d).unwrap();
    }
}
