// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! The Discord status over the relay, offline: a real relay server and client, and a stand-in for
//! the set's activity host that answers only for the addresses it has really seen. Also both mixes of
//! an older and a newer side.

use d1_relay::client::{self, ClientConfig};
use d1_relay::keys::{sha256_hex, KeyStore};
use d1_relay::ports::{Allowlist, RolePorts};
use d1_relay::server::{self, ServerLimits, ServerState};
use d1_relay::sets::Sets;
use d1_relay::mux::Targets;
use futures_util::{SinkExt, StreamExt};
use std::net::IpAddr;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tokio::net::{TcpListener, TcpStream, UdpSocket};
use tokio_tungstenite::tungstenite::client::IntoClientRequest;
use tokio_tungstenite::tungstenite::Message;

const SET: &str = "127.0.0.62";
const KEY: &str = "test-key-status";
const AH: u16 = 4110;
const BAP: u16 = 3075;

fn ip(s: &str) -> IpAddr {
    s.parse().unwrap()
}

fn temp(tag: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("d1relay-status-{tag}-{}", std::process::id()));
    std::fs::create_dir_all(&d).unwrap();
    d
}

/// A set on `SET`: listeners for the two ports (moved by the returned offset) and, with `answers`,
/// the status question: the activity is "Dust Palace" while a connection the question names is open.
async fn set(answers: bool) -> u16 {
    // a port P free for TCP and UDP, with P - 1035 free for the BAP listener
    let (ah, udp, bap, port) = loop {
        let ah = TcpListener::bind((ip(SET), 0)).await.unwrap();
        let port = ah.local_addr().unwrap().port();
        if port < 6000 {
            continue;
        }
        let Ok(udp) = UdpSocket::bind((ip(SET), port)).await else { continue };
        let Ok(bap) = TcpListener::bind((ip(SET), port - AH + BAP)).await else { continue };
        break (ah, udp, bap, port);
    };
    let seen = Arc::new(Mutex::new(Vec::<String>::new()));
    for (listener, keep) in [(ah, Some(seen.clone())), (bap, None)] {
        tokio::spawn(async move {
            loop {
                let (mut s, from) = listener.accept().await.unwrap();
                let keep = keep.clone();
                tokio::spawn(async move {
                    if let Some(k) = &keep {
                        k.lock().unwrap().push(from.to_string());
                    }
                    let _ = tokio::io::copy(&mut s, &mut tokio::io::sink()).await;
                    if let Some(k) = &keep {
                        k.lock().unwrap().retain(|a| *a != from.to_string());
                    }
                });
            }
        });
    }
    if answers {
        tokio::spawn(async move {
            let mut buf = [0u8; 4096];
            loop {
                let (n, from) = udp.recv_from(&mut buf).await.unwrap();
                let peers: Vec<String> = serde_json::from_slice(&buf[..n]).unwrap();
                let mine = peers.iter().any(|p| seen.lock().unwrap().contains(p));
                let status = mine.then(|| serde_json::json!({"details": "Dust Palace", "state": "Strike"}));
                let reply = serde_json::json!({ "status": status }).to_string();
                udp.send_to(reply.as_bytes(), from).await.unwrap();
            }
        });
    }
    port - AH
}

/// A way to the relay that can be cut for a while: returns the URL through it and the switch.
async fn wire(url: String) -> (String, tokio::sync::broadcast::Sender<Duration>) {
    let to = url.strip_prefix("ws://").unwrap().split('/').next().unwrap().to_string();
    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let addr = listener.local_addr().unwrap();
    let (cut, _) = tokio::sync::broadcast::channel::<Duration>(1);
    let cuts = cut.clone();
    tokio::spawn(async move {
        let mut off = cuts.subscribe();
        loop {
            let (mut a, _) = tokio::select! {
                biased;
                Ok(long) = off.recv() => { tokio::time::sleep(long).await; continue }
                a = listener.accept() => a.unwrap(),
            };
            let mut b = TcpStream::connect(&to).await.unwrap();
            let mut cut = cuts.subscribe();
            tokio::spawn(async move {
                tokio::select! {
                    _ = tokio::io::copy_bidirectional(&mut a, &mut b) => {}
                    _ = cut.recv() => {}
                }
            });
        }
    });
    (format!("ws://{addr}/relay/v1"), cut)
}

