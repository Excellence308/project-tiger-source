// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Enemy drops (`D1_ENEMY_DROPS`): what one kill leaves, and its pending-loot record in the killer's
//! profile object. The client draws the item of a record where the enemy of the record's kill report
//! died, and claims it (601, source kind 5) when the Guardian walks onto it.

use d1_loadout::model::{Slot, Tier};

use super::{engrams::engram_for, loot::LOW_LEVEL_MAX, placeholders as ph, Rng};

/// The record's source kind of a kill's drop.
pub const SOURCE_KIND: u8 = 5;

// Source of the table: notes/ps4-56578-blockers-2026-10-26.md ("Pending loot lives in the profile at +0x3E98":
// 64 x 56-byte slots). Source kind 5, the kill report's serial as key and the word that counts up from +0x3E90
// were seen in captured live sessions of build 51539 (68 records after 58 kills); 56578 kill reports have the
// serial at the same place.
/// 56578 profile object: the next record's word (u32), then the records.
const COUNTER: usize = 0x3E90;
const RECORDS: usize = 0x3E98;
/// One record: `+0x00` i16 content index (-1 empty), `+0x04` u32 quantity, `+0x08` u8 source kind,
/// `+0x10` u32 key (the kill report's serial), `+0x18` u64 id (the killer), `+0x20` u32 word.
const RECORD: usize = 56;
const COUNT: usize = 64;

fn records(obj: &mut [u8]) -> Option<std::slice::ChunksExactMut<'_, u8>> {
    Some(obj.get_mut(RECORDS..RECORDS + COUNT * RECORD)?.chunks_exact_mut(RECORD))
}

/// Kind 0 covers the all-zero records a stored object may hold.
fn free(r: &[u8]) -> bool {
    r[8] == 0 || r[..2] == [0xFF, 0xFF]
}

fn empty(r: &mut [u8]) {
    r.fill(0);
    r[..2].fill(0xFF);
}

/// Leave a record for the kill `serial` by `id`; its word, or `None` when that kill has one already (reported
/// twice), all are taken or the object is too short.
// shortcut: a full table drops nothing until the next sign-on clears it; evict the oldest if 64 unclaimed drops happen in play.
pub fn add(obj: &mut [u8], content: u16, serial: u32, id: u64) -> Option<u32> {
    let word = u32::from_le_bytes(obj.get(COUNTER..COUNTER + 4)?.try_into().unwrap());
    let same = |r: &[u8]| !free(r) && r[8] == SOURCE_KIND && r[0x10..0x14] == serial.to_le_bytes() && r[0x18..0x20] == id.to_le_bytes();
    if records(obj)?.any(|r| same(r)) {
        return None;
    }
    records(obj)?.filter(|r| free(r)).for_each(empty);
    let r = records(obj)?.find(|r| free(r))?;
    r[..2].copy_from_slice(&content.to_le_bytes());
    r[4..8].copy_from_slice(&1u32.to_le_bytes());
    r[8] = SOURCE_KIND;
    r[0x10..0x14].copy_from_slice(&serial.to_le_bytes());
    r[0x18..0x20].copy_from_slice(&id.to_le_bytes());
    r[0x20..0x24].copy_from_slice(&word.to_le_bytes());
    obj[COUNTER..COUNTER + 4].copy_from_slice(&word.wrapping_add(1).to_le_bytes());
    Some(word)
}

/// Empty the record a claim names; its content index.
pub fn take(obj: &mut [u8], serial: u32, id: u64, word: u32) -> Option<u16> {
    let r = records(obj)?.find(|r| {
        !free(r)
            && r[8] == SOURCE_KIND
            && r[0x10..0x14] == serial.to_le_bytes()
            && r[0x18..0x20] == id.to_le_bytes()
            && r[0x20..0x24] == word.to_le_bytes()
    })?;
    let content = u16::from_le_bytes([r[0], r[1]]);
    empty(r);
    Some(content)
}

/// Remove every kill's drop (the counter stays); true when there was one.
pub fn clear(obj: &mut [u8]) -> bool {
    let mut any = false;
    for r in records(obj).into_iter().flatten().filter(|r| !free(r) && r[8] == SOURCE_KIND) {
        empty(r);
        any = true;
    }
    any
}

/// An engram of `tier` for one of the eight gear slots.
pub fn engram(rng: &mut Rng, tier: Tier) -> Option<u32> {
    let slots = [Slot::Primary, Slot::Special, Slot::Heavy, Slot::Head, Slot::Arms, Slot::Chest, Slot::Legs, Slot::ClassItem];
    engram_for(tier, rng.pick(&slots)?.bucket_hash())
}

