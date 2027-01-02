// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! # One script bridge per shared instance (stream O3)
//!
//! Integration review, finding 9: with `D1_AH_SHARED_INSTANCES=1` several connections join one
//! instance (`crate::group`), but each built its own [`ScriptBridge`] and sidecar. A fireteam in a
//! scripted strike ran N copies of the mission script: one member's trigger advanced only their
//! copy, the udt 5 rows differed per client, and every connection sent its own completion and its
//! own grants.
//!
//! Now the instance has one bridge, and each connection holds a [`ScriptHandle`] to it:
//!
//! * **Every member's messages go to the one bridge.** Its join, slice sets, incidents and
//!   triggers drive the one script, as the live mission host ran one script for the fireteam.
//!   The bridge already keeps every member's identity and grants each of them once at the results
//!   (`ScriptBridge::reward`), so a fireteam of two is paid twice in all, once each.
//! * **Every output goes to every member.** Each udt 5 frame, each host incident (the completion
//!   envelope), each region request (the host teleport) and each activity-framework event is
//!   queued for every member and taken by that member's connection, so every client sees the same
//!   rows. A member who joins later gets the full list again: the bridge re-sends it on a
//!   second join of the same world (`rows.request_full`), to everyone.
//! * **A later arrival gets its own list.** A game drops a list that comes before its world is
//!   built, so the first time a member reports its area, and no list for everyone is about to go
//!   out, the full list goes to that member alone.
//! * **Each area has one owner.** A game spawns and runs an area's enemies and props when the host
//!   grants it that area, and it never reads whose machine a grant names. So only the owner is
//!   sent the grant ([`Areas`]); sent to everyone, every player ran their own copy of each enemy.
//! * **Senses come from the owner** of the area the member is in, for the same reason.
//! * **A social space has no script** but the same rule ([`ScriptHandle::cast_table`], #1306): once
//!   two members share it, its lists go without the table and each is sent the areas it owns. Needs
//!   `D1_AH_SCRIPTS=1` (the handles are the bridge's), the public host and the sensor stamp.
//! * **The bridge outlives no one.** It goes when its last member's connection does.
//!
//! Off (shared instances unset), each connection's handle is its own bridge, the instance of one
//! member, and nothing changes.

use std::collections::{BTreeMap, BTreeSet, HashMap, VecDeque};
use std::sync::{Arc, Mutex, Weak};
use std::time::{Duration, Instant};

use crate::encounter_framework::Event;
use crate::messages::ReplicateMembership as RM;
use crate::ClientMessage;
use d1_oracle::sensor::SensorAuthority;
use crate::script_bridge::{ScriptBridge, SquadSense};

#[derive(Default)]
struct Outbox {
    frames: VecDeque<Vec<u8>>,
    incidents: VecDeque<Vec<u8>>,
    region: Option<u32>,
    events: Vec<Event>,
    /// This member's game has reported the area it is in.
    arrived: bool,
    /// The slice set it was last in, and whether it has left that one since and is in no other yet.
    set: Option<u32>,
    loads: bool,
    /// Its activity is over and its game never left, or came back on another: the connection is to be closed.
    dismissed: bool,
    /// When this connection last said anything.
    heard: Option<Instant>,
}

impl Outbox {
    /// What a report says of the slice set the game is in ([`current_set`]). The one it was in before, if it has loaded that
    /// anew or come from it to another: to the game everything in the set is new then.
    fn in_set(&mut self, now: Option<u32>) -> Option<u32> {
        let Some(set) = now else {
            self.loads = self.set.is_some();
            return None;
        };
        let before = self.set.filter(|s| self.loads || *s != set);
        (self.set, self.loads) = (Some(set), false);
        before
    }
}

/// The slice set of a client's report (udt 21) that it is in an area: a named or public (empty-name
/// hash) current slice set. The area is its bits 3-8. Every game's first report, slice set 0 without a
/// name, comes while it still loads and is none.
fn reported_area(msg: &ClientMessage) -> Option<u32> {
    let ClientMessage::ClientAuthoritativeDataUpdate { struct_image } = msg else { return None };
    current_set(struct_image)?
}

/// The slice set a udt 21 says the game is in: Some(None) between two; None when it does not say (a delta without
/// that record, or the unset record, told from slice set 0 as `State::track_current_slice` does).
pub(crate) fn current_set(image: &[u8]) -> Option<Option<u32>> {
    let u = |o: usize| image.get(o..o + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap()));
    let (index, hash, target) = (u(0xB8)? & 0x3FF, u(0xBC)?, u(0x158)? & 0x3FF);
    let unset = index == 0 && hash == 0x811C_9DC5 && (target != 0x3FF || image.get(0x1F8) == Some(&0));
    (hash != 0 && !unset).then(|| (index != 0x3FF).then_some(index))
}

/// The udt 5 authority blocks: one per area (bubble) of the world, and the world itself.
const BLOCKS: usize = 65;
const WORLD_BLOCK: usize = BLOCKS - 1;

