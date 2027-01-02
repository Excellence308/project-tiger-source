// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Client mode: bind the game's local ports, then carry everything over one WebSocket.

use crate::mux::{out_queue, End, Limits, Mux, Side};
use crate::direct::Direct;
use crate::peer::{PeerLink, PeerSockets, MAX_PEERS, OLD_PEERS, PEER_PORTS};
use crate::ports::Allowlist;
use crate::takeover::{Outage, TakeOver, Way, TRIES};
use crate::ws::{pump, Ack, Again, BoxSink, BoxStream, Hello, Line, Resume, WsIn, WsOut, MAX_MESSAGE, SUBPROTOCOL};
use futures_util::{SinkExt, StreamExt};
use std::fmt;
use std::net::{IpAddr, Ipv4Addr, SocketAddr};
use std::sync::Arc;
use std::sync::Mutex;
use std::time::{Duration, Instant};
use tokio::net::{TcpListener, UdpSocket};
use tokio::sync::{mpsc, oneshot, watch};
use tokio::task::AbortHandle;
use tokio_tungstenite::tungstenite::client::IntoClientRequest;
use tokio_tungstenite::tungstenite::protocol::frame::coding::CloseCode;
use tokio_tungstenite::tungstenite::protocol::{CloseFrame, WebSocketConfig};
use tokio_tungstenite::tungstenite::Message;
use tokio_tungstenite::Connector;

const CONNECT_TIMEOUT: Duration = Duration::from_secs(15);
/// The server may start a whole server set before answering the handshake.
const HANDSHAKE_TIMEOUT: Duration = Duration::from_secs(200);
/// A line that can be replaced is, after this long without a word: four unanswered pings. Twice as long each time it happens again
/// within a minute, so that a line which is only slow is not left over and over.
const QUIET: Duration = Duration::from_secs(2);
const QUIET_MOST: Duration = Duration::from_secs(16);
/// How long a session is tried to be kept: the server lets a silent one go after `mux::DEAD_AFTER`.
const KEEP_FOR: Duration = Duration::from_secs(40);
/// ... and when something answers in the server's place, which then is being started again or gone.
const NOT_THERE_FOR: Duration = Duration::from_secs(5);

#[derive(Clone)]
pub struct ClientConfig {
    pub url: String,
    pub key: String,
    pub install_id: String,
    pub release: String,
    pub launcher_version: String,
    /// One of `ws::SESSIONS`.
    pub session_name: String,
    /// How long "session busy" is retried (as a transient condition) before the client gives up.
    pub busy_retry: Duration,
    pub lab_addr: IpAddr,
    pub loop_addr: IpAddr,
    pub ports: Arc<Allowlist>,
    /// Added to every local listen port (tests only; the wire carries the canonical port).
    pub port_offset: u16,
    /// Added to every role 0 port below 1024 (TCP and UDP) the client binds, so a program that may not use
    /// low ports (Linux under Wine/Proton) can run it. The stream is still tagged with the original port.
    pub low_port_offset: u16,
    /// A port that can't be bound (another program holds it) is opened elsewhere and said with a `moved` line.
    pub move_taken_ports: bool,
    /// None: every role 1 port is bound on `loop_addr` (TCP and UDP). Some: only these TCP ports, no UDP.
    pub loop_ports: Option<Vec<u16>>,
    /// An activity index to ask the server for (only with the `mission1` session).
    pub activity: Option<u16>,
    /// Listen on 127.0.0.1:<port> for the item manager and carry each connection as an OPEN_ITEMS
    /// stream, but only once the server's Ack advertises items. None: off.
    pub items_port: Option<u16>,
    /// First two octets of the addresses the game uses between players (`<net>.0.N`); only with the
    /// `together` session. Another value lets two games share one PC (lab).
    pub peer_net: [u8; 2],
    /// Where the player's Discord status is written (`D1_DISCORD_STATUS_FILE`). None: the server is
    /// not asked for it.
    pub status_file: Option<std::path::PathBuf>,
    /// Reach the other players of the `together` session directly where that works (`crate::direct`).
    pub direct: bool,
    /// Go on with another player's PC when Our servers are gone (`crate::takeover`); only with the `together` session.
    pub take_over: Option<Arc<TakeOver>>,
    /// Where Our servers are now, when `url` stops answering. None: `url` stays.
    pub ask: Option<Arc<Ask>>,
}

/// Asks the website where Our servers are: after `TRIES` failed tries in a row, then once in `every`.
pub struct Ask {
    api: String,
    every: Duration,
    st: Mutex<Asked>,
}

#[derive(Default)]
struct Asked {
    /// The website's other address, once it answered.
    url: Option<String>,
    fails: u32,
    at: Option<Instant>,
}

impl Ask {
    pub fn new(api: String, every: Duration) -> Arc<Ask> {
        Arc::new(Ask { api, every, st: Mutex::default() })
    }

    /// One more failed try: whether to ask now.
    fn due(&self) -> bool {
        let mut s = self.st.lock().unwrap();
        s.fails += 1;
        let due = s.fails >= TRIES && s.at.is_none_or(|t| t.elapsed() >= self.every);
        if due {
            s.at = Some(Instant::now());
        }
        due
    }

    /// No answer, or none that can be used: None. Nothing of it is logged.
    async fn address(&self, key: &str) -> Option<String> {
        let web = reqwest::Client::builder()
            .tls_backend_preconfigured(tls_config().as_ref().clone())
            .redirect(reqwest::redirect::Policy::none())
            .timeout(Duration::from_secs(10))
            .build()
            .ok()?;
        // X-Again: nobody pressed Play, so the website does not count it
        let r = web.get(&self.api).bearer_auth(key).header("X-Again", "1").send().await.ok()?.error_for_status().ok()?;
        let v: serde_json::Value = serde_json::from_slice(&r.bytes().await.ok()?).ok()?;
        v["relay_url"].as_str().filter(|u| url_allowed(u)).map(str::to_string)
    }
}

/// One connection to Our servers, where the website says they are when the address at hand is dead.
async fn ours(cfg: &ClientConfig) -> Result<(BoxSink, BoxStream), String> {
    let Some(ask) = &cfg.ask else { return connect(&cfg.url).await };
    let url = ask.st.lock().unwrap().url.clone().unwrap_or_else(|| cfg.url.clone());
    let (up, moved) = match connect(&url).await {
        Ok(up) => (up, None),
        Err(e) if !ask.due() => return Err(e),
        Err(e) => match ask.address(&cfg.key).await.filter(|new| *new != url) {
            Some(new) => (connect(&new).await?, Some(new)),
            None => return Err(e),
        },
    };
    let mut s = ask.st.lock().unwrap();
    s.fails = 0;
    if moved.is_some() {
        tracing::info!("our servers are on another machine now");
        s.url = moved;
    }
    Ok(up)
}

