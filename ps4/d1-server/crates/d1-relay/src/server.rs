// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Server mode: plain HTTP with a WebSocket at `/relay/v1`. Run it behind a TLS-terminating
//! reverse proxy; it never sees or logs a peer address.

use crate::keys::{Account, KeyHit, KeyStore};
use crate::mux::{out_queue, End, Limits, Mux, Side};
use crate::peer::PeerHub;
use crate::ports::Allowlist;
use crate::sets::{SessionEnder, Sets};
use crate::ws::{
    pump, shared_set, Ack, BoxSink, BoxStream, Hello, WsIn, WsOut, MAX_HANDSHAKE, MAX_MESSAGE, PATH, SESSIONS,
    SHARED_SESSION, SUBPROTOCOL, TEST_SHARED_SESSION,
};
use axum::extract::ws::{CloseFrame, Message, WebSocket, WebSocketUpgrade};
use axum::extract::{DefaultBodyLimit, State};
use axum::{Extension, Json};
use axum::http::{header, HeaderMap, StatusCode};
use axum::response::{IntoResponse, Response};
use axum::routing::{get, post};
use axum::Router;
use futures_util::{SinkExt, StreamExt};
use hyper::server::conn::http1;
use hyper_util::rt::{TokioIo, TokioTimer};
use sha2::Digest;
use std::collections::{HashMap, HashSet};
use std::future::Future;
use std::sync::atomic::{AtomicU64, AtomicUsize, Ordering};
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tokio::sync::{oneshot, watch, Semaphore};
use tower_service::Service;

/// Short on purpose: pre-auth connection limits are otherwise the reverse proxy's job.
const HANDSHAKE_TIMEOUT: Duration = Duration::from_secs(5);
/// How long a new session waits for its install's older sessions to finish ending.
const SUPERSEDE_WAIT: Duration = Duration::from_secs(10);
const HEADER_READ_TIMEOUT: Duration = Duration::from_secs(10);

#[derive(Clone, Debug)]
pub struct ServerLimits {
    /// Concurrent connections (each WebSocket holds one).
    pub max_conns: usize,
    pub max_sessions_per_tester: usize,
    /// How often the keys file is re-checked so revoked testers are cut off.
    pub keys_poll: Duration,
}

impl Default for ServerLimits {
    fn default() -> Self {
        ServerLimits { max_conns: 64, max_sessions_per_tester: 2, keys_poll: Duration::from_secs(10) }
    }
}

pub struct ServerState {
    pub keys: KeyStore,
    pub ports: Arc<Allowlist>,
    pub sets: Sets,
    pub limits: ServerLimits,
    sessions: Arc<Registry>,
    /// Player numbers of the shared `together` set.
    peers: Arc<PeerHub>,
    /// Those of the Test servers' `test-together` set: a hub of its own, so no datagram crosses sets.
    test_peers: Arc<PeerHub>,
    shutdown: watch::Sender<bool>,
    active: AtomicUsize,
    /// Folder for the session map files (`--session-map`); nothing is written when unset.
    session_map: Option<std::path::PathBuf>,
    /// The activity indexes a tester may ask for (`D1R_ACTIVITIES`); None offers none.
    activities: Option<Activities>,
    /// The port OPEN_ITEMS streams connect to on each session's own loopback address
    /// (`--items-port`); None leaves the feature off and the Ack silent about it.
    items_port: Option<u16>,
    /// While this file exists, starts on Our servers are held off (`D1R_PAUSE_FILE`): maintenance.
    /// A tester named in it, one a line, still gets in, to check the new version.
    pause_file: Option<std::path::PathBuf>,
}

/// Parse an activities file: one activity per line, the first whitespace-separated field the decimal
/// index; `#` starts a comment; blank lines are ignored. A bad line is an error naming it.
pub fn parse_activities(text: &str) -> Result<HashSet<u16>, String> {
    let mut out = HashSet::new();
    // A file saved from Notepad may start with a byte-order mark.
    let text = text.strip_prefix('\u{feff}').unwrap_or(text);
    for (i, line) in text.lines().enumerate() {
        let line = line.split('#').next().unwrap_or("");
        let Some(field) = line.split_whitespace().next() else { continue };
        let ok = field.bytes().all(|b| b.is_ascii_digit());
        match field.parse::<u16>() {
            Ok(n) if ok => {
                out.insert(n);
            }
            _ => return Err(format!("activities file line {}: {field:?} is not an activity index (0-65535)", i + 1)),
        }
    }
    Ok(out)
}

/// The offered activities: a fixed set, or a file re-read when its content changes.
struct Activities {
    path: Option<std::path::PathBuf>,
    cur: Mutex<(Option<[u8; 32]>, HashSet<u16>)>,
}

impl Activities {
    /// Whether `a` is offered; a changed file is re-read first (same content-hash detection as the
    /// keys file). A file that is gone or no longer parses keeps the previous list.
    fn contains(&self, a: u16) -> bool {
        let mut cur = self.cur.lock().unwrap();
        if let Some(path) = &self.path {
            match std::fs::read(path) {
                Err(e) => {
                    if cur.0.take().is_some() {
                        tracing::warn!("activities file cannot be read, keeping the previous list: {e}");
                    }
                }
                Ok(bytes) => {
                    let h: [u8; 32] = sha2::Sha256::digest(&bytes).into();
                    if cur.0 != Some(h) {
                        cur.0 = Some(h); // also for a bad file, so it is not retried and re-logged
                        match parse_activities(&String::from_utf8_lossy(&bytes)) {
                            Ok(set) => {
                                tracing::info!(count = set.len(), "activities reloaded");
                                cur.1 = set;
                            }
                            Err(e) => tracing::warn!("activities file reload failed, keeping the previous list: {e}"),
                        }
                    }
                }
            }
        }
        cur.1.contains(&a)
    }
}

