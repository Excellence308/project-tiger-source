// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! Going on without Our servers (docs/players-pcs-take-over.md). While they are up the server tells every player's client who plays in the
//! shared set and gives it its own player's Guardian. When they are gone, the clients agree on the strongest PC; that one runs the servers,
//! and every client connects to it where it was connected to Our servers, under a game that keeps running.
//!
//! The handover is prepared all the time: every player keeps a connection to the two strongest PCs of the set, and those to everybody. Nothing
//! is opened on the network while nobody else is there. Only the players the server named are talked to, each under its own public key. The
//! tester key never leaves for another player's PC.

use crate::client::Dialled;
use crate::keys::{Account, KeyHit, KeyStore};
use crate::mux::{End, Targets};
use crate::ports::Allowlist;
use crate::server::{session_on, ServerLimits, ServerState, RAIDS};
use crate::sets::Sets;
use crate::ws::{framed, BoxSink, BoxStream, Offer};
use anyhow::{bail, ensure, Context, Result};
use iroh::endpoint::{presets, Connection, QuicTransportConfig};
use iroh::{Endpoint, EndpointId, SecretKey};
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::cmp::Reverse;
use std::collections::{HashMap, HashSet};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
use tokio::io::{AsyncBufReadExt, AsyncReadExt, AsyncWriteExt, BufReader};
use tokio::sync::{oneshot, watch};

const ALPN: &[u8] = b"project-tiger/take-over/1";
const WORD_MOST: usize = 1024;
/// The largest Guardian taken.
pub const GUARDIAN_MOST: usize = 16 << 20;
pub const SCORE_MOST: u64 = 1000;
/// The largest record of a mission taken or given (an hour of a strike is some 150 KB).
pub const RUN_MOST: usize = 4 << 20;
/// The activity host's folder of them, in the store.
pub const RUNS: &str = ".goes-on";
/// A record nobody wrote on for this long is not gone on with.
const RUN_KEPT: Duration = Duration::from_secs(30 * 60);
/// Failed tries in a row, and paces since the first, before Our servers count as gone.
pub const TRIES: u32 = 4;
/// Good tries in a row before they count as back.
const BACK: u32 = 3;
/// How long a host's servers may take to start, in paces; then it is somebody else's turn.
const START_IN: u32 = 72;
/// shortcut: the people remembered, those played with last first. Each is asked for during an outage; more when a player knows more.
const KNOWN: usize = 64;

/// Everybody of the shared set who can go on without the server, as it tells them.
#[derive(Serialize, Deserialize, Clone, Debug, Default)]
pub struct Company {
    /// The server is back by then (unix time): an update, nobody takes over before.
    #[serde(default)]
    pub hold: u64,
    pub players: Vec<Member>,
    /// How far they are in this week's raids, as the activity host keeps it.
    #[serde(default)]
    pub raids: serde_json::Value,
}

/// Everybody this player ever was there with, for an outage: those there now as they are, then the earlier ones. A name or an account is one
/// person's, under the newest key. An earlier one's number may be somebody else's by now: then it is 0, and the host gives them a free one.
fn known(now: &Company, before: &Company) -> Company {
    let mut all = now.clone();
    for m in &before.players {
        if all.players.len() >= KNOWN {
            break;
        }
        if all.players.iter().any(|k| k.key == m.key || k.name.eq_ignore_ascii_case(&m.name) || (k.ids["account"].is_string() && k.ids["account"] == m.ids["account"])) {
            continue;
        }
        let n = if all.players.iter().any(|k| k.n == m.n) { 0 } else { m.n };
        all.players.push(Member { n, ..m.clone() });
    }
    all
}

#[derive(Serialize, Deserialize, Clone, Debug)]
pub struct Member {
    /// The number the player has in the set; the game is started with it and keeps it.
    pub n: u8,
    /// Their client's public key.
    pub key: String,
    pub name: String,
    pub release: String,
    pub score: u32,
    /// `{account, character, profile}` as `identities.json` has them.
    #[serde(default)]
    pub ids: serde_json::Value,
}

/// What the clients say to each other during an outage.
#[derive(Serialize, Deserialize, Clone, Debug, Default, PartialEq)]
pub struct Word {
    release: String,
    /// Our servers answer this PC.
    up: bool,
    score: u32,
    /// Who should host.
    vote: String,
    /// This PC hosts, or is starting to.
    host: bool,
    /// ... and its servers run.
    ready: bool,
    players: usize,
}

#[derive(Clone, Debug, PartialEq)]
pub enum Plan {
    Wait,
    Host,
    Join(String),
}

/// Which PC hosts, as this one sees it: its vote, and what it does now. Everybody orders alike, and one hosts only with the vote of all it sees.
pub fn decide(me: &str, mine: &Word, seen: &[(String, Word)], settled: bool) -> (String, Plan) {
    let key = |id: &str, w: &Word| (Reverse(w.score), id.to_string());
    // somebody still plays on Our servers: they are not gone, this PC's way there is, or the others will notice in a moment
    if !mine.host && seen.iter().any(|s| s.1.up) {
        return (String::new(), Plan::Wait);
    }
    let with: Vec<_> = seen.iter().filter(|s| s.1.release == mine.release && !s.1.up).collect();
    match with.iter().filter(|s| s.1.host).min_by_key(|s| key(&s.0, &s.1)) {
        // two after all (they couldn't see each other): the lesser goes, unless somebody already plays there
        Some((id, w)) if !mine.host || (mine.players <= 1 && key(id, w) < key(me, mine)) => {
            return (id.clone(), if w.ready { Plan::Join(id.clone()) } else { Plan::Wait });
        }
        _ if mine.host => return (me.into(), Plan::Host),
        _ => {}
    }
    // who waits for a host this PC can't see is not waited for
    let ours = |id: &str| id.is_empty() || id == me || with.iter().any(|s| s.0 == id);
    let group: Vec<_> = with.iter().filter(|s| ours(&s.1.vote)).collect();
    let best = group.iter().map(|s| key(&s.0, &s.1)).chain([key(me, mine)]).filter(|k| k.0 .0 > 0).min();
    let Some((_, best)) = best else { return (String::new(), Plan::Wait) };
    let all = group.iter().all(|s| s.1.vote == best);
    let plan = if best == me && all && settled { Plan::Host } else { Plan::Wait };
    (best, plan)
}

