// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Transport glue shared by both sides. The server speaks axum's WebSocket and the client
//! tokio-tungstenite's; each adapts to these two small enums, so the session logic exists once.

use crate::frame::{kept, Frame, T_ACK, T_PING, T_PONG};
use crate::mux::{End, Mux, OutRx};
use futures_util::{Sink, SinkExt, Stream, StreamExt};
use std::collections::VecDeque;
use std::pin::Pin;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};
use tokio::io::{AsyncRead, AsyncReadExt, AsyncWrite, AsyncWriteExt};
use tokio::sync::{mpsc, oneshot, Notify};

pub const SUBPROTOCOL: &str = "d1-relay.v1";
pub const PATH: &str = "/relay/v1";
/// Largest WebSocket message either side accepts: a 65536-byte DATA or a maximal UDP datagram plus
/// headers.
pub const MAX_MESSAGE: usize = 70_000;
/// Largest handshake text frame.
pub const MAX_HANDSHAKE: usize = 4096;
/// The session names a tester may ask for; each has its own server settings.
pub const SESSIONS: [&str; 4] = ["orbit", "mission1", "tower", SHARED_SESSION];
/// What 0.1.49 and older are told when they ask for a server that is gone; the launcher shows it.
pub const CLOSED: &str = "The Test and Modded servers have closed. Choose Our servers, or This PC";
/// The session every tester joins together: one server set (owned by this name, not by a tester)
/// and a peer number per player.
pub const SHARED_SESSION: &str = "together";

/// The shared set, if this session (or set owner) name is its; None for a dev key's own.
pub fn shared_set(name: &str) -> Option<&'static str> {
    (name == SHARED_SESSION).then_some(SHARED_SESSION)
}

pub enum WsIn {
    Text(String),
    Binary(Vec<u8>),
    /// The peer closed; the close code when it sent one.
    Close(Option<u16>),
    /// WebSocket-level ping/pong and anything else the library already handled.
    Other,
}

pub enum WsOut {
    Text(String),
    Binary(Vec<u8>),
    Close(u16),
}

pub type BoxStream = Pin<Box<dyn Stream<Item = Result<WsIn, String>> + Send>>;
pub type BoxSink = Pin<Box<dyn Sink<WsOut, Error = String> + Send>>;

fn close_code(end: &End) -> u16 {
    match end {
        End::Protocol(_) => 1002,
        End::Timeout => 1001,
        End::Closed => 1000,
        End::Overload(_) => 4004,
        End::Revoked => 1008,
        End::Superseded => 4001,
        End::Dead => 4002,
        End::Staff => 4003,
        End::PeerClose(_) => 1000,
    }
}

/// How long the server keeps a session whose line broke. The client knows of the break as well and is back in a second or two, if its
/// player is there at all: until then the others see somebody who stands still, and the place is taken.
pub const HOLD: Duration = Duration::from_secs(10);
/// Kept frames the other side has not confirmed: above this many bytes nothing more of them is sent.
const UNCONFIRMED_MOST: usize = 4 << 20;
/// What came in is confirmed after this many bytes or frames, and with every ping.
const CONFIRM_BYTES: usize = 256 << 10;
const CONFIRM_FRAMES: u64 = 64;

/// What lets one session go on over another connection (a line), without the game's streams noticing: what may have been lost
/// with the last line is sent again, and nothing twice. Only when both sides said so in the handshake (`Hello::resume`, `Ack::resume`).
pub struct Again {
    /// Kept frames (`frame::kept`) that came and were taken.
    got: AtomicU64,
    /// When anything last came.
    heard: Mutex<Instant>,
    /// How long this side waits for another line.
    hold: Duration,
    /// The line broke, and there is no other yet.
    broken: AtomicBool,
    sent: Mutex<Sent>,
    room: Notify,
}

#[derive(Default)]
struct Sent {
    /// How many kept frames came before `frames`: the other side has them.
    before: u64,
    frames: VecDeque<Vec<u8>>,
    bytes: usize,
}