/// How long after a game gives an area up (udt 32) it gets it back. The original did so in 445 of 616 cases in the live
/// captures, wherever the game was going, 0.29 s to 1.93 s later (median 0.42 s): before the game arrives and makes the
/// area's objects.
pub(crate) const GIVE_BACK: Duration = Duration::from_millis(400);

/// How long after an activity's end (lifetime 7) a game that is still in it stands in the way of a new run. The games leave by
/// themselves 14 to 23 s after it; one that missed it stayed for four minutes, and nobody could start that strike again (#2131).
/// The number is ours.
pub(crate) const STRAGGLER: Duration = Duration::from_secs(30);

/// A connection silent for this long is a lost one when its game joins again. The number is ours; a game gives its host up after 20.5 s.
pub(crate) const LOST: Duration = Duration::from_secs(10);

/// Who owns each area of a shared world.
///
/// The live hosts granted a lone player every area, and a player who joined another's instance only
/// the area it was in, with that area's next sequence number
/// (notes/ps4-56578-public-bubble-join-2026-11-06.md). The earliest member starts as every area's
/// owner and keeps one until it is elsewhere and another member is in it. An area is taken away
/// with `applied` set: to the game any new sequence number, 0 too, is a grant it takes up on entering
/// the area, and only `applied` ends one (eboot 0x2A1AB0, #1306).
#[derive(Default)]
struct Areas {
    /// The world these grants are for, and its list's own table.
    world: u64,
    base: Option<SensorAuthority>,
    owner: BTreeMap<usize, (u64, u16)>,
    /// The blocks each member was ever granted: only those need taking away.
    told: BTreeMap<u64, u128>,
    /// The areas a member's game has given up (udt 32), and when each is due back.
    gave_up: BTreeMap<(u64, usize), Instant>,
    /// The area each member last reported, and its machine id.
    at: BTreeMap<u64, usize>,
    machines: BTreeMap<u64, [u8; 8]>,
    /// The areas a member had and lost. Its game keeps what it last counted of their squads, and fills them by that when it gets
    /// the area again ([`crate::row_encoders::fresh_squad`]): it found them all still standing, and nobody stood there.
    lost: BTreeSet<(u64, usize)>,
    /// Members whose game is to forget those counts before their next table.
    fresh: BTreeSet<u64>,
    /// Full lists sent when the tables last went out with them.
    lists: u64,
}

impl Areas {
    /// Start over for a new world's table; whether it is one.
    fn load(&mut self, world: u64, base: &SensorAuthority, first: u64) -> bool {
        if self.world == world && self.base.is_some() {
            return false;
        }
        let entry = |i: usize| 4 + 12 * i;
        self.owner = (0..BLOCKS)
            .filter(|i| base.changed >> i & 1 == 1)
            .filter_map(|i| Some((i, (first, u16::from_le_bytes(base.image.get(entry(i) + 8..entry(i) + 10)?.try_into().ok()?)))))
            .collect();
        self.world = world;
        self.base = Some(base.clone());
        self.told = BTreeMap::from([(first, base.changed)]);
        true
    }

    /// `member`'s game, `machine`, was in this world before, on another connection: what was granted to it then may still stand
    /// there, and is taken away with the rest. To a game that starts afresh that says nothing (0x2A1AB0 clears two bits).
    fn joined_again(&mut self, member: u64, machine: [u8; 8]) {
        let before = self.machines.iter().filter(|(m, k)| **m != member && **k == machine);
        let told = before.filter_map(|(m, _)| self.told.get(m)).fold(0, |all, told| all | told);
        if told != 0 {
            *self.told.entry(member).or_default() |= told;
        }
    }

    /// Move every area whose owner left, or is elsewhere while another member is in it.
    /// `present` is in join order. Returns whose tables changed.
    fn settle(&mut self, present: &[u64]) -> Vec<u64> {
        let mut changed = Vec::new();
        let Some(first) = present.first().copied() else { return changed };
        let at = &self.at;
        for (&block, (owner, seq)) in self.owner.iter_mut() {
            let gone = !present.contains(owner);
            let here = present.iter().copied().find(|m| at.get(m) == Some(&block));
            let elsewhere = at.get(owner).is_some_and(|a| *a != block);
            let next = match here {
                Some(m) if gone || (elsewhere && block != WORLD_BLOCK) => m,
                None if gone => first,
                _ => continue,
            };
            tracing::info!("⭐ shared scripts: area {block} moves from member {owner} to member {next}");
            for m in [*owner, next] {
                if present.contains(&m) && !changed.contains(&m) {
                    changed.push(m);
                }
            }
            if !gone {
                self.lost.insert((*owner, block));
            }
            (*owner, *seq) = (next, seq.wrapping_add(1).max(1));
            *self.told.entry(next).or_default() |= 1 << block;
        }
        for (&block, (owner, seq)) in self.owner.iter_mut() {
            if at.get(owner) != Some(&block) || !self.lost.remove(&(*owner, block)) {
                continue;
            }
            self.fresh.insert(*owner);
            if !changed.contains(owner) {
                // Granted while it was elsewhere: only a new number has the game fill the area again.
                *seq = seq.wrapping_add(1).max(1);
                changed.push(*owner);
            }
        }
        changed
    }