/// How well this PC would host: free memory (GB, 32 at most) ten times, and what it computes in a short run on all its cores (100 at most).
/// A quarter of it on battery; 0 below `least_gb` free, where the servers would not fit beside the game.
pub fn score(free_gb: f64, least_gb: f64, work: f64, battery: bool) -> u32 {
    if free_gb < least_gb {
        return 0;
    }
    let s = free_gb.min(32.0) * 10.0 + work.min(100.0);
    (if battery { s / 4.0 } else { s }).max(1.0) as u32
}

#[derive(Clone)]
pub struct TakeOverConfig {
    /// Holds node.txt (this client's key), company.json, guardian.json and, on a host, the servers' store.
    pub dir: PathBuf,
    pub release: String,
    /// The program that starts the servers on this PC, and its arguments; none: this PC can't host.
    pub serve: Vec<String>,
    /// The clock of it all: how often the clients ask each other.
    pub pace: Duration,
    /// Tests: a fixed score.
    pub score: Option<u32>,
}

/// The servers this PC runs for the others.
struct Hosting {
    /// Ends when its stdin closes.
    _child: tokio::process::Child,
    state: Arc<ServerState>,
}
impl Drop for Hosting {
    fn drop(&mut self) {
        self.state.close();
    }
}

#[derive(Default)]
struct State {
    /// Who is there now, by Our servers.
    company: Company,
    /// ... and everybody before them: who belongs here in an outage.
    known: Company,
    /// Who is being connected to.
    asking: HashSet<String>,
    word: Word,
    seen: HashMap<String, (Word, Instant)>,
    links: HashMap<String, Connection>,
    hosting: Option<Arc<Hosting>>,
    starting: Option<tokio::task::AbortHandle>,
    /// What the player does, as the set says (the Discord status).
    doing: String,
    /// The Guardian coming in.
    part: Vec<u8>,
    /// An outage is under way.
    away: bool,
}

pub struct TakeOver {
    cfg: TakeOverConfig,
    key: SecretKey,
    me: String,
    score: u32,
    st: Mutex<State>,
    plan: watch::Sender<Plan>,
    node: tokio::sync::OnceCell<Endpoint>,
}

/// An outage under way: dropping it ends this PC's part in it.
pub struct Outage {
    plan: watch::Receiver<Plan>,
    home: watch::Receiver<bool>,
    probe: tokio::task::AbortHandle,
    t: Arc<TakeOver>,
    ep: Endpoint,
}
impl Drop for Outage {
    fn drop(&mut self) {
        self.probe.abort();
        let mut s = self.t.st.lock().unwrap();
        if let Some(a) = s.starting.take() {
            a.abort();
        }
        (s.hosting, s.word.host, s.word.ready, s.away) = (None, false, false, false);
        s.word.vote.clear();
    }
}

fn unix() -> u64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs())
}

/// Whole or not at all, and for this user only.
fn write_private(path: &Path, data: &[u8]) -> std::io::Result<()> {
    use std::io::Write;
    let tmp = path.with_extension("new");
    let _ = std::fs::remove_file(&tmp);
    let mut o = std::fs::OpenOptions::new();
    o.write(true).create_new(true);
    #[cfg(unix)]
    std::os::unix::fs::OpenOptionsExt::mode(&mut o, 0o600);
    let mut f = o.open(&tmp)?;
    f.write_all(data)?;
    f.sync_all()?;
    drop(f);
    std::fs::rename(&tmp, path)
}

fn name_ok(n: &str) -> bool {
    (1..=16).contains(&n.len()) && n.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'-')
}
fn soid(v: &serde_json::Value) -> Option<u64> {
    u64::from_str_radix(v.as_str()?.strip_prefix("0x")?, 16).ok()
}
fn tester(key: &str) -> String {
    format!("player-{}", &key[..16])
}

impl TakeOver {
    pub fn new(cfg: TakeOverConfig) -> Result<Arc<Self>> {
        std::fs::create_dir_all(&cfg.dir)?;
        let node = cfg.dir.join("node.txt");
        // kept, so that a client started during the outage is still known to the others
        let key = match std::fs::read_to_string(&node).ok().and_then(|k| k.trim().parse::<SecretKey>().ok()) {
            Some(k) => k,
            None => {
                let k = SecretKey::generate();
                let hex: String = k.to_bytes().iter().map(|b| format!("{b:02x}")).collect();
                write_private(&node, hex.as_bytes())?;
                k
            }
        };
        let score = match cfg.score {
            _ if cfg.serve.is_empty() => 0,
            Some(s) => s,
            None => crate::pc::score(),
        };
        let known = std::fs::read(cfg.dir.join("company.json")).ok().and_then(|b| serde_json::from_slice(&b).ok()).unwrap_or_default();
        let word = Word { release: cfg.release.clone(), score, ..Default::default() };
        Ok(Arc::new(TakeOver { plan: watch::channel(Plan::Wait).0, node: Default::default(), me: key.public().to_string(), key, score, cfg, st: Mutex::new(State { known, word, ..Default::default() }) }))
    }

