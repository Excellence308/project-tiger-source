// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Game-to-game UDP for the shared `together` set. The server numbers the players (`PeerHub`) and
//! forwards a PEER frame from one session to another, putting the sender's own number on it; the
//! client stands in for every other player on its PC (`PeerSockets`). Datagrams are lossy: anything
//! out of order is dropped quietly and never ends a session.

use crate::frame::{Frame, Ways, MAX_PEER_DATA};
use crate::direct::Direct;
use crate::mux::{OutQueue, HIGH_WATER};
use crate::takeover::{Member, SCORE_MOST};
use std::collections::HashMap;
use std::net::{Ipv4Addr, SocketAddr};
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::{Duration, Instant};
use tokio::net::UdpSocket;
use tokio::task::AbortHandle;

/// Players in the shared set; a player's number is 1..=MAX_PEERS.
pub const MAX_PEERS: u8 = 32;
/// The numbers a client knows that doesn't say how many it stands in for (`ws::Hello::peers`): up to release 0.1.48.
pub const OLD_PEERS: u8 = 12;
/// The only UDP ports the games use between themselves.
pub const PEER_PORTS: [u16; 3] = [2001, 2002, 3074];

/// While a direction keeps dropping, its log line comes at most this often.
const DROP_LOG_EVERY: Duration = Duration::from_secs(60);

/// Seen from one session: frames its game sent to other players, or ones addressed to its game.
#[derive(Clone, Copy)]
pub enum Dir {
    Sent,
    Received,
}

#[derive(Default)]
struct Tally {
    forwarded: u64,
    dropped: u64,
    logged: Option<Instant>,
}

impl Tally {
    /// Count one frame; true when a drop line is due: the first drop, then one a minute.
    fn count(&mut self, dropped: bool, now: Instant) -> bool {
        if !dropped {
            self.forwarded += 1;
            return false;
        }
        self.dropped += 1;
        let due = self.logged.is_none_or(|t| now.duration_since(t) >= DROP_LOG_EVERY);
        if due {
            self.logged = Some(now);
        }
        due
    }
}

/// One session's PEER frame counts, for the log. Kept on its out queue.
#[derive(Default)]
pub struct PeerCounts {
    /// The session's short id and player number; unset when it is in no shared set.
    who: OnceLock<(String, u8)>,
    tallies: Mutex<[Tally; 2]>,
    ended: AtomicBool,
}

impl PeerCounts {
    pub fn name(&self, session: &str, player: u8) {
        let _ = self.who.set((session.to_string(), player));
    }

    /// Count one frame: forwarded, or dropped for the reason given.
    pub fn count(&self, dir: Dir, result: Result<(), &'static str>) {
        let mut g = self.tallies.lock().unwrap();
        let t = &mut g[dir as usize];
        if t.count(result.is_err(), Instant::now()) {
            let (session, player) = self.who.get().map_or(("?", 0), |(s, n)| (s.as_str(), *n));
            tracing::info!(
                %session, player, direction = ["sent", "received"][dir as usize], reason = result.err().unwrap_or(""),
                forwarded = t.forwarded, dropped = t.dropped, "PEER frames dropped"
            );
        }
    }

    /// The session is over: one line per direction, once.
    pub fn end(&self) {
        let Some((session, player)) = self.who.get() else { return };
        if self.ended.swap(true, Ordering::Relaxed) {
            return;
        }
        let g = self.tallies.lock().unwrap();
        for (t, direction) in g.iter().zip(["sent", "received"]) {
            tracing::info!(
                %session, player = *player, direction,
                forwarded = t.forwarded, dropped = t.dropped, "PEER frames at session end"
            );
        }
    }
}

/// What a session's mux needs to carry PEER frames.
#[derive(Clone)]
pub enum PeerLink {
    Server { hub: Arc<PeerHub>, n: u8, token: u64 },
    Client(Arc<PeerSockets>, Option<Arc<Direct>>),
}

struct Slot {
    /// Who had this number last, kept after they leave so a reconnect gets it back.
    who: Option<(String, String)>,
    /// The live session holding the number: its token and its out queue.
    held: Option<(u64, OutQueue)>,
    /// The public key of that session's client, if it can be reached directly.
    key: Option<String>,
    /// What that player brings when the server is gone (`crate::takeover`).
    member: Option<Member>,
}

pub struct PeerHub {
    slots: Mutex<Vec<Slot>>,
    next: AtomicU64,
}

/// A held peer number; released on drop.
pub struct PeerSeat {
    hub: Arc<PeerHub>,
    pub n: u8,
    token: u64,
    /// 1, or 2 for the second PC of the same tester, and so on.
    pub nth: usize,
}

impl PeerSeat {
    /// This player's client can be reached directly under `key` (a public key in hex): all who can be are told of each other.
    pub fn reachable(&self, key: &str) {
        self.hub.reachable(self, key);
    }

