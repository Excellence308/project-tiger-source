// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! What the account has ever acquired: the collections in the Tower (Exotic blueprints, emblems, shaders, ships,
//! vehicles) list an item once its flag is set (#2083).
//!
//! An item's definition names the unlock flag it sets when it is acquired, and the collection's sale of it reads that
//! same flag (`items/item-acquired-flags.tsv`, from the owned packages). Most are flags the account object keeps (kind 1,
//! field [10]): the store remembers those of everything its Guardians ever held, and they are served with the account.
//! They stay when the item goes. Those of the character's profile (kind 3) are not set here.
//!
//! An emote from Eververse sets none and asks for one instead ("Requires Eververse License", #1990). Here holding it is the
//! license: its row in the table is the flag it asks for.
//!
//! What is found once in the open world, a dead Ghost for one, sets such a flag too: the one with the name of the incident the
//! client reports (`progression/found-flags.tsv`, #2090). The activity host passes it on (`found SUB`).
//!
//! The store always remembers them; the game is told with `D1_COLLECTIONS=1`.

use std::collections::{BTreeMap, BTreeSet};
use std::sync::OnceLock;

use d1_rsat::bits::BitWriter;

/// The account's flags, 2 bits each: field [10] of `0x808018c7` (`ps4/fixtures/56578/rtti/fields.tsv`: offset 14396).
pub const FIELD: usize = 10;
#[cfg(test)]
const FIELD_OFFSET: usize = 14396;
const ACQUIRED: u8 = 2;

/// `D1_COLLECTIONS=1`: the game is told what the account acquired.
pub fn enabled() -> bool {
    std::env::var("D1_COLLECTIONS").is_ok_and(|v| v.trim() == "1")
}

/// Content index -> the account flag it sets.
fn table() -> &'static BTreeMap<u16, u16> {
    static T: OnceLock<BTreeMap<u16, u16>> = OnceLock::new();
    T.get_or_init(|| {
        include_str!("../../../../fixtures/56578/items/item-acquired-flags.tsv").lines().filter_map(|l| {
            let f: Vec<&str> = l.split('\t').collect();
            (f.get(2) == Some(&"1")).then(|| Some((f[0].parse().ok()?, f.get(3)?.parse().ok()?))).flatten()
        }).collect()
    })
}

/// The Last Word, both years' ([`crate::content`] index), and the flag (1164) the Gunsmith's Jolly Holliday asks for. No item sets
/// it, so that it stands for this one is ours; the account keeps it (kind 1), and in a list of flags it did nothing.
const LAST_WORD: ([u16; 2], u16) = ([2078, 5077], 705);

/// The account flags of items with these content indices.
pub fn flags(contents: impl IntoIterator<Item = u16>) -> BTreeSet<u16> {
    contents.into_iter().flat_map(|c| [table().get(&c).copied(), LAST_WORD.0.contains(&c).then_some(LAST_WORD.1)]).flatten().collect()
}

/// Whether an account flag is one that an item sets when it is acquired.
pub fn is_items(sub: u16) -> bool {
    static T: OnceLock<BTreeSet<u16>> = OnceLock::new();
    T.get_or_init(|| table().values().copied().collect()).contains(&sub)
}

/// Whether `sub` is the account flag of something found in the open world.
pub fn can_be_found(sub: u16) -> bool {
    include_str!("../../../../fixtures/56578/progression/found-flags.tsv").lines()
        .any(|l| l.split('\t').nth(2).and_then(|s| s.parse().ok()) == Some(sub))
}

/// The struct of the account's field `field`, all zero.
pub fn empty_field(field: usize) -> anyhow::Result<Vec<u8>> {
    let s = d1_rsat::schemas()?;
    let child = s.get(crate::account_user_data::ACCOUNT_TAG)?.fields.get(field).ok_or_else(|| anyhow::anyhow!("the account has no field [{field}]"))?.child;
    Ok(vec![0u8; s.get(child)?.struct_size as usize])
}

/// The field's struct with `flags` set.
pub fn image(flags: &BTreeSet<u16>) -> anyhow::Result<Vec<u8>> {
    let mut out = empty_field(FIELD)?;
    for f in flags {
        *out.get_mut(usize::from(*f)).ok_or_else(|| anyhow::anyhow!("account flag {f} is past its field"))? = ACQUIRED;
    }
    Ok(out)
}

/// The account to serve at sign-on: `account` with its field `field` set to `image`, or as it is when it can't take it.
pub fn serve(account: Vec<u8>, field: usize, image: anyhow::Result<Vec<u8>>) -> Vec<u8> {
    match image.and_then(|i| crate::account_user_data::splice_field(&account, field, &i)) {
        Ok(a) => a,
        Err(e) => {
            tracing::warn!("      ⛔ the account is served without its flags (field [{field}]): {e:#}");
            account
        }
    }
}

