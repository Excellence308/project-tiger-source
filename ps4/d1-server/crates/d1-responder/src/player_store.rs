// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! The persistent player store: what a Guardian owns and has done, kept across activities and
//! responder restarts, as Bungie's world server kept character data (in memory, persisted, with
//! an immediate save on important events; GDC 2021, "Exploring Services Architecture at Bungie").
//!
//! **Off unless `D1_STORE=1`.** Without it nothing here runs and every object is read from the
//! fixture knobs at each sign-on, as before. With it, the store lives in `D1_STORE_DIR` (outside the
//! repository; default [`default_dir`]):
//!
//! * `identities.json`: player name -> the account, character and profile SOIDs ([`Identity`]),
//!   allocated once and never reused, so a player keeps one identity across sessions (and stream H's
//!   multiplayer sessions name the same one);
//! * `account-<soid:016x>.json`: one account and its characters (schema [`SCHEMA_VERSION`],
//!   documented in notes/ps4-56578-player-store-2026-11-05.md):
//!
//! * the served objects, byte for byte: the profile (`0x80801743` payload), the account, the
//!   character, the family-4/3 item elements and the roster cards;
//! * the decoded profile the server edits (purchases, equips, dismantles, completions), with a
//!   summary read from it: XP and level, equipped items, inventory slots, the current activity,
//!   completion flags;
//! * the account's inventory slots (currencies), the unlock flags served on 503/205, the vendor
//!   state (next item instance, refund records, the last reset seen per vendor);
//! * activity completions, checkpoints, reputation progress, and open `attributes` maps on the
//!   account, each character and each item for later services (the D1-era attribute rows).
//!
//! **Seeding**: the first sign-on with no record reads exactly the files the knobs name
//! (`D1_PROFILE_FILE`, `D1_ACCOUNT_FILE`, `D1_CHARACTER_FILE`, `D1_INVENTORY`, `D1_ROSTER_DIR`,
//! `D1_UNLOCK_FLAGS`, `D1_VENDOR_ACCOUNT_SLOTS`) through the same readers the serving code uses, so
//! an empty store serves what the fixtures serve. From then on the store is the source.
//!
//! **Saving** is Bungie's world-server pattern: the record is held in memory, important events save
//! at once ([`PlayerStore::save_now`]: vendor purchases (901), equips (403), dismantles (402), loot
//! grants, delivered profile and account pushes, completions, unlock-flag changes, checkpoints, the
//! control commands of `D1_STORE_CONTROL`, and the session events: signout (505), the client
//! connection closing and the responder shutting down, each only if something waits), and everything else marks the record dirty
//! ([`PlayerStore::mark_dirty`]) for the periodic save, every `D1_STORE_SAVE_SECS` (300, the five
//! minutes of the GDC talk). A save writes `<file>.tmp`, flushes it to disk, keeps the old file as
//! `.prev` and renames the new one over it, so a crash leaves either the old or the new record,
//! never half of one; an unreadable record (a disk fault) falls back to `.prev` and is kept aside.
//! A save that fails (a full disk, a file another program holds) is tried again every [`RETRY`]; what it
//! would have written waits in memory ([`Store::save_or_later`]). A change of several steps is made whole or not
//! at all ([`Store::whole`]).
//!
//! **The trait** other streams use is [`PlayerStore`] (vendors and inventory, rewards, Light,
//! Grimoire, checkpoints, identity); [`with_store`] lends the responder's store through it.

pub use d1_mp::store_dir::default_dir;
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::{Arc, Mutex, OnceLock};

use serde::{Deserialize, Serialize};
use serde_json::Value;

use crate::investment::{radiant_light, reputation_boost};
use crate::progression::{self, layout, Curves, RefundPolicies, Rewards, VendorResets, XpGrant};

/// Bump on any change a version-1 reader would misread, and add the step to [`migrate`].
pub const SCHEMA_VERSION: u32 = 1;
const HISTORY: usize = 200;

// ── the record ──────────────────────────────────────────────────────────────────────────────

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq)]
pub struct Record {
    pub schema: u32,
    #[serde(with = "hex64")]
    pub account_soid: u64,
    /// Incremented by every save.
    pub revision: u64,
    /// The knobs and values the record was seeded from.
    #[serde(default)]
    pub seeded_from: BTreeMap<String, String>,
    #[serde(default)]
    pub account: Account,
    /// Keyed by character SOID (`0x…`).
    #[serde(default)]
    pub characters: BTreeMap<String, Character>,
    /// The newest changes, oldest first (at most 200).
    #[serde(default)]
    pub history: Vec<Change>,
    /// The player name `identities.json` gives this account under (empty for records made before it).
    #[serde(default)]
    pub player: String,
    /// The character that played last, by its key, when that is not the first one ([`GUARDIANS`]). Absent in a record
    /// from before an account had more than one.
    #[serde(default, with = "hex64::opt", skip_serializing_if = "Option::is_none")]
    pub playing: Option<u64>,
}

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Default)]
pub struct Account {
    /// The account object as served (`D1_ACCOUNT_FILE` form; pushes replace it).
    #[serde(default, with = "b64::opt")]
    pub payload: Option<Vec<u8>>,
    /// Account inventory slots: slot -> (content index, quantity). Glimmer, Silver, Marks.
    #[serde(default)]
    pub slots: BTreeMap<u16, (u16, u32)>,
    /// The item instance an account slot holds (the vault: entry `+8`), slot -> instance SOID.
    /// Stackables have none. Kept beside `slots` so a record written before it reads the same.
    #[serde(default)]
    pub slot_instances: BTreeMap<u16, u64>,
    /// What each account slot held when it last changed, and the serial it took then ([`Account::stamp`]).
    #[serde(default, skip_serializing_if = "BTreeMap::is_empty")]
    pub slot_serials: BTreeMap<u16, SlotSerial>,
    /// The unlock-flag indices served on 503 and 205 (None: the responder's default set).
    #[serde(default)]
    pub unlock_flags: Option<Vec<u16>>,
    /// The next item instance a purchase mints.
    #[serde(default, with = "hex64::opt")]
    pub next_item_soid: Option<u64>,
    #[serde(default)]
    pub refunds: Vec<Refund>,
    /// Vendor hash -> the latest reset seen (epoch minutes; progression::VendorSchedule).
    #[serde(default)]
    pub vendor_resets: BTreeMap<u32, i64>,
    /// Grimoire cards acquired: card id -> the score it gives (the account-wide Grimoire score is the sum).
    #[serde(default)]
    pub grimoire: BTreeMap<u32, u32>,
    #[serde(default)]
    pub attributes: BTreeMap<String, Value>,
    /// `D1_ACCOUNT_USER_DATA`: the client's account user data as it last saved it with investment
    /// message 701 (the 1,088-byte image of `0x80801716`, account field [5]), served back at the next
    /// sign-in. Opaque: the server reads none of it.
    #[serde(default, serialize_with = "b64::opt::serialize", deserialize_with = "b64::opt::or_none")]
    pub account_user_data: Option<Vec<u8>>,
    /// When `account_user_data` last changed (unix seconds).
    #[serde(default)]
    pub account_user_data_at: u64,
    /// The account flags of every item its Guardians ever held and of what they found in the open world ([`crate::acquired`]).
    /// Filled for a record from before from what it holds.
    #[serde(default, skip_serializing_if = "std::collections::BTreeSet::is_empty")]
    pub acquired: std::collections::BTreeSet<u16>,
}

/// An account slot as it last changed: see [`Account::slot_serials`].
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq, Default)]
pub struct SlotSerial {
    pub serial: u32,
    pub content: u16,
    pub quantity: u32,
    #[serde(with = "hex64")]
    pub instance: u64,
}

impl Account {
    /// The serial of every slot of `slots`; one that is new or changed since the last call takes the next, so the vault too
    /// shows the newest first (`vendor::stamp_slot`). Several at once (a record from before) go by when their instances were made.
    fn stamp(&mut self, slots: &BTreeMap<u16, (u16, u32)>, instances: &BTreeMap<u16, u64>) -> BTreeMap<u16, u32> {
        let next = self.slot_serials.values().map(|s| s.serial + 1).max().unwrap_or(1);
        self.slot_serials.retain(|s, _| slots.contains_key(s));
        let mut changed: Vec<(u64, u16)> = slots.keys().map(|s| (instances.get(s).copied().unwrap_or(0), *s))
            .filter(|(i, s)| self.slot_serials.get(s).map(|k| (k.content, k.quantity, k.instance)) != Some((slots[s].0, slots[s].1, *i))).collect();
        changed.sort_unstable();
        for (serial, (instance, s)) in (next..).zip(changed) {
            self.slot_serials.insert(s, SlotSerial { serial, content: slots[&s].0, quantity: slots[&s].1, instance });
        }
        self.slot_serials.iter().map(|(s, k)| (*s, k.serial)).collect()
    }
}

/// [`Account::stamp`] for the current player; empty without a store. The caller saves the store with the change itself.
pub(crate) fn account_serials(slots: &BTreeMap<u16, (u16, u32)>, instances: &BTreeMap<u16, u64>) -> BTreeMap<u16, u32> {
    current_store().and_then(|m| m.lock().ok().map(|mut s| s.record.account.stamp(slots, instances))).unwrap_or_default()
}

/// In the account's `attributes`: how many Guardians were made here after the first. In a character's: which of them it
/// is; absent: the first. Each starts with item instances of its own ([`fixture_instance`]). `attributes`, as a server
/// from before keeps those when it writes the record, and a number given twice would be an item given twice.
const ATTR_MADE: &str = "guardian.made";
/// The Iron Banner's progression, its entry in a profile, and the event its standing is of ([`d1_bap::iron_banner::began`]):
/// "Event Standing starts anew with every Iron Banner" (the faction's own text). When in between it goes is ours: as the next begins.
const IRON_BANNER: &str = "faction_event_iron_banner";
const IRON_BANNER_INDEX: u16 = 131;
const IRON_BANNER_EVENT: &str = "iron_banner.event";

fn made_in(attributes: &BTreeMap<String, Value>) -> u32 {
    attributes.get(ATTR_MADE).and_then(Value::as_u64).and_then(|n| n.try_into().ok()).unwrap_or(0)
}

/// A vendor refund record (account field [20]; vendor.rs builds the object from these).
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq)]
pub struct Refund {
    pub vendor: u8,
    pub sale: u16,
    pub item: u16,
    #[serde(with = "hex64")]
    pub instance: u64,
    pub costs: Vec<(u16, u32)>,
    pub bought: u64,
    pub expires: u64,
}

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Default)]
pub struct Character {
    #[serde(with = "hex64")]
    pub profile_soid: u64,
    /// The profile payload the next sign-on serves.
    #[serde(default, with = "b64::opt")]
    pub profile: Option<Vec<u8>>,
    /// Where `profile` came from: `seed:<knob>`, `vendor`, `push`, `loot`, `control`.
    #[serde(default)]
    pub profile_source: String,
    /// `profile` decoded (29,560 bytes), when known: what edits start from.
    #[serde(default, with = "b64::opt")]
    pub profile_object: Option<Vec<u8>>,
    /// The last decoded profile that undecoded ones replaced: what a push's new equips are told by.
    #[serde(skip)]
    pub replaced_object: Option<Vec<u8>>,
    /// The family-3 character payload (`D1_CHARACTER_FILE`).
    #[serde(default, with = "b64::opt")]
    pub character: Option<Vec<u8>>,
    /// Family-4/3 item elements, in serving order.
    #[serde(default)]
    pub items: Vec<Item>,
    /// Roster cards (`f<family>t<type>-<key>.bin`), sorted by name.
    #[serde(default)]
    pub roster: Vec<Card>,
    #[serde(default)]
    pub summary: Option<Summary>,
    /// The activity in progress and the XP when it started.
    #[serde(default)]
    pub current: Option<Current>,
    #[serde(default)]
    pub completions: BTreeMap<u16, Completion>,
    /// The revision each activity last started at (field [6] named it, not completed): a
    /// completion at or after it is this run's (run fg2j: one run's completion is never applied
    /// twice).
    #[serde(default)]
    pub started: BTreeMap<u16, u64>,
    #[serde(default)]
    pub checkpoints: BTreeMap<u16, Checkpoint>,
    /// Weekly loot lockouts: activity index -> encounter id -> the reset week its loot was last paid
    /// (`checkpoints::reset_week` in the activity host). An encounter is locked while that week is
    /// the current one.
    #[serde(default)]
    pub lockouts: BTreeMap<u16, BTreeMap<String, u64>>,
    /// Reputation totals by progression name, including legacy store-only grants.
    #[serde(default)]
    pub progress: BTreeMap<String, u64>,
    /// Grants awaiting a decoded profile. These are deltas, so a seeded profile's existing
    /// reputation is preserved when its codec finishes decoding. Absent in older records.
    #[serde(default)]
    pub reputation_pending: BTreeMap<String, u64>,
    /// The character's Light as the rewards stream last computed it (the client derives the shown
    /// value from the equipped gear; this is the server's copy for matchmaking and gates).
    #[serde(default)]
    pub light: Option<u32>,
    /// Bounties held, by item hash.
    #[serde(default)]
    pub bounties: BTreeMap<u32, Bounty>,
    /// `profile_object` was edited after `profile` was encoded: the payload must be re-encoded
    /// before it is served (the responder does it at sign-on and on [`push_profile`]).
    #[serde(default)]
    pub profile_stale: bool,
    /// ⭐ Stream O2: the activity the story arc hands the character to next (`handoff`): the
    /// cinematic 165's is the Tower, 0. The completion that leads there is in the profile.
    #[serde(default)]
    pub next_activity: Option<HandOff>,
    #[serde(default)]
    pub attributes: BTreeMap<String, Value>,
    /// D1 `D1_CHARACTER_USER_DATA`: the client's character user data as it last saved it with
    /// investment message 702 (the 2,592-byte image of `0x8080193c`, profile +11,328), written into
    /// the profile at the next sign-on. Opaque: the server reads none of it.
    #[serde(default, serialize_with = "b64::opt::serialize", deserialize_with = "b64::opt::or_none")]
    pub character_user_data: Option<Vec<u8>>,
    /// True once this character was made by the player through character creation (a 501 was answered for it).
    #[serde(default)]
    pub created: bool,
    /// A real play event wrote this character in this store's life (a control command, a vendor,
    /// loot or push profile). What `adopt_object` and seeding write never sets it.
    #[serde(default)]
    pub played: bool,
}

impl Character {
    /// Which Guardian of the account this is ([`ATTR_MADE`]); 0: the first.
    pub fn made(&self) -> u32 {
        made_in(&self.attributes)
    }

    /// Real play is on this character, so creation is not offered over it. Not `current`,
    /// `completions`, `started`, `summary` or `progress`: `adopt_object` writes them from the seeded
    /// profile at a new account's sign-on. `played` is set by the event paths (`Store::set_profile`
    /// with a vendor, loot, control or push profile, and every control command that succeeded on this
    /// store); a record written before `played` existed gets it at open from
    /// [`Character::legacy_progress`]. The rest are fields only commands and the activity host write.
    pub fn has_progress(&self) -> bool {
        self.played || !self.checkpoints.is_empty() || !self.lockouts.is_empty() || !self.bounties.is_empty()
            || matches!(self.profile_source.as_str(), "vendor" | "loot" | "control" | "push")
    }

    /// A character saved by a responder from before `played`: any sign of play counts, the adopted
    /// fields included, because that responder served this character as the player's own (it never
    /// offered creation over it), so treating it as new would put creation over a played Guardian.
    pub fn legacy_progress(&self) -> bool {
        self.has_progress() || self.current.is_some() || !self.completions.is_empty() || !self.started.is_empty()
            || !(self.profile_source.is_empty() || self.profile_source.starts_with("seed"))
    }
}

/// The character keys of a raw record whose character has no `played` member: saved before it existed.
fn characters_without_played(v: &Value) -> Vec<String> {
    v.get("characters").and_then(Value::as_object).map_or_else(Vec::new, |chars| {
        chars.iter().filter(|(_, c)| c.get("played").is_none()).map(|(k, _)| k.clone()).collect()
    })
}

/// A hand-off the activity host reported: the next activity, and the one that led to it.
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq, Default)]
pub struct HandOff {
    pub activity: u16,
    #[serde(default)]
    pub hash: Option<u32>,
    /// The completed activity's index, when its hash is in the activity table.
    #[serde(default)]
    pub from: Option<u16>,
    pub revision: u64,
}

/// A bounty a character holds: its objectives' progress, in the definition's order.
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq, Default)]
pub struct Bounty {
    pub item_hash: u32,
    #[serde(default)]
    pub objectives: Vec<u32>,
    #[serde(default)]
    pub completed: bool,
    /// Unix seconds.
    #[serde(default)]
    pub acquired: u64,
}

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Default)]
pub struct Item {
    #[serde(with = "hex64")]
    pub soid: u64,
    #[serde(with = "b64")]
    pub element: Vec<u8>,
    #[serde(default)]
    pub attributes: BTreeMap<String, Value>,
}

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Default)]
pub struct Card {
    pub name: String,
    #[serde(with = "b64")]
    pub payload: Vec<u8>,
}

/// Read from the profile object; never written back.
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Default)]
pub struct Summary {
    /// character_level + character_prestige progress.
    pub xp: u64,
    pub level: u32,
    pub prestige: u32,
    /// Runtime index -> progress.
    pub progressions: BTreeMap<u16, u32>,
    /// Equipped-array index -> instance.
    pub equipped: BTreeMap<u8, String>,
    /// (slot, content index, instance, quantity) of every occupied profile slot.
    pub inventory: Vec<(u16, u16, String, u32)>,
    pub activity: Option<(u16, bool)>,
    pub completion_subs: BTreeMap<u16, u8>,
}

#[derive(Serialize, Deserialize, Debug, Clone, Copy, PartialEq, Eq)]
pub struct Current {
    pub activity: u16,
    pub xp_at_start: u64,
}

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq, Default)]
pub struct Completion {
    pub count: u32,
    pub xp_after: u64,
    pub revision: u64,
}

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq, Default)]
pub struct Checkpoint {
    pub step: String,
    pub revision: u64,
}

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq)]
pub struct Change {
    pub revision: u64,
    /// Unix seconds.
    pub at: u64,
    pub what: String,
}

/// Read a record of any known schema and bring it to [`SCHEMA_VERSION`]. A record newer than this
/// build, or with no schema, is refused (and left untouched on disk).
pub fn migrate(v: Value) -> anyhow::Result<Record> {
    let schema = v.get("schema").and_then(Value::as_u64)
        .ok_or_else(|| anyhow::anyhow!("the record has no schema version"))?;
    match schema as u32 {
        SCHEMA_VERSION => Ok(serde_json::from_value(v)?),
        s if s > SCHEMA_VERSION => anyhow::bail!("schema {s} is newer than this responder's {SCHEMA_VERSION}"),
        s => anyhow::bail!("schema {s} is unknown (this responder reads {SCHEMA_VERSION})"),
    }
}

fn soid_key(soid: u64) -> String {
    format!("{soid:#018x}")
}

pub(crate) fn unix_now() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)
}

// ── crash-safe files ────────────────────────────────────────────────────────────────────────

/// Write `bytes` to `path` so that a crash at any point leaves the old file or the new one: write
/// `<path>.tmp` and flush it to the disk, copy the old file to `<path>.prev`, rename the new one
/// over it (an atomic replace on NTFS and POSIX file systems).
pub fn atomic_write(path: &Path, bytes: &[u8]) -> anyhow::Result<()> {
    use std::io::Write;
    let tmp = sidecar(path, "tmp");
    {
        let mut f = std::fs::File::create(&tmp)?;
        f.write_all(bytes)?;
        f.sync_all()?;
    }
    if path.exists() {
        let _ = std::fs::copy(path, sidecar(path, "prev"));
    }
    std::fs::rename(&tmp, path)?;
    Ok(())
}

/// `<path>.<ext>` (`account-….json.tmp`).
pub fn sidecar(path: &Path, ext: &str) -> PathBuf {
    let mut s = path.as_os_str().to_os_string();
    s.push(".");
    s.push(ext);
    PathBuf::from(s)
}

/// Read a JSON file written by [`atomic_write`]. A file that does not parse (a disk fault, or a
/// hand edit gone wrong) is moved aside to `<path>.corrupt-<unix>` and `<path>.prev` is read
/// instead; the second value says so. A leftover `.tmp` (a crash before the rename) is ignored.
pub fn read_json_recovering(path: &Path) -> anyhow::Result<(Value, Option<String>)> {
    parse_json_recovering(path, &std::fs::read(path)?)
}

fn parse_json_recovering(path: &Path, bytes: &[u8]) -> anyhow::Result<(Value, Option<String>)> {
    match serde_json::from_slice::<Value>(bytes) {
        Ok(v) => Ok((v, None)),
        Err(e) => {
            let prev = sidecar(path, "prev");
            let v: Value = serde_json::from_slice(&std::fs::read(&prev)
                .map_err(|p| anyhow::anyhow!("{}: {e}, and no {}: {p}", path.display(), prev.display()))?)
                .map_err(|p| anyhow::anyhow!("{}: {e}, and {} too: {p}", path.display(), prev.display()))?;
            let aside = sidecar(path, &format!("corrupt-{}", unix_now()));
            std::fs::rename(path, &aside)?;
            Ok((v, Some(format!("{} did not parse ({e}); moved to {} and read {}", path.display(), aside.display(), prev.display()))))
        }
    }
}

// ── identity ────────────────────────────────────────────────────────────────────────────────

/// The most Guardians an account has, as in the original.
pub const GUARDIANS: u64 = 3;

/// `D1_GUARDIANS=1..3`: how many an account may have here; unset: one. Those a record already has stay, whatever it says.
fn guardians_allowed() -> u64 {
    std::env::var("D1_GUARDIANS").ok().and_then(|v| v.trim().parse().ok()).unwrap_or(1).clamp(1, GUARDIANS)
}

/// The first Guardian's character SOID is the player's own ([`Identity::character`]), the others' are this far on.
pub(crate) const GUARDIAN_STEP: u64 = 0x10;

/// A player's SOIDs. The first player's are the responder's knobs (`D1_ACCOUNT_SOID`,
/// `D1_CHARACTER_SOID`, `D1_PROFILE_SOID`), so turning the store on changes no served id; later
/// players get [`Identity::allocated`] ones.
///
/// They name the player, whichever of its [`GUARDIANS`] plays. The game knows a Guardian's own SOID on the select
/// screen only (the character list, the 3/1 cards, 501, 502, 504); in play it names the profile, which it holds one of
/// (56578: family 4/1 has one place), and that SOID is the same for all of a player's Guardians.
#[derive(Serialize, Deserialize, Debug, Clone, Copy, PartialEq, Eq)]
pub struct Identity {
    #[serde(with = "hex64")]
    pub account: u64,
    #[serde(with = "hex64")]
    pub character: u64,
    #[serde(with = "hex64")]
    pub profile: u64,
}

impl Identity {
    /// The responder's own knobs (and their defaults).
    pub fn from_env() -> Self {
        Identity {
            account: crate::env_soid_raw("D1_ACCOUNT_SOID", 0xD100_0000_0000_0001),
            character: crate::env_soid_raw("D1_CHARACTER_SOID", 0xD100_0000_0000_0101),
            profile: crate::env_soid_raw("D1_PROFILE_SOID", 0xD100_0000_0000_0201),
        }
    }

    /// Whether `soid`, the `+0x18` of a client's 40-byte member identity (or a host's key), names
    /// this player: its character SOID, or its **profile** SOID. Run fg2g (6 November): the
    /// client's `join_request` identity carried `0xD100_0000_0000_0201`, the profile SOID of the
    /// player whose character is `...101`, so the grant and the hand-off for the responder's own
    /// player were refused as a stranger's. The account is matched separately, as before.
    pub fn named_by(&self, soid: u64) -> bool {
        soid == self.character || soid == self.profile
    }

    /// Player `n`'s (n >= 1) identity: `0xD101_0000_nnnn_n001` / `...101` / `...201`, outside the
    /// `0xD100_...` range the knobs, items and purchases use.
    pub fn allocated(n: u32) -> Self {
        let base = 0xD101_0000_0000_0000u64 | (u64::from(n) << 12);
        Identity { account: base | 0x001, character: base | 0x101, profile: base | 0x201 }
    }
}

#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq, Default)]
pub struct Identities {
    pub schema: u32,
    /// How many identities have been allocated (the n-th gets [`Identity::allocated`]`(n)`).
    pub allocated: u32,
    pub players: BTreeMap<String, Identity>,
    /// Owner ([`d1_status::names`]) -> the player name their Guardians are filed under.
    #[serde(default, skip_serializing_if = "BTreeMap::is_empty")]
    pub owners: BTreeMap<String, String>,
}

impl Identities {
    /// `player` is `owner`'s name now: what they had under another name moves to it, and what someone else has
    /// under it waits under a name nobody can take (`~<account>`) until they sign in again. Whether anything changed.
    fn claim(&mut self, player: &str, owner: &str) -> bool {
        let old = self.owners.get(owner).cloned();
        if old.as_deref() == Some(player) {
            return false;
        }
        let mine = old.as_ref().and_then(|o| self.players.remove(o));
        let holder = self.owners.iter().find(|(_, n)| *n == player).map(|(o, _)| o.clone());
        if mine.is_some() || holder.is_some() {
            if let Some(theirs) = self.players.remove(player) {
                let parked = format!("~{:x}", theirs.account);
                if let Some(h) = holder {
                    self.owners.insert(h, parked.clone());
                }
                self.players.insert(parked, theirs);
            }
        }
        if let Some(id) = mine {
            tracing::warn!("⭐ player store: account {:#x} has another name now and keeps its Guardians", id.account);
            self.players.insert(player.to_string(), id);
        }
        self.owners.insert(owner.to_string(), player.to_string());
        true
    }
}

/// File every name whose owner is known under that owner, before anyone signs in: a name freed since then does not
/// hand its Guardians to whoever takes it next.
pub fn claim_names(dir: &Path) -> anyhow::Result<()> {
    let path = dir.join("identities.json");
    if !path.exists() {
        return Ok(());
    }
    let mut ids: Identities = serde_json::from_value(read_json_recovering(&path)?.0)?;
    let mut changed = false;
    for player in d1_status::names::all(dir) {
        let Some(owner) = d1_status::names::owner(dir, &player) else { continue };
        if ids.players.contains_key(&player) && !ids.owners.contains_key(&owner) {
            changed |= ids.claim(&player, &owner);
        }
    }
    if changed {
        atomic_write(&path, &serde_json::to_vec_pretty(&ids)?)?;
    }
    Ok(())
}

/// `identities.json` in `dir`: the player's identity, allocated (and saved) on first sight. The
/// first player ever seen gets `first`; ids are never reused.
pub fn identity_for(dir: &Path, player: &str, first: Identity) -> anyhow::Result<Identity> {
    anyhow::ensure!(!player.is_empty(), "an empty player name");
    std::fs::create_dir_all(dir)?;
    let path = dir.join("identities.json");
    let mut ids: Identities = if path.exists() {
        let (v, recovered) = read_json_recovering(&path)?;
        if let Some(r) = recovered {
            tracing::warn!("      ⛔ player store: {r}");
        }
        serde_json::from_value(v)?
    } else {
        Identities { schema: 1, ..Default::default() }
    };
    let claimed = d1_status::names::owner(dir, player).is_some_and(|owner| ids.claim(player, &owner));
    if let Some(id) = ids.players.get(player).copied() {
        if claimed {
            atomic_write(&path, &serde_json::to_vec_pretty(&ids)?)?;
        }
        return Ok(id);
    }
    let id = if ids.allocated == 0 { first } else { Identity::allocated(ids.allocated) };
    anyhow::ensure!(!ids.players.values().any(|o| o.account == id.account), "identity {:#x} is already taken", id.account);
    ids.allocated += 1;
    ids.players.insert(player.to_string(), id);
    atomic_write(&path, &serde_json::to_vec_pretty(&ids)?)?;
    Ok(id)
}

// ── seeding: the readers the serving code uses ──────────────────────────────────────────────

/// The fixture knobs a record is seeded from.
#[derive(Debug, Clone, Default)]
pub struct Sources {
    pub profile_file: Option<String>,
    pub account_file: Option<String>,
    pub character_file: Option<String>,
    pub inventory: Option<String>,
    pub item_soid_base: u64,
    pub roster_dir: Option<String>,
    pub unlock_flags: Option<String>,
    pub vendor_account_slots: Option<String>,
}

/// `D1_CREATED_FIXTURES=<folder>`: what a Guardian made through character creation starts from (the
/// tutorial inventory, profile and cards in it), whatever the session's own fixtures are. Unset: the
/// session's, so a Guardian created in an orbit session got the geared Guardian's three weapons.
fn created_fixtures() -> Option<PathBuf> {
    std::env::var_os("D1_CREATED_FIXTURES").filter(|v| !v.is_empty()).map(PathBuf::from)
}

impl Sources {
    /// What a created Guardian is seeded from ([`created_fixtures`]).
    fn for_created() -> Self {
        let mut src = Self::from_env();
        if let Some(dir) = created_fixtures() {
            let at = |name: &str| Some(dir.join(name).to_string_lossy().into_owned());
            src.profile_file = at("profile-tutorial-t.bin");
            src.inventory = at("inventory-tutorial");
            src.roster_dir = at("rosters-f0-tutorial");
        }
        src
    }

    pub fn from_env() -> Self {
        let var = |k: &str| std::env::var(k).ok();
        Sources {
            profile_file: var("D1_PROFILE_FILE"),
            account_file: var("D1_ACCOUNT_FILE"),
            character_file: var("D1_CHARACTER_FILE"),
            inventory: var("D1_INVENTORY"),
            item_soid_base: crate::env_soid("D1_ITEM_SOID_BASE", 0xD100_0000_0000_0301),
            roster_dir: var("D1_ROSTER_DIR").filter(|d| !d.is_empty()),
            unlock_flags: var("D1_UNLOCK_FLAGS").filter(|v| !v.is_empty()),
            vendor_account_slots: var("D1_VENDOR_ACCOUNT_SLOTS"),
        }
    }
}

/// `D1_INVENTORY` (a directory of `*.bin`, sorted, or one file): `(key, element, file name)`, keyed
/// `base + position` (a file that can't be read keeps its position).
pub fn read_inventory(spec: &str, base: u64) -> Vec<(u64, Vec<u8>, String)> {
    let path = Path::new(spec);
    let files: Vec<PathBuf> = if path.is_dir() {
        let mut v: Vec<PathBuf> = std::fs::read_dir(path).map(|rd| rd.filter_map(|e| e.ok().map(|e| e.path()))
            .filter(|p| p.extension().map(|e| e == "bin").unwrap_or(false)).collect()).unwrap_or_default();
        v.sort();
        v
    } else if !spec.is_empty() {
        vec![path.to_path_buf()]
    } else {
        Vec::new()
    };
    files.iter().enumerate().filter_map(|(i, f)| match std::fs::read(f) {
        Ok(raw) => Some((base + i as u64, raw, f.file_name().unwrap_or_default().to_string_lossy().into_owned())),
        Err(e) => {
            tracing::warn!("      ⛔ D1_INVENTORY {}: {e}", f.display());
            None
        }
    }).collect()
}

/// `D1_ROSTER_DIR`: every `*.bin`, sorted by name (filename order is send order).
pub fn read_roster_dir(dir: &str) -> Option<Vec<(String, Vec<u8>)>> {
    let mut files: Vec<PathBuf> = std::fs::read_dir(dir).map_err(|e| tracing::warn!("      ⛔ D1_ROSTER_DIR {dir}: {e}")).ok()?
        .flatten().map(|e| e.path()).filter(|p| p.extension().map(|x| x == "bin").unwrap_or(false)).collect();
    files.sort();
    Some(files.iter().filter_map(|f| match std::fs::read(f) {
        Ok(b) => Some((f.file_name()?.to_string_lossy().into_owned(), b)),
        Err(e) => {
            tracing::warn!("      ⛔ D1_ROSTER_DIR {}: {e}", f.display());
            None
        }
    }).collect())
}

/// `D1_UNLOCK_FLAGS`, parsed as the 503/205 builder parses it.
pub fn parse_unlock_flags(spec: &str) -> Option<Vec<u16>> {
    spec.split(',').map(|s| s.trim().parse::<u16>().ok()).collect()
}

/// `D1_VENDOR_ACCOUNT_SLOTS` (`slot:content:quantity,…`), parsed as vendor.rs parses it.
pub fn parse_account_slots(spec: &str) -> BTreeMap<u16, (u16, u32)> {
    let mut out = BTreeMap::new();
    for s in spec.split(',').filter(|s| !s.is_empty()) {
        let p: Vec<u32> = s.split(':').filter_map(|x| x.parse().ok()).collect();
        if p.len() == 3 {
            out.insert(p[0] as u16, (p[1] as u16, p[2]));
        }
    }
    out
}

/// The ids the committed fixtures carry.
const FIXTURE_IDS: Identity = Identity { account: 0xD100_0000_0000_0001, character: 0xD100_0000_0000_0101, profile: 0xD100_0000_0000_0201 };

/// `payload` with the fixtures' account, character and profile ids replaced by `id`'s, each in place: the client
/// refuses an object whose own id is not the one it is served under
/// (`investment_server_object_queuez_id_mismatch_in_header_and_rsat_payload`). An id is 64 plain bits at any bit
/// offset. Not a decode and re-encode: that sends every absent field as zero (HUD opacity 0).
pub fn with_ids(payload: Vec<u8>, id: Identity) -> Vec<u8> {
    swap_ids(payload, &[(FIXTURE_IDS.account, id.account), (FIXTURE_IDS.character, id.character), (FIXTURE_IDS.profile, id.profile)])
}

/// `payload` with `id`'s SOIDs when it is another player's account, else None. A cache once saved one
/// player's account payload in the record of another with the same wallet; only the SOIDs differ.
fn reowned_account(payload: &[u8], id: Identity) -> Option<Vec<u8>> {
    let (mut window, mut other) = (0u64, None);
    for bit in 0..payload.len() * 8 {
        window = window << 1 | u64::from(payload[bit / 8] >> (7 - bit % 8) & 1);
        if bit < 63 {
            continue;
        }
        if window == id.account {
            return None;
        }
        // Accounts are 0xD101_0000_nnnn_n001 (filed players) or the first player's; character and profile are at +0x100 and +0x200.
        if other.is_none() && (window >> 32 == 0xD101_0000 && window & 0xFFF == 1 || window == FIXTURE_IDS.account) {
            other = Some(window);
        }
    }
    let other = other?;
    Some(swap_ids(payload.to_vec(), &[(other, id.account), (other + 0x100, id.character), (other + 0x200, id.profile)]))
}

/// [`with_ids`] for any (old, new) pairs.
fn swap_ids(mut payload: Vec<u8>, swaps: &[(u64, u64)]) -> Vec<u8> {
    if swaps.iter().all(|(old, new)| old == new) {
        return payload;
    }
    let (mut window, mut bit) = (0u64, 0usize);
    while bit < payload.len() * 8 {
        window = window << 1 | u64::from(payload[bit / 8] >> (7 - bit % 8) & 1);
        bit += 1;
        if let Some((_, new)) = swaps.iter().find(|(old, _)| bit >= 64 && *old == window) {
            for k in 0..64 {
                let (at, mask) = ((bit - 64 + k) / 8, 0x80u8 >> ((bit - 64 + k) % 8));
                if new >> (63 - k) & 1 == 1 { payload[at] |= mask } else { payload[at] &= !mask }
            }
            window = 0;
        }
    }
    payload
}

/// [`swap_ids`] for an object image: the ids are 8-byte little-endian at any byte offset.
fn swap_ids_le(mut image: Vec<u8>, swaps: &[(u64, u64)]) -> Vec<u8> {
    let mut at = 0;
    while at + 8 <= image.len() {
        let v = u64::from_le_bytes(image[at..at + 8].try_into().unwrap());
        match swaps.iter().find(|(old, new)| *old == v && old != new) {
            Some((_, new)) => { image[at..at + 8].copy_from_slice(&new.to_le_bytes()); at += 8 }
            None => at += 1,
        }
    }
    image
}

/// The instance the item `soid` of a fixture has for the account's Guardian `made`: the first keeps the fixtures' own,
/// a later one gets another, as an item both held would be one item in the vault they share. The fixtures' are below
/// 0x1_0000 and what is minted counts up from [`FIRST_ITEM_SOID`]; these lie above both.
fn fixture_instance(soid: u64, made: u32) -> u64 {
    if made == 0 || soid & 0xFFFF_0000 != 0 || made > 0x7FFF {
        return soid;
    }
    soid + 0x8000_0000 + (u64::from(made) << 16)
}

fn seed_character(src: &Sources, id: Identity, seeded: &mut BTreeMap<String, String>) -> Character {
    let read = |k: &str, p: &Option<String>, seeded: &mut BTreeMap<String, String>| {
        let p = p.as_ref()?;
        seeded.insert(k.into(), p.clone());
        std::fs::read(p).ok().map(|b| with_ids(b, id))
    };
    let profile = read("D1_PROFILE_FILE", &src.profile_file, seeded);
    let character = read("D1_CHARACTER_FILE", &src.character_file, seeded);
    let items = src.inventory.as_ref().map(|spec| {
        seeded.insert("D1_INVENTORY".into(), spec.clone());
        read_inventory(spec, src.item_soid_base).into_iter()
            .map(|(soid, element, _)| Item { soid, element, attributes: BTreeMap::new() }).collect()
    }).unwrap_or_default();
    let roster = src.roster_dir.as_ref().and_then(|d| {
        seeded.insert("D1_ROSTER_DIR".into(), d.clone());
        read_roster_dir(d)
    }).unwrap_or_default().into_iter().map(|(name, payload)| Card { name, payload }).collect();
    Character {
        profile_soid: id.profile,
        profile_source: if profile.is_some() { "seed:D1_PROFILE_FILE".into() } else { "seed:none".into() },
        profile,
        character,
        items,
        roster,
        ..Default::default()
    }
}

/// [`seed_character`] for the account's Guardian `made`, its items with instances of their own.
fn seed_guardian(src: &Sources, id: Identity, made: u32) -> Character {
    let mut c = seed_character(src, id, &mut BTreeMap::new());
    if made > 0 {
        c.attributes.insert(ATTR_MADE.to_string(), made.into());
    }
    let swaps: Vec<(u64, u64)> = c.items.iter().map(|i| (i.soid, fixture_instance(i.soid, made))).collect();
    let own = |b: Vec<u8>| swap_ids(b, &swaps);
    c.profile = c.profile.map(own);
    c.character = c.character.map(own);
    for (i, (_, soid)) in c.items.iter_mut().zip(&swaps) {
        i.element = own(std::mem::take(&mut i.element));
        i.soid = *soid;
    }
    for card in &mut c.roster {
        card.payload = own(std::mem::take(&mut card.payload));
    }
    c
}

/// A new record from the fixture knobs: what the store serves first is what they serve.
pub fn seed(src: &Sources, account: u64, character: u64, profile_soid: u64) -> Record {
    let mut seeded = BTreeMap::new();
    let id = Identity { account, character, profile: profile_soid };
    let chr = seed_character(src, id, &mut seeded);
    let mut acct = Account::default();
    if let Some(p) = &src.account_file {
        seeded.insert("D1_ACCOUNT_FILE".into(), p.clone());
        acct.payload = std::fs::read(p).ok().map(|b| with_ids(b, id));
    }
    if let Some(spec) = &src.unlock_flags {
        seeded.insert("D1_UNLOCK_FLAGS".into(), spec.clone());
        acct.unlock_flags = parse_unlock_flags(spec);
    }
    if let Some(spec) = &src.vendor_account_slots {
        seeded.insert("D1_VENDOR_ACCOUNT_SLOTS".into(), spec.clone());
        acct.slots = parse_account_slots(spec);
    }
    Record {
        schema: SCHEMA_VERSION,
        account_soid: account,
        revision: 0,
        seeded_from: seeded,
        account: acct,
        characters: BTreeMap::from([(soid_key(character), chr)]),
        history: Vec::new(),
        player: String::new(),
        playing: None,
    }
}

// ── starting a player from a copy of their Guardian (D1_STORE_IMPORT) ──────────────────────

/// The record `D1_STORE_IMPORT` (TSV, `<player name>\t<their store folder>`, `#` comments) holds for the
/// player filed in `dir` under `id`, with every identity in it replaced by `id`'s; None (after a warning)
/// when there is none, so the caller seeds from the fixtures. Read-only on the source folder: the record
/// is parsed from its bytes (no `read_json_recovering`, which moves a bad file aside). The first character
/// is the one at the source's own `D1_CHARACTER_SOID`, else the first created or played, else the
/// first; the account's other Guardians ([`GUARDIANS`]) come along, and whoever played last plays here too.
fn import_record(tsv: &Path, dir: &Path, id: Identity) -> Option<Record> {
    let player = filed_player(dir, &id)?;
    let folder = std::fs::read_to_string(tsv).ok()?.lines().filter_map(|l| {
        let (name, folder) = l.split_once('\t')?;
        (!l.starts_with('#') && name == player).then(|| PathBuf::from(folder.trim()))
    }).next()?;
    let imported = (|| -> anyhow::Result<Record> {
        let mut files = std::fs::read_dir(&folder)?.filter_map(|e| e.ok().map(|e| e.path())).filter(|p| {
            p.file_name().and_then(|n| n.to_str()).is_some_and(|n| n.starts_with("account-") && n.ends_with(".json"))
        }).collect::<Vec<_>>();
        let own = Store::file_for(&folder, Identity::from_env().account);
        let file = if files.len() == 1 { files.remove(0) } else if files.contains(&own) { own } else { anyhow::bail!("no single account record in the folder") };
        let mut r = migrate(serde_json::from_slice(&std::fs::read(&file)?)?)?;
        let own_key = soid_key(Identity::from_env().character);
        let key = if r.characters.contains_key(&own_key) { own_key } else {
            r.characters.iter().find(|(_, c)| c.created || c.has_progress()).or_else(|| r.characters.iter().next())
                .map(|(k, _)| k.clone()).ok_or_else(|| anyhow::anyhow!("the record has no character"))?
        };
        let old = Identity { account: r.account_soid, character: u64::from_str_radix(key.trim_start_matches("0x"), 16)?, profile: r.characters[&key].profile_soid };
        let place = |n: u64| (old.character + GUARDIAN_STEP * n, id.character + GUARDIAN_STEP * n);
        let swaps: Vec<(u64, u64)> = [(old.account, id.account), (old.profile, id.profile)].into_iter().chain((0..GUARDIANS).map(place)).collect();
        let both = |b: Vec<u8>| swap_ids_le(swap_ids(b, &swaps), &swaps);
        let opt = |b: &mut Option<Vec<u8>>| *b = b.take().map(both);
        let mut characters = BTreeMap::new();
        for (from, to) in (0..GUARDIANS).map(place) {
            let Some(mut c) = r.characters.remove(&soid_key(from)).filter(|c| from == old.character || c.created || c.has_progress() || r.playing == Some(from)) else { continue };
            opt(&mut c.profile);
            opt(&mut c.profile_object);
            opt(&mut c.character);
            opt(&mut c.character_user_data);
            for i in &mut c.items {
                i.element = both(std::mem::take(&mut i.element));
            }
            for card in &mut c.roster {
                card.payload = both(std::mem::take(&mut card.payload));
            }
            c.profile_soid = id.profile;
            characters.insert(soid_key(to), c);
        }
        r.playing = r.playing.and_then(|p| (0..GUARDIANS).map(place).find(|(from, _)| *from == p)).map(|(_, to)| to)
            .filter(|to| characters.contains_key(&soid_key(*to)));
        opt(&mut r.account.payload);
        opt(&mut r.account.account_user_data);
        r.account_soid = id.account;
        r.player = player.clone();
        r.revision = 0;
        r.history.clear();
        r.characters = characters;
        Ok(r)
    })();
    match imported {
        Ok(r) => {
            tracing::warn!("      💾 player store: '{player}' ({:#x}) starts from a copy of their Guardian (D1_STORE_IMPORT)", id.account);
            Some(r)
        }
        Err(e) => {
            tracing::warn!("      ⛔ player store: '{player}' not imported ({e:#}); seeding from the fixtures");
            None
        }
    }
}

// ── a created Guardian ──────────────────────────────────────────────────────────────────────

const CARD_TAG: &str = "0x80801954";
const PEER_TAG: &str = "0x808017FD";

/// Decoded objects by (tag, payload): a codec run takes about two seconds, and the objects a create
/// edits are the same fixtures every time, so they are decoded once, ahead of the 501.
fn decoded_cache() -> &'static Mutex<std::collections::HashMap<(String, u64), Vec<u8>>> {
    static CACHE: OnceLock<Mutex<std::collections::HashMap<(String, u64), Vec<u8>>>> = OnceLock::new();
    CACHE.get_or_init(Default::default)
}

fn decoded(oracle: &str, tag: &str, payload: &[u8]) -> anyhow::Result<Vec<u8>> {
    use std::hash::{Hash, Hasher};
    let cache = decoded_cache();
    let mut h = std::collections::hash_map::DefaultHasher::new();
    payload.hash(&mut h);
    let key = (tag.to_string(), h.finish());
    if let Some(o) = cache.lock().map_err(|_| anyhow::anyhow!("poisoned"))?.get(&key) {
        return Ok(o.clone());
    }
    let object = crate::vendor::decode_object(oracle, tag, payload, "created")?;
    cache.lock().map_err(|_| anyhow::anyhow!("poisoned"))?.insert(key, object.clone());
    Ok(object)
}


/// Live swaps (equips are applied with the vendor state on, `D1_VENDOR_SALES`): look up the carried
/// items' art and decode the peer card and character object at start, in the background, so the
/// first swap waits for neither.
pub fn warm_loadout_cache() {
    if std::env::var_os("D1_VENDOR_SALES").is_none() {
        return;
    }
    let Some(m) = global() else { return };
    let objects: Vec<(&'static str, Vec<u8>)> = match m.lock() {
        Ok(s) => {
            let c = s.chr();
            let mut v: Vec<(&'static str, Vec<u8>)> = c.character.clone().map(|p| (CARD_TAG, p)).into_iter().collect();
            v.extend(c.roster.iter().filter(|r| r.name.starts_with("f0t1-")).map(|r| (PEER_TAG, r.payload.clone())));
            v
        }
        Err(_) => return,
    };
    std::thread::spawn(move || {
        let oracle = crate::vendor::oracle_path();
        for (tag, payload) in objects {
            let _ = decoded(&oracle, tag, &payload);
        }
    });
    warm_art_cache();
}

// ── the store ───────────────────────────────────────────────────────────────────────────────

pub struct Store {
    /// None: in memory only ([`Store::in_memory`], for tests and for streams without a disk).
    path: Option<PathBuf>,
    pub record: Record,
    /// The player's own character SOID ([`Identity::character`]), the first Guardian's.
    own: u64,
    /// The Guardian who plays: the record's key of [`Store::chr`].
    character: u64,
    /// [`guardians_allowed`].
    allowed: u64,
    pub curves: Curves,
    pub rewards: Rewards,
    pub refund_policies: RefundPolicies,
    /// Changes since the last save that wait for the periodic one.
    dirty: Vec<String>,
    /// The last save failed: what waits is tried again soon ([`RETRY`]), not at the next periodic save.
    unwritten: bool,
    /// A 501 was answered and its look is not saved yet: the gate reports created, the record does not
    /// until the look's save (`D1_CREATE_IF_NEW`). Never written to the file.
    pending_created: bool,
    /// Bumped by a 501 and by `start-over`: a look thread that began under an older one is discarded.
    generation: u64,
    /// The activity whose completion last paid Glimmer, and when (`adopt_edit`).
    glimmer_paid: Option<(u16, std::time::Instant)>,
    /// Items made or changed since they last went to the client ([`Store::unsent_items`]). Never written to the file.
    unsent: std::collections::BTreeSet<u64>,
    /// [`Account::acquired`] has flags the game was not sent yet.
    acquired_due: bool,
    /// The vendors' flags the game was last sent ([`crate::vendors::listed`]); None before its account was served.
    listed: Option<Vec<u16>>,
    /// The player a hosted "reset my Guardian" names, and the newest reset this copy was loaded after ([`crate::player_reset`]).
    reset_player: Option<String>,
    reset_at: u64,
}

/// A Guardian who does not play, after a change of what they hold.
pub struct OtherGuardian {
    pub character: u64,
    pub payload: Vec<u8>,
    pub object: Vec<u8>,
    /// The item that goes with it, and whether it goes to the vault (to who plays) or comes from there.
    pub moved: Option<(u64, bool)>,
}

/// What a vendor change (901, 403, 402) leaves: vendor.rs's state after it, encoded.
pub struct VendorCommit {
    /// Another Guardian of the account, changed in the same save (TIM).
    pub other: Option<OtherGuardian>,
    pub profile_payload: Vec<u8>,
    pub profile_object: Vec<u8>,
    pub account_payload: Vec<u8>,
    pub slots: BTreeMap<u16, (u16, u32)>,
    /// The vault's instances (slot -> instance), written with `slots`.
    pub slot_instances: BTreeMap<u16, u64>,
    pub next_item_soid: u64,
    pub refunds: Vec<Refund>,
    pub added: Option<(u64, Vec<u8>)>,
    pub removed: Option<u64>,
    /// Mission item tokens this change gives (`rewards::mission_items`): marked given in the same save as the item.
    pub mission_items: Vec<u32>,
    pub what: String,
}

impl Store {
    pub fn file_for(dir: &Path, account: u64) -> PathBuf {
        dir.join(format!("account-{account:016x}.json"))
    }

    /// A store with no file: saves only count revisions. What the other streams' tests can use.
    #[allow(dead_code)] // an entry point for streams I, M, J and H; not called by the responder yet
    pub fn in_memory(id: Identity, src: &Sources) -> Store {
        Store { path: None, record: seed(src, id.account, id.character, id.profile), own: id.character, character: id.character, allowed: guardians_allowed(),
                curves: Curves::load(), rewards: Rewards::load(), refund_policies: RefundPolicies::load(), dirty: Vec::new(), unwritten: false, pending_created: false, generation: 0, glimmer_paid: None, unsent: Default::default(), acquired_due: false, listed: None, reset_player: None, reset_at: 0 }
    }

    /// [`Store::open`] for a player named in `identities.json` (allocated on first sight).
    pub fn open_player(dir: &Path, player: &str, first: Identity, src: &Sources) -> anyhow::Result<Store> {
        let id = identity_for(dir, player, first)?;
        let mut s = Store::open(dir, id.account, id.character, id.profile, src)?;
        if s.record.player != player {
            s.record.player = player.to_string();
            s.save(&format!("player {player}"))?;
        }
        Ok(s)
    }

    /// Load the account's record, or seed it from `src` (and save) when there is none. A record
    /// without this character gets the character seeded beside the others.
    pub fn open(dir: &Path, account: u64, character: u64, profile_soid: u64, src: &Sources) -> anyhow::Result<Store> {
        let import = std::env::var_os("D1_STORE_IMPORT").filter(|p| !p.is_empty()).map(PathBuf::from);
        Self::open_importing(dir, account, character, profile_soid, src, import.as_deref())
    }

    /// [`Store::open`]; a player with no file yet, named in the `D1_STORE_IMPORT` TSV `import`, starts from
    /// a copy of their record there instead of the fixtures ([`import_record`]).
    pub fn open_importing(dir: &Path, account: u64, character: u64, profile_soid: u64, src: &Sources, import: Option<&Path>) -> anyhow::Result<Store> {
        std::fs::create_dir_all(dir)?;
        let path = Self::file_for(dir, account);
        let reset_player = filed_player(dir, &Identity { account, character, profile: profile_soid });
        let reset_at = match &reset_player {
            Some(p) => match crate::player_reset::lock(dir, Some(p))? {
                Some(_lock) => crate::player_reset::apply(dir, &path, p)?,
                None => crate::player_reset::asked(dir, p), // none waits
            },
            None => 0,
        };
        // A reset player starts afresh: not from a copy of the Guardian in another store.
        let import = import.filter(|_| reset_at == 0);
        let mut seeded = false;
        let record = if path.exists() {
            let (v, recovered) = read_json_recovering(&path)?;
            if let Some(r) = &recovered {
                tracing::warn!("      ⛔⛔ player store: {r}");
            }
            let legacy = characters_without_played(&v);
            let mut r = migrate(v).map_err(|e| anyhow::anyhow!("{}: {e}", path.display()))?;
            anyhow::ensure!(r.account_soid == account, "{} holds account {:#x}, not {account:#x}", path.display(), r.account_soid);
            for key in &legacy {
                if let Some(c) = r.characters.get_mut(key) {
                    c.played = c.legacy_progress();
                }
            }
            r
        } else {
            seeded = true;
            import
                .and_then(|tsv| import_record(tsv, dir, Identity { account, character, profile: profile_soid }))
                .unwrap_or_else(|| seed(src, account, character, profile_soid))
        };
        let playing = record.playing.filter(|c| record.characters.contains_key(&soid_key(*c))).unwrap_or(character);
        let mut s = Store { path: Some(path), record, own: character, character: playing, allowed: guardians_allowed(), curves: Curves::load(), rewards: Rewards::load(),
                            refund_policies: RefundPolicies::load(), dirty: Vec::new(), unwritten: false, pending_created: false, generation: 0, glimmer_paid: None, unsent: Default::default(), acquired_due: false, listed: None,
                            reset_player, reset_at };
        s.settle_guardians();
        s.note_acquired();
        if !s.record.characters.contains_key(&soid_key(s.character)) {
            let mut extra = BTreeMap::new();
            let chr = seed_character(src, Identity { account, character, profile: profile_soid }, &mut extra);
            s.record.characters.insert(soid_key(character), chr);
            s.save(&format!("character {character:#x} seeded from the fixtures"))?;
        } else if seeded {
            s.save("seeded from the fixtures")?;
        }
        let own = Identity { account, character, profile: profile_soid };
        if let Some(p) = s.record.account.payload.as_deref().and_then(|p| reowned_account(p, own)) {
            tracing::warn!("      💾 player store: {account:#x} held another player's account payload; its ids are this player's again");
            s.record.account.payload = Some(p);
            // A failed save must not keep the player out: the repaired payload is served either way.
            if let Err(e) = s.save("account payload: another player's ids replaced") {
                tracing::warn!("      ⛔ player store: the repaired account was not saved ({e:#})");
            }
        }
        Ok(s)
    }

    /// The record's file (None for an in-memory store).
    pub fn path(&self) -> Option<&Path> {
        self.path.as_deref()
    }

    pub fn chr(&self) -> &Character {
        &self.record.characters[&soid_key(self.character)]
    }

    pub fn chr_mut(&mut self) -> &mut Character {
        self.record.characters.get_mut(&soid_key(self.character)).expect("the character is seeded at open")
    }

    /// The SOID this store keys its character by (the 501 returns it under `D1_CREATE_IF_NEW`).
    pub fn character_soid(&self) -> u64 {
        self.character
    }

    fn is_guardian(&self, soid: u64) -> bool {
        self.record.characters.get(&soid_key(soid)).is_some_and(|c| c.created || c.has_progress())
    }

    /// The account's Guardians, the one who plays among them, in the order they are listed to the game.
    pub fn guardians(&self) -> Vec<u64> {
        (0..GUARDIANS).map(|n| self.own + GUARDIAN_STEP * n).filter(|c| *c == self.character || self.is_guardian(*c)).collect()
    }

    /// The SOID a Guardian made now gets, the first free one of the account's three; None when it has as many as it may.
    pub fn next_guardian(&self) -> Option<u64> {
        let (taken, free): (Vec<u64>, Vec<u64>) = (0..GUARDIANS).map(|n| self.own + GUARDIAN_STEP * n).partition(|c| self.is_guardian(*c));
        free.first().copied().filter(|_| (taken.len() as u64) < self.allowed)
    }

    /// The item instances in the account's vault.
    fn vaulted(&self) -> std::collections::BTreeSet<u64> {
        self.record.account.slot_instances.values().copied().collect()
    }

    /// The record as the file has it. The vault's items are with the Guardian who plays; while that is not the first one, the
    /// first has a copy of them in the file: a server from before there were three serves the first one, and finds the
    /// vault whole.
    fn filed(&self) -> std::borrow::Cow<'_, Record> {
        let mut filed = std::borrow::Cow::Borrowed(&self.record);
        let own = soid_key(self.own);
        if self.character != self.own && self.record.characters.contains_key(&own) {
            let vault = self.vaulted();
            let copies: Vec<Item> = self.chr().items.iter().filter(|i| vault.contains(&i.soid)).cloned().collect();
            if let Some(first) = filed.to_mut().characters.get_mut(&own) {
                first.items.retain(|i| !vault.contains(&i.soid));
                first.items.extend(copies);
            }
        }
        filed
    }

    /// After a load: the vault's items are with who plays, and one who was being made when the server stopped is nobody yet,
    /// so another Guardian plays.
    fn settle_guardians(&mut self) {
        self.gather_vault();
        if self.is_guardian(self.character) {
            return;
        }
        if let Some(played) = self.guardians().into_iter().find(|c| *c != self.character) {
            tracing::warn!("      💾 player store: {:#x} was never finished; {played:#x} plays", self.character);
            self.play_as(played);
            self.gather_vault();
        }
    }

    /// An item has one holder, and who plays has the vault's. What another one has of the same is the file's copy
    /// ([`Store::filed`]), or out of date, back from an older server that played the first one.
    fn gather_vault(&mut self) {
        let Some(playing) = self.record.characters.get(&soid_key(self.character)) else { return };
        let mut held: std::collections::BTreeSet<u64> = playing.items.iter().map(|i| i.soid).collect();
        let (vault, own, playing) = (self.vaulted(), self.own, self.character);
        let mut found = Vec::new();
        for other in (0..GUARDIANS).map(|n| own + GUARDIAN_STEP * n).filter(|c| *c != playing) {
            let Some(c) = self.record.characters.get_mut(&soid_key(other)) else { continue };
            let (vaulted, others): (Vec<Item>, Vec<Item>) = std::mem::take(&mut c.items).into_iter()
                .filter(|i| !held.contains(&i.soid)).partition(|i| vault.contains(&i.soid));
            c.items = others;
            held.extend(vaulted.iter().map(|i| i.soid));
            found.extend(vaulted);
        }
        self.chr_mut().items.extend(found);
    }

    /// `soid` plays from now on. The vault is the account's: its items' elements go along.
    fn play_as(&mut self, soid: u64) {
        let before = std::mem::replace(&mut self.character, soid);
        self.record.playing = (soid != self.own).then_some(soid);
        if before == soid {
            return;
        }
        let vault = self.vaulted();
        let mut carried = Vec::new();
        if let Some(c) = self.record.characters.get_mut(&soid_key(before)) {
            (carried, c.items) = std::mem::take(&mut c.items).into_iter().partition(|i| vault.contains(&i.soid));
        }
        let c = self.chr_mut();
        c.items.retain(|i| !carried.iter().any(|v| v.soid == i.soid));
        c.items.extend(carried);
        self.glimmer_paid = None;
        self.owe_all();
        GUARDIANS_CHANGED.fetch_add(1, Ordering::Relaxed);
    }

    /// 504: the player picked the Guardian `soid`. Whether another one plays now.
    pub fn choose(&mut self, soid: u64) -> anyhow::Result<bool> {
        if soid == self.character {
            return Ok(false);
        }
        anyhow::ensure!(self.guardians().contains(&soid), "no Guardian {soid:#x} on this account");
        self.finish_created(); // of the one before: its mark is not another's
        self.generation += 1; // and its look is not written over this one
        self.play_as(soid);
        Ok(true)
    }

    /// 502: the Guardian `soid` leaves the record; the vault stays. Another one plays then, or, when it was the last, the
    /// account is a new one's again ([`Store::start_over`]).
    fn remove_guardian(&mut self, soid: u64, src: &Sources) -> anyhow::Result<()> {
        let Some(other) = self.guardians().into_iter().find(|c| *c != soid) else {
            return self.start_over(src);
        };
        if soid == self.character {
            self.pending_created = false;
            self.generation += 1;
            self.play_as(other);
        }
        self.record.characters.remove(&soid_key(soid));
        // Twice, as start_over: the previous copy must not bring it back.
        self.save(&format!("Guardian {soid:#x} deleted"))?;
        self.save("Guardian deleted: the record kept as the previous copy")
    }

    /// `f` with the Guardian `soid` as the one who plays, for reading: nothing moves and nothing is noted.
    fn as_guardian<T>(&mut self, soid: u64, f: impl FnOnce(&mut Store) -> T) -> Option<T> {
        if !self.record.characters.contains_key(&soid_key(soid)) {
            return None;
        }
        let (before, pending) = (std::mem::replace(&mut self.character, soid), self.pending_created);
        self.pending_created = pending && soid == before;
        let out = f(self);
        (self.character, self.pending_created) = (before, pending);
        Some(out)
    }

    /// Whether the account already has a Guardian: one made through character creation, one whose
    /// 501 is waiting for its look's save, or (a record from before the `created` mark) one with real
    /// progress ([`Character::has_progress`]).
    pub fn any_created(&self) -> bool {
        self.pending_created || self.record.characters.values().any(|c| c.created || c.has_progress())
    }

    /// Whether creation is still open (under `D1_CREATE_IF_NEW`): nobody is created, or a 501's look
    /// is not saved yet. A zero key is never offered creation ([`offers_creation`]).
    pub fn creation_open(&self) -> bool {
        self.character != 0 && (self.pending_created || !self.any_created())
    }

    /// `D1_MESSAGES_SEEN=auto`: which of the game's one-time messages are old news to this Guardian. All
    /// of them to the ready-made one, who comes with everything open. Those of the first day to one who
    /// did a mission after the two that lead to the Tower. None to a new one, who gets each of them once.
    pub fn old_news(&self) -> crate::messages_seen::Marks {
        use crate::messages_seen::Marks;
        let c = self.chr();
        let opening = [crate::character_create::FIRST_ACTIVITY, TOWER_ARRIVAL];
        if create_if_new() && self.creation_open() {
            Marks::None
        } else if !c.created {
            Marks::All
        } else if c.completions.keys().any(|i| !opening.contains(i)) {
            Marks::FirstDay
        } else {
            Marks::None
        }
    }

    pub fn generation(&self) -> u64 {
        self.generation
    }

    /// The 501 was answered: the gate reports created now; the record gets the mark with the look's
    /// save ([`Store::finish_created`]), so a kill between the two leaves no created Guardian with the
    /// fixture look. The new Guardian, the first included, starts from `src` (17 Dec: it wore the old one's
    /// gear) and plays; the others stay as they are. The caller asks [`Store::next_guardian`] first: with none
    /// free the one who plays is kept as a copy and replaced. Returns the generation the look thread must still match.
    pub fn begin_created(&mut self, src: &Sources) -> u64 {
        let account = &self.record.account;
        let before = made_in(&account.attributes);
        let made = if self.any_created() || before > 0 || !account.slot_instances.is_empty() { before + 1 } else { 0 };
        if made > 0 {
            self.record.account.attributes.insert(ATTR_MADE.to_string(), made.into());
        }
        let soid = self.next_guardian().unwrap_or(self.character);
        if self.is_guardian(soid) {
            if let Err(e) = self.keep_earlier_guardian() {
                tracing::warn!("      ⛔ player store: the earlier Guardian was not kept ({e:#})");
            }
        }
        // A first Guardian too: the session's own seed can be the geared one (the shared set's is).
        let id = Identity { character: soid, ..self.identity() };
        let mut new = seed_guardian(src, id, made);
        // Of the one it replaces, the vault's items stay.
        let vault = self.vaulted();
        if let Some(old) = self.record.characters.remove(&soid_key(soid)) {
            new.items.extend(old.items.into_iter().filter(|i| vault.contains(&i.soid)));
        }
        self.record.characters.insert(soid_key(soid), new);
        crate::social_hooks::forget_side(soid); // of whoever had this place before
        self.play_as(soid);
        self.owe_all();
        self.pending_created = true;
        self.generation += 1;
        self.generation
    }

    /// The starting profile gets the completion progressions while the 501 is still unanswered. The look's save adds them as
    /// well, but takes seconds, and a client that fetched the empty table first crashed at eboot+0x573a73
    /// ([`seed_created_progressions`]). A failure leaves the profile as it was, for the look's save to fill.
    pub fn seed_starting_progressions(
        &mut self,
        decode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>,
        encode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>,
    ) {
        let Some(payload) = self.chr().profile.clone() else { return };
        let mut said = String::new();
        let seeded = decode(&payload).and_then(|mut object| {
            said = seed_created_progressions(&mut object);
            anyhow::ensure!(!said.starts_with('⛔'), "{said}");
            encode(&object)
        });
        match seeded {
            Ok(p) => {
                self.chr_mut().profile = Some(p);
                tracing::info!("      {said}");
            }
            Err(e) => tracing::warn!("      ⛔ player store: the starting profile's progressions wait for the look ({e:#})"),
        }
    }

    /// The look's save is about to be written (or failed): the mark goes into the same save.
    pub fn finish_created(&mut self) {
        if self.pending_created {
            self.pending_created = false;
            self.chr_mut().created = true;
        }
    }

    /// Before a new Guardian replaces one that was played: the whole record goes to
    /// `<record>.earlier-<unix>`, so it can be restored by hand. Returns whether there was one,
    /// or an error when it could not be kept.
    fn keep_earlier_guardian(&self) -> anyhow::Result<bool> {
        if !self.record.characters.values().any(|c| c.created || c.has_progress()) {
            return Ok(false);
        }
        if let Some(path) = &self.path {
            let copy = sidecar(path, &format!("earlier-{}", unix_now()));
            atomic_write(&copy, &serde_json::to_vec_pretty(&self.filed())?)?;
            tracing::warn!("      💾 player store: the earlier Guardian is kept as {}", copy.display());
        }
        Ok(true)
    }

    /// The Guardian just created replaces the one this record held: its missions and level go with it.
    /// The client starts a new Guardian on A Guardian Rises, and the hosted pick gate reads
    /// `completions` to tell a new Guardian from a saved one. Reputation is kept.
    fn forget_earlier_guardian(&mut self) {
        let c = self.chr_mut();
        c.current = None;
        c.completions.clear();
        c.started.clear();
        c.checkpoints.clear();
        c.lockouts.clear();
        c.next_activity = None;
        c.attributes.remove(crate::rewards::mission_items::ATTR_GIVEN);
        c.attributes.remove(crate::rewards::mission_items::ATTR_EARNED);
    }

    /// A 501 answered with no look thread (the D1_INV_BODY_501 path): mark created and save at once.
    /// A no-op when the account already has a Guardian or a 501's look is pending, and it never
    /// bumps the generation.
    pub fn mark_created(&mut self) -> anyhow::Result<()> {
        if self.any_created() {
            return Ok(());
        }
        self.chr_mut().created = true;
        self.save("character created (501)")
    }

    /// A 501 whose look cannot be written (the request did not decode): persist the pending mark now.
    pub fn persist_created(&mut self) -> anyhow::Result<()> {
        self.pending_created = false;
        self.chr_mut().created = true;
        self.save("character created (501, no look)")
    }

    /// `start-over`: every character leaves the record and no created mark remains. The character
    /// slot the store needs to stay valid is re-seeded from the fixtures, uncreated (the state of a
    /// new account, which is not served while creation is offered). Saved twice so `.prev` holds the
    /// cleared record too and a recovery cannot bring the old characters back.
    pub fn start_over(&mut self, src: &Sources) -> anyhow::Result<()> {
        if self.any_created() {
            let made = made_in(&self.record.account.attributes) + 1; // whoever is made next is not taken for the one before
            self.record.account.attributes.insert(ATTR_MADE.to_string(), made.into());
        }
        self.pending_created = false;
        self.generation += 1; // a look thread still running is discarded
        let id = self.identity();
        // The vault stays with the account, so its items do.
        let vault = self.vaulted();
        let kept = std::mem::take(&mut self.record.characters).into_values().flat_map(|c| c.items).filter(|i| vault.contains(&i.soid));
        let mut fresh = seed_character(src, id, &mut BTreeMap::new());
        let kept: Vec<Item> = kept.filter(|k| !fresh.items.iter().any(|i| i.soid == k.soid)).collect();
        fresh.items.extend(kept);
        (self.character, self.record.playing) = (self.own, None);
        self.record.characters.insert(soid_key(self.character), fresh);
        self.owe_all();
        self.save("start-over: every character removed")?;
        self.save("start-over: cleared record kept as the previous copy")
    }

    /// The flags of what the Guardians and the vault hold now, kept for good.
    fn note_acquired(&mut self) {
        let made: Vec<&Character> = self.record.characters.values().filter(|c| c.created || c.has_progress()).collect();
        if made.is_empty() {
            return; // the seed a new account has until its first Guardian is made
        }
        let a = &self.record.account;
        let held = made.into_iter().filter_map(|c| c.summary.as_ref()).flat_map(|s| s.inventory.iter().map(|i| i.1));
        let new = crate::acquired::flags(held.chain(a.slots.values().map(|s| s.0)));
        if !new.is_subset(&a.acquired) {
            self.record.account.acquired.extend(new);
            self.acquired_due = crate::acquired::enabled();
        }
    }

    /// The flags the played character's vendors read now.
    fn listed_now(&self) -> Vec<u16> {
        let now = unix_now();
        let mut out = crate::vendors::listed::flags(&self.chr().attributes, |name| PlayerStore::reputation(self, name).map(|r| r.1), now as i64);
        out.extend(crate::investment::starter_quest::late_offers(self, now).into_iter().flatten());
        let profile = self.chr().profile_object.as_deref().unwrap_or_default();
        out.extend(crate::investment::hand_ins::flags(profile));
        out.extend(crate::vendors::listed::off_in_the_tower(crate::investment::starter_quest::last_space().and_then(activity_index_of), profile));
        // Only here: in the 50 a relic's stayed on until the next loading, and the Gunsmith went on asking for what he had.
        out.extend(crate::investment::sleeper::flags(profile));
        // These are in the 50 of the 503 too, but that one only goes out with the next loading.
        out.extend(crate::investment::starter_quest::offer_flags(self));
        // The week's modifiers, which find no room in the 50 once the story is done: the Heroic strikes' card named none.
        if crate::modifier_flags_on() {
            out.extend(d1_bap::modifier_weeks::flags(now as i64));
        }
        // Last: there are 130 of them, and one that finds no place comes when another has been taken.
        out.extend(crate::investment::starter_quest::kiosk_flags(self));
        let mut seen = std::collections::BTreeSet::new();
        out.retain(|f| seen.insert(*f));
        out.truncate(crate::vendors::listed::PLACES);
        out
    }

    /// The same, when the game was sent others: a package waits or is taken, Xûr comes or goes.
    fn listed_due(&self) -> Option<Vec<u16>> {
        let sent = self.listed.as_ref()?;
        Some(self.listed_now()).filter(|now| now != sent)
    }

    /// A Guardian found what sets the account flag `sub`: kept for good. Whether it is new.
    fn note_found(&mut self, sub: u16) -> bool {
        let new = self.record.account.acquired.insert(sub);
        self.acquired_due |= new && crate::acquired::enabled();
        new
    }

    /// Persist now (with whatever was waiting for the periodic save): [`atomic_write`]. When that fails the change
    /// waits, and is tried again ([`RETRY`]).
    pub fn save(&mut self, what: &str) -> anyhow::Result<()> {
        let done = self.write(what);
        if done.is_err() && self.dirty.len() < HISTORY {
            self.touch(what);
        }
        done
    }

    /// [`Store::save`] for a change nobody can be asked for again (a reward, a purchase that is paid): it holds also when
    /// it can't be written now, and what follows it (its push, the next step) goes ahead.
    pub fn save_or_later(&mut self, what: &str) {
        if let Err(e) = self.save(what) {
            tracing::error!("      ⛔ player store: {what}: not written yet ({e:#}); kept, and tried again every {RETRY:?}");
        }
    }

    /// The changes `f` makes, all of them or none: when a step fails, the ones before it are undone, so that no later save
    /// writes half an action. `f` saves last.
    pub fn whole<T>(&mut self, f: impl FnOnce(&mut Store) -> anyhow::Result<T>) -> anyhow::Result<T> {
        let before = (self.record.clone(), self.dirty.clone(), self.unsent.clone());
        let done = f(self);
        if done.is_err() {
            (self.record, self.dirty, self.unsent) = before;
        }
        done
    }

    fn write(&mut self, what: &str) -> anyhow::Result<()> {
        let done = self.write_record(what);
        self.unwritten = done.is_err();
        done
    }

    fn write_record(&mut self, what: &str) -> anyhow::Result<()> {
        let lock = match self.path.as_deref().and_then(Path::parent) {
            Some(dir) => crate::player_reset::lock(dir, self.reset_player.as_deref())?,
            None => None,
        };
        // Reset since this copy was loaded: it is the old Guardian, never written again.
        if self.stale() {
            drop(lock);
            return self.reload();
        }
        self.note_acquired();
        self.record.revision += 1;
        let what = match self.dirty.len() {
            0 => what.to_string(),
            n => format!("{what} (+{n} pending: {})", self.dirty.join("; ")),
        };
        let excess = (self.record.history.len() + 1).saturating_sub(HISTORY);
        self.record.history.drain(..excess);
        self.record.history.push(Change { revision: self.record.revision, at: unix_now(), what: what.clone() });
        if let Some(path) = &self.path {
            let written = serde_json::to_vec_pretty(&self.filed()).map_err(anyhow::Error::from).and_then(|b| atomic_write(path, &b));
            if let Err(e) = written {
                // Tries that fail for an hour must not push the real changes out of the short list.
                self.record.history.pop();
                return Err(e);
            }
            tracing::warn!("      💾 player store r{}: {what}", self.record.revision);
        }
        self.dirty.clear();
        Ok(())
    }

    /// Whether a reset was asked for after this copy was loaded.
    fn stale(&self) -> bool {
        match (self.path.as_deref().and_then(Path::parent), &self.reset_player) {
            (Some(dir), Some(p)) => crate::player_reset::asked(dir, p) > self.reset_at,
            _ => false,
        }
    }

    /// Drop this copy, waiting changes included, and load what the reset leaves: a new record.
    fn reload(&mut self) -> anyhow::Result<()> {
        let dir = self.path.as_deref().and_then(Path::parent).ok_or_else(|| anyhow::anyhow!("an in-memory store"))?.to_path_buf();
        let id = self.identity();
        let generation = self.generation + 1; // a look thread of the old Guardian is discarded
        let mut fresh = Store::open(&dir, id.account, id.character, id.profile, &Sources::from_env())?;
        fresh.generation = generation;
        fresh.record.player = fresh.reset_player.clone().unwrap_or_default();
        *self = fresh;
        if id == crate::players::primary() {
            crate::reset_created_state();
        }
        if self.encode_raw_items(encode_item) > 0 {
            self.save("item(s) stored raw are encoded")?;
        }
        Ok(())
    }

    /// A change the periodic save picks up.
    pub fn touch(&mut self, what: &str) {
        self.dirty.push(what.to_string());
    }

    #[allow(dead_code)] // tests, and streams checking before a save
    pub fn is_dirty(&self) -> bool {
        !self.dirty.is_empty()
    }

    /// Save for a session event (signout, disconnect, shutdown): only when something is waiting,
    /// so a second event in a row writes nothing. Returns whether it wrote.
    pub fn save_if_dirty(&mut self, what: &str) -> anyhow::Result<bool> {
        if self.dirty.is_empty() {
            return Ok(false);
        }
        self.write(what)?;
        Ok(true)
    }

    /// The periodic save: saves only when something is waiting.
    pub fn flush(&mut self) -> anyhow::Result<bool> {
        self.save_if_dirty("periodic save")
    }

    /// A profile payload the client now has (or will on the next echo). A new payload makes the
    /// decoded object unknown until [`Store::adopt_object`] supplies it. Returns whether it changed.
    pub fn set_profile(&mut self, payload: &[u8], source: &str) -> bool {
        let c = self.chr_mut();
        if c.profile.as_deref() == Some(payload) {
            return false;
        }
        c.profile = Some(payload.to_vec());
        c.profile_source = source.to_string();
        if matches!(source, "vendor" | "loot" | "control" | "push") {
            c.played = true;
        }
        if let Some(o) = c.profile_object.take() {
            c.replaced_object = Some(o);
        }
        c.profile_stale = false;
        true
    }

    pub fn put_item(&mut self, soid: u64, element: &[u8]) {
        // A zero-length element would overwrite the good one and fail every inspect of this Guardian (#1371).
        if element.is_empty() {
            tracing::warn!("      ⛔ item {soid:#x}: an empty element is not stored; the stored one stays");
            return;
        }
        let items = &mut self.chr_mut().items;
        match items.iter_mut().find(|i| i.soid == soid) {
            Some(i) => i.element = element.to_vec(),
            None => items.push(Item { soid, element: element.to_vec(), attributes: BTreeMap::new() }),
        }
        self.unsent.insert(soid);
    }

    /// A reseeded Guardian: the client may lack any of its items (the one before may have dismantled one).
    fn owe_all(&mut self) {
        self.unsent = self.chr().items.iter().map(|i| i.soid).collect();
    }

    /// The held items the client has not been sent as they are now: no profile may leave before them, as one that
    /// equips an item the game lacks crashes it (#670). A raw element is never sent ([`is_raw_element`]).
    pub fn unsent_items(&self) -> Vec<(u64, Vec<u8>)> {
        let unsent = self.chr().items.iter().filter(|i| self.unsent.contains(&i.soid) && !is_raw_element(i.soid, &i.element));
        unsent.map(|i| (i.soid, i.element.clone())).collect()
    }

    /// The client has these. One changed since it was written stays unsent.
    pub fn mark_sent<'a>(&mut self, items: impl IntoIterator<Item = (u64, &'a [u8])>) {
        for (soid, element) in items {
            if self.chr().items.iter().any(|i| i.soid == soid && i.element == element) {
                self.unsent.remove(&soid);
            }
        }
    }

    /// Encode every held item that is still the raw struct ([`is_raw_element`]), of every character: the client drops
    /// the connection at sign-on on one. A reward for a full bucket used to stay raw. Returns how many were encoded;
    /// one that does not encode is logged and stays (it is not served, [`is_raw_element`]).
    pub fn encode_raw_items(&mut self, encode: impl Fn(&[u8]) -> anyhow::Result<Vec<u8>>) -> usize {
        let mut done = 0;
        for i in self.record.characters.values_mut().flat_map(|c| c.items.iter_mut()).filter(|i| is_raw_element(i.soid, &i.element)) {
            match encode(&i.element) {
                Ok(e) if !e.is_empty() => {
                    i.element = e;
                    done += 1;
                }
                Ok(_) => tracing::warn!("      ⛔ item {:#x}: its raw element encoded to nothing; not served", i.soid),
                Err(e) => tracing::warn!("      ⛔ item {:#x}: its raw element did not encode ({e:#}); not served", i.soid),
            }
        }
        done
    }

    pub fn remove_item(&mut self, soid: u64) {
        self.unsent.remove(&soid);
        self.chr_mut().items.retain(|i| i.soid != soid);
    }

    /// Replace roster cards by name (a loot grant's peer cards), keeping the order sorted.
    pub fn put_cards(&mut self, cards: Vec<(String, Vec<u8>)>) {
        let roster = &mut self.chr_mut().roster;
        for (name, payload) in cards {
            match roster.iter_mut().find(|c| c.name == name) {
                Some(c) => c.payload = payload,
                None => roster.push(Card { name, payload }),
            }
        }
        roster.sort_by(|a, b| a.name.cmp(&b.name));
    }

    pub fn commit_vendor(&mut self, c: VendorCommit) -> anyhow::Result<Vec<String>> {
        if let Some(o) = c.other {
            let summary = summarize(&o.object, &self.curves);
            let key = soid_key(o.character);
            anyhow::ensure!(o.character != self.character && self.record.characters.contains_key(&key), "no other Guardian {:#x}", o.character);
            if let Some((soid, to_vault)) = o.moved {
                self.unsent.remove(&soid);
                let (from, to) = if to_vault { (key.clone(), soid_key(self.character)) } else { (soid_key(self.character), key.clone()) };
                let items = self.record.characters.get_mut(&from).map(|c| &mut c.items);
                let item = items.and_then(|i| i.iter().position(|i| i.soid == soid).map(|at| i.remove(at)));
                let to = &mut self.record.characters.get_mut(&to).ok_or_else(|| anyhow::anyhow!("nobody plays"))?.items;
                to.retain(|i| i.soid != soid);
                to.extend(item);
            }
            if let Some(who) = self.record.characters.get_mut(&key) {
                (who.profile, who.profile_object, who.summary) = (Some(o.payload), Some(o.object), Some(summary));
                who.profile_source = "vendor".into();
            }
        }
        self.set_profile(&c.profile_payload, "vendor");
        self.mark_mission_items(&c.mission_items);
        let events = self.adopt_object(&c.profile_payload, c.profile_object)?;
        if let Some((soid, element)) = &c.added {
            self.put_item(*soid, element);
        }
        if let Some(soid) = c.removed {
            self.remove_item(soid);
        }
        let a = &mut self.record.account;
        a.payload = Some(c.account_payload);
        a.slots = c.slots;
        // Only the slots that still hold something keep an instance.
        a.slot_instances = c.slot_instances.into_iter().filter(|(slot, _)| a.slots.contains_key(slot)).collect();
        a.next_item_soid = Some(c.next_item_soid);
        a.refunds = c.refunds;
        self.save_or_later(&c.what);
        Ok(events)
    }

    /// Note `tokens` as given to this character (`rewards::mission_items::ATTR_GIVEN`); the caller saves.
    pub(crate) fn mark_mission_items(&mut self, tokens: &[u32]) {
        use crate::rewards::mission_items::{given, ATTR_GIVEN};
        if tokens.is_empty() {
            return;
        }
        let mut all = given(self.chr().attributes.get(ATTR_GIVEN));
        all.extend_from_slice(tokens);
        self.chr_mut().attributes.insert(ATTR_GIVEN.to_string(), serde_json::json!(all));
    }

    /// Unlock flags: add and clear (the container holds 50). Without a served list (the
    /// responder's default set) there is nothing to change.
    pub fn change_unlock_flags(&mut self, add: &[u16], clear: &[u16]) -> anyhow::Result<String> {
        if add.is_empty() && clear.is_empty() {
            return Ok(String::new());
        }
        let list = self.record.account.unlock_flags.as_mut()
            .ok_or_else(|| anyhow::anyhow!("no served unlock-flag list (D1_UNLOCK_FLAGS) to change"))?;
        let before = list.clone();
        list.retain(|f| !clear.contains(f));
        for f in add {
            if !list.contains(f) {
                list.push(*f);
            }
        }
        if list.len() > 50 {
            *list = before;
            anyhow::bail!("more than 50 unlock flags; unchanged");
        }
        // Known from now on, so that with_later_flags doesn't bring a cleared one back.
        if let Some(seeded) = self.record.seeded_from.get_mut("D1_UNLOCK_FLAGS") {
            let known = parse_unlock_flags(seeded).unwrap_or_default();
            for f in clear.iter().filter(|f| !known.contains(f)) {
                seeded.push_str(&format!(",{f}"));
            }
        }
        Ok(format!("unlock flags +{add:?} -{clear:?}"))
    }

    /// The decoded image of `payload`: becomes the edit object if `payload` is still the served
    /// profile, refreshes the summary, and reports what the change means: an activity started, or
    /// completed (its reward's unlock flags and reputation then apply). The store's reputation is
    /// then folded into the object ([`Store::sync_reputation`]); if that changed it, the object is
    /// stale and the caller pushes it.
    pub fn adopt_object(&mut self, payload: &[u8], object: Vec<u8>) -> anyhow::Result<Vec<String>> {
        anyhow::ensure!(object.len() == layout::OBJECT_BYTES, "a {}-byte profile object", object.len());
        if self.chr().profile.as_deref() != Some(payload) {
            return Ok(vec!["a decoded profile that is no longer the served one: ignored".into()]);
        }
        let mut object = object;
        // D1_LIGHT_FROM_GEAR: a delivered profile with the override is cleared in the object; the
        // object is then stale, so the next push or serve re-encodes it without the override.
        let light_cleared = light_from_gear() && clear_stat_override(&mut object);
        let new = summarize(&object, &self.curves);
        let revision = self.record.revision + 1;
        let old = self.chr().summary.clone();
        // The new object first, so a completion's reputation lands in it rather than in the
        // object it replaces.
        let c = self.chr_mut();
        c.profile_object = Some(object);
        c.summary = Some(new.clone());
        if light_cleared {
            c.profile_stale = true;
            log_light_override_off();
        }
        let mut events = Vec::new();
        let was = old.as_ref().and_then(|o| o.activity);
        if let Some((activity, completed)) = new.activity {
            if !completed && was != Some((activity, false)) {
                self.chr_mut().current = Some(Current { activity, xp_at_start: new.xp });
                self.chr_mut().started.insert(activity, revision);
                events.push(format!("activity {activity} started at {} XP", new.xp));
            }
            if completed && was != Some((activity, true)) {
                self.chr_mut().current = None;
                events.extend(self.record_completion(activity, new.xp, new.level, revision));
            }
        }
        match self.sync_reputation() {
            Ok(true) => events.push("the store's reputation was folded into the profile (push due)".into()),
            Ok(false) => {}
            Err(e) => events.push(format!("⛔ reputation not folded into the profile: {e}")),
        }
        Ok(events)
    }

    /// [`Store::adopt_object`] for a delivered push, and the equips that push made. None when the
    /// payload is no longer the served one, or when its object was already known (the vendor's own
    /// commit, whose equip request follows it).
    fn adopt_pushed(&mut self, payload: &[u8], object: Vec<u8>) -> anyhow::Result<(Vec<String>, Vec<(u64, u16, usize)>)> {
        let first = self.chr().profile_object.is_none() && self.chr().profile.as_deref() == Some(payload);
        let events = self.adopt_object(payload, object)?;
        let c = self.chr();
        let equips = match (&c.replaced_object, &c.profile_object) {
            (Some(before), Some(after)) if first => newly_equipped(before, after),
            _ => Vec::new(),
        };
        Ok((events, equips))
    }

    /// What Radiant Light adds to this character's experience now, in per cent.
    fn radiant_light(&self) -> u32 {
        radiant_light::per_cent(|k| self.character_attribute(k))
    }

    /// One completion of `activity` in the record: its count, its reward row's unlock flags and
    /// reputation. Called when field [6] shows it completed, and for a completion aside
    /// ([`Command::CompleteAside`]), which leaves field [6] alone.
    fn record_completion(&mut self, activity: u16, xp: u64, level: u32, revision: u64) -> Vec<String> {
        let mut events = Vec::new();
        let kind = crate::tables::tables().activities.get(&activity).and_then(|a| crate::rewards::tables::tables().activities.get(&a.hash));
        if kind.is_some_and(|a| a.is_nightfall()) {
            let (key, week) = radiant_light::lit(unix_now());
            self.set_character_attribute(key, week);
            let c = self.chr_mut();
            if let Some(o) = c.profile_object.as_mut() {
                radiant_light::show(o, true);
                c.profile_stale = true;
            }
            events.push("Radiant Light until the weekly reset".into());
        }
        let entry = self.chr_mut().completions.entry(activity).or_default();
        entry.count += 1;
        entry.xp_after = xp;
        entry.revision = revision;
        events.push(format!("activity {activity} completed ({xp} XP, level {level})"));
        if let Some(r) = self.rewards.0.get(&activity).cloned() {
            match self.change_unlock_flags(&r.unlock_add, &r.unlock_clear) {
                Ok(w) if !w.is_empty() => events.push(w),
                Ok(_) => {}
                Err(e) => events.push(format!("⛔ {e}")),
            }
            let strike = kind.is_some_and(|a| a.is_strike());
            for (name, amount) in &r.reputation {
                let amount = if strike { reputation_boost::boosted(self, name, *amount) } else { *amount };
                events.push(self.add_reputation(name, amount));
            }
            if r.status != "sourced" {
                events.push(format!("reward row {activity} is a {}: {}", r.status, r.source));
            }
        }
        events
    }

    /// Whether `activity` was completed in its current run: a completion recorded at or after the
    /// revision it last started at (any completion, when it never started in this record). Run
    /// fg2j: the one-slot field [6] check let the grant complete 165 a second time, with its XP,
    /// once the stand-in's completion of 164 had replaced 165's record.
    pub fn completed_this_run(&self, activity: u16) -> bool {
        let c = self.chr();
        match (c.completions.get(&activity), c.started.get(&activity)) {
            (Some(done), Some(start)) => done.revision >= *start,
            (Some(_), None) => true,
            (None, _) => false,
        }
    }

    /// `D1_LIGHT_FROM_GEAR` at sign-on: the stored profile without its stat override. The decoded
    /// object is edited and marked stale (the caller re-encodes); with only the payload, it is
    /// decoded first. A profile that does not decode is served as stored. Returns whether the
    /// profile changed.
    pub fn clear_light_override_at_signon(&mut self, decode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> bool {
        if !light_from_gear() {
            return false;
        }
        let mut object = match (self.chr().profile_object.clone(), self.chr().profile.clone()) {
            (Some(o), _) => o,
            (None, Some(p)) => match decode(&p) {
                Ok(o) if o.len() == layout::OBJECT_BYTES => o,
                Ok(o) => {
                    tracing::warn!("      ⛔ player store: the stored profile decoded to {} bytes, not {}; its Light override stays", o.len(), layout::OBJECT_BYTES);
                    return false;
                }
                Err(e) => {
                    tracing::warn!("      ⛔ player store: the stored profile did not decode ({e:#}); its Light override stays");
                    return false;
                }
            },
            (None, None) => return false,
        };
        if !clear_stat_override(&mut object) {
            return false;
        }
        let c = self.chr_mut();
        c.profile_object = Some(object);
        c.profile_stale = true;
        log_light_override_off();
        true
    }

    /// Fold the store's reputation into the decoded profile through each curve's exported runtime
    /// index (#322's `progression-index.tsv`). The store's total is authoritative: an object that
    /// lacks it (an older payload delivered late, a vendor's profile) gets it back. Pending grants,
    /// made while no object was decoded, are deltas on top of what the object already holds, so a
    /// seeded profile's own reputation is kept. Works on a copy, so a full progression table or an
    /// unrepresentable total changes nothing. Returns whether the object changed (it is then
    /// stale). Without a decoded object nothing happens and pending grants keep waiting.
    pub fn sync_reputation(&mut self) -> anyhow::Result<bool> {
        let Some(mut object) = self.chr().profile_object.clone() else { return Ok(false) };
        if self.chr().progress.is_empty() {
            return Ok(false);
        }
        let entries = progression::progressions(&object);
        let mut applied = Vec::new();
        for (name, saved) in &self.chr().progress {
            let Some(index) = self.curves.by_name(name).and_then(|c| c.runtime_index) else { continue };
            let pending = self.chr().reputation_pending.get(name).copied().unwrap_or(0);
            let native = entries.get(&index).map(|p| u64::from(p.0));
            let total = saved.saturating_sub(pending).max(native.unwrap_or(0)).checked_add(pending)
                .and_then(|t| u32::try_from(t).ok())
                .ok_or_else(|| anyhow::anyhow!("{name}: reputation overflow"))?;
            if native != Some(u64::from(total)) {
                progression::set_progress(&mut object, index, total)?;
            }
            applied.push((name.clone(), total));
        }
        let changed = self.chr().profile_object.as_ref() != Some(&object);
        let summary = summarize(&object, &self.curves);
        let c = self.chr_mut();
        c.profile_object = Some(object);
        c.summary = Some(summary);
        c.profile_stale |= changed;
        for (name, total) in applied {
            c.reputation_pending.remove(&name);
            c.progress.insert(name, u64::from(total));
        }
        Ok(changed)
    }

    /// D1 `D1_CHARACTER_USER_DATA`: the kept 702 image into the profile object before it is served
    /// (decoded from the payload when no object is held); flags a re-encode when it changed.
    pub fn apply_character_user_data_at_signon(&mut self, decode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> bool {
        if !crate::character_user_data::enabled() {
            return false;
        }
        let Some(image) = self.chr().character_user_data.clone() else { return false };
        let mut object = match self.chr().profile_object.clone() {
            Some(o) => o,
            None => {
                let Some(payload) = self.chr().profile.clone() else { return false };
                match decode(&payload) {
                    Ok(o) => o,
                    Err(e) => {
                        tracing::warn!("      ⛔ player store: the stored profile did not decode for the character user data ({e:#})");
                        return false;
                    }
                }
            }
        };
        if object.len() != layout::OBJECT_BYTES || !crate::character_user_data::apply(&mut object, &image) {
            return false;
        }
        let c = self.chr_mut();
        c.profile_object = Some(object);
        c.profile_stale = true;
        tracing::warn!("      💾 D1_CHARACTER_USER_DATA: the kept character user data goes out with the profile");
        true
    }

    /// `D1_PROFILE_UNLOCKS`: the character's profile carries the fixed flags only the Director reads
    /// ([`crate::frontier::write_unlocks`]). Flags a re-encode when that changed it.
    pub fn carry_unlocks_at_signon(&mut self, decode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> bool {
        if !crate::frontier::in_profile_enabled() {
            return false;
        }
        let Some(list) = fixed_unlocks(self) else { return false };
        let object = self.chr().profile_object.clone().map(Ok).or_else(|| self.chr().profile.as_deref().map(decode));
        let mut object = match object {
            Some(Ok(o)) => o,
            Some(Err(e)) => {
                tracing::warn!("      ⛔ player store: the stored profile did not decode for the unlock flags ({e:#})");
                return false;
            }
            None => return false,
        };
        let list = without_level_40(list, progression::character_level(&object));
        if object.len() != layout::OBJECT_BYTES || !crate::frontier::write_unlocks(&mut object, &list) {
            return false;
        }
        let c = self.chr_mut();
        c.profile_object = Some(object);
        c.profile_stale = true;
        true
    }

    /// D1 `D1_UNLOCK_SLOTS` (on; `0` turns it off): the game's own rule, a weapon slot opens the first time
    /// the character holds a weapon for it ([`crate::vendors::purchase::open_weapon_slot`], #776). A
    /// store saved before the pickup rule existed can hold a special or heavy weapon behind a padlock.
    /// At sign-on the stored inventory is read: a slot whose weapon bucket (0x02 primary, 0x03 special,
    /// 0x04 heavy) holds an item gets its completion sub set to 2 ([`unlock_slots`]); an empty bucket
    /// stays padlocked. Flags a re-encode when one changed.
    pub fn unlock_slots_at_signon(&mut self, decode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> bool {
        if !unlock_slots_enabled() {
            return false;
        }
        if let Some(m) = self.chr().summary.as_ref() {
            let held = |bucket: u8| weapon_bucket_slots(bucket).is_some_and(|r| m.inventory.iter().any(|(slot, content, ..)| {
                r.contains(slot) && crate::vendors::purchase::opens_its_slot(*content)
            }));
            let open = |bucket: u8| {
                crate::vendors::purchase::weapon_slot_sub(bucket).is_some_and(|(sub, _)| m.completion_subs.get(&sub) == Some(&2))
            };
            if WEAPON_BUCKETS.iter().all(|&b| open(b) || !held(b)) {
                return false;
            }
        }
        let mut object = match self.chr().profile_object.clone() {
            Some(o) => o,
            None => {
                let Some(payload) = self.chr().profile.clone() else { return false };
                match decode(&payload) {
                    Ok(o) => o,
                    Err(e) => {
                        tracing::warn!("      ⛔ player store: the stored profile did not decode for the weapon slots ({e:#})");
                        return false;
                    }
                }
            }
        };
        if !unlock_slots(&mut object) {
            return false;
        }
        let c = self.chr_mut();
        c.profile_object = Some(object);
        c.profile_stale = true;
        tracing::warn!("      🔓 D1_UNLOCK_SLOTS: the weapon slots the inventory holds an item for are open");
        true
    }

    /// The worn instances (equipped index, instance) that no inventory slot of the summary's profile holds.
    pub fn worn_unheld(&self) -> Vec<(u8, u64)> {
        let Some(m) = self.chr().summary.as_ref() else { return Vec::new() };
        m.equipped.iter().filter(|(_, soid)| !m.inventory.iter().any(|(_, _, held, _)| held == *soid)).filter_map(|(i, soid)| Some((*i, u64::from_str_radix(soid.trim_start_matches("0x"), 16).ok()?))).collect()
    }

    /// Sign-on: a worn item no inventory slot holds gets a free slot of its bucket (#2424). 56578 loads the talent grids
    /// of the items in the inventory slots (`0x554D20`), but fills the Director only when the grid of every worn one is
    /// loaded (`0x260830`, `0x28DBF3`). The template profiles wear an artifact and a horn that no slot holds, and so does
    /// each Guardian saved from them. What it is comes from its element; with no free slot it stays as it is.
    pub fn hold_worn_items_at_signon(
        &mut self,
        decode_profile: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>,
        decode_item: impl Fn(&[u8]) -> anyhow::Result<Vec<u8>>,
    ) -> bool {
        if self.chr().summary.is_some() && self.worn_unheld().is_empty() {
            return false;
        }
        let object = match (self.chr().profile_object.clone(), self.chr().profile.clone()) {
            (Some(o), _) => Ok(o),
            (None, Some(payload)) => decode_profile(&payload),
            (None, None) => return false,
        };
        let mut object = match object {
            Ok(o) if o.len() == layout::OBJECT_BYTES => o,
            Ok(_) => return false,
            Err(e) => {
                tracing::warn!("      ⛔ player store: the stored profile did not decode for the worn items ({e:#})");
                return false;
            }
        };
        let summary = summarize(&object, &self.curves);
        self.chr_mut().summary = Some(summary);
        let mut held = false;
        for (index, soid) in self.worn_unheld() {
            let content = self.chr().items.iter().find(|i| i.soid == soid).and_then(|i| decode_item(&i.element).ok())
                .and_then(|e| Some(u16::from_le_bytes(e.get(ITEM_CONTENT..ITEM_CONTENT + 2)?.try_into().ok()?)));
            let bucket = content.and_then(crate::content::bucket_of).filter(|b| crate::vendor::equipped_index(*b) == Some(usize::from(index)));
            match content.zip(bucket).and_then(|(c, b)| Some((c, hold_instance(&mut object, b, c, soid)?))) {
                Some((content, slot)) => {
                    held = true;
                    tracing::warn!("      💾 item {soid:#x} (content {content}) was worn but in no inventory slot: now in slot {slot}");
                }
                None => tracing::warn!("      ⛔ item {soid:#x} is worn at index {index} but in no inventory slot, and gets none (content {content:?})"),
            }
        }
        if held {
            let summary = summarize(&object, &self.curves);
            let c = self.chr_mut();
            c.profile_object = Some(object);
            c.summary = Some(summary);
            c.profile_stale = true;
        }
        held
    }

    /// Sign-on: an emblem the character holds but has not equipped (equipped[12] empty: an emblem
    /// given before emblems could be equipped) is equipped, the first one the emblem bucket holds.
    /// The profile is decoded for it only when the summary shows no emblem equipped and no object is
    /// held; a decode failure leaves everything as it was. The object is then stale (the caller
    /// re-encodes it). Returns whether it equipped one.
    pub fn equip_held_emblem_at_signon(&mut self, decode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> bool {
        if self.chr().summary.as_ref().is_some_and(|m| m.equipped.iter().any(|(i, _)| *i as usize == EMBLEM_INDEX)) {
            return false;
        }
        // With a summary, the inventory says cheaply whether the emblem bucket holds anything.
        if let (Some(m), Some(slots)) = (self.chr().summary.as_ref(), emblem_slots()) {
            if !m.inventory.iter().any(|(slot, ..)| slots.contains(slot)) {
                return false;
            }
        }
        let mut object = match self.chr().profile_object.clone() {
            Some(o) => o,
            None => {
                let Some(payload) = self.chr().profile.clone() else { return false };
                match decode(&payload) {
                    Ok(o) => o,
                    Err(e) => {
                        tracing::warn!("      ⛔ player store: the stored profile did not decode for the emblem ({e:#}); nothing equipped");
                        return false;
                    }
                }
            }
        };
        if object.len() != layout::OBJECT_BYTES {
            return false;
        }
        let Some((soid, content)) = equip_held_emblem(&mut object) else { return false };
        let summary = summarize(&object, &self.curves);
        let c = self.chr_mut();
        c.profile_object = Some(object);
        c.summary = Some(summary);
        c.profile_stale = true;
        tracing::warn!("      💾 the emblem {content} (instance {soid:#x}) was held, not equipped: equipped at index {EMBLEM_INDEX}");
        true
    }

    /// Sign-on (`D1_ITEMS_MATCH_PROFILE`, on unless "0"): every instance the profile's item slots
    /// hold must have an item element that names the same item. The client takes an item's
    /// definition (equippable, bucket, class) from its element's content (+0x24), so an element that
    /// names another item makes the client refuse to equip that instance and it never sends the
    /// equip; a slot instance with no element at all disappears once swapped out. Both were seen
    /// on a saved Guardian on Our servers (originals staged in file order against a profile that
    /// listed them differently; a loot-granted Khvostov never minted). A mismatched element gets
    /// the slot's content and instance; a missing one is built from the item template, as a
    /// purchase's is. Returns the number of elements written; failures are logged and the stored
    /// elements stay.
    pub fn match_items_to_profile_at_signon(
        &mut self,
        decode_profile: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>,
        decode_item: impl Fn(&[u8]) -> anyhow::Result<Vec<u8>>,
        encode_item: impl Fn(&[u8]) -> anyhow::Result<Vec<u8>>,
        template: Option<&[u8]>,
    ) -> usize {
        if !items_match_profile_enabled() {
            return 0;
        }
        let object = match self.chr().profile_object.clone() {
            Some(o) => o,
            None => {
                let Some(payload) = self.chr().profile.clone() else { return 0 };
                match decode_profile(&payload) {
                    Ok(o) => o,
                    Err(e) => {
                        tracing::warn!("      ⛔ player store: the stored profile did not decode to check its items ({e:#})");
                        return 0;
                    }
                }
            }
        };
        if object.len() != layout::OBJECT_BYTES {
            return 0;
        }
        let items: BTreeMap<u64, Vec<u8>> = self.chr().items.iter().map(|i| (i.soid, i.element.clone())).collect();
        let fixes = items_matching_profile(&object, &items, decode_item, encode_item, template);
        let mut written = 0;
        for fix in fixes {
            match fix {
                Ok((soid, element, note)) => {
                    tracing::warn!("      💾 item {soid:#x}: {note}");
                    self.put_item(soid, &element);
                    written += 1;
                }
                Err(e) => tracing::warn!("      ⛔ item check: {e:#}"),
            }
        }
        written
    }

    /// Sign-on: a subclass element with another subclass's talent grid (0.1.39 kept the copied one when
    /// item data was missing, and the client crashes on the next node pick), or with two active nodes of
    /// one exclusive set, gets its own grid and default nodes. `rebuild(element, peer card, grid)` returns
    /// (element, peer card); only the equipped subclass has a card to give it, the others get an empty one.
    /// Level, XP and the rest of the element stay; an element that cannot be rebuilt stays as it is.
    /// Returns how many were repaired.
    pub fn regrid_subclasses_at_signon(
        &mut self,
        decode: impl Fn(&[u8]) -> anyhow::Result<Vec<u8>>,
        rebuild: impl Fn(&[u8], &[u8], u16) -> anyhow::Result<(Vec<u8>, Vec<u8>)>,
    ) -> usize {
        let mut repaired = Vec::new();
        for c in self.record.characters.values_mut() {
            let equipped = c.summary.as_ref().and_then(|m| m.equipped.get(&0).cloned());
            for i in &mut c.items {
                let Ok(e) = decode(&i.element) else { continue };
                let Some((grid, want)) = subclass_to_regrid(&e) else { continue };
                let worn = equipped.as_deref() == Some(soid_key(i.soid).as_str());
                let card = c.roster.iter().find(|r| worn && r.name.starts_with("f0t1-")).map_or(&[][..], |r| &r.payload);
                match rebuild(&i.element, card, want) {
                    Ok((element, peer)) => {
                        i.element = element;
                        if !peer.is_empty() {
                            for card in c.roster.iter_mut().filter(|r| r.name.starts_with("f0t1-")) {
                                card.payload = peer.clone();
                            }
                        }
                        repaired.push(format!("{:#x}: grid {grid} -> {want}", i.soid));
                    }
                    Err(e) => tracing::warn!("      ⛔ player store: subclass {:#x} not repaired: it keeps talent grid {grid}, not {want} ({e:#})", i.soid),
                }
            }
        }
        for r in &repaired {
            tracing::warn!("      💾 subclass {r}, default nodes");
            self.touch(&format!("subclass {r} repaired"));
        }
        repaired.len()
    }

    /// Every faction has an entry in the decoded profile, at zero before its first reputation: the client shows one without as
    /// "Rank -1, MAX". Whether any was missing.
    fn ensure_factions(&mut self) -> bool {
        let Some(mut object) = self.chr().profile_object.clone() else { return false };
        if let Err(e) = progression::ensure_progressions(&mut object, &progression::FACTION_PROGRESSIONS) {
            tracing::warn!("      ⛔ player store: not every faction has an entry in the profile ({e:#})");
            return false;
        }
        let changed = self.chr().profile_object.as_ref() != Some(&object);
        let c = self.chr_mut();
        c.profile_object = Some(object);
        c.profile_stale |= changed;
        changed
    }

    /// Sign-on: the store holds only the served bytes (a reputation saved while no profile object
    /// was decoded, p1b/p2), so [`Store::sync_reputation`] has nothing to work on. Decode the stored profile, fold the reputation in and serve the
    /// re-encoded object. A decode or encode failure serves the stored bytes unchanged (⛔ logged,
    /// the sign-on never fails) and the pending grants stay pending. Returns whether the served
    /// profile changed; the caller saves the record.
    pub fn fold_reputation_at_signon(
        &mut self,
        decode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>,
        encode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>,
    ) -> bool {
        if self.chr().profile_object.is_some() {
            return false;
        }
        let Some(payload) = self.chr().profile.clone() else { return false };
        let object = match decode(&payload) {
            Ok(o) if o.len() == layout::OBJECT_BYTES => o,
            Ok(o) => {
                tracing::warn!("      ⛔ player store: the stored profile decoded to {} bytes, not {}; serving it as stored, the reputation waits", o.len(), layout::OBJECT_BYTES);
                return false;
            }
            Err(e) => {
                tracing::warn!("      ⛔ player store: the stored profile did not decode ({e:#}); serving it as stored, the reputation waits");
                return false;
            }
        };
        let (progress, pending, summary, stale) = {
            let c = self.chr();
            (c.progress.clone(), c.reputation_pending.clone(), c.summary.clone(), c.profile_stale)
        };
        let restore = |s: &mut Store| {
            let c = s.chr_mut();
            c.profile_object = None;
            c.progress = progress.clone();
            c.reputation_pending = pending.clone();
            c.summary = summary.clone();
            c.profile_stale = stale;
        };
        self.chr_mut().profile_object = Some(object);
        let factions = self.ensure_factions();
        let changed = match self.sync_reputation() {
            Ok(changed) => changed || factions,
            Err(e) => {
                tracing::warn!("      ⛔ player store: reputation not folded into the stored profile ({e:#}); serving it as stored");
                restore(self);
                return false;
            }
        };
        if !changed {
            return false;
        }
        let object = self.chr().profile_object.clone().unwrap_or_default();
        match encode(&object) {
            Ok(encoded) => {
                let c = self.chr_mut();
                c.profile = Some(encoded);
                c.profile_source = "store".into();
                c.profile_stale = false;
                tracing::warn!("      💾 the stored profile carries the store's reputation at sign-on");
                true
            }
            Err(e) => {
                tracing::warn!("      ⛔ player store: the profile with its reputation did not encode ({e:#}); serving it as stored");
                restore(self);
                false
            }
        }
    }

    /// Whether the worn class item has the perk "Increases your ... reputation gains" for `name`, unlocked.
    /// shortcut: while the profile is not decoded nobody can say what is worn, and the perk adds nothing.
    fn wears_reputation_perk(&self, name: &str) -> bool {
        const CLASS_ITEM: u8 = 0x0B;
        let worn = self.chr().profile_object.as_ref().zip(crate::vendor::equipped_index(CLASS_ITEM));
        let Some(crate::perks::SlotInput::Ready(element)) = worn.map(|(p, at)| worn_element(self, p, at)) else { return false };
        let perks = &crate::rewards::tables::tables().reputation_perks;
        grid_input(&element).is_some_and(|g| perks.iter().any(|(grid, node, adds_to)| *grid == g.grid && *adds_to == name && g.active.iter().any(|a| a.0 == *node)))
    }

    /// Reputation into the profile through the curve's exported runtime index; the object is then
    /// stale and [`push_profile`] delivers it. Without a decoded object the grant waits as a
    /// pending delta until one is adopted. A curve without a runtime index stays in the store
    /// only, and says so.
    pub fn add_reputation(&mut self, name: &str, amount: u32) -> String {
        let Some(curve) = self.curves.by_name(name).cloned() else {
            return format!("⛔ no progression curve named {name}");
        };
        if let Err(e) = self.sync_reputation() {
            return format!("⛔ {e}; reputation unchanged");
        }
        let amount = if self.wears_reputation_perk(name) { reputation_boost::raised(amount) } else { amount };
        let native = curve.runtime_index.and_then(|index| self.chr().profile_object.as_ref()
            .and_then(|o| progression::progressions(o).get(&index).map(|p| u64::from(p.0))))
            .unwrap_or(0);
        let mut existing = native.max(self.chr().progress.get(name).copied().unwrap_or(0));
        if name == IRON_BANNER {
            let event = d1_bap::iron_banner::began(unix_now());
            let kept = self.chr_mut().attributes.insert(IRON_BANNER_EVENT.into(), event.into());
            if kept.and_then(|k| k.as_u64()).is_some_and(|k| k < event) {
                existing = 0;
            }
        }
        let Some(total) = existing.checked_add(u64::from(amount)).filter(|n| *n <= u64::from(u32::MAX)) else {
            return format!("⛔ {name}: reputation overflow; unchanged");
        };
        let suffix = match (curve.runtime_index, self.chr().profile_object.clone()) {
            (Some(index), Some(mut object)) => {
                if let Err(e) = progression::set_progress(&mut object, index, total as u32) {
                    return format!("⛔ {e}; reputation unchanged");
                }
                let summary = summarize(&object, &self.curves);
                let c = self.chr_mut();
                c.profile_object = Some(object);
                c.summary = Some(summary);
                c.profile_stale = true;
                format!("; profile progression {index} (push due)")
            }
            (Some(index), None) => {
                *self.chr_mut().reputation_pending.entry(name.to_string()).or_default() += u64::from(amount);
                format!("; progression {index} waits for the decoded profile")
            }
            (None, _) => "; kept in the store only (no runtime index)".to_string(),
        };
        self.chr_mut().progress.insert(name.to_string(), total);
        let mut message = format!("{name} +{amount} = {total} (rank {} -> {}){suffix}", curve.level(existing), curve.level(total));
        self.touch(&message);
        if curve.level(total) > curve.level(existing) {
            self.offer_packages_at_signon(|_| Err(anyhow::anyhow!("offered at the next sign-on")));
        }
        // shortcut: earned while the profile is not decoded, a supporter's share is not paid, as the badge cannot be seen
        let faction = self.chr().profile_object.as_ref().and_then(|o| crate::investment::allegiance::shares(o, name));
        if let Some(faction) = faction {
            message += &format!("; a supporter's share: {}", self.add_reputation(faction, amount));
        }
        // on its own thread: this store is held, and counting takes it
        if crate::investment::counts::asks_for_reputation(name) {
            let (name, rank) = (name.to_owned(), curve.level(total));
            crate::vendor::spawn_as_player(move || {
                crate::investment::starter_quest::on_counted(crate::investment::counts::Event::Reputation(&name, amount, rank), 0);
            });
        }
        message
    }

    /// The account flags of every item its Guardians ever held ([`crate::acquired`]).
    pub fn acquired(&self) -> &std::collections::BTreeSet<u16> {
        &self.record.account.acquired
    }

    /// Sign-on, and a new rank: the vendors with a package for this character offer it ([`crate::investment::packages::offer`]).
    pub fn offer_packages_at_signon(&mut self, decode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> bool {
        let waiting = crate::investment::packages::waiting(&self.chr().attributes, |name| PlayerStore::reputation(self, name).map(|r| r.1));
        let shown = |sub: usize| self.chr().summary.as_ref().is_some_and(|m| m.completion_subs.get(&(sub as u16)) == Some(&2));
        if waiting.iter().all(|w| shown(w.0) == w.1) {
            return false;
        }
        let object = self.chr().profile_object.clone().map(Ok).or_else(|| self.chr().profile.as_deref().map(decode));
        let mut object = match object {
            Some(Ok(o)) if o.len() == layout::OBJECT_BYTES => o,
            Some(Err(e)) => {
                tracing::warn!("      ⛔ player store: the stored profile did not decode for the vendors' packages ({e:#})");
                return false;
            }
            _ => return false,
        };
        if !crate::investment::packages::offer(&mut object, &waiting) {
            return false;
        }
        let summary = summarize(&object, &self.curves);
        let c = self.chr_mut();
        c.profile_object = Some(object);
        c.summary = Some(summary);
        c.profile_stale = true;
        true
    }

    /// Sign-on after a weekly reset: the allegiance of the week before no longer holds a change back (its flags hide the offers),
    /// the Gunsmith's weapons can be tested again, Radiant Light is out, and the Prison of Elders' weekly arenas are open marks again.
    pub fn end_weeks_at_signon(&mut self, now: u64, decode: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> bool {
        let tests = crate::vendors::armsday::week(crate::tables::tables(), now as i64);
        let event = d1_bap::iron_banner::began(now);
        // Standing from before the event was kept with it: of the newest one, so that nobody loses a rank in the middle of it.
        if self.chr().progress.get(IRON_BANNER).is_some_and(|p| *p > 0) {
            self.chr_mut().attributes.entry(IRON_BANNER_EVENT.into()).or_insert_with(|| event.into());
        }
        let weeks: [(&str, u64, fn(&mut [u8])); 4] = [
            (IRON_BANNER_EVENT, event, |o| drop(progression::set_progress(o, IRON_BANNER_INDEX, 0))),
            (radiant_light::WEEK, crate::investment::allegiance::week_of(now), |o| radiant_light::show(o, false)),
            (crate::investment::allegiance::WEEK, crate::investment::allegiance::week_of(now), crate::investment::allegiance::forget),
            (crate::investment::starter_quest::TESTS_WEEK, tests, crate::vendors::conditions::forget_tests),
        ];
        let over: Vec<_> = weeks.into_iter().filter(|w| self.chr().attributes.get(w.0).and_then(Value::as_u64).is_some_and(|kept| kept < w.1)).collect();
        // The marks of a save without the attribute are older than it.
        let (prison, week) = (crate::frontier::PRISON_WEEK, crate::investment::allegiance::week_of(now));
        let prison_over = self.chr().attributes.get(prison).and_then(Value::as_u64) != Some(week);
        if over.is_empty() && !prison_over {
            return false;
        }
        let object = self.chr().profile_object.clone().map(Ok).or_else(|| self.chr().profile.as_deref().map(decode));
        let mut object = match object {
            Some(Ok(o)) if o.len() == layout::OBJECT_BYTES => o,
            Some(Err(e)) => {
                tracing::warn!("      ⛔ player store: the stored profile did not decode for the new week ({e:#})");
                return false;
            }
            _ => return false,
        };
        over.iter().for_each(|w| w.2(&mut object));
        let marks = prison_over && crate::frontier::forget_prison(&mut object);
        let summary = Some(summarize(&object, &self.curves));
        let c = self.chr_mut();
        c.attributes.insert(prison.into(), week.into());
        if over.is_empty() && !marks {
            return false;
        }
        over.iter().for_each(|w| drop(c.attributes.remove(w.0)));
        if over.iter().any(|w| w.0 == IRON_BANNER_EVENT) {
            c.progress.remove(IRON_BANNER);
            c.reputation_pending.remove(IRON_BANNER);
            c.summary = summary;
        }
        c.profile_object = Some(object);
        c.profile_stale = true;
        true
    }

    /// The Gunsmith's orders this character placed, by their key ([`crate::vendors::armsday::ORDER_KEY`]).
    pub fn armsday_orders(&self) -> Vec<(String, u64)> {
        self.chr().attributes.iter().filter(|(k, _)| k.starts_with(crate::vendors::armsday::ORDER_KEY)).filter_map(|(k, v)| Some((k.clone(), v.as_u64()?))).collect()
    }

    /// The sales without a price this character was given ([`crate::vendors::purchase::free_key`]).
    pub fn free_taken(&self) -> std::collections::BTreeSet<(u8, u16)> {
        let sale = |k: &String| {
            let (vendor, sale) = k.strip_prefix(crate::vendors::purchase::FREE_KEY)?.split_once('.')?;
            Some((vendor.parse().ok()?, sale.parse().ok()?))
        };
        self.chr().attributes.keys().filter_map(sale).collect()
    }

    /// The rank of every progression by its hash: the higher of the store's total and what `profile` holds (none is
    /// rank 0). A progression without a profile index and without a total is left out: its rank is not known.
    pub fn ranks(&self, profile: &[u8]) -> BTreeMap<u32, u32> {
        if profile.len() < layout::OBJECT_BYTES {
            return BTreeMap::new();
        }
        let held = progression::progressions(profile);
        self.curves.0.iter().filter_map(|c| {
            let native = c.runtime_index.map(|i| held.get(&i).map_or(0, |p| u64::from(p.0)));
            Some((c.hash, c.level(native.max(self.chr().progress.get(&c.name).copied())?)))
        }).collect()
    }

    /// Note every vendor reset since the last look (epoch minutes `now`).
    pub fn roll_vendor_resets(&mut self, schedules: &VendorResets, now: i64) -> Vec<String> {
        let mut out = Vec::new();
        for v in &schedules.0 {
            let last = v.last_reset(now);
            match self.record.account.vendor_resets.insert(v.vendor_hash, last) {
                Some(prev) if prev < last => out.push(format!("{} ({}) reset since r{}; next at epoch minute {}",
                                                               v.name, v.vendor_hash, self.record.revision, v.next_reset(now))),
                _ => {}
            }
        }
        out
    }

}

// ── the trait the other streams plug into ───────────────────────────────────────────────────

/// The first item instance a purchase mints when the store has none recorded (vendor.rs's too).
pub const FIRST_ITEM_SOID: u64 = 0xD100_0000_0000_0601;

/// Glimmer's 56578 content index (the account's slot 308 holds it).
pub const GLIMMER_CONTENT: u16 = 869;
/// Silver Dust's 56578 content index. It lies in bucket 0x1d, among items that are no currency.
const SILVER_DUST_CONTENT: u16 = 6189;

/// `after` for `content` once its cap holds: a gain of a currency or material (the wallet buckets 0x1f to 0x23, 0x05,
/// and Silver Dust) stops at the item's `max_stack`, what is beyond it is lost (a wallet already above it, from an
/// older record, is not taken down); a spend is never changed. Glimmer: 25,000, where the wallet of the live Tower
/// capture stopped too (notes/d1-live-captures-patrol-tower-2026-11-06.md).
pub fn capped(content: u16, have: u32, after: i64) -> i64 {
    let row = crate::tables::tables().items.get(&content).filter(|r| content == SILVER_DUST_CONTENT || matches!(r.bucket, 0x05 | 0x1f..=0x23));
    match row {
        Some(r) if after > i64::from(have) => after.min(i64::from(r.max_stack.max(have))),
        _ => after,
    }
}

/// `D1_ACTIVITY_GLIMMER` (#1229): the Glimmer completing `activity` pays. Live captures of the original paid +1000 on
/// completion in all four Prison of Elders captures (the level 28, 32, 34 and 35 versions): activity indices 27..=38
/// are the versions at those levels (the level 41 and 42 ones were not captured). None paid a fixed amount for ending a
/// story mission, a strike, a raid or a Crucible match. Patrol missions paid (most often +250), but the responder is
/// told of no patrol mission's completion, so nothing pays them.
fn completion_glimmer(activity: u16) -> Option<u32> {
    let on = std::env::var("D1_ACTIVITY_GLIMMER").is_ok_and(|v| v == "1");
    (on && matches!(activity, 27..=38)).then_some(1_000)
}

const GLIMMER_AGAIN: std::time::Duration = std::time::Duration::from_secs(120);

/// Serve and adopt a command's edited profile. A `complete` that is this run's first also pays the activity's
/// [`completion_glimmer`] into the account, for the same save. The store's events and the Glimmer paid.
/// A join between a run's completion and its rewards makes the run look new: no second payment for the same activity
/// within [`GLIMMER_AGAIN`], shorter than any run.
fn adopt_edit(s: &mut Store, cmd: &Command, encoded: &[u8], object: Vec<u8>) -> anyhow::Result<(Vec<String>, Option<u32>)> {
    let due = match cmd {
        Command::Complete(a) if !s.completed_this_run(*a) && !s.glimmer_paid.is_some_and(|(b, at)| b == *a && at.elapsed() < GLIMMER_AGAIN) => {
            completion_glimmer(*a)
        }
        _ => None,
    };
    s.set_profile(encoded, "control");
    let mut events = s.adopt_object(encoded, object)?;
    // As a grant pays it, so a Guardian who never held any gets a slot for it.
    let credit = |s: &mut Store, n: u32| {
        let bucket = crate::content::bucket_of(GLIMMER_CONTENT).ok_or_else(|| anyhow::anyhow!("Glimmer has no bucket"))?;
        s.deliver_stack(GLIMMER_CONTENT, bucket, i64::from(n))
    };
    let paid = due.and_then(|n| match credit(s, n) {
        Ok(have) => {
            events.push(format!("activity Glimmer +{n}: {have} held"));
            if let Command::Complete(a) = cmd {
                s.glimmer_paid = Some((*a, std::time::Instant::now()));
            }
            Some(n)
        }
        Err(e) => {
            events.push(format!("⛔ activity Glimmer +{n} not paid: {e:#}"));
            None
        }
    });
    Ok((events, paid))
}

/// The persistent player store as the other streams see it: one account and the character signed
/// on. [`Store`] implements it on disk ([`Store::open`]) or in memory ([`Store::in_memory`]);
/// [`with_store`] lends the responder's. Mutators change the in-memory record only: an important
/// event then calls [`PlayerStore::save_now`], anything else [`PlayerStore::mark_dirty`] (the
/// periodic save). Values the client reads from the profile object (XP, completions) are edited
/// there and flagged for re-encoding ([`Character::profile_stale`]).
///
/// Streams: I (vendors, inventory, bounties), M (rewards, Light, Grimoire), J (checkpoints),
/// H (identity). notes/ps4-56578-player-store-2026-11-05.md has the table.
#[allow(dead_code)] // an entry point for streams I, M, J and H; not called by the responder yet
pub trait PlayerStore {
    // ── identity (H) ──
    fn identity(&self) -> Identity;
    /// The player name the identity is filed under (empty for an unnamed store).
    fn player(&self) -> &str;

    // ── persistence ──
    /// Save now (an important event); whatever waited for the periodic save goes with it.
    fn save_now(&mut self, what: &str) -> anyhow::Result<()>;
    /// [`Store::save_or_later`].
    fn save_or_later(&mut self, what: &str);
    /// Note a change for the periodic save.
    fn mark_dirty(&mut self, what: &str);
    /// An edited profile (encoded, and its object) and account payload become the store's own; the caller saves.
    fn keep_objects(&mut self, profile: Option<(&[u8], Vec<u8>)>, account: Option<&[u8]>) -> anyhow::Result<()>;

    // ── inventory and vendors (I) ──
    fn items(&self) -> &[Item];
    /// Add an item instance, or replace its element.
    fn put_item(&mut self, soid: u64, element: &[u8]);
    /// Whether it was there.
    fn remove_item(&mut self, soid: u64) -> bool;
    /// A fresh item instance SOID (never handed out before on this account).
    fn mint_item_soid(&mut self) -> u64;
    /// The quantity of a currency or material held in the account's slots (by content index).
    fn currency(&self, content: u16) -> u32;
    /// Add `delta` (negative: spend). Refuses to go below zero, or to add a content no slot holds.
    fn adjust_currency(&mut self, content: u16, delta: i64) -> anyhow::Result<u32>;
    fn refunds(&self) -> &[Refund];
    fn push_refund(&mut self, r: Refund);
    /// Take back the refund record for `instance` if it hasn't expired at `now` (the 901's clock).
    fn take_refund(&mut self, instance: u64, now: u64) -> Option<Refund>;
    /// How long a purchase from `vendor_hash` can be returned, in seconds (None: never). From the
    /// manifest: Eververse and Silver Dust, 15 minutes.
    fn refund_window(&self, vendor_hash: u32, item_hash: Option<u32>) -> Option<u64>;
    fn bounties(&self) -> &BTreeMap<u32, Bounty>;
    fn put_bounty(&mut self, b: Bounty);
    fn remove_bounty(&mut self, item_hash: u32) -> Option<Bounty>;
    /// Record the resets since the last look (epoch minutes); returns those that happened.
    fn roll_vendor_resets(&mut self, schedules: &VendorResets, now: i64) -> Vec<String>;

    // ── rewards, Light, Grimoire (M) ──
    /// character_level + character_prestige progress (None until the profile is decoded).
    fn xp(&self) -> Option<u64>;
    /// XP through the curves into the profile object (level 40 = 346,000, then prestige).
    fn add_xp(&mut self, amount: u32) -> anyhow::Result<XpGrant>;
    /// Reputation (rank progress) by progression name; returns what changed.
    fn add_reputation(&mut self, progression: &str, amount: u32) -> String;
    /// `(progress, rank)` for a progression the store keeps.
    fn reputation(&self, progression: &str) -> Option<(u64, u32)>;
    fn light(&self) -> Option<u32>;
    fn set_light(&mut self, light: Option<u32>);
    /// The Light from the equipped gear ([`store_gear_light`]); for callers that hold the store.
    fn gear_light(&self) -> Option<u32> {
        None
    }
    /// Whether the played character's profile has the progress byte `sub` on.
    fn discovered(&self, _sub: u16) -> bool {
        false
    }
    /// The account's Grimoire score (the sum of its cards' scores).
    fn grimoire_score(&self) -> u32;
    /// Whether the card is new.
    fn add_grimoire_card(&mut self, card: u32, score: u32) -> bool;
    fn completions(&self) -> &BTreeMap<u16, Completion>;
    fn unlock_flags(&self) -> Option<&[u16]>;
    fn change_unlock_flags(&mut self, add: &[u16], clear: &[u16]) -> anyhow::Result<String>;

    // ── checkpoints (J) ──
    fn checkpoint(&self, activity: u16) -> Option<&Checkpoint>;
    fn set_checkpoint(&mut self, activity: u16, step: &str);
    fn clear_checkpoint(&mut self, activity: u16) -> bool;
    /// The reset week `encounter`'s loot was last paid in `activity` (None: never).
    fn lockout_week(&self, activity: u16, encounter: &str) -> Option<u64>;
    /// Record that `encounter`'s loot was paid in reset week `week`.
    fn set_lockout(&mut self, activity: u16, encounter: &str, week: u64);

    // ── open attributes (any stream): the character's `attributes` map ──
    fn character_attribute(&self, key: &str) -> Option<&Value>;
    fn set_character_attribute(&mut self, key: &str, value: Value);

    // ── stream O2: delivery into the client's buckets ──
    /// Add `delta` (negative: take) of the stack item `content` in client bucket `bucket` (an
    /// ordinal of `vendor::BUCKETS`): an account bucket's slots (`account.slots`), or a character
    /// bucket's profile slots (the decoded profile object, which is then stale). The slot already
    /// holding `content` first, else the bucket's first free slot. Returns the new quantity.
    fn deliver_stack(&mut self, content: u16, bucket: u8, delta: i64) -> anyhow::Result<u32>;
    /// Put a new instance `soid` of `content` into a free slot of `bucket` and keep its element.
    /// Returns the slot.
    fn deliver_instance(&mut self, content: u16, bucket: u8, soid: u64, element: &[u8]) -> anyhow::Result<u16>;
}

impl PlayerStore for Store {
    fn identity(&self) -> Identity {
        Identity { account: self.record.account_soid, character: self.own, profile: self.chr().profile_soid }
    }

    fn player(&self) -> &str {
        &self.record.player
    }

    fn save_now(&mut self, what: &str) -> anyhow::Result<()> {
        self.save(what)
    }

    fn save_or_later(&mut self, what: &str) {
        Store::save_or_later(self, what)
    }

    fn mark_dirty(&mut self, what: &str) {
        self.touch(what)
    }

    fn keep_objects(&mut self, profile: Option<(&[u8], Vec<u8>)>, account: Option<&[u8]>) -> anyhow::Result<()> {
        if let Some((payload, object)) = profile {
            self.set_profile(payload, "control");
            let (before, current) = (self.chr().summary.as_ref().map(|s| s.xp), self.chr().current);
            self.adopt_object(payload, object)?.iter().for_each(|e| tracing::warn!("      💾 profile kept: {e}"));
            let after = self.chr().summary.as_ref().map(|s| s.xp);
            if let (Some(before), Some(after), Some(a)) = (before, after, &mut self.chr_mut().current) {
                if current == Some(*a) {
                    a.xp_at_start += after.saturating_sub(before); // a Mote or a turn-in: as in add_xp
                }
            }
        }
        if let Some(a) = account {
            self.record.account.payload = Some(a.to_vec());
        }
        Ok(())
    }

    fn items(&self) -> &[Item] {
        &self.chr().items
    }

    fn put_item(&mut self, soid: u64, element: &[u8]) {
        Store::put_item(self, soid, element)
    }

    fn remove_item(&mut self, soid: u64) -> bool {
        let before = self.chr().items.len();
        Store::remove_item(self, soid);
        self.chr().items.len() != before
    }

    fn mint_item_soid(&mut self) -> u64 {
        let next = self.record.account.next_item_soid.unwrap_or(FIRST_ITEM_SOID);
        self.record.account.next_item_soid = Some(next + 1);
        next
    }

    fn currency(&self, content: u16) -> u32 {
        // The account's slots, plus the character's profile stacks (materials, Vanguard and
        // Crucible Marks, Silver Dust: character buckets) when the profile object is decoded.
        let account: u32 = self.record.account.slots.values().filter(|(c, _)| *c == content).map(|(_, q)| *q).sum();
        let profile: u32 = self.chr().profile_object.as_deref().map_or(0, |p| {
            (0..PROFILE_SLOT_COUNT).filter(|s| profile_slot_fits(p, *s)).map(|s| crate::vendor::profile_entry(p, s))
                .filter(|(c, _)| *c == content).map(|(_, q)| q).sum()
        });
        account.saturating_add(profile)
    }

    fn adjust_currency(&mut self, content: u16, delta: i64) -> anyhow::Result<u32> {
        let slot = self.record.account.slots.iter_mut().find(|(_, (c, _))| *c == content)
            .ok_or_else(|| anyhow::anyhow!("no account slot holds content {content}"))?;
        let after = capped(content, slot.1 .1, i64::from(slot.1 .1) + delta);
        anyhow::ensure!((0..=i64::from(u32::MAX)).contains(&after), "content {content}: {} {delta:+} is out of range", slot.1 .1);
        slot.1 .1 = after as u32;
        Ok(after as u32)
    }

    fn refunds(&self) -> &[Refund] {
        &self.record.account.refunds
    }

    fn push_refund(&mut self, r: Refund) {
        self.record.account.refunds.push(r)
    }

    fn take_refund(&mut self, instance: u64, now: u64) -> Option<Refund> {
        let refunds = &mut self.record.account.refunds;
        let i = refunds.iter().position(|r| r.instance == instance && now < r.expires)?;
        Some(refunds.remove(i))
    }

    fn refund_window(&self, vendor_hash: u32, item_hash: Option<u32>) -> Option<u64> {
        self.refund_policies.window_secs(vendor_hash, item_hash)
    }

    fn bounties(&self) -> &BTreeMap<u32, Bounty> {
        &self.chr().bounties
    }

    fn put_bounty(&mut self, b: Bounty) {
        self.chr_mut().bounties.insert(b.item_hash, b);
    }

    fn remove_bounty(&mut self, item_hash: u32) -> Option<Bounty> {
        self.chr_mut().bounties.remove(&item_hash)
    }

    fn roll_vendor_resets(&mut self, schedules: &VendorResets, now: i64) -> Vec<String> {
        Store::roll_vendor_resets(self, schedules, now)
    }

    fn xp(&self) -> Option<u64> {
        self.chr().profile_object.as_ref().map(|o| progression::total_xp(o, &self.curves))
    }

    fn add_xp(&mut self, amount: u32) -> anyhow::Result<XpGrant> {
        let curves = self.curves.clone();
        let amount = radiant_light::raised(amount, self.radiant_light());
        // On a copy: a refused prestige entry (a full table) must not leave the level part
        // applied, or a caller's retry (bridge_progressions re-queues) would pay it twice.
        let mut obj = self.chr().profile_object.clone().ok_or_else(|| anyhow::anyhow!("the profile is not decoded yet"))?;
        let g = progression::add_xp(&mut obj, &curves, amount)?;
        let summary = summarize(&obj, &curves);
        let c = self.chr_mut();
        c.profile_object = Some(obj);
        c.profile_stale = true;
        c.summary = Some(summary);
        if let Some(a) = &mut c.current {
            a.xp_at_start += u64::from(amount); // kills and bounties are no part of the activity's own XP (complete_activity)
        }
        Ok(g)
    }

    fn add_reputation(&mut self, progression: &str, amount: u32) -> String {
        Store::add_reputation(self, progression, amount)
    }

    fn reputation(&self, progression: &str) -> Option<(u64, u32)> {
        let p = *self.chr().progress.get(progression)?;
        Some((p, self.curves.by_name(progression)?.level(p)))
    }

    fn light(&self) -> Option<u32> {
        self.chr().light
    }

    fn set_light(&mut self, light: Option<u32>) {
        self.chr_mut().light = light;
    }

    fn gear_light(&self) -> Option<u32> {
        store_gear_light(self)
    }
    fn discovered(&self, sub: u16) -> bool {
        self.chr().summary.as_ref().is_some_and(|m| m.completion_subs.get(&sub) == Some(&2))
    }

    fn grimoire_score(&self) -> u32 {
        self.record.account.grimoire.values().sum()
    }

    fn add_grimoire_card(&mut self, card: u32, score: u32) -> bool {
        self.record.account.grimoire.insert(card, score).is_none()
    }

    fn completions(&self) -> &BTreeMap<u16, Completion> {
        &self.chr().completions
    }

    fn unlock_flags(&self) -> Option<&[u16]> {
        self.record.account.unlock_flags.as_deref()
    }

    fn change_unlock_flags(&mut self, add: &[u16], clear: &[u16]) -> anyhow::Result<String> {
        Store::change_unlock_flags(self, add, clear)
    }

    fn checkpoint(&self, activity: u16) -> Option<&Checkpoint> {
        self.chr().checkpoints.get(&activity)
    }

    fn set_checkpoint(&mut self, activity: u16, step: &str) {
        let revision = self.record.revision + 1;
        self.chr_mut().checkpoints.insert(activity, Checkpoint { step: step.to_string(), revision });
    }

    fn clear_checkpoint(&mut self, activity: u16) -> bool {
        self.chr_mut().checkpoints.remove(&activity).is_some()
    }

    fn lockout_week(&self, activity: u16, encounter: &str) -> Option<u64> {
        self.chr().lockouts.get(&activity)?.get(encounter).copied()
    }

    fn set_lockout(&mut self, activity: u16, encounter: &str, week: u64) {
        self.chr_mut().lockouts.entry(activity).or_default().insert(encounter.to_string(), week);
    }

    fn character_attribute(&self, key: &str) -> Option<&Value> {
        self.chr().attributes.get(key)
    }

    fn set_character_attribute(&mut self, key: &str, value: Value) {
        self.chr_mut().attributes.insert(key.to_string(), value);
    }

    fn deliver_stack(&mut self, content: u16, bucket: u8, delta: i64) -> anyhow::Result<u32> {
        let (first, n, scope) = crate::vendor::bucket(bucket).ok_or_else(|| anyhow::anyhow!("unknown client bucket {bucket:#x}"))?;
        if scope == 1 {
            let slots = &mut self.record.account.slots;
            let slot = (first..first + n).find(|s| slots.get(s).is_some_and(|e| e.0 == content))
                .or_else(|| (delta > 0).then(|| (first..first + n).find(|s| !slots.contains_key(s))).flatten())
                .ok_or_else(|| anyhow::anyhow!("account bucket {bucket:#x}: no slot holds content {content} and none is free"))?;
            let have = slots.get(&slot).map_or(0, |e| e.1);
            let after = capped(content, have, i64::from(have) + delta);
            anyhow::ensure!((0..=i64::from(u32::MAX)).contains(&after), "content {content}: {have} {delta:+} is out of range");
            slots.insert(slot, (content, after as u32));
            return Ok(after as u32);
        }
        let c = self.chr_mut();
        let obj = c.profile_object.as_mut().ok_or_else(|| anyhow::anyhow!("character bucket {bucket:#x}: no decoded profile to put content {content} in"))?;
        let after = add_profile_stack(obj, content, bucket, delta)?;
        c.profile_stale = true;
        Ok(after)
    }

    fn deliver_instance(&mut self, content: u16, bucket: u8, soid: u64, element: &[u8]) -> anyhow::Result<u16> {
        let (first, n, scope) = crate::vendor::bucket(bucket).ok_or_else(|| anyhow::anyhow!("unknown client bucket {bucket:#x}"))?;
        let slot = if scope == 1 {
            let a = &mut self.record.account;
            let slot = (first..first + n).find(|s| !a.slots.contains_key(s))
                .ok_or_else(|| anyhow::anyhow!("account bucket {bucket:#x} is full"))?;
            a.slots.insert(slot, (content, 1));
            a.slot_instances.insert(slot, soid);
            slot
        } else {
            let c = self.chr_mut();
            let obj = c.profile_object.as_mut().ok_or_else(|| anyhow::anyhow!("character bucket {bucket:#x}: no decoded profile to put {soid:#x} in"))?;
            let slot = (first..first + n).filter(|s| profile_slot_fits(obj, *s)).find(|s| crate::vendor::profile_entry(obj, *s).0 == 0xFFFF)
                .ok_or_else(|| anyhow::anyhow!("character bucket {bucket:#x} is full"))?;
            // The entry a purchase writes (vendor::apply): content, instance, quantity 1.
            crate::vendor::write_slot(obj, slot, content, soid, 1);
            // F49 (run agr31): a weapon that reaches an empty weapon slot is equipped, as a pickup is
            // in the game: the loot cache's special weapon goes straight to the special slot ("Push
            // Triangle to swap to your special weapon"). Delivered unequipped, it did not show.
            if (0x02..=0x04).contains(&bucket) && !crate::content::is_engram(content) {
                if let Some(index) = crate::vendor::equipped_index(bucket) {
                    let at = crate::progression::layout::EQUIPPED + 8 * index;
                    if obj.len() >= at + 8 && obj[at..at + 8] == [0u8; 8] {
                        obj[at..at + 8].copy_from_slice(&soid.to_le_bytes());
                        tracing::warn!("      💾 rewards: {soid:#x} equipped at index {index} (its bucket {bucket:#x} had none)");
                    }
                }
            }
            // A loot drop is how a player finds their first special or heavy weapon in the game.
            crate::vendors::purchase::open_slot_in(obj, bucket, content);
            c.profile_stale = true;
            slot
        };
        Store::put_item(self, soid, element);
        Ok(slot)
    }
}

/// The profile's inventory slots (`vendor::BUCKETS`' character buckets end below 340).
const PROFILE_SLOT_COUNT: u16 = 340;

fn profile_slot_fits(obj: &[u8], slot: u16) -> bool {
    crate::vendor::PROFILE_SLOTS + 32 * slot as usize + 0x14 <= obj.len()
}

/// Add `delta` to the stack of `content` in a character bucket of a profile object. Returns what the slot holds then.
pub(crate) fn add_profile_stack(obj: &mut [u8], content: u16, bucket: u8, delta: i64) -> anyhow::Result<u32> {
    let (first, n) = crate::vendor::bucket(bucket).filter(|b| b.2 == 0).map(|b| (b.0, b.1))
        .ok_or_else(|| anyhow::anyhow!("{bucket:#x} is no character bucket"))?;
    let find = |want: u16| (first..first + n).filter(|s| profile_slot_fits(obj, *s)).find(|s| crate::vendor::profile_entry(obj, *s).0 == want);
    let slot = find(content).or_else(|| (delta > 0).then(|| find(0xFFFF)).flatten())
        .ok_or_else(|| anyhow::anyhow!("character bucket {bucket:#x}: no slot holds content {content} and none is free"))?;
    let (held, have) = crate::vendor::profile_entry(obj, slot);
    let after = i64::from(if held == content { have } else { 0 }) + delta;
    anyhow::ensure!((0..=i64::from(u32::MAX)).contains(&after), "content {content}: {have} {delta:+} is out of range");
    // An emptied stack frees its slot, as a purchase's price does (vendor::apply).
    crate::vendor::write_slot(obj, slot, if after == 0 { 0xFFFF } else { content }, 0, after as u32);
    Ok(after as u32)
}

/// The store's view of a profile object.
pub fn summarize(obj: &[u8], curves: &Curves) -> Summary {
    let prog = progression::progressions(obj);
    let at = |name: &str| curves.by_name(name).and_then(|c| Some((c, prog.get(&c.runtime_index?)?.0)));
    let level = at(progression::CHARACTER_LEVEL);
    let prestige = at(progression::CHARACTER_PRESTIGE);
    let u64_at = |at: usize| u64::from_le_bytes(obj[at..at + 8].try_into().unwrap());
    Summary {
        xp: progression::total_xp(obj, curves),
        level: level.map(|(c, x)| c.level(x.into())).unwrap_or(1),
        prestige: prestige.map(|(c, x)| c.level(x.into())).unwrap_or(0),
        progressions: prog.iter().map(|(k, v)| (*k, v.0)).collect(),
        equipped: (0..layout::EQUIPPED_COUNT).filter_map(|i| {
            let s = u64_at(layout::EQUIPPED + 8 * i);
            (s != 0).then(|| (i as u8, soid_key(s)))
        }).collect(),
        inventory: (0..layout::ITEM_SLOT_COUNT).filter_map(|s| {
            let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * s;
            let content = u16::from_le_bytes([obj[e], obj[e + 1]]);
            (content != 0xFFFF).then(|| (s as u16, content, soid_key(u64_at(e + 8)),
                                         u32::from_le_bytes(obj[e + 0x10..e + 0x14].try_into().unwrap())))
        }).collect(),
        activity: progression::activity_record(obj),
        completion_subs: progression::completion_subs(obj),
    }
}

// ── the responder's store ───────────────────────────────────────────────────────────────────

/// The responder's store settings (`D1_STORE*`); None when the store is off.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Config {
    pub dir: PathBuf,
    pub player: String,
    pub save_every: std::time::Duration,
    pub control: Option<PathBuf>,
}

impl Config {
    /// `D1_STORE=1` turns it on; `D1_STORE_DIR`, `D1_STORE_PLAYER` (the identity's name, default
    /// `local`), `D1_STORE_SAVE_SECS` (300) and `D1_STORE_CONTROL` set it up.
    pub fn from_vars(var: impl Fn(&str) -> Option<String>) -> Option<Config> {
        if var("D1_STORE").as_deref().map(str::trim) != Some("1") {
            return None;
        }
        let secs = var("D1_STORE_SAVE_SECS").and_then(|v| v.trim().parse::<u64>().ok()).filter(|&n| n > 0).unwrap_or(300);
        Some(Config {
            dir: var("D1_STORE_DIR").filter(|d| !d.is_empty()).map(PathBuf::from).unwrap_or_else(default_dir),
            player: var("D1_STORE_PLAYER").filter(|p| !p.is_empty()).unwrap_or_else(|| "local".into()),
            save_every: std::time::Duration::from_secs(secs),
            control: var("D1_STORE_CONTROL").filter(|p| !p.is_empty()).map(PathBuf::from),
        })
    }

    pub fn from_env() -> Option<Config> {
        Self::from_vars(|k| std::env::var(k).ok())
    }
}

/// Whether the responder runs with the store (`D1_STORE=1`).
pub fn enabled() -> bool {
    Config::from_env().is_some()
}

fn global() -> Option<&'static Mutex<Store>> {
    static G: OnceLock<Option<Mutex<Store>>> = OnceLock::new();
    G.get_or_init(|| {
        let cfg = Config::from_env()?;
        match Store::open_player(&cfg.dir, &cfg.player, Identity::from_env(), &Sources::from_env()) {
            Ok(mut s) => {
                tracing::warn!("      💾 player store ON: {} (player {}, r{}, schema {}, saved every {:?})",
                               s.path().map(|p| p.display().to_string()).unwrap_or_default(), cfg.player,
                               s.record.revision, s.record.schema, cfg.save_every);
                // ⚠ LAB ONLY: D1_STORE_SEED_COMPLETED (run fg2j). Each listed activity the record
                // has no completion of is completed aside in the profile the client gets at
                // sign-on, so the client launches the next story activity itself (A Guardian Rises
                // done: the reveal, 165, launched for real rather than through a remap).
                for index in seed_completed_from(std::env::var("D1_STORE_SEED_COMPLETED").ok().as_deref()) {
                    if s.chr().completions.contains_key(&index) {
                        continue;
                    }
                    match seed_completion(&mut s, index) {
                        Ok(w) => tracing::warn!("      ⚠ D1_STORE_SEED_COMPLETED (lab only): {w}"),
                        Err(e) => tracing::warn!("      ⛔ D1_STORE_SEED_COMPLETED: activity {index} not completed ({e:#})"),
                    }
                }
                record_cutscenes(&mut s);
                // Reputation granted while the profile was undecoded, or a record from before the
                // profile carried it, is folded in first; then a changed object is re-encoded.
                // At sign-on only the served bytes exist: decode them for this (p1b/p2).
                let oracle = crate::vendor::oracle_path();
                s.fold_reputation_at_signon(
                    |p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-profile-in")),
                    |o| crate::vendor::encode(&oracle, "0x80801743", o, &crate::vendor::unique_name("signon-profile-out")).map(|e| e.0),
                );
                s.ensure_factions();
                if let Err(e) = s.sync_reputation() {
                    tracing::warn!("      ⛔ player store: reputation not folded into the profile ({e:#})");
                }
                s.equip_held_emblem_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-emblem")));
                s.clear_light_override_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-light")));
                let template = std::env::var_os("D1_VENDOR_ITEM_TEMPLATE").and_then(|p| std::fs::read(p).ok());
                let raw = s.encode_raw_items(encode_item);
                if raw > 0 {
                    tracing::warn!("      💾 {raw} item(s) stored raw are encoded");
                }
                // Before the item check and the slots: both go by what the inventory holds.
                s.hold_worn_items_at_signon(
                    |p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-worn-profile")),
                    |e| crate::vendor::decode_object(&oracle, "0x80801732", e, &crate::vendor::unique_name("signon-worn-item")),
                );
                s.match_items_to_profile_at_signon(
                    |p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-items-profile")),
                    |e| crate::vendor::decode_object(&oracle, "0x80801732", e, &crate::vendor::unique_name("signon-item-in")),
                    |o| Ok(crate::vendor::encode(&oracle, "0x80801732", o, &crate::vendor::unique_name("signon-item-out"))?.0),
                    template.as_deref(),
                );
                // After the item check: it may have just written an element.
                s.regrid_subclasses_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801732", p, &crate::vendor::unique_name("signon-subclass")), regrid_subclass);
                s.unlock_slots_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-slots")));
                s.offer_packages_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-packages")));
                s.end_weeks_at_signon(unix_now(), |p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-allegiance")));
                s.apply_character_user_data_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-user-data")));
                s.carry_unlocks_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-unlocks")));
                if s.chr().profile_stale {
                    match reencode(&mut s) {
                        Ok(()) => tracing::warn!("      💾 the stored profile was edited since it was encoded: re-encoded"),
                        Err(e) => tracing::warn!("      ⛔ player store: re-encoding the edited profile failed ({e:#}); serving the last encoding"),
                    }
                }
                let now = (unix_now() / 60) as i64;
                let resets = s.roll_vendor_resets(&VendorResets::load(), now);
                for r in &resets {
                    tracing::warn!("      💾 vendor reset: {r}");
                }
                if let Err(e) = s.save(&format!("signed on; {} vendor reset(s) since the last session", resets.len())) {
                    tracing::warn!("      ⛔ player store: {e}");
                }
                if let Some(path) = cfg.control.clone() {
                    start_control(path);
                }
                start_periodic_save(cfg.save_every);
                crate::vendor::repair_loadout_after_signon(None);
                crate::vendor::hand_out_mission_items(None);
                Some(Mutex::new(s))
            }
            Err(e) => {
                tracing::warn!("      ⛔⛔ player store {} NOT USED ({e:#}): serving the fixtures; the record is left as it is", cfg.dir.display());
                None
            }
        }
    }).as_ref()
}

/// The Tower arrival cinematic that follows A Guardian Rises (164).
const TOWER_ARRIVAL: u16 = 165;

/// The cinematic activities that follow a story mission, with every difficulty of that mission. The client
/// launches the cinematic once, as the mission ends, and offers it nowhere again.
const CUTSCENE_AFTER: [(&[u16], u16); 4] = [
    (&[164], TOWER_ARRIVAL),
    (&[184, 185, 616], 186),      // A Stranger's Call: The Awoken
    (&[193, 194, 526, 584], 195), // Eye of a Gate Lord: A Key Awaits, which shows Mars on the Director
    (&[204, 205, 530, 588], 206), // The Black Garden: A Hero's Return
];

/// The cinematics not completed though the mission before them is.
fn cutscenes_unrecorded<T>(completions: &BTreeMap<u16, T>) -> Vec<u16> {
    CUTSCENE_AFTER.iter()
        .filter(|(missions, film)| missions.iter().any(|m| completions.contains_key(m)) && !completions.contains_key(film))
        .map(|&(_, film)| film)
        .collect()
}

/// The Director reads the cinematic's completion: 165 for the Tower node, 195 for Mars. A player who left before its end,
/// or whose session never ran it, had that place locked for good.
fn record_cutscenes(s: &mut Store) {
    for film in cutscenes_unrecorded(&s.chr().completions) {
        match seed_completion(s, film) {
            Ok(w) => tracing::warn!("      💾 a cutscene past its mission is recorded as seen: {w}"),
            Err(e) => tracing::warn!("      ⛔ cutscene {film} is not recorded ({e:#}): what it opens stays locked"),
        }
    }
}

/// `D1_STORE_SEED_COMPLETED=164[,…]`: the activity indices to seed completed (lab only).
pub fn seed_completed_from(value: Option<&str>) -> Vec<u16> {
    value.unwrap_or("").split(',').filter_map(|v| v.trim().parse().ok()).collect()
}

/// Complete `index` aside in `s`'s served profile (its subs and XP; field [6] left as seeded),
/// re-encoded and adopted, so the next sign-on serves it, and the record notes the completion.
fn seed_completion(s: &mut Store, index: u16) -> anyhow::Result<String> {
    let oracle = crate::vendor::oracle_path();
    let mut obj = match (s.chr().profile_object.clone(), s.chr().profile.clone()) {
        (Some(o), _) => o,
        (None, Some(p)) => crate::vendor::decode_object(&oracle, "0x80801743", &p, "store-seed-in")?,
        (None, None) => anyhow::bail!("no served profile to edit"),
    };
    let what = apply_seed_completion(s, &mut obj, index)?;
    let (encoded, _) = crate::vendor::encode(&oracle, "0x80801743", &obj, &crate::vendor::unique_name("store-seed-out"))?;
    s.set_profile(&encoded, "seed-completed");
    for e in s.adopt_object(&encoded, obj)? {
        tracing::warn!("      💾 {e}");
    }
    s.save(&format!("seed: {what}"))?;
    Ok(what)
}

/// The edit and the record of [`seed_completion`], without the codec: `obj` gains the completion,
/// the record notes it.
pub(crate) fn apply_seed_completion(s: &mut Store, obj: &mut [u8], index: u16) -> anyhow::Result<String> {
    let what = edit_profile(obj, &Command::CompleteAside(index), s)?;
    let summary = summarize(obj, &s.curves);
    let revision = s.record.revision + 1;
    for e in s.record_completion(index, summary.xp, summary.level, revision) {
        tracing::warn!("      💾 {e}");
    }
    Ok(format!("activity {index} seeded completed: {what}"))
}

// ── several players (stream O3) ─────────────────────────────────────────────────────────────

/// The other players' stores, by account: opened on first use from `identities.json`'s identity
/// (integration review, finding 4). The responder's own player is [`global`]'s.
fn other_stores() -> &'static Mutex<BTreeMap<u64, &'static Mutex<Store>>> {
    static O: OnceLock<Mutex<BTreeMap<u64, &'static Mutex<Store>>>> = OnceLock::new();
    O.get_or_init(Default::default)
}

fn others() -> Vec<&'static Mutex<Store>> {
    other_stores().lock().map(|m| m.values().copied().collect()).unwrap_or_default()
}

struct IdentitySnapshot {
    bytes: Vec<u8>,
    players: BTreeMap<String, Identity>,
}

struct IdentityCache(Mutex<Option<Arc<IdentitySnapshot>>>);

static FILED: IdentityCache = IdentityCache(Mutex::new(None));

// Retain just one file and its decoded map. Larger stores still work, uncached.
const MAX_CACHED_IDENTITY_BYTES: usize = 8 * 1024 * 1024;

impl IdentityCache {
    fn read(&self, dir: &Path) -> Option<Arc<IdentitySnapshot>> {
        // A grant must see this read, even after a same-size edit or a concurrent replacement.
        // Only the bytes determine the map. Keep file I/O, comparison and parsing outside the lock.
        let path = dir.join("identities.json");
        let bytes = std::fs::read(&path).ok()?;
        let last = self.0.lock().ok().and_then(|slot| slot.clone());
        if let Some(hit) = last.filter(|s| s.bytes == bytes) {
            return Some(hit);
        }

        let (v, recovered) = parse_json_recovering(&path, &bytes).ok()?;
        let ids: Identities = serde_json::from_value(v).ok()?;
        let current = Arc::new(IdentitySnapshot { bytes, players: ids.players });
        // A recovered map belongs to .prev, never to the broken bytes we just read.
        if recovered.is_none() && current.bytes.capacity() <= MAX_CACHED_IDENTITY_BYTES {
            let _old = self.0.lock().ok().and_then(|mut slot| slot.replace(current.clone()));
        }
        Some(current)
    }
}

/// The player `identities.json` in `dir` files under exactly this identity (account, character
/// and profile), if any.
pub fn filed_player(dir: &Path, id: &Identity) -> Option<String> {
    FILED.read(dir)?.players.iter().find_map(|(p, i)| (i == id).then(|| p.clone()))
}

/// The player filed with this account and character (a grant's identity names both), if any.
pub fn filed_identity(dir: &Path, account: u64, character: u64) -> Option<Identity> {
    FILED.read(dir)?.players.values().find(|i| i.account == account && i.named_by(character)).copied()
}

/// Every filed player by online id with their account. Unlike [`identity_for`], it files nobody.
pub fn filed_players() -> Vec<(String, u64)> {
    let filed = Config::from_env().and_then(|cfg| FILED.read(&cfg.dir));
    filed.map(|ids| ids.players.iter().map(|(name, i)| (name.clone(), i.account)).collect()).unwrap_or_default()
}

/// The filed player whose character (or profile, [`Identity::named_by`]) is `character` (a grant
/// that names only a key), if exactly one.
pub fn filed_character(dir: &Path, character: u64) -> Option<Identity> {
    let ids = FILED.read(dir)?;
    let mut found = ids.players.values().copied().filter(|i| i.named_by(character));
    let first = found.next()?;
    found.next().is_none().then_some(first)
}

/// The store of the player with identity `id`: the responder's own ([`global`]) for its identity,
/// else that player's record in `dir`, opened (and seeded from the fixtures on first sight) once.
/// None when the store is off, or no player in `identities.json` has exactly this identity: a
/// record is only ever opened for a filed player, so a grant matched by identity can only pay a
/// real one.
pub fn store_of(id: &Identity) -> Option<&'static Mutex<Store>> {
    let primary = global()?;
    if primary.lock().ok().is_some_and(|s| s.identity() == *id) {
        return Some(current(primary));
    }
    let cfg = Config::from_env()?;
    open_other(&cfg.dir, id)
}

/// `m`, reloaded first if its Guardian was reset. A store another thread holds is left to its next save or use.
fn current(m: &'static Mutex<Store>) -> &'static Mutex<Store> {
    if let Ok(mut s) = m.try_lock() {
        if let Err(e) = if s.stale() { s.reload() } else { Ok(()) } {
            tracing::warn!("      ⛔ player store: the reset was not applied ({e:#}); the Guardian stays");
        }
    }
    m
}

/// The served profile of a player's Guardian about to play, after the edits a sign-on makes. How many of its items were
/// written anew to match it.
fn ready_profile(s: &mut Store, player: &str) -> usize {
    record_cutscenes(s);
    let oracle = crate::vendor::oracle_path();
    let light = s.clear_light_override_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-light-other")));
    let worn = s.hold_worn_items_at_signon(
        |p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-worn-profile-other")),
        |e| crate::vendor::decode_object(&oracle, "0x80801732", e, &crate::vendor::unique_name("signon-worn-item-other")),
    );
    let slots = s.unlock_slots_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-slots-other")));
    let unlocks = s.carry_unlocks_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-unlocks-other")));
    let week = s.end_weeks_at_signon(unix_now(), |p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-allegiance-other")));
    let offers = s.offer_packages_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-packages-other")));
    if light || worn || slots || unlocks || week || offers {
        if let Err(e) = reencode(s) {
            tracing::warn!("      ⛔ player store: re-encoding '{player}' after the sign-on edits failed ({e:#}); serving the last encoding");
        }
    }
    let template = std::env::var_os("D1_VENDOR_ITEM_TEMPLATE").and_then(|p| std::fs::read(p).ok());
    s.match_items_to_profile_at_signon(
        |p| crate::vendor::decode_object(&oracle, "0x80801743", p, &crate::vendor::unique_name("signon-items-profile-other")),
        |e| crate::vendor::decode_object(&oracle, "0x80801732", e, &crate::vendor::unique_name("signon-item-in-other")),
        |o| Ok(crate::vendor::encode(&oracle, "0x80801732", o, &crate::vendor::unique_name("signon-item-out-other"))?.0),
        template.as_deref(),
    )
}

/// [`store_of`] for another player, in `dir`.
fn open_other(dir: &Path, id: &Identity) -> Option<&'static Mutex<Store>> {
    let mut map = other_stores().lock().ok()?;
    if let Some(m) = map.get(&id.account) {
        return m.lock().ok().is_some_and(|s| s.identity() == *id).then(|| current(m));
    }
    let Some(player) = filed_player(dir, id) else {
        tracing::warn!("      ⛔ player store: no player in identities.json is {:#x}/{:#x}/{:#x}", id.account, id.character, id.profile);
        return None;
    };
    match Store::open(dir, id.account, id.character, id.profile, &Sources::from_env()) {
        Ok(mut s) => {
            // D1_LIGHT_FROM_GEAR: another player's first serve is cleared too (as global() does).
            let oracle = crate::vendor::oracle_path();
            let matched = ready_profile(&mut s, &player);
            let raw = s.encode_raw_items(encode_item);
            if raw + matched > 0 {
                let what = format!("{raw} item(s) stored raw are encoded, {matched} item(s) matched to the profile");
                tracing::warn!("      💾 player store: '{player}': {what}");
                if let Err(e) = s.save(&what) {
                    tracing::warn!("      ⛔ player store: {e}");
                }
            }
            if s.record.player != player {
                s.record.player = player.clone();
                let _ = s.save(&format!("player {player}"));
            }
            if s.regrid_subclasses_at_signon(|p| crate::vendor::decode_object(&oracle, "0x80801732", p, &crate::vendor::unique_name("signon-subclass-other")), regrid_subclass) > 0 {
                if let Err(e) = s.save("signed on") {
                    tracing::warn!("      ⛔ player store: {e}");
                }
            }
            tracing::warn!("      💾 player store: '{player}' ({:#x}) opened beside the responder's own player (D1_MP=1)", id.account);
            let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
            map.insert(id.account, m);
            // The sign-on loadout repair global() runs for the responder's own player (a held,
            // unequipped ship or primary). It runs on its own thread, after this lock is released.
            crate::vendor::repair_loadout_after_signon(Some(*id));
            crate::vendor::hand_out_mission_items(Some(*id));
            Some(m)
        }
        Err(e) => {
            tracing::warn!("      ⛔ player store: '{player}' NOT opened ({e:#})");
            None
        }
    }
}

#[cfg(test)]
thread_local! {
    /// Tests: the store `current_store` answers with on this thread, without `D1_STORE`.
    pub static TEST_STORE: std::cell::Cell<Option<&'static Mutex<Store>>> = const { std::cell::Cell::new(None) };
}

/// Save the given stores for a session event, each only if it has changes waiting; a failure is
/// logged and never returned. Returns how many wrote.
pub fn save_event_in(stores: &[&Mutex<Store>], what: &str) -> usize {
    let mut wrote = 0;
    for m in stores {
        // A poisoned lock still holds the record: save what is there.
        let mut s = m.lock().unwrap_or_else(|e| e.into_inner());
        match s.save_if_dirty(what) {
            Ok(true) => wrote += 1,
            Ok(false) => {}
            Err(e) => tracing::warn!("      ⛔ player store {what} save: {e:#}"),
        }
    }
    wrote
}

/// A session event for the current player ("signout", "disconnect"): save that player's record if
/// anything waits. Nothing happens with `D1_STORE` off.
pub fn save_event(what: &str) {
    if let Some(m) = current_store() {
        save_event_in(&[m], what);
    }
}

/// The process is ending: save every open record that has changes waiting. Nothing with the store off.
pub fn save_all(what: &str) {
    if let Some(m) = global() {
        let all: Vec<&Mutex<Store>> = std::iter::once(m).chain(others()).collect();
        save_event_in(&all, what);
    }
}

/// The level the store's profile gives its character; None when it names no level (it would read as 1).
pub fn known_level(s: &Store) -> Option<u32> {
    s.chr().summary.as_ref().filter(|m| m.progressions.contains_key(&progression::CHARACTER_LEVEL_INDEX)).map(|m| m.level)
}

/// The current character's level from its profile; None when not known (callers take 40: no change).
pub fn level_now() -> Option<u32> {
    current_store()?.lock().ok().and_then(|s| s.chr().summary.as_ref().map(|m| m.level))
}

/// The current character's Light from its equipped gear now ([`store_gear_light`]; `D1_LIGHT_FROM_GEAR`),
/// for the Cryptarch's decode under `D1_DECODE_AT_GUARDIAN_LIGHT`. None with the store or the knob off.
pub fn gear_light_now() -> Option<u32> {
    current_store()?.lock().ok().and_then(|s| store_gear_light(&s))
}

/// The store the current work is for (`players::current`): the connection's or thread's player,
/// else the responder's own.
pub fn current_store() -> Option<&'static Mutex<Store>> {
    #[cfg(test)]
    if let Some(m) = TEST_STORE.with(|t| t.get()) {
        return Some(m);
    }
    match crate::players::current() {
        Some(id) if crate::players::current_is_other() => store_of(&id),
        _ => global().map(current),
    }
}

/// A player's own copy of a push file: the knob's path for the responder's own player (`None`),
/// else `<stem>-<account>.<ext>` beside it, which only that player's primary connection delivers.
pub fn player_file(base: &Path, account: Option<u64>) -> PathBuf {
    let Some(account) = account else { return base.to_path_buf() };
    let stem = base.file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_default();
    let name = match base.extension() {
        Some(e) => format!("{stem}-{account:016x}.{}", e.to_string_lossy()),
        None => format!("{stem}-{account:016x}"),
    };
    base.with_file_name(name)
}

fn other_account() -> Option<u64> {
    crate::players::current().filter(|_| crate::players::current_is_other()).map(|i| i.account)
}

/// `D1_PROFILE_PUSH_FILE` for the current player ([`player_file`]).
pub fn profile_push_file() -> Option<PathBuf> {
    std::env::var_os("D1_PROFILE_PUSH_FILE").filter(|p| !p.is_empty()).map(|p| player_file(Path::new(&p), other_account()))
}

/// `D1_ACCOUNT_PUSH_FILE` for the current player ([`player_file`]).
pub fn account_push_file() -> Option<PathBuf> {
    std::env::var_os("D1_ACCOUNT_PUSH_FILE").filter(|p| !p.is_empty()).map(|p| player_file(Path::new(&p), other_account()))
}

/// How soon a save that failed is tried again (ours).
const RETRY: std::time::Duration = std::time::Duration::from_secs(5);

/// The world server's periodic save: every `every`, save if anything is waiting; before that only what a failed save left.
fn start_periodic_save(every: std::time::Duration) {
    std::thread::spawn(move || {
        let mut last = std::time::Instant::now();
        loop {
            std::thread::sleep(every.min(RETRY));
            let Some(m) = global() else { return };
            let due = last.elapsed() >= every;
            if due {
                last = std::time::Instant::now();
            }
            save_waiting(std::iter::once(m).chain(others()), due);
        }
    });
}

/// Save what waits in `stores`: all of it when the periodic save is `due`, else only where the last save failed.
fn save_waiting<'a>(stores: impl IntoIterator<Item = &'a Mutex<Store>>, due: bool) {
    for m in stores {
        if let Ok(mut s) = m.lock() {
            if due || s.unwritten {
                if let Err(e) = s.flush() {
                    tracing::warn!("      ⛔ player store periodic save: {e:#}");
                }
            }
        }
    }
}

/// 56578 decoded layout (profile object 0x80801743): the stat-override present byte. Source:
/// notes/ps4-56578-level1-2026-11-02.md (the flag at +0x6FDC, key +0x6FE0, Light 385 at +0x6FE4,
/// edited through the client's codec).
const STAT_OVERRIDE_PRESENT_AT: usize = 0x6FDC;
/// 56578 decoded layout: the first of the stat-override entries.
const STAT_OVERRIDE_ENTRIES_AT: usize = 0x6FE0;
/// 56578 decoded layout: the number of stat-override entries.
const STAT_OVERRIDE_ENTRIES: usize = 7;
/// 56578 decoded layout: bytes per entry, `{ u8 key at +0, i32 LE value at +4 }`.
const STAT_OVERRIDE_STRIDE: usize = 8;
/// 56578 decoded layout: the key of an absent entry.
const STAT_OVERRIDE_ABSENT: u8 = 0xFF;

/// `D1_SUBCLASS_LEVELS=1`: a created Guardian's subclass starts at XP 0 with only its base nodes, and
/// the equipped subclass earns the XP the Guardian earns. The abilities then unlock as in the
/// original: grenade at level 2, jump 3, Super 4, melee 5, each chosen on the subclass screen (801).
pub(crate) fn subclass_levels() -> bool {
    std::env::var("D1_SUBCLASS_LEVELS").is_ok_and(|v| v == "1")
}

/// `D1_LIGHT_FROM_GEAR=1`: the served profile carries no Light/stat override, so the client derives
/// Light from the equipped gear.
pub(crate) fn light_from_gear() -> bool {
    std::env::var("D1_LIGHT_FROM_GEAR").is_ok_and(|v| v == "1")
}

/// Clear the profile's stat override: the present byte 0 and every entry `{0xFF, 0}` (the bulk
/// reader 0x281860 applies each non-0xFF entry, and `{0, 0}` would set Light to 0). Every other
/// byte is untouched. Returns whether anything changed; a too-short object is left alone.
pub fn clear_stat_override(obj: &mut [u8]) -> bool {
    let end = STAT_OVERRIDE_ENTRIES_AT + STAT_OVERRIDE_ENTRIES * STAT_OVERRIDE_STRIDE;
    if obj.len() < end {
        return false;
    }
    let before = obj[STAT_OVERRIDE_PRESENT_AT..end].to_vec();
    obj[STAT_OVERRIDE_PRESENT_AT] = 0;
    for i in 0..STAT_OVERRIDE_ENTRIES {
        let at = STAT_OVERRIDE_ENTRIES_AT + i * STAT_OVERRIDE_STRIDE;
        obj[at] = STAT_OVERRIDE_ABSENT;
        obj[at + 4..at + 8].copy_from_slice(&0i32.to_le_bytes());
    }
    obj[STAT_OVERRIDE_PRESENT_AT..end] != before[..]
}

fn log_light_override_off() {
    static ONCE: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);
    if !ONCE.swap(true, std::sync::atomic::Ordering::Relaxed) {
        tracing::warn!("      💾 profile: the Light override is off (Light follows the gear)");
    }
}

/// Encode the edited profile object into the served payload (the client's codec).
fn reencode(s: &mut Store) -> anyhow::Result<()> {
    s.sync_reputation()?;
    let mut obj = s.chr().profile_object.clone().ok_or_else(|| anyhow::anyhow!("no profile object"))?;
    if light_from_gear() && clear_stat_override(&mut obj) {
        log_light_override_off();
        s.chr_mut().profile_object = Some(obj.clone());
    }
    let oracle = crate::vendor::oracle_path();
    let (encoded, _) = crate::vendor::encode(&oracle, "0x80801743", &obj, &crate::vendor::unique_name("store-reencode"))?;
    let c = s.chr_mut();
    c.profile = Some(encoded);
    c.profile_source = "store".into();
    c.profile_stale = false;
    Ok(())
}

/// Lend the responder's store to another stream: None when it is off (`D1_STORE` unset).
#[allow(dead_code)] // an entry point for streams I, M, J and H; not called by the responder yet
pub fn with_store<T>(f: impl FnOnce(&mut dyn PlayerStore) -> T) -> Option<T> {
    let m = current_store()?;
    let mut s = m.lock().ok()?;
    Some(f(&mut *s))
}

/// [`with_store`] for a change of several steps: [`Store::whole`]. An error too when the store is off.
pub fn change_whole<T>(f: impl FnOnce(&mut dyn PlayerStore) -> anyhow::Result<T>) -> anyhow::Result<T> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the player store is off"))?;
    m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?.whole(|s| f(s))
}

/// After a [`PlayerStore`] edit to the profile (XP or reputation): re-encode, save, and push
/// (`D1_PROFILE_PUSH_FILE`) as the control commands do. Nothing to do when it isn't stale.
pub fn push_profile(what: &str) -> anyhow::Result<()> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    let encoded = {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let Some(encoded) = prepare_profile_push(&mut s, what)? else { return Ok(()) };
        encoded
    };
    write_push(&encoded)
}

/// Push the profile though nothing in it changed (what waits in it goes along): the client works its unlock flags out anew
/// when it takes one. Waits for the push before it, so not on a connection's own thread.
fn push_profile_anew(what: &str) -> anyhow::Result<()> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    let encoded = {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        match prepare_profile_push(&mut s, what)? {
            Some(encoded) => Some(encoded),
            None => s.chr().profile.clone(),
        }
    };
    encoded.map_or(Ok(()), |e| write_push(&e))
}

/// The unlock object (`0x80801941`) each account was last served.
static UNLOCKS_SERVED: Mutex<BTreeMap<u64, Vec<u8>>> = Mutex::new(BTreeMap::new());

/// Whether `account` is served another unlock object than last time; the first is no change.
fn unlocks_changed(served: &mut BTreeMap<u64, Vec<u8>>, account: u64, tail: &[u8]) -> bool {
    served.insert(account, tail.to_vec()).is_some_and(|before| before != tail)
}

/// The current player was served the unlock object `tail`, at the sign-in (503) or on arrival in orbit (205, `later`). One that
/// changed in between is followed by a profile push. Without one the game went on with the old flags: a flawless Passage's
/// 3914 went out twice, and neither the Lighthouse nor the game's own word of it (its rule: nine wins and 3914) came up, in a
/// native run (31 December 2026) where no push followed. By the client's code a family-4 push has it work them out anew
/// (`ps4/design/grants-and-unlocks.md` 2.7).
pub fn unlocks_served(tail: &[u8], later: bool) {
    // Only where the weekends change them: elsewhere the push stays as it was.
    if !crate::investment::trials::weekends_on() {
        return;
    }
    let account = crate::players::current().unwrap_or_else(crate::players::primary).account;
    let changed = UNLOCKS_SERVED.lock().is_ok_and(|mut s| unlocks_changed(&mut s, account, tail));
    if !(changed && later) || profile_push_file().is_none() {
        return;
    }
    crate::vendor::spawn_as_player(|| {
        // The reply goes out first.
        std::thread::sleep(std::time::Duration::from_secs(2));
        match push_profile_anew("the unlock flags changed") {
            Ok(()) => tracing::info!("      ⭐ the unlock flags changed since they were last served: the profile goes out again"),
            Err(e) => tracing::warn!("      ⛔ the unlock flags changed, but the profile did not go out again ({e:#})"),
        }
    });
}

/// Created looks being saved and sent, in any connection of this process.
static LOOKS_SENDING: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(0);

/// Held from a created look's save to its last push: a profile edit pushed in between could be
/// overwritten by the look's next one ([`look_sending`]).
struct LookSending;

impl LookSending {
    fn begin() -> Self {
        LOOKS_SENDING.fetch_add(1, std::sync::atomic::Ordering::SeqCst);
        LookSending
    }
}

impl Drop for LookSending {
    fn drop(&mut self) {
        LOOKS_SENDING.fetch_sub(1, std::sync::atomic::Ordering::SeqCst);
    }
}

pub fn look_sending() -> bool {
    LOOKS_SENDING.load(std::sync::atomic::Ordering::SeqCst) > 0
}

/// Push items made or changed in the session, one per push, each with the profile as it is then. The
/// client has only the items of its sign-on: an equipped one it was never sent crashes it when an
/// activity starts (#670), which a new Guardian's emblem did.
fn push_items(items: &[(u64, Vec<u8>)]) -> anyhow::Result<()> {
    for (soid, element) in items {
        // The profile push before it may have carried it: a second one is a second pick-up notice.
        wait_for_push_taken();
        if view(|s| !s.unsent.contains(soid) && s.chr().items.iter().any(|i| i.soid == *soid)).unwrap_or(false) {
            continue;
        }
        let Some(profile) = view(|s| s.chr().profile.clone()).flatten() else { return Ok(()) };
        write_push_with_item(&profile, Some((*soid, element)))?;
        wait_for_push_taken();
        wait_for_item_taken();
        if profile_push_file().is_some_and(|p| p.exists()) {
            anyhow::bail!("the client took no push for item {soid:#x}; the rest go out at its next sign-on");
        }
    }
    Ok(())
}

/// Equipment entries (20 x 64 B: SOID, content index, pattern, art, dyes) in the peer view and in
/// the character object.
const CHARACTER_EQUIPMENT_AT: usize = 0x250;
const EQUIPMENT_BYTES: usize = 20 * 64;

/// The equipment list a pickup leaves on a Guardian of `class`, from its own (`current`) and the
/// grant card's (`grant`, the tutorial Titan with the reward): a Titan takes the grant's list; any
/// other class keeps its own gear and subclass and takes only the weapon entries (equipped ordinals
/// 6, 7 and 8), with the art arrangement of its class where the table has one. The grant card's
/// armour and subclass are the Titan's, and a Titan's helm does not fit a Hunter or Warlock. A Titan
/// that keeps its own card (`own`, [`pickup_keeps_own_cards`]) takes only the weapons too.
pub fn grant_list_for_class(current: &[u8], grant: &[u8], class: u8, own: bool) -> Vec<u8> {
    if (class == 0 && !own) || class > 2 || current.len() != EQUIPMENT_BYTES || grant.len() != EQUIPMENT_BYTES {
        return grant.to_vec();
    }
    let mut list = current.to_vec();
    for ordinal in 6..=8usize {
        let at = 64 * ordinal;
        list[at..at + 64].copy_from_slice(&grant[at..at + 64]);
        let content = u16::from_le_bytes([list[at + 8], list[at + 9]]);
        if content != 0xFFFF {
            if let Some((arrangement, _)) = art_row(content, class) {
                list[at + 0x0C..at + 0x0E].copy_from_slice(&arrangement.to_le_bytes());
            }
        }
    }
    list
}

/// A pickup's equipment change on this character's own objects: the equipment list of `grant_peer`
/// (a peer view, e.g. the `D1_LOOT_GRANT_ROSTER` card with the rifle in the primary slot) written
/// into the stored peer view and the stored character object, which keep everything else (the
/// created Guardian's face among it). Returns (peer view, character), both stored.
///
/// The character's own list is what re-equips the live player: with only the peer cards pushed the
/// rifle reached the HUD and stayed out of hand until the Ghost was summoned and put away.
pub fn grant_equipment(grant_peer: &[u8]) -> anyhow::Result<(Vec<u8>, Vec<u8>)> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off (D1_STORE)"))?;
    let oracle = crate::vendor::oracle_path();
    let source = decoded(&oracle, PEER_TAG, grant_peer)?;
    let list = source
        .get(PEER_EQUIPMENT_AT..PEER_EQUIPMENT_AT + EQUIPMENT_BYTES)
        .ok_or_else(|| anyhow::anyhow!("the grant's peer view is short"))?
        .to_vec();
    let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let peer_at = s.chr().roster.iter().position(|c| c.name.starts_with("f0t1-"));
    let peer = match peer_at {
        Some(i) => s.chr().roster[i].payload.clone(),
        None => grant_peer.to_vec(),
    };
    let (character, stored) = character_or_derived(&s, &oracle)?;
    let mut peer_obj = decoded(&oracle, PEER_TAG, &peer)?;
    write_peer_level(&mut peer_obj, store_level(&s), store_gear_light(&s));
    write_level_part(&mut peer_obj, PEER_LEVEL_PART_AT, store_level_part(&s));
    let class = peer_obj.get(0x0A).copied().unwrap_or(0);
    let list = grant_list_for_class(&peer_obj[PEER_EQUIPMENT_AT..PEER_EQUIPMENT_AT + EQUIPMENT_BYTES], &list, class, pickup_keeps_own_cards(create_if_new(), s.chr().created));
    let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
    drop_replaced_weapon_tables(&mut peer_obj, 0, &list);
    peer_obj[PEER_EQUIPMENT_AT..PEER_EQUIPMENT_AT + EQUIPMENT_BYTES].copy_from_slice(&list);
    let mut char_obj = decoded(&oracle, CARD_TAG, &character)?;
    write_card_level(&mut char_obj, store_level(&s), store_gear_light(&s));
    write_level_part(&mut char_obj, CARD_LEVEL_PART_AT, store_level_part(&s));
    drop_replaced_weapon_tables(&mut char_obj, shift, &list);
    char_obj
        .get_mut(CHARACTER_EQUIPMENT_AT..CHARACTER_EQUIPMENT_AT + EQUIPMENT_BYTES)
        .ok_or_else(|| anyhow::anyhow!("the character object is short"))?
        .copy_from_slice(&list);
    // The stored cards are what a level-up sends again: they carry the new weapon's stats.
    let mut attacks = store_attacks(&s);
    if weapon_attack_enabled() {
        for slot in 0..PEER_WEAPON_TABLES.len() {
            let e = PEER_EQUIPMENT_AT + PEER_EQUIPMENT_STRIDE * (6 + slot);
            if let Some(soid) = peer_obj.get(e..e + 8).map(|b| u64::from_le_bytes(b.try_into().unwrap())) {
                if !attacks.contains_key(&soid) {
                    if let Some(a) = item_attack_by_soid(&s, soid) {
                        attacks.insert(soid, a);
                    }
                }
            }
        }
    }
    finish_weapon_tables(&mut peer_obj, 0, &attacks);
    finish_weapon_tables(&mut char_obj, shift, &attacks);
    let (peer, character) = std::thread::scope(|t| {
        let p = t.spawn(|| crate::vendor::encode(&oracle, PEER_TAG, &peer_obj, &crate::vendor::unique_name("grant")));
        let c = t.spawn(|| crate::vendor::encode(&oracle, CARD_TAG, &char_obj, &crate::vendor::unique_name("grant")));
        (p.join(), c.join())
    });
    let peer = peer.map_err(|_| anyhow::anyhow!("peer encode panicked"))??.0;
    let character = character.map_err(|_| anyhow::anyhow!("character encode panicked"))??.0;
    if let Some(i) = peer_at {
        s.chr_mut().roster[i].payload = peer.clone();
    }
    if stored {
        s.chr_mut().character = Some(character.clone());
    }
    bump_loadout_generation();
    s.save_or_later("a pickup's equipment");
    Ok((peer, character))
}

/// The equipment entry the in-world loadout reads for one item: `+0x00` instance, `+0x08` content
/// index, `+0x0A` weapon object (0 = none), `+0x0C` art arrangement (`0xFFFF` = none). The rest of
/// the entry is kept as it was.
pub fn write_equipment_entry(entry: &mut [u8], soid: u64, content: u16, weapon_object: u16, arrangement: u16) {
    entry[0..8].copy_from_slice(&soid.to_le_bytes());
    entry[8..10].copy_from_slice(&content.to_le_bytes());
    entry[10..12].copy_from_slice(&(if weapon_object == 0xFFFF { 0 } else { weapon_object }).to_le_bytes());
    entry[12..14].copy_from_slice(&arrangement.to_le_bytes());
}

/// `(arrangement, weapon object)` of `content` for `class`, from the game's own definitions
/// (`d1-oracle art-arrangement write` over the item's element, as the dress step and the Khvostov
/// grant's art row were made). Needs `D1_PKGDIR` (the packages) and `D1_ORACLE_WORKDIR` (a folder at
/// or below the one holding `capture-rig/builds/later-56578/item-content-index.tsv`).
fn art_numbers(oracle: &str, element: &[u8], content: u16, class: u8) -> anyhow::Result<(u16, u16)> {
    let cached = || art_cache().lock().ok().and_then(|c| c.get(&(content, class)).copied());
    let found = match cached().or_else(|| art_table_loaded().then(cached).flatten()) {
        Some(a) => a,
        None => art_lookup(oracle, &[element.to_vec()], class)?
            .get(&content)
            .copied()
            .ok_or_else(|| anyhow::anyhow!("no art row for content {content}, class {class}"))?,
    };
    let overrides = std::env::var("D1_WEAPON_OBJECT_OVERRIDES").unwrap_or_default();
    Ok(match weapon_object_override(&overrides, content) {
        Some(object) => (found.0, object),
        None => found,
    })
}

/// A local experiment knob: `D1_WEAPON_OBJECT_OVERRIDES="content=object,..."` replaces the weapon
/// object the definitions give for those items (to test whether a different object record fixes an
/// item's in-hand behaviour). Unset, the definitions' value is used.
fn weapon_object_override(spec: &str, content: u16) -> Option<u16> {
    spec.split(',').find_map(|pair| {
        let (c, o) = pair.trim().split_once('=')?;
        (c.trim().parse::<u16>().ok()? == content).then(|| o.trim().parse::<u16>().ok()).flatten()
    })
}

/// Art numbers already looked up: (content, class) -> (arrangement, weapon object). A lookup starts
/// the codec and reads the packages (seconds), so an equip should not wait for one.
fn art_cache() -> &'static Mutex<std::collections::HashMap<(u16, u8), (u16, u16)>> {
    static C: OnceLock<Mutex<std::collections::HashMap<(u16, u8), (u16, u16)>>> = OnceLock::new();
    C.get_or_init(Default::default)
}

/// Look up every element in one codec run; the rows found are cached. Returns content -> numbers.
fn art_lookup(oracle: &str, elements: &[Vec<u8>], class: u8) -> anyhow::Result<std::collections::HashMap<u16, (u16, u16)>> {
    let dir = std::env::temp_dir().join(crate::vendor::unique_name("d1-art"));
    let inv = dir.join("inv");
    std::fs::create_dir_all(&inv)?;
    for (n, element) in elements.iter().enumerate() {
        std::fs::write(inv.join(format!("{n:03}-item.bin")), element)?;
    }
    let out = dir.join("art.tsv");
    let mut cmd = crate::oracle_proc::Command::new(oracle);
    cmd.args(["art-arrangement", "write", "--inventory"]).arg(&inv).arg("--out").arg(&out);
    if let Some(w) = std::env::var_os("D1_ORACLE_WORKDIR") {
        cmd.current_dir(w);
    }
    let o = cmd.output()?;
    let text = std::fs::read_to_string(&out).map_err(|_| {
        anyhow::anyhow!("art lookup wrote nothing: {}", String::from_utf8_lossy(&o.stderr).lines().last().unwrap_or(""))
    });
    let _ = std::fs::remove_dir_all(&dir);
    absorb_art_rows(&text?, Some(class), false)
}

/// Rows of an art table (`d1-oracle art-arrangement` columns: content, item hash, world tag, class,
/// arrangement, equip slot, curve offset, stats, weapon object) into the art caches. `keep` leaves
/// rows already cached as they are. Returns content -> numbers for `class`.
fn absorb_art_rows(text: &str, class: Option<u8>, keep: bool) -> anyhow::Result<std::collections::HashMap<u16, (u16, u16)>> {
    let mut found = std::collections::HashMap::new();
    let mut cache = art_cache().lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    for f in text.lines().filter(|l| !l.starts_with('#') && !l.starts_with("content_index")).map(|l| l.split('\t').collect::<Vec<_>>()) {
        let (Some(content), Some(row_class), Some(arrangement), Some(object)) = (
            f.first().and_then(|v| v.parse::<u16>().ok()),
            f.get(3).and_then(|v| v.parse::<u8>().ok()),
            f.get(4).and_then(|v| v.parse::<u16>().ok()),
            f.get(8).and_then(|v| v.parse::<u16>().ok()),
        ) else { continue };
        if keep && cache.contains_key(&(content, row_class)) {
            continue;
        }
        cache.insert((content, row_class), (arrangement, object));
        if let Some(slot) = f.get(5).and_then(|v| v.parse::<u8>().ok()) {
            if let Ok(mut s) = art_slot_cache().lock() {
                if !keep || !s.contains_key(&content) {
                    s.insert(content, slot);
                }
            }
        }
        if let Some(tag) = f.get(2).and_then(|v| u32::from_str_radix(v.trim_start_matches("0x"), 16).ok()) {
            if let Ok(mut w) = world_tag_cache().lock() {
                if !keep || !w.contains_key(&content) {
                    w.insert(content, tag);
                }
            }
        }
        if Some(row_class) == class {
            found.insert(content, (arrangement, object));
        }
    }
    Ok(found)
}

/// A table derived once from the game's own item definitions and committed
/// (`d1-oracle art-arrangement fixtures`, `ps4/fixtures/56578/items/`): `$D1_FIXTURES/items/<name>`
/// (D1_FIXTURES = `ps4/fixtures/56578`, as D1Paths sets it; its parent is accepted too), else found
/// above `D1_ROSTER_DIR`, the working folder or the
/// program's folder. Equips read it first: it holds what the codec lookup reads from the packages,
/// for servers without them (the VPS) and dumps a lookup fails on (a package it cannot find).
fn item_table_file(name: &str) -> Option<PathBuf> {
    let rel = Path::new("56578").join("items").join(name);
    if let Some(root) = std::env::var_os("D1_FIXTURES").filter(|v| !v.is_empty()) {
        let root = PathBuf::from(root);
        for p in [root.join("items").join(name), root.join(&rel)] {
            if p.is_file() {
                return Some(p);
            }
        }
    }
    let mut starts: Vec<PathBuf> = Vec::new();
    if let Some(r) = std::env::var_os("D1_ROSTER_DIR").filter(|v| !v.is_empty()) {
        starts.push(PathBuf::from(r));
    }
    starts.extend(std::env::current_dir().ok());
    starts.extend(std::env::current_exe().ok().and_then(|e| e.parent().map(Path::to_path_buf)));
    for start in starts {
        for dir in start.ancestors() {
            for p in [dir.join(&rel), dir.join("ps4").join("fixtures").join(&rel)] {
                if p.is_file() {
                    return Some(p);
                }
            }
        }
    }
    None
}

/// `content<TAB>a:b,c:d` rows of a committed item table (`-`: an empty list); header lines skip.
fn parse_item_pairs(text: &str) -> std::collections::HashMap<u16, Vec<(u32, u32)>> {
    text.lines()
        .filter(|l| !l.starts_with('#'))
        .filter_map(|l| {
            let (c, rest) = l.split_once('\t')?;
            let c = c.trim().parse::<u16>().ok()?;
            let rest = rest.trim();
            let pairs = if rest == "-" {
                Vec::new()
            } else {
                rest.split(',')
                    .filter_map(|p| {
                        let (a, b) = p.split_once(':')?;
                        Some((a.trim().parse().ok()?, b.trim().parse().ok()?))
                    })
                    .collect()
            };
            Some((c, pairs))
        })
        .collect()
}

fn item_pairs(name: &str) -> std::collections::HashMap<u16, Vec<(u32, u32)>> {
    match item_table_file(name).and_then(|p| std::fs::read_to_string(p).ok()) {
        Some(text) => parse_item_pairs(&text),
        None => Default::default(),
    }
}

/// A weapon's base stats (its definition's +0x50 list, what `d1-oracle character weapon-stats`
/// prints) from the committed table. None: the item is not in it (or the table is not there).
fn fixture_weapon_stats(content: u16) -> Option<Vec<(u8, u32)>> {
    static T: OnceLock<std::collections::HashMap<u16, Vec<(u32, u32)>>> = OnceLock::new();
    let t = T.get_or_init(|| item_pairs("weapon-base-stats.tsv"));
    t.get(&content).map(|v| v.iter().filter_map(|(k, v)| Some((u8::try_from(*k).ok()?, *v))).collect())
}

/// An item's default dyes (its definition's 0x8080101C list) from the committed table; `Some([])`
/// = the item has none. None: not in the table.
fn fixture_default_dyes(content: u16) -> Option<Vec<(u8, u16)>> {
    static T: OnceLock<std::collections::HashMap<u16, Vec<(u32, u32)>>> = OnceLock::new();
    let t = T.get_or_init(|| item_pairs("item-default-dyes.tsv"));
    t.get(&content).map(|v| v.iter().filter_map(|(c, d)| Some((u8::try_from(*c).ok()?, u16::try_from(*d).ok()?))).collect())
}

/// Whether a shader leaves this channel of an item alone (the definition's locked dyes).
fn dye_locked(content: u16, channel: u8) -> bool {
    static T: OnceLock<std::collections::HashMap<u16, Vec<(u32, u32)>>> = OnceLock::new();
    let t = T.get_or_init(|| item_pairs("item-locked-dyes.tsv"));
    t.get(&content).is_some_and(|v| v.iter().any(|d| d.0 == channel as u32))
}

/// The committed art table in the art caches, read once (rows a codec lookup found stay). Whether it
/// is loaded.
fn art_table_loaded() -> bool {
    static L: OnceLock<bool> = OnceLock::new();
    *L.get_or_init(|| {
        let Some(path) = item_table_file("item-art-arrangement.tsv") else { return false };
        let Ok(text) = std::fs::read_to_string(&path) else { return false };
        let rows = absorb_art_rows(&text, None, true).is_ok() && art_cache().lock().is_ok_and(|c| !c.is_empty());
        if rows {
            tracing::info!("      equip art: the committed item tables are in use ({})", path.display());
        }
        rows
    })
}

/// Fill each of the peer view's weapon stat tables that was never written (all zero; a written table
/// marks its unused entries 0xFF) with the base stats of the weapon its slot holds, from the committed
/// table. The geared roster's tables were all zero, so the held weapons had no Optics (stat 28) and
/// aiming did not zoom, on hosted and local servers alike. Returns how many it filled.
fn fill_empty_weapon_tables(peer_obj: &mut [u8]) -> usize {
    let mut n = 0;
    for (slot, &t) in PEER_WEAPON_TABLES.iter().enumerate() {
        let e = PEER_EQUIPMENT_AT + 64 * (6 + slot);
        let (Some(table), Some(c)) = (peer_obj.get(t..t + WEAPON_TABLE_BYTES), peer_obj.get(e + 8..e + 10)) else { continue };
        if table.iter().any(|b| *b != 0) {
            continue;
        }
        let content = u16::from_le_bytes([c[0], c[1]]);
        if content == 0 || content == 0xFFFF {
            continue;
        }
        let Some(stats) = fixture_weapon_stats(content).filter(|s| !s.is_empty()) else { continue };
        write_weapon_table(&mut peer_obj[t..t + WEAPON_TABLE_BYTES], &stats);
        n += 1;
    }
    n
}

/// Give each held entry of an equipment list whose dye block was never written (all zero, which the game
/// draws without colours; the seed cards are so) its item's default dyes from the committed table, the
/// shader in entry 13 over the armour (entries 1-5). A written block stays.
fn fill_unwritten_dyes(list: &mut [u8]) {
    let shader_at = 64 * SHADER_ENTRY + 8;
    let shader = list.get(shader_at..shader_at + 2)
        .and_then(|c| fixture_default_dyes(u16::from_le_bytes([c[0], c[1]])))
        .unwrap_or_default();
    for (i, entry) in list.chunks_exact_mut(64).enumerate() {
        if entry[..8] == [0; 8] || entry[EQUIPMENT_DYES_AT..EQUIPMENT_DYES_AT + 4 * DYE_SLOTS].iter().any(|b| *b != 0) {
            continue;
        }
        let content = u16::from_le_bytes([entry[8], entry[9]]);
        let Some(mut dyes) = fixture_default_dyes(content) else { continue };
        if (1..=5).contains(&i) {
            let mut over = shader.clone();
            over.retain(|d| !dye_locked(content, d.0));
            dyes = shader_over(&dyes, &over);
        }
        write_entry_dyes(entry, &dyes);
    }
}

/// The weapon stat tables of a peer view (`shift` 0) or character object (`shift`
/// `CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT`) made ready to send: each never-written one filled
/// ([`fill_empty_weapon_tables`]) and each held weapon's Attack set from `attacks`; never-written dyes
/// are filled too ([`fill_unwritten_dyes`]). Returns how many
/// were filled.
fn finish_weapon_tables(obj: &mut [u8], shift: usize, attacks: &std::collections::HashMap<u64, u32>) -> usize {
    let Some(view) = obj.get_mut(shift..) else { return 0 };
    if let Some(list) = view.get_mut(PEER_EQUIPMENT_AT..PEER_EQUIPMENT_AT + EQUIPMENT_BYTES) {
        fill_unwritten_dyes(list);
    }
    let filled = fill_empty_weapon_tables(view);
    for (slot, &t) in PEER_WEAPON_TABLES.iter().enumerate() {
        let e = PEER_EQUIPMENT_AT + PEER_EQUIPMENT_STRIDE * (6 + slot);
        let soid = view.get(e..e + 8).map(|b| u64::from_le_bytes(b.try_into().unwrap()));
        if let (Some(a), Some(table)) = (soid.and_then(|s| attacks.get(&s)), view.get_mut(t..t + WEAPON_TABLE_BYTES)) {
            set_table_attack(table, *a);
        }
    }
    filled
}

/// Zero each weapon stat table whose slot `list` (a new equipment list) gives another item than
/// `obj` holds, so [`finish_weapon_tables`] fills it for the new one.
fn drop_replaced_weapon_tables(obj: &mut [u8], shift: usize, list: &[u8]) {
    for (slot, &t) in PEER_WEAPON_TABLES.iter().enumerate() {
        let at = 64 * (6 + slot) + 8;
        if obj.get(PEER_EQUIPMENT_AT + shift + at..PEER_EQUIPMENT_AT + shift + at + 2) != list.get(at..at + 2) {
            if let Some(table) = obj.get_mut(t + shift..t + shift + WEAPON_TABLE_BYTES) {
                table.fill(0);
            }
        }
    }
}

/// An empty weapon entry names no object (`+0x0A = 0xFFFF`). 0 is record 0 of the object table, the
/// Ghost (`0x80A7E218`): the client built one per empty slot and held it, so a new Guardian started A
/// Guardian Rises with the Ghost in the palm (F54; the original shows no hands before the rifle).
/// Returns how many entries it corrected.
fn clear_empty_weapon_objects(peer_obj: &mut [u8]) -> usize {
    let mut n = 0;
    for slot in 6..9 {
        let e = PEER_EQUIPMENT_AT + 64 * slot;
        let Some(entry) = peer_obj.get_mut(e + 8..e + 12) else { continue };
        if entry[..2] == [0xFF; 2] && entry[2..] != [0xFF; 2] {
            entry[2..].fill(0xFF);
            n += 1;
        }
    }
    n
}

/// An equipped vehicle whose card names object record 0 (the Ghost) takes its definition's record.
fn fill_vehicle_object(peer_obj: &mut [u8]) -> bool {
    let Some(class) = peer_obj.get(0x0A).copied() else { return false };
    let at = PEER_EQUIPMENT_AT + 64 * VEHICLE_ENTRY;
    let Some(e) = peer_obj.get_mut(at + 8..at + 12) else { return false };
    let content = u16::from_le_bytes([e[0], e[1]]);
    if content == 0 || content == 0xFFFF || e[2..] != [0, 0] { return false }
    art_table_loaded();
    let object = art_cache().lock().ok().and_then(|c| c.get(&(content, class)).map(|a| a.1)).unwrap_or(0xFFFF);
    e[2..].copy_from_slice(&object.to_le_bytes());
    true
}

/// Content -> its definition's content tag (the art table's `world_tag`), from the lookups made.
fn world_tag_cache() -> &'static Mutex<std::collections::HashMap<u16, u32>> {
    static C: OnceLock<Mutex<std::collections::HashMap<u16, u32>>> = OnceLock::new();
    C.get_or_init(Default::default)
}

/// The vehicle's equipment entry (the sparrow).
pub const VEHICLE_ENTRY: usize = 10;

/// A vehicle's definition may give no weapon object (some Sparrows' do, 6386's gives 189), and
/// `+0x0A = 0` names record 0 of the object table: tag `0x80A7E218`, not a vehicle. Summoning it then
/// built that object, asked it for a vehicle component (`0x3090D0`), got NULL and crashed at
/// `0x7423DF` (the D1_SPARROW_PROBE capture, 14 Nov: request `+0x30 = 0x80A7E218`). `0xFFFF` is out of
/// the table's range, so its lookup (`0x54C7B0`) answers "none", which the slot builder handles.
///
/// `D1_VEHICLE_OBJECT=N` (experiment, 14 Nov): use object-table record N instead. The runtime object
/// map (emulator D1_OBJECT_MAP) shows seven objects of one class unlike any weapon (68 structure
/// types, ~39 KB: 0x80A88DA6, ...DA3, 0x80A7F86B, 0x80A7E1E6, 0x80A6A008, 0x80A6A005, 0x80A88D92), named
/// by the non-weapon record families (e.g. 128, 131, 136-148 -> 0x80A88DA6): the vehicle objects.
pub fn keep_vehicle_without_object(entry: &mut [u8], index: usize, weapon_object: u16) {
    if index == VEHICLE_ENTRY && weapon_object == 0xFFFF {
        let object = std::env::var("D1_VEHICLE_OBJECT").ok().and_then(|v| v.trim().parse::<u16>().ok()).unwrap_or(0xFFFF);
        entry[0x0A..0x0C].copy_from_slice(&object.to_le_bytes());
    }
}

/// Whether a sparrow of the game has this object record (the committed art table). Any other record is no vehicle, and the
/// game crashes when it is told to summon one ([`keep_vehicle_without_object`]).
pub fn is_vehicle_object(object: u16) -> bool {
    static T: OnceLock<std::collections::BTreeSet<u16>> = OnceLock::new();
    object != 0xFFFF && T.get_or_init(|| {
        if !art_table_loaded() {
            return Default::default();
        }
        // The art cache first, as `absorb_art_rows` holds it while it takes the other.
        let (Ok(art), Ok(slots)) = (art_cache().lock(), art_slot_cache().lock()) else { return Default::default() };
        art.iter().filter(|(k, _)| slots.get(&k.0) == Some(&(VEHICLE_ENTRY as u8))).map(|(_, a)| a.1).filter(|o| *o != 0xFFFF).collect()
    }).contains(&object)
}

/// Every model, dye and weapon stat value the committed item tables hold; all empty without them, so that nothing passes.
pub fn known_item_numbers() -> &'static crate::custom_items::Known {
    static T: OnceLock<crate::custom_items::Known> = OnceLock::new();
    T.get_or_init(|| {
        let mut known = crate::custom_items::Known::default();
        if !art_table_loaded() {
            return known;
        }
        for (ch, dye) in item_pairs("item-default-dyes.tsv").into_values().flatten() {
            if let (Ok(ch), Ok(dye)) = (u8::try_from(ch), u16::try_from(dye)) {
                known.channels.insert(ch);
                known.dyes.insert(dye);
            }
        }
        let stats = item_pairs("weapon-base-stats.tsv");
        // The art cache first, as `absorb_art_rows` holds it while it takes the other.
        let (Ok(art), Ok(slots)) = (art_cache().lock(), art_slot_cache().lock()) else { return known };
        known.models = art.values().map(|a| a.0).filter(|m| *m != 0xFFFF).collect();
        for (content, pairs) in stats {
            if !slots.get(&content).is_some_and(|s| (6..9).contains(s)) {
                continue;
            }
            for (key, value) in pairs {
                if let Ok(key) = u8::try_from(key) {
                    let most = known.stats.entry(key).or_default();
                    *most = value.max(*most);
                }
            }
        }
        known
    })
}

/// Equipment entry `+0x28`: six `{u8 channel, u8 pad, u16 dye}` (`0x808046BC` = 6 x `0x80801704`).
/// The client's slot builders (`0x9101F0`, `0x9106F0` on 56578) look one channel up in it and
/// resolve the dye through `investment_globals+0x320`; an unlisted channel gets no dye.
pub const EQUIPMENT_DYES_AT: usize = 0x28;
const DYE_SLOTS: usize = 6;
/// The definition's default-dye list: element tag `0x8080101C`, its count 8 bytes before the tag
/// and its 4-byte elements 8 bytes after (measured on the Lightmail, Vex and Generalist Shell
/// definitions, 13 Nov).
const DEFINITION_DYE_LIST: u32 = 0x8080_101C;

/// The default dyes in an item definition's bytes; empty when it lists none.
/// A definition can hold two of these lists, which never disagree on a channel: a shader's default and
/// custom dyes (a third of the shaders name one dye in the first and all three in the second), or an
/// armour piece's locked and default dyes. So a channel the first leaves out is taken from the next.
pub fn definition_dyes(def: &[u8]) -> Vec<(u8, u16)> {
    let marker = DEFINITION_DYE_LIST.to_le_bytes();
    let mut dyes: Vec<(u8, u16)> = Vec::new();
    for at in (8..def.len().saturating_sub(3)).filter(|&i| def[i..i + 4] == marker) {
        let count = u32::from_le_bytes(def[at - 8..at - 4].try_into().unwrap()) as usize;
        for k in 0..count.min(DYE_SLOTS) {
            let e = at + 8 + 4 * k;
            let Some(b) = def.get(e..e + 4) else { break };
            if dyes.len() < DYE_SLOTS && dyes.iter().all(|d| d.0 != b[0]) {
                dyes.push((b[0], u16::from_le_bytes([b[2], b[3]])));
            }
        }
    }
    dyes
}

/// Write `dyes` into an entry's dye block; unused slots are channel 0xFF (never asked for).
pub fn write_entry_dyes(entry: &mut [u8], dyes: &[(u8, u16)]) {
    for k in 0..DYE_SLOTS {
        let (ch, dye) = dyes.get(k).copied().unwrap_or((0xFF, 0xFFFF));
        let o = EQUIPMENT_DYES_AT + 4 * k;
        entry[o] = ch;
        entry[o + 1] = 0;
        entry[o + 2..o + 4].copy_from_slice(&dye.to_le_bytes());
    }
}

/// An item's default dyes from its own definition (read once per item through `d1-oracle oodle
/// entry`), or `None` when its definition tag is not known or cannot be read.
fn default_dyes(oracle: &str, content: u16) -> Option<Vec<(u8, u16)>> {
    static C: OnceLock<Mutex<std::collections::HashMap<u16, Vec<(u8, u16)>>>> = OnceLock::new();
    let cache = C.get_or_init(Default::default);
    if let Some(d) = cache.lock().ok()?.get(&content) {
        return Some(d.clone());
    }
    if let Some(d) = fixture_default_dyes(content) {
        cache.lock().ok()?.insert(content, d.clone());
        return Some(d);
    }
    let tag = *world_tag_cache().lock().ok()?.get(&content)?;
    let dir = std::env::temp_dir().join(crate::vendor::unique_name("d1-def"));
    std::fs::create_dir_all(&dir).ok()?;
    let out = dir.join("def.bin");
    let mut cmd = crate::oracle_proc::Command::new(oracle);
    cmd.args(["oodle", "entry", "--tag", &format!("{tag:#x}"), "-o"]).arg(&out);
    if let Some(w) = std::env::var_os("D1_ORACLE_WORKDIR") {
        cmd.current_dir(w);
    }
    let _ = cmd.output();
    let def = std::fs::read(&out).ok();
    let _ = std::fs::remove_dir_all(&dir);
    let dyes = definition_dyes(&def?);
    cache.lock().ok()?.insert(content, dyes.clone());
    Some(dyes)
}

/// Content -> its equipped-array entry (the art table's `equip_slot`), from the lookups made.
fn art_slot_cache() -> &'static Mutex<std::collections::HashMap<u16, u8>> {
    static C: OnceLock<Mutex<std::collections::HashMap<u16, u8>>> = OnceLock::new();
    C.get_or_init(Default::default)
}

/// Look up the art of every item the Guardian carries, in the background at start, so a swap to
/// any of them waits for no codec run (an item given later is looked up at its first equip).
pub fn warm_art_cache() {
    let Some(m) = global() else { return };
    let elements: Vec<Vec<u8>> = match m.lock() {
        Ok(s) => s.chr().items.iter().map(|i| i.element.clone()).collect(),
        Err(_) => return,
    };
    if elements.is_empty() || art_table_loaded() {
        return;
    }
    let class = std::env::var("D1_CHARACTER_CLASS").ok().and_then(|v| v.trim().parse().ok()).unwrap_or(0u8);
    let peer = m.lock().ok().and_then(|s| s.chr().roster.iter().find(|c| c.name.starts_with("f0t1-")).map(|c| c.payload.clone()));
    std::thread::spawn(move || {
        let oracle = crate::vendor::oracle_path();
        let found = match art_lookup(&oracle, &elements, class) {
            Ok(found) => {
                tracing::info!("      equip art: {} items looked up ahead of any swap", found.len());
                // And their default dyes, each read once from its definition.
                let dyed = found.keys().filter(|c| default_dyes(&oracle, **c).is_some()).count();
                tracing::info!("      equip dyes: {dyed} items' default dyes read ahead of any swap");
                found
            }
            Err(e) => {
                tracing::warn!("      ⛔ equip art: the lookup ahead of swaps failed ({e:#}); each swap looks its item up");
                return;
            }
        };
        // The carried weapons' stat tables too: each read through a copy of the peer view that names
        // the weapon in its own slot.
        let Some(peer_obj) = peer.and_then(|p| decoded(&oracle, PEER_TAG, &p).ok()) else { return };
        let slots = art_slot_cache().lock().map(|s| s.clone()).unwrap_or_default();
        let mut n = 0;
        for (content, (arrangement, object)) in found {
            let Some(slot) = slots.get(&content).and_then(|e| (*e as usize).checked_sub(6)).filter(|s| *s < 3) else { continue };
            let at = PEER_EQUIPMENT_AT + 64 * (6 + slot);
            let mut copy = peer_obj.clone();
            if copy.len() < at + 64 {
                continue;
            }
            write_equipment_entry(&mut copy[at..at + 64], 1, content, object, arrangement);
            if weapon_stats(&oracle, &copy, slot, content).is_ok() {
                n += 1;
            }
        }
        tracing::info!("      equip stats: {n} carried weapons' stat tables read ahead of any swap");
    });
}

/// Keep an object the store just encoded as the decode cache's answer for its payload, so the next
/// edit of it (the next equip) does not decode it again.
fn remember_decoded(tag: &str, payload: &[u8], object: &[u8]) {
    use std::hash::{Hash, Hasher};
    let mut h = std::collections::hash_map::DefaultHasher::new();
    payload.hash(&mut h);
    if let Ok(mut c) = decoded_cache().lock() {
        c.insert((tag.to_string(), h.finish()), object.to_vec());
    }
}

/// The peer view's three weapon stat tables (primary, special, heavy; `d1_oracle::weapon_stats::
/// PEER_TABLES`): 16 entries of {i8 key, 3 pad, u32 value}, key `0xFF` = absent. The game takes a
/// held weapon's behaviour and HUD from them, not from the model entry: the Vex swapped in with the
/// Khvostov-era table showed a pistol HUD. The character object carries the same block 0x38 further
/// on (its equipment list too: `CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT`).
const PEER_WEAPON_TABLES: [usize; 3] = [0x8B8, 0x938, 0x9B8];
const WEAPON_TABLE_BYTES: usize = 16 * 8;

/// Write one weapon stat table as `d1_oracle::weapon_stats::patch_peer` does.
pub fn write_weapon_table(table: &mut [u8], stats: &[(u8, u32)]) {
    table.fill(0);
    for i in 0..WEAPON_TABLE_BYTES / 8 {
        table[i * 8] = 0xFF;
    }
    for (i, (key, value)) in stats.iter().take(WEAPON_TABLE_BYTES / 8).enumerate() {
        table[i * 8] = *key;
        table[i * 8 + 4..i * 8 + 8].copy_from_slice(&value.to_le_bytes());
    }
}

/// A weapon's table as the client makes its own: the definition's stats and what its active nodes add, by key, none at zero or
/// below. Its Attack stays `attack`, which follows the item's level.
fn with_node_stats(base: &[(u8, u32)], nodes: &std::collections::BTreeMap<u8, i32>, attack: Option<u32>) -> Vec<(u8, u32)> {
    let mut all = nodes.clone();
    for (key, value) in base {
        *all.entry(*key).or_insert(0) += *value as i32;
    }
    if let Some(a) = attack {
        all.insert(ATTACK_KEY, a as i32);
    }
    all.into_iter().filter(|(k, v)| *v > 0 || *k == ATTACK_KEY).map(|(k, v)| (k, v as u32)).collect()
}

/// The Attack stat's key, in the weapon tables and `stat-curves.json`.
const ATTACK_KEY: u8 = 11;

/// `D1_WEAPON_ATTACK=1`: a weapon's stat table carries the item's own Attack. Its definition's list says
/// 0, and the game builds the held weapon from the table, so every gun did the same low damage.
fn weapon_attack_enabled() -> bool {
    std::env::var("D1_WEAPON_ATTACK").is_ok_and(|v| v == "1")
}

/// A decoded weapon element's Attack: its level and curve offset on the game's own Attack curve.
fn element_attack(e: &[u8]) -> Option<u32> {
    use crate::investment::snapshot::element as el;
    let curve = crate::content::stat_curves().iter().find(|c| c.index == ATTACK_KEY)?;
    (e.len() >= el::CURVE_OFFSET + 2).then(|| curve.primary(el::i32_at(e, el::LEVEL), el::i16_at(e, el::CURVE_OFFSET)))?
}

/// Set the Attack entry of one weapon table; a table without one is left as it is.
fn set_table_attack(table: &mut [u8], attack: u32) {
    if let Some(row) = table.chunks_exact_mut(8).find(|r| r[0] == ATTACK_KEY) {
        row[4..8].copy_from_slice(&attack.to_le_bytes());
    }
}

/// The stored item `soid`'s Attack from its decoded element, when held.
fn item_attack_by_soid(s: &Store, soid: u64) -> Option<u32> {
    if soid == 0 {
        return None;
    }
    let wire = &s.chr().items.iter().find(|i| i.soid == soid)?.element;
    element_attack(&d1_rsat::decode(ITEM_ELEMENT_TAG, wire).ok()?.object)
}

/// The character's decoded profile (`0x80801743`): the cached `profile_object`, or `profile`
/// decoded in-process while an async `decode_later` after `set_profile` has not landed yet.
fn store_profile_object(s: &Store) -> Option<std::borrow::Cow<'_, [u8]>> {
    if let Some(obj) = s.chr().profile_object.as_deref() {
        return Some(std::borrow::Cow::Borrowed(obj));
    }
    let wire = s.chr().profile.as_deref()?;
    d1_rsat::decode(0x8080_1743, wire).ok().map(|d| std::borrow::Cow::Owned(d.object))
}

/// Each stored item's Attack by SOID, for [`card_with_level`]. Empty with `D1_WEAPON_ATTACK` off.
fn store_attacks(s: &Store) -> std::collections::HashMap<u64, u32> {
    if !weapon_attack_enabled() {
        return Default::default();
    }
    let Some(profile) = store_profile_object(s) else { return Default::default() };
    (6..9)
        .filter_map(|i| {
            let at = crate::progression::layout::EQUIPPED + 8 * i;
            let soid = u64::from_le_bytes(profile.get(at..at + 8)?.try_into().ok()?);
            Some((soid, item_attack_by_soid(s, soid)?))
        })
        .collect()
}

fn weapon_stats_cache() -> &'static Mutex<std::collections::HashMap<u16, Vec<(u8, u32)>>> {
    static C: OnceLock<Mutex<std::collections::HashMap<u16, Vec<(u8, u32)>>>> = OnceLock::new();
    C.get_or_init(Default::default)
}

/// A weapon's base stats from its own definition (`d1-oracle character weapon-stats`, which reads
/// them from the item the peer view names in `slot`; its printed `stats` are used, its file not).
/// `peer_obj` must name `content` in that slot. Cached per content.
fn weapon_stats(oracle: &str, peer_obj: &[u8], slot: usize, content: u16) -> anyhow::Result<Vec<(u8, u32)>> {
    if let Some(s) = weapon_stats_cache().lock().ok().and_then(|c| c.get(&content).cloned()) {
        return Ok(s);
    }
    if let Some(s) = fixture_weapon_stats(content).filter(|s| !s.is_empty()) {
        weapon_stats_cache().lock().map_err(|_| anyhow::anyhow!("poisoned"))?.insert(content, s.clone());
        return Ok(s);
    }
    let (encoded, _) = crate::vendor::encode(oracle, PEER_TAG, peer_obj, &crate::vendor::unique_name("wstats"))?;
    let dir = std::env::temp_dir().join(crate::vendor::unique_name("d1-wstats"));
    std::fs::create_dir_all(&dir)?;
    let (input, out) = (dir.join("in.bin"), dir.join("out.bin"));
    std::fs::write(&input, &encoded)?;
    let mut cmd = crate::oracle_proc::Command::new(oracle);
    cmd.args(["character", "weapon-stats", "--input"]).arg(&input).arg("--out").arg(&out)
        .args(["--slot", ["primary", "special", "heavy"][slot]]);
    if let Some(w) = std::env::var_os("D1_ORACLE_WORKDIR") {
        cmd.current_dir(w);
    }
    let o = cmd.output();
    let _ = std::fs::remove_dir_all(&dir);
    let o = o?;
    let text = String::from_utf8_lossy(&o.stdout);
    let json: Value = text.lines().rev().find_map(|l| serde_json::from_str(l.trim()).ok())
        .ok_or_else(|| anyhow::anyhow!("weapon-stats printed no result: {}", String::from_utf8_lossy(&o.stderr).lines().last().unwrap_or("")))?;
    anyhow::ensure!(json["content_index"].as_u64() == Some(u64::from(content)), "weapon-stats read another item: {}", json["content_index"]);
    let stats: Vec<(u8, u32)> = json["stats"].as_array().ok_or_else(|| anyhow::anyhow!("weapon-stats printed no stats"))?
        .iter().filter_map(|p| Some((u8::try_from(p.get(0)?.as_u64()?).ok()?, u32::try_from(p.get(1)?.as_u64()?).ok()?)))
        .collect();
    anyhow::ensure!(!stats.is_empty(), "weapon-stats gave no stats for content {content}");
    weapon_stats_cache().lock().map_err(|_| anyhow::anyhow!("poisoned"))?.insert(content, stats.clone());
    Ok(stats)
}

/// The store character's character object (3/1): the stored one, else the one its own f0t1 roster
/// card describes ([`select_card_from_cards`], at the store's level), and whether it was stored. A
/// created Guardian has none stored, so every equip, grant and talent change stopped at "no stored
/// character object". A derived one is edited and pushed but not stored: the f0t1 card the change
/// stores is what the next serve derives it from again (`D1_CHARACTER_SELECT`), so it keeps following
/// the roster card's level and gear.
fn character_or_derived(s: &Store, oracle: &str) -> anyhow::Result<(Vec<u8>, bool)> {
    if let Some(c) = s.chr().character.clone() {
        return Ok((c, true));
    }
    let soid = s.character_soid();
    anyhow::ensure!(soid != 0, "no stored character object, and no store character to derive one for");
    let cards: Vec<(String, Vec<u8>)> = s.chr().roster.iter().map(|c| (c.name.clone(), c.payload.clone())).collect();
    select_card_from_cards(oracle, soid, &cards, store_level(s), store_gear_light(s))
        .map(|c| (c, false))
        .ok_or_else(|| anyhow::anyhow!("no stored character object, and none derived from the f0t1 card"))
}

/// The character object's level (u32 at +0x68, effective rating f32 at +0x70).
fn write_card_level(char_obj: &mut [u8], level: Option<u32>, light: Option<u32>) {
    if let (Some(l), Some(w)) = (level, char_obj.get_mut(0x68..0x74)) {
        w[..4].copy_from_slice(&l.to_le_bytes());
        w[8..12].copy_from_slice(&effective_rating(l, light).to_le_bytes());
    }
}

/// Current player's key for per-player loadout pushes, generations and rebuild bookkeeping: 0 for
/// the responder's own player (including work with no player context, as a bare thread has), the
/// account only for another player. The same rule as [`current_store`], so a push queued on a
/// thread with no context for the primary is found by the connection task that takes it.
fn player_push_key() -> u64 {
    match crate::players::current() {
        Some(id) if crate::players::current_is_other() => id.account,
        _ => 0,
    }
}

/// Per-player peer card and character object an equip or perk rebuild changed, waiting for that
/// player's next echo to push them as family-0 and family-3 deltas: (peer card, key, character).
fn loadout_pushes() -> &'static Mutex<std::collections::HashMap<u64, (Vec<u8>, u64, Vec<u8>)>> {
    static P: OnceLock<Mutex<std::collections::HashMap<u64, (Vec<u8>, u64, Vec<u8>)>>> = OnceLock::new();
    P.get_or_init(|| Mutex::new(std::collections::HashMap::new()))
}

/// Per-player monotonic loadout generation counter, bumped on every equip (403) and talent change
/// (801/802) so a delayed background perk rebuild never overwrites a newer equip or character switch.
fn loadout_generations() -> &'static Mutex<std::collections::HashMap<u64, u64>> {
    static G: OnceLock<Mutex<std::collections::HashMap<u64, u64>>> = OnceLock::new();
    G.get_or_init(|| Mutex::new(std::collections::HashMap::new()))
}

/// Advance the current player's loadout generation counter and return the new value.
pub fn bump_loadout_generation() -> u64 {
    let pk = player_push_key();
    let Ok(mut g) = loadout_generations().lock() else { return 0 };
    let next = g.get(&pk).copied().unwrap_or(0).wrapping_add(1);
    g.insert(pk, next);
    next
}

fn current_loadout_generation() -> u64 {
    let pk = player_push_key();
    loadout_generations().lock().ok().and_then(|g| g.get(&pk).copied()).unwrap_or(0)
}

/// Per player, the peer card and the character object last given to the client.
fn loadouts_sent() -> &'static Mutex<std::collections::HashMap<u64, (Vec<u8>, Vec<u8>)>> {
    static S: OnceLock<Mutex<std::collections::HashMap<u64, (Vec<u8>, Vec<u8>)>>> = OnceLock::new();
    S.get_or_init(|| Mutex::new(std::collections::HashMap::new()))
}

/// Whether the client has exactly this loadout already. The game asks for a rebuild at every border into a public area; the
/// same loadout again, while it changes over, can cost its player the special and heavy ammunition (#1677).
fn loadout_sent_already(peer: &[u8], character: &[u8]) -> bool {
    let pk = player_push_key();
    loadouts_sent().lock().is_ok_and(|s| s.get(&pk).is_some_and(|(p, c)| p == peer && c == character))
}

/// The current player's game begins with a new baseline: the next rebuild goes out whatever it is.
pub fn forget_loadout_sent() {
    let pk = player_push_key();
    if let Ok(mut s) = loadouts_sent().lock() {
        s.remove(&pk);
    }
}

fn queue_loadout_push(peer: Vec<u8>, key: u64, character: Vec<u8>) -> anyhow::Result<()> {
    let pk = player_push_key();
    if let Ok(mut sent) = loadouts_sent().lock() {
        sent.insert(pk, (peer.clone(), character.clone()));
    }
    loadout_pushes()
        .lock()
        .map_err(|_| anyhow::anyhow!("poisoned"))?
        .insert(pk, (peer, key, character));
    crate::players::card_changed(0);
    Ok(())
}

/// The peer view alone, for the next echo. A swap that still waits keeps its character object: the card
/// here was made from the stored one, which has the swap. An empty character is not sent.
fn queue_peer_push(peer: Vec<u8>, key: u64) -> anyhow::Result<()> {
    let pk = player_push_key();
    if let Some(sent) = loadouts_sent().lock().ok().as_mut().and_then(|s| s.get_mut(&pk)) {
        sent.0.clone_from(&peer);
    }
    let mut waiting = loadout_pushes().lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let character = waiting.remove(&pk).map(|(_, _, c)| c).unwrap_or_default();
    waiting.insert(pk, (peer, key, character));
    Ok(())
}

/// The account object that tells the game what was acquired, and which flags its vendors read, since it was last told; taken once.
pub fn take_acquired() -> Option<Vec<u8>> {
    let (account, flags, listed) = {
        let mut s = current_store()?.lock().ok()?;
        let listed = s.listed_due();
        if let Some(l) = &listed {
            s.listed = Some(l.clone());
        }
        (s.record.account_soid, std::mem::take(&mut s.acquired_due).then(|| s.record.account.acquired.clone()), listed)
    };
    if flags.is_none() && listed.is_none() {
        return None;
    }
    if let Some(l) = &listed {
        if let Err(e) = change_peer_card("an effect that waits", |_, obj| write_flag_perks(obj, l)) {
            tracing::warn!("the effects that wait are not on the card: {e:#}");
        }
    }
    let fields = || -> anyhow::Result<Vec<(usize, Vec<u8>)>> {
        let acquired = flags.map(|f| crate::acquired::image(&f).map(|i| (crate::acquired::FIELD, i)));
        let listed = listed.map(|l| crate::vendors::listed::image(&l).map(|i| (crate::vendors::listed::FIELD, i)));
        acquired.into_iter().chain(listed).collect()
    };
    fields().and_then(|f| crate::acquired::delta(account, &f)).map_err(|e| tracing::warn!("      ⛔ the account's flags: not pushed: {e:#}")).ok()
}

/// `account` to serve at sign-on with the clan service, the vendors' flags (`D1_SOCIAL`) and everything acquired
/// (`D1_COLLECTIONS`); nothing of it is due any more.
pub fn with_acquired(account: Vec<u8>) -> Vec<u8> {
    let mut account = crate::clans::with_service(account);
    let (flags, listed) = current_store().and_then(|m| m.lock().ok().map(|mut s| {
        s.acquired_due = false;
        s.listed = crate::social_hooks::enabled().then(|| s.listed_now());
        (s.record.account.acquired.clone(), s.listed.clone())
    })).unwrap_or_default();
    if let Some(l) = listed {
        account = crate::acquired::serve(account, crate::vendors::listed::FIELD, crate::vendors::listed::image(&l));
    }
    if crate::acquired::enabled() {
        account = crate::acquired::serve(account, crate::vendors::listed::LICENCES, crate::vendors::listed::licences());
        if !flags.is_empty() {
            account = crate::acquired::serve(account, crate::acquired::FIELD, crate::acquired::image(&flags));
        }
    }
    account
}

/// Whether anything waits to be pushed: the profile or account push file, or an equip's loadout.
pub fn push_waiting() -> bool {
    let pk = player_push_key();
    profile_push_file().is_some_and(|p| p.exists())
        || account_push_file().is_some_and(|p| p.exists())
        || loadout_pushes().lock().is_ok_and(|p| p.contains_key(&pk))
        || view(|s| s.acquired_due || s.listed_due().is_some()).unwrap_or(false)
        || crate::investment::starter_quest::waiting()
        || crate::players::card_due()
}

/// The loadout an equip changed for the current player, taken once for the connection to push.
pub fn take_loadout_push() -> Option<(Vec<u8>, u64, Vec<u8>)> {
    let pk = player_push_key();
    let (peer, key, character) = loadout_pushes().lock().ok()?.remove(&pk)?;
    let (key, peer) = card_as_served(&format!("f0t1-{key:016x}.bin"), key, peer);
    Some((peer, key, character))
}

/// Explicit opt-in for live perk and derived armor stat rebuilds (`D1_LIVE_PERK_REBUILD=1`).
/// Default off so `D1_TALENT_NODE_TOOL` in `session-base.env` does not activate it implicitly.
pub fn live_perk_rebuild_enabled() -> bool {
    std::env::var("D1_LIVE_PERK_REBUILD").is_ok_and(|v| v == "1")
}

/// The stored peer card (`f0t1-`), decoded; None when there is none or it does not decode.
fn stored_peer_object() -> Option<Vec<u8>> {
    let payload = view(|s| s.chr().roster.iter().find(|c| c.name.starts_with("f0t1-")).map(|c| c.payload.clone()))??;
    decoded(&crate::vendor::oracle_path(), PEER_TAG, &payload).ok()
}

/// The `(instance, content)` the stored peer card names at equipped entry `index`; None when there is
/// no card, it does not decode, or the index is out of range. Read-only: the sign-on loadout repair
/// compares it with the profile's equipped entry.
pub fn peer_equipped_entry(index: usize) -> Option<(u64, u16)> {
    let obj = stored_peer_object()?;
    let at = PEER_EQUIPMENT_AT + PEER_EQUIPMENT_STRIDE * index;
    let e = obj.get(at..at + PEER_ELEMENT_CONTENT + 2)?;
    let soid = u64::from_le_bytes(e[PEER_ELEMENT_SOID..PEER_ELEMENT_SOID + 8].try_into().ok()?);
    Some((soid, u16::from_le_bytes([e[PEER_ELEMENT_CONTENT], e[PEER_ELEMENT_CONTENT + 1]])))
}

/// The Guardian's own look (as [`apply_created_look`] writes it) when the stored peer card has another:
/// the stand-in's (#1391), which a created Titan shares the class of. On a record not marked created
/// the look may be the seed's, so there the card's class must differ and the equipped subclass agree.
/// None when the class is not known or the card already has the look.
pub fn peer_card_look_fix(profile: &[u8]) -> Option<[u8; d1_bap::character_lifecycle::LOOK_BYTES]> {
    use d1_bap::character_lifecycle::{LOOK_AT, LOOK_BYTES};
    let class = profile_class(profile)?;
    let look = profile.get(LOOK_AT..LOOK_AT + LOOK_BYTES)?;
    let card = stored_peer_object()?;
    let other = if view(|s| s.chr().created)? {
        card.get(LOOK_AT..LOOK_AT + LOOK_BYTES)? != look
    } else {
        equipped_subclass_class(profile) == Some(class) && profile_class(&card) != Some(class)
    };
    other.then(|| look.try_into().ok()).flatten()
}

/// Equipment entry holding the equipped shader.
const SHADER_ENTRY: usize = 13;

/// An armour piece's dyes under a shader: the shader's channels replace the piece's own, the piece's
/// other channels stay, and channels only the shader lists are added (six slots at most).
fn shader_over(own: &[(u8, u16)], shader: &[(u8, u16)]) -> Vec<(u8, u16)> {
    let mut out: Vec<(u8, u16)> =
        own.iter().map(|&(ch, d)| (ch, shader.iter().find(|s| s.0 == ch).map_or(d, |s| s.1))).collect();
    out.extend(shader.iter().filter(|s| !own.iter().any(|o| o.0 == s.0)));
    out.truncate(DYE_SLOTS);
    out
}

/// Write each worn armour entry (1-5) of the two equipment lists (peer card, character object) with
/// its own dyes under the shader in entry 13 (no shader, or one without dyes: its own). A locked dye
/// keeps its colour. `made`: the player's own items; a shader among them has other dyes in some places.
fn dye_armour_with_shader(oracle: &str, peer_list: &mut [u8], char_list: &mut [u8], made: &BTreeMap<u64, crate::custom_items::Custom>) {
    let content_of = |list: &[u8], i: usize| {
        let c = u16::from_le_bytes([list[64 * i + 8], list[64 * i + 9]]);
        (c != 0xFFFF).then_some(c)
    };
    let mut shader = content_of(peer_list, SHADER_ENTRY).and_then(|c| default_dyes(oracle, c)).unwrap_or_default();
    let worn = u64::from_le_bytes(peer_list[64 * SHADER_ENTRY..64 * SHADER_ENTRY + 8].try_into().unwrap());
    if let Some(own) = made.get(&worn) {
        shader = shader_over(&shader, &own.dyes);
    }
    for list in [peer_list, char_list] {
        for i in 1..=5 {
            let Some(content) = content_of(list, i) else { continue };
            if let Some(own) = default_dyes(oracle, content) {
                let mut shader = shader.clone();
                shader.retain(|d| !dye_locked(content, d.0));
                write_entry_dyes(&mut list[64 * i..64 * i + 64], &shader_over(&own, &shader));
            }
        }
    }
}

/// An equip in the game: the in-world loadout follows. The character screen reads the profile (the
/// vendor state pushes it), but the Guardian in the world is rebuilt from the peer card's and the
/// character object's equipment lists, which only a loot grant changed: so the game showed the new
/// weapon, then put the old one back in hand. This writes `instance` (`content`, equipped entry
/// `index`) into both stored objects with its art numbers and queues them for the next echo.
pub fn follow_equip(instance: u64, content: u16, index: usize) -> anyhow::Result<String> {
    follow_equips(&[(instance, content, index)], None)
}

/// [`follow_equip`] for several `(instance, content, index)` with one write of the stored objects.
/// `look` (from [`peer_card_look_fix`]) is written into both first, and its class picks the art. An
/// item that cannot be followed is logged and left; an error when nothing at all can be written.
pub fn follow_equips(items: &[(u64, u16, usize)], look: Option<[u8; d1_bap::character_lifecycle::LOOK_BYTES]>) -> anyhow::Result<String> {
    let mut items = items.to_vec();
    let _turn = follow_turn().lock().unwrap_or_else(|e| e.into_inner());
    // A write is dropped when the loadout changed while it was built; it is built again from what is worn
    // then, until no change interrupts it.
    loop {
        {
            let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off (D1_STORE)"))?;
            let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            if let Some(profile) = store_profile_object(&s) {
                let asked = items.len();
                items.retain(|g| equipped_at(&profile, g.2) == g.0);
                if asked > 0 && items.is_empty() && look.is_none() {
                    return Ok("nothing to follow: none of these is equipped any more".into());
                }
            }
        }
        if let Some(done) = try_follow_equips(&items, look)? {
            return Ok(done);
        }
    }
}

/// One follow at a time for each player, so two cannot keep overtaking each other.
fn follow_turn() -> &'static Mutex<()> {
    static T: OnceLock<Mutex<std::collections::HashMap<u64, &'static Mutex<()>>>> = OnceLock::new();
    let mut turns = T.get_or_init(Default::default).lock().unwrap_or_else(|e| e.into_inner());
    turns.entry(player_push_key()).or_insert_with(|| Box::leak(Box::default()))
}

/// One attempt of [`follow_equips`]; None when the loadout changed under it and nothing was written.
fn try_follow_equips(items: &[(u64, u16, usize)], look: Option<[u8; d1_bap::character_lifecycle::LOOK_BYTES]>) -> anyhow::Result<Option<String>> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off (D1_STORE)"))?;
    let oracle = crate::vendor::oracle_path();
    let env_class = std::env::var("D1_CHARACTER_CLASS").ok().and_then(|v| v.trim().parse().ok()).unwrap_or(0u8);
    let no_card = || anyhow::anyhow!("no stored peer card (f0t1)");
    let (elements, card) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let elements: Vec<Option<Vec<u8>>> = items.iter()
            .map(|g| s.chr().items.iter().find(|i| i.soid == g.0).map(|i| i.element.clone()))
            .collect();
        (elements, s.chr().roster.iter().find(|c| c.name.starts_with("f0t1-")).map(|c| c.payload.clone()).ok_or_else(no_card)?)
    };
    // The class is the card's own (a created Hunter's armour is Hunter art), not the launch setting's.
    let class = match look {
        Some(l) => l[2],
        None => profile_class(&decoded(&oracle, PEER_TAG, &card)?).unwrap_or(env_class),
    };
    // The slow lookups come before the snapshot below, so the read-to-write window stays short.
    let mut ready = Vec::new();
    let mut failed = None;
    for (&(instance, content, index), element) in items.iter().zip(elements) {
        let art = (|| {
            anyhow::ensure!(index < 20, "equipped entry {index} is out of range");
            let element = element.ok_or_else(|| anyhow::anyhow!("item {instance:#x} has no stored element"))?;
            let art = art_numbers(&oracle, &element, content, class)?;
            Ok((element, art))
        })();
        match art {
            // The item's own default dyes; without them the previous item's (or none) stayed.
            Ok((element, art)) => ready.push((instance, content, index, element, art, default_dyes(&oracle, content))),
            Err(e) => {
                if items.len() > 1 {
                    tracing::warn!("      ⛔ equip: entry {index} (content {content}) not followed ({e:#})");
                }
                failed = Some(e);
            }
        }
    }
    if ready.is_empty() && look.is_none() {
        return Err(failed.unwrap_or_else(|| anyhow::anyhow!("nothing to follow")));
    }
    let (peer_at, peer, key, (character, stored), generation) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let peer_at = s.chr().roster.iter().position(|c| c.name.starts_with("f0t1-")).ok_or_else(no_card)?;
        let card = &s.chr().roster[peer_at];
        let key = card.name.trim_end_matches(".bin").rsplit('-').next()
            .and_then(|k| u64::from_str_radix(k, 16).ok())
            .ok_or_else(|| anyhow::anyhow!("peer card name {:?} has no key", card.name))?;
        let character = character_or_derived(&s, &oracle)?;
        (peer_at, card.payload.clone(), key, character, current_loadout_generation())
    };
    let mut peer_obj = decoded(&oracle, PEER_TAG, &peer)?;
    let (level, light, part) = m.lock().ok().map(|s| (store_level(&s), store_gear_light(&s), store_level_part(&s))).unwrap_or((None, None, None));
    write_peer_level(&mut peer_obj, level, light);
    write_level_part(&mut peer_obj, PEER_LEVEL_PART_AT, part);
    let mut char_obj = decoded(&oracle, CARD_TAG, &character)?;
    write_card_level(&mut char_obj, level, light);
    write_level_part(&mut char_obj, CARD_LEVEL_PART_AT, part);
    if let Some(l) = &look {
        anyhow::ensure!(write_look(&mut peer_obj, l) && write_look(&mut char_obj, l), "the stored objects are short");
    }
    let mode = std::env::var("D1_ORNAMENT_MODE").unwrap_or_else(|_| "replace".into());
    let mut notes: Vec<String> = look.iter().map(|_| format!("the card is class {class}'s now, with the Guardian's look")).collect();
    for (instance, content, index, element, (arrangement, weapon_object), dyes) in &ready {
        let (instance, content, index, arrangement, weapon_object) = (*instance, *content, *index, *arrangement, *weapon_object);
        let p = PEER_EQUIPMENT_AT + 64 * index;
        let c = CHARACTER_EQUIPMENT_AT + 64 * index;
        anyhow::ensure!(peer_obj.len() >= p + 64 && char_obj.len() >= c + 64, "the stored objects are short");
        write_equipment_entry(&mut peer_obj[p..p + 64], instance, content, weapon_object, arrangement);
        write_equipment_entry(&mut char_obj[c..c + 64], instance, content, weapon_object, arrangement);
        keep_vehicle_without_object(&mut peer_obj[p..p + 64], index, weapon_object);
        keep_vehicle_without_object(&mut char_obj[c..c + 64], index, weapon_object);
        // Ornament work (D1_ORNAMENTS, default off): nothing below touches the entry with the knob off.
        equip_ornament(ornaments_enabled(), &mut peer_obj[p..p + 64], index, instance, element, class, &mode);
        equip_ornament(ornaments_enabled(), &mut char_obj[c..c + 64], index, instance, element, class, &mode);
        if let Some(d) = dyes {
            write_entry_dyes(&mut peer_obj[p..p + 64], d);
            write_entry_dyes(&mut char_obj[c..c + 64], d);
        }
        notes.push(format!("entry {index}: content {content}, arrangement {arrangement}, weapon object {weapon_object}"));
    }
    // The equipped shader (entry 13) colours the worn armour (entries 1-5): a new shader recolours
    // all five, new armour takes the shader's dyes.
    if ready.iter().any(|r| r.2 == SHADER_ENTRY || (1..=5).contains(&r.2)) {
        dye_armour_with_shader(&oracle, &mut peer_obj[PEER_EQUIPMENT_AT..], &mut char_obj[CHARACTER_EQUIPMENT_AT..], &crate::custom_items::current());
    }
    let subclass = ready.iter().find(|r| r.2 == 0).map(|r| &r.3);
    let mut table_note = String::new();
    let mut rebuild_later = false;
    let mut fresh_perks = false;
    // The definition's stats first: the rebuild below adds what the weapon's nodes change.
    for &(_, content, index, ref element, ..) in &ready {
        let Some(slot) = index.checked_sub(6).filter(|s| *s < 3) else { continue };
        match weapon_stats(&oracle, &peer_obj, slot, content) {
            Ok(mut stats) => {
                if weapon_attack_enabled() {
                    let attack = decoded(&oracle, "0x80801732", element).ok().and_then(|e| element_attack(&e));
                    if let (Some(a), Some(row)) = (attack, stats.iter_mut().find(|(k, _)| *k == ATTACK_KEY)) {
                        row.1 = a;
                    }
                }
                let t = PEER_WEAPON_TABLES[slot];
                let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
                if peer_obj.len() >= t + WEAPON_TABLE_BYTES && char_obj.len() >= t + shift + WEAPON_TABLE_BYTES {
                    write_weapon_table(&mut peer_obj[t..t + WEAPON_TABLE_BYTES], &stats);
                    write_weapon_table(&mut char_obj[t + shift..t + shift + WEAPON_TABLE_BYTES], &stats);
                    table_note.push_str(&format!(", its stat table ({} stats)", stats.len()));
                }
            }
            Err(e) => tracing::warn!("      ⛔ equip: weapon stat table not filled ({e:#}); the old one stays"),
        }
    }
    // Rebuild subclass ability rows (+0x40..+0x194), all 4 sandbox perk tables (+0x798..+0x838),
    // and derived armor stats (+0x838..+0x8B8) natively in Rust when opted in via `D1_LIVE_PERK_REBUILD=1`.
    if live_perk_rebuild_enabled() && ready.iter().any(|r| matches!(r.2, 0..=8 | 11 | 16) || (r.2 == VEHICLE_ENTRY && crate::custom_items::in_use())) {
        let armor_opts = std::env::var("D1_ARMOR_ABILITY_OPTIONS").as_deref() == Ok("1");
        let rebuilt = m
            .lock()
            .map_err(|_| anyhow::anyhow!("poisoned"))
            .and_then(|s| collect_native_perk_specs(&s))
            .and_then(|sp| {
                crate::perks::derive_native(&sp, &crate::perks::CachedContent, armor_opts)
                    .map(|d| (sp, d))
            });
        let applied = rebuilt.and_then(|(sp, derived)| apply_derived_perks(&derived, &sp, &mut peer_obj, Some(&mut char_obj)));
        match applied {
            Ok(n) => {
                fresh_perks = true;
                table_note.push_str(&format!(", {n} active perks"));
            }
            Err(e) => {
                tracing::warn!("      ⛔ equip: native perk rebuild skipped ({e:#})");
                rebuild_later = true;
                if let Some(element) = subclass {
                    match subclass_abilities_for(element, &peer_obj) {
                        Ok(rebuilt) => {
                            let rows = 0x40..0x194;
                            let perks = 0x798..0x7D8;
                            peer_obj[rows.clone()].copy_from_slice(&rebuilt[rows]);
                            peer_obj[perks.clone()].copy_from_slice(&rebuilt[perks]);
                            table_note = ", its abilities".into();
                        }
                        Err(e2) => tracing::warn!("      ⛔ equip: subclass abilities not rebuilt ({e2:#})"),
                    }
                }
            }
        }
    } else if let Some(element) = subclass {
        match subclass_abilities_for(element, &peer_obj) {
            Ok(rebuilt) => {
                let rows = 0x40..0x194;
                let perks = 0x798..0x7D8;
                peer_obj[rows.clone()].copy_from_slice(&rebuilt[rows]);
                peer_obj[perks.clone()].copy_from_slice(&rebuilt[perks]);
                table_note = ", its abilities".into();
            }
            Err(e) => tracing::warn!("      ⛔ equip: subclass abilities not rebuilt ({e:#})"),
        }
    }
    notes.extend(customize(&mut peer_obj, &mut char_obj, fresh_perks));
    let (peer, character) = std::thread::scope(|t| {
        let p = t.spawn(|| crate::vendor::encode(&oracle, PEER_TAG, &peer_obj, &crate::vendor::unique_name("equip")));
        let c = t.spawn(|| crate::vendor::encode(&oracle, CARD_TAG, &char_obj, &crate::vendor::unique_name("equip")));
        (p.join(), c.join())
    });
    let peer = peer.map_err(|_| anyhow::anyhow!("peer encode panicked"))??.0;
    let character = character.map_err(|_| anyhow::anyhow!("character encode panicked"))??.0;
    remember_decoded(PEER_TAG, &peer, &peer_obj);
    remember_decoded(CARD_TAG, &character, &char_obj);
    {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        // Checked under the write's lock: a gear change since the objects were read is not overwritten.
        if current_loadout_generation() != generation
            || store_profile_object(&s).is_some_and(|p| ready.iter().any(|r| equipped_at(&p, r.2) != r.0))
        {
            return Ok(None);
        }
        s.chr_mut().roster[peer_at].payload = peer.clone();
        if stored {
            s.chr_mut().character = Some(character.clone());
        }
        // Under the same lock as the write: a rebuild that snapshotted before it can never commit
        // after it.
        bump_loadout_generation();
        s.save_or_later(&match ready.as_slice() {
            [one] => format!("equip {:#x}: the loadout follows", one.0),
            _ => format!("sign-on: the loadout follows ({} entries)", ready.len()),
        });
    }
    queue_loadout_push(peer, key, character)?;
    // A rebuild on the worker follows, so the new item's perks still arrive: asked for only now, so
    // it starts from the loadout just saved and its push goes out after this one.
    if rebuild_later {
        request_perk_rebuild(std::time::Duration::ZERO);
    }
    Ok(Some(format!("{}{table_note}; peer card and character queued", notes.join("; "))))
}

/// What the player's own items say (`D1_CUSTOM_ITEMS`), written into both loadout objects last, over everything their
/// definitions give. `fresh`: the perk tables were just rebuilt.
fn customize(peer_obj: &mut [u8], char_obj: &mut [u8], fresh: bool) -> Vec<String> {
    use crate::custom_items::{apply, current, Places};
    let items = current();
    let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
    let peer = Places { equipment: PEER_EQUIPMENT_AT, weapon_stats: PEER_WEAPON_TABLES, shift: 0 };
    let character = Places { equipment: CHARACTER_EQUIPMENT_AT, weapon_stats: PEER_WEAPON_TABLES.map(|t| t + shift), shift };
    apply(&items, char_obj, character, fresh);
    apply(&items, peer_obj, peer, fresh)
}

/// `refit INSTANCE`: a worn item's part of the loadout is written again and pushed, after its entry in `D1_CUSTOM_ITEMS`
/// changed or went away. An item that is not worn needs nothing: its next equip does the same.
fn refit(instance: u64) -> anyhow::Result<String> {
    let profile = view(|s| store_profile_object(s).map(|p| p.into_owned())).flatten().ok_or_else(|| anyhow::anyhow!("no stored profile"))?;
    match crate::vendor::equipped_entry(&profile, instance) {
        Some((content, index)) => follow_equip(instance, content, index),
        None => Ok(format!("item {instance:#x} is not worn: nothing to do")),
    }
}

/// Equipment entries that feed the character perks and the derived stats.
const PERK_ARMOR_ENTRIES: [usize; 7] = [16, 1, 2, 3, 4, 5, 11];

/// Snapshot equipped item grid/roll/level inputs directly from `s.chr()` for native Rust perk
/// and derived armor stat computation (no CLI strings, no `python3` subprocess).
/// The grid, its active nodes and the roll bytes of a decoded item element.
fn grid_input(el: &[u8]) -> Option<crate::perks::ItemGridInput> {
    let grid = u16::from_le_bytes(el.get(0x58..0x5A)?.try_into().ok()?);
    let roll: [u8; 8] = el.get(0x7E..0x86)?.try_into().ok()?;
    let active: Vec<(usize, u8)> = (0..36usize)
        .filter_map(|i| (el[0x5A + i] > 0).then_some((i, el[0x5A + i])))
        .collect();
    Some(crate::perks::ItemGridInput { grid, active, roll })
}

/// The decoded item element in entry `eq_idx` of the profile's equipped list.
fn worn_element(s: &Store, profile: &[u8], eq_idx: usize) -> crate::perks::SlotInput<Vec<u8>> {
    use crate::perks::SlotInput;
    let at = crate::progression::layout::EQUIPPED + 8 * eq_idx;
    let Some(raw) = profile.get(at..at + 8) else { return SlotInput::Failed };
    let soid = u64::from_le_bytes(raw.try_into().unwrap_or([0; 8]));
    if soid == 0 {
        return SlotInput::Empty;
    }
    let Some(item) = s.chr().items.iter().find(|i| i.soid == soid) else { return SlotInput::Failed };
    let wire = &item.element;
    let el = if wire.len() == 184 {
        wire.clone()
    } else {
        match d1_rsat::decode(ITEM_ELEMENT_TAG, wire) {
            Ok(d) => d.object,
            Err(_) => return SlotInput::Failed,
        }
    };
    if el.len() < 0x86 {
        return SlotInput::Failed;
    }
    SlotInput::Ready(el)
}

fn collect_native_perk_specs(s: &Store) -> anyhow::Result<crate::perks::NativePerkSpecs> {
    use crate::perks::{ItemGridInput, NativePerkSpecs, SlotInput, StatItemInput};
    let profile = s
        .chr()
        .profile_object
        .as_ref()
        .ok_or_else(|| anyhow::anyhow!("no decoded profile_object"))?;
    let decode_equipped = |eq_idx: usize| worn_element(s, profile, eq_idx);

    let simple = |eq_idx: usize| -> SlotInput<ItemGridInput> {
        match decode_equipped(eq_idx) {
            SlotInput::Empty => SlotInput::Empty,
            SlotInput::Failed => SlotInput::Failed,
            SlotInput::Ready(el) => grid_input(&el).map_or(SlotInput::Failed, SlotInput::Ready),
        }
    };

    let armor = PERK_ARMOR_ENTRIES
        .iter()
        .map(|&eq_idx| {
            let slot = match decode_equipped(eq_idx) {
                SlotInput::Empty => SlotInput::Empty,
                SlotInput::Failed => SlotInput::Failed,
                SlotInput::Ready(el) => match (
                    grid_input(&el),
                    el.get(0x18..0x1C).and_then(|b| b.try_into().ok()).map(i32::from_le_bytes),
                    el.get(0x20..0x22).and_then(|b| b.try_into().ok()).map(i16::from_le_bytes),
                ) {
                    (Some(grid), Some(level), Some(curve_off)) => {
                        SlotInput::Ready(StatItemInput { eq_idx, grid, level, curve_off })
                    }
                    _ => SlotInput::Failed,
                },
            };
            (eq_idx, slot)
        })
        .collect();

    Ok(NativePerkSpecs {
        subclass: simple(0),
        primary: simple(6),
        special: simple(7),
        heavy: simple(8),
        armor,
    })
}

/// Apply natively derived perks, subclass abilities, and armor stats into decoded `peer_obj`
/// (`f0t1`) and optionally `char_obj` (`f3`), failing closed: a table is written only from an item
/// that decoded (or cleared for an entry holding nothing); a table whose item failed to decode
/// stays as it was, with one warning; stats are written only when every equipped armor entry
/// decoded and derived.
fn apply_derived_perks(
    derived: &crate::perks::DerivedPerks,
    specs: &crate::perks::NativePerkSpecs,
    peer_obj: &mut [u8],
    mut char_obj: Option<&mut [u8]>,
) -> anyhow::Result<usize> {
    use crate::perks::SlotInput;
    let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
    anyhow::ensure!(peer_obj.len() >= 0x8B8, "the peer view is {} bytes, short of the perk and stat tables", peer_obj.len());
    if let Some(co) = char_obj.as_deref() {
        anyhow::ensure!(co.len() >= 0x8B8 + shift, "the character object is {} bytes, short of the perk and stat tables", co.len());
    }
    let mut peer = peer_obj.to_vec();
    let mut count = 0usize;

    let put_table = |buf: &mut [u8], offset: usize, cap: usize, perks: &[u16]| {
        for k in 0..cap {
            let p = perks.get(k).copied().unwrap_or(256);
            buf[offset + 2 * k..offset + 2 * k + 2].copy_from_slice(&p.to_le_bytes());
        }
        perks.len()
    };

    if let (SlotInput::Ready(_), Some(rows)) = (&specs.subclass, &derived.rows) {
        for (idx, row, words) in rows {
            let at = 0x40 + 68 * idx;
            peer[at] = *row;
            for (k, w) in words.iter().enumerate() {
                peer[at + 4 + 4 * k..at + 8 + 4 * k].copy_from_slice(&w.to_le_bytes());
            }
        }
    }

    let char_ok = !matches!(specs.subclass, SlotInput::Failed)
        && specs.armor.iter().all(|(_, s)| !matches!(s, SlotInput::Failed));
    if char_ok {
        count += put_table(&mut peer, 0x798, 32, &derived.char_perks);
        if let Some(options) = &derived.every_ability {
            // 56578: the client's own builder (0x288500) appends an option with target 0xFF to this list, 32
            // u32 at +0x164 of the 0x80801855 block at +0x30 (fields.tsv), and that block's constructor
            // (0x1017c00) fills it with 0x811C9DC5. Where the list is read in play has not been found.
            for k in 0..crate::perks::EVERY_ABILITY_OPTIONS {
                let option = options.get(k).copied().unwrap_or(crate::perks::NO_SET);
                peer[0x194 + 4 * k..0x198 + 4 * k].copy_from_slice(&option.to_le_bytes());
            }
        }
    } else {
        tracing::warn!("      ⛔ perks: an equipped subclass/armor item did not decode; the character perk table stays as it was");
    }
    for (name, slot, got, offset) in [
        ("primary", &specs.primary, &derived.primary, 0x7D8usize),
        ("special", &specs.special, &derived.special, 0x7F8),
        ("heavy", &specs.heavy, &derived.heavy, 0x818),
    ] {
        match (slot, got) {
            (SlotInput::Ready(_), Some(perks)) => count += put_table(&mut peer, offset, 16, perks),
            (SlotInput::Ready(_), None) => anyhow::bail!("native perk rebuild returned no {name} perk table"),
            (SlotInput::Empty, _) => {
                put_table(&mut peer, offset, 16, &[]);
            }
            (SlotInput::Failed, _) => tracing::warn!("      ⛔ perks: the {name} weapon did not decode; its perk table stays as it was"),
        }
    }

    // The game picks a held weapon's sight and barrel, and all its handling, by these tables (56578: 0x54f840), not from the item.
    for (w, nodes) in derived.weapon_stats.iter().enumerate() {
        let (at, entry) = (PEER_WEAPON_TABLES[w], PEER_EQUIPMENT_AT + 64 * (6 + w));
        let (Some(nodes), Some(table)) = (nodes, peer.get(at..at + WEAPON_TABLE_BYTES)) else { continue };
        let attack = table.chunks_exact(8).find(|r| r[0] == ATTACK_KEY).map(|r| u32::from_le_bytes([r[4], r[5], r[6], r[7]]));
        let content = u16::from_le_bytes([peer[entry + 8], peer[entry + 9]]);
        let Some(base) = fixture_weapon_stats(content).filter(|s| !s.is_empty()) else { continue };
        let stats = with_node_stats(&base, nodes, attack);
        write_weapon_table(&mut peer[at..at + WEAPON_TABLE_BYTES], &stats);
        if let Some(table) = char_obj.as_deref_mut().and_then(|c| c.get_mut(at + shift..at + shift + WEAPON_TABLE_BYTES)) {
            write_weapon_table(table, &stats);
        }
    }

    let armor_failed = specs.armor.iter().any(|(_, s)| matches!(s, SlotInput::Failed));
    let equipped: Vec<usize> = specs
        .armor
        .iter()
        .filter(|(_, s)| matches!(s, SlotInput::Ready(_)))
        .map(|(i, _)| *i)
        .collect();
    if armor_failed {
        tracing::warn!("      ⛔ perks: an armor item did not decode; the derived stats stay as they were");
    } else if !equipped.is_empty() {
        if equipped.iter().all(|i| derived.derived.contains(i)) {
            for (stat_key, val) in &derived.stats {
                let slot = (0..16usize)
                    .find(|&i| peer[0x838 + 8 * i] == *stat_key)
                    .or_else(|| (0..16usize).find(|&i| peer[0x838 + 8 * i] == 0xFF))
                    .ok_or_else(|| anyhow::anyhow!("no stat record free for stat {stat_key}"))?;
                let off = 0x838 + 8 * slot;
                peer[off] = *stat_key;
                peer[off + 1..off + 4].fill(0);
                peer[off + 4..off + 8].copy_from_slice(&val.to_le_bytes());
            }
        } else {
            tracing::warn!("      ⛔ perks: native perk rebuild did not derive every equipped armor item; the derived stats stay as they were");
        }
    }

    peer_obj.copy_from_slice(&peer);
    if let Some(co) = char_obj {
        co[0x40 + shift..0x194 + shift].copy_from_slice(&peer[0x40..0x194]);
        if char_ok && derived.every_ability.is_some() {
            co[0x194 + shift..0x214 + shift].copy_from_slice(&peer[0x194..0x214]);
        }
        co[0x798 + shift..0x8B8 + shift].copy_from_slice(&peer[0x798..0x8B8]);
    }
    Ok(count)
}

/// Commit a completed perk rebuild only if the originating character and loadout generation are
/// still current; returns `Ok(false)` and discards the result when stale.
fn commit_perk_rebuild(
    m: &Mutex<Store>,
    orig_char: u64,
    orig_gen: u64,
    peer_at: usize,
    key: u64,
    peer: Vec<u8>,
    character: Vec<u8>,
    stored: bool,
) -> anyhow::Result<bool> {
    {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        if s.character_soid() != orig_char || current_loadout_generation() != orig_gen {
            return Ok(false);
        }
        if peer_at >= s.chr().roster.len() {
            return Ok(false);
        }
        s.chr_mut().roster[peer_at].payload = peer.clone();
        if stored {
            s.chr_mut().character = Some(character.clone());
        }
        s.save_or_later("rebuilt active perks in peer view");
    }
    queue_loadout_push(peer, key, character)?;
    Ok(true)
}

/// Rebuild active perks, subclass ability rows, and derived armor stats in `f0t1` + `character`
/// natively in Rust for the current player (`current_store()`). Releases the store lock while
/// reading/deriving and encoding, and discards the result if a newer equip or character switch
/// occurred in the meantime.
pub fn rebuild_equipped_perks_and_queue_push() -> anyhow::Result<String> {
    anyhow::ensure!(live_perk_rebuild_enabled(), "D1_LIVE_PERK_REBUILD is off");
    let m = current_store().ok_or_else(|| anyhow::anyhow!("no store"))?;
    let oracle = crate::vendor::oracle_path();
    let armor_opts = std::env::var("D1_ARMOR_ABILITY_OPTIONS").as_deref() == Ok("1");
    let (orig_char, orig_gen, specs, peer_at, key, peer_bytes, char_bytes, stored) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let orig_char = s.character_soid();
        let orig_gen = current_loadout_generation();
        let specs = collect_native_perk_specs(&s)?;
        let (peer_at, key, peer_bytes) = s
            .chr()
            .roster
            .iter()
            .enumerate()
            .find_map(|(i, c)| {
                let hex = c.name.strip_prefix("f0t1-")?.strip_suffix(".bin")?;
                let key = u64::from_str_radix(hex, 16).ok()?;
                Some((i, key, c.payload.clone()))
            })
            .ok_or_else(|| anyhow::anyhow!("no f0t1 peer card in store"))?;
        let (char_bytes, stored) = character_or_derived(&s, &oracle)?;
        (orig_char, orig_gen, specs, peer_at, key, peer_bytes, char_bytes, stored)
    };
    let derived = crate::perks::derive_native(&specs, &crate::perks::ContentCacheLoader, armor_opts)?;
    let mut peer_obj = decoded(&oracle, PEER_TAG, &peer_bytes)?;
    let mut char_obj = decoded(&oracle, CARD_TAG, &char_bytes)?;
    let count = apply_derived_perks(&derived, &specs, &mut peer_obj, Some(&mut char_obj))?;
    let custom = customize(&mut peer_obj, &mut char_obj, true);
    let peer_enc = crate::vendor::encode(&oracle, PEER_TAG, &peer_obj, &crate::vendor::unique_name("perks"))?.0;
    let char_enc = crate::vendor::encode(&oracle, CARD_TAG, &char_obj, &crate::vendor::unique_name("perks"))?.0;
    remember_decoded(PEER_TAG, &peer_enc, &peer_obj);
    remember_decoded(CARD_TAG, &char_enc, &char_obj);
    if loadout_sent_already(&peer_enc, &char_enc) {
        return Ok(format!("{count} active sandbox perks, as the client has them already: not sent again"));
    }
    if !commit_perk_rebuild(m, orig_char, orig_gen, peer_at, key, peer_enc, char_enc, stored)? {
        return Ok("discarded stale perk rebuild (newer equip or character switch)".into());
    }
    Ok(format!("{count} active sandbox perks pushed to peer view{}", custom.iter().map(|c| format!("; {c}")).collect::<String>()))
}

/// Stand-in delay before the activity-join rebuild: unverified, chosen so the rebuilt peer view is
/// pushed after the join's own state settles. Only a lab run can say what the right moment is.
pub const PERK_JOIN_DELAY: std::time::Duration = std::time::Duration::from_secs(12);

#[derive(Default)]
struct RebuildSlot {
    /// Counts the requests of this player; a worker that sees it moved reruns once more.
    seq: u64,
    running: bool,
    delay: std::time::Duration,
}

fn rebuild_requests() -> &'static Mutex<std::collections::HashMap<u64, RebuildSlot>> {
    static R: OnceLock<Mutex<std::collections::HashMap<u64, RebuildSlot>>> = OnceLock::new();
    R.get_or_init(|| Mutex::new(std::collections::HashMap::new()))
}

/// Record a rebuild request for the current player; true when the caller must start the worker
/// (none is running for this player). A request while a worker runs only moves its counter.
fn note_rebuild_request(delay: std::time::Duration) -> bool {
    let pk = player_push_key();
    let Ok(mut g) = rebuild_requests().lock() else { return false };
    let e = g.entry(pk).or_default();
    e.seq += 1;
    e.delay = delay;
    !std::mem::replace(&mut e.running, true)
}

/// The counter and delay a worker round starts from.
fn rebuild_round() -> (u64, std::time::Duration) {
    let pk = player_push_key();
    rebuild_requests().lock().ok().and_then(|g| g.get(&pk).map(|e| (e.seq, e.delay))).unwrap_or_default()
}

/// Clear the current player's worker flag (a no-op after a normal finish).
fn clear_rebuild_running() {
    let pk = player_push_key();
    if let Ok(mut g) = rebuild_requests().lock() {
        if let Some(e) = g.get_mut(&pk) {
            e.running = false;
        }
    }
}

/// A worker round that began at `seen` is over: true when no newer request arrived (the worker
/// ends), false when one did (the worker runs another round).
fn finish_rebuild_round(seen: u64) -> bool {
    let pk = player_push_key();
    let Ok(mut g) = rebuild_requests().lock() else { return true };
    match g.get_mut(&pk) {
        Some(e) if e.seq != seen => false,
        Some(e) => {
            e.running = false;
            true
        }
        None => true,
    }
}

/// Ask for the current player's perks to be rebuilt and pushed after `delay` (a no-op when
/// `D1_LIVE_PERK_REBUILD` is off). At most one worker thread runs per player: a request while one
/// runs replaces the pending one, and the worker reruns once with the newest state.
pub fn request_perk_rebuild(delay: std::time::Duration) {
    if !live_perk_rebuild_enabled() || !note_rebuild_request(delay) {
        return;
    }
    let who = crate::players::current();
    std::thread::spawn(move || {
        // A panic must not leave this player's worker flag set for good.
        struct Clear(Option<Identity>);
        impl Drop for Clear {
            fn drop(&mut self) {
                crate::players::run_as(self.0, clear_rebuild_running);
            }
        }
        let _clear = Clear(who);
        crate::players::run_as(who, || loop {
            let (seen, delay) = rebuild_round();
            if !delay.is_zero() {
                std::thread::sleep(delay);
            }
            if rebuild_round().0 != seen {
                continue; // a newer request replaced this pending one
            }
            match rebuild_equipped_perks_and_queue_push() {
                Ok(what) => tracing::warn!("      ⭐⭐ PERKS REBUILT (native): {what}"),
                Err(e) => tracing::warn!("      ⛔ perks rebuild skipped: {e:#}"),
            }
            if finish_rebuild_round(seen) {
                break;
            }
        });
    });
}

/// The Python that runs `D1_TALENT_NODE_TOOL`: `D1_PYTHON` when set and not empty, else on Windows the one a release
/// brings, or `python`, and `python3` elsewhere (a Linux host has no `python`), so a hosted session needs no setting.
pub(crate) fn python_command() -> String {
    std::env::var("D1_PYTHON").ok().filter(|v| !v.trim().is_empty()).unwrap_or_else(|| {
        if !cfg!(windows) {
            return "python3".into();
        }
        std::env::current_exe().ok().and_then(|exe| release_python(&exe)).unwrap_or_else(|| "python".into())
    })
}

/// A release's own Python (`bin/python`, beside `bin/servers`): a PC without one answers `python` with the Microsoft
/// Store's placeholder, which runs nothing.
fn release_python(exe: &std::path::Path) -> Option<String> {
    let own = exe.parent()?.parent()?.join("python").join("python.exe");
    own.is_file().then(|| own.to_string_lossy().into_owned())
}

/// The peer view (decoded) with the abilities of `element`'s grid and active nodes: the talent tool
/// with node -1 (no change), served like the node changes.
fn subclass_abilities_for(element: &[u8], peer_obj: &[u8]) -> anyhow::Result<Vec<u8>> {
    subclass_rebuild(element, peer_obj, None).map(|(_, peer)| peer)
}

/// The subclass table (`fixtures/56578/items/subclass-grid.tsv`, from the archived manifest by
/// `tools/item_manager/subclass_grids.py`): content index -> (talent grid index, class).
fn subclass_table() -> &'static std::collections::HashMap<u16, (u16, u8)> {
    static TABLE: OnceLock<std::collections::HashMap<u16, (u16, u8)>> = OnceLock::new();
    TABLE.get_or_init(|| {
        include_str!("../../../../fixtures/56578/items/subclass-grid.tsv")
            .lines()
            .filter(|l| !l.starts_with('#') && !l.starts_with("content_index"))
            .filter_map(|l| {
                let f: Vec<&str> = l.split('\t').collect();
                Some((f.first()?.parse().ok()?, (f.get(4)?.parse().ok()?, f.get(2)?.parse().ok()?)))
            })
            .collect()
    })
}

/// The talent grid (index in the client's grid table) of a subclass, by content index. A created
/// Guardian's subclass element is a copy of the served Striker's (grid 132), so it needs its own.
/// The table is the manifest's `talentGridHash` joined to `talent-grid-index.tsv`; a subclass it does
/// not list has no grid here (None: its element keeps the grid it was copied with).
pub fn subclass_grid(content: u16) -> Option<u16> {
    subclass_table().get(&content).map(|&(grid, _)| grid)
}

/// (the element's grid, its subclass's) when a decoded item element is a subclass that needs
/// [`Store::regrid_subclasses_at_signon`]. An element with no grid (0xFFFF) is left alone.
fn subclass_to_regrid(e: &[u8]) -> Option<(u16, u16)> {
    use crate::investment::snapshot::element as el;
    if e.len() < el::NODE_STATES + el::NODE_STATE_COUNT {
        return None;
    }
    let content = el::u16_at(e, ITEM_CONTENT);
    let want = subclass_grid(content)?;
    let grid = el::u16_at(e, el::GRID);
    if grid == 0xFFFF {
        return None;
    }
    let active = |i: u16| usize::from(i) < el::NODE_STATE_COUNT && e[el::NODE_STATES + usize::from(i)] > 0;
    let two_of_a_set = || crate::investment::talents::item_def(content)
        .and_then(|d| crate::rewards::tables::tables().grids.get(&d.talent_grid))
        .is_some_and(|g| g.nodes.iter().any(|n| active(n.index) && n.exclusive_with.iter().any(|x| active(*x))));
    (grid != want || two_of_a_set()).then_some((grid, want))
}

/// The sign-on repair's rebuild: creation's ([`subclass_rebuild`] with the grid) and, under
/// `D1_SUBCLASS_LEVELS`, only the base nodes, the XP kept. (element, peer card), both encoded; an empty
/// card stays empty.
fn regrid_subclass(element: &[u8], card: &[u8], grid: u16) -> anyhow::Result<(Vec<u8>, Vec<u8>)> {
    regrid_subclass_with(element, card, grid, subclass_levels())
}

fn regrid_subclass_with(element: &[u8], card: &[u8], grid: u16, levels: bool) -> anyhow::Result<(Vec<u8>, Vec<u8>)> {
    use crate::investment::snapshot::element as el;
    let oracle = crate::vendor::oracle_path();
    let peer = if card.is_empty() { Vec::new() } else { decoded(&oracle, PEER_TAG, card)? };
    let (mut element, mut peer) = match subclass_rebuild(element, &peer, Some(grid)) {
        Ok(rebuilt) => rebuilt,
        Err(e) => {
            tracing::warn!("      ⚠ subclass: the talent tool did not run ({e:#}); its own grid without picked nodes, the card stays");
            return Ok((own_grid(element, grid)?, Vec::new()));
        }
    };
    if levels {
        let decode = |w: &[u8]| crate::vendor::decode_object(&oracle, "0x80801732", w, &crate::vendor::unique_name("regrid-item"));
        let mut kept = decode(&element)?;
        let base = decode(&crate::rewards::item_instance::fresh_subclass(&element)?)?;
        let nodes = el::NODE_STATES..el::NODE_STATES + el::NODE_STATE_COUNT;
        anyhow::ensure!(kept.len() >= nodes.end && base.len() >= nodes.end, "the decoded item is too short");
        kept[nodes.clone()].copy_from_slice(&base[nodes]);
        element = crate::vendor::encode(&oracle, "0x80801732", &kept, &crate::vendor::unique_name("regrid-item"))?.0;
        if !peer.is_empty() {
            peer = subclass_abilities_for(&element, &peer)?;
        }
    }
    if peer.is_empty() {
        return Ok((element, peer));
    }
    Ok((element, crate::vendor::encode(&oracle, PEER_TAG, &peer, &crate::vendor::unique_name("regrid-card"))?.0))
}

/// A subclass element with its own `grid` and the nodes that open by themselves, by the content's tables alone. One left
/// with another subclass's grid empties the Director: the game finds the grid of an item it holds not loaded, and fills
/// no node (#2039). The level and the XP stay.
fn own_grid(element: &[u8], grid: u16) -> anyhow::Result<Vec<u8>> {
    use crate::investment::snapshot::element as el;
    let held = d1_rsat::decode(ITEM_ELEMENT_TAG, element)?.object;
    let mut own = d1_rsat::decode(ITEM_ELEMENT_TAG, &crate::rewards::item_instance::fresh_subclass(element)?)?.object;
    anyhow::ensure!(own.len() >= el::GRID + 2 && el::u16_at(&own, el::GRID) == grid, "the content names another grid than {grid}");
    for field in [el::LEVEL, el::XP] {
        own[field..field + 4].copy_from_slice(&held[field..field + 4]);
    }
    Ok(d1_rsat::encode(ITEM_ELEMENT_TAG, &own)?.payload)
}

/// [`subclass_abilities_for`]'s run, also returning the element: the talent tool on `element`
/// (encoded) and `peer_obj` (decoded), after giving the element `grid` with its default nodes when
/// that is set. Returns (element encoded, peer view decoded); an empty `peer_obj` leaves the card out.
fn subclass_rebuild(element: &[u8], peer_obj: &[u8], grid: Option<u16>) -> anyhow::Result<(Vec<u8>, Vec<u8>)> {
    let tool = std::env::var("D1_TALENT_NODE_TOOL").map_err(|_| anyhow::anyhow!("D1_TALENT_NODE_TOOL is unset"))?;
    let python = python_command();
    let oracle = crate::vendor::oracle_path();
    let peer = match peer_obj.is_empty() {
        true => None,
        false => Some(crate::vendor::encode(&oracle, PEER_TAG, peer_obj, &crate::vendor::unique_name("sub-peer"))?.0),
    };
    let dir = std::env::temp_dir().join(crate::vendor::unique_name("d1-subclass"));
    std::fs::create_dir_all(&dir)?;
    let (el_in, peer_in, el_out, peer_out) = (dir.join("el.bin"), dir.join("peer.bin"), dir.join("el2.bin"), dir.join("peer2.bin"));
    std::fs::write(&el_in, element)?;
    let mut command = crate::oracle_proc::Command::with_prefix(&python, ["-I", tool.as_str()]);
    command.arg("--element").arg(&el_in).arg("--node").arg("-1").arg("--out-element").arg(&el_out);
    if let Some(peer) = &peer {
        std::fs::write(&peer_in, peer)?;
        command.arg("--peer").arg(&peer_in).arg("--out-peer").arg(&peer_out);
    }
    if let Some(g) = grid {
        command.arg("--grid").arg(g.to_string());
    }
    let out = command.output()?;
    let text = String::from_utf8_lossy(&out.stdout).to_string();
    let result: Value = text.lines().rev().find_map(|l| serde_json::from_str(l.trim()).ok())
        .ok_or_else(|| anyhow::anyhow!("the talent tool printed nothing"))?;
    anyhow::ensure!(result["ok"].as_bool() == Some(true), "the talent tool refused: {}", result["error"]);
    let rebuilt = peer.map(|_| std::fs::read(&peer_out)).transpose()?;
    let element = std::fs::read(&el_out)?;
    let _ = std::fs::remove_dir_all(&dir);
    let card = match rebuilt {
        Some(card) => decoded(&oracle, PEER_TAG, &card)?,
        None => Vec::new(),
    };
    Ok((element, card))
}

/// A peer card's worn equipment as text, for the log: `entry:content/art(+extra)` of each filled entry.
pub fn peer_equipment_note(payload: &[u8]) -> String {
    let oracle = crate::vendor::oracle_path();
    let Ok(obj) = decoded(&oracle, PEER_TAG, payload) else { return "(card not decoded)".into() };
    let Some(list) = obj.get(PEER_EQUIPMENT_AT..PEER_EQUIPMENT_AT + EQUIPMENT_BYTES) else { return "(card short)".into() };
    let word = |at: usize| u16::from_le_bytes([list[at], list[at + 1]]);
    let class = obj.get(0x0A).copied().unwrap_or(0);
    let mut out = vec![format!("class {class}")];
    for i in 0..list.len() / 64 {
        let at = 64 * i;
        if word(at + 8) != 0xFFFF {
            let extra = word(at + 14);
            out.push(format!("{i}:{}/{}{}", word(at + 8), word(at + 12), if extra != 0xFFFF { format!("+{extra}") } else { String::new() }));
        }
    }
    out.join(" ")
}

/// An armour or weapon ornament on an equipment list (20 entries of 64 B): the entry holding
/// `instance` points at the ornament's art, or back at the item's own when `plug` is None. The
/// ornament is its own item (an "extra" arrangement beside the item's, or a replacement for it),
/// and which the client draws is not known: `D1_ORNAMENT_MODE` = `extra` (the plug's
/// arrangement in the entry's first extra slot at +0x0E, the main one at the item's own) or
/// `replace` (the default since the 13 Dec test: the plug's arrangement at +0x0C). Returns what it did, or None when no entry holds
/// the instance (the item is not equipped).
pub fn ornament_into_list(list: &mut [u8], instance: u64, plug: Option<u16>, class: u8, mode: &str) -> Option<String> {
    let at = (0..list.len() / 64).find(|i| u64::from_le_bytes(list[64 * i..64 * i + 8].try_into().unwrap()) == instance)? * 64;
    let content = u16::from_le_bytes([list[at + 8], list[at + 9]]);
    let own = art_row(content, class).map(|r| r.0).unwrap_or(0xFFFF);
    let ornament = plug.and_then(|p| art_row(p, class)).map(|r| r.0).filter(|&a| a != 0xFFFF);
    let (main, extra) = if mode == "replace" { (ornament.unwrap_or(own), None) } else { (own, ornament) };
    list[at + 0x0C..at + 0x0E].copy_from_slice(&main.to_le_bytes());
    if mode == "replace" {
        list[at + 0x0E..at + 0x1E].fill(0xFF); // no leftover extras from an earlier test or item
    } else {
        list[at + 0x0E..at + 0x10].copy_from_slice(&extra.unwrap_or(0xFFFF).to_le_bytes());
    }
    Some(format!("entry {}: content {content}, art {main}, extra {}", at / 64, extra.map_or("none".into(), |e| e.to_string())))
}

/// The ornament part of an equip, on one 64-byte equipment entry; with `enabled` false it returns at once and
/// leaves the entry as it was. On: an armour entry (1..=5) drops the previous piece's extra arrangements (its
/// ornament stays in the entry otherwise and is drawn on the new armour: Days of Iron wore Nanomania's
/// ornaments in the world, 13 Dec), then an ornament the item carries is drawn again. The item's carried
/// ornament is read from its element's +0x26: observed in game on one setup (one tester, Linux); the field's
/// layout is not confirmed from the client. Only a plug item (no equipped slot, art of its own) counts.
pub fn equip_ornament(enabled: bool, entry: &mut [u8], index: usize, instance: u64, element: &[u8], class: u8, mode: &str) {
    if !enabled {
        return;
    }
    if (1..=5).contains(&index) && entry.len() >= 0x1E {
        entry[0x0E..0x1E].fill(0xFF);
    }
    let carried = element.get(0x26..0x28).map(|b| u16::from_le_bytes([b[0], b[1]]))
        .filter(|&c| c != 0xFFFF && art_row(c, class).is_some_and(|(a, o)| a != 0xFFFF && o == 255));
    if carried.is_some() {
        ornament_into_list(entry, instance, carried, class, mode);
    }
}

/// `D1_ORNAMENTS=1`: a talent node that plugs an ornament changes what the Guardian wears (the equipped
/// entry's art), an equip drops the previous piece's extra arrangements and brings back an ornament the
/// item carries. Default off: the ornament work rests on in-game tests of one player (13 Dec).
fn ornaments_enabled() -> bool {
    std::env::var("D1_ORNAMENTS").is_ok_and(|v| v.trim() == "1")
}

/// The ornament a node chose, onto the stored peer view and character object (the equipped entry of
/// `instance`). Returns the encoded (peer, character) to push, or None when the item is not equipped.
fn ornament_equipment(instance: u64, plug: Option<u16>) -> anyhow::Result<Option<(Vec<u8>, Vec<u8>, String)>> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off (D1_STORE)"))?;
    let oracle = crate::vendor::oracle_path();
    let mode = std::env::var("D1_ORNAMENT_MODE").unwrap_or_else(|_| "replace".into());
    let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let peer_at = s.chr().roster.iter().position(|c| c.name.starts_with("f0t1-"))
        .ok_or_else(|| anyhow::anyhow!("no stored peer card (f0t1)"))?;
    let peer = s.chr().roster[peer_at].payload.clone();
    let (character, stored) = character_or_derived(&s, &oracle)?;
    let mut peer_obj = decoded(&oracle, PEER_TAG, &peer)?;
    let class = peer_obj.get(0x0A).copied().unwrap_or(0);
    let mut char_obj = decoded(&oracle, CARD_TAG, &character)?;
    let note = {
        let list = peer_obj.get_mut(PEER_EQUIPMENT_AT..PEER_EQUIPMENT_AT + EQUIPMENT_BYTES)
            .ok_or_else(|| anyhow::anyhow!("the peer view is short"))?;
        ornament_into_list(list, instance, plug, class, &mode)
    };
    let Some(note) = note else { return Ok(None) };
    if let Some(list) = char_obj.get_mut(CHARACTER_EQUIPMENT_AT..CHARACTER_EQUIPMENT_AT + EQUIPMENT_BYTES) {
        ornament_into_list(list, instance, plug, class, &mode);
    }
    let (peer, character) = std::thread::scope(|t| {
        let p = t.spawn(|| crate::vendor::encode(&oracle, PEER_TAG, &peer_obj, &crate::vendor::unique_name("ornament")));
        let c = t.spawn(|| crate::vendor::encode(&oracle, CARD_TAG, &char_obj, &crate::vendor::unique_name("ornament")));
        (p.join(), c.join())
    });
    let peer = peer.map_err(|_| anyhow::anyhow!("peer encode panicked"))??.0;
    let character = character.map_err(|_| anyhow::anyhow!("character encode panicked"))??.0;
    remember_decoded(PEER_TAG, &peer, &peer_obj);
    remember_decoded(CARD_TAG, &character, &char_obj);
    s.chr_mut().roster[peer_at].payload = peer.clone();
    if stored {
        s.chr_mut().character = Some(character.clone());
    }
    s.save_or_later(&format!("ornament on {instance:#x}"));
    Ok(Some((peer, character, format!("{note} ({mode})"))))
}

/// A talent node the game asked for (investment 801/802 `{u64 item, i8 node}`): the node joins the
/// item's active set, the rest of its exclusive set leaves, and the peer view's ability rows and perks
/// are rebuilt from the active nodes. The grid logic lives in the tools that already read the grid
/// (`d1-talent-grid.py`, `d1-character-fixup.py`), driven by `D1_TALENT_NODE_TOOL` (a script taking
/// `--element --peer --node --out-element --out-peer` and printing one JSON line). The item goes to
/// the client with the next profile push, the peer view with the loadout push. Node -1 changes no
/// node: the cards are rebuilt from the item as it is.
pub fn apply_talent_node(instance: u64, node: i8) -> anyhow::Result<String> {
    let tool = std::env::var("D1_TALENT_NODE_TOOL").map_err(|_| anyhow::anyhow!("D1_TALENT_NODE_TOOL is unset"))?;
    let python = python_command();
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off (D1_STORE)"))?;
    // From the read to the save: the item must not change while the tool works on a copy of it.
    let turn = crate::vendor::wait_save_turn();
    let (element, peer_at, peer, key, character, profile) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let element = s.chr().items.iter().find(|i| i.soid == instance).map(|i| i.element.clone())
            .ok_or_else(|| anyhow::anyhow!("item {instance:#x} has no stored element"))?;
        let peer_at = s.chr().roster.iter().position(|c| c.name.starts_with("f0t1-"))
            .ok_or_else(|| anyhow::anyhow!("no stored peer card (f0t1)"))?;
        let card = &s.chr().roster[peer_at];
        let key = card.name.trim_end_matches(".bin").rsplit('-').next()
            .and_then(|k| u64::from_str_radix(k, 16).ok())
            .ok_or_else(|| anyhow::anyhow!("peer card name {:?} has no key", card.name))?;
        let (character, _) = character_or_derived(&s, &crate::vendor::oracle_path())?;
        let profile = s.chr().profile.clone().ok_or_else(|| anyhow::anyhow!("no stored profile payload"))?;
        (element, peer_at, card.payload.clone(), key, character, profile)
    };
    if node >= 0 {
        let e = crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801732", &element, &crate::vendor::unique_name("talent-guard"))?;
        let content = e.get(ITEM_CONTENT..ITEM_CONTENT + 2).map(|b| u16::from_le_bytes([b[0], b[1]]));
        if let Some(why) = content.and_then(|c| crate::investment::talents::foreign_subclass_grid(c, &e)) {
            anyhow::bail!("{why}");
        }
    }
    let dir = std::env::temp_dir().join(crate::vendor::unique_name("d1-talent"));
    std::fs::create_dir_all(&dir)?;
    let (el_in, peer_in, el_out, peer_out) = (dir.join("el.bin"), dir.join("peer.bin"), dir.join("el2.bin"), dir.join("peer2.bin"));
    std::fs::write(&el_in, &element)?;
    std::fs::write(&peer_in, &peer)?;
    // Served (oracle_proc): the tool stays running between changes, so a change does not pay for
    // starting Python and its codec (~0.7 s of the 1.3 s measured on 14 Nov).
    let mut command = crate::oracle_proc::Command::with_prefix(&python, ["-I", tool.as_str()]);
    command.arg("--element").arg(&el_in).arg("--peer").arg(&peer_in).arg("--node").arg(node.to_string())
        .arg("--out-element").arg(&el_out).arg("--out-peer").arg(&peer_out);
    if ornaments_enabled() {
        command.arg("--ornaments");
    }
    let out = command.output()?;
    let text = String::from_utf8_lossy(&out.stdout).to_string();
    let result: Value = text.lines().rev().find_map(|l| serde_json::from_str(l.trim()).ok())
        .ok_or_else(|| anyhow::anyhow!("the talent tool printed nothing: {}", String::from_utf8_lossy(&out.stderr).lines().last().unwrap_or("")))?;
    anyhow::ensure!(result["ok"].as_bool() == Some(true), "the talent tool refused: {}", result["error"]);
    let (new_element, new_peer) = (std::fs::read(&el_out)?, std::fs::read(&peer_out)?);
    let _ = std::fs::remove_dir_all(&dir);
    {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        s.put_item(instance, &new_element);
        s.chr_mut().roster[peer_at].payload = new_peer.clone();
        bump_loadout_generation();
        s.save_or_later(&format!("talent node {node} of {instance:#x}"));
    }
    drop(turn); // the push waits for the client
    write_push_with_item(&profile, Some((instance, &new_element)))?;
    // The peer view changes for a subclass (its abilities) and for an ornament (the equipped entry's
    // art); any other node is the item alone.
    let mut note = if result["subclass"].as_bool() == Some(false) { " (not a subclass: item only)".to_string() } else { String::new() };
    if result["subclass"].as_bool() != Some(false) {
        queue_loadout_push(new_peer, key, character)?;
    } else if ornaments_enabled() && result["ornament"]["has"].as_bool() == Some(true) {
        let plug = result["ornament"]["plug"].as_u64().map(|p| p as u16);
        match ornament_equipment(instance, plug) {
            Ok(Some((peer, character, what))) => {
                queue_loadout_push(peer, key, character)?;
                note = format!(" (ornament {}: {what})", plug.map_or("off".into(), |p| p.to_string()));
            }
            Ok(None) => note = format!(" (ornament {}: the item is not equipped, so the card is unchanged)", plug.map_or("off".into(), |p| p.to_string())),
            Err(e) => note = format!(" (⛔ ornament not applied to the cards: {e:#})"),
        }
    }
    Ok(format!("item {instance:#x} node {node}: grid {}, active {}{note}", result["grid"], result["active"]))
}

/// Whether the store's profile must be pushed: its reputation folded in, and the object edited
/// since it was encoded. Needs no codec, so tests can drive it.
fn profile_push_due(s: &mut Store) -> anyhow::Result<bool> {
    s.sync_reputation()?;
    Ok(s.chr().profile_stale)
}

fn prepare_profile_push(s: &mut Store, what: &str) -> anyhow::Result<Option<Vec<u8>>> {
    if !profile_push_due(s)? {
        return Ok(None);
    }
    reencode(s)?;
    s.save_or_later(what); // also unwritten it must go out: re-encoded, it would not be found due again
    Ok(s.chr().profile.clone())
}

/// Write a profile push for the responder to deliver, one at a time.
/// Write a push file whole: to `<path>.part`, then renamed over `path`, so the connection (which
/// looks for push files every tick) never reads one half-written.
pub fn write_push_file(path: &Path, bytes: &[u8]) -> std::io::Result<()> {
    let part = path.with_extension("part");
    std::fs::write(&part, bytes)?;
    std::fs::rename(&part, path)
}

fn write_push(encoded: &[u8]) -> anyhow::Result<()> {
    write_push_with_item(encoded, None)
}

/// Wait (up to 120 s) until the client took the last profile push (`D1_PROFILE_PUSH_FILE` gone). Not for a player who
/// left: everybody's rewards wait in the same line, and the next sign-on serves what the store has.
pub fn wait_for_push_taken() {
    // Two minutes; in the tests nobody may be there to take it, and the others wait for that test.
    wait_for_push_taken_within(std::time::Duration::from_secs(if cfg!(test) { 2 } else { 120 }));
}

fn wait_for_push_taken_within(most: std::time::Duration) {
    if let Some(push) = profile_push_file() {
        for _ in 0..most.as_millis() / 100 {
            if !push.exists() || crate::players::current_is_gone() {
                break;
            }
            std::thread::sleep(std::time::Duration::from_millis(100));
        }
    }
}

/// Whether the game has taken the last profile push, or does within `most`.
pub(crate) fn push_taken_within(most: std::time::Duration) -> bool {
    wait_for_push_taken_within(most);
    profile_push_file().is_none_or(|p| !p.exists())
}

/// The decoded profile and the level of `chr`, a Guardian of the current player.
pub(crate) fn guardian_profile(chr: u64) -> anyhow::Result<(Vec<u8>, Option<u32>)> {
    let (object, payload, level) = view(|s| {
        let c = s.record.characters.get(&soid_key(chr)).filter(|_| s.guardians().contains(&chr))?;
        Some((c.profile_object.clone(), c.profile.clone(), c.summary.as_ref().map(|m| m.level)))
    }).flatten().ok_or_else(|| anyhow::anyhow!("no such Guardian"))?;
    let object = match (object, payload) {
        (Some(o), _) => o,
        (None, Some(p)) => crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801743", &p, "guardian-profile")?,
        (None, None) => anyhow::bail!("this Guardian has not played yet: sign in as them once first"),
    };
    Ok((object, level))
}

/// The stored element of an item `chr` holds (who plays holds the vault's).
pub(crate) fn element_of(chr: u64, soid: u64) -> anyhow::Result<Vec<u8>> {
    view(|s| s.record.characters.get(&soid_key(chr))?.items.iter().find(|i| i.soid == soid).map(|i| i.element.clone())).flatten()
        .ok_or_else(|| anyhow::anyhow!("item {soid:#x} has no stored element"))
}

/// The reader takes the push file first, then the item beside it: wait (up to 1 s) until `.item` is gone.
fn wait_for_item_taken() {
    if let Some(item) = profile_push_file().map(|p| p.with_extension("item")) {
        for _ in 0..20 {
            if !item.exists() {
                break;
            }
            std::thread::sleep(std::time::Duration::from_millis(50));
        }
    }
}

/// Write the item beside a push (`.item`, then `.soid`) once the reader has taken the previous `.item`
/// (it renames the push file before it reads the item). Temp name then rename, so the reader never sees a
/// part-written or truncated file (#1371). The caller waited for the push file already.
pub fn stage_push_item(push: &Path, soid: u64, element: &[u8]) -> anyhow::Result<()> {
    wait_for_item_taken();
    for (ext, tmp, bytes) in [("item", "item.tmp", element.to_vec()), ("soid", "soid.tmp", format!("{soid:#x}").into_bytes())] {
        let tmp = push.with_extension(tmp);
        std::fs::write(&tmp, bytes)?;
        std::fs::rename(&tmp, push.with_extension(ext))?;
    }
    Ok(())
}

/// One push written at a time for each push file (each player has its own): two writers at once (kill XP and a
/// purchase) both found the files free, and one item was stored with the other's bytes.
fn push_writer(push: &Path) -> &'static PushOrder {
    static WRITERS: Mutex<BTreeMap<PathBuf, &'static PushOrder>> = Mutex::new(BTreeMap::new());
    WRITERS.lock().unwrap_or_else(|e| e.into_inner()).entry(push.to_path_buf()).or_insert_with(|| Box::leak(Box::default()))
}

/// The writers of one push file, first come, first served: a writer takes its number without waiting, so it can give
/// its save turn back before it waits for the client.
#[derive(Default)]
struct PushOrder {
    /// The next number to give out, the number whose turn it is, and the numbers given up and not yet passed.
    line: Mutex<(u64, u64, std::collections::BTreeSet<u64>)>,
    moved: std::sync::Condvar,
}

/// A place in a [`PushOrder`]. Dropping it, waited for or not (a panic too), lets the next one go.
struct PushTurn(&'static PushOrder, u64);

impl PushOrder {
    fn reserve(&'static self) -> PushTurn {
        let mut line = self.line.lock().unwrap_or_else(|e| e.into_inner());
        line.0 += 1;
        PushTurn(self, line.0 - 1)
    }
}

impl PushTurn {
    fn wait(&self) {
        let line = self.0.line.lock().unwrap_or_else(|e| e.into_inner());
        drop(self.0.moved.wait_while(line, |line| line.1 != self.1).unwrap_or_else(|e| e.into_inner()));
    }

    /// Its turn, and the client has taken the push before it. One not taken in all that time is replaced: it goes
    /// first, so the reader can't pair it with the new item.
    fn wait_to_push(&self, push: &Path) {
        self.wait();
        wait_for_push_taken();
        let _ = std::fs::remove_file(push);
    }

    /// Nobody has taken a number after this one.
    fn last(&self) -> bool {
        self.0.line.lock().unwrap_or_else(|e| e.into_inner()).0 == self.1 + 1
    }
}

impl Drop for PushTurn {
    fn drop(&mut self) {
        let mut line = self.0.line.lock().unwrap_or_else(|e| e.into_inner());
        line.2.insert(self.1);
        let mut serving = line.1;
        while line.2.remove(&serving) {
            serving += 1;
        }
        line.1 = serving;
        self.0.moved.notify_all();
    }
}

/// [`write_push`] with one new item: its encoded element and SOID beside the push
/// (`.item`, `.soid`), as a purchase writes them (`vendor::publish`).
pub fn write_push_with_item(encoded: &[u8], item: Option<(u64, &[u8])>) -> anyhow::Result<()> {
    if let Some(push) = profile_push_file() {
        let turn = push_writer(&push).reserve();
        turn.wait_to_push(&push);
        write_push_locked(&turn, &push, encoded, item)?;
    }
    Ok(())
}

/// [`write_push_with_item`] in `turn`, which the caller waited for ([`PushTurn::wait_to_push`]).
fn write_push_locked(turn: &PushTurn, push: &Path, encoded: &[u8], item: Option<(u64, &[u8])>) -> anyhow::Result<()> {
    // A profile alone goes out as it is now, not as it was before the wait: another push may have moved it on.
    // Not when a later writer waits: it may have saved an item that is not sent yet.
    let newest = if item.is_none() { view(|s| s.chr().profile.clone()).flatten().filter(|_| turn.last()) } else { None };
    match item {
        Some((soid, element)) => stage_push_item(push, soid, element)?,
        None => {
            // A profile alone: no item left over from an earlier push may ride with it.
            wait_for_item_taken();
            let _ = std::fs::remove_file(push.with_extension("item"));
        }
    }
    let payload = newest.as_deref().unwrap_or(encoded);
    let mut own = OWN_PUSHES.lock().unwrap_or_else(|e| e.into_inner());
    let sent = own.entry(push.to_path_buf()).or_default();
    *sent = [std::mem::take(&mut sent[1]), payload.to_vec()];
    drop(own);
    write_push_file(push, payload)?;
    Ok(())
}

/// The last two profiles the responder itself wrote to each push file (the next can be written before the delivery of
/// the one just taken is noted). They came from the store, so their delivery tells it nothing (`note_profile_delivered`).
static OWN_PUSHES: Mutex<BTreeMap<PathBuf, [Vec<u8>; 2]>> = Mutex::new(BTreeMap::new());

/// The instance id an encoded inventory element carries: field 0 of `0x80801732`, the u64 at +0 of the
/// decoded element (build 56578's descriptor, `ps4/fixtures/56578/rtti/fields.tsv`). None when it does
/// not decode.
pub fn element_instance(element: &[u8]) -> Option<u64> {
    let o = crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801732", element,
                                         &crate::vendor::unique_name("element-id")).ok()?;
    o.get(0..8).map(|b| u64::from_le_bytes(b.try_into().unwrap()))
}

/// Whether `element` may be delivered and stored under `soid`: not when it decodes to another instance id
/// (a mixed-up pair, which the client refuses at every sign-in after); one that does not decode is left to
/// the callers' own checks.
pub fn element_fits(soid: u64, element: &[u8], instance: impl Fn(&[u8]) -> Option<u64>) -> bool {
    instance(element).is_none_or(|id| id == soid)
}

/// ⭐ Stream O2: push the store's account (its slots, vault instances and refund records) to the
/// client, `D1_ACCOUNT_PUSH_FILE`, encoded as a purchase's account push (`vendor::account_payload`).
/// This is the path for an account change when the vendor state is off (`D1_VENDOR_SALES` unset):
/// with it on, the vendor state publishes instead ([`crate::vendor::adopt_store_state`]).
pub fn push_account(what: &str) -> anyhow::Result<()> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    let (slots, instances, refunds) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let a = &s.record.account;
        (a.slots.clone(), a.slot_instances.clone(), a.refunds.clone())
    };
    let payload = crate::vendor::account_payload(&crate::vendor::oracle_path(), &slots, &instances, &refunds)?;
    // Before the player picks a character, the pushed account must not name the profile either (the
    // sign-in settings push at 10:51:01 on 14 Nov resolved the character and left the select screen
    // with no pick). The store keeps the full account.
    let pushed = payload.clone();
    if let Some(p) = account_push_file() {
        write_push_file(&p, &pushed)?;
    } else {
        tracing::warn!("      ⚠ {what}: D1_ACCOUNT_PUSH_FILE is unset: the account is saved but not pushed");
    }
    let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    s.record.account.payload = Some(payload);
    s.save_or_later(&format!("{what}: account pushed"));
    Ok(())
}

/// `D1_ACCOUNT_USER_DATA`: keep the client's account user data (investment 701) in the current
/// player's record, replacing any earlier one, and save when it changed. True when the record holds
/// it; false when the store is off or the save failed (the record is put back, the failure logged
/// with the account id), and the caller keeps it in memory instead.
pub fn set_account_user_data(image: &[u8]) -> bool {
    let Some(m) = current_store() else { return false };
    let Ok(mut s) = m.lock() else { return false };
    set_account_user_data_in(&mut s, image)
}

pub(super) fn set_account_user_data_in(s: &mut Store, image: &[u8]) -> bool {
    if s.record.account.account_user_data.as_deref() == Some(image) {
        return true;
    }
    let old = (s.record.account.account_user_data.take(), s.record.account.account_user_data_at);
    s.record.account.account_user_data = Some(image.to_vec());
    s.record.account.account_user_data_at = unix_now();
    match s.save(&format!("account user data ({} B)", image.len())) {
        Ok(()) => true,
        Err(e) => {
            tracing::warn!("      ⛔ player store: account user data of {:#x} not saved: {e:#}", s.record.account_soid);
            (s.record.account.account_user_data, s.record.account.account_user_data_at) = old;
            false
        }
    }
}

/// D1 `D1_CHARACTER_USER_DATA`: keep the client's character user data (investment 702) on the
/// current character, and write it into the held profile object (flagged for re-encoding) so a push
/// carries it. None: the store is off. Some(true): it changed and was saved. Some(false): unchanged,
/// or the save failed (logged; the record is put back).
pub fn set_character_user_data(image: &[u8]) -> Option<bool> {
    let m = current_store()?;
    // It edits the profile object, which another change may be working on a copy of.
    let _turn = or_go_on(crate::vendor::save_turn(), "character user data");
    let mut s = m.lock().ok()?;
    if s.chr().character_user_data.as_deref() == Some(image) {
        return Some(false);
    }
    let old = s.chr_mut().character_user_data.replace(image.to_vec());
    if let Err(e) = s.save(&format!("character user data ({} B)", image.len())) {
        tracing::warn!("      ⛔ player store: character user data not saved: {e:#}");
        s.chr_mut().character_user_data = old;
        return Some(false);
    }
    let c = s.chr_mut();
    if let Some(o) = c.profile_object.as_mut() {
        if crate::character_user_data::apply(o, image) {
            c.profile_stale = true;
        }
    }
    Some(true)
}

/// The account user data the current player's record keeps (None: the store is off, or none yet).
pub fn account_user_data() -> Option<Vec<u8>> {
    view(|s| s.record.account.account_user_data.clone()).flatten()
}

/// Read from the store: None when it is off (the caller serves the knobs as before).
///
/// Stream O3: the current player's record (`players::current`; the responder's own otherwise).
pub fn view<T>(f: impl FnOnce(&Store) -> T) -> Option<T> {
    current_store().and_then(|m| m.lock().ok().map(|s| f(&s)))
}

fn with(what: &str, f: impl FnOnce(&mut Store) -> anyhow::Result<Vec<String>>) {
    let Some(m) = current_store() else { return };
    let Ok(mut s) = m.lock() else { return };
    match f(&mut s) {
        Ok(events) => events.iter().for_each(|e| tracing::warn!("      💾 {what}: {e}")),
        Err(e) => tracing::warn!("      ⛔ player store ({what}): {e:#}"),
    }
}

/// The unlock flag the level-15 subclasses (Bladedancer, Defender, Sunsinger) read; without it they
/// refuse with "Requires level 15" at any level (docs/UNLOCK-FLAGS.md).
const LEVEL_15_SUBCLASS_FLAG: u16 = 2480;

/// `flags` with [`LEVEL_15_SUBCLASS_FLAG`] set exactly when `level` is 15 or more.
fn with_subclass_flag(mut flags: Vec<u16>, level: u32) -> Vec<u16> {
    flags.retain(|&f| f != LEVEL_15_SUBCLASS_FLAG);
    if level >= 15 {
        flags.push(LEVEL_15_SUBCLASS_FLAG);
    }
    flags
}

/// The unlock flag of character level 40: the last step of `character_level` in the client's progressions sets it. What asks for
/// level 40 reads it: the Elders' Sigil and the Trials Passage at their vendors, and the launch rules of the Trials, the Iron
/// Banner and King of the Mountain (docs/UNLOCK-FLAGS.md). The served list names it for everybody.
const LEVEL_40_FLAG: u16 = 2566;

/// `flags` without [`LEVEL_40_FLAG`] for a Guardian known to be below level 40.
fn without_level_40(mut flags: Vec<u16>, level: Option<u32>) -> Vec<u16> {
    flags.retain(|&f| f != LEVEL_40_FLAG || level.is_none_or(|l| l >= 40));
    flags
}

/// `flags` and what joined `D1_UNLOCK_FLAGS` (`now`) since the store was seeded from it (`seeded`): a Guardian made before the raids'
/// 1761 had no raids in its Director. A flag of the old list that the account no longer has was taken away, and stays so.
fn with_later_flags(mut flags: Vec<u16>, seeded: Option<&str>, now: Option<&str>) -> Vec<u16> {
    let list = |spec: Option<&str>| spec.and_then(parse_unlock_flags);
    let (Some(seeded), Some(now)) = (list(seeded), list(now)) else { return flags };
    for f in now {
        if !seeded.contains(&f) && !flags.contains(&f) && flags.len() < crate::frontier::LIST_MAX - 1 { // one place for with_subclass_flag
            flags.push(f);
        }
    }
    flags
}

/// The flag the Trotting Dance sets when it is acquired. Every list had it until 0.1.48, as a number of build 01.29 (there the flag
/// that is 6029 here, `d1_bap::UNLOCK_FLAGS_56578`), and the Emote Collection gave everybody the dance for it.
const TROTTING_DANCE: u16 = 6018;

/// The account's own unlock flags: the store's list with what joined `D1_UNLOCK_FLAGS` since it was seeded.
fn fixed_unlocks(s: &Store) -> Option<Vec<u16>> {
    let mut list = s.record.account.unlock_flags.clone()?;
    list.retain(|f| *f != TROTTING_DANCE);
    Some(with_later_flags(list, s.record.seeded_from.get("D1_UNLOCK_FLAGS").map(String::as_str), std::env::var("D1_UNLOCK_FLAGS").ok().as_deref()))
}

/// The served unlock-flag spec: the store's list with what joined `D1_UNLOCK_FLAGS` since it was seeded, or `D1_UNLOCK_FLAGS`.
/// With `D1_SUBCLASS_LEVELS` the store's list carries the level-15 subclass flag by the Guardian's level. The flag of level 40 is
/// left out below it.
pub fn unlock_flag_spec() -> Option<String> {
    let served = |s: &Store| {
        let list = without_level_40(fixed_unlocks(s)?, known_level(s));
        let list = match store_level(s).filter(|_| subclass_levels()) {
            Some(level) => with_subclass_flag(list, level),
            None => list,
        };
        let named = std::env::var("D1_UNLOCK_FLAGS").ok().and_then(|v| parse_unlock_flags(&v)).unwrap_or_default();
        Some(crate::frontier::serve_flags(s, crate::investment::trials::with_weekend(list, &named)))
    };
    match view(served) {
        Some(list) => list.map(|l| l.iter().map(u16::to_string).collect::<Vec<_>>().join(",")).filter(|s| !s.is_empty()),
        None => std::env::var("D1_UNLOCK_FLAGS").ok().filter(|v| !v.is_empty()),
    }
}

/// Write a created Guardian's look (`d1_bap::character_lifecycle::CreateCharacterRequest::look_image`)
/// into a decoded peer view or profile object at `LOOK_AT`. Returns false (and leaves it) when the
/// object is too short. Everything past the look stays: the customization's f10 (the profile's
/// last-orbited destination) and f11 (the wear-helmet field).
pub fn write_look(object: &mut [u8], look: &[u8; d1_bap::character_lifecycle::LOOK_BYTES]) -> bool {
    use d1_bap::character_lifecycle::{LOOK_AT, LOOK_BYTES};
    match object.get_mut(LOOK_AT..LOOK_AT + LOOK_BYTES) {
        Some(at) => {
            at.copy_from_slice(look);
            true
        }
        None => false,
    }
}

/// A created Guardian's profile gets the factions' (at zero) and the completion progressions (117 character level, 118, 124,
/// 249, 250: `progression::COMPLETION_PROGRESSIONS`), each with zero progress when absent; entries
/// already there are left as they are. The creation profile the store edits (the tutorial fixture,
/// 20764 B) has an empty progression table, and the 56578 client's XP collector (eboot+0x573950,
/// called after an activity) scans that table and crashes at eboot+0x573a73 when the ids are
/// missing; until this, a Guardian created and saved before its first post-game push kept the empty
/// table (VPS tester set 00b5, 11 Dec 2026). The values are not from a captured new character: zero
/// progress is the level-1 state (the client accepted these ids at XP 0 in that set's
/// activity-start profile push), and the ids are the ones the completion path reads.
pub fn seed_created_progressions(obj: &mut [u8]) -> String {
    use crate::progression::{ensure_progressions, layout, progressions, COMPLETION_PROGRESSIONS, FACTION_PROGRESSIONS};
    if obj.len() != layout::OBJECT_BYTES {
        return format!("⛔ created profile: completion progressions not added (the object is {} bytes, not {})", obj.len(), layout::OBJECT_BYTES);
    }
    let before = progressions(obj).len();
    match ensure_progressions(obj, &COMPLETION_PROGRESSIONS).and_then(|()| ensure_progressions(obj, &FACTION_PROGRESSIONS)) {
        Ok(()) => {
            let after = progressions(obj).len();
            if after > before {
                format!("created profile: {} completion and faction progression(s) added ({before} -> {after})", after - before)
            } else {
                format!("created profile: the completion and faction progressions were already there ({after})")
            }
        }
        Err(e) => format!("⛔ created profile: completion progressions not added ({e:#})"),
    }
}

/// The peer view (`0x808017FD`): the family-0 type-1 roster card.
const PEER_VIEW_TAG: &str = "0x808017FD";

/// The buckets a created Guardian's class kit replaces: helmet, gauntlets, chest, legs, class item,
/// Ghost and the emblem. Weapons stay out (a new Guardian has none until the Khvostov), and so do the
/// ship, vehicle and horn the content list also names: the live A Guardian Rises capture's grant for a
/// brand-new Warlock has none of them ([`buckets_empty_at_creation`]). The emblem (829) is in that
/// grant; that retail EQUIPPED it at creation is inferred (a Guardian always shows one emblem), not captured.
const CLASS_KIT_BUCKETS: [u8; 7] = [0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0E, EMBLEM_BUCKET];
const SHADER_BUCKET: u8 = 0x1B;
const EMOTE_BUCKET: u8 = 0x1C;
const HORN_BUCKET: u8 = 0x1E;
/// The kit's pieces the seed has nothing to swap for, given as new items: the Point emote (equipped,
/// inferred as the emblem's is) and the Default Shader (held: its slot is still padlocked).
const CLASS_KIT_NEW: [u8; 2] = [EMOTE_BUCKET, SHADER_BUCKET];

/// The buckets a new Guardian holds nothing of the seed's in (the tutorial fixture is a later save's: a
/// Legendary Sparrow, an artifact, a horn): every slot the game's own creation record
/// ([`creation_profile_flags`]) leaves padlocked, and the horn, which no padlock is known for but
/// neither the record nor the live grant gives. Weapons are not listed: the created fixtures hold none.
/// Empty without a record.
fn buckets_empty_at_creation(class: u8, race: u8) -> Vec<u8> {
    let open = creation_profile_flags(class, race);
    if open.is_empty() {
        return Vec::new();
    }
    WEAPON_BUCKETS.into_iter()
        .filter(|b| !(0x02..=0x04).contains(b))
        .filter(|&b| crate::vendors::purchase::weapon_slot_sub(b).is_some_and(|(sub, _)| !open.contains(&(sub, 2))))
        .chain([HORN_BUCKET])
        .collect()
}
/// The starting subclass per class, by content index (56578 item index; the archived manifest names
/// them): Titan Striker 710, Hunter Gunslinger 709, Warlock Voidwalker 713.
const STARTING_SUBCLASS: [u16; 3] = [710, 709, 713];
/// The second subclass a created Guardian holds (locked until level 15), per class: the live A
/// Guardian Rises capture's new Warlock was granted Sunsinger 712 beside Voidwalker 713 (bucket 0x06's
/// second slot). Titan Defender 711 and Hunter Bladedancer 708 by the same pairing (inferred; no
/// capture of their creation).
const SECOND_SUBCLASS: [u16; 3] = [711, 708, 712];

/// Put a second subclass into a decoded profile: a copy of bucket 0x06's first held slot (content
/// and instance replaced) in the bucket's first empty slot. Returns the instance it copied from, so
/// its item element can be copied too; None when the bucket has no held slot or no empty one.
pub fn add_second_subclass(profile: &mut [u8], content: u16, instance: u64) -> Option<u64> {
    let info = crate::store::bucket(SUBCLASS_BUCKET).filter(|i| i.scope == 0)?;
    let slot = |s: u16| crate::store::PROFILE_SLOTS + 32 * s as usize;
    let range = info.first..info.first + info.count;
    let held = range.clone().find(|&s| {
        profile.get(slot(s)..slot(s) + 16).is_some_and(|e| u16::from_le_bytes([e[0], e[1]]) != 0xFFFF && e[8..16] != [0; 8])
    })?;
    if range.clone().any(|s| profile.get(slot(s)..slot(s) + 2).is_some_and(|e| u16::from_le_bytes([e[0], e[1]]) == content)) {
        return None;
    }
    let empty = range.clone().find(|&s| profile.get(slot(s)..slot(s) + 2).is_some_and(|e| u16::from_le_bytes([e[0], e[1]]) == 0xFFFF))?;
    let src: [u8; 32] = profile[slot(held)..slot(held) + 32].try_into().ok()?;
    let from = u64::from_le_bytes(src[8..16].try_into().unwrap());
    let dst = &mut profile[slot(empty)..slot(empty) + 32];
    dst.copy_from_slice(&src);
    dst[0..2].copy_from_slice(&content.to_le_bytes());
    dst[8..16].copy_from_slice(&instance.to_le_bytes());
    Some(from)
}
/// The element of a subclass given later ([`crate::rewards::mission_items::midway_due`]): `held`'s with its own
/// content and instance, then its own grid, XP 0 and its first nodes, as creation makes the second one's.
pub(crate) fn given_subclass_element(oracle: &str, held: &[u8], content: u16, instance: u64, levels: bool) -> anyhow::Result<Vec<u8>> {
    use crate::investment::snapshot::element as el;
    let grid = subclass_grid(content).ok_or_else(|| anyhow::anyhow!("subclass {content} has no talent grid"))?;
    let mut item = crate::vendor::decode_object(oracle, "0x80801732", held, "given-subclass")?;
    anyhow::ensure!(item.len() == el::BYTES && set_item_content(&mut item, content), "the decoded item has the wrong size");
    item[0..8].copy_from_slice(&instance.to_le_bytes());
    item[el::XP..el::XP + 12].fill(0); // the progress, and what of it is today's and this week's
    let wire = crate::vendor::encode(oracle, "0x80801732", &item, &crate::vendor::unique_name("given-subclass"))?.0;
    let fresh = crate::rewards::item_instance::fresh_subclass(&wire)?;
    // Without D1_SUBCLASS_LEVELS nothing unlocks the other nodes, so it gets the default ones.
    if levels { Ok(fresh) } else { Ok(regrid_subclass_with(&fresh, &[], grid, false)?.0) }
}

/// A created Guardian's subclass element: its own `grid`, and with `levels` (`D1_SUBCLASS_LEVELS`) XP 0 and only the
/// nodes the game's data opens by themselves. That part needs no other program: when the talent tool could not run,
/// a level 1 Guardian kept the seed's lit nodes, grenade, melee and a charged Super (28 Dec 2026, native). Without
/// `levels`, the talent tool's default nodes.
fn created_subclass(element: &[u8], grid: u16, levels: bool) -> anyhow::Result<Vec<u8>> {
    if levels {
        return crate::rewards::item_instance::fresh_subclass(element);
    }
    Ok(subclass_rebuild(element, &[], Some(grid))?.0)
}

/// A decoded peer view with the ability rows and perks of its subclass `element`, by the live rebuild's code
/// ([`rebuild_equipped_perks_and_queue_push`]); the weapons' perks stay. The talent tool when that fails.
fn subclass_onto_card(loader: &dyn crate::perks::GridLoader, element: &[u8], peer_obj: &[u8]) -> anyhow::Result<Vec<u8>> {
    use crate::perks::{NativePerkSpecs, SlotInput};
    let native = || -> anyhow::Result<Vec<u8>> {
        let e = d1_rsat::decode(ITEM_ELEMENT_TAG, element)?.object;
        let subclass = grid_input(&e).ok_or_else(|| anyhow::anyhow!("the subclass element is {} bytes", e.len()))?;
        let weapon = |i: usize| match peer_obj.get(PEER_EQUIP_AT + PEER_EQUIP_STRIDE * i + 8..PEER_EQUIP_AT + PEER_EQUIP_STRIDE * i + 10) {
            Some([0xFF, 0xFF]) => SlotInput::Empty,
            _ => SlotInput::Failed, // left as it is
        };
        let specs = NativePerkSpecs { subclass: SlotInput::Ready(subclass), primary: weapon(6), special: weapon(7), heavy: weapon(8), armor: Vec::new() };
        let mut peer = peer_obj.to_vec();
        apply_derived_perks(&crate::perks::derive_native(&specs, loader, false)?, &specs, &mut peer, None)?;
        Ok(peer)
    };
    native().or_else(|e| {
        tracing::warn!("      ⚠ created look: the card's abilities were not derived ({e:#}); trying the talent tool");
        subclass_abilities_for(element, peer_obj)
    })
}

/// An item [`drop_other_class_items`] took out of a profile: instance, content index, the bucket,
/// and the class the item is locked to.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct DroppedItem {
    pub instance: u64,
    pub content: u16,
    pub bucket: u8,
    pub item_class: u8,
}

/// The class a subclass is locked to (the manifest's classType, `subclass-grid.tsv`); None for a
/// content that is not a listed subclass.
pub fn subclass_class(content: u16) -> Option<u8> {
    subclass_table().get(&content).map(|&(_, class)| class)
}

/// The Guardian's class (0 Titan, 1 Hunter, 2 Warlock) for the item rules: `D1_CHARACTER_CLASS` when it
/// names one, else the class of the EQUIPPED subclass in the decoded profile, else the class in the
/// profile's look (only a created look writes that byte, so on a seeded store it can be the
/// fixture's). None when none of them says. Without it every Guardian was a Titan to the Cryptarch, to
/// the equip rule for class gear and to activity rewards (#1093).
pub fn guardian_class(profile: Option<&[u8]>) -> Option<u8> {
    let named = std::env::var("D1_CHARACTER_CLASS").ok().and_then(|v| v.trim().parse::<u8>().ok()).filter(|c| *c < 3);
    named.or_else(|| profile.and_then(|p| equipped_subclass_class(p).or_else(|| profile_class(p))))
}

/// The class of the subclass in equipped entry 0; None when it is empty or not a known subclass.
fn equipped_subclass_class(profile: &[u8]) -> Option<u8> {
    let worn = u64::from_le_bytes(profile.get(layout::EQUIPPED..layout::EQUIPPED + 8)?.try_into().ok()?);
    if worn == 0 {
        return None;
    }
    (0..340usize).find_map(|s| {
        let e = crate::store::PROFILE_SLOTS + 32 * s;
        let x = profile.get(e..e + 16)?;
        (u64::from_le_bytes(x[8..16].try_into().ok()?) == worn).then(|| u16::from_le_bytes([x[0], x[1]]))
    }).and_then(subclass_class)
}

/// The class an armour piece or class item is locked to (0 Titan, 1 Hunter, 2 Warlock); None for an
/// item of any class or one the table does not know.
fn gear_class(content: u16) -> Option<u8> {
    crate::tables::tables().items.get(&content).map(|r| r.class).filter(|c| *c < 3)
}

/// Take every item locked to another class out of the given character buckets of a decoded profile:
/// the slot is emptied the way a dismantle empties it and any equipped entry naming the instance is
/// cleared. `class_of(bucket, content)` is an item's class (None: not class-locked, kept). Returns
/// what was taken.
pub fn drop_other_class_items(profile: &mut [u8], class: u8, buckets: &[u8], class_of: impl Fn(u8, u16) -> Option<u8>) -> Vec<DroppedItem> {
    let mut dropped = Vec::new();
    for &b in buckets {
        let Some(info) = crate::store::bucket(b).filter(|i| i.scope == 0) else { continue };
        for slot in info.first..info.first + info.count {
            let e = crate::store::PROFILE_SLOTS + 32 * slot as usize;
            let Some(entry) = profile.get(e..e + 0x14) else { break };
            let content = u16::from_le_bytes([entry[0], entry[1]]);
            let instance = u64::from_le_bytes(entry[8..16].try_into().unwrap());
            if content == 0xFFFF {
                continue;
            }
            let Some(item_class) = class_of(b, content).filter(|c| *c != class) else { continue };
            profile[e..e + 2].copy_from_slice(&[0xFF, 0xFF]);
            profile[e + 8..e + 16].fill(0);
            profile[e + 0x10..e + 0x14].fill(0);
            if instance != 0 {
                for i in 0..20 {
                    let at = layout::EQUIPPED + 8 * i;
                    if profile.get(at..at + 8).is_some_and(|x| u64::from_le_bytes(x.try_into().unwrap()) == instance) {
                        profile[at..at + 8].fill(0);
                    }
                }
            }
            dropped.push(DroppedItem { instance, content, bucket: b, item_class });
        }
    }
    dropped
}

/// [`drop_other_class_items`] on the subclass bucket (0x06) by [`subclass_class`].
pub fn drop_other_class_subclasses(profile: &mut [u8], class: u8) -> Vec<DroppedItem> {
    drop_other_class_items(profile, class, &[SUBCLASS_BUCKET], |_, c| subclass_class(c))
}

/// [`drop_other_class_items`] on the helmet, gauntlets, chest, legs and class item buckets by the
/// item table's class. A bucket whose equipped piece is another class's and which holds no piece of
/// the class (or of any class) to put in its place is left as it is, so no equipped slot is emptied;
/// those buckets are returned for the caller to log.
pub fn drop_other_class_armour(profile: &mut [u8], class: u8) -> (Vec<DroppedItem>, Vec<u8>) {
    let mut keep = Vec::new();
    let mut take = Vec::new();
    for b in [0x07u8, 0x08, 0x09, 0x0A, 0x0B] {
        let Some(info) = crate::store::bucket(b).filter(|i| i.scope == 0) else { continue };
        let at = crate::vendor::equipped_index(b).map(|i| layout::EQUIPPED + 8 * i);
        let worn = at.and_then(|a| profile.get(a..a + 8)).map(|x| u64::from_le_bytes(x.try_into().unwrap())).unwrap_or(0);
        let (mut worn_foreign, mut replacement) = (false, false);
        for slot in info.first..info.first + info.count {
            let e = crate::store::PROFILE_SLOTS + 32 * slot as usize;
            let Some(x) = profile.get(e..e + 16) else { break };
            let content = u16::from_le_bytes([x[0], x[1]]);
            if content == 0xFFFF || crate::content::is_engram(content) {
                continue;
            }
            let foreign = gear_class(content).is_some_and(|c| c != class);
            if foreign && worn != 0 && u64::from_le_bytes(x[8..16].try_into().unwrap()) == worn {
                worn_foreign = true;
            } else if !foreign && u64::from_le_bytes(x[8..16].try_into().unwrap()) != 0 {
                replacement = true;
            }
        }
        if worn_foreign && !replacement {
            keep.push(b);
        } else {
            take.push(b);
        }
    }
    (drop_other_class_items(profile, class, &take, |_, c| gear_class(c)), keep)
}

/// What the sign-on repair decided about a profile's subclass bucket.
#[derive(Debug, PartialEq, Eq)]
pub enum SubclassRepair {
    /// Nothing of another class is held.
    Clean,
    /// Another class's subclass is held but the class is not certain: nothing was changed. The line
    /// is for the log.
    Uncertain(String),
    /// The class's unequipped other-class subclasses were removed.
    Dropped(u8, Vec<DroppedItem>),
}

fn class_name(class: Option<u8>) -> &'static str {
    match class {
        Some(0) => "Titan",
        Some(1) => "Hunter",
        Some(2) => "Warlock",
        _ => "unknown",
    }
}

/// The sign-on repair of bucket 0x06. It acts only when the class is corroborated: the record's class
/// byte is 0-2, the EQUIPPED subclass is that class's, and no equipped class-locked armour piece
/// (buckets 0x07-0x0B) is another class's. Then, and only then, the held subclasses of another class
/// are removed (they are never equipped: the equipped one is the class's). In every other case the
/// profile is left exactly as it is: the record's class byte is only written by a created look, so on
/// an older or seeded store it can be the fixture's.
pub fn repair_foreign_subclasses(profile: &mut [u8]) -> SubclassRepair {
    let Some(info) = crate::store::bucket(SUBCLASS_BUCKET).filter(|i| i.scope == 0) else { return SubclassRepair::Clean };
    let content_at = |profile: &[u8], instance: u64| -> Option<u16> {
        (instance != 0).then_some(())?;
        (0..340usize).find_map(|s| {
            let e = crate::store::PROFILE_SLOTS + 32 * s;
            let x = profile.get(e..e + 16)?;
            (u64::from_le_bytes(x[8..16].try_into().ok()?) == instance).then(|| u16::from_le_bytes([x[0], x[1]]))
        })
    };
    let worn = |profile: &[u8], index: usize| -> u64 {
        let at = layout::EQUIPPED + 8 * index;
        profile.get(at..at + 8).map(|x| u64::from_le_bytes(x.try_into().unwrap())).unwrap_or(0)
    };
    let record = profile_class(profile);
    let held: Vec<u8> = (info.first..info.first + info.count).filter_map(|s| {
        let e = crate::store::PROFILE_SLOTS + 32 * s as usize;
        let x = profile.get(e..e + 2)?;
        subclass_class(u16::from_le_bytes([x[0], x[1]]))
    }).collect();
    if held.iter().all(|c| Some(*c) == record) || (record.is_none() && held.windows(2).all(|w| w[0] == w[1])) {
        return SubclassRepair::Clean;
    }
    let equipped_class = content_at(profile, worn(profile, 0)).and_then(subclass_class);
    let uncertain = |why: String| SubclassRepair::Uncertain(format!("sign-on repair: class not certain ({why}): left alone"));
    let Some(class) = record else {
        return uncertain(format!("record says {}, equipped subclass is {}'s", class_name(record), class_name(equipped_class)));
    };
    if equipped_class != Some(class) {
        return uncertain(format!("record says {}, equipped subclass is {}'s", class_name(record), class_name(equipped_class)));
    }
    for index in 1..=5usize {
        if let Some(g) = content_at(profile, worn(profile, index)).and_then(gear_class).filter(|g| *g != class) {
            return uncertain(format!("record says {}, equipped armour in entry {index} is {}'s", class_name(record), class_name(Some(g))));
        }
    }
    SubclassRepair::Dropped(class, drop_other_class_subclasses(profile, class))
}

/// Remove stored item elements by instance (what a drop leaves behind).
pub fn remove_stored_items(instances: &[u64]) {
    with("class repair", |s| {
        for i in instances {
            s.remove_item(*i);
        }
        Ok(vec![format!("{} stored item element(s) of removed instances dropped", instances.len())])
    });
}

/// After items were dropped from `bucket`: if equipped entry `index` is empty and the bucket holds
/// an instance, equip one (content `prefer` first, else the first held). Returns `(instance, content)`.
pub fn reequip_bucket(profile: &mut [u8], bucket: u8, index: usize, prefer: Option<u16>) -> Option<(u64, u16)> {
    let at = layout::EQUIPPED + 8 * index;
    if profile.get(at..at + 8)? != [0u8; 8] {
        return None;
    }
    let info = crate::store::bucket(bucket).filter(|i| i.scope == 0)?;
    let held: Vec<(u64, u16)> = (info.first..info.first + info.count).filter_map(|s| {
        let e = crate::store::PROFILE_SLOTS + 32 * s as usize;
        let x = profile.get(e..e + 16)?;
        let content = u16::from_le_bytes([x[0], x[1]]);
        let instance = u64::from_le_bytes(x[8..16].try_into().ok()?);
        (content != 0xFFFF && instance != 0 && !crate::content::is_engram(content)).then_some((instance, content))
    }).collect();
    let pick = prefer.and_then(|p| held.iter().copied().find(|h| h.1 == p)).or_else(|| held.first().copied())?;
    profile[at..at + 8].copy_from_slice(&pick.0.to_le_bytes());
    Some(pick)
}

/// The class a decoded profile (or peer view) carries in its look (`LOOK_AT + 2`); None when it is
/// too short or not one of the three classes.
pub fn profile_class(profile: &[u8]) -> Option<u8> {
    profile.get(d1_bap::character_lifecycle::LOOK_AT + 2).copied().filter(|c| *c < 3)
}

const SUBCLASS_BUCKET: u8 = 0x06;
/// An item element's content index (`0x80801732` `+0x24`, as vendor.rs writes it).
const ITEM_CONTENT: usize = 0x24;

/// `(bucket, content)` a created Guardian of `class` starts with: `D1_STARTING_KIT`'s entries for
/// [`CLASS_KIT_BUCKETS`] and the class's starting subclass. Empty when the knob is unset. The
/// content's first default-gear list (`D1_STARTING_KIT=content`) is the classic starter gear:
/// Lightmail and the Mark of the Risen (Titan), Prototype 0.9 and the Makeshift Scarf (Hunter),
/// and the Generalist Shell.
pub fn class_kit(class: u8) -> Vec<(u8, u16)> {
    let kit = crate::character_create::kit_from_env();
    let Some(items) = kit.get(&class) else { return Vec::new() };
    let mut wants: Vec<(u8, u16)> = items.iter().copied().filter(|(b, _)| CLASS_KIT_BUCKETS.contains(b)).collect();
    if let Some(&sub) = STARTING_SUBCLASS.get(class as usize) {
        wants.push((SUBCLASS_BUCKET, sub));
    }
    wants
}

/// `(bucket, content)` a created Guardian of `class` is given as new items: `D1_STARTING_KIT`'s entries for [`CLASS_KIT_NEW`].
fn class_kit_new(class: u8) -> Vec<(u8, u16)> {
    crate::character_create::kit_from_env().remove(&class).unwrap_or_default().into_iter().filter(|(b, _)| CLASS_KIT_NEW.contains(b)).collect()
}

/// The peer view's (`0x808017FD`) equipment entries: 20 of 64 bytes from `+0x218` (the select
/// card's `+0x250`, moved with the stats block). Entry `+0x00` is the item instance, `+0x08` the
/// content index (`0xFFFF` = empty) and `+0x0C` the art-arrangement index that picks the model.
const PEER_EQUIP_AT: usize = 0x218;
const PEER_EQUIP_STRIDE: usize = 0x40;
const PEER_EQUIP_SLOTS: usize = 20;

/// `(content index, class)` -> `(art arrangement, equipped-array ordinal)`, from the generated
/// `item-art-arrangement.tsv` (`d1-oracle art-arrangement`): the arrangement is class-correct and
/// the ordinal is the entry the client reads the item from. `0xFF` = the item has no entry.
fn art_row(content: u16, class: u8) -> Option<(u16, u8)> {
    static TABLE: OnceLock<std::collections::HashMap<(u16, u8), (u16, u8)>> = OnceLock::new();
    TABLE.get_or_init(|| {
        include_str!("../../../../fixtures/56578/items/item-art-arrangement.tsv")
            .lines()
            .filter(|l| !l.starts_with('#') && !l.starts_with("content_index"))
            .filter_map(|l| {
                let f: Vec<&str> = l.split('\t').collect();
                Some(((f.first()?.parse().ok()?, f.get(3)?.parse().ok()?), (f.get(4)?.parse().ok()?, f.get(5)?.parse().ok()?)))
            })
            .collect()
    })
    .get(&(content, class))
    .copied()
}

/// How long the 501's answer waits (the later push corrects the card if this runs out) for the created look and kit to be on the stored cards.
const CREATED_CARDS_WAIT: std::time::Duration = std::time::Duration::from_secs(4);

/// With `D1_STARTING_KIT` set, the armour, class item, Ghost and emblem entries of a created card
/// (`CLASS_KIT_BUCKETS`' equipped entries) that the class kit did not write are emptied (instance 0,
/// index `0xFFFF`, as the client reads an empty entry) when they hold anything, so the tutorial seed's
/// gear is never served. Weapons and the subclass are never blanked (the client's tolerance of an
/// empty one is not known). A class with no kit leaves the card as it was and logs. Returns how many
/// entries were blanked; 0 when the kit is not in use.
pub fn blank_unkitted_card_gear(card: &mut [u8], class: u8, wants: &[(u8, u16)]) -> usize {
    if crate::character_create::kit_from_env().is_empty() {
        return 0;
    }
    if wants.is_empty() {
        tracing::warn!("      ⛔ created look: class {class} has no kit; the card keeps the seed's gear");
        return 0;
    }
    let landed: Vec<usize> = wants.iter().filter_map(|&(_, c)| art_row(c, class))
        .map(|(_, o)| o as usize).filter(|&o| o < PEER_EQUIP_SLOTS).collect();
    let blankable: Vec<usize> = CLASS_KIT_BUCKETS.iter().filter_map(|&b| crate::vendor::equipped_index(b)).collect();
    blank_card_entries_except(card, &landed, &blankable)
}

/// Empty a created card's entries for `buckets` ([`buckets_empty_at_creation`]); returns how many held an item.
fn blank_card_buckets(card: &mut [u8], buckets: &[u8]) -> usize {
    let entries: Vec<usize> = buckets.iter().filter_map(|&b| crate::vendor::equipped_index(b)).collect();
    blank_card_entries_except(card, &[], &entries)
}

/// Empty each equipment entry in `only` that is not in `keep` and holds an item; returns how many.
fn blank_card_entries_except(card: &mut [u8], keep: &[usize], only: &[usize]) -> usize {
    let mut n = 0;
    for &ordinal in only.iter().filter(|o| !keep.contains(o) && **o < PEER_EQUIP_SLOTS) {
        let at = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * ordinal;
        let Some(e) = card.get_mut(at..at + PEER_EQUIP_STRIDE) else { break };
        if u16::from_le_bytes([e[8], e[9]]) != 0xFFFF {
            e[0..8].fill(0);
            e[8..10].copy_from_slice(&0xFFFFu16.to_le_bytes());
            if ordinal == VEHICLE_ENTRY {
                e[0x0A..0x0C].fill(0xFF); // 0 is the Ghost, not "none" ([`keep_vehicle_without_object`])
            }
            n += 1;
        }
    }
    n
}

/// Put the class's starting gear on a decoded peer view's equipment, as [`apply_kit_to_profile`]
/// does on the profile: each `(bucket, content)` goes into the entry the item's own definition
/// names (its equipped-array ordinal), keeping that entry's instance, and takes the class-correct
/// art arrangement. An entry the served card leaves empty stays empty. Without this the card kept
/// the tutorial Titan's armour and Striker, and that card is what builds the Guardian in the world
/// (run: a created Hunter showed Hunter in the inventory and played as the Titan). Returns one event
/// line per item.
pub fn apply_kit_to_card(card: &mut [u8], class: u8, wants: &[(u8, u16)]) -> Vec<String> {
    let mut events = Vec::new();
    for &(_, content) in wants {
        let Some((arrangement, ordinal)) = art_row(content, class) else {
            events.push(format!("card gear: content {content} has no art-arrangement row for class {class}; left as it was"));
            continue;
        };
        if ordinal as usize >= PEER_EQUIP_SLOTS {
            events.push(format!("card gear: content {content} names no equipment entry (ordinal {ordinal}); left as it was"));
            continue;
        }
        let at = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * ordinal as usize;
        let Some(entry) = card.get_mut(at..at + PEER_EQUIP_STRIDE) else {
            events.push("⛔ card gear: the peer view is too short; gear not written".into());
            return events;
        };
        let was = u16::from_le_bytes([entry[8], entry[9]]);
        if was == 0xFFFF {
            events.push(format!("card gear: entry {ordinal} is empty on the served card; content {content} not added"));
            continue;
        }
        entry[8..10].copy_from_slice(&content.to_le_bytes());
        entry[0x0C..0x0E].copy_from_slice(&arrangement.to_le_bytes());
        // The new item's own colours, not the replaced one's.
        if let Some(dyes) = fixture_default_dyes(content) {
            write_entry_dyes(entry, &dyes);
        }
        events.push(format!("card gear: entry {ordinal} {was} -> {content} (arrangement {arrangement})"));
    }
    events
}

/// Put each `(bucket, content)` into the first occupied slot of that character bucket in a decoded
/// profile object, keeping its instance. Returns `(instance, content, bucket)` for each changed
/// instanced slot; an empty bucket is left empty (the served set has nothing equipped there).
pub fn apply_kit_to_profile(profile: &mut [u8], wants: &[(u8, u16)]) -> Vec<(u64, u16, u8)> {
    let mut changed = Vec::new();
    for &(b, content) in wants {
        let Some(info) = crate::store::bucket(b).filter(|i| i.scope == 0) else { continue };
        for slot in info.first..info.first + info.count {
            let e = crate::store::PROFILE_SLOTS + 32 * slot as usize;
            let Some(entry) = profile.get_mut(e..e + 16) else { break };
            if u16::from_le_bytes([entry[0], entry[1]]) == 0xFFFF {
                continue;
            }
            entry[0..2].copy_from_slice(&content.to_le_bytes());
            let instance = u64::from_le_bytes(entry[8..16].try_into().unwrap());
            if instance != 0 {
                changed.push((instance, content, b));
            }
            break;
        }
    }
    changed
}

/// ⭐ The profile flags a created Guardian starts with: build 56578's own creation record for its
/// class and race (investment globals `0x80A58001 +0xE8`, nine 176-byte records; exported by
/// tools/ps4_setup/d1-new-guardian-defaults.py, #338), the entries whose master-table storage is
/// profile field [11] (kind 3). All nine give subs 341, 673, 693, 706 and 826 = 2. Its kind-1
/// entries are account flags (D1_UNLOCK_FLAGS), not profile bytes. Empty when the record is absent.
pub fn creation_profile_flags(class: u8, race: u8) -> Vec<(u16, u8)> {
    static DOC: OnceLock<Value> = OnceLock::new();
    let doc = DOC.get_or_init(|| {
        serde_json::from_str(include_str!("../../../../fixtures/56578/characters/new-guardian-defaults.json")).unwrap_or(Value::Null)
    });
    let Some(rows) = doc.get("data").and_then(Value::as_array) else { return Vec::new() };
    let Some(row) = rows.iter().find(|r| r["character_class"].as_u64() == Some(class as u64) && r["race"].as_u64() == Some(race as u64)) else {
        return Vec::new();
    };
    row["flags"].as_array().map(|f| f.iter()
        .filter(|g| g["kind"].as_u64() == Some(3))
        .filter_map(|g| Some((u16::try_from(g["sub"].as_u64()?).ok()?, u8::try_from(g["value"].as_u64()?).ok()?)))
        .collect()).unwrap_or_default()
}

/// `D1_CREATION_FLAGS=content`: a created Guardian's completion record is its creation record's
/// ([`creation_profile_flags`]) instead of the served profile's (a later save's 94 completions,
/// Restoration's among them). Unset: the served record stays.
pub fn creation_flags_from_env(class: u8, race: u8) -> Option<Vec<(u16, u8)>> {
    match std::env::var("D1_CREATION_FLAGS").ok().as_deref() {
        Some("content") => Some(creation_profile_flags(class, race)),
        _ => None,
    }
}

/// Replace a decoded profile's completion record (field [11], `layout::COMPLETIONS`) with exactly
/// `flags`. False (and nothing written) when the object is too short or a sub is out of range.
pub fn write_completion_record(profile: &mut [u8], flags: &[(u16, u8)]) -> bool {
    let Some(record) = profile.get_mut(layout::COMPLETIONS..layout::COMPLETIONS + layout::COMPLETION_BYTES) else { return false };
    if flags.iter().any(|&(sub, _)| sub as usize >= layout::COMPLETION_BYTES) {
        return false;
    }
    record.fill(0);
    for &(sub, value) in flags {
        record[sub as usize] = value;
    }
    true
}

/// `D1_ITEMS_MATCH_PROFILE`: unset, empty or anything but "0" is on.
pub fn items_match_profile_enabled() -> bool {
    std::env::var("D1_ITEMS_MATCH_PROFILE").map(|v| v.trim() != "0").unwrap_or(true)
}

/// `D1_STARTER_ITEM_LEVEL`: give every gear item in a created Guardian's decoded profile
/// ([`crate::content::STARTER_GEAR_BUCKETS`]) item level `level` (`+0x18`) and curve offset 0
/// (`+0x20`). Each element comes from `new_items` (this creation's) or `stored`, else it is built
/// from the decoded `template`; the changed one is left in `new_items`. Returns one line per item
/// that could not be done, plus a count. `generation` is [`Store::begin_created`]'s: without one the
/// look edits an existing record, whose gear is not touched.
pub fn set_starter_item_level(
    generation: Option<u64>,
    profile: &[u8],
    level: i32,
    new_items: &mut Vec<(u64, Vec<u8>)>,
    stored: &BTreeMap<u64, Vec<u8>>,
    template: Option<&[u8]>,
    decode: impl Fn(&[u8]) -> anyhow::Result<Vec<u8>>,
    encode: impl Fn(&[u8]) -> anyhow::Result<Vec<u8>>,
) -> Vec<String> {
    use crate::investment::snapshot::element as el;
    let mut events = Vec::new();
    if generation.is_none() {
        return events;
    }
    let mut done = 0;
    for b in crate::content::STARTER_GEAR_BUCKETS {
        let Some(info) = crate::store::bucket(b).filter(|i| i.scope == 0) else { continue };
        for slot in info.first..info.first + info.count {
            let e = crate::store::PROFILE_SLOTS + 32 * slot as usize;
            let Some(entry) = profile.get(e..e + 16) else { break };
            let content = u16::from_le_bytes([entry[0], entry[1]]);
            let soid = u64::from_le_bytes(entry[8..16].try_into().unwrap());
            if content == 0xFFFF || soid == 0 {
                continue;
            }
            let at = new_items.iter().position(|i| i.0 == soid);
            let step = (|| -> anyhow::Result<Vec<u8>> {
                let mut item = match at.map(|i| &new_items[i].1).or_else(|| stored.get(&soid)) {
                    Some(wire) => decode(wire)?,
                    None => {
                        let mut item = template.ok_or_else(|| anyhow::anyhow!("no item element and no item template"))?.to_vec();
                        anyhow::ensure!(set_item_content(&mut item, content), "the item template is too short");
                        item[0..8].copy_from_slice(&soid.to_le_bytes());
                        item
                    }
                };
                anyhow::ensure!(item.len() >= el::CURVE_OFFSET + 2, "the decoded element is {} bytes", item.len());
                el::set_i32(&mut item, el::LEVEL, level);
                item[el::CURVE_OFFSET..el::CURVE_OFFSET + 2].copy_from_slice(&0i16.to_le_bytes());
                encode(&item)
            })();
            match (step, at) {
                (Ok(wire), Some(i)) => new_items[i].1 = wire,
                (Ok(wire), None) => new_items.push((soid, wire)),
                (Err(e), _) => {
                    events.push(format!("⛔ starter level: instance {soid:#x} (content {content}) kept ({e:#})"));
                    continue;
                }
            }
            done += 1;
        }
    }
    events.push(format!("starter level: {done} pieces of gear at item level {level}"));
    events
}

/// The item elements that must change so each instance in a decoded profile's item slots
/// (`layout::ITEM_SLOTS`: content u16 at +0, instance u64 at +8) has an element naming the slot's
/// content at +0x24 and its own instance at +0. `items` holds the stored (encoded) elements by
/// instance. Each entry is the instance, its new encoded element and what was done, or an error
/// for that instance alone.
pub fn items_matching_profile(
    object: &[u8],
    items: &BTreeMap<u64, Vec<u8>>,
    decode_item: impl Fn(&[u8]) -> anyhow::Result<Vec<u8>>,
    encode_item: impl Fn(&[u8]) -> anyhow::Result<Vec<u8>>,
    template: Option<&[u8]>,
) -> Vec<anyhow::Result<(u64, Vec<u8>, String)>> {
    let mut out = Vec::new();
    let mut seen = std::collections::BTreeSet::new();
    for slot in 0..layout::ITEM_SLOT_COUNT {
        let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * slot;
        let Some(entry) = object.get(e..e + 0x10) else { break };
        let content = u16::from_le_bytes([entry[0], entry[1]]);
        let soid = u64::from_le_bytes(entry[8..16].try_into().unwrap());
        if content == 0xFFFF || soid == 0 || !seen.insert(soid) {
            continue;
        }
        let step = (|| -> anyhow::Result<Option<(Vec<u8>, String)>> {
            match items.get(&soid) {
                Some(encoded) => {
                    let mut item = decode_item(encoded)?;
                    anyhow::ensure!(item.len() >= ITEM_CONTENT + 2, "the decoded element is {} bytes", item.len());
                    let had = u16::from_le_bytes([item[ITEM_CONTENT], item[ITEM_CONTENT + 1]]);
                    let id = u64::from_le_bytes(item[0..8].try_into().unwrap());
                    if had == content && id == soid {
                        use crate::investment::snapshot::element as el;
                        if item.len() == el::BYTES && crate::content::drop_light_enabled() && crate::rewards::mission_items::spindle_too_weak(content, el::i32_at(&item, el::LEVEL)) {
                            let light = crate::rewards::mission_items::given_light(content);
                            let level = crate::content::level_for_drop_light(light).ok_or_else(|| anyhow::anyhow!("no level for Light {light}"))?;
                            el::set_i32(&mut item, el::LEVEL, level);
                            item[el::CURVE_OFFSET..el::CURVE_OFFSET + 2].fill(0);
                            return Ok(Some((encode_item(&item)?, format!("the Black Spindle was under the Light it comes at: now {light}"))));
                        }
                        return Ok(None);
                    }
                    // The old element's grid and stats belong to the other item (possibly another
                    // bucket), so with a template the element is built fresh, as a purchase's is.
                    if let Some(t) = template {
                        let (_, encoded) = crate::vendor::item_sidecar(t, soid, content, &encode_item)?;
                        return Ok(Some((encoded, format!("its element named content {had} (instance {id:#x}); profile slot {slot} holds content {content}: built from the item template"))));
                    }
                    set_item_content(&mut item, content);
                    item[0..8].copy_from_slice(&soid.to_le_bytes());
                    Ok(Some((encode_item(&item)?, format!("its element named content {had} (instance {id:#x}); profile slot {slot} holds content {content}: content rewritten (no item template)"))))
                }
                None => {
                    let t = template.ok_or_else(|| anyhow::anyhow!("no item template (D1_VENDOR_ITEM_TEMPLATE) to build it from"))?;
                    let (_, encoded) = crate::vendor::item_sidecar(t, soid, content, &encode_item)?;
                    Ok(Some((encoded, format!("profile slot {slot} holds it (content {content}) but the store had no element: built from the item template"))))
                }
            }
        })();
        match step {
            Ok(Some((element, note))) => out.push(Ok((soid, element, note))),
            Ok(None) => {}
            Err(e) => out.push(Err(e.context(format!("instance {soid:#x} (profile slot {slot}, content {content}) kept")))),
        }
    }
    out
}

/// Set a decoded item element's content index. False when the object is too short.
pub fn set_item_content(item: &mut [u8], content: u16) -> bool {
    match item.get_mut(ITEM_CONTENT..ITEM_CONTENT + 2) {
        Some(at) => {
            at.copy_from_slice(&content.to_le_bytes());
            true
        }
        None => false,
    }
}

/// A new item of the class kit (the emblem, the emote, the Default Shader): a SOID minted from the store and its item element
/// (the item template as a purchase uses, `D1_VENDOR_ITEM_TEMPLATE`, with the SOID and content),
/// encoded with the client's codec. Nothing is minted unless the template is there.
fn new_kit_element(content: u16) -> anyhow::Result<(u64, Vec<u8>)> {
    let template = std::env::var_os("D1_VENDOR_ITEM_TEMPLATE").and_then(|p| std::fs::read(p).ok())
        .ok_or_else(|| anyhow::anyhow!("no item template (D1_VENDOR_ITEM_TEMPLATE) to build the element from"))?;
    let soid = current_store().and_then(|m| m.lock().ok().map(|mut s| s.mint_item_soid()))
        .ok_or_else(|| anyhow::anyhow!("no store to mint an instance from"))?;
    let oracle = crate::vendor::oracle_path();
    crate::vendor::item_sidecar(&template, soid, content, |item| Ok(crate::vendor::encode(&oracle, "0x80801732", item, &crate::vendor::unique_name("kit-item"))?.0))
}

/// `D1_CREATE_IF_NEW`: unset, empty and "0" are off (the rule of `D1_EMPTY_ROSTER`).
pub fn create_if_new_value(v: Option<&str>) -> bool {
    v.is_some_and(|v| !v.is_empty() && v != "0")
}

/// `D1_CREATE_IF_NEW` is on in this process.
pub fn create_if_new() -> bool {
    create_if_new_value(std::env::var("D1_CREATE_IF_NEW").ok().as_deref())
}

/// With `D1_CREATE_IF_NEW` on, a store open and a non-zero store key: whether creation is offered
/// (no character was created). None otherwise: the caller's own rule applies, as it always did.
pub fn offers_creation() -> Option<bool> {
    if !create_if_new() {
        return None;
    }
    let s = current_store()?.lock().unwrap_or_else(|e| e.into_inner());
    if s.character_soid() == 0 {
        return None; // a zero key cannot be the SOID a 501 returns; the knob needs D1_CHARACTER_SOID
    }
    Some(!s.any_created())
}

/// With `D1_CREATE_IF_NEW` on and a store open (non-zero key): the SOID the store will key a Guardian
/// made now by ([`Store::next_guardian`]), which the 501 must return so the store and the client agree.
/// None too when the account has as many as it may ([`guardians_allowed`]).
pub fn created_soid() -> Option<u64> {
    if !create_if_new() {
        return None;
    }
    let s = current_store()?.lock().unwrap_or_else(|e| e.into_inner());
    s.next_guardian().filter(|_| s.own != 0)
}

/// 504 `login_character`: the player picked the Guardian `soid`. True when it is another one than played before: its
/// record is served from now on, and nothing that waited for the one before goes to the game any more.
pub fn choose_guardian(soid: u64) -> bool {
    let Some(m) = current_store() else { return false };
    if m.lock().is_ok_and(|s| s.character_soid() == soid || !s.guardians().contains(&soid)) {
        return false;
    }
    // Changes under way are of the Guardian before; they end first.
    let _turn = or_go_on(crate::vendor::save_turn(), "a change of Guardian");
    let Ok(mut s) = m.lock() else { return false };
    if let Err(e) = s.choose(soid) {
        tracing::warn!("      ⛔ character select: {e:#}");
        return false;
    }
    another_plays(s, &format!("Guardian {soid:#x} chosen"));
    true
}

/// Another Guardian of the current player's plays now: its profile is made ready and saved, and nothing that waited for
/// the one before goes to the game.
fn another_plays(mut s: std::sync::MutexGuard<Store>, what: &str) {
    let player = s.record.player.clone();
    ready_profile(&mut s, &player);
    if s.chr().profile_stale {
        if let Err(e) = reencode(&mut s) {
            tracing::warn!("      ⛔ player store: {what}: the edited profile did not encode ({e:#}); serving the last encoding");
        }
    }
    if let Err(e) = s.save(what) {
        tracing::warn!("      ⛔ player store: {what}: not saved ({e:#})");
    }
    drop(s);
    drop_waiting_pushes();
    crate::players::note_activity(None);
    crate::players::card_changed(0);
    crate::players::card_changed(2);
}

/// What waits for the current player's connection was made for the Guardian who played: the new one's profile, account
/// and items go out whole instead. All of it is in the store.
fn drop_waiting_pushes() {
    for p in [profile_push_file(), account_push_file()].into_iter().flatten() {
        for f in [p.with_extension("item"), p.with_extension("soid"), p] {
            let _ = std::fs::remove_file(f);
        }
    }
    take_push_on_104(); // nor is anything held back for them
    if let Ok(mut l) = loadout_pushes().lock() {
        l.remove(&player_push_key());
    }
    crate::investment::starter_quest::forget_waiting();
    bump_loadout_generation();
}

/// The game still has the cards of the Guardian who played before this one: the peer view goes out with the next push,
/// the roster card with it ([`take_own_card`]).
pub fn push_own_cards() {
    let Some(cards) = roster_cards_as_stored() else { return };
    let card = |family: &str| cards.iter().find_map(|(n, p)| {
        Some((u64::from_str_radix(n.strip_prefix(family)?.strip_suffix(".bin")?, 16).ok()?, p.clone()))
    });
    if let Some((key, peer)) = card("f0t1-") {
        if let Err(e) = queue_peer_push(peer, key) {
            tracing::warn!("      ⛔ the Guardian's own card was not queued ({e:#})");
        }
    }
    if let (Some(c), Ok(mut w)) = (card("f2t1-"), OWN_CARDS.lock()) {
        w.insert(player_push_key(), c);
    }
}

/// The current player's own roster card to push ([`push_own_cards`]), by player: key and payload.
static OWN_CARDS: Mutex<BTreeMap<u64, (u64, Vec<u8>)>> = Mutex::new(BTreeMap::new());

/// Taken once for the connection to push, as the game holds it: `(key, payload)`.
pub fn take_own_card() -> Option<(u64, Vec<u8>)> {
    let (key, card) = OWN_CARDS.lock().ok()?.remove(&player_push_key())?;
    Some(card_as_served(&format!("f2t1-{key:016x}.bin"), key, card))
}

/// A 501 was answered under `D1_CREATE_IF_NEW` for this connection's player, and a look will be
/// written ([`apply_created_look`]): the gate reports created at once, the record gets the mark in the
/// look's save. Returns the generation to pass to `apply_created_look`; None when the knob is off.
pub fn begin_created() -> Option<u64> {
    if !create_if_new() {
        return None;
    }
    let m = current_store()?;
    let _turn = or_go_on(crate::vendor::save_turn(), "a new Guardian"); // a change under way is of the one before
    let mut s = m.lock().unwrap_or_else(|e| e.into_inner());
    let before = s.character_soid();
    let begun = (before != 0).then(|| {
        let generation = s.begin_created(&Sources::for_created());
        let (oracle, tag, name) = (crate::vendor::oracle_path(), "0x80801743", "created-start-profile");
        s.seed_starting_progressions(
            |p| crate::vendor::decode_object(&oracle, tag, p, name),
            |o| Ok(crate::vendor::encode(&oracle, tag, o, &crate::vendor::unique_name(name))?.0),
        );
        generation
    });
    let another = s.character_soid() != before;
    drop(s);
    if another {
        drop_waiting_pushes();
    }
    begun
}

/// 502 `login_delete_character` for this connection's player: the Guardian leaves the record (a copy
/// of it is kept) and its place is free again; creation is offered when it was the last. False when nothing
/// was deleted: creation is not offered here, or `soid` is none of the store's Guardians.
pub fn delete_character(soid: u64) -> bool {
    if !create_if_new() || soid == 0 {
        return false;
    }
    let Some(m) = current_store() else { return false };
    let _turn = or_go_on(crate::vendor::save_turn(), "a deleted Guardian"); // a change under way may be theirs
    let mut s = m.lock().unwrap_or_else(|e| e.into_inner());
    let played = s.character_soid() == soid;
    if !s.guardians().contains(&soid) {
        tracing::warn!("      ⛔ delete character {soid:#018x}: not this player's character, nothing changed");
        return false;
    }
    if let Err(e) = s.keep_earlier_guardian() {
        tracing::warn!("      ⛔ delete character {soid:#018x}: no copy could be kept ({e:#}), nothing changed");
        return false;
    }
    if let Err(e) = s.remove_guardian(soid, &Sources::from_env()) {
        tracing::warn!("      ⛔ delete character {soid:#018x}: the record was not saved ({e:#})");
    }
    if played && s.any_created() {
        another_plays(s, "the Guardian who plays after a deletion"); // the 504 that follows names them, which is no change
    } else {
        drop(s);
        if played {
            drop_waiting_pushes();
        }
    }
    if !crate::players::current_is_other() {
        crate::reset_created_state();
    }
    true
}

/// A 501 whose look cannot be written: persist the pending mark now.
pub fn persist_created() {
    if !create_if_new() {
        return;
    }
    if let Some(m) = current_store() {
        let mut s = m.lock().unwrap_or_else(|e| e.into_inner());
        if s.character_soid() != 0 {
            if let Err(e) = s.persist_created() {
                tracing::warn!("      ⛔ player store: the created mark was not saved ({e:#})");
            }
        }
    }
}

/// A 501 was answered and no look will follow: mark created and save now.
pub fn mark_created() {
    if !create_if_new() {
        return;
    }
    if let Some(m) = current_store() {
        let mut s = m.lock().unwrap_or_else(|e| e.into_inner());
        if s.character_soid() != 0 {
            if let Err(e) = s.mark_created() {
                tracing::warn!("      ⛔ player store: the created mark was not saved ({e:#})");
            }
        }
    }
}

/// ⭐ 501 `login_create_character`: give the store's character the look the player chose. Until
/// 7 November 2026 the served peer cards and profile kept their fixtures' look (an all-zero
/// customization), so a created Guardian came out as the fixture's, whatever was picked (run new2:
/// an Awoken female chosen). Each family-0 peer card and the profile are decoded with the client's
/// codec, the look written (`write_look`), and re-encoded; the profile is pushed. A card or profile
/// that does not decode or encode is left as it was, and the event says so.
///
/// With `D1_STARTING_KIT` set, the class's starting gear ([`class_kit`]) replaces the content of
/// the served set's equipped armour, Ghost and subclass (run new4: a Hunter was served the Titan
/// set's Oryx Mask and Striker), in the profile slots and those instances' item elements. What else the
/// seed holds and a new Guardian does not ([`buckets_empty_at_creation`]) goes.
pub fn apply_created_look(look: [u8; d1_bap::character_lifecycle::LOOK_BYTES], generation: Option<u64>) {
    let who = crate::players::current();
    if generation.is_none() {
        view(Store::keep_earlier_guardian); // begin_created kept it otherwise
    }
    // Off the 501 reply: the codec falls back to the oracle (seconds) when the native one refuses.
    // The cards' part is fast and the 206 reply that follows serves them, so the reply waits for it
    // (bounded, 4 s); the store write and the profile stay off the reply.
    let (cards_done, cards_wait) = std::sync::mpsc::channel::<()>();
    #[cfg(test)]
    let test_store = TEST_STORE.with(|t| t.get());
    std::thread::spawn(move || crate::players::run_as(who, || {
        #[cfg(test)]
        TEST_STORE.with(|t| t.set(test_store));
        let oracle = crate::vendor::oracle_path();
        let mut events = Vec::new();
        let cards = view(|s| s.chr().roster.iter().filter(|c| c.name.starts_with("f0t1-"))
            .map(|c| (c.name.clone(), c.payload.clone())).collect::<Vec<_>>()).unwrap_or_default();
        let mut new_cards = Vec::new();
        // The cards as decoded with the look and gear in, for the subclass's abilities (below).
        let mut card_objs: Vec<(String, Vec<u8>)> = Vec::new();
        let card_wants = class_kit(look[2]);
        // What the seed holds and a new Guardian does not; an edited record's own gear is not touched.
        let empty = if generation.is_some() && !card_wants.is_empty() { buckets_empty_at_creation(look[2], look[0]) } else { Vec::new() };
        for (name, payload) in cards {
            let step = crate::vendor::decode_object(&oracle, PEER_VIEW_TAG, &payload, "created-look-card").and_then(|mut obj| {
                anyhow::ensure!(write_look(&mut obj, &look), "the decoded card is too short");
                for line in apply_kit_to_card(&mut obj, look[2], &card_wants) {
                    tracing::info!("      {name}: {line}");
                }
                let blanked = blank_unkitted_card_gear(&mut obj, look[2], &card_wants);
                if blanked > 0 {
                    tracing::warn!("      ⛔ created look: {name}: the class kit could not be built; {blanked} seed equipment entries blanked");
                }
                let gone = blank_card_buckets(&mut obj, &empty);
                if gone > 0 {
                    tracing::info!("      {name}: card gear: {gone} of the seed's entries emptied (a new Guardian has no vehicle, artifact or horn)");
                }
                let encoded = crate::vendor::encode(&oracle, PEER_VIEW_TAG, &obj, &crate::vendor::unique_name("created-look-card"))?.0;
                Ok((encoded, obj))
            });
            match step {
                Ok((encoded, obj)) => {
                    events.push(format!("created look written into {name}"));
                    card_objs.push((name.clone(), obj));
                    new_cards.push((name, encoded));
                }
                Err(e) => events.push(format!("⛔ created look: {name} kept as it was ({e:#})")),
            }
        }
        // The look and kit are on the stored cards now: the first 3/1 card derived from them has them.
        with("created look cards", |s| {
            if generation.is_some_and(|g| s.generation() != g) {
                return Ok(Vec::new());
            }
            s.put_cards(new_cards.clone());
            Ok(Vec::new())
        });
        let _ = cards_done.send(());
        let profile = view(|s| (s.chr().profile_object.clone(), s.chr().profile.clone())).unwrap_or((None, None));
        let object = match profile {
            (Some(obj), _) => Some(Ok(obj)),
            (None, Some(payload)) => Some(crate::vendor::decode_object(&oracle, "0x80801743", &payload, "created-look-profile")),
            (None, None) => None,
        };
        // The class's starting gear (D1_STARTING_KIT): its content into the slots the served set
        // already equips, and into those instances' item elements.
        let wants = class_kit(look[2]);
        // With a kit, the class's second subclass too (a new instance, minted now).
        let second = (!wants.is_empty()).then(|| SECOND_SUBCLASS.get(look[2] as usize).copied()).flatten()
            .and_then(|c| current_store().and_then(|m| m.lock().ok().map(|mut s| (c, s.mint_item_soid()))));
        let mut new_items = Vec::new();
        // Instances a re-created Guardian no longer holds: their item elements go too.
        let mut dropped_instances: Vec<u64> = Vec::new();
        let mut second_from: Option<(u64, u64)> = None;
        // The class's starting subclass element once it has its own talent grid: the cards' abilities come from it.
        let mut starter_element: Option<Vec<u8>> = None;
        // The kit's emote, for the cards' entry: (instance, content).
        let mut emote: Option<(u64, u16)> = None;
        let object = object.map(|o| o.map(|mut obj| {
            if !write_look(&mut obj, &look) {
                events.push("⛔ created look: the profile object is too short; look not written".into());
            } else {
                events.push("created look written into the profile".into());
            }
            events.push(seed_created_progressions(&mut obj));
            for index in view(|s| progression::level_indices(&s.curves)).unwrap_or_default() {
                if let Err(e) = progression::set_progress(&mut obj, index, 0) {
                    events.push(format!("⛔ created profile: progression {index} not reset ({e:#})"));
                }
            }
            let swapped = apply_kit_to_profile(&mut obj, &wants);
            let mut swapped = swapped;
            if let Some((content, instance)) = second {
                match add_second_subclass(&mut obj, content, instance) {
                    // Its element: the first subclass's, with this content (below, with the kit's).
                    Some(from) => {
                        events.push(format!("second subclass: content {content} as instance {instance:#x} (from {from:#x})"));
                        swapped.push((instance, content, SUBCLASS_BUCKET | 0x80));
                        second_from = Some((from, instance));
                    }
                    None => events.push(format!("second subclass {content}: no held subclass slot, or no empty one, or already held; not added")),
                }
            }
            // The kit's emblem (retail granted 829; equipping it is inferred): an emblem the served
            // profile holds takes its content (the loop below swaps its element) and is equipped; with
            // none held, a new instance goes into the emblem bucket, equipped, with an element built
            // from the item template as a given item's is.
            if let Some(&(_, content)) = wants.iter().find(|w| w.0 == EMBLEM_BUCKET) {
                if swapped.iter().any(|s| s.2 & 0x7F == EMBLEM_BUCKET) {
                    if let Some((soid, ci)) = equip_held_emblem(&mut obj) {
                        events.push(format!("emblem {ci} (instance {soid:#x}) equipped"));
                    }
                } else {
                    match new_kit_element(content) {
                        Ok((instance, element)) => match add_equipped_emblem(&mut obj, content, instance) {
                            Some(slot) => {
                                events.push(format!("emblem: content {content} as instance {instance:#x} in slot {slot}, equipped"));
                                new_items.push((instance, element));
                            }
                            None => events.push(format!("⛔ emblem {content}: no empty slot in the emblem bucket; not added")),
                        },
                        Err(e) => {
                            tracing::warn!("      ⛔ player store: emblem {content} not added to the created Guardian ({e:#})");
                            events.push(format!("⛔ emblem {content} not added ({e:#})"));
                        }
                    }
                }
            }
            for d in drop_other_class_items(&mut obj, look[2], &empty, |_, _| Some(3)) {
                events.push(format!("the seed's content {} (instance {:#x}, bucket {:#x}) removed: a new Guardian has none", d.content, d.instance, d.bucket));
            }
            for (bucket, content) in class_kit_new(look[2]) {
                let worn = bucket == EMOTE_BUCKET;
                match new_kit_element(content) {
                    Ok((instance, element)) => match add_kit_item(&mut obj, bucket, content, instance, worn) {
                        Some(slot) => {
                            events.push(format!("class kit: bucket {bucket:#x} -> content {content} as instance {instance:#x} in slot {slot}{}", if worn { ", equipped" } else { "" }));
                            new_items.push((instance, element));
                            if worn {
                                emote = Some((instance, content));
                            }
                        }
                        None => events.push(format!("class kit: bucket {bucket:#x} is full or holds content {content} already; not added")),
                    },
                    Err(e) => events.push(format!("⛔ class kit: content {content} not added ({e:#})")),
                }
            }
            // D1_CREATION_FLAGS=content: the creation record's flags, not the served save's.
            if let Some(flags) = creation_flags_from_env(look[2], look[0]) {
                if flags.is_empty() {
                    events.push(format!("⛔ creation flags: no creation record for class {} race {}; the served record stays", look[2], look[0]));
                } else if write_completion_record(&mut obj, &flags) {
                    events.push(format!("creation flags: the completion record is the creation record's {flags:?}"));
                } else {
                    events.push("⛔ creation flags: the profile object is too short; the served record stays".into());
                }
            }
            let items = view(|s| s.chr().items.iter().map(|i| (i.soid, i.element.clone())).collect::<BTreeMap<_, _>>()).unwrap_or_default();
            for (instance, content, bucket) in swapped {
                // The second subclass's element is a copy of the first subclass's.
                let source = match second_from {
                    Some((from, to)) if to == instance => from,
                    _ => instance,
                };
                let bucket = bucket & 0x7F;
                let Some(element) = items.get(&source) else {
                    events.push(format!("⛔ class kit: bucket {bucket:#x}'s instance {instance:#x} has no item element; the profile slot alone changed"));
                    continue;
                };
                let step = crate::vendor::decode_object(&oracle, "0x80801732", element, "class-kit-item").and_then(|mut item| {
                    anyhow::ensure!(set_item_content(&mut item, content), "the decoded item is too short");
                    // A copied element names its own instance at +0: the client refuses a QueueZ
                    // object whose header and payload ids differ (run cf5:
                    // error.investment_server_object_queuez_id_mismatch_in_header_and_rsat_payload).
                    if source != instance {
                        anyhow::ensure!(item.len() >= 8, "the decoded item is too short");
                        item[0..8].copy_from_slice(&instance.to_le_bytes());
                    }
                    Ok(crate::vendor::encode(&oracle, "0x80801732", &item, &crate::vendor::unique_name("class-kit-item"))?.0)
                });
                match step {
                    Ok(mut encoded) => {
                        events.push(format!("class kit: bucket {bucket:#x} -> content {content} (instance {instance:#x})"));
                        // A subclass is a copy of the served Striker (grid 132): its own grid and nodes, and the
                        // abilities of the equipped one on the cards.
                        if bucket == SUBCLASS_BUCKET {
                            if subclass_grid(content).is_none() {
                                events.push(format!("⚠ subclass {content}: no talent grid in subclass-grid.tsv; it keeps the copied grid"));
                            }
                            if let Some(grid) = subclass_grid(content) {
                                match created_subclass(&encoded, grid, subclass_levels()) {
                                    Ok(element) => {
                                        events.push(format!("subclass {content}: talent grid {grid}, {}", if subclass_levels() { "XP 0, only its base nodes" } else { "its default nodes" }));
                                        if STARTING_SUBCLASS.get(look[2] as usize) == Some(&content) {
                                            starter_element = Some(element.clone());
                                        }
                                        encoded = element;
                                    }
                                    Err(e) => events.push(format!("⛔ subclass {content}: talent grid {grid} not set ({e:#}); it keeps the copied grid")),
                                }
                            }
                        }
                        new_items.push((instance, encoded));
                    }
                    Err(e) => events.push(format!("⛔ class kit: item {instance:#x} kept ({e:#})")),
                }
            }
            // A re-created Guardian starts from the profile the earlier one left (a delete is
            // acknowledged, not modelled): what is locked to another class does not stay.
            // The kit's swaps and the second subclass are in by now, so the new class's own
            // subclasses, armour and class item are kept and only the earlier class's go.
            if !wants.is_empty() {
                let mut dropped = drop_other_class_subclasses(&mut obj, look[2]);
                let (armour, kept) = drop_other_class_armour(&mut obj, look[2]);
                dropped.extend(armour);
                for b in kept {
                    tracing::warn!("      ⚠ class kit: bucket {b:#x}'s equipped piece is another class's and the bucket holds nothing else to equip: kept");
                    events.push(format!("⚠ class kit: bucket {b:#x} keeps its other-class piece (nothing to equip instead)"));
                }
                for d in &dropped {
                    events.push(format!("class kit: content {} (instance {:#x}, bucket {:#x}) is class {}'s, the Guardian's class is {}: removed", d.content, d.instance, d.bucket, d.item_class, look[2]));
                    if d.instance != 0 {
                        dropped_instances.push(d.instance);
                    }
                }
                // An equipped entry that went with them points at what the class holds instead.
                for (bucket, index, prefer) in std::iter::once((SUBCLASS_BUCKET, 0usize, STARTING_SUBCLASS.get(look[2] as usize).copied()))
                    .chain([0x07u8, 0x08, 0x09, 0x0A, 0x0B].into_iter().map(|b| (b, crate::vendor::equipped_index(b).unwrap_or(usize::MAX), None)))
                {
                    if dropped.iter().any(|d| d.bucket == bucket) {
                        if let Some((instance, content)) = reequip_bucket(&mut obj, bucket, index, prefer) {
                            events.push(format!("class kit: bucket {bucket:#x} equips content {content} (instance {instance:#x})"));
                        }
                    }
                }
            }
            // D1_STARTER_ITEM_LEVEL: every piece of gear the new Guardian holds, swapped or not.
            if let Some(level) = crate::content::starter_item_level() {
                let template = std::env::var_os("D1_VENDOR_ITEM_TEMPLATE").and_then(|p| std::fs::read(p).ok());
                events.extend(set_starter_item_level(generation, &obj, level, &mut new_items, &items, template.as_deref(),
                    |wire| crate::vendor::decode_object(&oracle, "0x80801732", wire, "starter-level-item"),
                    |item| Ok(crate::vendor::encode(&oracle, "0x80801732", item, &crate::vendor::unique_name("starter-level-item"))?.0)));
            }
            obj
        }));
        for (name, obj) in &mut card_objs {
            let at = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * crate::vendor::equipped_index(EMOTE_BUCKET).unwrap_or(PEER_EQUIP_SLOTS);
            if let (Some((instance, content)), Some(entry)) = (emote, obj.get_mut(at..at + PEER_EQUIP_STRIDE)) {
                write_equipment_entry(entry, instance, content, 0xFFFF, art_row(content, look[2]).map_or(0xFFFF, |r| r.0));
            }
            if let Some(element) = &starter_element {
                match subclass_onto_card(&crate::perks::ContentCacheLoader, element, obj) {
                    Ok(peer) => {
                        events.push(format!("{name}: the abilities are the starting subclass's"));
                        *obj = peer;
                    }
                    Err(e) => events.push(format!("⛔ {name}: abilities not rebuilt ({e:#}); the card keeps the copied subclass's")),
                }
            }
            match crate::vendor::encode(&oracle, PEER_VIEW_TAG, obj, &crate::vendor::unique_name("created-look-card")) {
                Ok((encoded, _)) => {
                    if let Some(c) = new_cards.iter_mut().find(|c| c.0 == *name) {
                        c.1 = encoded;
                    }
                }
                Err(e) => events.push(format!("⛔ {name}: not encoded again ({e:#}); it stays as it was served")),
            }
        }
        let mut profile_edited = false;
        let _sending = LookSending::begin();
        with("created look", |s| {
            // `D1_CREATE_IF_NEW`: the created mark goes into this save, whether or not the look
            // above succeeded (a failed look is logged, and the character stays created). A
            // `start-over` or a newer 501 since the 501 that began this: nothing is written.
            if let Some(g) = generation {
                if s.generation() != g {
                    events.push("⛔ created look discarded: start-over or a newer 501 happened since".into());
                    return Ok(std::mem::take(&mut events));
                }
                s.finish_created();
            }
            s.forget_earlier_guardian();
            s.put_cards(new_cards);
            for (soid, element) in &new_items {
                s.put_item(*soid, element);
            }
            for soid in &dropped_instances {
                s.remove_item(*soid);
            }
            match object {
                Some(Ok(obj)) => {
                    // The seed's elements nothing of the new Guardian's names (its vehicle, artifact and horn).
                    if generation.is_some() && !empty.is_empty() {
                        // The vault's items are in no slot of a Guardian's profile, and stay.
                        let vault = s.vaulted();
                        for soid in unheld_instances(&obj, s.chr().items.iter().map(|i| i.soid).filter(|i| !vault.contains(i)).collect::<Vec<_>>().into_iter()) {
                            s.remove_item(soid);
                        }
                    }
                    let summary = summarize(&obj, &s.curves);
                    let c = s.chr_mut();
                    c.summary = Some(summary);
                    c.profile_object = Some(obj);
                    c.profile_stale = true;
                    profile_edited = true;
                }
                Some(Err(e)) => events.push(format!("⛔ created look: the profile did not decode ({e:#}); kept")),
                None => events.push("created look: no profile to edit".into()),
            }
            s.save("created look")?;
            Ok(std::mem::take(&mut events))
        });
        if profile_edited {
            if let Err(e) = push_profile("created look").and_then(|()| push_items(&new_items)) {
                tracing::warn!("      ⛔ player store: the created look's profile push failed ({e:#})");
            }
        }
    }));
    // The caller is an async connection handler: do not hold a runtime worker while waiting.
    let wait = || cards_wait.recv_timeout(CREATED_CARDS_WAIT);
    let waited = match tokio::runtime::Handle::try_current() {
        Ok(h) if h.runtime_flavor() == tokio::runtime::RuntimeFlavor::MultiThread => tokio::task::block_in_place(wait),
        _ => wait(),
    };
    if let Err(e) = waited {
        tracing::warn!("      ⛔ created look: the cards were not ready in {CREATED_CARDS_WAIT:?} ({e}); the reply serves them as stored");
    }
}

/// The emblem bucket and its equipped-array index (`vendor::equipped_index`): bucket 0x19 is profile
/// slots 210..220, equipped[12] at +0x2BE0.
const EMBLEM_BUCKET: u8 = 0x19;
const EMBLEM_INDEX: usize = 12;
/// A card's "no emblem" content index.
const NO_EMBLEM: u16 = 0xFFFF;
/// The roster card (family 2, type 1, `0x80801810`, 48 B): its emblem content index is the u16 at
/// +0x20. Source: d1-oracle `roster::OFF_CARD_EMBLEM`, the reader `0xA2DF72 movzx esi,word [r15+0x20]`
/// (build 56578) and the descriptor-derived field the oracle's roster decoder names "emblem"; the
/// fixtures' f2t1 cards read 0xFFFF there. (Not re-measured in game by this change.)
const ROSTER_CARD_TAG: &str = "0x80801810";
const ROSTER_CARD_EMBLEM_AT: usize = 0x20;
/// The peer view (`0x808017FD`, family 0 type 1): the shared `0x80801855` block sits at +0x30
/// (d1-oracle `character::PEER_BLOCK`) and its equipment summary is 0x1E8 into the block, i.e. +0x218
/// (the family-3/1 card's +0x250 minus its block at +0x68, `character::OFF_EQUIPMENT`). Elements are
/// 64 B: instance SOID at +0, content index u16 at +8 (`EQUIP_ITEM_SOID`, `EQUIP_CONTENT_INDEX`). The
/// emblem is element 12 (+0x518; fixtures: SOID 0, content 1512), after the Ghost at element 11. The
/// other fields (art arrangement, extras) stay as the card has them: an emblem's arrangement is 0xFFFF
/// (item-art-arrangement: content 1512 -> 65535).
const PEER_BLOCK: usize = 0x30;
const PEER_EQUIPMENT_AT: usize = PEER_BLOCK + (0x250 - 0x68);
const PEER_EQUIPMENT_STRIDE: usize = 64;
const PEER_ELEMENT_SOID: usize = 0;
const PEER_ELEMENT_CONTENT: usize = 8;

fn emblem_slots() -> Option<std::ops::Range<u16>> {
    let info = crate::store::bucket(EMBLEM_BUCKET).filter(|i| i.scope == 0)?;
    Some(info.first..info.first + info.count)
}

fn emblem_equipped_at() -> usize {
    layout::EQUIPPED + 8 * EMBLEM_INDEX
}

/// The emblem a decoded profile has equipped: `(instance, content index)` of the instance
/// equipped[12] names, found in the emblem bucket. None when equipped[12] is empty or names nothing
/// the bucket holds.
pub fn equipped_emblem(profile: &[u8]) -> Option<(u64, u16)> {
    let at = emblem_equipped_at();
    let soid = u64::from_le_bytes(profile.get(at..at + 8)?.try_into().ok()?);
    if soid == 0 {
        return None;
    }
    emblem_slots()?.find_map(|s| {
        let e = crate::store::PROFILE_SLOTS + 32 * s as usize;
        let entry = profile.get(e..e + 16)?;
        let content = u16::from_le_bytes([entry[0], entry[1]]);
        (content != NO_EMBLEM && u64::from_le_bytes(entry[8..16].try_into().ok()?) == soid).then_some((soid, content))
    })
}

/// A held, unequipped emblem becomes the equipped one: when equipped[12] is empty and the emblem
/// bucket holds an instance, equip the first. Returns what it equipped.
pub fn equip_held_emblem(profile: &mut [u8]) -> Option<(u64, u16)> {
    let at = emblem_equipped_at();
    if profile.get(at..at + 8)? != [0u8; 8] {
        return None;
    }
    let held = emblem_slots()?.find_map(|s| {
        let e = crate::store::PROFILE_SLOTS + 32 * s as usize;
        let entry = profile.get(e..e + 16)?;
        let content = u16::from_le_bytes([entry[0], entry[1]]);
        let soid = u64::from_le_bytes(entry[8..16].try_into().ok()?);
        (content != NO_EMBLEM && soid != 0).then_some((soid, content))
    })?;
    profile[at..at + 8].copy_from_slice(&held.0.to_le_bytes());
    Some(held)
}

/// Put an emblem instance in the emblem bucket's first empty slot (content, instance, quantity 0 as
/// an instance is served) and equip it. Returns the slot; None when the bucket is full or the object
/// is too short.
pub fn add_equipped_emblem(profile: &mut [u8], content: u16, instance: u64) -> Option<u16> {
    add_kit_item(profile, EMBLEM_BUCKET, content, instance, true)
}

/// [`add_equipped_emblem`] for any character bucket, equipped or only held. None (nothing written) when the
/// bucket is full or holds `content` already.
fn add_kit_item(profile: &mut [u8], bucket: u8, content: u16, instance: u64, equip: bool) -> Option<u16> {
    let info = crate::store::bucket(bucket).filter(|i| i.scope == 0)?;
    let at = layout::EQUIPPED + 8 * crate::vendor::equipped_index(bucket)?;
    profile.get(at..at + 8)?;
    let mut slots = info.first..info.first + info.count;
    let held = |s: u16| {
        let e = crate::store::PROFILE_SLOTS + 32 * s as usize;
        profile.get(e..e + 32).map(|x| u16::from_le_bytes([x[0], x[1]]))
    };
    if slots.any(|s| held(s) == Some(content)) {
        return None;
    }
    let slot = hold_instance(profile, bucket, content, instance)?;
    if equip {
        profile[at..at + 8].copy_from_slice(&instance.to_le_bytes());
    }
    Some(slot)
}

/// Put an instance in the first free slot of its character bucket. None (nothing written) when the bucket is full.
fn hold_instance(profile: &mut [u8], bucket: u8, content: u16, instance: u64) -> Option<u16> {
    let info = crate::store::bucket(bucket).filter(|i| i.scope == 0)?;
    let slot = (info.first..info.first + info.count).find(|&s| {
        let e = crate::store::PROFILE_SLOTS + 32 * s as usize;
        profile.get(e..e + 32).is_some_and(|x| x[..2] == [0xFF, 0xFF])
    })?;
    crate::vendor::write_slot(profile, slot, content, instance, 0);
    Some(slot)
}

/// The instances of `items` that no slot of a decoded profile holds.
fn unheld_instances(profile: &[u8], items: impl Iterator<Item = u64>) -> Vec<u64> {
    let held: std::collections::BTreeSet<u64> = (0..crate::store::PROFILE_SLOT_COUNT).filter_map(|s| {
        let e = crate::store::PROFILE_SLOTS + 32 * s;
        let x = profile.get(e..e + 16)?;
        (u16::from_le_bytes([x[0], x[1]]) != 0xFFFF).then(|| u64::from_le_bytes(x[8..16].try_into().unwrap()))
    }).collect();
    items.filter(|i| !held.contains(i)).collect()
}

/// Write the emblem's content index into a decoded roster card (`0x80801810`).
pub fn write_roster_emblem(card: &mut [u8], content: u16) -> bool {
    match card.get_mut(ROSTER_CARD_EMBLEM_AT..ROSTER_CARD_EMBLEM_AT + 2) {
        Some(at) => {
            at.copy_from_slice(&content.to_le_bytes());
            true
        }
        None => false,
    }
}

/// Write the emblem into element 12 of a decoded peer view's equipment array: its instance and
/// content index.
pub fn write_peer_emblem(card: &mut [u8], (soid, content): (u64, u16)) -> bool {
    let at = PEER_EQUIPMENT_AT + PEER_EQUIPMENT_STRIDE * EMBLEM_INDEX;
    let Some(element) = card.get_mut(at..at + PEER_EQUIPMENT_STRIDE) else { return false };
    element[PEER_ELEMENT_SOID..PEER_ELEMENT_SOID + 8].copy_from_slice(&soid.to_le_bytes());
    element[PEER_ELEMENT_CONTENT..PEER_ELEMENT_CONTENT + 2].copy_from_slice(&content.to_le_bytes());
    true
}

/// A card read back: its emblem as `(instance, content)` (a roster card has no instance: 0).
fn card_emblem(tag: &str, obj: &[u8]) -> Option<(u64, u16)> {
    if tag == ROSTER_CARD_TAG {
        let at = ROSTER_CARD_EMBLEM_AT;
        return Some((0, u16::from_le_bytes(obj.get(at..at + 2)?.try_into().ok()?)));
    }
    let at = PEER_EQUIPMENT_AT + PEER_EQUIPMENT_STRIDE * EMBLEM_INDEX;
    let e = obj.get(at..at + PEER_EQUIPMENT_STRIDE)?;
    Some((
        u64::from_le_bytes(e[PEER_ELEMENT_SOID..PEER_ELEMENT_SOID + 8].try_into().ok()?),
        u16::from_le_bytes(e[PEER_ELEMENT_CONTENT..PEER_ELEMENT_CONTENT + 2].try_into().ok()?),
    ))
}

/// Re-encode a roster card (`f2t1-*`, tag `0x80801810`) or peer view (`f0t1-*`, `0x808017FD`) so it
/// carries `emblem`, the character's equipped emblem. Ok(None) when the card has neither tag or
/// already carries it (it keeps its served bytes). With no emblem equipped the cards stay exactly as
/// served (the fixtures' default is kept). The re-encoded card is decoded again and must read back
/// the same emblem; any failure is an Err and the caller keeps the card as it was.
fn card_with_emblem(oracle: &str, name: &str, payload: &[u8], emblem: Option<(u64, u16)>) -> anyhow::Result<Option<Vec<u8>>> {
    let Some(emblem) = emblem else { return Ok(None) };
    let tag = if name.starts_with("f0t1-") {
        PEER_VIEW_TAG
    } else if name.starts_with("f2t1-") {
        ROSTER_CARD_TAG
    } else {
        return Ok(None);
    };
    let mut obj = crate::vendor::decode_object(oracle, tag, payload, "emblem-card")?;
    let before = obj.clone();
    let wrote = if tag == ROSTER_CARD_TAG { write_roster_emblem(&mut obj, emblem.1) } else { write_peer_emblem(&mut obj, emblem) };
    anyhow::ensure!(wrote, "the decoded card is too short");
    if obj == before {
        return Ok(None);
    }
    let encoded = crate::vendor::encode(oracle, tag, &obj, &crate::vendor::unique_name("emblem-card"))?.0;
    let back = crate::vendor::decode_object(oracle, tag, &encoded, "emblem-card-check")?;
    let want = if tag == ROSTER_CARD_TAG { (0, emblem.1) } else { emblem };
    anyhow::ensure!(card_emblem(tag, &back) == Some(want), "the re-encoded card does not read back the emblem");
    Ok(Some(encoded))
}

/// `(card name, payload hash, emblem)` triples already settled: that payload carries (or needs no
/// change for) that emblem, so a later serve skips the decode and encode.
fn settled() -> &'static Mutex<std::collections::HashSet<(String, u64, Option<(u64, u16)>)>> {
    static S: OnceLock<Mutex<std::collections::HashSet<(String, u64, Option<(u64, u16)>)>>> = OnceLock::new();
    S.get_or_init(Default::default)
}

fn payload_hash(payload: &[u8]) -> u64 {
    use std::hash::{Hash, Hasher};
    let mut h = std::collections::hash_map::DefaultHasher::new();
    payload.hash(&mut h);
    h.finish()
}

/// The emblem the player's own peer card wears, which is what they see on themselves: for a Guardian
/// with none equipped (the roster card's `0xFFFF` is an empty square to friends).
fn peer_card_emblem(soid: u64, cards: &[(String, Vec<u8>)]) -> Option<(u64, u16)> {
    static SEEN: OnceLock<Mutex<std::collections::HashMap<u64, Option<(u64, u16)>>>> = OnceLock::new();
    let (_, payload) = own_peer_card(soid, cards)?;
    let mut seen = SEEN.get_or_init(Default::default).lock().ok()?;
    let key = payload_hash(payload);
    if let Some(hit) = seen.get(&key) {
        return *hit;
    }
    let peer = crate::vendor::decode_object(&crate::vendor::oracle_path(), PEER_VIEW_TAG, payload, "emblem-peer")
        .map_err(|e| tracing::warn!("      ⛔ player store: the peer card did not decode for the roster emblem ({e:#})"))
        .ok()?;
    let emblem = card_emblem(PEER_VIEW_TAG, &peer).filter(|e| e.1 != NO_EMBLEM);
    seen.insert(key, emblem);
    emblem
}

/// The store's roster cards with the character's equipped emblem written in and kept in the store,
/// all under the caller's one lock. The emblem is read from the decoded profile object; with none
/// held, the summary says whether any emblem is equipped (none: the cards stay as served), and only
/// otherwise is the served profile decoded. With none equipped the peer card's emblem is used. A card
/// or profile that does not decode keeps its bytes.
fn cards_following_emblem(s: &mut Store) -> Vec<(String, Vec<u8>)> {
    let mut cards: Vec<(String, Vec<u8>)> = s.chr().roster.iter().map(|c| (c.name.clone(), c.payload.clone())).collect();
    // A created Guardian's look thread has put its cards in but not yet its profile: the seed profile
    // would put the seed's emblem back. The kit's emblem is on the card; the push after the save follows.
    if s.pending_created {
        return cards;
    }
    if !cards.iter().any(|(n, _)| n.starts_with("f0t1-") || n.starts_with("f2t1-")) {
        return cards;
    }
    let emblem = match s.chr().profile_object.as_ref() {
        Some(o) => equipped_emblem(o),
        None if s.chr().summary.as_ref().is_some_and(|m| !m.equipped.contains_key(&(EMBLEM_INDEX as u8))) => None,
        None => {
            let Some(p) = s.chr().profile.clone() else { return cards };
            match crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801743", &p, "emblem-profile") {
                Ok(o) if o.len() == layout::OBJECT_BYTES => equipped_emblem(&o),
                Ok(_) => return cards,
                Err(e) => {
                    tracing::warn!("      ⛔ player store: the profile did not decode for the cards' emblem ({e:#}); cards served as stored");
                    return cards;
                }
            }
        }
    };
    let Some(emblem) = emblem.or_else(|| peer_card_emblem(s.identity().character, &cards)) else { return cards };
    let oracle = crate::vendor::oracle_path();
    let mut changed = Vec::new();
    for (name, payload) in cards.iter_mut() {
        let key = (name.clone(), payload_hash(payload), Some(emblem));
        if settled().lock().map(|g| g.contains(&key)).unwrap_or(false) {
            continue;
        }
        match card_with_emblem(&oracle, name, payload, Some(emblem)) {
            Ok(Some(encoded)) => {
                tracing::warn!("      💾 roster emblem: {name} now carries the emblem {} (instance {:#x})", emblem.1, emblem.0);
                *payload = encoded.clone();
                changed.push((name.clone(), encoded));
            }
            Ok(None) => {}
            Err(e) => {
                tracing::warn!("      ⛔ roster emblem: {name} kept as it was ({e:#})");
                continue;
            }
        }
        if let Ok(mut g) = settled().lock() {
            g.insert((name.clone(), payload_hash(payload), Some(emblem)));
        }
    }
    if !changed.is_empty() {
        s.put_cards(changed);
        s.touch("roster cards carry the equipped emblem");
    }
    cards
}

/// The level a store character's cards carry: its profile's character_level progression through
/// the game's level curve ([`summarize`]), or that curve at 0 XP before a profile was read. None
/// without the curve (the cards then keep what they carry).
fn store_level(s: &Store) -> Option<u32> {
    s.chr().summary.as_ref().map(|m| m.level)
        .or_else(|| s.curves.by_name(progression::CHARACTER_LEVEL).map(|c| c.level(0)))
}

/// How far the store's character is to its next level, 0.0 to under 1.0: the experience bar. The game
/// draws the bar of a Guardian below level 40 from the peer view ([`PEER_LEVEL_PART_AT`]) and not from
/// the profile's XP; at level 40 it uses the profile's character_prestige entry, and this is 0.0.
fn store_level_part(s: &Store) -> Option<f32> {
    let curve = s.curves.by_name(progression::CHARACTER_LEVEL)?;
    let xp = s.chr().summary.as_ref().and_then(|m| m.progressions.get(&curve.runtime_index?)).copied().unwrap_or(0);
    Some(curve.part(xp.into()))
}

/// The experience bar's part (f32) in the decoded peer view and character object: the first word of
/// the trailer after the block they share (`SHARED_TRAILER`).
const PEER_LEVEL_PART_AT: usize = PEER_BLOCK_AT + SHARED_BLOCK;
const CARD_LEVEL_PART_AT: usize = CARD_BLOCK_AT + SHARED_BLOCK;

/// Write the experience bar's part at `at`; true when it changed.
fn write_level_part(obj: &mut [u8], at: usize, part: Option<f32>) -> bool {
    match (part, obj.get_mut(at..at + 4)) {
        (Some(p), Some(w)) if *w != p.to_le_bytes() => {
            w.copy_from_slice(&p.to_le_bytes());
            true
        }
        _ => false,
    }
}

/// 56578 decoded peer view (`0x808017FD`): the Light stat entry's value (stat table at +0x838, key 0
/// = Light; notes/ps4-56578-level1-2026-11-02.md). The roster fixtures carry 385 here.
const PEER_LIGHT_AT: usize = 0x83C;
/// 56578 decoded roster card (`0x80801810`): Light, after the level (same note: 385 -> 5).
const ROSTER_LEVEL_AT: usize = 0x10;
const ROSTER_LIGHT_AT: usize = 0x14;
/// The roster card's own experience bar, f32 (d1-oracle `roster::OFF_CARD_XP`): the plate friends see.
const ROSTER_LEVEL_PART_AT: usize = 0x18;

/// `D1_LIGHT_FROM_GEAR`: the character's Light from its equipped gear, the way the client sums stat 0
/// when the profile carries no override. Each weighted equip index (curve 0's `slot_weights` in the
/// exported stat curves, keyed `index << 8`: weapons 12, armour 10, class item, Ghost and artifact 8,
/// of 100) contributes its item's Light: curve 0 at the element's level (+0x18) plus the quality of
/// its curve offset (+0x20), floored. An empty slot counts 0; the weighted sum is floored. None with
/// the knob off, without a decoded profile, or when an equipped item's element is missing or does
/// not decode (the cards then keep what they carry).
fn store_gear_light(s: &Store) -> Option<u32> {
    if !light_from_gear() {
        return None;
    }
    let profile = store_profile_object(s)?;
    let items = &s.chr().items;
    gear_light(&profile, |soid| {
        let wire = &items.iter().find(|i| i.soid == soid)?.element;
        d1_rsat::decode(ITEM_ELEMENT_TAG, wire).ok().map(|d| d.object)
    })
}

/// [`store_gear_light`] on a decoded profile; `element` gives an equipped SOID's decoded element.
pub(crate) fn gear_light(profile: &[u8], element: impl Fn(u64) -> Option<Vec<u8>>) -> Option<u32> {
    gear_light_beside(profile, 0, element)
}

/// [`gear_light`] of everything worn but the instance `beside`, whose slot doesn't count.
pub(crate) fn gear_light_beside(profile: &[u8], beside: u64, element: impl Fn(u64) -> Option<Vec<u8>>) -> Option<u32> {
    use crate::progression::layout::EQUIPPED;
    use crate::investment::snapshot::element as el;
    let curve = crate::content::stat_curves().first()?; // curve 0 = Light (stat key 0)
    let (mut sum, mut total) = (0u64, 0u64);
    for [key, weight] in &curve.slot_weights {
        let at = EQUIPPED + 8 * usize::from(key >> 8);
        let soid = u64::from_le_bytes(profile.get(at..at + 8)?.try_into().ok()?);
        if soid != 0 && soid == beside {
            continue;
        }
        total += u64::from(*weight);
        if soid == 0 {
            continue;
        }
        let e = element(soid)?;
        if e.len() < el::CURVE_OFFSET + 2 {
            return None;
        }
        let light = curve.primary(el::i32_at(&e, el::LEVEL), el::i16_at(&e, el::CURVE_OFFSET))?;
        sum += u64::from(*weight) * u64::from(light);
    }
    u32::try_from(sum.checked_div(total)?).ok()
}

/// The item element tag (`0x80801732`), for the native codec.
const ITEM_ELEMENT_TAG: u32 = 0x8080_1732;

/// Effective combat rating (peer `+0x38` f32 / character `+0x70` f32): max of character level and
/// the exported 56578 Light-curve level ([`crate::content::level_for_light`], e.g. 200 -> 40.0,
/// 260 -> 46.0, 400 -> 60.0) so Light-gated Director activities do not report "Impossible".
fn effective_rating(level: u32, light: Option<u32>) -> f32 {
    let base = level as f32;
    match light.and_then(crate::content::level_for_light) {
        Some(from_light) => base.max(from_light),
        None => base,
    }
}

/// Write `level` into a decoded peer view (u32 at +0x30, effective rating f32 at +0x38), and
/// `light` at [`PEER_LIGHT_AT`], so a peer card re-encoded for a push carries the store
/// character's own values even before [`cards_following_level`] ran.
fn write_peer_level(obj: &mut [u8], level: Option<u32>, light: Option<u32>) {
    if let (Some(l), Some(w)) = (level, obj.get_mut(0x30..0x3C)) {
        w[..4].copy_from_slice(&l.to_le_bytes());
        w[8..12].copy_from_slice(&effective_rating(l, light).to_le_bytes());
    }
    if let (Some(l), Some(w)) = (light, obj.get_mut(PEER_LIGHT_AT..PEER_LIGHT_AT + 4)) {
        w.copy_from_slice(&l.to_le_bytes());
    }
}

/// Write a level and a Light into a decoded roster card (`roster`) or peer view.
pub fn write_plate_level(card: &mut [u8], roster: bool, level: Option<u32>, light: Option<u32>) {
    if !roster {
        return write_peer_level(card, level, light);
    }
    for (at, value) in [(ROSTER_LEVEL_AT, level), (ROSTER_LIGHT_AT, light)] {
        if let (Some(v), Some(w)) = (value, card.get_mut(at..at + 4)) {
            w.copy_from_slice(&v.to_le_bytes());
        }
    }
}

/// A roster file about to be pushed as a delta (`f0t1-*` / `f2t1-*`, e.g. a loot grant's fixture
/// card) with the store character's level written in ([`card_with_level`]). Without a store, a level,
/// or a decodable card, the payload goes out as it is.
pub fn card_at_store_level(name: &str, payload: Vec<u8>) -> Vec<u8> {
    let Some((Some(level), part, light, attacks)) = view(|s| (store_level(s), store_level_part(s), store_gear_light(s), store_attacks(s))) else { return payload };
    match card_with_level(&crate::vendor::oracle_path(), name, &payload, level, part, light, &attacks) {
        Ok(Some(encoded)) => encoded,
        Ok(None) => payload,
        Err(e) => {
            tracing::warn!("      ⛔ roster level: the pushed {name} keeps its level ({e:#})");
            payload
        }
    }
}

/// Cards already checked for a level and Light: (name, payload hash, level, the experience bar's bits, Light or
/// u32::MAX).
type SettledCards = std::collections::HashSet<(String, u64, u32, u32, u32)>;
fn level_settled() -> &'static Mutex<SettledCards> {
    static S: OnceLock<Mutex<SettledCards>> = OnceLock::new();
    S.get_or_init(Default::default)
}

/// Re-encode a peer view (`f0t1-*`: level u32 at +0x30, f32 at +0x38, Light at [`PEER_LIGHT_AT`], the
/// experience bar at [`PEER_LEVEL_PART_AT`]) or roster card (`f2t1-*`: level u32 at +0x10, Light at
/// [`ROSTER_LIGHT_AT`], the bar at [`ROSTER_LEVEL_PART_AT`]) so it carries `level` and, when given, `part` and `light`
/// (`D1_LIGHT_FROM_GEAR`). Ok(None) when the card has neither tag or already
/// carries them. The re-encoded card must read back what was written; any failure is an Err and the
/// caller keeps the card as it was.
fn card_with_level(oracle: &str, name: &str, payload: &[u8], level: u32, part: Option<f32>, light: Option<u32>, attacks: &std::collections::HashMap<u64, u32>) -> anyhow::Result<Option<Vec<u8>>> {
    let (tag, at, float_at, light_at) = if name.starts_with("f0t1-") {
        (PEER_VIEW_TAG, 0x30usize, Some(0x38usize), PEER_LIGHT_AT)
    } else if name.starts_with("f2t1-") {
        (ROSTER_CARD_TAG, ROSTER_LEVEL_AT, None, ROSTER_LIGHT_AT)
    } else {
        return Ok(None);
    };
    let mut obj = crate::vendor::decode_object(oracle, tag, payload, "level-card")?;
    let need = float_at.unwrap_or(at).max(if light.is_some() { light_at } else { 0 }) + 4;
    anyhow::ensure!(obj.len() >= need, "the decoded card is too short");
    let before = obj.clone();
    obj[at..at + 4].copy_from_slice(&level.to_le_bytes());
    if let Some(f) = float_at {
        obj[f..f + 4].copy_from_slice(&effective_rating(level, light).to_le_bytes());
    }
    if let Some(l) = light {
        obj[light_at..light_at + 4].copy_from_slice(&l.to_le_bytes());
    }
    write_level_part(&mut obj, if tag == PEER_VIEW_TAG { PEER_LEVEL_PART_AT } else { ROSTER_LEVEL_PART_AT }, part);
    if tag == PEER_VIEW_TAG {
        let cleared = clear_empty_weapon_objects(&mut obj);
        if cleared > 0 {
            tracing::info!("      ⭐ empty hands: {cleared} empty weapon entries of {name} named the Ghost; cleared");
        }
        if fill_vehicle_object(&mut obj) {
            tracing::info!("      ⭐ vehicle: the equipped vehicle of {name} named the Ghost; its definition's object written");
        }
        let filled = finish_weapon_tables(&mut obj, 0, attacks);
        if filled > 0 {
            tracing::info!("      ⭐ weapon stats: {filled} empty weapon stat table(s) of {name} filled from the committed table");
        }
    }
    if obj == before {
        return Ok(None);
    }
    let encoded = crate::vendor::encode(oracle, tag, &obj, &crate::vendor::unique_name("level-card"))?.0;
    let back = crate::vendor::decode_object(oracle, tag, &encoded, "level-card-check")?;
    anyhow::ensure!(back.get(at..at + 4) == Some(&level.to_le_bytes()[..]), "the re-encoded card does not read back the level");
    if let Some(l) = light {
        anyhow::ensure!(back.get(light_at..light_at + 4) == Some(&l.to_le_bytes()[..]), "the re-encoded card does not read back the Light");
    }
    Ok(Some(encoded))
}

/// The store's roster cards carrying the character's own level ([`store_level`]), not the level of
/// the fixture they were seeded from (the roster fixtures are level-40 cards), kept in the store,
/// under the caller's one lock. With `D1_LIGHT_FROM_GEAR` the cards also carry the Light of the
/// equipped gear ([`store_gear_light`]), not the fixture's 385; otherwise Light is not touched. A
/// card that does not decode keeps its bytes.
fn cards_following_level(s: &mut Store, mut cards: Vec<(String, Vec<u8>)>) -> Vec<(String, Vec<u8>)> {
    // Likewise: the seed profile's level and gear Light must not overwrite a created card in the window.
    if s.pending_created {
        return cards;
    }
    let Some(level) = store_level(s) else { return cards };
    if !cards.iter().any(|(n, _)| n.starts_with("f0t1-") || n.starts_with("f2t1-")) {
        return cards;
    }
    let light = store_gear_light(s);
    if light_from_gear() && light.is_none() {
        tracing::warn!("      ⛔ roster Light: the equipped gear's Light could not be worked out; the cards keep theirs");
    }
    let attacks = store_attacks(s);
    let part = store_level_part(s);
    let settled_at = (level, part.unwrap_or(0.0).to_bits(), light.unwrap_or(u32::MAX));
    let oracle = crate::vendor::oracle_path();
    let mut changed = Vec::new();
    for (name, payload) in cards.iter_mut() {
        if level_settled().lock().map(|g| g.contains(&(name.clone(), payload_hash(payload), settled_at.0, settled_at.1, settled_at.2))).unwrap_or(false) {
            continue;
        }
        match card_with_level(&oracle, name, payload, level, part, light, &attacks) {
            Ok(Some(encoded)) => {
                match light {
                    Some(l) => tracing::warn!("      💾 roster level: {name} now carries level {level}, Light {l} (the equipped gear)"),
                    None => tracing::warn!("      💾 roster level: {name} now carries level {level}"),
                }
                *payload = encoded.clone();
                changed.push((name.clone(), encoded));
            }
            Ok(None) => {}
            // Settled too: a card that does not decode is not retried on every serve.
            Err(e) => tracing::warn!("      ⛔ roster level: {name} kept as it was ({e:#})"),
        }
        if let Ok(mut g) = level_settled().lock() {
            g.insert((name.clone(), payload_hash(payload), settled_at.0, settled_at.1, settled_at.2));
        }
    }
    if !changed.is_empty() {
        s.put_cards(changed);
        s.touch("roster cards carry the character's level");
    }
    cards
}

/// `D1_ROSTER_CARDS_PROFILE_SOID`: on only when the value is `1`.
fn roster_cards_profile_soid_enabled() -> bool {
    std::env::var("D1_ROSTER_CARDS_PROFILE_SOID").is_ok_and(|v| v.trim() == "1")
}

/// The roster cards: the store's (carrying the equipped emblem), or `D1_ROSTER_DIR`'s. Without
/// `D1_STORE=1` there is no store and the directory is read untouched. With
/// `D1_ROSTER_CARDS_PROFILE_SOID=1` the store's cards are served under the profile SOID
/// ([`cards_keyed_to`]); a `D1_MP=1` player's always are, with the contacts under its own account.
pub fn roster_cards() -> Option<Vec<(String, Vec<u8>)>> {
    if let Some((cards, profile)) = current_store().and_then(|m| m.lock().ok().map(|mut s| {
        let cards = cards_following_emblem(&mut s);
        (cards_following_level(&mut s, cards), s.chr().profile_soid)
    })) {
        let account = own_account();
        return Some(if account.is_some() || roster_cards_profile_soid_enabled() { cards_keyed_to(profile, account, cards) } else { cards });
    }
    read_roster_dir(&std::env::var("D1_ROSTER_DIR").ok().filter(|d| !d.is_empty())?)
}

/// The account to key a player's contact cards to: with `D1_MP=1`, a player other than the knobs' own. The
/// stored cards carry the fixtures' account, and the client looks its cards up by the account it signed on
/// with, so under the fixtures' key its nameplate stays empty (level 0, Light 0, no emblem).
fn own_account() -> Option<u64> {
    crate::players::current().filter(|i| *i != crate::players::primary()).map(|i| i.account)
}

/// [`roster_cards`] under their stored names and keys (not rekeyed to the profile SOID), for readers that
/// find a card by the character it is stored for.
fn roster_cards_as_stored() -> Option<Vec<(String, Vec<u8>)>> {
    if let Some(cards) = current_store().and_then(|m| m.lock().ok().map(|mut s| {
        let cards = cards_following_emblem(&mut s);
        cards_following_level(&mut s, cards)
    })) {
        return Some(cards);
    }
    read_roster_dir(&std::env::var("D1_ROSTER_DIR").ok().filter(|d| !d.is_empty())?)
}

/// Another player's roster cards while they are off, for a viewer. Read only: nothing is opened, seeded,
/// repaired, saved or cached, as another server process may own the record. A store already open here is
/// read, else the file in `dir` (or its `.prev`).
pub fn offline_roster_cards(dir: &Path, id: &Identity) -> Option<Vec<(String, Vec<u8>)>> {
    let pairs = |cards: &[Card]| cards.iter().map(|c| (c.name.clone(), c.payload.clone())).collect::<Vec<_>>();
    let open = other_stores().lock().ok()?.get(&id.account).copied();
    let cards = match open {
        Some(m) => {
            let s = m.lock().ok()?;
            (s.identity() == *id).then(|| pairs(&s.chr().roster))?
        }
        None => {
            let path = Store::file_for(dir, id.account);
            let record = [path.clone(), sidecar(&path, "prev")]
                .iter()
                .find_map(|p| migrate(serde_json::from_slice(&std::fs::read(p).ok()?).ok()?).ok())
                .filter(|r| r.account_soid == id.account)?;
            pairs(&record.characters.get(&soid_key(record.playing.unwrap_or(id.character)))?.roster)
        }
    };
    if cards.is_empty() {
        return None;
    }
    // Keyed as `roster_cards` serves them, so the card pushed when they return has the same key.
    let account = (*id != crate::players::primary()).then_some(id.account);
    Some(if account.is_some() || roster_cards_profile_soid_enabled() { cards_keyed_to(id.profile, account, cards) } else { cards })
}

/// The buckets whose first item opens a padlocked slot: primary, special, heavy, artifact, ship, vehicle, shader.
const WEAPON_BUCKETS: [u8; 7] = [0x02, 0x03, 0x04, 0x24, 0x0C, 0x0D, 0x1B];

/// `D1_UNLOCK_SLOTS`: on unless the value is `0` (the game's own rule: a held weapon opens its slot).
/// It was off unless `1` until testers found a special or heavy weapon given by the item manager
/// still behind its padlock.
fn unlock_slots_enabled() -> bool {
    std::env::var("D1_UNLOCK_SLOTS").map(|v| v.trim() != "0").unwrap_or(true)
}

/// The profile slots of a character weapon bucket.
fn weapon_bucket_slots(bucket: u8) -> Option<std::ops::Range<u16>> {
    let info = crate::store::bucket(bucket).filter(|i| i.scope == 0)?;
    Some(info.first..info.first + info.count)
}

/// Open the weapon slots a decoded profile object holds an item for: the completion sub of a weapon
/// bucket ([`crate::vendors::purchase::weapon_slot_sub`]) becomes 2 when the bucket holds an item
/// (content not `0xFFFF`, [`crate::vendors::purchase::opens_its_slot`]). An empty bucket and a sub already 2 are left alone. True when one changed.
pub fn unlock_slots(object: &mut [u8]) -> bool {
    if object.len() != layout::OBJECT_BYTES {
        return false;
    }
    let mut changed = false;
    for bucket in WEAPON_BUCKETS {
        let (Some(slots), Some((sub, _))) = (weapon_bucket_slots(bucket), crate::vendors::purchase::weapon_slot_sub(bucket)) else { continue };
        let held = slots.into_iter().any(|s| {
            let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * usize::from(s);
            let content = u16::from_le_bytes([object[e], object[e + 1]]);
            content != 0xFFFF && crate::vendors::purchase::opens_its_slot(content)
        });
        let at = crate::store::PROFILE_COMPLETIONS + usize::from(sub);
        if held && object[at] != 2 {
            object[at] = 2;
            changed = true;
        }
    }
    changed
}

/// The contact cards' (family 2/0 and 0/0, `0x808018B7`) link key at `+0x08`.
const CONTACT_TAG: &str = "0x808018B7";
const CONTACT_LINK_AT: usize = 0x08;

/// D1: the cards served under the character's profile SOID. The character screen's top nameplate (build
/// 56578, `0x9A61E3`..`0x9A6202`) looks the peer view (family 0/1) up by the profile SOID (`…0201`, seen live
/// 10 Dec); the stored cards use the fixtures' link key `…0501`, so it found nothing and took its no-data
/// branch (`0x9A6451`): no emblem on the plate, while the roster rows (contact -> link key) drew it. Here the
/// peer view and roster card (0/1, 2/1) take the profile SOID as their key and the contacts link to it, at
/// serve time only (the store keeps its cards). All or nothing: a card that does not decode or encode leaves
/// every card as stored. The result for a full set is kept per (cards, profile SOID), so the codec runs once per
/// change; a single pushed card is not kept (every kill makes a new one, for the experience bar).
/// Behind `D1_ROSTER_CARDS_PROFILE_SOID=1`: one observation (10 Dec), unverified in game.
/// With `account` the contacts are also keyed to it ([`own_account`]).
fn cards_keyed_to(profile: u64, account: Option<u64>, cards: Vec<(String, Vec<u8>)>) -> Vec<(String, Vec<u8>)> {
    let old = cards.iter().find_map(|(n, _)| {
        n.strip_prefix("f0t1-").or_else(|| n.strip_prefix("f2t1-"))
            .and_then(|k| u64::from_str_radix(k.trim_end_matches(".bin"), 16).ok())
    });
    let Some(old) = old.filter(|o| profile != 0 && *o != profile) else { return cards };
    let sig = (cards.iter().map(|(n, p)| (n.clone(), payload_hash(p))).collect::<Vec<_>>(), profile, account);
    static DONE: OnceLock<Mutex<std::collections::HashMap<(Vec<(String, u64)>, u64, Option<u64>), Vec<(String, Vec<u8>)>>>> = OnceLock::new();
    let done = DONE.get_or_init(Default::default);
    let keep = cards.len() > 1;
    if let Some(hit) = done.lock().ok().filter(|_| keep).and_then(|d| d.get(&sig).cloned()) {
        return hit;
    }
    let oracle = crate::vendor::oracle_path();
    let rekey = |name: &str, payload: &[u8]| -> anyhow::Result<(String, Vec<u8>)> {
        let (tag, at, new_name) = if name.starts_with("f0t0-") || name.starts_with("f2t0-") {
            (CONTACT_TAG, CONTACT_LINK_AT, account.map_or_else(|| name.to_string(), |a| format!("{}{a:016x}.bin", &name[..5])))
        } else if name.starts_with("f0t1-") || name.starts_with("f2t1-") {
            let tag = if name.starts_with("f0t1-") { PEER_VIEW_TAG } else { ROSTER_CARD_TAG };
            (tag, 0, format!("{}{profile:016x}.bin", &name[..5]))
        } else {
            return Ok((name.to_string(), payload.to_vec()));
        };
        let mut obj = crate::vendor::decode_object(&oracle, tag, payload, "rekey-card")?;
        let key = obj.get(at..at + 8).map(|b| u64::from_le_bytes(b.try_into().unwrap())).ok_or_else(|| anyhow::anyhow!("{name}: too short"))?;
        if key != old {
            return Ok((name.to_string(), payload.to_vec()));
        }
        obj[at..at + 8].copy_from_slice(&profile.to_le_bytes());
        if let Some(a) = account.filter(|_| tag == CONTACT_TAG) {
            obj[..8].copy_from_slice(&a.to_le_bytes());
        }
        let encoded = crate::vendor::encode(&oracle, tag, &obj, &crate::vendor::unique_name("rekey-card"))?.0;
        let back = crate::vendor::decode_object(&oracle, tag, &encoded, "rekey-card-check")?;
        anyhow::ensure!(back == obj, "{name}: the re-encoded card does not read back");
        Ok((new_name, encoded))
    };
    let out: anyhow::Result<Vec<_>> = cards.iter().map(|(n, p)| rekey(n, p)).collect();
    match out {
        Ok(out) => {
            if keep {
                tracing::warn!("      ⭐ roster cards: served under the profile SOID {profile:#x} (stored link key {old:#x})");
                if let Ok(mut d) = done.lock() {
                    d.insert(sig, out.clone());
                }
            }
            out
        }
        Err(e) => {
            tracing::warn!("      ⛔ roster cards: not rekeyed to the profile SOID ({e:#}); served as stored");
            cards
        }
    }
}

/// A roster card about to be pushed, as the client holds it: with `D1_ROSTER_CARDS_PROFILE_SOID=1` the
/// cards it was served are keyed to the profile SOID, so a later delta must carry that key too. The
/// mission-1 rifle's card deltas kept the fixtures' key, the client answered
/// `error.investment_server_object_instance_not_found` and left the game ("pony"). Returns `(key, payload)`.
pub fn card_as_served(name: &str, key: u64, payload: Vec<u8>) -> (u64, Vec<u8>) {
    let account = own_account();
    if account.is_none() && !roster_cards_profile_soid_enabled() {
        return (key, payload);
    }
    let profile = view(|s| s.chr().profile_soid).unwrap_or(0);
    card_keyed_to(profile, account, name, key, payload)
}

fn card_keyed_to(profile: u64, account: Option<u64>, name: &str, key: u64, payload: Vec<u8>) -> (u64, Vec<u8>) {
    let Some((name, payload)) = cards_keyed_to(profile, account, vec![(name.to_string(), payload)]).pop() else { return (key, Vec::new()) };
    let served = name.split_once('-').and_then(|(_, k)| u64::from_str_radix(k.trim_end_matches(".bin"), 16).ok());
    (served.unwrap_or(key), payload)
}

/// The select tile's object: family 3 / type 1, `0x80801954`, 2,688 B.
const SELECT_CARD_TAG: &str = "0x80801954";
// The peer view (`0x808017FD`, 2,632 B) and the select card (2,688 B) carry one shared block; mirrors
// d1-oracle `character::{PEER_BLOCK, OFF_STATS_BLOCK, BLOCK_SIZE, TRAILER_SIZE}` (this crate does not
// depend on d1-oracle).
const PEER_STRUCT: usize = 2632;
const SELECT_CARD_STRUCT: usize = 2688;
const PEER_BLOCK_AT: usize = 0x30;
const CARD_BLOCK_AT: usize = 0x68;
const SHARED_BLOCK: usize = 0xA08;
const SHARED_TRAILER: usize = 0x10;

/// The inverse of d1-oracle `to_peer_object`: the decoded peer view re-laid as the select card. The
/// card-only field at `[0x30, 0x68)` stays zero. None when `peer` is not 2,632 B.
fn select_card_from_peer(peer: &[u8]) -> Option<Vec<u8>> {
    if peer.len() != PEER_STRUCT
        || PEER_BLOCK_AT + SHARED_BLOCK + SHARED_TRAILER != PEER_STRUCT
        || CARD_BLOCK_AT + SHARED_BLOCK + SHARED_TRAILER != SELECT_CARD_STRUCT
    {
        return None;
    }
    let mut c = vec![0u8; SELECT_CARD_STRUCT];
    c[..PEER_BLOCK_AT].copy_from_slice(&peer[..PEER_BLOCK_AT]);
    c[CARD_BLOCK_AT..CARD_BLOCK_AT + SHARED_BLOCK + SHARED_TRAILER]
        .copy_from_slice(&peer[PEER_BLOCK_AT..PEER_BLOCK_AT + SHARED_BLOCK + SHARED_TRAILER]);
    Some(c)
}

/// The store character's own peer card in `cards`: `f0t1-<soid>.bin` when there is one, else the only
/// `f0t1-*` card. A store holds one character, and its seeded cards keep the roster fixture's link
/// key (`f0t1-d100000000000501.bin`, the key its 2/0 contact and 2/1 card also carry), not the SOID
/// the store keys the character by (`D1_CHARACTER_SOID`, 0x...0101). Two or more cards, none named
/// for `soid`: None.
fn own_peer_card(soid: u64, cards: &[(String, Vec<u8>)]) -> Option<&(String, Vec<u8>)> {
    let name = format!("f0t1-{soid:016x}.bin");
    if let Some(c) = cards.iter().find(|(n, _)| n.eq_ignore_ascii_case(&name)) {
        return Some(c);
    }
    let mut peers = cards.iter().filter(|(n, _)| n.starts_with("f0t1-"));
    match (peers.next(), peers.next()) {
        (Some(c), None) => Some(c),
        _ => None,
    }
}

/// The encoded select card (3/1) for the character `soid`, derived from its own peer card in `cards`
/// ([`own_peer_card`]). The derived copy is keyed by `soid` (the roster's cards keep their link key)
/// and, with `level`, carries that level (u32 at +0x68, f32 at +0x70: the peer's +0x30/+0x38 re-laid,
/// the fields [`set_card_level`] writes). None, with a warning naming why, when there is no such card
/// or a step fails.
fn select_card_from_cards(oracle: &str, soid: u64, cards: &[(String, Vec<u8>)], level: Option<u32>, light: Option<u32>) -> Option<Vec<u8>> {
    let Some((name, payload)) = own_peer_card(soid, cards) else {
        let n = cards.iter().filter(|(n, _)| n.starts_with("f0t1-")).count();
        tracing::warn!("      ⛔ character select: no peer card for {soid:#x} ({n} f0t1 card(s), none named for it); the 3/1 card stays as it was");
        return None;
    };
    let step = || -> anyhow::Result<Vec<u8>> {
        let peer = crate::vendor::decode_object(oracle, PEER_VIEW_TAG, payload, "select-card-peer")?;
        let mut card = select_card_from_peer(&peer)
            .ok_or_else(|| anyhow::anyhow!("the decoded peer card is {} B, not {PEER_STRUCT}", peer.len()))?;
        // The card must be the one its file name keys (the roster's link key): a card that decodes
        // to another SOID, or none, is not this character's.
        let at = u64::from_le_bytes(card[..8].try_into().expect("8 bytes"));
        let key = name.trim_end_matches(".bin").rsplit('-').next().and_then(|k| u64::from_str_radix(k, 16).ok());
        anyhow::ensure!(at != 0 && Some(at) == key, "the card's SOID {at:#x} is not the key its name carries ({name})");
        card[..8].copy_from_slice(&soid.to_le_bytes());
        if let Some(l) = level {
            card[0x68..0x6C].copy_from_slice(&l.to_le_bytes());
            card[0x70..0x74].copy_from_slice(&effective_rating(l, light).to_le_bytes());
        }
        Ok(crate::vendor::encode(oracle, SELECT_CARD_TAG, &card, &crate::vendor::unique_name("select-card"))?.0)
    };
    match step() {
        Ok(p) => Some(p),
        Err(e) => {
            tracing::warn!("      ⛔ character select: {name} did not become a 3/1 card ({e:#}); the 3/1 card stays as it was");
            None
        }
    }
}

/// The 3/1 card for the CURRENT store character, derived at serve time from its f0t1 roster card
/// (so a character stored before this existed is fixed too, and nothing is cached into
/// `Character.character`). `serving` is the character SOID the family-3 body is keyed by: the card
/// is derived only when it is the store's character. Its level is the store's: the profile's
/// character_level progression through the game's level curve ([`summarize`]), or that curve at
/// 0 XP before a profile was read. None without a store, on a mismatch, or when the derivation fails.
pub fn select_card_from_roster(serving: u64) -> Option<Vec<u8>> {
    let Some(soid) = view(|s| s.character_soid()).filter(|s| *s != 0) else {
        tracing::warn!("      ⛔ character select: no store character; the 3/1 card stays as it was");
        return None;
    };
    if soid != serving {
        tracing::warn!("      ⛔ character select: the store's character is {soid:#x} but family 3 is served for {serving:#x}; the 3/1 card stays as it was");
        return None;
    }
    current_store()?.lock().ok().and_then(|mut s| select_card(&mut s))
}

/// [`select_card_from_roster`] on a locked store, for the Guardian who plays in it.
fn select_card(s: &mut Store) -> Option<Vec<u8>> {
    let cards = cards_following_emblem(s);
    let cards = cards_following_level(s, cards);
    select_card_from_cards(&crate::vendor::oracle_path(), s.character_soid(), &cards, store_level(s), store_gear_light(s))
}

/// The current player's Guardians on the select screen beside the one who plays, `serving`: each one's SOID and 3/1 card.
/// Empty without a store, or when `serving` is not its character.
pub fn other_guardians(serving: u64) -> Vec<(u64, Option<Vec<u8>>)> {
    let Some(Ok(mut s)) = current_store().map(Mutex::lock) else { return Vec::new() };
    if s.character_soid() != serving {
        return Vec::new();
    }
    let others: Vec<u64> = s.guardians().into_iter().filter(|c| *c != serving).collect();
    others.into_iter().map(|c| (c, s.as_guardian(c, |s| s.chr().character.clone().or_else(|| select_card(s))).flatten())).collect()
}

/// The current player's Guardians as the account lists them; only `serving` without a store.
pub fn guardian_list(serving: u64) -> Vec<u64> {
    view(|s| s.guardians()).filter(|l| l.contains(&serving)).unwrap_or_else(|| vec![serving])
}

/// The character SOID of the Guardian who plays, for the player whose own is `own`. None without a store.
pub fn playing(own: u64) -> Option<u64> {
    view(|s| (s.own == own).then_some(s.character)).flatten()
}

/// `D1_EQUIP_FOLLOWS_PUSH=1`: an equip that reaches the client as a profile push (the item manager's)
/// is followed into the in-world loadout, as the game's own equip (403) is.
fn equip_follows_push() -> bool {
    std::env::var("D1_EQUIP_FOLLOWS_PUSH").is_ok_and(|v| v == "1")
}

/// The instance a profile object wears in equipped entry `i` (0 = none).
pub(crate) fn equipped_at(object: &[u8], i: usize) -> u64 {
    let p = layout::EQUIPPED + 8 * i;
    object.get(p..p + 8).map_or(0, |b| u64::from_le_bytes(b.try_into().expect("8 bytes")))
}

/// The `(instance, content, equipped entry)` that `after` equips and `before` did not.
fn newly_equipped(before: &[u8], after: &[u8]) -> Vec<(u64, u16, usize)> {
    (0..20)
        .filter(|&i| equipped_at(after, i) != equipped_at(before, i))
        .filter_map(|i| {
            let instance = equipped_at(after, i);
            let (content, index) = crate::vendor::equipped_entry(after, instance)?;
            (index == i).then_some((instance, content, index))
        })
        .collect()
}

/// Decode `payload` with the client's codec off the caller's task, then adopt it. `follow_equips`:
/// the equips it made are followed into the in-world loadout.
fn decode_later(payload: Vec<u8>, follow_equips: bool) {
    let who = crate::players::current();
    std::thread::spawn(move || crate::players::run_as(who, || {
        let oracle = crate::vendor::oracle_path();
        let mut follow = Vec::new();
        match crate::vendor::decode_object(&oracle, "0x80801743", &payload, "store-profile") {
            Ok(obj) => with("profile", |s| {
                let (events, equips) = s.adopt_pushed(&payload, obj)?;
                if follow_equips {
                    follow = equips;
                }
                if events.iter().any(|e| e.contains("completed") || e.contains("unlock")) {
                    s.save("profile decoded: a completion")?;
                } else {
                    s.touch("profile decoded");
                }
                Ok(events)
            }),
            Err(e) => {
                tracing::warn!("      ⛔ player store: the delivered profile did not decode ({e:#}); its summary waits");
                return;
            }
        }
        // The adopted object may lack the store's reputation (a completion's reward row, a grant
        // made while it was undecoded, an older payload): push the folded profile.
        if let Err(e) = push_profile("profile decoded: reputation folded in") {
            tracing::warn!("      ⛔ player store: the reputation push failed ({e:#})");
        }
        // One at a time, and only what is still worn: a later push may have replaced it meanwhile.
        static FOLLOW: Mutex<()> = Mutex::new(());
        let _one = FOLLOW.lock().unwrap_or_else(|e| e.into_inner());
        for (instance, content, index) in follow {
            if view(|s| s.chr().profile_object.as_ref().is_some_and(|o| equipped_at(o, index) != instance)).unwrap_or(false) {
                continue;
            }
            match follow_equip(instance, content, index) {
                Ok(w) => tracing::warn!("      ⭐⭐ EQUIP LOADOUT (profile push): {w}"),
                Err(e) => tracing::warn!("      ⛔ equip by profile push: the in-world loadout did not follow ({e:#}); it follows at the next sign-on"),
            }
        }
    }));
}

/// [`Store::unsent_items`] of the current player; none without the store.
pub fn unsent_items() -> Vec<(u64, Vec<u8>)> {
    view(Store::unsent_items).unwrap_or_default()
}

/// [`Store::mark_sent`] for the current player, after the write that carried them.
pub fn items_sent<'a>(items: impl IntoIterator<Item = (u64, &'a [u8])>) {
    if let Some(Ok(mut s)) = current_store().map(Mutex::lock) {
        s.mark_sent(items);
    }
}

/// Whether the responder itself wrote this profile to the current player's push file (else a tool did).
pub fn own_push(payload: &[u8]) -> bool {
    profile_push_file()
        .is_some_and(|p| OWN_PUSHES.lock().unwrap_or_else(|e| e.into_inner()).get(&p).is_some_and(|sent| sent.iter().any(|s| s == payload)))
}

/// A profile push the client received (`D1_PROFILE_PUSH_FILE`, with its optional item).
pub fn note_profile_delivered(payload: &[u8], item: Option<(u64, &[u8])>) {
    let mut decode = false;
    // The responder's own push: the store has this profile, or a newer one saved while the push waited.
    let own = own_push(payload);
    with("profile push", |s| {
        decode = !own && s.set_profile(payload, "push");
        if let Some((soid, element)) = item {
            // The responder's own item came from the store, which may have changed it since: only a missing one is added.
            if !(own && s.chr().items.iter().any(|i| i.soid == soid)) {
                s.put_item(soid, element); // ignores an empty element
                s.unsent.remove(&soid); // it came from the client's own push
            }
        }
        if decode || item.is_some() {
            s.save(&format!("profile push ({} B{})", payload.len(), item.map(|i| format!(", item {:#x}", i.0)).unwrap_or_default()))?;
        }
        Ok(Vec::new())
    });
    if decode {
        decode_later(payload.to_vec(), equip_follows_push());
    }
    // A new item's art and default dyes, looked up now rather than when it is first equipped
    // (the first equip of a just-given item waited ~1.3 s for them).
    if let Some((_, element)) = item.filter(|(_, e)| !e.is_empty()) {
        let element = element.to_vec();
        let class = std::env::var("D1_CHARACTER_CLASS").ok().and_then(|v| v.trim().parse().ok()).unwrap_or(0u8);
        std::thread::spawn(move || {
            let oracle = crate::vendor::oracle_path();
            if let Ok(found) = art_lookup(&oracle, &[element], class) {
                for content in found.keys() {
                    let _ = default_dyes(&oracle, *content);
                }
            }
        });
    }
}

/// An account push the client received (`D1_ACCOUNT_PUSH_FILE`).
pub fn note_account_delivered(payload: &[u8]) {
    with("account push", |s| {
        if s.record.account.payload.as_deref() != Some(payload) {
            s.record.account.payload = Some(payload.to_vec());
            s.save(&format!("account push ({} B)", payload.len()))?;
        }
        Ok(Vec::new())
    });
}

/// Store each `(soid, element)` the responder changed as it served it (`D1_ITEM_GRIDS_ON_SERVE`),
/// so the 801/802 handlers read what the client was given, then save once. One save for the whole
/// sign-on serve: a save per item (one fsync each) took 34 s on a busy disk in lab run lg1, past
/// the client's investment timeout. Nothing to store: no save.
pub fn note_served_items(items: &[(u64, Vec<u8>)], why: &str) {
    if items.is_empty() {
        return;
    }
    with(why, |s| {
        put_served_items(s, items, why)?;
        Ok(Vec::new())
    });
}

/// [`note_served_items`] on a given store.
fn put_served_items(s: &mut Store, items: &[(u64, Vec<u8>)], why: &str) -> anyhow::Result<()> {
    for (soid, element) in items {
        s.put_item(*soid, element);
    }
    let keys: Vec<String> = items.iter().map(|(k, _)| format!("{k:#x}")).collect();
    s.save(&format!("{why}: {} item(s) {}", items.len(), keys.join(" ")))
}

/// A loot grant the client received: the item, the profile after it, and the peer cards pushed
/// with it (`D1_LOOT_GRANT_ROSTER`'s type-1 cards).
pub fn note_loot_grant(soid: u64, element: &[u8], profile: Option<&[u8]>) {
    let mut decode = None;
    with("loot grant", |s| {
        s.put_item(soid, element);
        s.unsent.remove(&soid); // noted once delivered
        if let Some(p) = profile {
            if s.set_profile(p, "loot") {
                decode = Some(p.to_vec());
            }
        }
        // A created Guardian keeps its own peer card: `grant_equipment` writes the pickup's weapon
        // onto it. Putting the fixture's card here replaced the Guardian's look and gear with the
        // tutorial Titan's (a created Hunter turned into the Titan at the rifle).
        if let Some(dir) = std::env::var("D1_LOOT_GRANT_ROSTER").ok().filter(|d| !d.is_empty()).filter(|_| !pickup_keeps_own_cards(create_if_new(), s.chr().created)) {
            let cards: Vec<_> = read_roster_dir(&dir).unwrap_or_default().into_iter()
                .filter(|(n, _)| n.split_once('-').map(|(h, _)| h.ends_with("t1")).unwrap_or(false)).collect();
            s.put_cards(cards);
        }
        s.save(&format!("loot grant {soid:#x}"))?;
        Ok(Vec::new())
    });
    if let Some(p) = decode {
        decode_later(p, false);
    }
}

/// Whether a loot grant leaves the stored peer cards alone: only for a Guardian made through character
/// creation (`created`) under `D1_CREATE_IF_NEW`, whose card holds its own look and gear. Any other character
/// has the grant's cards put in as before.
pub fn pickup_keeps_own_cards(create_if_new: bool, created: bool) -> bool {
    create_if_new && created
}

/// With `D1_CREATED_FIXTURES` (a session any Guardian plays): whether this one finished A Guardian
/// Rises before, so its replay does not hand out the tutorial rifle and profile again.
pub fn pickup_already_had() -> bool {
    created_fixtures().is_some() && view(|s| s.chr().completions.contains_key(&164)).unwrap_or(false)
}

/// An echo retry or a second visit must not replace an equipped primary.
pub fn already_armed() -> bool {
    view(|s| s.chr().profile_object.as_deref().is_some_and(|obj| {
        crate::vendor::equipped_index(2).is_some_and(|slot| equipped_at(obj, slot) != 0)
    })).unwrap_or(false)
}

/// The tutorial rifle's element at `D1_STARTER_ITEM_LEVEL`, for a Guardian below level 40: its grant
/// file holds level 40 (#1432). Off, or an element the codec cannot read: as given.
pub fn pickup_at_starter_level(wire: Vec<u8>) -> Vec<u8> {
    let guardian = view(store_level).flatten();
    let Some(level) = crate::content::starter_item_level().filter(|_| guardian.is_some_and(|l| l < 40)) else { return wire };
    at_item_level(&wire, level).unwrap_or_else(|e| {
        tracing::warn!("      ⛔ D1_STARTER_ITEM_LEVEL: the pickup keeps its level: {e:#}");
        wire
    })
}

/// An encoded item element at item level `level`, curve offset 0.
fn at_item_level(wire: &[u8], level: i32) -> anyhow::Result<Vec<u8>> {
    use crate::investment::snapshot::element as el;
    let mut item = d1_rsat::decode(ITEM_ELEMENT_TAG, wire)?.object;
    anyhow::ensure!(item.len() >= el::CURVE_OFFSET + 2, "the decoded element is {} bytes", item.len());
    el::set_i32(&mut item, el::LEVEL, level);
    item[el::CURVE_OFFSET..el::CURVE_OFFSET + 2].copy_from_slice(&0i16.to_le_bytes());
    Ok(d1_rsat::encode(ITEM_ELEMENT_TAG, &item)?.payload)
}

/// Whether these eight bytes are the SOID of an object of ours (the `0xD100_...` range).
fn is_item_soid(word: &[u8]) -> bool {
    word.len() == 8 && word[4..] == 0xD100_0000u32.to_le_bytes()
}

/// The pickup's change to a profile object, applied to the character's current one: every byte the
/// grant's profile (`after`) changes from the profile it was built against (`base`) is set in
/// `current`, unless the store has changed that byte itself, which it keeps. An item's SOID is one
/// value: it is taken or kept whole, as a mix of two names no item and the client crashes looking it
/// up (#670). Returns the object and how many bytes were applied and kept.
pub fn apply_pickup(current: &[u8], base: &[u8], after: &[u8]) -> (Vec<u8>, usize, usize) {
    let mut out = current.to_vec();
    let (mut applied, mut kept) = (0, 0);
    let len = base.len().min(after.len()).min(current.len());
    for i in 0..len {
        if base[i] != after[i] {
            let word = i & !7..((i & !7) + 8).min(len);
            let soid = [current, after].iter().any(|o| is_item_soid(&o[word.clone()]));
            if current[i] == base[i] && (!soid || current[word.clone()] == base[word]) {
                out[i] = after[i];
                applied += 1;
            } else {
                kept += 1;
            }
        }
    }
    (out, applied, kept)
}

/// `D1_LIGHT_FROM_GEAR`: an encoded profile about to be served, without its stat override (decode,
/// clear, encode). Off, already clear, or a decode/encode failure: the payload as it is.
pub fn profile_without_override(payload: Vec<u8>) -> Vec<u8> {
    if !light_from_gear() {
        return payload;
    }
    let oracle = crate::vendor::oracle_path();
    let mut obj = match crate::vendor::decode_object(&oracle, "0x80801743", &payload, &crate::vendor::unique_name("light-out-in")) {
        Ok(o) => o,
        Err(e) => {
            tracing::warn!("      ⛔ profile: did not decode ({e:#}); served with its Light override");
            return payload;
        }
    };
    if !clear_stat_override(&mut obj) {
        return payload;
    }
    match crate::vendor::encode(&oracle, "0x80801743", &obj, &crate::vendor::unique_name("light-out")) {
        Ok((encoded, _)) => {
            log_light_override_off();
            encoded
        }
        Err(e) => {
            tracing::warn!("      ⛔ profile: re-encoding without the Light override failed ({e:#}); served as it was");
            payload
        }
    }
}

/// A mission pickup's fixture payload as the Guardian who plays gets it: the item `soid` under an instance of its own
/// ([`fixture_instance`]). The first Guardian's, and one without a store, is the fixture's.
pub fn own_pickup(soid: u64, payload: Vec<u8>) -> Vec<u8> {
    swap_ids(payload, &[(soid, own_pickup_soid(soid))])
}

pub fn own_pickup_soid(soid: u64) -> u64 {
    fixture_instance(soid, view(|s| s.chr().made()).unwrap_or(0))
}

/// F43 (run agr20): with the store on, a loot grant's fixture profile replaced the character's
/// profile, from which the store had moved on (the started activity's field [6], pushed as the
/// family-4 delta before it), and the client crashed applying it. The pickup is instead the change
/// between the profile the grant's was built against (`D1_PROFILE_FILE`, the seed) and the grant's
/// profile (the pending record cleared, the item in its slot and bucket, the slot's completion),
/// applied to the store's current profile object and re-encoded. None when the store is off or an
/// object is unavailable: the grant then sends its fixture profile as before.
pub fn loot_grant_profile(grant: &[u8]) -> Option<Vec<u8>> {
    let m = current_store()?;
    let _turn = or_go_on(crate::vendor::save_turn(), "a mission pickup");
    let seed_path = Sources::for_created().profile_file.filter(|p| !p.trim().is_empty())?;
    let seed = std::fs::read(&seed_path).ok()?;
    let oracle = crate::vendor::oracle_path();
    let decode = |payload: &[u8], name: &str| {
        crate::vendor::decode_object(&oracle, "0x80801743", payload, &crate::vendor::unique_name(name))
    };
    let (base, after) = match (decode(&seed, "grant-base"), decode(grant, "grant-after")) {
        (Ok(a), Ok(b)) if a.len() == b.len() => (a, b),
        (a, b) => {
            tracing::warn!("      ⛔ player store: the loot grant's profile pair did not decode alike ({:?}, {:?}); its fixture profile goes out",
                           a.err().map(|e| e.to_string()), b.err().map(|e| e.to_string()));
            return None;
        }
    };
    let mut s = m.lock().ok()?;
    let current = match s.chr().profile_object.clone() {
        Some(o) => o,
        None => decode(s.chr().profile.as_deref()?, "grant-current").ok()?,
    };
    if current.len() != base.len() {
        tracing::warn!("      ⛔ player store: the character's profile object is {} bytes, the grant's {}; its fixture profile goes out",
                       current.len(), base.len());
        return None;
    }
    let (mut obj, applied, kept) = apply_pickup(&current, &base, &after);
    for slot in 0..PROFILE_SLOT_COUNT {
        let e = crate::vendor::PROFILE_SLOTS + 32 * slot as usize;
        if obj[e..e + 0x14] != current[e..e + 0x14] && crate::vendor::profile_entry(&obj, slot).0 != 0xFFFF {
            crate::vendor::stamp_slot(&mut obj, slot);
        }
    }
    s.chr_mut().profile_object = Some(obj);
    if let Err(e) = reencode(&mut s) {
        tracing::warn!("      ⛔ player store: the picked-up profile did not encode ({e:#}); its fixture profile goes out");
        return None;
    }
    s.chr_mut().profile_source = "loot".into();
    tracing::warn!("      💾 player store: the pickup applied to the character's profile ({applied} bytes; {kept} the store had changed kept) (F43)");
    s.chr().profile.clone()
}

/// A change that can't be asked for again goes ahead without its turn (it may then be overwritten, and says so).
fn or_go_on(turn: anyhow::Result<crate::vendor::SaveTurn>, what: &str) -> Option<crate::vendor::SaveTurn> {
    turn.map_err(|e| tracing::warn!("      ⛔ {what}: {e:#}; saved without waiting longer")).ok()
}

/// Write a vendor change through (vendor.rs, after it wrote the pushes).
fn note_vendor(c: VendorCommit) {
    with("vendor", |s| s.commit_vendor(c));
}

/// Save a vendor change, then push it: a profile alone goes out as the store has it, so it must be saved first.
/// Its place among the push writers is taken before the save, so no other push can name a bought item before the item
/// is sent; it waits for that place only after the save turn is given back.
pub fn commit_and_push(c: VendorCommit) {
    let Some(push) = profile_push_file() else { return note_vendor(c) };
    let turn = push_writer(&push).reserve();
    let (payload, added, what) = (c.profile_payload.clone(), c.added.clone(), c.what.clone());
    note_vendor(c);
    crate::vendor::save_turn_over();
    turn.wait_to_push(&push);
    if let Err(e) = write_push_locked(&turn, &push, &payload, added.as_ref().map(|(soid, element)| (*soid, element.as_slice()))) {
        tracing::warn!("      ⛔ {what}: saved, but its push was not written ({e:#}); it is served at the next sign-on");
    }
}

/// What vendor.rs starts from. None when the store is off; `profile` None means the knob's object
/// (`D1_VENDOR_PROFILE_OBJ`), as before the store, while the served profile is still the seed.
pub struct VendorSeed {
    pub profile: Option<Vec<u8>>,
    pub slots: BTreeMap<u16, (u16, u32)>,
    pub slot_instances: BTreeMap<u16, u64>,
    pub next_item_soid: Option<u64>,
    pub refunds: Vec<Refund>,
}

pub fn vendor_seed() -> Option<VendorSeed> {
    let (object, payload, source, slots, slot_instances, next, refunds) = view(|s| {
        let c = s.chr();
        (c.profile_object.clone(), c.profile.clone(), c.profile_source.clone(), s.record.account.slots.clone(),
         s.record.account.slot_instances.clone(), s.record.account.next_item_soid, s.record.account.refunds.clone())
    })?;
    let profile = match (object, payload) {
        (Some(o), _) => Some(o),
        (None, _) if source.starts_with("seed") => None,
        (None, Some(p)) => match crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801743", &p, "store-vendor-seed") {
            Ok(o) => Some(o),
            Err(e) => {
                tracing::warn!("      ⛔ player store: the stored profile did not decode for the vendor state ({e:#})");
                None
            }
        },
        (None, None) => None,
    };
    Some(VendorSeed { profile, slots, slot_instances, next_item_soid: next, refunds })
}

// ── control commands ────────────────────────────────────────────────────────────────────────

/// One `D1_STORE_CONTROL` command.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Command {
    /// The character enters an activity (field [6]).
    Activity(u16),
    /// XP from the server (character_level, then prestige).
    Xp(u32),
    /// `set-xp N`: character_level progress set to N (not added); the peer view's and the character
    /// record's level follow (item manager, 14 Nov).
    SetXp(u32),
    /// `subclass-xp N`: the equipped subclass item's own progression (element +0x38) set to N.
    SubclassXp(u32),
    /// `account-stack SLOT CONTENT N`: an account inventory slot (Glimmer 308, Silver 309, Legendary
    /// Marks 310, ...) holds N of CONTENT (0 empties it); the account is pushed (item manager).
    AccountStack(u16, u16, u32),
    /// The activity completes: field [6], the rewards table's subs and XP.
    Complete(u16),
    /// The activity completes aside: its subs and XP, with field [6] left on the current activity
    /// (the lab's remap stand-in, `D1_STORE_SEED_COMPLETED`).
    CompleteAside(u16),
    /// No current activity: field [6] = `ffff` (the live reset after a cinematic's 8).
    ClearActivity,
    /// The activity's completion subs back to 0 (`progression::uncomplete`).
    Uncomplete(u16),
    /// `discovered SUB`: a gold chest the character opened or a Calcified Fragment they found, by its byte in the profile's field [11]; it stays away.
    Discovered(u16),
    /// `found SUB`: something found once in the open world (a dead Ghost), by its byte in the account's field [10].
    Found(u16),
    /// `medal NAME [in=PLAYLIST]`: a strike medal, an Orb of Light or another word of the activity host's for what the character
    /// did, and the hash of the playlist it was in (0: none).
    Medal(String, u32),
    /// `uncompleted CHARACTER ACTIVITY_HASH`: the activity no longer completed on the character
    /// (its completion subs cleared, its completion record dropped); XP stays. The patrol launch
    /// uses it so the sign-in launches A Guardian Rises (served as the patrol) instead of orbit.
    Uncompleted(crate::rewards::remote::GrantTarget, u32),
    /// The activity's completion subs set again, with no XP (`complete_aside` without the row's XP).
    Recomplete(u16),
    /// `recompleted CHARACTER ACTIVITY_HASH`: undo `uncompleted` - the completion subs and record
    /// back, with no XP, reputation or unlocks (the first completion paid them). The orbit launch
    /// uses it, so switching between orbit and patrol launches never pays a mission twice.
    Recompleted(crate::rewards::remote::GrantTarget, u32),
    Checkpoint(u16, String),
    /// `checkpoint N -` or `clear-checkpoint N`: a full clear spends the checkpoint.
    ClearCheckpoint(u16),
    /// `lockout N ENCOUNTER week=W`: the encounter's loot was paid in reset week W.
    Lockout(u16, String, u64),
    Reputation(String, u32),
    /// `give HASH [QTY]`: any item, by its manifest hash, into the character's inventory at no
    /// cost, delivered as a purchase is (`vendors::purchase::give`, `vendor::give_item`).
    Give(u32, u32),
    /// `transfer 0xINSTANCE to-vault|from-vault` or `transfer CONTENT to-vault|from-vault [QTY]` (a stack; all of it
    /// without QTY): between the character and the vault, by the rules of the game's own 405 (`vendor::transfer_item`).
    Transfer { instance: u64, content: u16, dir: crate::inventory_ops::Direction, quantity: u32 },
    /// `objective ITEM_HASH SLOT VALUE`: a held bounty's or quest step's objective SLOT set to VALUE
    /// (absolute) and that item pushed (`investment::bounties::set_objective`, #1228).
    Objective(u32, usize, u32),
    Unlock { add: Vec<u16>, clear: Vec<u16> },
    /// `grant CHARACTER ACTIVITY_HASH OUTCOME ...` from the activity host (`rewards::remote`).
    Grant(crate::rewards::remote::GrantCommand),
    /// `handoff CHARACTER ACTIVITY_INDEX [from=HASH] [hash=HASH]` (stream O2, `rewards::remote`).
    HandOff(crate::rewards::remote::HandOffCommand),
    /// `completed CHARACTER ACTIVITY_HASH [aside]`: the activity host's scripts completed the
    /// activity (`activity_complete`); `complete` for the player the target names, now (run fg2h).
    /// `aside` (the lab's remap stand-in, run fg2i) keeps field [6] on the served activity.
    Completed(crate::rewards::remote::GrantTarget, u32, bool),
    /// `kill CHARACTER [count=N]`: the activity host reports N (1..=100) enemy kills by the player;
    /// the store pays `D1_KILL_XP` for each to the character and its equipped items, and pushes.
    Kill(crate::rewards::remote::GrantTarget, Vec<crate::investment::husk::Kills>),
    /// `drop CHARACTER SERIAL ID`: the activity host reports one of the player's kills; the store may
    /// leave a drop for it in the profile (`D1_ENEMY_DROPS`, `rewards::enemy_drops`).
    Drop(crate::rewards::remote::GrantTarget, u32, u64, Vec<u32>),
    /// `spend CHARACTER ITEM_HASH [N]`: the activity host took N (1) of a stack the player presented somewhere (a rune at
    /// the Court of Oryx, `investment::runes`).
    Spend(crate::rewards::remote::GrantTarget, u32, u32),
    /// `started CHARACTER ACTIVITY_HASH`: the activity host served the activity at the join; field
    /// [6] names it, completed 0, as the live host's profile push at the join did (run fg2j).
    Started(crate::rewards::remote::GrantTarget, u32),
    /// `ended CHARACTER ACTIVITY_HASH`: a cinematic-only activity ended (its 8); field [6] = `ffff`
    /// if it still names that activity, pushed with the reply to the client's next 104 (run fg2j).
    Ended(crate::rewards::remote::GrantTarget, u32),
    /// `subclass CHARACTER ACTIVITY_HASH`: the quest mission is past the film that gives the class's third subclass
    /// ([`crate::rewards::mission_items`]).
    Subclass(crate::rewards::remote::GrantTarget, u32),
    WrathCache(crate::rewards::remote::GrantTarget, u32),
    /// `start-over`: every character leaves the record and creation is offered again (`D1_CREATE_IF_NEW`).
    StartOver,
    /// D1 `talent SOID NODE`: choose a talent node (a weapon's sight, scope or perk; a subclass's
    /// ability) on a held item, exactly as the game's 802 does ([`apply_talent_node`]).
    Talent(u64, u8),
    /// `refit INSTANCE`: a worn item's look, perks and stats are written and pushed again ([`refit`]; `D1_CUSTOM_ITEMS`).
    Refit(u64),
    /// `as CHARACTER COMMAND...`: the command runs on that character's store, as `completed` does
    /// (`target_store`); a character no player of this responder has is refused, never the host's store.
    As(crate::rewards::remote::GrantTarget, Box<Command>),
}

pub fn parse_command(line: &str) -> anyhow::Result<Command> {
    let f: Vec<&str> = line.split_whitespace().collect();
    let num = |i: usize| -> anyhow::Result<u32> {
        f.get(i).ok_or_else(|| anyhow::anyhow!("{line:?}: missing argument {i}"))?.parse().map_err(|e| anyhow::anyhow!("{line:?}: {e}"))
    };
    Ok(match f.first().copied() {
        Some("as") => {
            anyhow::ensure!(f.len() >= 3, "{line:?}: as takes CHARACTER COMMAND");
            anyhow::ensure!(f[2] != "as", "{line:?}: as does not nest");
            let target = crate::rewards::remote::parse_target(f[1]).map_err(|e| anyhow::anyhow!("{line:?}: CHARACTER: {e}"))?;
            Command::As(target, Box::new(parse_command(&f[2..].join(" "))?))
        }
        Some("start-over") => {
            anyhow::ensure!(f.len() == 1, "{line:?}: start-over takes no argument");
            Command::StartOver
        }
        Some("talent") => {
            anyhow::ensure!(f.len() == 3, "{line:?}: talent takes SOID NODE");
            let soid = u64::from_str_radix(f[1].trim_start_matches("0x"), 16).map_err(|e| anyhow::anyhow!("{line:?}: SOID: {e}"))?;
            let node = num(2)?;
            anyhow::ensure!(node < 36, "{line:?}: NODE is 0 to 35");
            Command::Talent(soid, node as u8)
        }
        Some("refit") => {
            anyhow::ensure!(f.len() == 2, "{line:?}: refit takes INSTANCE");
            Command::Refit(u64::from_str_radix(f[1].trim_start_matches("0x"), 16).map_err(|e| anyhow::anyhow!("{line:?}: INSTANCE: {e}"))?)
        }
        Some("activity") if f.get(1..) == Some(&["-"][..]) => Command::ClearActivity,
        Some("activity") => Command::Activity(num(1)? as u16),
        Some("set-xp") => Command::SetXp(num(1)?),
        Some("subclass-xp") => Command::SubclassXp(num(1)?),
        Some("account-stack") => {
            anyhow::ensure!(f.len() == 4, "{line:?}: account-stack takes SLOT CONTENT N");
            let (slot, content) = (num(1)?, num(2)?);
            anyhow::ensure!(slot <= u32::from(u16::MAX) && content <= u32::from(u16::MAX), "{line:?}: SLOT and CONTENT are 16-bit");
            Command::AccountStack(slot as u16, content as u16, num(3)?)
        }
        Some("xp") => Command::Xp(num(1)?),
        Some("complete") => Command::Complete(num(1)? as u16),
        Some("checkpoint") if f.get(2..) == Some(&["-"][..]) => Command::ClearCheckpoint(num(1)? as u16),
        Some("checkpoint") => Command::Checkpoint(num(1)? as u16, f.get(2..).map(|r| r.join(" ")).unwrap_or_default()),
        Some("clear-checkpoint") => Command::ClearCheckpoint(num(1)? as u16),
        Some("lockout") => {
            let week = f.get(3).and_then(|w| w.strip_prefix("week=")).and_then(|w| w.parse().ok())
                .filter(|_| f.len() == 4)
                .ok_or_else(|| anyhow::anyhow!("{line:?}: lockout takes N ENCOUNTER week=W"))?;
            Command::Lockout(num(1)? as u16, f[2].to_string(), week)
        }
        Some("kill") => {
            let (of, f) = kill_facts(&f, line)?;
            let mut playlist = 0;
            let (who, count) = match f {
                [_, who] => (who, 1),
                [_, who, p] if p.starts_with("in=0x") => {
                    playlist = u32::from_str_radix(&p[5..], 16).map_err(|e| anyhow::anyhow!("{line:?}: {p}: {e}"))?;
                    (who, 1)
                }
                [_, who, c] => {
                    let n = c.strip_prefix("count=").and_then(|n| n.parse::<u32>().ok()).filter(|n| (1..=100).contains(n));
                    (who, n.ok_or_else(|| anyhow::anyhow!("{line:?}: count is 1 to 100"))?)
                }
                _ => anyhow::bail!("{line:?}: kill takes CHARACTER [count=N | in=PLAYLIST] [of=N,N]"),
            };
            Command::Kill(crate::rewards::remote::parse_target(who).map_err(|e| anyhow::anyhow!("{line:?}: {e:#}"))?, vec![crate::investment::husk::Kills { count, of, playlist }])
        }
        Some("drop") => {
            let (of, f) = kill_facts(&f, line)?;
            let [_, who, serial, id] = f else { anyhow::bail!("{line:?}: drop takes CHARACTER SERIAL ID [of=N,N]") };
            let hex = |w: &str| u64::from_str_radix(w.trim_start_matches("0x"), 16).map_err(|e| anyhow::anyhow!("{line:?}: {w}: {e}"));
            let serial = u32::try_from(hex(serial)?).map_err(|_| anyhow::anyhow!("{line:?}: SERIAL is 32-bit"))?;
            Command::Drop(crate::rewards::remote::parse_target(who).map_err(|e| anyhow::anyhow!("{line:?}: {e:#}"))?, serial, hex(id)?, of)
        }
        Some("spend") => {
            anyhow::ensure!((3..=4).contains(&f.len()), "{line:?}: spend takes CHARACTER ITEM_HASH [N]");
            let who = crate::rewards::remote::parse_target(f[1]).map_err(|e| anyhow::anyhow!("{line:?}: {e:#}"))?;
            let n = if f.len() == 4 { num(3)? } else { 1 };
            anyhow::ensure!(n > 0, "{line:?}: N is 1 or more");
            Command::Spend(who, num(2)?, n)
        }
        Some("grant") => Command::Grant(crate::rewards::remote::parse(&f[1..]).map_err(|e| anyhow::anyhow!("{line:?}: {e:#}"))?),
        Some("handoff") => Command::HandOff(crate::rewards::remote::parse_handoff(&f[1..]).map_err(|e| anyhow::anyhow!("{line:?}: {e:#}"))?),
        Some(word @ ("completed" | "started" | "ended" | "uncompleted" | "recompleted" | "subclass" | "wrath-cache")) => {
            let (who, hash, aside) = match (word, f.as_slice()) {
                (_, [_, who, hash]) => (who, hash, false),
                ("completed", [_, who, hash, "aside"]) => (who, hash, true),
                _ => anyhow::bail!("{line:?}: {word} takes CHARACTER ACTIVITY_HASH{}", if word == "completed" { " [aside]" } else { "" }),
            };
            let target = crate::rewards::remote::parse_target(who).map_err(|e| anyhow::anyhow!("{line:?}: {e:#}"))?;
            let hash = hash.strip_prefix("0x").map_or_else(|| hash.parse::<u32>().ok(), |h| u32::from_str_radix(h, 16).ok())
                .ok_or_else(|| anyhow::anyhow!("{line:?}: {hash:?} is not a 32-bit hash"))?;
            match word {
                "completed" => Command::Completed(target, hash, aside),
                "started" => Command::Started(target, hash),
                "subclass" => Command::Subclass(target, hash),
                "wrath-cache" => Command::WrathCache(target, hash),
                "uncompleted" => Command::Uncompleted(target, hash),
                "recompleted" => Command::Recompleted(target, hash),
                _ => Command::Ended(target, hash),
            }
        }
        Some("discovered") => {
            let sub = num(1)?;
            anyhow::ensure!((276..=295).contains(&sub) || (1081..=1130).contains(&sub), "{line:?}: the gold chests' bytes are 276 to 295, the Calcified Fragments' 1081 to 1130");
            Command::Discovered(sub as u16)
        }
        Some("found") => {
            let sub = num(1)?;
            let sub = u16::try_from(sub).ok().filter(|s| crate::acquired::can_be_found(*s));
            Command::Found(sub.ok_or_else(|| anyhow::anyhow!("{line:?}: no such thing to find (found-flags.tsv)"))?)
        }
        Some("medal") => match f.as_slice() {
            [_, name] => Command::Medal(name.to_string(), 0),
            [_, name, at] => Command::Medal(name.to_string(), at.strip_prefix("in=0x").and_then(|h| u32::from_str_radix(h, 16).ok())
                .ok_or_else(|| anyhow::anyhow!("{line:?}: in= takes a playlist's 0x hash"))?),
            _ => anyhow::bail!("{line:?}: medal takes NAME [in=PLAYLIST]"),
        },
        Some("reputation") => Command::Reputation(f.get(1).ok_or_else(|| anyhow::anyhow!("{line:?}: no progression"))?.to_string(), num(2)?),
        Some("give") => {
            anyhow::ensure!((2..=3).contains(&f.len()), "{line:?}: give takes HASH [QTY]");
            let hash = f[1].strip_prefix("0x").map_or_else(|| f[1].parse::<u32>().ok(), |h| u32::from_str_radix(h, 16).ok())
                .ok_or_else(|| anyhow::anyhow!("{line:?}: {:?} is not a 32-bit item hash", f[1]))?;
            let quantity = if f.len() == 3 { num(2)? } else { 1 };
            let cap = crate::vendors::purchase::GIVE_MAX_QUANTITY;
            anyhow::ensure!((1..=cap).contains(&quantity), "{line:?}: QTY is 1 to {cap}");
            Command::Give(hash, quantity)
        }
        Some("transfer") => {
            use crate::inventory_ops::Direction;
            let [_, what, dir, rest @ ..] = f.as_slice() else { anyhow::bail!("{line:?}: transfer takes 0xINSTANCE|CONTENT to-vault|from-vault [QTY]") };
            let (instance, content) = match what.strip_prefix("0x") {
                Some(h) => (u64::from_str_radix(h, 16).ok().filter(|&i| i != 0), 0),
                None => (Some(0), what.parse::<u16>().map_err(|e| anyhow::anyhow!("{line:?}: {what}: {e}"))?),
            };
            let instance = instance.ok_or_else(|| anyhow::anyhow!("{line:?}: {what:?} is not an instance"))?;
            let dir = match *dir {
                "to-vault" => Direction::ToVault,
                "from-vault" => Direction::FromVault,
                _ => anyhow::bail!("{line:?}: the direction is to-vault or from-vault"),
            };
            anyhow::ensure!(rest.len() <= usize::from(instance == 0), "{line:?}: only a stack takes a QTY, and one");
            let quantity = if rest.is_empty() { 0 } else { num(3)? };
            anyhow::ensure!(rest.is_empty() || quantity > 0, "{line:?}: QTY is at least 1");
            Command::Transfer { instance, content, dir, quantity }
        }
        Some("objective") => {
            anyhow::ensure!(f.len() == 4, "{line:?}: objective takes ITEM_HASH SLOT VALUE");
            let hash = f[1].strip_prefix("0x").map_or_else(|| f[1].parse::<u32>().ok(), |h| u32::from_str_radix(h, 16).ok())
                .ok_or_else(|| anyhow::anyhow!("{line:?}: {:?} is not a 32-bit item hash", f[1]))?;
            let slot = num(2)? as usize;
            anyhow::ensure!(slot < crate::investment::snapshot::element::OBJECTIVE_COUNT, "{line:?}: SLOT is 0 to 7");
            Command::Objective(hash, slot, num(3)?)
        }
        Some("unlock") => {
            let (mut add, mut clear) = (Vec::new(), Vec::new());
            for t in &f[1..] {
                match t.split_at(1) {
                    ("+", n) => add.push(n.parse()?),
                    ("-", n) => clear.push(n.parse()?),
                    _ => anyhow::bail!("{line:?}: unlock takes +N / -N"),
                }
            }
            Command::Unlock { add, clear }
        }
        _ => anyhow::bail!("{line:?}: not a store command (activity, xp, complete, checkpoint, clear-checkpoint, lockout, grant, handoff, completed, started, ended, reputation, unlock, give, transfer, objective, set-xp, subclass-xp, account-stack, talent)"),
    })
}

/// Whether this character holds the ship A Guardian Rises gives ([`crate::rewards::arcadia_already_held`]).
fn holds_first_ship() -> bool {
    let Some(ship) = crate::content::item_index(crate::rewards::ARCADIA_CLASS_JUMPSHIP) else { return false };
    view(|s| crate::rewards::arcadia_already_held(ship, [], s.chr().items.iter().map(|i| (i.soid, i.element.as_slice())))).unwrap_or(false)
}

/// Apply a profile-editing command to `obj` (no I/O).
pub fn edit_profile(obj: &mut [u8], cmd: &Command, store: &Store) -> anyhow::Result<String> {
    match cmd {
        Command::Activity(a) => progression::start_activity(obj, *a),
        Command::SetXp(n) => {
            progression::ensure_progressions(obj, &progression::COMPLETION_PROGRESSIONS)?;
            let curve = store.curves.by_name(progression::CHARACTER_LEVEL)
                .ok_or_else(|| anyhow::anyhow!("no {} curve", progression::CHARACTER_LEVEL))?;
            let index = curve.runtime_index.ok_or_else(|| anyhow::anyhow!("{} has no runtime index", progression::CHARACTER_LEVEL))?;
            progression::set_progress(obj, index, *n)?;
            Ok(format!("XP set to {n}: level {}", curve.level(u64::from(*n))))
        }
        Command::Xp(n) => {
            let g = progression::add_xp(obj, &store.curves, *n)?;
            Ok(format!("+{n} XP: level {} -> {}, prestige {} -> {}", g.level_before, g.level_after, g.prestige_before, g.prestige_after))
        }
        Command::Complete(a) => {
            let start = store.chr().current.filter(|c| c.activity == *a).map(|c| c.xp_at_start);
            let mut reward = store.rewards.0.get(a).cloned();
            if reward.is_none() {
                tracing::warn!("      💾 no rewards-table row for activity {a}: completed with no reward");
            }
            if let Some(r) = &mut reward {
                r.xp = r.xp.map(|xp| xp.raised(store.radiant_light()));
            }
            progression::complete_activity(obj, &store.curves, *a, reward.as_ref(), start, store_gear_light(store).unwrap_or(0)).map(|r| r.0)
        }
        Command::CompleteAside(a) => progression::complete_aside(obj, &store.curves, *a, store.rewards.0.get(a), store_gear_light(store).unwrap_or(0)).map(|r| r.0),
        Command::ClearActivity => progression::clear_activity(obj),
        Command::Discovered(sub) => {
            obj[progression::layout::COMPLETIONS + usize::from(*sub)] = 2;
            Ok(format!("{} {sub}: found for good", if *sub < 1081 { "gold chest" } else { "Calcified Fragment" }))
        }
        Command::Uncomplete(a) => progression::uncomplete(obj, *a, store.rewards.0.get(a)),
        Command::Recomplete(a) => {
            let no_xp = match store.rewards.0.get(a) {
                Some(row) => progression::Reward { xp: None, ..row.clone() },
                // Without a row, the activity table's own byte is all there is to restore.
                None if progression::completion_from_table() && progression::own_completion_sub(*a, None).is_some() => {
                    progression::Reward { activity: *a, ..Default::default() }
                }
                None => anyhow::bail!("no rewards-table row for activity {a}: no completion subs to set"),
            };
            progression::complete_aside(obj, &store.curves, *a, Some(&no_xp), 0).map(|r| format!("{} (no XP: restored)", r.0))
        }
        _ => anyhow::bail!("{cmd:?} does not edit the profile"),
    }
}

/// The store a command plays on: the target player's for the commands that name one, the current
/// player's otherwise, none for `start-over`. Resolved before the command runs, marked after it
/// succeeded, so a refused command and another player's event never mark this player as played.
fn played_store(cmd: &Command) -> Option<&'static Mutex<Store>> {
    match cmd {
        Command::StartOver => None,
        Command::Grant(g) => target_store(&g.target).ok().map(|(m, _)| m),
        Command::HandOff(h) => target_store(&h.target).ok().map(|(m, _)| m),
        Command::Kill(t, _) | Command::Drop(t, ..) | Command::Spend(t, ..) => target_store(t).ok().map(|(m, _)| m),
        Command::Completed(t, ..) | Command::Started(t, ..) | Command::Ended(t, ..) | Command::Subclass(t, ..) => target_store(t).ok().map(|(m, _)| m),
        Command::WrathCache(t, ..) => target_store_with(t, true).ok().map(|(m, _)| m),
        Command::As(..) => None, // the command inside marks its own store
        _ => current_store(),
    }
}

pub(crate) fn run_command(cmd: Command) -> anyhow::Result<String> {
    let played = played_store(&cmd);
    // `Complete` records the completion inside; an aside or a restored one is recorded after, and hands out there.
    let completed = matches!(cmd, Command::Complete(_));
    let fragment = matches!(&cmd, Command::Discovered(sub) if *sub >= 1081 && !view(|s| {
        s.chr().profile_object.as_ref().is_some_and(|o| o.get(progression::layout::COMPLETIONS + usize::from(*sub)) == Some(&2))
    }).unwrap_or(false));
    let out = run_command_inner(cmd)?;
    if fragment {
        crate::investment::starter_quest::on_counted(crate::investment::counts::Event::Medal("calcified_fragment"), 0);
    }
    // A story mission's item (nested completions run as the player they are for).
    if completed {
        crate::vendor::hand_out_mission_items(crate::players::current());
    }
    if let Some(m) = played {
        if let Ok(mut s) = m.lock() {
            if !s.chr().played {
                s.chr_mut().played = true; // a real play event on this store
                s.save_or_later("played");
            }
        }
    }
    Ok(out)
}

/// The activity a profile-editing command records as completed.
fn completed_activity(cmd: &Command) -> Option<u16> {
    match cmd {
        Command::Complete(a) | Command::CompleteAside(a) | Command::Recomplete(a) => Some(*a),
        _ => None,
    }
}

/// The XP-first profile (issue 1444): `done`, the completed profile, with the completion's markers
/// taken back out — the completed byte, the reward's completion subs and the activity table's own
/// completion byte — so the client's end-screen collector, which stops at the completion, counts
/// the XP from this push first. `pre` is the profile as it was before the completion. The XP was
/// computed once, by the completion itself, so both pushes together pay what one push would have.
fn xp_first_profile(done: &[u8], pre: &[u8], reward: Option<&progression::Reward>, activity: u16) -> Vec<u8> {
    let mut mid = done.to_vec();
    mid[layout::ACTIVITY_COMPLETED] = pre[layout::ACTIVITY_COMPLETED];
    for &(sub, _) in reward.iter().flat_map(|r| r.subs.iter()) {
        mid[layout::COMPLETIONS + sub as usize] = pre[layout::COMPLETIONS + sub as usize];
    }
    if let Some(own) = progression::completion_from_table()
        .then(|| progression::own_completion_sub(activity, reward)).flatten() {
        mid[layout::COMPLETIONS + own as usize] = pre[layout::COMPLETIONS + own as usize];
    }
    mid
}

fn run_command_inner(cmd: Command) -> anyhow::Result<String> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    match &cmd {
        Command::As(target, inner) => {
            let (_, who) = target_store_with(target, true)?;
            return crate::players::run_as(who, || run_command((**inner).clone()));
        }
        Command::Medal(name, playlist) => {
            if name == "arrived" {
                return Ok("medal arrived".to_string() + &crate::investment::starter_quest::on_arrived(*playlist).unwrap_or_default());
            }
            let counted = crate::investment::starter_quest::on_counted(crate::investment::counts::Event::Medal(name), *playlist);
            return Ok(format!("medal {name}") + &counted.unwrap_or_default());
        }
        Command::Found(sub) => {
            let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            if !s.note_found(*sub) {
                return Ok(format!("found {sub}: the account had it already"));
            }
            s.save(&format!("found {sub}"))?;
            return Ok(format!("found {sub}: the account keeps it"));
        }
        Command::StartOver => {
            anyhow::ensure!(create_if_new(), "start-over refused: D1_CREATE_IF_NEW is off, nothing changed");
            let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            s.start_over(&Sources::from_env())?;
            drop(s);
            crate::reset_created_state();
            return Ok("start-over: every character removed; creation is offered at the next sign-on".into());
        }
        Command::Checkpoint(a, step) => {
            let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            s.set_checkpoint(*a, step);
            s.save_or_later(&format!("checkpoint {a} {step}"));
            return Ok(format!("checkpoint {a}: {step}"));
        }
        Command::ClearCheckpoint(a) => {
            let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            let had = s.clear_checkpoint(*a);
            s.save_or_later(&format!("checkpoint {a} cleared"));
            return Ok(if had { format!("checkpoint {a} cleared") } else { format!("checkpoint {a}: none to clear") });
        }
        Command::Lockout(a, encounter, week) => {
            let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            s.set_lockout(*a, encounter, *week);
            s.save_or_later(&format!("lockout {a} {encounter} week={week}"));
            return Ok(format!("lockout {a}: {encounter} paid in week {week}"));
        }
        Command::Grant(g) => return grant_for_player(g),
        Command::Kill(target, kills) => {
            let (m, who) = target_store(target)?;
            return crate::players::run_as(who, || run_kill(m, kills));
        }
        Command::Drop(target, serial, id, of) => {
            let (m, who) = target_store(target)?;
            return crate::players::run_as(who, || run_drop(m, *serial, *id, of));
        }
        Command::Spend(target, item, n) => {
            let (_, who) = target_store(target)?;
            return crate::players::run_as(who, || crate::investment::runes::spend(*item, *n));
        }
        Command::HandOff(h) => {
            let (m, who) = target_store(&h.target)?;
            return crate::players::run_as(who, || run_handoff(m, h));
        }
        Command::Completed(target, hash, aside) => {
            let (m, who) = target_store(target)?;
            return crate::players::run_as(who, || run_completed(m, *hash, *aside));
        }
        Command::Uncompleted(target, hash) => {
            let (m, who) = target_store(target)?;
            return crate::players::run_as(who, || run_uncompleted(m, *hash));
        }
        Command::Recompleted(target, hash) => {
            let (m, who) = target_store(target)?;
            return crate::players::run_as(who, || run_recompleted(m, *hash));
        }
        Command::Started(target, hash) => {
            let (m, who) = target_store(target)?;
            let index = activity_index_of(*hash).ok_or_else(|| anyhow::anyhow!("activity {hash:#010x} is not in the activity table"))?;
            return crate::players::run_as(who, || {
                crate::players::note_activity(Some(index));
                crate::investment::starter_quest::on_counted(crate::investment::counts::Event::Medal("arrived"), *hash);
                let shown = m.lock().ok().and_then(|s| s.chr().summary.as_ref().and_then(|x| x.activity));
                if shown == Some((index, false)) {
                    return Ok(format!("activity {index} ({hash:#010x}): the profile already shows it started"));
                }
                run_command(Command::Activity(index)).map(|w| format!("activity {index} ({hash:#010x}) served at the join: {w}"))
            });
        }
        Command::WrathCache(target, hash) => {
            // Unlike a lab completion, an individual cache use must never
            // fall back to another account, even before MP is initialized.
            let (target_store, who) = target_store_with(target, true)?;
            let index = activity_index_of(*hash).ok_or_else(|| anyhow::anyhow!("unknown activity {hash:#010x}"))?;
            return crate::players::run_as(who, || {
                let _ops = crate::vendor::between_ops();
                ensure_profile_object(target_store)?;
                crate::investment::starter_quest::on_wrath_cache(index)
            });
        }
        Command::Subclass(target, hash) => {
            let (m, who) = target_store(target)?;
            let index = activity_index_of(*hash).filter(|a| crate::rewards::mission_items::gives_midway(*a))
                .ok_or_else(|| anyhow::anyhow!("activity {hash:#010x} gives nothing on the way"))?;
            return crate::players::run_as(who, || note_subclass_earned(m, index));
        }
        Command::Ended(target, hash) => {
            let (m, who) = target_store(target)?;
            let index = activity_index_of(*hash).ok_or_else(|| anyhow::anyhow!("activity {hash:#010x} is not in the activity table"))?;
            return crate::players::run_as(who, || {
                let shown = m.lock().ok().and_then(|s| s.chr().summary.as_ref().and_then(|x| x.activity));
                if shown.map(|s| s.0) != Some(index) {
                    return Ok(format!("activity {index} ended; field [6] names {shown:?}, not it: left"));
                }
                // The completion has to be there first: one file holds the next push, and the reset would replace it.
                wait_for_push_taken_within(std::time::Duration::from_secs(5));
                hold_push_for_104();
                run_command(Command::ClearActivity).map(|w| format!("activity {index} ({hash:#010x}) ended: {w}; pushed with the reply to the client's 104"))
            });
        }
        Command::Reputation(name, n) => {
            let (w, push) = {
                let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
                let w = s.add_reputation(name, *n);
                let push = prepare_profile_push(&mut s, &w)?;
                if push.is_none() {
                    s.save_or_later(&w);
                }
                (w, push)
            };
            // Into the profile and pushed now; without a decoded profile it waits (the next
            // decoded delivery folds it in and pushes it).
            if let Some(encoded) = push {
                write_push(&encoded)?;
            }
            return Ok(w);
        }
        Command::Give(hash, quantity) => {
            // The watcher's reward line comes with every completion, the first ship once (as the mission's own grant).
            if *hash == crate::rewards::ARCADIA_CLASS_JUMPSHIP && holds_first_ship() {
                return Ok(format!("give {hash:#010x}: this character has the first ship already; none given"));
            }
            // The purchase's delivery and push, at no cost (the live client has it at its next push).
            let what = crate::vendor::give_item(*hash, *quantity)?;
            tracing::warn!("      ⭐ give {hash:#010x} x{quantity}: {what}");
            if *hash == crate::rewards::ARCADIA_CLASS_JUMPSHIP {
                crate::vendor::repair_loadout_after_signon(crate::players::current());
            }
            return Ok(what);
        }
        Command::Transfer { instance, content, dir, quantity } => return crate::vendor::transfer_item(*instance, *content, *dir, *quantity),
        Command::Objective(hash, slot, value) => return run_objective(m, *hash, *slot, *value),
        Command::SubclassXp(n) => return set_subclass_xp(*n),
        Command::Refit(soid) => return refit(*soid),
        Command::Talent(soid, node) => {
            let what = apply_talent_node(*soid, *node as i8)?;
            tracing::warn!("      ⭐ talent (item manager): {what}");
            // As the game's own 802 does (main.rs follow_talent_choice): the live server pushes the
            // rebuilt perk rows within the same tick, so a swap mid-mission takes effect at once.
            request_perk_rebuild(std::time::Duration::ZERO);
            return Ok(what);
        }
        Command::AccountStack(slot, content, n) => {
            {
                let _ops = crate::vendor::between_ops();
                let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
                if *n == 0 {
                    s.record.account.slots.remove(slot);
                } else {
                    s.record.account.slots.insert(*slot, (*content, *n));
                }
            }
            push_account(&format!("account slot {slot}: {n} of {content}"))?;
            return Ok(format!("account slot {slot} = {n} x {content}, pushed"));
        }
        Command::Unlock { add, clear } => {
            let _ops = crate::vendor::between_ops();
            let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            let w = s.change_unlock_flags(add, clear)?;
            s.save_or_later(&format!("{w} (served from the next sign-on)"));
            return Ok(w);
        }
        _ => {}
    }
    // `D1_QUEST_STARTER`: A Guardian Rises' completion swaps the starter quest's step first, so the
    // profile edited below already holds it and its push goes ahead of the completion's. Every
    // completion of an activity (`Complete`, `CompleteAside`, `Recomplete`) passes here.
    if let Some(a) = completed_activity(&cmd) {
        let _ops = crate::vendor::between_ops();
        // After a profile replacement the wire bytes can be ready before
        // the background decode. Advancing a quest needs its slots before the
        // completion is recorded and duplicate reports are ignored; a line that
        // starts with a mission (Rise of Iron) is not caught up later either.
        if crate::investment::starter_quest::enabled() {
            ensure_profile_object(m)?;
        }
        if let Some(w) = crate::investment::starter_quest::on_completed(a) {
            tracing::warn!("      ⭐ {w}");
        }
    }
    let oracle = crate::vendor::oracle_path();
    let ops = crate::vendor::between_ops();
    let (object, payload, level_before) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        (s.chr().profile_object.clone(), s.chr().profile.clone(), store_level(&s))
    };
    let mut obj = match (object, &payload) {
        (Some(o), _) => o,
        (None, Some(p)) => crate::vendor::decode_object(&oracle, "0x80801743", p, "store-control-in")?,
        (None, None) => anyhow::bail!("no served profile to edit"),
    };
    let xp_before = view(|s| progression::total_xp(&obj, &s.curves)).unwrap_or(0);
    // Issue 1444: the client's end-screen collector adds XP from profile updates while the activity
    // runs and stops when it is completed, so XP that arrives with the completion is never counted.
    // A completion of the run's activity that pays XP pushes twice: the same profile with the
    // completion's markers taken out (activity still running) first, the completed one after. One
    // owed computation either way, so the total is what one push would have paid, for every kind.
    let mut xp_first: Option<(u16, progression::Reward, Vec<u8>)> = None;
    if let Command::Complete(a) = &cmd {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let in_run = s.chr().current.as_ref().is_some_and(|c| c.activity == *a)
            && progression::activity_record(&obj).is_some_and(|(i, _)| i == *a);
        let reward = s.rewards.0.get(a).filter(|r| r.xp.is_some()).cloned();
        if in_run {
            if let Some(reward) = reward {
                xp_first = Some((*a, reward, obj.clone()));
            }
        }
    }
    let what = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        edit_profile(&mut obj, &cmd, &s)?
    };
    if light_from_gear() && clear_stat_override(&mut obj) {
        log_light_override_off();
    }
    let (encoded, _) = crate::vendor::encode(&oracle, "0x80801743", &obj, &crate::vendor::unique_name("store-control-out"))?;
    let mut mid = None;
    if let Some((a, reward, pre)) = &xp_first {
        let earned = view(|s| progression::total_xp(&obj, &s.curves)).unwrap_or(0).saturating_sub(xp_before);
        if earned > 0 {
            let mid_obj = xp_first_profile(&obj, pre, Some(reward), *a);
            mid = Some(crate::vendor::encode(&oracle, "0x80801743", &mid_obj, &crate::vendor::unique_name("store-control-out"))?.0);
        }
    }
    // The XP this command earned goes to the equipped subclass too, in the same save and push.
    let mut subclass = None;
    if subclass_levels() && !matches!(cmd, Command::SetXp(_)) {
        let earned = view(|s| progression::total_xp(&obj, &s.curves)).unwrap_or(0).saturating_sub(xp_before);
        if earned > 0 {
            match change_subclass_xp(&obj, |x| x.saturating_add(u32::try_from(earned).unwrap_or(u32::MAX))) {
                Ok((instance, element, xp)) => {
                    tracing::warn!("      ⭐ subclass {instance:#x}: +{earned} XP, {xp} in all");
                    subclass = Some((instance, element));
                }
                Err(e) => tracing::warn!("      ⛔ subclass XP: +{earned} not given ({e:#})"),
            }
        }
    }
    let (events, glimmer) = {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let adopted = adopt_edit(&mut s, &cmd, &encoded, obj)?;
        s.save_or_later(&format!("{cmd:?}: {what}"));
        adopted
    };
    drop(ops);
    for e in &events {
        tracing::warn!("      💾 {e}");
    }
    // It only feeds the end screen: the completed profile goes out even if this one cannot.
    if let Some(Err(e)) = mid.as_ref().map(|e| write_push_with_item(e, None)) {
        tracing::warn!("      ⛔ the XP before the completion was not pushed ({e:#})");
    }
    write_push_with_item(&encoded, subclass.as_ref().map(|(i, e)| (*i, e.as_slice())))?;
    // The balance is in the account object, not the profile: published as a grant's wallet is.
    if let Some(n) = glimmer {
        let what = format!("activity Glimmer +{n}");
        if !crate::vendor::adopt_store_state(Vec::new(), &what) {
            if let Err(e) = push_account(&what) {
                tracing::warn!("      ⛔ {what}: saved, but the account was not pushed ({e:#})");
            }
        }
    }
    // The client shows the level of its cards, which are otherwise sent at sign-in only: a completion
    // that levels the Guardian up sends them again.
    let level = view(store_level).flatten().unwrap_or(0);
    if matches!(cmd, Command::SetXp(_)) || level_before.is_some_and(|b| b != level) {
        match set_card_level(level) {
            Ok(w) => return Ok(format!("{what}; {w}")),
            Err(e) => return Ok(format!("{what}; the cards' level not changed ({e:#})")),
        }
    }
    if let Err(e) = card_follows_xp() {
        return Ok(format!("{what}; the experience bar not moved ({e:#})"));
    }
    Ok(what)
}

/// The client shows the level and the experience bar of its cards, which are otherwise sent at sign-in
/// only: after a change from `before` they are sent again, and after XP inside a level the peer view is.
pub(crate) fn cards_follow_level(before: Option<u32>) -> anyhow::Result<()> {
    let level = view(store_level).flatten().unwrap_or(0);
    if before.is_some_and(|b| b != level) {
        set_card_level(level)?;
        return Ok(());
    }
    card_follows_xp().map(|_| ())
}

/// The experience bar: the stored peer view with the character's part of the level written in
/// ([`store_level_part`]), queued for the game when it changed. Only the peer view goes (the character
/// object is what re-equips the live player), and the game leaves the Guardian's build alone when nothing
/// but the bar differs: it compares the view up to the bar's own place, not the bar (56578 `0x9118C4`, `0x54DFA0`). Read, encoded and stored under one lock, so a swap made meanwhile is not lost.
fn card_follows_xp() -> anyhow::Result<bool> {
    change_peer_card("the experience bar", |s, obj| write_level_part(obj, PEER_LEVEL_PART_AT, store_level_part(s)))
}

/// Effect `row` of the content's list is on the Guardian until `until`, by the client's clock: an entry of the peer view.
pub(crate) fn card_effect(row: u8, now: i64, until: i64) -> anyhow::Result<bool> {
    change_peer_card("a timed effect", |_, obj| write_timed_effect(obj, row, now, until))
}

/// The peer view's eight timed effects, `{u8 row (0xFF: none), i64 end at +8}`. The game applies each while its clock is before the
/// end (`0x912240`, from Project Golden Age, whose place for it is the character record's, 0x38 further).
const PEER_TIMED_AT: usize = 0x718;

/// The effect's own entry, or else the first that is empty or over, gets `row` and `until`; false when all eight still run.
fn write_timed_effect(obj: &mut [u8], row: u8, now: i64, until: i64) -> bool {
    let Some(table) = obj.get_mut(PEER_TIMED_AT..PEER_TIMED_AT + 8 * 16) else { return false };
    let end = |e: &[u8]| i64::from_le_bytes(e[8..16].try_into().unwrap());
    let free = |e: &[u8]| e[0] == 0xFF || end(e) <= now;
    let Some(at) = table.chunks(16).position(|e| e[0] == row).or_else(|| table.chunks(16).position(free)) else { return false };
    let entry = &mut table[16 * at..16 * (at + 1)];
    entry[0] = row;
    entry[8..].copy_from_slice(&until.to_le_bytes());
    true
}

/// The effects without a time of their own, by the flag each is on with, as the client's list of effects has them (56578): Exotic
/// Particles and what a fireteam member's reputation booster gives. The perk's index.
const FLAG_PERKS: [(u16, u16); 4] = [(4923, 857), (5529, 970), (5531, 972), (5533, 974)];

/// The peer view's 32 perks with those of [`FLAG_PERKS`] whose flag is in `flags`, and no other of them; whether that changed any.
fn write_flag_perks(obj: &mut [u8], flags: &[u16]) -> bool {
    use crate::custom_items::{CHARACTER_PERKS, CHARACTER_PERKS_AT, NO_PERK};
    let Some(table) = obj.get_mut(CHARACTER_PERKS_AT..CHARACTER_PERKS_AT + 2 * CHARACTER_PERKS) else { return false };
    let was = table.to_vec();
    let mut perks: Vec<u16> = was.chunks(2).map(|b| u16::from_le_bytes([b[0], b[1]])).filter(|p| ![NO_PERK, u16::MAX].contains(p)).collect();
    perks.retain(|p| FLAG_PERKS.iter().all(|f| f.1 != *p || flags.contains(&f.0)));
    for (flag, perk) in FLAG_PERKS {
        if flags.contains(&flag) && !perks.contains(&perk) {
            perks.push(perk);
        }
    }
    let same = was.chunks(2).map(|b| u16::from_le_bytes([b[0], b[1]])).filter(|p| ![NO_PERK, u16::MAX].contains(p)).eq(perks.iter().copied());
    if same || perks.len() > CHARACTER_PERKS {
        return false;
    }
    perks.resize(CHARACTER_PERKS, NO_PERK);
    table.chunks_exact_mut(2).zip(perks).for_each(|(at, p)| at.copy_from_slice(&p.to_le_bytes()));
    true
}

/// The stored peer view changed by `change` (false: it stays) and sent to the game.
fn change_peer_card(what: &str, change: impl FnOnce(&Store, &mut [u8]) -> bool) -> anyhow::Result<bool> {
    let Some(m) = current_store() else { return Ok(false) };
    let oracle = crate::vendor::oracle_path();
    let (peer, key) = {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        // A Guardian still being created keeps the cards it is given.
        if s.pending_created {
            return Ok(false);
        }
        let Some(at) = s.chr().roster.iter().position(|c| c.name.starts_with("f0t1-")) else { return Ok(false) };
        let card = &s.chr().roster[at];
        let Some(key) = card.name.trim_end_matches(".bin").rsplit('-').next().and_then(|k| u64::from_str_radix(k, 16).ok()) else { return Ok(false) };
        // Not through the decoded cache: every kill makes a new card.
        let mut obj = crate::vendor::decode_object(&oracle, PEER_TAG, &card.payload, "xp-card")?;
        if !change(&s, &mut obj) {
            return Ok(false);
        }
        let (peer, _) = crate::vendor::encode(&oracle, PEER_TAG, &obj, &crate::vendor::unique_name("xp-card"))?;
        s.chr_mut().roster[at].payload = peer.clone();
        s.touch(what);
        (peer, key)
    };
    queue_peer_push(peer, key)?;
    Ok(true)
}

/// The level on the peer view (+0x30 u32, +0x38 f32) and the character record (+0x68, +0x70), as the
/// launch setup writes them, queued as a loadout push.
fn set_card_level(level: u32) -> anyhow::Result<String> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    let oracle = crate::vendor::oracle_path();
    let (peer_at, peer, key, (character, stored), light, attacks, part) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let peer_at = s.chr().roster.iter().position(|c| c.name.starts_with("f0t1-"))
            .ok_or_else(|| anyhow::anyhow!("no stored peer card"))?;
        let card = &s.chr().roster[peer_at];
        let key = card.name.trim_end_matches(".bin").rsplit('-').next()
            .and_then(|k| u64::from_str_radix(k, 16).ok()).ok_or_else(|| anyhow::anyhow!("peer card has no key"))?;
        (peer_at, card.payload.clone(), key, character_or_derived(&s, &oracle)?, store_gear_light(&s), store_attacks(&s), store_level_part(&s))
    };
    let mut peer_obj = decoded(&oracle, PEER_TAG, &peer)?;
    let mut char_obj = decoded(&oracle, CARD_TAG, &character)?;
    write_peer_level(&mut peer_obj, Some(level), light);
    write_card_level(&mut char_obj, Some(level), light);
    write_level_part(&mut peer_obj, PEER_LEVEL_PART_AT, part);
    write_level_part(&mut char_obj, CARD_LEVEL_PART_AT, part);
    finish_weapon_tables(&mut peer_obj, 0, &attacks);
    finish_weapon_tables(&mut char_obj, CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT, &attacks);
    let (peer, _) = crate::vendor::encode(&oracle, PEER_TAG, &peer_obj, &crate::vendor::unique_name("level"))?;
    let (character, _) = crate::vendor::encode(&oracle, CARD_TAG, &char_obj, &crate::vendor::unique_name("level"))?;
    remember_decoded(PEER_TAG, &peer, &peer_obj);
    remember_decoded(CARD_TAG, &character, &char_obj);
    {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        s.chr_mut().roster[peer_at].payload = peer.clone();
        if stored {
            s.chr_mut().character = Some(character.clone());
        }
        bump_loadout_generation();
        s.save_or_later(&format!("level {level} on the cards"));
    }
    queue_loadout_push(peer, key, character)?;
    Ok(format!("cards at level {level}"))
}

// Mirror d1_oracle::inventory element offsets (d1-responder deliberately avoids depending on d1-oracle).
const OFF_PROGRESS_POINTS: usize = 0x38;
const OFF_PROGRESSION_ORDINAL: usize = 0x44;
const EMPTY_INDEX: u16 = 0xFFFF;

/// The progression (the client's index) a subclass levels on: its talent grid's, by content index.
fn subclass_progression(content: u16) -> Option<u16> {
    let t = crate::rewards::tables::tables();
    let grid = t.items.get(&crate::content::item_hash(content)?)?.talent_grid;
    crate::content::progression_index(t.grids.get(&grid)?.progression)
}

fn set_element_subclass_xp(el: &mut [u8], n: u32) -> anyhow::Result<u16> {
    anyhow::ensure!(el.len() >= OFF_PROGRESSION_ORDINAL + 2, "short element");
    let mut index = u16::from_le_bytes(el[OFF_PROGRESSION_ORDINAL..OFF_PROGRESSION_ORDINAL + 2].try_into().unwrap());
    if index == EMPTY_INDEX {
        // An item stored without it (an older one, or one whose grid the tool could not set): its
        // definition's grid names the progression.
        index = subclass_progression(u16::from_le_bytes([el[0x24], el[0x25]]))
            .ok_or_else(|| anyhow::anyhow!("the subclass item has no progression index"))?;
        el[OFF_PROGRESSION_ORDINAL..OFF_PROGRESSION_ORDINAL + 2].copy_from_slice(&index.to_le_bytes());
    }
    el[OFF_PROGRESS_POINTS..OFF_PROGRESS_POINTS + 4].copy_from_slice(&n.to_le_bytes());
    Ok(index)
}

/// `subclass-xp N`: the equipped subclass item's progression (element +0x38, struct 0x8080176B
/// {u32 progress, u32 daily, u32 weekly, u16 index @+0x44}) set to N, and the item pushed with the
/// profile.
fn set_subclass_xp(n: u32) -> anyhow::Result<String> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    let oracle = crate::vendor::oracle_path();
    let turn = crate::vendor::wait_save_turn();
    let (object, payload) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        (s.chr().profile_object.clone(), s.chr().profile.clone())
    };
    let payload = payload.ok_or_else(|| anyhow::anyhow!("no served profile"))?;
    let obj = match object {
        Some(o) => o,
        None => crate::vendor::decode_object(&oracle, "0x80801743", &payload, "subclass-xp")?,
    };
    let (instance, element, xp) = change_subclass_xp(&obj, |_| n)?;
    m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?.save_or_later(&format!("subclass {instance:#x} XP {xp}"));
    drop(turn);
    write_push_with_item(&payload, Some((instance, &element)))?;
    Ok(format!("subclass {instance:#x} XP set to {xp}"))
}

/// `objective`: the held item's element is changed, saved, then written as a push with the profile as the store
/// has it then. The push writer's lock is held throughout, as in [`commit_and_push`], and the last push is waited
/// for before the store is read again: an item that changed or left meanwhile is refused.
fn run_objective(m: &Mutex<Store>, hash: u32, slot: usize, value: u32) -> anyhow::Result<String> {
    let content = crate::content::item_index(hash).ok_or_else(|| anyhow::anyhow!("item {hash:#010x} is not in the item table"))?;
    let what = format!("objective {hash:#010x} {slot} = {value}");
    change_objective(m, content, &what, &mut true, |object| crate::investment::bounties::set_objective(content, object, slot, value).map(|()| true))
}

/// The first instance of `content` the character holds.
fn held_instance(s: &Store, content: u16) -> anyhow::Result<Option<u64>> {
    let object = s.chr().profile_object.clone().ok_or_else(|| anyhow::anyhow!("the store's profile is not decoded yet"))?;
    let held = crate::investment::snapshot::Snapshot { profile: object, ..Default::default() }.instances_of(content);
    Ok(held.first().copied())
}

/// Decode the store's profile if its background decode has not run yet; the store is not locked meanwhile.
fn ensure_profile_object(m: &Mutex<Store>) -> anyhow::Result<()> {
    let payload = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        if s.chr().profile_object.is_some() {
            return Ok(());
        }
        s.chr().profile.clone().ok_or_else(|| anyhow::anyhow!("the store has no profile"))?
    };
    let object = crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801743", &payload, &crate::vendor::unique_name("objective-profile"))?;
    let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    if s.chr().profile_object.is_none() && s.chr().profile.as_ref() == Some(&payload) {
        s.chr_mut().profile_object = Some(object);
    }
    Ok(())
}

/// [`run_objective`]'s change of one held item; `edit` answers whether it changed anything.
/// `reading`: whether the client takes its pushes. Once it did not in the whole wait, nothing more is waited for or
/// written over the push it left: the count is saved and served at the next sign-on.
/// shortcut: a push of this same item left from before is delivered then and sets the older count; replace it here if
/// one item is ever counted twice while its player is away.
fn change_objective(m: &Mutex<Store>, content: u16, what: &str, reading: &mut bool, edit: impl FnOnce(&mut [u8]) -> Result<bool, String>) -> anyhow::Result<String> {
    use crate::vendor::{decode_object, encode, oracle_path, unique_name};
    let push = profile_push_file().ok_or_else(|| anyhow::anyhow!("no profile push file (D1_PROFILE_PUSH_FILE)"))?;
    let turn = push_writer(&push).reserve();
    turn.wait();
    ensure_profile_object(m)?;
    let (instance, was) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let instance = held_instance(&s, content)?.ok_or_else(|| anyhow::anyhow!("item {content} is not held"))?;
        let was = s.chr().items.iter().find(|i| i.soid == instance).map(|i| i.element.clone())
            .ok_or_else(|| anyhow::anyhow!("item {instance:#x} has no stored element"))?;
        (instance, was)
    };
    let oracle = oracle_path();
    let mut object = decode_object(&oracle, "0x80801732", &was, &unique_name("objective-in"))?;
    if !edit(&mut object).map_err(|e| anyhow::anyhow!(e))? {
        return Ok(format!("{what}: complete already"));
    }
    let (element, _) = encode(&oracle, "0x80801732", &object, &unique_name("objective-out"))?;
    if *reading {
        wait_for_push_taken();
        wait_for_item_taken();
        *reading = !push.exists();
        ensure_profile_object(m)?;
    }
    let profile = {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        anyhow::ensure!(held_instance(&s, content)? == Some(instance), "item {instance:#x} left meanwhile: nothing written, send the command again");
        swap_element(&mut s, instance, &was, &element)?;
        let encoded = if *reading && s.chr().profile_stale { reencode(&mut s) } else { Ok(()) };
        if let Err(e) = encoded.and_then(|()| s.save(what)) {
            s.put_item(instance, &was);
            return Err(e);
        }
        if !*reading {
            return Ok(format!("{what}: saved, item {instance:#x} is served at the next sign-on (the client takes no pushes)"));
        }
        s.chr().profile.clone().ok_or_else(|| anyhow::anyhow!("{what}: saved; no served profile to push it with"))?
    };
    write_push_locked(&turn, &push, &profile, Some((instance, &element)))
        .map_err(|e| e.context(format!("{what}: saved, but its push was not written; it is served at the next sign-on")))?;
    Ok(format!("{what}: saved, item {instance:#x} queued for the client"))
}

/// `new` for `was` in a stored item, unless it changed or left the store since `was` was read.
fn swap_element(s: &mut Store, instance: u64, was: &[u8], new: &[u8]) -> anyhow::Result<()> {
    let now = s.chr().items.iter().find(|i| i.soid == instance).map(|i| i.element.as_slice());
    anyhow::ensure!(now == Some(was), "item {instance:#x} changed meanwhile: nothing written, send the command again");
    s.put_item(instance, new);
    Ok(())
}

/// A `kill` or `drop` line's last word `of=N,N`, what the kill report says ([`crate::investment::husk`]), and the words before it.
fn kill_facts<'a, 'b>(f: &'b [&'a str], line: &str) -> anyhow::Result<(Vec<u32>, &'b [&'a str])> {
    match f.split_last() {
        Some((last, before)) if last.starts_with("of=") => {
            let of = last[3..].split(',').map(str::parse).collect::<Result<Vec<u32>, _>>().map_err(|e| anyhow::anyhow!("{line:?}: {last}: {e}"))?;
            anyhow::ensure!(of.len() <= 52, "{line:?}: of= lists 52 incidents at most");
            Ok((of, before))
        }
        _ => Ok((Vec::new(), f)),
    }
}

/// `D1_KILL_XP`: the XP a kill is worth whose report names no kind of enemy (the others: `kill_xp::pay`). Off (unset, empty, 0) and above 10000 are refused.
fn kill_xp() -> anyhow::Result<u32> {
    let n = std::env::var("D1_KILL_XP").ok().and_then(|v| v.trim().parse::<u32>().ok()).unwrap_or(0);
    anyhow::ensure!(n > 0, "D1_KILL_XP is off: the kill is not paid");
    anyhow::ensure!(n <= 10_000, "D1_KILL_XP {n} is above 10000: refused");
    Ok(n)
}

/// `total` XP to the character (the level curve, then prestige) and to its subclass, and at `grid.xp_share` `items` to each
/// other of the decoded `elements` that has a talent grid; the rest are dropped from the list. No I/O: the caller pushes.
fn apply_kill_xp(s: &mut Store, elements: &mut Vec<(u64, Vec<u8>)>, total: u32, items: u32, kills: &[crate::investment::husk::Kills]) -> anyhow::Result<progression::XpGrant> {
    use crate::investment::snapshot::element as el;
    let g = PlayerStore::add_xp(s, total)?;
    let lit = s.radiant_light();
    let (total, items) = (radiant_light::raised(total, lit), radiant_light::raised(items, lit));
    let share = |xp: u32| (u64::from(xp) * u64::from(crate::rewards::placeholders::XP_SHARE_PER_MILLE) / 1000) as u32;
    elements.retain_mut(|(_, e)| {
        let grid = el::u16_at(e, el::GRID);
        if grid == 0xFFFF {
            return false;
        }
        let share = share(if SUBCLASS_GRIDS.iter().any(|g| g.contains(&grid)) { total } else { items });
        let xp = el::u32_at(e, el::XP).saturating_add(crate::investment::husk::element_gain(e, share, kills));
        el::set_i32(e, el::XP, xp as i32);
        true
    });
    Ok(g)
}

/// The nine subclasses' talent grids (tools/ps4_setup/d1-talent-grid.py).
pub(crate) const SUBCLASS_GRIDS: [std::ops::RangeInclusive<u16>; 2] = [130..=135, 888..=890];

/// A `kill` from the activity host: what it is worth (`kill_xp::pay`) to the character and its equipped items
/// (the subclass included when it has a grid), then the profile and the items pushed.
fn run_kill(m: &Mutex<Store>, kills: &[crate::investment::husk::Kills]) -> anyhow::Result<String> {
    let count = kills.iter().fold(0u32, |n, k| n.saturating_add(k.count));
    let counted = crate::investment::starter_quest::on_counted(crate::investment::counts::Event::Kills(kills), 0).unwrap_or_default();
    let level = store_level(&*m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?).unwrap_or(1);
    let place = crate::players::activity_now().and_then(|i| crate::tables::tables().activities.get(&i)).map(|a| (a.level, a.type_name.as_str()));
    let (own, items) = crate::investment::kill_xp::pay(kills, kill_xp()?, place, level, gear_light_now().unwrap_or(0));
    if (own, items) == (0, 0) {
        // A raid's kills pay no XP, but Glimmer there too.
        let found = {
            let _ops = crate::vendor::between_ops();
            let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            let found = find_glimmer(&mut s, kills);
            if found > 0 {
                s.save_or_later("kill Glimmer");
            }
            found
        };
        if found > 0 {
            push_store_state(m, true, false, &[], &format!("kill Glimmer +{found}"))?;
        }
        return Ok(format!("no kill XP here ({count} kill(s)), Glimmer +{found}") + &counted);
    }
    Ok(pay_xp(m, own, items, kills, &format!("kill XP ({count} kill(s))"))? + &counted)
}

/// The Glimmer `kills` pay ([`crate::investment::glimmer_finds`]), into the account.
fn find_glimmer(s: &mut Store, kills: &[crate::investment::husk::Kills]) -> u32 {
    let now = unix_now();
    let mut rng = crate::rewards::Rng::new(crate::rewards::seed_from_env(now) ^ u64::from(s.currency(GLIMMER_CONTENT)));
    let n = crate::investment::glimmer_finds::pay(s.chr().profile_object.as_deref().unwrap_or_default(), kills, now as i64, &mut rng);
    let bucket = crate::content::bucket_of(GLIMMER_CONTENT).filter(|_| n > 0);
    bucket.and_then(|b| s.deliver_stack(GLIMMER_CONTENT, b, i64::from(n)).ok()).map_or(0, |_| n)
}

/// `total` XP to the character and its subclass and `items` to its other equipped items (what `kills` feed: `investment::husk`), then the profile and the items pushed.
fn pay_xp(m: &Mutex<Store>, total: u32, items: u32, kills: &[crate::investment::husk::Kills], why: &str) -> anyhow::Result<String> {
    use crate::investment::snapshot::element as el;
    let oracle = crate::vendor::oracle_path();
    let ops = crate::vendor::between_ops();
    let (object, payload, level_before) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        (s.chr().profile_object.clone(), s.chr().profile.clone(), store_level(&s))
    };
    let obj = match (object, &payload) {
        (Some(o), _) => o,
        (None, Some(p)) => crate::vendor::decode_object(&oracle, "0x80801743", p, "kill-xp-in")?,
        (None, None) => anyhow::bail!("no served profile to pay"),
    };
    let held: Vec<(u64, Vec<u8>)> = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        (0..progression::layout::EQUIPPED_COUNT)
            .map(|i| u64::from_le_bytes(obj[progression::layout::EQUIPPED + 8 * i..][..8].try_into().unwrap()))
            .filter(|id| *id != 0)
            .filter_map(|id| s.chr().items.iter().find(|i| i.soid == id).map(|i| (id, i.element.clone())))
            .collect()
    };
    let mut elements = Vec::new();
    for (id, encoded) in held {
        match crate::vendor::decode_object(&oracle, "0x80801732", &encoded, "kill-xp-el") {
            Ok(e) if e.len() > el::GRID + 2 => elements.push((id, e)),
            _ => tracing::warn!("      ⛔ kill XP: item {id:#x} did not decode; it gets none"),
        }
    }
    let (what, items, wallet) = {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        if s.chr().profile_object.is_none() {
            s.chr_mut().profile_object = Some(obj);
        }
        let g = apply_kill_xp(&mut s, &mut elements, total, items, kills)?;
        let found = find_glimmer(&mut s, kills);
        let what = format!("{why} +{total}: level {} -> {}, prestige {} -> {}, {} item(s)",
                           g.level_before, g.level_after, g.prestige_before, g.prestige_after, elements.len())
            + &if found > 0 { format!(", Glimmer +{found}") } else { String::new() };
        let items = put_encoded(&mut s, &elements, &what);
        (what, items, found > 0)
    };
    drop(ops);
    push_store_state(m, wallet, true, &items, &what)?;
    let what = what + &crate::investment::starter_quest::on_counted(crate::investment::counts::Event::Xp(total), 0).unwrap_or_default();
    if let Err(e) = cards_follow_level(level_before) {
        return Ok(format!("{what}; the cards' level not changed ({e:#})"));
    }
    Ok(what)
}

/// `D1_ENEMY_DROPS`: `None` off; `Some(true)` for `all` (lab only: every credited kill drops something).
fn enemy_drops_mode() -> Option<bool> {
    match std::env::var("D1_ENEMY_DROPS").ok()?.trim() {
        "1" => Some(false),
        "all" => Some(true),
        _ => None,
    }
}

/// A `drop` from the activity host: roll the kill and leave its pending-loot record in the profile,
/// pushed, for the client to draw where the enemy died.
fn run_drop(m: &Mutex<Store>, serial: u32, id: u64, of: &[u32]) -> anyhow::Result<String> {
    use crate::rewards::enemy_drops;
    let all = enemy_drops_mode().ok_or_else(|| anyhow::anyhow!("D1_ENEMY_DROPS is off: no drop"))?;
    anyhow::ensure!(crate::rewards::enabled(), "D1_REWARDS is off: the drop could not be claimed");
    ensure_profile_object(m)?;
    let (level, class) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        (store_level(&s).unwrap_or(40), u32::from(guardian_class(s.chr().profile_object.as_deref()).unwrap_or(0)))
    };
    let mut rng = crate::rewards::Rng::new(crate::rewards::seed_from_env(unix_now()) ^ (u64::from(serial) << 32) ^ id);
    let activity = crate::players::activity_now().and_then(|i| crate::tables::tables().activities.get(&i));
    let place = activity.map_or("", |a| a.name.as_ref());
    let ultra = crate::investment::counts::was_ultra(of);
    // `kill.drops_ultra`: an Ultra met on patrol has no reward of its own, as a strike's or a mission's has.
    let roaming = ultra && activity.is_some_and(|a| a.type_name == "Patrol");
    let coin = if ultra {
        let _ops = crate::vendor::between_ops();
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        crate::investment::coins::spend(&mut *s, class, level, &mut crate::rewards::Rng::new(rng.next_u64())).flatten()
    } else {
        None
    };
    if let Some(relic) = coin.is_none().then(|| crate::investment::sleeper::on_kill(&mut crate::rewards::Rng::new(rng.next_u64()))).flatten() {
        return Ok(relic);
    }
    let husk = coin.or_else(|| crate::investment::husk::drop(&mut rng, of, place, level, gear_light_now));
    let gear = husk.or_else(|| enemy_drops::roll(&mut rng, level, class, enemy_drops::gear_on(), all || roaming));
    let Some(item) = gear.or_else(|| crate::investment::glimmer_finds::drop(&mut rng, of)) else { return Ok("no drop".into()) };
    let content = crate::content::item_index(item).ok_or_else(|| anyhow::anyhow!("item {item:#010x} has no content index"))?;
    let what = {
        let _ops = crate::vendor::between_ops();
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let c = s.chr_mut();
        let object = c.profile_object.as_mut().ok_or_else(|| anyhow::anyhow!("no profile object"))?;
        let word = enemy_drops::add(object, content, serial, id).ok_or_else(|| anyhow::anyhow!("no free pending-loot record, or this kill has one: nothing dropped"))?;
        c.profile_stale = true;
        let rune = (roaming && crate::investment::counts::words(of).any(|w| w == "taken"))
            .then(|| crate::content::item_index(crate::rewards::arena::RECIPROCAL_RUNE)).flatten();
        let rune = match rune.and_then(|r| Some((r, crate::content::bucket_of(r)?))).map(|(r, b)| s.deliver_stack(r, b, 1)) {
            Some(Ok(n)) => format!(", a Reciprocal Rune ({n} held)"),
            Some(Err(e)) => format!(", no Reciprocal Rune: {e:#}"),
            None => String::new(),
        };
        format!("enemy drop: item {item:#010x}, serial {serial:#010x}, word {word}{rune}")
    };
    push_store_state(m, false, true, &[], &what)?;
    Ok(what)
}

/// A 601 claim of a kill's drop: true when it is one (`D1_ENEMY_DROPS` on, source kind 5). It is then
/// handled here on its own thread, since the push waits for the connection that took the claim.
pub fn claim_drop(claim: &d1_bap::loot::LootClaim) -> bool {
    if claim.source_kind != crate::rewards::enemy_drops::SOURCE_KIND || enemy_drops_mode().is_none() {
        return false;
    }
    let (who, claim) = (crate::players::current(), *claim);
    let waiting = claims_waiting();
    waiting.fetch_add(1, Ordering::SeqCst);
    std::thread::spawn(move || {
        crate::players::run_as(who, || match run_claim(&claim) {
            Ok(w) => tracing::warn!("      ⭐ {w}"),
            Err(e) => tracing::warn!("      ⛔ enemy drop claim: {e:#}"),
        });
        waiting.fetch_sub(1, Ordering::SeqCst);
    });
    true
}

/// The current player's claims that were answered and are not saved yet (one can wait for a vendor op).
fn claims_waiting() -> &'static AtomicUsize {
    static CLAIMS: Mutex<BTreeMap<Option<u64>, &'static AtomicUsize>> = Mutex::new(BTreeMap::new());
    CLAIMS.lock().unwrap_or_else(|e| e.into_inner())
        .entry(crate::players::current().map(|i| i.account)).or_insert_with(|| Box::leak(Box::default()))
}

fn run_claim(claim: &d1_bap::loot::LootClaim) -> anyhow::Result<String> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    ensure_profile_object(m)?;
    let template = std::env::var_os("D1_VENDOR_ITEM_TEMPLATE").and_then(|p| std::fs::read(p).ok());
    let (what, items) = {
        let _ops = crate::vendor::between_ops();
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let before = s.record.clone();
        let (what, delivered) = claim_in(&mut s, claim, template.as_deref())?;
        let items: Vec<(u64, Vec<u8>)> = delivered.iter()
            .filter_map(|id| s.chr().items.iter().find(|i| i.soid == *id).map(|i| (i.soid, i.element.clone())))
            .collect();
        // Encoded before the save, so no crash can leave an item the client cannot read.
        for (soid, element) in &items {
            match encode_item(element) {
                Ok(e) => s.put_item(*soid, &e),
                Err(e) => {
                    s.record = before;
                    return Err(e.context("the drop stays"));
                }
            }
        }
        s.encode_raw_items(encode_item); // what found no free slot is kept too
        s.save_or_later(&what);
        (what, items.into_iter().map(|(soid, _)| soid).collect::<Vec<_>>())
    };
    push_store_state(m, false, true, &items, &what)?;
    let engram = view(|s| s.chr().profile_object.clone().is_some_and(|profile| {
        let s = crate::investment::snapshot::Snapshot { profile, ..Default::default() };
        items.iter().filter_map(|i| s.content_of(*i)).any(crate::content::is_engram)
    })).unwrap_or(false);
    if engram {
        crate::investment::starter_quest::on_counted(crate::investment::counts::Event::Medal("engram"), 0);
    }
    Ok(what)
}

/// Take the claimed record out of the profile and put its item in the inventory, both or neither (the
/// caller saves once). Returns the log line and the instances delivered.
fn claim_in(s: &mut Store, claim: &d1_bap::loot::LootClaim, template: Option<&[u8]>) -> anyhow::Result<(String, Vec<u64>)> {
    use crate::rewards::{enemy_drops, remote};
    let (serial, word) = (claim.key as u32, claim.word as u32);
    let mut object = s.chr().profile_object.clone().ok_or_else(|| anyhow::anyhow!("no profile object"))?;
    let content = enemy_drops::take(&mut object, serial, claim.id, word)
        .ok_or_else(|| anyhow::anyhow!("no pending drop for serial {serial:#010x} word {word}: nothing given"))?;
    let item = crate::content::item_hash(content).ok_or_else(|| anyhow::anyhow!("content {content} is no item"))?;
    let class = u32::from(guardian_class(Some(&object)).unwrap_or(0));
    let before = s.record.clone();
    s.chr_mut().profile_object = Some(object);
    if crate::tables::tables().items.get(&content).is_some_and(|i| !i.instanced()) {
        let bucket = crate::content::bucket_of(content).ok_or_else(|| anyhow::anyhow!("item {item:#010x} has no bucket"));
        if let Err(e) = bucket.and_then(|b| s.deliver_stack(content, b, 1)) {
            s.record = before;
            return Err(e.context(format!("item {item:#010x} not placed, the drop stays")));
        }
        return Ok((format!("enemy drop claimed: item {item:#010x}, serial {serial:#010x}, word {word}"), Vec::new()));
    }
    let command = remote::GrantCommand {
        target: remote::GrantTarget::Key(s.identity().character),
        activity_hash: 0,
        outcome: remote::GrantOutcome::Completed,
        page: None,
        engrams: false,
        seed: None,
        source: Some("drop".into()),
        reputation: Vec::new(),
        xp: 0,
        item: Some(remote::NamedItem::Hash(item)),
    };
    let index = remote::ResponderIndex::from_slots(&s.record.account.slots);
    match remote::execute_with(s, &command, &index, class, crate::mp::enabled(), template) {
        Ok(summary) if !summary.delivered.is_empty() => {
            s.chr_mut().profile_stale = true;
            Ok((format!("enemy drop claimed: item {item:#010x}, serial {serial:#010x}, word {word}"), summary.delivered))
        }
        failed => {
            s.record = before;
            let why = failed.map_or_else(|e| format!("{e:#}"), |g| g.notes.join("; "));
            anyhow::bail!("item {item:#010x} not placed, the drop stays: {why}")
        }
    }
}

/// At a sign-on, before the stored profile is served: drops nobody claimed are removed (`D1_ENEMY_DROPS`).
pub fn clear_drops_at_signon() {
    // A drop whose claim was answered is still to be given: the next sign-on clears the others.
    if enemy_drops_mode().is_none() || claims_waiting().load(Ordering::SeqCst) > 0 {
        return;
    }
    let Some(m) = current_store() else { return };
    let cleared = (|| -> anyhow::Result<()> {
        // Without its turn nothing is cleared: the next sign-on does it.
        let _turn = crate::vendor::save_turn()?;
        ensure_profile_object(m)?;
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        if s.chr_mut().profile_object.as_deref_mut().is_some_and(crate::rewards::enemy_drops::clear) {
            s.chr_mut().profile_stale = true;
            reencode(&mut s)?;
            s.save("unclaimed enemy drops cleared")?;
        }
        Ok(())
    })();
    if let Err(e) = cleared {
        tracing::warn!("      ⛔ unclaimed enemy drops not cleared: {e:#}");
    }
}

/// XP the Guardian earned outside a store command (a bounty's), given to the equipped subclass and
/// pushed (`D1_SUBCLASS_LEVELS`).
pub fn earn_subclass_xp(amount: u32) {
    if !subclass_levels() {
        return;
    }
    let given = (|| {
        let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
        let turn = or_go_on(crate::vendor::save_turn(), "subclass XP");
        let (obj, payload) = {
            let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            (s.chr().profile_object.clone(), s.chr().profile.clone())
        };
        let (obj, payload) = obj.zip(payload).ok_or_else(|| anyhow::anyhow!("no served profile"))?;
        let (instance, element, xp) = change_subclass_xp(&obj, |x| x.saturating_add(amount))?;
        m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?.save_or_later(&format!("subclass {instance:#x} XP {xp}"));
        drop(turn);
        write_push_with_item(&payload, Some((instance, &element)))
    })();
    if let Err(e) = given {
        tracing::warn!("      ⛔ subclass XP: +{amount} not given ({e:#})");
    }
}

/// Change the XP of the subclass equipped in the decoded profile `obj`, in the store's item. The
/// caller saves and pushes it. Returns (instance, encoded element, XP).
fn change_subclass_xp(obj: &[u8], change: impl Fn(u32) -> u32) -> anyhow::Result<(u64, Vec<u8>, u32)> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    let oracle = crate::vendor::oracle_path();
    // equipped[0], the subclass, in the profile's equipped array
    let at = crate::progression::layout::EQUIPPED;
    anyhow::ensure!(obj.len() >= at + 8, "short profile");
    let instance = u64::from_le_bytes(obj[at..at + 8].try_into().unwrap());
    anyhow::ensure!(instance != 0, "no subclass equipped");
    let element = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        s.chr().items.iter().find(|i| i.soid == instance).map(|i| i.element.clone())
    }
    .ok_or_else(|| anyhow::anyhow!("subclass {instance:#x} has no stored element"))?;
    let mut el = crate::vendor::decode_object(&oracle, "0x80801732", &element, "subclass-xp-el")?;
    anyhow::ensure!(el.len() >= OFF_PROGRESS_POINTS + 4, "short element");
    let xp = change(u32::from_le_bytes(el[OFF_PROGRESS_POINTS..OFF_PROGRESS_POINTS + 4].try_into().unwrap()));
    set_element_subclass_xp(&mut el, xp)?;
    let (new_element, _) = crate::vendor::encode(&oracle, "0x80801732", &el, &crate::vendor::unique_name("subclass-xp"))?;
    m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?.put_item(instance, &new_element);
    Ok((instance, new_element, xp))
}

/// A `grant` from the activity host (`rewards::remote`): stream M's grant on the live store, then
/// the pushes. Needs `D1_REWARDS=1`.
///
/// Stream O2: every item with a 56578 content index and a known bucket is delivered into the
/// client's slots (account buckets in the account's slots, character buckets in the profile
/// object), new instances with their element (`D1_VENDOR_ITEM_TEMPLATE`), and then pushed: through
/// the vendor state when it is on (it serves the account and profile), through the store's own
/// pushes otherwise ([`push_account`], the profile push), so the wallet reaches the client with
/// `D1_VENDOR_SALES` or `D1_SOCIAL` unset.
/// ⭐ Stream O3 (integration review, finding 4): which player's store a command from the activity
/// host is for, matched by the full identity it names.
///
/// * The responder's own player (account and character both its own): its store.
/// * Another player filed in `identities.json` under that account **and** character (an `id:`
///   target), or under that character alone (a `0x` key, when exactly one player has it): that
///   player's store, opened beside the first, with the player it runs as.
/// * Anyone else: with `D1_MP=1` refused (no player of this responder has that identity, so
///   nobody is paid by mistake); with it off, the responder's own player, as before (one player
///   per process: the open world keys characters by the identity's first eight bytes).
pub fn target_store(t: &crate::rewards::remote::GrantTarget) -> anyhow::Result<(&'static Mutex<Store>, Option<Identity>)> {
    target_store_with(t, crate::mp::enabled())
}

/// [`target_store`], with `strict` (anyone no player of this responder has is refused) chosen by the caller.
fn target_store_with(t: &crate::rewards::remote::GrantTarget, strict: bool) -> anyhow::Result<(&'static Mutex<Store>, Option<Identity>)> {
    let primary = global().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    let own = primary.lock().map_err(|_| anyhow::anyhow!("poisoned"))?.identity();
    let dir = Config::from_env().map(|c| c.dir);
    target_store_in(t, primary, own, dir.as_deref(), strict, &|id| match &dir {
        Some(d) => open_other(d, id),
        None => None,
    })
}

/// [`target_store`] without the environment: `own` is `primary`'s identity, `dir` the store's
/// folder, `open` opens another player's store.
pub(crate) fn target_store_in<'a>(
    t: &crate::rewards::remote::GrantTarget,
    primary: &'a Mutex<Store>,
    own: Identity,
    dir: Option<&Path>,
    strict: bool,
    open: &dyn Fn(&Identity) -> Option<&'a Mutex<Store>>,
) -> anyhow::Result<(&'a Mutex<Store>, Option<Identity>)> {
    use crate::rewards::remote::GrantTarget;
    let (account, character) = match t {
        GrantTarget::Identity(b) => {
            let m = d1_mp::identity::MemberIdentity::parse(b).ok_or_else(|| anyhow::anyhow!("the identity does not parse"))?;
            (Some(m.account.0), m.character.0)
        }
        GrantTarget::Key(k) => (None, *k),
    };
    if own.named_by(character) && account.is_none_or(|a| a == own.account) {
        return Ok((primary, None));
    }
    let other = dir.and_then(|d| match account {
        Some(a) => filed_identity(d, a, character),
        None => filed_character(d, character),
    });
    match other {
        Some(id) if id != own => match open(&id) {
            Some(m) => Ok((m, Some(id))),
            None => anyhow::bail!("player {:#x}'s record could not be opened", id.account),
        },
        _ if strict => anyhow::bail!(
            "no player of this responder is account {} character {character:#018x} (D1_MP=1: refused, so nobody else is paid)",
            account.map(|a| format!("{a:#018x}")).unwrap_or_else(|| "?".into())
        ),
        _ => Ok((primary, None)),
    }
}

/// A `grant` for the player its identity names ([`target_store`]), run as that player, so its
/// pushes go to that player's own push files and connection.
fn grant_for_player(g: &crate::rewards::remote::GrantCommand) -> anyhow::Result<String> {
    let (m, who) = target_store(&g.target)?;
    crate::players::run_as(who, || {
        let level = level_now();
        let done = run_grant(m, g);
        if let Err(e) = cards_follow_level(level) {
            tracing::warn!("the cards' level not changed: {e:#}");
        }
        done
    })
}

/// What a completed Trials match pays beside its own rewards, as a grant of its own (`D1_TRIALS_*`; all unset: nothing).
fn pay_trials_bonus(m: &Mutex<Store>, g: &crate::rewards::remote::GrantCommand, nine: bool) {
    use crate::rewards::remote::{self, NamedItem};
    let class = u32::from(m.lock().ok().and_then(|s| guardian_class(s.chr().profile_object.as_deref())).unwrap_or(0));
    let items = remote::trials_bonus(&crate::investment::trials::Bonus::from_env(nine), class, |_| false, &mut crate::rewards::Rng::new(g.seed.unwrap_or_else(remote::clock_seed)));
    if items.is_empty() {
        return;
    }
    let cmd = remote::GrantCommand { activity_hash: 0, item: Some(NamedItem::List(items)), source: Some(crate::investment::trials::BONUS.into()), engrams: false, xp: 0, reputation: Vec::new(), page: None, ..g.clone() };
    if let Err(e) = run_grant(m, &cmd) {
        tracing::warn!("      ⛔ the Trials match's bonus was not paid: {e:#}");
    }
}

fn run_grant(m: &Mutex<Store>, g: &crate::rewards::remote::GrantCommand) -> anyhow::Result<String> {
    use crate::rewards::remote;
    anyhow::ensure!(crate::rewards::enabled(), "D1_REWARDS is off: the grant is not applied");
    let template = std::env::var_os("D1_VENDOR_ITEM_TEMPLATE").and_then(|p| std::fs::read(p).ok());
    // The profile object the character buckets are edited in: the store's (the one source of
    // truth for the current profile, integration review finding 3; the vendor state starts each op
    // from it), decoded first if need be, else the vendor state's while the store has none (never another player's).
    let vendor_on = crate::vendor::active();
    // Under the ops' turn: the Guardian who plays can change before it, and has a profile of their own.
    let (summary, wallet, profile, items) = {
        let _ops = crate::vendor::between_ops();
        if let Err(e) = ensure_profile_object(m) {
            tracing::warn!("      ⚠ rewards: the served profile did not decode ({e:#}); character-bucket items stay in the overlay");
        }
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        let seed_only = s.chr().profile.is_none() && s.chr().profile_object.is_none() && vendor_on && !crate::players::current_is_other();
        if let Some(o) = seed_only.then(crate::vendor::current_profile).flatten() {
            s.chr_mut().profile_object = Some(o);
        }
        let before = (s.record.account.slots.clone(), s.record.account.slot_instances.clone());
        let index = remote::ResponderIndex::from_slots(&before.0);
        let class = u32::from(guardian_class(s.chr().profile_object.as_deref()).unwrap_or(0));
        // Refused halfway, it leaves nothing: stacks kept from an earlier grant would be given again by the next one.
        let summary = s.whole(|s| remote::execute_with(s, g, &index, class, crate::mp::enabled(), template.as_deref()))?;
        // Encoded before the turn goes: after it, the store's element is the only one written.
        let delivered: Vec<(u64, Vec<u8>)> = summary.delivered.iter()
            .filter_map(|id| s.chr().items.iter().find(|i| i.soid == *id).map(|i| (i.soid, i.element.clone())))
            .collect();
        let items = put_encoded(&mut s, &delivered, "rewards");
        s.encode_raw_items(encode_item); // what found no free slot is kept too
        note_granted(g, &delivered);
        s.save_or_later(&format!("rewards: {}", summary.line));
        let after = (s.record.account.slots.clone(), s.record.account.slot_instances.clone());
        let wallet = after != before;
        let profile = s.chr().profile_stale && s.chr().profile_object.is_some();
        (summary, wallet, profile, items)
    };
    for n in &summary.notes {
        tracing::warn!("      💾 rewards: {n}");
    }
    let what = format!("rewards: {}", summary.line);
    let changed = wallet || profile || !items.is_empty();
    // The vendor state serves the account and profile when it is on: it publishes the store's (and
    // writes them back through `note_vendor`).
    if changed && !(vendor_on && crate::vendor::adopt_store_state(items.clone(), &what)) {
        push_store_state(m, wallet, profile, &items, &what)?;
    }
    // ⭐ The ONE completion path (integration review, finding 6): a scripted activity's completed
    // grant also runs the store's completion (`complete N`: field [6], the rewards table's
    // completion subs such as 164's CONTINUE gate, its XP topped up since the activity started,
    // unlock flags, reputation). The manifest's XP lines stay out of the grant
    // (`Adapter::xp_from_manifest` is off), so XP is paid once, by the table.
    let completion = match completion_index(g) {
        // Run fg2h: recorded already at activity_complete (`completed`): not twice (run fg2j: per
        // activity, not by the one field [6] record).
        Some(index) if completed_this_run(m, index) => format!("; store completion of {index}: already recorded"),
        Some(index) => match run_command(Command::Complete(index)) {
            Ok(w) => format!("; store completion of {index}: {w}"),
            Err(e) => format!("; store completion of {index} NOT applied: {e:#}"),
        },
        None => String::new(),
    };
    let prize = match &g.item {
        Some(remote::NamedItem::Arena(p)) if g.outcome == remote::GrantOutcome::Completed => Some(p),
        _ => None,
    };
    let won = prize.map(|p| p.won()).unwrap_or_default();
    let charged = match prize {
        Some(p) => match crate::investment::runes::won(p.tier, p.summoner, &mut crate::rewards::Rng::new(g.seed.unwrap_or_else(|| crate::rewards::arena::lot(0)))) {
            Ok(note) => note.map_or(String::new(), |n| format!("; {n}")),
            Err(e) => format!("; its rune NOT charged: {e:#}"),
        },
        None => String::new(),
    };
    let counted = match &g.source {
        // A retargeted grant is another player's result.
        Some(source) if g.outcome == remote::GrantOutcome::Completed && !summary.retargeted => {
            use crate::investment::counts::Event;
            let event = match source.as_str() {
                "script" => Some(Event::Finished),
                "patrol" => Some(Event::Patrol),
                "arena" => Some(Event::Arena(&won)),
                "public-event" => {
                    let gold = matches!(&g.item, Some(remote::NamedItem::Event(e)) if e.tier == crate::rewards::public_event::Tier::Gold);
                    Some(Event::Public(gold))
                }
                "prison-chest" => Some(Event::PrisonChest),
                "strike-hoard" => Some(Event::Medal("strike_hoard")),
                "gathered" => match &g.item {
                    Some(remote::NamedItem::Stacks(stacks)) => Some(Event::Gathered(stacks)),
                    _ => None,
                },
                s if s.starts_with("encounter:") => Some(Event::Encounter(&s["encounter:".len()..])),
                s => s.starts_with("crucible:").then_some(Event::Match(s)),
            };
            let card = crate::investment::trials::on_match(source).unwrap_or_default();
            if let Some(nine) = card.bonus {
                pay_trials_bonus(m, g, nine);
            }
            // A bounty asks for a finished Passage: only the store knows of it.
            let finished = card.finished.then(|| format!("{source}:passage"));
            let event = finished.as_deref().map(Event::Match).or(event);
            let destination = crate::tables::tables().activities.values().find(|a| a.hash == g.activity_hash).map(|a| a.destination);
            let module = destination.filter(|_| matches!(event, Some(Event::Public(_)))).and_then(crate::investment::sleeper::on_public_event);
            event.and_then(|e| crate::investment::starter_quest::on_counted(e, g.activity_hash)).unwrap_or_default() + &card.note
                + &module.map_or(String::new(), |m| format!("; {m}"))
        }
        _ => String::new(),
    };
    let played = g.outcome == remote::GrantOutcome::Completed && !summary.retargeted && g.source.as_ref().is_some_and(|s| s.starts_with("crucible:"));
    let paid = match summary.xp + if played { crate::investment::kill_xp::MATCH } else { 0 } {
        0 => String::new(),
        xp => match pay_xp(m, xp, xp, &[], "XP") {
            Ok(w) => format!("; {w}"),
            Err(e) => format!("; its {xp} XP NOT paid: {e:#}"),
        },
    };
    Ok(format!(
        "{} for {:#018x}{}: {} currency line(s), {} item(s) ({} delivered), rules {:?}{completion}{charged}{counted}{paid}",
        summary.line,
        summary.character,
        if summary.retargeted { " (the grant named another key; D1_MP is off, one player per responder: applied to it)" } else { "" },
        summary.currencies.len(),
        summary.items,
        summary.delivered.len(),
        summary.rules
    ))
}

/// The activity index whose store completion a grant runs: a completed grant from a scripted
/// activity or the activity framework (`source=script`) whose hash is in the activity table. Open-
/// world grants (events, patrols, chests) are not activity completions.
pub fn completion_index(g: &crate::rewards::remote::GrantCommand) -> Option<u16> {
    use crate::rewards::remote::GrantOutcome;
    if g.outcome != GrantOutcome::Completed || g.source.as_deref() != Some("script") {
        return None;
    }
    crate::tables::tables().activities.values().find(|a| a.hash == g.activity_hash).map(|a| a.index)
}

/// Whether an item's stored element is the raw struct (its own instance id first, little-endian) and not the client codec's bytes.
pub fn is_raw_element(soid: u64, element: &[u8]) -> bool {
    element.len() == crate::rewards::item_instance::ELEMENT_BYTES && element[..8] == soid.to_le_bytes()
}

/// An item's element as the client's codec writes it, only if the codec also reads it back.
fn encode_item(element: &[u8]) -> anyhow::Result<Vec<u8>> {
    let oracle = crate::vendor::oracle_path();
    let (e, _) = crate::vendor::encode(&oracle, "0x80801732", element, &crate::vendor::unique_name("store-grant-item"))?;
    let read = !e.is_empty() && crate::vendor::decode_object(&oracle, "0x80801732", &e, "store-item-check").is_ok_and(|o| !o.is_empty());
    anyhow::ensure!(read, "encoded to nothing the client reads");
    Ok(e)
}

/// Store new forms of held items as the client's codec writes them, while the caller holds the save turn. Returns the
/// ones stored, which are the ones to push: an element the codec does not read back is not, and the store keeps the one
/// it had. An equipped item with an empty element fails the next sign-on
/// (error.investment_server_object_instance_not_found).
fn put_encoded(s: &mut Store, items: &[(u64, Vec<u8>)], what: &str) -> Vec<u64> {
    let mut stored = Vec::new();
    for (soid, element) in items {
        match encode_item(element) {
            Ok(e) => {
                s.put_item(*soid, &e);
                stored.push(*soid);
            }
            Err(err) => tracing::warn!("      ⛔ {what}: item {soid:#x}: {err:#}; kept as it was, not pushed"),
        }
    }
    stored
}

/// Push one item and the profile (`profile` while a later writer waits: it may have saved an item that is not sent
/// yet) as the store holds them when this push goes out, so that an older one never follows a newer one. False when
/// the item left the store or the client has it: a push takes every item along that was not sent yet, so a kill's eleven
/// go out in one, not in eleven with 0.25 s between them (engrams came 5 s late, and later the faster the kills).
fn push_stored_item(m: &Mutex<Store>, soid: u64, profile: &[u8]) -> anyhow::Result<bool> {
    let push = profile_push_file();
    let turn = push.as_deref().map(|p| push_writer(p).reserve());
    if let (Some(push), Some(turn)) = (&push, &turn) {
        turn.wait_to_push(push);
    }
    let (element, newest) = {
        let s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        (s.chr().items.iter().find(|i| i.soid == soid && s.unsent.contains(&soid)).map(|i| i.element.clone()), s.chr().profile.clone())
    };
    let Some(element) = element else { return Ok(false) };
    if let (Some(push), Some(turn)) = (&push, &turn) {
        let newest = newest.filter(|_| turn.last());
        write_push_locked(turn, push, newest.as_deref().unwrap_or(profile), Some((soid, &element)))?;
    }
    Ok(true)
}

/// The store's own pushes for a change the vendor state did not serve: the profile (re-encoded
/// from the edited object; each new item rides its own push) and the account.
fn push_store_state(m: &Mutex<Store>, wallet: bool, profile: bool, items: &[u64], what: &str) -> anyhow::Result<()> {
    if profile || !items.is_empty() {
        let encoded = {
            let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            if s.chr().profile_stale {
                reencode(&mut s)?;
                s.save_or_later(what);
            }
            s.chr().profile.clone().unwrap_or_default()
        };
        let mut pushed = 0usize;
        for soid in items {
            if push_stored_item(m, *soid, &encoded)? {
                wait_for_item_taken();
                pushed += 1;
            }
        }
        // The profile goes on its own when no item rode with it (none given, or every one was skipped above):
        // it was re-encoded either way.
        if pushed == 0 {
            write_push(&encoded)?;
        }
        tracing::warn!("      ⭐ {what}: profile pushed by the player store ({pushed} of {} item(s))", items.len());
    }
    if wallet {
        push_account(what)?;
        tracing::warn!("      ⭐ {what}: account pushed by the player store (vendor state off)");
    }
    Ok(())
}

/// What a hand-off changes in the record (no I/O): the next activity, and whether the completed
/// activity's completion still has to be written into the profile's current-activity field
/// (field [6], `progression::layout::ACTIVITY`). `from` is the completed activity's index.
pub fn note_handoff(s: &mut Store, h: &crate::rewards::remote::HandOffCommand, strict: bool) -> anyhow::Result<(HandOff, Option<u16>)> {
    let (_, retargeted) = crate::rewards::remote::resolve_target(&h.target, &s.identity(), strict)?;
    let t = crate::tables::tables();
    if let (Some(hash), Some(row)) = (h.next_hash, t.activities.get(&h.next)) {
        anyhow::ensure!(row.hash == hash, "activity {} is {:#010x} in the activity table, the hand-off says {hash:#010x}", h.next, row.hash);
    }
    let from = h.from.and_then(|hash| t.activities.values().find(|a| a.hash == hash).map(|a| a.index));
    if let (Some(hash), None) = (h.from, from) {
        tracing::warn!("      ⚠ handoff: the completed activity {hash:#010x} is not in the activity table; only the next activity is recorded");
    }
    let rev = s.record.revision + 1;
    let record = HandOff { activity: h.next, hash: h.next_hash, from, revision: rev };
    s.chr_mut().next_activity = Some(record.clone());
    // The completion goes into field [6] unless the profile already shows it.
    let shown = s.chr().summary.as_ref().and_then(|x| x.activity);
    let complete = from.filter(|f| shown != Some((*f, true)));
    s.save_or_later(&format!("handoff: next activity {}{}{}", h.next, from.map(|f| format!(" after {f}")).unwrap_or_default(),
                             if retargeted { " (named another key; one player per responder)" } else { "" }));
    Ok((record, complete))
}

/// A `handoff` from the activity host (stream K's `activity_hand_off`; cine_reveal -> the Tower):
/// record the next activity, write the completed activity's completion into the profile the
/// client selects its next activity from (field [6], as the client moved from 164 to 165 once 164
/// was recorded complete there: notes/ps4-56578-continue-tower-2026-10-29.md), and push it.
fn run_handoff(m: &Mutex<Store>, h: &crate::rewards::remote::HandOffCommand) -> anyhow::Result<String> {
    let (record, complete) = {
        let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        note_handoff(&mut s, h, crate::mp::enabled())?
    };
    let what = format!("next activity {} ({}){}", record.activity,
                       record.hash.map(|x| format!("{x:#010x}")).unwrap_or_else(|| "hash not given".into()),
                       record.from.map(|f| format!(", after {f}")).unwrap_or_default());
    match complete {
        // The same edit as `complete N`: field [6] completed, the reward row's subs, then the push.
        Some(from) => Ok(format!("{what}; {}", run_command(Command::Complete(from))?)),
        None => {
            push_profile("handoff")?;
            Ok(format!("{what}; the profile already shows the completion"))
        }
    }
}

/// The activity index a completed activity's hash names (the activity table).
pub fn activity_index_of(hash: u32) -> Option<u16> {
    crate::tables::tables().activities.values().find(|a| a.hash == hash).map(|a| a.index)
}

/// A `completed` from the activity host (run fg2h): the scripts' `activity_complete`, recorded at
/// once with the same edit as `complete N` (field [6] completed, the rewards table's subs, XP) and
/// pushed, so the client holds the completion before the activity ends. The grant at the results
/// then finds it done and does not complete it again.
fn run_completed(m: &Mutex<Store>, hash: u32, aside: bool) -> anyhow::Result<String> {
    let index = activity_index_of(hash).ok_or_else(|| anyhow::anyhow!("activity {hash:#010x} is not in the activity table"))?;
    if completed_this_run(m, index) {
        return Ok(format!("activity {index} ({hash:#010x}): already completed in this run"));
    }
    if aside {
        let w = run_command(Command::CompleteAside(index))?;
        // Field [6] did not move, so the record notes the completion itself.
        let events = {
            let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
            let (xp, level) = s.chr().summary.as_ref().map_or((0, 1), |x| (x.xp, x.level));
            let revision = s.record.revision + 1;
            let e = s.record_completion(index, xp, level, revision);
            s.save_or_later(&format!("activity {index} completed aside"));
            e
        };
        for e in &events {
            tracing::warn!("      💾 {e}");
        }
        crate::vendor::hand_out_mission_items(crate::players::current());
        return Ok(format!("activity {index} ({hash:#010x}) completed aside at activity_complete (lab stand-in): {w}"));
    }
    run_command(Command::Complete(index)).map(|w| format!("activity {index} ({hash:#010x}) completed at activity_complete: {w}"))
}

/// `uncompleted`: the profile's completion subs for the activity cleared (and pushed), then its
/// completion record dropped, so neither the client nor the store counts it completed.
fn run_uncompleted(m: &Mutex<Store>, hash: u32) -> anyhow::Result<String> {
    let index = activity_index_of(hash).ok_or_else(|| anyhow::anyhow!("activity {hash:#010x} is not in the activity table"))?;
    let w = run_command(Command::Uncomplete(index))?;
    let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    if s.chr_mut().completions.remove(&index).is_some() {
        s.save_or_later(&format!("activity {index} completion record dropped"));
    }
    Ok(format!("activity {index} ({hash:#010x}) uncompleted: {w}"))
}

/// `recompleted`: the completion subs back (no XP) and a completion record, without the record's
/// rewards (unlocks, reputation), which the first completion already gave. Already completed: left.
fn run_recompleted(m: &Mutex<Store>, hash: u32) -> anyhow::Result<String> {
    let index = activity_index_of(hash).ok_or_else(|| anyhow::anyhow!("activity {hash:#010x} is not in the activity table"))?;
    if m.lock().ok().is_some_and(|s| s.chr().completions.contains_key(&index)) {
        return Ok(format!("activity {index} ({hash:#010x}) is already completed: left"));
    }
    let w = run_command(Command::Recomplete(index))?;
    let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let xp = s.chr().summary.as_ref().map_or(0, |x| x.xp);
    let revision = s.record.revision + 1;
    let entry = s.chr_mut().completions.entry(index).or_default();
    entry.count = entry.count.max(1);
    entry.xp_after = xp;
    entry.revision = revision;
    s.save_or_later(&format!("activity {index} completion restored"));
    drop(s);
    crate::vendor::hand_out_mission_items(crate::players::current());
    Ok(format!("activity {index} ({hash:#010x}) recompleted: {w}"))
}

/// The videos on the Director that have a completion flag: the Age of Triumph's, two activities with one flag (6830). While it is
/// unset the Tower opens with the first; set, it offers the second to watch again (finding: Project Golden Age).
const VIDEOS: [u16; 2] = [571, 572];

/// The row an investment 105 names, when it is one of [`VIDEOS`]: no other activity is completed on the client's word.
pub fn watched_video(req: &[u8]) -> Option<u16> {
    let row = u16::from_be_bytes([*req.first()?, *req.get(1)?]) ^ 0x8000;
    VIDEOS.contains(&row).then_some(row)
}

/// The current player has seen the video `row`: its completion flag, without XP or rewards, kept and pushed.
pub fn record_video(row: u16) -> anyhow::Result<String> {
    let m = current_store().ok_or_else(|| anyhow::anyhow!("the store is off"))?;
    let hash = crate::tables::tables().activities.get(&row).ok_or_else(|| anyhow::anyhow!("activity {row} is not in the activity table"))?.hash;
    run_recompleted(m, hash)
}

/// The current player's quest mission `index` is past the film that gives the subclass: kept, and given from there on.
fn note_subclass_earned(m: &Mutex<Store>, index: u16) -> anyhow::Result<String> {
    use crate::rewards::mission_items::{given, ATTR_EARNED};
    let mut s = m.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let mut earned = given(s.chr().attributes.get(ATTR_EARNED));
    if !earned.contains(&index.into()) {
        earned.push(index.into());
        s.set_character_attribute(ATTR_EARNED, earned.into());
        s.save_or_later(&format!("activity {index}: the subclass is earned"));
    }
    drop(s);
    crate::vendor::hand_out_mission_items(crate::players::current());
    Ok(format!("activity {index}: the subclass is earned"))
}

/// [`Store::completed_this_run`] on a locked store.
fn completed_this_run(m: &Mutex<Store>, index: u16) -> bool {
    m.lock().ok().is_some_and(|s| s.completed_this_run(index))
}

/// Since when the profile push waits for the client's 104: it goes with that reply, as the live host's `ffff` reset did, and not
/// before (`main.rs` reads this). The client sends 104 once it knows where it goes after an activity, and it looks that up by the
/// activity the profile shows as the current one. With the reset there first it says "unable to activity-chain" and stays in orbit.
/// By the player's push file.
static PUSH_ON_104: Mutex<BTreeMap<Option<PathBuf>, std::time::Instant>> = Mutex::new(BTreeMap::new());
/// How long it waits at most (ours): then it goes as any other push does.
const HOLD_FOR_104: std::time::Duration = std::time::Duration::from_secs(10);

fn hold_push_for_104() {
    PUSH_ON_104.lock().unwrap_or_else(|e| e.into_inner()).insert(profile_push_file(), std::time::Instant::now());
}

/// Whether a profile push is waiting for the client's 104 (taken: true once).
pub fn take_push_on_104() -> bool {
    PUSH_ON_104.lock().unwrap_or_else(|e| e.into_inner()).remove(&profile_push_file()).is_some()
}

/// Whether the push has to wait for it still.
pub fn push_held_for_104() -> bool {
    PUSH_ON_104.lock().unwrap_or_else(|e| e.into_inner()).get(&profile_push_file()).is_some_and(|since| since.elapsed() < HOLD_FOR_104)
}

/// The file the store writes beside its control file, for the activity host to read back at an
/// activity's launch: `<control>` with the extension `state.json` (`store-control.state.json`).
pub fn state_file_for(control: &Path) -> PathBuf {
    control.with_extension("state.json")
}

/// Each player's class (0 Titan, 1 Hunter, 2 Warlock) by his character's and his profile's SOID ([`Identity::named_by`]):
/// `s`'s and every other player's this responder has open. A class nothing says is left out.
fn classes(s: &Store) -> serde_json::Map<String, Value> {
    let of = |s: &Store| {
        let who = s.identity();
        let c = s.chr();
        let object = c.profile_object.clone().or_else(|| decoded(&crate::vendor::oracle_path(), "0x80801743", c.profile.as_ref()?).ok());
        let class = guardian_class(object.as_deref())?;
        Some([who.character, who.profile].map(|id| (format!("{id:#018x}"), Value::from(class))))
    };
    // `try_lock`: `s` may be one of them.
    let others: Vec<_> = others().into_iter().filter_map(|m| m.try_lock().ok().and_then(|o| of(&o))).collect();
    others.into_iter().chain(of(s)).flatten().collect()
}

/// Counts the changes of who plays in any store: the state file follows them ([`guardians_playing`]).
static GUARDIANS_CHANGED: AtomicUsize = AtomicUsize::new(0);

/// The Guardian who plays (its record's key) by its player's character's and profile's SOID, for `s` and every other
/// player's store this responder has open: what one Guardian was paid this week is not counted for another.
fn guardians_playing(s: &Store) -> serde_json::Map<String, Value> {
    let of = |s: &Store| {
        let who = s.identity();
        [who.character, who.profile].map(|id| (format!("{id:#018x}"), Value::from(format!("{:#018x}", s.character))))
    };
    // `try_lock`: `s` may be one of them.
    let others: Vec<_> = others().into_iter().filter_map(|m| m.try_lock().ok().map(|o| of(&o))).collect();
    others.into_iter().chain([of(s)]).flatten().collect()
}

/// What the activity host reads back: the signed-on character (`character`: the player's own SOID, which its commands
/// name; `guardian`: the record's key of the one who plays), its checkpoints (the `step` the
/// host wrote, `checkpoints::parse_step`), its weekly loot lockouts and the last grants.
pub fn state_json(s: &Store) -> Value {
    let c = s.chr();
    serde_json::json!({
        "schema": SCHEMA_VERSION,
        "revision": s.record.revision,
        "player": s.record.player,
        "account": format!("{:#018x}", s.record.account_soid),
        "character": format!("{:#018x}", s.own),
        "guardian": format!("{:#018x}", s.character),
        "checkpoints": c.checkpoints.iter().map(|(a, cp)| (a.to_string(), Value::String(cp.step.clone()))).collect::<serde_json::Map<_, _>>(),
        "classes": classes(s),
        "guardians": guardians_playing(s),
        "lockouts": c.lockouts.iter().map(|(a, l)| (a.to_string(), serde_json::json!(l))).collect::<serde_json::Map<_, _>>(),
        "grants": c.attributes.get(crate::rewards::remote::ATTR_GRANTS).cloned().unwrap_or(Value::Array(Vec::new())),
        "next_activity": c.next_activity.as_ref().map(|h| serde_json::json!({"activity": h.activity, "hash": h.hash, "from": h.from})),
    })
}

/// The items of the last completed grants, for the ACTIVITY REWARDS screen: one line per grant, `<target> <activity
/// hash> <decoded element, hex>` (`d1-activity-host`'s `checkpoints::granted_file_for` reads them back). A grant shows
/// one item, the first weapon, armour piece or ship it gave: no private capture of the original (35) shows more, and
/// none shows an engram or a currency.
static GRANTED: Mutex<Vec<String>> = Mutex::new(Vec::new());
/// [`GRANTED`] has a line its file does not have yet.
static GRANTED_NEW: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

/// The file [`GRANTED`] goes to: `<control>` with the extension `granted`.
pub fn granted_file_for(control: &Path) -> PathBuf {
    control.with_extension("granted")
}

fn note_granted(g: &crate::rewards::remote::GrantCommand, items: &[(u64, Vec<u8>)]) {
    if completion_index(g).is_none() {
        return;
    }
    let content = |e: &[u8]| e.get(ITEM_CONTENT..ITEM_CONTENT + 2).map(|b| u16::from_le_bytes([b[0], b[1]]));
    let shown = items.iter().find(|(_, e)| content(e).is_some_and(crate::content::is_shown_as_reward));
    let (Some((_, element)), Ok(mut lines)) = (shown, GRANTED.lock()) else { return };
    let hex: String = element.iter().map(|b| format!("{b:02x}")).collect();
    lines.push(format!("{} {:#010x} {hex}", g.target.word(), g.activity_hash));
    let drop = lines.len().saturating_sub(64);
    lines.drain(..drop);
    GRANTED_NEW.store(true, std::sync::atomic::Ordering::Release);
}

fn write_state(control: &Path) {
    if GRANTED_NEW.swap(false, std::sync::atomic::Ordering::AcqRel) {
        let granted = GRANTED.lock().map(|l| l.join("\n")).unwrap_or_default();
        if let Err(e) = atomic_write(&granted_file_for(control), granted.as_bytes()) {
            GRANTED_NEW.store(true, std::sync::atomic::Ordering::Release);
            tracing::warn!("      ⛔ player store granted file: {e:#}");
        }
    }
    let Some(text) = view(|s| serde_json::to_string_pretty(&state_json(s))) else { return };
    let r = text.map_err(anyhow::Error::from).and_then(|t| atomic_write(&state_file_for(control), t.as_bytes()));
    if let Err(e) = r {
        tracing::warn!("      ⛔ player store state file: {e:#}");
    }
}

/// Take the control file's commands: rename it `.taken` first, then read that, so a line another
/// process appends meanwhile goes to a new file and waits for the next poll instead of being lost.
fn take_commands(path: &Path) -> Option<String> {
    let taken = path.with_extension("taken");
    std::fs::rename(path, &taken).ok()?;
    // An append that opened the file just before the rename finishes into `.taken`.
    std::thread::sleep(std::time::Duration::from_millis(50));
    read_taken(&taken)
}

/// The commands taken are nowhere else, and the next ones replace them: a file another program holds for a moment is read again,
/// up to a minute.
fn read_taken(taken: &Path) -> Option<String> {
    let mut tries = 0;
    loop {
        match std::fs::read(taken) {
            Ok(bytes) => return Some(String::from_utf8_lossy(&bytes).into_owned()),
            Err(e) if tries == 240 => {
                tracing::error!("      ⛔ player store: {} not read ({e}): its commands are NOT run", taken.display());
                return None;
            }
            Err(_) => std::thread::sleep(std::time::Duration::from_millis(250)),
        }
        tries += 1;
    }
}

/// Poll the control file once a second: each line is a [`Command`]; the file is renamed `.taken`.
/// After each batch, each other change of the store and at the start its state file is written for the activity host.
fn start_control(path: PathBuf) {
    // `global()` calls this from inside its own `OnceLock` initialiser, so nothing here may touch the
    // store on this thread: `write_state` reads it through `global()`, and that re-entrant
    // initialisation deadlocked the responder before it listened (run fg1b, 6 Nov 2026). The thread
    // writes the first state file instead; its `global()` waits until the initialiser has returned.
    std::thread::spawn(move || {
        write_state(&path);
        control_loop(path)
    });
}

/// One player's kills in the same read are paid together: every payment re-encodes the profile and pushes the items.
fn merge_kills<'a>(commands: impl Iterator<Item = (&'a str, anyhow::Result<Command>)>) -> Vec<(&'a str, anyhow::Result<Command>)> {
    let mut out: Vec<(&str, anyhow::Result<Command>)> = Vec::new();
    for (line, command) in commands {
        if let Ok(Command::Kill(who, kills)) = &command {
            let earlier = out.iter_mut().find_map(|(_, c)| match c {
                Ok(Command::Kill(w, all)) if w == who => Some(all),
                _ => None,
            });
            if let Some(all) = earlier {
                all.extend(kills.iter().cloned());
                continue;
            }
        }
        out.push((line, command));
    }
    out
}

fn control_loop(path: PathBuf) {
    // Another character, or a new one: the state file names his class before he joins an activity.
    let now = || (view(|s| (s.character, s.record.revision)), GUARDIANS_CHANGED.load(Ordering::Relaxed));
    let mut written = now();
    loop {
        if let Some(text) = take_commands(&path) {
            let lines = text.lines().map(str::trim).filter(|l| !l.is_empty() && !l.starts_with('#'));
            for (line, command) in merge_kills(lines.map(|l| (l, parse_command(l)))) {
                match command.and_then(run_command) {
                    Ok(w) => tracing::warn!("      💾 control {line:?}: {w}"),
                    Err(e) => tracing::warn!("      ⛔ control {line:?}: {e:#}"),
                }
            }
            write_state(&path);
            written = now();
        } else if now() != written {
            write_state(&path);
            written = now();
        }
        std::thread::sleep(std::time::Duration::from_secs(1));
    }
}

// ── serde helpers ───────────────────────────────────────────────────────────────────────────

mod b64 {
    use base64::Engine;
    use serde::{Deserialize, Deserializer, Serializer};
    const E: base64::engine::GeneralPurpose = base64::engine::general_purpose::STANDARD;

    pub fn serialize<S: Serializer>(v: &[u8], s: S) -> Result<S::Ok, S::Error> {
        s.serialize_str(&E.encode(v))
    }

    pub fn deserialize<'de, D: Deserializer<'de>>(d: D) -> Result<Vec<u8>, D::Error> {
        E.decode(String::deserialize(d)?).map_err(serde::de::Error::custom)
    }

    pub mod opt {
        use super::E;
        use base64::Engine;
        use serde::{Deserialize, Deserializer, Serializer};

        pub fn serialize<S: Serializer>(v: &Option<Vec<u8>>, s: S) -> Result<S::Ok, S::Error> {
            match v {
                Some(b) => s.serialize_some(&E.encode(b)),
                None => s.serialize_none(),
            }
        }

        pub fn deserialize<'de, D: Deserializer<'de>>(d: D) -> Result<Option<Vec<u8>>, D::Error> {
            Option::<String>::deserialize(d)?.map(|t| E.decode(t).map_err(serde::de::Error::custom)).transpose()
        }

        /// The client's own settings and marks: what cannot be read counts as not there, and does not cost the record.
        pub fn or_none<'de, D: Deserializer<'de>>(d: D) -> Result<Option<Vec<u8>>, D::Error> {
            let v = serde_json::Value::deserialize(d)?;
            let read = v.as_str().and_then(|t| E.decode(t).ok());
            if read.is_none() && !v.is_null() {
                tracing::warn!("      ⛔ player store: user data of the client that cannot be read is left out");
            }
            Ok(read)
        }
    }
}

mod hex64 {
    use serde::{Deserialize, Deserializer, Serializer};

    fn parse<E: serde::de::Error>(t: &str) -> Result<u64, E> {
        u64::from_str_radix(t.trim_start_matches("0x"), 16).map_err(E::custom)
    }

    pub fn serialize<S: Serializer>(v: &u64, s: S) -> Result<S::Ok, S::Error> {
        s.serialize_str(&format!("{v:#018x}"))
    }

    pub fn deserialize<'de, D: Deserializer<'de>>(d: D) -> Result<u64, D::Error> {
        parse(&String::deserialize(d)?)
    }

    pub mod opt {
        use serde::{Deserialize, Deserializer, Serializer};

        pub fn serialize<S: Serializer>(v: &Option<u64>, s: S) -> Result<S::Ok, S::Error> {
            match v {
                Some(x) => s.serialize_some(&format!("{x:#018x}")),
                None => s.serialize_none(),
            }
        }

        pub fn deserialize<'de, D: Deserializer<'de>>(d: D) -> Result<Option<u64>, D::Error> {
            Option::<String>::deserialize(d)?.map(|t| super::parse(&t)).transpose()
        }
    }
}

#[cfg(test)]
mod tests {
    /// A used head takes the first entry that is free or over, and its own one again.
    #[test]
    fn a_timed_effect_takes_a_free_entry() {
        let mut obj = vec![0xFFu8; PEER_TIMED_AT + 128];
        let entry = |obj: &[u8], i: usize| (obj[PEER_TIMED_AT + 16 * i], i64::from_le_bytes(obj[PEER_TIMED_AT + 16 * i + 8..][..8].try_into().unwrap()));
        assert!(write_timed_effect(&mut obj, 19, 100, 1_900) && write_timed_effect(&mut obj, 35, 200, 2_000));
        assert_eq!((entry(&obj, 0), entry(&obj, 1)), ((19, 1_900), (35, 2_000)));
        assert!(write_timed_effect(&mut obj, 35, 1_950, 3_750) && write_timed_effect(&mut obj, 7, 1_950, 3_000));
        assert_eq!((entry(&obj, 0), entry(&obj, 1), entry(&obj, 2).0), ((7, 3_000), (35, 3_750), 0xFF));
    }

    /// A waiting coin is on the Guardian and on the account's list, and gone from both once it is spent.
    #[test]
    fn a_waiting_coin_shows_its_effect_until_it_is_spent() {
        let d = tempdir("coin");
        let mut s = open(&d.0, &Sources::default());
        assert!(!s.listed_now().contains(&4923));
        s.set_character_attribute("investment.three_of_coins", serde_json::json!([1, true]));
        let waits = s.listed_now();
        assert!(waits.contains(&4923));
        let perks = |obj: &[u8]| (0..3).map(|i| u16::from_le_bytes(obj[0x798 + 2 * i..][..2].try_into().unwrap())).collect::<Vec<_>>();
        let mut card = vec![0u8; PEER_STRUCT];
        card[0x798..0x7D8].chunks_exact_mut(2).for_each(|p| p.copy_from_slice(&256u16.to_le_bytes()));
        card[0x798..0x79A].copy_from_slice(&7u16.to_le_bytes());
        assert!(write_flag_perks(&mut card, &waits) && !write_flag_perks(&mut card, &waits), "once");
        assert_eq!(perks(&card), [7, 857, 256]);
        s.set_character_attribute("investment.three_of_coins", serde_json::json!([1, false]));
        assert!(write_flag_perks(&mut card, &s.listed_now()));
        assert_eq!(perks(&card), [7, 256, 256]);
    }

    #[test]
    fn a_profile_follows_only_an_unlock_object_that_changed() {
        let mut served = BTreeMap::new();
        let mut tells = |account, tail: &[u8]| unlocks_changed(&mut served, account, tail);
        assert!(!tells(1, &[1]), "the sign-in's");
        assert!(!tells(1, &[1]) && !tells(2, &[2]), "the same, and somebody else's first");
        assert!(tells(1, &[1, 2]) && !tells(1, &[1, 2]), "once for each change");
    }

    #[test]
    fn a_record_with_another_players_account_payload_is_repaired_when_it_opens() {
        let d = tempdir("reowned-account");
        let id = |n: u64| Identity { account: 0xD101_0000_0000_0001 + n, character: 0xD101_0000_0000_0101 + n, profile: 0xD101_0000_0000_0201 + n };
        let payload = |i: Identity| d1_bap::account_rsat_with_fields(i.account, &[i.character], i.profile, &[]);
        let (own, other) = (id(0x4000), id(0x6000));
        assert_ne!(payload(own), payload(other));
        for (stored, saves) in [(payload(other), 1), (payload(FIXTURE_IDS), 1), (payload(own), 0)] {
            let mut s = Store::open(&d.0, own.account, own.character, own.profile, &lab_sources()).unwrap();
            s.record.account.payload = Some(stored);
            s.save("test").unwrap();
            let before = s.record.revision;
            let s = Store::open(&d.0, own.account, own.character, own.profile, &lab_sources()).unwrap();
            assert_eq!(s.record.account.payload, Some(payload(own)));
            assert_eq!(s.record.revision, before + saves);
        }
    }

    /// The starter quest's swap hook sees every command that records an activity completed.
    #[test]
    fn every_completion_command_reaches_the_starter_quest_hook() {
        for cmd in [Command::Complete(164), Command::CompleteAside(164), Command::Recomplete(164)] {
            assert_eq!(completed_activity(&cmd), Some(164), "{cmd:?}");
        }
        assert_eq!(completed_activity(&Command::Activity(164)), None);
        assert_eq!(completed_activity(&Command::Uncomplete(164)), None);
    }

    /// The gear's Light: each weighted equip index's item at curve 0 (level +0x18 plus the quality
    /// of +0x20), weighted 10 armour / 8 class item, Ghost, artifact / 12 weapons of 100. A level-40
    /// helmet with curve offset 70 is 40 + 7 = 47 -> 270; level-40 items with offset 0 are 200;
    /// special, heavy and artifact are empty: (2700 + 6000 + 1600 + 1600 + 2400) / 100 = 143.
    #[test]
    fn gear_light_weights_the_equipped_items_by_curve_0() {
        use super::*;
        use crate::investment::snapshot::element as el;
        // The decoded profile object (0x80801743) is 29,560 bytes (`Character::profile_object`).
        let mut profile = vec![0u8; 29_560];
        let element = |soid: u64, level: i32, offset: i16| {
            let mut e = vec![0u8; crate::rewards::item_instance::ELEMENT_BYTES];
            e[..8].copy_from_slice(&soid.to_le_bytes());
            e[el::LEVEL..el::LEVEL + 4].copy_from_slice(&level.to_le_bytes());
            e[el::CURVE_OFFSET..el::CURVE_OFFSET + 2].copy_from_slice(&offset.to_le_bytes());
            (soid, e)
        };
        let mut items = Vec::new();
        // equip index: 1 head, 2 arms, 3 chest, 4 legs, 5 class item, 6 primary, 11 Ghost.
        for (index, offset) in [(1usize, 70i16), (2, 0), (3, 0), (4, 0), (5, 0), (6, 0), (11, 0)] {
            let soid = 0xD100_0000_0000_1000 + index as u64;
            let at = crate::progression::layout::EQUIPPED + 8 * index;
            profile[at..at + 8].copy_from_slice(&soid.to_le_bytes());
            items.push(element(soid, 40, offset));
        }
        let lookup = |items: &Vec<(u64, Vec<u8>)>| {
            let items = items.clone();
            move |soid: u64| items.iter().find(|(s, _)| *s == soid).map(|(_, e)| e.clone())
        };
        assert_eq!(gear_light(&profile, lookup(&items)), Some(143));
        // A missing element is not guessed: None, and the cards keep their Light.
        items.pop();
        assert_eq!(gear_light(&profile, lookup(&items)), None);
        // Every weighted index filled (special 7, heavy 8, artifact 16 at level 40, offset 0 = 200):
        // + 2400 + 2400 + 1600 = 20700 / 100 = 207.
        for index in [7usize, 8, 16, 11] {
            let soid = 0xD100_0000_0000_1000 + index as u64;
            let at = crate::progression::layout::EQUIPPED + 8 * index;
            profile[at..at + 8].copy_from_slice(&soid.to_le_bytes());
            items.push(element(soid, 40, 0));
        }
        assert_eq!(gear_light(&profile, lookup(&items)), Some(207));
        // Beside the head item (7 tenths of a level up, weight 10) everything is at 200, and its own element isn't asked for.
        let head = 0xD100_0000_0000_1001;
        assert_eq!(gear_light_beside(&profile, head, |soid| if soid == head { None } else { lookup(&items)(soid) }), Some(200));
        assert_eq!(gear_light_beside(&profile, 0xBAD, lookup(&items)), Some(207), "something that isn't worn");
        // Nothing equipped is Light 0.
        assert_eq!(gear_light(&vec![0u8; 29_560], |_| None), Some(0));
    }

    /// A created look replaces identity and customization f0..f9 and nothing else: the object's
    /// key, the profile's last-orbited destination (f10, +0x28) and the wear-helmet field (+0x2C)
    /// stay.
    #[test]
    fn a_created_look_keeps_the_key_the_destination_and_the_helmet_field() {
        let mut obj = vec![0u8; 0x40];
        obj[..8].copy_from_slice(&0xD100_0000_0000_0201u64.to_le_bytes());
        obj[0x28..0x2C].copy_from_slice(&0x9320_15BBu32.to_le_bytes());
        obj[0x2C] = 1;
        let mut look = [0u8; d1_bap::character_lifecycle::LOOK_BYTES];
        look[..3].copy_from_slice(&[1, 1, 0]); // Awoken, female, Titan
        look[4..6].copy_from_slice(&551i16.to_le_bytes());
        assert!(super::write_look(&mut obj, &look));
        assert_eq!(&obj[8..11], &[1, 1, 0]);
        assert_eq!(i16::from_le_bytes([obj[0x0C], obj[0x0D]]), 551);
        assert_eq!(u64::from_le_bytes(obj[..8].try_into().unwrap()), 0xD100_0000_0000_0201, "the key");
        assert_eq!(u32::from_le_bytes(obj[0x28..0x2C].try_into().unwrap()), 0x9320_15BB, "the destination");
        assert_eq!(obj[0x2C], 1, "the helmet field");
        assert!(!super::write_look(&mut vec![0u8; 0x20], &look), "too short: left alone");
    }

    /// A created profile with an empty progression table gets the completion and faction progressions at
    /// zero; one that already has some keeps their values and gains only the missing ones.
    #[test]
    fn a_created_profile_gets_the_completion_progressions() {
        use crate::progression::{layout, progressions, set_progress, COMPLETION_PROGRESSIONS};
        let mut obj = vec![0u8; layout::OBJECT_BYTES];
        let msg = super::seed_created_progressions(&mut obj);
        assert!(msg.contains("17 completion and faction progression(s) added (0 -> 17)"), "{msg}");
        let p = progressions(&obj);
        for id in COMPLETION_PROGRESSIONS.into_iter().chain(crate::progression::FACTION_PROGRESSIONS) {
            assert_eq!(p.get(&id), Some(&(0, 0, 0)), "progression {id}");
        }

        let mut obj = vec![0u8; layout::OBJECT_BYTES];
        set_progress(&mut obj, 117, 4_000).unwrap();
        let msg = super::seed_created_progressions(&mut obj);
        assert!(msg.contains("16 completion and faction progression(s) added (1 -> 17)"), "{msg}");
        assert_eq!(progressions(&obj)[&117].0, 4_000, "existing progress kept");
        assert!(super::seed_created_progressions(&mut obj).contains("already there (17)"));

        assert!(super::seed_created_progressions(&mut vec![0u8; 0x40]).starts_with("⛔"), "not a profile object");
    }

    /// The class kit goes into each bucket's first occupied slot and keeps its instance; an empty
    /// bucket and an account bucket are left alone; the item element's content index follows.
    /// Every 56578 creation record gives the same five profile flags; a created Guardian's record
    /// becomes exactly those (the served save's other completions cleared).
    #[test]
    fn a_created_guardian_starts_with_its_creation_records_flags() {
        let want = vec![(341, 2), (673, 2), (693, 2), (706, 2), (826, 2)];
        for class in 0..3 {
            for race in 0..3 {
                let mut got = creation_profile_flags(class, race);
                got.sort();
                assert_eq!(got, want, "class {class} race {race}");
            }
        }
        assert!(creation_profile_flags(3, 0).is_empty());
        let mut obj = vec![0u8; layout::COMPLETIONS + layout::COMPLETION_BYTES + 4];
        obj[layout::COMPLETIONS + 42] = 2; // Restoration, from a later save
        obj[layout::COMPLETIONS + layout::COMPLETION_BYTES] = 9; // past the record: kept
        assert!(write_completion_record(&mut obj, &want));
        assert_eq!(progression::completion_subs(&obj).into_iter().collect::<Vec<_>>(), want);
        assert_eq!(obj[layout::COMPLETIONS + layout::COMPLETION_BYTES], 9);
        assert!(!write_completion_record(&mut obj, &[(2200, 2)]));
        assert!(!write_completion_record(&mut [0u8; 16], &want));
    }

    /// The second subclass is a copy of the held subclass slot in the bucket's next empty slot,
    /// with its own content and instance; once held, it is not added again.
    #[test]
    fn a_second_subclass_copies_the_held_slot_with_its_own_content_and_instance() {
        let info = crate::store::bucket(0x06).expect("the subclass bucket");
        let mut p = vec![0u8; crate::store::PROFILE_SLOTS + 32 * crate::store::PROFILE_SLOT_COUNT];
        for s in info.first..info.first + info.count {
            let e = crate::store::PROFILE_SLOTS + 32 * s as usize;
            p[e..e + 2].copy_from_slice(&0xFFFFu16.to_le_bytes());
        }
        let first = crate::store::PROFILE_SLOTS + 32 * info.first as usize;
        p[first..first + 2].copy_from_slice(&713u16.to_le_bytes());
        p[first + 8..first + 16].copy_from_slice(&0xD1_0301u64.to_le_bytes());
        p[first + 0x10] = 7;
        assert_eq!(add_second_subclass(&mut p, 712, 0xD1_0400), Some(0xD1_0301));
        let second = first + 32;
        assert_eq!(u16::from_le_bytes([p[second], p[second + 1]]), 712);
        assert_eq!(u64::from_le_bytes(p[second + 8..second + 16].try_into().unwrap()), 0xD1_0400);
        assert_eq!(p[second + 0x10], 7, "the rest of the entry is the held slot's");
        assert_eq!(add_second_subclass(&mut p, 712, 0xD1_0401), None, "already held");
    }

    /// Needs the owned eboot (`D1_EBOOT`) for the codec's schemas.
    #[test]
    fn the_tutorial_rifle_takes_the_starter_level() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let fixture = concat!(env!("CARGO_MANIFEST_DIR"), "/../../../fixtures/56578/characters/grants/khvostov-3598.bin");
        let wire = std::fs::read(fixture).unwrap();
        let read = |w: &[u8]| d1_rsat::decode(ITEM_ELEMENT_TAG, w).unwrap().object;
        let mut want = read(&wire);
        assert_eq!(want[0x18..0x1C], 40i32.to_le_bytes(), "the grant file's level");
        want[0x18..0x1C].copy_from_slice(&1i32.to_le_bytes());
        want[0x20..0x22].fill(0);
        let got = read(&at_item_level(&wire, 1).unwrap());
        assert_eq!(got, want, "only the level and the curve offset change");
        assert_eq!(element_attack(&got), Some(5), "the item table's Attack");
    }

    #[test]
    fn a_created_guardians_gear_takes_the_starter_level() {
        let mut profile = vec![0u8; 29_560];
        for slot in 0..340 {
            let e = crate::store::PROFILE_SLOTS + 32 * slot;
            profile[e..e + 2].copy_from_slice(&0xFFFFu16.to_le_bytes());
        }
        // Slot, content, instance: a weapon, a helmet, the Ghost, an artifact; then the subclass,
        // the emblem, a ship and a shader, which keep their elements.
        let slot_of = |b: u8| usize::from(crate::store::bucket(b).unwrap().first);
        let held = [(0x02u8, 0x11u64), (0x07, 0x12), (0x0E, 0x13), (0x24, 0x14), (0x06, 0x21), (0x19, 0x22), (0x0C, 0x23), (0x1B, 0x24)];
        for (b, soid) in held {
            let e = crate::store::PROFILE_SLOTS + 32 * slot_of(b);
            profile[e..e + 2].copy_from_slice(&5u16.to_le_bytes());
            profile[e + 8..e + 16].copy_from_slice(&soid.to_le_bytes());
        }
        let element = |soid: u64| {
            let mut e = vec![0x77u8; 0xB8];
            e[0..8].copy_from_slice(&soid.to_le_bytes());
            e[0x18..0x1C].copy_from_slice(&40i32.to_le_bytes());
            e
        };
        // The artifact has no element (built from the template); the helmet is one the kit swapped.
        let stored: BTreeMap<u64, Vec<u8>> = held.iter().filter(|h| h.1 != 0x14 && h.1 != 0x12).map(|h| (h.1, element(h.1))).collect();
        let mut new_items = vec![(0x12u64, element(0x12))];
        let same = |b: &[u8]| Ok(b.to_vec());
        set_starter_item_level(None, &profile, 1, &mut new_items, &stored, Some(&element(0)), same, same);
        assert_eq!(new_items, [(0x12, element(0x12))], "no new Guardian: no item changes");
        set_starter_item_level(Some(1), &profile, 1, &mut new_items, &stored, Some(&element(0)), same, same);
        let mut done: Vec<u64> = new_items.iter().map(|i| i.0).collect();
        done.sort();
        assert_eq!(done, [0x11, 0x12, 0x13, 0x14], "gear only");
        for (soid, got) in &new_items {
            let mut want = element(*soid);
            want[0x18..0x1C].copy_from_slice(&1i32.to_le_bytes());
            want[0x20..0x22].copy_from_slice(&0i16.to_le_bytes());
            if *soid == 0x14 {
                want[0x24..0x26].copy_from_slice(&5u16.to_le_bytes());
            }
            assert_eq!(got, &want, "instance {soid:#x}: +0x1C and the rest untouched");
        }
    }

    #[test]
    fn a_class_kit_swaps_the_equipped_contents_and_keeps_the_instances() {
        let slot_of = |b: u8| crate::store::bucket(b).unwrap().first as usize;
        let mut profile = vec![0u8; crate::store::PROFILE_SLOTS + 32 * crate::store::PROFILE_SLOT_COUNT];
        for s in 0..crate::store::PROFILE_SLOT_COUNT {
            let e = crate::store::PROFILE_SLOTS + 32 * s;
            profile[e..e + 2].copy_from_slice(&0xFFFFu16.to_le_bytes());
        }
        let put = |p: &mut Vec<u8>, slot: usize, content: u16, instance: u64| {
            let e = crate::store::PROFILE_SLOTS + 32 * slot;
            p[e..e + 2].copy_from_slice(&content.to_le_bytes());
            p[e + 8..e + 16].copy_from_slice(&instance.to_le_bytes());
        };
        put(&mut profile, slot_of(0x06), 710, 0xD100_0000_0000_0301); // Striker
        put(&mut profile, slot_of(0x07), 6514, 0xD100_0000_0000_0303); // Oryx Mask
        let changed = super::apply_kit_to_profile(&mut profile, &[(0x07, 15), (0x06, 709), (0x08, 9)]);
        assert_eq!(changed, vec![(0xD100_0000_0000_0303, 15, 0x07), (0xD100_0000_0000_0301, 709, 0x06)], "gauntlets empty: skipped");
        let e = crate::store::PROFILE_SLOTS + 32 * slot_of(0x07);
        assert_eq!(u16::from_le_bytes([profile[e], profile[e + 1]]), 15, "Prototype 0.9c Helmet");
        assert_eq!(u64::from_le_bytes(profile[e + 8..e + 16].try_into().unwrap()), 0xD100_0000_0000_0303, "same instance");

        let mut item = vec![0u8; 0x40];
        assert!(super::set_item_content(&mut item, 709));
        assert_eq!(u16::from_le_bytes([item[0x24], item[0x25]]), 709);
        assert!(!super::set_item_content(&mut vec![0u8; 0x10], 709));
    }

    #[test]
    fn a_channel_the_first_dye_list_leaves_out_comes_from_the_second() {
        let mut d = Vec::new();
        for list in [&[(0u8, 10u16)][..], &[(0, 99), (1, 11), (2, 12)]] {
            d.extend_from_slice(&(list.len() as u32).to_le_bytes());
            d.extend_from_slice(&[0; 4]);
            d.extend_from_slice(&0x8080_101Cu32.to_le_bytes());
            d.extend_from_slice(&[0; 4]);
            for &(ch, dye) in list {
                d.extend_from_slice(&[ch, 0]);
                d.extend_from_slice(&dye.to_le_bytes());
            }
        }
        assert_eq!(super::definition_dyes(&d), [(0, 10), (1, 11), (2, 12)]);
    }

    #[test]
    fn a_definition_dye_list_is_read_and_written_into_six_slots() {
        // count 3, tag, 4 pad, then {channel, pad, u16 dye} x 3.
        let mut def = vec![0u8; 8];
        def.extend_from_slice(&3u32.to_le_bytes());
        def.extend_from_slice(&[0; 4]);
        def.extend_from_slice(&0x8080_101Cu32.to_le_bytes());
        def.extend_from_slice(&[0; 4]);
        for (ch, dye) in [(0u8, 549u16), (1, 550), (2, 551)] {
            def.extend_from_slice(&[ch, 0]);
            def.extend_from_slice(&dye.to_le_bytes());
        }
        let dyes = super::definition_dyes(&def);
        assert_eq!(dyes, [(0, 549), (1, 550), (2, 551)]);
        assert!(super::definition_dyes(&[0u8; 40]).is_empty());
        let mut entry = [0u8; 64];
        super::write_entry_dyes(&mut entry, &dyes);
        assert_eq!(&entry[0x28..0x2C], &[0, 0, 0x25, 0x02]);
        assert_eq!(&entry[0x34..0x38], &[0xFF, 0, 0xFF, 0xFF], "unused slots are never asked for");
        assert_eq!(&entry[..0x28], &[0u8; 0x28], "nothing before the dyes is touched");
    }

    #[test]
    fn an_equipped_shader_colours_the_worn_armour() {
        // 203 is armour {0: 549, 1: 550, 2: 551}; 3598 stands in for a shader {5: 6036, 6: 6037};
        // 1 lists no dyes (fixture table).
        let dyes_of = |list: &[u8], i: usize| -> Vec<(u8, u16)> {
            (0..6)
                .map(|k| (list[64 * i + 0x28 + 4 * k], u16::from_le_bytes([list[64 * i + 0x2A + 4 * k], list[64 * i + 0x2B + 4 * k]])))
                .filter(|d| d.0 != 0xFF)
                .collect()
        };
        let set = |list: &mut [u8], i: usize, content: u16| list[64 * i + 8..64 * i + 10].copy_from_slice(&content.to_le_bytes());
        let mut peer = vec![0xFFu8; 64 * 20];
        let mut card = peer.clone();
        for l in [&mut peer, &mut card] {
            set(l, 1, 203);
        }
        let run = |peer: &mut [u8], card: &mut [u8]| super::dye_armour_with_shader("none", peer, card, &Default::default());
        run(&mut peer, &mut card);
        assert_eq!(dyes_of(&peer, 1), [(0, 549), (1, 550), (2, 551)], "no shader: the armour's own");
        // Equip a shader: its channels join the armour's own.
        for l in [&mut peer, &mut card] {
            set(l, 13, 3598);
        }
        run(&mut peer, &mut card);
        let shaded = [(0, 549), (1, 550), (2, 551), (5, 6036), (6, 6037)];
        assert_eq!(dyes_of(&peer, 1), shaded);
        assert_eq!(dyes_of(&card, 1), shaded, "the character object too");
        assert!(dyes_of(&peer, 2).is_empty(), "an empty entry is left alone");
        // Change the armour: the new piece takes the shader's dyes.
        for l in [&mut peer, &mut card] {
            set(l, 2, 862);
        }
        run(&mut peer, &mut card);
        assert_eq!(dyes_of(&peer, 2), [(15, 2493), (5, 6036), (6, 6037)]);
        // A shader that lists a channel replaces it; the others stay.
        assert_eq!(super::shader_over(&[(0, 1), (1, 2)], &[(1, 9)]), [(0, 1), (1, 9)]);
        // Glowhoo (2702) has one default dye and three custom ones: all three parts take its colour, but
        // not the class item's locked one (6918, channel 1).
        for l in [&mut peer, &mut card] {
            set(l, 13, 2702);
            set(l, 5, 6918);
        }
        run(&mut peer, &mut card);
        assert_eq!(dyes_of(&peer, 1), [(0, 5386), (1, 5387), (2, 5388)]);
        assert_eq!(dyes_of(&peer, 5), [(1, 3125), (0, 5386), (2, 5388)]);
        // The same shader with a part of its own (custom_items.rs): that part everywhere but on the locked dye.
        for l in [&mut peer, &mut card] {
            l[64 * 13..64 * 13 + 8].copy_from_slice(&0x77u64.to_le_bytes());
        }
        let made = crate::custom_items::parse(r#"{"on": true, "items": {"0x77": {"dyes": [[0, 40], [1, 41]]}, "0x78": {"dyes": [[2, 42]]}}}"#).unwrap();
        super::dye_armour_with_shader("none", &mut peer, &mut card, &made);
        assert_eq!(dyes_of(&peer, 1), [(0, 40), (1, 41), (2, 5388)]);
        assert_eq!(dyes_of(&card, 5), [(1, 3125), (0, 40), (2, 5388)]);
        // Remove the shader: the armour's own again.
        for l in [&mut peer, &mut card] {
            set(l, 13, 0xFFFF);
        }
        run(&mut peer, &mut card);
        assert_eq!(dyes_of(&peer, 1), [(0, 549), (1, 550), (2, 551)]);
        assert_eq!(dyes_of(&card, 2), [(15, 2493)]);
        // A shader without dyes changes nothing either.
        for l in [&mut peer, &mut card] {
            set(l, 13, 1);
        }
        run(&mut peer, &mut card);
        assert_eq!(dyes_of(&peer, 1), [(0, 549), (1, 550), (2, 551)]);
    }

    #[test]
    fn a_weapon_object_override_names_only_its_own_item() {
        assert_eq!(super::weapon_object_override("10=4, 20 = 7", 20), Some(7));
        assert_eq!(super::weapon_object_override("10=4,20=7", 30), None);
        assert_eq!(super::weapon_object_override("", 10), None);
        assert_eq!(super::weapon_object_override("10=x", 10), None);
    }

    #[test]
    fn a_pickup_applies_the_grants_change_and_keeps_the_stores_own() {
        let base = [0xFFu8, 0xFF, 1, 0, 5, 0];
        let after = [0x0E, 0x0E, 0, 0, 5, 2];
        // The store changed byte 4 (field [6]) and byte 5 itself since the seed.
        let current = [0xFF, 0xFF, 1, 0, 9, 7];
        let (obj, applied, kept) = apply_pickup(&current, &base, &after);
        assert_eq!(obj, vec![0x0E, 0x0E, 0, 0, 9, 7]);
        assert_eq!((applied, kept), (3, 1), "byte 5 is the store's own and the grant's change there is not applied");
    }

    /// A pickup's equipment lands on the current player's own store, not the responder's own
    /// player's, so another player's character update carries its own key (porcupine, #1372).
    #[test]
    fn a_pickups_equipment_reads_the_current_players_store() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("grant-own-store");
        let s = open(&d.0, &lab_sources());
        TEST_STORE.with(|t| t.set(Some(Box::leak(Box::new(Mutex::new(s))))));
        let got = grant_equipment(&[1, 2, 3]).map(|_| ());
        TEST_STORE.with(|t| t.set(None));
        // Fails later without the private game inputs, and succeeds with them.
        assert!(!got.is_err_and(|e| e.to_string().contains("the store is off")), "it used the responder's own store");
    }

    /// A created Guardian's items reach the client, each with its own push (#670).
    #[test]
    fn the_vault_keeps_the_order_things_came_in() {
        let mut a = Account::default();
        let mut slots = BTreeMap::from([(200u16, (3598u16, 1u32)), (201, (3598, 1))]);
        let mut instances = BTreeMap::from([(200u16, 9u64), (201, 8)]);
        assert_eq!(a.stamp(&slots, &instances), BTreeMap::from([(200, 2), (201, 1)]), "from before: the newer instance is newer");
        slots.remove(&200);
        instances.remove(&200);
        a.stamp(&slots, &instances);
        slots.insert(200, (3598, 1));
        instances.insert(200, 3);
        assert!(a.stamp(&slots, &instances)[&200] > 1, "put in last, first in the list");
        let mut saved: Account = serde_json::from_str(&serde_json::to_string(&a).unwrap()).unwrap();
        assert_eq!(saved.stamp(&slots, &instances), a.stamp(&slots, &instances), "after signing in again");
    }

    #[test]
    fn every_created_item_is_pushed_once() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("created-items");
        let mut s = open(&d.0, &lab_sources());
        s.chr_mut().profile = Some(vec![7; 64]);
        TEST_STORE.with(|t| t.set(Some(Box::leak(Box::new(Mutex::new(s))))));
        let push = d.0.join("profile-push.bin");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let reader = std::thread::spawn(move || {
            let mut got = Vec::new();
            for _ in 0..400 {
                if std::fs::rename(&push, push.with_extension("sent")).is_ok() {
                    std::thread::sleep(std::time::Duration::from_millis(120)); // a slow reader
                    got.push((std::fs::read_to_string(push.with_extension("soid")).unwrap(), std::fs::read(push.with_extension("item")).unwrap()));
                    std::fs::remove_file(push.with_extension("item")).unwrap();
                    if got.len() == 2 {
                        break;
                    }
                }
                std::thread::sleep(std::time::Duration::from_millis(5));
            }
            got
        });
        let sent = push_items(&[(0xD100_0000_0000_0602, vec![1]), (0xD100_0000_0000_0603, vec![2])]);
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
        TEST_STORE.with(|t| t.set(None));
        sent.unwrap();
        assert_eq!(reader.join().unwrap(), vec![("0xd100000000000602".into(), vec![1]), ("0xd100000000000603".into(), vec![2])]);
    }

    /// The created look's order: what the profile push carried is not pushed again.
    #[test]
    fn an_item_the_client_has_gets_no_push_of_its_own() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("sent-once");
        let push = d.0.join("profile-push.bin");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let mut s = Store::in_memory(Identity { account: ACCT, character: CHR, profile: PROF }, &lab_sources());
        s.put_item(0xD100_0000_0000_0A02, b"carried");
        s.mark_sent([(0xD100_0000_0000_0A02, b"carried".as_slice())]);
        s.chr_mut().profile = Some(b"profile".to_vec());
        TEST_STORE.with(|t| t.set(Some(Box::leak(Box::new(Mutex::new(s))))));
        let sent = push_items(&[(0xD100_0000_0000_0A02, b"carried".to_vec())]);
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
        TEST_STORE.with(|t| t.set(None));
        sent.unwrap();
        assert!(!push.exists());
    }

    /// Two writers for one player: each item goes out with its own bytes.
    #[test]
    fn two_writers_never_mix_their_items() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("two-writers");
        let push = d.0.join("profile-push.bin");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let writers: Vec<_> = (1..=4u8)
            .map(|n| std::thread::spawn(move || (0..5).for_each(|_| write_push_with_item(&[9; 8], Some((n.into(), &[n; 64]))).unwrap())))
            .collect();
        let mut got = 0;
        let end = std::time::Instant::now() + std::time::Duration::from_secs(30);
        while got < 20 && std::time::Instant::now() < end {
            if std::fs::rename(&push, push.with_extension("sent")).is_ok() {
                let (soid, item) = (std::fs::read_to_string(push.with_extension("soid")).unwrap(), std::fs::read(push.with_extension("item")).unwrap());
                std::fs::remove_file(push.with_extension("item")).unwrap();
                assert_eq!(soid, format!("{:#x}", item[0]));
                got += 1;
            }
            std::thread::sleep(std::time::Duration::from_millis(1));
        }
        writers.into_iter().for_each(|w| w.join().unwrap());
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
        assert_eq!(got, 20);
    }

    /// An element that decodes to another instance id does not fit a key; one that does not decode is left to
    /// the callers' own checks.
    #[test]
    fn an_element_of_another_instance_does_not_fit_the_key() {
        let id = |e: &[u8]| e.get(0..8).map(|b| u64::from_le_bytes(b.try_into().unwrap()));
        let k = 0xD100_0000_0001_0021u64;
        assert!(element_fits(k, &k.to_le_bytes(), id));
        assert!(!element_fits(k, &0xD100_0000_0001_0022u64.to_le_bytes(), id));
        assert!(element_fits(k, &[1, 2], id), "an element that does not decode is not judged here");
    }

    /// One player's push the client never takes does not hold up another player's.
    #[test]
    fn each_push_file_has_its_own_writer_lock() {
        let (a, b) = (push_writer(Path::new("a/profile-push.bin")), push_writer(Path::new("b/profile-push.bin")));
        let _held = a.reserve();
        assert!(std::ptr::eq(a, push_writer(Path::new("a/profile-push.bin"))), "the same file waits in the same line");
        b.reserve().wait(); // another player's does not wait
    }

    #[test]
    fn push_writers_go_in_the_order_they_came_past_one_that_gave_up() {
        let line = push_writer(Path::new("order/profile-push.bin"));
        let (first, gave_up, third, fourth) = (line.reserve(), line.reserve(), line.reserve(), line.reserve());
        drop(gave_up);
        let went = Mutex::new(Vec::new());
        std::thread::scope(|t| {
            for (n, turn) in [(4, fourth), (3, third)] {
                let went = &went;
                t.spawn(move || {
                    turn.wait();
                    went.lock().unwrap().push(n);
                });
            }
            std::thread::sleep(std::time::Duration::from_millis(50));
            assert!(went.lock().unwrap().is_empty(), "the first still has it");
            drop(first);
        });
        assert_eq!(*went.lock().unwrap(), [3, 4]);
    }

    /// A store's own item push carries the element held when its turn comes and writes nothing back, and its delivery
    /// does not undo a change made after it was written.
    #[test]
    fn an_item_push_and_its_delivery_keep_the_newest_element() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("item-push");
        let push = d.0.join("profile-push.bin");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let soid = 0xD100_0000_0000_0A01;
        let mut s = Store::in_memory(Identity { account: ACCT, character: CHR, profile: PROF }, &lab_sources());
        s.put_item(soid, b"before");
        s.chr_mut().profile = Some(b"profile before".to_vec());
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        TEST_STORE.with(|t| t.set(Some(m)));
        let held = || m.lock().unwrap().chr().items.iter().find(|i| i.soid == soid).map(|i| i.element.clone()).unwrap();
        let ahead = push_writer(&push).reserve();
        std::thread::scope(|t| {
            t.spawn(|| {
                TEST_STORE.with(|t| t.set(Some(m)));
                push_store_state(m, false, false, &[soid], "test").unwrap();
            });
            std::thread::sleep(std::time::Duration::from_millis(100));
            m.lock().unwrap().put_item(soid, b"after");
            m.lock().unwrap().chr_mut().profile = Some(b"profile after".to_vec());
            drop(ahead);
        });
        let sent = std::fs::read(push.with_extension("item")).unwrap();
        let payload = std::fs::read(&push).unwrap();
        let kept = held();
        m.lock().unwrap().put_item(soid, b"newer");
        note_profile_delivered(&payload, Some((soid, &sent)));
        let after_delivery = held();
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
        TEST_STORE.with(|t| t.set(None));
        assert_eq!((sent.as_slice(), kept.as_slice()), (b"after".as_slice(), b"after".as_slice()));
        assert_eq!(payload, b"profile after");
        assert_eq!(after_delivery, b"newer");
    }

    /// Items the client got with the push before do not go out again; the profile alone does when nothing else is left.
    #[test]
    fn a_kills_items_go_out_in_one_push() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("one-push");
        let push = d.0.join("profile-push.bin");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let items: Vec<u64> = (0xB01..0xB0C).map(|n| 0xD100_0000_0000_0000 + n).collect();
        let mut s = Store::in_memory(Identity { account: ACCT, character: CHR, profile: PROF }, &lab_sources());
        for soid in &items {
            s.put_item(*soid, b"more xp");
        }
        s.chr_mut().profile = Some(b"profile".to_vec());
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        let done = std::sync::atomic::AtomicBool::new(false);
        let pushes = std::thread::scope(|t| {
            // the connection: it sends the push with everything unsent
            let client = t.spawn(|| {
                let mut pushes = 0;
                while !done.load(std::sync::atomic::Ordering::SeqCst) || push.exists() {
                    if push.exists() {
                        let unsent = m.lock().unwrap().unsent_items();
                        m.lock().unwrap().mark_sent(unsent.iter().map(|(s, e)| (*s, e.as_slice())));
                        let _ = std::fs::remove_file(&push);
                        let _ = std::fs::remove_file(push.with_extension("item"));
                        pushes += 1;
                    }
                    std::thread::sleep(std::time::Duration::from_millis(5));
                }
                pushes
            });
            push_store_state(m, false, true, &items, "test").unwrap();
            done.store(true, std::sync::atomic::Ordering::SeqCst);
            client.join().unwrap()
        });
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
        assert_eq!(pushes, 1);
        assert!(m.lock().unwrap().unsent_items().is_empty());
    }

    /// #1371: an empty element never replaces a stored one, and a push's item and soid are renamed into place.
    #[test]
    fn an_empty_item_never_replaces_a_stored_one_and_the_writer_is_atomic() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("empty-item");
        let mut s = open(&d.0, &lab_sources());
        s.put_item(0x10020, &[1, 2, 3]);
        s.put_item(0x10020, &[]);
        s.put_item(0x10021, &[]);
        let get = |s: &Store, soid| s.chr().items.iter().find(|i| i.soid == soid).map(|i| i.element.clone());
        assert_eq!(get(&s, 0x10020), Some(vec![1, 2, 3]), "the good element stays");
        assert_eq!(get(&s, 0x10021), None, "an empty new one is not added");
        let push = d.0.join("profile-push.bin");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let written = write_push_with_item(&[9; 8], Some((0x10020, &[1, 2, 3])));
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
        written.unwrap();
        let mut names: Vec<String> = std::fs::read_dir(&d.0).unwrap().map(|e| e.unwrap().file_name().to_string_lossy().into_owned()).collect();
        names.retain(|n| n.starts_with("profile-push"));
        names.sort();
        assert_eq!(names, ["profile-push.bin", "profile-push.item", "profile-push.soid"], "no temp file is left");
        assert_eq!(std::fs::read(push.with_extension("item")).unwrap(), [1, 2, 3]);
        assert_eq!(std::fs::read_to_string(push.with_extension("soid")).unwrap(), "0x10020");
    }

    #[test]
    fn a_pickup_never_mixes_two_item_soids() {
        let (own, granted) = (0xD100_0000_0001_0014u64.to_le_bytes(), 0xD100_0000_0000_0401u64.to_le_bytes());
        let (obj, ..) = apply_pickup(&own, &[0; 8], &granted);
        assert_eq!(obj, own, "the store's item stays whole");
        let (obj, ..) = apply_pickup(&[0; 8], &[0; 8], &granted);
        assert_eq!(obj, granted, "a free place takes the grant's item");
    }

    use super::*;

    const ACCT: u64 = 0xD100_0000_0000_0001;
    const CHR: u64 = 0xD100_0000_0000_0101;
    const PROF: u64 = 0xD100_0000_0000_0201;
    const LAB_FLAGS: &str = "98,308,419,440,834,2668,3391,5021,5998,6029,433,2539,2549,3558,3587,3520,3527,3531,3533,3534,3535,3536,3544,3568,3594,3595,305,2669,2670,3389";
    const LAB_SLOTS: &str = "308:869:25000,309:873:500,310:4548:200";

    fn fixtures() -> PathBuf {
        Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578")
    }

    /// The knobs a lab run sets, at the repository's own fixtures.
    fn lab_sources() -> Sources {
        let f = fixtures();
        let p = |r: &str| Some(f.join(r).to_string_lossy().into_owned());
        Sources {
            profile_file: p("characters/profile-tutorial-t.bin"),
            account_file: p("vendor/account-currencies.bin"),
            character_file: None,
            inventory: p("characters/inventory-tutorial"),
            item_soid_base: 0xD100_0000_0000_0301,
            roster_dir: p("characters/rosters-f0-tutorial"),
            unlock_flags: Some(LAB_FLAGS.into()),
            vendor_account_slots: Some(LAB_SLOTS.into()),
        }
    }

    struct Dir(PathBuf);
    impl Drop for Dir {
        fn drop(&mut self) {
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }
    fn tempdir(tag: &str) -> Dir {
        static N: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(0);
        let n = N.fetch_add(1, std::sync::atomic::Ordering::SeqCst);
        let d = std::env::temp_dir().join(format!("d1-player-store-test-{}-{tag}-{n}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        Dir(d)
    }

    fn open(dir: &Path, src: &Sources) -> Store {
        let mut s = Store::open(dir, ACCT, CHR, PROF, src).unwrap();
        s.allowed = GUARDIANS;
        s
    }

    /// Native perk specs carry each active node's state byte: a multi-step node's step is in it.
    #[test]
    fn perk_specs_carry_the_state_bytes() {
        let mut s = Store::in_memory(Identity { account: ACCT, character: CHR, profile: PROF }, &lab_sources());
        let soid = 0xD100_0000_0000_0A77u64;
        let mut object = vec![0u8; layout::OBJECT_BYTES];
        let at = crate::progression::layout::EQUIPPED + 8;
        object[at..at + 8].copy_from_slice(&soid.to_le_bytes());
        s.chr_mut().profile_object = Some(object);
        let mut element = vec![0u8; 184];
        (element[0x18], element[0x58], element[0x5A + 2], element[0x7E]) = (40, 7, 3, 0xAB);
        s.put_item(soid, &element);
        let specs = collect_native_perk_specs(&s).unwrap();
        let Some((_, crate::perks::SlotInput::Ready(helm))) = specs.armor.iter().find(|(i, _)| *i == 1) else {
            panic!("no helmet spec")
        };
        assert_eq!(helm.eq_idx, 1);
        assert_eq!(helm.grid.grid, 7);
        assert_eq!(helm.grid.active, vec![(2, 3)]);
        assert_eq!(helm.grid.roll, [0xAB, 0, 0, 0, 0, 0, 0, 0]);
        assert_eq!(helm.level, 40);
        assert_eq!(helm.curve_off, 0);
    }

    /// The family-4 baseline the responder builds from these parts.
    fn family4(account: &[u8], profile: &[u8], items: &[(u64, Vec<u8>)]) -> Vec<u8> {
        let extras: Vec<(u32, u64, Vec<u8>)> = items.iter().map(|(k, e)| (d1_bap::INVENTORY_INSTANCE_TYPE, *k, e.clone())).collect();
        d1_bap::queuez_family4_baseline_body_raw_account_and_profile(ACCT, PROF, account, profile, None, &extras)
    }

    fn stored_items(s: &Store) -> Vec<(u64, Vec<u8>)> {
        s.chr().items.iter().map(|i| (i.soid, i.element.clone())).collect()
    }

    #[test]
    fn the_first_serve_is_the_fixtures_byte_for_byte() {
        let src = lab_sources();
        let d = tempdir("seed");
        let s = open(&d.0, &src);
        let f = fixtures();
        let profile = std::fs::read(f.join("characters/profile-tutorial-t.bin")).unwrap();
        let account = std::fs::read(f.join("vendor/account-currencies.bin")).unwrap();
        assert_eq!(s.chr().profile.as_deref(), Some(&profile[..]));
        assert_eq!(s.record.account.payload.as_deref(), Some(&account[..]));
        // The inventory, in the order and with the keys the responder gives the files.
        let mut files: Vec<_> = std::fs::read_dir(f.join("characters/inventory-tutorial")).unwrap()
            .map(|e| e.unwrap().path()).filter(|p| p.extension().unwrap() == "bin").collect();
        files.sort();
        let expect: Vec<(u64, Vec<u8>)> = files.iter().enumerate()
            .map(|(i, p)| (0xD100_0000_0000_0301 + i as u64, std::fs::read(p).unwrap())).collect();
        assert_eq!(expect.len(), 10);
        assert_eq!(stored_items(&s), expect);
        assert_eq!(family4(s.record.account.payload.as_ref().unwrap(), s.chr().profile.as_ref().unwrap(), &stored_items(&s)),
                   family4(&account, &profile, &expect), "the family-4 baseline is identical");
        let cards: Vec<_> = s.chr().roster.iter().map(|c| (c.name.clone(), c.payload.clone())).collect();
        assert_eq!(Some(cards), read_roster_dir(src.roster_dir.as_ref().unwrap()));
        assert_eq!(s.chr().roster.len(), 4);
        assert_eq!(s.record.account.unlock_flags.as_ref().unwrap().iter().map(u16::to_string).collect::<Vec<_>>().join(","), LAB_FLAGS);
        assert_eq!(s.record.account.slots, parse_account_slots(LAB_SLOTS));
        assert_eq!(s.chr().profile_source, "seed:D1_PROFILE_FILE");
        assert!(s.chr().profile_object.is_none(), "nothing decoded at seeding, so the vendor starts from its knob as before");
    }

    #[test]
    fn a_restart_serves_the_store_not_the_knobs() {
        let d = tempdir("restart");
        let mut s = open(&d.0, &lab_sources());
        s.set_profile(b"profile after the mission", "push");
        s.put_item(0xD100_0000_0000_03F1, b"arcadia");
        s.record.account.payload = Some(b"account with less glimmer".to_vec());
        s.save("test").unwrap();
        let before = s.record.clone();
        drop(s);
        // Restart with different knobs: the record wins.
        let s = open(&d.0, &Sources::default());
        assert_eq!(s.record, before);
        assert_eq!(s.chr().profile.as_deref(), Some(&b"profile after the mission"[..]));
        assert_eq!(s.chr().items.last().unwrap().element, b"arcadia");
        assert_eq!(s.chr().items.len(), 11);
        assert!(d.0.join(format!("account-{ACCT:016x}.json.prev")).exists());
    }

    #[test]
    fn a_new_character_on_an_existing_account_is_seeded() {
        let d = tempdir("chr");
        drop(open(&d.0, &lab_sources()));
        let s = Store::open(&d.0, ACCT, 0xD100_0000_0000_0102, PROF, &lab_sources()).unwrap();
        assert_eq!(s.record.characters.len(), 2);
        assert_eq!(s.chr().items.len(), 10);
    }

    #[test]
    fn schema_versions_are_checked() {
        let d = tempdir("schema");
        let mut s = open(&d.0, &Sources::default());
        s.save("x").unwrap();
        let path = s.path().unwrap().to_path_buf();
        drop(s);
        let mut v: Value = serde_json::from_slice(&std::fs::read(&path).unwrap()).unwrap();
        assert_eq!(v["schema"], SCHEMA_VERSION);
        assert!(migrate(v.clone()).is_ok());
        v["schema"] = (SCHEMA_VERSION + 1).into();
        let future = serde_json::to_vec(&v).unwrap();
        std::fs::write(&path, &future).unwrap();
        let e = Store::open(&d.0, ACCT, CHR, PROF, &lab_sources()).err().unwrap().to_string();
        assert!(e.contains("newer"), "{e}");
        assert_eq!(std::fs::read(&path).unwrap(), future, "a refused record is left untouched");
        v["schema"] = 0.into();
        assert!(migrate(v.clone()).is_err());
        v.as_object_mut().unwrap().remove("schema");
        assert!(migrate(v).is_err());
        // Another account's record is refused too.
        let other = tempdir("schema-acct");
        drop(open(&other.0, &Sources::default()));
        std::fs::rename(Store::file_for(&other.0, ACCT), Store::file_for(&other.0, 0xD1)).unwrap();
        assert!(Store::open(&other.0, 0xD1, CHR, PROF, &Sources::default()).is_err());
    }

    #[test]
    fn unknown_fields_and_attributes_survive() {
        let d = tempdir("attrs");
        let mut s = open(&d.0, &lab_sources());
        s.chr_mut().attributes.insert("grimoire.score".into(), 4200.into());
        s.chr_mut().items[0].attributes.insert("kills".into(), 12.into());
        s.record.account.attributes.insert("crucible.elo".into(), Value::from(1200));
        s.save("attributes").unwrap();
        drop(s);
        let s = open(&d.0, &Sources::default());
        assert_eq!(s.chr().attributes["grimoire.score"], 4200);
        assert_eq!(s.chr().items[0].attributes["kills"], 12);
        assert_eq!(s.record.account.attributes["crucible.elo"], 1200);
    }

    #[test]
    fn account_user_data_is_kept_replaced_and_reloaded() {
        let d = tempdir("user-data");
        let mut s = open(&d.0, &lab_sources());
        assert_eq!(s.record.account.account_user_data, None, "nothing until a 701 brings it");
        s.record.account.account_user_data = Some(vec![7; 1088]);
        s.record.account.account_user_data_at = 5;
        s.save("user data").unwrap();
        s.record.account.account_user_data = Some(vec![9; 1088]);
        s.save("user data again").unwrap();
        drop(s);
        let s = open(&d.0, &Sources::default());
        assert_eq!(s.record.account.account_user_data, Some(vec![9; 1088]), "the later one replaced the first");
        let text = std::fs::read_to_string(Store::file_for(&d.0, ACCT)).unwrap();
        assert!(text.contains("account_user_data"), "stored under its own key");
    }

    fn profile_object() -> Vec<u8> {
        let mut o = vec![0u8; layout::OBJECT_BYTES];
        for slot in 0..layout::ITEM_SLOT_COUNT {
            let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * slot;
            o[e..e + 2].copy_from_slice(&[0xFF, 0xFF]);
        }
        o
    }

    const EMBLEM_SOID: u64 = 0xD100_0000_0000_0601;

    fn emblem_profile(equipped: bool) -> Vec<u8> {
        let mut o = profile_object();
        let e = crate::store::PROFILE_SLOTS + 32 * 210;
        o[e..e + 2].copy_from_slice(&829u16.to_le_bytes());
        o[e + 8..e + 16].copy_from_slice(&EMBLEM_SOID.to_le_bytes());
        if equipped {
            o[layout::EQUIPPED + 96..layout::EQUIPPED + 104].copy_from_slice(&EMBLEM_SOID.to_le_bytes());
        }
        o
    }

    /// The emblem is equipped[12] (+0x2BE0): found in bucket 0x19, equipped when held and bare, and a
    /// new one goes into the first empty emblem slot.
    #[test]
    fn the_equipped_emblem_is_read_equipped_and_added() {
        assert_eq!(equipped_emblem(&profile_object()), None);
        assert_eq!(equipped_emblem(&emblem_profile(false)), None);
        assert_eq!(equipped_emblem(&emblem_profile(true)), Some((EMBLEM_SOID, 829)));
        let mut held = emblem_profile(false);
        assert_eq!(equip_held_emblem(&mut held), Some((EMBLEM_SOID, 829)));
        assert_eq!(&held[0x2BE0..0x2BE8], &EMBLEM_SOID.to_le_bytes());
        assert_eq!(equip_held_emblem(&mut held), None, "already equipped: left alone");
        assert_eq!(equip_held_emblem(&mut profile_object()), None, "nothing held");
        let mut p = profile_object();
        assert_eq!(add_equipped_emblem(&mut p, 829, EMBLEM_SOID), Some(210));
        assert_eq!(equipped_emblem(&p), Some((EMBLEM_SOID, 829)));
        assert_eq!(add_equipped_emblem(&mut p, 830, EMBLEM_SOID + 1), Some(211));
    }

    /// A held, bare emblem is equipped at sign-on, and the object is stale for the re-encode.
    #[test]
    fn a_subclass_with_the_wrong_grid_is_regridded_at_signon() {
        use crate::investment::snapshot::element as el;
        let element = |content: u16, grid: u16| {
            let mut e = vec![0u8; el::BYTES];
            e[0..8].copy_from_slice(&0x401u64.to_le_bytes());
            e[ITEM_CONTENT..ITEM_CONTENT + 2].copy_from_slice(&content.to_le_bytes());
            e[el::GRID..el::GRID + 2].copy_from_slice(&grid.to_le_bytes());
            e[el::XP..el::XP + 4].copy_from_slice(&1234u32.to_le_bytes());
            e
        };
        let mut s = Store::in_memory(Identity::from_env(), &Sources::default());
        s.chr_mut().roster = vec![Card { name: "f0t1-1.bin".into(), payload: vec![1] }];
        let fake = |e: &[u8], card: &[u8], grid: u16| {
            let mut e = e.to_vec();
            e[el::GRID..el::GRID + 2].copy_from_slice(&grid.to_le_bytes());
            e[el::NODE_STATES..el::NODE_STATES + el::NODE_STATE_COUNT].fill(0);
            Ok((e, if card.is_empty() { Vec::new() } else { vec![2] }))
        };
        let run = |s: &mut Store, e: Vec<u8>| {
            s.chr_mut().items = vec![Item { soid: 0x401, element: e, attributes: BTreeMap::new() }];
            let n = s.regrid_subclasses_at_signon(|p| Ok(p.to_vec()), fake);
            (n, s.chr().items[0].element.clone())
        };
        assert_eq!(subclass_table().len(), 12);
        for (&content, &(grid, _)) in subclass_table() {
            let def = crate::investment::talents::item_def(content).unwrap_or_else(|| panic!("subclass {content} has no item row"));
            let nodes = &crate::rewards::tables::tables().grids[&def.talent_grid].nodes;
            assert_eq!(crate::content::grid_index(def.talent_grid), Some(grid), "subclass {content}: the 801 guard's grid");
            let wrong = if grid == 132 { 133 } else { 132 };
            assert_eq!(run(&mut s, element(content, wrong)), (1, element(content, grid)), "subclass {content}: only the grid");
            assert_eq!(run(&mut s, element(content, grid)), (0, element(content, grid)), "subclass {content}: right grid");
            assert_eq!(run(&mut s, element(content, 0xFFFF)), (0, element(content, 0xFFFF)), "subclass {content}: no grid");
            // Two active nodes of one exclusive set on the right grid.
            let pair = nodes.iter().find_map(|n| Some((n.index, *n.exclusive_with.first()?))).expect("an exclusive set");
            let mut both = element(content, grid);
            both[el::NODE_STATES + pair.0 as usize] = 1;
            both[el::NODE_STATES + pair.1 as usize] = 1;
            assert_eq!(run(&mut s, both), (1, element(content, grid)), "subclass {content}: two of a set");
            // The base nodes alone are not a clash.
            let mut base = element(content, grid);
            for n in nodes.iter().filter(|n| n.auto_unlocks) {
                base[el::NODE_STATES + n.index as usize] = 1;
            }
            assert_eq!(run(&mut s, base.clone()), (0, base), "subclass {content}: base nodes");
        }
        // A rebuild that fails leaves the element, and the sign-on goes on.
        s.chr_mut().items = vec![Item { soid: 0x401, element: element(711, 132), attributes: BTreeMap::new() }];
        assert_eq!(s.regrid_subclasses_at_signon(|p| Ok(p.to_vec()), |_, _, _| anyhow::bail!("no tool")), 0);
        assert_eq!(s.chr().items[0].element, element(711, 132));
        assert_eq!(s.chr().roster[0].payload, vec![1], "not equipped: the cards stay");
        s.chr_mut().summary = Some(Summary { equipped: BTreeMap::from([(0, soid_key(0x401))]), ..Default::default() });
        assert_eq!(run(&mut s, element(711, 132)).0, 1);
        assert_eq!(s.chr().roster[0].payload, vec![2], "equipped: the cards follow");
        // Without a card the element is repaired all the same.
        s.chr_mut().roster.clear();
        assert_eq!(run(&mut s, element(711, 132)), (1, element(711, 133)));
    }

    /// #2039: without the talent tool (Windows without a Python) the repair still gives a Hunter's or Warlock's subclass its
    /// own grid, where it kept the Titan's.
    #[test]
    fn a_subclass_gets_its_own_grid_without_the_talent_tool() {
        use crate::investment::snapshot::element as el;
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if d1_rsat::schemas().is_err() {
            eprintln!("SKIP: the selected executable is absent; set D1_EBOOT to an owned image");
            return;
        }
        let tool = std::env::var_os("D1_TALENT_NODE_TOOL");
        std::env::remove_var("D1_TALENT_NODE_TOOL");
        let decode = |w: &[u8]| d1_rsat::decode(ITEM_ELEMENT_TAG, w).unwrap().object;
        let striker = Store::in_memory(Identity::from_env(), &lab_sources()).chr().items.iter()
            .map(|i| decode(&i.element)).find(|e| el::u16_at(e, ITEM_CONTENT) == 710).expect("the fixtures' Striker element");
        for content in [STARTING_SUBCLASS[1], SECOND_SUBCLASS[1], STARTING_SUBCLASS[2], SECOND_SUBCLASS[2]] {
            let mut e = striker.clone();
            set_item_content(&mut e, content);
            e[el::XP..el::XP + 4].copy_from_slice(&5000u32.to_le_bytes());
            let want = subclass_grid(content).unwrap();
            assert_eq!(subclass_to_regrid(&e), Some((132, want)));
            let wire = d1_rsat::encode(ITEM_ELEMENT_TAG, &e).unwrap().payload;
            let (repaired, card) = regrid_subclass_with(&wire, &[], want, true).unwrap();
            let after = decode(&repaired);
            assert_eq!((el::u16_at(&after, el::GRID), subclass_to_regrid(&after)), (want, None), "{content}");
            assert_eq!((el::u32_at(&after, el::XP), el::u16_at(&after, ITEM_CONTENT), &after[..8]), (5000, content, &e[..8]));
            assert!(card.is_empty(), "the card is left as it is");
        }
        if let Some(t) = tool {
            std::env::set_var("D1_TALENT_NODE_TOOL", t);
        }
    }

    /// The real talent tool and codec on Titan Defender (711) and the third subclasses carrying Striker's grid and defaults.
    #[test]
    fn the_real_talent_tool_regrids_a_subclass() {
        use crate::investment::snapshot::element as el;
        let missing: Vec<&str> = ["D1_TALENT_NODE_TOOL", "D1_PKGDIR", "D1_ORACLE", "D1_EBOOT"].into_iter().filter(|k| std::env::var_os(k).is_none()).collect();
        if !missing.is_empty() {
            eprintln!("SKIP: set {} to regrid a subclass with the talent tool", missing.join(", "));
            return;
        }
        let oracle = crate::vendor::oracle_path();
        // The first node of each exclusive set and every node outside one (`default_active`).
        let defaults = |content: u16| {
            let grid = &crate::rewards::tables::tables().grids[&crate::investment::talents::item_def(content).unwrap().talent_grid];
            let mut on = vec![0u8; el::NODE_STATE_COUNT];
            for n in &grid.nodes {
                if !n.exclusive_with.iter().any(|&x| on[usize::from(x)] > 0) {
                    on[usize::from(n.index)] = 1;
                }
            }
            on
        };
        let base = |content: u16| {
            let grid = &crate::rewards::tables::tables().grids[&crate::investment::talents::item_def(content).unwrap().talent_grid];
            let mut on = vec![0u8; el::NODE_STATE_COUNT];
            grid.nodes.iter().filter(|n| n.auto_unlocks).for_each(|n| on[usize::from(n.index)] = 1);
            on
        };
        let nodes = el::NODE_STATES..el::NODE_STATES + el::NODE_STATE_COUNT;
        for (content, grid) in [(711u16, 133u16), (4322, 888), (4324, 889), (4326, 890)] {
            // A copy of the fixtures' Striker, as creation copies it: another content, the rest its own.
            let decode = |w: &[u8]| crate::vendor::decode_object(&oracle, "0x80801732", w, "regrid-test").unwrap();
            let mut before = Store::in_memory(Identity::from_env(), &lab_sources()).chr().items.iter()
                .map(|i| if i.element.len() == el::BYTES { i.element.clone() } else { decode(&i.element) })
                .find(|e| el::u16_at(e, ITEM_CONTENT) == 710)
                .expect("the fixtures' Striker element");
            assert_eq!(el::u16_at(&before, el::GRID), 132);
            before[ITEM_CONTENT..ITEM_CONTENT + 2].copy_from_slice(&content.to_le_bytes());
            before[el::XP..el::XP + 4].copy_from_slice(&1234u32.to_le_bytes());
            before[nodes.clone()].copy_from_slice(&defaults(710));
            let wire = crate::vendor::encode(&oracle, "0x80801732", &before, "regrid-test").unwrap().0;
            let before = decode(&wire);
            let card = std::fs::read_dir(fixtures().join("characters/rosters-f0-tutorial")).unwrap()
                .map(|f| f.unwrap().path())
                .find(|p| p.file_name().unwrap().to_string_lossy().starts_with("f0t1-"))
                .map(|p| std::fs::read(p).unwrap()).expect("a fixture peer card");
            let show = |what: &str, e: &[u8]| {
                let on: Vec<usize> = (0..el::NODE_STATE_COUNT).filter(|i| e[el::NODE_STATES + i] > 0).collect();
                eprintln!("{what}: grid {}, XP {}, active {on:?}", el::u16_at(e, el::GRID), el::u32_at(e, el::XP));
            };
            show("before", &before);
            for (levels, card, want) in [(false, &card[..], defaults(content)), (true, &card[..], base(content)), (true, &[][..], base(content))] {
                let (element, peer) = regrid_subclass_with(&wire, card, grid, levels).unwrap();
                let after = crate::vendor::decode_object(&oracle, "0x80801732", &element, "regrid-test").unwrap();
                show(&format!("after, levels {levels}, card {} B -> {} B", card.len(), peer.len()), &after);
                let mut expected = before.clone();
                expected[el::GRID..el::GRID + 2].copy_from_slice(&grid.to_le_bytes());
                expected[nodes.clone()].copy_from_slice(&want);
                assert_eq!(after, expected, "only the grid and node states change (levels {levels})");
                assert_eq!(peer.is_empty(), card.is_empty());
            }
        }
    }

    /// #2424: an artifact that is worn but in no inventory slot, as in the template profiles, gets its slot at sign-on.
    #[test]
    fn a_worn_artifact_no_slot_holds_gets_one_at_signon() {
        const SOID: u64 = 0xD100_0000_0000_0B0B;
        let content = (0..u16::MAX).find(|c| crate::content::bucket_of(*c) == Some(crate::vendor::ARTIFACT_BUCKET)).expect("an artifact");
        let info = crate::store::bucket(crate::vendor::ARTIFACT_BUCKET).unwrap();
        let worn = layout::EQUIPPED + 8 * crate::vendor::equipped_index(crate::vendor::ARTIFACT_BUCKET).unwrap();
        let slot = |s: u16| layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * usize::from(s);
        let d = tempdir("worn-signon");
        let mut s = open(&d.0, &lab_sources());
        let mut profile = profile_object();
        profile[layout::EQUIPPED..layout::EQUIPPED + 8 * layout::EQUIPPED_COUNT].fill(0);
        profile[worn..worn + 8].copy_from_slice(&SOID.to_le_bytes());
        for i in info.first..info.first + info.count {
            profile[slot(i)..slot(i) + 2].fill(0xFF);
        }
        let mut element = vec![0u8; crate::investment::snapshot::element::BYTES];
        assert!(set_item_content(&mut element, content));
        s.put_item(SOID, &element);
        let same = |b: &[u8]| Ok(b.to_vec());
        let mut full = profile.clone();
        for i in info.first..info.first + info.count {
            full[slot(i)..slot(i) + 2].copy_from_slice(&content.to_le_bytes());
            full[slot(i) + 8..slot(i) + 16].copy_from_slice(&(0x77 + u64::from(i)).to_le_bytes());
        }
        // No free slot: it stays as it is, and the serve knows it (no grid).
        s.chr_mut().summary = None;
        s.chr_mut().profile_object = Some(full.clone());
        assert!(!s.hold_worn_items_at_signon(same, same));
        assert_eq!(s.worn_unheld(), [(16, SOID)]);
        assert_eq!(s.chr().profile_object.as_ref(), Some(&full));

        s.chr_mut().summary = None;
        s.chr_mut().profile_object = Some(profile.clone());
        assert!(s.hold_worn_items_at_signon(same, same));
        assert!(s.worn_unheld().is_empty() && s.chr().profile_stale);
        let at = slot(info.first);
        profile[at..at + 2].copy_from_slice(&content.to_le_bytes());
        profile[at + 8..at + 16].copy_from_slice(&SOID.to_le_bytes());
        profile[at + 16..at + 20].fill(0);
        crate::vendor::stamp_slot(&mut profile, info.first);
        assert_eq!(s.chr().profile_object.as_ref(), Some(&profile), "only the slot changes, as the newest");
        assert!(!s.hold_worn_items_at_signon(|_| panic!("nothing loose needs no decode"), same));
    }

    /// The template profiles themselves, with the game's own codec: afterwards every worn item is in a slot.
    #[test]
    fn the_template_profiles_hold_what_they_wear_after_signon() {
        if std::env::var_os("D1_EBOOT").is_none() {
            eprintln!("skipped: D1_EBOOT is not set");
            return;
        }
        for (profile, inventory, loose) in [
            ("characters/profile-geared-385-director-c.bin", "characters/inventory", 2),
            ("characters/grants/profile-mission-gear-th.bin", "characters/inventory-mission-gear", 1),
            ("characters/profile-tutorial-t.bin", "characters/inventory-tutorial", 0),
        ] {
            let at = |r: &str| Some(fixtures().join(r).to_string_lossy().into_owned());
            let d = tempdir("worn-template");
            let mut s = open(&d.0, &Sources { profile_file: at(profile), inventory: at(inventory), ..lab_sources() });
            let object = d1_rsat::decode(0x8080_1743, &std::fs::read(fixtures().join(profile)).unwrap()).unwrap().object;
            s.chr_mut().summary = None;
            s.chr_mut().profile_object = Some(object);
            let held = s.hold_worn_items_at_signon(|_| panic!("the object is there"), |e| Ok(d1_rsat::decode(0x8080_1732, e)?.object));
            assert_eq!(held, loose > 0, "{profile}");
            assert_eq!(s.worn_unheld(), [], "{profile}");
        }
    }

    #[test]
    fn a_held_emblem_is_equipped_at_signon() {
        let d = tempdir("emblem-signon");
        let mut s = open(&d.0, &lab_sources());
        s.chr_mut().profile_object = None;
        s.chr_mut().summary = None;
        let held = emblem_profile(false);
        assert!(s.equip_held_emblem_at_signon(|_| Ok(held.clone())));
        let c = s.chr();
        assert!(c.profile_stale);
        assert_eq!(equipped_emblem(c.profile_object.as_ref().unwrap()), Some((EMBLEM_SOID, 829)));
        assert!(c.summary.as_ref().unwrap().equipped.contains_key(&12));
        // Already equipped (the summary says so): no decode.
        assert!(!s.equip_held_emblem_at_signon(|_| panic!("an equipped emblem needs no decode")));
        // Nothing held, or a profile that does not decode: unchanged.
        s.chr_mut().profile_object = None;
        s.chr_mut().summary = None;
        assert!(!s.equip_held_emblem_at_signon(|_| Ok(profile_object())));
        assert!(!s.equip_held_emblem_at_signon(|_| anyhow::bail!("no codec")));
        assert!(s.chr().profile_object.is_none());
        // A summary showing nothing in the emblem bucket: no decode at all.
        let none = profile_object();
        s.chr_mut().summary = Some(summarize(&none, &s.curves));
        assert!(!s.equip_held_emblem_at_signon(|_| panic!("an empty emblem bucket needs no decode")));
    }

    /// D1_UNLOCK_SLOTS (default on): a weapon slot opens only for a bucket that holds an item; `0`
    /// changes nothing.
    #[test]
    fn the_weapon_slots_open_at_signon_only_for_held_buckets() {
        use super::*;
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let sub_at = |sub: usize| crate::store::PROFILE_COMPLETIONS + sub;
        let mut object = vec![0u8; layout::OBJECT_BYTES];
        // Every slot empty, then one item in the special bucket (0x03) only.
        for s in 0..layout::ITEM_SLOT_COUNT {
            let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * s;
            object[e..e + 2].copy_from_slice(&0xFFFFu16.to_le_bytes());
        }
        let special = weapon_bucket_slots(0x03).expect("special bucket").start;
        let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * usize::from(special);
        object[e..e + 2].copy_from_slice(&100u16.to_le_bytes());
        assert!(unlock_slots(&mut object));
        assert_eq!(object[sub_at(616)], 2, "special holds an item: open");
        assert_eq!(object[sub_at(615)], 0, "primary is empty: stays padlocked");
        assert_eq!(object[sub_at(614)], 0, "heavy is empty: stays padlocked");
        for sub in [1182usize, 609, 610, 613] {
            assert_eq!(object[sub_at(sub)], 0, "sub {sub}: its bucket is empty: untouched");
        }
        assert!(!unlock_slots(&mut object), "a second pass changes nothing");
        assert!(!unlock_slots(&mut vec![0u8; 100]), "a short object is left alone");

        // The sign-on method: off (unset, 0, anything but 1) changes nothing; 1 opens the held bucket.
        let d = tempdir("unlock-signon");
        let mut s = open(&d.0, &lab_sources());
        let mut fresh = object.clone();
        fresh[sub_at(616)] = 0;
        for knob in [Some("0"), Some(" 0 ")] {
            match knob {
                Some(v) => std::env::set_var("D1_UNLOCK_SLOTS", v),
                None => std::env::remove_var("D1_UNLOCK_SLOTS"),
            }
            s.chr_mut().profile_object = Some(fresh.clone());
            s.chr_mut().summary = None;
            s.chr_mut().profile_stale = false;
            assert!(!s.unlock_slots_at_signon(|_| panic!("knob off: no decode")), "knob {knob:?}");
            assert_eq!(s.chr().profile_object.as_deref(), Some(&fresh[..]));
            assert!(!s.chr().profile_stale);
        }
        std::env::remove_var("D1_UNLOCK_SLOTS"); // unset: on, the default
        assert!(s.unlock_slots_at_signon(|_| panic!("an object needs no decode")));
        assert_eq!(s.chr().profile_object.as_ref().unwrap()[sub_at(616)], 2);
        assert!(s.chr().profile_stale);
        // A summary showing no weapon in any bucket: nothing to open, no decode.
        let mut empty = fresh.clone();
        empty[e..e + 2].copy_from_slice(&0xFFFFu16.to_le_bytes());
        s.chr_mut().profile_object = None;
        s.chr_mut().profile = Some(vec![1]);
        s.chr_mut().summary = Some(summarize(&empty, &s.curves));
        assert!(!s.unlock_slots_at_signon(|_| panic!("no held weapon: no decode")));
        std::env::remove_var("D1_UNLOCK_SLOTS");
    }

    /// The testers' sequence (0.1.18): a Guardian that holds only a primary, a special and a heavy weapon
    /// put into the profile slots the way the item manager gives them (content in the slot, no completion
    /// touched), then sign-on with the knob unset. The profile the client is sent (the object that is
    /// re-encoded) has the special and heavy padlocks open; a Guardian with no such weapon keeps them.
    #[test]
    fn a_given_special_and_heavy_weapon_are_unlocked_in_the_profile_sent_at_signon() {
        use super::*;
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        std::env::remove_var("D1_UNLOCK_SLOTS");
        let sub_at = |sub: usize| crate::store::PROFILE_COMPLETIONS + sub;
        let put = |object: &mut Vec<u8>, bucket: u8, content: u16| {
            let slot = weapon_bucket_slots(bucket).expect("weapon bucket").start;
            let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * usize::from(slot);
            object[e..e + 2].copy_from_slice(&content.to_le_bytes());
        };
        let mut object = vec![0u8; layout::OBJECT_BYTES];
        for s in 0..layout::ITEM_SLOT_COUNT {
            let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * s;
            object[e..e + 2].copy_from_slice(&0xFFFFu16.to_le_bytes());
        }
        put(&mut object, 0x02, 100);
        object[sub_at(615)] = 2; // the Missions Guardian: the Khvostov, primary open
        let d = tempdir("unlock-given");
        let mut s = open(&d.0, &lab_sources());
        s.chr_mut().profile_object = Some(object.clone());
        s.chr_mut().summary = Some(summarize(&object, &s.curves));
        assert!(!s.unlock_slots_at_signon(|_| panic!("nothing to open")), "a primary alone opens nothing more");
        assert_eq!((object[sub_at(616)], object[sub_at(614)]), (0, 0), "special and heavy stay padlocked");
        // The tool gives a special and a heavy: slot contents only.
        put(&mut object, 0x03, 200);
        put(&mut object, 0x04, 300);
        put(&mut object, 0x24, 400);
        put(&mut object, 0x0C, 500);
        put(&mut object, 0x0D, 600);
        put(&mut object, 0x1B, 700);
        s.chr_mut().profile_object = Some(object.clone());
        s.chr_mut().summary = Some(summarize(&object, &s.curves));
        s.chr_mut().profile_stale = false;
        assert!(s.unlock_slots_at_signon(|_| panic!("an object needs no decode")));
        let sent = s.chr().profile_object.as_ref().unwrap();
        assert_eq!((sent[sub_at(615)], sent[sub_at(616)], sent[sub_at(614)], sent[sub_at(1182)]), (2, 2, 2, 2));
        assert_eq!((sent[sub_at(610)], sent[sub_at(613)], sent[sub_at(609)]), (2, 2, 2), "ship, vehicle, shader");
        assert!(s.chr().profile_stale, "flagged for the re-encode that is sent");
    }

    /// D1_LIGHT_FROM_GEAR at sign-on: a stored profile with the override is cleared and left stale
    /// for the re-encode; knob off, already clear, or a failed decode: unchanged.
    #[test]
    fn the_light_override_is_cleared_at_signon_only_with_the_knob() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("light-signon");
        let mut s = open(&d.0, &lab_sources());
        let mut with = profile_object();
        with[STAT_OVERRIDE_PRESENT_AT] = 1;
        for i in 0..STAT_OVERRIDE_ENTRIES {
            with[STAT_OVERRIDE_ENTRIES_AT + i * STAT_OVERRIDE_STRIDE] = STAT_OVERRIDE_ABSENT;
        }
        with[STAT_OVERRIDE_ENTRIES_AT..STAT_OVERRIDE_ENTRIES_AT + 8].copy_from_slice(&[0, 0, 0, 0, 0x81, 0x01, 0, 0]);
        std::env::remove_var("D1_LIGHT_FROM_GEAR");
        s.chr_mut().profile_object = Some(with.clone());
        s.chr_mut().profile_stale = false;
        assert!(!s.clear_light_override_at_signon(|_| panic!("knob off: no decode")));
        assert_eq!(s.chr().profile_object.as_deref(), Some(&with[..]), "knob off: unchanged");
        assert!(!s.chr().profile_stale);
        std::env::set_var("D1_LIGHT_FROM_GEAR", "1");
        assert!(s.clear_light_override_at_signon(|_| panic!("an object needs no decode")));
        let cleared = s.chr().profile_object.clone().unwrap();
        assert_eq!(cleared[STAT_OVERRIDE_PRESENT_AT], 0);
        assert!(s.chr().profile_stale);
        assert!(!s.clear_light_override_at_signon(|_| panic!("no decode")), "already clear");
        // Only a payload: decoded first; a decode failure leaves it alone.
        s.chr_mut().profile_object = None;
        s.chr_mut().profile = Some(vec![1, 2, 3]);
        assert!(s.clear_light_override_at_signon(|_| Ok(with.clone())));
        assert_eq!(s.chr().profile_object.as_deref(), Some(&cleared[..]));
        s.chr_mut().profile_object = None;
        assert!(!s.clear_light_override_at_signon(|_| anyhow::bail!("no codec")));
        assert!(s.chr().profile_object.is_none());
        std::env::remove_var("D1_LIGHT_FROM_GEAR");
    }

    /// The card writers set what the client reads: the roster card's u16 at +0x20, the peer view's
    /// element 12 (+0x518: SOID at +0, content at +8). Element 13 and the rest are not touched.
    #[test]
    fn the_card_writers_set_the_emblem_fields() {
        let mut roster = vec![0u8; 48];
        assert!(write_roster_emblem(&mut roster, 829));
        assert_eq!(&roster[0x20..0x22], &829u16.to_le_bytes());
        assert!(!write_roster_emblem(&mut roster[..0x21], 1));
        let mut peer = vec![0u8; 2632];
        assert!(write_peer_emblem(&mut peer, (EMBLEM_SOID, 829)));
        assert_eq!(&peer[0x518..0x520], &EMBLEM_SOID.to_le_bytes());
        assert_eq!(&peer[0x520..0x522], &829u16.to_le_bytes());
        let touched: Vec<usize> = (0..peer.len()).filter(|&i| peer[i] != 0).collect();
        assert!(touched.iter().all(|i| (0x518..0x522).contains(i)), "{touched:x?}");
        assert!(!write_peer_emblem(&mut peer[..0x520], (1, 1)));
        // Nothing equipped leaves a card as served, without a decode.
        assert!(card_with_emblem("unused", "f0t1-d100000000000501.bin", &[1, 2, 3], None).unwrap().is_none());
    }

    /// The fixture cards (level 40) re-encoded with the client's codec to carry a store character's
    /// level decode back with it (peer +0x30 u32 / +0x38 f32, roster card +0x10) and nothing else
    /// changed. Needs the owned eboot (`D1_EBOOT`) for the native codec's schemas.
    #[test]
    fn re_encoded_cards_carry_the_level() {
        assert!(card_with_level("unused", "f2t0-d100000000000001.bin", &[1, 2, 3], 1, None, None, &Default::default()).unwrap().is_none(), "not a card");
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let dir = fixtures().join("characters/rosters-f0-tutorial");
        let read = |n: &str| std::fs::read(dir.join(n)).unwrap();
        let (f0, f2) = (read("f0t1-d100000000000501.bin"), read("f2t1-d100000000000501.bin"));
        let decode = |tag: &str, p: &[u8]| d1_rsat::decode(u32::from_str_radix(&tag[2..], 16).unwrap(), p).expect("native decode").object;
        let (before0, before2) = (decode(PEER_VIEW_TAG, &f0), decode(ROSTER_CARD_TAG, &f2));
        // Observations of these fixture cards, used as test targets, not game constants.
        assert_eq!(&before0[0x30..0x34], &40u32.to_le_bytes(), "fixture peer level");
        assert_eq!(&before2[0x10..0x14], &40u32.to_le_bytes(), "fixture card level");
        let oracle = "unused: the native codec takes these";
        let new0 = card_with_level(oracle, "f0t1-d100000000000501.bin", &f0, 1, None, None, &Default::default()).unwrap().expect("re-encoded");
        let new2 = card_with_level(oracle, "f2t1-d100000000000501.bin", &f2, 1, None, None, &Default::default()).unwrap().expect("re-encoded");
        let (after0, after2) = (decode(PEER_VIEW_TAG, &new0), decode(ROSTER_CARD_TAG, &new2));
        let mut want0 = before0.clone();
        want0[0x30..0x34].copy_from_slice(&1u32.to_le_bytes());
        want0[0x38..0x3C].copy_from_slice(&1f32.to_le_bytes());
        assert!(fill_vehicle_object(&mut want0), "the fixture's vehicle names the Ghost");
        fill_unwritten_dyes(&mut want0[PEER_EQUIPMENT_AT..PEER_EQUIPMENT_AT + EQUIPMENT_BYTES]);
        assert_eq!(after0, want0, "peer: only the level words, the vehicle's object and the unwritten dyes change");
        let mut want2 = before2.clone();
        want2[0x10..0x14].copy_from_slice(&1u32.to_le_bytes());
        assert_eq!(after2, want2, "roster card: only the level word changes");
        let bar2 = decode(ROSTER_CARD_TAG, &card_with_level(oracle, "f2t1-d100000000000501.bin", &new2, 1, Some(0.5), None, &Default::default()).unwrap().expect("the bar moved"));
        want2[ROSTER_LEVEL_PART_AT..ROSTER_LEVEL_PART_AT + 4].copy_from_slice(&0.5f32.to_le_bytes());
        assert_eq!(bar2, want2, "roster card: only the experience bar changes");
        assert!(card_with_level(oracle, "f0t1-d100000000000501.bin", &new0, 1, None, None, &Default::default()).unwrap().is_none(), "already at the level");
        assert!(card_with_level(oracle, "f2t1-d100000000000501.bin", &new2, 1, None, None, &Default::default()).unwrap().is_none(), "already at the level");
    }

    /// D1_ROSTER_CARDS_PROFILE_SOID: the knob is on only for `1`; the queued loadout push is returned
    /// unchanged with it off; with a codec, the peer card's 8-byte key is patched and reads back.
    #[test]
    fn the_peer_card_rekey_is_behind_its_knob() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        for (v, on) in [(None, false), (Some("0"), false), (Some("true"), false), (Some("1"), true)] {
            match v {
                Some(v) => std::env::set_var("D1_ROSTER_CARDS_PROFILE_SOID", v),
                None => std::env::remove_var("D1_ROSTER_CARDS_PROFILE_SOID"),
            }
            assert_eq!(roster_cards_profile_soid_enabled(), on, "{v:?}");
        }
        std::env::remove_var("D1_ROSTER_CARDS_PROFILE_SOID");
        queue_loadout_push(vec![1, 2, 3], 0x501, vec![4]).unwrap();
        assert_eq!(take_loadout_push(), Some((vec![1, 2, 3], 0x501, vec![4])), "knob off: pushed as queued");
        assert!(take_loadout_push().is_none(), "taken once");
    }

    /// A pickup's card deltas carry the key the sign-in cards were served under, in the header and in
    /// the card, for both card families (the "pony" at the mission-1 rifle).
    #[test]
    fn a_pickups_cards_take_the_key_the_sign_in_cards_were_served_under() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let (old, profile) = (0xD100_0000_0000_0501u64, 0xD100_0000_0000_0201u64);
        let dir = fixtures().join("characters/rosters-f0-tutorial");
        let names = ["f0t1-d100000000000501.bin", "f2t1-d100000000000501.bin"];
        let cards: Vec<_> = names.iter().map(|n| (n.to_string(), std::fs::read(dir.join(n)).unwrap())).collect();
        let served = cards_keyed_to(profile, None, cards.clone());
        for ((name, payload), (served_name, _)) in cards.into_iter().zip(served) {
            let (key, out) = card_keyed_to(profile, None, &name, old, payload.clone());
            assert_eq!(key, profile, "{name}");
            assert!(served_name.ends_with(&format!("{key:016x}.bin")), "{served_name}: the same key as at sign-in");
            let tag = if name.starts_with("f0") { 0x8080_17FD } else { u32::from_str_radix(&ROSTER_CARD_TAG[2..], 16).unwrap() };
            let (a, b) = (d1_rsat::decode(tag, &payload).unwrap().object, d1_rsat::decode(tag, &out).unwrap().object);
            assert_eq!(&b[..8], &profile.to_le_bytes(), "{name}: the card's own key");
            assert_eq!(&b[8..], &a[8..], "{name}: nothing else changed");
        }
    }

    /// A second player's cards carry its own account and profile, and nothing else of them changes.
    #[test]
    fn another_players_contacts_are_keyed_to_its_own_account() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let (account, profile) = (0xD101_0000_0000_2001u64, 0xD101_0000_0000_2201u64);
        let mut cards = read_roster_dir(fixtures().join("characters/rosters-f0-tutorial").to_str().unwrap()).unwrap();
        cards.retain(|(n, _)| n.starts_with("f0") || n.starts_with("f2"));
        let served = cards_keyed_to(profile, Some(account), cards.clone());
        assert_eq!(served.len(), cards.len());
        for ((name, before), (served_name, after)) in cards.iter().zip(&served) {
            let contact = &name[3..4] == "0";
            let tag = u32::from_str_radix(&if contact { CONTACT_TAG } else if name.starts_with("f0") { PEER_VIEW_TAG } else { ROSTER_CARD_TAG }[2..], 16).unwrap();
            let (a, b) = (d1_rsat::decode(tag, before).unwrap().object, d1_rsat::decode(tag, after).unwrap().object);
            let key = if contact { account } else { profile };
            assert_eq!(served_name, &format!("{}{key:016x}.bin", &name[..5]));
            assert_eq!(&b[..8], &key.to_le_bytes(), "{name}: its key");
            if contact {
                assert_eq!(&b[8..16], &profile.to_le_bytes(), "{name}: its link to the card");
            }
            let rest = if contact { 16 } else { 8 };
            assert_eq!(&b[rest..], &a[rest..], "{name}: nothing else changed");
        }
    }

    /// A second player's account and profile carry its own ids, every one of them, and nothing else changes.
    #[test]
    fn another_players_objects_carry_its_own_ids() {
        let id = Identity::allocated(2);
        let dir = fixtures();
        for (tag, file, ids) in [
            (crate::account_user_data::ACCOUNT_TAG, "vendor/account-currencies.bin", vec![(FIXTURE_IDS.account, id.account), (FIXTURE_IDS.character, id.character), (FIXTURE_IDS.profile, id.profile)]),
            (crate::character_user_data::PROFILE_TAG, "characters/profile-geared-385-director-c.bin", vec![(FIXTURE_IDS.profile, id.profile)]),
        ] {
            let before = std::fs::read(dir.join(file)).unwrap();
            assert_eq!(with_ids(before.clone(), FIXTURE_IDS), before, "{file}: the first player's is the file");
            let after = with_ids(before.clone(), id);
            assert_eq!(after.len(), before.len());
            if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
                eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
                continue;
            }
            let mut expected = d1_rsat::decode(tag, &before).unwrap().object;
            for (old, new) in ids {
                let at: Vec<usize> = (0..expected.len() - 7).step_by(8).filter(|o| expected[*o..o + 8] == old.to_le_bytes()).collect();
                assert!(!at.is_empty(), "{file} carries {old:#x}");
                at.into_iter().for_each(|o| expected[o..o + 8].copy_from_slice(&new.to_le_bytes()));
            }
            assert!(d1_rsat::decode(tag, &after).unwrap().object == expected, "{file}: only the ids changed");
        }
    }

    /// The stat override cleared: present 0, every entry `{0xFF, 0}`, every other byte unchanged.
    #[test]
    fn clear_stat_override_clears_only_the_override() {
        let end = STAT_OVERRIDE_ENTRIES_AT + STAT_OVERRIDE_ENTRIES * STAT_OVERRIDE_STRIDE;
        let mut obj = vec![0x5Au8; end + 16];
        obj[STAT_OVERRIDE_PRESENT_AT] = 1;
        for i in 0..STAT_OVERRIDE_ENTRIES {
            let at = STAT_OVERRIDE_ENTRIES_AT + i * STAT_OVERRIDE_STRIDE;
            obj[at..at + 8].copy_from_slice(&[0xFF, 0x5A, 0x5A, 0x5A, 0, 0, 0, 0]);
        }
        obj[STAT_OVERRIDE_ENTRIES_AT..STAT_OVERRIDE_ENTRIES_AT + 8].copy_from_slice(&[0, 0x5A, 0x5A, 0x5A, 0x81, 0x01, 0, 0]);
        let before = obj.clone();
        assert!(clear_stat_override(&mut obj));
        assert_eq!(obj[STAT_OVERRIDE_PRESENT_AT], 0);
        for i in 0..STAT_OVERRIDE_ENTRIES {
            let at = STAT_OVERRIDE_ENTRIES_AT + i * STAT_OVERRIDE_STRIDE;
            assert_eq!(obj[at], 0xFF, "entry {i} key");
            assert_eq!(&obj[at + 4..at + 8], &[0u8; 4], "entry {i} value");
        }
        // Everything but the present byte, the keys and the values is as it was.
        for (i, (a, b)) in obj.iter().zip(&before).enumerate() {
            let in_entry = i >= STAT_OVERRIDE_ENTRIES_AT && i < end && matches!((i - STAT_OVERRIDE_ENTRIES_AT) % STAT_OVERRIDE_STRIDE, 0 | 4..=7);
            if i != STAT_OVERRIDE_PRESENT_AT && !in_entry {
                assert_eq!(a, b, "byte {i:#x} changed");
            }
        }
        assert!(!clear_stat_override(&mut obj), "already clear");
    }

    #[test]
    fn clear_stat_override_leaves_a_short_object_alone() {
        let mut obj = vec![1u8; STAT_OVERRIDE_ENTRIES_AT + 8];
        assert!(!clear_stat_override(&mut obj));
        assert_eq!(obj, vec![1u8; STAT_OVERRIDE_ENTRIES_AT + 8]);
    }

    /// The fixture profile, cleared and re-encoded with the client's codec, decodes back with the
    /// override cleared and nothing else changed. Needs the owned eboot (`D1_EBOOT`).
    #[test]
    fn re_encoded_profile_has_no_light_override() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let Ok(profile) = std::fs::read(fixtures().join("characters/profile-tutorial-t.bin")) else {
            eprintln!("SKIP: no fixture profile (characters/profile-tutorial-t.bin)");
            return;
        };
        let before = d1_rsat::decode(0x8080_1743, &profile).expect("native decode").object;
        let mut cleared = before.clone();
        clear_stat_override(&mut cleared);
        let encoded = d1_rsat::encode(0x8080_1743, &cleared).expect("native encode").payload;
        let after = d1_rsat::decode(0x8080_1743, &encoded).expect("native decode").object;
        assert_eq!(after, cleared, "only the override block changed");
        assert_eq!(after[STAT_OVERRIDE_PRESENT_AT], 0);
        assert!(!clear_stat_override(&mut after.clone()), "the override reads cleared");
    }

    /// The fixture cards, re-encoded with the client's codec to carry an emblem, decode back with it
    /// and nothing else changed. The fixtures' element 12 is SOID 0, content 1512; their f2t1 +0x20 is
    /// 0xFFFF. Needs the owned eboot (`D1_EBOOT`) for the native codec's schemas.
    #[test]
    fn re_encoded_cards_carry_the_emblem() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let dir = fixtures().join("characters/rosters-f0-tutorial");
        let read = |n: &str| std::fs::read(dir.join(n)).unwrap();
        let (f0, f2) = (read("f0t1-d100000000000501.bin"), read("f2t1-d100000000000501.bin"));
        // The native codec directly: a failure here panics rather than quietly taking another path.
        let decode = |tag: &str, p: &[u8]| d1_rsat::decode(u32::from_str_radix(&tag[2..], 16).unwrap(), p).expect("native decode").object;
        let before0 = decode(PEER_VIEW_TAG, &f0);
        let before2 = decode(ROSTER_CARD_TAG, &f2);
        assert_eq!(&before0[0x518..0x520], &[0u8; 8], "fixture element 12: no instance");
        assert_eq!(&before0[0x520..0x522], &1512u16.to_le_bytes(), "fixture element 12: content 1512");
        assert_eq!(&before2[0x20..0x22], &[0xFF, 0xFF], "fixture card: no emblem");
        let oracle = "unused: the native codec takes these";
        let emblem = Some((EMBLEM_SOID, 829));
        // Nothing equipped: left as served. Other cards: left alone.
        assert!(card_with_emblem(oracle, "f2t1-d100000000000501.bin", &f2, None).unwrap().is_none());
        assert!(card_with_emblem(oracle, "f2t0-d100000000000001.bin", &f2, emblem).unwrap().is_none());
        let new2 = card_with_emblem(oracle, "f2t1-d100000000000501.bin", &f2, emblem).unwrap().expect("re-encoded");
        let o2 = decode(ROSTER_CARD_TAG, &new2);
        assert_eq!(&o2[0x20..0x22], &829u16.to_le_bytes());
        let d2: Vec<usize> = (0..o2.len()).filter(|&i| o2[i] != before2[i]).collect();
        assert!(d2.iter().all(|i| (0x20..0x22).contains(i)), "{d2:x?}");
        let new0 = card_with_emblem(oracle, "f0t1-d100000000000501.bin", &f0, emblem).unwrap().expect("re-encoded");
        let o0 = decode(PEER_VIEW_TAG, &new0);
        assert_eq!(&o0[0x518..0x520], &EMBLEM_SOID.to_le_bytes());
        assert_eq!(&o0[0x520..0x522], &829u16.to_le_bytes());
        let d0: Vec<usize> = (0..o0.len()).filter(|&i| o0[i] != before0[i]).collect();
        assert!(d0.iter().all(|i| (0x518..0x522).contains(i)), "only element 12's SOID and content changed (13 and the rest identical): {d0:x?}");
        // Already carrying it: no second re-encode.
        assert!(card_with_emblem(oracle, "f0t1-d100000000000501.bin", &new0, emblem).unwrap().is_none());
    }

    /// With no emblem equipped the roster card carries the peer card's (fixtures: content 1512), an
    /// equipped one wins, and cards that already agree are left alone.
    #[test]
    fn the_roster_card_carries_the_emblem_the_player_sees() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("worn-emblem");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        for (equipped, want) in [(false, 1512u16), (true, 829)] {
            m.lock().unwrap().chr_mut().profile_object = Some(emblem_profile(equipped));
            let emblem_of = |cards: &[(String, Vec<u8>)]| {
                let f2 = &cards.iter().find(|c| c.0.starts_with("f2t1-")).expect("a roster card").1;
                let o = d1_rsat::decode(0x8080_1810, f2).expect("native decode").object;
                card_emblem(ROSTER_CARD_TAG, &o).unwrap().1
            };
            let cards = roster_cards().expect("cards");
            assert_eq!(emblem_of(&cards), want, "equipped: {equipped}");
            let stored = m.lock().unwrap().chr().roster.clone();
            assert_eq!(roster_cards().expect("cards"), cards, "equipped: {equipped}");
            assert_eq!(m.lock().unwrap().chr().roster, stored, "nothing written the second time");
        }
        TEST_STORE.with(|t| t.set(None));
    }

    /// The family-3 body as served for a store character: knob off is today's bytes, a store
    /// character served under another SOID is never given its card, and (with the eboot) knob on
    /// serves the card its f0t1 roster card describes.
    #[test]
    fn the_family3_body_derives_the_card_only_for_the_stores_character() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        crate::reset_created_state();
        std::env::remove_var("D1_CREATE_IF_NEW");
        std::env::remove_var("D1_EMPTY_ROSTER");
        // The store keys its character by D1_CHARACTER_SOID's default, not by the fixture card's
        // link key (f0t1-d100000000000501.bin): the case every VPS store is in.
        const CREATED: u64 = 0xD100_0000_0000_0101;
        let src = lab_sources();
        let d = tempdir("select-card-body");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(Store::open(&d.0, ACCT, CREATED, PROF, &src).unwrap())));
        TEST_STORE.with(|t| t.set(Some(m)));
        assert!(m.lock().unwrap().chr().character.is_none(), "a created character has no stored 3/1 card");
        let body = |chr: u64| crate::build_family_body(d1_bap::QUEUEZ_FAMILY_CHARACTER, ACCT, chr, "");
        let today = body(CREATED);
        std::env::remove_var("D1_CHARACTER_SELECT");
        assert_eq!(body(CREATED), today);
        std::env::set_var("D1_CHARACTER_SELECT", "0");
        assert_eq!(body(CREATED), today, "knob 0");
        // Knob on, family 3 served under a different SOID than the store's: no derived card.
        std::env::set_var("D1_CHARACTER_SELECT", "1");
        assert!(select_card_from_roster(CREATED + 1).is_none());
        if std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            let on = body(CREATED);
            assert_ne!(on, today, "knob 1 serves the derived card");
            let objs = d1_bap::queuez_span_objects(&on).unwrap();
            let o = objs.iter().find(|o| o.instance_type == d1_bap::CHARACTER_INSTANCE_TYPE).expect("the 3/1 object");
            let card = d1_rsat::decode(0x8080_1954, &on[o.payload.0..o.payload.1]).expect("native decode").object;
            let f0 = m.lock().unwrap().chr().roster.iter().find(|c| c.name.starts_with("f0t1-")).unwrap().payload.clone();
            let peer = d1_rsat::decode(0x8080_17FD, &f0).expect("native decode").object;
            assert_eq!([card[8], card[9], card[0xA]], [peer[8], peer[9], peer[0xA]], "race, gender, class");
            assert_eq!(u64::from_le_bytes(card[..8].try_into().unwrap()), CREATED, "keyed by the store's character");
        } else {
            eprintln!("SKIP (knob-on half): set D1_EBOOT to the owned build 56578 executable");
        }
        std::env::remove_var("D1_CHARACTER_SELECT");
        TEST_STORE.with(|t| t.set(None));
    }

    #[test]
    fn the_select_card_is_the_peer_card_re_laid() {
        let peer: Vec<u8> = (0..PEER_STRUCT).map(|i| (i % 251) as u8 | 1).collect();
        let card = select_card_from_peer(&peer).unwrap();
        assert_eq!(card.len(), SELECT_CARD_STRUCT);
        assert_eq!(card[..0x30], peer[..0x30]);
        assert!(card[0x30..0x68].iter().all(|b| *b == 0));
        assert_eq!(card[0x68..], peer[0x30..]);
        assert!(select_card_from_peer(&peer[1..]).is_none());
        assert!(select_card_from_peer(&card).is_none());
    }

    /// The character's own peer card: the one named for its SOID, else the store's only f0t1 card;
    /// none among several cards named for others, and none without an f0t1 card.
    #[test]
    fn the_select_card_needs_the_characters_own_f0t1_card() {
        let card = |n: &str| (n.to_string(), vec![1, 2, 3]);
        assert!(own_peer_card(0x101, &[]).is_none());
        assert!(own_peer_card(0x101, &[card("f2t1-0000000000000501.bin")]).is_none());
        let one = vec![card("f2t1-0000000000000501.bin"), card("f0t1-0000000000000501.bin")];
        assert_eq!(own_peer_card(0x101, &one).unwrap().0, "f0t1-0000000000000501.bin", "the only f0t1 card");
        let two = vec![card("f0t1-0000000000000501.bin"), card("f0t1-0000000000000502.bin")];
        assert!(own_peer_card(0x101, &two).is_none(), "several, none named for it");
        assert_eq!(own_peer_card(0x502, &two).unwrap().0, "f0t1-0000000000000502.bin", "the one named for it");
        assert!(select_card_from_cards("unused", 0x501, &[], None, None).is_none());
        let junk = vec![card("f0t1-0000000000000501.bin")];
        assert!(select_card_from_cards("unused", 0x501, &junk, None, None).is_none(), "an undecodable card");
    }

    /// The fixture's f0t1 card becomes a 3/1 card whose decoded class/race/gender are the peer's.
    /// Needs the owned eboot (`D1_EBOOT`) for the native codec's schemas.
    #[test]
    fn the_select_card_decodes_to_the_peer_identity() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let name = "f0t1-d100000000000501.bin";
        let f0 = std::fs::read(fixtures().join("characters/rosters-f0-tutorial").join(name)).unwrap();
        let decode = |tag: &str, p: &[u8]| d1_rsat::decode(u32::from_str_radix(&tag[2..], 16).unwrap(), p).expect("native decode").object;
        let peer = decode(PEER_VIEW_TAG, &f0);
        let soid = u64::from_le_bytes(peer[..8].try_into().unwrap());
        // Observations of this one fixture card (its SOID, the identity bytes at +8/+9/+0xA, the level
        // word and the emblem slot offsets), used as test targets for the re-lay, not as constants
        // of the game: every value below is compared with what the same card decodes to.
        assert_eq!(soid, 0xD100_0000_0000_0501);
        let cards = vec![(name.to_string(), f0)];
        let payload = select_card_from_cards("unused: native codec", soid, &cards, None, None).expect("derived");
        let card = decode(SELECT_CARD_TAG, &payload);
        assert_eq!(card.len(), SELECT_CARD_STRUCT);
        assert_eq!([card[8], card[9], card[0xA]], [peer[8], peer[9], peer[0xA]], "race, gender, class");
        assert_eq!(card[..0x30], peer[..0x30]);
        // Level (u32 at +0x68 of the card, the block's first field) and the emblem slot move with it.
        assert_eq!(card[0x68..0x6C], peer[0x30..0x34]);
        assert_eq!(card[0x258 + 64 * 12..0x258 + 64 * 12 + 2], peer[0x258 + 64 * 12 - 0x38..0x258 + 64 * 12 - 0x38 + 2]);
        // The store's character (keyed 0x...0101, not the card's link key) gets the same card keyed by
        // its own SOID, with the store's level written where the level moved to (+0x68 u32, +0x70 f32);
        // identity and emblem slot unchanged.
        const STORE_CHARACTER: u64 = 0xD100_0000_0000_0101;
        let payload = select_card_from_cards("unused: native codec", STORE_CHARACTER, &cards, Some(1), None).expect("derived");
        let own = decode(SELECT_CARD_TAG, &payload);
        assert_eq!(u64::from_le_bytes(own[..8].try_into().unwrap()), STORE_CHARACTER);
        assert_eq!(own[8..0x30], card[8..0x30]);
        assert_eq!(u32::from_le_bytes(own[0x68..0x6C].try_into().unwrap()), 1);
        assert_eq!(f32::from_le_bytes(own[0x70..0x74].try_into().unwrap()), 1.0);
        assert_eq!(own[0x74..], card[0x74..]);
        assert_eq!(own[0x6C..0x70], card[0x6C..0x70]);
    }


    /// The store's serve path: a card follows the equipped emblem, once, under one lock.
    #[test]
    fn the_served_cards_follow_the_equipped_emblem() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let d = tempdir("emblem-cards");
        let mut s = open(&d.0, &lab_sources());
        let served = |s: &mut Store| cards_following_emblem(s);
        let own = |s: &Store| s.chr().roster.clone();
        // No emblem equipped: only the roster card changes, to the peer card's emblem.
        let stored: Vec<_> = own(&s).iter().map(|c| (c.name.clone(), c.payload.clone())).collect();
        s.chr_mut().profile_object = Some(emblem_profile(false));
        for (name, payload) in served(&mut s) {
            let old = &stored.iter().find(|c| c.0 == name).unwrap().1;
            assert_eq!(payload != *old, name.starts_with("f2t1-"), "{name}");
        }
        // Equipped: the f0t1 and f2t1 cards change and are kept in the store.
        s.chr_mut().profile_object = Some(emblem_profile(true));
        let cards = served(&mut s);
        for (name, payload) in &cards {
            let old = &stored.iter().find(|c| &c.0 == name).unwrap().1;
            let carries = name.starts_with("f0t1-") || name.starts_with("f2t1-");
            assert_eq!(payload != old, carries, "{name}");
        }
        assert_eq!(cards, own(&s).iter().map(|c| (c.name.clone(), c.payload.clone())).collect::<Vec<_>>(), "kept in the store");
        // A second serve finds them current.
        assert_eq!(served(&mut s), cards);
    }

    /// The post-game: the mid-mission push starts the activity, the outro's push completes it, and
    /// a completion is recorded once however often the same profile is delivered.
    #[test]
    fn delivered_profiles_record_activity_completions() {
        let d = tempdir("postgame");
        let mut s = open(&d.0, &lab_sources());
        let mut active = profile_object();
        progression::start_activity(&mut active, 164).unwrap();
        s.set_profile(b"active", "push");
        let e = s.adopt_object(b"active", active.clone()).unwrap();
        assert_eq!(e, vec!["activity 164 started at 0 XP"]);
        assert_eq!(s.chr().current, Some(Current { activity: 164, xp_at_start: 0 }));
        let mut done = active.clone();
        let (_, g) = progression::complete_activity(&mut done, &s.curves, 164, s.rewards.0.get(&164), Some(0), 0).unwrap();
        assert_eq!(g.unwrap().level_xp, 900);
        s.set_profile(b"done", "push");
        let e = s.adopt_object(b"done", done.clone()).unwrap();
        assert!(e[0].starts_with("activity 164 completed (900 XP, level 2)"), "{e:?}");
        assert!(e.iter().any(|x| x.contains("stand-in")), "a stand-in reward is said so: {e:?}");
        assert_eq!(s.chr().completions[&164].count, 1);
        assert!(!s.set_profile(b"done", "push"), "the same payload again changes nothing");
        assert!(s.adopt_object(b"done", done).unwrap().is_empty());
        assert_eq!(s.chr().completions[&164].count, 1);
        let sum = s.chr().summary.clone().unwrap();
        assert_eq!((sum.xp, sum.level, sum.activity), (900, 2, Some((164, true))));
        assert_eq!(sum.completion_subs, BTreeMap::from([(40, 2), (673, 1)]));
        s.save("postgame").unwrap();
        drop(s);
        let mut s = open(&d.0, &Sources::default());
        assert_eq!(s.chr().completions[&164].count, 1);
        assert_eq!(s.chr().profile_object.as_ref().unwrap()[layout::ACTIVITY_COMPLETED], 1);
        assert!(s.adopt_object(b"stale", profile_object()).is_ok_and(|e| e[0].contains("no longer")));
    }

    #[test]
    fn control_commands_edit_the_profile_through_the_curves() {
        let d = tempdir("control");
        let s = open(&d.0, &lab_sources());
        let mut o = profile_object();
        for line in ["activity 164", "xp 900", "complete 164"] {
            edit_profile(&mut o, &parse_command(line).unwrap(), &s).unwrap();
        }
        let sum = summarize(&o, &s.curves);
        assert_eq!((sum.xp, sum.level), (1800, 2), "complete tops up from the activity's start: with no start recorded it adds the full 900");
        let mut o = profile_object();
        edit_profile(&mut o, &Command::Xp(400_000), &s).unwrap();
        let sum = summarize(&o, &s.curves);
        assert_eq!((sum.level, sum.prestige, sum.progressions[&117], sum.progressions[&118]), (40, 2, 346_000, 54_000));
        assert_eq!(parse_command("unlock +2838 -308").unwrap(), Command::Unlock { add: vec![2838], clear: vec![308] });
        assert_eq!(parse_command("checkpoint 164 the divide").unwrap(), Command::Checkpoint(164, "the divide".into()));
        assert!(parse_command("teleport 3").is_err());
        assert!(edit_profile(&mut o, &Command::Checkpoint(1, String::new()), &s).is_err());
    }

    #[test]
    fn a_kill_line_parses_with_a_count_of_1_to_100() {
        use crate::rewards::remote::GrantTarget;
        assert_eq!(parse_command("kill 0xd100000000000101").unwrap(), Command::Kill(GrantTarget::Key(0xD100_0000_0000_0101), vec![crate::investment::husk::Kills { count: 1, of: vec![], playlist: 0 }]));
        assert_eq!(parse_command("kill 0xd100000000000101 count=2 of=3056,2414").unwrap(), Command::Kill(GrantTarget::Key(0xD100_0000_0000_0101), vec![crate::investment::husk::Kills { count: 2, of: vec![3056, 2414], playlist: 0 }]));
        assert_eq!(parse_command("kill 0xd100000000000101 in=0x3e5612af of=653").unwrap(), Command::Kill(GrantTarget::Key(0xD100_0000_0000_0101), vec![crate::investment::husk::Kills { count: 1, of: vec![653], playlist: 0x3E56_12AF }]));
        assert!(matches!(parse_command("as 0xd100000000000101 medal orb").unwrap(), Command::As(_, c) if *c == Command::Medal("orb".into(), 0)));
        assert!(matches!(parse_command("as 0xd100000000000101 medal crest in=0x1234").unwrap(), Command::As(_, c) if *c == Command::Medal("crest".into(), 0x1234)));
        assert!(parse_command("as 0xd100000000000101 medal crest 0x1234").is_err());
        assert!(matches!(parse_command("as 0xd100000000000101 discovered 276").unwrap(), Command::As(_, c) if *c == Command::Discovered(276)));
        assert!(parse_command("discovered 296").is_err());
        assert!(parse_command("discovered 1080").is_err() && parse_command("discovered 1131").is_err());
        assert!(matches!(parse_command("as 0xd100000000000101 found 1225").unwrap(), Command::As(_, c) if *c == Command::Found(1225)));
        for bad in ["found", "found 1837", "found 66761"] {
            assert!(parse_command(bad).is_err(), "{bad}: an Exotic's flag, or none");
        }
        assert_eq!(parse_command("kill 0xd100000000000101 count=100").unwrap(), Command::Kill(GrantTarget::Key(0xD100_0000_0000_0101), vec![crate::investment::husk::Kills { count: 100, of: vec![], playlist: 0 }]));
        for bad in ["kill", "kill 0xd100000000000101 count=0", "kill 0xd100000000000101 count=101", "kill 0xd100000000000101 3", "kill 0xd100000000000101 count=1 x", "kill 0xd100000000000101 of=x"] {
            assert!(parse_command(bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn a_drop_line_parses() {
        use crate::rewards::remote::GrantTarget;
        assert_eq!(parse_command("drop 0xd100000000000101 0x800000ab 0xd100000000000201").unwrap(),
                   Command::Drop(GrantTarget::Key(0xD100_0000_0000_0101), 0x8000_00AB, 0xD100_0000_0000_0201, vec![]));
        for bad in ["drop", "drop 0xd100000000000101 0x1", "drop 0xd100000000000101 0x100000000 0x1", "drop 0xd100000000000101 x 0x1"] {
            assert!(parse_command(bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn only_a_claim_of_a_kills_drop_is_taken_from_the_loot_grants() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let claim = |source_kind| d1_bap::loot::LootClaim { source_kind, key: 1, id: 2, word: 0 };
        // Kind 3 goes to the loot grants as before; so does kind 5 with the switch off.
        assert!(!claim_drop(&claim(3)));
        assert!(!claim_drop(&claim(5)));
    }

    #[test]
    fn a_claimed_drop_gives_its_engram_once() {
        use crate::rewards::{engrams::engram_for, enemy_drops};
        let item = engram_for(d1_loadout::model::Tier::Rare, d1_loadout::model::Slot::Head.bucket_hash()).unwrap();
        let mut s = Store::in_memory(Identity { account: ACCT, character: CHR, profile: PROF }, &lab_sources());
        let mut object = profile_object();
        let word = enemy_drops::add(&mut object, crate::content::item_index(item).unwrap(), 0x8000_0001, 7).unwrap();
        s.chr_mut().profile_object = Some(object);
        let claim = d1_bap::loot::LootClaim { source_kind: 5, key: 0x8000_0001_u32 as i32, id: 7, word: word as i32 };
        let template = vec![0u8; crate::rewards::item_instance::ELEMENT_BYTES];
        // Nowhere to put it (no template, so nothing reaches a slot): the record stays as it was.
        let before = s.record.clone();
        assert!(claim_in(&mut s, &claim, None).is_err());
        assert_eq!(s.record, before);
        let (_, delivered) = claim_in(&mut s, &claim, Some(&template)).unwrap();
        assert_eq!(delivered.len(), 1);
        assert!(s.chr().items.iter().any(|i| i.soid == delivered[0]));
        let held = s.chr().items.len();
        assert!(claim_in(&mut s, &claim, Some(&template)).is_err(), "the record is spent");
        assert_eq!(s.chr().items.len(), held);
    }

    #[test]
    fn an_ultra_leaves_the_exotic_engram_a_three_of_coins_was_used_for() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let set = [("D1_ENEMY_DROPS", "1"), ("D1_REWARDS", "1")];
        let was = set.map(|(k, v)| (k, std::env::var(k).ok(), std::env::set_var(k, v)));
        let left = |of: &[u32]| {
            let mut s = Store::in_memory(Identity { account: ACCT, character: CHR, profile: PROF }, &lab_sources());
            s.chr_mut().profile_object = Some(profile_object());
            s.chr_mut().summary = Some(Summary { level: 40, ..Default::default() }); // old enough for an Exotic
            s.set_character_attribute("investment.three_of_coins", serde_json::json!([20, true])); // the twentieth: certain
            let m = Mutex::new(s);
            let _ = run_drop(&m, 0x8000_0001, 7, of); // the push after it needs the client's codec
            let mut s = m.into_inner().unwrap();
            let content = crate::rewards::enemy_drops::take(s.chr_mut().profile_object.as_mut().unwrap(), 0x8000_0001, 7, 0);
            let tier = content.and_then(crate::content::item_hash).map(|h| crate::rewards::tables::tables().items[&h].tier);
            (tier == Some(d1_loadout::model::Tier::Exotic), s.character_attribute("investment.three_of_coins").cloned())
        };
        let (dreg, ultra) = (left(&[2414]), left(&[1744]));
        for (k, old, ()) in was {
            old.map_or_else(|| std::env::remove_var(k), |v| std::env::set_var(k, v));
        }
        assert_eq!(dreg, (false, Some(serde_json::json!([20, true]))), "no Ultra: the coin goes on waiting");
        assert_eq!(ultra, (true, Some(serde_json::json!([0, false]))));
    }

    /// The Zealot of an invasion and every other Ultra met on patrol: always an engram, from a Taken one a rune as well.
    #[test]
    fn an_ultra_on_patrol_always_leaves_something() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let set = [("D1_ENEMY_DROPS", "1"), ("D1_REWARDS", "1"), ("D1_ROSTER_ACTIVITY", "1")];
        let was = set.map(|(k, v)| (k, std::env::var(k).ok(), std::env::set_var(k, v)));
        let rune = crate::content::item_index(crate::rewards::arena::RECIPROCAL_RUNE).unwrap();
        let who = Identity { account: ACCT + 0xD70, character: CHR, profile: PROF };
        // Of 20 kills: how many left something, and the runes held then.
        let left = |activity: u16, of: &[u32]| crate::players::run_as(Some(who), || {
            crate::players::note_activity(Some(activity));
            let mut s = Store::in_memory(who, &lab_sources());
            s.chr_mut().profile_object = Some(profile_object());
            let m = Mutex::new(s);
            (0..20).for_each(|n| { let _ = run_drop(&m, 0x8000_0001 + n, 7, of); }); // the push after it needs the client's codec
            let mut s = m.into_inner().unwrap();
            let object = s.chr_mut().profile_object.as_mut().unwrap();
            let held = crate::investment::snapshot::Snapshot { profile: object.clone(), ..Default::default() }.quantity(rune);
            ((0..20).filter(|n| crate::rewards::enemy_drops::take(object, 0x8000_0001 + n, 7, *n).is_some()).count(), held)
        });
        let [patrol, strike] = ["Patrol", "Strike"].map(|t| *crate::tables::tables().activities.iter().find(|(_, a)| a.type_name == t).unwrap().0);
        let (taken, hive, minor, boss) = (left(patrol, &[1150]), left(patrol, &[963]), left(patrol, &[2414]), left(strike, &[1150]));
        for (k, old, ()) in was {
            old.map_or_else(|| std::env::remove_var(k), |v| std::env::set_var(k, v));
        }
        assert_eq!((taken, hive), ((20, 20), (20, 0)), "a Taken Ultra and a Hive one");
        assert!(minor.0 < 20 && minor.1 == 0, "{minor:?}");
        assert!(boss.0 < 20 && boss.1 == 0, "a strike's has its own reward: {boss:?}");
    }

    /// A vendor op in flight saves the profile it started from: a drop that did not wait for it would be lost.
    #[test]
    fn a_drop_waits_for_the_vendor_op_in_flight() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let set = [("D1_ENEMY_DROPS", "all"), ("D1_REWARDS", "1")];
        let was = set.map(|(k, v)| {
            let old = std::env::var(k).ok();
            std::env::set_var(k, v);
            (k, old)
        });
        let mut s = Store::in_memory(Identity { account: ACCT, character: CHR, profile: PROF }, &lab_sources());
        s.chr_mut().profile_object = Some(profile_object());
        let m = Mutex::new(s);
        let dropped = || crate::rewards::enemy_drops::clear(&mut m.lock().unwrap().chr().profile_object.clone().unwrap());
        let (early, after) = std::thread::scope(|t| {
            let op = crate::vendor::between_ops();
            let kill = t.spawn(|| run_drop(&m, 0x8000_0001, 7, &[]));
            std::thread::sleep(std::time::Duration::from_millis(300));
            let early = dropped();
            drop(op);
            let _ = kill.join().unwrap(); // the push after it needs the client's codec
            (early, dropped())
        });
        for (k, old) in was {
            match old {
                Some(v) => std::env::set_var(k, v),
                None => std::env::remove_var(k),
            }
        }
        assert!(!early && after, "early {early}, after {after}");
    }

    #[test]
    fn one_players_kills_in_a_read_are_paid_together() {
        use crate::rewards::remote::GrantTarget;
        let lines = ["kill 0xd100000000000101", "xp 5", "kill 0xd100000000000102", "kill 0xd100000000000101 count=3", "kill"];
        let merged = merge_kills(lines.into_iter().map(|l| (l, parse_command(l))));
        let kills: Vec<_> = merged.iter().filter_map(|(_, c)| match c {
            Ok(Command::Kill(GrantTarget::Key(k), all)) => Some((*k, all.iter().map(|k| k.count).sum::<u32>())),
            _ => None,
        }).collect();
        assert_eq!(kills, vec![(0xD100_0000_0000_0101, 4), (0xD100_0000_0000_0102, 1)]);
        assert_eq!(merged.len(), 4, "the other commands and the bad line stay");
    }

    #[test]
    fn kill_xp_is_off_unset_or_zero_and_refused_above_10000() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let was = std::env::var("D1_KILL_XP").ok();
        for off in ["", "0", "x"] {
            std::env::set_var("D1_KILL_XP", off);
            assert!(kill_xp().is_err(), "{off:?}");
        }
        std::env::remove_var("D1_KILL_XP");
        assert!(kill_xp().is_err());
        std::env::set_var("D1_KILL_XP", "10001");
        assert!(kill_xp().is_err());
        std::env::set_var("D1_KILL_XP", "20");
        assert_eq!(kill_xp().unwrap(), 20);
        match was {
            Some(v) => std::env::set_var("D1_KILL_XP", v),
            None => std::env::remove_var("D1_KILL_XP"),
        }
    }

    #[test]
    fn a_kill_pays_the_character_and_its_gridded_items_and_levels_up() {
        use crate::investment::snapshot::element as el;
        let d = tempdir("kill-xp");
        let mut s = open(&d.0, &lab_sources());
        s.chr_mut().profile_object = Some(profile_object());
        let mut gridded = vec![0u8; el::BYTES];
        gridded[el::GRID..el::GRID + 2].copy_from_slice(&7u16.to_le_bytes());
        el::set_i32(&mut gridded, el::XP, 100);
        let mut plain = vec![0u8; el::BYTES];
        plain[el::GRID..el::GRID + 2].copy_from_slice(&0xFFFFu16.to_le_bytes());
        let mut els = vec![(1, gridded), (2, plain)];
        let level_before = summarize(s.chr().profile_object.as_ref().unwrap(), &s.curves).level;
        let g = apply_kill_xp(&mut s, &mut els, 1000, 2000, &[]).unwrap();
        assert_eq!(g.level_before, level_before);
        assert!(g.level_after > level_before, "1000 XP levels a new Guardian up: {g:?}");
        assert_eq!(summarize(s.chr().profile_object.as_ref().unwrap(), &s.curves).xp, 1000, "the character's share, not the items'");
        assert!(s.chr().profile_stale, "the push re-encodes it");
        assert_eq!(els.len(), 1, "an item with no grid gets nothing and is not pushed");
        assert_eq!((els[0].0, el::u32_at(&els[0].1, el::XP)), (1, 2100), "the full XP, at grid.xp_share");
    }

    /// After the week's Nightfall everything pays a quarter more, the clear of another activity too; last week's counts no more.
    #[test]
    fn a_nightfall_lights_the_week() {
        use crate::investment::snapshot::element as el;
        let d = tempdir("radiant-light");
        let mut s = open(&d.0, &lab_sources());
        s.chr_mut().profile_object = Some(profile_object());
        let known = &crate::rewards::tables::tables().activities;
        let nightfall = *crate::tables::tables().activities.iter().find(|(_, a)| known.get(&a.hash).is_some_and(|k| k.is_nightfall())).expect("a Nightfall").0;
        s.record_completion(170, 0, 25, 1);
        assert_eq!(s.radiant_light(), 0, "another activity");
        assert!(s.record_completion(nightfall, 0, 40, 1).iter().any(|e| e.contains("Radiant Light")));
        assert_eq!(s.radiant_light(), 25);
        let mut gridded = vec![0u8; el::BYTES];
        gridded[el::GRID..el::GRID + 2].copy_from_slice(&7u16.to_le_bytes());
        let mut els = vec![(1, gridded)];
        apply_kill_xp(&mut s, &mut els, 100, 200, &[]).unwrap();
        assert_eq!((s.xp(), el::u32_at(&els[0].1, el::XP)), (Some(125), 250));
        let mut o = s.chr().profile_object.clone().unwrap();
        edit_profile(&mut o, &Command::Complete(164), &s).unwrap();
        assert_eq!(progression::total_xp(&o, &s.curves), 125 + 900 * 5 / 4);
        let (key, week) = radiant_light::lit(unix_now() - 7 * 24 * 60 * 60);
        let shown = |s: &Store| s.chr().profile_object.as_ref().unwrap()[layout::COMPLETIONS + radiant_light::SUB];
        assert_eq!((shown(&s), s.end_weeks_at_signon(unix_now(), |_| panic!("the same week"))), (2, false));
        s.set_character_attribute(key, week);
        assert_eq!(s.radiant_light(), 0);
        assert!(s.end_weeks_at_signon(unix_now(), |_| panic!("decoded already")));
        assert_eq!(shown(&s), 0, "a new week");
    }

    #[test]
    fn kill_xp_does_not_shorten_the_activitys_own() {
        let d = tempdir("kill-xp-own");
        let mut s = open(&d.0, &lab_sources());
        s.chr_mut().profile_object = Some(profile_object());
        s.chr_mut().current = Some(Current { activity: 164, xp_at_start: 0 });
        apply_kill_xp(&mut s, &mut Vec::new(), 1140, 1140, &[]).unwrap();
        let (mut o, start) = (s.chr().profile_object.clone().unwrap(), s.chr().current.unwrap().xp_at_start);
        progression::complete_activity(&mut o, &s.curves, 164, s.rewards.0.get(&164), Some(start), 0).unwrap();
        assert_eq!(progression::total_xp(&o, &s.curves), 1140 + 900);
        // A Mote of Light or a turned-in bounty: its XP is in the profile investment::store_io::commit keeps.
        let mut mote = s.chr().profile_object.clone().unwrap();
        progression::add_xp(&mut mote, &s.curves, 1000).unwrap();
        s.keep_objects(Some((b"mote", mote)), None).unwrap();
        assert_eq!(s.chr().current.unwrap().xp_at_start, 1140 + 1000);
    }

    /// A Guardian made before a flag joined the default list gets it too; one that was taken away stays away.
    #[test]
    fn a_flag_that_joined_the_list_later_reaches_an_older_guardian() {
        let old = Some("98,419,3389");
        assert_eq!(with_later_flags(vec![98, 419], old, Some("98,419,3389,1761")), [98, 419, 1761]);
        assert_eq!(with_later_flags(vec![98, 1761], old, Some("98,419,1761")), [98, 1761], "never twice");
        assert_eq!(with_later_flags(vec![98], None, Some("98,1761")), [98], "the old list is not known");
        assert_eq!(with_later_flags(vec![98], old, None), [98]);
        let full: Vec<u16> = (1..=crate::frontier::LIST_MAX as u16).collect();
        assert_eq!(with_later_flags(full.clone(), old, Some("1761")), full, "the client's list is full");
    }

    #[test]
    fn the_level_15_subclass_flag_follows_the_level() {
        assert_eq!(with_subclass_flag(vec![98, 2480], 14), [98]);
        assert_eq!(with_subclass_flag(vec![98], 15), [98, 2480]);
        assert_eq!(with_subclass_flag(vec![2480, 98], 40), [98, 2480], "never twice");
    }

    /// The list names the flag of level 40 for everybody: below that level neither the served list nor the profile has it.
    #[test]
    fn the_level_40_flag_follows_the_level() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("level-40");
        let mut s = open(&d.0, &lab_sources());
        s.record.account.unlock_flags = Some(vec![98, 2539, LEVEL_40_FLAG]);
        let level_40 = s.curves.by_name(progression::CHARACTER_LEVEL).unwrap().cap().unwrap() as u32;
        let m: &'static _ = Box::leak(Box::new(Mutex::new(s)));
        TEST_STORE.with(|t| t.set(Some(m)));
        let was = std::env::var("D1_PROFILE_UNLOCKS").ok();
        std::env::set_var("D1_PROFILE_UNLOCKS", "1");
        for (xp, has) in [(0, false), (level_40 - 1, false), (level_40, true)] {
            let mut o = profile_object();
            progression::ensure_progressions(&mut o, &progression::COMPLETION_PROGRESSIONS).unwrap();
            let carried = {
                let mut s = m.lock().unwrap();
                progression::add_xp(&mut o, &s.curves, xp).unwrap();
                s.chr_mut().summary = Some(summarize(&o, &s.curves));
                s.chr_mut().profile_object = Some(o);
                s.carry_unlocks_at_signon(|_| unreachable!("the store has the object"));
                let o = s.chr().profile_object.clone().unwrap();
                o[layout::UNLOCKS + 4..layout::UNLOCKS + 4 + 4 * usize::from(o[layout::UNLOCKS])].chunks_exact(4).map(|e| u16::from_le_bytes([e[0], e[1]])).collect::<Vec<_>>()
            };
            assert_eq!(carried, if has { vec![2539, LEVEL_40_FLAG] } else { vec![2539] }, "{xp}");
            let served = unlock_flag_spec().unwrap();
            assert_eq!(served.split(',').any(|f| f == "2566"), has, "{xp}: {served}");
        }
        match was {
            Some(v) => std::env::set_var("D1_PROFILE_UNLOCKS", v),
            None => std::env::remove_var("D1_PROFILE_UNLOCKS"),
        }
        TEST_STORE.with(|t| t.set(None));
        assert_eq!(without_level_40(vec![98, LEVEL_40_FLAG], None), [98, LEVEL_40_FLAG], "the level is not known: as before");
    }

    #[test]
    fn unlock_flags_reputation_checkpoints_and_resets_persist() {
        let d = tempdir("unlocks");
        let mut s = open(&d.0, &lab_sources());
        s.change_unlock_flags(&[2838], &[308, 3391]).unwrap();
        assert!(s.record.seeded_from["D1_UNLOCK_FLAGS"].split(',').any(|f| f == "3391"), "a cleared flag is not a later one");
        let flags = s.record.account.unlock_flags.clone().unwrap();
        assert!(flags.contains(&2838) && !flags.contains(&308) && !flags.contains(&3391));
        assert!(s.change_unlock_flags(&(1000..1030).collect::<Vec<_>>(), &[]).is_err(), "50 at most");
        assert_eq!(s.record.account.unlock_flags.as_ref().unwrap(), &flags, "a refused change changes nothing");
        s.record.account.unlock_flags.as_mut().unwrap().push(TROTTING_DANCE);
        assert!(!fixed_unlocks(&s).unwrap().contains(&TROTTING_DANCE), "a dance nobody acquired");
        s.record.account.unlock_flags.as_mut().unwrap().pop();
        assert!(s.add_reputation("faction_fotc_vanguard", 1600).contains("rank 0 -> 1"));
        assert!(s.add_reputation("nonsense", 1).starts_with("⛔"));
        s.set_checkpoint(164, "dock 13");
        let resets = VendorResets::parse("vendor_hash\tname\ti\to\tp\n2668878854\tVanguard Quartermaster\t10080\t2340\t0\n");
        let tue = 1_474_372_800 / 60;
        assert!(s.roll_vendor_resets(&resets, tue).is_empty(), "the first look records, it doesn't report");
        assert!(s.roll_vendor_resets(&resets, tue + 60).is_empty(), "same week");
        assert_eq!(s.roll_vendor_resets(&resets, tue + 7 * 1440).len(), 1, "the next Tuesday");
        s.save("x").unwrap();
        drop(s);
        let s = open(&d.0, &Sources::default());
        assert_eq!(s.record.account.unlock_flags.as_ref().unwrap(), &flags);
        assert_eq!(s.chr().progress["faction_fotc_vanguard"], 1600);
        assert_eq!(s.chr().checkpoints[&164].step, "dock 13");
        assert_eq!(s.record.account.vendor_resets[&2668878854], (1_474_362_000 / 60) + 7 * 1440);
        let mut none = open(&tempdir("none").0, &Sources::default());
        assert!(none.change_unlock_flags(&[1], &[]).is_err(), "no served list, nothing to change");
    }

    fn progress_at(s: &Store, index: u16) -> Option<u32> {
        progression::progressions(s.chr().profile_object.as_ref()?).get(&index).map(|p| p.0)
    }

    /// Reputation reaches the profile object at the curve's exported runtime index (#322), and the
    /// push is due; a grant made while the profile is undecoded waits as a delta on top of the
    /// profile's own reputation; the store's total survives an older payload without being
    /// counted twice; a completion's reputation lands in the object that completed it.
    #[test]
    fn reputation_reaches_the_profile_push_through_the_exported_index() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner()); // D1_LIGHT_FROM_GEAR of another test
        let d = tempdir("reputation");
        let mut s = open(&d.0, &Sources::default());
        let vanguard = s.curves.by_name("faction_fotc_vanguard").and_then(|c| c.runtime_index).unwrap();
        let crucible = s.curves.by_name("faction_pvp").and_then(|c| c.runtime_index).unwrap();
        assert_eq!((vanguard, crucible), (133, 134), "progression-index.tsv's ordinals");

        // Undecoded: the grant waits, nothing to push.
        let w = s.add_reputation("faction_fotc_vanguard", 1600);
        assert!(w.contains("waits for the decoded profile"), "{w}");
        assert!(!profile_push_due(&mut s).unwrap());
        assert_eq!(s.chr().reputation_pending["faction_fotc_vanguard"], 1600);

        // The decoded profile already holds 5,000 of its own: the pending 1,600 goes on top.
        let mut o = profile_object();
        progression::set_progress(&mut o, vanguard, 5000).unwrap();
        s.set_profile(b"p1", "push");
        let e = s.adopt_object(b"p1", o).unwrap();
        assert!(e.iter().any(|x| x.contains("folded")), "{e:?}");
        assert_eq!(progress_at(&s, vanguard), Some(6600));
        assert!(s.chr().reputation_pending.is_empty());
        let rank = s.curves.by_name("faction_fotc_vanguard").unwrap().level(6600);
        assert_eq!(PlayerStore::reputation(&s, "faction_fotc_vanguard"), Some((6600, rank)));
        assert!(profile_push_due(&mut s).unwrap(), "the folded object is pushed");
        s.chr_mut().profile_stale = false; // as reencode leaves it

        // The ranks a vendor's sales ask for: 6,600 is three steps (1,500 + 2,000 + 2,500), nothing earned is rank 0.
        let (vanguard_hash, crucible_hash) = (3_233_510_749, 1_357_277_120);
        let ranks = s.ranks(s.chr().profile_object.as_ref().unwrap());
        assert_eq!((ranks[&vanguard_hash], ranks[&crucible_hash]), (3, 0));
        assert_eq!(s.ranks(&profile_object())[&vanguard_hash], 3, "the store's total, where the profile lacks it");
        assert!(s.ranks(&[]).is_empty(), "no profile, no known rank");

        // Decoded: straight into the object, the push due.
        let w = s.add_reputation("faction_fotc_vanguard", 400);
        assert!(w.contains("= 7000") && w.contains("progression 133 (push due)"), "{w}");
        assert_eq!(progress_at(&s, vanguard), Some(7000));
        assert!(profile_push_due(&mut s).unwrap());

        // The client echoes the pushed total: nothing more to push.
        let mut o = profile_object();
        progression::set_progress(&mut o, vanguard, 7000).unwrap();
        s.set_profile(b"p2", "push");
        assert!(s.adopt_object(b"p2", o).unwrap().is_empty());
        assert!(!profile_push_due(&mut s).unwrap());

        // An older payload delivered late (6,600): the store's 7,000 comes back, not 7,400.
        let mut o = profile_object();
        progression::set_progress(&mut o, vanguard, 6600).unwrap();
        s.set_profile(b"p3", "push");
        s.adopt_object(b"p3", o).unwrap();
        assert_eq!(progress_at(&s, vanguard), Some(7000));
        assert!(profile_push_due(&mut s).unwrap());

        // A completion's reward-row reputation lands in the completing object, once.
        s.rewards = Rewards::parse("activity\tname\tsubs\txp\treputation\tunlock_add\tunlock_clear\tstatus\tsource\n\
                                    164\tt\t-\t-\tfaction_pvp:100\t-\t-\tstand-in\ttest\n");
        assert_eq!(s.rewards.0[&164].reputation, vec![("faction_pvp".to_string(), 100)]);
        let mut done = profile_object();
        progression::set_progress(&mut done, vanguard, 7000).unwrap();
        progression::complete_activity(&mut done, &s.curves, 164, None, Some(0), 0).unwrap();
        s.set_profile(b"p4", "push");
        let e = s.adopt_object(b"p4", done.clone()).unwrap();
        assert!(e.iter().any(|x| x.starts_with("faction_pvp +100 = 100")), "{e:?}");
        assert_eq!((progress_at(&s, crucible), progress_at(&s, vanguard)), (Some(100), Some(7000)));
        assert!(profile_push_due(&mut s).unwrap());
        let again = s.adopt_object(b"p4", done).unwrap();
        assert!(again.iter().all(|x| !x.starts_with("faction_pvp")), "no second grant: {again:?}");
        assert_eq!(progress_at(&s, crucible), Some(100), "the store's total folded back, once");

        // Totals and pending deltas persist.
        s.chr_mut().profile_object = None;
        s.add_reputation("faction_pvp", 50);
        s.save("reputation").unwrap();
        drop(s);
        let s = open(&d.0, &Sources::default());
        assert_eq!((s.chr().progress["faction_pvp"], s.chr().reputation_pending["faction_pvp"]), (150, 50));
    }

    /// The worn class item's unlocked Champion perk adds to its own faction's reputation, and to no other.
    #[test]
    fn a_worn_champion_perk_raises_its_factions_reputation() {
        let d = tempdir("champion");
        let mut s = open(&d.0, &Sources::default());
        let &(grid, node, _) = crate::rewards::tables::tables().reputation_perks.iter().find(|p| p.2 == "faction_fotc_vanguard").unwrap();
        let mut element = vec![0u8; 184];
        element[0x58..0x5A].copy_from_slice(&grid.to_le_bytes());
        s.put_item(0xC1A5, &element);
        let mut profile = profile_object();
        let at = layout::EQUIPPED + 8 * crate::vendor::equipped_index(0x0B).unwrap();
        profile[at..at + 8].copy_from_slice(&0xC1A5u64.to_le_bytes());
        s.set_profile(b"p1", "push");
        s.adopt_object(b"p1", profile).unwrap();
        s.add_reputation("faction_fotc_vanguard", 250);
        assert_eq!(s.chr().progress["faction_fotc_vanguard"], 250, "still locked");
        element[0x5A + node] = 1;
        s.put_item(0xC1A5, &element);
        s.add_reputation("faction_fotc_vanguard", 250);
        s.add_reputation("faction_pvp", 250);
        assert_eq!((s.chr().progress["faction_fotc_vanguard"], s.chr().progress["faction_pvp"]), (525, 250));
    }

    /// #2173: a new rank turns its vendor's offer on, and a store from before the offers gets them at sign-on.
    #[test]
    fn the_accounts_list_names_the_weeks_modifiers() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("modifiers");
        let s = open(&d.0, &Sources::default());
        std::env::set_var("D1_MODIFIER_FLAGS", "1");
        let (week, listed) = (d1_bap::modifier_weeks::now(), s.listed_now());
        std::env::remove_var("D1_MODIFIER_FLAGS");
        assert!(d1_bap::modifier_weeks::groups().iter().all(|g| g.flags(week).iter().all(|f| listed.contains(f))), "{listed:?}");
        assert!(!s.listed_now().contains(&7162) && !s.listed_now().contains(&7161));
        // The fullest day of the next year leaves ten places for what a Guardian's own packages, hand-ins and quests add.
        let fullest = (0..365).map(|day| {
            let now = week + day * 86_400;
            let other = crate::vendors::listed::flags(&BTreeMap::new(), |_| None, now).len();
            other + d1_bap::modifier_weeks::groups().iter().map(|g| g.flags(now).len()).sum::<usize>()
        }).max().unwrap();
        assert!(fullest + 10 <= crate::vendors::listed::PLACES, "{fullest}");
    }

    /// 1 January: the Gunsmith went on asking for a relic he had been given, until the next loading. The game reads the account's
    /// own list again at once, and the 50 only then: the flag of what is held may be in the first alone.
    #[test]
    fn a_relic_handed_in_is_asked_for_no_more() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("relic");
        let mut s = open(&d.0, &Sources::default());
        let mut profile = profile_object();
        crate::vendor::write_slot(&mut profile, 3, crate::content::item_index(943_027_710).unwrap(), 0xC1A5, 1);
        s.chr_mut().profile_object = Some(profile);
        s.listed = Some(s.listed_now());
        assert!(s.listed_now().contains(&5107));
        std::env::set_var("D1_STORY_FRONTIER", "1");
        let served = crate::frontier::serve_flags(&s, Vec::new());
        std::env::remove_var("D1_STORY_FRONTIER");
        assert!(!served.contains(&5107));
        s.chr_mut().profile_object = Some(profile_object());
        assert!(s.listed_due().is_some_and(|l| !l.contains(&5107)), "told at once");
    }

    /// 2 January: "Collect Reward" stood over the Tower's Cryptarch and Vanguard, who had nothing for a Guardian with the Graven
    /// Codex: only the Reef's Cryptarch takes it, and its sales ask for the same flag.
    #[test]
    fn the_tower_promises_nothing_for_what_only_the_reef_takes() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            return; // the list is written with the game's own codec
        }
        let d = tempdir("reef-only");
        let mut s = open(&d.0, &Sources::default());
        let off = |s: &Store, space| {
            crate::investment::starter_quest::on_arrived(space);
            let list = crate::vendors::listed::image(&s.listed_now()).unwrap();
            let mut off: Vec<u16> = list[12..].chunks_exact(4).filter(|f| f[2] == 1).map(|f| u16::from_le_bytes([f[0], f[1]])).collect();
            off.sort_unstable();
            off
        };
        // Warping Claws: the Vanguard takes them, so that mark stays.
        for (items, flags) in [(vec![1993], vec![]), (vec![1997], vec![2259]), (vec![1993, 1997, 2003, 2006], vec![2252, 2259, 2265])] {
            let mut profile = profile_object();
            items.iter().zip(3..).for_each(|(item, slot)| crate::vendor::write_slot(&mut profile, slot, *item, 0, 1));
            s.chr_mut().profile_object = Some(profile);
            assert_eq!(off(&s, 0x352e_e663), flags, "the Tower, {items:?}");
            assert!(off(&s, 0x52dc_2b59).is_empty(), "the Reef's Cryptarch sells for it");
        }
    }

    #[test]
    fn a_new_rank_offers_its_package() {
        let d = tempdir("offers");
        let mut s = open(&d.0, &Sources::default());
        s.set_profile(b"p1", "push");
        s.adopt_object(b"p1", profile_object()).unwrap();
        let at = layout::COMPLETIONS + 1176;
        let offered = |s: &Store| s.chr().profile_object.as_ref().unwrap()[at];
        s.add_reputation("faction_fotc_vanguard", 1_400);
        assert_eq!(offered(&s), 0, "no rank yet");
        s.add_reputation("faction_fotc_vanguard", 100);
        assert_eq!(offered(&s), 2);
        assert_eq!(s.chr().profile_object.as_ref().unwrap()[layout::COMPLETIONS + 154], 2, "the Director's note is off");
        // Saved without the flag: at sign-on it is there again, once.
        s.set_profile(b"p2", "push");
        s.adopt_object(b"p2", profile_object()).unwrap();
        assert_eq!(offered(&s), 0);
        assert!(s.offer_packages_at_signon(|_| panic!("decoded already")) && offered(&s) == 2);
        assert!(!s.offer_packages_at_signon(|_| panic!("nothing to change")));
    }

    /// #2345: a supporter's faction grows with the Vanguard and the Crucible, and the week's allegiance is over after the reset.
    #[test]
    fn a_supporters_faction_grows_too_and_a_new_week_lets_it_change() {
        use crate::investment::allegiance::WEEK;
        let d = tempdir("allegiance");
        let mut s = open(&d.0, &Sources::default());
        s.set_profile(b"p1", "push");
        s.adopt_object(b"p1", profile_object()).unwrap();
        s.add_reputation("faction_pvp", 100);
        assert!(!s.chr().progress.contains_key("faction_pvp_new_monarchy"), "no badge");
        PlayerStore::deliver_stack(&mut s, 4948, crate::content::bucket_of(4948).unwrap(), 1).unwrap();
        let w = s.add_reputation("faction_fotc_vanguard", 250);
        assert!(w.contains("faction_pvp_new_monarchy +250 = 250"), "{w}");
        s.add_reputation("faction_cryptarch", 40);
        assert_eq!((s.chr().progress["faction_pvp"], s.chr().progress["faction_pvp_new_monarchy"]), (100, 250));

        let at = layout::COMPLETIONS + 1068;
        s.chr_mut().profile_object.as_mut().unwrap()[at] = 2;
        s.chr_mut().attributes.insert(WEEK.into(), 7.into());
        s.chr_mut().profile_stale = false;
        let now = (0..).step_by(86_400).find(|t| crate::investment::allegiance::week_of(*t) == 7).unwrap();
        assert!(!s.end_weeks_at_signon(now, |_| panic!("the same week")) && !s.chr().profile_stale);
        assert!(s.end_weeks_at_signon(now + 7 * 86_400, |_| panic!("decoded already")) && s.chr().profile_stale);
        assert_eq!(s.chr().profile_object.as_ref().unwrap()[at], 0);
        assert!(!s.end_weeks_at_signon(now + 14 * 86_400, |_| panic!("no week is kept")));
    }

    #[test]
    fn the_prisons_weekly_marks_last_one_week() {
        let d = tempdir("prison-week");
        let mut s = open(&d.0, &Sources::default());
        s.set_profile(b"p1", "push");
        s.adopt_object(b"p1", profile_object()).unwrap();
        let finish = |s: &mut Store| [145, 722, 727].iter().for_each(|sub| s.chr_mut().profile_object.as_mut().unwrap()[layout::COMPLETIONS + sub] = 2);
        let marks = |s: &Store| [145, 722, 727].map(|sub| s.chr().profile_object.as_ref().unwrap()[layout::COMPLETIONS + sub]);
        let now = 1_800_000_000;
        finish(&mut s);
        assert!(s.end_weeks_at_signon(now, |_| panic!("decoded already")), "a save from before the weeks were kept");
        assert_eq!(marks(&s), [2, 0, 0], "level 28 stays finished");
        finish(&mut s);
        assert!(!s.end_weeks_at_signon(now, |_| panic!("decoded already")));
        assert_eq!(marks(&s), [2, 2, 2], "finished this week");
        assert!(s.end_weeks_at_signon(now + 7 * 86_400, |_| panic!("decoded already")));
        assert_eq!(marks(&s), [2, 0, 0]);
    }

    #[test]
    fn the_standing_with_the_iron_banner_is_one_events() {
        let d = tempdir("iron-banner-standing");
        let mut s = open(&d.0, &Sources::default());
        assert_eq!(s.curves.by_name(IRON_BANNER).and_then(|c| c.runtime_index), Some(IRON_BANNER_INDEX));
        s.set_profile(b"p1", "push");
        s.adopt_object(b"p1", profile_object()).unwrap();
        let standing = |s: &Store| (PlayerStore::reputation(s, IRON_BANNER).map_or(0, |r| r.0), progression::progressions(s.chr().profile_object.as_ref().unwrap()).get(&IRON_BANNER_INDEX).map_or(0, |p| p.0));
        s.add_reputation(IRON_BANNER, 1300);
        s.add_reputation(IRON_BANNER, 100);
        assert_eq!(standing(&s), (1400, 1400), "one event");
        // Still signed in as the next one begins.
        s.chr_mut().attributes.insert(IRON_BANNER_EVENT.into(), 1.into());
        s.add_reputation(IRON_BANNER, 100);
        assert_eq!(standing(&s), (100, 100));
        // A save from before the event was kept loses nothing now, and all of it once the next begins.
        s.chr_mut().attributes.remove(IRON_BANNER_EVENT);
        s.end_weeks_at_signon(unix_now(), |_| panic!("decoded already"));
        assert_eq!(standing(&s), (100, 100));
        assert!(s.end_weeks_at_signon(unix_now() + 90 * 86_400, |_| panic!("decoded already")));
        assert_eq!(standing(&s), (0, 0));
        assert!(!s.end_weeks_at_signon(unix_now() + 90 * 86_400, |_| panic!("decoded already")));
    }

    /// p1b/p2: a reputation saved while no profile object was decoded reaches the profile served
    /// at the next sign-on, and is not counted twice. The codec is injected (the real one is the
    /// client's).
    #[test]
    fn a_pending_reputation_is_in_the_profile_served_at_signon() {
        let d = tempdir("signon-rep");
        let mut s = open(&d.0, &Sources::default());
        let vanguard = s.curves.by_name("faction_fotc_vanguard").and_then(|c| c.runtime_index).unwrap();
        s.set_profile(b"stored", "push");
        assert!(s.add_reputation("faction_fotc_vanguard", 5000).contains("waits for the decoded profile"));
        s.save("reputation").unwrap();
        drop(s);
        // A restart: the record holds the served bytes and the pending grant, no object.
        let mut s = open(&d.0, &Sources::default());
        assert!(s.chr().profile_object.is_none());
        assert_eq!(s.chr().reputation_pending["faction_fotc_vanguard"], 5000);
        let encoded_from = std::cell::RefCell::new(Vec::new());
        let changed = s.fold_reputation_at_signon(
            |p| { assert_eq!(p, b"stored"); Ok(profile_object()) },
            |o| { *encoded_from.borrow_mut() = o.to_vec(); Ok(b"re-encoded".to_vec()) },
        );
        assert!(changed);
        assert_eq!(progression::progressions(&encoded_from.borrow()).get(&vanguard).map(|p| p.0), Some(5000));
        assert!(progression::FACTION_PROGRESSIONS.iter().filter(|&&f| f != vanguard).all(|&f| progress_at(&s, f) == Some(0)), "rank 0, not -1");
        assert_eq!(s.chr().profile.as_deref(), Some(&b"re-encoded"[..]), "the served profile is the re-encoded object");
        assert_eq!(progress_at(&s, vanguard), Some(5000));
        assert!(s.chr().reputation_pending.is_empty(), "cleared once applied");
        assert!(!s.chr().profile_stale);
        s.save("signed on").unwrap();
        drop(s);
        let s = open(&d.0, &Sources::default());
        assert!(s.chr().reputation_pending.is_empty());
        assert_eq!(s.chr().progress["faction_fotc_vanguard"], 5000);
        assert_eq!(s.chr().profile.as_deref(), Some(&b"re-encoded"[..]));
    }

    /// A stored profile that does not decode (or a re-encode that fails) is served as stored; the
    /// reputation stays pending for the next time.
    #[test]
    fn signon_serves_the_stored_bytes_when_the_codec_fails() {
        let d = tempdir("signon-fail");
        let mut s = open(&d.0, &Sources::default());
        s.set_profile(b"stored", "push");
        s.add_reputation("faction_fotc_vanguard", 5000);
        let before = s.chr().clone();
        assert!(!s.fold_reputation_at_signon(|_| anyhow::bail!("no codec"), |_| Ok(Vec::new())));
        assert_eq!(s.chr(), &before, "a decode failure changes nothing");
        assert!(!s.fold_reputation_at_signon(|_| Ok(vec![0; 10]), |_| Ok(Vec::new())));
        assert_eq!(s.chr(), &before, "a wrong-sized object changes nothing");
        assert!(!s.fold_reputation_at_signon(|_| Ok(profile_object()), |_| anyhow::bail!("no codec")));
        assert_eq!(s.chr(), &before, "an encode failure puts the pending grant back");
        assert_eq!(s.chr().profile.as_deref(), Some(&b"stored"[..]));
        assert_eq!(s.chr().reputation_pending["faction_fotc_vanguard"], 5000);
        // Nothing to fold, and every faction there: the profile is served as it is.
        let mut none = open(&tempdir("signon-none").0, &Sources::default());
        none.set_profile(b"stored", "push");
        let mut all = profile_object();
        progression::ensure_progressions(&mut all, &progression::FACTION_PROGRESSIONS).unwrap();
        assert!(!none.fold_reputation_at_signon(|_| Ok(all), |_| panic!("no encode")));
    }

    #[test]
    fn an_item_that_changed_or_left_meanwhile_is_not_written_back() {
        let id = Identity { account: 0xD101_0000_0CCC_A001, character: 0xD101_0000_0CCC_A101, profile: 0xD101_0000_0CCC_A201 };
        let mut s = Store::in_memory(id, &Sources::default());
        s.put_item(0x501, &[1]);
        swap_element(&mut s, 0x501, &[1], &[2]).unwrap();
        assert!(swap_element(&mut s, 0x501, &[1], &[3]).is_err(), "changed");
        assert_eq!(s.chr().items.iter().find(|i| i.soid == 0x501).unwrap().element, vec![2]);
        s.remove_item(0x501);
        assert!(swap_element(&mut s, 0x501, &[2], &[3]).is_err(), "handed in or thrown away");
        assert!(!s.chr().items.iter().any(|i| i.soid == 0x501), "it stays gone");
    }

    #[test]
    fn objective_lines_parse_and_bad_ones_are_refused() {
        assert_eq!(parse_command("objective 0x1cba8a98 0 30").unwrap(), Command::Objective(0x1cba_8a98, 0, 30));
        assert_eq!(parse_command("objective 2874376956 7 0").unwrap(), Command::Objective(2_874_376_956, 7, 0));
        assert!(matches!(parse_command("as 0xD100000000000101 objective 5 1 2").unwrap(), Command::As(..)));
        for bad in ["objective", "objective 5 0", "objective 5 0 1 2", "objective x 0 1", "objective 5 8 1", "objective 5 0 -1"] {
            assert!(parse_command(bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn transfer_parses_an_instance_or_a_stack_and_a_direction() {
        use crate::inventory_ops::Direction::{FromVault, ToVault};
        let (instance, content) = (0xd100_0000_0001_003a, 718);
        assert_eq!(parse_command("transfer 0xd10000000001003a to-vault").unwrap(), Command::Transfer { instance, content: 0, dir: ToVault, quantity: 0 });
        assert_eq!(parse_command("transfer 718 from-vault").unwrap(), Command::Transfer { instance: 0, content, dir: FromVault, quantity: 0 });
        assert_eq!(parse_command("transfer 718 to-vault 5").unwrap(), Command::Transfer { instance: 0, content, dir: ToVault, quantity: 5 });
        assert!(matches!(parse_command("as 0xD100000000000101 transfer 718 to-vault").unwrap(), Command::As(..)));
        for bad in ["transfer", "transfer 718", "transfer 718 vault", "transfer 70000 to-vault", "transfer 0x0 to-vault", "transfer 0xzz to-vault",
                    "transfer 0xd1 to-vault 2", "transfer 718 to-vault 0", "transfer 718 to-vault 1 2"] {
            assert!(parse_command(bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn spend_names_who_presented_what() {
        let who = crate::rewards::remote::GrantTarget::Key(0xD100_0000_0000_0101);
        // As the activity host's `reward_forward::spend_line` writes it.
        assert_eq!(parse_command("spend 0xd100000000000101 342707701").unwrap(), Command::Spend(who.clone(), 342_707_701, 1));
        assert_eq!(parse_command("spend 0xd100000000000101 342707701 2").unwrap(), Command::Spend(who, 342_707_701, 2));
        for bad in ["spend 0xd100000000000101", "spend zz 5", "spend 0xd100000000000101 5 0", "spend 0xd100000000000101 5 1 1"] {
            assert!(parse_command(bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn give_parses_a_hash_and_a_quantity() {
        assert_eq!(parse_command("give 0x1cba8a98").unwrap(), Command::Give(0x1cba_8a98, 1));
        assert_eq!(parse_command("give 482 3").unwrap(), Command::Give(482, 3));
        assert_eq!(parse_command("talent 0xd10000000001003a 7").unwrap(), Command::Talent(0xd100_0000_0001_003a, 7));
        assert!(parse_command("talent 0xd10000000001003a 36").is_err());
        assert_eq!(parse_command("refit 0xd10000000001003a").unwrap(), Command::Refit(0xd100_0000_0001_003a));
        assert!(parse_command("refit").is_err() && parse_command("refit 0x1 2").is_err());
        assert!(parse_command("give").is_err());
        assert_eq!(parse_command("set-xp 120000").unwrap(), Command::SetXp(120_000));
        assert_eq!(parse_command("subclass-xp 5000").unwrap(), Command::SubclassXp(5000));
        assert_eq!(parse_command("account-stack 308 1 25000").unwrap(), Command::AccountStack(308, 1, 25_000));
        assert!(parse_command("account-stack 308 1").is_err());
        assert!(parse_command("account-stack 70000 1 5").is_err());
        assert!(parse_command("give 0xzz").is_err());
        assert!(parse_command("give 1 2 3").is_err());
        assert!(parse_command("give 1 many").is_err());
        assert!(parse_command("give 0x1cba8a98 4294967295").is_err(), "QTY is capped at parse");
        assert!(parse_command("give 0x1cba8a98 0").is_err());
        assert_eq!(parse_command("give 5 9999").unwrap(), Command::Give(5, 9999));
        assert!(parse_command("give 5 10000").is_err());
    }

    #[test]
    fn set_element_subclass_xp_edits_points_when_ordinal_is_set() {
        let mut el = vec![0xAAu8; 0x50];
        el[OFF_PROGRESSION_ORDINAL..OFF_PROGRESSION_ORDINAL + 2].copy_from_slice(&0x0042u16.to_le_bytes());
        let before = el.clone();
        let index = set_element_subclass_xp(&mut el, 5000).unwrap();
        assert_eq!(index, 0x0042);
        assert_eq!(&el[OFF_PROGRESS_POINTS..OFF_PROGRESS_POINTS + 4], &5000u32.to_le_bytes());
        assert_eq!(&el[..OFF_PROGRESS_POINTS], &before[..OFF_PROGRESS_POINTS]);
        assert_eq!(&el[OFF_PROGRESS_POINTS + 4..], &before[OFF_PROGRESS_POINTS + 4..]);

        let mut none = vec![0xBBu8; 0x50];
        none[OFF_PROGRESSION_ORDINAL..OFF_PROGRESSION_ORDINAL + 2].copy_from_slice(&EMPTY_INDEX.to_le_bytes());
        let none_before = none.clone();
        assert!(set_element_subclass_xp(&mut none, 100).is_err());
        assert_eq!(none, none_before);

        let mut short = vec![0u8; 0x45];
        assert!(set_element_subclass_xp(&mut short, 1).is_err());
    }

    /// An item stored without its progression levels on its own subclass's.
    #[test]
    fn a_subclass_without_a_progression_takes_its_definitions() {
        assert!(!subclass_table().is_empty());
        for &content in subclass_table().keys() {
            let own = subclass_progression(content).unwrap_or_else(|| panic!("subclass {content}"));
            let mut el = vec![0u8; 0x50];
            el[0x24..0x26].copy_from_slice(&content.to_le_bytes());
            el[OFF_PROGRESSION_ORDINAL..OFF_PROGRESSION_ORDINAL + 2].copy_from_slice(&EMPTY_INDEX.to_le_bytes());
            assert_eq!(set_element_subclass_xp(&mut el, 700).unwrap(), own, "subclass {content}");
            assert_eq!(u16::from_le_bytes([el[OFF_PROGRESSION_ORDINAL], el[OFF_PROGRESSION_ORDINAL + 1]]), own);
        }
    }

    /// Stream O: `ps4/profiles/full-game.env`'s `[server]` knobs (#320) through the responder's
    /// parsers. The store, its command file and rewards resolve on, the state file is the one the
    /// activity host reads (`checkpoints::state_file_for`), and every `[server]` knob the responder
    /// reads is in its startup table (`=== d1-responder environment`), so the table shows it SET.
    /// The activity host's side is `d1-activity-host/tests/full_game_profile.rs`.
    #[test]
    fn the_full_game_profile_turns_the_store_seams_on() {
        let repo = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../../..");
        let profile = repo.join("ps4/profiles/full-game.env");
        if !profile.is_file() {
            eprintln!("SKIP: no {} (#320's profile)", profile.display());
            return;
        }
        fn read(path: &Path, server: &mut BTreeMap<String, String>) {
            let mut section = String::new();
            for line in std::fs::read_to_string(path).unwrap().lines().map(str::trim) {
                if line.is_empty() || line.starts_with('#') {
                    continue;
                }
                if let Some(f) = line.strip_prefix("@include ") {
                    read(&path.parent().unwrap().join(f.trim()), server);
                } else if let Some(s) = line.strip_prefix('[').and_then(|l| l.strip_suffix(']')) {
                    section = s.to_string();
                } else if section == "server" {
                    let (k, v) = line.trim_start_matches('?').split_once('=').unwrap();
                    server.insert(k.to_string(), v.replace("${RUN}", "run").replace("${STAGING}", "staging"));
                }
            }
        }
        let mut server = BTreeMap::new();
        read(&profile, &mut server);
        let var = |k: &str| server.get(k).filter(|v| !v.is_empty()).cloned();
        let cfg = Config::from_vars(var).expect("D1_STORE=1 in full-game.env");
        let control = cfg.control.clone().expect("D1_STORE_CONTROL: the activity host's checkpoints and grants");
        assert_eq!(state_file_for(&control), Path::new("run/store-control.state.json"));
        assert_eq!(granted_file_for(&control), Path::new("run/store-control.granted"));
        assert_eq!(var("D1_REWARDS").as_deref(), Some("1"), "grants are applied (rewards::enabled)");
        // The responder's own knobs: every one it reads is in its startup table.
        let mut source = String::new();
        // The responder's own source and d1-mp's, whose knobs it reads through `Services::from_env`.
        let src = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("src");
        let mut dirs = vec![src, PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../d1-mp/src")];
        while let Some(d) = dirs.pop() {
            for e in std::fs::read_dir(&d).unwrap().flatten() {
                let p = e.path();
                if p.is_dir() {
                    dirs.push(p);
                } else if p.extension().is_some_and(|x| x == "rs") {
                    source += &std::fs::read_to_string(&p).unwrap();
                }
            }
        }
        let table: Vec<&str> = crate::KNOBS.iter().chain(crate::rewards::KNOBS).map(|(k, _, _)| *k).collect();
        let unlisted: Vec<&String> = server
            .keys()
            .filter(|k| source.contains(&format!("\"{k}\"")) && !table.contains(&k.as_str()))
            .collect();
        assert!(unlisted.is_empty(), "the responder reads these full-game knobs but its startup table does not list them: {unlisted:?}");
    }

    /// D1_EQUIP_FOLLOWS_PUSH: only an entry that changed to a held item is followed.
    #[test]
    fn a_profile_push_follows_only_the_newly_equipped() {
        let slots = crate::vendor::PROFILE_SLOTS;
        let equipped = crate::progression::layout::EQUIPPED;
        let mut before = vec![0u8; crate::progression::layout::OBJECT_BYTES];
        // Find the first profile slot whose bucket is the primary weapon's entry (6).
        let slot = (0..340usize)
            .find(|s| {
                let mut o = before.clone();
                o[slots + 32 * s + 8..slots + 32 * s + 16].copy_from_slice(&0xAAu64.to_le_bytes());
                crate::vendor::equipped_entry(&o, 0xAA).is_some_and(|(_, i)| i == 6)
            })
            .expect("a primary weapon slot");
        for (k, (inst, content)) in [(0xA1u64, 11u16), (0xA2, 12)].into_iter().enumerate() {
            let e = slots + 32 * (slot + k);
            before[e..e + 2].copy_from_slice(&content.to_le_bytes());
            before[e + 8..e + 16].copy_from_slice(&inst.to_le_bytes());
        }
        let wear = |o: &[u8], i: usize, inst: u64| {
            let mut o = o.to_vec();
            o[equipped + 8 * i..equipped + 8 * i + 8].copy_from_slice(&inst.to_le_bytes());
            o
        };
        let before = wear(&before, 6, 0xA1);
        assert_eq!(newly_equipped(&before, &before), vec![], "nothing changed");
        assert_eq!(newly_equipped(&before, &wear(&before, 6, 0xA2)), vec![(0xA2, 12, 6)]);
        assert_eq!(newly_equipped(&before, &wear(&before, 6, 0)), vec![], "an emptied entry");
        assert_eq!(newly_equipped(&before, &wear(&before, 7, 0xA2)), vec![], "the wrong entry for the item");

        // Two quick pushes: the one that was replaced before it decoded equips nothing, the last one is told from what was worn.
        let d = tempdir("equip-push");
        let mut s = open(&d.0, &lab_sources());
        let (a, b) = (wear(&before, 6, 0xA2), wear(&wear(&before, 6, 0), 7, 0xA1));
        s.set_profile(b"worn", "push");
        s.adopt_object(b"worn", before.clone()).unwrap();
        s.set_profile(b"a", "push");
        s.set_profile(b"b", "push");
        assert_eq!(s.adopt_pushed(b"a", a.clone()).unwrap().1, vec![], "replaced");
        assert_eq!(s.adopt_pushed(b"b", b).unwrap().1, vec![]);
        s.set_profile(b"c", "push");
        s.set_profile(b"d", "push");
        assert_eq!(s.adopt_pushed(b"d", a.clone()).unwrap().1, vec![(0xA2, 12, 6)]);
        assert_eq!(s.adopt_pushed(b"d", a).unwrap().1, vec![], "already known");
    }

    /// Stream O: the commands the activity host writes (checkpoint clears, lockouts, grants).
    #[test]
    fn the_hosts_commands_parse() {
        assert_eq!(parse_command("checkpoint 15 -").unwrap(), Command::ClearCheckpoint(15));
        assert_eq!(parse_command("clear-checkpoint 15").unwrap(), Command::ClearCheckpoint(15));
        assert_eq!(parse_command("checkpoint 15 1 the-bridge week=2965").unwrap(), Command::Checkpoint(15, "1 the-bridge week=2965".into()));
        assert_eq!(parse_command("lockout 15 the-abyss week=2965").unwrap(), Command::Lockout(15, "the-abyss".into(), 2965));
        assert!(parse_command("lockout 15 the-abyss").is_err());
        assert!(parse_command("lockout 15 the-abyss week=x").is_err());
        let Command::Grant(g) = parse_command("grant 0xd100000000000101 0x0bbd0e26 completed source=script").unwrap() else { panic!() };
        assert_eq!(g.activity_hash, 0x0BBD_0E26);
        assert!(parse_command("grant 0x1 0x2 nope").is_err());
    }

    /// Two changes with no new item (a swap, a dismantle), the second made while the first push waits: each push
    /// carries its own change, and delivering the first does not undo the second.
    #[test]
    fn vendor_changes_are_pushed_and_never_undone_by_a_delivery() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("commit-then-push");
        let mut s = open(&d.0, &lab_sources());
        s.set_profile(b"before", "push");
        let slots = s.record.account.slots.clone();
        let push = d.0.join("profile-push.bin");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        TEST_STORE.with(|t| t.set(Some(m)));
        let change = move |payload: &[u8]| commit_and_push(VendorCommit {
            other: None,
            profile_payload: payload.to_vec(),
            profile_object: profile_object(),
            account_payload: vec![1],
            slots: slots.clone(),
            slot_instances: BTreeMap::new(),
            next_item_soid: 0x700,
            refunds: Vec::new(),
            added: None,
            removed: None,
            mission_items: Vec::new(),
            what: "equip".into(),
        });
        let stored = || m.lock().unwrap().chr().profile.clone();
        change(b"first");
        assert_eq!(std::fs::read(&push).unwrap(), b"first");
        let second = std::thread::spawn(move || {
            TEST_STORE.with(|t| t.set(Some(m)));
            change(b"second");
        });
        let end = std::time::Instant::now() + std::time::Duration::from_secs(20);
        while stored().as_deref() != Some(b"second") && std::time::Instant::now() < end {
            std::thread::sleep(std::time::Duration::from_millis(5));
        }
        std::fs::remove_file(&push).unwrap(); // the connection takes the first push
        note_profile_delivered(b"first", None);
        second.join().unwrap();
        let (sent, kept) = (std::fs::read(&push).unwrap(), stored());
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
        TEST_STORE.with(|t| t.set(None));
        assert_eq!(sent, b"second");
        assert_eq!(kept.as_deref(), Some(b"second".as_slice()));
    }

    /// #309's gap: a vault item keeps its instance through a vendor commit, a save and a restart.
    #[test]
    fn vault_instances_and_lockouts_persist() {
        let d = tempdir("vault");
        let mut s = open(&d.0, &lab_sources());
        let mut slots = s.record.account.slots.clone();
        slots.insert(20, (1234, 1));
        s.commit_vendor(VendorCommit {
            other: None,
            profile_payload: b"vault".to_vec(),
            profile_object: profile_object(),
            account_payload: vec![1, 2, 3],
            slots,
            slot_instances: BTreeMap::from([(20, 0xD100_0000_0000_030B), (21, 0x999)]),
            next_item_soid: 0x700,
            refunds: Vec::new(),
            added: None,
            removed: None,
            mission_items: Vec::new(),
            what: "vault move".into(),
        })
        .unwrap();
        s.set_lockout(15, "the-abyss", 2965);
        s.save("x").unwrap();
        drop(s);
        let s = open(&d.0, &Sources::default());
        assert_eq!(s.record.account.slot_instances, BTreeMap::from([(20, 0xD100_0000_0000_030B)]), "slot 21 holds nothing, so no instance");
        assert_eq!(s.lockout_week(15, "the-abyss"), Some(2965));
        assert_eq!(s.lockout_week(15, "the-bridge"), None);
        // A record from before the field reads with no instances.
        let mut v = serde_json::to_value(&s.record).unwrap();
        v["account"].as_object_mut().unwrap().remove("slot_instances");
        v["characters"].as_object_mut().unwrap().values_mut().for_each(|c| { c.as_object_mut().unwrap().remove("lockouts"); });
        let old = migrate(v).unwrap();
        assert!(old.account.slot_instances.is_empty());
    }

    #[test]
    fn the_state_file_carries_checkpoints_lockouts_and_the_character() {
        let mut s = Store::in_memory(Identity::from_env(), &Sources::default());
        s.set_checkpoint(15, "1 the-bridge week=2965");
        s.set_lockout(15, "the-abyss", 2965);
        let v = state_json(&s);
        assert_eq!(v["character"], format!("{:#018x}", s.identity().character));
        s.chr_mut().profile_object = Some(profile_object());
        let class = guardian_class(s.chr().profile_object.as_deref());
        let named = state_json(&s)["classes"].clone();
        assert_eq!(named[format!("{:#018x}", s.identity().character)].as_u64(), class.map(u64::from));
        assert_eq!(named[format!("{:#018x}", s.identity().profile)].as_u64(), class.map(u64::from));
        assert_eq!(v["checkpoints"]["15"], "1 the-bridge week=2965");
        assert_eq!(v["lockouts"]["15"]["the-abyss"], 2965);
        assert_eq!(state_file_for(Path::new("run/store-control.txt")), Path::new("run/store-control.state.json"));
    }

    /// The rewards screen's file: a completed activity's first item that is no engram, one line per grant.
    #[test]
    fn a_completed_grant_names_its_first_item_for_the_rewards_screen() {
        let of = |line: &str| {
            let Command::Grant(g) = parse_command(line).unwrap() else { panic!("{line}") };
            g
        };
        let element = |content: u16| {
            let mut e = vec![0u8; crate::rewards::item_instance::ELEMENT_BYTES];
            e[ITEM_CONTENT..ITEM_CONTENT + 2].copy_from_slice(&content.to_le_bytes());
            e
        };
        let engram = (0..u16::MAX).find(|c| crate::content::is_engram(*c)).expect("an engram");
        let ship = crate::content::item_index(crate::rewards::ARCADIA_CLASS_JUMPSHIP).unwrap();
        let emblem = (0..u16::MAX).find(|c| crate::content::bucket_of(*c) == Some(EMBLEM_BUCKET)).expect("an emblem");
        let hash = crate::tables::tables().activities.values().next().unwrap().hash;
        let mine = |g: &crate::rewards::remote::GrantCommand| {
            GRANTED.lock().unwrap().iter().filter(|l| l.starts_with(&g.target.word())).cloned().collect::<Vec<_>>()
        };
        let done = of(&format!("grant 0xd1000000000ab001 {hash:#010x} completed source=script"));
        note_granted(&done, &[(1, element(engram)), (4, element(emblem)), (2, element(ship)), (3, element(ship + 1))]);
        let hex: String = element(ship).iter().map(|b| format!("{b:02x}")).collect();
        assert_eq!(mine(&done), vec![format!("0xd1000000000ab001 {hash:#010x} {hex}")]);
        for (n, line) in ["completed source=chest", "incomplete source=script"].iter().enumerate() {
            let other = of(&format!("grant 0xd1000000000ab10{n} {hash:#010x} {line}"));
            note_granted(&other, &[(2, element(ship))]);
            assert!(mine(&other).is_empty(), "{line}");
        }
        let only_engrams = of(&format!("grant 0xd1000000000ab200 {hash:#010x} completed source=script"));
        note_granted(&only_engrams, &[(1, element(engram))]);
        assert!(mine(&only_engrams).is_empty());
    }

    #[test]
    fn commands_are_taken_by_renaming_first() {
        let d = tempdir("take");
        let path = d.0.join("store-control.txt");
        assert!(take_commands(&path).is_none(), "no file, nothing to take");
        std::fs::write(&path, "checkpoint 15 -\n").unwrap();
        assert_eq!(take_commands(&path).as_deref(), Some("checkpoint 15 -\n"));
        assert!(!path.exists(), "the next writer starts a new file");
        std::fs::write(&path, "xp 1\n").unwrap();
        assert_eq!(take_commands(&path).as_deref(), Some("xp 1\n"), "a second batch replaces the old .taken");
    }

    #[test]
    fn commands_taken_are_read_again_when_the_file_is_held() {
        let d = tempdir("take-held");
        let (taken, ready) = (d.0.join("store-control.taken"), d.0.join("ready"));
        std::fs::write(&ready, b"xp 1\nmedal \xff\nxp 2\n").unwrap();
        std::thread::scope(|t| {
            t.spawn(|| {
                std::thread::sleep(std::time::Duration::from_millis(100));
                std::fs::rename(&ready, &taken).unwrap();
            });
            let text = read_taken(&taken).unwrap();
            assert_eq!(text.lines().filter(|l| l.starts_with("xp ")).count(), 2, "one garbled line costs the others nothing");
        });
    }

    #[test]
    fn a_weapon_table_is_written_as_the_oracles_patch_peer_writes_it() {
        // The newer Vex's first stats from its definition (weapon-stats, 12 November): 11:0, 0:0, 28:15.
        let mut t = [0x35u8; WEAPON_TABLE_BYTES];
        write_weapon_table(&mut t, &[(11, 0), (0, 0), (28, 15)]);
        assert_eq!(&t[..24], &[11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 28, 0, 0, 0, 15, 0, 0, 0]);
        for i in 3..16 {
            assert_eq!(&t[i * 8..i * 8 + 8], &[0xFF, 0, 0, 0, 0, 0, 0, 0], "entry {i}: absent, stat 0 not erased");
        }
    }

    #[test]
    fn an_equipment_entry_names_the_item_and_keeps_the_rest() {
        // The Breach rifle card's entry 6: 0xd100000000000401, 3598, weapon object 19, art 2364.
        let mut e = [0xFFu8; 64];
        e[0x20..].fill(0);
        write_equipment_entry(&mut e, 0xD100_0000_0000_0401, 3598, 19, 2364);
        assert_eq!(&e[..14], &[0x01, 0x04, 0, 0, 0, 0, 0, 0xD1, 0x0E, 0x0E, 0x13, 0x00, 0x3C, 0x09]);
        assert!(e[14..0x20].iter().all(|b| *b == 0xFF) && e[0x20..].iter().all(|b| *b == 0), "the rest is kept");
        // An item with no weapon object (armour, the Ghost) writes 0 there, as the starter cards do.
        write_equipment_entry(&mut e, 1, 203, 0xFFFF, 191);
        assert_eq!(&e[10..14], &[0, 0, 0xBF, 0]);
    }

    /// A saved Guardian's originals: an element naming another item (the client refuses to equip
    /// it) is rewritten to its profile slot's content, a slot instance with no element at all is
    /// built from the template, and a matching element is left alone. The slots, instances and
    /// contents are synthetic test inputs shaped like one saved Guardian's, not constants.
    #[test]
    fn items_are_made_to_match_the_profile_slots() {
        let mut obj = vec![0u8; layout::OBJECT_BYTES];
        let put = |o: &mut Vec<u8>, slot: usize, content: u16, soid: u64| {
            let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * slot;
            o[e..e + 2].copy_from_slice(&content.to_le_bytes());
            o[e + 8..e + 16].copy_from_slice(&soid.to_le_bytes());
        };
        put(&mut obj, 40, 6514, 0xD100_0000_0000_0301); // element says 5263: rewritten
        put(&mut obj, 44, 204, 0xD100_0000_0000_060C); // element says 204: left
        put(&mut obj, 93, 3598, 0xD100_0000_0000_0401); // no element: built
        put(&mut obj, 94, 0xFFFF, 0xD100_0000_0000_0999); // empty slot: skipped
        let element = |soid: u64, content: u16| {
            let mut e = vec![0u8; 0x30];
            e[0..8].copy_from_slice(&soid.to_le_bytes());
            e[0x24..0x26].copy_from_slice(&content.to_le_bytes());
            e
        };
        let items: BTreeMap<u64, Vec<u8>> = [
            (0xD100_0000_0000_0301, element(0xD100_0000_0000_0301, 5263)),
            (0xD100_0000_0000_060C, element(0xD100_0000_0000_060C, 204)),
        ].into_iter().collect();
        let template = vec![0xABu8; 0x30];
        let same = |b: &[u8]| -> anyhow::Result<Vec<u8>> { Ok(b.to_vec()) };
        let fixes: Vec<_> = items_matching_profile(&obj, &items, same, same, Some(&template)).into_iter().map(Result::unwrap).collect();
        assert_eq!(fixes.len(), 2);
        assert_eq!((fixes[0].0, &fixes[0].1[0x24..0x26]), (0xD100_0000_0000_0301, &6514u16.to_le_bytes()[..]));
        assert_eq!(fixes[0].1[0x30 - 1], 0xAB, "a mismatched element is rebuilt from the template");
        assert_eq!(fixes[1].0, 0xD100_0000_0000_0401);
        assert_eq!(&fixes[1].1[0..8], &0xD100_0000_0000_0401u64.to_le_bytes()[..]);
        assert_eq!(&fixes[1].1[0x24..0x26], &3598u16.to_le_bytes()[..]);
        assert_eq!(fixes[1].1[0x30 - 1], 0xAB, "the rest of a built element is the template");
        // Without a template the missing instance is an error for it alone.
        // Without a template: the mismatched element keeps its body with the slot's content, and
        // the missing instance is an error for it alone.
        let r = items_matching_profile(&obj, &items, same, same, None);
        assert_eq!((r.len(), r.iter().filter(|x| x.is_err()).count()), (2, 1));
        let kept = r[0].as_ref().unwrap();
        assert_eq!((&kept.1[0x24..0x26], kept.1[0x30 - 1]), (&6514u16.to_le_bytes()[..], 0));
    }

    #[test]
    fn a_loot_grant_keeps_the_item_and_its_cards() {
        let d = tempdir("loot");
        let mut s = open(&d.0, &lab_sources());
        s.put_item(0xD100_0000_0000_0401, b"khvostov");
        s.set_profile(b"profile with the rifle", "loot");
        let grant = fixtures().join("characters/roster-def1200-helm-saint14");
        let cards: Vec<_> = read_roster_dir(grant.to_str().unwrap()).unwrap().into_iter()
            .filter(|(n, _)| n.contains("t1-")).collect();
        let n = cards.len();
        assert!(n > 0);
        s.put_cards(cards.clone());
        s.save("loot").unwrap();
        drop(s);
        let s = open(&d.0, &Sources::default());
        assert_eq!(s.chr().items.iter().find(|i| i.soid == 0xD100_0000_0000_0401).unwrap().element, b"khvostov");
        for (name, payload) in cards {
            assert_eq!(s.chr().roster.iter().find(|c| c.name == name).unwrap().payload, payload);
        }
        let mut names: Vec<_> = s.chr().roster.iter().map(|c| c.name.clone()).collect();
        let sorted = { let mut v = names.clone(); v.sort(); v };
        assert_eq!(names, sorted);
        names.dedup();
        assert_eq!(names.len(), s.chr().roster.len(), "replaced by name, not duplicated");
    }

    /// An engram for a weapon lies in the weapon's bucket, but no path takes it for a weapon: it is not equipped into
    /// an empty slot and opens none, delivered, bought or given, or at sign-in.
    #[test]
    fn an_engram_is_never_taken_for_a_weapon() {
        let _knob = crate::vendors::purchase::KNOB_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("engram-slot");
        let mut s = open(&d.0, &lab_sources());
        let mut obj = vec![0xFFu8; layout::OBJECT_BYTES];
        obj[layout::COMPLETIONS..layout::COMPLETIONS + layout::COMPLETION_BYTES].fill(0);
        obj[layout::EQUIPPED..layout::EQUIPPED + 8 * 16].fill(0);
        s.chr_mut().profile_object = Some(obj);
        let engram = |bucket: u8| {
            let all = crate::rewards::tables::tables().items.values().filter(|d| d.is_engram() && d.instanced);
            all.filter_map(|d| crate::content::item_index(d.hash)).filter(|c| crate::content::bucket_of(*c) == Some(bucket)).min().unwrap()
        };
        let mut shop = crate::store::tests::wire();
        let mut held = Vec::new();
        for (n, bucket) in [0x02u8, 0x03, 0x04].into_iter().enumerate() {
            let content = engram(bucket);
            held.push((0xD100_0000_0000_0B01 + n as u64, content, crate::vendor::equipped_index(bucket).unwrap()));
            s.deliver_instance(content, bucket, 0xD100_0000_0000_0B01 + n as u64, b"engram").unwrap();
            crate::vendors::purchase::deliver(&mut shop, s.character, content, true, bucket, 1, 1).unwrap();
            let (sub, name) = crate::vendors::purchase::weapon_slot_sub(bucket).unwrap();
            assert_ne!(crate::store::PlayerStore::completion(&shop, s.character, sub), 2, "{name} slot opened by a purchase");
        }
        let obj = s.chr_mut().profile_object.as_mut().unwrap();
        assert!(!unlock_slots(obj), "sign-in opens nothing");
        assert!(crate::vendor::equip_held_unequipped(obj).is_empty(), "sign-in equips nothing");
        for bucket in [0x02u8, 0x03, 0x04] {
            let (sub, name) = crate::vendors::purchase::weapon_slot_sub(bucket).unwrap();
            assert_eq!(obj[layout::COMPLETIONS + usize::from(sub)], 0, "{name} slot opened");
            let at = layout::EQUIPPED + 8 * crate::vendor::equipped_index(bucket).unwrap();
            assert_eq!(obj[at..at + 8], [0; 8], "{name} engram equipped");
            assert_eq!(reequip_bucket(obj, bucket, crate::vendor::equipped_index(bucket).unwrap(), None), None);
        }
        // A Guardian who got one equipped before: the sign-in takes it off, and leaves the engram in its bucket.
        for (instance, _, index) in &held {
            obj[layout::EQUIPPED + 8 * index..layout::EQUIPPED + 8 * index + 8].copy_from_slice(&instance.to_le_bytes());
        }
        let bag = crate::store::PROFILE_SLOTS..crate::store::PROFILE_SLOTS + 32 * 340;
        let slots = obj[bag.clone()].to_vec();
        assert_eq!(crate::vendor::take_off_engrams(obj), held);
        assert_eq!(obj[layout::EQUIPPED..layout::EQUIPPED + 8 * 16], [0; 8 * 16]);
        assert_eq!(obj[bag], slots, "every engram is still held");
        assert!(crate::vendor::take_off_engrams(obj).is_empty(), "once");
    }

    /// A loot drop is how a player finds their first special or heavy weapon: delivered into an
    /// empty weapon bucket, it opens that slot's padlock (completion sub 616 special, 614 heavy).
    #[test]
    fn a_dropped_special_or_heavy_weapon_opens_its_slot() {
        let _knob = crate::vendors::purchase::KNOB_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("slot-loot");
        let mut s = open(&d.0, &lab_sources());
        let mut obj = vec![0xFFu8; 29_560];
        let c0 = crate::progression::layout::COMPLETIONS;
        obj[c0..c0 + crate::progression::layout::COMPLETION_BYTES].fill(0);
        let e0 = crate::progression::layout::EQUIPPED;
        obj[e0..e0 + 8 * 16].fill(0);
        s.chr_mut().profile_object = Some(obj);
        s.deliver_instance(3598, 0x03, 0xD100_0000_0000_0A01, b"special").unwrap();
        s.deliver_instance(3598, 0x04, 0xD100_0000_0000_0A02, b"heavy").unwrap();
        let obj = s.chr().profile_object.as_ref().unwrap();
        assert_eq!((obj[c0 + 616], obj[c0 + 614]), (2, 2), "special and heavy slots open");
        assert_eq!(obj[c0 + 615], 0, "the primary slot is untouched");
        // The other padlocks: primary, artifact, ship, vehicle, shader.
        for (n, bucket) in [0x02u8, 0x24, 0x0C, 0x0D, 0x1B].into_iter().enumerate() {
            s.deliver_instance(3598, bucket, 0xD100_0000_0000_0A10 + n as u64, b"item").unwrap();
            let (sub, name) = crate::vendors::purchase::weapon_slot_sub(bucket).unwrap();
            let obj = s.chr().profile_object.as_ref().unwrap();
            assert_eq!(obj[c0 + usize::from(sub)], 2, "{name} slot opens");
        }
    }

    // ── crash safety ──

    /// A crash after the `.tmp` is written but before the rename: the old record loads, whole, and
    /// the next save replaces the leftover.
    #[test]
    fn a_crash_before_the_rename_leaves_the_old_record() {
        let d = tempdir("crash-tmp");
        let mut s = open(&d.0, &lab_sources());
        s.save("before the crash").unwrap();
        let path = s.path().unwrap().to_path_buf();
        let on_disk = std::fs::read(&path).unwrap();
        let before = s.record.clone();
        // What a crash mid-save leaves: a half-written .tmp beside the old file.
        std::fs::write(sidecar(&path, "tmp"), &on_disk[..on_disk.len() / 2]).unwrap();
        drop(s);
        let mut s = open(&d.0, &Sources::default());
        assert_eq!(s.record, before, "the old record, untouched by the half-written one");
        s.save("after").unwrap();
        assert!(!sidecar(&path, "tmp").exists(), "the next save renames its own .tmp over the file");
        let v: Value = serde_json::from_slice(&std::fs::read(&path).unwrap()).unwrap();
        assert_eq!(v["revision"], before.revision + 1);
    }

    /// The client's user data (701, 702) is a convenience: a record from before it, or with something unreadable
    /// in its place, opens with the whole Guardian and no user data.
    #[test]
    fn a_record_opens_whatever_stands_where_the_user_data_belongs() {
        let d = tempdir("user-data");
        let mut s = open(&d.0, &lab_sources());
        s.record.account.account_user_data = Some(vec![1, 2, 3]);
        s.chr_mut().character_user_data = Some(vec![4, 5, 6]);
        s.save("with user data").unwrap();
        let path = s.path().unwrap().to_path_buf();
        let whole = s.record.clone();
        drop(s);
        assert_eq!(open(&d.0, &Sources::default()).record, whole);
        let mut bare = whole.clone();
        bare.account.account_user_data = None;
        bare.characters.values_mut().for_each(|c| c.character_user_data = None);
        let saved: Value = serde_json::from_slice(&std::fs::read(&path).unwrap()).unwrap();
        let key = soid_key(CHR);
        for broken in [None, Some(Value::Null), Some("not base64!".into()), Some("AAA".into()), Some(7.into()), Some(serde_json::json!({"a": [1]}))] {
            let mut v = saved.clone();
            for (place, name) in [("/account", "account_user_data"), (&*format!("/characters/{key}"), "character_user_data")] {
                let o = v.pointer_mut(place).unwrap().as_object_mut().unwrap();
                match &broken {
                    Some(b) => o.insert(name.into(), b.clone()),
                    None => o.remove(name),
                };
            }
            std::fs::write(&path, serde_json::to_vec(&v).unwrap()).unwrap();
            assert_eq!(open(&d.0, &Sources::default()).record, bare, "{broken:?}");
        }
    }

    /// A record that doesn't parse (a torn write on a failing disk, a bad hand edit) falls back to
    /// the `.prev` copy, and the bad file is kept aside rather than overwritten.
    #[test]
    fn an_unreadable_record_falls_back_to_the_previous_one() {
        let d = tempdir("crash-prev");
        let mut s = open(&d.0, &lab_sources());
        s.record.account.slots.insert(308, (869, 1234));
        s.save("first").unwrap();
        s.record.account.slots.insert(308, (869, 999));
        s.save("second").unwrap();
        let path = s.path().unwrap().to_path_buf();
        drop(s);
        std::fs::write(&path, b"{\"schema\": 1, \"account_so").unwrap();
        let s = open(&d.0, &Sources::default());
        assert_eq!(s.record.account.slots[&308], (869, 1234), "the record before the last save");
        let aside: Vec<_> = std::fs::read_dir(&d.0).unwrap().map(|e| e.unwrap().file_name().to_string_lossy().into_owned())
            .filter(|n| n.contains(".corrupt-")).collect();
        assert_eq!(aside.len(), 1, "the unreadable file is kept: {aside:?}");
        // With neither readable, the store refuses rather than seeding over them.
        std::fs::write(&path, b"x").unwrap();
        std::fs::write(sidecar(&path, "prev"), b"y").unwrap();
        assert!(Store::open(&d.0, ACCT, CHR, PROF, &lab_sources()).is_err());
        assert_eq!(std::fs::read(&path).unwrap(), b"x");
    }

    #[test]
    fn served_items_are_stored_with_one_save() {
        let d = tempdir("served-items");
        let mut s = open(&d.0, &lab_sources());
        let before = s.record.revision;
        let mut items = stored_items(&s);
        items.truncate(3);
        for (_, e) in &mut items {
            e[0] ^= 0xFF;
        }
        put_served_items(&mut s, &items, "item grid on serve").unwrap();
        assert_eq!(s.record.revision, before + 1, "one save for all three items");
        let stored = stored_items(&s);
        for (k, e) in &items {
            assert_eq!(stored.iter().find(|(sk, _)| sk == k).map(|(_, se)| se), Some(e));
        }
        let last = s.record.history.last().unwrap();
        assert!(last.what.starts_with("item grid on serve: 3 item(s)"), "{}", last.what);
        let saved: serde_json::Value = serde_json::from_slice(&std::fs::read(s.path.as_ref().unwrap()).unwrap()).unwrap();
        assert_eq!(saved["revision"], serde_json::json!(before + 1), "the file on disk has the change");
    }

    #[test]
    fn atomic_write_replaces_and_keeps_the_previous() {
        let d = tempdir("atomic");
        let f = d.0.join("x.json");
        atomic_write(&f, b"1").unwrap();
        assert!(!sidecar(&f, "prev").exists());
        atomic_write(&f, b"2").unwrap();
        assert_eq!((std::fs::read(&f).unwrap(), std::fs::read(sidecar(&f, "prev")).unwrap()), (b"2".to_vec(), b"1".to_vec()));
        assert!(!sidecar(&f, "tmp").exists());
    }

    // ── saving ──

    #[test]
    fn small_changes_wait_for_the_periodic_save() {
        let d = tempdir("periodic");
        let mut s = open(&d.0, &lab_sources());
        let path = s.path().unwrap().to_path_buf();
        let saved = |p: &Path| -> u64 { serde_json::from_slice::<Value>(&std::fs::read(p).unwrap()).unwrap()["revision"].as_u64().unwrap() };
        let r0 = saved(&path);
        assert!(!s.flush().unwrap(), "nothing waiting, nothing written");
        s.set_light(Some(5));
        s.mark_dirty("light 5");
        assert!(s.is_dirty());
        assert_eq!(saved(&path), r0, "not yet on disk");
        assert!(s.flush().unwrap());
        assert_eq!(saved(&path), r0 + 1);
        assert!(!s.is_dirty());
        s.mark_dirty("bounty progress");
        s.save_now("purchase").unwrap();
        assert!(s.record.history.last().unwrap().what.contains("bounty progress"), "an important save carries what waited");
        assert!(!s.flush().unwrap());
    }

    /// The disk is full, or another program holds the file. What was paid stays in memory and is written once, as soon as it can be.
    #[test]
    fn a_reward_that_cannot_be_written_yet_is_written_later_and_once() {
        let d = tempdir("written-later");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        let tmp = sidecar(m.lock().unwrap().path().unwrap(), "tmp");
        let on_disk = || open(&d.0, &lab_sources()).currency(GLIMMER_CONTENT);
        m.lock().unwrap().adjust_currency(GLIMMER_CONTENT, -100).unwrap(); // the lab's wallet is full
        m.lock().unwrap().save("spent").unwrap();
        let held = on_disk();
        let short = m.lock().unwrap().record.history.len();
        m.lock().unwrap().mark_dirty("bounty progress");
        save_waiting([m], false);
        assert!(m.lock().unwrap().is_dirty(), "no save has failed: that waits for the periodic one");
        std::fs::create_dir(&tmp).unwrap(); // a folder where the new file is written first: every save fails
        {
            let mut s = m.lock().unwrap();
            s.deliver_stack(GLIMMER_CONTENT, crate::content::bucket_of(GLIMMER_CONTENT).unwrap(), 7).unwrap();
            s.save_or_later("rewards: a chest");
        }
        for _ in 0..3 {
            save_waiting([m], false);
        }
        assert_eq!((m.lock().unwrap().currency(GLIMMER_CONTENT), on_disk()), (held + 7, held));
        assert_eq!(m.lock().unwrap().record.history.len(), short, "tries that failed are no changes");
        std::fs::remove_dir(&tmp).unwrap();
        save_waiting([m], false);
        assert_eq!(on_disk(), held + 7);
        let saved = m.lock().unwrap().record.history.last().unwrap().what.clone();
        assert_eq!(saved, "periodic save (+2 pending: bounty progress; rewards: a chest)");
        let revision = m.lock().unwrap().record.revision;
        save_waiting([m], false);
        save_waiting([m], true);
        assert_eq!((m.lock().unwrap().record.revision, on_disk()), (revision, held + 7), "written once");
    }

    /// A grant that is refused halfway: the stacks an earlier one left were put in their buckets first, and stayed there while the
    /// record still owed them.
    #[test]
    fn a_grant_that_fails_halfway_pays_nothing_and_what_was_owed_is_paid_once() {
        use crate::rewards::{currencies::WEAPON_PARTS, remote};
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let rewards = std::env::var_os("D1_REWARDS");
        std::env::set_var("D1_REWARDS", "1");
        let d = tempdir("grant-halfway");
        let mut s = open(&d.0, &lab_sources());
        s.chr_mut().profile_object = Some(profile_object());
        let owed = serde_json::json!([[format!("c{CHR:x}"), WEAPON_PARTS, 7]]);
        s.set_character_attribute(remote::ATTR_STACKS, owed.clone());
        s.save("an earlier grant").unwrap();
        let before = s.record.clone();
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        TEST_STORE.with(|t| t.set(Some(m)));
        let who = format!("{CHR:#018x}");
        let refused = run_grant(m, &remote::parse(&[&who, "0", "completed", "item=1"]).unwrap());
        TEST_STORE.with(|t| t.set(None));
        match rewards {
            Some(v) => std::env::set_var("D1_REWARDS", v),
            None => std::env::remove_var("D1_REWARDS"),
        }
        assert!(format!("{:#}", refused.unwrap_err()).contains("not in the manifest"), "no such item");
        let mut s = m.lock().unwrap();
        assert_eq!(s.record, before);
        s.save("the next change").unwrap();
        let mut s = open(&d.0, &lab_sources());
        let parts = crate::content::item_index(WEAPON_PARTS).unwrap();
        assert_eq!((s.currency(parts), s.character_attribute(remote::ATTR_STACKS)), (0, Some(&owed)));
        let index = remote::ResponderIndex::from_slots(&s.record.account.slots);
        let next = remote::parse(&[&who, "0", "completed", &format!("stacks={WEAPON_PARTS}:1")]).unwrap();
        s.whole(|s| remote::execute_with(s, &next, &index, 0, true, None)).unwrap();
        assert_eq!((s.currency(parts), s.character_attribute(remote::ATTR_STACKS)), (8, Some(&serde_json::json!([]))));
    }

    /// The whole way of a finished mission while the save can't be written: the client is told, and all of it is written afterwards.
    #[test]
    fn a_mission_finished_while_the_disk_is_full_is_paid_and_saved_later() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let d = tempdir("mission-disk-full");
        let push = d.0.join("profile-push.bin");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        m.lock().unwrap().chr_mut().profile_object = Some(profile_object());
        let tmp = sidecar(m.lock().unwrap().path().unwrap(), "tmp");
        std::fs::create_dir(&tmp).unwrap();
        TEST_STORE.with(|t| t.set(Some(m)));
        let done = run_completed(m, crate::tables::tables().activities[&172].hash, false);
        TEST_STORE.with(|t| t.set(None));
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
        take_loadout_push();
        done.unwrap();
        assert!(push.exists(), "the client hears of it");
        assert!(!open(&d.0, &lab_sources()).completions().contains_key(&172));
        std::fs::remove_dir(&tmp).unwrap();
        save_waiting([m], false);
        let (saved, s) = (open(&d.0, &lab_sources()), m.lock().unwrap());
        assert_eq!(saved.completions().get(&172).map(|c| c.count), Some(1));
        assert_eq!((saved.xp(), saved.chr().profile.as_ref()), (s.xp(), s.chr().profile.as_ref()));
    }

    #[test]
    fn session_events_save_only_what_waits() {
        let d = tempdir("session-events");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        let path = m.lock().unwrap().path().unwrap().to_path_buf();
        let saved = |p: &Path| -> u64 { serde_json::from_slice::<Value>(&std::fs::read(p).unwrap()).unwrap()["revision"].as_u64().unwrap() };
        let r0 = saved(&path);
        assert_eq!(save_event_in(&[m], "signout"), 0, "clean: nothing written");
        for (i, what) in ["signout", "disconnect", "shutdown"].into_iter().enumerate() {
            m.lock().unwrap().mark_dirty("bounty progress");
            assert_eq!(save_event_in(&[m], what), 1);
            assert_eq!(saved(&path), r0 + 1 + i as u64);
            assert!(m.lock().unwrap().record.history.last().unwrap().what.starts_with(what));
            assert_eq!(save_event_in(&[m], what), 0, "not twice in a row");
            assert_eq!(saved(&path), r0 + 1 + i as u64);
        }
    }

    #[test]
    fn session_events_do_nothing_with_the_store_off() {
        // D1_STORE is not set in the test environment: no store, no panic, no file.
        assert!(!enabled());
        save_event("signout");
        save_event("disconnect");
        save_all("shutdown");
    }

    #[test]
    fn the_store_is_off_unless_d1_store_is_1() {
        let vars = |pairs: &'static [(&'static str, &'static str)]| move |k: &str| pairs.iter().find(|(n, _)| *n == k).map(|(_, v)| v.to_string());
        assert_eq!(Config::from_vars(vars(&[])), None);
        assert_eq!(Config::from_vars(vars(&[("D1_STORE", "0"), ("D1_STORE_DIR", "x")])), None);
        let c = Config::from_vars(vars(&[("D1_STORE", "1"), ("D1_STORE_DIR", "F:/store")])).unwrap();
        assert_eq!((c.dir, c.player.as_str(), c.save_every.as_secs(), c.control), (PathBuf::from("F:/store"), "local", 300, None));
        let c = Config::from_vars(vars(&[("D1_STORE", "1"), ("D1_STORE_SAVE_SECS", "30"), ("D1_STORE_PLAYER", "p2"),
                                         ("D1_STORE_CONTROL", "c.txt")])).unwrap();
        assert_eq!((c.player.as_str(), c.save_every.as_secs(), c.control), ("p2", 30, Some(PathBuf::from("c.txt"))));
        assert_eq!(c.dir, default_dir());
        assert!(!default_dir().starts_with(env!("CARGO_MANIFEST_DIR")), "never inside the repository");
    }

    // ── identity ──

    #[test]
    fn a_grant_follows_same_size_edits_and_removal() {
        use crate::rewards::remote::GrantTarget;
        let d = tempdir("filed-grant");
        let other = tempdir("filed-other");
        let a = identity_for(&d.0, "one", Identity::allocated(1)).unwrap();
        let b = identity_for(&other.0, "two", Identity::allocated(2)).unwrap();
        let own = Identity::allocated(0);
        let primary = Mutex::new(Store::in_memory(own, &Sources::default()));
        let store = Mutex::new(Store::in_memory(a, &Sources::default()));
        let open = |id: &Identity| (*id == a).then_some(&store);
        let target = GrantTarget::Key(a.profile);
        let grant = || target_store_in(&target, &primary, own, Some(&d.0), true, &open);
        assert_eq!(grant().unwrap().1, Some(a));
        assert_eq!(filed_player(&other.0, &a), None);
        assert_eq!(grant().unwrap().1, Some(a));

        let path = d.0.join("identities.json");
        let before = std::fs::metadata(&path).unwrap();
        let changed = std::fs::read(other.0.join("identities.json")).unwrap();
        assert_eq!(changed.len() as u64, before.len());
        std::fs::write(&path, changed).unwrap();
        std::fs::File::options().write(true).open(&path).unwrap().set_modified(before.modified().unwrap()).unwrap();
        assert!(grant().is_err());
        assert_eq!(filed_identity(&d.0, a.account, a.character), None);
        assert_eq!(filed_identity(&d.0, b.account, b.profile), Some(b));
        assert_eq!(filed_player(&d.0, &b).as_deref(), Some("two"));
        std::fs::remove_file(path).unwrap();
        assert_eq!(filed_character(&d.0, b.profile), None);
    }

    #[test]
    fn filed_lookups_recover_bad_json_once_but_never_cache_it() {
        let d = tempdir("filed-recovery");
        let path = d.0.join("identities.json");
        let prev = sidecar(&path, "prev");
        let a = identity_for(&d.0, "one", Identity::allocated(1)).unwrap();
        std::fs::rename(&path, &prev).unwrap();
        let b = identity_for(&d.0, "two", Identity::allocated(2)).unwrap();
        assert_eq!(filed_character(&d.0, b.character), Some(b));

        std::fs::write(&path, b"{}").unwrap();
        assert_eq!(filed_character(&d.0, a.character), None, "valid JSON of the wrong shape");
        assert_eq!(std::fs::read(&path).unwrap(), b"{}");
        std::fs::write(&path, b"{").unwrap();
        assert_eq!(filed_character(&d.0, a.character), Some(a), "read .prev");
        assert!(!path.exists(), "the bad file was moved aside");
        assert_eq!(filed_character(&d.0, a.character), None, "missing primary");
        std::fs::write(&path, b"{").unwrap();
        std::fs::write(prev, b"?").unwrap();
        assert_eq!(filed_character(&d.0, a.character), None, "same bad bytes, unreadable .prev");
        assert_eq!(std::fs::read(path).unwrap(), b"{");
    }

    #[test]
    fn filed_lookups_take_the_first_name_but_require_a_unique_bare_key() {
        let d = tempdir("filed-ambiguous");
        let a = Identity::allocated(1);
        let b = Identity { account: a.account, profile: a.character, ..Identity::allocated(2) };
        let c = Identity::allocated(3);
        let players = BTreeMap::from([("z".into(), c), ("c".into(), c), ("b".into(), b), ("a".into(), a)]);
        let ids = Identities { schema: 1, allocated: 4, players, ..Default::default() };
        std::fs::write(d.0.join("identities.json"), serde_json::to_vec(&ids).unwrap()).unwrap();
        assert_eq!(filed_player(&d.0, &c).as_deref(), Some("c"));
        assert_eq!(filed_identity(&d.0, a.account, a.character), Some(a));
        assert_eq!(filed_character(&d.0, c.profile), None, "two names for one identity");
        assert_eq!(filed_character(&d.0, a.character), None, "also another player's profile");
        assert_eq!(filed_character(&d.0, b.character), Some(b));
    }

    #[test]
    fn only_one_bounded_identity_snapshot_survives_its_readers() {
        let d = tempdir("filed-cache");
        let cache = IdentityCache(Mutex::new(None));
        let a = identity_for(&d.0, "one", Identity::allocated(0)).unwrap();
        let first = cache.read(&d.0).unwrap();
        assert!(Arc::ptr_eq(&first, &cache.read(&d.0).unwrap()));
        let old = Arc::downgrade(&first);
        std::thread::scope(|s| {
            s.spawn(|| {
                let b = identity_for(&d.0, "two", a).unwrap();
                assert_eq!(cache.read(&d.0).unwrap().players["two"], b);
            });
            assert_eq!(cache.read(&d.0).unwrap().players["one"], a);
        });
        assert_eq!(first.players.len(), 1, "a reader keeps its original view");
        assert_eq!(cache.read(&d.0).unwrap().players.len(), 2);
        drop(first);
        assert!(old.upgrade().is_none());

        let path = d.0.join("identities.json");
        let mut bytes = std::fs::read(&path).unwrap();
        bytes.resize(MAX_CACHED_IDENTITY_BYTES + 1, b' ');
        std::fs::write(path, bytes).unwrap();
        let large = cache.read(&d.0).unwrap();
        assert_eq!(large.players["one"], a);
        assert_eq!(Arc::strong_count(&large), 1, "oversized files are read without retention");
    }

    /// Stream O3: each player has its own push files beside the knob's, and a record is opened
    /// only for a player `identities.json` files under that exact identity.
    #[test]
    fn each_player_has_its_own_push_files_and_record() {
        let base = Path::new("run").join("profile-push.bin");
        assert_eq!(player_file(&base, None), base, "the responder's own player: the knob's file");
        assert_eq!(player_file(&base, Some(0xD101_0000_0000_1001)), Path::new("run").join("profile-push-d101000000001001.bin"));
        assert_eq!(player_file(&base, Some(1)).with_extension("item"), Path::new("run").join("profile-push-0000000000000001.item"));
        let d = tempdir("o3-filed");
        let first = Identity::from_env();
        identity_for(&d.0, "local", first).unwrap();
        let b = identity_for(&d.0, "friend", first).unwrap();
        assert_eq!(filed_player(&d.0, &b).as_deref(), Some("friend"));
        assert_eq!(filed_identity(&d.0, b.account, b.character), Some(b));
        assert_eq!(filed_identity(&d.0, first.account, b.character), None, "account and character must both match");
        assert_eq!(filed_character(&d.0, b.character), Some(b));
        assert_eq!(filed_player(&d.0, &Identity { profile: 1, ..b }), None, "the whole identity");
        let m = open_other(&d.0, &b).expect("a filed player's record opens");
        assert_eq!(m.lock().unwrap().record.player, "friend");
        assert!(std::ptr::eq(m, open_other(&d.0, &b).unwrap()), "opened once");
        assert!(open_other(&d.0, &Identity::allocated(77)).is_none(), "never for an unfiled identity");
        // "Reset my Guardian" while the record is cached: the next use loads a new one, nothing to save first.
        m.lock().unwrap().chr_mut().created = true;
        m.lock().unwrap().save("created").unwrap();
        d1_status::reset::write(&d1_status::reset::marker(&d.0, "friend"), 1000).unwrap();
        let again = open_other(&d.0, &b).unwrap();
        assert!(std::ptr::eq(m, again) && !again.lock().unwrap().any_created());
        let _ = std::fs::remove_dir_all(d.0.parent().unwrap().join(".reset").join(d.0.file_name().unwrap()));
    }

    #[test]
    fn identities_are_stable_and_never_reused() {
        let d = tempdir("ids");
        let first = Identity { account: ACCT, character: CHR, profile: PROF };
        let a = identity_for(&d.0, "local", first).unwrap();
        assert_eq!(a, first, "the first player keeps the knobs' ids");
        let b = identity_for(&d.0, "guardian2", first).unwrap();
        assert_eq!(b, Identity::allocated(1));
        assert_eq!((b.account, b.character, b.profile), (0xD101_0000_0000_1001, 0xD101_0000_0000_1101, 0xD101_0000_0000_1201));
        assert_eq!(identity_for(&d.0, "local", Identity::allocated(9)).unwrap(), a, "a known player keeps theirs");
        assert_eq!(identity_for(&d.0, "guardian2", first).unwrap(), b);
        assert_eq!(identity_for(&d.0, "guardian3", first).unwrap(), Identity::allocated(2));
        assert!(identity_for(&d.0, "", first).is_err());
        // Each identity opens its own record.
        let s = Store::open_player(&d.0, "guardian2", first, &Sources::default()).unwrap();
        assert_eq!((s.identity(), s.player()), (b, "guardian2"));
        assert!(Store::file_for(&d.0, b.account).exists());
        drop(s);
        let s = Store::open_player(&d.0, "guardian2", first, &Sources::default()).unwrap();
        assert_eq!(s.identity(), b);
    }

    // ── D1_STORE_IMPORT ──

    /// Synthetic: the old ids (plain big-endian bits at a 3-bit offset, and little-endian in an object image) in each payload.
    fn packed(ids: [u64; 3]) -> Vec<u8> {
        let mut b = vec![0xA5u8];
        for id in ids {
            b.extend(((0b101u128 << 125) | (u128::from(id) << 61)).to_be_bytes());
        }
        b
    }
    fn image(ids: [u64; 3]) -> Vec<u8> {
        let mut b = vec![7u8, 8, 9];
        ids.iter().for_each(|id| b.extend(id.to_le_bytes()));
        b
    }
    fn has(hay: &[u8], id: u64) -> bool {
        let mut w = 0u64;
        (0..hay.len() * 8).any(|bit| {
            w = w << 1 | u64::from(hay[bit / 8] >> (7 - bit % 8) & 1);
            bit >= 63 && w == id
        }) || hay.windows(8).any(|x| x == id.to_le_bytes())
    }

    /// Error porcupine: a reward for a full bucket stayed the raw struct, and the client dropped the next sign-on.
    #[test]
    fn a_raw_item_is_encoded_and_nothing_else_is_touched() {
        let raw = |soid: u64| {
            let mut e = vec![0u8; crate::rewards::item_instance::ELEMENT_BYTES];
            e[..8].copy_from_slice(&soid.to_le_bytes());
            e
        };
        let d = tempdir("raw-item");
        let mut s = Store::open(&d.0, ACCT, CHR, PROF, &Sources::default()).unwrap();
        s.put_item(1, &raw(1));
        s.put_item(2, &[0xE8; 171]);
        s.put_item(3, &raw(4)); // as long, but not this item's struct
        assert_eq!(s.encode_raw_items(|_| anyhow::bail!("no codec")), 0);
        assert_eq!(s.chr().items[0].element, raw(1), "kept when it cannot be encoded");
        assert_eq!(s.encode_raw_items(|e| Ok(e[..171].to_vec())), 1);
        assert_eq!(s.chr().items.iter().map(|i| i.element.len()).collect::<Vec<_>>(), [171, 171, 184]);
        assert_eq!(s.encode_raw_items(|_| panic!("nothing left to encode")), 0);
    }

    #[test]
    fn a_player_starts_from_a_copy_of_their_guardian() {
        let old = [ACCT, CHR, PROF];
        let src = tempdir("imp-src");
        let mut s = Store::open(&src.0, ACCT, CHR, PROF, &Sources::default()).unwrap();
        {
            let c = s.chr_mut();
            c.profile = Some(packed(old));
            c.profile_object = Some(image(old));
            c.character = Some(packed(old));
            c.items = vec![Item { soid: 0xD100_0000_0000_0301, element: image(old), attributes: BTreeMap::new() }];
            c.roster = vec![Card { name: "f0t1-a".into(), payload: image(old) }];
            c.progress.insert("vanguard".into(), 7);
            c.played = true;
        }
        s.record.account.payload = Some(packed(old));
        s.save("synthetic").unwrap();
        drop(s);
        let before = std::fs::read(Store::file_for(&src.0, ACCT)).unwrap();
        let files = || { let mut v: Vec<_> = std::fs::read_dir(&src.0).unwrap().map(|e| e.unwrap().file_name()).collect(); v.sort(); v };
        let listing = files();

        let dst = tempdir("imp-dst");
        let first = Identity { account: ACCT, character: CHR, profile: PROF };
        identity_for(&dst.0, "local", first).unwrap();
        let id = identity_for(&dst.0, "friend", first).unwrap();
        let tsv = dst.0.join("import.tsv");
        std::fs::write(&tsv, format!("# players\n\nother\t{0}\nfriend\t{0}\n", src.0.display())).unwrap();
        let open = |tsv: Option<&Path>| Store::open_importing(&dst.0, id.account, id.character, id.profile, &Sources::default(), tsv).unwrap();
        let s = open(Some(&tsv));
        let c = s.chr();
        assert_eq!((s.record.account_soid, s.record.player.as_str(), c.profile_soid), (id.account, "friend", id.profile));
        assert_eq!(s.record.characters.keys().collect::<Vec<_>>(), [&soid_key(id.character)]);
        let swaps = [(ACCT, id.account), (CHR, id.character), (PROF, id.profile)];
        assert_eq!(c.profile, Some(swap_ids(packed(old), &swaps)));
        assert_eq!(c.profile_object, Some(image([id.account, id.character, id.profile])));
        assert_eq!(c.items[0].element, image([id.account, id.character, id.profile]));
        assert_eq!(c.roster[0].payload, image([id.account, id.character, id.profile]));
        for p in [c.profile.as_ref(), c.character.as_ref(), s.record.account.payload.as_ref()].into_iter().flatten() {
            assert!([ACCT, CHR, PROF].iter().all(|o| !has(p, *o)), "an old id is left in a packed payload");
            assert!([id.account, id.character, id.profile].iter().all(|n| has(p, *n)));
        }
        assert_eq!((c.items[0].soid, c.progress.get("vanguard"), c.played), (0xD100_0000_0000_0301, Some(&7), true));
        assert_eq!(std::fs::read(Store::file_for(&src.0, ACCT)).unwrap(), before, "the source is untouched");
        assert_eq!(files(), listing, "nothing else is written there");
        drop(s);
        // A second open reads the saved file: no import (the source may even be gone).
        std::fs::remove_dir_all(&src.0).unwrap();
        assert_eq!(open(Some(&tsv)).chr().progress.get("vanguard"), Some(&7));
    }

    /// #1871: every Guardian of the account comes along, each at its own place, and the one who played last plays.
    #[test]
    fn a_player_starts_with_every_guardian_they_have() {
        let old = [ACCT, CHR, PROF];
        let src = tempdir("imp-three");
        let mut s = Store::open(&src.0, ACCT, CHR, PROF, &Sources::default()).unwrap();
        s.chr_mut().created = true;
        s.chr_mut().progress.insert("vanguard".into(), 1);
        let first = s.chr().clone();
        for (n, played) in [(1u64, true), (2, false)] {
            let mut c = first.clone();
            c.created = played;
            c.attributes.insert(ATTR_MADE.to_string(), n.into());
            c.progress = BTreeMap::from([("vanguard".to_string(), 1 + n)]);
            if !played {
                c.progress.clear();
            }
            c.items = vec![Item { soid: 0xD100_0000_0000_0301 + n, element: image(old), attributes: BTreeMap::new() }];
            s.record.characters.insert(soid_key(CHR + GUARDIAN_STEP * n), c);
        }
        s.record.playing = Some(CHR + GUARDIAN_STEP);
        s.save("synthetic").unwrap();
        drop(s);

        let dst = tempdir("imp-three-dst");
        let host = Identity { account: ACCT, character: CHR, profile: PROF };
        identity_for(&dst.0, "together-host", host).unwrap();
        let id = identity_for(&dst.0, "friend", host).unwrap();
        let tsv = dst.0.join("import.tsv");
        std::fs::write(&tsv, format!("friend\t{}\n", src.0.display())).unwrap();
        let mut s = Store::open_importing(&dst.0, id.account, id.character, id.profile, &Sources::default(), Some(&tsv)).unwrap();
        assert_eq!(s.guardians(), [id.character, id.character + GUARDIAN_STEP], "a place nobody made a Guardian in stays free");
        assert_eq!((s.identity(), s.character_soid()), (id, id.character + GUARDIAN_STEP));
        assert_eq!((s.chr().progress["vanguard"], s.chr().profile_soid), (2, id.profile));
        assert_eq!(s.chr().items[0].element, image([id.account, id.character, id.profile]));
        s.choose(id.character).unwrap();
        assert_eq!(s.chr().progress["vanguard"], 1);
    }

    /// The other server stopped while a Guardian was being made: the vault is with that one, and comes along without it.
    #[test]
    fn an_import_from_a_server_that_stopped_in_a_creation_has_the_vault() {
        let src = tempdir("imp-cut-off");
        let vaulted = 0xD100_0000_0002_0011u64;
        let mut s = two_guardians(&src.0, &[vaulted]);
        s.remove_guardian(CHR, &lab_sources()).unwrap();
        s.begin_created(&lab_sources());
        s.record.playing = Some(CHR3);
        let unfinished = s.record.characters.remove(&soid_key(s.character)).unwrap();
        s.record.characters.insert(soid_key(CHR3), unfinished);
        std::fs::write(s.path().unwrap(), serde_json::to_vec(&s.record).unwrap()).unwrap();
        let dst = tempdir("imp-cut-off-dst");
        let host = Identity { account: ACCT, character: CHR, profile: PROF };
        identity_for(&dst.0, "together-host", host).unwrap();
        let id = identity_for(&dst.0, "friend", host).unwrap();
        let tsv = dst.0.join("import.tsv");
        std::fs::write(&tsv, format!("friend\t{}\n", src.0.display())).unwrap();
        let s = Store::open_importing(&dst.0, id.account, id.character, id.profile, &Sources::default(), Some(&tsv)).unwrap();
        assert_eq!((s.guardians(), s.character_soid()), (vec![id.character], id.character));
        assert_eq!((holds(&s, id.character, vaulted), holds(&s, id.character, OWN2)), (1, 1));
    }

    #[test]
    fn without_an_import_the_player_is_seeded_from_the_fixtures() {
        let dst = tempdir("imp-none");
        let first = Identity { account: ACCT, character: CHR, profile: PROF };
        identity_for(&dst.0, "local", first).unwrap();
        let id = identity_for(&dst.0, "friend", first).unwrap();
        let tsv = dst.0.join("import.tsv");
        std::fs::write(&tsv, format!("friend\t{}\n", dst.0.join("missing").display())).unwrap();
        for (n, t) in [("unset", None), ("missing folder", Some(tsv.as_path())), ("no tsv", Some(Path::new("nope.tsv")))] {
            let _ = std::fs::remove_file(Store::file_for(&dst.0, id.account));
            let s = Store::open_importing(&dst.0, id.account, id.character, id.profile, &Sources::default(), t).unwrap();
            assert_eq!((s.identity(), s.chr().played, s.chr().progress.len()), (id, false, 0), "{n}");
        }
    }

    // ── the trait ──

    /// What the other streams do through [`PlayerStore`], on the in-memory store.
    fn exercise(st: &mut dyn PlayerStore) {
        // I: inventory, currencies, refunds, bounties.
        let soid = st.mint_item_soid();
        assert_eq!(soid, FIRST_ITEM_SOID);
        assert_eq!(st.mint_item_soid(), FIRST_ITEM_SOID + 1);
        st.put_item(soid, b"gjallarhorn");
        assert!(st.items().iter().any(|i| i.soid == soid));
        assert!(st.remove_item(soid) && !st.remove_item(soid));
        assert_eq!(st.currency(869), 25_000);
        assert_eq!(st.adjust_currency(869, -570).unwrap(), 24_430);
        assert!(st.adjust_currency(869, -100_000).is_err(), "no debt");
        assert!(st.adjust_currency(1, 5).is_err(), "no slot holds it");
        assert_eq!(st.refund_window(3917130357, None), Some(900));
        assert_eq!(st.refund_window(1990950, None), None);
        st.push_refund(Refund { vendor: 12, sale: 0, item: 4604, instance: 0x77, costs: vec![(873, 1000)], bought: 100, expires: 1000 });
        assert!(st.take_refund(0x77, 1000).is_none(), "expired");
        assert_eq!(st.take_refund(0x77, 999).unwrap().costs, vec![(873, 1000)]);
        assert!(st.refunds().is_empty());
        st.put_bounty(Bounty { item_hash: 2874376956, objectives: vec![1], completed: false, acquired: 5 });
        assert_eq!(st.bounties()[&2874376956].objectives, vec![1]);
        assert!(st.remove_bounty(2874376956).is_some());
        // M: XP, reputation, Light, Grimoire, completions, unlocks.
        assert!(st.add_xp(10).is_err(), "no decoded profile yet");
        assert!(st.add_reputation("faction_pvp", 2000).contains("rank 0 -> 1"));
        assert_eq!(st.reputation("faction_pvp"), Some((2000, 1)));
        st.set_light(Some(400));
        assert_eq!(st.light(), Some(400));
        assert!(st.add_grimoire_card(700_100, 40) && st.add_grimoire_card(700_200, 10) && !st.add_grimoire_card(700_100, 40));
        assert_eq!(st.grimoire_score(), 50);
        assert!(st.completions().is_empty());
        st.change_unlock_flags(&[2838], &[]).unwrap();
        assert!(st.unlock_flags().unwrap().contains(&2838));
        // J: checkpoints.
        st.set_checkpoint(164, "the wall");
        assert_eq!(st.checkpoint(164).unwrap().step, "the wall");
        assert!(st.clear_checkpoint(164) && st.checkpoint(164).is_none());
        // H: identity.
        assert_eq!(st.identity(), Identity { account: ACCT, character: CHR, profile: PROF });
        st.mark_dirty("exercised");
        st.save_now("exercised").unwrap();
    }

    #[test]
    fn the_trait_works_in_memory_and_on_disk() {
        let id = Identity { account: ACCT, character: CHR, profile: PROF };
        let mut m = Store::in_memory(id, &lab_sources());
        exercise(&mut m);
        assert_eq!(m.path(), None);
        let d = tempdir("trait");
        let mut s = open(&d.0, &lab_sources());
        exercise(&mut s);
        drop(s);
        let s = open(&d.0, &Sources::default());
        assert_eq!((s.currency(869), s.grimoire_score(), s.light()), (24_430, 50, Some(400)), "what the streams wrote persists");
        assert_eq!(s.record.account.next_item_soid, Some(FIRST_ITEM_SOID + 2));
    }

    /// XP through the trait edits the decoded profile and marks it for re-encoding.
    #[test]
    fn xp_through_the_trait_follows_the_curve() {
        let id = Identity { account: ACCT, character: CHR, profile: PROF };
        let mut s = Store::in_memory(id, &Sources::default());
        s.chr_mut().profile_object = Some(profile_object());
        let g = s.add_xp(346_000).unwrap();
        assert_eq!((g.level_before, g.level_after, g.prestige_after), (1, 40, 0), "level 40 = 346,000 XP");
        let g = s.add_xp(25_000).unwrap();
        assert_eq!((g.level_xp, g.prestige_xp, g.prestige_after), (346_000, 25_000, 1));
        assert_eq!(s.xp(), Some(371_000));
        assert!(s.chr().profile_stale);
        assert_eq!(s.chr().summary.as_ref().unwrap().level, 40);
        assert!(s.set_profile(b"re-encoded", "store"));
        assert!(!s.chr().profile_stale, "a new payload is the profile again");
    }

    /// Integration review, finding 6: a scripted completion also runs the store's completion;
    /// an open-world grant, an incomplete run and an unknown hash do not.
    #[test]
    fn a_scripted_completed_grant_names_its_store_completion() {
        use crate::rewards::remote::{GrantCommand, GrantOutcome, GrantTarget};
        let g = |hash: u32, outcome, source: &str| GrantCommand {
            target: GrantTarget::Key(1), activity_hash: hash, outcome, page: None, engrams: false, seed: None, source: Some(source.into()), reputation: Vec::new(), xp: 0, item: None,
        };
        assert_eq!(completion_index(&g(0x6E0D_AE89, GrantOutcome::Completed, "script")), Some(164), "A Guardian Rises");
        assert_eq!(completion_index(&g(0x6E0D_AE89, GrantOutcome::Incomplete, "script")), None);
        assert_eq!(completion_index(&g(0x6E0D_AE89, GrantOutcome::Completed, "event:12:gold")), None);
        assert_eq!(completion_index(&g(0xDEAD_BEEF, GrantOutcome::Completed, "script")), None);
    }

    /// Run fg2j: a completion is this run's when it comes at or after the activity's start; the
    /// stand-in's completion aside never moves field [6]; the seed completes 164 aside, once.
    #[test]
    fn a_guardian_past_a_mission_gets_the_cutscene_after_it_once() {
        let missing = |done: &[u16]| cutscenes_unrecorded(&done.iter().map(|&a| (a, ())).collect::<BTreeMap<_, _>>());
        assert!(missing(&[]).is_empty(), "a new Guardian plays the mission first");
        assert_eq!(missing(&[164, 166]), [165]);
        assert!(missing(&[164, 165]).is_empty());
        assert_eq!(missing(&[164, 165, 193]), [195], "Mars");
        assert_eq!(missing(&[194, 204]), [195, 206], "the Heroic one counts too");
    }

    /// #2039: also for a player beside the responder's own, which on a shared server is everybody.
    #[test]
    fn another_player_past_the_first_mission_gets_the_tower_arrival() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if d1_rsat::schemas().is_err() {
            eprintln!("SKIP: the selected executable is absent; set D1_EBOOT to an owned image");
            return;
        }
        let d = tempdir("arrival-other");
        let id = Identity { account: 0xD101_0000_0AAA_0002, character: 0xD101_0000_0AAA_0102, profile: 0xD101_0000_0AAA_0202 };
        let id = identity_for(&d.0, "friend", id).unwrap();
        let mut s = Store::open(&d.0, id.account, id.character, id.profile, &lab_sources()).unwrap();
        s.chr_mut().completions.clear();
        seed_completion(&mut s, 164).unwrap();
        std::env::set_var("D1_COMPLETION_FROM_TABLE", "1");
        seed_completion(&mut s, 193).unwrap();
        assert_eq!(cutscenes_unrecorded(&s.chr().completions), [165, 195]);
        drop(s);
        let m = open_other(&d.0, &id).expect("a filed player's record opens");
        assert_eq!(m.lock().unwrap().chr().completions.keys().copied().collect::<Vec<_>>(), [164, 165, 193, 195]);
        let saved = Store::open(&d.0, id.account, id.character, id.profile, &lab_sources()).unwrap();
        assert!(cutscenes_unrecorded(&saved.chr().completions).is_empty(), "kept");
        std::env::remove_var("D1_COMPLETION_FROM_TABLE");
        let subs = crate::progression::completion_subs(saved.chr().profile_object.as_deref().expect("decoded"));
        assert_eq!(subs.get(&70), Some(&2), "A Key Awaits is done in the profile the Director reads");
    }

    /// The Black Spindle of Lost to Light comes at 290 Light, and one given at the item template's level 40
    /// (Light 200), or at 280, is raised as its player signs on. One that was infused stays as it is.
    #[test]
    fn the_black_spindle_comes_at_290_and_a_weaker_one_is_raised() {
        use crate::investment::snapshot::element as el;
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if d1_rsat::schemas().is_err() {
            eprintln!("SKIP: the selected executable is absent; set D1_EBOOT to an owned image");
            return;
        }
        let knobs = ["D1_VENDOR_ITEM_TEMPLATE", "D1_DROP_LIGHT"].map(|k| (k, std::env::var_os(k)));
        std::env::set_var(knobs[0].0, concat!(env!("CARGO_MANIFEST_DIR"), "/../../../fixtures/56578/vendor/vendor-item-template.obj"));
        std::env::set_var(knobs[1].0, "1");
        let spindle = crate::content::item_index(3_227_022_822).unwrap();
        let least = crate::rewards::mission_items::given_light(spindle);
        let oracle = crate::vendor::oracle_path();
        let d = tempdir("spindle");
        let id = Identity { account: 0xD101_0000_0AAA_0004, character: 0xD101_0000_0AAA_0104, profile: 0xD101_0000_0AAA_0204 };
        let id = identity_for(&d.0, "ketch", id).unwrap();
        let mut s = Store::open(&d.0, id.account, id.character, id.profile, &lab_sources()).unwrap();
        s.chr_mut().profile_object = Some(profile_object());
        s.chr_mut().attributes.insert(crate::rewards::mission_items::ATTR_EARNED.to_string(), serde_json::json!([239]));
        let held = |s: &Store| s.chr().items.iter().find_map(|i| {
            let e = crate::vendor::decode_object(&oracle, "0x80801732", &i.element, "spindle-test").ok()?;
            (el::u16_at(&e, el::CONTENT) == spindle).then_some((i.soid, e))
        }).expect("the Black Spindle is held");
        let light = |e: &[u8]| crate::content::level_primary(el::i32_at(e, el::LEVEL)).unwrap();
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        TEST_STORE.with(|t| t.set(Some(m)));
        let given = crate::vendor::give_mission_items_now();
        TEST_STORE.with(|t| t.set(None));
        assert!(!given.unwrap(), "nothing waits");
        let mut s = m.lock().unwrap();
        let (soid, element) = held(&s);
        assert!(least == 290 && (290..=295).contains(&light(&element)), "{} of {least}", light(&element));

        let high = crate::content::level_for_drop_light(least + 50).unwrap();
        for (level, want) in [(40, light(&element)), (crate::content::level_for_drop_light(280).unwrap(), light(&element)), (high, crate::content::level_primary(high).unwrap())] {
            let mut e = element.clone();
            el::set_i32(&mut e, el::LEVEL, level);
            let wire = crate::vendor::encode(&oracle, "0x80801732", &e, "spindle-test").unwrap().0;
            s.put_item(soid, &wire);
            s.match_items_to_profile_at_signon(
                |p| crate::vendor::decode_object(&oracle, "0x80801743", p, "spindle-test"),
                |e| crate::vendor::decode_object(&oracle, "0x80801732", e, "spindle-test"),
                |o| Ok(crate::vendor::encode(&oracle, "0x80801732", o, "spindle-test")?.0),
                None,
            );
            assert_eq!(light(&held(&s).1), want, "item level {level}");
        }
        for (k, was) in knobs {
            match was {
                Some(v) => std::env::set_var(k, v),
                None => std::env::remove_var(k),
            }
        }
    }

    /// A listed item without its element empties the client's Director. The Sparrow of The Warmind comes with its own, and a
    /// player beside the responder's own whose record lacks it gets it at the next sign-on.
    #[test]
    fn the_first_sparrow_has_its_element_and_a_record_without_it_is_repaired() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if d1_rsat::schemas().is_err() {
            eprintln!("SKIP: the selected executable is absent; set D1_EBOOT to an owned image");
            return;
        }
        let was = std::env::var_os("D1_VENDOR_ITEM_TEMPLATE");
        std::env::set_var("D1_VENDOR_ITEM_TEMPLATE", concat!(env!("CARGO_MANIFEST_DIR"), "/../../../fixtures/56578/vendor/vendor-item-template.obj"));
        let sparrow = crate::content::item_index(1_614_459_137).unwrap();
        let oracle = crate::vendor::oracle_path();
        let named = |s: &Store| {
            let object = s.chr().profile_object.clone().unwrap();
            let at = (0..layout::ITEM_SLOT_COUNT).map(|i| layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * i)
                .find(|at| object[*at..at + 2] == sparrow.to_le_bytes()).expect("the Sparrow is listed");
            let soid = u64::from_le_bytes(object[at + 8..at + 16].try_into().unwrap());
            let element = s.chr().items.iter().find(|i| i.soid == soid).map(|i| crate::vendor::decode_object(&oracle, "0x80801732", &i.element, "sparrow-test").unwrap());
            (soid, element.map(|e| (u64::from_le_bytes(e[..8].try_into().unwrap()), u16::from_le_bytes([e[ITEM_CONTENT], e[ITEM_CONTENT + 1]]))))
        };
        let d = tempdir("sparrow");
        let id = Identity { account: 0xD101_0000_0AAA_0003, character: 0xD101_0000_0AAA_0103, profile: 0xD101_0000_0AAA_0203 };
        let id = identity_for(&d.0, "rider", id).unwrap();
        let mut s = Store::open(&d.0, id.account, id.character, id.profile, &lab_sources()).unwrap();
        s.chr_mut().profile_object = Some(profile_object());
        s.record_completion(170, 0, 25, 1);
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        TEST_STORE.with(|t| t.set(Some(m)));
        let given = crate::vendor::give_mission_items_now();
        TEST_STORE.with(|t| t.set(None));
        assert!(!given.unwrap(), "nothing waits");
        let mut s = m.lock().unwrap();
        let (soid, element) = named(&s);
        assert_eq!(element, Some((soid, sparrow)));

        s.chr_mut().items.retain(|i| i.soid != soid);
        s.save("as update 23 left it").unwrap();
        assert_eq!(named(&s).1, None);
        let other = open_other(&d.0, &id).expect("a filed player's record opens");
        assert_eq!(named(&other.lock().unwrap()), (soid, Some((soid, sparrow))));
        match was {
            Some(v) => std::env::set_var("D1_VENDOR_ITEM_TEMPLATE", v),
            None => std::env::remove_var("D1_VENDOR_ITEM_TEMPLATE"),
        }
    }

    #[test]
    fn completions_are_per_activity_and_per_run() {
        let mut s = Store::in_memory(Identity::from_env(), &Sources::default());
        let mut obj = vec![0u8; progression::layout::OBJECT_BYTES];
        // The join: field [6] names 165, completed 0.
        edit_profile(&mut obj, &Command::Activity(165), &s).unwrap();
        s.chr_mut().profile = Some(vec![1]);
        s.adopt_object(&[1], obj.clone()).unwrap();
        s.save("step 1").unwrap();
        assert!(s.chr().started.contains_key(&165));
        assert!(!s.completed_this_run(165));
        // activity_complete: 165 completed.
        edit_profile(&mut obj, &Command::Complete(165), &s).unwrap();
        s.chr_mut().profile = Some(vec![2]);
        s.adopt_object(&[2], obj.clone()).unwrap();
        s.save("step 2").unwrap();
        assert!(s.completed_this_run(165));
        // The stand-in: 164 aside; field [6] stays 165 completed, so 165 stays this run's.
        let w = apply_seed_completion(&mut s, &mut obj, 164).unwrap();
        s.save("aside").unwrap();
        assert!(w.contains("aside"), "{w}");
        assert_eq!(progression::activity_record(&obj), Some((165, true)), "field [6] never moves to 164");
        assert!(s.completed_this_run(164) && s.completed_this_run(165), "both recorded, neither to repeat");
        assert_eq!(s.chr().completions[&165].count, 1);
        assert_eq!(s.chr().completions[&164].count, 1);
        // A later run of 165 starts again, and its completion is due again.
        edit_profile(&mut obj, &Command::Activity(165), &s).unwrap();
        s.chr_mut().profile = Some(vec![3]);
        s.adopt_object(&[3], obj.clone()).unwrap();
        s.save("step 3").unwrap();
        assert!(!s.completed_this_run(165), "a new run");
        // The end of a cinematic: field [6] = ffff, no current activity.
        edit_profile(&mut obj, &Command::ClearActivity, &s).unwrap();
        assert_eq!(progression::activity_record(&obj), None);
        assert_eq!(seed_completed_from(Some("164, 165,x")), vec![164, 165]);
        assert!(seed_completed_from(None).is_empty());
    }

    /// `D1_ACTIVITY_GLIMMER` (#1229): a Prison of Elders completion pays once per run, up to the cap, only with
    /// the knob on; a story mission and the commands that restore a completion pay nothing.
    #[test]
    fn completion_glimmer_is_paid_once_per_run() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let mut s = Store::in_memory(Identity::from_env(), &Sources::default());
        s.record.account.slots.insert(308, (GLIMMER_CONTENT, 100));
        let mut obj = vec![0u8; progression::layout::OBJECT_BYTES];
        let mut n = 0u8;
        let mut run = |s: &mut Store, cmd: Command| {
            edit_profile(&mut obj, &cmd, s).unwrap();
            n += 1;
            let paid = adopt_edit(s, &cmd, &[n], obj.clone()).unwrap().1;
            s.save("step").unwrap(); // a new revision, so a restart is later than the completion
            paid
        };
        std::env::set_var("D1_ACTIVITY_GLIMMER", "");
        run(&mut s, Command::Activity(27));
        assert_eq!(run(&mut s, Command::Complete(27)), None, "empty is off");
        assert_eq!(s.currency(GLIMMER_CONTENT), 100);
        std::env::set_var("D1_ACTIVITY_GLIMMER", "1");
        run(&mut s, Command::Activity(27));
        assert_eq!(run(&mut s, Command::Complete(27)), Some(1_000));
        assert_eq!(run(&mut s, Command::Complete(27)), None, "once per run");
        run(&mut s, Command::Activity(27));
        assert_eq!(run(&mut s, Command::Complete(27)), None, "a join before the rewards does not make a new run");
        assert_eq!(run(&mut s, Command::CompleteAside(38)), None);
        assert_eq!(s.currency(GLIMMER_CONTENT), 1_100);
        run(&mut s, Command::Activity(168));
        assert_eq!(run(&mut s, Command::Complete(168)), None, "a story mission");
        s.record.account.slots.insert(308, (GLIMMER_CONTENT, 24_500));
        run(&mut s, Command::Activity(28));
        let paid = run(&mut s, Command::Complete(28));
        assert_eq!((paid, s.currency(GLIMMER_CONTENT)), (Some(1_000), 25_000), "the cap holds");
        s.record.account.slots.clear();
        run(&mut s, Command::Activity(29));
        let paid = run(&mut s, Command::Complete(29));
        std::env::remove_var("D1_ACTIVITY_GLIMMER");
        assert_eq!((paid, s.currency(GLIMMER_CONTENT)), (Some(1_000), 1_000), "a Guardian who never held any");
    }

    /// Issue 1444, per kind of ClearXp: the XP-first push (the completed profile with the
    /// completion's markers out) carries what one completion pays, and the completed push adds
    /// nothing more — the total is main's, for every kind.
    fn xp_first_push_pays_what_main_pays(xp: progression::ClearXp, activity: u16, subs: &[(u16, u8)], again: bool, label: &str) {
        let curves = Curves::load();
        let mut pre = vec![0u8; layout::OBJECT_BYTES];
        progression::start_activity(&mut pre, activity).unwrap();
        if again {
            // the activity's own completion flag already at 2: the clear is a repeat
            let (_, kind, sub) = crate::tables::tables().activities.get(&activity).and_then(|a| a.completion).expect("a completion sub");
            assert_eq!(kind, 3, "{label}");
            pre[layout::COMPLETIONS + sub as usize] = 2;
        }
        let reward = progression::Reward { subs: subs.to_vec(), xp: Some(xp), ..Default::default() };
        let before = progression::total_xp(&pre, &curves);
        // main: one completion, one push
        let mut main = pre.clone();
        let (_, main_grant) = progression::complete_activity(&mut main, &curves, activity, Some(&reward), Some(0), 0).unwrap();
        let main_paid = progression::total_xp(&main, &curves) - before;
        // the fix: the same one completion, and the XP-first push derived from its profile
        let mut done = pre.clone();
        let (_, done_grant) = progression::complete_activity(&mut done, &curves, activity, Some(&reward), Some(0), 0).unwrap();
        let mid = xp_first_profile(&done, &pre, Some(&reward), activity);
        assert_eq!(progression::total_xp(&mid, &curves) - before, main_paid, "{label}: the first push carries what main pays");
        assert_eq!(progression::total_xp(&done, &curves) - before, main_paid, "{label}: the completed push adds nothing more");
        assert_eq!(mid[layout::ACTIVITY_COMPLETED], 0, "{label}: the activity is still running in the first push");
        assert_eq!(done[layout::ACTIVITY_COMPLETED], 1, "{label}");
        for &(sub, value) in subs {
            assert_eq!(mid[layout::COMPLETIONS + sub as usize], pre[layout::COMPLETIONS + sub as usize], "{label}: sub {sub} out of the first push");
            assert_eq!(done[layout::COMPLETIONS + sub as usize], value, "{label}: sub {sub} set by the completion");
        }
        assert_eq!(done_grant.is_some(), main_grant.is_some(), "{label}");
    }

    #[test]
    fn the_xp_first_push_pays_what_main_pays_in_all() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        xp_first_push_pays_what_main_pays(progression::ClearXp::InAll(900), 164, &[(40, 2), (673, 1)], false, "InAll");
    }

    #[test]
    fn the_xp_first_push_pays_what_main_pays_full() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        xp_first_push_pays_what_main_pays(progression::ClearXp::Full(2_400), 27, &[(145, 2)], false, "Full");
    }

    #[test]
    fn the_xp_first_push_pays_what_main_pays_cut() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        xp_first_push_pays_what_main_pays(progression::ClearXp::Cut(2_000), 174, &[(56, 2)], false, "Cut");
    }

    #[test]
    fn the_xp_first_push_pays_what_main_pays_first_time() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        xp_first_push_pays_what_main_pays(progression::ClearXp::First(1_800, 500), 166, &[(42, 2)], false, "First first time");
    }

    #[test]
    fn the_xp_first_push_pays_what_main_pays_first_again() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        xp_first_push_pays_what_main_pays(progression::ClearXp::First(1_800, 500), 166, &[(42, 2)], true, "First again");
    }

    /// Run fg2h: the activity host's `completed TARGET HASH` line (the scripts' activity_complete)
    /// parses, names its player as the grant does, and maps the reveal's hash to 165.
    #[test]
    fn a_completed_line_names_its_player_and_activity() {
        const FG2G: &str = "e0d55e272f90000098ac2c43570fceb201000000000000d101020000000000d1f7bd728e56f51b90";
        let Command::Completed(target, hash, false) = parse_command(&format!("completed id:{FG2G} 0x6eaf0959")).unwrap() else { panic!() };
        assert_eq!(hash, 0x6EAF_0959);
        assert_eq!(target.character(), Some(0xD100_0000_0000_0201), "the profile SOID, matched by named_by");
        assert_eq!(activity_index_of(hash), Some(165));
        assert!(matches!(parse_command("completed 0xd100000000000101 0x6eaf0959").unwrap(), Command::Completed(_, 0x6EAF_0959, false)));
        assert!(matches!(parse_command("completed 0xd100000000000101 0x6e0dae89 aside").unwrap(), Command::Completed(_, 0x6E0D_AE89, true)));
        assert!(matches!(parse_command("started 0xd100000000000101 0x6eaf0959").unwrap(), Command::Started(_, 0x6EAF_0959)));
        assert!(matches!(parse_command("ended 0xd100000000000101 0x6eaf0959").unwrap(), Command::Ended(_, 0x6EAF_0959)));
        assert!(matches!(parse_command("uncompleted 0xd100000000000101 0x6e0dae89").unwrap(), Command::Uncompleted(_, 0x6E0D_AE89)));
        assert!(parse_command("uncompleted 0xd100000000000101 0x6e0dae89 aside").is_err());
        assert!(matches!(parse_command("recompleted 0xd100000000000101 0x6e0dae89").unwrap(), Command::Recompleted(_, 0x6E0D_AE89)));
        assert!(parse_command("started 0xd100000000000101 0x6eaf0959 aside").is_err(), "aside is for completed only");
        assert!(parse_command("completed 0x1").is_err());
        assert!(parse_command("completed 0x1 nothash").is_err());
        // The own player's store takes it (the identity's account and profile are its own).
        let own = Identity::from_env();
        let dir = std::env::temp_dir().join(format!("d1-completed-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        let primary = Mutex::new(Store::in_memory(own, &Sources::default()));
        let (m, who) = target_store_in(&target, &primary, own, Some(&dir), true, &|_| None).unwrap();
        assert!(std::ptr::eq(m, &primary) && who.is_none());
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// `as CHARACTER COMMAND`: the command runs on that character's store. It parses for the post-game
    /// verbs, does not nest, and a character that is nobody's here is refused, never the host's store.
    #[test]
    fn an_as_line_targets_one_characters_store() {
        use crate::rewards::remote::GrantTarget;
        const WHO: u64 = 0xD101_0000_0AAA_A101;
        let want = |c| Command::As(GrantTarget::Key(WHO), Box::new(c));
        assert_eq!(parse_command("as 0xd10100000aaaa101 xp 900").unwrap(), want(Command::Xp(900)));
        assert_eq!(parse_command("as 0xd10100000aaaa101 complete 164").unwrap(), want(Command::Complete(164)));
        assert_eq!(parse_command("as 0xd10100000aaaa101 activity 164").unwrap(), want(Command::Activity(164)));
        assert_eq!(parse_command("as 0xd10100000aaaa101 give 2390487995").unwrap(), want(Command::Give(2_390_487_995, 1)));
        assert!(parse_command("as 0xd10100000aaaa101").is_err(), "no command");
        assert!(parse_command("as 0xd10100000aaaa101 as 0x1 xp 1").is_err(), "no nesting");
        assert!(parse_command("as zz xp 1").is_err(), "a bad target");
        // The host's store (here the test store) is not edited by a line for somebody this responder does not have.
        let d = tempdir("as-unknown");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        let refused = run_command(parse_command("as 0xd10100000aaaa101 checkpoint 164 step").unwrap());
        TEST_STORE.with(|t| t.set(None));
        assert!(refused.is_err());
        assert!(!m.lock().unwrap().chr().played, "the host's store was not touched");
        // `as` asks for the strict match even with D1_MP off, where a plain target falls back to the host.
        let own = Identity::from_env();
        let primary = Mutex::new(Store::in_memory(own, &Sources::default()));
        let t = GrantTarget::Key(WHO);
        assert!(target_store_in(&t, &primary, own, None, false, &|_| None).is_ok(), "the lenient fallback");
        assert!(target_store_in(&t, &primary, own, None, true, &|_| None).is_err(), "the strict refusal `as` uses");
    }

    /// A 105 names its activity in two bytes with the sign bit turned over. Only the two videos set anything: their shared flag, no XP.
    #[test]
    fn a_watched_video_sets_its_completion_flag_and_nothing_else() {
        let request = |row: u16| [(row ^ 0x8000).to_be_bytes().as_slice(), &[0]].concat();
        assert_eq!(request(571), [0x82, 0x3B, 0]);
        assert_eq!((watched_video(&request(571)), watched_video(&request(572))), (Some(571), Some(572)));
        assert_eq!((watched_video(&request(164)), watched_video(&request(570)), watched_video(&[0x82])), (None, None, None));
        let d = tempdir("video");
        let s = open(&d.0, &lab_sources());
        for row in VIDEOS {
            assert_eq!(crate::tables::tables().activities[&row].completion, Some((6830, 3, 1599)));
            assert!(!s.rewards.0.contains_key(&row));
            assert_eq!(progression::own_completion_sub(row, None), Some(1599));
        }
    }

    /// Stream O2, wire 8: the hand-off line records the next activity, names the completion to
    /// write into field [6], and is in the state file the activity host reads.
    #[test]
    fn a_handoff_records_the_next_activity_and_the_completion_to_write() {
        let t = crate::tables::tables();
        let (Some(reveal), Some(tower)) = (t.activities.get(&165), t.activities.get(&0)) else {
            panic!("the activity table has 165 and 0");
        };
        assert_eq!((reveal.hash, tower.hash), (0x6EAF_0959, 0x8AE8_DA69), "cine_reveal and the Tower (the story-missions note)");
        let mut s = Store::in_memory(Identity::from_env(), &Sources::default());
        let me = s.identity().character;
        let line = format!("handoff {me:#018x} 0 from=0x6eaf0959 hash=0x8ae8da69");
        let Command::HandOff(h) = parse_command(&line).unwrap() else { panic!("not a hand-off") };
        let (record, complete) = note_handoff(&mut s, &h, true).unwrap();
        assert_eq!((record.activity, record.from, complete), (0, Some(165), Some(165)));
        assert_eq!(s.chr().next_activity.as_ref().map(|n| n.activity), Some(0));
        assert_eq!(state_json(&s)["next_activity"]["activity"], 0);
        // A profile that already shows 165 completed is not edited again.
        s.chr_mut().summary = Some(Summary { activity: Some((165, true)), ..Summary::default() });
        assert_eq!(note_handoff(&mut s, &h, true).unwrap().1, None);
        // A wrong hash for the next activity, and another player's hand-off with MP on, are refused.
        let Command::HandOff(bad) = parse_command(&format!("handoff {me:#018x} 0 hash=0x1")).unwrap() else { panic!() };
        assert!(note_handoff(&mut s, &bad, true).is_err());
        let Command::HandOff(other) = parse_command("handoff 0x1234 0").unwrap() else { panic!() };
        assert!(note_handoff(&mut s, &other, true).is_err());
        assert!(note_handoff(&mut s, &other, false).is_ok(), "single player: applied to the signed-on character");
    }

    // ── D1_CREATE_IF_NEW: a created Guardian persists ───────────────────────────────────────────

    #[test]
    fn the_created_flag_round_trips_and_an_old_record_reads_false() {
        let src = lab_sources();
        let d = tempdir("created-flag");
        let mut s = open(&d.0, &src);
        assert!(!s.chr().created && !s.any_created());
        s.mark_created().unwrap();
        assert!(Store::open(&d.0, ACCT, CHR, PROF, &src).unwrap().chr().created);
        // A record written before the field: no "created" key at all.
        let mut v: Value = serde_json::from_slice(&std::fs::read(Store::file_for(&d.0, ACCT)).unwrap()).unwrap();
        v["characters"][soid_key(CHR)].as_object_mut().unwrap().remove("created");
        let r: Record = serde_json::from_value(v).unwrap();
        assert!(!r.characters[&soid_key(CHR)].created);
        assert_eq!(r.schema, SCHEMA_VERSION);
    }

    #[test]
    fn a_created_character_survives_a_restart_and_is_not_rewritten() {
        let src = lab_sources();
        let d = tempdir("created-restart");
        let mut s = open(&d.0, &src);
        assert!(!s.any_created(), "an empty store offers creation");
        // What the 501 leaves: the created look in the profile, the mark, saved at once.
        s.chr_mut().profile = Some(vec![7; 64]);
        s.mark_created().unwrap();
        let (soid, profile) = (s.character_soid(), s.chr().profile.clone());
        drop(s);
        let s = open(&d.0, &src); // the restart
        assert!(s.any_created(), "creation is not offered again");
        assert_eq!(s.character_soid(), soid, "the same SOID is served");
        assert_eq!(s.chr().profile, profile, "the creation record is not rewritten at sign-on");
        assert_eq!(s.record.characters.len(), 1);
    }

    #[test]
    fn start_over_offers_creation_again_and_prev_does_not_resurrect() {
        let src = lab_sources();
        let d = tempdir("start-over");
        let mut s = open(&d.0, &src);
        s.chr_mut().profile = Some(vec![7; 64]);
        s.mark_created().unwrap();
        s.start_over(&src).unwrap();
        assert!(!s.any_created());
        let path = Store::file_for(&d.0, ACCT);
        for p in [path.clone(), sidecar(&path, "prev")] {
            let r: Record = serde_json::from_slice(&std::fs::read(&p).unwrap()).unwrap();
            assert!(r.characters.values().all(|c| !c.created), "{} holds no created character", p.display());
        }
        // A damaged current file falls back to `.prev`: still the cleared record.
        std::fs::write(&path, b"{ not json").unwrap();
        assert!(!open(&d.0, &src).any_created());
        assert_eq!(parse_command("start-over").unwrap(), Command::StartOver);
        assert!(parse_command("start-over now").is_err());
    }

    #[test]
    fn the_knob_decides_creation_from_the_store_and_off_changes_nothing() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        assert!(!create_if_new_value(None) && !create_if_new_value(Some("")) && !create_if_new_value(Some("0")));
        assert!(create_if_new_value(Some("1")));
        let src = lab_sources();
        let d = tempdir("knob");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &src))));
        TEST_STORE.with(|t| t.set(Some(m)));
        std::env::remove_var("D1_EMPTY_ROSTER");
        crate::reset_created_state();
        // Off: the rule is the old one, whatever the record holds.
        std::env::remove_var("D1_CREATE_IF_NEW");
        assert_eq!((offers_creation(), created_soid()), (None, None));
        assert!(!crate::serves_no_characters(CHR) && crate::serves_no_characters(0));
        m.lock().unwrap().mark_created().unwrap();
        assert!(!crate::serves_no_characters(CHR) && crate::serves_no_characters(0));
        // On: the record decides.
        m.lock().unwrap().start_over(&src).unwrap();
        std::env::set_var("D1_CREATE_IF_NEW", "1");
        assert_eq!(created_soid(), Some(CHR), "the 501 returns the store's key");
        assert!(crate::serves_no_characters(CHR), "a new account is offered creation");
        mark_created();
        assert!(!crate::serves_no_characters(CHR), "a created account is not");
        assert!(m.lock().unwrap().any_created());
        m.lock().unwrap().allowed = 1;
        // The select screen's "+" (501) beside a saved Guardian: that one is named, and its record is not touched.
        let me = Identity { character: CHR, ..crate::players::primary() };
        let (before, id) = (m.lock().unwrap().generation(), d1_bap::character_lifecycle::CREATE_CHARACTER);
        let reply = crate::players::run_as(Some(me), || crate::character_lifecycle_reply(id, &[0u8; 64], &[0u8; 66]));
        assert_eq!(reply, Some(d1_bap::character_lifecycle::create_character_response_body(CHR)));
        assert_eq!(m.lock().unwrap().generation(), before, "no new Guardian was begun");
        // 502 removes only this player's own character, and creation is offered again.
        assert!(!delete_character(CHR + 1) && !crate::serves_no_characters(CHR));
        // When no copy can be kept (its folder is a file here), nothing is deleted.
        std::fs::write(d.0.join("file"), b"x").unwrap();
        let path = m.lock().unwrap().path.replace(d.0.join("file").join("record.json"));
        assert!(!delete_character(CHR) && !crate::serves_no_characters(CHR) && m.lock().unwrap().any_created());
        m.lock().unwrap().path = path;
        assert!(delete_character(CHR) && crate::serves_no_characters(CHR));
        // The process statics do not override the record: after start-over it is offered again.
        crate::CHARACTER_CREATED.store(true, std::sync::atomic::Ordering::Relaxed);
        m.lock().unwrap().start_over(&src).unwrap();
        crate::reset_created_state();
        assert!(crate::serves_no_characters(CHR));
        std::env::remove_var("D1_CREATE_IF_NEW");
        TEST_STORE.with(|t| t.set(None));
    }

    /// The knob on, a store open for this test: the guard keeps the env and latch to this test.
    struct KnobOn(#[allow(dead_code)] std::sync::MutexGuard<'static, ()>);
    impl KnobOn {
        fn new(m: &'static Mutex<Store>) -> KnobOn {
            let g = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
            std::env::remove_var("D1_EMPTY_ROSTER");
            std::env::remove_var("D1_CHARACTER_SOID");
            std::env::set_var("D1_CREATE_IF_NEW", "1");
            crate::reset_created_state();
            TEST_STORE.with(|t| t.set(Some(m)));
            KnobOn(g)
        }
    }
    impl Drop for KnobOn {
        fn drop(&mut self) {
            std::env::remove_var("D1_CREATE_IF_NEW");
            crate::reset_created_state();
            TEST_STORE.with(|t| t.set(None));
        }
    }

    /// A tester's re-created Guardian kept the earlier one's finished A Guardian Rises and level 40
    /// (17 December 2026): the hosted pick gate then sent a new Guardian to orbit.
    /// The two ways a mission finished in the game reaches the store (the activity host's `completed` line, and a
    /// scripted `grant`) hand out once the completion is in the record.
    #[test]
    fn a_mission_finished_in_the_game_hands_out_its_item() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let rewards = std::env::var_os("D1_REWARDS");
        std::env::set_var("D1_REWARDS", "1");
        let hash = crate::tables::tables().activities[&172].hash;
        for scripted_grant in [false, true] {
            let d = tempdir("mission-item");
            std::env::set_var("D1_PROFILE_PUSH_FILE", d.0.join("profile-push.bin"));
            let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
            // Decoded already, so no codec is asked for the fixture's payload.
            m.lock().unwrap().chr_mut().profile_object = Some(profile_object());
            TEST_STORE.with(|t| t.set(Some(m)));
            crate::vendor::HAND_OUTS.with(|h| h.borrow_mut().clear());
            let done = if scripted_grant {
                let who = format!("{:#018x}", m.lock().unwrap().identity().character);
                let hash = format!("{hash:#010x}");
                run_grant(m, &crate::rewards::remote::parse(&[&who, &hash, "completed", "source=script"]).unwrap())
            } else {
                run_completed(m, hash, false)
            };
            TEST_STORE.with(|t| t.set(None));
            std::env::remove_var("D1_PROFILE_PUSH_FILE");
            take_loadout_push(); // the level it earned; left waiting, another test's player would get it
            done.unwrap_or_else(|e| panic!("grant {scripted_grant}: {e:#}"));
            let due = crate::vendor::HAND_OUTS.with(|h| h.borrow().clone());
            assert_eq!(due, [[1_455_055_453]], "grant: {scripted_grant}");
        }
        match rewards {
            Some(v) => std::env::set_var("D1_REWARDS", v),
            None => std::env::remove_var("D1_REWARDS"),
        }
    }

    /// A save between the hand-out and its commit keeps neither the item nor the mark; the commit keeps both.
    #[test]
    fn a_mission_item_and_its_mark_are_saved_together() {
        use crate::rewards::mission_items::{hand_out, ATTR_GIVEN};
        let token = 1_455_055_453;
        let d = tempdir("mission-mark");
        let mut s = open(&d.0, &lab_sources());
        let mut w = crate::social_hooks::wire_store(Default::default(), Default::default(), profile_object(), 1);
        let chr = w.character.id;
        hand_out(&mut w, crate::tables::tables(), chr, token).unwrap();
        s.save("a checkpoint meanwhile").unwrap();
        let r = open(&d.0, &lab_sources());
        assert!(r.character_attribute(ATTR_GIVEN).is_none());
        assert_ne!(r.chr().profile_object.as_ref(), Some(&w.profile));
        s.commit_vendor(VendorCommit {
            other: None,
            profile_payload: b"mission".to_vec(),
            profile_object: w.profile.clone(),
            account_payload: Vec::new(),
            slots: s.record.account.slots.clone(),
            slot_instances: Default::default(),
            next_item_soid: 0x700,
            refunds: Vec::new(),
            added: None,
            removed: None,
            mission_items: vec![token],
            what: "mission items".into(),
        })
        .unwrap();
        let r = open(&d.0, &lab_sources());
        assert_eq!(r.character_attribute(ATTR_GIVEN), Some(&serde_json::json!([token])));
        assert_eq!(r.chr().profile_object.as_ref(), Some(&w.profile));
    }

    #[test]
    fn wrath_cache_survives_store_reload() {
        if std::env::var_os("D1_EBOOT").is_none() {
            eprintln!("wrath_cache_survives_store_reload skipped: needs D1_EBOOT for the 56578 codec");
            return;
        }
        // The responder caches its primary store for the life of a process.
        // A new process must see the same quest instance without a second grant.
        let dir = tempdir("wrath-cache");
        let test = "player_store::tests::wrath_cache_store_child";
        let mut instance = String::new();
        for pass in ["first", "reload"] {
            let mut child = std::process::Command::new(std::env::current_exe().unwrap());
            for (k, _) in std::env::vars_os() {
                if k.to_string_lossy().starts_with("D1_") && k != "D1_EBOOT" && k != "D1_ORACLE" {
                    child.env_remove(k);
                }
            }
            let result = child.args(["--exact", test, "--ignored", "--nocapture"])
                .env("D1_WRATH_TEST_PASS", pass)
                .env("D1_STORE_CONTROL", dir.0.join("claims.txt"))
                .env("D1_MP", "1")
                .env("D1_STORE_DIR", &dir.0)
                .env("D1_STORE", "1")
                .env("D1_QUEST_STARTER", "1")
                .env("D1_QUEST_VALUES", "1")
                .env("D1_RSAT_NATIVE", "1")
                .env("D1_PROFILE_FILE", lab_sources().profile_file.unwrap())
                .env("D1_ACCOUNT_FILE", lab_sources().account_file.unwrap())
                .output().unwrap();
            let stdout = String::from_utf8_lossy(&result.stdout);
            assert!(result.status.success(), "{pass}: {stdout}\n{}",String::from_utf8_lossy(&result.stderr));
            let key = stdout.lines().find_map(|s|s.strip_prefix("saved-quest=")).expect("child ran");
            if pass == "first" { instance = key.to_owned(); }
            else { assert_eq!(key, instance); }
        }
    }

    #[test]
    #[ignore = "child of wrath_cache_survives_store_reload, uses only its temporary store"]
    fn wrath_cache_store_child() {
        let pass = std::env::var("D1_WRATH_TEST_PASS").unwrap();
        let dir = Config::from_env().unwrap().dir;
        assert_eq!(dir.parent(), Some(std::env::temp_dir().as_path()));
        assert!(dir.file_name().unwrap().to_string_lossy().contains("-wrath-cache-"));
        let claim = |hash| run_command(parse_command(&format!("wrath-cache 0xd100000000000101 {hash:#010x}")).unwrap());
        let m = current_store().unwrap();
        use crate::investment::{starter_quest as q, store_io};
        use d1_mp::identity::{AccountSoid, CharacterSoid, MemberIdentity};
        let full = identity_for(&dir, "full-quests", Identity::allocated(2)).unwrap();
        let recipient = crate::rewards::remote::GrantTarget::Identity(MemberIdentity {
            machine: [4; 8], player: [5; 8], account: AccountSoid(full.account),
            character: CharacterSoid(full.profile), fireteam: 1,
        }.to_bytes().to_vec());
        let (store, who) = target_store_with(&recipient, true).unwrap();
        crate::players::run_as(who, || {
            ensure_profile_object(store).unwrap();
            q::check_deferred_cache(pass == "first", || {
                run_command(parse_command(&format!("wrath-cache {} 0x19a3bc56",recipient.word())).unwrap()).unwrap()
            });
        });
        let other = identity_for(&dir, "second", Identity::allocated(1)).unwrap();
        let target = |account| crate::rewards::remote::GrantTarget::Identity(MemberIdentity {
            machine: [2; 8], player: [3; 8], account: AccountSoid(account),
            character: CharacterSoid(other.profile), fireteam: 1,
        }.to_bytes().to_vec());
        let other_claim = |account| run_command(parse_command(&format!(
            "wrath-cache {} 0xc80c4bbf",target(account).word())).unwrap());
        assert!(other_claim(Identity::allocated(4).account).is_err());
        let other_store = target_store_with(&target(other.account), true).unwrap().0;
        if pass == "first" {
            other_store.lock().unwrap().chr_mut().profile_object = None;
            assert!(other_claim(other.account).unwrap().contains("step 0"));
            assert!(held_instance(&m.lock().unwrap(),8448).unwrap().is_none());
        }
        assert!(other_claim(other.account).unwrap().contains("already held"));
        assert!(held_instance(&other_store.lock().unwrap(),8448).unwrap().is_some());
        if pass == "first" {
            let before = store_io::load(&[], 1).unwrap();
            let mut after = before.clone();
            q::grant_first(&mut after, &store_io::template(), false).unwrap();
            assert_eq!(q::held(&after, after.class_type).unwrap().1, 0);
            store_io::commit(&before, &after, "starter step").unwrap();
            // Model a profile replacement while its background decode is pending.
            m.lock().unwrap().chr_mut().profile_object = None;
            run_command(parse_command("completed 0xd100000000000101 0x6e0dae89").unwrap()).unwrap();
            let after = store_io::load(&[], 0).unwrap();
            assert_eq!(q::held(&after, after.class_type).unwrap().1, 1, "ship quest must advance");
            m.lock().unwrap().chr_mut().profile_object = None;
            run_command(parse_command("completed 0xd100000000000101 0x062b2eb8").unwrap()).unwrap();
            assert!(held_instance(&m.lock().unwrap(), 8463).unwrap().is_some(), "King of the Mountain starts Rise of Iron");
            m.lock().unwrap().chr_mut().profile_object = None;
            assert!(claim(0x00000000u32).is_err());
            // The host writes one complete line. Let the same watcher that
            // runs in a local session parse it and persist the new item.
            let control = dir.join("claims.txt");
            let staged = dir.join("claims.pending");
            std::fs::write(&staged, "wrath-cache 0xd100000000000101 0x0f8af752\n").unwrap();
            std::fs::rename(staged, control).unwrap();
            let limit = std::time::Instant::now() + std::time::Duration::from_secs(20);
            loop {
                if held_instance(&m.lock().unwrap(), 8448).ok().flatten().is_some() {
                    break;
                }
                assert!(std::time::Instant::now() < limit, "no quest arrived through store control");
                std::thread::sleep(std::time::Duration::from_millis(50));
            }
        }
        let next_item = m.lock().unwrap().record.account.next_item_soid;
        for hash in [0x0f8af752,0x52bb19d0,0x19a3bc56,0xc80c4bbf] {
            let note = claim(hash).unwrap();
            assert!(note.contains("already held"), "{note}");
        }
        let after = store_io::load(&[], 0).unwrap();
        assert_eq!(q::held(&after, after.class_type).unwrap().1, 1);
        let s = m.lock().unwrap();
        assert_eq!(s.record.account.next_item_soid, next_item, "duplicate claim reserved an ID");
        assert!(s.chr().completions.contains_key(&q::A_GUARDIAN_RISES));
        let soid = held_instance(&s, 8448).unwrap().unwrap();
        let item = s.chr().items.iter().find(|i| i.soid == soid).unwrap();
        let element = crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801732",
            &item.element, &crate::vendor::unique_name("wrath-step")).unwrap();
        assert_eq!(u64::from_le_bytes(element[..8].try_into().unwrap()),soid);
        println!("saved-quest={soid}");
    }

    /// It is due from the film on, before the mission ends, once, and is kept for a Guardian who leaves there.
    #[test]
    fn the_third_subclass_is_earned_at_the_film() {
        use crate::rewards::mission_items::{gives_midway, ATTR_GIVEN};
        let d = tempdir("subclass-film");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        crate::vendor::HAND_OUTS.with(|h| h.borrow_mut().clear());
        note_subclass_earned(m, 247).unwrap();
        let revision = m.lock().unwrap().record.revision;
        note_subclass_earned(m, 247).unwrap();
        assert_eq!(m.lock().unwrap().record.revision, revision, "said twice: nothing more to keep");
        m.lock().unwrap().set_character_attribute(ATTR_GIVEN, serde_json::json!([4_143_670_657u32]));
        note_subclass_earned(m, 247).unwrap();
        TEST_STORE.with(|t| t.set(None));
        let due = crate::vendor::HAND_OUTS.with(|h| h.borrow().clone());
        assert_eq!(due, [vec![4_143_670_657u32], vec![4_143_670_657], vec![]], "Nightstalker, until it was given");
        assert!(m.lock().unwrap().chr().completions.is_empty(), "the mission is not done");
        assert!(open(&d.0, &lab_sources()).character_attribute(crate::rewards::mission_items::ATTR_EARNED).is_some());
        assert!(gives_midway(247) && !gives_midway(164));
        assert!(matches!(parse_command("wrath-cache 0xd100000000000101 0x0f8af752").unwrap(), Command::WrathCache(_, 0x0f8af752)));
        assert!(matches!(parse_command("subclass 0xd100000000000101 0x6eaf0959").unwrap(), Command::Subclass(_, 0x6EAF_0959)));
    }

    /// The third subclass arrives once, for its own class, beside the two held ones, and is saved; without a free slot
    /// or an element it waits.
    #[test]
    fn a_quest_mission_gives_its_class_the_third_subclass_once() {
        use crate::investment::snapshot::element as el;
        use crate::rewards::mission_items::ATTR_GIVEN;
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let levels = std::env::var_os("D1_SUBCLASS_LEVELS");
        std::env::set_var("D1_SUBCLASS_LEVELS", "1");
        let oracle = crate::vendor::oracle_path();
        let decode = |w: &[u8]| crate::vendor::decode_object(&oracle, "0x80801732", w, "third-subclass-test").unwrap();
        let (first, second) = (0xD100_0000_0000_0301u64, 0xD100_0000_0000_0302u64);
        let striker = Store::in_memory(Identity::from_env(), &lab_sources()).chr().items.iter()
            .map(|i| decode(&i.element)).find(|e| el::u16_at(e, ITEM_CONTENT) == 710).expect("the fixtures' Striker element");
        let slots = crate::store::PROFILE_SLOTS + 32 * 40..crate::store::PROFILE_SLOTS + 32 * 43;
        let third_slot = slots.end - 32..slots.end;
        for (class, mission, content, grid) in [(0usize, 248u16, 4324u16, 889u16), (1, 247, 4322, 888), (2, 249, 4326, 890)] {
            let d = tempdir("third-subclass");
            let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
            let mut profile = profile_object();
            put_slot(&mut profile, 40, STARTING_SUBCLASS[class], first);
            put_slot(&mut profile, 41, SECOND_SUBCLASS[class], second);
            set_equipped(&mut profile, 0, first);
            {
                let mut s = m.lock().unwrap();
                s.chr_mut().items.clear();
                for (soid, own) in [(first, STARTING_SUBCLASS[class]), (second, SECOND_SUBCLASS[class])] {
                    let mut e = striker.clone();
                    e[0..8].copy_from_slice(&soid.to_le_bytes());
                    set_item_content(&mut e, own);
                    e[el::GRID..el::GRID + 2].copy_from_slice(&subclass_grid(own).unwrap().to_le_bytes());
                    e[el::XP..el::XP + 4].copy_from_slice(&5000u32.to_le_bytes());
                    e[el::NODE_STATES..el::NODE_STATES + 14].fill(1);
                    let wire = crate::vendor::encode(&oracle, "0x80801732", &e, "third-subclass-test").unwrap().0;
                    s.put_item(soid, &wire);
                }
                s.chr_mut().profile_object = Some(profile.clone());
            }
            let give = || {
                TEST_STORE.with(|t| t.set(Some(m)));
                let r = crate::vendor::give_mission_items_now();
                TEST_STORE.with(|t| t.set(None));
                r.unwrap();
            };
            let state = || {
                let s = m.lock().unwrap();
                let items: BTreeMap<u64, Vec<u8>> = s.chr().items.iter().map(|i| (i.soid, i.element.clone())).collect();
                (s.chr().profile_object.clone().unwrap(), items, s.character_attribute(ATTR_GIVEN).cloned())
            };
            let before = state();
            give();
            assert_eq!(state(), before, "no completion");
            for other in [247, 248, 249].into_iter().filter(|o| *o != mission) {
                m.lock().unwrap().record_completion(other, 0, 25, 1);
            }
            give();
            assert_eq!(state(), before, "another class's missions");
            m.lock().unwrap().record_completion(mission, 0, 25, 1);

            // No free slot, then no element to build from: nothing changes and it stays due.
            let mut full = before.0.clone();
            put_slot(&mut full, 42, content ^ 1, 0xD100_0000_0000_0303);
            m.lock().unwrap().chr_mut().profile_object = Some(full.clone());
            give();
            assert_eq!(state(), (full, before.1.clone(), None), "a full bucket");
            {
                let mut s = m.lock().unwrap();
                s.chr_mut().profile_object = Some(before.0.clone());
                s.put_item(first, &[1, 2, 3]);
            }
            let broken = state();
            give();
            assert_eq!(state(), broken, "a failed element");
            m.lock().unwrap().put_item(first, &before.1[&first]);

            give();
            let (after, items, given) = state();
            let hash = crate::content::item_hash(content).unwrap();
            assert_eq!(given, Some(serde_json::json!([hash])));
            assert_eq!(el::u16_at(&after, third_slot.start), content);
            let instance = u64::from_le_bytes(after[third_slot.start + 8..third_slot.start + 16].try_into().unwrap());
            assert!(instance != 0 && !before.1.contains_key(&instance));
            let mut rest = after.clone();
            rest[third_slot.clone()].copy_from_slice(&before.0[third_slot.clone()]);
            assert_eq!(rest, before.0, "only the third slot changes: the others and what is equipped stay");
            assert_eq!(items.len(), 3);
            assert!([first, second].iter().all(|i| items[i] == before.1[i]), "the held elements stay");
            let e = decode(&items[&instance]);
            assert_eq!(u64::from_le_bytes(e[0..8].try_into().unwrap()), instance);
            assert_eq!((el::u16_at(&e, ITEM_CONTENT), el::u16_at(&e, el::GRID), el::u32_at(&e, el::XP)), (content, grid, 0));
            let nodes = &crate::rewards::tables::tables().grids[&crate::investment::talents::item_def(content).unwrap().talent_grid].nodes;
            for i in 0..el::NODE_STATE_COUNT {
                let base = nodes.iter().any(|n| usize::from(n.index) == i && n.auto_unlocks);
                assert_eq!(e[el::NODE_STATES + i] > 0, base, "subclass {content}: node {i}");
            }
            assert!(subclass_to_regrid(&e).is_none(), "the sign-on repair leaves it");
            assert!(drop_other_class_subclasses(&mut after.clone(), class as u8).is_empty());

            give();
            assert_eq!(state().0, after, "once");
            let r = open(&d.0, &lab_sources());
            assert_eq!(r.chr().profile_object.as_ref(), Some(&after), "saved");
            assert_eq!(r.chr().items.iter().find(|i| i.soid == instance).map(|i| &i.element), Some(&items[&instance]));
            let m2: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(r)));
            TEST_STORE.with(|t| t.set(Some(m2)));
            let again = crate::vendor::give_mission_items_now();
            TEST_STORE.with(|t| t.set(None));
            again.unwrap();
            assert_eq!(m2.lock().unwrap().chr().profile_object.as_ref(), Some(&after), "not again after a reload");

            let mut w = crate::social_hooks::wire_store(Default::default(), Default::default(), after, 1);
            let chr = w.character.id;
            crate::inventory_ops::equip(&mut w, crate::tables::tables(), chr, instance).unwrap();
            assert_eq!(crate::vendor::equipped_entry(&w.profile, instance), Some((content, 0)));

            // Earned at the film with its mission still on: worn for the last fight.
            {
                let mut s = m.lock().unwrap();
                s.chr_mut().completions.clear();
                s.chr_mut().profile_object = Some(before.0.clone());
                s.set_character_attribute(ATTR_GIVEN, serde_json::json!([]));
                s.set_character_attribute(crate::rewards::mission_items::ATTR_EARNED, serde_json::json!([mission]));
            }
            give();
            let now = state().0;
            assert_eq!(el::u16_at(&now, third_slot.start), content);
            assert_eq!(equipped_at(&now, 0), u64::from_le_bytes(now[third_slot.start + 8..third_slot.start + 16].try_into().unwrap()));
            assert_eq!(equipped_at(&w.profile, 0), instance);
            assert_eq!(equipped_subclass_class(&w.profile), Some(class as u8));
        }
        match levels {
            Some(v) => std::env::set_var("D1_SUBCLASS_LEVELS", v),
            None => std::env::remove_var("D1_SUBCLASS_LEVELS"),
        }
    }

    #[test]
    fn a_created_guardian_starts_without_the_earlier_ones_missions() {
        let d = tempdir("recreate");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        {
            let mut s = m.lock().unwrap();
            s.record_completion(164, 900, 2, 5);
            s.set_checkpoint(168, "step");
            s.chr_mut().started.insert(164, 4);
            s.chr_mut().progress.insert("vanguard".into(), 10);
            s.set_character_attribute(crate::rewards::mission_items::ATTR_GIVEN, serde_json::json!([1]));
        }
        TEST_STORE.with(|t| t.set(Some(m)));
        with("created look", |s| { s.forget_earlier_guardian(); s.save("created look")?; Ok(vec![]) });
        TEST_STORE.with(|t| t.set(None));
        let r = open(&d.0, &lab_sources());
        assert!(r.chr().completions.is_empty() && r.chr().started.is_empty() && r.chr().checkpoints.is_empty());
        assert!(r.character_attribute(crate::rewards::mission_items::ATTR_GIVEN).is_none(), "the new one is given its own");
        assert_eq!(r.chr().progress.get("vanguard"), Some(&10), "reputation stays");
    }

    #[test]
    fn a_release_brings_the_python_for_the_talent_tool() {
        let bin = std::env::temp_dir().join(format!("d1 release {}", std::process::id())).join("bin");
        let exe = bin.join("servers").join("d1-responder.exe");
        std::fs::create_dir_all(bin.join("python")).unwrap();
        assert_eq!(release_python(&exe), None, "none there: whatever the PC has");
        std::fs::write(bin.join("python").join("python.exe"), b"").unwrap();
        assert_eq!(release_python(&exe), Some(bin.join("python").join("python.exe").to_string_lossy().into_owned()));
        std::fs::remove_dir_all(bin.parent().unwrap()).unwrap();
    }

    const CHR2: u64 = CHR + GUARDIAN_STEP;
    const CHR3: u64 = CHR + 2 * GUARDIAN_STEP;

    fn copies(d: &Path) -> Vec<PathBuf> {
        std::fs::read_dir(d).unwrap().filter_map(|e| Some(e.ok()?.path())).filter(|p| p.to_string_lossy().contains(".earlier-")).collect()
    }

    /// A Guardian made as a 501 and its look's save make one.
    fn made(s: &mut Store, src: &Sources) -> u64 {
        s.begin_created(src);
        s.finish_created();
        s.save("created look").unwrap();
        s.character_soid()
    }

    #[test]
    fn with_room_for_one_a_new_guardian_replaces_the_earlier_one_and_it_is_kept() {
        let src = lab_sources();
        let d = tempdir("keep-earlier");
        let mut s = open(&d.0, &src);
        s.allowed = 1;
        s.begin_created(&src);
        assert!(copies(&d.0).is_empty(), "a first Guardian replaces nobody");
        s.finish_created();
        let fresh = s.chr().items.len();
        s.put_item(0xD100_0000_0001_0003, &[1; 8]);
        s.record_completion(164, 900, 2, 5);
        s.begin_created(&src);
        assert!(s.chr().items.len() == fresh && s.chr().completions.is_empty(), "nothing of the earlier one's");
        let kept = copies(&d.0);
        assert_eq!(kept.len(), 1);
        let r: Record = serde_json::from_slice(&std::fs::read(&kept[0]).unwrap()).unwrap();
        let c = r.characters.values().next().unwrap();
        assert!(c.completions.contains_key(&164) && c.items.len() == fresh + 1);
    }

    #[test]
    fn an_account_has_up_to_three_guardians_and_each_keeps_its_own() {
        let src = lab_sources();
        let d = tempdir("three");
        let mut s = open(&d.0, &src);
        assert_eq!((s.guardians(), s.next_guardian()), (vec![CHR], Some(CHR)));
        assert_eq!(made(&mut s, &src), CHR);
        s.put_item(0xD100_0000_0001_0003, &[1; 8]);
        s.record_completion(164, 900, 2, 5);
        let first = s.chr().clone();
        assert_eq!(made(&mut s, &src), CHR2);
        assert!(s.chr().completions.is_empty(), "nothing of the first one's");
        assert_eq!(s.chr().items.len(), first.items.len() - 1);
        assert_eq!(s.identity(), Identity { account: ACCT, character: CHR, profile: PROF }, "the player's own ids stay");
        s.record_completion(168, 900, 2, 5);
        assert_eq!(made(&mut s, &src), CHR3);
        assert_eq!((s.guardians(), s.next_guardian()), (vec![CHR, CHR2, CHR3], None));
        assert_eq!(s.record.characters[&soid_key(CHR)], first, "the first one is as it was");
        assert!(copies(&d.0).is_empty(), "nobody was replaced");
        // No item of one is an item of another: they share a vault.
        let mut all: Vec<u64> = s.record.characters.values().flat_map(|c| c.items.iter().map(|i| i.soid)).collect();
        let count = all.len();
        all.sort_unstable();
        all.dedup();
        assert_eq!(all.len(), count);
        assert!(all.iter().all(|i| is_item_soid(&i.to_le_bytes())));
        // The one picked plays, also after a restart.
        assert!(s.choose(CHR2).unwrap() && !s.choose(CHR2).unwrap());
        assert!(s.choose(0x1234).is_err());
        s.save("chosen").unwrap();
        let mut s = open(&d.0, &src);
        assert_eq!(s.character_soid(), CHR2);
        assert!(s.chr().completions.contains_key(&168) && !s.chr().completions.contains_key(&164));
        assert!(s.choose(CHR).unwrap());
        assert_eq!(*s.chr(), first);
        // A reward names the player, whichever of its Guardians plays; the activity host is told which one it is.
        assert!(s.identity().named_by(PROF) && s.identity().named_by(CHR));
        s.choose(CHR3).unwrap();
        let told = state_json(&s);
        assert_eq!((told["character"].as_str(), told["guardian"].as_str()), (Some(soid_key(CHR).as_str()), Some(soid_key(CHR3).as_str())));
        assert_eq!((&told["guardians"][soid_key(CHR)], &told["guardians"][soid_key(PROF)]), (&told["guardian"], &told["guardian"]));
        s.choose(CHR).unwrap();
        // Deleting one frees its place and leaves the others; the last one gone, the account is new.
        s.remove_guardian(CHR, &src).unwrap();
        assert_eq!((s.guardians(), s.character_soid(), s.next_guardian()), (vec![CHR2, CHR3], CHR2, Some(CHR)));
        let mut s = open(&d.0, &src);
        assert_eq!((s.guardians(), s.character_soid()), (vec![CHR2, CHR3], CHR2), "nobody is seeded in the free place");
        s.remove_guardian(CHR3, &src).unwrap();
        s.remove_guardian(CHR2, &src).unwrap();
        assert!(!s.any_created() && s.record.characters.len() == 1 && s.character_soid() == CHR);
        assert_eq!(open(&d.0, &src).character_soid(), CHR);
    }

    /// A save from before an account could have more than one Guardian: it opens as it is, is written back in the same
    /// shape, and the Guardian in it is untouched by the next one.
    #[test]
    fn a_save_from_before_there_were_three_keeps_its_guardian() {
        let src = lab_sources();
        let d = tempdir("one-guardian");
        let path = Store::file_for(&d.0, ACCT);
        // The whole of such a record, a played Guardian with an item in the vault, written out key by key.
        let b = |v: &[u8]| base64::Engine::encode(&base64::engine::general_purpose::STANDARD, v);
        let old = serde_json::json!({
            "schema": 1, "account_soid": format!("{ACCT:#018x}"), "revision": 41, "seeded_from": {"D1_UNLOCK_FLAGS": "98,419"},
            "account": {
                "payload": b(&d1_bap::account_rsat(ACCT, &[CHR], PROF)), "slots": {"20": [3598, 1], "308": [869, 1500]},
                "slot_instances": {"20": 0xD100_0000_0000_0701u64}, "unlock_flags": [98, 419], "next_item_soid": "0xd100000000000702",
                "refunds": [], "vendor_resets": {}, "grimoire": {"5": 10}, "attributes": {}, "account_user_data": null, "account_user_data_at": 0
            },
            "characters": {format!("{CHR:#018x}"): {
                "profile_soid": format!("{PROF:#018x}"), "profile": b(b"the profile"), "profile_source": "vendor", "profile_object": null, "character": null,
                "items": [{"soid": "0xd100000000000301", "element": b(b"subclass"), "attributes": {}}, {"soid": "0xd100000000000701", "element": b(b"vaulted"), "attributes": {}}],
                "roster": [{"name": "f0t1-d100000000000501.bin", "payload": b(b"card")}], "summary": null, "current": null,
                "completions": {"164": {"count": 1, "xp_after": 900, "revision": 7}}, "started": {}, "checkpoints": {}, "lockouts": {},
                "progress": {"vanguard": 10}, "reputation_pending": {}, "light": 150, "bounties": {}, "profile_stale": false, "next_activity": null,
                "attributes": {"investment.starter_quest": "granted"}, "character_user_data": null, "created": true, "played": true
            }},
            "history": [], "player": "somebody"
        });
        std::fs::write(&path, serde_json::to_vec(&old).unwrap()).unwrap();
        let mut s = open(&d.0, &src);
        assert_eq!((s.guardians(), s.character_soid(), s.next_guardian()), (vec![CHR], CHR, Some(CHR2)));
        let before = s.chr().clone();
        assert_eq!((before.profile.as_deref(), before.items.len(), before.made()), (Some(&b"the profile"[..]), 2, 0));
        s.save("played").unwrap();
        let mut v: Value = serde_json::from_slice(&std::fs::read(&path).unwrap()).unwrap();
        for k in ["revision", "history"] {
            v[k] = old[k].clone();
        }
        assert_eq!(v, old, "written back as it was read");
        // A second Guardian: the first stays, the vault goes along with whoever plays.
        assert_eq!(made(&mut s, &src), CHR2);
        let vaulted = |s: &Store| s.chr().items.iter().filter(|i| i.element == b"vaulted").count();
        let first = |s: &Store| s.record.characters[&soid_key(CHR)].clone();
        assert_eq!((vaulted(&s), first(&s).items.len()), (1, 1));
        assert_eq!(first(&s), Character { items: before.items[..1].to_vec(), ..before.clone() });
        assert_eq!((s.record.account.slots.len(), s.record.account.grimoire.len()), (2, 1), "what is the account's stays");
        s.choose(CHR).unwrap();
        assert_eq!(*s.chr(), before);
        // Deleting whoever plays leaves the vault to the other, and so does deleting the last.
        s.remove_guardian(CHR, &src).unwrap();
        assert_eq!((s.character_soid(), vaulted(&s)), (CHR2, 1));
        s.remove_guardian(CHR2, &src).unwrap();
        assert_eq!((s.any_created(), vaulted(&s)), (false, 1));
        assert_eq!(made(&mut s, &src), CHR);
        assert_eq!(vaulted(&s), 1, "nor is it lost with the next first Guardian");
    }

    /// The first Guardian, `vaulted` in the vault, and a second one who plays, with an item of its own.
    fn two_guardians(d: &Path, vaulted: &[u64]) -> Store {
        let src = lab_sources();
        let mut s = open(d, &src);
        made(&mut s, &src);
        s.record_completion(164, 900, 2, 5);
        for (n, soid) in vaulted.iter().enumerate() {
            s.put_item(*soid, &soid.to_be_bytes());
            s.record.account.slots.insert(20 + n as u16, (3598, 1));
            s.record.account.slot_instances.insert(20 + n as u16, *soid);
        }
        assert_eq!(made(&mut s, &src), CHR2);
        s.put_item(OWN2, b"the second one's");
        s.save("two").unwrap();
        s
    }

    const OWN2: u64 = 0xD100_0000_0002_0001;

    /// The Guardian who plays, its items in order: the vault's come last after a change.
    fn whole(s: &Store) -> Character {
        let mut c = s.chr().clone();
        c.items.sort_by_key(|i| i.soid);
        c
    }

    fn holds(s: &Store, character: u64, soid: u64) -> usize {
        s.record.characters[&soid_key(character)].items.iter().filter(|i| i.soid == soid).count()
    }

    /// Back to a server that knows one Guardian and forward again. It reads the first one's record, writes back what it knows
    /// (`playing` is gone, `attributes` stay) and leaves the others alone.
    #[test]
    fn a_server_from_before_finds_the_first_guardian_with_the_vault_and_the_others_come_back() {
        let src = lab_sources();
        let d = tempdir("going-back");
        let (v1, v2, new) = (0xD100_0000_0002_0011u64, 0xD100_0000_0002_0012u64, 0xD100_0000_0002_0013u64);
        let s = two_guardians(&d.0, &[v1, v2]);
        assert_eq!((holds(&s, CHR, v1), holds(&s, CHR2, v1)), (0, 1), "the vault is with who plays");
        let (path, second) = (s.path().unwrap().to_path_buf(), s.chr().clone());
        drop(s);
        let mut v: Value = serde_json::from_slice(&std::fs::read(&path).unwrap()).unwrap();
        let key = |soid: u64| Value::from(format!("{soid:#018x}"));
        let items = v["characters"][soid_key(CHR)]["items"].as_array_mut().unwrap();
        for (soid, there) in [(v1, 1), (v2, 1), (OWN2, 0)] {
            assert_eq!(items.iter().filter(|i| i["soid"] == key(soid)).count(), there, "{soid:#x} in the file, for the first Guardian");
        }
        // The older server's player takes one item out of the vault and puts another in.
        items.push(serde_json::json!({"soid": key(new), "element": "bmV3", "attributes": {}}));
        v["account"]["slot_instances"] = serde_json::json!({"21": v2, "22": new});
        v["account"]["slots"]["22"] = serde_json::json!([3598, 1]);
        v["account"]["slots"].as_object_mut().unwrap().remove("20");
        assert!(v.as_object_mut().unwrap().remove("playing").is_some());
        std::fs::write(&path, serde_json::to_vec(&v).unwrap()).unwrap();

        let mut s = open(&d.0, &src);
        assert_eq!((s.character_soid(), s.guardians()), (CHR, vec![CHR, CHR2]));
        assert!(s.chr().completions.contains_key(&164));
        assert!(s.choose(CHR2).unwrap());
        for (soid, first, other) in [(v1, 1, 0), (v2, 0, 1), (new, 0, 1), (OWN2, 0, 1)] {
            assert_eq!((holds(&s, CHR, soid), holds(&s, CHR2, soid)), (first, other), "{soid:#x}");
        }
        let own = |c: &Character| c.items.iter().filter(|i| ![v1, v2, new].contains(&i.soid)).cloned().collect::<Vec<_>>();
        assert_eq!((own(s.chr()), &s.chr().profile, s.chr().made()), (own(&second), &second.profile, 1));
        // And whoever is made next shares no item with the two.
        assert_eq!(made(&mut s, &src), CHR3);
        let all: Vec<u64> = s.record.characters.values().flat_map(|c| c.items.iter().map(|i| i.soid)).collect();
        assert_eq!(all.iter().collect::<std::collections::BTreeSet<_>>().len(), all.len());
    }

    /// The first Guardian deleted, an older server puts the fixtures' in its place. Nobody made that one.
    #[test]
    fn the_older_servers_stand_in_for_a_deleted_first_guardian_does_not_play_here() {
        let src = lab_sources();
        let d = tempdir("stand-in");
        let mut s = two_guardians(&d.0, &[0xD100_0000_0002_0011]);
        s.remove_guardian(CHR, &src).unwrap();
        let mut old = s.record.clone();
        old.playing = None;
        old.characters.insert(soid_key(CHR), seed_character(&src, s.identity(), &mut BTreeMap::new()));
        std::fs::write(s.path().unwrap(), serde_json::to_vec(&old).unwrap()).unwrap();
        let second = whole(&s);
        let s = open(&d.0, &src);
        assert_eq!((s.character_soid(), s.guardians(), whole(&s)), (CHR2, vec![CHR2], second.clone()));
        // Played there, it is a Guardian like any other, and has the vault while it plays.
        old.characters.get_mut(&soid_key(CHR)).unwrap().played = true;
        std::fs::write(s.path().unwrap(), serde_json::to_vec(&old).unwrap()).unwrap();
        let mut s = open(&d.0, &src);
        assert_eq!((s.character_soid(), s.guardians(), holds(&s, CHR, 0xD100_0000_0002_0011)), (CHR, vec![CHR, CHR2], 1));
        s.choose(CHR2).unwrap();
        assert_eq!(whole(&s), second);
    }

    /// The disk is full, or the file is locked: what is on it stays whole, with every Guardian and the vault.
    #[test]
    fn a_change_of_guardian_that_cannot_be_written_loses_nobody() {
        let src = lab_sources();
        let d = tempdir("choice-not-written");
        let vaulted = 0xD100_0000_0002_0011u64;
        let mut s = two_guardians(&d.0, &[vaulted]);
        let (path, on_disk) = (s.path().unwrap().to_path_buf(), s.record.clone());
        // A folder where the new file is written first: every save fails.
        std::fs::create_dir(sidecar(&path, "tmp")).unwrap();
        assert!(s.choose(CHR).unwrap());
        assert!(s.save("chosen").is_err());
        assert_eq!((holds(&s, CHR, vaulted), holds(&s, CHR2, OWN2)), (1, 1), "the session goes on with the one picked");
        assert_eq!(open(&d.0, &src).record, on_disk);
        s.begin_created(&src);
        s.finish_created();
        assert!(s.save("created look").is_err());
        assert_eq!(open(&d.0, &src).record, on_disk);
        assert!(s.remove_guardian(CHR2, &src).is_err());
        assert!(s.start_over(&src).is_err());
        assert_eq!(open(&d.0, &src).record, on_disk);
        // Half a new file beside it, as after a power cut.
        std::fs::remove_dir(sidecar(&path, "tmp")).unwrap();
        std::fs::write(sidecar(&path, "tmp"), b"{\"schema\": 1, \"playing\": \"0xd1").unwrap();
        let mut s = open(&d.0, &src);
        assert_eq!(s.record, on_disk);
        s.choose(CHR).unwrap();
        s.save("chosen").unwrap();
        assert_eq!(open(&d.0, &src).character_soid(), CHR);
    }

    /// The server stops between the 501 and the save of the look, with something else saved in between: nobody was made, and
    /// the one before plays, with the vault.
    #[test]
    fn a_guardian_whose_making_was_cut_off_does_not_take_the_place_of_the_one_before() {
        let src = lab_sources();
        let d = tempdir("cut-off");
        let vaulted = 0xD100_0000_0002_0011u64;
        let mut s = two_guardians(&d.0, &[vaulted]);
        let second = whole(&s);
        s.begin_created(&src);
        assert_eq!((s.character_soid(), holds(&s, CHR3, vaulted)), (CHR3, 1));
        s.save("the periodic save").unwrap();
        drop(s);
        let mut s = open(&d.0, &src);
        assert_eq!((s.character_soid(), s.guardians(), s.next_guardian()), (CHR, vec![CHR, CHR2], Some(CHR3)));
        assert_eq!(holds(&s, CHR, vaulted), 1);
        s.choose(CHR2).unwrap();
        assert_eq!(whole(&s), second);
        assert_eq!(made(&mut s, &src), CHR3);
        assert_eq!((holds(&s, CHR3, vaulted), holds(&s, CHR2, OWN2)), (1, 1));
    }

    /// 501, 504 and 502 against a store, and what the select screen is served: every Guardian in the account's list and
    /// the roster, each with a card of its own.
    #[test]
    fn the_select_screen_lists_every_guardian_and_504_says_who_plays() {
        use d1_bap::character_lifecycle::{create_character_response_body, CREATE_CHARACTER};
        let src = lab_sources();
        let d = tempdir("select-three");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &src))));
        let _k = KnobOn::new(m);
        made(&mut m.lock().unwrap(), &src);
        let listed = || {
            let body = crate::build_family_body(d1_bap::QUEUEZ_FAMILY_CHARACTER, ACCT, CHR, "");
            let cards: Vec<u64> = d1_bap::queuez_span_objects(&body).unwrap().iter()
                .filter(|o| o.instance_type == d1_bap::CHARACTER_INSTANCE_TYPE).map(|o| o.key).collect();
            let account = crate::build_family_body(d1_bap::QUEUEZ_FAMILY_ACCOUNT, ACCT, CHR, "");
            let o = d1_bap::queuez_span_objects(&account).unwrap().into_iter().find(|o| o.instance_type == d1_bap::account_instance_type()).unwrap();
            let payload = &account[o.payload.0..o.payload.1];
            assert_eq!(d1_bap::account_payload_with_characters(payload, &cards).as_deref(), Some(payload), "the account lists {cards:x?} too");
            cards
        };
        assert_eq!(listed(), [CHR]);
        let me = Identity { character: CHR, ..crate::players::primary() };
        let create = || crate::players::run_as(Some(me), || crate::character_lifecycle_reply(CREATE_CHARACTER, &[0u8; 64], &[0u8; 66]));
        for new in [CHR2, CHR3] {
            assert_eq!(create(), Some(create_character_response_body(new)), "beside a saved Guardian");
            assert_eq!(crate::effective_character_soid(CHR), new, "the new one plays");
            let mut s = m.lock().unwrap();
            s.finish_created();
            s.save("created look").unwrap();
        }
        assert_eq!(listed(), [CHR, CHR2, CHR3]);
        let generation = m.lock().unwrap().generation();
        assert_eq!(create(), Some(create_character_response_body(CHR3)), "no place is left: the one who plays is named");
        assert_eq!(m.lock().unwrap().generation(), generation, "and no new one was begun");
        assert!(!choose_guardian(CHR3) && !choose_guardian(0x77), "the one who plays already, and nobody");
        assert!(choose_guardian(CHR));
        assert_eq!((crate::effective_character_soid(CHR), listed()), (CHR, vec![CHR, CHR2, CHR3]));
        assert!(!delete_character(0x77) && delete_character(CHR2));
        assert_eq!((crate::effective_character_soid(CHR), listed()), (CHR, vec![CHR, CHR3]));
        assert_eq!(copies(&d.0).len(), 1, "a copy of who was deleted is kept");
        assert!(delete_character(CHR) && !crate::serves_no_characters(CHR));
        assert_eq!((crate::effective_character_soid(CHR), listed()), (CHR3, vec![CHR3]));
        assert!(delete_character(CHR3) && crate::serves_no_characters(CHR), "creation is offered again");
    }

    /// D1_GUARDIANS put up and taken away again on an account that has one Guardian, then on one that has three.
    #[test]
    fn the_switch_on_and_off_again_costs_nobody_anything() {
        let src = lab_sources();
        let d = tempdir("switch");
        let vaulted = 0xD100_0000_0002_0011u64;
        let at = |allowed: u32| {
            let mut s = open(&d.0, &src);
            s.allowed = allowed as _;
            s
        };
        let mut s = at(1);
        made(&mut s, &src);
        s.put_item(vaulted, b"vaulted");
        s.record.account.slots.insert(20, (3598, 1));
        s.record.account.slot_instances.insert(20, vaulted);
        s.record.account.slots.insert(308, (869, 1500));
        s.set_checkpoint(168, "step");
        s.record_completion(164, 900, 2, 5);
        s.save("played").unwrap();
        let (account, first) = (s.record.account.clone(), s.chr().clone());
        // On, a mission more, off.
        let mut s = at(3);
        assert_eq!((&s.record.account, s.chr(), s.next_guardian()), (&account, &first, Some(CHR2)));
        s.record_completion(168, 900, 2, 6);
        s.save("played").unwrap();
        let first = s.chr().clone();
        let mut s = at(1);
        assert_eq!((&s.record.account, s.chr(), s.guardians(), s.next_guardian()), (&account, &first, vec![CHR], None));
        // On, two more made, and off with the third one playing: all three stay, play, and share what is the account's.
        s.allowed = 3;
        assert_eq!((made(&mut s, &src), made(&mut s, &src)), (CHR2, CHR3));
        s.record_completion(17, 900, 2, 7);
        s.chr_mut().lockouts.entry(17).or_default().insert("chest".into(), 1);
        s.chr_mut().progress.insert("vanguard".into(), 10);
        s.record.account.slots.insert(308, (869, 1200));
        s.save("spent").unwrap();
        let mut s = at(1);
        assert_eq!((s.guardians(), s.character_soid(), s.next_guardian()), (vec![CHR, CHR2, CHR3], CHR3, None));
        for soid in [CHR2, CHR] {
            s.choose(soid).unwrap();
            let c = s.chr();
            assert!(!c.completions.contains_key(&17) && !c.lockouts.contains_key(&17) && !c.progress.contains_key("vanguard"), "{soid:#x}: the third one's");
            assert_eq!((holds(&s, soid, vaulted), s.record.account.slots[&308]), (1, (869, 1200)), "{soid:#x}: shared");
        }
        assert_eq!(whole(&s).completions, first.completions);
        assert_eq!(s.chr().checkpoints, first.checkpoints);
        // A server that stops before the choice is saved goes on with the one saved last.
        drop(s);
        let mut s = at(1);
        assert_eq!((s.character_soid(), holds(&s, CHR3, vaulted)), (CHR3, 1));
        // With the switch off one can still be deleted; its place is not given out.
        s.remove_guardian(CHR2, &src).unwrap();
        let s = at(1);
        assert_eq!((s.guardians(), s.next_guardian(), holds(&s, CHR3, vaulted)), (vec![CHR, CHR3], None, 1));
    }

    /// An old connection of the account that still writes while the new one changes Guardians: nobody's item, mark or vault
    /// ends up twice, nowhere, or with another one.
    #[test]
    fn two_connections_of_an_account_do_not_mix_its_guardians() {
        let d = tempdir("two-connections");
        let vaulted = 0xD100_0000_0002_0011u64;
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(two_guardians(&d.0, &[vaulted]))));
        let _k = KnobOn::new(m);
        let counts = |s: &Store| s.record.characters.values().map(|c| c.items.len()).sum::<usize>();
        let before = counts(&m.lock().unwrap());
        let old = std::thread::spawn(move || {
            TEST_STORE.with(|t| t.set(Some(m)));
            for n in 0..40u8 {
                set_account_user_data(&[n]);
                let _ = with_store_of_who_plays(m);
            }
        });
        for n in 0..20 {
            assert!(choose_guardian(if n % 2 == 0 { CHR } else { CHR2 }));
        }
        old.join().unwrap();
        let s = open(&d.0, &lab_sources());
        assert_eq!(s.guardians(), [CHR, CHR2]);
        assert_eq!((counts(&s), holds(&s, s.character_soid(), vaulted), holds(&s, CHR2, OWN2), holds(&s, CHR, OWN2)), (before, 1, 1, 0));
        for (soid, c) in &s.record.characters {
            assert!(c.attributes.get("marked").is_none_or(|v| v == soid), "{soid} has {:?}", c.attributes.get("marked"));
        }
    }

    /// One change of an op: read, a while, written under the save turn.
    fn with_store_of_who_plays(m: &Mutex<Store>) -> anyhow::Result<()> {
        let _ops = crate::vendor::between_ops();
        let who = m.lock().unwrap().character_soid();
        std::thread::sleep(std::time::Duration::from_millis(2));
        let mut s = m.lock().unwrap();
        s.set_character_attribute("marked", soid_key(who).into());
        s.save("marked")
    }

    /// The one who plays deleted on the select screen: the next one is served whole, and what waited for the one before is gone.
    #[test]
    fn nothing_of_a_deleted_or_replaced_guardian_goes_to_the_next() {
        let d = tempdir("deleted-pushes");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(two_guardians(&d.0, &[]))));
        let _k = KnobOn::new(m);
        let push = d.0.join("profile-push.bin");
        let was = std::env::var_os("D1_PROFILE_PUSH_FILE");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let waiting = || {
            std::fs::write(&push, b"of who plays").unwrap();
            let mut side = crate::store::MemoryStore::new();
            crate::store::PlayerStore::set_counter(&mut side, 1, "order", 7);
            crate::social_hooks::keep_side(side);
        };
        waiting();
        made(&mut m.lock().unwrap(), &lab_sources());
        let other = (delete_character(CHR), push.exists());
        let played = (delete_character(CHR3), push.exists(), m.lock().unwrap().character_soid());
        waiting();
        let last = (delete_character(CHR2), push.exists());
        made(&mut m.lock().unwrap(), &lab_sources());
        waiting();
        let begun = (begin_created().is_some(), push.exists(), m.lock().unwrap().character_soid());
        let kept = crate::social_hooks::has_side();
        match was {
            Some(v) => std::env::set_var("D1_PROFILE_PUSH_FILE", v),
            None => std::env::remove_var("D1_PROFILE_PUSH_FILE"),
        }
        assert_eq!((other, played, last), ((true, true), (true, false, CHR2), (true, false)));
        assert_eq!(begun, (true, false, CHR2));
        assert!(!kept, "the side store of the one who had this place");
    }

    /// A reward that waited for its turn while the player picked another Guardian: it works on that one's own profile.
    #[test]
    fn a_grant_that_waited_never_gives_a_guardian_the_others_profile() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let d = tempdir("grant-waited");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(two_guardians(&d.0, &[]))));
        let _k = KnobOn::new(m);
        let rewards = std::env::var_os("D1_REWARDS");
        std::env::set_var("D1_REWARDS", "1");
        let who = {
            let mut s = m.lock().unwrap();
            // Two profiles that differ: the first Guardian's has 900 XP.
            let p = s.record.characters[&soid_key(CHR)].profile.clone().unwrap();
            let mut o = crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801743", &p, "waited-in").unwrap();
            crate::progression::ensure_progressions(&mut o, &crate::progression::COMPLETION_PROGRESSIONS).unwrap();
            let p = crate::vendor::encode(&crate::vendor::oracle_path(), "0x80801743", &o, "waited-out").unwrap().0;
            let c = s.record.characters.get_mut(&soid_key(CHR)).unwrap();
            (c.profile, c.profile_object) = (Some(p), None);
            s.chr_mut().profile_object = None;
            assert_ne!(s.chr().profile, s.record.characters[&soid_key(CHR)].profile);
            format!("{:#018x}", s.identity().character)
        };
        let turn = crate::vendor::between_ops();
        let grant = std::thread::spawn(move || {
            TEST_STORE.with(|t| t.set(Some(m)));
            run_grant(m, &crate::rewards::remote::parse(&[&who, "0x00000000", "completed", "stacks=3159615086:50", "source=script"]).unwrap()).map(drop)
        });
        std::thread::sleep(std::time::Duration::from_millis(500));
        {
            let mut s = m.lock().unwrap();
            s.choose(CHR).unwrap();
            s.chr_mut().profile_object = None;
        }
        drop(turn);
        let done = grant.join().unwrap();
        match rewards {
            Some(v) => std::env::set_var("D1_REWARDS", v),
            None => std::env::remove_var("D1_REWARDS"),
        }
        done.unwrap();
        let s = m.lock().unwrap();
        let own = crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801743", s.chr().profile.as_ref().unwrap(), "waited-own").unwrap();
        assert_eq!(s.chr().profile_object.as_ref().map(|o| crate::progression::progressions(o).len()), Some(crate::progression::progressions(&own).len()));
        assert!(crate::progression::progressions(&own).len() >= crate::progression::COMPLETION_PROGRESSIONS.len());
    }

    /// The tutorial's rifle is one fixture item: a later Guardian gets it under an instance of its own.
    #[test]
    fn a_later_guardians_pickup_is_an_item_of_its_own() {
        let src = lab_sources();
        let d = tempdir("own-pickup");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &src))));
        const RIFLE: u64 = 0xD100_0000_0000_0401;
        let wire = [&[0xFFu8][..], &RIFLE.to_be_bytes(), &[0xFF]].concat();
        TEST_STORE.with(|t| t.set(Some(m)));
        made(&mut m.lock().unwrap(), &src);
        let first = (own_pickup_soid(RIFLE), own_pickup(RIFLE, wire.clone()));
        made(&mut m.lock().unwrap(), &src);
        let second = (own_pickup_soid(RIFLE), own_pickup(RIFLE, wire.clone()));
        TEST_STORE.with(|t| t.set(None));
        assert_eq!(first, (RIFLE, wire));
        assert_ne!(second.0, RIFLE);
        assert!(is_item_soid(&second.0.to_le_bytes()) && second.0 > FIRST_ITEM_SOID + 0x1000_0000);
        assert_eq!(second.1, [&[0xFFu8][..], &second.0.to_be_bytes(), &[0xFF]].concat());
        assert_eq!(own_pickup_soid(RIFLE), RIFLE, "without a store: the fixture's");
    }

    /// Between the 501 and the look's save the client may already fetch the profile: its table is filled by then.
    #[test]
    fn a_new_guardians_first_profile_has_the_completion_progressions() {
        use crate::progression::{layout, progressions, COMPLETION_PROGRESSIONS};
        let src = lab_sources();
        let d = tempdir("first-profile");
        let mut s = open(&d.0, &src);
        s.begin_created(&src);
        let before = s.chr().profile.clone();
        s.seed_starting_progressions(|_| anyhow::bail!("no codec"), |o| Ok(o.to_vec()));
        assert!(before.is_some() && s.chr().profile == before, "a failure leaves the profile as it was");
        s.seed_starting_progressions(|_| Ok(vec![0u8; layout::OBJECT_BYTES]), |o| Ok(o.to_vec()));
        let p = progressions(s.chr().profile.as_ref().unwrap());
        assert!(COMPLETION_PROGRESSIONS.iter().all(|id| p.get(id) == Some(&(0, 0, 0))), "{p:?}");
    }

    #[test]
    fn the_created_mark_lands_in_the_looks_save_not_before() {
        let src = lab_sources();
        let d = tempdir("race");
        let mut s = open(&d.0, &src);
        let g = s.begin_created(&src);
        assert!(s.any_created(), "the gate reports created at the 501");
        assert!(!Store::open(&d.0, ACCT, CHR, PROF, &src).unwrap().any_created(),
                "a kill before the look's save leaves a never-created account on disk");
        // The look's save: the mark and the look in one write.
        assert_eq!(s.generation(), g);
        s.finish_created();
        s.chr_mut().profile = Some(vec![9; 16]);
        s.save("created look").unwrap();
        let r = Store::open(&d.0, ACCT, CHR, PROF, &src).unwrap();
        assert!(r.chr().created && r.chr().profile == Some(vec![9; 16]));
        // start-over between the 501 and the look: the look thread's generation no longer matches.
        let mut s = open(&d.0, &src);
        let g = s.begin_created(&src);
        s.start_over(&src).unwrap();
        assert_ne!(s.generation(), g, "the look is discarded");
        assert!(!s.any_created(), "and the pending mark is gone");
    }

    #[test]
    fn a_record_with_progress_counts_as_created_and_a_fresh_one_does_not() {
        let src = lab_sources();
        let d = tempdir("progress");
        let mut s = open(&d.0, &src);
        assert!(!s.chr().has_progress() && !s.any_created());
        s.set_checkpoint(164, "step");
        assert!(s.any_created(), "an old record with play on it is not offered creation");
        s.start_over(&src).unwrap();
        s.set_profile(b"p", "control");
        assert!(s.any_created(), "a control edit is play");
        s.start_over(&src).unwrap();
        s.chr_mut().played = true;
        assert!(s.any_created());
        s.start_over(&src).unwrap();
        assert!(!s.any_created());
    }

    /// The mission-end watcher's `give` of the first ship comes with every run of the mission: who has it gets no second one.
    #[test]
    fn the_first_ship_is_given_once() {
        let d = tempdir("first-ship");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        m.lock().unwrap().chr_mut().items.clear();
        let before = holds_first_ship();
        let mut ship = vec![0u8; crate::rewards::item_instance::ELEMENT_BYTES];
        let hash = crate::rewards::ARCADIA_CLASS_JUMPSHIP;
        ship[ITEM_CONTENT..ITEM_CONTENT + 2].copy_from_slice(&crate::content::item_index(hash).unwrap().to_le_bytes());
        m.lock().unwrap().put_item(0xD100_0000_0000_0777, &ship);
        let given = run_command(Command::Give(hash, 1));
        TEST_STORE.with(|t| t.set(None));
        assert!(!before);
        assert!(given.unwrap().ends_with("none given"));
    }

    /// Ether Seeds used in a raid: its kills pay no XP, and the Glimmer all the same.
    #[test]
    fn a_raids_kills_pay_the_glimmer_of_a_races_consumable() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("raid-glimmer");
        let mut s = open(&d.0, &lab_sources());
        let mut object = vec![0u8; progression::layout::OBJECT_BYTES];
        object[progression::layout::COOLDOWNS + 8 * 15..][..8].copy_from_slice(&(unix_now() as i64 + 500).to_le_bytes());
        s.chr_mut().profile_object = Some(object);
        s.adjust_currency(GLIMMER_CONTENT, -5_000).unwrap(); // the fixture's is full
        let (who, before) = (s.identity(), s.currency(GLIMMER_CONTENT));
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        let raid = crate::tables::tables().activities.values().find(|a| a.type_name.contains("Raid")).unwrap().index;
        let was = std::env::var_os("D1_KILL_XP");
        std::env::set_var("D1_KILL_XP", "20");
        TEST_STORE.with(|t| t.set(Some(m)));
        let paid = crate::players::run_as(Some(who), || {
            let roster = std::env::var_os("D1_ROSTER_ACTIVITY");
            std::env::set_var("D1_ROSTER_ACTIVITY", "1");
            crate::players::note_activity(Some(raid));
            let paid = run_kill(m, &[crate::investment::husk::Kills { count: 200, of: vec![812], playlist: 0 }]);
            crate::players::note_activity(None);
            match roster {
                Some(v) => std::env::set_var("D1_ROSTER_ACTIVITY", v),
                None => std::env::remove_var("D1_ROSTER_ACTIVITY"),
            }
            paid
        });
        TEST_STORE.with(|t| t.set(None));
        match was {
            Some(v) => std::env::set_var("D1_KILL_XP", v),
            None => std::env::remove_var("D1_KILL_XP"),
        }
        assert!(m.lock().unwrap().currency(GLIMMER_CONTENT) > before, "{paid:?}");
    }

    /// A completion that levels the Guardian up queues the cards at the new level; XP inside a level, and
    /// a kill, queue the peer card alone with the experience bar moved. Needs the owned eboot (`D1_EBOOT`) for the native codec's schemas.
    #[test]
    fn a_level_up_sends_the_cards_again() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let d = tempdir("level-up");
        std::env::set_var("D1_PROFILE_PUSH_FILE", d.0.join("profile-push.bin"));
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        let _ = take_loadout_push();
        let set = run_command(Command::SetXp(0));
        let first = take_loadout_push();
        let same = run_command(Command::Xp(90));
        let bar = take_loadout_push();
        let was = std::env::var_os("D1_KILL_XP");
        std::env::set_var("D1_KILL_XP", "20");
        let killed = run_kill(m, &[crate::investment::husk::Kills { count: 3, of: vec![], playlist: 0 }]);
        match was {
            Some(v) => std::env::set_var("D1_KILL_XP", v),
            None => std::env::remove_var("D1_KILL_XP"),
        }
        let kill = take_loadout_push();
        // A grant's `xp=` (a finished patrol mission) moves it as well.
        let who = format!("{:#018x}", m.lock().unwrap().identity().character);
        let grant = ["0x00000000", "completed", "stacks=3159615086:50", "xp=250", "source=patrol"];
        let grant = crate::rewards::remote::parse(&[&[who.as_str()], &grant[..]].concat()).unwrap();
        let rewards = std::env::var_os("D1_REWARDS");
        std::env::set_var("D1_REWARDS", "1");
        let paid = run_grant(m, &grant);
        match rewards {
            Some(v) => std::env::set_var("D1_REWARDS", v),
            None => std::env::remove_var("D1_REWARDS"),
        }
        let mission = take_loadout_push();
        let still = card_follows_xp();
        let none = take_loadout_push();
        let up = run_command(Command::Complete(168));
        let pushed = take_loadout_push();
        let level = store_level(&m.lock().unwrap());
        TEST_STORE.with(|t| t.set(None));
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
        set.unwrap(); same.unwrap(); killed.unwrap(); up.unwrap();
        let object = |p: &[u8]| d1_rsat::decode(u32::from_str_radix(&PEER_TAG[2..], 16).unwrap(), p).unwrap().object;
        let part = |o: &[u8]| f32::from_le_bytes(o[PEER_LEVEL_PART_AT..PEER_LEVEL_PART_AT + 4].try_into().unwrap());
        let first = object(&first.expect("set-xp pushes").0);
        assert_eq!(part(&first), 0.0);
        let (bar, _, character) = bar.expect("XP inside a level moves the bar");
        assert!(character.is_empty(), "the character object, which re-equips the player, is not sent");
        let bar = object(&bar);
        assert_eq!(part(&bar), 0.1, "90 of the 900 XP to level 2");
        let mut same_but_bar = bar.clone();
        same_but_bar[PEER_LEVEL_PART_AT..PEER_LEVEL_PART_AT + 4].fill(0);
        assert_eq!(same_but_bar, first, "nothing but the bar changes");
        assert_eq!(part(&object(&kill.expect("three kills move the bar").0)), 150.0 / 900.0);
        assert!(paid.as_ref().unwrap().contains("XP +250: level 1 -> 1"), "{paid:?}");
        assert_eq!(part(&object(&mission.expect("so does a patrol mission").0)), 400.0 / 900.0);
        assert!(!still.unwrap() && none.is_none(), "no XP: nothing is sent");
        let peer = object(&pushed.expect("the level-up's cards").0);
        assert!(level.unwrap() > 1);
        assert_eq!(peer[0x30..0x34], level.unwrap().to_le_bytes());
    }

    /// The bar's card does not drop a swap that still waits, nor its character object.
    #[test]
    fn the_experience_bar_keeps_a_waiting_swap() {
        crate::players::run_as(Some(Identity { account: 0xD100_0000_0000_7A01, character: 0xD100_0000_0000_7A02, profile: 0xD100_0000_0000_7A03 }), || {
            queue_loadout_push(vec![1], 0x501, vec![2]).unwrap();
            queue_peer_push(vec![3], 0x501).unwrap();
            assert_eq!(take_loadout_push().map(|p| p.2), Some(vec![2]));
            queue_peer_push(vec![4], 0x501).unwrap();
            assert_eq!(take_loadout_push().map(|p| p.2), Some(Vec::new()));
        });
    }

    /// A rifle picked up mid-mission keeps its stat table (magazine, Optics) when the level-up sends
    /// the cards again. Needs the owned eboot (`D1_EBOOT`) for the native codec's schemas.
    #[test]
    fn a_level_up_after_a_pickup_keeps_the_weapons_stat_table() {
        level_up_after_a_pickup(None);
    }

    /// The same into an occupied primary slot: the old weapon's table does not stay.
    #[test]
    fn a_level_up_after_a_pickup_over_a_weapon_takes_the_new_ones_stats() {
        level_up_after_a_pickup(Some(5263));
    }

    fn level_up_after_a_pickup(held: Option<u16>) {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let d = tempdir("pickup-level");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        let tag = |t: &str| u32::from_str_radix(&t[2..], 16).unwrap();
        let entry = PEER_EQUIPMENT_AT + 64 * 6;
        let table = PEER_WEAPON_TABLES[0];
        // The card before: an empty primary slot and a table never written, or `held` and its table.
        let card = m.lock().unwrap().chr().roster.iter().find(|c| c.name.starts_with("f0t1-")).unwrap().payload.clone();
        let mut peer = d1_rsat::decode(tag(PEER_TAG), &card).unwrap().object;
        peer[entry + 8..entry + 12].fill(0xFF);
        peer[table..table + WEAPON_TABLE_BYTES].fill(0);
        if let Some(content) = held {
            write_equipment_entry(&mut peer[entry..entry + 64], 0xD100_0000_0000_0402, content, 1, 1);
            write_weapon_table(&mut peer[table..table + WEAPON_TABLE_BYTES], &fixture_weapon_stats(content).unwrap());
        }
        let empty = d1_rsat::encode(tag(PEER_TAG), &peer).unwrap().payload;
        for c in m.lock().unwrap().chr_mut().roster.iter_mut().filter(|c| c.name.starts_with("f0t1-")) {
            c.payload = empty.clone();
        }
        // The pickup: the Khvostov in the primary slot, its item (level 1) held and equipped in the
        // profile, so the table carries that item's own Attack (`D1_WEAPON_ATTACK`).
        write_equipment_entry(&mut peer[entry..entry + 64], 0xD100_0000_0000_0401, 3598, 19, 2364);
        let attack = {
            let mut s = m.lock().unwrap();
            let mut item = d1_rsat::decode(ITEM_ELEMENT_TAG, &s.chr().items[0].element).unwrap().object;
            item[..8].copy_from_slice(&0xD100_0000_0000_0401u64.to_le_bytes());
            item[0x24..0x26].copy_from_slice(&3598u16.to_le_bytes());
            let item = at_item_level(&d1_rsat::encode(ITEM_ELEMENT_TAG, &item).unwrap().payload, 1).unwrap();
            s.put_item(0xD100_0000_0000_0401, &item);
            let mut profile = match s.chr().profile_object.clone() {
                Some(p) => p,
                None => d1_rsat::decode(0x8080_1743, s.chr().profile.as_deref().unwrap()).unwrap().object,
            };
            let at = crate::progression::layout::EQUIPPED + 8 * 6;
            profile[at..at + 8].copy_from_slice(&0xD100_0000_0000_0401u64.to_le_bytes());
            s.chr_mut().profile_object = Some(profile);
            element_attack(&d1_rsat::decode(ITEM_ELEMENT_TAG, &item).unwrap().object).unwrap()
        };
        assert!(attack > 0, "a level 1 weapon has Attack");
        let saved = std::env::var_os("D1_WEAPON_ATTACK");
        std::env::set_var("D1_WEAPON_ATTACK", "1");
        let picked = grant_equipment(&d1_rsat::encode(tag(PEER_TAG), &peer).unwrap().payload);
        let leveled = set_card_level(2);
        let pushed = take_loadout_push();
        TEST_STORE.with(|t| t.set(None));
        match saved {
            Some(v) => std::env::set_var("D1_WEAPON_ATTACK", v),
            None => std::env::remove_var("D1_WEAPON_ATTACK"),
        }
        picked.unwrap();
        leveled.unwrap();
        let (peer, _, character) = pushed.expect("the level-up's cards");
        let mut want = vec![0u8; WEAPON_TABLE_BYTES];
        write_weapon_table(&mut want, &fixture_weapon_stats(3598).unwrap());
        set_table_attack(&mut want, attack);
        let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
        let peer = d1_rsat::decode(tag(PEER_TAG), &peer).unwrap().object;
        let character = d1_rsat::decode(tag(CARD_TAG), &character).unwrap().object;
        assert_eq!(&peer[table..table + WEAPON_TABLE_BYTES], &want[..], "peer view");
        assert_eq!(&character[table + shift..table + shift + WEAPON_TABLE_BYTES], &want[..], "character");
    }

    /// A loot grant that replaced `profile` via `set_profile` clears `profile_object` until
    /// `decode_later` lands. `grant_equipment` (and a following `set_card_level`) must still
    /// resolve the picked-up weapon's Attack and gear Light immediately instead of leaving
    /// Attack at 0 on the pickup cards.
    #[test]
    fn loot_grant_cards_keep_attack_and_light_before_async_profile_decode() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let d = tempdir("pickup-async-decode");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        let tag = |t: &str| u32::from_str_radix(&t[2..], 16).unwrap();
        let entry = PEER_EQUIPMENT_AT + 64 * 6;
        let table = PEER_WEAPON_TABLES[0];
        let card = m.lock().unwrap().chr().roster.iter().find(|c| c.name.starts_with("f0t1-")).unwrap().payload.clone();
        let mut peer = d1_rsat::decode(tag(PEER_TAG), &card).unwrap().object;
        peer[entry + 8..entry + 12].fill(0xFF);
        peer[table..table + WEAPON_TABLE_BYTES].fill(0);
        let empty = d1_rsat::encode(tag(PEER_TAG), &peer).unwrap().payload;
        for c in m.lock().unwrap().chr_mut().roster.iter_mut().filter(|c| c.name.starts_with("f0t1-")) {
            c.payload = empty.clone();
        }
        write_equipment_entry(&mut peer[entry..entry + 64], 0xD100_0000_0000_0401, 3598, 19, 2364);
        let (attack, want_light) = {
            let mut s = m.lock().unwrap();
            let mut item = d1_rsat::decode(ITEM_ELEMENT_TAG, &s.chr().items[0].element).unwrap().object;
            item[..8].copy_from_slice(&0xD100_0000_0000_0401u64.to_le_bytes());
            item[0x24..0x26].copy_from_slice(&3598u16.to_le_bytes());
            let item = at_item_level(&d1_rsat::encode(ITEM_ELEMENT_TAG, &item).unwrap().payload, 1).unwrap();
            s.put_item(0xD100_0000_0000_0401, &item);
            let mut profile = match s.chr().profile_object.clone() {
                Some(p) => p,
                None => d1_rsat::decode(0x8080_1743, s.chr().profile.as_deref().unwrap()).unwrap().object,
            };
            let at = crate::progression::layout::EQUIPPED + 8 * 6;
            profile[at..at + 8].copy_from_slice(&0xD100_0000_0000_0401u64.to_le_bytes());
            let expected_light = gear_light(&profile, |soid| {
                let wire = &s.chr().items.iter().find(|i| i.soid == soid)?.element;
                d1_rsat::decode(ITEM_ELEMENT_TAG, wire).ok().map(|d| d.object)
            })
            .expect("lab fixture profile has computable gear Light");
            let encoded_profile = d1_rsat::encode(0x8080_1743, &profile).unwrap().payload;
            // Exact state left by `note_loot_grant` before `decode_later` finishes:
            assert!(s.set_profile(&encoded_profile, "loot"));
            assert!(s.chr().profile_object.is_none());
            (element_attack(&d1_rsat::decode(ITEM_ELEMENT_TAG, &item).unwrap().object).unwrap(), expected_light)
        };
        assert!(attack > 0, "a level 1 weapon has Attack");
        let saved_atk = std::env::var_os("D1_WEAPON_ATTACK");
        let saved_light = std::env::var_os("D1_LIGHT_FROM_GEAR");
        std::env::set_var("D1_WEAPON_ATTACK", "1");
        std::env::set_var("D1_LIGHT_FROM_GEAR", "1");
        let picked = grant_equipment(&d1_rsat::encode(tag(PEER_TAG), &peer).unwrap().payload);
        let leveled = set_card_level(2);
        let pushed = take_loadout_push();
        TEST_STORE.with(|t| t.set(None));
        match saved_atk {
            Some(v) => std::env::set_var("D1_WEAPON_ATTACK", v),
            None => std::env::remove_var("D1_WEAPON_ATTACK"),
        }
        match saved_light {
            Some(v) => std::env::set_var("D1_LIGHT_FROM_GEAR", v),
            None => std::env::remove_var("D1_LIGHT_FROM_GEAR"),
        }
        let (pick_peer, pick_char) = picked.unwrap();
        leveled.unwrap();
        let (lvl_peer, _, lvl_char) = pushed.expect("the level-up's cards");
        let mut want = vec![0u8; WEAPON_TABLE_BYTES];
        write_weapon_table(&mut want, &fixture_weapon_stats(3598).unwrap());
        set_table_attack(&mut want, attack);
        let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
        for (label, p_bytes, c_bytes) in [("pickup", pick_peer, pick_char), ("level-up", lvl_peer, lvl_char)] {
            let p = d1_rsat::decode(tag(PEER_TAG), &p_bytes).unwrap().object;
            let c = d1_rsat::decode(tag(CARD_TAG), &c_bytes).unwrap().object;
            assert_eq!(&p[table..table + WEAPON_TABLE_BYTES], &want[..], "{label} peer view");
            assert_eq!(&c[table + shift..table + shift + WEAPON_TABLE_BYTES], &want[..], "{label} character");
            assert_eq!(p[PEER_LIGHT_AT..PEER_LIGHT_AT + 4], want_light.to_le_bytes(), "{label} peer light");
        }
    }

    /// Even when a loot grant delivers no profile update (only `put_item`), `grant_equipment`
    /// resolves the newly equipped weapon's Attack from the stored item element.
    #[test]
    fn grant_equipment_sets_weapon_attack_without_profile_update() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let d = tempdir("pickup-no-profile");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        let tag = |t: &str| u32::from_str_radix(&t[2..], 16).unwrap();
        let entry = PEER_EQUIPMENT_AT + 64 * 6;
        let table = PEER_WEAPON_TABLES[0];
        let card = m.lock().unwrap().chr().roster.iter().find(|c| c.name.starts_with("f0t1-")).unwrap().payload.clone();
        let mut peer = d1_rsat::decode(tag(PEER_TAG), &card).unwrap().object;
        peer[entry + 8..entry + 12].fill(0xFF);
        peer[table..table + WEAPON_TABLE_BYTES].fill(0);
        let empty = d1_rsat::encode(tag(PEER_TAG), &peer).unwrap().payload;
        for c in m.lock().unwrap().chr_mut().roster.iter_mut().filter(|c| c.name.starts_with("f0t1-")) {
            c.payload = empty.clone();
        }
        write_equipment_entry(&mut peer[entry..entry + 64], 0xD100_0000_0000_0401, 3598, 19, 2364);
        let attack = {
            let mut s = m.lock().unwrap();
            let mut item = d1_rsat::decode(ITEM_ELEMENT_TAG, &s.chr().items[0].element).unwrap().object;
            item[..8].copy_from_slice(&0xD100_0000_0000_0401u64.to_le_bytes());
            item[0x24..0x26].copy_from_slice(&3598u16.to_le_bytes());
            let item = at_item_level(&d1_rsat::encode(ITEM_ELEMENT_TAG, &item).unwrap().payload, 1).unwrap();
            s.put_item(0xD100_0000_0000_0401, &item);
            // Deliberately keep profile's primary slot empty (`0`) and clear `profile_object`.
            let mut profile = match s.chr().profile_object.clone() {
                Some(p) => p,
                None => d1_rsat::decode(0x8080_1743, s.chr().profile.as_deref().unwrap()).unwrap().object,
            };
            let at = crate::progression::layout::EQUIPPED + 8 * 6;
            profile[at..at + 8].fill(0);
            let encoded_profile = d1_rsat::encode(0x8080_1743, &profile).unwrap().payload;
            s.set_profile(&encoded_profile, "loot");
            element_attack(&d1_rsat::decode(ITEM_ELEMENT_TAG, &item).unwrap().object).unwrap()
        };
        let saved = std::env::var_os("D1_WEAPON_ATTACK");
        std::env::set_var("D1_WEAPON_ATTACK", "1");
        let picked = grant_equipment(&d1_rsat::encode(tag(PEER_TAG), &peer).unwrap().payload);
        TEST_STORE.with(|t| t.set(None));
        match saved {
            Some(v) => std::env::set_var("D1_WEAPON_ATTACK", v),
            None => std::env::remove_var("D1_WEAPON_ATTACK"),
        }
        let (pick_peer, pick_char) = picked.unwrap();
        let mut want = vec![0u8; WEAPON_TABLE_BYTES];
        write_weapon_table(&mut want, &fixture_weapon_stats(3598).unwrap());
        set_table_attack(&mut want, attack);
        let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
        let p = d1_rsat::decode(tag(PEER_TAG), &pick_peer).unwrap().object;
        let c = d1_rsat::decode(tag(CARD_TAG), &pick_char).unwrap().object;
        assert_eq!(&p[table..table + WEAPON_TABLE_BYTES], &want[..], "peer view");
        assert_eq!(&c[table + shift..table + shift + WEAPON_TABLE_BYTES], &want[..], "character");
    }

    #[test]
    fn start_over_is_refused_with_the_knob_off() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        std::env::remove_var("D1_CREATE_IF_NEW");
        let src = lab_sources();
        let d = tempdir("refuse");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &src))));
        m.lock().unwrap().chr_mut().created = true;
        TEST_STORE.with(|t| t.set(Some(m)));
        let r = run_command(Command::StartOver);
        TEST_STORE.with(|t| t.set(None));
        assert!(r.unwrap_err().to_string().contains("refused"));
        assert!(m.lock().unwrap().chr().created, "nothing changed");
    }

    #[test]
    fn roster_and_account_agree_in_both_states() {
        let src = lab_sources();
        let d = tempdir("agree");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &src))));
        let _k = KnobOn::new(m);
        let (acct, prof) = (ACCT, PROF);
        // Offered: the account lists zero characters and the roster is empty, together.
        assert!(crate::serves_no_characters(CHR));
        assert_eq!(crate::build_family_body(d1_bap::QUEUEZ_FAMILY_CHARACTER, acct, CHR, ""),
                   d1_bap::queuez_family3_empty_roster_body(acct));
        assert_eq!(crate::build_family_body(d1_bap::QUEUEZ_FAMILY_ACCOUNT, acct, CHR, ""),
                   d1_bap::queuez_family4_account_only_body(acct));
        // Created: one character in both, the pinned key, exactly what the knob-off path serves.
        m.lock().unwrap().mark_created().unwrap();
        assert!(!crate::serves_no_characters(CHR));
        let created = (crate::build_family_body(d1_bap::QUEUEZ_FAMILY_CHARACTER, acct, CHR, ""),
                       crate::build_family_body(d1_bap::QUEUEZ_FAMILY_ACCOUNT, acct, CHR, ""));
        std::env::remove_var("D1_CREATE_IF_NEW");
        assert_eq!(created, (crate::build_family_body(d1_bap::QUEUEZ_FAMILY_CHARACTER, acct, CHR, ""),
                             crate::build_family_body(d1_bap::QUEUEZ_FAMILY_ACCOUNT, acct, CHR, "")));
        let _ = prof;
    }

    #[test]
    fn a_second_players_501_does_not_change_the_own_players_served_soid() {
        let src = lab_sources();
        let d = tempdir("second-player");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &src))));
        let _k = KnobOn::new(m);
        let other = Identity { account: 0xD101_0000_0001_0001, character: 0xD101_0000_0001_0101, profile: 0xD101_0000_0001_0201 };
        crate::players::run_as(Some(other), || crate::latch_created(Some(other.character)));
        assert!(!crate::CHARACTER_CREATED.load(std::sync::atomic::Ordering::Relaxed));
        assert_eq!(crate::effective_character_soid(CHR), CHR);
        assert!(crate::serves_no_characters(CHR), "the own player is still offered creation");
        // Knob off: the latch stays process-wide, as before.
        std::env::remove_var("D1_CREATE_IF_NEW");
        crate::players::run_as(Some(other), || crate::latch_created(Some(other.character)));
        assert!(crate::CHARACTER_CREATED.load(std::sync::atomic::Ordering::Relaxed));
    }
    /// A new account's sign-on adopts the seeded profile; one that carries an activity record sets
    /// `current`, `started` and a completion, and none of that is play.
    #[test]
    fn adopting_the_seeded_profile_is_not_progress() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let src = lab_sources();
        let d = tempdir("adopt");
        let mut s = open(&d.0, &src);
        let mut active = profile_object();
        progression::start_activity(&mut active, 164).unwrap();
        s.set_profile(b"seed", "seed:D1_PROFILE_FILE");
        s.adopt_object(b"seed", active.clone()).unwrap();
        assert!(s.chr().current.is_some(), "the real adopt path recorded an activity in progress");
        let mut done = active;
        progression::complete_activity(&mut done, &s.curves, 164, s.rewards.0.get(&164), Some(0), 0).unwrap();
        s.set_profile(b"seed2", "seed:D1_PROFILE_FILE");
        s.adopt_object(b"seed2", done).unwrap();
        assert!(!s.chr().completions.is_empty());
        assert!(!s.chr().has_progress() && !s.any_created());
        s.save("signon").unwrap();
        let reopened = open(&d.0, &src);
        assert!(!reopened.any_created(), "still a new account after a restart");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(reopened)));
        std::env::set_var("D1_CREATE_IF_NEW", "1");
        std::env::remove_var("D1_EMPTY_ROSTER");
        TEST_STORE.with(|t| t.set(Some(m)));
        let offered = offers_creation();
        TEST_STORE.with(|t| t.set(None));
        std::env::remove_var("D1_CREATE_IF_NEW");
        assert_eq!(offered, Some(true));
    }

    /// A record saved before `played` existed: the same adopted fields that are not play on a new
    /// record are play on a legacy one (that responder served the character as the player's own).
    #[test]
    fn a_record_from_before_played_with_play_counts_as_created() {
        let src = lab_sources();
        let d = tempdir("legacy");
        let mut s = open(&d.0, &src);
        let mut active = profile_object();
        progression::start_activity(&mut active, 164).unwrap();
        s.set_profile(b"seed", "seed:D1_PROFILE_FILE");
        s.adopt_object(b"seed", active).unwrap();
        s.save("signon").unwrap();
        let path = s.path().unwrap().to_path_buf();
        assert!(!open(&d.0, &src).any_created(), "a new-format record: adopted fields are not play");
        let mut v: Value = serde_json::from_slice(&std::fs::read(&path).unwrap()).unwrap();
        for c in v["characters"].as_object_mut().unwrap().values_mut() {
            c.as_object_mut().unwrap().remove("played");
        }
        std::fs::write(&path, serde_json::to_vec(&v).unwrap()).unwrap();
        assert!(open(&d.0, &src).any_created(), "a legacy record with an activity on it was played");
        // A legacy record that only ever held its seed is still a new account.
        let d2 = tempdir("legacy-fresh");
        let mut fresh = open(&d2.0, &src);
        fresh.save("seeded").unwrap();
        let p2 = fresh.path().unwrap().to_path_buf();
        let mut v2: Value = serde_json::from_slice(&std::fs::read(&p2).unwrap()).unwrap();
        for c in v2["characters"].as_object_mut().unwrap().values_mut() {
            c.as_object_mut().unwrap().remove("played");
        }
        std::fs::write(&p2, serde_json::to_vec(&v2).unwrap()).unwrap();
        assert!(!open(&d2.0, &src).any_created());
    }

    /// `played` is set after a command succeeded, never by one that was refused.
    #[test]
    fn only_a_command_that_succeeded_marks_the_store_played() {
        let src = lab_sources();
        let d = tempdir("played-after");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &src))));
        TEST_STORE.with(|t| t.set(Some(m)));
        let refused = run_command(Command::Started(crate::rewards::remote::GrantTarget::Key(CHR), 0xDEAD_BEEF));
        let after_refused = m.lock().unwrap().chr().played;
        let ok = run_command(Command::Checkpoint(164, "step".into()));
        TEST_STORE.with(|t| t.set(None));
        assert!(refused.is_err());
        assert!(!after_refused, "a refused command is not play");
        ok.unwrap();
        assert!(m.lock().unwrap().chr().played, "a checkpoint is play");
    }

    #[test]
    fn the_no_look_mark_is_a_no_op_when_created_or_pending() {
        let src = lab_sources();
        let d = tempdir("noop");
        let mut s = open(&d.0, &src);
        let g = s.begin_created(&src);
        let rev = s.record.revision;
        s.mark_created().unwrap();
        assert_eq!((s.generation(), s.record.revision), (g, rev), "pending: nothing saved, generation kept");
        assert!(!s.chr().created);
        s.persist_created().unwrap();
        assert!(s.chr().created);
        let rev = s.record.revision;
        s.mark_created().unwrap();
        assert_eq!(s.record.revision, rev, "already created: no save");
    }
    #[test]
    fn item_pairs_parse_the_committed_table_format() {
        let t = parse_item_pairs("# provenance
content_index	stats
4	1:0,0:0
9	-
12	28:40, 21:50
");
        assert_eq!(t.get(&4), Some(&vec![(1, 0), (0, 0)]));
        assert_eq!(t.get(&9), Some(&vec![]), "- is an empty list");
        assert_eq!(t.get(&12), Some(&vec![(28, 40), (21, 50)]));
        assert_eq!(t.len(), 3, "the header line is skipped");
    }

    #[test]
    fn the_committed_tables_give_the_definitions_values() {
        // Thousand Yard Stare (content 5263): its +0x50 list carries Optics (28) = 40.
        let stats = fixture_weapon_stats(5263).expect("Thousand Yard Stare is in weapon-base-stats.tsv");
        assert!(stats.contains(&(28, 40)), "{stats:?}");
        assert!(stats.len() <= 16);
        // Khvostov (content 3598): dyes 5:6036, 6:6037; art 2364, weapon object 19 for every class.
        assert_eq!(fixture_default_dyes(3598), Some(vec![(5, 6036), (6, 6037)]));
        assert!(art_table_loaded(), "item-art-arrangement.tsv found from the crate folder");
        for class in 0..3u8 {
            assert_eq!(art_cache().lock().unwrap().get(&(3598, class)).copied(), Some((2364, 19)), "class {class}");
        }
        assert_eq!(art_slot_cache().lock().unwrap().get(&3598).copied(), Some(6), "a primary");
    }

    #[test]
    fn a_first_guardian_holds_the_created_seed_not_the_sessions() {
        let src = lab_sources();
        let geared = fixtures().join("characters/inventory").to_string_lossy().into_owned();
        let d = tempdir("first-seed");
        let mut s = open(&d.0, &Sources { inventory: Some(geared), ..src.clone() });
        let want = read_inventory(src.inventory.as_deref().unwrap(), src.item_soid_base).len();
        assert_ne!(s.chr().items.len(), want, "the session's seed is another one");
        s.begin_created(&src);
        assert_eq!(s.chr().items.len(), want);
    }

    #[test]
    fn a_created_guardian_is_seeded_from_the_created_fixtures_in_any_session() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let old = std::env::var_os("D1_CREATED_FIXTURES");
        std::env::remove_var("D1_CREATED_FIXTURES");
        assert_eq!(Sources::for_created().inventory, Sources::from_env().inventory, "unset: the session's own");
        let dir = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578/characters");
        std::env::set_var("D1_CREATED_FIXTURES", &dir);
        let src = Sources::for_created();
        match old { Some(v) => std::env::set_var("D1_CREATED_FIXTURES", v), None => std::env::remove_var("D1_CREATED_FIXTURES") }
        for p in [src.inventory, src.profile_file, src.roster_dir] {
            assert!(Path::new(&p.clone().unwrap()).exists(), "{p:?}");
        }
    }

    #[test]
    fn an_empty_weapon_entry_names_no_object() {
        let mut peer = vec![0u8; PEER_STRUCT];
        let at = |entry: usize| PEER_EQUIPMENT_AT + 64 * entry + 8;
        peer[at(6)..at(6) + 4].copy_from_slice(&[0x0E, 0x0E, 19, 0]); // Khvostov, object 19
        peer[at(7)..at(7) + 4].copy_from_slice(&[0xFF, 0xFF, 0, 0]); // empty, object 0 (the Ghost)
        peer[at(8)..at(8) + 4].copy_from_slice(&[0xFF; 4]);
        let mut want = peer.clone();
        want[at(7) + 2..at(7) + 4].fill(0xFF);
        assert_eq!(clear_empty_weapon_objects(&mut peer), 1);
        assert_eq!(peer, want, "only the empty entry's object changes");
        assert_eq!(clear_empty_weapon_objects(&mut peer), 0);
    }

    #[test]
    fn an_equipped_vehicle_naming_the_ghost_takes_its_definitions_object() {
        let mut peer = vec![0u8; PEER_STRUCT];
        let e = PEER_EQUIPMENT_AT + 64 * VEHICLE_ENTRY + 8;
        peer[e..e + 2].copy_from_slice(&6386u16.to_le_bytes());
        assert!(fill_vehicle_object(&mut peer));
        assert_eq!(peer[e + 2..e + 4], 189u16.to_le_bytes());
        assert!(!fill_vehicle_object(&mut peer), "filled once");
        for entry in [[0xF2, 0x18, 7, 0], [0xFF, 0xFF, 0, 0], [0, 0, 0, 0]] {
            peer[e..e + 4].copy_from_slice(&entry);
            assert!(!fill_vehicle_object(&mut peer));
            assert_eq!(peer[e..e + 4], entry, "an object already set, or no vehicle: left as it is");
        }
    }

    /// #2083: what a Guardian held once stays in the record, also from a save of before the list; the game is told with the knob.
    #[test]
    fn an_account_remembers_what_it_ever_held() {
        const EXOTIC: u16 = 5058; // the account's flag 1837
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        std::env::remove_var("D1_COLLECTIONS");
        let d = tempdir("acquired");
        let hold = |s: &mut Store, items: &[u16]| {
            let inventory = items.iter().map(|c| (0, *c, soid_key(1), 1)).collect();
            s.chr_mut().summary = Some(Summary { inventory, ..Default::default() });
        };
        let mut s = open(&d.0, &lab_sources());
        s.record.account.slots.clear();
        hold(&mut s, &[EXOTIC]);
        s.save("nobody made yet").unwrap();
        assert!(s.record.account.acquired.is_empty(), "the seed is nobody's");
        s.chr_mut().created = true;
        s.save("found").unwrap();
        assert_eq!(s.record.account.acquired, [1837].into());
        assert!(!s.acquired_due, "the game is not told without the knob");
        hold(&mut s, &[]);
        s.save("dismantled").unwrap();
        assert_eq!(open(&d.0, &lab_sources()).record.account.acquired, [1837].into(), "kept");
        // A save of before the list has no such field: filled from what it holds.
        std::env::set_var("D1_COLLECTIONS", "1");
        hold(&mut s, &[EXOTIC]);
        s.record.account.acquired.clear();
        let old = serde_json::to_value(&s.record).unwrap();
        assert!(old["account"].get("acquired").is_none());
        s.record = serde_json::from_value(old).unwrap();
        s.note_acquired();
        assert_eq!((&s.record.account.acquired, s.acquired_due), (&[1837].into(), true));
        std::env::remove_var("D1_COLLECTIONS");
    }

    /// #2090: a Calcified Fragment's byte, and no other, is set in the profile the game gets now and at each sign-on.
    #[test]
    fn a_found_fragment_is_set_in_the_profile() {
        let d = tempdir("fragment");
        let s = open(&d.0, &lab_sources());
        for sub in [1081u16, 1094, 1130] {
            let mut o = vec![0u8; layout::OBJECT_BYTES];
            edit_profile(&mut o, &parse_command(&format!("discovered {sub}")).unwrap(), &s).unwrap();
            let set: Vec<(usize, u8)> = o.iter().copied().enumerate().filter(|b| b.1 != 0).collect();
            assert_eq!(set, [(layout::COMPLETIONS + usize::from(sub), 2)]);
        }
    }

    /// #2090: a dead Ghost found once stays in the account's record, and the game is told of it with the knob.
    #[test]
    fn an_account_remembers_what_it_found() {
        const GHOST: u16 = 1225;
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        std::env::remove_var("D1_COLLECTIONS");
        let d = tempdir("found");
        let mut s = open(&d.0, &lab_sources());
        s.record.account.acquired.clear();
        assert!(s.note_found(GHOST));
        assert!(!s.note_found(GHOST) && !s.acquired_due, "once, and the game is not told without the knob");
        s.save("found").unwrap();
        std::env::set_var("D1_COLLECTIONS", "1");
        let mut s = open(&d.0, &lab_sources());
        assert!(s.record.account.acquired.contains(&GHOST), "kept");
        assert!(!s.note_found(GHOST) && s.note_found(GHOST + 1) && s.acquired_due, "a new one is pushed");
        std::env::remove_var("D1_COLLECTIONS");
        if d1_rsat::schemas().is_err() {
            eprintln!("SKIP: the selected executable is absent; set D1_EBOOT to an owned image");
            return;
        }
        // What the next sign-on's account says, through the game's own codec: this flag's byte is 2.
        let account = d1_bap::account_rsat(0xD100_0000_0000_0001, &[0xD100_0000_0000_0101], 0xD100_0000_0000_0201);
        let object = |a: &[u8]| d1_rsat::decode(crate::account_user_data::ACCOUNT_TAG, a).unwrap().object;
        let served = object(&crate::acquired::serve(account.clone(), crate::acquired::FIELD, crate::acquired::image(&[GHOST].into())));
        let changed: Vec<(usize, u8)> = object(&account).iter().zip(&served).enumerate().filter(|(_, (a, b))| a != b).map(|(i, (_, b))| (i, *b)).collect();
        assert_eq!(changed, [(0x383C + usize::from(GHOST), 2)]);
    }

    #[test]
    fn another_players_held_vehicle_opens_its_slot_at_signon() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        std::env::remove_var("D1_UNLOCK_SLOTS");
        let d = tempdir("unlock-other");
        let id = Identity { account: 0xD101_0000_0AAA_0001, character: 0xD101_0000_0AAA_0101, profile: 0xD101_0000_0AAA_0201 };
        let id = identity_for(&d.0, "friend", id).unwrap();
        let mut object = vec![0u8; layout::OBJECT_BYTES];
        for s in 0..layout::ITEM_SLOT_COUNT {
            let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * s;
            object[e..e + 2].copy_from_slice(&0xFFFFu16.to_le_bytes());
        }
        let e = layout::ITEM_SLOTS + layout::ITEM_SLOT_STRIDE * 143; // the vehicle bucket
        object[e..e + 2].copy_from_slice(&6386u16.to_le_bytes());
        let mut s = Store::open(&d.0, id.account, id.character, id.profile, &lab_sources()).unwrap();
        s.chr_mut().summary = Some(summarize(&object, &s.curves));
        s.chr_mut().profile_object = Some(object);
        s.save("a held vehicle behind a padlock").unwrap();
        let m = open_other(&d.0, &id).expect("a filed player's record opens");
        let sent = m.lock().unwrap().chr().profile_object.clone().unwrap();
        assert_eq!(sent[crate::store::PROFILE_COMPLETIONS + 613], 2);
    }

    #[test]
    fn a_weapons_table_takes_the_items_own_attack() {
        use crate::investment::snapshot::element as el;
        let attack = |level: i32, offset: i16| {
            let mut e = vec![0u8; 184];
            e[el::LEVEL..el::LEVEL + 4].copy_from_slice(&level.to_le_bytes());
            e[el::CURVE_OFFSET..el::CURVE_OFFSET + 2].copy_from_slice(&offset.to_le_bytes());
            element_attack(&e)
        };
        assert_eq!((attack(20, 0), attack(40, 0), attack(60, 0)), (Some(100), Some(200), Some(400)));
        assert_eq!(element_attack(&[0; 8]), None);
        let mut t = vec![0u8; WEAPON_TABLE_BYTES];
        write_weapon_table(&mut t, &[(28, 15), (ATTACK_KEY, 0)]);
        let mut other = t.clone();
        set_table_attack(&mut t, 400);
        other[12..16].copy_from_slice(&400u32.to_le_bytes());
        assert_eq!(t, other, "only the Attack entry changes");
        t.fill(0xFF);
        set_table_attack(&mut t, 400);
        assert!(t.iter().all(|b| *b == 0xFF), "no Attack entry: left as it is");
    }

    #[test]
    fn only_never_written_weapon_tables_are_filled() {
        let mut peer = vec![0u8; PEER_STRUCT];
        let entry = |slot: usize| PEER_EQUIPMENT_AT + 64 * (6 + slot) + 8;
        peer[entry(0)..entry(0) + 2].copy_from_slice(&3598u16.to_le_bytes()); // Khvostov, primary
        peer[entry(1)..entry(1) + 2].copy_from_slice(&5263u16.to_le_bytes()); // Thousand Yard Stare, special
        peer[entry(2)..entry(2) + 2].copy_from_slice(&5263u16.to_le_bytes());
        // The heavy table was written before (one entry, the rest 0xFF): it stays.
        let heavy = PEER_WEAPON_TABLES[2];
        write_weapon_table(&mut peer[heavy..heavy + WEAPON_TABLE_BYTES], &[(1, 7)]);
        let heavy_before = peer[heavy..heavy + WEAPON_TABLE_BYTES].to_vec();
        assert_eq!(fill_empty_weapon_tables(&mut peer), 2);
        let special = PEER_WEAPON_TABLES[1];
        let t = &peer[special..special + WEAPON_TABLE_BYTES];
        let pairs: Vec<(u8, u32)> = t.chunks(8).filter(|e| e[0] != 0xFF).map(|e| (e[0], u32::from_le_bytes(e[4..8].try_into().unwrap()))).collect();
        assert_eq!(pairs, fixture_weapon_stats(5263).unwrap(), "the special table is the definition's list, in order");
        assert_eq!(&peer[heavy..heavy + WEAPON_TABLE_BYTES], &heavy_before[..]);
        assert_eq!(fill_empty_weapon_tables(&mut peer), 0, "filled once");
    }
    #[test]
    fn the_geared_roster_cards_weapon_tables_are_filled_from_the_committed_table() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let card = std::fs::read(fixtures().join("characters/rosters-f0-geared/f0t1-d100000000000501.bin")).unwrap();
        let tag = u32::from_str_radix(&PEER_VIEW_TAG[2..], 16).unwrap();
        let mut peer = d1_rsat::decode(tag, &card).expect("native decode").object;
        // Observations of this fixture card, used as test targets: three weapons, three unwritten tables.
        for (slot, &t) in PEER_WEAPON_TABLES.iter().enumerate() {
            let e = PEER_EQUIPMENT_AT + 64 * (6 + slot) + 8;
            let content = u16::from_le_bytes([peer[e], peer[e + 1]]);
            assert!(content != 0 && content != 0xFFFF, "slot {slot} holds a weapon");
            assert!(fixture_weapon_stats(content).is_some_and(|s| !s.is_empty()), "content {content} is in the table");
            assert!(peer[t..t + WEAPON_TABLE_BYTES].iter().all(|b| *b == 0), "slot {slot} table unwritten");
        }
        assert_eq!(fill_empty_weapon_tables(&mut peer), 3);
        let special = PEER_WEAPON_TABLES[1];
        assert!(
            peer[special..special + WEAPON_TABLE_BYTES].chunks(8).any(|e| e[0] == 28 && e[4..8] != [0, 0, 0, 0]),
            "the special weapon carries Optics (28)"
        );
        let oracle = "unused: the native codec takes these";
        let served = card_with_level(oracle, "f0t1-d100000000000501.bin", &card, 1, None, None, &Default::default()).unwrap().expect("re-encoded");
        let back = d1_rsat::decode(tag, &served).expect("native decode").object;
        assert_eq!(&back[special..special + WEAPON_TABLE_BYTES], &peer[special..special + WEAPON_TABLE_BYTES], "served filled");
    }

    #[test]
    fn activity_dash_clears_the_current_activity() {
        assert_eq!(parse_command("activity -").unwrap(), Command::ClearActivity);
        assert_eq!(parse_command("activity 164").unwrap(), Command::Activity(164));
    }

    #[test]
    fn stale_perk_rebuild_is_discarded_after_newer_equip_or_character_switch() {
        let dir = tempdir("stale-perk-rebuild");
        let id = Identity { account: 0xD100_0000_0000_9901, character: 0xD100_0000_0000_9911, profile: 0xD100_0000_0000_9921 };
        let mut s = Store::open(&dir.0, id.account, id.character, id.profile, &Sources::default()).unwrap();
        s.chr_mut().roster.push(Card { name: "f0t1-d100000000000501.bin".into(), payload: vec![1, 2, 3] });
        let m = Mutex::new(s);
        crate::players::run_as(Some(id), || {
            let orig_gen = bump_loadout_generation();
            let orig_char = m.lock().unwrap().character_soid();
            // 1. Newer equip bumps generation while worker was running -> stale rebuild discarded.
            bump_loadout_generation();
            let committed = commit_perk_rebuild(&m, orig_char, orig_gen, 0, 0x501, vec![9, 9], vec![8, 8], false).unwrap();
            assert!(!committed, "stale rebuild after newer equip must be discarded");
            assert_eq!(m.lock().unwrap().chr().roster[0].payload, vec![1, 2, 3], "store untouched");
            assert!(take_loadout_push().is_none(), "no stale push queued");

            // 2. Character switch changes active character SOID -> stale rebuild discarded.
            let gen2 = current_loadout_generation();
            let committed_char = commit_perk_rebuild(&m, orig_char ^ 0xFF, gen2, 0, 0x501, vec![7, 7], vec![6, 6], false).unwrap();
            assert!(!committed_char, "stale rebuild after character switch must be discarded");
            assert_eq!(m.lock().unwrap().chr().roster[0].payload, vec![1, 2, 3], "store untouched");
            assert!(take_loadout_push().is_none(), "no stale push queued");

            // 3. Matching character + generation commits and queues push for this player only.
            let committed_ok = commit_perk_rebuild(&m, orig_char, gen2, 0, 0x501, vec![4, 5], vec![6, 7], false).unwrap();
            assert!(committed_ok, "fresh rebuild commits");
            assert_eq!(m.lock().unwrap().chr().roster[0].payload, vec![4, 5]);
            assert_eq!(take_loadout_push(), Some((vec![4, 5], 0x501, vec![6, 7])));
        });
    }

    /// #1677: what the client has is not sent again at the next border; a change of it is, and so is anything to another player.
    #[test]
    fn a_loadout_the_client_has_is_known_as_sent() {
        let player = |n: u64| Identity { account: 0xD100_0000_0000_9930 + n, character: 0xD100_0000_0000_9940 + n, profile: 0xD100_0000_0000_9950 + n };
        crate::players::run_as(Some(player(1)), || {
            assert!(!loadout_sent_already(&[1], &[2]), "nothing was sent yet: the first one goes out");
            queue_loadout_push(vec![1], 0x501, vec![2]).unwrap();
            assert!(loadout_sent_already(&[1], &[2]));
            assert!(!loadout_sent_already(&[1], &[3]) && !loadout_sent_already(&[4], &[2]), "a change goes out");
            // The experience bar alone changes the card.
            queue_peer_push(vec![5], 0x501).unwrap();
            assert!(loadout_sent_already(&[5], &[2]) && !loadout_sent_already(&[1], &[2]));
            forget_loadout_sent();
            assert!(!loadout_sent_already(&[5], &[2]), "a new sign-in begins anew");
            take_loadout_push();
        });
        crate::players::run_as(Some(player(2)), || assert!(!loadout_sent_already(&[5], &[2]), "each player has their own"));
    }

    #[test]
    fn loadout_pushes_are_isolated_per_player() {
        let a = Identity { account: 0xD100_0000_0000_AA01, character: 0xD100_0000_0000_AA11, profile: 0xD100_0000_0000_AA21 };
        let b = Identity { account: 0xD100_0000_0000_BB01, character: 0xD100_0000_0000_BB11, profile: 0xD100_0000_0000_BB21 };
        crate::players::run_as(Some(a), || {
            queue_loadout_push(vec![0xAA], 0x501, vec![0xA1]).unwrap();
        });
        crate::players::run_as(Some(b), || {
            assert!(take_loadout_push().is_none(), "player B must not receive player A's loadout push");
            queue_loadout_push(vec![0xBB], 0x502, vec![0xB1]).unwrap();
            assert_eq!(take_loadout_push(), Some((vec![0xBB], 0x502, vec![0xB1])));
        });
        crate::players::run_as(Some(a), || {
            assert_eq!(take_loadout_push(), Some((vec![0xAA], 0x501, vec![0xA1])));
        });
    }

    #[test]
    fn live_perk_rebuild_refuses_when_knob_is_off() {
        // With D1_LIVE_PERK_REBUILD unset (default), rebuild_equipped_perks_and_queue_push refuses.
        if std::env::var_os("D1_LIVE_PERK_REBUILD").is_none() {
            assert!(!live_perk_rebuild_enabled());
            assert!(rebuild_equipped_perks_and_queue_push().is_err());
        }
    }

    fn native_grid_input() -> crate::perks::ItemGridInput {
        crate::perks::ItemGridInput { grid: 1, active: vec![(0, 1)], roll: [0; 8] }
    }

    fn armor_slot(eq: usize) -> (usize, crate::perks::SlotInput<crate::perks::StatItemInput>) {
        (
            eq,
            crate::perks::SlotInput::Ready(crate::perks::StatItemInput {
                eq_idx: eq,
                grid: native_grid_input(),
                level: 40,
                curve_off: 0,
            }),
        )
    }

    fn all_ready_specs() -> crate::perks::NativePerkSpecs {
        use crate::perks::SlotInput;
        crate::perks::NativePerkSpecs {
            subclass: SlotInput::Ready(native_grid_input()),
            primary: SlotInput::Ready(native_grid_input()),
            special: SlotInput::Ready(native_grid_input()),
            heavy: SlotInput::Ready(native_grid_input()),
            armor: vec![armor_slot(1), armor_slot(2)],
        }
    }

    fn good_derived() -> crate::perks::DerivedPerks {
        let mut opt_words = [0u32; 16];
        opt_words[0] = 0x1122_3344;
        crate::perks::DerivedPerks {
            rows: Some(vec![(0, 2, opt_words)]),
            char_perks: vec![104, 101],
            every_ability: None,
            primary: Some(vec![412, 404]),
            special: Some(vec![543]),
            heavy: Some(vec![435, 438]),
            stats: vec![(1, 2800), (5, 131), (6, 332), (7, 266)],
            derived: vec![1, 2],
            weapon_stats: Default::default(),
        }
    }

    fn fresh_objects() -> (Vec<u8>, Vec<u8>) {
        let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
        let mut peer = vec![0x5Au8; 0x900];
        // general_stats (+0x838): Light=400 in slot 0, 0xFF sentinels elsewhere.
        for i in 0..16usize {
            peer[0x838 + 8 * i] = if i == 0 { 0 } else { 0xFF };
        }
        peer[0x83C..0x840].copy_from_slice(&400u32.to_le_bytes());
        (peer, vec![0x5Au8; 0x900 + shift])
    }

    fn u16_at(b: &[u8], at: usize) -> u16 {
        u16::from_le_bytes(b[at..at + 2].try_into().unwrap())
    }

    fn stat_of(buf: &[u8], base: usize, key: u8) -> Option<u32> {
        (0..16usize).find_map(|i| {
            let off = base + 8 * i;
            (buf[off] == key).then(|| u32::from_le_bytes(buf[off + 4..off + 8].try_into().unwrap()))
        })
    }

    #[test]
    fn apply_derived_perks_writes_all_four_perk_tables_and_derived_stats() {
        let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
        let (mut peer, mut char_obj) = fresh_objects();
        let n = apply_derived_perks(&good_derived(), &all_ready_specs(), &mut peer, Some(&mut char_obj)).unwrap();
        assert_eq!(n, 7);
        assert_eq!(peer[0x40], 2);
        assert_eq!(u32::from_le_bytes(peer[0x44..0x48].try_into().unwrap()), 0x1122_3344);
        assert_eq!(u16_at(&peer, 0x798), 104);
        assert_eq!(u16_at(&peer, 0x79C), 256, "unused padded with 256");
        assert_eq!(u16_at(&peer, 0x7D8), 412);
        assert_eq!(u16_at(&peer, 0x7DA), 404);
        assert_eq!(u16_at(&peer, 0x7F8), 543);
        assert_eq!(u16_at(&peer, 0x818), 435);
        for (k, want) in [(0u8, 400u32), (1, 2800), (5, 131), (6, 332), (7, 266)] {
            assert_eq!(stat_of(&peer, 0x838, k), Some(want), "peer stat {k}");
            assert_eq!(stat_of(&char_obj, 0x838 + shift, k), Some(want), "char_obj stat {k}");
        }
    }

    /// The client's own sum: the definition's stats and the active nodes', nothing at or below zero, Attack as it was.
    #[test]
    fn a_weapons_table_carries_what_its_nodes_add() {
        let base = [(11u8, 0u32), (0, 0), (28, 15), (18, 38), (20, 5)];
        let nodes = std::collections::BTreeMap::from([(29u8, 6i32), (28, 3), (18, 9), (20, -5)]);
        assert_eq!(with_node_stats(&base, &nodes, Some(370)), [(11, 370), (18, 47), (28, 18), (29, 6)]);

        // Written on both cards, and written again without adding up.
        let Some(weapon) = fixture_weapon_stats(7359).filter(|s| !s.is_empty()) else {
            eprintln!("skipped: no weapon stat table");
            return;
        };
        let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
        let (mut peer, mut char_obj) = (vec![0u8; 0xA40], vec![0u8; 0xA40 + shift]);
        let entry = PEER_EQUIPMENT_AT + 64 * 6;
        peer[entry + 8..entry + 10].copy_from_slice(&7359u16.to_le_bytes());
        write_weapon_table(&mut peer[0x838..0x8B8], &[]);
        write_weapon_table(&mut peer[0x8B8..0x938], &[(ATTACK_KEY, 370)]);
        let mut derived = good_derived();
        derived.weapon_stats[0] = Some(nodes);
        for _ in 0..2 {
            apply_derived_perks(&derived, &all_ready_specs(), &mut peer, Some(&mut char_obj)).unwrap();
        }
        let optics = weapon.iter().find(|(k, _)| *k == 28).unwrap().1;
        for (card, at) in [(&peer, 0x8B8), (&char_obj, 0x8B8 + shift)] {
            assert_eq!(stat_of(card, at, 29), Some(6), "the sight's own stat");
            assert_eq!(stat_of(card, at, 28), Some(optics + 3));
            assert_eq!(stat_of(card, at, ATTACK_KEY), Some(370));
        }
    }

    /// A slot holding nothing clears its table; a slot whose item failed to decode leaves it alone.
    #[test]
    fn weapon_tables_clear_only_for_an_empty_slot_never_for_a_failed_decode() {
        use crate::perks::SlotInput;
        let mut specs = all_ready_specs();
        specs.primary = SlotInput::Empty;
        specs.special = SlotInput::Failed;
        let (mut peer, mut char_obj) = fresh_objects();
        apply_derived_perks(&good_derived(), &specs, &mut peer, Some(&mut char_obj)).unwrap();
        assert_eq!(u16_at(&peer, 0x7D8), 256, "empty slot cleared");
        assert_eq!(u16_at(&peer, 0x7F8), 0x5A5A, "failed decode untouched");
        assert_eq!(u16_at(&peer, 0x818), 435, "the decoded heavy is written");
    }

    /// A weapon that was passed in must come back as a table; a missing one rejects the reply.
    #[test]
    fn a_decoded_weapon_with_no_table_in_the_reply_rejects_everything() {
        let mut r = good_derived();
        r.primary = None;
        let (mut peer, mut char_obj) = fresh_objects();
        let before = (peer.clone(), char_obj.clone());
        assert!(apply_derived_perks(&r, &all_ready_specs(), &mut peer, Some(&mut char_obj)).is_err());
        assert_eq!((peer, char_obj), before, "nothing written");
    }

    /// A failed armor item leaves the character perks and every stat record as they were.
    #[test]
    fn a_failed_armor_decode_leaves_character_perks_and_stats_untouched() {
        let mut specs = all_ready_specs();
        specs.armor.push((3, crate::perks::SlotInput::Failed));
        let (mut peer, mut char_obj) = fresh_objects();
        apply_derived_perks(&good_derived(), &specs, &mut peer, Some(&mut char_obj)).unwrap();
        assert_eq!(u16_at(&peer, 0x798), 0x5A5A, "character perks untouched");
        assert_eq!(stat_of(&peer, 0x838, 1), None, "no stat written");
        assert_eq!(stat_of(&peer, 0x838, 0), Some(400), "Light kept");
        assert_eq!(u16_at(&peer, 0x7D8), 412, "the weapon tables still follow their own items");
    }

    /// Stats need every equipped armor entry derived; a partial reply writes none.
    #[test]
    fn partially_derived_armor_writes_no_stats() {
        let mut r = good_derived();
        r.derived = vec![1];
        let (mut peer, mut char_obj) = fresh_objects();
        apply_derived_perks(&r, &all_ready_specs(), &mut peer, Some(&mut char_obj)).unwrap();
        assert_eq!(stat_of(&peer, 0x838, 1), None);
        assert_eq!(stat_of(&peer, 0x838, 5), None);
        // nothing equipped as armor: no stat is written either
        let mut specs = all_ready_specs();
        specs.armor = vec![(1, crate::perks::SlotInput::Empty)];
        let (mut peer, mut char_obj) = fresh_objects();
        apply_derived_perks(&good_derived(), &specs, &mut peer, Some(&mut char_obj)).unwrap();
        assert_eq!(stat_of(&peer, 0x838, 1), None);
    }

    #[test]
    fn a_full_stat_table_rejects_the_reply_without_a_partial_write() {
        let (mut peer, mut char_obj) = fresh_objects();
        for i in 1..16usize {
            peer[0x838 + 8 * i] = 40 + i as u8; // every record taken by other stats
        }
        let before = (peer.clone(), char_obj.clone());
        assert!(apply_derived_perks(&good_derived(), &all_ready_specs(), &mut peer, Some(&mut char_obj)).is_err());
        assert_eq!((peer, char_obj), before);
    }

    #[test]
    fn options_for_every_ability_fill_all_32_entries_and_mirror_to_the_character() {
        use crate::perks::{SlotInput, NO_SET};
        let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
        let words = |b: &[u8], base: usize| -> Vec<u32> {
            b[base + 0x194..base + 0x214].chunks_exact(4).map(|c| u32::from_le_bytes(c.try_into().unwrap())).collect()
        };
        let apply = |every: Option<Vec<u32>>, specs: &crate::perks::NativePerkSpecs, peer: &mut [u8], char_obj: &mut [u8]| {
            let mut derived = good_derived();
            derived.every_ability = every;
            apply_derived_perks(&derived, specs, peer, Some(char_obj)).unwrap();
        };
        let (mut peer, mut char_obj) = fresh_objects();
        apply(Some(vec![7, 7, 9]), &all_ready_specs(), &mut peer, &mut char_obj);
        let mut want = vec![NO_SET; 32];
        want[..3].copy_from_slice(&[7, 7, 9]);
        assert_eq!(words(&peer, 0), want);
        assert_eq!(words(&char_obj, shift), want);
        assert_eq!(peer[0x214], 0x5A, "nothing past the array");

        // Unequipped: every entry back to the default.
        apply(Some(Vec::new()), &all_ready_specs(), &mut peer, &mut char_obj);
        assert_eq!(words(&peer, 0), vec![NO_SET; 32]);
        assert_eq!(words(&char_obj, shift), vec![NO_SET; 32]);

        // Knob off, or an equipped item that did not decode: both objects keep their bytes.
        let mut failed = all_ready_specs();
        failed.armor.push((3, SlotInput::Failed));
        for (every, specs) in [(None, all_ready_specs()), (Some(vec![7]), failed)] {
            let (mut peer, mut char_obj) = fresh_objects();
            char_obj[0x194 + shift..0x214 + shift].fill(0x33);
            apply(every, &specs, &mut peer, &mut char_obj);
            assert_eq!(words(&peer, 0), vec![0x5A5A_5A5A; 32]);
            assert_eq!(words(&char_obj, shift), vec![0x3333_3333; 32]);
        }
    }

    #[test]
    fn native_apply_derived_perks_updates_f0t1_and_f3_consistently() {
        let (mut peer, mut char_obj) = fresh_objects();
        let shift = CHARACTER_EQUIPMENT_AT - PEER_EQUIPMENT_AT;
        let specs = crate::perks::NativePerkSpecs {
            subclass: crate::perks::SlotInput::Ready(crate::perks::ItemGridInput { grid: 10, active: vec![(0, 1)], roll: [0; 8] }),
            primary: crate::perks::SlotInput::Ready(crate::perks::ItemGridInput { grid: 20, active: vec![(0, 1)], roll: [0; 8] }),
            special: crate::perks::SlotInput::Empty,
            heavy: crate::perks::SlotInput::Empty,
            armor: vec![(
                1,
                crate::perks::SlotInput::Ready(crate::perks::StatItemInput {
                    eq_idx: 1,
                    grid: crate::perks::ItemGridInput { grid: 30, active: vec![(0, 1)], roll: [0; 8] },
                    level: 60,
                    curve_off: 0,
                }),
            )],
        };
        let mut opt_words = [0u32; 16];
        opt_words[0] = 0x1122_3344;
        let derived = crate::perks::DerivedPerks {
            rows: Some(vec![(0, 7, opt_words)]),
            char_perks: vec![42, 77],
            every_ability: None,
            primary: Some(vec![202]),
            special: None,
            heavy: None,
            stats: vec![(1, 400), (5, 95)],
            derived: vec![1],
            weapon_stats: Default::default(),
        };
        let count = apply_derived_perks(&derived, &specs, &mut peer, Some(&mut char_obj)).unwrap();
        assert_eq!(count, 3, "2 char perks + 1 primary perk");
        assert_eq!(peer[0x40], 7);
        assert_eq!(u16_at(&peer, 0x798), 42);
        assert_eq!(u16_at(&peer, 0x79A), 77);
        assert_eq!(u16_at(&peer, 0x7D8), 202);
        assert_eq!(u16_at(&peer, 0x7F8), 256, "empty special slot cleared to 256 sentinel");
        assert_eq!(stat_of(&peer, 0x838, 1), Some(400));
        assert_eq!(stat_of(&peer, 0x838, 5), Some(95));
        assert_eq!(&char_obj[0x40 + shift..0x194 + shift], &peer[0x40..0x194], "f3 mirrors f0t1 ability rows");
        assert_eq!(&char_obj[0x798 + shift..0x8B8 + shift], &peer[0x798..0x8B8], "f3 mirrors f0t1 perks & stats");
    }

    /// After a film the profile's reset waits for the client's 104, or for [`HOLD_FOR_104`]. Sent at once after the completion it
    /// was the one the client looked at: "unable to activity-chain", and it stayed in orbit.
    #[test]
    fn the_reset_after_an_activity_waits_for_the_clients_104_and_for_that_player_only() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let dir = std::env::temp_dir().join(format!("d1-hold-104-{}", std::process::id()));
        std::env::set_var("D1_PROFILE_PUSH_FILE", dir.join("profile-push.bin"));
        let as_ = |who, f: &dyn Fn() -> bool| crate::players::run_as(Some(who), f);
        let me = crate::players::primary();
        let other = Identity { account: 0xD100_0000_0000_EE01, character: 0xD100_0000_0000_EE11, profile: 0xD100_0000_0000_EE21 };
        assert!(!as_(me, &push_held_for_104) && !as_(me, &take_push_on_104), "nothing waits");
        crate::players::run_as(Some(me), hold_push_for_104);
        assert!(as_(me, &push_held_for_104));
        assert!(!as_(other, &push_held_for_104) && !as_(other, &take_push_on_104), "not the other player's");
        assert!(as_(me, &take_push_on_104) && !as_(me, &push_held_for_104) && !as_(me, &take_push_on_104), "the 104 takes it, once");
        // No 104: it goes as any other push does after a while, and with the 104 that comes all the same.
        let long_ago = std::time::Instant::now().checked_sub(HOLD_FOR_104).expect("the machine runs that long");
        crate::players::run_as(Some(me), || PUSH_ON_104.lock().unwrap().insert(profile_push_file(), long_ago));
        assert!(!as_(me, &push_held_for_104) && as_(me, &take_push_on_104));
        std::env::remove_var("D1_PROFILE_PUSH_FILE");
    }

    /// The push key is the same whether a thread has a player context or not, for the primary.
    #[test]
    fn a_talent_push_queued_with_no_context_reaches_the_primary_connection() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        std::thread::spawn(|| queue_loadout_push(vec![1], 0x501, vec![2]).unwrap()).join().unwrap();
        crate::players::run_as(Some(crate::players::primary()), || {
            assert!(push_waiting());
            assert_eq!(take_loadout_push(), Some((vec![1], 0x501, vec![2])));
        });
        // and the bare thread's generation is the primary's too
        let bare = std::thread::spawn(bump_loadout_generation).join().unwrap();
        crate::players::run_as(Some(crate::players::primary()), || assert_eq!(current_loadout_generation(), bare));
    }

    /// A second player's talent push (queued as that player) reaches that player only.
    #[test]
    fn a_second_players_talent_push_reaches_only_that_player() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let other = Identity { account: 0xD100_0000_0000_CC01, character: 0xD100_0000_0000_CC11, profile: 0xD100_0000_0000_CC21 };
        std::thread::spawn(move || crate::players::run_as(Some(other), || queue_loadout_push(vec![7], 0x777, vec![8]).unwrap()))
            .join()
            .unwrap();
        crate::players::run_as(Some(crate::players::primary()), || {
            assert!(take_loadout_push().is_none(), "the primary gets nothing");
        });
        crate::players::run_as(Some(other), || {
            assert!(push_waiting());
            assert_eq!(take_loadout_push(), Some((vec![7], 0x777, vec![8])));
            assert!(!push_waiting());
        });
    }

    /// Generations are per player too (equip/talent writers bump the current player's).
    #[test]
    fn loadout_generations_are_per_player() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let other = Identity { account: 0xD100_0000_0000_DD01, character: 0xD100_0000_0000_DD11, profile: 0xD100_0000_0000_DD21 };
        let a = crate::players::run_as(Some(other), || {
            bump_loadout_generation();
            bump_loadout_generation()
        });
        crate::players::run_as(Some(other), || assert_eq!(current_loadout_generation(), a));
        crate::players::run_as(Some(crate::players::primary()), || {
            let before = current_loadout_generation();
            bump_loadout_generation();
            assert_eq!(current_loadout_generation(), before + 1);
        });
        crate::players::run_as(Some(other), || assert_eq!(current_loadout_generation(), a, "unmoved by the primary"));
    }

    /// An equip bumps the generation under its store lock, with the write: a rebuild that
    /// snapshotted before the write is discarded at commit.
    #[test]
    fn a_rebuild_snapshotted_before_an_equip_write_is_discarded() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let dir = tempdir("equip-vs-rebuild");
        let id = Identity { account: 0xD100_0000_0000_9A01, character: 0xD100_0000_0000_9A11, profile: 0xD100_0000_0000_9A21 };
        let mut s = Store::open(&dir.0, id.account, id.character, id.profile, &Sources::default()).unwrap();
        s.chr_mut().roster.push(Card { name: "f0t1-d100000000000501.bin".into(), payload: vec![1] });
        let m = Mutex::new(s);
        crate::players::run_as(Some(id), || {
            let (orig_char, orig_gen) = (m.lock().unwrap().character_soid(), current_loadout_generation());
            // the equip's write, as follow_equip does it: payload and bump under one lock
            {
                let mut s = m.lock().unwrap();
                s.chr_mut().roster[0].payload = vec![2];
                bump_loadout_generation();
            }
            assert!(!commit_perk_rebuild(&m, orig_char, orig_gen, 0, 0x501, vec![9], vec![9], false).unwrap());
            assert_eq!(m.lock().unwrap().chr().roster[0].payload, vec![2], "the equip's card stays");
        });
    }

    /// A worker that panics must not leave the player's flag set.
    #[test]
    fn a_cleared_worker_flag_lets_the_next_request_start_one() {
        let other = Identity { account: 0xD100_0000_0000_9B01, character: 0xD100_0000_0000_9B11, profile: 0xD100_0000_0000_9B21 };
        crate::players::run_as(Some(other), || {
            assert!(note_rebuild_request(std::time::Duration::ZERO));
            assert!(!note_rebuild_request(std::time::Duration::ZERO));
            clear_rebuild_running();
            assert!(note_rebuild_request(std::time::Duration::ZERO));
            clear_rebuild_running();
        });
    }

    /// One worker per player: a request while one runs only moves the counter; the worker reruns once.
    #[test]
    fn rebuild_requests_keep_one_worker_per_player() {
        let other = Identity { account: 0xD100_0000_0000_EE01, character: 0xD100_0000_0000_EE11, profile: 0xD100_0000_0000_EE21 };
        let d = std::time::Duration::from_secs(1);
        crate::players::run_as(Some(other), || {
            assert!(note_rebuild_request(d), "the first request starts the worker");
            let (seen, _) = rebuild_round();
            assert!(!note_rebuild_request(d), "a worker is running: no second one");
            assert!(!note_rebuild_request(d));
            assert!(!finish_rebuild_round(seen), "newer requests: the worker runs another round");
            let (seen, _) = rebuild_round();
            assert!(finish_rebuild_round(seen), "no newer request: it ends");
            assert!(note_rebuild_request(d), "after it ended, the next request starts one again");
            let (seen, _) = rebuild_round();
            assert!(finish_rebuild_round(seen));
        });
        // another player's slot is its own
        let third = Identity { account: 0xD100_0000_0000_EF01, character: 0xD100_0000_0000_EF11, profile: 0xD100_0000_0000_EF21 };
        crate::players::run_as(Some(third), || {
            assert!(note_rebuild_request(d));
            let (seen, _) = rebuild_round();
            assert!(finish_rebuild_round(seen));
        });
    }

    #[test]
    fn effective_rating_and_card_levels_follow_exported_light_curve() {
        assert!((effective_rating(40, None) - 40.0).abs() < 1e-4);
        assert!((effective_rating(40, Some(180)) - 40.0).abs() < 1e-4, "below level 40 Light stays at character level");
        assert!((effective_rating(40, Some(200)) - 40.0).abs() < 1e-4);
        assert!((effective_rating(40, Some(260)) - 46.0).abs() < 1e-4, "260 Light boundary");
        assert!((effective_rating(40, Some(400)) - 60.0).abs() < 1e-4, "400 Light cap");

        let mut peer = vec![0u8; PEER_LIGHT_AT + 4];
        write_peer_level(&mut peer, Some(40), Some(400));
        assert_eq!(u32::from_le_bytes(peer[0x30..0x34].try_into().unwrap()), 40);
        assert!((f32::from_le_bytes(peer[0x38..0x3C].try_into().unwrap()) - 60.0).abs() < 1e-4);
        assert_eq!(u32::from_le_bytes(peer[PEER_LIGHT_AT..PEER_LIGHT_AT + 4].try_into().unwrap()), 400);

        let mut card = vec![0u8; 0x80];
        write_card_level(&mut card, Some(40), Some(260));
        assert_eq!(u32::from_le_bytes(card[0x68..0x6C].try_into().unwrap()), 40);
        assert!((f32::from_le_bytes(card[0x70..0x74].try_into().unwrap()) - 46.0).abs() < 1e-4);

        // With D1_LIGHT_FROM_GEAR unset, store_gear_light returns None so cards keep plain level.
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let saved = std::env::var_os("D1_LIGHT_FROM_GEAR");
        std::env::remove_var("D1_LIGHT_FROM_GEAR");
        let d = tempdir("light-knob-off");
        let s = open(&d.0, &lab_sources());
        assert_eq!(store_gear_light(&s), None);
        let mut plain_card = vec![0u8; 0x80];
        write_card_level(&mut plain_card, Some(40), store_gear_light(&s));
        assert!((f32::from_le_bytes(plain_card[0x70..0x74].try_into().unwrap()) - 40.0).abs() < 1e-4);
        match saved {
            Some(v) => std::env::set_var("D1_LIGHT_FROM_GEAR", v),
            None => std::env::remove_var("D1_LIGHT_FROM_GEAR"),
        }
    }

    /// `select_card_from_cards` writes the curve-derived rating at +0x70 when Light is supplied,
    /// and keeps the plain level when `D1_LIGHT_FROM_GEAR` is off (`store_gear_light` -> `None`).
    #[test]
    fn select_card_from_cards_applies_light_curve_rating_and_respects_knob() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let saved = std::env::var_os("D1_LIGHT_FROM_GEAR");
        let name = "f0t1-d100000000000501.bin";
        let f0 = std::fs::read(fixtures().join("characters/rosters-f0-tutorial").join(name)).unwrap();
        let decode = |tag: &str, p: &[u8]| d1_rsat::decode(u32::from_str_radix(&tag[2..], 16).unwrap(), p).expect("native decode").object;
        let cards = vec![(name.to_string(), f0)];
        const STORE_CHARACTER: u64 = 0xD100_0000_0000_0101;

        // With Light supplied (D1_LIGHT_FROM_GEAR=1 path): +0x68 stays 40, +0x70 becomes 60.0 (400 Light) / 46.0 (260 Light).
        let payload_400 = select_card_from_cards("unused: native codec", STORE_CHARACTER, &cards, Some(40), Some(400)).expect("derived 400");
        let card_400 = decode(SELECT_CARD_TAG, &payload_400);
        assert_eq!(u32::from_le_bytes(card_400[0x68..0x6C].try_into().unwrap()), 40);
        assert!((f32::from_le_bytes(card_400[0x70..0x74].try_into().unwrap()) - 60.0).abs() < 1e-4);

        let payload_260 = select_card_from_cards("unused: native codec", STORE_CHARACTER, &cards, Some(40), Some(260)).expect("derived 260");
        let card_260 = decode(SELECT_CARD_TAG, &payload_260);
        assert_eq!(u32::from_le_bytes(card_260[0x68..0x6C].try_into().unwrap()), 40);
        assert!((f32::from_le_bytes(card_260[0x70..0x74].try_into().unwrap()) - 46.0).abs() < 1e-4);

        // With D1_LIGHT_FROM_GEAR off: store_gear_light yields None, so +0x70 stays at plain level 40.0.
        std::env::remove_var("D1_LIGHT_FROM_GEAR");
        let d = tempdir("select-card-knob-off");
        let s = open(&d.0, &lab_sources());
        let light_off = store_gear_light(&s);
        assert_eq!(light_off, None);
        let payload_off = select_card_from_cards("unused: native codec", STORE_CHARACTER, &cards, Some(40), light_off).expect("derived off");
        let card_off = decode(SELECT_CARD_TAG, &payload_off);
        assert_eq!(u32::from_le_bytes(card_off[0x68..0x6C].try_into().unwrap()), 40);
        assert!((f32::from_le_bytes(card_off[0x70..0x74].try_into().unwrap()) - 40.0).abs() < 1e-4);

        match saved {
            Some(v) => std::env::set_var("D1_LIGHT_FROM_GEAR", v),
            None => std::env::remove_var("D1_LIGHT_FROM_GEAR"),
        }
    }

    /// A gear change while a follow builds its objects: the write is dropped. The follow is held at its
    /// first decode, after it has read the card, by the decode cache's lock. Needs `D1_EBOOT`.
    #[test]
    fn a_follow_overtaken_by_a_gear_change_writes_the_old_item_nowhere() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        use d1_bap::character_lifecycle::{LOOK_AT, LOOK_BYTES};
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("overtaken-follow");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        let look: [u8; LOOK_BYTES] = stored_peer_object().expect("the fixture card decodes")[LOOK_AT..LOOK_AT + LOOK_BYTES].try_into().unwrap();
        let (instance, was) = peer_equipped_entry(1).unwrap();
        assert!(instance != 0 && was != 1065, "the helmet entry holds another content");
        let at = crate::progression::layout::EQUIPPED + 8;
        {
            let mut s = m.lock().unwrap();
            let (character, _) = character_or_derived(&s, &crate::vendor::oracle_path()).unwrap();
            s.chr_mut().character = Some(character);
            s.put_item(instance, &[0]); // the art comes from the committed table
            let mut profile = vec![0u8; crate::progression::layout::OBJECT_BYTES];
            profile[at..at + 8].copy_from_slice(&instance.to_le_bytes());
            s.chr_mut().profile_object = Some(profile);
        }
        let held = decoded_cache().lock().unwrap_or_else(|e| e.into_inner());
        let follow = std::thread::spawn(move || {
            TEST_STORE.with(|t| t.set(Some(m)));
            follow_equips(&[(instance, 1065, 1)], Some(look))
        });
        // Long enough to reach the held decode; a slower thread passes by dropping the item up front.
        std::thread::sleep(std::time::Duration::from_secs(1));
        m.lock().unwrap().chr_mut().profile_object.as_mut().unwrap()[at..at + 8].copy_from_slice(&(instance + 0x100).to_le_bytes());
        drop(held);
        follow.join().unwrap().expect("the look is still written");
        assert_eq!(peer_equipped_entry(1), Some((instance, was)), "the unequipped helmet was not written");
        take_loadout_push();
        TEST_STORE.with(|t| t.set(None));
    }

    /// The seed cards' dye blocks are all zero: the card is sent with the items' own colours.
    #[test]
    fn a_card_is_sent_with_dyes_on_every_held_entry() {
        let mut card = vec![0u8; 0xA48];
        let entry = |i: usize| PEER_EQUIPMENT_AT + 64 * i;
        // helmet, primary weapon, an entry dyed before, and one with no instance
        for (i, soid, content) in [(1usize, 1u64, 6514u16), (6, 2, 5043), (2, 3, 5942), (3, 0, 3886)] {
            card[entry(i)..entry(i) + 8].copy_from_slice(&soid.to_le_bytes());
            card[entry(i) + 8..entry(i) + 10].copy_from_slice(&content.to_le_bytes());
        }
        write_entry_dyes(&mut card[entry(2)..entry(2) + 64], &[(0, 42)]);
        card[entry(SHADER_ENTRY) + 8..entry(SHADER_ENTRY) + 10].copy_from_slice(&0xFFFFu16.to_le_bytes());
        finish_weapon_tables(&mut card, 0, &Default::default());
        let dyes = |card: &[u8], i: usize| entry_dyes_block(card, entry(i));
        let written = |d: &[(u8, u16)]| {
            let mut e = [0u8; 64];
            write_entry_dyes(&mut e, d);
            e[EQUIPMENT_DYES_AT..].to_vec()
        };
        assert_eq!(dyes(&card, 1), written(&[(0, 7917), (1, 7918), (2, 7919)]), "the helmet's own");
        assert_eq!(dyes(&card, 6), written(&[(5, 8086), (6, 8087)]), "the weapon's own");
        assert_eq!(dyes(&card, 2), written(&[(0, 42)]), "a written block stays");
        assert_eq!(dyes(&card, 3), vec![0; 24], "no instance, no dyes");
        // A shader (content 4 lists channels 2, 1, 0) goes over the armour, not the weapon.
        let mut shaded = card.clone();
        for i in [1usize, 6] {
            shaded[entry(i) + EQUIPMENT_DYES_AT..entry(i) + 64].fill(0);
        }
        shaded[entry(SHADER_ENTRY)..entry(SHADER_ENTRY) + 8].copy_from_slice(&4u64.to_le_bytes());
        shaded[entry(SHADER_ENTRY) + 8..entry(SHADER_ENTRY) + 10].copy_from_slice(&4u16.to_le_bytes());
        finish_weapon_tables(&mut shaded, 0, &Default::default());
        let over: Vec<(u8, u16)> = [(0u8, 7917u16), (1, 7918), (2, 7919)].iter()
            .map(|&(ch, own)| (ch, if dye_locked(6514, ch) { own } else { u16::from(ch) })).collect();
        assert_eq!(dyes(&shaded, 1), written(&over));
        assert_eq!(dyes(&shaded, 6), written(&[(5, 8086), (6, 8087)]));
    }

    fn entry_dyes_block(card: &[u8], at: usize) -> Vec<u8> {
        card[at + EQUIPMENT_DYES_AT..at + 64].to_vec()
    }

    /// #1391: a saved Hunter whose stored card is still the stand-in Titan's gets the Hunter's look,
    /// subclass and armour (the same instances, other contents) in one write; then it is right, and
    /// nothing more is asked. An unknown class changes nothing. Needs the owned eboot (`D1_EBOOT`).
    #[test]
    fn a_stand_in_card_takes_the_guardians_class_and_armour() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        use d1_bap::character_lifecycle::{LOOK_AT, LOOK_BYTES};
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let d = tempdir("stand-in-card");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        let card = || m.lock().unwrap().chr().roster.iter().find(|c| c.name.starts_with("f0t1-")).unwrap().payload.clone();
        let stand_in = card();
        let before = stored_peer_object().expect("the fixture card decodes");
        assert_eq!(profile_class(&before), Some(0), "the stand-in card is a Titan's");

        // The stored Hunter: the card's own instances, with the retail kit's contents.
        let kit_file = fixtures().join("characters/starting-kit-retail.tsv");
        let kit = crate::character_create::parse_kit(&std::fs::read_to_string(kit_file).unwrap());
        let wants: Vec<(u8, u16)> = kit[&1].iter().copied().filter(|w| (0x07..=0x0B).contains(&w.0)).chain([(SUBCLASS_BUCKET, STARTING_SUBCLASS[1])]).collect();
        let mut profile = vec![0u8; crate::progression::layout::OBJECT_BYTES];
        let mut look = [0u8; LOOK_BYTES];
        // Every field filled (the shape of the creation request's own test vector).
        for (at, b) in look.iter_mut().enumerate().skip(4).take(0x1A) {
            *b = [4u8, 1, 3, 2][at % 4];
        }
        look[..3].copy_from_slice(&[1, 1, 1]);
        look[9] = 0; // the block's pad
        assert!(write_look(&mut profile, &look));
        let mut follow = Vec::new();
        for &(b, content) in &wants {
            let index = crate::vendor::equipped_index(b).unwrap();
            let (instance, was) = peer_equipped_entry(index).unwrap();
            assert!(instance != 0 && was != content, "entry {index}: the stand-in holds other content");
            m.lock().unwrap().put_item(instance, &[0]); // the art comes from the committed table
            follow.push((instance, content, index));
        }
        assert_eq!(peer_card_look_fix(&profile), None, "not marked created and no subclass to agree: unknown");
        assert_eq!(card(), stand_in, "unknown class changes nothing");
        m.lock().unwrap().chr_mut().created = true;
        assert_eq!(peer_card_look_fix(&profile), Some(look));

        follow_equips(&follow, Some(look)).expect("follows");
        decoded_cache().lock().unwrap().clear(); // what the codec kept, not what was written
        let after = stored_peer_object().unwrap();
        assert_eq!(after[LOOK_AT..LOOK_AT + LOOK_BYTES], look);
        for &(instance, content, index) in &follow {
            assert_eq!(peer_equipped_entry(index), Some((instance, content)), "entry {index}");
            let art = PEER_EQUIPMENT_AT + 64 * index + 0x0C;
            assert_eq!(after[art..art + 2], art_row(content, 1).unwrap().0.to_le_bytes(), "entry {index}: the Hunter's art");
        }
        let right = card();
        assert_eq!(peer_card_look_fix(&profile), None, "the card has the class now");
        assert_eq!(card(), right, "a right card is left byte-identical");
        // A created Titan shares the stand-in's class, not its face.
        let mut titan = after.clone();
        titan[LOOK_AT + 2] = 0;
        titan[LOOK_AT + 4] ^= 1;
        assert!(peer_card_look_fix(&titan).is_some(), "another class");
        let mut face = after.clone();
        face[LOOK_AT + 4] ^= 1;
        assert_eq!(peer_card_look_fix(&face).map(|l| l[4]), Some(face[LOOK_AT + 4]), "the same class with another face");
        m.lock().unwrap().chr_mut().created = false;
        assert_eq!(peer_card_look_fix(&face), None, "not marked created: a face alone proves nothing");
        take_loadout_push();
        TEST_STORE.with(|t| t.set(None));
    }

    /// The peer view's gear follows the created class: the kit's items land in the entries their
    /// own definitions name, keep the served instance, take the class's arrangement, and an empty
    /// entry stays empty. (Built on a synthetic view: the codec needs the game's executable.)
    #[test]
    fn the_class_kit_lands_on_the_peer_cards_equipment() {
        let mut card = vec![0u8; 2632];
        for i in 0..PEER_EQUIP_SLOTS {
            let at = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * i;
            card[at..at + 8].copy_from_slice(&(0xd100_0000_0000_0300u64 + i as u64).to_le_bytes());
            card[at + 8..at + 10].copy_from_slice(&6514u16.to_le_bytes());
            card[at + 0x0C..at + 0x0E].copy_from_slice(&3362u16.to_le_bytes());
        }
        // Entry 12 (the emblem) empty on the served card.
        let e12 = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * 12;
        card[e12 + 8..e12 + 10].copy_from_slice(&0xFFFFu16.to_le_bytes());
        // Hunter: helmet 16, gauntlets 10, chest 12, legs 18, class item 14, Ghost 862, emblem 829, Gunslinger 709.
        let wants = [(0x07, 16u16), (0x08, 10), (0x09, 12), (0x0A, 18), (0x0B, 14), (0x0E, 862), (0x19, 829), (0x06, 709)];
        let events = apply_kit_to_card(&mut card, 1, &wants);
        let at = |o: usize| PEER_EQUIP_AT + PEER_EQUIP_STRIDE * o;
        let content = |o: usize| u16::from_le_bytes([card[at(o) + 8], card[at(o) + 9]]);
        let art = |o: usize| u16::from_le_bytes([card[at(o) + 0x0C], card[at(o) + 0x0D]]);
        assert_eq!(content(0), 709, "the Gunslinger replaces the Striker");
        assert_eq!(content(1), 16);
        assert_eq!(content(2), 10);
        assert_eq!(content(3), 12);
        assert_eq!(content(4), 18);
        assert_eq!(content(5), 14);
        assert_eq!(content(11), 862);
        assert_eq!(content(12), 0xFFFF, "an entry the served card leaves empty stays empty");
        // The Hunter helmet's arrangement is the table's class-1 row, not the Titan's.
        assert_eq!(Some(art(1)), art_row(16, 1).map(|r| r.0));
        assert_eq!(art_row(16, 1), Some((8, 1)), "the Hunter helmet: arrangement 8, equipped ordinal 1");
        // The instance of each entry is kept.
        assert_eq!(&card[at(2)..at(2) + 8], &(0xd100_0000_0000_0302u64).to_le_bytes());
        assert!(events.iter().any(|e| e.contains("entry 12 is empty")));
        // The untouched entries keep what they had.
        assert_eq!(content(7), 6514);
    }

    /// A pickup leaves a Hunter its own armour and subclass and gives it the weapon; a Titan takes
    /// the grant's whole list.
    #[test]
    fn a_pickup_keeps_a_hunters_gear() {
        let entry = |list: &mut Vec<u8>, o: usize, content: u16| {
            list[64 * o + 8..64 * o + 10].copy_from_slice(&content.to_le_bytes());
        };
        let mut hunter = vec![0u8; EQUIPMENT_BYTES];
        let mut grant = vec![0u8; EQUIPMENT_BYTES];
        for o in 0..20 {
            entry(&mut hunter, o, 0xFFFF);
            entry(&mut grant, o, 0xFFFF);
        }
        entry(&mut hunter, 0, 709);
        entry(&mut hunter, 1, 16);
        entry(&mut grant, 0, 710);
        entry(&mut grant, 1, 1065);
        entry(&mut grant, 6, 3598);
        let merged = grant_list_for_class(&hunter, &grant, 1, false);
        let content = |l: &[u8], o: usize| u16::from_le_bytes([l[64 * o + 8], l[64 * o + 9]]);
        assert_eq!(content(&merged, 0), 709, "the subclass stays the Hunter's");
        assert_eq!(content(&merged, 1), 16, "the helmet stays the Hunter's");
        assert_eq!(content(&merged, 6), 3598, "the rifle arrives");
        assert_eq!(grant_list_for_class(&hunter, &grant, 0, false), grant, "a shared Titan takes the grant's list");
    }

    /// Each class's own kit (the retail starting kit plus its starting subclass) lands on the card the
    /// way the Hunter's does: every item in the entry its definition names, the content set, the
    /// arrangement that class's row gives. Titan and Warlock were untested before.
    #[test]
    fn each_class_kit_lands_on_the_peer_cards_equipment() {
        let kit = crate::character_create::parse_kit(include_str!("../../../../fixtures/56578/characters/starting-kit-retail.tsv"));
        for class in 0u8..3 {
            let mut card = vec![0u8; 2632];
            for i in 0..PEER_EQUIP_SLOTS {
                let at = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * i;
                card[at..at + 8].copy_from_slice(&(0xd100_0000_0000_0300u64 + i as u64).to_le_bytes());
                card[at + 8..at + 10].copy_from_slice(&6514u16.to_le_bytes());
                card[at + 0x0C..at + 0x0E].copy_from_slice(&3362u16.to_le_bytes());
            }
            let mut wants: Vec<(u8, u16)> = kit[&class].iter().copied().filter(|(b, _)| CLASS_KIT_BUCKETS.contains(b)).collect();
            wants.push((SUBCLASS_BUCKET, STARTING_SUBCLASS[class as usize]));
            let events = apply_kit_to_card(&mut card, class, &wants);
            assert!(!events.iter().any(|e| e.contains("no art-arrangement row")), "class {class}: {events:?}");
            let mut landed = 0;
            for &(_, content) in &wants {
                let (arrangement, ordinal) = art_row(content, class).unwrap_or_else(|| panic!("class {class}: content {content} has no art row"));
                let at = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * ordinal as usize;
                assert_eq!(u16::from_le_bytes([card[at + 8], card[at + 9]]), content, "class {class}: content {content} in entry {ordinal}");
                assert_eq!(u16::from_le_bytes([card[at + 0x0C], card[at + 0x0D]]), arrangement, "class {class}: arrangement of {content}");
                assert_eq!(&card[at..at + 8], &(0xd100_0000_0000_0300u64 + ordinal as u64).to_le_bytes(), "the instance is kept");
                landed += 1;
            }
            assert!(landed >= 7, "class {class}: armour, class item, Ghost and subclass all landed ({landed})");
        }
    }

    const SEED_GEAR: [u16; 5] = [6514, 5942, 3886, 5946, 5879];

    /// A seed-like peer card: seed gear in every armour/class item/Ghost/emblem entry, a weapon (111)
    /// and a subclass (222) elsewhere.
    fn seed_like_card() -> Vec<u8> {
        let mut card = vec![0u8; 2632];
        for i in 0..PEER_EQUIP_SLOTS {
            let at = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * i;
            card[at..at + 8].copy_from_slice(&(0xd100_0000_0000_0300u64 + i as u64).to_le_bytes());
            let c = if blankable_ordinals().contains(&i) { SEED_GEAR[i % SEED_GEAR.len()] } else { 333 };
            card[at + 8..at + 10].copy_from_slice(&c.to_le_bytes());
        }
        for (b, c) in [(0x02u8, 111u16), (0x03, 111), (0x04, 111), (SUBCLASS_BUCKET, 222)] {
            let at = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * crate::vendor::equipped_index(b).unwrap();
            card[at + 8..at + 10].copy_from_slice(&c.to_le_bytes());
        }
        card
    }

    fn blankable_ordinals() -> Vec<usize> {
        CLASS_KIT_BUCKETS.iter().filter_map(|&b| crate::vendor::equipped_index(b)).collect()
    }

    fn card_entries(card: &[u8]) -> Vec<(u64, u16)> {
        (0..PEER_EQUIP_SLOTS).map(|i| {
            let at = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * i;
            (u64::from_le_bytes(card[at..at + 8].try_into().unwrap()), u16::from_le_bytes([card[at + 8], card[at + 9]]))
        }).collect()
    }

    /// The production swap-and-blank ([`apply_kit_to_card`] then [`blank_unkitted_card_gear`]) on a
    /// seed-like card: the kit's contents are on it, none of the seed's gear is, and the weapons and
    /// subclass are never blanked. A class with no kit leaves the card as it was.
    #[test]
    fn a_created_card_carries_the_class_kit_and_none_of_the_seed_gear() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let kit_file = fixtures().join("characters/starting-kit-retail.tsv");
        std::env::set_var("D1_STARTING_KIT", &kit_file);
        for class in 0u8..3 {
            let wants = class_kit(class);
            assert!(!wants.is_empty(), "class {class} has a kit");
            let mut card = seed_like_card();
            apply_kit_to_card(&mut card, class, &wants);
            blank_unkitted_card_gear(&mut card, class, &wants);
            let entries = card_entries(&card);
            for &(_, c) in &wants {
                assert!(entries.iter().any(|e| e.1 == c), "class {class}: kit content {c} is on the card");
            }
            for (i, (soid, content)) in entries.iter().enumerate() {
                assert!(!SEED_GEAR.contains(content), "class {class}: entry {i} still holds seed gear {content} (soid {soid:#x})");
                if !blankable_ordinals().contains(&i) && i != 0 && !(6..=8).contains(&i) {
                    assert_eq!(*content, 333, "class {class}: entry {i} outside the kit buckets is untouched");
                }
            }
            for b in [0x02u8, 0x03, 0x04] {
                assert_eq!(entries[crate::vendor::equipped_index(b).unwrap()].1, 111, "class {class}: weapon bucket {b:#x} untouched");
            }
            let sub = entries[0].1;
            assert!(sub != 0xFFFF, "class {class}: the subclass entry is never blanked");
        }
        // A kit that names nothing for the class: the card is left as it was.
        let mut card = seed_like_card();
        let before = card.clone();
        assert_eq!(blank_unkitted_card_gear(&mut card, 0, &[]), 0);
        assert_eq!(card, before);
        std::env::remove_var("D1_STARTING_KIT");
        assert_eq!(blank_unkitted_card_gear(&mut card, 0, &class_kit(0)), 0, "knob off: untouched");
    }

    /// While a created Guardian's look is pending, the served roster cards are the stored ones (the
    /// seed profile's emblem and level are not re-applied over them).
    #[test]
    fn a_pending_created_guardians_cards_are_served_as_stored() {
        let src = lab_sources();
        let d = tempdir("pending-cards");
        let mut s = open(&d.0, &src);
        s.begin_created(&src);
        let marker = vec![0xABu8; 64];
        s.put_cards(vec![("f0t1-d100000000000501.bin".into(), marker.clone())]);
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        TEST_STORE.with(|t| t.set(Some(m)));
        let cards = roster_cards_as_stored().expect("cards");
        TEST_STORE.with(|t| t.set(None));
        assert_eq!(cards.iter().find(|c| c.0.starts_with("f0t1-")).map(|c| &c.1), Some(&marker));
    }

    /// With the eboot: the card the 206 path serves (`select_card_from_roster`'s source,
    /// `roster_cards_as_stored`) right after the early `put_cards` carries the kit and no seed gear.
    #[test]
    fn the_first_served_card_after_creation_has_the_kit() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        std::env::set_var("D1_STARTING_KIT", fixtures().join("characters/starting-kit-retail.tsv"));
        let src = lab_sources();
        let d = tempdir("first-card");
        let mut s = open(&d.0, &src);
        s.begin_created(&src);
        let class = 0u8;
        let wants = class_kit(class);
        let seed: Vec<(String, Vec<u8>)> = s.chr().roster.iter().filter(|c| c.name.starts_with("f0t1-")).map(|c| (c.name.clone(), c.payload.clone())).collect();
        assert!(!seed.is_empty());
        let mut made = Vec::new();
        for (name, payload) in seed {
            let mut obj = d1_rsat::decode(0x8080_17FD, &payload).expect("native decode").object;
            apply_kit_to_card(&mut obj, class, &wants);
            blank_unkitted_card_gear(&mut obj, class, &wants);
            made.push((name, d1_rsat::encode(0x8080_17FD, &obj).expect("native encode").payload));
        }
        s.put_cards(made);
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        TEST_STORE.with(|t| t.set(Some(m)));
        let cards = roster_cards_as_stored().expect("cards");
        TEST_STORE.with(|t| t.set(None));
        std::env::remove_var("D1_STARTING_KIT");
        let (_, payload) = cards.iter().find(|c| c.0.starts_with("f0t1-")).unwrap();
        let obj = d1_rsat::decode(0x8080_17FD, payload).expect("native decode").object;
        let entries = card_entries(&obj);
        for &(_, c) in &wants {
            assert!(entries.iter().any(|e| e.1 == c), "kit content {c} is on the served card");
        }
        assert!(blankable_ordinals().iter().all(|&i| !SEED_GEAR.contains(&entries[i].1)), "{entries:?}");
    }

    /// The kit is the content's own preload list with the variant of each armour piece that has a talent grid (the live
    /// capture's Warlock was given exactly those): the same bucket, model and dyes, so it looks as creation shows it.
    #[test]
    fn the_kits_armour_is_the_preload_lists_in_the_variant_with_a_talent_grid() {
        let kit = crate::character_create::parse_kit(include_str!("../../../../fixtures/56578/characters/starting-kit-retail.tsv"));
        let shown = crate::character_create::exported_default_gear();
        let grid = |c: u16| crate::rewards::tables::tables().items[&crate::content::item_hash(c).unwrap()].talent_grid;
        let piece = |k: &crate::character_create::Kit, class: u8, bucket: u8| k[&class].iter().find(|i| i.0 == bucket).map(|i| i.1);
        for class in 0u8..3 {
            for bucket in [0x07u8, 0x08, 0x09, 0x0A, 0x0B] {
                let (given, seen) = (piece(&kit, class, bucket).unwrap(), piece(&shown, class, bucket).unwrap());
                assert!(grid(given) != 0 && grid(seen) == 0, "class {class}: {given} is given, {seen} is shown");
                assert_eq!(art_row(given, class), art_row(seen, class), "class {class}: the model of {given}");
                assert_eq!(fixture_default_dyes(given), fixture_default_dyes(seen), "class {class}: the colours of {given}");
            }
            for bucket in [0x0E, EMBLEM_BUCKET, EMOTE_BUCKET] {
                assert_eq!(piece(&kit, class, bucket), piece(&shown, class, bucket), "class {class}: bucket {bucket:#x}");
            }
            assert_eq!(piece(&kit, class, SHADER_BUCKET), Some(crate::vendors::purchase::DEFAULT_SHADER));
            for bucket in [0x02u8, 0x03, 0x04, 0x24, 0x0C, 0x0D, HORN_BUCKET] {
                assert_eq!(piece(&kit, class, bucket), None, "class {class}: bucket {bucket:#x} is empty at the start");
            }
        }
    }

    /// The creation record of every class and race leaves the ship, vehicle, artifact and shader slots shut, so the seed's
    /// Sparrow, artifact and horn go from the profile and the card; what a new Guardian has stays.
    #[test]
    fn what_the_creation_record_leaves_shut_starts_empty() {
        for (class, race) in (0u8..3).flat_map(|c| (0u8..3).map(move |r| (c, r))) {
            assert_eq!(buckets_empty_at_creation(class, race), [0x24, 0x0C, 0x0D, SHADER_BUCKET, HORN_BUCKET], "class {class}, race {race}");
        }
        assert!(buckets_empty_at_creation(3, 0).is_empty(), "no record: nothing goes");
        let empty = buckets_empty_at_creation(0, 0);
        let first = |b: u8| crate::store::bucket(b).unwrap().first as usize;
        let mut p = blank_profile();
        for (bucket, content, instance) in [(0x07u8, 204u16, 1u64), (0x0D, 6386, 2), (0x24, 4286, 3), (HORN_BUCKET, 5357, 4), (0x0E, 862, 5)] {
            put_slot(&mut p, first(bucket), content, 0xD100_0000_0000_0300 + instance);
            set_equipped(&mut p, crate::vendor::equipped_index(bucket).unwrap(), 0xD100_0000_0000_0300 + instance);
        }
        let gone: Vec<u16> = drop_other_class_items(&mut p, 0, &empty, |_, _| Some(3)).iter().map(|d| d.content).collect();
        assert_eq!(gone, [4286, 6386, 5357]);
        assert_eq!(unheld_instances(&p, (1u64..=5).map(|i| 0xD100_0000_0000_0300 + i)), [2u64, 3, 4].map(|i| 0xD100_0000_0000_0300 + i));
        for (bucket, worn) in [(0x07u8, true), (0x0E, true), (0x0D, false), (0x24, false), (HORN_BUCKET, false)] {
            let at = layout::EQUIPPED + 8 * crate::vendor::equipped_index(bucket).unwrap();
            assert_eq!(p[at..at + 8] != [0u8; 8], worn, "bucket {bucket:#x}");
        }

        let mut card = seed_like_card();
        let before = card_entries(&card);
        assert_eq!(blank_card_buckets(&mut card, &empty), 5);
        let shut: Vec<usize> = empty.iter().map(|&b| crate::vendor::equipped_index(b).unwrap()).collect();
        for (i, e) in card_entries(&card).into_iter().enumerate() {
            assert_eq!(e, if shut.contains(&i) { (0, 0xFFFF) } else { before[i] }, "entry {i}");
        }
        let object = PEER_EQUIP_AT + PEER_EQUIP_STRIDE * VEHICLE_ENTRY + 0x0A;
        assert_eq!(card[object..object + 2], [0xFF, 0xFF], "no vehicle, not the Ghost");
    }

    /// The Default Shader is held from the start and the shader slot stays shut until a real shader comes.
    #[test]
    fn the_default_shader_does_not_open_the_shader_slot() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let default = crate::vendors::purchase::DEFAULT_SHADER;
        let shader = *crate::tables::tables().items.iter().filter(|(c, r)| r.bucket == SHADER_BUCKET && **c != default).map(|(c, _)| c).min().unwrap();
        let sub = crate::store::PROFILE_COMPLETIONS + 609;
        let mut p = vec![0u8; layout::OBJECT_BYTES];
        p[..blank_profile().len()].copy_from_slice(&blank_profile());
        assert!(add_kit_item(&mut p, SHADER_BUCKET, default, 0xD100_0000_0000_0601, false).is_some());
        assert_eq!(add_kit_item(&mut p, SHADER_BUCKET, default, 0xD100_0000_0000_0602, false), None, "held once");
        assert_eq!(p[layout::EQUIPPED + 8 * 13..layout::EQUIPPED + 8 * 14], [0u8; 8], "held, not worn");
        assert!(!unlock_slots(&mut p), "at sign-on");
        crate::vendors::purchase::open_slot_in(&mut p, SHADER_BUCKET, default);
        assert_eq!(p[sub], 0);
        assert!(add_kit_item(&mut p, SHADER_BUCKET, shader, 0xD100_0000_0000_0603, false).is_some());
        assert!(unlock_slots(&mut p));
        assert_eq!(p[sub], 2, "the first real shader opens it");
    }

    /// A Guardian of every class and race made the way a 501 makes one, with no talent tool to run: it holds and wears what
    /// the original gave (`starting-kit-retail.tsv`, the two subclasses) and nothing else of the seed, its gear is at the
    /// starter level, and its subclasses have their own grid with only the nodes that open by themselves.
    #[test]
    fn a_created_guardian_has_what_the_original_gave_and_nothing_else() {
        use crate::investment::snapshot::element as el;
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let f = |r: &str| Some(fixtures().join(r).into_os_string());
        let knobs = [
            ("D1_STARTING_KIT", f("characters/starting-kit-retail.tsv")), ("D1_CREATED_FIXTURES", f("characters")),
            ("D1_VENDOR_ITEM_TEMPLATE", f("vendor/vendor-item-template.obj")), ("D1_CREATE_IF_NEW", Some("1".into())),
            ("D1_CREATION_FLAGS", Some("content".into())), ("D1_STARTER_ITEM_LEVEL", Some("1".into())),
            ("D1_SUBCLASS_LEVELS", Some("1".into())), ("D1_TALENT_NODE_TOOL", None), ("D1_PROFILE_PUSH_FILE", None),
        ];
        let old = knobs.each_ref().map(|k| std::env::var_os(k.0));
        let set = |k: &str, v: Option<&std::ffi::OsString>| match v { Some(v) => std::env::set_var(k, v), None => std::env::remove_var(k) };
        knobs.iter().for_each(|(k, v)| set(k, v.as_ref()));
        let kit = crate::character_create::kit_from_env();
        for (class, race) in (0u8..3).flat_map(|c| (0u8..3).map(move |r| (c, r))) {
            let who = format!("class {class}, race {race}");
            let d = tempdir("created-gear");
            let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
            TEST_STORE.with(|t| t.set(Some(m)));
            let generation = begin_created();
            assert!(generation.is_some(), "{who}");
            let mut look = [0u8; d1_bap::character_lifecycle::LOOK_BYTES];
            look[..3].copy_from_slice(&[race, class & 1, class]);
            apply_created_look(look, generation);
            for _ in 0..600 {
                if m.lock().unwrap().chr().created && !look_sending() { break }
                std::thread::sleep(std::time::Duration::from_millis(100));
            }
            TEST_STORE.with(|t| t.set(None));
            let s = m.lock().unwrap();
            let mut p = s.chr().profile_object.clone().expect("the look's save");
            let slots: Vec<(u16, u64)> = (0..crate::store::PROFILE_SLOT_COUNT).map(|i| {
                let e = crate::store::PROFILE_SLOTS + 32 * i;
                (el::u16_at(&p, e), u64::from_le_bytes(p[e + 8..e + 16].try_into().unwrap()))
            }).filter(|i| i.0 != 0xFFFF).collect();
            let subclasses = [STARTING_SUBCLASS[class as usize], SECOND_SUBCLASS[class as usize]];
            let mut want: Vec<u16> = kit[&class].iter().map(|i| i.1).chain(subclasses).collect();
            let mut held: Vec<u16> = slots.iter().map(|i| i.0).collect();
            want.sort();
            held.sort();
            assert_eq!(held, want, "{who}: held");

            // Worn: one of each but the second subclass and the Default Shader, and the same on the card others see.
            let card = d1_rsat::decode(0x8080_17FD, &s.chr().roster.iter().find(|c| c.name.starts_with("f0t1-")).unwrap().payload).unwrap().object;
            for (i, entry) in card_entries(&card).into_iter().enumerate() {
                let worn = equipped_at(&p, i);
                let content = slots.iter().find(|x| x.1 == worn && worn != 0).map(|x| x.0);
                let bucket = content.and_then(crate::content::bucket_of);
                assert_eq!(content.is_some(), [0, 1, 2, 3, 4, 5, 11, 12, 14].contains(&i), "{who}: equipped {i}: {content:?}");
                assert_eq!(bucket.and_then(crate::vendor::equipped_index), content.map(|_| i), "{who}: in its own place");
                if i != EMBLEM_INDEX { // the emblem's instance is written as the card is served
                    assert_eq!(entry, (worn, content.unwrap_or(0xFFFF)), "{who}: card entry {i}");
                }
            }
            assert_eq!(equipped_subclass_class(&p), Some(class), "{who}");

            // Every element is of something held, names it, and has the level and nodes a new Guardian's has.
            let mut instances: Vec<u64> = s.chr().items.iter().map(|i| i.soid).collect();
            let mut of_slots: Vec<u64> = slots.iter().map(|i| i.1).collect();
            instances.sort();
            of_slots.sort();
            assert_eq!(instances, of_slots, "{who}: one element each and none left over");
            for item in &s.chr().items {
                let e = d1_rsat::decode(ITEM_ELEMENT_TAG, &item.element).unwrap().object;
                let content = slots.iter().find(|i| i.1 == item.soid).unwrap().0;
                assert_eq!((u64::from_le_bytes(e[0..8].try_into().unwrap()), el::u16_at(&e, el::CONTENT)), (item.soid, content), "{who}");
                if crate::content::bucket_of(content).is_some_and(|b| crate::content::STARTER_GEAR_BUCKETS.contains(&b)) {
                    assert_eq!((el::i32_at(&e, el::LEVEL), el::i16_at(&e, el::CURVE_OFFSET)), (1, 0), "{who}: the level of {content}");
                }
                if subclasses.contains(&content) {
                    let nodes = &crate::rewards::tables::tables().grids[&crate::investment::talents::item_def(content).unwrap().talent_grid].nodes;
                    assert_eq!((el::u16_at(&e, el::GRID), el::u32_at(&e, el::XP)), (subclass_grid(content).unwrap(), 0), "{who}: subclass {content}");
                    for i in 0..el::NODE_STATE_COUNT {
                        let open = nodes.iter().any(|n| usize::from(n.index) == i && n.auto_unlocks);
                        assert_eq!(e[el::NODE_STATES + i] > 0, open, "{who}: subclass {content}: node {i}");
                    }
                }
            }
            assert!(!unlock_slots(&mut p), "{who}: no padlock opens at the next sign-on");
        }
        knobs.iter().zip(&old).for_each(|((k, _), v)| set(k, v.as_ref()));
    }

    /// A second Guardian's creation empties its own seed only: the vault, which it holds from then on, and the first
    /// Guardian's things stay.
    #[test]
    fn a_second_guardians_creation_keeps_the_vault() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let f = |r: &str| Some(fixtures().join(r).into_os_string());
        let knobs = [
            ("D1_STARTING_KIT", f("characters/starting-kit-retail.tsv")), ("D1_CREATED_FIXTURES", f("characters")),
            ("D1_VENDOR_ITEM_TEMPLATE", f("vendor/vendor-item-template.obj")), ("D1_CREATE_IF_NEW", Some("1".into())),
            ("D1_CREATION_FLAGS", Some("content".into())), ("D1_STARTER_ITEM_LEVEL", Some("1".into())),
            ("D1_SUBCLASS_LEVELS", Some("1".into())), ("D1_TALENT_NODE_TOOL", None), ("D1_PROFILE_PUSH_FILE", None),
        ];
        let old = knobs.each_ref().map(|k| std::env::var_os(k.0));
        let set = |k: &str, v: Option<&std::ffi::OsString>| match v { Some(v) => std::env::set_var(k, v), None => std::env::remove_var(k) };
        knobs.iter().for_each(|(k, v)| set(k, v.as_ref()));
        let d = tempdir("created-vault");
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(open(&d.0, &lab_sources()))));
        TEST_STORE.with(|t| t.set(Some(m)));
        let make = |class: u8| {
            let generation = begin_created();
            assert!(generation.is_some());
            let mut look = [0u8; d1_bap::character_lifecycle::LOOK_BYTES];
            look[..3].copy_from_slice(&[0, 0, class]);
            apply_created_look(look, generation);
            for _ in 0..600 {
                if m.lock().unwrap().chr().created && !look_sending() { break }
                std::thread::sleep(std::time::Duration::from_millis(100));
            }
        };
        make(0);
        let (vaulted, first) = (0xD100_0000_0000_7777u64, {
            let mut s = m.lock().unwrap();
            let element = s.chr().items[0].element.clone();
            s.put_item(0xD100_0000_0000_7777, &element);
            s.record.account.slots.insert(20, (3598, 1));
            s.record.account.slot_instances.insert(20, 0xD100_0000_0000_7777);
            s.save("a vault item").unwrap();
            s.chr().items.iter().map(|i| i.soid).filter(|i| *i != 0xD100_0000_0000_7777).collect::<Vec<_>>()
        });
        make(1);
        TEST_STORE.with(|t| t.set(None));
        knobs.iter().zip(&old).for_each(|((k, _), v)| set(k, v.as_ref()));
        let mut s = m.lock().unwrap();
        assert_eq!(s.guardians().len(), 2);
        assert!(s.chr().items.iter().any(|i| i.soid == vaulted), "the vault's item is still there");
        let own = s.identity().character;
        s.choose(own).unwrap();
        assert!(s.chr().items.iter().any(|i| i.soid == vaulted), "for the first one too");
        assert!(first.iter().all(|f| s.chr().items.iter().any(|i| i.soid == *f)), "and the first one's own things");
    }

    /// The card a new Guardian is built from in the world, with the game's own grids: at level 1 no subclass has a grenade,
    /// a jump or a Super yet, only what its self-opening nodes give.
    #[test]
    fn a_new_guardians_card_has_only_the_abilities_of_level_1() {
        use crate::investment::snapshot::element as el;
        let missing: Vec<&str> = ["D1_PKGDIR", "D1_ORACLE", "D1_EBOOT"].into_iter().filter(|k| std::env::var_os(k).is_none()).collect();
        if !missing.is_empty() {
            eprintln!("SKIP: set {} to read the subclasses' grids", missing.join(", "));
            return;
        }
        let sources = lab_sources();
        let striker = read_inventory(sources.inventory.as_deref().unwrap(), 0).remove(0).1;
        let seed = std::fs::read(fixtures().join("characters/rosters-f0-tutorial/f0t1-d100000000000501.bin")).unwrap();
        let seed = d1_rsat::decode(0x8080_17FD, &seed).unwrap().object;
        let rows = |card: &[u8]| (0..5).map(|i| card[0x40 + 68 * i]).collect::<Vec<u8>>();
        for content in STARTING_SUBCLASS {
            let mut e = d1_rsat::decode(ITEM_ELEMENT_TAG, &striker).unwrap().object;
            assert_eq!(el::u16_at(&e, el::CONTENT), 710);
            set_item_content(&mut e, content);
            let wire = d1_rsat::encode(ITEM_ELEMENT_TAG, &e).unwrap().payload;
            let element = created_subclass(&wire, subclass_grid(content).unwrap(), true).unwrap();
            let card = subclass_onto_card(&crate::perks::ContentCacheLoader, &element, &seed).unwrap();
            assert!(rows(&seed).iter().all(|r| *r != 0xFF), "the seed has every ability");
            // Grenade, Super, melee, jump, sprint: the slots the Striker's nodes of grid levels 2 and 7, 4, 0 and 5, 3 and 0 fill.
            assert_eq!(rows(&card).iter().map(|r| *r != 0xFF).collect::<Vec<_>>(), [false, false, true, false, true], "subclass {content}: {:?}", rows(&card));
        }
    }

    /// Every subclass the table names has a grid that exists in the client's grid table, and the
    /// class the manifest gives it is the class each starting and second subclass is listed under
    /// (so the STARTING_SUBCLASS / SECOND_SUBCLASS pairing is checked against content too). The
    /// numbers come from `subclass-grid.tsv` (the manifest's talentGridHash joined to the grid table);
    /// tests/test_subclass_grids.py re-derives it from the manifest where that is present.
    #[test]
    fn each_subclass_has_its_own_talent_grid() {
        let grids: std::collections::HashSet<u16> = include_str!("../../../../fixtures/56578/items/talent-grid-index.tsv")
            .lines().filter(|l| !l.starts_with('#') && !l.starts_with("index")).filter_map(|l| l.split_whitespace().next()?.parse().ok()).collect();
        assert!(!subclass_table().is_empty());
        for (&content, &(grid, _)) in subclass_table() {
            assert_eq!(subclass_grid(content), Some(grid));
            assert!(grids.contains(&grid), "subclass {content}: grid {grid} is not in the grid table");
        }
        for class in 0..3u8 {
            for content in [STARTING_SUBCLASS[class as usize], SECOND_SUBCLASS[class as usize]] {
                let &(_, table_class) = subclass_table().get(&content).unwrap_or_else(|| panic!("subclass {content} is not in the table"));
                assert_eq!(table_class, class, "subclass {content} belongs to class {table_class}, listed under {class}");
            }
        }
        assert_eq!(subclass_grid(16), None);
    }

    /// A decoded profile with every slot empty, as the create path edits one.
    fn blank_profile() -> Vec<u8> {
        let mut p = vec![0u8; layout::EQUIPPED + 8 * 20 + 64];
        for s in 0..340usize {
            let e = crate::store::PROFILE_SLOTS + 32 * s;
            p[e..e + 2].copy_from_slice(&[0xFF, 0xFF]);
        }
        p
    }

    fn put_slot(p: &mut [u8], slot: usize, content: u16, instance: u64) {
        let e = crate::store::PROFILE_SLOTS + 32 * slot;
        p[e..e + 2].copy_from_slice(&content.to_le_bytes());
        p[e + 8..e + 16].copy_from_slice(&instance.to_le_bytes());
    }

    fn set_equipped(p: &mut [u8], index: usize, instance: u64) {
        let at = layout::EQUIPPED + 8 * index;
        p[at..at + 8].copy_from_slice(&instance.to_le_bytes());
    }

    /// The contents bucket 0x06 holds, sorted, and the content the equipped entry 0 names.
    fn subclass_state(p: &[u8]) -> (Vec<u16>, Option<u16>) {
        let mut held = Vec::new();
        let mut equipped = None;
        let want = u64::from_le_bytes(p[layout::EQUIPPED..layout::EQUIPPED + 8].try_into().unwrap());
        for s in 40..43usize {
            let e = crate::store::PROFILE_SLOTS + 32 * s;
            let content = u16::from_le_bytes([p[e], p[e + 1]]);
            if content != 0xFFFF {
                held.push(content);
                if u64::from_le_bytes(p[e + 8..e + 16].try_into().unwrap()) == want {
                    equipped = Some(content);
                }
            }
        }
        held.sort();
        (held, equipped)
    }

    /// The profile-level steps of `apply_created_look` for a class kit of just the subclass (the
    /// codec parts, element rewrites, need the oracle): swap, second subclass, drop other classes'.
    fn create_as(p: &mut Vec<u8>, class: u8, next_instance: &mut u64) -> Vec<DroppedItem> {
        p[d1_bap::character_lifecycle::LOOK_AT + 2] = class;
        let wants = [(SUBCLASS_BUCKET, STARTING_SUBCLASS[class as usize])];
        apply_kit_to_profile(p, &wants);
        add_second_subclass(p, SECOND_SUBCLASS[class as usize], *next_instance);
        *next_instance += 1;
        let dropped = drop_other_class_subclasses(p, class);
        reequip_bucket(p, SUBCLASS_BUCKET, 0, Some(STARTING_SUBCLASS[class as usize]));
        dropped
    }

    fn served_titan() -> Vec<u8> {
        let mut p = blank_profile();
        put_slot(&mut p, 40, 710, 0xD100_0000_0000_0301);
        set_equipped(&mut p, 0, 0xD100_0000_0000_0301);
        p
    }

    /// The fault of 15 Dec: a Guardian created after another class's left Hunter's Bladedancer in the
    /// subclass bucket beside the new class's two. Whatever the order, the bucket ends as exactly the
    /// class's start and second subclass, the start one equipped, and no instance is left dangling.
    #[test]
    fn a_created_guardian_holds_only_its_own_classes_subclasses() {
        let classes = [0u8, 1, 2];
        for &first in &classes {
            for &second in &classes {
                let mut p = served_titan();
                let mut next = 0xD100_0000_0000_0601u64;
                create_as(&mut p, first, &mut next);
                assert_eq!(subclass_state(&p).0.len(), 2, "class {first}");
                create_as(&mut p, second, &mut next);
                let mut want = vec![STARTING_SUBCLASS[second as usize], SECOND_SUBCLASS[second as usize]];
                want.sort();
                let (held, equipped) = subclass_state(&p);
                assert_eq!(held, want, "{first} then {second}");
                assert_eq!(equipped, Some(STARTING_SUBCLASS[second as usize]), "{first} then {second}: the start one is equipped");
                // No instance in the equipped list that no slot holds.
                for i in 0..20 {
                    let at = layout::EQUIPPED + 8 * i;
                    let inst = u64::from_le_bytes(p[at..at + 8].try_into().unwrap());
                    if inst != 0 && i == 0 {
                        assert!((0..340usize).any(|s| {
                            let e = crate::store::PROFILE_SLOTS + 32 * s;
                            u64::from_le_bytes(p[e + 8..e + 16].try_into().unwrap()) == inst
                        }), "equipped[0] names an instance no slot holds");
                    }
                }
            }
        }
    }

    /// The reported store: Titan card, bucket 0x06 holding Striker (equipped), Bladedancer and
    /// Defender. Creating as a Titan again drops the Bladedancer (instance gone from slots and from
    /// the equipped list), keeps Striker and Defender, and touches no other slot of the profile.
    #[test]
    fn the_reported_store_loses_only_the_bladedancer() {
        let mut p = blank_profile();
        put_slot(&mut p, 40, 710, 0xD100_0000_0000_0301);
        put_slot(&mut p, 41, 708, 0xD100_0000_0000_0603);
        put_slot(&mut p, 42, 711, 0xD100_0000_0000_0606);
        set_equipped(&mut p, 0, 0xD100_0000_0000_0301);
        put_slot(&mut p, 93, 3598, 0xD100_0000_0000_0310); // a weapon, not class-locked
        let before = p.clone();
        let dropped = drop_other_class_subclasses(&mut p, 0);
        assert_eq!(dropped, vec![DroppedItem { instance: 0xD100_0000_0000_0603, content: 708, bucket: 6, item_class: 1 }]);
        assert_eq!(subclass_state(&p), (vec![710, 711], Some(710)));
        let slot = |p: &[u8], s: usize| p[crate::store::PROFILE_SLOTS + 32 * s..crate::store::PROFILE_SLOTS + 32 * s + 32].to_vec();
        for s in (0..340).filter(|s| *s != 41) {
            assert_eq!(slot(&p, s), slot(&before, s), "slot {s} untouched");
        }
        // Dropping the equipped wrong-class subclass clears the equipped entry, and re-equipping
        // picks the class's start.
        let mut q = before.clone();
        set_equipped(&mut q, 0, 0xD100_0000_0000_0603);
        drop_other_class_subclasses(&mut q, 0);
        assert_eq!(&q[layout::EQUIPPED..layout::EQUIPPED + 8], &[0u8; 8], "no dangling equipped instance");
        assert_eq!(reequip_bucket(&mut q, SUBCLASS_BUCKET, 0, Some(710)).map(|x| x.1), Some(710));
    }

    /// A store with nothing of another class changes by not one byte.
    #[test]
    fn a_clean_profile_is_left_byte_identical() {
        for class in 0..3usize {
            let mut p = blank_profile();
            put_slot(&mut p, 40, STARTING_SUBCLASS[class], 0xD100_0000_0000_0301);
            put_slot(&mut p, 41, SECOND_SUBCLASS[class], 0xD100_0000_0000_0603);
            set_equipped(&mut p, 0, 0xD100_0000_0000_0301);
            p[d1_bap::character_lifecycle::LOOK_AT + 2] = class as u8;
            let before = p.clone();
            assert!(drop_other_class_subclasses(&mut p, class as u8).is_empty());
            assert!(drop_other_class_armour(&mut p, class as u8).0.is_empty());
            assert_eq!(p, before);
            assert_eq!(profile_class(&p), Some(class as u8));
        }
    }

    /// The class comes from the equipped subclass, then the look; a Hunter is not a Titan (#1093).
    #[test]
    fn the_guardians_class_is_its_equipped_subclass_then_its_look() {
        let mut p = blank_profile();
        p[d1_bap::character_lifecycle::LOOK_AT + 2] = 2;
        set_equipped(&mut p, 0, 0);
        assert_eq!(equipped_subclass_class(&p), None, "nothing equipped");
        assert_eq!(guardian_class(Some(&p)), Some(2), "the look");
        let first = crate::store::bucket(SUBCLASS_BUCKET).unwrap().first as usize;
        for class in 0u8..3 {
            let sub = *subclass_table().iter().find(|(_, v)| v.1 == class).unwrap().0;
            put_slot(&mut p, first, sub, 0xD100_0000_0000_0501);
            set_equipped(&mut p, 0, 0xD100_0000_0000_0501);
            assert_eq!(guardian_class(Some(&p)), Some(class), "the equipped subclass wins over the look");
        }
        assert_eq!(guardian_class(None), None);
    }

    /// Class-locked armour of another class goes the same way; armour of any class stays.
    #[test]
    fn another_classes_armour_is_dropped_and_neutral_gear_stays() {
        let t = crate::tables::tables();
        let helm = |class: u8| *t.items.iter().filter(|(_, r)| r.bucket == 0x07 && r.class == class && r.instanced()).map(|(c, _)| c).min().unwrap();
        let (titan, hunter) = (helm(0), helm(1));
        let mut p = blank_profile();
        put_slot(&mut p, 43, titan, 0xD100_0000_0000_0401);
        put_slot(&mut p, 44, hunter, 0xD100_0000_0000_0402);
        set_equipped(&mut p, 1, 0xD100_0000_0000_0402);
        put_slot(&mut p, 45, titan, 0xD100_0000_0000_0403);
        let (dropped, kept) = drop_other_class_armour(&mut p, 0);
        assert!(kept.is_empty());
        assert_eq!(dropped.iter().map(|d| d.content).collect::<Vec<_>>(), vec![hunter]);
        assert_eq!(&p[layout::EQUIPPED + 8..layout::EQUIPPED + 16], &[0u8; 8]);
        assert_eq!(reequip_bucket(&mut p, 0x07, 1, None).map(|x| x.1), Some(titan));
    }

    /// The class kit supplies a same-class (or any-class) piece for every armour and class item
    /// bucket, so a swap leaves each occupied bucket a piece to wear; and a bucket whose only
    /// piece is another class's is kept, not emptied.
    #[test]
    fn the_class_kit_supplies_every_armour_bucket_and_a_lone_foreign_piece_is_kept() {
        let kit = crate::character_create::parse_kit(include_str!("../../../../fixtures/56578/characters/starting-kit-retail.tsv"));
        for class in 0u8..3 {
            for b in [0x07u8, 0x08, 0x09, 0x0A, 0x0B] {
                let content = kit[&class].iter().find(|(kb, _)| *kb == b).unwrap_or_else(|| panic!("class {class}: the kit has no piece for bucket {b:#x}")).1;
                assert!(gear_class(content).is_none_or(|c| c == class), "class {class}: bucket {b:#x} piece {content} is another class's");
            }
        }
        let t = crate::tables::tables();
        let helm = *t.items.iter().filter(|(_, r)| r.bucket == 0x07 && r.class == 1 && r.instanced()).map(|(c, _)| c).min().unwrap();
        let mut p = blank_profile();
        put_slot(&mut p, 43, helm, 0xD100_0000_0000_0402);
        set_equipped(&mut p, 1, 0xD100_0000_0000_0402);
        let before = p.clone();
        let (dropped, kept) = drop_other_class_armour(&mut p, 0);
        assert!(dropped.is_empty());
        assert_eq!(kept, vec![0x07]);
        assert_eq!(p, before);
    }

    /// An ornament points the equipped entry at the plug's art: beside the item's own (extra) or in
    /// its place (replace), and back again with no plug. The Spliced Nanomania Mask (content 5752)
    /// is Hunter art 4023; its two ornaments are content 6248 (art 4170) and 7332 (art 4448).
    #[test]
    fn an_ornament_points_the_equipped_entry_at_its_art() {
        let mut list = vec![0u8; EQUIPMENT_BYTES];
        for i in 0..20 {
            list[64 * i + 8..64 * i + 10].copy_from_slice(&0xFFFFu16.to_le_bytes());
            list[64 * i + 12..64 * i + 14].copy_from_slice(&0xFFFFu16.to_le_bytes());
            list[64 * i + 14..64 * i + 30].fill(0xFF);
        }
        list[64..72].copy_from_slice(&0xd100_0000_0001_0020u64.to_le_bytes());
        list[64 + 8..64 + 10].copy_from_slice(&5752u16.to_le_bytes());
        let word = |l: &[u8], at: usize| u16::from_le_bytes([l[at], l[at + 1]]);
        assert!(ornament_into_list(&mut list, 0xd100_0000_0000_0001, Some(6248), 1, "extra").is_none(), "not equipped");
        ornament_into_list(&mut list, 0xd100_0000_0001_0020, Some(6248), 1, "extra").unwrap();
        assert_eq!((word(&list, 64 + 12), word(&list, 64 + 14)), (4023, 4170));
        ornament_into_list(&mut list, 0xd100_0000_0001_0020, Some(7332), 1, "extra").unwrap();
        assert_eq!((word(&list, 64 + 12), word(&list, 64 + 14)), (4023, 4448));
        ornament_into_list(&mut list, 0xd100_0000_0001_0020, None, 1, "extra").unwrap();
        assert_eq!((word(&list, 64 + 12), word(&list, 64 + 14)), (4023, 0xFFFF));
        ornament_into_list(&mut list, 0xd100_0000_0001_0020, Some(6248), 1, "replace").unwrap();
        assert_eq!((word(&list, 64 + 12), word(&list, 64 + 14)), (4170, 0xFFFF), "replace clears the extra");
        ornament_into_list(&mut list, 0xd100_0000_0001_0020, None, 1, "replace").unwrap();
        assert_eq!(word(&list, 64 + 12), 4023);
    }

    /// Knob off: the ornament part of an equip leaves the entry byte for byte as it was, even for an item
    /// carrying an ornament and an armour entry with leftover extras. On: it drops them.
    #[test]
    fn equip_ornament_knob_off_changes_nothing() {
        let plug = 6248u16; // an ornament plug item (table row with no equipped slot)
        let mut element = vec![0u8; 0x30];
        element[0x26..0x28].copy_from_slice(&plug.to_le_bytes());
        let mut entry = vec![0u8; 64];
        entry[0..8].copy_from_slice(&7u64.to_le_bytes());
        entry[8..10].copy_from_slice(&5752u16.to_le_bytes());
        entry[0x0C..0x0E].copy_from_slice(&4023u16.to_le_bytes());
        entry[0x0E..0x1E].fill(0x11);
        let before = entry.clone();
        for mode in ["replace", "extra"] {
            equip_ornament(false, &mut entry, 1, 7, &element, 1, mode);
            assert_eq!(entry, before, "off: untouched ({mode})");
        }
        equip_ornament(true, &mut entry, 1, 7, &element, 1, "extra");
        assert_ne!(entry, before, "on: the previous extras are dropped");
    }

    /// A loot grant keeps the stored cards only for a Guardian made through creation under the knob.
    #[test]
    fn a_pickup_replaces_cards_unless_created_under_the_knob() {
        assert!(pickup_keeps_own_cards(true, true), "a created Guardian keeps its card");
        assert!(!pickup_keeps_own_cards(true, false), "an existing character: as before");
        assert!(!pickup_keeps_own_cards(false, true));
        assert!(!pickup_keeps_own_cards(false, false));
    }

    /// A Warlock takes only the weapon entries too; an unknown class byte or a wrong-sized list takes the
    /// grant's list whole, as a Titan does.
    #[test]
    fn a_pickup_for_a_warlock_or_odd_class_byte() {
        let mut own = vec![0u8; EQUIPMENT_BYTES];
        let mut grant = vec![0u8; EQUIPMENT_BYTES];
        for o in 0..20 {
            own[64 * o + 8..64 * o + 10].copy_from_slice(&(100 + o as u16).to_le_bytes());
            grant[64 * o + 8..64 * o + 10].copy_from_slice(&(200 + o as u16).to_le_bytes());
        }
        let merged = grant_list_for_class(&own, &grant, 2, false);
        let content = |o: usize| u16::from_le_bytes([merged[64 * o + 8], merged[64 * o + 9]]);
        assert_eq!((content(0), content(1), content(5)), (100, 101, 105));
        assert_eq!((content(6), content(7), content(8), content(9)), (206, 207, 208, 109));
        assert_eq!(grant_list_for_class(&own, &grant, 0xFF, true), grant);
        assert_eq!(grant_list_for_class(&own[..64], &grant, 1, false), grant);
        // A created Titan keeps its armour and takes the weapons; any other Titan takes the whole list.
        let titan = grant_list_for_class(&own, &grant, 0, true);
        let content = |o: usize| u16::from_le_bytes([titan[64 * o + 8], titan[64 * o + 9]]);
        assert_eq!((content(0), content(1), content(5), content(9)), (100, 101, 105, 109));
        assert_eq!((content(6), content(7), content(8)), (206, 207, 208));
        assert_eq!(grant_list_for_class(&own, &grant, 0, false), grant);
    }
}
