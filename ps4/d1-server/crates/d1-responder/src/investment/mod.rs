// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! ⭐ Stream P: the investment requests the responder had no answer for, served end to end.
//!
//! | Service | What | Gate | Module |
//! |---|---|---|---|
//! | 406 | the item's state flags (bit 0: the lock) | `D1_SOCIAL=1` | [`item_lock`] |
//! | 402 on a package stack, ammo synthesis or Mote of Light | one taken from the stack, its contents or experience given | `D1_SOCIAL=1` + `D1_STACK_ITEM_USE=1` | [`packages`] |
//! | 402 action 1 on a bounty | the bounty turn-in (gear's 402 stays the dismantle) | `D1_SOCIAL=1` | [`bounties`] |
//! | 801 | activate a talent node (upgrades) | `D1_REWARDS=1` | [`talents`] |
//! | 802 | change a node's step | `D1_REWARDS=1` | [`talents`] |
//! | 804 | infusion | `D1_REWARDS=1` | [`infusion`] |
//! | 904 | packages, turn-ins and other vendor Rewards sales | `D1_SOCIAL=1` | [`packages`] |
//! | 1801, 1802, 1803 | Record Book rewards and unsealing | `D1_REWARDS=1` | [`record_books`] |
//! | (sign-on, A Guardian Rises) | the starter quest's step 0 and its swap for step 1 | `D1_QUEST_STARTER=1` | [`starter_quest`] |
//!
//! Every one also needs the player store (`D1_STORE=1`) and a family-4 baseline the client
//! accepted. Without them [`serve`] returns `None` and the responder answers as it did before
//! (the defaults are unchanged).
//!
//! **The live order** (the Tower capture, notes/d1-live-captures-patrol-tower-2026-11-06.md): each
//! exchange is the request, then one family-4 push of the changed objects, then the reply, whose
//! `R.value` is the family-4 version after that push (402's is 0). [`serve`] decodes the request
//! (`d1_bap::investment_ops`), reads the player's state ([`store_io::load`]), runs the handler on a
//! [`snapshot::Snapshot`], commits it ([`store_io::commit`]), and hands back the push and the reply
//! for the connection to write in that order.
//!
//! **A refusal** changes nothing and pushes nothing; the reply carries [`REFUSED`] and the version
//! the client already holds. ⚠ `investment.refusal_status`: which status values the client tells
//! apart is open (every live reply was status 0), so one stand-in value is sent for every refusal;
//! the client checks each request itself before sending it, so a refusal should be rare.

pub mod bounties;
pub mod counts;
pub mod infusion;
pub mod item_lock;
pub mod packages;
pub mod record_books;
pub mod snapshot;
pub mod starter_quest;
pub mod store_io;
pub mod talents;

use d1_bap::investment_ops::{self as ops, Request};

/// Why a request was refused (logged; the wire carries [`REFUSED`]).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Status {
    NotFound,
    Invalid,
    NotAvailable,
    NoFunds,
    NoRoom,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Refusal {
    pub status: Status,
    pub why: String,
}

impl Refusal {
    pub fn new(status: Status, why: impl Into<String>) -> Refusal {
        Refusal { status, why: why.into() }
    }
}

/// The `R.status` of a refusal (stand-in, `investment.refusal_status`).
pub const REFUSED: i8 = 1;

/// Which services this module answers, with their gate on.
pub fn gated(service: u16) -> bool {
    let social = crate::social_hooks::enabled();
    let rewards = crate::rewards::enabled();
    let on = match service {
        // The lock (406) is kept whenever the store is on (D1_ITEM_LOCK=0 opts out): accepting it
        // without keeping it left the item unlocked in game (user, 14 Nov).
        406 => social || std::env::var("D1_ITEM_LOCK").map_or(true, |v| v != "0"),
        402 | 904 => social,
        801 | 802 | 804 | 1801 | 1802 | 1803 => rewards,
        _ => false,
    };
    on && crate::player_store::enabled()
}

/// The instances a request names, and how many new instance SOIDs it may need.
fn wants(r: &Request) -> (Vec<u64>, usize) {
    match *r {
        Request::ItemFlags { item, .. } => (vec![item.instance], 0),
        Request::ActivateNode { item, .. } | Request::ChangeNodeStep { item, .. } => (vec![item], 0),
        Request::Infuse { target, source, .. } => (vec![target, source], 0),
        // A quest turn-in gives the next step, a line that starts then, and may give instanced rewards.
        Request::VendorInteract { vendor, a, .. } => {
            let visited = u8::try_from(vendor).ok().and_then(|v| starter_quest::visited_instance(v, a));
            (visited.into_iter().collect(), if starter_quest::values_enabled() { 6 + starter_quest::STARTS_MAX } else { 1 })
        }
        _ => (Vec::new(), 0),
    }
}

