// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! `D1_BOUNTY_COUNTS` (#1228, #1403): what the player does counts on the held bounties and quest steps.
//!
//! The definitions do not say what an objective counts, only its text does: `objective-counts.tsv`
//! lists by hand the ones the server can see. A Field Test weapon counts the same way, while it is worn. The rest stays at its count.

use std::collections::HashMap;
use std::sync::OnceLock;

use super::husk::Kills;
use crate::tables::{tables, ActivityRow};

/// What a kill was (`kill-kinds.tsv`): the words of each incident its report can list.
fn kinds() -> &'static HashMap<u32, Vec<&'static str>> {
    static K: OnceLock<HashMap<u32, Vec<&'static str>>> = OnceLock::new();
    K.get_or_init(|| {
        crate::tables::rows(include_str!("../../data/social/kill-kinds.tsv"))
            .map(|r| (r[0].parse().expect("kill-kinds.tsv: an incident"), r[1].split(',').collect()))
            .collect()
    })
}

/// Every word of a kill.
pub(crate) fn words(of: &[u32]) -> impl Iterator<Item = &'static str> + '_ {
    of.iter().filter_map(|i| kinds().get(i)).flatten().copied()
}

/// Whether a kill was an Ultra's.
pub fn was_ultra(of: &[u32]) -> bool {
    words(of).any(|w| w == "ultra")
}

/// Whether a kill was all of `asked` (`fallen+major/ultra`: a Fallen, and a Major or an Ultra). A Guardian counts only where
/// `asked` says so, and then nothing else does.
fn was(kill: &Kills, asked: &str) -> bool {
    let (pvp, asked) = asked.strip_prefix("guardian").map_or((false, asked), |a| (true, a.trim_start_matches('+')));
    let said: Vec<&str> = words(&kill.of).chain(MATCH_FACTS.iter().filter(|f| kill.of.contains(&f.0)).map(|f| f.1)).collect();
    pvp == (kill.playlist != 0) && (asked.is_empty() || asked.split('+').all(|any| any.split('/').any(|a| said.contains(&a))))
}

/// What no kind of a kill says: what only the match knows of a Guardian's defeat (the activity host's `pvp_driver::kill_facts`), and only
/// the host of an enemy's (`reward_forward::streak_facts`), and incidents of the client's own that `kill-kinds.tsv`
/// has no word for (`buffed_kill`, `assist_proximity_killer`, `flanked_kill`).
const MATCH_FACTS: [(u32, &str); 35] = [
    (100_001, "first_blood"), (100_002, "payback"), (100_003, "leading"), (100_004, "third_rapid"), (100_005, "second_in_life"), (100_006, "assisted"),
    (100_007, "fifth_in_life"), (100_008, "third_precision_in_life"), (100_009, "second_heavy_in_life"), (100_011, "mates_alive"),
    (100_012, "advantage"), (100_013, "runner_stopped"), (100_014, "with_runner"), (100_015, "super_multi"), (100_016, "sixth_with_type"),
    (100_017, "fireteam_assisted"), (100_018, "fireteam_fifth"),
    (100_101, "thirtieth_in_life"), (100_102, "fifth_rapid_heavy"), (100_103, "third_rapid_special"), (100_104, "fifth_rapid"), (100_105, "tenth_rapid"),
    (2485, "buffed"), (3337, "near_mate"), (3804, "flanked"),
    // The telemetries that are on ([`super::telemetry`]).
    (100_201, "telemetry_primary"), (100_202, "telemetry_special"), (100_203, "telemetry_auto_rifle"), (100_204, "telemetry_fusion_rifle"),
    (100_205, "telemetry_hand_cannon"), (100_206, "telemetry_shotgun"), (100_207, "telemetry_scout_rifle"), (100_208, "telemetry_sniper_rifle"),
    // The Shield Brothers, each of them killed with a shotgun: an enemy of its own in the registry (which is which is a guess).
    (1557, "shield_brother_1"), (105, "shield_brother_2"),
];

/// Weapon damage from the equipped instance in the reported slot. Never infer a
/// weapon from the active subclass or from another gun in the loadout.
/// Then the items worn, and whether another of the fireteam is there (asked only where an objective wants it).
#[derive(Default, Clone)]
pub(super) struct Loadout([Option<&'static str>; 3], Option<&'static str>, Vec<u32>, Option<fn() -> bool>);

/// Whether one of the items `name` lists is on.
pub(super) fn has_on(s: &super::snapshot::Snapshot, name: &str) -> bool {
    wears(&Loadout::worn(s).2, name)
}

/// What `as:NAME:` asks to have on (`worn.tsv`): one item of each row of that name.
fn wears(items: &[u32], name: &str) -> bool {
    let mut rows = crate::tables::rows(include_str!("../../data/social/worn.tsv")).filter(|r| r[0] == name).peekable();
    rows.peek().is_some() && rows.all(|r| r[1].split(',').any(|h| h.parse().is_ok_and(|h: u32| items.contains(&h))))
}

fn damage(grid: u32, node: u16, step: u16) -> Option<&'static str> {
    static MAP: OnceLock<HashMap<(u32, u16), &'static str>> = OnceLock::new();
    let steps = MAP.get_or_init(|| include_str!("../rewards/tables/weapon_damage.tsv").lines()
        .filter(|line| !line.starts_with('#') && !line.is_empty())
        .map(|line| {
            let mut fields = line.split_whitespace();
            ((fields.next().unwrap().parse().unwrap(), fields.next().unwrap().parse().unwrap()), fields.next().unwrap())
        }).collect()).get(&(grid, node))?;
    match steps.as_bytes().get(usize::from(step)) {
        Some(b'2') => Some("arc"),
        Some(b'3') => Some("solar"),
        Some(b'4') => Some("void"),
        _ => None,
    }
}

