// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! `d1-activity-host check-scripts [--activity N|all] [--jobs N] [--budget SECS] [--worlds a,b] [--strict]`:
//! the deploy canary's gate.
//!
//! A client join is the only place the scripts are compiled today, so a broken script or fixture is
//! invisible until a tester joins. This loads every scripted activity the way a join does, with no
//! client and no socket: [`ScriptConfig::from_env`] reads the same env as `serve` (`D1_AH_SCRIPTS*`,
//! `D1_AH_WORLDS`, `D1_AH_SENSOR_*`, so the world and list resolve identically), then for each
//! activity the bridge's own sidecar command is started and sent the same `hello` the bridge sends
//! (`script_bridge.rs`, `drive`). The sidecar compiles the script folder (`D1_SCRIPTS_DIR_FOR` for
//! the activity, else `D1_SCRIPTS_DIR`) and answers `loaded` with its `compile_errors`: the
//! "scripts loaded (N compile errors)" a join logs. Nothing past `loaded` is run.
//!
//! Output, one line per activity, in activity order whatever `--jobs` is: `ok <activity> <world> <n>
//! scripts`, `FAIL <activity> <world>: <reason>` (a sidecar failure carries its last 5 stderr lines),
//! or `SKIP <activity> <world>: budget spent`; a folder with no script files, or a `loaded` that is only the sidecar's start stub (`stub: true`; `stand_in` is accepted), is a FAIL; a non-fatal sidecar error is a `WARN <activity>: <msg>`
//! line before it. Then `checked N, failed M, skipped K`. Exit 0 only if every selected activity was
//! checked and none failed; 1 on any FAIL or SKIP (an activity not checked is not a pass: the canary
//! rolls back on it), and with `--strict` on any WARN too; 2 bad usage or env, or no activity selected. `n` is the number of script
//! files in the activity's folder (the sidecar's `loaded` reply does not carry a count).
//!
//! `--jobs N` (default 4) runs up to N sidecars at once. `--budget SECS` (default 600) is the
//! wall-clock limit: once spent no new sidecar starts and the rest are skipped, and a sidecar
//! already running gets no longer than what is left of it (nor more than [`LOAD_TIMEOUT`]). `--worlds a,b` checks only activities whose
//! world is listed (the worlds a deploy's diff touched).

use std::collections::{HashMap, VecDeque};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::{mpsc, Arc, Mutex};
use std::time::{Duration, Instant};

use d1_activity_host::script_bridge::{
    host_line, parse_sidecar_line, start_phase_table, HostMsg, LinkEvent, ScriptConfig, ScriptedActivity, SidecarLink,
    SidecarMsg, PROTO, TICK_HZ,
};

/// How long one sidecar may take to answer `hello` (compiling a folder is the slow part).
pub const LOAD_TIMEOUT: Duration = Duration::from_secs(180);

/// Which activities to check.
#[derive(Debug, PartialEq, Eq)]
pub enum Selection {
    All,
    One(u16),
}

impl Selection {
    /// `all`, `*` or an activity index (decimal, or `0x` hex).
    pub fn parse(s: &str) -> Result<Self, String> {
        let s = s.trim();
        if s.eq_ignore_ascii_case("all") || s == "*" {
            return Ok(Self::All);
        }
        let n = match s.strip_prefix("0x") {
            Some(h) => u16::from_str_radix(h, 16),
            None => s.parse::<u16>(),
        };
        n.map(Self::One).map_err(|_| format!("--activity {s:?}: expected an activity index or `all`"))
    }
}

/// What a check found; [`Report::render`] is the text, [`Report::exit_code`] the process status.
#[derive(Debug, Default)]
pub struct Report {
    pub lines: Vec<String>,
    pub checked: usize,
    pub failed: usize,
    pub skipped: usize,
    /// Checked activities with at least one WARN.
    pub warned: usize,
}

impl Report {
    pub fn render(&self) -> String {
        let mut out = self.lines.join("\n");
        if !out.is_empty() {
            out.push('\n');
        }
        out.push_str(&format!("checked {}, failed {}, skipped {}", self.checked, self.failed, self.skipped));
        out
    }

    /// 1 on any FAIL or SKIP, or on any WARN when `strict`; else 0.
    pub fn exit_code(&self, strict: bool) -> i32 {
        i32::from(self.failed > 0 || self.skipped > 0 || (strict && self.warned > 0))
    }

    fn skip(&mut self, a: &ScriptedActivity) {
        self.skipped += 1;
        self.lines.push(format!("SKIP {} {}: budget spent", a.activity, a.world));
    }

    fn add(&mut self, a: &ScriptedActivity, outcome: Outcome) {
        self.checked += 1;
        if !outcome.warns.is_empty() {
            self.warned += 1;
        }
        for w in outcome.warns {
            self.lines.push(format!("WARN {}: {w}", a.activity));
        }
        match outcome.result {
            Ok(n) => self.lines.push(format!("ok {} {} {n} scripts", a.activity, a.world)),
            Err(why) => {
                self.failed += 1;
                let why = why.split_whitespace().collect::<Vec<_>>().join(" ");
                self.lines.push(format!("FAIL {} {}: {why}", a.activity, a.world));
            }
        }
    }
}

/// The script folder for an activity, as the sidecar resolves it (`scriptsDirFromEnv` in
/// `tools/script-host/src/scripts.mjs`): `D1_SCRIPTS_DIR_FOR` is `activity=folder` entries separated
/// by `;`, else `D1_SCRIPTS_DIR`.
pub fn scripts_dir_for(activity: &str, dir_for: Option<&str>, main: Option<&str>) -> Option<PathBuf> {
    for entry in dir_for.unwrap_or("").split(';') {
        if let Some((name, dir)) = entry.split_once('=') {
            if name.trim() == activity && !dir.trim().is_empty() {
                return Some(PathBuf::from(dir.trim()));
            }
        }
    }
    main.map(str::trim).filter(|d| !d.is_empty()).map(PathBuf::from)
}