impl Sent {
    /// The other side has `n` of all.
    fn confirmed(&mut self, n: u64) {
        while self.before < n {
            let Some(f) = self.frames.pop_front() else { return };
            self.bytes -= f.len();
            self.before += 1;
        }
    }
}

impl Again {
    pub fn new(hold: Duration) -> Arc<Again> {
        Arc::new(Again { hold, got: 0.into(), heard: Mutex::new(Instant::now()), broken: false.into(), sent: Mutex::default(), room: Notify::new() })
    }

    pub fn got(&self) -> u64 {
        self.got.load(Ordering::Relaxed)
    }

    pub fn silent(&self) -> Duration {
        self.heard.lock().unwrap().elapsed()
    }

    /// Whether the line is gone, or has said nothing for `quiet`.
    pub fn lost(&self, quiet: Duration) -> bool {
        self.broken.load(Ordering::Relaxed) || self.silent() >= quiet
    }

    /// Another line takes over.
    pub fn renewed(&self) {
        *self.heard.lock().unwrap() = Instant::now();
        self.broken.store(false, Ordering::Relaxed);
    }

    fn confirmed(&self, n: u64) {
        self.sent.lock().unwrap().confirmed(n);
        self.room.notify_one();
    }

    fn full(&self) -> bool {
        self.sent.lock().unwrap().bytes > UNCONFIRMED_MOST
    }
}

/// One connection that carries a session.
pub struct Line {
    pub sink: BoxSink,
    pub stream: BoxStream,
    /// What the other side has of this side's kept frames.
    pub has: u64,
    /// Client: how many kept frames came before the first one the server sends now. Those it has already are dropped.
    pub from: Option<u64>,
    /// Server: the answer to the client, still to be sent with what came until now.
    pub ack: Option<Ack>,
}

/// Whether the connection broke, rather than somebody ending the session.
fn broke(end: &End) -> bool {
    // 1001, 1006 and 1011 to 1014 are what something in between says when it goes away
    matches!(end, End::Closed | End::PeerClose(1001 | 1006 | 1011..=1014))
}

/// Sends what waits, until `close` says otherwise or the connection fails.
async fn write(mut sink: BoxSink, out: Arc<tokio::sync::Mutex<OutRx>>, again: Option<Arc<Again>>, has: u64, ack: Option<Ack>, mut close: oneshot::Receiver<u16>) -> Result<(), String> {
    // the last line's writer is gone once this is free: nothing is added to `sent` behind our back
    let mut out = out.lock().await;
    let mut first = Vec::new();
    if let Some(a) = &again {
        out.skip_first();
        let mut s = a.sent.lock().unwrap();
        s.confirmed(has);
        first.extend(ack.map(|k| WsOut::Text(serde_json::to_string(&Ack { resume: Some((a.got(), s.before)), ..k }).unwrap())));
        first.extend(s.frames.iter().cloned().map(WsOut::Binary));
    }
    let run = async {
        for f in first {
            sink.send(f).await?;
        }
        loop {
            let full = again.as_ref().is_some_and(|a| a.full());
            let f = tokio::select! {
                f = out.recv_if(!full) => f,
                _ = async { again.as_ref().unwrap().room.notified().await }, if full => continue,
            };
            let Some(f) = f else { return sink.close().await };
            if let Some(a) = again.as_ref().filter(|_| kept(&f)) {
                let mut s = a.sent.lock().unwrap();
                s.bytes += f.len();
                s.frames.push_back(f.clone());
            }
            sink.send(WsOut::Binary(f)).await?;
        }
    };
    let code = tokio::select! {
        biased;
        code = &mut close => code,
        r = run => return r,
    };
    if let Ok(code) = code {
        sink.send(WsOut::Close(code)).await?;
    }
    sink.close().await
}

