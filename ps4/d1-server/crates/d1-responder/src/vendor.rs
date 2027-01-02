// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Vendor purchases (investment 901) applied by the server.
//!
//! A purchase names only `{u8 vendor, i16 sale, u64}` (`0x80801777`). `D1_VENDOR_SALES`
//! (`d1-oracle vendor-sales write`) says what that sale is: the item, its bucket and instanced flag,
//! and each cost with its bucket. This module keeps the account's inventory slots and the profile,
//! deducts the cost from the cost item's own bucket slot (the rule the client's price check
//! `0x26D6E0` uses), puts the item in a free slot of its bucket (a new instance when instanced), and
//! writes the new account and profile to `D1_ACCOUNT_PUSH_FILE` / `D1_PROFILE_PUSH_FILE`, where the
//! existing echo-time pushes deliver them.
//!
//! Variables: `D1_VENDOR_SALES` (enables it), `D1_VENDOR_PROFILE_OBJ` (the served profile as a
//! decoded C object, `d1-oracle object --tag 0x80801743 --decode-file … --out-obj`),
//! `D1_VENDOR_ITEM_TEMPLATE` (a decoded `0x80801732` item element), `D1_VENDOR_ACCOUNT_SLOTS`
//! (`slot:content:quantity,…`, the slots `D1_ACCOUNT_FILE` serves), `D1_ORACLE`.
//!
//! Encoding goes through `d1-oracle` (the client's own codec), as `stage_loadout` does.

use std::collections::{BTreeMap, HashMap};
use std::sync::{Mutex, OnceLock};

/// The client's bucket table (`investment_globals->vfunc[0x98]`, read live): ordinal ->
/// (first slot, slot count, scope 0 = profile / 1 = account).
pub(crate) const BUCKETS: &[(u8, u16, u16, u8)] = &[
    (0x05, 0, 20, 0), (0x01, 20, 20, 0), (0x06, 40, 3, 0), (0x07, 43, 10, 0), (0x08, 53, 10, 0),
    (0x09, 63, 10, 0), (0x0a, 73, 10, 0), (0x0b, 83, 10, 0), (0x02, 93, 10, 0), (0x03, 103, 10, 0),
    (0x04, 113, 10, 0), (0x0c, 123, 10, 0), (0x0f, 133, 10, 0), (0x0d, 143, 10, 0), (0x0e, 153, 10, 0),
    (0x11, 163, 5, 0), (0x12, 168, 1, 0), (0x10, 169, 20, 0), (0x14, 189, 20, 0), (0x15, 0, 20, 1),
    (0x16, 20, 108, 1), (0x17, 128, 72, 1), (0x18, 200, 108, 1), (0x13, 209, 1, 0), (0x19, 210, 10, 0),
    (0x1b, 220, 10, 0), (0x1c, 230, 10, 0), (0x1e, 240, 10, 0), (0x1d, 250, 12, 0), (0x1a, 262, 16, 0),
    (0x1f, 308, 1, 1), (0x20, 278, 1, 0), (0x21, 279, 1, 0), (0x22, 309, 1, 1), (0x23, 310, 1, 1),
    (0x24, 280, 10, 0), (0x25, 290, 32, 0), (0x26, 311, 1, 1), (0x27, 312, 6, 1),
];

pub(crate) const PROFILE_SLOTS: usize = 0x38;
const ACCOUNT_ENTRIES: usize = 326;

/// One sale: item content index, its bucket and instanced flag, and `(content, quantity, bucket)` costs.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Sale {
    /// The vendor's manifest hash (`DestinyVendorDefinition`), which the refund policies key on.
    pub vendor_hash: u32,
    pub item: u16,
    pub bucket: u8,
    pub instanced: bool,
    pub costs: Vec<(u16, u32, u8)>,
    /// The level the vendor sells it at; 0 = the item's own.
    pub item_level: i32,
}

/// Parse `vendor-sales.tsv` (the bucket-column format).
pub fn parse_sales(text: &str) -> HashMap<(u8, u16), Sale> {
    let mut out = HashMap::new();
    for line in text.lines() {
        if line.starts_with('#') || line.starts_with("vendor") {
            continue;
        }
        let f: Vec<&str> = line.split('\t').collect();
        if f.len() < 7 {
            continue;
        }
        let hex = |s: &str| u8::from_str_radix(s.trim_start_matches("0x"), 16).ok();
        let (Ok(v), Ok(s), Ok(item), Some(bucket)) = (f[0].parse::<u8>(), f[1].parse::<u16>(), f[3].parse(), hex(f[4])) else {
            continue;
        };
        let costs = if f[6] == "-" {
            Vec::new()
        } else {
            f[6].split(',').filter_map(|c| {
                let p: Vec<&str> = c.split(':').collect();
                Some((p.first()?.parse().ok()?, p.get(1)?.parse().ok()?, hex(p.get(2)?)?))
            }).collect()
        };
        let vendor_hash = u32::from_str_radix(f[2].trim_start_matches("0x"), 16).unwrap_or(0);
        let item_level = f.get(7).and_then(|l| l.parse().ok()).unwrap_or(0);
        out.insert((v, s), Sale { vendor_hash, item, bucket, instanced: f[5] == "1", costs, item_level });
    }
    out
}

/// A profile slot's `(content index, stack quantity at +0x10)`.
pub(crate) fn profile_entry(profile: &[u8], slot: u16) -> (u16, u32) {
    let e = PROFILE_SLOTS + 32 * slot as usize;
    (u16::from_le_bytes([profile[e], profile[e + 1]]), u32::from_le_bytes(profile[e + 0x10..e + 0x14].try_into().unwrap()))
}

/// The inventory's serial (`+0x30`, before the slots) and a slot's own (`+0x14`). The inventory screen sorts a bucket by the
/// latter (56578 `0x9EE510`; seen in the game: the newest last), so a slot that is filled or changed takes the next one, as the game's own
/// updater does (01.24 `0x109CCAC`, notes/inventory-items-0124.md).
const PROFILE_SERIAL: usize = PROFILE_SLOTS - 8;

/// Give `slot` the next serial: what it holds now is the newest. Called by everything that fills or changes a slot.
pub(crate) fn stamp_slot(profile: &mut [u8], slot: u16) {
    let at = |s: u16| PROFILE_SLOTS + 32 * s as usize;
    let mut next = u32::from_le_bytes(profile[PROFILE_SERIAL..PROFILE_SERIAL + 4].try_into().unwrap());
    if next == 0 {
        // A record from before the serials: what it holds is older than this, in the order its instances were made.
        let mut held: Vec<(u64, u16)> = (0..crate::progression::layout::ITEM_SLOT_COUNT as u16)
            .filter(|s| *s != slot && at(*s) + 32 <= profile.len() && profile_entry(profile, *s).0 != 0xFFFF)
            .map(|s| (u64::from_le_bytes(profile[at(s) + 8..at(s) + 16].try_into().unwrap()), s)).collect();
        held.sort_unstable();
        for (_, s) in held {
            next += 1;
            profile[at(s) + 0x14..at(s) + 0x18].copy_from_slice(&next.to_le_bytes());
        }
        next += 1;
    }
    profile[at(slot) + 0x14..at(slot) + 0x18].copy_from_slice(&next.to_le_bytes());
    profile[PROFILE_SERIAL..PROFILE_SERIAL + 4].copy_from_slice(&next.wrapping_add(1).to_le_bytes());
}

/// Write a profile slot: content `0xFFFF` empties it. Another item than before starts without the last one's lock and mark.
pub(crate) fn write_slot(profile: &mut [u8], slot: u16, content: u16, instance: u64, quantity: u32) {
    let e = PROFILE_SLOTS + 32 * slot as usize;
    if profile[e..e + 2] != content.to_le_bytes() || profile[e + 8..e + 16] != instance.to_le_bytes() {
        profile[e + 0x14..e + 0x1C].fill(0);
    }
    profile[e..e + 2].copy_from_slice(&content.to_le_bytes());
    profile[e + 8..e + 16].copy_from_slice(&instance.to_le_bytes());
    profile[e + 0x10..e + 0x14].copy_from_slice(&quantity.to_le_bytes());
    if content != 0xFFFF {
        stamp_slot(profile, slot);
    }
}

pub(crate) fn bucket(ordinal: u8) -> Option<(u16, u16, u8)> {
    BUCKETS.iter().find(|b| b.0 == ordinal).map(|b| (b.1, b.2, b.3))
}

#[derive(Clone)]
struct State {
    sales: HashMap<(u8, u16), Sale>,
    account: BTreeMap<u16, (u16, u32)>,
    profile: Vec<u8>,
    template: Vec<u8>,
    next_soid: u64,
    oracle: String,
    /// Refund records sent as account field [20] (newest last, at most [`REFUND_RECORDS`]).
    refunds: Vec<RefundRecord>,
    /// Stream I: the item instance of an account entry (the vault), written at entry `+8`. The
    /// player store keeps it (`VendorCommit.slot_instances`, the record's `slot_instances`).
    account_instances: BTreeMap<u16, u64>,
    /// Whose profile this is, by the store ([`sync_from_store`]): a change is never published for another Guardian.
    guardian: Option<u64>,
}

/// Account field [20] (`0x8080174F`, 6248 bytes): a u32, then 30 records of 208 bytes
/// (`0x80801781`). The vendor refund screen (`0xA205E0`) shows the records whose type (`+0x98`, 2 bits)
/// is 2 and whose expiry (`+0xC0`) is later than the client's time (the u64 a 901 or 905 request
/// carries). Each holds the costs to give back (`+0x00`: 3-bit count, up to six `{u16 content @0, u64
/// @8, u32 quantity @0x10}` from `+0x08`) and the item (`+0xA0`, same shape). `+0xB8` (u16), `+0xBC`
/// (u32) and `+0xC8` (u64) are filled with the vendor, the sale index and the purchase time as a guess.
const REFUND_RECORDS: usize = 30;
const REFUND_FIELD_BYTES: usize = 6248;
const REFUND_RECORD_BYTES: usize = 208;

/// The records persist with the player store (`D1_STORE=1`), so they are its type.
use crate::player_store::Refund as RefundRecord;

/// The 6248-byte `0x8080174F` object for `records` (oldest first).
fn refund_object(records: &[RefundRecord]) -> Vec<u8> {
    let mut o = vec![0u8; REFUND_FIELD_BYTES];
    let records = &records[records.len().saturating_sub(REFUND_RECORDS)..];
    o[0..4].copy_from_slice(&(records.len() as u32).to_le_bytes());
    for (i, r) in records.iter().enumerate() {
        let at = 8 + REFUND_RECORD_BYTES * i;
        let costs = &r.costs[..r.costs.len().min(6)];
        o[at] = costs.len() as u8;
        for (j, (content, quantity)) in costs.iter().enumerate() {
            let c = at + 8 + 24 * j;
            o[c..c + 2].copy_from_slice(&content.to_le_bytes());
            o[c + 0x10..c + 0x14].copy_from_slice(&quantity.to_le_bytes());
        }
        o[at + 0x98] = 2;
        o[at + 0xA0..at + 0xA2].copy_from_slice(&r.item.to_le_bytes());
        o[at + 0xA8..at + 0xB0].copy_from_slice(&r.instance.to_le_bytes());
        o[at + 0xB0..at + 0xB4].copy_from_slice(&1u32.to_le_bytes());
        o[at + 0xB8..at + 0xBA].copy_from_slice(&u16::from(r.vendor).to_le_bytes());
        o[at + 0xBC..at + 0xC0].copy_from_slice(&u32::from(r.sale).to_le_bytes());
        o[at + 0xC0..at + 0xC8].copy_from_slice(&r.expires.to_le_bytes());
        o[at + 0xC8..at + 0xD0].copy_from_slice(&r.bought.to_le_bytes());
    }
    o
}

/// The current player's own: an op holds it while it waits for the client to take the push, and one player's slow
/// client must not hold up the others' purchases. Each starts as a copy of the first; every op reads the store first.
fn state() -> &'static Mutex<Option<State>> {
    static FIRST: OnceLock<Option<State>> = OnceLock::new();
    static OWN: Mutex<BTreeMap<u64, &'static Mutex<Option<State>>>> = Mutex::new(BTreeMap::new());
    let first = FIRST.get_or_init(|| load().map_err(|e| tracing::warn!("      vendor purchases off: {e}")).ok());
    let mut own = OWN.lock().unwrap_or_else(|e| e.into_inner());
    own.entry(account_ids()[0]).or_insert_with(|| Box::leak(Box::new(Mutex::new(first.clone()))))
}

/// Whether there is no vendor state, for the connection's own thread. Never waits: a publish holds the
/// lock while it waits for this connection to deliver, so waiting here froze both (17 Dec, a reward of
/// two items). A held lock counts as on: the op's own thread takes the lock and looks again.
fn off() -> bool {
    state().try_lock().is_ok_and(|s| s.is_none())
}

/// One lock per player, kept for the life of the process.
type Locks = Mutex<BTreeMap<u64, &'static Mutex<()>>>;

fn lock_of(locks: &Locks, player: u64) -> &'static Mutex<()> {
    locks.lock().unwrap_or_else(|e| e.into_inner()).entry(player).or_insert_with(|| Box::leak(Box::new(Mutex::new(()))))
}

/// The turn to change a player's save: whoever works on a copy of it and writes the copy back holds this from the
/// read to the save, or a change made meanwhile would be undone. Never held while waiting for the client to take a
/// push: the connection's own thread takes it too ([`save_turn`]).
static SAVES: Locks = Mutex::new(BTreeMap::new());

thread_local! {
    /// The save turns this thread holds, so that a step inside an op does not wait for itself.
    static HELD: std::cell::RefCell<BTreeMap<u64, std::sync::MutexGuard<'static, ()>>> = const { std::cell::RefCell::new(BTreeMap::new()) };
}

/// Gives the save turn back when it goes, if this thread still has it.
pub(crate) struct SaveTurn(Option<u64>);

impl Drop for SaveTurn {
    fn drop(&mut self) {
        if let Some(player) = self.0 {
            HELD.with(|h| h.borrow_mut().remove(&player));
        }
    }
}

/// The save turn, for the connection's own thread: the holder is a few encodes from its save. It can also be behind
/// a push this very thread has to take, so after five seconds the caller is told instead, and changes nothing.
pub(crate) fn save_turn() -> anyhow::Result<SaveTurn> {
    let player = account_ids()[0];
    if HELD.with(|h| h.borrow().contains_key(&player)) {
        return Ok(SaveTurn(None));
    }
    let lock = lock_of(&SAVES, player);
    for _ in 0..250 {
        match lock.try_lock() {
            Err(std::sync::TryLockError::WouldBlock) => std::thread::sleep(std::time::Duration::from_millis(20)),
            got => {
                HELD.with(|h| h.borrow_mut().insert(player, got.unwrap_or_else(|e| match e {
                    std::sync::TryLockError::Poisoned(p) => p.into_inner(),
                    std::sync::TryLockError::WouldBlock => unreachable!(),
                })));
                return Ok(SaveTurn(Some(player)));
            }
        }
    }
    anyhow::bail!("another change to this Guardian is still being saved")
}

/// Take the save turn back into this op, for a second read and save.
fn retake_save_turn() {
    let player = account_ids()[0];
    if !HELD.with(|h| h.borrow().contains_key(&player)) {
        let g = lock_of(&SAVES, player).lock().unwrap_or_else(|e| e.into_inner());
        HELD.with(|h| h.borrow_mut().insert(player, g));
    }
}

/// The save turn for a thread that may wait for it as long as it takes (never the connection's own).
pub(crate) fn wait_save_turn() -> SaveTurn {
    let player = account_ids()[0];
    let held = HELD.with(|h| h.borrow().contains_key(&player));
    retake_save_turn();
    SaveTurn((!held).then_some(player))
}

/// This op's change is saved; what is left is the push, which waits for the client.
pub(crate) fn save_turn_over() {
    HELD.with(|h| h.borrow_mut().remove(&account_ids()[0]));
}

/// Held by each vendor op, and by each change of the store outside one: the ops of one player run one after
/// another, each with the save turn until it has saved. Take it before the vendor state's and the store's lock,
/// never on the connection's own thread (an op's push waits for that thread: [`save_turn`] there).
pub(crate) fn between_ops() -> impl Sized {
    static OPS: Locks = Mutex::new(BTreeMap::new());
    let own = lock_of(&OPS, account_ids()[0]).lock().unwrap_or_else(|e| e.into_inner());
    retake_save_turn();
    // In this order: the save turn goes back first.
    (SaveTurn(Some(account_ids()[0])), own)
}

/// The first item instance a purchase mints, when the player store has no later one.
const FIRST_PURCHASE_SOID: u64 = crate::player_store::FIRST_ITEM_SOID;

fn load() -> anyhow::Result<State> {
    let sales_path = std::env::var("D1_VENDOR_SALES")?;
    let sales = parse_sales(&std::fs::read_to_string(&sales_path)?);
    let template = std::fs::read(std::env::var("D1_VENDOR_ITEM_TEMPLATE")?)?;
    // With the player store on, start from what it kept (the profile and account as last served,
    // the next instance, the refund records). Its first boot gives the knobs' values, as without it.
    let seed = crate::player_store::vendor_seed();
    let profile = match seed.as_ref().and_then(|s| s.profile.clone()) {
        Some(p) => p,
        None => std::fs::read(std::env::var("D1_VENDOR_PROFILE_OBJ")?)?,
    };
    let account = match &seed {
        Some(s) => s.slots.clone(),
        None => crate::player_store::parse_account_slots(&std::env::var("D1_VENDOR_ACCOUNT_SLOTS").unwrap_or_default()),
    };
    let next_soid = seed.as_ref().and_then(|s| s.next_item_soid).unwrap_or(FIRST_PURCHASE_SOID);
    let account_instances = seed.as_ref().map(|s| s.slot_instances.clone()).unwrap_or_default();
    let refunds = seed.map(|s| s.refunds).unwrap_or_default();
    let oracle = oracle_path();
    tracing::warn!("      vendor purchases on: {} sales from {sales_path}, account {account:?}", sales.len());
    Ok(State { sales, account, profile, template, next_soid, oracle, refunds, account_instances, guardian: None })
}

/// `D1_ORACLE`, the client's codec.
pub(crate) fn oracle_path() -> String {
    std::env::var("D1_ORACLE").unwrap_or_else(|_| "d1-server/target/release/d1-oracle".into())
}

/// A scratch-file name no other caller uses at the same time.
pub(crate) fn unique_name(prefix: &str) -> String {
    static N: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(0);
    format!("{prefix}-{}-{}", std::process::id(), N.fetch_add(1, std::sync::atomic::Ordering::SeqCst))
}

/// The client's codec in process (`d1-rsat`, schemas read from the owned eboot once), unless
/// `D1_RSAT_NATIVE=0`. User report, run agr30 (7 Nov): "Contacting Destiny Servers" now and then.
/// Each `d1-oracle` start took 2.2 s (loading the eboot under Unicorn), and a loot pickup ran three
/// (7 s with the client's request unanswered). Natively a decode or encode takes milliseconds. A
/// schema the native walk does not cover, or a native failure, goes to the oracle as before.
fn native_codec() -> bool {
    std::env::var("D1_RSAT_NATIVE").map(|v| v.trim() != "0").unwrap_or(true)
}

fn tag_u32(tag: &str) -> Option<u32> {
    u32::from_str_radix(tag.trim_start_matches("0x").trim_start_matches("0X"), 16).ok()
}

fn native_fallback(what: &str, tag: &str, e: &d1_rsat::RsatError) {
    static SEEN: std::sync::Mutex<Vec<String>> = std::sync::Mutex::new(Vec::new());
    let key = format!("{what} {tag}");
    if let Ok(mut seen) = SEEN.lock() {
        if !seen.contains(&key) {
            tracing::warn!("      ⚠ native codec: {what} {tag} goes to the oracle: {e}");
            seen.push(key);
        }
    }
}

/// Decode a client-encoded payload into its C object (`d1-oracle object --decode-file ... --out-obj`).
pub(crate) fn decode_object(oracle: &str, tag: &str, payload: &[u8], name: &str) -> anyhow::Result<Vec<u8>> {
    if native_codec() {
        if let Some(t) = tag_u32(tag) {
            match d1_rsat::decode(t, payload) {
                Ok(d) => return Ok(d.object),
                Err(e) => native_fallback("decode", tag, &e),
            }
        }
    }
    let dir = std::env::temp_dir().join("d1-vendor");
    std::fs::create_dir_all(&dir)?;
    let name = unique_name(name);
    let src = dir.join(format!("{name}.bin"));
    let obj = dir.join(format!("{name}.obj"));
    std::fs::write(&src, payload)?;
    let _ = std::fs::remove_file(&obj);
    crate::oracle_proc::Command::new(oracle).args(["object", "--tag", tag, "--decode-file"]).arg(&src)
        .arg("--out-obj").arg(&obj).output()?;
    let o = std::fs::read(&obj).map_err(|e| anyhow::anyhow!("{tag}: the client's codec wrote no object: {e}"));
    let _ = std::fs::remove_file(&src);
    let _ = std::fs::remove_file(&obj);
    o
}

/// Run `d1-oracle object --tag TAG --obj-file …`; returns the payload and its bit count.
pub(crate) fn encode(oracle: &str, tag: &str, obj: &[u8], name: &str) -> anyhow::Result<(Vec<u8>, usize)> {
    if native_codec() {
        if let Some(t) = tag_u32(tag) {
            match d1_rsat::encode(t, obj) {
                // An empty payload is no encoding: the oracle tries it instead.
                Ok(e) if e.bits > 0 && !e.payload.is_empty() => return Ok((e.payload, e.bits as usize)),
                Ok(_) => tracing::warn!("      ⚠ native codec: encode {tag} wrote an empty payload; the oracle encodes it"),
                Err(e) => native_fallback("encode", tag, &e),
            }
        }
    }
    let dir = std::env::temp_dir().join("d1-vendor");
    std::fs::create_dir_all(&dir)?;
    // Two players' ops can run at once.
    let file = unique_name(name);
    let src = dir.join(format!("{file}.obj"));
    let out = dir.join(format!("{file}.bin"));
    std::fs::write(&src, obj)?;
    let o = crate::oracle_proc::Command::new(oracle)
        .args(["object", "--tag", tag, "--obj-file"]).arg(&src).arg("--out").arg(&out).output();
    let written = std::fs::read(&out);
    let _ = std::fs::remove_file(&src);
    let _ = std::fs::remove_file(&out);
    let o = o?;
    let text = String::from_utf8_lossy(&o.stdout);
    if !text.contains("IDENTICAL") {
        anyhow::bail!("{name}: the client's codec refused it: {}", text.lines().last().unwrap_or(""));
    }
    let bits = text.split("/ ").nth(1).and_then(|t| t.split(' ').next()).and_then(|n| n.parse().ok())
        .ok_or_else(|| anyhow::anyhow!("{name}: no bit count in the oracle's output"))?;
    let payload = written?;
    if payload.is_empty() || bits == 0 {
        anyhow::bail!("{name}: the client's codec wrote an empty payload");
    }
    Ok((payload, bits))
}

