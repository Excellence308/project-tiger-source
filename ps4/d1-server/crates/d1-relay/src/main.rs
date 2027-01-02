// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
use clap::{Parser, Subcommand};
use d1_relay::client::{self, ClientConfig, ClientEvent};
use d1_relay::keys::KeyStore;
use d1_relay::ports::Allowlist;
use d1_relay::server::{self, ServerLimits, ServerState};
use d1_relay::sets::{Manager, SetConfig, Sets};
use d1_relay::takeover::{TakeOver, TakeOverConfig};
use std::net::IpAddr;
use std::path::PathBuf;
use std::sync::Arc;
use std::time::Duration;

#[derive(Parser)]
#[command(name = "d1-relay", about = "Relay the game's local ports to a hosted per-tester server set")]
struct Cli {
    #[command(subcommand)]
    mode: Mode,
}

#[derive(Subcommand)]
enum Mode {
    /// Listen on the game's local ports and relay them to a relay server.
    Client {
        /// wss:// URL of the relay, e.g. wss://host/relay/v1 (ws:// only for 127.0.0.1, localhost or [::1])
        #[arg(long)]
        url: String,
        /// File holding the tester key (or set D1_RELAY_KEY).
        #[arg(long)]
        key_file: Option<PathBuf>,
        #[arg(long)]
        install_id: String,
        #[arg(long)]
        release: String,
        /// orbit, mission1 or tower
        #[arg(long)]
        session: String,
        #[arg(long, default_value = env!("CARGO_PKG_VERSION"))]
        launcher_version: String,
        #[arg(long, default_value = "10.77.0.2")]
        lab_addr: IpAddr,
        #[arg(long, default_value = "127.0.0.1")]
        loop_addr: IpAddr,
        /// JSON allowlist override (tests).
        #[arg(long)]
        ports: Option<PathBuf>,
        /// Added to every local listen port (tests).
        #[arg(long, default_value_t = 0)]
        port_offset: u16,
        /// Added to every role 0 port below 1024 (Linux under Wine/Proton refuses those ports to ordinary programs).
        #[arg(long, default_value_t = 0)]
        low_port_offset: u16,
        /// A port another program holds is opened on a free one and said as `d1-relay: moved P=Q` before `ready`
        /// (the game is told with D1_NET_MOVED_PORTS).
        #[arg(long)]
        move_taken_ports: bool,
        /// Bind only these TCP ports (and no UDP port) on the loopback address. Default: all of them.
        #[arg(long, value_delimiter = ',')]
        loop_ports: Option<Vec<u16>>,
        /// Ask the server for this activity (56578 activity index); only with --session mission1.
        #[arg(long)]
        activity: Option<u16>,
        /// Listen on 127.0.0.1:<port> for the item manager (needs a server that offers it). Default: off.
        #[arg(long, value_parser = clap::value_parser!(u16).range(1..))]
        items_port: Option<u16>,
        /// First two octets of the game-to-game addresses (lab: two games on one PC). Loopback only.
        #[arg(long, hide = true, default_value = "127.78")]
        peer_net: String,
    },
    /// Accept relay sessions and connect them to each tester's server set.
    Server {
        #[arg(long, default_value = "127.0.0.1:7000")]
        listen: std::net::SocketAddr,
        #[arg(long)]
        keys: PathBuf,
        #[arg(long)]
        ports: Option<PathBuf>,
        #[arg(long, default_value_t = 4)]
        max_sets: usize,
        /// Concurrent connections.
        #[arg(long, default_value_t = 64)]
        max_conns: usize,
        #[arg(long, default_value_t = 2)]
        max_sessions_per_tester: usize,
        /// Seconds a session switch waits for the tester's old sessions before "session busy".
        #[arg(long, default_value_t = 15)]
        busy_wait: u64,
        /// An address no slot uses; allowlisted TCP ports must not answer there.
        #[arg(long, default_value = "127.77.255.254")]
        sentinel_addr: IpAddr,
        /// Shell command that starts a tester's server set (env D1R_*).
        #[arg(long)]
        launch_cmd: Option<String>,
        #[arg(long)]
        stop_cmd: Option<String>,
        #[arg(long, default_value = "store")]
        store_root: PathBuf,
        #[arg(long, default_value = "logs")]
        log_root: PathBuf,
        /// Where d1-slot writes the shared sets' seat secrets (D1H_ENV_DIR).
        #[arg(long, default_value = "/run/d1set")]
        seat_dir: PathBuf,
        /// Seconds to wait for D1R_LAB_ADDR:443 after launch.
        #[arg(long, default_value_t = 120)]
        ready_timeout: u64,
        /// Seconds after a tester's last session before their set is stopped.
        #[arg(long, default_value_t = 600)]
        idle_stop: u64,
        /// Lab address per slot; {slot} is replaced by 1..=max-sets.
        #[arg(long, default_value = "127.77.{slot}.2")]
        addr_template: String,
        /// Connect everybody to servers that run already, LAB,LOOP (a player's PC that hosts friends): nothing is started or stopped, and nothing kept.
        #[arg(long, value_delimiter = ',', num_args = 1, conflicts_with_all = ["launch_cmd", "stop_cmd"])]
        set: Option<Vec<IpAddr>>,
        /// Loopback address per slot.
        #[arg(long, default_value = "127.77.{slot}.1")]
        loop_template: String,
        /// Added to the port when connecting to a set (tests).
        #[arg(long, default_value_t = 0)]
        target_port_offset: u16,
        /// Loopback address for the staff admin routes (POST /admin/end); off when unset.
        #[arg(long)]
        admin_listen: Option<std::net::SocketAddr>,
        /// File with the admin bearer token (one line, at least 32 characters); required with
        /// `--admin-listen`, read once at start.
        #[arg(long)]
        admin_token_file: Option<PathBuf>,
        /// Folder (made by the operator) that gets one small file per session start, named by the
        /// session id, saying which log session's folder that session's set writes to.
        #[arg(long)]
        session_map: Option<PathBuf>,
        /// Text file of the activity indexes testers may ask for (one per line, `#` comments);
        /// or set D1R_ACTIVITIES. Read once at start. Without it every activity request is refused.
        #[arg(long)]
        activities: Option<PathBuf>,
        /// Carry the item manager's streams to this port on each tester's own set (loopback address
        /// of their slot); the Ack then advertises it. Default: off.
        #[arg(long, value_parser = clap::value_parser!(u16).range(1..))]
        items_port: Option<u16>,
    },
}