/// The script files under `dir` (everything but `.md` notes); an error if it is not a folder or has none.
fn count_scripts(dir: &Path) -> Result<usize, String> {
    let meta = std::fs::metadata(dir).map_err(|e| format!("script folder {}: {e}", dir.display()))?;
    if !meta.is_dir() {
        return Err(format!("script folder {} is not a folder", dir.display()));
    }
    let mut n = 0;
    let mut stack = vec![dir.to_path_buf()];
    while let Some(d) = stack.pop() {
        for entry in std::fs::read_dir(&d).map_err(|e| format!("script folder {}: {e}", d.display()))? {
            let path = entry.map_err(|e| format!("script folder {}: {e}", d.display()))?.path();
            if path.is_dir() {
                stack.push(path);
            } else if path.extension().and_then(|x| x.to_str()) != Some("md") {
                n += 1;
            }
        }
    }
    if n == 0 {
        return Err(format!("the script folder {} has no script files", dir.display()));
    }
    Ok(n)
}

/// What one activity's check found: the result, and the non-fatal sidecar errors seen on the way.
#[derive(Debug)]
pub struct Outcome {
    pub result: Result<usize, String>,
    pub warns: Vec<String>,
}

/// The last lines a sidecar wrote to stderr (the thread reading its pipe keeps the newest).
pub type StderrTail = Arc<Mutex<VecDeque<String>>>;

/// How many stderr lines a FAIL carries, and how long each may be.
const TAIL_LINES: usize = 5;
const TAIL_WIDTH: usize = 200;
/// How many stderr lines are kept while the sidecar runs.
const TAIL_KEEP: usize = 20;

/// A started sidecar and the tail of its stderr.
pub struct Launched {
    pub link: Box<dyn SidecarLink>,
    pub stderr: StderrTail,
}

/// Starts a sidecar for an activity. Called from several threads at once.
pub type Launch<'a> = dyn Fn(&ScriptedActivity) -> Result<Launched, String> + Sync + 'a;

/// A sidecar process like `script_bridge::ProcessLink`, except that stderr is kept (the bridge logs
/// it at info and keeps nothing) so a FAIL can say why. The child is killed on drop.
struct TailLink {
    child: std::process::Child,
    stdin: Option<std::process::ChildStdin>,
    from: mpsc::Receiver<LinkEvent>,
}

impl TailLink {
    fn spawn(command: &[String], env: &[(String, String)]) -> Result<Launched, String> {
        use std::io::BufRead;
        use std::process::{Command, Stdio};
        let (program, args) = command.split_first().ok_or("no sidecar command")?;
        let mut child = Command::new(program)
            .args(args)
            .envs(env.iter().map(|(k, v)| (k, v)))
            .stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .spawn()
            .map_err(|e| format!("{program}: {e}"))?;
        let stdin = child.stdin.take().ok_or("sidecar stdin")?;
        let stdout = child.stdout.take().ok_or("sidecar stdout")?;
        let stderr = child.stderr.take().ok_or("sidecar stderr")?;
        let (tx, from) = mpsc::channel();
        let tail: StderrTail = Arc::default();
        std::thread::Builder::new()
            .name("d1-check-sidecar-out".into())
            .spawn(move || {
                for line in std::io::BufReader::new(stdout).lines().map_while(Result::ok) {
                    // A line the bridge could not read is dropped, as the bridge drops it.
                    if let Ok(Some(m)) = parse_sidecar_line(&line) {
                        if tx.send(LinkEvent::Msg(m)).is_err() {
                            return;
                        }
                    }
                }
                let _ = tx.send(LinkEvent::Closed("the sidecar closed its output".into()));
            })
            .map_err(|e| e.to_string())?;
        let keep = tail.clone();
        std::thread::Builder::new()
            .name("d1-check-sidecar-err".into())
            .spawn(move || {
                for line in std::io::BufReader::new(stderr).lines().map_while(Result::ok) {
                    let mut q = keep.lock().unwrap();
                    if q.len() >= TAIL_KEEP {
                        q.pop_front();
                    }
                    q.push_back(line);
                }
            })
            .map_err(|e| e.to_string())?;
        Ok(Launched { link: Box::new(Self { child, stdin: Some(stdin), from }), stderr: tail })
    }
}

impl SidecarLink for TailLink {
    fn send(&mut self, msg: &HostMsg) -> Result<(), String> {
        use std::io::Write;
        let stdin = self.stdin.as_mut().ok_or("the sidecar input is closed")?;
        let line = host_line(msg);
        stdin
            .write_all(line.as_bytes())
            .and_then(|_| stdin.write_all(b"\n"))
            .and_then(|_| stdin.flush())
            .map_err(|e| format!("the sidecar input: {e}"))
    }

    fn poll(&mut self) -> Option<LinkEvent> {
        match self.from.try_recv() {
            Ok(e) => Some(e),
            Err(mpsc::TryRecvError::Empty) => match self.child.try_wait() {
                Ok(Some(status)) => Some(LinkEvent::Closed(format!("the sidecar exited ({status})"))),
                _ => None,
            },
            Err(mpsc::TryRecvError::Disconnected) => Some(LinkEvent::Closed("the sidecar output thread is gone".into())),
        }
    }
}

