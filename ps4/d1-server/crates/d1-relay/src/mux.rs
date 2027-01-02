// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! The multiplexer both sides share: the stream and UDP flow tables of one relay session, the
//! frame handler, and the bounded queues. The client and server differ only in who opens streams
//! and in what an OPEN does.
//!
//! Memory bounds, all enforced on both sides:
//! - outgoing: local sockets stop being read above `HIGH_WATER` queued bytes; control replies
//!   (PONG, OPEN_RESULT) bypass that, so the queue also has a hard cap, and a session that
//!   exceeds it is closed (`End::Overload`);
//! - incoming: each stream may have `stream_cap` bytes waiting for its local socket to take them.
//!   A stream that exceeds it is reset (CLOSE to the peer, socket dropped). Stalling the whole
//!   WebSocket instead would let one stuck stream starve every other stream and the pings, and
//!   could deadlock a session whose two ends both wait on each other; resetting only loses the
//!   offending stream. The session as a whole may hold `session_cap` inbound bytes, beyond which
//!   it is closed.

use crate::direct::Way;
use crate::frame::{Frame, MAX_DATA, MAX_PEER_DATA, ST_FAILED, ST_NOT_ALLOWED, ST_OK, ST_TOO_MANY, T_DATA};
use crate::measure::Measure;
use crate::peer::{Dir, PeerCounts, PeerLink};
use crate::ports::Allowlist;
use crate::status::Dialed;

use std::collections::{HashMap, HashSet, VecDeque};
use std::net::{IpAddr, SocketAddr};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::{Duration, Instant};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::net::{TcpStream, UdpSocket};
use tokio::sync::{mpsc, Notify};
use tokio::task::AbortHandle;

/// How many of the program's first bytes an items stream keeps to tell HTTP from anything else.
const SNIFF_LEN: usize = 16;

/// ShadNet on a session's own loopback address, and its listener for vouched connections (`--seat-bind`). Only the
/// relay opens the second one: a client that could would name itself anyone.
const SHADNET_PORT: u16 = 31313;
pub const SEAT_PORT: u16 = 31317;
/// The web API in a shared set, and its listener for vouched connections (`D1_CHAT_SEAT_BIND`).
const WEBAPI_PORT: u16 = 31315;
pub const SEAT_WEB_PORT: u16 = 31319;

const ITEMS_UNAVAILABLE_BODY: &str = "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">\
<title>Items is not available</title></head><body>\
<h1>Items is not available in this session</h1>\
<p>Items is not available in this session. Missions and strikes picked from the list use a shared Guardian, \
which has no saved inventory to manage. Items works in Orbit and Mission 1, where your Guardian is saved.</p>\
</body></html>\n";

/// What a client items connection is answered with when the stream closed before any byte came back.
fn items_unavailable_response() -> Vec<u8> {
    format!(
        "HTTP/1.1 503 Service Unavailable\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n\
Connection: close\r\nContent-Length: {}\r\n\r\n{}",
        ITEMS_UNAVAILABLE_BODY.len(),
        ITEMS_UNAVAILABLE_BODY
    )
    .into_bytes()
}

/// True when `b` starts with an ASCII method token and a space ("GET ", "POST ", ...).
fn looks_like_http(b: &[u8]) -> bool {
    let n = b.iter().take_while(|c| c.is_ascii_uppercase()).count();
    (3..=16).contains(&n) && b.get(n) == Some(&b' ')
}

/// Stop reading local sockets above this many queued outgoing bytes ...
pub const HIGH_WATER: usize = 1 << 20;
/// ... and resume below this.
pub const LOW_WATER: usize = 256 << 10;
pub const MAX_STREAMS: usize = 256;
pub const MAX_FLOWS: usize = 64;
pub const PING_EVERY: Duration = Duration::from_secs(5);
pub const DEAD_AFTER: Duration = Duration::from_secs(45);
pub const UDP_IDLE: Duration = Duration::from_secs(120);
/// Pings answered per second; the excess is dropped.
pub const PINGS_PER_SEC: u32 = 4;
const TICK: Duration = Duration::from_secs(5);
/// A client that can move to another line: half of what the other side answers.
const QUICK_PING: Duration = Duration::from_millis(500);
const CONNECT_TIMEOUT: Duration = Duration::from_secs(10);

/// Per session: items streams open at once, and opens (refused ones included) per window. The page takes one
/// connection per request and a browser opens six at a time, so this is two tabs loading at once; 2 and 8
/// refused the page's own requests (12,000 in ten hours).
pub const ITEMS_MAX_CONCURRENT: usize = 12;
pub const ITEMS_OPENS_PER_WINDOW: usize = 60;
pub const ITEMS_WINDOW: Duration = Duration::from_secs(10);

pub const STREAM_CAP: usize = 4 << 20;
pub const SESSION_CAP: usize = 64 << 20;
pub const STALL_GRACE: Duration = Duration::from_secs(10);
pub const OUT_HARD_CAP: usize = 16 << 20;

#[derive(Clone, Copy, Debug)]
pub struct Limits {
    pub stream_cap: usize,
    pub session_cap: usize,
    /// How long a stream over its cap may hold up the session before it is reset.
    pub stall_grace: Duration,
}

impl Default for Limits {
    fn default() -> Self {
        Limits { stream_cap: STREAM_CAP, session_cap: SESSION_CAP, stall_grace: STALL_GRACE }
    }
}

/// Why a session's frame loop ended.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum End {
    /// The transport went away.
    Closed,
    /// A protocol violation; the WebSocket closes with code 1002.
    Protocol(String),
    /// Nothing received for `DEAD_AFTER`.
    Timeout,
    /// A queue cap was exceeded; closes with 4004 (the client reconnects).
    Overload(String),
    /// The tester's key was removed; closes with 1008.
    Revoked,
    /// A newer session from the same install replaced this one; closes with 4001.
    Superseded,
    /// The tester's server set stopped answering; closes with 4002 (the client reconnects).
    Dead,
    /// Staff ended the session; closes with 4003 (the client does not reconnect).
    Staff,
    /// The peer sent a close frame with this code.
    PeerClose(u16),
}

