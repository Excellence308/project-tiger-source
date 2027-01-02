// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! `d1-activity-host` - run the Activity Host, or run its controls.
//!
//! ⭐⭐ **The named gate this used to stop at is OPEN (2026-08-08).** `serve` accepts the
//! connection, completes the BAP handshake, decodes BAP message 8 **through the client's own
//! schema codec** (`FUN_002A4090`, run under Unicorn by `d1-oracle`), runs the state machine, and
//! frames `join_result` and `global_activity_state` back. See `d1_activity_host::codec`.
//!
//! ⚠ It needs the **pinned eboot at runtime** and refuses to listen without it, because a listener
//! that can only produce named gates is worse than one that will not start.

use std::net::SocketAddr;
use std::sync::Arc;
use std::time::Instant;

use clap::{Parser, Subcommand};

use d1_activity_host::codec::{AhWireCodec, RawStructCodec, SchemaCodec};
use d1_activity_host::listener::{serve, AhBind};
use d1_activity_host::state::ActivityInstance;

mod check_scripts;

#[derive(Parser)]
#[command(name = "d1-activity-host", about = "The Activity Host role for the D1 preservation lab", version = concat!(env!("CARGO_PKG_VERSION"), " ", env!("BUILD_GIT_COMMIT")))]
struct Cli {
    #[command(subcommand)]
    command: Command,
}

#[derive(Subcommand)]
enum Command {
    /// Run every control. **Exit 2 means a control failed and the output may not be cited.**
    Controls,
    /// Listen for the client's Activity-Host connection.
    Serve {
        /// Address to listen on. This is what BAP message 17 must hand out.
        #[arg(long, default_value = "0.0.0.0:4110")]
        bind: SocketAddr,
        /// The activity-host id to present. Must be non-zero.
        #[arg(long, default_value_t = d1_activity_host::registry::FIRST_ACTIVITY_HOST_ID)]
        ah_id: u64,
        /// ⛔ Use the raw-struct codec. **FALSIFIED on the live client 2026-08-08** - it is kept
        /// only as the negative control that the schema encoding is not a tautology. Do not use it
        /// to try to reach an activity.
        #[arg(long)]
        raw_struct_codec: bool,
        /// ⭐ The activity name published in `global_activity_state+0x688`. Rung 31 reads it, and
        /// it should match the `act_*` world the change-world command forced.
        ///
        /// ⚠ `capture-rig/run-signon-experiment.sh` launches this binary with a fixed argument
        /// list, so **`D1_AH_ACTIVITY` is the way to set it from a run** without editing the
        /// launcher. The flag wins if both are given.
        #[arg(long)]
        activity: Option<String>,
    },
    /// Print the 49 `user_defined_type` ids with their direction.
    Ids,
    /// Load one `content.lua` through the Lua content layer and print the plan (needs `D1_AH_LUA=1`
    /// and a build with `--features lua`).
    #[cfg(feature = "lua")]
    LuaCheck {
        /// The `content.lua` file.
        file: std::path::PathBuf,
    },
    /// Check the strike, raid, arena and Crucible data (`ps4/fixtures/56578/activities`) and
    /// print its coverage. Exit 1 if it is invalid.
    Activities {
        /// The activities folder (default: `$D1_ACTIVITIES_DIR`, else this checkout's fixtures).
        #[arg(long)]
        dir: Option<std::path::PathBuf>,
        /// Also list every definition with what it still needs evidence for.
        #[arg(long)]
        verbose: bool,
    },
    /// Load every scripted activity's scripts the way a client join does, with no client and no
    /// socket (the deploy canary's gate). Reads the same env as `serve`: `D1_AH_SCRIPTS=1`,
    /// `D1_AH_SCRIPTS_ACTIVITIES`, `D1_AH_WORLDS`, `D1_SCRIPTS_DIR`, `D1_SCRIPTS_DIR_FOR`. Prints
    /// `ok <activity> <world> <n> scripts` or `FAIL <activity> <world>: <reason>` per activity, then
    /// `checked N, failed M, skipped K`. Exit 0 only if every selected activity was checked and
    /// none failed, 1 on any FAIL or SKIP (or any WARN with `--strict`), 2 bad usage or env or no
    /// activity selected.
    CheckScripts {
        /// An activity index, or `all` (default).
        #[arg(long)]
        activity: Option<String>,
        /// Sidecars to run at once.
        #[arg(long, default_value_t = 4)]
        jobs: usize,
        /// Wall-clock limit in seconds: when spent, no new sidecar starts and the rest print
        /// `SKIP <activity> <world>: budget spent` (a failure); a running sidecar gets only what is left.
        #[arg(long, default_value_t = 600)]
        budget: u64,
        /// Check only activities whose world is in this comma-separated list.
        #[arg(long, value_delimiter = ',')]
        worlds: Vec<String>,
        /// Exit 1 on a non-fatal sidecar error (a WARN) too.
        #[arg(long)]
        strict: bool,
    },
}

/// The Elimination index for the selected build. 01.29's activity table has it at 407
/// ([`ActivityInstance::DEFAULT_ACTIVITY_INDEX`]); build 56578's private-match band moved by
/// +7..+9 (`ps4_investment_globals_0131_6` blocks 182/187), which puts Elimination at 416 and
/// Salvage at 407.
fn default_activity_index() -> u16 {
    match d1_build::selected().id.as_str() {
        "later-56578" => 416,
        _ => ActivityInstance::DEFAULT_ACTIVITY_INDEX,
    }
}

fn parse_u32(v: String) -> Option<u32> {
    let t = v.trim().to_string();
    let (r, base) = match t.strip_prefix("0x").or_else(|| t.strip_prefix("0X")) {
        Some(h) => (h.to_string(), 16),
        None => (t, 10),
    };
    u32::from_str_radix(&r, base).ok()
}

/// #1306: a social space whose frames carry an authority table also needs them without it, for when
/// several players share it ([`d1_activity_host::state::CastFrames`]). `None`: any other world.
fn cast_frames(
    world: &str,
    with_table: &d1_oracle::sensor::SensorPhaseUpdate,
    group: u32,
    list: &str,
    personal: impl FnOnce(&d1_oracle::sensor::SensorPhaseUpdate) -> Option<d1_activity_host::state::PersonalFrames>,
) -> anyhow::Result<Option<d1_activity_host::state::CastFrames>> {
    let social = d1_activity_host::open_world::SocialSpace::from_world_name(world).is_some();
    let Some(authority) = with_table.authority.clone().filter(|_| social) else { return Ok(None) };
    let bare = d1_oracle::sensor::SensorPhaseUpdate { authority: None, ..with_table.clone() };
    let build = |team: i32| {
        let p = d1_activity_host::sensor_list::params_for_list(&bare, group, team, list)
            .map_err(|e| anyhow::anyhow!("{world} without its authority table: {e:#}"))?;
        Ok::<_, anyhow::Error>(d1_activity_host::codec::SchemaCodec::build_sensor(&p)?)
    };
    let rows = d1_activity_host::sensor_list::params_for_list(&bare, group, -1, list).map_err(|e| anyhow::anyhow!("{world}: {e:#}"))?.clients;
    let squads = rows.iter().filter_map(|c| {
        let (key, row) = d1_activity_host::rows::Row::from_client(c);
        Some(d1_activity_host::row_encoders::fresh_squad(&key, &row)?.to_client(key))
    });
    let squads = std::sync::Arc::new(squads.collect());
    Ok(Some(d1_activity_host::state::CastFrames { authority, team0: build(0)?, team_minus1: build(-1)?, personal: personal(&bare), squads }))
}

/// What a `D1_AH_WORLD_TABLE` line's activity `index` is served with: the world `known` and the sensor `list`.
fn table_world(
    index: u16,
    known: &d1_activity_host::worlds::KnownWorld,
    group: u32,
    start_region: Option<u32>,
    list: &str,
    params: &d1_oracle::sensor::SensorPhaseUpdate,
) -> anyhow::Result<d1_activity_host::state::ServedWorld> {
    let mut world_params = params.clone();
    if world_params.authority.is_none() {
        world_params.authority = d1_activity_host::generated::sensor_authority(Some(index));
    }
    let build = |team: i32| {
        let p = d1_activity_host::sensor_list::params_for_list(&world_params, group, team, list)
            .map_err(|e| anyhow::anyhow!("D1_AH_WORLD_TABLE {}: {e:#}", known.name))?;
        Ok::<_, anyhow::Error>(d1_activity_host::codec::SchemaCodec::build_sensor(&p)?)
    };
    let (team0, team_minus1) = (build(0)?, build(-1)?);
    let cast = cast_frames(known.name, &world_params, group, list, |bare| d1_activity_host::generated::named_frames(bare, group, list))?;
    Ok(d1_activity_host::state::ServedWorld {
        name: known.name.to_string(),
        checksum: known.checksum,
        bubble_count: known.bubble_count,
        chosen: known.chosen.to_vec(),
        start_region,
        public_regions: Vec::new(),
        team0,
        team_minus1,
        personal: d1_activity_host::generated::named_frames(&world_params, group, list),
        cast,
        pregame: None,
    })
}

/// One `D1_AH_WORLD_TABLE` line: `index world sensor_group sensor_file [start_region]`. With `xur` the
/// world with him at that place, `None` when it has no such place.
fn hand_row(
    path: &str,
    line: &str,
    params: &d1_oracle::sensor::SensorPhaseUpdate,
    xur: Option<&d1_activity_host::xur::Place>,
) -> anyhow::Result<Option<(u16, d1_activity_host::state::ServedWorld)>> {
    let f: Vec<&str> = line.split_whitespace().collect();
    if f.len() != 4 && f.len() != 5 {
        anyhow::bail!("D1_AH_WORLD_TABLE line {line:?}: want `index world sensor_group sensor_file [start_region]`");
    }
    let start_region = match f.get(4) {
        Some(r) => Some(parse_u32(r.to_string())
            .ok_or_else(|| anyhow::anyhow!("D1_AH_WORLD_TABLE: bad start region {r:?}"))?),
        None => None,
    };
    let index: u16 = f[0].parse()?;
    let Some(known) = d1_activity_host::worlds::lookup(f[1]) else {
        anyhow::bail!("D1_AH_WORLD_TABLE: world {:?} has no captured scenario record", f[1]);
    };
    let group = parse_u32(f[2].to_string())
        .ok_or_else(|| anyhow::anyhow!("D1_AH_WORLD_TABLE: bad sensor group {:?}", f[2]))?;
    let list = std::fs::read_to_string(d1_activity_host::sensor_list::listed_path(path, f[3]))
        .map_err(|e| anyhow::anyhow!("D1_AH_WORLD_TABLE {}: {e}", f[3]))?;
    let list = if known.name == d1_activity_host::queens_tower::WORLD { d1_activity_host::queens_tower::list(&list) } else { list };
    let list = match xur {
        Some(place) => {
            let Some(list) = place.stand(&list) else { return Ok(None) };
            list
        }
        None => list,
    };
    if xur.is_none() {
        tracing::info!(
            "⭐ world table: index {index} -> {} ({} sensor clients, group {group:#010x})",
            known.name, d1_activity_host::sensor_list::params_for_list(params, group, 0, &list)?.clients.len()
        );
    }
    let world = table_world(index, known, group, start_region, &list, params)?;
    Ok(Some((index, world)))
}