/// One session map file: which log session's folder a session's set writes to.
#[derive(serde::Serialize)]
struct SessionMapEntry<'a> {
    tester: &'a str,
    log_session: &'a str,
    slot: u32,
}

/// How long a session map write may hold up the Ack.
const SESSION_MAP_TIMEOUT: Duration = Duration::from_secs(2);

/// Session ids are `[0-9a-f-]+`; nothing else becomes a file name.
fn safe_session_name(s: &str) -> bool {
    !s.is_empty() && s.bytes().all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b) || b == b'-')
}

impl ServerState {
    /// Record, for every session start, which log session's folder it belongs to, as one file per
    /// session in `dir`. The folder is not created here (a missing one only costs a warning).
    pub fn with_session_map(mut self, dir: std::path::PathBuf) -> Self {
        self.session_map = Some(dir);
        self
    }

    /// Offer these activity indexes to testers on the `mission1` session.
    pub fn with_activities(mut self, set: HashSet<u16>) -> Self {
        self.activities = Some(Activities { path: None, cur: Mutex::new((None, set)) });
        self
    }

    /// Offer the activities listed in `path`, and pick up later edits of it without a restart. The
    /// file must parse now; a later bad edit keeps the previous list.
    pub fn with_activities_file(mut self, path: std::path::PathBuf) -> Result<Self, String> {
        let bytes = std::fs::read(&path).map_err(|e| format!("activities file: {e}"))?;
        let set = parse_activities(&String::from_utf8_lossy(&bytes))?;
        tracing::info!(count = set.len(), "activities offered");
        let h: [u8; 32] = sha2::Sha256::digest(&bytes).into();
        self.activities = Some(Activities { path: Some(path), cur: Mutex::new((Some(h), set)) });
        Ok(self)
    }

    /// [`own_name`] for every key, at the start: whoever takes another name before they next play keeps their Guardians too.
    pub fn own_names(&self) {
        let Some(root) = self.sets.store_root() else { return };
        for h in self.keys.hits() {
            for nth in 1..=self.limits.max_sessions_per_tester.max(1) {
                let name = shared_name(&h.tester, h.account.as_ref(), nth);
                for set in [SHARED_SESSION, TEST_SHARED_SESSION] {
                    own_name(root, set, &h.tester, &name, nth);
                }
            }
        }
    }

    /// Hold off starts on Our servers while `path` exists (looked at on every start).
    pub fn with_pause_file(mut self, path: std::path::PathBuf) -> Self {
        self.pause_file = Some(path);
        self
    }

    /// Carry OPEN_ITEMS streams to this port of the session's own set (and say so in the Ack).
    pub fn with_items_port(mut self, port: u16) -> Self {
        self.items_port = Some(port);
        self
    }

    /// Write `<dir>/<session>`; a failure is logged and never fails the session.
    async fn write_session_map(&self, tester: &str, session: &str, log_session: &str, slot: u32) {
        let Some(dir) = &self.session_map else { return };
        if !safe_session_name(session) || !safe_session_name(log_session) {
            tracing::warn!(%tester, "session map not written: unsafe session id");
            return;
        }
        let mut line = serde_json::to_string(&SessionMapEntry { tester, log_session, slot }).unwrap_or_default();
        line.push('\n');
        let tmp = dir.join(format!(".{session}.tmp"));
        let dest = dir.join(session);
        // On Windows the rename can fail for a moment while another process (a virus scanner, an indexer) still
        // holds the new file, so a failed attempt is tried again until the timeout.
        let write = async {
            loop {
                let r = async {
                    tokio::fs::write(&tmp, line.as_bytes()).await?;
                    tokio::fs::rename(&tmp, &dest).await
                }
                .await;
                match r {
                    Ok(()) => return Ok(()),
                    Err(e) if e.kind() == std::io::ErrorKind::PermissionDenied || e.raw_os_error() == Some(32) => {
                        tokio::time::sleep(Duration::from_millis(50)).await;
                    }
                    Err(e) => return Err(e),
                }
            }
        };
        let r = match tokio::time::timeout(SESSION_MAP_TIMEOUT, write).await {
            Ok(r) => r,
            Err(_) => Err(std::io::Error::new(std::io::ErrorKind::TimedOut, "timed out")),
        };
        if let Err(e) = r {
            let _ = tokio::fs::remove_file(&tmp).await;
            tracing::warn!(%tester, session, "session map not written: {}", e.kind());
        }
    }

    pub fn new(keys: KeyStore, ports: Arc<Allowlist>, sets: Sets, limits: ServerLimits) -> Self {
        let sessions = Arc::new(Registry::new(limits.max_sessions_per_tester));
        if let Sets::Managed(m) = &sets {
            m.set_ender(sessions.clone());
        }
        ServerState {
            keys,
            ports,
            sets,
            limits,
            sessions,
            peers: PeerHub::new(),
            test_peers: PeerHub::new(),
            shutdown: watch::channel(false).0,
            active: AtomicUsize::new(0),
            session_map: None,
            activities: None,
            pause_file: None,
            items_port: None,
        }
    }
}

