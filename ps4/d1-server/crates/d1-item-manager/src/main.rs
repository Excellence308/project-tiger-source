//! SPDX-License-Identifier: GPL-2.0-or-later
//!
//! item-manager: the D1 item manager as a native binary — the same page, routes and /D1/Platform
//! API as tools/item_manager/item_manager.py, with the element codec in-process (d1-oracle as a
//! library) instead of a subprocess per item.
//!
//! Flags, as the Python's sys.argv scan: --check (report and exit), --fetch (also download the
//! item names on a --check run), --no-browser, --tim (the browser opens TIM).

use std::path::{Path, PathBuf};
use std::process::Command;
use std::time::Duration;

use d1_item_manager::actions;
use d1_item_manager::paths;
use d1_item_manager::serve;
use d1_item_manager::state::State;

const HOSTED_ENV: [&str; 8] = [
    "D1_STORE_DIR",
    "D1_STORE_CONTROL",
    "D1_PROFILE_PUSH_FILE",
    "D1_ITEM_MANAGER_DATA",
    "D1_ITEM_MANAGER_BIND",
    "D1_ITEM_MANAGER_PORT",
    "D1_ORACLE",
    "D1_EBOOT",
];

fn env(name: &str) -> Option<String> {
    paths::env(name)
}

/// bind_address(): D1_ITEM_MANAGER_BIND, an IPv4 address inside 127.0.0.0/8; unset is 127.0.0.1.
fn bind_address() -> Result<String, String> {
    let Some(raw) = env("D1_ITEM_MANAGER_BIND") else {
        return Ok("127.0.0.1".to_string());
    };
    let addr: std::net::Ipv4Addr = raw
        .parse()
        .map_err(|_| format!("D1_ITEM_MANAGER_BIND {raw:?} is not an IPv4 address"))?;
    if addr.octets()[0] != 127 {
        return Err(format!("D1_ITEM_MANAGER_BIND {raw} is not inside 127.0.0.0/8"));
    }
    Ok(addr.to_string())
}

/// hosted_problem(): one line saying what a hosted start lacks, or None when every required
/// setting is there and valid.
fn hosted_problem(port: i64) -> Option<String> {
    for name in HOSTED_ENV {
        if env(name).map(|v| v.is_empty()).unwrap_or(true) {
            return Some(format!("hosted mode needs {name}"));
        }
    }
    for name in [
        "D1_STORE_DIR",
        "D1_STORE_CONTROL",
        "D1_PROFILE_PUSH_FILE",
        "D1_ITEM_MANAGER_DATA",
        "D1_ORACLE",
        "D1_EBOOT",
    ] {
        let v = env(name).unwrap();
        if !Path::new(&v).is_absolute() {
            return Some(format!("{name} must be an absolute path"));
        }
    }
    for name in ["D1_ORACLE", "D1_EBOOT"] {
        if !Path::new(&env(name).unwrap()).is_file() {
            return Some(format!("{name} is not an existing file"));
        }
    }
    let store = env("D1_STORE_DIR").unwrap();
    if !Path::new(&store).is_dir() {
        return Some("D1_STORE_DIR is not an existing folder".to_string());
    }
    for name in ["D1_STORE_CONTROL", "D1_PROFILE_PUSH_FILE"] {
        let p = PathBuf::from(env(name).unwrap());
        let is_link = std::fs::symlink_metadata(&p)
            .map(|m| m.file_type().is_symlink())
            .unwrap_or(false);
        if p.is_dir() || is_link {
            return Some(format!("{name} must be a file in an existing folder (not a folder or a link)"));
        }
        if let Some(parent) = p.parent() {
            if !parent.is_dir() {
                return Some(format!(
                    "{name} must be a file in an existing folder (not a folder or a link)"
                ));
            }
        }
        // "has a link in its path": the canonical path must equal the absolute one.
        let canon = std::fs::canonicalize(&p).unwrap_or_else(|_| p.clone());
        let abs = std::path::absolute(&p).unwrap_or_else(|_| p.clone());
        if canon != abs {
            return Some(format!("{name} has a link in its path"));
        }
    }
    if env("D1_STORE_CONTROL").unwrap() == env("D1_PROFILE_PUSH_FILE").unwrap() {
        return Some("D1_STORE_CONTROL and D1_PROFILE_PUSH_FILE must be different files".to_string());
    }
    let data = env("D1_ITEM_MANAGER_DATA").unwrap();
    let dp = Path::new(&data);
    if dp.exists() && !dp.is_dir() {
        return Some("D1_ITEM_MANAGER_DATA is not a folder".to_string());
    }
    let port_env = env("D1_ITEM_MANAGER_PORT").unwrap();
    if port_env.is_empty()
        || !port_env.chars().all(|c| c.is_ascii_digit())
        || !(1..=65535).contains(&port)
    {
        return Some("D1_ITEM_MANAGER_PORT is not a port number (1-65535)".to_string());
    }
    if let Err(e) = bind_address() {
        return Some(e);
    }
    None
}