// ---------------------------------------------------------------------------------------------
// Outgoing queue with byte accounting

#[derive(Clone)]
pub struct OutQueue {
    tx: mpsc::UnboundedSender<Vec<u8>>,
    /// PEER frames: sent before whatever else waits, as one that comes late is worth nothing. And what must not wait behind data (`pass`).
    first: mpsc::UnboundedSender<Vec<u8>>,
    queued: Arc<AtomicUsize>,
    notify: Arc<Notify>,
    overflow: Arc<AtomicBool>,
    hard_cap: usize,
    /// This session's PEER frame counts.
    pub counts: Arc<PeerCounts>,
}

pub struct OutRx {
    rx: mpsc::UnboundedReceiver<Vec<u8>>,
    first: mpsc::UnboundedReceiver<Vec<u8>>,
    queued: Arc<AtomicUsize>,
    notify: Arc<Notify>,
}

pub fn out_queue() -> (OutQueue, OutRx) {
    out_queue_with_cap(OUT_HARD_CAP)
}

pub fn out_queue_with_cap(hard_cap: usize) -> (OutQueue, OutRx) {
    let (tx, rx) = mpsc::unbounded_channel();
    let (first, first_rx) = mpsc::unbounded_channel();
    let queued = Arc::new(AtomicUsize::new(0));
    let notify = Arc::new(Notify::new());
    (
        OutQueue {
            tx,
            first,
            queued: queued.clone(),
            notify: notify.clone(),
            overflow: Arc::new(AtomicBool::new(false)),
            hard_cap,
            counts: Arc::default(),
        },
        OutRx { rx, first: first_rx, queued, notify },
    )
}

impl OutRx {
    pub async fn recv(&mut self) -> Option<Vec<u8>> {
        self.recv_if(true).await
    }

    /// What came too late to be worth anything: the games' words to each other, and answers to a line that is gone.
    pub fn skip_first(&mut self) {
        while let Ok(b) = self.first.try_recv() {
            self.queued.fetch_sub(b.len(), Ordering::Relaxed);
        }
    }

    /// `all`: false takes only what passes everything else, and waits for it.
    pub async fn recv_if(&mut self, all: bool) -> Option<Vec<u8>> {
        let b = tokio::select! {
            biased;
            Some(b) = self.first.recv() => b,
            b = self.rx.recv(), if all => b?,
            else => return None,
        };
        self.queued.fetch_sub(b.len(), Ordering::Relaxed);
        self.notify.notify_waiters();
        Some(b)
    }
}

impl OutQueue {
    /// Before everything that waits.
    pub fn pass(&self, f: &Frame) {
        self.push(&self.first, f.encode());
    }

    fn push(&self, tx: &mpsc::UnboundedSender<Vec<u8>>, b: Vec<u8>) {
        if self.overflow.load(Ordering::Relaxed) {
            return; // the session is being closed; stop growing the queue
        }
        let now = self.queued.fetch_add(b.len(), Ordering::Relaxed) + b.len();
        if now > self.hard_cap {
            self.overflow.store(true, Ordering::Relaxed);
        }
        let _ = tx.send(b);
    }

    pub fn send(&self, f: &Frame) {
        self.push(if matches!(f, Frame::Peer { .. }) { &self.first } else { &self.tx }, f.encode());
    }

    pub fn send_data(&self, id: u32, data: &[u8]) {
        let mut v = Vec::with_capacity(5 + data.len());
        v.push(T_DATA);
        v.extend_from_slice(&id.to_be_bytes());
        v.extend_from_slice(data);
        self.push(&self.tx, v);
    }

    pub fn queued(&self) -> usize {
        self.queued.load(Ordering::Relaxed)
    }

    /// Whether a frame queued now would never be sent.
    pub fn gone(&self) -> bool {
        self.overflowed() || self.tx.is_closed()
    }

    pub fn overflowed(&self) -> bool {
        self.overflow.load(Ordering::Relaxed)
    }

    /// Returns at once while the queue is at or below the high-water mark; once above it, waits
    /// until it has drained below the low-water mark.
    pub async fn wait_room(&self) {
        if self.queued() <= HIGH_WATER {
            return;
        }
        loop {
            let n = self.notify.notified();
            tokio::pin!(n);
            n.as_mut().enable();
            if self.queued() < LOW_WATER {
                return;
            }
            n.await;
        }
    }
}

// ---------------------------------------------------------------------------------------------

/// Where the server connects each role (the session's server set).
#[derive(Debug, Clone)]
pub struct Targets {
    pub lab: IpAddr,
    pub loopback: IpAddr,
    /// Added to the wire port when connecting (tests only; 0 in production).
    pub port_offset: u16,
}

impl Targets {
    pub(crate) fn addr(&self, role: u8, port: u16) -> SocketAddr {
        let ip = if role == 0 { self.lab } else { self.loopback };
        SocketAddr::new(ip, port.saturating_add(self.port_offset))
    }
}

#[derive(Clone)]
pub enum Side {
    Client,
    Server(Targets),
}

/// Inbound bytes waiting for a local socket. The counters drop with it, however it is dropped.
struct Charged {
    data: Vec<u8>,
    stream: Arc<AtomicUsize>,
    total: Arc<AtomicUsize>,
}

impl Drop for Charged {
    fn drop(&mut self) {
        self.stream.fetch_sub(self.data.len(), Ordering::Relaxed);
        self.total.fetch_sub(self.data.len(), Ordering::Relaxed);
    }
}

enum StreamIn {
    Data(Charged),
    Close,
}

struct StreamEntry {
    tx: mpsc::UnboundedSender<StreamIn>,
    queued: Arc<AtomicUsize>,
}

enum FlowKind {
    Client { sock: Arc<UdpSocket>, src: SocketAddr, key: (u8, u16, SocketAddr) },
    Server { tx: mpsc::UnboundedSender<Vec<u8>>, abort: AbortHandle },
}

