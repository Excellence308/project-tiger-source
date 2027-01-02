// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! What a vendor takes in its conversation for a reward: the charged Exotic weapons of the first year's bounties, the Elder
//! Cipher, the Cult Ghost, and the three cores of Wrath of the Machine.
//!
//! The interactions, their flags and the sales behind them are the vendors' own definitions (56578). That a flag is on while
//! the item is held is ours: no record of the flags, and nothing else in the game sets them. Not seen in the game yet.
//!
//! Where they come from: the cores from Wrath's own chests (`raids.json`), the Cult Ghost from the heroic Paradox
//! (`mission-items.tsv`), the Elder Cipher from Variks' large chest (`rewards/prison_chest.rs`). The five bounties of the first
//! year come from nowhere: the final build has only their last step left, so only a Guardian who holds one is served.

use std::ops::RangeInclusive;

use super::snapshot::{Snapshot, EMPTY, PROFILE_SLOTS};
use super::{Refusal, Status};

struct HandIn {
    vendor: u8,
    interaction: i16,
    flag: u16,
    /// Any one of them is taken: the bounties have one version for each way their weapon is rolled.
    items: RangeInclusive<u16>,
    sales: RangeInclusive<u16>,
}

const fn hand_in(vendor: u8, interaction: i16, flag: u16, items: RangeInclusive<u16>, sales: RangeInclusive<u16>) -> HandIn {
    HandIn { vendor, interaction, flag, items, sales }
}

const HAND_INS: [HandIn; 10] = [
    hand_in(11, 1, 4707, 1421..=1429, 145..=153), // Ikora Rey: Invective
    hand_in(25, 5, 4706, 1412..=1420, 274..=282), // the Gunsmith: Bad Juju
    hand_in(25, 6, 4703, 1388..=1395, 261..=268), // Pocket Infinity
    hand_in(25, 7, 4705, 1407..=1411, 269..=273), // Super Good Advice
    hand_in(29, 0, 4704, 1396..=1403, 26..=33),   // the Speaker: Thorn
    hand_in(38, 7, 4791, 4396..=4396, 3..=5),     // Variks, the Elder Cipher: one of three, the player's choice
    hand_in(14, 2, 4817, 4598..=4598, 97..=97),   // Lakshmi-2: the Cult Ghost
    hand_in(120, 9, 6044, 6187..=6187, 19..=19),  // Shiro-4: Siege Engine Tech
    hand_in(121, 10, 6045, 6188..=6188, 170..=170), // Tyra Karn: Vosik Core
    hand_in(122, 3, 6046, 6186..=6186, 17..=17),  // Lord Saladin: Aksis Core
];

/// What the character with this profile holds.
pub(crate) fn held(profile: &[u8]) -> Vec<u16> {
    let s = Snapshot { profile: profile.to_vec(), ..Default::default() };
    (0..PROFILE_SLOTS).map(|n| s.profile_slot(n).0).filter(|c| *c != EMPTY).collect()
}

/// The interaction at each Iron Lord's statue in the Iron Temple (`temple.rs` of the activity host): the flag its definition asks
/// for, and the quest Still Among Us it is for.
const STATUES: [(u16, u16); 8] = [
    (6247, 8508), // Timur
    (6248, 8512), // Perun
    (6249, 8500), // Gheleon
    (6250, 8498), // Radegast
    (6251, 8510), // Skorri
    (6252, 8502), // Jolder
    (6253, 8506), // Felwinter
    (6254, 8504), // Silimar
];

/// The flags of what the character with this profile holds.
pub(crate) fn flags(profile: &[u8]) -> Vec<u16> {
    let held = held(profile);
    let statues = STATUES.iter().filter(|s| held.contains(&s.1)).map(|s| s.0);
    HAND_INS.iter().filter(|h| held.iter().any(|c| h.items.contains(c))).map(|h| h.flag).chain(statues).collect()
}