/// The address block the fork emulator's games talk to each other on.
pub const DEFAULT_PEER_NET: [u8; 2] = [127, 78];

/// `--peer-net` is `127.<n>`: loopback only.
pub fn parse_peer_net(s: &str) -> Result<[u8; 2], String> {
    let bad = || format!("--peer-net: {s:?} is not 127.<0-255>");
    let (a, b) = s.split_once('.').ok_or_else(bad)?;
    match (a.parse::<u8>(), b.parse::<u8>()) {
        (Ok(127), Ok(b)) => Ok([127, b]),
        _ => Err(bad()),
    }
}

/// First port the system may reserve for privileged programs.
const LOW_PORT_LIMIT: u16 = 1024;

/// The local port the client binds for the allowlisted `port`: low role 0 ports move by `low_port_offset`.
fn listen_port(cfg: &ClientConfig, role: u8, port: u16) -> u16 {
    let low = if role == 0 && port < LOW_PORT_LIMIT {
        cfg.low_port_offset
    } else {
        0
    };
    port.saturating_add(low).saturating_add(cfg.port_offset)
}

/// The offset must keep the highest low port (1023) a valid port.
fn check_low_port_offset(n: u16) -> Result<(), String> {
    if u32::from(LOW_PORT_LIMIT - 1) + u32::from(n) > u32::from(u16::MAX) {
        return Err(format!(
            "--low-port-offset: {n} is too large (1023 + {n} must be at most 65535)"
        ));
    }
    Ok(())
}

/// Every port of `--loop-ports` must be a role 1 TCP port of the allowlist.
fn check_loop_ports(ports: &[u16], allow: &Allowlist) -> Result<(), String> {
    for &p in ports {
        if !allow.tcp_allowed(1, p) {
            return Err(format!("--loop-ports: {p} is not a loopback TCP port the relay carries"));
        }
    }
    Ok(())
}