    /// Give `block` its next sequence number, if `member` owns it; whether it did.
    fn renew(&mut self, member: u64, block: usize) -> bool {
        let Some((_, seq)) = self.owner.get_mut(&block).filter(|(owner, _)| *owner == member) else { return false };
        *seq = seq.wrapping_add(1).max(1);
        true
    }

    /// `member`'s table: its areas, and those taken from it. None when it was never granted any.
    fn table(&self, member: u64) -> Option<SensorAuthority> {
        let (base, told) = (self.base.as_ref()?, *self.told.get(&member)?);
        let mut table = SensorAuthority { changed: told, image: base.image.clone() };
        for i in 0..BLOCKS {
            let e = 4 + 12 * i;
            let entry = table.image.get_mut(e..e + 12)?;
            match self.owner.get(&i).filter(|(owner, _)| *owner == member) {
                Some((_, seq)) => {
                    if let Some(machine) = self.machines.get(&member) {
                        entry[..8].copy_from_slice(machine);
                    }
                    entry[8..10].copy_from_slice(&seq.to_le_bytes());
                }
                None => {
                    entry.fill(0);
                    entry[10] = u8::from(told >> i & 1 == 1);
                }
            }
        }
        Some(table)
    }

    /// Whether `member` runs the area it is in.
    fn runs_its_area(&self, member: u64) -> bool {
        let block = self.at.get(&member).copied().unwrap_or(WORLD_BLOCK);
        self.owner.get(&block).or_else(|| self.owner.get(&WORLD_BLOCK)).is_some_and(|(owner, _)| *owner == member)
    }
}

struct Shared {
    bridge: ScriptBridge,
    outboxes: BTreeMap<u64, Outbox>,
    next: u64,
    /// Each member's player key, from its join.
    players: BTreeMap<u64, [u8; 8]>,
    areas: Areas,
    /// Two or more members shared the instance: the areas are granted by member.
    split: bool,
    /// The instance's unscripted world has its table from [`ScriptHandle::cast_table`]: two or more
    /// members were served it, or a member's game gave up an area of it.
    cast: bool,
    /// Such areas of an unscripted world (member, area), due their next number.
    renewals: BTreeSet<(u64, usize)>,
}

impl Shared {
    /// A game that moves between two slice sets of one area (a film's end), or leaves an area, gives it up and does
    /// not take it back by itself: from then on nothing in it lives, no enemy and no door (over 300 such moves inside
    /// an area in the hosted logs; and an area left and come back to stayed silent). It gets it again ([`GIVE_BACK`]).
    fn renew(&mut self, member: u64, block: usize) {
        let granted = if !self.bridge.scripted() {
            // A social space: [`ScriptHandle::cast_table`] has its table, and may not have loaded it yet.
            self.renewals.insert((member, block));
            false
        } else if !self.split {
            self.bridge.renew_authority(member, block)
        } else if self.areas.renew(member, block) {
            self.areas.table(member).map(|table| self.bridge.grant(member, table)).is_some()
        } else {
            false
        };
        if granted {
            tracing::info!("⭐ shared scripts: member {member} gave up area {block}: granted again");
        }
    }

    /// `member`'s game is back on another connection while the one it lost still stands: that is to be closed. Until then the
    /// group lists the machine twice, a game takes the first of the two for itself (56578 `0x29FE70`), and the areas stay with
    /// the one nobody plays. A connection that still talks is the same game's other one, where they share a host id.
    fn lost_before(&mut self, member: u64, now: Instant) {
        let machine = self.areas.machines.get(&member).copied();
        for (m, o) in self.outboxes.iter_mut().filter(|(m, _)| **m != member) {
            if machine.is_some() && self.areas.machines.get(m).copied() == machine && o.heard.is_some_and(|at| now.saturating_duration_since(at) >= LOST) {
                tracing::info!("⭐ shared scripts: member {m}'s game is back as member {member}: the old connection closes");
                o.dismissed = true;
            }
        }
    }

    /// `member` joins an activity that is over: it gets a new run if nobody else is in the old one, or nobody who would still leave.
    fn past_the_end(&mut self, member: u64, now: Instant) {
        let Some(over) = self.bridge.over_for(now) else { return };
        let me = self.players.get(&member);
        let others = self.outboxes.keys().any(|m| *m != member && (me.is_none() || self.players.get(m) != me));
        if others && over < STRAGGLER {
            return;
        }
        for (_, o) in self.outboxes.iter_mut().filter(|(m, _)| **m != member) {
            o.dismissed = true;
        }
        tracing::info!("⭐ shared scripts: the activity was over {} s ago: a new run for member {member}", over.as_secs());
        self.bridge.forget_run(now);
    }