impl Drop for TailLink {
    fn drop(&mut self) {
        self.stdin = None;
        let _ = self.child.kill();
        let _ = self.child.wait();
    }
}

/// The sidecar's environment for an activity. KEEP IN STEP with the launcher in
/// `ScriptBridge::new` (`script_bridge.rs`, the `Launcher` closure): `D1_SCRIPT_ACTIVITY`, then the
/// assist knob's env, then `D1_SCRIPT_BUNDLES`. The bridge builds that env inside a private closure,
/// so it cannot be called from here and a test cannot compare the two.
pub fn launch_env(a: &ScriptedActivity, assist_env: &[(String, String)]) -> Vec<(String, String)> {
    let mut env = vec![("D1_SCRIPT_ACTIVITY".to_string(), a.activity.clone())];
    env.extend(assist_env.iter().cloned());
    if let Some(p) = &a.bundles_path {
        env.push(("D1_SCRIPT_BUNDLES".to_string(), p.clone()));
    }
    env
}

/// What a check reads besides the activity.
#[derive(Clone, Copy)]
pub struct Params<'a> {
    /// `D1_SCRIPTS_DIR_FOR`.
    pub dir_for: Option<&'a str>,
    /// `D1_SCRIPTS_DIR`.
    pub main: Option<&'a str>,
    pub incidents_path: Option<&'a str>,
    /// `D1_AH_SCRIPTS_START_PHASE` as the bridge reads it ([`start_phase_table`]): the `phase_index`
    /// of the hello for an activity the table names.
    pub start_phase: &'a HashMap<u16, u32>,
    /// How long one sidecar may take to answer `hello`.
    pub timeout: Duration,
}

/// The last [`TAIL_LINES`] stderr lines, each trimmed and cut to [`TAIL_WIDTH`] characters.
fn tail_text(tail: &StderrTail) -> Option<String> {
    let q = tail.lock().unwrap();
    let lines: Vec<String> =
        q.iter().map(|l| l.trim()).filter(|l| !l.is_empty()).map(|l| l.chars().take(TAIL_WIDTH).collect::<String>()).collect();
    let from = lines.len().saturating_sub(TAIL_LINES);
    (lines.len() > from).then(|| lines[from..].join(" / "))
}

/// Load one activity's scripts: the folder must exist, the sidecar must start and answer `hello`
/// with `loaded` and no compile errors. `Ok` carries the number of script files.
pub fn check_activity(a: &ScriptedActivity, p: &Params, launch: &Launch) -> Outcome {
    let mut warns = Vec::new();
    let result = check_inner(a, p, launch, &mut warns);
    Outcome { result, warns }
}

fn check_inner(a: &ScriptedActivity, p: &Params, launch: &Launch, warns: &mut Vec<String>) -> Result<usize, String> {
    if a.rows.is_empty() {
        return Err("the world's list has no rows".into());
    }
    let dir = scripts_dir_for(&a.activity, p.dir_for, p.main)
        .ok_or("no script folder: D1_SCRIPTS_DIR_FOR does not name it and D1_SCRIPTS_DIR is unset")?;
    let files = count_scripts(&dir)?;
    let Launched { mut link, stderr } = launch(a).map_err(|e| format!("the sidecar did not start: {e}"))?;
    // The same hello the bridge sends at a join (`ScriptBridge::drive`), start phase included.
    let hello = HostMsg::Hello {
        proto: PROTO,
        build: "56578".into(),
        activity: a.activity.clone(),
        bundles_path: a.bundles_path.clone(),
        incidents_path: p.incidents_path.map(String::from),
        tick_hz: TICK_HZ,
        phase_index: p.start_phase.get(&a.index).copied(),
        end_kind: Some(match a.end {
            d1_activity_host::row_encoders::EndKind::Gameplay => "gameplay",
            d1_activity_host::row_encoders::EndKind::Cinematic => "cinematic",
        }.into()),
    };
    let started = Instant::now();
    let result = match link.send(&hello) {
        Err(e) => Err(format!("hello: {e}")),
        Ok(()) => loop {
            match link.poll() {
                Some(LinkEvent::Msg(SidecarMsg::Loaded { stub: true, .. })) => {
                    break Err("the sidecar loaded only its start stub (no scripts ran)".into());
                }
                Some(LinkEvent::Msg(SidecarMsg::Loaded { compile_errors, .. })) => {
                    if compile_errors.is_empty() {
                        break Ok(());
                    }
                    let shown: Vec<String> = compile_errors
                        .iter()
                        .take(3)
                        .map(|e| e.as_str().map(String::from).unwrap_or_else(|| e.to_string()))
                        .map(|s| s.chars().take(240).collect())
                        .collect();
                    break Err(format!("{} compile errors: {}", compile_errors.len(), shown.join(" | ")));
                }
                Some(LinkEvent::Msg(SidecarMsg::Error { text, fatal: true })) => break Err(format!("the sidecar refused: {text}")),
                Some(LinkEvent::Msg(SidecarMsg::Error { text, fatal: false })) => {
                    warns.push(text.split_whitespace().collect::<Vec<_>>().join(" "));
                }
                Some(LinkEvent::Closed(why)) => break Err(format!("the sidecar stopped before `loaded`: {why}")),
                Some(LinkEvent::Msg(_)) => {}
                None if started.elapsed() >= p.timeout => {
                    break Err(format!("the sidecar gave no `loaded` in {} s", p.timeout.as_secs()))
                }
                None => std::thread::sleep(Duration::from_millis(10)),
            }
        },
    };
    let result = result.map_err(|why| {
        // The stderr reader may trail the exit by a moment.
        std::thread::sleep(Duration::from_millis(50));
        match tail_text(&stderr) {
            Some(t) => format!("{why} | sidecar stderr: {t}"),
            None => why,
        }
    });
    let _ = link.send(&HostMsg::End);
    result.map(|()| files)
}