impl Loadout {
    /// What the profile alone says: the items worn, not their elements.
    pub(super) fn worn(s: &super::snapshot::Snapshot) -> Self {
        let worn = s.equipped().into_iter().filter_map(|i| s.content_of(i).and_then(crate::content::item_hash)).collect();
        Self([None; 3], None, worn, Some(|| !crate::mp::fireteam_of_current().is_empty()))
    }

    pub(super) fn equipped(s: &super::snapshot::Snapshot) -> Self {
        let mut result = Self::worn(s);
        for id in s.equipped() {
            let Some(item) = s.content_of(id).and_then(super::talents::item_def) else { continue };
            if item.bucket == 3_284_755_031 {
                // The manifest's subclass grids, including both copies of the Taken King subclasses.
                result.1 = match item.talent_grid {
                    875143769 | 4105408709 | 329013260 => Some("solar"),
                    3016402657 | 4027063972 | 1354605290 => Some("arc"),
                    1457455054 | 2164667995 | 3604172206 => Some("void"),
                    _ => None,
                };
                continue;
            }
            let Some(slot) = [1498876634, 2465295065, 953998645].iter().position(|b| *b == item.bucket) else { continue };
            let Some(grid) = crate::rewards::tables::tables().grids.get(&item.talent_grid) else { continue };
            let Some(e) = s.elements.get(&id) else { continue };
            let state = super::talents::grid_state(e, grid);
            result.0[slot] = grid.nodes.iter().zip(state.nodes.iter()).find_map(|(node, value)| {
                if !node.damage || !value.active { return None; }
                damage(grid.hash, node.index, value.step)
            });
        }
        result
    }

    fn matches(&self, of: &[u32], source: &str, asked: &str) -> bool {
        let has = |word: &str| word.split('/').any(|w| words(of).any(|fact| fact == w));
        let mut filter = asked.split('+');
        let element = filter.next();
        if !filter.filter(|word| *word != "guardian").all(&has) { return false; }
        // (a melee with a name of its own is a charged one)
        if has("super/grenade/throwing_knife/scorch/burning_punch/disintegrate/blink_strike/shoulder_charge") {
            return source != "weapon" && self.1 == element;
        }
        if source == "ability" || has("melee") { return false; }
        let mut slots = ["primary", "special", "heavy"].into_iter().enumerate()
            .filter(|(_, word)| has(word));
        let Some((slot, _)) = slots.next() else { return false };
        slots.next().is_none() && self.0[slot] == element
    }
}

pub(super) fn needs_loadout(content: u16) -> bool {
    tables().bounties.get(&content).is_some_and(|b| b.objectives.iter().any(|(o, _)|
        rules().iter().any(|r| r.objective == *o && r.element_filter().is_some())))
}