/// Counts a live WebSocket session task for the shutdown wait.
struct ActiveGuard(Arc<ServerState>);

impl ActiveGuard {
    fn new(s: &Arc<ServerState>) -> Self {
        s.active.fetch_add(1, Ordering::SeqCst);
        ActiveGuard(s.clone())
    }
}

impl Drop for ActiveGuard {
    fn drop(&mut self) {
        self.0.active.fetch_sub(1, Ordering::SeqCst);
    }
}

struct Entry {
    id: u64,
    install: String,
    /// In the shared set: ended with it, not with the tester's own set.
    /// The shared set this session plays in.
    shared: Option<&'static str>,
    kill: Option<oneshot::Sender<End>>,
    /// Resolves once the session is fully gone (set released, entry removed).
    done: Option<oneshot::Receiver<()>>,
}

/// Live sessions per tester: caps them, lets a revoked key end them, and lets a newer session
/// from the same install replace an older one.
struct Registry {
    max_per_tester: usize,
    next: AtomicU64,
    live: Mutex<HashMap<String, Vec<Entry>>>,
}

struct SessionToken {
    reg: Arc<Registry>,
    tester: String,
    id: u64,
    /// Dropped after the entry is removed, which wakes anyone waiting for this session to end.
    _done: oneshot::Sender<()>,
}

impl Drop for SessionToken {
    fn drop(&mut self) {
        let mut g = self.reg.live.lock().unwrap();
        if let Some(v) = g.get_mut(&self.tester) {
            v.retain(|e| e.id != self.id);
            if v.is_empty() {
                g.remove(&self.tester);
            }
        }
    }
}

impl Registry {
    fn new(max_per_tester: usize) -> Self {
        Registry { max_per_tester, next: AtomicU64::new(1), live: Mutex::new(HashMap::new()) }
    }

    fn register(
        self: &Arc<Self>,
        tester: &str,
        install: &str,
        shared: Option<&'static str>,
        public: bool,
    ) -> Option<(SessionToken, oneshot::Receiver<End>)> {
        let mut g = self.live.lock().unwrap();
        let v = g.entry(tester.to_string()).or_default();
        // a public key holds one session, whatever the configured cap
        if v.len() >= if public { 1 } else { self.max_per_tester } {
            return None;
        }
        let id = self.next.fetch_add(1, Ordering::Relaxed);
        let (ktx, krx) = oneshot::channel();
        let (dtx, drx) = oneshot::channel();
        v.push(Entry { id, install: install.to_string(), shared, kill: Some(ktx), done: Some(drx) });
        Some((SessionToken { reg: self.clone(), tester: tester.to_string(), id, _done: dtx }, krx))
    }

    /// Run `f` while no session of these testers is live and none can register; None when one is.
    fn if_idle<T>(&self, testers: &[String], f: impl FnOnce() -> T) -> Option<T> {
        let g = self.live.lock().unwrap();
        (!testers.iter().any(|t| g.contains_key(t))).then(f)
    }

    /// End this tester's older sessions from the same install; the receivers resolve when each
    /// is fully gone.
    fn supersede(&self, tester: &str, install: &str) -> Vec<oneshot::Receiver<()>> {
        let mut g = self.live.lock().unwrap();
        let mut waits = Vec::new();
        if let Some(v) = g.get_mut(tester) {
            for e in v.iter_mut().filter(|e| e.install == install) {
                if let Some(k) = e.kill.take() {
                    let _ = k.send(End::Superseded);
                }
                if let Some(d) = e.done.take() {
                    waits.push(d);
                }
            }
        }
        waits
    }

    /// End every session whose tester no longer has a key.
    // shortcut: a key whose tier changes keeps its live session on the old tier; it applies from the next session
    // (and the next set start). Upgrade when a tier change must end sessions: compare tiers here as well.
    fn revoke_except(&self, valid: &HashSet<String>) {
        let mut g = self.live.lock().unwrap();
        let gone: Vec<String> = g.keys().filter(|t| !valid.contains(*t)).cloned().collect();
        for t in gone {
            if let Some(v) = g.get_mut(&t) {
                for e in v.iter_mut() {
                    if let Some(k) = e.kill.take() {
                        let _ = k.send(End::Revoked);
                    }
                }
            }
        }
    }
}

impl SessionEnder for Registry {
    /// A shared set's name as the tester means every session in that set (whoever's it is).
    fn end(&self, tester: &str, why: End) -> Vec<u64> {
        let mut g = self.live.lock().unwrap();
        let mut ids = Vec::new();
        let set = shared_set(tester);
        for (_, v) in g.iter_mut().filter(|(t, _)| set.is_some() || t.as_str() == tester) {
            for e in v.iter_mut().filter(|e| set.is_none() || e.shared == set) {
                ids.push(e.id);
                if let Some(k) = e.kill.take() {
                    let _ = k.send(why.clone());
                }
            }
        }
        ids
    }

    fn live(&self, tester: &str, ids: &[u64]) -> usize {
        let g = self.live.lock().unwrap();
        let shared = shared_set(tester).is_some();
        g.iter()
            .filter(|(t, _)| shared || t.as_str() == tester)
            .flat_map(|(_, v)| v.iter())
            .filter(|e| ids.contains(&e.id))
            .count()
    }
}

static SESSION_SEQ: AtomicU64 = AtomicU64::new(1);

fn new_session_id() -> String {
    let ms = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_millis())
        .unwrap_or(0);
    format!("{ms:x}-{:04x}", SESSION_SEQ.fetch_add(1, Ordering::Relaxed))
}

