// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! # Stream R: a Crucible match on each client's udt 5
//!
//! [`crate::pvp_driver`] keeps one match per instance. Each client of the instance has its own
//! activity-host connection and its own udt 5 stream, so each connection has a [`CrucibleConn`]:
//! it feeds the shared driver what its client reports, and sends its client what the driver
//! publishes, in order, through the same row table and wire codec the script bridge uses
//! ([`crate::rows::RowTable`], [`crate::row_encoders::CodecWorker`]):
//!
//! * **the world's full list first** (every row of the map's list, `init = 1`), with the match's
//!   current lifetime and scoreboard in it;
//! * then **one frame per publish**: each lifetime value in its own frame (1, 2, 3, 6, 7, 8), the
//!   final scoreboard in the frame before 6 (the results data `0xAB9B80` reads the UI store at 6,
//!   and the copy into it stops at 7);
//! * scoreboard deltas between lifetimes, collapsed to the latest while a frame is out;
//! * heartbeats after 3 s idle.
//!
//! The lifetime row is the map list's own (its group, kind 16, the list's sub), and the
//! scoreboard row is the list's kind-15 row; a list without one sends no scoreboard and says so.
//! `score_to_win` rides in the lifetime value's named-value list when
//! `D1_AH_CRUCIBLE_SCORE_TO_WIN` names the int type's tag ([`crate::scoreboard_rows`]).
//!
//! **Configuration** (all off by default; [`CrucibleConfig::from_env`]):
//!
//! | Knob | Meaning |
//! |---|---|
//! | `D1_AH_CRUCIBLE=1` | Turns it on (and shared instances, for the physics-host election) |
//! | `D1_AH_CRUCIBLE_ACTIVITIES` | The Crucible activity table: the script bridge's line grammar (`INDEX ACTIVITY GROUP LIST [world=W] [start=N] ...`) plus `playlist=HASH`. LIST may be `@generated` with `D1_AH_WORLDS` |
//! | `D1_AH_CRUCIBLE_PLAYLIST` | The playlist for a launch no formed match and no table line names |
//! | `D1_AH_CRUCIBLE_MATCHES` | A file of `crucible-match HOST PLAYLIST MAP PLAYERS [FIRETEAMS]` lines (stream H's `MatchFormed`, across the process boundary), polled |
//! | `D1_AH_CRUCIBLE_COLUMNS` | The scoreboard's column table ([`crate::scoreboard_rows::Columns`]) |
//! | `D1_AH_CRUCIBLE_SCORE_TO_WIN` | The int typed value's tag: send `score_to_win` (needs `D1_RSAT_NATIVE=1`; the client's codec has no int typed value registered) |
//! | `D1_AH_CRUCIBLE_COUNTDOWN_LIFETIME=0`, `_COUNTDOWN_MS`, `_REMATCH_MS`, `_TRIALS_TICKET` | [`crate::pvp_driver::DriverConfig`] |
//! | `D1_AH_CRUCIBLE_IS_FFA=1` | A free-for-all launch's activity state sets the client's `is_ffa` option (off by default) |
//! | `D1_AH_CRUCIBLE_PLAYER_TEAM` | One spawn team (player bundle A `+0x38`) for every player; unset: each player's match team |
//! | `D1_AH_PLAYLIST_ACTIVITIES` | Comma-separated activity indices (Private Match game types: Control = 401, ...). When the launched activity is one, the global activity state also names it at `+0x682` (entry 0 at `+0x684`), where the client takes the match mode from ([`crate::messages::GlobalActivityState::set_playlist`]). Unset: those bytes stay as they were |
//! | `D1_AH_OWN_RULES=1` | Any activity not on that list names no playlist (`0xFFFF` at `+0x682`), so the client takes its own mode, not activity 0's (the Tower's) |
//! | `D1_AH_WORLD_PERIOD_MS` | (main.rs) Also the rate of the match clock and the timer row; unset: 30 world ticks a second |

use std::collections::{HashMap, VecDeque};
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use crate::checkpoints::CharacterId;
use crate::messages::ClientMessage;
use crate::pvp_driver::{Member, Publish, SharedRegistry};
use crate::row_encoders::{lifetime_image, CodecDone, CodecJob, CodecWorker, KIND_SCOREBOARD, TAG_LIFETIME};
use crate::rows::{FramePlan, Row, RowKey, RowTable};
use crate::script_bridge::{CodecMaker, ScriptedActivity};
use crate::scoreboard_rows::{self, Columns};

/// A frame that would not encode is planned again after this.
const CODEC_BACKOFF: Duration = Duration::from_secs(3);

/// How many full lists a connection sends on its own timer, 10 s apart ([`FULL_RESEND_EVERY`]).
/// A list sent at the join arrives before the client has built its world and is dropped, and the
/// client sits in `activity:initial_slice_set_loading` (native run 20261213-022535). The client's
/// own cues (udt 17, udt 21) also ask for the full list, so this timer is the fallback. Seven is a
/// cap, not a measured value: 70 s covers the loads we saw (about 30 s), with room to spare, and
/// stops a connection whose client never loads from re-sending forever.
const FULL_RESEND_LIMIT: u64 = 7;
const FULL_RESEND_EVERY: Duration = Duration::from_secs(10);

/// World ticks a second: `1000 / D1_AH_WORLD_PERIOD_MS` (the period main.rs serves in udt 2
/// `world_globals_state`). Unset, 30: the client's rate in one native run (13 Dec 06:20: 700 ticks
/// shown as 23.3 s), not read from its code.
pub(crate) fn world_ticks_per_second() -> f64 {
    let period = std::env::var("D1_AH_WORLD_PERIOD_MS").ok().and_then(|v| v.trim().parse::<f64>().ok()).filter(|p| *p > 0.0);
    period.map_or(30.0, |p| 1000.0 / p)
}

/// The host's udt-5 stamps a second ([`RowTable::tick`] counts in 100 ms).
const STAMPS_PER_SECOND: f64 = 10.0;

/// One Crucible map in the activity table.
#[derive(Clone, Debug)]
pub struct CrucibleActivity {
    /// The map's world list, parsed as the script bridge parses its table.
    pub world: ScriptedActivity,
    /// The playlist a launch of this line plays when no formed match names one.
    pub playlist: Option<u32>,
}

impl CrucibleActivity {
    /// The kind-15 row of the map's list.
    pub fn scoreboard_key(&self) -> Option<RowKey> {
        self.world.rows.iter().map(|(k, _)| *k).find(|k| k.kind == KIND_SCOREBOARD)
    }

    /// Parse a table line: the script bridge's grammar plus `playlist=HASH`.
    pub fn parse(
        line: &str,
        base: &d1_oracle::sensor::SensorPhaseUpdate,
        read: &dyn Fn(&str) -> Result<String, String>,
        worlds: Option<&crate::generated::GeneratedWorlds>,
    ) -> Result<Self, String> {
        let mut playlist = None;
        let mut rest = Vec::new();
        for t in line.split_whitespace() {
            match t.strip_prefix("playlist=") {
                Some(v) => {
                    let n = v.strip_prefix("0x").map_or_else(|| v.parse::<u32>().ok(), |h| u32::from_str_radix(h, 16).ok());
                    playlist = Some(n.ok_or_else(|| format!("{line:?}: bad playlist"))?);
                }
                None => rest.push(t),
            }
        }
        let world = ScriptedActivity::parse_with(&rest.join(" "), base, read, worlds)?;
        Ok(Self { world, playlist })
    }
}

/// Everything `D1_AH_CRUCIBLE` configures; shared by every connection.
pub struct CrucibleConfig {
    pub registry: SharedRegistry,
    pub activities: HashMap<u16, CrucibleActivity>,
    /// The client's activity table (index → hash) for a map with no table line.
    pub hash_of_index: HashMap<u16, u32>,
    pub columns: Columns,
    pub codec: CodecMaker,
    /// Incident index → name hash (the 56578 catalogue).
    pub catalog: Arc<crate::incident_catalog::IncidentCatalog>,
    /// The lifetime image's tail, as the launch parameters give it.
    pub tail: Option<(u32, u32)>,
    pub gen: u8,
    /// `D1_AH_CRUCIBLE_PLAYLIST`.
    pub playlist: Option<u32>,
    /// `D1_AH_CRUCIBLE_MATCHES` and how far it has been read.
    pub matches_file: Option<(PathBuf, Mutex<u64>)>,
    /// The driver's clock starts here.
    pub epoch: Instant,
}

impl std::fmt::Debug for CrucibleConfig {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        let mut idx: Vec<_> = self.activities.keys().collect();
        idx.sort();
        f.debug_struct("CrucibleConfig").field("activities", &idx).field("playlist", &self.playlist).finish()
    }
}

impl CrucibleConfig {
    /// `D1_AH_CRUCIBLE=1`: the configuration, from the knobs above. `None` when off. `data` is the
    /// framework's `crucible.json`; `rewards` the host's one rewards trait.
    pub fn from_env(
        base: &d1_oracle::sensor::SensorPhaseUpdate,
        data: Arc<crate::pvp::CrucibleData>,
        rewards: Option<Arc<Mutex<dyn crate::rewards::ActivityRewards + Send>>>,
    ) -> Result<Option<Self>, String> {
        if !crate::pvp_driver::enabled() {
            return Ok(None);
        }
        let var = |k: &str| std::env::var(k).ok().filter(|v| !v.trim().is_empty());
        let mut activities = HashMap::new();
        if let Some(table) = var("D1_AH_CRUCIBLE_ACTIVITIES") {
            let table = table.trim().to_string();
            let text = std::fs::read_to_string(&table).map_err(|e| format!("D1_AH_CRUCIBLE_ACTIVITIES {table}: {e}"))?;
            let read = |entry: &str| {
                let path = crate::sensor_list::listed_path(&table, entry);
                std::fs::read_to_string(&path).map_err(|e| format!("{}: {e}", path.display()))
            };
            // `@generated` lists come from the generated world tables (stream E), as the bridge's.
            let worlds_dir = var("D1_AH_WORLDS").unwrap_or_else(|| "ps4/fixtures/56578/worlds".into());
            let worlds = crate::generated::GeneratedWorlds::load(std::path::Path::new(worlds_dir.trim())).ok();
            for line in text.lines() {
                let line = line.split('#').next().unwrap_or("").trim();
                if line.is_empty() {
                    continue;
                }
                let a = CrucibleActivity::parse(line, base, &read, worlds.as_ref())?;
                activities.insert(a.world.index, a);
            }
        }
        let num = |v: String| {
            let v = v.trim().to_string();
            v.strip_prefix("0x").map_or_else(|| v.parse::<u32>().ok(), |h| u32::from_str_radix(h, 16).ok())
        };
        let config = crate::pvp_driver::DriverConfig::from_vars(var);
        if config.score_to_win_tag.is_some() && !crate::native::enabled() {
            tracing::warn!(
                "⚠ D1_AH_CRUCIBLE_SCORE_TO_WIN without D1_RSAT_NATIVE=1: the client's codec has no int typed value registered, so a lifetime with score_to_win would not encode"
            );
        }
        let catalog = match var("D1_AH_SCRIPTS_INCIDENTS") {
            Some(path) => crate::incident_catalog::IncidentCatalog::load(std::path::Path::new(path.trim()))?,
            None => crate::incident_catalog::IncidentCatalog::built_in()?,
        };
        let shared = crate::pvp_driver::Shared::new(data, config, rewards);
        Ok(Some(Self {
            registry: crate::pvp_driver::MatchRegistry::shared(shared),
            activities,
            hash_of_index: crate::activity_driver::activity_table_from_env(),
            columns: Columns::from_env()?,
            codec: crate::script_bridge::ScriptConfig::host_codec(),
            catalog: Arc::new(catalog),
            tail: base.tail,
            gen: base.gen,
            playlist: var("D1_AH_CRUCIBLE_PLAYLIST").and_then(num),
            matches_file: var("D1_AH_CRUCIBLE_MATCHES").map(|p| (PathBuf::from(p.trim()), Mutex::new(0))),
            epoch: Instant::now(),
        }))
    }