#[derive(Debug)]
pub enum ClientEvent {
    Ready { session: String, slot: u32 },
    /// Another program holds the game's port `port` on this PC: the client listens on `host` instead.
    Moved { port: u16, host: u16 },
    Reconnecting,
    /// Our servers don't answer, and the game has not started yet: this client goes on trying, and looks for a player's PC.
    Waiting,
    /// Whose servers the game is on, when that changed: ours, this PC, a player's PC, none.
    Servers(&'static str),
    /// The items listener is up on 127.0.0.1 at this port (the real one, also when `--items-port 0` asked for any).
    Items { port: u16 },
    /// This PC's game is player `n` of the shared set; the launcher starts it with D1_NET_SELF=10.78.0.<n>.
    PeerAddress { n: u8, player: String },
    /// Player `n` is reached directly, or through the server again.
    Way { n: u8, direct: bool },
    /// How this PC's connection to Our servers is, in a word, and why; said when that changes.
    Connection { word: &'static str, why: &'static str },
    /// The server does not offer the items stream (said once, and again when it stops offering it after a reconnect).
    ItemsNotOffered,
    /// The server offers items but the local port could not be bound; the session goes on without them.
    ItemsCannotBind,
}

impl ClientEvent {
    /// The stdout line for this event (the launcher's scripts match these exactly).
    pub fn line(&self) -> String {
        match self {
            ClientEvent::Ready { session, slot } => format!("d1-relay: ready session={session} slot={slot}"),
            ClientEvent::Servers(whose) => format!("d1-relay: servers {whose}"),
            ClientEvent::Reconnecting => "d1-relay: reconnecting".to_string(),
            ClientEvent::Waiting => "d1-relay: waiting".to_string(),
            ClientEvent::Moved { port, host } => format!("d1-relay: moved {port}={host}"),
            ClientEvent::Way { n, direct } => format!("d1-relay: player {n} {}", if *direct { "direct" } else { "through the server" }),
            ClientEvent::Connection { word, why: "" } => format!("d1-relay: connection {word}"),
            ClientEvent::Connection { word, why } => format!("d1-relay: connection {word}: {why}"),
            ClientEvent::PeerAddress { n, player } => format!("d1-relay: peer address=10.78.0.{n} player={player}"),
            ClientEvent::Items { port } => format!("d1-relay: items port={port}"),
            ClientEvent::ItemsNotOffered => "d1-relay: items not offered".to_string(),
            ClientEvent::ItemsCannotBind => "d1-relay: items cannot bind".to_string(),
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum ItemsState {
    Listening(u16),
    NotOffered,
    CannotBind,
}

#[derive(Debug)]
pub enum ClientError {
    Bind { addr: IpAddr, port: u16, err: std::io::Error },
    Refused(String),
    /// A bad option, found before anything was bound.
    Config(String),
    /// The server ended this session on purpose; the client does not reconnect.
    Ended(String),
}

impl fmt::Display for ClientError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            ClientError::Bind { addr, port, err } => {
                write!(f, "d1-relay: cannot bind {addr}:{port}: {err}")
            }
            ClientError::Refused(e) => write!(f, "d1-relay: refused: {e}"),
            ClientError::Ended(e) => write!(f, "d1-relay: ended: {e}"),
            ClientError::Config(e) => write!(f, "d1-relay: {e}"),
        }
    }
}

impl std::error::Error for ClientError {}

impl ClientError {
    pub fn exit_code(&self) -> i32 {
        match self {
            ClientError::Bind { .. } | ClientError::Config(_) => 2,
            ClientError::Refused(_) => 3,
            ClientError::Ended(_) => 4,
        }
    }
}

struct Guard(Vec<AbortHandle>);

impl Drop for Guard {
    fn drop(&mut self) {
        for h in &self.0 {
            h.abort();
        }
    }
}

type Current = watch::Receiver<Option<Arc<Mux>>>;

/// One listener the client needs: the guest's `port`, bound at the host port `lport`.
struct Want {
    role: u8,
    addr: IpAddr,
    udp: bool,
    port: u16,
    lport: u16,
}

enum Bound {
    Tcp(std::net::TcpListener),
    Udp(std::net::UdpSocket),
}

fn bind_one(addr: SocketAddr, udp: bool) -> std::io::Result<Bound> {
    if udp {
        let s = std::net::UdpSocket::bind(addr)?;
        s.set_nonblocking(true)?;
        Ok(Bound::Udp(s))
    } else {
        let l = std::net::TcpListener::bind(addr)?;
        l.set_nonblocking(true)?;
        Ok(Bound::Tcp(l))
    }
}

/// All of `group` or none: each at its own host port, or all at `moved`.
fn bind_group(wants: &[Want], group: &[usize], moved: Option<u16>) -> Result<Vec<Bound>, ClientError> {
    group
        .iter()
        .map(|&i| {
            let w = &wants[i];
            let port = moved.unwrap_or(w.lport);
            bind_one(SocketAddr::new(w.addr, port), w.udp).map_err(|err| ClientError::Bind { addr: w.addr, port, err })
        })
        .collect()
}

/// Where a taken port `p` may move: `MOVED_BASE + p % 10000 + 100 * i`, i = 1..=20.
const MOVED_BASE: u16 = 20000;

fn moved_candidates(p: u16) -> impl Iterator<Item = u16> {
    (1..=20u16).map(move |i| MOVED_BASE + p % 10000 + 100 * i)
}

/// Bind every listener; also returns the ports that moved, as (guest port, host port).
fn bind_all(cfg: &ClientConfig, cur: &Current) -> Result<(Guard, Vec<(u16, u16)>), ClientError> {
    let mut guard = Guard(Vec::new());
    check_low_port_offset(cfg.low_port_offset).map_err(ClientError::Config)?;
    if let Some(lp) = &cfg.loop_ports {
        check_loop_ports(lp, &cfg.ports).map_err(ClientError::Config)?;
    }
    let mut wants = Vec::new();
    for (role, addr, rp) in [
        (0u8, cfg.lab_addr, &cfg.ports.role0),
        (1u8, cfg.loop_addr, &cfg.ports.role1),
    ] {
        let only = if role == 1 { cfg.loop_ports.as_ref() } else { None };
        for &port in rp.tcp.iter().filter(|p| only.is_none_or(|o| o.contains(p))) {
            wants.push(Want { role, addr, udp: false, port, lport: listen_port(cfg, role, port) });
        }
        for &port in rp.udp.iter().filter(|_| only.is_none()) {
            wants.push(Want { role, addr, udp: true, port, lport: listen_port(cfg, role, port) });
        }
    }
    // never move a port onto a number this client needs for something else
    let mut used: Vec<u16> = wants.iter().flat_map(|w| [w.port, w.lport]).chain(cfg.items_port).collect();
    let mut socks: Vec<Option<Bound>> = wants.iter().map(|_| None).collect();
    let mut moved = Vec::new();
    for i in 0..wants.len() {
        if socks[i].is_some() {
            continue;
        }
        let p = wants[i].port;
        // moving: every address and protocol of one port goes together
        let group: Vec<usize> = if cfg.move_taken_ports {
            (i..wants.len()).filter(|&j| wants[j].port == p).collect()
        } else {
            vec![i]
        };
        let bound = match bind_group(&wants, &group, None) {
            Ok(b) => b,
            Err(e) if cfg.move_taken_ports => {
                let (q, b) = moved_candidates(p)
                    .filter(|q| !used.contains(q))
                    .find_map(|q| bind_group(&wants, &group, Some(q)).ok().map(|b| (q, b)))
                    .ok_or(e)?;
                used.push(q);
                moved.push((p, q));
                b
            }
            Err(e) => return Err(e),
        };
        for (j, b) in group.into_iter().zip(bound) {
            socks[j] = Some(b);
        }
    }
    for (w, sock) in wants.into_iter().zip(socks) {
        let Want { role, addr, port, lport, .. } = w;
        let fail = |err| ClientError::Bind { addr, port: lport, err };
        let cur = cur.clone();
        let task = match sock.expect("every listener is bound") {
            Bound::Tcp(std_l) => {
                let l = TcpListener::from_std(std_l).map_err(fail)?;
                tokio::spawn(async move {
                    loop {
                        match l.accept().await {
                            Ok((sock, _)) => {
                                let m = cur.borrow().clone();
                                if let Some(m) = m {
                                    m.client_open_tcp(role, port, sock);
                                } // not connected: drop the connection
                            }
                            Err(_) => tokio::time::sleep(Duration::from_millis(50)).await,
                        }
                    }
                })
            }
            Bound::Udp(std_s) => {
                let sock = Arc::new(UdpSocket::from_std(std_s).map_err(fail)?);
                tokio::spawn(async move {
                    let mut buf = vec![0u8; 65536];
                    loop {
                        match sock.recv_from(&mut buf).await {
                            Ok((n, src)) => {
                                let m = cur.borrow().clone();
                                if let Some(m) = m {
                                    m.client_udp(&sock, role, port, src, &buf[..n]);
                                }
                            }
                            // Windows reports ICMP port-unreachable as a recv error.
                            Err(_) => tokio::time::sleep(Duration::from_millis(20)).await,
                        }
                    }
                })
            }
        };
        guard.0.push(task.abort_handle());
    }
    Ok((guard, moved))
}

/// The highest player number this PC has an address for. A Mac has only those `d1-mac.sh net-up` added (twelve until now).
fn peers_here(net: [u8; 2]) -> u8 {
    let has = |m: &u8| std::net::UdpSocket::bind((Ipv4Addr::new(net[0], net[1], 0, *m), 0)).is_ok();
    (OLD_PEERS + 1..=MAX_PEERS).take_while(has).last().unwrap_or(OLD_PEERS)
}

/// Stand in for every other player: bind `<net>.0.M:p` for each M but `me` and each peer port. A
/// datagram from the game's own address becomes a PEER frame for player M. A bind that fails is a
/// warning, not an end of the client.
fn bind_peers(cfg: &ClientConfig, me: u8, cur: &Current) -> Arc<PeerSockets> {
    let mut ps = PeerSockets { me, net: cfg.peer_net, socks: Default::default(), tasks: Vec::new() };
    let game = ps.game_addr();
    for m in (1..=peers_here(cfg.peer_net)).filter(|m| *m != me) {
        for port in PEER_PORTS {
            let addr = SocketAddr::new(Ipv4Addr::new(cfg.peer_net[0], cfg.peer_net[1], 0, m).into(), port);
            let sock = std::net::UdpSocket::bind(addr)
                .and_then(|s| s.set_nonblocking(true).map(|_| s))
                .and_then(UdpSocket::from_std);
            let sock = match sock {
                Ok(s) => Arc::new(s),
                Err(e) => {
                    tracing::warn!(peer = m, port, "cannot bind a peer address: {}", e.kind());
                    continue;
                }
            };
            ps.socks.insert((m, port), sock.clone());
            let cur = cur.clone();
            ps.tasks.push(
                tokio::spawn(async move {
                    let mut buf = vec![0u8; 4096];
                    loop {
                        match sock.recv_from(&mut buf).await {
                            Ok((n, SocketAddr::V4(src))) if *src.ip() == game && PEER_PORTS.contains(&src.port()) => {
                                let mux = cur.borrow().clone();
                                if let Some(mux) = mux {
                                    mux.client_peer(m, src.port(), port, &buf[..n]);
                                }
                            }
                            Ok(_) => {} // not from the game: dropped
                            // Windows reports ICMP port-unreachable as a recv error.
                            Err(_) => tokio::time::sleep(Duration::from_millis(20)).await,
                        }
                    }
                })
                .abort_handle(),
            );
        }
    }
    Arc::new(ps)
}

/// The items listener: loopback only, whatever else the client binds.
pub(crate) fn bind_items(port: u16) -> std::io::Result<TcpListener> {
    let std_l = std::net::TcpListener::bind(SocketAddr::new(IpAddr::V4(std::net::Ipv4Addr::LOCALHOST), port))?;
    std_l.set_nonblocking(true)?;
    TcpListener::from_std(std_l)
}

/// Accept items connections for as long as the client runs; each goes to the current session, which
/// drops it unless that session's server advertised items.
fn spawn_items_listener(l: TcpListener, cur: Current) -> AbortHandle {
    tokio::spawn(async move {
        loop {
            match l.accept().await {
                Ok((sock, _)) => {
                    let m = cur.borrow().clone();
                    if let Some(m) = m {
                        m.client_open_items(sock);
                    }
                }
                Err(_) => tokio::time::sleep(Duration::from_millis(50)).await,
            }
        }
    })
    .abort_handle()
}

fn tls_config() -> Arc<rustls::ClientConfig> {
    let roots = rustls::RootCertStore { roots: webpki_roots::TLS_SERVER_ROOTS.to_vec() };
    // rustls 0.23.48 deprecated the ring provider ("no support for post-quantum algorithms"). We keep it
    // on purpose: the workspace pins one provider (ring), and aws-lc-rs would add the X25519MLKEM768 key
    // share to every handshake, a TLS behaviour change. Move when we choose to take that.
    #[allow(deprecated)]
    let provider = rustls::crypto::ring::default_provider();
    let cfg = rustls::ClientConfig::builder_with_provider(Arc::new(provider))
        .with_safe_default_protocol_versions()
        .expect("rustls protocol versions")
        .with_root_certificates(roots)
        .with_no_client_auth();
    Arc::new(cfg)
}

/// Whether the relay address may be used: `wss://` (any letter case) as before, or plain `ws://` only to this PC's own loopback
/// address, so the tester key never crosses a network in clear. The `ws://` grammar (the launcher and the session scripts hold the same):
/// host exactly `127.0.0.1`, `localhost` (any case) or `[::1]`; an optional `:port` of 1 to 5 digits with a value of 1 to 65535; then
/// nothing or a path starting with `/` (no user info, `?` or `#` before it); printable ASCII, no blanks, quotes or backslash; at most 512
/// bytes. Anything that is not `wss://` or `ws://` is refused.
pub fn url_allowed(url: &str) -> bool {
    let b = url.as_bytes();
    if b.len() >= 6 && b[..6].eq_ignore_ascii_case(b"wss://") {
        return true;
    }
    if b.len() < 5 || !b[..5].eq_ignore_ascii_case(b"ws://") {
        return false;
    }
    if b.len() > 512 || b.iter().any(|&c| c <= 0x20 || c >= 0x7F || matches!(c, b'"' | b'\'' | b'`' | b'\\')) {
        return false;
    }
    let rest = &url[5..];
    let authority = rest.split('/').next().unwrap_or("");
    let (host, tail) = if authority.len() >= 5 && authority[..5].eq_ignore_ascii_case("[::1]") {
        ("[::1]", &authority[5..])
    } else {
        match authority.find(':') {
            Some(i) => (&authority[..i], &authority[i..]),
            None => (authority, ""),
        }
    };
    if !(host == "127.0.0.1" || host.eq_ignore_ascii_case("localhost") || host == "[::1]") {
        return false;
    }
    match tail.strip_prefix(':') {
        None => tail.is_empty(),
        Some(p) => p.len() <= 5 && !p.is_empty() && p.bytes().all(|c| c.is_ascii_digit()) && matches!(p.parse::<u32>(), Ok(1..=65535)),
    }
}

async fn connect(url: &str) -> Result<(BoxSink, BoxStream), String> {
    if !url_allowed(url) {
        return Err("plain ws:// is only for this PC's own address".to_string());
    }
    let mut req = url.into_client_request().map_err(|_| "bad url".to_string())?;
    req.headers_mut().insert(
        "Sec-WebSocket-Protocol",
        SUBPROTOCOL.parse().map_err(|_| "bad subprotocol".to_string())?,
    );
    let connector = url.starts_with("wss://").then(|| Connector::Rustls(tls_config()));
    let wsc = WebSocketConfig::default().max_message_size(Some(MAX_MESSAGE)).max_frame_size(Some(MAX_MESSAGE));
    let (ws, resp) = tokio::time::timeout(
        CONNECT_TIMEOUT,
        tokio_tungstenite::connect_async_tls_with_config(req, Some(wsc), true, connector),
    )
    .await
    .map_err(|_| "connect timeout".to_string())?
    .map_err(|e| match e {
        tokio_tungstenite::tungstenite::Error::Http(r) => format!("http status {}", r.status()),
        tokio_tungstenite::tungstenite::Error::Tls(_) => "tls error".to_string(),
        tokio_tungstenite::tungstenite::Error::Io(e) if e.kind() == std::io::ErrorKind::ConnectionRefused => "connection refused".to_string(),
        _ => "connection failed".to_string(), // never echo addresses
    })?;
    let proto = resp.headers().get("Sec-WebSocket-Protocol").and_then(|v| v.to_str().ok());
    if proto != Some(SUBPROTOCOL) {
        return Err("server did not select subprotocol d1-relay.v1".into());
    }
    let (sink, stream) = ws.split();
    let stream: BoxStream = Box::pin(stream.map(|r| {
        r.map_err(|e| e.to_string()).map(|m| match m {
            Message::Text(t) => WsIn::Text(t.to_string()),
            Message::Binary(b) => WsIn::Binary(b.to_vec()),
            Message::Close(cf) => WsIn::Close(cf.map(|c| u16::from(c.code))),
            _ => WsIn::Other,
        })
    }));
    let sink: BoxSink = Box::pin(sink.sink_map_err(|e| e.to_string()).with(|o: WsOut| async move {
        Ok::<Message, String>(match o {
            WsOut::Text(t) => Message::Text(t.into()),
            WsOut::Binary(b) => Message::Binary(b.into()),
            WsOut::Close(code) => Message::Close(Some(CloseFrame {
                code: CloseCode::from(code),
                reason: "".into(),
            })),
        })
    }));
    Ok((sink, stream))
}

/// A session that is there, not yet in use.
pub struct Dialled {
    sink: BoxSink,
    stream: BoxStream,
    session: String,
    slot: u32,
    items: bool,
    peer: Option<u8>,
    player: String,
    /// The session can go on over another connection.
    again: bool,
}

enum Attempt {
    Up(Dialled),
    Refused(String),
    Failed(String),
}

/// One try at Our servers.
async fn dial(cfg: &ClientConfig, direct: Option<String>, number: Option<u8>) -> Attempt {
    match ours(cfg).await {
        Ok((sink, stream)) => handshake(cfg, direct, number, sink, stream, true).await,
        Err(e) => Attempt::Failed(e),
    }
}

fn hello(cfg: &ClientConfig, direct: Option<String>, number: Option<u8>, ours: bool) -> Hello {
    Hello {
        v: 1,
        session: cfg.session_name.clone(),
        tester_key: if ours { cfg.key.clone() } else { String::new() },
        install_id: if ours { cfg.install_id.clone() } else { String::new() },
        launcher_version: cfg.launcher_version.clone(),
        release: cfg.release.clone(),
        activity: cfg.activity,
        status: cfg.status_file.is_some() || cfg.take_over.is_some(),
        direct,
        take_over: cfg.take_over.as_ref().map(|t| t.offer()),
        number,
        peers: Some(peers_here(cfg.peer_net)),
        resume: ours.then(|| Resume { session: String::new(), got: 0 }),
    }
}

/// One try to take `session` to a new connection. Err(true): the server, or what stands before it, says it isn't there.
async fn dial_again(cfg: &ClientConfig, session: &str, again: &Again, quiet: Duration) -> Result<Option<Line>, bool> {
    let url = cfg.ask.as_ref().and_then(|a| a.st.lock().unwrap().url.clone()).unwrap_or_else(|| cfg.url.clone());
    let (mut sink, mut stream) = connect(&url).await.map_err(|e| e.starts_with("http status") || e == "connection refused")?;
    if !again.lost(quiet) {
        return Ok(None); // the old one came back, and the server was told nothing yet
    }
    let hello = Hello { resume: Some(Resume { session: session.into(), got: again.got() }), ..hello(cfg, None, None, true) };
    sink.send(WsOut::Text(serde_json::to_string(&hello).unwrap())).await.map_err(|_| false)?;
    let Some(Ok(WsIn::Text(t))) = stream.next().await else { return Err(false) };
    match serde_json::from_str::<Ack>(&t) {
        Ok(Ack { ok: true, session: Some(s), resume: Some((has, from)), .. }) if s == session => Ok(Some(Line { sink, stream, has, from: Some(from), ack: None })),
        _ => Err(true),
    }
}

/// Watches over the line of one session, and takes the session to a new one when it breaks or falls silent: the game's streams stay, and
/// notice a pause at most. Without this every break, however short, puts the player back to the title screen. Says how the connection is, too.
async fn keep(cfg: ClientConfig, session: String, mux: Arc<Mux>, again: Arc<Again>, to: mpsc::Sender<Line>, give_up: oneshot::Sender<End>, events: mpsc::UnboundedSender<ClientEvent>) {
    const LOOK: Duration = Duration::from_millis(100);
    let (mut quiet, mut moved) = (QUIET, None::<Instant>);
    let (mut said, mut looked) = ("", Instant::now());
    let mut say = |word: &'static str, why: &'static str| {
        if said != word {
            said = word;
            let _ = events.send(ClientEvent::Connection { word, why });
        }
    };
    loop {
        tokio::time::sleep(LOOK).await;
        if !again.lost(quiet) {
            if looked.elapsed() >= Duration::from_secs(5) {
                looked = Instant::now();
                match mux.measure.word() {
                    ("Good", _) if moved.is_some_and(|t| t.elapsed() < Duration::from_secs(60)) => say("Unsteady", "the connection broke for a moment"),
                    (word, why) => say(word, why),
                }
            }
            continue;
        }
        // a PC that was busy or asleep: what has come meanwhile is read first
        tokio::time::sleep(LOOK).await;
        let (since, mut not_there) = (Instant::now().checked_sub(again.silent()).unwrap_or_else(Instant::now), None::<Instant>);
        let mut tries = 0;
        while again.lost(quiet) {
            tries += 1;
            match tokio::time::timeout(Duration::from_secs(2 + tries), dial_again(&cfg, &session, &again, quiet)).await {
                Ok(Ok(Some(line))) => {
                    tracing::info!(%session, tries, silent_ms = since.elapsed().as_millis() as u64, "the session goes on over another connection");
                    let now = Instant::now();
                    quiet = if moved.is_some_and(|t| now - t < Duration::from_secs(60)) { (quiet * 2).min(QUIET_MOST) } else { QUIET };
                    (moved, looked) = (Some(now), now);
                    again.renewed();
                    if to.send(line).await.is_err() {
                        return;
                    }
                    say("Unsteady", "the connection broke for a moment");
                    break;
                }
                Ok(Err(true)) if not_there.get_or_insert_with(Instant::now).elapsed() >= NOT_THERE_FOR => {
                    let _ = give_up.send(End::Closed);
                    return;
                }
                _ => say("Bad", "no answer from our servers; trying again"),
            }
            if since.elapsed() >= KEEP_FOR {
                let _ = give_up.send(End::Timeout);
                return;
            }
            tokio::time::sleep(LOOK * 3).await;
        }
    }
}

/// `ours`: false on another player's PC, which gets neither the tester key nor the install id: the connection itself says who this is.
async fn handshake(cfg: &ClientConfig, direct: Option<String>, number: Option<u8>, mut sink: BoxSink, mut stream: BoxStream, ours: bool) -> Attempt {
    let hello = hello(cfg, direct, number, ours);
    if sink.send(WsOut::Text(serde_json::to_string(&hello).unwrap())).await.is_err() {
        return Attempt::Failed("send failed".into());
    }
    match tokio::time::timeout(HANDSHAKE_TIMEOUT, stream.next()).await {
        Ok(Some(Ok(WsIn::Text(t)))) => match serde_json::from_str::<Ack>(&t) {
            // An older server ignores the activity and serves its default: refuse rather than
            // play something the tester did not pick.
            Ok(Ack { ok: true, activity, .. }) if activity != cfg.activity => {
                Attempt::Refused("the server did not take the chosen activity (it may be older)".into())
            }
            Ok(Ack { ok: true, session: Some(session), slot: Some(slot), items, peer, player, resume, .. }) => {
                Attempt::Up(Dialled { sink, stream, session, slot, items: items && ours, peer, player: player.unwrap_or_default(), again: resume.is_some() && ours })
            }
            Ok(Ack { ok: false, error, .. }) => Attempt::Refused(error.unwrap_or_else(|| "refused".into())),
            _ => Attempt::Failed("malformed handshake reply".into()),
        },
        Ok(_) => Attempt::Failed("connection closed during handshake".into()),
        Err(_) => Attempt::Failed("handshake timeout".into()),
    }
}

/// Close codes after which reconnecting would be wrong: 4001 (a newer session from this PC took
/// over, so reconnecting would fight it) and 4003 (staff ended it). Everything else reconnects: 4002
/// (the set stopped), 4004 (overload), any other code and a dropped connection. A revoked key (1008)
/// reconnects too and is then refused in the handshake, which ends the client with exit 3.
fn terminal(end: &End) -> Option<&'static str> {
    match end {
        End::PeerClose(4001) => Some("a newer session from this PC replaced this one"),
        End::PeerClose(4003) => Some("staff ended this session"),
        _ => None,
    }
}