    /// The areas given up that are due back by `now`.
    fn give_back(&mut self, now: Instant) {
        let due: Vec<(u64, usize)> = self.areas.gave_up.iter().filter(|(_, at)| **at <= now).map(|(k, _)| *k).collect();
        for (member, block) in due {
            self.areas.gave_up.remove(&(member, block));
            self.renew(member, block);
        }
    }

    /// Keep the areas' owners and what each member was told current. `arrived`: a member whose game
    /// is only now in the world and dropped what came before it.
    fn areas(&mut self, arrived: Option<u64>) {
        if !self.split {
            return;
        }
        let present: Vec<u64> = self.outboxes.keys().copied().collect();
        let Some(&first) = present.first() else { return };
        let Some((world, lists, base)) = self.bridge.world_authority() else { return };
        // Lists sent before the split carried the table themselves.
        let loaded = self.areas.load(world, base, first);
        let mut due = self.areas.settle(&present);
        if !due.is_empty() {
            self.bridge.area_passes();
        }
        if loaded || self.areas.lists != lists {
            self.areas.lists = lists;
            due = present;
        }
        due.extend(arrived.filter(|m| !due.contains(m)));
        for m in due {
            if let Some(table) = self.areas.table(m) {
                if self.areas.fresh.remove(&m) {
                    self.bridge.fresh_squads(m);
                }
                self.bridge.grant(m, table);
            }
        }
    }

    /// Whether `member`'s senses speak for the world it is in.
    fn senses_count(&self, member: u64) -> bool {
        if self.split && self.areas.base.is_some() {
            self.areas.runs_its_area(member)
        } else {
            self.outboxes.keys().next() == Some(&member)
        }
    }

    /// Move the bridge's outputs (but frames, which [`ScriptHandle::sensor_due`] takes) into every
    /// member's outbox.
    fn collect(&mut self) {
        let region = self.bridge.take_region_request();
        let mut incidents = Vec::new();
        while let Some(i) = self.bridge.take_incident() {
            incidents.push(i);
        }
        let events = self.bridge.take_framework_events();
        if region.is_none() && incidents.is_empty() && events.is_empty() {
            return;
        }
        for o in self.outboxes.values_mut() {
            if region.is_some() {
                o.region = region;
            }
            o.incidents.extend(incidents.iter().cloned());
            o.events.extend(events.iter().cloned());
        }
    }
}

/// One connection's share of an instance's bridge.
pub struct ScriptHandle {
    shared: Arc<Mutex<Shared>>,
    member: u64,
}

impl std::fmt::Debug for ScriptHandle {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("ScriptHandle").field("member", &self.member).field("members", &self.members()).finish()
    }
}

impl ScriptHandle {
    /// A bridge of its own: the instance has one member.
    pub fn solo(bridge: ScriptBridge) -> Self {
        let shared = Arc::new(Mutex::new(Shared { bridge, outboxes: BTreeMap::new(), next: 0, players: BTreeMap::new(), areas: Areas::default(), split: false, cast: false, renewals: BTreeSet::new() }));
        Self::attach(shared)
    }

    fn attach(shared: Arc<Mutex<Shared>>) -> Self {
        let member = {
            let mut s = shared.lock().unwrap_or_else(|e| e.into_inner());
            let m = s.next;
            s.next += 1;
            s.outboxes.insert(m, Outbox::default());
            if s.outboxes.len() > 1 && !s.split {
                s.split = true;
                s.bridge.set_split_authority();
            }
            m
        };
        Self { shared, member }
    }

    fn with<T>(&self, f: impl FnOnce(&mut Shared) -> T) -> T {
        let mut s = self.shared.lock().unwrap_or_else(|e| e.into_inner());
        f(&mut s)
    }

    /// This member's game stayed in an activity that is over, and somebody started it again, or it is back on another connection:
    /// this one is to be closed.
    pub fn dismissed(&self) -> bool {
        self.with(|s| s.outboxes.get(&self.member).is_some_and(|o| o.dismissed))
    }

    /// How many connections share this bridge.
    pub fn members(&self) -> usize {
        self.with(|s| s.outboxes.len())
    }

    /// This connection joins the instance of its handle `old` again: the player stays present when
    /// `old` drops.
    pub fn take_over(&self, old: &ScriptHandle) {
        if self.same_bridge(old) {
            self.with(|s| {
                if let Some(key) = s.players.get(&old.member).copied() {
                    s.players.insert(self.member, key);
                }
            });
        }
    }

    #[cfg(test)]
    pub(crate) fn bridge<T>(&self, f: impl FnOnce(&mut ScriptBridge) -> T) -> T {
        self.with(|s| f(&mut s.bridge))
    }

    /// Whether `other` is a handle to the same bridge.
    pub fn same_bridge(&self, other: &ScriptHandle) -> bool {
        Arc::ptr_eq(&self.shared, &other.shared)
    }