    /// The file `moved`: there while the game has servers again after it lost them (native/src/d1again.c). In it, on a player's PC, is what the
    /// game shows of it, as a notice file (emulator/src/core/d1_notice.h), which the launchers hand on.
    pub fn moved(&self, to: Option<bool>) {
        let f = self.cfg.dir.join("moved");
        let _ = match to {
            None => std::fs::remove_file(f),
            Some(true) => std::fs::write(f, ""),
            Some(false) => std::fs::write(f, "v1\n0\nOur servers are down: playing on a player's PC. What you earn there is not kept.\n"),
        };
    }

    pub fn offer(&self) -> Offer {
        Offer { key: self.me.clone(), score: self.score, run: true }
    }

    /// The server's word on who plays here.
    pub fn company(self: &Arc<Self>, json: &[u8]) {
        let Ok(c) = serde_json::from_slice::<Company>(json) else { return };
        let all = {
            let mut s = self.st.lock().unwrap();
            if !s.word.up {
                return; // only Our servers say who belongs here, never another player's PC
            }
            s.known = known(&c, &s.known);
            s.known.clone()
        };
        if let Err(e) = serde_json::to_vec(&all).map_err(Into::into).and_then(|v| write_private(&self.cfg.dir.join("company.json"), &v)) {
            tracing::warn!("who plays here was not kept: {e}");
        }
        let others = c.players.iter().any(|m| m.key != self.me);
        self.st.lock().unwrap().company = c;
        if others {
            let t = self.clone();
            // the Windows start checks what this program listens on, right after it is ready: nothing but this PC's own addresses then
            tokio::spawn(async move {
                tokio::time::sleep(t.cfg.pace * 15).await;
                t.open().await
            });
        }
    }

    /// Opens this PC's node, once.
    async fn open(self: &Arc<Self>) -> Result<Endpoint> {
        let open = || async {
            // any free port: on Windows a fixed one would bring up the firewall's question
            // a PC that is gone is noticed in 12 s, not 30
            let quick = QuicTransportConfig::builder().max_idle_timeout(Some(Duration::from_secs(12).try_into()?)).build();
            let ep = Endpoint::builder(presets::N0).transport_config(quick).secret_key(self.key.clone()).alpns(vec![ALPN.to_vec()]).bind().await?;
            tokio::spawn(self.clone().answer(ep.clone()));
            tokio::spawn(self.clone().rounds(ep.clone()));
            anyhow::Ok(ep)
        };
        self.node.get_or_try_init(open).await.cloned()
    }

    /// Whom this PC keeps a connection to while Our servers are up: the two who would host, and everybody if it is one of them.
    fn linked(&self, c: &Company) -> Vec<String> {
        let mut by: Vec<_> = c.players.iter().filter(|m| m.score > 0).map(|m| (Reverse(m.score), &m.key)).collect();
        by.sort();
        let first: Vec<_> = by.iter().take(2).map(|x| x.1).collect();
        c.players.iter().filter(|m| m.key != self.me && (first.contains(&&m.key) || first.contains(&&self.me))).map(|m| m.key.clone()).collect()
    }

    pub fn guardian(&self, part: &[u8], last: bool) {
        let whole = {
            let mut s = self.st.lock().unwrap();
            if s.part.len() + part.len() > GUARDIAN_MOST {
                s.part.clear();
                return;
            }
            s.part.extend_from_slice(part);
            if !last {
                return;
            }
            std::mem::take(&mut s.part)
        };
        if serde_json::from_slice::<serde::de::IgnoredAny>(&whole).is_ok() {
            if let Err(e) = write_private(&self.cfg.dir.join("guardian.json"), &whole) {
                tracing::warn!("the Guardian was not kept: {e}");
            }
        }
    }

    /// The record of the mission this player is in (`Frame::Run`).
    pub fn run(&self, part: &[u8], first: bool) {
        let path = self.cfg.dir.join("run.jsonl");
        let done = if first && part.is_empty() {
            std::fs::remove_file(&path).or_else(|e| if e.kind() == std::io::ErrorKind::NotFound { Ok(()) } else { Err(e) })
        } else if first {
            write_private(&path, part)
        } else if std::fs::metadata(&path).is_ok_and(|m| m.len() + part.len() as u64 <= RUN_MOST as u64) {
            std::fs::OpenOptions::new().append(true).open(&path).and_then(|mut f| std::io::Write::write_all(&mut f, part))
        } else {
            Ok(())
        };
        if let Err(e) = done {
            tracing::warn!("the mission's record was not kept: {e}");
            let _ = std::fs::remove_file(&path); // one with a hole in it is none
        }
    }

    /// ... if it is of now.
    fn own_run(&self) -> Vec<u8> {
        let path = self.cfg.dir.join("run.jsonl");
        let fresh = std::fs::metadata(&path).and_then(|m| m.modified()).is_ok_and(|t| t.elapsed().is_ok_and(|a| a < RUN_KEPT));
        if fresh { std::fs::read(path).unwrap_or_default() } else { Vec::new() }
    }

    /// A new session, on Our servers or not: nothing of the last one's holds.
    pub fn begin(&self, ours: bool) {
        let mut s = self.st.lock().unwrap();
        s.word.up = ours;
        s.doing.clear();
        s.part.clear();
    }