/// A relay server in front of that set; returns its URL.
async fn relay(offset: u16) -> String {
    let dir = temp(&format!("keys-{offset}")); // its own: the tests run at the same time
    let keys = dir.join("keys.json");
    std::fs::write(&keys, format!(r#"{{"keys":[{{"key_sha256":"{}","tester":"alice"}}]}}"#, sha256_hex(KEY))).unwrap();
    let state = Arc::new(ServerState::new(
        KeyStore::open(keys).unwrap(),
        Arc::new(allow()),
        Sets::Static { slot: 1, targets: Targets { lab: ip(SET), loopback: ip(SET), port_offset: offset } },
        ServerLimits::default(),
    ));
    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let addr = listener.local_addr().unwrap();
    tokio::spawn(server::serve(listener, state, std::future::pending::<()>()));
    format!("ws://{addr}/relay/v1")
}

fn allow() -> Allowlist {
    Allowlist { role0: RolePorts { tcp: vec![AH, BAP], udp: vec![] }, role1: RolePorts::default() }
}

/// The real client on `lab`, writing to the returned file.
async fn start(url: String, lab: &str) -> (tokio::task::JoinHandle<client::ClientError>, PathBuf) {
    let file = temp(lab).join("status.json");
    let _ = std::fs::remove_file(&file);
    let cfg = ClientConfig {
        url,
        key: KEY.into(),
        install_id: "i".into(),
        release: "test".into(),
        launcher_version: "0".into(),
        session_name: "orbit".into(),
        busy_retry: Duration::from_secs(2),
        lab_addr: ip(lab),
        loop_addr: ip(lab),
        ports: Arc::new(allow()),
        port_offset: 0,
        low_port_offset: 0,
        move_taken_ports: false,
        loop_ports: None,
        activity: None,
        items_port: None,
        peer_net: client::DEFAULT_PEER_NET,
        direct: false,
        take_over: None,
        ask: None,
        status_file: Some(file.clone()),
    };
    let (tx, mut rx) = tokio::sync::mpsc::unbounded_channel();
    let h = tokio::spawn(client::run(cfg, tx));
    tokio::time::timeout(Duration::from_secs(10), rx.recv()).await.expect("ready").expect("ready");
    (h, file)
}

async fn shows(file: &PathBuf, details: &str) -> serde_json::Value {
    let deadline = tokio::time::Instant::now() + Duration::from_secs(8);
    loop {
        if let Ok(v) = std::fs::read_to_string(file).map(|t| serde_json::from_str::<serde_json::Value>(&t).unwrap_or_default()) {
            if v["details"] == details {
                return v;
            }
        }
        assert!(tokio::time::Instant::now() < deadline, "{details} never arrived");
        tokio::time::sleep(Duration::from_millis(100)).await;
    }
}

#[tokio::test(flavor = "multi_thread")]
async fn the_player_sees_their_own_activity_then_orbit() {
    let (h, file) = start(relay(set(true).await).await, "127.0.0.61").await;
    tokio::time::sleep(Duration::from_secs(3)).await;
    assert!(!file.exists(), "not signed on, in no activity: nothing to say");
    let _bap = TcpStream::connect(("127.0.0.61", BAP)).await.unwrap();
    let ah = TcpStream::connect(("127.0.0.61", AH)).await.unwrap();
    let v = shows(&file, "Dust Palace").await;
    assert!(v["small_image"].as_str().unwrap().ends_with("badge_solo.png"), "{v}");
    drop(ah);
    assert_eq!(shows(&file, "Orbit").await["state"], "In orbit");
    h.abort();
}

#[tokio::test(flavor = "multi_thread")]
async fn a_session_that_goes_on_keeps_what_is_shown_a_lost_one_shows_orbit_and_the_next_answer_restores() {
    let (url, cut) = wire(relay(set(true).await).await).await;
    let (h, file) = start(url, "127.0.0.64").await;
    let _bap = TcpStream::connect(("127.0.0.64", BAP)).await.unwrap();
    let _ah = TcpStream::connect(("127.0.0.64", AH)).await.unwrap();
    shows(&file, "Dust Palace").await;
    cut.send(Duration::ZERO).unwrap();
    for _ in 0..40 {
        tokio::time::sleep(Duration::from_millis(100)).await;
        shows(&file, "Dust Palace").await;
        assert!(!std::fs::read_to_string(&file).unwrap().contains("In orbit"));
    }
    // longer than the server keeps it
    cut.send(d1_relay::ws::HOLD + Duration::from_secs(2)).unwrap();
    tokio::time::sleep(d1_relay::ws::HOLD).await;
    shows(&file, "Orbit").await;
    // the client reconnects by itself; the game connects again
    tokio::time::sleep(Duration::from_secs(3)).await;
    let _ah = TcpStream::connect(("127.0.0.64", AH)).await.unwrap();
    shows(&file, "Dust Palace").await;
    h.abort();
}

#[tokio::test(flavor = "multi_thread")]
async fn a_new_client_of_an_older_set_is_told_nothing_and_plays_on() {
    let (h, file) = start(relay(set(false).await).await, "127.0.0.63").await;
    let _bap = TcpStream::connect(("127.0.0.63", BAP)).await.unwrap();
    let _ah = TcpStream::connect(("127.0.0.63", AH)).await.unwrap();
    tokio::time::sleep(Duration::from_secs(4)).await;
    assert!(!file.exists() && !h.is_finished());
    h.abort();
}

/// A released client says nothing about status in its Hello and ends its session on a frame type it
/// does not know, so it must be sent binary frames of the old types only.
#[tokio::test(flavor = "multi_thread")]
async fn an_older_client_is_never_sent_the_frame() {
    let mut req = relay(set(true).await).await.into_client_request().unwrap();
    req.headers_mut().insert("Sec-WebSocket-Protocol", "d1-relay.v1".parse().unwrap());
    let (mut ws, _) = tokio_tungstenite::connect_async(req).await.unwrap();
    let hello = serde_json::json!({"v": 1, "session": "orbit", "tester_key": KEY, "install_id": "old",
        "launcher_version": "0", "release": "old"});
    ws.send(Message::Text(hello.to_string().into())).await.unwrap();
    let Some(Ok(Message::Text(ack))) = ws.next().await else { panic!("no ack") };
    assert!(ack.contains("\"ok\":true"), "{ack}");
    // signed on: a client that asked would get orbit within this time
    let open = d1_relay::frame::Frame::OpenTcp { id: 1, role: 0, port: BAP };
    ws.send(Message::Binary(open.encode().into())).await.unwrap();
    let until = tokio::time::Instant::now() + Duration::from_secs(5);
    while let Ok(Some(Ok(m))) = tokio::time::timeout_at(until, ws.next()).await {
        if let Message::Binary(b) = m {
            assert_ne!(b[0], d1_relay::frame::T_STATUS);
        }
    }
}

/// The reverse: an older server reads a newer Hello (it ignores what it does not know) and sends
/// no status; a Hello without the field is what a server reads from an older client.
#[test]
fn the_hello_field_is_optional_both_ways() {
    let old = r#"{"v":1,"session":"orbit","tester_key":"k","install_id":"i","launcher_version":"0","release":"r"}"#;
    let mut h: d1_relay::ws::Hello = serde_json::from_str(old).unwrap();
    assert!(!h.status);
    assert!(!serde_json::to_string(&h).unwrap().contains("status"), "unset: the old wire form");
    h.status = true;
    assert!(serde_json::to_string(&h).unwrap().contains(r#""status":true"#));
}
