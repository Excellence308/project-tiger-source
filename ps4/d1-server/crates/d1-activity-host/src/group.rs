// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! ⭐ **Several clients in one activity instance**: shared membership, peer slots, entity-index
//! ranges, and physics-host election through the activity host.
//!
//! Until now every activity-host connection was its own instance with one member, the client
//! itself ([`crate::messages::ReplicateMembership::solo`]). Bungie's model is one mission host per
//! fireteam and one bubble host per public instance, each holding every player in it (GDC 2015,
//! notes/d1-gdc2015-activity-hosts.md). This module is that shared instance, keyed by activity
//! host id, behind `D1_AH_SHARED_INSTANCES=1` (off by default; [`GroupLink`] is the hook).
//!
//! ## Who is in which instance
//!
//! A client's `join_request` names the host it is joining at `+0x08`. A client starting an
//! instance names the host it was given (message 7); a client joining another player's instance
//! names that player's host, which it got by id (activity-host request 0x10 with the host id, a
//! join of type 2: the live Restoration capture). So **every connection whose join request names
//! the same host is in the same instance**, and the instance is the [`InstanceGroup`] under that id.
//!
//! ## What each member is told
//!
//! One `replicate_membership` image, the same for everyone (udt 11, `0x5038` bytes):
//!
//! * member slot `i` holds member `i`'s 40-byte identity and 184-byte properties prefix, each
//!   echoed from **that member's own** join request, as the solo membership echoes one;
//! * the occupancy masks (`+0x502C` and the simulation mask `+0x5028`) have bit `i` for each
//!   occupied slot: `FUN_0029FE70` finds the local member by walking the set bits, so each client
//!   finds itself wherever it sits;
//! * `+0x5020`, the acknowledged peer-session host, is the elected physics host's identity;
//! * `+0x00`, the update number, advances on every change ([`InstanceGroup::generation`]): the
//!   client re-reads the membership when it moves (56578 `0x778D60`).
//!
//! ## Entity indices
//!
//! Each live host granted a client 500 indices **by its peer slot**: slot 0 got 0-499, and the
//! second peer of another player's instance got 500-999 (notes/d1-live-captures-2026-11-05.md).
//! [`entity_range`] is that rule. `[I]` the 500: it held for every host in the captures, and the
//! client's own pool is 12,288 (`ENTITY_INDEX_COUNT`), room for the 20 member slots at 500 each
//! only up to slot 24, which the 20-slot cap never reaches.
//!
//! ## The physics host
//!
//! "The activity host arbitrates which console becomes physics host, and every migration goes
//! through it" (GDC 2015). The first member is elected. When the physics host leaves, the member
//! who joined earliest is elected and the change is a [`Migration`], which the instance answers
//! with a reconcile: the new host is sent the current authoritative state. A member may claim
//! the role ([`InstanceGroups::claim_physics_host`]); the claim is granted only when nobody holds
//! it, so the host does not flap between consoles.

use std::collections::{BTreeMap, HashMap};
use std::ops::Range;
use std::sync::{Arc, Mutex};

use crate::entity::{EntitySlotMask, ENTITY_INDEX_COUNT};
use crate::messages::ReplicateMembership as RM;

/// Member slots in a membership image (`11840 / 592`).
pub const MEMBER_CAPACITY: usize = 20;
/// Entity indices granted per peer slot, as every live host did.
pub const ENTITY_INDICES_PER_PEER: usize = 500;
/// Where a `join_request` names the activity host it joins.
pub const JOIN_REQUEST_AH_ID: usize = 0x08;

/// The entity indices of peer slot `slot`.
pub fn entity_range(slot: usize) -> Range<usize> {
    let start = (slot * ENTITY_INDICES_PER_PEER).min(ENTITY_INDEX_COUNT);
    start..(start + ENTITY_INDICES_PER_PEER).min(ENTITY_INDEX_COUNT)
}

/// [`entity_range`] as a mask.
pub fn entity_mask(slot: usize) -> EntitySlotMask {
    let mut m = EntitySlotMask::empty();
    for i in entity_range(slot) {
        m.set(i);
    }
    m
}

/// The host a join request names, if it names one.
pub fn requested_host(join_request_image: &[u8]) -> Option<u64> {
    let b = join_request_image.get(JOIN_REQUEST_AH_ID..JOIN_REQUEST_AH_ID + 8)?;
    Some(u64::from_le_bytes(b.try_into().ok()?)).filter(|&h| h != 0)
}

/// A peer's 40-byte identity; its first 8 bytes are the machine id the client matches peers by.
pub type Identity = [u8; RM::IDENTITY_SIZE];

/// The identities of a `{i32 count; identity[20]}` list in a decoded struct.
pub fn identities(image: &[u8], count_at: usize, list_at: usize) -> Vec<Identity> {
    let count = image.get(count_at..count_at + 4).map_or(0, |b| i32::from_le_bytes(b.try_into().unwrap()));
    (0..count.clamp(0, MEMBER_CAPACITY as i32) as usize)
        .filter_map(|i| image.get(list_at + i * RM::IDENTITY_SIZE..list_at + (i + 1) * RM::IDENTITY_SIZE))
        .map(|b| b.try_into().unwrap())
        .collect()
}

/// One member of a shared instance.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Member {
    /// The connection (the listener numbers them).
    pub conn: u64,
    pub slot: usize,
    pub identity: [u8; RM::IDENTITY_SIZE],
    pub properties: Vec<u8>,
    joined: u64,
    /// It has reported the area it is in ([`GroupLink::arrived`]).
    in_world: bool,
    /// Kill reports from this group's physics host, consumed by this connection.
    step_kills: u32,
}

impl Member {
    pub fn account(&self) -> u64 {
        u64::from_le_bytes(self.identity[0x10..0x18].try_into().unwrap())
    }

    pub fn character(&self) -> u64 {
        u64::from_le_bytes(self.identity[0x18..0x20].try_into().unwrap())
    }