/// Decode the 901 request with the client's codec: (vendor, sale, the client's time stamp at +8).
fn decode_request(oracle: &str, req: &[u8]) -> anyhow::Result<(u8, u16, u64)> {
    let hex: String = req.iter().map(|b| format!("{b:02x}")).collect();
    let o = crate::oracle_proc::Command::new(oracle).args(["object", "--tag", "0x80801777", "--decode", &hex]).output()?;
    let text = String::from_utf8_lossy(&o.stdout);
    let w0 = text.lines().find_map(|l| {
        let l = l.trim();
        l.strip_prefix("+0x0000").map(|v| u64::from_str_radix(v.trim().trim_start_matches("0x"), 16))
    });
    let w0 = match w0 {
        Some(Ok(w)) => w,
        _ => 0, // all-zero object: vendor 0, sale 0
    };
    let stamp = text.lines().find_map(|l| {
        l.trim().strip_prefix("+0x0008").and_then(|v| u64::from_str_radix(v.trim().trim_start_matches("0x"), 16).ok())
    }).unwrap_or(0);
    Ok(((w0 & 0xFF) as u8, ((w0 >> 16) & 0xFFFF) as u16, stamp))
}

/// A 903 `vendor_sell_item` request (`0x80801734`, 32 bytes): an item reference `{bool @0, u64 @8,
/// i16 @0x10}`, then `i32 @0x18` and `u8 @0x1C`. The offsets are the client codec's (a round trip of
/// every field is identical, 121 bits). The client's builder (`0x27F7D0`, called from the vendor
/// screen's action `0xA29D30` through `0x552FC0`) sets: the bool = the item has an instance, the u64 =
/// that instance, the i16 = the content index (-1 when instanced), the u8 = the vendor (the same
/// screen field 901's vendor comes from), and the i32 = the screen's `+0x6C`, likely the quantity. No
/// run has sent one yet.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct SellRequest {
    pub instanced: bool,
    pub instance: u64,
    pub content: i16,
    pub quantity: i32,
    pub vendor: u8,
}

/// Read a decoded 903 object.
pub fn sell_request(obj: &[u8]) -> Option<SellRequest> {
    if obj.len() < 0x1D {
        return None;
    }
    Some(SellRequest {
        instanced: obj[0] != 0,
        instance: u64::from_le_bytes(obj[8..16].try_into().ok()?),
        content: i16::from_le_bytes([obj[0x10], obj[0x11]]),
        quantity: i32::from_le_bytes(obj[0x18..0x1C].try_into().ok()?),
        vendor: obj[0x1C],
    })
}

/// Decode a 903 request body with the client's codec and log its fields (no state change yet).
pub fn on_sell(req: Vec<u8>) {
    let oracle = std::env::var("D1_ORACLE").unwrap_or_else(|_| "d1-server/target/release/d1-oracle".into());
    spawn_as_player(move || {
        let decoded = (|| -> anyhow::Result<SellRequest> {
            let dir = std::env::temp_dir().join("d1-vendor");
            std::fs::create_dir_all(&dir)?;
            let src = dir.join("sell-request.bin");
            let obj = dir.join("sell-request.obj");
            std::fs::write(&src, &req)?;
            let _ = std::fs::remove_file(&obj);
            crate::oracle_proc::Command::new(&oracle)
                .args(["object", "--tag", "0x80801734", "--decode-file"]).arg(&src)
                .arg("--out-obj").arg(&obj).output()?;
            sell_request(&std::fs::read(&obj)?).ok_or_else(|| anyhow::anyhow!("short object"))
        })();
        match decoded {
            Ok(s) => tracing::warn!("      ⭐ VENDOR SELL (903) decoded: {s:?} (not applied: the fields are unconfirmed)"),
            Err(e) => tracing::warn!("      ⛔ vendor sell (903) not decoded: {e}"),
        }
    });
}

/// The investment codec's bitstream, read most significant bit first. Integers the schema marks
/// signed (and the "u8" of 903) are written biased, with their top bit flipped. Worked out from 903's
/// round trip: `{1, 0x1122334455667788, 0x348}, 0x55667, 6` encodes to
/// `889119a22ab33bc441a44002ab33c300`, where bits 65, 81 and 113 (the top bits of the i16, i32 and u8)
/// are set.
struct Bits<'a> {
    data: &'a [u8],
    at: usize,
}

impl Bits<'_> {
    fn take(&mut self, width: usize) -> Option<u64> {
        let mut v = 0u64;
        for _ in 0..width {
            let byte = *self.data.get(self.at / 8)?;
            v = (v << 1) | u64::from((byte >> (7 - self.at % 8)) & 1);
            self.at += 1;
        }
        Some(v)
    }

    fn biased(&mut self, width: usize) -> Option<i64> {
        let v = self.take(width)? ^ (1 << (width - 1));
        Some(((v << (64 - width)) as i64) >> (64 - width))
    }
}

/// A 905 `vendor_refund_item` request. The client's builder (`0x27F6F0`, through `0x552F60` from
/// the vendor screen's action 2) writes the same item reference as 903 (`{bool @0, u64 @8, i16
/// @0x10}`) and a u64 at `+0x18` from `0x265100(...)`, the same value 901 sends as its u64 (`0xB11`
/// in run sense69's purchase). The vendor refund screen (`0xA205E0`) compares that value with each
/// refund record's expiry (`+0x5B18`), so it is most likely the client's current time.
/// Decoded from the bitstream directly, since its schema tag isn't known yet.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct RefundRequest {
    pub instanced: bool,
    pub instance: u64,
    pub content: i16,
    pub stamp: u64,
}

pub fn refund_request(req: &[u8]) -> Option<RefundRequest> {
    let mut b = Bits { data: req, at: 0 };
    Some(RefundRequest {
        instanced: b.take(1)? != 0,
        instance: b.take(64)?,
        content: b.biased(16)? as i16,
        stamp: b.take(64)?,
    })
}

/// Log a 905 request's fields (no state change yet).
pub fn on_refund(req: &[u8]) {
    match refund_request(req) {
        Some(r) => tracing::warn!("      ⭐ VENDOR REFUND (905) decoded: {r:?} (not applied yet)"),
        None => tracing::warn!("      ⛔ vendor refund (905): {} bytes is too short to decode", req.len()),
    }
}

/// Apply one purchase to the state. Returns (description, new account slots changed, item sidecar).
fn apply(st: &mut State, vendor: u8, sale_index: u16) -> anyhow::Result<(String, Option<(u64, Vec<u8>)>)> {
    let sale = st.sales.get(&(vendor, sale_index)).cloned()
        .ok_or_else(|| anyhow::anyhow!("vendor {vendor} has no sale {sale_index} in D1_VENDOR_SALES"))?;
    // Costs: from the slots of the cost item's own bucket, where the client's price check
    // (0x26D6E0) sums them: the stack quantity at +0x10 of every slot holding that content index.
    let mut account = st.account.clone();
    let mut profile = st.profile.clone();
    for (ci, q, b) in &sale.costs {
        let (first, n, scope) = bucket(*b).ok_or_else(|| anyhow::anyhow!("unknown bucket {b:#x}"))?;
        let slots: Vec<u16> = (first..first + n).filter(|s| if scope == 1 {
            account.get(s).map(|e| e.0) == Some(*ci)
        } else {
            profile_entry(&profile, *s).0 == *ci
        }).collect();
        let quantity = |s: u16, a: &BTreeMap<u16, (u16, u32)>, p: &[u8]| if scope == 1 { a[&s].1 } else { profile_entry(p, s).1 };
        let have: u64 = slots.iter().map(|s| quantity(*s, &account, &profile) as u64).sum();
        anyhow::ensure!(have >= *q as u64, "{ci} (bucket {b:#x}): {have} < price {q}");
        let mut owed = *q;
        for s in slots {
            if owed == 0 {
                break;
            }
            let take = owed.min(quantity(s, &account, &profile));
            owed -= take;
            if scope == 1 {
                let e = account.get_mut(&s).unwrap();
                e.1 -= take;
            } else {
                let left = profile_entry(&profile, s).1 - take;
                write_slot(&mut profile, s, if left == 0 { 0xFFFF } else { *ci }, 0, left);
            }
        }
    }
    // The item: a free slot of its own bucket.
    let (first, n, scope) = bucket(sale.bucket).ok_or_else(|| anyhow::anyhow!("unknown bucket {:#x}", sale.bucket))?;
    let mut sidecar = None;
    let mut next_soid = st.next_soid;
    if scope == 0 {
        let slot = (first..first + n).find(|s| profile_entry(&profile, *s).0 == 0xFFFF)
            .ok_or_else(|| anyhow::anyhow!("bucket {:#x} is full", sale.bucket))?;
        let mut soid = 0u64;
        if sale.instanced {
            soid = next_soid;
            next_soid += 1;
            let mut item = st.template.clone();
            item[0..8].copy_from_slice(&soid.to_le_bytes());
            item[0x24..0x26].copy_from_slice(&sale.item.to_le_bytes());
            crate::investment::trials::blank(sale.item, &mut item);
            sidecar = Some((soid, encode(&st.oracle, "0x80801732", &item, "item")?.0));
        }
        write_slot(&mut profile, slot, sale.item, soid, 1);
        crate::vendors::purchase::open_slot_in(&mut profile, sale.bucket, sale.item);
    } else {
        let slot = (first..first + n).find(|s| !account.contains_key(s) || account[s].0 == sale.item)
            .ok_or_else(|| anyhow::anyhow!("account bucket {:#x} is full", sale.bucket))?;
        let have = account.get(&slot).map(|e| e.1).unwrap_or(0);
        account.insert(slot, (sale.item, have + 1));
    }
    st.account = account;
    st.profile = profile;
    st.next_soid = next_soid;
    Ok((format!("vendor {vendor} sale {sale_index}: item {} -> bucket {:#x}; costs {:?}", sale.item, sale.bucket, sale.costs), sidecar))
}

/// ⭐ Integration review findings 3, 14 and 25: with the player store on, the store is the one
/// source of truth for the current profile, wallet, refund records and next item SOID. Every vendor
/// op starts from it (a grant, an XP push or a completion may have changed it since this state's
/// last publish), so an op never publishes a profile that lacks them, and an instance SOID the
/// rewards minted is never minted again. The store's profile object is used when it is decoded.
fn sync_from_store(st: &mut State) -> anyhow::Result<()> {
    retake_save_turn();
    let Some((object, payload, slots, instances, next, refunds, guardian)) = crate::player_store::view(|s| {
        let a = &s.record.account;
        (s.chr().profile_object.clone(), s.chr().profile.clone(), a.slots.clone(), a.slot_instances.clone(), a.next_item_soid, a.refunds.clone(), s.character_soid())
    }) else {
        anyhow::ensure!(
            !crate::players::current_is_other(),
            "another player's op, and the player store is off (D1_MP=1 serves each player's vendor ops from their own record)"
        );
        return Ok(());
    };
    // Stream O3: another player's op must start from their own profile, never from the state's
    // last one (the responder's own player's): decode their served profile when the store has
    // no object yet.
    let object = match object {
        None if crate::players::current_is_other() => Some(
            crate::player_store::vendor_seed()
                .and_then(|v| v.profile)
                .ok_or_else(|| anyhow::anyhow!("this player's profile is not decoded yet"))?,
        ),
        // A profile just delivered (a grant) is decoded in the background; an op now must not
        // start from the state's older profile, so decode the store's current one here.
        None => match payload {
            Some(p) => Some(decode_object(&st.oracle, "0x80801743", &p, "sync-profile")?),
            None => None,
        },
        o => o,
    };
    if let Some(o) = object.filter(|o| o.len() == st.profile.len()) {
        st.profile = o;
    }
    st.account = slots;
    st.account_instances = instances;
    if let Some(n) = next {
        st.next_soid = st.next_soid.max(n);
    }
    st.refunds = refunds;
    st.guardian = Some(guardian);
    Ok(())
}

/// Stream O3: run `f` on a thread as the current player (the connection's own under `D1_MP=1`,
/// `players.rs`), so the op reads, edits and pushes that player's record.
pub(crate) fn spawn_as_player(f: impl FnOnce() + Send + 'static) {
    let who = crate::players::current();
    std::thread::spawn(move || crate::players::run_as(who, f));
}

/// Encode the account (only the intended fields, plus the inventory) and write both push files,
/// then write the change through to the player store (when on): `what` is the change, `removed` a
/// destroyed instance.
fn publish(st: &State, sidecar: Option<(u64, Vec<u8>)>, what: &str, removed: Option<u64>) -> anyhow::Result<()> {
    publish_marking(st, sidecar, what, removed, Vec::new())
}

/// [`publish`], marking `mission_items` given in the same save.
fn publish_marking(st: &State, sidecar: Option<(u64, Vec<u8>)>, what: &str, removed: Option<u64>, mission_items: Vec<u32>) -> anyhow::Result<()> {
    publish_with(st, sidecar, what, removed, mission_items, None)
}

/// [`publish_marking`], with another Guardian's change in the same save.
fn publish_with(st: &State, sidecar: Option<(u64, Vec<u8>)>, what: &str, removed: Option<u64>, mission_items: Vec<u32>, other: Option<crate::player_store::OtherGuardian>) -> anyhow::Result<()> {
    let sent = sidecar.as_ref().map(|s| s.0);
    let bare = crate::player_store::view(|s| {
        let has = |soid| Some(soid) == sent || s.chr().items.iter().any(|i| i.soid == soid);
        without_element(st, s.record.account.next_item_soid?..st.next_soid, has)
    });
    if let Some(soid) = bare.flatten() {
        anyhow::bail!("{what}: new item {soid:#x} is listed without its element, which empties the client's Director");
    }
    let account = account_payload(&st.oracle, &st.account, &st.account_instances, &st.refunds)?;
    // D1_LIGHT_FROM_GEAR: the pushed profile carries no stat override (Light follows the gear).
    let mut object = st.profile.clone();
    if crate::player_store::light_from_gear() {
        crate::player_store::clear_stat_override(&mut object);
    }
    let (profile, _) = encode(&st.oracle, "0x80801743", &object, "profile")?;
    still_plays(st, what)?;
    // Stream O3: the player's own push files (player_store::player_file).
    if let Some(p) = crate::player_store::account_push_file() {
        static LAST: Mutex<BTreeMap<u64, Vec<u8>>> = Mutex::new(BTreeMap::new());
        let mut last = LAST.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        write_account_if_changed(&mut last, account_ids()[0], &p, &account)?;
    }
    crate::player_store::commit_and_push(crate::player_store::VendorCommit {
        profile_payload: profile,
        profile_object: st.profile.clone(),
        account_payload: account,
        slots: st.account.clone(),
        slot_instances: st.account_instances.clone(),
        next_item_soid: st.next_soid,
        refunds: st.refunds.clone(),
        added: sidecar,
        removed,
        mission_items,
        other,
        what: what.to_string(),
    });
    Ok(())
}

/// A change of Guardian waits for an op's save turn, but not for ever: an op that took longer read another one's profile.
fn still_plays(st: &State, what: &str) -> anyhow::Result<()> {
    let plays = crate::player_store::view(|s| s.character_soid());
    anyhow::ensure!(st.guardian.is_none() || plays == st.guardian, "{what}: another Guardian plays by now; nothing is changed");
    Ok(())
}

/// A listed item whose instance is one of the `new` ones and which `has` no element.
fn without_element(st: &State, new: std::ops::Range<u64>, has: impl Fn(u64) -> bool) -> Option<u64> {
    use crate::progression::layout::{ITEM_SLOTS, ITEM_SLOT_COUNT, ITEM_SLOT_STRIDE};
    let slots = (0..ITEM_SLOT_COUNT).filter_map(|i| {
        let at = ITEM_SLOTS + ITEM_SLOT_STRIDE * i;
        let slot = st.profile.get(at..at + 16)?;
        (slot[..2] != [0xFF, 0xFF]).then(|| u64::from_le_bytes(slot[8..].try_into().unwrap()))
    });
    slots.chain(st.account_instances.values().copied()).find(|soid| new.contains(soid) && !has(*soid))
}

/// An equip changes no account field: a payload equal to the last one written for this account
/// (`last`, by account SOID) is not written again (it cost a push per swap). Per account, so one
/// player's push never stands in for another's.
fn write_account_if_changed(last: &mut BTreeMap<u64, Vec<u8>>, account: u64, path: &std::path::Path, payload: &[u8]) -> std::io::Result<()> {
    if last.get(&account).map(Vec::as_slice) != Some(payload) {
        crate::player_store::write_push_file(path, payload)?;
        last.insert(account, payload.to_vec());
    }
    Ok(())
}

/// The account object's inventory (`0x80800FE6`, field [6]) for `slots` and their instances: every
/// entry empty (`0xFFFF`) but the slots that hold something.
pub(crate) fn account_inventory(slots: &BTreeMap<u16, (u16, u32)>, instances: &BTreeMap<u16, u64>) -> Vec<u8> {
    let mut inv = vec![0u8; 10_440];
    for s in 0..ACCOUNT_ENTRIES {
        inv[8 + 32 * s..8 + 32 * s + 2].copy_from_slice(&[0xFF, 0xFF]);
    }
    for (slot, (ci, q)) in slots {
        let e = 8 + 32 * *slot as usize;
        if e + 0x14 > inv.len() {
            continue;
        }
        inv[e..e + 2].copy_from_slice(&ci.to_le_bytes());
        inv[e + 0x10..e + 0x14].copy_from_slice(&q.to_le_bytes());
        if let Some(i) = instances.get(slot) {
            inv[e + 8..e + 16].copy_from_slice(&i.to_le_bytes());
        }
    }
    inv
}

/// ⭐ The account push for a wallet: the inventory (field [6]) and the refund records (field [20])
/// encoded with the client's codec, in the account RSAT a purchase pushes. The vendor state's
/// [`publish`] and the player store's own account push (`player_store::push_account`, stream O2:
/// the store on, the vendor state off) both build it here.
pub(crate) fn account_payload(oracle: &str, slots: &BTreeMap<u16, (u16, u32)>, instances: &BTreeMap<u16, u64>, refunds: &[RefundRecord]) -> anyhow::Result<Vec<u8>> {
    // The same player's same wallet encodes to the same payload: keep the last one (a codec run is seconds).
    static LAST: Mutex<Option<(String, Vec<u8>)>> = Mutex::new(None);
    let key = account_key(slots, instances, refunds);
    if let Some((k, payload)) = LAST.lock().map_err(|_| anyhow::anyhow!("poisoned"))?.as_ref() {
        if *k == key {
            return Ok(payload.clone());
        }
    }
    let payload = account_payload_uncached(oracle, slots, instances, refunds)?;
    *LAST.lock().map_err(|_| anyhow::anyhow!("poisoned"))? = Some((key, payload.clone()));
    Ok(payload)
}

/// The payload's account, character and profile SOIDs.
fn account_ids() -> [u64; 3] {
    [
        crate::env_soid("D1_ACCOUNT_SOID", 0xD100_0000_0000_0001),
        crate::env_soid("D1_CHARACTER_SOID", 0xD100_0000_0000_0101),
        crate::env_soid("D1_PROFILE_SOID", 0xD100_0000_0000_0201),
    ]
}

/// Everything [`account_payload`] encodes. The ids are part of it: new players hold the same wallet, and
/// a client that is sent another player's account drops the connection at every sign-in.
fn account_key(slots: &BTreeMap<u16, (u16, u32)>, instances: &BTreeMap<u16, u64>, refunds: &[RefundRecord]) -> String {
    format!("{:x?}|{:x?}|{slots:?}|{instances:?}|{refunds:?}", account_ids(), listed_guardians())
}

/// The characters the account lists: with a store, all the player's Guardians.
fn listed_guardians() -> Vec<u64> {
    let own = account_ids()[1];
    crate::player_store::playing(own).map_or_else(|| vec![own], crate::player_store::guardian_list)
}

fn account_payload_uncached(oracle: &str, slots: &BTreeMap<u16, (u16, u32)>, instances: &BTreeMap<u16, u64>, refunds: &[RefundRecord]) -> anyhow::Result<Vec<u8>> {
    let mut inventory = account_inventory(slots, instances);
    for (slot, serial) in crate::player_store::account_serials(slots, instances) {
        let e = 8 + 32 * slot as usize;
        inventory[e + 0x14..e + 0x18].copy_from_slice(&serial.to_le_bytes());
        let next = u32::from_le_bytes(inventory[..4].try_into().unwrap()).max(serial + 1);
        inventory[..4].copy_from_slice(&next.to_le_bytes());
    }
    let (bits, n) = encode(oracle, "0x80800fe6", &inventory, &unique_name("account-inventory"))?;
    let [acct, _, prof] = account_ids();
    let refunds = if refunds.is_empty() {
        None
    } else {
        Some(encode(oracle, "0x8080174f", &refund_object(refunds), &unique_name("account-refunds"))?)
    };
    let mut fields: Vec<(u32, &[u8], usize)> = vec![(6, &bits, n)];
    if let Some((rb, rn)) = &refunds {
        fields.push((20, rb, *rn));
    }
    Ok(d1_bap::account_rsat_with_fields(acct, &listed_guardians(), prof, &fields))
}

/// Whether the vendor state is on (`D1_VENDOR_SALES` and its inputs loaded).
pub fn active() -> bool {
    state().lock().map(|s| s.is_some()).unwrap_or(false)
}

/// The profile object the vendor state serves (None when it is off).
pub fn current_profile() -> Option<Vec<u8>> {
    state().lock().ok()?.as_ref().map(|s| s.profile.clone())
}

/// Keep the purchase state's profile equal to the profile the client last received: decode each
/// pushed profile payload (`D1_PROFILE_PUSH_FILE`, e.g. the post-mission completion) with the client's
/// codec and adopt it, so `D1_VENDOR_PROFILE_OBJ` only has to match the profile served at boot.
pub fn note_profile_pushed(payload: Vec<u8>) {
    if off() {
        return;
    }
    spawn_as_player(move || {
        let Ok(mut guard) = state().lock() else { return };
        let Some(st) = guard.as_mut() else { return };
        let decoded = (|| -> anyhow::Result<Vec<u8>> {
            let o = decode_object(&st.oracle, "0x80801743", &payload, "pushed-profile")?;
            anyhow::ensure!(o.len() == st.profile.len(), "decoded {} bytes, expected {}", o.len(), st.profile.len());
            Ok(o)
        })();
        match decoded {
            Ok(o) => {
                st.profile = o;
                tracing::warn!("      vendor purchases: profile state follows the pushed profile");
            }
            Err(e) => tracing::warn!("      ⛔ vendor purchases: could not adopt the pushed profile: {e}"),
        }
    });
}