    pub fn link(&self) -> PeerLink {
        PeerLink::Server { hub: self.hub.clone(), n: self.n, token: self.token }
    }
}

impl Drop for PeerSeat {
    fn drop(&mut self) {
        let mut g = self.hub.slots.lock().unwrap();
        let s = &mut g[self.n as usize - 1];
        if s.held.as_ref().is_some_and(|(t, _)| *t == self.token) {
            s.held = None;
            s.key = None;
            s.member = None;
            tell_ways(&g);
        }
    }
}

/// Tells every player who can be reached directly of all who can.
fn tell_ways(slots: &[Slot]) {
    let ways: Ways = (1..).zip(slots).filter_map(|(n, s)| Some((n, s.key.clone()?))).collect();
    let f = Frame::Ways(serde_json::to_vec(&ways).unwrap_or_default());
    for (_, q) in slots.iter().filter(|s| s.key.is_some()).filter_map(|s| s.held.as_ref()) {
        q.send(&f);
    }
}

impl PeerHub {
    pub fn new() -> Arc<PeerHub> {
        let slots = (0..MAX_PEERS).map(|_| Slot { who: None, held: None, key: None, member: None }).collect();
        Arc::new(PeerHub { slots: Mutex::new(slots), next: AtomicU64::new(1) })
    }

    /// A hub where these testers already have their numbers, so that each gets the one they had on another server.
    pub fn seated(who: impl IntoIterator<Item = (u8, String)>) -> Arc<PeerHub> {
        let hub = PeerHub::new();
        let mut g = hub.slots.lock().unwrap();
        for (n, tester) in who {
            if let Some(s) = g.get_mut((n as usize).wrapping_sub(1)) {
                s.who = Some((tester, String::new()));
            }
        }
        drop(g);
        hub
    }

    /// The player in `seat` can go on without this server.
    pub fn offer(&self, seat: &PeerSeat, m: Member) {
        let mut g = self.slots.lock().unwrap();
        let s = &mut g[seat.n as usize - 1];
        if s.held.as_ref().is_some_and(|h| h.0 == seat.token) {
            s.member = Some(m);
        }
    }

    pub fn score(&self, n: u8, token: u64, score: u64) {
        let mut g = self.slots.lock().unwrap();
        let Some(s) = g.get_mut((n as usize).wrapping_sub(1)) else { return };
        if let (Some(m), true) = (&mut s.member, s.held.as_ref().is_some_and(|h| h.0 == token)) {
            m.score = score.min(SCORE_MOST) as u32;
        }
    }

    /// Everybody who can go on without this server.
    pub fn members(&self) -> Vec<Member> {
        self.slots.lock().unwrap().iter().filter_map(|s| s.member.clone()).collect()
    }

    /// How many players are here.
    pub fn held(&self) -> usize {
        self.slots.lock().unwrap().iter().filter(|s| s.held.is_some()).count()
    }

    /// Give this tester and install a number: the one they had if it is free or still theirs,
    /// else the smallest free one. None when the set is full.
    pub fn join(self: &Arc<Self>, tester: &str, install: &str, out: OutQueue) -> Option<PeerSeat> {
        self.join_as(None, MAX_PEERS, tester, install, out)
    }

    /// `running`: the number their game runs with and can't change, from before this server started; theirs when nobody has it.
    /// `most`: the highest number this client can have.
    pub fn join_as(self: &Arc<Self>, running: Option<u8>, most: u8, tester: &str, install: &str, out: OutQueue) -> Option<PeerSeat> {
        let me = Some((tester.to_string(), install.to_string()));
        let mut g = self.slots.lock().unwrap();
        let running = running.map(|n| (n as usize).wrapping_sub(1)).filter(|i| g.get(*i).is_some_and(|s| s.held.is_none() || s.who == me));
        if running.is_some() {
            g.iter_mut().filter(|s| s.who == me && s.held.is_none()).for_each(|s| s.who = None);
        }
        let free = |g: &[Slot], kept: bool| g.iter().take(most.into()).position(|s| s.held.is_none() && (kept || s.who.as_ref().is_none_or(|w| !w.1.is_empty())));
        // on a player's PC (`seated`, no install) the numbers of those still to come are taken last
        let i = running.or_else(|| g.iter().take(most.into()).position(|s| s.who == me)).or_else(|| free(&g, false)).or_else(|| free(&g, true))?;
        let token = self.next.fetch_add(1, Ordering::Relaxed);
        g[i].who = me;
        g[i].held = Some((token, out));
        g[i].key = None;
        g[i].member = None;
        // the same key on a second PC is another player: the seats before this one tell them apart
        let nth = 1 + g[..i].iter().filter(|s| s.who.as_ref().is_some_and(|w| w.0 == tester)).count();
        Some(PeerSeat { hub: self.clone(), n: i as u8 + 1, token, nth })
    }