/// The seasonal events' Towers: as the ordinary one's row of the world table, each in its own world.
struct EventTowers {
    plans: Vec<d1_activity_host::generated::Plan>,
    lists: std::collections::HashMap<u16, d1_activity_host::tower_variants::Rows>,
    /// The ordinary Tower and its sensor list, whose people the others have too.
    tower: d1_activity_host::state::ServedWorld,
    people: String,
    params: d1_oracle::sensor::SensorPhaseUpdate,
    built: std::sync::Mutex<std::collections::HashMap<(u16, Option<&'static str>), d1_activity_host::state::ServedWorld>>,
}

impl EventTowers {
    /// The Tower `index`, with Xûr at his place if he is there; `None`: it has no world of its own.
    fn world(&self, index: u16, xur: Option<&d1_activity_host::xur::Place>) -> anyhow::Result<Option<d1_activity_host::state::ServedWorld>> {
        let (Some(p), Some(rows)) = (self.plans.iter().find(|p| p.index == index), self.lists.get(&index)) else { return Ok(None) };
        let mut built = self.built.lock().unwrap_or_else(|e| e.into_inner());
        if let Some(w) = built.get(&(index, xur.map(|x| x.name))) {
            return Ok(Some(w.clone()));
        }
        let with_him = xur.and_then(|x| x.stand(&self.people));
        let list = d1_activity_host::tower_variants::list(rows, with_him.as_deref().unwrap_or(&self.people));
        let known = d1_activity_host::worlds::lookup(&self.tower.name).ok_or_else(|| anyhow::anyhow!("no world {}", self.tower.name))?;
        let world = d1_activity_host::state::ServedWorld {
            name: p.world.name.clone(),
            checksum: p.world.checksum,
            bubble_count: p.world.bubble_count,
            chosen: p.world.chosen.clone(),
            ..table_world(0, known, p.group, self.tower.start_region, &list, &self.params)?
        };
        tracing::info!("⭐ the event's Tower: index {index} -> {}", world.name);
        built.insert((index, xur.map(|x| x.name)), world.clone());
        Ok(Some(world))
    }
}

fn main() -> anyhow::Result<()> {
    let cli = Cli::parse();
    // Every world's destination from the world table: most story and quest names carry no planet.
    if let Some(dir) = std::env::var("D1_AH_WORLDS").ok().filter(|d| !d.is_empty()) {
        let table = d1_activity_host::generated::read_destinations(std::path::Path::new(&dir))
            .map_err(|e| anyhow::anyhow!("D1_AH_WORLDS {dir}: {e:#}"))?;
        d1_activity_host::open_world::set_world_destinations(table);
    }
    match cli.command {
        Command::Controls => std::process::exit(d1_activity_host::controls::main()),
        Command::CheckScripts { activity, jobs, budget, worlds, strict } => {
            std::process::exit(check_scripts::main(&check_scripts::Options { activity, jobs, budget, worlds, strict }))
        }
        Command::Ids => {
            for id in 0..d1_activity_host::protocol::AH_MESSAGE_COUNT as u32 {
                println!(
                    "{id:3}  {:<14}  {}",
                    format!("{:?}", d1_activity_host::protocol::direction(id).unwrap()),
                    d1_activity_host::protocol::name_or_unknown(id)
                );
            }
            Ok(())
        }
        #[cfg(feature = "lua")]
        Command::LuaCheck { file } => {
            anyhow::ensure!(d1_activity_host::lua_content::enabled(), "set D1_AH_LUA=1 to use the Lua content layer");
            let started = std::time::Instant::now();
            let plan = d1_activity_host::lua_content::ContentPlan::load_file(&file)?;
            println!("{plan:#?}\nloaded in {:?}", started.elapsed());
            Ok(())
        }
        Command::Activities { dir, verbose } => {
            use d1_activity_host::encounter_framework::{self as ef, ActivityLibrary};
            let dir = dir.unwrap_or_else(ActivityLibrary::default_dir);
            let lib = ActivityLibrary::load(&dir)?;
            println!("{}", ef::summary(&lib));
            if verbose {
                for a in &lib.activities {
                    println!("{:40} {:?} {} encounters, {:?}", a.id, a.kind, a.encounters.len(), a.evidence.kind);
                    for n in &a.needs_evidence {
                        println!("    needs: {n}");
                    }
                }
            }
            let problems = lib.validate();
            for p in &problems {
                println!("INVALID: {p}");
            }
            if !problems.is_empty() {
                std::process::exit(1);
            }
            Ok(())
        }
        Command::Serve { bind, ah_id, raw_struct_codec, activity } => {
            tracing_subscriber::fmt().with_env_filter("info").init();
            d1_activity_host::goes_on::start();
            // ── HOOK (stream J, activity framework) ── `D1_AH_ACTIVITY_FRAMEWORK=1` (or a folder)
            // loads the strike/raid/arena/Crucible data and logs its coverage. Off by default;
            // nothing on the wire changes. The script bridge and the host's event paths drive
            // `encounter_framework::ActivityRun` / `pvp::CrucibleMatch` from here on.
            let mut framework: Option<(d1_activity_host::encounter_framework::ActivityLibrary, std::sync::Arc<dyn d1_activity_host::checkpoints::CheckpointStore>)> = None;
            if let Some(v) = std::env::var_os(d1_activity_host::encounter_framework::KNOB).filter(|v| !v.is_empty() && v != "0") {
                use d1_activity_host::encounter_framework::{self as ef, ActivityLibrary};
                let dir = if v == "1" { ActivityLibrary::default_dir() } else { std::path::PathBuf::from(v) };
                let lib = match ActivityLibrary::load(&dir) {
                    Ok(lib) => {
                        tracing::info!("activity framework: {}", ef::summary(&lib));
                        for p in lib.validate() {
                            tracing::warn!("activity framework: {p}");
                        }
                        Some(lib)
                    }
                    Err(e) => {
                        tracing::warn!("activity framework: {} not loaded: {e}", dir.display());
                        None
                    }
                };
                // stream O: where the framework's checkpoints and lockouts go (the responder's store).
                let store: std::sync::Arc<dyn d1_activity_host::checkpoints::CheckpointStore> =
                    match d1_activity_host::checkpoints::ControlFileCheckpointStore::from_env() {
                        Some(c) => {
                            tracing::info!(
                                "activity framework: checkpoints and lockouts go to the player store (character {:#018x}, read back from {})",
                                c.character(),
                                d1_activity_host::checkpoints::state_file_for(std::path::Path::new(&std::env::var("D1_STORE_CONTROL").unwrap_or_default())).display()
                            );
                            std::sync::Arc::new(c)
                        }
                        None => {
                            tracing::info!("activity framework: checkpoints stay in memory (no D1_STORE=1 with D1_STORE_CONTROL)");
                            std::sync::Arc::new(d1_activity_host::checkpoints::MemoryCheckpointStore::new())
                        }
                    };
                framework = lib.map(|l| (l, store));
            }
            // ── end HOOK ──
            // ── stream O ── rewards across the process boundary: with D1_REWARDS=1, D1_STORE=1 and
            // D1_STORE_CONTROL, every reward call (the script bridge's, the open world's) becomes a
            // `grant` line in the responder's store command file (reward_forward.rs).
            let grant_forwarder = d1_activity_host::reward_forward::GrantForwarder::from_env();
            match &grant_forwarder {
                Some(f) => tracing::info!("⭐ rewards: grants go to the player store through {}", f.path().display()),
                None => tracing::info!("rewards: no grant forwarding (needs D1_REWARDS=1, D1_STORE=1 and D1_STORE_CONTROL); grants are logged only"),
            }
            // ── stream O2 ── the framework's runs go on the wire (activity_driver.rs): each
            // instance starts an `ActivityRun` at the join when a definition runs the activity.
            if let Some((lib, store)) = framework {
                let rewards: Option<std::sync::Arc<std::sync::Mutex<dyn d1_activity_host::rewards::ActivityRewards + Send>>> =
                    grant_forwarder.clone().map(|f| std::sync::Arc::new(std::sync::Mutex::new(f)) as _);
                let hash_of_index = d1_activity_host::activity_driver::activity_table_from_env();
                let defs = lib.activities.len();
                d1_activity_host::activity_driver::Framework::install(d1_activity_host::activity_driver::Framework {
                    lib: std::sync::Arc::new(lib),
                    store,
                    rewards,
                    // D1_RAID_LOOT_PUSH (default off): encounter loot and the chest as items= grants.
                    loot_push: d1_activity_host::reward_forward::GrantForwarder::loot_push_from_env(),
                    hash_of_index,
                });
                tracing::info!("⭐ activity framework: {defs} definitions drive runs on the wire (outcomes {})",
                               if grant_forwarder.is_some() { "go to the player store" } else { "are logged" });
            }
            if ah_id == 0 {
                anyhow::bail!(
                    "activity-host id 0 is the `no activity host` sentinel - FUN_00594320 issues \
                     nothing while it reads zero"
                );
            }
            let codec: Arc<dyn AhWireCodec> = if raw_struct_codec {
                tracing::warn!(
                    "⛔ RAW-STRUCT CODEC: FALSIFIED on the live client 2026-08-08 (run \
                     20260808-210910-AH-RAWCODEC) - the pushes went out and the client rejected \
                     them, ending in error.starting_private_activity_instance_timed_out_waiting_\
                     for_join_response. It is kept only as the negative control. You almost \
                     certainly want the default."
                );
                Arc::new(RawStructCodec)
            } else {
                // ⭐ Build the oracles BEFORE listening. The first use of a udt costs ~2 s (29 MB
                // image + 70,682 relocations + the pinned object control), and rung 30's failure
                // mode is a TIMEOUT - paying that inside the join handler would be self-inflicted.
                // It is also where a missing eboot must surface: at launch, not at the join.
                let started = Instant::now();
                let mut failed = 0usize;
                for (udt, r) in SchemaCodec::prewarm(&SchemaCodec::HOT_PATH) {
                    match r {
                        Ok(n) => tracing::info!(
                            "codec ready: udt {udt} ({}) struct {n:#x}",
                            d1_activity_host::protocol::name_or_unknown(udt)
                        ),
                        Err(e) => {
                            failed += 1;
                            tracing::warn!("** NAMED GATE ** codec NOT ready: {e}");
                        }
                    }
                }
                if failed == SchemaCodec::HOT_PATH.len() {
                    anyhow::bail!(
                        "the schema codec could not be built for ANY hot-path message. It runs the \
                         client's own FUN_002A4090 under Unicorn, so it needs the pinned eboot: set \
                         D1_EBOOT, or make dumps/patch-01.29-CUSA00219/eboot.bin readable. Refusing \
                         to serve a listener that can only produce named gates."
                    );
                }
                tracing::info!(
                    "schema codec warm in {:?} - the CLIENT'S OWN FUN_002A4090/FUN_002A4140, \
                     join_request 0x{:08X} / join_result 0x{:08X}",
                    started.elapsed(),
                    d1_activity_host::codec::TAG_JOIN_REQUEST,
                    d1_activity_host::codec::TAG_JOIN_RESULT
                );
                // ⚠ Same rule as `prewarm`, one call later: this walks the descriptor tree (~2 s
                // cold) and the first message that would trigger it lazily is the join_request.
                let undecodable = d1_activity_host::codec::warm_undecodable_set();
                tracing::info!(
                    "⭐ not-decodable by construction: udt {undecodable:?} - a DYNAMIC FLAGS \
                     descriptor (kind 0x22) whose bitset comes from a runtime pool a static image \
                     does not have. Both are client→AH with no client handler, so nothing waits \
                     on them."
                );
                // ⭐⭐ The oracle's bump arena, in the run log, at startup.
                //
                // Run `20260809-120451-MOONBASE-FRESH` died of `scratch heap exhausted` thirteen
                // minutes in and nothing in its log had ever named the arena, so the failure had
                // to be reasoned back from `error.private_activity_host_host_crashed`. These five
                // lines cost nothing and make the resource visible before it matters. The invariant
                // to read them against: **`high-water` must never move again** for the life of the
                // process, because every codec call rewinds to its scaffolding mark
                // (`d1_oracle::schema::SchemaHarness::begin_call`).
                for a in SchemaCodec::arena_stats() {
                    tracing::info!("oracle arena {}", a.line());
                }
                if d1_activity_host::native::enabled() {
                    // ⭐ D1_RSAT_NATIVE=1: native RSAT for every schema it covers, by capability.
                    let coverage = d1_activity_host::native::coverage();
                    if coverage.is_empty() {
                        tracing::warn!(
                            "native RSAT requested ({}=1) but no native schemas for this eboot:                              every message stays on the client's codec",
                            d1_activity_host::native::KNOB
                        );
                    }
                    for (udt, enc, dec, why) in &coverage {
                        if *enc && *dec {
                            tracing::info!("native RSAT: udt {udt} encode+decode native");
                        } else {
                            tracing::info!(
                                "native RSAT: udt {udt} encode {} decode {} - {why}",
                                if *enc { "native" } else { "oracle" },
                                if *dec { "native" } else { "oracle" }
                            );
                        }
                    }
                    Arc::new(d1_activity_host::native::NativeCodec) as Arc<dyn AhWireCodec>
                } else {
                    Arc::new(SchemaCodec)
                }
            };
            tracing::warn!(
                "⛔ CEILING: a stub Activity Host yields a LOADED BUT EMPTY world - no spawns, no \
                 encounters, no objectives. The mission logic is cloud-side content."
            );
            let activity = activity
                .or_else(|| std::env::var("D1_AH_ACTIVITY").ok().filter(|s| !s.is_empty()))
                .unwrap_or_else(|| {
                    ActivityInstance::DEFAULT_ACTIVITY_NAME.to_string()
                });
            if activity.len() >= d1_activity_host::messages::GlobalActivityState::NAME_CAPACITY {
                anyhow::bail!(
                    "--activity {activity:?} does not fit the char[0x28] at \
                     global_activity_state+0x688; a truncated name is a DIFFERENT activity"
                );
            }
            tracing::info!(
                "publishing activity name {activity:?} at global_activity_state+0x{:03X} \
                 (rung 31 reads it; FUN_01057B80 sets ac+0x130 |= 0x40 only on a successful decode)",
                d1_activity_host::messages::GlobalActivityState::NAME
            );
            // ⭐⭐ THE FIELD RUNG 33 GATES ON. `FUN_0078C770` reads a u16 at
            // `global_activity_state+0x680`; `FUN_007A7420` hands it to `FUN_0054F410` *and* to
            // `activity_table[idx]` for the name it prints. Every run so far sent 0.
            let activity_index = std::env::var("D1_AH_ACTIVITY_INDEX")
                .ok()
                .and_then(|s| s.parse::<u16>().ok())
                .unwrap_or_else(default_activity_index);
            if activity_index == 0 {
                tracing::warn!(
                    "⚠ D1_AH_ACTIVITY_INDEX WAS EXPLICITLY SET TO 0 at \
                     global_activity_state+0x{:03X} (the default is now \
                     {} = ELIMINATION) - the client will \
                     evaluate `activity_table[0]` = HASH(0x8AE8DA69) = \"Tower\", whose \
                     prerequisites are unmet, and rung 33 will emit \
                     `activity_failed_to_load_missing_dlc` regardless of which activity was \
                     poked. That is runs 20260809-054417 and 20260809-075545, exactly. Unset the \
                     variable to get the default back; 0 is a bisect lever, not a configuration.",
                    d1_activity_host::messages::GlobalActivityState::ACTIVITY_INDEX,
                    ActivityInstance::DEFAULT_ACTIVITY_INDEX
                );
            } else {
                tracing::info!(
                    "⭐ publishing activity INDEX {activity_index} at \
                     global_activity_state+0x{:03X} - rung 33 (FUN_0078C770 -> FUN_007A7420 -> \
                     FUN_0054F410) evaluates THIS number's prerequisites, and prints \
                     activity_table[{activity_index}]'s name hash. It is NOT derived from the \
                     activity name; they are adjacent, independent fields.",
                    d1_activity_host::messages::GlobalActivityState::ACTIVITY_INDEX
                );
            }
            // ⭐⭐ WHAT THAT INDEX MEANS FOR `Multiplayer Team`, said ONCE, here.
            //
            // The index is a MODE, and the mode carries a gametype whose team-assignment byte
            // decides which of the client's two non-matchmaking assigners runs - or whether either
            // does. 407's is COPY-FROM-FIRETEAM, whose source is never written on the 393-413 band,
            // so `activities:team_picker:dump` prints `Multiplayer Team=-1` however well everything
            // else goes. That failure is silent by construction: nothing refuses and nothing errors.
            // ⇒ `d1_activity_host::fireteam`.
            let team = d1_activity_host::fireteam::receipt(activity_index);
            if team.is_warning {
                tracing::warn!("{}", team.message);
            } else {
                tracing::info!("{}", team.message);
            }
            // ⭐⭐ THE LEASE. Run `20260809-054417-RUNG33-BYPASS` established the session and then
            // went silent; the client tore it down after 20,626 ms with
            // ⭐⭐ The activity CHECKSUM at global_activity_state+0x5C. `FUN_00299100` compares it
            // against content and aborts the world transition on a mismatch - measured 3/3 in
            // 20260809-084932-RUNG33-PERMS6 as `transition_error: activity checksum mismatch`.
            //
            // ⭐⭐ THE CHECKSUM, THE BUBBLE COUNT AND THE CHOSEN BUBBLES ARE ONE FACT: THE WORLD.
            // All three are read out of the scenario record of the world the client ACTUALLY
            // LOADED, so they are derived from `activity` (the MAP name) via
            // `d1_activity_host::worlds`, and an explicit override that contradicts a measured
            // world is reported ONCE, here, instead of surfacing three rungs later as a gate
            // failure that names the field and never the cause.
            let parse_radix = |s: String| -> Option<u32> {
                let t = s.trim();
                let (r, base) = match t.strip_prefix("0x").or_else(|| t.strip_prefix("0X")) {
                    Some(h) => (h, 16),
                    None => (t, 10),
                };
                u32::from_str_radix(r, base).ok()
            };
            let checksum_override =
                std::env::var("D1_AH_ACTIVITY_CHECKSUM").ok().and_then(&parse_radix);
            let count_override = std::env::var("D1_AH_BUBBLE_COUNT").ok().and_then(&parse_radix);
            // Resolved WITHOUT the chosen set first, because `D1_AH_BUBBLE_CHOSEN=all` has to
            // expand against the resolved count. `worlds::resolve` is pure, so calling it twice is
            // free and keeps one source for every derivation.
            let counted =
                d1_activity_host::worlds::resolve(Some(&activity), checksum_override, count_override, None);
            match counted.world {
                Some(w) => tracing::info!(
                    "⭐⭐ world {:?} is a MEASURED scenario record (tag {:#010x}): checksum \
                     {:#010x} at +0x0C, {} bubble(s) at +0x48, choosable {:?}. Rung 33 compares \
                     our blob against THIS record - not against the activity index, which cannot \
                     change any of it.",
                    w.name, w.scenario_tag, w.checksum, w.bubble_count, w.chosen
                ),
                None => tracing::warn!(
                    "⚠ world {activity:?} has NO captured scenario record in \
                     d1_activity_host::worlds, so the checksum / bubble count / chosen bubbles \
                     CANNOT be derived and fall back to the pre-2026-08-10 zeros unless you set \
                     all three by hand. A world's record is resident only while it loads: capture \
                     it with `capture-rig/scenario-checksum.py watch --hz 500` (⚠ --hz 50 MISSES \
                     the ~100 ms window and reads like the world never loaded) and add a row."
                ),
            }
            let activity_checksum = counted.checksum;
            if activity_checksum == 0 {
                tracing::warn!(
                    "⚠ activity checksum 0 at global_activity_state+0x{:02X} - FUN_00299100 \
                     compares this against the content registry and, on a mismatch, calls \
                     `(*param_2)(5, 0, \"activity checksum mismatch\")`, which surfaces as \
                     `world_controller:transition_error` and ABORTS the world transition. That is \
                     runs 20260809-084932 (3 of 3). The world then changes to the EMPTY STRING and \
                     rung 33 reports \"we don't have an active activity\". A measured world \
                     supplies this by itself now, so 0 means either an UNMEASURED world name or an \
                     explicit D1_AH_ACTIVITY_CHECKSUM=0 - both of which are bisect levers, not \
                     configurations.",
                    d1_activity_host::messages::GlobalActivityState::CHECKSUM
                );
            } else {
                tracing::info!(
                    "⭐ publishing activity CHECKSUM {activity_checksum:#010x} at \
                     global_activity_state+0x{:02X} - FUN_00299100 must find this equal to the \
                     content's own value or the world transition aborts.",
                    d1_activity_host::messages::GlobalActivityState::CHECKSUM
                );
            }
            // ⭐⭐ The bubble count at global_activity_state+0x10. FUN_002A0320 runs right after
            // the checksum passes and requires this to equal the world's scenario bubble count
            // (measured live: orbit = 16). It also sets the 0xFF "unchosen" bytes at +0x14.
            let bubble_count = counted.bubble_count;
            let cap = d1_activity_host::messages::GlobalActivityState::BUBBLE_STATE_CAPACITY as u32;
            if bubble_count == 0 {
                tracing::warn!(
                    "⚠ bubble count 0 at global_activity_state+0x{:02X} - FUN_002A0320 compares this \
                     against the scenario record's +0x48 (the world's bubble count) and, when ours \
                     is 0, calls `(*cb)(6, 0, \"invalid host activity state\")`, aborting the world \
                     transition. That is run 20260809-084932's NEW wall after the checksum was \
                     fixed. A measured world supplies this by itself now (pvp_moonbase = 1, orbit \
                     = 16), so 0 means an UNMEASURED world name or an explicit \
                     D1_AH_BUBBLE_COUNT=0.",
                    d1_activity_host::messages::GlobalActivityState::BUBBLE_COUNT
                );
            } else if bubble_count > cap {
                anyhow::bail!(
                    "D1_AH_BUBBLE_COUNT={bubble_count} exceeds the {cap}-byte bubble-state field at \
                     global_activity_state+0x{:02X}; a count that large cannot be marked unchosen \
                     in one blob and would over-run the struct.",
                    d1_activity_host::messages::GlobalActivityState::BUBBLE_STATE
                );
            } else {
                tracing::info!(
                    "⭐ publishing bubble count {bubble_count} at global_activity_state+0x{:02X} \
                     (and {bubble_count} bubble-state bytes at +0x{:02X}, whose chosen/unchosen \
                     split the next line reports) - FUN_002A0320 must find this equal to the \
                     scenario record's +0x48 or the world transition aborts.",
                    d1_activity_host::messages::GlobalActivityState::BUBBLE_COUNT,
                    d1_activity_host::messages::GlobalActivityState::BUBBLE_STATE
                );
            }
            // ⭐⭐ WHICH bubbles are CHOSEN (`0x00` at +0x14); the rest stay `0xFF` (unchosen).
            // This is rung 34's gate. FUN_002A0320's unchosen branch calls
            // `FUN_00343020(ctx, bubble*8, 0xFFFFFFFF, 0)`, which writes -1 into the slice-set
            // registry slot - i.e. it UNREGISTERS the region. Rung 34's FUN_0077E440 then starts a
            // `transitioning:initial_slice_set` on a region id read from content and FUN_00344A50
            // returns state 5 ⇒ `Region 'PRV00.00 (HASH: …)' cannot be found!` ⇒
            // `error.sstm_slice_not_found`. Accepts `0`, `0-4,9-14`, or `all`.
            //
            // ⚠⚠ THREE STATES, AND ONLY THE FIRST MAY BE DEFAULTED. `Err` = unset ⇒ the measured
            // world's choosable set. `Ok("")` = EXPLICITLY empty ⇒ all-`0xFF`, which is the LOBSTER
            // / `error.sstm_slice_not_found` negative control and must stay reachable. `Ok(spec)` =
            // exactly what was asked for. Collapsing the first two would delete a control.
            let chosen_override: Option<Vec<usize>> = match std::env::var("D1_AH_BUBBLE_CHOSEN") {
                Err(_) => None,
                Ok(spec) => Some({
                    let t = spec.trim();
                    if t.eq_ignore_ascii_case("all") {
                        (0..bubble_count as usize).collect()
                    } else if t.is_empty() {
                        Vec::new()
                    } else {
                        let mut v = Vec::new();
                        for part in t.split(',').map(str::trim).filter(|p| !p.is_empty()) {
                            let (lo, hi) = match part.split_once('-') {
                                Some((a, b)) => (a.trim(), b.trim()),
                                None => (part, part),
                            };
                            let (lo, hi) = match (lo.parse::<usize>(), hi.parse::<usize>()) {
                                (Ok(a), Ok(b)) if a <= b => (a, b),
                                _ => anyhow::bail!(
                                    "D1_AH_BUBBLE_CHOSEN={spec:?}: {part:?} is not a bubble index \
                                     or an ascending `lo-hi` range. Use e.g. `0`, `0-4,9-14`, `all`."
                                ),
                            };
                            v.extend(lo..=hi);
                        }
                        v.sort_unstable();
                        v.dedup();
                        v
                    }
                }),
            };
            // ⭐⭐ THE FULL RESOLUTION, and the ONE place a cross-world misconfiguration is named.
            let resolved = d1_activity_host::worlds::resolve(
                Some(&activity),
                checksum_override,
                count_override,
                chosen_override,
            );
            for d in &resolved.disagreements {
                tracing::warn!("⛔ OVERRIDE CONTRADICTS THE MEASURED WORLD: {d}");
            }
            let bubble_chosen = resolved.chosen.clone();
            if let Some(&bad) = bubble_chosen.iter().find(|&&i| i >= bubble_count as usize) {
                anyhow::bail!(
                    "D1_AH_BUBBLE_CHOSEN names bubble {bad} but D1_AH_BUBBLE_COUNT is \
                     {bubble_count}; the client only walks `[0, count)` bubble-state bytes, so that \
                     index would be published and never read - a knob that silently does nothing."
                );
            }
            if bubble_chosen.is_empty() {
                tracing::warn!(
                    "⚠ NO CHOSEN BUBBLES - publishing ALL {bubble_count} bubbles as \
                     0xFF 'unchosen' at global_activity_state+0x{:02X}. That PASSES rung 33 and \
                     then guarantees rung 34 fails: FUN_002A0320's unchosen branch calls \
                     FUN_00343020(ctx, bubble*8, -1, 0), which UNREGISTERS the slice-set region, \
                     and FUN_0077E440 then cannot find it - \
                     `Region 'PRV00.00 (HASH: …)' cannot be found!` = \
                     `error.sstm_slice_not_found`, run 20260809's rung-34 wall. A measured world \
                     supplies this by itself now (pvp_moonbase: `0`; orbit: `0-4,9-14`), so an \
                     empty set means an UNMEASURED world name or an explicit \
                     `D1_AH_BUBBLE_CHOSEN=`, which is the LOBSTER negative control.",
                    d1_activity_host::messages::GlobalActivityState::BUBBLE_STATE
                );
            } else {
                tracing::info!(
                    "⭐ publishing bubbles {bubble_chosen:?} as CHOSEN (0x00) at \
                     global_activity_state+0x{:02X}; the other {} stay 0xFF. A chosen bubble is \
                     what REGISTERS its slice-set region for rung 34. ⚠ Choosing a bubble whose \
                     scenario sub-bubble count is 0 is the loud \
                     `activity client bubble state index was valid, but state itself was invalid`.",
                    d1_activity_host::messages::GlobalActivityState::BUBBLE_STATE,
                    bubble_count as usize - bubble_chosen.len()
                );
            }
            // `error.private_activity_host_host_crashed`. The number is the client's own.
            let heartbeat_ms = std::env::var("D1_AH_HEARTBEAT_MS")
                .ok()
                .and_then(|s| s.parse::<u64>().ok())
                .unwrap_or(ActivityInstance::HOST_HEARTBEAT_MS);
            if heartbeat_ms >= d1_activity_host::state::HOST_SILENCE_LIMIT_MS {
                anyhow::bail!(
                    "D1_AH_HEARTBEAT_MS={heartbeat_ms} is at or above the client's own host-crash \
                     timeout of {} ms (FUN_0075E440: `20000 + 500 <= now - conn+0x1EF8`). That is \
                     not a heartbeat, it is a countdown, and it reproduces run \
                     20260809-054417-RUNG33-BYPASS exactly.",
                    d1_activity_host::state::HOST_SILENCE_LIMIT_MS
                );
            }
            tracing::info!(
                "⭐ host heartbeat every {heartbeat_ms} ms - the client declares \
                 `error.private_activity_host_host_crashed` after {} ms of OUR silence \
                 (FUN_0075E440 reads FUN_0029CA00(ac) = now - conn+0x1EF8, the AH connection's \
                 last-received time). udt 15's keepalive is the client talking to US and is NOT \
                 what holds the session open. D1_AH_HEARTBEAT_MS overrides.",
                d1_activity_host::state::HOST_SILENCE_LIMIT_MS
            );
            // ⭐⭐ RUNG 34 - the PAH-tabulated region record in replicate_membership+0x2E48.
            // `FUN_007775B0` copies a record into `sstm+0x490` only when its region id equals the
            // PENDING region (`sstm+0x138`, measured 0 for a one-bubble PvP map) AND its per-peer
            // token byte at `+0x38 + peer` equals the transition token (`sstm+0x1D0`).
            // `FUN_0077E5A0` advances that token on EVERY transition (`t = t + 1; if (t == 0) t =
            // 1;`), so it is 1 on the first slice-set transition after a boot.
            //
            // ⛔ **REFUTED, in place: the token is NOT stale-per-transition.** It RESETS on the
            // fallback - the client printed `token advanced to 001` on *both* transitions of a
            // two-poke run and `sstm+0x1D0` reads 0 at rest. So `1` is correct for EVERY poke, not
            // just the first after a boot, which is what makes defaulting it sound rather than
            // optimistic. ⚠ `D1_AH_SLICE_TOKEN=0` is preserved as the explicit "publish a ZEROED
            // PAH array" bisect lever - the pre-2026-08-09 behaviour and rung 34 task 8's negative
            // control. Do not collapse it into the default.
            let slice_token = std::env::var("D1_AH_SLICE_TOKEN")
                .ok()
                .and_then(&parse_u32)
                .or(Some(u32::from(ActivityInstance::DEFAULT_SLICE_TOKEN)));
            let slice_region =
                std::env::var("D1_AH_SLICE_REGION").ok().and_then(&parse_u32).unwrap_or(0);
            let slice_peer = std::env::var("D1_AH_SLICE_PEER")
                .ok()
                .and_then(&parse_u32)
                .unwrap_or(0) as usize;
            match slice_token {
                Some(t) if t <= u8::MAX as u32 && t != 0 => tracing::info!(
                    "⭐ D1_AH_SLICE_TOKEN={t} D1_AH_SLICE_REGION={slice_region} \
                     D1_AH_SLICE_PEER={slice_peer} - publishing one PAH-tabulated region record at \
                     replicate_membership+0x{:04X}. This is the ONLY thing between us and rung 34 \
                     task 8: without it FUN_0077F6B0 prints \"we do not yet have valid \
                     host-tabulated data for it. Waiting.\" forever. ⭐ The token RESETS on the \
                     fallback (sstm+0x1D0 reads 0 at rest and the client printed `token advanced \
                     to 001` on both transitions of a two-poke run), so {} is correct for every \
                     poke, not only the first after a boot.",
                    d1_activity_host::messages::ReplicateMembership::PAH_REGIONS,
                    ActivityInstance::DEFAULT_SLICE_TOKEN
                ),
                Some(0) => tracing::warn!(
                    "⚠ D1_AH_SLICE_TOKEN=0 - publishing a ZEROED PAH tabulated region array at \
                     replicate_membership+0x{:04X}. FUN_007775B0 will match nothing, sstm+0x490 \
                     stays -1, and rung 34 task 8 parks forever on 'Region … is ready for switch, \
                     but we do not yet have valid host-tabulated data for it. Waiting.' That is \
                     every run before 2026-08-09. This is the BISECT LEVER, not a configuration - \
                     unset the variable to get the default token \
                     {} back. ⇒ historicaldocs/design/rung34-task7.md",
                    d1_activity_host::messages::ReplicateMembership::PAH_REGIONS,
                    ActivityInstance::DEFAULT_SLICE_TOKEN
                ),
                Some(t) => tracing::warn!(
                    "⚠ D1_AH_SLICE_TOKEN={t} is not a valid transition token - FUN_0077E5A0 keeps \
                     it in 1..=255 (it skips 0 on wrap). Ignoring; rung 34 will park."
                ),
                None => {}
            }
            let pah_region = slice_token
                .filter(|t| *t != 0 && *t <= u8::MAX as u32)
                .map(|t| (slice_region, slice_peer, t as u8));

            // ⭐⭐ RUNG 34→spawn: the udt-5 `sensor_auth_update` that writes the activity lifetime
            // phase (`record+0x1AC`) the player-spawn gate reads. Off unless `D1_AH_SENSOR_PHASE`
            // is set - this is `synthetic-minimal` and its post-pass dispatch is `[U]` until the
            // live watch on `record+0x1AC` confirms it. ⇒ design/activity-lifetime-state.md.
            let mut sensor_phase_file = None;
            let mut sensor_team_frames: Option<(Vec<u8>, Vec<u8>, std::collections::HashSet<u16>)> = None;
            let mut world_table: std::collections::HashMap<u16, d1_activity_host::state::ServedWorld> = std::collections::HashMap::new();
            // The table's worlds with Xûr in them, by the name of the place he stands at.
            let mut xur_worlds: std::collections::HashMap<&str, std::collections::HashMap<u16, d1_activity_host::state::ServedWorld>> = Default::default();
            let mut event_towers: Option<EventTowers> = None;
            let mut mission_steps: std::collections::HashMap<u16, Vec<d1_activity_host::state::MissionStep>> = std::collections::HashMap::new();
            let mut control_builder: Option<d1_activity_host::state::ControlBuilder> = None;
            let mut script_config: Option<std::sync::Arc<d1_activity_host::script_bridge::ScriptConfig>> = None;
            let mut crucible_config: Option<std::sync::Arc<d1_activity_host::pvp_wire::CrucibleConfig>> = None; // stream R
            let mut playlist_entries: std::sync::Arc<d1_activity_host::playlist_entries::PlaylistEntries> = Default::default();
            let sensor_payload = match std::env::var("D1_AH_SENSOR_PHASE")
                .ok()
                .and_then(|s| s.trim().parse::<i8>().ok())
            {
                Some(phase) => {
                    // ⛔ Per-load and NOT derivable server-side (the server cannot read the
                    // client's globals table). The default is the measured in-world pvp_moonbase
                    // group-0 hash; a different map needs `D1_AH_SENSOR_NAME_HASH` set from
                    // `d1-replay sensor-name <snapshot>`. gen must equal the client's `world+0x1D`.
                    let name_hash = std::env::var("D1_AH_SENSOR_NAME_HASH")
                        .ok()
                        .and_then(&parse_u32)
                        .unwrap_or(0xC2DA_CAF7);
                    let name_sub = std::env::var("D1_AH_SENSOR_NAME_SUB")
                        .ok()
                        .and_then(|s| s.trim().parse::<i16>().ok())
                        .unwrap_or(3);
                    let name_i8 = std::env::var("D1_AH_SENSOR_NAME_I8")
                        .ok()
                        .and_then(&parse_u32)
                        .unwrap_or(0x10) as u8;
                    let gen = std::env::var("D1_AH_SENSOR_GEN")
                        .ok()
                        .and_then(&parse_u32)
                        .unwrap_or(0) as u8;
                    let tail = match (
                        std::env::var("D1_AH_SENSOR_TAIL_ID").ok().and_then(&parse_u32),
                        std::env::var("D1_AH_SENSOR_TAIL_HASH").ok().and_then(&parse_u32),
                    ) {
                        (Some(id), Some(h)) => Some((id, h)),
                        _ => None,
                    };
                    // ⭐ `D1_AH_SENSOR_CLIENTS=<file>`: the world's other pending sensor entity
                    // clients (`hash i8 sub has_a has_b` per line, read off the live client with
                    // `d1-winguest.py sensor-clients`). Without them the terminator 0x2D1600
                    // rejects the frame (build 56578: 96 of 97 pending), so the phase never lands.
                    let clients: Vec<d1_oracle::sensor::SensorClientRef> =
                        match std::env::var("D1_AH_SENSOR_CLIENTS") {
                            Ok(path) => match std::fs::read_to_string(&path) {
                                Ok(text) => text
                                    .lines()
                                    .filter_map(d1_oracle::sensor::SensorClientRef::parse_line)
                                    .filter(|c| {
                                        !(c.name_hash == name_hash
                                            && c.name_i8 == name_i8
                                            && c.name_sub == name_sub)
                                    })
                                    .collect(),
                                Err(e) => {
                                    tracing::error!("⛔ D1_AH_SENSOR_CLIENTS={path}: {e}");
                                    Vec::new()
                                }
                            },
                            Err(_) => Vec::new(),
                        };
                    let params = d1_oracle::sensor::SensorPhaseUpdate {
                        gen,
                        name_hash,
                        name_i8,
                        name_sub,
                        phase,
                        tail,
                        clients,
                        // ⭐ D1_AH_SENSOR_AUTHORITY=<machine>[,<seq>[,<applied>]]: every authority block to
                        // that machine (see `SensorAuthority`). Unset = no authority table.
                        // D1_AH_SENSOR_AUTHORITY_ACTIVITIES: only in those activities' frames (below).
                        authority: d1_activity_host::generated::sensor_authority(None),
                    };
                    // `D1_AH_SENSOR_PHASE_FILE` + `D1_AH_SENSOR_PHASES=3,4,5`: one frame per listed
                    // phase, chosen per send from the file's content (state.rs).
                    if let (Ok(path), Ok(list)) = (
                        std::env::var("D1_AH_SENSOR_PHASE_FILE"),
                        std::env::var("D1_AH_SENSOR_PHASES"),
                    ) {
                        let mut frames = std::collections::BTreeMap::new();
                        for p in list.split(',').filter_map(|s| s.trim().parse::<i8>().ok()) {
                            let mut each = params.clone();
                            each.phase = p;
                            match d1_activity_host::codec::SchemaCodec::build_sensor(&each) {
                                Ok(b) => {
                                    frames.insert(p, b);
                                }
                                Err(e) => tracing::error!("⛔ sensor frame for phase {p}: {e}"),
                            }
                        }
                        tracing::info!(
                            "udt-5 sensor phase file {path}: frames for phases {:?}",
                            frames.keys().collect::<Vec<_>>()
                        );
                        sensor_phase_file = Some((std::path::PathBuf::from(path), frames));
                    }
                    // ⭐ D1_AH_TEAM0_ACTIVITIES=410,416: build the frame twice, with the type-12
                    // bundle's A+0x38 (the player's team) = 0 and = -1; the instance picks one per
                    // join from the launched activity (Private Match 0, story -1).
                    if let Ok(list) = std::env::var("D1_AH_TEAM0_ACTIVITIES") {
                        let set: std::collections::HashSet<u16> =
                            list.split(',').filter_map(|s| s.trim().parse().ok()).collect();
                        let with_team = |team: i32| {
                            let mut p = params.clone();
                            for c in p.clients.iter_mut() {
                                if let Some((0x8080_22A5, img)) = c.a_value.as_mut() {
                                    if img.len() >= 0x3C {
                                        img[0x38..0x3C].copy_from_slice(&team.to_le_bytes());
                                    }
                                }
                            }
                            d1_activity_host::codec::SchemaCodec::build_sensor(&p)
                        };
                        match (with_team(0), with_team(-1)) {
                            (Ok(a), Ok(b)) => {
                                tracing::info!("⭐ per-activity spawn team armed: team 0 for {set:?}, -1 otherwise");
                                sensor_team_frames = Some((a, b, set));
                            }
                            (Err(e), _) | (_, Err(e)) => tracing::error!("⛔ D1_AH_TEAM0_ACTIVITIES: {e}"),
                        }
                    }
                    // The ordinary Tower's list (activity 0), whose people the events' Towers have too.
                    let mut tower_list: Option<String> = None;
                    // ⭐ D1_AH_WORLD_TABLE=<file>: `activity_index world sensor_group sensor_file` per
                    // line; a relative sensor_file is taken from the table's folder. Each world must be
                    // a known world (checksum, bubbles, chosen); its sensor frame is built here for
                    // both spawn teams, and the instance swaps world at join.
                    if let Ok(path) = std::env::var("D1_AH_WORLD_TABLE") {
                        let text = std::fs::read_to_string(&path)
                            .map_err(|e| anyhow::anyhow!("D1_AH_WORLD_TABLE {path}: {e}"))?;
                        let rows: Vec<String> = text.lines().map(|l| l.split('#').next().unwrap_or("").split_whitespace().collect::<Vec<_>>().join(" ")).filter(|l| !l.is_empty()).collect();
                        let queens = rows.iter().filter_map(|l| d1_activity_host::queens_tower::row(l));
                        for line in rows.iter().cloned().chain(queens) {
                            let line = line.as_str();
                            world_table.extend(hand_row(&path, line, &params, None)?);
                            for place in &d1_activity_host::xur::TOWER {
                                xur_worlds.entry(place.name).or_default().extend(hand_row(&path, line, &params, Some(place))?);
                            }
                            let f: Vec<&str> = line.split_whitespace().collect();
                            if f[0] == "0" {
                                tower_list = std::fs::read_to_string(d1_activity_host::sensor_list::listed_path(&path, f[3])).ok();
                            }
                        }
                    }
                    // ⭐ D1_AH_WORLDS=<folder>: the generated world tables (ps4/fixtures/56578/worlds,
                    // tools/ps4_setup/d1-world-table.py), a world for every activity the content and
                    // captures bind. Rows from D1_AH_WORLD_TABLE win. D1_AH_WORLDS_ACTIVITIES=164,165
                    // limits the activities (each distinct world/start costs two frame builds at
                    // startup; `all` or unset = every activity with a world, tests/all_worlds.rs
                    // measures that cost); D1_AH_WORLDS_PRIVATE_START=1 serves a public start slice set's world
                    // from its first private slice set (a public region needs a public session).
                    if let Ok(dir) = std::env::var("D1_AH_WORLDS") {
                        let generated = d1_activity_host::generated::GeneratedWorlds::load(std::path::Path::new(&dir))
                            .map_err(|e| anyhow::anyhow!("D1_AH_WORLDS {dir}: {e:#}"))?;
                        let only: Option<Vec<u16>> = std::env::var("D1_AH_WORLDS_ACTIVITIES")
                            .ok()
                            .and_then(|v| d1_activity_host::generated::parse_activities(&v));
                        let private_start = std::env::var("D1_AH_WORLDS_PRIVATE_START").is_ok_and(|v| v == "1");
                        let (plans, skipped) = generated.plans(only.as_deref(), private_start);
                        let mut frames: std::collections::HashMap<(String, u32, u32, bool), (Vec<u8>, Vec<u8>)> =
                            std::collections::HashMap::new();
                        let mut added = 0usize;
                        let player_bundle = d1_activity_host::generated::player_bundle_enabled();
                        if player_bundle {
                            tracing::info!("⭐ D1_AH_WORLDS_PLAYER_BUNDLE: generated worlds serve the joining player's bundle");
                        }
                        // A Tower's frames are the slowest to build: an event's are made when it is on (EventTowers).
                        if let (Some(list), Some(tower)) = (tower_list, world_table.get(&0).cloned()) {
                            let plans = plans.iter().filter(|p| d1_activity_host::tower_variants::is_variant(&p.world.name));
                            event_towers = Some(EventTowers {
                                lists: plans.clone().map(|p| (p.index, d1_activity_host::tower_variants::rows(&generated, &p.world.name))).collect(),
                                plans: plans.cloned().collect(),
                                tower,
                                people: list,
                                params: params.clone(),
                                built: Default::default(),
                            });
                        }
                        for p in plans {
                            if world_table.contains_key(&p.index) {
                                continue;
                            }
                            if let Some(k) = d1_activity_host::worlds::lookup(&p.world.name) {
                                if (k.checksum, k.bubble_count) != (p.world.checksum, p.world.bubble_count) {
                                    tracing::warn!(
                                        "⚠ D1_AH_WORLDS: {} generated checksum {:#010x}/{} bubbles, measured {:#010x}/{}",
                                        p.world.name, p.world.checksum, p.world.bubble_count, k.checksum, k.bubble_count
                                    );
                                }
                            }
                            let mut world_params = params.clone();
                            if world_params.authority.is_none() {
                                world_params.authority = d1_activity_host::generated::sensor_authority(Some(p.index));
                            }
                            let key = (p.world.name.clone(), p.start_region, p.group, world_params.authority.is_some());
                            // D1_AH_REEF_AMBIENT: the Reef with its cast placed is served with the
                            // authority table its squads need (generated::social_cast_authority).
                            if d1_activity_host::social_ambient::enabled() {
                                if let Some(a) = d1_activity_host::generated::social_cast_authority(&p.world.name, &p.list) {
                                    tracing::info!("⭐ D1_AH_REEF_AMBIENT: {} is served with its cast placed and the client holding authority", p.world.name);
                                    world_params.authority = Some(a);
                                }
                            }
                            if !frames.contains_key(&key) {
                                let build = |team: i32| {
                                    let q = d1_activity_host::sensor_list::params_for_list(&world_params, p.group, team, &p.list)
                                        .map_err(|e| anyhow::anyhow!("D1_AH_WORLDS activity {}: {e:#}", p.index))?;
                                    Ok::<_, anyhow::Error>(d1_activity_host::codec::SchemaCodec::build_sensor(&q)?)
                                };
                                let built = (build(0)?, build(-1)?);
                                frames.insert(key.clone(), built);
                            }
                            let (team0, team_minus1) = frames[&key].clone();
                            let cast = cast_frames(&p.world.name, &world_params, p.group, &p.list, |bare| {
                                d1_activity_host::generated::personal_frames(player_bundle, &p.world.name, bare, p.group, &p.list)
                            })?;
                            // ⭐ D1_AH_WORLDS_PLAYER_BUNDLE=1: the joining client's player bundle is
                            // valued on the world's lowest kind-12 lifetime-group record; the frames
                            // are rebuilt per join (state.rs) with that client's key.
                            let personal = d1_activity_host::generated::personal_frames(player_bundle, &p.world.name, &world_params, p.group, &p.list);
                            let pregame = p.world.name.starts_with("pvp_").then(|| {
                                let before = d1_oracle::sensor::SensorPhaseUpdate { phase: 1, ..world_params.clone() };
                                d1_activity_host::generated::personal_frames(player_bundle, &p.world.name, &before, p.group, &p.list)
                            }).flatten();
                            world_table.insert(p.index, d1_activity_host::state::ServedWorld {
                                name: p.world.name.clone(),
                                checksum: p.world.checksum,
                                bubble_count: p.world.bubble_count,
                                chosen: p.world.chosen.clone(),
                                start_region: Some(p.start_region),
                                public_regions: generated.public_slice_sets(&p.world.name),
                                team0,
                                team_minus1,
                                personal,
                                cast,
                                pregame,
                            });
                            added += 1;
                        }
                        tracing::info!(
                            "⭐ D1_AH_WORLDS {dir}: {added} activities served from generated worlds ({} distinct frames), {} without one",
                            frames.len(),
                            skipped.len()
                        );
                        if only.is_some() {
                            for (i, why) in &skipped {
                                tracing::warn!("⚠ D1_AH_WORLDS: activity {i} not served: {why}");
                            }
                        }
                    }
                    // ⭐ D1_AH_MISSION_STEPS=<file>: `activity_index when sensor_group sensor_file
                    // [region]` per line, `when` = N | +N | @T|N (see `StepWhen`); a relative
                    // sensor_file is taken from the list's folder. Each step's frame is prebuilt for
                    // both spawn teams. Several files are joined with `;` (A Guardian Rises and the cutscenes).
                    if let Ok(paths) = std::env::var("D1_AH_MISSION_STEPS") {
                        let mut lines = Vec::new();
                        for path in paths.split(';').filter(|p| !p.is_empty()) {
                            let text = std::fs::read_to_string(path)
                                .map_err(|e| anyhow::anyhow!("D1_AH_MISSION_STEPS {path}: {e}"))?;
                            lines.extend(text.lines().map(|l| (path, l.split('#').next().unwrap_or("").trim().to_string())));
                        }
                        for (path, line) in lines.iter().filter(|(_, l)| !l.is_empty()) {
                            let f: Vec<&str> = line.split_whitespace().collect();
                            if !(4..=8).contains(&f.len()) {
                                anyhow::bail!("D1_AH_MISSION_STEPS line {line:?}: want `index seconds sensor_group sensor_file [region] [incident=TYPE:BODYHEX] [complete=HASH:TYPE:TYPE2:PLACE[:gameplay] [next=INDEX:HASH]] [results=SENSOR_FILE]`");
                            }
                            // ⭐ incident=TYPE:BODYHEX: a host incident sent when the step fires.
                            let mut incident = None;
                            // ⭐ complete=HASH:TYPE:TYPE2:PLACE[:gameplay]: the activity_complete
                            // chain and body (completion.rs) sent when the step fires, the hashes
                            // as the script bridge's activity table gives them.
                            let mut complete = None;
                            // ⭐ next=INDEX:HASH: the activity the completion hands off to (the
                            // store's `handoff`), as the activity table's next column names it.
                            let mut next = None;
                            // ⭐ results=SENSOR_FILE: that list with the joined player's own results board, sent
                            // as soon as it is built (MissionStep::results).
                            let mut results = None;
                            let mut rest: Vec<&str> = Vec::new();
                            for t in &f[4..] {
                                if let Some(v) = t.strip_prefix("results=") {
                                    results = Some(d1_activity_host::sensor_list::listed_path(path, v));
                                } else if let Some(v) = t.strip_prefix("next=") {
                                    next = Some(d1_activity_host::state::StepCompletion::parse_next(v)
                                        .ok_or_else(|| anyhow::anyhow!("D1_AH_MISSION_STEPS: bad next {v:?} (want INDEX:HASH)"))?);
                                } else if let Some(v) = t.strip_prefix("complete=") {
                                    complete = Some(d1_activity_host::state::StepCompletion::parse(v)
                                        .ok_or_else(|| anyhow::anyhow!("D1_AH_MISSION_STEPS: bad complete {v:?} (want HASH:TYPE:TYPE2:PLACE[:gameplay])"))?);
                                } else if let Some(v) = t.strip_prefix("incident=") {
                                    let (ty, hex) = v.split_once(':')
                                        .ok_or_else(|| anyhow::anyhow!("D1_AH_MISSION_STEPS: bad incident {v:?} (want TYPE:BODYHEX)"))?;
                                    let body = (0..hex.len()).step_by(2)
                                        .map(|k| hex.get(k..k + 2).and_then(|b| u8::from_str_radix(b, 16).ok()))
                                        .collect::<Option<Vec<u8>>>()
                                        .ok_or_else(|| anyhow::anyhow!("D1_AH_MISSION_STEPS: bad incident body {hex:?}"))?;
                                    incident = Some((ty.parse::<u32>()?, body));
                                } else {
                                    rest.push(t);
                                }
                            }
                            if next.is_some() && complete.is_none() {
                                anyhow::bail!("D1_AH_MISSION_STEPS line {line:?}: next= hands off a completion; the step needs complete=");
                            }
                            if let (Some(c), Some(n)) = (complete.as_mut(), next) {
                                let c: &mut d1_activity_host::state::StepCompletion = c;
                                c.next = Some(n);
                            }
                            let index: u16 = f[0].parse()?;
                            let when = d1_activity_host::state::StepWhen::parse(f[1])
                                .ok_or_else(|| anyhow::anyhow!("D1_AH_MISSION_STEPS: bad step time {:?} (want N, +N, @T|N, %S|N, ^G/K/I|N or !G:I,I,...|N; kill deadlines HOLD)", f[1]))?;
                            let group = parse_u32(f[2].to_string())
                                .ok_or_else(|| anyhow::anyhow!("D1_AH_MISSION_STEPS: bad sensor group {:?}", f[2]))?;
                            let region = match rest.first() {
                                Some(r) => Some(parse_u32(r.to_string())
                                    .ok_or_else(|| anyhow::anyhow!("D1_AH_MISSION_STEPS: bad region {r:?}"))?),
                                None => None,
                            };
                            let list = std::fs::read_to_string(d1_activity_host::sensor_list::listed_path(path, f[3]))
                                .map_err(|e| anyhow::anyhow!("D1_AH_MISSION_STEPS {}: {e}", f[3]))?;
                            let mut step_params = params.clone();
                            if step_params.authority.is_none() {
                                step_params.authority = d1_activity_host::generated::sensor_authority(Some(index));
                            }
                            let build = |team: i32| {
                                let p = d1_activity_host::sensor_list::params_for_list(&step_params, group, team, &list)
                                    .map_err(|e| anyhow::anyhow!("D1_AH_MISSION_STEPS {}: {e:#}", f[3]))?;
                                Ok::<_, anyhow::Error>(d1_activity_host::codec::SchemaCodec::build_sensor(&p)?)
                            };
                            let (team0, team_minus1) = (build(0)?, build(-1)?);
                            let personal = d1_activity_host::generated::named_frames(&step_params, group, &list);
                            tracing::info!(
                                "⭐ mission step: index {index} {when:?} -> {} ({} sensor clients){}",
                                f[3],
                                d1_activity_host::sensor_list::params_for_list(&params, group, 0, &list)?.clients.len(),
                                region.map(|r| format!(", region {r}")).unwrap_or_default()
                            );
                            mission_steps.entry(index).or_default().push(d1_activity_host::state::MissionStep {
                                when,
                                team0,
                                team_minus1,
                                personal,
                                region,
                                incident,
                                complete,
                                lifetime: d1_activity_host::sensor_list::listed_phase(&list),
                                results: match results {
                                    Some(p) if !p.is_file() => anyhow::bail!("D1_AH_MISSION_STEPS line {line:?}: no file {}", p.display()),
                                    p => p.map(|p| (group, p.to_string_lossy().into_owned())),
                                },
                            });
                        }
                    }
                    // ⭐ D1_AH_SCRIPTS=1 (script_bridge.rs): the activities in D1_AH_SCRIPTS_ACTIVITIES
                    // are driven by their own mission scripts through the sidecar. Off by default.
                    script_config = d1_activity_host::script_bridge::ScriptConfig::from_env(&params)
                        .map_err(|e| anyhow::anyhow!("{e}"))?
                        .map(|mut c| {
                            // stream O: the bridge's end-of-activity grants go to the store.
                            if let Some(f) = grant_forwarder.clone() {
                                c.rewards = std::sync::Arc::new(std::sync::Mutex::new(f));
                            }
                            c.leave_scenes_to_steps(|i| mission_steps.contains_key(&i));
                            std::sync::Arc::new(c)
                        });
                    if let Some(c) = &script_config {
                        tracing::info!("⭐ D1_AH_SCRIPTS=1 - scripted activities {c:?}");
                        // ⭐ D1_AH_SCRIPTS_START_PHASE (lab): the join serves the start phase's region.
                        let start_phase = d1_activity_host::script_bridge::start_phase_table();
                        for (i, region) in c.start_phase_regions(&start_phase) {
                            if let (Some(r), Some(w)) = (region, world_table.get_mut(&i)) {
                                w.start_region = Some(r);
                            }
                        }
                    }
                    // ── stream R hook ── D1_AH_CRUCIBLE=1 (pvp_wire.rs): Crucible matches driven by
                    // the clients' own reports, on each client's udt 5. Off by default.
                    if d1_activity_host::pvp_driver::enabled() {
                        let dir = match std::env::var_os(d1_activity_host::encounter_framework::KNOB) {
                            Some(v) if !v.is_empty() && v != "0" && v != "1" => std::path::PathBuf::from(v),
                            _ => d1_activity_host::encounter_framework::ActivityLibrary::default_dir(),
                        };
                        let path = dir.join("crucible.json");
                        let data: d1_activity_host::pvp::CrucibleData = serde_json::from_str(
                            &std::fs::read_to_string(&path).map_err(|e| anyhow::anyhow!("D1_AH_CRUCIBLE {}: {e}", path.display()))?,
                        )
                        .map_err(|e| anyhow::anyhow!("D1_AH_CRUCIBLE {}: {e}", path.display()))?;
                        let rewards: Option<std::sync::Arc<std::sync::Mutex<dyn d1_activity_host::rewards::ActivityRewards + Send>>> =
                            grant_forwarder.clone().map(|f| std::sync::Arc::new(std::sync::Mutex::new(f)) as _);
                        // The Director's playlists: each match is one entry of the launched one's list in the content.
                        let entries = d1_activity_host::playlist_entries::PlaylistEntries::load(&dir, &|h| data.playlist(h).is_some())
                            .map_err(|e| anyhow::anyhow!("D1_AH_CRUCIBLE {e}"))?;
                        tracing::info!("⭐ the Director's Crucible: {} playlists from the content's own lists", entries.len());
                        playlist_entries = std::sync::Arc::new(entries);
                        crucible_config = d1_activity_host::pvp_wire::CrucibleConfig::from_env(&params, std::sync::Arc::new(data), rewards)
                            .map_err(|e| anyhow::anyhow!("D1_AH_CRUCIBLE: {e}"))?
                            .map(std::sync::Arc::new);
                        if let Some(c) = &crucible_config {
                            tracing::info!("⭐ D1_AH_CRUCIBLE=1 - Crucible matches on the wire {c:?}");
                        }
                    }
                    // `clients GROUP PATH` control lines (D1_AH_CONTROL_FILE) build a frame the way a
                    // mission step does.
                    {
                        let params = params.clone();
                        control_builder = Some(d1_activity_host::state::ControlBuilder(std::sync::Arc::new(
                            move |group: u32, path: &str, team: i32, result| -> Result<Vec<u8>, String> {
                                let text = std::fs::read_to_string(path).map_err(|e| e.to_string())?;
                                let mut p = d1_activity_host::sensor_list::params_for_list(&params, group, team, &text)
                                    .map_err(|e| format!("{path}: {e:#}"))?;
                                if let Some(result) = result {
                                    result.apply(&mut p)?;
                                }
                                // On its own worker: the build runs off the tick and must not queue
                                // the host's per-tick encodes behind it (runs sense98, sense99).
                                d1_activity_host::codec::SchemaCodec::build_sensor_aside(&p).map_err(|e| e.to_string())
                            },
                        )));
                    }
                    match d1_activity_host::codec::SchemaCodec::build_sensor(&params) {
                        Ok(bytes) => {
                            tracing::info!(
                                "⭐⭐ D1_AH_SENSOR_PHASE={phase} - armed a udt-5 sensor_auth_update \
                                 ({} bytes, {} extra sensor clients) to write activity lifetime phase {phase} into \
                                 record+0x1AC (name {{hash {name_hash:#010x}, i8 {name_i8:#x}, sub \
                                 {name_sub}}}, gen {gen}). Sent ONCE after the instance reaches \
                                 Live. ⚠ synthetic-minimal: the post-pass dispatch is [U] until a \
                                 live watch on record+0x1AC confirms it, and gen MUST equal the \
                                 client's world+0x1D or the applier silently skips the frame.",
                                bytes.len(),
                                params.clients.len()
                            );
                            Some(bytes)
                        }
                        Err(e) => {
                            tracing::error!(
                                "⛔ D1_AH_SENSOR_PHASE={phase} set but the sensor frame could not \
                                 be built: {e}. Not arming - the run proceeds without it."
                            );
                            None
                        }
                    }
                }
                None => None,
            };

            // ⭐ `D1_AH_SENSOR_REPEAT_S`: re-send the armed sensor frame every N seconds instead of
            // once. The once-after-Live send lands during world load before the content record
            // exists and the applier drops it silently (task #4); repeating is how one copy
            // arrives after the world is resident. No effect unless the sensor is armed.
            let sensor_repeat_s: Option<u64> = std::env::var("D1_AH_SENSOR_REPEAT_S")
                .ok()
                .and_then(|v| v.parse().ok())
                .filter(|s| *s > 0);
            if let Some(s) = sensor_repeat_s {
                tracing::info!("udt-5 sensor repeat armed: every {s} s while Live");
            }
            if sensor_repeat_s.is_none() && d1_activity_host::social_ambient::enabled() {
                tracing::warn!(
                    "⚠ D1_AH_REEF_AMBIENT=1 needs D1_AH_SENSOR_REPEAT_S (the full list must repeat); \
                     it is not set, so the Reef's ambient life will never start"
                );
            }

            // ⭐ D1_AH_ACTIVITY_FOLLOW_FILE + D1_AH_ACTIVITY_TABLE: publish the activity the client
            // launched (the responder writes its hash from the kind-4 matchmaking key) instead of a
            // fixed index. The table is `index<TAB>hash` per row (`d1-activitytable.py`).
            // The launched hashes D1_AH_ACTIVITY_REMAP publishes as another activity (run fg2i).
            let mut remapped_hashes: std::collections::HashSet<u32> = std::collections::HashSet::new();
            // Index -> hash as the table has them: what a startup request's activity index is.
            let mut launched_hashes: std::collections::HashMap<u16, u32> = std::collections::HashMap::new();
            let activity_follow: Option<(std::path::PathBuf, std::collections::HashMap<u32, u16>)> =
                match (
                    std::env::var("D1_AH_ACTIVITY_FOLLOW_FILE").ok().filter(|s| !s.is_empty()),
                    std::env::var("D1_AH_ACTIVITY_TABLE").ok().filter(|s| !s.is_empty()),
                ) {
                    (Some(file), Some(table)) => {
                        let text = std::fs::read_to_string(&table)
                            .map_err(|e| anyhow::anyhow!("D1_AH_ACTIVITY_TABLE {table}: {e}"))?;
                        let mut map = std::collections::HashMap::new();
                        for line in text.lines().filter(|l| !l.starts_with('#') && !l.starts_with("index")) {
                            let mut f = line.split('\t');
                            let (Some(i), Some(h)) = (f.next(), f.next()) else { continue };
                            let h = h.trim();
                            let hash = match h.strip_prefix("0x") {
                                Some(x) => u32::from_str_radix(x, 16)?,
                                None => h.parse::<u32>()?,
                            };
                            let index = i.trim().parse::<u16>()?;
                            launched_hashes.insert(index, hash);
                            // First index wins: a hash listed twice keeps its lowest index.
                            map.entry(hash).or_insert(index);
                        }
                        // D1_AH_ACTIVITY_REMAP=from:to[,from:to]: publish index `to` when the client
                        // launched `from` (a diagnostic). The published index is the client's game mode,
                        // and with it the UI it loads: 165 → the Tower as a story stand-in runs under PvE
                        // UI, while index 0 is the Tower's own activity.
                        if let Ok(spec) = std::env::var("D1_AH_ACTIVITY_REMAP") {
                            for pair in spec.split(',').filter(|p| !p.trim().is_empty()) {
                                let (from, to) = pair.split_once(':').ok_or_else(|| {
                                    anyhow::anyhow!("D1_AH_ACTIVITY_REMAP: '{pair}' is not from:to")
                                })?;
                                let (from, to) = (from.trim().parse::<u16>()?, to.trim().parse::<u16>()?);
                                for (hash, index) in map.iter_mut().filter(|(_, v)| **v == from) {
                                    *index = to;
                                    remapped_hashes.insert(*hash);
                                }
                                tracing::warn!("⭐ activity follow: launched index {from} is published as {to} (D1_AH_ACTIVITY_REMAP)");
                            }
                        }
                        // D1_AH_NOWORLD_RESOLVE=1 (noworld.rs): a stub path for every activity whose row
                        // names no world; a playlist row is served as its first member with a world,
                        // as the remap above does. An explicit D1_AH_ACTIVITY_REMAP wins.
                        if d1_activity_host::noworld::knob_on() {
                            let worlds = std::env::var("D1_AH_WORLDS")
                                .map_err(|_| anyhow::anyhow!("D1_AH_NOWORLD_RESOLVE needs D1_AH_WORLDS"))?;
                            let playlists = std::env::var("D1_AH_PLAYLISTS")
                                .unwrap_or_else(|_| "ps4/fixtures/56578/activities/matchmaking-playlists.tsv".to_string());
                            let resolved = d1_activity_host::noworld::resolve_from(
                                std::path::Path::new(&worlds),
                                std::path::Path::new(&playlists),
                            )
                            .map_err(|e| anyhow::anyhow!("D1_AH_NOWORLD_RESOLVE: {e:#}"))?;
                            for r in resolved {
                                tracing::warn!("{}", r.line);
                                if let Some(to) = r.remap_to {
                                    if map.get(&r.hash) == Some(&r.index) {
                                        map.insert(r.hash, to);
                                        remapped_hashes.insert(r.hash);
                                    }
                                }
                            }
                        }
                        tracing::info!(
                            "⭐ activity follow armed: {} hashes from {table}, launched activity read from {file} on each join",
                            map.len()
                        );
                        Some((std::path::PathBuf::from(file), map))
                    }
                    (None, None) => None,
                    _ => anyhow::bail!("D1_AH_ACTIVITY_FOLLOW_FILE and D1_AH_ACTIVITY_TABLE go together"),
                };

            // D1_AH_STRIKE_PLAYLISTS=1: a launched playlist is served as one of its members.
            let strike_playlists = if activity_follow.is_some() && d1_activity_host::noworld::strike_playlists_on() {
                let worlds = std::env::var("D1_AH_WORLDS").map_err(|_| anyhow::anyhow!("D1_AH_STRIKE_PLAYLISTS needs D1_AH_WORLDS"))?;
                // The client's own lists, beside the matchmaker's table: sets do not run from the repository root.
                let dir = match (std::env::var("D1_AH_PLAYLISTS"), std::env::var("D1_AH_ACTIVITY_FRAMEWORK")) {
                    (Ok(p), _) if !p.is_empty() => std::path::PathBuf::from(p).with_file_name(""),
                    (_, Ok(dir)) if std::path::Path::new(&dir).is_dir() => dir.into(),
                    _ => "ps4/fixtures/56578/activities".into(),
                };
                let lists = d1_activity_host::playlist_entries::PlaylistEntries::load(&dir, &|_| true)
                    .map_err(|e| anyhow::anyhow!("D1_AH_STRIKE_PLAYLISTS: {e}"))?;
                let scripts = std::env::var("D1_SCRIPTS_DIR_FOR").unwrap_or_default();
                let served = move |now: u64| {
                    let p = d1_activity_host::noworld::strike_playlists_from(std::path::Path::new(&worlds), &lists, &scripts, now)
                        .map_err(|e| anyhow::anyhow!("D1_AH_STRIKE_PLAYLISTS: {e:#}"))?;
                    for (hash, members) in &p {
                        tracing::info!("playlist {hash:#010x}: served as one of {members:?}");
                    }
                    Ok::<_, anyhow::Error>(p)
                };
                // Made again when an event begins or ends: the Iron Temple or the Tower has another activity then.
                let now = d1_bap::modifier_weeks::now().unsigned_abs();
                let first = (d1_activity_host::playlist_entries::event_flags(now), served(now)?);
                Some((served, std::sync::Mutex::new(first)))
            } else {
                None
            };

            if d1_activity_host::state::public_ambient() {
                tracing::info!("⭐ D1_AH_PUBLIC_AMBIENT=1 - the patrols {:?} count as listed playlists", d1_activity_host::state::PATROL_PLAYLISTS);
            }

            // ── stream G ── D1_AH_PUBLIC_HOST=1: serve a connection whose join names a mission host
            // as that public region's own host (d1_activity_host::public_host), with the region
            // lists in D1_AH_PUBLIC_TABLE (default ps4/fixtures/56578/public/public-table.txt).
            // Off by default. Each connection must present its own id (D1_AH_DISTINCT_HOST_IDS=1).
            let public_host = if std::env::var("D1_AH_PUBLIC_HOST").is_ok_and(|v| v.trim() == "1") {
                let table = std::env::var("D1_AH_PUBLIC_TABLE")
                    .unwrap_or_else(|_| "ps4/fixtures/56578/public/public-table.txt".to_string());
                let mut lists = d1_activity_host::public_host::load_public_table(std::path::Path::new(&table))
                    .map_err(|e| anyhow::anyhow!("D1_AH_PUBLIC_TABLE: {e}"))?;
                // D1_AH_PUBLIC_GROW=1: each region's grown list, from the world tables (D1_AH_WORLDS).
                if d1_activity_host::public_host::grow_knob() {
                    match std::env::var("D1_AH_WORLDS") {
                        Ok(dir) => {
                            let worlds = d1_activity_host::generated::GeneratedWorlds::load(std::path::Path::new(&dir))
                                .map_err(|e| anyhow::anyhow!("D1_AH_PUBLIC_GROW: D1_AH_WORLDS {dir}: {e:#}"))?;
                            let added = d1_activity_host::public_host::add_unrecorded(&mut lists, &worlds);
                            d1_activity_host::public_host::add_lighthouse(&mut lists, &worlds);
                            let n = d1_activity_host::public_host::attach_grown(&mut lists, &worlds);
                            tracing::info!("⭐ D1_AH_PUBLIC_GROW=1 - {n} public lists have a grown list, {added} more are the world tables' own");
                        }
                        Err(_) => tracing::warn!("⚠ D1_AH_PUBLIC_GROW=1 needs D1_AH_WORLDS (the world tables); no list grows"),
                    }
                }
                // stream O: #319's entry-only frame (gen, no authority, init, the entries) through this
                // host's wire codec (d1-rsat under D1_RSAT_NATIVE=1, the client's own otherwise).
                let gen = std::env::var("D1_AH_SENSOR_GEN").ok().and_then(&parse_u32).unwrap_or(0) as u8;
                let started = Instant::now();
                let frames = d1_activity_host::public_host::PublicHost::build_frames(
                    &lists,
                    &d1_activity_host::public_host::entry_frame_encoder(codec.clone(), gen),
                );
                tracing::info!("public lists encoded as entry-only frames (gen {gen}) in {:?}", started.elapsed());
                let built = frames.values().filter(|f| f.is_ok()).count();
                tracing::info!("⭐ D1_AH_PUBLIC_HOST=1 - {} public lists from {table}, {built} frame(s) built", lists.len());
                if let Some(Err(e)) = frames.values().find(|f| f.is_err()) {
                    tracing::warn!("⚠ public lists not servable yet: {e}");
                }
                if !std::env::var("D1_AH_DISTINCT_HOST_IDS").is_ok_and(|v| v == "1") {
                    tracing::warn!("⚠ D1_AH_PUBLIC_HOST=1 without D1_AH_DISTINCT_HOST_IDS=1: every connection presents the mission host's id");
                }
                // The open world (events, loot, patrol, social spaces). stream O: with D1_AH_SCRIPTS=1
                // its bundles go to the script bridge (#319's BubbleScriptBridge), else the pending
                // stand-in (refuses, so no event starts); its rewards go to the store when the
                // forwarder is on, else they are logged.
                let bridge: std::sync::Arc<std::sync::Mutex<dyn d1_activity_host::public_events::BubbleScriptBridge + Send>> =
                    match script_config.clone() {
                        Some(c) => {
                            tracing::info!("⭐ public instances: bundles go to the script bridge (D1_AH_SCRIPTS=1)");
                            std::sync::Arc::new(std::sync::Mutex::new(d1_activity_host::script_bridge::ScriptBridge::new(c)))
                        }
                        None => std::sync::Arc::new(std::sync::Mutex::new(d1_activity_host::public_events::PendingBridge)),
                    };
                let rewards: std::sync::Arc<std::sync::Mutex<dyn d1_activity_host::open_world::ActivityRewards + Send>> =
                    match grant_forwarder.clone() {
                        Some(f) => std::sync::Arc::new(std::sync::Mutex::new(f)),
                        None => std::sync::Arc::new(std::sync::Mutex::new(d1_activity_host::open_world::LoggedRewards)),
                    };
                let services = d1_activity_host::public_host::OpenWorldServices { bridge, rewards };
                // stream O: a public instance publishes its world's PUBLIC checksum (D1_AH_WORLDS).
                let public_checksums = match std::env::var("D1_AH_WORLDS") {
                    Ok(dir) => {
                        let c = d1_activity_host::generated::read_public_checksums(std::path::Path::new(&dir))
                            .map_err(|e| anyhow::anyhow!("D1_AH_WORLDS {dir}: {e:#}"))?;
                        tracing::info!("⭐ public instances: {} worlds' PUBLIC checksums from {dir}", c.len());
                        c
                    }
                    Err(_) => {
                        tracing::info!("public instances: no D1_AH_WORLDS, so a public instance publishes the mission's checksum");
                        std::collections::HashMap::new()
                    }
                };
                // D1_AH_PUBLIC_AMBIENT=1 (default off): each public instance runs its region's ambient
                // bundles' scripts and serves the rows they change. Needs D1_AH_SCRIPTS=1 and D1_AH_PUBLIC_HOST=1.
                let ambient_factory: Option<d1_activity_host::public_host::AmbientFactory> =
                    if std::env::var("D1_AH_PUBLIC_AMBIENT").is_ok_and(|v| v.trim() == "1") {
                        match script_config.clone() {
                            Some(c) => {
                                tracing::info!("⭐ D1_AH_PUBLIC_AMBIENT=1 - public instances run their region's ambient scripts");
                                use d1_activity_host::event_times::{clock, coming, invasions, Lab, INVADED};
                                match Lab::from_env() {
                                    Some(lab) => tracing::warn!("⚠ LAB: public events in turn, not by the clock: {lab:?}"),
                                    None => {
                                        let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
                                        for (area, slot) in coming(now, 3600) {
                                            tracing::info!("public event at {} (in {} min): {}, {}", clock(slot.at), (slot.at - now) / 60, area.name, slot.kind);
                                        }
                                        for area in INVADED {
                                            let all: Vec<_> = (now / 3600..=now / 3600 + 1).flat_map(|h| invasions(area, h)).filter(|s| (now..now + 3600).contains(&s.at)).map(|s| clock(s.at)).collect();
                                            tracing::info!("the Taken in {}: {}", area.name, if all.is_empty() { "not in the next hour".to_string() } else { all.join(", ") });
                                        }
                                    }
                                }
                                Some(std::sync::Arc::new(move || d1_activity_host::script_bridge::ScriptBridge::new_ambient(c.clone())))
                            }
                            None => {
                                tracing::warn!("⚠ D1_AH_PUBLIC_AMBIENT=1 needs D1_AH_SCRIPTS=1; no ambient script runs");
                                None
                            }
                        }
                    } else {
                        None
                    };
                Some({
                    let host = d1_activity_host::public_host::PublicHost::new(
                        std::sync::Arc::new(frames),
                        std::sync::Arc::new(std::sync::Mutex::new(
                            d1_activity_host::public_registry::PublicRegistry::new(ah_id.wrapping_add(0x1000)),
                        )),
                    )
                    .with_open_world(&lists, services)
                    .with_public_checksums(public_checksums)
                    // F32: each joining client's own frame (the join grant, its player record).
                    .with_personal_frames(&lists, d1_activity_host::public_host::personal_frame_encoder(codec.clone(), gen))
                    // D1_AH_PUBLIC_GROW: with the knob off the grown lists are empty and nothing changes.
                    .with_grown(&lists);
                    match ambient_factory {
                        Some(f) => {
                            // Their chests and material nodes, from the same export as the patrols' (script_bridge.rs, `Patrols`).
                            use d1_activity_host::{open_world::Destination, public_host::ambient_world_of, world_loot};
                            let set = |k: &str| std::env::var(k).ok().filter(|d| !d.trim().is_empty());
                            let dir = set("D1_AH_PUBLIC_PATROL_CONTENT").or_else(|| set("D1_BUNDLES_DIR")).unwrap_or_default();
                            let worlds: Vec<_> = Destination::ALL.into_iter().map(ambient_world_of).collect();
                            let sites = world_loot::load(std::path::Path::new(&dir), &worlds).unwrap_or_else(|e| {
                                tracing::warn!("⚠ no chests or material nodes in the public areas: {e}");
                                Default::default()
                            });
                            match sites.values().map(|s| s.len()).sum::<usize>() {
                                0 => tracing::warn!(
                                    "⚠ no chests or material nodes in the public areas until {dir:?} has their <world>.places.json \
                                     (lab/script-runner/tools/worldexport.py); it is looked for whenever an area starts"
                                ),
                                n => tracing::info!("⭐ D1_AH_PUBLIC_AMBIENT=1 - {n} chests and material nodes in the public areas of {} worlds", sites.len()),
                            }
                            host.with_ambient_scripts(f).with_world_loot(dir.into())
                        }
                        None => host,
                    }
                })
            } else {
                None
            };
            // #1306: the Tower's cast is shared through the script bridge's handles.
            if std::env::var("D1_AH_SHARED_INSTANCES").is_ok_and(|v| v == "1") && script_config.is_none() {
                tracing::info!("D1_AH_SHARED_INSTANCES=1 without D1_AH_SCRIPTS=1: every member of a social space runs its NPCs");
            }
            let session_id = format!("d1ah-{ah_id:016x}");
            let rt = tokio::runtime::Builder::new_multi_thread().enable_all().build()?;
            rt.block_on(serve(
                AhBind::Listen(bind),
                move || {
                    let mut i = ActivityInstance::new(ah_id, session_id.clone(), Instant::now());
                    i.set_activity_name(activity.clone());
                    i.set_activity_index(activity_index);
                    let mut event_tower = None;
                    if let Some((file, map)) = activity_follow.clone() {
                        i.set_activity_follow(file, map);
                        i.set_launched_hashes(launched_hashes.clone());
                        if let Some((served, held)) = &strike_playlists {
                            let now = d1_bap::modifier_weeks::now().unsigned_abs();
                            let events = d1_activity_host::playlist_entries::event_flags(now);
                            let mut held = held.lock().unwrap_or_else(|e| e.into_inner());
                            if held.0 != events {
                                match served(now) {
                                    Ok(p) => *held = (events, p),
                                    Err(e) => tracing::warn!("⚠ the events changed, the playlists did not: {e:#}"),
                                }
                            }
                            event_tower = held.1.get(&d1_activity_host::tower_variants::PLAYLIST).and_then(|m| m.first().copied());
                            i.set_strike_playlists(held.1.clone());
                        }
                        i.set_playlist_entries(playlist_entries.clone());
                        i.set_activity_remaps(remapped_hashes.clone());
                    }
                    i.set_activity_checksum(activity_checksum);
                    i.set_bubble_count(bubble_count);
                    i.set_bubble_chosen(bubble_chosen.clone());
                    // ⭐ D1_AH_FOLLOW_PRIVATE_TARGET=1: the region record follows a target into a private
                    // slice set (its record carries the empty-name hash on a real index).
                    i.set_follow_private_target(std::env::var("D1_AH_FOLLOW_PRIVATE_TARGET").is_ok_and(|v| v.trim() == "1"));
                    i.set_spawn_transitions(std::env::var("D1_AH_SPAWN_TRANSITIONS").is_ok_and(|v| v.trim() == "1"));
                    if let Some((r, p, t)) = pah_region {
                        i.set_pah_region(r, p, t);
                    }
                    if let Some(bytes) = sensor_payload.clone() {
                        i.set_sensor_payload(bytes);
                        if let Some((a, b, set)) = sensor_team_frames.clone() {
                            i.set_sensor_team_frames(a, b, set);
                        }
                        let mut worlds = world_table.clone();
                        let xur = d1_activity_host::xur::now();
                        if let Some(his) = xur.and_then(|place| xur_worlds.get(place.name)) {
                            worlds.extend(his.clone());
                        }
                        if let Some((tower, index)) = event_towers.as_ref().zip(event_tower) {
                            match tower.world(index, xur) {
                                Ok(w) => worlds.extend(w.map(|w| (index, w))),
                                Err(e) => tracing::warn!("⚠ the event's Tower {index} without its people: {e:#}"),
                            }
                        }
                        i.set_world_table(worlds);
                        i.set_mission_steps(mission_steps.clone());
                        // ⭐ D1_AH_HOLD_STEPS_IN_SLICE_LOAD=1: hold due mission steps while the client loads
                        // a slice set; D1_AH_HOLD_STEPS_MAX_S (default 60) releases them if it never arrives.
                        if std::env::var("D1_AH_HOLD_STEPS_IN_SLICE_LOAD").is_ok_and(|v| v.trim() == "1") {
                            let max_s = std::env::var("D1_AH_HOLD_STEPS_MAX_S").ok()
                                .and_then(|v| v.trim().parse::<f32>().ok())
                                .and_then(|v| std::time::Duration::try_from_secs_f32(v).ok())
                                .unwrap_or(std::time::Duration::from_secs(60));
                            i.set_hold_steps_in_slice_load(Some(max_s));
                        }
                        if let Ok(path) = std::env::var("D1_AH_CONTROL_FILE") {
                            i.set_control_file(path.into());
                            if let Some(b) = control_builder.clone() {
                                i.set_control_builder(b);
                            }
                        }
                        // ⭐ D1_AH_TIME_BASE_MS=<ms>|now: the world clock base at blob +0x520.
                        if let Ok(v) = std::env::var("D1_AH_TIME_BASE_MS") {
                            let ms = if v.trim() == "now" {
                                std::time::SystemTime::now()
                                    .duration_since(std::time::UNIX_EPOCH)
                                    .map(|d| d.as_millis() as u64)
                                    .unwrap_or(0)
                            } else {
                                v.trim().parse().unwrap_or(0)
                            };
                            tracing::info!("⭐ D1_AH_TIME_BASE_MS={v} - serving world clock base {ms} ms at blob +0x520");
                            i.set_time_base_ms(ms);
                        }
                        // ⭐ D1_AH_WORLD_PERIOD_MS=<ms>: send udt 2 world_globals_state with this
                        // tick period (33.333 = the engine's 30 ticks/s).
                        if let Some(ms) = std::env::var("D1_AH_WORLD_PERIOD_MS").ok().and_then(|v| v.trim().parse::<f32>().ok()) {
                            tracing::info!("⭐ D1_AH_WORLD_PERIOD_MS={ms} - serving udt 2 world_globals_state");
                            i.set_world_period_ms(ms);
                        }
                        if let Some(s) = sensor_repeat_s {
                            i.set_sensor_repeat(std::time::Duration::from_secs(s));
                        }
                        // ⭐ D1_AH_SENSOR_STAMP=1: the live hosts' udt 5 framing - a 10 Hz stamp
                        // on every frame, init only on a world's full list, 3 s heartbeats
                        // (state::SensorStamp; notes/d1-live-speaker-timeline-2026-11-05.md).
                        if std::env::var("D1_AH_SENSOR_STAMP").is_ok_and(|v| v.trim() == "1") {
                            tracing::info!("⭐ D1_AH_SENSOR_STAMP=1 - udt 5 stamped at 10 Hz, init on full lists, 3 s heartbeats");
                            i.set_sensor_stamp();
                        }
                        if let Some((path, frames)) = sensor_phase_file.clone() {
                            i.set_sensor_phase_file(path, frames);
                        }
                        // D1_AH_SCRIPTS hook (script_bridge.rs).
                        if let Some(c) = script_config.clone() {
                            i.set_script_bridge(c);
                        } else if let Some(f) = grant_forwarder.clone() {
                            i.set_step_forwarder(f);
                        }
                        // ── stream R hook ── D1_AH_CRUCIBLE (pvp_wire.rs).
                        if let Some(c) = crucible_config.clone() {
                            i.set_crucible(c);
                        }
                    }
                    i.set_host_heartbeat(std::time::Duration::from_millis(heartbeat_ms));
                    // D1_AH_SLOT_HANDOVER=1: answer the client's entity-slot abandon (udt 25)
                    // and purge request (26) with 23 and 24, as the live host did.
                    i.set_slot_handover(std::env::var("D1_AH_SLOT_HANDOVER").is_ok_and(|v| v == "1"));
                    if let Some(p) = public_host.clone() {
                        i.set_public_host(p); // ── stream G ──
                    }
                    i
                },
                codec,
            ))
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// #1306: the hand table's Tower rows (lab-base) with full-game's authority table get the frames
    /// without it; its other worlds do not.
    #[test]
    fn the_tower_hand_rows_have_their_cast() {
        if let Err(e) = d1_oracle::codec::selected() {
            eprintln!("SKIP the_tower_hand_rows_have_their_cast: needs the owned eboot (D1_EBOOT): {e}");
            return;
        }
        std::env::set_var("D1_AH_SENSOR_AUTHORITY", "3,1,0");
        std::env::set_var("D1_AH_SENSOR_AUTHORITY_ACTIVITIES", "0,1,165");
        let path = concat!(env!("CARGO_MANIFEST_DIR"), "/../../../fixtures/56578/mission/world-table-cine-live.txt");
        let params = d1_oracle::sensor::SensorPhaseUpdate {
            gen: 0,
            name_hash: 0xC2DA_CAF7,
            name_i8: 0x10,
            name_sub: 3,
            phase: 3,
            tail: None,
            clients: Vec::new(),
            authority: None,
        };
        let text = std::fs::read_to_string(path).unwrap();
        let mut towers = Vec::new();
        for line in text.lines().map(|l| l.split('#').next().unwrap_or("").trim()).filter(|l| !l.is_empty()) {
            let index: u16 = line.split_whitespace().next().unwrap().parse().unwrap();
            if ![0, 1, 165].contains(&index) {
                continue;
            }
            let (index, world) = hand_row(path, line, &params, None).unwrap().unwrap();
            assert_eq!(world.cast.is_some(), index != 165, "activity {index}");
            if let Some(cast) = world.cast {
                assert_ne!(cast.team_minus1, world.team_minus1, "without the table");
                towers.push(index);
            }
        }
        assert_eq!(towers, [0, 1]);
    }
}