struct Flow {
    last: Instant,
    kind: FlowKind,
}

struct State {
    closed: bool,
    next_id: u32,
    /// Highest stream id the peer has opened; ids must strictly increase and are never reused.
    last_open: u32,
    next_flow: u32,
    /// Streams that can still receive frames.
    streams: HashMap<u32, StreamEntry>,
    /// Every running stream task (including connects in progress and ones flushing after a
    /// CLOSE). Counts toward the stream cap until the task ends.
    tasks: HashMap<u32, AbortHandle>,
    flows: HashMap<u32, Flow>,
    flow_keys: HashMap<(u8, u16, SocketAddr), u32>,
    /// Ids of the running items streams (a subset of `tasks`).
    items: HashSet<u32>,
    /// When the recent OPEN_ITEMS frames arrived (server side rate limit).
    item_opens: VecDeque<Instant>,
}

pub struct Mux {
    side: Side,
    out: OutQueue,
    ports: Arc<Allowlist>,
    label: String,
    limits: Limits,
    /// Server: the fixed port OPEN_ITEMS connects to on the session's loopback address (None: the
    /// feature is off). Client: Some when the server advertised items (the value is unused).
    items: Option<u16>,
    /// The shared set's player-to-player UDP (None: PEER frames are dropped).
    peer: Option<PeerLink>,
    /// Server, shared set: who this session is, the first line of its ShadNet connections ([`Mux::vouch`]).
    seat: OnceLock<String>,
    inbound: Arc<AtomicUsize>,
    state: Mutex<State>,
    /// Server: what this session is connected to (the Discord status, [`crate::status`]).
    pub dialed: Arc<Dialed>,
    /// Server: how well this player is connected ([`crate::measure`]).
    pub measure: Arc<Measure>,
    /// Client: where a STATUS frame goes. Unset: it is ignored.
    pub on_status: OnceLock<Arc<dyn Fn(&[u8]) + Send + Sync>>,
    /// Client: this session can move to another line (`crate::ws::Again`), so a silent one is worth noticing at once.
    pub quick: AtomicBool,
    /// Client: where COMPANY and GUARDIAN frames go.
    pub take_over: OnceLock<Arc<crate::takeover::TakeOver>>,
}

impl Mux {
    pub fn new(side: Side, out: OutQueue, ports: Arc<Allowlist>, label: String) -> Arc<Mux> {
        Mux::with_limits(side, out, ports, label, Limits::default())
    }

    pub fn with_limits(
        side: Side,
        out: OutQueue,
        ports: Arc<Allowlist>,
        label: String,
        limits: Limits,
    ) -> Arc<Mux> {
        Mux::with_items(side, out, ports, label, limits, None)
    }

    /// As `with_limits`, with the items stream: on a server `items` is the port OPEN_ITEMS connects to,
    /// on a client `Some(_)` means the server advertised items.
    pub fn with_items(
        side: Side,
        out: OutQueue,
        ports: Arc<Allowlist>,
        label: String,
        limits: Limits,
        items: Option<u16>,
    ) -> Arc<Mux> {
        Mux::with_peer(side, out, ports, label, limits, items, None)
    }

    /// Vouch for this session's player: its ShadNet and web API connections open on the seat ports with this line.
    pub fn vouch(&self, name: &str, tester: &str, secret: Option<&str>) {
        let _ = self.seat.set(format!("{}\n", serde_json::json!({ "name": name, "tester": tester, "secret": secret })));
    }

    /// As `with_items`, with the shared set's peer link.
    pub fn with_peer(
        side: Side,
        out: OutQueue,
        ports: Arc<Allowlist>,
        label: String,
        limits: Limits,
        items: Option<u16>,
        peer: Option<PeerLink>,
    ) -> Arc<Mux> {
        let mux = Arc::new(Mux {
            side,
            out,
            ports,
            label,
            limits,
            items,
            peer,
            seat: OnceLock::new(),
            inbound: Arc::new(AtomicUsize::new(0)),
            state: Mutex::new(State {
                closed: false,
                next_id: 1,
                last_open: 0,
                next_flow: 1,
                streams: HashMap::new(),
                tasks: HashMap::new(),
                flows: HashMap::new(),
                flow_keys: HashMap::new(),
                items: HashSet::new(),
                item_opens: VecDeque::new(),
            }),
            dialed: Arc::default(),
            measure: Arc::default(),
            on_status: OnceLock::new(),
            quick: AtomicBool::new(false),
            take_over: OnceLock::new(),
        });
        mux.measure.name(mux.short_id());
        match &mux.peer {
            Some(PeerLink::Server { n, .. }) => mux.out.counts.name(mux.short_id(), *n),
            Some(PeerLink::Client(ps, _)) => mux.out.counts.name(mux.short_id(), ps.me),
            None => {}
        }
        mux
    }

    pub fn open_streams(&self) -> usize {
        self.state.lock().unwrap().tasks.len()
    }

    /// Tells the other side how many of its kept frames came.
    pub fn confirm(&self, n: u64) {
        self.out.pass(&Frame::Ack(n));
    }

    /// Inbound bytes currently queued for local sockets.
    pub fn inbound_queued(&self) -> usize {
        self.inbound.load(Ordering::Relaxed)
    }

    /// Abort every stream task and flow and refuse new ones. Local sockets close as tasks drop.
    pub fn shutdown(&self) {
        self.out.counts.end();
        self.measure.end();
        let mut st = self.state.lock().unwrap();
        st.closed = true;
        st.streams.clear();
        for (_, a) in st.tasks.drain() {
            a.abort();
        }
        for (_, f) in st.flows.drain() {
            if let FlowKind::Server { abort, .. } = f.kind {
                abort.abort();
            }
        }
        st.flow_keys.clear();
        st.items.clear();
    }