    fn reachable(&self, seat: &PeerSeat, key: &str) {
        let mut g = self.slots.lock().unwrap();
        let s = &mut g[seat.n as usize - 1];
        if key.len() == 64 && key.bytes().all(|b| b.is_ascii_hexdigit()) && s.held.as_ref().is_some_and(|h| h.0 == seat.token) {
            s.key = Some(key.to_ascii_lowercase());
            tell_ways(&g);
        }
    }

    /// Forward one datagram from player `from` (the holder of `token`) to player `dst`. The sender's
    /// number on the frame is `from`, whatever the client wrote.
    pub fn route(&self, from: u8, token: u64, dst: u8, sport: u16, port: u16, data: Vec<u8>) {
        let g = self.slots.lock().unwrap();
        // a stale token has no session left to count against
        let Some((_, own)) = g.get((from as usize).wrapping_sub(1)).and_then(|s| s.held.as_ref()).filter(|h| h.0 == token) else {
            return;
        };
        let to = if !PEER_PORTS.contains(&sport) || !PEER_PORTS.contains(&port) {
            Err("port not allowed")
        } else if data.len() > MAX_PEER_DATA {
            Err("too big")
        } else if dst == from || !(1..=MAX_PEERS).contains(&dst) {
            Err("no such player")
        } else {
            g[dst as usize - 1].held.as_ref().map(|h| &h.1).ok_or("player not connected")
        };
        match to {
            Err(why) => own.counts.count(Dir::Sent, Err(why)),
            Ok(q) if q.queued() > HIGH_WATER => q.counts.count(Dir::Received, Err("over high water")),
            Ok(q) if q.gone() => q.counts.count(Dir::Received, Err("session closing")),
            Ok(q) => {
                own.counts.count(Dir::Sent, Ok(()));
                q.counts.count(Dir::Received, Ok(()));
                q.send(&Frame::Peer { peer: from, sport, port, data });
            }
        }
    }
}

/// The client's stand-in sockets: one per other player and peer port, bound on `<net>.0.M`.
pub struct PeerSockets {
    pub me: u8,
    pub net: [u8; 2],
    pub socks: HashMap<(u8, u16), Arc<UdpSocket>>,
    pub tasks: Vec<AbortHandle>,
}

impl PeerSockets {
    /// The game's own address: where the stand-ins deliver to and where datagrams must come from.
    pub fn game_addr(&self) -> Ipv4Addr {
        Ipv4Addr::new(self.net[0], self.net[1], 0, self.me)
    }

    /// A datagram from player `from`: send it from the socket standing in for `(from, sport)` to the game.
    /// The error is why it was dropped.
    pub fn deliver(&self, from: u8, sport: u16, port: u16, data: &[u8]) -> Result<(), &'static str> {
        if !PEER_PORTS.contains(&port) {
            return Err("port not allowed");
        }
        if data.len() > MAX_PEER_DATA {
            return Err("too big");
        }
        let Some(sock) = self.socks.get(&(from, sport)) else { return Err("no stand-in socket") };
        let to = SocketAddr::new(self.game_addr().into(), port);
        if sock.try_send_to(data, to).is_err() {
            let (s, d) = (sock.clone(), data.to_vec());
            tokio::spawn(async move {
                let _ = s.send_to(&d, to).await;
            });
        }
        Ok(())
    }
}