/// The player store's wallet or profile changed outside a vendor request (a reward grant from the
/// activity host, `player_store::run_grant`): take both from the store, and the new instances' encoded
/// elements, and publish the account and profile the way a purchase does, so the client receives
/// them and the next purchase starts from them. Each instance goes out as its own push (a push
/// carries one item, `D1_PROFILE_PUSH_FILE`'s `.item` / `.soid`), the next once the client took the
/// last. Returns false when the vendor state is off (`D1_VENDOR_SALES` unset): the caller pushes
/// through the player store instead (`player_store::push_account`).
pub fn adopt_store_state(items: Vec<u64>, what: &str) -> bool {
    let _own = between_ops();
    let Ok(mut guard) = state().lock() else { return false };
    let Some(st) = guard.as_mut() else {
        return false;
    };
    // Stream O3: this player's own record (a grant for another player runs as them), as it is now:
    // another vendor op may have changed it since the grant.
    if let Err(e) = sync_from_store(st) {
        tracing::warn!("      ⛔ {what}: {e:#}; the store pushes instead");
        return false;
    }
    if let Some(max) = items.iter().map(|soid| *soid + 1).max() {
        st.next_soid = st.next_soid.max(max);
    }
    let mut soids: Vec<Option<u64>> = items.into_iter().map(Some).collect();
    if soids.is_empty() {
        soids.push(None);
    }
    let mut worn = Vec::new();
    for (i, soid) in soids.into_iter().enumerate() {
        if i > 0 {
            save_turn_over(); // a publish that failed kept it
            crate::player_store::wait_for_push_taken();
            // The save turn was free meanwhile.
            if let Err(e) = sync_from_store(st) {
                tracing::warn!("      ⛔ {what}: {e:#}; the items left reach the client at the next sign-on");
                break;
            }
        }
        // As the store holds it now: an item that left meanwhile is not written back.
        let sidecar = soid.and_then(|soid| {
            crate::player_store::view(|s| s.chr().items.iter().find(|i| i.soid == soid).map(|i| (soid, i.element.clone()))).flatten()
        });
        let soid = sidecar.as_ref().map(|s| s.0);
        match publish(st, sidecar, what, None) {
            Ok(()) => {
                tracing::warn!("      ⭐ {what}: account and profile pushed{}", soid.map(|s| format!(" with item {s:#x}")).unwrap_or_default());
                worn.extend(soid.and_then(|s| worn_entry(&st.profile, s)));
            }
            Err(e) => tracing::warn!("      ⛔ {what}: the push failed: {e:#}"),
        }
    }
    // A first weapon arrives equipped: without this it is in the menu but not in the hands. All in
    // one write, so two weapons of one grant do not overwrite each other.
    if !worn.is_empty() {
        follow(worn);
    }
    true
}

/// Handle a 901 request body off the conversation's task: the oracle calls take seconds.
pub fn on_buy(req: Vec<u8>) {
    if off() {
        return;
    }
    spawn_as_player(move || {
        let own = between_ops();
        let mut guard = match state().lock() {
            Ok(g) => g,
            Err(_) => return,
        };
        let Some(st) = guard.as_mut() else { return };
        if let Err(e) = sync_from_store(st) {
            tracing::warn!("      ⛔ vendor op NOT applied: {e:#}");
            return;
        }
        let result = (|| -> anyhow::Result<String> {
            let (vendor, sale, stamp) = decode_request(&st.oracle, &req)?;
            // ⭐ Stream I (D1_SOCIAL=1): the manifest's rules, decodes, bounties and Armsday.
            if crate::social_hooks::enabled() {
                return social_buy(st, vendor, sale, stamp);
            }
            let (what, sidecar) = apply(st, vendor, sale)?;
            // The refund record the client's refund screen needs (account field [20]).
            let s = &st.sales[&(vendor, sale)];
            let window = refund_window_for_item(s.vendor_hash, Some(s.item));
            let note = match window {
                Some(window) => {
                    st.refunds.push(RefundRecord {
                        vendor, sale, item: s.item, instance: sidecar.as_ref().map(|x| x.0).unwrap_or(0),
                        costs: s.costs.iter().map(|&(content, quantity, _)| (content, quantity)).collect(),
                        bought: stamp, expires: stamp.saturating_add(window),
                    });
                    format!("refund record until {:#x} (bought at {stamp:#x})", stamp.saturating_add(window))
                }
                None => format!("vendor {:#x} refunds nothing (refund-policies.tsv): no refund record", s.vendor_hash),
            };
            publish(st, sidecar, &format!("purchase: {what}"), None)?;
            Ok(format!("{what}; {note}"))
        })();
        let bought = result.is_ok();
        if bought {
            hand_out_mission_items(crate::players::current());
        }
        match result {
            Ok(what) => tracing::warn!("      ⭐⭐ VENDOR PURCHASE APPLIED: {what}; pushes written"),
            Err(e) => tracing::warn!("      ⛔ vendor purchase NOT applied: {e}"),
        }
        drop(guard);
        drop(own);
        if bought {
            crate::investment::starter_quest::on_bought();
        }
    });
}

/// How long a purchase from `vendor_hash` can be returned (seconds of the 901's clock), or None.
/// `D1_REFUND_WINDOW` (seconds) sets its length (finding 15: not which purchases). With the player store on
/// (`D1_STORE=1`), D1's rule from the manifest: Eververse and its Silver Dust store only, 15 minutes
/// (progression::RefundPolicies). With it off, every purchase gets 1,800, as the lab has run since
/// #167, so the lab's behaviour is unchanged.
fn refund_window(vendor_hash: u32) -> Option<u64> {
    refund_window_for_item(vendor_hash, None)
}

fn refund_window_for_item(vendor_hash: u32, content: Option<u16>) -> Option<u64> {
    let forced = std::env::var("D1_REFUND_WINDOW").ok().and_then(|v| v.parse().ok());
    let store = crate::player_store::enabled().then(crate::progression::RefundPolicies::load);
    refund_window_for_item_with(vendor_hash, content, forced, store.as_ref())
}

/// [`refund_window_for_item`] without the environment.
///
/// Integration review, finding 15: `D1_REFUND_WINDOW` is the window's **length**, and which
/// purchases are refundable is the game's rule, the same with `D1_SOCIAL` on and off. With the
/// store on that rule is the manifest's refund policy (Eververse and its Silver Dust store, per
/// item), and a purchase it does not refund gets no record whatever the knob says, as the social
/// path (`vendors::purchase::buy`, which keeps a receipt only for a refundable rule) always did.
/// With the store off there is no policy and every purchase is refundable, as the lab has run
/// since #167 (1,800 s, or the knob's).
fn refund_window_for_item_with(vendor_hash: u32, content: Option<u16>, forced: Option<u64>, policies: Option<&crate::progression::RefundPolicies>) -> Option<u64> {
    let policy = match (policies, content) {
        (Some(p), Some(ci)) => Some(p.window_secs(vendor_hash, Some(crate::content::item_hash(ci)?))),
        (Some(p), None) => Some(p.window_secs(vendor_hash, None)),
        (None, _) => None,
    };
    match (policy, forced) {
        (Some(None), _) => None,
        (_, Some(w)) => Some(w),
        (Some(w), None) => w,
        (None, None) => Some(1800),
    }
}

/// The refund window of one sale: its vendor's policy, narrowed to the sold item when the store
/// is on (`refund_window_for_item`). An unknown sale has its vendor's (none) window.
fn sale_refund_window(sale: Option<&Sale>) -> Option<u64> {
    match sale {
        Some(s) => refund_window_for_item(s.vendor_hash, Some(s.item)),
        None => refund_window(0),
    }
}

/// [`refund_window`] without the environment: `policies` is Some when the store is on.
#[cfg(test)]
fn refund_window_with(vendor_hash: u32, forced: Option<u64>, policies: Option<&crate::progression::RefundPolicies>) -> Option<u64> {
    refund_window_for_item_with(vendor_hash, None, forced, policies)
}

/// The profile's equipped item SOIDs: 20 x u64 at +0x2B80 (`d1-oracle profile layout`).
const EQUIPPED: usize = 0x2B80;

/// The equipped-array index of a bucket, read from the geared fixture (each equipped instance's
/// inventory slot gives its bucket): subclass, the five armour pieces, the three weapons, the vehicle
/// and the ghost. The emblem bucket (0x19) is index 12: the build's item-art-arrangement table gives
/// the emblem (content 1512) equip slot 12, "character+0x2B80+slot*8" (capture-rig item-art-arrangement
/// header), and the client's emblem reader takes equipment slot 12 (d1-oracle `EMBLEM_SLOT`). Other
/// buckets are not known yet.
pub(crate) fn equipped_index(ordinal: u8) -> Option<usize> {
    Some(match ordinal {
        0x06 => 0,
        0x07..=0x0B => 1 + (ordinal - 0x07) as usize,
        0x02..=0x04 => 6 + (ordinal - 0x02) as usize,
        0x0D => 10,
        0x0E => 11,
        // The items' own definitions name these (the `equip_slot` column of `d1-oracle
        // art-arrangement write`, which is also the peer card's equipment entry): every ship
        // tested reads 9, emblem 12, shader 13, emote 14, horn 15, artifact 16 (13 Nov, 56578).
        0x0C => 9,
        0x19 => 12,
        0x1B => 13,
        0x1C => 14,
        0x1E => 15,
        0x24 => 16,
        _ => return None,
    })
}

/// Apply a 403 `inventory_equip_item`: point the equipped entry of the item's bucket at it.
fn apply_equip(profile: &mut [u8], instance: u64) -> anyhow::Result<String> {
    let slot = (0..340u16).find(|s| {
        let e = PROFILE_SLOTS + 32 * *s as usize;
        u64::from_le_bytes(profile[e + 8..e + 16].try_into().unwrap()) == instance
    }).ok_or_else(|| anyhow::anyhow!("instance {instance:#x} is in no profile slot"))?;
    let ordinal = BUCKETS.iter().find(|b| b.3 == 0 && b.1 <= slot && slot < b.1 + b.2).map(|b| b.0)
        .ok_or_else(|| anyhow::anyhow!("slot {slot} is in no character bucket"))?;
    let index = equipped_index(ordinal).ok_or_else(|| anyhow::anyhow!("bucket {ordinal:#x} has no known equipped index"))?;
    let at = EQUIPPED + 8 * index;
    let old = u64::from_le_bytes(profile[at..at + 8].try_into().unwrap());
    profile[at..at + 8].copy_from_slice(&instance.to_le_bytes());
    Ok(format!("{instance:#x} (slot {slot}, bucket {ordinal:#x}) equipped at index {index}, replacing {old:#x}"))
}

/// Decode a 403 request (`0x80801942`, one u64) with the client's codec.
fn decode_instance(oracle: &str, req: &[u8]) -> anyhow::Result<u64> {
    let hex: String = req.iter().map(|b| format!("{b:02x}")).collect();
    let o = crate::oracle_proc::Command::new(oracle).args(["object", "--tag", "0x80801942", "--decode", &hex]).output()?;
    let text = String::from_utf8_lossy(&o.stdout);
    text.lines().find_map(|l| l.trim().strip_prefix("+0x0000").map(|v| u64::from_str_radix(v.trim().trim_start_matches("0x"), 16)))
        .ok_or_else(|| anyhow::anyhow!("no +0x0000 in the decoded 403 request"))?
        .map_err(Into::into)
}

/// A 403 body read without the codec: the requests seen carry the instance as the first 8 bytes,
/// big-endian, then one zero byte (`d10000000001000a00` = `0xd10000000001000a`). Taken only when
/// that instance is in one of `profile`'s slots, so a body of another shape falls back to the codec.
fn quick_instance(req: &[u8], profile: &[u8]) -> Option<u64> {
    if req.len() != 9 || req[8] != 0 {
        return None;
    }
    let instance = u64::from_be_bytes(req[..8].try_into().ok()?);
    (instance != 0 && (0..340u16).any(|s| {
        let e = PROFILE_SLOTS + 32 * s as usize;
        profile.get(e + 8..e + 16).is_some_and(|b| u64::from_le_bytes(b.try_into().unwrap()) == instance)
    }))
    .then_some(instance)
}

/// One player's 403s: the newest taken and the newest applied. An equip that a newer one overtook while
/// it waited is applied to the profile but not pushed, so rapid swaps push once (the newest), not each in
/// turn. An older one that reaches the state after a newer was applied is dropped, so a late equip never
/// puts back the weapon the player swapped away from.
#[derive(Clone, Copy, Default)]
struct Equips {
    latest: u64,
    done: u64,
}

/// `f` on `account`'s [`Equips`]: one player's swaps never overtake another's.
fn equips<T>(account: u64, f: impl FnOnce(&mut Equips) -> T) -> T {
    static EQUIPS: Mutex<BTreeMap<u64, Equips>> = Mutex::new(BTreeMap::new());
    f(EQUIPS.lock().unwrap_or_else(|e| e.into_inner()).entry(account).or_default())
}

/// Takes the next ticket for an equip of `account`.
fn take_equip(account: u64) -> u64 {
    equips(account, |e| {
        e.latest += 1;
        e.latest
    })
}

/// Marks an equip (account, ticket) applied however its handler ends.
struct DoneOnDrop(u64, u64);
impl Drop for DoneOnDrop {
    fn drop(&mut self) {
        equips(self.0, |e| e.done = e.done.max(self.1));
    }
}

/// Handle a 403 request body: equip the item in the purchase state's profile and push it.
pub fn on_equip(req: Vec<u8>) {
    if off() {
        return;
    }
    let account = crate::env_soid("D1_ACCOUNT_SOID", 0xD100_0000_0000_0001);
    let ticket = take_equip(account);
    spawn_as_player(move || {
        // A profile push already waiting for the client (e.g. the item manager's grant) goes first:
        // reading the store before it lands would push a profile without it after it (a grant that
        // appeared and then vanished, 13 November).
        crate::player_store::wait_for_push_taken();
        let _own = between_ops();
        let Ok(mut guard) = state().lock() else { return };
        let Some(st) = guard.as_mut() else { return };
        if let Err(e) = sync_from_store(st) {
            tracing::warn!("      ⛔ vendor op NOT applied: {e:#}");
            return;
        }
        let superseded = || equips(account, |e| e.latest) != ticket;
        if equips(account, |e| e.done) > ticket {
            tracing::warn!("      equip #{ticket} dropped: a newer equip was applied first");
            return;
        }
        let _done = DoneOnDrop(account, ticket);
        let result = (|| -> anyhow::Result<(String, u64)> {
            let instance = match quick_instance(&req, &st.profile) {
                Some(i) => i,
                None => decode_instance(&st.oracle, &req)?,
            };
            if superseded() && !crate::social_hooks::enabled() {
                let mut profile = st.profile.clone();
                let what = apply_equip(&mut profile, instance)?;
                st.profile = profile;
                anyhow::bail!("{what}: overtaken by a newer equip, which pushes the profile");
            }
            // ⭐ Stream I (D1_SOCIAL=1): the game's equip rules (one exotic, class gear, the level to wear it).
            if crate::social_hooks::enabled() {
                let what = with_wire_store(st, |w, _| { let chr = w.character.id; crate::inventory_ops::equip(w, crate::tables::tables(), chr, instance).map_err(|e| e.to_string()) })?;
                publish(st, None, &format!("equip: {what}"), None)?;
                return Ok((what, instance));
            }
            let mut profile = st.profile.clone();
            let what = apply_equip(&mut profile, instance)?;
            st.profile = profile;
            publish(st, None, &format!("equip: {what}"), None)?;
            Ok((what, instance))
        })();
        let applied = result.as_ref().ok().map(|r| r.1);
        match result {
            Ok((what, instance)) => {
                tracing::warn!("      ⭐⭐ EQUIP APPLIED: {what}; profile push written");
                // The Guardian in the world follows the peer card and character object, not the
                // profile: with the store on, they follow the equip too (pushed on the next echo).
                if crate::player_store::enabled() && !superseded() {
                    if let Some((content, index)) = equipped_entry(&st.profile, instance) {
                        follow(vec![(instance, content, index)]);
                    }
                }
            }
            Err(e) => tracing::warn!("      ⛔ equip NOT applied: {e}"),
        }
        drop(guard);
        if let Some(instance) = applied {
            crate::investment::starter_quest::on_equipped(instance);
        }
    });
}

/// `instance` as `(instance, content, equipped entry)` when a decoded profile has it equipped, not only carried.
fn worn_entry(profile: &[u8], instance: u64) -> Option<(u64, u16, usize)> {
    let (content, index) = equipped_entry(profile, instance)?;
    (crate::player_store::equipped_at(profile, index) == instance).then_some((instance, content, index))
}

/// The in-world loadout follows the just equipped items, on its own thread.
fn follow(items: Vec<(u64, u16, usize)>) {
    spawn_as_player(move || match crate::player_store::follow_equips(&items, None) {
        Ok(w) => tracing::warn!("      ⭐⭐ EQUIP LOADOUT: {w}"),
        Err(e) => tracing::warn!("      ⛔ equip: the in-world loadout did not follow ({e:#}); it follows at the next sign-on"),
    });
}

/// The content index and equipped-array entry of `instance` in a decoded profile, when it sits in a
/// character bucket with a known entry.
pub(crate) fn equipped_entry(profile: &[u8], instance: u64) -> Option<(u16, usize)> {
    if instance == 0 {
        return None;
    }
    let slot = (0..340u16).find(|s| {
        let e = PROFILE_SLOTS + 32 * *s as usize;
        profile.get(e + 8..e + 16).is_some_and(|b| u64::from_le_bytes(b.try_into().unwrap()) == instance)
    })?;
    let ordinal = BUCKETS.iter().find(|b| b.3 == 0 && b.1 <= slot && slot < b.1 + b.2).map(|b| b.0)?;
    Some((profile_entry(profile, slot).0, equipped_index(ordinal)?))
}

/// A 402's `(instanced, instance, content index, action)`, by the codec the investment services use.
fn decode_item_action(req: &[u8]) -> anyhow::Result<(bool, u64, u16, i32)> {
    let (item, action) = d1_bap::investment_ops::decode_item_action(req).ok_or_else(|| anyhow::anyhow!("a short 402 request"))?;
    Ok((item.instanced, item.instance, item.index as u16, action))
}

/// What dismantling one item gives back: `content_index -> [(content, quantity, bucket)]`, from
/// `D1_DISMANTLE_YIELDS` (`content_index content:quantity:bucket,...`, `#` comments). The yields
/// were the original servers' rules, not client data, so each row must cite its source; an item
/// with no row gives nothing back (logged), never an invented amount.
fn dismantle_yields() -> HashMap<u16, Vec<(u16, u32, u8)>> {
    let Some(path) = std::env::var_os("D1_DISMANTLE_YIELDS") else { return HashMap::new() };
    let text = std::fs::read_to_string(&path).unwrap_or_default();
    parse_yields(&text)
}

fn parse_yields(text: &str) -> HashMap<u16, Vec<(u16, u32, u8)>> {
    let hex = |s: &str| u8::from_str_radix(s.trim_start_matches("0x"), 16).ok();
    text.lines().map(|l| l.split('#').next().unwrap_or("").trim()).filter(|l| !l.is_empty()).filter_map(|l| {
        let (ci, rest) = l.split_once(char::is_whitespace)?;
        let ys = rest.split(',').filter_map(|y| {
            let p: Vec<&str> = y.trim().split(':').collect();
            Some((p.first()?.parse().ok()?, p.get(1)?.parse().ok()?, hex(p.get(2)?)?))
        }).collect();
        Some((ci.trim().parse().ok()?, ys))
    }).collect()
}

/// Apply a dismantle (a 402 for one instanced item): empty its profile slot and credit its yields.
/// An equipped item can't be dismantled (the game offers no Dismantle on it).
fn apply_dismantle(st: &mut State, instance: u64, content: u16, yields: &[(u16, u32, u8)]) -> anyhow::Result<String> {
    anyhow::ensure!(instance != 0, "a 402 without an instance (a stack) is not handled yet");
    let mut profile = st.profile.clone();
    let mut account = st.account.clone();
    let slot = (0..340u16).find(|s| {
        let e = PROFILE_SLOTS + 32 * *s as usize;
        u64::from_le_bytes(profile[e + 8..e + 16].try_into().unwrap()) == instance
    }).ok_or_else(|| anyhow::anyhow!("instance {instance:#x} is in no profile slot"))?;
    let held = profile_entry(&profile, slot).0;
    anyhow::ensure!(held == content, "slot {slot} holds content {held}, the request names {content}");
    let equipped = (0..20).any(|i| u64::from_le_bytes(profile[EQUIPPED + 8 * i..EQUIPPED + 8 * i + 8].try_into().unwrap()) == instance);
    anyhow::ensure!(!equipped, "{instance:#x} is equipped");
    let e = PROFILE_SLOTS + 32 * slot as usize;
    // The lock service 406 sets (`investment::item_lock`).
    anyhow::ensure!(profile[e + 0x18] & 1 == 0, "{instance:#x} is locked");
    write_slot(&mut profile, slot, 0xFFFF, 0, 0);
    for (ci, q, b) in yields {
        let (first, n, scope) = bucket(*b).ok_or_else(|| anyhow::anyhow!("unknown bucket {b:#x}"))?;
        if scope == 1 {
            let at = (first..first + n).find(|s| account.get(s).map(|x| x.0) == Some(*ci))
                .or_else(|| (first..first + n).find(|s| !account.contains_key(s)))
                .ok_or_else(|| anyhow::anyhow!("account bucket {b:#x} is full"))?;
            let have = account.get(&at).map(|x| x.1).unwrap_or(0);
            // What is over the currency's cap is lost.
            let after = crate::player_store::capped(*ci, have, i64::from(have) + i64::from(*q)) as u32;
            account.insert(at, (*ci, after));
        } else {
            let at = (first..first + n).find(|s| profile_entry(&profile, *s).0 == *ci)
                .or_else(|| (first..first + n).find(|s| profile_entry(&profile, *s).0 == 0xFFFF))
                .ok_or_else(|| anyhow::anyhow!("bucket {b:#x} is full"))?;
            let have = profile_entry(&profile, at).1;
            let after = crate::player_store::capped(*ci, have, i64::from(have) + i64::from(*q)) as u32;
            write_slot(&mut profile, at, *ci, 0, after);
        }
    }
    st.profile = profile;
    st.account = account;
    Ok(format!("{instance:#x} (content {content}, slot {slot}) dismantled; yields {yields:?}"))
}

/// The dismantle a 402 asks for, applied to `st`: what happened and the instance that went.
fn dismantle_request(st: &mut State, req: &[u8]) -> anyhow::Result<(String, u64)> {
    // Live dismantles send 0 or 1.
    let (instanced, instance, content, action) = decode_item_action(req)?;
    anyhow::ensure!(instanced, "only an instanced item's dismantle is handled (content {content}, action {action})");
    anyhow::ensure!(matches!(action, 0 | 1), "action {action} on content {content} is not a dismantle");
    // Action 1 on a bounty or quest step is its turn-in: one `investment` did not serve must not cost its reward.
    anyhow::ensure!(action == 0 || !crate::investment::bounties::is_bounty(content), "content {content} is a bounty or quest step's turn-in: not dismantled");
    let table = dismantle_yields();
    let yields = table.get(&content).cloned()
        .or_else(|| crate::social_hooks::placeholder_yields(content)) // Stream I, labelled stand-ins
        .unwrap_or_default();
    let mut what = apply_dismantle(st, instance, content, &yields)?;
    if !table.contains_key(&content) && !yields.is_empty() {
        what.push_str(" (PLACEHOLDER yields, D1_DISMANTLE_PLACEHOLDER=1: not sourced)");
    } else if !table.contains_key(&content) {
        what.push_str(" (no D1_DISMANTLE_YIELDS row for this item: nothing given back)");
    }
    Ok((what, instance))
}