/// Printable ASCII only, at most 64 characters: client-supplied text is untrusted in logs.
pub fn clean(s: &str) -> String {
    s.chars()
        .take(64)
        .map(|c| if c.is_ascii_graphic() || c == ' ' { c } else { '?' })
        .collect()
}

pub fn router(state: Arc<ServerState>) -> Router {
    Router::new()
        .route("/healthz", get(|| async { "ok" }))
        .route(PATH, get(relay).post(reset).layer(DefaultBodyLimit::max(RESET_BODY_LIMIT)))
        .with_state(state)
}

const RESET_BODY_LIMIT: usize = 256;
/// One Guardian reset per account and server in this many seconds.
const RESET_EVERY: u64 = 86_400;

/// "Reset my Guardian": `POST /relay/v1`, `Authorization: Bearer <tester key>`, body `{"server":"ours"|"test"}`. The
/// answer is `{"result":..}`: 200 ok, 400 bad_request, 401 key_refused, 403/404 not_available, 409 session_open,
/// 429 already_reset (with `retry`, seconds), 500 failed. Only the key's own Guardians are named.
async fn reset(State(s): State<Arc<ServerState>>, headers: HeaderMap, body: axum::body::Bytes) -> Response {
    let answer = |status: StatusCode, result: &str, retry: u64| {
        let mut v = serde_json::json!({ "result": result });
        if retry > 0 {
            v["retry"] = retry.into();
        }
        (status, Json(v)).into_response()
    };
    let key = headers.get(header::AUTHORIZATION).and_then(|v| v.to_str().ok()).and_then(|v| v.strip_prefix("Bearer "));
    let Some(hit) = key.and_then(|k| s.keys.lookup_hit(k)).filter(|h| shared_set(&h.tester).is_none()) else {
        return answer(StatusCode::UNAUTHORIZED, "key_refused", 0);
    };
    let server = serde_json::from_slice::<serde_json::Value>(&body).ok();
    let server = match server.as_ref().and_then(|v| v.get("server")).and_then(|v| v.as_str()) {
        Some("ours") => "ours",
        Some("test") if !hit.public => "test",
        Some("test") => return answer(StatusCode::FORBIDDEN, "not_available", 0),
        _ => return answer(StatusCode::BAD_REQUEST, "bad_request", 0),
    };
    let Some(root) = s.sets.store_root() else { return answer(StatusCode::NOT_FOUND, "not_available", 0) };
    // The folders and names d1-set-run files this key's Guardians under.
    let leaf_of = |h: &KeyHit| h.account.as_ref().map_or(&h.tester, |a| &a.account).clone();
    let name_of = |h: &KeyHit| h.account.as_ref().map_or(&h.tester, |a| &a.name).clone();
    let leaf = leaf_of(&hit);
    let name = player_name(&name_of(&hit), 1);
    let (same, others): (Vec<KeyHit>, Vec<KeyHit>) = s.keys.hits().into_iter().partition(|h| leaf_of(h) == leaf);
    // Shared sets file players by name ("name-2" for a second PC), and a key without an account plays under its tester id:
    // where another player could be filed under this name, nobody's Guardian is touched.
    let seats = s.limits.max_sessions_per_tester.max(1);
    if others.iter().any(|h| (1..=seats).any(|nth| player_name(&name_of(h), nth) == name)) {
        return answer(StatusCode::FORBIDDEN, "not_available", 0);
    }
    // Every key of this account: they share the Guardians.
    let testers: Vec<String> = same.into_iter().map(|h| h.tester).chain([hit.tester.clone()]).collect();
    let targets = match server {
        "ours" => vec![d1_status::reset::marker(&root.join(SHARED_SESSION), &name)],
        _ => vec![d1_status::reset::marker(&root.join(&leaf), &leaf), d1_status::reset::marker(&root.join(TEST_SHARED_SESSION), &name)],
    };
    let limit = root.join(".reset-limit").join(format!("{server}-{leaf}"));
    // Their own set, idle, still holds the old Guardian and was set up for it. In a task of its own: a client that
    // goes away must not cancel a stop half-way.
    let (state, idle) = (s.clone(), testers.clone());
    let _ = tokio::spawn(async move {
        for tester in &idle {
            state.sets.stop_idle(tester).await;
        }
    })
    .await;
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    // Under the sessions' lock: a session that starts now loads its player after the request is on disk.
    let Some(done) = s.sessions.if_idle(&testers, || ask_reset(&limit, &targets, now)) else {
        return answer(StatusCode::CONFLICT, "session_open", 0);
    };
    let (status, result, retry) = match done {
        Ok(0) => (StatusCode::OK, "ok", 0),
        Ok(wait) => (StatusCode::TOO_MANY_REQUESTS, "already_reset", wait),
        Err(e) => {
            tracing::warn!("guardian reset not written: {e}");
            (StatusCode::INTERNAL_SERVER_ERROR, "failed", 0)
        }
    };
    tracing::info!(tester = %hit.tester, %server, %result, "guardian reset");
    answer(status, result, retry)
}