    pub fn ended(&self) {
        self.st.lock().unwrap().word.up = false;
    }

    pub fn status(&self, json: &[u8]) {
        let v: serde_json::Value = serde_json::from_slice(json).unwrap_or_default();
        self.st.lock().unwrap().doing = v["details"].as_str().unwrap_or_default().into();
    }

    /// Nothing is lost by another sign-in now. Not known counts as no.
    fn calm(&self) -> bool {
        matches!(self.st.lock().unwrap().doing.as_str(), "Orbit" | "The Tower")
    }

    /// Whether the failed tries since `first` mean that Our servers are gone, and there is somebody's word on who plays here.
    pub fn gone(&self, tries: u32, first: Instant) -> bool {
        let s = self.st.lock().unwrap();
        tries >= TRIES && first.elapsed() >= self.cfg.pace * TRIES && unix() >= s.known.hold && s.known.players.iter().any(|m| m.key == self.me)
    }

    fn member(&self, key: &str) -> Option<Member> {
        self.st.lock().unwrap().known.players.iter().find(|m| m.key == key && name_ok(&m.name)).cloned()
    }

    /// `ours`: one try whether Our servers answer.
    pub async fn outage<F, R>(self: &Arc<Self>, ours: F) -> Result<Outage>
    where
        F: Fn() -> R + Send + 'static,
        R: std::future::Future<Output = bool> + Send + 'static,
    {
        let ep = self.open().await?;
        {
            let mut s = self.st.lock().unwrap();
            s.word = Word { release: self.cfg.release.clone(), score: self.score, ..Default::default() };
            s.away = true;
        }
        self.plan.send_replace(Plan::Wait);
        let plan = self.plan.subscribe();
        let (home_tx, home) = watch::channel(false);
        let pace = self.cfg.pace;
        let probe = tokio::spawn(async move {
            let mut row = 0;
            loop {
                tokio::time::sleep(pace * 2).await;
                row = if ours().await { row + 1 } else { 0 };
                let _ = home_tx.send(row >= BACK);
            }
        })
        .abort_handle();
        Ok(Outage { plan, home, probe, t: self.clone(), ep })
    }

    /// The others ask, or come to play.
    async fn answer(self: Arc<Self>, ep: Endpoint) {
        while let Some(incoming) = ep.accept().await {
            let t = self.clone();
            tokio::spawn(async move {
                let c = tokio::time::timeout(Duration::from_secs(10), async { incoming.await }).await.ok()?.ok()?;
                let id = c.remote_id().to_string();
                while let Some(m) = t.member(&id) {
                    let (mut send, mut recv) = c.accept_bi().await.ok()?;
                    match recv.read_u8().await.ok()? {
                        b'w' => {
                            let w = serde_json::from_slice(&recv.read_to_end(WORD_MOST).await.ok()?).ok()?;
                            let mine = {
                                let mut s = t.st.lock().unwrap();
                                s.seen.insert(id.clone(), (w, Instant::now()));
                                serde_json::to_vec(&s.word).ok()?
                            };
                            send.write_all(&mine).await.ok()?;
                            let _ = send.finish();
                        }
                        b'p' => {
                            let (t, c) = (t.clone(), c.clone());
                            tokio::spawn(async move {
                                let hosting = t.st.lock().unwrap().hosting.clone()?;
                                let n = recv.read_u32().await.ok()? as usize;
                                if n > GUARDIAN_MOST {
                                    return None;
                                }
                                let mut copy = vec![0; n];
                                recv.read_exact(&mut copy).await.ok()?;
                                t.file(&m, &copy);
                                let n = recv.read_u32().await.ok()? as usize;
                                if n > RUN_MOST {
                                    return None;
                                }
                                let mut run = vec![0; n];
                                recv.read_exact(&mut run).await.ok()?;
                                t.file_run(&m, &run);
                                let state = hosting.state.clone();
                                drop(hosting);
                                let (sink, stream) = framed(recv, send);
                                play(state, &m, sink, stream).await;
                                drop(c);
                                Some(())
                            });
                        }
                        _ => return None,
                    }
                }
                c.close(1u8.into(), b"not expected");
                Some(())
            });
        }
    }

    async fn ask(&self, ep: &Endpoint, peer: &str) -> Result<()> {
        let old = self.st.lock().unwrap().links.get(peer).filter(|c| c.close_reason().is_none()).cloned();
        let c = match old {
            Some(c) => c,
            None => {
                let c = ep.connect(peer.parse::<EndpointId>()?, ALPN).await?;
                self.st.lock().unwrap().links.insert(peer.into(), c.clone());
                c
            }
        };
        let asked = async {
            let (mut send, mut recv) = c.open_bi().await?;
            let mut v = vec![b'w'];
            v.extend(serde_json::to_vec(&self.st.lock().unwrap().word)?);
            send.write_all(&v).await?;
            send.finish()?;
            anyhow::Ok(serde_json::from_slice::<Word>(&recv.read_to_end(WORD_MOST).await?)?)
        };
        // a PC that went to sleep leaves a connection that only looks open
        match tokio::time::timeout(self.cfg.pace * 2, asked).await {
            Ok(Ok(w)) => {
                self.st.lock().unwrap().seen.insert(peer.into(), (w, Instant::now()));
                Ok(())
            }
            _ => {
                self.st.lock().unwrap().links.remove(peer);
                bail!("no answer")
            }
        }
    }