    /// See [`ScriptBridge::on_client_message`]: every member's messages drive the one script.
    pub fn on_client_message(&self, msg: &ClientMessage, activity_index: u16, host_id: u64, now: Instant) {
        let member = self.member;
        self.with(|s| {
            if let ClientMessage::JoinRequest { struct_image } = msg {
                if let Some(key) = struct_image.get(RM::JOIN_REQUEST_IDENTITY..).and_then(crate::row_encoders::player_key_of_identity) {
                    s.players.insert(member, key);
                }
                s.past_the_end(member, now);
            }
            if let Some(o) = s.outboxes.get_mut(&member) {
                o.heard = Some(now);
            }
            s.bridge.set_reporter(s.players.get(&member).copied());
            let alone = s.outboxes.len() < 2;
            s.bridge.set_alone(alone);
            let sets = s.outboxes.values().filter(|_| !alone).filter_map(|o| o.set).collect();
            s.bridge.set_members_in(sets);
            s.bridge.on_client_message(msg, activity_index, host_id, now);
            if let ClientMessage::JoinRequest { struct_image } = msg {
                if let Some(o) = s.outboxes.get_mut(&member) {
                    (o.arrived, o.set, o.loads) = (false, None, false); // another activity on the same connection: a new load
                }
                s.areas.at.remove(&member);
                if let Some(machine) = struct_image.get(RM::JOIN_REQUEST_IDENTITY..RM::JOIN_REQUEST_IDENTITY + 8) {
                    let machine = machine.try_into().unwrap();
                    s.areas.machines.insert(member, machine);
                    s.areas.joined_again(member, machine);
                    s.lost_before(member, now);
                    s.areas.gave_up.retain(|(m, _), _| *m != member);
                    s.renewals.retain(|(m, _)| *m != member);
                }
            }
            if let ClientMessage::Other { user_defined_type: 32, struct_image } = msg {
                if let Some(block) = struct_image.first().filter(|b| **b < 64) {
                    s.areas.gave_up.insert((member, usize::from(*block)), now + GIVE_BACK);
                }
            }
            let mut arrived = None;
            if let Some(index) = reported_area(msg) {
                s.areas.at.insert(member, (index >> 3 & 0x3F) as usize);
                if let Some(o) = s.outboxes.get_mut(&member).filter(|o| !o.arrived) {
                    o.arrived = true;
                    if !alone {
                        s.bridge.member_arrived(member);
                        arrived = Some(member);
                    }
                }
            }
            if let ClientMessage::ClientAuthoritativeDataUpdate { struct_image } = msg {
                let now = current_set(struct_image);
                let before = now.and_then(|set| s.outboxes.get_mut(&member)?.in_set(set));
                if let (Some(before), Some(set), None) = (before, now.flatten(), &arrived) {
                    s.bridge.member_entered(member, before, set);
                }
            }
            s.areas(arrived);
            if let Some(machine) = arrived.filter(|m| !s.senses_count(*m)).and_then(|m| s.areas.machines.get(&m).copied()) {
                s.bridge.guest_ready(machine);
            }
            s.collect();
        });
    }

    /// The areas this member runs of an unscripted `world` whose list grants `base` (a social
    /// space). `None`: the world was never shared and no given-up area was come back to, so the
    /// list goes out as built, table and all.
    /// `Some(None)`: it is shared and nothing was ever granted to this member.
    pub fn cast_table(&self, world: u64, base: &SensorAuthority) -> Option<Option<SensorAuthority>> {
        let member = self.member;
        self.with(|s| {
            s.cast |= s.outboxes.len() > 1 || !s.renewals.is_empty();
            if !s.cast {
                return None;
            }
            let present: Vec<u64> = s.outboxes.keys().copied().collect();
            s.areas.load(world, base, *present.first()?);
            for (m, block) in std::mem::take(&mut s.renewals) {
                if s.areas.renew(m, block) {
                    tracing::info!("⭐ shared scripts: member {m} gave up area {block}: granted again");
                }
            }
            s.areas.settle(&present);
            Some(s.areas.table(member))
        })
    }

    /// Whether this member's game is to forget its counts of a social space's squads before its next table; once.
    pub fn take_fresh_squads(&self) -> bool {
        self.with(|s| s.areas.fresh.remove(&self.member))
    }

    pub fn scripted(&self) -> bool {
        self.with(|s| s.bridge.scripted())
    }

    /// See [`ScriptBridge::teleport_finished`]: any member's finished teleport ends the hold.
    pub fn teleport_finished(&self, region: u32, now: Instant) {
        self.with(|s| s.bridge.teleport_finished(region, now));
    }

    /// See [`ScriptBridge::world_restart`]: the same for every member.
    pub fn world_restart(&self) -> Option<crate::script_bridge::WorldRestart> {
        self.with(|s| s.bridge.world_restart())
    }