/// Run a decoded request's handler on `s`.
pub fn handle(s: &mut snapshot::Snapshot, r: &Request, template: &[u8]) -> Result<String, Refusal> {
    match *r {
        Request::ItemFlags { item, flags } => item_lock::set_flags(s, item, flags),
        Request::ActivateNode { item, node } => talents::activate(s, item, node),
        Request::ChangeNodeStep { item, node } => talents::change_step(s, item, node),
        Request::Infuse { target, node, source } => infusion::infuse(s, target, node, source),
        Request::VendorInteract { vendor, a, b, sale } => packages::interact(s, vendor, a, b, sale, template),
        Request::RedeemRecordReward { reward } => record_books::redeem(s, reward),
        Request::UnsealBook { book } => record_books::unseal(s, book),
        Request::ClaimTableReward { entry, row, table } => record_books::claim(s, entry, row, table),
    }
}

/// One served exchange: write `push` (if any) as the next family-4 delta, then `reply`; once the
/// push is written, call [`Served::delivered`].
pub struct Served {
    pub push: Option<(u32, Vec<u8>)>,
    pub reply: Vec<u8>,
    pub what: String,
    committed: Option<store_io::Committed>,
}

impl Served {
    pub fn delivered(&self) {
        if let Some(c) = &self.committed {
            store_io::delivered(c);
        }
    }
}

enum Job {
    Request(Request),
    TurnIn(ops::ItemSelector),
    /// `D1_STACK_ITEM_USE`: an ammo synthesis, a Mote of Light or a package, one taken from its stack.
    Consume(ops::ItemSelector),
}

/// `D1_STACK_ITEM_USE` (only `1` is on): a 402 on an ammo synthesis, Mote of Light or package takes one from its stack (see [`stack_use`]).
fn stack_use_knob() -> bool {
    std::env::var("D1_STACK_ITEM_USE").is_ok_and(|v| v.trim() == "1")
}

/// The ammo syntheses (content indices 714, 716, 718). Another consumable's effect is not served yet, so
/// using one must not take it.
const SYNTHESES: [i16; 3] = [714, 716, 718];

/// Mote of Light (hash 937555249), and the experience one use gives: its definition's action in the 56578 packages pays
/// 1000 on progression 117, `character_level`. That the equipped gear gets it too is the item's own text; how much of
/// it is the bounties' rule (`XP_SHARE_PER_MILLE`, ours).
const MOTE: i16 = 889;
const MOTE_XP: u32 = 1000;

/// A 402 on a STACK item (no instance: `{instanced 0, instance 0, content, n}`) is the use of a consumable, e.g. Heavy
/// Ammo Synthesis, or the opening of a package (seen in a 56578 lab run: a Treasure of Ages sent the synthesis form and
/// its armor piece arrived). `n` is how many the client holds (native runs: 1 held 1, 5 held 5, then 4), not an action. Stock
/// answers it through the dismantle path, which needs an instance: OK, and nothing changes. Off: as before.
fn stack_use(item: &ops::ItemSelector, n: i32, on: bool) -> bool {
    on && !item.instanced && item.instance == 0 && (SYNTHESES.contains(&item.index) || item.index == MOTE || packages::is_bag(item.index as u16)) && n > 0
}

/// One of `item`'s content taken from its stack; refused (nothing changes) when the stack is empty.
fn use_one(after: &mut snapshot::Snapshot, item: &ops::ItemSelector) -> Result<String, Refusal> {
    let content = item.index as u16;
    let had = after.quantity(content);
    after.take(content, 1).map_err(|e| Refusal::new(Status::NoFunds, e))?;
    Ok(format!("content {content}: one used ({had} -> {})", had.saturating_sub(1)))
}

