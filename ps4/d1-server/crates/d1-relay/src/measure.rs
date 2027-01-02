// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! How well each player was connected, one log line per activity: what a "laggy" can be held against.

use crate::direct::LinkWord;
use std::sync::Mutex;
use std::time::{Duration, Instant};

#[derive(Default)]
struct State {
    activity: String,
    since: Option<Instant>,
    /// Round trips to the player's PC in ms, through the queue everything else waits in.
    trips: Vec<u32>,
    /// The longest this session's loop was late, and the longest the activity host took to answer.
    late: Duration,
    host: Duration,
    links: std::collections::BTreeMap<u8, LinkWord>,
}

/// Half a minute of quick pings.
const WORD_OF: usize = 60;
/// A lost packet is sent again after 200 ms at the earliest, so the answer comes that much later than the others.
const LOST_MS: u32 = 190;

fn word(trips: &[u32]) -> (&'static str, &'static str) {
    let mut t = trips.to_vec();
    t.sort_unstable();
    let (Some(&half), Some(&most)) = (t.get(t.len() / 2), t.get(t.len() * 9 / 10)) else { return ("Good", "") };
    let lost = t.iter().filter(|&&ms| ms >= half + LOST_MS).count();
    let why = if lost * 50 >= t.len() && lost > 1 {
        "packets get lost on the way; on Wi-Fi a cable helps"
    } else if most >= half + 60 {
        "the delay goes up and down; something else may be using your internet"
    } else if half >= 300 {
        "it takes long to our servers and back"
    } else {
        return ("Good", "");
    };
    (if lost * 10 >= t.len() || half >= 600 { "Bad" } else { "Unsteady" }, why)
}

#[derive(Default)]
pub struct Measure(Mutex<State>, std::sync::OnceLock<String>);

impl State {
    /// None: nothing worth a line.
    fn line(&self) -> Option<String> {
        let (since, mut t) = (self.since?, self.trips.clone());
        t.sort_unstable();
        let at = |p: usize| t.get((t.len() * p / 100).min(t.len().saturating_sub(1)));
        let (half, most, max) = (at(50)?, at(90)?, t.last()?);
        let links: Vec<String> = self
            .links
            .values()
            .map(|LinkWord(n, trip, all, direct, first)| {
                let of = |x: &u32| u64::from(*x) * 100 / u64::from((*all).max(1));
                match trip {
                    Some(ms) => format!("{n}:direct {ms} ms, first {}%, lost {}%", of(first), 100u64.saturating_sub(of(direct))),
                    None => format!("{n}:server"),
                }
            })
            .collect();
        Some(format!(
            "activity={:?} seconds={} trip_ms={half}/{most}/{max} late_ms={} host_ms={} players=[{}]",
            self.activity,
            since.elapsed().as_secs(),
            self.late.as_millis(),
            self.host.as_millis(),
            links.join("; ")
        ))
    }
}

impl Measure {
    pub fn trip(&self, ms: u64) {
        self.0.lock().unwrap().trips.push(ms.min(60_000) as u32);
    }

    /// The client's word on its own connection for the player, from the last half minute: how it is, and why.
    pub fn word(&self) -> (&'static str, &'static str) {
        let s = self.0.lock().unwrap();
        word(&s.trips[s.trips.len().saturating_sub(WORD_OF)..])
    }

    pub fn late(&self, d: Duration) {
        let mut s = self.0.lock().unwrap();
        s.late = s.late.max(d);
    }

    pub fn host(&self, d: Duration) {
        let mut s = self.0.lock().unwrap();
        s.host = s.host.max(d);
    }

    /// The client's word on its direct connections (`LinkWord`s); anything else counts for nothing.
    pub fn links(&self, v: &serde_json::Value) {
        let Ok(words) = serde_json::from_value::<Vec<LinkWord>>(v.clone()) else { return };
        let mut s = self.0.lock().unwrap();
        for w in words.into_iter().filter(|w| (1..=crate::peer::MAX_PEERS).contains(&w.0)) {
            let e = s.links.entry(w.0).or_insert(LinkWord(w.0, None, 0, 0, 0));
            let sum = |a: u32, b: u32| a.saturating_add(b);
            *e = LinkWord(w.0, w.1.or(e.1), sum(e.2, w.2), sum(e.3, w.3), sum(e.4, w.4));
        }
    }

    /// What the player does now; the line of what they did before is logged when that changes.
    pub fn activity(&self, now: &str) {
        let mut s = self.0.lock().unwrap();
        if s.since.is_some() && s.activity == now {
            return;
        }
        let was = std::mem::replace(&mut *s, State { activity: now.into(), since: Some(Instant::now()), ..State::default() });
        drop(s);
        self.say(&was);
    }

    pub fn end(&self) {
        let was = std::mem::take(&mut *self.0.lock().unwrap());
        self.say(&was);
    }

    /// The session's id, for the lines.
    pub fn name(&self, session: &str) {
        let _ = self.1.set(session.into());
    }

    fn say(&self, s: &State) {
        if let Some(line) = s.line() {
            tracing::info!(session = self.1.get().map_or("?", |s| s), "connection: {line}");
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_word_for_the_player_says_why() {
        assert_eq!(word(&[]).0, "Good");
        // the worst tenth of real players: far away, but even
        assert_eq!(word(&[[184; 54].as_slice(), &[203; 6]].concat()), ("Good", ""));
        assert_eq!(word(&[[40; 59].as_slice(), &[548]].concat()).0, "Good", "once is no loss");
        let lossy = |n: usize| word(&[vec![40; 60 - n], vec![260; n]].concat());
        assert!(lossy(3).0 == "Unsteady" && lossy(3).1.starts_with("packets get lost"));
        assert_eq!(lossy(8).0, "Bad");
        assert!(word(&[vec![40; 40], vec![130; 20]].concat()).1.starts_with("the delay"));
        assert_eq!(word(&[350; 60]), ("Unsteady", "it takes long to our servers and back"));
    }

    #[test]
    fn a_line_says_how_each_activity_went() {
        let m = Measure::default();
        m.activity("Orbit");
        assert!(m.0.lock().unwrap().line().is_none(), "no round trip yet");
        for t in [40, 50, 60, 400] {
            m.trip(t);
        }
        m.late(Duration::from_millis(7));
        m.links(&serde_json::json!([[2, 30, 100, 95, 90], [3, null, 10, 0, 0], [99, 1, 1, 1, 1]]));
        m.links(&serde_json::json!([[2, 31, 100, 95, 90]]));
        m.links(&serde_json::json!("nonsense"));
        let l = m.0.lock().unwrap().line().unwrap();
        assert!(l.ends_with("trip_ms=60/400/400 late_ms=7 host_ms=0 players=[2:direct 31 ms, first 90%, lost 5%; 3:server]"), "{l}");
        m.activity("Strike");
        assert!(m.0.lock().unwrap().trips.is_empty(), "the next one starts anew");
    }
}