/// Bind every listener, then keep a session up. Returns only on a bind failure (exit 2) or a
/// refused handshake (exit 3), or a close that must not be retried (exit 4); a dropped connection is retried with backoff 1, 2, 4 ... 30 s,
/// and so is `server full` once a session was up.
/// Dropping the future releases the listeners.
pub async fn run(cfg: ClientConfig, events: mpsc::UnboundedSender<ClientEvent>) -> ClientError {
    let (cur_tx, cur_rx) = watch::channel::<Option<Arc<Mux>>>(None);
    let (mut _guard, moved) = match bind_all(&cfg, &cur_rx) {
        Ok(g) => g,
        Err(e) => return e,
    };
    for (port, host) in moved {
        let _ = events.send(ClientEvent::Moved { port, host });
    }
    let mut items_bound: Option<u16> = None;
    let mut items_bind_failed = false;
    let mut items_state: Option<ItemsState> = None;
    // the stand-in sockets live across reconnects; rebound only when the number changes
    let mut peers: Option<Arc<PeerSockets>> = None;
    let mut peer_told: Option<u8> = None;
    let mut backoff = 1u64;
    let mut announced = false;
    let mut busy_since: Option<tokio::time::Instant> = None;
    // one writer across reconnects, so an unchanged status is not rewritten
    let status = cfg.status_file.clone().map(crate::status::file_writer);
    let direct = cfg.direct.then(|| {
        let events = events.clone();
        Direct::new(move |n, direct| {
            let _ = events.send(ClientEvent::Way { n, direct });
        })
    });
    let mut outage: Option<Outage> = None;
    let found: Arc<Mutex<Option<Dialled>>> = Arc::default();
    let mut fails = (Instant::now(), 0);
    loop {
        let key = || direct.as_ref().map(|d| d.key());
        // on another player's PC: whether it is this one
        let mut with_player = None;
        let number = peers.as_ref().map(|p| p.me);
        let ready = found.lock().unwrap().take();
        let attempt = match (ready, &mut outage) {
            (Some(d), _) => Attempt::Up(d),
            (None, None) => dial(&cfg, key(), number).await,
            (None, Some(o)) => match o.way().await {
                Way::Ours => dial(&cfg, key(), number).await,
                Way::Player { sink, stream, here } => {
                    with_player = Some(here);
                    handshake(&cfg, key(), number, sink, stream, false).await
                }
            },
        };
        if let (None, Attempt::Failed(_)) = (&outage, &attempt) {
            fails.1 += 1;
            if fails.1 == TRIES && !announced {
                let _ = events.send(ClientEvent::Waiting);
            }
        }
        if let (Some(t), None, Attempt::Failed(_)) = (&cfg.take_over, &outage, &attempt) {
            if t.gone(fails.1, fails.0) {
                let cfg = cfg.clone();
                match t.outage(move || { let cfg = cfg.clone(); async move { ours(&cfg).await.is_ok() } }).await {
                    Ok(o) => {
                        outage = Some(o);
                        t.moved(None);
                        let _ = events.send(ClientEvent::Servers("none"));
                        continue;
                    }
                    Err(e) => tracing::warn!("no way to the other players: {e:#}"),
                }
            }
        }
        match attempt {
            // the game has this number for as long as it runs
            Attempt::Up(d) if with_player.is_some() && peers.as_ref().is_some_and(|p| Some(p.me) != d.peer) => {
                tracing::warn!("the other player's PC gave this one another number");
                tokio::time::sleep(Duration::from_secs(5)).await;
                continue;
            }
            Attempt::Up(Dialled { sink, stream, session, slot, items, peer, player, again }) => {
                let came = outage.is_some();
                if with_player.is_none() && outage.take().is_some() {
                    let _ = events.send(ClientEvent::Servers("ours"));
                } else if let Some(here) = with_player {
                    let _ = events.send(ClientEvent::Servers(if here { "this PC" } else { "a player's PC" }));
                }
                backoff = 1;
                busy_since = None;
                tracing::info!(%session, slot, "relay session up");
                let (out, out_rx) = out_queue();
                // The listener opens only once the server has said it carries items, and stays up across
                // reconnects; a session whose server no longer offers items drops its connections.
                let advertised = cfg.items_port.is_some() && items;
                // What the launcher is told about items, sent after Ready and only when it changed.
                let mut item_event: Option<ClientEvent> = None;
                if let Some(port) = cfg.items_port {
                    if !items {
                        if items_state != Some(ItemsState::NotOffered) {
                            items_state = Some(ItemsState::NotOffered);
                            item_event = Some(ClientEvent::ItemsNotOffered);
                            tracing::info!("the server does not offer the items stream; not listening for it");
                        }
                    } else {
                        if items_bound.is_none() && !items_bind_failed {
                            match bind_items(port) {
                                Ok(l) => {
                                    let real = l.local_addr().map(|a| a.port()).unwrap_or(port);
                                    items_bound = Some(real);
                                    _guard.0.push(spawn_items_listener(l, cur_rx.clone()));
                                    tracing::info!(port = real, "items stream listening on 127.0.0.1");
                                }
                                Err(e) => {
                                    items_bind_failed = true;
                                    tracing::warn!(port, "cannot listen for the items stream: {}", e.kind());
                                }
                            }
                        }
                        let now = match items_bound {
                            Some(p) => ItemsState::Listening(p),
                            None => ItemsState::CannotBind,
                        };
                        if items_state != Some(now) {
                            items_state = Some(now);
                            item_event = Some(match now {
                                ItemsState::Listening(p) => ClientEvent::Items { port: p },
                                _ => ClientEvent::ItemsCannotBind,
                            });
                        }
                    }
                }
                if peers.as_ref().map(|p| p.me) != peer {
                    peers = peer.map(|n| bind_peers(&cfg, n, &cur_rx));
                    if let Some(d) = &direct {
                        d.sockets(peers.clone());
                    }
                }
                let mux = Mux::with_peer(
                    Side::Client,
                    out,
                    cfg.ports.clone(),
                    session.clone(),
                    Limits::default(),
                    advertised.then_some(0),
                    peers.clone().map(|p| PeerLink::Client(p, direct.clone())),
                );
                let (write, take) = (status.clone(), cfg.take_over.clone());
                if let Some(t) = &take {
                    t.begin(with_player.is_none());
                    let _ = mux.take_over.set(t.clone());
                }
                let _ = mux.on_status.set(Arc::new(move |json: &[u8]| {
                    if let Some(w) = &write {
                        w(json);
                    }
                    if let Some(t) = &take {
                        t.status(json);
                    }
                }));
                // install the session before announcing it: a connection accepted after Ready must find it
                let _ = cur_tx.send(Some(mux.clone()));
                if let (Some(t), true) = (&cfg.take_over, came) {
                    t.moved(Some(with_player.is_none()));
                }
                if peer.is_some() && peer != peer_told {
                    peer_told = peer;
                    let _ = events.send(ClientEvent::PeerAddress { n: peer.unwrap_or_default(), player: player.clone() });
                }
                if !announced {
                    announced = true;
                    let _ = events.send(ClientEvent::Ready { session: session.clone(), slot });
                }
                if let Some(ev) = item_event {
                    let _ = events.send(ev);
                }
                let (mut kill, mut watching) = (None, None);
                if let (Some(here), Some(o)) = (with_player, &outage) {
                    let (tx, rx) = oneshot::channel();
                    let (cfg, direct) = (cfg.clone(), direct.clone());
                    let ours = move || {
                        let (cfg, key) = (cfg.clone(), direct.as_ref().map(|d| d.key()));
                        async move {
                            match dial(&cfg, key, peer).await {
                                Attempt::Up(d) => Some(d),
                                _ => None,
                            }
                        }
                    };
                    (kill, watching) = (Some(rx), Some(o.watch(here, ours, tx, found.clone())));
                }
                // another player's PC is reached over a connection that changes its path by itself
                let mut keeper = None;
                let again = again.then(|| {
                    let (to, lines) = mpsc::channel(1);
                    let (give_up, rx) = oneshot::channel();
                    let a = Again::new(KEEP_FOR * 2); // `keep` gives up before
                    mux.quick.store(true, std::sync::atomic::Ordering::Relaxed);
                    kill = Some(rx);
                    keeper = Some(tokio::spawn(keep(cfg.clone(), session.clone(), mux.clone(), a.clone(), to, give_up, events.clone())).abort_handle());
                    (a, lines)
                });
                let end = pump(mux, stream, sink, out_rx, kill, again).await;
                if let Some(k) = keeper {
                    k.abort();
                }
                if let Some(w) = watching {
                    w.abort();
                }
                if let Some(t) = &cfg.take_over {
                    t.ended();
                }
                fails = (Instant::now(), 0);
                let _ = cur_tx.send(None);
                if let Some(write) = &status {
                    write(&[]); // nobody vouches for the activity now
                }
                tracing::warn!(%session, ?end, "relay session ended");
                if let (Some(why), None) = (terminal(&end), with_player) {
                    return ClientError::Ended(why.into());
                }
            }
            // another player's PC has no say in whether this client goes on
            Attempt::Refused(r) if with_player.is_some() => tracing::info!("the other player's PC refused: {r}"),
            Attempt::Refused(r) if r == "session busy" => {
                // the server is still tearing down this tester's previous session: wait it out
                let since = *busy_since.get_or_insert_with(tokio::time::Instant::now);
                if since.elapsed() >= cfg.busy_retry {
                    return ClientError::Refused(r);
                }
            }
            // The servers are paused for an update, or full, with a game running: it gets back in when they open.
            Attempt::Refused(r) if r == "server full" && announced => {
                busy_since = None;
                tracing::warn!("the servers take no one in now; trying again");
            }
            Attempt::Refused(r) => return ClientError::Refused(r),
            Attempt::Failed(e) => tracing::warn!("relay connect failed: {e}"),
        }
        let _ = events.send(ClientEvent::Reconnecting);
        if found.lock().unwrap().is_some() {
            continue;
        }
        tokio::time::sleep(Duration::from_secs(backoff)).await;
        backoff = (backoff * 2).min(30);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_website_is_asked_after_the_first_tries_then_now_and_then() {
        let ask = Ask::new(String::new(), Duration::from_secs(3600));
        let asked: Vec<bool> = (0..TRIES * 3).map(|_| ask.due()).collect();
        assert_eq!(asked.iter().position(|&a| a), Some(TRIES as usize - 1));
        assert_eq!(asked.iter().filter(|&&a| a).count(), 1);
        ask.st.lock().unwrap().at = Instant::now().checked_sub(Duration::from_secs(3600));
        assert!(ask.due());
    }

    #[test]
    fn plain_ws_is_loopback_only() {
        // The same vectors, with the same results, are in the launcher's hosted_tests.cpp and tests/test_hosted_contained.py.
        let long = format!("ws://127.0.0.1/{}", "a".repeat(498));
        assert_eq!(long.len(), 513);
        let ok = [
            "ws://127.0.0.1:8475/relay/v1",
            "ws://127.0.0.1:8475",
            "ws://localhost/relay/v1",
            "ws://[::1]:8475/relay/v1",
            "WS://LOCALHOST/x",
            "ws://[::1]:80/x",
            "ws://127.0.0.1:00080/x",
            "ws://127.0.0.1:65535/x",
            "wss://relay.example/relay/v1",
        ];
        for u in ok {
            assert!(url_allowed(u), "{u}");
        }
        let bad = [
            "ws://localhost?x@evil",
            "ws://127.0.0.1:0/x",
            "ws://127.0.0.1:65536/x",
            "ws://127.0.0.1:99999/x",
            "ws://127.0.0.1:+80/x",
            "ws://127.0.0.1:/x",
            "ws://127.0.0.1/a b",
            " ws://127.0.0.1/x",
            "ws://127.0.0.1@evil.example/",
            "ws://127.0.0.1.evil.example/x",
            "ws://[::ffff:127.0.0.1]/x",
            "ws://2130706433/x",
            "ws://127.0.0.2/x",
            "ws://10.11.12.5:8475/relay/v1",
            "ws://relay.example/relay/v1",
            "ws://0.0.0.0:8475/relay/v1",
            "ws://127.0.0.1/a\\b",
            "ws://[::1/x",
            "http://127.0.0.1/x",
            "",
        ];
        for u in bad {
            assert!(!url_allowed(u), "{u}");
        }
        assert!(!url_allowed(&long));
        assert!(url_allowed(&long[..512]));
    }

    #[tokio::test]
    async fn items_listener_binds_127_0_0_1_only() {
        let l = bind_items(0).unwrap();
        let a = l.local_addr().unwrap();
        assert_eq!(a.ip(), IpAddr::V4(std::net::Ipv4Addr::LOCALHOST));
        assert!(!a.ip().is_unspecified());
    }

    #[tokio::test]
    async fn port_zero_reports_the_real_port() {
        let l = bind_items(0).unwrap();
        let real = l.local_addr().unwrap().port();
        assert_ne!(real, 0);
        assert_eq!(ClientEvent::Items { port: real }.line(), format!("d1-relay: items port={real}"));
    }

    #[test]
    fn event_lines_are_exact() {
        assert_eq!(ClientEvent::PeerAddress { n: 3, player: "Ada".into() }.line(), "d1-relay: peer address=10.78.0.3 player=Ada");
        assert_eq!(parse_peer_net("127.79"), Ok([127, 79]));
        for bad in ["10.78", "127", "127.256", "127.x", ""] {
            assert!(parse_peer_net(bad).is_err(), "{bad}");
        }
        assert_eq!(ClientEvent::ItemsNotOffered.line(), "d1-relay: items not offered");
        assert_eq!(ClientEvent::ItemsCannotBind.line(), "d1-relay: items cannot bind");
        assert_eq!(ClientEvent::Connection { word: "Good", why: "" }.line(), "d1-relay: connection Good");
        assert_eq!(ClientEvent::Connection { word: "Bad", why: "x" }.line(), "d1-relay: connection Bad: x");
        assert_eq!(ClientEvent::Reconnecting.line(), "d1-relay: reconnecting");
        assert_eq!(ClientEvent::Waiting.line(), "d1-relay: waiting");
        assert_eq!(ClientEvent::Moved { port: 8080, host: 28180 }.line(), "d1-relay: moved 8080=28180");
        assert_eq!(ClientEvent::Ready { session: "s-1".into(), slot: 2 }.line(), "d1-relay: ready session=s-1 slot=2");
    }

    /// A port number free for now, and a config whose lab and loopback addresses both need it (TCP on both, UDP on the lab one).
    fn move_cfg(move_taken_ports: bool) -> (ClientConfig, u16) {
        // Free for one of the three is not free for all: Windows keeps ranges of ports for itself, others for UDP than for
        // TCP, and says 10013 for them.
        let p = (0..1000)
            .find_map(|_| {
                let tcp = std::net::TcpListener::bind("127.0.0.1:0").ok()?;
                let p = tcp.local_addr().ok()?.port();
                let _others = (std::net::UdpSocket::bind(("127.0.0.1", p)).ok()?, std::net::TcpListener::bind(("127.0.0.3", p)).ok()?);
                Some(p)
            })
            .expect("a port that is free on both addresses");
        let ports = Allowlist {
            role0: crate::ports::RolePorts { tcp: vec![p], udp: vec![p] },
            role1: crate::ports::RolePorts { tcp: vec![p], udp: vec![] },
        };
        let cfg = ClientConfig {
            url: String::new(),
            key: String::new(),
            install_id: String::new(),
            release: String::new(),
            launcher_version: String::new(),
            session_name: String::new(),
            busy_retry: Duration::ZERO,
            lab_addr: "127.0.0.1".parse().unwrap(),
            loop_addr: "127.0.0.3".parse().unwrap(),
            ports: Arc::new(ports),
            port_offset: 0,
            low_port_offset: 0,
            move_taken_ports,
            loop_ports: None,
            activity: None,
            items_port: None,
            peer_net: DEFAULT_PEER_NET,
            direct: false,
            take_over: None,
            ask: None,
            status_file: None,
        };
        (cfg, p)
    }

    /// Whether the client holds `port` on every address and protocol `move_cfg` needs.
    fn client_holds(port: u16) -> bool {
        std::net::TcpListener::bind(("127.0.0.1", port)).is_err()
            && std::net::UdpSocket::bind(("127.0.0.1", port)).is_err()
            && std::net::TcpListener::bind(("127.0.0.3", port)).is_err()
    }

    #[tokio::test]
    async fn a_free_port_stays() {
        let (cfg, p) = move_cfg(true);
        let cur = watch::channel(None).1;
        let (_g, moved) = bind_all(&cfg, &cur).unwrap();
        assert_eq!(moved, []);
        assert!(client_holds(p));
    }

    #[tokio::test]
    async fn a_held_port_moves_on_every_address_and_protocol() {
        let cur = watch::channel(None).1;
        // held on one address and one protocol only: all of the port moves
        let (cfg, p) = move_cfg(true);
        let _held = std::net::TcpListener::bind(("127.0.0.3", p)).unwrap();
        let (_g, moved) = bind_all(&cfg, &cur).unwrap();
        assert_eq!(moved.len(), 1);
        assert_eq!(moved[0].0, p);
        assert!(moved_candidates(p).any(|q| q == moved[0].1));
        assert!(client_holds(moved[0].1));
        // nothing of the port stays at P
        drop(std::net::TcpListener::bind(("127.0.0.1", p)).unwrap());

        let (cfg, p) = move_cfg(true);
        let _held = std::net::UdpSocket::bind(("127.0.0.1", p)).unwrap();
        let (_g2, moved) = bind_all(&cfg, &cur).unwrap();
        assert_eq!(moved[0].0, p);
        assert!(std::net::TcpListener::bind(("127.0.0.3", moved[0].1)).is_err());
    }

    /// With the low-port offset, P is the game's own port: what is held is P + offset, and the line names P.
    #[tokio::test]
    async fn a_moved_low_port_is_named_by_the_games_port_not_the_offset_one() {
        let p: u16 = 81;
        // the system may hand out a port that no offset may reach (held - p > 64512): take another
        let (mut cfg, held) = std::iter::repeat_with(|| move_cfg(true))
            .find(|(_, held)| check_low_port_offset(held - p).is_ok())
            .unwrap();
        let _held = std::net::TcpListener::bind(("127.0.0.1", held)).unwrap();
        cfg.low_port_offset = held - p;
        cfg.ports = Arc::new(Allowlist {
            role0: crate::ports::RolePorts { tcp: vec![p], udp: vec![] },
            role1: crate::ports::RolePorts::default(),
        });
        let (_g, moved) = bind_all(&cfg, &watch::channel(None).1).unwrap();
        assert_eq!(moved.len(), 1);
        assert_eq!(moved[0].0, p);
        assert!(moved_candidates(p).any(|q| q == moved[0].1));
    }

    #[tokio::test]
    async fn without_the_flag_or_with_no_free_port_the_error_is_the_one_for_p() {
        let cur = watch::channel(None).1;
        let (cfg, p) = move_cfg(false);
        let _held = std::net::TcpListener::bind(("127.0.0.3", p)).unwrap();
        let e = bind_all(&cfg, &cur).err().unwrap().to_string();
        assert!(e.starts_with(&format!("d1-relay: cannot bind 127.0.0.3:{p}: ")), "{e}");

        let (cfg, p) = move_cfg(true);
        let _held = std::net::TcpListener::bind(("127.0.0.3", p)).unwrap();
        // one of the two may already be held by someone else: then it is taken just the same
        let _all: Vec<_> = moved_candidates(p).map(|q| std::net::TcpListener::bind(("127.0.0.3", q))).collect();
        let e = bind_all(&cfg, &cur).err().unwrap().to_string();
        assert!(e.starts_with(&format!("d1-relay: cannot bind 127.0.0.3:{p}: ")), "{e}");
    }
}
