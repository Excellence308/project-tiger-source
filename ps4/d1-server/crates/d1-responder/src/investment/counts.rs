// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! `D1_BOUNTY_COUNTS` (#1228, #1403): what the player does counts on the held bounties and quest steps.
//!
//! The definitions do not say what an objective counts, only its text does: `objective-counts.tsv`
//! lists by hand the ones the server can see. The rest stays at its count.

use std::sync::OnceLock;

use crate::tables::{tables, ActivityRow};

/// Something the activity host reported of the current player, with the activity it happened in.
#[derive(Debug, Clone, Copy)]
pub enum Event<'a> {
    Kills(u32),
    Patrol,
    Finished,
    /// A Crucible match's outcome word (`crucible:won:place=1:trials=3-1`).
    /// shortcut: a Private Match counts too, until the host's outcome says it was one.
    Match(&'a str),
}

struct Rule {
    objective: u32,
    event: &'static str,
    places: Vec<&'static str>,
}

fn rules() -> &'static [Rule] {
    static R: OnceLock<Vec<Rule>> = OnceLock::new();
    R.get_or_init(|| {
        crate::tables::rows(include_str!("../../data/social/objective-counts.tsv"))
            .map(|r| Rule { objective: r[0].parse().expect("objective-counts.tsv: an objective hash"), event: r[1], places: r[2].split('|').collect() })
            .collect()
    })
}

/// On with `1` (unset, empty or anything else: off).
pub fn on() -> bool {
    std::env::var("D1_BOUNTY_COUNTS").is_ok_and(|v| v.trim() == "1")
}

impl Rule {
    /// How much `event`, in one of `at`, adds.
    fn adds(&self, event: Event, at: &[&ActivityRow]) -> u32 {
        let here = self.places == ["*"] || at.iter().any(|a| {
            self.places.iter().any(|p| *p == a.name || *p == a.type_name || p.parse() == Ok(a.destination))
        });
        if !here {
            return 0;
        }
        match (event, self.event) {
            (Event::Kills(n), "kill") => n,
            (Event::Patrol, "patrol") | (Event::Finished, "finish") => 1,
            (Event::Match(word), rule) => {
                let mut words = word.split(':').skip(1);
                let won = words.next() == Some("won");
                match rule {
                    "win" => won.into(),
                    "match" => if won { 3 } else { 1 },
                    "trials" => words.any(|w| w.starts_with("trials=")).into(),
                    _ => 0,
                }
            }
            _ => 0,
        }
    }
}

/// What `event` adds to the objectives of `content`, as (objective slot, amount).
pub fn counts(content: u16, event: Event, at: &[&ActivityRow]) -> Vec<(usize, u32)> {
    let Some(b) = tables().bounties.get(&content) else { return Vec::new() };
    b.objectives.iter().enumerate()
        .map(|(slot, (o, _))| (slot, rules().iter().filter(|r| r.objective == *o).map(|r| r.adds(event, at)).sum()))
        .filter(|c| c.1 > 0)
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn at(name: &str) -> &'static ActivityRow {
        tables().activities.values().find(|a| a.name == name || a.type_name == name).unwrap_or_else(|| panic!("{name}"))
    }

    fn items(event: Event, place: &str) -> Vec<u16> {
        let mut v: Vec<u16> = tables().bounties.keys().copied().filter(|c| !counts(*c, event, &[at(place)]).is_empty()).collect();
        v.sort_unstable();
        v
    }

    #[test]
    fn every_listed_objective_is_one_a_bounty_or_quest_step_has_and_every_place_exists() {
        assert!(rules().len() > 40);
        for r in rules() {
            assert!(tables().bounties.values().any(|b| b.objectives.iter().any(|o| o.0 == r.objective)), "{}", r.objective);
            assert_eq!(rules().iter().filter(|o| o.objective == r.objective).count(), 1, "{} is listed twice", r.objective);
            assert!(["kill", "patrol", "finish", "win", "match", "trials"].contains(&r.event), "{}", r.event);
            for p in r.places.iter().filter(|p| **p != "*") {
                assert!(tables().activities.values().any(|a| a.name == *p || a.type_name == *p || p.parse() == Ok(a.destination)), "{p}");
            }
        }
    }

    #[test]
    fn a_match_counts_by_its_result_and_its_playlist() {
        // Live Fire Exercise (three versions), Making an Impact, Trial Run.
        let any = [7473, 7571, 7592, 7799];
        let won = items(Event::Match("crucible:won:place=1"), "Clash");
        assert!(any.iter().all(|c| won.contains(c)) && !won.contains(&7493), "{won:?}");
        assert!(won.len() > any.len(), "the Clash bounties count too");
        assert_ne!(won, items(Event::Match("crucible:won:place=1"), "Control"));
        assert!(items(Event::Match("crucible:lost:place=2:trials=2-3"), "Clash").contains(&7493));
        assert!(!items(Event::Match("crucible:lost:mercy:place=6"), "Clash").iter().any(|c| any.contains(c)));
    }

    #[test]
    fn kills_and_patrols_count_where_they_were_made() {
        let (mars, moon) = (items(Event::Kills(3), "Blood in the Garden"), items(Event::Kills(3), "Patrol the Moon"));
        assert!(!mars.is_empty() && !moon.is_empty() && !mars.iter().any(|c| moon.contains(c)), "{mars:?} {moon:?}");
        assert_eq!(counts(mars[0], Event::Kills(3), &[at("Blood in the Garden")]), [(0, 3)]);
        assert!(!items(Event::Patrol, "Patrol the Moon").is_empty());
        assert!(counts(mars[0], Event::Kills(3), &[]).is_empty(), "nowhere known: not counted");
    }
}