    /// See [`ScriptBridge::raid_rules`].
    pub fn raid_rules(&self) -> bool {
        self.with(|s| s.bridge.raid_rules())
    }

    /// See [`ScriptBridge::restart_arrived`].
    pub fn restart_arrived(&self, epoch: u8, now: Instant) {
        self.with(|s| {
            s.bridge.set_reporter(s.players.get(&self.member).copied());
            s.bridge.restart_arrived(epoch, now);
        });
    }

    /// See [`ScriptBridge::client_restart`].
    pub fn client_restart(&self, own: crate::script_bridge::ClientRestart) {
        self.with(|s| {
            s.bridge.set_reporter(s.players.get(&self.member).copied());
            s.bridge.client_restart(own);
        });
    }

    /// See [`ScriptBridge::client_sensed`]: any member's udt 6.
    pub fn client_sensed(&self, now: Instant) {
        self.with(|s| {
            if let Some(o) = s.outboxes.get_mut(&self.member) {
                o.heard = Some(now);
            }
            s.bridge.client_sensed_by(s.players.get(&self.member).copied(), now);
        });
    }

    /// See [`ScriptBridge::player_team_sensed`]: each member reports its own player's team.
    pub fn player_team_sensed(&self, rows: &[crate::script_bridge::PlayerRowSense]) {
        self.with(|s| s.bridge.player_team_sensed(rows));
    }

    /// See [`ScriptBridge::player_row_sense`]: each member reports its own player's senses.
    pub fn player_row_sense(&self, key: &str, rows: &[crate::script_bridge::PlayerRowSense], now: Instant) {
        self.with(|s| s.bridge.player_row_sense(key, rows, now));
    }

    /// See [`ScriptBridge::guest_joins`]: somebody plays along who is no member.
    pub fn guest_joins(&self, key: [u8; 8]) {
        self.with(|s| s.bridge.guest_joins(key));
    }

    /// See [`ScriptBridge::sandbox`] (`D1_SANDBOX`).
    pub fn sandbox(&self, args: &[&str]) {
        self.with(|s| s.bridge.sandbox(args));
    }

    /// See [`ScriptBridge::set_remapped_launch`].
    pub fn set_remapped_launch(&self, hash: Option<u32>) {
        self.with(|s| s.bridge.set_remapped_launch(hash));
    }

    /// See [`ScriptBridge::set_launched_playlist`].
    pub fn set_launched_playlist(&self, hash: Option<u32>) {
        self.with(|s| s.bridge.set_launched_playlist(hash));
    }

    /// See [`ScriptBridge::set_world_bubbles`].
    pub fn set_world_bubbles(&self, bubbles: Option<usize>) {
        self.with(|s| s.bridge.set_world_bubbles(bubbles));
    }

    /// See [`ScriptBridge::set_served_start`].
    pub fn set_served_start(&self, region: Option<u32>) {
        self.with(|s| s.bridge.set_served_start(region));
    }

    /// See [`ScriptBridge::set_spawn_transitions`].
    pub fn set_spawn_transitions(&self, on: bool) {
        self.with(|s| s.bridge.set_spawn_transitions(on));
    }

    /// See [`ScriptBridge::set_public_regions`].
    pub fn set_public_regions(&self, regions: &[u32]) {
        self.with(|s| s.bridge.set_public_regions(regions));
    }

    /// [`Shared::give_back`] for a social space, whose rows do not come through [`Self::sensor_due`].
    pub fn give_back(&self, now: Instant) {
        self.with(|s| s.give_back(now));
    }

    /// See [`ScriptBridge::sensor_due`]: a frame the bridge built goes to every member; this
    /// returns this member's next one.
    pub fn sensor_due(&self, now: Instant) -> Option<Vec<u8>> {
        let member = self.member;
        self.with(|s| {
            s.give_back(now);
            if let Some(frame) = s.bridge.sensor_due(now) {
                // A list built before a second member came carries the table: the owner's alone.
                let (first, carries) = (s.outboxes.keys().next().copied(), frame.get(1).is_some_and(|b| b & 0x80 != 0));
                let only = s.bridge.take_frame_member().or(first.filter(|_| s.split && carries));
                for (_, o) in s.outboxes.iter_mut().filter(|(m, _)| only.is_none_or(|only| only == **m)) {
                    o.frames.push_back(frame.clone());
                }
            }
            s.areas(None);
            s.collect();
            s.outboxes.get_mut(&member)?.frames.pop_front()
        })
    }

    pub fn take_region_request(&self) -> Option<u32> {
        let member = self.member;
        self.with(|s| {
            s.collect();
            s.outboxes.get_mut(&member)?.region.take()
        })
    }

    /// See [`ScriptBridge::phase_region`].
    pub fn phase_region(&self) -> Option<u32> {
        self.with(|s| s.bridge.phase_region())
    }