/// Write the reset request to every marker, or to none. Ok(seconds left) when one was made too recently.
fn ask_reset(limit: &std::path::Path, targets: &[std::path::PathBuf], now: u64) -> std::io::Result<u64> {
    use d1_status::reset::{stamp, write};
    // An empty or garbled file counts as none, and is written again.
    let stamp = |f: &std::path::Path| match stamp(f) {
        Err(e) if e.kind() == std::io::ErrorKind::InvalidData => Ok(0),
        other => other,
    };
    let last = stamp(limit)?;
    if now < last.saturating_add(RESET_EVERY) {
        return Ok(last + RESET_EVERY - now);
    }
    let before: Vec<u64> = targets.iter().map(|t| stamp(t)).collect::<std::io::Result<_>>()?;
    let result = targets.iter().try_for_each(|t| write(t, now)).and_then(|()| write(limit, now));
    if let Err(e) = result {
        for (t, &was) in targets.iter().zip(&before) {
            let _ = if was == 0 { std::fs::remove_file(t) } else { write(t, was) };
        }
        return Err(e);
    }
    Ok(0)
}

/// Largest accepted admin request body.
const ADMIN_BODY_LIMIT: usize = 4096;
const ADMIN_REASON_MAX: usize = 200;
const ADMIN_TESTER_MAX: usize = 64;
/// Shortest accepted admin token.
pub const ADMIN_TOKEN_MIN: usize = 32;

/// The admin listener must be loopback, and it is also protected by a bearer token.
pub fn check_admin_addr(addr: std::net::SocketAddr) -> Result<(), String> {
    if addr.ip().is_loopback() {
        Ok(())
    } else {
        Err(format!("--admin-listen must be a loopback address (127.0.0.1 or ::1), not {}", addr.ip()))
    }
}

/// Read the admin token (one line, trimmed, at least `ADMIN_TOKEN_MIN` characters). The errors never
/// contain the token.
pub fn read_admin_token(path: &std::path::Path) -> Result<String, String> {
    let text = std::fs::read_to_string(path).map_err(|e| format!("cannot read the admin token file: {}", e.kind()))?;
    let t = text.trim().to_string();
    if t.chars().count() < ADMIN_TOKEN_MIN {
        return Err(format!("the admin token must be at least {ADMIN_TOKEN_MIN} characters"));
    }
    if t.contains(['\r', '\n']) {
        return Err("the admin token file must hold one line".into());
    }
    Ok(t)
}

#[derive(serde::Deserialize)]
struct EndRequest {
    tester: String,
    #[serde(default)]
    reason: Option<String>,
}

#[derive(Clone)]
struct AdminState {
    s: Arc<ServerState>,
    /// sha256 of the token: both sides are hashed so the comparison below has a fixed length.
    token_hash: [u8; 32],
}

fn sha256(b: &[u8]) -> [u8; 32] {
    use sha2::{Digest, Sha256};
    Sha256::digest(b).into()
}

/// Compares without an early exit.
fn ct_eq(a: &[u8; 32], b: &[u8; 32]) -> bool {
    a.iter().zip(b).fold(0u8, |acc, (x, y)| acc | (x ^ y)) == 0
}

async fn admin_auth(
    State(a): State<AdminState>,
    req: axum::extract::Request,
    next: axum::middleware::Next,
) -> Response {
    let given = req
        .headers()
        .get(header::AUTHORIZATION)
        .and_then(|v| v.to_str().ok())
        .and_then(|v| v.strip_prefix("Bearer "))
        .unwrap_or("");
    // an empty or missing token never matches, whatever the configured one is
    if given.is_empty() || !ct_eq(&sha256(given.as_bytes()), &a.token_hash) {
        return (StatusCode::UNAUTHORIZED, Json(serde_json::json!({"error": "unauthorized"}))).into_response();
    }
    next.run(req).await
}

/// Routes for the separate admin listener (never merged into `router`). Every request needs
/// `Authorization: Bearer <token>`; that is checked before the body is read.
pub fn admin_router(state: Arc<ServerState>, token: &str) -> Router {
    let a = AdminState { s: state, token_hash: sha256(token.as_bytes()) };
    Router::new()
        .route("/admin/end", post(admin_end))
        .layer(DefaultBodyLimit::max(ADMIN_BODY_LIMIT))
        .layer(axum::middleware::from_fn_with_state(a.clone(), admin_auth))
        .with_state(a)
}

/// Serve the admin routes on `listener` (loopback only) until `shutdown` completes.
pub async fn serve_admin(
    listener: tokio::net::TcpListener,
    state: Arc<ServerState>,
    token: String,
    shutdown: impl Future<Output = ()> + Send + 'static,
) -> std::io::Result<()> {
    check_admin_addr(listener.local_addr()?).map_err(std::io::Error::other)?;
    axum::serve(listener, admin_router(state, &token)).with_graceful_shutdown(shutdown).await
}

fn bad(msg: &str) -> Response {
    (StatusCode::BAD_REQUEST, Json(serde_json::json!({"error": msg}))).into_response()
}