impl Drop for PeerSockets {
    fn drop(&mut self) {
        for h in &self.tasks {
            h.abort();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::mux::out_queue;

    fn two() -> (Arc<PeerHub>, PeerSeat, PeerSeat, crate::mux::OutRx, crate::mux::OutRx) {
        let hub = PeerHub::new();
        let (qa, ra) = out_queue();
        let (qb, rb) = out_queue();
        let a = hub.join("alice", "i1", qa).unwrap();
        let b = hub.join("bob", "i1", qb).unwrap();
        (hub, a, b, ra, rb)
    }

    #[tokio::test]
    async fn a_running_game_keeps_its_number_on_a_server_that_just_started() {
        let hub = PeerHub::new();
        let join = |n, who| {
            let (q, r) = out_queue();
            (hub.join_as(n, MAX_PEERS, who, "i", q).unwrap(), r)
        };
        let (c, _r) = join(Some(3), "cyd");
        let (x, _r) = join(Some(3), "eve");
        let (y, _r) = join(Some(200), "fay");
        assert_eq!((c.n, x.n, y.n), (3, 1, 2), "nobody takes another's, and nonsense counts for nothing");
        drop(x);
        assert_eq!(join(Some(7), "eve").0.n, 7);
        assert_eq!(join(None, "eve").0.n, 7, "the old number is not hers any more");
    }

    #[tokio::test]
    async fn numbers_are_smallest_free_and_come_back() {
        let (hub, a, b, _ra, _rb) = two();
        assert_eq!((a.n, b.n), (1, 2));
        drop(a);
        // another install takes the free number 1; alice's old claim is gone
        let (q, _r) = out_queue();
        let c = hub.join("carol", "i1", q).unwrap();
        assert_eq!(c.n, 1);
        drop(b);
        let (q, _r) = out_queue();
        let b2 = hub.join("bob", "i1", q).unwrap();
        assert_eq!(b2.n, 2);
        // the same tester on another install is a new player
        let (q, _r) = out_queue();
        assert_eq!(hub.join("bob", "i2", q).unwrap().n, 3);
    }

    /// The WAYS frames waiting in a queue.
    async fn ways(r: &mut crate::mux::OutRx) -> Vec<Ways> {
        let mut all = vec![];
        while let Ok(Some(b)) = tokio::time::timeout(std::time::Duration::from_millis(50), r.recv()).await {
            if let Ok(Frame::Ways(json)) = Frame::decode(&b) {
                all.push(serde_json::from_slice(&json).unwrap());
            }
        }
        all
    }

    #[tokio::test]
    async fn only_players_who_can_be_reached_directly_hear_of_each_other() {
        let (hub, a, b, mut ra, mut rb) = two();
        let (ka, kb) = ("a".repeat(64), "b".repeat(64));
        a.reachable("no key");
        assert!(ways(&mut ra).await.is_empty());
        a.reachable(&ka);
        assert_eq!(ways(&mut ra).await, [vec![(1, ka.clone())]]);
        assert!(ways(&mut rb).await.is_empty(), "an older client would end its session over this frame");
        b.reachable(&kb);
        let both = vec![(1, ka), (2, kb.clone())];
        assert_eq!((ways(&mut ra).await, ways(&mut rb).await), (vec![both.clone()], vec![both]));
        drop(a);
        assert_eq!(ways(&mut rb).await, [vec![(2, kb)]]);
        drop((b, hub));
    }

    #[tokio::test]
    async fn a_full_set_has_no_seat() {
        let hub = PeerHub::new();
        let mut seats = Vec::new();
        for i in 0..MAX_PEERS {
            if i == OLD_PEERS {
                let (q, _r) = out_queue();
                assert!(hub.join_as(None, OLD_PEERS, "old", "i", q).is_none(), "an older client has no place above its own numbers");
            }
            let (q, _r) = out_queue();
            seats.push(hub.join(&format!("t{i}"), "i", q).unwrap());
        }
        let (q, _r) = out_queue();
        assert!(hub.join("late", "i", q).is_none());
    }

    #[test]
    fn drops_are_all_counted_and_logged_once_a_minute() {
        let (mut t, start) = (Tally::default(), Instant::now());
        let at = |s| start + Duration::from_secs(s);
        assert!(!t.count(false, at(0)));
        assert!(t.count(true, at(0)), "the first drop");
        assert!(!t.count(true, at(59)));
        assert!(t.count(true, at(60)));
        assert!(!t.count(true, at(61)));
        assert_eq!((t.forwarded, t.dropped), (1, 4));
    }

    #[tokio::test]
    async fn route_sets_the_sender_and_drops_the_rest() {
        let (hub, a, b, _ra, mut rb) = two();
        let (PeerLink::Server { token, .. }, PeerLink::Server { token: tb, .. }) = (a.link(), b.link()) else { panic!() };
        hub.route(1, token, 2, 2001, 3074, b"hi".to_vec());
        let got = Frame::decode(&rb.recv().await.unwrap()).unwrap();
        assert_eq!(got, Frame::Peer { peer: 1, sport: 2001, port: 3074, data: b"hi".to_vec() });
        // bad port, to self, to nobody, number 0, too big, a stale token: nothing is delivered
        hub.route(1, token, 2, 4000, 2001, vec![1]);
        hub.route(1, token, 2, 2001, 4000, vec![1]);
        hub.route(1, token, 1, 2001, 2001, vec![1]);
        hub.route(1, token, 5, 2001, 2001, vec![1]);
        hub.route(1, token, 0, 2001, 2001, vec![1]);
        hub.route(1, token, 2, 2001, 2001, vec![0; MAX_PEER_DATA + 1]);
        hub.route(1, tb, 2, 2001, 2001, vec![1]); // b's token claiming to be 1
        drop(a);
        hub.route(1, token, 2, 2001, 2001, vec![1]); // a has left
        hub.route(2, tb, 2, 2001, 2001, vec![1]);
        hub.route(2, tb, 3, 2001, 2001, vec![1]);
        let end = tokio::time::timeout(std::time::Duration::from_millis(100), rb.recv()).await;
        assert!(end.is_err(), "something was delivered");
    }
}
