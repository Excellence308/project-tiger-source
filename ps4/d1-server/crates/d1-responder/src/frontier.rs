// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! `D1_STORY_FRONTIER`: the Director opens the next mission once the one before it is finished.
//!
//! A Director node opens on unlock flags and unlock values the server serves
//! (`story-nodes.tsv`), and finishing a mission only records its completion. So what to serve is
//! worked out from the Guardian's completions each time 503/205 are built
//! (`story-frontier.tsv`): nothing is saved, and finished Guardians are right at once.

use std::collections::{BTreeMap, BTreeSet};
use std::sync::OnceLock;

use crate::player_store::Store;

pub const KNOB: &str = "D1_STORY_FRONTIER";
/// The 503/205 pair list holds 50 (`d1_bap::unlock_flag_bodies`).
pub(crate) const LIST_MAX: usize = 50;
const TABLE: &str = include_str!("../../../../fixtures/56578/progression/story-frontier.tsv");

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Need {
    Done(u16),
    Level(u32),
}

struct Row {
    name: &'static str,
    /// Flags that mark the row done; any one of them.
    done: Vec<u16>,
    /// Every clause must hold; any one of a clause's needs.
    after: Vec<Vec<Need>>,
    class: Option<u8>,
    /// Flags the row is useless without: not held, the row is left out.
    needs: Vec<u16>,
    open: Vec<u16>,
    open_values: Vec<(u16, u32)>,
    done_values: Vec<(u16, u32)>,
    /// From this level the node opens without `open`.
    flags_until: Option<u32>,
    /// From this level `done_values` are served as if the row were done.
    values_from: Option<u32>,
}

fn list(field: &str, sep: char) -> impl Iterator<Item = &str> {
    field.split(sep).filter(|x| !x.is_empty() && *x != "-")
}

fn flags(field: &str, sep: char) -> Vec<u16> {
    list(field, sep).map(|x| x.parse().expect("story-frontier.tsv: a flag row")).collect()
}

/// `index=value`, the value signed (the client reads it as s32; -1 is a finished quest line).
fn values(field: &str) -> Vec<(u16, u32)> {
    list(field, ',')
        .map(|x| {
            let (i, v) = x.split_once('=').expect("story-frontier.tsv: index=value");
            (i.parse().expect("value index"), v.parse::<i32>().expect("value") as u32)
        })
        .collect()
}

fn rows() -> &'static [Row] {
    static ROWS: OnceLock<Vec<Row>> = OnceLock::new();
    ROWS.get_or_init(|| {
        TABLE
            .lines()
            .filter(|l| !l.starts_with('#') && !l.starts_with("name\t") && !l.is_empty())
            .map(|l| {
                let f: Vec<&'static str> = l.split('\t').collect();
                assert_eq!(f.len(), 12, "story-frontier.tsv: {l}");
                let need = |x: &str| match x.strip_prefix('L') {
                    Some(level) => Need::Level(level.parse().expect("level")),
                    None => Need::Done(x.parse().expect("done flag")),
                };
                let level = |x: &str| x.strip_prefix('L').map(|l| l.parse().expect("level"));
                Row {
                    name: f[0],
                    done: flags(f[2], '|'),
                    after: list(f[3], ',').map(|c| c.split('|').map(need).collect()).collect(),
                    class: f[4].parse().ok(),
                    needs: flags(f[5], ','),
                    open: flags(f[6], ','),
                    open_values: values(f[7]),
                    done_values: values(f[8]),
                    flags_until: level(f[9]),
                    values_from: level(f[10]),
                }
            })
            .collect()
    })
}

/// What the table reads of a Guardian.
#[derive(Debug, Clone, Default)]
pub struct Progress {
    /// Completion flags (master flag-table rows) of the finished activities.
    pub done: BTreeSet<u16>,
    /// None when not known: a level need is then not met.
    pub level: Option<u32>,
    /// 0 Titan, 1 Hunter, 2 Warlock; None skips the class rows.
    pub class: Option<u8>,
}

impl Row {
    fn is_done(&self, p: &Progress) -> bool {
        self.done.iter().any(|f| p.done.contains(f))
    }

    fn class_of(&self, p: &Progress) -> bool {
        self.class.is_none_or(|c| p.class == Some(c))
    }

    fn unlocked(&self, p: &Progress) -> bool {
        self.class_of(p)
            && self.after.iter().all(|clause| {
                clause.iter().any(|n| match n {
                    Need::Done(f) => p.done.contains(f),
                    Need::Level(l) => p.level.is_some_and(|have| have >= *l),
                })
            })
    }
}