    pub fn fireteam(&self) -> u64 {
        u64::from_le_bytes(self.properties[0xA0..0xA8].try_into().unwrap())
    }
}

/// What one member's connection knows of the area it is in or heading to: its part of the shared
/// region table.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RegionView {
    pub region: u32,
    /// The client's own transition token for it; the record carries one per peer slot.
    pub token: u8,
    /// The area the client stands in while `region` is the one it is heading for, with the token it
    /// entered with. The live host kept that record next to the target's (captures, 5 November).
    pub standing: Option<(u32, u8)>,
    pub public: bool,
    pub threshold: bool,
    /// `(region, session, host)`: the public sessions this client reported.
    pub sessions: Vec<(u32, Vec<u8>, u64)>,
}

impl RegionView {
    fn token_in(&self, region: u32) -> Option<u8> {
        if self.region == region {
            return Some(self.token);
        }
        self.standing.filter(|s| s.0 == region).map(|s| s.1)
    }
}

/// A physics-host change.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Migration {
    pub from: Option<usize>,
    pub to: Option<usize>,
}

/// One shared instance.
#[derive(Debug, Clone, Default)]
pub struct InstanceGroup {
    members: BTreeMap<usize, Member>,
    /// Places held for peers the session host announced and that have not joined yet.
    reserved: BTreeMap<usize, Identity>,
    views: BTreeMap<usize, RegionView>,
    physics_host: Option<usize>,
    generation: u64,
    next_join: u64,
    /// The activity its startup request launched and the one named beside it.
    launched: Option<(u16, u16)>,
    /// The cinematic activity played here and the last of its scene steps a member finished or
    /// skipped: that scene is over for every member.
    cinematic_over: Option<(u32, usize)>,
}

impl InstanceGroup {
    pub fn members(&self) -> impl Iterator<Item = &Member> {
        self.members.values()
    }

    pub fn len(&self) -> usize {
        self.members.len()
    }

    pub fn is_empty(&self) -> bool {
        self.members.is_empty()
    }

    pub fn physics_host(&self) -> Option<usize> {
        self.physics_host
    }

    /// Advances on every membership or host change.
    pub fn generation(&self) -> u64 {
        self.generation
    }

    fn free_slot(&self) -> Option<usize> {
        (0..MEMBER_CAPACITY).find(|s| !self.members.contains_key(s) && !self.reserved.contains_key(s))
    }

    fn elect_earliest(&mut self) -> Migration {
        let from = self.physics_host;
        self.physics_host = self.members.values().min_by_key(|m| m.joined).map(|m| m.slot);
        Migration { from, to: self.physics_host }
    }

    /// ⭐ Write this instance's members into a membership image built for one of them (the solo
    /// image: its own identity in slot 0). Everything outside the member array, the masks and the
    /// host acknowledgement is left as the caller built it.
    pub fn compose(&self, image: &mut [u8]) -> bool {
        if image.len() < RM::STRUCT_SIZE {
            return false;
        }
        let array = RM::MEMBERS..RM::MEMBERS + MEMBER_CAPACITY * RM::MEMBER_STRIDE;
        image[array].fill(0);
        let (mut mask, mut in_world) = (0u32, 0u32);
        for m in self.members.values() {
            let base = RM::MEMBERS + m.slot * RM::MEMBER_STRIDE;
            image[base..base + RM::IDENTITY_SIZE].copy_from_slice(&m.identity);
            let p = base + RM::MEMBER_PROPERTIES;
            image[p..p + m.properties.len()].copy_from_slice(&m.properties);
            mask |= 1 << m.slot;
            in_world |= u32::from(m.in_world) << m.slot;
        }
        // A held place is listed by identity only: the session host lets a peer start its own
        // join once it finds that identity here (`0x75A520`).
        let mut listed = mask;
        for (slot, id) in &self.reserved {
            let base = RM::MEMBERS + slot * RM::MEMBER_STRIDE;
            image[base..base + RM::IDENTITY_SIZE].copy_from_slice(id);
            listed |= 1 << slot;
        }
        image[RM::SIMULATION_OCCUPANCY_MASK..RM::SIMULATION_OCCUPANCY_MASK + 4].copy_from_slice(&mask.to_le_bytes());
        image[RM::OCCUPANCY_MASK..RM::OCCUPANCY_MASK + 4].copy_from_slice(&listed.to_le_bytes());
        image[RM::IN_WORLD_MASK..RM::IN_WORLD_MASK + 4].copy_from_slice(&in_world.to_le_bytes());
        let ack = RM::ACKNOWLEDGED_SESSION_HOST;
        match self.physics_host.and_then(|s| self.members.get(&s)) {
            Some(h) => image[ack..ack + 8].copy_from_slice(&h.identity[..8]),
            None => image[ack..ack + 8].fill(0),
        }
        true
    }
}