    /// Client: what it has to say of its direct connections, for the server's log.
    fn links(&self) -> Option<Vec<u8>> {
        let Some(PeerLink::Client(_, Some(d))) = &self.peer else { return None };
        let links = d.links();
        (!links.is_empty()).then(|| serde_json::to_vec(&serde_json::json!({ "links": links })).unwrap_or_default())
    }

    /// The session's short id for logs (the label is `tester/session` on a server).
    fn short_id(&self) -> &str {
        self.label.rsplit('/').next().unwrap_or(&self.label)
    }

    /// A stream task ended by itself.
    fn finish(&self, id: u32) {
        let mut st = self.state.lock().unwrap();
        st.streams.remove(&id);
        st.tasks.remove(&id);
        if st.items.remove(&id) {
            drop(st);
            tracing::info!(session = %self.short_id(), "items stream closed");
        }
    }

    /// Drop a stream now: forget it and abort its task. True when it was an items stream.
    fn kill_stream(st: &mut State, id: u32) -> bool {
        st.streams.remove(&id);
        if let Some(a) = st.tasks.remove(&id) {
            a.abort();
        }
        st.items.remove(&id)
    }

    // ----- one stream: a connected local/target TCP socket -----

    /// `answer`: a client items stream. If the peer closes it before one byte came back and the local
    /// program sent an HTTP request, the program gets `items_unavailable_response` before the close.
    async fn stream_task(
        self: Arc<Self>,
        id: u32,
        sock: TcpStream,
        mut rx: mpsc::UnboundedReceiver<StreamIn>,
        answer: bool,
    ) {
        let _ = sock.set_nodelay(true);
        let (mut r, mut w) = sock.into_split();
        let out = self.out.clone();
        let from_up = AtomicUsize::new(0);
        let sniff = Mutex::new(Vec::<u8>::new());
        let reader = async {
            let mut buf = vec![0u8; MAX_DATA];
            loop {
                out.wait_room().await;
                match r.read(&mut buf).await {
                    Ok(0) | Err(_) => return,
                    Ok(n) => {
                        if answer {
                            let mut sn = sniff.lock().unwrap();
                            let take = n.min(SNIFF_LEN.saturating_sub(sn.len()));
                            sn.extend_from_slice(&buf[..take]);
                        }
                        out.send_data(id, &buf[..n]);
                    }
                }
            }
        };
        // Returns (the write side failed so the peer still has to be told, the peer closed the stream).
        let writer = async {
            loop {
                match rx.recv().await {
                    Some(StreamIn::Data(c)) => {
                        from_up.fetch_add(c.data.len(), Ordering::Relaxed);
                        if w.write_all(&c.data).await.is_err() {
                            return (true, false);
                        }
                    }
                    Some(StreamIn::Close) => return (false, true),
                    None => return (false, false),
                }
            }
        };
        tokio::select! {
            _ = reader => self.out.send(&Frame::Close { id }),
            (failed, closed) = writer => {
                if failed {
                    self.out.send(&Frame::Close { id });
                } else if closed {
                    let mut answered = false;
                    if answer && from_up.load(Ordering::Relaxed) == 0 {
                        if sniff.lock().unwrap().is_empty() {
                            // closed before the request arrived: give it a moment
                            let mut b = [0u8; SNIFF_LEN];
                            if let Ok(Ok(n)) = tokio::time::timeout(Duration::from_secs(1), r.read(&mut b)).await {
                                sniff.lock().unwrap().extend_from_slice(&b[..n]);
                            }
                        }
                        if looks_like_http(&sniff.lock().unwrap()) {
                            answered = w.write_all(&items_unavailable_response()).await.is_ok();
                        }
                    }
                    let _ = w.shutdown().await;
                    if answered {
                        // let the program finish sending its request so closing does not reset the answer
                        let mut b = [0u8; 4096];
                        let _ = tokio::time::timeout(Duration::from_millis(500), async {
                            while matches!(r.read(&mut b).await, Ok(n) if n > 0) {}
                        })
                        .await;
                    }
                }
            }
        }
        self.finish(id);
    }

    /// Client: a local connection was accepted on `(role, port)`.
    pub fn client_open_tcp(self: &Arc<Self>, role: u8, port: u16, sock: TcpStream) {
        let mut st = self.state.lock().unwrap();
        if st.closed || st.tasks.len() >= MAX_STREAMS {
            tracing::warn!(session = %self.label, "stream limit or closed session; dropping connection");
            return;
        }
        let id = st.next_id;
        st.next_id += 1;
        let (tx, rx) = mpsc::unbounded_channel();
        self.out.send(&Frame::OpenTcp { id, role, port });
        // the task's `finish` waits for this lock, so the entries below are in place first
        let h = tokio::spawn(self.clone().stream_task(id, sock, rx, false));
        st.tasks.insert(id, h.abort_handle());
        st.streams.insert(id, StreamEntry { tx, queued: Arc::new(AtomicUsize::new(0)) });
    }

    fn server_open_tcp(
        self: &Arc<Self>,
        targets: &Targets,
        id: u32,
        role: u8,
        port: u16,
    ) -> Result<(), End> {
        let mut st = self.state.lock().unwrap();
        if st.closed {
            return Ok(());
        }
        if id <= st.last_open {
            return Err(End::Protocol(format!("stream id {id} reused or out of order")));
        }
        st.last_open = id;
        if port == SEAT_PORT || port == SEAT_WEB_PORT || !self.ports.tcp_allowed(role, port) {
            tracing::warn!(session = %self.label, role, port, "OPEN_TCP refused: port not allowed");
            self.out.send(&Frame::OpenResult { id, status: ST_NOT_ALLOWED });
            return Ok(());
        }
        if st.tasks.len() >= MAX_STREAMS {
            self.out.send(&Frame::OpenResult { id, status: ST_TOO_MANY });
            return Ok(());
        }
        let addr = targets.addr(role, port);
        let seat_port = match port {
            SHADNET_PORT => Some(SEAT_PORT),
            WEBAPI_PORT => Some(SEAT_WEB_PORT),
            _ => None,
        };
        let seat = seat_port
            .filter(|_| role == 1)
            .and_then(|p| self.seat.get().map(|line| (targets.addr(role, p), line.clone())));
        self.spawn_connect(&mut st, id, addr, port, false, seat);
        Ok(())
    }