/// An account object that says only `fields`, `(field, image)`: as a delta it leaves every other field of the game's as it is.
pub fn delta(account: u64, fields: &[(usize, Vec<u8>)]) -> anyhow::Result<Vec<u8>> {
    let s = d1_rsat::schemas()?;
    let d = s.get(crate::account_user_data::ACCOUNT_TAG)?;
    let mut w = BitWriter::new();
    w.write_bit(true);
    (0..64).rev().for_each(|i| w.write_bit(account >> i & 1 == 1));
    for (i, f) in d.fields.iter().enumerate().skip(1) {
        let set = fields.iter().find(|n| n.0 == i);
        w.write_bit(set.is_some());
        if let Some((_, image)) = set {
            d1_rsat::Encoder::new(s).encode_into(&mut w, f.child, image)?;
        }
    }
    Ok(w.finish().1)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Thousand-Yard Stare and the like set nothing; an Exotic, its other year's version and an emblem each their own.
    #[test]
    fn items_set_the_flag_their_collection_reads() {
        assert_eq!(flags([5058]), BTreeSet::from([1837]));
        assert_eq!(flags([5072, 5072, 869]), BTreeSet::from([1852]), "Glimmer sets none");
        assert!(LAST_WORD.0.iter().all(|c| flags([*c]).contains(&705)));
        // Every blueprint the kiosks (42 weapons, 43 armour) sell has a flag of the account's, but for the few whose
        // flag the character's profile keeps.
        let sales = include_str!("../../../../fixtures/56578/vendor/vendor-sales.tsv");
        let sold: BTreeSet<u16> = sales.lines().filter(|l| l.starts_with("42\t") || l.starts_with("43\t"))
            .filter_map(|l| l.split('\t').nth(3)?.parse().ok()).filter(|c| *c != UNKNOWN_BLUEPRINT).collect();
        let without: Vec<u16> = sold.iter().copied().filter(|c| !table().contains_key(c)).collect();
        assert!(sold.len() > 150 && without.len() < 10, "{} sold, without: {without:?}", sold.len());
    }

    /// The Strange Dance out of a Treasure of Ages (4506) asks for the flag that the other one (5591) sets.
    #[test]
    fn an_emote_brings_the_license_it_asks_for() {
        assert_eq!(flags([4506]), flags([5591]));
        assert_eq!(flags([4506]), BTreeSet::from([1968]));
        // Every emote of the two lists such a Treasure gives from (vendor rows 67 and 68).
        let sales = include_str!("../../../../fixtures/56578/vendor/vendor-sales.tsv");
        let given = sales.lines().map(|l| l.split('\t').collect::<Vec<_>>()).filter(|f| matches!(f[0], "67" | "68") && f.get(4) == Some(&"0x1c"));
        let given: Vec<u16> = given.map(|f| f[3].parse().unwrap()).collect();
        assert!(given.len() > 60 && given.iter().all(|c| table().contains_key(c)), "{given:?}");
    }

    /// The placeholder the kiosks show for a blueprint not found yet.
    const UNKNOWN_BLUEPRINT: u16 = 4403;

    /// Needs the owned eboot (`D1_EBOOT`) for the native codec's schemas.
    #[test]
    fn the_account_carries_what_it_acquired_and_nothing_else_changes() {
        if d1_rsat::schemas().is_err() {
            eprintln!("SKIP: the selected executable is absent; set D1_EBOOT to an owned image");
            return;
        }
        let object = |a: &[u8]| d1_rsat::decode(crate::account_user_data::ACCOUNT_TAG, a).unwrap().object;
        let acquired = flags([5058, 5072]);
        let stored = std::fs::read(concat!(env!("CARGO_MANIFEST_DIR"), "/../../../fixtures/56578/vendor/account-currencies.bin")).unwrap();
        for account in [stored, d1_bap::account_rsat(0xD100_0000_0000_0001, &[0xD100_0000_0000_0101, 0xD100_0000_0000_0111], 0xD100_0000_0000_0201)] {
            let (before, after) = (object(&account), object(&serve(account, FIELD, image(&acquired))));
            let changed: Vec<(usize, u8)> = (0..before.len()).filter(|i| before[*i] != after[*i]).map(|i| (i - FIELD_OFFSET, after[i])).collect();
            assert_eq!(changed, [(1837, 2), (1852, 2)]);
        }
        let only = object(&delta(0xD100_0000_0000_0001, &[(FIELD, image(&acquired).unwrap())]).unwrap());
        let set: Vec<usize> = (8..only.len()).filter(|i| only[*i] != 0).collect();
        assert_eq!((only[..8].to_vec(), set), (0xD100_0000_0000_0001u64.to_le_bytes().to_vec(), vec![FIELD_OFFSET + 1837, FIELD_OFFSET + 1852]));
    }
}