fn reached(level: Option<u32>, p: &Progress) -> bool {
    level.is_some_and(|l| p.level.is_some_and(|have| have >= l))
}

/// Adds what `list` lacks of `new`, all of it or nothing, never past [`LIST_MAX`].
fn hold(list: &mut Vec<u16>, new: &[u16]) -> bool {
    let new: Vec<u16> = new.iter().copied().filter(|f| !list.contains(f)).collect();
    let fits = new.is_empty() || list.len() + new.len() <= LIST_MAX;
    if fits {
        list.extend(new);
    }
    fits
}

/// `base` with the open flags of the unlocked rows, never past [`LIST_MAX`]; `base` itself is never
/// cut. Returns the names of the open, unfinished rows that do not fit.
///
/// Every unfinished row holds its places in table order, locked or not, and the first that does not
/// fit ends the holding: a row's places only depend on the unfinished rows before it, so a mission
/// that is open never closes later. Finished rows (kept for replay) fill what is left.
pub fn open_flags(base: Vec<u16>, p: &Progress) -> (Vec<u16>, Vec<&'static str>) {
    let live = || rows().iter().filter(|r| r.class_of(p) && !reached(r.flags_until, p));
    let (mut held, mut out, mut dropped, mut full) = (base.clone(), base, Vec::new(), false);
    for r in live().filter(|r| !r.is_done(p)) {
        if !r.needs.iter().all(|f| held.contains(f)) {
            continue;
        }
        let adds = r.open.iter().any(|f| !held.contains(f));
        if (adds && full) || !hold(&mut held, &r.open) {
            // The prerequisite row (never done) leaves the rows without needs their turn.
            full |= !r.done.is_empty();
            if r.unlocked(p) {
                dropped.push(r.name);
            }
        } else if r.unlocked(p) {
            hold(&mut out, &r.open);
        }
    }
    for r in live().filter(|r| r.is_done(p)) {
        if r.needs.iter().all(|f| held.contains(f)) && hold(&mut held, &r.open) {
            hold(&mut out, &r.open);
        }
    }
    (out, dropped)
}

/// The unlock values of the finished quest lines and of the quest steps now open.
pub fn open_values(p: &Progress) -> Vec<(u16, u32)> {
    let mut out = BTreeMap::new();
    for r in rows() {
        if r.is_done(p) || reached(r.values_from, p) {
            out.extend(r.done_values.iter().copied());
        } else if r.unlocked(p) {
            out.extend(r.open_values.iter().copied());
        }
    }
    out.into_iter().collect()
}

fn enabled() -> bool {
    std::env::var(KNOB).is_ok_and(|v| v.trim() == "1")
}

/// The current character's progress: the completion record of its profile, and the completions
/// the store noted.
fn progress(s: &Store) -> Progress {
    let c = s.chr();
    let subs = c.summary.as_ref().map(|m| &m.completion_subs);
    let done = crate::tables::tables()
        .activities
        .values()
        .filter_map(|a| match a.completion {
            Some((row, 3, sub)) => (c.completions.contains_key(&a.index) || subs.is_some_and(|m| m.get(&sub) == Some(&2))).then_some(row),
            _ => None,
        })
        .collect();
    Progress {
        done,
        level: c.summary.as_ref().map(|m| m.level),
        class: crate::player_store::guardian_class(c.profile_object.as_deref()),
    }
}

/// The served unlock list of `s`'s character; `list` unchanged with the knob off.
pub fn serve_flags(s: &Store, list: Vec<u16>) -> Vec<u16> {
    if !enabled() {
        return list;
    }
    let (out, dropped) = open_flags(list, &progress(s));
    if !dropped.is_empty() {
        tracing::warn!("      ⛔ {KNOB}: the unlock list is full ({LIST_MAX}); not yet open: {}", dropped.join(", "));
    }
    out
}

/// Add the frontier's unlock values for the playing character to `values`. Where a held quest already
/// has a value for the line, the further one is served (-1, finished, is the furthest): a quest held at
/// an early step must not close what the Guardian's completions opened.
pub fn add_values(values: &mut Vec<(u16, u32)>) {
    if !enabled() {
        return;
    }
    further(values, crate::player_store::view(|s| open_values(&progress(s))).unwrap_or_default());
}

