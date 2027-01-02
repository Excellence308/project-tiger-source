// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! The **minimum authoritative Activity State** - explicitly not a Lua interpreter and not a
//! mission script.
//!
//! ## What "minimum" means here
//!
//! The client's own lifecycle (`historicaldocs/design/activity-host-contract.md` §3, state enum `0x18F8640`) is:
//!
//! ```text
//! … create client → connect to BAP → wait all session peers establish
//!   → send  8 request_activity_host   (session host ONLY; arrives as BAP message 6)
//!   → wait 10 start_activity_host_response  (injected by the BAP message-7 handler)
//!   → wait host identifier
//!   → send  3 join_request
//!   → wait  4 join_result
//!   → wait  0 entity_slots_allocated        ⭐ the entity-index gate
//!   → establish client → ok
//! ```
//!
//! Everything after `→ ok` is the Mission Script, and we do not have it. So this state machine
//! implements **exactly four obligations**, the ones between `join_request` and `ok`:
//!
//! 1. Accept the join and hand out the lease ([`crate::messages::JoinResult`]).
//! 2. Grant entity indices - ⭐ **unsolicited, the whole pool** ([`crate::entity`]).
//! 3. Publish an Activity State blob so the world has one ([`crate::messages::GlobalActivityState`]).
//! 4. ⭐ Replicate the membership ([`crate::messages::ReplicateMembership`]) - one member, the
//!    client, echoed out of its own `join_request`.
//! 5. Hold the lease: track the keepalive and evict on silence.
//!
//! ⭐⭐ **1-4 all go out on the join, together.** `FUN_00298EF0` is a conjunction of six live flags,
//! four of which are these messages, and **nothing ever asks for udt 0, udt 1 or udt 11**. Run
//! `20260808-234535-CODEC-LIVE2` sent two of the four and the client sat at
//! `[AC … CON-Y EST-N AH->0 MEM-0]` for 22 s before timing out; that measurement is what this
//! ordering answers.
//!
//! It deliberately does **not** implement: reservations beyond accepting them, membership
//! replication beyond a single local peer, the mask query/reset/abdicate sub-protocol, sensors,
//! script state, or incidents. Each of those is a real part of the protocol; none of them is on
//! the path from `join_request` to `ok` for a **solo fireteam**, which is one peer - ourselves.
//!
//! ## ⛔ The honest outcome, again, because this is the file people will read
//!
//! Satisfying all four gets a loaded world with **no spawns, no encounters and no objectives**. The
//! 1,712-byte Activity State we publish is a valid description of an activity in which nothing has
//! been scheduled, because scheduling is what the missing Lua does.
//!
//! ## ✅ It can run - 2026-08-08
//!
//! > ⛔ **RETRACTED, IN PLACE.** This said *"And it cannot run yet … the default implementation
//! > refuses."* [`crate::codec::SchemaCodec`] is implemented: it runs the client's own
//! > `FUN_002A4090`/`FUN_002A4140`. [`ActivityInstance`] is still driven by **decoded structs** -
//! > that separation is right and unchanged - but the decode now happens.

use std::time::{Duration, Instant};

/// Which activity-host ids are served by a live connection, process-wide. A public session the
/// client reported is carried by a public-instance host (its own connection, with its own id under
/// `D1_AH_DISTINCT_HOST_IDS`); once that connection is gone the session is gone with it, and the
/// mission host must stop advertising it. `live` counts the instances presenting an id (without
/// distinct ids every connection presents the same one); `ended` holds ids whose last instance
/// has dropped. An id never seen here (the client named a host this process never served) counts
/// as live: only a host we saw end is treated as gone.
struct LiveHosts {
    live: Vec<(u64, usize)>,
    ended: std::collections::VecDeque<u64>,
}

/// How many ended host ids are remembered; the oldest is dropped past this. A bound we chose, not
/// from the game. An evicted id counts as live again, which only matters for a session on that
/// host that was forgotten long ago.
const ENDED_HOSTS_CAP: usize = 4096;

/// How often `incident_due` probes the control file (the listener calls it after every frame).
const CONTROL_POLL_EVERY: Duration = Duration::from_millis(250);
/// Most `clients` builds (one thread each) that may run at once; more lines are ignored with a warning.
const MAX_CONTROL_BUILDS: usize = 4;

impl LiveHosts {
    fn mark_ended(&mut self, id: u64) {
        if self.ended.len() >= ENDED_HOSTS_CAP {
            self.ended.pop_front();
        }
        self.ended.push_back(id);
    }
}

static LIVE_HOSTS: std::sync::Mutex<LiveHosts> =
    std::sync::Mutex::new(LiveHosts { live: Vec::new(), ended: std::collections::VecDeque::new() });

fn live_hosts() -> std::sync::MutexGuard<'static, LiveHosts> {
    LIVE_HOSTS.lock().unwrap_or_else(|e| e.into_inner())
}

/// An instance's claim on its activity-host id: registered when it starts presenting the id,
/// released when the instance drops (its connection closed or ended) or presents another id.
#[derive(Debug)]
struct LiveHost {
    id: u64,
    /// Whether the id was already ended when this claim was made.
    was_ended: bool,
    /// Set when the instance moves to another id: releasing then is not the host ending.
    moved_on: bool,
}

impl LiveHost {
    fn new(id: u64) -> Self {
        let mut h = live_hosts();
        let was_ended = h.ended.contains(&id);
        h.ended.retain(|&e| e != id);
        match h.live.iter_mut().find(|(i, _)| *i == id) {
            Some((_, n)) => *n += 1,
            None => h.live.push((id, 1)),
        }
        Self { id, was_ended, moved_on: false }
    }

    /// True once this process has seen `id`'s last instance end (and none has started since).
    fn has_ended(id: u64) -> bool {
        live_hosts().ended.contains(&id)
    }
}

impl Drop for LiveHost {
    fn drop(&mut self) {
        let mut h = live_hosts();
        if let Some(pos) = h.live.iter().position(|(i, _)| *i == self.id) {
            h.live[pos].1 -= 1;
            if h.live[pos].1 == 0 {
                h.live.swap_remove(pos);
                if !self.moved_on || self.was_ended {
                    h.mark_ended(self.id);
                }
            }
        }
    }
}

use crate::entity::{EntitySlotAllocator, EntitySlotMask};
use crate::messages::{
    AhMessage, ClientMessage, GlobalActivityState, JoinResult, ReplicateMembership,
};
use crate::push::AhPush;

/// Where one activity instance is in its life.
///
/// Named for *our* obligations, not mirrored from the client's 39-entry enum - mirroring an enum
/// we do not drive would assert a correspondence we have not established.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum InstanceState {
    /// An id and a session id exist; nobody has connected.
    Allocated,
    /// A client is connected and has not sent `join_request` yet.
    Connected,
    /// We accepted a join. The lease is running.
    Joined,
    /// Entity indices have been granted and the Activity State published. This is as far as a stub
    /// Activity Host can take the client, and the client's own next step is `establish client → ok`.
    Live,
    /// The lease expired or the client reported a connectivity failure.
    Evicted { reason: EvictionReason },
}

/// ⭐⭐ **THE LEASE, MEASURED - and it runs the other way round from the keepalive.**
///
/// Run `20260809-054417-RUNG33-BYPASS` established the session, pushed all four messages, then
/// went silent while the client sent `udt 15 activity_client_keepalive_request` every two seconds.
/// Twenty seconds later the client tore the connection down and reported
/// `error.private_activity_host_host_crashed`. Its own line:
///
/// ```text
/// world_controller:activity_manager: [PRIVATE CURRENT] Lost connection to activity host
///   (possible crash) (last received 20626 ms > timeout (20000 + 500) ms).
/// ```
///
/// The predicate is `FUN_0075E440`'s, and every term is named at the instruction:
///
/// ```c
/// grace   = FUN_001DB260();                    // the "+ %lld"      -> 500   observed
/// timeout = *(int*)(FUN_0034D8D0() + 0x28);    // the "%d"          -> 20000 observed
/// idle    = FUN_0029CA00(ac);                  // ⭐ ms since we last SENT
/// if (timeout + grace <= idle) { …; *status = 0x24; }   // 36 = error_host_crashed
/// ```
///
/// and `FUN_0029CA00` is `now - ac->messaging->vfunc[5]()`, where `vfunc[5]` (`0x594540`) is
/// `mov edi,[rdi+0x7c]; jmp 0x559A30` - the BAP **connection index**, into a function that returns
/// `*(u64*)(conn + 0x1EF8)`. That is the *same* field the BAP manager's drought line renders as
/// `[received … last %lld ms ago]` (`FUN_00B2CC90` reads `conn + 0x1EF8`). ⭐ **Two readers, one
/// field** - and the run's own drought line agreed: `OUT FAH … received 7 messages … last 20362 ms
/// ago`.
///
/// ⇒ **Nothing "answers" a keepalive.** `udt 16 activity_client_keepalive_response` has no client
/// handler and never did. What holds the session open is the Activity Host **transmitting
/// something, anything, on the AH connection** more often than this.
pub const HOST_SILENCE_LIMIT_MS: u64 = 20_000 + 500;

/// ⭐ The client's drought line: when the activity-host connection has received nothing for this
/// long, the client prints its `investment_bap_manager:drought` report and warns. Measured in run
/// sense126 (2 November 2026): 68 of its 71 drought reports had that connection idle 5 s, the rest
/// 10-12 s, never less. The heartbeat must stay well under it.
pub const CLIENT_DROUGHT_WARN_MS: u64 = 5_000;

/// Why we stopped hosting.
///
/// `[R]` The client has an 11-entry `activity_host_boot_reason` table (`0x263CF30`, fn `0x2A4BB0`)
/// - `none · debug-command · debug-command-no-rejoin · session-lock-timeout ·
/// ambassador-revocation-ack-timeout · disconnect · connectivity-failure · inactivity-timeout ·
/// session-split · world-server-connectivity-failure · world-server-validation-failure`. These two
/// are the only ones a stub can legitimately reach; the rest are named there so nobody invents a
/// twelfth.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum EvictionReason {
    /// The keepalive lease lapsed. Maps to the client's `inactivity-timeout`.
    InactivityTimeout,
    /// The client told us (`udt 35 connectivity_failure`).
    ConnectivityFailure,
    /// ⭐ The client sent `udt 14 peer_leave_request`. **A consequence, never a cause.** In the run
    /// that named it, it arrived 0.3 s *after* the client had already declared the host crashed -
    /// so an Activity Host that "implements" it is answering the funeral notice. If the host
    /// heartbeat below is working, this never arrives at all.
    ClientLeft,
}

/// ⭐ `D1_AH_ACTIVITY_OPTIONS=INDEX:HASH=VALUE[,...]`: activity options served in the
/// `global_activity_state` of activity INDEX (VALUE `true`, `false` or a decimal int). E.g.
/// `164:0xb3c6f690=true`: the option the client's Ghost spawn gate (`0x741af0`) reads, F54
/// (notes/ps4-56578-ghost-option-2026-11-08.md). Unparsable entries are skipped with a warning.
pub fn parse_activity_options(text: &str) -> std::collections::HashMap<u16, Vec<(u32, crate::messages::OptionValue)>> {
    use crate::messages::OptionValue;
    let mut out: std::collections::HashMap<u16, Vec<(u32, OptionValue)>> = std::collections::HashMap::new();
    for item in text.split(',').map(str::trim).filter(|t| !t.is_empty()) {
        let parsed = (|| {
            let (index, rest) = item.split_once(':')?;
            let (name, value) = rest.split_once('=')?;
            let index: u16 = index.trim().parse().ok()?;
            let name = u32::from_str_radix(name.trim().trim_start_matches("0x"), 16).ok()?;
            let value = match value.trim() {
                "true" => OptionValue::Bool(true),
                "false" => OptionValue::Bool(false),
                v => OptionValue::Int(v.parse().ok()?),
            };
            Some((index, name, value))
        })();
        match parsed {
            Some((index, name, value)) => out.entry(index).or_default().push((name, value)),
            None => tracing::warn!("D1_AH_ACTIVITY_OPTIONS: skipped {item:?} (want INDEX:HASH=true|false|INT)"),
        }
    }
    out
}

fn activity_options(index: u16) -> &'static [(u32, crate::messages::OptionValue)] {
    static OPTIONS: std::sync::OnceLock<std::collections::HashMap<u16, Vec<(u32, crate::messages::OptionValue)>>> =
        std::sync::OnceLock::new();
    OPTIONS
        .get_or_init(|| std::env::var("D1_AH_ACTIVITY_OPTIONS").map(|t| parse_activity_options(&t)).unwrap_or_default())
        .get(&index)
        .map_or(&[], Vec::as_slice)
}

/// ⭐ One timed mission step (`D1_AH_MISSION_STEPS`): from `at` after the first sensor frame, serve
/// these object states (prebuilt for both spawn teams) and, if set, move the player to `region`
/// (the host teleport, carried by the next global-state publish).
#[derive(Debug, Clone)]
pub struct MissionStep {
    pub when: StepWhen,
    pub team0: Vec<u8>,
    pub team_minus1: Vec<u8>,
    /// Rebuilds both frames with the joined player's key in the list's player bundle. `None`: the
    /// list values no bundle.
    pub personal: Option<PersonalFrames>,
    pub region: Option<u32>,
    /// ⭐ An incident the host sends when the step fires (`incident=TYPE:BODYHEX` on the steps
    /// line): udt 18 is also AH → client. E.g. 1504, the world-loot drop that announces the
    /// starter rifle in The Breach (body = a `0x80800CB6` object).
    pub incident: Option<(u32, Vec<u8>)>,
    /// ⭐ `complete=HASH:TYPE:TYPE2:PLACE[:gameplay]` on the steps line: the `activity_complete`
    /// chain and its `0x80800595` body (`completion.rs`) go out when the step fires. The script
    /// bridge sends it when its scripts complete; a cinematic served by a step schedule (bridge
    /// off: The Awoken, the reveal, The Speaker) had no completion at all.
    pub complete: Option<StepCompletion>,
    /// The lifetime phase the step's list sets (`@phase`), if any. A cinematic's 8 ends it for the
    /// client: then the store clears the current activity (`ended`), as the script bridge does.
    pub lifetime: Option<i8>,
    /// ⭐ `results=LIST` on the steps line (its sensor group, the list's path): this step's list again with the results board,
    /// written for the joined player when the step fires ([`crate::scoreboard_rows::MissionResult`]). It replaces the step's
    /// list as soon as it is built.
    pub results: Option<(u32, String)>,
}

/// The activity a step completes: its manifest hashes (as the script bridge's activity table names
/// them) and how it ends.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct StepCompletion {
    pub hashes: crate::completion::ActivityHashes,
    pub end: crate::row_encoders::EndKind,
    /// ⭐ `next=INDEX:HASH` on the steps line: the activity the completed one hands off to, as its
    /// row in the script bridge's activity table names it (cine_reveal 165 -> the Tower,
    /// `0:0x8ae8da69`). The store records it (`activity_hand_off`, a `handoff` line) right after
    /// the completion, as the script bridge's `reward` does for a scripted activity.
    pub next: Option<(u16, u32)>,
}

impl StepCompletion {
    /// `HASH:TYPE:TYPE2:PLACE` (hex, `0x` optional) and an optional `:gameplay` (else cinematic).
    pub fn parse(v: &str) -> Option<Self> {
        let f: Vec<&str> = v.split(':').collect();
        let hex = |t: &str| u32::from_str_radix(t.trim_start_matches("0x"), 16).ok();
        let end = match f.get(4).copied() {
            None | Some("cinematic") => crate::row_encoders::EndKind::Cinematic,
            Some("gameplay") => crate::row_encoders::EndKind::Gameplay,
            Some(_) => return None,
        };
        if !(4..=5).contains(&f.len()) {
            return None;
        }
        Some(Self {
            hashes: crate::completion::ActivityHashes { activity: hex(f[0])?, kind: hex(f[1])?, kind2: hex(f[2])?, place: hex(f[3])? },
            end,
            next: None,
        })
    }

    /// `INDEX:HASH` (decimal index, hex hash): the activity a completion hands off to.
    pub fn parse_next(v: &str) -> Option<(u16, u32)> {
        let (index, hash) = v.split_once(':')?;
        Some((index.parse().ok()?, u32::from_str_radix(hash.trim_start_matches("0x"), 16).ok()?))
    }
}

/// When a [`MissionStep`] fires. Steps fire in order, one after another.
#[derive(Debug, Clone, PartialEq)]
pub enum StepWhen {
    /// `N`: N seconds after the first sensor frame.
    At(Duration),
    /// `+N`: N seconds after the previous step.
    AfterPrevious(Duration),
    /// `~N`: the same, but left out when the client gets past the trigger of the step after it first (the Ghost's
    /// words to a player who dawdles).
    IfWaiting(Duration),
    /// `@T[,T2..]|N`: when the client reports one of the incident types (udt 18), or N seconds
    /// after the previous step if it never does. 56578: 2681 = a cinematic started, 891 = one
    /// stopped, 1726 = the player asked to skip it (the host decides; the client keeps playing).
    /// Incidents within [`ActivityInstance::INCIDENT_ECHO`] of the previous step are the client
    /// echoing that step's own changes and do not count. Up to four types.
    OnIncident { incidents: [u32; 4], timeout: Duration },
    /// `%S|N`: when the client reports slice set S as CURRENT (udt 21), or N seconds after the
    /// previous step. A walk into another bubble (a z-leg) switches on the client's own; this is
    /// the 01.24 mission's `{"on": {"type": 21, "slice_set": 24}}` (The Breach).
    OnSlice { slice: u32, timeout: Duration },
    /// `~|N`: when the client sends its first own report (udt 6) after the previous step, or N seconds after that step.
    /// Of the host's lists it only answers those it took, so for a step whose list the client gets while it still loads,
    /// this is the first sign that its player stands in the world (A Guardian Rises, 56578: 0.2 s after
    /// `activity:in_world`, 9.6 s after it reports the slice set).
    OnReport { timeout: Duration },
    /// `^G/K/I|N`: when the client reports player trigger `G/K/I` (incident 3403 naming it, see
    /// [`trigger_report`]), or N seconds after the previous step. Each report is used once, so a
    /// trigger that fires before its step is due (two armed at once) still counts.
    OnTrigger { group: u32, kind: u8, index: u16, alternatives: Vec<(u32, u8, u16)>, until: Option<u32>, timeout: Duration },
    /// `&G:I/cookie/atoms/drop,...|N`: wait for the pilot reports and a minimum
    /// staging interval. A positive drop requires an acknowledged, finished unload.
    OnMembers { group: u32, members: Vec<(i16, i32, i32, i32)>, minimum: Duration },
    /// `?G:I,I,...|N`: keep the spawn request until every squad has
    /// reported at least one live actor and N seconds have elapsed.
    OnSquadsSeen { group: u32, cohort: Vec<i16>, minimum: Duration },
    /// `!G:I,I,...|N`: every explicitly named kind-1 squad must be observed alive then exactly
    /// zero in the current connection/world/generation. N is a diagnostic deadline, NEVER a
    /// success fallback. Missing/invalid observations and decoder backlog hold the step.
    /// A +I,I suffix names waves that block while active but need not spawn.
    OnSquadsCleared { group: u32, cohort: Vec<i16>, waves: Vec<i16>, timeout: Duration },
}

/// Every 64-bit `from` in `body`, at any bit offset, becomes `to`. A step file's incident names the
/// first activity host as its recipient; an instance with another id (`D1_AH_DISTINCT_HOST_IDS`) is
/// not that host, and the client takes no drop from it (the starter rifle never appeared).
fn readdress(body: &mut [u8], from: u64, to: u64) {
    let bit = |b: &[u8], i: usize| u64::from((b[i / 8] >> (7 - i % 8)) & 1);
    for at in 0..(body.len() * 8).saturating_sub(63) {
        if (0..64).fold(0, |v, k| v << 1 | bit(body, at + k)) == from {
            for k in 0..64 {
                let (i, mask) = ((at + k) / 8, 0x80 >> ((at + k) % 8));
                body[i] = if (to >> (63 - k)) & 1 == 1 { body[i] | mask } else { body[i] & !mask };
            }
        }
    }
}

/// A udt-18 struct image carrying one incident (see [`ActivityInstance::incident_due`]).
pub fn incident_image(incident: u32, body: &[u8]) -> Vec<u8> {
    let mut img = vec![0u8; 0x2CC];
    img[0..4].copy_from_slice(&1u32.to_le_bytes());
    img[4..8].copy_from_slice(&incident.to_le_bytes());
    let n = body.len().min(500);
    img[0xD4..0xD8].copy_from_slice(&(n as u32).to_le_bytes());
    img[0xD8..0xD8 + n].copy_from_slice(&body[..n]);
    img
}

/// `n` bits (at most 64) of an incident image's body (the bit buffer at `+0xD8`), from bit `at`, MSB first.
pub(crate) fn body_bits(image: &[u8], at: usize, n: usize) -> Option<u64> {
    let body = image.get(0xD8..)?;
    let mut v = 0u64;
    for k in at..at + n {
        v = (v << 1) | u64::from((body.get(k / 8)? >> (7 - k % 8)) & 1);
    }
    Some(v)
}

/// Whether an incident image's body holds `value` (32 bits at any bit, in either byte order).
pub fn body_holds(image: &[u8], value: u32) -> bool {
    let len = image.get(0xD4..0xD8).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()) as usize).min(500);
    (0..(len * 8).saturating_sub(31)).any(|at| body_bits(image, at, 32).is_some_and(|w| w as u32 == value || w as u32 == value.swap_bytes()))
}

/// The player key ([`crate::row_encoders::player_key_of_identity`]) of the player a kill chain's body names as the
/// killer, the u64 at body bit 627; `None` when no player made the kill. In a fireteam the physics host's
/// client reports everyone's kills, so the sender (body bit 35) is not the killer. Measured on 515 chains
/// of 26 hosted sessions (20 December): the sender's own id there in every solo kill.
pub fn kill_credit(image: &[u8]) -> Option<[u8; 8]> {
    let len = image.get(0xD4..0xD8).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()) as usize);
    (len * 8 >= 627 + 64).then(|| body_bits(image, 627, 64)).flatten().filter(|id| *id != 0).map(u64::to_be_bytes)
}

/// UDT 18 stores incident indices between the count and the payload length.
pub(crate) const INCIDENT_CAPACITY: u32 = (0xD4 - 4) / 4;

/// What a kill report says besides "a kill": its other incidents (weapon slot and type, the enemy's kind and race), as the
/// client lists them: up to 21 seen, room for 52. Which is which: `d1-responder`'s `investment/husk.rs`.
pub fn kill_facts(image: &[u8]) -> Vec<u32> {
    let n = image.get(..4).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap())).min(INCIDENT_CAPACITY) as usize;
    (1..=n).filter_map(|k| image.get(4 * k..4 * k + 4)).map(|b| u32::from_le_bytes(b.try_into().unwrap()))
        .filter(|i| ![ANY_KILL, KILL].contains(i)).collect()
}
/// The two incidents every kill report has (56578).
const ANY_KILL: u32 = 734;
const KILL: u32 = 1825;

/// The 32-bit serial a kill report starts with (body bits 0..31): the key of the loot the client draws
/// where that enemy died. Source: seen as the key of source-kind-5 records in captured live sessions of
/// build 51539; 56578 kill reports have it at the same place (table: notes/ps4-56578-blockers-2026-10-26.md).
pub fn incident_serial(image: &[u8]) -> Option<u32> {
    body_bits(image, 0, 32).map(|v| v as u32)
}

/// How many Orbs of Light a `player_created_orb` report is about: 1 to 7, the 31 bits behind the player's record (155 reports on our
/// servers, 1 January 2027: seven values, each with an incident of its own beside it). One for a body that has none.
pub fn incident_orbs(image: &[u8]) -> u32 {
    let len = image.get(0xD4..0xD8).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()) as usize);
    let made = (len * 8 >= INCIDENT_PLAYER_END + 31).then(|| body_bits(image, INCIDENT_PLAYER_END, 31)).flatten();
    made.filter(|n| (1..=7).contains(n)).unwrap_or(1) as u32
}

/// Runs `pay` if `conn` is the connection that counts this kill report, known by (reporting player, killer, serial). A client
/// holds two connections to this host (the mission host's and its public instance's) and patrol counts kills on both,
/// so the first to bring a report and get it counted (`pay` returns true) keeps it: one kill pays once.
// shortcut: both copies are taken to carry one serial and to come within a minute; if a lab run shows otherwise, key on
// what they do share
fn count_report(key: ([u8; 8], [u8; 8], u32), conn: Option<u64>, now: Instant, pay: impl FnOnce() -> bool) {
    type Counted = (([u8; 8], [u8; 8], u32), Option<u64>, Instant);
    static COUNTED: std::sync::Mutex<Vec<Counted>> = std::sync::Mutex::new(Vec::new());
    let mut counted = COUNTED.lock().unwrap_or_else(std::sync::PoisonError::into_inner);
    counted.retain(|c| now.saturating_duration_since(c.2) < Duration::from_secs(60));
    match counted.iter().find(|c| c.0 == key) {
        Some(c) if c.1 != conn => {}
        Some(_) => {
            pay();
        }
        None => {
            if pay() {
                counted.push((key, conn, now));
            }
        }
    }
}

/// The player key of the client that sent the report (the u64 at body bit 35).
pub fn incident_sender(image: &[u8]) -> Option<[u8; 8]> {
    body_bits(image, 35, 64).map(u64::to_be_bytes)
}

/// Where the player stands in an incident's body: after the head (`0x8080056F`: counter, a 3-bit kind, the sender) comes the
/// player's record (`0x80800D28`, 204 bits), which starts with the key.
const INCIDENT_PLAYER_AT: usize = 99;
const INCIDENT_PLAYER_END: usize = 303;

/// The player key a client's report about one player names (its body is the player metadata `0x80800854` or starts like it:
/// body selectors 3 and 15). `None` for a body that ends before the player's record does.
pub fn incident_player(image: &[u8]) -> Option<[u8; 8]> {
    let len = image.get(0xD4..0xD8).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()) as usize);
    let key = (len * 8 >= INCIDENT_PLAYER_END).then(|| body_bits(image, INCIDENT_PLAYER_AT, 64)).flatten()?;
    (key != 0).then(|| key.to_be_bytes())
}

/// Whose death a client's report tells (`player_died`): the u64 at body bit 937, the second of the two players a kill chain's
/// body has room for (the first, at 627, is the killer: [`kill_credit`]). At the same place in the deaths of hosted sessions
/// and of a fireteam's recording, where each client told its own player's.
pub fn incident_victim(image: &[u8]) -> Option<[u8; 8]> {
    player_at(image, 937)
}

/// Who stands again, by a client's report of a spawn or a revive (`player_spawned`, `player_resurrected`): the u64 at body
/// bit 102, in the same sessions.
pub fn incident_spawned(image: &[u8]) -> Option<[u8; 8]> {
    player_at(image, 102)
}

/// Whether a client tells of something one of its bots did: the bots play inside a member's game, which reports for them too. A kill
/// names its killer; anything else the player it is about, whose record follows the head.
// shortcut: the Orbs' and medals' own bodies (selectors 30 and 20) are taken to begin with that record as 3 and 15 do; read them in a
// recording if a bot's medal still counts
pub fn is_a_bots(image: &[u8]) -> bool {
    let kill = image.get(4..8).is_some_and(|b| [ANY_KILL, KILL].contains(&u32::from_le_bytes(b.try_into().unwrap())));
    let who = if kill { kill_credit(image) } else { player_at(image, INCIDENT_PLAYER_AT) };
    who.is_some_and(d1_mp::identity::is_bot_key)
}

fn player_at(image: &[u8], bit: usize) -> Option<[u8; 8]> {
    let len = image.get(0xD4..0xD8).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()) as usize);
    (len * 8 >= bit + 64).then(|| body_bits(image, bit, 64)).flatten().filter(|id| *id != 0).map(u64::to_be_bytes)
}

/// The player's record of a client's report about one player, as its 204 bits stand there (the last 4 are clear).
pub type PlayerRecord = [u8; 26];
const PLAYER_RECORD_BITS: usize = INCIDENT_PLAYER_END - INCIDENT_PLAYER_AT;

pub fn incident_player_record(image: &[u8]) -> Option<PlayerRecord> {
    incident_player(image)?;
    let mut record = PlayerRecord::default();
    for (n, byte) in record.iter_mut().enumerate() {
        let bits = (PLAYER_RECORD_BITS - 8 * n).min(8);
        *byte = (body_bits(image, INCIDENT_PLAYER_AT + 8 * n, bits)? as u8) << (8 - bits);
    }
    Some(record)
}

/// The body of an incident about one player that the host says itself: the head's 99 bits, then his record. `key` in place of
/// the record's own makes it the record of somebody the clients report nothing about.
pub fn player_incident_body(head: &[u8], record: &PlayerRecord, key: [u8; 8]) -> Vec<u8> {
    let mut record = *record;
    record[..8].copy_from_slice(&key);
    let bit = |b: &[u8], i: usize| b[i / 8] >> (7 - i % 8) & 1;
    let mut body = vec![0u8; INCIDENT_PLAYER_END.div_ceil(8)];
    for i in 0..INCIDENT_PLAYER_END {
        let set = if i < INCIDENT_PLAYER_AT { bit(head, i) } else { bit(&record, i - INCIDENT_PLAYER_AT) };
        body[i / 8] |= set << (7 - i % 8);
    }
    body
}

/// Where the object of an incident-3569 image stands (`0x80802F35` +0x50, three floats after the identifier).
pub fn interaction_place(image: &[u8]) -> Option<[f32; 3]> {
    let len = image.get(0xD4..0xD8).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()) as usize);
    let at = |i: usize| body_bits(image, INCIDENT_PLAYER_END + 32 + 32 * i, 32).map(|v| f32::from_bits(v as u32)).filter(|v| v.is_finite());
    (len * 8 >= INCIDENT_PLAYER_END + 128).then(|| Some([at(0)?, at(1)?, at(2)?])).flatten()
}

/// The client's `interaction` incident (56578 index 3569, name hash `0xE882D22F`).
pub const INCIDENT_INTERACTION: u32 = 3569;

/// The activities of type `ACTIVITY_TYPE_SOCIAL`: the Towers, the Reef, the Lighthouse, the Iron Temple. No script runs there
/// whose start the store hears of, so the join tells it of the arrival some quest steps wait for.
const SOCIAL_SPACES: [u16; 20] = [0, 1, 2, 3, 4, 5, 6, 7, 39, 40, 162, 383, 397, 398, 399, 550, 551, 552, 553, 554];
/// The client's `capture` incident (56578 index 1338, name hash `0x5AA6AA6D`): a zone to capture is full.
pub const INCIDENT_CAPTURE: u32 = 1338;
/// `vex_block_sacrifice`: a Vex gave himself up at a conflux.
const INCIDENT_SACRIFICE: u32 = 1412;

/// The identifier hash of the object an incident-3569 image reports used: the u32 at body bit
/// 303, MSB first, the same place incident 3403 names its trigger. Measured as message bit 330 on
/// the raw wire message; the decoded body (`+0xD8`) starts after the wire's 27-bit header (count
/// 5 bits, type 12, list flag 1, length 9), so message bit 330 = body bit 303. Two gh41 incidents
/// read the empty-name hash there. `None` for 0 and the empty-name hash (an unnamed object).
pub fn interaction_identifier(image: &[u8]) -> Option<u32> {
    let hash = body_bits(image, 303, 32)? as u32;
    (!matches!(hash, 0 | 0x811C_9DC5)).then_some(hash)
}

/// The player trigger an incident-3403 struct image names: its body (a bit buffer at `+0xD8`,
/// read MSB first) holds the trigger's name at bit 303: u32 group hash, the kind in 7 bits biased
/// by one, then the i16 index in offset binary (+0x8000) (run agr-breach13: `0x992BB471/0x1D/34`).
pub fn trigger_report(image: &[u8]) -> Option<(u32, u8, u16)> {
    let bits = |at: usize, n: usize| body_bits(image, at, n);
    let hash = bits(303, 32)? as u32;
    let kind = (bits(335, 7)? as u8).checked_sub(1)?;
    let index = u16::try_from(bits(342, 16)?.checked_sub(0x8000)?).ok()?;
    (!matches!(hash, 0 | 0x811C_9DC5)).then_some((hash, kind, index))
}

// The data in the actor B row is the client's acknowledgement of our orders.
// See sense::RowStateSense and the script bridge's ActorDropAck.
#[derive(Debug, Clone, Copy)]
struct MemberProgress {
    epoch: u64,
    cookie: i32,
    pc: i32,
    drop: i32,
    dropping: bool,
}

impl MemberProgress {
    fn read(epoch: u64, b: &[u8]) -> Option<Self> {
        let word = |at: usize| i32::from_le_bytes(b[at..at+4].try_into().unwrap());
        if b.len() < 0x46 || b[0x44] != 0 || word(0) != 1 { return None; }
        Some(Self { epoch, cookie: word(0x10), pc: word(12), drop: word(0x30), dropping: b[0x34] != 0 })
    }

    fn finished(&self, epoch: u64, cookie: i32, atoms: i32, drop: i32) -> bool {
        self.epoch == epoch && self.cookie == cookie && self.pc == atoms
            && (drop == 0 || (self.drop == drop && !self.dropping))
    }
}

impl StepWhen {
    /// Parse `N`, `+N`, `~N`, `@T|N`, `%S|N` or `~|N` (seconds may be fractional).
    pub fn parse(s: &str) -> Option<Self> {
        let secs = |t: &str| t.parse::<f32>().ok().and_then(|v| Duration::try_from_secs_f32(v).ok());
        if let Some(rest) = s.strip_prefix('&') {
            let (list, n) = rest.split_once('|')?;
            let (group, list) = list.split_once(':')?;
            let group = u32::from_str_radix(group.strip_prefix("0x")?, 16).ok()?;
            let mut members = Vec::new();
            for part in list.split(',') {
                let mut fields = part.split('/');
                let index = fields.next()?.parse::<i16>().ok()?;
                let cookie = fields.next()?.parse::<i32>().ok()?;
                let atoms = fields.next()?.parse::<i32>().ok()?;
                let drop = fields.next()?.parse::<i32>().ok()?;
                if fields.next().is_some() || index < 0 || cookie <= 0 || !(1..=32).contains(&atoms) || drop < 0 { return None; }
                members.push((index, cookie, atoms, drop));
            }
            return Some(Self::OnMembers { group, members, minimum: secs(n)? });
        }
        if let Some(rest) = s.strip_prefix('^') {
            let (name, n) = rest.split_once('|')?;
            let (name, until) = match name.split_once('>') {
                Some((name, end)) => (name, Some(end.parse().ok()?)),
                None => (name, None),
            };
            let num = |t: &str| {
                let t = t.trim();
                t.strip_prefix("0x").map_or_else(|| t.parse::<u32>().ok(), |h| u32::from_str_radix(h, 16).ok())
            };
            // ^G/K/I,G/K/I|N accepts either the waypoint or a named room volume.
            let mut names = name.split(',').map(|t| {
                let mut f = t.split('/');
                let key = (num(f.next()?)?, u8::try_from(num(f.next()?)?).ok()?, u16::try_from(num(f.next()?)?).ok()?);
                f.next().is_none().then_some(key)
            });
            let (group, kind, index) = names.next()??;
            let alternatives = names.collect::<Option<Vec<_>>>()?;
            return Some(Self::OnTrigger { group, until, kind, index, alternatives, timeout: if n == "hold" { Duration::MAX } else { secs(n)? } });
        }
        if let Some(rest) = s.strip_prefix('!').or_else(|| s.strip_prefix('?')) {
            let (name, n) = rest.split_once('|')?;
            let (group, members) = name.split_once(':')?;
            let group = group.trim();
            let group = group.strip_prefix("0x").map_or_else(|| group.parse().ok(), |h| u32::from_str_radix(h, 16).ok())?;
            if matches!(group, 0 | 0x811C_9DC5) { return None; }
            let (members, waves) = match members.split_once('+') {
                Some((core, extra)) if s.starts_with('!') => {
                    let mut waves = extra.split(',').map(|n| n.trim().parse::<i16>().ok())
                        .collect::<Option<Vec<_>>>()?;
                    waves.sort_unstable();
                    if waves.iter().any(|n| *n < 0) || waves.windows(2).any(|w| w[0] == w[1]) { return None; }
                    (core, waves)
                }
                Some(_) => return None,
                None => (members, Vec::new()),
            };
            let mut cohort = members.split(',').map(|s| s.trim().parse::<i16>().ok())
                .collect::<Option<Vec<_>>>()?;
            if cohort.is_empty() || cohort.iter().any(|n| *n < 0) { return None; }
            cohort.sort_unstable();
            if cohort.windows(2).any(|p| p[0] == p[1]) { return None; }
            if s.starts_with('?') {
                return Some(Self::OnSquadsSeen { group, cohort, minimum: secs(n)? });
            }
            if waves.iter().any(|n| cohort.contains(n)) { return None; }
            return Some(Self::OnSquadsCleared { group, cohort, waves, timeout: secs(n)? });
        }
        if let Some(n) = s.strip_prefix("~|") {
            return Some(Self::OnReport { timeout: secs(n)? });
        }
        if let Some(rest) = s.strip_prefix('%') {
            let (slice, n) = rest.split_once('|')?;
            return Some(Self::OnSlice { slice: slice.trim().parse().ok()?, timeout: secs(n)? });
        }
        if let Some(rest) = s.strip_prefix('@') {
            let (t, n) = rest.split_once('|')?;
            let mut incidents = [u32::MAX; 4];
            for (k, v) in t.split(',').enumerate() {
                *incidents.get_mut(k)? = v.trim().parse().ok()?;
            }
            return Some(Self::OnIncident { incidents, timeout: secs(n)? });
        }
        if let Some(rest) = s.strip_prefix('+') {
            return secs(rest).map(Self::AfterPrevious);
        }
        if let Some(rest) = s.strip_prefix('~') {
            return secs(rest).map(Self::IfWaiting);
        }
        secs(s).map(Self::At)
    }
}

/// One row of the per-activity world table: everything rung 33/34 and the spawn read that differs
/// per world, with the udt-5 sensor frame prebuilt for both spawn teams.
#[derive(Debug, Clone)]
pub struct ServedWorld {
    pub name: String,
    pub checksum: u32,
    pub bubble_count: u32,
    pub chosen: Vec<usize>,
    /// The slice-set id (`8 * bubble + n`) the mission starts in, or `None` for 0.
    pub start_region: Option<u32>,
    /// The world's public slice sets (`GeneratedWorlds::public_slice_sets`); empty when unknown
    /// (a `D1_AH_WORLD_TABLE` row).
    pub public_regions: Vec<u32>,
    pub team0: Vec<u8>,
    pub team_minus1: Vec<u8>,
    /// `D1_AH_WORLDS_PLAYER_BUNDLE`: rebuilds `(team0, team_minus1)` for the joining client's
    /// identity (40 bytes), with its player bundle valued. `None` = serve the frames above as built.
    pub personal: Option<PersonalFrames>,
    /// A social space whose frames carry an authority table: the same frames without it, for when
    /// several players share the space (#1306).
    pub cast: Option<CastFrames>,
    /// A Crucible map: [`Self::personal`]'s frames before play (lifetime 1), for a mode whose players must be in the world when
    /// it begins ([`crate::pvp_wire::CrucibleConn::waits_for_players`]).
    pub pregame: Option<PersonalFrames>,
}

/// See [`ServedWorld::cast`].
#[derive(Debug, Clone)]
pub struct CastFrames {
    /// The table the frames above carry.
    pub authority: d1_oracle::sensor::SensorAuthority,
    pub team0: Vec<u8>,
    pub team_minus1: Vec<u8>,
    pub personal: Option<PersonalFrames>,
    /// Its squads, each as before any game ran it ([`crate::row_encoders::fresh_squad`]).
    pub squads: std::sync::Arc<Vec<d1_oracle::sensor::SensorClientRef>>,
}

/// This connection's part of a social space's cast.
#[derive(Debug)]
struct Cast {
    authority: d1_oracle::sensor::SensorAuthority,
    /// The world's name, hashed: several activities are one social space.
    world: u64,
    /// Its list without the table.
    bare: Vec<u8>,
    /// The same for the other team (`ActivityInstance::player_team_sensed`).
    other_team: Vec<u8>,
    /// [`ActivityInstance::frames_installed`] at the join: a later frame is served as it is.
    installed: u64,
    /// The table last sent, cleared by each list.
    sent: Option<d1_oracle::sensor::SensorAuthority>,
    /// The table last logged: each list repeats the grant.
    logged: Option<d1_oracle::sensor::SensorAuthority>,
    squads: std::sync::Arc<Vec<d1_oracle::sensor::SensorClientRef>>,
}

/// Builds a generated world's two frames for one joining identity (`None`: it could not).
#[derive(Clone)]
pub struct PersonalFrames(pub std::sync::Arc<dyn Fn(&[u8]) -> Option<(Vec<u8>, Vec<u8>)> + Send + Sync>);

impl std::fmt::Debug for PersonalFrames {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str("PersonalFrames")
    }
}

/// Encodes a sensor-client list file into a frame for the given spawn team (`clients GROUP PATH`
/// control lines, see [`ActivityInstance::set_control_builder`]).
#[derive(Clone)]
pub struct ControlBuilder(pub std::sync::Arc<dyn Fn(u32, &str, i32, Option<crate::scoreboard_rows::MissionResult>) -> Result<Vec<u8>, String> + Send + Sync>);

#[derive(Debug)]
enum ControlFrames {
    Clients(Vec<u8>),
    Postgame { board: Option<Vec<u8>>, phase: Vec<u8> },
}

#[derive(Debug)]
struct PendingResults {
    board: Option<Vec<u8>>,
    phase: Vec<u8>,
    first_send: Option<Instant>,
    generation: u64,
}

impl std::fmt::Debug for ControlBuilder {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str("ControlBuilder")
    }
}

/// One activity instance, authoritative over its own Activity State.
#[derive(Debug)]
pub struct ActivityInstance {
    ah_id: u64,
    /// This instance's claim on `ah_id` in the process-wide live-host set.
    live_host: LiveHost,
    /// `D1_AH_PUBLIC_PLAYER_MIRROR` (see `PublicHost::player_rows_sensed`).
    player_mirror: u8,
    session_id: String,
    state: InstanceState,
    entities: EntitySlotAllocator,
    replication_epoch: u8,
    /// What we told the client in `join_result+0x198`. The client has no default; this number is
    /// entirely ours.
    keepalive_interval: Duration,
    /// ⭐ **The eviction deadline lives server-side.** The client stores only the interval we gave
    /// it; it never learns how long we will wait. `[I]` from §9 of the contract doc - the three
    /// boot delays are runtime config at `FUN_0034DB20()+0x120/+0x128/+0x140` and their defaults
    /// are `[U]`. A generous multiple of the interval is the safe choice while that is unknown.
    lease: Duration,
    last_heard: Instant,
    /// Set once, when the Activity State has been published.
    published_state: bool,
    /// ⭐ Set once, when `11 replicate_membership` has gone out. Distinct from
    /// [`Self::published_state`] because the membership is the one push that can be *refused*
    /// (a `join_request` too short to carry an identity), and a run needs to be able to tell
    /// "we sent three of four" from "we sent four".
    published_membership: bool,
    /// ⭐ The activity name published in `global_activity_state+0x688`. Rung 31 reads it.
    /// `[U]` whether it must match the `act_*` world name the change-world command used - but they
    /// are the only two names in the system and assuming they differ would be the odder claim.
    activity_name: String,
    /// ⭐⭐ The `u16` published at `global_activity_state+0x680`, which is the **only** thing
    /// rung 33 uses to choose which activity's prerequisites to evaluate (`FUN_0078C770` →
    /// `FUN_007A7420` → `FUN_0054F410`). Default 0 = `activity_table[0]` = **"Tower"**, whose
    /// prerequisites are unmet - the `activity_failed_to_load_missing_dlc` of runs
    /// `20260809-054417` and `20260809-075545`, in one field.
    activity_index: u16,
    /// The activity this connection shows in Discord (`discord_status::announce`); dropped when it
    /// leaves or closes.
    presence: Option<crate::discord_status::Announced>,
    /// The connection's far end (`note_presence`), kept for the next join's status.
    presence_peer: String,
    /// ⭐⭐ The activity checksum published at `global_activity_state+0x5C`. `0` reproduces every
    /// run to date and is rejected by `FUN_00299100` with `Activity checksum mismatch!`.
    activity_checksum: u32,
    /// ⭐⭐ The bubble count published at `global_activity_state+0x10` (and the `0xFF` unchosen
    /// bytes at `+0x14`). `FUN_002A0320` runs right after the checksum passes and requires this to
    /// equal the world's scenario bubble count (`orbit` = 16). `0` = every run to date =
    /// `"invalid host activity state"`.
    bubble_count: u32,
    /// ⭐⭐ Which bubbles are published **chosen** (`0x00`) at `global_activity_state+0x14`; every
    /// other bubble stays `0xFF`. Empty = every bubble unchosen = the pre-2026-08-09 behaviour,
    /// which passes rung 33 and then guarantees rung 34's `error.sstm_slice_not_found` because the
    /// unchosen branch UNREGISTERS the region. `D1_AH_BUBBLE_CHOSEN` sets it.
    /// ⇒ `historicaldocs/design/slice-set-residency.md`.
    bubble_chosen: Vec<usize>,
    /// ⭐⭐ The **PAH-tabulated region** we publish in `replicate_membership+0x2E48`, slot 0.
    /// `None` = the pre-2026-08-09 behaviour: a 40-record array of zeros, which makes
    /// `FUN_007775B0` find nothing, leaves `sstm+0x490` at `-1`, and parks rung 34 on
    /// *"we do not yet have valid host-tabulated data for it. Waiting."* forever.
    /// `Some((region_id, peer_index, token))`. ⇒ `historicaldocs/design/rung34-task7.md`.
    pah_region: Option<(u32, usize, u8)>,
    /// The public sessions the client reported in its udt 21 slice-set records:
    /// `(region, session (0x84 bytes), that session's activity-host id)`, advertised in the
    /// region record when it names that region (see [`Self::track_public_session`]).
    public_sessions: Vec<(u32, Vec<u8>, u64)>,
    /// The served world's public slice sets (see [`ServedWorld::public_regions`]).
    public_regions: Vec<u32>,
    /// ⭐ The ambassador's matchmaking threshold for the PAH region record: (region, when the
    /// record first named it, reached). See [`Self::update_public_threshold`].
    public_threshold: Option<(u32, Instant, bool)>,
    /// The client's latest TARGET slice record state (udt 21 image `+0x158`, state byte at record
    /// `+0x11`): `(target index, state, when this pair was first seen)`. With
    /// `D1_AH_PUBLIC_RELEASE_ON_SEARCH=1` the ambassador wait still counts from the region's first
    /// naming, but the release is held until this shows the region with state 1 ("searching"). See [`Self::track_target_search`]. Source of "state 1 =
    /// searching": the live captures (Xbox 51539, test targets; private analysis of 56 captures,
    /// 14 Nov): the mission host never raised +0x19 for a region before the client's TARGET record
    /// showed state 1 for it, and every release followed one.
    target_search: Option<(u32, u8, Instant)>,
    /// ⭐ The client's own `join_request` struct image, kept because a state refresh has to
    /// re-publish the membership and a membership is an **echo** of exactly these bytes. Without it
    /// a refresh would have to fabricate an identity, which `state.rs` refuses to do anywhere else.
    join_request_image: Option<Vec<u8>>,
    /// ⭐⭐ When we last put a frame on this connection. The client's host-crash test reads
    /// **this** quantity, not the keepalive - see [`HOST_SILENCE_LIMIT_MS`].
    last_pushed: Instant,
    /// How long we may stay silent before speaking unprompted. Must be comfortably under
    /// [`HOST_SILENCE_LIMIT_MS`]; the default is a quarter of it.
    host_heartbeat: Duration,
    /// Counters for the run log.
    pub keepalives: u64,
    pub granted_batches: u64,
    /// ⭐ How many unprompted `global_activity_state` re-publications the heartbeat has made.
    pub heartbeats: u64,
    /// How many `udt 17 activity_client_request_state_refresh` the client asked for.
    pub state_refreshes: u64,
    /// ⭐⭐ The pre-built udt-5 `sensor_auth_update` wire frame that writes the activity lifetime
    /// phase. `None` unless the run set `D1_AH_SENSOR_PHASE`. Built ONCE at setup
    /// ([`crate::codec::SchemaCodec::build_sensor`]) so the ~4 s of oracle setup never lands on the
    /// send path. **Ships `synthetic-minimal`, off by default** - the post-pass dispatch is `[U]`
    /// until the live watch on `record+0x1AC` confirms it (task #4). ⇒ `design/activity-lifetime-state.md`.
    sensor_payload: Option<Vec<u8>>,
    /// ⭐ Per-activity spawn-bundle team: `(team-0 frame, team -1 frame, team-0 activity indices)`.
    /// The type-12 bundle's `A+0x38` must equal the player's team, which the client sets per
    /// activity type: a Private Match picks team 0, a story mission leaves -1. Chosen at each join
    /// from the activity index then in force (after [`Self::activity_follow`]).
    sensor_team_frames: Option<(Vec<u8>, Vec<u8>, std::collections::HashSet<u16>)>,
    /// ⭐ Per-activity WORLD: activity index -> the world served for it. Applied at each join from
    /// the activity index then in force, so one Activity Host serves whatever world the launched
    /// activity loads. See [`ServedWorld`].
    world_table: std::collections::HashMap<u16, ServedWorld>,
    /// ⭐ The served start region (`GlobalActivityState::START_REGION`), with its name hash.
    start_region: Option<(u32, u32)>,
    /// ⭐ The served world clock base in ms (`GlobalActivityState::TIME_BASE_MS`).
    time_base_ms: Option<u64>,
    /// The world tick period in ms for udt 2 `world_globals_state` (`D1_AH_WORLD_PERIOD_MS`).
    world_period_ms: Option<f32>,
    /// Answer the client's entity-slot abandon (udt 25) and purge request (26) as the live host
    /// did (`D1_AH_SLOT_HANDOVER=1`), and the counter the live host's answers carried.
    slot_handover: bool,
    slot_handover_seq: u8,
    /// ⭐ Timed mission steps per activity index, the clock start, and the step in force.
    mission_steps: std::collections::HashMap<u16, Vec<MissionStep>>,
    mission_t0: Option<Instant>,
    mission_step: Option<usize>,
    /// When the step in force fired, and every incident type the client reported, with its time.
    mission_step_at: Option<Instant>,
    incidents: Vec<(u32, Instant)>,
    /// When the client last sent a report of its own (udt 6), for [`StepWhen::OnReport`].
    last_report: Option<Instant>,
    /// The slice set the client last reported as current (udt 21), for [`StepWhen::OnSlice`].
    current_slice: Option<u32>,
    /// The client's transition token when it arrived in `current_slice`.
    current_slice_token: u8,
    /// The last udt-21 slice records logged (diagnostic, see `track_current_slice`).
    slice_records_seen: Option<(u32, u32, u32, u32, u8)>,
    /// Player-trigger reports (incident 3403) by name, and whether a step has used each.
    trigger_reports: Vec<((u32, u8, u16), bool)>,
    /// A dropped interaction (no mission bridge for the join's mission host) was logged.
    interaction_drop_logged: bool,
    /// `D1_AH_SCRIPTS_PUBLIC_INCIDENTS=1` (read once; tests set it with [`Self::set_public_incidents`]).
    public_incidents: bool,
    /// A whole-image incident delivery found no mission bridge (warned once).
    incidents_drop_logged: bool,
    /// `D1_AH_SCRIPTS_PUBLIC_SENSE` (read once): a public instance forwards its udt 6 counts.
    public_sense: bool,
    sense_drop_logged: bool,
    /// `D1_AH_SCRIPTS_READY_ON_SENSE`: the client's player-row senses on a public instance's
    /// connection (the mission bridge's own are tracked in the bridge).
    ready_on_sense: bool,
    public_row_sense: crate::script_bridge::PlayerRowTracker,
    ready_drop_logged: bool,
    /// The mission's routed rows could not be sent (logged once; then debug).
    routed_warn_logged: bool,
    /// The first re-send of the mission's rows after a full list was logged (the rest are debug).
    routed_resend_logged: bool,
    /// `D1_AH_SCRIPTS_INTERACTABLE=1` (read once; tests set it with [`Self::set_interactable`]).
    interactable: bool,
    /// `D1_AH_STEP_KILLS=1` (#1389): kills on a step-driven mission or on patrol pay kill XP (tests: [`Self::set_step_kills`]).
    step_kills: bool,
    /// A step-only host can forward rewards without starting a script sidecar.
    step_forwarder: Option<std::sync::Mutex<crate::reward_forward::GrantForwarder>>,
    /// F49: this run of a step-driven mission granted the loot cache's special weapon.
    step_special_weapon_granted: bool,
    /// `D1_AH_GATHER_REWARDS=1` (#1321), and the places paid since the player's last join.
    gather_rewards: bool,
    lighthouse_chest: crate::gather::LighthouseChest,
    gathered: std::collections::HashSet<[u32; 3]>,
    /// The Strange Coins the level 28 Prison's chests paid in this visit.
    prison_coins: u32,
    /// Connection/world-local observations. Decoder errors and backlog hold kill gates.
    member_progress: std::collections::HashMap<(u32, i16), MemberProgress>,
    rifle_requested: bool,
    squad_live: crate::sense::SquadObservations,
    /// Rows whose B this client was sent: its next report says only what differs ([`Self::take_told`]).
    told: Vec<crate::sense::ToldRow>,
    squad_hold_logged: Option<usize>,
    /// Host incidents waiting to be sent (see [`MissionStep::incident`]).
    pending_incidents: Vec<(u32, Vec<u8>)>,
    /// Whole udt-18 images waiting to be sent: a step's completion envelope ([`MissionStep::complete`]).
    pending_envelopes: Vec<Vec<u8>>,
    /// ⭐ `D1_AH_CONTROL_FILE`: lines `incident TYPE BODYHEX` queue host incidents on demand
    /// (the file is consumed: read, then deleted). A diagnostic lever, like the 01.24 control file.
    control_file: Option<std::path::PathBuf>,
    /// This connection's number (the `s=` of its log lines): what `clients@<n>` control lines name.
    conn_id: Option<u64>,
    /// When `incident_due` last probed the control file (see [`CONTROL_POLL_EVERY`]).
    last_control_poll: Option<Instant>,
    /// Builds the frame for a `clients GROUP PATH` control line.
    control_builder: Option<ControlBuilder>,
    /// `clients` frames being built off the tick: the client's own encoder takes seconds per squad
    /// state, and a 30-state list built on the tick held it for 32 s, long enough for the client to
    /// drop the activity host and relaunch the mission (run sense98).
    control_builds: Vec<(String, u64, std::sync::mpsc::Receiver<Result<ControlFrames, String>>)>,
    pending_results: Option<PendingResults>,
    step_score: crate::scoreboard_rows::MissionScore,
    /// Counts the frames mission steps and world swaps install. A `clients` build that finishes
    /// after one of those is stale and is not served: in run sense102 the route's garage list landed
    /// 16 s after the Divide's step and replaced it, and the Divide's squads never came.
    frames_installed: u64,
    /// ⭐ The host teleport in progress: (state, slice-set index, when it was asked).
    slice_request: Option<(u8, u32, Instant)>,
    /// The client reported the requested slice set as CURRENT (udt 21) since the request: it has
    /// arrived, and the request's state 3 is what ends the client's teleport.
    slice_arrived: bool,
    /// When the host first saw that arrival (the next poll after it): state 3 stays for
    /// `TELEPORT_DROP_AFTER` from here, so the arrived client sees it.
    slice_arrived_at: Option<Instant>,
    /// The script bridge has been told this teleport finished (once per request).
    slice_bridge_told: bool,
    /// `D1_AH_HOLD_STEPS_IN_SLICE_LOAD`: `Some(cap)` holds a due mission step while the client's
    /// slice-set transition is in flight, for at most `cap` (`D1_AH_HOLD_STEPS_MAX_S`).
    hold_steps_cap: Option<Duration>,
    /// `D1_AH_FOLLOW_PRIVATE_TARGET`: follow a slice target whose record carries the empty-name
    /// hash (every PRIVATE slice set) on a real index, as `track_current_slice` and
    /// `track_target_search` already read it.
    follow_private_target: bool,
    /// `D1_AH_SPAWN_TRANSITIONS` (see [`Self::set_spawn_transitions`]).
    spawn_transitions: bool,
    /// The script phase (FNV-1 of its name) whose move is under way: some name a spawn point of their own.
    spawn_phase: Option<u32>,
    /// The transition in flight: (the newest slice set the client targets, when the window opened).
    slice_load: Option<(u32, Instant)>,
    /// The mission step index that was due and is being held (it fires once the window closes).
    held_step: Option<usize>,
    /// Re-publish `replicate_membership` on the next poll (a teleport state changed).
    membership_dirty: bool,
    /// The wipe's world restart the last membership carried.
    restart_sent: Option<crate::script_bridge::WorldRestart>,
    /// How far the client's own game is with it (udt 21).
    client_restart: crate::script_bridge::ClientRestart,
    /// The client's last [`ReplicateMembership::CLIENT_TELEPORT_STATE`].
    teleport_state: u8,
    /// The client's answer to the last slice-set request ([`ReplicateMembership::MEMBER_REQUEST_TOKEN`]).
    request_token: u8,
    /// ⭐ The membership update number at image `+0x00` (the client's `MEM-%d`). The client's
    /// slice-set transition manager (56578 `0x778D60`) re-reads the PAH-tabulated region record
    /// only when this differs from the last one it processed (`sstm+0x3B0`), so every changed
    /// re-publish advances it. Join and udt-17 refresh re-send the same number.
    membership_update: u32,
    /// MP(H): the shared instance this connection is in (`D1_AH_SHARED_INSTANCES=1`; None = solo).
    group: Option<crate::group::GroupLink>,
    /// Set once the sensor frame has gone out, so it is sent exactly once per instance
    /// (send-once mode; see [`Self::set_sensor_repeat`] for the repeating mode).
    sensor_sent: bool,
    /// How many `sensor_auth_update` frames this instance has put on the wire (0 or 1 in
    /// send-once mode; unbounded in repeat mode).
    pub sensors_sent: u64,
    /// ⭐ Re-send interval for the sensor frame (`D1_AH_SENSOR_REPEAT_S`). `None` (default) keeps
    /// the send-once behavior. The once-after-Live send lands during world load, **before the
    /// content record exists**, and the applier drops it silently (task #4) - so a repeating send
    /// is how at least one copy arrives after the world is resident.
    sensor_repeat: Option<Duration>,
    /// When the sensor frame last went out (repeat mode pacing).
    sensor_last_sent: Option<Instant>,
    /// `D1_AH_SENSOR_PHASE_FILE`: a file naming the phase to send, re-read on every send, and one
    /// pre-built frame per allowed phase. An unreadable file or an unlisted phase falls back to
    /// [`Self::sensor_payload`]. Lets an operator step the lifetime phase during one live run.
    sensor_phase_file: Option<(std::path::PathBuf, std::collections::BTreeMap<i8, Vec<u8>>)>,
    /// ⭐ Follow the activity the client launched: a file holding the activity HASH (written by
    /// the responder from the kind-4 matchmaking key) and the build's activity table
    /// (hash -> index). Re-read on every join, so one Activity Host serves whatever was launched.
    activity_follow: Option<(std::path::PathBuf, std::collections::HashMap<u32, u16>)>,
    /// `D1_AH_LAB_START` as this join found it.
    lab_start: Option<LabStart>,
    /// Activity index -> hash as the game's table has them, before any remap.
    launched_hashes: std::collections::HashMap<u16, u32>,
    /// Strike playlist hash -> the activities it can be served as ([`crate::noworld::strike_playlists`]).
    strike_playlists: std::collections::HashMap<u32, Vec<u16>>,
    /// What this connection's join launched ([`Self::followed_activity_index`]).
    followed: Option<(u32, u16)>,
    /// The launched hashes `D1_AH_ACTIVITY_REMAP` publishes as another activity (a lab stand-in).
    activity_remaps: std::collections::HashSet<u32>,
    /// This join's launched hash, when a remap served another activity in its place.
    remapped_launch: Option<u32>,
    /// The Private Match game type launched, when `activity_index` is the map it plays on.
    launched_mode: Option<u16>,
    /// What each Crucible playlist of the Director can be, and what the launched one is on this host.
    playlist_entries: std::sync::Arc<crate::playlist_entries::PlaylistEntries>,
    playlist_entry: Option<crate::playlist_entries::Picked>,
    /// [`crate::content_options::enabled`].
    content_options: bool,
    /// What the launch says about its Crucible match beside the playlist.
    match_launched: crate::pvp::Launched,
    /// ⭐ `D1_AH_SENSOR_STAMP=1`: frame udt 5 as the live hosts did (see [`SensorStamp`]).
    /// `None` (default) keeps every frame as built: stamp 0, `init = 1`, no heartbeats.
    sensor_stamp: Option<SensorStamp>,
    /// ⭐ D1_AH_SCRIPTS=1 hook: the script bridge ([`crate::script_bridge`]). `None` (default)
    /// leaves the host as it was; a scripted activity's udt 5 stream is the bridge's.
    ///
    /// Stream O3: a handle to the bridge, shared by every connection of a shared instance
    /// ([`crate::shared_scripts`]); a connection of its own has a bridge of its own.
    script_bridge: Option<crate::shared_scripts::ScriptHandle>,
    /// The social space being served, when its cast can be shared ([`ServedWorld::cast`]).
    cast: Option<Cast>,
    /// Stream O3: the bridge's configuration, to join a shared instance's bridge at the join.
    script_config: Option<std::sync::Arc<crate::script_bridge::ScriptConfig>>,
    /// `D1_SANDBOX` is off and a `sandbox` control line came: said once.
    sandbox_warned: bool,
    /// Stream O3: the listener's bridges by shared-instance host (`D1_AH_SHARED_INSTANCES=1`).
    shared_scripts: Option<std::sync::Arc<crate::shared_scripts::SharedScripts>>,
    /// ── stream G hook ── `D1_AH_PUBLIC_HOST=1`: the public-bubble host role
    /// ([`crate::public_host`]). `None` (default) changes nothing.
    public: Option<crate::public_host::PublicHost>,
    /// D1: the Reef's ambient life (`social_ambient`), sent on the public instance's delta path.
    social_ambient: Option<crate::social_ambient::SocialAmbient>,
    /// The Tower's jukebox (`jukebox`), on the same path.
    jukebox: Option<crate::jukebox::Jukebox>,
    /// The Iron Temple's doors and fire (`temple`), on the same path.
    temple: Option<crate::temple::Temple>,
    /// For [`Self::own_list_held`]: the client reported a slice set since its join,
    in_world: bool,
    /// the list ([`Self::frames_installed`]) sent since it did, and how often,
    list_sends: (u64, u32),
    /// and the list it answered since its first send there.
    list_answered: Option<u64>,
    /// ── stream O2 hook ── the activity framework's run of the activity this instance serves
    /// ([`crate::activity_driver`]), when `D1_AH_ACTIVITY_FRAMEWORK` installed the framework and
    /// a definition runs the launched hash. `None` otherwise: nothing changes.
    run_driver: Option<crate::activity_driver::RunDriver>,
    /// The framework's "no definition" line was logged for this run (it logs once, not per join).
    framework_gap_logged: bool,
    /// The identities that joined (the run's players).
    framework_players: Vec<crate::rewards::CharacterRef>,
    /// ── stream R hook ── `D1_AH_CRUCIBLE=1`: this connection's part in a Crucible match
    /// ([`crate::pvp_wire`]). `None` (default) changes nothing; a connection whose activity is no
    /// Crucible map stays inactive and is served as before.
    crucible: Option<crate::pvp_wire::CrucibleConn>,
}

/// ⭐ The live hosts' udt 5 framing (The Speaker and The Awoken; notes/d1-live-speaker-timeline-
/// 2026-11-05.md, notes/ps4-56578-udt5-stamp-init-2026-11-05.md).
///
/// * Every frame carries a tick at 10 Hz. The client anchors its host clock on it (two
///   extrapolated, nondecreasing estimates) and does not reject old stamps. Ours counts from the
///   first frame stamped, near the join as live, and runs on across world installs; the PS4
///   runtime's own period is not yet verified, so this is not claimed to equal the live clock.
/// * Every frame we send is a full snapshot (every entry `fresh`), so every one carries
///   `init = 1`. The flag sets the client walker's one-shot latch that lets it consume entries;
///   repeating it is harmless, and nothing the client sends proves which world's latch is set (a
///   udt 6 can still arrive from the previous world), so it is never dropped. The live hosts' `init
///   = 0` frames were true deltas, which we do not build.
/// * After 3 s with no other udt 5, a 6-byte stamp-only heartbeat (gen, no authority table, stamp,
///   `init = 0`, no entry), as the live idle frames.
/// * A frame whose stamp bit is unknown is not sent (unstamped, it would re-anchor the client's
///   clock to 0); sends then back off for 3 s.
#[derive(Debug)]
pub struct SensorStamp {
    t0: Option<Instant>,
    last_sent: Option<Instant>,
    retry_after: Option<Instant>,
    idle: Duration,
}

impl SensorStamp {
    /// The live idle period: heartbeats at stamps 45, 75, 105, ... (3.0 s). Also the backoff after
    /// a frame could not be stamped.
    pub const HEARTBEAT: Duration = Duration::from_secs(3);
    /// Ours, while a public event's countdown is on the screen: between stamps the client's clock runs on at 30 ticks a
    /// second and then waits for ours, so its seconds go by in lumps of the time between two stamps.
    pub const EVENT_HEARTBEAT: Duration = Duration::from_secs(1);

    pub fn new() -> Self {
        Self {
            t0: None,
            last_sent: None,
            retry_after: None,
            idle: Self::HEARTBEAT,
        }
    }

    /// The 10 Hz tick at `now`, counted from the first call.
    pub fn tick(&mut self, now: Instant) -> u32 {
        let t0 = *self.t0.get_or_insert(now);
        (now.saturating_duration_since(t0).as_millis() / 100) as u32
    }

    /// [`Self::tick`] without starting the clock: 0 until the first call of that.
    fn at(&self, now: Instant) -> u32 {
        self.t0.map_or(0, |t0| (now.saturating_duration_since(t0).as_millis() / 100) as u32)
    }

    /// Whether a failed stamp is still backing sends off.
    pub fn backing_off(&self, now: Instant) -> bool {
        self.retry_after.is_some_and(|t| now < t)
    }

    /// Stamp `frame` for `now` (init set) with the stamp bit `measure` gives. On `Err` the frame is
    /// unchanged, must not be sent, and sends back off for `HEARTBEAT`.
    pub fn stamp(
        &mut self,
        frame: &mut [u8],
        now: Instant,
        measure: impl FnOnce(&[u8]) -> Result<usize, String>,
    ) -> Result<(), String> {
        self.stamp_init(frame, now, true, measure)
    }

    /// [`Self::stamp`] with the frame's `init` bit given (a delta is `init = 0`).
    pub fn stamp_init(
        &mut self,
        frame: &mut [u8],
        now: Instant,
        init: bool,
        measure: impl FnOnce(&[u8]) -> Result<usize, String>,
    ) -> Result<(), String> {
        let stamped = measure(frame).and_then(|bit| {
            let tick = self.tick(now);
            d1_oracle::sensor::set_frame_stamp(frame, bit, tick, init).map_err(|e| e.to_string())
        });
        match stamped {
            Ok(()) => {
                self.last_sent = Some(now);
                self.retry_after = None;
                Ok(())
            }
            Err(e) => {
                self.retry_after = Some(now + Self::HEARTBEAT);
                Err(e)
            }
        }
    }

    /// How long without a frame until a heartbeat: [`Self::HEARTBEAT`], or [`Self::EVENT_HEARTBEAT`] while an event is on.
    pub fn set_event(&mut self, on: bool) {
        self.idle = if on { Self::EVENT_HEARTBEAT } else { Self::HEARTBEAT };
    }

    /// A heartbeat, if that long has passed since the last stamped frame.
    pub fn heartbeat_due(&mut self, gen: u8, now: Instant) -> Option<Vec<u8>> {
        let last = self.last_sent?;
        if now.saturating_duration_since(last) < self.idle {
            return None;
        }
        self.last_sent = Some(now);
        Some(d1_oracle::sensor::heartbeat_frame(gen, self.tick(now)))
    }
}

impl Default for SensorStamp {
    fn default() -> Self {
        Self::new()
    }
}

impl ActivityInstance {
    /// How many keepalive intervals of silence before eviction. `[U]` - a choice, and a
    /// deliberately forgiving one, because evicting early looks identical to a crash.
    pub const LEASE_INTERVALS: u32 = 5;

    /// ⭐ The activity (the **MAP**) published in `global_activity_state+0x688` unless a caller
    /// overrides it. See [`crate::worlds::DEFAULT_WORLD`] for why it is `pvp_moonbase` and for the
    /// three scenario-record values that move with it.
    ///
    /// > ⛔ **CHANGED 2026-08-10.** This was `act_cosmo_m0_highway`, and paired with the other
    /// > defaults (index 0, checksum 0, bubble count 0, no chosen bubble, no slice token) it
    /// > published **every documented rung-33 and rung-34 wall at once**. Because the good values
    /// > lived only in the operator's shell and no launcher exported them, that default had already
    /// > silently shipped in runs that meant to use the good set. A default that reproduces every
    /// > known failure is not a neutral default.
    pub const DEFAULT_ACTIVITY_NAME: &'static str = crate::worlds::DEFAULT_WORLD.name;

    /// ⭐⭐ The **MODE** - the `u16` index into the client's 540-entry activity table published at
    /// `global_activity_state+0x680`.
    ///
    /// **407 = ELIMINATION**, the project's endgame mode and the one every rung-36 walk was taken
    /// on. Only **21** of 540 activities are launchable at all (`activity_def[+0xA9]`, indices
    /// 393-413, all Crucible private-match modes) because only that band skips rung 29's
    /// matchmaking; a patrol stalls at rung 29, three rungs before everything solved here.
    ///
    /// ⚠ **Deliberately NOT in [`crate::worlds`] and deliberately not derived from the name.** A
    /// launch is TWO values - MODE and MAP - and neither is derived from the other. Setting one and
    /// not the other is a *silent* misconfiguration.
    ///
    /// ⚠ `0` is not a neutral index: the client evaluates `activity_table[0]` = HASH(0x8AE8DA69) =
    /// "Tower", whose prerequisites are unmet, and rung 33 emits
    /// `activity_failed_to_load_missing_dlc` no matter which activity was actually poked.
    pub const DEFAULT_ACTIVITY_INDEX: u16 = 407;

    /// ⭐⭐ The rung-34 slice-set **transition token** published in the PAH-tabulated region record.
    ///
    /// `FUN_0077E5A0` does `token = sstm[0x1D0] + 1; if (token == 0) token = 1;` on **every**
    /// transition, so it is `1` on the first slice-set transition after a boot.
    ///
    /// ⛔ **REFUTED, in place: the token is NOT stale-per-transition.** It **resets on the
    /// fallback** - the client printed `token advanced to 001` on *both* transitions of a two-poke
    /// run and `sstm+0x1D0` reads **0 at rest**. So `1` is correct for **every** poke, not only the
    /// first after a boot, and defaulting it is safe rather than optimistic.
    ///
    /// ⚠ The escape hatch is preserved: `D1_AH_SLICE_TOKEN=0` publishes a **zeroed** PAH array,
    /// which is the pre-2026-08-09 behaviour and the negative control for rung 34 task 8.
    pub const DEFAULT_SLICE_TOKEN: u8 = 1;

    /// ⭐⭐ How long the Activity Host may stay silent before speaking unprompted.
    ///
    /// Under [`CLIENT_DROUGHT_WARN_MS`], with room: the worst gap is this plus the listener's poll
    /// (a quarter of it), 2.5 s against the client's 5 s warning.
    ///
    /// * The old value, a quarter of [`HOST_SILENCE_LIMIT_MS`] (5,125 ms), kept the session alive
    ///   but crossed the client's drought line on every quiet stretch. In run sense126 all 71 of the
    ///   client's drought reports had the activity-host connection idle 5 s or more, and the player
    ///   saw "Contacting Destiny Servers" at random.
    /// * It no longer needs to exceed the client's 2 s keepalive: the listener ticks on its own read
    ///   timeout, so the heartbeat fires without client traffic.
    /// * Cost: one 154-byte activity-state frame every 2 s.
    pub const HOST_HEARTBEAT_MS: u64 = 2_000;

    pub fn new(ah_id: u64, session_id: impl Into<String>, now: Instant) -> Self {
        let keepalive_interval = Duration::from_millis(u64::from(JoinResult::DEFAULT_KEEPALIVE_MS));
        Self {
            ah_id,
            live_host: LiveHost::new(ah_id),
            player_mirror: std::env::var("D1_AH_PUBLIC_PLAYER_MIRROR").ok().and_then(|v| v.trim().parse().ok()).unwrap_or(0),
            session_id: session_id.into(),
            state: InstanceState::Allocated,
            entities: EntitySlotAllocator::new(),
            replication_epoch: 0,
            keepalive_interval,
            lease: keepalive_interval * Self::LEASE_INTERVALS,
            last_heard: now,
            published_state: false,
            published_membership: false,
            activity_name: Self::DEFAULT_ACTIVITY_NAME.to_string(),
            // ⚠ Deliberately NOT derived from the activity name: the name and the index are two
            // independent fields of this blob and no mapping between them exists in this tree.
            // 0 is what every run so far sent, and naming what 0 means is the point.
            activity_index: 0,
            presence: None,
            presence_peer: String::new(),
            activity_checksum: 0,
            bubble_count: 0,
            bubble_chosen: Vec::new(),
            pah_region: None,
            public_sessions: Vec::new(),
            public_regions: Vec::new(),
            public_threshold: None,
            target_search: None,
            join_request_image: None,
            last_pushed: now,
            host_heartbeat: Duration::from_millis(Self::HOST_HEARTBEAT_MS),
            keepalives: 0,
            granted_batches: 0,
            heartbeats: 0,
            state_refreshes: 0,
            sensor_payload: None,
            sensor_team_frames: None,
            world_table: std::collections::HashMap::new(),
            start_region: None,
            time_base_ms: None,
            world_period_ms: None,
            slot_handover: false,
            slot_handover_seq: 0,
            mission_steps: std::collections::HashMap::new(),
            mission_t0: None,
            mission_step: None,
            mission_step_at: None,
            incidents: Vec::new(),
            last_report: None,
            current_slice: None,
            current_slice_token: 0,
            slice_records_seen: None,
            trigger_reports: Vec::new(),
            interaction_drop_logged: false,
            public_incidents: crate::script_bridge::public_incidents_knob(),
            incidents_drop_logged: false,
            public_sense: crate::script_bridge::public_sense_knob(),
            sense_drop_logged: false,
            ready_on_sense: crate::script_bridge::ready_on_sense_knob(),
            public_row_sense: Default::default(),
            ready_drop_logged: false,
            routed_warn_logged: false,
            routed_resend_logged: false,
            interactable: crate::script_bridge::interactable_knob(),
            step_forwarder: None,
            step_special_weapon_granted: false,
            gather_rewards: crate::gather::knob(),
            lighthouse_chest: crate::gather::LighthouseChest::from_env(),
            gathered: Default::default(),
            prison_coins: 0,
            step_kills: std::env::var("D1_AH_STEP_KILLS").is_ok_and(|v| v.trim() == "1"),
            member_progress: Default::default(),
            rifle_requested: false,
            squad_live: crate::sense::SquadObservations::default(),
            told: Vec::new(),
            squad_hold_logged: None,
            pending_incidents: Vec::new(),
            pending_envelopes: Vec::new(),
            control_file: None,
            conn_id: None,
            last_control_poll: None,
            control_builder: None,
            control_builds: Vec::new(),
            pending_results: None,
            step_score: Default::default(),
            frames_installed: 0,
            slice_request: None,
            slice_arrived: false,
            slice_arrived_at: None,
            slice_bridge_told: false,
            hold_steps_cap: None,
            follow_private_target: false,
            spawn_transitions: false,
            spawn_phase: None,
            slice_load: None,
            held_step: None,
            membership_dirty: false,
            restart_sent: None,
            client_restart: Default::default(),
            teleport_state: 0,
            request_token: 0,
            membership_update: 1,
            group: None, // MP(H)
            sensor_sent: false,
            sensors_sent: 0,
            sensor_repeat: None,
            sensor_phase_file: None,
            activity_follow: None,
            lab_start: None,
            launched_hashes: Default::default(),
            strike_playlists: Default::default(),
            followed: None,
            activity_remaps: std::collections::HashSet::new(),
            remapped_launch: None,
            launched_mode: None,
            playlist_entries: Default::default(),
            playlist_entry: None,
            content_options: crate::content_options::enabled(),
            match_launched: Default::default(),
            sensor_last_sent: None,
            sensor_stamp: None,
            script_bridge: None,
            script_config: None,
            cast: None,
            sandbox_warned: false,
            shared_scripts: None,
            public: None,
            social_ambient: None,
            jukebox: None,
            temple: None,
            in_world: false,
            list_sends: (0, 0),
            list_answered: None,
            run_driver: None,
            framework_gap_logged: false,
            framework_players: Vec::new(),
            crucible: None, // stream R
        }
    }

    /// ── stream R hook ── `D1_AH_CRUCIBLE=1`: drive a Crucible match on this connection.
    pub fn set_crucible(&mut self, config: std::sync::Arc<crate::pvp_wire::CrucibleConfig>) {
        self.crucible = Some(crate::pvp_wire::CrucibleConn::new(config));
    }

    /// ── stream R ── this connection's Crucible part, for the run log and tests.
    pub fn crucible(&self) -> Option<&crate::pvp_wire::CrucibleConn> {
        self.crucible.as_ref()
    }

    /// Tell the Discord status which relay connection this is and how big the fireteam is now.
    pub fn note_presence(&mut self, peer: &str) {
        if self.presence_peer != peer {
            self.presence_peer = peer.to_string();
        }
        if let Some(p) = &self.presence {
            p.seen(peer, self.fireteam_size());
        }
    }

    fn fireteam_size(&self) -> usize {
        self.group.as_ref().map_or(1, |g| g.fireteam_size())
    }

    /// MP(H): share instances with the other connections in `link` (see [`crate::group`]).
    pub fn set_group(&mut self, link: crate::group::GroupLink) {
        self.group = Some(link);
    }

    /// MP(H): the shared-instance link, for the run log and tests.
    pub fn group(&self) -> Option<&crate::group::GroupLink> {
        self.group.as_ref()
    }

    /// Frame udt 5 the live way (`D1_AH_SENSOR_STAMP`, see [`SensorStamp`]).
    pub fn set_sensor_stamp(&mut self) {
        self.sensor_stamp = Some(SensorStamp::new());
    }

    /// D1_AH_SCRIPTS=1 hook: let the activity's own mission scripts drive this instance.
    pub fn set_script_bridge(&mut self, config: std::sync::Arc<crate::script_bridge::ScriptConfig>) {
        self.script_bridge = Some(crate::shared_scripts::ScriptHandle::solo(crate::script_bridge::ScriptBridge::new(config.clone())));
        self.script_config = Some(config);
    }

    /// Stream O3: [`Self::set_script_bridge`] with a bridge made by `make` (tests: a fake sidecar).
    pub fn set_script_bridge_with(
        &mut self,
        config: std::sync::Arc<crate::script_bridge::ScriptConfig>,
        bridge: crate::script_bridge::ScriptBridge,
    ) {
        self.script_bridge = Some(crate::shared_scripts::ScriptHandle::solo(bridge));
        self.script_config = Some(config);
    }

    /// Stream O3 (integration review, finding 9): share one script bridge per shared instance.
    /// The listener sets it beside the group link (`D1_AH_SHARED_INSTANCES=1`).
    pub fn set_shared_scripts(&mut self, scripts: std::sync::Arc<crate::shared_scripts::SharedScripts>) {
        self.shared_scripts = Some(scripts);
    }

    /// Stream O3: the bridge handle, for tests and logs.
    pub fn script_handle(&self) -> Option<&crate::shared_scripts::ScriptHandle> {
        self.script_bridge.as_ref()
    }

    /// Stream O3: which bridge a shared instance's member uses. `make` builds one for its first
    /// member (tests pass a fake sidecar's).
    pub fn join_shared_scripts(&mut self, host: u64, make: impl FnOnce(std::sync::Arc<crate::script_bridge::ScriptConfig>) -> crate::script_bridge::ScriptBridge) {
        let (Some(reg), Some(cfg)) = (self.shared_scripts.clone(), self.script_config.clone()) else { return };
        if self.script_bridge.is_none() {
            return;
        }
        let h = reg.join(host, || make(cfg));
        if let Some(old) = self.script_bridge.as_ref() {
            h.take_over(old);
        }
        tracing::info!("⭐ shared instance {host:#018x}: one script bridge for {} member(s)", h.members());
        self.script_bridge = Some(h);
    }

    /// D1_AH_SCRIPTS hook: the host teleport a script phase asks for (as a mission step's region).
    fn script_teleport(&mut self, r: u32, now: Instant) {
        // Run fg2 (6 November): a phase's teleport to the start slice set, sent while the client
        // was still loading it, de-instantiated the CURRENT slice set and the initial load never
        // finished. The client loads its start region at the join (and the region of each host
        // teleport after it); until it reports a slice set of its own (udt 21), a request for the
        // region the host serves now is no move.
        if self.current_slice.is_none() && self.start_region.is_some_and(|(s, _)| s == r) {
            tracing::info!("⭐ script phase: region {r} is the slice set the client was served and is loading; no teleport");
            return;
        }
        tracing::info!("⭐ script phase: moving the client to region {r}");
        self.set_start_region(r);
        if let Some((region, peer, token)) = self.pah_region {
            self.pah_region = Some((region, peer, if token == u8::MAX { 1 } else { token + 1 }));
        }
        self.request_teleport(r, now);
    }

    pub fn ah_id(&self) -> u64 {
        self.ah_id
    }

    /// Tests: replaces the knob for the interaction forwarding.
    pub fn set_interactable(&mut self, on: bool) {
        self.interactable = on;
    }

    fn mission_result(&self) -> Option<crate::scoreboard_rows::MissionResult> {
        let elapsed = self.mission_step_at?.saturating_duration_since(self.mission_t0?);
        let rate = self.world_period_ms.filter(|ms| ms.is_finite() && *ms > 0.0)
            .map_or_else(crate::pvp_wire::world_ticks_per_second, |ms| 1000.0 / f64::from(ms));
        Some(crate::scoreboard_rows::MissionResult {
            player: crate::scoreboard_rows::native_identity(self.joined_identity()?)?,
            score: self.step_score.clone(), host: self.ah_id,
            ticks: (elapsed.as_secs_f64() * rate).round() as i32,
        })
    }

    pub fn set_step_forwarder(&mut self, forwarder: crate::reward_forward::GrantForwarder) {
        self.step_forwarder = Some(std::sync::Mutex::new(forwarder));
    }

    /// Tests: replaces the knob `D1_AH_STEP_KILLS`.
    pub fn set_step_kills(&mut self, on: bool) {
        self.step_kills = on;
    }

    /// The players' kills are counted here: on a step-driven activity and on patrol, whose enemies no mission counts.
    /// A scripted mission has its own accounting; a scripted patrol has none ([`crate::script_bridge`]'s `enemy_kills`), its
    /// enemies are the public areas' and are reported to them.
    fn counts_kills(&self) -> bool {
        self.activity_name.contains("patrol")
            || (self.mission_steps.contains_key(&self.activity_index) && !self.script_bridge.as_ref().is_some_and(|b| b.scripted()))
    }

    /// One chain supplies the score, any kill XP and the loot cache's grant, where [`Self::counts_kills`].
    fn step_reports(&mut self, image: &[u8], n: u32) {
        if !self.counts_kills() {
            return;
        }
        let opened = (0..n.min((0xD4 - 4) / 4) as usize).any(|k| {
            image.get(4 + 4 * k..8 + 4 * k).is_some_and(|b| b == crate::incident_catalog::known::TUTORIAL_WEAPON_SPECIAL.index.to_le_bytes())
        });
        if opened {
            self.step_special_weapon();
        }
        static BUILTIN: std::sync::OnceLock<Result<crate::incident_catalog::IncidentCatalog, String>> = std::sync::OnceLock::new();
        let catalog = match &self.script_config {
            Some(cfg) => &cfg.incidents,
            None => match BUILTIN.get_or_init(crate::incident_catalog::IncidentCatalog::built_in) {
                Ok(c) => c,
                Err(e) => {
                    tracing::warn!("mission score unavailable: {e}");
                    return;
                }
            },
        };
        let crate::scoreboard_rows::MissionScore { kills, deaths, orbs_created, .. } = crate::script_bridge::pve_counts(catalog, image, n);
        let orbs_created = if is_a_bots(image) { 0 } else { orbs_created };
        let Some(id) = self.joined_identity() else { return };
        let Some(player) = crate::scoreboard_rows::native_identity(id) else { return };
        // The physics host can report kills and deaths of other players and of bots. A death that names nobody is the reporter's.
        let deaths = if incident_victim(image).is_none_or(|v| v == player) { deaths } else { 0 };
        if let Some(killer) = kill_credit(image).filter(|_| kills != 0) {
            let conn = self.conn_id;
            let mut pay = || {
                if killer != player {
                    return self.group.as_ref().is_some_and(|g| g.report_step_kill(killer, kill_facts(image)));
                }
                self.credit_step_kill(&kill_facts(image));
                self.drop_step_kill(image);
                true
            };
            match incident_serial(image) {
                Some(serial) => count_report((player, killer, serial), conn, Instant::now(), pay),
                None => {
                    pay();
                }
            }
        }
        if deaths > 0 && self.step_kills {
            let who = crate::rewards::CharacterRef { identity: self.joined_identity().unwrap_or_default().to_vec() };
            if let Some(cfg) = &self.script_config {
                crate::script_bridge::tell_death(&cfg.rewards, &who);
            } else if let Some(forwarder) = &self.step_forwarder {
                crate::script_bridge::tell_death(forwarder, &who);
            }
        }
        if self.mission_t0.is_some() {
            self.step_score.deaths = self.step_score.deaths.saturating_add(deaths);
            self.step_score.orbs_created = self.step_score.orbs_created.saturating_add(orbs_created);
        }
    }

    // obj_get_weapon._player_trigger, not the light switch or the objective timeout.
    fn request_rifle(&mut self) {
        if self.rifle_requested { return; }
        let Some(identity) = self.joined_identity() else { return };
        let Some(me) = d1_mp::identity::MemberIdentity::parse(identity) else { return };
        let result = if std::env::var("D1_LOOT_GRANT").is_ok_and(|s| d1_mp::tutorial::configured(&s)) {
            let Some(run) = std::env::var_os("D1_AH_ACTIVITY_FOLLOW_FILE").filter(|s| !s.is_empty()) else { return };
            let Some(file) = d1_mp::tutorial::marker(std::path::Path::new(&run), me.account.0, me.character.0) else { return };
            std::fs::write(file, []).map_err(|e| e.to_string())
        } else {
            // A scripted world without the tutorial fixture grants through its own store.
            let Some(grants) = crate::reward_forward::GrantForwarder::from_env() else { return };
            let target = crate::reward_forward::GrantTarget::Identity(identity.to_vec());
            crate::reward_forward::target_word(&target).and_then(|who| {
                grants.send(format!("grant {who} 0x00000000 completed source=chest item=0x1cba8a98"))
            })
        };
        match result {
            Ok(()) => {
                self.rifle_requested = true;
                tracing::info!("tutorial: rifle requested at the weapon objective");
            }
            Err(e) => tracing::warn!("tutorial: rifle request failed: {e}"),
        }
    }

    /// F49 on a step-driven mission: the joined player's client opened the loot cache.
    fn step_special_weapon(&mut self) {
        let Some(id) = self.joined_identity() else { return };
        let who = [crate::rewards::CharacterRef { identity: id.to_vec() }];
        if std::mem::replace(&mut self.step_special_weapon_granted, true) {
            tracing::info!("tutorial_weapon_special again: already granted this run");
        } else if let Some(cfg) = &self.script_config {
            crate::script_bridge::grant_special_weapon(&cfg.rewards, &who);
        } else if let Some(forwarder) = &self.step_forwarder {
            crate::script_bridge::grant_special_weapon(forwarder, &who);
        }
    }

    fn credit_step_kill(&mut self, of: &[u32]) {
        let Some(id) = self.joined_identity() else { return };
        if self.step_kills {
            let who = crate::rewards::CharacterRef { identity: id.to_vec() };
            if let Some(cfg) = &self.script_config {
                crate::script_bridge::pay_kills(&cfg.rewards, &who, 1, of);
            } else if let Some(forwarder) = &self.step_forwarder {
                crate::script_bridge::pay_kills(forwarder, &who, 1, of);
            }
        }
        if self.mission_t0.is_some() {
            self.step_score.kills = self.step_score.kills.saturating_add(1);
            for stat in crate::scoreboard_rows::made_with(&[], of) {
                *self.step_score.more.entry(stat).or_default() += 1;
            }
        }
    }

    /// `D1_ENEMY_DROPS`: the instance's own player's own kill, as this connection reported it.
    fn drop_step_kill(&self, image: &[u8]) {
        let Some(id) = self.joined_identity().filter(|_| self.step_kills) else { return };
        let who = crate::rewards::CharacterRef { identity: id.to_vec() };
        if let Some(cfg) = &self.script_config {
            crate::script_bridge::drop_for_kill(&cfg.rewards, &who, image);
        } else if let Some(forwarder) = &self.step_forwarder {
            crate::script_bridge::drop_for_kill(forwarder, &who, image);
        }
    }

    /// `D1_AH_GATHER_REWARDS`: a chest or a material node the joined player opened. One the host put there itself
    /// (`crate::world_loot`) pays each player once, every time it is back; any other once for each place and join.
    fn pay_gathered(&mut self, image: &[u8], types: &[u32], now: Instant) {
        if self.pay_lighthouse_chest(image, types) || self.keep_fragment(image, types) || self.keep_found(image, types) {
            return;
        }
        if let Some(says) = self.opened_world_loot(image, types, now) {
            return match says {
                crate::world_loot::Report::First(o) => {
                    // Once it is put away, a repeated report must not be paid as a place the host doesn't know.
                    if let Some((_, place)) = crate::gather::report(image) {
                        self.gathered.insert(place);
                    }
                    self.pay_opened(o, image, types);
                    self.keep_gold_chest(types);
                }
                crate::world_loot::Report::Again(o) => tracing::info!("gathered: {o:?}: this player opened it before; nothing is paid"),
            };
        }
        let opened = match crate::gather::opened(types) {
            None => return,
            Some(Err(types)) => return tracing::warn!("gathered: incidents {types:?} name nothing we know; nothing is paid"),
            Some(Ok(o)) => o,
        };
        if self.activity_name.contains("raid") {
            return; // a raid's chests pay by the raid's own loot (D1_RAID_LOOT_PUSH)
        }
        let Some(id) = self.joined_identity().map(<[u8]>::to_vec) else { return };
        let Some((opener, place)) = crate::gather::report(image) else {
            return tracing::warn!("gathered: {opened:?}: the report names no place; nothing is paid");
        };
        let at = place.map(f32::from_bits);
        let own = crate::row_encoders::player_key_of_identity(&id);
        if own != Some(opener) {
            return tracing::info!("gathered: {opened:?} at {at:?} opened by {opener:02x?}, this player is {own:02x?}: nothing is paid here");
        }
        if self.gathered.len() >= crate::gather::PLACES_MAX || !self.gathered.insert(place) {
            return tracing::info!("gathered: {opened:?} at {at:?}: paid before (or {} places paid already)", crate::gather::PLACES_MAX);
        }
        self.pay_opened(opened, image, types);
        self.keep_gold_chest(types);
    }

    /// A gold chest this player opened gives its own reward, and is gone for their character from now on.
    fn keep_gold_chest(&self, types: &[u32]) {
        let Some(sub) = crate::gather::gold_chest_sub(types) else { return };
        let planet = crate::open_world::Destination::from_world_name(&self.activity_name);
        self.keep("gold chest", sub, |r, who| {
            planet.map_or(Ok(()), |planet| r.gold_chest(who, planet, sub)).and_then(|()| r.discovered(who, sub))
        });
    }

    /// A Calcified Fragment this player picked up on the Dreadnaught is gone for their character from now on. The client reports it as
    /// any other thing used (`interaction`), with the place it lies at. True when the report was a fragment's, whoever it names.
    fn keep_fragment(&mut self, image: &[u8], types: &[u32]) -> bool {
        use crate::open_world::Destination;
        if !types.contains(&INCIDENT_INTERACTION) || Destination::from_world_name(&self.activity_name) != Some(Destination::Dreadnaught) {
            return false;
        }
        let Some(place) = interaction_place(image) else { return false };
        let Some(sub) = crate::gather::fragment_sub(place) else { return false };
        let own = self.joined_identity().and_then(crate::row_encoders::player_key_of_identity);
        if own.is_none() || incident_player(image) != own {
            tracing::info!("gathered: Calcified Fragment {sub} at {place:?}: another player's report; nothing is kept");
        } else if self.gathered.len() < crate::gather::PLACES_MAX && self.gathered.insert(place.map(f32::to_bits)) {
            self.keep("Calcified Fragment", sub, |r, who| r.discovered(who, sub));
        }
        true
    }

    /// The Iron Temple's fire, used by this player themselves: it takes one of their Isenfyre Tokens.
    fn burn_token(&mut self, image: &[u8]) {
        let own = self.joined_identity().and_then(crate::row_encoders::player_key_of_identity);
        if own.is_none() || incident_player(image) != own {
            return;
        }
        if self.temple.as_mut().is_some_and(|t| t.used(self.ah_id, interaction_place(image))) {
            tracing::info!("⭐ {}: an Isenfyre Token burns, the way to the observatory is open", self.activity_name);
            self.with_joined_rewards("Isenfyre Token", |r, who| r.item_presented(who, crate::temple::TOKEN));
        }
    }

    /// An Iron Lord's statue in the Iron Temple, used by this player themselves: his quest counts it.
    fn statue_used(&self, incident: u32, image: &[u8]) {
        let own = self.joined_identity().and_then(crate::row_encoders::player_key_of_identity);
        let (Some(word), Some((hash, index))) = (self.temple.as_ref().and_then(|_| crate::temple::statue(incident)), self.followed) else { return };
        if own.is_some() && incident_player(image) == own {
            self.keep(word, index, |r, who| r.medal(who, word, hash));
        }
    }

    /// Something found once, a dead Ghost for one, that this player picked up themselves: their account keeps it, and it pays nothing.
    /// True when the report was one of these, whoever it names.
    fn keep_found(&mut self, image: &[u8], types: &[u32]) -> bool {
        let Some(sub) = crate::gather::found(types) else { return false };
        let own = self.joined_identity().and_then(crate::row_encoders::player_key_of_identity);
        match crate::gather::report(image) {
            Some((finder, place)) if Some(finder) == own => {
                // A repeated report is told once a visit.
                if self.gathered.len() < crate::gather::PLACES_MAX && self.gathered.insert(place) {
                    self.keep("found", sub, |r, who| r.found(who, sub));
                }
            }
            _ => tracing::info!("gathered: found {sub}: the report names another player or no place; nothing is kept"),
        }
        true
    }

    /// Tell the player store what the joined player keeps for good.
    fn keep(&self, what: &str, sub: u16, tell: impl FnOnce(&mut dyn crate::rewards::ActivityRewards, &crate::rewards::CharacterRef) -> Result<(), String>) {
        let Some(id) = self.joined_identity().map(<[u8]>::to_vec) else { return };
        let who = crate::rewards::CharacterRef { identity: id };
        let sent = if let Some(cfg) = &self.script_config {
            cfg.rewards.lock().map(|mut r| tell(&mut *r, &who)).map_err(drop)
        } else if let Some(forwarder) = &self.step_forwarder {
            forwarder.lock().map(|mut r| tell(&mut *r, &who)).map_err(drop)
        } else {
            return;
        };
        match sent {
            Ok(Ok(())) => tracing::info!("gathered: {what} {sub}: kept for good"),
            Ok(Err(e)) => tracing::warn!("gathered: {what} {sub}: {e}"),
            Err(()) => tracing::warn!("gathered: {what} {sub}: the rewards service lock is poisoned"),
        }
    }

    /// `D1_AH_LIGHTHOUSE_*`: whatever the Lighthouse reports opened is its chest, which pays what
    /// [`crate::gather::LighthouseChest`] lists, once for each join. True when the report was the chest's.
    fn pay_lighthouse_chest(&mut self, image: &[u8], types: &[u32]) -> bool {
        use crate::open_world::SocialSpace;
        use crate::public_registry::InstanceKey;
        if self.lighthouse_chest.is_empty()
            || !crate::gather::gathers(types)
            || self.public.as_ref().and_then(|p| p.selected()) != Some(InstanceKey::Social(SocialSpace::Lighthouse))
        {
            return false;
        }
        let Some(id) = self.joined_identity().map(<[u8]>::to_vec) else { return true };
        let Some((opener, place)) = crate::gather::report(image) else { return true };
        if crate::row_encoders::player_key_of_identity(&id) != Some(opener) || !self.gathered.insert(place) {
            return true;
        }
        let (items, stacks) = self.lighthouse_chest.pays(|| {
            std::hash::BuildHasher::hash_one(&std::collections::hash_map::RandomState::new(), place)
        });
        tracing::info!("⭐ gathered: the Lighthouse chest pays items {items:?}, stacks {stacks:?}");
        let who = crate::rewards::CharacterRef { identity: id };
        if let Some(cfg) = &self.script_config {
            crate::script_bridge::pay_lighthouse(&cfg.rewards, &who, &items, &stacks);
        } else if let Some(forwarder) = &self.step_forwarder {
            crate::script_bridge::pay_lighthouse(forwarder, &who, &items, &stacks);
        } else {
            tracing::warn!("gathered: no way to the player store (D1_REWARDS, D1_STORE, D1_STORE_CONTROL); nothing is paid");
        }
        true
    }

    /// Which of the public instance's own chests and nodes the joined player reports to have opened, if any. Its place says so,
    /// whatever incident goes with it.
    fn opened_world_loot(&self, image: &[u8], types: &[u32], now: Instant) -> Option<crate::world_loot::Report> {
        if !crate::gather::gathers(types) {
            return None;
        }
        let (opener, place) = crate::gather::report(image)?;
        let own = crate::row_encoders::player_key_of_identity(self.joined_identity()?)?;
        if own != opener {
            return None;
        }
        let says = self.public.as_ref()?.opened_loot(place.map(f32::from_bits), opener, now)?;
        tracing::info!("⭐ gathered: incidents {types:?} are {says:?} of this area's own");
        Some(says)
    }

    fn pay_opened(&mut self, opened: crate::gather::Opened, image: &[u8], types: &[u32]) {
        let (Some(id), Some((_, place))) = (self.joined_identity().map(<[u8]>::to_vec), crate::gather::report(image)) else { return };
        let at = place.map(f32::from_bits);
        let who = crate::rewards::CharacterRef { identity: id };
        let roll = std::hash::BuildHasher::hash_one(&std::collections::hash_map::RandomState::new(), place);
        let hash = crate::activity_driver::Framework::get().and_then(|fw| self.framework_hash(fw)).or(self.followed.map(|(h, _)| h)).unwrap_or(0);
        let prison = matches!(opened, crate::gather::Opened::PrisonBigChest | crate::gather::Opened::PrisonChest);
        let coins = (prison && hash == crate::gather::PRISON_28).then(|| crate::gather::prison_28_coins(opened, self.prison_coins, roll));
        self.prison_coins += coins.unwrap_or(0);
        let coins = coins.map(|n| (crate::gather::STRANGE_COIN, n));
        if opened == crate::gather::Opened::PrisonBigChest {
            tracing::info!("⭐ gathered: {opened:?} at {at:?} in {hash:#010x}, coins {coins:?}");
            if let Some(cfg) = &self.script_config {
                crate::script_bridge::pay_prison_chest(&cfg.rewards, &who, hash);
                crate::script_bridge::pay_stacks(&cfg.rewards, &who, coins.as_slice());
            } else if let Some(forwarder) = &self.step_forwarder {
                crate::script_bridge::pay_prison_chest(forwarder, &who, hash);
                crate::script_bridge::pay_stacks(forwarder, &who, coins.as_slice());
            }
            return;
        }
        if opened == crate::gather::Opened::Hoard {
            tracing::info!("⭐ gathered: {opened:?} at {at:?} on {:?}", self.activity_name);
            if let Some(cfg) = &self.script_config {
                crate::script_bridge::pay_hoard(&cfg.rewards, &who, &self.activity_name);
            } else if let Some(forwarder) = &self.step_forwarder {
                crate::script_bridge::pay_hoard(forwarder, &who, &self.activity_name);
            }
            return;
        }
        let mut stacks = crate::gather::pays(opened, crate::open_world::Destination::from_world_name(&self.activity_name), roll);
        if let Some(coins) = coins {
            stacks.retain(|s| s.0 != coins.0);
            stacks.push(coins);
        }
        tracing::info!("⭐ gathered: {opened:?} at {at:?} on {:?}: {stacks:?}", self.activity_name);
        let word = crate::gather::word(opened, types);
        if let Some(cfg) = &self.script_config {
            crate::script_bridge::pay_gathered(&cfg.rewards, &who, &stacks, word);
        } else if let Some(forwarder) = &self.step_forwarder {
            crate::script_bridge::pay_gathered(forwarder, &who, &stacks, word);
        } else {
            tracing::warn!("gathered: no way to the player store (D1_REWARDS, D1_STORE, D1_STORE_CONTROL); nothing is paid");
        }
    }

    /// Drain before taking a control command's score snapshot. Never call the
    /// store with the shared membership lock held.
    fn collect_step_kills(&mut self) {
        let Some(group) = &self.group else { return };
        let Some(player) = self.joined_identity().and_then(crate::scoreboard_rows::native_identity) else { return };
        for of in group.take_step_kills(player) {
            if self.counts_kills() {
                self.credit_step_kill(&of);
            }
        }
    }

    /// Tests: replaces the knob `D1_AH_SCRIPTS_PUBLIC_INCIDENTS`.
    pub fn set_public_incidents(&mut self, on: bool) {
        self.public_incidents = on;
    }

    /// `D1_AH_SCRIPTS_PUBLIC_INCIDENTS`: the whole udt 18 image a public instance's connection
    /// received goes once to the mission bridge its join named (process-wide link), which runs it as
    /// its own connection's incidents (interactions excepted: [`Self::forward_interaction`]).
    fn forward_incidents(&mut self, image: &[u8], types: &[u32]) {
        let Some(p) = self.public.as_ref() else { return };
        let (Some(mh), from) = (p.mission_host(), p.player_key()) else { return };
        if crate::script_bridge::interaction_links().deliver_incidents(mh, image, from) {
            tracing::info!("⭐ public instance {:#x}: incidents {types:?} → mission host {mh:#x}", self.ah_id);
        } else if !self.incidents_drop_logged {
            self.incidents_drop_logged = true;
            tracing::warn!(
                "public instance {:#x}: incidents {types:?} dropped: no mission bridge is registered for mission host {mh:#x}",
                self.ah_id
            );
        }
    }

    /// `D1_AH_SCRIPTS_INTERACTABLE`: an incident-3569 report on a public instance's connection goes
    /// to the mission bridge of the mission host its join named (process-wide link). A mission
    /// host's own connection is the bridge's business (`ScriptBridge::on_incidents`).
    fn forward_interaction(&mut self, image: &[u8]) {
        let Some(mh) = self.public.as_ref().and_then(|p| p.mission_host()) else { return };
        let report = crate::script_bridge::PublicInteraction {
            hash: interaction_identifier(image),
            player: incident_player(image),
            at: interaction_place(image),
        };
        if report.hash.is_none() && report.at.is_none() { return; }
        let hash = report.hash.unwrap_or(0);
        if crate::script_bridge::interaction_links().deliver_use(mh, report) {
            tracing::info!("⭐ public instance {:#x}: interaction {hash:#010x} → mission host {mh:#x}", self.ah_id);
        } else if !self.interaction_drop_logged {
            self.interaction_drop_logged = true;
            tracing::warn!(
                "public instance {:#x}: interaction {hash:#010x} dropped: no mission bridge is registered for mission host {mh:#x}",
                self.ah_id
            );
        }
    }

    /// ── stream G hook ── Serve this connection as a public bubble's own host when its join names
    /// a mission host (see [`crate::public_host`]).
    pub fn set_public_host(&mut self, public: crate::public_host::PublicHost) {
        self.public = Some(public);
    }

    /// The public-host role, if one was set.
    pub fn public_host(&self) -> Option<&crate::public_host::PublicHost> {
        self.public.as_ref()
    }

    fn is_public_instance(&self) -> bool {
        self.public.as_ref().is_some_and(|p| p.is_public_instance())
    }

    /// Present another activity-host id (and the session text derived from it, as the registry
    /// derives it). Call before the connection starts; see [`crate::listener::serve`].
    pub fn set_ah_id(&mut self, ah_id: u64) {
        self.ah_id = ah_id;
        // Moving to another id is not the old host ending (the listener's factory presents the
        // configured id first, then the connection's own).
        self.live_host.moved_on = true;
        self.live_host = LiveHost::new(ah_id);
        self.session_id = format!("d1ah-{ah_id:016x}");
    }

    pub fn session_id(&self) -> &str {
        &self.session_id
    }

    pub fn state(&self) -> InstanceState {
        self.state
    }

    pub fn replication_epoch(&self) -> u8 {
        self.replication_epoch
    }

    pub fn entities(&self) -> &EntitySlotAllocator {
        &self.entities
    }

    /// Whether `11 replicate_membership` has gone out - the last of `FUN_00298EF0`'s four.
    pub fn published_membership(&self) -> bool {
        self.published_membership
    }

    /// A client's BAP connection arrived and finished its handshake.
    pub fn on_connect(&mut self, now: Instant) {
        self.last_heard = now;
        if matches!(self.state, InstanceState::Allocated) {
            self.state = InstanceState::Connected;
        }
    }

    /// The whole state machine, in one function so the ladder is readable top to bottom.
    ///
    /// Returns what to push. An empty vector is a normal outcome - most client → AH messages are
    /// notifications with no reply, and inventing one would be the AH-layer equivalent of the
    /// Weasel.
    pub fn on_client_message(&mut self, msg: &ClientMessage, now: Instant) -> Vec<AhPush> {
        // ⭐ udt 21: the client's slice-set record (struct `0x80800D9F` at `+0xB8`: current
        // `{10-bit index, hash, ..}` at `+0xB8`, TARGET at `+0x158`). When the client walks into
        // another bubble it targets that slice set and waits for "valid host-tabulated data": the
        // region record must name the target with the CLIENT'S token (+0x1F8).
        // Retries can advance it without changing the target: route6 reached 96/token 5
        // while the host's inferred next token was 4. The listener seeds these deltas.
        // ── stream G hook ── the public instance hears which areas the client's game gave up.
        if let ClientMessage::Other { user_defined_type: 32, struct_image } = msg {
            if let (Some(p), Some(&block)) = (self.public.as_mut(), struct_image.first()) {
                p.gave_up(block, now);
            }
            // The list of what the game ran in that area: those who stay go on with it.
            if let Some(link) = self.group.as_ref().filter(|g| g.hands_over()) {
                if let (Some(&area), Some(slots)) = (struct_image.first(), crate::slot_handover::slots_of(struct_image)) {
                    link.let_go(usize::from(area), &slots, now);
                }
            }
        }
        if let ClientMessage::ClientAuthoritativeDataUpdate { struct_image } = msg {
            self.last_heard = now; // the area's next owner waits for the last one's game from now on
            self.track_current_slice(struct_image);
            self.follow_slice_target(struct_image, now);
            let busy = struct_image.get(ReplicateMembership::CLIENT_TELEPORT_STATE).copied().unwrap_or(0);
            if busy != self.teleport_state {
                tracing::info!("the client's teleport state: {} -> {busy}", self.teleport_state);
                self.teleport_state = busy;
            }
            let at = |k: usize| struct_image.get(ReplicateMembership::CLIENT_RESTART + k).copied().unwrap_or(0);
            let own = crate::script_bridge::ClientRestart { state: at(0), epoch: at(1) };
            if own != self.client_restart {
                tracing::info!("the client's world restart: {:?} -> {own:?}", self.client_restart);
                self.client_restart = own;
                if let Some(c) = self.crucible.as_mut() {
                    c.client_restart(own, now);
                }
                if let Some(b) = self.script_bridge.as_ref() {
                    b.client_restart(own);
                }
            }
            let token = struct_image.get(ReplicateMembership::MEMBER_REQUEST_TOKEN).copied().unwrap_or(0);
            if token != self.request_token && self.restart_sent.is_some() {
                tracing::info!("the client took up slice-set request {token}; its place in the membership says so");
                self.request_token = token;
                self.membership_dirty = true;
                if let Some(link) = &self.group {
                    link.answered_request(token);
                }
            }
            self.track_target_search(struct_image, now);
            self.track_public_session(struct_image);
            // ── stream G hook ── a public instance learns its region from this report.
            self.follow_clock(now);
            let world = self.activity_name.clone();
            match self.public.as_mut().and_then(|p| p.on_slice_report(&world, struct_image, self.ah_id, Some(self.bubble_count as usize).filter(|&n| n > 0), now)) {
                Some(Ok((key, frame))) => {
                    tracing::info!("⭐ public instance: serving {key:?}'s sensor list ({} bytes)", frame.len());
                    if let (Some(g), Some(region)) = (&self.group, crate::public_host::region_of(key)) {
                        g.set_home(region);
                    }
                    self.sensor_payload = Some(frame);
                    self.sensor_sent = false;
                    self.sensor_last_sent = None;
                    self.frames_installed += 1;
                }
                Some(Err(e)) => tracing::warn!("⚠ public instance: no sensor list served: {e}"),
                None => {}
            }
            // D1_AH_PUBLIC_GROW: the client's CURRENT became the region (its grown full list), or left it.
            match self.public.as_mut().and_then(|p| p.on_current_entered(struct_image, now)) {
                Some(Ok(frame)) => {
                    if let Some((region, grown, first)) = self.public.as_ref().and_then(|p| p.grow_counts()) {
                        if self.public.as_ref().is_some_and(|p| p.serving_grown()) {
                            tracing::info!("⭐ public instance {:#x}: the client is in region {region}: serving its grown list ({grown} rows, was {first}) (D1_AH_PUBLIC_GROW)", self.ah_id);
                        } else {
                            tracing::info!("⭐ public instance {:#x}: the client left region {region}: serving its first list again ({first} rows) (D1_AH_PUBLIC_GROW)", self.ah_id);
                        }
                    }
                    // Each full list resets the client's rows: sensor_due sends it and re-queues the routed ones.
                    self.sensor_payload = Some(frame);
                    self.sensor_sent = false;
                    self.sensor_last_sent = None;
                    self.frames_installed += 1;
                }
                Some(Err(e)) => tracing::warn!("⚠ public instance: no grown list served: {e}"),
                None => {}
            }
        }
        // ⭐ udt 18 incidents: {u32 count, u32 types[count], ...}. Kept for incident-driven steps.
        if let ClientMessage::Other { user_defined_type: 18, struct_image } = msg {
            if let Some(n) = struct_image.get(0..4).map(|b| u32::from_le_bytes(b.try_into().unwrap())) {
                let mut types = Vec::new();
                for k in 0..n.min(INCIDENT_CAPACITY) as usize {
                    if let Some(b) = struct_image.get(4 + 4 * k..8 + 4 * k) {
                        let t = u32::from_le_bytes(b.try_into().unwrap());
                        types.push(t);
                        tracing::info!("incident {t} reported by the client");
                        self.incidents.push((t, now));
                        if t == INCIDENT_INTERACTION && self.jukebox.as_mut().is_some_and(|j| j.used(self.ah_id, interaction_place(struct_image), crate::social_ambient::seed(), now)) {
                            tracing::info!("⭐ {}: the jukebox was used", self.activity_name);
                        }
                        if t == INCIDENT_INTERACTION {
                            self.burn_token(struct_image);
                        }
                        self.statue_used(t, struct_image);
                        if t == INCIDENT_INTERACTION && self.interactable {
                            self.forward_interaction(struct_image);
                        }
                        if t == 3403 {
                            if let Some(name) = trigger_report(struct_image) {
                                if self.activity_index == 164 && name == (0x992b_b471, 0x1d, 35)
                                    && self.script_bridge.as_ref().is_some_and(|b| b.scripted())
                                {
                                    self.request_rifle();
                                }
                                if !self.trigger_reports.iter().any(|(n, used)| *n == name && !used) {
                                    tracing::info!("⭐ player trigger {:#010x}/{:#x}/{} reported", name.0, name.1, name.2);
                                    self.trigger_reports.push((name, false));
                                }
                            }
                        }
                    }
                }
                if self.public_incidents && !types.is_empty() {
                    self.forward_incidents(struct_image, &types);
                }
                if self.gather_rewards {
                    self.pay_gathered(struct_image, &types, now);
                }
                if let Some(p) = self.public.as_mut().filter(|p| p.is_public_instance() && p.runs_ambient()) {
                    let own = p.player_key().is_some_and(|k| kill_credit(struct_image) == Some(k));
                    let killed = own && self.script_config.as_ref().is_some_and(|c| crate::script_bridge::pve_counts(&c.incidents, struct_image, n).kills > 0);
                    let mut used = types.contains(&INCIDENT_INTERACTION).then(|| interaction_identifier(struct_image)).flatten();
                    if types.contains(&INCIDENT_INTERACTION) && p.arena_use(struct_image) {
                        used = None; // said, with who it was
                    }
                    p.event_report(types.contains(&3403).then(|| trigger_report(struct_image)).flatten(), used, killed);
                    if types.contains(&INCIDENT_CAPTURE) {
                        p.event_captured();
                    }
                    for _ in types.iter().filter(|t| **t == INCIDENT_SACRIFICE) {
                        p.event_sacrificed();
                    }
                }
                self.step_reports(struct_image, n);
            }
        }
        let mut out = self.reply_to(msg, now);
        // D1_AH_SCRIPTS hook (script_bridge.rs): the bridge sees every message after the instance.
        if let Some(b) = self.script_bridge.as_mut() {
            if matches!(msg, ClientMessage::JoinRequest { .. }) {
                // The start slice set this join serves: a script phase there needs no teleport.
                b.set_served_start(self.start_region.map(|(r, _)| r));
                b.set_public_regions(&self.public_regions);
                b.set_spawn_transitions(self.spawn_transitions);
                // Run fg2i: the activity the client launched, when a remap served another.
                b.set_remapped_launch(self.remapped_launch);
                // #1285: a strike or story playlist's member is granted as the playlist.
                b.set_launched_playlist(self.followed.map(|(h, _)| h).filter(|h| self.strike_playlists.contains_key(h)));
                // F32: the join grant covers the world's bubbles.
                b.set_world_bubbles(Some(self.bubble_count as usize).filter(|&n| n > 0));
            }
            b.on_client_message(msg, self.activity_index, self.ah_id, now);
        }
        // ── stream O2 hook ── the activity framework's run (activity_driver.rs).
        self.drive_framework(msg);
        // ── stream R hook ── a Crucible match (pvp_wire.rs): the join and the client's incidents.
        if self.crucible.is_some() {
            // What was launched matters only at the join.
            let joining = matches!(msg, ClientMessage::JoinRequest { .. });
            let followed = if joining { self.followed } else { None };
            let index = followed.map_or(self.activity_index, |(_, i)| i);
            let (slot, physics) = self.group.as_ref().map_or((None, true), |g| (g.slot(), g.is_physics_host()));
            let host = self.ah_id;
            let bubbles = Some(self.bubble_count as usize).filter(|&n| n > 0);
            let world_served = if joining { Some(self.activity_name.clone()) } else { None };
            if let Some(c) = self.crucible.as_mut() {
                if let Some(world) = world_served {
                    // the served world and the launched activity, for a Private Match mode
                    c.joined_world = Some(world);
                    c.world_bubbles = bubbles;
                    c.launched_hash = followed.map(|(h, _)| h);
                    c.launched = self.match_launched.clone();
                }
                c.on_client_message(msg, host, index, slot, physics, now);
                if let (Some(link), Some((seats, fill))) = (&self.group, c.automatic_seats(physics)) {
                    if physics { link.pvp_seats(seats); }
                    if let Some(p) = &self.presence { p.pvp_fill(fill); }
                }
            }
        }
        // ⭐⭐ THE HOST HEARTBEAT. If this turn produced nothing to say, and we have been silent
        // longer than [`Self::HOST_HEARTBEAT_MS`], say something anyway - because the client's
        // liveness test is `now - (when we last transmitted)` and NOT the keepalive it is sending
        // us. See [`HOST_SILENCE_LIMIT_MS`] for the measurement and the instruction that reads it.
        //
        // ⭐ WHY udt 1 AND NOT ONE OF THE OTHER THREE. The carrier was chosen by reading each
        // handler's success branch, because a heartbeat is by definition sent over and over:
        //
        // | udt | handler | what repeating it does |
        // |---:|---|---|
        // | **1** | `0x1057B80` | `FUN_002407B0(ah_id, image)` then `ac+0x130 \|= 0x40`. A state **snapshot** replacing itself with identical bytes, and an idempotent bit set. ⭐ the least it could do |
        // | 0 | `0x10579F0` | also sets `ac+0xC95`, ORs the mask, and calls `FUN_00240830` - a notification, re-fired every time |
        // | 11 | `0x29C730` | compares the generation and can **zero the peer table** `ac+0x64B4`; 7,297 bytes |
        // | 4 | `0x29BD10` | a *join* result. Re-joining every five seconds is not a heartbeat |
        //
        // It is also the smallest of the four at 154 bytes on the wire, and it is exactly what the
        // client's own `udt 17 activity_client_request_state_refresh` asks for - so repeating it is
        // a thing the protocol already has a name for.
        if out.is_empty() {
            out.extend(self.heartbeat_due(now));
        }
        // ⭐⭐ The udt-5 sensor frame rides after the reply, once the instance is Live. It is armed
        // only when the run set `D1_AH_SENSOR_PHASE`, and it goes out exactly once.
        out.extend(self.slot_orders(now));
        out.extend(self.sensor_due(now));
        if !out.is_empty() {
            self.last_pushed = now;
        }
        out
    }

    /// ⭐⭐ The host heartbeat, on its own. **Call this on a timer as well as on inbound traffic.**
    ///
    /// Driving it only from inbound messages would be a bet that the client keeps talking - and the
    /// client's keepalive is suppressed by *its* own send-side timer (`FUN_00298C40` compares
    /// `now - ac+0xE48`, which any successful send refreshes). A quiet stretch on the client is
    /// exactly the moment our silence becomes fatal, so the listener also ticks.
    pub fn heartbeat_due(&mut self, now: Instant) -> Option<AhPush> {
        if !matches!(self.state, InstanceState::Live) {
            return None;
        }
        if now.saturating_duration_since(self.last_pushed) < self.host_heartbeat {
            return None;
        }
        self.heartbeats += 1;
        self.last_pushed = now;
        Some(self.publish_activity_state())
    }

    /// ⭐⭐ Arm the udt-5 `sensor_auth_update` frame. Pass the finished wire bytes from
    /// [`crate::codec::SchemaCodec::build_sensor`]; the instance sends them once it is [`Live`].
    ///
    /// [`Live`]: InstanceState::Live
    /// Arm the per-activity world table (see [`Self::world_table`]).
    pub fn set_world_table(&mut self, table: std::collections::HashMap<u16, ServedWorld>) {
        self.world_table = table;
    }

    /// Arm the per-activity team choice (see [`Self::sensor_team_frames`]).
    pub fn set_sensor_team_frames(
        &mut self,
        team0: Vec<u8>,
        team_minus1: Vec<u8>,
        team0_activities: std::collections::HashSet<u16>,
    ) {
        self.sensor_team_frames = Some((team0, team_minus1, team0_activities));
    }

    pub fn set_sensor_payload(&mut self, payload: Vec<u8>) {
        self.sensor_payload = Some(payload);
    }

    /// Whether a sensor frame is armed for this instance.
    pub fn sensor_armed(&self) -> bool {
        self.sensor_payload.is_some()
    }

    /// ⭐ Switch the sensor from send-once to repeating: one frame every `every` while [`Live`],
    /// still gated on the first heartbeat. `D1_AH_SENSOR_REPEAT_S` arms this. The udt-5 applier
    /// ignores a redundant phase write (same value, same generation), so repetition is safe on the
    /// client side; it exists to get one copy delivered *after* the world is resident.
    ///
    /// [`Live`]: InstanceState::Live
    pub fn set_sensor_repeat(&mut self, every: Duration) {
        self.sensor_repeat = Some(every);
    }

    /// Choose the sensor frame per send from the phase named in `path` (see
    /// [`Self::sensor_phase_file`]). `frames` holds one finished frame per allowed phase.
    /// Publish the activity index of the hash in `path`, looked up in `table`, on each join.
    /// Falls back to [`Self::activity_index`] when the file is missing or the hash is unknown.
    pub fn set_activity_follow(
        &mut self,
        path: std::path::PathBuf,
        table: std::collections::HashMap<u32, u16>,
    ) {
        self.activity_follow = Some((path, table));
    }

    /// The launched hashes `D1_AH_ACTIVITY_REMAP` serves as another activity (`main.rs`).
    pub fn set_activity_remaps(&mut self, hashes: std::collections::HashSet<u32>) {
        self.activity_remaps = hashes;
    }

    /// The activity table's hash of each index, before any remap ([`Self::followed_activity_index`]).
    pub fn set_launched_hashes(&mut self, hashes: std::collections::HashMap<u16, u32>) {
        self.launched_hashes = hashes;
    }

    pub fn set_strike_playlists(&mut self, playlists: std::collections::HashMap<u32, Vec<u16>>) {
        self.strike_playlists = playlists;
    }

    pub fn set_playlist_entries(&mut self, entries: std::sync::Arc<crate::playlist_entries::PlaylistEntries>) {
        self.playlist_entries = entries;
    }

    /// The `(hash, index)` launched on `host`, if the table knows it: the activity its startup request
    /// named, else the followed file's. The file has one line for every player of the server, so on a
    /// shared one it can name what somebody else launched since.
    /// An open area's instance plays the strike of the mission it belongs to (`mission`).
    fn followed_activity_index(&self, host: Option<u64>, mission: Option<u64>) -> Option<(u32, u16)> {
        let (path, table) = self.activity_follow.as_ref()?;
        let started = host.zip(self.group.as_ref()).and_then(|(h, g)| g.launched_activity(h));
        let hash = match started.and_then(|a| self.launched_hashes.get(&a)) {
            Some(&hash) => hash,
            None => std::fs::read_to_string(path).ok()?.trim().parse().ok()?,
        };
        if let Some(members) = self.strike_playlists.get(&hash) {
            return crate::noworld::pick_member(members, mission.or(host).unwrap_or(self.ah_id)).map(|i| (hash, i));
        }
        table.get(&hash).map(|&i| (hash, i))
    }

    /// A playlist gives the strike its player was cut off from, not another one ([`crate::goes_on`]).
    fn same_again(&self, launched: Option<(u32, u16)>, struct_image: &[u8]) -> Option<(u32, u16)> {
        use d1_oracle::activity_host::replicate_membership::{IDENTITY_SIZE, JOIN_REQUEST_IDENTITY};
        let (hash, index) = launched?;
        let same = || {
            let dir = crate::goes_on::folder()?;
            let members = self.strike_playlists.get(&hash)?;
            let here = crate::group::requested_host(struct_image).and_then(|h| self.shared_scripts.as_ref()?.activity(h));
            let cut_off = || Some(crate::goes_on::claim(&dir, None, struct_image.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE)?)?.head.activity);
            here.or_else(cut_off).filter(|i| members.contains(i))
        };
        Some((hash, same().unwrap_or(index)))
    }

    /// The index of the strike or story playlist this instance was launched from.
    fn launched_playlist(&self) -> Option<u16> {
        let (hash, _) = self.followed.filter(|(h, _)| self.strike_playlists.contains_key(h))?;
        self.launched_hashes.iter().find(|(_, h)| **h == hash).map(|(i, _)| *i)
    }

    pub fn set_sensor_phase_file(
        &mut self,
        path: std::path::PathBuf,
        frames: std::collections::BTreeMap<i8, Vec<u8>>,
    ) {
        self.sensor_phase_file = Some((path, frames));
    }

    fn current_sensor_payload(&self) -> Option<(Vec<u8>, Option<i8>)> {
        if let Some((path, frames)) = &self.sensor_phase_file {
            let phase = std::fs::read_to_string(path)
                .ok()
                .and_then(|s| s.trim().parse::<i8>().ok());
            if let Some(bytes) = phase.and_then(|p| frames.get(&p)) {
                return Some((bytes.clone(), phase));
            }
        }
        self.sensor_payload.clone().map(|b| (b, None))
    }

    /// ⭐⭐ The udt-5 `sensor_auth_update`, sent **once** after the instance reaches [`Live`]
    /// (or on an interval, in [`Self::set_sensor_repeat`] mode).
    ///
    /// It is deliberately **not** on the join path: the applier `FUN_00BAF230` resolves the
    /// activity-client world from the AH id and **drops** the frame if the world does not exist
    /// yet, and the world is not built until the activity-manager ladder reaches state 3. Reaching
    /// `Live` (all four establish messages queued) happens in the *same turn* as the join, before
    /// the client has built anything - so the trigger additionally waits for the **first
    /// heartbeat** to have fired (`heartbeats >= 1`, one `host_heartbeat` period ≈ 5 s later), by
    /// which point the run logs show the ladder has reached state 6 RUNNING and the world is
    /// resident. Gated behind the payload being armed, so a run without `D1_AH_SENSOR_PHASE` never
    /// sends it.
    ///
    /// [`Live`]: InstanceState::Live
    pub fn sensor_due(&mut self, now: Instant) -> Option<AhPush> {
        // ── stream G hook ── the instance's public events run on the host's clock.
        if let Some(p) = self.public.as_mut() {
            p.tick(now);
        }
        if !matches!(self.state, InstanceState::Live) || self.heartbeats == 0 {
            return None;
        }
        // [`Self::slot_orders`] first: a game that is granted an area fills the squads whose enemies it does not have.
        if self.group.as_ref().is_some_and(|g| g.slot_orders_due()) {
            return None;
        }
        // D1_AH_SCRIPTS_INTERACTABLE: the mission bridge's rows for this public instance's list.
        if self.sensor_sent {
            // Before any rows: a shared social space's grant follows its list.
            if let Some(push) = self.cast_grant_due(now) {
                return Some(push);
            }
            if let Some(push) = self.public_rows_due(now) {
                return Some(push);
            }
            if let Some(push) = self.ambient_rows_due(now) {
                return Some(push);
            }
        }
        // ── stream R hook ── a Crucible map's udt 5 is its match's (pvp_wire.rs).
        // the match's rows only after the plain frame loaded the map.
        let crucible_ready = self.sensors_sent >= 4;
        if let Some(c) = self.crucible.as_mut().filter(|c| crucible_ready && c.active()) {
            if let Some(s) = self.sensor_stamp.as_mut() {
                c.session_stamp = Some((s.tick(now), now));
                c.align_stamp(s.tick(now), now);
            }
            let payload = c.sensor_due(now)?;
            self.sensors_sent += 1;
            self.last_pushed = now;
            return Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }));
        }
        // D1_AH_SCRIPTS hook (script_bridge.rs): a scripted activity's udt 5 is the bridge's.
        if let Some(b) = self.script_bridge.as_mut().filter(|b| b.scripted()) {
            let frame = b.sensor_due(now);
            if let Some(r) = b.take_region_request() {
                self.spawn_phase = b.phase_name_hash();
                self.script_teleport(r, now);
            }
            let payload = frame?;
            self.sensors_sent += 1;
            self.last_pushed = now;
            return Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }));
        }
        if self.advance_mission(now) {
            self.sensor_last_sent = None;
        }
        if let Some(r) = self.pending_results.as_mut().filter(|r| r.generation != self.frames_installed) {
            // A later step invalidates the board, never the way out of this mission.
            r.board = None;
            r.first_send = None;
        }
        // Stamp mode: after a frame could not be stamped, only heartbeats until the backoff ends.
        if self
            .sensor_stamp
            .as_ref()
            .is_some_and(|s| s.backing_off(now))
        {
            return self.sensor_heartbeat(now);
        }
        // The client snapshots the board before phase 7. Count the first
        // successful send and a full resend, including for a send-once host.
        match self.sensor_repeat {
            interval if self.pending_results.is_some() => {
                // sense49: give the client at least one normal (~10 s) board window.
                let every = interval.unwrap_or_default().max(Duration::from_secs(10));
                if self.pending_results.as_ref().and_then(|r| r.first_send)
                    .is_some_and(|first| now.saturating_duration_since(first) < every)
                {
                    return self.sensor_heartbeat(now);
                }
            }
            // Send-once mode (default): silent forever after the first frame.
            None => {
                if self.sensor_sent {
                    return self.sensor_heartbeat(now);
                }
            }
            // D1_AH_REEF_AMBIENT: a space whose ambient life this host serves (social_ambient) gets
            // no more full lists once the client answered and the repeat bound is spent (a re-sent
            // list would stop its flybys mid-flight and reset its patrols); until then the repeats
            // go on at the usual cadence, as a list sent before the world is built is dropped.
            Some(_) if self.sensor_sent && self.social_ambient.as_ref().is_some_and(|a| a.settled()) => {
                return self.sensor_heartbeat(now);
            }
            Some(_) if self.sensor_sent && self.own_list_held() => return self.sensor_heartbeat(now),
            // A repeat would stop the jukebox's track, which plays again only from the next rows on.
            Some(_) if self.sensor_sent && self.list_there() && self.jukebox.as_ref().is_some_and(|j| j.playing()) => {
                return self.sensor_heartbeat(now);
            }
            Some(_) if self.sensor_sent && self.list_there() && self.temple.as_ref().is_some_and(|t| t.told()) => {
                return self.sensor_heartbeat(now);
            }
            // Repeat mode: pace on the interval since the last send.
            Some(every) => {
                if let Some(last) = self.sensor_last_sent {
                    if now.saturating_duration_since(last) < every {
                        return self.sensor_heartbeat(now);
                    }
                }
            }
        }
        let (mut payload, phase) = if let Some(r) = &self.pending_results {
            (r.board.as_ref().unwrap_or(&r.phase).clone(), None)
        } else {
            self.current_sensor_payload()?
        };
        // A shared social space's list carries no table: its grant follows (`cast_grant_due`).
        if self.cast_table().is_some() {
            if let Some(c) = self.cast.as_mut() {
                payload = c.bare.clone();
                c.sent = None;
            }
        }
        // A repeat of a public instance's own list carries the mission's rows and the player
        // row's flags as they stand, so the client's copy is not reset between full lists.
        self.follow_clock(now);
        let rows_kept = self.sensor_sent && phase.is_none() && {
            let rebuilt = self.public.as_mut().filter(|p| p.is_public_instance()).and_then(|p| p.repeat_frame(&payload));
            rebuilt.map(|f| payload = f).is_some()
        };
        if let Some(s) = self.sensor_stamp.as_mut() {
            match s.stamp(
                &mut payload,
                now,
                crate::codec::SchemaCodec::sensor_stamp_bit,
            ) {
                Ok(()) => tracing::info!("udt-5 stamped: tick {}", s.tick(now)),
                Err(e) => {
                    // Not sent: unstamped, it would re-anchor the client's clock to 0.
                    tracing::warn!("udt-5 not sent, could not stamp it: {e}");
                    return None;
                }
            }
        }
        self.sensor_sent = true;
        self.sensor_last_sent = Some(now);
        if self.in_world {
            let before = if self.list_sends.0 == self.frames_installed { self.list_sends.1 } else { 0 };
            self.list_sends = (self.frames_installed, before.saturating_add(1));
            if before == 1 && self.own_list_held() {
                self.log_list_held();
            }
        }
        if let Some(mut r) = self.pending_results.take() {
            if r.board.is_some() {
                if r.first_send.replace(now).is_some() {
                    r.board = None;
                    r.first_send = None;
                }
                self.pending_results = Some(r);
            } else {
                // Repeat mode can resend CONTINUE until the next world/step.
                self.sensor_payload = Some(r.phase);
            }
        }
        self.sensors_sent += 1;
        self.last_pushed = now;
        // Visible send accounting: RADV-12 (2026-08-11) could not tell whether the repeat sends
        // were happening at all - the arming was logged, the sends were not.
        match phase {
            Some(p) => tracing::info!("udt-5 sensor_auth_update send #{} (phase file: {p})", self.sensors_sent),
            None => tracing::info!("udt-5 sensor_auth_update send #{}", self.sensors_sent),
        }
        crate::script_bridge::dump_host_frame(&payload);
        // D1: a full list put the Reef's ambient rows back to the list's values: they go out again.
        if let Some(a) = self.social_ambient.as_mut() {
            a.mark_resend();
        }
        if let Some(j) = self.jukebox.as_mut() {
            j.tell_again();
        }
        if let Some(t) = self.temple.as_mut() {
            t.tell_again();
        }
        // The full list put the client's copy of the mission's rows back to the list's defaults:
        // they go out again as the routed delta on the next poll (run rst24).
        // A repeat built from the routed rows (above) needs no such re-send.
        if let Some(public) = self.public.as_mut().filter(|p| p.is_public_instance() && !rows_kept) {
            let n = public.mark_routed_resend();
            if n > 0 {
                if std::mem::replace(&mut self.routed_resend_logged, true) {
                    tracing::debug!("public instance {:#x}: re-sends the mission's {n} rows after its full list", self.ah_id);
                } else {
                    tracing::info!("public instance {:#x}: re-sends the mission's {n} rows after each full list (logged once)", self.ah_id);
                }
            }
        }
        Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }))
    }

    /// [`crate::shared_scripts::ScriptHandle::cast_table`] for the social space being served.
    /// `None` also without the public host's encoder and the stamp a table is sent with.
    fn cast_table(&self) -> Option<Option<d1_oracle::sensor::SensorAuthority>> {
        if self.public.is_none() || self.sensor_stamp.is_none() {
            return None;
        }
        let c = self.cast.as_ref().filter(|c| c.installed == self.frames_installed)?;
        self.script_bridge.as_ref()?.cast_table(c.world, &c.authority)
    }

    /// The areas this member runs of a shared social space, as a frame of authority alone
    /// (`init = 0`), after each list and whenever they change.
    fn cast_grant_due(&mut self, now: Instant) -> Option<AhPush> {
        self.script_bridge.as_ref()?.give_back(now);
        let table = self.cast_table()??;
        let cast = self.cast.as_mut().filter(|c| c.sent.as_ref() != Some(&table))?;
        let (public, stamp) = (self.public.as_ref()?, self.sensor_stamp.as_mut()?);
        if self.script_bridge.as_ref()?.take_fresh_squads() && !cast.squads.is_empty() {
            let built = public.encode_routed_delta(&cast.squads).and_then(|mut payload| {
                stamp.stamp_init(&mut payload, now, false, crate::codec::SchemaCodec::sensor_stamp_bit)?;
                Ok(payload)
            });
            match built {
                Ok(payload) => {
                    tracing::info!("⭐ {}: this member is back where it ran the cast: {} squads start anew", self.activity_name, cast.squads.len());
                    self.sensors_sent += 1;
                    self.last_pushed = now;
                    return Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }));
                }
                Err(e) => tracing::warn!("{}: the cast's fresh start was not sent: {e}", self.activity_name),
            }
        }
        let built = public.encode_authority(table.clone()).and_then(|mut payload| {
            stamp.stamp_init(&mut payload, now, false, crate::codec::SchemaCodec::sensor_stamp_bit)?;
            Ok(payload)
        });
        match built {
            Ok(payload) => {
                if cast.logged.as_ref() != Some(&table) {
                    tracing::info!("⭐ {}: this member's share of the cast", self.activity_name);
                    cast.logged = Some(table.clone());
                }
                cast.sent = Some(table);
                self.sensors_sent += 1;
                self.last_pushed = now;
                Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }))
            }
            Err(e) => {
                tracing::warn!("{}: the cast's grant was not sent: {e}", self.activity_name);
                None
            }
        }
    }

    /// D1: the Reef's ambient rows (`social_ambient`), the Tower's jukebox (`jukebox`) or the Iron Temple's doors (`temple`), as one udt 5 delta, `init = 0`, after the
    /// full list went out. A social space is its own host (not a public instance), so these ride
    /// their own delta, encoded by the connection's public host and stamped like every frame
    /// (stamp mode, `D1_AH_SENSOR_STAMP`); without either nothing is sent.
    fn ambient_rows_due(&mut self, now: Instant) -> Option<AhPush> {
        // The jukebox and the temple wait until the client surely has the list: their rows mean nothing before.
        let there = self.list_there();
        let public = self.public.as_ref()?;
        let stamp = self.sensor_stamp.as_mut()?;
        let clients = match (self.social_ambient.as_mut(), self.jukebox.as_mut().filter(|_| there)) {
            (Some(ambient), _) => ambient.due(self.ah_id, now, stamp.tick(now)),
            (None, Some(jukebox)) => jukebox.due(self.ah_id, now, stamp.tick(now)),
            (None, None) => self.temple.as_mut().filter(|_| there)?.due(self.ah_id, stamp.tick(now)),
        };
        if clients.is_empty() {
            return None;
        }
        let built = public.encode_routed_delta(&clients).and_then(|mut payload| {
            stamp.stamp_init(&mut payload, now, false, crate::codec::SchemaCodec::sensor_stamp_bit)?;
            Ok(payload)
        });
        match built {
            Ok(payload) => {
                tracing::info!("udt 5 delta ({} rows, the {} ambient)", clients.len(), self.activity_name);
                self.sensors_sent += 1;
                self.last_pushed = now;
                Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }))
            }
            Err(e) => {
                tracing::warn!("{} ambient rows not sent: {e}", self.activity_name);
                if let Some(a) = self.social_ambient.as_mut() {
                    a.resend_rows();
                }
                if let Some(j) = self.jukebox.as_mut() {
                    j.tell_again();
                }
                if let Some(t) = self.temple.as_mut() {
                    t.tell_again();
                }
                None
            }
        }
    }

    /// The public host is told where this connection's clock is: at 0 until its first frame is out.
    fn follow_clock(&mut self, now: Instant) {
        if let (Some(p), Some(s)) = (self.public.as_mut(), self.sensor_stamp.as_ref()) {
            p.follow_clock(s.at(now), now);
        }
    }

    /// `D1_AH_SCRIPTS_INTERACTABLE`: the rows the mission bridge routed to this public instance
    /// (and its player row's flags) as one udt 5 delta, `init = 0`, after its full list went out.
    /// Stamped like every frame (stamp mode, `D1_AH_SENSOR_STAMP`); without it nothing is sent.
    fn public_rows_due(&mut self, now: Instant) -> Option<AhPush> {
        self.follow_clock(now);
        let runs_the_world = self.group.as_ref().is_none_or(|g| g.runs_the_area());
        let public = self.public.as_mut().filter(|p| p.is_public_instance())?;
        // Before the grant: with it the game fills each squad up by what it knows to be lost.
        let squads = if runs_the_world { public.take_squads_over() } else { Vec::new() };
        if !squads.is_empty() {
            let built = public.encode_routed_delta(&squads).and_then(|mut payload| {
                let stamp = self.sensor_stamp.as_mut().ok_or("no stamp mode (D1_AH_SENSOR_STAMP)")?;
                stamp.stamp_init(&mut payload, now, false, crate::codec::SchemaCodec::sensor_stamp_bit)?;
                Ok(payload)
            });
            match built {
                Ok(payload) => {
                    tracing::info!("⭐ public instance {:#x}: this member is told what {} squads have lost before it gets the area", self.ah_id, squads.len());
                    self.told.extend(squads.into_iter().filter_map(|c| {
                        Some((crate::rows::RowKey { group: c.name_hash, kind: c.name_i8, index: c.name_sub }, c.b_value?.1))
                    }));
                    self.sensors_sent += 1;
                    self.last_pushed = now;
                    return Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }));
                }
                Err(e) => tracing::warn!("public instance {:#x}: what the squads have lost was not sent, they come back whole: {e}", self.ah_id),
            }
        }
        if let Some(grant) = if runs_the_world { public.take_over() } else { public.hand_over() } {
            let built = grant.and_then(|mut payload| {
                let stamp = self.sensor_stamp.as_mut().ok_or("no stamp mode (D1_AH_SENSOR_STAMP)")?;
                stamp.stamp_init(&mut payload, now, false, crate::codec::SchemaCodec::sensor_stamp_bit)?;
                Ok(payload)
            });
            match built {
                Ok(payload) => {
                    tracing::info!("⭐ public instance {:#x}: its world passes {} this member", self.ah_id, if runs_the_world { "to" } else { "from" });
                    self.sensors_sent += 1;
                    self.last_pushed = now;
                    return Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }));
                }
                Err(e) => tracing::warn!("public instance {:#x}: the change of who runs its world was not sent: {e}", self.ah_id),
            }
        }
        if let Some((block, grant)) = public.take_renewal(now) {
            let built = grant.and_then(|mut payload| {
                let stamp = self.sensor_stamp.as_mut().ok_or("no stamp mode (D1_AH_SENSOR_STAMP)")?;
                stamp.stamp_init(&mut payload, now, false, crate::codec::SchemaCodec::sensor_stamp_bit)?;
                Ok(payload)
            });
            match built {
                Ok(payload) => {
                    self.sensors_sent += 1;
                    self.last_pushed = now;
                    return Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }));
                }
                Err(e) => {
                    public.renewal_failed(block, now);
                    tracing::warn!("public instance {:#x}: area {block} was not granted again, retried: {e}", self.ah_id);
                }
            }
        }
        let clients = public.take_routed_delta();
        if clients.is_empty() {
            return None;
        }
        let built = public.encode_routed_delta(&clients).and_then(|mut payload| {
            let stamp = self.sensor_stamp.as_mut().ok_or("no stamp mode (D1_AH_SENSOR_STAMP)")?;
            stamp.stamp_init(&mut payload, now, false, crate::codec::SchemaCodec::sensor_stamp_bit)?;
            Ok(payload)
        });
        match built {
            Ok(payload) => {
                tracing::info!("udt 5 delta ({} rows, the mission's, public instance {:#x})", clients.len(), self.ah_id);
                self.sensors_sent += 1;
                self.last_pushed = now;
                Some(AhPush::new(self.ah_id, AhMessage::SensorAuthUpdate { payload }))
            }
            Err(e) => {
                if std::mem::replace(&mut self.routed_warn_logged, true) {
                    tracing::debug!("public instance {:#x}: the mission's rows not sent: {e}", self.ah_id);
                } else {
                    tracing::warn!("public instance {:#x}: the mission's rows not sent: {e} (retried each poll; logged once)", self.ah_id);
                }
                public.requeue_routed(&clients);
                None
            }
        }
    }

    /// In stamp mode, the 6-byte idle udt 5 when 3 s passed with no other (see [`SensorStamp`]).
    fn sensor_heartbeat(&mut self, now: Instant) -> Option<AhPush> {
        let gen = self
            .sensor_payload
            .as_ref()
            .and_then(|p| p.first().copied())?;
        let event = self.public.as_ref().is_some_and(|p| p.event_is_on());
        let stamp = self.sensor_stamp.as_mut()?;
        stamp.set_event(event);
        let payload = stamp.heartbeat_due(gen, now)?;
        self.last_pushed = now;
        Some(AhPush::new(
            self.ah_id,
            AhMessage::SensorAuthUpdate { payload },
        ))
    }

    /// The heartbeat period. The listener polls at this rate.
    pub fn host_heartbeat(&self) -> Duration {
        self.host_heartbeat
    }

    /// Override the heartbeat period. ⛔ Refused at or above [`HOST_SILENCE_LIMIT_MS`]: a heartbeat
    /// slower than the client's own host-crash timeout is not a heartbeat, it is a countdown.
    pub fn set_host_heartbeat(&mut self, period: Duration) -> bool {
        if period >= Duration::from_millis(HOST_SILENCE_LIMIT_MS) {
            return false;
        }
        self.host_heartbeat = period;
        true
    }

    /// The Activity Host's own transmit-side idle time - the quantity `FUN_0029CA00` measures on
    /// the client. Exposed so a run log can print it next to [`HOST_SILENCE_LIMIT_MS`].
    pub fn silence_on_the_wire(&self, now: Instant) -> Duration {
        now.saturating_duration_since(self.last_pushed)
    }

    /// What the content gives the served activity and the playlist it was launched from, with the knob on and outside the
    /// Crucible, whose game types keep their options to themselves.
    fn content_options(&self) -> Vec<(u32, crate::messages::OptionValue)> {
        if !self.content_options || self.activity_name.starts_with("pvp_") {
            return Vec::new();
        }
        let launched = self.followed.map(|(hash, _)| hash);
        crate::content_options::of(self.activity_index, launched, d1_bap::modifier_weeks::now(), own_rules())
    }

    /// `global_activity_state` for this instance, falling back to an empty one rather than
    /// dropping the push. Used by the join, by `udt 17`, and by the heartbeat.
    fn publish_activity_state(&self) -> AhPush {
        let mut s = GlobalActivityState::for_activity(&self.activity_name)
            .unwrap_or_else(|_| GlobalActivityState::empty());
        // ⭐⭐ The field rung 33 gates on. See `GlobalActivityState::ACTIVITY_INDEX`.
        s.set_activity_index(self.activity_index);
        // a Private Match game type is also the playlist the client takes the mode from
        let env = |k: &str| std::env::var(k).unwrap_or_default();
        let own = own_rules_for(&env("D1_AH_OWN_RULES"), &env("D1_AH_SCRIPTS_ROWS_ACTIVITIES"), self.activity_index, &self.activity_name)
            .then(|| self.launched_playlist());
        match self.playlist_entry {
            // A playlist of the Director: the client takes the mode of the entry that is played.
            Some(p) => s.set_playlist(p.playlist, p.entry),
            None => name_playlist(&mut s, self.launched_mode.unwrap_or(self.activity_index), std::env::var("D1_AH_PLAYLIST_ACTIVITIES").ok().as_deref(), public_ambient(), own),
        }
        // ⭐⭐ The field that aborts rung 33's world transition when it disagrees with content.
        s.set_activity_checksum(self.activity_checksum);
        // ⭐⭐ The bubble count + unchosen bytes that FUN_002A0320 validates right after. Bounded
        // to the 64-byte field; a too-large count is a config error, so publish what we can and let
        // the loud "bubble count mismatch" name a wrong number rather than silently truncating.
        let _ = s.set_bubble_count(self.bubble_count.min(GlobalActivityState::BUBBLE_STATE_CAPACITY as u32));
        // ⭐⭐ THEN mark the chosen bubbles `0x00`. `set_bubble_count` rewrites the whole 64-byte
        // field, so order is load-bearing. An all-`0xFF` blob passes rung 33 and then UNREGISTERS
        // every slice-set region, which is rung 34's `error.sstm_slice_not_found`.
        let _ = s.set_bubble_chosen(&self.bubble_chosen);
        if let Some(ms) = self.time_base_ms {
            s.set_time_base_ms(ms);
        }
        if let Some((region, hash)) = self.start_region {
            s.set_start_region(region, hash);
        }
        // D1_AH_CONTENT_OPTIONS: the modifiers and other options the content gives this activity and its playlist.
        for (name, value) in self.content_options() {
            if let Err(e) = s.set_option(name, value) {
                tracing::warn!("activity option {name:#010x} for activity {}: {e}", self.activity_index);
            }
        }
        // D1_AH_CRUCIBLE_IS_FFA: the client's `is_ffa` bool option (FNV-1), which makes its
        // scoreboard drop the two team widgets. Before the knob below, so an explicit option wins.
        if std::env::var("D1_AH_CRUCIBLE_IS_FFA").is_ok_and(|v| v.trim() == "1") {
            let ffa = self.crucible.as_ref().is_some_and(|c| {
                c.launch_playlist(self.followed.map(|(h, _)| h), self.activity_index).is_some_and(|h| c.launched_is_ffa(h))
            });
            if ffa {
                if let Err(e) = s.set_option(0xDBDF_F5B1, crate::messages::OptionValue::Bool(true)) {
                    tracing::warn!("is_ffa option for activity {}: {e}", self.activity_index);
                }
            }
        }
        // The score chosen in the lobby: the client has its mode's own (`score_to_win`, read at `0x4001A0`).
        let chosen = self.crucible.as_ref().filter(|_| !self.match_launched.options.is_empty()).and_then(|c| {
            c.chosen_goal(c.launch_playlist(self.followed.map(|(h, _)| h), self.activity_index)?, &self.match_launched)
        });
        if let Some(goal) = chosen {
            if let Err(e) = s.set_option(crate::scoreboard_rows::SCORE_TO_WIN, crate::messages::OptionValue::Int(goal)) {
                tracing::warn!("score_to_win for activity {}: {e}", self.activity_index);
            }
        }
        // D1_AH_ACTIVITY_OPTIONS: this activity's option list (the client copies it at its world
        // transition and builds the activity's option table from it at activity start).
        for &(name, value) in activity_options(self.activity_index) {
            if let Err(e) = s.set_option(name, value) {
                tracing::warn!("activity option {name:#010x} for activity {}: {e}", self.activity_index);
            }
        }
        AhPush::new(self.ah_id, AhMessage::GlobalActivityState(s))
    }

    /// ⭐⭐ `replicate_membership` for this instance - **the ONE place every membership field that
    /// is OURS to assert gets applied**, used by the join path AND by the `udt 17` refresh path.
    ///
    /// ## Why this is a function and not two code paths
    ///
    /// `ReplicateMembership::solo()` is a **pure ECHO** of the client's own `join_request` bytes.
    /// The client sends `udt 17 activity_client_request_state_refresh` **0.37 s after the join**
    /// (measured, `20260809-120451-MOONBASE-FRESH` 20:57:41.264 → .632) and that handler rebuilds
    /// the membership from `solo()` again - so **last writer wins**, and any field applied only on
    /// the join path is silently zeroed a third of a second later. That is exactly what happened
    /// to the PAH-tabulated region record: the client's own copy at `c_activity_client+0x3CB8`
    /// read ALL ZEROS while the identity echo in the same object was byte-correct, and rung 34
    /// task 8 parked forever on *"we do not yet have valid host-tabulated data for it. Waiting."*
    ///
    /// ⭐⭐ **THE TRANSFERABLE RULE, and the reason this is now structural rather than a second
    /// copy of the same three lines: when a re-publish path rebuilds an object from the client's
    /// own ECHO, every field that is ours to assert must be re-applied there too - ENUMERATE them,
    /// do not spot-check.** Three blob fixes in a row worked and confirmed the method while the
    /// fourth silently did not, because [`Self::publish_activity_state`] is re-derived from `self`
    /// on both paths and only the membership is an echo. Enumerating by hand is what failed; a
    /// single builder is what makes it impossible to fail again. **A new membership field belongs
    /// HERE and nowhere else** - and [`crate::controls`] asserts the two paths are byte-identical
    /// on the wire, so applying one in an arm instead goes red.
    ///
    /// ⛔ Refused, not improvised, when the request is too short: a membership with a zero identity
    /// still sets `ac+0x131 & 1` (`0x29C730` sets it unconditionally), so a fabricated one would
    /// pass the gate and then fail `FUN_0029FE70`'s slot search silently. Losing the push is louder.
    fn build_membership(&self, join_request_image: &[u8]) -> Option<ReplicateMembership> {
        let mut m = ReplicateMembership::solo(join_request_image).ok()?;
        let first = !self.published_membership;
        m.image[..4].copy_from_slice(&self.membership_update.to_le_bytes());

        // ── field 1 of 2 that is OURS: acknowledge the peer-session host ──────────────────────
        //
        // `FUN_0029FE40 -> FUN_002A4970` compares membership+0x5020 with the local host player
        // identifier. A zero here is the exact cause of the repeating matchmaking-manager line
        // "We are being identified as the host of this session, but the AH has not acknowledged
        // this". The client supplied the identity in its join request; for this deliberately solo
        // host, member 0 is the session host. As with the PAH record below, this belongs in the
        // shared builder because udt 17 re-publishes the membership immediately after the join.
        if let Err(e) = m.acknowledge_session_host(0) {
            tracing::warn!(
                "⚠ peer-session host NOT acknowledged in replicate_membership ({e}) - the world \
                 controller will remain in the host/Activity-Host disagreement loop"
            );
            return None;
        }
        if first {
            tracing::info!(
                "⭐ acknowledging membership member 0 as peer-session host at \
                 replicate_membership+0x{:04X}; FUN_0029FE40 compares this identity with the \
                 local host and the world controller will not advance while they differ",
                ReplicateMembership::ACKNOWLEDGED_SESSION_HOST
            );
        }

        m.image[ReplicateMembership::MEMBERS + ReplicateMembership::MEMBER_PROPERTIES + ReplicateMembership::MEMBER_REQUEST_TOKEN] =
            self.request_token;

        // MP(H): in a shared instance, every member's identity and properties, the occupancy masks
        // and the elected physics host replace the solo echo (crate::group).
        if let Some(link) = &self.group {
            if !link.compose(&mut m.image) {
                tracing::warn!("⚠ shared instance: membership not composed; publishing the solo echo");
            }
        }

        // ── field 2 of 2 that is OURS: the PAH-tabulated region record (rung 34 task 8) ────────
        //
        // Without it `FUN_007775B0` copies nothing into `sstm+0x490`, `FUN_0077F6B0` refuses to
        // assign the slice-set-switch task, `FUN_0077A150()` stays false and task 8 returns 0
        // forever. Applied here rather than inside `solo()` because `solo()` is the echo and this
        // is one of the two parts of the membership that are ours to assert.
        // ⚠ The FIRST build (the join) logs at INFO because that line is a run's provenance and
        // the operator reads it; every re-publish after it logs at DEBUG, because a refresh every
        // few seconds repeating the same receipt turns the run log into noise and hides the
        // warnings. The condition is the join/refresh discriminator we already track.
        if let Some((state, index, _)) = self.slice_request {
            if let Err(e) = m.set_slice_request(state, index, self.area_spawn(index)) {
                tracing::warn!("⚠ teleport request not written: {e}");
            }
        }
        if let Some(r) = self.restart_sent {
            if let Err(e) = m.set_world_restart(&r, self.slice_request.is_none()) {
                tracing::warn!("⚠ world restart not written: {e}");
            }
        }
        match self.pah_region {
            Some((region, peer, token)) => match m.set_pah_region(region, peer, token) {
                Ok(()) if first => tracing::info!(
                    "⭐ publishing PAH-tabulated region {region} for peer {peer} with transition \
                     token {token} at replicate_membership+0x{:04X} - FUN_007775B0 copies this \
                     record into sstm+0x490 iff region == sstm+0x138 AND record[0x38+{peer}] == \
                     sstm+0x1D0. ⭐ Re-applied identically on every udt-17 state refresh; a \
                     control asserts the two encodings are byte-identical.",
                    ReplicateMembership::PAH_REGIONS
                ),
                Ok(()) => tracing::debug!(
                    "PAH-tabulated region {region} re-applied for peer {peer}, token {token}"
                ),
                Err(e) => tracing::warn!(
                    "⚠ PAH-tabulated region NOT published ({e}) - rung 34 will park on 'we do not \
                     yet have valid host-tabulated data'"
                ),
            },
            None if first && !self.is_public_instance() => tracing::warn!(
                "⚠ D1_AH_SLICE_TOKEN=0 - publishing a ZEROED PAH tabulated region array at \
                 replicate_membership+0x{:04X}. FUN_007775B0 will match nothing, sstm+0x490 stays \
                 -1, and rung 34 parks forever on 'Region … is ready for switch, but we do not yet \
                 have valid host-tabulated data for it. Waiting.' That is every run before \
                 2026-08-09, kept as the bisect lever. ⇒ historicaldocs/design/rung34-task7.md",
                ReplicateMembership::PAH_REGIONS
            ),
            None => {}
        }
        // The region's public flag from the served world's content, and the ambassador's
        // matchmaking threshold (`update_public_threshold`), re-applied on every publish.
        if let Some((region, _, _)) = self.pah_region {
            if self.region_is_public(region) {
                if let Err(e) = m.set_region_public() {
                    tracing::warn!("⚠ region {region} not marked public: {e}");
                }
            }
            if matches!(self.public_threshold, Some((r, _, true)) if r == region) {
                if let Err(e) = m.set_region_threshold(true) {
                    tracing::warn!("⚠ region {region}'s matchmaking threshold not written: {e}");
                }
            }
        }
        // The public session the client reported for this region (step 5), re-applied on every
        // publish like the record itself.
        if let Some((session, host)) = self.pah_region.and_then(|(region, _, _)| self.public_session(region)) {
            if let Err(e) = m.set_region_advertisement(session, host) {
                tracing::warn!("⚠ public session not advertised: {e}");
            }
        }

        // MP(H): the other members' areas, tokens and public sessions join this player's record.
        if let Some(link) = &self.group {
            link.compose_regions(&mut m.image);
        }

        // ── stream G hook ── a public instance serves no region records: every slot 0xFFFFFFFF.
        if self.is_public_instance() {
            crate::public_host::clear_region_records(&mut m.image);
        }

        // ⚠ ANY FUTURE MEMBERSHIP FIELD GOES ABOVE THIS LINE. If you are about to add one to the
        // JoinRequest arm of `reply_to`, that is the bug this function exists to prevent.
        Some(m)
    }

    /// The protocol reply, before the heartbeat is considered.
    fn reply_to(&mut self, msg: &ClientMessage, now: Instant) -> Vec<AhPush> {
        self.last_heard = now;
        let recipient = self.ah_id;
        match msg {
            // ── rung: wait 4 join_result ───────────────────────────────────────────────────────
            ClientMessage::JoinRequest { struct_image } => {
                self.squad_live.reset();
                // A different join must never receive the previous mission's exit.
                self.pending_results = None;
                self.control_builds.clear();
                self.step_score = Default::default();
                self.step_special_weapon_granted = false;
                self.member_progress.clear();
                self.rifle_requested = false;
                self.trigger_reports.clear();
                self.gathered.clear();
                self.prison_coins = 0;
                (self.in_world, self.list_sends, self.list_answered) = (false, (0, 0), None);
                let mission = match crate::public_host::role_of_join(struct_image) {
                    crate::public_host::HostRole::PublicInstance { mission_host, .. } => Some(mission_host),
                    _ => None,
                };
                let launched = self.followed_activity_index(crate::group::requested_host(struct_image), mission);
                let launched = if mission.is_none() { self.same_again(launched, struct_image) } else { launched };
                self.lab_start = lab_start().filter(|l| launched.is_some_and(|(_, i)| i == l.from));
                // By when the Tower was launched, so that everybody in it is in the same one.
                let unix = crate::group::requested_host(struct_image).zip(self.group.as_ref()).and_then(|(h, g)| g.launched_at(h));
                let unix = unix.unwrap_or_else(|| std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs()));
                let tower = |i| Some(crate::queens_tower::served(i, unix)).filter(|i| self.world_table.contains_key(i)).unwrap_or(i);
                let followed = launched.map(|(h, i)| (h, self.lab_start.as_ref().map_or(tower(i), |l| l.index)));
                self.followed = followed;
                self.remapped_launch = followed.map(|(h, _)| h).filter(|h| self.lab_start.is_some() || self.activity_remaps.contains(h));
                if let Some((hash, index)) = followed {
                    if index != self.activity_index {
                        tracing::info!(
                            "⭐ activity follow: the client launched activity hash {hash:#010x} = index \
                             {index}; publishing it instead of {}",
                            self.activity_index
                        );
                    }
                    self.activity_index = index;
                } else if self.activity_follow.is_some() {
                    tracing::warn!(
                        "activity follow: no known launched activity; publishing the configured index {}",
                        self.activity_index
                    );
                }
                // A Private Match: the launched game type has no world; the map chosen with it has.
                let host = crate::group::requested_host(struct_image).unwrap_or(self.ah_id);
                // joining again, `activity_index` is already the map
                let mode = self
                    .launched_mode
                    .filter(|m| self.group.as_ref().and_then(|g| g.launched_map(host, *m)) == Some(self.activity_index))
                    .unwrap_or(self.activity_index);
                let map = self.group.as_ref().and_then(|g| g.launched_map(host, mode)).filter(|m| *m != mode);
                self.launched_mode = map
                    .filter(|m| self.world_table.contains_key(m) && playlist_named(mode, std::env::var("D1_AH_PLAYLIST_ACTIVITIES").ok().as_deref(), public_ambient()))
                    .map(|_| mode);
                if let (Some(_), Some(map)) = (self.launched_mode, map) {
                    tracing::info!("⭐ private match: game type {mode} on map {map}");
                    self.activity_index = map;
                }
                // A Crucible playlist of the Director: one entry of its own list, the same for everybody on this host.
                let started = self.group.as_ref().and_then(|g| g.launched_at(host)).unwrap_or(0);
                let unix = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
                self.playlist_entry = followed.and_then(|(hash, _)| self.playlist_entries.pick(hash, host ^ started, unix)).filter(|p| self.world_table.contains_key(&p.activity));
                if let Some(p) = self.playlist_entry {
                    tracing::info!("⭐ crucible playlist {}: entry {} on map {}, mode {:#010x}", p.playlist, p.entry, p.activity, p.mode);
                    (self.launched_mode, self.activity_index) = (Some(p.playlist), p.activity);
                }
                self.match_launched = crate::pvp::Launched {
                    record: self.playlist_entry.map(|p| p.mode),
                    options: self.group.as_ref().map(|g| g.chosen(host)).unwrap_or_default(),
                };
                self.presence = crate::discord_status::announce(self.activity_index, &self.presence_peer, self.fireteam_size());
                self.cast = None;
                let mut cast = None;
                if let Some(w) = self.world_table.get(&self.activity_index).cloned() {
                    tracing::info!(
                        "⭐ world table: activity index {} -> world {:?} (checksum {:#010x}, {} bubble(s))",
                        self.activity_index, w.name, w.checksum, w.bubble_count
                    );
                    self.activity_name = w.name;
                    self.activity_checksum = w.checksum;
                    let options = self.content_options();
                    if !options.is_empty() {
                        tracing::info!("⭐ activity {} (launched {:x?}): {} options of the content (D1_AH_CONTENT_OPTIONS): {options:x?}",
                            self.activity_index, self.followed.map(|f| f.0), options.len());
                    }
                    self.bubble_count = w.bubble_count;
                    self.bubble_chosen = w.chosen;
                    self.public_regions = w.public_regions;
                    // D1: the Reef's ambient life (Petra's lines, the patrols, the flybys).
                    self.social_ambient = crate::social_ambient::enabled()
                        .then(|| crate::social_ambient::SocialAmbient::for_world(&self.activity_name, now))
                        .flatten();
                    if self.social_ambient.is_some() {
                        tracing::info!("⭐ {}: the outpost's ambient life is served (social_ambient)", self.activity_name);
                    }
                    self.jukebox = crate::jukebox::Jukebox::for_world(&self.activity_name);
                    self.temple = crate::temple::Temple::for_world(&self.activity_name);
                    // The PAH region record must name the same region the client will wait on.
                    self.start_region = w.start_region.map(|r| (r, self.start_spawn(r)));
                    let region = w.start_region.unwrap_or(0);
                    if let Some((_, peer, token)) = self.pah_region {
                        self.pah_region = Some((region, peer, token));
                    }
                    let end = (crate::public_host::JOIN_IDENTITY + crate::public_host::JOIN_IDENTITY_SIZE).min(struct_image.len());
                    let identity = struct_image.get(crate::public_host::JOIN_IDENTITY..end).unwrap_or_default();
                    cast = w.cast.map(|c| {
                        let bare = c.personal.as_ref().and_then(|p| (p.0)(identity)).unwrap_or((c.team0, c.team_minus1));
                        (c.authority, bare, c.squads)
                    });
                    let waits = followed.is_some_and(|(h, _)| self.crucible.as_ref().is_some_and(|c| c.waits_for_players(host, h, &self.match_launched)));
                    let pregame = w.pregame.as_ref().filter(|_| waits).and_then(|p| (p.0)(identity));
                    if waits {
                        tracing::info!("⭐ crucible: a mode nobody comes back in: the map is served before play (lifetime 1){}", if pregame.is_none() { "; ⚠ it has no such frame" } else { "" });
                    }
                    let (w_team0, w_team_minus1) = pregame.or_else(|| w.personal.as_ref().and_then(|p| (p.0)(identity))).unwrap_or((w.team0, w.team_minus1));
                    self.sensor_payload = Some(w_team_minus1.clone());
                    self.frames_installed += 1;
                    let set = self.sensor_team_frames.take().map(|(_, _, set)| set).unwrap_or_default();
                    self.sensor_team_frames = Some((w_team0, w_team_minus1, set));
                }
                if let Some((t0, tm1, set)) = &self.sensor_team_frames {
                    let team0 = set.contains(&self.activity_index);
                    self.sensor_payload = Some(if team0 { t0.clone() } else { tm1.clone() });
                    self.frames_installed += 1;
                    tracing::info!(
                        "⭐ spawn bundle team {} for activity index {}",
                        if team0 { 0 } else { -1 },
                        self.activity_index
                    );
                }
                self.cast = cast.map(|(authority, (t0, tm1), squads)| {
                    let team0 = self.sensor_team_frames.as_ref().is_some_and(|(_, _, set)| set.contains(&self.activity_index));
                    let mut h = std::hash::DefaultHasher::new();
                    std::hash::Hash::hash(&self.activity_name, &mut h);
                    let (bare, other_team) = if team0 { (t0, tm1) } else { (tm1, t0) };
                    Cast { authority, world: std::hash::Hasher::finish(&h), bare, other_team, installed: self.frames_installed, sent: None, logged: None, squads }
                });
                // MP(H): join the shared instance the request names, and present its host id.
                // Stream O3 (integration review, finding 11): this runs before the public role
                // below, so a social space or public instance registers under the shared
                // instance's host id, not this connection's own.
                let mut group_slot = None;
                let mut group_host = None;
                // The epoch its game starts at and its entity slots: the instance's, once it has members.
                let (mut epoch, mut group_entities) = (self.replication_epoch, None);
                if let Some(link) = self.group.as_mut() {
                    match link.join(self.ah_id, struct_image) {
                        Ok((host, j)) => {
                            tracing::info!("⭐ shared instance {host:#018x}: slot {}, physics host {:?}, peers {:?}",
                                j.slot, j.physics_host, link.peers());
                            // The post-game watcher maps this connection (`s=`) to its player's store through the account.
                            if let Some(p) = link.peers().into_iter().find(|p| Some(p.1) == self.conn_id) {
                                tracing::info!("⭐ connection {} is account {:#018x}", p.1, p.2);
                            }
                            if host != self.ah_id {
                                // Claims the id: the host lives on while any member is in it.
                                self.set_ah_id(host);
                            }
                            group_host = Some(host);
                            group_slot = Some(j.slot);
                            (epoch, group_entities) = (j.epoch, Some(j.entities));
                        }
                        Err(e) => tracing::warn!("⚠ shared instance refused the join ({e}); serving it solo"),
                    }
                }
                // Stream O3 (finding 9): the shared instance's members share one script bridge.
                if let Some(host) = group_host {
                    self.join_shared_scripts(host, crate::script_bridge::ScriptBridge::new);
                }
                if mission.is_none() {
                    self.begin_at_checkpoint(struct_image);
                }
                // ── stream G hook ── a join naming a mission host is a public instance: no region
                // records, no mission steps, no frame until the client names its region (udt 21),
                // and the slot handover answered (crate::public_host).
                if let Some(p) = self.public.as_mut() {
                    // The membership peer slot is the players group's record index.
                    p.set_peer_slot(group_slot);
                    p.set_guest(group_slot.is_some() && !self.group.as_ref().is_some_and(|g| g.runs_the_area()));
                    if p.on_join(struct_image, &self.activity_name, self.ah_id, now).is_public_instance() {
                        // Stream O3 (integration review, finding 10): a public instance runs no
                        // mission script and grants nothing for the mission: the mission host
                        // (the client's other connection) does both. Its bubble's own events
                        // run in the open world (public_host.rs).
                        if self.script_bridge.take().is_some() {
                            tracing::info!("⭐ public instance: no mission script here (the mission host runs it)");
                        }
                        // stream O: the world's PUBLIC checksum (worlds.tsv), when it is known.
                        if let Some(c) = p.public_checksum(&self.activity_name) {
                            tracing::info!(
                                "⭐ public instance: publishing {:?}'s PUBLIC checksum {c:#010x} (was {:#010x})",
                                self.activity_name, self.activity_checksum
                            );
                            self.activity_checksum = c;
                        }
                        self.pah_region = None;
                        self.sensor_payload = None;
                        self.sensor_team_frames = None;
                        self.mission_steps.clear();
                        self.slot_handover = true;
                    }
                }
                // ⭐ Echo the client's whole request struct: `join_result`'s descriptor field [0]
                // IS `join_request` (tag 0x80800E98) embedded at +0x00, which is why the nonce and
                // AH id live where they do. `accepted_echoing` takes the nonce from the image, so
                // there is one source for it rather than two that can disagree.
                let mut result = JoinResult::accepted_echoing(
                    struct_image,
                    self.ah_id,
                    &self.session_id,
                    epoch,
                );
                result.keepalive_interval_ms = self.keepalive_interval.as_millis().min(
                    u128::from(u16::MAX),
                ) as u16;
                self.state = InstanceState::Joined;
                if let Some(host) = group_host {
                    result.ah_id = host;
                }
                let recipient = self.ah_id; // MP(H): the shared instance's host, if it changed
                // Kept for `udt 17`: a membership is an echo of these bytes, so a refresh that did
                // not have them would have to fabricate an identity.
                self.join_request_image = Some(struct_image.clone());
                if let Some((hash, index)) = self.followed.filter(|f| SOCIAL_SPACES.contains(&f.1)) {
                    self.keep("the arrival in social space", index, |r, who| r.medal(who, "arrived", hash));
                }
                let mut out = vec![AhPush::new(recipient, AhMessage::JoinResult(result))];

                // ⭐⭐ ALL FOUR, IN ONE BREATH - `FUN_00298EF0` is a conjunction, not a sequence.
                //
                // Read term by term, its whole body is a per-frame poll of six live flags:
                //
                // ```c
                // ac[0xE58] != 0                             // the world exists
                //   && FUN_002A2220(world)                   // udt 1  arrived  (world+0x50A8)
                //   && blob[0] != 0 && (blob[1] == 0 || *(i32*)(blob+0x10) >= 1)
                //   && vfunc[3]()                            // udt 4  ACCEPTED (ac+0x130 & 0x20)
                //   && ac+0x64AA != 0                        // udt 0  arrived
                //   && (ac+0x131 & 1)                        // udt 11 arrived
                // ```
                //
                // There is no sequencing state anywhere in it, so what the client needs is
                // **arrival-completeness, not order**. We still send them in `4 → 0 → 1 → 11`
                // because that is the order the client's *own* substep machine `FUN_00760470`
                // waits in - status 26 join, 27 entity indices, 28 instantiation - and matching a
                // ladder that only ever waits costs nothing while making the log read in ladder
                // order.
                //
                // ⭐ And all three of these are UNSOLICITED on purpose. `FUN_010579F0` (udt 0) has
                // no "was it requested?" check of any kind - it decodes, sets `ac+0x64AA = 1` and
                // ORs the mask into `ac+0x5EA8` - so waiting for udt 19, as this file used to,
                // made the whole gate depend on `*(char*)(FUN_0034D950()+0x81)`, which is `[U]`.
                // In run `20260808-234535-CODEC-LIVE2` udt 19 never came and the client timed out
                // with `EST-N AH->0 MEM-0`.
                if !self.published_state {
                    self.published_state = true;

                    // udt 0 - the entity-index gate. A full grant: the client asks for batches and
                    // returns what it does not use, and `0xB4DF80` sizes the pool at 12,288 either
                    // way. ⚠ `activity-host-contract.md` §5's "offline seam" (`memset 0xFF`) is
                    // NOT an alternative - that branch writes `db+0x120B8`, never `ac+0x64AA`,
                    // and `ac+0x64AA` is written in exactly one place in the whole image: here.
                    // MP(H): a shared instance grants by peer slot (500 each, as the live hosts did).
                    // A slot another member carries on with is not granted (crate::slot_handover).
                    let grant = group_entities.unwrap_or_else(|| self.entities.grant_all());
                    out.push(AhPush::new(recipient, AhMessage::EntitySlotsAllocated(grant)));

                    // udt 1 - ⭐ NOT `empty()`. Load-bearing three times over: establish-client,
                    // the rung-31 activity NAME, and the rung-33 world transition. `FUN_01057B80`
                    // sets `ac+0x130 |= 0x40` only on a successful decode of it.
                    out.push(self.publish_activity_state());
                    out.extend(self.publish_world_globals());

                    // udt 11 - ⭐ the last gate, and an ECHO: the member is the client, and the
                    // client's identity is the 40 bytes it just sent us at `join_request+0x10`.
                    //
                    // ⭐⭐ Built by [`Self::build_membership`], which is ALSO what the `udt 17`
                    // refresh arm below calls. Do not apply a membership field here - the refresh
                    // rebuilds this object 0.37 s later and would zero it. See that function.
                    self.restart_sent = self.world_restart();
                    if self.restart_sent.is_none() {
                        self.request_token = 0; // a new run counts its epochs from the first again
                    }
                    if let Some(m) = self.build_membership(struct_image) {
                        self.published_membership = true;
                        out.push(AhPush::new(recipient, AhMessage::ReplicateMembership(m)));
                    }
                }
                // All four of `FUN_00298EF0`'s messages are out. Anything less stays `Joined`, so
                // a run log distinguishes "we answered" from "we answered completely".
                if self.published_state && self.published_membership {
                    self.state = InstanceState::Live;
                }
                out
            }

            // ── rung: wait 0 entity_slots_allocated ───────────────────────────────────────────
            //
            // Still honoured if it comes: the client's pool policy frees down to a high-water mark
            // and re-requests below a low-water one, so a live activity does keep asking.
            ClientMessage::AllocateEntityIndices { count } => {
                let shared = self.group.as_ref().and_then(|g| g.more_slots(*count));
                let grant = shared.unwrap_or_else(|| self.entities.allocate(*count));
                self.granted_batches += 1;
                if matches!(self.state, InstanceState::Joined) {
                    self.state = InstanceState::Live;
                }
                vec![AhPush::new(recipient, AhMessage::EntitySlotsAllocated(grant))]
            }
            ClientMessage::FreeEntityIndices(mask) => {
                match &self.group {
                    Some(g) if g.slot().is_some() => g.give_back_slots(mask),
                    _ => self.entities.free(mask),
                }
                Vec::new()
            }

            // ── the lease ─────────────────────────────────────────────────────────────────────
            //
            // ⛔ NOTHING GOES BACK **FOR THIS MESSAGE**. `activity_client_keepalive_response`
            // (udt 16) is in the name table and in **no** dispatch table - the client cannot
            // handle it - and udt 15 itself has no schema tag at all: `FUN_00298C40` passes
            // descriptor `0xFFFFFFFF`, sets the raw flag, and sends one *uninitialised* stack byte.
            // There is nothing in it to read and nothing to answer.
            //
            // ⭐⭐ What keeps the session alive is [`Self::on_client_message`]'s heartbeat, which
            // this arm *reaches* by returning nothing: the client's liveness test is our transmit
            // idle time, not this message. Answering udt 15 specifically would have been the right
            // shape by accident.
            ClientMessage::Keepalive => {
                self.keepalives += 1;
                Vec::new()
            }

            // ── the client asking us to re-publish ────────────────────────────────────────────
            //
            // ⭐ `c_activity_client::vfunc[5]` (`0x29AB80`) sends this from the accept branch of the
            // `join_result` handler, and its 8-byte body leads with the membership counter the
            // client currently holds. It is the client's own cue that it wants state - so a refresh
            // re-sends the three unsolicited messages, deliberately bypassing the `published_state`
            // guard that stops the *join* from repeating them.
            ClientMessage::RequestStateRefresh { .. } => {
                self.state_refreshes += 1;
                // ⭐⭐ udt 0 goes back EMPTY. The client's apply is a DELTA, not a state:
                // `0x1018800` ORs the mask into the inbox at `ac+0x5EA8`, and `0xBB57F0` →
                // `0xB53BB0` ORs the inbox straight into each replication db's free-slot pool at
                // `db+0x120B8` with no "already in use?" check. Re-sending `granted()` here
                // re-freed every live slot, so the next allocation handed slot 0 out a second time
                // (orbit entity at `0xE2A5B`, world entity at `0x227400`), and teardown faulted in
                // `0xBC09AE` reading the record table at index -1 (run 2026-10-14-slots). An empty
                // mask still decodes and still sets `ac+0x64AA`, which is all the gate wants.
                let mut out = vec![
                    AhPush::new(recipient, AhMessage::EntitySlotsAllocated(EntitySlotMask::empty())),
                    self.publish_activity_state(),
                ];
                out.extend(self.publish_world_globals());
                // The membership stays an ECHO. With no stored request there is nothing to echo
                // and the push is lost rather than fabricated - the same rule as the join.
                //
                // ⭐⭐ AND THE PAH-TABULATED REGION MUST BE RE-APPLIED HERE, or this refresh
                // OVERWRITES the good record the join just published with a zeroed one.
                // `solo()` is a pure echo of the client's own bytes; the PAH record is the one
                // part of the membership that is ours to assert, so it does not survive a rebuild;
                // the host acknowledgement at +0x5020 has the same last-writer constraint.
                //
                // Measured live (`20260809-120451-MOONBASE-FRESH`, 2026-08-09): the client sends
                // `RequestStateRefresh` **0.37 s after the join push**, and its own copy of the
                // array at `c_activity_client+0x3CB8` (= membership object `+0x2E50`) then reads
                // ALL ZEROS - region 0, token byte 0 where we sent 1, and no `-1` terminator -
                // while the identity echo in the same object is byte-correct. `FUN_007775B0`
                // therefore matched nothing, `sstm+0x490` stayed `-1`, and rung 34 task 8 parked
                // on "we do not yet have valid host-tabulated data for it. Waiting." forever.
                //
                // ⚠ This is the "last writer wins" trap: `publish_activity_state()` above is
                // re-derived from `self`, so every *blob* knob (checksum, bubble count, bubble
                // chosen) survived a refresh - which is precisely why those three fixes worked and
                // this one silently did not. ⇒ historicaldocs/design/rung34-task7.md, status/LESSONS.md.
                //
                // ⭐⭐ THE STRUCTURAL FIX: this calls the SAME [`Self::build_membership`] the join
                // does, so the two paths cannot diverge by omission. A control asserts the two
                // pushes are byte-identical on the wire; applying a field in one arm goes red.
                if let Some(img) = self.join_request_image.clone() {
                    if let Some(m) = self.build_membership(&img) {
                        out.push(AhPush::new(recipient, AhMessage::ReplicateMembership(m)));
                    }
                }
                out
            }

            ClientMessage::ConnectivityFailure { .. } => {
                self.presence = None;
                if let Some(p) = self.public.as_mut() { p.on_leave(now); } // ── stream G hook ──
                self.state =
                    InstanceState::Evicted { reason: EvictionReason::ConnectivityFailure };
                Vec::new()
            }

            // ⛔ **NOT A GATE, AND DELIBERATELY NOT ANSWERED.** `udt 14 peer_leave_request` is the
            // client giving up. In run `20260809-054417-RUNG33-BYPASS` it arrived 0.3 s *after* the
            // client had already logged `Lost connection to activity host` and resolved the
            // instance to `error_host_crashed` - so it is downstream of the failure by a third of a
            // second. Recording it is worth doing; "handling" it would be treating the symptom.
            ClientMessage::PeerLeaveRequest { .. } => {
                self.presence = None;
                if let Some(p) = self.public.as_mut() { p.on_leave(now); } // ── stream G hook ──
                self.state = InstanceState::Evicted { reason: EvictionReason::ClientLeft };
                Vec::new()
            }

            // udt 25 abandon_entity_slots / 26 request_purge_entity_slots, answered with 23 / 24
            // when D1_AH_SLOT_HANDOVER=1, on a public instance (see [`Self::answer_slot_handover`]) and
            // where a fireteam shares the mission; in a wipe also for a lone player.
            ClientMessage::Other { user_defined_type: udt @ (25 | 26), struct_image } if self.slot_handover || self.restarting() || self.group.as_ref().is_some_and(|g| g.hands_over()) => {
                self.answer_slot_handover(*udt, struct_image).into_iter().collect()
            }

            // The session host asks for, or gives up, a place for a peer. The next poll
            // re-publishes the changed membership, which is the answer.
            ClientMessage::Other { user_defined_type: udt @ (12 | 13), struct_image } if self.group.is_some() => {
                if let Some(link) = &self.group {
                    link.on_reservation_message(*udt, struct_image);
                }
                Vec::new()
            }

            ClientMessage::ClientIdentityUpdate { struct_image } if self.group.is_some() => {
                if let Some(link) = &self.group {
                    link.on_identity_update(struct_image);
                }
                Vec::new()
            }

            // ⭐ `udt 21 client_authoritative_data_update` - the client telling us **its own**
            // authoritative state (Aldridge's model: a client holds limited authority over its own
            // biped). `FUN_0029CC20` sends it and `FUN_002987E0`'s success branch does nothing but
            // `memcpy(ac+0x6748, ac+0x6968, 0x220)` and clear the dirty mask; there is no reply
            // message for it in the 49-id space and no client handler that could receive one.
            // ⇒ **fire-and-forget, and answering it would be the udt-16 mistake again.**
            //
            // Accepted and recorded, not acted on. A stub with one peer has nothing to reserve
            // against, and `43 reservations_failed` is for failures we cannot have.
            ClientMessage::ClientAuthoritativeDataUpdate { .. }
            | ClientMessage::MembershipAcknowledgement { .. }
            | ClientMessage::ClientIdentityUpdate { .. }
            | ClientMessage::Other { .. } => Vec::new(),
        }
    }

    /// Advance the replication epoch. `[C]` a `u8`; the wire payload is `{u8 epoch, u8 suppress}`.
    ///
    /// Nothing in a stub needs to call this - it exists because the epoch is authoritative state
    /// and the AH is the only thing entitled to move it.
    pub fn advance_replication_epoch(&mut self, suppress: bool) -> AhPush {
        self.replication_epoch = self.replication_epoch.wrapping_add(1);
        AhPush::new(
            self.ah_id,
            AhMessage::AdvanceReplicationEpoch {
                epoch: self.replication_epoch,
                suppress: u8::from(suppress),
            },
        )
    }

    /// Lease enforcement. Call on a timer.
    ///
    /// Returns `Some(reason)` the first time the lease lapses; afterwards the instance stays
    /// evicted and this returns `None`, so a caller cannot log the same eviction twice.
    pub fn tick(&mut self, now: Instant) -> Option<EvictionReason> {
        if matches!(self.state, InstanceState::Evicted { .. } | InstanceState::Allocated) {
            return None;
        }
        if now.saturating_duration_since(self.last_heard) >= self.lease {
            self.state = InstanceState::Evicted { reason: EvictionReason::InactivityTimeout };
            if let Some(p) = self.public.as_mut() { p.on_lease_expired(now); }
            return Some(EvictionReason::InactivityTimeout);
        }
        None
    }

    /// How long since we last heard anything, for the run log.
    pub fn silence(&self, now: Instant) -> Duration {
        now.saturating_duration_since(self.last_heard)
    }

    /// The activity name this instance publishes.
    pub fn activity_name(&self) -> &str {
        &self.activity_name
    }

    /// Override the activity name. Takes effect on the next `global_activity_state` publication.
    pub fn set_activity_name(&mut self, name: impl Into<String>) {
        let name = name.into();
        if self.activity_name != name { self.squad_live.reset(); }
        self.activity_name = name;
    }

    /// The activity index this instance publishes at `global_activity_state+0x680`.
    pub fn activity_index(&self) -> u16 {
        self.activity_index
    }

    /// The activity framework's run, if one is going (stream O2).
    pub fn run_driver(&self) -> Option<&crate::activity_driver::RunDriver> {
        self.run_driver.as_ref()
    }

    /// The definition of what this instance plays: the launched hash when it has one; else the published activity's (the
    /// remapped index's hash: a lab launch of a stand-in has no definition of its own).
    fn framework_hash(&self, fw: &crate::activity_driver::Framework) -> Option<u32> {
        [fw.activity_hash(self.followed.map(|(h, _)| h), self.activity_index), fw.hash_of_index.get(&self.activity_index).copied()]
            .into_iter()
            .flatten()
            .find(|h| fw.lib.by_hash(*h).is_some())
    }

    /// `D1_AH_LAB_START` first, else `D1_AH_RAID_CHECKPOINTS=1`: a weekly activity (a raid) begins at the checkpoint of whoever comes first, and somebody who
    /// comes later is put where the party is.
    fn begin_at_checkpoint(&mut self, struct_image: &[u8]) {
        use d1_oracle::activity_host::replicate_membership::{IDENTITY_SIZE, JOIN_REQUEST_IDENTITY};
        // D1_AH_GOES_ON: the run this player was in when its host ended goes on.
        let taken_up = struct_image.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE)
            .and_then(|id| self.script_bridge.as_ref()?.take_up(self.activity_index, id));
        if let Some((region, spawn)) = taken_up {
            self.set_start_region(region);
            self.start_region = Some((region, spawn));
            return;
        }
        if let (Some(lab), Some(bridge)) = (self.lab_start.as_ref(), self.script_bridge.as_ref()) {
            tracing::info!("⭐ D1_AH_LAB_START: {lab:?}");
            let (index, at) = (lab.index, lab.at);
            bridge.set_start_phase(at.map(|(phase, _)| (index, phase)).into_iter().collect());
            if let Some((_, region)) = at {
                self.set_start_region(region);
            }
            return;
        }
        if !std::env::var("D1_AH_RAID_CHECKPOINTS").is_ok_and(|v| v.trim() == "1") {
            return;
        }
        let Some(fw) = crate::activity_driver::Framework::get() else { return };
        let Some(id) = struct_image.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE) else { return };
        let leader = crate::activity_driver::character_id(&crate::rewards::CharacterRef { identity: id.to_vec() });
        self.begin_raid_at(fw, leader, crate::activity_driver::unix_now());
    }

    fn begin_raid_at(&mut self, fw: &crate::activity_driver::Framework, leader: u64, now: u64) {
        let Some((hash, def)) = self.framework_hash(fw).and_then(|h| Some((h, fw.lib.by_hash(h)?))) else { return };
        if def.checkpoints != crate::encounter_framework::CheckpointPolicy::Weekly {
            return;
        }
        let Some(bridge) = self.script_bridge.as_ref() else { return };
        let region = match bridge.phase_region() {
            Some(region) => {
                self.spawn_phase = bridge.phase_name_hash();
                region
            }
            None => {
                let Some((phase, area)) = crate::encounter_framework::ActivityRun::checkpoint_phase(def, fw.store.as_ref(), hash, leader, now) else { return };
                let Some(region) = self.script_config.as_ref().and_then(|c| c.activities.get(&self.activity_index)).and_then(|a| a.region_named(&area)) else {
                    tracing::warn!("checkpoint: {} has no area {area:?}; it begins at its start", def.id);
                    return;
                };
                tracing::info!("⭐ {} begins at the checkpoint: phase {phase}, region {region}", def.id);
                bridge.set_start_phase(std::collections::HashMap::from([(self.activity_index, phase)]));
                let name = def.script.as_ref().and_then(|s| s.phases.get(phase as usize));
                self.spawn_phase = name.map(|n| crate::incident_catalog::fnv1(n));
                region
            }
        };
        self.set_start_region(region);
    }

    /// ── stream O2 ── feed the activity framework's run: a join starts it (or adds a member), the
    /// script bridge's phases and completion drive a scripted activity, the client's slice sets
    /// and trigger reports drive the rest, and its deaths and respawns drive wipes.
    fn drive_framework(&mut self, msg: &ClientMessage) {
        use crate::activity_driver::{Framework, RunDriver};
        let Some(fw) = Framework::get() else { return };
        // Stream O3 (finding 10): a public instance's connection runs no mission framework and
        // grants nothing; its mission host does.
        if self.is_public_instance() {
            return;
        }
        let scripted = self.script_bridge.as_ref().is_some_and(|b| b.scripted());
        if let ClientMessage::JoinRequest { struct_image } = msg {
            use d1_oracle::activity_host::replicate_membership::{IDENTITY_SIZE, JOIN_REQUEST_IDENTITY};
            if let Some(id) = struct_image.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE) {
                let c = crate::rewards::CharacterRef { identity: id.to_vec() };
                if !self.framework_players.contains(&c) {
                    self.framework_players.push(c.clone());
                }
                let launched = self.followed.map(|(h, _)| h);
                let hash = self.framework_hash(fw);
                if hash.is_none() && !self.framework_gap_logged {
                    self.framework_gap_logged = true;
                    match fw.activity_hash(launched, self.activity_index) {
                        Some(h) => tracing::info!("activity framework: no definition for {h:#010x}"),
                        None => tracing::info!(
                            "activity framework: no activity hash (no launched activity, and index {} is not in the activity table)",
                            self.activity_index
                        ),
                    }
                }
                match (self.run_driver.as_mut(), hash) {
                    (Some(d), Some(h)) if d.activity_hash() == h && !d.finished() => {
                        d.join(&c);
                    }
                    (_, Some(h)) => {
                        self.run_driver = RunDriver::start_installed(h, &self.framework_players, scripted).map(|(d, _)| d);
                        self.framework_gap_logged = false;
                        if let Some(d) = &self.run_driver {
                            tracing::info!(
                                "⭐ activity framework: running {} for activity {h:#010x} ({})",
                                d.run().definition().id,
                                if scripted { "the scripts drive it" } else { "the client's reports drive it" }
                            );
                        }
                    }
                    _ => {}
                }
            }
        }
        let events = self.script_bridge.as_mut().map(|b| b.take_framework_events()).unwrap_or_default();
        let Some(d) = self.run_driver.as_mut() else { return };
        for ev in events {
            d.feed(ev);
        }
        match msg {
            ClientMessage::ClientAuthoritativeDataUpdate { struct_image } => {
                let u = |o: usize| struct_image.get(o..o + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap()));
                if let (Some(index), Some(hash)) = (u(0xB8), u(0xBC)) {
                    if !matches!(hash, 0 | 0x811C_9DC5) {
                        d.on_slice(index, scripted);
                    }
                }
            }
            ClientMessage::Other { user_defined_type: 18, struct_image } => {
                let n = struct_image.get(0..4).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()));
                let types: Vec<u32> = (0..n.min(8) as usize)
                    .filter_map(|k| struct_image.get(4 + 4 * k..8 + 4 * k).map(|b| u32::from_le_bytes(b.try_into().unwrap())))
                    .collect();
                d.on_incidents(&types, struct_image, scripted);
            }
            _ => {}
        }
        d.tick(std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |t| t.as_secs()));
    }

    /// ⭐⭐ Override the activity index. Takes effect on the next `global_activity_state`.
    ///
    /// This is the number rung 33 evaluates. `D1_AH_ACTIVITY_INDEX` sets it.
    pub fn set_activity_index(&mut self, index: u16) {
        if self.activity_index != index { self.squad_live.reset(); }
        self.activity_index = index;
    }

    /// The activity checksum this instance publishes at `global_activity_state+0x5C`.
    pub fn activity_checksum(&self) -> u32 {
        self.activity_checksum
    }

    /// ⭐⭐ Override the activity checksum. Takes effect on the next `global_activity_state`.
    ///
    /// `FUN_00299100` compares this against a value resolved out of the content registry and
    /// **aborts the world transition** on disagreement. `D1_AH_ACTIVITY_CHECKSUM` sets it.
    pub fn set_activity_checksum(&mut self, checksum: u32) {
        self.activity_checksum = checksum;
    }

    /// The bubble count this instance publishes at `global_activity_state+0x10`.
    pub fn bubble_count(&self) -> u32 {
        self.bubble_count
    }

    /// ⭐⭐ Override the bubble count. Takes effect on the next `global_activity_state`.
    ///
    /// `FUN_002A0320` requires `blob+0x10 == scenario_record+0x48` (the world's bubble count) and
    /// then walks that many `blob+0x14+i` bytes, which we set to `0xFF` (unchosen). A mismatch
    /// aborts the world transition with `"invalid host activity state"` (ours 0) or
    /// `"activity client bubble count mismatch"`. `D1_AH_BUBBLE_COUNT` sets it.
    pub fn set_bubble_count(&mut self, count: u32) {
        self.bubble_count = count;
    }

    /// The bubbles this instance publishes as CHOSEN (`0x00`) at `global_activity_state+0x14`.
    pub fn bubble_chosen(&self) -> &[usize] {
        &self.bubble_chosen
    }

    /// ⭐⭐ Choose bubbles. Takes effect on the next `global_activity_state`.
    ///
    /// This is the rung-34 knob: an unchosen (`0xFF`) bubble makes `FUN_002A0320` **unregister**
    /// its slice-set region, and rung 34's `FUN_0077E440` then cannot find it
    /// (`error.sstm_slice_not_found`). `D1_AH_BUBBLE_CHOSEN` sets it.
    pub fn set_bubble_chosen(&mut self, chosen: Vec<usize>) {
        self.bubble_chosen = chosen;
    }

    /// The PAH-tabulated region record this instance publishes, if any.
    pub fn pah_region(&self) -> Option<(u32, usize, u8)> {
        self.pah_region
    }

    /// ⭐⭐ The rung-34 knob: publish a PAH-tabulated region record in `replicate_membership`.
    ///
    /// Takes effect on the next membership push - which, because `FUN_0077E5A0` resets
    /// `sstm+0x3B0` to `-1` at the start of **every** slice-set transition, is re-scanned by
    /// `FUN_007775B0` at each transition without us having to re-send anything.
    /// `D1_AH_SLICE_REGION` / `D1_AH_SLICE_TOKEN` set it. ⇒ `historicaldocs/design/rung34-task7.md`.
    /// The host teleport's request, from the client's side (labs darkwithin-0118-a and R-JEBMVPW7,
    /// 13 Dec, read from the client's "host tel_state / client tel_state" lines): the client loads
    /// the slice set on its own, then waits for the request to be in state 3 and ends its teleport
    /// within half a second of seeing it. A request that is already gone when it arrives leaves it
    /// waiting until its 120 s timeout, which kicks it to orbit (the Dome took 72 s to load).
    /// So state 1 holds until the client reports the slice set as CURRENT, then state 3 goes out
    /// and stays until well after that; the request is only dropped before an arrival when the
    /// client's own timeout has passed. `TELEPORT_FINISH_AFTER` still sends state 3 if no arrival
    /// is seen, which the client ignores while it is loading (darkwithin-0118-a).
    /// Incidents this soon after a step are the client echoing that step (a stop we sent comes
    /// back as incident 891 within half a second) and do not fire the next step.
    pub const INCIDENT_ECHO: Duration = Duration::from_secs(2);
    pub const TELEPORT_FINISH_AFTER: Duration = Duration::from_secs(20);
    /// How long state 3 stays after the client arrived.
    pub const TELEPORT_DROP_AFTER: Duration = Duration::from_secs(10);
    /// The client's own teleport timeout is 120 s; nothing the host sends after it helps.
    pub const TELEPORT_GIVE_UP: Duration = Duration::from_secs(125);
    /// With no arrival report, the script bridge is told the teleport finished this long after the
    /// request, as it was when the request was dropped then: some slice sets' reports are not
    /// read as an arrival (no name hash), and the scripts must not wait out the client's timeout.
    pub const TELEPORT_BRIDGE_AFTER: Duration = Duration::from_secs(30);

    /// Ask the group to move to slice set `r` (state 1 of the request).
    fn request_teleport(&mut self, r: u32, now: Instant) {
        self.slice_request = Some((1, r, now));
        // Arrival is taken only from a report after the request (`track_current_slice`): the
        // slice set on record can be stale while the client is on its way somewhere else.
        self.slice_arrived = false;
        self.slice_arrived_at = None;
        self.slice_bridge_told = false;
        self.membership_dirty = true;
    }

    /// ⭐ `replicate_membership` again when a teleport state changed: state 1 → 3 → dropped.
    pub fn membership_due(&mut self, now: Instant) -> Option<AhPush> {
        if let Some((state, index, at)) = self.slice_request {
            let age = now.saturating_duration_since(at);
            if self.slice_arrived && self.slice_arrived_at.is_none() {
                self.slice_arrived_at = Some(now);
            }
            // D1_AH_SCRIPTS hook (run fg2e): a scripted phase's held clock takes this as arrival.
            if !self.slice_bridge_told && (self.slice_arrived || age >= Self::TELEPORT_BRIDGE_AFTER) {
                self.slice_bridge_told = true;
                if let Some(b) = self.script_bridge.as_mut() {
                    b.teleport_finished(index, now);
                }
            }
            if state == 1 && (self.slice_arrived || age >= Self::TELEPORT_FINISH_AFTER) {
                self.slice_request = Some((3, index, at));
                self.membership_dirty = true;
                if self.slice_arrived {
                    tracing::info!("⭐ teleport to slice set {index}: the client arrived after {:.1} s; the request finishes (state 3)", age.as_secs_f32());
                } else {
                    tracing::info!("⭐ teleport to slice set {index}: no arrival after {:.0} s; state 3 goes out and stays until the client arrives", age.as_secs_f32());
                }
            } else if state == 3
                && (self.slice_arrived_at.is_some_and(|t| now.saturating_duration_since(t) >= Self::TELEPORT_DROP_AFTER)
                    || age >= Self::TELEPORT_GIVE_UP)
            {
                if !self.slice_arrived {
                    tracing::warn!("⚠ teleport to slice set {index}: the client did not report arriving within {} s; the request is dropped", Self::TELEPORT_GIVE_UP.as_secs());
                }
                self.slice_request = None;
                self.membership_dirty = true;
            }
        }
        if matches!(self.state, InstanceState::Live) {
            self.update_public_threshold(now);
        }
        // MP(H): another member joined, left or changed area, or the physics host moved.
        if let Some(link) = self.group.as_ref().filter(|_| matches!(self.state, InstanceState::Live)) {
            link.share_region(self.region_view());
        }
        if self.group.as_mut().is_some_and(|g| g.take_changed()) {
            self.membership_dirty = true;
        }
        // A round, and a wipe under a raid's own rules, wait for each player's game with the restart's last step: nobody stands up but by
        // that. Everywhere else a wipe goes by the clock, as recorded.
        let clock = self.script_bridge.as_ref().is_some_and(|b| b.world_restart().is_some() && !b.raid_rules());
        let own = if clock { Default::default() } else { self.client_restart };
        let restart = self.world_restart().map(|r| r.next_after(self.restart_sent, self.request_token, self.teleport_state, own));
        if restart != self.restart_sent {
            // This one takes the request away: only then does the game leave its black screen.
            let arrived = restart.filter(|r| r.request == 0 && self.restart_sent.is_some_and(|s| s.epoch == r.epoch && s.request != 0));
            self.restart_sent = restart;
            self.membership_dirty = true;
            if let (Some(r), Some(b)) = (arrived, self.script_bridge.as_mut()) {
                b.restart_arrived(r.epoch, now);
            }
            if let (Some(r), Some(c)) = (arrived, self.crucible.as_mut()) {
                c.restart_arrived(r.epoch, now);
            }
        }
        if !self.membership_dirty || !matches!(self.state, InstanceState::Live) {
            return None;
        }
        let img = self.join_request_image.clone()?;
        self.membership_update = self.membership_update.wrapping_add(1).max(1);
        let m = self.build_membership(&img)?;
        self.membership_dirty = false;
        self.last_pushed = now;
        tracing::info!(
            "⭐ replicate_membership re-published as update {}: teleport request {:?}, region record {:?}",
            self.membership_update,
            self.slice_request.map(|(s, i, _)| (s, i)),
            self.pah_region
        );
        Some(AhPush::new(self.ah_id, AhMessage::ReplicateMembership(m)))
    }

    /// This player's part of a shared instance's region table. A public instance has none.
    fn region_view(&self) -> Option<crate::group::RegionView> {
        let (region, _, token) = self.pah_region.filter(|_| !self.is_public_instance())?;
        Some(crate::group::RegionView {
            region,
            token,
            standing: self.current_slice.filter(|&s| s != region && self.current_slice_token != 0).map(|s| (s, self.current_slice_token)),
            public: self.region_is_public(region),
            threshold: matches!(self.public_threshold, Some((r, _, true)) if r == region),
            sessions: self.public_sessions.clone(),
            there: self.current_slice.is_none_or(|s| s == region) || self.target_search.is_some_and(|(t, _, _)| t == region),
        })
    }

    /// The next host incident to send, as udt 18 (`0x8080097D`, 716 bytes): `+0` the count (5 bits),
    /// `+4` the 12-bit types, `+0x68` an optional list (left empty), `+0xD4` the body length in bytes
    /// (9 bits) and `+0xD8` the body (up to 500 bytes).
    /// The udt-18 image a step's completion sends: the chain for its end kind and one `0x80800595`
    /// body built as the script bridge builds it (`completion::CompletionBody`, with its stand-ins),
    /// for the joined player (the first qword of its identity) and this host.
    fn completion_envelope(&self, c: StepCompletion) -> Result<Vec<u8>, String> {
        let body = self.completion_body(c)?;
        let e = d1_rsat::encode(crate::completion::BODY_TAG, &body.image()).map_err(|e| format!("the body did not encode: {e}"))?;
        crate::completion::envelope(crate::completion::chain(c.end), &e.payload, e.bits as u32)
    }

    /// The 40-byte identity of the join request, once a player has joined.
    fn joined_identity(&self) -> Option<&[u8]> {
        use d1_oracle::activity_host::replicate_membership::{IDENTITY_SIZE, JOIN_REQUEST_IDENTITY};
        self.join_request_image.as_ref()?.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE)
    }

    /// Run `f` on the rewards forwarder for the joined player (the identity of its join
    /// request), as the script bridge does for each player. Nothing when the forwarder is off
    /// (D1_REWARDS, D1_STORE, D1_STORE_CONTROL) or no player has joined.
    fn with_joined_rewards(&self, what: &str, f: impl FnOnce(&mut (dyn crate::rewards::ActivityRewards + Send), &crate::rewards::CharacterRef) -> Result<(), String>) {
        let Some(rewards) = crate::activity_driver::Framework::get().and_then(|f| f.rewards.clone()) else { return };
        let Some(id) = self.joined_identity() else { return };
        let c = crate::rewards::CharacterRef { identity: id.to_vec() };
        let result = match rewards.lock() {
            Ok(mut r) => f(&mut *r, &c),
            Err(_) => return,
        };
        if let Err(e) = result {
            tracing::warn!("{what} for {c:?}: {e}");
        }
    }

    /// The store records a step's completion for the joined player, as the script bridge's
    /// `activity_complete` does (rewards forwarder: a `completed` line in the store's command
    /// file).
    fn record_completion(&self, activity_hash: u32) {
        self.with_joined_rewards(&format!("completion of {activity_hash:#010x}"), |r, c| r.activity_completed(c, activity_hash));
    }

    /// The store records the activity a step's completion hands off to (`next=`), as the script
    /// bridge's `reward` does: the forwarder sends a `handoff` line, and the store records the next
    /// activity.
    fn record_hand_off(&self, from_hash: u32, (index, hash): (u16, u32)) {
        self.with_joined_rewards(&format!("hand-off of {from_hash:#010x} to activity {index} ({hash:#010x})"),
                                 |r, c| r.activity_hand_off(c, from_hash, index, hash));
    }

    /// The world's last restart: a raid's wipe, or a round of the Crucible.
    fn world_restart(&self) -> Option<crate::script_bridge::WorldRestart> {
        let round = || self.crucible.as_ref().filter(|c| c.active()).and_then(|c| c.world_restart());
        self.script_bridge.as_ref().and_then(|b| b.world_restart()).or_else(round)
    }

    fn completion_body(&self, c: StepCompletion) -> Result<crate::completion::CompletionBody, String> {
        use d1_oracle::activity_host::replicate_membership::JOIN_REQUEST_IDENTITY;
        let player = self.join_request_image.as_ref()
            .and_then(|img| img.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + 8))
            .map(|b| u64::from_le_bytes(b.try_into().unwrap()))
            .ok_or("no joined player identity")?;
        Ok(crate::completion::CompletionBody { instance_word: self.ah_id as u32, host: self.ah_id, player, hashes: c.hashes, end: c.end })
    }

    pub fn incident_due(&mut self) -> Option<AhPush> {
        // The listener reaches this after every frame, about 30 a second; the control file is a
        // lab hand-off that does not need that, so probe it at most every CONTROL_POLL_EVERY.
        let now = Instant::now();
        if self.last_control_poll.is_none_or(|t| now.duration_since(t) >= CONTROL_POLL_EVERY) {
            self.last_control_poll = Some(now);
            self.poll_control();
        }
        // D1_AH_SCRIPTS hook (script_bridge.rs): the completion envelope, a whole udt 18 image
        // (a chain of incidents and one body), once Live.
        if matches!(self.state, InstanceState::Live) {
            if let Some(image) = self.script_bridge.as_mut().and_then(|b| b.take_incident()) {
                return Some(AhPush::new(self.ah_id, AhMessage::Opaque { user_defined_type: 18, bytes: image }));
            }
            if let Some(image) = self.crucible.as_mut().and_then(|c| c.take_incident()) {
                return Some(AhPush::new(self.ah_id, AhMessage::Opaque { user_defined_type: 18, bytes: image }));
            }
            if !self.pending_envelopes.is_empty() {
                let image = self.pending_envelopes.remove(0);
                return Some(AhPush::new(self.ah_id, AhMessage::Opaque { user_defined_type: 18, bytes: image }));
            }
        }
        // The area's public event (D1_AH_PUBLIC_AMBIENT): what this player is told of it.
        if let (InstanceState::Live, Some(p)) = (&self.state, self.public.as_ref()) {
            if let Some(image) = p.take_event_message() {
                return Some(AhPush::new(self.ah_id, AhMessage::Opaque { user_defined_type: 18, bytes: image }));
            }
        }
        // Stream O3 (PR #328): a public event that ended in this instance: its completion incident
        // set (the tier) for this client. ⚠ The live host sent the set in one udt 18; these go one
        // incident a message, in the live order.
        if let Some(p) = self.public.as_mut().filter(|p| p.is_public_instance()) {
            for t in p.take_completion_incidents() {
                self.pending_incidents.push((t, Vec::new()));
            }
        }
        // What a Crucible match's host says to its clients itself (pvp_objectives.rs).
        if let (InstanceState::Live, Some((t, body))) = (&self.state, self.crucible.as_mut().and_then(crate::pvp_wire::CrucibleConn::take_said)) {
            self.pending_incidents.push((t, body));
        }
        if !matches!(self.state, InstanceState::Live) || self.pending_incidents.is_empty() {
            return None;
        }
        let (t, body) = self.pending_incidents.remove(0);
        Some(AhPush::new(self.ah_id, AhMessage::Opaque { user_defined_type: 18, bytes: incident_image(t, &body) }))
    }

    /// Use `path` as the control file (see [`ActivityInstance::incident_due`]).
    pub fn set_control_file(&mut self, path: std::path::PathBuf) {
        self.control_file = Some(path);
    }

    /// Name this instance's connection for `clients@<n>` control lines (the `s=` of its log lines).
    pub fn set_conn_id(&mut self, n: u64) {
        self.conn_id = Some(n);
    }

    /// Let `clients GROUP PATH` control lines publish a sensor-client list at once (the same frame a
    /// mission step builds), for trying states without a new run.
    pub fn set_control_builder(&mut self, b: ControlBuilder) {
        self.control_builder = Some(b);
    }

    fn poll_control(&mut self) {
        self.collect_step_kills();
        // Finished `clients` builds go out in the order they were asked for.
        while let Some((file, asked_at, rx)) = self.control_builds.first() {
            if self.pending_results.is_some() {
                break;
            }
            match rx.try_recv() {
                Ok(Ok(ControlFrames::Clients(_))) if *asked_at != self.frames_installed => {
                    tracing::info!("control: sensor clients {file} superseded by a mission step");
                }
                Ok(Ok(ControlFrames::Clients(frame))) => {
                    // d1-agr-replay.py waits for this acknowledgement before starting the wave.
                    tracing::info!("control: sensor clients {file} ({} bytes)", frame.len());
                    self.sensor_payload = Some(frame);
                    self.sensor_last_sent = None;
                    (self.list_sends, self.list_answered) = ((0, 0), None);
                }
                Ok(Ok(ControlFrames::Postgame { board, phase })) => {
                    self.pending_results = Some(PendingResults {
                        board, phase, first_send: None, generation: *asked_at,
                    });
                }
                Ok(Err(e)) => tracing::warn!("control: clients {file}: {e}"),
                Err(std::sync::mpsc::TryRecvError::Empty) => break,
                Err(std::sync::mpsc::TryRecvError::Disconnected) => {
                    tracing::warn!("control: clients {file}: the build stopped without a result")
                }
            }
            self.control_builds.remove(0);
        }
        // Leave the command in place while the encoder queue is full.
        if self.control_builds.len() >= MAX_CONTROL_BUILDS { return; }
        let Some(path) = self.control_file.as_ref() else { return };
        // Take the file by renaming it, then read the taken copy: a line appended after the rename
        // lands in a fresh file for the next poll instead of being lost between a read and a delete,
        // and a file that cannot be taken is left whole to be retried, never replayed. (The
        // responder's store control file uses the same rename-to-`.taken` shape.)
        let mut taken = path.clone().into_os_string();
        taken.push(".taken");
        let taken = std::path::PathBuf::from(taken);
        if !path.exists() {
            return;
        }
        // Every instance polls this file: fresh `sandbox` lines wait for the one running the mission.
        let scripted = self.script_bridge.as_ref().is_some_and(|b| b.scripted());
        if crate::script_bridge::sandbox_knob() && !scripted && only_fresh_sandbox_lines(path) {
            return;
        }
        // A `clients@<n>` line for another connection stays for that one (for as long as it is fresh).
        if only_clients_for_others(path, self.conn_id) {
            return;
        }
        // `fireteam-bots` names no connection, and whoever takes it says whose console plays the bots: one that has not joined
        // an instance leaves it.
        if self.group.as_ref().and_then(|g| g.host()).is_none() && holds_fresh_bots_line(path) {
            return;
        }
        if let Err(e) = std::fs::rename(path, &taken) {
            tracing::warn!("control: could not take {}: {e} (left in place; retried at the next poll)", path.display());
            return;
        }
        let text = std::fs::read_to_string(&taken);
        let _ = std::fs::remove_file(&taken);
        let Ok(text) = text else { return };
        for line in text.lines() {
            let f: Vec<&str> = line.split_whitespace().collect();
            // `clients GROUP PATH`: the path is the rest of the line, so a folder with a blank in it (a drive without
            // 8.3 names) arrives whole; the post-game watcher writes the long path there.
            let clients = split_clients(line.trim()).and_then(|(sel, r)| {
                let (g, file) = r.trim_start().split_once(char::is_whitespace)?;
                let file = file.trim();
                (!file.is_empty()).then_some((sel, g, file))
            });
            if let Some((sel, g, file)) = clients {
                if let Some(sel) = sel {
                    if self.conn_id.is_none() || sel.parse::<u64>().ok() != self.conn_id {
                        tracing::warn!("control: dropped {line:?}: it names connection {sel}, not this one ({:?})", self.conn_id);
                        continue;
                    }
                }
                let group = u32::from_str_radix(g.trim_start_matches("0x"), 16).ok();
                match (group, self.control_builder.clone()) {
                    (Some(_), Some(_)) if self.control_builds.len() >= MAX_CONTROL_BUILDS => {
                        tracing::warn!("control: ignored {line:?}: {MAX_CONTROL_BUILDS} sensor-client builds are already running");
                    }
                    (Some(group), Some(b)) => {
                        let team0 = matches!(&self.sensor_team_frames, Some((_, _, set)) if set.contains(&self.activity_index));
                        let (tx, rx) = std::sync::mpsc::channel();
                        let (path, team) = (file.to_string(), if team0 { 0 } else { -1 });
                        let paired = line.trim_start().starts_with("postgame");
                        let result = paired.then(|| self.mission_result()).flatten();
                        std::thread::spawn(move || {
                            let build = || {
                                if !paired {
                                    return (b.0)(group, &path, team, None).map(ControlFrames::Clients);
                                }
                                let (board, phase) = path.split_once('\t').ok_or("expected scoreboard and phase paths")?;
                                // CONTINUE is mandatory. A missing score must never
                                // cause a default (sample player) board to be built.
                                let phase = (b.0)(group, phase, team, None)?;
                                let board = result.and_then(|score| match (b.0)(group, board, team, Some(score)) {
                                    Ok(frame) => Some(frame),
                                    Err(e) => {
                                        tracing::warn!("postgame: skipping scoreboard: {e}");
                                        None
                                    }
                                });
                                Ok(ControlFrames::Postgame { board, phase })
                            };
                            let _ = tx.send(build());
                        });
                        tracing::info!("control: building sensor clients {file} off the tick");
                        self.control_builds.push((file.to_string(), self.frames_installed, rx));
                    }
                    _ => tracing::warn!("control: ignored line {line:?} (bad group, or no builder)"),
                }
                continue;
            }
            // the mod's bots join the Crucible match and report their own incidents.
            let hex64 = |s: &str| u64::from_str_radix(s.trim_start_matches("0x"), 16).ok();
            match f.as_slice() {
                // `sandbox ...` (D1_SANDBOX=1, #1150): act on the running mission; off, say so once and change nothing.
                ["sandbox", rest @ ..] => {
                    if !crate::script_bridge::sandbox_knob() {
                        if !std::mem::replace(&mut self.sandbox_warned, true) {
                            tracing::warn!("control: ignored {line:?}: `sandbox` lines need D1_SANDBOX=1 (this warning comes once)");
                        }
                    } else if let Some(b) = self.script_bridge.as_ref().filter(|b| b.scripted()) {
                        tracing::info!("⭐ control: {line:?}");
                        b.sandbox(rest);
                    } else {
                        tracing::warn!("control: ignored {line:?}: no scripted mission is running on this instance");
                    }
                    continue;
                }
                // `fireteam-bots N`: N seats in all in the fireteam of the console that holds this instance's simulation; bots, which
                // that console plays, fill what its people leave (`lab/crucible-bots/bodylab/together.py` writes it; 0 takes them out).
                ["fireteam-bots", n] => {
                    match (n.parse::<usize>().ok().filter(|n| *n < crate::group::MEMBER_CAPACITY), self.group.as_ref()) {
                        (Some(n), Some(g)) => tracing::info!("⭐ control: bots fill the fireteam to {n}{}", if g.set_bots(n) { "" } else { " (no change)" }),
                        _ => tracing::warn!("control: ignored line {line:?} (a number below 20, and D1_AH_SHARED_INSTANCES=1)"),
                    }
                    continue;
                }
                ["crucible-bot-join", id, ft] => {
                    // In a scripted mission: a player bundle of its own, so that the scripts can mark it like any player. Asked
                    // first, because a connection has its Crucible part whatever is being played.
                    let mission = self.script_bridge.as_ref().filter(|b| b.scripted());
                    match (hex64(id), hex64(ft), mission, self.crucible.as_mut()) {
                        (Some(id), Some(_), Some(b), _) => b.guest_joins(id.to_be_bytes()),
                        (Some(id), Some(ft), None, Some(c)) => c.bot_join(id, ft, Instant::now()),
                        _ => tracing::warn!("control: ignored line {line:?} (bad id, or no Crucible match)"),
                    }
                    continue;
                }
                ["crucible-bot-report", id, rest @ ..] => {
                    let inc: Vec<u32> = rest.iter().filter_map(|t| t.parse().ok()).collect();
                    match (hex64(id), self.crucible.as_mut()) {
                        (Some(id), Some(c)) => c.bot_report(id, &inc, Instant::now()),
                        _ => tracing::warn!("control: ignored line {line:?} (bad id, or no Crucible match)"),
                    }
                    continue;
                }
                _ => {}
            }
            let parsed = match f.as_slice() {
                ["incident", t, hex] => t.parse::<u32>().ok().zip(
                    (0..hex.len()).step_by(2)
                        .map(|k| hex.get(k..k + 2).and_then(|b| u8::from_str_radix(b, 16).ok()))
                        .collect::<Option<Vec<u8>>>(),
                ),
                _ => None,
            };
            match parsed {
                Some((t, body)) => {
                    tracing::info!("⭐ control: host incident {t} ({} body bytes)", body.len());
                    self.pending_incidents.push((t, body));
                }
                None if line.trim().is_empty() => {}
                None => tracing::warn!("control: ignored line {line:?} (want `incident TYPE BODYHEX` or `clients GROUP PATH`)"),
            }
        }
    }

    /// Epoch changes invalidate both counts and queued native decoder results.
    pub fn squad_epoch(&self) -> u64 { self.squad_live.epoch() }

    /// D1_AH_SCRIPTS hook (run fg2f): the client sent a udt 6 (`sensor_sense_update`), decoded or
    /// not; the script bridge takes the first as its answer to the full list.
    pub fn on_sense_payload(&mut self, now: Instant) {
        self.last_report = Some(now);
        // D1: the first udt 6 after a full list: the client holds the world (social_ambient).
        if self.sensor_sent {
            if let Some(a) = self.social_ambient.as_mut().filter(|a| !a.taken()) {
                tracing::info!("⭐ {}: the client took the list; its ambient life starts", self.activity_name);
                a.list_taken();
            }
        }
        // An answer to the first send inside the world can be a late one, to an older list or from the load: the list is
        // surely there only after a repeat as well (`own_list_held`). The repeat itself changes nothing the client would
        // answer, so in a quiet patrol no second answer comes.
        if self.list_sends.0 == self.frames_installed && self.list_sends.1 >= 1 && self.list_answered != Some(self.frames_installed) {
            self.list_answered = Some(self.frames_installed);
            if self.own_list_held() {
                self.log_list_held();
            }
        }
        if let Some(b) = self.script_bridge.as_mut() {
            b.client_sensed(now);
        }
    }

    fn log_list_held(&self) {
        tracing::info!("⭐ {}: the client holds the activity's own list; it is not repeated (D1_AH_PUBLIC_AMBIENT)", self.activity_name);
    }

    /// `D1_AH_PUBLIC_AMBIENT`: the own list (the mission host's) of a patrol, or of a mission that starts in a public
    /// area, is not repeated once the client, inside the world, was sent it twice and answered. It also names that area's rows, at their defaults, so a repeat
    /// took every enemy there out of the world until the area's own next list put it back (seen on This PC, 24 December
    /// 2026, on patrol and in Restoration).
    // shortcut: a step-driven activity still repeats its list (none starts in such an area); when one does
    fn own_list_held(&self) -> bool {
        self.list_there()
            && (self.activity_name.contains("patrol") || self.start_region.is_some_and(|(r, _)| self.region_is_public(r)))
            && !self.mission_steps.contains_key(&self.activity_index)
            && self.public.as_ref().is_some_and(|p| !p.is_public_instance() && p.selected().is_none() && p.runs_ambient())
    }

    /// The client, inside the world, was sent the list twice and answered.
    fn list_there(&self) -> bool {
        self.list_answered == Some(self.frames_installed) && self.list_sends.0 == self.frames_installed && self.list_sends.1 >= 2
    }

    /// Tests: replaces the knob `D1_AH_SCRIPTS_READY_ON_SENSE`.
    pub fn set_ready_on_sense(&mut self, on: bool) {
        self.ready_on_sense = on;
    }

    /// The player's record is served with the team the client reports for it
    /// ([`crate::row_encoders::bundle_team`]): by the scripts' bridge, or without scripts by the
    /// world's frame built for that team. A mission step's own frame stays; the next step follows.
    fn player_team_sensed(&mut self, rows: &[crate::script_bridge::PlayerRowSense]) {
        if self.crucible.as_ref().is_some_and(|c| c.active()) || self.public.as_ref().is_some_and(|p| p.is_public_instance()) {
            return;
        }
        if let Some(b) = self.script_bridge.as_ref().filter(|b| b.scripted()) {
            b.player_team_sensed(rows);
            return;
        }
        let mut teams = rows.iter().filter_map(|r| crate::row_encoders::bundle_team(&r.image));
        let Some(team) = teams.next().filter(|t| teams.all(|other| other == *t)) else { return };
        let team0 = team == 0;
        let Some((t0, tm1, set)) = self.sensor_team_frames.as_mut() else { return };
        if set.contains(&self.activity_index) == team0 {
            return;
        }
        let (old, new) = if team0 { (tm1, t0) } else { (t0, tm1) };
        if self.sensor_payload.as_ref() == Some(old) {
            self.sensor_payload = Some(new.clone());
            self.sensor_sent = false;
            self.sensor_last_sent = None;
            self.frames_installed += 1;
            if let Some(c) = self.cast.as_mut() {
                std::mem::swap(&mut c.bare, &mut c.other_team);
                (c.installed, c.sent) = (self.frames_installed, None);
            }
        }
        if team0 { set.insert(self.activity_index) } else { set.remove(&self.activity_index) };
        tracing::info!("⭐ the client's player is on team {}; activity {} is served for it", if team0 { 0 } else { -1 }, self.activity_index);
    }

    /// `D1_AH_SCRIPTS_READY_ON_SENSE`: the client's player-row senses of the current epoch. On the
    /// mission host's connection the bridge follows them; on a public instance's, the second,
    /// changed one goes to the mission bridge its join named (process-wide link).
    fn player_rows_sensed(&mut self, rows: &[crate::script_bridge::PlayerRowSense]) {
        if !self.ready_on_sense || rows.is_empty() {
            return;
        }
        let Some(id) = self.joined_identity() else { return };
        let key = crate::script_bridge::player_key(&crate::rewards::CharacterRef { identity: id.to_vec() });
        if let Some(mh) = self.public.as_ref().and_then(|p| p.mission_host()) {
            if self.public_row_sense.observe(rows, None) == crate::script_bridge::RowSense::Changed {
                if !crate::script_bridge::interaction_links().deliver_ready(mh, &key, self.ah_id) && !self.ready_drop_logged {
                    self.ready_drop_logged = true;
                    tracing::warn!(
                        "public instance {:#x}: player-row sense #2 not passed on: no mission bridge is registered for mission host {mh:#x}",
                        self.ah_id
                    );
                }
            }
        } else if let Some(b) = self.script_bridge.as_ref() {
            b.player_row_sense(&key, rows, Instant::now());
        }
    }

    pub fn on_sense_update(&mut self, update: crate::sense::SenseUpdate) {
        if update.epoch == self.squad_live.epoch() {
            if self.mission_steps.contains_key(&self.activity_index) {
                for row in update.rows.iter().filter(|r| r.kind == 2) {
                    let key = (row.group, row.index);
                    if let Some(progress) = MemberProgress::read(update.epoch, &row.image) {
                        self.member_progress.insert(key, progress);
                    } else {
                        self.member_progress.remove(&key);
                    }
                }
            }
            self.player_team_sensed(&update.player_rows);
            self.player_rows_sensed(&update.player_rows);
            if let Some(p) = self.public.as_mut() {
                p.player_rows_sensed(&update.player_rows, self.player_mirror);
                // What lives there is reported by the game that runs it: one that walked out of it reports it gone.
                if self.group.as_ref().is_none_or(|g| g.runs_the_area()) || !p.is_public_instance() {
                    p.ambient_sense(&update.counts, &update.squads);
                    p.ambient_row_states(&update.rows);
                    p.ambient_losses(&update.tallies);
                    p.squads_sensed(&update.rows);
                }
            }
            if let Some(c) = self.crucible.as_mut() {
                c.in_world = true;
                c.player_rows_sensed(&update.player_rows);
                c.row_states(&update.rows, Instant::now());
            }
        }
        // D1_AH_SCRIPTS hook (script_bridge.rs): squad senses of the current epoch.
        if let Some(b) = self.script_bridge.as_mut().filter(|_| update.epoch == self.squad_live.epoch()) {
            b.on_squad_tallies(&update.tallies);
            b.on_sense(&update.counts, &update.squads);
            b.on_row_states(&update.rows);
        } else if self.public_sense && self.script_bridge.is_none() && update.epoch == self.squad_live.epoch() {
            self.forward_sense(&update);
        }
        self.squad_live.apply(update);
    }

    /// `D1_AH_SCRIPTS_PUBLIC_SENSE`: a public instance's squad and player-monitor counts go to the
    /// mission bridge its join named (process-wide link), which takes them as its own connection's. So does what the game that
    /// runs the area says of the mission's other rows there: its objects, zones, effects and scans.
    fn forward_sense(&mut self, update: &crate::sense::SenseUpdate) {
        let Some((mh, runs)) = self.public.as_ref().and_then(|p| Some((p.mission_host()?, p.runs_the_world()))) else { return };
        let (counts, squads, tallies) = (&update.counts, &update.squads, &update.tallies);
        let rows = if runs { update.rows.as_slice() } else { &[] };
        if counts.is_empty() && squads.is_empty() && tallies.is_empty() && rows.is_empty() {
            return;
        }
        if !crate::script_bridge::interaction_links().deliver_senses(mh, counts, squads, tallies, rows) && !self.sense_drop_logged {
            self.sense_drop_logged = true;
            tracing::warn!(
                "public instance {:#x}: udt 6 counts not passed on: no mission bridge is registered for mission host {mh:#x}",
                self.ah_id
            );
        }
    }

    pub fn set_sense_ready(&mut self, ready: bool) { self.squad_live.set_ready(ready); }

    /// What this client was told of its rows' B since the last call, for the decoder of its reports.
    pub fn take_told(&mut self) -> Vec<crate::sense::ToldRow> {
        std::mem::take(&mut self.told)
    }

    /// Arm the timed mission steps (see [`MissionStep`]).
    pub fn set_mission_steps(&mut self, steps: std::collections::HashMap<u16, Vec<MissionStep>>) {
        self.mission_steps = steps;
    }

    /// `D1_AH_HOLD_STEPS_IN_SLICE_LOAD`: hold a due mission step between "client targets slice set N"
    /// and "client is now in slice set N", and release it after at most `cap` regardless.
    /// `None` (the default) leaves the steps exactly as they were.
    pub fn set_hold_steps_in_slice_load(&mut self, cap: Option<Duration>) {
        self.hold_steps_cap = cap;
    }

    /// `D1_AH_FOLLOW_PRIVATE_TARGET=1`: the region record follows a client target into a PRIVATE
    /// slice set. Its record has no name, so it carries the FNV basis `0x811c9dc5`; without the
    /// knob every such target is dropped, and a client going back into a private set it already
    /// left waits for "valid host-tabulated data" for ever (a tester's strike_oyster set 00a1,
    /// 10 Dec: 24 -> 48 -> 24 -> 64 -> back to 24 never got a record for 24). Off: unchanged.
    pub fn set_follow_private_target(&mut self, on: bool) {
        self.follow_private_target = on;
    }

    /// `D1_AH_SPAWN_TRANSITIONS=1`: the start region and the host's moves name the mission's spawn
    /// point ([`crate::spawn_transitions`]). Off, or for an area without one: the empty name.
    pub fn set_spawn_transitions(&mut self, on: bool) {
        self.spawn_transitions = on;
    }

    fn area_spawn(&self, region: u32) -> u32 {
        self.spawn_transitions
            .then(|| {
                let phase = self.spawn_phase.and_then(|p| crate::spawn_transitions::phase(&self.activity_name, p));
                phase.or_else(|| crate::spawn_transitions::area(&self.activity_name, region))
            })
            .flatten()
            .unwrap_or(crate::spawn_transitions::UNNAMED)
    }

    fn start_spawn(&self, region: u32) -> u32 {
        self.spawn_transitions
            .then(|| crate::spawn_transitions::start_point(self.activity_index).or_else(|| crate::spawn_transitions::start(&self.activity_name)))
            .flatten()
            .unwrap_or_else(|| self.area_spawn(region))
    }

    /// Whether the client is past the trigger the first of `steps` waits for: it reported it, or one that a later step waits
    /// for, or it is in the area the way leads to. An area only a later trigger leads to says nothing about this one.
    fn past_trigger(&self, steps: &[MissionStep]) -> bool {
        let mut triggers = 0;
        steps.iter().any(|step| match step.when {
            StepWhen::OnTrigger { ref alternatives, group, kind, index, .. } => {
                triggers += 1;
                self.trigger_reports.iter().any(|(n, used)| !used && (*n == (group, kind, index) || alternatives.contains(n)))
            }
            StepWhen::OnSlice { slice, .. } => triggers < 2 && self.current_slice == Some(slice),
            _ => false,
        })
    }

    /// A run of encounter triggers may be marked with the area beyond it.
    /// On confirmed arrival skip the stale waves together, never replay them
    /// in the new area. The slice step itself still sends its normal payload.
    fn past_waves(&self, steps: &[MissionStep], first: usize) -> usize {
        let Some(slice) = self.current_slice else { return first };
        let n = steps[first..].iter().take_while(|s| matches!(s.when,
            StepWhen::OnTrigger { until: Some(end), .. } if end == slice)).count();
        if matches!(steps.get(first + n).map(|s| &s.when), Some(StepWhen::OnSlice { slice: end, .. }) if *end == slice) {
            first + n
        } else { first }
    }

    /// Move to the latest mission step that is due. Returns true when the step changed, so the
    /// caller sends its state now instead of waiting for the repeat interval.
    fn advance_mission(&mut self, now: Instant) -> bool {
        let Some(steps) = self.mission_steps.get(&self.activity_index) else {
            return false;
        };
        let t0 = *self.mission_t0.get_or_insert(now);
        let elapsed = now.saturating_duration_since(t0);
        let mut i = self.mission_step.map_or(0, |s| s + 1);
        if i < steps.len() {
            i = self.past_waves(steps, i);
        }
        // A player can leave a non-blocking flight behind. Retire only the
        // scenic steps preceding the reported exit, never a combat gate.
        if matches!(steps.get(i).map(|s| &s.when), Some(StepWhen::OnMembers { .. })) {
            let end = i + steps[i..].iter().take_while(|s| matches!(s.when,
                StepWhen::OnMembers { .. } | StepWhen::AfterPrevious(_) | StepWhen::IfWaiting(_))).count();
            if matches!(steps.get(end).map(|s| &s.when), Some(StepWhen::OnTrigger { .. })) && self.past_trigger(&steps[end..]) {
                i = end;
            }
        }
        if matches!(steps.get(i), Some(MissionStep { when: StepWhen::IfWaiting(_), .. })) && self.past_trigger(&steps[i + 1..]) {
            tracing::info!("⭐ mission step {i}: left out, the client is past the next step's trigger");
            i += 1;
        }
        // The activity this schedule completes, if any step does (its started/ended below).
        let completes = steps.iter().find_map(|s| s.complete);
        let Some(step) = steps.get(i).cloned() else {
            return false;
        };
        let prev = self.mission_step_at.unwrap_or(t0);
        let past = self.past_trigger(&steps[i..]);
        // A step already held was due when it was held (a consumed trigger report stays consumed).
        let due = self.held_step == Some(i) || match step.when {
            StepWhen::At(d) => elapsed >= d,
            StepWhen::AfterPrevious(d) | StepWhen::IfWaiting(d) => now.saturating_duration_since(prev) >= d,
            StepWhen::OnTrigger { ref alternatives, group, kind, index, timeout, .. } => {
                let hit = self.trigger_reports.iter_mut().find(|(n, used)| !used && (*n == (group, kind, index) || alternatives.contains(n)));
                let reported = hit.is_some();
                if let Some((_, used)) = hit {
                    *used = true;
                    tracing::info!("⭐ mission step {i}: player trigger {group:#010x}/{kind:#x}/{index}");
                }
                // It passed the trigger without a report.
                let beyond = !reported && past;
                if beyond {
                    tracing::info!("⭐ mission step {i}: the client is past player trigger {group:#010x}/{kind:#x}/{index}");
                }
                reported || (beyond && (group, kind, index) != (0x992b_b471, 0x1d, 35))
                    || now.saturating_duration_since(prev) >= timeout
            }
            StepWhen::OnMembers { group, ref members, minimum } => {
                now.saturating_duration_since(prev) >= minimum && members.iter().all(|&(index, cookie, atoms, drop)| {
                    // The exit ability may dispose the pilot before it can send a final PC.
                    // Only a previously live, now empty Skiff may satisfy an exit this way.
                    let departed = group == 0x9243_dffb && matches!(index, 5 | 7 | 9 | 11)
                        && cookie == 2 && drop == 0 && self.squad_live.cleared(group, &[index - 1]);
                    departed || self.member_progress.get(&(group, index)).is_some_and(|p| p.finished(self.squad_epoch(), cookie, atoms, drop))
                })
            }
            StepWhen::OnSquadsSeen { group, ref cohort, minimum } => {
                now.saturating_duration_since(prev) >= minimum && self.squad_live.seen_alive(group, cohort)
            }
            StepWhen::OnSquadsCleared { group, ref cohort, ref waves, timeout } => {
                let cleared = self.squad_live.cleared(group, cohort) && self.squad_live.no_active_waves(group, waves);
                if cleared {
                    tracing::info!("⭐ mission step {i}: cohort {group:#010x}:{cohort:?} is exactly zero in epoch {}", self.squad_epoch());
                } else if now.saturating_duration_since(prev) >= timeout && self.squad_hold_logged != Some(i) {
                    tracing::warn!("mission step {i}: cohort {group:#010x}:{cohort:?} deadline reached; HOLD (missing/alive/invalid/stale/pending sense evidence)");
                    self.squad_hold_logged = Some(i);
                }
                cleared
            }
            StepWhen::OnReport { timeout } => {
                let reported = self.last_report.is_some_and(|at| at >= prev);
                if reported {
                    tracing::info!("⭐ mission step {i}: the client reports from the world");
                }
                reported || now.saturating_duration_since(prev) >= timeout
            }
            StepWhen::OnSlice { slice, timeout } => {
                let here = self.current_slice == Some(slice);
                if here {
                    tracing::info!("⭐ mission step {i}: the client is in slice set {slice}");
                }
                here || now.saturating_duration_since(prev) >= timeout
            }
            StepWhen::OnIncident { incidents, timeout } => {
                let reported = self.incidents.iter().find(|(t, at)| {
                    incidents.contains(t) && at.saturating_duration_since(prev) >= Self::INCIDENT_ECHO
                });
                if let Some((t, _)) = reported {
                    tracing::info!("⭐ mission step {i}: the client reported incident {t}");
                }
                // A scene one member ends is over for the fireteam: the leader's next move takes them
                // all along, and a member still watching would never be credited.
                let shared = completes.filter(|c| c.end == crate::row_encoders::EndKind::Cinematic).zip(self.group.as_ref());
                let over = match shared {
                    Some((c, g)) if reported.is_some() => {
                        g.end_cinematic(c.hashes.activity, i);
                        true
                    }
                    Some((c, g)) => g.cinematic_over(c.hashes.activity, i),
                    None => false,
                };
                if over && reported.is_none() {
                    tracing::info!("⭐ mission step {i}: a fireteam member finished or skipped this scene");
                }
                reported.is_some() || over || now.saturating_duration_since(prev) >= timeout
            }
        };
        if !due {
            return false;
        }
        if let (Some(cap), Some((target, since))) = (self.hold_steps_cap, self.slice_load) {
            if now.saturating_duration_since(since) >= cap {
                tracing::warn!(
                    "mission step {i}: no arrival in slice set {target} after {:.0} s; releasing held steps anyway",
                    now.saturating_duration_since(since).as_secs_f32()
                );
                self.slice_load = None;
            } else if step.region.is_none() {
                // A step with a region IS the host teleport that starts the slice handshake; holding
                // it behind another transition would stall that handshake, so it is never held.
                if self.held_step != Some(i) {
                    tracing::info!("⭐ held mission step {i} until the client is in slice set {target}");
                    self.held_step = Some(i);
                }
                return false;
            }
        }
        if self.held_step.take() == Some(i) {
            tracing::info!("⭐ released held mission step {i}");
        }
        // A buffered report cannot equip the player before the rifle objective.
        if self.activity_index == 164 && matches!(step.when,
            StepWhen::OnTrigger { group: 0x992b_b471, kind: 0x1d, index: 35, timeout: Duration::MAX, .. })
        {
            self.request_rifle();
        }
        let team0 = matches!(&self.sensor_team_frames, Some((_, _, set)) if set.contains(&self.activity_index));
        if let Some((t, mut body)) = step.incident.clone() {
            readdress(&mut body, crate::registry::FIRST_ACTIVITY_HOST_ID, self.ah_id);
            tracing::info!("⭐ mission step {i}: host incident {t} ({} body bytes)", body.len());
            self.pending_incidents.push((t, body));
        }
        if let Some(c) = step.complete {
            match self.completion_envelope(c) {
                Ok(image) => {
                    tracing::info!(
                        "⭐ mission step {i}: activity {:#010x} complete; host incidents {:?} with one 0x80800595 body",
                        c.hashes.activity, crate::completion::chain(c.end)
                    );
                    self.pending_envelopes.push(image);
                    self.record_completion(c.hashes.activity);
                    if let Some(next) = c.next {
                        tracing::info!("⭐ mission step {i}: activity {:#010x} hands off to activity {} ({:#010x})", c.hashes.activity, next.0, next.1);
                        self.record_hand_off(c.hashes.activity, next);
                    }
                }
                Err(e) => tracing::warn!("** NAMED GATE ** mission step {i}: the completion is not sent: {e}"),
            }
        }
        // As the script bridge does for a scripted activity (runs fg2j, rev5-rev6b): the store's
        // current activity names the one a completing schedule serves from its first step
        // (`started`: field [6], completed 0, as the live push at the join), and a cinematic's 8
        // clears it (`ended`: `ffff`, pushed with the reply to the client's next 104).
        if let Some(c) = completes {
            if i == 0 {
                tracing::info!("⭐ mission step {i}: activity {:#010x} started (the store's current activity)", c.hashes.activity);
                self.with_joined_rewards("start", |r, who| r.activity_started(who, c.hashes.activity));
            }
            if step.lifetime == Some(8) && c.end == crate::row_encoders::EndKind::Cinematic {
                tracing::info!("⭐ mission step {i}: activity {:#010x} ends at the 8 (the store clears its current activity)", c.hashes.activity);
                self.with_joined_rewards("end", |r, who| r.activity_ended(who, c.hashes.activity));
            }
        }
        let (t0, tm1) = step
            .personal
            .as_ref()
            .zip(self.joined_identity())
            .and_then(|(p, id)| (p.0)(id))
            .unwrap_or((step.team0, step.team_minus1));
        self.sensor_payload = Some(if team0 { t0 } else { tm1 });
        self.frames_installed += 1;
        if let Some(r) = step.region {
            // The host teleport: ask the group to move to slice set `r` and table its region.
            self.set_start_region(r);
            // Each transition advances the client's token (`t + 1`, skipping 0); the region record
            // matches only with the token of THIS transition (run agr8: token 1 left the client
            // "waiting for valid host-tabulated data" on PRV112.1).
            if let Some((region, peer, token)) = self.pah_region {
                self.pah_region = Some((region, peer, if token == u8::MAX { 1 } else { token + 1 }));
            }
            self.request_teleport(r, now);
        }
        if step.results.is_some() {
            // d1-postgame-watch.py and d1-agr-postgame-watch.ps1 read this line, before the step's own.
            tracing::info!("⭐ mission step {i}: the schedule shows this player's results itself");
        }
        tracing::info!(
            "⭐ mission step {i} at +{:.0} s for activity index {}{}",
            elapsed.as_secs_f32(),
            self.activity_index,
            step.region.map(|r| format!(", region {r}")).unwrap_or_default()
        );
        self.mission_step = Some(i);
        self.mission_step_at = Some(now);
        if let Some((group, list)) = step.results {
            self.build_results(group, list, if team0 { 0 } else { -1 });
        }
        true
    }

    /// `results=` on a mission step: its list with this player's results, built off the tick as a `clients` control line is. A
    /// step that fires meanwhile keeps its own list. Without results nothing is sent: never the sample's.
    fn build_results(&mut self, group: u32, list: String, team: i32) {
        self.collect_step_kills();
        let (Some(b), Some(result)) = (self.control_builder.clone(), self.mission_result()) else {
            tracing::warn!("mission results: no builder or no joined player; the board stays empty");
            return;
        };
        let (tx, rx) = std::sync::mpsc::channel();
        let path = list.clone();
        std::thread::spawn(move || {
            let _ = tx.send((b.0)(group, &path, team, Some(result)).map(ControlFrames::Clients));
        });
        self.control_builds.push((list, self.frames_installed, rx));
    }

    /// Answer udt 25 and 26 (`D1_AH_SLOT_HANDOVER=1`; see [`Self::answer_slot_handover`]).
    pub fn set_slot_handover(&mut self, on: bool) {
        self.slot_handover = on;
    }

    /// The entity-slot handover as the live host ran it (notes/d1-live-captures-2026-11-05.md,
    /// "Entity-slot handover"): the client abandons slots as it leaves bubbles (udt 25
    /// `abandon_entity_slots`, {u8, slot set at +0x04, u3 at +0x604}) and the host claims them
    /// back (udt 23 `claim_authority_over_abandoned_entity_slots`, the same layout, with the
    /// client's set and u3 = 4); then the client asks to purge (26 `request_purge_entity_slots`,
    /// {u3 = 4, slot set}) and the host purges (24 `purge_abandoned_entity_slots`, {u3 = 4, u8,
    /// slot set}). The live host's u8s were one counter across its 23s and 24s, from 1.
    ///
    /// Not reproduced: the live host merged 25s that arrived together into one 23, and sent a few
    /// 23s unprompted. One answer per message here.
    ///
    /// In a shared instance the answers are the instance's ([`crate::slot_handover`]): every member gets its own, in order
    /// ([`Self::slot_orders`]).
    ///
    /// What a game lets go of while its world starts again (a wipe) is for nobody: what the dead dropped, a Swordbearer's sword.
    /// Unpurged it is made anew in every later try, one more each wipe.
    fn answer_slot_handover(&mut self, udt: u32, image: &[u8]) -> Option<AhPush> {
        const SET: std::ops::Range<usize> = 4..0x604;
        if let Some(link) = self.group.as_ref().filter(|g| g.slot().is_some()) {
            let slots = crate::slot_handover::slots_of(image)?;
            let (area, n) = (usize::from(*image.first()?), slots.count());
            if udt == 25 && !self.restarting() {
                let heir = link.abandon_slots(area, &slots);
                tracing::info!("⭐ shared instance {:#018x}: peer slot {:?} left {n} entities behind in area {area}: peer slot {heir:?} carries on with them: {slots}", self.ah_id, link.slot());
            } else {
                link.purge_slots(&slots);
                tracing::info!("⭐ shared instance {:#018x}: nothing is left in {n} entity slots, says peer slot {:?}: {slots}", self.ah_id, link.slot());
            }
            return None;
        }
        let set = image.get(SET)?;
        self.slot_handover_seq = self.slot_handover_seq.wrapping_add(1);
        let seq = self.slot_handover_seq;
        let (answer, bytes) = match udt {
            25 if !self.restarting() => {
                let mut b = vec![0u8; 0x608];
                b[0] = seq;
                b[SET].copy_from_slice(set);
                b[0x604] = 4;
                (23, b)
            }
            25 | 26 => {
                let mut b = vec![0u8; 0x604];
                b[0] = 4;
                b[1] = seq;
                b[SET].copy_from_slice(set);
                (24, b)
            }
            _ => return None,
        };
        tracing::info!("⭐ udt {udt} from the client: answering udt {answer} with its slot set, counter {seq}");
        Some(AhPush::new(self.ah_id, AhMessage::Opaque { user_defined_type: answer, bytes }))
    }

    /// The client's world starts again (see [`crate::script_bridge::ClientRestart`]).
    fn restarting(&self) -> bool {
        self.client_restart.state != 0
    }

    /// Two or more players share the enemies of this instance: a mission's or a public area's, not a match (one area that
    /// nobody leaves) and not a social space.
    fn shares_a_fight(&self) -> bool {
        self.group.as_ref().is_some_and(|g| g.peers().len() > 1) && self.has_a_fight()
    }

    /// A public area, or the patrol that its players came with.
    fn is_patrol_ground(&self) -> bool {
        self.public.as_ref().is_some_and(|p| p.is_public_instance()) || self.activity_name.contains("patrol")
    }

    fn has_a_fight(&self) -> bool {
        !self.crucible.as_ref().is_some_and(|c| c.active())
            && crate::open_world::SocialSpace::from_world_name(&self.activity_name).is_none()
    }

    /// The slot handover's steps this connection has to send. Before any grant of authority: a game that is granted an area
    /// makes the enemies it does not have.
    pub fn slot_orders(&mut self, now: Instant) -> Vec<AhPush> {
        let Some(link) = self.group.as_ref() else { return Vec::new() };
        // For good: the last one of a fireteam still has what the others left him. On patrol also for a lone player, who walks in
        // and out of the same areas.
        let patrol = self.is_patrol_ground() && self.has_a_fight();
        let social = crate::open_world::SocialSpace::from_world_name(&self.activity_name).is_some();
        if link.peers().len() > 1 || patrol {
            link.set_hands_over(patrol || social || self.shares_a_fight());
        }
        link.set_social(social);
        link.tick(now);
        let orders = link.take_slot_orders();
        orders
            .into_iter()
            .map(|o| {
                let (user_defined_type, bytes) = o.message();
                AhPush::new(self.ah_id, AhMessage::Opaque { user_defined_type, bytes })
            })
            .collect()
    }

    /// Serve a world clock base in ms (see `GlobalActivityState::TIME_BASE_MS`).
    pub fn set_time_base_ms(&mut self, ms: u64) {
        self.time_base_ms = Some(ms);
    }

    /// Send udt 2 `world_globals_state` with this tick period on join and on every state refresh.
    pub fn set_world_period_ms(&mut self, ms: f32) {
        self.world_period_ms = Some(ms);
    }

    /// ⭐ udt 2 `world_globals_state` (`0x80800DC1`, 8 bytes: u32 enabled, f32 tick period in ms).
    /// The client copies it to world `+0x14` (`0x2A2CA0`). Without it the world tick period stays
    /// 0, so the activity clock never advances: an armed player trigger's last-report tick never
    /// passes its arming tick and it reports continuously (run sense37 read the period as 0 and
    /// trigger 40's last-report tick as `INT_MIN`; the engine itself runs at 30 ticks/s).
    fn publish_world_globals(&self) -> Option<AhPush> {
        let ms = self.world_period_ms?;
        let mut image = 1u32.to_le_bytes().to_vec();
        image.extend_from_slice(&ms.to_le_bytes());
        Some(AhPush::new(self.ah_id, AhMessage::Opaque { user_defined_type: 2, bytes: image }))
    }

    /// Record the client's current slice set from udt 21 (`+0xB8` = {10-bit index, name hash}).
    /// The update is a delta: the record is absent when its hash is 0 (or it is index 0 with the
    /// FNV basis, the unset record); a private slice set's record carries the FNV basis.
    fn track_current_slice(&mut self, image: &[u8]) {
        let u = |o: usize| image.get(o..o + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap()));
        let (Some(index), Some(hash)) = (u(0xB8), u(0xBC)) else { return };
        // Diagnostic (7 November 2026): in cinematic worlds this tracker never saw the slice set a
        // host teleport moved the client to (cine_reveal 26, The Awoken 1), so their `%S` gates
        // waited out their fallbacks. Log the raw current and target records whenever they change.
        let seen = (index, hash, u(0x158).unwrap_or(0), u(0x15C).unwrap_or(0), image.get(0x1F8).copied().unwrap_or(0));
        if self.slice_records_seen != Some(seen) {
            tracing::info!(
                "udt 21 slice records: current {:#x}/{:#010x}, target {:#x}/{:#010x}, token {} ({} B)",
                seen.0, seen.1, seen.2, seen.3, seen.4, image.len()
            );
            self.slice_records_seen = Some(seen);
        }
        let index = index & 0x3FF;
        // Absent: hash 0, the "none" index 0x3FF, or the FNV basis on index 0. A PRIVATE slice set
        // has no name, so its record carries the FNV basis (run awk6: `0x11/0x811c9dc5` after the
        // join, The Awoken's PRV17.17); rejecting every basis hash hid the private slice sets the
        // host teleports to, and the `%S` mission gates waited out their fallbacks.
        let absent = hash == 0 || index == 0x3FF || (hash == 0x811C_9DC5 && index == 0);
        // Slice set 0 itself (the Crucible maps) is reported like the unset record. There the trip is
        // over once the target, with its transition token, has gone back to "none".
        let in_slice_0 = index == 0 && seen.2 & 0x3FF == 0x3FF && seen.4 != 0;
        if absent && !in_slice_0 {
            return;
        }
        if let Some(g) = &self.group {
            g.arrived();
        }
        if absent && !matches!(self.slice_request, Some((_, 0, _))) {
            return;
        }
        // A report naming the requested slice set after the request is the arrival, also when
        // it is the set already on record.
        if matches!(self.slice_request, Some((_, r, _)) if r == index) {
            self.slice_arrived = true;
        }
        self.in_world = true;
        if self.current_slice == Some(index) {
            return;
        }
        tracing::info!("⭐ client is now in slice set {index} (hash {hash:#010x}, was {:?})", self.current_slice);
        if self.current_slice.is_some() { self.squad_live.reset(); }
        self.current_slice = Some(index);
        if let Some(g) = &self.group {
            g.in_area(index, self.last_heard);
        }
        self.current_slice_token = image.get(0x1F8).copied().unwrap_or(0);
        if matches!(self.slice_load, Some((target, _)) if target == index) {
            self.slice_load = None;
        }
    }

    /// Move the region record to the slice set the client targets (see [`Self::on_client_message`]).
    /// Returns true when it moved.
    fn follow_slice_target(&mut self, image: &[u8], now: Instant) -> bool {
        const TARGET: usize = 0x158;
        // 0x80800C56[1] @0xB8 -> 0x80800D9F[2] @0x140, an 8-bit field.
        // Native 56578: this matches sstm+0x1D0, including a same-region retry.
        const TOKEN: usize = 0x1F8;
        let index = |o: usize| image.get(o..o + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap()) & 0x3FF);
        let (Some(target), Some(&client_token)) = (index(TARGET), image.get(TOKEN)) else {
            return false;
        };
        // Do not act on an uninitialised baseline or a cleared target. Token zero is
        // reserved; the client skips it on wrap. Preserve the explicit no-PAH bisect.
        let target_hash = image.get(TARGET + 4..TARGET + 8).map(|b| u32::from_le_bytes(b.try_into().unwrap()));
        // The empty-name hash is "unset" only on index 0 when D1_AH_FOLLOW_PRIVATE_TARGET is on
        // (a private slice set's record carries it on its real index); without it, it is always unset.
        // But for the area a restart of the world sends it to: a Crucible map has one, on index 0 and without a name. Left
        // unanswered, the client waits for it until the wipe times out (120 s) and goes to orbit.
        let sent_there = self.restart_sent.is_some_and(|r| r.step > 0 && r.area == Some((target, 0x811C_9DC5)));
        let unset_name = target_hash == Some(0x811C_9DC5) && (!self.follow_private_target || target == 0) && !sent_there;
        if matches!(target_hash, None | Some(0)) || unset_name || target == 0x3FF || client_token == 0 {
            return false;
        }
        match self.pah_region {
            Some((region, peer, token)) if (region, token) != (target, client_token) => {
                self.pah_region = Some((target, peer, client_token));
                self.membership_dirty = true;
                // A wipe loads the area it stands in again, under a new token: the others find it there by this one.
                if self.current_slice == Some(target) {
                    self.current_slice_token = client_token;
                }
                if self.hold_steps_cap.is_some() {
                    if self.current_slice == Some(target) {
                        // Back to the set it is in: nothing is loading, so nothing waits for an arrival.
                        self.slice_load = None;
                    } else if self.current_slice.is_some() {
                        // Open the window, or move its target (the cap keeps counting from the first).
                        // Not before the first arrival: the mission's opening steps go out as before.
                        let since = self.slice_load.map_or(now, |(_, t)| t);
                        self.slice_load = Some((target, since));
                    }
                }
                tracing::info!(
                    "⭐ client targets slice set {target}: region record {region} -> {target}, client token {token} -> {client_token}"
                );
                true
            }
            _ => false,
        }
    }

    /// Keep the client's latest TARGET record state (see [`Self::target_search`]), under the same
    /// validity checks as [`Self::follow_slice_target`]. Returns true when the pair changed.
    fn track_target_search(&mut self, image: &[u8], now: Instant) -> bool {
        const TARGET: usize = 0x158;
        const STATE: usize = TARGET + 0x11;
        let (Some(index), Some(&state)) = (
            image.get(TARGET..TARGET + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap()) & 0x3FF),
            image.get(STATE),
        ) else {
            return false;
        };
        let hash = image.get(TARGET + 4..TARGET + 8).map(|b| u32::from_le_bytes(b.try_into().unwrap()));
        // Absent as for the CURRENT record (`on_slice_records`): hash 0, index 0x3FF, or the empty
        // name on index 0. The empty-name hash on a real index is a real target: the initial public
        // start reports `target 0x38/0x811c9dc5` (run rst25), and rejecting it would never start
        // that region's wait.
        if matches!(hash, None | Some(0)) || index == 0x3FF || (hash == Some(0x811C_9DC5) && index == 0) {
            // The client has no target (it arrived or gave up): it is not searching any more, so a
            // held release must not go ahead on its last searching record.
            return self.target_search.take().is_some();
        }
        if matches!(self.target_search, Some((i, s, _)) if (i, s) == (index, state)) {
            return false;
        }
        self.target_search = Some((index, state, now));
        true
    }

    /// Record a public session the client reports for a region, to advertise it as the live PAH
    /// did. Each of udt 21's two slice-set records (CURRENT `+0xB8`, TARGET `+0x158`, `0xA0`
    /// bytes, `0x80800D9F`) carries, once the client has started or joined that region's public
    /// instance, the session at record `+0x14` (`0x84` bytes) and the instance's host id at
    /// `+0x98`. In the live Restoration capture the client reported them to its mission host
    /// (the PAH) about a second after joining its new public host, and the PAH's next membership
    /// carried both in the region record (`+0x4C`, `+0xD0`). A host never advertises itself: the
    /// live public instances served no region records. Returns true when something changed.
    fn track_public_session(&mut self, image: &[u8]) -> bool {
        const RECORDS: [usize; 2] = [0xB8, 0x158];
        const SESSION: usize = 0x14;
        const HOST: usize = 0x98;
        let mut changed = false;
        // In a fireteam the area outlives this player's leaving it, and its session changes when
        // another member takes it over: only the members in it know it.
        if self.group.as_ref().is_some_and(|g| g.peers().len() > 1) {
            let listed = RECORDS.map(|b| image.get(b..b + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap()) & 0x3FF));
            let before = self.public_sessions.len();
            self.public_sessions.retain(|(r, _, _)| listed.contains(&Some(*r)));
            changed = self.public_sessions.len() != before;
        }
        for base in RECORDS {
            let (Some(region), Some(host)) = (
                image.get(base..base + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap()) & 0x3FF),
                image.get(base + HOST..base + HOST + 8).map(|b| u64::from_le_bytes(b.try_into().unwrap())),
            ) else {
                continue;
            };
            let Some(session) = image.get(base + SESSION..base + HOST) else { continue };
            if host == 0 || host == self.ah_id || region == 0x3FF || session.iter().all(|&b| b == 0) {
                continue;
            }
            // A host that has ended carries no session: a stale report of it is not advertised.
            if LiveHost::has_ended(host) {
                continue;
            }
            match self.public_sessions.iter_mut().find(|(r, _, _)| *r == region) {
                Some((_, s, h)) if s.as_slice() == session && *h == host => continue,
                Some((_, s, h)) => {
                    *s = session.to_vec();
                    *h = host;
                }
                None => self.public_sessions.push((region, session.to_vec(), host)),
            }
            tracing::info!("⭐ client reports the public session for region {region} on host {host:#018x}: advertising it");
            changed = true;
        }
        if changed {
            self.membership_dirty = true;
        }
        changed
    }

    /// The public session advertised for a region, if the client reported one and the host that
    /// carries it has not ended (see [`Self::forget_ended_public_sessions`]).
    pub fn public_session(&self, region: u32) -> Option<(&[u8], u64)> {
        self.public_sessions
            .iter()
            .find(|(r, _, h)| *r == region && !LiveHost::has_ended(*h))
            .map(|(_, s, h)| (s.as_slice(), *h))
    }

    /// Drop the public sessions whose carrying host has ended (its connection closed): the
    /// client's public instance for it is gone, so advertising it sends a returning client to a
    /// dead session and the matchmaking threshold never releases
    /// (a tester route that returned to region 152).
    /// The next publish then drops the advertisement. Returns true when something was dropped.
    fn forget_ended_public_sessions(&mut self) -> bool {
        let before = self.public_sessions.len();
        self.public_sessions.retain(|(region, _, host)| {
            let ended = LiveHost::has_ended(*host);
            if ended {
                tracing::info!(
                    "⭐ public region {region}: its public session on host {host:#018x} has ended; no longer advertised"
                );
            }
            !ended
        });
        let dropped = self.public_sessions.len() != before;
        if dropped {
            self.membership_dirty = true;
        }
        dropped
    }

    /// A region is public when the served world's content says so (`slice-sets.tsv`), or when
    /// `D1_AH_PUBLIC_REGIONS` (comma-separated ids) names it.
    pub fn region_is_public(&self, region: u32) -> bool {
        self.public_regions.contains(&region)
            || std::env::var("D1_AH_PUBLIC_REGIONS").is_ok_and(|v| {
                v.split(',').any(|r| r.trim().parse::<u32>().is_ok_and(|r| r == region))
            })
    }

    /// The default wait before a public region's ambassador is released (see
    /// [`Self::update_public_threshold`]): the client's own minimum matchmaking time for an
    /// initial public transition ("using initial transition minimum matchmaking time of: 10000
    /// ms"), and the live PAH's 10.2 s in Restoration.
    pub const PUBLIC_THRESHOLD: Duration = Duration::from_secs(10);

    /// ⭐ Release a public region's ambassador to start the public session: region record
    /// `+0x19` ([`ReplicateMembership::PAH_REGION_THRESHOLD`]). The ambassador (the client, with
    /// `D1_AH_PUBLIC_AMBASSADOR=1`) searches for an existing session; finding none it keeps
    /// searching until the PAH says a player has reached the region's matchmaking threshold, and
    /// only then spins up its own public activity session (`FUN_0077C3D0`). The live PAH set it
    /// 10.2 s after it first published Restoration's public region 56.
    ///
    /// ⚠ A stand-in for the live trigger, which the captures do not show (in a later region it
    /// went to 1 as the player arrived): the threshold is reached `D1_AH_PUBLIC_THRESHOLD_MS`
    /// (default 10 000; 0 = never) after the record first names a public region, if no session
    /// has been reported for it by then.
    fn update_public_threshold(&mut self, now: Instant) {
        self.forget_ended_public_sessions();
        let Some((region, _, _)) = self.pah_region else { return };
        let ambassador = std::env::var("D1_AH_PUBLIC_AMBASSADOR").is_ok_and(|v| v == "1");
        if self.is_public_instance() || !ambassador || !self.region_is_public(region) {
            self.public_threshold = None;
            return;
        }
        let wait = match std::env::var("D1_AH_PUBLIC_THRESHOLD_MS").ok().and_then(|v| v.trim().parse::<u64>().ok()) {
            Some(0) => return,
            Some(ms) => Duration::from_millis(ms),
            None => Self::PUBLIC_THRESHOLD,
        };
        let has_session = self.public_session(region).is_some();
        let on_search = std::env::var("D1_AH_PUBLIC_RELEASE_ON_SEARCH").is_ok_and(|v| v == "1");
        let searching = Self::search_start(self.target_search, region).is_some();
        let (mut next, mut released) = Self::next_threshold(self.public_threshold, region, has_session, now, wait);
        if on_search && released && !searching {
            // The wait is up but the client is not searching for this region: hold it unreleased
            // (keeping the start time) until a poll finds the client searching.
            next.2 = false;
            released = false;
        }
        self.public_threshold = Some(next);
        if on_search && released {
            tracing::info!(
                "public region {region}: the client is searching (udt 21 target state 1); the ambassador release is allowed (D1_AH_PUBLIC_RELEASE_ON_SEARCH)"
            );
        }
        if released {
            self.membership_dirty = true;
            tracing::info!(
                "⭐ public region {region}: no public session after {} ms of ambassador matchmaking; \
                 the region record's +0x19 releases the ambassador to start one (the live PAH: \
                 10.2 s; ⚠ a stand-in trigger, D1_AH_PUBLIC_THRESHOLD_MS)",
                wait.as_millis()
            );
        }
    }

    /// When the client's target record first showed region `region` searching (state 1), if it
    /// currently does.
    fn search_start(target: Option<(u32, u8, Instant)>, region: u32) -> Option<Instant> {
        target.filter(|&(i, st, _)| i == region && st == 1).map(|(_, _, t)| t)
    }

    /// One step of the threshold: a new region starts its wait; the wait ends (`true`: release
    /// now) once `wait` has passed with no session reported; a released region stays released.
    fn next_threshold(
        prev: Option<(u32, Instant, bool)>,
        region: u32,
        has_session: bool,
        now: Instant,
        wait: Duration,
    ) -> ((u32, Instant, bool), bool) {
        match prev {
            Some((r, since, false)) if r == region => {
                let due = !has_session && now.saturating_duration_since(since) >= wait;
                ((r, since, due), due)
            }
            Some(p @ (r, _, true)) if r == region => (p, false),
            _ => ((region, now, false), false),
        }
    }

    /// Serve a start region (see [`ServedWorld::start_region`]); also moves the PAH region record.
    pub fn set_start_region(&mut self, region: u32) {
        self.start_region = Some((region, self.area_spawn(region)));
        if let Some((_, peer, token)) = self.pah_region {
            self.pah_region = Some((region, peer, token));
        }
    }

    pub fn set_pah_region(&mut self, region_id: u32, peer_index: usize, token: u8) {
        self.pah_region = Some((region_id, peer_index, token));
    }

    /// Override the cadence we advertise. Takes effect on the next `join_result`.
    pub fn set_keepalive_interval(&mut self, interval: Duration) {
        self.keepalive_interval = interval;
        self.lease = interval * Self::LEASE_INTERVALS;
    }
}

/// `D1_AH_PLAYLIST_ACTIVITIES` (comma-separated activity indices): when `index` is listed, the
/// global activity state also names it as the playlist the client takes the match mode from
/// (`+0x682`, entry 0 at `+0x684`; see [`GlobalActivityState::set_playlist`]). 56578 eboot
/// address, unverified: `0x817841..0x817855` passes the state copy's `+0x1918` / `+0x191A` /
/// `+0x191C` (the activity, this activity, its entry) to `0x7DD170`, which picks the mode and with
/// it the scoreboard definition. With them 0 the client took activity 0's (the Tower's) mode, whose
/// team list has no score (native run, 14 Dec). Which entry the live service named is open; 0 is
/// the first. Unset, or the index not listed: the state is not touched.
///
/// A patrol ([`PATROL_PLAYLISTS`]) counts as listed with `D1_AH_PUBLIC_AMBIENT=1`, for the same reason: the mode also carries
/// the activity's options and the extras the client adds to a player by them (`0x7DDC60`), and those of activity 0 are the
/// Tower's.
///
/// `own` ([`own_rules_for`]): any other activity names the strike or story playlist it was launched from, or no playlist
/// (`0xFFFF`, the client's own word for none, written at `0x78E09B`), so the client takes the playlist's or the activity's
/// own mode (`0x3DD21A` reads the record's `+0xA4`): a mission's 5 s before one stands up again, a raid's respawn rules
/// and scoreboard, instead of the Tower's. The client's list of modifiers in an activity reads the playlist here too
/// (`0x78E080`).
fn name_playlist(s: &mut GlobalActivityState, index: u16, knob: Option<&str>, ambient: bool, own: Option<Option<u16>>) {
    if playlist_named(index, knob, ambient) {
        s.set_playlist(index, 0);
    } else if let Some(playlist) = own {
        s.set_playlist(playlist.unwrap_or(u16::MAX), 0);
    }
}

/// `D1_AH_OWN_RULES=1` or `raids`: the raids run under their own rules too, see [`name_playlist`].
pub fn own_rules() -> bool {
    matches!(std::env::var("D1_AH_OWN_RULES").as_deref(), Ok("1" | "raids"))
}

/// Whether the activity `index` in `world` runs under its own rules: with `D1_AH_OWN_RULES` 1 every one, with `missions`
/// every one outside the Crucible but those whose darkness zones hold the dead (`holds`, `D1_AH_SCRIPTS_ROWS_ACTIVITIES`;
/// empty = everywhere). Those are the raids: by their own rules nobody stands up again there but after the wipe, or revived.
/// With `raids` they are among them.
fn own_rules_for(knob: &str, holds: &str, index: u16, world: &str) -> bool {
    let held = holds.trim().is_empty() || holds.split(',').any(|t| t.trim().parse() == Ok(index));
    knob == "1" || !world.starts_with("pvp_") && (knob == "raids" || knob == "missions" && !held)
}

/// Whether the `D1_AH_PLAYLIST_ACTIVITIES` list names `index`, or `ambient` is on and it is a patrol.
fn playlist_named(index: u16, knob: Option<&str>, ambient: bool) -> bool {
    ambient && PATROL_PLAYLISTS.contains(&index)
        || knob.is_some_and(|v| v.split(',').filter_map(|t| t.trim().parse::<u16>().ok()).any(|i| i == index))
}

/// The patrol activities.
pub const PATROL_PLAYLISTS: [u16; 9] = [9, 10, 11, 93, 94, 95, 96, 97, 424];

/// `D1_AH_PUBLIC_AMBIENT=1`.
pub fn public_ambient() -> bool {
    std::env::var("D1_AH_PUBLIC_AMBIENT").is_ok_and(|v| v.trim() == "1")
}

/// How long a `sandbox` line waits for the instance that runs the mission.
const SANDBOX_LINE_WAIT: Duration = Duration::from_secs(5);
/// How long a `clients@<n>` line waits for connection n. A connection polls its control file only
/// while frames arrive, and one on a long load or end screen can go quiet for a while; the watcher
/// itself waits 120 s for the file to be taken.
const CLIENTS_LINE_WAIT: Duration = Duration::from_secs(90);

/// `clients[@<n>] REST` or `postgame[@<n>] REST` as (the selector, REST); None for any other line.
fn split_clients(line: &str) -> Option<(Option<&str>, &str)> {
    let r = line.strip_prefix("clients").or_else(|| line.strip_prefix("postgame"))?;
    if let Some(r) = r.strip_prefix('@') {
        let end = r.find(char::is_whitespace)?;
        return Some((Some(&r[..end]), &r[end..]));
    }
    r.starts_with(char::is_whitespace).then_some((None, r))
}

/// `path` holds only `clients@<n>` lines naming another connection than `me`, written in the last
/// [`CLIENTS_LINE_WAIT`]: they are left for that connection (an older one is taken and dropped, so
/// a connection that has gone cannot block the file).
fn only_clients_for_others(path: &std::path::Path, me: Option<u64>) -> bool {
    let fresh = std::fs::metadata(path)
        .and_then(|m| m.modified())
        .is_ok_and(|at| at.elapsed().map_or(true, |age| age < CLIENTS_LINE_WAIT));
    let other = |l: &str| split_clients(l.trim()).and_then(|(s, _)| s).is_some_and(|s| me.is_none() || s.parse::<u64>().ok() != me);
    fresh && std::fs::read_to_string(path).is_ok_and(|t| !t.trim().is_empty() && t.lines().all(|l| l.trim().is_empty() || other(l)))
}

/// `path` holds a `fireteam-bots` line written in the last [`CLIENTS_LINE_WAIT`] (an older one is taken, so that a host
/// without shared instances cannot have its file blocked).
fn holds_fresh_bots_line(path: &std::path::Path) -> bool {
    let fresh = std::fs::metadata(path)
        .and_then(|m| m.modified())
        .is_ok_and(|at| at.elapsed().map_or(true, |age| age < CLIENTS_LINE_WAIT));
    let bots = |l: &str| l.split_whitespace().next() == Some("fireteam-bots");
    fresh && std::fs::read_to_string(path).is_ok_and(|t| t.lines().any(bots))
}

/// `D1_AH_LAB_START=<file>` (lab; unset: nothing): the file's `FROM INDEX [PHASE REGION]`, read at each join, so another
/// mission or step needs no new start of the server or the game. Who launches FROM gets INDEX, from PHASE on in REGION.
#[derive(Clone, Debug, PartialEq)]
struct LabStart {
    from: u16,
    index: u16,
    at: Option<(u32, u32)>,
}

fn lab_start() -> Option<LabStart> {
    let path = std::env::var("D1_AH_LAB_START").ok().filter(|p| !p.trim().is_empty())?;
    let text = std::fs::read_to_string(path).ok()?;
    let start = parse_lab_start(&text);
    if start.is_none() && !text.trim().is_empty() {
        tracing::warn!("D1_AH_LAB_START: ignored {:?} (want FROM INDEX [PHASE REGION])", text.trim());
    }
    start
}

fn parse_lab_start(text: &str) -> Option<LabStart> {
    let n = text.split_whitespace().map(|w| w.parse().ok()).collect::<Option<Vec<u32>>>()?;
    let (from, index, at) = match n[..] {
        [from, index] => (from, index, None),
        [from, index, phase, region] => (from, index, Some((phase, region))),
        _ => return None,
    };
    Some(LabStart { from: from.try_into().ok()?, index: index.try_into().ok()?, at })
}

/// `path` holds nothing but `sandbox` lines written in the last [`SANDBOX_LINE_WAIT`].
fn only_fresh_sandbox_lines(path: &std::path::Path) -> bool {
    let fresh = std::fs::metadata(path)
        .and_then(|m| m.modified())
        .is_ok_and(|at| at.elapsed().map_or(true, |age| age < SANDBOX_LINE_WAIT));
    let sandbox = |l: &str| l.split_whitespace().next() == Some("sandbox");
    fresh && std::fs::read_to_string(path).is_ok_and(|t| !t.trim().is_empty() && t.lines().all(|l| l.trim().is_empty() || sandbox(l)))
}

#[cfg(test)]
mod tests {
    use super::*;

    /// #1520: the loot cache opened on a mission served by steps (no script run) grants the joined
    /// player's special weapon, once a run.
    #[test]
    fn step_driven_loot_cache_grants_the_special_weapon_once_a_run() {
        struct Rec(std::sync::Arc<std::sync::Mutex<Vec<Vec<u8>>>>);
        impl crate::rewards::ActivityRewards for Rec {
            fn grant_activity_rewards(&mut self, _: &crate::rewards::CharacterRef, _: u32, _: &crate::rewards::ActivityOutcome) -> Result<(), String> {
                Ok(())
            }
            fn tutorial_special_weapon(&mut self, c: &crate::rewards::CharacterRef) -> Result<(), String> {
                self.0.lock().unwrap().push(c.identity.clone());
                Ok(())
            }
            fn gathered(&mut self, _: &crate::rewards::CharacterRef, stacks: &[(u32, u32)]) -> Result<(), String> {
                assert!(matches!(stacks, [(crate::gather::GLIMMER, 37..=50)]), "Glimmer alone: {stacks:?}");
                self.0.lock().unwrap().push(b"glimmer".to_vec());
                Ok(())
            }
        }
        let log = std::sync::Arc::new(std::sync::Mutex::new(Vec::new()));
        let cfg = crate::script_bridge::tests::test_config(std::sync::Arc::new(std::sync::Mutex::new(Rec(log.clone()))));
        let now = Instant::now();
        let mut i = ActivityInstance::new(0xD1A0_0000_0089_0001, "d1ah-loot", now);
        let mut join = vec![0u8; 0x100];
        join[8..16].copy_from_slice(&0xD1A0_0000_0089_0001u64.to_le_bytes());
        join[0x20..0x40].fill(7);
        i.script_config = Some(std::sync::Arc::new(cfg));
        i.activity_index = 164;
        i.set_mission_steps(std::collections::HashMap::from([(164, Vec::new())]));
        let index = crate::incident_catalog::known::TUTORIAL_WEAPON_SPECIAL.index;
        let open = ClientMessage::Other { user_defined_type: 18, struct_image: incident_image(index, &[0u8; 4]) };
        i.on_client_message(&open, now);
        assert!(log.lock().unwrap().is_empty(), "no player, no grant");
        i.on_client_message(&ClientMessage::JoinRequest { struct_image: join.clone() }, now);
        i.on_client_message(&open, now);
        i.on_client_message(&open, now);
        let who = i.joined_identity().expect("joined").to_vec();
        assert_eq!(*log.lock().unwrap(), [who, b"glimmer".to_vec()], "a second report is the same opening");
    }

    #[test]
    fn late_kill_in_a_super_chain_is_credited_once() {
        let catalog = crate::incident_catalog::IncidentCatalog::built_in().unwrap();
        let mut image = vec![0u8; 0xD8];
        let ids = [993u32, 1423, 2389, 812, 2793, 3856, 3072, 3336, ANY_KILL, KILL];
        image[..4].copy_from_slice(&(ids.len() as u32).to_le_bytes());
        for (field, id) in image[4..].chunks_exact_mut(4).zip(ids) {
            field.copy_from_slice(&id.to_le_bytes());
        }
        assert_eq!(crate::script_bridge::pve_counts(&catalog, &image, ids.len() as u32).kills, 1);
        assert_eq!(kill_facts(&image), ids[..8]);
        image[4..0xD4].fill(0);
        image[0xD4..].copy_from_slice(&KILL.to_le_bytes());
        assert_eq!(crate::script_bridge::pve_counts(&catalog, &image, u32::MAX).kills, 0);
    }

    /// #1389: a kill chain on a step-driven instance pays its own player, for its own kills only.
    #[test]
    fn step_kills_pay_the_instances_own_player_only_with_the_knob() {
        use crate::pvp_driver::incidents;
        struct Rec(std::sync::Arc<std::sync::Mutex<Vec<(Vec<u8>, u32)>>>, std::sync::Arc<std::sync::Mutex<Vec<(u32, u64)>>>);
        impl crate::rewards::ActivityRewards for Rec {
            fn grant_activity_rewards(&mut self, _: &crate::rewards::CharacterRef, _: u32, _: &crate::rewards::ActivityOutcome) -> Result<(), String> {
                Ok(())
            }
            fn enemy_killed(&mut self, c: &crate::rewards::CharacterRef, n: u32, _: &[u32]) -> Result<(), String> {
                self.0.lock().unwrap().push((c.identity.clone(), n));
                Ok(())
            }
            fn enemy_drop(&mut self, _: &crate::rewards::CharacterRef, serial: u32, id: u64, _: &[u32]) -> Result<(), String> {
                self.1.lock().unwrap().push((serial, id));
                Ok(())
            }
        }
        let cat = crate::incident_catalog::IncidentCatalog::built_in().expect("catalogue");
        const OWN: u64 = 0x0707_0707_0707_0707; // the joined identity below
        let chain = |names: &[u32], killer: u64| {
            let mut body = [0u8; 100];
            body[..4].copy_from_slice(&0x8000_002Au32.to_be_bytes()); // the report's serial
            for k in (0..64).filter(|k| killer >> (63 - k) & 1 == 1) {
                body[(627 + k) / 8] |= 0x80 >> ((627 + k) % 8);
            }
            let mut img = incident_image(0, &body);
            img[0..4].copy_from_slice(&(names.len() as u32).to_le_bytes());
            for (k, h) in names.iter().enumerate() {
                let t = cat.index_of(*h).expect("incident in the catalogue");
                img[4 + 4 * k..8 + 4 * k].copy_from_slice(&t.to_le_bytes());
            }
            img
        };
        let log = std::sync::Arc::new(std::sync::Mutex::new(Vec::new()));
        let drops = std::sync::Arc::new(std::sync::Mutex::new(Vec::new()));
        let mut cfg = crate::script_bridge::tests::test_config(std::sync::Arc::new(std::sync::Mutex::new(Rec(log.clone(), drops.clone()))));
        cfg.incidents = cat.clone();
        let now = Instant::now();
        let mut i = ActivityInstance::new(0xD1A0_0000_0089_0001, "d1ah-stepkills", now);
        let mut join = vec![0u8; 0x100];
        join[8..16].copy_from_slice(&0xD1A0_0000_0089_0001u64.to_le_bytes());
        join[0x20..0x40].fill(7);
        i.script_config = Some(std::sync::Arc::new(cfg));
        i.activity_index = 164;
        i.set_step_kills(true);
        i.set_mission_steps(std::collections::HashMap::from([(164, Vec::new())]));
        // No player has joined: nothing is written.
        i.step_reports(&chain(&[incidents::KILL], OWN), 1);
        assert!(log.lock().unwrap().is_empty(), "no player, no kill line");
        i.on_client_message(&ClientMessage::JoinRequest { struct_image: join }, now);
        let id = i.joined_identity().expect("joined").to_vec();
        i.step_reports(&chain(&[incidents::KILL], OWN), 1);
        i.step_reports(&chain(&[incidents::KILL, incidents::PLAYER_DIED], OWN), 2);
        i.step_reports(&chain(&[incidents::KILL], OWN + 1), 1);
        i.step_reports(&chain(&[incidents::KILL], 0), 1);
        assert_eq!(*log.lock().unwrap(), vec![(id.clone(), 1)], "a death chain, another player's kill and nobody's kill pay nothing");
        assert_eq!(*drops.lock().unwrap(), vec![(0x8000_002A, OWN)], "one drop offer, for the own kill, with its report's serial");
        // The live path, from the wire message: only with the knob on and on an activity with mission steps (a
        // Crucible match has none, and no script-bridge run either).
        let kill = ClientMessage::Other { user_defined_type: 18, struct_image: chain(&[incidents::KILL], OWN) };
        let mut paid = |knob: bool, steps_for: u16| {
            i.set_step_kills(knob);
            i.set_mission_steps(std::collections::HashMap::from([(steps_for, Vec::new())]));
            let before = log.lock().unwrap().len();
            i.on_client_message(&kill, now);
            log.lock().unwrap().len() - before
        };
        assert_eq!(paid(true, 164), 1);
        assert_eq!(paid(false, 164), 0, "the knob is off");
        assert_eq!(paid(true, 165), 0, "no steps for this activity");
        i.set_step_kills(true);
        let mission = std::mem::replace(&mut i.activity_name, "patrol_deltas_com01".into());
        let (xp, offered) = (log.lock().unwrap().len(), drops.lock().unwrap().len());
        i.on_client_message(&kill, now);
        assert_eq!((log.lock().unwrap().len(), drops.lock().unwrap().len()), (xp + 1, offered + 1), "a kill on patrol pays and may drop");
        i.activity_name = mission;
        log.lock().unwrap().pop();

        // Patrol counts on both of a client's connections (the mission host's and its public instance's): one report
        // pays once, two kills pay twice, another player's client has its own reports.
        let patrol = |conn: u64, player: u64| {
            let mut m = ActivityInstance::new(0xD1A0_0000_0089_0002, "d1ah-patrol", now);
            let mut image = vec![0; 0x100];
            image[0x28..0x30].copy_from_slice(&player.to_le_bytes());
            m.on_client_message(&ClientMessage::JoinRequest { struct_image: image }, now);
            m.set_conn_id(conn);
            m.script_config = i.script_config.clone();
            m.activity_name = "patrol_deltas_com01".into();
            m.set_step_kills(true);
            m
        };
        let report = |serial: u32, killer: u64| {
            let mut img = chain(&[incidents::KILL], killer);
            img[0xD8..0xDC].copy_from_slice(&serial.to_be_bytes());
            assert_eq!(incident_serial(&img), Some(serial));
            img
        };
        let (mut mission_host, mut public, mut second) = (patrol(11, OWN + 8), patrol(12, OWN + 8), patrol(13, OWN + 9));
        let (xp, offered) = (log.lock().unwrap().len(), drops.lock().unwrap().len());
        let paid = |n: usize| assert_eq!((log.lock().unwrap().len() - xp, drops.lock().unwrap().len() - offered), (n, n));
        mission_host.step_reports(&report(1, OWN + 8), 1);
        public.step_reports(&report(1, OWN + 8), 1);
        paid(1);
        public.step_reports(&report(2, OWN + 8), 1);
        mission_host.step_reports(&report(2, OWN + 8), 1);
        paid(2);
        second.step_reports(&report(1, OWN + 9), 1);
        paid(3);
        log.lock().unwrap().truncate(xp);

        // One chain can name the same event twice. The score is independent of XP.
        i.mission_t0 = Some(now);
        i.mission_step_at = Some(now + Duration::from_secs(7));
        i.set_world_period_ms(25.0);
        i.set_step_kills(false);
        i.set_mission_steps(std::collections::HashMap::from([(164, Vec::new())]));
        i.on_client_message(&kill, now);
        for (names, killer) in [
            (vec![incidents::KILL], OWN + 1),
            (vec![incidents::KILL, incidents::PLAYER_DIED], OWN),
        ] {
            i.on_client_message(&ClientMessage::Other { user_defined_type: 18, struct_image: chain(&names, killer) }, now);
        }
        let orb = crate::incident_catalog::fnv1("player_created_orb");
        let pickup = crate::incident_catalog::fnv1("gather_orb_talent");
        for names in [vec![orb, orb], vec![pickup], vec![orb]] {
            i.on_client_message(&ClientMessage::Other { user_defined_type: 18, struct_image: chain(&names, 0) }, now);
        }
        let result = i.mission_result().unwrap();
        assert_eq!(result.score, crate::scoreboard_rows::MissionScore { kills: 1, deaths: 1, orbs_created: 2, ..Default::default() });
        assert_eq!(result.ticks, 280);
        assert_eq!(log.lock().unwrap().len(), 2);

        // A host reports a teammate's kill. Only that member can collect
        // the score and XP, once, even with the same player in another group.
        let groups = crate::group::InstanceGroups::shared();
        let member = |conn, host: u64, player: u64| {
            let mut m = ActivityInstance::new(host, "step group", now);
            m.set_group(crate::group::GroupLink::new(groups.clone(), conn));
            m.activity_index = 164;
            m.set_step_kills(true);
            m.set_mission_steps(std::collections::HashMap::from([(164, Vec::new())]));
            let mut image = vec![0; 0x100];
            image[8..16].copy_from_slice(&host.to_le_bytes());
            image[0x28..0x30].copy_from_slice(&player.to_le_bytes());
            m.on_client_message(&ClientMessage::JoinRequest { struct_image: image }, now);
            m.script_config = i.script_config.clone();
            m.mission_t0 = Some(now);
            m.mission_step_at = Some(now);
            m
        };
        let mut host = member(1, i.ah_id, OWN);
        let mut mate = member(2, i.ah_id, OWN + 1);
        let mut other = member(3, i.ah_id + 1, OWN + 1);
        let mate_id = mate.joined_identity().unwrap().to_vec();
        host.step_reports(&chain(&[incidents::KILL], OWN + 1), 1);
        mate.step_reports(&chain(&[incidents::KILL], OWN), 1); // not the physics host
        for m in [&mut host, &mut mate, &mut other] {
            m.poll_control();
            m.poll_control();
        }
        assert_eq!(host.step_score.kills, 0);
        assert_eq!(other.step_score.kills, 0);
        assert_eq!(mate.mission_result().unwrap().score.kills, 1);
        assert_eq!(log.lock().unwrap()[2..], [(mate_id, 1)]);

        // A teammate's kill on both of the reporter's connections: a copy that reaches nobody does not use it up.
        let join = |conn: u64, host: u64, player: u64| {
            let mut m = member(conn, i.ah_id + host, player);
            m.set_conn_id(conn);
            m
        };
        let (_first, mut no_host) = (join(21, 10, OWN + 30), join(22, 10, OWN + 20));
        let (mut a, mut mate_a) = (join(23, 11, OWN + 20), join(24, 11, OWN + 21));
        let (mut b, mut mate_b) = (join(25, 12, OWN + 20), join(26, 12, OWN + 21));
        let before = log.lock().unwrap().len();
        no_host.step_reports(&report(7, OWN + 21), 1); // not the physics host
        a.step_reports(&report(7, OWN + 21), 1);
        a.step_reports(&report(8, OWN + 21), 1);
        b.step_reports(&report(8, OWN + 21), 1); // both could forward it
        mate_a.poll_control();
        mate_b.poll_control();
        assert_eq!((mate_a.step_score.kills, mate_b.step_score.kills), (2, 0));
        assert_eq!(log.lock().unwrap().len() - before, 2, "both kills, each with what its report says");
        log.lock().unwrap().truncate(before);

        // mission1 can run without D1_AH_SCRIPTS. Its store still receives kills.
        i.script_config = None;
        i.set_step_kills(true);
        let path = std::env::temp_dir().join(format!("d1-step-kill-{}-{}", std::process::id(), now.elapsed().as_nanos()));
        i.set_step_forwarder(crate::reward_forward::GrantForwarder::new(&path).with_kill_xp(true));
        i.on_client_message(&kill, now);
        let until = Instant::now() + Duration::from_secs(5);
        let line = loop {
            let text = std::fs::read_to_string(&path).unwrap_or_default();
            if text.ends_with('\n') { break text; }
            assert!(Instant::now() < until);
            std::thread::sleep(Duration::from_millis(5));
        };
        std::fs::remove_file(path).unwrap();
        assert_eq!(line.trim(), crate::reward_forward::kill_line(&crate::reward_forward::GrantTarget::Identity(id), 1, &[]).unwrap());
    }

    /// The arrival in the Tower, and in every other social space, is told to the store; a mission's start is its script's to tell.
    #[test]
    fn a_join_in_a_social_space_is_an_arrival_there() {
        let social: Vec<u16> = include_str!("../../../../fixtures/56578/worlds/activities.tsv").lines()
            .filter(|l| l.contains("\tACTIVITY_TYPE_SOCIAL\t")).map(|l| l.split('\t').next().unwrap().parse().unwrap()).collect();
        assert_eq!(social, SOCIAL_SPACES);
        let (mut i, now) = instance();
        let base = std::env::temp_dir().join(format!("d1-arrival-{}", std::process::id()));
        let (launched, told) = (base.with_extension("hash"), base.with_extension("lines"));
        i.set_activity_follow(launched.clone(), [(0x352E_E663, 7), (0x8A43_DBA2, 398), (0x6EAF_0959, 169)].into());
        i.set_step_forwarder(crate::reward_forward::GrantForwarder::new(&told).with_kill_xp(true));
        let mut image = vec![0; 0x100];
        image[0x28..0x30].copy_from_slice(&[1, 2, 3, 4, 5, 6, 7, 8]);
        for hash in [0x352E_E663u32, 0x6EAF_0959, 0x8A43_DBA2] {
            std::fs::write(&launched, hash.to_string()).unwrap();
            i.on_client_message(&ClientMessage::JoinRequest { struct_image: image.clone() }, now);
        }
        let until = Instant::now() + Duration::from_secs(5);
        let text = loop {
            let text = std::fs::read_to_string(&told).unwrap_or_default();
            if text.matches('\n').count() >= 2 { break text; }
            assert!(Instant::now() < until, "{text:?}");
            std::thread::sleep(Duration::from_millis(5));
        };
        for f in [launched, told] {
            std::fs::remove_file(f).unwrap();
        }
        let [tower, temple] = text.trim().lines().collect::<Vec<_>>()[..] else { panic!("{text}") };
        assert!(tower.starts_with("as ") && tower.ends_with(" medal arrived in=0x352ee663"), "{tower}");
        assert!(temple.ends_with(" medal arrived in=0x8a43dba2"), "{temple}");
    }

    #[test]
    fn an_opened_chest_is_paid_once_for_each_place_and_join() {
        const OWN: u64 = 0x0807_0605_0403_0201; // the key's bytes stand reversed in the join
        let (mut i, now) = instance();
        let mut image = vec![0; 0x100];
        image[0x28..0x30].copy_from_slice(&[1, 2, 3, 4, 5, 6, 7, 8]);
        let join = ClientMessage::JoinRequest { struct_image: image };
        i.on_client_message(&join, now);
        i.gather_rewards = true;
        i.activity_name = "patrol_deltas_com01".into();
        let path = std::env::temp_dir().join(format!("d1-gather-{}-{}", std::process::id(), now.elapsed().as_nanos()));
        i.set_step_forwarder(crate::reward_forward::GrantForwarder::new(&path).with_kill_xp(true));
        let report = |types: &[u32], opener: u64, place: [f32; 3], bytes: u32| {
            let mut body = [0u8; 74];
            for (at, bits, v) in [(225, 64, opener), (460, 32, place[0].to_bits().into()), (492, 32, place[1].to_bits().into()), (524, 32, place[2].to_bits().into())] {
                for k in 0..bits {
                    body[(at + k) / 8] |= (((v >> (bits - 1 - k)) & 1) as u8) << (7 - (at + k) % 8);
                }
            }
            ClientMessage::Other { user_defined_type: 18, struct_image: crate::completion::envelope(types, &body, 8 * bytes).unwrap() }
        };
        let chest = [123.27, -624.87, 11.02];
        for r in [
            report(&[1851, 3123], OWN.swap_bytes(), [9.0, 9.0, 9.0], 74), // another player's
            report(&[1851, 3123], OWN, [1.0, f32::NAN, 1.0], 74),
            report(&[1851, 3123], OWN, chest, 60), // cut short
            report(&[1851, 9], OWN, chest, 74),
            report(&[1851, 3123], OWN, chest, 74),
            report(&[1851, 3123], OWN, chest, 74), // again
            report(&[1851, 3418], OWN, [123.27, -624.87, 12.0], 74),
            report(&[1851, 2501], OWN.swap_bytes(), [5.0, 5.0, 5.0], 74), // a dead Ghost another player found
            report(&[1851, 2501], OWN, [5.0, 5.0, 5.0], 74),
            report(&[1851, 2501], OWN, [5.0, 5.0, 5.0], 74), // again
        ] {
            i.on_client_message(&r, now);
        }
        assert_eq!(i.gathered.len(), 3);
        i.activity_name = "venus_raid_1".into();
        i.on_client_message(&report(&[1851, 2402], OWN, [1.0, 2.0, 3.0], 74), now);
        assert_eq!(i.gathered.len(), 3, "a raid's chest is the raid's to pay");
        i.on_client_message(&join, now);
        assert!(i.gathered.is_empty(), "a new join is a new visit");
        let until = Instant::now() + Duration::from_secs(5);
        let text = loop {
            let text = std::fs::read_to_string(&path).unwrap_or_default();
            if text.matches('\n').count() == 7 { break text; }
            assert!(Instant::now() < until, "{text:?}");
            std::thread::sleep(Duration::from_millis(5));
        };
        std::fs::remove_file(path).unwrap();
        // The level 28 Prison's three chests, one report repeated.
        (i.step_forwarder, i.activity_name, i.followed) = (None, "arena_champion".into(), Some((crate::gather::PRISON_28, 27)));
        for (chest, x) in [(1742, -5.0), (1741, -1.2), (1742, 2.6), (1742, 2.6)] {
            i.on_client_message(&report(&[1851, chest], OWN, [x, -422.0, 0.0], 74), now);
        }
        assert!(i.gathered.len() == 3 && (3..=7).contains(&i.prison_coins), "{}", i.prison_coins);
        i.on_client_message(&join, now);
        assert_eq!(i.prison_coins, 0);
        let [chest, counted, gold, gone, node, picked, ghost] = text.trim().lines().collect::<Vec<_>>()[..] else { panic!("{text}") };
        assert!(counted.ends_with(" medal chest") && picked.ends_with(" medal node"), "{counted} {picked}");
        assert!(gold.ends_with(" source=gold-chest chest=gold:earth:276"), "{gold}");
        assert!(gone.ends_with(" discovered 276"), "{gone}");
        assert!(ghost.starts_with("as ") && ghost.ends_with(" found 1225"), "{ghost}");
        assert!(chest.contains(" 0x00000000 completed stacks=3159615086:") && chest.contains(",2882093969:"), "{chest}");
        assert!(node.ends_with(" stacks=2882093969:1 source=gathered"), "{node}");
    }

    /// #2090: from the client's `interaction` report to the line the store gets. A chest, a console or a fragment's place elsewhere is none.
    #[test]
    fn a_fragment_picked_up_is_told_to_the_store_once() {
        const OWN: u64 = 0x0807_0605_0403_0201; // the key's bytes stand reversed in the join
        let (mut i, now) = instance();
        let mut image = vec![0; 0x100];
        image[0x28..0x30].copy_from_slice(&[1, 2, 3, 4, 5, 6, 7, 8]);
        i.on_client_message(&ClientMessage::JoinRequest { struct_image: image }, now);
        i.gather_rewards = true;
        let path = std::env::temp_dir().join(format!("d1-fragment-{}-{}", std::process::id(), now.elapsed().as_nanos()));
        i.set_step_forwarder(crate::reward_forward::GrantForwarder::new(&path).with_kill_xp(true));
        let report = |who: u64, place: [f32; 3]| {
            let mut body = vec![0u8; 64];
            for (at, bits, v) in [(INCIDENT_PLAYER_AT, 64, who), (INCIDENT_PLAYER_END, 32, 0x811C_9DC5)].into_iter()
                .chain((0..3).map(|k| (INCIDENT_PLAYER_END + 32 + 32 * k, 32, u64::from(place[k].to_bits())))) {
                for k in 0..bits {
                    body[(at + k) / 8] |= (((v >> (bits - 1 - k)) & 1) as u8) << (7 - (at + k) % 8);
                }
            }
            ClientMessage::Other { user_defined_type: 18, struct_image: incident_image(INCIDENT_INTERACTION, &body) }
        };
        let fragment = [284.87, 161.13, 27.35]; // number 20: byte 1094
        i.activity_name = "patrol_deltas_com01".into();
        i.on_client_message(&report(OWN, fragment), now); // the same place in the Cosmodrome
        i.activity_name = "hiveship_patrols_1".into();
        for r in [report(OWN.swap_bytes(), fragment), report(OWN, [0.0; 3]), report(OWN, fragment), report(OWN, fragment)] {
            i.on_client_message(&r, now);
        }
        assert_eq!(i.gathered.len(), 1);
        // And so is an Iron Lord's statue, by who used it.
        i.temple = crate::temple::Temple::for_world("social_observatory");
        i.followed = Some((0x8A43_DBA2, 398));
        for who in [OWN.swap_bytes(), OWN] {
            let ClientMessage::Other { struct_image, .. } = report(who, [0.0; 3]) else { unreachable!() };
            let struct_image = incident_image(3391, &struct_image[0xD8..0xD8 + 38]);
            i.on_client_message(&ClientMessage::Other { user_defined_type: 18, struct_image }, now);
        }
        let until = Instant::now() + Duration::from_secs(5);
        let text = loop {
            let text = std::fs::read_to_string(&path).unwrap_or_default();
            if text.matches('\n').count() >= 2 { break text; }
            assert!(Instant::now() < until, "{text:?}");
            std::thread::sleep(Duration::from_millis(5));
        };
        std::fs::remove_file(path).unwrap();
        let [fragment, statue] = text.lines().collect::<Vec<_>>()[..] else { panic!("{text}") };
        assert!(fragment.starts_with("as ") && fragment.ends_with(" discovered 1094"), "{text}");
        assert!(statue.starts_with("as ") && statue.ends_with(" medal statue_radegast in=0x8a43dba2"), "{text}");
    }

    #[test]
    fn the_lighthouse_chest_pays_one_listed_item_once_a_join() {
        const OWN: u64 = 0x0807_0605_0403_0201;
        let (mut i, now) = instance();
        let mut image = vec![0; 0x100];
        image[0x28..0x30].copy_from_slice(&[1, 2, 3, 4, 5, 6, 7, 8]);
        i.on_client_message(&ClientMessage::JoinRequest { struct_image: image }, now);
        i.gather_rewards = true;
        i.lighthouse_chest = crate::gather::LighthouseChest { weapons: vec![111], first: vec![222], rare: vec![333], rare_per_cent: 100, stacks: vec![(444, 5, 5)] };
        i.public = Some(crate::public_host::test_support::public_instance_in_the_lighthouse());
        let path = std::env::temp_dir().join(format!("d1-lighthouse-{}-{}", std::process::id(), now.elapsed().as_nanos()));
        i.set_step_forwarder(crate::reward_forward::GrantForwarder::new(&path));
        let mut body = [0u8; 74];
        for (at, bits, v) in [(225, 64, OWN), (460, 32, 1f32.to_bits().into()), (492, 32, 2f32.to_bits().into()), (524, 32, 3f32.to_bits().into())] {
            for k in 0..bits {
                body[(at + k) / 8] |= (((v >> (bits - 1 - k)) & 1) as u8) << (7 - (at + k) % 8);
            }
        }
        let report = crate::completion::envelope(&[1851, 1247], &body, 8 * 74).unwrap();
        i.pay_gathered(&report, &[1851, 1247], now);
        i.pay_gathered(&report, &[1851, 1247], now); // again
        let until = Instant::now() + Duration::from_secs(5);
        let text = loop {
            let text = std::fs::read_to_string(&path).unwrap_or_default();
            if text.ends_with('\n') && text.lines().count() >= 2 { break text; }
            assert!(Instant::now() < until);
            std::thread::sleep(Duration::from_millis(5));
        };
        std::fs::remove_file(path).unwrap();
        let lines: Vec<&str> = text.lines().collect();
        assert_eq!(lines.len(), 2, "{text}");
        assert!(lines[0].ends_with(" completed items=111,222,333 source=lighthouse"), "{text}");
        assert!(lines[1].ends_with(" stacks=444:5 source=lighthouse"), "{text}");
    }

    #[test]
    fn one_the_host_put_there_pays_each_time_it_is_back_whatever_incident_says_so() {
        use crate::public_host::test_support::public_instance_with_a_node;
        const OWN: u64 = 0x0807_0605_0403_0201;
        let (mut i, now) = instance();
        let mut image = vec![0; 0x100];
        image[0x28..0x30].copy_from_slice(&[1, 2, 3, 4, 5, 6, 7, 8]);
        i.on_client_message(&ClientMessage::JoinRequest { struct_image: image }, now);
        i.gather_rewards = true;
        i.activity_name = "patrol_deltas_com01".into();
        i.public = Some(public_instance_with_a_node([50.0, 60.0, 7.0], now));
        let path = std::env::temp_dir().join(format!("d1-world-loot-{}-{}", std::process::id(), now.elapsed().as_nanos()));
        i.set_step_forwarder(crate::reward_forward::GrantForwarder::new(&path));
        let report = |types: &[u32], opener: u64, x: f32| {
            let mut body = [0u8; 74];
            for (at, bits, v) in [(225, 64, opener), (460, 32, x.to_bits().into()), (492, 32, 60f32.to_bits().into()), (524, 32, 7f32.to_bits().into())] {
                for k in 0..bits {
                    body[(at + k) / 8] |= (((v >> (bits - 1 - k)) & 1) as u8) << (7 - (at + k) % 8);
                }
            }
            crate::completion::envelope(types, &body, 8 * 74).unwrap()
        };
        i.pay_gathered(&report(&[1851, 9], OWN.swap_bytes(), 50.0), &[1851, 9], now); // another player's
        i.pay_gathered(&report(&[1851, 9], OWN, 80.0), &[1851, 9], now); // not at its place, and unknown
        i.pay_gathered(&report(&[1851, 9], OWN, 50.0), &[1851, 9], now);
        i.pay_gathered(&report(&[1851, 9], OWN, 50.0), &[1851, 9], now); // again
        for after in [crate::world_loot::STAYS, crate::world_loot::NODE_BACK] {
            i.public.as_mut().unwrap().tick(now + after);
            if after == crate::world_loot::STAYS { // put away: the same report again, now by an incident we know
                i.pay_gathered(&report(&[1851, 433], OWN, 50.0), &[1851, 433], now + after);
            }
        }
        let back = now + crate::world_loot::NODE_BACK;
        i.pay_gathered(&report(&[1851, 9], OWN, 50.0), &[1851, 9], back);
        let until = Instant::now() + Duration::from_secs(5);
        let text = loop {
            let text = std::fs::read_to_string(&path).unwrap_or_default();
            if text.matches('\n').count() >= 2 { break text; }
            assert!(Instant::now() < until, "{text:?}");
            std::thread::sleep(Duration::from_millis(5));
        };
        std::fs::remove_file(path).unwrap();
        assert_eq!(text.lines().filter(|l| l.ends_with(" stacks=2882093969:1 source=gathered")).count(), 2, "{text}");
        assert_eq!(text.lines().count(), 2, "{text}");
    }

    #[test]
    fn postgame_waits_for_the_boards_resend_on_the_joined_connection() {
        let (mut i, now) = instance();
        i.on_client_message(&join_request([0; 4]), now);
        i.heartbeats = 1;
        i.mission_t0 = Some(now);
        i.mission_step_at = Some(now);
        i.sensor_sent = true;
        let file = std::env::temp_dir().join(format!("d1ah-postgame-{}", std::process::id()));
        i.set_control_file(file.clone());
        i.set_control_builder(ControlBuilder(std::sync::Arc::new(|_, path, _, result| {
            match (path, result.is_some()) {
                ("my board", true) => Ok(vec![1]),
                ("my phase", false) => Ok(vec![7]),
                _ => Err("bad board/phase dispatch".into()),
            }
        })));
        std::fs::write(&file, "postgame@8 0x4786c0e0 my board\tmy phase\n").unwrap();
        i.set_conn_id(7);
        i.poll_control();
        assert!(file.exists());
        i.set_conn_id(8);
        i.poll_control();
        let until = Instant::now() + Duration::from_secs(5);
        while !i.control_builds.is_empty() {
            assert!(Instant::now() < until);
            std::thread::yield_now();
            i.poll_control();
        }
        let mut frame = |ms| i.sensor_due(now + Duration::from_millis(ms)).and_then(|p| match p.message {
            AhMessage::SensorAuthUpdate { payload } => Some(payload),
            _ => None,
        });
        assert_eq!(frame(0), Some(vec![1]));
        assert_ne!(frame(9999), Some(vec![7]));
        assert_eq!(frame(10000), Some(vec![1]));
        assert_eq!(frame(10001), Some(vec![7]));
        assert_eq!(frame(20001), None);
    }

    /// `results=`: the board with this player's own results replaces the step's list while it is up, at once; a step that
    /// fires before it is built keeps its own list.
    #[test]
    fn a_step_shows_the_players_own_results() {
        let run = |early: bool| {
            let (mut i, now) = instance();
            i.on_client_message(&join_request([0; 4]), now);
            i.heartbeats = 1;
            let step = |when, b: u8, results| MissionStep {
                when, team0: vec![b], team_minus1: vec![b], personal: None, region: None, incident: None, complete: None, lifetime: None, results,
            };
            let list = Some((0x4786_C0E0, "board".to_string()));
            i.set_mission_steps(std::collections::HashMap::from([(i.activity_index(), vec![
                step(StepWhen::At(Duration::ZERO), 1, None),
                step(StepWhen::AfterPrevious(Duration::from_secs(3)), 2, list),
                step(StepWhen::AfterPrevious(Duration::from_secs(80)), 3, None),
            ])]));
            i.set_control_builder(ControlBuilder(std::sync::Arc::new(|group, path, _, result| {
                let r = result.ok_or("no results")?;
                assert_eq!((group, path, r.score.kills), (0x4786_C0E0, "board", 7));
                Ok(vec![9])
            })));
            assert!(i.advance_mission(now));
            i.step_score.kills = 7;
            assert!(i.advance_mission(now + Duration::from_secs(3)));
            assert_eq!(i.sensor_payload, Some(vec![2]), "the film does not wait for the board");
            if early {
                assert!(i.advance_mission(now + Duration::from_secs(83)));
            }
            i.sensor_last_sent = Some(now);
            let until = Instant::now() + Duration::from_secs(5);
            while !i.control_builds.is_empty() {
                assert!(Instant::now() < until);
                std::thread::yield_now();
                i.poll_control();
            }
            (i.sensor_payload.clone(), i.sensor_last_sent.is_none())
        };
        assert_eq!(run(false), (Some(vec![9]), true), "sent now, not at the next repeat");
        assert_eq!(run(true).0, Some(vec![3]));
    }

    #[test]
    fn postgame_keeps_continue_when_the_board_is_missing_failed_or_superseded() {
        for case in ["missing", "failed", "stale build", "stale resend", "stale phase", "new join"] {
            let (mut i, now) = instance();
            i.on_client_message(&join_request([0; 4]), now);
            i.heartbeats = 1;
            i.sensor_sent = true;
            if case != "missing" {
                i.mission_t0 = Some(now);
                i.mission_step_at = Some(now);
            }
            let path = std::env::temp_dir().join(format!("d1ah-exit-{}", std::process::id()));
            i.set_control_file(path.clone());
            i.set_control_builder(ControlBuilder(std::sync::Arc::new(move |_, name, _, result| {
                match name {
                    "phase" => Ok(vec![7]),
                    "board" if case == "failed" => Err("score encoder failed".into()),
                    "board" if result.is_some() && case != "missing" => Ok(vec![1]),
                    _ => panic!("must not encode a sample board"),
                }
            })));
            std::fs::write(path, "postgame 0x1 board\tphase\n").unwrap();
            i.poll_control();
            if case == "stale build" { i.frames_installed += 1; }
            let until = Instant::now() + Duration::from_secs(5);
            while !i.control_builds.is_empty() {
                assert!(Instant::now() < until);
                std::thread::yield_now();
                i.poll_control();
            }
            let frame = |i: &mut ActivityInstance, secs| match i.sensor_due(now + Duration::from_secs(secs))?.message {
                AhMessage::SensorAuthUpdate { payload } => Some(payload),
                _ => None,
            };
            if case == "new join" {
                i.on_client_message(&join_request([1; 4]), now);
                assert!(i.pending_results.is_none());
                continue;
            }
            if case == "stale resend" || case == "stale phase" {
                assert_eq!(frame(&mut i, 0), Some(vec![1]));
                if case == "stale phase" { assert_eq!(frame(&mut i, 10), Some(vec![1])); }
                i.frames_installed += 1;
                i.sensor_payload = Some(vec![9]);
            }
            assert_eq!(frame(&mut i, 11), Some(vec![7]), "{case}");
            assert!(i.pending_results.is_none());
        }
    }

    #[test]
    fn the_playlist_knob_leaves_the_state_byte_identical_unless_it_names_the_activity() {
        let base = || {
            let mut s = GlobalActivityState::empty();
            s.set_activity_index(401);
            s
        };
        for knob in [None, Some(""), Some("400,402"), Some("junk")] {
            let mut s = base();
            name_playlist(&mut s, 401, knob, true, None);
            assert_eq!(s.blob, base().blob, "knob {knob:?}: byte-identical");
        }
        let mut s = base();
        name_playlist(&mut s, 401, Some("400, 401"), false, Some(None));
        let at = GlobalActivityState::ACTIVITY_INDEX + 2;
        let diff: Vec<usize> = s.blob.iter().zip(&base().blob).enumerate().filter(|(_, (a, b))| a != b).map(|(i, _)| i).collect();
        assert!(diff.iter().all(|i| (at..at + 6).contains(i)), "only +0x682..+0x688 change: {diff:?}");
        assert_eq!(u16::from_le_bytes([s.blob[at], s.blob[at + 1]]), 401);
        // With its own rules an activity that is on no list names no playlist.
        let mut s = base();
        name_playlist(&mut s, 15, Some("400, 401"), false, Some(None));
        assert_eq!(s.blob[at..at + 6], [0xFF, 0xFF, 0, 0, 0, 0]);
        // Launched from a playlist, it names that.
        let mut s = base();
        name_playlist(&mut s, 15, None, false, Some(Some(627)));
        assert_eq!(s.blob[at..at + 6], [0x73, 0x02, 0, 0, 0, 0]);
        // the patrols are listed only with D1_AH_PUBLIC_AMBIENT on
        for index in PATROL_PLAYLISTS {
            assert!(playlist_named(index, None, true) && !playlist_named(index, Some("400,401"), false), "{index}");
        }
    }

    /// `D1_AH_OWN_RULES=missions`: missions and strikes, not the raids nor the Crucible; 1 is everything, nothing is nothing.
    #[test]
    fn missions_and_strikes_run_under_their_own_rules() {
        let of = |knob: &str, index, world: &str| own_rules_for(knob, "12, 13,160", index, world);
        assert!(of("missions", 164, "act_cosmo_m0_highway") && of("missions", 564, "strike_oyster"));
        assert!(!of("missions", 13, "venus_raid_1") && !of("missions", 131, "pvp_anomaly"));
        assert!(!own_rules_for("missions", "", 164, "act_cosmo_m0_highway"), "the zones hold everywhere");
        assert!(of("raids", 13, "venus_raid_1") && of("raids", 164, "act_cosmo_m0_highway") && !of("raids", 131, "pvp_anomaly"));
        assert!(of("1", 13, "venus_raid_1") && !of("", 164, "act_cosmo_m0_highway"));
        // The strike's instance knows its playlist.
        let (mut i, _) = instance();
        i.set_strike_playlists([(0xA085_18F5, vec![564])].into_iter().collect());
        i.set_launched_hashes([(627, 0xA085_18F5), (564, 0xFD91_2996)].into_iter().collect());
        i.followed = Some((0xA085_18F5, 564));
        assert_eq!(i.launched_playlist(), Some(627));
        i.followed = Some((0xFD91_2996, 564));
        assert_eq!(i.launched_playlist(), None, "launched by itself");
    }

    /// Tests that set the public-threshold knobs own the process environment one at a time.
    static PUBLIC_ENV: std::sync::Mutex<()> = std::sync::Mutex::new(());

    /// The ambassador's matchmaking threshold (region record `+0x19`): released after the wait
    /// with no session, never while a session is reported, once per region, and a new target
    /// region starts its own wait (run fg5b; the live PAH's 10.2 s).
    #[test]
    fn the_public_threshold_releases_a_lone_ambassador_after_the_wait() {
        let t0 = Instant::now();
        let wait = ActivityInstance::PUBLIC_THRESHOLD;
        let step = ActivityInstance::next_threshold;
        let (s, rel) = step(None, 56, false, t0, wait);
        assert_eq!((s, rel), ((56, t0, false), false), "the record first names region 56: the wait starts");
        let (s, rel) = step(Some(s), 56, false, t0 + Duration::from_secs(9), wait);
        assert!(!rel && !s.2, "9 s: still matchmaking");
        let (s2, rel) = step(Some(s), 56, true, t0 + Duration::from_secs(11), wait);
        assert!(!rel && !s2.2, "a reported session: nothing to release");
        let (s, rel) = step(Some(s), 56, false, t0 + Duration::from_secs(10), wait);
        assert!(rel && s.2, "10 s with no session: released");
        let (s, rel) = step(Some(s), 56, false, t0 + Duration::from_secs(20), wait);
        assert!(!rel && s.2, "released once, and stays released");
        let t1 = t0 + Duration::from_secs(30);
        let (s, rel) = step(Some(s), 48, false, t1, wait);
        assert_eq!((s, rel), ((48, t1, false), false), "a new target region waits again");
    }

    /// Image with a valid TARGET record (`0x158`): region `index`, a real hash, `state` at `+0x11`.
    fn target_image(index: u32, state: u8) -> Vec<u8> {
        let mut img = vec![0u8; 0x200];
        img[0x158..0x15C].copy_from_slice(&index.to_le_bytes());
        img[0x15C..0x160].copy_from_slice(&0x1234_5678u32.to_le_bytes());
        img[0x158 + 0x11] = state;
        img[0x1F8] = 1;
        img
    }

    /// The initial public start's TARGET carries the empty-name hash on a real index (run rst25:
    /// `target 0x38/0x811c9dc5`): tracked, so its wait can start. Index 0 with that hash, hash 0
    /// and index 0x3FF stay absent, as for the CURRENT record.
    #[test]
    fn the_target_search_tracks_an_unnamed_public_target() {
        let (mut i, now) = instance();
        let with_hash = |index: u32, hash: u32| {
            let mut img = target_image(index, 1);
            img[0x15C..0x160].copy_from_slice(&hash.to_le_bytes());
            img
        };
        assert!(i.track_target_search(&with_hash(56, 0x811C_9DC5), now));
        assert_eq!(i.target_search.map(|(r, s, _)| (r, s)), Some((56, 1)));
        // The client then clears its target (it arrived, or gave up): no longer searching.
        assert!(i.track_target_search(&with_hash(0x3FF, 0x811C_9DC5), now));
        assert!(i.target_search.is_none());
        let (mut j, now) = instance();
        assert!(!j.track_target_search(&with_hash(0, 0x811C_9DC5), now));
        assert!(!j.track_target_search(&with_hash(56, 0), now));
        assert!(!j.track_target_search(&with_hash(0x3FF, 0x1234_5678), now));
        assert!(j.target_search.is_none());
    }

    /// `D1_AH_PUBLIC_RELEASE_ON_SEARCH`: off, today's release 10 s after the region is first named;
    /// on, the same wait, but the release is held (timer kept) until the client is searching for
    /// the region (udt 21 target state 1). (One test: it owns the process environment.)
    #[test]
    fn the_public_threshold_release_on_search_waits_for_the_clients_search_state() {
        let _g = PUBLIC_ENV.lock().unwrap_or_else(|e| e.into_inner());
        std::env::set_var("D1_AH_PUBLIC_AMBASSADOR", "1");
        std::env::set_var("D1_AH_PUBLIC_REGIONS", "48");
        std::env::set_var("D1_AH_PUBLIC_THRESHOLD_MS", "10000");
        let sec = Duration::from_secs;
        let msg = |state| ClientMessage::ClientAuthoritativeDataUpdate { struct_image: target_image(48, state) };
        let fresh = || {
            let (mut i, now) = instance();
            i.set_pah_region(48, 0, 1);
            (i, now)
        };

        // Knob off: the wait starts when the record names the region, whatever the client reports.
        std::env::remove_var("D1_AH_PUBLIC_RELEASE_ON_SEARCH");
        let (mut i, t0) = fresh();
        i.on_client_message(&msg(0), t0);
        i.update_public_threshold(t0);
        i.update_public_threshold(t0 + sec(9));
        assert!(matches!(i.public_threshold, Some((48, _, false))));
        i.update_public_threshold(t0 + sec(10));
        assert!(matches!(i.public_threshold, Some((48, _, true))), "knob off: released after 10 s regardless");

        // Knob on, state 0 throughout: held, still waiting, never released.
        std::env::set_var("D1_AH_PUBLIC_RELEASE_ON_SEARCH", "1");
        let (mut i, t0) = fresh();
        i.on_client_message(&msg(0), t0);
        i.update_public_threshold(t0);
        i.update_public_threshold(t0 + sec(30));
        assert!(matches!(i.public_threshold, Some((48, s, false)) if s == t0), "state 0: held, timer kept");

        // State 1 seen at 3 s: released at 10 s (not 13).
        let (mut i, t0) = fresh();
        i.update_public_threshold(t0);
        i.on_client_message(&msg(1), t0 + sec(3));
        i.update_public_threshold(t0 + sec(9));
        assert!(matches!(i.public_threshold, Some((48, _, false))));
        i.update_public_threshold(t0 + sec(10));
        assert!(matches!(i.public_threshold, Some((48, _, true))), "released at 10 s");
        i.on_client_message(&msg(0), t0 + sec(11));
        i.update_public_threshold(t0 + sec(12));
        assert!(matches!(i.public_threshold, Some((48, _, true))), "a released region stays released");

        // State 1 seen only at 25 s: released at 25 s.
        let (mut i, t0) = fresh();
        i.update_public_threshold(t0);
        i.update_public_threshold(t0 + sec(24));
        assert!(matches!(i.public_threshold, Some((48, _, false))));
        i.on_client_message(&msg(1), t0 + sec(25));
        i.update_public_threshold(t0 + sec(25));
        assert!(matches!(i.public_threshold, Some((48, _, true))), "released at the first search poll");

        // State 1 then 0 before the wait is up: no release, timer kept.
        let (mut i, t0) = fresh();
        i.update_public_threshold(t0);
        i.on_client_message(&msg(1), t0 + sec(3));
        i.on_client_message(&msg(0), t0 + sec(4));
        i.update_public_threshold(t0 + sec(12));
        assert!(matches!(i.public_threshold, Some((48, s, false)) if s == t0));

        // Another region's state 1 does not release 48.
        let (mut i, t0) = fresh();
        i.update_public_threshold(t0);
        i.target_search = Some((56, 1, t0));
        i.update_public_threshold(t0 + sec(30));
        assert!(matches!(i.public_threshold, Some((48, _, false))));
        std::env::remove_var("D1_AH_PUBLIC_RELEASE_ON_SEARCH");
        for k in ["D1_AH_PUBLIC_AMBASSADOR", "D1_AH_PUBLIC_REGIONS", "D1_AH_PUBLIC_THRESHOLD_MS"] {
            std::env::remove_var(k);
        }
    }

    fn instance() -> (ActivityInstance, Instant) {
        let now = Instant::now();
        let mut i = ActivityInstance::new(0xD1A0_0000_0000_0001, "d1ah-test", now);
        i.on_connect(now);
        (i, now)
    }

    fn join_request(nonce: [u8; 4]) -> ClientMessage {
        let mut img = vec![0u8; 0x100];
        img[..4].copy_from_slice(&nonce);
        ClientMessage::from_struct_image(3, &img).unwrap()
    }

    /// ⭐ The nonce echo. `0x29BD10` compares `join_result+0x00` against a value the client set
    /// itself; a derived or zeroed nonce logs *"Received a join response that we didn't request?"*
    /// and the join is dropped.
    #[test]
    fn the_join_result_echoes_the_requests_nonce_byte_for_byte() {
        let (mut i, now) = instance();
        let out = i.on_client_message(&join_request([0xAA, 0xBB, 0xCC, 0xDD]), now);
        let AhMessage::JoinResult(j) = &out[0].message else { panic!("expected a join result") };
        assert_eq!(j.nonce, [0xAA, 0xBB, 0xCC, 0xDD]);
        assert_eq!(j.result, 0, "0 = accepted");
        assert_eq!(j.ah_id, 0xD1A0_0000_0000_0001);
        assert_eq!(j.session_id, b"d1ah-test");
        assert_eq!(i.state(), InstanceState::Live, "all four of 298EF0's messages went out");
    }

    /// ⭐⭐ **The regression that run `20260808-234535-CODEC-LIVE2` measured.** That run pushed
    /// two messages - udt 4 and udt 1 - and the client sat in `EST-N AH->0 MEM-0` for 22 s and
    /// gave up with `error.starting_private_activity_instance_timed_out_waiting_for_join_response`.
    /// `FUN_00298EF0` wants **four**, and none of the missing two is ever *asked* for.
    #[test]
    fn a_join_pushes_all_four_of_the_messages_establish_client_waits_on_in_ladder_order() {
        let (mut i, now) = instance();
        let out = i.on_client_message(&join_request([1, 2, 3, 4]), now);
        let udts: Vec<u32> = out.iter().map(|p| p.message.user_defined_type()).collect();
        assert_eq!(
            udts,
            vec![4, 0, 1, 11],
            "join_result -> entity_slots_allocated -> global_activity_state -> \
             replicate_membership, the order FUN_00760470's status ladder waits in"
        );
        // udt 0 is the WHOLE pool, unsolicited: FUN_010579F0 has no 'was it requested' check and
        // ac+0x64AA is written nowhere else in the image.
        let AhMessage::EntitySlotsAllocated(m) = &out[1].message else { panic!() };
        assert_eq!(m.count(), 12_288, "a full grant, not a batch");
        assert!(i.published_membership());
        // Not re-sent on a second join.
        assert_eq!(i.on_client_message(&join_request([1, 2, 3, 4]), now).len(), 1);
    }

    /// The membership is an **echo**, and it is refused rather than improvised when there is
    /// nothing to echo. A zero identity would still set `ac+0x131 & 1` (`0x29C730` sets it
    /// unconditionally) and then fail `FUN_0029FE70`'s slot search silently - the worst outcome,
    /// because it looks like it worked.
    #[test]
    fn a_join_request_too_short_to_carry_an_identity_loses_the_membership_push_not_fakes_it() {
        let (mut i, now) = instance();
        let short = ClientMessage::from_struct_image(3, &[0u8; 8]).unwrap();
        let udts: Vec<u32> =
            i.on_client_message(&short, now).iter().map(|p| p.message.user_defined_type()).collect();
        assert_eq!(udts, vec![4, 0, 1], "three of four, and the fourth is absent not invented");
        assert!(!i.published_membership());
        assert_eq!(i.state(), InstanceState::Joined, "not Live - we did not answer completely");
    }

    /// The identity in the membership is the client's own 40 bytes, at the offset the descriptor
    /// says a member record's identity lives - not a struct we built.
    #[test]
    fn the_membership_echoes_the_clients_identity_verbatim() {
        let (mut i, now) = instance();
        let mut img = vec![0u8; 0x100];
        for (k, b) in img.iter_mut().enumerate().skip(0x10).take(0x28) {
            *b = 0x40 + k as u8;
        }
        let out = i.on_client_message(&ClientMessage::from_struct_image(3, &img).unwrap(), now);
        let AhMessage::ReplicateMembership(m) = &out[3].message else { panic!() };
        assert_eq!(m.member_identity(), &img[0x10..0x38]);
        assert_eq!(
            m.acknowledged_session_host(),
            &img[0x10..0x18],
            "the AH acknowledges the solo member's player identifier as the peer-session host"
        );
        assert_eq!(m.image.len(), ReplicateMembership::STRUCT_SIZE);
        assert_eq!(m.image[ReplicateMembership::OCCUPANCY_MASK], 1, "slot 0, and only slot 0");
    }

    /// The client has no default keepalive cadence - its constructor writes 0 to `ac+0x6C74` - so
    /// an Activity Host that sends 0 has told the client to talk continuously.
    #[test]
    fn the_join_result_never_advertises_a_zero_keepalive_interval() {
        let (mut i, now) = instance();
        let out = i.on_client_message(&join_request([0; 4]), now);
        let AhMessage::JoinResult(j) = &out[0].message else { panic!() };
        assert!(j.keepalive_interval_ms > 0);
        assert_eq!(j.keepalive_interval_ms, JoinResult::DEFAULT_KEEPALIVE_MS);
    }

    /// ⭐ With a world period set, the join also sends udt 2 `world_globals_state`: enabled, then
    /// the f32 period (33.333 ms = 30 ticks/s, the image Codex measured: `0100000055550542`).
    #[test]
    fn the_join_sends_world_globals_when_a_period_is_set() {
        let (mut i, now) = instance();
        i.set_world_period_ms(100.0 / 3.0);
        let out = i.on_client_message(&join_request([0; 4]), now);
        assert_eq!(out.len(), 5, "join_result, entity grant, activity state, world globals, membership");
        let AhMessage::Opaque { user_defined_type: 2, bytes } = &out[3].message else { panic!("{:?}", out[3].message) };
        assert_eq!(bytes, &[1, 0, 0, 0, 0x55, 0x55, 0x05, 0x42]);
    }

    #[test]
    fn the_activity_state_is_published_exactly_once_and_it_is_1712_bytes() {
        let (mut i, now) = instance();
        let first = i.on_client_message(&join_request([0; 4]), now);
        assert_eq!(first.len(), 4, "join_result, entity grant, activity state, membership");
        let AhMessage::GlobalActivityState(s) = &first[2].message else { panic!() };
        assert_eq!(s.blob.len(), 0x6B0);
        // A second join does not re-publish any of the three unsolicited ones.
        let second = i.on_client_message(&join_request([0; 4]), now);
        assert_eq!(second.len(), 1);
    }

    /// ⚠ On a **pre-join** instance. Once the full pool has gone out unsolicited there is nothing
    /// left to allocate, and that is the correct answer - asserting the batch path on an exhausted
    /// allocator would be measuring the grant, not the allocator.
    #[test]
    fn allocating_entity_indices_grants_exactly_the_requested_count_in_a_0x600_mask() {
        let (mut i, now) = instance();
        let out = i.on_client_message(
            &ClientMessage::from_struct_image(19, &12u32.to_le_bytes()).unwrap(),
            now,
        );
        let AhMessage::EntitySlotsAllocated(m) = &out[0].message else { panic!() };
        assert_eq!(m.count(), 12);
        assert_eq!(m.to_struct_bytes().len(), 0x600);
        assert_eq!(i.entities().granted().count(), 12);
        // ⭐ And entity indices alone do NOT make an instance Live any more: `Live` means all four
        // of `FUN_00298EF0`'s messages went out, which only the join path does.
        assert_eq!(i.state(), InstanceState::Connected);
    }

    /// The unsolicited grant is the whole pool, and a later request honestly returns nothing.
    #[test]
    fn the_unsolicited_grant_is_the_whole_pool_and_leaves_nothing_to_allocate() {
        let (mut i, now) = instance();
        i.on_client_message(&join_request([0; 4]), now);
        assert_eq!(i.entities().granted().count(), 12_288);
        let out = i.on_client_message(
            &ClientMessage::from_struct_image(19, &12u32.to_le_bytes()).unwrap(),
            now,
        );
        let AhMessage::EntitySlotsAllocated(m) = &out[0].message else { panic!() };
        assert_eq!(m.count(), 0, "the client already holds all 12,288");
    }

    fn crucible_config(data: std::sync::Arc<crate::pvp::CrucibleData>) -> std::sync::Arc<crate::pvp_wire::CrucibleConfig> {
        std::sync::Arc::new(crate::pvp_wire::CrucibleConfig {
            registry: crate::pvp_driver::MatchRegistry::shared(crate::pvp_driver::Shared::new(data, Default::default(), None)),
            activities: Default::default(),
            hash_of_index: Default::default(),
            round_columns: crate::scoreboard_rows::Columns::rounds(),
            columns: Default::default(),
            codec: crate::script_bridge::ScriptConfig::host_codec(),
            catalog: std::sync::Arc::new(crate::incident_catalog::IncidentCatalog::built_in().unwrap()),
            tail: None,
            gen: 0,
            playlist: None,
            matches_file: None,
            epoch: Instant::now(),
            objects: Default::default(),
        })
    }

    /// A mode nobody comes back in is served before play (lifetime 1), so that its players are in the world when it begins.
    #[test]
    fn an_elimination_is_served_before_play() {
        let data = crate::pvp_driver::tests::data();
        let of = |mode| crate::pvp_driver::tests::playlist_of(&data, mode, None);
        let (elimination, control) = (of("elimination"), of("control"));
        let file = std::env::temp_dir().join(format!("d1ah-rounds-{}.txt", std::process::id()));
        let config = crucible_config(data.clone());
        let world = |pregame: bool| ServedWorld {
            pregame: pregame.then(|| PersonalFrames(std::sync::Arc::new(|_: &[u8]| Some((vec![0xB0], vec![0xB1]))))),
            ..served_world(None)
        };
        for (hash, pregame, want) in [(elimination, true, 0xB1), (elimination, false, 0xA1), (control, true, 0xA1)] {
            std::fs::write(&file, hash.to_string()).unwrap();
            let (mut i, now) = instance();
            i.set_activity_follow(file.clone(), [(hash, 416u16)].into_iter().collect());
            i.set_world_table([(416, world(pregame))].into_iter().collect());
            i.set_crucible(config.clone());
            i.on_client_message(&join_request([0; 4]), now);
            assert_eq!(i.sensor_payload.as_deref(), Some(&[want][..]), "{hash:#x}");
        }
        let _ = std::fs::remove_file(&file);
    }

    /// D1_AH_CRUCIBLE_IS_FFA: the join's udt 1 carries `is_ffa` for a free-for-all launch only.
    #[test]
    fn the_is_ffa_option_is_set_for_a_free_for_all_launch_only() {
        use crate::messages::OptionValue;
        const MAYHEM_RUMBLE: u32 = 0x9A2C_02C8;
        const KNOB: &str = "D1_AH_CRUCIBLE_IS_FFA";
        let data = crate::pvp_driver::tests::data();
        let control = crate::pvp_driver::tests::playlist_of(&data, "control", None);
        let file = std::env::temp_dir().join(format!("d1ah-ffa-{}.txt", std::process::id()));
        let table: std::collections::HashMap<u32, u16> = [(MAYHEM_RUMBLE, 421u16), (control, 422)].into_iter().collect();
        let config = crucible_config(data);
        let state = |hash: u32| {
            std::fs::write(&file, hash.to_string()).unwrap();
            let (mut i, now) = instance();
            i.set_activity_follow(file.clone(), table.clone());
            i.set_crucible(config.clone());
            let out = i.on_client_message(&join_request([0; 4]), now);
            out.into_iter()
                .find_map(|p| match p.message {
                    AhMessage::GlobalActivityState(s) => Some(s),
                    _ => None,
                })
                .expect("the join publishes udt 1")
        };
        std::env::remove_var(KNOB);
        let (mayhem_off, control_off) = (state(MAYHEM_RUMBLE), state(control));
        std::env::set_var(KNOB, "1");
        let (mayhem_on, control_on) = (state(MAYHEM_RUMBLE), state(control));
        std::env::remove_var(KNOB);
        let _ = std::fs::remove_file(&file);

        let mut want = mayhem_off.clone();
        want.set_option(0xDBDF_F5B1, OptionValue::Bool(true)).unwrap();
        assert_ne!(want.blob, mayhem_off.blob, "knob off: no option");
        assert_eq!(mayhem_on.blob, want.blob);
        assert_eq!(control_on.blob, control_off.blob, "a team mode: no option");
    }

    /// A Crucible playlist of the Director is served as one entry of its list: the entry's map, and the playlist and the
    /// entry's place in it for the client to take the mode from. A map nobody serves changes nothing.
    #[test]
    fn a_directors_playlist_is_served_as_an_entry_of_its_list() {
        const FREELANCE: u32 = 0x9D97_917F;
        let file = std::env::temp_dir().join(format!("d1ah-playlist-{}.txt", std::process::id()));
        std::fs::write(&file, FREELANCE.to_string()).unwrap();
        let rows = "364\t0x9d97917f\t0\t0\t131\t0xa\t0xd10020e4\t-\n364\t0x9d97917f\t1\t1\t133\t0xb\t0x5acde7cf\t-\n";
        let entries = crate::playlist_entries::PlaylistEntries::parse(rows, "", &|_| true, Default::default()).unwrap();
        let entries = std::sync::Arc::new(entries);
        let state = |served: u16| {
            let (mut i, now) = instance();
            i.set_activity_follow(file.clone(), [(FREELANCE, 364u16)].into_iter().collect());
            i.set_playlist_entries(entries.clone());
            i.set_world_table(std::collections::HashMap::from([(served, served_world(None))]));
            let out = i.on_client_message(&join_request([0; 4]), now);
            let s = out.into_iter().find_map(|p| if let AhMessage::GlobalActivityState(s) = p.message { Some(s) } else { None }).expect("udt 1");
            (i.activity_index(), s)
        };
        let ((on_map, s), (left, without)) = (state(133), state(200));
        let _ = std::fs::remove_file(&file);
        assert_eq!((on_map, left), (133, 364));
        let mut want = s.clone();
        want.set_activity_index(133);
        want.set_playlist(364, 1);
        assert_eq!(s.blob, want.blob, "Freelance's second entry, a Salvage");
        let mut other = without.clone();
        other.set_playlist(364, 1);
        assert_ne!(other.blob, without.blob, "nothing is named without a map");
    }

    /// D1_AH_CONTENT_OPTIONS: a strike launched from the Nightfall carries the Nightfall's options in udt 1, the same strike
    /// launched by itself only its own, and without the knob there are none.
    #[test]
    fn a_strike_carries_the_modifiers_of_the_playlist_it_was_launched_from() {
        const NIGHTFALL: u32 = 0xA085_18F5; // 627
        const STRIKE: u32 = 0x0F7D_7140; // 484, one of its strikes
        let file = std::env::temp_dir().join(format!("d1ah-options-{}.txt", std::process::id()));
        let options = |hash: u32, on: bool| {
            std::fs::write(&file, hash.to_string()).unwrap();
            let (mut i, now) = instance();
            i.content_options = on;
            i.set_activity_name("strike_reliquary");
            i.set_activity_follow(file.clone(), [(STRIKE, 484)].into_iter().collect());
            i.set_strike_playlists([(NIGHTFALL, vec![484])].into_iter().collect());
            let out = i.on_client_message(&join_request([0; 4]), now);
            let state = out.into_iter().find_map(|p| match p.message {
                AhMessage::GlobalActivityState(s) => Some(s),
                _ => None,
            });
            let state = state.expect("the join publishes udt 1");
            assert_eq!(state.activity_index(), 484);
            state.struct_bytes().expect("every option's type has an encoding");
            state.launch_slot_count() as usize
        };
        let count = |launched| crate::content_options::of(484, Some(launched), d1_bap::modifier_weeks::now(), own_rules()).len();
        assert_eq!(options(NIGHTFALL, false), 0);
        assert_eq!(options(STRIKE, true), count(STRIKE));
        assert_eq!(options(NIGHTFALL, true), count(NIGHTFALL));
        assert!(count(NIGHTFALL) > count(STRIKE), "the playlist's are more");
        let _ = std::fs::remove_file(&file);
    }

    /// ⭐ Activity follow: the join publishes the index the followed hash names, re-read per join,
    /// and an unknown hash (or no file) keeps the configured index.
    #[test]
    fn a_join_publishes_the_launched_activity_when_following() {
        let dir = std::env::temp_dir().join(format!("d1ah-follow-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let file = dir.join("launched.txt");
        let table: std::collections::HashMap<u32, u16> =
            [(0xFB5D_13A3u32, 410u16), (0x6D71_4C3A, 416)].into_iter().collect();

        let (mut i, now) = instance();
        i.set_activity_index(416);
        i.set_activity_follow(file.clone(), table.clone());
        let _ = std::fs::remove_file(&file);
        i.on_client_message(&join_request([0; 4]), now);
        assert_eq!(i.activity_index(), 416, "no file: the configured index stands");

        std::fs::write(&file, format!("{}\n", 0xFB5D_13A3u32)).unwrap();
        let (mut j, now) = instance();
        j.set_activity_index(416);
        j.set_activity_follow(file.clone(), table.clone());
        j.on_client_message(&join_request([0; 4]), now);
        assert_eq!(j.activity_index(), 410, "the launched Skirmish hash names index 410");

        std::fs::write(&file, "12345\n").unwrap();
        let (mut k, now) = instance();
        k.set_activity_index(416);
        k.set_activity_follow(file.clone(), table);
        k.on_client_message(&join_request([0; 4]), now);
        assert_eq!(k.activity_index(), 416, "an unknown hash keeps the configured index");
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// On a shared server the file names the last launch of anybody: a join takes what its own host's
    /// startup request launched, with a remap applied.
    #[test]
    fn a_join_takes_the_activity_its_host_was_started_for() {
        const HOST: u64 = 0xD1A0_0000_0000_0107;
        let dir = std::env::temp_dir().join(format!("d1ah-launched-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let file = dir.join("launched.txt");
        std::fs::write(&file, format!("{}\n", 0x03D6_3CD2u32)).unwrap(); // somebody else's Rumble
        let raw = std::collections::HashMap::from([(302u16, 0xFBFD_F050u32), (369, 0x03D6_3CD2)]);
        for (strike, host, want) in [(302u16, HOST, 302u16), (303, HOST, 303), (302, HOST + 1, 369)] {
            let groups = crate::group::InstanceGroups::shared();
            let (mut i, now) = instance();
            i.set_activity_index(416);
            i.set_activity_follow(file.clone(), [(0xFBFD_F050u32, strike), (0x03D6_3CD2, 369)].into_iter().collect());
            i.set_launched_hashes(raw.clone());
            let link = crate::group::GroupLink::new(groups, 1);
            link.launch(HOST, 302, 0xFFFF);
            i.set_group(link);
            let ClientMessage::JoinRequest { mut struct_image } = join_request([0; 4]) else { unreachable!() };
            struct_image[crate::group::JOIN_REQUEST_AH_ID..crate::group::JOIN_REQUEST_AH_ID + 8].copy_from_slice(&host.to_le_bytes());
            i.on_client_message(&ClientMessage::JoinRequest { struct_image }, now);
            assert_eq!(i.activity_index(), want);
        }
        // A strike playlist: the mission and its open areas play the same strike.
        let members = vec![302u16, 303, 304, 305];
        for host in HOST..HOST + 8 {
            let want = crate::noworld::pick_member(&members, host).unwrap();
            for (joined, mission) in [(host, 0), (HOST + 100, host)] {
                let (mut i, now) = instance();
                i.set_activity_follow(file.clone(), Default::default());
                i.set_strike_playlists([(0x03D6_3CD2u32, members.clone())].into_iter().collect());
                let ClientMessage::JoinRequest { mut struct_image } = join_request([0; 4]) else { unreachable!() };
                for (at, v) in [(crate::group::JOIN_REQUEST_AH_ID, joined), (crate::public_host::JOIN_MISSION_HOST, mission)] {
                    struct_image[at..at + 8].copy_from_slice(&v.to_le_bytes());
                }
                i.on_client_message(&ClientMessage::JoinRequest { struct_image }, now);
                assert_eq!(i.activity_index(), want);
            }
        }
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// Run fg2i: a join whose launched hash a remap published as another activity names that hash
    /// (for the bridge's lab completion); an unremapped launch names none.
    #[test]
    fn a_remapped_launch_is_known_at_the_join() {
        let dir = std::env::temp_dir().join(format!("d1ah-remap-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let file = dir.join("launched.txt");
        // D1_AH_ACTIVITY_REMAP=164:165 as main.rs applies it: 164's hash now names 165.
        let table: std::collections::HashMap<u32, u16> = [(0x6E0D_AE89u32, 165u16), (0x6EAF_0959, 165)].into_iter().collect();
        let remaps: std::collections::HashSet<u32> = [0x6E0D_AE89u32].into_iter().collect();
        for (launched, want) in [(0x6E0D_AE89u32, Some(0x6E0D_AE89u32)), (0x6EAF_0959, None)] {
            std::fs::write(&file, format!("{launched}
")).unwrap();
            let (mut i, now) = instance();
            i.set_activity_follow(file.clone(), table.clone());
            i.set_activity_remaps(remaps.clone());
            i.on_client_message(&join_request([0; 4]), now);
            assert_eq!(i.activity_index(), 165);
            assert_eq!(i.remapped_launch, want, "{launched:#x}");
        }
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// ⭐ A world served with a start region publishes it at blob `+0x54` and moves the PAH region
    /// record with it; a world without one leaves region 0.
    #[test]
    fn a_world_with_a_start_region_publishes_it() {
        let (mut i, _) = instance();
        i.set_pah_region(0, 0, 1);
        let AhMessage::GlobalActivityState(s) = &i.publish_activity_state().message else { panic!() };
        assert_eq!(s.start_region(), 0);
        i.set_start_region(8);
        let AhMessage::GlobalActivityState(s) = &i.publish_activity_state().message else { panic!() };
        assert_eq!(s.start_region(), 8, "bubble 8 `dome_a`");
        assert_eq!(i.pah_region(), Some((8, 0, 1)), "the PAH record names the same region");
    }

    /// ⭐ Mission steps fire in order on the sensor clock, and a region step moves the PAH record.
    #[test]
    fn mission_steps_switch_the_served_state_and_region() {
        let (mut i, now) = instance();
        i.set_pah_region(113, 0, 1);
        let step = |at: u64, b: u8, region| MissionStep {
            when: StepWhen::At(Duration::from_secs(at)),
            team0: vec![b],
            team_minus1: vec![b],
            personal: None,
            region,
            incident: None,
            complete: None, lifetime: None, results: None,
        };
        let mut steps = std::collections::HashMap::new();
        steps.insert(i.activity_index(), vec![step(0, 1, None), step(70, 2, None), step(120, 3, Some(112))]);
        i.set_mission_steps(steps);
        assert!(i.advance_mission(now));
        assert_eq!(i.sensor_payload.as_deref(), Some(&[1u8][..]));
        assert!(!i.advance_mission(now + Duration::from_secs(10)), "no new step yet");
        assert!(i.advance_mission(now + Duration::from_secs(71)));
        assert_eq!(i.sensor_payload.as_deref(), Some(&[2u8][..]));
        assert!(i.advance_mission(now + Duration::from_secs(130)));
        assert_eq!(i.sensor_payload.as_deref(), Some(&[3u8][..]));
        assert_eq!(i.pah_region(), Some((112, 0, 2)), "the teleport step moves the region");
    }

    /// A world without scripts: the frame built for the team the client reports is served instead,
    /// also with Crucible and the scripts switched on, as on our servers (neither runs here), and
    /// without a list of team 0 activities.
    #[test]
    fn the_served_world_takes_the_team_the_client_reports() {
        let report = |teams: &[i32]| {
            let row = |&team: &i32| {
                let mut image = crate::row_encoders::player_bundle_image([0; 8], true);
                crate::script_bridge::set_bundle_team(&mut image, team);
                crate::script_bridge::PlayerRowSense { group: 1, index: 5, image }
            };
            teams.iter().map(row).collect::<Vec<_>>()
        };
        let rewards = std::sync::Arc::new(std::sync::Mutex::new(crate::open_world::LoggedRewards));
        let (mut i, now) = instance();
        i.set_script_bridge(std::sync::Arc::new(crate::script_bridge::tests::test_config(rewards)));
        i.set_crucible(crucible_config(crate::pvp_driver::tests::data()));
        i.set_world_table(std::collections::HashMap::from([(i.activity_index(), served_world(None))]));
        i.on_client_message(&ClientMessage::from_struct_image(3, &[0; 0x100]).unwrap(), now);
        for (teams, frame) in [(&[-1][..], 0xA1u8), (&[0], 0xA0), (&[0, 0], 0xA0), (&[0, -1], 0xA0), (&[], 0xA0), (&[-1], 0xA1)] {
            i.sensor_sent = true;
            let before = i.sensor_payload.clone();
            i.player_team_sensed(&report(teams));
            assert_eq!(i.sensor_payload.as_deref(), Some(&[frame][..]), "teams {teams:?}");
            assert_eq!(i.sensor_sent, before == i.sensor_payload, "a new frame goes out");
        }
        i.set_sensor_payload(vec![9]);
        i.player_team_sensed(&report(&[0]));
        assert_eq!(i.sensor_payload.as_deref(), Some(&[9u8][..]), "a mission step's frame stays");
        assert!(i.sensor_team_frames.as_ref().unwrap().2.contains(&i.activity_index()), "the next one is team 0's");
    }

    #[test]
    fn a_player_who_turned_back_is_not_in_the_area_of_the_record() {
        let (mut i, t0) = instance();
        i.set_pah_region(88, 0, 4);
        let there = |i: &ActivityInstance| i.region_view().unwrap().there;
        assert!(there(&i), "still loading the first area");
        i.current_slice = Some(72);
        i.target_search = Some((88, 1, t0));
        assert!(there(&i), "on the way");
        i.target_search = None;
        assert!(!there(&i), "turned back");
        i.current_slice = Some(88);
        assert!(there(&i));
    }

    /// A wipe loads the area a player stands in again, under a new token. Who joins later finds it there by that one, not by
    /// the one it first came with (Devils' Lair, 2 January: neither game ever got anything of the other's).
    #[test]
    fn a_wipe_renews_the_token_of_the_area_a_player_stands_in() {
        let (mut i, now) = instance();
        i.set_pah_region(16, 0, 1);
        let mut says = |current: u32, target: u32, token: u8| {
            let mut img = vec![0u8; 0x220];
            for (at, set) in [(0xB8, current), (0x158, target)] {
                img[at..at + 4].copy_from_slice(&set.to_le_bytes());
                img[at + 4..at + 8].copy_from_slice(&u32::from(set != u32::MAX).to_le_bytes());
            }
            img[0x1F8] = token;
            i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img }, now);
            let view = i.region_view().unwrap();
            (view.region, view.token, view.standing)
        };
        const NONE: u32 = u32::MAX;
        says(16, NONE, 21);
        assert_eq!(says(NONE, 16, 41), (16, 41, None));
        says(16, NONE, 41);
        assert_eq!(says(16, 152, 42), (152, 42, Some((16, 41))));
        assert_eq!(says(16, 152, 43), (152, 43, Some((16, 41))), "a retry of the way out is not the area's");
    }

    /// ⭐ A client walking into another bubble gets the region record for its target, once.
    #[test]
    fn the_region_record_follows_the_clients_slice_target() {
        let (mut i, now) = instance();
        i.set_pah_region(112, 0, 2);
        let mut img = vec![0u8; 0x220];
        img[0xB8..0xBC].copy_from_slice(&112u32.to_le_bytes());
        img[0x158..0x15C].copy_from_slice(&24u32.to_le_bytes());
        let stray = ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img.clone() };
        i.on_client_message(&stray, now);
        assert_eq!(i.pah_region(), Some((112, 0, 2)), "a target without its bubble hash is a delta artefact");
        img[0x15C..0x160].copy_from_slice(&0x4415_15C2u32.to_le_bytes());
        let zero = ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img.clone() };
        i.on_client_message(&zero, now);
        assert_eq!(i.pah_region(), Some((112, 0, 2)), "token 0 is reserved: no transition yet");
        img[0x1F8] = 3;
        let msg = ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img.clone() };
        i.on_client_message(&msg, now);
        assert_eq!(i.pah_region(), Some((24, 0, 3)), "target 24 with the client's token");
        i.on_client_message(&msg, now);
        assert_eq!(i.pah_region(), Some((24, 0, 3)), "the same target and token change nothing");
        // A retried transition to the same target advances the client's token (route6: 96/5 while
        // the host had inferred 4); the record must follow it.
        img[0x1F8] = 4;
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img.clone() }, now);
        assert_eq!(i.pah_region(), Some((24, 0, 4)), "a same-target retry follows the client's token");
    }

    /// A Crucible map's only area is index 0 and has no name, which otherwise means "no target". After a round's restart the client asks
    /// for it with a new token; without the answer it hung on the round's result until its wipe timed out (30 December 2026).
    #[test]
    fn the_unnamed_area_a_restart_sends_the_client_to_is_followed() {
        let (mut i, now) = instance();
        i.set_pah_region(0, 0, 1);
        let mut img = vec![0u8; 0x220];
        img[0x15C..0x160].copy_from_slice(&0x811C_9DC5u32.to_le_bytes());
        img[0x1F8] = 2;
        assert!(!i.follow_slice_target(&img, now), "no restart: that is no target");
        let restart = crate::script_bridge::WorldRestart { epoch: 1, step: 0, tick: 0, area: Some((0, 0x811C_9DC5)), request: 0 };
        i.restart_sent = Some(restart);
        assert!(!i.follow_slice_target(&img, now), "nor before the client was sent there");
        i.restart_sent = Some(crate::script_bridge::WorldRestart { step: 1, request: 2, ..restart });
        assert!(i.follow_slice_target(&img, now) && i.pah_region() == Some((0, 0, 2)));
        i.restart_sent = Some(crate::script_bridge::WorldRestart { step: 1, area: Some((8, 0x811C_9DC5)), ..restart });
        img[0x1F8] = 3;
        assert!(!i.follow_slice_target(&img, now), "nor for another area");
    }

    #[test]
    fn the_start_and_the_hosts_moves_name_the_missions_spawn_point() {
        let (mut i, _) = instance();
        i.activity_name = "mission_pug".into();
        i.set_start_region(9);
        assert_eq!(i.start_region, Some((9, crate::spawn_transitions::UNNAMED)), "off by default");
        i.set_spawn_transitions(true);
        assert_eq!(Some(i.start_spawn(9)), crate::spawn_transitions::start("mission_pug"));
        i.set_start_region(8);
        assert_eq!(i.start_region, crate::spawn_transitions::area("mission_pug", 8).map(|h| (8, h)), "a move names its area's point");
        assert_eq!(i.area_spawn(0), crate::spawn_transitions::UNNAMED);
        i.activity_name = "act_mars_m07_lowergarden".into();
        i.spawn_phase = Some("phase_lowergarden_hopdown".bytes().fold(crate::spawn_transitions::UNNAMED, |h, b| h.wrapping_mul(0x0100_0193) ^ u32::from(b)));
        assert_eq!(Some(i.area_spawn(104)), crate::spawn_transitions::phase(&i.activity_name, i.spawn_phase.unwrap()), "a script phase's own point");
    }

    /// D1_AH_FOLLOW_PRIVATE_TARGET: a private slice set's record has no name, so the client's
    /// target for it carries the FNV basis 0x811c9dc5 on a real index. A tester's strike_oyster set
    /// (00a1, 10 Dec) went 64 -> back to its private start set 24 with `target 0x18/0x811c9dc5`
    /// and no region record ever followed; the client waited for host data for ever.
    #[test]
    fn a_target_into_a_private_slice_set_is_followed_only_with_the_knob() {
        let image = |target: u32, hash: u32, token: u8| {
            let mut img = vec![0u8; 0x220];
            img[0xB8..0xBC].copy_from_slice(&64u32.to_le_bytes());
            img[0x158..0x15C].copy_from_slice(&target.to_le_bytes());
            img[0x15C..0x160].copy_from_slice(&hash.to_le_bytes());
            img[0x1F8] = token;
            ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img }
        };
        // Off (the default): unchanged, the private target is dropped.
        let (mut off, now) = instance();
        off.set_pah_region(64, 0, 10);
        off.on_client_message(&image(24, 0x811C_9DC5, 11), now);
        assert_eq!(off.pah_region(), Some((64, 0, 10)), "without the knob a private target is not followed");
        // On: the record follows the client back into private set 24 with its token.
        let (mut on, now) = instance();
        on.set_follow_private_target(true);
        on.set_pah_region(64, 0, 10);
        on.on_client_message(&image(24, 0x811C_9DC5, 11), now);
        assert_eq!(on.pah_region(), Some((24, 0, 11)), "the knob follows a private target");
        // Still not followed with the knob: the basis hash on index 0 (an unset record), the
        // "none" index 0x3FF (a cleared target), hash 0 (a delta artefact) and token 0.
        for (target, hash, token, why) in [
            (0, 0x811C_9DC5, 12, "index 0 with the basis hash is an unset record"),
            (0x3FF, 0x811C_9DC5, 12, "index 0x3FF is a cleared target"),
            (88, 0, 12, "hash 0 is a delta artefact"),
            (88, 0x811C_9DC5, 0, "token 0 is reserved"),
        ] {
            on.on_client_message(&image(target, hash, token), now);
            assert_eq!(on.pah_region(), Some((24, 0, 11)), "{why}");
        }
        // A named (public) target is followed with or without the knob, as before.
        on.on_client_message(&image(48, 0xEFEF_8119, 12), now);
        assert_eq!(on.pah_region(), Some((48, 0, 12)), "a named target is followed as before");
    }

    /// ⭐ Plan step 5, as the live PAH did it in Restoration: the client's udt 21 TARGET record
    /// for its public region names the session (record +0x14) and its new public host (+0x98);
    /// the PAH's next membership carries both in the region record (+0x4C, +0xD0). The values
    /// here are synthetic; the layout is the live one.
    #[test]
    fn the_pah_advertises_the_public_session_the_client_reports() {
        let (mut i, now) = instance();
        i.on_client_message(&join_request([1, 2, 3, 4]), now);
        i.set_pah_region(56, 0, 1);
        const TARGET: usize = 0x158;
        // Reserved for this test: no lib test may create and drop an instance with this id (the
        // live-host set is process-wide, and an ended id is never advertised).
        let public_host = 0xD1A0_0000_0000_0002u64;
        let mut session = vec![0u8; ReplicateMembership::PAH_ADVERTISED_SESSION_LEN];
        session[0] = 0x4E;
        session[4..0x44].fill(0xAB);
        let mut img = vec![0u8; 0x220];
        img[TARGET..TARGET + 4].copy_from_slice(&56u32.to_le_bytes());
        img[TARGET + 4..TARGET + 8].copy_from_slice(&0x2EA8_FB98u32.to_le_bytes());
        img[TARGET + 0x14..TARGET + 0x98].copy_from_slice(&session);
        img[0x1F8] = 1;
        // Its own id is not advertised: the live public instances served no region records.
        img[TARGET + 0x98..TARGET + 0xA0].copy_from_slice(&i.ah_id().to_le_bytes());
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img.clone() }, now);
        assert_eq!(i.public_session(56), None);
        img[TARGET + 0x98..TARGET + 0xA0].copy_from_slice(&public_host.to_le_bytes());
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img }, now);
        let AhMessage::ReplicateMembership(m) = i.membership_due(now).expect("re-published").message else {
            panic!("expected a membership")
        };
        let rec = &m.image[ReplicateMembership::PAH_REGIONS..][..ReplicateMembership::PAH_REGION_STRIDE];
        assert_eq!(&rec[0..4], &56u32.to_le_bytes());
        assert_eq!(&rec[0x4C..0xD0], &session[..]);
        assert_eq!(&rec[0xD0..0xD8], &public_host.to_le_bytes());
    }

    /// A udt 21 TARGET record for `region` naming a public session on `host` (synthetic values, the
    /// live layout: session at record +0x14, host at +0x98).
    fn public_session_report(region: u32, host: u64) -> ClientMessage {
        const TARGET: usize = 0x158;
        let mut img = vec![0u8; 0x220];
        img[TARGET..TARGET + 4].copy_from_slice(&region.to_le_bytes());
        img[TARGET + 4..TARGET + 8].copy_from_slice(&0x2EA8_FB98u32.to_le_bytes());
        img[TARGET + 0x14..TARGET + 0x18].copy_from_slice(&0x4Eu32.to_le_bytes());
        img[TARGET + 0x18..TARGET + 0x58].fill(0xAB);
        img[TARGET + 0x98..TARGET + 0xA0].copy_from_slice(&host.to_le_bytes());
        img[0x1F8] = 1; // the client's token byte (+0x1F8, the TOKEN offset used elsewhere in this file)
        ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img }
    }

    /// A route that leaves region 152 and returns (one tester run; a test
    /// target, not a constant): a public session whose host's connection has
    /// closed is no longer advertised, so the ambassador's matchmaking threshold releases on the
    /// return as it did on the first visit; a session whose host is still live stays advertised.
    /// (One test: it owns the process environment; host ids are unique to it, the live set being
    /// process-wide.)
    #[test]
    fn a_public_session_whose_host_has_ended_is_no_longer_advertised() {
        let _g = PUBLIC_ENV.lock().unwrap_or_else(|e| e.into_inner());
        std::env::set_var("D1_AH_PUBLIC_AMBASSADOR", "1");
        std::env::set_var("D1_AH_PUBLIC_REGIONS", "152");
        std::env::set_var("D1_AH_PUBLIC_THRESHOLD_MS", "10000");
        let sec = Duration::from_secs;
        let new_host = |id: u64| ActivityInstance::new(id, "d1ah-public-host", Instant::now());

        // Synthetic host ids, unique to this test.
        for (host_id, host_ends) in [(0xD1A0_0000_0152_0001u64, true), (0xD1A0_0000_0152_0002u64, false)] {
            let (mut i, t0) = instance();
            i.on_client_message(&join_request([1, 2, 3, 4]), t0);
            i.set_pah_region(152, 0, 1);
            let mut host = Some(new_host(host_id));

            // (a) A session reported on a live host is advertised, and holds off the release.
            i.on_client_message(&public_session_report(152, host_id), t0);
            assert_eq!(i.public_session(152).map(|(_, h)| h), Some(host_id));
            i.update_public_threshold(t0);
            i.update_public_threshold(t0 + sec(11));
            assert!(matches!(i.public_threshold, Some((152, _, false))), "a live session: nothing to release");

            // The client leaves for another region (not public: the wait is dropped) ...
            i.set_pah_region(72, 0, 2);
            i.update_public_threshold(t0 + sec(60));
            assert!(i.public_threshold.is_none());
            if host_ends {
                host = None;
            }

            // ... and returns to 152.
            let t1 = t0 + sec(600);
            i.set_pah_region(152, 0, 3);
            i.membership_dirty = false;
            i.update_public_threshold(t1);
            if host_ends {
                // (b) The dead session is dropped (and the next publish with it), the wait starts
                // afresh and releases after the usual 10 s.
                assert_eq!(i.public_session(152), None);
                assert!(i.public_sessions.is_empty());
                assert!(i.membership_dirty, "the next publish drops the advertisement");
                assert!(matches!(i.public_threshold, Some((152, s, false)) if s == t1));
                i.update_public_threshold(t1 + sec(9));
                assert!(matches!(i.public_threshold, Some((152, _, false))));
                i.update_public_threshold(t1 + sec(10));
                assert!(matches!(i.public_threshold, Some((152, _, true))), "released 10 s after the return");
                // A stale report of the ended host is not advertised again.
                i.on_client_message(&public_session_report(152, host_id), t1 + sec(11));
                assert_eq!(i.public_session(152), None);
            } else {
                // (c) Its host is still live (another player may be in it): still advertised.
                assert_eq!(i.public_session(152).map(|(_, h)| h), Some(host_id));
                i.update_public_threshold(t1 + sec(11));
                assert!(matches!(i.public_threshold, Some((152, _, false))), "no release for a live session");
                assert!(host.is_some());
            }
        }
        for k in ["D1_AH_PUBLIC_AMBASSADOR", "D1_AH_PUBLIC_REGIONS", "D1_AH_PUBLIC_THRESHOLD_MS"] {
            std::env::remove_var(k);
        }
    }

    /// Two players share a public area's host: it lives on when the first one in leaves, and the
    /// one who left no longer speaks for its session (another member may have taken it over).
    #[test]
    fn a_shared_area_lives_until_its_last_member_leaves() {
        let now = Instant::now();
        let groups = crate::group::InstanceGroups::shared();
        // Synthetic host ids, unique to this test.
        let (area, mission) = (0xD1A0_0000_0048_0001u64, 0xD1A0_0000_0048_0101u64);
        let member = |host: u64, own: u64, conn: u64| {
            let mut i = ActivityInstance::new(own, "d1ah-shared", now);
            i.set_group(crate::group::GroupLink::new(groups.clone(), conn));
            i.on_connect(now);
            let mut img = vec![0u8; 0x100];
            img[8..16].copy_from_slice(&host.to_le_bytes());
            img[0x20..0x28].copy_from_slice(&(0xA + conn).to_le_bytes());
            i.on_client_message(&ClientMessage::JoinRequest { struct_image: img }, now);
            assert_eq!(i.ah_id(), host);
            i
        };
        let a = member(area, area, 0);
        let b = member(area, area + 1, 1);
        drop(a);
        assert!(!LiveHost::has_ended(area), "the second player is still in it");

        let mut lead = member(mission, mission, 2);
        let _guest = member(mission, mission + 1, 3);
        lead.on_client_message(&public_session_report(48, area), now);
        assert!(lead.public_session(48).is_some());
        lead.on_client_message(&public_session_report(56, area + 2), now);
        assert!(lead.public_session(48).is_none(), "the leader left 48");
        assert!(lead.public_session(56).is_some());

        drop(b);
        assert!(LiveHost::has_ended(area), "nobody is left in it");
    }

    /// A Crucible map is slice set 0, whose current record looks unset: the trip is over once the
    /// target has gone back to "none" with its token.
    #[test]
    fn a_member_arrives_in_slice_set_0_when_its_target_clears() {
        use crate::messages::ReplicateMembership as RM;
        let now = Instant::now();
        let (groups, host) = (crate::group::InstanceGroups::shared(), 0xD1A0_0000_0000_0A01u64);
        let mut link = crate::group::GroupLink::new(groups.clone(), 0);
        let mut join = vec![0u8; 0x100];
        join[8..16].copy_from_slice(&host.to_le_bytes());
        link.join(host, &join).unwrap();
        let mut i = ActivityInstance::new(host, "d1ah-pvp", now);
        i.set_group(link);
        let report = |target: u32, hash: u32, token: u8| {
            let mut b = vec![0u8; 0x220];
            b[0x158..0x15C].copy_from_slice(&target.to_le_bytes());
            b[0x15C..0x160].copy_from_slice(&hash.to_le_bytes());
            b[0x1F8] = token;
            b
        };
        let in_world = || {
            let mut image = vec![0u8; RM::STRUCT_SIZE];
            assert!(groups.lock().unwrap().compose(host, &mut image));
            image[RM::IN_WORLD_MASK]
        };
        for (target, hash, token) in [(0, 0, 0), (0, 0, 1), (u32::MAX, 0x811C_9DC5, 0)] {
            i.track_current_slice(&report(target, hash, token));
            assert_eq!(in_world(), 0, "not there yet");
        }
        i.track_current_slice(&report(u32::MAX, 0x811C_9DC5, 1));
        assert_eq!((in_world(), i.current_slice), (1, None));
    }

    /// The live-host set: an id is ended only when its last instance drops, a second instance on
    /// the same id keeps it live, and moving an instance to another id is not the old host ending.
    #[test]
    fn the_live_host_set_ends_an_id_with_its_last_instance() {
        let now = Instant::now();
        let id = 0xD1A0_0000_0153_0001u64; // synthetic id
        let a = ActivityInstance::new(id, "d1ah-a", now);
        let b = ActivityInstance::new(id, "d1ah-b", now);
        drop(a);
        assert!(!LiveHost::has_ended(id), "another instance still presents the id");
        drop(b);
        assert!(LiveHost::has_ended(id));
        let revived = ActivityInstance::new(id, "d1ah-r", now);
        assert!(!LiveHost::has_ended(id), "a new instance revives the id");
        drop(revived);
        assert!(LiveHost::has_ended(id));
        let mut c = ActivityInstance::new(id + 10, "d1ah-c", now);
        c.set_ah_id(id + 11);
        assert!(!LiveHost::has_ended(id + 10), "moving to another id is not the host ending");
        drop(c);
        assert!(LiveHost::has_ended(id + 11));
        assert!(!LiveHost::has_ended(0xD1A0_0000_0153_0099), "an id never served counts as live");
    }

    /// The ended list is bounded: past the cap the oldest id is forgotten (counts as live again),
    /// the newest stays. (A local set: the process-wide one is shared with other tests.)
    #[test]
    fn the_ended_host_list_is_bounded() {
        let base = 0xD1A0_0000_0154_0000u64; // synthetic ids
        let mut h = LiveHosts { live: Vec::new(), ended: std::collections::VecDeque::new() };
        for n in 0..=ENDED_HOSTS_CAP as u64 {
            h.mark_ended(base + n);
        }
        assert!(!h.ended.contains(&base), "the oldest end was evicted");
        assert!(h.ended.contains(&(base + 1)));
        assert!(h.ended.contains(&(base + ENDED_HOSTS_CAP as u64)), "the newest end is kept");
        assert_eq!(h.ended.len(), ENDED_HOSTS_CAP);
    }

    /// The entity-slot handover, live layout and synthetic set: 25 is answered with 23 and 26
    /// with 24, each with the client's set and the next counter value; off, neither is answered.
    #[test]
    fn the_slot_handover_answers_abandon_and_purge_with_the_clients_set() {
        let (mut i, now) = instance();
        let mut abandon = vec![0u8; 0x608];
        abandon[0] = 3;
        abandon[4..8].copy_from_slice(&0xFB6F_F000u32.to_le_bytes());
        abandon[0x604] = 3;
        let msg = ClientMessage::Other { user_defined_type: 25, struct_image: abandon.clone() };
        let opaque = |out: Vec<AhPush>| -> Vec<(u32, Vec<u8>)> {
            out.into_iter()
                .filter_map(|p| match p.message {
                    AhMessage::Opaque { user_defined_type, bytes } if matches!(user_defined_type, 23 | 24) => {
                        Some((user_defined_type, bytes))
                    }
                    _ => None,
                })
                .collect()
        };
        assert!(opaque(i.on_client_message(&msg, now)).is_empty(), "off by default");
        i.set_slot_handover(true);
        let [(udt, claim)] = opaque(i.on_client_message(&msg, now)).try_into().unwrap();
        assert_eq!((udt, claim.len(), claim[0], claim[0x604]), (23, 0x608, 1, 4));
        assert_eq!(&claim[4..0x604], &abandon[4..0x604]);
        let mut purge = vec![0u8; 0x604];
        purge[0] = 4;
        purge[4..0x604].copy_from_slice(&abandon[4..0x604]);
        let msg = ClientMessage::Other { user_defined_type: 26, struct_image: purge };
        let [(udt, purged)] = opaque(i.on_client_message(&msg, now)).try_into().unwrap();
        assert_eq!((udt, purged.len(), purged[0], purged[1]), (24, 0x604, 4, 2));
        assert_eq!(&purged[4..], &abandon[4..0x604]);
    }

    /// A fireteam in one instance: the enemies one player leaves behind go to the one who stays, and both games go through
    /// every step (they drop each other's packets at different epochs).
    #[test]
    fn a_fireteams_handover_reaches_every_member_in_order() {
        let now = Instant::now();
        let groups = crate::group::InstanceGroups::shared();
        let host = 0xD1A0_0000_0025_0001u64;
        let member = |conn: u64| {
            let mut i = ActivityInstance::new(host + conn, "d1ah-slots", now);
            i.set_group(crate::group::GroupLink::new(groups.clone(), conn));
            i.on_connect(now);
            let mut img = vec![0u8; 0x100];
            img[8..16].copy_from_slice(&host.to_le_bytes());
            img[0x20..0x28].copy_from_slice(&(0xA + conn).to_le_bytes());
            let out = i.on_client_message(&ClientMessage::JoinRequest { struct_image: img }, now);
            let start = out.iter().find_map(|p| match &p.message { AhMessage::JoinResult(r) => Some(r.replication_epoch), _ => None });
            let slots = out.iter().find_map(|p| match &p.message { AhMessage::EntitySlotsAllocated(m) => Some(m.clone()), _ => None });
            (i, start.unwrap(), slots.unwrap())
        };
        let in_area = |i: &mut ActivityInstance, area: u32| {
            let mut udt21 = vec![0u8; 0x220];
            udt21[0xB8..0xBC].copy_from_slice(&(area << 3).to_le_bytes());
            udt21[0xBC..0xC0].copy_from_slice(&1u32.to_le_bytes());
            i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: udt21 }, now);
        };
        // (udt, epoch, the slots named) of what a connection sends.
        let steps = |out: Vec<AhPush>| -> Vec<(u32, u8, usize)> {
            out.into_iter()
                .filter_map(|p| match p.message {
                    AhMessage::Opaque { user_defined_type: udt @ (23 | 24), bytes } => {
                        Some((udt, bytes[udt as usize - 23], crate::slot_handover::slots_of(&bytes).unwrap().count()))
                    }
                    _ => None,
                })
                .collect()
        };
        let says = |udt: u32, first: u8| {
            let mut image = vec![0u8; 0x608];
            (image[0], image[4]) = (first, 0b111);
            ClientMessage::Other { user_defined_type: udt, struct_image: image }
        };
        let (mut a, epoch, own) = member(0);
        assert_eq!((epoch, own.count()), (0, 500));
        in_area(&mut a, 13);
        assert!(steps(a.on_client_message(&says(25, 13), now)).is_empty(), "alone in a mission: as before");
        let (mut b, ..) = member(1);
        in_area(&mut b, 13);
        assert_eq!(steps(a.on_client_message(&says(25, 13), now)), [(23, 1, 0)]);
        in_area(&mut a, 7);
        assert_eq!(steps(b.slot_orders(now)), [(23, 1, 3)], "the one who stayed carries on with them");
        assert_eq!(steps(b.on_client_message(&says(26, 4), now)), [(24, 2, 3)]);
        assert_eq!(steps(a.slot_orders(now)), [(24, 2, 3)]);
        assert!(b.slot_orders(now).is_empty() && a.slot_orders(now).is_empty());
        // One of them keeps living there; who comes in now starts where the others are, without its slots.
        in_area(&mut a, 13);
        assert_eq!(steps(a.on_client_message(&says(25, 13), now)), [(23, 3, 0)]);
        drop(a);
        let (mut a, epoch, own) = member(2);
        assert_eq!((epoch, own.count(), own.get(0), own.get(3)), (4, 500, false, false), "none of what the first one had");
        assert!(a.slot_orders(now).is_empty());
        assert_eq!(steps(b.slot_orders(now)), [(23, 3, 3), (23, 4, 497)], "whoever leaves: the other carries on");
        // The enemies come with the area (32), before the leaver's game says that its player is out of it.
        in_area(&mut a, 13);
        assert!(steps(b.on_client_message(&says(32, 13), now)).is_empty() && a.slot_orders(now).is_empty());
        in_area(&mut b, 7);
        assert_eq!(steps(a.slot_orders(now)), [(23, 5, 3)]);
        // A wipe: what the dead and the enemies dropped goes, for everybody, and for a lone player too.
        let restarts = |i: &mut ActivityInstance, state: u8| {
            let mut udt21 = vec![0u8; 0x220];
            udt21[0xB8..0xBC].copy_from_slice(&(13u32 << 3).to_le_bytes());
            udt21[0xBC..0xC0].copy_from_slice(&1u32.to_le_bytes());
            udt21[ReplicateMembership::CLIENT_RESTART] = state;
            i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: udt21 }, now);
        };
        b.slot_orders(now);
        restarts(&mut a, 2);
        assert_eq!(steps(a.on_client_message(&says(25, 13), now)), [(24, 6, 3)]);
        assert_eq!(steps(b.slot_orders(now)), [(24, 6, 3)]);
        drop((a, b));
        let (mut a, ..) = member(3);
        restarts(&mut a, 2);
        assert_eq!(steps(a.on_client_message(&says(25, 13), now)), [(24, 1, 3)]);
        restarts(&mut a, 0);
        assert!(steps(a.on_client_message(&says(25, 13), now)).is_empty(), "only in a wipe");
    }

    /// #1347: whoever leaves the Tower is gone for the others too. Their games keep all that the leaver's ran, the
    /// Guardian included, until the host says that nothing is left in those slots.
    #[test]
    fn a_player_who_leaves_a_social_space_does_not_stay_there_as_a_model() {
        let now = Instant::now();
        let groups = crate::group::InstanceGroups::shared();
        let host = 0xD1A0_0000_0000_1347u64;
        let member = |conn: u64, world: &str| {
            let mut i = ActivityInstance::new(host + conn, world, now);
            i.set_group(crate::group::GroupLink::new(groups.clone(), conn));
            i.on_connect(now);
            i.activity_name = world.into();
            let mut img = vec![0u8; 0x100];
            img[8..16].copy_from_slice(&host.to_le_bytes());
            img[0x20..0x28].copy_from_slice(&(0xA + conn).to_le_bytes());
            let out = i.on_client_message(&ClientMessage::JoinRequest { struct_image: img }, now);
            let start = out.iter().find_map(|p| match &p.message { AhMessage::JoinResult(r) => Some(r.replication_epoch), _ => None });
            let slots = out.iter().find_map(|p| match &p.message { AhMessage::EntitySlotsAllocated(m) => Some(m.clone()), _ => None });
            assert!(i.slot_orders(now).is_empty(), "nothing to do for one who comes");
            (i, start.unwrap(), slots.unwrap())
        };
        // (udt, epoch, the slots named) of what a connection sends.
        let told = |i: &mut ActivityInstance| -> Vec<(u32, u8, crate::entity::EntitySlotMask)> {
            let of = |p: AhPush| match p.message {
                AhMessage::Opaque { user_defined_type: udt @ (23 | 24), bytes } => (udt, bytes[udt as usize - 23], crate::slot_handover::slots_of(&bytes).unwrap()),
                other => panic!("{other:?}"),
            };
            i.slot_orders(now).into_iter().map(of).collect()
        };
        let (mut a, _, a_ran) = member(0, "city_tower_d1");
        let (b, epoch, b_ran) = member(1, "city_tower_d1");
        let (mut c, ..) = member(2, "city_tower_d1");
        assert_eq!((epoch, b_ran.count()), (0, 500));
        drop(b);
        assert_eq!(told(&mut a), [(24, 1, b_ran.clone())], "all that B ran, and nothing of anybody else's");
        assert_eq!(told(&mut c), [(24, 1, b_ran.clone())], "every member, in step");
        assert!(told(&mut a).is_empty() && told(&mut c).is_empty(), "once");
        let (mut b, epoch, again) = member(3, "city_tower_d1");
        assert_eq!((epoch, again), (1, b_ran), "the place is free for the next one, who starts where the others are");
        // Whoever ran the hall walks out of it: one who is there goes on with its people, or each of them stands there twice.
        let in_area = |i: &mut ActivityInstance, area: u32, at: Instant| {
            let mut udt21 = vec![0u8; 0x220];
            udt21[0xB8..0xBC].copy_from_slice(&(area << 3).to_le_bytes());
            udt21[0xBC..0xC0].copy_from_slice(&1u32.to_le_bytes());
            i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: udt21 }, at);
        };
        in_area(&mut a, 3, now);
        in_area(&mut b, 3, now);
        let mut hall = crate::entity::EntitySlotMask::empty();
        (0..crate::entity::ENTITY_INDEX_COUNT).filter(|i| a_ran.get(*i)).take(57).for_each(|i| _ = hall.set(i));
        let mut image = vec![0u8; 0x604];
        image[0] = 3;
        image[4..].copy_from_slice(&hall.to_struct_bytes());
        a.on_client_message(&ClientMessage::Other { user_defined_type: 32, struct_image: image }, now);
        in_area(&mut a, 0, now); // answered with A's own step
        let none = crate::entity::EntitySlotMask::empty();
        assert_eq!((told(&mut b), told(&mut c)), (vec![(23, 2, hall.clone())], vec![(23, 2, none)]));
        // The first member leaves, with all it still ran: the hall's people stay.
        drop(a);
        let mut rest = a_ran;
        rest.subtract(&hall);
        assert_eq!((told(&mut b), told(&mut c)), (vec![(24, 3, rest.clone())], vec![(24, 3, rest)]));
        // However long ago the next one's game said something, it waits for the last one's to let go.
        let later = now + Duration::from_secs(10);
        in_area(&mut b, 0, later);
        in_area(&mut c, 3, later);
        assert!(c.slot_orders(later).is_empty() && c.group.as_ref().unwrap().slot_orders_due());
        drop((b, c));
        // Where a fight is shared it is handed on instead, and the other's game says what it cannot take over.
        let (a, ..) = member(4, "strike_devils_lair");
        let (mut b, ..) = member(5, "strike_devils_lair");
        drop(a);
        assert!(matches!(told(&mut b)[..], [(23, 1, _)]));
    }

    /// ⭐ A changed membership carries the next update number, or the client never re-reads the
    /// region record (`0x778D60` skips an update number it already processed).
    #[test]
    fn a_changed_membership_advances_the_update_number() {
        let (mut i, now) = instance();
        let out = i.on_client_message(&join_request([1, 2, 3, 4]), now);
        let number = |m: &ReplicateMembership| u32::from_le_bytes(m.image[..4].try_into().unwrap());
        let joined = out
            .iter()
            .find_map(|p| match &p.message { AhMessage::ReplicateMembership(m) => Some(number(m)), _ => None })
            .expect("the join publishes a membership");
        assert_eq!(joined, 1);
        i.set_pah_region(112, 0, 2);
        let mut img = vec![0u8; 0x220];
        img[0xB8..0xBC].copy_from_slice(&112u32.to_le_bytes());
        img[0x158..0x15C].copy_from_slice(&24u32.to_le_bytes());
        img[0x15C..0x160].copy_from_slice(&0x4415_15C2u32.to_le_bytes());
        img[0x1F8] = 3;
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img.clone() }, now);
        let AhMessage::ReplicateMembership(m) = i.membership_due(now).expect("re-published").message else {
            panic!("expected a membership")
        };
        assert_eq!(number(&m), 2, "the next update number");
        assert_eq!(m.pah_region_id(), 24);
        // The client took up a request with a token of its own: before a wipe nothing answers it.
        assert!(i.membership_due(now).is_none());
        img[ReplicateMembership::MEMBER_REQUEST_TOKEN] = 1;
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img.clone() }, now);
        assert!(i.membership_due(now).is_none());
        // From a wipe on its list entry answers with it, once.
        i.restart_sent = Some(crate::script_bridge::WorldRestart { epoch: 1, step: 0, tick: 0, area: None, request: 2 });
        for _ in 0..2 {
            i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img.clone() }, now);
        }
        let AhMessage::ReplicateMembership(m) = i.membership_due(now).expect("re-published").message else {
            panic!("expected a membership")
        };
        assert_eq!((number(&m), m.image[0x229]), (3, 1), "56578 0x7825EF reads the first member's token there (its record at +8 of the group it walks)");
        assert!(i.membership_due(now).is_none());
    }

    /// ⭐ A host incident goes out as udt 18 with its type and body in place.
    #[test]
    fn a_host_incident_is_a_udt_18_image() {
        let img = incident_image(1504, &[0xAA, 0xBB]);
        assert_eq!(img.len(), 0x2CC);
        assert_eq!(&img[0..8], &[1, 0, 0, 0, 0xE0, 0x05, 0, 0]);
        assert_eq!(&img[0xD4..0xDA], &[2, 0, 0, 0, 0xAA, 0xBB]);
    }

    /// An older lab list with a world drop still addresses its own host.
    #[test]
    fn a_steps_drop_names_the_instances_own_host() {
        let steps = include_str!("../../../../fixtures/56578/mission/agr-steps-divide.txt");
        let hex = steps.split("incident=1851:").nth(1).unwrap().split_whitespace().next().unwrap();
        let (first, other) = (crate::registry::FIRST_ACTIVITY_HOST_ID, 0xD1A0_0000_0000_001C);
        let written = hex_bytes(hex);
        let mut body = written.clone();
        readdress(&mut body, first, first);
        assert_eq!(body, written, "the first host's drop is the file's");
        readdress(&mut body, first, other);
        assert_ne!(body, written, "the file names the first host");
        readdress(&mut body, other, first);
        assert_eq!(body, written, "only the id changed");
    }

    /// ⭐ The trigger name in a 3403 report, from the run agr-breach13 incident (trigger 34).
    #[test]
    fn a_trigger_report_names_its_trigger() {
        let mut img = vec![0u8; 0x2CC];
        let body = hex_bytes("1009a7015a200000000000403a2000000000004021e8d0000000000000a16d3f4906599a3d1b325768e27a008a04727714");
        img[0xD8..0xD8 + body.len()].copy_from_slice(&body);
        // Bytes +0xD8.. of the decoded struct; the name sits at body bit 303.
        assert_eq!(trigger_report(&img), Some((0x992B_B471, 0x1D, 34)));
        assert_eq!(
            StepWhen::parse("^0x992bb471/0x1d/34|900"),
            Some(StepWhen::OnTrigger { alternatives: vec![], until: None, group: 0x992B_B471, kind: 0x1D, index: 34, timeout: Duration::from_secs(900) })
        );
    }

    fn hex_bytes(s: &str) -> Vec<u8> {
        (0..s.len()).step_by(2).map(|k| u8::from_str_radix(&s[k..k + 2], 16).unwrap()).collect()
    }

    /// ⭐ A slice step fires when the client reports that slice set as current.
    #[test]
    fn a_slice_step_fires_when_the_client_is_in_that_slice_set() {
        assert_eq!(StepWhen::parse("%24|900"), Some(StepWhen::OnSlice { slice: 24, timeout: Duration::from_secs(900) }));
        let (mut i, now) = instance();
        let mut img = vec![0u8; 0x220];
        img[0xB8..0xBC].copy_from_slice(&24u32.to_le_bytes());
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img.clone() }, now);
        assert_eq!(i.current_slice, None, "a current record without its hash is a delta artefact");
        img[0xBC..0xC0].copy_from_slice(&0x4415_15C2u32.to_le_bytes());
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: img }, now);
        assert_eq!(i.current_slice, Some(24));
    }

    /// ⭐ An incident step fires on the client's report (not on its own echo), else on the timeout.
    #[test]
    fn an_incident_step_fires_on_the_report_or_the_timeout() {
        assert_eq!(
            StepWhen::parse("@891,1726|70"),
            Some(StepWhen::OnIncident { incidents: [891, 1726, u32::MAX, u32::MAX], timeout: Duration::from_secs(70) })
        );
        assert_eq!(StepWhen::parse("+5"), Some(StepWhen::AfterPrevious(Duration::from_secs(5))));
        assert_eq!(StepWhen::parse("120"), Some(StepWhen::At(Duration::from_secs(120))));
        let (mut i, now) = instance();
        let step = |when, b: u8| MissionStep { when, team0: vec![b], team_minus1: vec![b], personal: None, region: None, incident: None, complete: None, lifetime: None, results: None };
        let on891 = StepWhen::parse("@891|70").unwrap();
        let mut steps = std::collections::HashMap::new();
        steps.insert(i.activity_index(), vec![step(StepWhen::At(Duration::ZERO), 1), step(on891.clone(), 2), step(on891, 3)]);
        i.set_mission_steps(steps);
        assert!(i.advance_mission(now));
        let incident = |t: u32| {
            let mut img = vec![0u8; 0x2CC];
            img[0..4].copy_from_slice(&1u32.to_le_bytes());
            img[4..8].copy_from_slice(&t.to_le_bytes());
            ClientMessage::Other { user_defined_type: 18, struct_image: img }
        };
        i.on_client_message(&incident(891), now + Duration::from_millis(500));
        assert!(!i.advance_mission(now + Duration::from_secs(1)), "an echo of the step does not count");
        i.on_client_message(&incident(891), now + Duration::from_secs(20));
        assert!(i.advance_mission(now + Duration::from_secs(20)), "the skip/end report fires step 1");
        assert_eq!(i.sensor_payload.as_deref(), Some(&[2u8][..]));
        assert!(!i.advance_mission(now + Duration::from_secs(30)));
        assert!(i.advance_mission(now + Duration::from_secs(91)), "no report: the timeout fires step 2");
        assert_eq!(i.sensor_payload.as_deref(), Some(&[3u8][..]));
    }

    #[test]
    fn cohort_parser_requires_explicit_unique_nonnegative_members_and_finite_deadline() {
        assert_eq!(StepWhen::parse("!0x062dd95d:6,5|600"), Some(StepWhen::OnSquadsCleared {
            group: 0x062D_D95D, cohort: vec![5,6], waves: vec![], timeout: Duration::from_secs(600),
        }));
        for bad in ["!1:1+1|2", "!1:1+|2", "!1:1+2,2|2", "!1:1+-2|2", "!0x062dd95d|600", "!0x062dd95d:|600", "!1:5,5|2", "!1:-1|2",
                    "!1:32768|2", "!1:5,|2", "!1:5|NaN", "!1:5|inf", "!1:5|-1", "!0:5|2"] {
            assert!(StepWhen::parse(bad).is_none(), "{bad}");
        }
    }

    #[test]
    fn dock_clear_handles_either_wave_without_requiring_both() {
        use crate::sense::{SquadCount, SenseUpdate};
        for wave in [11, 12] {
            let step = StepWhen::parse("!0x062dd95d:8,9,10+11,12|600").unwrap();
            let (mut i, now) = hold_fixture(false, &[step]);
            let report = |i: &mut ActivityInstance, index, live| {
                i.on_sense_update(SenseUpdate { epoch: i.squad_epoch(), generation: 1,
                    counts: vec![SquadCount { group: 0x062d_d95d, kind: 1, index, live }],
                    squads: vec![], player_rows: vec![], rows: vec![], tallies: vec![] });
                i.set_sense_ready(true);
            };
            let late = now + Duration::from_secs(700);
            for index in 8..=10 {
                assert!(!i.advance_mission(late));
                report(&mut i, index, 1);
                report(&mut i, index, 0);
            }
            report(&mut i, wave, 1);
            assert!(!i.advance_mission(late));
            report(&mut i, wave, -1);
            assert!(!i.advance_mission(late));
            report(&mut i, wave, 0);
            assert!(i.advance_mission(late));
        }
    }

    #[test]
    fn kill_gate_holds_past_deadline_until_the_full_current_cohort_is_zero() {
        use crate::sense::{SquadCount, SenseUpdate};
        let (mut i, now) = instance();
        let step = |when, b: u8| MissionStep { when, team0: vec![b], team_minus1: vec![b], personal: None, region: None, incident: None, complete: None, lifetime: None, results: None };
        let mut steps = std::collections::HashMap::new();
        steps.insert(i.activity_index(), vec![step(StepWhen::At(Duration::ZERO), 1),
            step(StepWhen::parse("!0x062dd95d:5,6|10").unwrap(), 2)]);
        i.set_mission_steps(steps);
        assert!(i.advance_mission(now));
        let squad = |index, live| SquadCount { group: 0x062D_D95D, kind: 1, index, live };
        let report = |i: &mut ActivityInstance, counts: Vec<_>| {
            i.on_sense_update(SenseUpdate { epoch: i.squad_epoch(), generation: 1, counts, squads: vec![], player_rows: vec![], rows: vec![], tallies: vec![] });
            i.set_sense_ready(true);
        };
        report(&mut i, vec![squad(5,1)]);
        report(&mut i, vec![squad(5,0)]);
        assert!(!i.advance_mission(now + Duration::from_secs(600)), "missing member cannot time out to success");
        report(&mut i, vec![squad(6,1)]);
        report(&mut i, vec![squad(6,-1)]);
        assert!(!i.advance_mission(now + Duration::from_secs(601)), "negative is not zero");
        report(&mut i, vec![squad(6,1), squad(6,0)]);
        i.set_sense_ready(false);
        assert!(!i.advance_mission(now + Duration::from_secs(602)), "queued delta may supersede zero");
        i.set_sense_ready(true);
        assert!(i.advance_mission(now + Duration::from_secs(603)));
        assert_eq!(i.sensor_payload.as_deref(), Some(&[2u8][..]));
    }

    #[test]
    fn rejoin_activity_and_slice_changes_invalidate_kill_evidence() {
        let (mut i, now) = instance();
        let epoch = i.squad_epoch();
        i.on_client_message(&join_request([0;4]), now);
        assert_ne!(epoch, i.squad_epoch());
        let epoch = i.squad_epoch();
        i.set_activity_index(i.activity_index() + 1);
        assert_ne!(epoch, i.squad_epoch());
        let mut image = vec![0; 0xC0];
        image[0xB8..0xBC].copy_from_slice(&104u32.to_le_bytes());
        image[0xBC..0xC0].copy_from_slice(&123u32.to_le_bytes());
        i.track_current_slice(&image);
        let epoch = i.squad_epoch();
        image[0xB8..0xBC].copy_from_slice(&105u32.to_le_bytes());
        i.track_current_slice(&image);
        assert_ne!(epoch, i.squad_epoch());
    }

    /// `complete=` parses the table's four hashes (cinematic unless `:gameplay`), and a step that
    /// carries one queues a whole udt-18 envelope: the cinematic chain and a natively encoded body.
    #[test]
    fn a_completing_step_queues_the_activity_complete_envelope() {
        let c = StepCompletion::parse("0x9a7acc78:0x648999f4:0x4d78882e:0x95c17d0f").unwrap();
        assert_eq!(c.end, crate::row_encoders::EndKind::Cinematic);
        assert_eq!(c.hashes.place, 0x95C1_7D0F);
        assert_eq!(StepCompletion::parse("1:2:3:4:gameplay").unwrap().end, crate::row_encoders::EndKind::Gameplay);
        assert!(StepCompletion::parse("1:2:3").is_none() && StepCompletion::parse("1:2:3:4:x").is_none());
        assert_eq!(c.next, None);
        assert_eq!(StepCompletion::parse_next("0:0x8ae8da69"), Some((0, 0x8AE8_DA69)), "cine_reveal's next: the Tower");
        assert!(StepCompletion::parse_next("0").is_none() && StepCompletion::parse_next("70000:1").is_none());

        let (mut i, now) = instance();
        i.on_client_message(&join_request([1, 2, 3, 4]), now);
        let mut steps = std::collections::HashMap::new();
        steps.insert(i.activity_index(), vec![MissionStep {
            when: StepWhen::At(Duration::ZERO), team0: vec![1], team_minus1: vec![1], personal: None, region: None, incident: None, complete: Some(c), lifetime: None, results: None,
        }]);
        i.set_mission_steps(steps);
        let body = i.completion_body(c).expect("a joined player");
        assert_eq!(body.hashes.activity, 0x9A7A_CC78);
        assert_eq!(body.image()[0x10..0x18], i.ah_id.to_le_bytes(), "the host at +0x10");
        // The native codec needs the build's schemas (D1_BUILDS/D1_BUILD), which the lab host has.
        if d1_rsat::schemas().is_err() {
            return;
        }
        assert!(i.advance_mission(now));
        assert_eq!(i.pending_envelopes.len(), 1, "the envelope is queued");
        let image = &i.pending_envelopes[0];
        assert_eq!(image.len(), crate::completion::ENVELOPE_SIZE);
        assert_eq!(u32::from_le_bytes(image[0..4].try_into().unwrap()), 4, "the cinematic chain: 965, 2937, 2009, 614");
        assert_eq!(u32::from_le_bytes(image[4..8].try_into().unwrap()), 965);
    }

    /// One player skips a scene: it ends for the fireteam member still watching too, scene by scene
    /// up to the completion (the shape of cine-reveal-steps.txt), and not for another instance or
    /// the same players' next launch.
    #[test]
    fn a_skipped_cinematic_completes_for_the_whole_fireteam() {
        let now = Instant::now();
        let groups = crate::group::InstanceGroups::shared();
        let c = StepCompletion::parse("0x9a7acc78:0x648999f4:0x4d78882e:0x95c17d0f").unwrap();
        // A synthetic host id, unique to this test.
        let host = 0xD1A0_0000_0052_0001u64;
        let member = |host: u64, conn: u64| {
            let mut i = ActivityInstance::new(host + conn, "d1ah-cinematic", now);
            i.set_group(crate::group::GroupLink::new(groups.clone(), conn));
            i.on_connect(now);
            let mut img = vec![0u8; 0x100];
            img[8..16].copy_from_slice(&host.to_le_bytes());
            img[0x20..0x28].copy_from_slice(&(0xA + conn).to_le_bytes());
            i.on_client_message(&ClientMessage::JoinRequest { struct_image: img }, now);
            let step = |when, complete| MissionStep {
                when, team0: vec![1], team_minus1: vec![1], personal: None, region: None, incident: None, complete, lifetime: None, results: None,
            };
            let done = StepWhen::parse("@891,1726|900").unwrap();
            i.set_mission_steps(std::collections::HashMap::from([(i.activity_index(), vec![
                step(StepWhen::At(Duration::ZERO), None),
                step(done.clone(), None),
                step(done, None),
                step(StepWhen::AfterPrevious(Duration::from_secs(4)), Some(c)),
            ])]));
            assert!(i.advance_mission(now), "the cinematic plays");
            i
        };
        let (mut lead, mut guest, mut other) = (member(host, 0), member(host, 1), member(host + 0x100, 2));
        let later = now + Duration::from_secs(30);
        assert!(!lead.advance_mission(later) && !guest.advance_mission(later), "nobody finished or skipped it");
        lead.incidents.push((1726, later));
        assert!(lead.advance_mission(later));
        assert!(guest.advance_mission(later), "the member still watching");
        assert!(!guest.advance_mission(later), "the second scene still plays");
        let second = later + Duration::from_secs(30);
        lead.incidents = vec![(1726, second)];
        assert!(lead.advance_mission(second) && guest.advance_mission(second));
        assert!(guest.advance_mission(second + Duration::from_secs(4)), "the completion");
        assert_eq!(guest.mission_step, Some(3));
        assert!(!other.advance_mission(second), "another instance's");
        let group = lead.group.as_ref().unwrap();
        assert!(group.cinematic_over(c.hashes.activity, 1) && group.cinematic_over(c.hashes.activity, 2));
        group.launch(host, 1, 1);
        assert!(!group.cinematic_over(c.hashes.activity, 1), "a new launch");
    }

    /// The scenes after The Plaguelands and The Iron Tomb, from their committed schedules, for two players: the world
    /// waits, the scene plays until the client reports its end, and it completes as itself and leads to the Iron Temple.
    #[test]
    fn the_scenes_of_rise_of_iron_play_to_their_end() {
        let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578/mission");
        for (file, index, hash) in [("cine-fall-steps.txt", 384u16, 0x2986_6189u32), ("cine-peace-steps.txt", 382, 0xA938_696A)] {
            let mut lifetimes = Vec::new();
            let steps: Vec<MissionStep> = std::fs::read_to_string(dir.join(file)).unwrap().lines()
                .map(|l| l.split('#').next().unwrap_or("").split_whitespace().collect::<Vec<_>>())
                .filter(|f| !f.is_empty())
                .map(|f| {
                    assert_eq!(f[0].parse(), Ok(index), "{file}");
                    let list = std::fs::read_to_string(dir.join(f[3])).unwrap_or_else(|e| panic!("{}: {e}", f[3]));
                    lifetimes.push(crate::sensor_list::listed_phase(&list).unwrap());
                    let of = |name: &str| f.iter().find_map(|t| t.strip_prefix(name));
                    let complete = of("complete=").map(|v| StepCompletion { next: of("next=").and_then(StepCompletion::parse_next), ..StepCompletion::parse(v).unwrap() });
                    MissionStep {
                        when: StepWhen::parse(f[1]).unwrap(), team0: vec![1], team_minus1: vec![1], personal: None, region: None, incident: None, complete, lifetime: None, results: None,
                    }
                })
                .collect();
            assert_eq!(lifetimes, [0, 1, 4, 6, 8], "{file}: as the live scenes");
            let done = steps[3].complete.expect("the scene completes when it is over");
            assert_eq!((done.hashes.activity, done.next), (hash, Some((397, 0xD129_0DE0))), "{file}");
            assert!(steps.iter().enumerate().all(|(i, s)| i == 3 || s.complete.is_none()));

            let now = Instant::now();
            let groups = crate::group::InstanceGroups::shared();
            let host = 0xD1A0_0000_0053_0000u64 + u64::from(index); // synthetic, unique to this test
            let mut party: Vec<ActivityInstance> = (0..2u64).map(|conn| {
                let mut i = ActivityInstance::new(host + (conn << 32), "d1ah-scene", now);
                i.set_group(crate::group::GroupLink::new(groups.clone(), conn));
                i.on_connect(now);
                let mut img = vec![0u8; 0x100];
                img[8..16].copy_from_slice(&host.to_le_bytes());
                img[0x20..0x28].copy_from_slice(&(0xA + conn).to_le_bytes());
                i.on_client_message(&ClientMessage::JoinRequest { struct_image: img }, now);
                i.set_mission_steps(std::collections::HashMap::from([(i.activity_index(), steps.clone())]));
                i
            }).collect();
            let at = |s: u64| now + Duration::from_secs(s);
            let mut all = |now: Instant| party.iter_mut().map(|i| (i.advance_mission(now), i.mission_step)).collect::<Vec<_>>();
            assert_eq!(all(at(0)), [(true, Some(0)); 2]);
            assert_eq!(all(at(19)), [(false, Some(0)); 2], "the cushion while the client loads");
            assert_eq!(all(at(20)), [(true, Some(1)); 2]);
            assert_eq!(all(at(45)), [(false, Some(1)); 2], "a game that still loads would leave the player out of the film (#965)");
            party.iter_mut().for_each(|i| i.on_sense_payload(at(46)));
            let mut all = |now: Instant| party.iter_mut().map(|i| (i.advance_mission(now), i.mission_step)).collect::<Vec<_>>();
            assert_eq!(all(at(46)), [(true, Some(2)); 2], "the scene plays");
            assert_eq!(all(at(150)), [(false, Some(2)); 2], "until the client says it is over");
            party[0].incidents.push((891, at(151)));
            let mut all = |now: Instant| party.iter_mut().map(|i| (i.advance_mission(now), i.mission_step)).collect::<Vec<_>>();
            assert_eq!(all(at(151)), [(true, Some(3)); 2], "done, for both");
            assert_eq!(all(at(152)), [(true, Some(4)); 2], "the end");
            assert_eq!(all(at(1000)), [(false, Some(4)); 2]);
        }
    }

    /// A private slice set's current record carries the FNV basis as its hash (run awk6:
    /// `0x11/0x811c9dc5`, The Awoken's PRV17.17) and still counts; hash 0 and the unset index-0
    /// basis record do not.
    #[test]
    fn a_private_slice_set_with_the_fnv_basis_hash_is_tracked() {
        let now = Instant::now();
        let mut i = ActivityInstance::new(0xD1A0_0000_0000_0001, "d1ah-test", now);
        let image = |index: u32, hash: u32| {
            let mut b = vec![0u8; 0x220];
            b[0xB8..0xBC].copy_from_slice(&index.to_le_bytes());
            b[0xBC..0xC0].copy_from_slice(&hash.to_le_bytes());
            b
        };
        i.track_current_slice(&image(0, 0));
        assert_eq!(i.current_slice, None, "hash 0: absent");
        i.track_current_slice(&image(0, 0x811C_9DC5));
        assert_eq!(i.current_slice, None, "index 0 with the basis: the unset record");
        i.track_current_slice(&image(0x11, 0x811C_9DC5));
        assert_eq!(i.current_slice, Some(17), "a private slice set");
        i.track_current_slice(&image(1, 0x811C_9DC5));
        assert_eq!(i.current_slice, Some(1), "the teleport to slice set 1");
        i.track_current_slice(&image(24, 0x6893_5472));
        assert_eq!(i.current_slice, Some(24), "a named slice set, as before");
    }

    /// ⭐ A teleport step asks (state 1), finishes (state 3) and drops the group slice-set request,
    /// re-publishing the membership each time.
    #[test]
    fn a_teleport_step_runs_the_slice_request_handshake() {
        let (mut i, now) = instance();
        i.set_pah_region(113, 0, 1);
        i.on_client_message(&join_request([0; 4]), now);
        let mut steps = std::collections::HashMap::new();
        steps.insert(
            i.activity_index(),
            vec![MissionStep { when: StepWhen::At(Duration::ZERO), team0: vec![1], team_minus1: vec![1], personal: None, region: Some(112), incident: None, complete: None, lifetime: None, results: None }],
        );
        i.set_mission_steps(steps);
        assert!(i.advance_mission(now));
        let req = |p: Option<AhPush>| match p.map(|p| p.message) {
            Some(AhMessage::ReplicateMembership(m)) => m.slice_request(),
            _ => None,
        };
        assert_eq!(req(i.membership_due(now)), Some((1, 112)), "state 1 asks for 112");
        assert!(i.membership_due(now + Duration::from_secs(5)).is_none(), "nothing new yet");
        // No arrival seen: state 3 goes out on the fallback timer (the loading client ignores it)...
        assert_eq!(req(i.membership_due(now + Duration::from_secs(21))), Some((3, 112)), "state 3 finishes");
        // ...and stays while the client is still loading (darkwithin-0118-a: the Dome took 72 s;
        // the old 30 s drop left the arrived client waiting until its 120 s timeout).
        assert!(i.membership_due(now + Duration::from_secs(31)).is_none(), "not dropped before the arrival");
        assert!(i.membership_due(now + Duration::from_secs(71)).is_none());
        i.on_client_message(&slice_report(112), now + Duration::from_secs(72));
        assert!(i.membership_due(now + Duration::from_secs(72)).is_none(), "the arrived client sees state 3");
        assert!(i.membership_due(now + Duration::from_secs(80)).is_none());
        assert_eq!(req(i.membership_due(now + Duration::from_secs(82))), Some((0, 0)), "dropped 10 s after the arrival");
        assert_eq!(i.pah_region(), Some((112, 0, 2)), "the teleport is the second transition");
    }

    /// A udt 21 image whose CURRENT record (+0xB8) names private slice set `index` (FNV basis hash,
    /// as hosted clients report it).
    fn slice_report(index: u32) -> ClientMessage {
        let mut image = vec![0u8; 0x220];
        image[0xB8..0xBC].copy_from_slice(&index.to_le_bytes());
        image[0xBC..0xC0].copy_from_slice(&0x811C_9DC5u32.to_le_bytes());
        ClientMessage::ClientAuthoritativeDataUpdate { struct_image: image }
    }

    /// An arrival before the fallback timer finishes the request at once (labs: the client ended
    /// its teleport within 0.5 s of state 3), and the request is dropped 10 s later.
    #[test]
    fn a_teleport_finishes_when_the_client_reports_the_slice_set() {
        let (mut i, now) = instance();
        i.set_pah_region(113, 0, 1);
        i.on_client_message(&join_request([0; 4]), now);
        let mut steps = std::collections::HashMap::new();
        steps.insert(
            i.activity_index(),
            vec![MissionStep { when: StepWhen::At(Duration::ZERO), team0: vec![1], team_minus1: vec![1], personal: None, region: Some(112), incident: None, complete: None, lifetime: None, results: None }],
        );
        i.set_mission_steps(steps);
        assert!(i.advance_mission(now));
        let req = |p: Option<AhPush>| match p.map(|p| p.message) {
            Some(AhMessage::ReplicateMembership(m)) => m.slice_request(),
            _ => None,
        };
        assert_eq!(req(i.membership_due(now)), Some((1, 112)));
        i.on_client_message(&slice_report(112), now + Duration::from_secs(5));
        assert_eq!(req(i.membership_due(now + Duration::from_secs(5))), Some((3, 112)), "state 3 on the arrival");
        assert!(i.slice_bridge_told, "the scripts are told on the arrival");
        assert!(i.membership_due(now + Duration::from_secs(14)).is_none());
        assert_eq!(req(i.membership_due(now + Duration::from_secs(15))), Some((0, 0)), "dropped 10 s later");
    }

    /// A client that never reports the slice set: the request is dropped once the client's own
    /// 120 s teleport timeout has passed.
    #[test]
    fn a_teleport_with_no_arrival_is_dropped_after_the_client_timeout() {
        let (mut i, now) = instance();
        i.set_pah_region(113, 0, 1);
        i.on_client_message(&join_request([0; 4]), now);
        let mut steps = std::collections::HashMap::new();
        steps.insert(
            i.activity_index(),
            vec![MissionStep { when: StepWhen::At(Duration::ZERO), team0: vec![1], team_minus1: vec![1], personal: None, region: Some(112), incident: None, complete: None, lifetime: None, results: None }],
        );
        i.set_mission_steps(steps);
        assert!(i.advance_mission(now));
        let req = |p: Option<AhPush>| match p.map(|p| p.message) {
            Some(AhMessage::ReplicateMembership(m)) => m.slice_request(),
            _ => None,
        };
        assert_eq!(req(i.membership_due(now)), Some((1, 112)));
        assert_eq!(req(i.membership_due(now + Duration::from_secs(20))), Some((3, 112)));
        assert!(i.membership_due(now + Duration::from_secs(29)).is_none());
        assert!(!i.slice_bridge_told);
        // The scripts are told at 30 s as before; the request itself stays up for the client.
        assert!(i.membership_due(now + Duration::from_secs(30)).is_none());
        assert!(i.slice_bridge_told);
        assert!(i.membership_due(now + Duration::from_secs(124)).is_none());
        assert_eq!(req(i.membership_due(now + Duration::from_secs(125))), Some((0, 0)));
    }

    /// The way back to slice set 0 ends when its target clears, not after the 20 s of a trip with no report.
    #[test]
    fn a_teleport_to_slice_set_0_arrives_when_its_target_clears() {
        let (mut i, now) = instance();
        let basis = 0x811C_9DC5u32;
        let report = |current: u32, target: u32, token: u8| {
            let mut b = vec![0u8; 0x220];
            for (at, v) in [(0xB8, current), (0xBC, basis), (0x158, target), (0x15C, basis)] {
                b[at..at + 4].copy_from_slice(&v.to_le_bytes());
            }
            b[0x1F8] = token;
            b
        };
        i.track_current_slice(&report(1, u32::MAX, 2));
        assert_eq!(i.current_slice, Some(1));
        i.request_teleport(0, now);
        for (current, target) in [(1, 0), (u32::MAX, 0)] {
            i.track_current_slice(&report(current, target, 3));
            assert_eq!((i.slice_arrived, i.current_slice), (false, Some(1)), "still on the way");
        }
        i.track_current_slice(&report(0, u32::MAX, 3));
        assert_eq!((i.slice_arrived, i.current_slice), (true, Some(0)));
    }

    /// The slice set on record can be stale, so a request for it is not an arrival by itself:
    /// state 1 goes out, and the next report naming that set finishes the request.
    #[test]
    fn a_teleport_to_the_slice_set_on_record_waits_for_a_report_after_the_request() {
        let (mut i, now) = instance();
        i.set_pah_region(113, 0, 1);
        i.on_client_message(&join_request([0; 4]), now);
        i.on_client_message(&slice_report(112), now);
        assert_eq!(i.current_slice, Some(112));
        let mut steps = std::collections::HashMap::new();
        steps.insert(
            i.activity_index(),
            vec![MissionStep { when: StepWhen::At(Duration::ZERO), team0: vec![1], team_minus1: vec![1], personal: None, region: Some(112), incident: None, complete: None, lifetime: None, results: None }],
        );
        i.set_mission_steps(steps);
        assert!(i.advance_mission(now));
        let req = |p: Option<AhPush>| match p.map(|p| p.message) {
            Some(AhMessage::ReplicateMembership(m)) => m.slice_request(),
            _ => None,
        };
        assert_eq!(req(i.membership_due(now)), Some((1, 112)), "state 1 is published first");
        assert!(i.membership_due(now + Duration::from_secs(3)).is_none());
        // A report for another set is not the arrival.
        i.on_client_message(&slice_report(113), now + Duration::from_secs(4));
        assert!(i.membership_due(now + Duration::from_secs(4)).is_none());
        i.on_client_message(&slice_report(112), now + Duration::from_secs(6));
        assert_eq!(req(i.membership_due(now + Duration::from_secs(6))), Some((3, 112)));
    }

    /// `D1_AH_HOLD_STEPS_IN_SLICE_LOAD` fixtures: an instance in slice set 10 with a step list
    /// [t=0 step, then the given steps], the first already fired.
    fn hold_fixture(on: bool, whens: &[StepWhen]) -> (ActivityInstance, Instant) {
        let (mut i, now) = instance();
        i.set_pah_region(10, 0, 1);
        i.set_hold_steps_in_slice_load(on.then_some(Duration::from_secs(60)));
        let step = |when, b: u8| MissionStep { when, team0: vec![b], team_minus1: vec![b], personal: None, region: None, incident: None, complete: None, lifetime: None, results: None };
        let mut list = vec![step(StepWhen::At(Duration::ZERO), 0)];
        list.extend(whens.iter().enumerate().map(|(k, w)| step(w.clone(), k as u8 + 1)));
        let mut steps = std::collections::HashMap::new();
        steps.insert(i.activity_index(), list);
        i.set_mission_steps(steps);
        assert!(i.advance_mission(now));
        let mut cur = vec![0u8; 0x220];
        cur[0xB8..0xBC].copy_from_slice(&10u32.to_le_bytes());
        cur[0xBC..0xC0].copy_from_slice(&0x1234u32.to_le_bytes());
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: cur }, now);
        assert_eq!(i.current_slice, Some(10));
        (i, now)
    }

    fn slice_image(current: Option<u32>, target: Option<(u32, u8)>) -> ClientMessage {
        let mut b = vec![0u8; 0x220];
        if let Some(c) = current {
            b[0xB8..0xBC].copy_from_slice(&c.to_le_bytes());
            b[0xBC..0xC0].copy_from_slice(&0x1234u32.to_le_bytes());
        }
        if let Some((t, token)) = target {
            b[0x158..0x15C].copy_from_slice(&t.to_le_bytes());
            b[0x15C..0x160].copy_from_slice(&0x5678u32.to_le_bytes());
            b[0x1F8] = token;
        }
        ClientMessage::ClientAuthoritativeDataUpdate { struct_image: b }
    }

    const TRIG: (u32, u8, u16) = (0x992B_B471, 0x1D, 34);
    const TRIG2: (u32, u8, u16) = (0x992B_B471, 0x1D, 35);

    fn trigger(i: &mut ActivityInstance, t: (u32, u8, u16)) {
        i.trigger_reports.push((t, false));
    }

    fn payload(i: &ActivityInstance) -> Option<u8> {
        i.sensor_payload.as_ref().and_then(|p| p.first().copied())
    }

    fn on_trigger(t: (u32, u8, u16)) -> StepWhen {
        StepWhen::OnTrigger { alternatives: vec![], until: None, group: t.0, kind: t.1, index: t.2, timeout: Duration::from_secs(900) }
    }

    #[test]
    fn confirmed_arrival_skips_only_marked_waves_and_serves_the_next_area() {
        let wave = StepWhen::parse("^0x123/29/1>96|900").unwrap();
        let there = StepWhen::OnSlice { slice: 96, timeout: Duration::from_secs(900) };
        let (mut i, now) = hold_fixture(false, &[wave.clone(), wave, there]);
        i.on_client_message(&slice_image(Some(10), Some((96, 2))), now);
        assert!(!i.advance_mission(now), "request alone does not count");
        i.on_client_message(&slice_image(Some(96), None), now);
        assert!(i.advance_mission(now + Duration::from_secs(1)));
        assert_eq!(payload(&i), Some(3));
    }

    /// Knob off: a trigger due mid-load fires at once, as before.
    #[test]
    fn hold_knob_off_leaves_steps_unchanged() {
        let (mut i, now) = hold_fixture(false, &[on_trigger(TRIG)]);
        i.on_client_message(&slice_image(Some(10), Some((96, 2))), now);
        assert_eq!(i.slice_load, None);
        trigger(&mut i, TRIG);
        assert!(i.advance_mission(now + Duration::from_secs(1)));
        assert_eq!(payload(&i), Some(1));
    }

    /// Before the client's first arrival there is no window: the opening steps are never held.
    #[test]
    fn no_window_before_the_first_arrival() {
        let (mut i, now) = instance();
        i.set_pah_region(10, 0, 1);
        i.set_hold_steps_in_slice_load(Some(Duration::from_secs(60)));
        assert_eq!(i.current_slice, None);
        i.on_client_message(&slice_image(None, Some((96, 2))), now);
        assert_eq!(i.pah_region.map(|r| r.0), Some(96), "the target was followed");
        assert_eq!(i.slice_load, None);
    }

    /// A retarget back to the set the client is in closes the window.
    #[test]
    fn a_retarget_to_the_current_set_closes_the_window() {
        let (mut i, now) = hold_fixture(true, &[on_trigger(TRIG)]);
        i.on_client_message(&slice_image(Some(10), Some((96, 2))), now);
        assert_eq!(i.slice_load.map(|(t, _)| t), Some(96));
        i.on_client_message(&slice_image(Some(10), Some((10, 3))), now + Duration::from_secs(1));
        assert_eq!(i.slice_load, None);
        trigger(&mut i, TRIG);
        assert!(i.advance_mission(now + Duration::from_secs(2)), "not held");
        assert_eq!(payload(&i), Some(1));
    }

    /// A trigger step due between the target and the arrival is held, then fires after the arrival.
    #[test]
    fn a_trigger_step_due_mid_load_is_held_until_the_arrival() {
        let (mut i, now) = hold_fixture(true, &[on_trigger(TRIG)]);
        i.on_client_message(&slice_image(Some(10), Some((96, 2))), now);
        assert_eq!(i.slice_load.map(|(t, _)| t), Some(96));
        trigger(&mut i, TRIG);
        assert!(!i.advance_mission(now + Duration::from_secs(1)), "held");
        assert_eq!(i.held_step, Some(1));
        assert!(!i.advance_mission(now + Duration::from_secs(5)), "still held (the report is consumed, the hold remembers it)");
        assert_eq!(payload(&i), Some(0));
        i.on_client_message(&slice_image(Some(96), Some((96, 2))), now + Duration::from_secs(6));
        assert_eq!(i.slice_load, None);
        assert!(i.advance_mission(now + Duration::from_secs(6)), "fires right after the arrival");
        assert_eq!(payload(&i), Some(1));
        assert_eq!(i.held_step, None);
    }

    /// Two held steps fire in their original order, one per advance.
    #[test]
    fn held_steps_keep_their_order() {
        let (mut i, now) = hold_fixture(true, &[on_trigger(TRIG), on_trigger(TRIG2)]);
        i.on_client_message(&slice_image(Some(10), Some((96, 2))), now);
        trigger(&mut i, TRIG2);
        trigger(&mut i, TRIG);
        assert!(!i.advance_mission(now + Duration::from_secs(1)));
        assert!(!i.advance_mission(now + Duration::from_secs(2)));
        i.on_client_message(&slice_image(Some(96), None), now + Duration::from_secs(3));
        assert!(i.advance_mission(now + Duration::from_secs(3)));
        assert_eq!(payload(&i), Some(1), "step 1 first");
        assert!(i.advance_mission(now + Duration::from_secs(3)));
        assert_eq!(payload(&i), Some(2), "then step 2");
    }

    /// No arrival: the cap releases the held step.
    #[test]
    fn the_cap_releases_a_held_step() {
        let (mut i, now) = hold_fixture(true, &[on_trigger(TRIG)]);
        i.on_client_message(&slice_image(Some(10), Some((96, 2))), now);
        trigger(&mut i, TRIG);
        assert!(!i.advance_mission(now + Duration::from_secs(10)));
        assert!(!i.advance_mission(now + Duration::from_secs(59)));
        assert!(i.advance_mission(now + Duration::from_secs(60)), "60 s after the target, no arrival");
        assert_eq!(payload(&i), Some(1));
        assert_eq!(i.slice_load, None);
    }

    /// A new target mid-flight moves the window: the arrival in the first target does not end it.
    #[test]
    fn a_retarget_extends_the_window() {
        let (mut i, now) = hold_fixture(true, &[on_trigger(TRIG)]);
        i.on_client_message(&slice_image(Some(10), Some((96, 2))), now);
        i.on_client_message(&slice_image(Some(10), Some((97, 3))), now + Duration::from_secs(2));
        assert_eq!(i.slice_load.map(|(t, _)| t), Some(97));
        i.on_client_message(&slice_image(Some(96), Some((97, 3))), now + Duration::from_secs(3));
        assert_eq!(i.slice_load.map(|(t, _)| t), Some(97), "96 is not the newest target");
        trigger(&mut i, TRIG);
        assert!(!i.advance_mission(now + Duration::from_secs(4)));
        i.on_client_message(&slice_image(Some(97), None), now + Duration::from_secs(5));
        assert!(i.advance_mission(now + Duration::from_secs(5)));
        assert_eq!(payload(&i), Some(1));
    }

    #[test]
    fn hand_played_outro_uses_current_slice_and_has_a_fallback() {
        let file = include_str!("../../../../fixtures/56578/mission/agr-steps-hand-played.txt");
        let mut lines = file.lines().filter(|l| !l.starts_with('#') && !l.trim().is_empty());
        let request = lines.find(|l| l.contains("agr-hangar-outro.txt")).unwrap();
        let slice = request.split_whitespace().last().unwrap().parse::<u32>().unwrap();
        let register = lines.next().unwrap();
        assert!(register.ends_with("agr-outro105-register.draft.txt"));
        let when = StepWhen::parse(register.split_whitespace().nth(1).unwrap()).unwrap();
        let StepWhen::OnSlice { slice: target, timeout } = when else {
            panic!("outro registration must wait for arrival");
        };
        assert_eq!(target, slice);
        let (mut i, now) = hold_fixture(false, &[when.clone()]);
        i.on_client_message(&slice_image(None, Some((slice, 2))), now);
        assert!(!i.advance_mission(now + Duration::from_secs(1)));
        i.on_client_message(&slice_image(Some(slice), None), now + Duration::from_secs(2));
        assert!(i.advance_mission(now + Duration::from_secs(2)));
        let (mut i, now) = hold_fixture(false, &[when]);
        assert!(!i.advance_mission(now + timeout - Duration::from_millis(1)));
        assert!(i.advance_mission(now + timeout));
    }

    /// The first film of A Guardian Rises waits for the player: on arrival the client empties the films' player records, and
    /// a film that began before that has no Ghost. A report from before the step before doesn't count.
    #[test]
    fn the_first_film_waits_until_the_client_reports_from_the_world() {
        let file = include_str!("../../../../fixtures/56578/mission/agr-steps-hand-played.txt");
        let mut lines = file.lines().filter(|l| !l.starts_with('#') && !l.trim().is_empty());
        assert!(lines.next().unwrap().ends_with("agr-step0-idle.txt"), "no film in the first list");
        let film = lines.next().unwrap();
        assert!(film.ends_with("sensor-clients-act_cosmo_m0_highway-r113-cine.txt"));
        let when = StepWhen::parse(film.split_whitespace().nth(1).unwrap()).unwrap();
        let StepWhen::OnReport { timeout } = when else { panic!("the film must wait for the player") };
        let sec = Duration::from_secs;
        let (mut i, now) = hold_fixture(false, &[StepWhen::At(sec(5)), when.clone()]);
        i.on_sense_payload(now + sec(1));
        assert!(i.advance_mission(now + sec(5)));
        assert!(!i.advance_mission(now + sec(6)), "that report was an older one");
        i.on_sense_payload(now + sec(7));
        assert!(i.advance_mission(now + sec(7)));
        let (mut i, now) = hold_fixture(false, &[when]);
        assert!(!i.advance_mission(now + timeout - Duration::from_millis(1)));
        assert!(i.advance_mission(now + timeout), "a client that never reports sees the film all the same");
    }

    /// A trigger the client missed holds nothing once it reports one further on, and neither is lost for its own step.
    #[test]
    fn a_trigger_is_passed_once_a_later_one_is_reported() {
        let (mut i, now) = hold_fixture(false, &[on_trigger(TRIG), StepWhen::AfterPrevious(Duration::from_secs(3)), on_trigger(TRIG2)]);
        i.on_client_message(&slice_image(Some(24), None), now);
        let at = |s| now + Duration::from_secs(s);
        assert!(!i.advance_mission(at(1)));
        i.trigger_reports.push((TRIG2, false));
        assert!(i.advance_mission(at(1)), "the later trigger stands for the missed one");
        assert!(!i.advance_mission(at(2)), "the pause between them stays");
        assert!(i.advance_mission(at(4)));
        assert!(i.advance_mission(at(4)), "and the later trigger's own step still has its report");
        assert!(!i.advance_mission(at(5)));
    }

    /// Exercise the hand-played schedule itself, including the alternate garage and
    /// hangar volumes. Events are synthetic and use the host's actual step evaluator.
    #[test]
    fn hand_played_story_reaches_results_without_deadline_fallbacks() {
        use crate::sense::{SenseUpdate, SquadCount};
        let file = include_str!("../../../../fixtures/56578/mission/agr-steps-hand-played.txt");
        let route: Vec<_> = file.lines().filter(|l| l.starts_with("164 ")).map(|l| {
            let fields: Vec<_> = l.split_whitespace().collect();
            (StepWhen::parse(fields[1]).unwrap(), fields[3])
        }).collect();
        let whens: Vec<_> = route.iter().skip(1).map(|(w, _)| w.clone()).collect();
        let (mut i, mut now) = hold_fixture(false, &whens);
        for (pos, (when, name)) in route.iter().enumerate().skip(1) {
            let sec = Duration::from_secs;
            match when {
                StepWhen::At(_) => panic!("unexpected absolute step {name}"),
                StepWhen::AfterPrevious(d) | StepWhen::IfWaiting(d) => now += *d,
                StepWhen::OnReport { .. } => {
                    now += sec(1);
                    i.on_sense_payload(now);
                }
                StepWhen::OnSlice { slice, .. } => {
                    now += sec(1);
                    i.on_client_message(&slice_image(Some(*slice), None), now);
                }
                StepWhen::OnIncident { incidents, .. } => {
                    now += sec(3);
                    i.incidents.push((incidents[0], now));
                }
                StepWhen::OnTrigger { group, kind, index, alternatives, .. } => {
                    now += sec(1);
                    let trigger = alternatives.first().copied().unwrap_or((*group, *kind, *index));
                    i.trigger_reports.push((trigger, false));
                }
                StepWhen::OnMembers { group, members, minimum } => {
                    now += *minimum;
                    assert!(!i.advance_mission(now), "no completion without the pilot");
                    for &(index, cookie, atoms, drop) in members {
                        i.member_progress.insert((*group, index), MemberProgress {
                            epoch: i.squad_epoch(), cookie, pc: atoms, drop, dropping: false,
                        });
                    }
                }
                StepWhen::OnSquadsSeen { group, cohort, minimum } => {
                    now += *minimum + sec(60);
                    for &index in cohort {
                        assert!(!i.advance_mission(now), "missing reinforcements cannot be withdrawn");
                        i.on_sense_update(SenseUpdate { epoch: i.squad_epoch(), generation: 1,
                            counts: vec![SquadCount { group: *group, kind: 1, index, live: 1 }],
                            squads: vec![], player_rows: vec![], rows: vec![], tallies: vec![] });
                        i.set_sense_ready(true);
                    }
                }
                StepWhen::OnSquadsCleared { group, cohort, .. } => {
                    for live in [1, 0] {
                        let counts = cohort.iter().map(|&index| SquadCount { group: *group, kind: 1, index, live }).collect();
                        i.on_sense_update(SenseUpdate { epoch: i.squad_epoch(), generation: 1, counts,
                            squads: vec![], player_rows: vec![], rows: vec![], tallies: vec![] });
                        i.set_sense_ready(true);
                        if live > 0 {
                            assert!(!i.advance_mission(now), "cannot skip the last fight");
                        }
                    }
                }
            }
            assert!(i.advance_mission(now), "stalled before {name}");
            assert_eq!(i.mission_step, Some(pos), "unexpected jump at {name}");
        }
        assert_eq!(route.last().unwrap().1, "agr-postgame-phase7.draft.txt");
        assert!(!i.advance_mission(now + Duration::from_secs(600)));
    }

    #[test]
    fn a_despawned_skiff_finishes_only_its_own_departure() {
        use crate::sense::{SenseUpdate, SquadCount};
        let group = 0x9243_dffb;
        for (order, accepted) in [("5/2/3/0", true), ("7/2/3/0", false), ("5/1/4/1", false)] {
            let step = StepWhen::parse(&format!("&0x9243dffb:{order}|0")).unwrap();
            let (mut i, now) = hold_fixture(false, &[step]);
            i.set_sense_ready(true);
            for live in [0, 1, 0] {
                i.on_sense_update(SenseUpdate { epoch: i.squad_epoch(), generation: 1,
                    counts: vec![SquadCount { group, kind: 1, index: 4, live }],
                    squads: vec![], player_rows: vec![], rows: vec![], tallies: vec![] });
                if live == 1 { assert!(!i.advance_mission(now)); }
            }
            assert_eq!(i.advance_mission(now), accepted);
        }
    }

    #[test]
    fn a_pilot_must_finish_its_current_orders_and_release_the_load() {
        let step = StepWhen::parse("&0x9243dffb:5/1/4/1|2").unwrap();
        let (mut i, now) = hold_fixture(false, &[step]);
        let epoch = i.squad_epoch();
        for (cookie, pc, drop, busy, failed, done) in [
            (2,4,1,0,0,false), (1,3,1,0,0,false), (1,4,0,0,0,false),
            (1,4,1,1,0,false), (1,4,1,0,1,false), (1,4,1,0,0,true),
        ] {
            let mut image = vec![0; 72];
            image[0] = 1;
            image[12] = pc;
            image[16] = cookie;
            image[48] = drop;
            image[52] = busy;
            image[68] = failed;
            let row = crate::sense::RowStateSense { group: 0x9243_dffb, kind: 2, index: 5, image };
            i.on_sense_update(crate::sense::SenseUpdate { epoch, generation: 1, counts: vec![], squads: vec![],
                player_rows: vec![], rows: vec![row], tallies: vec![] });
            assert_eq!(i.advance_mission(now + Duration::from_secs(600)), done);
        }
    }

    #[test]
    fn either_room_volume_can_recover_a_missed_waypoint() {
        let step = StepWhen::parse("^1/29/40,2/29/16,2/29/17|120").unwrap();
        assert!(StepWhen::parse("^1/29/40,2/29|120").is_none());
        for key in [(1, 29, 40), (2, 29, 16), (2, 29, 17)] {
            let (mut i, now) = hold_fixture(false, &[step.clone(), step.clone()]);
            i.trigger_reports.push(((2, 29, 15), false));
            assert!(!i.advance_mission(now));
            i.trigger_reports.push((key, false));
            assert!(i.advance_mission(now));
            assert!(!i.advance_mission(now));
        }
    }

    /// `~N`: words for a player who dawdles are said once, and not to one who has gone on.
    #[test]
    fn a_step_for_a_dawdling_player_is_left_out_once_they_went_on() {
        let line = StepWhen::parse("~27.4").unwrap();
        assert_eq!(line, StepWhen::IfWaiting(Duration::from_secs_f32(27.4)));
        let steps = |i: &ActivityInstance| i.mission_step;
        let (mut i, now) = hold_fixture(false, &[line.clone(), on_trigger(TRIG)]);
        assert!(!i.advance_mission(now + Duration::from_secs(27)));
        assert!(i.advance_mission(now + Duration::from_secs(28)));
        assert_eq!(steps(&i), Some(1), "the line");
        let (mut i, now) = hold_fixture(false, &[line, on_trigger(TRIG)]);
        i.trigger_reports.push((TRIG, false));
        assert!(i.advance_mission(now + Duration::from_secs(10)));
        assert_eq!(steps(&i), Some(2), "the trigger's step, without the line");
        assert!(!i.advance_mission(now + Duration::from_secs(40)), "nor afterwards");
    }

    /// A player who reaches the next area without the trigger before its border being reported does not wait for its time limit;
    /// an area that only a later trigger leads to says nothing about this one.
    #[test]
    fn a_trigger_is_passed_once_the_client_is_in_the_area_behind_it() {
        let there = StepWhen::OnSlice { slice: 24, timeout: Duration::from_secs(900) };
        let (mut i, now) = hold_fixture(false, &[on_trigger(TRIG), there.clone()]);
        assert!(!i.advance_mission(now + Duration::from_secs(1)), "still outside");
        i.on_client_message(&slice_image(Some(24), None), now + Duration::from_secs(2));
        assert!(i.advance_mission(now + Duration::from_secs(2)));
        let (mut i, now) = hold_fixture(false, &[on_trigger(TRIG), on_trigger(TRIG2), there]);
        i.on_client_message(&slice_image(Some(24), None), now);
        assert!(!i.advance_mission(now + Duration::from_secs(2)));
    }

    /// A `%S` step for the set being arrived at fires on the arrival; it is not held.
    #[test]
    fn a_slice_step_fires_on_its_arrival_and_is_not_held() {
        let (mut i, now) = hold_fixture(true, &[StepWhen::OnSlice { slice: 96, timeout: Duration::from_secs(900) }]);
        i.on_client_message(&slice_image(Some(10), Some((96, 2))), now);
        assert!(!i.advance_mission(now + Duration::from_secs(1)), "not there yet");
        assert_eq!(i.held_step, None);
        i.on_client_message(&slice_image(Some(96), Some((96, 2))), now + Duration::from_secs(2));
        assert!(i.advance_mission(now + Duration::from_secs(2)));
        assert_eq!(payload(&i), Some(1));
    }

    /// A step with a region is the host teleport itself and is never held.
    #[test]
    fn a_teleport_step_is_never_held() {
        let (mut i, now) = hold_fixture(true, &[StepWhen::At(Duration::ZERO)]);
        i.mission_steps.get_mut(&i.activity_index).unwrap()[1].region = Some(112);
        i.on_client_message(&slice_image(Some(10), Some((96, 2))), now);
        assert!(i.advance_mission(now + Duration::from_secs(1)));
        assert_eq!(i.held_step, None);
    }

    /// Run fg2 (6 November): a script phase in the start slice set, while the client still loads
    /// it, is no teleport (one de-instantiated the initial slice set and the load never ended);
    /// another region is, and so is the start region once the client has reported a slice set.
    #[test]
    fn a_script_phase_in_the_loading_start_slice_set_sends_no_teleport() {
        let (mut i, now) = instance();
        i.set_pah_region(25, 0, 1);
        i.set_start_region(25);
        i.on_client_message(&join_request([0; 4]), now);
        let _ = i.membership_due(now);
        i.script_teleport(25, now);
        assert_eq!(i.slice_request, None, "no request while the client loads 25");
        assert_eq!(i.pah_region(), Some((25, 0, 1)), "the token does not move");
        i.script_teleport(26, now);
        assert_eq!(i.slice_request.map(|(s, r, _)| (s, r)), Some((1, 26)), "another region moves the client");
        assert_eq!(i.pah_region(), Some((26, 0, 2)));
        let mut image = vec![0; 0xC0];
        image[0xB8..0xBC].copy_from_slice(&26u32.to_le_bytes());
        image[0xBC..0xC0].copy_from_slice(&0x1AD5_E415u32.to_le_bytes());
        i.track_current_slice(&image);
        i.slice_request = None;
        i.script_teleport(25, now);
        assert_eq!(i.slice_request.map(|(s, r, _)| (s, r)), Some((1, 25)), "back to 25 once the client is in 26");
    }

    /// ⭐⭐ A state refresh must not re-grant indices the client already holds: its apply ORs the
    /// mask into the free-slot pool, so a re-grant frees live slots and the next allocation reuses
    /// them (teardown crash at `0xBC09AE`, run 2026-10-14-slots).
    #[test]
    fn a_state_refresh_re_grants_no_entity_indices() {
        let (mut i, now) = instance();
        i.on_client_message(&join_request([0; 4]), now);
        assert_eq!(i.entities().granted().count(), 12_288);
        let out = i.on_client_message(&ClientMessage::from_struct_image(17, &[0u8; 8]).unwrap(), now);
        let AhMessage::EntitySlotsAllocated(m) = &out[0].message else { panic!() };
        assert_eq!(m.count(), 0, "the refresh carries an empty mask");
        assert_eq!(m.to_struct_bytes().len(), 0x600, "but still a full 0x600 struct");
        assert_eq!(i.entities().granted().count(), 12_288, "and the ledger is unchanged");
    }

    /// ⭐ The named regression from `protocol.rs`, at the level that would actually have committed
    /// the mistake: a stub that "acks" the lease.
    #[test]
    fn a_keepalive_produces_no_reply_at_all() {
        let (mut i, now) = instance();
        let out = i.on_client_message(&ClientMessage::Keepalive, now);
        assert!(out.is_empty(), "udt 16 has no client handler - the reply is not evicting");
        assert_eq!(i.keepalives, 1);
        // Positive control on the same call shape: a join *does* produce output.
        assert!(!i.on_client_message(&join_request([0; 4]), now).is_empty());
    }

    #[test]
    fn the_lease_lapses_after_five_intervals_of_silence_and_only_reports_once() {
        let (mut i, now) = instance();
        i.on_client_message(&join_request([0; 4]), now);
        let interval = Duration::from_millis(u64::from(JoinResult::DEFAULT_KEEPALIVE_MS));
        assert_eq!(i.tick(now + interval * 4), None, "still inside the lease");
        assert_eq!(i.tick(now + interval * 5), Some(EvictionReason::InactivityTimeout));
        assert_eq!(i.tick(now + interval * 50), None, "an eviction is reported once");
        assert!(matches!(i.state(), InstanceState::Evicted { .. }));
    }

    #[test]
    fn a_keepalive_renews_the_lease() {
        let (mut i, now) = instance();
        i.on_client_message(&join_request([0; 4]), now);
        let interval = Duration::from_millis(u64::from(JoinResult::DEFAULT_KEEPALIVE_MS));
        i.on_client_message(&ClientMessage::Keepalive, now + interval * 4);
        assert_eq!(i.tick(now + interval * 8), None);
        assert_eq!(i.tick(now + interval * 9), Some(EvictionReason::InactivityTimeout));
    }

    #[test]
    fn an_unconnected_instance_is_never_evicted_for_silence() {
        let now = Instant::now();
        let mut i = ActivityInstance::new(1, "s", now);
        assert_eq!(i.tick(now + Duration::from_secs(3600)), None);
        assert_eq!(i.state(), InstanceState::Allocated);
    }

    #[test]
    fn the_replication_epoch_is_a_u8_and_the_push_is_two_bytes() {
        let (mut i, _) = instance();
        let p = i.advance_replication_epoch(false);
        assert_eq!(i.replication_epoch(), 1);
        assert_eq!(p.message.try_struct_bytes().unwrap(), vec![1, 0]);
        for _ in 0..255 {
            i.advance_replication_epoch(false);
        }
        assert_eq!(i.replication_epoch(), 0, "a u8 wraps; it is not widened");
    }

    #[test]
    fn a_connectivity_failure_evicts_with_the_clients_own_reason_name() {
        let (mut i, now) = instance();
        i.on_client_message(&join_request([0; 4]), now);
        i.on_client_message(
            &ClientMessage::from_struct_image(35, &[0u8; 8]).unwrap(),
            now,
        );
        assert_eq!(
            i.state(),
            InstanceState::Evicted { reason: EvictionReason::ConnectivityFailure }
        );
    }

    /// The heartbeat keeps the client under its 5 s drought line (run sense126: 71 drought reports
    /// and random "Contacting Destiny Servers" at the old 5,125 ms).
    #[test]
    fn the_heartbeat_keeps_the_client_under_its_drought_line() {
        // The worst gap is a heartbeat plus one listener poll (a quarter of it).
        let worst = ActivityInstance::HOST_HEARTBEAT_MS + ActivityInstance::HOST_HEARTBEAT_MS / 4;
        assert!(worst * 2 <= CLIENT_DROUGHT_WARN_MS, "worst gap {worst} ms is not half the 5 s drought line");
        assert!(CLIENT_DROUGHT_WARN_MS < HOST_SILENCE_LIMIT_MS);
    }

    #[test]
    fn a_fireteam_bots_line_waits_for_a_joined_connection() {
        let now = Instant::now();
        let (groups, host) = (crate::group::InstanceGroups::shared(), 0xD1A0_0000_0000_0B07u64);
        let dir = std::env::temp_dir().join(format!("d1ah-bots-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("ah-control.txt");
        std::fs::write(&control, "fireteam-bots 3\n").unwrap();
        let mut i = ActivityInstance::new(host, "d1ah-pvp", now);
        i.set_control_file(control.clone());
        i.set_group(crate::group::GroupLink::new(groups.clone(), 0));
        i.poll_control();
        assert!(control.exists(), "not joined: left for one that is");
        let mut link = crate::group::GroupLink::new(groups, 1);
        let mut join = vec![0u8; 0x100];
        join[8..16].copy_from_slice(&host.to_le_bytes());
        link.join(host, &join).unwrap();
        i.set_group(link);
        i.poll_control();
        assert!(!control.exists(), "a joined connection takes it");
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// A `clients` control line is built off the tick (run sense98: a 30-state list built on it
    /// held the host for 32 s and the client dropped it). The tick that reads the line returns at
    /// once; a later tick serves the frame when the build is done.
    #[test]
    fn a_clients_control_line_is_built_off_the_tick() {
        let (mut i, _) = instance();
        let dir = std::env::temp_dir().join(format!("d1ah-control-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("ah-control.txt");
        std::fs::write(&control, "clients 0x4786c0e0 F:/list.txt\n").unwrap();
        let (go, wait) = std::sync::mpsc::channel::<()>();
        let wait = std::sync::Mutex::new(wait);
        i.set_control_file(control.clone());
        i.set_control_builder(ControlBuilder(std::sync::Arc::new(move |group, path, _team, _| {
            wait.lock().unwrap().recv().unwrap();   // a slow encoder
            Ok(vec![(group & 0xFF) as u8, path.len() as u8])
        })));
        i.poll_control();
        assert!(!control.exists(), "the control file is consumed");
        assert!(i.sensor_payload.is_none(), "nothing is served before the build finishes");
        i.poll_control();
        assert!(i.sensor_payload.is_none());
        let log = dir.join("host.log");
        let subscriber = tracing_subscriber::fmt().with_ansi(false)
            .with_writer(std::fs::File::create(&log).unwrap()).finish();
        tracing::subscriber::with_default(subscriber, || {
            go.send(()).unwrap();
            let deadline = Instant::now() + std::time::Duration::from_secs(5);
            while i.sensor_payload.is_none() && Instant::now() < deadline {
                std::thread::sleep(std::time::Duration::from_millis(5));
                i.poll_control();
            }
        });
        assert!(std::fs::read_to_string(log).unwrap().contains("control: sensor clients F:/list.txt (2 bytes)"));
        assert_eq!(i.sensor_payload.as_deref(), Some(&[0xE0, 11][..]));
        assert!(i.control_builds.is_empty());
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// `clients@<n>` reaches only connection n: another connection leaves the file whole, the named one builds.
    #[test]
    fn a_clients_line_with_a_selector_reaches_only_that_connection() {
        let dir = std::env::temp_dir().join(format!("d1ah-control-sel-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("ah-control.txt");
        let builder = || ControlBuilder(std::sync::Arc::new(|group, _, _, _| Ok(vec![(group & 0xFF) as u8])));
        let (mut a, _) = instance();
        let (mut b, _) = instance();
        for (i, n) in [(&mut a, 7u64), (&mut b, 8)] {
            i.set_control_file(control.clone());
            i.set_control_builder(builder());
            i.set_conn_id(n);
        }
        std::fs::write(&control, "clients@8 0x4786c0e0 F:/list.txt\n").unwrap();
        a.poll_control();
        assert!(control.exists(), "connection 7 leaves connection 8's line in the file");
        assert!(a.control_builds.is_empty());
        b.poll_control();
        assert!(!control.exists());
        assert_eq!(b.control_builds.len(), 1, "connection 8 builds it");
        // A line without a selector is still taken by whichever polls first.
        std::fs::write(&control, "clients 0x4786c0e0 F:/list.txt\n").unwrap();
        a.poll_control();
        assert_eq!(a.control_builds.len(), 1);
        // An old line for a connection that has gone is taken and dropped, not kept for ever.
        std::fs::write(&control, "clients@99 0x4786c0e0 F:/list.txt\n").unwrap();
        let old = std::time::SystemTime::now() - CLIENTS_LINE_WAIT * 2;
        std::fs::File::options().write(true).open(&control).unwrap().set_modified(old).unwrap();
        let builds = a.control_builds.len(); // the earlier build may finish (and leave) meanwhile
        a.poll_control();
        assert!(!control.exists());
        assert!(a.control_builds.len() <= builds, "the old line is dropped, not built");
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// A `clients` path with a blank in it (a release folder on a drive without 8.3 names) reaches the builder whole.
    #[test]
    fn a_clients_control_line_keeps_a_path_with_blanks() {
        let (mut i, _) = instance();
        let dir = std::env::temp_dir().join(format!("d1ah-control-blank-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("ah-control.txt");
        std::fs::write(&control, "clients 0x4786c0e0 C:/Some Folder/D1 tester/list.txt  
").unwrap();
        let (tx, rx) = std::sync::mpsc::channel::<String>();
        let tx = std::sync::Mutex::new(tx);
        i.set_control_file(control.clone());
        i.set_control_builder(ControlBuilder(std::sync::Arc::new(move |_, path, _, _| {
            tx.lock().unwrap().send(path.to_string()).unwrap();
            Ok(vec![1])
        })));
        i.poll_control();
        let got = rx.recv_timeout(std::time::Duration::from_secs(5)).expect("the line was taken");
        assert_eq!(got, "C:/Some Folder/D1 tester/list.txt");
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn only_fresh_sandbox_lines_wait_for_the_missions_instance() {
        let file = std::env::temp_dir().join(format!("d1ah-sandbox-wait-{}.txt", std::process::id()));
        for (text, waits) in [("sandbox list\n", true), ("sandbox list\nincident 1 aa\n", false), ("", false)] {
            std::fs::write(&file, text).unwrap();
            assert_eq!(only_fresh_sandbox_lines(&file), waits, "{text:?}");
        }
        std::fs::write(&file, "sandbox list\n").unwrap();
        let old = std::time::SystemTime::now() - SANDBOX_LINE_WAIT * 2;
        std::fs::File::options().write(true).open(&file).unwrap().set_modified(old).unwrap();
        assert!(!only_fresh_sandbox_lines(&file), "an old line is taken, not kept for a later mission");
        let _ = std::fs::remove_file(&file);
    }

    /// The control file is taken by rename: a line written after the take is read by the next poll,
    /// not lost, and no `.taken` file is left behind.
    #[test]
    fn a_control_line_written_after_the_take_is_not_lost() {
        let (mut i, _) = instance();
        let dir = std::env::temp_dir().join(format!("d1ah-control-take-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("ah-control.txt");
        i.set_control_file(control.clone());
        std::fs::write(&control, "incident 1 aa\n").unwrap();
        i.poll_control();
        assert!(!control.exists() && !dir.join("ah-control.txt.taken").exists());
        std::fs::write(&control, "incident 2 bb\n").unwrap();
        i.poll_control();
        assert_eq!(i.pending_incidents, vec![(1, vec![0xAA]), (2, vec![0xBB])]);
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// `incident_due` runs after every frame; it must not touch the control file more than once per
    /// CONTROL_POLL_EVERY, and must pick it up once that has passed.
    #[test]
    fn incident_due_probes_the_control_file_at_most_every_quarter_second() {
        let (mut i, _) = instance();
        let dir = std::env::temp_dir().join(format!("d1ah-control-rate-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("ah-control.txt");
        i.set_control_file(control.clone());
        let _ = i.incident_due(); // first probe: nothing there
        std::fs::write(&control, "incident 3 cc\n").unwrap();
        let _ = i.incident_due();
        assert!(control.exists(), "probed again inside the interval");
        std::thread::sleep(CONTROL_POLL_EVERY + Duration::from_millis(50));
        let _ = i.incident_due();
        assert!(!control.exists(), "taken once the interval passed");
        assert_eq!(i.pending_incidents, vec![(3, vec![0xCC])]);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn the_lab_start_file_names_a_mission_and_its_step() {
        assert_eq!(parse_lab_start("304 180 0 16\n"), Some(LabStart { from: 304, index: 180, at: Some((0, 16)) }));
        assert_eq!(parse_lab_start("304 180"), Some(LabStart { from: 304, index: 180, at: None }));
        for bad in ["", "304", "304 180 1", "304 x", "99999 1"] {
            assert_eq!(parse_lab_start(bad), None, "{bad}");
        }
    }

    /// `D1_SANDBOX` off (the default): a `sandbox` line is consumed and ignored with one warning; the lines
    /// after it still run, and nothing reaches a script bridge.
    #[test]
    fn a_sandbox_line_is_ignored_with_the_knob_off() {
        assert!(!crate::script_bridge::sandbox_knob(), "the test needs D1_SANDBOX unset");
        let (mut i, _) = instance();
        let dir = std::env::temp_dir().join(format!("d1ah-control-sandbox-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("ah-control.txt");
        i.set_control_file(control.clone());
        std::fs::write(&control, "sandbox phase 2\nsandbox place sq_a 3\nincident 3 cc\nsandbox\n").unwrap();
        i.poll_control();
        assert!(!control.exists());
        assert!(i.sandbox_warned, "said once");
        assert_eq!(i.pending_incidents, vec![(3, vec![0xCC])], "the other lines still run");
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// More `clients` lines than MAX_CONTROL_BUILDS start no more threads.
    #[test]
    fn clients_control_builds_are_capped() {
        let (mut i, _) = instance();
        let dir = std::env::temp_dir().join(format!("d1ah-control-cap-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("ah-control.txt");
        let lines: String = (0..MAX_CONTROL_BUILDS + 3).map(|n| format!("clients 0x1 F:/l{n}.txt\n")).collect();
        std::fs::write(&control, lines).unwrap();
        let (go, wait) = std::sync::mpsc::channel::<()>();
        let wait = std::sync::Mutex::new(wait);
        i.set_control_file(control);
        i.set_control_builder(ControlBuilder(std::sync::Arc::new(move |_, _, _, _| {
            let _ = wait.lock().unwrap().recv();
            Ok(vec![1])
        })));
        i.poll_control();
        assert_eq!(i.control_builds.len(), MAX_CONTROL_BUILDS);
        drop(go); // let the stuck builds end
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// A `clients` build that finishes after a mission step installed its frame is stale and is
    /// not served (run sense102: the garage list replaced the Divide's step and its squads never
    /// came).
    #[test]
    fn a_control_frame_finished_after_a_mission_step_is_not_served() {
        let (mut i, _) = instance();
        let dir = std::env::temp_dir().join(format!("d1ah-control-stale-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("ah-control.txt");
        std::fs::write(&control, "clients 0x4786c0e0 F:/list.txt
").unwrap();
        let (go, wait) = std::sync::mpsc::channel::<()>();
        let wait = std::sync::Mutex::new(wait);
        i.set_control_file(control.clone());
        i.set_control_builder(ControlBuilder(std::sync::Arc::new(move |_, _, _, _| {
            wait.lock().unwrap().recv().unwrap();
            Ok(vec![9])
        })));
        i.poll_control();
        i.sensor_payload = Some(vec![7]);   // a mission step's frame, installed meanwhile
        i.frames_installed += 1;
        go.send(()).unwrap();
        let deadline = Instant::now() + std::time::Duration::from_secs(5);
        while !i.control_builds.is_empty() && Instant::now() < deadline {
            std::thread::sleep(std::time::Duration::from_millis(5));
            i.poll_control();
        }
        assert!(i.control_builds.is_empty());
        assert_eq!(i.sensor_payload.as_deref(), Some(&[7u8][..]), "the step's frame stays");
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// The live framing (D1_AH_SENSOR_STAMP): a 10 Hz tick from the first frame, init on every
    /// snapshot, a stamp-only heartbeat after 3 s of silence, and a frame that cannot be stamped
    /// left as built with a 3 s backoff. The stamp offset comes from a stub, so no eboot is needed.
    #[test]
    fn stamp_mode_frames_udt5_like_the_live_host() {
        let read = |f: &[u8], off: usize, n: usize| -> u64 {
            (0..n).fold(0, |v, i| {
                (v << 1) | u64::from((f[(off + i) >> 3] >> (7 - ((off + i) & 7))) & 1)
            })
        };
        let at9 = |_: &[u8]| Ok::<_, String>(9);
        let ms = Duration::from_millis;
        let t0 = Instant::now();
        let mut s = SensorStamp::new();
        let frame = d1_oracle::sensor::heartbeat_frame(0, 0);
        assert!(
            s.heartbeat_due(0, t0).is_none(),
            "no heartbeat before the first frame"
        );

        let mut first = frame.clone();
        s.stamp(&mut first, t0, at9).unwrap();
        assert_eq!(
            (read(&first, 9, 32), read(&first, 41, 1)),
            (0, 1),
            "tick 0, init"
        );
        let mut later = frame.clone();
        s.stamp(&mut later, t0 + ms(4250), at9).unwrap();
        assert_eq!(
            (read(&later, 9, 32), read(&later, 41, 1)),
            (42, 1),
            "every snapshot: init"
        );
        assert_eq!(
            read(&later, 0, 9),
            0,
            "gen and the authority flag untouched"
        );

        assert!(
            s.heartbeat_due(0, t0 + ms(7000)).is_none(),
            "2.75 s of silence"
        );
        let hb = s
            .heartbeat_due(0, t0 + ms(7300))
            .expect("3.05 s of silence");
        assert_eq!(
            hb,
            d1_oracle::sensor::heartbeat_frame(0, 73),
            "init 0, no entry"
        );
        assert!(
            s.heartbeat_due(0, t0 + ms(8000)).is_none(),
            "paced from the last"
        );
        let mut world = frame.clone();
        s.stamp(&mut world, t0 + ms(20_000), at9).unwrap();
        assert_eq!(
            read(&world, 9, 32),
            200,
            "the clock runs on across world installs"
        );
        s.set_event(true);
        assert!(s.heartbeat_due(0, t0 + ms(20_900)).is_none() && s.heartbeat_due(0, t0 + ms(21_000)).is_some(), "each second of an event");
        s.set_event(false);
        assert!(s.heartbeat_due(0, t0 + ms(23_900)).is_none() && s.heartbeat_due(0, t0 + ms(24_000)).is_some());

        let mut broken = frame.clone();
        let mut fresh = SensorStamp::new();
        assert!(!fresh.backing_off(t0));
        assert!(fresh
            .stamp(&mut broken, t0, |_| Err("not measured".into()))
            .is_err());
        assert_eq!(broken, frame, "an unstampable frame is left as built");
        assert!(
            fresh.heartbeat_due(0, t0 + ms(5000)).is_none(),
            "nothing was sent"
        );
        assert!(fresh.backing_off(t0 + ms(2900)) && !fresh.backing_off(t0 + ms(3000)));
        let mut bad_bit = frame.clone();
        assert!(
            fresh
                .stamp(&mut bad_bit, t0 + ms(3000), |_| Ok(40))
                .is_err(),
            "past the frame"
        );
        assert_eq!(bad_bit, frame);
    }

    /// ⭐ D1_AH_SCRIPTS_INTERACTABLE: an incident-3569 report on a public instance goes to the
    /// mission bridge its join named (through the process-wide link); an unknown mission host's is
    /// dropped. Synthetic ids.
    #[test]
    fn a_public_instances_interaction_is_delivered_to_the_mission_bridge() {
        use crate::public_registry::PublicRegistry;
        use std::collections::HashMap;
        use std::sync::{Arc, Mutex};
        const MISSION: u64 = 0xD1A0_0000_0000_7E91;
        let report = |hash: u32| {
            let mut body = vec![0u8; 64];
            for i in 0..32 {
                if (hash >> (31 - i)) & 1 == 1 {
                    body[(303 + i) / 8] |= 0x80 >> ((303 + i) % 8);
                }
            }
            ClientMessage::Other { user_defined_type: 18, struct_image: incident_image(INCIDENT_INTERACTION, &body) }
        };
        let public_instance = |mission_host: u64| {
            let (mut i, now) = instance();
            i.set_public_host(crate::public_host::PublicHost::new(
                Arc::new(HashMap::new()),
                Arc::new(Mutex::new(PublicRegistry::new(1))),
            ));
            i.set_interactable(true);
            let mut img = vec![0u8; 0x100];
            img[0x38] = 3;
            img[crate::public_host::JOIN_MISSION_HOST..crate::public_host::JOIN_MISSION_HOST + 8].copy_from_slice(&mission_host.to_le_bytes());
            i.on_client_message(&ClientMessage::from_struct_image(3, &img).unwrap(), now);
            (i, now)
        };
        // A mission bridge registered under MISSION: a queue stands for it.
        let queue = crate::script_bridge::InteractionQueue::default();
        crate::script_bridge::interaction_links().insert(MISSION, &queue);
        let (mut i, now) = public_instance(MISSION);
        i.on_client_message(&report(0x1357_9BDF), now);
        i.on_client_message(&report(0x811C_9DC5), now);
        let reports: Vec<_> = queue.lock().unwrap().drain(..).collect();
        assert_eq!(reports.len(), 2);
        assert_eq!(reports[0].hash, Some(0x1357_9BDF));
        assert_eq!(reports[1].hash, None);
        assert_eq!(reports[1].at, Some([0.0; 3]));
        // Knob off here: nothing is delivered.
        i.set_interactable(false);
        i.on_client_message(&report(0x2468_ACE0), now);
        assert!(queue.lock().unwrap().is_empty());
        // An unknown mission host: dropped, and logged once.
        let (mut j, now) = public_instance(MISSION + 1);
        j.on_client_message(&report(0x1357_9BDF), now);
        assert!(j.interaction_drop_logged);
        assert!(queue.lock().unwrap().is_empty());
    }

    /// ⭐ D1_AH_SCRIPTS_PUBLIC_INCIDENTS: a public instance's udt 18 with a 3403 trigger goes once,
    /// whole, to the mission bridge its join named; knob off, nothing. Synthetic ids.
    #[test]
    fn a_public_instances_incidents_are_delivered_once_to_the_mission_bridge() {
        use crate::public_registry::PublicRegistry;
        use std::collections::HashMap;
        use std::sync::{Arc, Mutex};
        const MISSION: u64 = 0xD1A0_0000_0000_7EA1; // synthetic id
        let public_instance = |on: bool| {
            let (mut i, now) = instance();
            i.set_public_host(crate::public_host::PublicHost::new(
                Arc::new(HashMap::new()),
                Arc::new(Mutex::new(PublicRegistry::new(1))),
            ));
            i.set_public_incidents(on);
            let mut img = vec![0u8; 0x100];
            img[0x38] = 3;
            img[crate::public_host::JOIN_MISSION_HOST..crate::public_host::JOIN_MISSION_HOST + 8].copy_from_slice(&MISSION.to_le_bytes());
            i.on_client_message(&ClientMessage::from_struct_image(3, &img).unwrap(), now);
            (i, now)
        };
        let queue = crate::script_bridge::IncidentQueue::default();
        crate::script_bridge::interaction_links().insert_incidents(MISSION, &queue);
        let image = incident_image(3403, &[0u8; 64]);
        let msg = ClientMessage::Other { user_defined_type: 18, struct_image: image.clone() };
        let (mut i, now) = public_instance(true);
        i.on_client_message(&msg, now);
        assert_eq!(queue.lock().unwrap().drain(..).map(|(i, _)| i).collect::<Vec<_>>(), vec![image], "once, whole");
        let (mut j, now) = public_instance(false);
        j.on_client_message(&msg, now);
        assert!(queue.lock().unwrap().is_empty(), "knob off: nothing");
    }

    /// `D1_AH_SCRIPTS_PUBLIC_SENSE`: what the game that runs a public area says of its things goes to the mission. Another
    /// member's game may not have them loaded: its word that they are gone does not. Synthetic ids.
    #[test]
    fn only_the_game_that_runs_a_public_area_speaks_for_its_things() {
        use crate::public_host::*;
        use crate::public_registry::PublicRegistry;
        use std::sync::{Arc, Mutex};
        const MISSION: u64 = 0xD1A0_0000_0000_7EA2;
        let queue = crate::script_bridge::SenseQueue::default();
        crate::script_bridge::interaction_links().insert_senses(MISSION, &queue);
        for (guest, told) in [(false, 1), (true, 0)] {
            let (mut i, now) = instance();
            let mut p = PublicHost::new(Arc::default(), Arc::new(Mutex::new(PublicRegistry::new(1))));
            p.set_guest(guest);
            i.set_public_host(p);
            i.public_sense = true;
            let mut img = vec![0u8; 0x100];
            img[JOIN_SESSION_TYPE] = 3;
            img[JOIN_MISSION_HOST..JOIN_MISSION_HOST + 8].copy_from_slice(&MISSION.to_le_bytes());
            i.on_client_message(&ClientMessage::from_struct_image(3, &img).unwrap(), now);
            i.public.as_mut().unwrap().set_guest(guest);
            let rows = vec![crate::sense::RowStateSense { group: 0xD7F6_8DA0, kind: 4, index: 52, image: vec![1, 0, 0, 0, 0] }];
            let counts = vec![crate::sense::SquadCount { group: 0xD7F6_8DA0, kind: 1, index: 0, live: 2 }];
            i.on_sense_update(crate::sense::SenseUpdate { epoch: i.squad_epoch(), generation: 1, counts, squads: vec![], player_rows: vec![], rows, tallies: vec![] });
            let parcel = queue.lock().unwrap().pop_front().expect("the counts go on for every member");
            assert_eq!((parcel.0.len(), parcel.3.len()), (1, told), "guest {guest}");
        }
    }

    /// ⭐ D1_AH_SCRIPTS_INTERACTABLE, through the client's own codec (needs the eboot): a public
    /// instance sends its full list, then what the mission bridge routed to it as an `init = 0`
    /// delta, stamped after the list's stamp. The routes are made directly (the bridge's side is
    /// tested in script_bridge.rs). Synthetic ids and values.
    #[test]
    fn a_public_instance_sends_the_missions_rows_as_a_stamped_delta() {
        if !crate::eboot_or_skip("a_public_instance_sends_the_missions_rows_as_a_stamped_delta") {
            return;
        }
        use crate::public_host::*;
        use crate::public_registry::{InstanceKey, PublicRegistry};
        use crate::rows::{Row, RowKey};
        use std::sync::{Arc, Mutex};
        const MISSION: u64 = 0xD1A0_0000_0000_7F20;
        const GROUP: u32 = 0xD7F6_8DA0;
        let mut text = String::new();
        for n in 0..16 {
            text.push_str(&format!("0xeaaf16e2 0xc {n} 1 0\n"));
        }
        text.push_str("0xd7f68da0 0x3 1 1 0\n");
        let key = InstanceKey::Bubble { destination: crate::open_world::Destination::Earth, region: 56 };
        let list = PublicRegionList::parse(key, "t", &text);
        let codec: Arc<dyn crate::codec::AhWireCodec> = Arc::new(crate::codec::SchemaCodec);
        let frames = PublicHost::build_frames(&[list.clone()], &entry_frame_encoder(codec.clone(), 0));
        let mut p = PublicHost::new(Arc::new(frames), Arc::new(Mutex::new(PublicRegistry::new(1))))
            .with_personal_frames(&[list], personal_frame_encoder(codec, 0));
        p.set_interactable(true);
        let (mut i, now) = instance();
        i.set_public_host(p);
        i.set_sensor_stamp();
        i.set_activity_name("act_cosmo_m1_dome_a");
        let mut img = vec![0u8; 0x100];
        img[JOIN_SESSION_TYPE] = 3;
        img[JOIN_MISSION_HOST..JOIN_MISSION_HOST + 8].copy_from_slice(&MISSION.to_le_bytes());
        img[JOIN_IDENTITY + 0x18..JOIN_IDENTITY + 0x20].copy_from_slice(&0xD100_0000_0000_0201u64.to_le_bytes());
        i.on_client_message(&ClientMessage::from_struct_image(3, &img).unwrap(), now);
        let mut udt21 = vec![0u8; 0x220];
        udt21[0x158..0x15C].copy_from_slice(&56u32.to_le_bytes());
        udt21[0x15C..0x160].copy_from_slice(&0x811C_9DC5u32.to_le_bytes());
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: udt21 }, now);
        // The first heartbeat (the full list waits for it), then the full list.
        let t1 = now + Duration::from_secs(6);
        i.heartbeat_due(t1).expect("heartbeat");
        let full = match i.sensor_due(t1).map(|p| p.message) {
            Some(AhMessage::SensorAuthUpdate { payload }) => payload,
            other => panic!("the full list: {other:?}"),
        };
        let init_of = |f: &[u8]| {
            let bit = crate::codec::SchemaCodec::sensor_stamp_bit(f).unwrap();
            (f[(bit + 32) / 8] >> (7 - (bit + 32) % 8)) & 1
        };
        assert_eq!(init_of(&full), 1);
        // The bridge's routes: a row the list names, and the flag.
        let owner = 0x7F20;
        let objective = Row { has_a: true, has_b: false, a: Some((crate::row_encoders::TAG_OBJECTIVE, vec![0; crate::row_encoders::OBJECTIVE_SIZE])), b: None };
        crate::script_bridge::public_row_links().route_row(MISSION, owner, RowKey { group: GROUP, kind: 3, index: 1 }, &objective);
        crate::script_bridge::public_row_links().route_flags(MISSION, owner, &[0x1234_ABCD]);
        let t2 = t1 + Duration::from_millis(300);
        let delta = match i.sensor_due(t2).map(|p| p.message) {
            Some(AhMessage::SensorAuthUpdate { payload }) => payload,
            other => panic!("the delta: {other:?}"),
        };
        assert_eq!(init_of(&delta), 0, "a delta");
        assert_ne!(delta, full);
        assert!(i.sensor_due(t2 + Duration::from_millis(300)).is_none(), "nothing more is due");
    }

    /// #1226, #1865: a member who gets a public area from another is told first what its squads have lost, through the client's own
    /// codec, and is granted it then; and its reports are read from there on. Needs the eboot. Synthetic ids and values.
    #[test]
    fn an_area_comes_with_what_its_squads_have_lost() {
        if !crate::eboot_or_skip("an_area_comes_with_what_its_squads_have_lost") {
            return;
        }
        use crate::public_host::*;
        use crate::public_registry::{InstanceKey, PublicRegistry};
        use std::sync::{Arc, Mutex};
        let mut text: String = (0..16).map(|n| format!("0xeaaf16e2 0xc {n} 1 0\n")).collect();
        text.push_str("0x12345678 0x1 3 1 1\n");
        let key = InstanceKey::Bubble { destination: crate::open_world::Destination::Earth, region: 56 };
        let list = PublicRegionList::parse(key, "t", &text);
        let codec: Arc<dyn crate::codec::AhWireCodec> = Arc::new(crate::codec::SchemaCodec);
        let frames = PublicHost::build_frames(&[list.clone()], &entry_frame_encoder(codec.clone(), 0));
        let p = PublicHost::new(Arc::new(frames), Arc::new(Mutex::new(PublicRegistry::new(1)))).with_personal_frames(&[list], personal_frame_encoder(codec, 0));
        let (mut i, now) = instance();
        i.set_public_host(p);
        i.set_sensor_stamp();
        i.set_activity_name("act_cosmo_m1_dome_a");
        let mut img = vec![0u8; 0x100];
        img[JOIN_SESSION_TYPE] = 3;
        img[JOIN_MISSION_HOST..JOIN_MISSION_HOST + 8].copy_from_slice(&0xD1A0_0000_0000_7F22u64.to_le_bytes());
        img[JOIN_IDENTITY + 0x18..JOIN_IDENTITY + 0x20].copy_from_slice(&0xD100_0000_0000_0201u64.to_le_bytes());
        i.on_client_message(&ClientMessage::from_struct_image(3, &img).unwrap(), now);
        let mut udt21 = vec![0u8; 0x220];
        udt21[0x158..0x15C].copy_from_slice(&56u32.to_le_bytes());
        udt21[0x15C..0x160].copy_from_slice(&0x811C_9DC5u32.to_le_bytes());
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: udt21 }, now);
        let t1 = now + Duration::from_secs(6);
        i.heartbeat_due(t1).expect("heartbeat");
        let schemas = d1_rsat::schemas().unwrap();
        let next = |i: &mut ActivityInstance| match i.sensor_due(t1).map(|p| p.message) {
            Some(AhMessage::SensorAuthUpdate { payload }) => Some(d1_rsat::sensor::decode_frame(schemas, &payload).unwrap()),
            _ => None,
        };
        assert_eq!(next(&mut i).expect("the full list").entries.len(), 17);
        let (row, b) = test_support::another_ran_a_hurt_squad(i.public.as_mut().unwrap());
        let squads = next(&mut i).expect("what the squads have lost");
        assert!(squads.authority.is_none() && !squads.init, "a delta, before the grant");
        assert_eq!(squads.entries.iter().map(|e| (e.name.hash, e.name.i8, e.name.sub)).collect::<Vec<_>>(), [(row.group, row.kind, row.index)]);
        let entry = &squads.entries[0];
        let body = d1_rsat::sensor::decode_body(schemas, &entry.body, entry.body_bits, Some((crate::row_encoders::TAG_SQUAD, &[])), Some((crate::sense::SQUAD_B_TAG, &[]))).unwrap();
        let (_, fresh, image, _) = body.b.expect("a B part");
        assert!(fresh, "in place of what the client had");
        assert_eq!(image.unwrap(), b);
        assert_eq!(i.take_told(), [(row, b)], "the decoder of its reports is told too");
        assert!(next(&mut i).expect("the grant").authority.is_some());
        assert!(next(&mut i).is_none() && i.take_told().is_empty());
    }

    /// ⭐ D1_AH_SENSOR_REPEAT_S on a public instance (run rst24): the full list re-sent every
    /// period would put the client's rows back to the defaults, so the mission's rows and the flag
    /// are already in each full list (no delta follows it). Needs the eboot. Synthetic ids.
    #[test]
    fn a_public_instance_re_sends_the_missions_rows_after_each_full_list() {
        if !crate::eboot_or_skip("a_public_instance_re_sends_the_missions_rows_after_each_full_list") {
            return;
        }
        use crate::public_host::*;
        use crate::public_registry::{InstanceKey, PublicRegistry};
        use crate::rows::{Row, RowKey};
        use std::sync::{Arc, Mutex};
        const MISSION: u64 = 0xD1A0_0000_0000_7F21;
        const GROUP: u32 = 0xD7F6_8DA0;
        let mut text = String::new();
        for n in 0..16 {
            text.push_str(&format!("0xeaaf16e2 0xc {n} 1 0\n"));
        }
        text.push_str("0xd7f68da0 0x3 1 1 0\n");
        let key = InstanceKey::Bubble { destination: crate::open_world::Destination::Earth, region: 56 };
        let list = PublicRegionList::parse(key, "t", &text);
        let codec: Arc<dyn crate::codec::AhWireCodec> = Arc::new(crate::codec::SchemaCodec);
        let frames = PublicHost::build_frames(&[list.clone()], &entry_frame_encoder(codec.clone(), 0));
        let mut p = PublicHost::new(Arc::new(frames), Arc::new(Mutex::new(PublicRegistry::new(1))))
            .with_personal_frames(&[list], personal_frame_encoder(codec, 0));
        p.set_interactable(true);
        let (mut i, now) = instance();
        i.set_public_host(p);
        i.set_sensor_stamp();
        i.set_sensor_repeat(Duration::from_secs(10));
        i.set_activity_name("act_cosmo_m1_dome_a");
        let mut img = vec![0u8; 0x100];
        img[JOIN_SESSION_TYPE] = 3;
        img[JOIN_MISSION_HOST..JOIN_MISSION_HOST + 8].copy_from_slice(&MISSION.to_le_bytes());
        img[JOIN_IDENTITY + 0x18..JOIN_IDENTITY + 0x20].copy_from_slice(&0xD100_0000_0000_0201u64.to_le_bytes());
        i.on_client_message(&ClientMessage::from_struct_image(3, &img).unwrap(), now);
        let mut udt21 = vec![0u8; 0x220];
        udt21[0x158..0x15C].copy_from_slice(&56u32.to_le_bytes());
        udt21[0x15C..0x160].copy_from_slice(&0x811C_9DC5u32.to_le_bytes());
        i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: udt21 }, now);
        let init_of = |f: &[u8]| {
            let bit = crate::codec::SchemaCodec::sensor_stamp_bit(f).unwrap();
            (f[(bit + 32) / 8] >> (7 - (bit + 32) % 8)) & 1
        };
        let next = |i: &mut ActivityInstance, t: Instant| match i.sensor_due(t).map(|p| p.message) {
            Some(AhMessage::SensorAuthUpdate { payload }) => Some(payload),
            _ => None,
        };
        let t1 = now + Duration::from_secs(6);
        i.heartbeat_due(t1).expect("heartbeat");
        let full = next(&mut i, t1).expect("the full list");
        assert_eq!(init_of(&full), 1);
        // Nothing routed: the poll after the first full list sends nothing (an empty delta never goes).
        assert!(next(&mut i, t1 + Duration::from_millis(100)).is_none());
        let objective = Row { has_a: true, has_b: false, a: Some((crate::row_encoders::TAG_OBJECTIVE, vec![0; crate::row_encoders::OBJECTIVE_SIZE])), b: None };
        let owner = 0x7F21;
        crate::script_bridge::public_row_links().route_row(MISSION, owner, RowKey { group: GROUP, kind: 3, index: 1 }, &objective);
        crate::script_bridge::public_row_links().route_flags(MISSION, owner, &[0x1234_ABCD]);
        let t2 = t1 + Duration::from_millis(300);
        let delta = next(&mut i, t2).expect("the routed delta");
        assert_eq!(init_of(&delta), 0);
        assert!(next(&mut i, t2 + Duration::from_millis(300)).is_none(), "nothing more is due");
        // The repeat: a full list that already carries the rows (public_host tests), so no delta follows it.
        for round in 1..=2u64 {
            let t = t1 + Duration::from_secs(10 * round);
            let full = next(&mut i, t).expect("the repeated full list");
            assert_eq!(init_of(&full), 1);
            assert!(next(&mut i, t + Duration::from_millis(300)).is_none(), "no re-send follows it");
        }
    }

    /// An area the client gave up (udt 32) is granted again shortly after with its next sequence
    /// number, and later lists keep it (Vault of Glass: area 28 stayed silent). Synthetic ids.
    #[test]
    fn a_public_instance_grants_an_area_again_when_the_client_gives_it_up() {
        use crate::public_host::*;
        use crate::public_registry::{InstanceKey, PublicRegistry};
        use std::sync::{Arc, Mutex};
        let key = InstanceKey::Bubble { destination: crate::open_world::Destination::Venus, region: 224 };
        let list = PublicRegionList::parse(key, "t", "0xeaaf16e2 0xc 0 1 0\n");
        let tables: Arc<Mutex<Vec<d1_oracle::sensor::SensorAuthority>>> = Arc::default();
        let t = tables.clone();
        let fail = Arc::new(std::sync::atomic::AtomicBool::new(false));
        let f = fail.clone();
        let encode: PersonalEncoder = Arc::new(move |authority, _| {
            if f.swap(false, std::sync::atomic::Ordering::SeqCst) {
                return Err("synthetic".into());
            }
            t.lock().unwrap().extend(authority);
            Ok(vec![0; 8])
        });
        let frames = std::collections::HashMap::from([(key, Ok(vec![0; 8]))]);
        let (mut i, now) = instance();
        i.set_public_host(PublicHost::new(Arc::new(frames), Arc::new(Mutex::new(PublicRegistry::new(1)))).with_personal_frames(&[list], encode));
        i.set_sensor_stamp();
        i.set_sensor_repeat(Duration::from_secs(10));
        i.set_activity_name("ambient_venus");
        i.bubble_count = 30;
        let mut img = vec![0u8; 0x100];
        img[JOIN_SESSION_TYPE] = 3;
        img[JOIN_MISSION_HOST..JOIN_MISSION_HOST + 8].copy_from_slice(&0xD1A0_0000_0000_7F30u64.to_le_bytes());
        img[JOIN_IDENTITY..JOIN_IDENTITY + 8].fill(0xAA);
        let join = ClientMessage::from_struct_image(3, &img).unwrap();
        let at = |i: &mut ActivityInstance, region: u32| {
            let mut udt21 = vec![0u8; 0x220];
            udt21[0xB8..0xBC].copy_from_slice(&region.to_le_bytes());
            udt21[0xBC..0xC0].copy_from_slice(&1u32.to_le_bytes());
            i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: udt21 }, now);
        };
        let gave_up = |i: &mut ActivityInstance, area: u8| {
            i.on_client_message(&ClientMessage::Other { user_defined_type: 32, struct_image: vec![area, 0, 0, 0] }, now);
        };
        // The sequence numbers of areas 21 and 28 in the newest table, and which areas it carries.
        let newest = || {
            let tables = tables.lock().unwrap();
            let t = tables.last().expect("a table was sent");
            let seq = |a: usize| u16::from_le_bytes([t.image[4 + 12 * a + 8], t.image[4 + 12 * a + 9]]);
            (seq(21), seq(28), t.changed)
        };
        let sent = |i: &mut ActivityInstance, t| i.sensor_due(t).is_some();

        i.on_client_message(&join, now);
        at(&mut i, 224);
        let t1 = now + Duration::from_secs(6);
        i.heartbeat_due(t1).expect("heartbeat");
        assert!(sent(&mut i, t1), "the full list");
        let all = newest().2;
        assert_eq!((newest().0, newest().1), (1, 1));
        gave_up(&mut i, 28);
        gave_up(&mut i, 28);
        at(&mut i, 168);
        assert!(!sent(&mut i, now + Duration::from_millis(300)), "not at once");
        fail.store(true, std::sync::atomic::Ordering::SeqCst);
        assert!(!sent(&mut i, now + Duration::from_millis(500)), "the grant was not encoded");
        assert_eq!(newest(), (1, 1, all));
        assert!(!sent(&mut i, now + Duration::from_secs(1)), "tried again a second later");
        let again = now + Duration::from_millis(1500);
        assert!(sent(&mut i, again), "granted again, though it is elsewhere");
        assert_eq!(newest(), (0, 2, 1 << 28), "that area alone, once for both reports");
        at(&mut i, 224);
        assert!(!sent(&mut i, again), "its return adds nothing");
        assert!(sent(&mut i, t1 + Duration::from_secs(10)), "the repeated list");
        assert_eq!(newest(), (1, 2, all), "it does not go back, and area 21 keeps its own");
        // Another instance starts at 1.
        i.on_client_message(&join, now);
        at(&mut i, 224);
        assert_eq!(newest(), (1, 1, all));
    }

    /// `D1_AH_WORLDS_PLAYER_BUNDLE` at the join: a world's `personal` builder, called with the
    /// join's identity, replaces the startup frames; markers make an order mix-up fail.
    fn served_world(personal: Option<PersonalFrames>) -> ServedWorld {
        ServedWorld {
            name: "w".into(),
            checksum: 1,
            bubble_count: 1,
            chosen: vec![],
            start_region: None,
            public_regions: vec![],
            team0: vec![0xA0],
            team_minus1: vec![0xA1],
            personal,
            cast: None,
            pregame: None,
        }
    }

    /// A mission host's connection serving `name`, its list repeated every 10 s.
    fn own_list_instance(ambient: bool, name: &str, public_start: bool) -> (ActivityInstance, Instant) {
        use crate::public_host::PublicHost;
        use std::sync::{Arc, Mutex};
        let cfg = Arc::new(crate::script_bridge::tests::test_config(Arc::new(Mutex::new(crate::open_world::LoggedRewards))));
        let (mut i, now) = instance();
        i.on_client_message(&join_request([0; 4]), now);
        let host = PublicHost::new(Arc::default(), Arc::new(Mutex::new(crate::public_registry::PublicRegistry::new(1))));
        i.set_public_host(if ambient { host.with_ambient_scripts(Arc::new(move || crate::script_bridge::ScriptBridge::new_ambient(cfg.clone()))) } else { host });
        i.set_sensor_payload(vec![1, 0, 0, 0, 0, 0, 0, 0]);
        i.set_sensor_repeat(Duration::from_secs(10));
        i.activity_name = name.into();
        i.heartbeats = 1;
        i.start_region = Some((56, 0));
        i.public_regions = if public_start { vec![56] } else { vec![] };
        (i, now)
    }

    /// The lists sent in the seconds `during`, by a client that answers 5 s after every tenth second.
    fn lists_sent(i: &mut ActivityInstance, now: Instant, during: std::ops::Range<u64>) -> usize {
        let mut n = 0;
        for k in during {
            let t = now + Duration::from_secs(k);
            n += usize::from(i.sensor_due(t).is_some());
            if k % 10 == 5 {
                i.on_sense_payload(t);
            }
        }
        n
    }

    #[test]
    fn a_held_list_needs_a_repeat_inside_the_world_and_starts_over() {
        let (mut i, now) = own_list_instance(true, "patrol_deltas_com01", true);
        assert_eq!(lists_sent(&mut i, now, 0..30), 3, "answers during loading");
        i.in_world = true;
        assert_eq!(lists_sent(&mut i, now, 30..40), 1);
        assert!(!i.own_list_held(), "one send inside the world, though answered");
        // The client answered the first send only: nothing of a repeat is new to it (two players in the Steppes, 25 December 2026).
        assert!(i.sensor_due(now + Duration::from_secs(40)).is_some());
        assert!(i.own_list_held(), "held without another answer");
        assert_eq!(lists_sent(&mut i, now, 41..100), 0);

        // A new list: a late answer to the old one, before and after its first send, holds nothing.
        (i.sensor_sent, i.frames_installed) = (false, i.frames_installed + 1);
        i.on_sense_payload(now + Duration::from_secs(100));
        assert!(i.sensor_due(now + Duration::from_secs(100)).is_some());
        i.on_sense_payload(now + Duration::from_secs(101));
        assert!(!i.own_list_held(), "a late answer to the old list");
        assert_eq!(lists_sent(&mut i, now, 110..160), 1, "one repeat, then held");

        // A rejoin: the client loads again.
        i.on_client_message(&join_request([0; 4]), now + Duration::from_secs(160));
        i.heartbeats = 1;
        assert!(!i.own_list_held());
        assert_eq!(lists_sent(&mut i, now, 170..200), 3, "not inside the world since the join");
        i.in_world = true;
        assert_eq!(lists_sent(&mut i, now, 200..260), 2);
    }

    /// The own list of a patrol, or of a mission that starts in a public area, stops repeating once it was sent twice
    /// inside the world and answered, and only with the ambient runs on: it names the start area's enemies as not placed.
    #[test]
    fn an_activitys_own_list_is_not_repeated_once_the_client_holds_it() {
        let lists = |ambient: bool, name: &str, inside: bool, public_start: bool, steps: bool| {
            let (mut i, now) = own_list_instance(ambient, name, public_start);
            i.in_world = inside;
            if steps {
                i.set_mission_steps(std::collections::HashMap::from([(i.activity_index, Vec::new())]));
            }
            let n = lists_sent(&mut i, now, 0..60);
            // A new list goes out all the same.
            i.set_sensor_payload(vec![2, 0, 0, 0, 0, 0, 0, 0]);
            (i.sensor_sent, i.frames_installed) = (false, i.frames_installed + 1);
            assert!(i.sensor_due(now + Duration::from_secs(61)).is_some());
            n
        };
        assert_eq!(lists(true, "patrol_deltas_com01", true, true, false), 2);
        assert_eq!(lists(true, "patrol_shat_com01", true, false, false), 2, "Venus starts in a private area");
        assert_eq!(lists(true, "act_cosmo_m0_5_hangar", true, true, false), 2, "a mission that starts in a public area");
        assert_eq!(lists(true, "act_cosmo_m0_highway", true, false, false), 6, "one that does not");
        assert_eq!(lists(true, "act_cosmo_m0_5_hangar", true, true, true), 6, "a step-driven one");
        assert_eq!(lists(false, "act_cosmo_m0_5_hangar", true, true, false), 6, "without the ambient runs, as before");
        assert_eq!(lists(true, "patrol_deltas_com01", false, true, false), 6, "an answer from before the world was built");
    }

    /// #2076: a raid begins at the encounter its first player reached this week, in that encounter's area and at its own spawn point.
    #[test]
    fn a_raid_begins_at_the_checkpoint_of_the_week() {
        use crate::activity_driver::Framework;
        use crate::checkpoints::{reset_week, Checkpoint, CheckpointKey, CheckpointStore, MemoryCheckpointStore};
        use std::sync::{Arc, Mutex};
        let lib = Arc::new(crate::encounter_framework::ActivityLibrary::load(&crate::encounter_framework::ActivityLibrary::default_dir()).unwrap());
        let (now, player) = (1_793_700_000, 7);
        let begins = |index: u16, hash: u32, encounter: &str, week: u64, who: u64| {
            let store = Arc::new(MemoryCheckpointStore::new());
            let encounter_index = lib.by_hash(hash).unwrap().encounters.iter().position(|e| e.id == encounter).unwrap();
            store.save(Checkpoint { key: CheckpointKey { character: player, activity_hash: hash }, encounter_index, encounter_id: encounter.into(), week });
            let fw = Framework { lib: lib.clone(), store, rewards: None, loot_push: None, hash_of_index: [(index, hash)].into() };
            let mut cfg = crate::script_bridge::tests::test_config(Arc::new(Mutex::new(crate::open_world::LoggedRewards)));
            let activity = crate::script_bridge::tests::profile_activity(index).0;
            let (mut i, _) = instance();
            i.activity_name = activity.activity.clone();
            cfg.activities.insert(index, activity);
            i.set_activity_index(index);
            i.set_script_bridge(Arc::new(cfg));
            i.spawn_transitions = true;
            i.begin_raid_at(&fw, who, now);
            i.start_region
        };
        let week = reset_week(now);
        let (crota, vault, fall, wrath) = (0x6D7C_C3BC, 0x9E80_E7C7, 0x3C98_FF0B, 0x19A3_BC56);
        assert_eq!(begins(15, crota, "crota", week, player), Some((32, 0x10be_84b5)));
        assert_eq!(begins(12, vault, "templar", week, player), Some((128, 0x6bd1_1a08)));
        assert_eq!(begins(12, vault, "atheon", week, player), Some((144, 0x3d67_a168)));
        assert_eq!(begins(621, fall, "golgoroth", week, player), Some((32, 0x2ec7_c3bd)));
        assert_eq!(begins(621, fall, "oryx", week, player), Some((120, 0x896d_d4a5)));
        assert_eq!(begins(622, wrath, "vosik", week, player), Some((192, 0x94da_5263)));
        assert_eq!(begins(622, wrath, "perfection-complex", week, player), Some((184, 0x3416_7400)), "before the drop: below it is no ground to stand on");
        assert_eq!(begins(622, wrath, "aksis", week, player), Some((72, 0x471a_d214)));
        assert_eq!(begins(15, crota, "crota", week - 1, player), None, "last week's");
        assert_eq!(begins(15, crota, "crota", week, player + 1), None, "somebody else's");
    }

    /// #1860: whoever uses the Tower's jukebox, everybody in that Tower is sent the track, a guest under the host's id too, and no
    /// repeated list stops it.
    #[test]
    fn the_towers_jukebox_plays_for_everybody_there() {
        use crate::public_host::{PublicHost, JOIN_IDENTITY};
        use std::sync::{Arc, Mutex};
        const HOST: u64 = 0xD1A0_0000_0000_1862;
        let now = Instant::now();
        let groups = crate::group::InstanceGroups::shared();
        let member = |conn: u64| {
            let sent: Arc<Mutex<Vec<Vec<i16>>>> = Arc::default();
            let told = sent.clone();
            let encode: crate::public_host::PersonalEncoder = Arc::new(move |_, rows| {
                told.lock().unwrap().push(rows.iter().map(|r| r.name_sub).collect());
                Ok(vec![0; 8])
            });
            let mut i = ActivityInstance::new(HOST + conn, "d1ah-jukebox", now);
            i.set_group(crate::group::GroupLink::new(groups.clone(), conn));
            i.set_public_host(PublicHost::new(Arc::default(), Arc::new(Mutex::new(crate::public_registry::PublicRegistry::new(1)))).with_personal_frames(&[], encode));
            i.set_sensor_stamp();
            i.set_sensor_payload(vec![1, 0, 0, 0, 0, 0, 0, 0]);
            i.set_sensor_repeat(Duration::from_secs(10));
            let world = ServedWorld { name: "city_tower_default1".into(), team0: vec![1, 0, 0, 0, 0, 0, 0, 0], team_minus1: vec![1, 0, 0, 0, 0, 0, 0, 0], ..served_world(None) };
            i.set_world_table(std::collections::HashMap::from([(i.activity_index(), world)]));
            i.on_connect(now);
            let mut img = vec![0u8; 0x100];
            img[8..16].copy_from_slice(&HOST.to_le_bytes());
            img[JOIN_IDENTITY..JOIN_IDENTITY + 8].fill(0xA0 + conn as u8);
            img[0x20..0x28].copy_from_slice(&(0xA + conn).to_le_bytes());
            i.on_client_message(&ClientMessage::JoinRequest { struct_image: img }, now);
            i.heartbeats = 1;
            sent.lock().unwrap().clear();
            (i, sent)
        };
        let use_at = |place: [f32; 3]| {
            let mut body = vec![0u8; 64];
            for (n, word) in [0x811C_9DC5, place[0].to_bits(), place[1].to_bits(), place[2].to_bits()].into_iter().enumerate() {
                for k in (0..32).filter(|k| word >> (31 - k) & 1 == 1) {
                    let bit = 303 + 32 * n + k;
                    body[bit / 8] |= 0x80 >> (bit % 8);
                }
            }
            ClientMessage::Other { user_defined_type: 18, struct_image: incident_image(INCIDENT_INTERACTION, &body) }
        };
        let (mut a, heard_a) = member(0);
        let (mut b, heard_b) = member(1);
        assert_eq!((a.ah_id, b.ah_id), (HOST, HOST));
        let at = |s: u64| now + Duration::from_secs(s);
        // Still loading: used by somebody else meanwhile, it is not told of a row it cannot have yet.
        a.in_world = true;
        lists_sent(&mut a, now, 0..20);
        lists_sent(&mut b, now, 0..20);
        assert_eq!((a.list_sends.1, b.list_sends.1), (2, 0));
        a.on_client_message(&use_at([0.0; 3]), at(20));
        a.on_client_message(&use_at([120.6, 106.1, -11.2]), at(21));
        a.sensor_due(at(21));
        b.sensor_due(at(21));
        let first = heard_a.lock().unwrap().clone();
        assert!(matches!(&first[..], [one] if one.len() == 1 && (43..54).contains(&one[0])), "{first:?}");
        assert!(heard_b.lock().unwrap().is_empty());
        // There, it hears it as well; then both are left in peace until it is over.
        b.in_world = true;
        (b.list_sends, b.list_answered) = ((b.frames_installed, 2), Some(b.frames_installed));
        b.sensor_due(at(22));
        assert_eq!(*heard_b.lock().unwrap(), first);
        // `(second, a list; a row of the jukebox)`, of each second with one of them.
        let mut went = Vec::new();
        for k in 22..70 {
            let before = (a.list_sends.1, heard_a.lock().unwrap().len());
            lists_sent(&mut a, now, k..k + 1);
            let after = (a.list_sends.1, heard_a.lock().unwrap().len());
            if after != before {
                went.push((k, after.0 - before.0, after.1 - before.1));
            }
        }
        // No list while it plays; its end, 25 s after the use; then the lists go on.
        assert_eq!(went, [(46, 0, 1), (47, 1, 0), (57, 1, 0), (67, 1, 0)]);
        assert_eq!(heard_a.lock().unwrap()[1], first[0], "the same row, stopped");
    }

    /// #1306: one player runs each area of a shared social space. Stub frames with bit 8 clear
    /// (stamped at bit 9); the public encoder's frame names the areas it grants.
    #[test]
    fn a_shared_social_space_grants_each_area_to_one_member() {
        use crate::public_host::{PublicHost, JOIN_IDENTITY};
        use crate::public_registry::PublicRegistry;
        use d1_oracle::sensor::SensorAuthority;
        use std::sync::{Arc, Mutex};
        let now = Instant::now();
        let groups = crate::group::InstanceGroups::shared();
        let scripts = crate::shared_scripts::SharedScripts::new();
        let host = 0xD1A0_0000_0000_1306u64;
        let base = SensorAuthority::all_to_with(3, 1, false);
        let cfg = Arc::new(crate::script_bridge::tests::test_config(Arc::new(Mutex::new(crate::open_world::LoggedRewards))));
        let frame = |b: u8| vec![b, 0, 0, 0, 0, 0, 0, 0];
        let (full, bare) = (frame(1), frame(2));
        let squad = d1_oracle::sensor::SensorClientRef { name_hash: 1, name_i8: 1, name_sub: 2, has_a: true, has_b: true, a_value: Some((1, vec![0])), b_value: None };
        let squads = Arc::new(vec![squad]);
        let member_of = |conn: u64, shareable: bool| {
            let mut i = ActivityInstance::new(host + conn, "d1ah-cast", now);
            i.set_group(crate::group::GroupLink::new(groups.clone(), conn));
            i.set_shared_scripts(scripts.clone());
            i.set_script_bridge(cfg.clone());
            let encode: crate::public_host::PersonalEncoder = Arc::new(|_, rows| Ok(vec![0; 8 + rows.len()]));
            i.set_public_host(PublicHost::new(Arc::default(), Arc::new(Mutex::new(PublicRegistry::new(1)))).with_personal_frames(&[], encode));
            i.set_sensor_stamp();
            i.set_sensor_payload(full.clone());
            let world = ServedWorld {
                name: "social_landing".into(),
                team0: full.clone(),
                team_minus1: full.clone(),
                cast: shareable.then(|| CastFrames { authority: base.clone(), team0: bare.clone(), team_minus1: bare.clone(), personal: None, squads: squads.clone() }),
                ..served_world(None)
            };
            i.set_world_table(std::collections::HashMap::from([(i.activity_index(), world)]));
            i.on_connect(now);
            let mut img = vec![0u8; 0x100];
            img[8..16].copy_from_slice(&host.to_le_bytes());
            img[JOIN_IDENTITY..JOIN_IDENTITY + 8].fill(0xA0 + conn as u8);
            img[0x20..0x28].copy_from_slice(&(0xA + conn).to_le_bytes());
            i.on_client_message(&ClientMessage::JoinRequest { struct_image: img }, now);
            i
        };
        let member = |conn: u64| member_of(conn, true);
        let later = now + Duration::from_secs(6);
        let sent = |i: &mut ActivityInstance, t| {
            i.slot_orders(t);
            match i.sensor_due(t).map(|p| p.message) {
                Some(AhMessage::SensorAuthUpdate { payload }) => Some(payload),
                _ => None,
            }
        };
        // Alone, a shareable world is served byte for byte as one that is not, and nothing follows.
        let lone = |shareable: bool| {
            let mut i = member_of(0, shareable);
            i.heartbeat_due(later);
            let list = sent(&mut i, later).expect("its list");
            assert_eq!(sent(&mut i, later), None);
            list
        };
        assert_eq!(lone(true), lone(false));
        let in_area = |i: &mut ActivityInstance, area: u32| {
            let mut udt21 = vec![0u8; 0x220];
            udt21[0xB8..0xBC].copy_from_slice(&(area << 3).to_le_bytes());
            udt21[0xBC..0xC0].copy_from_slice(&1u32.to_le_bytes());
            i.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: udt21 }, now)
        };
        let runs = |i: &ActivityInstance, area: usize| {
            let t = i.cast_table().expect("shared");
            t.is_some_and(|t| t.changed >> area & 1 == 1 && t.image[4 + 12 * area] != 0)
        };

        let mut a = member(0);
        assert_eq!(a.cast_table(), None, "alone: the list as built, and nothing after it");

        let mut b = member(1);
        in_area(&mut a, 7);
        in_area(&mut b, 7);
        assert_eq!(b.cast_table(), Some(None), "the second is granted nothing of the owner's");
        assert!(runs(&a, 7) && runs(&a, 8));
        in_area(&mut b, 8);
        assert!(runs(&b, 8) && !runs(&b, 7), "alone in an area: it runs it");
        assert!(!runs(&a, 8) && runs(&a, 7));

        a.heartbeat_due(later);
        b.heartbeat_due(later);
        assert_eq!(sent(&mut b, later).and_then(|p| p.first().copied()), Some(2), "its list is the bare one");
        assert_eq!(sent(&mut b, later).and_then(|p| p.first().copied()), Some(0), "then its grant");

        drop(a);
        assert!(runs(&b, 7) && runs(&b, 8), "the owner left: the rest is the other's");
        drop(b);

        // An area given up gets its next number shortly after: alone, for the owner, and never for another.
        let gave_up = |i: &mut ActivityInstance, area: u8| {
            let mut image = vec![0u8; 0x604];
            image[0] = area;
            i.on_client_message(&ClientMessage::Other { user_defined_type: 32, struct_image: image }, now);
        };
        // The member's number for area 1, 0 when it is not granted it.
        let seq = |i: &ActivityInstance| {
            i.cast_table().flatten().map_or(0, |t| if t.image[4 + 12] == 0 { 0 } else { u16::from_le_bytes([t.image[4 + 12 + 8], t.image[4 + 12 + 9]]) })
        };
        let due = now + Duration::from_millis(500);
        let there_and_back = |i: &mut ActivityInstance| {
            in_area(i, 1);
            gave_up(i, 1);
            in_area(i, 2);
            assert_eq!(sent(i, now + Duration::from_millis(300)), None, "not at once");
            in_area(i, 1);
            sent(i, due).and_then(|p| p.first().copied())
        };
        let mut c = member(2);
        c.heartbeat_due(later);
        assert!(sent(&mut c, later).is_some(), "its list");
        in_area(&mut c, 1);
        assert_eq!(c.cast_table(), None, "nothing given up yet");
        assert_eq!(there_and_back(&mut c), Some(0), "the grant alone");
        assert_eq!(seq(&c), 2);
        assert_eq!(sent(&mut c, due), None, "once");
        there_and_back(&mut c);
        assert_eq!(seq(&c), 3);

        let mut d = member(3);
        in_area(&mut d, 3);
        assert_eq!((seq(&c), seq(&d)), (3, 0), "the newcomer is granted nothing of it, and the number stands");
        there_and_back(&mut c);
        assert_eq!((seq(&c), seq(&d)), (4, 0), "the owner");
        in_area(&mut d, 1);
        d.heartbeat_due(later);
        while sent(&mut d, later).is_some() {} // its list and its share: from here on it is served
        gave_up(&mut c, 2); // as it left it: nobody waits for that
        assert_eq!(there_and_back(&mut d), None);
        assert_eq!((seq(&c), seq(&d)), (4, 0), "not the owner: nothing");
        // The owner gives the area up and leaves before it is due back: the other gets it, once.
        in_area(&mut c, 1);
        gave_up(&mut c, 1);
        drop(c);
        in_area(&mut d, 1);
        let taken = seq(&d);
        assert_ne!(taken, 0, "the other's now");
        while sent(&mut d, due).is_some() {}
        assert_eq!(seq(&d), taken, "nothing more is due");
        drop(d);

        // Our servers' Tower, 2 January: a player came back into the hall just as its owner left it, got it, and nobody stood
        // there for minutes: its game still counted the cast of its last visit.
        let (mut e, mut f) = (member(4), member(5));
        let all = |i: &mut ActivityInstance| std::iter::from_fn(|| sent(i, later)).map(|p| p.len()).collect::<Vec<_>>();
        in_area(&mut e, 1);
        in_area(&mut f, 1);
        for i in [&mut e, &mut f] {
            i.heartbeat_due(later);
            all(i);
        }
        // What a move is answered with, and what follows; a frame of 6 is a heartbeat.
        let goes = |i: &mut ActivityInstance, area: u32| {
            let at_once = in_area(i, area).into_iter().filter_map(|p| match p.message {
                AhMessage::SensorAuthUpdate { payload } => Some(payload.len()),
                _ => None,
            });
            at_once.collect::<Vec<_>>().into_iter().chain(all(i)).filter(|n| *n > 6).collect::<Vec<_>>()
        };
        assert_eq!((goes(&mut e, 2), all(&mut f)), (vec![8], vec![8]), "another's first visit: the grant alone");
        goes(&mut f, 3);
        assert_eq!(goes(&mut e, 1), [9, 8], "the squads anew, then the grant");
    }

    fn join_with_world(world: ServedWorld, team0_set: Option<&[u16]>, image: &[u8]) -> Option<Vec<u8>> {
        let (mut i, now) = instance();
        i.set_world_table(std::collections::HashMap::from([(i.activity_index(), world)]));
        if let Some(set) = team0_set {
            i.set_sensor_team_frames(vec![0xEE], vec![0xEF], set.iter().copied().collect());
        }
        i.on_client_message(&ClientMessage::from_struct_image(3, image).unwrap(), now);
        i.sensor_payload.clone()
    }

    fn stub_personal() -> PersonalFrames {
        PersonalFrames(std::sync::Arc::new(|identity: &[u8]| {
            assert_eq!(identity.len(), 40, "the join's identity bytes");
            Some((vec![0xB0, identity[0x18]], vec![0xB1, identity[0x18]]))
        }))
    }

    #[test]
    fn a_personal_world_serves_the_joining_clients_frames() {
        let mut img = vec![0u8; 0x100];
        img[crate::public_host::JOIN_IDENTITY + 0x18] = 0x77;
        // No team table: the team -1 frame.
        assert_eq!(join_with_world(served_world(Some(stub_personal())), None, &img), Some(vec![0xB1, 0x77]));
        // A team table that lists the index serves team 0, otherwise team -1; the pair is the
        // personal one, not the table's own or the startup frames.
        assert_eq!(join_with_world(served_world(Some(stub_personal())), Some(&[0]), &img), Some(vec![0xB0, 0x77]));
        assert_eq!(join_with_world(served_world(Some(stub_personal())), Some(&[9]), &img), Some(vec![0xB1, 0x77]));
    }

    #[test]
    fn a_personal_world_falls_back_to_the_startup_frames() {
        // A closure that cannot build (no key), and an image too short for the identity (the
        // closure sees fewer bytes and says no), both serve the startup pair in the right order.
        let none = || PersonalFrames(std::sync::Arc::new(|_: &[u8]| None));
        let img = vec![0u8; 0x100];
        assert_eq!(join_with_world(served_world(Some(none())), None, &img), Some(vec![0xA1]));
        assert_eq!(join_with_world(served_world(Some(none())), Some(&[0]), &img), Some(vec![0xA0]));
        let by_len = PersonalFrames(std::sync::Arc::new(|id: &[u8]| (id.len() == 40).then(|| (vec![0xB0], vec![0xB1]))));
        assert_eq!(join_with_world(served_world(Some(by_len.clone())), Some(&[9]), &[0u8; 8]), Some(vec![0xA1]));
        assert_eq!(join_with_world(served_world(Some(by_len)), Some(&[0]), &[0u8; 8]), Some(vec![0xA0]));
    }

    #[test]
    fn a_world_without_personal_serves_its_startup_frames() {
        let img = vec![0u8; 0x100];
        assert_eq!(join_with_world(served_world(None), None, &img), Some(vec![0xA1]));
        assert_eq!(join_with_world(served_world(None), Some(&[0]), &img), Some(vec![0xA0]));
        assert_eq!(join_with_world(served_world(None), Some(&[9]), &img), Some(vec![0xA1]));
    }
}