/// The sale an answer hands something in for: the one it names, or the first when it names none. `None`: no hand-in.
pub(super) fn sale_of(vendor: u8, interaction: i16, reply: i16, sale: i32) -> Option<u16> {
    let h = HAND_INS.iter().find(|h| h.vendor == vendor && h.interaction == interaction && reply == 0)?;
    if sale == -1 { Some(*h.sales.start()) } else { u16::try_from(sale).ok().filter(|n| h.sales.contains(n)) }
}

/// Take what the sale asks for.
pub(super) fn take(s: &mut Snapshot, vendor: u8, sale: u16) -> Result<u16, Refusal> {
    let h = HAND_INS.iter().find(|h| h.vendor == vendor && h.sales.contains(&sale))
        .ok_or_else(|| Refusal::new(Status::Invalid, format!("vendor {vendor} sale {sale} takes nothing")))?;
    for content in h.items.clone() {
        if let Some(&one) = s.instances_of(content).first() {
            s.remove_instance(one).map_err(|e| Refusal::new(Status::NoFunds, e))?;
        } else if s.take(content, 1).is_err() {
            continue;
        }
        return Ok(content);
    }
    Err(Refusal::new(Status::NoFunds, format!("vendor {vendor} sale {sale}: nothing to hand in")))
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::investment::packages::{interact, sales};
    use crate::investment::snapshot::tests::snapshot;
    const T: [u8; crate::investment::snapshot::element::BYTES] = [0; crate::investment::snapshot::element::BYTES];

    /// Every statue's flag is on with its own quest alone, whose objective that statue counts.
    #[test]
    fn a_statue_answers_while_its_quest_is_held() {
        use super::super::counts;
        let words = ["timur", "perun", "gheleon", "radegast", "skorri", "jolder", "felwinter", "silimar"].map(|l| format!("statue_{l}"));
        for ((flag, quest), word) in STATUES.into_iter().zip(&words) {
            let mut s = snapshot();
            s.minted = vec![0xD100_0000_0000_0901];
            s.give_instance(quest, T.to_vec()).unwrap();
            assert_eq!(flags(&s.profile), [flag], "{quest}");
            for w in &words {
                let adds = counts::counts(quest, counts::Event::Medal(w), &[]);
                assert_eq!(adds == [(0, 1)], w == word, "{quest} {w}: {adds:?}");
            }
        }
    }

    /// Every row against the vendors' own sales, then handed in: taken once, paid once.
    #[test]
    fn every_hand_in_is_taken_once_and_pays() {
        for h in &HAND_INS {
            for sale in h.sales.clone() {
                let row = &sales()[&(h.vendor, sale)];
                assert!(row.costs.iter().all(|c| h.items.contains(&c.0) && c.1 == 1), "{} {sale}: {:?}", h.vendor, row.costs);
            }
            for item in h.items.clone() {
                let mut s = snapshot();
                s.minted = vec![0xD100_0000_0000_0901, 0xD100_0000_0000_0902];
                assert!(!flags(&s.profile).contains(&h.flag));
                if crate::tables::tables().items[&item].instanced() {
                    s.give_instance(item, T.to_vec()).unwrap();
                } else {
                    s.give(item, 1, 10).unwrap();
                }
                assert!(flags(&s.profile).contains(&h.flag), "{item}");
                let sale = *h.sales.end();
                let row = &sales()[&(h.vendor, sale)];
                let glimmer = s.quantity(869);
                let what = interact(&mut s, h.vendor as i8, h.interaction, 0, sale.into(), &T).unwrap_or_else(|e| panic!("{item}: {}", e.why));
                assert!(!flags(&s.profile).contains(&h.flag), "{what}");
                if row.item == 869 {
                    assert_eq!(s.quantity(869), glimmer + 3000, "{what}");
                } else if row.instanced {
                    assert_eq!(s.instances_of(row.item).len(), 1, "{what}");
                }
                let after = s.clone();
                assert!(interact(&mut s, h.vendor as i8, h.interaction, 0, sale.into(), &T).is_err(), "{item}: once");
                assert_eq!(s, after);
            }
        }
    }
}