/// The same setting as direct connections. `D1_TAKEOVER_DIR`: where its files are; `D1_TAKEOVER_SERVE`: the program that starts this PC's
/// servers and its arguments, a JSON list. `D1_TAKEOVER_PACE` (milliseconds) and `D1_TAKEOVER_SCORE`: tests.
fn take_over(release: &str) -> anyhow::Result<Option<Arc<TakeOver>>> {
    let var = |k: &str| std::env::var(k).ok().filter(|v| !v.is_empty());
    let (Some("1"), Some(dir)) = (var("D1_DIRECT").as_deref(), var("D1_TAKEOVER_DIR")) else { return Ok(None) };
    let serve = var("D1_TAKEOVER_SERVE").map(|s| serde_json::from_str(&s)).transpose()?.unwrap_or_default();
    let score = var("D1_TAKEOVER_SCORE").and_then(|s| s.parse().ok());
    Ok(Some(TakeOver::new(TakeOverConfig { dir: dir.into(), release: release.into(), serve, pace: pace(), score })?))
}

fn pace() -> Duration {
    Duration::from_millis(std::env::var("D1_TAKEOVER_PACE").ok().and_then(|p| p.parse().ok()).unwrap_or(2000))
}

fn load_ports(p: &Option<PathBuf>) -> anyhow::Result<Allowlist> {
    match p {
        Some(p) => Allowlist::from_file(p),
        None => Ok(Allowlist::standard()),
    }
}

fn main() {
    tracing_subscriber::fmt()
        .with_writer(std::io::stderr)
        .with_env_filter(
            tracing_subscriber::EnvFilter::try_from_default_env()
                .unwrap_or_else(|_| tracing_subscriber::EnvFilter::new("info")),
        )
        .init();
    let cli = Cli::parse();
    let rt = tokio::runtime::Builder::new_multi_thread().enable_all().build().unwrap();
    let code = match rt.block_on(real_main(cli)) {
        Ok(c) => c,
        Err(e) => {
            eprintln!("d1-relay: {e:#}");
            1
        }
    };
    std::process::exit(code);
}