    fn ms(&self, now: Instant) -> u64 {
        u64::try_from(now.saturating_duration_since(self.epoch).as_millis()).unwrap_or(u64::MAX)
    }

    /// The Crucible map an activity index is, if it is one.
    fn activity(&self, index: u16) -> Option<(u32, Option<&CrucibleActivity>)> {
        let a = self.activities.get(&index);
        let hash = a.map(|a| a.world.hash).filter(|h| *h != 0).or_else(|| self.hash_of_index.get(&index).copied())?;
        let reg = self.registry.lock().ok()?;
        let is_map = reg.config().data.maps.iter().any(|m| m.hash == hash);
        (a.is_some() || is_map).then_some((hash, a))
    }
}

/// ⭐ One connection's part in a Crucible match.
pub struct CrucibleConn {
    config: Arc<CrucibleConfig>,
    host: Option<u64>,
    me: Option<CharacterId>,
    activity: Option<CrucibleActivity>,
    scoreboard: Option<RowKey>,
    rows: RowTable,
    codec: Option<CodecWorker>,
    in_flight: Option<FramePlan>,
    retry_at: Option<Instant>,
    /// when the match's play (lifetime 3) began, for the HUD clock.
    play_at: Option<Instant>,
    /// when the match itself says play began (this connection may hear of it later).
    play_began: Option<Instant>,
    /// the last scoreboard state, sent again with the clock when play starts.
    last_board: Option<crate::pvp::ScoreboardState>,
    /// the match's map and playlist, for bots joining it.
    match_map: Option<(u32, Option<u32>)>,
    /// the world this connection was served and the activity it launched (state.rs sets both at the join).
    pub joined_world: Option<String>,
    pub launched_hash: Option<u32>,
    /// the served world's bubble count, for the physics host's authority grant (state.rs, at the join).
    pub world_bubbles: Option<usize>,
    /// the session's udt-5 stamp tick and when it was read.
    pub session_stamp: Option<(u32, Instant)>,
    /// when the full list goes out again (see `sensor_due`).
    full_resend_at: Option<Instant>,
    /// Which match (the driver's serial) and how far into its publishes this connection is.
    cursor: Option<(u64, usize)>,
    queue: VecDeque<Vec<Publish>>,
    identities: HashMap<String, [u8; 8]>,
    warned_no_board: bool,
    pub frames_sent: u64,
}

impl std::fmt::Debug for CrucibleConn {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("CrucibleConn").field("host", &self.host).field("me", &self.me).finish()
    }
}

impl CrucibleConn {
    pub fn new(config: Arc<CrucibleConfig>) -> Self {
        let gen = config.gen;
        Self {
            config,
            host: None,
            me: None,
            activity: None,
            scoreboard: None,
            rows: RowTable::new(gen),
            codec: None,
            in_flight: None,
            retry_at: None,
            full_resend_at: None,
            play_at: None,
            play_began: None,
            last_board: None,
            match_map: None,
            joined_world: None,
            launched_hash: None,
            world_bubbles: None,
            session_stamp: None,
            cursor: None,
            queue: VecDeque::new(),
            identities: HashMap::new(),
            warned_no_board: false,
            frames_sent: 0,
        }
    }

    /// Whether this connection serves a Crucible match (its udt 5 is this module's).
    pub fn active(&self) -> bool {
        self.host.is_some() && self.activity.is_some()
    }

    pub fn host(&self) -> Option<u64> {
        self.host
    }

    pub fn rows(&self) -> &RowTable {
        &self.rows
    }

    /// The playlist a launch plays, known before its match is joined: the launched hash if it is
    /// one, else (a Crucible map) the map line's or the configured one.
    pub fn launch_playlist(&self, launched: Option<u32>, activity_index: u16) -> Option<u32> {
        let known = |h: &u32| self.config.registry.lock().ok().is_some_and(|r| r.config().data.playlist(*h).is_some());
        launched.filter(known).or_else(|| {
            let (_, line) = self.config.activity(activity_index)?;
            line.and_then(|l| l.playlist).or(self.config.playlist)
        })
    }

    /// Whether `playlist_hash` plays a free-for-all mode.
    pub fn launched_is_ffa(&self, playlist_hash: u32) -> bool {
        let Ok(r) = self.config.registry.lock() else { return false };
        let data = &r.config().data;
        data.playlist(playlist_hash).and_then(|p| data.mode(&p.mode)).is_some_and(|m| m.is_ffa())
    }