/// Keep the activities whose world is in `worlds`; an empty list keeps all.
pub fn filter_worlds<'a>(activities: Vec<&'a ScriptedActivity>, worlds: &[String]) -> Vec<&'a ScriptedActivity> {
    if worlds.is_empty() {
        return activities;
    }
    activities.into_iter().filter(|a| worlds.iter().any(|w| *w == a.world)).collect()
}

/// Check `activities` with up to `jobs` sidecars at once. Lines come out in `activities` order.
/// Once `budget` is spent no further sidecar is started; those not checked are skipped. A sidecar
/// gets no longer than what is left of `budget` (nor more than `p.timeout`).
pub fn check_all(activities: &[&ScriptedActivity], p: &Params, launch: &Launch, jobs: usize, budget: Duration) -> Report {
    let started = Instant::now();
    let next = AtomicUsize::new(0);
    let slots: Vec<Mutex<Option<Outcome>>> = activities.iter().map(|_| Mutex::new(None)).collect();
    std::thread::scope(|scope| {
        for _ in 0..jobs.clamp(1, activities.len().max(1)) {
            scope.spawn(|| loop {
                let i = next.fetch_add(1, Ordering::SeqCst);
                if i >= activities.len() || started.elapsed() >= budget {
                    return;
                }
                let left = budget.saturating_sub(started.elapsed());
                let pi = Params { timeout: p.timeout.min(left), ..*p };
                *slots[i].lock().unwrap() = Some(check_activity(activities[i], &pi, launch));
            });
        }
    });
    let mut report = Report::default();
    for (a, slot) in activities.iter().zip(slots) {
        match slot.into_inner().unwrap() {
            Some(outcome) => report.add(a, outcome),
            None => report.skip(a),
        }
    }
    report
}

/// The base sensor params from the same `D1_AH_SENSOR_*` knobs `serve` reads (a list's `@phase`
/// and lifetime row are built from them). Unset phase is 0 here: `serve` builds no script config
/// without `D1_AH_SENSOR_PHASE`, the check does not need the wire phase.
fn base_from_env() -> d1_oracle::sensor::SensorPhaseUpdate {
    let num = |k: &str| {
        std::env::var(k).ok().and_then(|s| {
            let s = s.trim();
            match s.strip_prefix("0x") {
                Some(h) => u32::from_str_radix(h, 16).ok(),
                None => s.parse::<u32>().ok(),
            }
        })
    };
    d1_oracle::sensor::SensorPhaseUpdate {
        gen: num("D1_AH_SENSOR_GEN").unwrap_or(0) as u8,
        // The same defaults `serve` uses (main.rs) when these knobs are unset.
        name_hash: num("D1_AH_SENSOR_NAME_HASH").unwrap_or(0xC2DA_CAF7),
        name_i8: num("D1_AH_SENSOR_NAME_I8").unwrap_or(0x10) as u8,
        name_sub: std::env::var("D1_AH_SENSOR_NAME_SUB").ok().and_then(|s| s.trim().parse().ok()).unwrap_or(3),
        phase: std::env::var("D1_AH_SENSOR_PHASE").ok().and_then(|s| s.trim().parse().ok()).unwrap_or(0),
        tail: match (num("D1_AH_SENSOR_TAIL_ID"), num("D1_AH_SENSOR_TAIL_HASH")) {
            (Some(id), Some(h)) => Some((id, h)),
            _ => None,
        },
        clients: Vec::new(),
        authority: None,
    }
}

/// The command line of `check-scripts`.
#[derive(Debug, Clone)]
pub struct Options {
    /// An activity index, or `all` (default).
    pub activity: Option<String>,
    /// Sidecars at once.
    pub jobs: usize,
    /// Wall-clock limit for launching, in seconds.
    pub budget: u64,
    /// Only activities whose world is listed (empty: all).
    pub worlds: Vec<String>,
    /// A skip exits 1.
    pub strict: bool,
}