/// data_tree_problem(): a link under the data folder that leads out of it.
fn data_tree_problem(data: &Path) -> Option<String> {
    let root = std::fs::canonicalize(data).unwrap_or_else(|_| data.to_path_buf());
    let mut stack = vec![data.to_path_buf()];
    while let Some(dir) = stack.pop() {
        let Ok(entries) = std::fs::read_dir(&dir) else { continue };
        for e in entries.flatten() {
            let p = e.path();
            let Ok(meta) = std::fs::symlink_metadata(&p) else { continue };
            if meta.file_type().is_symlink() {
                let real = std::fs::canonicalize(&p).unwrap_or_default();
                if real != root && !real.starts_with(&root) {
                    return Some(format!(
                        "the data folder holds a link that leads out of it ({})",
                        e.file_name().to_string_lossy()
                    ));
                }
            } else if meta.is_dir() {
                stack.push(p);
            }
        }
    }
    None
}

/// check_report(): --check, one line each, then the item count.
fn check_report(state: &mut State) {
    let run = state.run_files.get();
    println!("staging folder: {}", state.staging.display());
    println!(
        "run folder: {}",
        run.get("RUN_DIR").cloned().unwrap_or_else(|| "none found".to_string())
    );
    let ctrl = state.control_path();
    let push = state.push_path();
    let ctrl_s = if ctrl.as_os_str().is_empty() { "not set".to_string() } else { ctrl.display().to_string() };
    let push_s = if push.as_os_str().is_empty() { "not set".to_string() } else { push.display().to_string() };
    println!(
        "control file: {ctrl_s}{}",
        if env("D1_STORE_CONTROL").is_some() { " (env)" } else { "" }
    );
    println!(
        "push file: {push_s}{}",
        if env("D1_PROFILE_PUSH_FILE").is_some() { " (env)" } else { "" }
    );
    println!("oracle: in-process d1-oracle");
    let (elf, source) = paths::eboot_choice(&run);
    let status = if paths::is_self(&elf) {
        "SELF (encrypted dump file)".to_string()
    } else if elf.is_file() {
        "ELF".to_string()
    } else {
        "missing".to_string()
    };
    println!("ELF: {} ({source}) status: {status}", elf.display());
    if status.starts_with("SELF") {
        println!("{}", paths::SELF_MESSAGE);
    }
    let named = state.items.values().filter(|i| !i.name.is_empty()).count();
    println!("items: {}, {named} named", state.items.len());
    let gone = actions::names_missing(&state.manifest_dir);
    if gone.is_empty() {
        println!("item names: downloaded in {}", state.manifest_dir.display());
    } else {
        println!(
            "item names: not downloaded ({}) in {}",
            gone.join(", "),
            state.manifest_dir.display()
        );
    }
    let store_dir = state.store_dir();
    let accounts = if store_dir.is_dir() {
        std::fs::read_dir(&store_dir)
            .map(|rd| {
                rd.flatten()
                    .filter(|e| {
                        let n = e.file_name().to_string_lossy().into_owned();
                        n.starts_with("account-") && n.ends_with(".json")
                    })
                    .count()
            })
            .unwrap_or(0)
    } else {
        0
    };
    let suffix = if accounts == 1 { "" } else { "s" };
    println!(
        "player store: {} ({accounts} Guardian file{suffix}){}",
        store_dir.display(),
        if accounts == 0 {
            ": none yet; choose This PC, launch Orbit and sign in once"
        } else {
            ""
        }
    );
    if status == "ELF" {
        match state.guardian() {
            Ok(out) => println!(
                "profile: {} bytes decoded",
                serde_json::to_string(&out).map(|s| s.len()).unwrap_or(0)
            ),
            Err(e) => println!("profile: not read ({e})"),
        }
    }
}

fn open_browser(url: &str) {
    #[cfg(windows)]
    let _ = Command::new("cmd")
        .args(["/c", "start", "", url])
        .stdin(std::process::Stdio::null())
        .stdout(std::process::Stdio::null())
        .stderr(std::process::Stdio::null())
        .spawn();
    #[cfg(not(windows))]
    {
        let _ = Command::new("xdg-open").arg(url).spawn();
    }
}