fn further(values: &mut Vec<(u16, u32)>, more: Vec<(u16, u32)>) {
    for v in more {
        match values.iter_mut().find(|have| have.0 == v.0) {
            Some(have) => have.1 = have.1.max(v.1), // -1 is u32::MAX here
            None => values.push(v),
        }
    }
    values.sort_unstable();
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::director::{eval, rules, Op, Rule};

    const NODES: &str = include_str!("../../../../fixtures/56578/progression/story-nodes.tsv");
    const PROFILE: &str = include_str!("../../../../profiles/lab-base.env");
    const BLACK_GARDEN: u16 = 156;

    struct Node {
        hash: u32,
        states: Vec<(u8, Vec<Op>)>,
    }

    fn nodes() -> Vec<Node> {
        NODES
            .lines()
            .filter(|l| !l.starts_with('#') && !l.starts_with("map\t"))
            .map(|l| {
                let f: Vec<&str> = l.split('\t').collect();
                let states = f[2]
                    .split(';')
                    .map(|e| {
                        let (state, ops) = e.split_once('=').unwrap();
                        let ops = list(ops, ',').map(|o| {
                            let (op, operand) = o.split_once(':').unwrap();
                            Op { op: op.parse().unwrap(), operand: operand.parse().unwrap() }
                        });
                        (state.parse().unwrap(), ops.collect())
                    })
                    .collect();
                Node { hash: u32::from_str_radix(f[1], 16).unwrap(), states }
            })
            .collect()
    }

    /// The node hashes each table row names, in row order.
    fn row_nodes() -> Vec<Vec<u32>> {
        TABLE
            .lines()
            .filter(|l| !l.starts_with('#') && !l.starts_with("name\t") && !l.is_empty())
            .map(|l| list(l.split('\t').nth(1).unwrap(), ',').map(|h| u32::from_str_radix(h, 16).unwrap()).collect())
            .collect()
    }

    fn base() -> Vec<u16> {
        let line = PROFILE.lines().find_map(|l| l.strip_prefix("D1_UNLOCK_FLAGS=")).unwrap();
        flags(line.trim(), ',')
    }

    /// What the client would read: served flags and completions, and the values.
    struct World {
        flags: BTreeSet<u16>,
        values: Vec<(u16, u32)>,
    }

    impl World {
        fn of(p: &Progress) -> World {
            World::on(&base(), p)
        }
        fn on(base: &[u16], p: &Progress) -> World {
            let served = open_flags(base.to_vec(), p).0;
            assert!(served.len() <= LIST_MAX && served.starts_with(base), "{} flags", served.len());
            World { flags: served.into_iter().chain(p.done.iter().copied()).collect(), values: open_values(p) }
        }
        fn off(base: &[u16], p: &Progress) -> World {
            World { flags: base.iter().chain(&p.done).copied().collect(), values: Vec::new() }
        }
        fn eval(&self, ops: &[Op]) -> bool {
            let flag = |r: u16| if self.flags.contains(&r) { 2 } else { 0 };
            let value = |i: u16| self.values.iter().find(|v| v.0 == i).map_or(0, |v| i64::from(v.1 as i32));
            ops.is_empty() || eval(ops, &flag, &value).expect("a well formed expression")
        }
        fn state(&self, n: &Node) -> u8 {
            n.states.iter().filter(|s| self.eval(&s.1)).map(|s| s.0).last().unwrap_or(0)
        }
        fn selectable(&self, nodes: &[Node], hash: &[u32]) -> bool {
            nodes.iter().any(|n| hash.contains(&n.hash) && matches!(self.state(n), 3 | 4))
        }
        fn launches(&self, rule: &Rule) -> bool {
            rule.iter().all(|e| self.eval(e))
        }
    }

    /// Nothing selectable or launchable with the knob off stops being so with it on.
    fn nothing_closes(base: &[u16], p: &Progress, nodes: &[Node], rules: &BTreeMap<u16, Rule>) {
        let (off, on) = (World::off(base, p), World::on(base, p));
        for n in nodes {
            assert!(!matches!(off.state(n), 3 | 4) || matches!(on.state(n), 3 | 4), "node {:08x} closed at {:?}", n.hash, p.done);
        }
        for (index, rule) in rules {
            assert!(!off.launches(rule) || on.launches(rule), "activity {index} closed at {:?}", p.done);
        }
    }

    const TOWER: [u32; 2] = [0x6796_a864, 0xff2d_2d5e];

    /// Plays every mission the Director offers, one at a time, the first or the last of the table
    /// each time. Returns the longest served list and what never fitted while open.
    fn walk(base: &[u16], class: u8, level: u32, last_first: bool) -> (usize, BTreeSet<&'static str>) {
        let (nodes, row_nodes, rules) = (nodes(), row_nodes(), rules());
        let mut p = Progress { done: BTreeSet::new(), level: Some(1), class: Some(class) };
        assert_eq!(open_flags(base.to_vec(), &p).0, base, "a new Guardian is served the list as it is");
        assert!(open_values(&p).is_empty());
        // 131: A Guardian Rises, which every Guardian this far has done.
        p.done.extend([131, BLACK_GARDEN]);
        p.level = Some(level);
        let (mut longest, mut waited, mut was_open) = (0, BTreeSet::new(), BTreeSet::new());
        loop {
            let w = World::on(base, &p);
            let (served, dropped) = open_flags(base.to_vec(), &p);
            longest = longest.max(served.len());
            waited.extend(dropped.iter().copied());
            nothing_closes(base, &p, &nodes, &rules);
            assert!(w.selectable(&nodes, &TOWER), "no way to the Tower at {:?}", p.done);
            let mut offered = Vec::new();
            for (r, hash) in rows().iter().zip(&row_nodes).filter(|(r, _)| !r.done.is_empty() && r.class_of(&p) && !r.is_done(&p)) {
                let open = !hash.is_empty() && w.selectable(&nodes, hash);
                assert!(hash.is_empty() || open || !was_open.contains(r.name), "{} closed before it was done, at {:?}", r.name, p.done);
                if !r.unlocked(&p) {
                    assert!(level >= 40 || !open, "{} is selectable too early", r.name);
                } else if open || hash.is_empty() {
                    let launches = crate::tables::tables().activities.values().any(|a| {
                        a.completion.is_some_and(|c| r.done.contains(&c.0)) && rules.get(&a.index).is_some_and(|rule| w.launches(rule))
                    });
                    assert!(launches, "{} shows but its launch rule fails", r.name);
                    was_open.insert(r.name);
                    offered.push(r);
                } else {
                    assert!(dropped.contains(&r.name), "{} is unlocked and not shown at {:?}", r.name, p.done);
                }
            }
            let Some(r) = (if last_first { offered.pop() } else { offered.first().copied() }) else { break };
            p.done.insert(r.done[0]);
        }
        for r in rows().iter().filter(|r| !r.done.is_empty() && r.class_of(&p)) {
            assert!(r.is_done(&p), "{} is never reached", r.name);
        }
        (longest, waited)
    }

    #[test]
    fn an_open_mission_stays_open_until_it_is_done() {
        for extra in [0, 2, 6] {
            let mut b = base();
            b.extend((0..extra).map(|i| 6001 + i));
            for class in 0..3 {
                for (level, last_first) in [(1, false), (1, true), (40, false), (40, true)] {
                    let (longest, waited) = walk(&b, class, level, last_first);
                    eprintln!("base {} class {class} level {level} last {last_first}: longest {longest}, waited {waited:?}", b.len());
                }
            }
        }
    }

    #[test]
    fn a_stalled_campaign_does_not_hide_the_class_and_first_side_missions() {
        let mut b = base();
        b.extend([6001, 6002]);
        assert_eq!(b.len(), 40);
        let early = |r: &Row| r.class.is_some() || matches!(r.name, "The Archon-Slayer" | "The Prime's Path");
        for (level, class) in (1..=40).flat_map(|l| (0..3).map(move |c| (l, c))) {
            // Nothing of the campaign past The Coming War (or not even that) is ever finished.
            for coming_war in [None, Some(3823)] {
                let mut p = Progress { done: [131, BLACK_GARDEN].into(), level: Some(level), class: Some(class) };
                p.done.extend(coming_war);
                loop {
                    let served = open_flags(b.clone(), &p).0;
                    let shown: Vec<&Row> = rows().iter().filter(|r| early(r) && r.class_of(&p) && r.unlocked(&p)).collect();
                    for r in shown.iter().filter(|r| !r.is_done(&p)) {
                        assert!(r.open.iter().all(|f| served.contains(f)), "{} hidden at level {level}", r.name);
                    }
                    let Some(next) = shown.iter().find(|r| !r.is_done(&p)) else { break };
                    p.done.insert(next.done[0]);
                }
            }
        }
    }

    #[test]
    fn a_level_passes_a_mission_that_cannot_be_finished() {
        // Nothing past The Black Garden done: at level 40 the whole chain is unlocked.
        let p = Progress { done: [BLACK_GARDEN].into(), level: Some(40), class: Some(0) };
        for r in rows().iter().filter(|r| r.class_of(&p)) {
            let inside = matches!(r.name, "A Ranger Found" | "Bound by Fire" | "Patrol the Dreadnaught" | "Fear's Embrace");
            assert!(inside || !r.after.iter().any(|c| c.contains(&Need::Done(3849))) || r.unlocked(&p), "{}", r.name);
        }
        let values = open_values(&p);
        assert!(values.contains(&(982, u32::MAX)) && values.contains(&(1473, u32::MAX)), "{values:?}");
    }

    #[test]
    fn without_room_for_its_prerequisites_a_row_adds_nothing() {
        let full: Vec<u16> = (6001..6001 + LIST_MAX as u16 - 1).collect();
        let p = Progress { done: [BLACK_GARDEN].into(), level: Some(25), class: Some(0) };
        let served = open_flags(full.clone(), &p).0;
        assert!(served.iter().all(|f| full.contains(f) || matches!(f, 5701..=5704)), "{served:?}");
    }

    #[test]
    fn a_mission_finished_out_of_order_opens_what_follows_it() {
        let (nodes, rules) = (nodes(), rules());
        // The Dreadnaught picked from the launcher, nothing before it.
        let p = Progress { done: [3850].into(), level: Some(10), class: Some(1) };
        let w = World::of(&p);
        assert!(w.selectable(&nodes, &[0x13bc_934c]), "The Coming War");
        assert!(w.selectable(&nodes, &[0xbb66_2928]), "Enemy of My Enemy");
        // Dread Patrol is unlocked too, and waits for a place in the full list.
        assert!(open_flags(base(), &p).1.contains(&"Dread Patrol"));
        assert!(!w.selectable(&nodes, &[0x5bf0_aa06]), "Cayde's Stash waits for The Coming War");
        nothing_closes(&base(), &p, &nodes, &rules);
    }

    #[test]
    fn finished_quest_lines_are_served_as_minus_one() {
        let p = Progress { done: [3849, 3825, 5715].into(), level: Some(40), class: None };
        let v = open_values(&p);
        for index in [951, 982, 1473] {
            assert!(v.contains(&(index, u32::MAX)), "{index}: {v:?}");
        }
        let w = World::of(&p);
        let nodes = nodes();
        for (node, name) in [(0xacae_59ea, "King's Fall"), (0x2bb1_d9fe, "Patrol the Dreadnaught"), (0x410a_07b3, "Patrol the Plaguelands")] {
            assert!(w.selectable(&nodes, &[node]), "{name}");
        }
    }

    #[test]
    fn a_held_early_step_does_not_take_back_what_is_finished() {
        let mut v = vec![(982, 100), (1499, 700), (5, 200)];
        further(&mut v, vec![(982, u32::MAX), (1499, 500), (951, u32::MAX)]);
        assert_eq!(v, [(5, 200), (951, u32::MAX), (982, u32::MAX), (1499, 700)]);
    }

    #[test]
    fn the_knob_off_serves_the_list_unchanged() {
        assert!(!enabled(), "no test sets {KNOB}");
        let mut v = vec![(7, 100)];
        add_values(&mut v);
        assert_eq!(v, [(7, 100)]);
    }

    /// Every node that opens on a per-mission flag or a quest value has a row (opened or not).
    #[test]
    fn every_gated_story_node_has_a_row() {
        let named: BTreeSet<u32> = row_nodes().into_iter().flatten().collect();
        let all = nodes();
        for n in &all {
            let gated = n.states.iter().filter(|s| s.0 == 3).flat_map(|s| &s.1).any(|o| match o.op {
                crate::director::OP_FLAG => matches!(o.operand, 3400..=3699 | 4821 | 5445 | 5701..=5704),
                crate::director::OP_UNLOCK_VALUE => matches!(o.operand, 951 | 982 | 1448 | 1473 | 1493 | 1499),
                _ => false,
            });
            assert!(!gated || named.contains(&n.hash), "node {:08x} has no row in story-frontier.tsv", n.hash);
        }
        for hash in named {
            assert!(all.iter().any(|n| n.hash == hash), "node {hash:08x} is not in story-nodes.tsv");
        }
    }
}