async fn admin_end(
    State(a): State<AdminState>,
    body: Result<Json<EndRequest>, axum::extract::rejection::JsonRejection>,
) -> Response {
    let req = match body {
        Ok(Json(r)) => r,
        Err(rej) => {
            // a missing field is the client's bad request, not "unprocessable"
            let st = if rej.status() == StatusCode::UNPROCESSABLE_ENTITY { StatusCode::BAD_REQUEST } else { rej.status() };
            return (st, Json(serde_json::json!({"error": "bad request body"}))).into_response();
        }
    };
    let s = a.s;
    if req.tester.is_empty() || req.tester.chars().count() > ADMIN_TESTER_MAX {
        return bad("bad tester");
    }
    let reason = req.reason.unwrap_or_default();
    if reason.chars().count() > ADMIN_REASON_MAX {
        return bad("reason too long");
    }
    // In its own task: a request that is dropped halfway (the caller gave up) must not leave the set
    // marked dying with nobody to stop it.
    let (st, tester) = (s.clone(), req.tester.clone());
    let end = tokio::spawn(async move { st.sets.end_tester(&tester, st.sessions.as_ref(), End::Staff).await });
    let Ok((sessions, set_stopped)) = end.await else {
        return (StatusCode::INTERNAL_SERVER_ERROR, Json(serde_json::json!({"error": "end failed"}))).into_response();
    };
    if sessions == 0 && !set_stopped {
        return (StatusCode::NOT_FOUND, Json(serde_json::json!({"error": "no session or set"}))).into_response();
    }
    tracing::info!(tester = %clean(&req.tester), sessions, set_stopped, reason = %clean(&reason), "staff ended tester");
    Json(serde_json::json!({"sessions": sessions, "set_stopped": set_stopped})).into_response()
}

/// Serve until `shutdown` completes, then stop every running server set.
pub async fn serve(
    listener: tokio::net::TcpListener,
    state: Arc<ServerState>,
    shutdown: impl Future<Output = ()>,
) -> std::io::Result<()> {
    let app = router(state.clone());
    let sem = Arc::new(Semaphore::new(state.limits.max_conns));
    let poller = {
        let st = state.clone();
        tokio::spawn(async move {
            loop {
                tokio::time::sleep(st.limits.keys_poll).await;
                // File read and hashing are blocking IO: keep them off the async workers.
                let k = st.clone();
                let Ok(valid) = tokio::task::spawn_blocking(move || k.keys.poll()).await else {
                    continue;
                };
                st.sessions.revoke_except(&valid);
            }
        })
    };
    let mut conns = tokio::task::JoinSet::new();
    tokio::pin!(shutdown);
    loop {
        tokio::select! {
            _ = &mut shutdown => break,
            r = listener.accept() => {
                let Ok((sock, _peer)) = r else {
                    tokio::time::sleep(Duration::from_millis(50)).await;
                    continue;
                };
                while conns.try_join_next().is_some() {}
                // Over the connection limit: drop it unanswered.
                let Ok(permit) = sem.clone().try_acquire_owned() else { continue };
                // Don't let a delayed ACK for OPEN_RESULT hold up the first DATA frame.
                let _ = sock.set_nodelay(true);
                let app = app.clone();
                conns.spawn(async move {
                    // An upgraded connection outlives this future, so the permit also travels with the
                    // request into the WebSocket session.
                    let permit = Arc::new(permit);
                    let svc = hyper::service::service_fn(move |mut req: hyper::Request<hyper::body::Incoming>| {
                        req.extensions_mut().insert(ConnPermit(permit.clone()));
                        app.clone().call(req)
                    });
                    let _ = http1::Builder::new()
                        .timer(TokioTimer::new())
                        .header_read_timeout(HEADER_READ_TIMEOUT)
                        .serve_connection(TokioIo::new(sock), svc)
                        .with_upgrades()
                        .await;
                });
            }
        }
    }
    // Order matters: refuse new sets, end the live sessions, then stop the sets (which waits for
    // any set that is still starting).
    state.sets.begin_shutdown();
    let _ = state.shutdown.send(true);
    for _ in 0..250 {
        if state.active.load(Ordering::SeqCst) == 0 {
            break;
        }
        tokio::time::sleep(Duration::from_millis(20)).await;
    }
    poller.abort();
    drop(conns); // aborts every live connection
    state.sets.shutdown().await;
    Ok(())
}