    async fn rounds(self: Arc<Self>, ep: Endpoint) {
        let pace = self.cfg.pace;
        let mut tick = tokio::time::interval(pace);
        tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
        let (mut with, mut since, mut n) = (Vec::new(), Instant::now(), 0u32);
        loop {
            tick.tick().await;
            n = n.wrapping_add(1);
            let (away, others) = {
                let mut s = self.st.lock().unwrap();
                let others: Vec<String> = if s.away { s.known.players.iter().filter(|m| m.key != self.me).map(|m| m.key.clone()).collect() } else { self.linked(&s.company) };
                if !s.away {
                    s.links.retain(|k, c| others.contains(k) && c.close_reason().is_none());
                }
                (s.away, others)
            };
            // iroh keeps a connection alive by itself; now and then is enough to see that it still works
            if !away && n % 6 != 1 {
                continue;
            }
            for peer in others {
                let (t, ep) = (self.clone(), ep.clone());
                // one that didn't come about is tried again at the next pace
                if t.st.lock().unwrap().asking.insert(peer.clone()) {
                    tokio::spawn(async move {
                        let _ = tokio::time::timeout(Duration::from_secs(15), t.ask(&ep, &peer)).await;
                        t.st.lock().unwrap().asking.remove(&peer);
                    });
                }
            }
            if !away {
                (with, since) = (Vec::new(), Instant::now());
                continue;
            }
            let next = {
                let mut s = self.st.lock().unwrap();
                if !s.away {
                    continue; // it ended meanwhile
                }
                s.seen.retain(|_, (_, at)| at.elapsed() < pace * 5);
                let mut seen: Vec<(String, Word)> = s.seen.iter().map(|(k, (w, _))| (k.clone(), w.clone())).collect();
                seen.sort_by(|a, b| a.0.cmp(&b.0));
                let ids: Vec<String> = seen.iter().map(|x| x.0.clone()).collect();
                if ids != with {
                    (with, since) = (ids, Instant::now());
                }
                // nobody else there: they may be a little later, or it is this PC's own internet
                let settled = since.elapsed() >= pace * if with.is_empty() { 9 } else { 3 };
                s.word.players = s.hosting.as_ref().map_or(0, |h| h.state.playing());
                let (vote, next) = decide(&self.me, &s.word, &seen, settled);
                s.word.vote = vote;
                s.word.host = next == Plan::Host;
                if next == Plan::Host && s.hosting.is_none() && s.starting.is_none() {
                    let t = self.clone();
                    s.starting = Some(tokio::spawn(async move { t.host().await }).abort_handle());
                } else if next != Plan::Host {
                    if let Some(a) = s.starting.take() {
                        a.abort();
                    }
                    s.hosting = None;
                }
                s.word.ready = s.hosting.is_some();
                match next {
                    Plan::Host if !s.word.ready => Plan::Wait,
                    p => p,
                }
            };
            self.plan.send_if_modified(|p| std::mem::replace(p, next.clone()) != next);
        }
    }

    /// Starts this PC's servers. When that fails, or when they end, this PC is out of the running.
    async fn host(self: Arc<Self>) {
        let r = tokio::time::timeout(self.cfg.pace * START_IN, self.start()).await.unwrap_or_else(|_| Err(anyhow::anyhow!("not ready in time")));
        let mut s = self.st.lock().unwrap();
        s.starting = None;
        match r {
            Ok((h, out)) => {
                let h = Arc::new(h);
                let here = Arc::downgrade(&h);
                s.hosting = Some(h);
                let t = self.clone();
                tokio::spawn(async move {
                    let mut lines = BufReader::new(out).lines();
                    while let Ok(Some(_)) = lines.next_line().await {}
                    let mut s = t.st.lock().unwrap();
                    if here.upgrade().is_some_and(|h| s.hosting.as_ref().is_some_and(|x| Arc::ptr_eq(x, &h))) {
                        (s.hosting, s.word.host, s.word.score) = (None, false, 0);
                    }
                });
            }
            Err(e) => {
                tracing::warn!("this PC's servers did not start: {e:#}");
                (s.word.host, s.word.score) = (false, 0);
            }
        }
    }