/// Something the activity host reported of the current player, with the activity it happened in.
#[derive(Debug, Clone, Copy)]
pub enum Event<'a> {
    Kills(&'a [Kills]),
    Patrol,
    Finished,
    /// A raid encounter won, by its id in `activities/definitions/raids.json`.
    Encounter(&'a str),
    /// A Crucible match's outcome word (`crucible:won:place=1:trials=3-1`), with `:passage` after it when the match
    /// finished the player's Trials Passage.
    /// shortcut: a Private Match counts too, until the host's outcome says it was one.
    Match(&'a str),
    /// A bounty handed in, by its content index.
    TurnIn(u16),
    /// A public event, and whether it ended in gold.
    Public(bool),
    /// A strike medal or an Orb of Light, by the activity host's name for it (`script_bridge.rs` MEDALS), or another of its words
    /// (`pvp_driver.rs` DEEDS, `completion.rs` patrol_kind). `fireteam_kill:N,N` and `team_kill:N,N`: a kill of theirs, and what
    /// it was. `died`: the player died.
    Medal(&'a str),
    /// Reputation earned, as said by its progression's name, and the rank it has now.
    Reputation(&'a str, u32, u32),
    /// A fight somebody called with an item, won (`rewards::arena`'s words: `court:2`).
    Arena(&'a str),
    /// Experience earned.
    Xp(u32),
    /// Stacks out of a material node or a chest.
    Gathered(&'a [(u32, u32)]),
    /// The large chest of the Prison of Elders.
    PrisonChest,
}

struct Rule {
    objective: u32,
    event: &'static str,
    places: Vec<&'static str>,
    /// It has to be done in one life: a death takes an unfinished count back to nothing.
    life: bool,
    /// Only with this on ([`wears`]).
    worn: Option<&'static str>,
    /// Only with another of the fireteam.
    with: bool,
}

fn rules() -> &'static [Rule] {
    static R: OnceLock<Vec<Rule>> = OnceLock::new();
    R.get_or_init(|| {
        crate::tables::rows(include_str!("../../data/social/objective-counts.tsv"))
            .map(|r| {
                let worn = r[1].strip_prefix("as:").and_then(|e| e.split_once(':'));
                let event = worn.map_or(r[1], |w| w.1);
                Rule {
                    objective: r[0].parse().expect("objective-counts.tsv: an objective hash"),
                    event: event.trim_start_matches("life:").trim_start_matches("with:"),
                    places: r[2].split('|').collect(),
                    life: event.starts_with("life:"),
                    worn: worn.map(|w| w.0),
                    with: event.starts_with("with:"),
                }
            })
            .collect()
    })
}

/// Whether a row says what `objective` counts.
#[cfg(test)]
pub fn is_listed(objective: u32) -> bool {
    rules().iter().any(|r| r.objective == objective)
}

/// Whether an objective counts the reputation of this progression.
pub fn asks_for_reputation(name: &str) -> bool {
    let asks = |event: &str| event.strip_prefix("reputation:") == Some(name) || event.strip_prefix("rank:").and_then(|r| r.split_once('=')).is_some_and(|r| r.0 == name);
    on() && rules().iter().any(|r| asks(r.event))
}

/// The word for a Rare or Legendary weapon taken apart, of a kind the Gunsmith's quests ask parts of.
pub fn salvage(content: u16) -> Option<String> {
    crate::tables::rows(include_str!("../../data/social/weapon-kinds.tsv"))
        .find(|r| r[1].split(',').any(|c| c.parse() == Ok(content))).map(|r| format!("salvage_{}", r[0]))
}

/// On with `1` (unset, empty or anything else: off).
pub fn on() -> bool {
    std::env::var("D1_BOUNTY_COUNTS").is_ok_and(|v| v.trim() == "1")
}

/// Whether something counts for `objective`.
pub(super) fn counted_here(objective: u32) -> bool {
    on() && rules().iter().any(|r| r.objective == objective)
}

impl Rule {
    fn here(&self, at: &[&ActivityRow]) -> bool {
        self.places == ["*"] || at.iter().any(|a| {
            self.places.iter().any(|p| *p == a.name || *p == a.type_name || p.parse() == Ok(a.destination) || p.strip_prefix('#').is_some_and(|i| i.parse() == Ok(a.index)))
        })
    }

    fn element_filter(&self) -> Option<(&str, &str)> {
        self.event.split_once(':').filter(|(source, _)| matches!(*source, "weapon" | "ability" | "damage"))
    }

    /// How much `event`, in one of `at`, adds.
    #[cfg(test)]
    fn adds(&self, event: Event, at: &[&ActivityRow]) -> u32 {
        self.with_loadout(event, at, &Loadout::default())
    }

    fn with_loadout(&self, event: Event, at: &[&ActivityRow], gear: &Loadout) -> u32 {
        if self.worn.is_some_and(|w| !wears(&gear.2, w)) {
            return 0;
        }
        let n = self.of_event(event, at, gear);
        if n > 0 && self.with && !gear.3.is_some_and(|there| there()) { 0 } else { n }
    }

    fn of_event(&self, event: Event, at: &[&ActivityRow], gear: &Loadout) -> u32 {
        // a match's playlist says where it was
        if let (Event::Kills(k), Some(asked)) = (event, self.event.strip_prefix("kill:").filter(|a| a.starts_with("guardian"))) {
            let (asked, each) = each_kill(asked);
            return k.iter().filter(|k| was(k, asked) && self.here(&tables().activities.values().filter(|a| a.hash == k.playlist).collect::<Vec<_>>()))
                .fold(0, |n, k| n.saturating_add(k.count.saturating_mul(each)));
        }
        if let Event::Arena(won) = event {
            // Every part a rule names is one of the fight's: `court` any tier of the Court.
            let is = |p: &&str| p.split(':').all(|part| won.split(':').any(|w| w == part));
            return u32::from(self.event == "arena" && self.places.iter().any(is));
        }
        if !self.here(at) {
            return 0;
        }
        match (event, self.event) {
            // An ordinary melee report does not establish that the ability was charged.
            (Event::Kills(k), _) if self.element_filter().is_some() => {
                let (source, filter) = self.element_filter().unwrap();
                k.iter().filter(|kill| (kill.playlist != 0) == filter.ends_with("+guardian") && gear.matches(&kill.of, source, filter)).fold(0u32, |n, k| n.saturating_add(k.count))
            }
            (Event::Kills(k), rule) if rule == "kill" || rule.starts_with("kill:") => {
                let (asked, each) = each_kill(rule.strip_prefix("kill:").unwrap_or_default());
                k.iter().filter(|k| was(k, asked)).fold(0, |n, k| n.saturating_add(k.count.saturating_mul(each)))
            }
            (Event::Patrol, "patrol") | (Event::Finished, "finish") | (Event::Public(_), "event") | (Event::Public(true), "event:gold") | (Event::PrisonChest, "chest") => 1,
            (Event::Xp(n), "xp") => n,
            (Event::Reputation(of, n, _), rule) if rule.strip_prefix("reputation:") == Some(of) => n,
            (Event::Reputation(of, _, rank), rule) => {
                let asked = rule.strip_prefix("rank:").and_then(|r| r.split_once('='));
                asked.is_some_and(|(name, n)| name == of && n.parse().is_ok_and(|n: u32| rank >= n)).into()
            }
            (Event::Gathered(stacks), rule) if rule == "gather" || rule.starts_with("gather:") => {
                let asked = rule.strip_prefix("gather:").and_then(|h| h.parse::<u32>().ok());
                let wanted = |h: &u32| asked.map_or_else(|| crate::rewards::currencies::PLANETARY.contains(h), |a| a == *h);
                stacks.iter().filter(|s| wanted(&s.0)).map(|s| s.1).sum()
            }
            // `points:GAIN:TOTAL`: since the last one, and the run's.
            (Event::Medal(name), rule @ ("points" | "points:run")) if name.starts_with("points:") => {
                name.split(':').nth(if rule == "points" { 1 } else { 2 }).and_then(|n| n.parse().ok()).unwrap_or(0)
            }
            // `orb:N`: the Orbs of one report.
            (Event::Medal(name), rule) if name.starts_with("orb:") => {
                let made = name[4..].parse().unwrap_or(0);
                match rule {
                    "medal:orb" => made,
                    "medal:orb:7" => (made >= 7).into(),
                    _ => 0,
                }
            }
            (Event::Medal(name), rule) if name.contains(':') => {
                let (who, of) = name.split_once(':').unwrap_or((name, ""));
                let Some(asked) = rule.strip_prefix(who) else { return 0 };
                let (asked, each) = each_kill(asked.trim_start_matches(':'));
                let kill = Kills { count: 1, of: of.split(',').filter_map(|i| i.parse().ok()).collect(), playlist: 1 };
                if was(&kill, &format!("guardian+{asked}")) { each } else { 0 }
            }
            (Event::TurnIn(content), rule) => {
                let faction = rule.strip_prefix("turnin:").and_then(|p| p.parse::<u32>().ok());
                let t = tables();
                if let Some(vendor) = rule.strip_prefix("turnin:vendor=").and_then(|v| v.parse::<u8>().ok()) {
                    return super::packages::sales().iter().any(|(at, sale)| at.0 == vendor && sale.item == content).into();
                }
                (faction.is_some() && t.bounties.get(&content).is_some_and(|b| b.rewards.iter().any(|r| crate::bounties::reward_progression(t, r.0) == faction))).into()
            }
            (Event::Medal(name), rule) => {
                let (asked, each) = each_kill(rule.strip_prefix("medal:").unwrap_or_default());
                if asked.split('/').any(|m| m == name) { each } else { 0 }
            }
            (Event::Encounter(id), rule) => (rule.strip_prefix("encounter:") == Some(id)).into(),
            (Event::Match(word), rule) => {
                let mut words = word.split(':').skip(1);
                let won = words.next() == Some("won");
                let number = |of: &str| word.split(':').find_map(|w| w.strip_prefix(of)?.strip_prefix('=')?.parse::<u32>().ok()).unwrap_or(0);
                match rule {
                    "played" => 1,
                    r if r.starts_with("played=") => r[7..].parse().unwrap_or(0),
                    "fireteam" => word.split(':').any(|w| w == "fireteam").into(),
                    "fireteam:win" => (won && word.split(':').any(|w| w == "fireteam")).into(),
                    r if r.starts_with("top:") => (1..=r[4..].parse().unwrap_or(0)).contains(&number("top")).into(),
                    "assists" | "rounds" => number(rule),
                    r if r.starts_with("place:") => (1..=r[6..].parse().unwrap_or(0)).contains(&number("place")).into(),
                    r if r.starts_with("score:") => (number("score") >= r[6..].parse().unwrap_or(u32::MAX)).into(),
                    r if r.starts_with("win:") => (won && number("score") >= r[4..].parse().unwrap_or(u32::MAX)).into(),
                    "win" => won.into(),
                    "best" => (number("best") == 1).into(),
                    "fireteam:best" => (number("best") == 1 && word.split(':').any(|w| w == "fireteam")).into(),
                    "fireteam:podium" => (number("podium") > 1).into(),
                    // Healthy Balance: ten kills or more, and no more than seven deaths.
                    "balance" => (number("kills") >= 10 && number("deaths") <= 7).into(),
                    // All in one match, or nothing.
                    r if r.starts_with("kills:") => r[6..].parse().ok().filter(|n| number("kills") >= *n).unwrap_or(0),
                    r if r.starts_with("win+primary:") => (won && number("primary") >= r[12..].parse().unwrap_or(u32::MAX)).into(),
                    r if r.starts_with("match:") => if (1..=r[6..].parse().unwrap_or(0)).contains(&number("place")) { 3 } else { 1 },
                    "ib" => if !word.split(':').any(|w| w == "ib") { 0 } else if won { 10 } else { 5 },
                    "rounds=5" => of_rounds(word, 5),
                    "match" => if won { 3 } else { 1 },
                    "trials" => words.any(|w| w.starts_with("trials=")).into(),
                    "trials/ib" => word.split(':').any(|w| w == "ib" || w.starts_with("trials=")).into(),
                    r if r.starts_with("trials:") => of_trials(word, &r[7..]),
                    _ => 0,
                }
            }
            _ => 0,
        }
    }
}

/// `WHAT=N`: such a kill counts N (1 without it).
fn each_kill(asked: &str) -> (&str, u32) {
    asked.split_once('=').and_then(|(what, n)| Some((what, n.parse().ok()?))).unwrap_or((asked, 1))
}

/// Each round played of a match, a won one `won`.
fn of_rounds(word: &str, won: u32) -> u32 {
    let mut rounds = word.split(':').find_map(|w| w.strip_prefix("wlt=")).unwrap_or_default().split('-').map(|n| n.parse::<u32>().unwrap_or(0));
    won * rounds.next().unwrap_or(0) + rounds.sum::<u32>()
}

/// What a Trials match adds to a `trials:WHAT` objective (the activity host's `reward_forward::crucible_source`).
fn of_trials(word: &str, what: &str) -> u32 {
    if !word.split(':').any(|w| w.starts_with("trials=")) {
        return 0;
    }
    let said = |name: &str| word.split(':').find_map(|w| w.strip_prefix(name)?.strip_prefix('='));
    let number = |name: &str| said(name).and_then(|v| v.parse::<u32>().ok()).unwrap_or(0);
    let mut rounds = said("wlt").unwrap_or_default().split('-').map(|n| n.parse::<u32>().unwrap_or(0));
    let [won, lost, tied] = [(); 3].map(|()| rounds.next().unwrap_or(0));
    match what {
        "won=5" => if word.split(':').nth(1) == Some("won") { 5 } else { 1 },
        "fireteam" => number("teamkills"),
        "revives" => number("revives"),
        // Two in a row are there at once or not at all.
        "row=2" => if number("row") >= 2 { 2 } else { 0 },
        "points" => 3 * won + lost + tied,
        "streaks" => 3 * number("streaks"),
        "passage" => word.split(':').any(|w| w == "passage").into(),
        _ => 0,
    }
}

/// What `event` adds to the objectives of `content`, as (objective slot, amount); 0: its count starts again.
#[cfg(test)]
pub fn counts(content: u16, event: Event, at: &[&ActivityRow]) -> Vec<(usize, u32)> {
    count_equipped(content, event, at, &Loadout::default())
}

pub(super) fn count_equipped(content: u16, event: Event, at: &[&ActivityRow], gear: &Loadout) -> Vec<(usize, u32)> {
    let Some(objectives) = super::bounties::objectives(content) else { return Vec::new() };
    if matches!(event, Event::Medal("died")) {
        return objectives.iter().enumerate().filter(|(_, o)| rules().iter().any(|r| r.life && r.objective == o.0)).map(|(slot, _)| (slot, 0)).collect();
    }
    objectives.iter().enumerate()
        .map(|(slot, (o, _))| (slot, rules().iter().filter(|r| r.objective == *o).map(|r| r.with_loadout(event, at, gear)).sum()))
        .filter(|c| c.1 > 0)
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn at(name: &str) -> &'static ActivityRow {
        tables().activities.values().find(|a| a.name == name || a.type_name == name).unwrap_or_else(|| panic!("{name}"))
    }

    /// The Trials' words, beside main's `rounds=N` and `fireteam`.
    #[test]
    fn a_trials_match_counts_what_its_bounties_ask_for() {
        let word = "crucible:won:place=1:rounds=5:fireteam:teamkills=15:revives=2:wlt=5-3-1:row=3:streaks=2:trials=9-1:complete:passage";
        for (what, n) in [("won=5", 5), ("fireteam", 15), ("revives", 2), ("row=2", 2), ("points", 19), ("streaks", 6), ("passage", 1)] {
            assert_eq!(of_trials(word, what), n, "{what}");
            assert_eq!(of_trials("crucible:won:rounds=5:teamkills=15:revives=2", what), 0, "{what}: no card");
        }
        let trials_rules = rules().iter().filter(|r| r.event.starts_with("trials:"));
        assert!(trials_rules.into_iter().all(|r| of_trials(word, &r.event[7..]) > 0));
    }

    #[test]
    fn elemental_kills_use_only_the_reported_slot_and_super_counts_once() {
        let weapons = Loadout([Some("solar"), Some("void"), Some("arc")], Some("solar"), vec![], None);
        let credit = |id, of: &[u32]| rules().iter().find(|r| r.objective == id).unwrap()
            .with_loadout(Event::Kills(&[Kills { count: 2, of: of.to_vec(), playlist: 0 }]), &[], &weapons);
        for (id, slot) in [(467655704, 2512), (656253640, 678), (1970485255, 3067)] {
            assert_eq!(credit(id, &[slot]), 2);
            for facts in [&[2512, 678][..], &[993, slot], &[3571, slot], &[]] {
                assert_eq!(credit(id, facts), 0);
            }
        }
        assert_eq!(credit(2890863984, &[993]), 2);
        assert_eq!(credit(2890863984, &[3571]), 2);
        assert_eq!(credit(2890863984, &[428, 1320]), 2, "a throwing knife");
        assert_eq!(credit(2890863984, &[1320]), 0);
        assert_eq!(credit(92665560, &[993]), 0);
        assert_eq!(credit(3656967769, &[3067]), 0);
        for id in [45298721, 1977459221] {
            assert_eq!(credit(id, &[993, 1423]), 2);
            assert_eq!(credit(id, &[3571]), 0);
        }
        // In the Crucible: The Portable Sun (solar grenades), Erupting Void (void ones), Feast Upon the Light (any void damage).
        let of = |id, of: &[u32], playlist| rules().iter().find(|r| r.objective == id).unwrap()
            .with_loadout(Event::Kills(&[Kills { count: 1, of: of.to_vec(), playlist }]), &[], &weapons);
        assert_eq!([of(943899224, &[124], 1), of(943899224, &[124], 0), of(943899224, &[993], 1), of(2674293911, &[124], 1)], [1, 0, 0, 0]);
        assert_eq!([of(2264201639, &[678], 1), of(2264201639, &[678], 0), of(2264201639, &[2512], 1)], [1, 0, 0]);
        assert_eq!(of(2392690548, &[124], 1), 0, "no `+guardian`: not in the Crucible");
        assert_eq!([0, 1, 2].map(|step| damage(7269682, 4, step)), [Some("void"), Some("solar"), Some("arc")]);
    }

    #[test]
    fn actual_weapon_grid_steps_and_equipment_changes_select_the_damage() {
        use crate::investment::snapshot::{element, tests::{snapshot, with_instance, equip}};
        let mut s = snapshot();
        let sniper = crate::content::item_index(2_203_146_286).unwrap();
        with_instance(&mut s, sniper, 401, vec![0; element::BYTES]);
        equip(&mut s, 7, 401);
        for (state, kind) in [(1, "void"), (2, "solar"), (3, "arc")] {
            s.elements.get_mut(&401).unwrap()[element::NODE_STATES + 5] = state;
            let gear = Loadout::equipped(&s);
            assert!(gear.matches(&[678], "weapon", kind));
            assert!(!gear.matches(&[2512], "weapon", kind));
        }
        equip(&mut s, 7, 0);
        assert!(!Loadout::equipped(&s).matches(&[678], "weapon", "arc"));
    }

    /// In Pursuit of Light's three ranks (8522, 8524, 8526): each from its rank on, whatever was earned.
    #[test]
    fn the_iron_banners_ranks_end_their_steps() {
        let of = |name, rank| items(Event::Reputation(name, 50, rank), "Control");
        let steps = |rank| [8522, 8524, 8526].map(|c| of("faction_event_iron_banner", rank).contains(&c));
        assert_eq!([0, 1, 2, 3, 5].map(steps), [[false; 3], [true, false, false], [true, false, false], [true, true, false], [true; 3]]);
        assert!(!of("faction_pvp", 5).contains(&8522));
    }

    #[test]
    fn medals_and_orbs_count_where_their_bounty_says() {
        // 7778 Strike Elite, 7770 Queen's Grace
        let of = |name, place| items(Event::Medal(name), place).len();
        assert!(of("primary_spree", "SIVA Crisis") > 0 && of("primary_spree", "Vanguard Legacy") == 0);
        let elite = |name| items(Event::Medal(name), "Vanguard Legacy").contains(&7778);
        assert!(elite("gold_tier") && elite("bronze_tier") && !elite("orb"));
        // Every Orb of one blow, not one a blow (two testers, 2 January 2027); the Challenges ask for all seven.
        let orbs = |word, objective: u32| rules().iter().filter(|r| r.objective == objective).map(|r| r.adds(Event::Medal(word), &[at("Strike")])).sum::<u32>();
        assert_eq!(["orb", "orb:1", "orb:6", "orb:7"].map(|w| [orbs(w, 896_280_169), orbs(w, 3_694_392_391), orbs(w, 3_043_902_654)]), [[1, 0, 0], [1, 0, 0], [6, 0, 0], [7, 1, 1]]);
        assert!(items(Event::Medal("orb"), "SIVA Crisis").contains(&7770) && !items(Event::Medal("orb"), "Clash").contains(&7770));
    }

/// 7822, "Complete a Bounty" of the quest Bounty Hunter, counts what Xander 99-40 (vendor 7) sells and nothing else.
    #[test]
    fn a_bounty_of_xanders_moves_his_quest() {
        let sold = |vendor| move |c: &&u16| super::super::packages::sales().iter().any(|(at, s)| at.0 == vendor && s.item == **c);
        let (his, others): (Vec<&u16>, Vec<&u16>) = tables().bounties.keys().filter(|c| **c != 7822).partition(sold(7));
        assert!(his.len() > 100 && !others.is_empty(), "{} {}", his.len(), others.len());
        assert!(his.iter().all(|c| items(Event::TurnIn(**c), "Clash").contains(&7822)));
        assert!(others.iter().all(|c| !items(Event::TurnIn(**c), "Clash").contains(&7822)));
    }

        fn items(event: Event, place: &str) -> Vec<u16> {
        let mut v: Vec<u16> = tables().bounties.keys().copied().filter(|c| !counts(*c, event, &[at(place)]).is_empty()).collect();
        v.sort_unstable();
        v
    }

    /// The goals of one life, of a fireteam, and of what a match says at its end.
    #[test]
    fn what_has_to_be_done_together_or_in_one_life_counts() {
        let adds = |event: Event, place: &str, objective: u32| rules().iter().filter(|r| r.objective == objective).map(|r| r.adds(event, &[at(place)])).sum::<u32>();
        // A Kell's Hand and Deathless start again with a death, in any place; what has no life in it does not.
        for bounty in [7618, 7617, 8062] {
            assert_eq!(counts(bounty, Event::Medal("died"), &[]), [(0, 0)], "{bounty}");
        }
        assert!(counts(7473, Event::Medal("died"), &[at("Clash")]).is_empty());
        assert_eq!([adds(Event::Xp(450), "Clash", 2_301_503_792), adds(Event::Xp(450), "Clash", 3_908_202_480), adds(Event::Xp(450), "Patrol the Dreadnaught", 3_908_202_480)], [450, 0, 450]);
        // Precision in Tandem and Master of Arms (3868: precision, 3056: an Auto Rifle); a medal that only starts alike is neither.
        assert_eq!([adds(Event::Medal("fireteam_kill:3868"), "Clash", 3_234_527_652), adds(Event::Medal("fireteam_kill:3056"), "Clash", 3_234_527_652), adds(Event::Medal("fireteam_kill:"), "Clash", 1_369_404_192)], [1, 0, 1]);
        assert_eq!([adds(Event::Medal("team_kill:3056"), "Crimson Doubles", 1_673_133_632), adds(Event::Medal("team_kill:3056"), "Clash", 1_673_133_632), adds(Event::Medal("fireteam_kill:3056"), "Crimson Doubles", 1_673_133_632)], [1, 0, 0]);
        // Teamwork and Valor's Reward are Trials bounties; Control completed the first (a tester's report, 2 January 2027).
        let mates = |place: &str, o| adds(Event::Kills(&[Kills { count: 1, of: vec![100_011], playlist: at(place).hash }]), place, o);
        for place in ["Control", "Trials of Osiris"] {
            let n = u32::from(place == "Trials of Osiris");
            assert_eq!([mates(place, 3_126_445_716), mates(place, 4_162_745_874), adds(Event::Medal("fireteam_kill:"), place, 991_286_204)], [n; 3], "{place}");
        }
        // Healthy Balance, Rampage, Reliable Hardware, Most Valuable, Exemplary, Iron Marathon, Day of Victory.
        let word = Event::Match("crucible:won:ib:place=2:fireteam:kills=15:deaths=7:primary=9:best=1:podium=2:wlt=5-2-1");
        let goals = [387_074_128, 2_305_279_806, 3_842_943_470, 420_059_572, 2_955_306_428, 3_206_030_952];
        assert_eq!(goals.map(|o| adds(word, "Clash", o)), [1, 15, 1, 1, 1, 10]);
        assert_eq!(goals.map(|o| adds(Event::Match("crucible:lost:place=2:kills=14:deaths=8:primary=9:best=2:podium=1"), "Clash", o)), [0; 6]);
        assert_eq!(adds(word, "Crimson Doubles", 2_154_791_084), 28);
        // Iron Light: a grenade 2, a Super 5, in the Iron Banner alone.
        let light = |of: u32, place: &str| adds(Event::Kills(&[Kills { count: 1, of: vec![of], playlist: at(place).hash }]), place, 3_244_986_396);
        assert_eq!([light(124, "Iron Banner Clash"), light(1423, "Iron Banner Clash"), light(124, "Clash")], [2, 5, 0]);
        // Public Works takes gold alone; Essential Elements any planet's material, the Dreadnaught's task its own.
        assert_eq!([adds(Event::Public(true), "Patrol the Moon", 2_281_942_634), adds(Event::Public(false), "Patrol the Moon", 2_281_942_634)], [1, 0]);
        let stacks = Event::Gathered(&[(2_254_123_540, 3), (3_159_615_086, 40)]);
        assert_eq!([adds(stacks, "Patrol the Moon", 2_634_200_877), adds(stacks, "Patrol the Moon", 1_496_621_301)], [3, 0]);
    }

    #[test]
    fn every_listed_objective_is_one_a_bounty_or_quest_step_has_and_every_place_exists() {
        assert!(rules().len() > 40);
        for r in rules() {
            assert!(tables().bounties.values().map(|b| &b.objectives).chain(tables().field_tests.values()).chain([crate::investment::elders::objectives()]).flatten().any(|o| o.0 == r.objective), "{}", r.objective);
            assert_eq!(rules().iter().filter(|o| o.objective == r.objective && o.event == r.event).count(), 1, "{} is listed twice", r.objective);
            assert!(r.worn.is_none_or(|w| include_str!("../../data/social/worn.tsv").contains(&format!("\n{w}\t"))), "{:?}", r.worn);
            if r.event == "arena" {
                let known = |p: &&str| p.split(':').all(|w| ["court", "1", "2", "3"].contains(&w));
                assert!(r.places.iter().all(known), "{:?}", r.places);
                continue;
            }
            let shared = ["fireteam_kill", "team_kill"].iter().find_map(|w| r.event.strip_prefix(w)).map(|a| a.trim_start_matches(':'));
            let asked = shared.or_else(|| r.event.strip_prefix("kill:")).map(|k| each_kill(k).0);
            assert!(["best", "fireteam:best", "fireteam:podium", "balance", "kills:15", "win+primary:9", "match:3", "ib", "rounds=5", "xp", "gather", "gather:3164836592", "chest", "event:gold", "points", "points:run"].contains(&r.event)
                || asked == Some("")
                || ["kill", "patrol", "finish", "win", "match", "trials", "played", "assists", "rounds", "event", "fireteam", "fireteam:win"].contains(&r.event)
                || r.event == "trials/ib" || r.event.strip_prefix("reputation:").or_else(|| r.event.strip_prefix("rank:")?.split('=').next()).is_some_and(|n| include_str!("../rewards/tables/progressions.tsv").contains(n)) || r.event.strip_prefix("turnin:vendor=").is_some_and(|v| v.parse::<u8>().is_ok()) || r.event.starts_with("trials:") || r.event.starts_with("encounter:") || r.event.starts_with("medal:") || ["place:", "top:", "score:", "win:", "turnin:", "played="].iter().any(|p| r.event.strip_prefix(p).is_some_and(|n| n.parse::<u32>().is_ok()))
                || matches!(r.event, "ability:solar" | "ability:void" | "ability:solar+guardian" | "ability:void+guardian" | "ability:arc" | "weapon:arc" | "weapon:solar" | "weapon:void" | "damage:arc+fallen" | "damage:arc" | "damage:solar" | "damage:void" | "damage:void+guardian")
                || ["arc", "solar", "void"].iter().any(|e| r.event == format!("ability:{e}+grenade+guardian"))
                || asked.is_some_and(|k| k == "guardian" || k.trim_start_matches("guardian+").split(['+', '/']).all(|w| kinds().values().flatten().any(|x| *x == w) || MATCH_FACTS.iter().any(|f| f.1 == w))), "{}", r.event);
            for p in r.places.iter().filter(|p| **p != "*") {
                assert!(tables().activities.values().any(|a| a.name == *p || a.type_name == *p || p.parse() == Ok(a.destination) || *p == format!("#{}", a.index)), "{p}");
            }
        }
    }

    #[test]
    fn what_has_to_be_worn_and_who_has_to_be_there_counts_only_then() {
        let of = |objective: u32| rules().iter().find(|r| r.objective == objective).unwrap();
        let gear = |items: &[u32], there: fn() -> bool| Loadout([None; 3], None, items.to_vec(), Some(there));
        let kill = [Kills { count: 2, of: vec![], playlist: 0 }];
        let adds = |items: &[u32]| of(1_362_750_270).with_loadout(Event::Kills(&kill), &[], &gear(items, || false));
        // Dead Orbit's shader, emblem and class item.
        let all = [3_060_686_468, 2_267_965_728, 142_001_566];
        assert_eq!([adds(&all), adds(&all[..2]), adds(&[])], [2, 0, 0]);
        let patrol = |there| of(2_513_696_405).with_loadout(Event::Patrol, &[], &gear(&[], there));
        assert_eq!([patrol(|| true), patrol(|| false)], [1, 0]);
        assert_eq!(of(2_513_696_405).adds(Event::Patrol, &[]), 0);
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
    fn a_victory_in_the_court_counts_by_its_tier() {
        let of = |hash: u32, won: &str| counts(crate::content::item_index(hash).unwrap(), Event::Arena(won), &[]);
        // Depose the Court: six of the first tier, three of the second, one of the third.
        assert_eq!(["court:1", "court:2", "court:3"].map(|w| of(2_567_161_436, w)), [vec![(0, 1)], vec![(1, 1)], vec![(2, 1)]]);
        assert_eq!(of(3_941_926_232, "court:2"), [(0, 1)], "Court Breaker: any of them");
        assert!(of(3_386_427_469, "court:2").is_empty() && of(3_386_427_469, "court:3") == [(0, 1)], "Call Out Their Mightiest");
    }

    #[test]
    fn kills_and_patrols_count_where_they_were_made() {
        let three = [Kills { count: 3, of: vec![], playlist: 0 }];
        let (mut mars, mut moon) = (items(Event::Kills(&three), "Blood in the Garden"), items(Event::Kills(&three), "Patrol the Moon"));
        let anywhere = |c: &u16| ![7623, 7659, 7772].contains(c); // Fast Striker and Queen's Champion take any enemy anywhere
        mars.retain(anywhere);
        moon.retain(anywhere);
        assert!(!mars.is_empty() && !moon.is_empty() && !mars.iter().any(|c| moon.contains(c)), "{mars:?} {moon:?}");
        assert_eq!(counts(mars[0], Event::Kills(&three), &[at("Blood in the Garden")]), [(0, 3)]);
        assert!(!items(Event::Patrol, "Patrol the Moon").is_empty());
        // Scattered Pack: four Shiplinks from each Vandal on Venus.
        let vandal = [Kills { count: 2, of: vec![812, 2920], playlist: 0 }];
        assert_eq!(counts(8240, Event::Kills(&vandal), &[at("Patrol Venus")]), [(0, 8)]);
        assert!(counts(8240, Event::Kills(&three), &[at("Patrol Venus")]).is_empty() && counts(8240, Event::Kills(&vandal), &[at("Patrol the Moon")]).is_empty());
        // And twenty of a Fallen chest there; the Reconnaissance bounties take any chest and node of their place.
        let gathers = |content: u16, word, place| counts(content, Event::Medal(word), &[at(place)]);
        assert_eq!(gathers(8240, "chest_fallen", "Patrol Venus"), [(0, 20)]);
        assert!(gathers(8240, "chest", "Patrol Venus").is_empty() && gathers(8240, "chest_fallen", "Patrol the Moon").is_empty());
        let recon = crate::content::item_index(4_085_991_205).unwrap();
        assert!(["chest", "chest_fallen", "node"].iter().all(|w| gathers(recon, w, "Patrol Venus") == [(0, 1)] && gathers(recon, w, "Patrol the Moon").is_empty()));
        assert!(counts(mars[0], Event::Kills(&three), &[]).is_empty(), "nowhere known: not counted");
    }

    #[test]
    fn a_race_counts_on_what_asks_for_it_and_only_where_it_asks() {
        let of = |race| [Kills { count: 2, of: vec![734, race], playlist: 0 }, Kills { count: 1, of: vec![734], playlist: 0 }];
        let (hive, fallen) = (of(2414), of(3856));
        let adds = |k: &[Kills], place: &str, objective: u32| rules().iter().find(|r| r.objective == objective).unwrap().adds(Event::Kills(k), &[at(place)]);
        // Hive Hunting, Eliksni Hunting, Thin the Pack (the Moon).
        assert_eq!([adds(&hive, "Patrol the Moon", 3_187_300_247), adds(&fallen, "Patrol the Moon", 3_187_300_247)], [2, 0]);
        assert_eq!([adds(&fallen, "Blood in the Garden", 3_328_171_211), adds(&hive, "Blood in the Garden", 3_328_171_211)], [2, 0]);
        assert_eq!([adds(&fallen, "Patrol the Moon", 3_240_413_255), adds(&fallen, "Blood in the Garden", 3_240_413_255)], [2, 0]);
    }

    #[test]
    fn a_match_counts_by_what_the_player_did_in_it_and_a_guardian_is_no_enemy() {
        let adds = |event: Event, objective: u32| rules().iter().find(|r| r.objective == objective).unwrap().adds(event, &[at("Clash")]);
        let word = Event::Match("crucible:won:place=3:top=2:score=1600:assists=4:rounds=2");
        // Top 3 Finish, Highest Score, Match with 1500 Points, Win with 2500 Points, Assists, a win in Clash and in Rift, Top 3 of the team (Clash), As a Team.
        assert_eq!([3_158_882_058, 524_059_418, 3_763_281_728, 3_092_808_990, 3_471_761_478, 3_870_382_018, 238_834_486, 2_008_423_102, 626_564_726].map(|o| adds(word, o)), [1, 0, 1, 0, 4, 1, 0, 1, 0]);
        assert_eq!(adds(Event::Match("crucible:won"), 3_158_882_058), 0, "no place, no Top 3");
        // Kills, Grenade Kills and Hand Cannon Kills of Guardians; Grenade Kills of enemies.
        // Lucky Number Seven and Hard to Kill (both Clash).
        let of = |of: &[u32], place: &str| [3_489_581_682, 821_067_872, 1_333_600_317, 1_524_518_890, 2_593_822_557]
            .map(|o| adds(Event::Kills(&[Kills { count: 1, of: of.to_vec(), playlist: if place.is_empty() { 0 } else { at(place).hash } }]), o));
        assert_eq!([of(&[124], "Clash"), of(&[653, 100_005], "Clash"), of(&[653, 100_005], "Rumble"), of(&[2389, 3571], ""), of(&[], "")],
            [[1, 1, 0, 0, 0], [1, 0, 1, 1, 0], [0, 0, 1, 0, 0], [0, 0, 0, 0, 1], [0; 5]]);
    }

    /// Kill reports of hosted sessions, each as the client sent it.
    #[test]
    fn a_kill_counts_on_what_it_was_made_with_and_for_the_enemys_rank() {
        let adds = |of: &[u32], place: &str, objective: u32| {
            rules().iter().find(|r| r.objective == objective).unwrap().adds(Event::Kills(&[Kills { count: 1, of: of.to_vec(), playlist: 0 }]), &[at(place)])
        };
        // A Fallen Major, and a Dreg.
        let (major, dreg) = ([2389, 2793, 3856, 1846, 2920, 1864, 3072, 3336, 604, 970, 2601, 812], [2389, 3246, 3856, 1220, 1864, 3336, 3020, 812]);
        // House Breaking, Most Wanted, Elite Breaker (Cabal).
        assert_eq!([1_084_151_387, 3_727_708_725, 1_900_152_550].map(|o| adds(&major, "Patrol the Moon", o)), [1, 1, 0]);
        assert_eq!([1_084_151_387, 3_727_708_725, 1_900_152_550].map(|o| adds(&dreg, "Patrol the Moon", o)), [0, 0, 0]);
        // Quick Drops, Primary Precision, Exploding Light, Slay Enemies (grenade or melee).
        let of = |of: &[u32]| [4_167_680_434, 221_270_182, 2_593_822_557, 2_675_483_026].map(|o| adds(of, "Patrol the Moon", o));
        assert_eq!([of(&[2389, 2512, 3868]), of(&[2389, 2512]), of(&[2389, 3571]), of(&[2389, 1320])], [[1, 1, 0, 0], [0; 4], [0, 0, 1, 1], [0, 0, 0, 1]]);
        // Dreadnaught Pugilist: Taken, by melee, on the Dreadnaught.
        assert_eq!([adds(&[3227, 1320], "Patrol the Dreadnaught", 2_973_183_388), adds(&[3227, 1320], "Patrol the Moon", 2_973_183_388), adds(&[2414, 1320], "Patrol the Dreadnaught", 2_973_183_388)], [1, 0, 0]);
    }
}