#[derive(Clone)]
struct ConnPermit(#[allow(dead_code)] Arc<tokio::sync::OwnedSemaphorePermit>);

async fn relay(
    State(s): State<Arc<ServerState>>,
    Extension(permit): Extension<ConnPermit>,
    headers: HeaderMap,
    ws: WebSocketUpgrade,
) -> Response {
    let offered = headers
        .get_all(header::SEC_WEBSOCKET_PROTOCOL)
        .iter()
        .filter_map(|v| v.to_str().ok())
        .flat_map(|v| v.split(','))
        .any(|p| p.trim() == SUBPROTOCOL);
    if !offered {
        return (StatusCode::BAD_REQUEST, "subprotocol d1-relay.v1 required").into_response();
    }
    ws.protocols([SUBPROTOCOL])
        .max_message_size(MAX_MESSAGE)
        .max_frame_size(MAX_MESSAGE)
        .on_upgrade(move |sock| async move {
            let _permit = permit;
            let _active = ActiveGuard::new(&s);
            let mut stop = s.shutdown.subscribe();
            tokio::select! {
                _ = session(s.clone(), sock) => {}
                _ = async { while !*stop.borrow() { if stop.changed().await.is_err() { break } } } => {}
            }
        })
}

fn adapt(sock: WebSocket) -> (BoxSink, BoxStream) {
    let (sink, stream) = sock.split();
    let stream: BoxStream = Box::pin(stream.map(|r| {
        r.map_err(|e| e.to_string()).map(|m| match m {
            Message::Text(t) => WsIn::Text(t.to_string()),
            Message::Binary(b) => WsIn::Binary(b.to_vec()),
            Message::Close(cf) => WsIn::Close(cf.map(|c| c.code)),
            _ => WsIn::Other,
        })
    }));
    let sink: BoxSink = Box::pin(sink.sink_map_err(|e| e.to_string()).with(|o: WsOut| async move {
        Ok::<Message, String>(match o {
            WsOut::Text(t) => Message::Text(t.into()),
            WsOut::Binary(b) => Message::Binary(b.into()),
            WsOut::Close(code) => Message::Close(Some(CloseFrame { code, reason: "".into() })),
        })
    }));
    (sink, stream)
}

/// The online name in the shared set: at most 16 characters (the console's limit), `-2` and so on for more PCs of one tester.
fn player_name(base: &str, nth: usize) -> String {
    let tail = if nth > 1 { format!("-{nth}") } else { String::new() };
    let keep = 16 - tail.len();
    format!("{}{tail}", base.chars().take(keep).collect::<String>())
}

/// The name a key's Guardians have on a shared server, on this tester's `nth` PC.
fn shared_name(tester: &str, account: Option<&Account>, nth: usize) -> String {
    player_name(account.map_or(tester, |a| &a.name), nth)
}

/// Tell `set` whose name this is: the tester behind the key stays the same when they take another name.
fn own_name(root: &std::path::Path, set: &str, tester: &str, name: &str, nth: usize) {
    let who = if nth > 1 { format!("{tester}#{nth}") } else { tester.to_string() };
    if let Err(e) = d1_status::names::write(&root.join(set), name, &who) {
        tracing::warn!(%tester, "the owner of a player name was not written: {e}");
    }
}

async fn reply(sink: &mut BoxSink, ack: &Ack) {
    let _ = sink.send(WsOut::Text(serde_json::to_string(ack).unwrap())).await;
}

async fn refuse(sink: &mut BoxSink, error: &str) {
    reply(sink, &Ack { ok: false, session: None, slot: None, activity: None, error: Some(error.into()), items: false, peer: None, player: None }).await;
    let _ = sink.send(WsOut::Close(1000)).await;
}

/// A tier=public key may start orbit or together only, with no chosen activity.
fn not_on_our_servers(public: bool, session: &str, activity: Option<u16>) -> bool {
    public && (!matches!(session, "orbit" | SHARED_SESSION) || activity.is_some())
}

#[cfg(test)]
mod tier_tests {
    use super::*;

    #[test]
    fn no_session_registers_while_a_reset_is_written() {
        let r = Arc::new(Registry::new(4));
        let (tx, rx) = std::sync::mpsc::channel();
        let other = r.clone();
        r.if_idle(&["a".to_string()], || {
            std::thread::spawn(move || {
                let token = other.register("a", "install", None, false);
                tx.send(()).unwrap();
                drop(token);
            });
            assert!(rx.recv_timeout(Duration::from_millis(200)).is_err(), "registered during the write");
        })
        .unwrap();
        rx.recv_timeout(Duration::from_secs(5)).unwrap();
    }

    #[test]
    fn public_keys_get_orbit_and_together_only() {
        for (sess, act, refused) in [
            ("orbit", None, false),
            ("together", None, false),
            ("test-together", None, true),
            ("mission1", None, true),
            ("tower", None, true),
            ("orbit", Some(164), true),
            ("mission1", Some(164), true),
            ("lab-test", None, true),
        ] {
            assert_eq!(not_on_our_servers(true, sess, act), refused, "{sess} {act:?}");
            assert!(!not_on_our_servers(false, sess, act), "tester {sess} {act:?}");
        }
    }

    #[test]
    fn public_key_holds_one_session_a_tester_keeps_the_cap() {
        let r = Arc::new(Registry::new(2));
        let _a = r.register("pub", "i1", None, true).unwrap();
        assert!(r.register("pub", "i2", None, true).is_none(), "second public session");
        let _b = r.register("tst", "i1", None, false).unwrap();
        let _c = r.register("tst", "i2", None, false).unwrap();
        assert!(r.register("tst", "i3", None, false).is_none(), "tester cap unchanged");
    }

    #[test]
    fn ending_one_shared_set_leaves_the_other_and_own_sessions() {
        let r = Arc::new(Registry::new(3));
        let _own = r.register("a", "i1", None, false).unwrap();
        let _ours = r.register("a", "i2", shared_set("together"), false).unwrap();
        let _test = r.register("a", "i3", shared_set("test-together"), false).unwrap();
        let test = r.end("test-together", End::Staff);
        let ours = r.end("together", End::Staff);
        assert_eq!((test.len(), ours.len()), (1, 1));
        assert_ne!(test, ours);
    }
}

async fn session(s: Arc<ServerState>, sock: WebSocket) {
    let (mut sink, mut stream) = adapt(sock);
    let first = tokio::time::timeout(HANDSHAKE_TIMEOUT, stream.next()).await;
    let hello: Hello = match first {
        Ok(Some(Ok(WsIn::Text(t)))) => {
            if t.len() > MAX_HANDSHAKE {
                return refuse(&mut sink, "handshake too large").await;
            }
            match serde_json::from_str(&t) {
                Ok(h) => h,
                Err(_) => return refuse(&mut sink, "bad handshake").await,
            }
        }
        _ => {
            let _ = sink.send(WsOut::Close(1002)).await;
            return;
        }
    };
    let install = clean(&hello.install_id);
    if hello.v != 1 {
        return refuse(&mut sink, "unsupported protocol version").await;
    }
    let Some(hit) = s.keys.lookup_hit(&hello.tester_key) else {
        tracing::info!(%install, "handshake refused: unknown key");
        return refuse(&mut sink, "unknown key").await;
    };
    let (tester, account, public) = (hit.tester, hit.account, hit.public);
    // a shared set is named by this; a tester of that name would share it with everyone
    if shared_set(&tester).is_some() {
        return refuse(&mut sink, "unknown key").await;
    }
    let shared = shared_set(&hello.session);
    if !SESSIONS.contains(&hello.session.as_str()) {
        return refuse(&mut sink, "unknown session").await;
    }
    if not_on_our_servers(public, &hello.session, hello.activity) {
        return refuse(&mut sink, "not available on Our servers").await;
    }
    // "server full" because every launcher already waits and tries again on it.
    if (public || shared.is_some()) && s.pause_file.as_ref().is_some_and(|p| paused(p, &tester)) {
        tracing::info!(%tester, %install, "handshake refused: paused for maintenance");
        return refuse(&mut sink, "server full").await;
    }
    if let Some(a) = hello.activity {
        if hello.session != "mission1" {
            return refuse(&mut sink, "activity needs the mission1 session").await;
        }
        if !s.activities.as_ref().is_some_and(|set| set.contains(a)) {
            return refuse(&mut sink, "activity not offered").await;
        }
    }
    // A newer session from the same install replaces its older ones, and waits for them to go.
    for w in s.sessions.supersede(&tester, &hello.install_id) {
        let _ = tokio::time::timeout(SUPERSEDE_WAIT, w).await;
    }
    let Some((token, kill_rx)) = s.sessions.register(&tester, &hello.install_id, shared, public) else {
        tracing::info!(%tester, %install, "handshake refused: too many sessions");
        return refuse(&mut sink, "too many sessions").await;
    };
    let session_id = new_session_id();
    let (out, out_rx) = out_queue();
    // A number in the shared set, before its (maybe slow) start; kept until the session is gone.
    let seat = if let Some(set) = shared {
        let hub = if set == TEST_SHARED_SESSION { &s.test_peers } else { &s.peers };
        match hub.join(&tester, &hello.install_id, out.clone()) {
            Some(seat) => Some(seat),
            None => return refuse(&mut sink, "server full").await,
        }
    } else {
        None
    };
    // A shared set belongs to everyone: one set, whoever is in it, with no account or activity.
    let (set_tester, set_account) = match shared {
        Some(set) => (set, None),
        None => (tester.as_str(), account.as_ref()),
    };
    if let (Some(set), Some(p), Some(root)) = (shared, &seat, s.sets.store_root()) {
        own_name(root, set, &tester, &shared_name(&tester, account.as_ref(), p.nth), p.nth);
    }
    // Detached, so a shutdown cannot abandon a half-started set.
    let lease = match s
        .sets
        .acquire_detached(public, set_tester, set_account, &session_id, &hello.session, hello.activity)
        .await
    {
        Ok(Ok(l)) => l,
        Err(_) => return,
        Ok(Err(e)) => {
            tracing::warn!(%tester, session = %session_id, "no server set: {e}");
            return refuse(&mut sink, &e).await;
        }
    };
    tracing::info!(
        %tester, session = %session_id, log_session = %lease.log_session, name = %hello.session,
        slot = lease.slot, %install,
        release = %clean(&hello.release), launcher = %clean(&hello.launcher_version),
        "session start"
    );
    s.write_session_map(&tester, &session_id, &lease.log_session, lease.slot).await;
    reply(
        &mut sink,
        &Ack {
            ok: true,
            session: Some(session_id.clone()),
            slot: Some(lease.slot),
            activity: hello.activity,
            error: None,
            items: s.items_port.is_some(),
            peer: seat.as_ref().map(|p| p.n),
            player: seat.as_ref().map(|p| shared_name(&tester, account.as_ref(), p.nth)),
        },
    )
    .await;
    let status_out = out.clone();
    let mux = Mux::with_peer(
        Side::Server(lease.targets.clone()),
        out,
        s.ports.clone(),
        format!("{tester}/{session_id}"),
        Limits::default(),
        s.items_port,
        seat.as_ref().map(|p| p.link()),
    );
    // The shared set's ShadNet learns who this is from us, not from the name the game types.
    if let Some(p) = &seat {
        let secret = shared.and_then(|_| s.sets.seat_secret(lease.slot));
        mux.vouch(&shared_name(&tester, account.as_ref(), p.nth), &tester, secret.as_deref());
    }
    // The player's Discord status, to a client that can take it. Test servers: every session of a tester
    // but the Our servers' shared set.
    let status = hello.status.then(|| {
        let badge = if !public && hello.session != SHARED_SESSION { d1_status::Badge::Testing } else { d1_status::Badge::Solo };
        let ah = lease.targets.addr(0, crate::status::AH_PORT);
        tokio::spawn(crate::status::push(mux.dialed.clone(), status_out, ah, badge, crate::status::STALE)).abort_handle()
    });
    let end = pump(mux, stream, sink, out_rx, Some(kill_rx)).await;
    if let Some(s) = status {
        s.abort();
    }
    tracing::info!(%tester, session = %session_id, ?end, "session end");
    lease.finish().await;
    drop(seat); // the number is free before a waiting reconnect proceeds
    drop(token);
}

/// Whether the pause file holds `tester` off. A file that is there but cannot be read holds everyone off.
fn paused(file: &std::path::Path, tester: &str) -> bool {
    file.exists() && !std::fs::read_to_string(file).is_ok_and(|t| t.lines().any(|l| l.trim() == tester))
}