/// What one kill of a Guardian at `level` drops (the counts in [`ph::KILL_DROP_OF`]).
pub fn roll(rng: &mut Rng, level: u32) -> Option<u32> {
    let n = rng.range(0, ph::KILL_DROP_OF - 1);
    let tier = match n {
        n if n >= ph::KILL_DROP_LEGENDARY + ph::KILL_DROP_RARE => return None,
        _ if level <= LOW_LEVEL_MAX => Tier::Uncommon,
        n if n < ph::KILL_DROP_LEGENDARY => Tier::Legendary,
        _ => Tier::Rare,
    };
    engram(rng, tier)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::rewards::tables::tables;

    const BYTES: usize = 29_560;

    fn object() -> Vec<u8> {
        vec![0; BYTES]
    }

    fn record(o: &[u8], i: usize) -> &[u8] {
        &o[RECORDS + i * RECORD..][..RECORD]
    }

    #[test]
    fn a_record_is_added_claimed_once_and_cleared() {
        // As a stored object may come: every record all zero.
        let mut o = object();
        assert_eq!(add(&mut o, 0x1234, 0x8000_00AB, 0xD100_0000_0000_0201), Some(0));
        assert_eq!(add(&mut o, 7, 0x8000_00AB, 0xD100_0000_0000_0201), None, "the same kill reported twice");
        assert_eq!(add(&mut o, 7, 0x8000_00AC, 0xD100_0000_0000_0201), Some(1), "two records, two words");
        let mut want = [0u8; RECORD];
        want[..2].copy_from_slice(&[0x34, 0x12]);
        want[4] = 1;
        want[8] = 5;
        want[0x10..0x14].copy_from_slice(&[0xAB, 0, 0, 0x80]);
        want[0x18..0x20].copy_from_slice(&0xD100_0000_0000_0201u64.to_le_bytes());
        assert_eq!(record(&o, 0), want);
        assert_eq!(record(&o, 2)[..3], [0xFF, 0xFF, 0], "the other free records are emptied");
        assert_eq!(o[COUNTER..COUNTER + 4], 2u32.to_le_bytes());

        assert_eq!(take(&mut o, 0x8000_00AC, 0xD100_0000_0000_0201, 9), None, "a wrong word");
        assert_eq!(take(&mut o, 0x8000_00AC, 0xD100_0000_0000_0201, 1), Some(7));
        assert_eq!(take(&mut o, 0x8000_00AC, 0xD100_0000_0000_0201, 1), None, "only once");
        assert_eq!(record(&o, 1)[..3], [0xFF, 0xFF, 0]);
        assert_eq!(o[COUNTER..COUNTER + 4], 2u32.to_le_bytes(), "the counter stays");

        // Another source's record (a world drop, kind 3) is neither claimed nor cleared.
        o[RECORDS + 5 * RECORD..][..2].copy_from_slice(&[1, 0]);
        o[RECORDS + 5 * RECORD + 8] = 3;
        assert!(clear(&mut o));
        assert!(!clear(&mut o));
        assert_eq!(record(&o, 0)[..3], [0xFF, 0xFF, 0]);
        assert_eq!(record(&o, 5)[8], 3);
    }

    #[test]
    fn a_full_table_or_a_short_object_takes_nothing() {
        let mut o = object();
        for i in 0..COUNT as u32 {
            assert_eq!(add(&mut o, 1, i, 2), Some(i));
        }
        assert_eq!(add(&mut o, 1, 64, 2), None);
        assert_eq!(add(&mut vec![0; RECORDS + 10], 1, 1, 2), None);
    }

    #[test]
    fn kills_drop_at_the_counted_rate() {
        let mut rng = Rng::new(1);
        let kills = 2046 * 100;
        let (mut rare, mut legendary) = (0u32, 0u32);
        for _ in 0..kills {
            if let Some(h) = roll(&mut rng, 40) {
                match tables().items[&h].tier {
                    Tier::Rare => rare += 1,
                    Tier::Legendary => legendary += 1,
                    t => panic!("{t:?}"),
                }
            }
        }
        assert!((4100..4700).contains(&rare), "{rare}");
        assert!((150..260).contains(&legendary), "{legendary}");
        let low: Vec<Tier> = (0..kills).filter_map(|_| roll(&mut rng, LOW_LEVEL_MAX)).map(|h| tables().items[&h].tier).collect();
        assert!((4250..4950).contains(&low.len()) && low.iter().all(|t| *t == Tier::Uncommon), "{}", low.len());
    }
}