/// Handle a 402 request body: dismantle the item in the purchase state's profile and push it.
pub fn on_item_action(req: Vec<u8>) {
    if off() {
        return;
    }
    spawn_as_player(move || {
        let own = between_ops();
        let Ok(mut guard) = state().lock() else { return };
        let Some(st) = guard.as_mut() else { return };
        if let Err(e) = sync_from_store(st) {
            tracing::warn!("      ⛔ vendor op NOT applied: {e:#}");
            return;
        }
        let result = (|| -> anyhow::Result<String> {
            let (what, instance) = dismantle_request(st, &req)?;
            publish(st, None, &format!("dismantle: {what}"), Some(instance))?;
            Ok(what)
        })();
        match result {
            Ok(what) => tracing::warn!("      ⭐⭐ DISMANTLE APPLIED: {what}; pushes written"),
            Err(e) => return tracing::warn!("      ⛔ dismantle NOT applied: {e}"),
        }
        drop(guard);
        drop(own);
        let content = decode_item_action(&req).ok().map(|r| r.2);
        if let Some(word) = content.and_then(crate::investment::counts::salvage) {
            crate::investment::starter_quest::on_counted(crate::investment::counts::Event::Medal(&word), 0);
        }
        let module = content.and_then(crate::investment::sleeper::on_dismantled);
        if let Some(what) = module {
            tracing::warn!("      ⭐ {what}");
        }
    });
}

// ═══════════════════════════════════════════════════════════════════════════════════════════════
//  ⭐ Stream I (2026-11-05): the social services on the purchase state. The services
//  (`crate::vendors`, `crate::inventory_ops`, ...) act on a `store::WireStore` built from this
//  state; the result is written back and published like a purchase, so the player store (#307)
//  persists it through `note_vendor`. Only with `D1_SOCIAL=1`.
// ═══════════════════════════════════════════════════════════════════════════════════════════════

/// Run `f` on the state as a `WireStore` (with the receipts as the store's), and adopt the result
/// only when `f` succeeds.
fn with_wire_store<T>(st: &mut State, f: impl FnOnce(&mut crate::store::WireStore, &HashMap<(u8, u16), Sale>) -> Result<T, String>) -> anyhow::Result<T> {
    let mut w = crate::social_hooks::wire_store(st.account.clone(), st.account_instances.clone(), st.profile.clone(), st.next_soid);
    let chr = w.character.id;
    let receipts = st.refunds.iter().map(|r| crate::social_hooks::receipt_from(r, &st.sales)).collect();
    crate::store::PlayerStore::set_receipts(&mut w, chr, receipts);
    // Integration review, finding 12: a refused op changes nothing, so the side store it took
    // (bounty progress, Armsday counters, XP waiting for the store) goes back as it was.
    let before = w.side.clone();
    let out = match f(&mut w, &st.sales) {
        Ok(out) => out,
        Err(e) => {
            crate::social_hooks::keep_side(before);
            anyhow::bail!(e);
        }
    };
    st.refunds = crate::store::PlayerStore::receipts(&w, chr).iter().map(crate::social_hooks::refund_from).collect();
    st.account = w.account.clone();
    st.account_instances = w.account_instances.clone();
    st.profile = w.profile.clone();
    st.next_soid = w.next_soid;
    crate::social_hooks::keep_side(w.side);
    Ok(out)
}

/// A 901 through `vendors::purchase::buy`: the sold item's element (an instance) is built from the
/// item template as `apply` does.
fn social_buy(st: &mut State, vendor: u8, sale: u16, stamp: u64) -> anyhow::Result<String> {
    let waits = |s: &Sale| crate::investment::starter_quest::waits_at_kiosk(s.item);
    anyhow::ensure!(vendor != crate::investment::starter_quest::KIOSK || st.sales.get(&(vendor, sale)).is_some_and(waits), "the step of sale {vendor}.{sale} was not abandoned");
    // The refund window of this sale's item (stream O2: per sale, as the manifest's refund
    // policy lists items, not per vendor; `refund_window_for_item`).
    let opts = crate::social_hooks::buy_options(sale_refund_window(st.sales.get(&(vendor, sale))));
    // All or nothing: the same shape as `give_item`, so a failed element encode or push leaves no
    // ghost item and no spent SOID. (TODO: the side store `with_wire_store` hands back, bounty and
    // Armsday counters, is not put back by this.)
    let before = Snapshot::of(st);
    let r = social_buy_apply(st, vendor, sale, stamp, opts);
    if r.is_err() {
        before.restore(st);
    }
    r
}

/// The client bucket of artifacts.
pub(crate) const ARTIFACT_BUCKET: u8 = 0x24;

/// Weapons, armour, Ghost shells and artifacts: their grid holds their stats and perks. A ship, Sparrow or emblem
/// is delivered without one, as before.
pub(crate) fn takes_perks(content: u16) -> bool {
    crate::content::bucket_of(content).is_some_and(|b| crate::content::STARTER_GEAR_BUCKETS.contains(&b))
}

/// A decoded, bought or given weapon or armour piece comes with its perks (the grid's auto-unlocked
/// nodes) under D1_ENGRAM_SOURCES.
fn with_perks(content: u16, (soid, wire): (u64, Vec<u8>)) -> (u64, Vec<u8>) {
    if crate::vendors::cryptarch::engram_sources_on() && takes_perks(content) {
        (soid, crate::rewards::item_instance::with_grid(wire))
    } else {
        (soid, wire)
    }
}

fn social_buy_apply(st: &mut State, vendor: u8, sale: u16, stamp: u64, opts: crate::vendors::purchase::BuyOptions) -> anyhow::Result<String> {
    let (p, order) = with_wire_store(st, |w, sales| {
        let m = crate::social_hooks::market(sales);
        let chr = w.character.id;
        let p = crate::vendors::purchase::buy(w, &m, chr, vendor, sale, crate::social_hooks::clock(stamp), opts).map_err(|e| e.to_string())?;
        let key = format!("{}{}", crate::vendors::armsday::ORDER_KEY, p.item.content);
        let placed = (m.t.category_title(vendor, sale) == crate::vendors::armsday::FOUNDRY_ORDERS).then(|| crate::store::PlayerStore::counter(w, chr, &key));
        Ok((p, placed.map(|week| (key, week))))
    })?;
    let sidecar = if p.item.instance != 0 {
        let drop_light = crate::content::drop_light_enabled();
        let light = if drop_light {
            let level = crate::player_store::level_now().unwrap_or(40);
            crate::content::band_drop_light(p.item.content, p.item.light, level, crate::player_store::gear_light_now)
        } else {
            p.item.light
        };
        // The level the vendor shows; an engram opened into another item keeps the Light rule above.
        let sold = st.sales.get(&(vendor, sale)).filter(|s| drop_light && s.item == p.item.content).map_or(0, |s| s.item_level);
        let enc = |item: &[u8]| Ok(encode(&st.oracle, "0x80801732", item, "item")?.0);
        Some(if sold > 0 {
            item_sidecar_sold(&st.template, p.item.instance, p.item.content, sold, enc)?
        } else {
            item_sidecar_lit(&st.template, p.item.instance, p.item.content, light, drop_light, enc)?
        })
    } else {
        None
    };
    publish(st, sidecar.map(|s| with_perks(p.item.content, s)), &format!("purchase: {}", p.what), None)?;
    if st.sales.get(&(vendor, sale)).is_some_and(crate::vendors::purchase::pays_out) {
        // Free and given once: on the character's record, so that it holds after a restart too.
        let noted = crate::player_store::with_store(|s| {
            s.set_character_attribute(&crate::vendors::purchase::free_key(vendor, sale), true.into());
            s.save_now("a free sale was given")
        });
        if let Some(Err(e)) = noted {
            tracing::warn!("      ⛔ vendor {vendor} sale {sale} was given for nothing and is NOT on the record: {e:#}");
        }
    }
    if let Some((key, week)) = order {
        let noted = crate::player_store::with_store(|s| {
            s.set_character_attribute(&key, week.into());
            s.save_now("a Gunsmith's order was placed")
        });
        if let Some(Err(e)) = noted {
            tracing::warn!("      ⛔ the Gunsmith's order {} is NOT on the record: {e:#}", p.item.content);
        }
    }
    crate::social_hooks::bridge_progressions();
    Ok(p.what)
}

/// `give HASH [QTY]` on the purchase state: the item is delivered by `vendors::purchase::give` (the
/// delivery a purchase makes, without the sale, price or receipt). Returns what happened and the new
/// instance's SOID and content, whose element [`give_item`] builds from the item template as a
/// purchase does. A refusal changes nothing.
fn apply_give(st: &mut State, hash: u32, quantity: u32) -> anyhow::Result<(String, Option<(u64, u16)>)> {
    let p = with_wire_store(st, |w, _| {
        let chr = w.character.id;
        crate::vendors::purchase::give(w, crate::tables::tables(), chr, hash, quantity).map_err(|e| e.to_string())
    })?;
    Ok((p.what, (p.item.instance != 0).then_some((p.item.instance, p.item.content))))
}

/// What an op changes in the purchase state before it is published, to put back when a later step
/// fails (an item element that does not encode, a push that cannot be written): no ghost item and
/// no spent SOID.
struct Snapshot {
    account: BTreeMap<u16, (u16, u32)>,
    account_instances: BTreeMap<u16, u64>,
    profile: Vec<u8>,
    next_soid: u64,
    refunds: Vec<RefundRecord>,
}

impl Snapshot {
    fn of(st: &State) -> Self {
        Snapshot { account: st.account.clone(), account_instances: st.account_instances.clone(), profile: st.profile.clone(),
                   next_soid: st.next_soid, refunds: st.refunds.clone() }
    }

    fn restore(self, st: &mut State) {
        st.account = self.account;
        st.account_instances = self.account_instances;
        st.profile = self.profile;
        st.next_soid = self.next_soid;
        st.refunds = self.refunds;
    }
}