/// The subcommand: returns the exit code (the report goes to stdout, usage problems to stderr).
pub fn main(opts: &Options) -> i32 {
    // Log to stderr so stdout is only the report.
    let _ = tracing_subscriber::fmt().with_env_filter("warn").with_writer(std::io::stderr).try_init();
    let selection = match Selection::parse(opts.activity.as_deref().unwrap_or("all")) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("check-scripts: {e}");
            return 2;
        }
    };
    let config = match ScriptConfig::from_env(&base_from_env()) {
        Ok(Some(c)) => c,
        Ok(None) => {
            eprintln!("check-scripts: D1_AH_SCRIPTS=1 is not set (the session env is needed: no scripts are configured)");
            return 2;
        }
        // A knob the env must have (the sidecar command, the activity table) is usage; a file the
        // table names that is missing or unreadable is a FAIL.
        Err(e) if e.starts_with("D1_AH_SCRIPTS=1 needs ") => {
            eprintln!("check-scripts: {e}");
            return 2;
        }
        Err(e) => {
            let report = Report {
                lines: vec![format!("FAIL config: {}", e.split_whitespace().collect::<Vec<_>>().join(" "))],
                failed: 1,
                ..Report::default()
            };
            println!("{}", report.render());
            return report.exit_code(opts.strict);
        }
    };
    let mut indexes: Vec<u16> = config.activities.keys().copied().collect();
    indexes.sort_unstable();
    if let Selection::One(n) = selection {
        if !indexes.contains(&n) {
            eprintln!("check-scripts: no activity {n} in D1_AH_SCRIPTS_ACTIVITIES");
            return 2;
        }
        indexes = vec![n];
    }
    if indexes.is_empty() {
        eprintln!("check-scripts: D1_AH_SCRIPTS_ACTIVITIES names no activity");
        return 2;
    }
    let activities: Vec<&ScriptedActivity> = indexes.iter().map(|i| &config.activities[i]).collect();
    let activities = filter_worlds(activities, &opts.worlds);
    if activities.is_empty() {
        // Nothing checked is not a pass: a misspelt world would otherwise let any deploy through.
        eprintln!("check-scripts: no scripted activity is in the worlds {:?}", opts.worlds);
        return 2;
    }
    let command = config.sidecar.clone();
    let assist_env = config.assist.as_ref().map(d1_activity_host::script_bridge::AssistKnob::sidecar_env).unwrap_or_default();
    let launch = move |a: &ScriptedActivity| TailLink::spawn(&command, &launch_env(a, &assist_env));
    let dir_for = std::env::var("D1_SCRIPTS_DIR_FOR").ok();
    let main_dir = std::env::var("D1_SCRIPTS_DIR").ok();
    let start_phase = start_phase_table();
    let params = Params {
        dir_for: dir_for.as_deref(),
        main: main_dir.as_deref(),
        incidents_path: config.incidents_path.as_deref(),
        start_phase: &start_phase,
        timeout: LOAD_TIMEOUT,
    };
    let report = check_all(&activities, &params, &launch, opts.jobs, Duration::from_secs(opts.budget));
    println!("{}", report.render());
    report.exit_code(opts.strict)
}

#[cfg(test)]
mod tests {
    use super::*;

    // Synthetic fixtures in the shape of a world's list and a D1_AH_WORLDS line (not observed values).
    const GROUP: u32 = 0x4786_c0e0;
    const LIST: &str = "@authority 13\n@phase 0\n0x2fe7dbe6 0x6 0 1 0\n0x2fe7dbe6 0x6 1 1 0\n0x4786c0e0 0xf 0 1 0\n";
    const LINE: &str = "165 cine_reveal 0x4786c0e0 list.txt hash=0x0BBD0E26 kind=cinematic regions=0:25,1:26";

    fn activity() -> ScriptedActivity {
        let base = d1_oracle::sensor::SensorPhaseUpdate {
            gen: 0,
            name_hash: GROUP,
            name_i8: 0x10,
            name_sub: 3,
            phase: 0,
            tail: None,
            clients: Vec::new(),
            authority: None,
        };
        ScriptedActivity::parse(LINE, &base, &|_| Ok(LIST.to_string())).unwrap()
    }

    /// `n` activities `act0..`, indexes 100.., all in one world.
    fn activities(n: usize) -> Vec<ScriptedActivity> {
        (0..n)
            .map(|i| {
                let mut a = activity();
                a.index = 100 + i as u16;
                a.activity = format!("act{i}");
                a
            })
            .collect()
    }

    /// A sidecar double: the reply to `hello` is whatever the test scripted.
    struct Fake {
        replies: Vec<LinkEvent>,
        sent: Arc<Mutex<Vec<HostMsg>>>,
        out: VecDeque<LinkEvent>,
    }

    impl SidecarLink for Fake {
        fn send(&mut self, msg: &HostMsg) -> Result<(), String> {
            self.sent.lock().unwrap().push(msg.clone());
            if matches!(msg, HostMsg::Hello { .. }) {
                self.out.extend(self.replies.drain(..));
            }
            Ok(())
        }
        fn poll(&mut self) -> Option<LinkEvent> {
            self.out.pop_front()
        }
    }

    fn loaded(errors: Vec<serde_json::Value>) -> LinkEvent {
        LinkEvent::Msg(SidecarMsg::Loaded { stand_in: false, stub: false, drives_lifetime: true, compile_errors: errors })
    }

    fn launched(replies: Vec<LinkEvent>, stderr: &[&str], sent: &Arc<Mutex<Vec<HostMsg>>>) -> Launched {
        Launched {
            link: Box::new(Fake { replies, sent: sent.clone(), out: VecDeque::new() }),
            stderr: Arc::new(Mutex::new(stderr.iter().map(|s| s.to_string()).collect())),
        }
    }

    /// A folder with two scripts and a note, removed on drop.
    struct Scripts(PathBuf);

    impl Scripts {
        fn new(tag: &str) -> Self {
            let dir = std::env::temp_dir().join(format!("d1-check-scripts-{}-{tag}", std::process::id()));
            let _ = std::fs::remove_dir_all(&dir);
            std::fs::create_dir_all(dir.join("es/x")).unwrap();
            std::fs::write(dir.join("es/x/a.esp"), "synthetic").unwrap();
            std::fs::write(dir.join("es/b.es"), "synthetic").unwrap();
            std::fs::write(dir.join("README.md"), "note").unwrap();
            Self(dir)
        }
        fn path(&self) -> String {
            self.0.display().to_string()
        }
    }

    impl Drop for Scripts {
        fn drop(&mut self) {
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }

    fn params<'a>(main: Option<&'a str>, dir_for: Option<&'a str>, start_phase: &'a HashMap<u16, u32>, timeout: Duration) -> Params<'a> {
        Params { dir_for, main, incidents_path: Some("incidents.tsv"), start_phase, timeout }
    }

    const LONG: Duration = Duration::from_secs(600);

    /// One activity, one scripted reply (and stderr), the hellos and messages the sidecar saw.
    fn run_phase(
        reply: LinkEvent,
        stderr: &[&str],
        main: Option<&str>,
        dir_for: Option<&str>,
        start_phase: &HashMap<u16, u32>,
    ) -> (Report, Vec<HostMsg>) {
        let sent = Arc::new(Mutex::new(Vec::new()));
        let reply = Mutex::new(Some(reply));
        let launch = |_: &ScriptedActivity| -> Result<Launched, String> { Ok(launched(reply.lock().unwrap().take().into_iter().collect(), stderr, &sent)) };
        let a = activity();
        let p = params(main, dir_for, start_phase, Duration::from_millis(50));
        let report = check_all(&[&a], &p, &launch, 1, LONG);
        let sent = sent.lock().unwrap().clone();
        (report, sent)
    }

    fn run(reply: LinkEvent, main: Option<&str>, dir_for: Option<&str>) -> (Report, Vec<HostMsg>) {
        run_phase(reply, &[], main, dir_for, &HashMap::new())
    }

    #[test]
    fn a_good_set_is_ok() {
        let dir = Scripts::new("good");
        let (report, sent) = run(loaded(Vec::new()), Some(dir.path().as_str()), None);
        assert_eq!(report.lines, vec!["ok cine_reveal cine_reveal 2 scripts".to_string()]);
        assert_eq!(report.render().lines().last(), Some("checked 1, failed 0, skipped 0"));
        assert_eq!(report.exit_code(false), 0);
        assert_eq!(report.exit_code(true), 0);
        // The same hello a join sends (no start phase here), then the sidecar is told to end.
        assert!(matches!(&sent[0], HostMsg::Hello { proto: 1, activity, tick_hz: 10, phase_index: None, .. } if activity == "cine_reveal"));
        assert_eq!(sent.last(), Some(&HostMsg::End));
    }

    #[test]
    fn the_hello_carries_the_start_phase_of_the_table() {
        let dir = Scripts::new("phase");
        let a = activity();
        // The table names this activity: its phase goes in the hello, as `drive` sends it.
        let table = HashMap::from([(a.index, 5u32), (a.index + 1, 9)]);
        let (report, sent) = run_phase(loaded(Vec::new()), &[], Some(dir.path().as_str()), None, &table);
        assert_eq!(report.exit_code(false), 0, "{:?}", report.lines);
        assert!(matches!(&sent[0], HostMsg::Hello { phase_index: Some(5), .. }), "{:?}", sent[0]);
        // A table that names only another activity leaves it unset.
        let other = HashMap::from([(a.index + 1, 9u32)]);
        let (_, sent) = run_phase(loaded(Vec::new()), &[], Some(dir.path().as_str()), None, &other);
        assert!(matches!(&sent[0], HostMsg::Hello { phase_index: None, .. }), "{:?}", sent[0]);
    }

    #[test]
    fn a_broken_script_fails_with_exit_1() {
        let dir = Scripts::new("broken");
        let err = serde_json::json!({"path": "es/x/a.esp", "error": "unexpected symbol near '}'"});
        let (report, _) = run(loaded(vec![err]), Some(dir.path().as_str()), None);
        assert_eq!(report.failed, 1);
        assert_eq!(report.exit_code(false), 1);
        assert!(report.lines[0].starts_with("FAIL cine_reveal cine_reveal: 1 compile errors: "), "{:?}", report.lines);
        assert!(report.lines[0].contains("unexpected symbol"));
        assert_eq!(report.render().lines().last(), Some("checked 1, failed 1, skipped 0"));
    }

    #[test]
    fn a_missing_script_folder_fails() {
        let (report, sent) = run(loaded(Vec::new()), Some("this-folder-does-not-exist"), None);
        assert_eq!(report.exit_code(false), 1);
        assert!(report.lines[0].starts_with("FAIL cine_reveal cine_reveal: script folder "), "{:?}", report.lines);
        assert!(sent.is_empty(), "no sidecar is started for a missing folder");
        let (report, _) = run(loaded(Vec::new()), None, None);
        assert!(report.lines[0].contains("no script folder"), "{:?}", report.lines);
    }

    #[test]
    fn a_folder_without_script_files_fails_before_the_sidecar_starts() {
        let dir = Scripts::new("empty");
        std::fs::remove_dir_all(dir.0.join("es")).unwrap(); // only README.md (a note) is left
        let (report, sent) = run(loaded(Vec::new()), Some(dir.path().as_str()), None);
        assert_eq!(report.exit_code(false), 1);
        assert_eq!(
            report.lines[0],
            format!("FAIL cine_reveal cine_reveal: the script folder {} has no script files", dir.path()),
        );
        assert!(sent.is_empty(), "no sidecar is started for an empty folder");
    }

    #[test]
    fn a_start_stub_fails_and_a_stand_in_is_ok() {
        let dir = Scripts::new("stub");
        let stub = LinkEvent::Msg(SidecarMsg::Loaded { stand_in: false, stub: true, drives_lifetime: true, compile_errors: Vec::new() });
        let (report, _) = run(stub, Some(dir.path().as_str()), None);
        assert_eq!(report.exit_code(false), 1);
        assert_eq!(report.lines[0], "FAIL cine_reveal cine_reveal: the sidecar loaded only its start stub (no scripts ran)");
        let stand_in = LinkEvent::Msg(SidecarMsg::Loaded { stand_in: true, stub: false, drives_lifetime: true, compile_errors: Vec::new() });
        let (report, _) = run(stand_in, Some(dir.path().as_str()), None);
        assert_eq!(report.exit_code(false), 0, "{:?}", report.lines);
    }

    #[test]
    fn the_per_activity_folder_wins() {
        let dir = Scripts::new("for");
        let for_env = format!("other=elsewhere; cine_reveal = {}", dir.path());
        let (report, _) = run(loaded(Vec::new()), Some("this-folder-does-not-exist"), Some(for_env.as_str()));
        assert_eq!(report.exit_code(false), 0, "{:?}", report.lines);
        assert_eq!(scripts_dir_for("cine_reveal", Some(for_env.as_str()), Some("main")), Some(PathBuf::from(dir.path())));
        assert_eq!(scripts_dir_for("x", Some(for_env.as_str()), Some("main")), Some(PathBuf::from("main")));
        assert_eq!(scripts_dir_for("x", Some(""), Some(" ")), None);
    }

    #[test]
    fn a_refusing_or_dead_sidecar_fails() {
        let dir = Scripts::new("dead");
        let refused = LinkEvent::Msg(SidecarMsg::Error { text: "no script folder".into(), fatal: true });
        let (report, _) = run(refused, Some(dir.path().as_str()), None);
        assert!(report.lines[0].contains("the sidecar refused: no script folder"), "{:?}", report.lines);
        let (report, _) = run(LinkEvent::Closed("exited (1)".into()), Some(dir.path().as_str()), None);
        assert!(report.lines[0].contains("stopped before `loaded`"), "{:?}", report.lines);
        // Silence is a failure too, after the timeout.
        let sent = Arc::new(Mutex::new(Vec::new()));
        let launch = |_: &ScriptedActivity| -> Result<Launched, String> { Ok(launched(Vec::new(), &[], &sent)) };
        let a = activity();
        let table = HashMap::new();
        let dir_path = dir.path();
        let p = params(Some(dir_path.as_str()), None, &table, Duration::from_millis(30));
        let report = check_all(&[&a], &p, &launch, 1, LONG);
        assert!(report.lines[0].contains("gave no `loaded`"), "{:?}", report.lines);
    }

    #[test]
    fn a_fail_carries_the_last_five_stderr_lines_trimmed() {
        let dir = Scripts::new("stderr");
        let long = format!("  {}  ", "x".repeat(300));
        let stderr = ["one", "two", "  three  ", "", "four", long.as_str(), "five", "six"];
        let (report, _) = run_phase(LinkEvent::Closed("exited (1)".into()), &stderr, Some(dir.path().as_str()), None, &HashMap::new());
        let line = &report.lines[0];
        assert!(line.starts_with("FAIL cine_reveal cine_reveal: the sidecar stopped before `loaded`: exited (1) | sidecar stderr: "), "{line}");
        // Five lines (blank ones do not count): three, four, the long one cut to 200, five, six.
        let tail = line.split("sidecar stderr: ").nth(1).unwrap();
        let parts: Vec<&str> = tail.split(" / ").collect();
        assert_eq!(parts.len(), 5, "{tail}");
        assert_eq!(parts[0], "three");
        assert_eq!(parts[2], "x".repeat(200));
        assert_eq!(parts[4], "six");
        assert!(!tail.contains("two"), "{tail}");
        // No stderr: the reason is as before.
        let (report, _) = run(LinkEvent::Closed("exited (1)".into()), Some(dir.path().as_str()), None);
        assert!(!report.lines[0].contains("sidecar stderr"), "{:?}", report.lines);
    }

    #[test]
    fn a_non_fatal_sidecar_error_is_a_warn_and_fails_only_strict() {
        let dir = Scripts::new("warn");
        let sent = Arc::new(Mutex::new(Vec::new()));
        let replies = vec![LinkEvent::Msg(SidecarMsg::Error { text: "a  slow\nscript".into(), fatal: false }), loaded(Vec::new())];
        let replies = Mutex::new(Some(replies));
        let launch = |_: &ScriptedActivity| -> Result<Launched, String> { Ok(launched(replies.lock().unwrap().take().unwrap(), &[], &sent)) };
        let a = activity();
        let table = HashMap::new();
        let dir_path = dir.path();
        let p = params(Some(dir_path.as_str()), None, &table, Duration::from_millis(50));
        let report = check_all(&[&a], &p, &launch, 1, LONG);
        assert_eq!(report.lines, vec!["WARN cine_reveal: a slow script".to_string(), "ok cine_reveal cine_reveal 2 scripts".to_string()]);
        assert_eq!(report.exit_code(false), 0);
        assert_eq!(report.exit_code(true), 1, "--strict fails on a WARN");
        assert_eq!((report.checked, report.warned), (1, 1));
    }

    #[test]
    fn a_list_without_rows_fails() {
        let mut a = activity();
        a.rows.clear();
        let launch = |_: &ScriptedActivity| -> Result<Launched, String> { Err("must not start".into()) };
        let table = HashMap::new();
        let p = params(Some("x"), Some(""), &table, Duration::from_millis(10));
        let report = check_all(&[&a], &p, &launch, 1, LONG);
        assert!(report.lines[0].contains("has no rows"), "{:?}", report.lines);
    }

    #[test]
    fn the_selection_is_an_index_or_all() {
        assert_eq!(Selection::parse("all"), Ok(Selection::All));
        assert_eq!(Selection::parse("*"), Ok(Selection::All));
        assert_eq!(Selection::parse("165"), Ok(Selection::One(165)));
        assert_eq!(Selection::parse("0xA5"), Ok(Selection::One(165)));
        assert!(Selection::parse("cine_reveal").is_err());
        assert!(Selection::parse("70000").is_err());
    }

    #[test]
    fn jobs_run_at_once_and_the_output_stays_in_activity_order() {
        let dir = Scripts::new("jobs");
        let acts = activities(8);
        let refs: Vec<&ScriptedActivity> = acts.iter().collect();
        let sent = Arc::new(Mutex::new(Vec::new()));
        let (now, most) = (AtomicUsize::new(0), AtomicUsize::new(0));
        // The earlier the activity, the longer its sidecar takes, so they finish in reverse.
        let launch = |a: &ScriptedActivity| -> Result<Launched, String> {
            let n = now.fetch_add(1, Ordering::SeqCst) + 1;
            most.fetch_max(n, Ordering::SeqCst);
            let i = a.index as u64 - 100;
            std::thread::sleep(Duration::from_millis((8 - i) * 15));
            now.fetch_sub(1, Ordering::SeqCst);
            Ok(launched(vec![loaded(Vec::new())], &[], &sent))
        };
        let table = HashMap::new();
        let dir_path = dir.path();
        let p = params(Some(dir_path.as_str()), None, &table, Duration::from_millis(200));
        let report = check_all(&refs, &p, &launch, 4, LONG);
        let want: Vec<String> = (0..8).map(|i| format!("ok act{i} cine_reveal 2 scripts")).collect();
        assert_eq!(report.lines, want);
        assert!(most.load(Ordering::SeqCst) > 1, "the sidecars ran one at a time");
        assert!(most.load(Ordering::SeqCst) <= 4, "more than --jobs at once");
        assert_eq!(report.render().lines().last(), Some("checked 8, failed 0, skipped 0"));
    }

    #[test]
    fn a_spent_budget_skips_the_rest_and_a_skip_fails() {
        let dir = Scripts::new("budget");
        let acts = activities(3);
        let refs: Vec<&ScriptedActivity> = acts.iter().collect();
        let sent = Arc::new(Mutex::new(Vec::new()));
        let table = HashMap::new();
        let dir_path = dir.path();
        let p = params(Some(dir_path.as_str()), None, &table, Duration::from_millis(200));
        // Nothing starts with no budget.
        let launch = |_: &ScriptedActivity| -> Result<Launched, String> { Ok(launched(vec![loaded(Vec::new())], &[], &sent)) };
        let report = check_all(&refs, &p, &launch, 2, Duration::ZERO);
        assert_eq!(
            report.lines,
            vec![
                "SKIP act0 cine_reveal: budget spent".to_string(),
                "SKIP act1 cine_reveal: budget spent".to_string(),
                "SKIP act2 cine_reveal: budget spent".to_string(),
            ]
        );
        assert_eq!(report.render().lines().last(), Some("checked 0, failed 0, skipped 3"));
        assert_eq!((report.exit_code(false), report.exit_code(true)), (1, 1), "an activity not checked is not a pass");
        assert!(sent.lock().unwrap().is_empty());
        // One slow sidecar spends the budget: it is checked, the other two are skipped.
        let slow = |_: &ScriptedActivity| -> Result<Launched, String> {
            std::thread::sleep(Duration::from_millis(80));
            Ok(launched(vec![loaded(Vec::new())], &[], &sent))
        };
        let report = check_all(&refs, &p, &slow, 1, Duration::from_millis(40));
        assert_eq!(report.lines[0], "ok act0 cine_reveal 2 scripts");
        assert_eq!(report.lines[1], "SKIP act1 cine_reveal: budget spent");
        assert_eq!(report.render().lines().last(), Some("checked 1, failed 0, skipped 2"));
        assert_eq!((report.exit_code(false), report.exit_code(true)), (1, 1));
        // A FAIL fails with or without --strict.
        let report = Report { checked: 1, failed: 1, ..Report::default() };
        assert_eq!((report.exit_code(false), report.exit_code(true)), (1, 1));
    }

    #[test]
    fn a_silent_sidecar_gets_no_more_than_the_budget() {
        let dir = Scripts::new("budget-cap");
        let sent = Arc::new(Mutex::new(Vec::new()));
        let launch = |_: &ScriptedActivity| -> Result<Launched, String> { Ok(launched(Vec::new(), &[], &sent)) };
        let a = activity();
        let table = HashMap::new();
        let dir_path = dir.path();
        // Its own timeout is long; the budget is not.
        let p = params(Some(dir_path.as_str()), None, &table, Duration::from_secs(60));
        let t = Instant::now();
        let report = check_all(&[&a], &p, &launch, 1, Duration::from_millis(150));
        assert!(t.elapsed() < Duration::from_secs(5), "{:?}", t.elapsed());
        assert!(report.lines[0].starts_with("FAIL cine_reveal"), "{:?}", report.lines);
        assert_eq!(report.exit_code(false), 1);
    }

    #[test]
    fn the_worlds_filter_keeps_only_listed_worlds() {
        let mut acts = activities(4);
        acts[1].world = "kings_fall".into();
        acts[3].world = "vault_of_glass".into();
        let refs: Vec<&ScriptedActivity> = acts.iter().collect();
        let names = |v: Vec<&ScriptedActivity>| v.iter().map(|a| a.activity.clone()).collect::<Vec<_>>();
        assert_eq!(names(filter_worlds(refs.clone(), &[])), vec!["act0", "act1", "act2", "act3"]);
        assert_eq!(names(filter_worlds(refs.clone(), &["kings_fall".into(), "vault_of_glass".into()])), vec!["act1", "act3"]);
        assert_eq!(names(filter_worlds(refs.clone(), &["cine_reveal".into()])), vec!["act0", "act2"]);
        assert!(filter_worlds(refs, &["nowhere".into()]).is_empty());
    }
}