    /// Every client message, after the instance answered it. `host` is the instance's host id
    /// (the shared instance's, under [`crate::group`]), `slot` this member's slot and
    /// `physics_host` whether this member is the elected physics host.
    pub fn on_client_message(&mut self, msg: &ClientMessage, host: u64, activity_index: u16, slot: Option<usize>, physics_host: bool, now: Instant) {
        let ms = self.config.ms(now);
        match msg {
            ClientMessage::JoinRequest { struct_image } => {
                use d1_oracle::activity_host::replicate_membership::{IDENTITY_SIZE, JOIN_REQUEST_IDENTITY, JOIN_REQUEST_PROPERTIES};
                let Some(id) = struct_image.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE) else { return };
                // a Private Match mode has no line of its own: the served world's line
                let found = self.config.activity(activity_index).or_else(|| {
                    let w = self.joined_world.as_deref()?;
                    let i = self.config.activities.iter().filter(|(_, a)| a.world.world == w).map(|(i, _)| *i).min()?;
                    tracing::info!("crucible: activity {activity_index} has no Crucible line; it plays on {w} (line {i})");
                    self.config.activity(i)
                });
                let Some((map, line)) = found else {
                    if self.host.take().is_some() {
                        tracing::info!("crucible: activity {activity_index} is not a Crucible map; this connection leaves its match");
                        self.leave(ms);
                    }
                    return;
                };
                let line = line.cloned();
                let fireteam = struct_image
                    .get(JOIN_REQUEST_PROPERTIES + 0xA0..JOIN_REQUEST_PROPERTIES + 0xA8)
                    .map_or(0, |b| u64::from_le_bytes(b.try_into().unwrap()));
                let character = crate::rewards::CharacterRef { identity: id.to_vec() };
                crate::rewards::remember_identity(&character);
                let member = Member::new(character, slot, fireteam);
                let me = member.id();
                if self.host.is_some_and(|h| h != host) {
                    self.leave(ms);
                }
                // the launched Private Match mode is the playlist when the Crucible data knows it
                let launched_mode = self.launched_hash.filter(|h| {
                    self.config.registry.lock().ok().is_some_and(|r| r.config().data.playlist(*h).is_some())
                });
                if let Some(h) = launched_mode {
                    tracing::info!("crucible: the launched playlist {h:#010x} is the match's mode");
                }
                let playlist = launched_mode.or(line.as_ref().and_then(|l| l.playlist)).or(self.config.playlist);
                self.poll_matches_file();
                let joined = self.config.registry.lock().map_err(|_| "the match registry is poisoned".to_string()).and_then(|mut r| {
                    r.join_as(host, map, playlist, member, launched_mode.is_some(), ms)?;
                    if physics_host {
                        if let Some(d) = r.get_mut(host) {
                            d.set_physics_host(Some(me));
                        }
                    }
                    Ok(())
                });
                if let Err(e) = joined {
                    tracing::warn!("⚠ crucible: host {host:#018x} activity {activity_index}: no match ({e}); served as before");
                    self.host = None;
                    return;
                }
                self.host = Some(host);
                self.me = Some(me);
                self.match_map = Some((map, playlist));
                match line {
                    Some(a) => {
                        self.scoreboard = a.scoreboard_key();
                        if self.scoreboard.is_none() && !self.warned_no_board {
                            self.warned_no_board = true;
                            tracing::warn!("crucible: activity {activity_index}'s list names no scoreboard (kind 15) row; the scoreboard is not sent");
                        }
                        let mut rows = a.world.rows.clone();
                        rows.retain(|(k, _)| *k != a.world.lifetime);
                        rows.push((a.world.lifetime, self.lifetime_row(a.world.lifetime_state, None)));
                        self.rows.load_world(rows, a.world.authority.clone().or_else(launch_authority).or_else(|| {
                            // The elected host runs the map; a guest is sent no grant.
                            let machine = crate::row_encoders::machine_of_identity(id).filter(|_| physics_host)?;
                            Some(d1_oracle::sensor::SensorAuthority::join_grant(machine, self.world_bubbles?))
                        }));
                        self.full_resend_at = Some(now + FULL_RESEND_EVERY);
                        self.activity = Some(a);
                    }
                    None => {
                        tracing::warn!("crucible: activity {activity_index} is a Crucible map with no line in D1_AH_CRUCIBLE_ACTIVITIES (no world list): the match runs, nothing is sent");
                        self.activity = None;
                    }
                }
                self.in_flight = None;
                self.cursor = None;
                self.queue.clear();
            }
            // the client's own cues that it (re)built its world: send everything again.
            ClientMessage::RequestStateRefresh { .. } | ClientMessage::ClientAuthoritativeDataUpdate { .. } if self.active() => {
                tracing::info!("crucible: client cue (state refresh / slice update): full list again");
                self.rows.request_full();
            }
            ClientMessage::Other { user_defined_type: 18, struct_image } => {
                let (Some(host), Some(me)) = (self.host, self.me) else { return };
                let n = struct_image.get(0..4).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()));
                let names: Vec<u32> = (0..n.min(25) as usize)
                    .filter_map(|k| struct_image.get(4 + 4 * k..8 + 4 * k).map(|b| u32::from_le_bytes(b.try_into().unwrap())))
                    .filter_map(|t| self.config.catalog.name_hash(t))
                    .collect();
                if let Ok(mut r) = self.config.registry.lock() {
                    // The dying player's game reports the kill, with both players in its body.
                    let died = names.contains(&crate::pvp_driver::incidents::PLAYER_DIED);
                    let killer = r.get(host).filter(|_| died).and_then(|d| d.members().map(|m| m.id()).find(|id| *id != me && crate::state::body_names(struct_image, *id)));
                    match killer {
                        Some(killer) => {
                            tracing::info!("crucible: {me:#x} was killed by {killer:#x}");
                            r.death(host, me, killer, ms);
                        }
                        None => r.report(host, me, &names, ms),
                    }
                }
            }
            _ => {}
        }
        if let (Some(host), Some(me), Ok(mut r)) = (self.host, self.me, self.config.registry.lock()) {
            if let Some(d) = r.get_mut(host) {
                if physics_host {
                    d.set_physics_host(Some(me));
                } else if d.physics_host() == Some(me) {
                    d.set_physics_host(None);
                }
            }
        }
    }

    /// This member's own game reported its player bundle (udt 6). `+0x38` is the team the game has
    /// the player on (56578 `0x409C06` writes it there), and the client spawns them only once the
    /// record it is served names the same one.
    pub fn player_rows_sensed(&self, rows: &[crate::script_bridge::PlayerRowSense]) {
        let (Some(host), Some(me), Some(a)) = (self.host, self.me, self.activity.as_ref()) else { return };
        let Ok(mut r) = self.config.registry.lock() else { return };
        let Some(d) = r.get_mut(host) else { return };
        let Some(key) = d.member(me).and_then(|m| player_row(&self.rows, a.world.lifetime.group, m.slot)) else { return };
        let team = rows.iter().rev().find(|s| (s.group, s.index) == (key.group, key.index)).and_then(|s| s.image.get(0x38..0x3C));
        if let Some(team) = team {
            d.set_team(me, i32::from_le_bytes(team.try_into().unwrap()));
        }
    }

    fn poll_matches_file(&self) {
        let Some((path, offset)) = &self.config.matches_file else { return };
        let (Ok(mut off), Ok(mut r)) = (offset.lock(), self.config.registry.lock()) else { return };
        *off = r.poll_formed_file(path, *off);
    }

    fn leave(&mut self, ms: u64) {
        if let (Some(host), Some(me)) = (self.host, self.me) {
            if let Ok(mut r) = self.config.registry.lock() {
                r.leave(host, me, ms);
            }
        }
        self.activity = None;
    }

    fn lifetime_row(&self, state: i8, score_to_win: Option<(u32, i32)>) -> Row {
        let mut image = lifetime_image(state, self.config.tail, None);
        if let Some((tag, v)) = score_to_win {
            if let Err(e) = scoreboard_rows::lifetime_with_options(&mut image, &[scoreboard_rows::named_int(scoreboard_rows::SCORE_TO_WIN, tag, v)]) {
                tracing::warn!("crucible: score_to_win not written: {e}");
            }
        }
        Row { has_a: true, has_b: false, a: Some((TAG_LIFETIME, image)), b: None }
    }

    /// Take the driver's new publishes into the queue: one group per lifetime, scoreboards
    /// collapsed to the latest in a run.
    fn pull(&mut self, now: Instant) {
        let (Some(host), true) = (self.host, self.activity.is_some()) else { return };
        self.poll_matches_file();
        let ms = self.config.ms(now);
        let Ok(mut r) = self.config.registry.lock() else { return };
        r.tick(host, ms);
        let Some(d) = r.get(host) else { return };
        for m in d.members() {
            if let Some(id) = scoreboard_rows::native_identity(&m.character.identity) {
                self.identities.insert(m.id().to_string(), id);
            }
        }
        if let Some(group) = self.activity.as_ref().map(|a| a.world.lifetime.group) {
            for m in d.members() {
                name_player(&mut self.rows, group, m);
            }
        }
        self.play_began = d.playing_since().map(|ms| self.config.epoch + Duration::from_millis(ms));
        let serial = d.serial();
        let new: Vec<Publish> = match self.cursor {
            Some((s, at)) if s == serial => d.published()[at.min(d.published().len())..].to_vec(),
            // A new match, or this connection's first look: the current state, as one group.
            _ => {
                self.queue.clear();
                self.play_at = None;
                self.queue.push_back(d.current());
                self.cursor = Some((serial, d.published().len()));
                Vec::new()
            }
        };
        if let Some((_, at)) = self.cursor.as_mut() {
            *at += new.len();
        }
        drop(r);
        for p in new {
            match p {
                Publish::Scoreboard(_) => match self.queue.back_mut() {
                    Some(g) if g.iter().all(|x| matches!(x, Publish::Scoreboard(_))) => *g = vec![p],
                    _ => self.queue.push_back(vec![p]),
                },
                Publish::Lifetime { .. } => self.queue.push_back(vec![p]),
            }
        }
    }

    /// Put one group's rows in the table.
    fn apply(&mut self, group: Vec<Publish>) {
        let Some(a) = self.activity.as_ref() else { return };
        let lifetime = a.world.lifetime;
        for p in group {
            match p {
                Publish::Lifetime { state, score_to_win } => {
                    if state == 3 && self.play_at.is_none() {
                        self.play_at = self.play_began.or_else(|| Some(Instant::now()));
                        if let (Some(key), Some(s)) = (self.scoreboard, self.last_board.clone()) {
                            let ids = &self.identities;
                            let mut image = scoreboard_rows::image(&s, &self.config.columns, &|k| ids.get(k).copied());
                            scoreboard_hud(&mut image, match_clock(self.play_at, self.host));
                            let has_b = self.rows.get(&key).is_some_and(|r| r.has_b);
                            let b = self.rows.get(&key).and_then(|r| r.b.clone());
                            self.rows.set(key, Row { has_a: true, has_b, a: Some((scoreboard_rows::TAG, image)), b });
                            tracing::info!("crucible: play started: scoreboard sent again with the match clock (host {:?})", self.host);
                        }
                        self.match_clock_row();
                    }
                    let row = self.lifetime_row(state, score_to_win);
                    self.rows.set(lifetime, row);
                }
                Publish::Scoreboard(s) => {
                    let Some(key) = self.scoreboard else { continue };
                    let ids = &self.identities;
                    let mut image = scoreboard_rows::image(&s, &self.config.columns, &|k| ids.get(k).copied());
                    scoreboard_hud(&mut image, match_clock(self.play_at, self.host));
                    self.last_board = Some(s.clone());
                    let has_b = self.rows.get(&key).is_some_and(|r| r.has_b);
                    let b = self.rows.get(&key).and_then(|r| r.b.clone());
                    self.rows.set(key, Row { has_a: true, has_b, a: Some((scoreboard_rows::TAG, image)), b });
                }
            }
        }
    }

    /// The next udt 5 frame for a Crucible connection, if one is due: the full list, a delta, or
    /// a heartbeat. Call it on every poll.
    pub fn sensor_due(&mut self, now: Instant) -> Option<Vec<u8>> {
        if !self.active() {
            return None;
        }
        self.pull(now);
        // a list sent before the client's world is built is dropped: re-send at 10 s steps.
        if self.full_resend_at.is_some_and(|t| now >= t) {
            if self.rows.full_frames < FULL_RESEND_LIMIT {
                self.rows.request_full();
                self.full_resend_at = Some(now + FULL_RESEND_EVERY);
            } else {
                self.full_resend_at = None;
            }
        }
        let mut frame = None;
        while let Some(done) = self.codec.as_mut().and_then(CodecWorker::poll) {
            match done {
                Ok(CodecDone::Frame(r)) => {
                    if let Some(plan) = self.in_flight.take() {
                        frame = frame.or(self.finish(plan, r, now));
                    }
                }
                Ok(CodecDone::Object(_)) => {}
                Err(e) => {
                    if let Some(plan) = self.in_flight.take() {
                        self.finish(plan, Err(e), now);
                    }
                    self.codec = None;
                    break;
                }
            }
        }
        if frame.is_some() {
            return frame;
        }
        let backing_off = self.retry_at.is_some_and(|t| now < t);
        if self.in_flight.is_none() && !backing_off {
            // Before the world's full list: everything queued is the current state. After it: one
            // group per frame, so each lifetime value lands on its own.
            if !self.rows.full_delivered() {
                while let Some(g) = self.queue.pop_front() {
                    self.apply(g);
                }
            } else if self.rows.dirty_len() == 0 {
                if let Some(g) = self.queue.pop_front() {
                    self.apply(g);
                }
            }
            if let Some(plan) = self.rows.plan() {
                let codec = self.codec.get_or_insert_with(|| (self.config.codec)());
                codec.submit(CodecJob::Frame(plan.clone()));
                self.in_flight = Some(plan);
                if let Some(Ok(CodecDone::Frame(r))) = self.codec.as_mut().and_then(CodecWorker::poll) {
                    let plan = self.in_flight.take().expect("just set");
                    if let Some(f) = self.finish(plan, r, now) {
                        return Some(f);
                    }
                }
            }
        }
        self.rows.heartbeat_due(now)
    }

    fn finish(&mut self, plan: FramePlan, result: Result<crate::row_encoders::EncodedFrame, String>, now: Instant) -> Option<Vec<u8>> {
        let fail = |this: &mut Self, plan: FramePlan, e: String| {
            tracing::warn!("crucible udt 5 {} not sent: {e}", if plan.full { "full list" } else { "delta" });
            this.rows.failed(plan);
            this.retry_at = Some(now + CODEC_BACKOFF);
            None
        };
        match result {
            Ok(mut f) => {
                let stamp = self.rows.tick(now);
                match self.rows.stamp_at(&mut f.bytes, f.stamp_bit, plan.init, stamp) {
                    Ok(()) => {
                        self.rows.sent(&plan, now);
                        self.retry_at = None;
                        self.frames_sent += 1;
                        if plan.full { tracing::info!("crucible: udt 5 full list #{} sent ({} rows)", self.rows.full_frames, plan.entries.len()); }
                        Some(f.bytes)
                    }
                    Err(e) => fail(self, plan, e),
                }
            }
            Err(e) => fail(self, plan, e),
        }
    }
}

/// the launch's `D1_AH_SENSOR_AUTHORITY=<machine>[,<seq>[,<applied>]]`, as main.rs does.
fn launch_authority() -> Option<d1_oracle::sensor::SensorAuthority> {
    crate::generated::sensor_authority(None)
}

/// `D1_AH_CRUCIBLE_PLAYER_TEAM`: one spawn team for every player, for a lab run.
pub(crate) fn forced_team() -> Option<i32> {
    std::env::var("D1_AH_CRUCIBLE_PLAYER_TEAM").ok()?.trim().parse().ok()
}