impl InstanceGroup {
    /// The region table every member gets: one record per area any of them is in, each with the
    /// transition token of every member there at that member's slot (`0x7775B0` compares its own),
    /// one ambassador, and the public session whichever member reported. A single member in slot 0
    /// keeps the record its connection built.
    pub fn compose_regions(&self, image: &mut [u8], ambassadors: bool) {
        if image.len() < RM::STRUCT_SIZE || self.views.is_empty() || (self.members.len() == 1 && self.members.contains_key(&0)) {
            return;
        }
        crate::public_host::clear_region_records(image);
        let mut regions: Vec<u32> = Vec::new();
        for region in self.views.values().flat_map(|v| [Some(v.region), v.standing.map(|s| s.0)]).flatten() {
            if !regions.contains(&region) {
                regions.push(region);
            }
        }
        for (i, region) in regions.into_iter().take(RM::PAH_REGION_CAPACITY).enumerate() {
            let at = RM::PAH_REGIONS + i * RM::PAH_REGION_STRIDE;
            let record = &mut image[at..at + RM::PAH_REGION_STRIDE];
            record.fill(0);
            record[RM::PAH_REGION_ID..RM::PAH_REGION_ID + 4].copy_from_slice(&region.to_le_bytes());
            let here: Vec<(usize, &RegionView)> = self.views.iter().filter(|(_, v)| v.token_in(region).is_some()).map(|(s, v)| (*s, v)).collect();
            for (slot, v) in &here {
                record[RM::PAH_PEER_TOKENS + slot] = v.token_in(region).unwrap_or(0);
            }
            // The member that opened the public session stays its ambassador.
            let opened = |v: &RegionView| v.sessions.iter().any(|s| s.0 == region);
            let Some((ambassador, lead)) = here.iter().find(|(_, v)| opened(v)).or(here.first()) else { continue };
            RM::apply_region_flags(record, *ambassador, ambassadors, here.iter().any(|(_, v)| v.public && v.region == region || opened(v)));
            record[RM::PAH_REGION_THRESHOLD] = u8::from(lead.threshold && lead.region == region);
            if let Some((_, session, host)) = self.views.values().flat_map(|v| &v.sessions).find(|s| s.0 == region) {
                if session.len() == RM::PAH_ADVERTISED_SESSION_LEN {
                    record[RM::PAH_ADVERTISED_SESSION..RM::PAH_ADVERTISED_SESSION + session.len()].copy_from_slice(session);
                    record[RM::PAH_ADVERTISED_HOST..RM::PAH_ADVERTISED_HOST + 8].copy_from_slice(&host.to_le_bytes());
                }
            }
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum GroupError {
    /// The join request is too short to carry an identity and properties.
    ShortJoinRequest(usize),
    /// All 20 member slots are taken.
    Full { host: u64 },
}

impl std::fmt::Display for GroupError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::ShortJoinRequest(n) => write!(f, "a {n}-byte join request carries no identity and properties"),
            Self::Full { host } => write!(f, "activity host {host:#018x} has all {MEMBER_CAPACITY} member slots taken"),
        }
    }
}

impl std::error::Error for GroupError {}

/// What a join gave the member.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Joined {
    pub slot: usize,
    pub physics_host: Option<usize>,
    pub generation: u64,
    /// Set when this join elected a physics host (the instance was empty).
    pub migration: Option<Migration>,
}

/// Every shared instance, by activity host id.
#[derive(Debug, Default)]
pub struct InstanceGroups {
    groups: HashMap<u64, InstanceGroup>,
}

pub type SharedGroups = Arc<Mutex<InstanceGroups>>;

impl InstanceGroups {
    pub fn shared() -> SharedGroups {
        Arc::new(Mutex::new(Self::default()))
    }

    pub fn get(&self, host: u64) -> Option<&InstanceGroup> {
        self.groups.get(&host)
    }

    /// `conn` joins `host` with its join request. A connection joining again (a re-join on the
    /// same connection) keeps its slot and refreshes its identity.
    pub fn join(&mut self, host: u64, conn: u64, join_request_image: &[u8]) -> Result<Joined, GroupError> {
        let id = join_request_image
            .get(RM::JOIN_REQUEST_IDENTITY..RM::JOIN_REQUEST_IDENTITY + RM::IDENTITY_SIZE)
            .ok_or(GroupError::ShortJoinRequest(join_request_image.len()))?;
        let props = join_request_image
            .get(RM::JOIN_REQUEST_PROPERTIES..RM::JOIN_REQUEST_PROPERTIES + RM::PROPERTIES_PREFIX_SIZE)
            .ok_or(GroupError::ShortJoinRequest(join_request_image.len()))?;
        let g = self.groups.entry(host).or_default();
        let slot = match g.members.values().find(|m| m.conn == conn).map(|m| m.slot) {
            Some(s) => s,
            None => g
                .reserved
                .iter()
                .find(|(_, r)| r[..8] == id[..8])
                .map(|(s, _)| *s)
                .or_else(|| g.free_slot())
                .ok_or(GroupError::Full { host })?,
        };
        g.reserved.remove(&slot);
        let joined = match g.members.get(&slot) {
            Some(m) => m.joined,
            None => {
                g.next_join += 1;
                g.next_join
            }
        };
        g.members.insert(slot, Member { conn, slot, identity: id.try_into().unwrap(), properties: props.to_vec(), joined, in_world: false, step_kills: 0 });
        let migration = if g.physics_host.is_none() { Some(g.elect_earliest()) } else { None };
        g.generation += 1;
        Ok(Joined { slot, physics_host: g.physics_host, generation: g.generation, migration })
    }

    /// Hold a place for each of `peers` that has none. `fresh` (a new startup of `host`) first drops
    /// the places an earlier startup held.
    pub fn reserve(&mut self, host: u64, peers: &[Identity], fresh: bool) {
        let g = self.groups.entry(host).or_default();
        if fresh {
            g.reserved.clear();
        }
        for id in peers {
            let known = g.members.values().any(|m| m.identity[..8] == id[..8]) || g.reserved.values().any(|r| r[..8] == id[..8]);
            if let Some(slot) = (!known).then(|| g.free_slot()).flatten() {
                g.reserved.insert(slot, *id);
                g.generation += 1;
            }
        }
    }

    /// Give up the place held for the machine id `peer`. A peer that joined keeps its slot.
    pub fn release(&mut self, host: u64, peer: [u8; 8]) {
        if let Some(g) = self.groups.get_mut(&host) {
            let before = g.reserved.len();
            g.reserved.retain(|_, r| r[..8] != peer);
            g.generation += u64::from(g.reserved.len() != before);
        }
    }

    /// `conn` left `host`. Returns the migration if it was the physics host. An emptied instance
    /// is forgotten (its scripts' state belongs to the instance, which reconciles a new arrival).
    pub fn leave(&mut self, host: u64, conn: u64) -> Option<Migration> {
        let g = self.groups.get_mut(&host)?;
        let slot = g.members.values().find(|m| m.conn == conn)?.slot;
        g.members.remove(&slot);
        g.views.remove(&slot);
        g.generation += 1;
        let migration = (g.physics_host == Some(slot)).then(|| g.elect_earliest());
        if g.members.is_empty() {
            self.groups.remove(&host);
        }
        migration
    }