/// The item element a new instance is pushed with: the item template with its SOID and content
/// index, through `enc` (the client's codec). `enc` is injected so a failure can be tested.
pub(crate) fn item_sidecar(template: &[u8], soid: u64, content: u16, enc: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> anyhow::Result<(u64, Vec<u8>)> {
    item_sidecar_lit(template, soid, content, 0, false, enc)
}

/// [`item_sidecar`] for an item created at `light` (`D1_DROP_LIGHT`, passed as `drop_light`): when
/// on and the Light is known (non-zero), the element's level (`+0x18`) is the smallest level whose
/// curve-0 value reaches it ([`crate::content::level_for_drop_light`]) and its curve offset (`+0x20`)
/// is 0. Off, or Light 0: byte-identical to [`item_sidecar`].
pub(crate) fn item_sidecar_lit(template: &[u8], soid: u64, content: u16, light: u32, drop_light: bool, enc: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> anyhow::Result<(u64, Vec<u8>)> {
    let mut item = template.to_vec();
    anyhow::ensure!(item.len() >= 0x26, "the item template is {} bytes", item.len());
    item[0..8].copy_from_slice(&soid.to_le_bytes());
    item[0x24..0x26].copy_from_slice(&content.to_le_bytes());
    crate::investment::trials::blank(content, &mut item);
    if drop_light {
        if let Some(level) = crate::content::level_for_drop_light(light) {
            item[0x18..0x1C].copy_from_slice(&level.to_le_bytes());
            item[0x20..0x22].copy_from_slice(&0i16.to_le_bytes());
        }
    }
    Ok((soid, enc(&item)?))
}

/// [`item_sidecar`] for an item sold at `level`: the element the vendor screen previews, the sale's level
/// (`+0x18`) with the item's own curve offset (`+0x20`).
fn item_sidecar_sold(template: &[u8], soid: u64, content: u16, level: i32, enc: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> anyhow::Result<(u64, Vec<u8>)> {
    item_sidecar(template, soid, content, |item| {
        let mut item = item.to_vec();
        item[0x18..0x1C].copy_from_slice(&level.to_le_bytes());
        item[0x20..0x22].copy_from_slice(&crate::content::curve_offset(content).to_le_bytes());
        enc(&item)
    })
}

/// [`apply_give`] and its element, all or nothing: on any error the state is as it was.
fn build_give(st: &mut State, hash: u32, quantity: u32, enc: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>) -> anyhow::Result<(String, Option<(u64, Vec<u8>)>)> {
    let before = Snapshot::of(st);
    let built = (|| {
        let (what, instance) = apply_give(st, hash, quantity)?;
        let sidecar = instance.map(|(soid, content)| item_sidecar(&st.template, soid, content, enc).map(|s| with_perks(content, s))).transpose()?;
        Ok((what, sidecar))
    })();
    if built.is_err() {
        before.restore(st);
    }
    built
}

/// The `give` control command (`player_store`, `D1_STORE=1`): [`build_give`], then the push a
/// purchase queues ([`publish`]: the profile and account push files, and the store's save, whose
/// history entry is `give HASH`). Needs the purchase state (`D1_VENDOR_SALES`). Nothing is kept in
/// the state unless the element encoded.
pub fn give_item(hash: u32, quantity: u32) -> anyhow::Result<String> {
    let _own = between_ops();
    let mut guard = state().lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let st = guard.as_mut().ok_or_else(|| anyhow::anyhow!("the purchase state is off (D1_VENDOR_SALES): give delivers the way a purchase does"))?;
    sync_from_store(st)?;
    let oracle = st.oracle.clone();
    let before = Snapshot::of(st);
    let (what, sidecar) = build_give(st, hash, quantity, |item| Ok(encode(&oracle, "0x80801732", item, "item")?.0))?;
    if let Err(e) = publish(st, sidecar, &format!("give {hash}"), None) {
        before.restore(st);
        return Err(e);
    }
    Ok(what)
}

/// The store's `transfer` command: what the game's own 405 does for one item, its direction named.
pub fn transfer_item(instance: u64, content: u16, dir: crate::inventory_ops::Direction, quantity: u32) -> anyhow::Result<String> {
    transfer_item_on(state(), instance, content, dir, quantity)
}

fn transfer_item_on(state: &Mutex<Option<State>>, instance: u64, content: u16, dir: crate::inventory_ops::Direction, quantity: u32) -> anyhow::Result<String> {
    let _own = between_ops();
    let mut guard = state.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let st = guard.as_mut().ok_or_else(|| anyhow::anyhow!("the purchase state is off (D1_VENDOR_SALES): transfer is delivered the way a purchase is"))?;
    sync_from_store(st)?;
    let before = Snapshot::of(st);
    let what = with_wire_store(st, |w, _| {
        let chr = w.character.id;
        crate::inventory_ops::transfer(w, crate::tables::tables(), chr, dir, instance, content, quantity).map_err(|e| e.to_string())
    })?;
    if let Err(e) = publish(st, None, &what, None) {
        before.restore(st);
        return Err(e);
    }
    Ok(what)
}

/// What TIM (`tim.rs`) may do with something a player already has. Nothing here makes or ends an item.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Move {
    /// `quantity` counts for a stack (`instance` 0): all of it moves, or nothing.
    Transfer { instance: u64, content: u16, dir: crate::inventory_ops::Direction, quantity: u32 },
    Equip(u64),
    Lock(u64, bool),
}

/// Do `what` for the Guardian `chr` of the current player, by the game's own rules (405, 403, 406).
pub fn tim_move(chr: u64, what: Move) -> anyhow::Result<String> {
    tim_move_on(state(), chr, what)
}

fn tim_move_on(state: &Mutex<Option<State>>, chr: u64, what: Move) -> anyhow::Result<String> {
    // A grant on its way to the game is in the store only once the game took it.
    anyhow::ensure!(crate::player_store::push_taken_within(std::time::Duration::from_secs(15)), "the last change is still waiting for the game. Try again in a moment");
    let _own = between_ops();
    let mut guard = state.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let st = guard.as_mut().ok_or_else(|| anyhow::anyhow!("this server keeps no items"))?;
    sync_from_store(st)?;
    let plays = st.guardian.ok_or_else(|| anyhow::anyhow!("this server keeps no Guardians"))?;
    let (object, level) = crate::player_store::guardian_profile(chr)?;
    // The work is done on a copy: what fails on the way changes nothing.
    let mut work = State { profile: object, ..st.clone() };
    let said = match what {
        Move::Lock(instance, on) => lock_item(&mut work.profile, instance, on)?,
        Move::Transfer { .. } | Move::Equip(_) => with_wire_store(&mut work, |w, _| {
            w.character.level = level.unwrap_or(w.character.level);
            move_items(w, what)
        })?,
    };
    if chr == plays {
        publish(&work, None, &said, None)?;
    } else {
        let moved = match what {
            Move::Transfer { instance, .. } if instance != 0 => Some(instance),
            _ => None,
        };
        let (payload, _) = encode(&work.oracle, "0x80801743", &work.profile, "profile")?;
        let to_vault = matches!(what, Move::Transfer { dir: crate::inventory_ops::Direction::ToVault, .. });
        // What comes into the vault is new to the game: it is sent with the vault's list.
        let element = match moved {
            Some(soid) => Some((soid, crate::player_store::element_of(if to_vault { chr } else { plays }, soid)?)),
            None => None,
        };
        let object = std::mem::replace(&mut work.profile, st.profile.clone());
        let other = crate::player_store::OtherGuardian { character: chr, payload, object, moved: moved.map(|soid| (soid, to_vault)) };
        publish_with(&work, element.filter(|_| to_vault), &said, None, Vec::new(), Some(other))?;
    }
    if let (Move::Equip(instance), true) = (what, chr == plays) {
        if let Some((content, index)) = equipped_entry(&work.profile, instance) {
            follow(vec![(instance, content, index)]);
        }
        *st = work;
        drop(guard);
        crate::investment::starter_quest::on_equipped(instance);
    } else {
        *st = work;
    }
    Ok(said)
}

fn move_items(w: &mut crate::store::WireStore, what: Move) -> Result<String, String> {
    let (t, chr) = (crate::tables::tables(), w.character.id);
    match what {
        Move::Equip(instance) => crate::inventory_ops::equip(w, t, chr, instance).map_err(|e| e.to_string()),
        Move::Transfer { instance, content, dir, quantity } => {
            let mut left = if instance != 0 { 1 } else { quantity };
            let mut said = String::new();
            while left > 0 {
                let (q, line) = crate::inventory_ops::transfer_counted(w, t, chr, dir, instance, content, left).map_err(|e| e.to_string())?;
                left = left.saturating_sub(q.max(1));
                said = line;
            }
            Ok(said)
        }
        Move::Lock(..) => Err("not a move".into()),
    }
}

/// 406 by instance: bit 0 of the profile slot's flags word. The vault keeps none (`investment::item_lock`).
fn lock_item(profile: &mut [u8], instance: u64, on: bool) -> anyhow::Result<String> {
    anyhow::ensure!(instance != 0, "a stack cannot be locked");
    let slot = (0..340usize).map(|s| PROFILE_SLOTS + 32 * s).find(|e| profile.get(e + 8..e + 16).is_some_and(|b| b == instance.to_le_bytes()))
        .ok_or_else(|| anyhow::anyhow!("that item is not on this Guardian (an item in the vault: take it out first)"))?;
    profile[slot + 0x18] = (profile[slot + 0x18] & !1) | u8::from(on);
    Ok(format!("{instance:#x} {}", if on { "locked" } else { "unlocked" }))
}

/// `D1_SIGNON_LOADOUT_REPAIR`: unset, empty or anything but "0" is on.
pub fn signon_loadout_repair_enabled() -> bool {
    std::env::var("D1_SIGNON_LOADOUT_REPAIR").map(|v| v.trim() != "0").unwrap_or(true)
}

/// The buckets the sign-on repair equips: the ship (0x0C, entry 9) and the primary weapon (0x02,
/// entry 6). Special, heavy and armour are never touched.
const REPAIR_BUCKETS: [u8; 2] = [0x0C, 0x02];

/// The buckets whose worn item the Guardian others see (and Inspect) must match at sign-on: every one with an
/// equipped entry but the emblem, which the cards follow on their own. A stored card holds a stand-in's gear
/// in any entry nothing has written since (#1391).
const FOLLOW_BUCKETS: [u8; 16] = [0x06, 0x0C, 0x02, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x03, 0x04, 0x0D, 0x0E, 0x1B, 0x1C, 0x1E, 0x24];

/// The first instance a character bucket holds (content set, instance non-zero), as `(instance, content)`.
fn first_held(profile: &[u8], ordinal: u8) -> Option<(u64, u16)> {
    let (first, count, _) = bucket(ordinal)?;
    (first..first + count).find_map(|s| {
        let e = PROFILE_SLOTS + 32 * s as usize;
        let entry = profile.get(e..e + 16)?;
        let content = u16::from_le_bytes([entry[0], entry[1]]);
        let instance = u64::from_le_bytes(entry[8..16].try_into().ok()?);
        (content != 0xFFFF && instance != 0 && !crate::content::is_engram(content)).then_some((instance, content))
    })
}

/// Whether the ship bucket holds an instance.
fn holds_ship(profile: &[u8]) -> bool {
    first_held(profile, 0x0C).is_some()
}

/// Sign-on repair: an engram equipped as a weapon (an earlier server did that when the slot was empty) comes off and
/// stays in its bucket. Returns `(engram, content, equipped index)`.
pub(crate) fn take_off_engrams(profile: &mut [u8]) -> Vec<(u64, u16, usize)> {
    let mut done = Vec::new();
    for ordinal in 0x02..=0x04 {
        let Some(at) = equipped_index(ordinal).map(|i| EQUIPPED + 8 * i) else { continue };
        let Some(worn) = profile.get(at..at + 8).map(|b| u64::from_le_bytes(b.try_into().unwrap())) else { continue };
        let Some((content, index)) = equipped_entry(profile, worn).filter(|(c, _)| crate::content::is_engram(*c)) else { continue };
        profile[at..at + 8].fill(0);
        done.push((worn, content, index));
    }
    done
}

/// Sign-on repair, step 2: for the ship and primary buckets whose equipped entry is empty (8 zero
/// bytes) while a slot holds an instance, equip the first one ([`apply_equip`]). A filled entry or an
/// empty bucket is left alone. Returns `(instance, content, equipped index)` for each one equipped.
pub(crate) fn equip_held_unequipped(profile: &mut [u8]) -> Vec<(u64, u16, usize)> {
    let mut done = Vec::new();
    for ordinal in REPAIR_BUCKETS {
        let Some(index) = equipped_index(ordinal) else { continue };
        let at = EQUIPPED + 8 * index;
        if profile.get(at..at + 8).is_none_or(|b| b.iter().any(|x| *x != 0)) {
            continue;
        }
        let Some((instance, content)) = first_held(profile, ordinal) else { continue };
        if apply_equip(profile, instance).is_ok() {
            done.push((instance, content, index));
        }
    }
    done
}

/// What [`repair_state`] changed, to publish: the summary and the new item's sidecar (the ship backfill).
#[derive(Debug)]
struct Repair {
    what: String,
    sidecar: Option<(u64, Vec<u8>)>,
    /// Instances the repair took out of the profile: their stored elements go too.
    dropped: Vec<u64>,
}

/// What the player store holds that the repair decides on, read under the state lock right before
/// [`repair_state`] (never before the wait for a pending push: a live award or a grant during that wait
/// must be seen, or the Arcadia could be given twice).
#[derive(Debug, Default, Clone)]
struct Record {
    /// The record shows A Guardian Rises (activity 164) completed.
    completed: bool,
    /// The stored items, `(instance, element)`.
    stored: Vec<(u64, Vec<u8>)>,
}

/// The sign-on repair on the purchase state, all or nothing: the Arcadia backfill (when `backfill`:
/// the knob is on and the record shows A Guardian Rises completed; only when the ship bucket is empty
/// and [`crate::rewards::arcadia_already_held`] says the store has none), then [`take_off_engrams`] and
/// [`equip_held_unequipped`]. None when nothing needed repair; on an error the state is as it was.
fn repair_state(
    st: &mut State,
    backfill: bool,
    record: &Record,
    enc: impl FnOnce(&[u8]) -> anyhow::Result<Vec<u8>>,
) -> anyhow::Result<Option<Repair>> {
    let before = Snapshot::of(st);
    let built = (|| -> anyhow::Result<Option<Repair>> {
        let mut parts: Vec<String> = Vec::new();
        let mut sidecar = None;
        if backfill && record.completed && !holds_ship(&st.profile) {
            let hash = crate::rewards::ARCADIA_CLASS_JUMPSHIP;
            let ci = crate::content::item_index(hash).ok_or_else(|| anyhow::anyhow!("Arcadia ({hash}) has no content index"))?;
            if !crate::rewards::arcadia_already_held(ci, [], record.stored.iter().map(|(soid, e)| (*soid, e.as_slice()))) {
                let (what, sc) = build_give(st, hash, 1, enc)?;
                parts.push(format!("Arcadia given ({what})"));
                sidecar = sc;
            }
        }
        // A subclass of another class (a Guardian re-created as another class kept the earlier one's
        // second subclass) is removed only when the class is corroborated by the equipped gear;
        // otherwise nothing changes. Nothing is equipped or given here.
        let mut dropped_instances = Vec::new();
        match crate::player_store::repair_foreign_subclasses(&mut st.profile) {
            crate::player_store::SubclassRepair::Clean => {}
            crate::player_store::SubclassRepair::Uncertain(line) => tracing::warn!("      {line}"),
            crate::player_store::SubclassRepair::Dropped(class, items) => {
                for d in &items {
                    tracing::warn!("      ⭐⭐ SIGN-ON REPAIR SUBCLASS: content {} is class {}'s, the Guardian is class {}: removed", d.content, d.item_class, class);
                    parts.push(format!("subclass {} (class {}) removed from a class {} Guardian", d.content, d.item_class, class));
                    if d.instance != 0 {
                        dropped_instances.push(d.instance);
                    }
                }
            }
        }
        for (instance, content, index) in take_off_engrams(&mut st.profile) {
            parts.push(format!("engram {instance:#x} (content {content}) taken off index {index}"));
        }
        for (instance, content, index) in equip_held_unequipped(&mut st.profile) {
            parts.push(format!("{instance:#x} (content {content}) equipped at index {index}"));
        }
        Ok((!parts.is_empty()).then(|| Repair { what: parts.join("; "), sidecar, dropped: dropped_instances }))
    })();
    if !matches!(built, Ok(Some(_))) {
        before.restore(st);
    }
    built
}

/// The entries the in-world loadout must follow: for [`FOLLOW_BUCKETS`], an equipped entry
/// that names an instance while the stored peer card's entry at that index is empty, unreadable or
/// names another instance or content (a class kit changes an instance's content). With `reclass` (the
/// card had another look) each of them follows, whatever the card names. `peer(index)` reads the peer card's `(instance, content)` at that equipped index. A
/// profile equip whose follow failed earlier (no peer card yet, a codec failure) is found again here,
/// so the repair is idempotent on the loadout too. Returns `(instance, content, index)`.
fn loadout_to_follow(profile: &[u8], reclass: bool, peer: impl Fn(usize) -> Option<(u64, u16)>) -> Vec<(u64, u16, usize)> {
    FOLLOW_BUCKETS
        .iter()
        .filter_map(|&ordinal| {
            let index = equipped_index(ordinal)?;
            let at = EQUIPPED + 8 * index;
            let instance = u64::from_le_bytes(profile.get(at..at + 8)?.try_into().ok()?);
            if instance == 0 {
                return None;
            }
            let (content, _) = equipped_entry(profile, instance)?;
            (reclass || peer(index) != Some((instance, content))).then_some((instance, content, index))
        })
        .collect()
}

/// The result of one attempt of the repair.
#[derive(Debug)]
enum Outcome {
    /// Nothing needed repair, or the store is off.
    Nothing,
    /// The store has no profile yet or the purchase state is not up: try again shortly.
    NotReady(String),
    /// What the in-world loadout must now follow, `(instance, content, index)`, and the look to give a
    /// peer card of another class.
    Done(Vec<(u64, u16, usize)>, Option<[u8; d1_bap::character_lifecycle::LOOK_BYTES]>),
}

/// How often and how many times the repair waits for the store's profile and the purchase state.
const REPAIR_RETRY: std::time::Duration = std::time::Duration::from_secs(5);
const REPAIR_ATTEMPTS: u32 = 24;

/// `D1_SIGNON_LOADOUT_REPAIR` (on unless "0"; on by design, it repairs saved records): a saved Guardian
/// that finished A Guardian Rises before the first-ship award existed has no ship, and one whose primary
/// was never equipped shows no ship in orbit and the Ghost in hand in the world. Called from the store's
/// initialisation, so it runs once per store open: on the hosted server every session starts a fresh
/// responder, so that is every sign-in there; elsewhere it is once per responder start, not per
/// sign-on. Returns at once; a background thread, as the store's own player (the knobs' one, not
/// whoever's connection opened the store), waits for the store (its first read waits for that
/// initialisation to return) and retries every 5 s up to 2 min until the store holds a profile and
/// the purchase state (`D1_VENDOR_SALES`) is up, then, under the locks and publish a `give` and a live
/// equip use: backfills the Arcadia once (`D1_MISSION1_SHIP_GRANT`, activity 164 completed, no ship
/// held), equips a held-but-unequipped ship and primary in the profile and publishes once. Whatever the
/// profile then equips for them is followed into the in-world loadout
/// ([`crate::player_store::follow_equips`]) when the stored peer card does not already name it, so a
/// follow that failed earlier is retried by the next run. A card of another class gets the Guardian's
/// look first ([`crate::player_store::peer_card_look_fix`]), in the same write.
///
/// Also run for `who` when the first ship is given, so it shows in orbit without a new sign-in.
pub fn repair_loadout_after_signon(who: Option<crate::player_store::Identity>) {
    if !signon_loadout_repair_enabled() {
        return;
    }
    std::thread::spawn(move || {
        crate::players::run_as(who, || {
            let mut why = String::new();
            for attempt in 0..REPAIR_ATTEMPTS {
                if attempt > 0 {
                    std::thread::sleep(REPAIR_RETRY);
                }
                match repair_loadout() {
                    Ok(Outcome::Nothing) => return,
                    Ok(Outcome::NotReady(w)) => why = w,
                    Ok(Outcome::Done(follow, look)) => {
                        match crate::player_store::follow_equips(&follow, look) {
                            Ok(w) => tracing::warn!("      ⭐⭐ SIGN-ON REPAIR LOADOUT: {w}"),
                            Err(e) => tracing::warn!("      ⛔ sign-on repair: the in-world loadout did not follow ({e:#}); the next store open tries again"),
                        }
                        return;
                    }
                    Err(e) => {
                        tracing::warn!("      ⛔ sign-on loadout repair failed: {e:#}");
                        return;
                    }
                }
            }
            tracing::warn!("      sign-on loadout repair not run: {why}");
        })
    });
}

/// One attempt of [`repair_loadout_after_signon`], under the state lock.
fn repair_loadout() -> anyhow::Result<Outcome> {
    // The first store read waits for the store's initialisation and is None when the store is off.
    let Some(has_profile) = crate::player_store::view(|s| s.chr().profile_object.is_some() || s.chr().profile.is_some()) else {
        tracing::warn!("      sign-on loadout repair not run: the player store is off (D1_STORE)");
        return Ok(Outcome::Nothing);
    };
    if !has_profile {
        return Ok(Outcome::NotReady("the store holds no profile yet".into()));
    }
    // A profile push already waiting for the client goes first, as for an equip.
    crate::player_store::wait_for_push_taken();
    let _own = between_ops();
    let mut guard = state().lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let Some(st) = guard.as_mut() else {
        return Ok(Outcome::NotReady("the purchase state is off (D1_VENDOR_SALES)".into()));
    };
    sync_from_store(st)?;
    // Read the record only now, with the state lock held and the push taken: a live award or a grant
    // that landed during the wait is seen, so the Arcadia is never given twice.
    let record = crate::player_store::view(|s| Record {
        completed: s.chr().completions.contains_key(&SIGNON_BACKFILL_ACTIVITY),
        stored: s.chr().items.iter().map(|i| (i.soid, i.element.clone())).collect(),
    })
    .ok_or_else(|| anyhow::anyhow!("the player store went away"))?;
    let backfill = crate::rewards::mission1_ship_grant_enabled();
    let oracle = st.oracle.clone();
    let before = Snapshot::of(st);
    if let Some(r) = repair_state(st, backfill, &record, |item| Ok(encode(&oracle, "0x80801732", item, "item")?.0))? {
        let what = format!("sign-on repair: {}", r.what);
        if let Err(e) = publish(st, r.sidecar, &what, None) {
            before.restore(st);
            return Err(e);
        }
        if !r.dropped.is_empty() {
            crate::player_store::remove_stored_items(&r.dropped);
        }
        tracing::warn!("      ⭐⭐ {what}; profile push written");
    }
    // Opened engrams handed out until December 2026 become the sealed ones, which a Cryptarch takes.
    for (at, soid, sealed) in opened_engrams(&st.profile) {
        // A publish gave the save turn back: start from the store again, and only if the engram is still there.
        sync_from_store(st)?;
        if !opened_engrams(&st.profile).contains(&(at, soid, sealed)) {
            continue;
        }
        let before = Snapshot::of(st);
        st.profile[at..at + 2].copy_from_slice(&sealed.to_le_bytes());
        let done = item_sidecar(&st.template, soid, sealed, |item| Ok(encode(&oracle, "0x80801732", item, "item")?.0))
            .and_then(|sc| publish(st, Some(sc), &format!("sign-on repair: engram {soid:#x} sealed again ({sealed})"), None));
        if let Err(e) = done {
            before.restore(st);
            return Err(e);
        }
        tracing::warn!("      ⭐⭐ SIGN-ON REPAIR ENGRAM: {soid:#x} is content {sealed} now, which a Cryptarch takes");
    }
    // Until December 2026 the vault kept weapons under Armor and armour under Weapons, where the client cannot take them out.
    sync_from_store(st)?;
    let before = Snapshot::of(st);
    let moved = sort_vault(&mut st.account, &mut st.account_instances);
    if moved > 0 {
        let what = format!("sign-on repair: {moved} vault item(s) moved to their own tab");
        if let Err(e) = publish(st, None, &what, None) {
            before.restore(st);
            return Err(e);
        }
        tracing::warn!("      ⭐⭐ {what}");
    }
    let profile = st.profile.clone();
    drop(guard);
    // Outside the locks: which entries the stored peer card does not name yet.
    let look = crate::player_store::peer_card_look_fix(&profile);
    let follow = loadout_to_follow(&profile, look.is_some(), crate::player_store::peer_equipped_entry);
    Ok(if follow.is_empty() && look.is_none() { Outcome::Nothing } else { Outcome::Done(follow, look) })
}


/// Move every weapon or piece of armour kept in the other one's vault bucket to a free slot of its own; how many moved.
fn sort_vault(slots: &mut BTreeMap<u16, (u16, u32)>, instances: &mut BTreeMap<u16, u64>) -> usize {
    use crate::store::{VAULT_ARMOR, VAULT_WEAPONS};
    let range = |b| bucket(b).map_or(0..0, |(first, n, _)| first..first + n);
    let wrong: Vec<(u16, u8)> = [(VAULT_ARMOR, VAULT_WEAPONS), (VAULT_WEAPONS, VAULT_ARMOR)].into_iter()
        .flat_map(|(from, to)| range(from).map(move |s| (s, to)))
        .filter(|(s, to)| {
            let kept = slots.get(s).and_then(|e| crate::content::bucket_of(e.0));
            kept.and_then(crate::vendors::sell::vault_bucket) == Some(*to)
        })
        .collect();
    // All leave first, so two full tabs can change places.
    let taken: Vec<_> = wrong.into_iter().filter_map(|(s, to)| Some((slots.remove(&s)?, instances.remove(&s), s, to))).collect();
    for (entry, instance, from, to) in &taken {
        // No slot free in its own tab: it stays where it was.
        let at = range(*to).find(|s| !slots.contains_key(s)).unwrap_or(*from);
        slots.insert(at, *entry);
        if let Some(i) = instance {
            instances.insert(at, *i);
        }
    }
    taken.len()
}

/// The held opened engrams ([`crate::tables::Tables::sealed_engrams`]): `(offset of the slot, instance, the sealed engram)`.
fn opened_engrams(profile: &[u8]) -> Vec<(usize, u64, u16)> {
    (0..340usize)
        .filter_map(|s| {
            let at = crate::store::PROFILE_SLOTS + 32 * s;
            let x = profile.get(at..at + 16)?;
            let soid = u64::from_le_bytes(x[8..16].try_into().ok()?);
            let sealed = *crate::tables::tables().sealed_engrams.get(&u16::from_le_bytes([x[0], x[1]]))?;
            (soid != 0).then_some((at, soid, sealed))
        })
        .collect()
}

/// The story mission items and the third subclass ([`crate::rewards::mission_items`]) `who`'s completed missions owe and this character was
/// never given, delivered as `give` does. Run at sign-on (missions finished earlier), after a completion, and after a
/// sale (a full bucket has room again). Nothing with `D1_REWARDS` off.
pub fn hand_out_mission_items(who: Option<crate::player_store::Identity>) {
    #[cfg(test)]
    if crate::player_store::TEST_STORE.with(|t| t.get()).is_some() {
        HAND_OUTS.with(|h| h.borrow_mut().push(mission_items_due()));
    }
    if !crate::rewards::enabled() {
        return;
    }
    std::thread::spawn(move || {
        crate::players::run_as(who, || {
            for attempt in 0..REPAIR_ATTEMPTS {
                if attempt > 0 {
                    std::thread::sleep(REPAIR_RETRY);
                }
                match mission_items_step() {
                    Ok(true) => return,
                    Ok(false) => {}
                    Err(e) => {
                        tracing::warn!("      ⛔ mission items not given: {e:#}");
                        return;
                    }
                }
            }
            tracing::warn!("      mission items not given: no profile or purchase state yet (D1_VENDOR_SALES)");
        })
    });
}

// Tests: what was due at each `hand_out_mission_items` on this thread's test store.
#[cfg(test)]
thread_local! {
    pub(crate) static HAND_OUTS: std::cell::RefCell<Vec<Vec<u32>>> = Default::default();
}

/// The mission items the current player's record still owes.
fn mission_items_due() -> Vec<u32> {
    use crate::rewards::mission_items::{due, given, midway_due, secret_due, ATTR_EARNED, ATTR_GIVEN};
    crate::player_store::view(|s| {
        let (completed, given) = (|a| s.chr().completions.contains_key(&a), given(s.chr().attributes.get(ATTR_GIVEN)));
        let mut all = due(completed, &given);
        let earned = crate::rewards::mission_items::given(s.chr().attributes.get(ATTR_EARNED));
        all.extend(midway_due(|a| completed(a) || earned.contains(&a.into()), &given));
        all.extend(secret_due(&earned, &given));
        all
    })
    .unwrap_or_default()
}

/// Put subclass `content` into the profile, not equipped, with the element `build(held element, instance)` makes from
/// the first held one's: its new instance and element, or None when it is held already. An error changes nothing.
fn add_subclass(
    st: &mut State, content: u16, stored: impl Fn(u64) -> Option<Vec<u8>>, build: impl Fn(&[u8], u64) -> anyhow::Result<Vec<u8>>,
) -> anyhow::Result<Option<(u64, Vec<u8>)>> {
    let (first, count, _) = bucket(0x06).ok_or_else(|| anyhow::anyhow!("no subclass bucket"))?;
    if (first..first + count).any(|s| profile_entry(&st.profile, s).0 == content) {
        return Ok(None);
    }
    let (instance, mut profile) = (st.next_soid, st.profile.clone());
    let from = crate::player_store::add_second_subclass(&mut profile, content, instance)
        .ok_or_else(|| anyhow::anyhow!("no subclass is held, or their bucket has no free slot"))?;
    let held = stored(from).ok_or_else(|| anyhow::anyhow!("subclass {from:#x} has no stored element"))?;
    let element = build(&held, instance)?;
    st.profile = profile;
    st.next_soid += 1;
    Ok(Some((instance, element)))
}

/// One attempt of [`hand_out_mission_items`]; `false` when it is too early.
fn mission_items_step() -> anyhow::Result<bool> {
    if mission_items_due().is_empty() {
        return Ok(true);
    }
    if !crate::player_store::view(|s| s.chr().profile_object.is_some() || s.chr().profile.is_some()).unwrap_or(false) {
        return Ok(false);
    }
    crate::player_store::wait_for_push_taken();
    let _own = between_ops();
    let mut guard = state().lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
    let Some(st) = guard.as_mut() else { return Ok(false) };
    Ok(!give_mission_items(st)?)
}

#[cfg(test)]
pub(crate) fn give_mission_items_now() -> anyhow::Result<bool> {
    give_mission_items(&mut State {
        sales: Default::default(), account: Default::default(), profile: vec![0; crate::progression::layout::OBJECT_BYTES], template: include_bytes!("../../../../fixtures/56578/vendor/vendor-item-template.obj").to_vec(),
        next_soid: FIRST_PURCHASE_SOID, oracle: oracle_path(), refunds: Vec::new(), account_instances: Default::default(), guardian: None,
    })
}

/// Whether the current player's record has `activity` completed.
fn completed(activity: u16) -> bool {
    crate::player_store::view(|s| s.chr().completions.contains_key(&activity)).unwrap_or(false)
}

/// Give what is due from `st`, and publish it with its marks. A push carries one item element: whether another item with one
/// waits for the next.
fn give_mission_items(st: &mut State) -> anyhow::Result<bool> {
    use crate::rewards::mission_items::hand_out;
    sync_from_store(st)?;
    // Read again under the lock: another run may have given them meanwhile.
    let due = mission_items_due();
    let before = Snapshot::of(st);
    let (mut marked, mut new, mut element, mut waits, mut worn) = (Vec::new(), 0, None, false, None);
    for token in due {
        if let Some((content, class)) = crate::content::item_index(token).and_then(|c| Some((c, crate::player_store::subclass_class(c)?))) {
            if crate::player_store::guardian_class(Some(&st.profile)) != Some(class) {
                continue;
            }
            let oracle = st.oracle.clone();
            let stored = |i| crate::player_store::view(|s| s.chr().items.iter().find(|x| x.soid == i).map(|x| x.element.clone())).flatten();
            let build = |held: &[u8], i| crate::player_store::given_subclass_element(&oracle, held, content, i, crate::player_store::subclass_levels());
            match add_subclass(st, content, stored, build) {
                Ok(added) => {
                    marked.push(token);
                    new += usize::from(added.is_some());
                    // Its mission is still on: the last fight is played with it. One owed from before stays in the bag.
                    if let Some(i) = added.as_ref().map(|a| a.0).filter(|_| !crate::rewards::mission_items::midway_due(completed, &[]).contains(&token)) {
                        apply_equip(&mut st.profile, i)?;
                        worn = Some(i);
                    }
                    element = added.or(element);
                }
                Err(e) => tracing::warn!("      subclass {token} waits: {e:#}"),
            }
            continue;
        }
        let instanced = crate::content::item_index(token).and_then(|c| crate::tables::tables().items.get(&c)).is_some_and(|r| r.instanced());
        if instanced && element.is_some() {
            waits = true;
            continue;
        }
        let done = with_wire_store(st, |w, _| {
            let chr = w.character.id;
            hand_out(w, crate::tables::tables(), chr, token).map_err(|e| e.to_string())
        });
        match done {
            Ok(gave) => {
                marked.push(token);
                new += usize::from(gave.is_some());
                // Without its element the client waits for the item forever: the Director stays empty.
                if let Some(item) = gave.map(|p| p.item).filter(|i| i.instance != 0) {
                    let light = crate::rewards::mission_items::given_light(item.content);
                    match item_sidecar_lit(&st.template, item.instance, item.content, light, crate::content::drop_light_enabled(), |e| Ok(encode(&st.oracle, "0x80801732", e, "item")?.0)) {
                        Ok(built) => element = Some(with_perks(item.content, built)),
                        Err(e) => {
                            before.restore(st);
                            return Err(e);
                        }
                    }
                }
            }
            Err(e) => tracing::warn!("      mission item {token} waits: {e:#}"),
        }
    }
    if marked.is_empty() {
        return Ok(waits);
    }
    if new > 0 {
        // The mark goes inside the commit: the item and the mark reach the disk together, or neither does.
        if let Err(e) = publish_marking(st, element, &format!("mission items {marked:?}"), None, marked.clone()) {
            before.restore(st);
            return Err(e);
        }
        tracing::warn!("      ⭐⭐ mission items given: {new} ({marked:?})");
        if let Some(item) = worn.and_then(|i| worn_entry(&st.profile, i)) {
            follow(vec![item]);
        }
    } else {
        let store = crate::player_store::current_store().ok_or_else(|| anyhow::anyhow!("the player store went away"))?;
        let mut s = store.lock().map_err(|_| anyhow::anyhow!("poisoned"))?;
        s.mark_mission_items(&marked);
        s.save("mission items already held")?;
    }
    Ok(waits)
}

/// The activity index of A Guardian Rises (hash 0x6e0dae89) in the record's completions.
const SIGNON_BACKFILL_ACTIVITY: u16 = 164;

/// The 404/405/902/903/905 services: decode, apply, publish.
pub(crate) fn on_social(id: u16, req: Vec<u8>) {
    if off() {
        return;
    }
    spawn_as_player(move || {
        let _own = between_ops();
        let Ok(mut guard) = state().lock() else { return };
        let Some(st) = guard.as_mut() else { return };
        if let Err(e) = sync_from_store(st) {
            tracing::warn!("      ⛔ vendor op NOT applied: {e:#}");
            return;
        }
        let oracle = st.oracle.clone();
        let result = (|| -> anyhow::Result<String> {
            let op = crate::social_hooks::decode(id, &oracle, &req)?;
            let what = with_wire_store(st, |w, sales| crate::social_hooks::apply(w, sales, op))?;
            publish(st, None, &what, None)?;
            crate::social_hooks::bridge_progressions();
            Ok(what)
        })();
        match result {
            Ok(what) => tracing::warn!("      ⭐⭐ SOCIAL ({id}) APPLIED: {what}; pushes written"),
            Err(e) => tracing::warn!("      ⛔ social ({id}) NOT applied: {e}"),
        }
    });
}

#[cfg(test)]
mod tests {
    #[test]
    fn only_an_equipped_item_counts_as_worn() {
        let mut profile = vec![0u8; crate::progression::layout::OBJECT_BYTES];
        // The first slot of a bucket with an equipped entry.
        let (slot, index) = (0..340usize)
            .find_map(|s| {
                let mut p = profile.clone();
                p[super::PROFILE_SLOTS + 32 * s + 8] = 0xAA;
                super::equipped_entry(&p, 0xAA).map(|(_, i)| (s, i))
            })
            .expect("a slot with an equipped entry");
        profile[super::PROFILE_SLOTS + 32 * slot + 8] = 0xAA;
        assert_eq!(super::worn_entry(&profile, 0xAA), None, "carried only");
        profile[crate::progression::layout::EQUIPPED + 8 * index] = 0xAA;
        assert_eq!(super::worn_entry(&profile, 0xAA), Some((0xAA, 0, index)));
        assert_eq!(super::worn_entry(&profile, 0), None, "no item");
    }

    #[test]
    fn an_account_push_is_skipped_only_for_the_same_account() {
        let dir = std::env::temp_dir().join(format!("d1-account-dedup-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let (a, b) = (dir.join("a.bin"), dir.join("b.bin"));
        let mut last = Default::default();
        let mut push = |account, path: &std::path::Path| {
            super::write_account_if_changed(&mut last, account, path, b"same").unwrap();
            std::fs::remove_file(path).is_ok()
        };
        assert!(push(1, &a));
        assert!(push(2, &b), "another player's equal payload is still pushed");
        assert!(!push(1, &a), "the same account twice: once");
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn a_402_decodes_with_and_without_an_instance() {
        let hex = |h: &str| (0..h.len()).step_by(2).map(|i| u8::from_str_radix(&h[i..i + 2], 16).unwrap()).collect::<Vec<u8>>();
        // Native: a Khvostov's dismantle, then two ammo synthesis uses (no instance, one held).
        assert_eq!(decode_item_action(&hex("e880000000000185c7074000000000")).unwrap(), (true, 0xd100_0000_0000_030b, 3598, 0));
        assert_eq!(decode_item_action(&hex("e880000000000185c7074000000080")).unwrap(), (true, 0xd100_0000_0000_030b, 3598, 1));
        assert_eq!(decode_item_action(&hex("000000000000000041674000000080")).unwrap(), (false, 0, 718, 1));
        assert_eq!(decode_item_action(&hex("000000000000000041654000000080")).unwrap(), (false, 0, 714, 1));
    }

    #[test]
    fn a_guardians_gear_takes_perks_and_a_ship_does_not() {
        assert!(takes_perks(2034), "a primary weapon a vendor sells");
        assert!(takes_perks(5902), "a helmet");
        assert!(takes_perks(4543), "a Ghost shell");
        // Every Ghost and artifact with rolled stats comes with its grid, its stat node lit.
        use crate::rewards::item_instance::{fill_absent_grid, ExportedIndex};
        let mut seen = [0, 0];
        for d in crate::rewards::tables::tables().items.values().filter(|d| !d.rolled_stats.is_empty()) {
            let Some(content) = crate::content::item_index(d.hash) else { continue };
            let Some(kind) = [0x0E, 0x24].iter().position(|b| crate::content::bucket_of(content) == Some(*b)) else { continue };
            assert!(takes_perks(content));
            let mut e = vec![0u8; crate::rewards::item_instance::ELEMENT_BYTES];
            e[0x24..0x26].copy_from_slice(&content.to_le_bytes());
            e[0x58..0x5A].fill(0xFF);
            assert!(fill_absent_grid(&mut e, &ExportedIndex).unwrap().is_some(), "{content}: no grid");
            assert_ne!(e[0x5A..0x7E], [0; 36], "{content}: no node is lit");
            seen[kind] += 1;
        }
        assert!(seen[0] > 30 && seen[1] > 100, "{seen:?}");
        assert!(!takes_perks(3518), "a ship");
    }

    #[test]
    fn one_players_equip_does_not_overtake_anothers() {
        let (a, b) = (0xD101_0000_0EE0_1001, 0xD101_0000_0EE0_2001);
        let first = take_equip(a);
        let other = take_equip(b);
        drop(DoneOnDrop(b, other));
        assert_eq!(equips(a, |e| (e.latest, e.done)), (first, 0), "b's equip leaves a's the newest, and not done");
        let second = take_equip(a);
        assert_ne!(equips(a, |e| e.latest), first, "a's own newer equip overtakes");
        drop(DoneOnDrop(a, second));
        drop(DoneOnDrop(a, first));
        assert_eq!(equips(a, |e| e.done), second, "a late older one does not move it back");
    }

    /// The inventory screen sorts a bucket by the slots' serials (56578 `0x9EE510`): what came last is first, wherever it lies.
    #[test]
    fn what_came_last_has_the_highest_serial() {
        let mut p = vec![0u8; crate::progression::layout::OBJECT_BYTES];
        let at = |s: u16| PROFILE_SLOTS + 32 * s as usize;
        let serial = |p: &[u8], s: u16| u32::from_le_bytes(p[at(s) + 0x14..at(s) + 0x18].try_into().unwrap());
        (0..340).for_each(|s| p[at(s)..at(s) + 2].fill(0xFF));
        // A record from before: no serials, the newer instance in the earlier slot.
        for (s, instance) in [(93u16, 0x30Du64), (94, 0x30B), (95, 0x30C)] {
            p[at(s)..at(s) + 2].copy_from_slice(&3598u16.to_le_bytes());
            p[at(s) + 8..at(s) + 16].copy_from_slice(&instance.to_le_bytes());
        }
        p[at(94) + 0x18] = 1;
        write_slot(&mut p, 94, 0xFFFF, 0, 0);
        write_slot(&mut p, 94, 3598, 0x400, 1);
        assert_eq!([93, 94, 95].map(|s| serial(&p, s)), [2, 3, 1]);
        assert_eq!(p[at(94) + 0x18], 0, "the lock went with the item that had it");
        write_slot(&mut p, 0, 869, 0, 5);
        write_slot(&mut p, 1, 870, 0, 5);
        write_slot(&mut p, 0, 869, 0, 6);
        assert!(serial(&p, 0) > serial(&p, 1), "a stack that changes is the newest");
        if std::env::var_os("D1_EBOOT").is_none() {
            return; // the codec is the game's own
        }
        // The client's codec carries both numbers.
        let sent = encode("", "0x80801743", &p, "serials").unwrap().0;
        let back = decode_object("", "0x80801743", &sent, "serials").unwrap();
        assert_eq!(back[PROFILE_SERIAL..at(95) + 32], p[PROFILE_SERIAL..at(95) + 32]);
    }

    #[test]
    fn two_players_with_the_same_wallet_do_not_share_an_account_payload() {
        let who = |n: u64| crate::player_store::Identity { account: 0xD101_0000_0000_0001 + n, character: 0xD101_0000_0000_0101 + n, profile: 0xD101_0000_0000_0201 + n };
        let slots = BTreeMap::from([(308, (869, 25_000))]);
        let key = |n| crate::players::run_as(Some(who(n)), || account_key(&slots, &BTreeMap::new(), &[]));
        assert_eq!(key(0x4000), key(0x4000));
        assert_ne!(key(0x4000), key(0x6000));
    }

    #[test]
    fn a_created_item_carries_its_light_only_with_the_knob() {
        let mut tpl = vec![0u8; 0xB8];
        tpl[0x18..0x1C].copy_from_slice(&40i32.to_le_bytes());
        tpl[0x20..0x22].copy_from_slice(&7i16.to_le_bytes());
        let id = |i: &[u8]| Ok(i.to_vec());
        let level = |v: &[u8]| i32::from_le_bytes(v[0x18..0x1C].try_into().unwrap());
        let (_, off) = item_sidecar_lit(&tpl, 9, 5, 330, false, id).unwrap();
        assert_eq!(off, item_sidecar(&tpl, 9, 5, id).unwrap().1, "knob off: as today");
        assert_eq!(level(&off), 40);
        let (_, zero) = item_sidecar_lit(&tpl, 9, 5, 0, true, id).unwrap();
        assert_eq!(zero, off, "Light unknown: as today");
        let (_, on) = item_sidecar_lit(&tpl, 9, 5, 330, true, id).unwrap();
        assert_eq!(level(&on), crate::content::level_for_drop_light(330).unwrap());
        assert!(level(&on) > 40);
        assert_eq!(&on[0x20..0x22], &[0, 0]);
        assert_eq!(&on[0x24..0x26], &5u16.to_le_bytes());
    }

    /// Vanguard armour as reported in game: sale 18 shows 23 defence and sale 24 shows 33. The base is 22 and 32;
    /// the client adds the last point itself.
    #[test]
    fn a_sold_item_has_the_level_its_vendor_shows() {
        let defense = crate::content::stat_curves().iter().find(|c| c.hash == 3_897_883_278).unwrap();
        for (sale, content, level, base) in [(18, 233, 4, 22), (19, 224, 4, 22), (24, 228, 6, 32), (25, 237, 6, 32)] {
            let s = &crate::tables::fixture_sales()[&(9, sale)];
            assert_eq!((s.item, s.item_level), (content, level));
            let (_, e) = item_sidecar_sold(&[0u8; 0xB8], 9, content, s.item_level, |i| Ok(i.to_vec())).unwrap();
            let offset = i16::from_le_bytes([e[0x20], e[0x21]]);
            assert_eq!(offset, 5);
            assert_eq!(defense.primary(i32::from_le_bytes(e[0x18..0x1C].try_into().unwrap()), offset), Some(base));
        }
    }

    use super::*;

    /// A publish holds the state while it waits for the connection to deliver: the connection's calls
    /// must come back meanwhile.
    #[test]
    fn the_connection_never_waits_for_a_publish() {
        let held = state().lock().unwrap_or_else(|e| e.into_inner());
        let (done, back) = std::sync::mpsc::channel();
        std::thread::spawn(move || {
            note_profile_pushed(Vec::new());
            done.send(()).unwrap();
        });
        let came_back = back.recv_timeout(std::time::Duration::from_secs(5));
        drop(held);
        came_back.expect("note_profile_pushed waited for the state");
    }

    #[test]
    fn one_players_op_does_not_hold_up_anothers() {
        let _held = state().lock().unwrap_or_else(|e| e.into_inner());
        let other = Some(crate::player_store::Identity { account: 0xD101_0000_0BBB_D001, character: 0xD101_0000_0BBB_D101, profile: 0xD101_0000_0BBB_D201 });
        crate::players::run_as(other, || assert!(state().try_lock().is_ok()));
    }

    #[test]
    fn an_equip_request_is_read_without_the_codec_only_when_it_names_a_carried_item() {
        // The 403 of the Khvostov swap (the responder log of 12 November): `d10000000001000a00`.
        let req = [0xD1, 0, 0, 0, 0, 0x01, 0, 0x0A, 0];
        let mut profile = vec![0u8; PROFILE_SLOTS + 32 * 340];
        let e = PROFILE_SLOTS + 32 * 94;
        profile[e + 8..e + 16].copy_from_slice(&0xD100_0000_0001_000Au64.to_le_bytes());
        assert_eq!(quick_instance(&req, &profile), Some(0xD100_0000_0001_000A));
        assert_eq!(quick_instance(&req, &vec![0u8; PROFILE_SLOTS + 32 * 340]), None, "not carried: the codec decides");
        assert_eq!(quick_instance(&req[..8], &profile), None, "another shape: the codec decides");
        let mut odd = req;
        odd[8] = 1;
        assert_eq!(quick_instance(&odd, &profile), None);
    }

    const TSV: &str = "# x\n# y\n# z\nvendor\tsale\tvendor_hash\tcontent_index\tbucket\tinstanced\tcosts\n\
                       6\t23\t0x080760b4\t840\t0x19\t1\t869:570:0x1f\n";

    fn st(glimmer: u32) -> State {
        let mut profile = vec![0u8; 29_560];
        for s in 0..340 {
            profile[PROFILE_SLOTS + 32 * s..PROFILE_SLOTS + 32 * s + 2].copy_from_slice(&[0xFF, 0xFF]);
        }
        let mut account = BTreeMap::new();
        account.insert(308, (869, glimmer));
        State { sales: parse_sales(TSV), account, profile, template: vec![0; 184], next_soid: 0x601, oracle: String::new(), refunds: Vec::new(), account_instances: BTreeMap::new(), guardian: None }
    }

    fn with_rifle(s: &mut State, slot: usize, instance: u64, equipped: bool) {
        let e = PROFILE_SLOTS + 32 * slot;
        s.profile[e..e + 2].copy_from_slice(&3598u16.to_le_bytes());
        s.profile[e + 8..e + 16].copy_from_slice(&instance.to_le_bytes());
        if equipped {
            s.profile[EQUIPPED + 8 * 6..EQUIPPED + 8 * 7].copy_from_slice(&instance.to_le_bytes());
        }
    }

    /// `give` on the purchase state: the instance lands in the primary-weapon bucket of the profile
    /// (slots 93-102), the next SOID moves on, and the sidecar names the instance to publish.
    /// An element that does not encode leaves the state exactly as it was: no ghost item, no spent SOID.
    #[test]
    fn a_give_whose_element_does_not_encode_changes_nothing() {
        let mut s = st(7);
        let hash = crate::content::item_hash(3598).unwrap();
        let (profile, soid, account, instances, refunds) = (s.profile.clone(), s.next_soid, s.account.clone(), s.account_instances.clone(), s.refunds.clone());
        let e = build_give(&mut s, hash, 1, |_| anyhow::bail!("codec refused")).unwrap_err();
        assert!(e.to_string().contains("codec refused"));
        assert_eq!((&s.profile, s.next_soid, &s.account, &s.account_instances, &s.refunds), (&profile, soid, &account, &instances, &refunds));
        // A later give still works, and gets the SOID the failed one did not spend.
        let (_, sidecar) = build_give(&mut s, hash, 1, |i| Ok(i.to_vec())).unwrap();
        assert_eq!(sidecar.unwrap().0, 0x601);
        // A refused give (overflow-sized, unknown hash) changes nothing either.
        let after = s.profile.clone();
        assert!(build_give(&mut s, 0xDEAD_BEEF, 1, |i| Ok(i.to_vec())).is_err());
        assert!(build_give(&mut s, hash, u32::MAX, |i| Ok(i.to_vec())).is_err());
        assert_eq!((s.profile, s.next_soid), (after, 0x602));
    }

    #[test]
    fn a_give_fills_the_profile_and_mints_an_instance() {
        let mut s = st(0);
        let hash = crate::content::item_hash(3598).unwrap();
        let (what, sidecar) = apply_give(&mut s, hash, 1).unwrap();
        assert_eq!(sidecar, Some((0x601, 3598)), "{what}");
        assert_eq!(s.next_soid, 0x602);
        let slot = (93..103).find(|x| profile_entry(&s.profile, *x).0 == 3598).expect("a primary-weapon slot");
        let e = PROFILE_SLOTS + 32 * slot as usize;
        assert_eq!(u64::from_le_bytes(s.profile[e + 8..e + 16].try_into().unwrap()), 0x601);
        assert!(apply_give(&mut s, 0xDEAD_BEEF, 1).is_err());
        assert_eq!(s.next_soid, 0x602, "a refused give mints nothing");
    }

    /// Every route that puts a new item on a character opens its padlocked slot (the reward drop's
    /// `deliver_instance` has its own test in `player_store`).
    #[test]
    fn every_route_to_the_inventory_opens_the_slot() {
        use crate::store::tests::CHR;
        use crate::store::{Item, MemoryStore, Owner, PlayerStore};
        use crate::vendors::testing::{market, rich, WEDNESDAY};
        let _knob = crate::vendors::purchase::KNOB_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let m = market();
        let opened = |route: &str, sub: u16, run: &dyn Fn(&mut MemoryStore)| {
            let mut s = rich();
            run(&mut s);
            assert_eq!(s.completion(CHR, sub), 2, "{route}");
        };
        let put = |s: &mut MemoryStore, owner, bucket, content| {
            crate::store::give(s, owner, bucket, Item::instanced(content, 0x777, 0), 1).unwrap();
        };
        for (bucket, sub) in [(0x02, 615), (0x03, 616), (0x04, 614), (0x24, 1182), (0x0C, 610), (0x0D, 613), (0x1B, 609)] {
            opened("store::give", sub, &|s| put(s, Owner::Character(CHR), bucket, 3598));
        }
        opened("give", 615, &|s| {
            let hash = crate::content::item_hash(3598).unwrap();
            crate::vendors::purchase::give(s, crate::tables::tables(), CHR, hash, 1).unwrap();
        });
        opened("an engram opened by the Cryptarch", 616, &|s| {
            let clock = crate::vendors::Clock { unix: WEDNESDAY, stamp: 1 };
            let opts = crate::vendors::purchase::BuyOptions { check_stock: false, ..Default::default() };
            crate::vendors::purchase::buy(s, &m, CHR, 17, 46, clock, opts).unwrap();
        });
        opened("from the vault", 615, &|s| {
            put(s, Owner::Account, crate::store::VAULT_WEAPONS, 3598);
            let dir = crate::inventory_ops::Direction::FromVault;
            crate::inventory_ops::transfer(s, crate::tables::tables(), CHR, dir, 0x777, 3598, 0).unwrap();
        });
        opened("from the Postmaster", 615, &|s| {
            put(s, Owner::Character(CHR), crate::store::LOST_ITEMS, 3598);
            crate::vendors::sell::sell(s, &m, CHR, 4, true, 0x777, -1, 0).unwrap();
        });
        // The vault itself opens nothing, and neither does an engram.
        let engram = crate::rewards::tables::tables().items.values().filter(|d| d.is_engram() && d.instanced)
            .filter_map(|d| crate::content::item_index(d.hash)).find(|c| crate::content::bucket_of(*c) == Some(0x04)).unwrap();
        let mut s = rich();
        put(&mut s, Owner::Account, crate::store::VAULT_WEAPONS, 3598);
        put(&mut s, Owner::Character(CHR), 0x04, engram);
        assert_eq!((s.completion(CHR, 615), s.completion(CHR, 614)), (0, 0));

        // The routes that write the profile bytes themselves: a package or turn-in reward, and the
        // vendor sale without `D1_SOCIAL`.
        let at = crate::store::PROFILE_COMPLETIONS;
        let mut snap = crate::investment::snapshot::tests::snapshot();
        snap.give_instance(3598, vec![0; crate::investment::snapshot::element::BYTES]).unwrap();
        assert_eq!(snap.profile[at + 615], 2, "a package or turn-in reward");
        // A sale that is not instanced needs no codec.
        let mut v = st(1000);
        v.sales = parse_sales("vendor\tsale\tvendor_hash\tcontent_index\tbucket\tinstanced\tcosts\n6\t23\t0x080760b4\t3598\t0x04\t0\t869:570:0x1f\n");
        apply(&mut v, 6, 23).unwrap();
        assert_eq!(v.profile[at + 614], 2, "a vendor sale");
    }

    #[test]
    fn weapons_kept_under_armor_go_to_the_weapons_tab() {
        let helmet = (0..20_000u16).find(|c| crate::content::bucket_of(*c) == Some(0x07)).unwrap();
        let mut slots = BTreeMap::from([(20, (3598, 0)), (21, (helmet, 0)), (128, (872, 5)), (200, (helmet, 0)), (308, (869, 7))]);
        let mut ids = BTreeMap::from([(20, 0x30b), (21, 0x401), (200, 0x402)]);
        assert_eq!(sort_vault(&mut slots, &mut ids), 2);
        assert_eq!(slots, BTreeMap::from([(200, (3598, 0)), (20, (helmet, 0)), (21, (helmet, 0)), (128, (872, 5)), (308, (869, 7))]));
        assert_eq!(ids, BTreeMap::from([(200, 0x30b), (20, 0x402), (21, 0x401)]));
        assert_eq!(sort_vault(&mut slots, &mut ids), 0, "nothing left to move");
    }

    #[test]
    fn a_dismantle_with_action_1_is_applied() {
        let mut s = st(100);
        with_rifle(&mut s, 94, 0xd100_0000_0000_030b, false);
        let req = [0xe8, 0x80, 0, 0, 0, 0, 0x01, 0x85, 0xc7, 0x07, 0x40, 0, 0, 0, 0x80];
        assert_eq!(dismantle_request(&mut s, &req).unwrap().1, 0xd100_0000_0000_030b);
        assert_eq!(profile_entry(&s.profile, 94).0, 0xFFFF);
    }

    #[test]
    fn a_locked_item_is_not_dismantled() {
        let mut s = st(100);
        with_rifle(&mut s, 94, 0x401, false);
        s.profile[PROFILE_SLOTS + 32 * 94 + 0x18] = 1;
        let before = s.profile.clone();
        assert!(apply_dismantle(&mut s, 0x401, 3598, &[]).unwrap_err().to_string().contains("locked"));
        assert_eq!(s.profile, before);
    }

    #[test]
    fn a_bounty_turn_in_and_an_unknown_action_are_not_dismantled() {
        let mut s = st(100);
        with_rifle(&mut s, 94, 0xd100_0000_0000_030b, false);
        let bounty = *crate::tables::tables().bounties.keys().next().unwrap();
        s.profile[PROFILE_SLOTS + 32 * 95..PROFILE_SLOTS + 32 * 95 + 2].copy_from_slice(&bounty.to_le_bytes());
        s.profile[PROFILE_SLOTS + 32 * 95 + 8..PROFILE_SLOTS + 32 * 95 + 16].copy_from_slice(&0x402u64.to_le_bytes());
        let before = s.profile.clone();
        // A 402 has 406's layout.
        let req = |instance, content: u16, action| {
            use d1_bap::investment_ops::{encode, ItemSelector, Request};
            encode(&Request::ItemFlags { item: ItemSelector { instanced: true, instance, index: content as i16 }, flags: action }).1
        };
        for r in [req(0x402, bounty, 1), req(0xd100_0000_0000_030b, 3598, 2)] {
            assert!(dismantle_request(&mut s, &r).is_err());
        }
        assert_eq!(s.profile, before);
        assert!(dismantle_request(&mut s, &req(0x402, bounty, 0)).is_ok(), "a bounty can be dropped");
    }

    #[test]
    fn a_dismantle_empties_the_slot_and_credits_its_yields() {
        let mut s = st(100);
        with_rifle(&mut s, 94, 0xd100_0000_0000_030b, false);
        apply_dismantle(&mut s, 0xd100_0000_0000_030b, 3598, &[(869, 5, 0x1f)]).unwrap();
        assert_eq!(profile_entry(&s.profile, 94).0, 0xFFFF);
        assert_eq!(s.account[&308], (869, 105));
    }

    /// The 25,000 Glimmer cap: a dismantle's Glimmer over it is lost.
    #[test]
    fn a_dismantle_stops_glimmer_at_the_cap() {
        let mut s = st(24_990);
        with_rifle(&mut s, 94, 0xd100_0000_0000_030b, false);
        apply_dismantle(&mut s, 0xd100_0000_0000_030b, 3598, &[(869, 31, 0x1f)]).unwrap();
        assert_eq!(s.account[&308], (869, 25_000));
        assert_eq!(crate::player_store::capped(869, 30_000, 30_031), 30_000, "an older wallet over the cap is not taken down");
        assert_eq!(crate::player_store::capped(869, 25_000, 24_000), 24_000, "a spend is a spend");
        assert_eq!(crate::player_store::capped(4548, 199, 230), 200, "Legendary Marks stop at 200");
        assert_eq!(crate::player_store::capped(6189, 250, 255), 250, "Silver Dust stops at 250");
    }

    #[test]
    fn an_equipped_item_is_not_dismantled() {
        let mut s = st(100);
        with_rifle(&mut s, 93, 0xd100_0000_0000_0401, true);
        assert!(apply_dismantle(&mut s, 0xd100_0000_0000_0401, 3598, &[]).is_err());
        assert_eq!(profile_entry(&s.profile, 93).0, 3598);
    }

    #[test]
    fn the_yields_table_parses() {
        let y = parse_yields("# source: ...
3598	869:5:0x1f, 1043:1:0x24
");
        assert_eq!(y[&3598], vec![(869, 5, 0x1f), (1043, 1, 0x24)]);
    }

    #[test]
    fn the_table_parses() {
        let s = parse_sales(TSV);
        assert_eq!(s[&(6, 23)], Sale { vendor_hash: 0x080760b4, item: 840, bucket: 0x19, instanced: true, costs: vec![(869, 570, 0x1F)], item_level: 0 });
    }

    /// With the store on, D1's rule: Tess's purchases are refundable for 15 minutes, Eva's are not.
    /// With it off, every purchase keeps the lab's 1,800.
    #[test]
    fn refund_records_follow_the_manifest_with_the_store() {
        let p = crate::progression::RefundPolicies::load();
        let (eververse, eva) = (0xe97a_aa75, 0x0807_60b4);
        assert_eq!(refund_window_with(eververse, None, Some(&p)), Some(900));
        assert_eq!(refund_window_with(eva, None, Some(&p)), None);
        assert_eq!(refund_window_with(eva, None, None), Some(1800), "store off: as before");
        // Finding 15: D1_REFUND_WINDOW sets the length; it does not make Eva's purchases refundable.
        assert_eq!(refund_window_with(eververse, Some(60), Some(&p)), Some(60), "D1_REFUND_WINDOW is the length");
        assert_eq!(refund_window_with(eva, Some(60), Some(&p)), None, "and the game's rule says which");
        assert_eq!(refund_window_with(eva, Some(60), None), Some(60), "store off: every purchase, as before");
        let real = parse_sales(&std::fs::read_to_string(concat!(env!("CARGO_MANIFEST_DIR"),
            "/../../../fixtures/56578/vendor/vendor-sales.tsv")).unwrap());
        assert_eq!(real[&(12, 0)].vendor_hash, eververse, "client vendor 12 is Eververse");
        assert_eq!(real[&(6, 23)].vendor_hash, eva);
    }

    /// Stream O2: a sale's refund window is its item's, not its vendor's. Eververse refunds 67 of
    /// its 123 manifest sales; the others get no refund record.
    #[test]
    fn refunds_are_per_sale_not_per_vendor() {
        let p = crate::progression::RefundPolicies::load();
        let real = parse_sales(&std::fs::read_to_string(concat!(env!("CARGO_MANIFEST_DIR"),
            "/../../../fixtures/56578/vendor/vendor-sales.tsv")).unwrap());
        let eververse: Vec<&Sale> = real.values().filter(|s| s.vendor_hash == 0xe97a_aa75).collect();
        let windows: Vec<Option<u64>> = eververse.iter().map(|s| refund_window_for_item_with(s.vendor_hash, Some(s.item), None, Some(&p))).collect();
        assert!(windows.iter().any(|w| *w == Some(900)), "some Eververse sales refund for 15 minutes");
        assert!(windows.iter().any(Option::is_none), "and some do not, though the vendor does");
        assert_eq!(refund_window_with(0xe97a_aa75, None, Some(&p)), Some(900), "the per-vendor answer");
        // Finding 15: the knob changes a refundable sale's length and leaves the others unrefundable,
        // as the social path does.
        let refundable = eververse.iter().find(|s| refund_window_for_item_with(s.vendor_hash, Some(s.item), None, Some(&p)).is_some()).unwrap();
        let not = eververse.iter().find(|s| refund_window_for_item_with(s.vendor_hash, Some(s.item), None, Some(&p)).is_none()).unwrap();
        assert_eq!(refund_window_for_item_with(refundable.vendor_hash, Some(refundable.item), Some(60), Some(&p)), Some(60));
        assert_eq!(refund_window_for_item_with(not.vendor_hash, Some(not.item), Some(60), Some(&p)), None);
    }

    /// The account inventory the store's own account push encodes (stream O2, vendor state off).
    #[test]
    fn the_account_inventory_holds_the_slots_and_their_instances() {
        let slots = BTreeMap::from([(308, (869, 25_000)), (310, (4548, 7)), (20, (1234, 1))]);
        let instances = BTreeMap::from([(20, 0xD100_0000_0000_7777u64)]);
        let inv = account_inventory(&slots, &instances);
        assert_eq!(inv.len(), 10_440);
        let at = |s: usize| 8 + 32 * s;
        assert_eq!(&inv[at(0)..at(0) + 2], &[0xFF, 0xFF], "an empty entry");
        assert_eq!(u16::from_le_bytes([inv[at(308)], inv[at(308) + 1]]), 869);
        assert_eq!(u32::from_le_bytes(inv[at(308) + 0x10..at(308) + 0x14].try_into().unwrap()), 25_000);
        assert_eq!(u32::from_le_bytes(inv[at(310) + 0x10..at(310) + 0x14].try_into().unwrap()), 7);
        assert_eq!(u64::from_le_bytes(inv[at(20) + 8..at(20) + 16].try_into().unwrap()), 0xD100_0000_0000_7777);
    }

    #[test]
    fn a_purchase_without_enough_glimmer_changes_nothing() {
        let mut s = st(500);
        assert!(apply(&mut s, 6, 23).is_err());
        assert_eq!(s.account[&308], (869, 500));
    }

    /// With the owned inputs: apply the Outfitter's sale 23 through the real codec and write the
    /// pushes. `D1_TEST_PROFILE_OBJ`, `D1_TEST_ITEM_TEMPLATE`, `D1_ORACLE` (+ `D1_BUILDS`/`D1_BUILD`),
    /// `D1_ACCOUNT_PUSH_FILE`, `D1_PROFILE_PUSH_FILE`. Run with `--ignored`.
    #[test]
    #[ignore]
    fn a_purchase_through_the_real_codec() {
        let mut s = st(25_000);
        s.profile = std::fs::read(std::env::var("D1_TEST_PROFILE_OBJ").unwrap()).unwrap();
        s.template = std::fs::read(std::env::var("D1_TEST_ITEM_TEMPLATE").unwrap()).unwrap();
        s.oracle = std::env::var("D1_ORACLE").unwrap();
        let (what, sidecar) = apply(&mut s, 6, 23).unwrap();
        assert_eq!(s.account[&308], (869, 24_430), "{what}");
        assert_eq!(&s.profile[PROFILE_SLOTS + 32 * 210..PROFILE_SLOTS + 32 * 210 + 2], &840u16.to_le_bytes());
        assert!(sidecar.is_some());
        publish(&s, sidecar, "test purchase", None).unwrap();
    }

    #[test]
    fn a_change_begun_for_one_guardian_is_not_published_for_another() {
        let mut s = st(0);
        assert!(still_plays(&s, "no store").is_ok());
        s.guardian = Some(0xD100_0000_0000_0111);
        assert!(still_plays(&s, "another plays").is_err());
    }

    /// A new item without its element is caught, in the inventory and in the vault; an older one is none of this push's business.
    #[test]
    fn a_new_item_is_not_listed_without_its_element() {
        let mut s = st(0);
        let at = PROFILE_SLOTS + 32 * 7;
        s.profile[at..at + 2].copy_from_slice(&3529u16.to_le_bytes());
        s.profile[at + 8..at + 16].copy_from_slice(&0x905u64.to_le_bytes());
        assert_eq!(without_element(&s, 0x905..0x906, |_| false), Some(0x905));
        assert_eq!(without_element(&s, 0x905..0x906, |soid| soid == 0x905), None);
        assert_eq!(without_element(&s, 0x906..0x907, |_| false), None);
        s.account_instances.insert(3, 0x906);
        assert_eq!(without_element(&s, 0x906..0x907, |_| false), Some(0x906));
    }

    /// A price paid in a character-held material comes out of the profile's slots of its bucket,
    /// across stacks, and an emptied stack is freed. (No instance, so no codec call.)
    #[test]
    fn a_profile_held_cost_is_taken_from_its_stacks() {
        let mut s = st(0);
        s.sales.insert((5, 0), Sale { vendor_hash: 0, item: 900, bucket: 0x05, instanced: false, costs: vec![(872, 30, 0x05)], item_level: 0 });
        let put = |p: &mut Vec<u8>, slot: usize, ci: u16, q: u32| {
            let e = PROFILE_SLOTS + 32 * slot;
            p[e..e + 2].copy_from_slice(&ci.to_le_bytes());
            p[e + 0x10..e + 0x14].copy_from_slice(&q.to_le_bytes());
        };
        put(&mut s.profile, 0, 872, 20);
        put(&mut s.profile, 1, 872, 15);
        apply(&mut s, 5, 0).unwrap();
        // The first stack is used up and freed, so the item takes that first free Materials slot.
        assert_eq!(profile_entry(&s.profile, 0), (900, 1));
        assert_eq!(profile_entry(&s.profile, 1), (872, 5));
        let mut poor = st(0);
        poor.sales = s.sales.clone();
        put(&mut poor.profile, 0, 872, 29);
        assert!(apply(&mut poor, 5, 0).is_err());
        assert_eq!(profile_entry(&poor.profile, 0), (872, 29), "a refused purchase changes nothing");
    }

    /// The layout the client's codec round-trips (d1-oracle object --tag 0x80801734).
    #[test]
    fn a_sell_request_reads_at_the_codec_offsets() {
        let obj = hex("0100000000000000887766554433221148030000000000006756050006000000");
        assert_eq!(sell_request(&obj), Some(SellRequest {
            instanced: true, instance: 0x1122_3344_5566_7788, content: 0x348, quantity: 0x55667, vendor: 6,
        }));
        assert_eq!(sell_request(&obj[..0x1C]), None);
    }

    /// The bit reader reproduces 903's round trip through the client codec.
    #[test]
    fn the_bitstream_reads_903s_known_encoding() {
        let wire = hex("889119a22ab33bc441a44002ab33c300");
        let mut b = Bits { data: &wire, at: 0 };
        assert_eq!(b.take(1), Some(1));
        assert_eq!(b.take(64), Some(0x1122_3344_5566_7788));
        assert_eq!(b.biased(16), Some(0x348));
        assert_eq!(b.biased(32), Some(0x55667));
        assert_eq!(b.biased(8), Some(6));
        assert_eq!(b.take(1), Some(0), "121 bits, then padding");
    }

    /// A 905 built the same way: an instanced item and the time stamp; a negative content index (-1)
    /// round-trips through the bias.
    #[test]
    fn a_refund_request_decodes() {
        let mut bits = String::new();
        bits += "1";
        bits += &format!("{:064b}", 0xD100_0000_0000_0601u64);
        bits += &format!("{:016b}", (-1i16 as u16) ^ 0x8000);
        bits += &format!("{:064b}", 0x1234_5678_9ABC_DEF0u64);
        while bits.len() % 8 != 0 {
            bits.push('0');
        }
        let bytes: Vec<u8> = (0..bits.len()).step_by(8).map(|i| u8::from_str_radix(&bits[i..i + 8], 2).unwrap()).collect();
        assert_eq!(refund_request(&bytes), Some(RefundRequest {
            instanced: true, instance: 0xD100_0000_0000_0601, content: -1, stamp: 0x1234_5678_9ABC_DEF0,
        }));
        assert_eq!(refund_request(&bytes[..10]), None);
    }

    fn hex(s: &str) -> Vec<u8> {
        (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).unwrap()).collect()
    }

    /// Equipping the second rifle (sense81's 403) moves the primary entry (index 6) to it.
    #[test]
    fn an_equip_points_the_bucket_entry_at_the_item() {
        let mut p = st(0).profile;
        let put = |p: &mut Vec<u8>, slot: usize, ci: u16, soid: u64| {
            let e = PROFILE_SLOTS + 32 * slot;
            p[e..e + 2].copy_from_slice(&ci.to_le_bytes());
            p[e + 8..e + 16].copy_from_slice(&soid.to_le_bytes());
        };
        put(&mut p, 93, 3598, 0xD100_0000_0000_0401);
        put(&mut p, 94, 3598, 0xD100_0000_0000_030B);
        p[EQUIPPED + 48..EQUIPPED + 56].copy_from_slice(&0xD100_0000_0000_0401u64.to_le_bytes());
        apply_equip(&mut p, 0xD100_0000_0000_030B).unwrap();
        assert_eq!(&p[EQUIPPED + 48..EQUIPPED + 56], &0xD100_0000_0000_030Bu64.to_le_bytes());
        assert!(apply_equip(&mut p, 0xD100_0000_0000_0999).is_err(), "an instance in no slot is refused");
        put(&mut p, 0, 872, 0xD100_0000_0000_0500);
        assert!(apply_equip(&mut p, 0xD100_0000_0000_0500).is_err(), "Materials have no equipped entry");
    }

    /// The emblem bucket (0x19) is equipped-array index 12 (+0x2BE0), and an emblem's equip writes it.
    #[test]
    fn an_emblem_equips_at_index_12() {
        assert_eq!(equipped_index(0x19), Some(12));
        let mut p = st(0).profile;
        let e = PROFILE_SLOTS + 32 * 210;
        p[e..e + 2].copy_from_slice(&1512u16.to_le_bytes());
        p[e + 8..e + 16].copy_from_slice(&0xD100_0000_0000_0601u64.to_le_bytes());
        apply_equip(&mut p, 0xD100_0000_0000_0601).unwrap();
        assert_eq!(&p[0x2B80 + 96..0x2B80 + 104], &0xD100_0000_0000_0601u64.to_le_bytes());
    }

    fn put_item(p: &mut [u8], slot: usize, ci: u16, soid: u64) {
        let e = PROFILE_SLOTS + 32 * slot;
        p[e..e + 2].copy_from_slice(&ci.to_le_bytes());
        p[e + 8..e + 16].copy_from_slice(&soid.to_le_bytes());
    }

    fn entry(p: &[u8], index: usize) -> u64 {
        u64::from_le_bytes(p[EQUIPPED + 8 * index..EQUIPPED + 8 * index + 8].try_into().unwrap())
    }

    /// An empty equipped entry with a held instance is equipped; both buckets in one pass; the first
    /// held slot wins.
    #[test]
    fn the_repair_equips_a_held_ship_and_primary_in_one_pass() {
        let mut p = st(0).profile;
        put_item(&mut p, 124, 111, 0xD100_0000_0000_0701);
        put_item(&mut p, 125, 112, 0xD100_0000_0000_0702);
        put_item(&mut p, 95, 3598, 0xD100_0000_0000_0703);
        let done = equip_held_unequipped(&mut p);
        assert_eq!(done, vec![(0xD100_0000_0000_0701, 111, 9), (0xD100_0000_0000_0703, 3598, 6)]);
        assert_eq!(entry(&p, 9), 0xD100_0000_0000_0701);
        assert_eq!(entry(&p, 6), 0xD100_0000_0000_0703);
        // Idempotent: nothing more to do the second time.
        let after = p.clone();
        assert!(equip_held_unequipped(&mut p).is_empty());
        assert_eq!(p, after);
    }

    /// A filled entry is never replaced, an empty bucket is left alone, and special, heavy and armour
    /// are never touched.
    #[test]
    fn the_repair_leaves_filled_entries_empty_buckets_and_other_buckets_alone() {
        let mut p = st(0).profile;
        put_item(&mut p, 93, 3598, 0xD100_0000_0000_0801);
        put_item(&mut p, 94, 3598, 0xD100_0000_0000_0802);
        p[EQUIPPED + 48..EQUIPPED + 56].copy_from_slice(&0xD100_0000_0000_0802u64.to_le_bytes());
        // Special (0x03, entry 7), heavy (0x04, entry 8) and a helmet (0x07, entry 1) held, none equipped.
        put_item(&mut p, 103, 3598, 0xD100_0000_0000_0803);
        put_item(&mut p, 113, 3598, 0xD100_0000_0000_0804);
        put_item(&mut p, 43, 3598, 0xD100_0000_0000_0805);
        let before = p.clone();
        assert!(equip_held_unequipped(&mut p).is_empty(), "no ship held, primary entry filled");
        assert_eq!(p, before);
    }

    #[test]
    fn a_held_ship_is_seen_in_the_ship_bucket_only() {
        let mut p = st(0).profile;
        assert!(!holds_ship(&p));
        put_item(&mut p, 93, 3598, 0xD100_0000_0000_0901);
        assert!(!holds_ship(&p), "a primary is not a ship");
        put_item(&mut p, 130, 111, 0xD100_0000_0000_0902);
        assert!(holds_ship(&p));
    }

    fn arcadia() -> (u32, u16) {
        let hash = crate::rewards::ARCADIA_CLASS_JUMPSHIP;
        (hash, crate::content::item_index(hash).expect("the Arcadia has a content index"))
    }

    fn raw_element(ci: u16, soid: u64) -> Vec<u8> {
        let mut e = vec![0u8; crate::rewards::item_instance::ELEMENT_BYTES];
        e[0..8].copy_from_slice(&soid.to_le_bytes());
        e[0x24..0x26].copy_from_slice(&ci.to_le_bytes());
        e
    }

    /// The shared "holds the Arcadia" rule: holds, does not hold, undecodable (fail closed), the
    /// post-game fixture SOID, and an overlay instance.
    #[test]
    fn the_shared_arcadia_rule_fails_closed() {
        let (hash, ci) = arcadia();
        let other = raw_element(ci.wrapping_add(2), 0xD100_0000_0000_0A01);
        let ship = raw_element(ci, 0xD100_0000_0000_0A02);
        let held = |items: &[(u64, Vec<u8>)], overlay: &[u32]| {
            crate::rewards::arcadia_already_held(ci, overlay.iter().copied(), items.iter().map(|(s, e)| (*s, e.as_slice())))
        };
        assert!(!held(&[], &[]));
        assert!(!held(&[(1, other.clone())], &[]), "another item is not the Arcadia");
        assert!(held(&[(1, other.clone()), (2, ship)], &[]), "a stored Arcadia");
        assert!(held(&[(1, other.clone()), (2, vec![1, 2, 3])], &[]), "an undecodable element means do not grant");
        assert!(held(&[(0xD100_0000_0000_03F1, other)], &[]), "the post-game fixture's SOID");
        assert!(held(&[], &[hash]), "an overlay instance");
        let serviced = raw_element(crate::content::item_index(hash + 1).unwrap(), 0xD100_0000_0000_0A03);
        assert!(held(&[(1, serviced)], &[]) && held(&[], &[hash + 1]), "the repaired one the mission gave before");
    }

    /// The backfill: a completed character with no ship gets the Arcadia and it is equipped, in one
    /// state change with one sidecar; a second pass changes nothing.
    #[test]
    fn the_repair_backfills_the_arcadia_and_equips_it() {
        let (hash, ci) = arcadia();
        let mut s = st(0);
        let r = repair_state(&mut s, true, &done(&[]), |i| Ok(i.to_vec())).unwrap().expect("a repair");
        let (soid, _) = r.sidecar.clone().expect("the Arcadia's element");
        assert_eq!(soid, 0x601);
        let _ = (ci, hash);
        assert_eq!(entry(&s.profile, 9), 0x601);
        assert!(r.what.contains("Arcadia given") && r.what.contains("equipped at index 9"), "{}", r.what);
        let after = (s.profile.clone(), s.next_soid);
        assert!(repair_state(&mut s, true, &done(&[]), |i| Ok(i.to_vec())).unwrap().is_none(), "a second pass changes nothing");
        assert_eq!((s.profile, s.next_soid), after);
    }

    fn slot_content(s: &State, slot: usize) -> u16 {
        profile_entry(&s.profile, slot as u16).0
    }

    fn put(s: &mut State, slot: usize, content: u16, instance: u64) {
        let e = PROFILE_SLOTS + 32 * slot;
        s.profile[e..e + 2].copy_from_slice(&content.to_le_bytes());
        s.profile[e + 8..e + 16].copy_from_slice(&instance.to_le_bytes());
    }

    fn wear(s: &mut State, index: usize, instance: u64) {
        s.profile[EQUIPPED + 8 * index..EQUIPPED + 8 * index + 8].copy_from_slice(&instance.to_le_bytes());
    }

    /// A store: subclasses (content, equipped?) in bucket 0x06, and the class's helmet worn (armour
    /// content from the item table by class), with the record's class byte `record`.
    fn class_store(record: u8, subclasses: &[u16], worn_sub: u16, helm_class: u8) -> State {
        let t = crate::tables::tables();
        let helm = *t.items.iter().filter(|(_, r)| r.bucket == 0x07 && r.class == helm_class && r.instanced()).map(|(c, _)| c).min().unwrap();
        let mut s = st(0);
        for (n, c) in subclasses.iter().enumerate() {
            put(&mut s, 40 + n, *c, 0xD100_0000_0000_0300 + n as u64);
            if *c == worn_sub {
                wear(&mut s, 0, 0xD100_0000_0000_0300 + n as u64);
            }
        }
        put(&mut s, 43, helm, 0xD100_0000_0000_0400);
        wear(&mut s, 1, 0xD100_0000_0000_0400);
        s.profile[d1_bap::character_lifecycle::LOOK_AT + 2] = record;
        s
    }

    fn repaired(s: &mut State) -> Option<Repair> {
        repair_state(s, false, &done(&[]), |i| Ok(i.to_vec())).unwrap()
    }

    /// The reported store (Titan byte, Striker equipped, Titan armour, a held Bladedancer) loses it
    /// and only it, names the instance for its element to be dropped, and a second run changes nothing.
    #[test]
    fn the_repair_removes_another_classes_subclass_when_the_gear_agrees() {
        let mut s = class_store(0, &[710, 708, 711], 710, 0);
        let r = repaired(&mut s).expect("a repair");
        assert!(r.what.contains("subclass 708 (class 1) removed from a class 0 Guardian"), "{}", r.what);
        assert_eq!(r.dropped, vec![0xD100_0000_0000_0301]);
        assert_eq!((slot_content(&s, 40), slot_content(&s, 41), slot_content(&s, 42)), (710, 0xFFFF, 711));
        assert_eq!(entry(&s.profile, 0), 0xD100_0000_0000_0300, "Striker stays equipped");
        let after = (s.profile.clone(), s.next_soid);
        assert!(repaired(&mut s).is_none());
        assert_eq!((s.profile, s.next_soid), after, "the second run is byte-identical");
    }

    /// An older store whose record byte is the fixture's 0 but whose Guardian is a correct Hunter or
    /// Warlock (its own two subclasses, its armour) is not touched at all.
    #[test]
    fn the_repair_leaves_a_correct_hunter_or_warlock_with_a_stale_class_byte_alone() {
        for (own, worn, class) in [([709u16, 708], 709u16, 1u8), ([713, 712], 713, 2)] {
            let mut s = class_store(0, &own, worn, class);
            let before = s.profile.clone();
            assert!(repaired(&mut s).is_none());
            assert_eq!(s.profile, before);
        }
    }

    /// The byte says Titan but the equipped subclass is a Hunter's: not certain, nothing changes.
    /// The same when the subclass agrees but a worn armour piece is another class's.
    #[test]
    fn the_repair_does_nothing_when_the_class_is_not_certain() {
        let mut s = class_store(0, &[709, 708, 711], 709, 1);
        let before = s.profile.clone();
        assert!(repaired(&mut s).is_none());
        assert_eq!(s.profile, before);
        let mut mixed = class_store(0, &[710, 708, 711], 710, 1); // Striker worn, Hunter helmet worn
        let before = mixed.profile.clone();
        assert!(repaired(&mut mixed).is_none());
        assert_eq!(mixed.profile, before);
        let mut out_of_range = class_store(9, &[710, 708, 711], 710, 0);
        let before = out_of_range.profile.clone();
        assert!(repaired(&mut out_of_range).is_none());
        assert_eq!(out_of_range.profile, before);
    }

    /// No backfill when the knob or the completion is missing, when any ship is held, when the store
    /// holds the Arcadia, or when a stored element is undecodable; a codec failure changes nothing.
    #[test]
    fn the_repair_does_not_give_when_it_should_not() {
        let (_, ci) = arcadia();
        let mut s = st(0);
        assert!(repair_state(&mut s, false, &done(&[]), |i| Ok(i.to_vec())).unwrap().is_none(), "the backfill knob is off");
        let not_done = Record { completed: false, stored: Vec::new() };
        assert!(repair_state(&mut s, true, &not_done, |i| Ok(i.to_vec())).unwrap().is_none(), "A Guardian Rises is not completed");
        assert_eq!(s.next_soid, 0x601);
        let stored = vec![(0xD100_0000_0000_0B01u64, raw_element(ci, 0xD100_0000_0000_0B01))];
        assert!(repair_state(&mut s, true, &done(&stored), |i| Ok(i.to_vec())).unwrap().is_none(), "the store holds the Arcadia");
        let junk = vec![(0xD100_0000_0000_0B02u64, vec![9u8; 5])];
        assert!(repair_state(&mut s, true, &done(&junk), |i| Ok(i.to_vec())).unwrap().is_none(), "undecodable: do not grant");
        let before = (s.profile.clone(), s.next_soid);
        let e = repair_state(&mut s, true, &done(&[]), |_| anyhow::bail!("codec refused")).unwrap_err();
        assert!(e.to_string().contains("codec refused"));
        assert_eq!((s.profile.clone(), s.next_soid), before, "a failed repair changes nothing");
        // Any held ship: no Arcadia, and an unequipped one is just equipped.
        put_item(&mut s.profile, 123, 111, 0xD100_0000_0000_0C01);
        let r = repair_state(&mut s, true, &done(&[]), |i| Ok(i.to_vec())).unwrap().expect("equip only");
        assert!(r.sidecar.is_none() && s.next_soid == 0x601);
        assert_eq!(entry(&s.profile, 9), 0xD100_0000_0000_0C01);
    }

    fn done(stored: &[(u64, Vec<u8>)]) -> Record {
        Record { completed: true, stored: stored.to_vec() }
    }

    /// The record is read late (after the wait for a pending push): an Arcadia a live award stored in
    /// the meantime is seen, and nothing is given a second time.
    #[test]
    fn a_record_read_after_the_wait_stops_a_second_arcadia() {
        let (_, ci) = arcadia();
        let early = done(&[]);
        let late = done(&[(0xD100_0000_0000_0D01, raw_element(ci, 0xD100_0000_0000_0D01))]);
        let mut s = st(0);
        assert!(repair_state(&mut s, true, &late, |i| Ok(i.to_vec())).unwrap().is_none(), "the late record holds the Arcadia");
        assert_eq!((s.next_soid, holds_ship(&s.profile)), (0x601, false));
        assert!(repair_state(&mut s, true, &early, |i| Ok(i.to_vec())).unwrap().is_some(), "the early record would have given one");
    }

    /// The in-world loadout follows when the profile names an instance or content the peer card does
    /// not (empty, unreadable or another one), for the ship, primary and armour; equal entries ask for nothing.
    #[test]
    fn every_equipment_entry_but_the_emblem_is_followed() {
        for ordinal in 0..=u8::MAX {
            let followed = equipped_index(ordinal).is_some() && ordinal != 0x19;
            assert_eq!(FOLLOW_BUCKETS.contains(&ordinal), followed, "bucket {ordinal:#x}");
        }
    }

    #[test]
    fn the_loadout_follows_when_the_peer_card_lags_the_profile() {
        let mut p = st(0).profile;
        put_item(&mut p, 123, 111, 0xD100_0000_0000_0E01);
        put_item(&mut p, 93, 3598, 0xD100_0000_0000_0E02);
        put_item(&mut p, 103, 3598, 0xD100_0000_0000_0E03);
        for (i, inst) in [(9, 0xD100_0000_0000_0E01u64), (6, 0xD100_0000_0000_0E02), (7, 0xD100_0000_0000_0E03)] {
            p[EQUIPPED + 8 * i..EQUIPPED + 8 * i + 8].copy_from_slice(&inst.to_le_bytes());
        }
        let all = vec![(0xD100_0000_0000_0E02, 3598, 6), (0xD100_0000_0000_0E03, 3598, 7), (0xD100_0000_0000_0E01, 111, 9)];
        let mut got = loadout_to_follow(&p, false, |_| Some((0, 0)));
        got.sort_by_key(|g| g.2);
        assert_eq!(got, all, "empty peer entries: every worn one, the special at 7 too");
        assert_eq!(loadout_to_follow(&p, false, |_| None).len(), 3, "an unreadable card asks for a follow");
        let only_ship = loadout_to_follow(&p, false, |i| Some(if i == 6 || i == 7 { (entry(&p, i), 3598) } else { (0xD100_0000_0000_0999, 111) }));
        assert_eq!(only_ship, vec![(0xD100_0000_0000_0E01, 111, 9)], "a different instance follows, an equal one does not");
        let same = |i| Some((entry(&p, i), if i == 6 || i == 7 { 3598 } else { 111 }));
        assert!(loadout_to_follow(&p, false, same).is_empty(), "equal entries: nothing");
        let kit = loadout_to_follow(&p, false, |i| same(i).map(|(s, c)| (s, if i == 6 { 1 } else { c })));
        assert_eq!(kit, vec![(0xD100_0000_0000_0E02, 3598, 6)], "the same instance with another content follows");
        assert_eq!(loadout_to_follow(&p, true, same).len(), 3, "a reclassed card takes every worn entry");
        // The stand-in's subclass (a created Titan's card, or an earlier follow that failed) follows by content.
        let mut q = p.clone();
        let at = equipped_index(0x06).unwrap();
        put_item(&mut q, bucket(0x06).unwrap().0 as usize, 711, 0xD100_0000_0000_0E06);
        q[EQUIPPED + 8 * at..EQUIPPED + 8 * at + 8].copy_from_slice(&0xD100_0000_0000_0E06u64.to_le_bytes());
        let striker = |i| if i == at { Some((0xD100_0000_0000_0E06, 710)) } else { same(i) };
        assert_eq!(loadout_to_follow(&q, false, striker), vec![(0xD100_0000_0000_0E06, 711, at)], "the subclass");
        // Worn armour the card does not name (a stand-in's look) follows too, one entry a piece.
        for ordinal in 0x07..=0x0Bu8 {
            let (index, instance) = (equipped_index(ordinal).unwrap(), 0xD100_0000_0000_0F00 + ordinal as u64);
            put_item(&mut p, bucket(ordinal).unwrap().0 as usize, 3598, instance);
            p[EQUIPPED + 8 * index..EQUIPPED + 8 * index + 8].copy_from_slice(&instance.to_le_bytes());
        }
        let mut armour: Vec<usize> = loadout_to_follow(&p, false, |i| Some(if (1..=5).contains(&i) { (1, 1) } else { (entry(&p, i), if i == 6 || i == 7 { 3598 } else { 111 }) })).iter().map(|g| g.2).collect();
        armour.sort();
        assert_eq!(armour, [1, 2, 3, 4, 5]);
        assert!(loadout_to_follow(&st(0).profile, false, |_| Some((0, 0))).is_empty(), "nothing equipped, nothing to follow");
    }

    /// Restores `D1_SIGNON_LOADOUT_REPAIR` however the test ends.
    struct KnobGuard(Option<std::ffi::OsString>);
    impl Drop for KnobGuard {
        fn drop(&mut self) {
            match self.0.take() {
                Some(v) => std::env::set_var("D1_SIGNON_LOADOUT_REPAIR", v),
                None => std::env::remove_var("D1_SIGNON_LOADOUT_REPAIR"),
            }
        }
    }

    #[test]
    fn the_knob_off_does_nothing() {
        // Default on; "0" off. (Process-wide env: this is the only test that sets it.)
        let _guard = KnobGuard(std::env::var_os("D1_SIGNON_LOADOUT_REPAIR"));
        std::env::set_var("D1_SIGNON_LOADOUT_REPAIR", "0");
        assert!(!signon_loadout_repair_enabled());
        repair_loadout_after_signon(None); // returns without spawning: no store is needed
        std::env::set_var("D1_SIGNON_LOADOUT_REPAIR", "1");
        assert!(signon_loadout_repair_enabled());
        std::env::remove_var("D1_SIGNON_LOADOUT_REPAIR");
        assert!(signon_loadout_repair_enabled());
    }

    /// A refund record lands where the client's refund screen reads it: type 2 at +0x98, the item at
    /// +0xA0, the expiry at +0xC0, the costs from +0x08, with the count in front.
    #[test]
    fn a_refund_record_has_the_screens_layout() {
        let r = RefundRecord { vendor: 6, sale: 23, item: 840, instance: 0xD100_0000_0000_0601,
                               costs: vec![(869, 570)], bought: 0xB11, expires: 0xB11 + 1800 };
        let o = refund_object(&[r.clone()]);
        assert_eq!(o.len(), REFUND_FIELD_BYTES);
        assert_eq!(&o[0..4], &1u32.to_le_bytes());
        let at = 8;
        assert_eq!(o[at], 1, "one cost");
        assert_eq!(&o[at + 8..at + 10], &869u16.to_le_bytes());
        assert_eq!(&o[at + 0x18..at + 0x1C], &570u32.to_le_bytes());
        assert_eq!(o[at + 0x98], 2);
        assert_eq!(&o[at + 0xA0..at + 0xA2], &840u16.to_le_bytes());
        assert_eq!(&o[at + 0xA8..at + 0xB0], &0xD100_0000_0000_0601u64.to_le_bytes());
        assert_eq!(&o[at + 0xC0..at + 0xC8], &(0xB11u64 + 1800).to_le_bytes());
        let many: Vec<_> = (0..35).map(|i| RefundRecord { sale: i, ..r.clone() }).collect();
        let o = refund_object(&many);
        assert_eq!(&o[0..4], &30u32.to_le_bytes(), "only the newest 30");
        assert_eq!(&o[8 + 0xBC..8 + 0xC0], &5u32.to_le_bytes(), "the oldest kept is the sixth");
    }

    #[test]
    fn an_unknown_sale_is_refused() {
        let mut s = st(25_000);
        assert!(apply(&mut s, 6, 99).is_err());
    }
}

/// TIM's moves, on a store and with the client's codec: what a player has is the same before and after, whoever asks when.
#[cfg(test)]
mod tim_tests {
    use super::*;
    use crate::inventory_ops::Direction::{FromVault, ToVault};
    use crate::player_store::{Identity, Sources, Store, TEST_STORE};

    const ID: Identity = Identity { account: 0xD101_0000_0009_9001, character: 0xD101_0000_0009_9101, profile: 0xD101_0000_0009_9201 };
    const GUN: u64 = 0xD101_0000_0099_0001;
    const WORN: u64 = 0xD101_0000_0099_0002;
    const AMMO: u16 = 718;

    type Held = (&'static Mutex<Store>, &'static Mutex<Option<State>>);

    struct Folder(std::path::PathBuf);
    impl Drop for Folder {
        fn drop(&mut self) {
            TEST_STORE.with(|t| t.set(None));
            std::env::remove_var("D1_PROFILE_PUSH_FILE");
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }

    fn open(dir: &std::path::Path) -> Store {
        Store::open_importing(dir, ID.account, ID.character, ID.profile, &Sources::default(), None).unwrap()
    }

    fn gun() -> u16 {
        let t = crate::tables::tables();
        *t.items.iter().filter(|(c, r)| r.bucket == 2 && r.tier == 5 && r.class == 3 && r.transferrable() && r.equippable() && crate::content::level_to_wear(**c) <= 1)
            .map(|(c, _)| c).min().unwrap()
    }

    fn second() -> u64 {
        ID.character + crate::player_store::GUARDIAN_STEP
    }

    /// Two Guardians: the first plays, wears one gun, carries another and 50 of a stack.
    fn start(tag: &str) -> Option<(Held, Folder)> {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| std::path::Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return None;
        }
        let dir = std::env::temp_dir().join(format!("d1-tim-{}-{tag}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        let mut empty = vec![0u8; 29_560];
        for s in 0..340 {
            empty[PROFILE_SLOTS + 32 * s..PROFILE_SLOTS + 32 * s + 2].copy_from_slice(&[0xFF, 0xFF]);
        }
        let mut full = empty.clone();
        write_slot(&mut full, 93, gun(), WORN, 0);
        write_slot(&mut full, 94, gun(), GUN, 0);
        write_slot(&mut full, 20, AMMO, 0, 50);
        full[EQUIPPED + 48..EQUIPPED + 56].copy_from_slice(&WORN.to_le_bytes());
        let mut s = open(&dir);
        for (soid, object) in [(ID.character, full), (second(), empty)] {
            let c = s.record.characters.entry(format!("{soid:#018x}")).or_default();
            c.created = true;
            c.profile = Some(encode("", "0x80801743", &object, "start").unwrap().0);
            c.profile_object = Some(object);
        }
        s.put_item(WORN, b"worn");
        s.put_item(GUN, b"gun");
        s.save("start").unwrap();
        let m: &'static Mutex<Store> = Box::leak(Box::new(Mutex::new(s)));
        let st = State {
            sales: HashMap::new(), account: BTreeMap::new(), profile: vec![0; 29_560], template: vec![0; 184], next_soid: 1, oracle: String::new(),
            refunds: Vec::new(), account_instances: BTreeMap::new(), guardian: None,
        };
        TEST_STORE.with(|t| t.set(Some(m)));
        Some(((m, Box::leak(Box::new(Mutex::new(Some(st))))), Folder(dir)))
    }

    /// (every place the gun is in, its stored elements, how many of the stack there are, Guardians and vault together)
    fn count(s: &Store) -> (usize, usize, u32) {
        let (mut guns, mut ammo) = (s.record.account.slot_instances.values().filter(|i| **i == GUN).count(), 0);
        ammo += s.record.account.slots.values().filter(|x| x.0 == AMMO).map(|x| x.1).sum::<u32>();
        for c in s.record.characters.values() {
            let p = c.profile_object.as_ref().unwrap();
            for slot in 0..340 {
                let e = PROFILE_SLOTS + 32 * slot;
                guns += usize::from(p[e..e + 2] != [0xFF, 0xFF] && p[e + 8..e + 16] == GUN.to_le_bytes());
                let (content, n) = profile_entry(p, slot as u16);
                ammo += if content == AMMO { n } else { 0 };
            }
        }
        (guns, s.record.characters.values().flat_map(|c| &c.items).filter(|i| i.soid == GUN).count(), ammo)
    }

    fn gun_to(dir: crate::inventory_ops::Direction) -> Move {
        Move::Transfer { instance: GUN, content: 0, dir, quantity: 1 }
    }

    #[test]
    fn two_requests_and_the_game_at_once_neither_double_nor_lose_anything() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let Some(((m, st), dir)) = start("race") else { return };
        let push = dir.0.join("push.bin");
        std::env::set_var("D1_PROFILE_PUSH_FILE", &push);
        let over = std::sync::atomic::AtomicBool::new(false);
        let moved = std::sync::atomic::AtomicUsize::new(0);
        let mut last = Vec::new();
        std::thread::scope(|all| {
            // The game: it takes each push a little later.
            let game = all.spawn(|| {
                let mut last = Vec::new();
                while !over.load(std::sync::atomic::Ordering::SeqCst) || push.exists() {
                    if let Ok(p) = std::fs::read(&push) {
                        last = p;
                        let _ = std::fs::remove_file(push.with_extension("item"));
                        let _ = std::fs::remove_file(&push);
                    }
                    std::thread::sleep(std::time::Duration::from_millis(3));
                }
                last
            });
            let workers: Vec<_> = (0..6).map(|n| {
                let moved = &moved;
                all.spawn(move || {
                    TEST_STORE.with(|t| t.set(Some(m)));
                    for turn in 0..12 {
                        let dir = if (turn + n) % 2 == 0 { ToVault } else { FromVault };
                        let did = match n {
                            0 | 1 => tim_move_on(st, ID.character, gun_to(dir)),            // two browser tabs
                            2 => tim_move_on(st, second(), gun_to(dir)),                    // the same item, for the other Guardian
                            3 => transfer_item_on(st, GUN, 0, dir, 1),                      // the game's own 405
                            4 => tim_move_on(st, ID.character, Move::Equip(if turn % 2 == 0 { GUN } else { WORN })),
                            _ => tim_move_on(st, ID.character, Move::Transfer { instance: 0, content: AMMO, dir, quantity: 30 }),
                        };
                        moved.fetch_add(usize::from(did.is_ok()), std::sync::atomic::Ordering::SeqCst);
                        assert_eq!(count(&m.lock().unwrap()), (1, 1, 50), "worker {n}, turn {turn}: {did:?}");
                    }
                })
            }).collect();
            for w in workers {
                w.join().unwrap();
            }
            over.store(true, std::sync::atomic::Ordering::SeqCst);
            last = game.join().unwrap();
        });
        assert!(moved.load(std::sync::atomic::Ordering::SeqCst) > 6, "most of them were refused: {moved:?}");
        assert_eq!(m.lock().unwrap().chr().profile.as_deref(), Some(last.as_slice()), "the game has what the store has");
        assert_eq!(count(&open(&dir.0)), (1, 1, 50), "and so has the file");
    }

    #[test]
    fn of_two_moves_of_one_stack_or_item_only_one_is_done() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let Some(((m, st), _dir)) = start("twice") else { return };
        for what in [gun_to(ToVault), Move::Transfer { instance: 0, content: AMMO, dir: ToVault, quantity: 30 }] {
            let both = std::thread::scope(|all| {
                let go = || all.spawn(|| {
                    TEST_STORE.with(|t| t.set(Some(m)));
                    tim_move_on(st, ID.character, what).is_ok()
                });
                let (a, b) = (go(), go());
                usize::from(a.join().unwrap()) + usize::from(b.join().unwrap())
            });
            assert_eq!(both, 1, "{what:?}");
        }
        // The second 30 of 20 left: all or nothing.
        let s = m.lock().unwrap();
        assert_eq!(count(&s), (1, 1, 50));
        assert_eq!(s.record.account.slots.values().find(|x| x.0 == AMMO), Some(&(AMMO, 30)));
    }

    #[test]
    fn an_item_goes_to_another_guardian_through_the_vault_and_stays_after_a_restart() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let Some(((m, st), dir)) = start("other") else { return };
        let holder = |s: &Store, who: u64| s.record.characters[&format!("{who:#018x}")].items.iter().any(|i| i.soid == GUN && i.element == b"gun");
        tim_move_on(st, ID.character, gun_to(ToVault)).unwrap();
        tim_move_on(st, second(), gun_to(FromVault)).unwrap();
        let s = open(&dir.0);
        assert_eq!((count(&s), holder(&s, second()), holder(&s, ID.character)), ((1, 1, 50), true, false));
        tim_move_on(st, second(), Move::Lock(GUN, true)).unwrap();
        tim_move_on(st, second(), Move::Equip(GUN)).unwrap();
        assert!(tim_move_on(st, second(), gun_to(ToVault)).unwrap_err().to_string().starts_with("ItemIsEquipped"));
        assert_eq!(m.lock().unwrap().character_soid(), ID.character, "who plays still does");
        // Back: what comes into the vault is the one who plays's to send.
        {
            let mut s = m.lock().unwrap();
            let c = s.record.characters.get_mut(&format!("{:#018x}", second())).unwrap();
            c.profile_object.as_mut().unwrap()[EQUIPPED + 48..EQUIPPED + 56].fill(0);
        }
        tim_move_on(st, second(), gun_to(ToVault)).unwrap();
        let s = m.lock().unwrap();
        assert_eq!((count(&s), holder(&s, ID.character)), ((1, 1, 50), true));
        assert!(s.unsent_items().iter().any(|(soid, _)| *soid == GUN), "the game is sent the item with the vault's list");
        drop(s);
        assert_eq!(count(&open(&dir.0)), (1, 1, 50));
    }

    #[test]
    fn what_is_refused_changes_nothing() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let Some(((m, st), _dir)) = start("refused") else { return };
        let all = || {
            let s = m.lock().unwrap();
            (s.record.characters.clone(), s.record.account.clone())
        };
        let before = all();
        for (who, what) in [
            (ID.character, Move::Transfer { instance: WORN, content: 0, dir: ToVault, quantity: 1 }), // worn
            (ID.character, gun_to(FromVault)),                                                       // not there
            (ID.character, Move::Transfer { instance: 0, content: AMMO, dir: ToVault, quantity: 51 }), // more than there are
            (ID.character, Move::Transfer { instance: 0, content: 869, dir: FromVault, quantity: 1 }), // a currency is in no vault
            (second(), Move::Equip(GUN)),                                                            // another Guardian has it
            (second(), Move::Lock(GUN, true)),
            (ID.character + 0x1000, gun_to(ToVault)),                                                // another player's Guardian
            (ID.character, Move::Equip(0)),
            (ID.character, Move::Lock(0, true)),
        ] {
            assert!(tim_move_on(st, who, what).is_err(), "{who:#x} {what:?}");
            assert!(all() == before, "{who:#x} {what:?}");
        }
        // No room: the place for it is full.
        {
            let mut s = m.lock().unwrap();
            for slot in 200..308 {
                s.record.account.slots.insert(slot, (gun(), 0));
                s.record.account.slot_instances.insert(slot, 0xD101_0000_00AA_0000 + u64::from(slot));
            }
        }
        let before = all();
        assert!(tim_move_on(st, ID.character, gun_to(ToVault)).unwrap_err().to_string().starts_with("NoRoomInDestination"));
        assert!(all() == before);
    }
}