async fn real_main(cli: Cli) -> anyhow::Result<i32> {
    match cli.mode {
        Mode::Client {
            url, key_file, install_id, release, session, launcher_version, lab_addr, loop_addr, ports, port_offset, low_port_offset, move_taken_ports, loop_ports, activity, items_port, peer_net,
        } => {
            if !client::url_allowed(&url) {
                anyhow::bail!("--url: plain ws:// is only for this PC's own address (127.0.0.1, localhost or [::1]); use wss://");
            }
            let allow = load_ports(&ports)?;
            let peer_net = client::parse_peer_net(&peer_net).map_err(anyhow::Error::msg)?;
            let key = match (key_file, std::env::var("D1_RELAY_KEY")) {
                (Some(p), _) => std::fs::read_to_string(p)?,
                (None, Ok(k)) => k,
                (None, Err(_)) => anyhow::bail!("need --key-file or D1_RELAY_KEY"),
            };
            let release_of = release.clone();
            let cfg = ClientConfig {
                url,
                key: key.trim().to_string(),
                install_id,
                release,
                launcher_version,
                session_name: session,
                busy_retry: Duration::from_secs(60),
                lab_addr,
                loop_addr,
                ports: Arc::new(allow),
                port_offset,
                low_port_offset,
                move_taken_ports,
                loop_ports,
                activity,
                items_port,
                peer_net,
                // the launcher's Discord switch off (D1_DISCORD=0) asks for nothing
                status_file: std::env::var_os("D1_DISCORD_STATUS_FILE")
                    .filter(|p| !p.is_empty() && std::env::var("D1_DISCORD").as_deref() != Ok("0"))
                    .map(PathBuf::from),
                // the launcher's setting, which tells the player what it does
                direct: std::env::var("D1_DIRECT").as_deref() == Ok("1"),
                take_over: take_over(&release_of)?,
                // the website's /api/tester/relay, from the launcher; not for an address the player set
                ask: std::env::var("D1_LAUNCHER_RELAY_API").ok().filter(|a| !a.is_empty()).map(|a| client::Ask::new(a, pace() * 90)),
            };
            let (tx, mut rx) = tokio::sync::mpsc::unbounded_channel::<ClientEvent>();
            tokio::spawn(async move {
                while let Some(ev) = rx.recv().await {
                    println!("{}", ev.line());
                }
            });
            tokio::select! {
                e = client::run(cfg, tx) => {
                    // let the event task print anything queued before the exit line
                    tokio::time::sleep(Duration::from_millis(50)).await;
                    if matches!(e.exit_code(), 3 | 4) {
                        println!("{e}");
                    } else {
                        eprintln!("{e}");
                    }
                    Ok(e.exit_code())
                }
                _ = tokio::signal::ctrl_c() => Ok(0),
            }
        }
        Mode::Server {
            listen, keys, ports, max_sets, max_conns, max_sessions_per_tester, busy_wait, sentinel_addr, launch_cmd, stop_cmd, store_root, log_root, seat_dir, ready_timeout,
            idle_stop, addr_template, set, loop_template, target_port_offset, admin_listen, admin_token_file,
            session_map, activities, items_port,
        } => {
            let admin_cfg = match (admin_listen, admin_token_file) {
                (None, None) => None,
                (Some(a), Some(f)) => {
                    server::check_admin_addr(a).map_err(anyhow::Error::msg)?;
                    Some((a, server::read_admin_token(&f).map_err(anyhow::Error::msg)?))
                }
                _ => anyhow::bail!("--admin-listen and --admin-token-file must be given together"),
            };
            for t in [&addr_template, &loop_template] {
                if !t.contains("{slot}") {
                    anyhow::bail!("address template {t:?} must contain {{slot}} so sets cannot share an address");
                }
            }
            let ports = Arc::new(load_ports(&ports)?);
            let sets = if let Some(at) = set {
                let [lab, lp] = at[..] else { anyhow::bail!("--set takes two addresses: LAB,LOOP") };
                if !listen.ip().is_loopback() {
                    anyhow::bail!("--set: --listen must be this PC's own address, what stands before it says who comes in");
                }
                Sets::Static { slot: 1, targets: d1_relay::mux::Targets { lab, loopback: lp, port_offset: target_port_offset } }
            } else {
            if let Err(e) = d1_relay::sets::check_exposure(&ports, sentinel_addr).await {
                anyhow::bail!("{e}");
            }
            Sets::Managed(Manager::new(SetConfig {
                busy_wait: Duration::from_secs(busy_wait),
                exposure: Some((ports.clone(), sentinel_addr)),
                max_sets,
                launch_cmd,
                stop_cmd,
                store_root,
                log_root,
                seat_dir,
                ready_timeout: Duration::from_secs(ready_timeout),
                idle_stop: Duration::from_secs(idle_stop),
                lab_template: addr_template,
                loop_template,
                ready_port: 443,
                target_port_offset,
                host_port: 4110,
                check_interval: Duration::from_secs(15),
                check_gap: Duration::from_secs(3),
                check_failures: 3,
                check_fail_delay: Duration::ZERO,
            })
            .map_err(anyhow::Error::msg)?)
            };
            let mut state = ServerState::new(
                KeyStore::open(keys)?,
                ports,
                sets,
                ServerLimits { max_conns, max_sessions_per_tester, ..ServerLimits::default() },
            );
            if let Some(dir) = session_map {
                if !dir.is_dir() {
                    tracing::warn!("--session-map folder does not exist; session maps will not be written until it does");
                }
                state = state.with_session_map(dir);
            }
            let activities = activities.or_else(|| std::env::var_os("D1R_ACTIVITIES").filter(|v| !v.is_empty()).map(PathBuf::from));
            if let Some(f) = activities {
                state = state.with_activities_file(f).map_err(anyhow::Error::msg)?;
            }
            if let Some(p) = std::env::var_os("D1R_DIRECT_FILE").filter(|v| !v.is_empty()) {
                state = state.with_direct_file(p.into());
            }
            if let Some(p) = std::env::var_os("D1R_TAKEOVER_FILE").filter(|v| !v.is_empty()) {
                state = state.with_takeover_file(p.into());
            }
            if let Some(p) = std::env::var_os("D1R_KEYS_PULL").filter(|v| !v.is_empty()) {
                state = state.with_keys_pull(p.into());
            }
            if let Some(p) = std::env::var_os("D1R_PAUSE_FILE").filter(|v| !v.is_empty()) {
                state = state.with_pause_file(p.into());
            }
            if let Some(port) = items_port {
                tracing::info!(port, "items stream offered");
                state = state.with_items_port(port);
            }
            state.own_names();
            let state = Arc::new(state);
            let listener = tokio::net::TcpListener::bind(listen).await?;
            let admin = match admin_cfg {
                Some((a, token)) => {
                    let l = tokio::net::TcpListener::bind(a).await?;
                    tracing::info!("d1-relay admin listening on {a}");
                    let st = state.clone();
                    Some(tokio::spawn(async move {
                        if let Err(e) = server::serve_admin(l, st, token, std::future::pending()).await {
                            tracing::warn!("admin listener ended: {e}");
                        }
                    }))
                }
                None => None,
            };
            tracing::info!("d1-relay server listening on {listen}");
            server::serve(listener, state, shutdown_signal()).await?;
            if let Some(a) = admin {
                a.abort();
            }
            Ok(0)
        }
    }
}

/// Ctrl-C everywhere, and SIGTERM on unix, so running sets are stopped on the way out.
async fn shutdown_signal() {
    #[cfg(unix)]
    {
        use tokio::signal::unix::{signal, SignalKind};
        match signal(SignalKind::terminate()) {
            Ok(mut term) => {
                tokio::select! {
                    _ = tokio::signal::ctrl_c() => {}
                    _ = term.recv() => {}
                }
            }
            Err(_) => {
                let _ = tokio::signal::ctrl_c().await;
            }
        }
    }
    #[cfg(not(unix))]
    {
        let _ = tokio::signal::ctrl_c().await;
    }
}