    /// Connect to `addr` in a task and run the stream over it; the result goes back as OPEN_RESULT.
    /// `seat`: try this address first and open it with the line; a set without the listener gets `addr` as before.
    fn spawn_connect(self: &Arc<Self>, st: &mut State, id: u32, addr: SocketAddr, port: u16, items: bool, seat: Option<(SocketAddr, String)>) {
        let (tx, rx) = mpsc::unbounded_channel();
        let me = self.clone();
        let h = tokio::spawn(async move {
            let connect = async {
                if let Some((seat_addr, line)) = seat {
                    match TcpStream::connect(seat_addr).await {
                        Ok(mut s) => {
                            s.write_all(line.as_bytes()).await?;
                            return Ok(s);
                        }
                        Err(e) if items => return Err(e),
                        Err(_) => {}
                    }
                }
                TcpStream::connect(addr).await
            };
            match tokio::time::timeout(CONNECT_TIMEOUT, connect).await {
                Ok(Ok(s)) => {
                    if items {
                        tracing::info!(session = %me.short_id(), "items stream opened");
                    }
                    let _dialed = me.dialed.connected(id, port, s.local_addr().ok());
                    me.out.send(&Frame::OpenResult { id, status: ST_OK });
                    me.clone().stream_task(id, s, rx, false).await;
                }
                _ => {
                    me.out.send(&Frame::OpenResult { id, status: ST_FAILED });
                    me.finish(id);
                }
            }
        });
        st.tasks.insert(id, h.abort_handle());
        st.streams.insert(id, StreamEntry { tx, queued: Arc::new(AtomicUsize::new(0)) });
        if items {
            st.items.insert(id);
        }
    }

    /// Client: a local connection was accepted on the items listener. Dropped unless the server
    /// advertised items for this session.
    pub fn client_open_items(self: &Arc<Self>, sock: TcpStream) {
        let mut st = self.state.lock().unwrap();
        if self.items.is_none() || st.closed || st.tasks.len() >= MAX_STREAMS {
            tracing::warn!(session = %self.short_id(), "items connection dropped: not offered or session closed");
            return;
        }
        let id = st.next_id;
        st.next_id += 1;
        let (tx, rx) = mpsc::unbounded_channel();
        self.out.send(&Frame::OpenItems { id });
        let h = tokio::spawn(self.clone().stream_task(id, sock, rx, true));
        st.tasks.insert(id, h.abort_handle());
        st.streams.insert(id, StreamEntry { tx, queued: Arc::new(AtomicUsize::new(0)) });
        st.items.insert(id);
    }

    /// Server: OPEN_ITEMS. The target is never taken from the client: it is the session's own
    /// loopback address (the one its game streams use for role 1) at the configured items port.
    /// Refusals (feature off, too many open, too many opens) leave the session up.
    fn server_open_items(self: &Arc<Self>, targets: &Targets, id: u32) -> Result<(), End> {
        let mut st = self.state.lock().unwrap();
        if st.closed {
            return Ok(());
        }
        if id <= st.last_open {
            return Err(End::Protocol(format!("stream id {id} reused or out of order")));
        }
        st.last_open = id;
        let Some(port) = self.items else {
            self.out.send(&Frame::OpenResult { id, status: ST_NOT_ALLOWED });
            return Ok(());
        };
        let now = Instant::now();
        while st.item_opens.front().is_some_and(|t| now.duration_since(*t) >= ITEMS_WINDOW) {
            st.item_opens.pop_front();
        }
        st.item_opens.push_back(now);
        if st.item_opens.len() > ITEMS_OPENS_PER_WINDOW
            || st.items.len() >= ITEMS_MAX_CONCURRENT
            || st.tasks.len() >= MAX_STREAMS
        {
            tracing::warn!(session = %self.short_id(), "items stream refused: over the limit");
            self.out.send(&Frame::OpenResult { id, status: ST_TOO_MANY });
            return Ok(());
        }
        let addr = targets.addr(1, port);
        // A set several players share is told whose connection it is; one it cannot be told is nobody's and is not opened.
        let seat = self.seat.get().map(|line| (addr, line.clone()));
        if self.peer.is_some() && seat.is_none() {
            self.out.send(&Frame::OpenResult { id, status: ST_NOT_ALLOWED });
            return Ok(());
        }
        self.spawn_connect(&mut st, id, addr, 0, true, seat);
        Ok(())
    }

    // ----- UDP -----

    /// Client: a datagram arrived on the local UDP listener for `(role, port)` from `src`.
    pub fn client_udp(&self, sock: &Arc<UdpSocket>, role: u8, port: u16, src: SocketAddr, data: &[u8]) {
        if self.out.queued() > HIGH_WATER {
            return; // UDP is lossy: shed rather than wait
        }
        let mut st = self.state.lock().unwrap();
        if st.closed {
            return;
        }
        let key = (role, port, src);
        let id = match st.flow_keys.get(&key) {
            Some(id) => *id,
            None => {
                if st.flows.len() >= MAX_FLOWS {
                    return;
                }
                let id = st.next_flow;
                st.next_flow += 1;
                st.flow_keys.insert(key, id);
                st.flows.insert(
                    id,
                    Flow {
                        last: Instant::now(),
                        kind: FlowKind::Client { sock: sock.clone(), src, key },
                    },
                );
                id
            }
        };
        if let Some(f) = st.flows.get_mut(&id) {
            f.last = Instant::now();
        }
        drop(st);
        self.out.send(&Frame::Udp { id, role, port, data: data.to_vec() });
    }