    /// A member claims the physics host role. Granted only when no member holds it.
    pub fn claim_physics_host(&mut self, host: u64, conn: u64) -> bool {
        let Some(g) = self.groups.get_mut(&host) else { return false };
        let Some(slot) = g.members.values().find(|m| m.conn == conn).map(|m| m.slot) else { return false };
        match g.physics_host {
            Some(s) if s == slot => true,
            Some(s) if g.members.contains_key(&s) => false,
            _ => {
                g.physics_host = Some(slot);
                g.generation += 1;
                true
            }
        }
    }

    /// The activity host moves the role (a migration it decided, e.g. the host's link degraded).
    pub fn elect(&mut self, host: u64, slot: usize) -> Option<Migration> {
        let g = self.groups.get_mut(&host)?;
        if !g.members.contains_key(&slot) || g.physics_host == Some(slot) {
            return None;
        }
        let from = g.physics_host.replace(slot);
        g.generation += 1;
        Some(Migration { from, to: Some(slot) })
    }

    pub fn compose(&self, host: u64, image: &mut [u8]) -> bool {
        self.groups.get(&host).is_some_and(|g| g.compose(image))
    }

    pub fn generation(&self, host: u64) -> u64 {
        self.groups.get(&host).map_or(0, |g| g.generation)
    }

    /// The peer list: `(slot, conn, account, is physics host)`.
    pub fn peers(&self, host: u64) -> Vec<(usize, u64, u64, bool)> {
        self.groups
            .get(&host)
            .map(|g| g.members.values().map(|m| (m.slot, m.conn, m.account(), g.physics_host == Some(m.slot))).collect())
            .unwrap_or_default()
    }
}

/// ⭐ **The hook**: one connection's link to the shared instances. Leaving happens on drop, so a
/// closed connection always leaves its instance.
#[derive(Debug)]
pub struct GroupLink {
    groups: SharedGroups,
    conn: u64,
    host: Option<u64>,
    slot: Option<usize>,
    seen_generation: u64,
}

impl GroupLink {
    pub fn new(groups: SharedGroups, conn: u64) -> Self {
        Self { groups, conn, host: None, slot: None, seen_generation: 0 }
    }