/// Run one established session (handshake already done) until it ends. Reading and writing the
/// WebSocket are separate tasks, so two busy directions cannot deadlock on full socket buffers.
/// `kill` ends the session early (a revoked key) when it fires. With `again` the session goes on over each line that comes there.
pub async fn pump(
    mux: Arc<Mux>,
    stream: BoxStream,
    sink: BoxSink,
    out_rx: OutRx,
    kill: Option<oneshot::Receiver<End>>,
    again: Option<(Arc<Again>, mpsc::Receiver<Line>)>,
) -> End {
    let (in_tx, in_rx) = mpsc::channel::<Vec<u8>>(64);
    let mut core = tokio::spawn(mux.clone().run(in_rx));
    let _stop = StopOnDrop(mux.clone());
    let _abort = AbortOnDrop(vec![core.abort_handle()]);
    let mut out_rx = Some(Arc::new(tokio::sync::Mutex::new(out_rx)));
    let (again, mut lines) = again.unzip();
    let mut next = async || match &mut lines {
        Some(l) => l.recv().await,
        None => None,
    };
    let killed = async {
        match async { kill?.await.ok() }.await {
            Some(e) => e,
            None => std::future::pending().await,
        }
    };
    tokio::pin!(killed);
    let mut line = Line { sink, stream, has: 0, from: None, ack: None };
    let end = loop {
        let Line { sink, mut stream, has, from, ack } = line;
        let mut skip = 0;
        if let Some(a) = &again {
            skip = from.map_or(0, |n| a.got().saturating_sub(n));
            a.renewed();
        }
        let (mut close_tx, close_rx) = oneshot::channel::<u16>();
        // the only one without `again`: when it fails nothing is queued any more (`OutQueue::gone`)
        let out = if again.is_some() { out_rx.clone() } else { out_rx.take() };
        let writer = tokio::spawn(write(sink, out.expect("one line, or again"), again.clone(), has, ack, close_rx));
        let _abort = AbortOnDrop(vec![writer.abort_handle()]);
        let read = async {
            let (mut bytes, mut frames) = (0, 0);
            loop {
                match stream.next().await {
                    None | Some(Err(_)) | Some(Ok(WsIn::Close(None))) => return Some(End::Closed),
                    Some(Ok(WsIn::Close(Some(code)))) => return Some(End::PeerClose(code)),
                    Some(Ok(WsIn::Binary(b))) => {
                        let (kind, len, keep) = (b.first().copied(), b.len(), kept(&b));
                        if let Some(a) = &again {
                            *a.heard.lock().unwrap() = Instant::now();
                            if let (Some(T_ACK), Ok(Frame::Ack(n))) = (kind, Frame::decode(&b)) {
                                a.confirmed(n);
                                continue;
                            }
                            if keep && skip > 0 {
                                skip -= 1;
                                continue;
                            }
                        }
                        // Keep reads bounded. If the core stopped receiving, let its own result win.
                        in_tx.send(b).await.ok()?;
                        if let Some(a) = &again {
                            if keep {
                                a.got.fetch_add(1, Ordering::Relaxed);
                                (bytes, frames) = (bytes + len, frames + 1);
                            }
                            if bytes >= CONFIRM_BYTES || frames >= CONFIRM_FRAMES || (frames > 0 && matches!(kind, Some(T_PING | T_PONG))) {
                                (bytes, frames) = (0, 0);
                                mux.confirm(a.got());
                            }
                        }
                    }
                    Some(Ok(WsIn::Text(_))) => return Some(End::Protocol("text frame after handshake".into())),
                    Some(Ok(WsIn::Other)) => tokio::task::consume_budget().await,
                }
                // A continuously readable peer must not hide a failed writer.
                if writer.is_finished() {
                    return Some(End::Closed);
                }
            }
        };
        // Prefer an explicit end (especially peer codes 4001 and 4003) to a concurrent write error.
        // The writer drops close_rx on failure, waking us even during a blocked inbound send.
        let end = tokio::select! {
            biased;
            e = &mut killed => e,
            r = &mut core => r.unwrap_or(End::Closed),
            Some(l) = next() => { line = l; continue }
            Some(e) = read => e,
            _ = close_tx.closed() => End::Closed,
        };
        // Without streams there is no game to keep the session for: its player has left.
        if again.is_some() && broke(&end) && mux.open_streams() > 0 {
            again.as_ref().unwrap().broken.store(true, Ordering::Relaxed);
            writer.abort();
            let mut out = out_rx.as_ref().unwrap().lock().await;
            tokio::select! {
                biased;
                e = &mut killed => break e,
                r = &mut core => break r.unwrap_or(End::Closed),
                Some(l) = next() => { line = l; continue }
                // what the games say to each other is worth nothing later
                _ = async { while out.recv_if(false).await.is_some() {} std::future::pending::<()>().await } => {}
                _ = tokio::time::sleep(again.as_ref().unwrap().hold) => {}
            }
            break end;
        }
        core.abort();
        mux.shutdown();
        let _ = close_tx.send(close_code(&end));
        let _ = tokio::time::timeout(Duration::from_secs(2), writer).await;
        return end;
    };
    core.abort();
    mux.shutdown();
    end
}