    /// See [`ScriptBridge::set_start_phase`].
    pub fn set_start_phase(&self, table: HashMap<u16, u32>) {
        self.with(|s| s.bridge.set_start_phase(table));
    }

    /// See [`ScriptBridge::take_up`].
    pub fn take_up(&self, activity: u16, identity: &[u8]) -> Option<(u32, u32)> {
        self.with(|s| s.bridge.take_up(activity, identity))
    }

    pub fn phase_name_hash(&self) -> Option<u32> {
        self.with(|s| s.bridge.phase_name_hash())
    }

    pub fn take_incident(&self) -> Option<Vec<u8>> {
        let member = self.member;
        self.with(|s| {
            s.collect();
            s.outboxes.get_mut(&member)?.incidents.pop_front()
        })
    }

    pub fn take_framework_events(&self) -> Vec<Event> {
        let member = self.member;
        self.with(|s| {
            s.collect();
            s.outboxes.get_mut(&member).map(|o| std::mem::take(&mut o.events)).unwrap_or_default()
        })
    }

    /// See [`ScriptBridge::on_sense`]: only the member who runs its area reports.
    pub fn on_sense(&self, counts: &[crate::sense::SquadCount], squads: &[SquadSense]) {
        let member = self.member;
        self.with(|s| {
            if s.senses_count(member) {
                s.bridge.on_sense(counts, squads);
            }
        });
    }

    /// See [`ScriptBridge::on_squad_tallies`]; the same member reports as for `on_sense`.
    pub fn on_squad_tallies(&self, tallies: &[crate::sense::SquadTally]) {
        let member = self.member;
        self.with(|s| {
            if s.senses_count(member) {
                s.bridge.on_squad_tallies(tallies);
            }
        });
    }

    /// See [`ScriptBridge::on_row_states`] (`D1_AH_SCRIPTS_MEMBER_STATES`); the same member reports as for `on_sense`.
    pub fn on_row_states(&self, rows: &[crate::sense::RowStateSense]) {
        let member = self.member;
        self.with(|s| {
            if s.senses_count(member) {
                s.bridge.on_row_states(rows);
            }
        });
    }

    /// The bridge's own counters, for tests and logs.
    pub fn frames_sent(&self) -> u64 {
        self.with(|s| s.bridge.frames_sent)
    }
}

impl Drop for ScriptHandle {
    fn drop(&mut self) {
        let member = self.member;
        self.with(|s| {
            s.outboxes.remove(&member);
            s.areas.at.remove(&member);
            // A player who already joined again on a new connection is still here.
            if let Some(key) = s.players.remove(&member).filter(|key| !s.players.values().any(|k| k == key)) {
                s.bridge.player_left(key, std::time::Instant::now());
            }
            s.areas(None);
        });
    }
}

/// The instances' bridges, by the shared instance's host id. One per listener, beside
/// `crate::group::InstanceGroups`.
#[derive(Default)]
pub struct SharedScripts {
    instances: Mutex<HashMap<u64, Weak<Mutex<Shared>>>>,
}

impl std::fmt::Debug for SharedScripts {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("SharedScripts").field("instances", &self.len()).finish()
    }
}

impl SharedScripts {
    pub fn new() -> Arc<Self> {
        Arc::new(Self::default())
    }

    /// A handle to `host`'s bridge, made with `make` when the instance has none (its first member,
    /// or every earlier member has gone).
    pub fn join(&self, host: u64, make: impl FnOnce() -> ScriptBridge) -> ScriptHandle {
        let mut m = self.instances.lock().unwrap_or_else(|e| e.into_inner());
        m.retain(|_, w| w.strong_count() > 0);
        if let Some(shared) = m.get(&host).and_then(Weak::upgrade) {
            return ScriptHandle::attach(shared);
        }
        let h = ScriptHandle::solo(make());
        m.insert(host, Arc::downgrade(&h.shared));
        h
    }

    /// The activity `host`'s scripts run.
    pub fn activity(&self, host: u64) -> Option<u16> {
        let shared = self.instances.lock().unwrap_or_else(|e| e.into_inner()).get(&host)?.upgrade()?;
        let s = shared.lock().unwrap_or_else(|e| e.into_inner());
        s.bridge.activity()
    }