    /// Client: a datagram from this PC's game for player `dst`, sent from its port `sport` to `port`.
    pub fn client_peer(&self, dst: u8, sport: u16, port: u16, data: &[u8]) {
        // Both ways at once: the first copy counts, the other is dropped there (`Direct::first`).
        if let Some(PeerLink::Client(_, Some(d))) = &self.peer {
            d.send(dst, sport, port, data);
        }
        // UDP is lossy: shed rather than wait
        let kept = if data.len() > MAX_PEER_DATA {
            Err("too big")
        } else if self.out.queued() > HIGH_WATER {
            Err("over high water")
        } else if self.out.gone() {
            Err("session closing")
        } else {
            Ok(())
        };
        self.out.counts.count(Dir::Sent, kept);
        if kept.is_err() {
            return;
        }
        self.out.send(&Frame::Peer { peer: dst, sport, port, data: data.to_vec() });
    }

    fn server_udp(self: &Arc<Self>, targets: &Targets, id: u32, role: u8, port: u16, data: Vec<u8>) {
        if !self.ports.udp_allowed(role, port) {
            tracing::debug!(session = %self.label, role, port, "UDP dropped: port not allowed");
            return;
        }
        let mut st = self.state.lock().unwrap();
        if st.closed {
            return;
        }
        if let Some(f) = st.flows.get_mut(&id) {
            f.last = Instant::now();
            if let FlowKind::Server { tx, .. } = &f.kind {
                let _ = tx.send(data);
            }
            return;
        }
        if st.flows.len() >= MAX_FLOWS {
            return;
        }
        let target = targets.addr(role, port);
        let bind: SocketAddr = if target.is_ipv4() { "0.0.0.0:0" } else { "[::]:0" }.parse().unwrap();
        let std_sock = match std::net::UdpSocket::bind(bind).and_then(|s| {
            s.connect(target)?;
            s.set_nonblocking(true)?;
            Ok(s)
        }) {
            Ok(s) => s,
            Err(e) => {
                tracing::warn!(session = %self.label, "UDP flow socket failed: {e}");
                return;
            }
        };
        let Ok(sock) = UdpSocket::from_std(std_sock) else { return };
        let (tx, mut rx) = mpsc::unbounded_channel::<Vec<u8>>();
        let _ = tx.send(data);
        let me = self.clone();
        let h = tokio::spawn(async move {
            let mut buf = vec![0u8; 65536];
            loop {
                tokio::select! {
                    d = rx.recv() => match d {
                        Some(d) => { let _ = sock.send(&d).await; }
                        None => return,
                    },
                    r = sock.recv(&mut buf) => match r {
                        Ok(n) => {
                            if me.out.queued() <= HIGH_WATER {
                                me.out.send(&Frame::Udp { id, role, port, data: buf[..n].to_vec() });
                            }
                        }
                        // Windows reports an ICMP port-unreachable as a recv error; keep the flow.
                        Err(_) => tokio::time::sleep(Duration::from_millis(20)).await,
                    },
                }
            }
        });
        st.flows.insert(
            id,
            Flow { last: Instant::now(), kind: FlowKind::Server { tx, abort: h.abort_handle() } },
        );
    }

    fn sweep_flows(&self) {
        let mut st = self.state.lock().unwrap();
        let stale: Vec<u32> = st
            .flows
            .iter()
            .filter(|(_, f)| f.last.elapsed() >= UDP_IDLE)
            .map(|(id, _)| *id)
            .collect();
        for id in stale {
            if let Some(f) = st.flows.remove(&id) {
                match f.kind {
                    FlowKind::Client { key, .. } => {
                        st.flow_keys.remove(&key);
                    }
                    FlowKind::Server { abort, .. } => abort.abort(),
                }
            }
        }
    }

    // ----- frames -----

    /// Queue inbound bytes for a stream. While the stream is over its cap the frame loop (and, through
    /// the bounded channel, the WebSocket read) waits for its local socket to drain, which gives
    /// hop-by-hop flow control for legitimate bulk transfers. Only the sender-side writes into this
    /// stream are held up; the opposite direction keeps flowing, so this cannot deadlock. A stream
    /// still over its cap after `stall_grace` is reset, so a target that never reads costs a bounded
    /// wait and bounded memory.
    async fn data_frame(&self, id: u32, data: Vec<u8>) -> Result<(), End> {
        let len = data.len();
        let started = Instant::now();
        loop {
            if self.inbound.load(Ordering::Relaxed) + len > self.limits.session_cap {
                return Err(End::Overload("inbound queue over the session cap".into()));
            }
            {
                let mut st = self.state.lock().unwrap();
                let Some(e) = st.streams.get(&id) else { return Ok(()) }; // after CLOSE: ignored
                if e.queued.load(Ordering::Relaxed) + len <= self.limits.stream_cap {
                    e.queued.fetch_add(len, Ordering::Relaxed);
                    self.inbound.fetch_add(len, Ordering::Relaxed);
                    let c = Charged { data, stream: e.queued.clone(), total: self.inbound.clone() };
                    let _ = e.tx.send(StreamIn::Data(c));
                    return Ok(());
                }
                if started.elapsed() >= self.limits.stall_grace {
                    let was_items = Self::kill_stream(&mut st, id);
                    drop(st);
                    tracing::warn!(session = %self.label, id, "stream reset: local side not reading");
                    if was_items {
                        tracing::info!(session = %self.short_id(), "items stream closed");
                    }
                    self.out.send(&Frame::Close { id });
                    return Ok(());
                }
            }
            tokio::time::sleep(Duration::from_millis(5)).await;
        }
    }