/// First client message.
#[derive(serde::Serialize, serde::Deserialize, Debug)]
pub struct Hello {
    pub v: u32,
    /// Which tester session this is: one of `SESSIONS`.
    pub session: String,
    pub tester_key: String,
    pub install_id: String,
    pub launcher_version: String,
    pub release: String,
    /// A specific activity (56578 activity index) to play; only with the `mission1` session, and
    /// only one the server offers.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub activity: Option<u16>,
    /// This client takes STATUS frames. Absent from the JSON when false; an older server ignores it.
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub status: bool,
    /// This client's public key for direct connections between players (`crate::direct`): it takes WAYS frames. None when that is off.
    /// Was `direct` up to 0.1.50, whose start on Windows refuses the socket of its own: those are told of nobody.
    #[serde(default, rename = "direct2", skip_serializing_if = "Option::is_none")]
    pub direct: Option<String>,
    /// This client can go on with another player's PC when this server is gone (`crate::takeover`): it takes COMPANY and GUARDIAN frames.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub take_over: Option<Offer>,
    /// The player number the game on this PC already runs with.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub number: Option<u8>,
    /// The highest player number this PC has an address for (`crate::peer::MAX_PEERS`). None: a client that knows twelve.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub peers: Option<u8>,
    /// This client can take its session to another connection ([`Again`]). None: an older client, and nothing changes for it.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub resume: Option<Resume>,
}

#[derive(serde::Serialize, serde::Deserialize, Clone, Debug)]
pub struct Resume {
    /// The session to go on with; empty: a new one.
    pub session: String,
    /// The kept frames this client has of it.
    pub got: u64,
}

#[derive(serde::Serialize, serde::Deserialize, Clone, Debug)]
pub struct Offer {
    /// The public key its PC is reached under.
    pub key: String,
    /// How well it would host; 0: it can't.
    pub score: u32,
    /// It takes the record of the mission its player is in (`Frame::Run`).
    #[serde(default)]
    pub run: bool,
}

/// The same messages over any pair of byte streams (a connection between two PCs): `u32 length (BE) | t, b or c | data`.
pub fn framed(r: impl AsyncRead + Unpin + Send + 'static, w: impl AsyncWrite + Unpin + Send + 'static) -> (BoxSink, BoxStream) {
    let sink = futures_util::sink::unfold(w, |mut w, o: WsOut| async move {
        let (kind, data) = match o {
            WsOut::Text(t) => (b't', t.into_bytes()),
            WsOut::Binary(b) => (b'b', b),
            WsOut::Close(code) => (b'c', code.to_be_bytes().to_vec()),
        };
        let mut v = Vec::with_capacity(5 + data.len());
        v.extend_from_slice(&(data.len() as u32).to_be_bytes());
        v.push(kind);
        v.extend_from_slice(&data);
        w.write_all(&v).await.map_err(|e| e.to_string())?;
        w.flush().await.map_err(|e| e.to_string())?;
        Ok::<_, String>(w)
    });
    let stream = futures_util::stream::unfold(Some(r), |r| async move {
        let mut r = r?;
        let one = async {
            let n = r.read_u32().await.map_err(|e| e.to_string())? as usize;
            if n > MAX_MESSAGE {
                return Err("message too large".to_string());
            }
            let mut b = vec![0; n + 1];
            r.read_exact(&mut b).await.map_err(|e| e.to_string())?;
            let data = b.split_off(1);
            Ok(match b[0] {
                b't' => WsIn::Text(String::from_utf8(data).map_err(|e| e.to_string())?),
                b'b' => WsIn::Binary(data),
                b'c' => WsIn::Close(data.try_into().ok().map(u16::from_be_bytes)),
                _ => WsIn::Other,
            })
        }
        .await;
        let next = one.is_ok().then_some(r);
        Some((one, next))
    });
    (Box::pin(sink), Box::pin(stream))
}