/// The record of the player at `slot`: `group`'s kind-12 rows in order, the lowest sub being slot 0.
fn player_row(rows: &RowTable, group: u32, slot: Option<usize>) -> Option<RowKey> {
    let first = player_rows(rows, group).min()?;
    Some(RowKey { group, kind: crate::row_encoders::KIND_PLAYER_BUNDLE, index: first + slot.unwrap_or(0) as i16 })
}

/// The indices of `group`'s player records: one for each seat of the match.
fn player_rows(rows: &RowTable, group: u32) -> impl Iterator<Item = i16> + '_ {
    rows.rows().map(|(k, _)| k).filter(move |k| k.group == group && k.kind == crate::row_encoders::KIND_PLAYER_BUNDLE).map(|k| k.index)
}

/// The player bundle's A `+0x49` (i8, beside the key): the side the Guardian's body spawns on.
/// 56578 compares two bodies' sides to tell friend from enemy; 0, every mission player's, is one
/// side for all, and the Crucible's are [`scoreboard_rows::CRUCIBLE_TEAM_BASE`] + the team.
const PLAYER_SIDE: usize = 0x49;

/// Name one member on their player bundle, the record the client waits for before it spawns them:
/// [`player_row`] at the member's slot, with the member's match team at A `+0x38`. Every client is sent every member's record; one who left is put back to
/// the default. A list whose own group has no such record is left alone.
/// ⚠ A free-for-all member has no match team and is given their slot as one: a stand-in.
fn name_player(rows: &mut RowTable, group: u32, m: &Member) {
    use crate::row_encoders as re;
    let slot = m.slot.unwrap_or(0);
    let Some(key) = player_row(rows, group, m.slot) else { return };
    let (Some(player), Some(mut row)) = (re::player_key_of_identity(&m.character.identity), rows.get(&key).cloned()) else { return };
    let named = row.a.as_ref().is_some_and(|(_, v)| v.get(0x40..0x48) == Some(&player[..]));
    if !m.present {
        if named {
            rows.reset(key);
        }
        return;
    }
    let mut image = re::player_bundle_image(player, true);
    let team = m.side();
    image[0x38..0x3C].copy_from_slice(&team.to_le_bytes());
    image[PLAYER_SIDE] = (scoreboard_rows::CRUCIBLE_TEAM_BASE + team as i8) as u8;
    row.has_a = true;
    row.a = Some((re::TAG_PLAYER_BUNDLE, image));
    if rows.set(key, row) {
        tracing::info!("crucible: player bundle {key} names the player at slot {slot} (team {team})");
    }
}

/// The match clock's value: world ticks since play started and the host id, once both are known.
fn match_clock(play_at: Option<Instant>, host: Option<u64>) -> Option<(i32, u64)> {
    let (at, h) = (play_at?, host?);
    let ticks = (at.elapsed().as_secs_f64() * world_ticks_per_second()).min(f64::from(i32::MAX)) as i32;
    Some((ticks, h))
}

/// What the top HUD needs from a scoreboard image ([`scoreboard_rows`] has the layout and where
/// each field was read): every team row active, team ids moved to the Crucible ids (16..), and
/// the match clock when `clock` is known. Nothing else in the image changes.
fn scoreboard_hud(b: &mut [u8], clock: Option<(i32, u64)>) {
    use scoreboard_rows as sr;
    if b.len() < sr::SIZE {
        return;
    }
    let n = i32::from_le_bytes(b[sr::TEAM_COUNT..sr::TEAM_COUNT + 4].try_into().unwrap()).clamp(0, sr::TEAM_CAPACITY as i32) as usize;
    for i in 0..n {
        let t = sr::TEAM_ROWS + sr::TEAM_STRIDE * i;
        let id = b[t + sr::TEAM_ID] as i8;
        if (0..sr::CRUCIBLE_TEAM_BASE).contains(&id) {
            b[t + sr::TEAM_ID] = (id + sr::CRUCIBLE_TEAM_BASE) as u8;
        }
        b[t + sr::TEAM_ACTIVE] = 1;
    }
    if let Some((ticks, host)) = clock {
        b[sr::CLOCK_TICKS..sr::CLOCK_TICKS + 4].copy_from_slice(&ticks.to_le_bytes());
        b[sr::CLOCK_HOST..sr::CLOCK_HOST + 8].copy_from_slice(&host.to_le_bytes());
    }
}

/// The timer value (`0x80800AB3`, 36 bytes) of a frame group's kind-17 row. 56578 eboot
/// addresses, unverified; the layout is read from the code that evaluates it, `0x52D2D0`:
/// time left = base + offset - clamp(offset + round((now - start) x rate), min, max), divided by
/// the world rate. The HUD's time text takes it from the activity lifetime's first linked timer
/// (`0x50CA50` -> `0x51E260`; poked once to 125, it showed 2:06). `now` is the client's world-clock
/// tick, set from each udt-5 frame's stamp (`0x6A2910`), so `start` is a host stamp and `rate`
/// turns stamps into world ticks. `+0x1C` (a bool) and `+0x20` (an i32) are left 0: meaning open.
mod timer {
    pub const LEN: usize = 36;
    pub const RUNNING: usize = 0x0;
    pub const MIN: usize = 0x4;
    pub const MAX: usize = 0x8;
    pub const OFFSET: usize = 0xC;
    pub const BASE: usize = 0x10;
    pub const START: usize = 0x14;
    pub const RATE: usize = 0x18;
}

/// A running timer image counting down `left` world ticks from host stamp `start`.
fn timer_image(left: i32, start: u32, rate: f32) -> Vec<u8> {
    let mut img = vec![0u8; timer::LEN];
    img[timer::RUNNING] = 1;
    img[timer::MIN..timer::MIN + 4].copy_from_slice(&0i32.to_le_bytes());
    img[timer::MAX..timer::MAX + 4].copy_from_slice(&left.to_le_bytes());
    img[timer::OFFSET..timer::OFFSET + 4].copy_from_slice(&0i32.to_le_bytes());
    img[timer::BASE..timer::BASE + 4].copy_from_slice(&left.to_le_bytes());
    img[timer::START..timer::START + 4].copy_from_slice(&start.to_le_bytes());
    img[timer::RATE..timer::RATE + 4].copy_from_slice(&rate.to_le_bytes());
    img
}

impl CrucibleConn {
    /// a bot (a lab bot with no console, crucible-bot-join in the control file) joins this connection's match as a member.
    pub fn bot_join(&mut self, character: u64, fireteam: u64, now: Instant) {
        let (Some(host), Some((map, playlist))) = (self.host, self.match_map) else {
            tracing::warn!("crucible: bot {character:#x} cannot join: this connection is in no match");
            return;
        };
        let mut identity = vec![0u8; 40];
        identity[0..8].copy_from_slice(b"cbbot\0\0\0");
        identity[0x18..0x20].copy_from_slice(&character.to_le_bytes());
        identity[0x20..0x28].copy_from_slice(&fireteam.to_le_bytes());
        // Without a slot of its own every bot was named on the record of slot 0, the player's: their name and team changed there
        // with each list (27 Dec, seen in a Skirmish).
        let seats = self.activity.as_ref().map_or(0, |a| player_rows(&self.rows, a.world.lifetime.group).count());
        let ms = self.config.ms(now);
        let r = self.config.registry.lock().map_err(|_| "the match registry is poisoned".to_string()).and_then(|mut r| {
            let slot = r.seat_for(host, character, seats);
            r.join(host, map, playlist, Member::new(crate::rewards::CharacterRef { identity }, slot, fireteam), ms)
        });
        match r {
            Ok(()) => tracing::info!("crucible: bot {character:#x} joins host {host:#018x} (fireteam {fireteam:#x})"),
            Err(e) => tracing::warn!("crucible: bot {character:#x} could not join: {e}"),
        }
    }

    /// this table's stamps count from the session's stamp origin.
    pub fn align_stamp(&mut self, tick: u32, at: Instant) {
        self.rows.align_to(tick, at);
    }

    /// the match's time left on the frame group's timer row.
    fn match_clock_row(&mut self) {
        use crate::row_encoders as re;
        let (Some(host), Some(a)) = (self.host, self.activity.as_ref()) else { return };
        let group = a.world.lifetime.group;
        let Some(key) = self.rows.rows().map(|(k, _)| *k).filter(|k| k.group == group && k.kind == re::KIND_TIMER).min_by_key(|k| k.index) else {
            tracing::warn!("crucible: the frame group {group:#x} has no timer row (kind 17): no match clock on screen");
            return;
        };
        let now = Instant::now();
        let ms = self.config.ms(now);
        let ends = self.config.registry.lock().ok().and_then(|r| match r.get(host).map(|d| d.phase().clone()) {
            Some(crate::pvp::MatchPhase::Playing { ends_at, .. }) => ends_at,
            _ => None,
        });
        let Some(ends) = ends else {
            tracing::info!("crucible: the match has no time limit: the timer row stays as it is");
            return;
        };
        // base/max are world ticks; start is the host stamp now; rate turns stamps into world ticks.
        // In one native run (13 Dec 07:30) rate 1 ran the countdown at a third of game time and
        // rate 3 at one second a second.
        let per_s = world_ticks_per_second();
        let left = (ends.saturating_sub(ms) as f64 / 1000.0 * per_s).min(f64::from(i32::MAX)) as i32;
        let start = match self.session_stamp {
            Some((t, at)) => t + (now.saturating_duration_since(at).as_millis() / 100) as u32,
            None => self.rows.tick(now),
        };
        let rate = (per_s / STAMPS_PER_SECOND) as f32;
        let img = timer_image(left, start, rate);
        self.rows.set(key, Row { has_a: true, has_b: false, a: Some((re::TAG_TIMER, img)), b: None });
        tracing::info!("crucible: match clock: timer row {key} counts down {left} world ticks from stamp {start} at rate {rate}");
    }

    /// a bot reports incidents (56578 incident indices), as its console's udt 18 would.
    pub fn bot_report(&mut self, character: u64, incidents: &[u32], now: Instant) {
        let Some(host) = self.host else { return };
        let names: Vec<u32> = incidents.iter().filter_map(|t| self.config.catalog.name_hash(*t)).collect();
        let ms = self.config.ms(now);
        if let Ok(mut r) = self.config.registry.lock() {
            r.report(host, character, &names, ms);
        }
        tracing::info!("crucible: bot {character:#x} reports {incidents:?}");
    }
}