    fn handle(self: &Arc<Self>, f: Frame) -> Result<(), End> {
        match (&self.side, f) {
            (_, Frame::Ping(n)) => self.out.send(&Frame::Pong(n)),
            (_, Frame::Pong(_)) => {} // `run` takes it
            (_, Frame::Ack(_)) => {}  // `ws::pump` takes it
            (Side::Server(t), Frame::OpenTcp { id, role, port }) => {
                return self.server_open_tcp(t, id, role, port);
            }
            (Side::Server(t), Frame::OpenItems { id }) => {
                return self.server_open_items(t, id);
            }
            (Side::Client, Frame::OpenItems { .. }) => {
                return Err(End::Protocol("OPEN_ITEMS sent to a client".into()))
            }
            (Side::Client, Frame::OpenResult { id, status }) => {
                if status != ST_OK {
                    let mut st = self.state.lock().unwrap();
                    if st.items.contains(&id) {
                        // an items stream: end it like a CLOSE so the program is told why
                        if let Some(e) = st.streams.remove(&id) {
                            let _ = e.tx.send(StreamIn::Close);
                        }
                    } else {
                        Self::kill_stream(&mut st, id);
                    }
                }
            }
            (_, Frame::Close { id }) => {
                let mut st = self.state.lock().unwrap();
                if let Some(e) = st.streams.remove(&id) {
                    let _ = e.tx.send(StreamIn::Close);
                }
            }
            (_, Frame::Data { .. }) => {} // handled in `run`, which may have to wait
            (Side::Server(t), Frame::Udp { id, role, port, data }) => {
                self.server_udp(t, id, role, port, data);
            }
            (Side::Client, Frame::Udp { id, data, .. }) => {
                let mut st = self.state.lock().unwrap();
                if let Some(fl) = st.flows.get_mut(&id) {
                    fl.last = Instant::now();
                    if let FlowKind::Client { sock, src, .. } = &fl.kind {
                        if sock.try_send_to(&data, *src).is_err() {
                            // not yet marked writable: send from a task instead
                            let (s, to) = (sock.clone(), *src);
                            tokio::spawn(async move {
                                let _ = s.send_to(&data, to).await;
                            });
                        }
                    }
                }
            }
            (_, Frame::Peer { peer, sport, port, data }) => match (&self.side, &self.peer) {
                (Side::Server(_), Some(PeerLink::Server { hub, n, token })) => hub.route(*n, *token, peer, sport, port, data),
                (Side::Client, Some(PeerLink::Client(_, Some(d)))) if !d.first(Way::Relay, peer, sport, port, &data) => {}
                (Side::Client, Some(PeerLink::Client(ps, _))) => self.out.counts.count(Dir::Received, ps.deliver(peer, sport, port, &data)),
                _ => {}
            },
            (Side::Client, Frame::Status(json)) => {
                if let Some(write) = self.on_status.get() {
                    write(&json);
                }
            }
            (Side::Client, Frame::Ways(json)) => {
                if let (Some(PeerLink::Client(_, Some(d))), Ok(ways)) = (&self.peer, serde_json::from_slice(&json)) {
                    d.ways(&ways);
                }
            }
            (Side::Client, Frame::Company(json)) => {
                if let Some(t) = self.take_over.get() {
                    t.company(&json);
                }
            }
            (Side::Client, Frame::Guardian { last, data }) => {
                if let Some(t) = self.take_over.get() {
                    t.guardian(&data, last);
                }
            }
            (Side::Client, Frame::Run { first, data }) => {
                if let Some(t) = self.take_over.get() {
                    t.run(&data, first);
                }
            }
            (Side::Server(_), Frame::Company(json)) => {
                if let (Some(PeerLink::Server { hub, n, token }), Ok(v)) = (&self.peer, serde_json::from_slice::<serde_json::Value>(&json)) {
                    if let Some(score) = v["score"].as_u64() {
                        hub.score(*n, *token, score);
                    }
                    self.measure.links(&v["links"]);
                }
            }
            (Side::Server(_), Frame::Status(_) | Frame::Ways(_) | Frame::Guardian { .. } | Frame::Run { .. }) => return Err(End::Protocol("STATUS, WAYS, GUARDIAN or RUN sent to a server".into())),
            (Side::Client, Frame::OpenTcp { .. }) => {
                return Err(End::Protocol("OPEN_TCP sent to a client".into()))
            }
            (Side::Server(_), Frame::OpenResult { .. }) => {
                return Err(End::Protocol("OPEN_RESULT sent to a server".into()))
            }
        }
        Ok(())
    }