    fn lock(&self) -> std::sync::MutexGuard<'_, InstanceGroups> {
        self.groups.lock().unwrap_or_else(|e| e.into_inner())
    }

    /// Join the instance the request names (else `own_host`). Returns the host joined.
    pub fn join(&mut self, own_host: u64, join_request_image: &[u8]) -> Result<(u64, Joined), GroupError> {
        let host = requested_host(join_request_image).unwrap_or(own_host);
        if let Some(old) = self.host.filter(|h| *h != host) {
            self.lock().leave(old, self.conn);
        }
        let j = self.lock().join(host, self.conn, join_request_image)?;
        self.host = Some(host);
        self.slot = Some(j.slot);
        self.seen_generation = j.generation;
        Ok((host, j))
    }

    pub fn host(&self) -> Option<u64> {
        self.host
    }

    /// The startup request for `host` announced these peers ([`InstanceGroups::reserve`]).
    pub fn reserve_startup(&self, host: u64, peers: &[Identity]) {
        self.lock().reserve(host, peers, true);
    }

    /// What the startup request for `host` launched: an activity and the map named beside it.
    pub fn launch(&self, host: u64, activity: u16, map: u16) {
        let mut groups = self.lock();
        let g = groups.groups.entry(host).or_default();
        g.launched = Some((activity, map));
        g.cinematic_over = None;
    }

    /// This member finished or skipped the scene that step `step` of the cinematic `activity` waits for.
    pub fn end_cinematic(&self, activity: u32, step: usize) {
        let Some(host) = self.host else { return };
        if let Some(g) = self.lock().groups.get_mut(&host) {
            if !matches!(g.cinematic_over, Some((a, s)) if a == activity && s >= step) {
                g.cinematic_over = Some((activity, step));
            }
        }
    }

    /// Whether a member finished or skipped that scene, or a later one.
    pub fn cinematic_over(&self, activity: u32, step: usize) -> bool {
        self.host.is_some_and(|h| {
            self.lock().get(h).and_then(|g| g.cinematic_over).is_some_and(|(a, s)| a == activity && s >= step)
        })
    }

    /// The activity the startup request for `host` launched.
    pub fn launched_activity(&self, host: u64) -> Option<u16> {
        self.lock().get(host)?.launched.map(|l| l.0)
    }

    /// The map the startup request for `host` named beside `activity`.
    pub fn launched_map(&self, host: u64, activity: u16) -> Option<u16> {
        self.lock().get(host)?.launched.filter(|l| l.0 == activity).map(|l| l.1)
    }

    /// udt 12 `request_peer_reservation` (`{u32, u32, i32 count @8, identity[20] @0x10}`,
    /// `0x29A760`) and udt 13 `release_peer_reservation` (the machine id at `+8`, `0x29A990`).
    pub fn on_reservation_message(&self, udt: u32, image: &[u8]) {
        let Some(host) = self.host else { return };
        if udt == crate::protocol::UDT_REQUEST_PEER_RESERVATION {
            self.lock().reserve(host, &identities(image, 8, 0x10), false);
        } else if let Some(peer) = image.get(8..16) {
            self.lock().release(host, peer.try_into().unwrap());
        }
    }

    pub fn slot(&self) -> Option<usize> {
        self.slot
    }

    /// Rewrite a membership image with the whole instance.
    pub fn compose(&self, image: &mut [u8]) -> bool {
        self.host.is_some_and(|h| self.lock().compose(h, image))
    }

    /// Whether the instance changed since this connection last published its membership.
    pub fn take_changed(&mut self) -> bool {
        let Some(h) = self.host else { return false };
        let g = self.lock().generation(h);
        let changed = g != self.seen_generation;
        self.seen_generation = g;
        changed
    }

    /// udt 22 `client_identity_update`: this member's identity again. A game joins a shared area
    /// before its fireteam id is known (zero in the join) and sends it here. The session host's
    /// player watcher (56578 `0xBA6830`) takes back a fireteam member only once that id, at properties
    /// `+0xA0`, is set (`0x75F210`); until then the member stays "left" there.
    pub fn on_identity_update(&self, image: &[u8]) {
        let (Some(host), Some(slot), Some(id)) = (self.host, self.slot, image.get(..RM::IDENTITY_SIZE)) else { return };
        let mut groups = self.lock();
        let Some(g) = groups.groups.get_mut(&host) else { return };
        if let Some(m) = g.members.get_mut(&slot).filter(|m| m.identity[..8] == id[..8] && m.identity != *id) {
            if m.identity[0x18..0x20] != id[0x18..0x20] {
                m.step_kills = 0;
            }
            m.identity.copy_from_slice(id);
            m.properties[0xA0..0xA8].copy_from_slice(&id[0x20..0x28]);
            g.generation += 1;
        }
    }

    /// This member reported an area it is in. The live hosts set its bit in the membership's
    /// in-world mask with their next update after that report (nine joins in four captured
    /// sessions, 0.4 to 1.7 s later); the games send each other entities only then.
    pub fn arrived(&self) {
        let (Some(host), Some(slot)) = (self.host, self.slot) else { return };
        let mut groups = self.lock();
        let Some(g) = groups.groups.get_mut(&host) else { return };
        if let Some(m) = g.members.get_mut(&slot).filter(|m| !m.in_world) {
            m.in_world = true;
            g.generation += 1;
        }
    }

    /// Share this member's area with the others, who re-publish when it changed.
    pub fn share_region(&self, view: Option<RegionView>) {
        let (Some(host), Some(slot)) = (self.host, self.slot) else { return };
        let mut groups = self.lock();
        let Some(g) = groups.groups.get_mut(&host) else { return };
        if g.views.get(&slot) == view.as_ref() {
            return;
        }
        match view {
            Some(v) => g.views.insert(slot, v),
            None => g.views.remove(&slot),
        };
        g.generation += u64::from(g.members.len() > 1);
    }

    pub fn compose_regions(&self, image: &mut [u8]) {
        let ambassadors = std::env::var("D1_AH_PUBLIC_AMBASSADOR").is_ok_and(|v| v == "1");
        let groups = self.lock();
        if let Some(g) = self.host.and_then(|h| groups.get(h)) {
            g.compose_regions(image, ambassadors);
        }
    }

    /// Only the elected physics host reports another member's kills. Resolve
    /// under the membership lock so a migration or slot reuse cannot redirect XP.
    pub(crate) fn report_step_kills(&self, player: [u8; 8], kills: u32) {
        let mut groups = self.lock();
        let Some(g) = self.host.and_then(|h| groups.groups.get_mut(&h)) else { return };
        if self.slot.is_none() || g.physics_host != self.slot { return; }
        if let Some(m) = g.members.values_mut().find(|m| m.conn != self.conn
            && crate::scoreboard_rows::native_identity(&m.identity) == Some(player))
        {
            m.step_kills = m.step_kills.saturating_add(kills);
        }
    }

    pub(crate) fn take_step_kills(&self, player: [u8; 8]) -> u32 {
        let mut groups = self.lock();
        let Some(g) = self.host.and_then(|h| groups.groups.get_mut(&h)) else { return 0 };
        self.slot.and_then(|s| g.members.get_mut(&s))
            .filter(|m| m.conn == self.conn && crate::scoreboard_rows::native_identity(&m.identity) == Some(player))
            .map_or(0, |m| std::mem::take(&mut m.step_kills))
    }

    pub fn is_physics_host(&self) -> bool {
        match (self.host, self.slot) {
            (Some(h), Some(s)) => self.lock().get(h).and_then(InstanceGroup::physics_host) == Some(s),
            _ => false,
        }
    }

    pub fn peers(&self) -> Vec<(usize, u64, u64, bool)> {
        self.host.map(|h| self.lock().peers(h)).unwrap_or_default()
    }
}