impl Drop for CrucibleConn {
    fn drop(&mut self) {
        let ms = self.config.ms(Instant::now());
        self.leave(ms);
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::pvp_driver::tests::{data, identity, playlist_of};
    use crate::pvp_driver::{incidents, DriverConfig, MatchRegistry, Shared};
    use crate::rewards::{ActivityOutcome, ActivityRewards, CharacterRef, RecordingRewards};
    use crate::row_encoders::{EncodedFrame, KIND_LIFETIME};

    const GROUP: u32 = 0x5A5A_0001;
    const LIST: &str = "@authority 13
@phase 0
0x5a5a0001 0xf 0 1 0
0x5a5a0001 0x6 0 1 0
";

    fn base() -> d1_oracle::sensor::SensorPhaseUpdate {
        d1_oracle::sensor::SensorPhaseUpdate { gen: 0, name_hash: GROUP, name_i8: KIND_LIFETIME, name_sub: 3, phase: 0, tail: None, clients: Vec::new(), authority: None }
    }

    #[derive(Default)]
    struct Wire {
        /// Each frame's plan, per connection.
        frames: Vec<(usize, FramePlan)>,
    }

    fn recording(wire: Arc<Mutex<Wire>>, conn: usize) -> CodecMaker {
        Arc::new(move || {
            let wire = wire.clone();
            CodecWorker::inline(Box::new(move |job| match job {
                CodecJob::Frame(plan) => {
                    wire.lock().unwrap().frames.push((conn, plan.clone()));
                    let mut bytes = d1_oracle::sensor::heartbeat_frame(plan.gen, 0);
                    bytes.push(plan.entries.len() as u8);
                    CodecDone::Frame(Ok(EncodedFrame { bytes, stamp_bit: 9 }))
                }
                CodecJob::Object { .. } => CodecDone::Object(Err("no objects".into())),
            }))
        })
    }

    /// A map with its world line, a playlist of `mode`, and a recording codec per connection.
    struct Bench {
        registry: SharedRegistry,
        rewards: Arc<Mutex<RecordingRewards>>,
        wire: Arc<Mutex<Wire>>,
        map: u32,
        epoch: Instant,
        line: CrucibleActivity,
    }

    impl Bench {
        fn new(mode: &str, flavour: Option<&str>, config: DriverConfig) -> Self {
            let d = data();
            let mut maps: Vec<u32> = d.maps.iter().map(|m| m.hash).collect();
            maps.sort_unstable();
            let map = maps[0];
            let playlist = playlist_of(&d, mode, flavour);
            let rewards = Arc::new(Mutex::new(RecordingRewards::default()));
            let r: Arc<Mutex<dyn ActivityRewards + Send>> = rewards.clone();
            let registry = MatchRegistry::shared(Shared::new(d, config, Some(r)));
            let line = CrucibleActivity::parse(&format!("470 crucible_map {GROUP:#x} list.txt hash={map:#x} playlist={playlist:#x}"), &base(), &|_| Ok(LIST.to_string()), None).unwrap();
            Self { registry, rewards, wire: Arc::new(Mutex::new(Wire::default())), map, epoch: Instant::now(), line }
        }

        fn conn(&self, n: usize) -> CrucibleConn {
            let catalog = crate::incident_catalog::IncidentCatalog::load(
                &std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578/incidents-56578.tsv"),
            )
            .unwrap();
            let config = CrucibleConfig {
                registry: self.registry.clone(),
                activities: [(470u16, self.line.clone())].into_iter().collect(),
                hash_of_index: HashMap::new(),
                columns: Columns::crucible(),
                codec: recording(self.wire.clone(), n),
                catalog: Arc::new(catalog),
                tail: None,
                gen: 0,
                playlist: None,
                matches_file: None,
                epoch: self.epoch,
            };
            CrucibleConn::new(Arc::new(config))
        }

        fn at(&self, ms: u64) -> Instant {
            self.epoch + Duration::from_millis(ms)
        }
    }

    fn join_request(c: &CharacterRef, fireteam: u64) -> ClientMessage {
        use d1_oracle::activity_host::replicate_membership::{IDENTITY_SIZE, JOIN_REQUEST_IDENTITY, JOIN_REQUEST_PROPERTIES};
        let mut image = vec![0u8; JOIN_REQUEST_PROPERTIES + 0x100];
        image[JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE].copy_from_slice(&c.identity);
        image[JOIN_REQUEST_PROPERTIES + 0xA0..JOIN_REQUEST_PROPERTIES + 0xA8].copy_from_slice(&fireteam.to_le_bytes());
        ClientMessage::JoinRequest { struct_image: image }
    }

    /// A udt 18 naming these incidents by their 56578 index.
    fn incident(indices: &[u32]) -> ClientMessage {
        let mut image = vec![0u8; crate::completion::ENVELOPE_SIZE];
        image[0..4].copy_from_slice(&(indices.len() as u32).to_le_bytes());
        for (k, i) in indices.iter().enumerate() {
            image[4 + 4 * k..8 + 4 * k].copy_from_slice(&i.to_le_bytes());
        }
        ClientMessage::Other { user_defined_type: 18, struct_image: image }
    }

    /// [`incident`] with `players` named in its body, from an odd bit as the live bodies do.
    fn incident_naming(indices: &[u32], players: &[u64]) -> ClientMessage {
        let ClientMessage::Other { user_defined_type, mut struct_image } = incident(indices) else { unreachable!() };
        struct_image[0xD4..0xD8].copy_from_slice(&100u32.to_le_bytes());
        for (i, p) in players.iter().enumerate() {
            for (k, b) in (u128::from(*p) << 61).to_be_bytes().iter().enumerate() {
                struct_image[0xD8 + 20 * i + k] = *b;
            }
        }
        ClientMessage::Other { user_defined_type, struct_image }
    }

    const KILL_CHAIN: [u32; 2] = [734, 1825];
    const DIED: [u32; 1] = [2079];
    const HOST: u64 = 0xD1A0_0000_0000_0042;

    /// Poll every connection from `from` to `to` ms in 100 ms steps.
    fn run(b: &Bench, conns: &mut [CrucibleConn], from: u64, to: u64) {
        let mut t = from;
        while t <= to {
            for c in conns.iter_mut() {
                c.sensor_due(b.at(t));
            }
            t += 100;
        }
    }

    fn lifetime_of(plan: &FramePlan, key: RowKey) -> Option<i8> {
        plan.entries.iter().find(|(k, _)| *k == key).and_then(|(_, r)| r.a.as_ref()).map(|(_, i)| i[0] as i8)
    }

    /// The lifetimes conn `n`'s frames carried, in order (repeats in a full list dropped).
    fn lifetimes(w: &Wire, n: usize, key: RowKey) -> Vec<i8> {
        let mut v: Vec<i8> = Vec::new();
        for (c, p) in &w.frames {
            if *c == n {
                if let Some(l) = lifetime_of(p, key) {
                    if v.last() != Some(&l) {
                        v.push(l);
                    }
                }
            }
        }
        v
    }

    fn board_of(plan: &FramePlan, key: RowKey) -> Option<Vec<u8>> {
        plan.entries.iter().find(|(k, _)| *k == key).and_then(|(_, r)| r.a.as_ref()).map(|(_, i)| i.clone())
    }

    fn f32_at(b: &[u8], at: usize) -> f32 {
        f32::from_le_bytes(b[at..at + 4].try_into().unwrap())
    }

    fn i32_at(b: &[u8], at: usize) -> i32 {
        i32::from_le_bytes(b[at..at + 4].try_into().unwrap())
    }

    /// ⭐ A whole synthetic Control match through four fake clients: join, countdown, kills and
    /// deaths reported by the consoles, zone captures, the score limit, results, post-game,
    /// rematch; every frame's lifetime in order; the final board before 6; one grant each.
    #[test]
    fn a_whole_control_match_through_fake_clients() {
        let b = Bench::new("control", None, DriverConfig::default());
        let lifetime = b.line.world.lifetime;
        let board = b.line.scoreboard_key().expect("the list's kind-15 row");
        let mut conns: Vec<CrucibleConn> = (0..4).map(|n| b.conn(n)).collect();
        let ids: Vec<CharacterRef> = (1..=4).map(|n| identity(n, if n <= 2 { 11 } else { 22 })).collect();
        // The formed match: four players, two fireteams.
        b.registry.lock().unwrap().formed(crate::pvp_driver::MatchSetup {
            host: HOST,
            map: b.map,
            playlist: b.line.playlist.unwrap(),
            expected_players: Some(4),
            fireteams: vec![11, 22],
        });
        for (n, c) in conns.iter_mut().enumerate() {
            c.on_client_message(&join_request(&ids[n], if n < 2 { 11 } else { 22 }), HOST, 470, Some(n), n == 0, b.at(0));
            assert!(c.active());
        }
        {
            let r = b.registry.lock().unwrap();
            let d = r.get(HOST).unwrap();
            assert_eq!(d.physics_host(), Some(crate::pvp_driver::tests::id(1)), "the first member is the physics host");
            let team = |n: u64| d.member(crate::pvp_driver::tests::id(n)).unwrap().team;
            assert_eq!(team(1), team(2), "a fireteam stays together");
            assert_eq!(team(3), team(4));
            assert_ne!(team(1), team(3));
            assert_eq!(d.lifetime(), 2, "four joined: the countdown");
        }
        run(&b, &mut conns, 0, 9_900);
        run(&b, &mut conns, 10_000, 10_500);
        assert_eq!(b.registry.lock().unwrap().get(HOST).unwrap().lifetime(), 3, "play");
        // Players 1 and 2 (team A) kill 3 and 4 over and over; 3 captures a zone once.
        let mut t = 11_000;
        let mut ended_at = None;
        for k in 0..200u64 {
            let (killer, victim) = if k % 2 == 0 { (0, 2) } else { (1, 3) };
            conns[killer].on_client_message(&incident(&KILL_CHAIN), HOST, 470, Some(killer), killer == 0, b.at(t));
            conns[victim].on_client_message(&incident(&DIED), HOST, 470, Some(victim), false, b.at(t + 200));
            if k == 3 {
                conns[2].on_client_message(&incident(&[774, 1338]), HOST, 470, Some(2), false, b.at(t + 300));
            }
            run(&b, &mut conns, t, t + 900);
            t += 1_000;
            if b.registry.lock().unwrap().get(HOST).unwrap().lifetime() >= 6 {
                ended_at = Some(t);
                break;
            }
        }
        let ended_at = ended_at.expect("the score limit ends the match");
        {
            let r = b.registry.lock().unwrap();
            let d = r.get(HOST).unwrap();
            let res = d.result().unwrap();
            let winner = d.member(crate::pvp_driver::tests::id(1)).unwrap().team;
            assert_eq!(res.winning_team, winner);
            let limit = d.mode().score_limit.unwrap();
            assert!(res.team_scores[&winner.unwrap()] >= limit);
            let loser = d.member(crate::pvp_driver::tests::id(3)).unwrap().team.unwrap();
            assert_eq!(res.team_scores[&loser], 200.0, "one zone (stand-in 200 points)");
            assert_eq!(d.grants().len(), 4);
        }
        run(&b, &mut conns, ended_at, ended_at + 61_000);
        assert_eq!(b.registry.lock().unwrap().get(HOST).unwrap().lifetime(), 8);
        let w = b.wire.lock().unwrap();
        for n in 0..4 {
            assert_eq!(lifetimes(&w, n, lifetime), vec![2, 3, 6, 7, 8], "conn {n}: the full list carries 2, then one frame each");
            let mine: Vec<&FramePlan> = w.frames.iter().filter(|(c, _)| *c == n).map(|(_, p)| p).collect();
            assert!(mine[0].full && mine[0].init, "the full list first");
            assert_eq!(mine[0].entries.len(), 3, "every row of the map's list");
            // The full list goes out again on the client's cues and at 10 s steps for its first lists (a list
            // sent before the client's world is built is dropped); every other frame is a delta.
            let fulls = mine[1..].iter().filter(|p| p.full).count();
            assert!(fulls <= FULL_RESEND_LIMIT as usize, "conn {n}: {fulls} full lists re-sent");
            for p in mine[1..].iter().filter(|p| !p.full) {
                assert!(p.entries.len() == 1, "one row per delta: {:?}", p.entries.iter().map(|e| e.0).collect::<Vec<_>>());
            }
            // The frame before 6 is the final board, with the winner's score.
            let six = mine.iter().position(|p| lifetime_of(p, lifetime) == Some(6)).unwrap();
            let last_board = mine[..six].iter().rev().find_map(|p| board_of(p, board)).expect("a board before 6");
            assert_eq!(i32_at(&last_board, scoreboard_rows::PLAYER_COUNT), 4, "every player has a row");
            assert_eq!(i32_at(&last_board, scoreboard_rows::TEAM_COUNT), 2);
            let team_scores: Vec<f32> = (0..2).map(|t| f32_at(&last_board, scoreboard_rows::TEAM_ROWS + scoreboard_rows::TEAM_STRIDE * t + scoreboard_rows::TEAM_STATS)).collect();
            assert!(team_scores.iter().any(|s| *s >= 15000.0), "{team_scores:?}");
            assert!(mine[six..].iter().all(|p| board_of(p, board).is_none()), "no board after the results");
        }
        drop(w);
        let r = b.rewards.lock().unwrap();
        assert_eq!(r.grants.len(), 4, "once per player");
        let won = r.grants.iter().filter(|g| matches!(g.2, ActivityOutcome::Crucible(o) if o.won)).count();
        assert_eq!(won, 2);
        assert!(r.grants.iter().all(|g| g.1 == b.line.playlist.unwrap()), "granted for the playlist");
        assert!(r.grants.iter().all(|g| matches!(g.2, ActivityOutcome::Crucible(o) if o.faction == crate::pvp_driver::Faction::Crucible && o.reputation > 0 && o.trials.is_none())));
    }

    /// ⭐ A whole synthetic Elimination match: three a side, no respawns, rounds from the deaths
    /// alone, revives, first to the round count.
    #[test]
    fn a_whole_elimination_match_through_fake_clients() {
        let b = Bench::new("elimination", None, DriverConfig { countdown_ms: 1_000, round_break_ms: 2_000, ..DriverConfig::default() });
        let lifetime = b.line.world.lifetime;
        let mut conns: Vec<CrucibleConn> = (0..6).map(|n| b.conn(n)).collect();
        let ids: Vec<CharacterRef> = (1..=6).map(|n| identity(n, if n <= 3 { 11 } else { 22 })).collect();
        b.registry.lock().unwrap().formed(crate::pvp_driver::MatchSetup { host: HOST, map: b.map, playlist: b.line.playlist.unwrap(), expected_players: Some(6), fireteams: vec![11, 22] });
        for (n, c) in conns.iter_mut().enumerate() {
            c.on_client_message(&join_request(&ids[n], if n < 3 { 11 } else { 22 }), HOST, 470, Some(n), n == 0, b.at(0));
        }
        run(&b, &mut conns, 0, 1_500);
        let wins_needed = b.registry.lock().unwrap().get(HOST).unwrap().mode().rounds.as_ref().unwrap().wins_needed;
        let mut t = 2_000;
        for round in 0..wins_needed {
            // Team A wipes team B; in round 0 one of B is revived first and dies again.
            for v in 3..6 {
                let k = v - 3;
                conns[k].on_client_message(&incident(&KILL_CHAIN), HOST, 470, Some(k), k == 0, b.at(t));
                conns[v].on_client_message(&incident(&DIED), HOST, 470, Some(v), false, b.at(t + 100));
                run(&b, &mut conns, t, t + 500);
                t += 600;
                if round == 0 && v == 3 {
                    conns[3].on_client_message(&incident(&[3615]), HOST, 470, Some(3), false, b.at(t));
                    conns[0].on_client_message(&incident(&KILL_CHAIN), HOST, 470, Some(0), true, b.at(t + 100));
                    conns[3].on_client_message(&incident(&DIED), HOST, 470, Some(3), false, b.at(t + 200));
                    run(&b, &mut conns, t, t + 500);
                    t += 600;
                }
            }
            let r = b.registry.lock().unwrap();
            let d = r.get(HOST).unwrap();
            let a = d.member(crate::pvp_driver::tests::id(1)).unwrap().team.unwrap();
            assert_eq!(d.round_wins(a), round + 1, "round {round}");
            drop(r);
            run(&b, &mut conns, t, t + 2_500);
            t += 2_600;
        }
        let r = b.registry.lock().unwrap();
        let d = r.get(HOST).unwrap();
        let res = d.result().expect("the round count ends it");
        let a = d.member(crate::pvp_driver::tests::id(1)).unwrap().team;
        assert_eq!(res.winning_team, a);
        let kills = |n: u64| d.result().unwrap().standings.iter().find(|s| s.player == crate::pvp_driver::tests::id(n)).unwrap().kills;
        assert_eq!(kills(1), f64::from(wins_needed) + 1.0, "player 1 killed in each round, twice in the first");
        assert_eq!(d.lifetime(), 6);
        drop(r);
        let w = b.wire.lock().unwrap();
        assert_eq!(lifetimes(&w, 5, lifetime), vec![2, 3, 6], "rounds stay at 3");
        assert_eq!(b.rewards.lock().unwrap().grants.len(), 6);
    }

    /// Iron Banner: its faction's reputation, level advantages, and the grant line's `rep=`.
    #[test]
    fn iron_banner_grants_its_faction() {
        let b = Bench::new("control", Some("iron_banner"), DriverConfig { countdown_ms: 0, ..DriverConfig::default() });
        let mut conns: Vec<CrucibleConn> = (0..2).map(|n| b.conn(n)).collect();
        for (n, c) in conns.iter_mut().enumerate() {
            c.on_client_message(&join_request(&identity(n as u64 + 1, 11 + n as u64), 11 + n as u64), HOST, 470, Some(n), n == 0, b.at(0));
        }
        run(&b, &mut conns, 0, 500);
        conns[0].on_client_message(&incident(&KILL_CHAIN), HOST, 470, Some(0), true, b.at(600));
        conns[1].on_client_message(&incident(&DIED), HOST, 470, Some(1), false, b.at(700));
        drop(conns.pop());
        run(&b, &mut conns, 800, 1_000);
        let r = b.rewards.lock().unwrap();
        assert_eq!(r.grants.len(), 1, "the forfeit's winner; the leaver gets nothing");
        let ActivityOutcome::Crucible(o) = r.grants[0].2 else { panic!("{:?}", r.grants[0]) };
        assert!(o.won && o.level_advantages);
        assert_eq!(o.faction, crate::pvp_driver::Faction::IronBanner);
        let rules = &data().rewards;
        assert_eq!(i64::from(o.reputation), rules.reputation_completed["Iron Banner"] + rules.reputation_win_bonus["Iron Banner"]);
        assert_eq!(
            crate::reward_forward::crucible_reputation(&o),
            vec![("faction_event_iron_banner".to_string(), o.reputation)]
        );
    }

    /// Play one Trials match on `host`: whoever `win` says takes every round by kills.
    fn trials_match(b: &Bench, host: u64, win: bool) {
        let mut conns: Vec<CrucibleConn> = (0..2).map(|n| b.conn(n)).collect();
        for (n, c) in conns.iter_mut().enumerate() {
            c.on_client_message(&join_request(&identity(n as u64 + 1, 11 + n as u64), 11 + n as u64), host, 470, Some(n), n == 0, b.at(0));
        }
        run(b, &mut conns, 0, 300);
        let (k, v) = if win { (0, 1) } else { (1, 0) };
        let mut t = 400;
        while b.registry.lock().unwrap().get(host).unwrap().lifetime() < 6 {
            conns[k].on_client_message(&incident(&KILL_CHAIN), host, 470, Some(k), k == 0, b.at(t));
            conns[v].on_client_message(&incident(&DIED), host, 470, Some(v), v == 0, b.at(t + 100));
            run(b, &mut conns, t, t + 6_000);
            t += 6_100;
            assert!(t < 120_000, "the match ends");
        }
    }

    /// A Trials card: Boon counts the first win twice, Mercy forgives the first loss, a flawless
    /// card reaches the Lighthouse at nine wins with the three rewards, and a finished card
    /// starts afresh.
    #[test]
    fn a_trials_card_follows_its_matches() {
        let b = Bench::new("trials", Some("trials"), DriverConfig { countdown_ms: 0, round_break_ms: 1_000, ..DriverConfig::default() });
        let me = crate::pvp_driver::tests::id(1);
        b.registry.lock().unwrap().config().trials.lock().unwrap().set_boons(me, vec![crate::pvp::Boon::Boon, crate::pvp::Boon::Mercy]);
        let mut cards = Vec::new();
        for (k, win) in [true, false, true, true, true, true, true, true, true].into_iter().enumerate() {
            trials_match(&b, HOST + k as u64, win);
            let r = b.rewards.lock().unwrap();
            let o = r.grants.iter().rev().find(|g| g.0 == identity(1, 11).key()).map(|g| g.2).unwrap();
            let ActivityOutcome::Crucible(o) = o else { panic!("{o:?}") };
            assert_eq!(o.won, win, "match {k}");
            cards.push((o, o.trials.expect("a Trials outcome carries the card")));
        }
        assert_eq!((cards[0].1.wins, cards[0].1.wins_added), (2, 2), "Boon: the first win counts twice");
        assert_eq!((cards[1].1.losses, cards[1].1.losses_added), (0, 0), "Mercy: the first loss is forgiven");
        let (last_o, last) = cards[8];
        assert_eq!(last.wins, 9);
        assert_eq!(last.state, crate::pvp_driver::CardState::Complete { flawless: true }, "the Lighthouse");
        assert_eq!(last.rewards_reached, 3, "5, 7 and 9 wins");
        assert!(last_o.level_advantages);
        assert!(crate::reward_forward::crucible_source(&last_o).ends_with(":trials=9-0:flawless"));
        assert!(crate::reward_forward::crucible_reputation(&last_o).contains(&("r1_s4_tickets.pvp.trials_of_osiris.wins".to_string(), 1)));
        // The opponent (no boons) lost eight of nine: its card ended at three losses, twice.
        let ended = b.rewards.lock().unwrap().grants.iter().filter(|g| g.0 == identity(2, 12).key())
            .filter(|g| matches!(g.2, ActivityOutcome::Crucible(o) if o.trials.is_some_and(|t| t.state == crate::pvp_driver::CardState::Ended)))
            .count();
        assert_eq!(ended, 2);
        // The next match starts a fresh card (with the boons again).
        trials_match(&b, HOST + 100, false);
        let r = b.rewards.lock().unwrap();
        let ActivityOutcome::Crucible(o) = r.grants.iter().rev().find(|g| g.0 == identity(1, 11).key()).unwrap().2 else { unreachable!() };
        let fresh = o.trials.unwrap();
        assert_eq!((fresh.wins, fresh.losses, fresh.state), (0, 0, crate::pvp_driver::CardState::Continues), "a fresh card, its Mercy spent on this loss");
    }

    /// The server never simulates combat: nothing it sends is a combat message, only udt 5 frames
    /// of the lifetime and scoreboard rows; the physics host stays a console, and moves when it
    /// leaves.
    #[test]
    fn the_server_only_relays_and_the_physics_host_is_a_console() {
        let b = Bench::new("control", None, DriverConfig { countdown_ms: 0, ..DriverConfig::default() });
        let lifetime = b.line.world.lifetime;
        let board = b.line.scoreboard_key().unwrap();
        let mut conns: Vec<CrucibleConn> = (0..3).map(|n| b.conn(n)).collect();
        for (n, c) in conns.iter_mut().enumerate() {
            c.on_client_message(&join_request(&identity(n as u64 + 1, 11 + n as u64), 11 + n as u64), HOST, 470, Some(n), n == 0, b.at(0));
        }
        run(&b, &mut conns, 0, 500);
        conns[0].on_client_message(&incident(&KILL_CHAIN), HOST, 470, Some(0), true, b.at(600));
        run(&b, &mut conns, 600, 2_000);
        let w = b.wire.lock().unwrap();
        for (_, p) in &w.frames {
            for (k, _) in &p.entries {
                assert!(p.full || *k == lifetime || *k == board, "a delta carries only the match's rows: {k}");
            }
        }
        drop(w);
        // The physics host leaves: the group elects another console (group.rs), which the
        // connection reports on its next message.
        drop(conns.remove(0));
        conns[0].on_client_message(&incident(&[0x1234]), HOST, 470, Some(1), true, b.at(2_100));
        assert_eq!(b.registry.lock().unwrap().get(HOST).unwrap().physics_host(), Some(crate::pvp_driver::tests::id(2)));
    }

    #[test]
    fn a_table_line_takes_its_playlist() {
        let a = CrucibleActivity::parse(&format!("470 m {GROUP:#x} l.txt playlist=0x1234 hash=0x55"), &base(), &|_| Ok(LIST.to_string()), None).unwrap();
        assert_eq!(a.playlist, Some(0x1234));
        assert_eq!(a.world.hash, 0x55);
        assert_eq!(a.scoreboard_key(), Some(RowKey { group: GROUP, kind: KIND_SCOREBOARD, index: 0 }));
        assert!(CrucibleActivity::parse(&format!("470 m {GROUP:#x} l.txt playlist=zz"), &base(), &|_| Ok(LIST.to_string()), None).is_err());
    }

    #[test]
    fn score_to_win_rides_the_lifetime_when_its_tag_is_given() {
        let b = Bench::new("control", None, DriverConfig { score_to_win_tag: Some(0x8080_0007), ..DriverConfig::default() });
        let lifetime = b.line.world.lifetime;
        let mut c = b.conn(0);
        c.on_client_message(&join_request(&identity(1, 11), 11), HOST, 470, Some(0), true, b.at(0));
        c.sensor_due(b.at(0));
        let w = b.wire.lock().unwrap();
        let (_, first) = &w.frames[0];
        let image = first.entries.iter().find(|(k, _)| *k == lifetime).and_then(|(_, r)| r.a.clone()).unwrap().1;
        let limit = b.registry.lock().unwrap().get(HOST).unwrap().mode().score_limit.unwrap();
        assert_eq!(scoreboard_rows::read_option(&image, scoreboard_rows::SCORE_TO_WIN, 0x8080_0007), Some(limit as i32));
        assert_eq!(image[0], 1, "pregame");
    }

    #[test]
    fn a_map_without_a_playlist_starts_no_match() {
        let b = Bench::new("control", None, DriverConfig::default());
        let mut line = b.line.clone();
        line.playlist = None;
        let mut c = b.conn(0);
        Arc::get_mut(&mut c.config).unwrap().activities.insert(470, line);
        c.on_client_message(&join_request(&identity(1, 11), 11), HOST, 470, Some(0), true, b.at(0));
        assert!(!c.active(), "no formed match, no playlist: served as before");
        assert!(c.sensor_due(b.at(0)).is_none());
    }

    #[test]
    fn a_kill_incident_reaches_the_driver_through_the_catalogue() {
        let b = Bench::new("control", None, DriverConfig { countdown_ms: 0, ..DriverConfig::default() });
        let mut conns: Vec<CrucibleConn> = (0..2).map(|n| b.conn(n)).collect();
        for (n, c) in conns.iter_mut().enumerate() {
            c.on_client_message(&join_request(&identity(n as u64 + 1, 11 + n as u64), 11 + n as u64), HOST, 470, Some(n), n == 0, b.at(0));
        }
        run(&b, &mut conns, 0, 200);
        // 1825 is `kill` in the catalogue: the console that killed reports it.
        assert_eq!(conns[0].config.catalog.name_hash(1825), Some(incidents::KILL));
        conns[0].on_client_message(&incident(&KILL_CHAIN), HOST, 470, Some(0), true, b.at(300));
        conns[1].on_client_message(&incident(&DIED), HOST, 470, Some(1), false, b.at(400));
        let r = b.registry.lock().unwrap();
        let d = r.get(HOST).unwrap();
        let s = d.scoreboard();
        let p1 = s.players.iter().find(|p| p.character_key == crate::pvp_driver::tests::id(1).to_string()).unwrap();
        assert!(p1.stats.iter().any(|x| x.name_hash == crate::pvp::fnv1("kills") && x.value == 1.0));
    }

    /// A synthetic scoreboard image with two teams (ids 0 and 1) and one column each.
    fn two_team_image() -> Vec<u8> {
        use crate::pvp::{ScoreboardState, StatEntry, TeamStatsEntry};
        let s = ScoreboardState {
            global: vec![],
            notifications: vec![],
            players: vec![],
            teams: (0..2).map(|t| TeamStatsEntry { stats: vec![StatEntry { name_hash: crate::pvp::fnv1("score"), value: f64::from(100 * t) }], team: t }).collect(),
        };
        scoreboard_rows::image(&s, &Columns::default(), &|_| None)
    }

    #[test]
    fn the_hud_writer_changes_only_the_team_ids_flags_and_clock() {
        use scoreboard_rows as sr;
        let before = two_team_image();
        let mut after = before.clone();
        scoreboard_hud(&mut after, Some((700, 0xD1A0_0000_0000_0001)));
        let mut changed = vec![];
        for (i, (x, y)) in before.iter().zip(&after).enumerate() {
            if x != y {
                changed.push(i);
            }
        }
        let t0 = sr::TEAM_ROWS;
        let t1 = sr::TEAM_ROWS + sr::TEAM_STRIDE;
        let mut want = vec![t0, t0 + 1, t1, t1 + 1];
        want.extend((sr::CLOCK_TICKS..sr::CLOCK_TICKS + 4).filter(|i| 700i32.to_le_bytes()[i - sr::CLOCK_TICKS] != 0));
        want.extend((sr::CLOCK_HOST..sr::CLOCK_HOST + 8).filter(|i| 0xD1A0_0000_0000_0001u64.to_le_bytes()[i - sr::CLOCK_HOST] != 0));
        assert_eq!(changed, want);
        assert_eq!((after[t0] as i8, after[t1] as i8), (16, 17), "Crucible team ids");
        assert_eq!((after[t0 + 1], after[t1 + 1]), (1, 1), "active");
        assert_eq!(i32::from_le_bytes(after[sr::CLOCK_TICKS..sr::CLOCK_TICKS + 4].try_into().unwrap()), 700);
        assert_eq!(u64::from_le_bytes(after[sr::CLOCK_HOST..sr::CLOCK_HOST + 8].try_into().unwrap()), 0xD1A0_0000_0000_0001);
    }

    #[test]
    fn the_hud_writer_leaves_the_clock_alone_before_play_and_is_idempotent() {
        let before = two_team_image();
        let mut once = before.clone();
        scoreboard_hud(&mut once, None);
        let s = scoreboard_rows::CLOCK_TICKS;
        assert_eq!(&once[s..scoreboard_rows::SIZE], &before[s..scoreboard_rows::SIZE], "no clock before play");
        let mut twice = once.clone();
        scoreboard_hud(&mut twice, None);
        assert_eq!(once, twice, "ids already 16+ are not moved again");
        let mut short = vec![0u8; 16];
        scoreboard_hud(&mut short, Some((1, 1)));
        assert_eq!(short, vec![0u8; 16], "a short image is left alone");
    }

    #[test]
    fn the_timer_image_has_the_layout_the_client_evaluates() {
        let img = timer_image(18_000, 6_192, 3.0);
        assert_eq!(img.len(), 36);
        let i = |o: usize| i32::from_le_bytes(img[o..o + 4].try_into().unwrap());
        assert_eq!(img[timer::RUNNING], 1);
        assert_eq!((i(timer::MIN), i(timer::MAX), i(timer::OFFSET), i(timer::BASE)), (0, 18_000, 0, 18_000));
        assert_eq!(u32::from_le_bytes(img[timer::START..timer::START + 4].try_into().unwrap()), 6_192);
        assert_eq!(f32::from_le_bytes(img[timer::RATE..timer::RATE + 4].try_into().unwrap()), 3.0);
        assert!(img[0x1C..].iter().all(|b| *b == 0), "+0x1C and +0x20 untouched");
        // The client's evaluation (0x52D2D0): 10 s of stamps at rate 3 is 30 world ticks gone.
        let left = |now: u32| i(timer::BASE) + i(timer::OFFSET) - (i(timer::OFFSET) + ((now - 6_192) as f32 * 3.0).round() as i32).clamp(i(timer::MIN), i(timer::MAX));
        assert_eq!(left(6_192 + 100), 18_000 - 300);
    }

    const TIMER_LIST: &str = "@authority 13
@phase 0
0x5a5a0001 0xf 0 1 0
0x5a5a0001 0x6 0 1 0
0x5a5a0001 0x11 0 1 0
";

    /// A Control bench whose map list also has the frame group's timer row (kind 17), the epoch
    /// `epoch_ago` before now, and one connection driven into play at driver times near zero.
    fn clock_bench(epoch_ago: Duration) -> (Bench, CrucibleConn, RowKey) {
        let mut b = Bench::new("control", None, DriverConfig::default());
        b.epoch = Instant::now().checked_sub(epoch_ago).unwrap_or_else(Instant::now);
        b.line = CrucibleActivity::parse(&format!("470 crucible_map {GROUP:#x} list.txt hash={:#x} playlist={:#x}", b.map, b.line.playlist.unwrap()), &base(), &|_| Ok(TIMER_LIST.to_string()), None).unwrap();
        let key = RowKey { group: GROUP, kind: crate::row_encoders::KIND_TIMER, index: 0 };
        assert!(b.line.world.rows.iter().any(|(k, _)| *k == key), "the list has its timer row");
        let mut c = b.conn(0);
        b.registry.lock().unwrap().formed(crate::pvp_driver::MatchSetup { host: HOST, map: b.map, playlist: b.line.playlist.unwrap(), expected_players: Some(1), fireteams: vec![11] });
        c.on_client_message(&join_request(&identity(1, 11), 11), HOST, 470, Some(0), true, b.at(0));
        assert!(c.active());
        (b, c, key)
    }

    fn timer_fields(c: &CrucibleConn, key: RowKey) -> Option<(i32, i32, u32, f32)> {
        let (_, img) = c.rows.get(&key)?.a.clone()?;
        let i = |o: usize| i32::from_le_bytes(img[o..o + 4].try_into().unwrap());
        Some((i(timer::MAX), i(timer::BASE), u32::from_le_bytes(img[timer::START..timer::START + 4].try_into().unwrap()), f32::from_le_bytes(img[timer::RATE..timer::RATE + 4].try_into().unwrap())))
    }

    #[test]
    fn the_match_clock_counts_down_the_time_left_at_the_worlds_tick_rate() {
        let (b, mut c, key) = clock_bench(Duration::ZERO);
        c.session_stamp = Some((5_000, Instant::now()));
        run(&b, std::slice::from_mut(&mut c), 0, 10_500);
        let ends = match b.registry.lock().unwrap().get(HOST).unwrap().phase() {
            crate::pvp::MatchPhase::Playing { ends_at: Some(e), .. } => *e,
            p => panic!("the match is not playing with a time limit: {p:?}"),
        };
        let before = c.config.ms(Instant::now());
        c.match_clock_row();
        let after = c.config.ms(Instant::now());
        let per_s = world_ticks_per_second();
        let (max, base, start, rate) = timer_fields(&c, key).expect("the timer row is valued");
        assert_eq!(max, base, "the countdown starts full: max and base are the ticks left");
        // ticks left = (ends - now) seconds at the world rate; now is between the two reads
        let hi = (ends - before) as f64 / 1000.0 * per_s;
        let lo = (ends - after) as f64 / 1000.0 * per_s;
        assert!(f64::from(max) <= hi + 1.0 && f64::from(max) >= lo - 1.0, "{lo} <= {max} <= {hi}");
        assert!(max > 0);
        // The row's stamp is the session stamp plus the time since it was taken (100 ms units).
        assert!((5_000..5_100).contains(&start), "start {start}");
        assert_eq!(rate, (per_s / STAMPS_PER_SECOND) as f32, "the rate turns 10 Hz stamps into world ticks");
    }

    #[test]
    fn an_expired_match_clock_reads_zero_ticks_left() {
        // The driver's clock is near zero but the real clock is an hour on: the limit has passed.
        let (b, mut c, key) = clock_bench(Duration::from_secs(3_600));
        run(&b, std::slice::from_mut(&mut c), 0, 10_500);
        c.match_clock_row();
        let (max, base, _, _) = timer_fields(&c, key).expect("the timer row is valued");
        assert_eq!((max, base), (0, 0), "no time left saturates at zero, not negative");
    }

    #[test]
    fn the_match_clock_leaves_a_list_without_a_timer_row_alone() {
        let b = Bench::new("control", None, DriverConfig::default());
        let mut c = b.conn(0);
        b.registry.lock().unwrap().formed(crate::pvp_driver::MatchSetup { host: HOST, map: b.map, playlist: b.line.playlist.unwrap(), expected_players: Some(1), fireteams: vec![11] });
        c.on_client_message(&join_request(&identity(1, 11), 11), HOST, 470, Some(0), true, b.at(0));
        run(&b, std::slice::from_mut(&mut c), 0, 10_500);
        let rows = c.rows.rows().count();
        c.match_clock_row();
        assert_eq!(c.rows.rows().count(), rows, "no timer row is invented");
        assert!(c.rows.rows().all(|(k, _)| k.kind != crate::row_encoders::KIND_TIMER));
    }

    #[test]
    fn a_player_is_on_the_team_their_own_game_reports() {
        use crate::{row_encoders as re, script_bridge::PlayerRowSense};
        let b = Bench::new("control", None, DriverConfig::default());
        let mut conns = [b.conn(0), b.conn(1)];
        let row = |index| RowKey { group: GROUP, kind: re::KIND_PLAYER_BUNDLE, index };
        for (n, c) in conns.iter_mut().enumerate() {
            c.on_client_message(&join_request(&identity(n as u64 + 1, 11), 11), HOST, 470, Some(n), n == 0, b.at(0));
            let rows = [7, 8].map(|i| (row(i), Row { has_a: true, has_b: true, a: None, b: None }));
            c.rows.load_world(rows.to_vec(), None);
        }
        let team = |n| b.registry.lock().unwrap().get(HOST).unwrap().member(crate::pvp_driver::tests::id(n)).unwrap().team;
        assert_eq!(team(1), team(2), "one fireteam");
        let other = 1 - team(2).unwrap();
        let says = |index, t: i32| {
            let mut image = vec![0u8; re::PLAYER_BUNDLE_LEN];
            image[0x38..0x3C].copy_from_slice(&t.to_le_bytes());
            PlayerRowSense { group: GROUP, index, image }
        };
        conns[1].player_rows_sensed(&[says(7, other)]);
        assert_eq!(team(1), team(2), "another player's record says nothing about this one");
        conns[1].player_rows_sensed(&[says(8, -1)]);
        assert_eq!(team(1), team(2), "no team yet");
        conns[1].player_rows_sensed(&[says(8, other)]);
        assert_eq!((team(1), team(2)), (Some(1 - other), Some(other)));
        conns[0].pull(b.at(100));
        let served = conns[0].rows.get(&row(8)).and_then(|r| r.a.clone()).unwrap().1;
        assert_eq!(i32_at(&served, 0x38), other, "every client is served it");
        assert_eq!(i32::from(served[PLAYER_SIDE]), 16 + other, "their body spawns on that side");
    }

    /// The victim's own report names both players: the other one scores. One naming nobody else is a
    /// misadventure and scores nothing.
    #[test]
    fn the_victims_report_credits_the_killer_it_names() {
        let b = Bench::new("control", None, DriverConfig::default());
        let mut conns = [b.conn(0), b.conn(1)];
        let (one, two) = (crate::pvp_driver::tests::id(1), crate::pvp_driver::tests::id(2));
        b.registry.lock().unwrap().formed(crate::pvp_driver::MatchSetup { host: HOST, map: b.map, playlist: b.line.playlist.unwrap(), expected_players: Some(2), fireteams: vec![11, 22] });
        for (n, c) in conns.iter_mut().enumerate() {
            let fireteam = 11 * (n as u64 + 1);
            c.on_client_message(&join_request(&identity(n as u64 + 1, fireteam), fireteam), HOST, 470, Some(n), n == 0, b.at(0));
        }
        run(&b, &mut conns, 0, 10_500);
        let (one_at, two_at) = (0, 1);
        let stat = |at: usize, name| {
            let board = b.registry.lock().unwrap().get(HOST).unwrap().scoreboard();
            board.players[at].stats.iter().find(|s| s.name_hash == crate::pvp::fnv1(name)).map_or(0.0, |s| s.value)
        };
        let chain = [KILL_CHAIN[0], KILL_CHAIN[1], DIED[0]];
        conns[1].on_client_message(&incident_naming(&chain, &[two, one, two]), HOST, 470, Some(1), false, b.at(11_000));
        assert_eq!((stat(one_at, "kills"), stat(two_at, "kills"), stat(two_at, "deaths")), (1.0, 0.0, 1.0));
        conns[1].on_client_message(&incident_naming(&chain, &[two, two]), HOST, 470, Some(1), false, b.at(12_000));
        assert_eq!((stat(one_at, "kills"), stat(two_at, "kills"), stat(two_at, "deaths")), (1.0, 0.0, 2.0));
    }

    #[test]
    fn every_member_is_named_on_the_record_at_their_slot() {
        use crate::row_encoders as re;
        const GROUP: u32 = 0xC2DA_CAF7;
        let key = |group, index| RowKey { group, kind: re::KIND_PLAYER_BUNDLE, index };
        let empty = || Row { has_a: true, has_b: false, a: None, b: None };
        let mut t = RowTable::new(0);
        t.load_world([key(0x4786_C0E0, 5), key(GROUP, 8), key(GROUP, 7)].map(|k| (k, empty())).to_vec(), None);
        let member = |n: u8, slot, team| {
            let mut identity = vec![0u8; 40];
            identity[0x18..0x20].copy_from_slice(&[n, 2, 3, 4, 5, 6, 7, 8]);
            Member { team, ..Member::new(CharacterRef { identity }, slot, 0) }
        };
        let read = |t: &RowTable, i| t.get(&key(GROUP, i)).and_then(|r| r.a.clone()).map(|(_, v)| (v[0x47], i32_at(&v, 0x38)));
        let (a, mut b) = (member(1, Some(0), Some(0)), member(9, Some(1), Some(1)));
        name_player(&mut t, GROUP, &a);
        name_player(&mut t, GROUP, &b);
        assert_eq!((read(&t, 7), read(&t, 8)), (Some((1, 0)), Some((9, 1))));
        assert!(t.get(&key(0x4786_C0E0, 5)).unwrap().a.is_none(), "another group's record is not touched");
        b.present = false;
        name_player(&mut t, GROUP, &b);
        assert_ne!(read(&t, 8), Some((9, 1)), "a member who left is not named any more");
        name_player(&mut t, GROUP, &member(3, Some(9), None)); // more players than records: nothing to name
        assert_eq!(t.rows().count(), 3);
    }
}