/// Server reply to the handshake.
#[derive(serde::Serialize, serde::Deserialize, Debug)]
pub struct Ack {
    pub ok: bool,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub session: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub slot: Option<u32>,
    /// The accepted activity, echoed; None when the Hello had none.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub activity: Option<u16>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub error: Option<String>,
    /// The server carries OPEN_ITEMS streams (`--items-port`). Absent from the JSON when false, and
    /// an older client ignores it.
    #[serde(default, skip_serializing_if = "std::ops::Not::not")]
    pub items: bool,
    /// This player's number in the shared set (1..=32); only a shared session has one.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub peer: Option<u8>,
    /// The online name this player has in the shared set, where every player needs their own.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub player: Option<String>,
    /// The session can be taken to another connection; the kept frames the server has of it, and how many it sent before those it
    /// sends now. Only to a client that asked.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub resume: Option<(u64, u64)>,
}

/// If the session future is cancelled (server shutdown), its tasks must not outlive it.
struct StopOnDrop(Arc<Mux>);

impl Drop for StopOnDrop {
    fn drop(&mut self) {
        self.0.shutdown();
    }
}

struct AbortOnDrop(Vec<tokio::task::AbortHandle>);

impl Drop for AbortOnDrop {
    fn drop(&mut self) {
        for h in &self.0 {
            h.abort();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::frame::Frame;
    use crate::mux::{out_queue, Side};
    use crate::ports::Allowlist;
    use futures_util::{sink, stream, FutureExt};

    #[test]
    fn a_client_up_to_0_1_50_is_told_of_nobody() {
        let hello = |key: &str| {
            let text = format!(r#"{{"v":1,"session":"together","tester_key":"","install_id":"","launcher_version":"","release":"","{key}":"k"}}"#);
            serde_json::from_str::<Hello>(&text).unwrap().direct
        };
        assert_eq!(hello("direct"), None);
        assert_eq!(hello("direct2").as_deref(), Some("k"));
    }

    #[tokio::test]
    async fn failed_write_ends_a_silent_session_but_preserves_a_ready_peer_close() {
        for code in [None, Some(4001), Some(4003)] {
            let (out, rx) = out_queue();
            let mux = Mux::new(Side::Client, out.clone(), Arc::new(Allowlist::standard()), "test".into());
            let (failed, failure) = oneshot::channel();
            let sink = sink::unfold(failed, |failed, _: WsOut| async move {
                failed.send(()).unwrap();
                Err("disconnected".into())
            });
            let (peer, close) = oneshot::channel();
            let stream = stream::once(async { Ok(WsIn::Close(Some(close.await.unwrap()))) });
            out.send(&Frame::Ping(1));
            let session = pump(mux, Box::pin(stream), Box::pin(sink), rx, None, None);
            tokio::pin!(session);

            // On this single-thread runtime the writer exits before the test resumes.
            assert_eq!(session.as_mut().now_or_never(), None);
            failure.await.unwrap();
            assert!(out.gone());
            if let Some(code) = code {
                peer.send(code).unwrap();
            }
            assert_eq!(session.now_or_never(), Some(code.map_or(End::Closed, End::PeerClose)));
        }
    }
}