impl Drop for GroupLink {
    fn drop(&mut self) {
        if let Some(h) = self.host {
            let m = self.lock().leave(h, self.conn);
            tracing::info!("shared instance {h:#018x}: connection {} left{}", self.conn,
                m.map(|m| format!(", physics host {:?} -> {:?}", m.from, m.to)).unwrap_or_default());
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A synthetic join request: identity `{machine, player, account, character, fireteam}` at
    /// `+0x10`, properties at `+0x38` with the fireteam id at `+0xA0`, the host at `+0x08`.
    fn join_request(host: u64, account: u64, fireteam: u64) -> Vec<u8> {
        let mut b = vec![0u8; 0x100];
        b[0..4].copy_from_slice(&(account as u32).to_le_bytes());
        b[8..16].copy_from_slice(&host.to_le_bytes());
        b[0x10..0x18].copy_from_slice(&(account ^ 0x5555).to_le_bytes()); // machine
        b[0x18..0x20].copy_from_slice(&(account ^ 0xAAAA).to_le_bytes()); // player
        b[0x20..0x28].copy_from_slice(&account.to_le_bytes());
        b[0x28..0x30].copy_from_slice(&(account + 0x100).to_le_bytes());
        b[0x30..0x38].copy_from_slice(&fireteam.to_le_bytes());
        b[0x38] = 3;
        b[0x38 + 0xA0..0x38 + 0xA8].copy_from_slice(&fireteam.to_le_bytes());
        b
    }

    const HOST: u64 = 0xD1A0_0000_0000_0001;

    fn solo_image(req: &[u8]) -> Vec<u8> {
        RM::solo(req).unwrap().image
    }

    fn member_account(image: &[u8], slot: usize) -> u64 {
        let o = RM::MEMBERS + slot * RM::MEMBER_STRIDE + 0x10;
        u64::from_le_bytes(image[o..o + 8].try_into().unwrap())
    }

    fn mask(image: &[u8], at: usize) -> u32 {
        u32::from_le_bytes(image[at..at + 4].try_into().unwrap())
    }

    #[test]
    fn two_clients_in_one_instance_see_the_same_membership() {
        let groups = InstanceGroups::shared();
        let ra = join_request(HOST, 0xA, 0xF17E_0000_0000_0001);
        let rb = join_request(HOST, 0xB, 0xF17E_0000_0000_0001);
        let mut a = GroupLink::new(groups.clone(), 1);
        let mut b = GroupLink::new(groups.clone(), 2);
        let (ha, ja) = a.join(0x1111, &ra).unwrap();
        let (hb, jb) = b.join(0x2222, &rb).unwrap();
        assert_eq!((ha, hb), (HOST, HOST), "both named the same host, so they share it");
        assert_eq!((ja.slot, jb.slot), (0, 1));
        assert!(a.is_physics_host() && !b.is_physics_host());
        let mut ia = solo_image(&ra);
        let mut ib = solo_image(&rb);
        assert!(a.compose(&mut ia) && b.compose(&mut ib));
        assert_eq!(ia, ib, "one membership, the same bytes for every member");
        assert_eq!((member_account(&ia, 0), member_account(&ia, 1)), (0xA, 0xB));
        assert_eq!(mask(&ia, RM::OCCUPANCY_MASK), 0b11);
        assert_eq!(mask(&ia, RM::SIMULATION_OCCUPANCY_MASK), 0b11);
        assert_eq!(&ia[RM::ACKNOWLEDGED_SESSION_HOST..RM::ACKNOWLEDGED_SESSION_HOST + 8], &ra[0x10..0x18], "A's identity: the physics host");
        // Each member's own fireteam id travels in its own properties.
        let fo = RM::MEMBERS + RM::MEMBER_STRIDE + RM::MEMBER_PROPERTIES + 0xA0;
        assert_eq!(u64::from_le_bytes(ia[fo..fo + 8].try_into().unwrap()), 0xF17E_0000_0000_0001);
        // A saw B arrive.
        assert!(a.take_changed());
        assert!(!a.take_changed());
        assert_eq!(a.peers().len(), 2);
    }

    #[test]
    fn an_identity_update_fills_in_the_fireteam_id_for_everyone() {
        let groups = InstanceGroups::shared();
        let (ra, rb) = (join_request(HOST, 0xA, 0), join_request(HOST, 0xB, 0));
        let (mut a, mut b) = (GroupLink::new(groups.clone(), 1), GroupLink::new(groups.clone(), 2));
        a.join(0, &ra).unwrap();
        b.join(0, &rb).unwrap();
        a.take_changed();
        let update = join_request(HOST, 0xB, 0xF17E)[0x10..0x38].to_vec();
        b.on_identity_update(&update);
        let mut image = solo_image(&ra);
        assert!(a.take_changed() && a.compose(&mut image));
        let member = &image[RM::MEMBERS + RM::MEMBER_STRIDE..];
        assert_eq!(member[..RM::IDENTITY_SIZE], update[..]);
        let fo = RM::MEMBER_PROPERTIES + 0xA0;
        assert_eq!(member[fo..fo + 8], 0xF17E_u64.to_le_bytes());
        // Sent again, short, or naming another machine: nothing changes.
        b.on_identity_update(&update);
        b.on_identity_update(&update[..8]);
        b.on_identity_update(&join_request(HOST, 0xC, 1)[0x10..0x38]);
        assert!(!a.take_changed());
    }

    #[test]
    fn a_member_is_in_the_world_once_it_reports_its_area() {
        let groups = InstanceGroups::shared();
        let (ra, rb) = (join_request(HOST, 0xA, 1), join_request(HOST, 0xB, 1));
        let (mut a, mut b) = (GroupLink::new(groups.clone(), 1), GroupLink::new(groups.clone(), 2));
        a.join(0, &ra).unwrap();
        b.join(0, &rb).unwrap();
        a.take_changed();
        let mut image = solo_image(&ra);
        a.arrived();
        assert!(a.take_changed() && a.compose(&mut image));
        assert_eq!(mask(&image, RM::IN_WORLD_MASK), 0b01);
        a.arrived();
        assert!(!a.take_changed(), "one report is enough");
        b.arrived();
        assert!(a.take_changed() && a.compose(&mut image));
        assert_eq!(mask(&image, RM::IN_WORLD_MASK), 0b11);
        // Joining again starts over.
        b.join(0, &rb).unwrap();
        assert!(a.compose(&mut image));
        assert_eq!(mask(&image, RM::IN_WORLD_MASK), 0b01);
    }

    #[test]
    fn an_announced_peer_is_listed_before_it_joins_and_takes_its_place() {
        let groups = InstanceGroups::shared();
        let (ra, rb) = (join_request(HOST, 0xA, 1), join_request(HOST, 0xB, 1));
        let id = |r: &[u8]| -> Identity { r[0x10..0x38].try_into().unwrap() };
        let mut a = GroupLink::new(groups.clone(), 1);
        a.reserve_startup(HOST, &[id(&ra), id(&rb)]);
        a.launch(HOST, 410, 131);
        let other = GroupLink::new(groups.clone(), 9);
        assert_eq!((other.launched_map(HOST, 410), other.launched_map(HOST, 401)), (Some(131), None), "every member learns the map");
        assert_eq!(a.join(0, &ra).unwrap().1.slot, 0);
        let mut image = solo_image(&ra);
        assert!(a.compose(&mut image));
        assert_eq!(mask(&image, RM::OCCUPANCY_MASK), 0b11, "B is listed");
        assert_eq!(mask(&image, RM::SIMULATION_OCCUPANCY_MASK), 0b01, "and not simulated yet");
        assert_eq!(member_account(&image, 1), 0xB);
        // A stranger does not take B's place; B does.
        let mut c = GroupLink::new(groups.clone(), 3);
        assert_eq!(c.join(0, &join_request(HOST, 0xC, 2)).unwrap().1.slot, 2);
        let mut b = GroupLink::new(groups.clone(), 2);
        assert_eq!(b.join(0, &rb).unwrap().1.slot, 1);
        // udt 12 holds another place, udt 13 gives it up again.
        let d = id(&join_request(HOST, 0xD, 1));
        let mut ask = vec![0u8; 0x330];
        ask[8] = 1;
        ask[0x10..0x38].copy_from_slice(&d);
        a.on_reservation_message(12, &ask);
        assert!(a.compose(&mut image));
        assert_eq!(mask(&image, RM::OCCUPANCY_MASK), 0b1111);
        let mut release = vec![0u8; 0x10];
        release[8..].copy_from_slice(&d[..8]);
        a.on_reservation_message(13, &release);
        assert!(a.compose(&mut image));
        assert_eq!(mask(&image, RM::OCCUPANCY_MASK), 0b111);
    }

    #[test]
    fn members_share_one_region_table_with_a_token_each() {
        let groups = InstanceGroups::shared();
        let (mut a, mut b) = (GroupLink::new(groups.clone(), 1), GroupLink::new(groups.clone(), 2));
        let ra = join_request(HOST, 0xA, 1);
        a.join(0, &ra).unwrap();
        let session = vec![7u8; RM::PAH_ADVERTISED_SESSION_LEN];
        let mut view = RegionView { region: 56, token: 3, standing: None, public: true, threshold: true, sessions: vec![(56, session.clone(), 0x33)] };
        a.share_region(Some(view.clone()));
        let untouched = solo_image(&ra);
        let mut image = untouched.clone();
        a.compose_regions(&mut image);
        assert_eq!(image, untouched, "a player alone keeps the record their connection built");

        b.join(0, &join_request(HOST, 0xB, 1)).unwrap();
        assert!(a.take_changed());
        b.share_region(Some(RegionView { region: 56, token: 1, standing: None, public: true, threshold: false, sessions: vec![] }));
        assert!(a.take_changed(), "A re-publishes when B's area changes");
        groups.lock().unwrap().get(HOST).unwrap().compose_regions(&mut image, true);
        let record = |image: &[u8], i: usize| image[RM::PAH_REGIONS + i * RM::PAH_REGION_STRIDE..][..RM::PAH_REGION_STRIDE].to_vec();
        let id = |r: &[u8]| u32::from_le_bytes(r[..4].try_into().unwrap());
        let r = record(&image, 0);
        assert_eq!((id(&r), &r[RM::PAH_PEER_TOKENS..RM::PAH_PEER_TOKENS + 2]), (56, &[3u8, 1][..]));
        assert_eq!((r[RM::PAH_AMBASSADOR_PEER], r[RM::PAH_REGION_PUBLIC], r[RM::PAH_REGION_THRESHOLD]), (0, 1, 1));
        assert_eq!(r[RM::PAH_ADVERTISED_SESSION..][..session.len()], session[..], "B is told the session A opened");
        assert_eq!(r[RM::PAH_ADVERTISED_HOST], 0x33);
        assert_eq!(id(&record(&image, 1)), u32::MAX);

        // A heads for 48 and still stands in 56: 56 keeps both tokens and the session.
        a.share_region(Some(RegionView { region: 48, token: 4, standing: Some((56, 3)), ..view.clone() }));
        groups.lock().unwrap().get(HOST).unwrap().compose_regions(&mut image, true);
        let (first, second) = (record(&image, 0), record(&image, 1));
        assert_eq!((id(&first), id(&second)), (48, 56));
        assert_eq!((first[RM::PAH_PEER_TOKENS], first[RM::PAH_PEER_TOKENS + 1]), (4, 0));
        assert_eq!(second[RM::PAH_PEER_TOKENS..][..2], [3, 1]);
        assert_eq!((second[RM::PAH_REGION_PUBLIC], second[RM::PAH_ADVERTISED_HOST]), (1, 0x33));

        // A moves on: two records, and B's area keeps the session A left open.
        view.region = 48;
        a.share_region(Some(view));
        groups.lock().unwrap().get(HOST).unwrap().compose_regions(&mut image, true);
        let (first, second) = (record(&image, 0), record(&image, 1));
        assert_eq!((id(&first), id(&second), id(&record(&image, 2))), (48, 56, u32::MAX));
        assert_eq!((second[RM::PAH_PEER_TOKENS], second[RM::PAH_PEER_TOKENS + 1], second[RM::PAH_AMBASSADOR_PEER]), (0, 1, 1));
        assert_eq!(second[RM::PAH_ADVERTISED_HOST], 0x33);
    }

    #[test]
    fn a_leaving_physics_host_migrates_to_the_earliest_member_and_the_slot_is_reused() {
        let groups = InstanceGroups::shared();
        let mut a = GroupLink::new(groups.clone(), 1);
        let mut b = GroupLink::new(groups.clone(), 2);
        let mut c = GroupLink::new(groups.clone(), 3);
        a.join(0, &join_request(HOST, 0xA, 1)).unwrap();
        b.join(0, &join_request(HOST, 0xB, 1)).unwrap();
        c.join(0, &join_request(HOST, 0xC, 2)).unwrap();
        let before = groups.lock().unwrap().generation(HOST);
        drop(a);
        assert_eq!(groups.lock().unwrap().get(HOST).unwrap().physics_host(), Some(1), "B joined next");
        assert!(groups.lock().unwrap().generation(HOST) > before);
        assert!(b.is_physics_host() && b.take_changed() && c.take_changed());
        // A reconnects: a new connection, the free slot 0, and no host change.
        let mut a2 = GroupLink::new(groups.clone(), 4);
        let (_, j) = a2.join(0, &join_request(HOST, 0xA, 1)).unwrap();
        assert_eq!((j.slot, j.physics_host, j.migration), (0, Some(1), None));
        let mut img = solo_image(&join_request(HOST, 0xA, 1));
        a2.compose(&mut img);
        assert_eq!(mask(&img, RM::OCCUPANCY_MASK), 0b111);
        assert_eq!(&img[RM::ACKNOWLEDGED_SESSION_HOST..RM::ACKNOWLEDGED_SESSION_HOST + 8], &join_request(HOST, 0xB, 1)[0x10..0x18]);
        drop((b, c, a2));
        assert!(groups.lock().unwrap().get(HOST).is_none(), "an empty instance is forgotten");
    }

    #[test]
    fn claims_are_granted_only_to_an_unheld_role_and_the_host_may_elect() {
        let mut g = InstanceGroups::default();
        g.join(HOST, 1, &join_request(HOST, 0xA, 1)).unwrap();
        g.join(HOST, 2, &join_request(HOST, 0xB, 1)).unwrap();
        assert!(!g.claim_physics_host(HOST, 2), "A holds it");
        assert!(g.claim_physics_host(HOST, 1));
        assert_eq!(g.elect(HOST, 1), Some(Migration { from: Some(0), to: Some(1) }));
        assert_eq!(g.elect(HOST, 1), None);
        assert_eq!(g.leave(HOST, 2), Some(Migration { from: Some(1), to: Some(0) }));
        assert!(!g.claim_physics_host(0x9, 1));
    }

    #[test]
    fn different_hosts_are_different_instances_and_capacity_is_twenty() {
        let mut g = InstanceGroups::default();
        g.join(HOST, 1, &join_request(HOST, 0xA, 1)).unwrap();
        g.join(HOST + 1, 2, &join_request(HOST + 1, 0xB, 2)).unwrap();
        assert_eq!(g.peers(HOST).len(), 1);
        assert_eq!(g.peers(HOST + 1)[0].0, 0, "slot 0 of its own instance");
        for c in 3..3 + 19 {
            g.join(HOST, c, &join_request(HOST, c, 1)).unwrap();
        }
        assert_eq!(g.join(HOST, 99, &join_request(HOST, 99, 1)), Err(GroupError::Full { host: HOST }));
        assert!(matches!(g.join(HOST, 100, &[0u8; 0x20]), Err(GroupError::ShortJoinRequest(0x20))));
        // A re-join on the same connection keeps its slot.
        let j = g.join(HOST, 1, &join_request(HOST, 0xA, 1)).unwrap();
        assert_eq!(j.slot, 0);
    }

    #[test]
    fn entity_ranges_follow_the_peer_slot() {
        assert_eq!(entity_range(0), 0..500);
        assert_eq!(entity_range(1), 500..1000);
        assert_eq!(entity_range(19), 9500..10000);
        assert_eq!(entity_mask(1).count(), 500);
        assert!(entity_mask(1).get(500) && !entity_mask(1).get(499));
        assert_eq!(requested_host(&join_request(HOST, 1, 1)), Some(HOST));
        assert_eq!(requested_host(&join_request(0, 1, 1)), None);
    }

    /// ⭐ The hook end to end: two activity instances (two connections) whose clients name the
    /// same host get one membership with both members, each its own entity range, and the first
    /// sees the second arrive and leave through its own membership re-publish.
    #[test]
    fn two_connections_through_activity_instances_share_membership() {
        use crate::messages::{AhMessage, ClientMessage};
        use crate::state::ActivityInstance;
        use std::time::{Duration, Instant};
        let groups = InstanceGroups::shared();
        let now = Instant::now();
        let mut a = ActivityInstance::new(HOST, "d1ah-a", now);
        let mut b = ActivityInstance::new(HOST + 7, "d1ah-b", now);
        a.set_group(GroupLink::new(groups.clone(), 0));
        b.set_group(GroupLink::new(groups.clone(), 1));
        let join = |i: &mut ActivityInstance, account: u64| {
            i.on_connect(now);
            i.on_client_message(&ClientMessage::JoinRequest { struct_image: join_request(HOST, account, 0xF17E_0000_0000_0001) }, now)
        };
        let membership = |pushes: &[crate::push::AhPush]| pushes.iter().find_map(|p| match &p.message {
            AhMessage::ReplicateMembership(m) => Some(m.image.clone()),
            _ => None,
        });
        let grant = |pushes: &[crate::push::AhPush]| pushes.iter().find_map(|p| match &p.message {
            AhMessage::EntitySlotsAllocated(m) => Some(m.clone()),
            _ => None,
        });
        let pa = join(&mut a, 0xA);
        let pb = join(&mut b, 0xB);
        assert_eq!(b.ah_id(), HOST, "B presents the host it joined");
        assert!(pb.iter().all(|p| p.recipient_id == HOST));
        assert_eq!(grant(&pa).unwrap().count(), 500);
        let gb = grant(&pb).unwrap();
        assert!(gb.get(500) && gb.get(999) && !gb.get(0) && !gb.get(1000), "B's range is its slot's");
        let mb = membership(&pb).unwrap();
        assert_eq!(mask(&mb, RM::OCCUPANCY_MASK), 0b11);
        assert_eq!((member_account(&mb, 0), member_account(&mb, 1)), (0xA, 0xB));
        // A's next membership poll re-publishes with B in it.
        let later = now + Duration::from_millis(10);
        let ma = match a.membership_due(later).expect("A re-publishes").message {
            AhMessage::ReplicateMembership(m) => m.image,
            _ => unreachable!(),
        };
        assert_eq!(&ma[RM::MEMBERS..RM::SIMULATION_OCCUPANCY_MASK + 8], &mb[RM::MEMBERS..RM::SIMULATION_OCCUPANCY_MASK + 8]);
        assert!(a.membership_due(later).is_none(), "nothing changed since");
        // B's connection closes: A is alone again and still the physics host.
        drop(b);
        let ma = match a.membership_due(later).expect("A re-publishes").message {
            AhMessage::ReplicateMembership(m) => m.image,
            _ => unreachable!(),
        };
        assert_eq!(mask(&ma, RM::OCCUPANCY_MASK), 0b01);
        assert!(a.group().unwrap().is_physics_host());
    }
}