    async fn start(&self) -> Result<(Hosting, tokio::process::ChildStdout)> {
        let Company { players, raids, .. } = self.st.lock().unwrap().known.clone();
        let store = self.cfg.dir.join("store");
        // each outage starts from the Guardians as they are now
        let _ = std::fs::remove_dir_all(&store);
        std::fs::create_dir_all(&store)?;
        write_private(&store.join("identities.json"), &identities(&players)?)?;
        if raids.is_object() {
            write_private(&store.join(RAIDS), &serde_json::to_vec(&raids)?)?;
        }
        if let (Some(me), Ok(copy)) = (self.member(&self.me), std::fs::read(self.cfg.dir.join("guardian.json"))) {
            self.file(&me, &copy);
            self.file_run(&me, &self.own_run());
        }
        let (program, args) = self.cfg.serve.split_first().context("this PC can't host")?;
        let mut log = std::fs::File::create(self.cfg.dir.join("servers.log"))?; // why they did not start
        let mut cmd = tokio::process::Command::new(program);
        cmd.args(args).env("D1_TAKEOVER_STORE", &store).stdin(std::process::Stdio::piped()).stdout(std::process::Stdio::piped())
            .stderr(log.try_clone()?);
        for k in ["D1_RELAY_KEY", "D1_RELAY_URL"] {
            cmd.env_remove(k);
        }
        #[cfg(windows)]
        cmd.creation_flags(0x0800_0000); // no console window
        let mut child = cmd.spawn()?;
        let mut out = child.stdout.take().context("no output")?;
        // byte by byte, so that what comes after the line stays for the reader that follows
        let mut line = Vec::new();
        let targets = loop {
            let b = out.read_u8().await.context("they ended")?;
            if b != b'\n' {
                line.push(b);
                ensure!(line.len() < 4096, "an endless line");
                continue;
            }
            let text = String::from_utf8_lossy(&std::mem::take(&mut line)).trim().to_string();
            if let Some(at) = text.strip_prefix("d1-servers: ready ") {
                let w: Vec<&str> = at.split_whitespace().collect();
                let [lab, lp, off] = w[..] else { bail!("no addresses") };
                let t = Targets { lab: lab.parse()?, loopback: lp.parse()?, port_offset: off.parse()? };
                ensure!(t.lab.is_loopback() && t.loopback.is_loopback(), "not this PC's own addresses");
                break t;
            }
            let _ = std::io::Write::write_all(&mut log, format!("{text}\n").as_bytes());
        };
        let keys = self.cfg.dir.join("keys.json");
        write_private(&keys, br#"{"keys":[]}"#)?;
        let state = ServerState::new(KeyStore::open(keys)?, Arc::new(Allowlist::standard()), Sets::Static { slot: 1, targets }, ServerLimits::default())
            .for_company(players.iter().map(|m| (m.n, tester(&m.key))), store);
        Ok((Hosting { _child: child, state: Arc::new(state) }, out))
    }

    /// Keeps a player's own Guardian for this PC's servers, unless they have played here already.
    fn file(&self, m: &Member, copy: &[u8]) {
        let Some(account) = soid(&m.ids["account"]) else { return };
        let ok = serde_json::from_slice::<serde_json::Value>(copy).is_ok_and(|v| soid(&v["account_soid"]) == Some(account));
        let path = self.cfg.dir.join("store").join(format!("account-{account:016x}.json"));
        if ok && !path.exists() {
            if let Err(e) = write_private(&path, copy) {
                tracing::warn!("a player's Guardian was not kept: {e}");
            }
        }
    }

    /// Keeps the record of a mission `m` was in for this PC's activity host. The first of a mission's players to come gives it.
    fn file_run(&self, m: &Member, run: &[u8]) {
        if !soid(&m.ids["account"]).is_some_and(|a| plays_in(run, a)) {
            return;
        }
        let first = run.split(|b| *b == b'\n').next().unwrap_or_default();
        let name: String = Sha256::digest(first).iter().take(8).map(|b| format!("{b:02x}")).collect();
        let dir = self.cfg.dir.join("store").join(RUNS);
        let path = dir.join(format!("{name}.jsonl"));
        if !path.exists() {
            if let Err(e) = std::fs::create_dir_all(&dir).and_then(|_| write_private(&path, run)) {
                tracing::warn!("a mission's record was not kept: {e}");
            }
        }
    }

    /// A way into `host`'s servers, this PC's own or another's.
    async fn enter(self: &Arc<Self>, ep: &Endpoint, plan: &Plan) -> Result<(BoxSink, BoxStream)> {
        match plan {
            Plan::Wait => bail!("no host yet"),
            Plan::Host => {
                let h = self.st.lock().unwrap().hosting.clone().context("not ready")?;
                let me = self.member(&self.me).context("not in the company")?;
                let (a, b) = tokio::io::duplex(1 << 20);
                let state = h.state.clone();
                tokio::spawn(async move {
                    let (r, w) = tokio::io::split(a);
                    let (sink, stream) = framed(r, w);
                    play(state, &me, sink, stream).await;
                });
                let (r, w) = tokio::io::split(b);
                Ok(framed(r, w))
            }
            Plan::Join(id) => {
                let old = self.st.lock().unwrap().links.get(id).filter(|c| c.close_reason().is_none()).cloned();
                let c = match old {
                    Some(c) => c,
                    None => ep.connect(id.parse::<EndpointId>()?, ALPN).await?,
                };
                let copy = std::fs::read(self.cfg.dir.join("guardian.json")).unwrap_or_default();
                let (mut send, recv) = c.open_bi().await?;
                send.write_u8(b'p').await?;
                send.write_u32(copy.len() as u32).await?;
                send.write_all(&copy).await?;
                // only PCs of one release come together (`decide`), so the other knows of it
                let run = self.own_run();
                send.write_u32(run.len() as u32).await?;
                send.write_all(&run).await?;
                Ok(framed(recv, send))
            }
        }
    }
}

/// Whether the player with this account is in the mission of this record (the activity host's `goes_on.rs`), by the last it says of its players.
/// A player's characters differ from the account only in the low 12 bits.
pub fn plays_in(run: &[u8], account: u64) -> bool {
    let last = run.split(|b| *b == b'\n').rev().find(|l| l.starts_with(b"{\"world\"") && l.windows(9).any(|w| w == b"\"seats\":["));
    let Some(seats) = last.and_then(|l| serde_json::from_slice::<serde_json::Value>(l).ok()) else { return false };
    let who = |s: &serde_json::Value| u64::from_str_radix(s["identity"].as_str()?.get(0x30..0x40)?, 16).ok().map(u64::swap_bytes);
    seats["world"]["seats"].as_array().is_some_and(|all| all.iter().any(|s| s["gone"].is_null() && who(s).is_some_and(|c| c >> 12 == account >> 12)))
}

/// Of the activity host's raid file, the rows of these players: `{"checkpoints": [[CHARACTER, ...]], "looted": [[CHARACTER, ...]]}`.
/// A player's characters differ from the account only in the low 12 bits.
pub fn raids_of(all: &serde_json::Value, players: &[Member]) -> serde_json::Value {
    let who: Vec<u64> = players.iter().filter_map(|m| Some(soid(&m.ids["account"])? >> 12)).collect();
    let rows = |k: &str| -> Option<Vec<_>> {
        Some(all.get(k)?.as_array()?.iter().filter(|r| r[0].as_u64().is_some_and(|c| who.contains(&(c >> 12)))).cloned().collect())
    };
    match (rows("checkpoints"), rows("looted")) {
        (Some(c), Some(l)) => serde_json::json!({ "checkpoints": c, "looted": l }),
        _ => serde_json::Value::Null,
    }
}

/// The responder's list of who is who, so that everybody keeps the ids their game already knows.
fn identities(players: &[Member]) -> Result<Vec<u8>> {
    let mut all = serde_json::Map::new();
    let mut next = 1;
    for m in players.iter().filter(|m| name_ok(&m.name)) {
        if let Some(a) = soid(&m.ids["account"]) {
            next = next.max((a >> 12 & 0xffff_ffff) + 1);
            all.insert(m.name.clone(), m.ids.clone());
        }
    }
    Ok(serde_json::to_vec(&serde_json::json!({ "schema": 1, "allocated": next, "players": all }))?)
}

async fn play(state: Arc<ServerState>, m: &Member, sink: BoxSink, stream: BoxStream) {
    let who = KeyHit { tester: tester(&m.key), account: Some(Account { account: String::new(), name: m.name.clone(), start: None }), public: false };
    let mut stop = state.closed();
    tokio::select! {
        _ = session_on(state.clone(), sink, stream, Some(who)) => {}
        _ = stop.wait_for(|s| *s) => {}
    }
}

/// Where the client goes next, during an outage.
pub enum Way {
    Ours,
    Player { sink: BoxSink, stream: BoxStream, here: bool },
}

impl Outage {
    /// Waits for a host, or for Our servers.
    pub async fn way(&mut self) -> Way {
        loop {
            if *self.home.borrow() {
                return Way::Ours;
            }
            let plan = self.plan.borrow_and_update().clone();
            match tokio::time::timeout(Duration::from_secs(20), self.t.enter(&self.ep, &plan)).await {
                Ok(Ok((sink, stream))) => return Way::Player { sink, stream, here: plan == Plan::Host },
                Ok(Err(e)) if plan != Plan::Wait => tracing::info!("the other player's PC: {e:#}"),
                _ => {}
            }
            tokio::select! {
                _ = self.plan.changed() => {}
                _ = self.home.changed() => {}
                _ = tokio::time::sleep(self.t.cfg.pace) => {}
            }
        }
    }