fn job(service: u16, body: &[u8]) -> Option<Job> {
    if service == 402 {
        let (item, action) = ops::decode_item_action(body)?;
        if stack_use(&item, action, stack_use_knob()) {
            return Some(Job::Consume(item));
        }
        if action != bounties::TURN_IN {
            return None;
        }
        // Only a bounty: gear's 402 stays the dismantle (`vendor::on_item_action`).
        let content = crate::player_store::view(|s| {
            let p = s.chr().profile_object.clone()?;
            let snap = snapshot::Snapshot { profile: p, ..Default::default() };
            snap.content_of(item.instance)
        }).flatten()?;
        return bounties::is_bounty(content).then_some(Job::TurnIn(item));
    }
    ops::decode(service, body).map(Job::Request)
}

/// Serve `service`'s request `body` for the current player, if this module answers it.
/// `family4` is the family-4 version the client last accepted (`None`: no baseline yet).
pub fn serve(service: u16, body: &[u8], family4: Option<u32>) -> Option<Served> {
    if !gated(service) {
        return None;
    }
    let version = family4?;
    let job = job(service, body)?;
    Some(answer(service, job, version))
}

/// [`serve`] past its gates: read the player's state, run the job, commit it.
fn answer(service: u16, job: Job, version: u32) -> Served {
    let what_req = match &job {
        Job::Request(r) => format!("{r:?}"),
        Job::TurnIn(i) => format!("bounty turn-in {i:?}"),
        Job::Consume(i) => format!("use of a stack item {i:?}"),
    };
    // The reply value: the version after the push, except 402's (live: 0).
    let reply_value = |v: u32| if service == 402 { 0 } else { v as i32 };
    let run = || -> Result<(String, Option<store_io::Committed>), Refusal> {
        let (ids, mint) = match &job {
            Job::Request(r) => wants(r),
            Job::TurnIn(i) => (vec![i.instance], 2),
            // A package gives at most one instanced item.
            Job::Consume(_) => (Vec::new(), 1),
        };
        let before = store_io::load(&ids, mint).map_err(|e| Refusal::new(Status::NotFound, format!("{e:#}")))?;
        let template = store_io::template();
        let mut after = before.clone();
        let what = match &job {
            Job::Request(r) => handle(&mut after, r, &template)?,
            Job::TurnIn(item) => bounties::turn_in(&mut after, *item, store_io::curves().as_ref(), &template)?,
            Job::Consume(item) if packages::is_bag(item.index as u16) => packages::open(&mut after, item.index as u16, &template)?,
            Job::Consume(item) if item.index == MOTE => {
                let used = use_one(&mut after, item)?;
                format!("{used}, {}", bounties::mote_xp(&mut after, store_io::curves().as_ref())?)
            }
            Job::Consume(item) => use_one(&mut after, item)?,
        };
        if after.log.is_empty() && after.attributes == before.attributes {
            return Ok((what, None));
        }
        let c = store_io::commit(&before, &after, &format!("investment {service}: {what}"))
            .map_err(|e| Refusal::new(Status::Invalid, format!("not committed: {e:#}")))?;
        Ok((what, Some(c)))
    };
    let who = crate::players::current();
    let result = tokio::task::block_in_place(|| {
        crate::players::run_as(who, || {
            let turn = crate::vendor::save_turn().map_err(|e| Refusal::new(Status::NotAvailable, format!("{e:#}")))?;
            let level = crate::player_store::level_now();
            let done = run();
            if let Err(e) = crate::player_store::cards_follow_level(level) {
                tracing::warn!("the cards' level not changed: {e:#}");
            }
            drop(turn);
            done
        })
    });
    let account = crate::env_soid("D1_ACCOUNT_SOID", 0xD100_0000_0000_0001);
    match result {
        Ok((what, committed)) => {
            let changes = committed.as_ref().map(|c| c.changes.clone()).unwrap_or_default();
            let e = ops::exchange(account, version, 0, &changes);
            let value = e.push.as_ref().map_or(version, |p| p.0);
            Served { push: e.push, reply: ops::result_body(0, reply_value(value)), what: format!("{what_req}: {what}"), committed }
        }
        Err(r) => Served {
            push: None,
            reply: ops::result_body(REFUSED, reply_value(version)),
            what: format!("{what_req}: REFUSED ({:?}) {}", r.status, r.why),
            committed: None,
        },
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use snapshot::tests::{snapshot, with_instance};

    /// The handlers through the one dispatcher, and the live order of what the push would carry.
    #[test]
    fn the_dispatcher_runs_each_request_and_a_refusal_changes_nothing() {
        let mut s = snapshot();
        with_instance(&mut s, 3598, 0x401, vec![0; snapshot::element::BYTES]);
        let lock = Request::ItemFlags { item: ops::ItemSelector { instanced: true, instance: 0x401, index: -1 }, flags: 1 };
        handle(&mut s, &lock, &[]).unwrap();
        assert_eq!(s.log, vec![snapshot::Touch::Profile]);
        let before = s.clone();
        let bad = Request::Infuse { target: 0x401, node: 0, source: 0x401 };
        assert!(handle(&mut s, &bad, &[]).is_err());
        assert_eq!(s, before);
        handle(&mut s, &Request::UnsealBook { book: 1 }, &[]).unwrap();
        assert_eq!(s.log, vec![snapshot::Touch::Profile], "an unseal pushes nothing");
    }

    #[test]
    fn a_stack_items_use_takes_one_only_with_the_knob() {
        let stack = ops::ItemSelector { instanced: false, instance: 0, index: 714 };
        let gear = ops::ItemSelector { instanced: true, instance: 0x401, index: -1 };
        // Keep the expected content indices independent of the production allowlist.
        for content in [714_u16, 716, 718] {
            let synthesis = ops::ItemSelector { index: content as i16, ..stack };
            for held in [1, 4, 5] {
                assert!(stack_use(&synthesis, held, true), "synthesis {content}: the last field is the count held, not an action");
            }
            assert!(!stack_use(&synthesis, 0, true));
            assert!(!stack_use(&synthesis, 1, false), "off: as before");
            let mut s = snapshot();
            assert!(use_one(&mut s, &synthesis).is_err(), "an empty stack refuses");
            s.give(content, 3, 99).unwrap();
            use_one(&mut s, &synthesis).unwrap();
            assert_eq!(s.quantity(content), 2, "synthesis {content}");
        }
        assert!(stack_use(&ops::ItemSelector { index: 889, ..stack }, 7, true), "a Mote of Light");
        assert!(!stack_use(&ops::ItemSelector { index: 715, ..stack }, 1, true), "another consumable is left alone");
        assert!(stack_use(&ops::ItemSelector { index: 7458, ..stack }, 3, true), "a Treasure of Ages");
        assert!(!stack_use(&gear, 1, true), "an instance stays the dismantle path");
    }

    /// This thread's store, with a decoded profile. None without the executable, which the codec needs.
    fn test_store() -> Option<&'static std::sync::Mutex<crate::player_store::Store>> {
        use crate::player_store::{Identity, Sources, Store, TEST_STORE};
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| std::path::Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return None;
        }
        let id = Identity { account: 0xD101_0000_0BBB_A001, character: 0xD101_0000_0BBB_A101, profile: 0xD101_0000_0BBB_A201 };
        let mut store = Store::in_memory(id, &Sources::default());
        store.chr_mut().profile_object = Some(snapshot().profile);
        let m: &'static _ = Box::leak(Box::new(std::sync::Mutex::new(store)));
        TEST_STORE.with(|t| t.set(Some(m)));
        Some(m)
    }

    /// The whole request: one Mote is gone and its experience is in the save.
    #[test]
    fn a_mote_is_used_and_its_experience_saved() {
        if test_store().is_none() { return }
        let before = store_io::load(&[], 0).unwrap();
        let mut seeded = before.clone();
        seeded.give(MOTE as u16, 2, 99).unwrap();
        store_io::commit(&before, &seeded, "seed").unwrap();
        let served = answer(402, Job::Consume(ops::ItemSelector { instanced: false, instance: 0, index: MOTE }), 5);
        assert!(served.committed.is_some(), "{}", served.what);
        let after = store_io::load(&[], 0).unwrap();
        assert_eq!(after.quantity(MOTE as u16), 1);
        let mut spent = seeded.clone();
        spent.take(MOTE as u16, 1).unwrap();
        assert_ne!(after.profile, spent.profile, "more than the Mote's removal: {}", served.what);
    }

    /// A purchase, a claim or a kill works on a copy of the save and writes it back: a request that arrives meanwhile
    /// waits for that save and starts from it, and one that can't get its turn changes nothing.
    #[test]
    fn a_request_waits_for_the_save_in_progress() {
        use crate::rewards::enemy_drops;
        let Some(m) = test_store() else { return };
        let before = store_io::load(&[], 0).unwrap();
        let mut seeded = before.clone();
        seeded.give(7458, 2, 99).unwrap();
        store_io::commit(&before, &seeded, "seed").unwrap();
        let open = || answer(402, Job::Consume(ops::ItemSelector { instanced: false, instance: 0, index: 7458 }), 5);
        let (held, go) = (std::sync::Barrier::new(2), std::sync::Barrier::new(2));
        std::thread::scope(|t| {
            t.spawn(|| {
                let op = crate::vendor::between_ops();
                let mut copy = m.lock().unwrap().chr().profile_object.clone().unwrap();
                held.wait();
                std::thread::sleep(std::time::Duration::from_millis(300));
                enemy_drops::add(&mut copy, 7458, 0x8000_0001, 7).unwrap();
                m.lock().unwrap().chr_mut().profile_object = Some(copy);
                crate::vendor::save_turn_over(); // saved: the rest of the op waits for the client
                go.wait();
                drop(op);
            });
            held.wait();
            let ran = open().push.is_some();
            go.wait(); // before the assert: a failed one would leave the other thread waiting for ever
            assert!(ran, "it ran while the op still waited for the client");
        });
        let mut kept = m.lock().unwrap().chr().profile_object.clone().unwrap();
        assert!(enemy_drops::clear(&mut kept), "the op's change is still there");
        assert_eq!(store_io::load(&[], 0).unwrap().quantity(7458), 1, "and so is the request's");

        // As a player of its own: the tests that run beside this one must not wait for the five seconds too.
        let own = Some(crate::player_store::Identity { account: 0xD101_0000_0BBB_B001, character: 0xD101_0000_0BBB_B101, profile: 0xD101_0000_0BBB_B201 });
        std::thread::scope(|t| {
            t.spawn(|| {
                crate::players::run_as(own, || {
                    let _op = crate::vendor::between_ops();
                    held.wait();
                    go.wait();
                })
            });
            held.wait();
            let refused = crate::players::run_as(own, open).push.is_none();
            go.wait();
            assert!(refused, "no turn in five seconds: refused");
        });
        assert_eq!(store_io::load(&[], 0).unwrap().quantity(7458), 1);
        crate::player_store::TEST_STORE.with(|t| t.set(None));
    }

    /// Two opens back to back, each delivered as `serve`'s caller does: the second starts from the
    /// first's profile. The codec needs the executable.
    #[test]
    fn two_quick_opens_keep_both_prizes() {
        use crate::player_store::TEST_STORE;
        if test_store().is_none() {
            return;
        }
        let before = store_io::load(&[], 0).unwrap();
        let mut seeded = before.clone();
        seeded.give(7458, 2, 99).unwrap();
        // Not delivered: a push that fails loses nothing, and pays nothing twice.
        store_io::commit(&before, &seeded, "seed").unwrap();
        assert_eq!(store_io::load(&[], 0).unwrap().quantity(7458), 2);
        let bag = ops::ItemSelector { instanced: false, instance: 0, index: 7458 };
        // What is held besides the bags, by content.
        let held = || {
            let s = store_io::load(&[], 0).unwrap();
            let mut h: std::collections::BTreeMap<u16, u32> = Default::default();
            let profile = (0..snapshot::PROFILE_SLOTS).map(|n| s.profile_slot(n)).map(|e| (e.0, e.2));
            for (c, q) in profile.chain(s.account.values().copied()).filter(|e| e.0 != 0xFFFF && e.0 != 7458) {
                *h.entry(c).or_default() += q;
            }
            (h, s.quantity(7458))
        };
        let open = || {
            let served = answer(402, Job::Consume(bag), 5);
            assert!(served.push.is_some(), "{}", served.what);
            served.delivered();
        };
        open();
        let (first, _) = held();
        open();
        let (second, bags) = held();
        TEST_STORE.with(|t| t.set(None));
        assert!(first.iter().all(|(c, q)| second.get(c).is_some_and(|n| n >= q)), "the first prize stayed: {first:?} {second:?}");
        assert!(second.values().sum::<u32>() > first.values().sum::<u32>(), "the second came too: {first:?} {second:?}");
        assert_eq!(bags, 0);
    }

    #[test]
    fn nothing_is_served_with_the_gates_off() {
        // The test environment sets neither D1_SOCIAL, D1_REWARDS nor D1_STORE.
        for id in [402, 406, 801, 802, 804, 904, 1801, 1802, 1803] {
            assert!(serve(id, &[0; 32], Some(5)).is_none(), "{id}");
        }
    }
}