    /// The frame loop: decode, dispatch, ping, time out, sweep idle flows.
    pub async fn run(self: Arc<Self>, mut in_rx: mpsc::Receiver<Vec<u8>>) -> End {
        let started = Instant::now();
        let quick = self.quick.load(Ordering::Relaxed);
        let mut tick = tokio::time::interval(if quick { QUICK_PING } else { TICK });
        tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
        let mut last_rx = Instant::now();
        let mut last_ping = Instant::now();
        let mut ping_window = Instant::now();
        let mut pings = 0u32;
        loop {
            tokio::select! {
                m = in_rx.recv() => match m {
                    None => return End::Closed,
                    Some(bytes) => {
                        last_rx = Instant::now();
                        match Frame::decode(&bytes) {
                            Err(e) => return End::Protocol(e.to_string()),
                            Ok(Frame::Ping(_)) if {
                                if ping_window.elapsed() >= Duration::from_secs(1) {
                                    ping_window = Instant::now();
                                    pings = 0;
                                }
                                pings += 1;
                                pings > PINGS_PER_SEC
                            } => {}
                            Ok(Frame::Pong(n)) => self.measure.trip((started.elapsed().as_millis() as u64).saturating_sub(n)),
                            Ok(Frame::Data { id, data }) => {
                                if let Err(e) = self.data_frame(id, data).await { return e }
                            }
                            Ok(f) => if let Err(e) = self.handle(f) { return e },
                        }
                        if self.out.overflowed() {
                            return End::Overload("outgoing queue over the hard cap".into());
                        }
                    }
                },
                due = tick.tick() => {
                    self.measure.late(due.elapsed());
                    if self.out.overflowed() {
                        return End::Overload("outgoing queue over the hard cap".into());
                    }
                    if last_rx.elapsed() >= DEAD_AFTER {
                        return End::Timeout;
                    }
                    if quick {
                        // past the data that waits: an upload must not look like a dead line
                        self.out.pass(&Frame::Ping(started.elapsed().as_millis() as u64));
                    }
                    if last_ping.elapsed() >= PING_EVERY {
                        last_ping = Instant::now();
                        if !quick {
                            self.out.send(&Frame::Ping(started.elapsed().as_millis() as u64));
                        }
                        if let Some(links) = self.links() {
                            self.out.send(&Frame::Company(links));
                        }
                    }
                    self.sweep_flows();
                }
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    async fn loopback_pair() -> (TcpStream, TcpStream) {
        let l = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
        let addr = l.local_addr().unwrap();
        let (a, b) = tokio::join!(TcpStream::connect(addr), l.accept());
        (a.unwrap(), b.unwrap().0)
    }

    #[tokio::test]
    async fn what_the_games_say_to_each_other_passes_what_waits() {
        let (out, mut rx) = out_queue();
        for _ in 0..8 {
            out.send_data(1, &[0; MAX_DATA]);
        }
        let peer = Frame::Peer { peer: 2, sport: 2001, port: 2001, data: b"now".to_vec() };
        out.send(&peer);
        assert_eq!(Frame::decode(&rx.recv().await.unwrap()).unwrap(), peer);
        for _ in 0..8 {
            assert!(matches!(Frame::decode(&rx.recv().await.unwrap()).unwrap(), Frame::Data { .. }));
        }
        assert_eq!(out.queued(), 0);
        drop(out);
        assert!(rx.recv().await.is_none());
    }

    /// A client mux that was told the server offers items, with one items stream (id 1) open to a fake program.
    async fn items_stream() -> (Arc<Mux>, OutRx, TcpStream) {
        let (out, rx) = out_queue();
        let m = Mux::with_items(Side::Client, out, Arc::new(Allowlist::standard()), "t".into(), Limits::default(), Some(0));
        let (app, app_far) = loopback_pair().await;
        m.client_open_items(app_far);
        (m, rx, app)
    }

    async fn read_all(s: &mut TcpStream) -> Vec<u8> {
        let mut v = Vec::new();
        tokio::time::timeout(Duration::from_secs(5), s.read_to_end(&mut v)).await.unwrap().unwrap();
        v
    }

    #[test]
    fn unavailable_response_is_well_formed() {
        let r = String::from_utf8(items_unavailable_response()).unwrap();
        let (head, body) = r.split_once("\r\n\r\n").unwrap();
        assert!(head.starts_with("HTTP/1.1 503 Service Unavailable\r\n"));
        assert!(head.contains("\r\nContent-Type: text/html; charset=utf-8"));
        assert!(head.contains("\r\nCache-Control: no-store"));
        assert!(head.contains("\r\nConnection: close"));
        assert!(head.contains(&format!("\r\nContent-Length: {}", body.len())));
        assert!(body.contains("Items is not available in this session."));
        assert!(body.contains("Items works in Orbit and Mission 1, where your Guardian is saved."));
        assert!(!body.contains("<script") && !body.contains("http"));
    }

    #[test]
    fn http_sniff() {
        assert!(looks_like_http(b"GET / HTTP/1.1\r\n"));
        assert!(looks_like_http(b"POST /x"));
        assert!(!looks_like_http(b""));
        assert!(!looks_like_http(b"GE"));
        assert!(!looks_like_http(b"\x16\x03\x01\x02"));
        assert!(!looks_like_http(b"get / HTTP/1.1"));
        assert!(!looks_like_http(b"GET"));
    }

    #[tokio::test]
    async fn closed_with_no_bytes_after_http_request_gets_503() {
        let (m, _rx, mut app) = items_stream().await;
        app.write_all(b"GET / HTTP/1.1\r\nHost: x\r\n\r\n").await.unwrap();
        tokio::time::sleep(Duration::from_millis(50)).await;
        m.handle(Frame::Close { id: 1 }).unwrap();
        assert_eq!(read_all(&mut app).await, items_unavailable_response());
    }

    #[tokio::test]
    async fn refused_open_gets_503_and_close_before_request_still_does() {
        let (m, _rx, mut app) = items_stream().await;
        m.handle(Frame::OpenResult { id: 1, status: ST_FAILED }).unwrap();
        tokio::time::sleep(Duration::from_millis(50)).await;
        app.write_all(b"GET / HTTP/1.1\r\n\r\n").await.unwrap();
        assert_eq!(read_all(&mut app).await, items_unavailable_response());
    }

    #[tokio::test]
    async fn closed_after_upstream_bytes_adds_nothing() {
        let (m, _rx, mut app) = items_stream().await;
        app.write_all(b"GET / HTTP/1.1\r\n\r\n").await.unwrap();
        tokio::time::sleep(Duration::from_millis(50)).await;
        m.data_frame(1, b"HTTP/1.1 200 OK\r\n".to_vec()).await.unwrap();
        m.handle(Frame::Close { id: 1 }).unwrap();
        assert_eq!(read_all(&mut app).await, b"HTTP/1.1 200 OK\r\n");
    }

    #[tokio::test]
    async fn closed_after_non_http_bytes_adds_nothing() {
        let (m, _rx, mut app) = items_stream().await;
        app.write_all(&[0x16, 0x03, 0x01, 0x02, 0x00]).await.unwrap();
        tokio::time::sleep(Duration::from_millis(50)).await;
        m.handle(Frame::Close { id: 1 }).unwrap();
        assert!(read_all(&mut app).await.is_empty());
    }

    #[tokio::test]
    async fn game_streams_are_never_answered() {
        let (out, _rx) = out_queue();
        let m = Mux::new(Side::Client, out, Arc::new(Allowlist::standard()), "t".into());
        let (mut app, app_far) = loopback_pair().await;
        m.client_open_tcp(0, 80, app_far);
        app.write_all(b"GET / HTTP/1.1\r\n\r\n").await.unwrap();
        tokio::time::sleep(Duration::from_millis(50)).await;
        m.handle(Frame::Close { id: 1 }).unwrap();
        assert!(read_all(&mut app).await.is_empty());
    }
}