    /// While the player is on somebody's PC: once Our servers are back and the player is in orbit or in the Tower, connects there and ends the
    /// session here, so that the game has somewhere to go at once. Who hosts goes last.
    pub fn watch<F, R>(&self, here: bool, dial: F, kill: oneshot::Sender<End>, found: Arc<Mutex<Option<Dialled>>>) -> tokio::task::AbortHandle
    where
        F: Fn() -> R + Send + 'static,
        R: std::future::Future<Output = Option<Dialled>> + Send + 'static,
    {
        let (home, t) = (self.home.clone(), self.t.clone());
        tokio::spawn(async move {
            let mut row = 0;
            loop {
                tokio::time::sleep(t.cfg.pace).await;
                let alone = !here || t.st.lock().unwrap().hosting.as_ref().is_none_or(|h| h.state.playing() <= 1);
                // twice: not at a glimpse of orbit between two places
                row = if *home.borrow() && alone && t.calm() { row + 1 } else { 0 };
                if row < 2 {
                    continue;
                }
                if let Some(d) = dial().await {
                    *found.lock().unwrap() = Some(d);
                    let _ = kill.send(End::Closed);
                    return;
                }
                row = 0;
            }
        })
        .abort_handle()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Every PC tells every PC it sees its word, round after round; who hosts in the end.
    fn election(scores: &[u32], sees: impl Fn(usize, usize) -> bool, gone: &[usize]) -> (Vec<usize>, Vec<Word>) {
        let id = |i: usize| format!("{i:02}");
        let mut words: Vec<Word> = scores.iter().map(|s| Word { release: "1".into(), score: *s, ..Default::default() }).collect();
        for round in 0..12 {
            for i in (0..scores.len()).filter(|i| !gone.contains(i)) {
                let seen: Vec<_> = (0..scores.len()).filter(|j| *j != i && !gone.contains(j) && sees(i, *j)).map(|j| (id(j), words[j].clone())).collect();
                let (vote, plan) = decide(&id(i), &words[i], &seen, round > 2);
                (words[i].vote, words[i].host) = (vote, plan == Plan::Host);
                let hosts: Vec<usize> = (0..scores.len()).filter(|j| words[*j].host).collect();
                assert!(hosts.iter().all(|a| hosts.iter().all(|b| a == b || !sees(*a, *b))), "two at once: {hosts:?}");
            }
        }
        ((0..scores.len()).filter(|i| words[*i].host).collect(), words)
    }

    #[test]
    fn the_strongest_of_those_who_see_each_other_hosts() {
        let all = |_: usize, _: usize| true;
        assert_eq!(election(&[16, 32, 32], all, &[]).0, [1], "the best, and of two equals the first key");
        assert_eq!(election(&[16, 32, 32], all, &[1]).0, [2], "the next one when it is gone");
        assert_eq!(election(&[0, 0], all, &[]).0, [0usize; 0], "nobody can");
        assert_eq!(election(&[0, 8], all, &[]).0, [1]);
        assert_eq!(election(&[8], all, &[]).0, [0], "alone");
        // 0-1-2, where 0 and 2 can't see each other
        let (hosts, words) = election(&[32, 8, 16], |a, b| a.abs_diff(b) == 1, &[]);
        assert_eq!((hosts, words[1].vote.as_str()), (vec![0, 2], "00"));
    }

    #[test]
    fn versions_stay_apart_and_a_host_somebody_plays_on_stays() {
        let w = |release: &str, host, ready| Word { release: release.into(), score: 9, host, ready, ..Default::default() };
        let a = |word| [("a".to_string(), word)];
        assert_eq!(decide("b", &w("2", false, false), &a(w("1", true, true)), true).1, Plan::Host);
        assert_eq!(decide("b", &w("1", false, false), &a(w("1", true, true)), true).1, Plan::Join("a".into()));
        assert_eq!(decide("b", &w("1", false, false), &a(w("1", true, false)), true).1, Plan::Wait);
        let mut mine = w("1", true, true);
        assert_eq!(decide("b", &mine, &a(w("1", true, true)), true).1, Plan::Join("a".into()));
        mine.players = 2;
        assert_eq!(decide("b", &mine, &a(w("1", true, true)), true).1, Plan::Host);
    }

    #[test]
    fn everybody_played_with_is_remembered_once_and_who_is_there_now_keeps_their_number() {
        let m = |n: u8, key: &str, name: &str, id: u32| Member { n, key: key.into(), name: name.into(), release: "1".into(), score: 1, ids: serde_json::json!({ "account": format!("0x{id:x}") }) };
        let c = |players| Company { players, ..Default::default() };
        let list = |c: &Company| c.players.iter().map(|m| (m.n, m.key.clone())).collect::<Vec<_>>();
        let monday = known(&c(vec![m(1, "a", "Ana", 1), m(2, "b", "Bob", 2), m(3, "c", "Cyd", 3)]), &Company::default());
        let tuesday = known(&c(vec![m(1, "a", "Ana", 1), m(2, "d", "Dan", 4)]), &monday);
        assert_eq!(list(&tuesday), [(1, "a".into()), (2, "d".into()), (0, "b".into()), (3, "c".into())]);
        // Bob on a new PC, Cyd under a new name
        let friday = known(&c(vec![m(5, "b2", "bob", 2), m(6, "c", "Cleo", 3)]), &tuesday);
        assert_eq!(list(&friday), [(5, "b2".into()), (6, "c".into()), (1, "a".into()), (2, "d".into())]);
        let many = c((0..99).map(|i| m(1, &format!("k{i}"), &format!("N{i}"), 100 + i)).collect());
        assert_eq!(known(&c(vec![m(1, "a", "Ana", 1)]), &many).players.len(), KNOWN);
    }

    #[test]
    fn nobody_hosts_while_somebody_still_reaches_our_servers() {
        let w = |up, host| Word { release: "1".into(), score: 9, up, host, ..Default::default() };
        let a = |word| [("a".to_string(), word)];
        assert_eq!(decide("b", &w(false, false), &a(w(true, false)), true), (String::new(), Plan::Wait));
        assert_eq!(decide("b", &w(false, true), &a(w(true, false)), true).1, Plan::Host, "who hosts already goes on for the others");
    }

    #[test]
    fn the_score_is_memory_then_speed_and_little_on_battery() {
        assert_eq!(score(5.0, 6.0, 100.0, false), 0);
        assert!(score(16.0, 6.0, 10.0, false) > score(8.0, 6.0, 60.0, false));
        assert!(score(8.0, 6.0, 60.0, false) > score(8.0, 6.0, 10.0, false));
        assert!(score(32.0, 6.0, 100.0, true) < score(12.0, 6.0, 10.0, false));
        assert!(u64::from(score(999.0, 6.0, 999.0, false)) <= SCORE_MOST);
    }

    #[test]
    fn only_the_players_here_are_named_in_the_raids() {
        let m = Member { n: 1, key: String::new(), name: "Ana".into(), release: String::new(), score: 1, ids: serde_json::json!({ "account": "0xd101000000007001" }) };
        let (ana, eve) = (0xd101_0000_0000_7102u64, 0xd101_0000_0000_8101u64);
        let all = serde_json::json!({ "checkpoints": [[ana, 5, 1, "x", 9], [eve, 5, 2, "y", 9]], "looted": [[eve, 5, "x", 9]] });
        assert_eq!(raids_of(&all, &[m]), serde_json::json!({ "checkpoints": [[ana, 5, 1, "x", 9]], "looted": [] }));
        assert!(raids_of(&serde_json::Value::Null, &[]).is_null());
    }

    #[test]
    fn everybody_keeps_their_ids_and_a_newcomer_gets_none_of_them() {
        let m = |n: u8, name: &str, ids| Member { n, key: "k".repeat(64), name: name.into(), release: "1".into(), score: 1, ids };
        let ids = serde_json::json!({ "account": "0xd101000000007001", "character": "0xd101000000007101", "profile": "0xd101000000007201" });
        let out = identities(&[m(1, "Ana", ids.clone()), m(2, "Bob", serde_json::Value::Null), m(3, "../x", ids.clone())]).unwrap();
        let v: serde_json::Value = serde_json::from_slice(&out).unwrap();
        assert_eq!(v, serde_json::json!({ "schema": 1, "allocated": 8, "players": { "Ana": ids } }));
    }
}