    /// How many instances have a bridge now.
    pub fn len(&self) -> usize {
        let m = self.instances.lock().unwrap_or_else(|e| e.into_inner());
        m.values().filter(|w| w.strong_count() > 0).count()
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const A: u64 = 0;
    const B: u64 = 1;

    fn entry(t: &SensorAuthority, block: usize) -> (u8, u16) {
        let e = 4 + 12 * block;
        assert_eq!(t.image[e + 10] == 1, t.changed >> block & 1 == 1 && t.image[e] == 0, "applied: taken away, and only then");
        (t.image[e], u16::from_le_bytes([t.image[e + 8], t.image[e + 9]]))
    }

    #[test]
    fn each_area_has_one_owner_who_hands_it_over_by_leaving_it() {
        let mut areas = Areas::default();
        areas.machines = BTreeMap::from([(A, [0xAA; 8]), (B, [0xBB; 8])]);
        let base = SensorAuthority::join_grant([0xAA; 8], 22);
        assert!(areas.load(1, &base, A) && !areas.load(1, &base, A));
        assert!(areas.settle(&[A, B]).is_empty());
        assert_eq!(areas.table(A), Some(base.clone()), "the first member's table is the one it was sent alone");
        assert_eq!(areas.table(B), None, "the second is granted nothing");

        // Alone in the game: wherever A walks, everything stays its own.
        for area in [7, 8, 7] {
            areas.at.insert(A, area);
            assert!(areas.settle(&[A]).is_empty() && areas.lost.is_empty() && areas.fresh.is_empty());
        }

        // Both in area 7, then A goes on alone: B runs what it is left in.
        areas.at = BTreeMap::from([(A, 7), (B, 7)]);
        assert!(areas.settle(&[A, B]).is_empty());
        assert!(areas.runs_its_area(A) && !areas.runs_its_area(B));
        areas.at.insert(A, 8);
        assert_eq!(areas.settle(&[A, B]), [A, B]);
        let (a, b) = (areas.table(A).unwrap(), areas.table(B).unwrap());
        assert_eq!((entry(&a, 7), entry(&a, 8), entry(&a, WORLD_BLOCK)), ((0, 0), (0xAA, 1), (0xAA, 1)), "taken away");
        assert_eq!((b.changed, entry(&b, 7), entry(&b, 8)), (1 << 7, (0xBB, 2), (0, 0)), "only the area it is in, with its next sequence");
        assert!(areas.runs_its_area(A) && areas.runs_its_area(B));

        // A comes back: B keeps it. B follows to 8, which A left for 7: they swap.
        areas.at.insert(A, 7);
        assert!(areas.settle(&[A, B]).is_empty());
        areas.at.insert(B, 8);
        assert_eq!(areas.settle(&[A, B]).len(), 2);
        assert_eq!((entry(&areas.table(A).unwrap(), 7), entry(&areas.table(B).unwrap(), 8)), ((0xAA, 3), (0xBB, 2)));

        // A had 7 before: its game starts that area's squads anew. B has 8 for the first time.
        assert_eq!(std::mem::take(&mut areas.fresh), BTreeSet::from([A]));

        // B goes on to 7 as A leaves the game; what it lost there is granted while it is elsewhere, and again as it comes.
        areas.at.insert(B, 9);
        areas.settle(&[A, B]);
        assert!(areas.fresh.is_empty());

        // A leaves the game: the rest is B's, the world block too.
        areas.at.remove(&A);
        assert_eq!(areas.settle(&[B]), [B]);
        let b = areas.table(B).unwrap();
        assert!((0..22).chain([WORLD_BLOCK]).all(|i| entry(&b, i).0 == 0xBB));
        areas.at.insert(B, 7);
        assert_eq!(areas.settle(&[B]), [B]);
        assert_eq!(entry(&areas.table(B).unwrap(), 7), (0xBB, entry(&b, 7).1 + 1), "a new number, or its game would not fill the area again");
        assert_eq!(std::mem::take(&mut areas.fresh), BTreeSet::from([B]));
        assert!(areas.settle(&[B]).is_empty(), "once");
        assert!(areas.load(2, &base, B), "another world starts over");
    }

    #[test]
    fn a_player_who_joins_again_is_told_which_areas_another_one_has_now() {
        const AGAIN: u64 = 2;
        let mut areas = Areas::default();
        areas.machines = BTreeMap::from([(A, [0xAA; 8]), (B, [0xBB; 8])]);
        areas.load(1, &SensorAuthority::join_grant([0xAA; 8], 22), A);
        // B is given area 7, then its connection ends and A has that area again.
        areas.at = BTreeMap::from([(A, 8), (B, 7)]);
        areas.settle(&[A, B]);
        areas.at.remove(&B);
        assert_eq!(areas.settle(&[A]), [A]);
        // Somebody new was never granted anything. B on a new connection was, and has it no more.
        areas.machines.insert(AGAIN, [0xCC; 8]);
        areas.joined_again(AGAIN, [0xCC; 8]);
        assert_eq!(areas.table(AGAIN), None);
        areas.machines.insert(AGAIN, [0xBB; 8]);
        areas.joined_again(AGAIN, [0xBB; 8]);
        assert!(areas.settle(&[A, AGAIN]).is_empty());
        let table = areas.table(AGAIN).expect("a table that takes area 7 away");
        assert_eq!((table.changed, entry(&table, 7)), (1 << 7, (0, 0)));
        // It is there again, and A is not: a grant like any other.
        areas.at.insert(AGAIN, 7);
        assert_eq!(areas.settle(&[A, AGAIN]), [A, AGAIN]);
        assert_eq!(entry(&areas.table(AGAIN).unwrap(), 7), (0xBB, 4));
    }
}