fn main() {
    tracing_subscriber::fmt()
        .with_env_filter(
            tracing_subscriber::EnvFilter::try_from_default_env()
                .unwrap_or_else(|_| tracing_subscriber::EnvFilter::new("info")),
        )
        .init();

    let args: Vec<String> = std::env::args().collect();
    let has = |f: &str| args.iter().any(|a| a == f);
    let check = has("--check");
    let fetch = has("--fetch");
    let no_browser = has("--no-browser");
    let hosted = env("D1_ITEMS_HOSTED").as_deref() == Some("1");
    // The Python tool's hosted hardening — the W() write limits, the store/link checks and the
    // codec timeout — is not ported yet. Rather than run without it, this build refuses to
    // start hosted; the checks above stay for when it is.
    if hosted {
        eprintln!("D1 item manager: hosted mode is not in this build yet");
        std::process::exit(1);
    }

    // PORT: hosted parses leniently (hosted_problem names a bad one); this PC's int() would
    // traceback on a bad value, so say so and stop.
    let port: i64 = if hosted {
        env("D1_ITEM_MANAGER_PORT")
            .and_then(|v| v.parse().ok())
            .unwrap_or(0)
    } else {
        match env("D1_ITEM_MANAGER_PORT") {
            Some(v) => match v.parse::<i64>() {
                Ok(n) => n,
                Err(_) => {
                    eprintln!("D1 item manager: invalid D1_ITEM_MANAGER_PORT {v:?}");
                    std::process::exit(1);
                }
            },
            None => 8777,
        }
    };

    let mut problem = if hosted { hosted_problem(port) } else { None };
    if problem.is_none() {
        if let Err(e) = bind_address() {
            problem = Some(e);
        }
    }
    if let Some(p) = problem {
        eprintln!("D1 item manager: {p}");
        std::process::exit(1);
    }
    let bind = bind_address().unwrap_or_else(|e| {
        eprintln!("D1 item manager: {e}");
        std::process::exit(1);
    });

    let data = env("D1_ITEM_MANAGER_DATA")
        .map(PathBuf::from)
        .unwrap_or_else(|| paths::local(&["item-manager"]));
    if hosted {
        let _ = std::fs::create_dir_all(&data);
        if let Some(p) = data_tree_problem(&data) {
            eprintln!("D1 item manager: {p}");
            std::process::exit(1);
        }
        // _harden_children() was Python's subprocess hygiene; there are no children to harden.
    }
    let work = data.join("work");
    if let Err(e) = std::fs::create_dir_all(&work) {
        eprintln!("D1 item manager: cannot create {}: {e}", work.display());
        std::process::exit(1);
    }

    let mut state = State::new(hosted, port as u16, bind.clone());
    actions::prepare_codec_env(&state);

    if check {
        // --check stays synchronous: it reports what was found, then exits. Names and
        // descriptions are downloaded once, on the first start (--check only with --fetch).
        if fetch {
            state.ensure_names();
        }
        if let Err(e) = state.reload_items() {
            eprintln!("D1 item manager: {e}");
            std::process::exit(1);
        }
        check_report(&mut state);
        return;
    }

    // The first-start downloads and the catalog build run as the actor's first jobs: the port
    // is bound and listening while they work, and requests queue behind them — the Python tool
    // loads all of this before it binds.
    let (app, rx) = serve::channel();
    app.init_ensure_names();
    app.init_reload();

    // Bind before the actor starts, so a taken port exits the way the Python's serve_forever did.
    // from_std needs a reactor, so the conversion happens inside the runtime below.
    let std_listener = match std::net::TcpListener::bind(format!("{bind}:{port}")) {
        Ok(l) => l,
        Err(e) => {
            eprintln!("D1 item manager: cannot listen on {bind}:{port}: {e}");
            std::process::exit(1);
        }
    };
    if let Err(e) = std_listener.set_nonblocking(true) {
        eprintln!("D1 item manager: cannot listen on {bind}:{port}: {e}");
        std::process::exit(1);
    }

    // No eager warm: it ran guardian() as the actor's first job, so every request - including
    // /api/status - waited for a full profile decode before the page could even load. The first
    // /api/guardian pays that decode itself; the codec cache then serves the rest, as before.
    if !hosted {
        // a saved clan reaches the Guardian once the servers are stopped
        let watcher = app.clone();
        std::thread::spawn(move || loop {
            watcher.watch_clan();
            std::thread::sleep(Duration::from_secs(5));
        });
    }
    println!("D1 item manager: http://127.0.0.1:{port}  (close this window to stop)");
    if !no_browser && !hosted {
        open_browser(&format!("http://127.0.0.1:{port}{}", if has("--tim") { "/tim/" } else { "" }));
    }

    // The State is !Send: axum forwards on a runtime thread; the actor owns it here.
    std::thread::spawn(move || {
        let rt = match tokio::runtime::Builder::new_multi_thread()
            .enable_all()
            .build()
        {
            Ok(rt) => rt,
            Err(e) => {
                eprintln!("D1 item manager: no runtime: {e}");
                std::process::exit(1);
            }
        };
        rt.block_on(async move {
            match tokio::net::TcpListener::from_std(std_listener) {
                Ok(listener) => serve::serve(app, listener).await,
                Err(e) => {
                    eprintln!("D1 item manager: cannot listen on {bind}:{port}: {e}");
                    std::process::exit(1);
                }
            }
        });
    });
    serve::actor(state, rx);
}


