// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! ⭐ The script bridge: Destiny's own mission scripts drive this activity host, through a sidecar
//! process running Blam Network's MIT BullShcript VM (`tools/script-host`, Stream A1).
//!
//! `D1_AH_SCRIPTS=1` turns it on; it is off by default, and an activity the bridge's table does not
//! name is served exactly as before (world table, mission steps). For a scripted activity the bridge
//! owns the udt 5 stream: the sidecar's row changes go through [`crate::row_encoders`] into the row
//! table ([`crate::rows`]), which sends the full list at the join and only changed rows afterwards.
//!
//! # Process model
//!
//! One sidecar per activity instance, spawned at the join of a scripted activity, speaking JSON
//! lines on stdin/stdout (stderr is logged). The contract is A1's `tools/script-host/PROTOCOL.md`
//! (protocol 1): `hello` → `loaded`; `start` (once the world's full list is out and the start
//! cushion after it, `D1_AH_SCRIPTS_START_DELAY`, has passed) → `ready`; then
//! one `tick` per 10 Hz udt 5 stamp step, carrying the stamp, each answered with its changes and
//! `tick_done`. Client events go in host order between ticks, so a run replays from the host log.
//! A sidecar that cannot start is retried twice; one that exits after `start` (or refuses the
//! session) stops the progression while the rows already sent stay and heartbeats continue, so
//! the client is not dropped. Nothing is guessed in its place.
//!
//! Item references from the sidecar are BullShcript's `{bundle, typeId, typeIndex}`; host messages
//! name a row by `bundle` and `type_index`. The bridge maps a bundle hash to the world's live group
//! hash (`map=` in the activity table, identity otherwise). **Stand-in rows** (`loaded.stand_in`,
//! no content export: their indices are not the game's) never go on the wire; only the lifetime,
//! which the bridge keys itself, does.

//! # The start (runs fg2 and fg3b, 6 November)
//!
//! The first full list is the world's own: a scripted activity that `D1_AH_WORLD_TABLE` names
//! starts from that row's list, every record with its value, the bridge's own rows merged in
//! ([`ScriptedActivity::merge_world_list`]), and its lifetime starts at the list's `@phase`, else
//! 0, the live first value; never the launch phase `D1_AH_SENSOR_PHASE` (lab-base's 3 only arms
//! the sensor path). The scripts start [`DEFAULT_START_DELAY_S`] seconds after the client answered it
//! (a stand-in), once the client has reported the start slice set as its own, and client events before
//! then wait for the start. A phase in the slice set the client loads at the join asks for no teleport.
//! The note: notes/ps4-56578-script-bridge-2026-11-05.md, "The first integrated run".

//! # What each message does here
//!
//! * **Lifetime.** A `lifetime` row change sets the world's lifetime record (the one the world's
//!   list names) to [`lifetime_wire_state`]: pregame → 1, active → 3, cinematic hold → 4,
//!   results → 6, and ended → 7 for a gameplay activity or 8 for a cinematic-only one
//!   (`kind=cinematic`; notes/ps4-56578-wire-catalog-2026-11-05.md). The sidecar's `wire.phase` is
//!   checked against it. `phase` carries the mission-phase tuple only under
//!   `D1_AH_SCRIPTS_MISSION_PHASE=1` (its meaning on 56578 is unverified), and asks the host to move
//!   the client to the phase's region (`regions=` in the activity table, since protocol 1 names the
//!   slice, not its id) when it is not already there.
//! * **`activity_complete`** sends one udt 18: 965, 3235, 2937, 2009 and 614 (3235 left out for a
//!   cinematic-only activity) with one `0x80800595` body built from the activity's manifest hashes
//!   ([`crate::completion`]); without the hashes it is not sent, and the log says so.
//! * **Rewards at the results.** When the lifetime reaches **6** the bridge calls
//!   [`ActivityRewards::grant_activity_rewards`] once for each joined character, `Completed` if the
//!   scripts completed the activity. Not at the end: a gameplay activity's 7 opens the post-game
//!   screens, which show what the profile holds by then, and a cinematic-only activity's 8 is the
//!   client's own transition to what comes next. A run that ends without passing 6 is granted at
//!   `ended` (`EndedIncomplete`), and one that stops early is `Abandoned`.
//! * **The arc.** A completed activity whose table row says `next=INDEX:HASH` reports the hand-off
//!   right after its grant ([`ActivityRewards::activity_hand_off`]): cine_reveal's next activity is
//!   the Tower. The client picks what it launches from the profile it is served, so the responder
//!   records it (stream O's forwarder).
//! * **Slices.** With the generated world tables (`D1_AH_WORLDS`) and their slice states, a phase's
//!   region comes from content (the scenario state named by the phase, else the bubble the phase's
//!   slice names), and each slice set the client enters makes its bundles active (`active_bundles`).
//! * **Public events.** Stream G's `start_event` / `stop_event` send `event_start` / `event_stop`:
//!   the event's bundle joins or leaves the active set.
//! * **Client incidents** (udt 18) are translated with the 56578 catalogue: 3403 → `trigger`
//!   (its row from the body), 891 / 1726 → `cinematic_finished` / `cinematic_skipped` (the row named
//!   in the body as 3403 names its trigger, else the one cinematic playing; never a guess between
//!   two), 566 / 2014 → `player_spawned`, 2079 → `player_died`, anything else → `incident {id,
//!   name_hash}`.
//! * **Client senses** (udt 6, `D1_AH_SENSE_SCHEMAS`): a squad's live-member count (B `+0x0C`,
//!   proven by the member-death control) → `squad_alive`. Its state byte `+0x19` and bit `+0x1A`
//!   (traced statically from the squad record's flags; meaning open) are decoded and logged only:
//!   protocol 1 has no message for them.

use std::collections::{BTreeMap, HashMap, HashSet, VecDeque};
use std::sync::mpsc;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use serde::{Deserialize, Serialize};
use serde_json::Value;

use crate::incident_catalog::{known, IncidentCatalog};
use crate::messages::ClientMessage;
use crate::open_world::EventTier;
use crate::public_events::EventResult;
use crate::rewards::{ActivityOutcome, ActivityRewards, CharacterRef, LoggedRewards};
use crate::completion::{ActivityHashes, CompletionBody};
use crate::row_encoders::{
    lifetime_image, lifetime_wire_state, CodecDone, CodecJob, CodecWorker, EncodeContext, Encoded, EndKind,
    MappedRef, MissionPhase, RowEncoders, TAG_LIFETIME,
};
use crate::rows::{FramePlan, Row, RowKey, RowTable};

mod going_on;

pub const PROTO: u32 = 1;
/// Script ticks per second: one per udt 5 stamp step (PROTOCOL.md "Clock and ordering").
pub const TICK_HZ: u32 = 10;
/// The lifetime value every live mission starts at, at the join and at each world load (52 live
/// captures; notes/ps4-56578-wire-catalog-2026-11-05.md).
pub const LIVE_FIRST_LIFETIME: i8 = 0;
/// `D1_AH_SCRIPTS_START_DELAY`'s default, in seconds: the scripts start this long after the client
/// answered the first full list and reported the start slice set as its own (udt 21). ⚠ A STAND-IN
/// cushion, not a retail rule: the report does not say that loading has ended. The picture stays black
/// until the scripts start. It was 60 s for everyone.
pub const DEFAULT_START_DELAY_S: f64 = 10.0;
/// A client that has not reported the start slice set, or a player who gave no sign of being ready,
/// is waited for this many start delays: at the default, the 60 s every start had before.
pub const UNREPORTED_DELAYS: u32 = 6;
/// `D1_AH_SCRIPTS_ARRIVAL_CUSHION`'s default, in seconds: how long the script clock stays held after
/// the client is taken to have arrived in the slice set a phase moved it to. ⚠ A STAND-IN, like the
/// start cushion (run fg2e, 6 November: a play 4 s after the move to 26 never started; the step
/// schedule's played 900 s after it).
pub const DEFAULT_ARRIVAL_CUSHION_S: f64 = 20.0;
/// The hold ends this long after every present player, once in the new slice set, sent a udt 6 with a full list out (3.2 s at
/// most after the arrival in 122 of 124 hosted moves, 22-24 December); the cushion is for a player who never does.
pub const ARRIVAL_ANSWERED: Duration = Duration::from_secs(2);
/// A move with no arrival seen (no udt 21 report, no teleport finished) is taken as arrived after
/// this long, so the scripts never stop for good.
pub const ARRIVAL_TIMEOUT: Duration = Duration::from_secs(120);
/// `D1_AH_SCRIPTS_LIST_RETRY`'s default, in seconds: a full list the client has not answered with
/// a udt 6 (`sensor_sense_update`) this long after it went out goes out again. ⚠ A stand-in
/// (run fg2f, 6 November: a list 0.3 s after the join, before the client's state refresh, was
/// never answered and the reveal never started; fg2e's was answered 11 s after, fg3b's 0.2 s).
pub const DEFAULT_LIST_RETRY_S: f64 = 10.0;
/// How many times an unanswered first full list goes out again before the start cushion counts
/// anyway.
pub const LIST_RETRIES: u32 = 5;

// ── the protocol ─────────────────────────────────────────────────────────────────────────────────

/// BullShcript's `ItemRef`.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, Serialize, Deserialize)]
pub struct ItemRef {
    pub bundle: u32,
    #[serde(rename = "typeId")]
    pub type_id: u8,
    #[serde(rename = "typeIndex")]
    pub type_index: i16,
}

/// BullShcript's `ItemChange`: `{item, kind, state, initial?}`. The sidecar adds `wire: {phase}`
/// to lifetime changes (PROTOCOL.md "The lifetime").
#[derive(Clone, Debug, PartialEq, Deserialize)]
pub struct ItemChange {
    pub item: ItemRef,
    pub kind: String,
    #[serde(default)]
    pub state: Value,
    #[serde(default)]
    pub initial: bool,
    #[serde(default)]
    pub wire: Option<Value>,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct PlayerInfo {
    pub key: String,
    pub slot: u32,
    /// The scripts' `all_players_are_ready()`. Without it the sidecar waits for a
    /// `player_spawned`, but the client spawns only once the lifetime is active, which the
    /// scripts set only after that wait: Restoration sat at pregame in-world, black (run fg7).
    /// ⚠ A stand-in: ready once the client answered a full list with its senses (udt 6). Live the
    /// host copied the client's own player-bundle state (B, whose `+8` it writes each tick) into
    /// the bundle's A about 0.6 s after its first senses; that copy is not decoded here yet.
    pub ready: bool,
}

/// Host → sidecar (tools/script-host/PROTOCOL.md). A row is named by `bundle` and `type_index`.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(tag = "type", rename_all = "snake_case")]
pub enum HostMsg {
    Hello {
        proto: u32,
        build: String,
        activity: String,
        /// Manifest identity for editions that share a script world. Older tables have no hash.
        #[serde(skip_serializing_if = "Option::is_none")]
        activity_hash: Option<u32>,
        #[serde(skip_serializing_if = "Option::is_none")]
        wrath_cache: Option<bool>,
        #[serde(skip_serializing_if = "Option::is_none")]
        bundles_path: Option<String>,
        #[serde(skip_serializing_if = "Option::is_none")]
        incidents_path: Option<String>,
        tick_hz: u32,
        /// `D1_AH_SCRIPTS_START_PHASE` (lab): start at this phase ordinal; omitted by default.
        #[serde(skip_serializing_if = "Option::is_none")]
        phase_index: Option<u32>,
        /// Where the scripts' random numbers start; without it every run draws the same ones.
        #[serde(skip_serializing_if = "Option::is_none")]
        seed: Option<u32>,
        /// [`crate::playlist_entries::week`]: the week the content's calendar has, for the activity that differs by it.
        #[serde(skip_serializing_if = "Option::is_none")]
        week: Option<u32>,
    },
    Start,
    Tick { now: u64 },
    Players { players: Vec<PlayerInfo> },
    PlayerSpawned { key: String },
    PlayerDied { key: String },
    /// `key`: whose console it was that tripped it; the report's body has the player's record before the trigger's name.
    Trigger {
        bundle: u32,
        type_index: i16,
        #[serde(skip_serializing_if = "Option::is_none")]
        key: Option<String>,
    },
    CinematicFinished {
        bundle: u32,
        type_index: i16,
        #[serde(skip_serializing_if = "Option::is_none")]
        key: Option<String>,
    },
    CinematicSkipped { bundle: u32, type_index: i16, key: String },
    /// `key`: the player the report is about, where its body names one (body selector 3: "picked up a Relic").
    Incident {
        id: u32,
        name_hash: u32,
        #[serde(skip_serializing_if = "Option::is_none")]
        key: Option<String>,
    },
    /// `D1_AH_SCRIPTS_INTERACTABLE`: the client used interactable objects, by identifier hash. An object without one is named
    /// by nothing but its place (`at`) and by who used it (`key`): the sidecar finds it among those the scripts have enabled.
    Interaction {
        names: Vec<u32>,
        #[serde(skip_serializing_if = "Option::is_none")]
        key: Option<String>,
        #[serde(skip_serializing_if = "Option::is_none")]
        at: Option<[f32; 3]>,
        /// The user's class, where the player store says it: 0 Titan, 1 Hunter, 2 Warlock.
        #[serde(skip_serializing_if = "Option::is_none")]
        class: Option<u8>,
    },
    /// On a scripted patrol: a member of the fireteam killed `count` enemies, in whichever public area.
    Kill { key: String, count: u32 },
    /// On a scripted patrol: a member of the fireteam did something else its missions count, `count` times: `emote`, `gather` (a
    /// chest or a material node opened) or `orb` (an orb made).
    Deed { what: std::borrow::Cow<'static, str>, count: u32 },
    /// On a scripted patrol: a member of the fireteam dropped the mission.
    MissionDropped {},
    /// The client's pickup incident carried an enabled loot row's material.
    Loot { materials: Vec<u32> },
    SquadAlive { bundle: u32, type_index: i16, count: i32 },
    /// A squad record's state byte (squad B image `+0x19`, [`SquadSense`]) on a decoded change. Some squads (one Taken knight
    /// boss seen on Our servers, 15 Dec) never change their live count but do change this byte; the sidecar reads it only for those.
    SquadState { bundle: u32, type_index: i16, state: u8 },
    /// `D1_AH_SCRIPTS_SQUAD_GENERATION`: the bodies a squad lost, per cell, since its generation began.
    SquadTally { bundle: u32, type_index: i16, tally: Vec<i32> },
    /// In a public area's run: the scripts are to begin this public event, whose rows' names begin with `name`.
    PublicEvent { name: String },
    /// In a public area's run, of the squads of the event that is on: how many each has lost since it came.
    SquadLost { bundle: u32, type_index: i16, count: i32 },
    /// In a public area's run: how often the members' games have said one of the running event's incidents, in all since the run
    /// began. `type_index`: the event's objective.
    EventIncident { bundle: u32, type_index: i16, name_hash: u32, count: i32 },
    /// `D1_AH_SCRIPTS_SQUAD_GENERATION`: how many of a squad stand at the firing area of its task.
    SquadAtArea { bundle: u32, type_index: i16, count: i32 },
    /// `D1_AH_SCRIPTS_SQUAD_GENERATION`: a member of the squad has seen somebody.
    SquadEngaged { bundle: u32, type_index: i16, engaged: bool },
    /// The squad a squad's members were told to put down (`<squad>.drop_squad`): the client took drop `drop_id`, or is done.
    SquadDropAck { bundle: u32, type_index: i16, drop_id: i32, in_progress: bool },
    /// `D1_AH_SCRIPTS_HOP_ONS`: a hop-on's effect is on something, or no longer on anything.
    HopOn { bundle: u32, type_index: i16, active: bool },
    /// `D1_AH_SCRIPTS_HOP_ONS`: a ghost link's report: a Ghost has scanned it, and the number of the scan it is of.
    GhostScan { bundle: u32, type_index: i16, done: bool, epoch: i32 },
    /// A zone the scripts bound a `capturable` to is captured (the client's incident 1338).
    Capturable { bundle: u32, type_index: i16, sense: CaptureSense },
    /// `D1_AH_SCRIPTS_OBJECT_STATES`: an object the scripts made stands in the client's world, or stopped standing.
    ObjectAlive { bundle: u32, type_index: i16, alive: bool },
    /// `D1_AH_SCRIPTS_OBJECT_STATES`: somebody carries the object (`key` the player, when it is one of ours).
    ObjectHeld { bundle: u32, type_index: i16, held: bool, #[serde(skip_serializing_if = "Option::is_none")] key: Option<String> },
    /// `D1_AH_SCRIPTS_DEVICE_ROWS`: a door, bridge, switch: where the client says it is, and the counter of the last order it took.
    Device { bundle: u32, type_index: i16, position: f32, position_stamp: i32 },
    /// `D1_AH_SCRIPTS_OBJECT_STATES`: how many objects stand in a safe zone, of those its filter names.
    SafeZone { bundle: u32, type_index: i16, inside: i32 },
    /// `D1_AH_SCRIPTS_OBJECT_STATES`: every player stands in the player monitor's volume, or no longer.
    MonitorAll { bundle: u32, type_index: i16, all: bool },
    /// `D1_AH_SCRIPTS_PLAYER_MONITOR`: a player monitor's count of players inside, as the client
    /// reports it (udt 6 kind 0x1C).
    PlayerMonitor { bundle: u32, type_index: i16, count: u32 },
    /// `D1_AH_SCRIPTS_MEMBER_STATES`: a named member's B as the client reports it (udt 6 kind 2, `0x808005D9`): the incarnation
    /// it applied, the command script cookie it took, its current atom (the atom count once the script ended),
    /// creation failed; and, with the row knobs, the script's heartbeat, which goes up every few seconds while an atom runs.
    ActorState {
        bundle: u32,
        type_index: i16,
        generation: i32,
        cookie: i32,
        pc: i32,
        #[serde(skip_serializing_if = "Option::is_none")]
        heartbeat: Option<i32>,
        failed: bool,
    },
    /// `D1_AH_SCRIPTS_MEMBER_STATES`: how much health a named member's unit has left, 0 to 1 (`+0x3C` of the same report); only
    /// of the unit that stands.
    ActorHealth { bundle: u32, type_index: i16, fraction: f32 },
    /// The same of its second health (`+0x40`), with the row knobs: a shield's, or that of a boss' part which can be hurt by
    /// itself.
    ActorShield { bundle: u32, type_index: i16, fraction: f32 },
    /// `D1_AH_SCRIPTS_MEMBER_STATES`: the drop a named member's unit took from its row (`+0x30` of the same report) and whether
    /// it is still at it (`+0x34`); only of the unit that stands.
    ActorDropAck { bundle: u32, type_index: i16, drop_id: i32, in_progress: bool },
    /// `D1_AH_SCRIPTS_MEMBER_STATES`, with the row knobs: which of the up to four events its row asks for have come to a named
    /// member (`+0x2C` of the same report, a bit each), and for which of the row's numbers (`+0x1C`); only of the unit that
    /// stands.
    ActorEvents { bundle: u32, type_index: i16, counts: [i32; 4], fired: u8 },
    /// `D1_AH_SCRIPTS_MEMBER_STATES`: a passenger seat's B (udt 6 kind 0x25, `0x8080228D`): the generation the client committed
    /// and the passenger it holds (`null`: none).
    PassengerState { bundle: u32, type_index: i16, generation: i32, passenger: Option<serde_json::Value> },
    /// The bundles whose threads run (a public bubble's, from stream G; those of every slice set a
    /// present player is in), and `passed`: the bundles every present player is in or beyond now (the
    /// scripts' `area_passed()`; it shrinks when somebody goes back, see [`Whereabouts::passed`]).
    ActiveBundles { bundles: Vec<u32>, passed: Vec<u32> },
    /// One public event of a bundle starts: the bundle joins the active set.
    EventStart { bundle: u32, event_id: u32 },
    /// One public event stops: the bundle leaves the active set.
    EventStop { bundle: u32, event_id: u32 },
    /// `D1_AH_HARD_WIPE`: the membership hard-wipe handshake completed (tools/script-host PROTOCOL.md
    /// `hard_wipe`); the sidecar resets the running phase (`resetCurrentPhase`) and places its objects anew.
    HardWipe,
    /// `D1_SANDBOX=1`: one `sandbox` control line for the running mission (`phase N`, `place SQUAD [COUNT]`, `clear SQUAD|all`,
    /// `trigger NAME`, `list`), the words after `sandbox`; the sidecar checks them and logs why it refused one.
    Sandbox { args: Vec<String> },
    End,
}

/// A public instance cannot resolve a mission player label. Keep the
/// original identity and object coordinates until the mission drains it.
#[derive(Clone, Copy, Debug, Default)]
pub struct PublicInteraction {
    pub hash: Option<u32>,
    pub player: Option<[u8; 8]>,
    pub at: Option<[f32; 3]>,
}
pub type InteractionQueue = Arc<Mutex<VecDeque<PublicInteraction>>>;

/// Whole udt 18 struct images a public instance's connection reported, waiting for the mission
/// bridge its join named (`D1_AH_SCRIPTS_PUBLIC_INCIDENTS`).
/// Each entry is the udt 18 struct image and the player key of the member who sent it.
pub type IncidentQueue = Arc<Mutex<VecDeque<(Vec<u8>, Option<[u8; 8]>)>>>;

/// The udt 6 squad and player-monitor counts a public instance's connection reported, waiting for
/// the mission bridge its join named (`D1_AH_SCRIPTS_PUBLIC_SENSE`).
pub type SenseQueue = Arc<Mutex<VecDeque<SenseParcel>>>;
/// One udt 6 update's squad and monitor counts, squad states, squad tallies and row states.
pub type SenseParcel = (Vec<crate::sense::SquadCount>, Vec<SquadSense>, Vec<crate::sense::SquadTally>, Vec<crate::sense::RowStateSense>);

/// Players a public instance saw ready (`D1_AH_SCRIPTS_READY_ON_SENSE`), waiting for one mission
/// bridge: the player key and the id of the public instance that saw it.
pub type ReadyQueue = Arc<Mutex<VecDeque<(String, u64)>>>;

/// `D1_AH_SCRIPTS_PLAYER_MONITOR` (only `1` is on): the client's player monitor counts (udt 6
/// kind 0x1C) go to the sidecar as `player_monitor` (needs `D1_AH_SENSE_SCHEMAS` for kind 0x1C).
pub fn player_monitor_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_PLAYER_MONITOR").is_ok_and(|v| v.trim() == "1")
}

/// The numbers of the up to four events a named member's row asks for, as its unit holds them, and a bit for each that has come.
fn member_events(image: &[u8]) -> ([i32; 4], u8) {
    let i32_at = |at: usize| image.get(at..at + 4).map_or(0, |s| i32::from_le_bytes(s.try_into().unwrap()));
    ([0x1C, 0x20, 0x24, 0x28].map(i32_at), (i32_at(0x2C) & 0xF) as u8)
}

/// Where a member's report has its health, and its second one.
pub(crate) const MEMBER_HEALTH: usize = 0x3C;
pub(crate) const MEMBER_SHIELD: usize = 0x40;

/// The health `at` that place (0 to 1, in steps of 1/14) in the report of a member that was made; nothing when it says the same
/// as `last`, the incarnation and health read before. Seen on Skolas: 1 (left out) while he stood unhurt, 0.964 after the first hits.
/// A new incarnation that reads exactly as the old one did left its health out: the value is the old one's, and it is unhurt.
fn member_health(image: &[u8], at: usize, last: &mut Option<(i32, f32)>) -> Option<f32> {
    let applied = i32::from_le_bytes(image.get(0..4)?.try_into().ok()?);
    let health = f32::from_le_bytes(image.get(at..at + 4)?.try_into().ok()?);
    if applied <= 0 || !(0.0..=1.0).contains(&health) || *last == Some((applied, health)) {
        return None;
    }
    let left_out = last.replace((applied, health)).is_some_and(|l| l.1 == health);
    Some(if left_out { 1.0 } else { health })
}

/// `D1_AH_SCRIPTS_MEMBER_STATES` (only `1` is on): the client's named-member reports (udt 6 kind 2) and
/// passenger seat reports (kind 0x25) go to the sidecar as `actor_state` / `passenger_state` (needs
/// `D1_AH_SENSE_SCHEMAS` with `2:0x808005D9` and `0x25:0x8080228D`). Off, they are decoded but not sent.
pub fn member_states_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_MEMBER_STATES").is_ok_and(|v| v.trim() == "1")
}

/// `D1_SANDBOX` (only `1` is on): the control file's `sandbox` lines act on the running mission (#1150).
pub fn sandbox_knob() -> bool {
    std::env::var("D1_SANDBOX").is_ok_and(|v| v.trim() == "1")
}

/// `D1_SANDBOX` `scale`: a squad state's `roster` cells and `bodies` times `factor`, rounded. A cell with
/// members keeps at least one, an empty one stays empty, and a cell never passes what the row holds (`i16`).
fn scale_squad_state(state: &mut Value, factor: f64) {
    let scale = |v: &Value| -> Option<Value> {
        let n = v.as_i64()?;
        let out = if n > 0 { ((n as f64 * factor).round() as i64).clamp(1, i64::from(i16::MAX)) } else { n };
        Some(out.into())
    };
    if let Some(cells) = state.get_mut("roster").and_then(Value::as_array_mut) {
        for c in cells {
            if let Some(v) = scale(c) {
                *c = v;
            }
        }
    }
    if let Some(v) = state.get("bodies").and_then(scale) {
        state["bodies"] = v;
    }
}

/// `D1_AH_SCRIPTS_READY_ON_SENSE` (only `1` is on).
pub fn ready_on_sense_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_READY_ON_SENSE").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_START_ON_SENSE` (only `1` is on): with `D1_AH_SCRIPTS_READY_ON_SENSE`, the
/// client's first player-row sense also ends the start cushion (the old behaviour; it arrives
/// during the initial slice load, so off, the start waits for `D1_AH_SCRIPTS_START_DELAY`).
pub fn start_on_sense_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_START_ON_SENSE").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES` (only `1` is on): entering a private slice set the mission
/// host's list has a relist for sends that list, as a phase's named slice set does.
pub fn relist_private_slices_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_RELIST_PUBLIC_SLICES` (only `1` is on; needs `D1_AH_SCRIPTS_PUBLIC_START_LIST`):
/// in a world where a public slice set's own globals name rows the mission host's earlier lists do
/// not, entering any of its public sets (the start again too) sends that set's list, as the live
/// mission host did on every entry (three captures, 51539: 200, 202, 204). Other worlds: no change.
pub fn relist_public_slices_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_RELIST_PUBLIC_SLICES").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_SKIP_STOP` (only `1` is on): a skipped cinematic (incident 1726) first gets its
/// stop row sent to the client; the scripts move on at the client's 891 (A Guardian Rises' order).
pub fn skip_stop_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_SKIP_STOP").is_ok_and(|v| v.trim() == "1")
}

/// How long a skipped cinematic waits for the client's 891 before the scripts move on anyway.
/// A stand-in bound (not from the game's data).
const SKIP_STOP_WAIT: Duration = Duration::from_secs(5);

/// `D1_AH_SCRIPTS_PUBLIC_INCIDENTS` (only `1` is on): incidents the client reports on a public
/// instance's connection also reach the mission bridge its join named.
pub fn public_incidents_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_PUBLIC_INCIDENTS").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_PUBLIC_SENSE=1` (default off): the squad and player-monitor counts a public
/// instance's connection reports go to the mission bridge its join named. The client senses a row
/// on the connection whose list holds it, so a mission's rows served from a public region (the
/// Vault of Glass plates in 224) are counted there, where no script runs. The reports of the mission's objects, zones,
/// effects and scans go the same way, from the member whose game runs the area.
pub fn public_sense_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_PUBLIC_SENSE").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_INTERACTABLE` (only `1` is on), read as the row encoders read it.
pub fn interactable_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_INTERACTABLE").is_ok_and(|v| v.trim() == "1")
}

/// The process-wide link from a mission host's id to its bridge: the live client sends the
/// `interaction` incident to the public host it stands in, and the join of that public instance
/// names the mission host. Entries are weak: a bridge that stops is gone from the link.
#[derive(Default)]
pub struct InteractionLinks {
    queues: Mutex<HashMap<u64, std::sync::Weak<Mutex<VecDeque<PublicInteraction>>>>>,
    /// `D1_AH_SCRIPTS_READY_ON_SENSE`: the same link for "this player is ready".
    ready: Mutex<HashMap<u64, std::sync::Weak<Mutex<VecDeque<(String, u64)>>>>>,
    /// `D1_AH_SCRIPTS_PUBLIC_INCIDENTS`: the same link for whole incident images.
    incidents: Mutex<HashMap<u64, std::sync::Weak<Mutex<VecDeque<(Vec<u8>, Option<[u8; 8]>)>>>>>,
    /// `D1_AH_SCRIPTS_PUBLIC_SENSE`: the same link for udt 6 counts.
    senses: Mutex<HashMap<u64, std::sync::Weak<Mutex<VecDeque<SenseParcel>>>>>,
}

impl InteractionLinks {
    pub fn insert(&self, mission_host: u64, queue: &InteractionQueue) {
        let mut m = self.queues.lock().unwrap_or_else(|e| e.into_inner());
        m.retain(|_, w| w.strong_count() > 0);
        m.insert(mission_host, Arc::downgrade(queue));
    }

    /// Remove `mission_host`'s entry only if it is still `queue`'s (a newer bridge registered
    /// under the same id keeps its own).
    pub fn remove_if_same(&self, mission_host: u64, queue: &InteractionQueue) {
        let mut m = self.queues.lock().unwrap_or_else(|e| e.into_inner());
        if m.get(&mission_host).is_some_and(|w| std::ptr::eq(w.as_ptr(), Arc::as_ptr(queue))) {
            m.remove(&mission_host);
        }
    }

    pub fn insert_ready(&self, mission_host: u64, queue: &ReadyQueue) {
        let mut m = self.ready.lock().unwrap_or_else(|e| e.into_inner());
        m.retain(|_, w| w.strong_count() > 0);
        m.insert(mission_host, Arc::downgrade(queue));
    }

    /// As [`Self::remove_if_same`], for the ready queue.
    pub fn remove_ready_if_same(&self, mission_host: u64, queue: &ReadyQueue) {
        let mut m = self.ready.lock().unwrap_or_else(|e| e.into_inner());
        if m.get(&mission_host).is_some_and(|w| std::ptr::eq(w.as_ptr(), Arc::as_ptr(queue))) {
            m.remove(&mission_host);
        }
    }

    /// Tell `mission_host`'s bridge that player `key` is ready, as seen by public instance `via`;
    /// false if no live bridge is registered under it.
    pub fn deliver_ready(&self, mission_host: u64, key: &str, via: u64) -> bool {
        let mut m = self.ready.lock().unwrap_or_else(|e| e.into_inner());
        match m.get(&mission_host).and_then(std::sync::Weak::upgrade) {
            Some(q) => {
                q.lock().unwrap_or_else(|e| e.into_inner()).push_back((key.to_string(), via));
                true
            }
            None => {
                m.remove(&mission_host);
                false
            }
        }
    }

    pub fn insert_senses(&self, mission_host: u64, queue: &SenseQueue) {
        let mut m = self.senses.lock().unwrap_or_else(|e| e.into_inner());
        m.retain(|_, w| w.strong_count() > 0);
        m.insert(mission_host, Arc::downgrade(queue));
    }

    /// As [`Self::remove_if_same`], for the sense queue.
    pub fn remove_senses_if_same(&self, mission_host: u64, queue: &SenseQueue) {
        let mut m = self.senses.lock().unwrap_or_else(|e| e.into_inner());
        if m.get(&mission_host).is_some_and(|w| std::ptr::eq(w.as_ptr(), Arc::as_ptr(queue))) {
            m.remove(&mission_host);
        }
    }

    /// Queue one udt 6 update's counts and row states a public instance received for `mission_host`'s bridge;
    /// false if no live bridge is registered under it.
    pub fn deliver_senses(
        &self,
        mission_host: u64,
        counts: &[crate::sense::SquadCount],
        squads: &[SquadSense],
        tallies: &[crate::sense::SquadTally],
        rows: &[crate::sense::RowStateSense],
    ) -> bool {
        let mut m = self.senses.lock().unwrap_or_else(|e| e.into_inner());
        match m.get(&mission_host).and_then(std::sync::Weak::upgrade) {
            Some(q) => {
                q.lock().unwrap_or_else(|e| e.into_inner()).push_back((counts.to_vec(), squads.to_vec(), tallies.to_vec(), rows.to_vec()));
                true
            }
            None => {
                m.remove(&mission_host);
                false
            }
        }
    }

    pub fn insert_incidents(&self, mission_host: u64, queue: &IncidentQueue) {
        let mut m = self.incidents.lock().unwrap_or_else(|e| e.into_inner());
        m.retain(|_, w| w.strong_count() > 0);
        m.insert(mission_host, Arc::downgrade(queue));
    }

    /// As [`Self::remove_if_same`], for the incident queue.
    pub fn remove_incidents_if_same(&self, mission_host: u64, queue: &IncidentQueue) {
        let mut m = self.incidents.lock().unwrap_or_else(|e| e.into_inner());
        if m.get(&mission_host).is_some_and(|w| std::ptr::eq(w.as_ptr(), Arc::as_ptr(queue))) {
            m.remove(&mission_host);
        }
    }

    /// Queue a whole udt 18 struct `image` a public instance received from the player `from` for
    /// `mission_host`'s bridge; false if no live bridge is registered under it.
    pub fn deliver_incidents(&self, mission_host: u64, image: &[u8], from: Option<[u8; 8]>) -> bool {
        let mut m = self.incidents.lock().unwrap_or_else(|e| e.into_inner());
        match m.get(&mission_host).and_then(std::sync::Weak::upgrade) {
            Some(q) => {
                q.lock().unwrap_or_else(|e| e.into_inner()).push_back((image.to_vec(), from));
                true
            }
            None => {
                m.remove(&mission_host);
                false
            }
        }
    }

    /// Queue `hash` for `mission_host`'s bridge; false if no live bridge is registered under it.
    pub fn deliver(&self, mission_host: u64, hash: u32) -> bool {
        self.deliver_use(mission_host, PublicInteraction { hash: Some(hash), ..Default::default() })
    }

    pub fn deliver_use(&self, mission_host: u64, report: PublicInteraction) -> bool {
        let mut m = self.queues.lock().unwrap_or_else(|e| e.into_inner());
        match m.get(&mission_host).and_then(std::sync::Weak::upgrade) {
            Some(q) => {
                q.lock().unwrap_or_else(|e| e.into_inner()).push_back(report);
                true
            }
            None => {
                m.remove(&mission_host);
                false
            }
        }
    }
}

static INTERACTION_LINKS: std::sync::OnceLock<InteractionLinks> = std::sync::OnceLock::new();

/// The process's one [`InteractionLinks`].
pub fn interaction_links() -> &'static InteractionLinks {
    INTERACTION_LINKS.get_or_init(InteractionLinks::default)
}

/// What a mission bridge routes to one public instance (see [`PublicRowLinks`]): the row values for
/// keys the bridge's own list does not name, and the activity flag list, both replacing what is
/// waiting. The receiver drains it on its own poll and keeps only the keys its list names.
#[derive(Debug, Default)]
pub struct PublicInbox {
    pub rows: Vec<(RowKey, Row)>,
    /// `Some(list)` when the flag list changed since the last drain (an empty list is a clear).
    pub flags: Option<Vec<u32>>,
    /// The fireteam's size, when it changed since the last drain.
    pub party: Option<u8>,
}

pub type PublicInboxRef = Arc<Mutex<PublicInbox>>;

#[derive(Default)]
struct MissionRouted {
    /// The bridge that routes here (its interaction queue's address; 0 until one does).
    owner: usize,
    /// The current value of every row routed, for a public instance that registers later.
    rows: BTreeMap<RowKey, Row>,
    flags: Option<Vec<u32>>,
    /// The fireteam's size: the players', not a run's, so a new run keeps it.
    party: Option<u8>,
    inboxes: Vec<std::sync::Weak<Mutex<PublicInbox>>>,
}

/// `D1_AH_SCRIPTS_INTERACTABLE`: the process-wide route from a mission bridge to the public
/// instances beside it. The live mission host did not name the public bubble's rows; its public
/// host served them, so the mission script's writes to those rows (placements, filters) and its
/// activity flags reach the client through the public instance. Same pattern as
/// [`InteractionLinks`]: the bridge pushes into the receivers' inboxes, each receiver drains its own
/// inbox on its poll, and no lock is held beyond one push.
#[derive(Default)]
pub struct PublicRowLinks {
    missions: Mutex<HashMap<u64, MissionRouted>>,
}

impl PublicRowLinks {
    fn lock(&self) -> std::sync::MutexGuard<'_, HashMap<u64, MissionRouted>> {
        self.missions.lock().unwrap_or_else(|e| e.into_inner())
    }

    /// A public instance beside `mission_host` registers its inbox and at once receives the
    /// values routed so far (a public instance created later still sees the current state).
    pub fn register(&self, mission_host: u64, inbox: &PublicInboxRef) {
        let mut m = self.lock();
        let e = m.entry(mission_host).or_default();
        e.inboxes.retain(|w| w.strong_count() > 0);
        {
            let mut i = inbox.lock().unwrap_or_else(|e| e.into_inner());
            i.rows = e.rows.iter().map(|(k, r)| (*k, r.clone())).collect();
            i.flags = e.flags.clone();
            i.party = e.party;
        }
        e.inboxes.push(Arc::downgrade(inbox));
    }

    /// The mission's fireteam has `n` players now.
    pub fn route_party(&self, mission_host: u64, n: u8) {
        let mut m = self.lock();
        let e = m.entry(mission_host).or_default();
        e.party = Some(n);
        for inbox in e.inboxes.iter().filter_map(std::sync::Weak::upgrade) {
            inbox.lock().unwrap_or_else(|e| e.into_inner()).party = Some(n);
        }
    }

    /// Claim `mission_host`'s route for `owner`: a different bridge (a new run under the same id)
    /// starts from nothing.
    fn claim(e: &mut MissionRouted, owner: usize) {
        if e.owner != 0 && e.owner != owner {
            e.rows.clear();
            e.flags = None;
        }
        e.owner = owner;
    }

    /// The bridge produced `row` for `key`: a key its own list does not name, or a console's.
    pub fn route_row(&self, mission_host: u64, owner: usize, key: RowKey, row: &Row) {
        let mut m = self.lock();
        let e = m.entry(mission_host).or_default();
        Self::claim(e, owner);
        e.rows.insert(key, row.clone());
        e.inboxes.retain(|w| match w.upgrade() {
            Some(inbox) => {
                let mut i = inbox.lock().unwrap_or_else(|e| e.into_inner());
                i.rows.retain(|(k, _)| *k != key);
                i.rows.push((key, row.clone()));
                true
            }
            None => false,
        });
    }

    /// The bridge's activity flag list changed.
    pub fn route_flags(&self, mission_host: u64, owner: usize, flags: &[u32]) {
        let mut m = self.lock();
        let e = m.entry(mission_host).or_default();
        Self::claim(e, owner);
        e.flags = Some(flags.to_vec());
        e.inboxes.retain(|w| match w.upgrade() {
            Some(inbox) => {
                inbox.lock().unwrap_or_else(|e| e.into_inner()).flags = Some(flags.to_vec());
                true
            }
            None => false,
        });
    }

    /// The bridge `owner` stopped: its values go (a newer bridge's stay).
    pub fn forget_if(&self, mission_host: u64, owner: usize) {
        let mut m = self.lock();
        if let Some(e) = m.get_mut(&mission_host) {
            if e.owner == owner {
                e.rows.clear();
                e.flags = None;
                e.owner = 0;
            }
            if e.inboxes.iter().all(|w| w.strong_count() == 0) && e.owner == 0 {
                m.remove(&mission_host);
            }
        }
    }
}

static PUBLIC_ROW_LINKS: std::sync::OnceLock<PublicRowLinks> = std::sync::OnceLock::new();

/// The process's one [`PublicRowLinks`].
pub fn public_row_links() -> &'static PublicRowLinks {
    PUBLIC_ROW_LINKS.get_or_init(PublicRowLinks::default)
}

impl Drop for ScriptBridge {
    fn drop(&mut self) {
        if let Some(a) = self.ambient.take() {
            public_row_links().forget_if(a.route, a.owner);
        }
        if let Some((id, q)) = self.ready_link.take() {
            interaction_links().remove_ready_if_same(id, &q);
        }
        if let Some((id, q)) = self.incident_link.take() {
            interaction_links().remove_incidents_if_same(id, &q);
        }
        if let Some((id, q)) = self.sense_link.take() {
            interaction_links().remove_senses_if_same(id, &q);
        }
        if let Some((id, q)) = self.interaction_link.take() {
            public_row_links().forget_if(id, Arc::as_ptr(&q) as usize);
            interaction_links().remove_if_same(id, &q);
        }
    }
}

/// Sidecar → host (tools/script-host/PROTOCOL.md). Fields the bridge does not use are ignored.
#[derive(Clone, Debug, PartialEq, Deserialize)]
#[serde(tag = "type", rename_all = "snake_case")]
pub enum SidecarMsg {
    /// The reply to `hello`.
    Loaded {
        /// Rows built from the scripts' own declarations: their indices are not the game's, so
        /// their rows never go on the wire.
        #[serde(default)]
        stand_in: bool,
        #[serde(default)]
        stub: bool,
        #[serde(default)]
        drives_lifetime: bool,
        #[serde(default)]
        compile_errors: Vec<Value>,
    },
    /// The reply to `start`.
    Ready {
        #[serde(default)]
        unresolved: Vec<Value>,
        #[serde(default)]
        drives_lifetime: bool,
        /// The scripts that run (`D1_AH_PUBLIC_AMBIENT` reads it: none means nothing to serve).
        #[serde(default)]
        script_tags: Vec<Value>,
    },
    Rows {
        #[serde(alias = "rows")]
        changes: Vec<ItemChange>,
    },
    RowsCleared { items: Vec<ItemRef> },
    Phase {
        index: u32,
        #[serde(default)]
        name: Option<String>,
        #[serde(default)]
        name_hash: Option<Value>,
        #[serde(default)]
        slice_hash: Option<Value>,
        /// Not in protocol 1 (the phase names its slice by name and hash); accepted if sent.
        #[serde(default)]
        region: Option<u32>,
    },
    /// With `player` (a key as the host sends them) the flag is that player's alone, else every player's.
    ActivityFlag {
        hash: u32,
        active: bool,
        #[serde(default)]
        player: Option<String>,
    },
    /// The scripts have the host say an incident of the game's own: a line of the feed ("The Spire is forming"). The live
    /// mission hosts sent theirs with the head alone ([`incident_head`]; seen in one recorded raid).
    /// With `player` it is a line about him ("picked up a Relic"), with his record in it (body selector 3).
    Announce {
        name_hash: u32,
        #[serde(default)]
        player: Option<String>,
    },
    /// A public area's fight was called: `player`, who used an object there, takes part (PROTOCOL.md `takes_part`).
    TakesPart { player: String },
    /// One of the `item` that `player` called it with is spent (PROTOCOL.md `spend`).
    Spend { item: u32, player: String },
    /// That fight was won: everybody who took part is paid `prize`, `player`, who called it, the most (PROTOCOL.md `reward`).
    Reward {
        prize: String,
        #[serde(default)]
        player: Option<String>,
    },
    /// A patrol's mission is done: every present member is paid, and told so by `bounty_complete` and `incident` (a name's
    /// hash; one of [`crate::completion::PATROL_DONE_CHAINS`]' second ones).
    PatrolMission {
        reputation: u32,
        glimmer: u32,
        #[serde(default)]
        xp: u32,
        #[serde(default)]
        incident: Option<u32>,
        /// Strange Coins.
        #[serde(default)]
        coins: u32,
    },
    /// A round of the Prison of Elders is won: every present member is paid for it.
    PrisonRound { round: u32 },
    /// The answer to `event_start` / `event_stop`: `started`, `stopped` or `refused`.
    Event {
        bundle: u32,
        #[serde(default)]
        event_id: Option<u32>,
        state: String,
        #[serde(default)]
        reason: Option<String>,
    },
    WrathCache { player: String },
    ActivityComplete {},
    Ended {},
    HardWipeArmed {
        #[serde(default)]
        armed: bool,
    },
    /// Every player the scripts know is dead (`dead`; a sidecar that does not say so means yes), or one lives again.
    AllDead {
        #[serde(default = "yes")]
        dead: bool,
    },
    /// Somebody who is no player of the client's stood by a player who lies in a darkness zone and could not get it up: the
    /// respawn is open until it is back ([`ScriptBridge::wipe_light_on`]).
    RespawnOpen {},
    TickDone { now: u64 },
    Log { text: String },
    Error {
        text: String,
        #[serde(default)]
        fatal: bool,
    },
    Done {},
    Snapshot {},
    Bye {},
}

fn yes() -> bool {
    true
}

/// A hash the sidecar may send as a number or a `"0x…"` string.
fn hash_value(v: &Value) -> Option<u32> {
    match v {
        Value::Number(n) => n.as_u64().and_then(|n| u32::try_from(n).ok()),
        Value::String(s) => u32::from_str_radix(s.trim_start_matches("0x"), 16).ok(),
        _ => None,
    }
}

/// Parse one line from the sidecar. `Ok(None)` for a blank line.
pub fn parse_sidecar_line(line: &str) -> Result<Option<SidecarMsg>, String> {
    let line = line.trim();
    if line.is_empty() {
        return Ok(None);
    }
    serde_json::from_str(line).map(Some).map_err(|e| format!("{e}: {line:.200}"))
}

/// A run's own seed for its scripts, from the clock: 1 to 2^31 - 2, the range of their generator.
fn run_seed() -> u32 {
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap_or_default();
    (now.as_micros() % 0x7FFF_FFFE) as u32 + 1
}

/// One host message as its line (no newline).
pub fn host_line(msg: &HostMsg) -> String {
    serde_json::to_string(msg).expect("host messages always serialise")
}

// ── the link ─────────────────────────────────────────────────────────────────────────────────────

pub enum LinkEvent {
    Msg(SidecarMsg),
    Closed(String),
}

/// The bridge's side of a sidecar. [`ProcessLink`] in a host; a test double in the tests.
pub trait SidecarLink: Send {
    fn send(&mut self, msg: &HostMsg) -> Result<(), String>;
    fn poll(&mut self) -> Option<LinkEvent>;
}

/// A sidecar process. Its stdin and stdout are serviced by their own threads, so neither a slow
/// sidecar nor a full pipe ever blocks the connection loop. The child is killed on drop.
pub struct ProcessLink {
    child: std::process::Child,
    to: mpsc::Sender<String>,
    from: mpsc::Receiver<LinkEvent>,
}

impl ProcessLink {
    pub fn spawn(command: &[String], env: &[(String, String)]) -> Result<Self, String> {
        use std::io::{BufRead, Write};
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
        let mut stdin = child.stdin.take().ok_or("sidecar stdin")?;
        let stdout = child.stdout.take().ok_or("sidecar stdout")?;
        let stderr = child.stderr.take().ok_or("sidecar stderr")?;
        let (to, lines) = mpsc::channel::<String>();
        let (tx, from) = mpsc::channel();
        let spawn = |name: &str, f: Box<dyn FnOnce() + Send>| {
            std::thread::Builder::new().name(name.into()).spawn(f).map(|_| ()).map_err(|e| e.to_string())
        };
        spawn(
            "d1-ah-sidecar-in",
            Box::new(move || {
                for line in lines {
                    if stdin.write_all(line.as_bytes()).and_then(|_| stdin.write_all(b"\n")).and_then(|_| stdin.flush()).is_err() {
                        return;
                    }
                }
            }),
        )?;
        spawn(
            "d1-ah-sidecar-out",
            Box::new(move || {
                for line in std::io::BufReader::new(stdout).lines() {
                    let Ok(line) = line else { break };
                    match parse_sidecar_line(&line) {
                        Ok(Some(m)) => {
                            if tx.send(LinkEvent::Msg(m)).is_err() {
                                return;
                            }
                        }
                        Ok(None) => {}
                        Err(e) => tracing::warn!("sidecar sent a line the bridge cannot read: {e}"),
                    }
                }
                let _ = tx.send(LinkEvent::Closed("the sidecar closed its output".into()));
            }),
        )?;
        spawn(
            "d1-ah-sidecar-err",
            Box::new(move || {
                for line in std::io::BufReader::new(stderr).lines().map_while(Result::ok) {
                    tracing::info!("sidecar: {line}");
                }
            }),
        )?;
        Ok(Self { child, to, from })
    }
}

impl SidecarLink for ProcessLink {
    fn send(&mut self, msg: &HostMsg) -> Result<(), String> {
        self.to.send(host_line(msg)).map_err(|_| "the sidecar input thread is gone".to_string())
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

impl Drop for ProcessLink {
    fn drop(&mut self) {
        let _ = self.child.kill();
        let _ = self.child.wait();
    }
}

// ── configuration ────────────────────────────────────────────────────────────────────────────────

/// The hash a run's grant goes under: the launched playlist's, else the served activity's.
fn grant_hash(playlist: Option<u32>, served: u32) -> u32 {
    playlist.filter(|h| *h != 0 && *h != served).unwrap_or(served)
}

/// One scripted activity (a line of `D1_AH_SCRIPTS_ACTIVITIES`).
#[derive(Clone, Debug)]
pub struct ScriptedActivity {
    pub index: u16,
    /// The `@activity` name the sidecar runs, e.g. `cine_reveal`.
    pub activity: String,
    /// The activity's hash (for the rewards call), `hash=`; 0 when not given.
    pub hash: u32,
    /// The group hash the world's list is in, as for the world table.
    pub group: u32,
    /// Every row of the world's list, with its served value.
    pub rows: Vec<(RowKey, Row)>,
    pub lifetime: RowKey,
    /// The list's `@phase` (decoded value), else the launch phase (`D1_AH_SENSOR_PHASE`), as the
    /// world table builds it. Stream R's Crucible worlds start at it; the script bridge starts at
    /// [`Self::initial_lifetime`].
    pub lifetime_state: i8,
    /// The `@phase` the list names itself, or the table line's `lifetime=`, if either does.
    pub listed_phase: Option<i8>,
    /// The spawn team written into the player bundle's A value (`team=`, -1 by default).
    pub team: i32,
    pub authority: Option<d1_oracle::sensor::SensorAuthority>,
    pub bundles_path: Option<String>,
    /// Script bundle hash → live group hash.
    pub bundle_groups: HashMap<u32, u32>,
    /// Mission phase index → the region (slice-set id, `bubble << 3 | state`) it runs in. The
    /// sidecar names a phase's slice by name and hash; until content resolves those, the table says.
    pub regions: HashMap<u32, u32>,
    /// How the activity ends (`kind=cinematic`; gameplay otherwise): the lifetime's last value and
    /// the completion chain differ.
    pub end: EndKind,
    /// The activity's manifest hashes for the `activity_complete` body (`type=`, `type2=`,
    /// `place=`, with `hash=`). Without them the completion is not sent.
    pub hashes: Option<ActivityHashes>,
    /// The world (`world=`, else the activity name), for the generated tables.
    pub world: String,
    /// The start slice set (`start=`), when the table gives one.
    pub start: Option<u32>,
    /// The next activity of the story arc (`next=INDEX:HASH`): reported at completion.
    pub next: Option<(u16, u32)>,
    /// Slice set -> the bundle groups it loads (from the generated world tables).
    pub slice_groups: HashMap<u32, Vec<u32>>,
    /// Slice set -> its sensor list's rows (from the generated world tables): the list the client
    /// registers there, sent again in full when it moves to that set. Shared by every row of the
    /// table on the same world, group and team ([`SliceRowsCache`]).
    pub slice_rows: Arc<HashMap<u32, Vec<(RowKey, Row)>>>,
    /// Mission phase name hash -> its slice set, and slice (region) hash -> the bubble's first
    /// private slice set (from the generated world tables and their slice states).
    pub phase_slices: HashMap<u32, u32>,
    pub bubble_slices: HashMap<u32, u32>,
    /// Slice set -> the one valid public set of its world with the same region hash
    /// ([`GeneratedWorlds::public_twin`]): 161 -> 160 in A Stranger's Call.
    pub public_twins: HashMap<u32, u32>,
    /// Served values for records the start's list does not name, from the lists the step
    /// schedule serves on entering a slice set (`D1_AH_SCRIPTS_SLICE_LISTS`): the base image a
    /// script change builds on, and the value a slice set's full list carries until the scripts
    /// set one. Run fg2d: /6/1 from the encoder's default (no cast) never started; the step
    /// schedule's move-26 value (a one-element cast) did.
    pub values: HashMap<RowKey, Row>,
    /// `D1_AH_SCRIPTS_PUBLIC_START_LIST`: set for a story mission that starts in a public slice set
    /// ([`Self::use_public_start_list`]).
    pub mission_list: Option<MissionHostList>,
}

/// What the live mission host served for a story mission that starts in a public slice set: the
/// world's global rows and the private bubbles' shared rows, not the public start's whole list
/// (its public-bubble rows belong to the public hosts). Three live Restoration / Dark Within
/// captures (51539), decoded against the 56578 tables.
#[derive(Clone, Debug)]
pub struct MissionHostList {
    /// The public slice sets of the world (no relist for them, but see [`relist_public_slices_knob`]).
    pub public_slices: Vec<u32>,
    /// Private slice set -> the list the client holds there (its own list and the shared rows). With
    /// [`relist_public_slices_knob`] also the public sets, where one of them names rows of its own.
    pub relists: HashMap<u32, Vec<(RowKey, Row)>>,
    /// The public start slice set and the full relist the client gets when it first reports being
    /// there: the start's globals and the shared rows (the live host's first udt 6 followed it).
    pub start_relist: (u32, Vec<(RowKey, Row)>),
}

impl MissionHostList {
    /// Whether entering `region` relists although no phase names it: a private set with
    /// `private` (`D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES`); a public one has a relist only with its own knob.
    fn relists_on_entry(&self, region: u32, private: bool) -> bool {
        self.relists.contains_key(&region) && (private || self.public_slices.contains(&region))
    }
}

/// Every slice set's rows of one world, shared by the table's rows on that world (stream Q: the
/// table lists every bound PvE activity, and a world's heroic, nightfall and playlist copies would
/// otherwise each hold their own copy). Keyed by world, group, team and the lifetime name the base
/// gives (`params_for_list` reads those).
pub type SliceRowsCache = HashMap<(String, u32, i32, u8, i16), Arc<HashMap<u32, Vec<(RowKey, Row)>>>>;

impl ScriptedActivity {
    /// Parse `INDEX ACTIVITY GROUP LIST [hash=H] [kind=cinematic] [type=H type2=H place=H]
    /// [bundles=PATH] [map=B:G,...] [regions=P:R,...] [team=0]`, building
    /// the rows from LIST as the world table does (`sensor_list::params_for_list`).
    pub fn parse(
        line: &str,
        base: &d1_oracle::sensor::SensorPhaseUpdate,
        read: &dyn Fn(&str) -> Result<String, String>,
    ) -> Result<Self, String> {
        Self::parse_with(line, base, read, None)
    }

    /// [`Self::parse`] with the generated world tables: LIST may be `@generated` (the world's
    /// sensor list for `start=`, as `D1_AH_WORLDS` builds it), and the slice tables are filled.
    pub fn parse_with(
        line: &str,
        base: &d1_oracle::sensor::SensorPhaseUpdate,
        read: &dyn Fn(&str) -> Result<String, String>,
        worlds: Option<&crate::generated::GeneratedWorlds>,
    ) -> Result<Self, String> {
        Self::parse_cached(line, base, read, worlds, &mut SliceRowsCache::new())
    }

    /// [`Self::parse_with`], sharing each world's slice lists through `cache` (the whole table).
    pub fn parse_cached(
        line: &str,
        base: &d1_oracle::sensor::SensorPhaseUpdate,
        read: &dyn Fn(&str) -> Result<String, String>,
        worlds: Option<&crate::generated::GeneratedWorlds>,
        cache: &mut SliceRowsCache,
    ) -> Result<Self, String> {
        let f: Vec<&str> = line.split_whitespace().collect();
        if f.len() < 4 {
            return Err(format!("{line:?}: want `INDEX ACTIVITY GROUP LIST [hash=H] [kind=cinematic] [type=H type2=H place=H] [bundles=PATH] [map=B:G,...] [regions=P:R,...] [team=0] [world=W] [start=N] [lifetime=N] [next=I:H]`"));
        }
        let num = |s: &str| {
            s.strip_prefix("0x").map_or_else(|| s.parse::<u32>().ok(), |h| u32::from_str_radix(h, 16).ok())
        };
        let index: u16 = f[0].parse().map_err(|_| format!("{line:?}: bad index"))?;
        let group = num(f[2]).ok_or_else(|| format!("{line:?}: bad group"))?;
        let (mut hash, mut bundles_path, mut team) = (0, None, -1);
        let (mut bundle_groups, mut regions) = (HashMap::new(), HashMap::new());
        let (mut end, mut kind, mut kind2, mut place) = (EndKind::Gameplay, None, None, None);
        let (mut world, mut start, mut next, mut lifetime_first) = (f[1].to_string(), None, None, None);
        for t in &f[4..] {
            if let Some(v) = t.strip_prefix("hash=") {
                hash = num(v).ok_or_else(|| format!("{line:?}: bad hash"))?;
            } else if let Some(v) = t.strip_prefix("bundles=") {
                bundles_path = Some(v.to_string());
            } else if let Some(v) = t.strip_prefix("map=") {
                for pair in v.split(',') {
                    let (b, g) = pair.split_once(':').ok_or_else(|| format!("{line:?}: bad map {pair:?}"))?;
                    bundle_groups.insert(
                        num(b).ok_or_else(|| format!("{line:?}: bad bundle {b:?}"))?,
                        num(g).ok_or_else(|| format!("{line:?}: bad group {g:?}"))?,
                    );
                }
            } else if let Some(v) = t.strip_prefix("regions=") {
                for pair in v.split(',') {
                    let (p, r) = pair.split_once(':').ok_or_else(|| format!("{line:?}: bad regions {pair:?}"))?;
                    regions.insert(
                        num(p).ok_or_else(|| format!("{line:?}: bad phase {p:?}"))?,
                        num(r).ok_or_else(|| format!("{line:?}: bad region {r:?}"))?,
                    );
                }
            } else if let Some(v) = t.strip_prefix("kind=") {
                end = match v {
                    "cinematic" => EndKind::Cinematic,
                    "gameplay" => EndKind::Gameplay,
                    _ => return Err(format!("{line:?}: kind is cinematic or gameplay")),
                };
            } else if let Some(v) = t.strip_prefix("type2=") {
                kind2 = Some(num(v).ok_or_else(|| format!("{line:?}: bad type2"))?);
            } else if let Some(v) = t.strip_prefix("type=") {
                kind = Some(num(v).ok_or_else(|| format!("{line:?}: bad type"))?);
            } else if let Some(v) = t.strip_prefix("place=") {
                place = Some(num(v).ok_or_else(|| format!("{line:?}: bad place"))?);
            } else if let Some(v) = t.strip_prefix("team=") {
                team = v.parse().map_err(|_| format!("{line:?}: bad team"))?;
            } else if let Some(v) = t.strip_prefix("world=") {
                world = v.to_string();
            } else if let Some(v) = t.strip_prefix("start=") {
                start = Some(num(v).ok_or_else(|| format!("{line:?}: bad start"))?);
            } else if let Some(v) = t.strip_prefix("lifetime=") {
                lifetime_first = Some(v.parse::<i8>().map_err(|_| format!("{line:?}: bad lifetime"))?);
            } else if let Some(v) = t.strip_prefix("next=") {
                let (i, h) = v.split_once(':').ok_or_else(|| format!("{line:?}: next is INDEX:HASH"))?;
                let i = u16::try_from(num(i).ok_or_else(|| format!("{line:?}: bad next index"))?)
                    .map_err(|_| format!("{line:?}: bad next index"))?;
                next = Some((i, num(h).ok_or_else(|| format!("{line:?}: bad next hash"))?));
            } else {
                return Err(format!("{line:?}: unknown field {t:?}"));
            }
        }
        let text = if f[3] == "@generated" {
            let w = worlds.ok_or_else(|| format!("{line:?}: @generated needs the generated world tables (D1_AH_WORLDS)"))?;
            let s = start.ok_or_else(|| format!("{line:?}: @generated needs start="))?;
            if !w.slices.contains_key(&(world.clone(), s)) {
                return Err(format!("{line:?}: the world tables have no slice set {s} for {world}"));
            }
            w.sensor_list(&world, s)
        } else {
            read(f[3])?
        };
        let (mut slice_groups, mut phase_slices, mut bubble_slices) = (HashMap::new(), HashMap::new(), HashMap::new());
        let mut public_twins = HashMap::new();
        let mut slice_rows = Arc::new(HashMap::new());
        if let Some(w) = worlds {
            slice_rows = cache
                .entry((world.clone(), group, team, base.name_i8, base.name_sub))
                .or_insert_with(|| {
                    let mut rows = HashMap::new();
                    for s in w.slice_sets(&world) {
                        if let Ok(p) = crate::sensor_list::params_for_list(base, group, team, &w.sensor_list(&world, s)) {
                            rows.insert(s, p.clients.iter().map(Row::from_client).collect::<Vec<_>>());
                        }
                    }
                    Arc::new(rows)
                })
                .clone();
            for s in w.slice_sets(&world) {
                slice_groups.insert(s, w.slice_groups(&world, s));
                let Some(set) = w.slices.get(&(world.clone(), s)) else { continue };
                if !set.valid {
                    continue;
                }
                if let Some(h) = set.state_hash {
                    phase_slices.entry(h).or_insert(s);
                }
                if let (Some(h), false) = (set.region_hash, set.public) {
                    bubble_slices.entry(h).or_insert(s);
                }
                if let Some(t) = w.public_twin(&world, s) {
                    public_twins.insert(s, t);
                }
            }
        }
        let params = crate::sensor_list::params_for_list(base, group, team, &text).map_err(|e| format!("{}: {e:#}", f[3]))?;
        Ok(Self {
            index,
            activity: f[1].to_string(),
            hash,
            group,
            rows: params.clients.iter().map(Row::from_client).collect(),
            lifetime: RowKey { group, kind: params.name_i8, index: params.name_sub },
            lifetime_state: params.phase,
            listed_phase: lifetime_first.or_else(|| crate::sensor_list::listed_phase(&text)),
            team,
            authority: params.authority.clone(),
            bundles_path,
            bundle_groups,
            regions,
            end,
            hashes: match (kind, kind2, place) {
                (Some(kind), Some(kind2), Some(place)) if hash != 0 => {
                    Some(ActivityHashes { activity: hash, kind, kind2, place })
                }
                (None, None, None) => None,
                _ => return Err(format!("{line:?}: the completion body needs hash=, type=, type2= and place= together")),
            },
            world,
            start,
            next,
            slice_groups,
            slice_rows,
            phase_slices,
            bubble_slices,
            public_twins,
            values: HashMap::new(),
            mission_list: None,
        })
    }

    /// `D1_AH_SCRIPTS_PUBLIC_START_LIST`: when the activity's start slice set is public, the join
    /// list becomes [`GeneratedWorlds::mission_host_clients`] (the activity's `private_start`
    /// slice set's globals and the private bubbles' shared rows), and the client's move into a private slice set a phase names
    /// relists [`GeneratedWorlds::mission_host_relist_clients`]; any other move
    /// relists nothing. Served values already on a row are kept. Returns the join list's row count
    /// (the lifetime record included), or `None` when the start is not public (nothing changes; but a patrol's lists are its own).
    pub fn use_public_start_list(
        &mut self,
        w: &crate::generated::GeneratedWorlds,
        base: &d1_oracle::sensor::SensorPhaseUpdate,
    ) -> Result<Option<usize>, String> {
        self.use_public_start_list_with(w, base, false)
    }

    /// [`Self::use_public_start_list`], with `public_relists` also the relists of the public slice
    /// sets, where one of them names rows of its own ([`relist_public_slices_knob`]).
    pub fn use_public_start_list_with(
        &mut self,
        w: &crate::generated::GeneratedWorlds,
        base: &d1_oracle::sensor::SensorPhaseUpdate,
        public_relists: bool,
    ) -> Result<Option<usize>, String> {
        let Some(start) = self.start else { return Ok(None) };
        let patrol = self.activity.contains("patrol");
        let Some(set) = w.slices.get(&(self.world.clone(), start)) else { return Ok(None) };
        // A patrol that starts in a private area (Venus) has the same lists, from that area's own on.
        let public_start = set.public;
        if !public_start && !patrol {
            return Ok(None);
        }
        let private_start = w.activities.get(&self.index).and_then(|a| a.private_start);
        if private_start.is_none() && !patrol {
            return Err("has no private start slice set".into());
        }
        let rows_of = |this: &Self, clients: &[(u32, crate::generated::Client)], title: &str| -> Result<Vec<(RowKey, Row)>, String> {
            let text = crate::generated::GeneratedWorlds::clients_text(title, clients);
            let p = crate::sensor_list::params_for_list(base, this.group, this.team, &text).map_err(|e| format!("{e:#}"))?;
            Ok(p.clients
                .iter()
                .map(Row::from_client)
                .map(|(k, mut r)| {
                    // A value the activity already serves for the record (the hand world table, the step schedule) stays.
                    if let Some((_, old)) = this.rows.iter().find(|(m, _)| *m == k) {
                        r.a = r.a.or_else(|| old.a.clone());
                        r.b = r.b.or_else(|| old.b.clone());
                    } else if let Some(v) = this.served_value(&k) {
                        r = v;
                    }
                    (k, r)
                })
                .collect())
        };
        // A patrol's lists leave out the private bubbles' shared rows: its list never had them, and it loads without
        // (runs pat93f to pat96f). The live hosts' lists above are story missions'.
        let public_clients = |id: u32| if patrol { w.globals_only(&self.world, id) } else { w.mission_host_start_clients(&self.world, id) };
        let start_clients = |id: u32| if public_start { public_clients(id) } else { w.sensor_clients(&self.world, id) };
        let clients = if patrol {
            start_clients(start)
        } else {
            w.mission_host_clients(&self.world, private_start.expect("checked")).map_err(|e| format!("{e:#}"))?
        };
        let lifetime = clients.iter().any(|(g, c)| *g == self.lifetime.group && c.kind == self.lifetime.kind && c.index == self.lifetime.index);
        if !lifetime {
            return Err(format!("{}: the mission host's list lacks the lifetime record {}", self.activity, self.lifetime));
        }
        let rows = rows_of(self, &clients, &format!("{} mission host list (D1_AH_SCRIPTS_PUBLIC_START_LIST)", self.world))?;
        let n = rows.len() + 1;
        let mut relists = HashMap::new();
        for id in w.slice_sets(&self.world) {
            if w.slices.get(&(self.world.clone(), id)).is_some_and(|s| !s.public) {
                let c = if patrol { w.sensor_clients(&self.world, id) } else { w.mission_host_relist_clients(&self.world, id) };
                relists.insert(id, rows_of(self, &c, &format!("{} slice set {id}: mission host relist", self.world))?);
            }
        }
        let c = start_clients(start);
        let start_relist = (start, rows_of(self, &c, &format!("{} slice set {start}: mission host start relist", self.world))?);
        if public_relists {
            let known: HashSet<RowKey> = rows.iter().chain(&start_relist.1).map(|(k, _)| *k).collect();
            let public = w.public_slice_sets(&self.world);
            let adds = |id: &u32| {
                public_clients(*id)
                    .iter()
                    .any(|(g, c)| !known.contains(&RowKey { group: *g, kind: c.kind, index: c.index }))
            };
            if public.iter().any(adds) {
                // All of them: a set that adds nothing must still restore what the one before it left out.
                for id in public {
                    let c = public_clients(id);
                    relists.insert(id, rows_of(self, &c, &format!("{} slice set {id}: mission host public relist", self.world))?);
                }
            }
        }
        self.mission_list = Some(MissionHostList { public_slices: w.public_slice_sets(&self.world), relists, start_relist });
        self.rows = rows;
        Ok(Some(n))
    }

    /// The group that has the players' records: the lifetime's own, or the global one where that has none, which is a
    /// patrol's case (as [`crate::generated::player_bundle_index`]). The client stays on the loading screen until a record
    /// names its player (a scripted patrol, 24 December 2026).
    pub fn players_group(&self) -> u32 {
        let has = |g: u32| self.rows.iter().any(|(k, _)| k.group == g && k.kind == crate::row_encoders::KIND_PLAYER_BUNDLE);
        let global = crate::generated::GLOBAL_GROUP;
        if !has(self.lifetime.group) && has(global) { global } else { self.lifetime.group }
    }

    /// The lifetime value the bridge's first full list carries: the list's own `@phase`, else 0,
    /// the live hosts' first value in every mission at join and world load (live order 0 → 1 → 4
    /// → 6 → 8 for the reveal; notes/ps4-56578-wire-catalog-2026-11-05.md). Never the launch
    /// phase `D1_AH_SENSOR_PHASE`, which only arms the sensor path (lab-base serves 3): run fg2
    /// served 3 and then the scripts' 1, a step backwards, and the client stayed loading.
    pub fn initial_lifetime(&self) -> i8 {
        self.listed_phase.unwrap_or(LIVE_FIRST_LIFETIME)
    }

    /// Serve the world's own list (`D1_AH_WORLD_TABLE`'s row for this activity, the list the
    /// world table and mission step 0 serve) in the first full list: every record of it, with its
    /// values, and the bridge's own rows merged in (a row the world list does not name is kept;
    /// a row both name takes the world list's value, or the bridge's where the world list has
    /// none). The world list's `@phase` and `@authority` win when it names them; its start slice
    /// set stands in for a missing `start=`. Returns `(world rows, rows only the bridge names,
    /// rows with a value)`.
    pub fn merge_world_list(
        &mut self,
        base: &d1_oracle::sensor::SensorPhaseUpdate,
        group: u32,
        text: &str,
        start: Option<u32>,
    ) -> Result<(usize, usize, usize), String> {
        if group != self.group {
            return Err(format!("the world table's group {group:#010x} is not the bridge's {:#010x}", self.group));
        }
        let p = crate::sensor_list::params_for_list(base, group, self.team, text).map_err(|e| format!("{e:#}"))?;
        let lifetime = RowKey { group, kind: p.name_i8, index: p.name_sub };
        if lifetime != self.lifetime {
            return Err(format!("the world table's lifetime record {lifetime} is not the bridge's {}", self.lifetime));
        }
        let mut merged: Vec<(RowKey, Row)> = p.clients.iter().map(Row::from_client).collect();
        let world = merged.len();
        let mut only_ours = 0;
        for (k, ours) in &self.rows {
            match merged.iter_mut().find(|(m, _)| m == k) {
                Some((_, theirs)) => {
                    if theirs.a.is_none() {
                        theirs.a = ours.a.clone();
                    }
                    if theirs.b.is_none() {
                        theirs.b = ours.b.clone();
                    }
                }
                None => {
                    merged.push((*k, ours.clone()));
                    only_ours += 1;
                }
            }
        }
        let valued = merged.iter().filter(|(_, r)| r.a.is_some() || r.b.is_some()).count();
        self.rows = merged;
        if let Some(phase) = crate::sensor_list::listed_phase(text) {
            self.listed_phase = Some(phase);
        }
        if crate::sensor_list::lists_authority(text) {
            self.authority = p.authority;
        }
        if self.start.is_none() {
            self.start = start;
        }
        Ok((world, only_ours, valued))
    }

    /// The list the client holds in slice set `region`: the world's list (every record of the
    /// start's list, with the bridge's merged in), then the records the slice set's own generated
    /// list adds. Run fg2c (6 November): slice set 26 adds the Tower cinematic /6/1, which the
    /// start's list does not name; the step schedule that plays serves `cine_reveal-move-26.txt`,
    /// these 22 records, at the move. `None` when the generated tables have no list for `region`.
    pub fn slice_list(&self, region: u32) -> Option<Vec<(RowKey, Row)>> {
        if let Some(m) = &self.mission_list {
            // The mission host's own lists: a public slice set's rows belong to the public hosts.
            let mut rows = m.relists.get(&region)?.clone();
            live_trigger_defaults(&mut rows);
            return Some(rows);
        }
        let own = self.slice_rows.get(&region)?;
        let mut rows = self.rows.clone();
        for (k, r) in own {
            if *k != self.lifetime && !rows.iter().any(|(m, _)| m == k) {
                rows.push((*k, self.served_value(k).unwrap_or_else(|| r.clone())));
            }
        }
        live_trigger_defaults(&mut rows);
        Some(rows)
    }

    /// A record's served value from the step schedule's slice lists, if one names it with a value.
    pub fn served_value(&self, key: &RowKey) -> Option<Row> {
        self.values.get(key).filter(|r| r.a.is_some() || r.b.is_some()).cloned()
    }

    /// Take the served values of the records `text` (a step list served on entering a slice set)
    /// names beyond the start's list. The first list naming a record wins. Returns how many.
    pub fn add_slice_values(
        &mut self,
        base: &d1_oracle::sensor::SensorPhaseUpdate,
        group: u32,
        text: &str,
    ) -> Result<usize, String> {
        if group != self.group {
            return Err(format!("group {group:#010x} is not the bridge's {:#010x}", self.group));
        }
        let p = crate::sensor_list::params_for_list(base, group, self.team, text).map_err(|e| format!("{e:#}"))?;
        let mut n = 0;
        for (k, r) in p.clients.iter().map(Row::from_client) {
            if (r.a.is_none() && r.b.is_none()) || k == self.lifetime || self.rows.iter().any(|(m, _)| *m == k) {
                continue;
            }
            if let std::collections::hash_map::Entry::Vacant(e) = self.values.entry(k) {
                e.insert(r);
                n += 1;
            }
        }
        Ok(n)
    }

    /// The machine the authority table gives the blocks to (block 0's peer), else 14.
    pub fn machine(&self) -> u8 {
        self.authority.as_ref().and_then(|a| a.image.get(5).copied()).unwrap_or(14)
    }

    /// The region (slice set) a phase runs in: the table's `regions=` first, else content's
    /// (the state named by the phase, else the bubble its slice names).
    pub fn region_of_phase(&self, index: u32, name_hash: u32, slice_hash: Option<u32>) -> Option<u32> {
        self.regions
            .get(&index)
            .copied()
            .or_else(|| self.phase_slices.get(&name_hash).copied())
            .or_else(|| slice_hash.and_then(|h| self.bubble_slices.get(&h).copied()))
    }

    /// The private slice set of the area a script names: by its name, or by the name's hash (`0x...`).
    pub fn region_named(&self, name: &str) -> Option<u32> {
        let hash = match name.strip_prefix("0x") {
            Some(h) => u32::from_str_radix(h, 16).ok()?,
            None => crate::incident_catalog::fnv1(name),
        };
        self.bubble_slices.get(&hash).copied()
    }

    fn group_of(&self, bundle: u32) -> u32 {
        self.bundle_groups.get(&bundle).copied().unwrap_or(bundle)
    }

    fn bundle_of(&self, group: u32) -> u32 {
        self.bundle_groups.iter().find(|(_, g)| **g == group).map_or(group, |(b, _)| *b)
    }
}

/// `D1_AH_SCRIPTS_INTRO_EXIT_MOVE`: a phase after the first, run while the client is still in the
/// activity's start slice set (`here`), takes the host's move to `region` even across bubbles. The
/// phase itself follows the intro's cinematic, so the client's cinematic_finished is not recorded
/// separately. Only out of a cinematic's own set, the second variant of its bubble (161 beside
/// 160): a normal start is walked out of, through the areas in between (one recording each:
/// Wolves' Gambit 80, 224, 16; Restoration 56, 48, 104; Chamber of Night 16, 48, 24), but for the
/// few the server moves itself (`parse_host_moves`). Later moves from other sets stay walks (F37). `walked_away`: the client already
/// targeted another slice set itself (`Run::left_start_by_target`), so the believed start is stale
/// and the host must not move it (Restoration hosted run, 13 Dec: the client targeted 48 before
/// phase 1, and the move to 104 teleported it into the hangar boss area).
fn intro_exit_move(knob: bool, index: u32, here: u32, start: Option<u32>, region: u32, walked_away: bool) -> bool {
    knob && !walked_away && index >= 1 && start == Some(here) && here & 7 != 0 && region != here
}

/// `D1_AH_SCRIPTS_CINE_EXIT_MOVE`: a phase of a playable activity that begins while the client is
/// in `cine_set` takes the host's move to `region` even across bubbles. `cine_set` is the slice
/// set the host itself last moved the client to, and only once the scripts then put the lifetime
/// into the cinematic hold (3 -> 4) with the client still there: a phase cinematic's set, where the
/// client has no player to walk with. R-JEBMVPW7 (12 Dec 2026, Chamber of Night) sat in 25 after
/// the Temple-door cinematic while phase 4 ran in 88 (another bubble) and no move came (F37).
/// A plain host move (A Guardian Rises' 113 -> 112, 104 -> 105: no hold re-entered there, the
/// runtime never leaves its intro hold), a set the client walked into, and the start set
/// (`intro_exit_move`) are not this case.
fn cine_exit_move(knob: bool, gameplay: bool, cine_set: Option<u32>, here: u32, region: u32) -> bool {
    knob && gameplay && cine_set == Some(here) && region != here
}

/// `D1_AH_SCRIPTS_HOST_MOVES=WORLD:FROM:TO[,...]`: the phase changes across bubbles that the host makes itself, because the
/// way there ends inside the first one. Crota's End, Abyss (0) to Bridge (32): the 51539 capture's host asked for 32 in the
/// frame that ended the Abyss, and on 56578 the way ends at a wall in white light (lab run crota15). Its Hellmouth to
/// Abyss (16 to 0) had no request, so the rule is a list and not every such change. Malformed entries come back second.
fn parse_host_moves(text: &str) -> (Vec<(String, u32, u32)>, Vec<String>) {
    let (mut moves, mut bad) = (Vec::new(), Vec::new());
    for entry in text.split(',').map(str::trim).filter(|e| !e.is_empty()) {
        let mut parts = entry.split(':').map(str::trim);
        let set = |p: Option<&str>| p.and_then(|s| s.parse::<u32>().ok());
        match (parts.next().filter(|w| !w.is_empty()), set(parts.next()), set(parts.next()), parts.next()) {
            (Some(world), Some(from), Some(to), None) => moves.push((world.to_owned(), from, to)),
            _ => bad.push(entry.to_owned()),
        }
    }
    (moves, bad)
}

/// A udt 21 report of `region` against the host's last move (`host_moved`; `reached` once the client
/// has been there). Naming the target marks it reached; naming another set once there is a walk out
/// of it; naming another set before that is the set it is leaving.
#[derive(Debug, PartialEq, Eq)]
enum MoveReport {
    Reached,
    Left,
    Leaving,
}

fn host_move_report(host_moved: Option<u32>, reached: bool, region: u32) -> MoveReport {
    match host_moved {
        Some(m) if m == region => MoveReport::Reached,
        Some(_) if reached => MoveReport::Left,
        _ => MoveReport::Leaving,
    }
}

/// `cine_set`'s arming: the scripts enter the cinematic hold (3 -> 4) while the client is in the
/// set the host moved it to, during the same phase that made the move (Chamber of Night: phase 3
/// moved it into 25 and played its cinematic there). A cinematic in a set reached by an earlier
/// phase's move (A Stranger's Call's intro exit to 24, where the player stands) does not arm it.
fn cine_arm(prev: i8, next: i8, here: Option<u32>, host_moved: Option<u32>, moved_in: Option<u32>, phase: Option<u32>) -> bool {
    prev == 3 && next == 4 && host_moved.is_some() && host_moved == here && moved_in.is_some() && moved_in == phase
}

/// Builds the row codec for a bridge (on the codec's own thread).
pub type CodecMaker = Arc<dyn Fn() -> CodecWorker + Send + Sync>;

use crate::scoreboard_rows::MissionScore;

/// One udt 18 chain is one event, including when Suicide and Died both match.
/// The FNV-1 name player_created_orb matches the same incident in the 56578
/// and 51539 catalogues. Count the Orbs of creation reports, never pickups or HUD lines.
pub(crate) fn pve_counts(incidents: &IncidentCatalog, image: &[u8], n: u32) -> MissionScore {
    use crate::pvp_driver::{classify, Report};
    let names: Vec<u32> = (0..n.min(crate::state::INCIDENT_CAPACITY) as usize)
        .filter_map(|k| image.get(4 + 4 * k..8 + 4 * k))
        .filter_map(|b| incidents.name_hash(u32::from_le_bytes(b.try_into().unwrap())))
        .collect();
    let reports = classify(&names);
    let death = reports.contains(&Report::Died) || reports.contains(&Report::Suicide);
    MissionScore {
        kills: u32::from(reports.contains(&Report::Kill)),
        deaths: u32::from(death),
        orbs_created: if names.contains(&crate::incident_catalog::fnv1("player_created_orb")) { crate::state::incident_orbs(image) } else { 0 },
        ..Default::default()
    }
}

/// The strike medals bounties ask for, by the end of their incident's name (`strike_medal_X`; each has a `strike_score_X` beside
/// it), and `orb`. The rapid kills are 3 (`spree`, the Streak), 6 (`spree_multi`, the Spree) and 9 (`spree_triple`, the Rampage).
const MEDALS: [&str; 27] = [
    "primary_spree", "primary_spree_multi", "primary_spree_triple", "special_spree", "special_spree_multi", "special_spree_triple",
    "heavy_spree", "heavy_spree_multi", "heavy_spree_triple", "team_spree", "rainbow", "grenade_multi", "class_melee", "assists",
    "solo_orb", "arc_blade", "arc_lightning", "golden_gun", "nova_bomb", "radiance", "void_bow", "fist_of_havoc", "ward_of_dawn",
    "fireteam_deathless", "bronze_tier", "silver_tier", "gold_tier",
];

/// The words for a finished run: 150 kills, and no death (a wipe starts the board again, so it says so itself).
fn run_words(score: &MissionScore, wiped: bool) -> impl Iterator<Item = &'static str> {
    [("brutal_efficiency", score.kills >= 150), ("indestructible", score.deaths == 0 && !wiped)].into_iter().filter(|w| w.1).map(|w| w.0)
}

/// The [`MEDALS`] and Orbs of one udt 18 chain, each as often as it lists it.
fn medal_names(incidents: &IncidentCatalog, image: &[u8], n: u32) -> Vec<&'static str> {
    use crate::incident_catalog::fnv1;
    static NAMES: std::sync::OnceLock<HashMap<u32, &'static str>> = std::sync::OnceLock::new();
    let names = NAMES.get_or_init(|| {
        MEDALS.iter().map(|m| (fnv1(&format!("strike_medal_{m}")), *m)).chain([(fnv1("player_created_orb"), "orb")]).collect()
    });
    (0..n.min(8) as usize)
        .filter_map(|k| image.get(4 + 4 * k..8 + 4 * k))
        .filter_map(|b| names.get(&incidents.name_hash(u32::from_le_bytes(b.try_into().unwrap()))?).copied())
        .collect()
}

/// The subclass quests' missions (A Ranger Found, Bound by Fire, Bottle the Arc) and the phase that follows the film which
/// gives the subclass: the last fight, as the mission's own phase rows are named (`scripts/56578/mission_marathon_*`).
/// The Warmind (170, its heroic copies 171 and 608) gives the first Sparrow as its Ghost has linked the vehicle grid.
const SUBCLASS_PHASES: [(u16, &str); 6] = [
    (247, "phase_longshot_kill"),
    (248, "phase_solarforge_kill"),
    (249, "unleash_arc_03_phase"),
    (170, "cosmo_m2_phase01_dry_sea"),
    (171, "cosmo_m2_phase01_dry_sea"),
    (608, "cosmo_m2_phase01_dry_sea"),
];

/// Lost to Light's secret, Taniks' Ketch: its heroic activities, and in its phase bundle (0xff0bf112) the hidden door and the
/// objective "clear the Ketch". Several guides of 2015: only the heroic mission opens it, not to a party that wiped on the
/// way, and everybody gets the Black Spindle (`rewards/mission_items.rs`, by these activities).
const KETCH_SECRET: [u16; 3] = [239, 537, 594];
const KETCH_DOOR: (u32, u8, i16) = (0xff0b_f112, crate::row_encoders::KIND_DEVICE, 6);
/// The card "explore the Ketch" and its two sequences: where the door stays shut nothing points at it.
const KETCH_CARD: std::ops::RangeInclusive<i16> = 23..=25;
const KETCH_CLEARED: (u32, u8, i16) = (0xff0b_f112, crate::row_encoders::KIND_PLAYER_OBJECTIVE, 26);

/// What the activity `hash` gives on the way is due to `players`.
fn give_midway(rewards: &Mutex<dyn ActivityRewards + Send>, players: &[CharacterRef], hash: u32) {
    if let Ok(mut rewards) = rewards.lock() {
        for c in players {
            if let Err(e) = rewards.subclass_earned(c, hash) {
                tracing::warn!("mission item for {c:?}: {e}");
            }
        }
    }
}

/// F49: the loot cache opened: each of `players` gets their class's special weapon and a chest's Glimmer (three recordings of the
/// original show 48, 51 and 51 with the weapon; how it is rolled is not known, so it is what a chest pays). The callers (a
/// script run here, a step-driven instance in `state.rs`) hold it to once a run.
pub(crate) fn grant_special_weapon(rewards: &Mutex<dyn ActivityRewards + Send>, players: &[CharacterRef]) {
    tracing::info!("⭐ tutorial_weapon_special: the loot cache opened; the special weapon is granted (F49)");
    if let Ok(mut rewards) = rewards.lock() {
        for c in players {
            if let Err(e) = rewards.tutorial_special_weapon(c) {
                tracing::warn!("special weapon for {c:?}: {e}");
            }
            let roll = std::hash::BuildHasher::hash_one(&std::collections::hash_map::RandomState::new(), c.key());
            if let Err(e) = rewards.gathered(c, &crate::gather::pays(crate::gather::Opened::Chest, None, roll)) {
                tracing::warn!("the loot cache's Glimmer for {c:?}: {e}");
            }
        }
    }
}

/// Hand `kills` to the rewards for `killer` (`D1_KILL_XP`, in the forwarder).
pub(crate) fn pay_kills(rewards: &Mutex<dyn ActivityRewards + Send>, killer: &CharacterRef, kills: u32, of: &[u32]) {
    if let Ok(mut rewards) = rewards.lock() {
        if let Err(e) = rewards.enemy_killed(killer, kills, of) {
            tracing::warn!("kill XP for {killer:?}: {e}");
        }
    }
}

/// The fireteam's points in the Challenge of the Elders ([`crate::elders_score`]), for what its members hold.
fn tell_points<'a>(rewards: &Mutex<dyn ActivityRewards + Send>, who: impl Iterator<Item = &'a CharacterRef>, word: &str, activity: u32) {
    let Ok(mut rewards) = rewards.lock() else { return };
    tracing::info!("⭐ script bridge: the Challenge of the Elders: {word}");
    for c in who {
        if let Err(e) = rewards.medal(c, word, activity) {
            tracing::warn!("{word} for {c:?}: {e}");
        }
    }
}

/// `who` died: the word that ends what they did in one life.
pub(crate) fn tell_death(rewards: &Mutex<dyn ActivityRewards + Send>, who: &CharacterRef) {
    if let Ok(mut rewards) = rewards.lock() {
        if let Err(e) = rewards.medal(who, "died", 0) {
            tracing::warn!("the death of {who:?}: {e}");
        }
    }
}

/// One reported kill of the reporting player's own, offered to the rewards for a drop (`D1_ENEMY_DROPS`, in the forwarder).
pub(crate) fn drop_for_kill(rewards: &Mutex<dyn ActivityRewards + Send>, killer: &CharacterRef, image: &[u8]) {
    let (Some(serial), Some(id)) = (crate::state::incident_serial(image), crate::state::kill_credit(image)) else { return };
    if let Ok(mut rewards) = rewards.lock() {
        if let Err(e) = rewards.enemy_drop(killer, serial, u64::from_be_bytes(id), &crate::state::kill_facts(image)) {
            tracing::warn!("enemy drop for {killer:?}: {e}");
        }
    }
}

/// The stacks of an opened chest or node, offered to the rewards (`D1_AH_GATHER_REWARDS`).
pub(crate) fn pay_stacks(rewards: &Mutex<dyn ActivityRewards + Send>, who: &CharacterRef, stacks: &[(u32, u32)]) {
    if let Ok(mut rewards) = rewards.lock() {
        if let Err(e) = rewards.gathered(who, stacks) {
            tracing::warn!("gathered stacks for {who:?}: {e}");
        }
    }
}

/// What a chest or a node pays, and its word for the goals that count it ([`crate::gather::word`]).
pub(crate) fn pay_gathered(rewards: &Mutex<dyn ActivityRewards + Send>, who: &CharacterRef, stacks: &[(u32, u32)], word: Option<&str>) {
    pay_stacks(rewards, who, stacks);
    if let (Some(word), Ok(mut rewards)) = (word, rewards.lock()) {
        if let Err(e) = rewards.medal(who, word, 0) {
            tracing::warn!("{word} for {who:?}: {e}");
        }
    }
}

/// The Prison's large chest, opened in `activity` (`D1_AH_GATHER_REWARDS`).
pub(crate) fn pay_prison_chest(rewards: &Mutex<dyn ActivityRewards + Send>, who: &CharacterRef, activity: u32) {
    if let Ok(mut rewards) = rewards.lock() {
        if let Err(e) = rewards.prison_chest(who, activity) {
            tracing::warn!("the Prison's chest for {who:?}: {e}");
        }
    }
}

/// A Strike Hoard opened in `world` (`D1_AH_GATHER_REWARDS`).
pub(crate) fn pay_hoard(rewards: &Mutex<dyn ActivityRewards + Send>, who: &CharacterRef, world: &str) {
    if let Ok(mut rewards) = rewards.lock() {
        if let Err(e) = rewards.hoard(who, world) {
            tracing::warn!("the hoard of {world} for {who:?}: {e}");
        }
    }
}

/// What the Lighthouse's chest holds, offered to the rewards (`D1_AH_LIGHTHOUSE_*`).
pub(crate) fn pay_lighthouse(rewards: &Mutex<dyn ActivityRewards + Send>, who: &CharacterRef, items: &[u32], stacks: &[(u32, u32)]) {
    if let Ok(mut rewards) = rewards.lock() {
        if let Err(e) = rewards.lighthouse_chest(who, items, stacks) {
            tracing::warn!("the Lighthouse's chest for {who:?}: {e}");
        }
    }
}

/// Everything `D1_AH_SCRIPTS` configures. Built once at startup; shared by every instance.
pub struct ScriptConfig {
    pub sidecar: Vec<String>,
    pub activities: HashMap<u16, ScriptedActivity>,
    pub gen: u8,
    pub tail: Option<(u32, u32)>,
    pub incidents: IncidentCatalog,
    /// The catalogue's path, passed to the sidecar in `hello`.
    pub incidents_path: Option<String>,
    pub mission_phase: bool,
    pub send_unlisted: bool,
    pub delta_init: bool,
    pub scoreboard_columns: Vec<u32>,
    /// HOOK (stream O): the rewards service. [`LoggedRewards`] until O's forwarder is plugged
    /// in (crate::rewards).
    pub rewards: Arc<Mutex<dyn ActivityRewards + Send>>,
    pub codec: CodecMaker,
    /// Send `active_bundles` as the client enters each slice set (default on when the activity
    /// has slice tables; `D1_AH_SCRIPTS_ACTIVE_BUNDLES=0` turns it off).
    pub active_bundles: bool,
    /// `D1_AH_SCRIPTS_START_DELAY` (seconds, default [`DEFAULT_START_DELAY_S`]): how long after
    /// the client's answer to the first full list (without `D1_AH_SCRIPTS_LIST_RETRY`: after the
    /// list) the scripts start (`players`, `start`, and so their first phase, region move and lifetime
    /// change). ⚠ A stand-in cushion: no client "loading has ended" signal is known.
    pub start_delay: Duration,
    /// `D1_AH_SCRIPTS_ARRIVAL_CUSHION` (seconds, default [`DEFAULT_ARRIVAL_CUSHION_S`]): after a
    /// phase moves the client, the script clock is held until the client arrives (its udt 21
    /// report, else the host's teleport request finished) and this long after. ⚠ A stand-in.
    pub arrival_cushion: Duration,
    /// `D1_AH_SCRIPTS_FORCE_PHASE_TELEPORT=1` (LAB ONLY, default off): a phase whose region is in
    /// another bubble than the client's slice set takes the host teleport path anyway, instead of
    /// waiting for the client to walk there (F37). Not live behaviour (the live AGR host asked only
    /// within the client's bubble): it tests whether the crash at area changes in a lab run with
    /// nobody walking (kf3, vog2: the client stayed in its start slice set) needs the client moved.
    pub force_phase_teleport: bool,
    /// `D1_AH_SCRIPTS_INTRO_EXIT_MOVE=1` (default off): the host moves the client out of the
    /// activity's start slice set after the intro, to the slice set of the phase that follows,
    /// even across bubbles. Observed, by event order only, in each of the six private live
    /// captures with an intro cinematic: the client leaves the start slice set shortly after its
    /// cinematic_finished, the host leading (one capture each, so the timing is not a constant).
    /// A Stranger's Call's 161 -> 24 is the one whose two sets are in different bubbles; in game:
    /// lab run v184c (10 Dec 2026). A later phase's move across
    /// bubbles is still walked (F37). Also: a later phase that resolves to the start slice set by
    /// its region hash runs in that set's public twin (160 for 161), as the live host's phase 2.
    pub intro_exit_move: bool,
    /// `D1_AH_SCRIPTS_CINE_EXIT_MOVE`: the host moves the client out of a phase cinematic's slice
    /// set (one the host moved it to) when the next phase runs in another bubble (`cine_exit_move`).
    pub cine_exit_move: bool,
    /// `D1_AH_SCRIPTS_HOST_MOVES` ([`parse_host_moves`]): world, a slice set of the area left, slice set of the next phase.
    pub host_moves: Vec<(String, u32, u32)>,
    /// `D1_AH_SCRIPTS_LIST_RETRY` (seconds, default [`DEFAULT_LIST_RETRY_S`]; `0` = off): until the
    /// client answers the first full list with a udt 6, that list goes out again this often (up to
    /// [`LIST_RETRIES`] times), and the start cushion counts from the answer. `None`: the cushion
    /// counts from the first full list, and nothing is re-sent. ⚠ A stand-in.
    pub list_retry: Option<Duration>,
    /// `D1_AH_SCRIPTS_WORLD_LOOT` (F42): world-loot drops the host announces when the scripts
    /// create their row (the starter rifle's `o_weapon`).
    pub world_loot: Vec<WorldLoot>,
    /// ⭐ F52: props that carry a device command, and the player trigger that arms them
    /// (`D1_AH_SCRIPTS_DEVICE_RULES`).
    pub device_rules: Vec<DeviceRule>,
    /// ⚠ LAB ONLY, SYNTHETIC: `D1_AH_SCRIPTS_ASSIST=SECONDS` (empty = off) and
    /// `D1_AH_SCRIPTS_ASSIST_KINDS`. The sidecar treats a player-only condition (a squad count, a
    /// trigger, an interactable, a cinematic) that a script has waited on this long as met, and
    /// logs it as `⚠ ASSIST (lab, synthetic)`. Never in a profile; a run that used it is not a
    /// played mission. Reaches the sidecar through its environment ([`AssistKnob::sidecar_env`]).
    pub assist: Option<AssistKnob>,
    /// `D1_AH_PUBLIC_AMBIENT=1`: the patrols that run by their scripts.
    pub patrols: Option<Patrols>,
}

/// `D1_AH_SCRIPTS_ASSIST` (lab, synthetic; see [`ScriptConfig::assist`]): the wait in seconds and the
/// kinds the sidecar may assist, kept as written (the sidecar owns the parsing of the kinds).
#[derive(Debug, Clone, PartialEq)]
pub struct AssistKnob {
    pub seconds: f64,
    pub kinds: Option<String>,
}

/// The kinds the sidecar assists when `D1_AH_SCRIPTS_ASSIST_KINDS` is empty.
pub const ASSIST_DEFAULT_KINDS: &str = "squad,trigger,interactable,cinematic,ready";

/// The text the sidecar's assist lines begin with (tools/script-host/src/assist.mjs).
pub const ASSIST_LOG_PREFIX: &str = "⚠ ASSIST (lab, synthetic):";

impl AssistKnob {
    /// The knob's two values: `None` for an empty or unset wait, `Err` for one that is not a number
    /// of seconds above 0 (the assist stays off and the caller says so).
    pub fn parse(seconds: Option<&str>, kinds: Option<&str>) -> Result<Option<Self>, String> {
        let Some(raw) = seconds.map(str::trim).filter(|s| !s.is_empty()) else { return Ok(None) };
        // Decimal seconds only (digits, optionally a fraction), as the sidecar reads it too.
        let decimal = raw.split_once('.').map_or(raw.bytes().all(|b| b.is_ascii_digit()), |(w, f)| {
            [w, f].iter().all(|p| !p.is_empty() && p.bytes().all(|b| b.is_ascii_digit()))
        });
        let seconds: f64 = raw
            .parse()
            .ok()
            .filter(|s: &f64| decimal && s.is_finite() && *s > 0.0)
            .ok_or_else(|| format!("D1_AH_SCRIPTS_ASSIST={raw}: want a number of seconds above 0; the assist stays off"))?;
        Ok(Some(Self { seconds, kinds: kinds.map(str::trim).filter(|k| !k.is_empty()).map(String::from) }))
    }

    pub fn from_env() -> Result<Option<Self>, String> {
        Self::parse(
            std::env::var("D1_AH_SCRIPTS_ASSIST").ok().as_deref(),
            std::env::var("D1_AH_SCRIPTS_ASSIST_KINDS").ok().as_deref(),
        )
    }

    /// The sidecar's environment for it: the normalised value under its own names, which the
    /// sidecar reads before the knob's, so the two cannot disagree.
    pub fn sidecar_env(&self) -> Vec<(String, String)> {
        vec![
            ("D1_SCRIPT_ASSIST_SECONDS".to_string(), self.seconds.to_string()),
            ("D1_SCRIPT_ASSIST_KINDS".to_string(), self.kinds.clone().unwrap_or_else(|| ASSIST_DEFAULT_KINDS.to_string())),
        ]
    }
}

/// A world-loot drop the host announces with incident 1851 (`gather_material`, body `0x80800CB6`)
/// when the scripts create its row: in 56578 the loot exists only once the host announces it, and
/// the client claims it with service 601 (notes/ps4-56578-blockers-2026-10-26.md).
/// ⭐ F52: a prop the live host served with a device command (the tripwires of A Guardian Rises'
/// Breach), and the player trigger whose report arms it, in order. A table line:
/// `activity group/kind/index trigger_group/kind/index order` (the arming goes out `order` x 0.2 s
/// after the report, as the live host's did, one tripwire every 0.2 s). A prop the scripts order is made as
/// they say; the trigger arms it all the same.
#[derive(Debug, Clone, PartialEq)]
pub struct DeviceRule {
    pub activity: u16,
    pub object: RowKey,
    pub trigger: RowKey,
    pub order: u32,
}

impl DeviceRule {
    pub fn parse_table(text: &str) -> Result<Vec<Self>, String> {
        let key = |t: &str| -> Option<RowKey> {
            let mut p = t.split('/');
            let hex = |v: &str| u32::from_str_radix(v.trim_start_matches("0x"), 16).ok();
            let group = hex(p.next()?)?;
            let kind = hex(p.next()?)? as u8;
            let index: i16 = p.next()?.parse().ok()?;
            Some(RowKey { group, kind, index })
        };
        text.lines()
            .map(|l| l.split('#').next().unwrap_or("").trim())
            .filter(|l| !l.is_empty())
            .map(|l| {
                let f: Vec<&str> = l.split_whitespace().collect();
                let bad = || format!("device rule {l:?}: want activity group/kind/index trigger_group/kind/index order");
                if f.len() != 4 {
                    return Err(bad());
                }
                Ok(DeviceRule {
                    activity: f[0].parse().map_err(|_| bad())?,
                    object: key(f[1]).ok_or_else(bad)?,
                    trigger: key(f[2]).ok_or_else(bad)?,
                    order: f[3].parse().map_err(|_| bad())?,
                })
            })
            .collect()
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct WorldLoot {
    pub activity: u16,
    pub row: RowKey,
    /// The nonce `{key, id}` the claim names (the character's pending loot record).
    pub key: u32,
    pub id: u64,
    pub position: [f32; 3],
    /// The world field: the bubble the loot spawns in (the client spawns it only there).
    pub world: u32,
}

/// The objective row a squad value names at `+0` (`group u32, kind u8, 0, index i16`), when it is
/// a kind-3 row.
pub fn squad_objective(row: &Row) -> Option<RowKey> {
    let (tag, image) = row.a.as_ref()?;
    if *tag != crate::row_encoders::TAG_SQUAD || image.len() < 8 || image[4] != crate::row_encoders::KIND_OBJECTIVE {
        return None;
    }
    let group = u32::from_le_bytes(image[0..4].try_into().ok()?);
    let index = i16::from_le_bytes(image[6..8].try_into().ok()?);
    (group != crate::row_encoders::NONE_HASH && index >= 0).then_some(RowKey { group, kind: crate::row_encoders::KIND_OBJECTIVE, index })
}

/// The world-loot drop incident (`gather_material`) and its body's tag.
pub const WORLD_LOOT_CHAIN: &[u32] = &[1851];
pub const WORLD_LOOT_TAG: u32 = 0x8080_0CB6;

impl WorldLoot {
    /// `activity group/kind/index key id x y z world` lines (`#` comments), as
    /// `D1_AH_SCRIPTS_WORLD_LOOT` names.
    pub fn parse_table(text: &str) -> Result<Vec<Self>, String> {
        fn num(v: &str) -> Option<u64> {
            match v.strip_prefix("0x") {
                Some(h) => u64::from_str_radix(h, 16).ok(),
                None => v.parse().ok(),
            }
        }
        text.lines()
            .map(|l| l.split('#').next().unwrap_or("").trim())
            .filter(|l| !l.is_empty())
            .map(|l| {
                let f: Vec<&str> = l.split_whitespace().collect();
                let bad = || format!("world loot line {l:?}: want activity group/kind/index key id x y z world");
                if f.len() != 8 {
                    return Err(bad());
                }
                let r: Vec<&str> = f[1].split('/').collect();
                if r.len() != 3 {
                    return Err(bad());
                }
                let row = RowKey {
                    group: num(r[0]).ok_or_else(bad)? as u32,
                    kind: num(r[1]).ok_or_else(bad)? as u8,
                    index: r[2].parse().map_err(|_| bad())?,
                };
                let f32_at = |i: usize| f[i].parse::<f32>().map_err(|_| bad());
                Ok(Self {
                    activity: f[0].parse().map_err(|_| bad())?,
                    row,
                    key: num(f[2]).ok_or_else(bad)? as u32,
                    id: num(f[3]).ok_or_else(bad)?,
                    position: [f32_at(4)?, f32_at(5)?, f32_at(6)?],
                    world: num(f[7]).ok_or_else(bad)? as u32,
                })
            })
            .collect()
    }

    /// The `0x80800CB6` image: nonce `{key @0, flag @8, id @0x10}`, the recipient (an empty handle
    /// at `+0x18`, the id at `+0x40`), the position at `+0x60` (w 1.0) and the world at `+0x70`
    /// (`lab/history/lab-scripts-2026-10-29/lootbody.py`, which the step schedule's drop used).
    pub fn image(&self, recipient: u64) -> Vec<u8> {
        let mut b = vec![0u8; 128];
        b[0..4].copy_from_slice(&self.key.to_le_bytes());
        b[8] = 1;
        b[0x10..0x18].copy_from_slice(&self.id.to_le_bytes());
        b[0x18..0x20].fill(0xFF);
        b[0x40..0x48].copy_from_slice(&recipient.to_le_bytes());
        for (i, v) in self.position.iter().chain([1.0f32].iter()).enumerate() {
            b[0x60 + 4 * i..0x64 + 4 * i].copy_from_slice(&v.to_le_bytes());
        }
        b[0x70..0x74].copy_from_slice(&self.world.to_le_bytes());
        b
    }
}

/// `D1_AH_SCRIPTS_LIST_RETRY`, in seconds; `0` turns the retry and the udt 6 gate off.
pub fn list_retry_from(value: Option<&str>) -> Result<Option<Duration>, String> {
    seconds_knob("D1_AH_SCRIPTS_LIST_RETRY", value, DEFAULT_LIST_RETRY_S).map(|d| Some(d).filter(|d| !d.is_zero()))
}

/// `D1_AH_SCRIPTS_ARRIVAL_CUSHION`, in seconds.
pub fn arrival_cushion_from(value: Option<&str>) -> Result<Duration, String> {
    seconds_knob("D1_AH_SCRIPTS_ARRIVAL_CUSHION", value, DEFAULT_ARRIVAL_CUSHION_S)
}

fn seconds_knob(name: &str, value: Option<&str>, default: f64) -> Result<Duration, String> {
    match value.map(str::trim).filter(|v| !v.is_empty()) {
        None => Ok(Duration::from_secs_f64(default)),
        Some(v) => v
            .parse::<f64>()
            .ok()
            .filter(|s| s.is_finite() && *s >= 0.0)
            .map(Duration::from_secs_f64)
            .ok_or_else(|| format!("{name}={v:?}: want seconds, 0 or more")),
    }
}

/// The image the live mission host served for a player trigger no script had set: enabled, arming
/// 0. In A Guardian Rises' capture every trigger in the gameplay list went out so
/// (`0x992BB471/0x1D/30`, `/31`, `/32`, `/37`, `/42` at its first gameplay frame), and the client
/// fired `/30` on entering its volume; the host then sent it with a new arming (`0x0707`).
pub const LIVE_TRIGGER_IMAGE: [u8; 8] = [1, 0, 0, 0, 0, 0, 0, 0];

/// Give each player trigger (kind 0x1D) that a list names with an A value but serves none the
/// live host's image ([`LIVE_TRIGGER_IMAGE`]). Without it the record goes out at the default,
/// which the client holds disabled, so it never fires: run agr2 walked into the Wall and phase 1's
/// `pt_first_obj` (`0x992BB471/0x1D/30`) never reported (F36). The scripts only arm a trigger they
/// `enable()`/`reset()`; one they only poll was armed by the host's list. Returns how many.
pub fn live_trigger_defaults(rows: &mut [(RowKey, Row)]) -> usize {
    use crate::row_encoders as re;
    let mut n = 0;
    for (k, r) in rows.iter_mut() {
        if k.kind == re::KIND_PLAYER_TRIGGER && r.has_a && r.a.is_none() {
            r.a = Some((re::TAG_PLAYER_TRIGGER, LIVE_TRIGGER_IMAGE.to_vec()));
            n += 1;
        }
    }
    n
}

/// `D1_AH_DUMP_FRAMES=<file>` (a diagnostic): each udt 5 frame the bridge sends is appended as a
/// JSON line, `{stamp, full, frame, entries: [[row, tag, image hex]...]}`, so a run's frames can be
/// read back with the client's own codec (`tools/ps4_setup/d1-frames.py`). Unset: nothing. The
/// frames carry the player's machine id (the join grant): write them outside the repository.
fn dump_path() -> Option<&'static std::path::PathBuf> {
    static PATH: std::sync::OnceLock<Option<std::path::PathBuf>> = std::sync::OnceLock::new();
    PATH.get_or_init(|| std::env::var_os("D1_AH_DUMP_FRAMES").filter(|v| !v.is_empty()).map(Into::into)).as_ref()
}

/// The host's own udt 5 frames (mission steps, the lab list) for `D1_AH_DUMP_FRAMES`: `{source:
/// "host", frame}` lines, beside the bridge's.
pub fn dump_host_frame(bytes: &[u8]) {
    let Some(path) = dump_path() else { return };
    let hex: String = bytes.iter().map(|x| format!("{x:02x}")).collect();
    use std::io::Write;
    if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(path) {
        let _ = writeln!(f, "{}", serde_json::json!({"source": "host", "frame": hex}));
    }
}

fn dump_frame(stamp: u32, plan: &FramePlan, bytes: &[u8]) {
    let Some(path) = dump_path() else { return };
    let hex = |b: &[u8]| b.iter().map(|x| format!("{x:02x}")).collect::<String>();
    let entries: Vec<serde_json::Value> = plan
        .entries
        .iter()
        .map(|(k, r)| match &r.a {
            Some((tag, image)) => serde_json::json!([k.to_string(), format!("{tag:#010x}"), hex(image)]),
            None => serde_json::json!([k.to_string(), null, null]),
        })
        .collect();
    let line = serde_json::json!({"stamp": stamp, "full": plan.full, "authority": plan.authority.is_some(), "frame": hex(bytes), "entries": entries});
    use std::io::Write;
    if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(path) {
        let _ = writeln!(f, "{line}");
    }
}

/// `D1_AH_SCRIPTS_START_DELAY`, in seconds (`0` = start as soon as the full list is out).
pub fn start_delay_from(value: Option<&str>) -> Result<Duration, String> {
    seconds_knob("D1_AH_SCRIPTS_START_DELAY", value, DEFAULT_START_DELAY_S)
}

/// `D1_AH_SCRIPTS_PUBLIC_START_LIST`: give every activity that starts in a public slice set the
/// mission host's list. An activity that cannot (no private start, no lifetime record, a list that
/// does not parse) logs a warning and keeps today's list; the config still loads. Returns
/// `(activities given the mission host list, activities that fell back)`.
pub fn apply_public_start_list(
    activities: &mut HashMap<u16, ScriptedActivity>,
    w: &crate::generated::GeneratedWorlds,
    base: &d1_oracle::sensor::SensorPhaseUpdate,
) -> (usize, usize) {
    let mut indexes: Vec<u16> = activities.keys().copied().collect();
    indexes.sort_unstable();
    let public_relists = relist_public_slices_knob();
    let (mut given, mut fell_back) = (0, 0);
    for i in indexes {
        let Some(a) = activities.get_mut(&i) else { continue };
        match a.use_public_start_list_with(w, base, public_relists) {
            Ok(Some(n)) => {
                given += 1;
                tracing::info!("script bridge: activity {i} ({}) joins with the mission host list, {n} rows", a.activity);
            }
            Ok(None) => {}
            Err(e) => {
                fell_back += 1;
                tracing::warn!(
                    "script bridge: activity {i} ({}): {e}; today's list stands (D1_AH_SCRIPTS_PUBLIC_START_LIST)",
                    a.activity
                );
            }
        }
    }
    (given, fell_back)
}

/// The step schedule's lists as the bridge's served values (`D1_AH_SCRIPTS_SLICE_LISTS`, a
/// `D1_AH_MISSION_STEPS` file: `index when group list [region] [incident=...]`). Of each scripted
/// activity's steps, the first (the start's list) and every step that names a region (the list
/// served on entering that slice set) give the values of the records the start's list lacks
/// ([`ScriptedActivity::add_slice_values`]); the other steps are states, not slice lists.
pub fn apply_slice_lists(
    activities: &mut HashMap<u16, ScriptedActivity>,
    steps: &str,
    base: &d1_oracle::sensor::SensorPhaseUpdate,
    read: &dyn Fn(&str) -> Result<String, String>,
) -> Vec<String> {
    let num = |s: &str| s.strip_prefix("0x").map_or_else(|| s.parse::<u32>().ok(), |h| u32::from_str_radix(h, 16).ok());
    let mut seen = HashSet::new();
    let mut out = Vec::new();
    for line in steps.lines().map(|l| l.split('#').next().unwrap_or("").trim()).filter(|l| !l.is_empty()) {
        let f: Vec<&str> = line.split_whitespace().collect();
        let Some(a) = f.first().and_then(|i| i.parse::<u16>().ok()).and_then(|i| activities.get_mut(&i)) else { continue };
        if f.len() < 4 {
            continue;
        }
        let region = f.get(4).filter(|t| !t.starts_with("incident=")).and_then(|t| num(t));
        let first = seen.insert(a.index);
        if !first && region.is_none() {
            continue;
        }
        let Some(group) = num(f[2]) else {
            out.push(format!("⚠ activity {}: step list line {line:?}: bad group", a.index));
            continue;
        };
        let where_ = region.map_or_else(|| "the start".to_string(), |r| format!("slice set {r}"));
        out.push(match read(f[3]).and_then(|text| a.add_slice_values(base, group, &text)) {
            Ok(0) => continue,
            Ok(n) => format!(
                "⭐ script bridge: activity {} ({}): {n} served values from {} ({where_})",
                a.index, a.activity, f[3]
            ),
            Err(e) => format!("⚠ activity {}: step list {} not used: {e}", a.index, f[3]),
        });
    }
    out
}

/// Serve each scripted activity that `D1_AH_WORLD_TABLE` (`TABLE`, its text) names with the world
/// table's own list ([`ScriptedActivity::merge_world_list`]), as the instance serves that world
/// without the bridge. `read` opens a list named in the table. Returns one line per activity.
pub fn apply_world_table(
    activities: &mut HashMap<u16, ScriptedActivity>,
    table: &str,
    base: &d1_oracle::sensor::SensorPhaseUpdate,
    read: &dyn Fn(&str) -> Result<String, String>,
) -> Vec<String> {
    let num = |s: &str| s.strip_prefix("0x").map_or_else(|| s.parse::<u32>().ok(), |h| u32::from_str_radix(h, 16).ok());
    let mut out = Vec::new();
    for line in table.lines().map(|l| l.split('#').next().unwrap_or("").trim()).filter(|l| !l.is_empty()) {
        let f: Vec<&str> = line.split_whitespace().collect();
        let Some(a) = f.first().and_then(|i| i.parse::<u16>().ok()).and_then(|i| activities.get_mut(&i)) else { continue };
        if f.len() != 4 && f.len() != 5 {
            out.push(format!("⚠ activity {}: world table line {line:?} not used (want `index world group list [start]`)", a.index));
            continue;
        }
        if f[1] != a.world {
            out.push(format!("⚠ activity {}: the world table serves {:?}, the bridge {:?}; its own list stands", a.index, f[1], a.world));
            continue;
        }
        let Some(group) = num(f[2]) else {
            out.push(format!("⚠ activity {}: world table group {:?} unreadable", a.index, f[2]));
            continue;
        };
        let start = match f.get(4) {
            None => None,
            Some(s) => match num(s) {
                Some(r) => Some(r),
                None => {
                    out.push(format!("⚠ activity {}: world table start {s:?} unreadable", a.index));
                    continue;
                }
            },
        };
        let result = read(f[3]).and_then(|text| a.merge_world_list(base, group, &text, start));
        out.push(match result {
            Ok((world, ours, valued)) => format!(
                "⭐ script bridge: activity {} ({}) serves the world table's list {}: {world} rows ({valued} with values) \
                 and {ours} only the bridge's list names, lifetime starting at {}",
                a.index, a.activity, f[3], a.initial_lifetime()
            ),
            Err(e) => format!("⚠ activity {}: the world table's list {} not used: {e}; the bridge's own list stands", a.index, f[3]),
        });
    }
    out
}

impl std::fmt::Debug for ScriptConfig {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        let mut ids: Vec<_> = self.activities.keys().collect();
        ids.sort();
        f.debug_struct("ScriptConfig").field("sidecar", &self.sidecar).field("activities", &ids).finish_non_exhaustive()
    }
}

/// What a patrol's own host runs beside the enemies of the public areas (`D1_AH_PUBLIC_AMBIENT`): the patrol beacons and their
/// missions (`ps4/scripts/56578/patrol_*`). They need the project's own runner and its content export, whichever script host the
/// other activities have.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Patrols {
    /// The table's lines (`scripts/patrol-activities.txt`), with where their world's export is, or will be ([`Self::ready`]).
    pub rows: Vec<(String, String)>,
    /// The worlds that have none yet: those patrols play as without scripts.
    pub without: Vec<String>,
    pub runner: Vec<String>,
    /// The folder of the worlds' script folders.
    pub scripts: std::path::PathBuf,
}

impl Patrols {
    /// `worlds` is `D1_AH_WORLDS` (`<repo>/ps4/fixtures/56578/worlds`); `content` the folder `lab/script-runner/tools/worldexport.py`
    /// wrote. An export of another tool does not do: only its `<world>.ids.json` tells which beacon a player used.
    pub fn find(worlds: &std::path::Path, content: Option<&std::path::Path>) -> Result<Self, String> {
        let table = worlds.join("../scripts/patrol-activities.txt");
        let text = std::fs::read_to_string(&table).map_err(|e| format!("{}: {e}", table.display()))?;
        let repo = worlds.join("../../../..");
        let mut out = Self {
            runner: if cfg!(windows) { vec!["py".into(), "-3".into()] } else { vec!["python3".into()] },
            scripts: repo.join("ps4/scripts/56578"),
            ..Self::default()
        };
        let runner = repo.join("lab/script-runner/sidecar.py");
        if !runner.is_file() {
            // Without it a patrol would start, wait for its scripts and give them up, with only its own log to say so.
            return Err(format!("{} is missing", runner.display()));
        }
        out.runner.push(runner.display().to_string());
        for line in text.lines().map(|l| l.split('#').next().unwrap_or("").trim()).filter(|l| !l.is_empty()) {
            let world = line.split_whitespace().nth(1).unwrap_or_default();
            let export = content.map(|d| d.join(format!("{world}.json")).display().to_string());
            if !export.as_deref().is_some_and(Self::ready) && !out.without.iter().any(|w| w == world) {
                out.without.push(world.to_string());
            }
            out.rows.extend(export.map(|p| (line.to_string(), p)));
        }
        Ok(out)
    }

    /// Whether the export is there. On a player's first start it is still being read, one world after the other.
    fn ready(export: &str) -> bool {
        let p = std::path::Path::new(export);
        p.is_file() && p.with_extension("ids.json").is_file()
    }

    fn sidecar_env(&self, activity: &str) -> Vec<(String, String)> {
        let mut env = vec![("D1_SCRIPTS_DIR".to_string(), self.scripts.join(activity).display().to_string())];
        env.extend(["D1S_OBJECTIVE_PROGRESS", "D1_SCRIPTS_KNOWN_ORDERS", "D1_SCRIPTS_NEAREST_ORDERS"].map(|k| (k.to_string(), "1".to_string())));
        env
    }
}

/// A command line's words: split at blanks, a part in double quotes stays whole (a program folder with a blank in its path).
fn split_command(line: &str) -> Vec<String> {
    let (mut words, mut word, mut quoted) = (Vec::new(), None::<String>, false);
    for c in line.chars() {
        match c {
            '"' => {
                quoted = !quoted;
                word.get_or_insert_default();
            }
            c if c.is_whitespace() && !quoted => words.extend(word.take()),
            c => word.get_or_insert_default().push(c),
        }
    }
    words.extend(word);
    words
}

impl ScriptConfig {
    /// The sidecar's command for an activity, and what its environment has beside the host's: a patrol of [`Patrols`] has its own.
    pub fn sidecar_for(&self, a: &ScriptedActivity) -> (&[String], Vec<(String, String)>) {
        match &self.patrols {
            Some(p) if p.rows.iter().any(|(l, _)| l.split_whitespace().next() == Some(a.index.to_string().as_str())) => {
                (&p.runner, p.sidecar_env(&a.activity))
            }
            _ => (&self.sidecar, Vec::new()),
        }
    }

    /// The activity, when it is scripted now: a patrol is once its world's export is there.
    fn scripted(&self, index: u16) -> Option<&ScriptedActivity> {
        let a = self.activities.get(&index)?;
        let export = self.patrols.as_ref().and_then(|p| p.rows.iter().find(|(l, _)| l.split_whitespace().next() == Some(index.to_string().as_str())));
        export.is_none_or(|(_, export)| Patrols::ready(export)).then_some(a)
    }

    /// The oracle codec on its own thread.
    /// The host's wire codec, as the listener chooses it: stream B's native one under
    /// `D1_RSAT_NATIVE=1` (the client's own for schemas it does not cover), else the client's own.
    pub fn host_codec() -> CodecMaker {
        Arc::new(|| {
            let codec: Arc<dyn crate::codec::AhWireCodec> = if crate::native::enabled() {
                Arc::new(crate::native::NativeCodec)
            } else {
                Arc::new(crate::codec::SchemaCodec)
            };
            CodecWorker::spawn(codec)
        })
    }

    /// A cinematic-only activity has no script to start it: with a `D1_AH_MISSION_STEPS` schedule it
    /// plays that. Scripted, it held on its loading clouds (Hangar Stakes, native run tg13).
    pub fn leave_scenes_to_steps(&mut self, has_steps: impl Fn(u16) -> bool) {
        self.activities.retain(|i, a| a.end != EndKind::Cinematic || !has_steps(*i));
    }

    /// `D1_AH_SCRIPTS=1` and its knobs (see the module doc and the note). `Ok(None)` when off.
    pub fn from_env(base: &d1_oracle::sensor::SensorPhaseUpdate) -> Result<Option<Self>, String> {
        let on = |k: &str| std::env::var(k).is_ok_and(|v| v.trim() == "1");
        if !on("D1_AH_SCRIPTS") {
            return Ok(None);
        }
        let need = |k: &str| std::env::var(k).map_err(|_| format!("D1_AH_SCRIPTS=1 needs {k}"));
        let sidecar: Vec<String> = split_command(&need("D1_AH_SCRIPTS_SIDECAR")?);
        let table = need("D1_AH_SCRIPTS_ACTIVITIES")?;
        let text = std::fs::read_to_string(&table).map_err(|e| format!("D1_AH_SCRIPTS_ACTIVITIES {table}: {e}"))?;
        let read = |entry: &str| {
            let path = crate::sensor_list::listed_path(&table, entry);
            std::fs::read_to_string(&path).map_err(|e| format!("{}: {e}", path.display()))
        };
        // The generated world tables (stream E) and their slice states: `@generated` lists, the
        // phase regions and the slice -> bundle table.
        let worlds_dir = std::env::var("D1_AH_WORLDS").unwrap_or_else(|_| "ps4/fixtures/56578/worlds".into());
        let worlds = match crate::generated::GeneratedWorlds::load(std::path::Path::new(&worlds_dir)) {
            Ok(mut w) => {
                let states = std::env::var("D1_AH_SCRIPTS_SLICE_STATES")
                    .unwrap_or_else(|_| "ps4/fixtures/56578/scripts/slice-states.tsv".into());
                match std::fs::read_to_string(&states) {
                    Ok(t) => {
                        let n = w.load_slice_states(&t).map_err(|e| format!("{states}: {e:#}"))?;
                        tracing::info!("script bridge: {n} slice states from {states}");
                    }
                    Err(e) => tracing::warn!("script bridge: no slice states ({states}: {e}); phases take their regions from the table only"),
                }
                Some(w)
            }
            Err(e) => {
                tracing::warn!("script bridge: no generated world tables ({worlds_dir}: {e:#}); `@generated` lists are refused");
                None
            }
        };
        let bundles_dir = std::env::var("D1_BUNDLES_DIR").ok();
        let mut activities = HashMap::new();
        let mut cache = SliceRowsCache::new();
        // D1_AH_SCRIPTS_SKIP=164,...: these rows are left out; the activities play on D1_AH_MISSION_STEPS.
        let skip = std::env::var("D1_AH_SCRIPTS_SKIP").unwrap_or_default();
        let skipped = |line: &str| skip.split(',').any(|s| !s.trim().is_empty() && line.split_whitespace().next() == Some(s.trim()));
        for line in text.lines().map(|l| l.split('#').next().unwrap_or("").trim()).filter(|l| !l.is_empty() && !skipped(l)) {
            let mut a = ScriptedActivity::parse_cached(line, base, &read, worlds.as_ref(), &mut cache)
                .map_err(|e| format!("D1_AH_SCRIPTS_ACTIVITIES: {e}"))?;
            if a.bundles_path.is_none() {
                // The private content export (tools/script-host/tools/export-bundles.mjs).
                a.bundles_path = bundles_dir
                    .as_ref()
                    .map(|d| std::path::Path::new(d).join(format!("{}.json", a.world)))
                    .filter(|p| p.exists())
                    .map(|p| p.display().to_string());
            }
            activities.insert(a.index, a);
        }
        // D1_AH_PUBLIC_AMBIENT=1: with the enemies of the public areas, the patrol beacons and their missions. A patrol the table
        // above names itself stays as it is there. D1_AH_PUBLIC_PATROL_CONTENT: their export, else D1_BUNDLES_DIR.
        let mut patrols = None;
        if on("D1_AH_PUBLIC_AMBIENT") {
            let content = std::env::var("D1_AH_PUBLIC_PATROL_CONTENT").ok().filter(|d| !d.trim().is_empty()).or_else(|| bundles_dir.clone());
            match Patrols::find(std::path::Path::new(&worlds_dir), content.as_deref().map(std::path::Path::new)) {
                Ok(mut p) => {
                    p.rows.retain(|(line, _)| !skipped(line) && !line.split_whitespace().next().and_then(|i| i.parse().ok()).is_some_and(|i: u16| activities.contains_key(&i)));
                    for (line, export) in &p.rows {
                        let mut a = ScriptedActivity::parse_cached(line, base, &read, worlds.as_ref(), &mut cache)
                            .map_err(|e| format!("patrol-activities.txt: {e}"))?;
                        a.bundles_path = Some(export.clone());
                        activities.insert(a.index, a);
                    }
                    tracing::info!("⭐ D1_AH_PUBLIC_AMBIENT=1 - {} patrols have their beacons' missions", p.rows.iter().filter(|(_, export)| Patrols::ready(export)).count());
                    if !p.without.is_empty() {
                        tracing::warn!(
                            "⚠ no beacon can be used in {} until there is a content export of lab/script-runner/tools/worldexport.py for them \
                             (D1_AH_PUBLIC_PATROL_CONTENT, else D1_BUNDLES_DIR); it is looked for whenever such a patrol starts",
                            p.without.join(", ")
                        );
                    }
                    patrols = Some(p);
                }
                Err(e) => tracing::warn!("⚠ D1_AH_PUBLIC_AMBIENT=1: no beacon can be used: {e}"),
            }
        }
        // The hand world table (`D1_AH_WORLD_TABLE`, rows that win over the generated worlds): a
        // scripted activity it names starts from the world's own list, as the world table serves
        // it without the bridge (run fg3b, 6 November: the live list, @phase 0, plays).
        if let Some(path) = std::env::var("D1_AH_WORLD_TABLE").ok().filter(|p| !p.trim().is_empty()) {
            let table = std::fs::read_to_string(&path).map_err(|e| format!("D1_AH_WORLD_TABLE {path}: {e}"))?;
            let read = |entry: &str| {
                let p = crate::sensor_list::listed_path(&path, entry);
                std::fs::read_to_string(&p).map_err(|e| format!("{}: {e}", p.display()))
            };
            for line in apply_world_table(&mut activities, &table, base, &read) {
                if line.starts_with('⚠') {
                    tracing::warn!("script bridge: {line}");
                } else {
                    tracing::info!("{line}");
                }
            }
        }
        // The step schedule's slice lists (`D1_AH_SCRIPTS_SLICE_LISTS`, else `D1_AH_MISSION_STEPS`):
        // the served values of the records a slice set adds (run fg2d: the Tower cinematic /6/1).
        if let Some(path) = ["D1_AH_SCRIPTS_SLICE_LISTS", "D1_AH_MISSION_STEPS"]
            .iter()
            .find_map(|k| std::env::var(k).ok().filter(|p| !p.trim().is_empty()))
        {
            let steps = std::fs::read_to_string(&path).map_err(|e| format!("D1_AH_SCRIPTS_SLICE_LISTS {path}: {e}"))?;
            let read = |entry: &str| {
                let p = crate::sensor_list::listed_path(&path, entry);
                std::fs::read_to_string(&p).map_err(|e| format!("{}: {e}", p.display()))
            };
            for line in apply_slice_lists(&mut activities, &steps, base, &read) {
                if line.starts_with('⚠') {
                    tracing::warn!("script bridge: {line}");
                } else {
                    tracing::info!("{line}");
                }
            }
        }
        // `D1_AH_SCRIPTS_PUBLIC_START_LIST=1`: a story mission that starts in a public slice set is
        // served the live mission host's list (after the values above are in, which it keeps).
        if std::env::var("D1_AH_SCRIPTS_PUBLIC_START_LIST").is_ok_and(|v| v.trim() == "1") {
            if let Some(w) = worlds.as_ref() {
                apply_public_start_list(&mut activities, w, base);
            } else {
                tracing::warn!("script bridge: D1_AH_SCRIPTS_PUBLIC_START_LIST needs the generated world tables; ignored");
            }
        }
        let world_loot = match std::env::var("D1_AH_SCRIPTS_WORLD_LOOT").ok().filter(|p| !p.trim().is_empty()) {
            Some(path) => {
                let text = std::fs::read_to_string(&path).map_err(|e| format!("D1_AH_SCRIPTS_WORLD_LOOT {path}: {e}"))?;
                let drops = WorldLoot::parse_table(&text)?;
                tracing::info!("script bridge: {} world-loot drops from {path} (D1_AH_SCRIPTS_WORLD_LOOT)", drops.len());
                drops
            }
            None => Vec::new(),
        };
        let device_rules = match std::env::var("D1_AH_SCRIPTS_DEVICE_RULES").ok().filter(|p| !p.trim().is_empty()) {
            Some(path) => {
                let text = std::fs::read_to_string(&path).map_err(|e| format!("D1_AH_SCRIPTS_DEVICE_RULES {path}: {e}"))?;
                let rules = DeviceRule::parse_table(&text)?;
                tracing::info!("script bridge: {} device rules from {path} (D1_AH_SCRIPTS_DEVICE_RULES)", rules.len());
                rules
            }
            None => Vec::new(),
        };
        let start_delay = start_delay_from(std::env::var("D1_AH_SCRIPTS_START_DELAY").ok().as_deref())?;
        let arrival_cushion = arrival_cushion_from(std::env::var("D1_AH_SCRIPTS_ARRIVAL_CUSHION").ok().as_deref())?;
        let list_retry = list_retry_from(std::env::var("D1_AH_SCRIPTS_LIST_RETRY").ok().as_deref())?;
        tracing::info!(
            "script bridge: the scripts start {:.0} s after the client's answer to the first full list, {:.0} s when it has not \
             reported the start slice set (D1_AH_SCRIPTS_START_DELAY; ⚠ a stand-in cushion)",
            start_delay.as_secs_f64(),
            (start_delay * UNREPORTED_DELAYS).as_secs_f64()
        );
        let assist = match AssistKnob::from_env() {
            Ok(a) => a,
            Err(e) => {
                tracing::warn!("script bridge: {e}");
                None
            }
        };
        if let Some(a) = &assist {
            tracing::warn!(
                "⚠ script bridge: D1_AH_SCRIPTS_ASSIST={} s (LAB ONLY, SYNTHETIC): the sidecar will treat player-only waits as met; a run that used it is not a played mission",
                a.seconds
            );
        }
        let catalogue = std::env::var("D1_AH_SCRIPTS_INCIDENTS")
            .unwrap_or_else(|_| "ps4/fixtures/56578/incidents-56578.tsv".into());
        let incidents = IncidentCatalog::load(std::path::Path::new(&catalogue)).map_err(|e| {
            format!("D1_AH_SCRIPTS_INCIDENTS: {e} (the 56578 incident catalogue, PR #306)")
        })?;
        let scoreboard_columns = match std::env::var("D1_AH_SCRIPTS_SCOREBOARD_COLUMNS") {
            Ok(path) => std::fs::read_to_string(&path)
                .map_err(|e| format!("D1_AH_SCRIPTS_SCOREBOARD_COLUMNS {path}: {e}"))?
                .lines()
                .map(|l| l.split('#').next().unwrap_or("").trim())
                .filter(|l| !l.is_empty())
                .map(|l| u32::from_str_radix(l.trim_start_matches("0x"), 16).map_err(|_| format!("scoreboard column {l:?}")))
                .collect::<Result<_, _>>()?,
            Err(_) => Vec::new(),
        };
        let (host_moves, bad) = parse_host_moves(&std::env::var("D1_AH_SCRIPTS_HOST_MOVES").unwrap_or_default());
        for b in bad {
            tracing::warn!("D1_AH_SCRIPTS_HOST_MOVES: ignoring {b:?} (want WORLD:FROM:TO, e.g. moon_raid_1:0:32)");
        }
        Ok(Some(Self {
            sidecar,
            activities,
            gen: base.gen,
            tail: base.tail,
            incidents,
            incidents_path: Some(catalogue),
            mission_phase: on("D1_AH_SCRIPTS_MISSION_PHASE"),
            send_unlisted: on("D1_AH_ROWS_UNLISTED"),
            delta_init: on("D1_AH_ROWS_DELTA_INIT"),
            scoreboard_columns,
            rewards: Arc::new(Mutex::new(LoggedRewards)),
            codec: Self::host_codec(),
            active_bundles: !std::env::var("D1_AH_SCRIPTS_ACTIVE_BUNDLES").is_ok_and(|v| v.trim() == "0"),
            start_delay,
            arrival_cushion,
            force_phase_teleport: on("D1_AH_SCRIPTS_FORCE_PHASE_TELEPORT"),
            intro_exit_move: on("D1_AH_SCRIPTS_INTRO_EXIT_MOVE"),
            cine_exit_move: on("D1_AH_SCRIPTS_CINE_EXIT_MOVE"),
            host_moves,
            list_retry,
            world_loot,
            device_rules,
            assist,
            patrols,
        }))
    }
}

// ── the bridge ───────────────────────────────────────────────────────────────────────────────────

/// Starts a sidecar for an activity.
pub type Launcher = Box<dyn FnMut(&ScriptedActivity) -> Result<Box<dyn SidecarLink>, String> + Send>;

/// How many times a sidecar that did not start is tried, and how long apart.
const LAUNCH_ATTEMPTS: u32 = 3;
const LAUNCH_RETRY: Duration = Duration::from_secs(2);
/// A codec failure backs frames off this long (heartbeats continue).
const CODEC_BACKOFF: Duration = Duration::from_secs(3);
/// Ticks the sidecar may be behind (20 s at 10 Hz) before the clock waits for it.
const MAX_TICKS_OUT: u64 = 200;

/// The items still to come for the ACTIVITY REWARDS screen of the run that just completed.
struct BoardItems {
    /// The lines the store's file had at the completion: earlier grants.
    seen: HashSet<String>,
    /// The players whose item is on the board.
    shown: HashSet<[u8; 8]>,
    next: Option<Instant>,
    until: Option<Instant>,
}

struct Run {
    activity: ScriptedActivity,
    link: Option<Box<dyn SidecarLink>>,
    attempts: u32,
    retry_at: Option<Instant>,
    /// The sidecar answered `hello` with `loaded`.
    loaded: bool,
    /// Its rows are stand-ins (no content export): they never go on the wire.
    stand_in: bool,
    started: bool,
    /// When the scripts started (the stand-in ready timer counts from it at the earliest).
    started_at: Option<Instant>,
    halted: Option<String>,
    /// `D1_AH_SCRIPTS_PLAYER_MONITOR`: the last count sent per monitor (group, index).
    monitor_counts: HashMap<(u32, i16), u32>,
    /// The player rows whose game says it waits for its player with no body, only a Ghost ([`crate::row_encoders::ghost_waits`]).
    ghosts_wait: std::collections::BTreeSet<i16>,
    /// The last 10 Hz stamp sent as a `tick`, and how many ticks have no `tick_done` yet.
    last_tick: Option<u32>,
    ticks_out: u64,
    lifetime_state: i8,
    mission_phase: Option<MissionPhase>,
    /// The named spawn points the scripts bring the party back to, the slice set and the name's hash, or that they took them
    /// away; `None` while they never said (the row's two words are then left alone).
    respawn_point: Option<Option<(u32, u32)>>,
    /// Where the scripts want the party while an encounter runs, in the same way.
    quarantine: Option<Option<crate::row_encoders::Quarantine>>,
    complete: bool,
    ended: bool,
    /// When that was.
    ended_at: Option<Instant>,
    rewarded: bool,
    current_slice: Option<u32>,
    /// The slice set of the client's latest udt 21 report, whatever its name hash. The client
    /// reports the empty-name hash for the slice sets it walks into (runs gh62, rst28: 104, 105,
    /// 56), so `current_slice` (named reports only) is rarely set; the mission host's relist for a
    /// phase's slice set keys on this (`D1_AH_SCRIPTS_PUBLIC_START_LIST`).
    reported_slice: Option<u32>,
    /// The slice set the client's last report puts it in, set 0 included (`shared_scripts::current_set`).
    client_set: Option<u32>,
    /// F42: world-loot rows already announced in this run.
    loot_announced: std::collections::BTreeSet<RowKey>,
    /// F49: the loot cache's special weapon was granted in this run.
    special_weapon_granted: bool,
    /// The enabled loot rows' materials, by (bundle, type index), as the sidecar names them (`wire.material`).
    loot_materials: BTreeMap<(u32, i16), u32>,
    /// The party was wiped out in this run.
    wiped: bool,
    /// `D1_AH_SCRIPTS_SCOREBOARD`: kills and deaths the client reported this run (precision kills
    /// are not counted: no client incident for them is known).
    /// Kills, deaths and orb creation reports by player key.
    score: HashMap<[u8; 8], MissionScore>,
    /// The reports were not attributable to one player (logged once).
    score_unattributed_logged: bool,
    /// The scoreboard row was set at the completion at this time (the lifetime-7 spacing warning reads it).
    score_sent_at: Option<Instant>,
    /// The live board ([`ScriptBridge::board_live`]): when it is looked at next, the raid's page of the running
    /// phase, and whether a list without the row's value was logged.
    board_at: Option<Instant>,
    board_page: u32,
    /// The fireteam's points, in the Challenge of the Elders only.
    elders: Option<crate::elders_score::Score>,
    board_missing_logged: bool,
    /// The client reads the activity's own board ([`crate::state::own_rules`]), not the mission list.
    own_rules: bool,
    /// The rewards screen's items are being looked for: the store's lines from before this grant, and until when.
    board_items: Option<BoardItems>,
    /// F52: device armings due (when, object), and the props already armed.
    device_arming: Vec<(Instant, RowKey)>,
    /// Devices told to stand at rest first, and when their order is due.
    device_orders: Vec<(Instant, RowKey)>,
    devices_armed: HashSet<RowKey>,
    /// `D1_AH_SCRIPTS_INTERACTABLE`: the activity flags the scripts hold raised, in raise order.
    activity_flags: Vec<u32>,
    /// The flags one player holds alone, by its key as the sidecar knows it.
    player_flags: HashMap<String, Vec<u32>>,
    unsupported: HashSet<String>,
    /// The lifetime changed and no frame has carried it yet.
    lifetime_unsent: bool,
    /// `D1_AH_SCRIPTS_START_PHASE` (lab): the lifetime's catch-up after a start at a later phase,
    /// one value per frame as a normal run goes 1, 4, 3: 3 = armed, waiting for the scripts' first
    /// lifetime value (or `ramp_armed_at` + 2 s), 1 = the hold (4) is next, 2 = gameplay (3).
    start_ramp: u8,
    ramp_armed_at: Option<Instant>,
    /// The ramp has finished: the scripts' initial lifetime (below 3) no longer applies.
    ramp_done: bool,
    ramp_swallow_logged: bool,
    /// The last lifetime value a frame carried, and that frame's stamp.
    lifetime_sent: Option<(i8, u32)>,
    /// What the client reported of the rows the scripts placed.
    reports: RowReports,
    /// The sidecar's lifetime numbering disagreed with the host's (logged once).
    wire_disagreed: bool,
    /// Sidecar messages waiting for the pending lifetime value to go out (see [`Self::holds`]).
    held: VecDeque<SidecarMsg>,
    /// Where each player is and has been, by player key (`None`: a lone client without one).
    whereabouts: BTreeMap<Option<[u8; 8]>, Whereabouts>,
    way: PartyWay,
    /// The last `active_bundles` sent: both lists, sorted.
    areas_sent: Option<(Vec<u32>, Vec<u32>)>,
    /// The slice set whose sensor list the row table serves (the start's at the join).
    list_slice: Option<u32>,
    /// The slice sets the members of a shared instance are in ([`ScriptBridge::set_members_in`]).
    members_in: Vec<u32>,
    /// Public slice sets already logged as listed by the public host (`D1_AH_SCRIPTS_PUBLIC_START_LIST`).
    public_slice_logged: Vec<u32>,
    /// The slice set the latest mission phase resolved to (`D1_AH_SCRIPTS_PUBLIC_START_LIST`).
    phase_slice: Option<u32>,
    /// The region the latest mission phase runs in, of any activity: where a hard wipe's respawn puts the party.
    phase_region: Option<u32>,
    /// `D1_AH_SCRIPTS_SKIP_STOP`: the held `cinematic_skipped`, its row (bundle, type index) and the
    /// time it goes to the scripts anyway.
    pending_skip: Option<(HostMsg, (u32, i16), Instant)>,
    /// The public start slice set's relist went out (`D1_AH_SCRIPTS_PUBLIC_START_LIST`).
    start_relisted: bool,
    /// When the first full list went out: the start cushion counts from here without the udt 6
    /// gate ([`ScriptConfig::list_retry`] `None`).
    full_at: Option<Instant>,
    /// When the latest full list went out.
    last_full_at: Option<Instant>,
    /// When the client first answered a full list with a udt 6: with the gate, the start cushion
    /// counts from here (run fg2f).
    sensed_at: Option<Instant>,
    /// The players who answered a full list with a udt 6, and those it went out again for when they arrived without
    /// having answered one ([`ScriptBridge::resend_on_arrival`]).
    list_answers: std::collections::BTreeSet<Option<[u8; 8]>>,
    resent_to: std::collections::BTreeSet<Option<[u8; 8]>>,
    /// How many times the unanswered first full list went out again.
    list_retries: u32,
    /// `D1_AH_SCRIPTS_READY_ON_SENSE`: each player's player-row tracker and when its first sense came.
    row_trackers: HashMap<String, PlayerRowTracker>,
    row_first_at: HashMap<String, Instant>,
    /// When the first player-row sense of any player came (the scripts start from it).
    row_sense_at: Option<Instant>,
    /// Players ready by a player-row sense or the fallback timer.
    ready_keys: Vec<String>,
    /// The scripts started on a player-row sense, so `ready` follows `ready_keys`.
    ready_by_sense: bool,
    /// The start is waiting for the cushion (logged once).
    start_held_logged: bool,
    /// Where the client is, or is going: its own last udt 21 report, else the last region the
    /// host moved it to, else the start slice set it loads at the join. A phase whose region is
    /// this one asks for no teleport (run fg2: a teleport to 25 while the client was still
    /// loading its initial 25 de-instantiated it, and the load never finished).
    believed_slice: Option<u32>,
    /// The slice set of the host's own last move (a phase's teleport), until the client reports
    /// another one.
    host_moved: Option<u32>,
    /// The slice set the client's own TARGET record named while no host move was in flight and it
    /// was not the start set: the player walked out of the start before any phase moved it. Set
    /// once, never cleared for the run (`intro_exit_move`).
    left_start_by_target: Option<u32>,
    /// The client's own TARGET record named the start set (it is loading or in the intro). Only a
    /// later target away from the start counts as walking out: right after the join the record can
    /// still name the world the player came from.
    targeted_start: bool,
    /// The client has been in `host_moved` (a report naming it, or the arrival) since that move.
    /// Until then a report of another set is the one it is leaving: run cx180e's client sent a
    /// udt 21 (a 12-byte update of its slice record) still naming 24 0.45 s after phase 3's move to 25, which ended the move and
    /// with it the cinematic exit (the client sat in the black set 25 through phases 4-7).
    move_reached: bool,
    /// `host_moved`, once the scripts entered the cinematic hold with the client there
    /// (`cine_exit_move`).
    cine_set: Option<u32>,
    /// The phase whose move set `host_moved`, and the phase now running (`cine_arm`).
    moved_in: Option<u32>,
    phase_now: Option<u32>,
    wrath_final_room: bool,
    wrath_claims: std::collections::BTreeSet<String>,
    /// Client events before the scripts start, sent after `start` in order.
    before_start: VecDeque<HostMsg>,
    /// A phase moved the client to another slice set: the script clock is held until it arrives
    /// and the arrival cushion has passed (run fg2e).
    arrival: Option<Arrival>,
    /// Who reported being in the arrival's slice set, and who of them has sent a udt 6 since, with a full list out (see
    /// [`ARRIVAL_ANSWERED`]).
    arrival_in: std::collections::BTreeSet<Option<[u8; 8]>>,
    arrival_answers: std::collections::BTreeSet<Option<[u8; 8]>>,
    /// The record of a run another host began, until this one is where that was ([`crate::goes_on`]); then `resumed`.
    replay: Option<going_on::Replay>,
    resumed: bool,
}

/// The script clock's hold after a phase's move (see [`ScriptConfig::arrival_cushion`]).
#[derive(Clone, Copy, Debug, PartialEq)]
enum Arrival {
    /// Waiting for the client to reach `region`: its udt 21 report, else the host's teleport
    /// request finished ([`ScriptBridge::teleport_finished`]), else [`ARRIVAL_TIMEOUT`].
    Moving { region: u32, since: Instant },
    /// Arrived; the clock runs again at `until`.
    Cushion { region: u32, until: Instant },
}

/// A relist clears the table's pending deltas; a held skip's stop row (`D1_AH_SCRIPTS_SKIP_STOP`)
/// must still go out, so it is marked changed again right after.
fn relist_rows(rows: &mut RowTable, skip_key: Option<RowKey>, list: Vec<(RowKey, Row)>, keep: &[RowKey]) {
    // The row stays listed even when the new list (another slice set's) does not name it.
    let keep: Vec<RowKey> = keep.iter().copied().chain(skip_key).collect();
    rows.relist(list, &keep);
    if let Some(row) = skip_key.and_then(|k| rows.get(&k).cloned().map(|r| (k, r))) {
        let (key, stop) = row;
        // A different value, then the stop again: the table marks the row dirty for the next delta.
        rows.set(key, Row { a: None, ..stop.clone() });
        rows.set(key, stop);
    }
}

impl Run {
    /// Slice set `region`'s list, with the rows of every set another member is in: a row the table does not list is held
    /// back, and nothing the scripts did there reached who was in another set than the last one entered. A game passes over
    /// what is for another area (56578 `0x2D0E45`) or what it does not know (`0x2D0DC9`).
    fn slice_list(&self, region: u32) -> Option<Vec<(RowKey, Row)>> {
        let mut rows = self.activity.slice_list(region)?;
        let mut named: HashSet<RowKey> = rows.iter().map(|(k, _)| *k).collect();
        for set in self.members_in.iter().filter(|s| **s != region) {
            let start = || self.activity.mission_list.as_ref().filter(|m| m.start_relist.0 == *set).map(|m| m.start_relist.1.clone());
            let theirs = self.activity.slice_list(*set).or_else(start).into_iter().flatten();
            rows.extend(theirs.filter(|(k, _)| *k != self.activity.lifetime && named.insert(*k)));
        }
        Some(rows)
    }

    /// The client reports slice set `region` (udt 21) against the host's last move.
    fn left_host_move(&mut self, region: u32) {
        match host_move_report(self.host_moved, self.move_reached, region) {
            MoveReport::Reached => self.move_reached = true,
            MoveReport::Left => {
                tracing::info!(
                    "script bridge: the client reports slice set {region}, not the host's move target {:?} it had reached: that move (and its cinematic exit {:?}) ends",
                    self.host_moved, self.cine_set
                );
                self.host_moved = None;
                self.move_reached = false;
                self.cine_set = None;
            }
            MoveReport::Leaving => {
                if self.host_moved.is_some_and(|m| m != region) {
                    tracing::debug!("script bridge: the client still reports slice set {region} on its way to {:?}", self.host_moved);
                }
            }
        }
    }

    /// The held skip's cinematic row (`D1_AH_SCRIPTS_SKIP_STOP`).
    fn skip_key(&self) -> Option<RowKey> {
        let (_, (bundle, type_index), _) = self.pending_skip.as_ref()?;
        Some(RowKey { group: self.activity.group_of(*bundle), kind: crate::row_encoders::KIND_CINEMATIC, index: *type_index })
    }

    /// Whether `m` must wait until the pending lifetime value has gone out: each lifetime state the
    /// scripts set reaches the client in its own frame (results 6 before ended 8, as the live hosts
    /// sent them; the post-game reads the scoreboard while the phase is below 7), and `ended` comes
    /// after the last one.
    fn holds(&self, m: &SidecarMsg) -> bool {
        if !self.lifetime_unsent {
            return false;
        }
        match m {
            SidecarMsg::Ended {} => true,
            SidecarMsg::Rows { changes } => changes.iter().any(|c| {
                c.kind == "lifetime"
                    && c.state.get("state").and_then(Value::as_i64).and_then(|s| lifetime_wire_state(s, self.activity.end))
                        .is_some_and(|s| s != self.lifetime_state)
            }),
            _ => false,
        }
    }
}

/// One instance's bridge. See the module doc.
pub struct ScriptBridge {
    config: Arc<ScriptConfig>,
    /// `D1_AH_SCRIPTS_START_PHASE` (lab): activity index -> the phase its scripts start at.
    start_phase: HashMap<u16, u32>,
    launch: Launcher,
    /// The patrol that was joined before its world's export was there.
    unready: Option<u16>,
    rows: RowTable,
    encoders: RowEncoders,
    codec: Option<CodecWorker>,
    in_flight: Option<FramePlan>,
    /// See [`Self::set_alone`].
    alone: bool,
    /// Members of a shared instance who are owed a full list of their own, the member the frame
    /// being encoded is for, and the member the frame just returned is for (None: everyone).
    copies_wanted: VecDeque<u64>,
    copy_in_flight: Option<u64>,
    frame_member: Option<u64>,
    /// Authority tables owed to members of a shared instance, each in a frame of its own.
    grants_wanted: VecDeque<(u64, d1_oracle::sensor::SensorAuthority)>,
    /// Members whose game forgets its counts of the squads before its grant.
    fresh_wanted: std::collections::BTreeSet<u64>,
    /// The rows of squads that fell go out before the next grant ([`Self::area_passes`]).
    fallen_first: bool,
    /// Full lists sent to every member.
    shared_lists: u64,
    codec_retry: Option<Instant>,
    run: Option<Run>,
    players: Vec<CharacterRef>,
    /// Host udt 18 struct images to send (the completion envelope).
    incidents_out: VecDeque<Vec<u8>>,
    /// Completion chains whose body is being encoded, in submission order.
    bodies_pending: VecDeque<(&'static [u32], Option<[u8; 8]>)>,
    /// `D1_SANDBOX`: the member-count factor of `sandbox scale`, and (knob on) the factor each placed squad row took, by
    /// placement (`placedAt`), so a later change to a row keeps the factor it was placed with.
    sandbox_scale: f64,
    sandbox_track: bool,
    sandbox_placed: HashMap<(u32, i16), (Value, f64)>,
    region_out: Option<u32>,
    /// The start slice set the instance serves at the join (its membership's region record), set
    /// by the instance before it passes the join on ([`Self::set_served_start`]).
    served_start: Option<u32>,
    /// The activity the client launched, when `D1_AH_ACTIVITY_REMAP` served another in its place
    /// ([`Self::set_remapped_launch`]).
    remapped_launch: Option<u32>,
    /// The strike or story playlist the client launched, when this join serves one of its members
    /// ([`Self::set_launched_playlist`]).
    launched_playlist: Option<u32>,
    /// The served world's bubble count, set by the instance before it passes the join on
    /// ([`Self::set_world_bubbles`]): the join grant gives the client blocks `0..bubbles` and 64.
    world_bubbles: Option<usize>,
    host_id: u64,
    /// `D1_AH_SCRIPTS_INTERACTABLE`: this bridge's place in the process-wide interaction link
    /// (the host id it is registered under, and its queue of hashes public instances deliver).
    interaction_link: Option<(u64, InteractionQueue)>,
    /// The mission host and fireteam size last told to the public instances beside it.
    party_told: Option<(u64, u8)>,
    /// On a scripted patrol: the last kill reports the scripts were told of (killer, serial), newest first.
    patrol_kills: VecDeque<(String, Option<u32>)>,
    /// How late it can have been by the client's world clock as a player trigger last reported ([`RowTable::client_tick`]).
    trigger_told: HashMap<RowKey, u32>,
    /// And the bodies of the last other deeds ([`HostMsg::Deed`]).
    patrol_deeds: VecDeque<Vec<u8>>,
    /// The bodies of the last reports of Orbs.
    orb_reports: VecDeque<Vec<u8>>,
    /// The last pickup reports on a patrol: whether a public area's connection brought it, and its body.
    pickups: VecDeque<(bool, Vec<u8>)>,
    /// The consoles and filters routed to the public instances: every later value of theirs follows.
    routed_consoles: std::collections::BTreeSet<RowKey>,
    /// `D1_AH_SCRIPTS_READY_ON_SENSE`: a player is ready at the client's second, changed
    /// player-row sense (the scripts still start after the cushion unless `start_on_sense`).
    ready_on_sense: bool,
    /// `D1_AH_SCRIPTS_START_ON_SENSE` (with `ready_on_sense`): the first player-row sense starts
    /// the scripts at once, ending the start cushion.
    start_on_sense: bool,
    /// This bridge's registration for public instances' "player ready" (see [`interaction_links`]).
    ready_link: Option<(u64, ReadyQueue)>,
    /// `D1_AH_SCRIPTS_PUBLIC_INCIDENTS`: incidents public instances report reach this bridge.
    public_incidents: bool,
    /// `D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES`: see [`relist_private_slices_knob`].
    relist_private_slices: bool,
    own_rules: bool,
    /// `D1_AH_SCRIPTS_SKIP_STOP`: see [`skip_stop_knob`].
    skip_stop: bool,
    incident_link: Option<(u64, IncidentQueue)>,
    /// The player key of the member whose message is being handled (None: not known).
    reporter: Option<[u8; 8]>,
    /// `D1_AH_SCRIPTS_PUBLIC_SENSE`: counts public instances report reach this bridge.
    public_sense: bool,
    sense_link: Option<(u64, SenseQueue)>,
    /// `D1_AH_SCRIPTS_OBJECT_STATES` ([`object_states_knob`]).
    object_states: bool,
    /// Whether an object stands and who carries it goes to the scripts of every activity; the rest of `object_states` only
    /// where the rows are.
    object_alive: bool,
    /// The object states and the hard wipe as their knobs say; `D1_AH_SCRIPTS_ROWS_ACTIVITIES` can keep them to some activities.
    rows_wanted: (bool, bool),
    pub frames_sent: u64,
    /// `D1_AH_HARD_WIPE=1` (default off): the live host's timed wipe sequence ([`Wipe`]).
    hard_wipe: bool,
    wipe: Option<Wipe>,
    /// Which try of the wipe runs, and the first one's start tick ([`WIPE_TRIES`]).
    wipe_tries: u32,
    wipe_first: u32,
    /// No further try: a retry saw somebody come back, or somebody joined during the wipe.
    wipe_back: bool,
    wipe_joined: bool,
    /// Whose game finished the restart's area change (see [`Self::restart_arrived`]).
    restart_arrivals: std::collections::BTreeSet<Option<[u8; 8]>>,
    /// The tick of the last of them.
    restart_arrived_at: u32,
    /// How far each player's own game says it is with a restart ([`Self::client_restart`]).
    client_restarts: HashMap<Option<[u8; 8]>, ClientRestart>,
    /// Who was in the activity when the restart began: whoever joins later loads the new world by itself.
    restart_party: std::collections::BTreeSet<Option<[u8; 8]>>,
    /// The squads and named members the scripts wrote in this phase, and the objects they made in it: a wipe takes them away.
    phase_placed: std::collections::BTreeSet<RowKey>,
    /// The last wipe's world restart, for the membership ([`WorldRestart`]).
    restart: Option<WorldRestart>,
    /// The darkness zone is off until this tick ([`Self::wipe_light_on`]).
    wipe_light: Option<u32>,
    /// `D1_AH_HARD_WIPE_BY_SCRIPTS=1` (default off): the clients' death reports do not start a wipe, only the sidecar's
    /// `all_dead` does. For a party with players this host has no member for: it cannot tell whose death a report is.
    wipe_by_scripts: bool,
    /// The sidecar's `hard_wipe_armed` (a darkness zone): a wipe may start.
    wipe_armed: bool,
    /// Deaths reported (2079) and not yet answered by a respawn.
    wipe_dead: u32,
    /// The players whose own connection reported the death (a leaver's goes with it).
    /// The world's public slice sets, and who is in one (the hard wipe leaves them alone).
    public_regions: Vec<u32>,
    spawn_transitions: bool,
    /// Slice set -> the spawn point the last player to head for it named: the entrance the party came in by. An area with
    /// neither an unnamed nor a `default` set (Crota's Abyss) gets nobody back up at a restart that names none.
    entrances: HashMap<u32, u32>,
    in_public: std::collections::BTreeSet<Option<[u8; 8]>>,
    dead_players: std::collections::BTreeSet<[u8; 8]>,
    /// The players who left (they keep their slot in `players`; a player who joins again is back).
    left_players: std::collections::BTreeSet<[u8; 8]>,
    /// The scripts' tick at which each of them left.
    left_at: HashMap<[u8; 8], u64>,
    /// The stamp the reset list must carry (see [`WIPE_STEPS`]), until a full list takes it.
    wipe_pin: Option<u32>,
    /// The per-host incident counter's next value (see [`incident_head`]).
    incident_counter: Option<u32>,
    /// The player keys of those who play without being members (the lab's bots), as a player bundle holds them, the highest byte
    /// first (`player_key_of_identity`): see [`Self::guest_joins`].
    guests: Vec<[u8; 8]>,
    /// What the clients last said of each player in a report about him: his record, for the lines the host says of him.
    player_records: HashMap<[u8; 8], crate::state::PlayerRecord>,
    /// Encounters started so far (the insertion-point pairs' ordinal) and the phase that last sent one.
    encounters: u32,
    pair_phase: Option<u32>,
    wipe_row_warned: bool,
    index_overflow_logged: bool,
    /// Stream O2: the scripts' phases, wipes and completion as activity-framework events, for the
    /// instance's `activity_driver::RunDriver` ([`Self::take_framework_events`]).
    framework_events: Vec<crate::encounter_framework::Event>,
    /// The incidents that open a chest ([`crate::activity_driver::chest_incidents`]). One client reports it, on its own
    /// connection or a public area's; as a framework event every member's run hears of it, so everybody is paid.
    chests: std::collections::BTreeSet<u32>,
    /// `D1_AH_SCRIPTS_SCOREBOARD=1`: the kind-15 scoreboard row goes out at the completion, and all the way
    /// through where [`Self::board_live`] holds.
    scoreboard: bool,
    /// Where the player store names the items of its grants ([`crate::checkpoints::granted_file_for`]).
    granted: Option<std::path::PathBuf>,
    /// `D1_AH_STATUS_FILE`: the live mission state as JSON for the lab bot (observes only; `None` = off).
    status: Option<crate::status_file::StatusFile>,
    /// `D1_AH_PUBLIC_AMBIENT`: this bridge runs a public instance's ambient world ([`Self::start_ambient_world`]).
    ambient: Option<AmbientRun>,
    /// A mission's bridge where public areas run their own squads: its squads there count their generations from this, the time it
    /// was made, which no area's run and no earlier mission's reaches ([`RowEncoders::set_squads_from`]).
    beside_ambient: Option<u32>,
    /// The zone to capture a mission's scripts opened last, and the number of its last reset.
    mission_zone: Option<((u32, i16), u32)>,
    /// The rewards service, and what it is put back to after a replay, which pays nobody.
    rewards: Arc<Mutex<dyn ActivityRewards + Send>>,
    paid_after: Option<Arc<Mutex<dyn ActivityRewards + Send>>>,
    /// `D1_AH_GOES_ON` ([`crate::goes_on`]): where the records are, this run's, the one to go on with, and where its players were.
    goes_on: Option<std::path::PathBuf>,
    journal: Option<crate::goes_on::Journal>,
    going_on: Option<crate::goes_on::Record>,
    places: HashMap<[u8; 8], (u32, u32)>,
}

/// In which order the party first entered each slice set and each bundle: one order for everybody, so that a player who
/// joined ahead and walks back into a set new to it is still behind the later ones.
#[derive(Debug, Clone, Default)]
struct PartyWay {
    sets: BTreeMap<u32, u32>,
    bundles: BTreeMap<u32, u32>,
}

/// Where one player is: the slice set (the last with bundles that it reported, or that the host moved it to), that set's
/// place in the [`PartyWay`], and the bundles of all sets it has been in (a joiner: or that lay behind it when it came).
#[derive(Debug, Clone, Default)]
struct Whereabouts {
    at: Option<u32>,
    reached: u32,
    been: std::collections::BTreeSet<u32>,
}

impl Whereabouts {
    /// A player who joins a party: until its first report it has passed what the party has.
    fn seeded(passed: &[u32]) -> Self {
        Self { at: None, reached: u32::MAX, been: passed.iter().copied().collect() }
    }

    fn enter(&mut self, way: &mut PartyWay, set: u32, bundles: impl Iterator<Item = u32>) {
        let next = way.sets.len() as u32 + 1;
        self.reached = *way.sets.entry(set).or_insert(next);
        for b in bundles {
            way.bundles.entry(b).or_insert(self.reached);
            self.been.insert(b);
        }
        // Its first report: what the party entered before this set lies behind it, though it was never there itself.
        if self.at.is_none() {
            self.been.extend(way.bundles.iter().filter(|(_, n)| **n <= self.reached).map(|(b, _)| *b));
        }
        self.at = Some(set);
    }

    /// The bundles it has been in that the party first entered no later than the set it is in now: back in an earlier
    /// set, what came after it is ahead of the player again.
    fn passed<'a>(&'a self, way: &'a PartyWay) -> impl Iterator<Item = u32> + 'a {
        self.been.iter().copied().filter(|b| way.bundles.get(b).is_some_and(|n| *n <= self.reached))
    }
}

/// What the scripts hear of a zone (PROTOCOL.md `capturable`). `owner` -1: the report does not say whose it is.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct CaptureSense {
    pub locked: bool,
    pub lock_stamp: u32,
    pub owner: i32,
    pub progress_tenths: u32,
    pub reset_stamp: u32,
}

/// A bridge that runs one public instance's ambient bundles: where its row changes go, and the
/// bundles the scripts run for.
#[derive(Debug, Clone)]
struct AmbientRun {
    /// The key the rows are routed under in [`public_row_links`] (see [`ambient_route_key`]).
    route: u64,
    /// This bridge's claim on that key.
    owner: usize,
    /// The region's bundle set: the sidecar's `active_bundles`.
    bundles: Vec<u32>,
    region: String,
    /// The public event of its scripts (the area's one player objective): the stage its objective is at, how it ended, and the
    /// messages about it that are ready, each with the player it is for.
    event_stage: u64,
    /// The object its objective counts, and how often the scripts reset each zone.
    event_counts: Option<ItemRef>,
    zone_resets: HashMap<(u32, i16), u32>,
    event_over: Option<Option<EventResult>>,
    /// The bundle of the event that is announced or on: what is the event's own is in it, and the patrol's is in others.
    event_bundle: Option<u32>,
    /// The enemy the running event is about, if its marker hangs on one; and whether he, or another named enemy of the event's, was
    /// hurt since.
    event_target: Option<(u32, i16)>,
    event_hurt: bool,
    /// The objective of the event that came last, and what its squads lost: the generation each is on, and how many since that began.
    event_objective: Option<(u32, i16)>,
    event_losses: HashMap<(u32, i16), (u32, i32)>,
    /// How many Vex gave themselves up, and the latest of them: when, and the members whose games said so.
    event_sacrifices: i32,
    event_latest: Vec<(Instant, Vec<Vec<u8>>)>,
    /// When its events begin, and which.
    event_calls: crate::event_times::EventCalls,
    event_out: VecDeque<([u8; 8], Vec<u8>)>,
    /// The members who used an object of an arena ([`crate::public_events::ARENAS`]), each as his last use said.
    users: Vec<AreaUser>,
    /// Those of them who called a fight since the last look: they take part from then on.
    callers: Vec<CharacterRef>,
    /// The fight that was just won, and who had called it.
    prize: Option<(String, Option<[u8; 8]>)>,
    /// How many take part, as the scripts were last told.
    engaged_told: usize,
}

/// A member of a public area's instance the scripts can speak of: his own report names him, and holds the record a line about
/// him needs.
#[derive(Debug, Clone)]
pub struct AreaUser {
    pub who: CharacterRef,
    pub key: [u8; 8],
    pub record: crate::state::PlayerRecord,
    /// His row in the area's list, for a filter that names him.
    pub bundle: Option<RowKey>,
}

/// The incident with which a member's game says that a Vex gave himself up at a conflux (seen in the game: once for each, as he is done
/// and before he is gone).
const SACRIFICE: &str = "vex_block_sacrifice";
/// Open value (ours): two members who say it so close together mean the same Vex.
const SAME_SACRIFICE: Duration = Duration::from_secs(1);

/// The [`public_row_links`] key a public instance's ambient rows go under: the instance's host
/// id, set apart from a mission host's own id (a mission bridge may route under the same number).
pub fn ambient_route_key(public_host: u64) -> u64 {
    public_host ^ 0xA3B1_E000_0000_0000
}

/// The same for the instance's chests and material nodes (`crate::world_loot`), which no script has.
pub fn loot_route_key(public_host: u64) -> u64 {
    public_host ^ 0xA3B2_E000_0000_0000
}

/// The sentinel activity index of an ambient world's run (no table activity has it).
const AMBIENT_INDEX: u16 = u16::MAX;

static AMBIENT_OWNERS: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(1);

impl std::fmt::Debug for ScriptBridge {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("ScriptBridge")
            .field("activity", &self.run.as_ref().map(|r| r.activity.activity.as_str()))
            .field("frames_sent", &self.frames_sent)
            .finish_non_exhaustive()
    }
}

/// The player key a connection reports with (see [`crate::row_encoders::player_key_of_identity`]).
fn player_key_bytes(c: &CharacterRef) -> Option<[u8; 8]> {
    crate::row_encoders::player_key_of_identity(&c.identity)
}

/// See [`ScriptBridge::present`].
fn present_of<'a>(players: &'a [CharacterRef], left: &'a std::collections::BTreeSet<[u8; 8]>) -> impl Iterator<Item = &'a CharacterRef> {
    players.iter().filter(move |p| !player_key_bytes(p).is_some_and(|k| left.contains(&k)))
}

/// A player's key for the sidecar: the first eight bytes of its identity, in hex.
pub fn player_key(c: &CharacterRef) -> String {
    c.identity.iter().take(8).map(|b| format!("{b:02x}")).collect()
}

/// A squad sense observation beyond the live count: B `+0x19` (state from the squad record's
/// `+0x25C` flags: bit 2 → 3, else bit 3 → 2, else bit 1 → 1, else 0) and `+0x1A` (its bit 0),
/// reported only when the decoder saw those bytes change. Static data flow, notes/ps4-sensor-sense.md;
/// what the states mean in play is not established.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SquadSense {
    pub group: u32,
    pub index: i16,
    pub state: u8,
    pub flag: bool,
}

/// The [`SquadSense`]s a decoded udt 6 frame changed.
pub fn squad_sense(frame: &d1_oracle::sensor_sense::SenseFrame) -> Vec<SquadSense> {
    frame
        .entries
        .iter()
        .filter(|e| e.tag == crate::sense::SQUAD_B_TAG && e.name.kind == 1 && e.name.index >= 0)
        .filter(|e| e.changed_offsets.iter().any(|o| (0x19..=0x1A).contains(o)))
        .filter_map(|e| {
            Some(SquadSense {
                group: e.name.group,
                index: e.name.index,
                state: *e.image.get(0x19)?,
                flag: e.image.get(0x1A)? & 1 == 1,
            })
        })
        .collect()
}

/// `D1_AH_SCRIPTS_OBJECT_STATES` (only `1` is on): an object's own report (udt 6 kind 4) goes to the scripts: whether it
/// stands, and who carries it.
pub fn object_states_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_OBJECT_STATES").is_ok_and(|v| v.trim() == "1")
}

/// What the client reported of the rows the scripts placed, in one run.
#[derive(Default)]
struct RowReports {
    tallies: HashMap<RowKey, crate::sense::SquadTally>,
    /// The messages last sent for a squad and the generation they were of: an update that changes none of them sends none.
    squads: HashMap<RowKey, (u32, Vec<HostMsg>)>,
    hop_ons: HashMap<RowKey, bool>,
    ghost_links: HashMap<RowKey, (bool, i32)>,
    /// The incarnation an object was last reported standing with.
    standing: HashMap<RowKey, u32>,
    held: HashMap<RowKey, (u32, Option<[u8; 8]>)>,
    /// What a device last said: its counter, and the end it stands at (none on its way).
    devices: HashMap<RowKey, (i32, Option<bool>)>,
    /// What a safe zone or a player monitor last said: the objects inside, or 1 for everybody.
    zones: HashMap<RowKey, i32>,
    /// A named member's incarnation and health as last read. Stays when a phase is started over (`forget`): the decoder keeps
    /// the old image too, and the next incarnation is told from the old one by this.
    health: HashMap<RowKey, Option<(i32, f32)>>,
    /// The same of its second health.
    shields: HashMap<RowKey, Option<(i32, f32)>>,
    /// The events a named member's unit last reported (`HostMsg::ActorEvents`).
    events: HashMap<RowKey, ([i32; 4], u8)>,
    /// What the log last said of a named member (incarnation, cookie, atom, failed) and of its drop.
    member_said: HashMap<RowKey, (i32, i32, i32, bool)>,
    drop_said: HashMap<RowKey, (i32, bool)>,
}

impl RowReports {
    fn forget(&mut self, key: &RowKey) {
        self.tallies.remove(key);
        self.squads.remove(key);
        self.hop_ons.remove(key);
        self.ghost_links.remove(key);
        self.standing.remove(key);
        self.held.remove(key);
        self.zones.remove(key);
    }
}

/// What a squad's tally says to the scripts, given the row as it last went out. Nothing while the client is still on
/// another generation. A squad the script killed has lost everything it was asked for.
fn squad_messages(bundle: u32, tally: &crate::sense::SquadTally, wire: Option<&crate::row_encoders::SquadWire>) -> Vec<HostMsg> {
    let Some(wire) = wire.filter(|w| w.generation == tally.generation) else { return Vec::new() };
    let type_index = tally.index;
    let mut out = vec![
        HostMsg::SquadAtArea { bundle, type_index, count: tally.at_area.max(0) },
        HostMsg::SquadEngaged { bundle, type_index, engaged: tally.engaged },
    ];
    if tally.drop.0 > 0 {
        out.push(HostMsg::SquadDropAck { bundle, type_index, drop_id: tally.drop.0, in_progress: tally.drop.1 });
    }
    // Named members are not cells: a squad of them alone keeps the count it reports itself.
    if wire.cells.iter().any(|n| *n > 0) {
        let lost = |i: usize, asked: i64| match wire.empty {
            true => asked,
            false => i64::from(tally.lost.get(i).copied().unwrap_or(0)).clamp(0, asked),
        };
        let mut cells: Vec<i64> = wire.cells.iter().enumerate().map(|(i, n)| lost(i, *n)).collect();
        let standing: i64 = wire.cells.iter().zip(&cells).map(|(asked, lost)| asked - lost).sum();
        if !wire.empty {
            // The scripts count everybody who fell, those before the area was entered again too.
            cells.iter_mut().zip(&wire.fallen).for_each(|(n, down)| *n += down);
        }
        out.push(HostMsg::SquadTally { bundle, type_index, tally: cells.iter().map(|n| *n as i32).collect() });
        out.push(HostMsg::SquadAlive { bundle, type_index, count: standing as i32 });
    }
    out
}

/// One udt 6 entry for a player row (kind `0xC`): its name and the decoder's image of its B body.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct PlayerRowSense {
    pub group: u32,
    pub index: i16,
    pub image: Vec<u8>,
}

/// The kind-`0xC` (player row) entries of a decoded udt 6 frame. The frame's initial flag is not
/// part of an entry and is not kept.
pub fn player_row_senses(frame: &d1_oracle::sensor_sense::SenseFrame) -> Vec<PlayerRowSense> {
    frame
        .entries
        .iter()
        .filter(|e| e.name.kind == crate::row_encoders::KIND_PLAYER_BUNDLE && e.name.index >= 0)
        .map(|e| PlayerRowSense { group: e.name.group, index: e.name.index, image: e.image.clone() })
        .collect()
}

/// What one frame was, to a [`PlayerRowTracker`].
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RowSense {
    /// No entry of the client's player row in the frame (or it was already ready).
    None,
    /// The first sense of the row.
    First,
    /// A later sense whose row image equals the first's.
    Same,
    /// The first later sense whose row image differs from the first's: the client has loaded.
    Changed,
}

/// Follows one client's player row across its udt 6 senses (`D1_AH_SCRIPTS_READY_ON_SENSE`). The
/// row is the first kind-`0xC` entry seen (in `group`, when one is given); the senses after it are
/// compared by the decoder's image of that entry (the whole row body; the frame's initial flag is
/// not in it), and the first difference is the "changed" sense.
#[derive(Debug, Default)]
pub struct PlayerRowTracker {
    first: Option<PlayerRowSense>,
    changed: bool,
}

impl PlayerRowTracker {
    pub fn observe(&mut self, rows: &[PlayerRowSense], group: Option<u32>) -> RowSense {
        if self.changed {
            return RowSense::None;
        }
        let mut rows = rows.iter().filter(|r| group.is_none_or(|g| r.group == g));
        match &self.first {
            None => match rows.next() {
                Some(r) => {
                    self.first = Some(r.clone());
                    RowSense::First
                }
                None => RowSense::None,
            },
            Some(first) => match rows.find(|r| r.group == first.group && r.index == first.index) {
                Some(r) if r.image != first.image => {
                    self.changed = true;
                    RowSense::Changed
                }
                Some(_) => RowSense::Same,
                None => RowSense::None,
            },
        }
    }
}

impl ScriptBridge {
    /// A bridge whose sidecars are `config.sidecar` processes.
    pub fn new(config: Arc<ScriptConfig>) -> Self {
        let launch = Self::process_launcher(&config);
        Self::with_launcher(config, launch)
    }

    /// [`Self::new`] for a public instance's ambient run ([`Self::start_ambient_world`]): no
    /// interaction, ready, incident or sense link under the instance's host id, no status file, no
    /// hard wipe, scoreboard or interactable placements. Only the rows it routes leave it.
    pub fn new_ambient(config: Arc<ScriptConfig>) -> Self {
        let launch = Self::process_launcher(&config);
        Self::ambient_with_launcher(config, launch)
    }

    fn process_launcher(config: &Arc<ScriptConfig>) -> Launcher {
        let config = config.clone();
        let assist_env = config.assist.as_ref().map(AssistKnob::sidecar_env);
        Box::new(move |a: &ScriptedActivity| {
            let (command, own) = config.sidecar_for(a);
            let mut env = vec![("D1_SCRIPT_ACTIVITY".to_string(), a.activity.clone()), ("D1_SCRIPT_ACTIVITY_INDEX".to_string(), a.index.to_string())];
            env.extend(own);
            // LAB ONLY: the assist knob, only when it is set.
            env.extend(assist_env.clone().unwrap_or_default());
            let rows = std::env::var("D1_AH_SCRIPTS_ROWS_ACTIVITIES").ok();
            if !crate::row_encoders::rows_everywhere_knob() {
                env.extend(crate::row_encoders::rows_sidecar_env(rows.as_deref(), u32::from(a.index)));
            }
            // Internal: kill() and remove() count in every activity (named_members.mjs), where the knob itself is blanked too.
            if std::env::var("D1_AH_SCRIPTS_SQUAD_GENERATION").is_ok_and(|v| v.trim() == "1") {
                env.push(("D1_AH_SCRIPTS_SQUAD_LEAVES".to_string(), "1".to_string()));
            }
            if let Some(p) = &a.bundles_path {
                env.push(("D1_SCRIPT_BUNDLES".to_string(), p.clone()));
            }
            ProcessLink::spawn(command, &env).map(|l| Box::new(l) as Box<dyn SidecarLink>)
        })
    }

    pub fn with_launcher(config: Arc<ScriptConfig>, launch: Launcher) -> Self {
        Self::build(config, launch, false)
    }

    /// [`Self::new_ambient`] with the sidecar launcher given.
    pub fn ambient_with_launcher(config: Arc<ScriptConfig>, launch: Launcher) -> Self {
        Self::build(config, launch, true)
    }

    fn build(config: Arc<ScriptConfig>, launch: Launcher, ambient: bool) -> Self {
        let mut rows = RowTable::new(config.gen);
        rows.set_send_unlisted(config.send_unlisted);
        rows.set_delta_init(config.delta_init);
        let mut encoders = RowEncoders::new();
        encoders.set_scoreboard_columns(config.scoreboard_columns.clone());
        encoders.set_carriers(crate::row_encoders::carriers_knob());
        if ambient {
            encoders.set_public_uses(encoders.interactable());
            encoders.set_interactable(false);
            encoders.set_public_area(true);
        }
        let on = |knob: bool| knob && !ambient;
        Self {
            rewards: config.rewards.clone(),
            paid_after: None,
            goes_on: if ambient { None } else { crate::goes_on::folder() },
            journal: None,
            going_on: None,
            places: HashMap::new(),
            config,
            start_phase: start_phase_table(),
            launch,
            unready: None,
            rows,
            encoders,
            codec: None,
            in_flight: None,
            alone: true,
            copies_wanted: VecDeque::new(),
            copy_in_flight: None,
            frame_member: None,
            grants_wanted: VecDeque::new(),
            fresh_wanted: Default::default(),
            fallen_first: false,
            shared_lists: 0,
            codec_retry: None,
            run: None,
            players: Vec::new(),
            incidents_out: VecDeque::new(),
            bodies_pending: VecDeque::new(),
            sandbox_scale: 1.0,
            sandbox_track: sandbox_knob(),
            sandbox_placed: HashMap::new(),
            region_out: None,
            served_start: None,
            remapped_launch: None,
            launched_playlist: None,
            world_bubbles: None,
            host_id: 0,
            interaction_link: None,
            party_told: None,
            patrol_kills: VecDeque::new(),
            trigger_told: HashMap::new(),
            patrol_deeds: VecDeque::new(),
            orb_reports: VecDeque::new(),
            pickups: VecDeque::new(),
            routed_consoles: Default::default(),
            ready_on_sense: on(ready_on_sense_knob()),
            start_on_sense: on(start_on_sense_knob()),
            ready_link: None,
            public_incidents: on(public_incidents_knob()),
            relist_private_slices: relist_private_slices_knob(),
            own_rules: crate::state::own_rules(),
            skip_stop: skip_stop_knob(),
            incident_link: None,
            reporter: None,
            public_sense: on(public_sense_knob()),
            sense_link: None,
            object_states: object_states_knob(),
            object_alive: object_states_knob(),
            rows_wanted: (object_states_knob(), on(hard_wipe_knob())),
            frames_sent: 0,
            hard_wipe: on(hard_wipe_knob()),
            wipe_by_scripts: hard_wipe_by_scripts_knob(),
            wipe: None,
            wipe_tries: 0,
            wipe_first: 0,
            wipe_back: false,
            wipe_joined: false,
            restart_arrivals: Default::default(),
            client_restarts: HashMap::new(),
            restart_arrived_at: 0,
            restart_party: Default::default(),
            phase_placed: Default::default(),
            restart: None,
            wipe_armed: false,
            wipe_dead: 0,
            public_regions: Vec::new(),
            spawn_transitions: false,
            entrances: HashMap::new(),
            in_public: Default::default(),
            dead_players: Default::default(),
            left_players: Default::default(),
            left_at: HashMap::new(),
            wipe_pin: None,
            wipe_light: None,
            incident_counter: None,
            guests: Vec::new(),
            player_records: HashMap::new(),
            encounters: 0,
            pair_phase: None,
            wipe_row_warned: false,
            index_overflow_logged: false,
            framework_events: Vec::new(),
            chests: crate::activity_driver::chest_incidents(),
            scoreboard: on(scoreboard_knob()),
            granted: crate::checkpoints::granted_file_from_env(),
            status: if ambient { None } else { crate::status_file::StatusFile::from_env(Instant::now()) },
            ambient: None,
            beside_ambient: (!ambient && crate::state::public_ambient()).then(|| {
                std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs() as u32 & 0x3FFF_FFFF)
            }),
            mission_zone: None,
        }
    }

    /// `D1_AH_PUBLIC_AMBIENT`: run the ambient scripts of a public instance's region. `world` is the
    /// ambient world (the sidecar's `activity`; its content export is `D1_BUNDLES_DIR/<world>.json`,
    /// the stub path of a world no script starts), `rows` the instance's list (the rows the scripts'
    /// changes may update), `bundles` the region's bundle set, and `public_host` the instance's host
    /// id: every row change the scripts make is routed to the public instances registered under
    /// [`ambient_route_key`]`(public_host)`, which serve it in their own udt 5 deltas. The bridge's own
    /// frames are not the instance's and are to be dropped by the caller. Needs [`Self::sensor_due`]
    /// polled to run.
    pub fn start_ambient_world(
        &mut self,
        world: &str,
        rows: Vec<(RowKey, Row)>,
        bundles: &[u32],
        public_host: u64,
        region: &str,
        now: Instant,
    ) {
        let group = crate::incident_catalog::fnv1(world);
        let activity = ScriptedActivity {
            index: AMBIENT_INDEX,
            activity: world.to_string(),
            hash: 0,
            group,
            rows,
            // Never in a public list: the run's own lifetime record stays in this bridge.
            lifetime: RowKey { group, kind: crate::row_encoders::KIND_LIFETIME, index: 0 },
            lifetime_state: 0,
            listed_phase: None,
            team: -1,
            authority: None,
            bundles_path: None,
            bundle_groups: HashMap::new(),
            regions: HashMap::new(),
            end: EndKind::Gameplay,
            hashes: None,
            world: world.to_string(),
            start: None,
            next: None,
            slice_groups: HashMap::new(),
            slice_rows: Arc::new(HashMap::new()),
            phase_slices: HashMap::new(),
            bubble_slices: HashMap::new(),
            public_twins: HashMap::new(),
            values: HashMap::new(),
            mission_list: None,
        };
        self.host_id = public_host;
        let route = ambient_route_key(public_host);
        let owner = AMBIENT_OWNERS.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
        if let Some(old) = self.ambient.take() {
            public_row_links().forget_if(old.route, old.owner);
        }
        self.ambient = Some(AmbientRun {
            route,
            owner,
            bundles: bundles.to_vec(),
            region: region.to_string(),
            event_stage: 0,
            event_counts: None,
            zone_resets: HashMap::new(),
            event_over: None,
            event_bundle: None,
            event_target: None,
            event_hurt: false,
            event_objective: None,
            event_losses: HashMap::new(),
            event_sacrifices: 0,
            event_latest: Vec::new(),
            event_calls: crate::event_times::EventCalls::new(bundles, crate::event_times::Lab::from_env()),
            event_out: VecDeque::new(),
            users: Vec::new(),
            callers: Vec::new(),
            prize: None,
            engaged_told: 0,
        });
        self.begin_run(activity, AMBIENT_INDEX, now);
        if let Some(run) = self.run.as_mut() {
            // No client answers this list, and nothing is rewarded: the scripts start after the cushion.
            run.sensed_at = Some(now);
            run.rewarded = true;
        }
        tracing::info!(
            "⭐ public instance {public_host:#018x}: ambient scripts of {world} ({region}) start: {} bundles, rows routed under {route:#018x} (D1_AH_PUBLIC_AMBIENT)",
            bundles.len()
        );
    }

    /// The tick of the ambient run's clock at `now`: the times in its rows count on it.
    pub fn ambient_tick(&mut self, now: Instant) -> u32 {
        self.rows.tick(now)
    }

    /// What a member's game says the area's squads have lost, for the scripts of the event that is on: whoever is gone from a squad
    /// of its own. The games of all members are asked, and the one that says the most is believed.
    pub fn on_event_losses(&mut self, tallies: &[crate::sense::SquadTally]) {
        let Some(a) = self.ambient.as_mut() else { return };
        let mut news = Vec::new();
        // One without an objective (a band of Pikes, the Taken) never says that it is on, so its squads are counted all the time.
        for t in tallies.iter().filter(|t| a.event_bundle == Some(t.group) || a.event_calls.is_its_own(t.group)) {
            let key = RowKey { group: t.group, kind: crate::row_encoders::KIND_SQUAD, index: t.index };
            if self.encoders.squad_wire(&key).is_some_and(|w| w.generation != t.generation) {
                continue;
            }
            let of = a.event_losses.entry((t.group, t.index)).or_default();
            if of.0 != t.generation {
                *of = (t.generation, 0);
            }
            let lost: i32 = t.lost.iter().map(|n| (*n).max(0)).sum();
            if lost > of.1 {
                tracing::info!("⭐ public event ({}): squad {key} lost {} ({lost} in all)", a.region, lost - of.1);
                of.1 = lost;
                news.push((t.group, t.index, lost));
            }
        }
        let Some(run) = self.run.as_ref() else { return };
        let news: Vec<_> = news.into_iter().map(|(group, type_index, count)| HostMsg::SquadLost { bundle: run.activity.bundle_of(group), type_index, count }).collect();
        for m in news {
            self.send(m);
        }
    }

    /// `member`'s game says that a Vex gave himself up, while the event is on.
    // shortcut: the report names nobody, so what two members say within SAME_SACRIFICE is taken for the same Vex, once each. Whether
    // every member's game says it, or only one's, has not been seen: look at a log of two players before it is on for Our servers.
    pub fn on_event_sacrifice(&mut self, member: &[u8], now: Instant) {
        let Some(a) = self.ambient.as_mut().filter(|a| a.event_stage == 2) else { return };
        let Some((bundle, type_index)) = a.event_objective else { return };
        a.event_latest.retain(|(at, _)| now.saturating_duration_since(*at) <= SAME_SACRIFICE);
        if let Some((_, said)) = a.event_latest.iter_mut().find(|(_, said)| !said.iter().any(|m| m == member)) {
            said.push(member.to_vec());
            return;
        }
        a.event_latest.push((now, vec![member.to_vec()]));
        a.event_sacrifices += 1;
        let count = a.event_sacrifices;
        tracing::info!("⭐ public event ({}): a Vex gave himself up ({count} in this instance so far)", a.region);
        self.send(HostMsg::EventIncident { bundle, type_index, name_hash: crate::incident_catalog::fnv1(SACRIFICE), count });
    }

    /// The scripts changed their event's objective: `0` nothing, `1` incoming, `2` on, `3` done, `4` failed.
    fn note_event(&mut self, objective: (u32, i16), state: &serde_json::Value) {
        let Some(a) = self.ambient.as_mut() else { return };
        let stage = state.get("state").and_then(serde_json::Value::as_u64).unwrap_or(0);
        let was = std::mem::replace(&mut a.event_stage, stage);
        a.event_counts = state.get("progressItem").and_then(|r| serde_json::from_value(r.clone()).ok());
        a.event_bundle = (stage != 0).then_some(objective.0);
        a.event_objective = Some(objective);
        if stage < 2 {
            (a.event_target, a.event_hurt, a.engaged_told) = (None, false, 0);
        } else if let Some(on) = state.pointer("/navPoints/0/ref").and_then(|r| serde_json::from_value::<ItemRef>(r.clone()).ok()) {
            a.event_target = (on.type_id == crate::row_encoders::KIND_ACTOR).then_some((on.bundle, on.type_index));
        }
        if stage == was || !matches!(was, 1 | 2) || matches!(stage, 1 | 2) {
            return;
        }
        let tier = match state.get("tier").and_then(serde_json::Value::as_u64) {
            Some(1) => Some(EventTier::Bronze),
            Some(2) => Some(EventTier::Silver),
            Some(3) => Some(EventTier::Gold),
            _ => None,
        };
        let result = match stage {
            3 => tier.map(EventResult::Completed),
            4 => Some(EventResult::Failed),
            _ => None,
        };
        tracing::info!("⭐ public event ({}): over, {}", a.region, result.map_or(if stage == 3 { "won" } else { "nobody came" }.to_string(), |r| format!("{r:?}")));
        a.event_over = Some(result);
        a.event_calls.over(Instant::now());
    }

    /// Has the area's scripts begin the public event that is due, if one is (`unix`: the wall's clock, seconds since 1970).
    pub fn begin_event(&mut self, now: Instant, unix: u64) {
        if self.ambient_started() != Some(true) {
            return;
        }
        let Some(a) = self.ambient.as_mut() else { return };
        let Some(slot) = a.event_calls.due(now, unix) else { return };
        tracing::info!("⭐ public event ({}): {} begins, {}", a.region, slot.kind, slot.event);
        self.send(HostMsg::PublicEvent { name: slot.event });
    }

    /// The running event ended since the last call: how, or `None` in it when nobody came.
    pub fn take_event_over(&mut self) -> Option<Option<EventResult>> {
        self.ambient.as_mut()?.event_over.take()
    }

    /// The running event's fight is on (its objective is shown as active).
    pub fn event_is_on(&self) -> bool {
        self.ambient.as_ref().is_some_and(|a| a.event_stage == 2)
    }

    /// The event is announced or its fight is on: what a member does now can make him take part.
    pub fn event_is_announced(&self) -> bool {
        self.ambient.as_ref().is_some_and(|a| matches!(a.event_stage, 1 | 2))
    }

    /// The running event's objective is over and still shown.
    pub fn event_is_over(&self) -> bool {
        self.ambient.as_ref().is_some_and(|a| a.event_stage > 2)
    }

    /// Something of the bundle `group` is the announced or running event's own.
    pub fn is_the_events(&self, group: u32) -> bool {
        self.ambient.as_ref().is_some_and(|a| a.event_bundle == Some(group))
    }

    /// The event that is on has a named enemy (its target, the Walker), and he was hurt.
    pub fn event_enemy_is_hurt(&self) -> bool {
        self.event_is_on() && self.ambient.as_ref().is_some_and(|a| a.event_hurt)
    }

    /// A member's game says he went through player trigger `row`: for the area's scripts, if it is one of theirs.
    pub fn on_event_trigger(&mut self, row: (u32, u8, u16)) -> bool {
        let ours = self.ambient.as_ref().is_some_and(|a| row.1 == crate::row_encoders::KIND_PLAYER_TRIGGER && a.bundles.contains(&row.0));
        let Some(bundle) = self.run.as_ref().filter(|_| ours).map(|r| r.activity.bundle_of(row.0)) else { return false };
        self.send(HostMsg::Trigger { bundle, type_index: row.2 as i16, key: None });
        true
    }

    /// A member's game says he used the object with this identifier while the event is on: for the area's scripts (the Ghost
    /// deployed at a Warsat). They know which of their objects it is, if any.
    pub fn on_event_use(&mut self, identifier: u32) {
        if self.event_is_on() {
            tracing::info!("⭐ public event: a player used object {identifier:#010x}");
            self.send(HostMsg::Interaction { names: vec![identifier], key: None, at: None, class: None });
        }
    }

    /// A player's game says a zone was captured (it names none): the one a mission's scripts opened last. The scripts hear it
    /// once until they touch the zone again.
    fn zone_captured(&mut self) {
        let Some(((bundle, type_index), reset_stamp)) = self.mission_zone.take() else { return };
        tracing::info!("⭐ script bridge: zone {bundle:#010x}/0x4/{type_index} is captured → scripts");
        let sense = CaptureSense { locked: false, lock_stamp: 0, owner: -1, progress_tenths: 10, reset_stamp };
        self.send(HostMsg::Capturable { bundle, type_index, sense });
    }

    /// The area has a fight that a player calls with an item.
    pub fn is_arena(&self) -> bool {
        self.ambient.as_ref().is_some_and(|a| a.bundles.iter().any(|b| crate::public_events::ARENAS.contains(b)))
    }

    /// A member of an arena's area used an object, as his own game says: for the scripts, with who he is.
    pub fn on_arena_use(&mut self, user: AreaUser, identifier: Option<u32>, at: Option<[f32; 3]>) {
        let key = Some(player_key(&user.who));
        let Some(a) = self.ambient.as_mut() else { return };
        tracing::info!("⭐ public area ({}): {key:?} used object {:#010x} at {at:?} → scripts", a.region, identifier.unwrap_or(0));
        a.users.retain(|u| u.key != user.key);
        a.users.push(user);
        self.send(HostMsg::Interaction { names: identifier.into_iter().collect(), key, at, class: None });
    }

    /// The user of an arena's object the sidecar knows by `label`.
    fn area_user(&self, label: &str) -> Option<&AreaUser> {
        self.ambient.as_ref()?.users.iter().find(|u| player_key(&u.who) == label)
    }

    /// The scripts take the item somebody presented.
    fn item_presented(&mut self, item: u32, label: &str) {
        let Some(who) = self.area_user(label).map(|u| u.who.clone()) else {
            tracing::warn!("script bridge: {label} presented {item}, but used nothing here; not spent");
            return;
        };
        tracing::info!("⭐ script bridge: {label} presented item {item}: it is spent");
        if let Ok(mut rewards) = self.rewards.lock() {
            if let Err(e) = rewards.item_presented(&who, item) {
                tracing::warn!("item {item} of {who:?} not spent: {e}");
            }
        }
    }

    /// Who called a fight since the last look.
    pub fn take_callers(&mut self) -> Vec<CharacterRef> {
        self.ambient.as_mut().map(|a| std::mem::take(&mut a.callers)).unwrap_or_default()
    }

    /// The fight that was won since the last look, and who had called it.
    pub fn take_prize(&mut self) -> Option<(String, Option<[u8; 8]>)> {
        self.ambient.as_mut()?.prize.take()
    }

    /// `member` took part in the fight that was won: his pay.
    pub fn arena_won(&mut self, member: &CharacterRef, prize: &str, caller: bool) {
        if let Ok(mut rewards) = self.rewards.lock() {
            if let Err(e) = rewards.arena(member, prize, caller) {
                tracing::warn!("{prize} for {member:?}: {e}");
            }
        }
    }

    /// `players` take part in the fight: the scripts of an arena show it.
    pub fn tell_engaged(&mut self, players: usize) {
        if !self.event_is_on() || !self.is_arena() {
            return;
        }
        let Some(a) = self.ambient.as_mut().filter(|a| a.engaged_told != players) else { return };
        a.engaged_told = players;
        let Some((bundle, type_index)) = a.event_objective else { return };
        let name_hash = crate::incident_catalog::fnv1(crate::public_events::ENGAGED);
        self.send(HostMsg::EventIncident { bundle, type_index, name_hash, count: players as i32 });
    }

    /// A member's game says a zone was captured: that of the event that is on. The report itself names none.
    // shortcut: the first member's word ends the event for all of them, as won, whoever else is in the instance; and what the
    // scripts count for silver and bronze is the members' monitor counts added up (`the_ambient_run_hears_the_members_monitor_counts_summed`),
    // so if each game counts everybody it sees, two players count as four. Only one player was ever seen here: when two were, take the
    // most any one of them reports if they do, and see that the word comes from all of them, before it is on for Our servers.
    pub fn on_event_capture(&mut self) {
        let Some(a) = self.ambient.as_ref().filter(|a| a.event_stage == 2) else { return };
        let Some(zone) = a.event_counts.as_ref().filter(|z| z.type_id == crate::row_encoders::KIND_OBJECT) else { return };
        let (bundle, type_index) = (zone.bundle, zone.type_index);
        let reset_stamp = a.zone_resets.get(&(bundle, type_index)).copied().unwrap_or(0);
        tracing::info!("⭐ public event ({}): captured", a.region);
        self.send(HostMsg::Capturable {
            bundle,
            type_index,
            sense: CaptureSense { locked: false, lock_stamp: 0, owner: -1, progress_tenths: 10, reset_stamp },
        });
    }

    /// Tell `player` of the event with `incidents`, one message with one body about him, as the live host did.
    pub fn say_event(&mut self, player: [u8; 8], incidents: &'static [u32]) {
        if self.ambient.is_none() || incidents.is_empty() {
            return;
        }
        let word = self.incident_counter.unwrap_or((self.host_id & 0xFFFF) as u32);
        self.incident_counter = Some(word.wrapping_add(1));
        self.bodies_pending.push_back((incidents, Some(player)));
        let image = crate::completion::event_body(word, self.host_id, u64::from_le_bytes(player));
        let codec = self.codec.get_or_insert_with(|| (self.config.codec)());
        codec.submit(CodecJob::Object { tag: crate::completion::EVENT_BODY_TAG, image });
    }

    /// The event ended at `tier` for `member`: his message and his pay.
    pub fn event_done(&mut self, member: &CharacterRef, tier: EventTier, material: Option<u32>) {
        if let Some(player) = player_key_bytes(member) {
            self.say_event(player, crate::public_events::completion_incidents(EventResult::Completed(tier)));
        }
        if let Ok(mut rewards) = self.rewards.lock() {
            if let Err(e) = rewards.public_event(member, tier, material) {
                tracing::warn!("public event for {member:?}: {e}");
            }
        }
    }

    /// A message about the event that is ready, and the player it is for.
    pub fn take_event_message(&mut self) -> Option<([u8; 8], Vec<u8>)> {
        self.ambient.as_mut()?.event_out.pop_front()
    }

    /// Whether the ambient run is still worth polling: it was started, its scripts were not found
    /// absent, and it has not halted.
    pub fn ambient_alive(&self) -> bool {
        self.ambient.is_some() && self.run.as_ref().is_some_and(|r| r.halted.is_none())
    }

    /// The ambient run's state, for the instance's log and tests: `None` when this bridge runs none.
    pub fn ambient_started(&self) -> Option<bool> {
        self.ambient.as_ref()?;
        Some(self.run.as_ref().is_some_and(|r| r.started && r.halted.is_none()))
    }

    /// Tests: the area has the Court of Oryx's bundle too.
    #[cfg(test)]
    pub fn make_arena(&mut self) {
        self.ambient.as_mut().expect("an area's run").bundles.extend(crate::public_events::ARENAS);
    }

    /// Tests: the rows a filter can name a player by, each with whose it is.
    #[cfg(test)]
    pub fn area_rows(&self) -> Vec<(String, u8, i16)> {
        self.bundles_by_label().into_iter().map(|(who, row)| (who, row.kind, row.index)).collect()
    }

    /// Tests: which events the area has, and when they come.
    #[cfg(test)]
    pub fn set_event_calls(&mut self, calls: crate::event_times::EventCalls) {
        self.ambient.as_mut().expect("an area's run").event_calls = calls;
    }

    /// Lab/tests: replaces the knob (`D1_AH_STATUS_FILE`); `None` turns the status file off.
    pub fn set_status_file(&mut self, path: Option<std::path::PathBuf>) {
        self.status = path.map(|p| crate::status_file::StatusFile::new(p, Instant::now()));
    }

    /// Lab/tests: replaces the knob (`D1_AH_SCRIPTS_OBJECT_STATES`).
    pub fn set_object_states(&mut self, on: bool) {
        self.object_states = on;
        self.object_alive = on;
        self.rows_wanted.0 = on;
    }

    /// Lab/tests: replaces the knob (`D1_AH_HARD_WIPE`).
    /// `D1_AH_SPAWN_TRANSITIONS`: a restart names the area's spawn point as a move does ([`crate::spawn_transitions`]).
    pub fn set_spawn_transitions(&mut self, on: bool) {
        self.spawn_transitions = on;
    }

    /// The served world's public slice sets: no hard wipe while a member is in one.
    pub fn set_public_regions(&mut self, regions: &[u32]) {
        self.public_regions = regions.to_vec();
    }

    pub fn set_hard_wipe(&mut self, on: bool) {
        self.hard_wipe = on;
        self.encoders.set_hard_wipe(on);
        self.rows_wanted.1 = on;
    }

    /// Lab/tests: replaces the knob (`D1_AH_SCRIPTS_SCOREBOARD`).
    pub fn set_scoreboard(&mut self, on: bool) {
        self.scoreboard = on;
    }

    /// Lab/tests: replaces the knob (`D1_AH_SCRIPTS_READY_ON_SENSE`).
    pub fn set_ready_on_sense(&mut self, on: bool) {
        self.ready_on_sense = on;
    }

    /// Lab/tests: replaces the knob (`D1_AH_SCRIPTS_START_ON_SENSE`).
    pub fn set_start_on_sense(&mut self, on: bool) {
        self.start_on_sense = on;
    }

    /// The clients' reports of their own players: each record takes the team its client reports
    /// ([`crate::row_encoders::bundle_team`]), and members who join later start with it.
    pub fn player_team_sensed(&mut self, rows: &[PlayerRowSense]) {
        use crate::row_encoders as re;
        let Some(run) = self.run.as_mut() else { return };
        let group = run.activity.players_group();
        for r in rows.iter().filter(|r| r.group == group) {
            let Some(team) = re::bundle_team(&r.image) else { continue };
            // Logged only: whether it is also set while an area loads has not been seen, so it starts no wipe.
            let waits = re::ghost_waits(&r.image);
            if waits != run.ghosts_wait.contains(&r.index) {
                if waits { run.ghosts_wait.insert(r.index) } else { run.ghosts_wait.remove(&r.index) };
                tracing::info!("script bridge: player row {}: {}", r.index, if waits { "no body, its Ghost waits" } else { "no Ghost waits any more" });
            }
            let key = RowKey { group: r.group, kind: re::KIND_PLAYER_BUNDLE, index: r.index };
            let Some(mut row) = self.rows.get(&key).cloned() else { continue };
            let Some((re::TAG_PLAYER_BUNDLE, image)) = row.a.as_mut() else { continue };
            if re::bundle_team(image).is_none_or(|t| t == team) {
                continue;
            }
            set_bundle_team(image, team);
            self.rows.set(key, row);
            run.activity.team = team;
            tracing::info!("⭐ script bridge: the client's player is on team {team}; its bundle {key} follows");
        }
    }

    /// `D1_AH_SCRIPTS_READY_ON_SENSE`: a decoded udt 6 frame from player `key`'s connection to
    /// this (mission) host. Its first sense of its own player row (kind `0xC` in
    /// [`ScriptedActivity::players_group`]) is noted (it starts the scripts only with `D1_AH_SCRIPTS_START_ON_SENSE`;
    /// otherwise the start cushion does); its second, whose row image differs from the first's,
    /// makes the player ready.
    pub fn player_row_sense(&mut self, key: &str, rows: &[PlayerRowSense], now: Instant) {
        if !self.ready_on_sense {
            return;
        }
        let Some(run) = self.run.as_mut() else { return };
        let group = run.activity.players_group();
        match run.row_trackers.entry(key.to_string()).or_default().observe(rows, Some(group)) {
            RowSense::First => {
                run.row_first_at.entry(key.to_string()).or_insert(now);
                if run.row_sense_at.is_none() {
                    run.row_sense_at = Some(now);
                    if self.start_on_sense {
                        tracing::info!("⭐ script bridge: the client's player-row sense #1 (scripts start; not ready)");
                    } else {
                        tracing::info!(
                            "⭐ script bridge: the client's player-row sense #1 (not ready; the start waits for the cushion, D1_AH_SCRIPTS_START_DELAY)"
                        );
                    }
                } else {
                    tracing::info!("script bridge: player {key}: the client's player-row sense #1");
                }
            }
            RowSense::Changed => self.player_ready(key, None),
            RowSense::Same | RowSense::None => {}
        }
    }

    /// Player `key` is ready (the second sense, here or on public instance `via`); the second
    /// report of a player is a no-op.
    fn player_ready(&mut self, key: &str, via: Option<u64>) {
        let Some(run) = self.run.as_mut() else { return };
        if run.ready_keys.iter().any(|k| k == key) {
            return;
        }
        run.ready_keys.push(key.to_string());
        let started = run.started && run.ready_by_sense;
        tracing::info!(
            "⭐ script bridge: the client's player-row sense #2 changed: ready (D1_AH_SCRIPTS_READY_ON_SENSE{})",
            via.map_or(String::new(), |v| format!(", via public instance {v:#x}"))
        );
        if started {
            self.send_players();
        }
    }

    /// The `players` message with each joined player's readiness.
    fn send_players(&mut self) {
        let Some(run) = self.run.as_ref() else { return };
        let players = self
            .players
            .iter()
            .enumerate()
            .filter(|(_, c)| !player_key_bytes(c).is_some_and(|k| self.left_players.contains(&k)))
            .map(|(slot, c)| {
                let key = player_key(c);
                let ready = run.resumed || if run.ready_by_sense { run.ready_keys.contains(&key) } else { run.sensed_at.is_some() };
                PlayerInfo { key, slot: slot as u32, ready }
            })
            .collect();
        self.send(HostMsg::Players { players });
    }

    /// Register this bridge for public instances' "player ready" and pass on what they delivered.
    fn link_ready(&mut self) {
        if !self.ready_on_sense || self.host_id == 0 {
            return;
        }
        if self.ready_link.as_ref().is_none_or(|(id, _)| *id != self.host_id) {
            let queue = ReadyQueue::default();
            if let Some((old, q)) = self.ready_link.take() {
                interaction_links().remove_ready_if_same(old, &q);
            }
            interaction_links().insert_ready(self.host_id, &queue);
            self.ready_link = Some((self.host_id, queue));
        }
        let ready: Vec<(String, u64)> = match self.ready_link.as_ref() {
            Some((_, q)) => q.lock().unwrap_or_else(|e| e.into_inner()).drain(..).collect(),
            None => return,
        };
        for (key, via) in ready {
            self.player_ready(&key, Some(via));
        }
    }

    /// The safety net: a player with no second sense [`UNREPORTED_DELAYS`] start delays after its first
    /// (or, with none of its own, after the first of any player) is ready anyway.
    fn ready_fallback(&mut self, now: Instant) {
        let delay = self.config.start_delay * UNREPORTED_DELAYS;
        let Some(run) = self.run.as_mut() else { return };
        let Some(any_at) = run.row_sense_at.filter(|_| run.started && run.ready_by_sense) else { return };
        let late: Vec<String> = self
            .players
            .iter()
            .map(player_key)
            .filter(|k| !run.ready_keys.contains(k))
            .filter(|k| {
                let base = run.row_first_at.get(k).copied().unwrap_or(any_at).max(run.started_at.unwrap_or(any_at));
                now >= base + delay
            })
            .collect();
        if late.is_empty() {
            return;
        }
        for k in late {
            tracing::warn!(
                "script bridge: no ready sense from the client after {:.0} s; ready by the stand-in timer (D1_AH_SCRIPTS_READY_ON_SENSE)",
                delay.as_secs_f64()
            );
            run.ready_keys.push(k);
        }
        self.send_players();
    }

    /// Lab/tests: replaces the knob (`D1_AH_SCRIPTS_SKIP_STOP`).
    pub fn set_skip_stop(&mut self, on: bool) {
        self.skip_stop = on;
    }

    /// Lab/tests: replaces the knob (`D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES`).
    pub fn set_relist_private_slices(&mut self, on: bool) {
        self.relist_private_slices = on;
    }

    /// Tests: the chests' incidents, without an installed framework.
    pub fn set_chests(&mut self, incidents: impl IntoIterator<Item = u32>) {
        self.chests = incidents.into_iter().collect();
    }

    /// Lab/tests: replaces the knob (`D1_AH_SCRIPTS_PUBLIC_INCIDENTS`).
    pub fn set_public_incidents(&mut self, on: bool) {
        self.public_incidents = on;
    }

    pub fn set_public_sense(&mut self, on: bool) {
        self.public_sense = on;
    }

    /// Lab/tests: replaces the knob (`D1_AH_SCRIPTS_INTERACTABLE`).
    pub fn set_interactable(&mut self, on: bool) {
        self.encoders.set_interactable(on);
    }

    /// The activity-framework events since the last call (stream O2): `phase` →
    /// `ScriptPhase(name)`, `all_dead` → `AllPlayersDead`, `activity_complete` →
    /// `ActivityCompleted`.
    pub fn take_framework_events(&mut self) -> Vec<crate::encounter_framework::Event> {
        std::mem::take(&mut self.framework_events)
    }

    /// Whether the activity now served is scripted (the bridge owns its udt 5 stream).
    pub fn scripted(&self) -> bool {
        self.run.is_some()
    }

    pub fn rows(&self) -> &RowTable {
        &self.rows
    }

    /// A host udt 18 struct image to send (the `activity_complete` envelope).
    pub fn take_incident(&mut self) -> Option<Vec<u8>> {
        self.incidents_out.pop_front()
    }

    /// A region the scripts' phase wants the client in (the host teleport).
    pub fn take_region_request(&mut self) -> Option<u32> {
        self.region_out.take()
    }

    /// The area (slice set) of the running phase, where somebody who joins now belongs.
    pub fn phase_region(&self) -> Option<u32> {
        let bubble = self.run.as_ref()?.mission_phase?.bubble;
        u32::try_from(bubble).ok().map(|b| b << 3)
    }

    /// The running phase's name (FNV-1), for the spawn point its move names.
    pub fn phase_name_hash(&self) -> Option<u32> {
        self.run.as_ref()?.mission_phase.map(|p| p.name_hash)
    }

    /// Lab/tests: replaces the knob's table (`D1_AH_SCRIPTS_START_PHASE`).
    pub fn set_start_phase(&mut self, table: HashMap<u16, u32>) {
        self.start_phase = table;
    }

    /// The start slice set the instance serves this join (the region its membership publishes):
    /// the client loads it at the join, so a phase there needs no teleport. Call before passing
    /// the join on; `None` leaves the activity table's `start=`.
    pub fn set_served_start(&mut self, region: Option<u32>) {
        self.served_start = region;
    }

    /// ⚠ A LAB AFFORDANCE (run fg2i): the hash the client launched when the instance served another
    /// activity in its place (`D1_AH_ACTIVITY_REMAP=164:165`). The client's current activity is the
    /// launched one, and it chains to the next story activity only once that one shows completed,
    /// so `activity_complete` completes it too (the grant stays the served activity's). Call before
    /// passing the join on; `None` when no remap served this join.
    pub fn set_remapped_launch(&mut self, hash: Option<u32>) {
        self.remapped_launch = hash;
    }

    /// The playlist hash the client launched when the instance serves one of its members (a strike
    /// playlist, the Weekly Story). The grant is the playlist's: its manifest reward list (marks, the
    /// weekly bonus) is the one the client shows. The member is completed as served and the playlist
    /// aside. Call before passing the join on; `None` for a direct launch.
    pub fn set_launched_playlist(&mut self, hash: Option<u32>) {
        self.launched_playlist = hash;
    }

    /// `D1_SANDBOX`: one `sandbox` control line (the words after `sandbox`). `scale X` is the host's own
    /// (squads placed from now on get their member counts times X); every other command goes to the
    /// sidecar, which checks the names and numbers against the running mission and logs why it refused one.
    pub fn sandbox(&mut self, args: &[&str]) {
        match args {
            ["scale", x] => match x.parse::<f64>() {
                Ok(f) if f.is_finite() && (0.25..=4.0).contains(&f) => {
                    self.sandbox_scale = f;
                    tracing::info!("sandbox: squads placed from now on get {f}x their members");
                }
                _ => tracing::warn!("sandbox: scale {x:?} ignored: want a number from 0.25 to 4"),
            },
            ["scale", ..] => tracing::warn!("sandbox: scale takes one number, 0.25 to 4 (1 = off)"),
            [] => tracing::warn!("sandbox: ignored an empty line (want phase, place, clear, trigger, scale or list)"),
            _ => self.send(HostMsg::Sandbox { args: args.iter().map(|a| a.to_string()).collect() }),
        }
    }

    /// `D1_SANDBOX`: a squad row's counts times the factor it was placed with (`sandbox scale`). A row keeps
    /// the factor of its placement (`placedAt`); a new placement takes the current one. Empty cells stay empty,
    /// a cell with members keeps at least one, and nothing goes past what the row's 16-bit cells hold.
    fn sandbox_scaled(&mut self, c: &mut ItemChange) {
        if !self.sandbox_track || c.kind != "squad" {
            return;
        }
        let placed_at = c.state.get("placedAt").cloned().unwrap_or(Value::Null);
        let key = (c.item.bundle, c.item.type_index);
        let factor = match self.sandbox_placed.get(&key) {
            Some((p, f)) if *p == placed_at => *f,
            _ => {
                self.sandbox_placed.insert(key, (placed_at, self.sandbox_scale));
                self.sandbox_scale
            }
        };
        if factor != 1.0 {
            scale_squad_state(&mut c.state, factor);
        }
    }

    /// The served world's bubble count, for the join grant (see [`Self::world_bubbles`]).
    pub fn set_world_bubbles(&mut self, bubbles: Option<usize>) {
        self.world_bubbles = bubbles;
    }

    /// What the live mission host served a joining player that a list may lack (run fg6d, F32):
    /// - its player bundle `<world group>/0xC/5` naming the player's key, when the list gives that
    ///   row no value (A Guardian Rises' hand lists already do; generated worlds do not);
    /// - the join grant, blocks `0..bubbles` and 64 to the player's machine, seq 1, not applied,
    ///   when the list names no `@authority`.
    ///
    /// Returns the rows and the authority to serve.
    fn personalise(
        rows: &mut [(crate::rows::RowKey, crate::rows::Row)],
        authority: Option<d1_oracle::sensor::SensorAuthority>,
        players_group: u32,
        player: Option<&CharacterRef>,
        bubbles: Option<usize>,
        team: i32,
        world: &str,
    ) -> Option<d1_oracle::sensor::SensorAuthority> {
        use crate::row_encoders as re;
        let Some(p) = player else { return authority };
        if let Some(key) = re::player_key_of_identity(&p.identity) {
            let first = players_0_row(rows.iter().map(|(k, _)| k), players_group, world);
            for (k, r) in rows.iter_mut() {
                if k.group == players_group && k.kind == re::KIND_PLAYER_BUNDLE && k.index == first && r.a.is_none() && r.has_a {
                    let mut image = re::player_bundle_image(key, true);
                    set_bundle_team(&mut image, team);
                    r.a = Some((re::TAG_PLAYER_BUNDLE, image));
                    tracing::info!("⭐ script bridge: the player bundle {k} names the joining player, spawn team {team} (F32)");
                }
            }
        }
        if authority.is_some() {
            return authority;
        }
        let (Some(machine), Some(bubbles)) = (re::machine_of_identity(&p.identity), bubbles) else { return None };
        tracing::info!("⭐ script bridge: the join grant: authority blocks 0..{bubbles} and 64 to the player's machine, seq 1 (F32)");
        Some(d1_oracle::sensor::SensorAuthority::join_grant(machine, bubbles))
    }

    /// The player bundle each member after the first is linked by: the client waits on the loading
    /// screen until a bundle names its own key (lab two21: only the first player's did). Member N's
    /// is the record N after `players[0]`, with the flags and the armed state the first one holds.
    fn name_later_players(&mut self) {
        use crate::row_encoders as re;
        let Some(run) = self.run.as_ref() else { return };
        let (group, team) = (run.activity.players_group(), run.activity.team);
        let first = players_0_row(self.rows.rows().map(|(k, _)| k), group, &run.activity.world);
        let key = |slot: usize| RowKey { group, kind: re::KIND_PLAYER_BUNDLE, index: first + slot as i16 };
        let armed = self.rows.get(&key(0)).and_then(|r| r.a.as_ref()).is_none_or(|(_, image)| bundle_armed(image));
        for (slot, player) in self.players.iter().enumerate().take(PLAYER_BUNDLES).skip(1) {
            let Some(id) = re::player_key_of_identity(&player.identity) else { continue };
            let Some(mut row) = self.rows.get(&key(slot)).filter(|r| r.has_a && r.a.is_none()).cloned() else { continue };
            let mut image = re::player_bundle_image(id, true);
            set_bundle_team(&mut image, team);
            set_bundle_armed(&mut image, armed);
            re::set_player_flags(&mut image, &self.flags_of(id));
            row.a = Some((re::TAG_PLAYER_BUNDLE, image));
            self.rows.set(key(slot), row);
            tracing::info!("⭐ script bridge: the player bundle {} names member {slot}", key(slot));
        }
        // The guests' bundles come from the other end, so that a member who joins later finds his own slot free.
        for (n, id) in self.guests.clone().into_iter().enumerate().take(PLAYER_BUNDLES.saturating_sub(self.players.len())) {
            let slot = PLAYER_BUNDLES - 1 - n;
            let Some(mut row) = self.rows.get(&key(slot)).filter(|r| r.has_a && r.a.is_none()).cloned() else { continue };
            let mut image = re::player_bundle_image(id, true);
            set_bundle_team(&mut image, team);
            set_bundle_armed(&mut image, armed);
            re::set_player_flags(&mut image, &self.flags_of(id));
            row.a = Some((re::TAG_PLAYER_BUNDLE, image));
            self.rows.set(key(slot), row);
            tracing::info!("⭐ script bridge: the player bundle {} names guest {n}", key(slot));
        }
    }

    /// Somebody plays along who never joined the instance (`crucible-bot-join` in the control file, in a scripted mission: the
    /// lab's bots, bodies in a member's client with a player key of their own). A player bundle names him, as it does a member,
    /// so the client finds him by the flags the scripts give him ([`SidecarMsg::ActivityFlag`]). He counts for nothing else.
    pub fn guest_joins(&mut self, key: [u8; 8]) {
        if self.guests.contains(&key) || self.guests.len() + self.players.len() >= PLAYER_BUNDLES {
            return;
        }
        self.guests.push(key);
        self.name_later_players();
    }

    /// Somebody who plays along and is no member: a lab bot (one that joined, [`Self::guest_joins`], or by its key), or a fireteam bot, known by its
    /// key ([`crate::group::InstanceGroup::compose`] lists those).
    fn is_guest(&self, key: [u8; 8]) -> bool {
        self.guests.contains(&key) || d1_mp::identity::is_bot_key(key)
    }

    /// How the sidecar knows the player with this key: a member by [`player_key`], a guest by the key as it lies in his client's
    /// memory, the lowest byte first.
    fn label_of(&self, key: [u8; 8]) -> Option<String> {
        let member = self.players.iter().find(|c| player_key_bytes(c) == Some(key)).map(player_key);
        member.or_else(|| self.is_guest(key).then(|| key.iter().rev().map(|b| format!("{b:02x}")).collect()))
    }

    /// The class of the member the sidecar knows as `label` (without one: of the only member), as the player store's state
    /// file has it now.
    fn class_of(&self, label: Option<&str>) -> Option<u8> {
        let state = self.granted.as_ref()?.with_extension("state.json");
        let mut members = present_of(&self.players, &self.left_players).filter(|c| label.is_none_or(|l| player_key(c) == l));
        let member = members.next().filter(|_| members.next().is_none())?;
        crate::checkpoints::store_class(&state, &member.identity)
    }

    /// The bundle row of everybody who has one, by how the sidecar knows him.
    fn bundles_by_label(&self) -> HashMap<String, MappedRef> {
        use crate::row_encoders as re;
        let Some(run) = self.run.as_ref() else { return HashMap::new() };
        let group = run.activity.players_group();
        let first = players_0_row(self.rows.rows().map(|(k, _)| k), group, &run.activity.world);
        let named = |index: i16| {
            let row = self.rows.get(&RowKey { group, kind: re::KIND_PLAYER_BUNDLE, index })?;
            let (_, image) = row.a.as_ref().filter(|(tag, _)| *tag == re::TAG_PLAYER_BUNDLE)?;
            Some((self.label_of(re::player_bundle_key(image)?)?, MappedRef { group, kind: re::KIND_PLAYER_BUNDLE, index }))
        };
        let area = self.ambient.iter().flat_map(|a| &a.users).filter_map(|u| {
            let row = u.bundle?;
            Some((player_key(&u.who), MappedRef { group: row.group, kind: row.kind, index: row.index }))
        });
        (first..first + PLAYER_BUNDLES as i16).filter_map(named).chain(area).collect()
    }

    /// The activity flags of the player with this key: everybody's, then his own.
    fn flags_of(&self, key: [u8; 8]) -> Vec<u32> {
        let Some(run) = self.run.as_ref() else { return Vec::new() };
        let own = self.label_of(key).and_then(|l| run.player_flags.get(&l)).into_iter().flatten();
        let mut flags = run.activity_flags.clone();
        flags.extend(own.filter(|h| !run.activity_flags.contains(h)));
        flags
    }

    /// Put the flags into every player bundle that names somebody, or is there for somebody.
    fn write_player_flags(&mut self) {
        use crate::row_encoders as re;
        let Some(run) = self.run.as_ref() else { return };
        let group = run.activity.players_group();
        let first = players_0_row(self.rows.rows().map(|(k, _)| k), group, &run.activity.world);
        for index in first..first + PLAYER_BUNDLES as i16 {
            let key = RowKey { group, kind: re::KIND_PLAYER_BUNDLE, index };
            let Some(mut row) = self.rows.get(&key).cloned() else { continue };
            let Some((tag, image)) = row.a.as_mut() else { continue };
            if *tag != re::TAG_PLAYER_BUNDLE {
                continue;
            }
            let flags = self.flags_of(re::player_bundle_key(image).unwrap_or_default());
            if let Some(n) = re::set_player_flags(image, &flags) {
                if n < flags.len() {
                    tracing::warn!("script bridge: {} activity flags held; the player rows hold {n}", flags.len());
                }
                self.rows.set(key, row);
            }
        }
    }

    /// Every player bundle says how many players the fireteam has ([`crate::row_encoders::PLAYER_PARTY`]),
    /// here and in the public instances beside this mission.
    fn tell_party(&mut self) {
        use crate::row_encoders as re;
        let n = self.present().count().min(PLAYER_BUNDLES) as u8;
        if let Some((mh, _)) = self.interaction_link.as_ref() {
            if n > 0 && self.party_told != Some((*mh, n)) {
                public_row_links().route_party(*mh, n);
                self.party_told = Some((*mh, n));
            }
        }
        let Some(run) = self.run.as_ref() else { return };
        let group = run.activity.players_group();
        let first = players_0_row(self.rows.rows().map(|(k, _)| k), group, &run.activity.world);
        for index in first..first + PLAYER_BUNDLES as i16 {
            let key = RowKey { group, kind: re::KIND_PLAYER_BUNDLE, index };
            let Some(mut row) = self.rows.get(&key).cloned() else { continue };
            if row.a.as_mut().is_some_and(|(tag, image)| *tag == re::TAG_PLAYER_BUNDLE && re::set_player_party(image, n)) {
                self.rows.set(key, row);
                tracing::info!("⭐ script bridge: the player bundle {key} says the fireteam has {n} player(s)");
            }
        }
    }

    /// The instance's teleport request to `region` finished (`state.rs`: state 1, then 3, then
    /// dropped). `state.rs` calls this when the client reports the slice set, or 30 s after the
    /// request when no such report is read (a slice set whose report carries no name hash).
    /// Taken as the client's arrival when no udt 21 report came first.
    pub fn teleport_finished(&mut self, region: u32, now: Instant) {
        if matches!(self.run.as_ref().and_then(|r| r.arrival), Some(Arrival::Moving { region: r, .. }) if r == region) {
            self.arrived(region, now, "the host's teleport request finished");
        }
    }

    /// The client's udt 6 (`sensor_sense_update`), any payload: the first one after a full list
    /// is its answer to it, the closest "the client took the list" signal there is (fg3b 0.2 s
    /// after its first list, fg2e 11 s; fg2 and fg2f never, and neither started).
    pub fn client_sensed(&mut self, now: Instant) {
        self.client_sensed_by(None, now);
    }

    /// [`Self::client_sensed`] from the player `who`.
    pub fn client_sensed_by(&mut self, who: Option<[u8; 8]>, now: Instant) {
        let delivered = self.rows.full_delivered();
        if let Some(run) = self.run.as_mut().filter(|r| delivered && r.arrival_in.contains(&who)) {
            run.arrival_answers.insert(who);
        }
        let answered = self.everyone_answered();
        let Some(run) = self.run.as_mut() else { return };
        if delivered {
            run.list_answers.insert(who);
        }
        if answered {
            if let Some(Arrival::Cushion { region, .. }) = run.arrival.filter(|a| matches!(a, Arrival::Cushion { until, .. } if now + ARRIVAL_ANSWERED < *until)) {
                run.arrival = Some(Arrival::Cushion { region, until: now + ARRIVAL_ANSWERED });
                tracing::info!("script bridge: every player answered in slice set {region}; the script clock runs in {} s", ARRIVAL_ANSWERED.as_secs());
            }
        }
        if run.sensed_at.is_none() {
            run.sensed_at = Some(now);
            tracing::info!(
                "script bridge: the client answered the full list (udt 6, +{:.1} s after it){}",
                run.last_full_at.map_or(0.0, |t| now.duration_since(t).as_secs_f64()),
                if self.config.list_retry.is_some() { "; the start cushion counts from here" } else { "" }
            );
        }
    }

    /// Whether the client has answered a full list with a udt 6.
    pub fn client_answered(&self) -> bool {
        self.run.as_ref().is_some_and(|r| r.sensed_at.is_some())
    }

    /// The first full list unanswered for `list_retry`: it goes out again, with a fresh stamp.
    fn list_retry_due(&mut self, now: Instant) {
        let Some(every) = self.config.list_retry else { return };
        let delivered = self.rows.full_delivered();
        let Some(run) = self.run.as_mut() else { return };
        let Some(last) = run.last_full_at.filter(|_| run.sensed_at.is_none() && delivered) else { return };
        if now < last + every {
            return;
        }
        if run.list_retries < LIST_RETRIES {
            run.list_retries += 1;
            tracing::warn!(
                "script bridge: no udt 6 from the client {:.0} s after the full list; it goes out again \
                 (retry {}/{LIST_RETRIES}, D1_AH_SCRIPTS_LIST_RETRY, ⚠ a stand-in)",
                every.as_secs_f64(),
                run.list_retries
            );
            self.rows.request_full();
        } else {
            tracing::warn!(
                "script bridge: no udt 6 from the client after {LIST_RETRIES} re-sends; the start cushion counts from now"
            );
            run.sensed_at = Some(now);
        }
    }

    /// Whether the script clock is held for a phase's move.
    pub fn holding_for_arrival(&self) -> bool {
        self.run.as_ref().is_some_and(|r| r.arrival.is_some())
    }

    /// The client is taken to be in `region`: its full list goes out again with current values
    /// (a cinematic already marked playing is seen playing once the set has loaded), and the
    /// script clock runs again after the arrival cushion.
    fn arrived(&mut self, region: u32, now: Instant, how: &str) {
        let (mut cushion, answered) = (self.config.arrival_cushion, self.everyone_answered());
        let Some(run) = self.run.as_mut() else { return };
        if run.host_moved == Some(region) {
            run.move_reached = true;
        }
        // A film's set answers its first list only, before the move's end is known here.
        if answered {
            cushion = cushion.min(ARRIVAL_ANSWERED);
        }
        run.arrival = Some(Arrival::Cushion { region, until: now + cushion });
        let secs = cushion.as_secs_f64();
        if self.relist_slice(region) {
            tracing::info!("script bridge: arrival in slice set {region} ({how}); its list was restored, the script clock runs in {secs:.0} s");
        } else {
            tracing::info!(
                "script bridge: arrival in slice set {region} ({how}); its list goes out in full again, the script clock runs in {secs:.0} s"
            );
            self.rows.request_full();
        }
        // Before the start nothing counts: the start's region is everybody's.
        if self.run.as_ref().is_some_and(|r| r.started) {
            self.move_everyone(region);
            self.send_active_bundles();
        }
    }

    // ── inputs ────────────────────────────────────────────────────────────────────────────────

    /// Every client message, after the instance has handled it (`activity_index` is the activity it
    /// then serves, `host_id` this activity host's id).
    pub fn on_client_message(&mut self, msg: &ClientMessage, activity_index: u16, host_id: u64, now: Instant) {
        self.host_id = host_id;
        self.link_interactions();
        self.link_ready();
        self.link_incidents(now);
        self.link_senses();
        match msg {
            ClientMessage::JoinRequest { struct_image } => {
                use d1_oracle::activity_host::replicate_membership::{IDENTITY_SIZE, JOIN_REQUEST_IDENTITY};
                if let Some(id) = struct_image.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE) {
                    let c = CharacterRef { identity: id.to_vec() };
                    let back = player_key_bytes(&c).is_some_and(|key| self.left_players.remove(&key));
                    // Whoever joins, for the first time or again, loads the new world by itself: a wipe doesn't wait for it.
                    let key = player_key_bytes(&c);
                    self.wipe_joined |= self.wipe.is_some();
                    self.restart_party.remove(&key);
                    self.restart_arrivals.remove(&key);
                    // A departed character keeps its slot. The rest of its 40-byte join
                    // identity can change, but rows and targeted rewards use the same
                    // eight-byte key. Appending another copy makes claims ambiguous.
                    if back {
                        if let Some(slot) = self.players.iter_mut().find(|p| player_key_bytes(p) == key) {
                            *slot = c;
                        } else {
                            self.players.push(c);
                        }
                        self.send_players();
                    } else if !self.players.contains(&c) {
                        self.players.push(c);
                    }
                }
                self.join(activity_index, now);
                self.tell_party();
                // A joiner of a running party takes back nothing the party has passed.
                let key = struct_image.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE).and_then(|id| player_key_bytes(&CharacterRef { identity: id.to_vec() }));
                // It loads again: what it answered on an earlier connection no longer counts.
                if let Some(run) = self.run.as_mut() {
                    run.arrival_in.remove(&key);
                    run.arrival_answers.remove(&key);
                    run.list_answers.remove(&key);
                    run.resent_to.remove(&key);
                }
                if let (Some(run), Some(key)) = (self.run.as_mut().filter(|r| r.started), key) {
                    let passed = run.areas_sent.as_ref().map_or(&[][..], |(_, p)| p.as_slice());
                    run.whereabouts.entry(Some(key)).or_insert_with(|| Whereabouts::seeded(passed));
                }
                // Run fg2j: the served activity is the character's current one from the join, as
                // the live host's profile push at the join named it (completed 0).
                if let (Some(run), Some(id)) = (self.run.as_ref(), struct_image.get(JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE)) {
                    if run.activity.index == activity_index && run.activity.hash != 0 {
                        let (c, hash) = (CharacterRef { identity: id.to_vec() }, run.activity.hash);
                        if let Ok(mut rewards) = self.rewards.lock() {
                            if let Err(e) = rewards.activity_started(&c, hash) {
                                tracing::warn!("start of {hash:#010x} for {c:?}: {e}");
                            }
                        }
                    }
                }
            }
            ClientMessage::Other { user_defined_type: 18, struct_image } => self.on_incidents(struct_image, false, now),
            ClientMessage::ClientAuthoritativeDataUpdate { struct_image } => {
                let u = |o: usize| struct_image.get(o..o + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap()));
                // The client's TARGET record (+0x158), under the rule of `State::track_target_search`.
                // Only read for D1_AH_SCRIPTS_INTRO_EXIT_MOVE, the one decision that uses it.
                if let (true, Some(index), Some(hash)) = (self.config.intro_exit_move, u(0x158), u(0x15C)) {
                    let target = index & 0x3FF;
                    let valid = hash != 0 && target != 0x3FF && !(hash == 0x811C_9DC5 && target == 0);
                    if let Some(run) = self.run.as_mut().filter(|_| valid) {
                        let start = run.activity.start;
                        if start == Some(target) {
                            // At the join the hosted client names the start (Restoration, 13 Dec:
                            // `target 0x38/0x811c9dc5` before it walked to 48).
                            run.targeted_start = true;
                        } else if run.targeted_start
                            && run.left_start_by_target.is_none()
                            && run.host_moved.is_none()
                            && start.is_some()
                        {
                            run.left_start_by_target = Some(target);
                            tracing::info!(
                                "script bridge: the client targets slice set {target} itself, away from the start {}; a later phase will not move it out of the intro (D1_AH_SCRIPTS_INTRO_EXIT_MOVE)",
                                run.activity.start.unwrap_or(0)
                            );
                        }
                    }
                }
                if let (Some(run), Some(set)) = (self.run.as_mut(), crate::shared_scripts::current_set(struct_image)) {
                    run.client_set = set;
                }
                if let (Some(index), Some(hash)) = (u(0xB8), u(0xBC)) {
                    let region = index & 0x3FF;
                    // Slice set 0 has no name in it either: `current_set` tells it from the unset record.
                    let here = crate::shared_scripts::current_set(struct_image).flatten();
                    if let Some(run) = self.run.as_mut() {
                        if matches!(run.arrival, Some(Arrival::Moving { region: r, .. } | Arrival::Cushion { region: r, .. }) if here == Some(r)) {
                            run.arrival_in.insert(self.reporter);
                        }
                    }
                    if !matches!(hash, 0 | 0x811C_9DC5) && region != 0x3FF {
                        if let Some(run) = self.run.as_mut() {
                            run.reported_slice = Some(region);
                            // The set the client is leaving for the host's move target is not where
                            // the host believes it is: that stays the target (review of cx180e's fix).
                            if host_move_report(run.host_moved, run.move_reached, region) != MoveReport::Leaving
                                || run.host_moved.is_none()
                            {
                                run.current_slice = Some(region);
                                run.believed_slice = Some(region);
                            }
                            run.left_host_move(region);
                        }
                        // A report of the set left behind by a move in flight is not where the player is.
                        if !self.moving_elsewhere(region) {
                            self.note_area(region);
                        }
                        self.activate_slice(region, now);
                    } else if region != 0x3FF {
                        // A walked-into set reports the empty-name hash (gh62): the client left the
                        // host's last move target, so that set is no longer a cinematic exit.
                        if let Some(run) = self.run.as_mut() {
                            run.left_host_move(region);
                        }
                        // A public start slice set reports the empty-name hash (run rst7): the knob's
                        // start relist still goes out; nothing else about the report changes.
                        self.relist_public_start(region);
                        // So does a private one (runs gh62, rst28: 104): the report is where the
                        // client is, and the mission host's relist for a phase's slice set waits for it.
                        if hash == 0x811C_9DC5 {
                            if let Some(run) = self.run.as_mut() {
                                run.reported_slice = Some(region);
                            }
                            self.relist_phase_slice(region);
                        }
                    }
                    if let Some((set, name)) = target_of(struct_image) {
                        self.entrances.insert(set, name);
                    }
                    if let Some(Some(set)) = crate::shared_scripts::current_set(struct_image) {
                        self.in_public.remove(&None);
                        self.in_public.remove(&self.reporter);
                        if self.public_regions.contains(&set) {
                            self.in_public.insert(self.reporter);
                        }
                        self.resend_on_arrival(set);
                    }
                }
            }
            _ => {}
        }
    }

    /// A player is in a slice set (udt 21) and has answered no full list (no udt 6): a list that went out while its game
    /// was still loading can be lost to it, and without one it stays on the loading screen. The full list goes out once
    /// more, however long the load took. In a fireteam the arriving member gets its own copy instead
    /// ([`Self::member_arrived`]): this one goes to everybody. "None yet" (0x3FF, and every game's first report,
    /// set 0 without a name) is no arrival. Independent of `D1_AH_SCRIPTS_LIST_RETRY`.
    fn resend_on_arrival(&mut self, region: u32) {
        let who = self.reporter;
        let Some(run) = self.run.as_mut() else { return };
        if run.last_full_at.is_none() || run.list_answers.contains(&who) || !run.resent_to.insert(who) {
            return;
        }
        if run.list_answers.is_empty() && !run.started {
            // The start counts from this player's answer, not from the last re-send nobody heard.
            run.sensed_at = None;
            run.list_retries = 0;
        }
        if !self.alone {
            return;
        }
        tracing::info!("script bridge: a player arrives in slice set {region} without having answered the full list; it goes out again");
        self.rows.request_full();
    }

    /// `D1_AH_SCRIPTS_PUBLIC_START_LIST`: the client is in the activity's public START slice set:
    /// the live mission host's full relist (the start's globals and the shared rows), once per run.
    fn relist_public_start(&mut self, region: u32) {
        let Some(run) = self.run.as_mut() else { return };
        let start_list = run
            .activity
            .mission_list
            .as_ref()
            .filter(|m| m.start_relist.0 == region && !run.start_relisted)
            .map(|m| m.start_relist.1.clone());
        if let Some(mut list) = start_list {
            run.start_relisted = true;
            live_trigger_defaults(&mut list);
            tracing::info!(
                "⭐ script bridge: slice set {region} (the public start): mission host relist = the start's globals + private shared rows ({} rows) (D1_AH_SCRIPTS_PUBLIC_START_LIST)",
                list.len() + 1
            );
            let lifetime = run.activity.lifetime;
            relist_rows(&mut self.rows, run.skip_key(), list, &[lifetime]);
            self.keep_the_fallen_down();
        }
    }

    /// `D1_AH_SCRIPTS_PUBLIC_START_LIST`: the client reports `region`, the slice set the latest
    /// mission phase named: the mission host's full relist for it, once. Reports that carry the
    /// empty-name hash never reach `activate_slice`, so this is their path.
    fn relist_phase_slice(&mut self, region: u32) {
        let widen = self.relist_private_slices;
        let Some(run) = self.run.as_mut() else { return };
        let named = run.phase_slice == Some(region);
        let phase_named = named || run.activity.mission_list.as_ref().is_some_and(|m| m.relists_on_entry(region, widen));
        if run.activity.mission_list.is_none() || !phase_named || run.list_slice.is_none() || run.list_slice == Some(region) {
            return;
        }
        if let Some(list) = run.slice_list(region) {
            if !named {
                tracing::info!("⭐ script bridge: slice set {region}: the list no phase names goes out on entry (D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES / _PUBLIC_SLICES)");
            }
            tracing::info!(
                "script bridge: the client reports slice set {region}, the phase's: its list ({} rows) goes out in full (D1_AH_SCRIPTS_PUBLIC_START_LIST)",
                list.len() + 1
            );
            run.list_slice = Some(region);
            let lifetime = run.activity.lifetime;
            relist_rows(&mut self.rows, run.skip_key(), list, &[lifetime]);
            self.keep_the_fallen_down();
        }
    }

    /// The client entered slice set `region`: its bundles' threads run (the slice -> bundle table
    /// from the generated world tables). Sent once per change, and only once the scripts run.
    fn activate_slice(&mut self, region: u32, now: Instant) {
        self.relist_public_start(region);
        // The new slice set's own list (generated tables): the live host sent its full list after
        // the move, with the rows' current values. A move to another slice set is in flight: the report is the old slice's. It changes
        // neither the list nor the active bundles, so the two stay on the move's target.
        let moving_elsewhere = self.moving_elsewhere(region);
        if !moving_elsewhere {
            self.relist_slice(region);
        }
        if matches!(self.run.as_ref().and_then(|r| r.arrival), Some(Arrival::Moving { region: r, .. }) if r == region) {
            self.arrived(region, now, "the client reports it (udt 21)");
        }
        if !moving_elsewhere && self.run.as_ref().is_some_and(|r| r.started) {
            self.send_active_bundles();
        }
    }

    /// A move of the host's to another slice set is in flight.
    fn moving_elsewhere(&self, region: u32) -> bool {
        matches!(self.run.as_ref().and_then(|r| r.arrival), Some(Arrival::Moving { region: target, .. }) if target != region)
    }

    /// Player `who` is in slice set `region`. A set with no bundles of its own leaves the player where it was, and
    /// during a hard wipe nobody goes anywhere: what is still reported is where the party died.
    fn put(&mut self, who: Option<[u8; 8]>, region: u32) {
        if self.wipe.is_some() {
            return;
        }
        let Some(run) = self.run.as_mut() else { return };
        let activity = &run.activity;
        let Some(groups) = activity.slice_groups.get(&region).filter(|g| !g.is_empty()) else { return };
        run.whereabouts.entry(who).or_default().enter(&mut run.way, region, groups.iter().map(|g| activity.bundle_of(*g)));
    }

    /// The reporting client is in slice set `region`. A report without a key is the lone player's.
    fn note_area(&mut self, region: u32) {
        if !self.run.as_ref().is_some_and(|r| r.started) {
            return;
        }
        let who = self.reporter.or_else(|| {
            let mut present = self.present();
            present.next().filter(|_| present.next().is_none()).and_then(player_key_bytes)
        });
        self.put(who, region);
    }

    /// The host has everybody in slice set `region` (the start, a move's arrival).
    fn move_everyone(&mut self, region: u32) {
        let mut all: Vec<Option<[u8; 8]>> = self.present().map(player_key_bytes).collect();
        if all.is_empty() {
            all.push(None);
        } else if let Some(run) = self.run.as_mut() {
            run.whereabouts.remove(&None);
        }
        for who in all {
            self.put(who, region);
        }
    }

    /// The list of slice set `region`, when the host is listing another one and the live host would
    /// have relisted: a mission host only for a private slice set a mission phase names (or, with
    /// `D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES`, one it has a relist for). Whether it went out.
    fn relist_slice(&mut self, region: u32) -> bool {
        let widen = self.relist_private_slices;
        let Some(run) = self.run.as_mut() else { return false };
        if run.list_slice.is_none() || run.list_slice == Some(region) {
            return false;
        }
        let named = run.phase_slice == Some(region);
        let phase_named = named || run.activity.mission_list.as_ref().is_some_and(|m| m.relists_on_entry(region, widen));
        if run.activity.mission_list.is_some() && !phase_named && !run.public_slice_logged.contains(&region) {
            run.public_slice_logged.push(region);
            tracing::info!(
                "script bridge: slice set {region}: no relist (public or not a phase's slice) (D1_AH_SCRIPTS_PUBLIC_START_LIST)"
            );
        }
        let list = if run.activity.mission_list.is_some() && !phase_named { None } else { run.slice_list(region) };
        let Some(list) = list else { return false };
        if !named {
            tracing::info!("⭐ script bridge: slice set {region}: the list no phase names goes out on entry (D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES / _PUBLIC_SLICES)");
        }
        tracing::info!("script bridge: slice set {region}: its list ({} rows) goes out in full", list.len() + 1);
        run.list_slice = Some(region);
        let lifetime = run.activity.lifetime;
        relist_rows(&mut self.rows, run.skip_key(), list, &[lifetime]);
        self.keep_the_fallen_down();
        true
    }

    /// The party is back after a hard wipe, each player where the respawn puts it: the set of the scripts' respawn point,
    /// else the phase's, else the set it died in. A later report corrects a player who is elsewhere. What came after that
    /// set is ahead again; from a set nobody has been in yet the way starts anew.
    fn respawn_areas(&mut self) {
        let Some(run) = self.run.as_ref() else { return };
        let has = |r: &u32| run.activity.slice_groups.get(r).is_some_and(|g| !g.is_empty());
        let set = run.respawn_point.flatten().map(|p| p.0).filter(has).or(run.phase_region.filter(has));
        match set {
            Some(set) => {
                if let Some(run) = self.run.as_mut().filter(|r| !r.way.sets.contains_key(&set)) {
                    run.way = PartyWay::default();
                    run.whereabouts.values_mut().for_each(|p| p.been.clear());
                }
                self.move_everyone(set);
            }
            None => {
                let died: Vec<_> = run.whereabouts.iter().filter_map(|(who, p)| Some((*who, p.at?))).collect();
                for (who, at) in died {
                    self.put(who, at);
                }
            }
        }
        self.send_active_bundles();
    }

    /// Make the bundles of every present player's slice set the active set, the reporting player's first, and
    /// say which bundles every present player is in or beyond (once per change of either). F44 (run agr24):
    /// BullShcript runs every bundle until it is told the active set, and our client's reports of its first
    /// slice sets (113, 112) carry no name hash, so none went out until the walk into 24. Every
    /// encounter ran from the start: the hangar's `sc_hangar_main` placed its squads while the
    /// client was on the highway, and they never appeared in the hangar. The scripts' start now
    /// sends the start slice set's bundles before `start`, and a teleport's arrival its own.
    fn send_active_bundles(&mut self) {
        let (on, reporter) = (self.config.active_bundles && self.wipe.is_none(), self.reporter);
        let Some(run) = self.run.as_mut() else { return };
        if !on {
            return;
        }
        let activity = &run.activity;
        let of = |region: u32| activity.slice_groups.get(&region).into_iter().flatten().map(|g| activity.bundle_of(*g));
        let gone = |who: &Option<[u8; 8]>| who.is_some_and(|k| self.left_players.contains(&k));
        let mine = reporter.and_then(|k| run.whereabouts.get(&Some(k)));
        let others = run.whereabouts.iter().filter(|(who, _)| !gone(who) && **who != reporter).map(|(_, p)| p);
        let mut bundles: Vec<u32> = Vec::new();
        for place in mine.filter(|_| !gone(&reporter)).into_iter().chain(others) {
            let more: Vec<u32> = place.at.into_iter().flat_map(of).filter(|b| !bundles.contains(b)).collect();
            bundles.extend(more);
        }
        if bundles.is_empty() {
            return;
        }
        // Every present player, one that has reported nothing yet included (it has passed nothing).
        let mut present: Vec<Option<[u8; 8]>> = present_of(&self.players, &self.left_players).map(player_key_bytes).collect();
        if present.is_empty() {
            present = run.whereabouts.keys().copied().collect();
        }
        let each: Vec<std::collections::BTreeSet<u32>> =
            present.iter().map(|who| run.whereabouts.get(who).into_iter().flat_map(|p| p.passed(&run.way)).collect()).collect();
        let passed: Vec<u32> = each.split_first().map_or_else(Vec::new, |(first, rest)| {
            first.iter().filter(|b| rest.iter().all(|s| s.contains(b))).copied().collect()
        });
        let mut sorted = bundles.clone();
        sorted.sort_unstable();
        let now = Some((sorted, passed.clone()));
        if run.areas_sent == now {
            return;
        }
        run.areas_sent = now;
        tracing::info!("script bridge: {} bundles active, every player in or beyond {}", bundles.len(), passed.len());
        self.send(HostMsg::ActiveBundles { bundles, passed });
    }

    /// A decoded udt 6 update, in the instance's current epoch.
    pub fn on_sense(&mut self, counts: &[crate::sense::SquadCount], squads: &[SquadSense]) {
        self.on_sense_with(counts, squads, player_monitor_knob());
    }

    /// `D1_AH_PUBLIC_AMBIENT`: a public instance's udt 6 counts for its ambient run, monitors
    /// included without `D1_AH_SCRIPTS_PLAYER_MONITOR`.
    pub fn on_ambient_sense(&mut self, counts: &[crate::sense::SquadCount], squads: &[SquadSense]) {
        self.on_sense_with(counts, squads, true);
    }

    /// `D1_AH_SCRIPTS_MEMBER_STATES`: the client's member and passenger seat reports to the sidecar (and the log).
    pub fn on_row_states(&mut self, rows: &[crate::sense::RowStateSense]) {
        self.on_hop_ons(rows);
        self.on_ghost_links(rows);
        self.on_objects(rows);
        self.on_devices(rows);
        self.on_zones(rows);
        if member_states_knob() {
            self.on_member_states(rows);
        }
    }

    #[cfg(test)]
    pub(crate) fn set_carriers(&mut self, on: bool) {
        self.encoders.set_carriers(on);
    }

    /// `D1_AH_PUBLIC_AMBIENT`: what a public instance's member says of the units its ambient run named (its ships), without
    /// `D1_AH_SCRIPTS_MEMBER_STATES`.
    pub fn on_ambient_row_states(&mut self, rows: &[crate::sense::RowStateSense]) {
        self.on_member_states(rows);
    }

    fn on_member_states(&mut self, rows: &[crate::sense::RowStateSense]) {
        let Some(run) = self.run.as_mut() else { return };
        let mut out = Vec::new();
        for r in rows {
            let bundle = run.activity.bundle_of(r.group);
            let i32_at = |at: usize| r.image.get(at..at + 4).map_or(-1, |s| i32::from_le_bytes(s.try_into().unwrap()));
            match r.kind {
                2 if r.image.len() >= 0x46 => {
                    let (generation, pc, cookie, heartbeat, failed) = (i32_at(0), i32_at(0xC), i32_at(0x10), i32_at(0x14), r.image[0x44] != 0);
                    let key = RowKey { group: r.group, kind: r.kind, index: r.index };
                    // It reports on every beat of its orders, many times a second: only what is new is worth a line.
                    let news = (generation, cookie, pc, failed);
                    if run.reports.member_said.insert(key, news) != Some(news) {
                        tracing::info!(
                            "⭐ member {:#010x}/0x2/{} state: incarnation {generation}, script cookie {cookie} at atom {pc}, failed {failed}",
                            r.group, r.index
                        );
                    }
                    let shield_was = run.reports.shields.get(&key).copied().flatten().filter(|s| s.0 == generation);
                    if let Some(generation) = self.encoders.actor_incarnation(&key, generation) {
                        let heartbeat = (self.encoders.rows() || self.encoders.holds(&key)).then_some(heartbeat);
                        out.push(HostMsg::ActorState { bundle, type_index: r.index, generation, cookie, pc, heartbeat, failed });
                        if let Some(fraction) = member_health(&r.image, MEMBER_HEALTH, run.reports.health.entry(key).or_default()) {
                            tracing::info!("⭐ member {:#010x}/0x2/{} health {fraction:.3}", r.group, r.index);
                            if let Some(a) = self.ambient.as_mut() {
                                // A ship's pilot goes from 1 to 0 as he is taken away, and nobody shot at him.
                                a.event_hurt |= a.event_target == Some((bundle, r.index)) && fraction < 1.0
                                    || a.event_bundle == Some(bundle) && fraction > 0.0 && fraction < 1.0;
                            }
                            out.push(HostMsg::ActorHealth { bundle, type_index: r.index, fraction });
                        }
                        let second = member_health(&r.image, MEMBER_SHIELD, run.reports.shields.entry(key).or_default());
                        // Shots at his shield count too. What an enemy without one reads is not known: only a fall says something.
                        if let (Some(was), Some(is), Some(a)) = (shield_was, second, self.ambient.as_mut()) {
                            a.event_hurt |= a.event_target == Some((bundle, r.index)) && is < was.1;
                        }
                        if let Some(fraction) = second.filter(|_| self.encoders.rows()) {
                            tracing::info!("⭐ member {:#010x}/0x2/{} second health {fraction:.3}", r.group, r.index);
                            out.push(HostMsg::ActorShield { bundle, type_index: r.index, fraction });
                        }
                        let events = member_events(&r.image);
                        if self.encoders.rows() && run.reports.events.insert(key, events).unwrap_or_default() != events {
                            tracing::info!("⭐ member {:#010x}/0x2/{} events {:#06b} of {:?}", r.group, r.index, events.1, events.0);
                            out.push(HostMsg::ActorEvents { bundle, type_index: r.index, counts: events.0, fired: events.1 });
                        }
                        let drop = (i32_at(0x30), r.image[0x34] != 0);
                        if self.encoders.carries() && drop.0 > 0 {
                            if run.reports.drop_said.insert(key, drop) != Some(drop) {
                                tracing::info!("⭐ member {:#010x}/0x2/{} drop {} {}", r.group, r.index, drop.0, if drop.1 { "taken" } else { "done" });
                            }
                            out.push(HostMsg::ActorDropAck { bundle, type_index: r.index, drop_id: drop.0, in_progress: drop.1 });
                        }
                    }
                }
                0x25 if r.image.len() >= 12 => {
                    let generation = i32_at(0);
                    let group = u32::from_le_bytes(r.image[4..8].try_into().unwrap());
                    let (kind, index) = (r.image[8] as i8, i16::from_le_bytes(r.image[10..12].try_into().unwrap()));
                    let passenger = (kind >= 0 && index >= 0 && group != crate::row_encoders::NONE_HASH).then(|| {
                        serde_json::json!({"bundle": run.activity.bundle_of(group), "typeId": kind, "typeIndex": index})
                    });
                    tracing::info!(
                        "⭐ passenger {:#010x}/0x25/{} state: generation {generation}, holds {}",
                        r.group, r.index,
                        passenger.as_ref().map_or("none".to_string(), |p| p.to_string())
                    );
                    out.push(HostMsg::PassengerState { bundle, type_index: r.index, generation, passenger });
                }
                _ => {}
            }
        }
        for m in out {
            self.send(m);
        }
    }

    /// `D1_AH_SCRIPTS_SQUAD_GENERATION`: the squads' own counts to the scripts. Call it before [`Self::on_sense`] with the
    /// same update: the count that one carries is of the members at their firing area.
    pub fn on_squad_tallies(&mut self, tallies: &[crate::sense::SquadTally]) {
        for t in tallies {
            self.encoders.note_lost(&RowKey { group: t.group, kind: crate::row_encoders::KIND_SQUAD, index: t.index }, t.generation, &t.lost);
        }
        if !self.encoders.squad_generation() {
            return;
        }
        for t in tallies {
            let key = RowKey { group: t.group, kind: crate::row_encoders::KIND_SQUAD, index: t.index };
            let Some(run) = self.run.as_mut() else { return };
            run.reports.tallies.insert(key, t.clone());
            self.squad_report(key);
        }
    }

    /// An area's list goes out: the squads that fell are asked for no more, or they would all stand there again (Our servers, 30 Dec:
    /// up to 31 squads of a strike, each time somebody walked back into its last area). Whether a row changed.
    fn keep_the_fallen_down(&mut self) -> bool {
        let mut changed = false;
        for key in self.encoders.squads_down() {
            let Some(row) = self.rows.get(&key).cloned() else { continue };
            if let Some(row) = self.encoders.fallen(&key, &row) {
                changed |= self.rows.set(key, row);
            }
        }
        changed
    }

    /// Another member's game gets an area, maybe with its player in it already, so with no list to come. Only the last owner's
    /// game counted who fell there: the next one fills every squad by its row as it is granted the area (56578 `0x2A1440`,
    /// `0x102C10`), so the rows of those that fell go out first (#1306).
    pub fn area_passes(&mut self) {
        self.fallen_first |= self.keep_the_fallen_down();
    }

    /// The squads and named members whose row, as it stands, the client last reported with nobody left.
    fn lost_enemies(&self) -> Vec<RowKey> {
        let Some(reports) = self.run.as_ref().map(|r| &r.reports) else { return Vec::new() };
        let squads = reports.squads.iter().filter(|(k, (generation, said))| {
            self.encoders.squad_wire(k).is_some_and(|w| w.generation == *generation)
                && said.iter().any(|m| matches!(m, HostMsg::SquadAlive { count: 0, .. }))
        });
        let members = reports.member_said.iter().filter(|(k, (generation, .., down))| {
            *down && *generation > 0 && self.encoders.actor_incarnation(k, *generation).is_some()
        });
        squads.map(|(k, _)| *k).chain(members.map(|(k, _)| *k)).collect()
    }

    /// Send what the client last said of a squad, if it says anything new of the row as it stands.
    fn squad_report(&mut self, key: RowKey) {
        let Some(run) = self.run.as_mut() else { return };
        let Some(tally) = run.reports.tallies.get(&key) else { return };
        let messages = squad_messages(run.activity.bundle_of(key.group), tally, self.encoders.squad_wire(&key));
        if messages.is_empty() {
            return;
        }
        let told = run.reports.squads.insert(key, (tally.generation, messages.clone()));
        let told = told.filter(|(generation, _)| *generation == tally.generation).map_or_else(Vec::new, |(_, m)| m);
        let new: Vec<HostMsg> = messages.into_iter().filter(|m| !told.contains(m)).collect();
        if new.is_empty() {
            return;
        }
        tracing::info!("squad {key} generation {}: lost {:?}, {} at its area, engaged {}", tally.generation, tally.lost, tally.at_area, tally.engaged);
        for m in new {
            self.send(m);
        }
    }

    /// `D1_AH_SCRIPTS_HOP_ONS`: a hop-on row's report, on a change.
    fn on_hop_ons(&mut self, rows: &[crate::sense::RowStateSense]) {
        if !self.encoders.hop_ons() {
            return;
        }
        for r in rows.iter().filter(|r| r.kind == crate::row_encoders::KIND_HOP_ON) {
            let Some(run) = self.run.as_mut() else { return };
            let key = RowKey { group: r.group, kind: r.kind, index: r.index };
            let active = r.image.get(4).is_some_and(|b| b & 1 == 1);
            if run.reports.hop_ons.insert(key, active).unwrap_or(false) == active {
                continue;
            }
            let bundle = run.activity.bundle_of(r.group);
            tracing::info!("hop-on {key} {}", if active { "is on something" } else { "is on nothing" });
            self.send(HostMsg::HopOn { bundle, type_index: r.index, active });
        }
    }

    /// `D1_AH_SCRIPTS_HOP_ONS`: a ghost link's report, on a change.
    fn on_ghost_links(&mut self, rows: &[crate::sense::RowStateSense]) {
        if !self.encoders.effects() {
            return;
        }
        for r in rows.iter().filter(|r| r.kind == crate::row_encoders::KIND_GHOST_LINK && r.image.len() >= 12) {
            let Some(run) = self.run.as_mut() else { return };
            let key = RowKey { group: r.group, kind: r.kind, index: r.index };
            let word = |at: usize| u32::from_le_bytes([r.image[at], r.image[at + 1], r.image[at + 2], r.image[at + 3]]);
            let (scanning, progress, epoch) = (r.image[0] & 1 == 1, f32::from_bits(word(4)), word(8) as i32);
            let was = run.reports.ghost_links.get(&key).copied();
            // Done stays done for its number: the client may empty the bar after it.
            let now = (progress >= 0.999 || was == Some((true, epoch)), epoch);
            tracing::debug!("ghost link {key}: scanning {scanning} progress {progress} epoch {epoch}");
            if run.reports.ghost_links.insert(key, now) == Some(now) {
                continue;
            }
            tracing::info!("ghost link {key} epoch {epoch}: {}", if now.0 { "scanned" } else { "not scanned" });
            let bundle = run.activity.bundle_of(r.group);
            self.send(HostMsg::GhostScan { bundle, type_index: r.index, done: now.0, epoch: now.1 });
        }
    }

    /// `D1_AH_SCRIPTS_OBJECT_STATES`: an object's report (B `0x80800387`: `+0` the incarnation it is of, `+4` it stands,
    /// `+0x20` its components). It stopped standing only if it stood with the incarnation the scripts last made.
    fn on_objects(&mut self, rows: &[crate::sense::RowStateSense]) {
        if !self.object_alive {
            return;
        }
        for r in rows.iter().filter(|r| r.kind == crate::row_encoders::KIND_OBJECT) {
            let key = RowKey { group: r.group, kind: r.kind, index: r.index };
            let Some(up) = self.encoders.object_up(&key) else { continue };
            let Some(incarnation) = r.image.get(0..4).map(|b| u32::from_le_bytes(b.try_into().unwrap())) else { continue };
            if incarnation != up {
                continue;
            }
            let stands = r.image.get(4).is_some_and(|b| b & 1 == 1);
            let holder = crate::row_encoders::carried_by(&r.image);
            let held_key = holder.and_then(|k| self.label_of(k));
            let Some(run) = self.run.as_mut() else { return };
            let bundle = run.activity.bundle_of(r.group);
            let mut out = Vec::new();
            let stood = run.reports.standing.get(&key) == Some(&incarnation);
            if stands && !stood {
                run.reports.standing.insert(key, incarnation);
                out.push(HostMsg::ObjectAlive { bundle, type_index: r.index, alive: true });
            } else if !stands && stood {
                run.reports.standing.remove(&key);
                out.push(HostMsg::ObjectAlive { bundle, type_index: r.index, alive: false });
            }
            // A recovered part can be picked up by its previous carrier
            // before we see it standing. Never inherit the old pickup.
            let previous = run.reports.held.insert(key, (incarnation, holder))
                .and_then(|(prior, who)| if prior == incarnation { who } else { None });
            if previous != holder {
                out.push(HostMsg::ObjectHeld { bundle, type_index: r.index, held: holder.is_some(), key: held_key });
            }
            for m in out {
                tracing::info!("object {key} incarnation {incarnation}: {m:?}");
                self.send(m);
            }
        }
    }

    /// `D1_AH_SCRIPTS_DEVICE_ROWS`: what the client says of its devices. The scripts hear of a new counter and of an end reached;
    /// an order the client let be, as its own count was past the order's, is said again above it.
    fn on_devices(&mut self, rows: &[crate::sense::RowStateSense]) {
        if !self.encoders.device_rows {
            return;
        }
        for r in rows {
            let Some(sense) = crate::row_encoders::device_sense(r.kind, &r.image) else { continue };
            let key = RowKey { group: r.group, kind: r.kind, index: r.index };
            let incarnation = r.image.get(0..4).map(|b| u32::from_le_bytes(b.try_into().unwrap()));
            if r.kind == crate::row_encoders::KIND_OBJECT && self.encoders.object_up(&key) != incarnation {
                continue; // of an object that is gone
            }
            let again = self.encoders.device_reported(&key, sense);
            let Some(run) = self.run.as_mut() else { return };
            let end = [(0.0, false), (1.0, true)].into_iter().find(|(at, _)| *at == sense.position).map(|(_, end)| end);
            if run.reports.devices.insert(key, (sense.counter, end)) != Some((sense.counter, end)) {
                tracing::info!("device {key} {} {:.2}, counter {}", if sense.target { "goes to" } else { "is at" }, sense.position, sense.counter);
                let bundle = run.activity.bundle_of(r.group);
                self.send(HostMsg::Device { bundle, type_index: r.index, position: sense.position, position_stamp: sense.counter });
            }
            if let Some(counter) = again {
                tracing::info!("device {key} had counted past our order: said again with {counter}");
                self.say_device(key);
            }
        }
    }

    /// Sends what the row's device was last told, to whoever has the row.
    fn say_device(&mut self, key: RowKey) {
        let Some(mut row) = self.rows.get(&key).cloned() else { return };
        if row.a.as_mut().is_some_and(|(_, image)| self.encoders.tell_device(&key, image)) {
            self.set_device_row(key, row);
        }
    }

    /// A row whose device the host itself moved: it goes where a script's change of the row goes.
    fn set_device_row(&mut self, key: RowKey, row: Row) {
        let beside = self.encoders.interactable() && (self.routed_consoles.contains(&key) || !self.rows.is_listed(&key));
        if !self.rows.set(key, row.clone()) {
            return;
        }
        if let Some((mission_host, queue)) = self.interaction_link.as_ref().filter(|_| beside) {
            public_row_links().route_row(*mission_host, Arc::as_ptr(queue) as usize, key, &row);
        }
        if let Some(a) = self.ambient.as_ref() {
            public_row_links().route_row(a.route, a.owner, key, &row);
        }
    }

    /// `D1_AH_SCRIPTS_OBJECT_STATES`: a safe zone's report (B `0x8080077E`: `+0` the objects inside, `+4` those there are)
    /// and a player monitor's (B `0x808005C3`: `+0` somebody is inside, `+1` everybody is), on a change.
    fn on_zones(&mut self, rows: &[crate::sense::RowStateSense]) {
        use crate::row_encoders::{KIND_PLAYER_MONITOR, KIND_SAFE_ZONE};
        if !self.object_states {
            return;
        }
        for r in rows {
            let says = match r.kind {
                KIND_SAFE_ZONE => r.image.get(0..4).map(|b| i32::from_le_bytes(b.try_into().unwrap()).max(0)),
                KIND_PLAYER_MONITOR => r.image.get(1).map(|b| i32::from(b & 1)),
                _ => None,
            };
            let (Some(says), Some(run)) = (says, self.run.as_mut()) else { continue };
            let key = RowKey { group: r.group, kind: r.kind, index: r.index };
            if run.reports.zones.insert(key, says).unwrap_or(0) == says {
                continue;
            }
            let bundle = run.activity.bundle_of(r.group);
            self.send(match r.kind {
                KIND_SAFE_ZONE => HostMsg::SafeZone { bundle, type_index: r.index, inside: says },
                _ => HostMsg::MonitorAll { bundle, type_index: r.index, all: says == 1 },
            });
        }
    }

    fn on_sense_with(&mut self, counts: &[crate::sense::SquadCount], squads: &[SquadSense], player_monitor: bool) {
        let Some(run) = self.run.as_ref() else { return };
        if let Some(status) = self.status.as_mut() {
            for c in counts.iter().filter(|c| c.kind == 1 && c.live >= 0) {
                status.set_squad_alive(
                    crate::status_file::Ref::new(run.activity.bundle_of(c.group), c.kind, c.index),
                    c.live as u32,
                );
            }
        }
        // A squad whose own counts are known (on_squad_tallies) has sent its true count already.
        let told = |c: &crate::sense::SquadCount| {
            let key = RowKey { group: c.group, kind: c.kind, index: c.index };
            run.reports.tallies.contains_key(&key) && self.encoders.squad_wire(&key).is_some_and(|w| w.cells.iter().any(|n| *n > 0))
        };
        let mut out: Vec<HostMsg> = counts
            .iter()
            .filter(|c| c.kind == 1 && c.live >= 0 && !told(c))
            .map(|c| HostMsg::SquadAlive { bundle: run.activity.bundle_of(c.group), type_index: c.index, count: c.live })
            .collect();
        // What the states mean in play is not established (notes/ps4-sensor-sense.md): they are logged below, and sent on as
        // `squad_state`; the sidecar uses them only for a squad that never reports a live count.
        out.extend(squads.iter().map(|s| HostMsg::SquadState { bundle: run.activity.bundle_of(s.group), type_index: s.index, state: s.state }));
        if player_monitor {
            let run = self.run.as_mut().expect("checked above");
            for c in counts.iter().filter(|c| c.kind == crate::sense::PLAYER_MONITOR_KIND) {
                let new = c.live.max(0) as u32;
                let old = run.monitor_counts.insert((c.group, c.index), new);
                if old == Some(new) {
                    continue;
                }
                if c.live < 0 {
                    tracing::warn!("script bridge: player monitor {:#x}/0x1c/{} reported count {}; taken as 0", c.group, c.index, c.live);
                }
                tracing::info!(
                    "⭐ script bridge: player monitor {:#x}/0x1c/{} count {} -> {}",
                    c.group, c.index, old.unwrap_or(0), new
                );
                out.push(HostMsg::PlayerMonitor { bundle: run.activity.bundle_of(c.group), type_index: c.index, count: new });
            }
        }
        for s in squads {
            tracing::info!("squad {:#010x}/0x1/{} sense state {} flag {}", s.group, s.index, s.state, s.flag);
        }
        for m in out {
            self.send(m);
        }
    }

    fn join(&mut self, activity_index: u16, now: Instant) {
        let known = self.config.activities.contains_key(&activity_index);
        // A patrol somebody began without scripts stays so for all who come to it.
        let activity = self.config.scripted(activity_index).filter(|_| self.unready != Some(activity_index) || !self.rows.split_authority());
        let Some(activity) = activity.cloned() else {
            self.unready = known.then_some(activity_index);
            if known {
                tracing::warn!("⚠ script bridge: patrol {activity_index} starts without its beacons: its world's export is not there yet");
            }
            if let Some(old) = self.run.take() {
                tracing::info!("script bridge: activity {activity_index} is not scripted; {} stops", old.activity.activity);
                self.stop_run(old, now);
            }
            return;
        };
        self.unready = None;
        self.begin_run(activity, activity_index, now);
    }

    /// Start (or restart) the run of `activity`: its list loaded, its sidecar due.
    fn begin_run(&mut self, activity: ScriptedActivity, activity_index: u16, now: Instant) {
        if let Some(run) = self.run.as_ref() {
            if run.activity.index == activity_index && run.halted.is_none() {
                // The same world joined again: the client set its world up again, so every row
                // goes out once more, with its current value. A run that has ended is not
                // started again either (issue 2131): the list carries its ended lifetime (7),
                // so one who joins while somebody is still inside is told the activity is over
                // and goes back to orbit. Once the last one has left, or should have
                // (`shared_scripts::STRAGGLER`), a launch makes a new one.
                tracing::info!(
                    "script bridge: {} joined again{}; the full list goes out again",
                    activity.activity,
                    if run.ended { " to a run that has ended" } else { "" }
                );
                self.name_later_players();
                self.rows.request_full();
                return;
            }
        }
        if let Some(old) = self.run.take() {
            self.stop_run(old, now);
        }
        // A new run starts with none of the last one's consoles.
        self.routed_consoles.clear();
        if let Some((mh, q)) = self.interaction_link.as_ref() {
            public_row_links().forget_if(*mh, Arc::as_ptr(q) as usize);
        }
        // That may have dropped the fireteam's size with it: the next join tells it again.
        self.party_told = None;
        self.wipe = None;
        self.restart = None;
        self.rows.restart_generation(self.config.gen);
        self.phase_placed.clear();
        self.wipe_armed = false;
        self.wipe_dead = 0;
        self.dead_players.clear();
        self.wipe_pin = None;
        self.wipe_light = None;
        self.encounters = 0;
        self.pair_phase = None;
        let start = activity.start;
        let first = activity.initial_lifetime();
        let mut rows = activity.rows.clone();
        let armed = live_trigger_defaults(&mut rows);
        if armed > 0 {
            tracing::info!("⭐ script bridge: {armed} player triggers in the world's list go out enabled at arming 0, as live (F36)");
        }
        let authority = Self::personalise(
            &mut rows,
            activity.authority.clone(),
            activity.players_group(),
            self.players.last(),
            self.world_bubbles,
            activity.team,
            &activity.world,
        );
        // F54: a Guardian who starts the activity unarmed is served unarmed (D1_AH_UNARMED_UNTIL_PHASE).
        if unarmed_until(activity_index).is_some() {
            let (group, first) = (activity.players_group(), players_0_row(rows.iter().map(|(k, _)| k), activity.players_group(), &activity.world));
            for (k, r) in rows.iter_mut() {
                if k.group == group && k.kind == crate::row_encoders::KIND_PLAYER_BUNDLE
                    && k.index == first
                {
                    if let Some((_, image)) = r.a.as_mut() {
                        set_bundle_armed(image, false);
                        tracing::info!("⭐ script bridge: the player bundle {k} goes out unarmed (+8, +9 = 0) until the scripts arm it (F54)");
                    }
                }
            }
        }
        rows.push((activity.lifetime, self.lifetime_row(first, None, None, None)));
        self.rows.load_world(rows, authority);
        self.encoders.reset();
        if self.encoders.for_activity(u32::from(activity_index)) {
            tracing::info!("script bridge: activity {activity_index}: objectives go out without their nav point (#805; D1_AH_OBJECTIVE_NO_NAV / _ACTIVITIES)");
        }
        let here = self.encoders.rows_hold(u32::from(activity_index));
        self.in_public.clear();
        self.entrances.clear();
        (self.object_states, self.hard_wipe) = (self.rows_wanted.0 && here, self.rows_wanted.1 && here);
        self.encoders.set_hard_wipe(self.hard_wipe);
        // A patrol's collect missions are its enemies' drops.
        self.encoders.patrol_loot = self.config.patrols.is_some() && activity.activity.contains("patrol");
        self.in_flight = None;
        tracing::info!(
            "⭐ script bridge: activity {activity_index} is {} ({} rows, {} with values, lifetime {first}{}); starting its sidecar",
            activity.activity,
            activity.rows.len() + 1,
            activity.rows.iter().filter(|(_, r)| r.a.is_some() || r.b.is_some()).count() + 1,
            start.map(|s| format!(", start slice set {s}")).unwrap_or_default()
        );
        if activity.mission_list.is_some() {
            tracing::info!(
                "⭐ script bridge: {}: mission host list = globals + private shared rows ({} rows) (D1_AH_SCRIPTS_PUBLIC_START_LIST)",
                activity.activity,
                activity.rows.len() + 1
            );
        }
        self.run = Some(Run {
            lifetime_state: first,
            activity,
            link: None,
            attempts: 0,
            retry_at: Some(now),
            loaded: false,
            stand_in: false,
            started: false,
            started_at: None,
            halted: None,
            monitor_counts: HashMap::new(),
            ghosts_wait: Default::default(),
            last_tick: None,
            ticks_out: 0,
            mission_phase: None,
            respawn_point: None,
            quarantine: None,
            complete: false,
            ended: false,
            ended_at: None,
            rewarded: false,
            current_slice: None,
            reported_slice: None,
            client_set: None,
            loot_announced: Default::default(),
            special_weapon_granted: false,
            score: HashMap::new(),
            score_unattributed_logged: false,
            score_sent_at: None,
            board_at: None,
            elders: None,
            board_page: crate::scoreboard_rows::NONE_HASH,
            board_missing_logged: false,
            own_rules: self.own_rules,
            board_items: None,
            device_arming: Vec::new(),
            device_orders: Vec::new(),
            devices_armed: Default::default(),
            activity_flags: Vec::new(),
            player_flags: HashMap::new(),
            unsupported: Default::default(),
            lifetime_unsent: false,
            start_ramp: 0,
            ramp_armed_at: None,
            ramp_done: false,
            ramp_swallow_logged: false,
            lifetime_sent: None,
            wire_disagreed: false,
            held: VecDeque::new(),
            whereabouts: Default::default(),
            way: Default::default(),
            areas_sent: None,
            list_slice: start,
            members_in: Vec::new(),
            public_slice_logged: Vec::new(),
            phase_slice: None,
            phase_region: None,
            pending_skip: None,
            loot_materials: Default::default(),
            wiped: false,
            start_relisted: false,
            reports: RowReports::default(),
            full_at: None,
            last_full_at: None,
            sensed_at: None,
            list_answers: Default::default(),
            resent_to: Default::default(),
            list_retries: 0,
            row_trackers: HashMap::new(),
            row_first_at: HashMap::new(),
            row_sense_at: None,
            ready_keys: Vec::new(),
            ready_by_sense: false,
            start_held_logged: false,
            believed_slice: self.served_start.or(start),
            host_moved: None,
            left_start_by_target: None,
            targeted_start: false,
            move_reached: false,
            cine_set: None,
            moved_in: None,
            phase_now: None,
            wrath_final_room: false,
            wrath_claims: Default::default(),
            before_start: VecDeque::new(),
            arrival: None,
            arrival_in: Default::default(),
            arrival_answers: Default::default(),
            replay: None,
            resumed: false,
        });
        self.going_on_begins(now);
    }

    fn stop_run(&mut self, mut run: Run, _now: Instant) {
        self.record_ends();
        if let Some(link) = run.link.as_mut() {
            let _ = link.send(&HostMsg::End);
        }
        if run.started && !run.ended {
            self.reward(&mut run, ActivityOutcome::Abandoned);
        }
    }

    /// The player whose message comes next (see `count_reports`).
    pub fn set_reporter(&mut self, key: Option<[u8; 8]>) {
        self.reporter = key;
    }

    /// How long ago its run ended.
    pub fn over_for(&self, now: Instant) -> Option<Duration> {
        self.run.as_ref().and_then(|r| r.ended_at).map(|at| now.saturating_duration_since(at))
    }

    /// The run that ended is done with: the next join starts a new one.
    pub fn forget_run(&mut self, now: Instant) {
        if let Some(old) = self.run.take() {
            self.stop_run(old, now);
        }
    }

    /// Whether one client alone uses this bridge now; a frame goes to every client that does.
    pub fn set_alone(&mut self, alone: bool) {
        self.alone = alone;
    }

    /// `via_public`: the image came from a public instance's connection
    /// (`D1_AH_SCRIPTS_PUBLIC_INCIDENTS`); its interactions are already forwarded by that instance.
    fn on_incidents(&mut self, image: &[u8], via_public: bool, now: Instant) {
        if self.run.is_none() {
            return;
        }
        let Some(n) = image.get(0..4).map(|b| u32::from_le_bytes(b.try_into().unwrap())) else { return };
        let mut counts = pve_counts(&self.config.incidents, image, n);
        // A guest's death is not a member's: it counts for nobody's score and for no wipe.
        let guest = |k: Option<[u8; 8]>| k.is_some_and(|k| self.is_guest(k));
        let (guest_died, guest_stands) = (guest(crate::state::incident_victim(image)), guest(crate::state::incident_spawned(image)));
        if guest_died {
            counts.deaths = 0;
        }
        let a_bots = crate::state::is_a_bots(image);
        if a_bots {
            counts.orbs_created = 0;
        }
        let body = image.get(0xD8..).unwrap_or(&[]);
        if counts.orbs_created > 0 && body.iter().any(|b| *b != 0) {
            if self.orb_reports.iter().any(|b| b == body) {
                return; // the same report on another of the client's connections
            }
            self.orb_reports.truncate(31);
            self.orb_reports.push_front(body.to_vec());
        }
        if self.scoreboard {
            self.count_reports(image, &counts);
        }
        self.enemy_kills(image, counts.kills);
        self.elders_points(image, &counts);
        if counts.deaths > 0 {
            self.member_died(crate::state::incident_victim(image));
        }
        if !a_bots {
            self.medals(image, n);
            self.patrol_deed(image, n, counts.orbs_created);
        }
        self.mission_dropped(image, n);
        if self.hard_wipe {
            let ids: Vec<u32> = (0..n.min(8) as usize)
                .filter_map(|k| image.get(4 + 4 * k..8 + 4 * k).map(|b| u32::from_le_bytes(b.try_into().unwrap())))
                .collect();
            self.wipe_image(
                !guest_died && ids.contains(&known::PLAYER_DIED.index),
                !guest_stands && ids.iter().any(|&t| t == known::PLAYER_SPAWNED.index || t == INCIDENT_PLAYER_RESURRECTED),
                now,
            );
        }
        let mut gathered = false;
        for k in 0..n.min(8) as usize {
            let Some(t) = image.get(4 + 4 * k..8 + 4 * k).map(|b| u32::from_le_bytes(b.try_into().unwrap())) else { break };
            if let Some(status) = self.status.as_mut() {
                status.note_incident(t, self.config.incidents.name(t), Instant::now());
            }
            if t == known::TUTORIAL_WEAPON_SPECIAL.index {
                self.tutorial_special_weapon();
            }
            if self.chests.contains(&t) {
                tracing::info!(
                    "⭐ script bridge: a chest was opened (incident {t}{}); every member's run is told",
                    if via_public { ", on a public area's connection" } else { "" }
                );
                self.framework_events.push(crate::encounter_framework::Event::ChestOpened(t));
            }
            if self.config.incidents.payload_selector(t) == Some(INCIDENT_ABOUT_A_PLAYER) {
                if let Some((key, record)) = crate::state::incident_player(image).zip(crate::state::incident_player_record(image)) {
                    if self.label_of(key).is_some() {
                        self.player_records.insert(key, record);
                    }
                }
            }
            if t == known::PLAYER_TRIGGER.index {
                if let Some((group, kind, index)) = crate::state::trigger_report(image) {
                    let key = RowKey { group, kind, index: index as i16 };
                    self.trigger_told.insert(key, self.rows.client_tick(now));
                    self.devices_triggered(key);
                }
            }
            if t == crate::state::INCIDENT_CAPTURE {
                self.zone_captured();
            }
            if t == crate::state::INCIDENT_INTERACTION && !via_public && self.encoders.interactable() {
                let hash = crate::state::interaction_identifier(image);
                let key = crate::state::incident_player(image).and_then(|k| self.label_of(k));
                let at = crate::state::interaction_place(image);
                if hash.is_some() || at.is_some() {
                    tracing::info!("⭐ script bridge: interaction {:#010x} at {at:?} by {key:?} (incident {t}) → scripts", hash.unwrap_or(0));
                    let class = self.class_of(key.as_deref());
                    self.send(HostMsg::Interaction { names: hash.into_iter().collect(), key, at, class });
                }
            }
            if t == known::GATHER_MATERIAL.index || t == known::GATHER_QUEST_ITEM.index {
                if let Some(materials) = self.gathered(t, image) {
                    // Once per message: a chain naming both candidates is one pickup.
                    if !gathered && !(self.patrol_run() && self.pickup_again(image, via_public)) {
                        gathered = true;
                        self.send(HostMsg::Loot { materials });
                    }
                    continue;
                }
            }
            let msg = self.translate_incident(t, image);
            match msg {
                Some(m @ HostMsg::CinematicSkipped { .. }) if self.skip_stop && self.present().count() == 1 => self.hold_skip(m, now),
                Some(m @ HostMsg::CinematicSkipped { .. }) if self.skip_stop => {
                    tracing::debug!("script bridge: {} players: the skip goes to the scripts at once (D1_AH_SCRIPTS_SKIP_STOP)", self.present().count());
                    self.send(m);
                }
                Some(m) => {
                    if let HostMsg::CinematicFinished { bundle, type_index, .. } = &m {
                        let held = self.run.as_ref().and_then(|r| r.pending_skip.as_ref()).is_some_and(|(_, row, _)| *row == (*bundle, *type_index));
                        if held {
                            // The scripts see what they see today after a skip: the skip itself.
                            if let Some((skipped, _, _)) = self.run.as_mut().and_then(|r| r.pending_skip.take()) {
                                tracing::info!("⭐ script bridge: the client's 891 after the skip; the scripts continue (D1_AH_SCRIPTS_SKIP_STOP)");
                                self.send(skipped);
                            }
                            continue;
                        }
                    }
                    self.send(m);
                }
                None => {}
            }
        }
    }

    /// The enabled loot materials a pickup incident's body holds. The whole body is logged: which
    /// incident the client sends, and where the material sits in it, is not yet seen in game.
    fn gathered(&self, t: u32, image: &[u8]) -> Option<Vec<u32>> {
        let run = self.run.as_ref().filter(|r| !r.loot_materials.is_empty())?;
        let len = image.get(0xD4..0xD8).map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()) as usize);
        let body: String = image.iter().skip(0xD8).take(len.min(500)).map(|b| format!("{b:02x}")).collect();
        tracing::info!("⭐ script bridge: pickup incident {t}, body {body}");
        let materials: Vec<u32> = run.loot_materials.values().copied().filter(|m| crate::state::body_holds(image, *m)).collect();
        (!materials.is_empty()).then_some(materials)
    }

    /// On a patrol: whether a client's other connection (the mission host's or its public area's) already brought this pickup:
    /// the same body.
    // shortcut: kill reports come on both, seen in game; for pickups it is taken to be so, and their bodies to be the same then
    fn pickup_again(&mut self, image: &[u8], via_public: bool) -> bool {
        let body = image.get(0xD8..).unwrap_or(&[]).to_vec();
        if let Some(at) = self.pickups.iter().position(|(public, b)| *public != via_public && *b == body) {
            self.pickups.remove(at);
            return true;
        }
        self.pickups.truncate(31);
        self.pickups.push_front((via_public, body));
        false
    }

    /// `D1_AH_SCRIPTS_SKIP_STOP`: the client skipped a cinematic. As in A Guardian Rises, the host
    /// first writes the cinematic's stop row (the client ends the cinematic and reports 891); the
    /// `cinematic_skipped` waits for it, or for [`SKIP_STOP_WAIT`].
    fn hold_skip(&mut self, msg: HostMsg, now: Instant) {
        let HostMsg::CinematicSkipped { bundle, type_index, .. } = &msg else { return };
        let row = (*bundle, *type_index);
        let Some(run) = self.run.as_mut() else { return };
        if run.pending_skip.is_some() {
            tracing::debug!("script bridge: a second skip while one waits for the client's 891; ignored (D1_AH_SCRIPTS_SKIP_STOP)");
            return;
        }
        run.pending_skip = Some((msg.clone(), row, now + SKIP_STOP_WAIT));
        // The stop is the change a sidecar's `{kind: "cinematic", state: {}}` would make.
        self.apply_change(
            ItemChange {
                item: ItemRef { bundle: row.0, type_id: crate::row_encoders::KIND_CINEMATIC, type_index: row.1 },
                kind: "cinematic".into(),
                state: serde_json::json!({}),
                initial: false,
                wire: None,
            },
            now,
        );
        tracing::info!(
            "⭐ script bridge: cinematic {:#010x}/{} skipped → stop row sent; waiting for the client's 891 (D1_AH_SCRIPTS_SKIP_STOP)",
            row.0,
            row.1
        );
    }

    /// `D1_AH_SCRIPTS_SKIP_STOP`: no 891 in time: the scripts move on as without the knob.
    fn skip_due(&mut self, now: Instant) {
        let due = self.run.as_ref().and_then(|r| r.pending_skip.as_ref()).is_some_and(|(_, _, at)| now >= *at);
        if !due {
            return;
        }
        if let Some((msg, row, _)) = self.run.as_mut().and_then(|r| r.pending_skip.take()) {
            tracing::warn!(
                "script bridge: no 891 for skipped cinematic {:#010x}/{} within {:?}; the scripts continue (D1_AH_SCRIPTS_SKIP_STOP)",
                row.0,
                row.1,
                SKIP_STOP_WAIT
            );
            self.send(msg);
        }
    }

    /// `D1_AH_SCRIPTS_INTERACTABLE`: register this bridge under its host id in the process-wide
    /// link (re-registering if the id changed) and pass on what public instances delivered.
    fn link_interactions(&mut self) {
        if !self.encoders.interactable() || self.host_id == 0 {
            return;
        }
        if self.interaction_link.as_ref().is_none_or(|(id, _)| *id != self.host_id) {
            let queue = InteractionQueue::default();
            if let Some((old, q)) = self.interaction_link.take() {
                interaction_links().remove_if_same(old, &q);
            }
            interaction_links().insert(self.host_id, &queue);
            self.interaction_link = Some((self.host_id, queue));
        }
        let reports: Vec<PublicInteraction> = match self.interaction_link.as_ref() {
            Some((_, q)) => q.lock().unwrap_or_else(|e| e.into_inner()).drain(..).collect(),
            None => return,
        };
        let wrath = self.run.as_ref().is_some_and(|r| r.activity.activity == "raid_promise");
        for report in reports {
            if wrath {
                let key = report.player.and_then(|id| self.label_of(id));
                let class = self.class_of(key.as_deref());
                self.send(HostMsg::Interaction { names: report.hash.into_iter().collect(), key, at: report.at, class });
            } else if let Some(hash) = report.hash {
                self.send(HostMsg::Interaction { names: vec![hash], key: None, at: None, class: None });
            }
        }
    }

    /// `D1_AH_SCRIPTS_PUBLIC_INCIDENTS`: register this bridge's incident queue under its host id
    /// (re-registering if the id changed) and handle what public instances delivered.
    fn link_incidents(&mut self, now: Instant) {
        if !self.public_incidents || self.host_id == 0 {
            return;
        }
        if self.incident_link.as_ref().is_none_or(|(id, _)| *id != self.host_id) {
            let queue = IncidentQueue::default();
            if let Some((old, q)) = self.incident_link.take() {
                interaction_links().remove_incidents_if_same(old, &q);
            }
            interaction_links().insert_incidents(self.host_id, &queue);
            self.incident_link = Some((self.host_id, queue));
        }
        let images: Vec<(Vec<u8>, Option<[u8; 8]>)> = match self.incident_link.as_ref() {
            Some((_, q)) => q.lock().unwrap_or_else(|e| e.into_inner()).drain(..).collect(),
            None => return,
        };
        let own = self.reporter;
        for (image, from) in images {
            self.reporter = from;
            self.on_incidents(&image, true, now);
        }
        self.reporter = own;
    }

    /// `D1_AH_SCRIPTS_PUBLIC_SENSE`: register this bridge's sense queue under its host id
    /// (re-registering if the id changed) and take what public instances delivered as this
    /// connection's own counts.
    fn link_senses(&mut self) {
        if !self.public_sense || self.host_id == 0 {
            return;
        }
        if self.sense_link.as_ref().is_none_or(|(id, _)| *id != self.host_id) {
            let queue = SenseQueue::default();
            if let Some((old, q)) = self.sense_link.take() {
                interaction_links().remove_senses_if_same(old, &q);
            }
            interaction_links().insert_senses(self.host_id, &queue);
            self.sense_link = Some((self.host_id, queue));
        }
        let updates: Vec<SenseParcel> = match self.sense_link.as_ref() {
            Some((_, q)) => q.lock().unwrap_or_else(|e| e.into_inner()).drain(..).collect(),
            None => return,
        };
        for (counts, squads, tallies, rows) in updates {
            self.on_squad_tallies(&tallies);
            self.on_sense(&counts, &squads);
            self.on_row_states(&rows);
        }
    }

    /// The joined player a kill chain names as the killer.
    fn killer(&self, image: &[u8]) -> Option<&CharacterRef> {
        let key = crate::state::kill_credit(image);
        self.players.iter().find(|c| key.is_some() && crate::scoreboard_rows::native_identity(&c.identity) == key)
    }

    /// `D1_AH_SCRIPTS_SCOREBOARD`: one udt 18 chain's kills and deaths, by the Crucible driver's
    /// classification: a kill for the player it names as the killer ([`crate::state::kill_credit`]), a death
    /// for the player it names as dead, or who sent it; and every other column
    /// the report says something of ([`crate::scoreboard_rows::also_counts`]).
    fn count_reports(&mut self, image: &[u8], counts: &MissionScore) {
        // From a wipe's reset list until the wipe is over the reports are the old attempt's (a dead client's
        // comes 0.2 to 0.5 s after the list): the live board, which has started again, takes none.
        if self.wipe.is_some_and(|w| w.step > 1) && self.run.as_ref().is_some_and(|r| self.board_live(r.activity.index)) {
            return;
        }
        let MissionScore { kills, deaths, orbs_created, .. } = *counts;
        if !crate::state::is_a_bots(image) {
            let sender = self.players.first().filter(|_| self.players.len() == 1).and_then(|c| crate::scoreboard_rows::native_identity(&c.identity)).or(self.reporter);
            let killer = crate::state::kill_credit(image).map(u64::from_be_bytes);
            let heard = crate::pvp_objectives::Heard { killer, ..crate::pvp_objectives::Heard::read(image, &self.config.incidents) };
            for (who, stat) in crate::scoreboard_rows::also_counts(&heard, kills > 0, sender.map(u64::from_be_bytes)) {
                let who = who.to_be_bytes();
                let here = self.players.iter().any(|c| crate::scoreboard_rows::native_identity(&c.identity) == Some(who));
                if let Some(run) = self.run.as_mut().filter(|_| here) {
                    *run.score.entry(who).or_default().more.entry(stat).or_default() += 1;
                }
            }
        }
        if kills > 0 {
            let killer = self.killer(image).and_then(|c| crate::scoreboard_rows::native_identity(&c.identity));
            if let (Some(killer), Some(run)) = (killer, self.run.as_mut()) {
                run.score.entry(killer).or_default().kills += kills;
            }
        }
        if deaths == 0 && orbs_created == 0 {
            return;
        }
        let joined = self.players.len();
        let only = self.players.first().filter(|_| joined == 1).and_then(|c| crate::scoreboard_rows::native_identity(&c.identity));
        let died = crate::state::incident_victim(image).filter(|v| deaths > 0 && self.players.iter().any(|c| crate::scoreboard_rows::native_identity(&c.identity) == Some(*v)));
        let Some(run) = self.run.as_mut() else { return };
        let Some(key) = died.or(only).or(self.reporter) else {
            if !std::mem::replace(&mut run.score_unattributed_logged, true) {
                tracing::info!(
                    "script bridge: scoreboard: a kill/death report with {joined} players joined names no sender; not counted (D1_AH_SCRIPTS_SCOREBOARD)"
                );
            }
            return;
        };
        let score = run.score.entry(key).or_default();
        score.deaths += deaths;
        score.orbs_created += orbs_created;
    }

    /// One udt 18 chain from a PvE activity's client: its kills (the Crucible driver's
    /// classification: a chain with `player_died` is the player's own death, not a kill) go to the
    /// rewards for the character of the player it names as the killer (`D1_KILL_XP`, in the forwarder). A Crucible activity has
    /// no scripted run here: `on_incidents` returned already.
    fn enemy_kills(&mut self, image: &[u8], kills: u32) {
        if kills == 0 {
            return;
        }
        let Some(killer) = self.killer(image) else { return };
        // A patrol's kills are paid by the connections (`ActivityInstance::counts_kills`); its missions count them here.
        if self.run.as_ref().is_some_and(|r| r.activity.activity.contains("patrol")) {
            let key = player_key(killer);
            let report = (key.clone(), crate::state::incident_serial(image));
            if report.1.is_some() && self.patrol_kills.contains(&report) {
                return; // the same report on another of the client's connections
            }
            self.patrol_kills.truncate(31);
            self.patrol_kills.push_front(report);
            self.send(HostMsg::Kill { key, count: kills });
            if crate::reward_forward::kill_words(&crate::state::kill_facts(image)).contains(&"precision") {
                self.send(HostMsg::Deed { what: "precision".into(), count: kills });
            }
            return;
        }
        pay_kills(&self.rewards, killer, kills, &crate::state::kill_facts(image));
        // shortcut: only the reporting player's own kills drop, a teammate's client numbers its reports by itself; when a two-player capture shows the rule
        if self.reporter.or_else(|| crate::state::incident_sender(image)) == crate::state::kill_credit(image) {
            drop_for_kill(&self.rewards, killer, image);
        }
    }

    /// The Challenge of the Elders' points for one report: a kill counts from its own player's client, as a drop does.
    fn elders_points(&mut self, image: &[u8], counts: &MissionScore) {
        let own = self.reporter.or_else(|| crate::state::incident_sender(image)) == crate::state::kill_credit(image);
        let by_member = counts.kills > 0 && own && self.killer(image).is_some();
        let Some(run) = self.run.as_mut() else { return };
        let Some(score) = run.elders.as_mut() else { return };
        if by_member {
            let week = crate::elders_score::week(d1_bap::modifier_weeks::now());
            score.kill(&crate::reward_forward::kill_words(&crate::state::kill_facts(image)), week);
        }
        score.orbs(counts.orbs_created);
    }

    /// `victim` of the members, or who sent the report if it names nobody, died: what has to be done in one life begins again.
    fn member_died(&self, victim: Option<[u8; 8]>) {
        let Some(key) = victim.or(self.reporter) else { return };
        let Some(who) = self.players.iter().find(|c| crate::scoreboard_rows::native_identity(&c.identity) == Some(key)) else { return };
        tell_death(&self.rewards, who);
    }

    /// The medals and Orbs in one report, for the player who sent it: each client reports its own player's.
    fn medals(&self, image: &[u8], n: u32) {
        let reporter = self.reporter.or_else(|| crate::state::incident_sender(image));
        let Some(who) = self.players.iter().find(|c| self.players.len() == 1 || reporter.is_some() && crate::scoreboard_rows::native_identity(&c.identity) == reporter) else { return };
        for name in medal_names(&self.config.incidents, image, n) {
            let orbs = format!("orb:{}", crate::state::incident_orbs(image));
            let name = if name == "orb" { &orbs } else { name };
            if let Ok(mut rewards) = self.rewards.lock() {
                if let Err(e) = rewards.medal(who, name, 0) {
                    tracing::warn!("medal {name} for {who:?}: {e}");
                }
            }
        }
    }

    /// On a patrol: what else than kills its missions count ([`HostMsg::Deed`]). A report that comes on a second connection has
    /// the same body, and is not told again.
    fn patrol_deed(&mut self, image: &[u8], n: u32, orbs: u32) {
        if !self.run.as_ref().is_some_and(|r| r.activity.activity.contains("patrol")) {
            return;
        }
        let ids: Vec<u32> = (0..n.min(8) as usize).filter_map(|k| Some(u32::from_le_bytes(image.get(4 + 4 * k..8 + 4 * k)?.try_into().ok()?))).collect();
        let deeds = [("emote", u32::from(ids.contains(&known::EMOTE.index))), ("gather", u32::from(ids.contains(&known::GATHER_MATERIAL.index))), ("orb", orbs)];
        if deeds.iter().all(|(_, count)| *count == 0) {
            return;
        }
        let body = image.get(0xD8..).unwrap_or(&[]).to_vec();
        if self.patrol_deeds.contains(&body) {
            return;
        }
        self.patrol_deeds.truncate(31);
        self.patrol_deeds.push_front(body);
        for (what, count) in deeds.into_iter().filter(|(_, count)| *count > 0) {
            self.send(HostMsg::Deed { what: what.into(), count });
        }
    }

    /// On a patrol, the client's own incident for its player's Abandon of the objective ([`OBJECTIVE_DROPPED`]): the scripts end
    /// the mission. Otherwise the beacons, off while one runs, would stay off.
    fn mission_dropped(&mut self, image: &[u8], n: u32) {
        let Some(id) = self.config.incidents.index_of(OBJECTIVE_DROPPED) else { return };
        let named = (0..n.min(8) as usize).any(|k| image.get(4 + 4 * k..8 + 4 * k).is_some_and(|b| b == id.to_le_bytes()));
        if named && self.run.as_ref().is_some_and(|r| r.activity.activity.contains("patrol")) {
            tracing::info!("⭐ script bridge: a member dropped the patrol mission (incident {id})");
            self.send(HostMsg::MissionDropped {});
        }
    }

    /// F49: the client opened the loot cache. Each player's class special weapon is granted once a
    /// run (the cache is one object; a second report is the same opening).
    fn tutorial_special_weapon(&mut self) {
        let Some(run) = self.run.as_mut() else { return };
        if std::mem::replace(&mut run.special_weapon_granted, true) {
            tracing::info!("script bridge: tutorial_weapon_special again: already granted this run");
            return;
        }
        grant_special_weapon(&self.rewards, &self.players);
    }

    /// F52: a reported player trigger arms the props its rules name, `order` x 0.2 s apart.
    fn devices_triggered(&mut self, trigger: RowKey) {
        let Some(run) = self.run.as_mut() else { return };
        let now = Instant::now();
        let mut queued = 0;
        for r in self.config.device_rules.iter().filter(|r| r.activity == run.activity.index && r.trigger == trigger) {
            if !run.devices_armed.contains(&r.object) && !run.device_arming.iter().any(|(_, k)| *k == r.object) {
                run.device_arming.push((now + Duration::from_millis(200 * u64::from(r.order)), r.object));
                queued += 1;
            }
        }
        if queued > 0 {
            tracing::info!("⭐ script bridge: trigger {trigger} reported: {queued} props arm, 0.2 s apart, as the live host's tripwires (F52)");
        }
    }

    /// The scoreboard is kept up to date all the way through (the wipe screen lists every Guardian's numbers from
    /// it) only in an activity `D1_AH_SCRIPTS_ROWS_ACTIVITIES` names; elsewhere it goes out at the completion.
    fn board_live(&self, activity: u16) -> bool {
        self.scoreboard && self.is_raid(activity)
    }

    /// `D1_AH_SCRIPTS_ROWS_ACTIVITIES` names it.
    fn is_raid(&self, activity: u16) -> bool {
        // An empty list holds for every activity, this one included, but names none.
        self.encoders.rows_here(u32::from(activity)) && !self.encoders.rows_here(u32::MAX)
    }

    /// A raid under its own rules runs (`D1_AH_OWN_RULES`): whoever dies in its darkness stays down until revived, and after a
    /// wipe the client stands its player up only with the restart's last step.
    pub fn raid_rules(&self) -> bool {
        self.own_rules && self.run.as_ref().is_some_and(|r| self.is_raid(r.activity.index))
    }

    /// How long after the wipe's lifetime 3 a respawn is waited for, in deciseconds: a raid's longer screen comes on top.
    fn respawn_deadline(&self) -> u32 {
        WIPE_RESPAWN_DEADLINE + if self.raid_rules() { RAID_SCREEN_MORE } else { 0 }
    }

    /// The live board, looked at twice a second, so that a burst of kills is one row for everybody; an unchanged
    /// one is not sent again. From the completion on the row is the completion's, with its rewards.
    fn board_due(&mut self, now: Instant) {
        if !self.run.as_ref().is_some_and(|r| self.board_live(r.activity.index)) {
            return;
        }
        let Some(run) = self.run.as_mut() else { return };
        if run.complete || run.ended || run.lifetime_state >= 7 || run.board_at.is_some_and(|at| now < at) {
            return;
        }
        run.board_at = Some(now + Duration::from_millis(500));
        Self::send_scoreboard(&mut self.rows, run, &self.players, Some(&self.left_players), now);
    }

    /// The ACTIVITY REWARDS screen shows what each player's grant gave: the board went out at the completion with no
    /// items, and goes again once the store has named them, as the original's did (~3 s after lifetime 6 in private
    /// captures of build 51539, ~27 s before lifetime 7). Looked at once a second, for 18 s; each player's item goes out
    /// as soon as it is there, so one who got none holds nobody up.
    fn board_items_due(&mut self, now: Instant) {
        let Some(run) = self.run.as_mut() else { return };
        let Some(board) = run.board_items.as_mut() else { return };
        let until = *board.until.get_or_insert(now + Duration::from_secs(18));
        if board.next.is_some_and(|next| now < next) {
            return;
        }
        board.next = Some(now + Duration::from_secs(1));
        if now >= until || run.lifetime_state >= 7 {
            run.board_items = None;
            return;
        }
        let text = self.granted.as_ref().and_then(|p| std::fs::read_to_string(p).ok()).unwrap_or_default();
        let fresh: Vec<&str> = text.lines().filter(|l| !board.seen.contains(*l)).collect();
        let hashes = [grant_hash(self.launched_playlist, run.activity.hash), run.activity.hash];
        let mut items = Vec::new();
        for c in &self.players {
            let (Some(id), Ok(word)) = (crate::scoreboard_rows::native_identity(&c.identity), crate::reward_forward::target_word(&crate::reward_forward::target_of(c))) else { continue };
            let found = hashes.iter().find_map(|h| fresh.iter().find_map(|l| l.strip_prefix(&format!("{word} {h:#010x} "))));
            if let Some(element) = found.and_then(|x| d1_oracle::control::hex(x.trim()).ok()) {
                if board.shown.insert(id) {
                    items.push((id, element));
                }
            }
        }
        if board.shown.len() >= self.players.len() {
            run.board_items = None;
        }
        if items.is_empty() {
            return;
        }
        let key = RowKey { group: run.activity.lifetime.group, kind: crate::row_encoders::KIND_SCOREBOARD, index: 0 };
        let Some(mut row) = self.rows.get(&key).cloned() else { return };
        let Some((crate::scoreboard_rows::TAG, image)) = row.a.as_mut() else { return };
        let shown = items.iter().filter(|(id, e)| crate::scoreboard_rows::set_reward(image, *id, e)).count();
        self.rows.set(key, row);
        tracing::info!("⭐ script bridge: scoreboard: the item of {shown} more of {} player(s) is on it", self.players.len());
    }

    /// F52: the armings that are due: the position goes to 1, animated. And the orders of the devices that were told to stand at
    /// rest before them.
    fn devices_due(&mut self, now: Instant) {
        let Some(run) = self.run.as_mut() else { return };
        let due = |queue: &mut Vec<(Instant, RowKey)>| -> Vec<RowKey> {
            let keys = queue.iter().filter(|(t, _)| *t <= now).map(|(_, k)| *k).collect();
            queue.retain(|(t, _)| *t > now);
            keys
        };
        let (armed, orders) = (due(&mut run.device_arming), due(&mut run.device_orders));
        for key in armed {
            self.run.as_mut().expect("checked").devices_armed.insert(key);
            let Some(mut row) = self.rows.get(&key).cloned() else { continue };
            let Some((_, image)) = row.a.as_mut() else {
                tracing::info!("script bridge: prop {key} armed before the scripts created it; it goes out armed when they do (F52)");
                continue;
            };
            if self.encoders.order_device(&key, image, 1.0) {
                self.set_device_row(key, row);
                tracing::info!("⭐ script bridge: prop {key} armed: its position goes to 1 (F52)");
            }
        }
        for key in orders {
            self.say_device(key);
        }
    }

    fn translate_incident(&self, t: u32, image: &[u8]) -> Option<HostMsg> {
        let run = self.run.as_ref()?;
        let item = |(group, _kind, index): (u32, u8, u16)| (run.activity.bundle_of(group), index as i16);
        let key = self.present().next().map(player_key).unwrap_or_default();
        // Who died, or stands again, the report says itself (a guest too); else it is whoever sent it, else the first member.
        // Only where the sidecar also takes a death back (the rows activities): elsewhere it stays the first member's, or a
        // party in which everybody died once would count as all dead.
        let whose = |said: Option<[u8; 8]>| {
            let known = |k: Option<[u8; 8]>| k.filter(|_| self.encoders.rows()).and_then(|k| self.label_of(k));
            known(said).or_else(|| known(self.reporter)).unwrap_or_else(|| key.clone())
        };
        // A guest's there is nobody's: counted as the first member's, a bot that fell beside a lone player would have the whole party dead.
        let guests = |said: Option<[u8; 8]>| !self.encoders.rows() && said.is_some_and(|k| self.is_guest(k));
        let named = crate::state::trigger_report(image);
        Some(match t {
            _ if t == known::PLAYER_DIED.index && guests(crate::state::incident_victim(image)) => return None,
            _ if (t == known::PLAYER_SPAWNED.index || t == known::PLAYER_SPAWNED_INITIAL.index) && guests(crate::state::incident_spawned(image)) => return None,
            _ if t == known::PLAYER_TRIGGER.index => match named {
                Some(n) => {
                    let (bundle, type_index) = item(n);
                    HostMsg::Trigger { bundle, type_index, key: crate::state::incident_player(image).and_then(|k| self.label_of(k)) }
                }
                None => {
                    tracing::warn!("script bridge: incident 3403 names no trigger; not passed on");
                    return None;
                }
            },
            _ if t == known::CINEMATIC_FINISHED.index || t == known::CINEMATIC_SKIP.index => {
                let row = match named.filter(|n| n.1 == crate::row_encoders::KIND_CINEMATIC) {
                    Some(n) => item(n),
                    None => match self.encoders.playing_cinematics().as_slice() {
                        [only] => item((only.group, only.kind, only.index as u16)),
                        // D1_AH_SCRIPTS_SKIP_STOP: the skipped cinematic's stop row ended it, so an
                        // unnamed 891 is the held row's.
                        [] if t == known::CINEMATIC_FINISHED.index && run.pending_skip.is_some() => run.pending_skip.as_ref().map(|p| p.1).expect("checked"),
                        playing => {
                            tracing::warn!(
                                "script bridge: incident {t} names no cinematic and {} are playing; not passed on",
                                playing.len()
                            );
                            return None;
                        }
                    },
                };
                let (bundle, type_index) = row;
                // Each client in a shared instance can finish naturally or request
                // a skip. Do not turn another connection's report into the leader's.
                let viewer = if matches!(run.activity.activity.as_str(), "raid_promise") {
                    match self.reporter {
                        Some(id) => Some(player_key(self.present().find(|p| player_key_bytes(p) == Some(id))?)),
                        None if self.present().count() > 1 => return None,
                        None => None,
                    }
                } else {
                    None
                };
                if t == known::CINEMATIC_FINISHED.index {
                    HostMsg::CinematicFinished { bundle, type_index, key: viewer }
                } else {
                    HostMsg::CinematicSkipped { bundle, type_index, key: viewer.unwrap_or(key) }
                }
            }
            _ if t == known::PLAYER_SPAWNED.index || t == known::PLAYER_SPAWNED_INITIAL.index => {
                HostMsg::PlayerSpawned { key: whose(crate::state::incident_spawned(image)) }
            }
            _ if t == known::PLAYER_DIED.index => HostMsg::PlayerDied { key: whose(crate::state::incident_victim(image)) },
            _ => match self.config.incidents.name_hash(t) {
                Some(name_hash) => HostMsg::Incident {
                    id: t,
                    name_hash,
                    key: match t {
                        INCIDENT_PLAYER_RESURRECTED => crate::state::incident_spawned(image),
                        _ if self.config.incidents.payload_selector(t) == Some(INCIDENT_ABOUT_A_PLAYER) => crate::state::incident_player(image),
                        _ => None,
                    }
                    .and_then(|k| self.label_of(k)),
                },
                None => {
                    tracing::warn!("script bridge: incident {t} is not in the 56578 catalogue; not passed on");
                    return None;
                }
            },
        })
    }

    // ── the sidecar ───────────────────────────────────────────────────────────────────────────

    fn send(&mut self, msg: HostMsg) {
        let Some(run) = self.run.as_mut() else { return };
        if run.halted.is_some() {
            return;
        }
        // Client events before the scripts run wait for `start` (players and the start itself
        // open it): the scripts see nothing of the client before the start cushion has passed.
        if !run.started && !matches!(msg, HostMsg::Players { .. } | HostMsg::Start) {
            run.before_start.push_back(msg);
            return;
        }
        let Some(link) = run.link.as_mut() else { return };
        if let Err(e) = link.send(&msg) {
            Self::halt(run, format!("send failed: {e}"));
        } else if let Some(j) = self.journal.as_mut() {
            j.sent(&msg);
        }
    }

    fn halt(run: &mut Run, reason: String) {
        if run.halted.is_none() {
            tracing::error!(
                "** NAMED GATE ** script bridge: {} stopped ({reason}). Progression stops here; the rows \
                 already sent stay and heartbeats continue",
                run.activity.activity
            );
            run.halted = Some(reason);
            run.link = None;
        }
    }

    fn drive(&mut self, now: Instant) {
        let Some(run) = self.run.as_mut() else { return };
        if run.halted.is_some() {
            return;
        }
        // Launch (and retry a sidecar that did not start).
        if run.link.is_none() && run.retry_at.is_some_and(|t| now >= t) {
            run.attempts += 1;
            let replayed = run.replay.as_ref().map(going_on::Replay::head);
            match (self.launch)(&run.activity) {
                Ok(mut link) => {
                    let seed = replayed.as_ref().map_or_else(run_seed, |h| h.seed);
                    tracing::info!("script bridge: {}: random seed {seed}", run.activity.activity);
                    let week = match &replayed {
                        Some(h) => h.week,
                        None => crate::playlist_entries::week(run.activity.index, d1_bap::modifier_weeks::now()),
                    };
                    let phase_index = match &replayed {
                        Some(h) => h.phase_index,
                        None => self.start_phase.get(&run.activity.index).copied(),
                    };
                    if let Some(week) = week {
                        tracing::info!("script bridge: {}: week {week} of the content's calendar", run.activity.activity);
                    }
                    let hello = HostMsg::Hello {
                        proto: PROTO,
                        build: "56578".into(),
                        activity: run.activity.activity.clone(),
                        activity_hash: (run.activity.hash != 0).then_some(run.activity.hash),
                        wrath_cache: (run.activity.activity == "raid_promise" && run.activity.hash != 0).then_some(true),
                        bundles_path: run.activity.bundles_path.clone(),
                        incidents_path: self.config.incidents_path.clone(),
                        tick_hz: TICK_HZ,
                        phase_index,
                        seed: Some(seed),
                        week,
                    };
                    match link.send(&hello) {
                        Ok(()) => {
                            run.link = Some(link);
                            run.retry_at = None;
                            let head = crate::goes_on::Head::new(run.activity.index, seed, week, phase_index);
                            self.record_begins(head);
                        }
                        Err(e) => run.retry_at = Self::retry(run, now, format!("hello: {e}")),
                    }
                }
                Err(e) => run.retry_at = Self::retry(run, now, e),
            }
        }
        if self.replays() {
            return self.replay_due(now);
        }
        let Some(run) = self.run.as_mut() else { return };
        // D1_AH_SCRIPTS_START_PHASE (lab): the catch-up goes one value per frame, each once the last went out.
        // Armed at the phase message, which the real sidecar sends before the scripts' first
        // lifetime value (run gh61: 3 -> 1 undid the ramp): wait for that value, or 2 s.
        if run.start_ramp == 3 && run.ramp_armed_at.is_some_and(|t| now >= t + Duration::from_secs(2)) {
            run.start_ramp = 1;
        }
        if matches!(run.start_ramp, 1 | 2) && !run.lifetime_unsent {
            run.lifetime_state = if run.start_ramp == 1 { 4 } else { 3 };
            run.ramp_done = run.start_ramp == 2;
            run.start_ramp = if run.start_ramp == 1 { 2 } else { 0 };
            run.lifetime_unsent = true;
            self.set_lifetime();
        }
        // Messages held for the lifetime, in order, once it has gone out.
        while let Some(run) = self.run.as_mut() {
            match run.held.pop_front() {
                Some(m) if run.holds(&m) => {
                    run.held.push_front(m);
                    break;
                }
                Some(m) => self.apply(m, now),
                None => break,
            }
        }
        // Events from the sidecar.
        loop {
            let Some(run) = self.run.as_mut() else { return };
            let Some(link) = run.link.as_mut() else { break };
            match link.poll() {
                None => break,
                Some(LinkEvent::Msg(m)) => {
                    let run = self.run.as_mut().expect("checked");
                    if !run.held.is_empty() || run.holds(&m) {
                        run.held.push_back(m);
                    } else {
                        self.apply(m, now);
                    }
                }
                Some(LinkEvent::Closed(reason)) => {
                    let run = self.run.as_mut().expect("checked");
                    run.link = None;
                    if !run.started && run.attempts < LAUNCH_ATTEMPTS {
                        run.loaded = false;
                        run.retry_at = Self::retry(run, now, reason);
                    } else if run.ended {
                        tracing::info!("script bridge: {} sidecar finished", run.activity.activity);
                    } else {
                        Self::halt(run, reason);
                        let mut run = self.run.take().expect("checked");
                        if run.started {
                            self.reward(&mut run, ActivityOutcome::Abandoned);
                        }
                        self.run = Some(run);
                    }
                    break;
                }
            }
        }
        let Some(run) = self.run.as_mut() else { return };
        if run.halted.is_some() || run.link.is_none() {
            return;
        }
        // Start once the sidecar has loaded the scripts, the world's full list has gone out, and
        // the start cushion after it has passed (D1_AH_SCRIPTS_START_DELAY, a stand-in: run fg2
        // started at once, during the initial slice load, and never left it). Until then the world's own list stands, lifetime 0, and heartbeats run.
        // The short wait is for a client that says it is in the start slice set; an answer alone can come before that.
        let start = self.served_start.or(run.activity.start);
        // A public area's ambient run has no start slice set to wait for: its instance starts it when a player enters.
        let here = self.ambient.is_some() || (start.is_some() && run.client_set == start);
        let delay = self.config.start_delay * if here || self.config.list_retry.is_none() { 1 } else { UNREPORTED_DELAYS };
        let anchor = if self.config.list_retry.is_some() { run.sensed_at } else { run.full_at };
        let cushion_over = anchor.is_some_and(|t| now >= t + delay) || (self.start_on_sense && self.ready_on_sense && run.row_sense_at.is_some());
        if !run.started && run.loaded && self.rows.full_delivered() && !cushion_over && !run.start_held_logged {
            run.start_held_logged = true;
            tracing::info!(
                "script bridge: {} scripts loaded; their start waits {:.0} s after the {} \
                 (D1_AH_SCRIPTS_START_DELAY, ⚠ a stand-in cushion while the client loads its initial slice set)",
                run.activity.activity,
                delay.as_secs_f64(),
                if self.config.list_retry.is_some() { "client's first udt 6" } else { "full list" }
            );
        }
        if !run.started && run.loaded && self.rows.full_delivered() && cushion_over {
            run.started = true;
            run.started_at = Some(now);
            run.last_tick = Some(self.rows.tick(now));
            tracing::info!(
                "⭐ script bridge: {} scripts start (+{:.0} s after the full list, +{:.0} s after the client's first udt 6)",
                run.activity.activity,
                run.full_at.map_or(0.0, |t| now.duration_since(t).as_secs_f64()),
                run.sensed_at.map_or(0.0, |t| now.duration_since(t).as_secs_f64())
            );
            // D1_AH_SCRIPTS_READY_ON_SENSE: started on a player-row sense, `ready` follows the
            // second sense; started by the cushion (no sense was identified), the stand-in as ever.
            run.ready_by_sense = self.ready_on_sense && run.row_sense_at.is_some();
            self.send_players();
            // F44: the start slice set's bundles are the active set before the scripts start.
            if let Some(region) = self.run.as_ref().and_then(|r| r.current_slice.or(r.believed_slice)) {
                self.move_everyone(region);
                self.send_active_bundles();
            }
            // D1_AH_PUBLIC_AMBIENT: the region's bundle set is the active set.
            if let Some(bundles) = self.ambient.as_ref().map(|a| a.bundles.clone()) {
                let passed = self.run.as_ref().and_then(|r| r.areas_sent.as_ref()).map_or_else(Vec::new, |(_, p)| p.clone());
                self.send(HostMsg::ActiveBundles { bundles, passed });
            }
            self.send(HostMsg::Start);
            let waiting: Vec<HostMsg> = self.run.as_mut().map(|r| r.before_start.drain(..).collect()).unwrap_or_default();
            for m in waiting {
                self.send(m);
            }
            if let Some(region) = self.run.as_ref().and_then(|r| r.current_slice) {
                self.activate_slice(region, now);
            }
            return;
        }
        self.ready_fallback(now);
        // The script clock: one `tick` per udt 5 stamp step (10 Hz), carrying the stamp, so a row's
        // recorded time is the stamp its frame goes out near. Polls are coarser than 100 ms, so each
        // sends the steps since the last; a sidecar 20 s behind holds the clock rather than flooding.
        let stamp = self.rows.tick(now);
        let Some(run) = self.run.as_ref() else { return };
        if !run.started || run.ended {
            return;
        }
        // The hold after a phase's move (run fg2e): no ticks, so the scripts' sleeps do not run
        // while the client loads the new slice set; the stamps it misses are skipped, not caught up.
        if let Some(Arrival::Moving { region, since }) = run.arrival {
            if now >= since + ARRIVAL_TIMEOUT {
                tracing::warn!("script bridge: no arrival in slice set {region} seen in {} s; taken as arrived", ARRIVAL_TIMEOUT.as_secs());
                self.arrived(region, now, "the arrival timeout");
            }
        }
        let Some(run) = self.run.as_mut() else { return };
        if let Some(Arrival::Cushion { region, until }) = run.arrival {
            if now >= until {
                tracing::info!("script bridge: the client is in slice set {region}; the script clock runs again");
                run.arrival = None;
            }
        }
        if run.arrival.is_some() {
            run.last_tick = Some(stamp);
            return;
        }
        let from = run.last_tick.map_or(stamp, |t| t + 1);
        for s in from..=stamp {
            let Some(run) = self.run.as_mut() else { return };
            if run.halted.is_some() {
                return;
            }
            if run.ticks_out >= MAX_TICKS_OUT {
                tracing::warn!("script bridge: the sidecar is {} ticks behind; holding the clock", run.ticks_out);
                return;
            }
            run.last_tick = Some(s);
            run.ticks_out += 1;
            self.send(HostMsg::Tick { now: u64::from(s) });
        }
    }

    fn retry(run: &mut Run, now: Instant, reason: String) -> Option<Instant> {
        if run.attempts >= LAUNCH_ATTEMPTS {
            Self::halt(run, format!("did not start after {} attempts: {reason}", run.attempts));
            None
        } else {
            tracing::warn!("script bridge: sidecar for {} did not start ({reason}); retrying", run.activity.activity);
            Some(now + LAUNCH_RETRY)
        }
    }

    /// The lifetime names the running phase: with `D1_AH_SCRIPTS_MISSION_PHASE`, and where a darkness zone holds. The zone needs
    /// it: the client takes the hard wipe's rules only in the bubble of the phase (`0x3d5f90`: the row's `+0` and the
    /// player's bubble equal to the lifetime's `+0xC`), so without it everybody respawns by themselves in a raid.
    fn names_phase(&self) -> bool {
        self.config.mission_phase || self.encoders.zones_hold()
    }

    fn lifetime_row(
        &self,
        state: i8,
        phase: Option<MissionPhase>,
        respawn: Option<Option<(u32, u32)>>,
        quarantine: Option<Option<crate::row_encoders::Quarantine>>,
    ) -> Row {
        let mut image = lifetime_image(state, self.config.tail, if self.names_phase() { phase } else { None });
        if let Some(point) = respawn {
            crate::row_encoders::set_respawn_point(&mut image, point);
        }
        if let Some(place) = quarantine {
            crate::row_encoders::set_quarantine(&mut image, place);
        }
        Row { has_a: true, has_b: false, a: Some((TAG_LIFETIME, image)), b: None }
    }

    fn set_lifetime(&mut self) {
        let Some(run) = self.run.as_ref() else { return };
        let row = self.lifetime_row(run.lifetime_state, run.mission_phase, run.respawn_point, run.quarantine);
        let key = run.activity.lifetime;
        self.rows.set(key, row);
    }

    /// The darkness zone is off until somebody respawns, or for [`WIPE_LIGHT`], so nobody is left lying there: after a wipe that
    /// brought nobody back ([`Self::wipe_due`]), and for a player nobody could get up ([`SidecarMsg::RespawnOpen`]). Ours, not
    /// the live host's. Then the zone is again what the scripts last said.
    fn wipe_light_on(&mut self, why: Option<&str>, now: Instant) {
        if why.is_some() == self.wipe_light.is_some() {
            return;
        }
        self.wipe_light = why.map(|_| self.rows.tick(now) + WIPE_LIGHT);
        let Some(key) = self.rows.rows().map(|(k, _)| *k).find(|k| k.kind == crate::row_encoders::KIND_HARD_WIPE) else { return };
        let Some(mut row) = self.rows.get(&key).cloned() else { return };
        let Some((_, image)) = row.a.as_mut() else { return };
        let dark = u8::from(why.is_none() && self.wipe_armed);
        (image[0], image[1]) = (dark, dark);
        self.rows.set(key, row);
        match why {
            Some(why) => tracing::warn!("script bridge: {why}: the darkness zone is off until a respawn (ours)"),
            None => tracing::info!("script bridge: the darkness zone is {} again", if dark == 1 { "on" } else { "off, as the scripts have it," }),
        }
    }

    // ── D1_AH_HARD_WIPE: the live host's timed wipe (wipe contract) ───────────────────────────

    /// Queue incident `id` with `body(counter)`, the counter being this host's next: 1 up for every
    /// incident the wipe code sends. The starting value is free; it comes from the host id.
    /// LAB: the live counter also counted every other incident the host sent (no gaps); ours counts
    /// only these, because the other envelopes carry their own bodies. A 51539 test target.
    /// The scripts' own incident. The client reads the body its catalogue gives an incident: the head alone where that is none,
    /// the head and a player's record where it is about one; no other kind of body is written here.
    fn announce(&mut self, name_hash: u32, player: Option<&str>) {
        let Some(id) = self.config.incidents.index_of(name_hash) else {
            tracing::warn!("script bridge: no incident of 56578 is named {name_hash:#010x}; not announced");
            return;
        };
        // Only a patrol's run and a public area's name this host in the head; every other mission's bytes stay as they were.
        let (host, patrol) = (self.host_id, self.ambient.is_some() || self.patrol_run());
        let head = move |counter| if patrol { host_incident_head(counter, host) } else { incident_head(counter, wipe_incident_key(host)) };
        let sent = match (self.config.incidents.payload_selector(id), player.map(|p| (p, self.record_of(p)))) {
            (Some(0), None) => self.queue_wipe_incident(id, |counter| Some(head(counter))),
            (Some(INCIDENT_ABOUT_A_PLAYER), Some((_, Some((key, record))))) => {
                self.queue_wipe_incident(id, |counter| Some(crate::state::player_incident_body(&head(counter), &record, key)))
            }
            (selector, player) => {
                tracing::warn!("script bridge: incident {id} ({name_hash:#010x}) not announced: body selector {selector:?}, player {player:?}");
                None
            }
        };
        if sent.is_some() {
            tracing::info!("⭐ script bridge: incident {id} ({name_hash:#010x}) for the scripts {}", player.unwrap_or(""));
        }
    }

    /// "Mission complete": `bounty_complete` and `name`'s incident in one message with one body, for each present member his own.
    fn say_patrol_done(&mut self, name: u32) {
        let id = self.config.incidents.index_of(name);
        let Some(chain) = crate::completion::PATROL_DONE_CHAINS.iter().find(|c| Some(c[1]) == id) else {
            tracing::warn!("script bridge: {name:#010x} is no incident of a patrol mission done; not sent");
            return;
        };
        let players: Vec<u64> = present_of(&self.players, &self.left_players).filter_map(player_key_bytes).map(u64::from_le_bytes).collect();
        for player in players {
            let word = self.incident_counter.unwrap_or((self.host_id & 0xFFFF) as u32);
            self.incident_counter = Some(word.wrapping_add(1));
            self.bodies_pending.push_back((chain, None));
            let image = crate::completion::event_body(word, self.host_id, player);
            let codec = self.codec.get_or_insert_with(|| (self.config.codec)());
            codec.submit(CodecJob::Object { tag: crate::completion::EVENT_BODY_TAG, image });
            tracing::info!("⭐ script bridge: patrol mission done: incidents {chain:?} with one {:#010x} body", crate::completion::EVENT_BODY_TAG);
        }
    }

    /// A patrol with its beacons' missions is running (`D1_AH_PUBLIC_AMBIENT`): what only those change is for it alone.
    fn patrol_run(&self) -> bool {
        self.config.patrols.is_some() && self.run.as_ref().is_some_and(|r| r.activity.activity.contains("patrol"))
    }

    /// The key and the record of the player the sidecar knows by `label`: his own last one, or for somebody no client has
    /// reported about (a guest) anybody's, which then stands under his key.
    fn record_of(&self, label: &str) -> Option<([u8; 8], crate::state::PlayerRecord)> {
        if let Some(u) = self.area_user(label) {
            return Some((u.key, u.record));
        }
        let member = self.players.iter().find(|c| player_key(c) == label).and_then(player_key_bytes);
        let key = member.or_else(|| self.guests.iter().copied().find(|k| self.label_of(*k).as_deref() == Some(label)))?;
        let record = self.player_records.get(&key).or_else(|| self.player_records.values().next())?;
        Some((key, *record))
    }

    fn queue_wipe_incident(&mut self, id: u32, body: impl FnOnce(u32) -> Option<Vec<u8>>) -> Option<u32> {
        let counter = self.incident_counter.unwrap_or((self.host_id & 0xFFFF) as u32);
        let body = body(counter)?;
        self.incident_counter = Some(counter.wrapping_add(1));
        self.incidents_out.push_back(crate::state::incident_image(id, &body));
        Some(counter)
    }

    /// One client incident image (one udt 18 message) while the knob is on: it counts at most ONE death
    /// and at most ONE revival, however many ids it carries (a respawn report is [566, 3615, 2014]).
    /// The last member's death starts the wipe; a respawn after the wipe's lifetime 3 ends it.
    /// ⚠ The bridge sees every member's messages as one and does not look here whom a report names, so "every member
    /// present" is as many deaths as joined players, and a revival answers one death. A lone 2014
    /// (`player_spawned_initial`, which a member who never died also sends on joining) is neither a
    /// revival nor the end of a wipe; only 566 or 3615 are. LAB: 51539 test target.
    fn wipe_image(&mut self, died: bool, revived: bool, now: Instant) {
        // A leaver's report can still be queued in the public instance it was in.
        if self.reporter.is_some_and(|k| self.left_players.contains(&k)) {
            return;
        }
        if revived {
            self.wipe_light_on(None, now);
            let tick = self.rows.tick(now);
            match self.wipe {
                // After the lifetime 3: the client's respawn is the end of the wipe. Before it, a
                // spawn report is not the wipe's (the scene is still the dark one).
                Some(w) if w.step >= WIPE_STEPS.len() => self.wipe_end("the client reports its respawn"),
                // A retry is for a party of which nobody came back: it is stopped while it has taken nothing away. After
                // that it runs as a whole wipe, and is the last.
                Some(w) if self.wipe_tries > 1 && w.step == 0 && w.held == 0 && tick < w.start + WIPE_TAKE_AWAY => {
                    self.wipe_row(w.start, w.start + WIPE_IDLE_ROW);
                    self.wipe_end("the client reports its respawn before the retry");
                }
                Some(_) => self.wipe_back |= self.wipe_tries > 1,
                None => {
                    self.wipe_dead = self.wipe_dead.saturating_sub(1);
                    if let Some(key) = self.reporter {
                        self.dead_players.remove(&key);
                    }
                }
            }
        }
        if died && self.wipe.is_none() && !self.wipe_by_scripts {
            self.wipe_dead = (self.wipe_dead + 1).min(self.present().count().max(1) as u32);
            self.dead_players.extend(self.reporter);
            self.wipe_check(now);
        }
    }

    /// Start the wipe when every member present is dead.
    fn wipe_check(&mut self, now: Instant) {
        if self.wipe_dead > 0 && self.wipe_dead as usize >= self.present().count().max(1) {
            self.wipe_begin(now);
        }
    }

    fn wipe_end(&mut self, why: &str) {
        let over = self.wipe.take().is_some();
        if over {
            tracing::info!("⭐ script bridge: the hard wipe is over: {why} (D1_AH_HARD_WIPE)");
        }
        self.wipe_dead = 0;
        self.dead_players.clear();
        if over {
            self.respawn_areas();
        }
    }

    /// Every present player answered in the slice set the last move went to (see [`ARRIVAL_ANSWERED`]).
    fn everyone_answered(&self) -> bool {
        self.run.as_ref().is_some_and(|run| {
            !run.arrival_answers.is_empty() && self.present().all(|p| run.arrival_answers.contains(&player_key_bytes(p)))
        })
    }

    /// The joined players whose connection is still there.
    fn present(&self) -> impl Iterator<Item = &CharacterRef> {
        present_of(&self.players, &self.left_players)
    }

    /// The member with the player key `player` left the instance (its connection closed, #1549): it no
    /// longer counts as present, its death goes with it, the scripts get the new player list, and if
    /// every remaining member is dead the wipe starts. It keeps its slot, so nobody else's moves. The
    /// last member stays: the run ends with it.
    pub fn player_left(&mut self, player: [u8; 8], now: Instant) {
        let before = self.present().count();
        if before < 2 || !self.present().any(|p| player_key_bytes(p) == Some(player)) {
            return;
        }
        self.left_players.insert(player);
        self.left_at.insert(player, self.rows.tick(now).into());
        self.in_public.remove(&Some(player));
        if self.dead_players.remove(&player) {
            self.wipe_dead = self.wipe_dead.saturating_sub(1);
        }
        self.wipe_dead = self.wipe_dead.min(before as u32 - 1);
        tracing::info!("script bridge: a player left; {} of {before} remain", before - 1);
        self.send_players();
        self.tell_party();
        // The leaver's area stops running, and what only it was short of is passed now.
        if let Some(run) = self.run.as_mut() {
            run.whereabouts.remove(&Some(player));
            run.arrival_in.remove(&Some(player));
            run.arrival_answers.remove(&Some(player));
            run.list_answers.remove(&Some(player));
            run.resent_to.remove(&Some(player));
        }
        if self.run.as_ref().is_some_and(|r| r.started) {
            self.send_active_bundles();
        }
        if self.hard_wipe && self.wipe.is_none() {
            self.wipe_check(now);
        }
    }

    /// The 4-bit checkpoint index overflowed (more than 7 encounters): logged once.
    fn index_overflow(&mut self, i: u32) {
        if !self.index_overflow_logged {
            self.index_overflow_logged = true;
            tracing::info!("script bridge: checkpoint index {i} does not fit the 4-bit field; no more insertion_point incidents will be sent for it (D1_AH_HARD_WIPE)");
        }
    }

    /// Start the wipe: every member is dead in a darkness zone (the sidecar armed it), none runs.
    fn wipe_begin(&mut self, now: Instant) {
        if !self.hard_wipe || self.wipe.is_some() || !self.wipe_armed {
            return;
        }
        if !self.run.as_ref().is_some_and(|r| r.started && !r.ended && r.halted.is_none()) {
            return;
        }
        // Out in a public area the game gets its player up by itself, and a restart, which ends the area's public session, leaves
        // it in the black screen (lab run of a strike's Rocketyard, 29 December 2026).
        if !self.in_public.is_empty() {
            tracing::info!("script bridge: a member died in a public area: no hard wipe");
            return;
        }
        let start = self.rows.tick(now) + WIPE_ROW_DELAY;
        tracing::info!("⭐ script bridge: every member is dead in a darkness zone: the hard wipe counts down from tick {start} (D1_AH_HARD_WIPE)");
        self.wipe = Some(Wipe { start, step: 0, held: 0 });
        if let Some(run) = self.run.as_mut() {
            run.wiped = true;
            if let Some(score) = run.elders.as_mut() {
                score.wipe(now);
            }
        }
        (self.wipe_tries, self.wipe_first) = (1, start);
        (self.wipe_back, self.wipe_joined) = (false, false);
        self.restart_party = self.present().map(player_key_bytes).collect();
    }

    /// The hard-wipe row (kind 34) at tick `at` of the wipe starting at `start`: counting down (+0 = 1,
    /// +1 = 1, the timer running); then, from the reset list, +1 = 0 with an idle timer; then +1 = 1 again.
    fn wipe_row(&mut self, start: u32, at: u32) {
        let Some(key) = self.rows.rows().map(|(k, _)| *k).find(|k| k.kind == crate::row_encoders::KIND_HARD_WIPE) else {
            if !self.wipe_row_warned {
                self.wipe_row_warned = true;
                tracing::warn!("script bridge: the hard wipe has no hardWipeGlobals row to drive (the scripts have not set one); only its incidents and lists go out");
            }
            return;
        };
        if at < start {
            return;
        }
        let (live, countdown) = match at - start {
            d if d < WIPE_STEPS[1] => (true, Some(start)),
            d if d < WIPE_IDLE_ROW => (false, None),
            _ => (true, None),
        };
        let mut image = self.rows.get(&key).and_then(|r| r.a.as_ref().map(|(_, i)| i.clone())).unwrap_or_default();
        image.resize(crate::row_encoders::HARD_WIPE_SIZE, 0);
        crate::row_encoders::set_hard_wipe(&mut image, true, live, countdown);
        let row = Row { has_a: true, has_b: false, a: Some((crate::row_encoders::TAG_HARD_WIPE, image)), b: None };
        self.rows.set(key, row);
    }

    /// The last wipe's world restart: every membership carries it from then on, a late joiner's too.
    pub fn world_restart(&self) -> Option<WorldRestart> {
        self.restart
    }

    /// Where the party starts again: the scripts' respawn point, else the phase's area.
    fn restart_area(&self) -> Option<(u32, u32)> {
        let run = self.run.as_ref()?;
        run.respawn_point.flatten().or(run.phase_region.map(|r| (r, self.spawn_in(run, r).unwrap_or(crate::spawn_transitions::UNNAMED))))
    }

    /// The spawn point to come back to in slice set `region`, where one is known.
    fn spawn_in(&self, run: &Run, region: u32) -> Option<u32> {
        let world = &run.activity.world;
        let phase = self.phase_name_hash().and_then(|p| crate::spawn_transitions::phase(world, p));
        let entrance = || self.entrances.get(&region).copied().filter(|&e| !crate::spawn_transitions::is_no_point(world, region, e));
        phase.or_else(|| crate::spawn_transitions::area(world, region)).or_else(entrance).or_else(|| crate::spawn_transitions::start_area(world, region)).filter(|_| self.spawn_transitions)
    }

    /// Move the restart to the step that is due (see [`RESTART_STEPS`]).
    fn restart_due(&mut self, tick: u32) {
        let area = self.restart_area();
        let Some(r) = self.restart.as_mut() else { return };
        let mut due = restart_step(tick.saturating_sub(r.tick));
        if self.wipe.is_some_and(|w| w.step <= WIPE_REPEAT) {
            due = due.min(1); // state 3 comes with the repeat, never before it
        }
        if due <= r.step {
            return;
        }
        if r.step == 0 {
            r.area = area;
        }
        r.step = due;
        tracing::info!("script bridge: world restart {}: state {}, area {:?} (D1_AH_HARD_WIPE)", r.epoch, r.state(), r.area.map(|a| a.0));
    }

    /// The reporting member's game finished the area change of the restart `epoch`, and its membership without the
    /// request goes out now.
    pub fn restart_arrived(&mut self, epoch: u8, now: Instant) {
        if self.restart.is_some_and(|r| r.epoch == epoch) {
            self.restart_arrivals.insert(self.reporter);
            self.restart_arrived_at = self.rows.tick(now);
        }
    }

    /// The reporting member's game says how far it is with a restart.
    pub fn client_restart(&mut self, own: ClientRestart) {
        self.client_restarts.insert(self.reporter, own);
    }

    /// Somebody's game is still in this wipe's restart: it counts its screen in frames, so a slow PC takes longer than any clock here.
    fn restart_running(&self) -> bool {
        self.restart.is_some_and(|r| {
            self.present().any(|p| self.client_restarts.get(&player_key_bytes(p)).is_some_and(|c| c.state != 0 && c.epoch == r.epoch))
        })
    }

    /// Whether the reset list's repeat still waits for a player: a game that is changing areas drops the list, and
    /// without it the Guardian never comes back (lab kf160re: 3.1 s for the change, the repeat after 1.5 s). So does one
    /// that gets the list together with the membership that lets it out of its black screen: hence the gap after that.
    fn restart_waits(&self, late: u32, tick: u32) -> bool {
        let missing = |p: &Option<[u8; 8]>| self.restart_party.contains(p) && !self.restart_arrivals.contains(p);
        late < WIPE_ARRIVAL_DEADLINE
            && self.restart.is_some_and(|r| r.area.is_some())
            && (tick < self.restart_arrived_at + WIPE_LIST_GAP && !self.restart_arrivals.is_empty()
                || self.present().map(player_key_bytes).any(|p| missing(&p))
                    && !(self.restart_party.len() < 2 && !self.restart_arrivals.is_empty()))
    }

    /// The latest a countdown can start and its try still end inside [`WIPE_WINDOW`].
    fn wipe_latest_start(&self) -> u32 {
        self.wipe_first + WIPE_WINDOW - WIPE_STEPS[WIPE_STEPS.len() - 1] - self.respawn_deadline()
    }

    /// Run the wipe's steps that are due at `now` (see [`WIPE_STEPS`]).
    fn wipe_due(&mut self, now: Instant) {
        let tick = self.rows.tick(now);
        self.restart_due(tick);
        if self.wipe_light.is_some_and(|until| self.rows.tick(now) >= until) {
            self.wipe_light_on(None, now);
        }
        let Some(mut w) = self.wipe else { return };
        let key = wipe_incident_key(self.host_id);
        let tick = self.rows.tick(now);
        if w.step == 0 && tick >= w.start + WIPE_TAKE_AWAY {
            for k in &self.phase_placed {
                if let Some(row) = self.encoders.take_away(k) {
                    self.rows.set(*k, row);
                }
            }
            // A frame still being encoded holds the removal up, and the reset list would then replace it (lab kf160rh:
            // the boss stood in the new world): the wipe waits for it to go out.
            let encoding = |k: &RowKey| self.in_flight.as_ref().is_some_and(|p| p.entries.iter().any(|(key, _)| key == k));
            let unsent = self.phase_placed.iter().any(|k| self.rows.is_dirty(k) || encoding(k));
            let hold = (tick - w.start - WIPE_TAKE_AWAY).min(WIPE_HOLD - w.held).min(self.wipe_latest_start().saturating_sub(w.start));
            if unsent && hold > 0 {
                w.start += hold;
                w.held += hold;
                self.wipe = Some(w);
            }
        }
        while let Some(&after) = WIPE_STEPS.get(w.step) {
            if tick < w.start + after {
                break;
            }
            if w.step == WIPE_REPEAT {
                let late = tick - w.start - after;
                // Nor does it wait so long that the wipe would end outside its window.
                if self.restart_waits(late, tick) && tick < self.wipe_latest_start() + WIPE_STEPS[WIPE_REPEAT] {
                    break;
                }
                // The rest of the wipe keeps its distances to the repeat.
                w.start += late;
                if let Some(r) = self.restart.as_mut() {
                    r.tick += late;
                }
                tracing::info!("script bridge: hard wipe: {} of {} players arrived; the list goes out again {late} deciseconds late", self.restart_arrivals.len(), self.present().count());
            }
            self.wipe_row(w.start, w.start + after);
            match w.step {
                0 => {
                    let area = self.restart.and_then(|r| r.area);
                    self.restart_arrivals.clear();
                    self.restart = Some(WorldRestart { epoch: self.rows.generation().wrapping_add(1), step: 0, tick: w.start + after, area, request: 0 });
                    self.queue_wipe_incident(known::HARD_WIPE.index, |c| Some(hard_wipe_body(c, key)));
                    let first = self.encounters.saturating_mul(2);
                    // A wipe re-sends the FIRST index of the current encounter's pair.
                    if self.queue_wipe_incident(known::INSERTION_POINT.index, |c| insertion_point_body(c, first, key)).is_none() {
                        self.index_overflow(first);
                    }
                }
                1 => {
                    // The reset list, generation + 1, lifetime 0.
                    let changed = self.wipe_rows();
                    // The board starts again with the world, the orbs apart: it is part of the reset list.
                    let live = self.run.as_ref().is_some_and(|r| self.board_live(r.activity.index));
                    if let Some(run) = self.run.as_mut().filter(|_| live) {
                        for s in run.score.values_mut() {
                            *s = MissionScore { orbs_created: s.orbs_created, ..Default::default() };
                        }
                        Self::send_scoreboard(&mut self.rows, run, &self.players, Some(&self.left_players), now);
                    }
                    self.rows.bump_generation();
                    if let Some(run) = self.run.as_mut() {
                        run.lifetime_state = 0;
                        run.lifetime_unsent = true;
                    }
                    self.set_lifetime();
                    self.wipe_pin = Some(w.start + after);
                    tracing::info!("⭐ script bridge: hard wipe: reset list (generation {}, {changed} rows reset, lifetime 0)", self.rows.generation());
                }
                WIPE_REPEAT => self.rows.request_full(),
                _ => {
                    if let Some(run) = self.run.as_mut() {
                        run.lifetime_state = 3;
                        run.lifetime_unsent = true;
                        // The scripts begin again and say "not started" from now on; the next phase's own write would take
                        // everybody's HUD away with it.
                        run.ramp_done = true;
                        run.host_moved = None;
                        run.move_reached = false;
                        run.moved_in = None;
                        run.cine_set = None;
                        run.areas_sent = None;
                        // The respawn moves the team. Forward the first new
                        // occupancy even when it matches the previous attempt.
                        if run.activity.activity == "raid_promise" {
                            run.monitor_counts.clear();
                            run.reports.zones.clear();
                        }
                    }
                    self.set_lifetime();
                    self.queue_wipe_incident(known::RESTART_370.index, |c| Some(restart_body(c, key)));
                    self.send(HostMsg::HardWipe);
                }
            }
            w.step += 1;
        }
        self.wipe = Some(w);
        // LAB: no respawn 15 s after the lifetime 3 (17 good wipes on servers and lab: 5.0-6.8 s; a hung one never
        // reports): nobody came back, or the wipe would be over. It is run again while a whole try still fits the window, so the client isn't left in its black
        // screen until it goes to Orbit; then it is given up, so it doesn't hold the lifetime and later wipes forever.
        let deadline = self.respawn_deadline() + if self.restart_running() { WIPE_SLOW_GAME } else { 0 };
        if w.step >= WIPE_STEPS.len() && tick >= w.start + WIPE_STEPS[WIPE_STEPS.len() - 1] + deadline {
            let start = tick + WIPE_ROW_DELAY;
            let live = self.run.as_ref().is_some_and(|r| r.started && !r.ended && !r.complete && r.halted.is_none());
            if self.wipe_tries < WIPE_TRIES && !self.wipe_back && !self.wipe_joined && live && start <= self.wipe_latest_start() {
                self.wipe_tries += 1;
                tracing::warn!("⭐ script bridge: no respawn {deadline} deciseconds after the wipe's lifetime 3: the hard wipe is run again from tick {start}, try {} of {WIPE_TRIES} (D1_AH_HARD_WIPE, LAB)", self.wipe_tries);
                self.wipe = Some(Wipe { start, step: 0, held: 0 });
                return;
            }
            if self.wipe_back {
                self.wipe_end("somebody came back during the retry");
                return;
            }
            tracing::warn!("script bridge: no respawn {deadline} deciseconds after the wipe's lifetime 3; ending the hard wipe (D1_AH_HARD_WIPE, LAB)");
            self.wipe_end("the respawn deadline passed");
            if self.encoders.squad_generation() {
                self.wipe_light_on(Some("nobody came back after the wipe"), now);
            }
            return;
        }
        self.wipe_row(w.start, tick);
    }

    /// The rows of the world a wipe builds anew. Returns how many changed.
    fn wipe_rows(&mut self) -> usize {
        let mut changed = self.rows.wipe_reset();
        // The game builds its new world from this list: in it they were never placed, as at the start.
        // So is who fell in an earlier phase, squads and named members: their rows still ask for the bodies.
        let mut unplaced = std::mem::take(&mut self.phase_placed);
        unplaced.extend(self.lost_enemies());
        unplaced.extend(self.encoders.squads_down());
        self.encoders.forget_losses();
        for k in unplaced {
            self.encoders.forget(&k);
            changed += usize::from(self.rows.reset(k));
        }
        changed
    }

    /// An encounter (a script phase after the opening) started: the insertion_point pair, indices 2n
    /// and 2n + 1, one after the other. None at the opening; not for the scripts' own restart of the
    /// phase during a wipe. LAB: which phases are encounters is not known; every phase after the
    /// first stands in, and the phase's own repeat sends nothing.
    fn encounter_started(&mut self, index: u32) {
        if index == 0 || self.wipe.is_some() || self.pair_phase == Some(index) {
            return;
        }
        self.pair_phase = Some(index);
        self.encounters += 1;
        let n = self.encounters;
        let key = wipe_incident_key(self.host_id);
        for i in [2 * n, 2 * n + 1] {
            if self.queue_wipe_incident(known::INSERTION_POINT.index, |c| insertion_point_body(c, i, key)).is_none() {
                self.index_overflow(i);
            }
        }
    }

    fn apply(&mut self, msg: SidecarMsg, now: Instant) {
        let Some(run) = self.run.as_mut() else { return };
        match msg {
            SidecarMsg::Loaded { stand_in, stub, drives_lifetime, compile_errors } => {
                run.loaded = true;
                run.stand_in = stand_in;
                tracing::info!(
                    "script bridge: {} scripts loaded ({} compile errors{}{}{})",
                    run.activity.activity,
                    compile_errors.len(),
                    if stub { "; a start-only stub" } else { "" },
                    if drives_lifetime { "" } else { "; the scripts do not drive the lifetime" },
                    if stand_in { "; STAND-IN rows: only the lifetime goes on the wire" } else { "" },
                );
            }
            SidecarMsg::Ready { unresolved, script_tags, .. } => {
                if !unresolved.is_empty() {
                    tracing::warn!("script bridge: {} has {} unresolved bindings", run.activity.activity, unresolved.len());
                }
                if script_tags.is_empty() {
                    if let Some(a) = self.ambient.take() {
                        tracing::info!(
                            "public ambient: {} has no ambient script for {} (no script runs on its bundles); nothing started (D1_AH_PUBLIC_AMBIENT)",
                            run.activity.activity,
                            a.region
                        );
                        public_row_links().forget_if(a.route, a.owner);
                        if let Some(run) = self.run.take() {
                            self.stop_run(run, now);
                        }
                    }
                }
            }
            SidecarMsg::Rows { changes } => {
                // Each lifetime state in its own frame, within one message too (pregame and the
                // cinematic hold set in one tick go out 1, then 4, as the live hosts sent them):
                // the changes after a lifetime change wait for its frame when they move it again.
                let mut rest = changes.into_iter();
                while let Some(c) = rest.next() {
                    let lifetime = c.kind == "lifetime";
                    self.apply_change(c, now);
                    let Some(run) = self.run.as_mut() else { return };
                    if lifetime && run.lifetime_unsent {
                        let left: Vec<ItemChange> = rest.collect();
                        if !left.is_empty() {
                            let m = SidecarMsg::Rows { changes: left };
                            if run.holds(&m) {
                                run.held.push_front(m);
                            } else if let SidecarMsg::Rows { changes } = m {
                                for c in changes {
                                    self.apply_change(c, now);
                                }
                            }
                        }
                        return;
                    }
                }
            }
            SidecarMsg::RowsCleared { items } => {
                if let Some(status) = self.status.as_mut() {
                    let refs: Vec<crate::status_file::Ref> =
                        items.iter().map(|i| crate::status_file::Ref::new(i.bundle, i.type_id, i.type_index)).collect();
                    status.observe_cleared(&refs);
                }
                let groups: Vec<RowKey> = items
                    .iter()
                    .map(|i| RowKey { group: run.activity.group_of(i.bundle), kind: i.type_id, index: i.type_index })
                    .collect();
                let reports = &mut self.run.as_mut().expect("checked").reports;
                for k in groups {
                    reports.forget(&k);
                    self.encoders.forget(&k);
                    // What a public area serves (`apply_change`): there, and in an instance opened later, the old value would stay.
                    let routed = self.routed_consoles.contains(&k) || (self.encoders.interactable() && !self.rows.is_listed(&k));
                    if self.rows.reset(k) && routed {
                        if let (Some(row), Some((mh, q))) = (self.rows.get(&k), self.interaction_link.as_ref()) {
                            public_row_links().route_row(*mh, Arc::as_ptr(q) as usize, k, row);
                        }
                    }
                }
            }
            SidecarMsg::Phase { index, name, name_hash, slice_hash, region } => {
                // While a wipe runs they are still to be taken away.
                if self.wipe.is_none() {
                    // Enemies stay on the list: the wipe takes away whoever still stands from an earlier phase, and a mission's
                    // scripts then place them again. Left alone, the old bodies stood in the new world, whole and frozen.
                    self.phase_placed.retain(|k| k.kind != crate::row_encoders::KIND_OBJECT);
                }
                let name_hash = name_hash
                    .as_ref()
                    .and_then(hash_value)
                    .unwrap_or_else(|| crate::incident_catalog::fnv1(name.as_deref().unwrap_or("")));
                let by_hash = region.is_none()
                    && !run.activity.regions.contains_key(&index)
                    && !run.activity.phase_slices.contains_key(&name_hash);
                let region = region.or_else(|| run.activity.region_of_phase(index, name_hash, slice_hash.as_ref().and_then(hash_value)));
                // D1_AH_SCRIPTS_INTRO_EXIT_MOVE: the live host ran phase 2 of A Stranger's Call in
                // the public set 160, not the intro variant 161 the region hash alone names.
                let region = match region {
                    Some(r) if by_hash && self.config.intro_exit_move && index >= 1 && run.activity.start == Some(r) => {
                        match run.activity.public_twins.get(&r) {
                            Some(&t) => {
                                tracing::info!(
                                    "⭐ script bridge: phase {index} resolves to the start slice set {r}, the intro's variant; it runs in its public twin {t} (D1_AH_SCRIPTS_INTRO_EXIT_MOVE)"
                                );
                                Some(t)
                            }
                            None => region,
                        }
                    }
                    other => other,
                };
                if let Some(status) = self.status.as_mut() {
                    status.set_phase(index, name.as_deref());
                }
                if SUBCLASS_PHASES.iter().any(|(a, p)| *a == run.activity.index && Some(*p) == name.as_deref()) {
                    give_midway(&self.rewards, &self.players, run.activity.hash);
                }
                let begins_here = index > 0
                    && run.mission_phase.is_none()
                    && self.start_phase.get(&run.activity.index) == Some(&index);
                let before = run.mission_phase.replace(MissionPhase {
                    index: index as i32,
                    name_hash,
                    bubble: region.map_or(-1, |r| (r >> 3) as i32),
                });
                tracing::info!(
                    "⭐ script bridge: {} mission phase {index} {:?} (region {region:?})",
                    run.activity.activity,
                    name.as_deref().unwrap_or("")
                );
                if let Some(n) = name.clone().filter(|n| !n.is_empty()) {
                    run.board_page = crate::scoreboard_rows::raid_page(&run.activity.world, &n);
                    if let Some(round) = crate::elders_score::round_of(&n) {
                        match run.elders.as_mut() {
                            // The same round again after a wipe is not done yet.
                            Some(score) => if score.round < round {
                                let word = score.round_done(round, now);
                                tell_points(&self.rewards, present_of(&self.players, &self.left_players), &word, run.activity.hash);
                            }
                            None => run.elders = Some(crate::elders_score::Score::new(round, now)),
                        }
                    }
                    use crate::encounter_framework::Event;
                    self.framework_events.push(if begins_here { Event::ScriptsBeginAt(n) } else { Event::ScriptPhase(n) });
                }
                // F54: the live A Guardian Rises host armed the player bundle (+8, +9 = 1) 3 s after
                // the rifle's checkpoint (527 s); our scripts' phase 3 is the rifle in hand.
                if unarmed_until(run.activity.index).is_some_and(|p| index as i32 >= p) {
                    let key = RowKey {
                        group: run.activity.players_group(),
                        kind: crate::row_encoders::KIND_PLAYER_BUNDLE,
                        index: players_0_row(self.rows.rows().map(|(k, _)| k), run.activity.players_group(), &run.activity.world),
                    };
                    if let Some(mut row) = self.rows.get(&key).cloned() {
                        if let Some((_, image)) = row.a.as_mut() {
                            if !bundle_armed(image) {
                                set_bundle_armed(image, true);
                                self.rows.set(key, row);
                                tracing::info!("⭐ script bridge: phase {index}: the player bundle {key} is armed (+8, +9 = 1), as the live host after the rifle (F54)");
                            }
                        }
                    }
                }
                // F37: the live AGR host asked for a slice set only within the bubble the client
                // was in (113 -> 112 in bubble 14, 104 -> 105 in 13; the reveal's 25 -> 26 in 3).
                // The client walked into 24, 96 and 104 itself, and the host sent no request; the
                // list followed the client's own report (`activate_slice`). Run agr3's teleport
                // into 24 reloaded the world under the player.
                run.phase_now = Some(index);
                run.wrath_final_room = run.activity.activity == "raid_promise"
                    && name_hash == crate::incident_catalog::fnv1("guard_boss_phase");
                run.phase_region = region;
                let here = run.current_slice.or(run.believed_slice);
                let walked = region.zip(here).filter(|&(r, c)| r != c && r >> 3 != c >> 3);
                if let Some((r, c)) = walked {
                    if self.config.cine_exit_move
                        && !intro_exit_move(self.config.intro_exit_move, index, c, run.activity.start, r, run.left_start_by_target.is_some())
                        && !cine_exit_move(true, run.activity.end == EndKind::Gameplay, run.cine_set, c, r)
                    {
                        tracing::info!(
                            "script bridge: phase {index}: no cinematic exit from {c} to {r}: armed set {:?}, activity end {:?} (D1_AH_SCRIPTS_CINE_EXIT_MOVE)",
                            run.cine_set, run.activity.end
                        );
                    }
                }
                let walked = match walked {
                    // The lab's D1_AH_SCRIPTS_START_PHASE: the run begins here, there is nothing to walk from.
                    Some(_) if begins_here => None,
                    Some((r, c)) if self.config.force_phase_teleport => {
                        tracing::warn!(
                            "LAB: phase {index} runs in region {r}, another bubble than the client's slice set {c}: it would be walked to (F37); the host teleport path is taken instead unless a move there is already in flight (D1_AH_SCRIPTS_FORCE_PHASE_TELEPORT, not live behaviour)"
                        );
                        None
                    }
                    Some((r, c)) if intro_exit_move(self.config.intro_exit_move, index, c, run.activity.start, r, run.left_start_by_target.is_some()) => {
                        tracing::info!(
                            "⭐ script bridge: phase {index}: the client is still in the intro's start slice set {c}; the host moves it to {r} after the intro (as in the live intro-cinematic captures; D1_AH_SCRIPTS_INTRO_EXIT_MOVE)"
                        );
                        None
                    }
                    Some((r, c)) if cine_exit_move(self.config.cine_exit_move, run.activity.end == EndKind::Gameplay, run.cine_set, c, r) => {
                        tracing::info!(
                            "⭐ script bridge: phase {index}: the client is in {c}, the cinematic slice set the host moved it to, with no player to walk; the host moves it to {r} (R-JEBMVPW7; D1_AH_SCRIPTS_CINE_EXIT_MOVE)"
                        );
                        None
                    }
                    // By the bubble of the phase before, not by where a client says it is: the last report can be any player's.
                    Some((r, c)) if self.config.host_moves.iter().any(|(w, from, to)| w == &run.activity.activity && *to == r && before.as_ref().is_some_and(|p| p.bubble == (*from >> 3) as i32)) => {
                        tracing::info!("⭐ script bridge: phase {index}: the way there ends inside the phase before's area; the host moves the client from {c} to {r} (D1_AH_SCRIPTS_HOST_MOVES)");
                        None
                    }
                    w => w,
                };
                match region {
                    Some(r) if walked.is_some() => tracing::info!(
                        "script bridge: phase {index} runs in region {r}, another bubble than the client's slice set {}: \
                         the client walks there, so no teleport, and the list follows its report (F37)",
                        walked.map_or(0, |(_, c)| c)
                    ),
                    Some(r) if run.believed_slice == Some(r) => tracing::info!(
                        "script bridge: phase {index} runs in region {r}, where the client already is (or is loading); no teleport"
                    ),
                    Some(r) => {
                        run.believed_slice = Some(r);
                        run.host_moved = Some(r);
                        run.move_reached = false;
                        run.moved_in = Some(index);
                        self.region_out = Some(r);
                    }
                    None => {}
                }
                // The cinematic exit is the next phase's only: used above, or not at all.
                run.cine_set = None;
                // The list follows the slice set the phase runs in: a move sends that set's full
                // list (the world's records and the set's own, current values) with the teleport,
                // as the step schedule's move list does, so a row the scripts set there (fg2c: the
                // Tower cinematic /6/1) is one the client holds, not one held back.
                if run.activity.mission_list.is_some() {
                    // The mission host's rule: the phase names the slice set; the list goes out
                    // when the client is in it (now, or at its move: `activate_slice`).
                    // A phase that names no slice set clears it: no relist until one does.
                    run.phase_slice = region;
                    if let Some(r) = region {
                        if run.reported_slice == Some(r) && run.list_slice.is_some() && run.list_slice != Some(r) {
                            if let Some(list) = run.slice_list(r) {
                                tracing::info!(
                                    "script bridge: phase {index} resolves to slice set {r}, where the client is: its list ({} rows) goes out in full",
                                    list.len() + 1
                                );
                                run.list_slice = Some(r);
                                let lifetime = run.activity.lifetime;
                                relist_rows(&mut self.rows, run.skip_key(), list, &[lifetime]);
                            }
                        }
                    }
                } else if let Some(r) = region.filter(|r| walked.is_none() && run.list_slice.is_some() && run.list_slice != Some(*r)) {
                    if let Some(list) = run.slice_list(r) {
                        tracing::info!(
                            "script bridge: phase {index} moves the list to slice set {r} ({} rows, in full)",
                            list.len() + 1
                        );
                        run.list_slice = Some(r);
                        let lifetime = run.activity.lifetime;
                        relist_rows(&mut self.rows, run.skip_key(), list, &[lifetime]);
                    }
                }
                // Run fg2e: the scripts' next steps (the reveal's sleep(4), then the Tower play)
                // wait until the client is in the new slice set and the arrival cushion has passed.
                if self.region_out.is_some_and(|o| Some(o) == region) {
                    let r = self.region_out.expect("checked");
                    tracing::info!(
                        "script bridge: phase {index} moves the client to {r}; the script clock holds until it arrives, then {:.0} s \
                         (D1_AH_SCRIPTS_ARRIVAL_CUSHION, ⚠ a stand-in)",
                        self.config.arrival_cushion.as_secs_f64()
                    );
                    run.arrival = Some(Arrival::Moving { region: r, since: now });
                    run.arrival_in.clear();
                    run.arrival_answers.clear();
                }
                // The cinematic hold ends with the phase that held it (F35). BullShcript puts the
                // lifetime in the hold when a phase's cinematic plays and never takes it out (only
                // a script's set_state does; A Guardian Rises' never sets active), so run agr1 sat
                // at 4 in the highway with no player. The live host went 4 → 3 as the intro phase
                // ended: cinematics finished 473.3 s and 522.8 s, active 527.9 s. A playable
                // activity whose new phase begins with no cinematic playing goes active; a
                // cinematic-only one (the reveal) keeps the hold to its end (4, 6, 8).
                // ⚠ The runtime itself still believes it is in the hold, so a later phase cinematic
                // is not re-held on the wire.
                if run.lifetime_state == 4
                    && run.activity.end == EndKind::Gameplay
                    && self.encoders.playing_cinematics().is_empty()
                {
                    tracing::info!(
                        "⭐ script bridge: phase {index} begins with no cinematic playing: the cinematic hold ends, lifetime 4 -> 3 (F35)"
                    );
                    run.lifetime_state = 3;
                    run.lifetime_unsent = true;
                }
                if index == 0 && self.wipe.is_none() {
                    // A script restart (a new pass through phase 0): the initial state applies again.
                    run.ramp_done = false;
                    run.ramp_swallow_logged = false;
                    run.start_ramp = 0;
                }
                // D1_AH_SCRIPTS_START_PHASE (lab): the skipped phases never set the lifetime to the
                // hold or released it (F35), so the client sat in pregame with no spawn (run gh60).
                // The first phase of a later start brings it there as a normal run does: 4, then 3.
                if index > 0
                    && self.start_phase.get(&run.activity.index) == Some(&index)
                    && run.start_ramp == 0
                    && run.lifetime_state < 3
                    && run.activity.end == EndKind::Gameplay
                {
                    tracing::info!(
                        "⭐ script bridge: {} starts at phase {index}: lifetime brought to gameplay as the skipped phases would have (D1_AH_SCRIPTS_START_PHASE, lab)",
                        run.activity.activity
                    );
                    run.start_ramp = 3;
                    run.ramp_armed_at = Some(now);
                }
                self.set_lifetime();
                if self.hard_wipe {
                    self.encounter_started(index);
                }
            }
            SidecarMsg::Event { bundle, event_id, state, reason } => {
                tracing::info!(
                    "script bridge: public event {event_id:?} of bundle {bundle:#010x}: {state}{}",
                    reason.map(|r| format!(" ({r})")).unwrap_or_default()
                );
            }
            SidecarMsg::ActivityFlag { hash, active, player } if self.encoders.interactable() => {
                // The flag is a list of raw u32 name hashes in the player bundle (+0x4C count,
                // +0x50 hashes, capacity 8). In one live capture the host set it in every slot row at
                // once, around the objective's start, and cleared it at its completion: here it follows
                // the scripts' own order, with no delay added. A flag of one player's goes into his bundle alone.
                let held = match &player {
                    Some(p) => run.player_flags.entry(p.clone()).or_default(),
                    None => &mut run.activity_flags,
                };
                if !active {
                    held.retain(|h| *h != hash);
                } else if !held.contains(&hash) {
                    held.push(hash);
                }
                let count = held.len();
                if let (Some((mh, q)), None) = (self.interaction_link.as_ref(), &player) {
                    public_row_links().route_flags(*mh, Arc::as_ptr(q) as usize, &run.activity_flags);
                }
                self.write_player_flags();
                tracing::info!(
                    "⭐ script bridge: activity flag {hash:#010x} {}: {count} in the rows of {} (D1_AH_SCRIPTS_INTERACTABLE)",
                    if active { "set" } else { "cleared" },
                    player.as_deref().unwrap_or("every player"),
                );
            }
            SidecarMsg::Announce { name_hash, player } => self.announce(name_hash, player.as_deref()),
            SidecarMsg::TakesPart { player } => {
                let who = self.area_user(&player).map(|u| u.who.clone());
                if let Some((a, who)) = self.ambient.as_mut().zip(who) {
                    a.callers.push(who);
                }
            }
            SidecarMsg::Spend { item, player } => self.item_presented(item, &player),
            SidecarMsg::Reward { prize, player } => {
                let caller = player.and_then(|p| self.area_user(&p).map(|u| u.key));
                if let Some(a) = self.ambient.as_mut() {
                    a.prize = Some((prize, caller));
                }
            }
            SidecarMsg::PatrolMission { reputation, glimmer, xp, incident, coins } => {
                let kind = incident.and_then(|name| self.config.incidents.index_of(name)).and_then(crate::completion::patrol_kind);
                if let Ok(mut rewards) = self.rewards.lock() {
                    for c in present_of(&self.players, &self.left_players) {
                        if let Err(e) = rewards.patrol_mission(c, reputation, glimmer, xp, coins) {
                            tracing::warn!("patrol mission for {c:?}: {e}");
                        }
                        if let Some(Err(e)) = kind.map(|k| rewards.medal(c, k, 0)) {
                            tracing::warn!("patrol mission's kind for {c:?}: {e}");
                        }
                    }
                }
                tracing::info!("⭐ script bridge: a patrol mission is done: {reputation} Vanguard reputation, {glimmer} Glimmer, {coins} Strange Coins and {xp} XP each");
                if let Some(name) = incident {
                    self.say_patrol_done(name);
                }
            }
            SidecarMsg::PrisonRound { round } => {
                if let Ok(mut rewards) = self.rewards.lock() {
                    for c in present_of(&self.players, &self.left_players) {
                        if let Err(e) = rewards.prison_round(c, round) {
                            tracing::warn!("the Prison's round {round} for {c:?}: {e}");
                        }
                    }
                }
                tracing::info!("⭐ script bridge: round {round} of the Prison is won: paid to each player");
            }
            SidecarMsg::ActivityFlag { hash, active, .. } => {
                tracing::warn!("script bridge: activity flag {hash:#010x} = {active} has no 56578 encoding yet; not sent");
            }
            SidecarMsg::WrathCache { player } => {
                if run.wrath_final_room && !run.complete && !run.wrath_claims.contains(&player) && !player.is_empty() {
                    let mut roster = present_of(&self.players, &self.left_players).filter(|c| player_key(c) == player);
                    if let (Some(c), None) = (roster.next(), roster.next()) {
                        if let Ok(mut rewards) = self.rewards.lock() {
                            match rewards.wrath_cache(c, run.activity.hash) {
                                Ok(()) => { run.wrath_claims.insert(player); }
                                Err(e) => tracing::warn!("Wrath cache for {c:?}: {e}"),
                            }
                        }
                    }
                }
            }
            SidecarMsg::ActivityComplete {} => {
                run.complete = true;
                if let Some(j) = self.journal.take() {
                    j.over();
                }
                if self.scoreboard {
                    // `board_live`, spelled out: `run` is borrowed from `self` here.
                    let listed = self.encoders.rows_here(u32::from(run.activity.index)) && !self.encoders.rows_here(u32::MAX);
                    Self::send_scoreboard(&mut self.rows, run, &self.players, listed.then_some(&self.left_players), now);
                }
                self.framework_events.push(crate::encounter_framework::Event::ActivityCompleted);
                // Run fg2h: the profile's completion goes now, in the 965 chain's tick, as the
                // live host's did; the grant waits for the results.
                // ⚠ Lab only: a remap served this activity for another the client launched; the
                // client's current activity is that one, so it is completed too (run fg2i).
                let stood_in = self.remapped_launch.filter(|h| *h != 0 && *h != run.activity.hash);
                let playlist = Some(grant_hash(self.launched_playlist, run.activity.hash)).filter(|h| *h != run.activity.hash && Some(*h) != stood_in);
                if let Some(h) = stood_in {
                    tracing::warn!(
                        "⚠ script bridge: the remap stood in for {h:#010x} (D1_AH_ACTIVITY_REMAP): completing it too, \
                         aside (lab only; field [6] and the grant stay {}'s)",
                        run.activity.activity
                    );
                }
                if let Ok(mut rewards) = self.rewards.lock() {
                    for c in &self.players {
                        if run.activity.hash != 0 {
                            if let Err(e) = rewards.activity_completed(c, run.activity.hash) {
                                tracing::warn!("completion of {:#010x} for {c:?}: {e}", run.activity.hash);
                            }
                        }
                        // Aside (run fg2j): the profile's current activity stays the served one.
                        for h in stood_in.into_iter().chain(playlist) {
                            if let Err(e) = rewards.activity_completed_aside(c, h) {
                                tracing::warn!("completion aside of {h:#010x} for {c:?}: {e}");
                            }
                        }
                    }
                }
                if let Some(mut score) = run.elders.take() {
                    let word = score.round_done(0, now);
                    tell_points(&self.rewards, present_of(&self.players, &self.left_players), &word, run.activity.hash);
                }
                // What a strike bounty asks of the whole run; told under the playlist, as the completion is.
                if let Ok(mut rewards) = self.rewards.lock() {
                    for c in present_of(&self.players, &self.left_players) {
                        let score = crate::scoreboard_rows::native_identity(&c.identity).and_then(|i| run.score.get(&i)).cloned().unwrap_or_default();
                        for word in run_words(&score, run.wiped) {
                            if let Err(e) = rewards.medal(c, word, playlist.unwrap_or(run.activity.hash)) {
                                tracing::warn!("{word} for {c:?}: {e}");
                            }
                        }
                    }
                }
                let player = present_of(&self.players, &self.left_players).next().map(|c| {
                    u64::from_le_bytes(c.identity.get(..8).and_then(|b| b.try_into().ok()).unwrap_or([0; 8]))
                });
                match (run.activity.hashes, player) {
                    (Some(hashes), Some(player)) => {
                        let body = CompletionBody {
                            // A stand-in: the live word is per instance and consecutive per member.
                            instance_word: self.host_id as u32,
                            host: self.host_id,
                            player,
                            hashes,
                            end: run.activity.end,
                        };
                        tracing::info!(
                            "⭐ script bridge: {} complete; host incidents {:?} with one 0x80800595 body",
                            run.activity.activity,
                            crate::completion::chain(run.activity.end)
                        );
                        self.bodies_pending.push_back((crate::completion::chain(run.activity.end), None));
                        let image = body.image();
                        let codec = self.codec.get_or_insert_with(|| (self.config.codec)());
                        codec.submit(CodecJob::Object { tag: crate::completion::BODY_TAG, image });
                    }
                    (None, _) => tracing::warn!(
                        "** NAMED GATE ** script bridge: the scripts completed {}, but incident 965 is not \
                         sent: its body needs the activity's manifest hashes (hash=, type=, type2=, place=)",
                        run.activity.activity
                    ),
                    (_, None) => tracing::warn!(
                        "** NAMED GATE ** script bridge: {} completed with no joined player; incident 965 not sent",
                        run.activity.activity
                    ),
                }
            }
            SidecarMsg::Ended {} => {
                run.ended = true;
                run.ended_at = Some(now);
                let outcome = if run.complete { ActivityOutcome::Completed } else { ActivityOutcome::EndedIncomplete };
                tracing::info!("⭐ script bridge: {} ended ({outcome:?})", run.activity.activity);
                // Granted at the results (6) already, unless the run ended without them.
                let mut run = self.run.take().expect("checked");
                self.reward(&mut run, outcome);
                // Run fg2j: a cinematic-only activity's 8 ends it for the client; the live host
                // then reset the profile's current activity (`ffff`).
                if run.activity.end == EndKind::Cinematic && run.activity.hash != 0 {
                    if let Ok(mut rewards) = self.rewards.lock() {
                        for c in &self.players {
                            if let Err(e) = rewards.activity_ended(c, run.activity.hash) {
                                tracing::warn!("end of {} for {c:?}: {e}", run.activity.activity);
                            }
                        }
                    }
                }
                self.run = Some(run);
            }
            SidecarMsg::HardWipeArmed { armed } => {
                // The arming is the `hardWipeGlobals` row (sent with the rows); the wipe itself is
                // `all_dead` / the sidecar's `hard_wipe`.
                tracing::info!(
                    "script bridge: hard wipe {} for this phase (hardWipeGlobals row)",
                    if armed { "armed" } else { "disarmed" }
                );
                self.wipe_armed = armed;
                if !armed && self.wipe.is_some() {
                    self.wipe_end("the scripts disarmed the zone");
                }
            }
            SidecarMsg::AllDead { dead: false } => tracing::info!("script bridge: the scripts report a player alive again"),
            SidecarMsg::AllDead { .. } => {
                // D1_AH_HARD_WIPE: the scripts' own `all_dead` starts the timed wipe too, when our
                // own count of death reports has not (the client's 2079s are the primary signal).
                if self.hard_wipe {
                    self.wipe_begin(now);
                }
                tracing::warn!("script bridge: the scripts report every player dead (the activity framework decides the wipe; no 56578 handshake yet)");
                self.framework_events.push(crate::encounter_framework::Event::AllPlayersDead);
            }
            SidecarMsg::RespawnOpen {} => {
                if self.wipe.is_none() && self.encoders.zones_hold() {
                    self.wipe_light_on(Some("a player nobody could get up"), now);
                }
            }
            SidecarMsg::TickDone { .. } => run.ticks_out = run.ticks_out.saturating_sub(1),
            SidecarMsg::Log { text } if text.starts_with(ASSIST_LOG_PREFIX) => {
                tracing::warn!("sidecar: {text}");
                if let Some(status) = self.status.as_mut() {
                    status.note_assist(&text);
                }
            }
            SidecarMsg::Log { text } => tracing::info!("sidecar: {text}"),
            SidecarMsg::Error { text, fatal } => {
                if fatal {
                    Self::halt(run, format!("the sidecar refused the session: {text}"));
                } else {
                    tracing::warn!("sidecar error: {text}");
                }
            }
            SidecarMsg::Done {} | SidecarMsg::Snapshot {} | SidecarMsg::Bye {} => {}
        }
    }

    /// `D1_AH_SCRIPTS_SCOREBOARD`: the world's kind-15 scoreboard row (A), one player row per joined
    /// player with this run's numbers; its only publisher. Set at the completion, before the completion
    /// incidents and the lifetime-7 change (sense49: it must reach the client at least one sensor
    /// resend, ~10 s, before the 7); kept set afterwards so a later full list carries it. `live` holds where
    /// [`Self::board_live`] does, and names who left: they keep no row, and a raid has its own columns
    /// with `own_rules`.
    fn send_scoreboard(
        rows: &mut RowTable,
        run: &mut Run,
        players: &[CharacterRef],
        live: Option<&std::collections::BTreeSet<[u8; 8]>>,
        now: Instant,
    ) {
        use crate::pvp::{PlayerStatsEntry, ScoreboardState};
        if run.lifetime_state >= 7 {
            tracing::warn!("script bridge: scoreboard not sent: the lifetime is already {} (D1_AH_SCRIPTS_SCOREBOARD)", run.lifetime_state);
            return;
        }
        // The activity's own sensor group (its lifetime row's): 0x4786C0E0 for most activities,
        // not all of them (worlds/activities.tsv).
        let key = RowKey { group: run.activity.lifetime.group, kind: crate::row_encoders::KIND_SCOREBOARD, index: 0 };
        let Some(held) = rows.get(&key).cloned() else {
            if !std::mem::replace(&mut run.board_missing_logged, true) {
                tracing::warn!("script bridge: scoreboard not sent: the world's list has no row {key} (D1_AH_SCRIPTS_SCOREBOARD)");
            }
            return;
        };
        let players: Vec<&CharacterRef> = match live {
            Some(left) => present_of(players, left).collect(),
            None => players.iter().collect(),
        };
        let state = ScoreboardState {
            global: Vec::new(),
            notifications: Vec::new(),
            players: players
                .iter()
                .map(|c| {
                    let score = crate::scoreboard_rows::native_identity(&c.identity).and_then(|i| run.score.get(&i)).cloned().unwrap_or_default();
                    PlayerStatsEntry { character_key: player_key(c), stats: score.stats(), team: None }
                })
                .collect(),
            teams: Vec::new(),
        };
        let by_key: HashMap<String, [u8; 8]> =
            players.iter().filter_map(|c| Some((player_key(c), crate::scoreboard_rows::native_identity(&c.identity)?))).collect();
        let raid = live.is_some() && run.own_rules;
        let columns = raid.then(|| crate::scoreboard_rows::raid_columns(&run.activity.world)).flatten().unwrap_or_default();
        // Only a raid's phases name a page; anywhere else it stays the hash of nothing.
        let page = if raid { run.board_page } else { crate::scoreboard_rows::NONE_HASH };
        let mut image = crate::scoreboard_rows::image(&state, &columns, &|k| by_key.get(k).copied());
        let at = crate::scoreboard_rows::CATEGORY;
        image[at..at + 4].copy_from_slice(&page.to_le_bytes());
        let changed = rows.set(key, Row { has_a: true, has_b: held.has_b, a: Some((crate::scoreboard_rows::TAG, image)), b: held.b });
        // The table keeps the held row's shape: a list that names the row without an A value
        // would drop the image, so say so instead of claiming a send.
        if rows.get(&key).is_none_or(|r| r.a.is_none()) {
            if !std::mem::replace(&mut run.board_missing_logged, true) {
                tracing::warn!("script bridge: scoreboard not sent: the world's list names row {key} without an A value (D1_AH_SCRIPTS_SCOREBOARD)");
            }
            return;
        }
        if run.complete {
            run.score_sent_at = Some(now);
        } else if !changed {
            return;
        }
        tracing::info!(
            "⭐ script bridge: scoreboard{}: {} player(s), {} columns, page {page:#010x}, scores {:?} (D1_AH_SCRIPTS_SCOREBOARD)",
            if run.complete { "" } else { " (live)" },
            players.len(),
            columns.player.len(),
            run.score.values().collect::<Vec<_>>(),
        );
    }

    fn apply_change(&mut self, mut c: ItemChange, now: Instant) {
        // The live board has one publisher ([`Self::send_scoreboard`]).
        if c.kind == "scoreboard" && self.run.as_ref().is_some_and(|r| self.board_live(r.activity.index)) {
            return;
        }
        self.sandbox_scaled(&mut c);
        if let Some(run) = self.run.as_ref() {
            let row = (c.item.bundle, c.item.type_id, c.item.type_index);
            let heroic = KETCH_SECRET.contains(&run.activity.index);
            let card = row.0 == KETCH_DOOR.0 && matches!(row.1, crate::row_encoders::KIND_PLAYER_OBJECTIVE | crate::row_encoders::KIND_SEQUENCE) && KETCH_CARD.contains(&row.2);
            if (row == KETCH_DOOR || card) && (!heroic || run.wiped) {
                return;
            }
            if row == KETCH_CLEARED && heroic && c.state.get("state").and_then(Value::as_u64) == Some(3) {
                give_midway(&self.rewards, &self.players, run.activity.hash);
            }
        }
        if let Some(status) = self.status.as_mut() {
            status.observe_change(crate::status_file::Ref::new(c.item.bundle, c.item.type_id, c.item.type_index), &c.kind, &c.state);
        }
        // A filter names a player by his key; on the wire that is his bundle's row.
        let players = if c.kind == "objectFilter" { self.bundles_by_label() } else { HashMap::new() };
        let Some(run) = self.run.as_mut() else { return };
        if c.kind == "lifetime" {
            // `set_respawn_point(slice_set, name)` in the scripts; null takes it away, and a change without it says nothing.
            let point = c.state.get("respawnPoint").filter(|_| self.encoders.squad_generation()).map(|p| {
                let word = |k: &str| p.get(k).and_then(Value::as_u64).and_then(|v| u32::try_from(v).ok());
                word("sliceSet").zip(word("name"))
            });
            if let Some(point) = point.filter(|p| *p != run.respawn_point.flatten()) {
                run.respawn_point = Some(point);
                run.lifetime_unsent = true;
                self.set_lifetime();
            }
            let Some(run) = self.run.as_mut() else { return };
            // `set_quarantine(slice_set, volume, name)`, in the same way. Eight slice sets make a bubble.
            let place = c.state.get("quarantine").filter(|_| self.encoders.squad_generation()).map(|q| {
                let word = |k: &str| q.get(k).and_then(Value::as_u64).and_then(|v| u32::try_from(v).ok());
                let row: ItemRef = serde_json::from_value(q.get("volume")?.clone()).ok()?;
                let volume = MappedRef { group: run.activity.group_of(row.bundle), kind: row.type_id, index: row.type_index };
                Some(crate::row_encoders::Quarantine { bubble: word("sliceSet")? >> 3, volume, point: word("name")? })
            });
            if let Some(place) = place.filter(|q| *q != run.quarantine.flatten()) {
                run.quarantine = Some(place);
                run.lifetime_unsent = true;
                self.set_lifetime();
            }
            let Some(run) = self.run.as_mut() else { return };
            let state = c.state.get("state").and_then(Value::as_i64).unwrap_or(-1);
            let ours = lifetime_wire_state(state, run.activity.end);
            if let Some(wire) = c.wire.as_ref().and_then(|w| w.get("phase")) {
                if wire.as_i64() != ours.map(i64::from) && !run.wire_disagreed {
                    run.wire_disagreed = true;
                    tracing::warn!(
                        "script bridge: the sidecar maps lifetime {state} to {wire}, the host to {ours:?} \
                         ({:?} activity; notes/ps4-56578-wire-catalog-2026-11-05.md); the host's stands",
                        run.activity.end
                    );
                }
            }
            match ours {
                // D1_AH_HARD_WIPE: a wipe in progress owns the lifetime (the 0 then 3 of its steps); the
                // scripts' own reset of the phase does not move it until the results (6 and up).
                Some(s) if self.wipe.is_some() && s < 6 => {
                    tracing::debug!("script bridge: lifetime {s} (script state {state}) skipped: a hard wipe is running (D1_AH_HARD_WIPE)");
                }
                // After the ramp, and while it steps, the scripts' initial state (below 3) does not
                // drag the lifetime back; the next phase 0 (a restart) clears this.
                Some(s) if (run.ramp_done || matches!(run.start_ramp, 1 | 2)) && s < 3 => {
                    if run.ramp_swallow_logged {
                        tracing::debug!("script bridge: lifetime {s} (script state {state}) skipped after the start phase or a wipe; it stays {}", run.lifetime_state);
                    } else {
                        run.ramp_swallow_logged = true;
                        tracing::info!(
                            "script bridge: lifetime {s} (script state {state}) is the scripts' initial state, skipped after the start phase or a wipe; it stays {}",
                            run.lifetime_state
                        );
                    }
                }
                Some(s) => {
                    if matches!(run.start_ramp, 1 | 2) {
                        // A genuine scripted value (3 or more) mid-ramp ends the ramp and applies.
                        run.start_ramp = 0;
                        run.ramp_done = true;
                    }
                    if s != run.lifetime_state {
                        tracing::info!("⭐ script bridge: lifetime {} -> {s} (script state {state})", run.lifetime_state);
                    }
                    if run.start_ramp == 3 {
                        run.start_ramp = 1; // the scripts' first value is in: the ramp follows it
                    }
                    if s != run.lifetime_state {
                        run.lifetime_unsent = true;
                    }
                    let here = run.current_slice.or(run.believed_slice);
                    if cine_arm(run.lifetime_state, s, here, run.host_moved, run.moved_in, run.phase_now) {
                        run.cine_set = here;
                        tracing::info!("script bridge: cinematic hold in slice set {here:?}, the host's move of phase {:?}: the next phase may move the client out (D1_AH_SCRIPTS_CINE_EXIT_MOVE)", run.moved_in);
                    } else if self.config.cine_exit_move && run.lifetime_state == 3 && s == 4 {
                        tracing::info!(
                            "script bridge: cinematic hold not armed for the exit: client in {here:?}, host moved it to {:?} in phase {:?}, phase now {:?} (D1_AH_SCRIPTS_CINE_EXIT_MOVE)",
                            run.host_moved, run.moved_in, run.phase_now
                        );
                    }
                    run.lifetime_state = s;
                    if let Some(at) = run.score_sent_at.filter(|_| s == 7) {
                        let secs = now.saturating_duration_since(at).as_secs_f32();
                        if secs < 10.0 {
                            tracing::warn!("script bridge: scoreboard sent {secs:.1} s before lifetime 7 (needs >= ~10 s, sense49)");
                        }
                    }
                    self.set_lifetime();
                    if s == 6 {
                        // Rewards at the results: the post-game (7) shows what the profile holds.
                        let mut run = self.run.take().expect("checked");
                        let outcome = if run.complete { ActivityOutcome::Completed } else { ActivityOutcome::EndedIncomplete };
                        self.reward(&mut run, outcome);
                        self.run = Some(run);
                    }
                }
                None => tracing::warn!("script bridge: lifetime state {state} has no 56578 value; not sent"),
            }
            return;
        }
        if run.stand_in {
            if run.unsupported.insert(format!("stand-in {}", c.kind)) {
                tracing::warn!("script bridge: {} rows are stand-ins (no content export); not sent", c.kind);
            }
            return;
        }
        if c.kind == "loot" {
            let row = (c.item.bundle, c.item.type_index);
            let material = c.wire.as_ref().and_then(|w| w.get("material")).and_then(Value::as_u64);
            match material.filter(|_| c.state.get("enabled") == Some(&Value::Bool(true))) {
                Some(m) => run.loot_materials.insert(row, m as u32),
                None => run.loot_materials.remove(&row),
            };
        }
        let group = run.activity.group_of(c.item.bundle);
        let run_lifetime_group = run.activity.lifetime.group;
        let key = RowKey { group, kind: c.item.type_id, index: c.item.type_index };
        let groups = run.activity.bundle_groups.clone();
        let map = move |v: &Value| -> Option<MappedRef> {
            if let Some(player) = v.get("player").and_then(Value::as_str) {
                return players.get(player).copied();
            }
            let r: ItemRef = serde_json::from_value(v.clone()).ok()?;
            let group = groups.get(&r.bundle).copied().unwrap_or(r.bundle);
            Some(MappedRef { group, kind: r.type_id, index: r.type_index })
        };
        let ctx = EncodeContext { stamp_tick: self.rows.tick(now), machine: run.activity.machine() };
        // The base image a change builds on: the row's served value (the world's list, the table's
        // current value), else the step schedule's value for the record, else the bare row. The
        // scripts change only the fields they own (a cinematic's start, counter and playing).
        let held = self.rows.get(&key).cloned();
        let base = held
            .clone()
            .filter(|r| r.a.is_some() || r.b.is_some())
            .or_else(|| run.activity.served_value(&key))
            .or(held);
        if matches!(key.kind, crate::row_encoders::KIND_SQUAD | crate::row_encoders::KIND_ACTOR) {
            if self.wipe.is_some_and(|w| w.step < WIPE_STEPS.len() && ctx.stamp_tick >= w.start + WIPE_TAKE_AWAY) {
                return; // from the scripts a wipe is about to start again: nobody joins the world it empties
            }
            self.phase_placed.insert(key);
        }
        // An object that was there before this phase stays, as the scripts' own reset leaves it.
        let made = key.kind == crate::row_encoders::KIND_OBJECT
            && c.state.get("present").and_then(Value::as_bool) == Some(true)
            && self.encoders.object_up(&key).is_none();
        if made {
            if self.wipe.is_some_and(|w| w.step < WIPE_STEPS.len() && ctx.stamp_tick >= w.start + WIPE_TAKE_AWAY) {
                return;
            }
            self.phase_placed.insert(key);
        }
        if key.kind == crate::row_encoders::KIND_PLAYER_OBJECTIVE {
            self.note_event((c.item.bundle, c.item.type_index), &c.state);
        }
        if let (Some(a), Some(n)) = (self.ambient.as_mut(), c.state.pointer("/capturable/resetStamp").and_then(serde_json::Value::as_u64)) {
            a.zone_resets.insert((c.item.bundle, c.item.type_index), n as u32);
        } else if let Some(zone) = c.state.get("capturable").filter(|z| z.get("locked").and_then(serde_json::Value::as_bool) == Some(false)) {
            let stamp = zone.get("resetStamp").and_then(serde_json::Value::as_u64).unwrap_or(0);
            self.mission_zone = Some(((c.item.bundle, c.item.type_index), stamp as u32));
        }
        let shared = self.ambient.is_none() && self.beside_ambient.is_some() && !self.rows.is_listed(&key);
        self.encoders.set_squads_from(self.beside_ambient.filter(|_| shared).unwrap_or(0));
        match self.encoders.encode(key, &c.kind, &c.state, base.as_ref(), ctx, &map) {
            Encoded::Row(mut row) => {
                // A trigger armed again soon after its report: the client's clock may be ahead of ours, and one armed at a tick
                // before its last report never reports again.
                if let (Some(told), Some((crate::row_encoders::TAG_PLAYER_TRIGGER, image))) = (self.trigger_told.get(&key), row.a.as_mut()) {
                    let armed = u32::from_le_bytes(image[4..8].try_into().expect("8 bytes"));
                    image[4..8].copy_from_slice(&armed.max(told + 1).to_le_bytes());
                }
                // F52: a rule's prop carries the live host's device command (at rest until armed), unless the scripts order it.
                if key.kind == crate::row_encoders::KIND_OBJECT && c.state.get("device").is_none_or(Value::is_null) {
                    let run = self.run.as_ref().expect("checked");
                    if self.config.device_rules.iter().any(|r| r.activity == run.activity.index && r.object == key) {
                        let armed = run.devices_armed.contains(&key);
                        if let Some((_, image)) = row.a.as_mut() {
                            if armed {
                                self.encoders.order_device(&key, image, 1.0);
                            } else {
                                crate::row_encoders::rest_device(image);
                            }
                        }
                    }
                }
                if self.encoders.device_rests(&key, ctx.stamp_tick) {
                    let run = self.run.as_mut().expect("checked");
                    if !run.device_orders.iter().any(|(_, k)| *k == key) {
                        run.device_orders.push((now + Duration::from_millis(u64::from(1000 / TICK_HZ * crate::row_encoders::REST_TICKS)), key));
                    }
                }
                let created = key.kind == crate::row_encoders::KIND_OBJECT
                    && row.a.as_ref().is_some_and(|(_, image)| image.get(8) == Some(&1));
                let objective = (key.kind == crate::row_encoders::KIND_SQUAD).then(|| squad_objective(&row)).flatten();
                // D1_AH_SCRIPTS_INTERACTABLE: a row this bridge's list does not name goes on to the
                // public instances beside it, which may list it (the live public host served it).
                // So does a console (a placement with an interactable) and its filter when the list
                // does name them: one armed after the client entered the public area is listed on
                // both sides, and without this the public instance kept its bare row (#1551).
                let console = key.kind == crate::row_encoders::KIND_OBJECT_FILTER
                    || (key.kind == crate::row_encoders::KIND_OBJECT
                        && c.state.get("interactable").is_some_and(|i| !i.is_null()));
                // A reset's value has no interactable: one that was routed stays routed (a wipe).
                let console = self.encoders.interactable() && (console || self.routed_consoles.contains(&key));
                if console {
                    self.routed_consoles.insert(key);
                }
                let route = (self.encoders.interactable() && (console || !self.rows.is_listed(&key))).then(|| row.clone());
                // Never a lifetime-group row: the run's own lifetime record stays in this bridge.
                let to_ambient = self
                    .ambient
                    .as_ref()
                    .filter(|_| key.group != run_lifetime_group && key.kind != crate::row_encoders::KIND_LIFETIME)
                    .map(|a| (a.route, a.owner, row.clone()));
                let changed = self.rows.set(key, row);
                if key.kind == crate::row_encoders::KIND_SQUAD {
                    // More bodies in the same generation: what the client last said holds for the new total.
                    self.squad_report(key);
                }
                if let (Some(row), true, Some((mh, q))) = (route, changed, self.interaction_link.as_ref()) {
                    public_row_links().route_row(*mh, Arc::as_ptr(q) as usize, key, &row);
                }
                // D1_AH_PUBLIC_AMBIENT: every row the ambient scripts change goes to the public instance.
                if let (Some((route, owner, row)), true) = (to_ambient, changed) {
                    public_row_links().route_row(route, owner, key, &row);
                }
                if let Some(o) = objective {
                    self.objective_due(o);
                }
                if created {
                    self.world_loot_due(key);
                }
            }
            Encoded::Unsupported(why) => {
                let run = self.run.as_mut().expect("checked");
                if run.unsupported.insert(c.kind.clone()) {
                    tracing::warn!("script bridge: {} row {key} not sent: {why}", c.kind);
                }
            }
        }
    }

    /// F46 (run agr30): a placed squad names its objective at `+0` (a kind-3 row of its area). The
    /// live host gave that row a value (28 zero bytes, `0x808004FA`) when the area's squads were
    /// first placed; ours never did, and the hangar's placed squads never got a member. A named
    /// objective with no value yet gets the live one.
    fn objective_due(&mut self, key: RowKey) {
        if self.rows.get(&key).is_some_and(|r| r.a.is_some()) {
            return;
        }
        let has_b = self.rows.get(&key).is_some_and(|r| r.has_b);
        tracing::info!("script bridge: objective {key} named by a placed squad: its live value (28 zero bytes) goes out (F46)");
        let row = Row { has_a: true, has_b, a: Some((crate::row_encoders::TAG_OBJECTIVE, vec![0; crate::row_encoders::OBJECTIVE_SIZE])), b: None };
        // With the row knobs, an objective of a public area goes where its squads' rows go: to the public instance.
        let public = self.encoders.interactable() && self.encoders.squad_generation() && !self.rows.is_listed(&key);
        self.rows.set(key, row.clone());
        if let (true, Some((mh, q))) = (public, self.interaction_link.as_ref()) {
            public_row_links().route_row(*mh, Arc::as_ptr(q) as usize, key, &row);
        }
        // D1_AH_PUBLIC_AMBIENT: this bridge's own frames are dropped, so the instance has to be given the value too.
        if let Some(a) = &self.ambient {
            public_row_links().route_row(a.route, a.owner, key, &row);
        }
    }

    fn reward(&mut self, run: &mut Run, outcome: ActivityOutcome) {
        if run.rewarded {
            return;
        }
        run.rewarded = true;
        if let Some(p) = self.granted.as_ref().filter(|_| self.scoreboard && outcome == ActivityOutcome::Completed) {
            // Unreadable, and not just absent: an earlier grant could not be told from this one's, so no item is shown.
            run.board_items = match std::fs::read_to_string(p) {
                Err(e) if e.kind() != std::io::ErrorKind::NotFound => None,
                read => Some(BoardItems {
                    seen: read.unwrap_or_default().lines().map(str::to_owned).collect(),
                    shown: Default::default(),
                    next: None,
                    until: None,
                }),
            };
        }
        let grant_hash = grant_hash(self.launched_playlist, run.activity.hash);
        let Ok(mut rewards) = self.rewards.lock() else {
            tracing::warn!("rewards for {}: the rewards service lock is poisoned", run.activity.activity);
            return;
        };
        for c in &self.players {
            if let Err(e) = rewards.grant_activity_rewards(c, grant_hash, &outcome) {
                tracing::warn!("rewards for {c:?}: {e}");
                // A playlist the rewards service does not know still grants its member.
                if grant_hash != run.activity.hash {
                    if let Err(e) = rewards.grant_activity_rewards(c, run.activity.hash, &outcome) {
                        tracing::warn!("rewards for {c:?} under the member {:#010x}: {e}", run.activity.hash);
                    }
                }
            }
            // The arc: a completed activity hands off to the next one its row names.
            if let (ActivityOutcome::Completed, Some((index, hash))) = (outcome, run.activity.next) {
                tracing::info!("⭐ script bridge: {} hands off to activity {index} ({hash:#010x})", run.activity.activity);
                if let Err(e) = rewards.activity_hand_off(c, run.activity.hash, index, hash) {
                    tracing::warn!("hand-off for {c:?}: {e}");
                }
            }
        }
    }

    // ── udt 5 ─────────────────────────────────────────────────────────────────────────────────

    /// A member of a shared instance is in the world now. A game drops a list that comes before its
    /// world is built, and the others' lists went out when they arrived: unless one for everyone is
    /// about to go out, this member is owed its own, with the current values (lab two20: the second
    /// player never held the mission's lifetime and stayed on the loading screen).
    pub fn member_arrived(&mut self, member: u64) {
        if self.run.is_some() && !self.rows.full_wanted() && !self.copies_wanted.contains(&member) {
            tracing::info!("script bridge: a later member is in the world; the full list goes out to it alone");
            self.copies_wanted.push_back(member);
        }
    }

    /// A member's game came from slice set `before` to `set`, or has loaded the one it was in anew, by itself: so it puts a
    /// player back who stays out of the place an encounter keeps the party in (the lifetime's quarantine, `0x3F61B0`). It takes
    /// in only the rows of the area its player is in (56578 `0x2D0E45`), so the list that went out as another player came here
    /// first, and all that changed here since this one left, are lost to it. And it takes the area up, and gives the player a
    /// body, only when no row of the set waits for its value (`0x2D1600`): without a list of its own the two games stay out of
    /// step (#1471, #1518). A wipe and a move of the host's send theirs, the move's as the first player arrives; a lone
    /// player gets each set's list on entry, only not that of the set listed last.
    pub fn member_entered(&mut self, member: u64, before: u32, set: u32) {
        let Some(run) = self.run.as_ref() else { return };
        if self.wipe.is_some()
            || matches!(run.arrival, Some(Arrival::Moving { .. }))
            || self.rows.full_wanted()
            || self.copies_wanted.contains(&member)
            || self.alone && before != set && run.list_slice != Some(set)
        {
            return;
        }
        // Who is here already counted the dead; what it runs stays as it is ([`Self::area_passes`] when it goes).
        let here = run.members_in.iter().filter(|s| **s == set).count();
        tracing::info!("⭐ script bridge: member {member}'s game is in slice set {set}, whose list went out before; the full list goes out to it again");
        if here <= usize::from(before == set) {
            self.area_passes(); // the fallen go out before any area is granted
        }
        if self.alone {
            self.rows.request_full();
        } else {
            self.copies_wanted.push_back(member);
        }
    }

    /// The slice sets the members of a shared instance are in now.
    pub fn set_members_in(&mut self, sets: Vec<u32>) {
        if let Some(run) = self.run.as_mut() {
            run.members_in = sets;
        }
    }

    /// Several clients share this bridge from now on (see `crate::shared_scripts`).
    pub fn set_split_authority(&mut self) {
        self.rows.set_split_authority();
    }

    /// The authority table this world's list or join grant gave, with the world's number and the
    /// number of full lists sent to everyone. None while no activity is scripted.
    pub fn world_authority(&self) -> Option<(u64, u64, &d1_oracle::sensor::SensorAuthority)> {
        self.run.as_ref()?;
        Some((self.rows.world_loads, self.shared_lists, self.rows.authority()?))
    }

    /// Give a lone player's game `block` again; whether it was ever its (see [`Rows::renew_authority`]).
    pub fn renew_authority(&mut self, member: u64, block: usize) -> bool {
        let Some(table) = self.rows.renew_authority(block) else { return false };
        self.grant(member, table);
        true
    }

    /// `member`'s game comes back to an area it lost: before its next grant it starts the squads anew.
    pub fn fresh_squads(&mut self, member: u64) {
        self.fresh_wanted.insert(member);
    }

    /// Send `member` this authority table; a newer one replaces one still waiting.
    pub fn grant(&mut self, member: u64, table: d1_oracle::sensor::SensorAuthority) {
        self.grants_wanted.retain(|(m, _)| *m != member);
        self.grants_wanted.push_back((member, table));
    }

    /// A member who holds no area sends no senses, so its own row can never report it loaded
    /// (`D1_AH_SCRIPTS_READY_ON_SENSE`): being in the world makes it ready. `machine` is the first
    /// qword of its identity.
    pub fn guest_ready(&mut self, machine: [u8; 8]) {
        let Some(c) = self.players.iter().find(|c| c.identity.get(..8) == Some(&machine[..])) else { return };
        let key = player_key(c);
        if self.ready_on_sense {
            self.player_ready(&key, None);
        }
    }

    /// Who the frame [`Self::sensor_due`] just returned is for; None is everyone.
    pub fn take_frame_member(&mut self) -> Option<u64> {
        self.frame_member.take()
    }

    /// The next udt 5 frame for a scripted activity, if one is due: the full list, a delta, or a
    /// heartbeat. Also runs the sidecar (events in, the clock). Call it on every poll.
    pub fn sensor_due(&mut self, now: Instant) -> Option<Vec<u8>> {
        self.run.as_ref()?;
        self.status_sync(now);
        self.link_interactions();
        self.link_ready();
        self.link_incidents(now);
        self.link_senses();
        self.skip_due(now);
        self.devices_due(now);
        self.board_items_due(now);
        self.list_retry_due(now);
        self.drive(now);
        self.board_due(now);
        self.wipe_due(now);
        self.record_due();
        if self.replays() {
            return None;
        }
        let mut frame = None;
        // Results come back in submission order: frames and completion bodies.
        while let Some(done) = self.codec.as_mut().and_then(CodecWorker::poll) {
            match done {
                Ok(CodecDone::Frame(r)) => {
                    if let Some(plan) = self.in_flight.take() {
                        frame = frame.or(self.finish(plan, r, now));
                    }
                }
                Ok(CodecDone::Object(r)) => self.body_done(r),
                Err(e) => {
                    if let Some(plan) = self.in_flight.take() {
                        self.finish(plan, Err(e.clone()), now);
                    }
                    for (chain, _) in self.bodies_pending.drain(..) {
                        tracing::warn!("incident chain {chain:?} not sent: {e}");
                    }
                    self.codec = None;
                    break;
                }
            }
        }
        if frame.is_some() {
            return frame;
        }
        let backing_off = self.codec_retry.is_some_and(|t| now < t);
        if self.in_flight.is_none() && !backing_off {
            let fallen = if self.fallen_first { self.rows.plan() } else { None };
            self.fallen_first = fallen.is_some();
            let fresh = || {
                let member = self.grants_wanted.front().map(|g| g.0).filter(|m| self.fresh_wanted.contains(m))?;
                self.fresh_wanted.remove(&member);
                // Who fell stays down: only the squads the scripts hold as placed and whole.
                let plan = self.rows.plan_fresh_squads(|k| self.encoders.stands_whole(k))?;
                self.copy_in_flight = Some(member);
                Some(plan)
            };
            let grant = fallen.or_else(fresh).or_else(|| {
                let (member, table) = self.grants_wanted.pop_front()?;
                let plan = self.rows.plan_grant(table)?;
                self.copy_in_flight = Some(member);
                Some(plan)
            });
            let plan = grant.or_else(|| self.rows.plan()).or_else(|| {
                let member = *self.copies_wanted.front()?;
                let plan = self.rows.plan_copy()?;
                self.copies_wanted.pop_front();
                self.copy_in_flight = Some(member);
                Some(plan)
            });
            if let Some(plan) = plan {
                let codec = self.codec.get_or_insert_with(|| (self.config.codec)());
                codec.submit(CodecJob::Frame(plan.clone()));
                self.in_flight = Some(plan);
                // An inline codec answers at once.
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

    /// `D1_AH_STATUS_FILE`: hand the run's activity and lifetime to the status file and write it if
    /// due. Observes only.
    fn status_sync(&mut self, now: Instant) {
        let (Some(status), Some(run)) = (self.status.as_mut(), self.run.as_ref()) else { return };
        status.set_activity(u32::from(run.activity.index), &run.activity.activity);
        status.set_lifetime(run.lifetime_state);
        status.flush(now);
    }

    /// A completion body came back from the codec: its envelope is ready to send.
    /// F42: the scripts created `key`; if it is a world-loot drop of this activity not yet
    /// announced in this run, announce it (incident 1851 with its `0x80800CB6` body, recipient =
    /// this host's id).
    fn world_loot_due(&mut self, key: RowKey) {
        let Some(run) = self.run.as_mut() else { return };
        let Some(drop) = self.config.world_loot.iter().find(|d| d.activity == run.activity.index && d.row == key).cloned() else {
            return;
        };
        if !run.loot_announced.insert(key) {
            return;
        }
        tracing::info!(
            "⭐ script bridge: {key} created: world-loot drop {{{}, {:#x}}} at {:?} in world {} (incident 1851, F42)",
            drop.key, drop.id, drop.position, drop.world
        );
        self.bodies_pending.push_back((WORLD_LOOT_CHAIN, None));
        let image = drop.image(self.host_id);
        let codec = self.codec.get_or_insert_with(|| (self.config.codec)());
        codec.submit(CodecJob::Object { tag: WORLD_LOOT_TAG, image });
    }

    fn body_done(&mut self, r: Result<(u32, Vec<u8>), String>) {
        let Some((chain, player)) = self.bodies_pending.pop_front() else { return };
        match r.and_then(|(bits, payload)| crate::completion::envelope(chain, &payload, bits)) {
            Ok(image) => match (player, self.ambient.as_mut()) {
                (Some(player), Some(a)) => a.event_out.push_back((player, image)),
                _ => self.incidents_out.push_back(image),
            },
            Err(e) => tracing::warn!("** NAMED GATE ** incident chain {chain:?} not sent: its body did not encode: {e}"),
        }
    }

    fn finish(&mut self, plan: FramePlan, result: Result<crate::row_encoders::EncodedFrame, String>, now: Instant) -> Option<Vec<u8>> {
        let member = self.copy_in_flight.take();
        let failed = |this: &mut Self, plan: FramePlan, e: String| {
            tracing::warn!("udt 5 {} not sent: {e}", if plan.full { "full list" } else { "delta" });
            if let (Some(m), Some(table), false) = (member, plan.authority.clone(), plan.full) {
                if !this.grants_wanted.iter().any(|(w, _)| *w == m) {
                    this.grants_wanted.push_front((m, table));
                }
            }
            this.rows.failed(plan);
            this.codec_retry = Some(now + CODEC_BACKOFF);
            None
        };
        match result {
            Ok(mut f) => {
                // A cinematic-only activity's 6 and 8 went out in one tick on the live hosts: the
                // 8 takes the 6's stamp.
                let lifetime = self.run.as_ref().and_then(|run| {
                    let (_, row) = plan.entries.iter().find(|(k, _)| *k == run.activity.lifetime)?;
                    row.a.as_ref().map(|(_, image)| image[0] as i8)
                });
                let pinned = self.run.as_ref().and_then(|run| match (run.activity.end, run.lifetime_sent, lifetime) {
                    (EndKind::Cinematic, Some((6, at)), Some(8)) => Some(at),
                    _ => None,
                });
                // Never stamp 0 (run fg2f's unanswered list was stamp 0; every answered one was not).
                // D1_AH_HARD_WIPE: the wipe's reset list (lifetime 0) carries the stamp the contract gives it.
                let wipe_pin = if plan.full && lifetime == Some(0) { self.wipe_pin.take() } else { None };
                let stamp = pinned.or(wipe_pin).unwrap_or_else(|| self.rows.tick(now)).max(1);
                match self.rows.stamp_at(&mut f.bytes, f.stamp_bit, plan.init, stamp) {
                Ok(()) => {
                    self.rows.sent(&plan, now);
                    if let (Some(run), true) = (self.run.as_mut(), plan.full) {
                        run.full_at.get_or_insert(now);
                        run.last_full_at = Some(now);
                    }
                    if let (Some(run), Some(value)) = (self.run.as_mut(), lifetime) {
                        run.lifetime_unsent = false;
                        run.lifetime_sent = Some((value, stamp));
                    }
                    self.codec_retry = None;
                    self.frames_sent += 1;
                    self.shared_lists += u64::from(plan.full && member.is_none());
                    self.frame_member = member;
                    dump_frame(stamp, &plan, &f.bytes);
                    tracing::info!(
                        "udt 5 {} ({} rows, stamp {stamp})",
                        if plan.full { "full list, init" } else { "delta" },
                        plan.entries.len(),
                    );
                    Some(f.bytes)
                }
                Err(e) => failed(self, plan, e),
                }
            }
            Err(e) => failed(self, plan, e),
        }
    }
}

/// Stream G's seam (`public_events::BubbleScriptBridge`): a public bubble's host asks the bridge
/// to run its bundles (`active_bundles`) and to start or stop one event (`event_start` /
/// `event_stop`): an event runs from its own bundle's scripts, so its bundle joins or leaves the
/// active set. The sidecar answers `event`; a bundle the activity does not load is refused there.
impl crate::public_events::BubbleScriptBridge for ScriptBridge {
    fn start_bundles(&mut self, host: u64, bundles: &[u32]) -> Result<(), String> {
        if !self.run.as_ref().is_some_and(|r| r.started && r.halted.is_none()) {
            return Err("no scripted activity is running on this bridge".into());
        }
        self.host_id = host;
        self.send(HostMsg::ActiveBundles { bundles: bundles.to_vec(), passed: Vec::new() });
        Ok(())
    }

    fn start_event(&mut self, host: u64, bundle: u32, event: &crate::public_events::ScheduledEvent) -> Result<(), String> {
        if !self.run.as_ref().is_some_and(|r| r.started && r.halted.is_none()) {
            return Err(format!("no scripted activity is running on this bridge to start event {}", event.id));
        }
        self.host_id = host;
        self.send(HostMsg::EventStart { bundle, event_id: event.id });
        Ok(())
    }

    fn stop_event(&mut self, host: u64, bundle: u32, event_id: u32) -> Result<(), String> {
        if !self.run.as_ref().is_some_and(|r| r.started && r.halted.is_none()) {
            return Err(format!("no scripted activity is running on this bridge to stop event {event_id}"));
        }
        self.host_id = host;
        self.send(HostMsg::EventStop { bundle, event_id });
        Ok(())
    }
}

/// ⭐ `D1_AH_UNARMED_UNTIL_PHASE=INDEX:PHASE[,...]`: the activities a Guardian starts unarmed, and
/// the script phase that arms them. F54: the live A Guardian Rises host served the player bundle
/// (`0x808022A5`) with its field-0 bools `+8` and `+9` at 0 from the spawn and set both to 1 three
/// seconds after the rifle's checkpoint (527 s; Codex's #340 audit, notes/ps4-56578-ghost-option-
/// 2026-11-08.md). Our lists served 1 from the start, and the client showed the Ghost over an empty
/// hand until the rifle. `164:3`: A Guardian Rises, armed at its phase 3 (the rifle in hand).
pub fn unarmed_until(activity: u16) -> Option<i32> {
    static TABLE: std::sync::OnceLock<HashMap<u16, i32>> = std::sync::OnceLock::new();
    TABLE
        .get_or_init(|| std::env::var("D1_AH_UNARMED_UNTIL_PHASE").map(|t| parse_unarmed_until(&t)).unwrap_or_default())
        .get(&activity)
        .copied()
}

/// `D1_AH_SCRIPTS_SCOREBOARD=1` (lab; anything else is off).
fn scoreboard_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_SCOREBOARD").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_HARD_WIPE=1` (default off; anything else is off).
pub fn hard_wipe_knob() -> bool {
    std::env::var("D1_AH_HARD_WIPE").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_HARD_WIPE_BY_SCRIPTS=1` (default off; anything else is off).
pub fn hard_wipe_by_scripts_knob() -> bool {
    std::env::var("D1_AH_HARD_WIPE_BY_SCRIPTS").is_ok_and(|v| v.trim() == "1")
}

/// The client's `player_resurrected` (56578 index 3615; `player_spawned` 566 and
/// `player_spawned_initial` 2014 are [`known`]): with them, the end of a wipe.
const INCIDENT_PLAYER_RESURRECTED: u32 = 3615;

/// Wipe contract: every incident body carries an 8-byte key that stayed constant for a whole live run.
/// Whose id it is (host, session or member) is unknown, so ours is derived from this host's id: constant
/// for the run, as observed. The captured value is NOT used: it may identify a live session or player.
/// LAB: replace with the right id once the field is identified.
pub fn wipe_incident_key(host_id: u64) -> [u8; 8] {
    host_id.to_be_bytes()
}

/// A single-session test target ("one capture, two wipes"), not a constant of the game.
/// The first 40 bits of the 3732 packed field of the W1 capture's encounter (the Gorgons): bits 0-10
/// are the constant 00000001100, bits 11-39 the bubble's 29-bit constant.
/// LAB: the constant is per bubble and not decodable yet, so every bubble is sent this one (a 51539
/// test target). The 4-bit checkpoint index (bits 40-43) and the 4 pad bits after it are ours.
pub const INSERTION_PACKED_PREFIX: u64 = 0x01_9500_9905;

/// `[u32 big-endian counter][0x60][8-byte key]`: the head of every wipe incident body (13 bytes).
pub fn incident_head(counter: u32, key: [u8; 8]) -> Vec<u8> {
    let mut b = counter.to_be_bytes().to_vec();
    b.push(0x60);
    b.extend_from_slice(&key);
    b
}

/// The head of an incident the mission host says (`0x8080056F`): the counter, 3 bits of the sender's kind (3 on the wire: an
/// activity host) and the host's id straight after them, 99 bits in 13 bytes. A client's own reports have the sender at the same
/// bit ([`crate::state::incident_sender`]). The client compares the id with that of the host its player is with (56578
/// `0x24a500`) before it plays an incident's line; [`incident_head`], which writes it five bits further on, names no host.
pub fn host_incident_head(counter: u32, host: u64) -> Vec<u8> {
    let bits = (u128::from(counter) << 72) | (3 << 69) | (u128::from(host) << 5);
    bits.to_be_bytes()[3..].to_vec()
}

/// Incident 3026 `hard_wipe`: the head and 8 zero bytes (21 bytes).
pub fn hard_wipe_body(counter: u32, key: [u8; 8]) -> Vec<u8> {
    let mut b = incident_head(counter, key);
    b.extend_from_slice(&[0; 8]);
    b
}

/// Incident 370: the head alone (13 bytes).
pub fn restart_body(counter: u32, key: [u8; 8]) -> Vec<u8> {
    incident_head(counter, key)
}

/// Incident 3732 `insertion_point`: the head, the key plus 0x10, and the 6-byte packed field with
/// the 4-bit checkpoint `index` at bits 40-43 (27 bytes). `None` when the index does not fit 4 bits.
pub fn insertion_point_body(counter: u32, index: u32, key: [u8; 8]) -> Option<Vec<u8>> {
    if index > 0xF {
        return None;
    }
    let mut b = incident_head(counter, key);
    b.extend_from_slice(&u64::from_be_bytes(key).wrapping_add(0x10).to_be_bytes());
    let packed = (INSERTION_PACKED_PREFIX << 8) | u64::from(index << 4);
    b.extend_from_slice(&packed.to_be_bytes()[2..]);
    Some(b)
}

/// One wipe in progress (`D1_AH_HARD_WIPE`). Times are udt 5 ticks (deciseconds since the table's
/// first call); `start` is the tick the hard-wipe row's countdown starts.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Wipe {
    start: u32,
    /// How many of [`WIPE_STEPS`] have run.
    step: usize,
    /// How long it has waited for the removal to go out ([`WIPE_HOLD`]).
    held: u32,
}

/// The countdown's start, after the last member's death report. LAB: the live row came 0.5-0.7 s after.
pub const WIPE_ROW_DELAY: u32 = 6;
/// The wipe's steps, in deciseconds after the countdown's start tick (wipe contract: 3026 and 3732
/// together at 7.0 s; the reset list; its identical repeat about 1.5 s later; lifetime 3 with 370).
/// LAB: the contract puts the reset list "+0.4 s after the incidents" but stamps it start + 72
/// (+0.2 s); the stamp is pinned to 72 and the list goes out when it is due. 51539 test target.
pub const WIPE_STEPS: [u32; 4] = [70, 72, 87, 96];
/// When whoever the scripts placed in this phase goes, 0.7 s before the reset list as recorded at Oryx: the client must
/// have done it before its world restarts, or they stand in the new one (lab kf160rg: 0.2 s was too short 1 time in 4).
pub const WIPE_TAKE_AWAY: u32 = WIPE_STEPS[1] - 7;
/// The longest a wipe waits for that to go out, in deciseconds (ours).
const WIPE_HOLD: u32 = 50;
/// The reset list's repeat in [`WIPE_STEPS`]: goes out when everybody arrived, or after this many deciseconds more
/// (ours; the 56578 client gives a wipe 120 s).
const WIPE_REPEAT: usize = 2;
pub const WIPE_ARRIVAL_DEADLINE: u32 = 600;
/// Deciseconds between the last player's release from the black screen and the repeat (ours). Of 34 wipes on the servers
/// nobody who had been let out 0.45 s or more before the list stayed behind; of those who got both at once, many did.
pub const WIPE_LIST_GAP: u32 = 5;
/// `(deciseconds after the restart's tick, state)`. Six recorded raid wipes: state 1 with the wipe's incidents, 2 with
/// the reset list, 3 with that list's repeat (1.8-3.2 s after the reset), 4 at 6.4-6.7 s, 0 at 7.0-7.5 s.
pub const RESTART_STEPS: [(u32, u8); 5] = [(0, 1), (2, 2), (20, 3), (67, 4), (73, 0)];
/// Which of [`RESTART_STEPS`] is due `elapsed` deciseconds after the restart began.
pub fn restart_step(elapsed: u32) -> usize {
    RESTART_STEPS.iter().rposition(|(after, _)| elapsed >= *after).unwrap_or(0)
}

/// How much longer a raid's wipe screen stays than the one of the rules those wipes ran under: `hard_wipe_ui_seconds` is 15 there and 5
/// here. The client takes up state 4 when its screen is over (56578 `0x3D97E0`), one second after them.
pub const RAID_SCREEN_MORE: u32 = 100;

/// How far a client's own game is with a restart, from its udt 21 ([`crate::messages::ReplicateMembership::CLIENT_RESTART`]).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ClientRestart {
    /// 0: not in one, or done with it. 4: waits for the host's state 4.
    pub state: u8,
    pub epoch: u8,
}

/// The slice set a player heads for and the spawn point its game names there (udt 21 `+0x158`), if it names one.
fn target_of(image: &[u8]) -> Option<(u32, u32)> {
    let u = |o: usize| image.get(o..o + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap()));
    let (set, name) = (u(0x158)? & 0x3FF, u(0x15C)?);
    (set != 0x3FF && name != 0 && name != crate::spawn_transitions::UNNAMED).then_some((set, name))
}

/// A wipe's world restart as the membership carries it. The client throws away every row list whose generation is not
/// this epoch, so a reset list without it leaves the old world standing.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct WorldRestart {
    pub epoch: u8,
    /// Index into [`RESTART_STEPS`].
    pub step: usize,
    pub tick: u32,
    /// `(slice set, spawn name)`: the area the party starts again in.
    pub area: Option<(u32, u32)>,
    /// One member's area request: 2 = go, 3 = you may come out, 0 = none. Each member's own (see [`Self::next_after`]).
    pub request: u8,
}

impl WorldRestart {
    pub fn state(&self) -> u8 {
        RESTART_STEPS[self.step].1
    }

    /// What a member that was last sent `sent` is told next. A membership goes out less often than the steps change, and
    /// a client that misses one never gets its player back: so none is left out.
    ///
    /// The request is a handshake with that member's client, which reports the request it took up (`taken`) and its own
    /// teleport state (`busy`, 0 = none). It waits for the 3 in its black loading screen, and stays in it until the
    /// request is gone again (56578 `0x41CA80`: both states 0). King's Fall recorded: 2, 3 after 1.1 s, 0 after 2 s.
    ///
    /// The last step waits for that client too: it stands its player up when it takes up state 4, and one that has not yet
    /// (`own`) would stay in its black screen for good once the 4 is gone. How long that takes is the client's own business: it
    /// counts its screen in frames of 1/30 s, so one that draws 60 a second is through in half the time.
    pub fn next_after(self, sent: Option<WorldRestart>, taken: u8, busy: u8, own: ClientRestart) -> WorldRestart {
        let Some(s) = sent.filter(|s| s.epoch == self.epoch) else { return WorldRestart { step: 0, request: 0, ..self } };
        let request = match s.request {
            _ if s.step == 0 => if self.area.is_some() && self.step > 0 { 2 } else { 0 },
            2 if taken == self.epoch => 3,
            3 if busy == 0 => 0,
            same => same,
        };
        let waits = s.state() == 4 && own.epoch == self.epoch && own.state != 0;
        WorldRestart { step: if waits { s.step } else { self.step.min(s.step + 1).max(s.step) }, request, ..self }
    }
}

/// Deciseconds after the lifetime 3 by which the client's respawn must have come (15 s; the capture's
/// was 4.6-4.8 s, 17 good wipes on servers and lab took 5.0-6.8 s). LAB: ours.
pub const WIPE_RESPAWN_DEADLINE: u32 = 150;
/// How much longer when a player's game says it is still restarting: a raid's 16 s screen at 15 frames a second (ours). Without it
/// the whole wipe ran a second time over a party that was about to stand up.
const WIPE_SLOW_GAME: u32 = 160;
/// How often a wipe that brought nobody back is run in all, and the deciseconds from the first countdown's start within
/// which every try must end (ours; the 56578 client gives up after 120 s).
const WIPE_TRIES: u32 = 3;
const WIPE_WINDOW: u32 = 1000;
/// With the row knobs, how long the darkness zone is off at most when that deadline passed (deciseconds; ours).
pub const WIPE_LIGHT: u32 = 300;
/// From this tick after the start the hard-wipe row is back at +0 = 1, +1 = 1 with an idle timer
/// ("shortly after" the lifetime 3). LAB: two deciseconds is a guess within that.
pub const WIPE_IDLE_ROW: u32 = 98;

/// ⭐ `D1_AH_SCRIPTS_START_PHASE=INDEX:PHASE[,...]` (lab; process-wide: the world-table region override
/// in main.rs applies to every join of that activity, later players and public instances too): the activities whose mission scripts start
/// at a later phase (the sidecar's `hello.phase_index`; earlier phases never run) and the phase's
/// ordinal, for example `164:5` (A Guardian Rises at its phase 5, the hangar; an example, not a profile setting). Malformed entries come back in
/// the second list and are ignored. Nothing else is invented for the skipped phases.
pub fn parse_start_phase(text: &str) -> (HashMap<u16, u32>, Vec<String>) {
    let (mut table, mut bad) = (HashMap::new(), Vec::new());
    for entry in text.split(',').map(str::trim).filter(|e| !e.is_empty()) {
        match entry.split_once(':').and_then(|(a, p)| Some((a.trim().parse::<u16>().ok()?, p.trim().parse::<u32>().ok()?))) {
            Some((a, p)) => {
                table.insert(a, p);
            }
            None => bad.push(entry.to_string()),
        }
    }
    (table, bad)
}

/// The knob, read once (a warning per malformed entry).
pub fn start_phase_table() -> HashMap<u16, u32> {
    static TABLE: std::sync::OnceLock<HashMap<u16, u32>> = std::sync::OnceLock::new();
    TABLE
        .get_or_init(|| {
            let text = std::env::var("D1_AH_SCRIPTS_START_PHASE").unwrap_or_default();
            let (table, bad) = parse_start_phase(&text);
            for b in bad {
                tracing::warn!("D1_AH_SCRIPTS_START_PHASE: ignoring {b:?} (want INDEX:PHASE, e.g. 164:5)");
            }
            table
        })
        .clone()
}

impl ScriptConfig {
    /// Lab: for each activity the knob names that this table drives, `(index, start region)`: the
    /// region of its start phase (`regions=` in the table, else content's, as at the phase's arrival),
    /// which the join serves instead of `start=`. `None` (and one warning) when it cannot be
    /// determined offline: `start=` stands. Logs the start line for each.
    pub fn start_phase_regions(&self, table: &HashMap<u16, u32>) -> Vec<(u16, Option<u32>)> {
        let mut out = Vec::new();
        let mut indexes: Vec<_> = table.keys().copied().collect();
        indexes.sort_unstable();
        for i in indexes {
            let Some(a) = self.activities.get(&i) else { continue };
            let phase = table[&i];
            // Only the table's regions= is known before the sidecar has loaded the scripts (their
            // phase names are content); the phase's own report names the region otherwise.
            match a.regions.get(&phase).copied() {
                Some(r) => {
                    tracing::info!(
                        "⭐ script bridge: {} starts at phase {phase} in region {r} (D1_AH_SCRIPTS_START_PHASE, lab)",
                        a.activity
                    );
                    out.push((i, Some(r)));
                }
                None => {
                    tracing::warn!(
                        "script bridge: D1_AH_SCRIPTS_START_PHASE {i}:{phase}: no `regions=` entry for phase {phase} in the activity table, so the region cannot be determined before the scripts load; the join keeps `start=`"
                    );
                    out.push((i, None));
                }
            }
        }
        out
    }
}

pub fn parse_unarmed_until(text: &str) -> HashMap<u16, i32> {
    text.split(',')
        .filter_map(|p| {
            let (a, ph) = p.trim().split_once(':')?;
            Some((a.trim().parse().ok()?, ph.trim().parse().ok()?))
        })
        .collect()
}

/// How many player bundles a mission's world group has (`players[0]`..).
const PLAYER_BUNDLES: usize = 16;

/// The body selector of an incident about one player (`c_player_incident_metadata`, `0x80800854`): "picked up a Relic".
const INCIDENT_ABOUT_A_PLAYER: u8 = 3;

/// The name's hash of the incident the client reports when its player drops the objective he is on (56578 `0x40bd30`, which also
/// marks it dropped on his screen).
const OBJECTIVE_DROPPED: u32 = 0x099B_DF0C;

/// The spawn team of a player bundle's A image (`+0x38`, as `sensor_list::params_for_list` patches a
/// hand list's): the activity row's `team=`, -1 without one.
pub fn set_bundle_team(image: &mut [u8], team: i32) {
    if image.len() >= 0x3C {
        image[0x38..0x3C].copy_from_slice(&team.to_le_bytes());
    }
}

/// The row of `players[0]` in the mission host's lifetime `group` of `world`:
/// [`lowest_player_sub`] when `D1_AH_SCRIPTS_FIRST_PLAYER_ROW` lists the world ([`lists_world`]),
/// else [`crate::row_encoders::MISSION_PLAYER_SUB`] (row 5), as before (#1339).
pub fn players_0_row<'a>(keys: impl Iterator<Item = &'a RowKey>, group: u32, world: &str) -> i16 {
    if std::env::var("D1_AH_SCRIPTS_FIRST_PLAYER_ROW").is_ok_and(|v| lists_world(&v, world)) {
        lowest_player_sub(keys, group)
    } else {
        crate::row_encoders::MISSION_PLAYER_SUB
    }
}

/// Whether a `WORLD[,WORLD...]` knob value names `world` (#1339).
pub fn lists_world(list: &str, world: &str) -> bool {
    list.split(',').any(|w| w.trim() == world)
}

/// The lowest player-bundle row the world's own list names in `group`. The 56578 content exports
/// put it at 5 where the bundle has a `new_user_experience` row before the players and at 4 where it
/// has none (the arenas, two raids, nine strikes and the Tower). Evidence that the client spawns
/// `players[0]` there: one world only (the Prison of Elders); hence the world list in [`players_0_row`].
/// [`crate::row_encoders::MISSION_PLAYER_SUB`] stands for a list that names no player bundle.
pub fn lowest_player_sub<'a>(keys: impl Iterator<Item = &'a RowKey>, group: u32) -> i16 {
    keys.filter(|k| k.group == group && k.kind == crate::row_encoders::KIND_PLAYER_BUNDLE && k.index >= 0)
        .map(|k| k.index)
        .min()
        .unwrap_or(crate::row_encoders::MISSION_PLAYER_SUB)
}

/// The player bundle's field-0 bools `+8` and `+9` (`0x80800540`), which the live host raised
/// together when the player took the rifle.
pub fn set_bundle_armed(image: &mut [u8], armed: bool) {
    if image.len() > 9 {
        image[8] = u8::from(armed);
        image[9] = u8::from(armed);
    }
}

pub fn bundle_armed(image: &[u8]) -> bool {
    image.len() > 9 && image[8] == 1 && image[9] == 1
}

/// Test support for the ambient run (also used by `public_host`'s tests): a bridge whose sidecar
/// is a fake that answers like a stub world's: `loaded`, then on `start` a `ready` (with or without
/// scripts) and a placed squad change of [`AMBIENT_BUNDLE`]'s record [`AMBIENT_SQUAD_INDEX`].
#[cfg(test)]
pub(crate) mod ambient_test_support {
    use super::*;
    use crate::row_encoders::EncodedFrame;

    /// The Cosmodrome ambient bundle of the Last Array's start region (a test target, from the public fixture).
    pub const AMBIENT_BUNDLE: u32 = 0xa2f6_6e1a;
    pub const AMBIENT_SQUAD_INDEX: i16 = 4;

    #[derive(Default)]
    pub struct Log {
        pub sent: Vec<HostMsg>,
        pub launches: u32,
        /// Who was paid for a public event: (identity, tier, material).
        pub events_paid: Vec<(Vec<u8>, EventTier, Option<u32>)>,
        /// The items that were presented, by whom; and who was paid for a fight, for which, and whether it was theirs.
        pub presented: Vec<(Vec<u8>, u32)>,
        pub fights_paid: Vec<(Vec<u8>, String, bool)>,
    }

    struct Paid(Arc<Mutex<Log>>);

    impl ActivityRewards for Paid {
        fn grant_activity_rewards(&mut self, _: &CharacterRef, _: u32, _: &ActivityOutcome) -> Result<(), String> {
            Ok(())
        }
        fn public_event(&mut self, c: &CharacterRef, tier: EventTier, material: Option<u32>) -> Result<(), String> {
            self.0.lock().unwrap().events_paid.push((c.identity.clone(), tier, material));
            Ok(())
        }
        fn item_presented(&mut self, c: &CharacterRef, item: u32) -> Result<(), String> {
            self.0.lock().unwrap().presented.push((c.identity.clone(), item));
            Ok(())
        }
        fn arena(&mut self, c: &CharacterRef, prize: &str, caller: bool) -> Result<(), String> {
            self.0.lock().unwrap().fights_paid.push((c.identity.clone(), prize.into(), caller));
            Ok(())
        }
    }

    /// One line of the sidecar's.
    pub fn says(b: &mut ScriptBridge, line: Value, now: Instant) {
        b.apply(serde_json::from_value(line).expect("a line of the protocol"), now);
    }

    /// The scripts change one row.
    pub fn say(b: &mut ScriptBridge, type_id: u8, type_index: i16, kind: &str, state: Value, now: Instant) {
        let item = ItemRef { bundle: AMBIENT_BUNDLE, type_id, type_index };
        b.apply(SidecarMsg::Rows { changes: vec![ItemChange { item, kind: kind.into(), state, initial: false, wire: None }] }, now);
    }

    /// The scripts have the host say one of the game's lines.
    pub fn announce(b: &mut ScriptBridge, name_hash: u32, now: Instant) {
        b.apply(SidecarMsg::Announce { name_hash, player: None }, now);
    }

    struct Fake {
        log: Arc<Mutex<Log>>,
        out: VecDeque<LinkEvent>,
        scripts: bool,
    }

    impl SidecarLink for Fake {
        fn send(&mut self, msg: &HostMsg) -> Result<(), String> {
            self.log.lock().unwrap().sent.push(msg.clone());
            match msg {
                HostMsg::Hello { .. } => self.out.push_back(LinkEvent::Msg(SidecarMsg::Loaded {
                    stand_in: false,
                    stub: true,
                    drives_lifetime: false,
                    compile_errors: Vec::new(),
                })),
                HostMsg::Start => {
                    let tags = if self.scripts { vec![Value::from("tag")] } else { Vec::new() };
                    self.out.push_back(LinkEvent::Msg(SidecarMsg::Ready { unresolved: Vec::new(), drives_lifetime: false, script_tags: tags }));
                    if self.scripts {
                        self.out.push_back(LinkEvent::Msg(SidecarMsg::Rows {
                            changes: vec![ItemChange {
                                item: ItemRef { bundle: AMBIENT_BUNDLE, type_id: 1, type_index: AMBIENT_SQUAD_INDEX },
                                kind: "squad".into(),
                                state: serde_json::json!({"carried": false, "wave": 1, "roster": [1, 2]}),
                                initial: false,
                                wire: None,
                            }],
                        }));
                    }
                }
                _ => {}
            }
            Ok(())
        }

        fn poll(&mut self) -> Option<LinkEvent> {
            self.out.pop_front()
        }
    }

    pub fn bridge(log: &Arc<Mutex<Log>>, scripts: bool) -> ScriptBridge {
        let config = ScriptConfig {
            sidecar: vec!["fake".into()],
            activities: HashMap::new(),
            gen: 0,
            tail: None,
            incidents: crate::incident_catalog::tests::synthetic(),
            incidents_path: None,
            mission_phase: true,
            send_unlisted: false,
            delta_init: false,
            scoreboard_columns: Vec::new(),
            rewards: Arc::new(Mutex::new(Paid(log.clone()))),
            codec: Arc::new(|| {
                CodecWorker::inline(Box::new(|job| match job {
                    CodecJob::Frame(plan) => {
                        let mut bytes = d1_oracle::sensor::heartbeat_frame(plan.gen, 0);
                        bytes.push(plan.entries.len() as u8);
                        CodecDone::Frame(Ok(EncodedFrame { bytes, stamp_bit: 9 }))
                    }
                    CodecJob::Object { .. } => CodecDone::Object(Ok((725, vec![0xCC; 91]))),
                }))
            }),
            active_bundles: true,
            start_delay: Duration::ZERO,
            arrival_cushion: Duration::ZERO,
            force_phase_teleport: false,
            intro_exit_move: false,
            cine_exit_move: false,
            host_moves: Vec::new(),
            list_retry: None,
            world_loot: Vec::new(),
            device_rules: Vec::new(),
            assist: None,
            patrols: None,
        };
        let log = log.clone();
        ScriptBridge::ambient_with_launcher(
            Arc::new(config),
            Box::new(move |_| {
                log.lock().unwrap().launches += 1;
                Ok(Box::new(Fake { log: log.clone(), out: VecDeque::new(), scripts }) as Box<dyn SidecarLink>)
            }),
        )
    }
}

#[cfg(test)]
pub(crate) mod tests {
    /// F52: the device rules table parses, and a prop's command goes from at rest to armed.
    #[test]
    fn device_rules_parse_and_the_command_arms_channel_2() {
        let rules = DeviceRule::parse_table("# c
164  0xfc0e45a3/0x4/13  0xfc0e45a3/0x1d/104  0
").unwrap();
        assert_eq!(rules, vec![DeviceRule {
            activity: 164,
            object: RowKey { group: 0xFC0E_45A3, kind: 4, index: 13 },
            trigger: RowKey { group: 0xFC0E_45A3, kind: 0x1D, index: 104 },
            order: 0,
        }]);
        assert!(DeviceRule::parse_table("164 0xfc0e45a3/0x4/13").is_err());
        let mut image = vec![0u8; 240];
        assert!(crate::row_encoders::set_device_command(&mut image, crate::row_encoders::DEVICE_AT_REST));
        assert_eq!(u32::from_le_bytes(image[0x20..0x24].try_into().unwrap()), 1);
        assert_eq!(u32::from_le_bytes(image[0x30..0x34].try_into().unwrap()), 0x8080_279A);
        assert_eq!(f32::from_le_bytes(image[0x48..0x4C].try_into().unwrap()), 1.0, "channel 0 at rest: (0, 0, 1.0)");
        assert!(crate::row_encoders::set_device_command(&mut image, crate::row_encoders::DEVICE_ARMED));
        assert_eq!(&image[0x58..0x64], &[1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x80, 0x3F], "channel 2 armed: (1, 0, 1.0)");
        assert!(!crate::row_encoders::set_device_command(&mut [0u8; 16], crate::row_encoders::DEVICE_ARMED));
        let table = std::fs::read_to_string(concat!(env!("CARGO_MANIFEST_DIR"), "/../../../fixtures/56578/mission/device-rules.tsv")).unwrap();
        assert_eq!(DeviceRule::parse_table(&table).unwrap().len(), 9, "the committed table: 7 tripwires and 2 grates");
    }

    /// A rule's trigger moves an object's device, above what the client counted to.
    #[test]
    fn a_rules_order_goes_above_what_the_client_counted() {
        use crate::row_encoders::TAG_OBJECT;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.encoders.device_rows = true;
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        let (group, trigger) = (0x9243_DFFB, RowKey { group: 0x9243_DFFB, kind: 0x1D, index: 104 });
        let activity = b.run.as_ref().unwrap().activity.index;
        let (untouched, used) = (RowKey { group, kind: 4, index: 4 }, RowKey { group, kind: 4, index: 9 });
        Arc::get_mut(&mut b.config).expect("one owner").device_rules = vec![
            DeviceRule { activity, object: untouched, trigger, order: 0 },
            DeviceRule { activity, object: used, trigger, order: 1 },
        ];
        let mut standing = vec![0u8; 240];
        (standing[0], standing[8]) = (1, 1);
        for key in [untouched, used] {
            b.rows.set(key, Row { has_a: true, has_b: true, a: Some((TAG_OBJECT, standing.clone())), b: None });
        }
        b.encoders.device_reported(&used, crate::row_encoders::DeviceSense { position: 0.0, counter: 2, target: true });
        b.devices_triggered(trigger);
        let now = Instant::now();
        b.devices_due(now);
        let command = |b: &ScriptBridge, key| b.rows.get(key).unwrap().a.clone().unwrap().1[0x58..0x64].to_vec();
        assert_eq!(command(&b, &untouched), [1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x80, 0x3F]);
        assert_eq!(command(&b, &used), [0; 12], "0.2 s later");
        b.devices_due(now + Duration::from_millis(300));
        assert_eq!(command(&b, &used), [3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x80, 0x3F]);
    }

    /// `players[0]` is the lowest player-bundle row the list names in the lifetime group: 4 in a
    /// bundle with no `new_user_experience` row, 5 with one, and the old constant for a list
    /// that names none. Rows of another group or kind do not count.
    #[test]
    fn players_0_is_the_lists_lowest_player_bundle_row() {
        use crate::row_encoders::{KIND_PLAYER_BUNDLE as P, MISSION_PLAYER_SUB};
        let k = |group, kind, index| RowKey { group, kind, index };
        let arena = [k(7, 16, 3), k(7, P, 4), k(7, P, 5), k(9, P, 1)];
        assert_eq!(lowest_player_sub(arena.iter(), 7), 4);
        let story = [k(7, 39, 4), k(7, P, 6), k(7, P, 5)];
        assert_eq!(lowest_player_sub(story.iter(), 7), 5);
        assert_eq!(lowest_player_sub([k(7, 16, 3), k(7, P, -1)].iter(), 7), MISSION_PLAYER_SUB);
        // The knob is a list of worlds: a world it does not name keeps row 5.
        let list = "arena_champion, arena_goldfish";
        assert!(lists_world(list, "arena_champion") && lists_world(list, "arena_goldfish"));
        assert!(!lists_world(list, "arena") && !lists_world(list, "venus_raid_1") && !lists_world("", "arena_champion"));
    }

    /// The row's `team=` is the spawn team (`+0x38`) of the bundle the bridge writes; the image's
    /// own default is -1.
    #[test]
    fn the_rows_team_is_the_written_bundles_spawn_team() {
        let mut image = crate::row_encoders::player_bundle_image([1; 8], true);
        assert_eq!(image[0x38..0x3C], (-1i32).to_le_bytes());
        set_bundle_team(&mut image, 0);
        assert_eq!(image[0x38..0x3C], 0i32.to_le_bytes());
        assert_eq!(image[0x40..0x48], [1; 8], "the key is untouched");
        set_bundle_team(&mut [0u8; 8], 0);
    }

    /// F54: `164:3` names A Guardian Rises, armed at phase 3; the bundle's +8/+9 flip together.
    #[test]
    fn an_unarmed_start_flips_the_bundles_two_bools() {
        let t = parse_unarmed_until("164:3, 168:x, junk");
        assert_eq!(t.get(&164), Some(&3));
        assert_eq!(t.len(), 1);
        let mut image = crate::row_encoders::player_bundle_image([1; 8], true);
        assert!(bundle_armed(&image), "the hand lists' mission form starts armed");
        set_bundle_armed(&mut image, false);
        assert_eq!((image[8], image[9]), (0, 0));
        assert!(!bundle_armed(&image));
        set_bundle_armed(&mut image, true);
        assert!(bundle_armed(&image));
    }

    use super::*;
    use crate::row_encoders::EncodedFrame;
    use std::sync::Mutex;

    // ── the protocol (tools/script-host/PROTOCOL.md) ──

    #[test]
    fn host_messages_are_protocol_1_json_lines() {
        assert_eq!(host_line(&HostMsg::Start), r#"{"type":"start"}"#);
        assert_eq!(host_line(&HostMsg::End), r#"{"type":"end"}"#);
        assert_eq!(host_line(&HostMsg::Tick { now: 30 }), r#"{"type":"tick","now":30}"#);
        assert_eq!(
            host_line(&HostMsg::CinematicFinished { bundle: 0x2FE7_DBE6, type_index: 1, key: None }),
            r#"{"type":"cinematic_finished","bundle":803724262,"type_index":1}"#
        );
        assert_eq!(
            host_line(&HostMsg::Incident { id: 2899, name_hash: 0xBD1F_B418, key: None }),
            r#"{"type":"incident","id":2899,"name_hash":3172971544}"#
        );
        let hello = host_line(&HostMsg::Hello {
            proto: 1, build: "56578".into(), wrath_cache: None, activity_hash: None, activity: "cine_reveal".into(),
            bundles_path: None, incidents_path: Some("i.tsv".into()), tick_hz: TICK_HZ, phase_index: None, seed: None, week: None,
        });
        assert_eq!(hello, r#"{"type":"hello","proto":1,"build":"56578","activity":"cine_reveal","incidents_path":"i.tsv","tick_hz":10}"#);
    }

    #[test]
    fn start_phase_knob_parses_and_ignores_malformed() {
        let (t, bad) = parse_start_phase("164:5, 165:0");
        assert_eq!((t.get(&164), t.get(&165), bad.len()), (Some(&5), Some(&0), 0));
        for m in ["164", "x:5", "164:-1", "164:"] {
            let (t, bad) = parse_start_phase(m);
            assert!(t.is_empty() && bad.len() == 1, "{m:?}");
        }
        let (t, bad) = parse_start_phase("");
        assert!(t.is_empty() && bad.is_empty(), "unset is silent");
    }

    #[test]
    fn start_phase_hello_json_and_region() {
        let hello = |p| host_line(&HostMsg::Hello {
            proto: 1, build: "56578".into(), wrath_cache: None, activity_hash: None, activity: "a".into(),
            bundles_path: None, incidents_path: None, tick_hz: TICK_HZ, phase_index: p, seed: None, week: None,
        });
        assert_eq!(hello(None), r#"{"type":"hello","proto":1,"build":"56578","activity":"a","tick_hz":10}"#);
        assert_eq!(hello(Some(5)), r#"{"type":"hello","proto":1,"build":"56578","activity":"a","tick_hz":10,"phase_index":5}"#);
        let elders = host_line(&HostMsg::Hello {
            proto: 1, build: "56578".into(), wrath_cache: None, activity_hash: None, activity: "a".into(),
            bundles_path: None, incidents_path: None, tick_hz: TICK_HZ, phase_index: None, seed: None, week: Some(3),
        });
        assert_eq!(elders, r#"{"type":"hello","proto":1,"build":"56578","activity":"a","tick_hz":10,"week":3}"#);

        // Through the bridge (activity 165 here): unset and another index send none; 165:1 sends 1.
        for (table, want) in [(vec![], None), (vec![(164u16, 5u32)], None), (vec![(165, 1)], Some(1))] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge(&shared, false);
            b.set_start_phase(table.into_iter().collect());
            let mut t = Instant::now();
            let mut wire = Vec::new();
            b.on_client_message(&join(7), 165, HOST, t);
            run_for(&mut b, &mut t, 0.25, &mut wire);
            let s = shared.lock().unwrap();
            assert!(matches!(&s.sent[0], HostMsg::Hello { phase_index, .. } if *phase_index == want), "{:?}", s.sent[0]);
        }

        // The served region: the table's regions= (cine_reveal: 0:25, 1:26). The unset knob and
        // another activity's entry change nothing; a phase with no entry keeps start=.
        let shared = Arc::new(Mutex::new(Shared::default()));
        let b = bridge(&shared, false);
        assert!(b.config.start_phase_regions(&HashMap::new()).is_empty());
        assert!(b.config.start_phase_regions(&HashMap::from([(164, 1)])).is_empty());
        assert_eq!(b.config.start_phase_regions(&HashMap::from([(165, 1)])), vec![(165, Some(26))]);
        assert_eq!(b.config.start_phase_regions(&HashMap::from([(165, 9)])), vec![(165, None)]);
    }

    #[test]
    fn each_run_has_its_own_seed() {
        let first = run_seed();
        std::thread::sleep(Duration::from_millis(2));
        assert_ne!(first, run_seed());
        assert!((1..0x7FFF_FFFF).contains(&first));
    }

    #[test]
    fn a_sidecar_command_keeps_a_quoted_path_whole() {
        assert_eq!(split_command("node  tools/sidecar.mjs "), ["node", "tools/sidecar.mjs"]);
        assert_eq!(split_command(r#""C:\My Games\node.exe" "C:\My Games\sidecar.mjs""#), [r"C:\My Games\node.exe", r"C:\My Games\sidecar.mjs"]);
        assert!(split_command(" ").is_empty());
    }

    #[test]
    fn a_patrol_runs_by_its_script_where_its_own_export_is() {
        let worlds = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578/worlds");
        let content = std::env::temp_dir().join(format!("d1-patrol-content-{}", std::process::id()));
        std::fs::create_dir_all(&content).unwrap();
        // Venus has the export of another tool, the Moon has ours, the others none.
        for f in ["patrol_shat_com01.json", "patrol_accel_com01.json", "patrol_accel_com01.ids.json"] {
            std::fs::write(content.join(f), "{}").unwrap();
        }
        let p = Patrols::find(&worlds, Some(&content)).unwrap();
        let ready: Vec<_> = p.rows.iter().filter(|(_, export)| Patrols::ready(export)).cloned().collect();
        std::fs::remove_dir_all(&content).unwrap();
        let of = |(line, _): &(String, String)| line.split(' ').take(2).collect::<Vec<_>>().join(" ");
        assert_eq!(ready.iter().map(of).collect::<Vec<_>>(), ["9 patrol_accel_com01", "96 patrol_accel_com01"]);
        assert!(ready.iter().all(|(_, export)| export.ends_with("patrol_accel_com01.json")));
        assert_eq!(p.rows.len(), 9, "the others can still come");
        assert_eq!(p.without, ["patrol_shat_com01", "patrol_plains_com01", "patrol_deltas_com01", "hiveship_patrols_1", "plaguelands_patrol"]);
        assert_eq!(Patrols::find(&worlds, None).unwrap().rows, [], "no export: every patrol as without scripts");
        // They run on the project's own runner, whatever the other activities run on.
        assert!(std::path::Path::new(p.runner.last().unwrap()).is_file() && p.scripts.join("patrol_accel_com01").is_dir());
        let mut c = config_with(&Arc::default(), HashMap::new(), Duration::ZERO);
        let mut a = ScriptedActivity::parse_with(GAMEPLAY_LINE, &base(), &|_| Ok(LIST.to_string()), None).unwrap();
        c.patrols = Some(p.clone());
        assert_eq!(c.sidecar_for(&a), (&c.sidecar[..], Vec::new()));
        (a.index, a.activity) = (96, "patrol_accel_com01".into());
        let (command, env) = c.sidecar_for(&a);
        assert_eq!(command, p.runner);
        assert!(env.iter().any(|(k, v)| k == "D1_SCRIPTS_DIR" && v.ends_with("patrol_accel_com01")), "{env:?}");
        c.patrols = None;
        assert_eq!(c.sidecar_for(&a).0, c.sidecar);
    }

    #[test]
    fn a_patrol_has_its_scripts_from_the_first_start_after_its_export_is_there() {
        let content = std::env::temp_dir().join(format!("d1-patrol-late-{}", std::process::id()));
        std::fs::create_dir_all(&content).unwrap();
        let export = content.join("patrol_x.json");
        let shared = Arc::new(Mutex::new(Shared::default()));
        let with_patrol = || {
            let mut b = bridge(&shared, false);
            Arc::get_mut(&mut b.config).expect("one owner").patrols =
                Some(Patrols { rows: vec![("165 patrol_x".into(), export.display().to_string())], ..Patrols::default() });
            b
        };
        let (mut b, mut together) = (with_patrol(), with_patrol());
        together.set_split_authority();
        let t = Instant::now();
        for b in [&mut b, &mut together] {
            b.on_client_message(&join(7), 165, HOST, t);
            assert!(!b.scripted(), "no export: as without scripts");
        }
        std::fs::write(export.with_extension("ids.json"), "{}").unwrap();
        b.on_client_message(&join(7), 165, HOST, t);
        assert!(!b.scripted(), "the world's own file comes last");
        std::fs::write(&export, "{}").unwrap();
        for b in [&mut b, &mut together] {
            b.on_client_message(&join(7), 165, HOST, t);
        }
        assert!(b.scripted(), "read since, in the same session");
        assert!(!together.scripted(), "not under the feet of somebody who is in there without them");
        std::fs::remove_dir_all(&content).unwrap();
    }

    #[test]
    fn a_later_start_phase_brings_the_lifetime_to_gameplay() {
        // A later start skips phase 0's pregame cinematic hold and the F35 release; the first phase
        // of the start catches the lifetime up, one value per frame as a normal run: 1, 4, 3.
        let run = |table: Vec<(u16, u32)>| {
            let mut seen = Vec::new();
            let shared = Arc::new(Mutex::new(Shared::default()));
            let activity = ScriptedActivity::parse_with(GAMEPLAY_LINE, &base(), &|_| Ok(LIST.to_string()), None).unwrap();
            // A start delay that never passes: the fake script stays silent; the test plays the sidecar.
            let mut b = bridge_delayed(&shared, false, false, activity, Duration::from_secs(3600));
            b.set_start_phase(table.into_iter().collect());
            let mut t = Instant::now();
            b.on_client_message(&join(9), 165, HOST, t);
            b.on_client_message(&slice(25), 165, HOST, t);
            run_for(&mut b, &mut t, 1.0, &mut Vec::new());
            // The real sidecar's order (run gh61): the phase message first, then the scripts' first lifetime value.
            b.apply(phase(5, "hangar"), t);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(0)] }, t);
            run_for(&mut b, &mut t, 3.0, &mut Vec::new());
            // The scripts' state 0 again does not drag it back; a real transition still applies.
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(0)] }, t);
            run_for(&mut b, &mut t, 1.0, &mut Vec::new());
            let held = shared.lock().unwrap().frames.iter().filter_map(lifetime_of).last();
            seen.push(held);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(3)] }, t);
            run_for(&mut b, &mut t, 1.0, &mut Vec::new());
            let s = shared.lock().unwrap();
            let mut seq: Vec<i8> = s.frames.iter().filter_map(lifetime_of).collect();
            seq.dedup();
            (seq, seen)
        };
        // Script state 3 is the later genuine transition (wire 4); it still applies after the ramp.
        let (seq, seen) = run(vec![(165, 5)]);
        assert_eq!(seq, [0, 1, 4, 3, 4], "the values a normal run reaches by phase 1, held at 3 against the scripts' state 0");
        assert_eq!(seen, [Some(3)], "the repeated state 0 does not drag it back");
        assert_eq!(run(vec![]).0, [0, 1, 4], "unset: unchanged, no catch-up");
        assert_eq!(run(vec![(164, 5)]).0, [0, 1, 4], "another activity's entry changes nothing");
    }

    #[test]
    fn a_later_start_phase_tells_the_framework_where_the_run_begins() {
        use crate::encounter_framework::Event;
        let events = |table: Vec<(u16, u32)>| {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let activity = ScriptedActivity::parse_with(GAMEPLAY_LINE, &base(), &|_| Ok(LIST.to_string()), None).unwrap();
            let mut b = bridge_delayed(&shared, false, false, activity, Duration::from_secs(3600));
            b.set_start_phase(table.into_iter().collect());
            let mut t = Instant::now();
            b.on_client_message(&join(9), 165, HOST, t);
            b.on_client_message(&slice(25), 165, HOST, t);
            run_for(&mut b, &mut t, 1.0, &mut Vec::new());
            b.apply(phase(5, "hangar"), t);
            b.apply(phase(6, "roof"), t);
            b.take_framework_events()
        };
        let entered = |n: &str| Event::ScriptPhase(n.into());
        assert_eq!(events(vec![(165, 5)]), [Event::ScriptsBeginAt("hangar".into()), entered("roof")]);
        // Without the knob, or with another activity's entry, the first phase is a phase like any other.
        assert_eq!(events(vec![]), [entered("hangar"), entered("roof")]);
        assert_eq!(events(vec![(164, 5)]), [entered("hangar"), entered("roof")]);
    }

    /// Plays the sidecar's side for the start-phase tests: `steps` run in order, then 4 s pass.
    /// Returns the deduplicated wire lifetime sequence.
    fn start_phase_run(table: Vec<(u16, u32)>, steps: &dyn Fn(&mut ScriptBridge, Instant, &mut dyn FnMut(&mut ScriptBridge, f32))) -> Vec<i8> {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let activity = ScriptedActivity::parse_with(GAMEPLAY_LINE, &base(), &|_| Ok(LIST.to_string()), None).unwrap();
        let mut b = bridge_delayed(&shared, false, false, activity, Duration::from_secs(3600));
        b.set_start_phase(table.into_iter().collect());
        let t = std::cell::Cell::new(Instant::now());
        b.on_client_message(&join(9), 165, HOST, t.get());
        b.on_client_message(&slice(25), 165, HOST, t.get());
        let mut wait = |b: &mut ScriptBridge, secs: f32| {
            let mut now = t.get();
            run_for(b, &mut now, secs, &mut Vec::new());
            t.set(now);
        };
        wait(&mut b, 1.0);
        steps(&mut b, t.get(), &mut wait);
        let s = shared.lock().unwrap();
        let mut seq: Vec<i8> = s.frames.iter().filter_map(lifetime_of).collect();
        seq.dedup();
        seq
    }

    #[test]
    fn start_phase_ramp_without_a_scripted_value_starts_after_two_seconds() {
        let seq = start_phase_run(vec![(165, 5)], &|b, t, wait| {
            b.apply(phase(5, "hangar"), t);
            wait(b, 1.0);
        });
        assert_eq!(seq, [0], "no scripted value and under 2 s: the ramp waits");
        let seq = start_phase_run(vec![(165, 5)], &|b, t, wait| {
            b.apply(phase(5, "hangar"), t);
            wait(b, 4.0);
        });
        assert_eq!(seq, [0, 4, 3], "no scripted value: the ramp starts anyway after 2 s");
    }

    #[test]
    fn start_phase_ramp_arms_at_phase_1_and_a_restart_clears_the_skip() {
        let seq = start_phase_run(vec![(165, 1)], &|b, t, wait| {
            b.apply(phase(1, "p1"), t);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(0)] }, t);
            wait(b, 3.0);
        });
        assert_eq!(seq, [0, 1, 4, 3], "a ramp that arms at phase 1");
        let seq = start_phase_run(vec![(165, 5)], &|b, t, wait| {
            b.apply(phase(5, "hangar"), t);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(0)] }, t);
            wait(b, 3.0);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(0)] }, t);
            wait(b, 1.0);
            // The scripts restart at phase 0: their initial state applies again.
            b.apply(phase(0, "p0"), t);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(0)] }, t);
            wait(b, 1.0);
        });
        assert_eq!(seq, [0, 1, 4, 3, 1], "swallowed at 3 until phase 0, then state 0 applies");
    }

    #[test]
    fn start_phase_mid_ramp_values() {
        // A scripted value below 3 mid-ramp is swallowed; the ramp still ends at 3.
        let seq = start_phase_run(vec![(165, 5)], &|b, t, wait| {
            b.apply(phase(5, "hangar"), t);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(0)] }, t);
            wait(b, 0.3); // 1 is out, the hold 4 is next or out
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(0)] }, t);
            wait(b, 3.0);
        });
        assert_eq!(seq.last(), Some(&3), "{seq:?}");
        assert!(!seq.windows(2).any(|w| w == [4, 1] || w == [3, 1]), "no drag back: {seq:?}");
        // A scripted state 3 (wire 4) mid-ramp ends the ramp and applies; the ramp's 3 does not overwrite it.
        let seq = start_phase_run(vec![(165, 5)], &|b, t, wait| {
            b.apply(phase(5, "hangar"), t);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(0)] }, t);
            wait(b, 0.3);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(3)] }, t);
            wait(b, 3.0);
        });
        assert_eq!(seq.last(), Some(&4), "{seq:?}");
    }

    #[test]
    fn sidecar_lines_parse_protocol_1() {
        let rows = parse_sidecar_line(
            r#"{"type":"rows","changes":[{"item":{"bundle":1,"typeId":16,"typeIndex":0},"kind":"lifetime","state":{"state":3,"joinFlag":true},"wire":{"phase":4},"initial":true}]}"#,
        )
        .unwrap()
        .unwrap();
        let SidecarMsg::Rows { changes } = rows else { panic!() };
        assert_eq!(changes[0].item, ItemRef { bundle: 1, type_id: 16, type_index: 0 });
        assert_eq!(changes[0].wire.as_ref().and_then(|w| w.get("phase")).and_then(Value::as_i64), Some(4));
        let loaded = parse_sidecar_line(r#"{"type":"loaded","activity":"cine_reveal","proto":1,"stand_in":true,"stub":false,"drives_lifetime":true,"compile_errors":[],"phases":[{"index":0}]}"#).unwrap();
        assert!(matches!(loaded, Some(SidecarMsg::Loaded { stand_in: true, drives_lifetime: true, .. })));
        assert_eq!(parse_sidecar_line(r#"{"type":"activity_complete","id":965,"name":"activity_complete","name_hash":1113982608}"#).unwrap(), Some(SidecarMsg::ActivityComplete {}));
        assert_eq!(parse_sidecar_line(r#"{"type":"hard_wipe_armed","armed":true}"#).unwrap(), Some(SidecarMsg::HardWipeArmed { armed: true }));
        assert_eq!(parse_sidecar_line(r#"{"type":"ended"}"#).unwrap(), Some(SidecarMsg::Ended {}));
        let phase = parse_sidecar_line(r#"{"type":"phase","index":1,"name":"cine_107_twr_phase","name_hash":3615303679,"decl":"x","slice":"plaza","slice_hash":"0x1ad5e415"}"#).unwrap().unwrap();
        let SidecarMsg::Phase { index: 1, name_hash: Some(h), slice_hash: Some(sh), region: None, .. } = phase else { panic!("{phase:?}") };
        assert_eq!((hash_value(&h), hash_value(&sh)), (Some(0xD77D_27FF), Some(0x1AD5_E415)));
        assert_eq!(parse_sidecar_line(r#"{"type":"error","text":"no script","fatal":true}"#).unwrap(), Some(SidecarMsg::Error { text: "no script".into(), fatal: true }));
        assert_eq!(parse_sidecar_line(r#"{"type":"tick_done","now":3,"ticks":3,"time":0.3}"#).unwrap(), Some(SidecarMsg::TickDone { now: 3 }));
        assert_eq!(parse_sidecar_line("  ").unwrap(), None);
        assert!(parse_sidecar_line(r#"{"type":"nonsense"}"#).is_err());
        assert!(parse_sidecar_line("not json").is_err());
    }

    // ── a fake sidecar running a synthetic two-cinematic activity ──

    const GROUP: u32 = 0x4786_C0E0;
    const CINE: u32 = 0x2FE7_DBE6;

    #[derive(Default)]
    struct Shared {
        sent: Vec<HostMsg>,
        frames: Vec<FramePlan>,
        bodies: Vec<(u32, Vec<u8>)>,
        rewards: Vec<(CharacterRef, u32, ActivityOutcome)>,
        /// How many frames had been planned when each grant was made.
        rewarded_after_frames: Vec<usize>,
        hand_offs: Vec<(u64, u32, u16, u32)>,
        /// `(character key, activity hash, frames planned when it was recorded)`.
        completions: Vec<(u64, u32, usize)>,
        /// `(kind, activity hash, frames planned)`: "aside", "started", "ended".
        lifecycle: Vec<(&'static str, u32, usize)>,
        /// `(character key, kills)` from `enemy_killed`.
        kills: Vec<(u64, u32)>,
        medals: Vec<String>,
        /// `(character key, reputation, Glimmer, XP)` from `patrol_mission`, and its Strange Coins.
        patrols: Vec<(u64, u32, u32, u32)>,
        coins: u32,
        wrath: Vec<(String, u32)>,
        launches: u32,
        /// The fake sidecar sets pregame and the cinematic hold in its answer to `start`.
        combined_start: bool,
    }

    /// The synthetic script, in the shape of the reveal: pregame; cinematic 0 at the cinematic
    /// hold 2 s in; on its finish, phase 1; 4 s later complete and cinematic 1; on its finish,
    /// results, ended.
    struct FakeSidecar {
        shared: Arc<Mutex<Shared>>,
        out: VecDeque<LinkEvent>,
        stage: u32,
        stage_at: u64,
        die_after_start: bool,
        stand_in: bool,
    }

    fn change(kind: &str, index: i16, type_id: u8, state: Value) -> ItemChange {
        ItemChange { item: ItemRef { bundle: CINE, type_id, type_index: index }, kind: kind.into(), state, initial: false, wire: None }
    }

    fn lifetime(state: i64) -> ItemChange {
        ItemChange {
            item: ItemRef { bundle: 0x1234, type_id: 16, type_index: 0 },
            kind: "lifetime".into(),
            state: serde_json::json!({"joinFlag": true, "state": state}),
            initial: false,
            wire: Some(serde_json::json!({"phase": lifetime_wire_state(state, EndKind::Cinematic)})), // the sidecar always ends on 8
        }
    }

    fn playing(index: i16, on: bool) -> ItemChange {
        let state = if on { serde_json::json!({"playing": {"startedAt": 99}}) } else { serde_json::json!({}) };
        change("cinematic", index, 6, state)
    }

    fn phase(index: u32, name: &str) -> SidecarMsg {
        SidecarMsg::Phase { index, name: Some(name.into()), name_hash: None, slice_hash: None, region: None }
    }

    impl SidecarLink for FakeSidecar {
        fn send(&mut self, msg: &HostMsg) -> Result<(), String> {
            self.shared.lock().unwrap().sent.push(msg.clone());
            let mut reply = |m: SidecarMsg| self.out.push_back(LinkEvent::Msg(m));
            match msg {
                HostMsg::Hello { .. } => reply(SidecarMsg::Loaded {
                    stand_in: self.stand_in, stub: false, drives_lifetime: true, compile_errors: Vec::new(),
                }),
                HostMsg::Start => {
                    if self.die_after_start {
                        self.out.push_back(LinkEvent::Closed("crashed".into()));
                        return Ok(());
                    }
                    reply(SidecarMsg::Ready { unresolved: Vec::new(), drives_lifetime: true, script_tags: Vec::new() });
                    if self.shared.lock().unwrap().combined_start {
                        reply(SidecarMsg::Rows { changes: vec![lifetime(0), lifetime(3), playing(0, false), playing(1, false)] });
                    } else {
                        reply(SidecarMsg::Rows { changes: vec![lifetime(0), playing(0, false), playing(1, false)] });
                    }
                    reply(phase(0, "cine_106_trv_phase"));
                }
                HostMsg::Tick { now } => {
                    if self.stage == 0 && *now >= 20 {
                        self.stage = 1;
                        reply(SidecarMsg::Rows { changes: vec![lifetime(3), playing(0, true)] });
                    }
                    if self.stage == 2 && *now >= self.stage_at + 40 {
                        self.stage = 3;
                        reply(SidecarMsg::ActivityComplete {});
                        reply(SidecarMsg::Rows { changes: vec![playing(1, true)] });
                    }
                    self.stage_at = if self.stage == 1 { *now } else { self.stage_at };
                    reply(SidecarMsg::TickDone { now: *now });
                }
                HostMsg::CinematicFinished { type_index: 0, .. } | HostMsg::CinematicSkipped { type_index: 0, .. } if self.stage == 1 => {
                    self.stage = 2;
                    reply(SidecarMsg::Rows { changes: vec![playing(0, false)] });
                    reply(phase(1, "cine_107_twr_phase"));
                }
                HostMsg::CinematicFinished { type_index: 1, .. } if self.stage == 3 => {
                    self.stage = 4;
                    reply(SidecarMsg::Rows { changes: vec![playing(1, false), lifetime(5)] });
                    reply(SidecarMsg::Rows { changes: vec![lifetime(6)] });
                    reply(SidecarMsg::Ended {});
                }
                _ => {}
            }
            Ok(())
        }

        fn poll(&mut self) -> Option<LinkEvent> {
            self.out.pop_front()
        }
    }

    /// Records each job; a frame's bytes are a heartbeat-shaped header (stamp at bit 9) plus a
    /// count and its number from 1, a body encodes to 725 bits of 0xCC.
    fn recording(shared: Arc<Mutex<Shared>>) -> crate::row_encoders::InlineCodec {
        Box::new(move |job| match job {
            CodecJob::Frame(plan) => {
                let frames = &mut shared.lock().unwrap().frames;
                frames.push(plan.clone());
                let mut bytes = d1_oracle::sensor::heartbeat_frame(plan.gen, 0);
                bytes.push(plan.entries.len() as u8);
                bytes.extend((frames.len() as u32).to_le_bytes()); // which one it is
                CodecDone::Frame(Ok(EncodedFrame { bytes, stamp_bit: 9 }))
            }
            CodecJob::Object { tag, image } => {
                shared.lock().unwrap().bodies.push((*tag, image.clone()));
                CodecDone::Object(Ok((725, vec![0xCC; 91])))
            }
        })
    }

    struct RecordingRewards(Arc<Mutex<Shared>>);
    impl ActivityRewards for RecordingRewards {
        fn grant_activity_rewards(&mut self, c: &CharacterRef, hash: u32, outcome: &ActivityOutcome) -> Result<(), String> {
            let mut s = self.0.lock().unwrap();
            // When: the lifetime value the bridge holds at the call.
            let at = s.frames.len();
            s.rewards.push((c.clone(), hash, *outcome));
            s.rewarded_after_frames.push(at);
            Ok(())
        }
        fn activity_hand_off(&mut self, c: &CharacterRef, from: u32, index: u16, hash: u32) -> Result<(), String> {
            self.0.lock().unwrap().hand_offs.push((c.key(), from, index, hash));
            Ok(())
        }
        fn activity_completed(&mut self, c: &CharacterRef, hash: u32) -> Result<(), String> {
            let mut s = self.0.lock().unwrap();
            let at = s.frames.len();
            s.completions.push((c.key(), hash, at));
            Ok(())
        }
        fn medal(&mut self, _: &CharacterRef, name: &str, _: u32) -> Result<(), String> {
            self.0.lock().unwrap().medals.push(name.into());
            Ok(())
        }
        fn activity_completed_aside(&mut self, _: &CharacterRef, hash: u32) -> Result<(), String> {
            let mut s = self.0.lock().unwrap();
            let at = s.frames.len();
            s.lifecycle.push(("aside", hash, at));
            Ok(())
        }
        fn activity_started(&mut self, _: &CharacterRef, hash: u32) -> Result<(), String> {
            let mut s = self.0.lock().unwrap();
            let at = s.frames.len();
            s.lifecycle.push(("started", hash, at));
            Ok(())
        }
        fn activity_ended(&mut self, _: &CharacterRef, hash: u32) -> Result<(), String> {
            let mut s = self.0.lock().unwrap();
            let at = s.frames.len();
            s.lifecycle.push(("ended", hash, at));
            Ok(())
        }
        fn wrath_cache(&mut self, c: &CharacterRef, hash: u32) -> Result<(), String> {
            self.0.lock().unwrap().wrath.push((player_key(c), hash));
            Ok(())
        }
        fn subclass_earned(&mut self, _: &CharacterRef, hash: u32) -> Result<(), String> {
            let mut s = self.0.lock().unwrap();
            let at = s.frames.len();
            s.lifecycle.push(("subclass", hash, at));
            Ok(())
        }
        fn patrol_mission(&mut self, c: &CharacterRef, reputation: u32, glimmer: u32, xp: u32, coins: u32) -> Result<(), String> {
            let mut s = self.0.lock().unwrap();
            s.patrols.push((c.key(), reputation, glimmer, xp));
            s.coins += coins;
            Ok(())
        }
        fn prison_round(&mut self, c: &CharacterRef, round: u32) -> Result<(), String> {
            self.0.lock().unwrap().patrols.push((c.key(), round, 0, 0));
            Ok(())
        }
        fn enemy_killed(&mut self, c: &CharacterRef, count: u32, _: &[u32]) -> Result<(), String> {
            self.0.lock().unwrap().kills.push((c.key(), count));
            Ok(())
        }
    }

    fn base() -> d1_oracle::sensor::SensorPhaseUpdate {
        d1_oracle::sensor::SensorPhaseUpdate {
            gen: 0, name_hash: GROUP, name_i8: 0x10, name_sub: 3, phase: 0, tail: None,
            clients: Vec::new(), authority: None,
        }
    }

    const LIST: &str = "@authority 13
@phase 0
0x2fe7dbe6 0x6 0 1 0
0x2fe7dbe6 0x6 1 1 0
0x4786c0e0 0xf 0 1 0
";

    /// The reveal: cinematic-only, with its manifest hashes (synthetic values).
    const CINE_LINE: &str = "165 cine_reveal 0x4786c0e0 list.txt hash=0x0BBD0E26 kind=cinematic \
        type=0x648999F4 type2=0x4D78882E place=0xB22417AE regions=0:25,1:26";
    /// The same world served as a gameplay activity.
    const GAMEPLAY_LINE: &str = "165 cine_reveal 0x4786c0e0 list.txt hash=0x0BBD0E26 \
        type=0x648999F4 type2=0x648999F4 place=0xB22417AE regions=0:25,1:26";
    /// No manifest hashes: no completion body.
    const BARE_LINE: &str = "165 cine_reveal 0x4786c0e0 list.txt hash=0x0BBD0E26 kind=cinematic regions=0:25,1:26";
    const HOST: u64 = 0xD1A0_0000_0000_0042;

    fn bridge_with(shared: &Arc<Mutex<Shared>>, die_after_start: bool, stand_in: bool, line: &str) -> ScriptBridge {
        bridge_worlds(shared, die_after_start, stand_in, line, None)
    }

    fn bridge_worlds(
        shared: &Arc<Mutex<Shared>>,
        die_after_start: bool,
        stand_in: bool,
        line: &str,
        worlds: Option<&crate::generated::GeneratedWorlds>,
    ) -> ScriptBridge {
        let activity = ScriptedActivity::parse_with(line, &base(), &|_| Ok(LIST.to_string()), worlds).unwrap();
        if worlds.is_some() {
            return bridge_of(shared, die_after_start, stand_in, activity);
        }
        assert_eq!(activity.lifetime, RowKey { group: GROUP, kind: 0x10, index: 3 });
        assert_eq!(activity.machine(), 13);
        bridge_of(shared, die_after_start, stand_in, activity)
    }

    fn bridge_of(shared: &Arc<Mutex<Shared>>, die_after_start: bool, stand_in: bool, activity: ScriptedActivity) -> ScriptBridge {
        bridge_delayed(shared, die_after_start, stand_in, activity, Duration::ZERO)
    }

    fn bridge_delayed(
        shared: &Arc<Mutex<Shared>>,
        die_after_start: bool,
        stand_in: bool,
        activity: ScriptedActivity,
        start_delay: Duration,
    ) -> ScriptBridge {
        let config = config_with(shared, HashMap::from([(165, activity)]), start_delay);
        let s = shared.clone();
        ScriptBridge::with_launcher(
            Arc::new(config),
            Box::new(move |_| {
                s.lock().unwrap().launches += 1;
                Ok(Box::new(FakeSidecar { shared: s.clone(), out: VecDeque::new(), stage: 0, stage_at: 0, die_after_start, stand_in })
                    as Box<dyn SidecarLink>)
            }),
        )
    }

    #[test]
    fn a_scene_with_a_step_schedule_is_not_scripted() {
        let line = |i: u16, kind: &str| ScriptedActivity::parse(&format!("{i} w 0x4786c0e0 list.txt kind={kind}"), &base(), &|_| Ok(LIST.to_string())).unwrap();
        let table = [(229, line(229, "cinematic")), (206, line(206, "cinematic")), (164, line(164, "gameplay"))];
        let mut c = config_with(&Arc::new(Mutex::new(Shared::default())), HashMap::from(table), Duration::ZERO);
        c.leave_scenes_to_steps(|i| i != 206);
        let mut left: Vec<u16> = c.activities.keys().copied().collect();
        left.sort();
        assert_eq!(left, [164, 206], "a scene without steps and a mission keep their script");
    }

    fn config_with(shared: &Arc<Mutex<Shared>>, activities: HashMap<u16, ScriptedActivity>, start_delay: Duration) -> ScriptConfig {
        let s = shared.clone();
        ScriptConfig {
            sidecar: vec!["fake".into()],
            activities,
            gen: 0,
            tail: None,
            incidents: crate::incident_catalog::tests::synthetic(),
            incidents_path: None,
            mission_phase: true,
            send_unlisted: false,
            delta_init: false,
            scoreboard_columns: Vec::new(),
            rewards: Arc::new(Mutex::new(RecordingRewards(shared.clone()))),
            codec: Arc::new(move || CodecWorker::inline(recording(s.clone()))),
            active_bundles: true,
            start_delay,
            arrival_cushion: Duration::ZERO,
            force_phase_teleport: false,
            intro_exit_move: false,
            cine_exit_move: false,
            host_moves: Vec::new(),
            list_retry: None,
            world_loot: Vec::new(),
            device_rules: Vec::new(),
            assist: None,
            patrols: None,
        }
    }

    /// A config with no scripted activity, for another module's tests of its rewards.
    pub(crate) fn test_config(rewards: Arc<Mutex<dyn ActivityRewards + Send>>) -> ScriptConfig {
        ScriptConfig { rewards, ..config_with(&Arc::default(), HashMap::new(), Duration::ZERO) }
    }

    fn bridge(shared: &Arc<Mutex<Shared>>, die_after_start: bool) -> ScriptBridge {
        bridge_with(shared, die_after_start, false, CINE_LINE)
    }

    #[test]
    fn wrath_cache_only_for_the_named_roster_member_in_the_final_room() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_with(&shared, false, false, &GAMEPLAY_LINE.replace("cine_reveal", "raid_promise"));
        let t = Instant::now();
        b.on_client_message(&join(9), 165, HOST, t);
        let claim = parse_sidecar_line(r#"{"type":"wrath_cache","player":"0909090909090909"}"#).unwrap().unwrap();
        b.apply(claim.clone(), t);
        assert!(shared.lock().unwrap().wrath.is_empty());
        b.apply(SidecarMsg::Phase {
            index: 9, name: Some("guard_boss_phase".into()), name_hash: None, slice_hash: None, region: Some(26),
        }, t);
        b.guest_joins([4; 8]);
        b.apply(SidecarMsg::WrathCache { player: "0404040404040404".into() }, t);
        b.apply(SidecarMsg::WrathCache { player: "0303030303030303".into() }, t);
        b.left_players.insert([9; 8]);
        b.apply(claim.clone(), t);
        assert!(shared.lock().unwrap().wrath.is_empty());
        b.left_players.clear();
        b.apply(claim.clone(), t);
        b.apply(claim, t);
        assert_eq!(shared.lock().unwrap().wrath, vec![("0909090909090909".to_string(), 0x0BBD0E26)]);
    }

    #[test]
    fn wrath_rejoin_refreshes_the_same_slot_and_claims_once() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_with(&shared, false, false, &GAMEPLAY_LINE.replace("cine_reveal", "raid_promise"));
        let t = Instant::now();
        b.on_client_message(&join(9), 165, HOST, t);
        b.on_client_message(&join(7), 165, HOST, t);
        b.apply(SidecarMsg::Phase {
            index: 9, name: Some("guard_boss_phase".into()), name_hash: None, slice_hash: None, region: Some(26),
        }, t);
        let claim = SidecarMsg::WrathCache { player: "0909090909090909".into() };
        for revision in [10, 11] {
            b.player_left([9; 8], t);
            assert_eq!(b.present().count(), 1);
            b.apply(claim.clone(), t);
            assert_eq!(shared.lock().unwrap().wrath.len(), usize::from(revision == 11));
            let mut rejoin = join(9);
            if let ClientMessage::JoinRequest { struct_image } = &mut rejoin {
                struct_image[0x37] = revision;
            }
            b.on_client_message(&rejoin, 165, HOST, t);
            assert_eq!(b.present().count(), 2);
            assert_eq!(b.players[0].identity[39], revision);
            assert_eq!(player_key_bytes(&b.players[1]), Some([7; 8]));
            b.apply(claim.clone(), t);
            assert_eq!(shared.lock().unwrap().wrath.len(), 1);
        }
        // A different, still-unclaimed character can rejoin during
        // results. A delayed cache report must not reach the store.
        b.player_left([7; 8], t);
        b.apply(SidecarMsg::ActivityComplete {}, t);
        b.on_client_message(&join(7), 165, HOST, t);
        assert_eq!(b.present().count(), 2);
        b.apply(SidecarMsg::WrathCache { player: "0707070707070707".into() }, t);
        assert_eq!(shared.lock().unwrap().wrath.len(), 1);
    }

    #[test]
    fn shared_raid_cinematics_identify_the_viewer() {
        for activity in ["raid_promise"] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_with(&shared, false, false, &GAMEPLAY_LINE.replace("cine_reveal", activity));
            let t = Instant::now();
            b.on_client_message(&join(7), 165, HOST, t);
            b.on_client_message(&join(8), 165, HOST, t);
            let mut t = t;
            run_for(&mut b, &mut t, 1.0, &mut Vec::new());
            shared.lock().unwrap().sent.clear();
            for (viewer, id) in [(None, 891), (Some([8; 8]), 1726), (Some([7; 8]), 891), (Some([5; 8]), 1726)] {
                b.set_reporter(viewer);
                b.on_client_message(&incident(id, Some((CINE, 6, 0))), 165, HOST, t);
            }
            b.player_left([8; 8], t);
            b.set_reporter(Some([8; 8]));
            b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
            let log = shared.lock().unwrap();
            let votes: Vec<_> = log.sent.iter().filter_map(|msg| match msg {
                HostMsg::CinematicSkipped { key, .. } => Some(("skip", key.as_str())),
                HostMsg::CinematicFinished { key, .. } => Some(("finished", key.as_deref().unwrap_or("?"))),
                _ => None,
            }).collect();
            assert_eq!(votes, [("skip", "0808080808080808"), ("finished", "0707070707070707")], "{activity}");
        }
    }

    fn join(identity: u8) -> ClientMessage {
        let mut struct_image = vec![0u8; 0x200];
        struct_image[0x10..0x38].fill(identity);
        ClientMessage::JoinRequest { struct_image }
    }

    /// A udt 18 struct image reporting `t`, naming a row at bit 303 as 3403 does.
    fn incident(t: u32, row: Option<(u32, u8, i16)>) -> ClientMessage {
        let mut body = vec![0u8; 64];
        if let Some((group, kind, index)) = row {
            let mut put = |at: usize, n: usize, v: u64| {
                for i in 0..n {
                    if (v >> (n - 1 - i)) & 1 == 1 {
                        body[(at + i) / 8] |= 0x80 >> ((at + i) % 8);
                    }
                }
            };
            put(303, 32, u64::from(group));
            put(335, 7, u64::from(kind) + 1);
            put(342, 16, (i32::from(index) + 0x8000) as u64);
        }
        ClientMessage::Other { user_defined_type: 18, struct_image: crate::state::incident_image(t, &body) }
    }

    fn slice(region: u32) -> ClientMessage {
        let mut struct_image = vec![0u8; 0x220];
        struct_image[0xB8..0xBC].copy_from_slice(&region.to_le_bytes());
        struct_image[0xBC..0xC0].copy_from_slice(&0x1234_5678u32.to_le_bytes());
        ClientMessage::ClientAuthoritativeDataUpdate { struct_image }
    }

    /// A udt 21 image naming `region` with the empty-name hash.
    fn slice_unnamed(region: u32) -> ClientMessage {
        let mut struct_image = vec![0u8; 0x220];
        struct_image[0xB8..0xBC].copy_from_slice(&region.to_le_bytes());
        struct_image[0xBC..0xC0].copy_from_slice(&0x811C_9DC5u32.to_le_bytes());
        ClientMessage::ClientAuthoritativeDataUpdate { struct_image }
    }

    fn lifetime_of(plan: &FramePlan) -> Option<i8> {
        plan.entries.iter().find(|(k, _)| k.kind == 0x10).and_then(|(_, r)| r.a.as_ref()).map(|(_, i)| i[0] as i8)
    }

    fn cinematic_of(plan: &FramePlan, index: i16) -> Option<(u32, u32, u8)> {
        let (_, r) = plan.entries.iter().find(|(k, _)| k.kind == 6 && k.index == index)?;
        let i = &r.a.as_ref()?.1;
        Some((u32_at(i, 0), u32_at(i, 4), i[8]))
    }

    fn cinematic_of_row(r: &Row) -> Option<(u32, u32, u8)> {
        let i = &r.a.as_ref()?.1;
        Some((u32_at(i, 0), u32_at(i, 4), i[8]))
    }

    fn u32_at(b: &[u8], at: usize) -> u32 {
        u32::from_le_bytes(b[at..at + 4].try_into().unwrap())
    }

    /// Drive the bridge as the instance does, for `secs` seconds in 250 ms polls.
    fn run_for(b: &mut ScriptBridge, t: &mut Instant, secs: f32, frames: &mut Vec<Vec<u8>>) {
        let end = *t + Duration::from_secs_f32(secs);
        while *t < end {
            *t += Duration::from_millis(250);
            if let Some(f) = b.sensor_due(*t) {
                frames.push(f);
            }
        }
    }

    // ── D1_AH_PUBLIC_AMBIENT: a public instance's ambient run ──

    fn squad_row(index: i16) -> (RowKey, Row) {
        (
            RowKey { group: ambient_test_support::AMBIENT_BUNDLE, kind: crate::row_encoders::KIND_SQUAD, index },
            Row { has_a: true, has_b: true, a: None, b: None },
        )
    }

    #[test]
    fn an_ambient_run_starts_the_region_bundles_and_routes_its_rows() {
        use ambient_test_support::*;
        let log = Arc::new(Mutex::new(Log::default()));
        let mut b = ambient_test_support::bridge(&log, true);
        let host = 0xD1A0_0000_0000_0A01;
        let inbox = PublicInboxRef::default();
        public_row_links().register(ambient_route_key(host), &inbox);
        let mut t = Instant::now();
        let bundles = [AMBIENT_BUNDLE, 0x1111_2222];
        b.start_ambient_world("ambient_test_world", vec![squad_row(AMBIENT_SQUAD_INDEX), squad_row(5)], &bundles, host, "Earth region 48", t);
        assert_eq!(b.ambient_started(), Some(false));
        run_for(&mut b, &mut t, 5.0, &mut Vec::new());
        assert_eq!(b.ambient_started(), Some(true));
        let sent = log.lock().unwrap().sent.clone();
        assert!(matches!(&sent[0], HostMsg::Hello { activity, bundles_path: None, .. } if activity == "ambient_test_world"), "{sent:?}");
        let at = |m: &HostMsg| sent.iter().position(|s| s == m);
        let (active, start) = (at(&HostMsg::ActiveBundles { bundles: bundles.to_vec(), passed: Vec::new() }), at(&HostMsg::Start));
        assert!(active.is_some() && active < start, "the region's bundles are active before the scripts start: {sent:?}");
        let routed = inbox.lock().unwrap().rows.clone();
        let (key, row) = &routed[0];
        assert_eq!((key.group, key.kind, key.index), (AMBIENT_BUNDLE, crate::row_encoders::KIND_SQUAD, AMBIENT_SQUAD_INDEX));
        assert!(row.a.is_some(), "the squad has a value");
        assert_eq!(routed.len(), 1, "only the changed row");
        // A placed squad's objective needs a value too, or the squad never gets a member (F46): once, to the instance.
        let placed = |index| ItemChange {
            item: ItemRef { bundle: AMBIENT_BUNDLE, type_id: 1, type_index: index },
            kind: "squad".into(),
            state: serde_json::json!({"wave": 0, "roster": [1], "placedAt": 1, "objective": {"bundle": AMBIENT_BUNDLE, "typeId": 3, "typeIndex": 2}}),
            initial: false,
            wire: None,
        };
        b.apply_change(placed(5), t);
        b.apply_change(placed(AMBIENT_SQUAD_INDEX), t);
        let rows = inbox.lock().unwrap().rows.clone();
        let objectives: Vec<_> = rows.iter().filter(|(k, _)| k.kind == 3).collect();
        assert_eq!(objectives.len(), 1, "{rows:?}");
        assert_eq!((objectives[0].0.index, objectives[0].1.a.as_ref().map(|a| a.1.len())), (2, Some(crate::row_encoders::OBJECTIVE_SIZE)));
        drop(b);
        // The bridge stopping takes its values from the route.
        let late = PublicInboxRef::default();
        public_row_links().register(ambient_route_key(host), &late);
        assert!(late.lock().unwrap().rows.is_empty());
    }

    #[test]
    fn an_ambient_run_without_scripts_starts_nothing() {
        use ambient_test_support::*;
        let log = Arc::new(Mutex::new(Log::default()));
        let mut b = ambient_test_support::bridge(&log, false);
        let host = 0xD1A0_0000_0000_0A02;
        let inbox = PublicInboxRef::default();
        public_row_links().register(ambient_route_key(host), &inbox);
        let mut t = Instant::now();
        b.start_ambient_world("ambient_test_world", vec![squad_row(AMBIENT_SQUAD_INDEX)], &[AMBIENT_BUNDLE], host, "Earth region 7", t);
        run_for(&mut b, &mut t, 5.0, &mut Vec::new());
        assert_eq!(b.ambient_started(), None, "no scripts: the run is gone");
        assert!(inbox.lock().unwrap().rows.is_empty());
        assert!(log.lock().unwrap().sent.contains(&HostMsg::End), "the sidecar is told to end");
    }

    #[test]
    fn an_ambient_bridge_has_no_status_file_and_no_links() {
        use ambient_test_support::{Log, AMBIENT_BUNDLE, AMBIENT_SQUAD_INDEX};
        let path = std::env::temp_dir().join(format!("d1-ambient-status-{}.json", std::process::id()));
        let _ = std::fs::remove_file(&path);
        // No process env is touched: an ordinary bridge is given the status file through its setter.
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut normal = bridge(&shared, false);
        normal.set_status_file(Some(path.clone()));
        let log = Arc::new(Mutex::new(Log::default()));
        let mut amb = ambient_test_support::bridge(&log, true);
        assert!(normal.status.is_some(), "an ordinary bridge takes a status file");
        assert!(amb.status.is_none(), "an ambient one has none");
        drop(normal);
        let mut t = Instant::now();
        amb.start_ambient_world("ambient_test_world", vec![squad_row(AMBIENT_SQUAD_INDEX)], &[AMBIENT_BUNDLE], 0xD1A0_0000_0000_0A03, "r", t);
        run_for(&mut amb, &mut t, 5.0, &mut Vec::new());
        assert_eq!(amb.ambient_started(), Some(true));
        assert!(!path.exists(), "nothing written");
        assert!(amb.interaction_link.is_none() && amb.ready_link.is_none() && amb.incident_link.is_none() && amb.sense_link.is_none());
    }

    #[test]
    fn a_bridge_without_an_ambient_run_routes_nothing_new() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let b = bridge(&shared, false);
        assert_eq!(b.ambient_started(), None);
        assert!(b.ambient.is_none());
    }

    // ── D1_AH_SCRIPTS_SCOREBOARD: the kind-15 scoreboard at the completion ──

    /// The synthetic catalogue with the kill chain's two incidents at their real indices
    /// (734 `any_kill`, 1825 `kill`) and the real name hashes, and the one of a dropped objective.
    fn kill_catalogue() -> crate::incident_catalog::IncidentCatalog {
        use crate::pvp_driver::incidents;
        let mut text = String::from("index\tname_hash\tname\tpayload_selector\taux\n");
        for i in 0..=3403u32 {
            let hash = match i {
                734 => incidents::ANY_KILL,
                1825 => incidents::KILL,
                158 => OBJECTIVE_DROPPED,
                _ => match crate::incident_catalog::known::ALL.iter().find(|k| k.index == i) {
                    Some(k) => k.hash,
                    None => 0x1000_0000 + i,
                },
            };
            text.push_str(&format!("{i}\t{hash:#010x}\t\t17\t65535,65535,65535,65535\n"));
        }
        crate::incident_catalog::IncidentCatalog::parse(&text).expect("catalogue")
    }

    /// A udt 18 reporting a whole chain of incidents, no player named as the killer.
    fn chain(indices: &[u32]) -> ClientMessage {
        chain_by(indices, 0)
    }

    /// [`chain`], naming the player `killer` at body bit 627.
    fn chain_by(indices: &[u32], killer: u64) -> ClientMessage {
        let mut body = [0u8; 100];
        for k in (0..64).filter(|k| killer >> (63 - k) & 1 == 1) {
            body[(627 + k) / 8] |= 0x80 >> ((627 + k) % 8);
        }
        let mut image = crate::state::incident_image(indices[0], &body);
        image[0..4].copy_from_slice(&(indices.len() as u32).to_le_bytes());
        for (k, t) in indices.iter().enumerate() {
            image[4 + 4 * k..8 + 4 * k].copy_from_slice(&t.to_le_bytes());
        }
        ClientMessage::Other { user_defined_type: 18, struct_image: image }
    }

    fn scoreboard_bridge(shared: &Arc<Mutex<Shared>>, on: bool) -> ScriptBridge {
        let mut b = bridge(shared, false);
        Arc::get_mut(&mut b.config).expect("one owner").incidents = kill_catalogue();
        b.set_scoreboard(on);
        b
    }

    /// The scripted reveal from a join to its end, `reports` arriving while it plays.
    fn play_reveal(b: &mut ScriptBridge, t: &mut Instant, wire: &mut Vec<Vec<u8>>, reports: &[ClientMessage]) {
        run_for(b, t, 0.75, wire);
        b.on_client_message(&slice(25), 165, HOST, *t);
        run_for(b, t, 3.0, wire);
        for r in reports {
            b.on_client_message(r, 165, HOST, *t);
        }
        run_for(b, t, 6.5, wire);
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, *t);
        run_for(b, t, 0.5, wire);
        b.on_client_message(&slice(26), 165, HOST, *t);
        run_for(b, t, 4.5, wire);
        b.on_client_message(&incident(891, None), 165, HOST, *t);
        run_for(b, t, 1.0, wire);
    }

    /// The frames that carried the kind-15 row's value: (frame index, A image).
    fn scoreboard_frames(shared: &Arc<Mutex<Shared>>) -> Vec<(usize, Vec<u8>)> {
        let s = shared.lock().unwrap();
        s.frames
            .iter()
            .enumerate()
            .filter_map(|(i, p)| {
                let (_, r) = p.entries.iter().find(|(k, _)| k.kind == 0xF && k.group == GROUP)?;
                let (tag, image) = r.a.as_ref()?;
                (*tag == crate::scoreboard_rows::TAG).then(|| (i, image.clone()))
            })
            .collect()
    }

    fn f32_at(b: &[u8], at: usize) -> f32 {
        f32::from_le_bytes(b[at..at + 4].try_into().unwrap())
    }

    fn stat_at(col: usize) -> usize {
        crate::scoreboard_rows::PLAYER_ROWS + crate::scoreboard_rows::ROW_STATS + 4 * col
    }

    #[test]
    fn an_enemy_kill_chain_reports_one_kill_for_its_killer_and_a_death_none() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = scoreboard_bridge(&shared, false);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(7), 165, HOST, t);
        play_reveal(&mut b, &mut t, &mut wire, &[chain_by(&[734, 1825], 0x0707_0707_0707_0707), chain_by(&[734, 1825, 2079], 0x0707_0707_0707_0707), chain(&[2079]), chain_by(&[734, 1825], 0x0707_0707_0707_0707)]);
        let key = u64::from_le_bytes([7; 8]);
        assert_eq!(shared.lock().unwrap().kills, vec![(key, 1), (key, 1)], "two kill chains; the death chains pay nothing");
    }

    #[test]
    fn a_report_names_its_medals_and_orbs() {
        let incidents = IncidentCatalog::built_in().unwrap();
        let index = |name: &str| (0..4000u32).find(|i| incidents.name_hash(*i) == Some(crate::incident_catalog::fnv1(name))).unwrap_or_else(|| panic!("{name}"));
        for m in MEDALS {
            index(&format!("strike_medal_{m}")); // every one is in the client's registry
        }
        let mut image = vec![0u8; 0xD8];
        let ids = [index("strike_medal_primary_spree_triple"), index("player_died"), index("player_created_orb"), index("player_created_orb")];
        for (k, id) in std::iter::once(4).chain(ids).enumerate() {
            image[4 * k..4 * k + 4].copy_from_slice(&id.to_le_bytes());
        }
        assert_eq!(medal_names(&incidents, &image, 4), ["primary_spree_triple", "orb", "orb"]);
    }

    /// The connections pay a patrol's kills (`ActivityInstance::counts_kills`); its scripts are told of each once, for
    /// their missions, and have a finished mission paid.
    #[test]
    fn a_scripted_patrol_counts_kills_for_its_missions_and_leaves_the_pay_to_the_connections() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = scoreboard_bridge(&shared, false);
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        run_for(&mut b, &mut t.clone(), 1.0, &mut Vec::new());
        let kill = chain_by(&[734, 1825], 0x0707_0707_0707_0707);
        let told = |shared: &Arc<Mutex<Shared>>| shared.lock().unwrap().sent.iter().filter(|m| matches!(m, HostMsg::Kill { .. })).cloned().collect::<Vec<_>>();
        b.on_client_message(&kill, 165, HOST, t);
        assert_eq!(told(&shared), [], "a mission's scripts are told nothing");
        assert_eq!(shared.lock().unwrap().kills.len(), 1, "its run pays");
        b.run.as_mut().unwrap().activity.activity = "patrol_deltas_com01".into();
        b.on_client_message(&kill, 165, HOST, t);
        b.on_client_message(&kill, 165, HOST, t);
        assert_eq!(shared.lock().unwrap().kills.len(), 1, "a patrol's pays nothing");
        assert_eq!(told(&shared), [HostMsg::Kill { key: "0707070707070707".into(), count: 1 }], "the report of one kill, on two connections");
        assert_eq!(serde_json::to_string(&told(&shared)[0]).unwrap(), r#"{"type":"kill","key":"0707070707070707","count":1}"#);
        let deeds = |shared: &Arc<Mutex<Shared>>| shared.lock().unwrap().sent.iter().filter(|m| matches!(m, HostMsg::Deed { .. })).cloned().collect::<Vec<_>>();
        assert_eq!(deeds(&shared), []);
        let ClientMessage::Other { struct_image: mut head_shot, user_defined_type } = chain_by(&[734, 1825, 3868], 0x0707_0707_0707_0707) else { unreachable!() };
        head_shot[0xD8] = 9; // another kill's serial
        b.on_client_message(&ClientMessage::Other { struct_image: head_shot, user_defined_type }, 165, HOST, t);
        assert_eq!(deeds(&shared), [HostMsg::Deed { what: "precision".into(), count: 1 }]);
        shared.lock().unwrap().sent.retain(|m| !matches!(m, HostMsg::Deed { .. }));
        // An emote counts once as well; the serial its body starts with tells one from the next.
        let emote = |serial: u8| {
            let ClientMessage::Other { mut struct_image, user_defined_type } = chain_by(&[2792], 0x0707_0707_0707_0707) else { unreachable!() };
            struct_image[0xD8] = serial;
            ClientMessage::Other { struct_image, user_defined_type }
        };
        for (serial, told) in [(1, 1), (1, 1), (2, 2)] {
            b.on_client_message(&emote(serial), 165, HOST, t);
            assert_eq!(deeds(&shared), vec![HostMsg::Deed { what: "emote".into(), count: 1 }; told]);
        }
        assert_eq!(serde_json::to_string(&deeds(&shared)[0]).unwrap(), r#"{"type":"deed","what":"emote","count":1}"#);
        let dropped = |shared: &Arc<Mutex<Shared>>| shared.lock().unwrap().sent.iter().filter(|m| matches!(m, HostMsg::MissionDropped {})).count();
        b.on_client_message(&chain_by(&[158], 0x0707_0707_0707_0707), 165, HOST, t);
        assert_eq!(dropped(&shared), 1, "the player's own Abandon");
        assert_eq!(serde_json::to_string(&HostMsg::MissionDropped {}).unwrap(), r#"{"type":"mission_dropped"}"#);
        let done = parse_sidecar_line(r#"{"type":"patrol_mission","reputation":40,"glimmer":50,"xp":250}"#).unwrap().unwrap();
        b.apply(done, t);
        assert_eq!(shared.lock().unwrap().patrols, [(u64::from_le_bytes([7; 8]), 40, 50, 250)]);
        assert_eq!(shared.lock().unwrap().coins, 0);
        b.apply(parse_sidecar_line(r#"{"type":"patrol_mission","reputation":100,"glimmer":500,"xp":750,"coins":2}"#).unwrap().unwrap(), t);
        assert_eq!(shared.lock().unwrap().coins, 2);
        shared.lock().unwrap().patrols.clear();
        b.apply(parse_sidecar_line(r#"{"round":3,"type":"prison_round"}"#).unwrap().unwrap(), t);
        assert_eq!(shared.lock().unwrap().patrols, [(u64::from_le_bytes([7; 8]), 3, 0, 0)], "a round of the Prison");
        while b.take_incident().is_some() {}
        shared.lock().unwrap().bodies.clear();
        // With the incident of its kind (the test catalogue's name for 2840) he is told as well; another incident is not sent.
        for incident in [0x1000_0000 + 2840, 0x1000_0000 + 2841] {
            b.apply(SidecarMsg::PatrolMission { reputation: 40, glimmer: 50, xp: 250, incident: Some(incident), coins: 0 }, t);
        }
        run_for(&mut b, &mut t.clone(), 1.0, &mut Vec::new());
        let bodies = shared.lock().unwrap().bodies.clone();
        assert_eq!(bodies.iter().map(|(tag, _)| *tag).collect::<Vec<_>>(), [crate::completion::EVENT_BODY_TAG]);
        assert_eq!((&bodies[0].1[0x10..0x18], &bodies[0].1[0x28..0x30]), (&HOST.to_le_bytes()[..], &[7; 8][..]), "this host says it of him");
        let image = b.take_incident().expect("one message");
        assert_eq!([u32_at(&image, 0), u32_at(&image, 4), u32_at(&image, 8)], [2, 462, 2840]);
        assert!(b.take_incident().is_none());
    }

    #[test]
    fn a_kill_chain_with_no_scripted_run_reports_nothing() {
        // The Crucible's case: the activity is not one the bridge runs, so there is no run.
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = scoreboard_bridge(&shared, false);
        let t = Instant::now();
        b.on_client_message(&join(7), 999, HOST, t);
        b.on_client_message(&chain_by(&[734, 1825], 0x0707_0707_0707_0707), 999, HOST, t);
        assert!(shared.lock().unwrap().kills.is_empty());
    }

    #[test]
    fn the_scoreboard_knob_off_sends_no_scoreboard_row() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = scoreboard_bridge(&shared, false);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(7), 165, HOST, t);
        play_reveal(&mut b, &mut t, &mut wire, &[chain(&[734, 1825]), chain(&[2079])]);
        assert!(scoreboard_frames(&shared).is_empty(), "off: no 0xF row value");
        assert!(b.take_incident().is_some(), "the completion still goes");
        assert!(b.rows().get(&RowKey { group: GROUP, kind: 0xF, index: 0 }).is_some_and(|r| r.a.is_none()));
    }

    /// In a fireteam the physics host's client sends everyone's kill reports (20 December, hosted).
    #[test]
    fn a_kill_counts_for_the_player_it_names_not_for_its_sender() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = scoreboard_bridge(&shared, true);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(7), 165, HOST, t);
        run_for(&mut b, &mut t, 0.75, &mut wire);
        b.players.push(CharacterRef { identity: vec![9; 40] });
        b.set_reporter(Some([7; 8]));
        for killer in [0x0707_0707_0707_0707, 0x0909_0909_0909_0909, 0x0909_0909_0909_0909] {
            b.on_client_message(&chain_by(&[734, 1825], killer), 165, HOST, t);
        }
        b.on_client_message(&chain(&[2079]), 165, HOST, t);
        let score = &b.run.as_ref().expect("a run").score;
        assert_eq!(score[&[7; 8]], MissionScore { kills: 1, deaths: 1, ..Default::default() });
        assert_eq!(score[&[9; 8]], MissionScore { kills: 2, ..Default::default() });
    }

    #[test]
    fn only_the_reporters_own_kill_is_offered_for_a_drop() {
        struct Drops(Arc<Mutex<Vec<u64>>>);
        impl ActivityRewards for Drops {
            fn grant_activity_rewards(&mut self, _: &CharacterRef, _: u32, _: &ActivityOutcome) -> Result<(), String> {
                Ok(())
            }
            fn enemy_drop(&mut self, _: &CharacterRef, _: u32, id: u64, _: &[u32]) -> Result<(), String> {
                self.0.lock().unwrap().push(id);
                Ok(())
            }
        }
        let offered = Arc::new(Mutex::new(Vec::new()));
        let mut b = scoreboard_bridge(&Arc::new(Mutex::new(Shared::default())), false);
        b.rewards = Arc::new(Mutex::new(Drops(offered.clone())));
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        b.players.push(CharacterRef { identity: vec![9; 40] });
        b.set_reporter(Some([7; 8]));
        for killer in [0x0707_0707_0707_0707, 0x0909_0909_0909_0909] {
            b.on_client_message(&chain_by(&[734, 1825], killer), 165, HOST, t);
        }
        assert_eq!(*offered.lock().unwrap(), [0x0707_0707_0707_0707], "a teammate's kill offers none");
    }

    #[test]
    fn the_scoreboard_row_carries_the_players_kills_and_deaths_at_the_completion() {
        use crate::scoreboard_rows as sr;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = scoreboard_bridge(&shared, true);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(7), 165, HOST, t);
        let kill = chain_by(&[734, 1825], 0x0707_0707_0707_0707);
        // The last two: a kill no player made, and one by somebody who is not in the activity.
        let others = [chain(&[734, 1825]), chain_by(&[734, 1825], 0x0909_0909_0909_0909)];
        play_reveal(&mut b, &mut t, &mut wire, &[kill, chain_by(&[734, 1825, 1424, 678], 0x0707_0707_0707_0707), chain(&[2079]), others[0].clone(), others[1].clone()]);
        let sent = scoreboard_frames(&shared);
        assert!(!sent.is_empty(), "the row went out");
        let image = &sent[0].1;
        let row = sr::PLAYER_ROWS;
        assert_eq!(image.len(), sr::SIZE);
        assert_eq!(u32_at(image, sr::PLAYER_COUNT), 1);
        assert_eq!(&image[row..row + 8], [7u8; 8], "the player key (uniform here; scoreboard_rows pins the field and byte order)");
        assert_eq!(u32_at(image, row + sr::ROW_STAT_COUNT), 23);
        assert_eq!(f32_at(image, stat_at(0)), 2.0, "kills");
        assert_eq!(f32_at(image, stat_at(22)), 1.0, "deaths");
        assert_eq!(f32_at(image, stat_at(18)), 1.0, "precision kills");
        assert_eq!(f32_at(image, stat_at(12)), 1.0, "special kills");
        assert_eq!(f32_at(image, stat_at(4)), 0.5, "precision kills by kills");
        assert_eq!(u32_at(image, sr::CATEGORY), 0x811C_9DC5);
        assert_eq!(u32_at(image, sr::TEAM_COUNT), 0);
        assert_eq!(u32_at(image, row + sr::ROW_REWARD_COUNT), 0, "no rewards array");
        // Kept set: the table still holds it after the end.
        assert!(b.rows().get(&RowKey { group: GROUP, kind: 0xF, index: 0 }).is_some_and(|r| r.a.is_some()));
    }

    #[test]
    fn the_scoreboard_row_goes_before_the_results_lifetime() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = scoreboard_bridge(&shared, true);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(7), 165, HOST, t);
        play_reveal(&mut b, &mut t, &mut wire, &[]);
        let first = scoreboard_frames(&shared)[0].0;
        let s = shared.lock().unwrap();
        let late = s.frames.iter().position(|p| matches!(lifetime_of(p), Some(l) if l >= 6)).expect("results frame");
        assert!(first < late, "the row (frame {first}) precedes the lifetime's results (frame {late})");
        // The completion body is submitted after the row was set (same apply).
        assert_eq!(s.bodies.len(), 1);
        drop(s);
        assert!(b.take_incident().is_some());
    }

    /// The item the store granted goes on the board after the results lifetime; an older grant's does not.
    #[test]
    fn the_scoreboard_goes_out_again_with_the_item_the_grant_gave() {
        use crate::scoreboard_rows as sr;
        let file = std::env::temp_dir().join(format!("d1-granted-{}", std::process::id()));
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = scoreboard_bridge(&shared, true);
        b.granted = Some(file.clone());
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(7), 165, HOST, t);
        let who = crate::reward_forward::target_word(&crate::reward_forward::target_of(&b.players[0])).unwrap();
        let hash = b.run.as_ref().unwrap().activity.hash;
        let line = |byte: &str| format!("{who} {hash:#010x} {}", byte.repeat(sr::ITEM_ELEMENT_SIZE));
        std::fs::write(&file, line("11")).unwrap();
        run_for(&mut b, &mut t, 0.75, &mut wire);
        b.on_client_message(&slice(25), 165, HOST, t);
        run_for(&mut b, &mut t, 9.5, &mut wire);
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        b.on_client_message(&slice(26), 165, HOST, t);
        run_for(&mut b, &mut t, 4.5, &mut wire);
        b.on_client_message(&incident(891, None), 165, HOST, t);
        for _ in 0..40 {
            if b.run.as_ref().unwrap().lifetime_state < 6 {
                run_for(&mut b, &mut t, 0.25, &mut wire);
            }
        }
        assert_eq!(b.run.as_ref().unwrap().lifetime_state, 6);
        let rewards = |shared: &Arc<Mutex<Shared>>| {
            let image = scoreboard_frames(shared).pop().unwrap().1;
            let row = sr::PLAYER_ROWS;
            (u32_at(&image, row + sr::ROW_REWARD_COUNT), image[row + sr::ROW_REWARDS + sr::REWARD_PAYLOAD])
        };
        assert_eq!(rewards(&shared).0, 0, "an earlier grant's item is not this one's");
        std::fs::write(&file, format!("{}\n{}", line("11"), line("22"))).unwrap();
        // A second player whose grant gave nothing to show does not hold the first one's item up.
        let mut other = b.players[0].clone();
        other.identity.fill(9);
        b.players.push(other);
        run_for(&mut b, &mut t, 0.75, &mut wire);
        assert_eq!(rewards(&shared), (1, 0x22));
        assert!(b.run.as_ref().unwrap().board_items.is_some(), "the other player's item may still come");
        let sent = scoreboard_frames(&shared).len();
        run_for(&mut b, &mut t, 3.0, &mut wire);
        let _ = std::fs::remove_file(&file);
        assert_eq!(scoreboard_frames(&shared).len(), sent, "the item goes out once");
        assert!(b.run.as_ref().unwrap().board_items.is_none(), "the activity is over (a film ends its lifetime right away)");
    }

    /// The King's Fall world's own list, its board live, the one Guardian joined.
    fn kings_fall(shared: &Arc<Mutex<Shared>>, own_rules: bool) -> (ScriptBridge, Instant) {
        let (activity, _) = profile_activity(160);
        let mut b = bridge_of(shared, false, false, activity);
        Arc::get_mut(&mut b.config).expect("one owner").incidents = kill_catalogue();
        b.set_scoreboard(true);
        b.set_hard_wipe(true);
        // The table's row is King's Fall's 160; the test's bridge serves it under 165.
        b.encoders.set_rows_activities(vec![160, 165]);
        b.own_rules = own_rules;
        let mut t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        run_for(&mut b, &mut t, 0.75, &mut Vec::new());
        (b, t)
    }

    /// The table's scoreboard row: the player count and each row's (identity, stat count, orbs, kills).
    #[allow(clippy::type_complexity)]
    fn board(b: &ScriptBridge) -> (Vec<([u8; 8], u32, f32, f32)>, u32) {
        use crate::scoreboard_rows as sr;
        let key = RowKey { group: b.run.as_ref().expect("a run").activity.lifetime.group, kind: 0xF, index: 0 };
        let image = &b.rows.get(&key).and_then(|r| r.a.as_ref()).expect("row 15 has its value").1;
        let rows = (0..u32_at(image, sr::PLAYER_COUNT) as usize)
            .map(|i| {
                let at = sr::PLAYER_STRIDE * i;
                let row = sr::PLAYER_ROWS + at;
                let id = image[row..row + 8].try_into().unwrap();
                (id, u32_at(image, row + sr::ROW_STAT_COUNT), f32_at(image, stat_at(0) + at), f32_at(image, stat_at(1) + at))
            })
            .collect();
        (rows, u32_at(image, sr::CATEGORY))
    }

    #[test]
    fn a_raids_board_is_live_and_starts_again_at_a_wipe_but_for_the_orbs() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, mut t) = kings_fall(&shared, true);
        let mut wire = Vec::new();
        assert_eq!(board(&b), (vec![([7; 8], 54, 0.0, 0.0)], crate::scoreboard_rows::NONE_HASH), "at the run's start");
        b.apply(phase(8, "oryx_boss_phase"), t);
        b.on_client_message(&chain_by(&[734, 1825], 0x0707_0707_0707_0707), 165, HOST, t);
        b.run.as_mut().unwrap().score.get_mut(&[7; 8]).unwrap().orbs_created = 3;
        run_for(&mut b, &mut t, 0.75, &mut wire);
        assert_eq!(board(&b), (vec![([7; 8], 54, 3.0, 1.0)], 0xB7D2_2610), "before any completion");

        b.apply(SidecarMsg::HardWipeArmed { armed: true }, t);
        let generation = b.rows.generation();
        b.on_client_message(&incident(2079, None), 165, HOST, t);
        for _ in 0..200 {
            if b.rows.generation() != generation {
                break;
            }
            assert_eq!(board(&b).0[0].3, 1.0, "the wipe screen shows the attempt's numbers");
            run_for(&mut b, &mut t, 0.1, &mut wire);
        }
        assert_ne!(b.rows.generation(), generation, "the reset list");
        assert_eq!(board(&b), (vec![([7; 8], 54, 3.0, 0.0)], 0xB7D2_2610));
    }

    /// Without `D1_AH_OWN_RULES` the client reads the mission definition in a raid too.
    #[test]
    fn without_its_own_rules_a_raid_gets_the_mission_board_and_a_late_death_stays_out_of_the_next_attempt() {
        use crate::scoreboard_rows as sr;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, mut t) = kings_fall(&shared, false);
        let mut wire = Vec::new();
        // (stat count, page, kills in column 0, deaths in column 22)
        let mission = |b: &ScriptBridge| {
            let key = RowKey { group: b.run.as_ref().unwrap().activity.lifetime.group, kind: 0xF, index: 0 };
            let image = &b.rows.get(&key).and_then(|r| r.a.as_ref()).expect("row 15 has its value").1;
            let count = u32_at(image, sr::PLAYER_ROWS + sr::ROW_STAT_COUNT);
            (count, u32_at(image, sr::CATEGORY), f32_at(image, stat_at(0)), f32_at(image, stat_at(22)))
        };
        b.apply(phase(8, "oryx_boss_phase"), t);
        b.apply(SidecarMsg::HardWipeArmed { armed: true }, t);
        b.on_client_message(&chain_by(&[734, 1825], 0x0707_0707_0707_0707), 165, HOST, t);
        run_for(&mut b, &mut t, 0.75, &mut wire);
        assert_eq!(mission(&b), (23, sr::NONE_HASH, 1.0, 0.0));

        // Two wipes, the second right after the first.
        for kills in [1.0, 0.0] {
            let generation = b.rows.generation();
            b.on_client_message(&incident(2079, None), 165, HOST, t);
            run_for(&mut b, &mut t, 0.75, &mut wire);
            while b.rows.generation() == generation {
                assert_eq!(mission(&b), (23, sr::NONE_HASH, kills, 1.0), "the attempt's numbers, its death among them");
                run_for(&mut b, &mut t, 0.1, &mut wire);
            }
            assert_eq!(mission(&b), (23, sr::NONE_HASH, 0.0, 0.0), "the reset list");
            b.on_client_message(&incident(2079, None), 165, HOST, t);
            run_for(&mut b, &mut t, 0.75, &mut wire);
            assert_eq!(mission(&b).3, 0.0, "the dead client's late report");
            for _ in 0..300 {
                if b.wipe.is_none_or(|w| w.step >= WIPE_STEPS.len()) {
                    break;
                }
                run_for(&mut b, &mut t, 0.1, &mut wire);
            }
            b.on_client_message(&incident(known::PLAYER_SPAWNED.index, None), 165, HOST, t);
            assert!(b.wipe.is_none(), "the wipe is over");
        }
    }

    #[test]
    fn a_leaver_keeps_no_row_on_the_live_board() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, mut t) = kings_fall(&shared, true);
        let mut wire = Vec::new();
        b.on_client_message(&join(9), 165, HOST, t);
        run_for(&mut b, &mut t, 0.75, &mut wire);
        assert_eq!(board(&b).0.iter().map(|r| r.0).collect::<Vec<_>>(), [[7; 8], [9; 8]]);
        b.player_left([9; 8], t);
        run_for(&mut b, &mut t, 0.75, &mut wire);
        assert_eq!(board(&b).0.iter().map(|r| r.0).collect::<Vec<_>>(), [[7; 8]]);
    }

    #[test]
    fn every_raid_script_has_its_board() {
        let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../scripts/56578");
        let raids: Vec<String> = std::fs::read_dir(dir)
            .expect("the scripts")
            .filter_map(|e| e.ok()?.file_name().into_string().ok())
            .filter(|n| n.contains("raid"))
            .collect();
        assert!(raids.len() >= 4, "{raids:?}");
        for r in raids {
            assert!(crate::scoreboard_rows::raid_columns(&r).is_some(), "{r} has no board layout");
        }
    }

    #[test]
    fn a_finished_run_keeps_its_scoreboard_counts_when_somebody_joins() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = scoreboard_bridge(&shared, true);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(7), 165, HOST, t);
        play_reveal(&mut b, &mut t, &mut wire, &[chain_by(&[734, 1825], 0x0707_0707_0707_0707)]);
        assert_eq!(f32_at(&scoreboard_frames(&shared)[0].1, stat_at(0)), 1.0);
        // The run ended; the same activity joined again does not start it over (issue 2131): the counts are the run's own.
        let counts = b.run.as_ref().map(|r| r.score.clone()).expect("run");
        b.on_client_message(&join(7), 165, HOST, t);
        assert_eq!(b.run.as_ref().map(|r| r.score.clone()), Some(counts.clone()));
        // Two players joined: a death counts for the one who reports it, and not at all without one.
        b.on_client_message(&join(8), 165, HOST, t);
        b.on_client_message(&chain(&[2079]), 165, HOST, t);
        assert_eq!(b.run.as_ref().map(|r| r.score.clone()), Some(counts.clone()));
        b.set_reporter(Some([8; 8]));
        b.on_client_message(&chain(&[2079]), 165, HOST, t);
        let mut score = counts;
        score.insert([8; 8], MissionScore { deaths: 1, ..Default::default() });
        assert_eq!(b.run.as_ref().map(|r| r.score.clone()), Some(score), "the death counts for the one who reports it");
    }

    // ── D1_AH_SCRIPTS_INTERACTABLE: the activity flag and the placement ──

    /// Synthetic values: a placement bundle, and a flag hash that is the test's own.
    const PLACED: u32 = 0xD7F6_8DA0;
    const TEST_FLAG: u32 = 0x1234_ABCD;

    fn interactable_bridge(shared: &Arc<Mutex<Shared>>, on: bool) -> ScriptBridge {
        let mut list = String::from("@authority 13\n@phase 0\n0x2fe7dbe6 0x6 0 1 0\n0x4786c0e0 0xf 0 1 0\n");
        for i in 5..21 {
            list.push_str(&format!("0x4786c0e0 0xc {i} 1 0\n"));
        }
        list.push_str("0xd7f68da0 0x4 52 1 0\n0xd7f68da0 0x21 71 1 0\n");
        let activity = ScriptedActivity::parse_with(GAMEPLAY_LINE, &base(), &|_| Ok(list.clone()), None).unwrap();
        let mut b = bridge_delayed(shared, false, false, activity, Duration::from_secs(3600));
        b.set_interactable(on);
        b
    }

    /// The A images of the player slot rows now in the table: (index, image).
    fn player_rows(b: &ScriptBridge) -> Vec<(i16, Vec<u8>)> {
        (5..21)
            .filter_map(|index| {
                let r = b.rows().get(&RowKey { group: GROUP, kind: 0xC, index })?;
                r.a.as_ref().map(|(_, i)| (index, i.clone()))
            })
            .collect()
    }

    fn flag(hash: u32, active: bool) -> SidecarMsg {
        SidecarMsg::ActivityFlag { hash, active, player: None }
    }

    /// Every member's game waits on its loading screen for a bundle that names it (lab two21).
    #[test]
    fn each_member_has_a_player_bundle_with_the_mission_flags() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        b.apply(flag(TEST_FLAG, true), t);
        b.on_client_message(&join(8), 165, HOST, t);
        b.on_client_message(&join(8), 165, HOST, t);
        let rows = player_rows(&b);
        assert_eq!(rows.iter().map(|(i, _)| *i).collect::<Vec<_>>(), [5, 6], "one each, however often one joins");
        for ((_, image), n) in rows.iter().zip([7u8, 8]) {
            assert_eq!(image[0x40..0x48], [n; 8], "its own key");
            assert!(bundle_armed(image));
            assert_eq!((u32_at(image, 0x4C), u32_at(image, 0x50)), (1, TEST_FLAG));
        }
    }

    /// The game keeps its player from spawning while the record's team is not the one it gave the
    /// player: Winter's Run, The Shadow Thief and The Undying Mind stayed black.
    #[test]
    fn the_players_record_takes_the_team_its_client_reports() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        let teams = |b: &ScriptBridge| player_rows(b).iter().map(|(_, i)| crate::row_encoders::bundle_team(i).unwrap()).collect::<Vec<_>>();
        let report = |team: i32| {
            let mut image = crate::row_encoders::player_bundle_image([0; 8], true);
            set_bundle_team(&mut image, team);
            vec![PlayerRowSense { group: GROUP, index: 5, image }]
        };
        let before = player_rows(&b);
        b.player_team_sensed(&report(-1));
        assert_eq!(player_rows(&b), before, "a story: no team on either side");
        b.player_team_sensed(&report(0));
        assert_eq!(teams(&b), [0]);
        b.on_client_message(&join(8), 165, HOST, t);
        assert_eq!(teams(&b), [0, 0], "a later member's record starts with it");
        let now = player_rows(&b);
        let short = vec![PlayerRowSense { group: GROUP, index: 5, image: vec![1; 8] }];
        let other_group = vec![PlayerRowSense { group: 1, ..report(3)[0].clone() }];
        for rows in [short, other_group, report(0)] {
            b.player_team_sensed(&rows);
        }
        assert_eq!(player_rows(&b), now);
    }

    #[test]
    fn a_waiting_ghost_is_noted_and_kills_nobody() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        b.on_client_message(&join(7), 165, HOST, Instant::now());
        let mut image = crate::row_encoders::player_bundle_image([0; 8], true);
        for (waits, noted) in [(0, 0), (1, 1), (1, 1), (0, 0)] {
            image[0x0A] = waits;
            b.player_team_sensed(&[PlayerRowSense { group: GROUP, index: 5, image: image.clone() }]);
            assert_eq!((b.run.as_ref().unwrap().ghosts_wait.len(), b.wipe_dead, b.wipe), (noted, 0, None));
        }
    }

    /// Alone a dead player may come back at once; from two players on the client holds it for its teammates.
    #[test]
    fn every_player_row_says_how_many_players_the_fireteam_has() {
        const HOST: u64 = 0xD1A0_0000_0000_0051; // its own: the links are shared by every test of the process
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        let t = Instant::now();
        let party = |b: &ScriptBridge| player_rows(b).iter().map(|(_, i)| i[crate::row_encoders::PLAYER_PARTY]).collect::<Vec<_>>();
        let inbox = PublicInboxRef::default();
        public_row_links().register(HOST, &inbox);
        let told = || inbox.lock().unwrap().party.take();
        b.on_client_message(&join(7), 165, HOST, t);
        assert_eq!((party(&b), told()), (vec![0], Some(1)));
        b.on_client_message(&join(8), 165, HOST, t);
        assert_eq!((party(&b), told()), (vec![2, 2], Some(2)));
        b.on_client_message(&join(8), 165, HOST, t);
        assert_eq!((party(&b), told()), (vec![2, 2], None), "the same player again");
        let ClientMessage::JoinRequest { struct_image } = join(8) else { panic!() };
        use d1_oracle::activity_host::replicate_membership::{IDENTITY_SIZE, JOIN_REQUEST_IDENTITY};
        let id = struct_image[JOIN_REQUEST_IDENTITY..JOIN_REQUEST_IDENTITY + IDENTITY_SIZE].to_vec();
        b.player_left(player_key_bytes(&CharacterRef { identity: id }).unwrap(), t);
        assert_eq!((party(&b), told()), (vec![1, 1], Some(1)), "alone again");
        let late = PublicInboxRef::default();
        public_row_links().register(HOST, &late);
        assert_eq!(late.lock().unwrap().party, Some(1), "an instance made later is told too");
        // A new run while no public instance is alive: one made afterwards still hears the size.
        b.on_client_message(&join(8), 165, HOST, t);
        drop((inbox, late));
        b.on_client_message(&join(7), 166, HOST, t);
        b.on_client_message(&join(8), 166, HOST, t);
        let new = PublicInboxRef::default();
        public_row_links().register(HOST, &new);
        assert_eq!(new.lock().unwrap().party, Some(2), "a new run keeps it");
    }

    #[test]
    fn an_activity_flag_is_set_and_cleared_in_every_player_row() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(7), 165, HOST, t);
        // The bridge serves one image per slot here: the joiner's, and the others' as the test gives them.
        for index in 6..21 {
            let key = RowKey { group: GROUP, kind: 0xC, index };
            let mut row = b.rows().get(&key).cloned().expect("listed");
            row.a = Some((crate::row_encoders::TAG_PLAYER_BUNDLE, crate::row_encoders::player_bundle_image([index as u8; 8], true)));
            b.rows.set(key, row);
        }
        run_for(&mut b, &mut t, 2.0, &mut wire);
        assert_eq!(player_rows(&b).len(), 16, "all 16 slot rows hold an image");
        let list = |b: &ScriptBridge| player_rows(b).into_iter().map(|(_, i)| (u32_at(&i, 0x4C), u32_at(&i, 0x50))).collect::<Vec<_>>();
        assert!(list(&b).iter().all(|l| *l == (0, 0)));

        b.apply(flag(TEST_FLAG, true), t);
        assert!(list(&b).iter().all(|l| *l == (1, TEST_FLAG)), "set: count 1 with the hash at +0x50, in every row");
        // A delta carries it: one frame holds the 16 rows.
        let before = shared.lock().unwrap().frames.len();
        run_for(&mut b, &mut t, 1.0, &mut wire);
        let sent: Vec<usize> = shared.lock().unwrap().frames[before..]
            .iter()
            .map(|p| p.entries.iter().filter(|(k, r)| k.kind == 0xC && r.a.as_ref().is_some_and(|(_, i)| u32_at(i, 0x4C) == 1)).count())
            .collect();
        assert_eq!(sent.iter().sum::<usize>(), 16, "sent as a delta, once per row: {sent:?}");
        // The same flag again changes nothing; a second flag appends.
        b.apply(flag(TEST_FLAG, true), t);
        assert!(list(&b).iter().all(|l| l.0 == 1));
        b.apply(flag(7, true), t);
        assert!(player_rows(&b).iter().all(|(_, i)| (u32_at(i, 0x4C), u32_at(i, 0x54)) == (2, 7)));
        b.apply(flag(TEST_FLAG, false), t);
        assert!(player_rows(&b).iter().all(|(_, i)| (u32_at(i, 0x4C), u32_at(i, 0x50), u32_at(i, 0x54)) == (1, 7, 0)), "removed and compacted");
        b.apply(flag(7, false), t);
        assert!(list(&b).iter().all(|l| *l == (0, 0)), "cleared: count 0");
        // Nothing but the list changed.
        let want = crate::row_encoders::player_bundle_image([6; 8], true);
        assert_eq!(player_rows(&b)[1].1, want);
    }

    /// The flags in the bundle of slot `slot`.
    fn flags_in(b: &ScriptBridge, slot: i16) -> Vec<u32> {
        let rows = player_rows(b);
        let Some((_, image)) = rows.iter().find(|(i, _)| *i == 5 + slot) else { return vec![u32::MAX] };
        (0..u32_at(image, 0x4C) as usize).map(|i| u32_at(image, 0x50 + 4 * i)).collect()
    }

    #[test]
    fn a_players_own_flag_is_in_his_bundle_alone() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        b.on_client_message(&join(8), 165, HOST, t);
        let own = |active, key: &str| SidecarMsg::ActivityFlag { hash: 7, active, player: Some(key.into()) };
        b.apply(flag(TEST_FLAG, true), t);
        b.apply(own(true, "0808080808080808"), t);
        assert_eq!((flags_in(&b, 0), flags_in(&b, 1)), (vec![TEST_FLAG], vec![TEST_FLAG, 7]));
        // Everybody's flag of the same name is there once, and his own stays when everybody's goes.
        b.apply(flag(7, true), t);
        assert_eq!((flags_in(&b, 0), flags_in(&b, 1)), (vec![TEST_FLAG, 7], vec![TEST_FLAG, 7]));
        b.apply(flag(7, false), t);
        b.apply(flag(TEST_FLAG, false), t);
        assert_eq!((flags_in(&b, 0), flags_in(&b, 1)), (vec![], vec![7]));
        b.apply(own(false, "0808080808080808"), t);
        assert_eq!((flags_in(&b, 0), flags_in(&b, 1)), (vec![], vec![]));
    }

    #[test]
    fn a_guest_has_a_bundle_at_the_far_end_and_flags_of_his_own() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        let id = 0xCB0B_0000_0000_0003u64.to_be_bytes();
        b.guest_joins(id);
        b.guest_joins(id);
        b.on_client_message(&join(8), 165, HOST, t);
        let rows = player_rows(&b);
        assert_eq!(rows.iter().map(|(i, _)| *i).collect::<Vec<_>>(), [5, 6, 20], "the members first, the guest last, once");
        // As a member's is held: the value of the key in his client's table (0xCB0B000000000003 there), the highest byte first.
        assert_eq!(rows[2].1[0x40..0x48], [0xCB, 0x0B, 0, 0, 0, 0, 0, 3]);
        assert_eq!(rows[0].1[0x40..0x48], crate::row_encoders::player_key_of_identity(&[7; 0x28]).unwrap());
        b.apply(SidecarMsg::ActivityFlag { hash: 7, active: true, player: Some("0300000000000bcb".into()) }, t);
        assert_eq!((flags_in(&b, 0), flags_in(&b, 1), flags_in(&b, 15)), (vec![], vec![], vec![7]));
        assert_eq!(b.present().count(), 2, "he counts for nothing else");
    }

    /// A fireteam bot (`InstanceGroup::compose`) is no member: its death counts for no wipe and no score.
    #[test]
    fn a_fireteam_bots_death_is_not_a_players() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.set_scoreboard(true);
        rig.b.set_reporter(Some([7; 8]));
        let t = rig.t;
        let died = |key: [u8; 8]| {
            let image = crate::state::incident_image(known::PLAYER_DIED.index, &body_naming(key, 937, 168));
            ClientMessage::Other { user_defined_type: 18, struct_image: image }
        };
        let deaths = |b: &ScriptBridge| b.run.as_ref().expect("run").score.values().map(|s| s.deaths).sum::<u32>();
        for n in 0..5 {
            rig.b.on_client_message(&died(d1_mp::identity::bot_ids(n)[2].to_be_bytes()), 165, HOST, t);
        }
        // A lab bot nobody asked a bundle for (in a strike) too.
        rig.b.on_client_message(&died(0xCB0B_0000_0000_0001u64.to_be_bytes()), 165, HOST, t);
        assert_eq!((rig.b.wipe_dead, rig.b.wipe, deaths(&rig.b)), (0, None, 0));
        // Nor are its Orbs and medals the player's, who has their own.
        Arc::get_mut(&mut rig.b.config).expect("one owner").incidents = crate::incident_catalog::IncidentCatalog::built_in().unwrap();
        let orb = (0..4000u32).find(|i| rig.b.config.incidents.name_hash(*i) == Some(crate::incident_catalog::fnv1("player_created_orb"))).expect("the catalogue has it");
        let orbs = |b: &ScriptBridge| b.run.as_ref().expect("run").score.values().map(|s| s.orbs_created).sum::<u32>();
        for (key, made) in [(0xCB0B_0000_0000_0001u64.to_be_bytes(), 0), ([7; 8], 1)] {
            let image = crate::state::incident_image(orb, &body_naming(key, 99, 38));
            rig.b.on_client_message(&ClientMessage::Other { user_defined_type: 18, struct_image: image }, 165, HOST, t);
            assert_eq!(orbs(&rig.b), made);
        }
        // All the Orbs of one blow (two testers, 2 January 2027), once, also where a second connection brings the report again.
        shared.lock().unwrap().medals.clear();
        for (serial, made) in [(1, 6), (1, 6), (2, 11)] {
            let mut body = body_naming([7; 8], 99, 42);
            (body[0], body[41]) = (serial, 5 << 2);
            let image = crate::state::incident_image(orb, &body);
            rig.b.on_client_message(&ClientMessage::Other { user_defined_type: 18, struct_image: image }, 165, HOST, t);
            assert_eq!(orbs(&rig.b), made);
        }
        assert_eq!(shared.lock().unwrap().medals, ["orb:5", "orb:5"]);
        rig.b.on_client_message(&died([7; 8]), 165, HOST, t);
        assert_eq!(deaths(&rig.b), 1);
        assert!(rig.b.wipe.is_some(), "the only person is dead");
    }

    #[test]
    fn a_filter_names_a_player_by_the_row_of_his_bundle() {
        use crate::row_encoders as re;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        b.encoders.set_hop_ons(true);
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        b.on_client_message(&join(8), 165, HOST, t);
        b.guest_joins(0xCB0B_0000_0000_0003u64.to_be_bytes());
        let rows = b.bundles_by_label();
        let row = |label: &str| rows.get(label).map(|r| (r.kind, r.index));
        assert_eq!((row("0707070707070707"), row("0808080808080808")), (Some((re::KIND_PLAYER_BUNDLE, 5)), Some((re::KIND_PLAYER_BUNDLE, 6))));
        assert_eq!((row("0300000000000bcb"), row("0909090909090909")), (Some((re::KIND_PLAYER_BUNDLE, 20)), None));
    }

    #[test]
    fn the_scripts_announce_an_incident_with_the_head_alone() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        while b.take_incident().is_some() {}
        let say = |name_hash| SidecarMsg::Announce { name_hash, player: None };
        b.apply(say(0x1000_0000 + 1674), t);
        b.apply(say(0x0BAD_0BAD), t);
        b.apply(say(0xBD1F_B418), t);
        let image = b.take_incident().expect("one of the catalogue");
        assert_eq!((u32_at(&image, 0), u32_at(&image, 4), u32_at(&image, 0xD4)), (1, 1674, 13));
        // byte for byte as before the patrols: counter, 0x60, the host's key
        let counter = u32::from_be_bytes(image[0xD8..0xDC].try_into().unwrap());
        let as_before = [&counter.to_be_bytes()[..], &[0x60], &HOST.to_be_bytes()].concat();
        assert_eq!(image[0xD8..0xD8 + 13], as_before[..]);
        assert!(b.take_incident().is_none(), "neither a name the build does not have nor an incident with a body of its own (2899)");
        // a patrol's run with its beacons' missions says who speaks, where the client reads it
        Arc::get_mut(&mut b.config).expect("one owner").patrols = Some(Patrols::default());
        b.apply(say(0x1000_0000 + 1674), t);
        assert_eq!(b.take_incident().expect("a mission").get(0xD8..0xD8 + 13), Some(&incident_head(counter + 1, HOST.to_be_bytes())[..]), "not a patrol world");
        b.run.as_mut().expect("running").activity.activity = "patrol_deltas_com01".into();
        b.apply(say(0x1000_0000 + 1674), t);
        let image = b.take_incident().expect("a patrol");
        assert_eq!(image[0xD8..0xD8 + 13], host_incident_head(counter + 2, HOST)[..]);
        assert_eq!(crate::state::incident_sender(&image), Some(HOST.to_be_bytes()));
    }

    /// "Somebody picked up a Relic", said by the host: his own last record, or for somebody no client has reported about
    /// another's under his key; and nothing where neither is there or the incident is about no player.
    #[test]
    fn the_scripts_announce_an_incident_about_a_player() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        let t = Instant::now();
        let head = "index\tname_hash\tname\tpayload_selector\taux\n0\t0x00000009\t\t0\t65535\n1\t0x00000003\t\t3\t65535\n";
        Arc::get_mut(&mut b.config).expect("one owner").incidents = crate::incident_catalog::IncidentCatalog::parse(head).unwrap();
        b.on_client_message(&join(9), 165, HOST, t);
        b.guest_joins([4; 8]);
        let say = |name_hash, who: &str| SidecarMsg::Announce { name_hash, player: Some(who.into()) };
        b.apply(say(3, "0909090909090909"), t);
        assert!(b.take_incident().is_none(), "nobody's record is known yet");
        // What a client reported of him: 99 bits of head, then the record; here every bit of it after the key is set.
        let record: crate::state::PlayerRecord = std::array::from_fn(|i| match i { 0..8 => 9, 25 => 0xF0, _ => 0xFF });
        let body = crate::state::player_incident_body(&incident_head(1, [0; 8]), &record, [9; 8]);
        let image = crate::state::incident_image(1, &body);
        assert_eq!((body.len(), crate::state::incident_player_record(&image)), (38, Some(record)));
        b.player_records.insert([9; 8], record);
        for (label, key) in [("0909090909090909", [9u8; 8]), ("0404040404040404", [4; 8])] {
            b.apply(say(3, label), t);
            let said = b.take_incident().expect(label);
            assert_eq!((u32_at(&said, 4), u32_at(&said, 0xD4)), (1, 38));
            assert_eq!(crate::state::incident_player(&said), Some(key));
            assert_eq!(crate::state::incident_player_record(&said).unwrap()[8..], record[8..]);
        }
        b.apply(say(9, "0909090909090909"), t);
        b.apply(say(3, "0808080808080808"), t);
        assert!(b.take_incident().is_none(), "an incident about nobody, and somebody nobody knows");
    }

    /// A report's body of `len` bytes with a player's key at `bit`.
    fn body_naming(key: [u8; 8], bit: usize, len: usize) -> Vec<u8> {
        let mut body = vec![0u8; len];
        for i in (0..64).filter(|i| key[i / 8] >> (7 - i % 8) & 1 == 1) {
            body[(bit + i) / 8] |= 0x80 >> ((bit + i) % 8);
        }
        body
    }

    /// In a fireteam a death is his whom the report names, a guest's too; does it name nobody, his who sent it.
    #[test]
    fn a_death_and_a_return_are_those_of_the_player_the_report_names() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        let t = Instant::now();
        b.on_client_message(&join(9), 165, HOST, t);
        b.on_client_message(&join(7), 165, HOST, t);
        b.guest_joins([4; 8]);
        let died = known::PLAYER_DIED.index;
        let told = |b: &ScriptBridge, id: u32, body: &[u8]| match b.translate_incident(id, &crate::state::incident_image(id, body)) {
            Some(HostMsg::PlayerDied { key }) => format!("died {key}"),
            Some(HostMsg::PlayerSpawned { key }) => format!("stands {key}"),
            Some(HostMsg::Incident { key: Some(key), .. }) => format!("about {key}"),
            _ => "?".into(),
        };
        // Where the sidecar takes no death back, a party in which each died once must not be all dead: it stays the first member's.
        assert_eq!(told(&b, died, &body_naming([7; 8], 937, 168)), "died 0909090909090909");
        for guest in [[4; 8], d1_mp::identity::bot_ids(0)[2].to_be_bytes()] {
            assert_eq!(told(&b, died, &body_naming(guest, 937, 168)), "?", "and a bot's is nobody's, or a lone player's party would be all dead");
            assert_eq!(told(&b, known::PLAYER_SPAWNED.index, &body_naming(guest, 102, 76)), "?");
        }
        b.encoders.set_hop_ons(true);
        assert_eq!(told(&b, INCIDENT_PLAYER_RESURRECTED, &body_naming([7; 8], 102, 76)), "about 0707070707070707", "helped up by a teammate");
        for (key, label) in [([9u8; 8], "0909090909090909"), ([7; 8], "0707070707070707"), ([4; 8], "0404040404040404")] {
            assert_eq!(told(&b, died, &body_naming(key, 937, 168)), format!("died {label}"));
            assert_eq!(told(&b, known::PLAYER_SPAWNED.index, &body_naming(key, 102, 76)), format!("stands {label}"));
        }
        assert_eq!(told(&b, died, &[0; 168]), "died 0909090909090909", "nobody named, nobody known to have sent it: the first member");
        b.set_reporter(Some([7; 8]));
        assert_eq!(told(&b, died, &[0; 168]), "died 0707070707070707", "nobody named: the sender");
        assert_eq!(told(&b, died, &body_naming([5; 8], 937, 168)), "died 0707070707070707", "somebody the host does not know");
        assert_eq!(told(&b, died, &body_naming([9; 8], 937, 168)[..125]), "died 0707070707070707", "too short to name anybody");
    }

    #[test]
    fn a_report_about_a_player_names_him_to_the_scripts() {
        let body = body_naming([9; 8], 99, 38);
        let image = crate::state::incident_image(1957, &body);
        assert_eq!(crate::state::incident_player(&image), Some([9; 8]));
        assert_eq!(crate::state::incident_player(&crate::state::incident_image(1957, &body[..37])), None, "too short for a player");
        assert_eq!(crate::state::interaction_place(&image), None);
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        b.on_client_message(&join(9), 165, HOST, Instant::now());
        assert_eq!(b.label_of([9; 8]).as_deref(), Some("0909090909090909"));
        assert_eq!(b.label_of([4; 8]), None, "somebody the host does not know");
    }

    #[test]
    fn the_flag_knob_off_leaves_the_player_rows_alone() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, false);
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        let before = player_rows(&b);
        b.apply(flag(TEST_FLAG, true), t);
        assert_eq!(player_rows(&b), before, "off: the warning only, no change");
        assert!(b.run.as_ref().is_some_and(|r| r.activity_flags.is_empty()));
    }

    fn placement_change() -> ItemChange {
        ItemChange {
            item: ItemRef { bundle: PLACED, type_id: 4, type_index: 52 },
            kind: "object".into(),
            state: serde_json::json!({"incarnation": 1, "present": true, "interactable": {
                "enabled": false,
                "filter": {"bundle": PLACED, "typeId": 33, "typeIndex": 71},
                "used": {"stamp": 0, "value": false}}}),
            initial: false,
            wire: None,
        }
    }

    fn filter_change() -> ItemChange {
        ItemChange {
            item: ItemRef { bundle: PLACED, type_id: 33, type_index: 71 },
            kind: "objectFilter".into(),
            state: serde_json::json!({"predicates": [{"kind": "playersWithActivityFlag", "flagNameHash": TEST_FLAG}]}),
            initial: false,
            wire: None,
        }
    }

    #[test]
    fn a_placement_and_its_filter_reach_the_table_with_the_knob_and_not_without() {
        for on in [true, false] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = interactable_bridge(&shared, on);
            let t = Instant::now();
            b.on_client_message(&join(7), 165, HOST, t);
            // The sidecar's order: the object created, then the filter filled, then enabled for it.
            let mut created = placement_change();
            created.state = serde_json::json!({"incarnation": 1, "present": true});
            b.apply(SidecarMsg::Rows { changes: vec![created, filter_change(), placement_change()] }, t);
            let group = b.run.as_ref().expect("run").activity.group_of(PLACED);
            let object = b.rows().get(&RowKey { group, kind: 4, index: 52 }).and_then(|r| r.a.clone());
            let filter = b.rows().get(&RowKey { group, kind: 33, index: 71 }).and_then(|r| r.a.clone());
            if on {
                let (tag, image) = object.expect("the object has an image");
                assert_eq!(tag, crate::row_encoders::TAG_OBJECT);
                assert_eq!((u32_at(&image, 0x20), u32_at(&image, 0x30), image[0x40] as i8), (2, 0x8080_2140, 1), "the later push kept the command: never count 0");
                assert_eq!((u32_at(&image, 0x44), image[0x48], image[0x4A]), (group, 0x21, 71));
                let (tag, image) = filter.expect("the filter has an image");
                assert_eq!((tag, u32_at(&image, 0), u32_at(&image, 0x10), u32_at(&image, 0x24)), (crate::row_encoders::TAG_OBJECT_FILTER, 1, 0x8080_0952, TEST_FLAG));
            } else {
                let (_, image) = object.expect("the object is still created");
                assert_eq!(u32_at(&image, 0x20), 0, "off: no command, as before");
                assert!(filter.is_none(), "off: the filter row keeps its served (empty) value");
            }
        }
    }

    #[test]
    fn a_phase_with_hard_wipe_sends_the_row_enabled_and_a_later_disarm_clears_it() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        let row_change = |enabled: bool| change("hardWipeGlobals", 1, 34, serde_json::json!({"enabled": enabled}));
        let held = |b: &ScriptBridge| {
            let group = b.run.as_ref().expect("run").activity.group_of(CINE);
            b.rows().get(&RowKey { group, kind: 34, index: 1 }).and_then(|r| r.a.clone())
        };
        b.apply(SidecarMsg::Rows { changes: vec![row_change(true)] }, t);
        b.apply(SidecarMsg::HardWipeArmed { armed: true }, t);
        let (tag, image) = held(&b).expect("the row is sent");
        assert_eq!((tag, image.len(), image[0], image[1], image[2]), (crate::row_encoders::TAG_HARD_WIPE, 32, 1, 0, 0));
        b.apply(SidecarMsg::Rows { changes: vec![row_change(false)] }, t);
        b.apply(SidecarMsg::HardWipeArmed { armed: false }, t);
        let (_, image) = held(&b).expect("the row stays");
        assert_eq!(image[0], 0, "disarmed");
        assert_eq!(f32::from_le_bytes(image[28..32].try_into().unwrap()), 1.0);
    }

    #[test]
    fn the_status_file_follows_the_scripts_with_the_knob_and_is_absent_without() {
        let dir = std::env::temp_dir().join(format!("d1-bridge-status-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("status.json");
        for on in [true, false] {
            let _ = std::fs::remove_file(&path); // each pass starts without the other pass's file
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge(&shared, false);
            b.set_status_file(on.then(|| path.clone()));
            let t = Instant::now();
            b.on_client_message(&join(7), 165, HOST, t);
            b.apply(phase(2, "hangar"), t);
            b.apply(SidecarMsg::Rows { changes: vec![lifetime(3)] }, t);
            let objective = change(
                "playerObjective",
                9,
                crate::row_encoders::KIND_PLAYER_OBJECTIVE,
                serde_json::json!({"state": 2, "navPoints": [{"ref": {"bundle": CINE, "typeId": 0x2C, "typeIndex": 52}}]}),
            );
            b.apply(SidecarMsg::Rows { changes: vec![objective] }, t);
            let _ = b.sensor_due(t);
            if !on {
                assert!(!path.exists(), "knob off: no file");
                continue;
            }
            let v: Value = serde_json::from_str(&std::fs::read_to_string(&path).unwrap()).unwrap();
            assert_eq!(v["schema"], 1);
            assert_eq!(v["activity"], serde_json::json!({"index": 165, "script": "cine_reveal"}));
            assert_eq!(v["phase"], serde_json::json!({"index": 2, "name": "hangar"}));
            assert_eq!(v["lifetime"], serde_json::json!(lifetime_wire_state(3, EndKind::Cinematic)));
            let row = format!("0x{CINE:08X}/0x{:X}/9", crate::row_encoders::KIND_PLAYER_OBJECTIVE);
            assert_eq!(
                v["objectives"],
                serde_json::json!([{"row": row, "stage": "active", "nav": format!("0x{CINE:08X}/0x2C/52")}])
            );
            assert!(!dir.join("status.json.tmp").exists());
        }
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn a_fake_sidecar_drives_a_whole_synthetic_activity() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        let mut wire = Vec::new();
        assert!(b.sensor_due(t).is_none(), "nothing before a join");
        b.on_client_message(&join(7), 99, HOST, t);
        assert!(!b.scripted(), "an activity the table does not name stays unscripted");
        b.on_client_message(&join(7), 165, HOST, t);
        assert!(b.scripted());

        // The join: the full list (every row, init, authority) goes out first; then start.
        run_for(&mut b, &mut t, 0.25, &mut wire);
        {
            let s = shared.lock().unwrap();
            let full = &s.frames[0];
            assert!(full.full && full.init && full.authority.is_some());
            assert_eq!(full.entries.len(), 4, "three listed rows and the lifetime");
            assert_eq!(lifetime_of(full), Some(0), "the list's @phase until the scripts set one");
            assert!(matches!(&s.sent[0], HostMsg::Hello { activity, tick_hz: 10, seed: Some(1..), .. } if activity == "cine_reveal"));
        }
        run_for(&mut b, &mut t, 0.5, &mut wire);
        {
            let s = shared.lock().unwrap();
            let start = s.sent.iter().position(|m| matches!(m, HostMsg::Start)).expect("start after loaded and the full list");
            // F44: the start slice set's bundles go out between the players and the start.
            let before = if matches!(s.sent[start - 1], HostMsg::ActiveBundles { .. }) { start - 2 } else { start - 1 };
            assert!(matches!(s.sent[before], HostMsg::Players { ref players } if players.len() == 1));
            let pregame = s.frames.last().unwrap();
            assert!(!pregame.full && !pregame.init, "a delta");
            assert_eq!(lifetime_of(pregame), Some(1), "pregame -> 1");
            assert_eq!(pregame.entries.len(), 3, "the lifetime and the two cinematics it set");
        }
        assert_eq!(b.take_region_request(), Some(25), "phase 0 runs in region 25 (the table's), the client is not there yet");
        b.on_client_message(&slice(25), 165, HOST, t);

        // Ticks follow the 10 Hz stamp: at stamp 20 the first cinematic plays at the hold.
        run_for(&mut b, &mut t, 3.0, &mut wire);
        {
            let s = shared.lock().unwrap();
            let ticks: Vec<u64> = s.sent.iter().filter_map(|m| match m { HostMsg::Tick { now } => Some(*now), _ => None }).collect();
            assert!(ticks.windows(2).all(|w| w[1] == w[0] + 1), "one tick per stamp step, none skipped: {ticks:?}");
            assert!(*ticks.last().unwrap() >= 30);
            let play = s.frames.iter().find(|p| lifetime_of(p) == Some(4)).expect("the cinematic hold");
            let (start, counter, on) = cinematic_of(play, 0).expect("cinematic 0 in the same delta");
            assert_eq!((counter, on), (2, 1), "a new counter, playing");
            assert!(start >= 19, "start = the stamp - 1 ({start})");
        }

        // Idle: heartbeats every 3 s.
        let before = b.rows().heartbeats;
        run_for(&mut b, &mut t, 6.5, &mut wire);
        assert!(b.rows().heartbeats >= before + 2);
        assert!(wire.iter().any(|f| f.len() == 6), "heartbeats are the 6-byte live idle frame");

        // The client reports the first cinematic finished, naming its row; phase 1 is region 26.
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(b.take_region_request(), Some(26), "phase 1 wants region 26");
        b.on_client_message(&slice(26), 165, HOST, t);
        run_for(&mut b, &mut t, 4.5, &mut wire);
        let envelope = b.take_incident().expect("the completion envelope");
        assert_eq!(b.take_incident(), None);
        let u32_at_e = |at: usize| u32::from_le_bytes(envelope[at..at + 4].try_into().unwrap());
        assert_eq!(envelope.len(), crate::completion::ENVELOPE_SIZE);
        assert_eq!([u32_at_e(0), u32_at_e(4), u32_at_e(8), u32_at_e(12), u32_at_e(16)], [4, 965, 2937, 2009, 614], "cinematic-only: no 3235");
        assert_eq!(u32_at_e(0xD4), 91, "one 725-bit body");
        {
            let s = shared.lock().unwrap();
            let (tag, body) = &s.bodies[0];
            assert_eq!(*tag, 0x8080_0595);
            assert_eq!(u32_at(body, 0x44), 0x0BBD_0E26, "the activity hash from the table");
            assert_eq!(u32_at(body, 0x4c), 0x4D78_882E);
            assert_eq!(&body[0x10..0x18], HOST.to_le_bytes(), "this host");
            assert_eq!(&body[0x18..0x20], [7; 8], "the joined player");
            assert_eq!(&body[0x68..0x70], [0xFF; 8], "cinematic-only counters -1, -1");
        }
        {
            let s = shared.lock().unwrap();
            let phase1 = s.frames.iter().rev().find(|p| lifetime_of(p).is_some()).unwrap();
            let image = &phase1.entries.iter().find(|(k, _)| k.kind == 0x10).unwrap().1.a.as_ref().unwrap().1;
            assert_eq!(u32_at(image, 4), 1, "mission phase index 1 (D1_AH_SCRIPTS_MISSION_PHASE)");
            assert_eq!(u32_at(image, 8), crate::incident_catalog::fnv1("cine_107_twr_phase"));
            assert_eq!(u32_at(image, 0xC), 3, "bubble 26 >> 3");
            let last = s.frames.last().unwrap();
            assert_eq!(cinematic_of(last, 1).map(|c| (c.1, c.2)), Some((2, 1)), "cinematic 1 plays");
        }

        // The second finish names no row: the one cinematic playing is it.
        b.on_client_message(&incident(891, None), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        let s = shared.lock().unwrap();
        assert!(s.sent.iter().any(|m| matches!(m, HostMsg::CinematicFinished { type_index: 1, .. })));
        let mut seq: Vec<i8> = s.frames.iter().filter_map(lifetime_of).collect();
        seq.dedup();
        assert_eq!(seq, [0, 1, 4, 6, 8], "cinematic-only: 0 -> 1 -> 4 -> 6 -> 8, results and ended in frames of their own");
        // ... in one tick: the 8 frame carries the 6 frame's stamp.
        let coded: Vec<&Vec<u8>> = wire.iter().filter(|f| f.len() == 11).collect();
        assert_eq!(coded.len(), s.frames.len(), "every encoded frame was sent, in order");
        let stamp = |f: &[u8]| ((u64::from_be_bytes([0, 0, 0, f[1], f[2], f[3], f[4], f[5]]) >> 7) & 0xFFFF_FFFF) as u32;
        let at = |v: i8| s.frames.iter().rposition(|p| lifetime_of(p) == Some(v)).unwrap();
        assert_eq!(stamp(coded[at(6)]), stamp(coded[at(8)]));
        assert_eq!(s.rewards.len(), 1, "rewards once, for the one character");
        assert_eq!((s.rewards[0].0.identity[0], s.rewards[0].1, s.rewards[0].2), (7, 0x0BBD_0E26, ActivityOutcome::Completed));
        // ... at the results: the 6 had been planned, the 8 not yet.
        let granted_at = s.rewarded_after_frames[0];
        assert!(s.frames[..granted_at].iter().all(|p| lifetime_of(p) != Some(8)), "granted before the end");
        assert_eq!(s.frames[..granted_at].iter().filter_map(lifetime_of).next_back(), Some(4), "granted as 6 was set, before its frame");
        let ticks = s.sent.iter().filter(|m| matches!(m, HostMsg::Tick { .. })).count();
        drop(s);
        run_for(&mut b, &mut t, 3.0, &mut wire);
        let after = shared.lock().unwrap().sent.iter().filter(|m| matches!(m, HostMsg::Tick { .. })).count();
        assert_eq!(after, ticks, "no ticks after the end");
        // Every frame the bridge returned is stamped (the 10 Hz clock, nondecreasing).
        let stamps: Vec<u32> = wire.iter().map(|f| ((u64::from_be_bytes([0, 0, 0, f[1], f[2], f[3], f[4], f[5]]) >> 7) & 0xFFFF_FFFF) as u32).collect();
        assert!(stamps.windows(2).all(|w| w[0] <= w[1]), "{stamps:?}");
    }

    // ── the reveal as the full-game profile serves it (runs fg2 and fg3b, 6 November) ──

    fn fixtures() -> std::path::PathBuf {
        std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578")
    }

    /// The launch parameters as lab-base.env builds them: `D1_AH_SENSOR_PHASE=3` (the knob that
    /// arms the sensor path; its value is not the reveal's first lifetime).
    fn lab_base() -> d1_oracle::sensor::SensorPhaseUpdate {
        d1_oracle::sensor::SensorPhaseUpdate { phase: 3, name_hash: 0xC2DA_CAF7, ..base() }
    }

    /// Activity 165 from the profile's own tables: stream K's `@generated start=25` row, the
    /// generated worlds and slice states, and lab-base's hand world table (`world-table-cine-live.txt`,
    /// the live list run fg3b served).
    fn profile_reveal(with_world_table: bool) -> ScriptedActivity {
        let f = fixtures();
        let mut worlds = crate::generated::GeneratedWorlds::load(&f.join("worlds")).expect("the generated worlds");
        worlds.load_slice_states(&std::fs::read_to_string(f.join("scripts/slice-states.tsv")).unwrap()).unwrap();
        let table = std::fs::read_to_string(f.join("scripts/activities.txt")).unwrap();
        let line = table.lines().find(|l| l.starts_with("165 ")).expect("the table's 165 row");
        let a = ScriptedActivity::parse_with(line, &lab_base(), &|_| Err("no file".into()), Some(&worlds)).unwrap();
        let mut activities = HashMap::from([(165, a)]);
        if with_world_table {
            let mission = f.join("mission");
            let world_table = std::fs::read_to_string(mission.join("world-table-cine-live.txt")).unwrap();
            let read = |p: &str| std::fs::read_to_string(mission.join(p)).map_err(|e| e.to_string());
            let lines = apply_world_table(&mut activities, &world_table, &lab_base(), &read);
            assert_eq!(lines.len(), 1, "one row of the table names a scripted activity: {lines:?}");
            assert!(lines[0].starts_with("⭐"), "{}", lines[0]);
            // The profile's D1_AH_SCRIPTS_SLICE_LISTS: the step schedule that plays.
            let steps = std::fs::read_to_string(mission.join("cine-reveal-steps.txt")).unwrap();
            let lines = apply_slice_lists(&mut activities, &steps, &lab_base(), &read);
            assert_eq!(lines.len(), 1, "only the move-26 list adds a record: {lines:?}");
            assert!(lines[0].contains("1 served values from cine_reveal-move-26.txt (slice set 26)"), "{}", lines[0]);
        }
        activities.remove(&165).unwrap()
    }

    /// The profile's `@generated` row for `index`, with the committed tables.
    pub(crate) fn profile_activity(index: u16) -> (ScriptedActivity, crate::generated::GeneratedWorlds) {
        let f = fixtures();
        let mut worlds = crate::generated::GeneratedWorlds::load(&f.join("worlds")).expect("the generated worlds");
        worlds.load_slice_states(&std::fs::read_to_string(f.join("scripts/slice-states.tsv")).unwrap()).unwrap();
        let table = std::fs::read_to_string(f.join("scripts/activities.txt")).unwrap();
        let line = table.lines().find(|l| l.starts_with(&format!("{index} "))).expect("the table's row");
        let a = ScriptedActivity::parse_with(line, &lab_base(), &|_| Err("no file".into()), Some(&worlds)).unwrap();
        (a, worlds)
    }

    /// D1_AH_SCRIPTS_PUBLIC_START_LIST (offline): Restoration's join list and relists.
    #[test]
    fn a_public_start_story_mission_serves_the_mission_hosts_list() {
        let (mut a, worlds) = profile_activity(166);
        assert_eq!(a.rows.len() + 1, 351, "knob off: the public start's whole list");
        let n = a.use_public_start_list(&worlds, &lab_base()).unwrap();
        assert_eq!(n, Some(67));
        assert_eq!(a.rows.len(), 66, "the lifetime record is not among the rows");
        assert!(a.rows.iter().all(|(k, _)| ![0xd7f6_8da0, 0xed3c_5b0a, 0xeaaf_16e2].contains(&k.group)));
        // A private slice set's relist: its list and the shared rows (100 with the lifetime).
        assert_eq!(a.slice_list(104).map(|l| l.len() + 1), Some(100));
        // A public slice set: no relist.
        assert_eq!(a.slice_list(48), None);
        assert_eq!(a.slice_list(56), None);
    }

    /// A bridge on Restoration's mission host list (the table's 166 under the test's key 165), joined.
    fn mission_host_bridge() -> (ScriptBridge, Instant) {
        let (mut a, worlds) = profile_activity(166);
        a.use_public_start_list(&worlds, &lab_base()).unwrap();
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_of(&shared, false, false, a);
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        assert_eq!(b.run.as_ref().map(|r| r.list_slice), Some(Some(56)), "the join list is the public start's slot");
        (b, t)
    }

    fn phase_in(region: Option<u32>) -> SidecarMsg {
        SidecarMsg::Phase { index: 1, name: Some("hangar".into()), name_hash: None, slice_hash: None, region }
    }

    #[test]
    fn the_mission_host_relists_the_public_start_once_when_the_client_is_there() {
        let (a, worlds) = profile_activity(166);
        let mut a = a;
        a.use_public_start_list(&worlds, &lab_base()).unwrap();
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_of(&shared, false, false, a);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(7), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        // The client took its join list (udt 6); an unanswered one is the slice-report re-send's case.
        b.client_sensed(t);
        let fulls = |s: &Shared| s.frames.iter().filter(|p| p.full).count();
        let (n0, last_len) = {
            let s = shared.lock().unwrap();
            (fulls(&s), s.frames.iter().rev().find(|p| p.full).unwrap().entries.len())
        };
        assert_eq!(last_len, 67, "the join list");
        // (b) a public slice set that is not the start: nothing.
        b.on_client_message(&slice(48), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(fulls(&shared.lock().unwrap()), n0, "no relist into 48");
        // (a) the client reports the start slice set: its globals and the shared rows, once.
        b.on_client_message(&slice(56), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        {
            let s = shared.lock().unwrap();
            assert_eq!(fulls(&s), n0 + 1, "one full relist");
            let full = s.frames.iter().rev().find(|p| p.full).unwrap();
            assert!(full.init, "an init frame");
            eprintln!("start relist: {} rows", full.entries.len());
            assert_eq!(full.entries.len(), 70, "67 + the start's player-bundle variant rows");
            let keys: Vec<RowKey> = full.entries.iter().map(|(k, _)| *k).collect();
            for (kind, index) in [(0x4, 0), (0x1d, 22), (0x1c, 23)] {
                assert!(keys.contains(&RowKey { group: 0x1200_a031, kind, index }), "{kind:#x}/{index}");
            }
            assert!(keys.iter().all(|k| ![0xd7f6_8da0, 0xed3c_5b0a, 0xeaaf_16e2].contains(&k.group)));
        }
        b.on_client_message(&slice(56), 165, HOST, t);
        b.on_client_message(&slice(48), 165, HOST, t);
        b.on_client_message(&slice(56), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(fulls(&shared.lock().unwrap()), n0 + 1, "a later return to the start does not relist again");
    }

    #[test]
    fn an_empty_name_report_of_the_public_start_still_relists_it_once() {
        for knob in [true, false] {
            let (mut a, worlds) = profile_activity(166);
            if knob {
                a.use_public_start_list(&worlds, &lab_base()).unwrap();
            }
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_of(&shared, false, false, a);
            let (mut t, mut wire) = (Instant::now(), Vec::new());
            b.on_client_message(&join(7), 165, HOST, t);
            run_for(&mut b, &mut t, 0.25, &mut wire);
            // The client took its join list (udt 6); an unanswered one is the slice-report re-send's case.
            b.client_sensed(t);
            let fulls = |s: &Shared| s.frames.iter().filter(|p| p.full).count();
            let n0 = fulls(&shared.lock().unwrap());
            for _ in 0..2 {
                b.on_client_message(&slice_unnamed(56), 165, HOST, t);
                run_for(&mut b, &mut t, 0.5, &mut wire);
            }
            let s = shared.lock().unwrap();
            if knob {
                assert_eq!(fulls(&s), n0 + 1, "one relist for two reports");
                let full = s.frames.iter().rev().find(|p| p.full).unwrap();
                assert!(full.init);
                assert_eq!(full.entries.len(), 70);
            } else {
                assert_eq!(fulls(&s), n0, "knob off: nothing");
            }
            assert_eq!(b.run.as_ref().unwrap().current_slice, None, "the hash guard still keeps the report out of current_slice");
        }
    }

    #[test]
    fn the_mission_host_relists_only_for_a_slice_set_a_phase_names() {
        // (a) a private slice set no phase names: no relist.
        let (mut b, t) = mission_host_bridge();
        b.on_client_message(&slice(64), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(56), "private, not a phase's: no relist");
        // A public slice set: none either.
        b.on_client_message(&slice(48), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(56));
        // (b) the phase names 104 first, then the client moves in: the relist.
        let (mut b, t) = mission_host_bridge();
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(56), "the client is not in 104 yet");
        b.on_client_message(&slice(64), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(56));
        b.on_client_message(&slice(104), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(104));
        assert_eq!(b.run.as_ref().unwrap().activity.slice_list(104).map(|l| l.len() + 1), Some(100));
        // (c) the client moves in first, then the phase resolves to 104: relisted once.
        let (mut b, t) = mission_host_bridge();
        b.on_client_message(&slice(104), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(56), "no phase names 104 yet");
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(104));
        b.on_client_message(&slice(104), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(104), "once");
    }

    /// Runs gh62 and rst28: the client reports 104 with the empty-name hash, so the relist cannot wait
    /// for a named report (`current_slice` stays unset).
    #[test]
    fn the_mission_host_relists_a_phases_slice_set_the_client_reports_unnamed() {
        // (a) the phase names 104, then the client reports it unnamed.
        let (mut b, t) = mission_host_bridge();
        b.apply(phase_in(Some(104)), t);
        b.on_client_message(&slice_unnamed(64), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(56), "64 is not the phase's");
        b.on_client_message(&slice_unnamed(104), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(104));
        assert_eq!(b.run.as_ref().unwrap().current_slice, None, "the hash guard still keeps the report out of current_slice");
        // (b) the client is in 104 (unnamed) when the phase starts (rst28): relisted at the phase.
        let (mut b, t) = mission_host_bridge();
        b.on_client_message(&slice_unnamed(104), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(56), "no phase names 104 yet");
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(104));
    }

    /// `D1_AH_SCRIPTS_RELIST_PRIVATE_SLICES`: no phase names 104, yet entering it (named or unnamed
    /// report) relists once with the knob on, keeping a value set before; off, it stays held back.
    #[test]
    fn a_private_slice_set_with_a_relist_goes_out_on_entry_with_the_knob() {
        for (knob, unnamed) in [(false, false), (false, true), (true, false), (true, true)] {
            let (mut b, t) = mission_host_bridge();
            b.set_relist_private_slices(knob);
            let key = {
                let run = b.run.as_ref().unwrap();
                let list = run.activity.mission_list.as_ref().unwrap().relists.get(&104).expect("a relist for 104");
                list.iter().map(|(k, _)| *k).find(|k| !b.rows.is_listed(k)).expect("a row only 104's list names")
            };
            let value = Row { has_a: true, has_b: false, a: Some((7, vec![0x5A])), b: None };
            b.rows.set(key, value.clone());
            assert!(!b.rows.is_listed(&key), "held back before the entry");
            let enter = |b: &mut ScriptBridge| {
                b.on_client_message(&if unnamed { slice_unnamed(104) } else { slice(104) }, 165, HOST, t);
            };
            enter(&mut b);
            if knob {
                assert_eq!(b.run.as_ref().unwrap().list_slice, Some(104), "relisted on entry");
                assert!(b.rows.is_listed(&key), "in the list now");
                assert_eq!(b.rows.get(&key).unwrap().a, value.a, "with its value");
                // Once: a second report of the same set does not relist.
                b.rows.relist(Vec::new(), &[]);
                enter(&mut b);
                assert!(!b.rows.is_listed(&key), "no second relist while in 104");
            } else {
                assert_eq!(b.run.as_ref().unwrap().list_slice, Some(56), "knob off: no relist");
                assert!(!b.rows.is_listed(&key), "still held back");
            }
        }
    }

    /// #1471, #1518: one to three players walk through a mission's sets at their own pace while its scripts change rows in all
    /// of them. A game takes in only the rows of the area its player is in (56578 `0x2D0E45`), and has none of a set it has just
    /// loaded. Whoever came first, each of them ends with every row of the set it is in, as it stands.
    #[test]
    fn everybody_knows_the_set_it_is_in_whoever_came_first() {
        use crate::shared_scripts::{ScriptHandle, SharedScripts};
        struct Game {
            handle: ScriptHandle,
            at: u32,
            held: HashMap<RowKey, Row>,
        }
        let (mut activity, worlds) = profile_activity(166);
        activity.use_public_start_list(&worlds, &lab_base()).unwrap();
        let lists = activity.mission_list.as_ref().unwrap().relists.clone();
        let mut sets: Vec<u32> = lists.keys().copied().collect();
        sets.sort_unstable();
        sets.truncate(3);
        assert!(sets.len() == 3, "{sets:?}");
        for (members, seed) in (1..=3u32).flat_map(|m| (0..10u32).map(move |s| (m, s))) {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let reg = SharedScripts::new();
            let mut games: Vec<Game> = (0..members)
                .map(|_| {
                    let handle = reg.join(HOST, || {
                        let mut b = bridge_delayed(&shared, false, false, activity.clone(), Duration::from_secs(3600));
                        b.set_relist_private_slices(true);
                        b
                    });
                    Game { handle, at: 56, held: HashMap::new() }
                })
                .collect();
            let mut t = Instant::now();
            for (g, n) in games.iter().zip(7..) {
                g.handle.on_client_message(&join(n), 165, HOST, t);
                g.handle.on_client_message(&slice(56), 165, HOST, t);
            }
            let mut dice = seed * 7919 + members;
            let mut roll = |n: u32| {
                dice = dice.wrapping_mul(1_103_515_245).wrapping_add(12_345);
                (dice >> 16) % n
            };
            for round in 0..120u32 {
                t += Duration::from_millis(250);
                for (n, g) in (0..).zip(&mut games) {
                    // The last rounds are quiet; before, each has gone to one of the sets, 2.5 s after the other.
                    let last = 60 + 10 * n;
                    if round == last || round < last && roll(8) == 0 {
                        let to = sets[roll(3) as usize];
                        if to != g.at {
                            (g.at, g.held) = (to, HashMap::new());
                            g.handle.on_client_message(&slice(to), 165, HOST, t);
                        }
                    }
                    while let Some(frame) = g.handle.sensor_due(t) {
                        let Some(n) = frame.get(7..11).map(|b| u32::from_le_bytes(b.try_into().unwrap())) else { break };
                        let plan = shared.lock().unwrap().frames[n as usize - 1].clone();
                        let here = lists.get(&g.at).into_iter().flatten().map(|(k, _)| *k).collect::<HashSet<_>>();
                        g.held.extend(plan.entries.into_iter().filter(|(k, _)| here.contains(k)));
                    }
                }
                if round < 95 && roll(3) == 0 {
                    let list = &lists[&sets[roll(3) as usize]];
                    let (key, row) = &list[roll(list.len() as u32) as usize];
                    let value = Row { a: Some((7, vec![round as u8])), ..row.clone() };
                    games[0].handle.bridge(|b| b.rows.set(*key, value));
                }
            }
            for (n, g) in games.iter().enumerate() {
                let now: Vec<(RowKey, Row)> = g.handle.bridge(|b| lists[&g.at].iter().map(|(k, _)| (*k, b.rows.get(k).unwrap().clone())).collect());
                let wrong = now.iter().filter(|(k, r)| g.held.get(k) != Some(r)).count();
                assert_eq!(wrong, 0, "{members} players, walk {seed}: player {n} in set {} of {} rows", g.at, now.len());
            }
        }
    }

    /// Our servers, 30 Dec (Northern Tides): each walk back into an area had its dead squads stand there again.
    #[test]
    fn who_fell_stays_down_when_the_area_is_entered_again() {
        for rows_activity in [false, true] {
            let (mut b, t) = mission_host_bridge();
            b.set_relist_private_slices(true);
            if rows_activity {
                b.encoders.set_squad_generation(true);
            } else {
                b.encoders.set_squads_leave();
            }
            let squad = |index, state| change("squad", index, 1, state);
            let placed = |n: [i64; 2], wave| serde_json::json!({"wave": wave, "bodies": n[0] + n[1], "roster": n, "placedAt": 10});
            b.apply(SidecarMsg::Rows { changes: vec![squad(9, placed([2, 1], 0)), squad(11, placed([2, 1], 0))] }, t);
            let key = |b: &ScriptBridge, index| *b.rows.rows().find(|(k, _)| k.kind == 1 && k.index == index).unwrap().0;
            let (down, hurt) = (key(&b, 9), key(&b, 11));
            // (its generation, what becomes of who stands, the bodies of its two cells)
            let row = |b: &ScriptBridge, k: &RowKey| {
                let (_, i) = b.rows.get(k).unwrap().a.clone().unwrap();
                (le(&i, 0x44), i[0x30], i[0x32])
            };
            assert_eq!((row(&b, &down), row(&b, &hurt)), ((1, 2, 1), (1, 2, 1)));
            let report = |b: &mut ScriptBridge, k: &RowKey, lost: Vec<i32>| {
                let generation = row(b, k).0;
                b.on_squad_tallies(&[crate::sense::SquadTally { group: k.group, index: k.index, generation, at_area: 0, engaged: false, lost, drop: (0, false) }]);
            };
            report(&mut b, &down, vec![2, 1]);
            report(&mut b, &hurt, vec![2, 0]);
            assert_eq!(row(&b, &down), (1, 2, 1), "nothing changes while nobody leaves");
            b.on_client_message(&slice(104), 165, HOST, t);
            assert_eq!(b.run.as_ref().unwrap().list_slice, Some(104));
            assert_eq!(row(&b, &down), (2, 0, 0), "nobody is asked for any more");
            assert_eq!(row(&b, &hurt), (1, 2, 1), "one still stands: the row stays");
            // Two more in the same wave are two more, and a new wave is everybody.
            b.apply(SidecarMsg::Rows { changes: vec![squad(9, placed([4, 1], 0))] }, t);
            assert_eq!(row(&b, &down), (3, 2, 0));
            b.apply(SidecarMsg::Rows { changes: vec![squad(9, placed([2, 1], 1))] }, t);
            assert_eq!((row(&b, &down).1, row(&b, &down).2), (2, 1));
        }
    }

    /// #1306: two players, one goes ahead, clears the next area and walks back when the other is there as well. The other's game
    /// gets the area then. It counted none of the dead, and no list goes out, as its player is in the area already.
    #[test]
    fn who_fell_stays_down_when_the_area_passes_to_the_other_player() {
        use crate::shared_scripts::SharedScripts;
        let list = format!("{LIST}0x2fe7dbe6 0x1 9 1 1\n0x2fe7dbe6 0x1 11 1 1\n0x2fe7dbe6 0x1 13 1 1\n");
        let activity = ScriptedActivity::parse_with(GAMEPLAY_LINE, &base(), &|_| Ok(list.clone()), None).unwrap();
        let shared = Arc::new(Mutex::new(Shared::default()));
        let reg = SharedScripts::new();
        let a = reg.join(HOST, || {
            // Its own scripts stay out of it.
            let mut b = bridge_delayed(&shared, false, false, activity, Duration::from_secs(3600));
            b.encoders.set_squad_generation(true);
            b
        });
        let b = reg.join(HOST, || unreachable!("the instance has its bridge"));
        let mut t = Instant::now();
        // The frames made in the two seconds after these reports.
        let mut step = |reports: &[(&crate::shared_scripts::ScriptHandle, u32)]| {
            let before = shared.lock().unwrap().frames.len();
            for (h, set) in reports {
                h.on_client_message(&slice(*set), 165, HOST, t);
            }
            for _ in 0..8 {
                t += Duration::from_millis(250);
                [&a, &b].iter().for_each(|h| drop(h.sensor_due(t)));
            }
            shared.lock().unwrap().frames[before..].to_vec()
        };
        a.on_client_message(&join(7), 165, HOST, Instant::now());
        b.on_client_message(&join(8), 165, HOST, Instant::now());
        step(&[(&a, 56), (&b, 56)]);
        // B goes on to slice set 48 (area 6) alone: its game runs that area.
        assert!(step(&[(&b, 48)]).iter().any(|p| p.authority.is_some()), "the area is B's");
        let place = |index| change("squad", index, 1, serde_json::json!({"wave": 0, "bodies": 3, "roster": [2, 1], "placedAt": 10}));
        let keys = a.bridge(|x| {
            x.apply(SidecarMsg::Rows { changes: vec![place(9), place(11), place(13)] }, Instant::now());
            [9, 11, 13].map(|i| *x.rows.rows().find(|(k, _)| k.kind == 1 && k.index == i).unwrap().0)
        });
        let [down, hurt, whole] = keys;
        let placed = step(&[]);
        assert!(keys.iter().all(|k| placed.iter().any(|p| p.entries.iter().any(|(e, _)| e == k))), "both groups go out");
        for (k, lost) in [(down, vec![2, 1]), (hurt, vec![2, 0])] {
            b.on_squad_tallies(&[crate::sense::SquadTally { group: k.group, index: k.index, generation: 1, at_area: 0, engaged: false, lost, drop: (0, false) }]);
        }
        let row_of = |p: &FramePlan, k: &RowKey| {
            let (_, r) = p.entries.iter().find(|(e, _)| e == k)?;
            let image = &r.a.as_ref()?.1;
            Some((le(image, 0x44), image[0x30], image[0x32]))
        };
        let quiet = step(&[(&a, 48)]);
        let as_placed = placed.iter().find_map(|p| row_of(p, &down));
        let rows: Vec<_> = quiet.iter().filter_map(|p| Some((p.full, row_of(p, &down)?))).collect();
        assert_eq!(rows, [(true, as_placed.unwrap())], "B is in it still, and its game counted them: only A's own list has the row, as it stands");
        // B walks back to 56 (area 7), and A is alone in area 6.
        let frames = step(&[(&b, 56)]);
        let at = |wanted: &dyn Fn(&FramePlan) -> bool| frames.iter().position(wanted);
        let told = at(&|p| row_of(p, &down).is_some()).expect("the row of the squad that fell goes out");
        let granted = at(&|p| p.authority.is_some()).expect("the area is A's");
        assert!(told < granted, "before the area: {told}, {granted}");
        assert_eq!(row_of(&frames[told], &down), Some((2, 0, 0)), "nobody is asked for any more");
        let as_placed = placed.iter().find_map(|p| row_of(p, &hurt));
        assert!(frames.iter().filter_map(|p| row_of(p, &hurt)).all(|r| Some(r) == as_placed), "one still stands: the row stays as it is");
        let anew = |frames: &[FramePlan]| -> Vec<RowKey> { frames.iter().flat_map(|p| &p.entries).filter(|(_, r)| r.b.is_some()).map(|(k, _)| *k).collect() };
        assert_eq!(anew(&frames), [whole], "A, who came first, had every area before B took this one");
        // A's player kills the last one there. B, whose game ran the area once, comes back to it, and A leaves it.
        a.on_squad_tallies(&[crate::sense::SquadTally { group: hurt.group, index: hurt.index, generation: 1, at_area: 0, engaged: false, lost: vec![2, 1], drop: (0, false) }]);
        let frames = step(&[(&b, 48), (&a, 56)]);
        assert!(frames.iter().any(|p| p.authority.is_some()), "the area is B's again");
        assert_eq!(anew(&frames), [whole; 2], "only the squad nobody fell of starts anew, for each: A is back in an area of its own too");
        for k in [down, hurt] {
            assert_eq!(frames.iter().filter_map(|p| row_of(p, &k)).next_back().map(|r| (r.1, r.2)), Some((0, 0)), "{k} stays down");
        }
    }

    /// Alone nobody else ever gets an area: a walk back sends no squad anew, and who fell stays down.
    #[test]
    fn who_fell_stays_down_for_a_player_alone() {
        use crate::shared_scripts::SharedScripts;
        let list = format!("{LIST}0x2fe7dbe6 0x1 9 1 1\n0x2fe7dbe6 0x1 13 1 1\n");
        let activity = ScriptedActivity::parse_with(GAMEPLAY_LINE, &base(), &|_| Ok(list.clone()), None).unwrap();
        let shared = Arc::new(Mutex::new(Shared::default()));
        let a = SharedScripts::new().join(HOST, || {
            let mut b = bridge_delayed(&shared, false, false, activity, Duration::from_secs(3600));
            b.encoders.set_squad_generation(true);
            b
        });
        let mut t = Instant::now();
        let mut walk = |set: u32| {
            a.on_client_message(&slice(set), 165, HOST, t);
            for _ in 0..8 {
                t += Duration::from_millis(250);
                a.sensor_due(t);
            }
        };
        a.on_client_message(&join(7), 165, HOST, Instant::now());
        walk(48);
        let place = |index| change("squad", index, 1, serde_json::json!({"wave": 0, "bodies": 3, "roster": [2, 1], "placedAt": 10}));
        let down = a.bridge(|x| {
            x.apply(SidecarMsg::Rows { changes: vec![place(9), place(13)] }, Instant::now());
            *x.rows.rows().find(|(k, _)| k.kind == 1 && k.index == 9).unwrap().0
        });
        walk(48);
        a.on_squad_tallies(&[crate::sense::SquadTally { group: down.group, index: 9, generation: 1, at_area: 0, engaged: false, lost: vec![2, 1], drop: (0, false) }]);
        let started = |s: &Shared| s.sent.iter().filter(|m| matches!(m, HostMsg::ActiveBundles { .. })).count();
        let s = shared.lock().unwrap();
        let (before, starts) = (s.frames.len(), started(&s));
        drop(s);
        walk(56);
        walk(48);
        let s = shared.lock().unwrap();
        assert!(s.frames[before..].iter().flat_map(|p| &p.entries).all(|(_, r)| r.b.is_none()), "nothing starts anew");
        assert_eq!(started(&s), starts, "nor do its scripts");
        drop(s);
        let image = a.bridge(|x| x.rows.get(&down).unwrap().a.clone().unwrap().1);
        assert!((image[0x30], image[0x32]) == (0, 0) || le(&image, 0x44) == 1, "asked for no more, or the same ones its game counted dead");
    }

    /// `D1_AH_SCRIPTS_RELIST_PUBLIC_SLICES` (offline): the row counts (lifetime included) and the trigger
    /// each mission waits on are those of the live captures' lists on entering the same slice set. The
    /// Black Garden's live list had one row more (a kind-6 cinematic the 56578 tables leave out).
    #[test]
    fn public_slice_sets_with_rows_of_their_own_get_a_relist_with_the_knob() {
        for (index, region, trigger, rows) in [(204, 208, 55, 98), (200, 112, 45, 112), (202, 8, 30, 65)] {
            let has = |l: &[(RowKey, Row)]| l.iter().any(|(k, _)| k.kind == 0x1D && k.index == trigger);
            let (mut a, worlds) = profile_activity(index);
            a.use_public_start_list(&worlds, &lab_base()).unwrap();
            assert!(a.slice_list(region).is_none(), "{index}: knob off, no relist of a public set");
            assert!(!has(&a.rows) && !has(&a.mission_list.as_ref().unwrap().start_relist.1), "{index}: the trigger is in neither earlier list");
            let (mut a, worlds) = profile_activity(index);
            a.use_public_start_list_with(&worlds, &lab_base(), true).unwrap();
            let list = a.slice_list(region).expect("the public set's relist");
            assert!(has(&list), "{index}: the goto trigger is listed");
            assert_eq!(list.len() + 1, rows, "{index}: the live list's row count");
            let m = a.mission_list.as_ref().unwrap();
            assert!(m.public_slices.iter().all(|id| m.relists.contains_key(id)), "{index}: every public set relists");
        }
    }

    /// The Black Garden: the goto trigger's value, held back since the start, goes out as the client
    /// enters the valley (208), and the next private set still relists. Knob off: it stays held back.
    #[test]
    fn a_held_back_trigger_goes_out_on_entering_its_public_slice_set() {
        for knob in [false, true] {
            let (mut a, worlds) = profile_activity(204);
            a.use_public_start_list_with(&worlds, &lab_base(), knob).unwrap();
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_of(&shared, false, false, a);
            b.set_relist_private_slices(true);
            let t = Instant::now();
            b.on_client_message(&join(7), 165, HOST, t);
            b.on_client_message(&slice(144), 165, HOST, t);
            let key = RowKey { group: 0xF937_A69B, kind: 0x1D, index: 55 };
            let value = Row { has_a: true, has_b: false, a: Some((7, vec![0x5A])), b: None };
            b.rows.set(key, value.clone());
            assert!(!b.rows.is_listed(&key), "held back at the start");
            b.on_client_message(&slice(8), 165, HOST, t);
            assert!(!b.rows.is_listed(&key), "8's list does not name it");
            b.on_client_message(&slice(208), 165, HOST, t);
            assert_eq!(b.rows.is_listed(&key), knob);
            assert_eq!(b.rows.get(&key).unwrap().a, value.a, "the value is kept");
            b.on_client_message(&slice(32), 165, HOST, t);
            assert_eq!(b.run.as_ref().unwrap().list_slice, Some(32), "the private set after it relists");
        }
    }

    /// The Will of Crota (79), knob on: set 0's list leaves out a trigger of the start's (88), so going
    /// back to 88 sends the start's list again. Named and unnamed reports alike.
    #[test]
    fn going_back_to_the_public_start_restores_its_rows() {
        for unnamed in [false, true] {
            let (mut a, worlds) = profile_activity(79);
            a.use_public_start_list_with(&worlds, &lab_base(), true).unwrap();
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_of(&shared, false, false, a);
            let t = Instant::now();
            let enter = |b: &mut ScriptBridge, r: u32| {
                b.on_client_message(&if unnamed { slice_unnamed(r) } else { slice(r) }, 165, HOST, t);
            };
            b.on_client_message(&join(7), 165, HOST, t);
            let row = |index| RowKey { group: 0x7EDB_C161, kind: 0x1D, index };
            enter(&mut b, 88);
            assert!(b.rows.is_listed(&row(32)) && !b.rows.is_listed(&row(39)));
            enter(&mut b, 0);
            assert!(!b.rows.is_listed(&row(32)) && b.rows.is_listed(&row(39)));
            enter(&mut b, 88);
            assert!(b.rows.is_listed(&row(32)), "the start's trigger is back");
        }
    }

    #[test]
    fn a_phase_that_names_no_slice_set_clears_the_phase_slice() {
        let (mut b, t) = mission_host_bridge();
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.run.as_ref().unwrap().phase_slice, Some(104));
        b.apply(phase_in(None), t);
        assert_eq!(b.run.as_ref().unwrap().phase_slice, None);
        b.on_client_message(&slice(104), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(56), "the current phase names no slice set: no relist");
    }

    /// Every activity of the profile's table, the knob on: the config loads, and an activity that
    /// cannot take the mission host's list keeps today's.
    #[test]
    fn every_public_start_activity_loads_with_the_knob_on() {
        let f = fixtures();
        let mut worlds = crate::generated::GeneratedWorlds::load(&f.join("worlds")).expect("the generated worlds");
        worlds.load_slice_states(&std::fs::read_to_string(f.join("scripts/slice-states.tsv")).unwrap()).unwrap();
        let table = std::fs::read_to_string(f.join("scripts/activities.txt")).unwrap();
        let mut cache = SliceRowsCache::new();
        let mut activities = HashMap::new();
        for line in table.lines().map(|l| l.split('#').next().unwrap_or("").trim()).filter(|l| !l.is_empty()) {
            let a = ScriptedActivity::parse_cached(line, &lab_base(), &|_| Err("no file".into()), Some(&worlds), &mut cache)
                .unwrap_or_else(|e| panic!("{e}"));
            activities.insert(a.index, a);
        }
        let before: HashMap<u16, usize> = activities.iter().map(|(i, a)| (*i, a.rows.len())).collect();
        let public: Vec<u16> = activities
            .values()
            .filter(|a| a.start.is_some_and(|s| worlds.slices.get(&(a.world.clone(), s)).is_some_and(|x| x.public)))
            .map(|a| a.index)
            .collect();
        let (given, fell_back) = apply_public_start_list(&mut activities, &worlds, &lab_base());
        eprintln!("{} activities, {} start public: {given} take the mission host list, {fell_back} fall back", activities.len(), public.len());
        assert_eq!(given + fell_back, public.len(), "every public-start activity is either given the list or falls back");
        assert!(given >= 2, "Restoration and The Dark Within at least ({given})");
        for (i, a) in &activities {
            if a.mission_list.is_none() {
                assert_eq!(a.rows.len(), before[i], "activity {i} keeps today's list");
            }
        }
        let smaller = activities.iter().filter(|(i, a)| a.mission_list.is_some() && a.rows.len() < before[*i]).count();
        eprintln!("{smaller} of the {given} mission host lists are smaller than the public start's whole list");
        assert!(activities[&166].rows.len() < before[&166]);
    }

    /// The patrols' table (linux/d1-linux.sh): active from the first list, and each public area's own list has its
    /// beacons' terminals, which no other area's list has.
    #[test]
    fn a_patrol_lists_the_beacon_terminals_of_the_area_the_player_is_in() {
        let f = fixtures();
        let mut worlds = crate::generated::GeneratedWorlds::load(&f.join("worlds")).expect("the generated worlds");
        worlds.load_slice_states(&std::fs::read_to_string(f.join("scripts/slice-states.tsv")).unwrap()).unwrap();
        let table = std::fs::read_to_string(f.join("scripts/patrol-activities.txt")).unwrap();
        // (index, the public slice sets with beacons: terminals)
        let want: [(u16, &[(u32, usize)]); 9] = [
            (9, &[(8, 3), (16, 3), (48, 4)]),
            (10, &[(24, 1), (32, 3), (72, 2), (80, 3), (120, 2), (160, 3), (224, 2)]),
            (11, &[(8, 3), (48, 2), (112, 2), (144, 3), (192, 3), (208, 3)]),
            (93, &[(0, 2), (48, 3), (56, 3), (88, 2), (96, 2), (160, 3)]),
            (94, &[(8, 6), (72, 6), (152, 8)]),  // the Dreadnaught and (424) the Plaguelands: two objects for each beacon
            (95, &[(8, 3), (48, 2), (112, 2), (144, 3), (192, 3), (208, 3)]),
            (96, &[(8, 3), (16, 3), (48, 4)]),
            (97, &[(24, 1), (32, 3), (72, 2), (80, 3), (120, 2), (160, 3), (224, 2)]),
            (424, &[(8, 4), (48, 6), (56, 6), (112, 6), (136, 6)]),
        ];
        let lines: Vec<&str> = table.lines().filter(|l| !l.starts_with('#')).collect();
        assert_eq!(lines.len(), want.len());
        for (line, (index, areas)) in lines.into_iter().zip(want) {
            let mut a = ScriptedActivity::parse_with(line, &lab_base(), &|_| Err("no file".into()), Some(&worlds)).unwrap();
            assert_eq!((a.index, a.initial_lifetime()), (index, 3));
            assert!(a.use_public_start_list_with(&worlds, &lab_base(), true).unwrap().is_some(), "{index} has a list for each area");
            let scripts = f.join(format!("../../scripts/56578/{0}/es/{0}/{0}", a.activity));
            let groups: Vec<u32> = std::fs::read_dir(scripts).unwrap()
                .map(|e| e.unwrap().path())
                .filter(|p| std::fs::read_to_string(p).unwrap().contains("sc_patrol_terminals"))
                .map(|p| u32::from_str_radix(&p.file_name().unwrap().to_str().unwrap()[7..15], 16).unwrap())
                .collect();
            assert_eq!(groups.len(), areas.len());
            for &(area, n) in areas {
                let mine: Vec<RowKey> = a.slice_list(area).unwrap().into_iter().map(|(k, _)| k)
                    .filter(|k| k.kind == crate::row_encoders::KIND_OBJECT && groups.contains(&k.group)).collect();
                assert_eq!(mine.len(), n, "{index}, slice set {area}");
                assert!(mine.iter().all(|k| k.group == mine[0].group), "one bundle for each area");
            }
            // The loading screen waits for the player's record, which a patrol has in the global group, in every list. And
            // no list names a row the area's whole list, which loads, does not.
            let player = RowKey { group: crate::generated::GLOBAL_GROUP, kind: crate::row_encoders::KIND_PLAYER_BUNDLE, index: 5 };
            assert_eq!(a.players_group(), player.group);
            for id in worlds.slice_sets(&a.world) {
                let whole: Vec<RowKey> = worlds.sensor_clients(&a.world, id).iter().map(|(g, c)| RowKey { group: *g, kind: c.kind, index: c.index }).collect();
                let list = a.slice_list(id).unwrap();
                assert!(list.iter().any(|(k, r)| *k == player && r.has_a), "{index}, slice set {id}: no player record");
                assert!(list.iter().all(|(k, _)| whole.contains(k)), "{index}, slice set {id}: a row the area does not have");
            }
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_of(&shared, false, false, a);
            b.on_client_message(&join(7), 165, HOST, Instant::now());
            let (_, image) = b.rows.get(&player).unwrap().a.clone().expect("the joining player is named");
            assert_eq!(crate::row_encoders::player_bundle_key(&image), Some([7; 8]));
        }
    }

    #[test]
    fn a_private_start_activity_is_unaffected_by_the_public_start_list() {
        let (mut a, worlds) = profile_activity(164);
        let before = (a.rows.clone().len(), a.slice_list(113).map(|l| l.len()));
        assert_eq!(a.use_public_start_list(&worlds, &lab_base()).unwrap(), None);
        assert!(a.mission_list.is_none());
        assert_eq!((a.rows.len(), a.slice_list(113).map(|l| l.len())), before);
    }

    #[test]
    fn the_reveal_starts_from_the_world_list_at_lifetime_0_not_the_launch_phase() {
        // Without the world table: the generated list names no @phase. Its lifetime record used to
        // start at the launch phase, 3 (run fg2: "lifetime 3 -> 1").
        let generated = profile_reveal(false);
        assert_eq!(generated.lifetime_state, 3, "params_for_list falls back to D1_AH_SENSOR_PHASE");
        assert_eq!(generated.listed_phase, None);
        assert_eq!(generated.initial_lifetime(), 0, "the bridge starts at the live first value");
        assert_eq!(generated.rows.len(), 21, "21 sensor clients and the lifetime: fg2's 22 rows");
        assert!(generated.rows.iter().all(|(_, r)| r.a.is_none()), "the generated list carries no values");
        assert_eq!(generated.start, Some(25));

        // With it: the same 21 records, now with the world list's values, and its @phase 0.
        let reveal = profile_reveal(true);
        assert_eq!(reveal.listed_phase, Some(0));
        assert_eq!(reveal.initial_lifetime(), 0);
        let live = crate::sensor_list::params_for_list(
            &lab_base(),
            GROUP,
            -1,
            &std::fs::read_to_string(fixtures().join("mission/sensor-clients-cine_reveal-live.txt")).unwrap(),
        )
        .unwrap();
        assert_eq!(live.clients.len(), 21, "the live list: 21 sensor clients (fg3b's step 0)");
        let want: Vec<(RowKey, Row)> = live.clients.iter().map(Row::from_client).collect();
        assert_eq!(reveal.rows, want, "every record of the world's list, in its order, with its values");
        let get = |k: RowKey| reveal.rows.iter().find(|(r, _)| *r == k).map(|(_, r)| r.clone()).unwrap();
        let cine = get(RowKey { group: CINE, kind: 6, index: 0 });
        assert_eq!(cine.a.as_ref().map(|(t, i)| (*t, u32_at(i, 4), i[8])), Some((TAG_CINEMATIC_FOR_TEST, 1, 0)), "/6/0 idle, counter 1");
        let player = get(RowKey { group: GROUP, kind: 0xC, index: 5 });
        let (tag, image) = player.a.unwrap();
        assert_eq!(tag, 0x8080_22A5, "the player bundle's spawn value");
        assert_eq!(&image[0x38..0x3C], &(-1i32).to_le_bytes(), "spawn team -1 for a story activity");
        assert_eq!(reveal.lifetime, RowKey { group: GROUP, kind: 0x10, index: 3 });
        assert!(!reveal.rows.iter().any(|(k, _)| *k == reveal.lifetime), "the lifetime is the bridge's own row");
        // The slice lists stay the generated ones (slice set 26 names /6/1).
        assert!(reveal.slice_rows.get(&26).is_some_and(|r| r.iter().any(|(k, _)| *k == RowKey { group: CINE, kind: 6, index: 1 })));
    }

    const TAG_CINEMATIC_FOR_TEST: u32 = 0x8080_254D;

    #[test]
    fn a_world_list_merges_into_the_bridges_own_rows() {
        let mut a = ScriptedActivity::parse(CINE_LINE, &base(), &|_| Ok(LIST.to_string())).unwrap();
        let image = vec![7u8; 0xD4];
        let world = format!("@phase 0\n0x2fe7dbe6 0x6 0 1 0 0x8080254D {}\n0x4786c0e0 0x22 1 1 0\n0x4786c0e0 0x10 3 1 0\n", "07".repeat(0xD4));
        let (from_world, only_ours, valued) = a.merge_world_list(&base(), GROUP, &world, Some(25)).unwrap();
        assert_eq!((from_world, only_ours, valued), (2, 2, 1), "/6/0 and /0x22/1 from the world; /6/1 and /0xf/0 kept");
        let keys: Vec<RowKey> = a.rows.iter().map(|(k, _)| *k).collect();
        assert_eq!(
            keys,
            [
                RowKey { group: CINE, kind: 6, index: 0 },
                RowKey { group: GROUP, kind: 0x22, index: 1 },
                RowKey { group: CINE, kind: 6, index: 1 },
                RowKey { group: GROUP, kind: 0xF, index: 0 },
            ],
            "the world's records first, in its order, then the rows only the bridge names"
        );
        assert_eq!(a.rows[0].1.a, Some((TAG_CINEMATIC_FOR_TEST, image)), "the world list's value");
        assert_eq!(a.authority, ScriptedActivity::parse(CINE_LINE, &base(), &|_| Ok(LIST.to_string())).unwrap().authority, "no @authority: the bridge's stands");
        assert_eq!(a.start, Some(25), "the world table's start stands in for a missing start=");
        // A world table for another group or lifetime record is refused, and nothing changes.
        let before = a.rows.clone();
        assert!(a.merge_world_list(&base(), 0x1234, &world, None).is_err());
        assert!(a.merge_world_list(&base(), GROUP, "0x4786c0e0 0x10 2 1 0\n", None).is_err(), "the Tower's sub 2");
        assert_eq!(a.rows, before);
        // A world table row for another world is not used.
        let mut acts = HashMap::from([(165, a)]);
        let lines = apply_world_table(&mut acts, "165 city_tower_default1 0x4786c0e0 x.txt 0\n7 cine_reveal 0x1 y.txt", &base(), &|_| Ok(world.clone()));
        assert_eq!(lines.len(), 1);
        assert!(lines[0].starts_with('⚠'), "{}", lines[0]);
    }

    #[test]
    fn the_start_delay_knob_reads_seconds() {
        assert_eq!(start_delay_from(None), Ok(Duration::from_secs(10)), "a 10 s stand-in by default");
        assert_eq!(start_delay_from(Some(" ")), Ok(Duration::from_secs(10)));
        assert_eq!(start_delay_from(Some("0")), Ok(Duration::ZERO));
        assert_eq!(start_delay_from(Some("2.5")), Ok(Duration::from_millis(2500)));
        assert!(start_delay_from(Some("-1")).is_err());
        assert!(start_delay_from(Some("soon")).is_err());
    }

    /// Runs fg2 and fg3b: the bridge must start the reveal the way the working step schedule did.
    /// The first full list is the world's own (21 records with their values) at lifetime 0; for
    /// the start cushion only heartbeats follow (no phase, no lifetime past 0, no teleport, nothing
    /// to the scripts but `hello`); then pregame 1 and the hold 4; phase 0 runs in the start slice
    /// set 25 the client loaded, so no teleport; phase 1 moves it to 26; and the live order
    /// 0 → 1 → 4 → 6 → 8.
    #[test]
    fn the_reveal_waits_for_the_cushion_then_plays_in_the_live_order() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let reveal = profile_reveal(true);
        assert_eq!(reveal.region_of_phase(0, crate::incident_catalog::fnv1("cine_106_trv_phase"), None), Some(25), "content puts phase 0 in 25");
        let mut b = bridge_delayed(&shared, false, false, reveal, Duration::from_secs(60));
        // The grants go through stream O's forwarder to the store's command file, as in the profile.
        let dir = std::env::temp_dir().join(format!("d1-reveal-grants-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let control = dir.join("store-control.txt");
        let _ = std::fs::remove_file(&control);
        {
            let c = Arc::get_mut(&mut b.config).expect("one owner");
            c.arrival_cushion = Duration::from_secs(20);
        }
        b.rewards = Arc::new(Mutex::new(Forwarding(crate::reward_forward::GrantForwarder::new(&control), shared.clone())));
        b.set_served_start(Some(25));
        let mut t = Instant::now();
        let mut wire = Vec::new();
        b.on_client_message(&join(7), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        {
            let s = shared.lock().unwrap();
            assert_eq!(s.frames.len(), 1);
            let full = &s.frames[0];
            assert!(full.full && full.init);
            assert_eq!(full.entries.len(), 22, "the world's 21 records and the lifetime");
            assert_eq!(lifetime_of(full), Some(0), "lifetime 0 first, never the launch phase 3");
            assert_eq!(cinematic_of(full, 0), Some((0, 1, 0)), "/6/0 with the world list's idle value");
            let player = full.entries.iter().find(|(k, _)| k.kind == 0xC && k.index == 5).unwrap();
            assert_eq!(player.1.a.as_ref().map(|(t, _)| *t), Some(0x8080_22A5), "the spawn value goes out");
        }

        // The cushion: the client loads its initial slice set. A client incident waits.
        run_for(&mut b, &mut t, 30.0, &mut wire);
        b.on_client_message(&incident(566, None), 165, HOST, t);
        run_for(&mut b, &mut t, 29.0, &mut wire);
        {
            let s = shared.lock().unwrap();
            assert_eq!(s.sent.len(), 1, "only hello before the start: {:?}", s.sent);
            assert!(matches!(s.sent[0], HostMsg::Hello { .. }));
            assert_eq!(s.frames.len(), 1, "no delta in the cushion");
            assert!(wire[1..].iter().all(|f| f.len() == 6), "heartbeats only");
            assert!(wire.len() >= 15, "a heartbeat every 3 s ({})", wire.len());
        }
        assert_eq!(b.take_region_request(), None, "no teleport during the initial load");

        // +60 s: players, start, then the waiting incident; pregame 1, then the hold 4.
        run_for(&mut b, &mut t, 2.0, &mut wire);
        {
            let s = shared.lock().unwrap();
            let start = s.sent.iter().position(|m| matches!(m, HostMsg::Start)).expect("the scripts start after the cushion");
            let before = if matches!(s.sent[start - 1], HostMsg::ActiveBundles { .. }) { start - 2 } else { start - 1 };
            assert!(matches!(s.sent[before], HostMsg::Players { ref players } if players.len() == 1), "players, (F44: the start's active bundles,) then start");
            assert!(matches!(s.sent[start + 1], HostMsg::PlayerSpawned { .. }), "the incident from the cushion follows the start");
            let mut seq: Vec<i8> = s.frames.iter().filter_map(lifetime_of).collect();
            seq.dedup();
            assert_eq!(seq, [0, 1, 4], "pregame and the hold in frames of their own");
            let play = s.frames.iter().find(|p| lifetime_of(p) == Some(4)).unwrap();
            let (_, counter, on) = cinematic_of(play, 0).expect("/6/0 plays at the hold");
            assert_eq!((counter, on), (2, 1), "the world value's counter 1 advanced");
        }
        assert_eq!(b.take_region_request(), None, "phase 0 is region 25, the start slice set the client loaded");

        // The first cinematic finishes: phase 1 is region 26 (content's slice states). Run fg2c:
        // the client never reports a slice set (no udt 21), so the list must follow the move.
        let tower = RowKey { group: CINE, kind: 6, index: 1 };
        let before = shared.lock().unwrap().frames.len();
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(b.take_region_request(), Some(26), "phase 1 moves the client to 26");
        {
            let s = shared.lock().unwrap();
            let moved = s.frames[before..].iter().find(|p| p.full).expect("the move sends slice set 26's list in full");
            assert!(moved.init);
            let keys: std::collections::BTreeSet<RowKey> = moved.entries.iter().map(|(k, _)| *k).collect();
            let want: std::collections::BTreeSet<RowKey> =
                move_26_list().iter().map(|(k, _)| *k).chain([RowKey { group: GROUP, kind: 0x10, index: 3 }]).collect();
            assert_eq!(keys, want, "the step schedule's move-26 list, record for record, and the lifetime");
            assert_eq!(cinematic_of(moved, 1).map(|c| (c.1, c.2)), Some((1, 0)), "/6/1 idle, its current value");
            // Run fg2d: /6/1 is the step schedule's idle image byte for byte (its one-element cast).
            let image = |rows: &[(RowKey, Row)]| rows.iter().find(|(k, _)| *k == tower).and_then(|(_, r)| r.a.clone());
            assert_eq!(image(&moved.entries), image(&move_26_list()), "/6/1 idle = cine_reveal-move-26.txt's");
            assert_eq!(lifetime_of(moved), Some(4), "the current lifetime");
        }
        assert!(b.rows().is_listed(&tower), "/6/1 is in the list the client holds");

        // Run fg2e: the scripts' sleep(4) and the Tower play wait while the client loads 26. The
        // client reports nothing; the host's teleport request finishes on its 30 s timers.
        let ticks = |s: &Shared| s.sent.iter().filter(|m| matches!(m, HostMsg::Tick { .. })).count();
        let playing = |s: &Shared| s.frames.iter().any(|p| cinematic_of(p, 1).is_some_and(|c| c.2 == 1));
        let fulls = |s: &Shared| s.frames.iter().filter(|p| p.full).count();
        let (ticks_at_move, fulls_at_move) = {
            let s = shared.lock().unwrap();
            (ticks(&s), fulls(&s))
        };
        run_for(&mut b, &mut t, 29.0, &mut wire);
        assert!(b.holding_for_arrival());
        {
            let s = shared.lock().unwrap();
            assert_eq!(ticks(&s), ticks_at_move, "no script time while the client moves");
            assert!(!playing(&s), "no Tower play before the arrival");
        }
        b.teleport_finished(26, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        {
            let s = shared.lock().unwrap();
            assert_eq!(fulls(&s), fulls_at_move + 1, "on arrival slice set 26's list goes out in full again");
            let again = s.frames.iter().rev().find(|p| p.full).unwrap();
            assert_eq!(again.entries.len(), 23, "the 22 records and the lifetime, current values");
            assert!(again.entries.iter().any(|(k, _)| *k == tower));
        }
        run_for(&mut b, &mut t, 19.0, &mut wire);
        {
            let s = shared.lock().unwrap();
            assert_eq!(ticks(&s), ticks_at_move, "the arrival cushion holds the clock too");
            assert!(!playing(&s));
        }
        assert!(b.holding_for_arrival());
        run_for(&mut b, &mut t, 5.0, &mut wire);
        assert!(!b.holding_for_arrival(), "20 s after the arrival the scripts run again");
        {
            let s = shared.lock().unwrap();
            let play = s.frames.iter().rev().find(|p| cinematic_of(p, 1).is_some_and(|c| c.2 == 1)).expect("the Tower cinematic plays");
            assert!(!play.full, "a delta, once the client holds the record");
            assert_eq!(cinematic_of(play, 1).map(|c| c.1), Some(2), "counter 1 -> 2");
            // The play is built on that idle image: cine_reveal-play-1.txt's /6/1 byte for byte but
            // the start (+0), which is the stamp - 1 as the live hosts sent it (the fixture's 0;
            // /6/0's play was built the same way and the client started it in fg2c and fg2d).
            let (tag, ours) = play.entries.iter().find(|(k, _)| *k == tower).and_then(|(_, r)| r.a.clone()).unwrap();
            let (want_tag, want) = play_1_list().into_iter().find(|(k, _)| *k == tower).and_then(|(_, r)| r.a).unwrap();
            assert_eq!(tag, want_tag);
            assert_eq!(ours.len(), want.len());
            assert_eq!(&ours[4..], &want[4..], "counter 2, playing, and the same cast");
            assert_eq!(&want[..4], &[0; 4]);
            assert!(u32_at(&ours, 0) > 0, "start = the stamp - 1");
            assert_eq!(ours[0x9C], 1, "a one-element cast");
        }
        assert!(b.take_incident().is_some(), "the completion envelope");

        // It finishes: results 6 (the grant, through the forwarder), then 8 on 6's stamp, and the
        // hand-off to the Tower.
        b.on_client_message(&incident(891, None), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        let s = shared.lock().unwrap();
        let mut seq: Vec<i8> = s.frames.iter().filter_map(lifetime_of).collect();
        seq.dedup();
        assert_eq!(seq, [0, 1, 4, 6, 8], "the live order");
        let coded: Vec<&Vec<u8>> = wire.iter().filter(|f| f.len() == 11).collect();
        assert_eq!(coded.len(), s.frames.len());
        let stamp = |f: &[u8]| ((u64::from_be_bytes([0, 0, 0, f[1], f[2], f[3], f[4], f[5]]) >> 7) & 0xFFFF_FFFF) as u32;
        let at = |v: i8| s.frames.iter().rposition(|p| lifetime_of(p) == Some(v)).unwrap();
        assert_eq!(stamp(coded[at(6)]), stamp(coded[at(8)]), "6 and 8 in one tick");
        assert_eq!(s.rewards.len(), 1);
        assert_eq!((s.rewards[0].1, s.rewards[0].2), (0x6EAF_0959, ActivityOutcome::Completed));
        let granted_at = s.rewarded_after_frames[0];
        assert!(s.frames[..granted_at].iter().all(|p| lifetime_of(p) != Some(8)), "granted at 6, before 8");
        // Run fg2j: the start went at the join (before any frame), the end after the 8 frame.
        let started = s.lifecycle.iter().find(|l| l.0 == "started").expect("a start");
        assert_eq!((started.1, started.2), (0x6EAF_0959, 0), "at the join, before the first frame");
        let ended = s.lifecycle.iter().find(|l| l.0 == "ended").expect("an end");
        assert!(s.frames[..ended.2].iter().any(|p| lifetime_of(p) == Some(8)), "after the 8 went out");
        // Run fg2h: the completion was recorded at activity_complete, long before the results:
        // while the lifetime was still 4, before the Tower cinematic played.
        assert_eq!(s.completions.len(), 1);
        let (_, hash, completed_at) = s.completions[0];
        assert_eq!(hash, 0x6EAF_0959);
        assert!(s.frames[..completed_at].iter().all(|p| lifetime_of(p).is_none_or(|v| v <= 4)), "recorded before 6");
        assert!(s.frames[..completed_at].iter().all(|p| cinematic_of(p, 1).is_none_or(|c| c.2 == 0)), "before /6/1 plays");
        assert_eq!(s.hand_offs, vec![(u64::from_le_bytes([7; 8]), 0x6EAF_0959, 0, 0x8AE8_DA69)], "the hand-off to the Tower");
        drop(s);
        let text = (0..200)
            .map(|_| {
                std::thread::sleep(Duration::from_millis(10));
                std::fs::read_to_string(&control).unwrap_or_default()
            })
            .find(|t| t.lines().count() >= 5)
            .unwrap_or_default();
        let lines: Vec<&str> = text.lines().collect();
        assert_eq!(lines.len(), 5, "{text}");
        // Run fg2j: the start at the join; run fg2h: the completion at activity_complete; then the
        // grant at 6, the hand-off, and the end after the 8.
        assert!(lines[0].starts_with("started id:0707") && lines[0].ends_with(" 0x6eaf0959"), "{}", lines[0]);
        assert!(lines[1].starts_with("completed id:0707") && lines[1].ends_with(" 0x6eaf0959"), "{}", lines[1]);
        assert!(lines[2].starts_with("grant id:0707") && lines[2].ends_with(" 0x6eaf0959 completed source=script"), "{}", lines[2]);
        assert!(lines[3].starts_with("handoff id:0707") && lines[3].ends_with(" 0 from=0x6eaf0959 hash=0x8ae8da69"), "{}", lines[3]);
        assert!(lines[4].starts_with("ended id:0707") && lines[4].ends_with(" 0x6eaf0959"), "{}", lines[4]);
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// The step schedule's list at the move to 26 (`cine_reveal-move-26.txt`), as the world table
    /// builds it.
    fn move_26_list() -> Vec<(RowKey, Row)> {
        let text = std::fs::read_to_string(fixtures().join("mission/cine_reveal-move-26.txt")).unwrap();
        let p = crate::sensor_list::params_for_list(&lab_base(), GROUP, -1, &text).unwrap();
        p.clients.iter().map(Row::from_client).collect()
    }

    /// Run fg2e: a phase's move holds the script clock until the client arrives. Here the client
    /// reports slice set 26 itself (udt 21): the list goes out in full again at once, and the clock
    /// runs after the arrival cushion. A move with no arrival at all is taken as arrived after
    /// [`ARRIVAL_TIMEOUT`].
    #[test]
    fn a_phase_move_holds_the_script_clock_until_the_client_arrives() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
        Arc::get_mut(&mut b.config).unwrap().arrival_cushion = Duration::from_secs(2);
        b.set_served_start(Some(25));
        let mut t = Instant::now();
        b.on_client_message(&join(3), 165, HOST, t);
        run_for(&mut b, &mut t, 3.0, &mut Vec::new());
        assert!(!b.holding_for_arrival(), "phase 0 in the start slice set holds nothing");
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert_eq!(b.take_region_request(), Some(26));
        assert!(b.holding_for_arrival());
        let tower = |s: &Shared| s.frames.iter().any(|p| cinematic_of(p, 1).is_some_and(|c| c.2 == 1));
        run_for(&mut b, &mut t, 10.0, &mut Vec::new());
        assert!(!tower(&shared.lock().unwrap()), "held: the scripts' 4 s sleep has not run");
        b.teleport_finished(25, t);
        assert!(b.holding_for_arrival(), "another region's teleport is not this arrival");
        let fulls = shared.lock().unwrap().frames.iter().filter(|p| p.full).count();
        b.on_client_message(&slice(26), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert_eq!(shared.lock().unwrap().frames.iter().filter(|p| p.full).count(), fulls + 1, "the full list again on arrival");
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        assert!(b.holding_for_arrival(), "the cushion");
        assert!(!tower(&shared.lock().unwrap()));
        run_for(&mut b, &mut t, 1.5, &mut Vec::new());
        assert!(!b.holding_for_arrival());
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        assert!(tower(&shared.lock().unwrap()), "then the Tower cinematic plays");

        // No arrival ever seen: the timeout releases the clock.
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
        b.set_served_start(Some(25));
        let mut t = Instant::now();
        b.on_client_message(&join(3), 165, HOST, t);
        run_for(&mut b, &mut t, 3.0, &mut Vec::new());
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 119.0, &mut Vec::new());
        assert!(b.holding_for_arrival());
        run_for(&mut b, &mut t, 2.0, &mut Vec::new());
        assert!(!b.holding_for_arrival(), "taken as arrived after the timeout");
    }

    /// The hold after a move ends once every player answered the new list, not after the whole cushion; a report
    /// from before the list went out is no answer, and one silent player leaves the cushion as it is.
    #[test]
    fn the_hold_after_a_move_ends_when_every_player_answered() {
        for players in [1u8, 2] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
            Arc::get_mut(&mut b.config).unwrap().arrival_cushion = Duration::from_secs(20);
            b.set_served_start(Some(25));
            let mut t = Instant::now();
            for p in 0..players {
                b.on_client_message(&join(3 + p), 165, HOST, t);
            }
            run_for(&mut b, &mut t, 3.0, &mut Vec::new());
            b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
            run_for(&mut b, &mut t, 0.5, &mut Vec::new());
            assert!(b.holding_for_arrival());
            for p in 0..players {
                b.set_reporter(Some([3 + p; 8]));
                b.on_client_message(&slice(26), 165, HOST, t);
            }
            for p in 0..players {
                b.client_sensed_by(Some([3 + p; 8]), t);
            }
            run_for(&mut b, &mut t, 3.0, &mut Vec::new());
            assert!(b.holding_for_arrival(), "{players}: sent before the list went out");
            b.client_sensed_by(Some([3; 8]), t);
            b.client_sensed_by(Some([3; 8]), t);
            run_for(&mut b, &mut t, 1.5, &mut Vec::new());
            assert!(b.holding_for_arrival(), "{players}: two seconds after the answer");
            run_for(&mut b, &mut t, 1.0, &mut Vec::new());
            assert_eq!(b.holding_for_arrival(), players == 2, "{players}: the second player has not answered");
            b.client_sensed_by(Some([4; 8]), t);
            run_for(&mut b, &mut t, 2.5, &mut Vec::new());
            assert!(!b.holding_for_arrival());
        }
    }

    /// Who answered and left does not answer for a player who is still loading.
    #[test]
    fn an_answer_leaves_with_its_player() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
        Arc::get_mut(&mut b.config).unwrap().arrival_cushion = Duration::from_secs(20);
        b.set_served_start(Some(25));
        let mut t = Instant::now();
        b.on_client_message(&join(3), 165, HOST, t);
        b.on_client_message(&join(4), 165, HOST, t);
        run_for(&mut b, &mut t, 3.0, &mut Vec::new());
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        b.set_reporter(Some([3; 8]));
        b.on_client_message(&slice_unnamed(26), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        b.client_sensed_by(Some([3; 8]), t);
        b.player_left([3; 8], t);
        b.teleport_finished(26, t);
        run_for(&mut b, &mut t, 5.0, &mut Vec::new());
        assert!(b.holding_for_arrival(), "the one who is left has not answered");
        b.set_reporter(Some([4; 8]));
        b.on_client_message(&slice(26), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        b.client_sensed_by(Some([4; 8]), t);
        run_for(&mut b, &mut t, 2.5, &mut Vec::new());
        assert!(!b.holding_for_arrival());
    }

    /// A film's slice set reports the empty-name hash: its list goes out on the report and is answered before the
    /// teleport is known to be finished. That answer counts; one from a player still in the old set does not.
    #[test]
    fn an_answer_before_the_move_is_finished_counts() {
        for (reported, seconds) in [(true, 2.5), (false, 19.0)] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
            Arc::get_mut(&mut b.config).unwrap().arrival_cushion = Duration::from_secs(20);
            b.set_served_start(Some(25));
            let mut t = Instant::now();
            b.on_client_message(&join(3), 165, HOST, t);
            b.set_reporter(Some([3; 8]));
            run_for(&mut b, &mut t, 3.0, &mut Vec::new());
            b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
            run_for(&mut b, &mut t, 0.5, &mut Vec::new());
            if reported {
                b.on_client_message(&slice_unnamed(26), 165, HOST, t);
            }
            run_for(&mut b, &mut t, 0.5, &mut Vec::new());
            b.client_sensed_by(Some([3; 8]), t);
            assert!(b.holding_for_arrival());
            b.teleport_finished(26, t);
            run_for(&mut b, &mut t, 1.5, &mut Vec::new());
            assert!(b.holding_for_arrival());
            run_for(&mut b, &mut t, seconds - 1.5, &mut Vec::new());
            assert_eq!(b.holding_for_arrival(), !reported);
        }
    }

    /// The subclass missions (#2082): content puts the film's phase in slice set 1 and the last fight back in 0. The way
    /// back ends two seconds after the player answered there, as every other move does; the unset record, which looks
    /// like slice set 0, is no arrival and leaves the cushion as it is.
    #[test]
    fn the_way_back_to_slice_set_0_after_a_film_ends_with_the_players_answer() {
        let in_0 = |target: u32, token: u8| {
            let mut b = vec![0u8; 0x220];
            for (at, v) in [(0xB8, 0), (0xBC, 0x811C_9DC5u32), (0x158, target), (0x15C, 0x811C_9DC5)] {
                b[at..at + 4].copy_from_slice(&v.to_le_bytes());
            }
            b[0x1F8] = token;
            ClientMessage::ClientAuthoritativeDataUpdate { struct_image: b }
        };
        for (activity, film, fight) in [
            (247u16, "phase_longshot_cinematic", "phase_longshot_kill"),
            (248, "phase_solarforge_cinematic", "phase_solarforge_kill"),
            (249, "attune_arc_cinematic_02a_phase", "unleash_arc_03_phase"),
        ] {
            for (report, seconds) in [(in_0(u32::MAX, 3), 2.5), (in_0(0, 0), 19.0)] {
                let (a, _) = profile_activity(activity);
                let slice = a.bubble_slices.iter().find(|(_, s)| **s == 0).map(|(h, _)| *h).expect("the region of slice set 0");
                let at = |index: u32, name: &str| SidecarMsg::Phase {
                    index,
                    name: Some(name.into()),
                    name_hash: Some(crate::incident_catalog::fnv1(name).into()),
                    slice_hash: Some(slice.into()),
                    region: None,
                };
                let shared = Arc::new(Mutex::new(Shared::default()));
                let mut b = bridge_of(&shared, false, false, a);
                Arc::get_mut(&mut b.config).unwrap().arrival_cushion = Duration::from_secs(20);
                b.set_served_start(Some(0));
                let mut t = Instant::now();
                b.on_client_message(&join(3), 165, HOST, t);
                b.set_reporter(Some([3; 8]));
                run_for(&mut b, &mut t, 3.0, &mut Vec::new());
                b.apply(at(1, film), t);
                assert_eq!(b.take_region_request(), Some(1), "{activity}: the film's own set");
                b.on_client_message(&slice_unnamed(1), 165, HOST, t);
                run_for(&mut b, &mut t, 0.5, &mut Vec::new());
                b.client_sensed_by(Some([3; 8]), t);
                b.teleport_finished(1, t);
                run_for(&mut b, &mut t, 2.5, &mut Vec::new());
                assert!(!b.holding_for_arrival(), "{activity}: the film plays");

                b.apply(at(2, fight), t);
                assert_eq!(b.take_region_request(), Some(0), "{activity}: back for the last fight");
                b.on_client_message(&report, 165, HOST, t);
                b.teleport_finished(0, t);
                run_for(&mut b, &mut t, 0.5, &mut Vec::new());
                b.client_sensed_by(Some([3; 8]), t);
                assert!(b.holding_for_arrival());
                run_for(&mut b, &mut t, seconds, &mut Vec::new());
                assert_eq!(b.holding_for_arrival(), seconds > 3.0, "{activity}: {seconds} s after the answer");
            }
        }
    }

    /// F37 (run agr3): the live host moved the client only within its bubble; a phase in another
    /// bubble waits for the client to walk there, with no teleport and no held clock.
    #[test]
    fn a_phase_in_another_bubble_is_walked_to_not_teleported() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
        b.set_served_start(Some(25));
        let mut t = Instant::now();
        b.on_client_message(&join(3), 165, HOST, t);
        run_for(&mut b, &mut t, 3.0, &mut Vec::new());
        b.on_client_message(&slice(8), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert_eq!(b.take_region_request(), None, "26 is in bubble 3, the client in bubble 1: no teleport");
        assert!(!b.holding_for_arrival(), "the scripts' clock runs on");
    }

    /// LAB (`D1_AH_SCRIPTS_FORCE_PHASE_TELEPORT`): the same phase in another bubble takes the host
    /// teleport path, and the script clock holds for the arrival.
    #[test]
    fn the_lab_knob_forces_the_teleport_to_a_phase_in_another_bubble() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
        Arc::get_mut(&mut b.config).expect("the test bridge holds the only config").force_phase_teleport = true;
        b.set_served_start(Some(25));
        let mut t = Instant::now();
        b.on_client_message(&join(3), 165, HOST, t);
        run_for(&mut b, &mut t, 3.0, &mut Vec::new());
        b.on_client_message(&slice(8), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert_eq!(b.take_region_request(), Some(26), "forced: the host asks for 26 across bubbles");
        assert!(b.holding_for_arrival(), "the script clock holds until the client arrives");
    }

    /// `D1_AH_SCRIPTS_HOST_MOVES`: the change named is made by the host; the same one in another world, or back, is walked.
    #[test]
    fn a_listed_phase_change_across_bubbles_is_the_hosts_move() {
        let (moves, bad) = parse_host_moves("moon_raid_1:0:32, x:1, :1:2,a:b:3");
        assert_eq!((moves, bad.len()), (vec![("moon_raid_1".to_string(), 0, 32)], 3));
        let asked = |world: Option<&str>, from: u32, to: u32| {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let profile = profile_reveal(true);
            let own = profile.activity.clone();
            let mut b = bridge_delayed(&shared, false, false, profile, Duration::ZERO);
            Arc::get_mut(&mut b.config).expect("the test bridge holds the only config").host_moves = vec![(world.map_or(own, str::to_owned), from, to)];
            b.set_served_start(Some(25));
            let mut t = Instant::now();
            b.on_client_message(&join(3), 165, HOST, t);
            run_for(&mut b, &mut t, 3.0, &mut Vec::new());
            b.on_client_message(&slice(8), 165, HOST, t);
            run_for(&mut b, &mut t, 0.5, &mut Vec::new());
            b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
            run_for(&mut b, &mut t, 0.5, &mut Vec::new());
            b.take_region_request()
        };
        assert_eq!(asked(None, 25, 26), Some(26), "the phase before ran in 25, whatever set the last report names (8)");
        assert_eq!(asked(None, 8, 26), None, "no phase ran in 8");
        assert_eq!(asked(None, 25, 8), None, "another phase's set");
        assert_eq!(asked(Some("another_world"), 25, 26), None);
    }

    /// D1_AH_SCRIPTS_INTRO_EXIT_MOVE (offline): the decision. A Stranger's Call (start 161) leaves
    /// for phase 1's 24 across bubbles; nothing else changes.
    #[test]
    fn the_intro_exit_move_is_only_the_first_move_out_of_the_start_slice_set() {
        assert!(intro_exit_move(true, 1, 161, Some(161), 24, false), "161 -> 24 after the intro");
        assert!(!intro_exit_move(false, 1, 161, Some(161), 24, false), "knob off: F37 stands");
        assert!(!intro_exit_move(true, 0, 161, Some(161), 24, false), "not before the intro's phase ends");
        assert!(!intro_exit_move(true, 2, 24, Some(161), 160, false), "24 -> 160 is walked (F37)");
        assert!(!intro_exit_move(true, 3, 160, Some(161), 64, false), "160 -> 64 is walked (F37)");
        assert!(!intro_exit_move(true, 1, 161, Some(161), 161, false), "already there");
        assert!(!intro_exit_move(true, 1, 161, None, 24, false), "no start slice set");
        assert!(!intro_exit_move(true, 1, 161, Some(161), 24, true), "the client walked out itself");
        assert!(!intro_exit_move(true, 1, 80, Some(80), 16, false), "Wolves' Gambit: a normal start is walked out of");
    }

    /// A udt 21 image whose TARGET record (+0x158) names `index` with `hash`.
    fn target(index: u32, hash: u32) -> ClientMessage {
        let mut struct_image = vec![0u8; 0x220];
        struct_image[0x158..0x15C].copy_from_slice(&index.to_le_bytes());
        struct_image[0x15C..0x160].copy_from_slice(&hash.to_le_bytes());
        ClientMessage::ClientAuthoritativeDataUpdate { struct_image }
    }

    /// Restoration's mission host bridge with `D1_AH_SCRIPTS_INTRO_EXIT_MOVE` on, as if it began in
    /// a cinematic's set: the second variant of its start 56 (57).
    fn intro_exit_bridge() -> (ScriptBridge, Instant) {
        let (mut b, t) = mission_host_bridge();
        Arc::get_mut(&mut b.config).expect("the test's config is not shared").intro_exit_move = true;
        let run = b.run.as_mut().unwrap();
        run.activity.start = Some(57);
        run.believed_slice = Some(57);
        (b, t)
    }

    /// Restoration starts in the normal set 56: phase 1 in 104 is walked to, the host never moves
    /// the client, whether or not a target was reported yet.
    #[test]
    fn a_player_in_a_normal_start_walks_out_of_it() {
        let (mut b, t) = mission_host_bridge();
        Arc::get_mut(&mut b.config).expect("the test's config is not shared").intro_exit_move = true;
        assert_eq!(b.run.as_ref().unwrap().activity.start, Some(56));
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.take_region_request(), None);
        assert_eq!(b.run.as_ref().unwrap().host_moved, None);
    }

    /// P11 (13 Dec hosted run): the client targeted 48 out of the start before phase 1 resolved
    /// to 104; the host does not teleport it. A Stranger's Call (no target report) still gets the move.
    #[test]
    fn a_player_who_walked_out_of_the_start_is_not_moved_by_the_intro_exit() {
        // (a) Restoration's areas from a cinematic start (57): the client targets 48, phase 1 runs in 104.
        let (mut b, t) = intro_exit_bridge();
        assert_eq!(b.run.as_ref().unwrap().activity.start, Some(57));
        // The join names the start (`target 0x38/0x811c9dc5`), then the player walks to 48.
        b.on_client_message(&target(57, 0x811C_9DC5), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().left_start_by_target, None);
        b.on_client_message(&target(48, 0x1234_5678), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().left_start_by_target, Some(48));
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.take_region_request(), None, "the walk path: no host move");
        assert_eq!(b.run.as_ref().unwrap().host_moved, None);
        // The empty-name hash on a real index is a real target (as `track_target_search`).
        let (mut b, t) = intro_exit_bridge();
        b.on_client_message(&target(57, 0x811C_9DC5), 165, HOST, t);
        b.on_client_message(&target(48, 0x811C_9DC5), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().left_start_by_target, Some(48));
        // Never cleared: the client targeting the start again, or another set, keeps it.
        b.on_client_message(&target(57, 0x1234_5678), 165, HOST, t);
        b.on_client_message(&target(64, 0x1234_5678), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().left_start_by_target, Some(48));
        // (b) no target report: the move after the intro.
        let (mut b, t) = intro_exit_bridge();
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.take_region_request(), Some(104), "the intro exit move");
        assert_eq!(b.run.as_ref().unwrap().host_moved, Some(104));
        // The start itself as the target is not leaving it.
        let (mut b, t) = intro_exit_bridge();
        b.on_client_message(&target(57, 0x1234_5678), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().left_start_by_target, None);
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.take_region_request(), Some(104));
    }

    /// Right after the join the TARGET record can still name the world the player came from: a
    /// target away from the start before the client ever named the start is not a walk.
    #[test]
    fn a_target_before_the_client_names_the_start_does_not_count_as_walking_out() {
        let (mut b, t) = intro_exit_bridge();
        b.on_client_message(&target(48, 0x1234_5678), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().left_start_by_target, None);
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.take_region_request(), Some(104), "the intro exit move stands");
    }

    /// With D1_AH_SCRIPTS_INTRO_EXIT_MOVE off nothing is tracked (and nothing is logged).
    #[test]
    fn the_walk_out_is_not_tracked_with_the_knob_off() {
        let (mut b, t) = mission_host_bridge();
        b.on_client_message(&target(56, 0x811C_9DC5), 165, HOST, t);
        b.on_client_message(&target(48, 0x1234_5678), 165, HOST, t);
        let run = b.run.as_ref().unwrap();
        assert!(!run.targeted_start);
        assert_eq!(run.left_start_by_target, None);
    }

    #[test]
    fn a_target_report_during_a_host_move_does_not_count_as_walking_out() {
        // (c)
        let (mut b, t) = intro_exit_bridge();
        b.on_client_message(&target(57, 0x811C_9DC5), 165, HOST, t);
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.run.as_ref().unwrap().host_moved, Some(104));
        b.on_client_message(&target(48, 0x1234_5678), 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().left_start_by_target, None);
    }

    #[test]
    fn an_invalid_target_does_not_count_as_walking_out() {
        // (d) hash 0, index 0x3FF, the empty-name hash on index 0, a message with no TARGET record.
        let (mut b, t) = intro_exit_bridge();
        b.on_client_message(&target(57, 0x811C_9DC5), 165, HOST, t);
        for msg in [target(48, 0), target(0x3FF, 0x1234_5678), target(0, 0x811C_9DC5), target(0, 0)] {
            b.on_client_message(&msg, 165, HOST, t);
            assert_eq!(b.run.as_ref().unwrap().left_start_by_target, None);
        }
        b.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: vec![0u8; 0x100] }, 165, HOST, t);
        assert_eq!(b.run.as_ref().unwrap().left_start_by_target, None);
        b.apply(phase_in(Some(104)), t);
        assert_eq!(b.take_region_request(), Some(104), "the move stands");
    }

    /// D1_AH_SCRIPTS_CINE_EXIT_MOVE (offline): Chamber of Night's phase 4 (R-JEBMVPW7): the host
    /// moved the client into the cinematic set 25 (bubble 3); phase 4 runs in 88 (bubble 11).
    #[test]
    fn the_cine_exit_move_leaves_only_a_cinematic_set_the_host_moved_the_client_to() {
        assert!(cine_exit_move(true, true, Some(25), 25, 88), "25 -> 88 after the Temple-door cinematic");
        assert!(!cine_exit_move(false, true, Some(25), 25, 88), "knob off: F37 stands");
        assert!(!cine_exit_move(true, true, None, 112, 24), "a plain host move (no hold entered there) stays a walk (F37)");
        assert!(!cine_exit_move(true, true, Some(112), 104, 96), "a set the client walked into stays a walk (F37)");
        assert!(!cine_exit_move(true, false, Some(26), 26, 88), "a cinematic-only activity (the reveal) keeps its hold");
        assert!(!cine_exit_move(true, true, Some(88), 88, 88), "already there");
    }

    /// Run cx180e (Chamber of Night, phase 3): 0.45 s after the host's move to 25, the client's
    /// udt 21 (a 12-byte update of its slice record) still named 24 and ended the move; phase 4 (88) then fell to F37 with the
    /// client in the black cinematic set. Only a report after the client reached the target is a
    /// walk out of it.
    #[test]
    fn a_report_of_the_set_being_left_does_not_end_the_host_move() {
        assert_eq!(host_move_report(Some(25), false, 24), MoveReport::Leaving, "cx180e: 24 before 25 is reached");
        assert_eq!(host_move_report(Some(25), false, 25), MoveReport::Reached);
        assert_eq!(host_move_report(Some(25), true, 25), MoveReport::Reached, "a repeated report");
        assert_eq!(host_move_report(Some(25), true, 104), MoveReport::Left, "walked out after arriving");
        assert_eq!(host_move_report(None, false, 24), MoveReport::Leaving, "no host move: nothing to end");
    }

    /// The arming of the cinematic exit (offline).
    #[test]
    fn the_cine_exit_arms_only_for_a_hold_in_the_moving_phase_set() {
        assert!(cine_arm(3, 4, Some(25), Some(25), Some(3), Some(3)), "Chamber of Night: phase 3 moved into 25 and held there");
        assert!(!cine_arm(3, 4, Some(24), Some(24), Some(1), Some(5)), "an earlier phase's move (intro exit to 24): the player stands there");
        assert!(!cine_arm(4, 4, Some(25), Some(25), Some(3), Some(3)), "already held: no new hold");
        assert!(!cine_arm(3, 4, Some(104), Some(112), Some(2), Some(2)), "the client is elsewhere");
        assert!(!cine_arm(3, 4, Some(25), None, None, Some(3)), "no host move");
        assert!(!cine_arm(3, 7, Some(25), Some(25), Some(3), Some(3)), "not the hold");
    }

    /// D1_AH_SCRIPTS_INTRO_EXIT_MOVE (offline): with the committed tables, A Stranger's Call's phase
    /// region hash names the intro variant 161; its public twin is 160. A Guardian Rises' 113 -> 112
    /// shares a bubble, so it was never walked and is unchanged.
    #[test]
    fn a_strangers_call_phase_two_has_a_public_twin_and_agr_stays_in_its_bubble() {
        let (a, worlds) = profile_activity(184);
        assert_eq!(a.start, Some(161));
        // 0xc3eb_d61c: the region hash slice-sets.tsv gives both 160 and 161 (content export).
        assert_eq!(a.region_of_phase(2, 0x1234, Some(0xc3eb_d61c)), Some(161), "the region hash alone names the private variant");
        assert_eq!(a.public_twins.get(&161), Some(&160));
        assert_eq!(worlds.public_twin("act_venus_m01_engineering", 161), Some(160));
        let (agr_here, agr_to) = (113u32, 112u32);
        assert_eq!(agr_here >> 3, agr_to >> 3, "113 and 112 share bubble 14: no walk, the existing move");
    }

    fn stamp_of(f: &[u8]) -> u32 {
        ((u64::from_be_bytes([0, 0, 0, f[1], f[2], f[3], f[4], f[5]]) >> 7) & 0xFFFF_FFFF) as u32
    }

    /// Run fg2f: its first full list went out at stamp 0 and was never answered. No frame is
    /// stamped 0: the first poll, right at the join, still stamps 1.
    #[test]
    fn no_frame_is_stamped_0() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let t = Instant::now();
        b.on_client_message(&join(1), 165, HOST, t);
        let first = b.sensor_due(t).expect("the full list at once");
        assert!(shared.lock().unwrap().frames[0].full);
        assert_eq!(stamp_of(&first), 1, "the stamp clock's 0 goes out as 1");
        let mut t = t;
        let mut wire = vec![first];
        run_for(&mut b, &mut t, 8.0, &mut wire);
        let stamps: Vec<u32> = wire.iter().map(|f| stamp_of(f)).collect();
        assert!(stamps.iter().all(|s| *s >= 1) && stamps.windows(2).all(|w| w[0] <= w[1]), "{stamps:?}");
    }

    /// Run fg2f: an unanswered first full list goes out again every `list_retry` (a fresh stamp
    /// each time) until the client's first udt 6, and the start cushion counts from that answer.
    #[test]
    fn an_unanswered_full_list_goes_out_again_and_the_start_waits_for_the_answer() {
        let fulls = |s: &Arc<Mutex<Shared>>| s.lock().unwrap().frames.iter().filter(|p| p.full).count();
        let started = |s: &Arc<Mutex<Shared>>| s.lock().unwrap().sent.iter().any(|m| matches!(m, HostMsg::Start));
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::from_secs(10));
        Arc::get_mut(&mut b.config).unwrap().list_retry = Some(Duration::from_secs(10));
        b.set_served_start(Some(25));
        let mut t = Instant::now();
        let mut wire = Vec::new();
        b.on_client_message(&join(2), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 1);
        run_for(&mut b, &mut t, 9.5, &mut wire);
        assert_eq!(fulls(&shared), 1, "not before 10 s");
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(fulls(&shared), 2, "no udt 6 in 10 s: the full list again");
        run_for(&mut b, &mut t, 10.0, &mut wire);
        assert_eq!(fulls(&shared), 3, "and again");
        let coded: Vec<u32> = wire.iter().filter(|f| f.len() == 11).map(|f| stamp_of(f)).collect();
        assert!(coded.len() == 3 && coded.windows(2).all(|w| w[0] < w[1]), "each with a fresh stamp: {coded:?}");
        // The client answers (fg2e: 11 s after its list): no more re-sends; the cushion counts.
        b.client_sensed(t);
        assert!(b.client_answered());
        let answered = t;
        run_for(&mut b, &mut t, 30.0, &mut wire);
        assert_eq!(fulls(&shared), 3, "answered: nothing more");
        assert!(!started(&shared), "60 s from the answer, not from the first list (+20 s)");
        while t < answered + Duration::from_secs(59) {
            run_for(&mut b, &mut t, 1.0, &mut wire);
        }
        assert!(!started(&shared));
        run_for(&mut b, &mut t, 2.0, &mut wire);
        assert!(started(&shared), "60 s after the client's first udt 6: it never reported the start slice set");

        // Never answered: five re-sends, then the cushion counts anyway.
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::from_secs(10));
        Arc::get_mut(&mut b.config).unwrap().list_retry = Some(Duration::from_secs(10));
        let mut t = Instant::now();
        b.on_client_message(&join(2), 165, HOST, t);
        run_for(&mut b, &mut t, 70.0, &mut Vec::new());
        assert_eq!(fulls(&shared), 1 + LIST_RETRIES as usize, "the first list and {LIST_RETRIES} re-sends");
        assert!(b.client_answered(), "taken as answered after the last");
        run_for(&mut b, &mut t, 30.0, &mut Vec::new());
        assert_eq!(fulls(&shared), 1 + LIST_RETRIES as usize, "no more");
        assert!(!started(&shared));
        run_for(&mut b, &mut t, 35.0, &mut Vec::new());
        assert!(started(&shared), "the cushion after the last re-send");
    }

    /// The start delay itself is for a client that reports the start slice set as its own; one that
    /// reports another set waits as long as one that reports none.
    #[test]
    fn a_client_in_the_start_slice_set_waits_one_start_delay() {
        let started = |s: &Arc<Mutex<Shared>>| s.lock().unwrap().sent.iter().any(|m| matches!(m, HostMsg::Start));
        let named = |region: u32| {
            let ClientMessage::ClientAuthoritativeDataUpdate { mut struct_image } = slice_unnamed(region) else { unreachable!() };
            struct_image[0xBC..0xC0].copy_from_slice(&0x1234_5678u32.to_le_bytes());
            ClientMessage::ClientAuthoritativeDataUpdate { struct_image }
        };
        // Set 0 has the empty name too; the target back at "none" with its token spent tells it from the unset record.
        let mut image = vec![0u8; 0x200];
        image[0xBC..0xC0].copy_from_slice(&0x811C_9DC5u32.to_le_bytes());
        image[0x158..0x15C].copy_from_slice(&0x3FFu32.to_le_bytes());
        image[0x1F8] = 1;
        let arrived_in_0 = ClientMessage::ClientAuthoritativeDataUpdate { struct_image: image };
        for (start, report, at_ten) in [
            (25, slice_unnamed(25), true),
            (25, slice_unnamed(24), false),
            (25, named(25), true),
            (25, named(24), false),
            (0, slice_unnamed(0), false), // what a client that is nowhere yet reports
            (0, arrived_in_0, true),
        ] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::from_secs(10));
            Arc::get_mut(&mut b.config).unwrap().list_retry = Some(Duration::from_secs(10));
            b.set_served_start(Some(start));
            let mut t = Instant::now();
            let mut wire = Vec::new();
            b.on_client_message(&join(2), 165, HOST, t);
            run_for(&mut b, &mut t, 0.25, &mut wire);
            b.on_client_message(&report, 165, HOST, t);
            b.client_sensed(t);
            run_for(&mut b, &mut t, 9.5, &mut wire);
            assert!(!started(&shared), "{report:?}: not before 10 s");
            run_for(&mut b, &mut t, 1.0, &mut wire);
            assert_eq!(started(&shared), at_ten, "{report:?} at 10 s");
            run_for(&mut b, &mut t, 50.0, &mut wire);
            assert!(started(&shared), "{report:?} at 60 s");
        }
    }

    /// The client's first udt 21 report with no udt 6 yet: the full list goes out once more, even
    /// with the timed re-send off; not when answered, and only once.
    #[test]
    fn the_first_slice_report_resends_an_unanswered_full_list_once() {
        let fulls = |s: &Arc<Mutex<Shared>>| s.lock().unwrap().frames.iter().filter(|p| p.full).count();
        let setup = || {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::from_secs(60));
            b.set_served_start(Some(25));
            (shared, b)
        };
        // Unanswered: one more full list on the report, none on the next.
        let (shared, mut b) = setup();
        assert!(b.config.list_retry.is_none());
        let mut t = Instant::now();
        let mut wire = Vec::new();
        b.on_client_message(&join(2), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 1);
        b.on_client_message(&slice_unnamed(0x3FF), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 1, "a report of no slice set (0x3FF) does not spend the re-send");
        b.on_client_message(&slice_unnamed(0), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 1, "nor does the first report of every game, set 0 without a name (lab, 25 Dec)");
        b.on_client_message(&slice_unnamed(25), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 2, "the report before any udt 6: the full list again");
        b.on_client_message(&slice_unnamed(25), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 2, "only once");
        // Answered first: the report asks for nothing.
        let (shared, mut b) = setup();
        let mut t = Instant::now();
        b.on_client_message(&join(2), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 1);
        b.client_sensed(t);
        b.on_client_message(&slice_unnamed(25), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 1, "answered: no re-send");
        // Another player who has not answered: in a fireteam nothing goes to everybody for it; alone it gets the list, once.
        b.set_reporter(Some([4; 8]));
        b.set_alone(false);
        b.on_client_message(&slice_unnamed(25), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 1, "the others are left alone");
        b.set_alone(true);
        b.set_reporter(Some([5; 8]));
        b.on_client_message(&slice_unnamed(25), 165, HOST, t);
        b.on_client_message(&slice_unnamed(25), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut wire);
        assert_eq!(fulls(&shared), 2, "its own answer counts, not the first player's");
    }

    /// A load longer than all the re-sends (lab, 25 Dec: 68 s, on the loading screen for good): the arrival still
    /// brings the full list, and the scripts wait for its answer.
    #[test]
    fn a_player_who_arrives_after_the_last_resend_still_gets_the_full_list() {
        let fulls = |s: &Arc<Mutex<Shared>>| s.lock().unwrap().frames.iter().filter(|p| p.full).count();
        let started = |s: &Arc<Mutex<Shared>>| s.lock().unwrap().sent.iter().any(|m| matches!(m, HostMsg::Start));
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::from_secs(10));
        Arc::get_mut(&mut b.config).unwrap().list_retry = Some(Duration::from_secs(10));
        b.set_served_start(Some(25));
        let mut t = Instant::now();
        b.on_client_message(&join(2), 165, HOST, t);
        b.on_client_message(&slice_unnamed(0), 165, HOST, t);
        run_for(&mut b, &mut t, 70.0, &mut Vec::new());
        let before = fulls(&shared);
        assert_eq!(before, 1 + LIST_RETRIES as usize, "every re-send is spent");
        b.on_client_message(&slice_unnamed(25), 165, HOST, t);
        run_for(&mut b, &mut t, 9.0, &mut Vec::new());
        assert_eq!(fulls(&shared), before + 1, "the list goes out on the arrival");
        run_for(&mut b, &mut t, 5.0, &mut Vec::new());
        assert_eq!(fulls(&shared), before + 2, "and again until it is answered");
        assert!(!started(&shared), "the scripts wait for the answer");
        b.client_sensed(t);
        run_for(&mut b, &mut t, 11.0, &mut Vec::new());
        assert!(started(&shared));
    }

    #[test]
    fn the_list_retry_knob_reads_seconds_and_0_turns_it_off() {
        assert_eq!(list_retry_from(None), Ok(Some(Duration::from_secs(10))));
        assert_eq!(list_retry_from(Some("0")), Ok(None));
        assert_eq!(list_retry_from(Some("15")), Ok(Some(Duration::from_secs(15))));
        assert!(list_retry_from(Some("-2")).unwrap_err().contains("D1_AH_SCRIPTS_LIST_RETRY"));
    }

    /// Run fg2i: the client launched 164 and a remap served 165 (`D1_AH_ACTIVITY_REMAP=164:165`).
    /// `activity_complete` completes 165 and the launched 164 for the player; the grant and the
    /// hand-off stay 165's. Without a remap only 165 is completed.
    #[test]
    fn a_remapped_launch_is_completed_too_and_the_grant_stays_the_served_activitys() {
        const AGR: u32 = 0x6E0D_AE89;
        for remapped in [Some(AGR), None, Some(0x6EAF_0959)] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
            b.set_served_start(Some(25));
            b.set_remapped_launch(remapped);
            let mut t = Instant::now();
            b.on_client_message(&join(5), 165, HOST, t);
            run_for(&mut b, &mut t, 3.0, &mut Vec::new());
            b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
            run_for(&mut b, &mut t, 0.5, &mut Vec::new());
            b.teleport_finished(26, t);
            run_for(&mut b, &mut t, 6.0, &mut Vec::new());
            b.on_client_message(&incident(891, None), 165, HOST, t);
            run_for(&mut b, &mut t, 1.0, &mut Vec::new());
            let s = shared.lock().unwrap();
            let done: Vec<u32> = s.completions.iter().map(|c| c.1).collect();
            assert_eq!(done, [0x6EAF_0959], "the served 165 is the one completion that moves field [6]");
            let asides: Vec<u32> = s.lifecycle.iter().filter(|l| l.0 == "aside").map(|l| l.1).collect();
            match remapped {
                Some(AGR) => assert_eq!(asides, [AGR], "the launched 164, aside (run fg2j)"),
                _ => assert!(asides.is_empty(), "no remap (or the launch is the served one): nothing aside"),
            }
            let kinds: Vec<&str> = s.lifecycle.iter().filter(|l| l.0 != "aside").map(|l| l.0).collect();
            assert_eq!(kinds, ["started", "ended"], "the join's start, the 8's end");
            assert_eq!(s.rewards.iter().map(|r| r.1).collect::<Vec<_>>(), [0x6EAF_0959], "the grant: 165 only");
            assert_eq!(s.hand_offs.iter().map(|h| (h.1, h.2)).collect::<Vec<_>>(), [(0x6EAF_0959, 0)], "the hand-off: 165 to the Tower");
        }
    }

    /// #1285: a join that serves a member of a launched playlist (the Weekly Story, a strike
    /// playlist) completes the member as served, the playlist aside, and grants the playlist's
    /// rewards; the hand-off stays the member's. A direct launch grants the member.
    #[test]
    fn a_launched_playlist_gets_the_grant_and_the_member_the_completion() {
        const PLAYLIST: u32 = 0x1234_5678;
        for playlist in [Some(PLAYLIST), None, Some(0x6EAF_0959)] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
            b.set_served_start(Some(25));
            b.set_launched_playlist(playlist);
            let mut t = Instant::now();
            b.on_client_message(&join(5), 165, HOST, t);
            run_for(&mut b, &mut t, 3.0, &mut Vec::new());
            b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
            run_for(&mut b, &mut t, 0.5, &mut Vec::new());
            b.teleport_finished(26, t);
            run_for(&mut b, &mut t, 6.0, &mut Vec::new());
            b.on_client_message(&incident(891, None), 165, HOST, t);
            run_for(&mut b, &mut t, 1.0, &mut Vec::new());
            let s = shared.lock().unwrap();
            assert_eq!(s.completions.iter().map(|c| c.1).collect::<Vec<_>>(), [0x6EAF_0959], "the served member is completed");
            let asides: Vec<u32> = s.lifecycle.iter().filter(|l| l.0 == "aside").map(|l| l.1).collect();
            let want = if playlist == Some(PLAYLIST) { PLAYLIST } else { 0x6EAF_0959 };
            assert_eq!(asides, if want == PLAYLIST { vec![PLAYLIST] } else { vec![] }, "the playlist aside");
            assert_eq!(s.rewards.iter().map(|r| r.1).collect::<Vec<_>>(), [want], "the grant");
            assert_eq!(s.hand_offs.iter().map(|h| (h.1, h.2)).collect::<Vec<_>>(), [(0x6EAF_0959, 0)], "the hand-off stays the member's");
        }
    }

    #[test]
    fn the_arrival_cushion_knob_reads_seconds() {
        assert_eq!(arrival_cushion_from(None), Ok(Duration::from_secs(20)), "a 20 s stand-in by default");
        assert_eq!(arrival_cushion_from(Some("0")), Ok(Duration::ZERO));
        assert!(arrival_cushion_from(Some("x")).unwrap_err().contains("D1_AH_SCRIPTS_ARRIVAL_CUSHION"));
    }

    /// The step schedule's list when /6/1 plays (`cine_reveal-play-1.txt`).
    fn play_1_list() -> Vec<(RowKey, Row)> {
        let text = std::fs::read_to_string(fixtures().join("mission/cine_reveal-play-1.txt")).unwrap();
        let p = crate::sensor_list::params_for_list(&lab_base(), GROUP, -1, &text).unwrap();
        p.clients.iter().map(Row::from_client).collect()
    }

    /// Slice set 26's generated list has /6/1, and the world's list plus it is the step schedule's
    /// move-26 list record for record (22): the same records and flags, and the same values but
    /// the two cinematics' (move-26 serves /6/0 done and /6/1 idle; ours carry the script's).
    #[test]
    fn slice_set_26s_list_is_the_move_26_list_record_for_record() {
        let reveal = profile_reveal(true);
        let tower = RowKey { group: CINE, kind: 6, index: 1 };
        assert!(reveal.slice_rows[&26].iter().any(|(k, _)| *k == tower), "the generated list of 26 names /6/1");
        assert!(!reveal.rows.iter().any(|(k, _)| *k == tower), "the start's list does not");
        let ours = reveal.slice_list(26).unwrap();
        let theirs = move_26_list();
        assert_eq!(theirs.len(), 22);
        let sorted = |v: &[(RowKey, Row)]| {
            let mut v: Vec<(RowKey, bool, bool)> = v.iter().map(|(k, r)| (*k, r.has_a, r.has_b)).collect();
            v.sort();
            v
        };
        assert_eq!(sorted(&ours), sorted(&theirs), "the same records with the same flags");
        for (k, r) in &theirs {
            let mine = &ours.iter().find(|(m, _)| m == k).unwrap().1;
            if *k == (RowKey { group: CINE, kind: 6, index: 0 }) {
                assert_eq!(cinematic_of_row(r), Some((0, 4, 0)), "move-26 serves /6/0 done");
                assert_eq!(cinematic_of_row(mine), Some((0, 1, 0)), "the world's /6/0 idle; the scripts set it");
            } else {
                assert_eq!(mine, r, "{k}: the same value, /6/1's from the step schedule's move-26 list");
            }
        }
        assert_eq!(reveal.slice_list(25).map(|l| l.len()), Some(21), "25 adds nothing to the world's list");
        // Without the step schedule's lists /6/1 has no served value: the fg2d case.
        let bare = profile_reveal(false);
        assert!(bare.served_value(&tower).is_none());
        assert_eq!(reveal.slice_list(99), None);
    }

    /// The forwarder and the recording, both (the reveal test).
    struct Forwarding(crate::reward_forward::GrantForwarder, Arc<Mutex<Shared>>);
    impl ActivityRewards for Forwarding {
        fn grant_activity_rewards(&mut self, c: &CharacterRef, hash: u32, outcome: &ActivityOutcome) -> Result<(), String> {
            RecordingRewards(self.1.clone()).grant_activity_rewards(c, hash, outcome)?;
            self.0.grant_activity_rewards(c, hash, outcome)
        }
        fn activity_hand_off(&mut self, c: &CharacterRef, from: u32, index: u16, hash: u32) -> Result<(), String> {
            RecordingRewards(self.1.clone()).activity_hand_off(c, from, index, hash)?;
            self.0.activity_hand_off(c, from, index, hash)
        }
        fn activity_completed(&mut self, c: &CharacterRef, hash: u32) -> Result<(), String> {
            RecordingRewards(self.1.clone()).activity_completed(c, hash)?;
            self.0.activity_completed(c, hash)
        }
        fn activity_started(&mut self, c: &CharacterRef, hash: u32) -> Result<(), String> {
            RecordingRewards(self.1.clone()).activity_started(c, hash)?;
            self.0.activity_started(c, hash)
        }
        fn activity_ended(&mut self, c: &CharacterRef, hash: u32) -> Result<(), String> {
            RecordingRewards(self.1.clone()).activity_ended(c, hash)?;
            self.0.activity_ended(c, hash)
        }
    }

    /// Every connection runs the activity framework for its own player only, and the client that opens a chest is the only one to
    /// report it. Two connections of one shared instance: whoever opens it, and on whichever connection the report comes in, each
    /// player is paid, once a week.
    #[test]
    fn a_chest_one_member_opens_pays_the_player_of_every_connection() {
        use crate::activity_driver::{character_id, RunDriver};
        use crate::encounter_framework::{ActivityLibrary, Effect};
        use crate::shared_scripts::{ScriptHandle, SharedScripts};
        const MISSION: u64 = 0xD1A0_0000_0000_7EB9; // synthetic id
        let lib = ActivityLibrary::load(&ActivityLibrary::default_dir()).expect("the committed activity library");
        let def = lib.activities.iter().find(|a| a.id == "raid-vault-of-glass").cloned().expect("the Vault of Glass definition");
        let shared = Arc::new(Mutex::new(Shared::default()));
        let reg = SharedScripts::new();
        let make = || {
            let mut b = bridge(&shared, false);
            b.set_public_incidents(true);
            b.set_chests(lib.chest_incidents());
            b
        };
        let members: [ScriptHandle; 2] = [reg.join(MISSION, make), reg.join(MISSION, || panic!("the instance already has its bridge"))];
        let store = Arc::new(crate::checkpoints::MemoryCheckpointStore::new());
        let mut t = Instant::now();
        let mut runs = Vec::new();
        for (h, n) in members.iter().zip([7u8, 8]) {
            h.on_client_message(&join(n), 165, MISSION, t);
            // As state.rs starts it: this connection's own joins, and the store everybody shares.
            let me = CharacterRef { identity: vec![n; 0x28] };
            runs.push((RunDriver::start(&lib, store.clone(), None, def.activity_hashes[0], std::slice::from_ref(&me), true, 1_000).unwrap().0, character_id(&me)));
        }
        // What each connection's run makes of what its handle has for it.
        let mut hear = |t: Instant| -> Vec<Vec<Effect>> {
            members.iter().for_each(|h| drop(h.sensor_due(t)));
            members.iter().zip(&mut runs).map(|(h, (run, _))| h.take_framework_events().into_iter().flat_map(|e| run.feed(e)).collect()).collect()
        };
        let who = [7u8, 8].map(|n| character_id(&CharacterRef { identity: vec![n; 0x28] }));
        let paid = |c: &crate::encounter_framework::ChestDef| {
            let items = crate::encounter_framework::paid_in(&c.rewards, def.activity_hashes[0]);
            who.map(|character| vec![Effect::Rewards { character, encounter: c.id.clone(), items: items.clone() }]).to_vec()
        };
        let locked = |c: &crate::encounter_framework::ChestDef| who.map(|character| vec![Effect::RewardsLocked { character, encounter: c.id.clone() }]).to_vec();
        assert!(hear(t).iter().all(Vec::is_empty));
        // The second member opens one; then the first one does as well.
        members[1].on_client_message(&incident(def.chests[0].incident, None), 165, MISSION, t);
        assert_eq!(hear(t), paid(&def.chests[0]));
        members[0].on_client_message(&incident(def.chests[0].incident, None), 165, MISSION, t);
        assert_eq!(hear(t), locked(&def.chests[0]));
        // Another chest's report comes in on a public area's connection.
        assert!(interaction_links().deliver_incidents(MISSION, &image_of(incident(def.chests[1].incident, None)), None));
        t += Duration::from_secs(1);
        assert_eq!(hear(t), paid(&def.chests[1]));
        members[0].on_client_message(&incident(1851, None), 165, MISSION, t);
        assert!(hear(t).iter().all(Vec::is_empty), "an orb, a material: no chest");
    }

    /// An area the game gives up (udt 32), by leaving it or by a film's end that moves it inside the area, is granted
    /// again shortly after, wherever the game is by then, alone or with another member.
    #[test]
    fn an_area_given_up_by_a_move_inside_it_is_granted_again() {
        use crate::shared_scripts::SharedScripts;
        let gave_up = |area: u8| ClientMessage::Other { user_defined_type: 32, struct_image: vec![area, 0, 0, 0] };
        for members in 1..=2u8 {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let reg = SharedScripts::new();
            let handles: Vec<_> = (0..members).map(|_| reg.join(HOST, || bridge(&shared, false))).collect();
            let mut t = Instant::now();
            for (h, n) in handles.iter().zip(7..) {
                h.on_client_message(&join(n), 165, HOST, t);
            }
            let mut step = |msgs: &[ClientMessage], ticks: u32| {
                for m in msgs {
                    handles[0].on_client_message(m, 165, HOST, t);
                }
                for _ in 0..ticks {
                    t += Duration::from_millis(250);
                    handles.iter().for_each(|h| drop(h.sensor_due(t)));
                }
                // The newest table sent: the sequence numbers of areas 3 (slice sets 24-31) and 4.
                let s = shared.lock().unwrap();
                let table = s.frames.iter().rev().find_map(|p| p.authority.clone()).expect("a table was sent");
                [3, 4].map(|area| u16::from_le_bytes([table.image[4 + 12 * area + 8], table.image[4 + 12 * area + 9]]))
            };
            let first = step(&[slice(25)], 8);
            let back = |times: u16| [first[0] + times, first[1]];
            assert_eq!(step(&[slice(26)], 8), first, "nothing given up");
            // Vault of Glass, 24 Dec: an area left and come back to stayed silent unless granted again.
            assert_eq!(step(&[gave_up(3), slice(33)], 1), first, "area 3 left for area 4: not at once");
            assert_eq!(step(&[], 1), back(1), "and not only when it is back, {members} member(s)");
            assert_eq!(step(&[slice(26)], 8), back(1), "its return adds nothing");
            assert_eq!(step(&[gave_up(3), gave_up(5), slice(0x3FF), slice(26)], 8), back(2), "a move inside it, {members} member(s)");
            assert_eq!(step(&[gave_up(3), gave_up(3)], 8), back(3), "once for two reports together");
            assert_eq!(step(&[slice(25)], 8), back(3), "later tables keep it");
        }
    }

    /// King's Fall, 28 Dec: the Guardian left Golgoroth's arena, the game put it back into the set it was in, and the screen
    /// stayed black: no list came after that load.
    #[test]
    fn a_game_that_loads_its_slice_set_again_by_itself_gets_the_full_list_again() {
        use crate::shared_scripts::SharedScripts;
        for members in [1usize, 2] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let reg = SharedScripts::new();
            let handles: Vec<_> = (0..members).map(|_| reg.join(HOST, || bridge(&shared, false))).collect();
            let mut t = Instant::now();
            for (h, n) in handles.iter().zip(7..) {
                h.on_client_message(&join(n), 165, HOST, t);
                h.on_client_message(&slice(25), 165, HOST, t);
            }
            // The full lists that go out in two seconds after what the last member's game reports, and the frames each member gets.
            let mut step = |sets: &[u32]| {
                let fulls = || shared.lock().unwrap().frames.iter().filter(|p| p.full).count();
                let before = fulls();
                for set in sets {
                    handles[members - 1].on_client_message(&slice(*set), 165, HOST, t);
                }
                let mut got = vec![0; members];
                for _ in 0..8 {
                    t += Duration::from_millis(250);
                    handles.iter().zip(&mut got).for_each(|(h, n)| *n += h.sensor_due(t).into_iter().count());
                }
                (fulls() - before, got)
            };
            (0..2).for_each(|_| drop(step(&[25])));
            handles.iter().for_each(|h| h.client_sensed(Instant::now()));
            (0..4).for_each(|_| drop(step(&[])));
            let none = step(&[]);
            assert_eq!(none.0, 0, "{members}: nothing is due");
            assert_eq!(step(&[25]).0, 0, "{members}: the same report again");
            assert_eq!(step(&[0x3FF]).0, 0, "{members}: it loads");
            let back = step(&[25]);
            assert_eq!(back.0, 1, "{members}: back in the same set");
            if members == 2 {
                assert_eq!(back.1[0], none.1[0], "the other member gets nothing more");
            }
            assert_eq!(step(&[25]).0, 0, "{members}: once");
            assert_eq!(step(&[0x3FF, 25, 0x3FF, 25]).0, 1, "{members}: one list for two loads at once");
        }
        // A wipe sends its lists itself.
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        assert!(rig.b.wipe.is_some());
        rig.b.set_alone(true);
        rig.b.member_entered(0, 56, 56);
        assert!(!rig.b.rows.full_wanted());
    }

    /// Stream O3 (integration review, finding 9): two connections of one shared instance share one
    /// bridge. One sidecar runs; either member's reports drive the one script; every frame, region
    /// request and completion envelope reaches both; and the results pay each member once.
    #[test]
    fn a_shared_instance_runs_one_script_for_both_members_and_pays_each_once() {
        use crate::shared_scripts::{ScriptHandle, SharedScripts};
        fn step(a: &ScriptHandle, b: &ScriptHandle, t: &mut Instant, secs: f32, fa: &mut Vec<Vec<u8>>, fb: &mut Vec<Vec<u8>>) {
            let end = *t + Duration::from_secs_f32(secs);
            while *t < end {
                *t += Duration::from_millis(250);
                fa.extend(a.sensor_due(*t));
                fb.extend(b.sensor_due(*t));
            }
        }
        let shared = Arc::new(Mutex::new(Shared::default()));
        let reg = SharedScripts::new();
        let a = reg.join(HOST, || bridge(&shared, false));
        let b = reg.join(HOST, || panic!("the instance already has its bridge"));
        assert!(a.same_bridge(&b));
        assert_eq!((a.members(), reg.len()), (2, 1));
        let other = reg.join(HOST + 1, || bridge(&shared, false));
        assert!(!other.same_bridge(&a), "another instance has its own");
        drop(other);
        let mut t = Instant::now();
        let (mut fa, mut fb) = (Vec::new(), Vec::new());
        a.on_client_message(&join(7), 165, HOST, t);
        b.on_client_message(&join(8), 165, HOST, t);
        step(&a, &b, &mut t, 0.75, &mut fa, &mut fb);
        assert_eq!((a.take_region_request(), b.take_region_request()), (Some(25), Some(25)), "both members are moved");
        a.on_client_message(&slice(25), 165, HOST, t);
        step(&a, &b, &mut t, 3.0, &mut fa, &mut fb);
        // Member B's game reaches the area later: the full list, with the lifetime as it stands, for B alone.
        // Its first report, set 0 without a name, comes while it still loads and does not spend that list.
        let fulls = || shared.lock().unwrap().frames.iter().filter(|p| p.full).count();
        let before = fulls();
        b.on_client_message(&slice_unnamed(0), 165, HOST, t);
        step(&a, &b, &mut t, 0.5, &mut fa, &mut fb);
        assert_eq!(fulls(), before, "still loading");
        b.on_client_message(&slice(25), 165, HOST, t);
        let (na, nb) = (fa.len(), fb.len());
        step(&a, &b, &mut t, 0.5, &mut fa, &mut fb);
        assert_eq!((fa.len() - na, fb.len() - nb), (0, 1), "the late member's own list");
        fb.pop();
        let late = shared.lock().unwrap().frames.last().cloned().unwrap();
        assert!(late.full && lifetime_of(&late).is_some_and(|v| v > 0), "{late:?}");
        // Member B finishes the first cinematic: the one script moves on for both.
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        step(&a, &b, &mut t, 0.5, &mut fa, &mut fb);
        assert_eq!((a.take_region_request(), b.take_region_request()), (Some(26), Some(26)));
        b.on_client_message(&slice(26), 165, HOST, t);
        step(&a, &b, &mut t, 4.5, &mut fa, &mut fb);
        assert!(a.take_incident().is_some() && b.take_incident().is_some(), "each member gets the completion envelope");
        assert_eq!((a.take_incident(), b.take_incident()), (None, None), "once");
        a.on_client_message(&incident(891, None), 165, HOST, t);
        step(&a, &b, &mut t, 1.0, &mut fa, &mut fb);
        let s = shared.lock().unwrap();
        assert_eq!(s.launches, 1, "one sidecar for the instance");
        assert!(!fa.is_empty());
        // The codec stand-in writes the entry count after the header: none is a frame of authority alone.
        let is_grant = |f: &Vec<u8>| f.len() == 11 && f[6] == 0;
        assert!(fa.iter().any(is_grant) && !fb.iter().any(is_grant), "only the first member is granted the world");
        assert!(s.frames.iter().all(|p| !p.full || p.authority.is_none()), "no shared list carries the grant");
        fa.retain(|f| !is_grant(f));
        assert_eq!(fa, fb, "both clients are sent the same rows");
        let mut seq: Vec<i8> = s.frames.iter().filter_map(lifetime_of).collect();
        seq.dedup();
        assert_eq!(seq, [0, 1, 4, 6, 8]);
        let mut paid: Vec<u8> = s.rewards.iter().map(|r| r.0.identity[0]).collect();
        paid.sort_unstable();
        assert_eq!(paid, [7, 8], "each member paid once");
        assert!(s.rewards.iter().all(|r| r.2 == ActivityOutcome::Completed));
        drop(s);
        drop(a);
        assert_eq!(b.members(), 1);
        drop(b);
        assert!(reg.is_empty(), "the bridge goes with its last member");
    }

    #[test]
    fn stand_in_rows_never_reach_the_wire() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_with(&shared, false, true, CINE_LINE);
        let mut t = Instant::now();
        b.on_client_message(&join(6), 165, HOST, t);
        b.on_client_message(&slice(25), 165, HOST, t);
        run_for(&mut b, &mut t, 3.5, &mut Vec::new());
        let s = shared.lock().unwrap();
        let deltas: Vec<&FramePlan> = s.frames.iter().filter(|p| !p.full).collect();
        assert!(!deltas.is_empty());
        assert!(deltas.iter().all(|p| p.entries.iter().all(|(k, _)| k.kind == 0x10)), "only the lifetime");
        let mut seq: Vec<i8> = s.frames.iter().filter_map(lifetime_of).collect();
        seq.dedup();
        assert_eq!(seq, [0, 1, 4]);
    }

    #[test]
    fn incidents_translate_through_the_catalogue() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        shared.lock().unwrap().sent.clear();
        b.on_client_message(&incident(3403, Some((0x992B_B471, 0x1D, 34))), 165, HOST, t);
        b.on_client_message(&incident(566, None), 165, HOST, t);
        b.on_client_message(&incident(2079, None), 165, HOST, t);
        b.on_client_message(&incident(2899, None), 165, HOST, t);
        b.on_client_message(&incident(1726, Some((CINE, 6, 1))), 165, HOST, t);
        b.on_client_message(&incident(891, None), 165, HOST, t);
        b.on_client_message(&incident(77777, None), 165, HOST, t);
        let s = shared.lock().unwrap();
        let key = "0101010101010101".to_string();
        assert_eq!(
            s.sent,
            vec![
                HostMsg::Trigger { bundle: 0x992B_B471, type_index: 34, key: None },
                HostMsg::PlayerSpawned { key: key.clone() },
                HostMsg::PlayerDied { key: key.clone() },
                HostMsg::Incident { id: 2899, name_hash: 0xBD1F_B418, key: None },
                HostMsg::CinematicSkipped { bundle: CINE, type_index: 1, key },
            ],
            "891 with no row and no cinematic playing, and an id outside the catalogue, are not passed on"
        );
    }

    /// Starts the synthetic cinematic activity and runs to the first cinematic's playing hold.
    fn skip_bridge(skip_stop: bool) -> (ScriptBridge, Arc<Mutex<Shared>>, Instant) {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_skip_stop(skip_stop);
        let mut t = Instant::now();
        let mut wire = Vec::new();
        b.on_client_message(&join(7), 165, HOST, t);
        run_for(&mut b, &mut t, 0.75, &mut wire);
        assert_eq!(b.take_region_request(), Some(25));
        b.on_client_message(&slice(25), 165, HOST, t);
        run_for(&mut b, &mut t, 3.0, &mut wire);
        assert_eq!(cinematic_of_row(b.rows().get(&RowKey { group: CINE, kind: 6, index: 0 }).unwrap()).map(|c| (c.1, c.2)), Some((2, 1)), "playing");
        (b, shared, t)
    }

    fn cine_state(b: &ScriptBridge) -> Option<(u32, u8)> {
        cinematic_of_row(b.rows().get(&RowKey { group: CINE, kind: 6, index: 0 }).unwrap()).map(|c| (c.1, c.2))
    }

    fn skip_msgs(shared: &Arc<Mutex<Shared>>) -> (usize, usize) {
        let s = shared.lock().unwrap();
        (
            s.sent.iter().filter(|m| matches!(m, HostMsg::CinematicSkipped { .. })).count(),
            s.sent.iter().filter(|m| matches!(m, HostMsg::CinematicFinished { .. })).count(),
        )
    }

    /// `D1_AH_SCRIPTS_SKIP_STOP`: the stop row goes out first; the scripts move on at the 891.
    #[test]
    fn a_skipped_cinematic_is_stopped_for_the_client_before_the_scripts_move_on() {
        let (mut b, shared, mut t) = skip_bridge(true);
        let mut wire = Vec::new();
        b.on_client_message(&incident(1726, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.3, &mut wire);
        assert_eq!(cine_state(&b), Some((3, 0)), "counter + 1, playing 0");
        assert!(cinematic_of(shared.lock().unwrap().frames.last().unwrap(), 0).is_some_and(|c| (c.1, c.2) == (3, 0)), "in the next delta");
        assert_eq!(skip_msgs(&shared), (0, 0), "the scripts wait");
        assert_eq!(b.take_region_request(), None);
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(skip_msgs(&shared), (1, 0), "the scripts see the skip, as without the knob");
        assert_eq!(b.take_region_request(), Some(26), "the phase moves on");
    }

    #[test]
    fn an_unnamed_891_after_a_skip_uses_the_held_row() {
        let (mut b, shared, mut t) = skip_bridge(true);
        let mut wire = Vec::new();
        b.on_client_message(&incident(1726, Some((CINE, 6, 0))), 165, HOST, t);
        // A second skip while one is held is ignored.
        b.on_client_message(&incident(1726, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.3, &mut wire);
        b.on_client_message(&incident(891, None), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(skip_msgs(&shared), (1, 0));
        assert_eq!(b.take_region_request(), Some(26));
    }

    /// With two players the skip goes to the scripts at once (the sidecar counts per player), and
    /// the shared stop row is not written on the first skip.
    #[test]
    fn with_two_players_a_skip_is_not_held() {
        let (mut b, shared, t) = skip_bridge(true);
        b.on_client_message(&join(8), 165, HOST, t);
        assert_eq!(b.players.len(), 2);
        b.on_client_message(&incident(1726, Some((CINE, 6, 0))), 165, HOST, t);
        assert_eq!(skip_msgs(&shared), (1, 0));
        assert_eq!(cine_state(&b), Some((2, 1)), "the row is not stopped by one player's skip");
    }

    /// A relist in the poll that holds a skip does not drop the stop row's delta.
    #[test]
    fn a_relist_while_a_skip_is_held_still_sends_the_stop_row() {
        let (mut b, shared, mut t) = skip_bridge(true);
        b.on_client_message(&incident(1726, Some((CINE, 6, 0))), 165, HOST, t);
        let key = b.run.as_ref().unwrap().skip_key().expect("held");
        // The new list is another slice set's: it does not name the cinematic row.
        let list: Vec<(RowKey, Row)> = b.rows.rows().filter(|(k, _)| **k != key && k.kind != 0x10).map(|(k, r)| (*k, r.clone())).collect();
        assert!(!list.iter().any(|(k, _)| *k == key));
        let skip_key = b.run.as_ref().unwrap().skip_key();
        relist_rows(&mut b.rows, skip_key, list, &[]);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        let s = shared.lock().unwrap();
        let carried = s.frames.iter().rev().find_map(|p| p.entries.iter().find(|(k, _)| *k == key).map(|(_, r)| cinematic_of_row(r)));
        assert_eq!(carried.flatten().map(|c| (c.1, c.2)), Some((3, 0)), "a frame after the relist carries the stop (counter + 1, playing 0)");
    }

    #[test]
    fn a_skip_with_no_891_moves_the_scripts_on_after_the_wait() {
        let (mut b, shared, mut t) = skip_bridge(true);
        let mut wire = Vec::new();
        b.on_client_message(&incident(1726, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 4.0, &mut wire);
        assert_eq!(skip_msgs(&shared), (0, 0), "still waiting");
        run_for(&mut b, &mut t, 1.5, &mut wire);
        assert_eq!(skip_msgs(&shared), (1, 0), "the skip goes to the scripts");
        assert_eq!(b.take_region_request(), Some(26));
    }

    #[test]
    fn with_the_knob_off_a_skip_goes_straight_to_the_scripts() {
        let (mut b, shared, mut t) = skip_bridge(false);
        b.on_client_message(&incident(1726, Some((CINE, 6, 0))), 165, HOST, t);
        assert_eq!(skip_msgs(&shared), (1, 0));
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert_eq!(b.take_region_request(), Some(26));
    }

    #[test]
    fn activity_complete_without_manifest_hashes_is_not_sent() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_with(&shared, false, false, BARE_LINE);
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, HOST, t);
        b.on_client_message(&slice(25), 165, HOST, t);
        run_for(&mut b, &mut t, 3.5, &mut Vec::new());
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        b.on_client_message(&slice(26), 165, HOST, t);
        run_for(&mut b, &mut t, 5.0, &mut Vec::new());
        assert!(shared.lock().unwrap().frames.iter().any(|p| cinematic_of(p, 1).is_some_and(|c| c.2 == 1)), "the scripts reached completion");
        assert_eq!(b.take_incident(), None);
        assert!(shared.lock().unwrap().bodies.is_empty());
    }

    #[test]
    fn a_gameplay_activity_ends_on_7_and_sends_all_five_incidents() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_with(&shared, false, false, GAMEPLAY_LINE);
        let mut t = Instant::now();
        b.on_client_message(&join(9), 165, HOST, t);
        b.on_client_message(&slice(25), 165, HOST, t);
        run_for(&mut b, &mut t, 3.5, &mut Vec::new());
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        b.on_client_message(&slice(26), 165, HOST, t);
        run_for(&mut b, &mut t, 5.0, &mut Vec::new());
        let envelope = b.take_incident().expect("the completion envelope");
        let u32_at_e = |at: usize| u32::from_le_bytes(envelope[at..at + 4].try_into().unwrap());
        assert_eq!([u32_at_e(0), u32_at_e(4), u32_at_e(8), u32_at_e(12), u32_at_e(16), u32_at_e(20)], [5, 965, 3235, 2937, 2009, 614]);
        b.on_client_message(&incident(891, None), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        let s = shared.lock().unwrap();
        let mut seq: Vec<i8> = s.frames.iter().filter_map(lifetime_of).collect();
        seq.dedup();
        // The phase move to 26 begins with no cinematic playing, so a gameplay activity leaves the
        // cinematic hold there (F35, live A Guardian Rises: 4 → 3 as its intro phase ended).
        assert_eq!(seq, [0, 1, 4, 3, 6, 7], "gameplay: the hold ends with its phase; results 6, then the post-game 7");
        assert_eq!(&s.bodies[0].1[0x68..0x70], [1, 0, 0, 0, 1, 0, 0, 0], "completion counters 1, 1");
    }

    /// The `active_bundles` sent so far: (bundles, passed).
    fn areas_sent(shared: &Arc<Mutex<Shared>>) -> Vec<(Vec<u32>, Vec<u32>)> {
        let sent = shared.lock().unwrap().sent.clone();
        sent.into_iter().filter_map(|m| match m { HostMsg::ActiveBundles { bundles, passed } => Some((bundles, passed)), _ => None }).collect()
    }

    /// A started run of `players` members whose slice sets 25 to 28 load these bundles.
    fn split_run(shared: &Arc<Mutex<Shared>>, players: u8) -> (ScriptBridge, Instant, Vec<[u8; 8]>) {
        let mut b = bridge(shared, false);
        let mut t = Instant::now();
        for n in 1..=players {
            b.on_client_message(&join(n), 165, HOST, t);
        }
        b.run.as_mut().unwrap().activity.slice_groups =
            HashMap::from([(25, vec![10, 11]), (26, vec![20]), (27, vec![30]), (28, vec![10, 40])]);
        // the run starts in slice set 25
        b.run.as_mut().unwrap().believed_slice = Some(25);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        let keys = b.players.iter().map(|c| player_key_bytes(c).unwrap()).collect();
        (b, t, keys)
    }

    /// What a player's report of `region` leaves the scripts with: the newest (bundles, passed).
    fn report(shared: &Arc<Mutex<Shared>>, b: &mut ScriptBridge, who: [u8; 8], region: u32, t: Instant) -> (Vec<u32>, Vec<u32>) {
        b.set_reporter(Some(who));
        b.on_client_message(&slice(region), 165, HOST, t);
        areas_sent(shared).pop().unwrap()
    }

    #[test]
    fn a_lone_player_gets_each_slice_sets_bundles_as_before() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, t, _) = split_run(&shared, 1);
        // 29 loads nothing: the set before stays. The bundles are what a host that took the last report alone sent.
        for region in [25, 25, 26, 29, 26, 25, 26] {
            b.on_client_message(&slice(region), 165, HOST, t);
        }
        let want = [
            (vec![10, 11], vec![10, 11]),
            (vec![20], vec![10, 11, 20]),
            (vec![10, 11], vec![10, 11]),
            (vec![20], vec![10, 11, 20]),
        ];
        assert_eq!(areas_sent(&shared), want);
    }

    #[test]
    fn passed_is_what_every_player_is_in_or_beyond() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, t, k) = split_run(&shared, 2);
        assert_eq!(areas_sent(&shared), [(vec![10, 11], vec![10, 11])], "the start is everybody's");
        // One looks into 26 and walks back, then the other walks in: nothing of 26 is passed.
        assert_eq!(report(&shared, &mut b, k[0], 26, t), (vec![20, 10, 11], vec![10, 11]));
        assert_eq!(report(&shared, &mut b, k[0], 25, t), (vec![10, 11], vec![10, 11]));
        assert_eq!(report(&shared, &mut b, k[1], 26, t), (vec![20, 10, 11], vec![10, 11]));
        // The first goes in again: passed. And back out: not any more.
        assert_eq!(report(&shared, &mut b, k[0], 26, t), (vec![20], vec![10, 11, 20]));
        assert_eq!(report(&shared, &mut b, k[0], 25, t), (vec![10, 11, 20], vec![10, 11]));
        report(&shared, &mut b, k[0], 26, t);
        // A third joins: what the party has passed stays passed, and nothing more is until it has been there.
        b.on_client_message(&join(3), 165, HOST, t);
        let joiner = player_key_bytes(&b.players[2]).unwrap();
        report(&shared, &mut b, k[0], 27, t);
        assert_eq!(report(&shared, &mut b, k[1], 27, t), (vec![30], vec![10, 11, 20]));
        // It leaves again: what the two are both beyond is passed.
        b.player_left(joiner, t);
        assert_eq!(areas_sent(&shared).pop().unwrap(), (vec![30], vec![10, 11, 20, 30]));
        // Another joins ahead, straight into 27, and walks back into 26, which is new to it: 27 is ahead of it again.
        b.on_client_message(&join(4), 165, HOST, t);
        let ahead = player_key_bytes(&b.players[3]).unwrap();
        report(&shared, &mut b, ahead, 27, t);
        assert_eq!(report(&shared, &mut b, ahead, 26, t), (vec![20, 30], vec![10, 11, 20]));
        b.player_left(ahead, t);
        // The one behind leaves: its area stops.
        assert_eq!(report(&shared, &mut b, k[0], 28, t).0, [10, 40, 30]);
        b.player_left(k[1], t);
        assert_eq!(areas_sent(&shared).pop().unwrap(), (vec![10, 40], vec![10, 11, 20, 30, 40]));
    }

    #[test]
    fn a_player_who_joins_ahead_does_not_hold_the_areas_behind() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, t, k) = split_run(&shared, 2);
        // One is in 27, the other still in 25. A third joins and is first seen in 27, never in 26.
        report(&shared, &mut b, k[0], 26, t);
        report(&shared, &mut b, k[0], 27, t);
        b.on_client_message(&join(3), 165, HOST, t);
        let joiner = player_key_bytes(&b.players[2]).unwrap();
        assert_eq!(report(&shared, &mut b, joiner, 27, t), (vec![30, 10, 11], vec![10, 11]));
        // The one behind walks through 26: everybody is beyond it.
        report(&shared, &mut b, k[1], 26, t);
        assert_eq!(report(&shared, &mut b, k[1], 27, t), (vec![30], vec![10, 11, 20, 30]));
    }

    #[test]
    fn a_host_move_takes_everybody_and_a_report_corrects_who_is_elsewhere() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, mut t, k) = split_run(&shared, 2);
        report(&shared, &mut b, k[0], 26, t);
        // A move nobody reports: the arrival timeout takes it as done for everybody.
        b.run.as_mut().unwrap().arrival = Some(Arrival::Moving { region: 28, since: t });
        run_for(&mut b, &mut t, ARRIVAL_TIMEOUT.as_secs_f32() + 1.0, &mut Vec::new());
        assert_eq!(areas_sent(&shared).pop().unwrap(), (vec![10, 40], vec![10, 11, 40]));
        // One never left 25: its report says so.
        assert_eq!(report(&shared, &mut b, k[1], 25, t), (vec![10, 11, 40], vec![10, 11]));
    }

    #[test]
    fn after_a_wipe_the_way_starts_where_the_party_respawns() {
        // (the phase's region, where the party dies, the areas once it is back)
        for (phase, died, back) in [
            (25, 26, (vec![10, 11], vec![10, 11])),
            (26, 26, (vec![20], vec![10, 11, 20])),
            (99, 26, (vec![20], vec![10, 11, 20])),
            // nobody has been in 28 yet: the way starts anew there
            (28, 26, (vec![10, 40], vec![10, 40])),
        ] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let (mut b, mut t, k) = split_run(&shared, 1);
            run_for(&mut b, &mut t, 30.0, &mut Vec::new());
            report(&shared, &mut b, k[0], died, t);
            b.run.as_mut().unwrap().phase_region = Some(phase);
            let start = b.rows.tick(t);
            b.wipe = Some(Wipe { start: start.saturating_sub(WIPE_STEPS[WIPE_STEPS.len() - 1]), step: WIPE_STEPS.len() - 1, held: 0 });
            b.wipe_due(t);
            assert!(shared.lock().unwrap().sent.contains(&HostMsg::HardWipe));
            let sent = areas_sent(&shared).len();
            // Still dead: the report of where it died counts for nothing.
            b.on_client_message(&slice(died), 165, HOST, t);
            assert_eq!(areas_sent(&shared).len(), sent);
            b.wipe_end("test");
            assert_eq!(areas_sent(&shared).pop().unwrap(), back, "phase {phase}");
        }
    }

    #[test]
    fn a_public_bubble_can_name_its_bundles_but_not_start_one_event() {
        use crate::public_events::BubbleScriptBridge;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        assert!(b.start_bundles(HOST, &[1, 2]).is_err(), "nothing running yet");
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        assert!(b.start_bundles(HOST, &[1, 2]).is_ok());
        assert_eq!(shared.lock().unwrap().sent.last(), Some(&HostMsg::ActiveBundles { bundles: vec![1, 2], passed: Vec::new() }));
        let event = crate::public_events::ScheduledEvent {
            id: 3, kind: crate::public_events::EventKind::Defend, activity_hash: 0, time_limit: Duration::from_secs(60),
        };
        assert!(b.start_event(HOST, 1, &event).is_ok());
        assert!(b.stop_event(HOST, 1, 3).is_ok());
        let sent = shared.lock().unwrap().sent.clone();
        assert_eq!(&sent[sent.len() - 2..], [HostMsg::EventStart { bundle: 1, event_id: 3 }, HostMsg::EventStop { bundle: 1, event_id: 3 }]);
        assert_eq!(host_line(&sent[sent.len() - 2]), r#"{"type":"event_start","bundle":1,"event_id":3}"#);
        let reply = parse_sidecar_line(r#"{"type":"event","bundle":1,"event_id":3,"state":"refused","reason":"no such bundle"}"#).unwrap();
        assert!(matches!(reply, Some(SidecarMsg::Event { bundle: 1, event_id: Some(3), ref state, .. }) if state == "refused"));
    }

    #[test]
    fn no_event_starts_before_the_scripts_run() {
        use crate::public_events::BubbleScriptBridge;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let event = crate::public_events::ScheduledEvent {
            id: 3, kind: crate::public_events::EventKind::Defend, activity_hash: 0, time_limit: Duration::from_secs(60),
        };
        assert!(b.start_event(HOST, 1, &event).is_err());
        assert!(b.stop_event(HOST, 1, 3).is_err());
    }

    #[test]
    fn a_sidecar_that_dies_after_start_halts_progression_but_not_the_heartbeat() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, true);
        let mut t = Instant::now();
        b.on_client_message(&join(2), 165, HOST, t);
        let mut wire = Vec::new();
        run_for(&mut b, &mut t, 10.0, &mut wire);
        let s = shared.lock().unwrap();
        assert_eq!(s.launches, 1, "not restarted once the scripts had started");
        assert!(!s.sent.iter().any(|m| matches!(m, HostMsg::Tick { .. })), "no clock after the halt");
        assert_eq!(s.rewards.len(), 1);
        assert_eq!(s.rewards[0].2, ActivityOutcome::Abandoned);
        assert!(wire.iter().filter(|f| f.len() == 6).count() >= 2, "heartbeats continue");
    }

    #[test]
    fn a_sidecar_that_will_not_start_is_tried_three_times() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let s = shared.clone();
        b.launch = Box::new(move |_| {
            s.lock().unwrap().launches += 1;
            Err("node: not found".into())
        });
        let mut t = Instant::now();
        b.on_client_message(&join(3), 165, HOST, t);
        run_for(&mut b, &mut t, 10.0, &mut Vec::new());
        assert_eq!(shared.lock().unwrap().launches, 3);
        assert!(b.scripted(), "the world is still served from the table");
    }

    #[test]
    fn a_rejoin_resends_the_full_list_with_current_values() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(4), 165, HOST, t);
        b.on_client_message(&slice(25), 165, HOST, t);
        run_for(&mut b, &mut t, 3.5, &mut Vec::new());
        b.on_client_message(&join(4), 165, HOST, t);
        run_for(&mut b, &mut t, 0.25, &mut Vec::new());
        let s = shared.lock().unwrap();
        let full = s.frames.last().unwrap();
        assert!(full.full && full.init);
        assert_eq!(lifetime_of(full), Some(4), "the current lifetime, not the list's");
        assert_eq!(s.launches, 1, "the same sidecar carries on");
        assert_eq!(s.rewards.len(), 0);
    }


    // ── D1_SANDBOX (#1150) ──

    #[test]
    fn the_sandbox_message_is_one_json_line() {
        let m = HostMsg::Sandbox { args: vec!["place".into(), "sq_a".into(), "3".into()] };
        assert_eq!(host_line(&m), r#"{"type":"sandbox","args":["place","sq_a","3"]}"#);
    }

    #[test]
    fn scale_rounds_keeps_one_and_stops_at_what_the_cells_hold() {
        let mut s = serde_json::json!({"roster": [0, 1, 3, 20000], "bodies": 4});
        scale_squad_state(&mut s, 0.25);
        assert_eq!(s, serde_json::json!({"roster": [0, 1, 1, 5000], "bodies": 1}));
        let mut s = serde_json::json!({"roster": [0, 1, 3, 20000], "bodies": 4});
        scale_squad_state(&mut s, 4.0);
        assert_eq!(s, serde_json::json!({"roster": [0, 4, 12, 32767], "bodies": 16}));
        let mut none = serde_json::json!({"wave": 0});
        scale_squad_state(&mut none, 2.0);
        assert_eq!(none, serde_json::json!({"wave": 0}), "no counts, nothing to scale");
    }

    #[test]
    fn a_squad_keeps_the_factor_it_was_placed_with() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let squad = |placed: i64, bodies: i64| change("squad", 4, 1, serde_json::json!({"wave": 0, "bodies": bodies, "placedAt": placed}));
        let bodies = |c: &ItemChange| c.state["bodies"].as_i64().unwrap();
        // Knob off: nothing is tracked, nothing changes, whatever `scale` was told.
        b.sandbox_track = false;
        b.sandbox(&["scale", "2"]);
        let mut c = squad(10, 3);
        b.sandbox_scaled(&mut c);
        assert_eq!(bodies(&c), 3);
        b.sandbox_track = true;
        b.sandbox_placed.clear();
        let mut first = squad(10, 3);
        b.sandbox_scaled(&mut first);
        assert_eq!(bodies(&first), 6, "placed under 2x");
        b.sandbox(&["scale", "1"]);
        let mut later = squad(10, 3);
        b.sandbox_scaled(&mut later);
        assert_eq!(bodies(&later), 6, "a later change to the same placement keeps its factor");
        let mut again = squad(20, 3);
        b.sandbox_scaled(&mut again);
        assert_eq!(bodies(&again), 3, "a new placement takes the new factor");
        let mut other = change("sequence", 4, 5, serde_json::json!({"bodies": 3}));
        b.sandbox(&["scale", "4"]);
        b.sandbox_scaled(&mut other);
        assert_eq!(other.state["bodies"], 3, "only squads");
    }

    #[test]
    fn sandbox_scale_is_checked_and_other_commands_go_to_the_sidecar() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        shared.lock().unwrap().sent.clear();
        for bad in [&["scale"][..], &["scale", "0.1"], &["scale", "5"], &["scale", "x"], &["scale", "NaN"], &["scale", "1", "2"], &[]] {
            b.sandbox(bad);
        }
        assert_eq!(b.sandbox_scale, 1.0, "bad input changes nothing");
        b.sandbox(&["scale", "0.25"]);
        assert_eq!(b.sandbox_scale, 0.25);
        assert!(shared.lock().unwrap().sent.iter().all(|m| !matches!(m, HostMsg::Sandbox { .. })), "scale stays in the host");
        b.sandbox(&["place", "sq_a", "3"]);
        b.sandbox(&["nonsense"]);
        let sent = shared.lock().unwrap().sent.clone();
        assert_eq!(
            sent.iter().filter(|m| matches!(m, HostMsg::Sandbox { .. })).collect::<Vec<_>>(),
            [
                &HostMsg::Sandbox { args: vec!["place".into(), "sq_a".into(), "3".into()] },
                &HostMsg::Sandbox { args: vec!["nonsense".into()] },
            ]
        );
    }
    #[test]
    fn squad_counts_go_to_the_sidecar_by_bundle() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        shared.lock().unwrap().sent.clear();
        let counts = [crate::sense::SquadCount { group: 0x9243_DFFB, kind: 1, index: 17, live: 0 }];
        let squads = [SquadSense { group: 0x9243_DFFB, index: 17, state: 2, flag: true }];
        b.on_sense(&counts, &squads);
        assert_eq!(
            shared.lock().unwrap().sent,
            vec![
                HostMsg::SquadAlive { bundle: 0x9243_DFFB, type_index: 17, count: 0 },
                HostMsg::SquadState { bundle: 0x9243_DFFB, type_index: 17, state: 2 },
            ],
            "the count goes out, then the squad's state byte"
        );
    }

    /// A squad's own counts: what stands is what was asked for less what it lost, whatever stands at its firing area; a
    /// report of an older generation says nothing; a killed squad has lost everything.
    #[test]
    fn a_squads_tally_becomes_its_true_count() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        b.encoders.set_squad_generation(true);
        let (bundle, type_index) = (0x9243_DFFB, 17);
        let key = RowKey { group: bundle, kind: 1, index: type_index };
        let place = |b: &mut ScriptBridge, state: serde_json::Value| {
            let ctx = EncodeContext { stamp_tick: 1, machine: 0 };
            b.encoders.encode(key, "squad", &state, None, ctx, &|_| None);
            b.squad_report(key);
        };
        let tally = |generation, at_area, lost: [i32; 2]| crate::sense::SquadTally { group: bundle, index: type_index, generation, at_area, engaged: at_area > 0, lost: lost.to_vec(), drop: (0, false) };
        let report = |b: &mut ScriptBridge, t: crate::sense::SquadTally| {
            shared.lock().unwrap().sent.clear();
            // The count the same update carries (+0xC) is not passed on beside the true one.
            let counts = [crate::sense::SquadCount { group: bundle, kind: 1, index: type_index, live: t.at_area }];
            b.on_squad_tallies(&[t]);
            b.on_sense(&counts, &[]);
            shared.lock().unwrap().sent.clone()
        };
        place(&mut b, serde_json::json!({"wave": 0, "bodies": 5, "roster": [3, 2], "placedAt": 1}));
        assert_eq!(report(&mut b, tally(1, 0, [1, 0])), vec![
            HostMsg::SquadAtArea { bundle, type_index, count: 0 },
            HostMsg::SquadEngaged { bundle, type_index, engaged: false },
            HostMsg::SquadTally { bundle, type_index, tally: vec![1, 0] },
            HostMsg::SquadAlive { bundle, type_index, count: 4 },
        ]);
        assert!(report(&mut b, tally(1, 0, [1, 0])).is_empty(), "nothing new");
        assert_eq!(report(&mut b, tally(1, 1, [1, 0])), vec![
            HostMsg::SquadAtArea { bundle, type_index, count: 1 },
            HostMsg::SquadEngaged { bundle, type_index, engaged: true },
        ]);
        shared.lock().unwrap().sent.clear();
        place(&mut b, serde_json::json!({"wave": 0, "bodies": 7, "roster": [4, 3], "placedAt": 9}));
        assert_eq!(shared.lock().unwrap().sent, vec![HostMsg::SquadAlive { bundle, type_index, count: 6 }], "two more asked for");
        shared.lock().unwrap().sent.clear();
        place(&mut b, serde_json::json!({"wave": 0, "bodies": 7, "roster": [4, 3], "placedAt": 9, "killed": 1}));
        assert!(shared.lock().unwrap().sent.is_empty(), "killed: nothing until the client is on that generation");
        assert_eq!(report(&mut b, tally(2, 0, [0, 0])), vec![
            HostMsg::SquadAtArea { bundle, type_index, count: 0 },
            HostMsg::SquadEngaged { bundle, type_index, engaged: false },
            HostMsg::SquadTally { bundle, type_index, tally: vec![4, 3] },
            HostMsg::SquadAlive { bundle, type_index, count: 0 },
        ]);
        let json = serde_json::to_value(HostMsg::SquadTally { bundle, type_index, tally: vec![4, 3] }).unwrap();
        assert_eq!(json, serde_json::json!({"type": "squad_tally", "bundle": 0x9243_DFFBu32, "type_index": 17, "tally": [4, 3]}));
    }

    #[test]
    fn a_hop_on_reports_its_changes() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        let row = |on: u8| crate::sense::RowStateSense { group: 0x9243_DFFB, kind: 24, index: 2, image: vec![0, 0, 0, 0, on, 0, 0, 0] };
        let report = |b: &mut ScriptBridge, on: u8| {
            shared.lock().unwrap().sent.clear();
            b.on_row_states(&[row(on)]);
            shared.lock().unwrap().sent.clone()
        };
        b.encoders.set_hop_ons(false);
        assert!(report(&mut b, 1).is_empty(), "off");
        b.encoders.set_hop_ons(true);
        assert!(report(&mut b, 0).is_empty(), "off is where it starts");
        let sent = |active| vec![HostMsg::HopOn { bundle: 0x9243_DFFB, type_index: 2, active }];
        assert_eq!(report(&mut b, 1), sent(true));
        assert!(report(&mut b, 1).is_empty());
        assert_eq!(report(&mut b, 0), sent(false));
    }

    #[test]
    fn a_ghost_link_reports_its_changes() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        b.encoders.set_hop_ons(true);
        let report = |b: &mut ScriptBridge, scanning: u8, progress: f32| {
            shared.lock().unwrap().sent.clear();
            let image = [&[scanning, 0, 0, 0][..], &progress.to_le_bytes(), &1i32.to_le_bytes()].concat();
            b.on_row_states(&[crate::sense::RowStateSense { group: 0x9243_DFFB, kind: 63, index: 2, image }]);
            shared.lock().unwrap().sent.clone()
        };
        let sent = |done| vec![HostMsg::GhostScan { bundle: 0x9243_DFFB, type_index: 2, done, epoch: 1 }];
        assert_eq!(report(&mut b, 0, 0.0), sent(false));
        assert!(report(&mut b, 1, 0.7).is_empty(), "a Ghost is at it");
        assert!(report(&mut b, 0, 0.0).is_empty(), "let go");
        assert_eq!(report(&mut b, 1, 1.0), sent(true));
        assert!(report(&mut b, 0, 0.0).is_empty(), "still done");
    }

    /// A member's health goes out once it stands, and again when it changes.
    #[test]
    fn a_members_health_goes_out_when_it_changes() {
        let image = |applied: i32, health: f32| {
            let mut i = vec![0u8; 72];
            i[0..4].copy_from_slice(&applied.to_le_bytes());
            i[0x3C..0x40].copy_from_slice(&health.to_le_bytes());
            i[0x40..0x44].copy_from_slice(&0.8f32.to_le_bytes());
            i
        };
        assert_eq!(member_health(&image(1, 0.5), MEMBER_SHIELD, &mut None), Some(0.8), "its second one, further on");
        let mut last = None;
        assert_eq!(member_health(&image(0, 0.0), MEMBER_HEALTH, &mut last), None, "not made yet");
        assert_eq!(member_health(&image(1, 1.0), MEMBER_HEALTH, &mut last), Some(1.0), "unhurt");
        assert_eq!(member_health(&image(1, 0.964), MEMBER_HEALTH, &mut last), Some(0.964));
        assert_eq!(member_health(&image(1, 0.964), MEMBER_HEALTH, &mut last), None, "said already");
        assert_eq!(member_health(&image(1, f32::NAN), MEMBER_HEALTH, &mut last), None);
        assert_eq!(member_health(&image(1, 0.5)[..60], MEMBER_HEALTH, &mut last), None);
        assert_eq!(member_health(&image(1, 0.036), MEMBER_HEALTH, &mut last), Some(0.036));
        assert_eq!(member_health(&image(2, 0.036), MEMBER_HEALTH, &mut last), Some(1.0), "a new one that left it out");
        assert_eq!(member_health(&image(2, 0.036), MEMBER_HEALTH, &mut last), None);
        assert_eq!(member_health(&image(2, 0.0), MEMBER_HEALTH, &mut last), Some(0.0), "dead");
        let key = RowKey { group: 1, kind: 2, index: 0 };
        let mut reports = RowReports::default();
        reports.health.insert(key, last);
        reports.forget(&key);
        assert_eq!(member_health(&image(3, 0.0), MEMBER_HEALTH, reports.health.entry(key).or_default()), Some(1.0), "a phase started over");
    }

    /// Which of the events its row asks for have come to a member.
    #[test]
    fn a_member_reports_the_events_it_was_asked_for() {
        let mut image = vec![0u8; 72];
        assert_eq!(member_events(&image), ([0; 4], 0), "asked for none");
        image[0x1C..0x20].copy_from_slice(&3i32.to_le_bytes());
        image[0x24..0x28].copy_from_slice(&1i32.to_le_bytes());
        image[0x2C] = 0b0101;
        assert_eq!(member_events(&image), ([3, 0, 1, 0], 0b0101));
        assert_eq!(member_events(&image[..0x20]), ([3, 0, 0, 0], 0), "a report cut short");
    }

    /// An object's report: it stands, it is carried, it falls. A report of an older incarnation says nothing.
    #[test]
    fn an_object_reports_that_it_stands_and_who_carries_it() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_object_states(true);
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        let (bundle, type_index) = (0x9243_DFFB, 4);
        let key = RowKey { group: bundle, kind: 4, index: type_index };
        b.encoders.encode(key, "object", &serde_json::json!({"incarnation": 3, "present": true}), None, EncodeContext { stamp_tick: 1, machine: 0 }, &|_| None);
        let row = |incarnation: u32, stands: u8, holder: Option<[u8; 8]>| {
            let mut image = vec![0u8; 240];
            image[0..4].copy_from_slice(&incarnation.to_le_bytes());
            image[4] = stands;
            if let Some(h) = holder {
                image[0x20] = 1;
                image[0x30..0x34].copy_from_slice(&crate::row_encoders::TAG_CARRY_STATE.to_le_bytes());
                image[0x40] = 1;
                image[0x41..0x49].copy_from_slice(&h);
            }
            crate::sense::RowStateSense { group: bundle, kind: 4, index: type_index, image }
        };
        let report = |b: &mut ScriptBridge, r: crate::sense::RowStateSense| {
            shared.lock().unwrap().sent.clear();
            b.on_row_states(&[r]);
            shared.lock().unwrap().sent.clone()
        };
        assert!(report(&mut b, row(2, 1, None)).is_empty(), "an older incarnation");
        assert!(report(&mut b, row(3, 0, None)).is_empty(), "not made yet is not fallen");
        assert_eq!(report(&mut b, row(3, 1, None)), vec![HostMsg::ObjectAlive { bundle, type_index, alive: true }]);
        assert_eq!(report(&mut b, row(3, 1, Some([9; 8]))), vec![HostMsg::ObjectHeld { bundle, type_index, held: true, key: None }]);
        assert!(report(&mut b, row(3, 1, Some([9; 8]))).is_empty());
        assert_eq!(report(&mut b, row(3, 0, None)), vec![
            HostMsg::ObjectAlive { bundle, type_index, alive: false },
            HostMsg::ObjectHeld { bundle, type_index, held: false, key: None },
        ]);
        let replace = |b: &mut ScriptBridge, n: u32| {
            b.encoders.encode(key, "object", &serde_json::json!({"incarnation": n, "present": true}), None,
                EncodeContext { stamp_tick: n, machine: 0 }, &|_| None);
        };
        let pickup = HostMsg::ObjectHeld { bundle, type_index, held: true, key: None };
        assert_eq!(report(&mut b, row(3, 0, Some([9; 8]))), vec![pickup.clone()]);
        replace(&mut b, 4);
        assert!(report(&mut b, row(3, 0, None)).is_empty());
        assert_eq!(report(&mut b, row(4, 0, Some([9; 8]))), vec![pickup]);
        replace(&mut b, 5);
        assert!(report(&mut b, row(5, 0, None)).is_empty(), "no release for the earlier part");
        // Outside the raids' activities as well: missions have things to carry too.
        b.object_states = false;
        assert_eq!(report(&mut b, row(5, 1, Some([9; 8]))), vec![
            HostMsg::ObjectAlive { bundle, type_index, alive: true },
            HostMsg::ObjectHeld { bundle, type_index, held: true, key: None },
        ]);
        assert_eq!(report(&mut b, row(5, 0, None)), vec![
            HostMsg::ObjectAlive { bundle, type_index, alive: false },
            HostMsg::ObjectHeld { bundle, type_index, held: false, key: None },
        ]);
    }

    /// A door says where it is and which order it took; an order the client let be goes out again. An object's device is a
    /// component of its report, and only of the object that stands.
    #[test]
    fn devices_report_and_an_order_they_let_be_is_said_again() {
        use crate::row_encoders::{KIND_DEVICE, KIND_OBJECT, TAG_DEVICE_ROW, TAG_DEVICE_STATE};
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.encoders.device_rows = true;
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        let bundle = 0x9243_DFFB;
        let report = |b: &mut ScriptBridge, kind: u8, type_index: i16, image: Vec<u8>| {
            shared.lock().unwrap().sent.clear();
            b.on_row_states(&[crate::sense::RowStateSense { group: bundle, kind, index: type_index, image }]);
            shared.lock().unwrap().sent.clone()
        };
        let says = |type_index: i16, position: f32, position_stamp: i32| vec![HostMsg::Device { bundle, type_index, position, position_stamp }];
        // A device row: position and counter of its first channel.
        let door = |position: f32, counter: i32| [position.to_le_bytes(), counter.to_le_bytes()].concat().into_iter().chain([0; 16]).collect::<Vec<u8>>();
        let key = RowKey { group: bundle, kind: KIND_DEVICE, index: 9 };
        b.rows.set(key, Row { has_a: true, has_b: true, a: Some((TAG_DEVICE_ROW, vec![0; 24])), b: None });
        assert_eq!(report(&mut b, KIND_DEVICE, 9, door(0.0, 0)), says(9, 0.0, 0));
        assert!(report(&mut b, KIND_DEVICE, 9, door(0.0, 0)).is_empty(), "nothing new");
        let mut image = b.rows.get(&key).unwrap().a.clone().unwrap().1;
        assert!(b.encoders.order_device(&key, &mut image, 1.0));
        assert_eq!((&image[0..4], image[4]), (&1f32.to_le_bytes()[..], 1));
        assert_eq!(report(&mut b, KIND_DEVICE, 9, door(0.1, 2)), says(9, 0.1, 2));
        assert_eq!(b.rows.get(&key).unwrap().a.as_ref().unwrap().1[4], 3, "above the two it had counted to");
        assert!(report(&mut b, KIND_DEVICE, 9, door(0.6, 2)).is_empty(), "on its way");
        assert_eq!(report(&mut b, KIND_DEVICE, 9, door(1.0, 3)), says(9, 1.0, 3));
        // An object: the component after its carry state.
        let console = RowKey { group: bundle, kind: KIND_OBJECT, index: 4 };
        b.encoders.encode(console, "object", &serde_json::json!({"incarnation": 3, "present": true}), None, EncodeContext { stamp_tick: 1, machine: 0 }, &|_| None);
        let object = |incarnation: u32| {
            let mut image = vec![0u8; 240];
            image[0..4].copy_from_slice(&incarnation.to_le_bytes());
            image[0x20] = 2;
            image[0x30..0x34].copy_from_slice(&crate::row_encoders::TAG_CARRY_STATE.to_le_bytes());
            image[0x70..0x74].copy_from_slice(&TAG_DEVICE_STATE.to_le_bytes());
            image[0x98] = 5;
            image[0xA0..0xA4].copy_from_slice(&0.4f32.to_le_bytes());
            image
        };
        assert!(report(&mut b, KIND_OBJECT, 4, object(2)).is_empty(), "of an object that is gone");
        assert_eq!(report(&mut b, KIND_OBJECT, 4, object(3)), says(4, 0.4, 5));
        b.encoders.device_rows = false;
        assert!(report(&mut b, KIND_DEVICE, 9, door(0.0, 7)).is_empty(), "off");
    }

    /// A door the scripts made earlier: the client hears that it stands at rest, and 0.2 s later where it is to go.
    #[test]
    fn a_doors_first_order_goes_out_after_its_rest() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = interactable_bridge(&shared, true);
        b.encoders.device_rest = true;
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        let say = |b: &mut ScriptBridge, state: serde_json::Value, at: Instant| {
            let item = ItemRef { bundle: PLACED, type_id: 4, type_index: 52 };
            b.apply(SidecarMsg::Rows { changes: vec![ItemChange { item, kind: "object".into(), state, initial: false, wire: None }] }, at);
        };
        let key = RowKey { group: b.run.as_ref().expect("run").activity.group_of(PLACED), kind: 4, index: 52 };
        let device = |b: &ScriptBridge| {
            let image = b.rows().get(&key).unwrap().a.clone().unwrap().1;
            assert_eq!(u32_at(&image, 0x30), crate::row_encoders::TAG_DEVICE_COMMAND);
            (u32_at(&image, 0x58), f32::from_bits(u32_at(&image, 0x60)))
        };
        say(&mut b, serde_json::json!({"incarnation": 1, "present": true}), t);
        let later = t + Duration::from_secs(5);
        say(&mut b, serde_json::json!({"incarnation": 1, "present": true, "device": {"position": 1, "revision": 1}}), later);
        b.devices_due(later);
        assert_eq!(device(&b), (0, 0.0));
        b.devices_due(later + Duration::from_millis(200));
        assert_eq!(device(&b), (1, 1.0));
    }

    /// A safe zone says how many objects are inside, a player monitor whether everybody is; both on a change only.
    #[test]
    fn zones_report_their_changes() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        let (bundle, type_index) = (0x9243_DFFB, 7);
        let report = |b: &mut ScriptBridge, kind: u8, image: Vec<u8>| {
            shared.lock().unwrap().sent.clear();
            b.on_row_states(&[crate::sense::RowStateSense { group: bundle, kind, index: type_index, image }]);
            shared.lock().unwrap().sent.clone()
        };
        b.set_object_states(false);
        assert!(report(&mut b, 27, vec![1, 0, 0, 0, 1, 0, 0, 0]).is_empty(), "off");
        b.set_object_states(true);
        assert!(report(&mut b, 27, vec![0, 0, 0, 0, 1, 0, 0, 0]).is_empty(), "empty is where it starts");
        let zone = |inside| vec![HostMsg::SafeZone { bundle, type_index, inside }];
        assert_eq!(report(&mut b, 27, vec![1, 0, 0, 0, 1, 0, 0, 0]), zone(1));
        assert!(report(&mut b, 27, vec![1, 0, 0, 0, 2, 0, 0, 0]).is_empty());
        assert_eq!(report(&mut b, 27, vec![0; 8]), zone(0));
        let monitor = |all| vec![HostMsg::MonitorAll { bundle, type_index, all }];
        assert!(report(&mut b, 28, vec![1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0]).is_empty());
        assert_eq!(report(&mut b, 28, vec![1, 1, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0]), monitor(true));
        assert_eq!(report(&mut b, 28, vec![1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0]), monitor(false));
    }

    fn monitor_frame(image: [u8; 12], changed: Vec<usize>) -> d1_oracle::sensor_sense::SenseFrame {
        use d1_oracle::sensor_sense::{SenseEntry, SenseFrame, SenseName};
        SenseFrame { initial_flag: false, generation: 1, padding_bits: 0, entries: vec![SenseEntry {
            name: SenseName { group: 0x992B_B471, kind: 0x1C, index: 33 }, tag: crate::sense::PLAYER_MONITOR_TAG,
            revision: 0, body_bits: 1, reused_observation: false, changed_offsets: changed, image: image.to_vec() }] }
    }

    fn monitor_sent(b: &mut ScriptBridge, shared: &Arc<Mutex<Shared>>, f: &d1_oracle::sensor_sense::SenseFrame, on: bool) -> Vec<HostMsg> {
        shared.lock().unwrap().sent.clear();
        b.on_sense_with(&crate::sense::player_monitor_counts(f), &[], on);
        shared.lock().unwrap().sent.clone()
    }

    #[test]
    fn player_monitor_counts_go_to_the_sidecar_once_per_change() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        let one = monitor_frame([1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0], vec![0, 1, 4]);
        let msg = |count| vec![HostMsg::PlayerMonitor { bundle: 0x992B_B471, type_index: 33, count }];
        assert_eq!(monitor_sent(&mut b, &shared, &one, true), msg(1));
        assert!(monitor_sent(&mut b, &shared, &one, true).is_empty(), "the same count twice sends once");
        let zero = monitor_frame([0; 12], vec![0, 1, 4]);
        assert_eq!(monitor_sent(&mut b, &shared, &zero, true), msg(0));
        let json = serde_json::to_value(&msg(1)[0]).unwrap();
        assert_eq!(json, serde_json::json!({"type": "player_monitor", "bundle": 0x992B_B471u32, "type_index": 33, "count": 1}));
        let flags_only = monitor_frame([1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0], vec![0, 1]);
        assert!(monitor_sent(&mut b, &shared, &flags_only, true).is_empty(), "no change at 4..8: nothing");
    }

    #[test]
    fn player_monitor_knob_off_sends_nothing() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(5), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        let one = monitor_frame([1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0], vec![4]);
        assert!(monitor_sent(&mut b, &shared, &one, false).is_empty());
    }

    #[test]
    fn squad_sense_reads_only_changed_state_bytes() {
        use d1_oracle::sensor_sense::{SenseEntry, SenseFrame, SenseName};
        let entry = |kind, changed: Vec<usize>| {
            let mut image = vec![0; 160];
            image[0x19] = 3;
            image[0x1A] = 1;
            SenseEntry { name: SenseName { group: 9, kind, index: 2 }, tag: crate::sense::SQUAD_B_TAG,
                revision: 0, body_bits: 1, reused_observation: false, changed_offsets: changed, image }
        };
        let f = SenseFrame { initial_flag: false, generation: 1, padding_bits: 0,
            entries: vec![entry(1, vec![0x0C]), entry(1, vec![0x19]), entry(2, vec![0x1A])] };
        assert_eq!(squad_sense(&f), vec![SquadSense { group: 9, index: 2, state: 3, flag: true }]);
    }

    /// Generated world tables for the synthetic reveal: bubble 3 is `plaza`, its states 24, 25 and
    /// 26; 25 and 26 are named by the two phases. 24 loads only the world bundle.
    fn worlds() -> crate::generated::GeneratedWorlds {
        let worlds = "world\tscenario_tag\tprivate_checksum\tbubble_count\tchosen\n\
            cine_reveal\t0x80c3e00a\t0x14cda256\t4\t0,1,2,3\n";
        let slices = "world\tslice_set\tbubble\tvalid\tpublic\tregion_hash\tglobal\tauthoritative\tprivate\n\
            cine_reveal\t24\t3\t1\t0\t0x1ad5e415\t0x80c4e00a\t-\t-\n\
            cine_reveal\t25\t3\t1\t0\t0x1ad5e415\t0x80c3e710,0x80c4e00a\t-\t-\n\
            cine_reveal\t26\t3\t1\t0\t0x1ad5e415\t0x80c3e715,0x80c4e00a\t-\t-\n";
        let bundles = "bundle_tag\tgroup\tlookup_bubble\tclients\n\
            0x80c4e00a\t0x4786c0e0\t-1\t15:0:10 16:3:10\n\
            0x80c3e710\t0x2fe7dbe6\t-1\t6:0:10 6:1:10\n\
            0x80c3e715\t0x2fe7dbe6\t-1\t6:0:10 6:1:10\n";
        let activities = "index\thash\tname\tworld\tstart_region\tstart_public\tprivate_start\tstatus\n\
            165\t0x6eaf0959\tA Guardian Rises\tcine_reveal\t25\t0\t0\tcross-checked\n";
        let mut g = crate::generated::GeneratedWorlds::parse(worlds, slices, bundles, activities).unwrap();
        let states = "world\tslice_set\tbubble\tvalid\tstate_hash\tregion_hash\n\
            cine_reveal\t24\t3\t1\t0x040ebd4d\t0x1ad5e415\n\
            cine_reveal\t25\t3\t1\t0x77a6931d\t0x1ad5e415\n\
            cine_reveal\t26\t3\t1\t0xd77d27ff\t0x1ad5e415\n\
            elsewhere\t0\t0\t1\t0x1\t0x2\n";
        assert_eq!(g.load_slice_states(states).unwrap(), 3, "a world the tables do not have is skipped");
        g
    }

    #[test]
    fn content_gives_each_phase_its_region_and_each_slice_its_bundles() {
        let g = worlds();
        assert_eq!(g.phase_slice_set("cine_reveal", crate::incident_catalog::fnv1("cine_106_trv_phase"), None), Some(25));
        assert_eq!(g.phase_slice_set("cine_reveal", crate::incident_catalog::fnv1("cine_107_twr_phase"), None), Some(26));
        assert_eq!(g.phase_slice_set("cine_reveal", 0x1234, Some(0x1AD5_E415)), Some(24), "else the bubble the slice names");
        assert_eq!(g.phase_slice_set("cine_reveal", 0x1234, None), None);
        assert_eq!(g.slice_groups("cine_reveal", 25), vec![0x2FE7_DBE6, 0x4786_C0E0]);

        // The bridge: no regions= in the line, so content places the phases.
        let line = "165 cine_reveal 0x4786c0e0 @generated start=25 hash=0x0BBD0E26 kind=cinematic \
            type=0x648999F4 type2=0x4D78882E place=0xB22417AE next=0:0x8AE8DA69";
        let a = ScriptedActivity::parse_with(line, &base(), &|_| Err("no file".into()), Some(&g)).unwrap();
        assert_eq!(a.rows.len(), 3, "the generated list of slice set 25, less the lifetime the bridge keys");
        assert_eq!(a.region_of_phase(1, crate::incident_catalog::fnv1("cine_107_twr_phase"), None), Some(26));
        assert_eq!(a.next, Some((0, 0x8AE8_DA69)));
        assert!(ScriptedActivity::parse(line, &base(), &|_| Ok(LIST.to_string())).is_err(), "@generated needs the tables");
        assert!(ScriptedActivity::parse_with(&line.replace("start=25", "start=99"), &base(), &|_| Ok(String::new()), Some(&g)).is_err());

        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_worlds(&shared, false, false, line, Some(&g));
        let mut t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        run_for(&mut b, &mut t, 0.75, &mut Vec::new());
        // Phase 0 is state 25, by its name: the start slice set the client loads at the join, so
        // no teleport (run fg2: one sent during the initial load stalled it).
        assert_eq!(b.take_region_request(), None, "phase 0 is state 25, where the client starts");
        {
            // F44: the start slice set's bundles go out before the scripts start, not at a report.
            let s = shared.lock().unwrap();
            let active = s.sent.iter().position(|m| matches!(m, HostMsg::ActiveBundles { bundles, .. } if bundles == &[0x2FE7_DBE6, 0x4786_C0E0]));
            let start = s.sent.iter().position(|m| matches!(m, HostMsg::Start));
            assert!(active.is_some() && active < start, "25's bundles are active before the start: {:?}", s.sent);
        }
        b.on_client_message(&slice(25), 165, HOST, t);
        b.on_client_message(&slice(25), 165, HOST, t);
        let actives = shared.lock().unwrap().sent.iter().filter(|m| matches!(m, HostMsg::ActiveBundles { .. })).count();
        assert_eq!(actives, 1, "once per change");
        run_for(&mut b, &mut t, 3.0, &mut Vec::new());
        b.on_client_message(&incident(891, Some((CINE, 6, 0))), 165, HOST, t);
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert_eq!(b.take_region_request(), Some(26), "phase 1 is state 26, by its name");
        b.on_client_message(&slice(26), 165, HOST, t);
        run_for(&mut b, &mut t, 4.5, &mut Vec::new());
        b.on_client_message(&incident(891, None), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        // The arc: the reveal completes and hands off to the Tower.
        let s = shared.lock().unwrap();
        assert_eq!(s.rewards.len(), 1);
        assert_eq!(s.hand_offs, vec![(u64::from_le_bytes([7; 8]), 0x0BBD_0E26, 0, 0x8AE8_DA69)]);
    }

    #[test]
    fn two_lifetime_states_in_one_message_go_out_in_frames_of_their_own() {
        let shared = Arc::new(Mutex::new(Shared { combined_start: true, ..Default::default() }));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        run_for(&mut b, &mut t, 1.5, &mut Vec::new());
        let s = shared.lock().unwrap();
        let mut seq: Vec<i8> = s.frames.iter().filter_map(lifetime_of).collect();
        seq.dedup();
        assert_eq!(seq, [0, 1, 4], "pregame, then the hold, each in its own frame");
        let hold = s.frames.iter().find(|p| lifetime_of(p) == Some(4)).unwrap();
        assert!(hold.entries.iter().any(|(k, _)| k.kind == 6), "the rows after the second change ride with it");
    }

    #[test]
    fn an_incomplete_run_hands_off_nothing() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_with(&shared, true, false, &format!("{CINE_LINE} next=0:0x8AE8DA69"));
        let mut t = Instant::now();
        b.on_client_message(&join(2), 165, HOST, t);
        run_for(&mut b, &mut t, 5.0, &mut Vec::new());
        let s = shared.lock().unwrap();
        assert_eq!(s.rewards[0].2, ActivityOutcome::Abandoned);
        assert!(s.hand_offs.is_empty());
    }

    #[test]
    fn the_activity_table_line_parses_and_refuses_junk() {
        let read = |_: &str| Ok(LIST.to_string());
        let a = ScriptedActivity::parse(
            "165 cine_reveal 0x4786c0e0 l.txt map=0x1:0x2,3:4 bundles=x.json regions=0:25,1:26 team=0",
            &base(),
            &read,
        )
        .unwrap();
        assert_eq!((a.group_of(1), a.group_of(3), a.group_of(9)), (2, 4, 9));
        assert_eq!((a.bundle_of(2), a.bundle_of(9)), (1, 9));
        assert_eq!((a.regions.get(&0), a.regions.get(&1)), (Some(&25), Some(&26)));
        assert_eq!(a.rows.len(), 3);
        assert_eq!(a.bundles_path.as_deref(), Some("x.json"));
        assert!(ScriptedActivity::parse("165 cine_reveal 0x4786c0e0", &base(), &read).is_err());
        assert!(ScriptedActivity::parse("165 cine_reveal 0x4786c0e0 l.txt colour=red", &base(), &read).is_err());
        assert!(ScriptedActivity::parse("x cine_reveal 0x4786c0e0 l.txt", &base(), &read).is_err());
        let c = ScriptedActivity::parse(CINE_LINE, &base(), &read).unwrap();
        assert_eq!(c.end, EndKind::Cinematic);
        assert_eq!(c.hashes.map(|h| (h.activity, h.kind, h.kind2, h.place)), Some((0x0BBD_0E26, 0x6489_99F4, 0x4D78_882E, 0xB224_17AE)));
        assert_eq!(a.end, EndKind::Gameplay);
        assert!(a.hashes.is_none());
        assert!(ScriptedActivity::parse("165 a 0x1 l.txt hash=0x5 type=0x1", &base(), &read).is_err(), "all four or none");
        assert!(ScriptedActivity::parse("165 a 0x1 l.txt kind=pvp", &base(), &read).is_err());
        let n = ScriptedActivity::parse("165 a 0x1 l.txt world=cine_reveal start=25 next=0:0x8ae8da69", &base(), &read).unwrap();
        assert_eq!((n.world.as_str(), n.start, n.next), ("cine_reveal", Some(25), Some((0, 0x8AE8_DA69))));
        assert_eq!(a.world, "cine_reveal", "the activity name when world= is absent");
        assert!(ScriptedActivity::parse("165 a 0x1 l.txt next=0", &base(), &read).is_err());
        assert!(ScriptedActivity::parse("165 a 0x1 l.txt next=70000:0x1", &base(), &read).is_err());
    }

    #[test]
    fn a_placed_squad_names_its_objective_row() {
        // F46: the hangar's sq_m0_fallen_init names 0x062DD95D/3/4 at +0 (live 866.2 s).
        let mut image = vec![0u8; 124];
        image[0..8].copy_from_slice(&[0x5D, 0xD9, 0x2D, 0x06, 3, 0, 4, 0]);
        let row = Row { has_a: true, has_b: false, a: Some((crate::row_encoders::TAG_SQUAD, image.clone())), b: None };
        assert_eq!(squad_objective(&row), Some(RowKey { group: 0x062D_D95D, kind: 3, index: 4 }));
        image[0..8].copy_from_slice(&[0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0, 0xFF, 0xFF]);
        let none = Row { a: Some((crate::row_encoders::TAG_SQUAD, image)), ..row };
        assert_eq!(squad_objective(&none), None, "an absent objective names nothing");
    }

    #[test]
    fn world_loot_parses_and_builds_the_step_schedules_drop_body_image() {
        let table = "# the starter rifle\n164 0x992bb471/0x4/6 1 0x827dbaf0 410.644 -794.385 17.723 3  # o_weapon\n";
        let drops = WorldLoot::parse_table(table).unwrap();
        assert_eq!(drops.len(), 1);
        let d = &drops[0];
        assert_eq!((d.activity, d.row, d.key, d.id, d.world), (164, RowKey { group: 0x992b_b471, kind: 4, index: 6 }, 1, 0x827d_baf0, 3));
        let img = d.image(0xD1A0_0000_0000_0001);
        assert_eq!(img.len(), 128);
        assert_eq!((&img[0..4], img[8], &img[0x10..0x18]), (&[1u8, 0, 0, 0][..], 1, &0x827d_baf0u64.to_le_bytes()[..]));
        assert_eq!((&img[0x18..0x20], &img[0x40..0x48]), (&[0xFFu8; 8][..], &0xD1A0_0000_0000_0001u64.to_le_bytes()[..]));
        assert_eq!(f32::from_le_bytes(img[0x60..0x64].try_into().unwrap()), 410.644);
        assert_eq!((f32::from_le_bytes(img[0x6C..0x70].try_into().unwrap()), &img[0x70..0x74]), (1.0, &[3u8, 0, 0, 0][..]));
        assert!(WorldLoot::parse_table("164 0x992bb471/0x4 1 2 0 0 0 3").is_err(), "a bad row");
    }

    #[test]
    fn an_unset_player_trigger_goes_out_enabled_at_arming_0_as_live() {
        use crate::row_encoders as re;
        let key = |kind, index| RowKey { group: 0x992b_b471, kind, index };
        let row = |a: Option<(u32, Vec<u8>)>| Row { has_a: true, has_b: false, a, b: None };
        let set = (re::TAG_PLAYER_TRIGGER, vec![1, 0, 0, 0, 7, 7, 0, 0]);
        let mut rows = vec![
            (key(0x1d, 30), row(None)),
            (key(0x1d, 31), row(Some(set.clone()))),
            (key(0x1d, 32), Row { has_a: false, has_b: false, a: None, b: None }),
            (key(0x6, 1), row(None)),
        ];
        assert_eq!(live_trigger_defaults(&mut rows), 1);
        assert_eq!(rows[0].1.a, Some((re::TAG_PLAYER_TRIGGER, LIVE_TRIGGER_IMAGE.to_vec())), "the live image");
        assert_eq!(rows[1].1.a, Some(set), "a served value stays");
        assert_eq!(rows[2].1.a, None, "a record with no A value has none");
        assert_eq!(rows[3].1.a, None, "only triggers");
    }

    // ── D1_AH_SCRIPTS_INTERACTABLE: the client's interaction incident (3569) ──

    /// A synthetic udt 18 message of incident 3569 whose body has `id` at body bit 303 (MSB first;
    /// message bit 330 less the 27-bit wire header). The value is the test's own.
    fn interaction(id: u32) -> ClientMessage {
        let mut body = vec![0u8; 64];
        for i in 0..32 {
            if (id >> (31 - i)) & 1 == 1 {
                body[(303 + i) / 8] |= 0x80 >> ((303 + i) % 8);
            }
        }
        ClientMessage::Other { user_defined_type: 18, struct_image: crate::state::incident_image(3569, &body) }
    }

    fn interactions(shared: &Arc<Mutex<Shared>>) -> Vec<Vec<u32>> {
        shared.lock().unwrap().sent.iter().filter_map(|m| match m {
            HostMsg::Interaction { names, .. } => Some(names.clone()),
            _ => None,
        }).collect()
    }

    #[test]
    fn the_identifier_is_read_at_body_bit_303_like_a_triggers_name() {
        let ClientMessage::Other { struct_image, .. } = interaction(0x1357_9BDF) else { unreachable!() };
        assert_eq!(crate::state::interaction_identifier(&struct_image), Some(0x1357_9BDF));
        let ClientMessage::Other { struct_image, .. } = interaction(0x811C_9DC5) else { unreachable!() };
        assert_eq!(crate::state::interaction_identifier(&struct_image), None, "the empty name");
        let ClientMessage::Other { struct_image, .. } = interaction(0) else { unreachable!() };
        assert_eq!(crate::state::interaction_identifier(&struct_image), None);
        assert_eq!(crate::state::interaction_identifier(&[0u8; 0xD8 + 4]), None, "a body too short");
        // 3403's trigger name and 3569's identifier are read at the same body bit, one path.
        let ClientMessage::Other { struct_image, .. } = incident(3403, Some((0x1357_9BDF, 0x1D, 34))) else { unreachable!() };
        assert_eq!(crate::state::interaction_identifier(&struct_image), Some(0x1357_9BDF));
        assert_eq!(crate::state::trigger_report(&struct_image).map(|n| n.0), Some(0x1357_9BDF));
        // A value at the old (raw-message) offset 330 is not the identifier.
        let mut body = vec![0u8; 64];
        for i in 0..32 {
            body[(330 + i) / 8] |= 0x80 >> ((330 + i) % 8);
        }
        let img = crate::state::incident_image(3569, &body);
        assert_ne!(crate::state::interaction_identifier(&img), Some(u32::MAX));
    }

    #[test]
    fn a_host_message_interaction_serialises_as_the_protocol_names_it() {
        let json = serde_json::to_string(&HostMsg::Interaction { names: vec![7, 9], key: None, at: None, class: None }).unwrap();
        assert_eq!(json, r#"{"type":"interaction","names":[7,9]}"#);
    }

    #[test]
    fn an_interaction_incident_reaches_the_scripts_when_the_knob_is_on() {
        for (on, id, want) in [
            (true, 0x1357_9BDFu32, vec![vec![0x1357_9BDFu32]]),
            (true, 0x811C_9DC5, vec![vec![]]), // no name of its own: the sidecar has its place and who used it
            (false, 0x1357_9BDF, vec![]),
        ] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge(&shared, false);
            b.set_interactable(on);
            let mut t = Instant::now();
            b.on_client_message(&join(1), 165, HOST, t);
            run_for(&mut b, &mut t, 1.0, &mut Vec::new());
            shared.lock().unwrap().sent.clear();
            b.on_client_message(&interaction(id), 165, HOST, t);
            assert_eq!(interactions(&shared), want, "knob {on}, identifier {id:#x}");
        }
    }

    /// The user's class goes with it, as the player store's state file has it.
    #[test]
    fn an_interaction_says_the_class_of_who_used_it() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_interactable(true);
        let file = std::env::temp_dir().join(format!("d1-class-{}.granted", std::process::id()));
        std::fs::write(file.with_extension("state.json"), r#"{"classes":{"0x0101010101010101":1,"0x0202020202020202":2}}"#).unwrap();
        b.granted = Some(file.clone());
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        shared.lock().unwrap().sent.clear();
        b.on_client_message(&interaction(7), 165, HOST, t);
        let sent = shared.lock().unwrap().sent.clone();
        std::fs::remove_file(file.with_extension("state.json")).unwrap();
        let class = sent.iter().find_map(|m| if let HostMsg::Interaction { class, .. } = m { Some(*class) } else { None });
        assert_eq!(class, Some(Some(1)));
        let json = serde_json::to_string(&HostMsg::Interaction { names: vec![7], key: None, at: None, class: Some(1) }).unwrap();
        assert_eq!(json, r#"{"type":"interaction","names":[7],"class":1}"#);
    }

    /// A mission's Warsat: the client's report of a full bar names no zone, so it is the one the scripts opened last, once.
    #[test]
    fn a_captured_zone_reaches_a_missions_scripts() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        let zone = |locked: bool| {
            change("object", 5, 4, serde_json::json!({"present": true, "incarnation": 1, "capturable": {"locked": locked, "lockStamp": 1, "resetStamp": 3}}))
        };
        let captured = |shared: &Arc<Mutex<Shared>>| {
            shared.lock().unwrap().sent.iter().filter_map(|m| match m {
                HostMsg::Capturable { type_index, sense, .. } => Some((*type_index, sense.reset_stamp)),
                _ => None,
            }).collect::<Vec<_>>()
        };
        let full = incident(crate::state::INCIDENT_CAPTURE, None);
        b.apply_change(zone(true), t);
        b.on_client_message(&full, 165, HOST, t);
        assert!(captured(&shared).is_empty(), "still locked");
        b.apply_change(zone(false), t);
        b.on_client_message(&full, 165, HOST, t);
        b.on_client_message(&full, 165, HOST, t);
        assert_eq!(captured(&shared), [(5, 3)], "two members say the same");
    }

    /// An enabled loot row goes out, and a pickup incident holding its material (here in the second
    /// byte order, off a byte boundary) is the sidecar's `loot` message; any other is an incident.
    #[test]
    fn a_pickup_incident_with_an_enabled_rows_material_is_loot() {
        const MATERIAL: u32 = 0x1357_9BDF;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.encoders.loot_rows = true;
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        let row = |enabled: bool| {
            let mut c = change("loot", 9, 35, serde_json::json!({"enabled": enabled, "epoch": 0}));
            c.wire = Some(serde_json::json!({"material": MATERIAL}));
            c
        };
        let pickup = |incident: u32, material: u32| {
            // Four bits, then the material byte-swapped.
            let body = (u64::from(material.swap_bytes()) << 28).to_be_bytes();
            ClientMessage::Other { user_defined_type: 18, struct_image: crate::state::incident_image(incident, &body) }
        };
        let loot = |shared: &Arc<Mutex<Shared>>| {
            shared.lock().unwrap().sent.iter().filter_map(|m| match m {
                HostMsg::Loot { materials } => Some(materials.clone()),
                _ => None,
            }).collect::<Vec<_>>()
        };
        b.on_client_message(&pickup(3642, MATERIAL), 165, HOST, t);
        assert!(loot(&shared).is_empty(), "no loot row is enabled");
        b.apply_change(row(true), t);
        let key = RowKey { group: b.run.as_ref().unwrap().activity.group_of(CINE), kind: 35, index: 9 };
        assert_eq!(b.rows.get(&key).and_then(|r| r.a.as_ref()).map(|(tag, i)| (*tag, i[0])), Some((0x8080_2317, 1)));
        b.on_client_message(&pickup(3642, MATERIAL + 1), 165, HOST, t);
        assert!(loot(&shared).is_empty(), "another material");
        b.on_client_message(&pickup(3642, MATERIAL), 165, HOST, t);
        b.on_client_message(&pickup(1851, MATERIAL), 165, HOST, t);
        assert_eq!(loot(&shared), vec![vec![MATERIAL]; 2]);
        // On a patrol the same report from the public area's connection counts no second time; one that only it brings counts.
        let ClientMessage::Other { struct_image, .. } = pickup(3642, MATERIAL) else { unreachable!() };
        b.on_incidents(&struct_image, true, t);
        assert_eq!(loot(&shared).len(), 3, "a mission counts it as before");
        Arc::get_mut(&mut b.config).expect("one owner").patrols = Some(Patrols::default());
        b.run.as_mut().expect("running").activity.activity = "patrol_deltas_com01".into();
        b.on_client_message(&pickup(3642, MATERIAL), 165, HOST, t);
        b.on_incidents(&struct_image, true, t);
        assert_eq!(loot(&shared).len(), 4, "the second connection's copy");
        b.on_incidents(&struct_image, true, t);
        assert_eq!(loot(&shared).len(), 5);
        b.apply_change(row(false), t);
        b.on_client_message(&pickup(3642, MATERIAL), 165, HOST, t);
        assert_eq!(loot(&shared).len(), 5, "disabled again");
    }

    /// A bridge that stops does not take a newer bridge's registration under the same id with it.
    #[test]
    fn a_stopped_bridge_does_not_remove_a_newer_ones_link() {
        const MISSION: u64 = 0xD1A0_0000_0000_7E60;
        let (shared_a, shared_b) = (Arc::new(Mutex::new(Shared::default())), Arc::new(Mutex::new(Shared::default())));
        let (mut a, mut b) = (bridge(&shared_a, false), bridge(&shared_b, false));
        a.set_interactable(true);
        b.set_interactable(true);
        let t = Instant::now();
        a.on_client_message(&join(1), 165, MISSION, t);
        b.on_client_message(&join(2), 165, MISSION, t);
        drop(a);
        assert!(interaction_links().deliver(MISSION, 5), "the newer bridge is still linked");
        drop(b);
        assert!(!interaction_links().deliver(MISSION, 5));
    }

    /// A public instance's delivery through the process-wide link: the mission bridge registers
    /// under its host id (a value of this test's own, as other tests' bridges use `HOST`), and the
    /// queued hash reaches its sidecar on the next poll; a stopped bridge leaves the link.
    #[test]
    fn a_delivery_through_the_link_reaches_the_mission_bridge_and_a_stopped_one_is_gone() {
        const MISSION: u64 = 0xD1A0_0000_0000_7E57;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_interactable(true);
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, MISSION, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        shared.lock().unwrap().sent.clear();
        assert!(interaction_links().deliver(MISSION, 0x2468_ACE0));
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert_eq!(interactions(&shared), vec![vec![0x2468_ACE0]]);
        let key = player_key(&b.players[0]);
        let report = PublicInteraction {
            hash: None, player: Some(player_key_bytes(&b.players[0]).unwrap()), at: Some([3.0, -4.0, 5.0]),
        };
        assert!(interaction_links().deliver_use(MISSION, report));
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert_eq!(interactions(&shared), vec![vec![0x2468_ACE0]], "other activities ignore nameless public uses");
        b.run.as_mut().unwrap().activity.activity = "raid_promise".into();
        assert!(interaction_links().deliver_use(MISSION, report));
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert!(shared.lock().unwrap().sent.iter().any(|m| matches!(m,
            HostMsg::Interaction { names, key: Some(player), at, .. } if names.is_empty() && *at == report.at && player == &key
        )));
        drop(b);
        assert!(!interaction_links().deliver(MISSION, 0x2468_ACE0), "the bridge stopped");
        assert!(!interaction_links().deliver(0xD1A0_0000_0000_7E58, 1), "an unknown mission host");
    }

    // ── D1_AH_SCRIPTS_PUBLIC_INCIDENTS: a public instance's incidents reach the mission bridge ──

    fn image_of(m: ClientMessage) -> Vec<u8> {
        match m {
            ClientMessage::Other { struct_image, .. } => struct_image,
            _ => unreachable!(),
        }
    }

    /// Deliveries reach a live bridge; a dropped bridge and an unknown host are refused.
    #[test]
    fn an_incident_delivery_reaches_a_live_bridge_and_a_dropped_one_is_gone() {
        const MISSION: u64 = 0xD1A0_0000_0000_7EB1; // synthetic id
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_public_incidents(true);
        let t = Instant::now();
        b.on_client_message(&join(1), 165, MISSION, t);
        let image = image_of(incident(566, None));
        assert!(interaction_links().deliver_incidents(MISSION, &image, None));
        drop(b);
        assert!(!interaction_links().deliver_incidents(MISSION, &image, None), "the bridge stopped");
        assert!(!interaction_links().deliver_incidents(0xD1A0_0000_0000_7EB2, &image, None), "an unknown mission host");
    }

    /// A 3403 trigger delivered through the link reaches the scripts like the bridge's own
    /// connection's, and opens the device wait for its row.
    #[test]
    fn a_trigger_delivered_through_the_incident_link_reaches_the_scripts() {
        const MISSION: u64 = 0xD1A0_0000_0000_7EB3; // synthetic id
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_public_incidents(true);
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, MISSION, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        shared.lock().unwrap().sent.clear();
        // The same values as the translation test's 3403 (synthetic).
        let image = image_of(incident(3403, Some((0x992B_B471, 0x1D, 34))));
        assert!(interaction_links().deliver_incidents(MISSION, &image, None));
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        let s = shared.lock().unwrap();
        assert!(
            s.sent.contains(&HostMsg::Trigger { bundle: 0x992B_B471, type_index: 34, key: None }),
            "the trigger reached the scripts: {:?}",
            s.sent
        );
    }

    /// An interaction image through the incident link is not sent a second time (the public
    /// instance's `forward_interaction` already delivers it); the same image on the bridge's own
    /// connection is.
    #[test]
    fn an_interaction_through_the_incident_link_is_not_sent_twice() {
        const MISSION: u64 = 0xD1A0_0000_0000_7EB4; // synthetic id
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_public_incidents(true);
        b.set_interactable(true);
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, MISSION, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        shared.lock().unwrap().sent.clear();
        let mut body = vec![0u8; 64];
        for i in 0..32 {
            if (0x1357_9BDFu32 >> (31 - i)) & 1 == 1 {
                body[(303 + i) / 8] |= 0x80 >> ((303 + i) % 8);
            }
        }
        // 0x1357_9BDF is a synthetic hash (the same as the state test's).
        let image = crate::state::incident_image(crate::state::INCIDENT_INTERACTION, &body);
        assert!(interaction_links().deliver_incidents(MISSION, &image, None));
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert!(interactions(&shared).is_empty(), "not via the incident link");
        b.on_client_message(&ClientMessage::Other { user_defined_type: 18, struct_image: image }, 165, MISSION, t);
        assert_eq!(interactions(&shared), vec![vec![0x1357_9BDF]], "its own connection still sends it");
    }

    /// Knob off: the bridge registers nothing, so nothing is delivered.
    #[test]
    fn with_the_knob_off_no_incident_link_is_registered() {
        const MISSION: u64 = 0xD1A0_0000_0000_7EB5; // synthetic id
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_public_incidents(false);
        let t = Instant::now();
        b.on_client_message(&join(1), 165, MISSION, t);
        assert!(!interaction_links().deliver_incidents(MISSION, &image_of(incident(566, None)), None));
    }

    /// A public instance's squad count through the sense link reaches the scripts like the
    /// bridge's own connection's.
    #[test]
    fn a_squad_count_delivered_through_the_sense_link_reaches_the_scripts() {
        const MISSION: u64 = 0xD1A0_0000_0000_7EB6; // synthetic id
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_public_sense(true);
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, MISSION, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        shared.lock().unwrap().sent.clear();
        // The same synthetic values as squad_counts_go_to_the_sidecar_by_bundle.
        let counts = [crate::sense::SquadCount { group: 0x9243_DFFB, kind: 1, index: 17, live: 0 }];
        assert!(interaction_links().deliver_senses(MISSION, &counts, &[], &[], &[]));
        run_for(&mut b, &mut t, 0.5, &mut Vec::new());
        assert!(
            shared.lock().unwrap().sent.contains(&HostMsg::SquadAlive { bundle: 0x9243_DFFB, type_index: 17, count: 0 }),
            "the count reached the scripts"
        );
        drop(b);
        assert!(!interaction_links().deliver_senses(MISSION, &counts, &[], &[], &[]), "a stopped bridge is gone from the link");
    }

    /// What a game says of the mission's own object in a public area (it stands, it is gone) reaches the scripts too.
    #[test]
    fn a_public_areas_word_on_the_missions_object_reaches_the_scripts() {
        const MISSION: u64 = 0xD1A0_0000_0000_7EB8; // synthetic id
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_public_sense(true);
        b.set_object_states(true);
        let mut t = Instant::now();
        b.on_client_message(&join(1), 165, MISSION, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        b.apply(placement_and_filter(), t);
        let group = b.run.as_ref().expect("run").activity.group_of(PLACED);
        let mut said = |incarnation: u32, stands: u8| {
            shared.lock().unwrap().sent.clear();
            let image = [&incarnation.to_le_bytes()[..], &[stands, 0, 0, 0]].concat();
            let rows = [crate::sense::RowStateSense { group, kind: 4, index: 52, image }];
            assert!(interaction_links().deliver_senses(MISSION, &[], &[], &[], &rows));
            run_for(&mut b, &mut t, 0.5, &mut Vec::new());
            let sent = shared.lock().unwrap().sent.clone();
            sent.into_iter().filter(|m| matches!(m, HostMsg::ObjectAlive { .. })).collect::<Vec<_>>()
        };
        let alive = |alive| vec![HostMsg::ObjectAlive { bundle: PLACED, type_index: 52, alive }];
        assert!(said(0, 0).is_empty(), "not made yet");
        assert_eq!(said(1, 1), alive(true));
        assert_eq!(said(1, 0), alive(false));
    }

    /// Knob off: the bridge registers no sense queue.
    #[test]
    fn with_the_knob_off_no_sense_link_is_registered() {
        const MISSION: u64 = 0xD1A0_0000_0000_7EB7; // synthetic id
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_public_sense(false);
        let t = Instant::now();
        b.on_client_message(&join(1), 165, MISSION, t);
        let counts = [crate::sense::SquadCount { group: 0x9243_DFFB, kind: 1, index: 17, live: 0 }];
        assert!(!interaction_links().deliver_senses(MISSION, &counts, &[], &[], &[]));
    }

    // ── D1_AH_SCRIPTS_READY_ON_SENSE: ready on the client's second, changed sense of its player row ──

    fn ready_bridge(shared: &Arc<Mutex<Shared>>, on: bool) -> ScriptBridge {
        let mut b = bridge_delayed(shared, false, false, profile_reveal(true), Duration::from_secs(10));
        b.set_ready_on_sense(on);
        b.set_start_on_sense(on);
        b
    }

    fn start_sent(shared: &Arc<Mutex<Shared>>) -> bool {
        shared.lock().unwrap().sent.iter().any(|m| matches!(m, HostMsg::Start))
    }

    /// The decoded entry of the client's player row (the lifetime's group, kind 0xC, slot 5).
    fn row_sense(b: &ScriptBridge, tail: u8) -> Vec<PlayerRowSense> {
        let group = b.run.as_ref().expect("joined").activity.lifetime.group;
        vec![PlayerRowSense { group, index: 5, image: vec![0x64, 0x54, tail] }]
    }

    /// Every `players` message sent, as (key, ready) lists.
    fn players_sent(shared: &Arc<Mutex<Shared>>) -> Vec<Vec<(String, bool)>> {
        shared
            .lock()
            .unwrap()
            .sent
            .iter()
            .filter_map(|m| match m {
                HostMsg::Players { players } => Some(players.iter().map(|p| (p.key.clone(), p.ready)).collect()),
                _ => None,
            })
            .collect()
    }

    const KEY1: &str = "0101010101010101";
    const KEY2: &str = "0202020202020202";

    #[test]
    fn ready_on_sense_off_keeps_the_start_cushion_and_ready_at_the_start() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = ready_bridge(&shared, false);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        b.client_sensed(t);
        let rows = row_sense(&b, 0);
        b.player_row_sense(KEY1, &rows, t);
        run_for(&mut b, &mut t, 5.0, &mut wire);
        assert!(!start_sent(&shared), "the sense changes nothing: the cushion still counts");
        run_for(&mut b, &mut t, 6.0, &mut wire);
        assert!(start_sent(&shared));
        assert_eq!(players_sent(&shared), vec![vec![(KEY1.to_string(), true)]], "ready at the start, as ever");
    }

    #[test]
    fn with_start_on_sense_the_first_player_row_sense_starts_the_scripts_and_only_a_changed_second_makes_ready() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = ready_bridge(&shared, true);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        assert!(!start_sent(&shared), "no cushion elapsed and no sense yet");
        // A frame with no player row (other kinds) is no sense of it.
        b.player_row_sense(KEY1, &[], t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        assert!(!start_sent(&shared));
        let first = row_sense(&b, 0);
        b.player_row_sense(KEY1, &first, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert!(start_sent(&shared), "started at the first sense, no cushion");
        assert_eq!(players_sent(&shared), vec![vec![(KEY1.to_string(), false)]]);
        // The same image again (a later sense that did not change): still not ready.
        b.player_row_sense(KEY1, &first, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(players_sent(&shared).len(), 1);
        // Other rows of the kind are not the client's row.
        let other = vec![PlayerRowSense { index: 6, image: vec![9], ..first[0].clone() }, PlayerRowSense { group: 1, image: vec![9], ..first[0].clone() }];
        b.player_row_sense(KEY1, &other, t);
        assert_eq!(players_sent(&shared).len(), 1);
        // A changed image: ready, once.
        let second = row_sense(&b, 8);
        b.player_row_sense(KEY1, &second, t);
        b.player_row_sense(KEY1, &row_sense(&b, 9), t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(players_sent(&shared), vec![vec![(KEY1.to_string(), false)], vec![(KEY1.to_string(), true)]]);
    }

    #[test]
    fn without_start_on_sense_the_first_sense_waits_for_the_cushion_and_a_changed_second_makes_ready() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = ready_bridge(&shared, true);
        b.set_start_on_sense(false);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        let first = row_sense(&b, 0);
        b.player_row_sense(KEY1, &first, t);
        run_for(&mut b, &mut t, 5.0, &mut wire);
        assert!(!start_sent(&shared), "the first sense does not start the scripts: the cushion still counts");
        run_for(&mut b, &mut t, 6.0, &mut wire);
        assert!(start_sent(&shared), "started once the cushion passed");
        assert_eq!(players_sent(&shared), vec![vec![(KEY1.to_string(), false)]], "not ready at the start");
        // No second sense: the stand-in ready counts from the start, not from the first sense.
        let started = t;
        while t < started + Duration::from_secs(55) {
            run_for(&mut b, &mut t, 1.0, &mut wire);
        }
        assert_eq!(players_sent(&shared).len(), 1, "the stand-in ready waits six start delays after the start");
        run_for(&mut b, &mut t, 10.0, &mut wire);
        assert_eq!(players_sent(&shared), vec![vec![(KEY1.to_string(), false)], vec![(KEY1.to_string(), true)]]);
        // A changed second sense instead (a fresh bridge): ready at once, before any stand-in.
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = ready_bridge(&shared, true);
        b.set_start_on_sense(false);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        let first = row_sense(&b, 0);
        b.player_row_sense(KEY1, &first, t);
        run_for(&mut b, &mut t, 12.0, &mut wire);
        assert_eq!(players_sent(&shared), vec![vec![(KEY1.to_string(), false)]]);
        let second = row_sense(&b, 8);
        b.player_row_sense(KEY1, &second, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(players_sent(&shared), vec![vec![(KEY1.to_string(), false)], vec![(KEY1.to_string(), true)]]);
    }

    #[test]
    fn a_second_sense_on_a_linked_public_instance_makes_the_mission_bridge_ready_once() {
        const MISSION: u64 = 0xD1A0_0000_0000_7E70;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = ready_bridge(&shared, true);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(1), 165, MISSION, t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        let first = row_sense(&b, 0);
        b.player_row_sense(KEY1, &first, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert!(interaction_links().deliver_ready(MISSION, KEY1, 0xA11C));
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(players_sent(&shared).last(), Some(&vec![(KEY1.to_string(), true)]));
        let n = players_sent(&shared).len();
        // The mission connection's own second sense comes after: a no-op.
        let second = row_sense(&b, 8);
        b.player_row_sense(KEY1, &second, t);
        assert!(interaction_links().deliver_ready(MISSION, KEY1, 0xA11C));
        run_for(&mut b, &mut t, 0.5, &mut wire);
        assert_eq!(players_sent(&shared).len(), n, "the second report is a no-op");
        drop(b);
        assert!(!interaction_links().deliver_ready(MISSION, KEY1, 0xA11C), "the bridge stopped");
    }

    #[test]
    fn the_public_instances_tracker_sees_the_second_changed_sense_in_any_group() {
        let mut tr = PlayerRowTracker::default();
        let row = |tail: u8| vec![PlayerRowSense { group: 0xEAAF_16E2, index: 0, image: vec![1, 2, tail] }];
        assert_eq!(tr.observe(&[], None), RowSense::None);
        assert_eq!(tr.observe(&row(0), None), RowSense::First);
        assert_eq!(tr.observe(&row(0), None), RowSense::Same);
        assert_eq!(tr.observe(&row(8), None), RowSense::Changed);
        assert_eq!(tr.observe(&row(9), None), RowSense::None, "reported once");
    }

    #[test]
    fn with_no_second_sense_the_player_is_ready_six_start_delays_after_the_first() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = ready_bridge(&shared, true);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(1), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        let first = row_sense(&b, 0);
        b.player_row_sense(KEY1, &first, t);
        let at = t;
        while t < at + Duration::from_secs(59) {
            run_for(&mut b, &mut t, 1.0, &mut wire);
        }
        assert_eq!(players_sent(&shared), vec![vec![(KEY1.to_string(), false)]]);
        run_for(&mut b, &mut t, 7.0, &mut wire);
        assert_eq!(players_sent(&shared), vec![vec![(KEY1.to_string(), false)], vec![(KEY1.to_string(), true)]]);
    }

    #[test]
    fn two_players_are_ready_only_when_both_are() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = ready_bridge(&shared, true);
        let (mut t, mut wire) = (Instant::now(), Vec::new());
        b.on_client_message(&join(1), 165, HOST, t);
        b.on_client_message(&join(2), 165, HOST, t);
        run_for(&mut b, &mut t, 1.0, &mut wire);
        let first = row_sense(&b, 0);
        b.player_row_sense(KEY1, &first, t);
        run_for(&mut b, &mut t, 0.5, &mut wire);
        let both = |a: bool, c: bool| vec![(KEY1.to_string(), a), (KEY2.to_string(), c)];
        assert_eq!(players_sent(&shared), vec![both(false, false)]);
        let second = row_sense(&b, 8);
        b.player_row_sense(KEY1, &second, t);
        assert_eq!(players_sent(&shared).last(), Some(&both(true, false)), "one of two is not all ready");
        b.player_row_sense(KEY2, &first, t);
        assert_eq!(players_sent(&shared).last(), Some(&both(true, false)));
        b.player_row_sense(KEY2, &second, t);
        assert_eq!(players_sent(&shared).last(), Some(&both(true, true)));
    }

    // ── D1_AH_SCRIPTS_INTERACTABLE: the mission's rows and flags on the public instance ──

    type SeenFrames = Arc<Mutex<Vec<Vec<d1_oracle::sensor::SensorClientRef>>>>;

    /// A mission bridge (knob `on`) whose own list names no placement and no filter of `PLACED`,
    /// joined as `mission` and polled once (its link is registered then).
    fn routing_bridge(shared: &Arc<Mutex<Shared>>, mission: u64, on: bool) -> (ScriptBridge, Instant) {
        let mut list = String::from("@authority 13\n@phase 0\n0x2fe7dbe6 0x6 0 1 0\n0x4786c0e0 0xf 0 1 0\n");
        for i in 5..21 {
            list.push_str(&format!("0x4786c0e0 0xc {i} 1 0\n"));
        }
        let activity = ScriptedActivity::parse_with(GAMEPLAY_LINE, &base(), &|_| Ok(list.clone()), None).unwrap();
        let mut b = bridge_delayed(shared, false, false, activity, Duration::from_secs(3600));
        b.set_interactable(on);
        let mut t = Instant::now();
        b.on_client_message(&join(7), 165, mission, t);
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        (b, t)
    }

    /// A public instance of `mission` (knob `on`) for region 56 of Earth, whose list is the 16
    /// player records and the placement and filter of `group`. Returns it with the frames its
    /// encoder was asked for (the first is the full list the client gets).
    fn routed_public(mission: u64, group: u32, on: bool) -> (crate::public_host::PublicHost, SeenFrames) {
        use crate::public_host::*;
        use crate::public_registry::{InstanceKey, PublicRegistry};
        let mut text = String::new();
        for i in 0..16 {
            text.push_str(&format!("0xeaaf16e2 0xc {i} 1 0\n"));
        }
        text.push_str(&format!("{group:#x} 0x4 51 1 0\n{group:#x} 0x4 52 1 0\n{group:#x} 0x21 71 1 0\n"));
        let key = InstanceKey::Bubble { destination: crate::open_world::Destination::Earth, region: 56 };
        let list = PublicRegionList::parse(key, "t", &text);
        let seen: SeenFrames = Arc::default();
        let log = seen.clone();
        let encode: PersonalEncoder = Arc::new(move |_, clients| {
            log.lock().unwrap().push(clients.to_vec());
            Ok(vec![0x56])
        });
        let frames = HashMap::from([(key, Ok(vec![0x56]))]);
        let mut p = PublicHost::new(Arc::new(frames), Arc::new(Mutex::new(PublicRegistry::new(1))))
            .with_personal_frames(&[list], encode);
        p.set_interactable(on);
        let mut img = vec![0u8; 0x100];
        img[JOIN_SESSION_TYPE] = 3;
        img[JOIN_MISSION_HOST..JOIN_MISSION_HOST + 8].copy_from_slice(&mission.to_le_bytes());
        img[JOIN_IDENTITY + 0x18..JOIN_IDENTITY + 0x20].copy_from_slice(&0xD100_0000_0000_0201u64.to_le_bytes());
        let now = Instant::now();
        let id = 0xD1A0_0000_0000_0900 + (mission & 0xFF);
        p.on_join(&img, "act_cosmo_m1_dome_a", id, now);
        let mut udt21 = vec![0u8; 0x220];
        udt21[0x158..0x15C].copy_from_slice(&56u32.to_le_bytes());
        udt21[0x15C..0x160].copy_from_slice(&0x811C_9DC5u32.to_le_bytes());
        let frame = p.on_slice_report("act_cosmo_m1_dome_a", &udt21, id, None, now);
        assert!(matches!(frame, Some(Ok(_))), "{frame:?}");
        (p, seen)
    }

    fn entry<'a>(clients: &'a [d1_oracle::sensor::SensorClientRef], hash: u32, kind: u8, sub: i16) -> &'a d1_oracle::sensor::SensorClientRef {
        clients.iter().find(|c| (c.name_hash, c.name_i8, c.name_sub) == (hash, kind, sub)).expect("listed")
    }

    fn placement_and_filter() -> SidecarMsg {
        let mut created = placement_change();
        created.state = serde_json::json!({"incarnation": 1, "present": true});
        SidecarMsg::Rows { changes: vec![created, filter_change(), placement_change()] }
    }

    #[test]
    fn a_row_the_mission_list_lacks_reaches_the_public_instance_that_lists_it() {
        const MISSION: u64 = 0xD1A0_0000_0000_7F01;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, t) = routing_bridge(&shared, MISSION, true);
        let group = b.run.as_ref().expect("run").activity.group_of(PLACED);
        let (mut p, seen) = routed_public(MISSION, group, true);
        // Another public instance whose join names a mission host with no bridge: nothing for it.
        let (mut stray, _) = routed_public(MISSION + 1, group, true);
        assert!(entry(&seen.lock().unwrap()[0], group, 4, 52).a_value.is_none(), "the list starts with no value");
        assert!(p.take_routed_delta().is_empty());

        b.apply(placement_and_filter(), t);
        let key = RowKey { group, kind: 4, index: 52 };
        let held = b.rows().get(&key).cloned().expect("the bridge keeps its own held-back copy");
        assert!(!b.rows().is_listed(&key), "the mission's own list does not name it");

        let delta = p.take_routed_delta();
        let names: Vec<_> = delta.iter().map(|c| (c.name_i8, c.name_sub)).collect();
        assert_eq!(names, vec![(4, 52), (0x21, 71)], "the placement and its filter, as one delta");
        assert_eq!(entry(&delta, group, 4, 52).a_value, held.a, "the bridge's value, unchanged");
        assert!(entry(&delta, group, 0x21, 71).a_value.is_some());
        assert!(p.take_routed_delta().is_empty(), "once");
        assert!(stray.take_routed_delta().is_empty(), "not linked: stays held back");
        // A key neither lists (placement 53 is not in the public list) stays held back.
        let mut other = placement_change();
        other.item.type_index = 53;
        b.apply(SidecarMsg::Rows { changes: vec![other] }, t);
        assert!(p.take_routed_delta().is_empty());
    }

    /// #1551: a console armed while the client stands in the public area is in the mission's list too.
    #[test]
    fn a_console_both_lists_name_reaches_the_public_instance() {
        const MISSION: u64 = 0xD1A0_0000_0000_7F06;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, t) = routing_bridge(&shared, MISSION, true);
        let group = b.run.as_ref().expect("run").activity.group_of(PLACED);
        let (mut p, _) = routed_public(MISSION, group, true);
        let bare = |kind, index| (RowKey { group, kind, index }, Row { has_a: true, has_b: false, a: None, b: None });
        b.rows.relist(vec![bare(4, 51), bare(4, 52), bare(0x21, 71)], &[]);
        assert!(b.rows().is_listed(&RowKey { group, kind: 4, index: 52 }), "the mission's own list names it");

        b.apply(placement_and_filter(), t);
        let names: Vec<_> = p.take_routed_delta().iter().map(|c| (c.name_i8, c.name_sub)).collect();
        assert_eq!(names, vec![(4, 52), (0x21, 71)], "the console and its filter");

        // A listed object that is no console stays the mission's own.
        let mut prop = placement_change();
        prop.item.type_index = 51;
        prop.state = serde_json::json!({"incarnation": 1, "present": true});
        b.apply(SidecarMsg::Rows { changes: vec![prop] }, t);
        assert!(p.take_routed_delta().is_empty());

        // A wipe takes the console back: by a fresh object without an interactable, or by a cleared row.
        let object = |d: Vec<d1_oracle::sensor::SensorClientRef>| d.iter().any(|c| (c.name_i8, c.name_sub) == (4, 52));
        let mut back = placement_change();
        back.state = serde_json::json!({"incarnation": 2, "present": true});
        b.apply(SidecarMsg::Rows { changes: vec![back] }, t);
        assert!(object(p.take_routed_delta()), "the fresh object");
        b.apply(placement_and_filter(), t);
        assert!(object(p.take_routed_delta()), "armed again");
        b.apply(SidecarMsg::RowsCleared { items: vec![placement_change().item] }, t);
        assert!(object(p.take_routed_delta()), "the cleared console");
    }

    #[test]
    fn a_public_instance_created_later_gets_the_current_values() {
        const MISSION: u64 = 0xD1A0_0000_0000_7F02;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, t) = routing_bridge(&shared, MISSION, true);
        let group = b.run.as_ref().expect("run").activity.group_of(PLACED);
        b.apply(placement_and_filter(), t);
        b.apply(flag(TEST_FLAG, true), t);
        let held = b.rows().get(&RowKey { group, kind: 4, index: 52 }).cloned().unwrap();
        let (mut p, seen) = routed_public(MISSION, group, true);
        let first = seen.lock().unwrap()[0].clone();
        assert_eq!(entry(&first, group, 4, 52).a_value, held.a, "the first full list already carries it");
        assert!(entry(&first, group, 0x21, 71).a_value.is_some());
        let player = entry(&first, 0xeaaf16e2, 0xc, 0).a_value.clone().expect("the client's own player row");
        assert_eq!((u32_at(&player.1, 0x4C), u32_at(&player.1, 0x50)), (1, TEST_FLAG), "and the flag");
        assert!(p.take_routed_delta().is_empty(), "nothing more is due");
    }

    /// A row a wipe clears goes back to the default in the public area that serves it, and in an instance opened later.
    #[test]
    fn a_row_a_wipe_clears_does_not_stay_in_the_public_area() {
        const MISSION: u64 = 0xD1A0_0000_0000_7F08;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, t) = routing_bridge(&shared, MISSION, true);
        let group = b.run.as_ref().expect("run").activity.group_of(PLACED);
        let (mut p, _) = routed_public(MISSION, group, true);
        let mut prop = placement_change();
        prop.item.type_index = 51;
        prop.state = serde_json::json!({"incarnation": 1, "present": true});
        let item = prop.item;
        b.apply(SidecarMsg::Rows { changes: vec![prop] }, t);
        assert!(entry(&p.take_routed_delta(), group, 4, 51).a_value.is_some());
        b.apply(SidecarMsg::RowsCleared { items: vec![item] }, t);
        assert!(entry(&p.take_routed_delta(), group, 4, 51).a_value.is_none(), "back to the default");
        let (_, seen) = routed_public(MISSION, group, true);
        assert!(entry(&seen.lock().unwrap()[0], group, 4, 51).a_value.is_none(), "and so in a new instance");
    }

    #[test]
    fn the_mission_flags_are_mirrored_into_the_public_player_row() {
        const MISSION: u64 = 0xD1A0_0000_0000_7F03;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, t) = routing_bridge(&shared, MISSION, true);
        let group = b.run.as_ref().expect("run").activity.group_of(PLACED);
        let (mut p, seen) = routed_public(MISSION, group, true);
        let before = entry(&seen.lock().unwrap()[0], 0xeaaf16e2, 0xc, 0).a_value.clone().unwrap();
        assert_eq!(u32_at(&before.1, 0x4C), 0);
        let flags_of = |d: &[d1_oracle::sensor::SensorClientRef]| {
            let c = entry(d, 0xeaaf16e2, 0xc, 0);
            let (tag, image) = c.a_value.clone().unwrap();
            assert_eq!(tag, crate::row_encoders::TAG_PLAYER_BUNDLE);
            (u32_at(&image, 0x4C), u32_at(&image, 0x50), u32_at(&image, 0x54), image)
        };
        b.apply(flag(TEST_FLAG, true), t);
        let d = p.take_routed_delta();
        assert_eq!(d.len(), 1, "only the player row");
        let (n, first, _, image) = flags_of(&d);
        assert_eq!((n, first), (1, TEST_FLAG));
        let mut want = before.1.clone();
        crate::row_encoders::set_player_flags(&mut want, &[TEST_FLAG]);
        assert_eq!(image, want, "only the flag list changed (the client's key stays)");
        b.apply(flag(7, true), t);
        assert_eq!(flags_of(&p.take_routed_delta()).0, 2);
        b.apply(flag(TEST_FLAG, false), t);
        b.apply(flag(7, false), t);
        let (n, first, second, image) = flags_of(&p.take_routed_delta());
        assert_eq!((n, first, second), (0, 0, 0), "cleared with the objective");
        assert_eq!(image, before.1);
    }

    /// The area's own run may have placed the squad already: the mission's first placement has to differ from that one.
    #[test]
    fn a_missions_squad_in_a_public_area_counts_from_a_number_of_its_own() {
        const MISSION: u64 = 0xD1A0_0000_0000_7F06;
        let shared = Arc::new(Mutex::new(Shared::default()));
        let (mut b, t) = routing_bridge(&shared, MISSION, true);
        b.encoders.set_squad_generation(true);
        b.beside_ambient = Some(5_000);
        let group = b.run.as_ref().expect("run").activity.group_of(PLACED);
        let change = |index: i16, wave: u64| {
            let mut c = placement_change();
            c.kind = "squad".into();
            (c.item.type_id, c.item.type_index) = (crate::row_encoders::KIND_SQUAD, index);
            c.state = serde_json::json!({"wave": wave, "bodies": 1, "roster": [1], "placedAt": 10 + wave});
            c
        };
        let listed = RowKey { group, kind: crate::row_encoders::KIND_SQUAD, index: 61 };
        b.rows.list_for_test(listed);
        b.apply(SidecarMsg::Rows { changes: vec![change(60, 0), change(61, 0)] }, t);
        let of = |b: &ScriptBridge, index: i16| b.encoders.squad_wire(&RowKey { index, ..listed }).unwrap().generation;
        assert_eq!((of(&b, 60), of(&b, 61)), (5_001, 1));
        b.apply(SidecarMsg::Rows { changes: vec![change(60, 1)] }, t);
        assert_eq!(of(&b, 60), 5_002, "the next wave is the next number");
    }

    #[test]
    fn with_the_knob_off_nothing_is_routed() {
        const MISSION: u64 = 0xD1A0_0000_0000_7F04;
        for (bridge_on, public_on) in [(false, true), (true, false)] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let (mut b, t) = routing_bridge(&shared, MISSION + u64::from(bridge_on), bridge_on);
            let group = b.run.as_ref().expect("run").activity.group_of(PLACED);
            let (mut p, seen) = routed_public(MISSION + u64::from(bridge_on), group, public_on);
            b.apply(placement_and_filter(), t);
            b.apply(flag(TEST_FLAG, true), t);
            assert!(p.take_routed_delta().is_empty(), "bridge {bridge_on}, public {public_on}");
            assert!(entry(&seen.lock().unwrap()[0], group, 4, 52).a_value.is_none());
        }
    }

    // ── D1_AH_HARD_WIPE: the live host's timed wipe (wipe contract) ──

    /// A patrol race's spike, armed again soon after a Guardian went through it: the client's clock runs ahead of our stamps.
    #[test]
    fn a_trigger_armed_again_is_newer_than_its_last_report() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        let mut t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        b.on_client_message(&slice(25), 165, HOST, t);
        run_for(&mut b, &mut t, 3.0, &mut Vec::new());
        let key = RowKey { group: b.run.as_ref().expect("run").activity.group_of(CINE), kind: 29, index: 5 };
        let arm = |b: &mut ScriptBridge, t: Instant| {
            let armed = b.rows.tick(t);
            b.apply(SidecarMsg::Rows { changes: vec![change("playerTrigger", 5, 29, serde_json::json!({"enabled": true, "armedAt": armed}))] }, t);
            let (_, image) = b.rows.get(&key).and_then(|r| r.a.clone()).expect("its value");
            (armed, u32::from_le_bytes(image[4..8].try_into().unwrap()))
        };
        let (ours, sent) = arm(&mut b, t);
        assert_eq!(sent, ours, "never reported: the scripts' own tick");
        run_for(&mut b, &mut t, 1.0, &mut Vec::new());
        t += Duration::from_secs(2); // no frame since: the client's clock ran on at its own rate
        let told = b.rows.client_tick(t);
        assert!(told > b.rows.tick(t), "ahead of our stamp");
        b.on_client_message(&incident(known::PLAYER_TRIGGER.index, Some((key.group, 29, 5))), 165, HOST, t);
        let (ours, sent) = arm(&mut b, t);
        assert!(sent > told && sent > ours, "{sent} after the report at {told}");
        t += Duration::from_secs(60);
        let (ours, sent) = arm(&mut b, t);
        assert_eq!(sent, ours, "long after it: the scripts' own tick again");
    }

    /// The bodies' key in tests: what `wipe_incident_key` makes of the test bridge's host id.
    fn wipe_key() -> [u8; 8] {
        wipe_incident_key(HOST)
    }

    /// The incident ids and body bytes of a udt 18 struct image (`incident_image`'s layout).
    fn unpack(image: &[u8]) -> (u32, Vec<u8>) {
        let id = u32::from_le_bytes(image[4..8].try_into().unwrap());
        let n = u32::from_le_bytes(image[0xD4..0xD8].try_into().unwrap()) as usize;
        (id, image[0xD8..0xD8 + n].to_vec())
    }

    /// One poll's worth of wire output, with the tick it came at.
    #[derive(Debug)]
    enum Out {
        Incident(u32, u32, Vec<u8>),
        /// A planned frame: (tick, stamp, generation, full, lifetime, hard-wipe image).
        Frame(u32, u32, u8, bool, Option<i8>, Option<Vec<u8>>),
    }

    struct WipeRig {
        b: ScriptBridge,
        t: Instant,
        out: Vec<Out>,
        seen_frames: usize,
        group: u32,
        /// The players' games finish the restart's area change at once.
        arrive: bool,
    }

    impl WipeRig {
        /// A started run (the reveal's world, send-unlisted so every row is in the plans), the hard-wipe
        /// row, a sequence, a trigger group and a player bundle in the table, armed.
        fn new(shared: &Arc<Mutex<Shared>>, knob: bool) -> Self {
            let mut b = bridge(shared, false);
            b.set_hard_wipe(knob);
            b.rows.set_send_unlisted(true);
            let mut t = Instant::now();
            let mut frames = Vec::new();
            b.on_client_message(&join(7), 165, HOST, t);
            b.on_client_message(&slice(25), 165, HOST, t);
            run_for(&mut b, &mut t, 3.0, &mut frames);
            let group = b.run.as_ref().expect("run").activity.group_of(CINE);
            let rows = |b: &mut ScriptBridge| {
                b.apply(
                    SidecarMsg::Rows {
                        changes: vec![
                            change("hardWipeGlobals", 1, 34, serde_json::json!({"enabled": true})),
                            change("sequence", 2, 5, serde_json::json!({"playing": {"id": 1, "startedAt": 305}})),
                            change("triggerGroup", 3, 30, serde_json::json!({"state": 2})),
                        ],
                    },
                    Instant::now(),
                );
            };
            rows(&mut b);
            b.rows.set(
                RowKey { group, kind: 12, index: 5 },
                Row { has_a: true, has_b: false, a: Some((crate::row_encoders::TAG_PLAYER_BUNDLE, vec![0x55; 0x78])), b: None },
            );
            b.apply(SidecarMsg::HardWipeArmed { armed: true }, t);
            let mut rig = Self { b, t, out: Vec::new(), seen_frames: 0, group, arrive: true };
            rig.step(0.5, shared); // the rows above go out; start from a quiet table
            rig.out.clear();
            rig
        }

        fn tick(&mut self) -> u32 {
            let t = self.t;
            self.b.rows.tick(t)
        }

        /// 100 ms polls for `secs`, recording incidents and planned frames.
        fn step(&mut self, secs: f32, shared: &Arc<Mutex<Shared>>) {
            let end = self.t + Duration::from_secs_f32(secs);
            while self.t < end {
                self.t += Duration::from_millis(100);
                if self.arrive && self.b.wipe.is_some_and(|w| w.step > 0) {
                    let all: Vec<_> = self.b.present().map(player_key_bytes).collect();
                    self.b.restart_arrivals.extend(all);
                }
                let frame = self.b.sensor_due(self.t);
                let tick = self.b.rows.tick(self.t);
                let s = shared.lock().unwrap();
                for plan in &s.frames[self.seen_frames..] {
                    let wipe = plan.entries.iter().find(|(k, _)| k.kind == 34).and_then(|(_, r)| r.a.as_ref().map(|(_, i)| i.clone()));
                    let stamp = frame.as_deref().map_or(0, stamp_of);
                    self.out.push(Out::Frame(tick, stamp, plan.gen, plan.full, lifetime_of(plan), wipe));
                }
                self.seen_frames = s.frames.len();
                drop(s);
                while let Some(i) = self.b.take_incident() {
                    let (id, body) = unpack(&i);
                    self.out.push(Out::Incident(tick, id, body));
                }
            }
        }

        fn incidents(&self) -> Vec<(u32, u32, Vec<u8>)> {
            self.out.iter().filter_map(|o| if let Out::Incident(t, id, b) = o { Some((*t, *id, b.clone())) } else { None }).collect()
        }

        fn frames(&self) -> Vec<(u32, u32, u8, bool, Option<i8>, Option<Vec<u8>>)> {
            self.out.iter().filter_map(|o| if let Out::Frame(a, b, c, d, e, f) = o { Some((*a, *b, *c, *d, *e, f.clone())) } else { None }).collect()
        }
    }

    fn le(b: &[u8], at: usize) -> u32 {
        u32::from_le_bytes(b[at..at + 4].try_into().unwrap())
    }

    #[test]
    fn the_wipe_bodies_are_the_pinned_bytes() {
        let key = wipe_key();
        let head = |c: u32| {
            let mut v = c.to_be_bytes().to_vec();
            v.push(0x60);
            v.extend_from_slice(&key);
            v
        };
        assert_eq!(key, HOST.to_be_bytes(), "the key is this host's id, never the captured one");
        let b = hard_wipe_body(60, key);
        assert_eq!((b.len(), &b[..13], &b[13..]), (21, head(60).as_slice(), &[0u8; 8][..]));
        assert_eq!(restart_body(61, key), head(61));
        assert_eq!(restart_body(61, key).len(), 13);
        // W1's Gorgons pair: indices 2 and 3 with the captured prefix 01 95 00 99 05.
        let p = insertion_point_body(62, 2, key).unwrap();
        assert_eq!(p.len(), 27);
        assert_eq!(&p[..13], head(62).as_slice());
        assert_eq!(&p[13..21], u64::from_be_bytes(key).wrapping_add(0x10).to_be_bytes(), "key + 0x10");
        assert_eq!(&p[21..], [0x01, 0x95, 0x00, 0x99, 0x05, 0x20], "W1 Gorgons: 019500990520");
        assert_eq!(insertion_point_body(1, 3, key).unwrap()[26], 0x30);
        assert_eq!(&insertion_point_body(1, 15, key).unwrap()[21..], [0x01, 0x95, 0x00, 0x99, 0x05, 0xF0]);
        assert!(insertion_point_body(1, 16, key).is_none(), "the checkpoint index is 4 bits");
    }

    #[test]
    fn the_wipe_incidents_are_in_the_catalogue() {
        let c = crate::incident_catalog::tests::synthetic();
        c.verify_known().unwrap();
        for (k, id, hash) in [
            (known::HARD_WIPE, 3026, 0xC446_E77Cu32),
            (known::INSERTION_POINT, 3732, 0xF41E_F26B),
            (known::RESTART_370, 370, 0x1866_3362),
        ] {
            assert_eq!((k.index, k.hash), (id, hash));
            assert_eq!(c.name_hash(id), Some(hash));
        }
        assert_eq!(host_line(&HostMsg::HardWipe), r#"{"type":"hard_wipe"}"#);
    }

    /// The whole wipe: a death report, the hard-wipe row's countdown, 3026 + 3732 at 7.0 s, the reset
    /// list (generation + 1, lifetime 0) and its repeat, lifetime 3 with 370, the idle row, and the
    /// respawn that ends it. Timings are in deciseconds of the table's clock.
    #[test]
    fn a_death_report_runs_the_whole_wipe_in_the_pinned_order() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.run.as_mut().unwrap().activity.activity = "raid_promise".into();
        let one = monitor_frame([1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0], vec![0, 1, 4]);
        let first = monitor_sent(&mut rig.b, &shared, &one, true);
        assert!(matches!(first.as_slice(), [HostMsg::PlayerMonitor { count: 1, .. }]));
        assert!(monitor_sent(&mut rig.b, &shared, &one, true).is_empty());
        let zone = RowKey { group: rig.group, kind: crate::row_encoders::KIND_SAFE_ZONE, index: 4 };
        rig.b.run.as_mut().unwrap().reports.zones.insert(zone, 1);
        let gen0 = rig.b.rows.generation();
        let key_seq = RowKey { group: rig.group, kind: 5, index: 2 };
        let key_tg = RowKey { group: rig.group, kind: 30, index: 3 };
        let key_pb = RowKey { group: rig.group, kind: 12, index: 5 };
        assert_ne!(rig.b.rows.get(&key_seq).unwrap().a.as_ref().unwrap().1[4], 0xFF, "the sequence plays");
        let (t0, host_counter) = (rig.tick(), (HOST & 0xFFFF) as u32);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        let s = t0 + WIPE_ROW_DELAY;
        assert_eq!(rig.b.wipe, Some(Wipe { start: s, step: 0, held: 0 }));
        rig.step(14.0, &shared);

        // The membership's restart: the reset list's generation, and back to normal play.
        let r = rig.b.world_restart().expect("a wipe restarts the world");
        assert_eq!((r.epoch, r.state(), r.tick), (gen0 + 1, 3, s + 70));

        // A member polled too late gets every step all the same, one membership each, once its client took the area up.
        let done = WorldRestart { step: 4, area: Some((120, 7)), request: 0, ..r };
        let mut sent = Some(WorldRestart { epoch: r.epoch - 1, ..done });
        let mut told = Vec::new();
        for (taken, busy) in [(0, 0), (0, 0), (0, 0), (r.epoch, 1), (r.epoch, 3), (r.epoch, 0), (r.epoch, 0)] {
            sent = Some(done.next_after(sent, taken, busy, ClientRestart::default()));
            told.push(sent.map(|t| (t.state(), t.request)).unwrap());
        }
        assert_eq!(told, [(1, 0), (2, 2), (3, 2), (4, 3), (0, 3), (0, 0), (0, 0)]);
        // Somebody who joined after it is asked nothing.
        assert_eq!(done.next_after(Some(done), 0, 0, ClientRestart::default()), done);
        // State 4 stays until this member's game has taken it: without it, its player lies there and its screen is black.
        let four = WorldRestart { step: 3, ..done };
        let own = |state, epoch| ClientRestart { state, epoch };
        let next = |own| done.next_after(Some(four), 0, 0, own).state();
        assert_eq!((next(own(3, r.epoch)), next(own(4, r.epoch)), next(own(0, r.epoch)), next(own(3, gen0))), (4, 4, 0, 0));

        // The incidents: 3026 then 3732 in one tick at start + 70, 370 at start + 96; one counter, +1 each.
        let inc = rig.incidents();
        let ids: Vec<(u32, u32)> = inc.iter().map(|(t, id, _)| (*t, *id)).collect();
        assert_eq!(ids, [(s + 70, 3026), (s + 70, 3732), (s + 96, 370)]);
        assert_eq!(inc[0].2, hard_wipe_body(host_counter, wipe_key()));
        assert_eq!(inc[1].2, insertion_point_body(host_counter + 1, 0, wipe_key()).unwrap(), "no encounter yet: index 0");
        assert_eq!(inc[2].2, restart_body(host_counter + 2, wipe_key()));

        // The frames: the countdown row, then the reset list with generation + 1 and lifetime 0, its
        // repeat, lifetime 3, and the idle row.
        let frames = rig.frames();
        let row_of = |f: &(u32, u32, u8, bool, Option<i8>, Option<Vec<u8>>)| f.5.clone().expect("the hard-wipe row is in the plan");
        let count = frames.iter().find(|f| f.0 == s).expect("the countdown row goes out at its start");
        let img = row_of(count);
        assert_eq!((&img[..4], img[4], le(&img, 8), le(&img, 12), le(&img, 0x14), le(&img, 0x18)), (&[1u8, 1, 0, 0][..], 1, 0xDA67_FA46, 0x2598_0646, 70, s));
        assert_eq!(f32::from_le_bytes(img[0x1C..].try_into().unwrap()), 1.0);
        let lists: Vec<_> = frames.iter().filter(|f| f.3 && f.4 == Some(0)).collect();
        assert_eq!(lists.len(), 2, "the reset list and its repeat: {frames:?}");
        assert_eq!((lists[0].0, lists[0].1, lists[0].2), (s + 72, s + 72, gen0 + 1), "gen + 1, stamp = start + 72");
        assert_eq!((lists[1].0, lists[1].2), (s + 87, gen0 + 1), "the identical list 1.5 s later");
        let reset = row_of(lists[0]);
        assert_eq!((&reset[..2], reset[4], le(&reset, 0x14)), (&[1u8, 0][..], 0, 0), "+0 = 1, +1 = 0, the timer idle");
        let live = frames.iter().find(|f| f.4 == Some(3) && f.0 == s + 96).expect("lifetime 3 with the 370");
        assert!(!live.3 && live.2 == gen0 + 1);
        let idle = frames.iter().find(|f| f.0 >= s + 98 && f.5.is_some()).expect("the idle row");
        assert_eq!((&row_of(idle)[..2], row_of(idle)[4]), (&[1u8, 1][..], 0), "+0 = 1, +1 = 1, idle timer");
        // The reset itself: sequence start -1 / step 0xFF, trigger group 0, bundle +8..+15 zeroed.
        let seq = rig.b.rows.get(&key_seq).unwrap().a.clone().unwrap().1;
        assert_eq!((le(&seq, 0), seq[4]), (0xFFFF_FFFF, 0xFF));
        assert_eq!(rig.b.rows.get(&key_tg).unwrap().a.clone().unwrap().1[8], 0);
        let pb = rig.b.rows.get(&key_pb).unwrap().a.clone().unwrap().1;
        assert_eq!((&pb[8..16], pb[7], pb[16]), (&[0u8; 8][..], 0x55, 0x55));
        // The scripts re-place the encounter when the lifetime 3 goes out.
        let sent = shared.lock().unwrap().sent.clone();
        assert_eq!(sent.iter().filter(|m| **m == HostMsg::HardWipe).count(), 1);
        assert!(!rig.b.run.as_ref().unwrap().reports.zones.contains_key(&zone));
        rig.b.on_sense_with(&crate::sense::player_monitor_counts(&one), &[], true);
        assert!(shared.lock().unwrap().sent.ends_with(&first), "the same count is fresh after a wipe");
        // The respawn ends it; another respawn changes nothing.
        assert!(rig.b.wipe.is_some_and(|w| w.step == 4), "waiting for the client's respawn");
        rig.b.on_client_message(&chain(&[566, 3615, 2014]), 165, HOST, rig.t);
        assert_eq!(rig.b.wipe, None);
        // The restart runs on to normal play without the wipe.
        rig.step(2.0, &shared);
        let r = rig.b.world_restart().unwrap();
        assert_eq!((r.epoch, r.state()), (gen0 + 1, 0));
        let mut m = crate::messages::ReplicateMembership { image: vec![0; crate::messages::ReplicateMembership::STRUCT_SIZE] };
        m.set_world_restart(&WorldRestart { step: 1, area: Some((120, 7)), request: 2, ..r }, true).unwrap();
        assert_eq!((&m.image[0x5008..0x500A], le(&m.image, 0x500C)), (&[gen0 + 1, 2][..], s + 70));
        assert_eq!((m.slice_request(), m.image[0x5014]), (Some((2, 120)), gen0 + 1));
        rig.step(3.0, &shared);
        assert!(rig.incidents().len() == 3, "no more incidents after the wipe");
    }

    #[test]
    fn a_wipe_waits_for_every_member_and_for_the_darkness() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&join(8), 165, HOST, rig.t);
        assert_eq!(rig.b.players.len(), 2);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        assert_eq!(rig.b.wipe, None, "one of two is dead");
        // The first member respawns (a revive): the count falls back.
        rig.b.on_client_message(&incident(3615, None), 165, HOST, rig.t);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        assert_eq!(rig.b.wipe, None);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        assert!(rig.b.wipe.is_some(), "both dead");
        // Not in a darkness zone: no wipe.
        let shared2 = Arc::new(Mutex::new(Shared::default()));
        let mut lit = WipeRig::new(&shared2, true);
        lit.b.apply(SidecarMsg::HardWipeArmed { armed: false }, lit.t);
        lit.b.on_client_message(&incident(2079, None), 165, HOST, lit.t);
        assert_eq!(lit.b.wipe, None);
    }

    /// A death in a public area starts none, by a report or by the scripts; back in the mission's own area one does.
    #[test]
    fn a_finished_run_says_150_kills_and_no_death() {
        let words = |kills, deaths, wiped| run_words(&MissionScore { kills, deaths, ..Default::default() }, wiped).collect::<Vec<_>>();
        assert_eq!(words(150, 0, false), ["brutal_efficiency", "indestructible"]);
        assert!(words(149, 1, false).is_empty() && words(0, 0, true).is_empty());
    }

    #[test]
    fn nobody_in_a_public_area_is_wiped() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.set_public_regions(&[56]);
        rig.b.in_public.insert(None);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.b.apply(SidecarMsg::AllDead { dead: true }, rig.t);
        assert_eq!(rig.b.wipe, None);
        rig.b.on_client_message(&incident(3615, None), 165, HOST, rig.t);
        rig.b.on_client_message(&slice(25), 165, HOST, rig.t);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        assert!(rig.b.wipe.is_some());
        rig.b.on_client_message(&slice(56), 165, HOST, rig.t);
        assert!(!rig.b.in_public.is_empty());
    }

    /// A restart names the spawn point the party's area was entered by; without the setting, or where none was named, none.
    #[test]
    fn a_restart_names_the_entrance() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        let region = rig.b.run.as_ref().and_then(|r| r.phase_region).unwrap_or(25);
        rig.b.run.as_mut().unwrap().phase_region = Some(region);
        let ClientMessage::ClientAuthoritativeDataUpdate { mut struct_image } = slice(25) else { unreachable!() };
        struct_image[0x158..0x15C].copy_from_slice(&region.to_le_bytes());
        struct_image[0x15C..0x160].copy_from_slice(&0x3b7e_f6f6u32.to_le_bytes());
        rig.b.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image }, 165, HOST, rig.t);
        assert_eq!(rig.b.restart_area(), Some((region, crate::spawn_transitions::UNNAMED)));
        rig.b.set_spawn_transitions(true);
        assert_eq!(rig.b.restart_area(), Some((region, 0x3b7e_f6f6)));
    }

    /// The scripts' own `all_dead` starts it too (when the client's reports did not).
    #[test]
    fn the_sidecars_all_dead_starts_the_wipe_once() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.apply(SidecarMsg::AllDead { dead: true }, rig.t);
        let first = rig.b.wipe;
        assert!(first.is_some());
        rig.step(0.3, &shared);
        rig.b.apply(SidecarMsg::AllDead { dead: true }, rig.t);
        assert_eq!(rig.b.wipe, first, "a second all_dead does not restart it");
    }

    /// `all_dead` with `dead` false is a player alive again: it never starts a wipe. Without the field it means dead.
    #[test]
    fn a_player_alive_again_starts_no_wipe() {
        let line = |l: &str| parse_sidecar_line(l).unwrap().unwrap();
        assert_eq!(line(r#"{"type":"all_dead","dead":false}"#), SidecarMsg::AllDead { dead: false });
        assert_eq!(line(r#"{"type":"all_dead","dead":true}"#), SidecarMsg::AllDead { dead: true });
        assert_eq!(line(r#"{"type":"all_dead"}"#), SidecarMsg::AllDead { dead: true });
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.apply(SidecarMsg::AllDead { dead: false }, rig.t);
        assert_eq!(rig.b.wipe, None);
    }

    /// `D1_AH_HARD_WIPE_BY_SCRIPTS`: a client's death report starts no wipe, the scripts' `all_dead` does.
    #[test]
    fn with_the_scripts_in_charge_a_death_report_starts_no_wipe() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.wipe_by_scripts = true;
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        assert_eq!((rig.b.wipe_dead, rig.b.wipe), (0, None));
        rig.b.apply(SidecarMsg::AllDead { dead: true }, rig.t);
        assert!(rig.b.wipe.is_some());
    }

    #[test]
    fn an_encounter_start_sends_the_insertion_point_pair_and_a_wipe_resends_the_first_index() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        let c0 = (HOST & 0xFFFF) as u32;
        // The opening (phase 0) sends none; the first encounter sends indices 2 and 3 together.
        rig.b.apply(phase(0, "opening"), rig.t);
        assert!(rig.b.take_incident().is_none());
        rig.b.apply(phase(1, "gorgons"), rig.t);
        rig.b.apply(phase(1, "gorgons"), rig.t); // a repeat of the same phase sends nothing
        let a = unpack(&rig.b.take_incident().unwrap());
        let b = unpack(&rig.b.take_incident().unwrap());
        assert!(rig.b.take_incident().is_none());
        assert_eq!(a, (3732, insertion_point_body(c0, 2, wipe_key()).unwrap()));
        assert_eq!(b, (3732, insertion_point_body(c0 + 1, 3, wipe_key()).unwrap()));
        assert_eq!(&a.1[21..], [0x01, 0x95, 0x00, 0x99, 0x05, 0x20], "the W1 Gorgons bytes");
        rig.b.apply(phase(2, "next"), rig.t);
        assert_eq!(unpack(&rig.b.take_incident().unwrap()).1[26], 0x40);
        assert_eq!(unpack(&rig.b.take_incident().unwrap()).1[26], 0x50);
        // A wipe in the second encounter re-sends the FIRST index of its pair: 4.
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.step(8.0, &shared);
        let inc = rig.incidents();
        assert_eq!(inc[1].1, 3732);
        assert_eq!(inc[1].2, insertion_point_body(c0 + 4 + 1, 4, wipe_key()).unwrap());
    }

    /// With the knob off the same inputs produce the same wire output as before: no incidents, no
    /// generation bump, no lifetime change, no pair, and the hard-wipe row as the encoder wrote it.
    #[test]
    fn with_the_knob_off_nothing_changes() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, false);
        let gen0 = rig.b.rows.generation();
        let before = rig.b.rows.get(&RowKey { group: rig.group, kind: 34, index: 1 }).cloned();
        rig.b.apply(phase(1, "gorgons"), rig.t);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.b.apply(SidecarMsg::AllDead { dead: true }, rig.t);
        rig.step(14.0, &shared);
        assert_eq!(rig.b.wipe, None);
        assert!(rig.incidents().is_empty(), "no incident: {:?}", rig.incidents());
        assert_eq!(rig.b.rows.generation(), gen0);
        assert!(rig.frames().iter().all(|f| f.2 == gen0 && !(f.3 && f.4 == Some(0))), "no reset list");
        assert_eq!(rig.b.rows.get(&RowKey { group: rig.group, kind: 34, index: 1 }).cloned(), before);
        assert!(!shared.lock().unwrap().sent.contains(&HostMsg::HardWipe));
    }

    #[test]
    fn one_revival_image_counts_one_revival_not_three() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        for id in [8, 9] {
            rig.b.on_client_message(&join(id), 165, HOST, rig.t);
        }
        assert_eq!(rig.b.players.len(), 3);
        let t = rig.t;
        rig.b.on_client_message(&incident(2079, None), 165, HOST, t); // A dies
        rig.b.on_client_message(&incident(2079, None), 165, HOST, t); // B dies
        assert_eq!(rig.b.wipe_dead, 2);
        rig.b.on_client_message(&chain(&[566, 3615, 2014]), 165, HOST, t); // A revives: one, not three
        assert_eq!(rig.b.wipe_dead, 1);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, t); // C dies: B and C dead, A alive
        assert_eq!((rig.b.wipe_dead, rig.b.wipe), (2, None), "A is alive: no wipe");
        rig.b.on_client_message(&chain(&[566, 3615, 2014]), 165, HOST, t); // B revives
        assert_eq!(rig.b.wipe_dead, 1);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, t); // B dies again
        assert_eq!(rig.b.wipe, None);
        rig.b.on_client_message(&chain(&[2079, 2079]), 165, HOST, t); // one image, one death (A)
        assert_eq!(rig.b.wipe_dead, 3);
        assert!(rig.b.wipe.is_some(), "all three dead");
    }

    #[test]
    fn a_duplicate_death_report_does_not_over_count_past_the_members() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&join(8), 165, HOST, rig.t);
        rig.b.apply(SidecarMsg::HardWipeArmed { armed: false }, rig.t);
        let t = rig.t;
        for _ in 0..5 {
            rig.b.on_client_message(&incident(2079, None), 165, HOST, t);
        }
        assert_eq!(rig.b.wipe_dead, 2, "clamped to the two members");
        // One revival leaves one dead, not a negative or a stale count.
        rig.b.on_client_message(&incident(566, None), 165, HOST, t);
        assert_eq!(rig.b.wipe_dead, 1);
    }

    #[test]
    fn a_leave_that_makes_every_remaining_member_dead_starts_the_wipe() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&join(8), 165, HOST, rig.t);
        let t = rig.t;
        rig.b.on_client_message(&incident(2079, None), 165, HOST, t);
        assert_eq!(rig.b.wipe, None, "one of two");
        let alive = crate::row_encoders::player_key_of_identity(&rig.b.players[1].identity).unwrap();
        rig.b.player_left(alive, t);
        assert_eq!(rig.b.present().count(), 1);
        assert!(rig.b.wipe.is_some(), "the one left is dead");
    }

    /// #1549: a closed connection's player leaves; one who joined again, on the same connection or a
    /// new one, does not.
    #[test]
    fn a_player_leaves_with_the_last_of_its_connections() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let rig = WipeRig::new(&shared, true);
        let t = rig.t;
        let reg = crate::shared_scripts::SharedScripts::new();
        let a = reg.join(HOST, || rig.b);
        let connect = |id| {
            let h = reg.join(HOST, || unreachable!("the bridge lives"));
            h.on_client_message(&join(id), 165, HOST, t);
            h
        };
        let first = connect(8);
        let before = a.bridge(|b| b.present().count());
        let again = reg.join(HOST, || unreachable!("the bridge lives"));
        again.take_over(&first);
        drop(first);
        assert_eq!(a.bridge(|b| b.present().count()), before, "joined again on the same connection");
        let reconnected = connect(8);
        drop(again);
        assert_eq!(a.bridge(|b| b.present().count()), before, "the new connection came first");
        drop(reconnected);
        assert_eq!(a.bridge(|b| b.present().count()), before - 1);
    }

    /// #2131: a game that missed the end of the activity does not keep the others from playing it again.
    #[test]
    fn a_game_that_stays_after_the_end_does_not_block_a_new_run() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        let t = rig.t;
        let run = rig.b.run.as_mut().unwrap();
        (run.ended, run.ended_at) = (true, Some(t));
        let reg = crate::shared_scripts::SharedScripts::new();
        let stays = reg.join(HOST, || rig.b);
        stays.on_client_message(&join(7), 165, HOST, t);
        let ended = || stays.bridge(|b| b.run.as_ref().unwrap().ended);
        assert!(!ended(), "nobody else is in it: a new run");
        stays.bridge(|b| {
            let run = b.run.as_mut().unwrap();
            (run.ended, run.ended_at) = (true, Some(t));
        });
        let early = reg.join(HOST, || unreachable!("the bridge lives"));
        early.on_client_message(&join(8), 165, HOST, t + Duration::from_secs(10));
        assert!(ended() && !stays.dismissed(), "the others are still leaving");
        drop(early);
        let late = reg.join(HOST, || unreachable!("the bridge lives"));
        late.on_client_message(&join(8), 165, HOST, t + Duration::from_secs(36));
        assert!(!ended() && stays.dismissed() && !late.dismissed());
    }

    /// #2137: a game loses its connection, unnoticed here, and comes back on another: the lost one closes. One that still talks stays.
    #[test]
    fn a_game_that_comes_back_ends_the_connection_it_lost() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let rig = WipeRig::new(&shared, true);
        let (t, later) = (rig.t, rig.t + Duration::from_secs(25));
        let reg = crate::shared_scripts::SharedScripts::new();
        let friend = reg.join(HOST, || rig.b);
        friend.on_client_message(&join(7), 165, HOST, t);
        let connect = |at| {
            let h = reg.join(HOST, || unreachable!("the bridge lives"));
            h.on_client_message(&join(8), 165, HOST, at);
            h
        };
        let lost = connect(t);
        let back = connect(later);
        assert!(lost.dismissed() && !friend.dismissed() && !back.dismissed());
        drop(lost);
        let other = connect(later + Duration::from_secs(1));
        assert!(!back.dismissed() && !other.dismissed());
    }

    /// #1549: the dead player leaves and the one alive plays on; no wipe.
    #[test]
    fn a_dead_member_who_leaves_takes_the_death_along() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&join(8), 165, HOST, rig.t);
        let t = rig.t;
        let dead = crate::row_encoders::player_key_of_identity(&rig.b.players[1].identity).unwrap();
        rig.b.set_reporter(Some(dead));
        rig.b.on_client_message(&incident(2079, None), 165, HOST, t);
        rig.b.player_left(dead, t);
        assert_eq!((rig.b.present().count(), rig.b.wipe_dead, rig.b.wipe), (1, 0, None));
        rig.b.set_reporter(None);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, t);
        assert!(rig.b.wipe.is_some(), "alone, one death is the wipe");
        rig.b.on_client_message(&join(8), 165, HOST, t);
        assert_eq!((rig.b.present().count(), rig.b.players.len()), (2, 2), "back in the same slot");

        // A death still queued from a leaver's public area counts for nobody.
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&join(8), 165, HOST, t);
        rig.b.player_left(dead, t);
        rig.b.set_reporter(Some(dead));
        rig.b.on_client_message(&incident(2079, None), 165, HOST, t);
        assert_eq!((rig.b.wipe_dead, rig.b.wipe), (0, None));
    }

    #[test]
    fn a_lone_initial_spawn_does_not_end_the_wipe() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.step(11.0, &shared);
        assert!(rig.b.wipe.is_some_and(|w| w.step == 4));
        rig.b.on_client_message(&incident(2014, None), 165, HOST, rig.t); // a new joiner's initial spawn
        assert!(rig.b.wipe.is_some(), "only 566 / 3615 are a respawn");
    }

    #[test]
    fn the_reset_lists_repeat_waits_for_the_arrival_and_the_rest_keeps_its_distance() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        for (late, arrives) in [(0, true), (40, true), (WIPE_ARRIVAL_DEADLINE, false)] {
            let mut rig = WipeRig::new(&shared, true);
            rig.arrive = false;
            rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
            rig.step(0.1 * (WIPE_ROW_DELAY + 74) as f32, &shared);
            rig.b.restart.as_mut().expect("the restart").area = Some((120, 7));
            rig.out.clear();
            rig.step(0.1 * late as f32 + if late == 0 { 0.0 } else { 1.3 }, &shared);
            if arrives {
                assert!(rig.frames().iter().all(|f| !f.3), "no repeat into a game that is changing areas");
                assert_eq!(rig.b.world_restart().unwrap().state(), 2);
                let epoch = rig.b.world_restart().unwrap().epoch.wrapping_add(1);
                rig.b.restart_arrived(epoch, rig.t);
                assert!(rig.b.restart_arrivals.is_empty(), "another restart's arrival");
                let epoch = rig.b.world_restart().unwrap().epoch;
                rig.b.restart_arrived(epoch, rig.t);
            }
            rig.step(0.8 + if late == 0 { 1.3 } else { 0.0 }, &shared);
            let full: Vec<u32> = rig.frames().iter().filter(|f| f.3).map(|f| f.0).collect();
            assert_eq!(full.len(), 1, "one repeat, {late} late");
            if arrives {
                assert!(full[0] >= rig.b.restart_arrived_at + WIPE_LIST_GAP, "never together with the release");
            }
            assert_eq!(rig.b.world_restart().unwrap().state(), 3);
            rig.step(1.0, &shared);
            let three = rig.frames().iter().find(|f| f.4 == Some(3)).expect("the lifetime 3").0;
            assert!((8..=11).contains(&(three - full[0])), "{} after the repeat", three - full[0]);
        }
    }

    #[test]
    fn the_repeat_waits_for_those_who_were_there_and_still_are() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&join(8), 165, HOST, rig.t);
        rig.b.on_client_message(&join(9), 165, HOST, rig.t);
        let all = rig.b.players.clone();
        let [a, b, c] = [0, 1, 2];
        let party = |rig: &mut WipeRig, there: &[usize], arrived: &[usize]| {
            let keys = |of: &[usize]| of.iter().map(|&i| player_key_bytes(&all[i])).collect::<std::collections::BTreeSet<_>>();
            rig.b.restart = Some(WorldRestart { epoch: 1, step: 1, tick: 0, area: Some((120, 7)), request: 0 });
            rig.b.players = there.iter().map(|&i| all[i].clone()).collect();
            (rig.b.restart_party, rig.b.restart_arrivals) = (keys(&[a, b]), keys(arrived));
            rig.b.restart_waits(0, 100)
        };
        assert!(party(&mut rig, &[a, b], &[a]), "B is still on the way");
        assert!(!party(&mut rig, &[a, b], &[a, b]));
        assert!(!party(&mut rig, &[a, b, c], &[a, b]), "C joined later and loads the new world by itself");
        assert!(party(&mut rig, &[b], &[a]), "A arrived and left; B is still on the way");
        assert!(!party(&mut rig, &[a], &[a]), "B left");
        assert!(party(&mut rig, &[a, b], &[a]));
        rig.b.on_client_message(&join(8), 165, HOST, rig.t);
        assert!(!rig.b.restart_waits(0, 100), "B joined again");
        assert!(party(&mut rig, &[a, b], &[b]));
        rig.b.on_client_message(&join(8), 165, HOST, rig.t);
        assert!(rig.b.restart_waits(0, 100), "B arrived and joined again; A is still on its way");
    }

    #[test]
    fn a_wipes_party_is_who_was_there_when_it_began() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        let party = rig.b.restart_party.clone();
        assert_eq!(party.len(), 1);
        rig.b.on_client_message(&join(8), 165, HOST, rig.t);
        while rig.b.wipe.is_some_and(|w| w.step == 0) {
            rig.step(0.1, &shared);
        }
        assert_eq!(rig.b.restart_party, party, "one who joins during the countdown is not in it");
    }

    #[test]
    fn a_finished_run_is_not_started_again_while_somebody_is_inside() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        let first = rig.b.rows.generation();
        rig.b.rows.bump_generation();
        rig.b.run.as_mut().unwrap().ended = true;
        rig.b.on_client_message(&join(7), 165, HOST, rig.t);
        assert_eq!(rig.b.rows.generation(), first + 1, "the run is not started again: its membership keeps its generation");
        assert!(rig.b.run.as_ref().is_some_and(|r| r.ended), "the join finds the run ended, not a new one");
        assert!(rig.b.world_restart().is_none(), "a join arms no restart");
    }

    #[test]
    fn a_wipe_takes_the_phases_enemies_away_and_then_lists_them_as_never_placed() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.encoders.set_squad_generation(true);
        let boss = || SidecarMsg::Rows {
            changes: vec![
                change("squad", 9, 1, serde_json::json!({"wave": 1, "bodies": 1, "cells": [1]})),
                change("actor", 10, 2, serde_json::json!({"placed": true, "incarnation": 1})),
            ],
        };
        // The squad's generation and bodies, the member's incarnation and whether it stands; None is the client's default.
        let rows = |b: &ScriptBridge| {
            let image = |kind| b.rows.rows().find(|(k, _)| k.kind == kind && matches!(k.index, 9 | 10)).and_then(|(_, r)| r.a.clone()).map(|(_, i)| i);
            (image(1).map(|i| (le(&i, 0x44), i[0x30])), image(2).map(|i| (le(&i, 0), i[6])))
        };
        rig.b.apply(boss(), rig.t);
        let (Some((g, 1)), Some((m, 1))) = rows(&rig.b) else { panic!("placed: {:?}", rows(&rig.b)) };
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        let start = rig.b.wipe.map(|w| w.start).unwrap();
        while rig.tick() < start + WIPE_TAKE_AWAY {
            rig.step(0.1, &shared);
        }
        assert_eq!(rows(&rig.b), (Some((g + 1, 0)), Some((m + 1, 0))), "gone while the old world stands");
        rig.b.apply(boss(), rig.t);
        assert_eq!(rows(&rig.b).0, Some((g + 1, 0)), "the old scripts place nobody any more");
        rig.step(0.5, &shared);
        assert_eq!(rows(&rig.b).0, Some((g + 1, 0)), "still the same removal when the restart begins");
        rig.step(0.4, &shared);
        assert_eq!(rows(&rig.b), (None, None), "never placed, in the list the new world is built from");
        rig.step(2.5, &shared);
        rig.b.apply(boss(), rig.t);
        assert!(matches!(rows(&rig.b), (Some((_, 1)), Some((_, 1)))), "started again they are placed");
    }

    /// Crota's End, 29 Dec: a wipe at Ir Yut, and once she was dead nobody had a HUD until the next wipe.
    #[test]
    fn the_phase_after_a_wiped_one_does_not_take_the_game_back_to_its_start() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        let lifetime = |rig: &WipeRig| rig.b.run.as_ref().unwrap().lifetime_state;
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.step(0.1 * (WIPE_ROW_DELAY + 96) as f32, &shared);
        assert!(shared.lock().unwrap().sent.contains(&HostMsg::HardWipe));
        rig.b.wipe_end("test");
        assert_eq!(lifetime(&rig), 3);
        let state = serde_json::json!({"state": 0, "joinFlag": true});
        rig.b.apply(SidecarMsg::Rows { changes: vec![change("lifetime", 3, 16, state)] }, rig.t);
        assert_eq!(lifetime(&rig), 3, "the restarted scripts' initial state");
    }

    /// Crota's End, 29 Dec: a named member who fell in an earlier phase (Ir Yut) stood again after a wipe at Crota.
    #[test]
    fn a_named_member_lost_in_an_earlier_phase_stays_dead_after_a_wipe() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.encoders.set_squad_generation(true);
        let member = |index| change("actor", index, 2, serde_json::json!({"placed": true, "incarnation": 1}));
        let stands = |b: &ScriptBridge, index| b.rows.rows().find(|(k, _)| k.kind == 2 && k.index == index).and_then(|(_, r)| r.a.clone()).map(|(_, i)| i[6]);
        rig.b.apply(SidecarMsg::Rows { changes: vec![member(10), member(12)] }, rig.t);
        assert_eq!((stands(&rig.b, 10), stands(&rig.b, 12)), (Some(1), Some(1)));
        let keys: Vec<RowKey> = rig.b.phase_placed.iter().copied().filter(|k| k.kind == 2).collect();
        for k in keys {
            let mut image = rig.b.rows.get(&k).unwrap().a.clone().unwrap().1[0..4].to_vec(); // its generation
            image.resize(0x48, 0);
            image[0x44] = u8::from(k.index == 10);
            rig.b.on_member_states(&[crate::sense::RowStateSense { group: k.group, kind: 2, index: k.index, image }]);
        }
        rig.b.phase_placed.clear(); // the next phase
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.step(0.1 * (WIPE_ROW_DELAY + 96) as f32, &shared);
        assert_eq!(stands(&rig.b, 10), None, "dead before the wipe: never placed in the new world");
        assert_eq!(stands(&rig.b, 12), Some(1), "one that still stood is there again");
    }

    /// Crota's End, 28 Dec: a wipe at Crota brought Ir Yut, dead since the fight before, back into the next try.
    #[test]
    fn a_squad_lost_in_an_earlier_phase_stays_dead_after_a_wipe() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.encoders.set_squad_generation(true);
        let squad = |index| change("squad", index, 1, serde_json::json!({"wave": 0, "bodies": 1, "roster": [1], "placedAt": 10}));
        let bodies = |b: &ScriptBridge, index| b.rows.rows().find(|(k, _)| k.kind == 1 && k.index == index).and_then(|(_, r)| r.a.clone()).map(|(_, i)| i[0x30]);
        rig.b.apply(SidecarMsg::Rows { changes: vec![squad(9), squad(11)] }, rig.t);
        assert_eq!((bodies(&rig.b, 9), bodies(&rig.b, 11)), (Some(1), Some(1)));
        let keys: Vec<RowKey> = rig.b.phase_placed.iter().copied().collect();
        for k in keys {
            let generation = rig.b.encoders.squad_wire(&k).unwrap().generation;
            let lost = vec![i32::from(k.index == 9)];
            rig.b.on_squad_tallies(&[crate::sense::SquadTally { group: k.group, index: k.index, generation, at_area: 0, engaged: false, lost, drop: (0, false) }]);
        }
        rig.b.phase_placed.clear(); // the next phase
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.step(0.1 * (WIPE_ROW_DELAY + 96) as f32, &shared);
        assert!(shared.lock().unwrap().sent.contains(&HostMsg::HardWipe));
        assert_eq!(bodies(&rig.b, 9), None, "dead before the wipe: never placed in the new world");
        assert_eq!(bodies(&rig.b, 11), Some(1), "one that still stood is there again");
    }

    /// Crota's End and Paradox, 30 Dec: a wipe left who still stood from the phase before behind, whole and frozen.
    #[test]
    fn a_wipe_takes_away_who_still_stands_from_an_earlier_phase() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.encoders.set_squad_generation(true);
        let squad = change("squad", 9, 1, serde_json::json!({"wave": 0, "bodies": 1, "roster": [1], "placedAt": 10}));
        let door = change("object", 20, 4, serde_json::json!({"incarnation": 1, "present": true}));
        rig.b.apply(SidecarMsg::Rows { changes: vec![squad, door] }, rig.t);
        // The generation, the cells and the bodies the row asks for.
        let row = |b: &ScriptBridge| b.rows.rows().find(|(k, _)| k.kind == 1 && k.index == 9).and_then(|(_, r)| r.a.clone()).map(|(_, i)| (le(&i, 0x44), le(&i, 0x2C), i[0x30]));
        let (generation, _, bodies) = row(&rig.b).unwrap();
        assert_eq!(bodies, 1);
        rig.b.apply(SidecarMsg::Phase { index: 1, name: Some("next".into()), name_hash: None, slice_hash: None, region: None }, rig.t);
        assert_eq!(rig.b.phase_placed.iter().map(|k| k.kind).collect::<Vec<_>>(), [1], "the door stays as it is");
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        let start = rig.b.wipe.map(|w| w.start).unwrap();
        while rig.tick() < start + WIPE_TAKE_AWAY {
            rig.step(0.1, &shared);
        }
        assert_eq!(row(&rig.b), Some((generation + 1, crate::row_encoders::SQUAD_CELLS as u32, 0)), "taken away before the world restarts");
        rig.step(0.1 * 40.0, &shared);
        assert_eq!(row(&rig.b), None, "and never placed in the new one until the scripts do");
    }

    /// King's Fall, 28 Dec: six sacks hung over Golgoroth four seconds after the party had died. They hung in the next fight
    /// as well, whole, and no shot at them was ever reported.
    #[test]
    fn a_wipe_takes_the_objects_made_in_the_phase_away_before_the_world_restarts() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        let object = |index, incarnation: u32, present: bool| SidecarMsg::Rows { changes: vec![change("object", index, 4, serde_json::json!({"incarnation": incarnation, "present": present}))] };
        // Its incarnation and whether it is there; None is the client's default.
        let row = |b: &ScriptBridge, index| b.rows.rows().find(|(k, _)| k.kind == 4 && k.index == index).and_then(|(_, r)| r.a.clone()).map(|(_, i)| (le(&i, 0), i[8]));
        rig.b.apply(object(20, 1, true), rig.t); // a door from the phase before
        rig.b.phase_placed.clear();
        rig.b.apply(object(21, 3, true), rig.t);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.b.apply(object(22, 1, true), rig.t); // the scripts go on while the wipe counts down
        let start = rig.b.wipe.map(|w| w.start).unwrap();
        while rig.tick() < start + WIPE_TAKE_AWAY {
            rig.step(0.1, &shared);
        }
        assert_eq!([20, 21, 22].map(|i| row(&rig.b, i)), [Some((1, 1)), Some((4, 0)), Some((2, 0))], "gone while the old world stands, but for the door");
        rig.b.apply(object(23, 1, true), rig.t);
        assert_eq!(row(&rig.b, 23), None, "the old scripts make nothing any more");
        rig.step(1.0, &shared);
        assert_eq!([20, 21, 22].map(|i| row(&rig.b, i)), [Some((1, 1)), None, None], "never made, in the list the new world is built from");
        rig.step(3.0, &shared);
        rig.b.apply(object(21, 4, false), rig.t); // what the scripts' own reset says
        rig.b.apply(object(21, 5, true), rig.t);
        assert_eq!(row(&rig.b, 21), Some((5, 1)), "started again they make it anew");
    }

    #[test]
    fn a_wipe_waits_until_the_removal_of_its_enemies_went_out() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        // (how long a frame is being encoded, whether the wipe can wait that long)
        for (busy, waits) in [(2.0, true), (20.0, false)] {
            let mut rig = WipeRig::new(&shared, true);
            rig.seen_frames = shared.lock().unwrap().frames.len();
            rig.b.encoders.set_squad_generation(true);
            rig.b.apply(SidecarMsg::Rows { changes: vec![change("squad", 9, 1, serde_json::json!({"wave": 1, "bodies": 1, "cells": [1]}))] }, rig.t);
            rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
            rig.step(0.1 * (WIPE_ROW_DELAY + WIPE_TAKE_AWAY - 5) as f32, &shared);
            let gen = rig.b.rows.generation();
            rig.b.in_flight = Some(FramePlan { gen, full: false, init: false, authority: None, entries: vec![] });
            rig.step(busy, &shared);
            assert_eq!(rig.b.wipe.is_some_and(|w| w.step == 0) && rig.b.wipe_tries == 1, waits, "busy for {busy} s");
            if !waits {
                continue;
            }
            rig.b.in_flight = None;
            rig.step(0.1, &shared);
            let (sent, key) = (rig.tick(), *rig.b.phase_placed.first().unwrap());
            assert!(!rig.b.rows.is_dirty(&key), "the removal went out");
            // Another frame on its way doesn't hold it up again.
            rig.b.in_flight = Some(FramePlan { gen, full: false, init: false, authority: None, entries: vec![] });
            while rig.b.rows.generation() == gen {
                rig.step(0.1, &shared);
            }
            assert!((6..=9).contains(&(rig.tick() - sent)), "the reset list {} deciseconds after it", rig.tick() - sent);
        }
    }

    #[test]
    fn a_wipe_that_brings_nobody_back_is_run_again() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        let (first, gen0) = (rig.b.wipe.unwrap().start, rig.b.rows.generation());
        let deadline = 96 + WIPE_RESPAWN_DEADLINE;
        rig.step(0.1 * (WIPE_ROW_DELAY + deadline) as f32 + 0.3, &shared);
        let second = rig.b.wipe.expect("run again").start;
        assert!((first + deadline + WIPE_ROW_DELAY..=first + deadline + WIPE_ROW_DELAY + 2).contains(&second), "{second}");
        rig.out.clear();
        let left = second + 96 - rig.tick();
        rig.step(0.1 * left as f32 + 0.3, &shared);
        assert_eq!(rig.incidents().iter().map(|i| i.1).collect::<Vec<_>>(), [3026, 3732, 370]);
        assert_eq!((rig.b.rows.generation(), rig.b.world_restart().unwrap().epoch), (gen0 + 2, gen0 + 2));
        rig.b.on_client_message(&incident(566, None), 165, HOST, rig.t);
        assert_eq!((rig.b.wipe, rig.b.wipe_dead), (None, 0), "over like any other");
        rig.out.clear();
        rig.step(40.0, &shared);
        assert!(rig.incidents().is_empty(), "no third");
    }

    #[test]
    fn a_wipe_is_tried_three_times_inside_its_window() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        // The arrival answered, and never answered with an area to arrive in (every repeat waits: no time for a retry).
        for arrive in [true, false] {
            let mut rig = WipeRig::new(&shared, true);
            rig.arrive = arrive;
            rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
            let first = rig.b.wipe.unwrap().start;
            while rig.b.wipe.is_some() {
                rig.step(0.1, &shared);
                if let Some(r) = rig.b.restart.as_mut() {
                    r.area = Some((120, 7));
                }
                assert!(rig.tick() <= first + WIPE_WINDOW + 1, "arrive {arrive}");
            }
            let wipes = rig.incidents().iter().filter(|i| i.1 == 3026).count();
            assert_eq!(wipes, if arrive { WIPE_TRIES as usize } else { 1 }, "arrive {arrive}");
        }
    }

    #[test]
    fn a_respawn_after_a_retried_wipes_take_away_lets_it_run_complete() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        for id in [566, 3615] {
            let mut rig = WipeRig::new(&shared, true);
            rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
            while rig.b.wipe_tries < 2 {
                rig.step(0.1, &shared);
            }
            let start = rig.b.wipe.expect("the retry").start;
            while rig.tick() < start + WIPE_TAKE_AWAY + 1 {
                rig.step(0.1, &shared);
            }
            assert_eq!(rig.b.wipe.map(|w| w.step), Some(0));
            shared.lock().unwrap().sent.clear();
            rig.out.clear();
            let gen = rig.b.rows.generation();
            rig.b.on_client_message(&incident(id, None), 165, HOST, rig.t);
            assert!(rig.b.wipe.is_some(), "{id}: it has taken away, so it goes through");
            rig.step(3.5, &shared);
            assert_eq!(rig.incidents().iter().map(|i| i.1).collect::<Vec<_>>(), [3026, 3732, 370], "{id}");
            assert!(rig.frames().iter().any(|f| f.3), "{id}: the reset list");
            assert_eq!((rig.b.rows.generation(), rig.b.world_restart().unwrap().epoch), (gen + 1, gen + 1), "{id}");
            assert!(shared.lock().unwrap().sent.contains(&HostMsg::HardWipe), "{id}");
            rig.out.clear();
            rig.step(30.0, &shared);
            assert_eq!((rig.b.wipe, rig.incidents().len()), (None, 0), "{id}: no third");
        }
    }

    #[test]
    fn a_retried_wipe_somebody_comes_back_from_after_its_incidents_is_the_last() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        for id in [566, 3615] {
            let mut rig = WipeRig::new(&shared, true);
            rig.b.encoders.set_squad_generation(true);
            rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
            while rig.b.wipe_tries < 2 || rig.b.wipe.is_some_and(|w| w.step == 0) {
                rig.step(0.1, &shared);
            }
            rig.out.clear();
            rig.b.on_client_message(&incident(id, None), 165, HOST, rig.t);
            assert!(rig.b.wipe.is_some(), "{id}: its incidents are out, it goes through");
            rig.step(3.0, &shared);
            assert_eq!(rig.incidents().iter().map(|i| i.1).collect::<Vec<_>>(), [370], "{id}");
            rig.out.clear();
            rig.step(30.0, &shared);
            assert_eq!((rig.b.wipe, rig.incidents().len()), (None, 0), "{id}: no third");
            assert_eq!(held_image(&rig.b, 34)[..2], [1, 1], "{id}: somebody is there, the zone stays");
        }
    }

    #[test]
    fn a_join_or_a_run_that_is_over_stops_further_wipe_tries() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        for case in ["join", "rejoin", "ended", "complete", "halted"] {
            let mut rig = WipeRig::new(&shared, true);
            rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
            rig.step(1.0, &shared);
            match case {
                "join" => rig.b.on_client_message(&join(8), 165, HOST, rig.t),
                "rejoin" => rig.b.on_client_message(&join(7), 165, HOST, rig.t),
                "ended" => rig.b.run.as_mut().unwrap().ended = true,
                "complete" => rig.b.run.as_mut().unwrap().complete = true,
                _ => rig.b.run.as_mut().unwrap().halted = Some("test".into()),
            }
            rig.step(0.1 * (WIPE_ROW_DELAY + 96 + WIPE_RESPAWN_DEADLINE) as f32, &shared);
            assert_eq!((rig.b.wipe, rig.b.wipe_tries), (None, 1), "{case}");
        }
    }

    #[test]
    fn a_respawn_before_a_retried_wipes_take_away_drops_it() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.encoders.set_squad_generation(true);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        while rig.b.wipe_tries < 2 {
            rig.step(0.1, &shared);
        }
        let squad = SidecarMsg::Rows { changes: vec![change("squad", 9, 1, serde_json::json!({"wave": 1, "bodies": 1, "cells": [1]}))] };
        rig.b.apply(squad, rig.t);
        rig.step(1.0, &shared);
        let row = |b: &ScriptBridge| b.rows.rows().find(|(k, _)| k.kind == 1 && k.index == 9).and_then(|(_, r)| r.a.clone()).expect("the squad").1;
        let (placed, enemies) = (row(&rig.b), rig.b.phase_placed.clone());
        shared.lock().unwrap().sent.clear();
        rig.out.clear();
        rig.b.on_client_message(&incident(566, None), 165, HOST, rig.t);
        assert_eq!(rig.b.wipe, None);
        rig.step(30.0, &shared);
        assert!(rig.incidents().is_empty());
        assert!(rig.frames().iter().all(|f| !f.3), "no second reset list");
        assert_eq!((row(&rig.b), &rig.b.phase_placed), (placed, &enemies), "nothing taken away or forgotten");
        assert!(!shared.lock().unwrap().sent.contains(&HostMsg::HardWipe), "the scripts are not started again");
        assert_eq!(held_image(&rig.b, 34)[..2], [1, 1], "armed, its countdown stopped");
    }

    /// #1784: by a raid's own rules the wipe's screen stays 10 s longer, and only then does the client take up the restart's state 4, the
    /// one that stands its player up. So a respawn is waited for so much longer before the wipe is run again.
    #[test]
    fn a_raid_under_its_own_rules_has_longer_to_stand_up_again() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        for own in [false, true] {
            let mut rig = WipeRig::new(&shared, true);
            rig.b.own_rules = own;
            rig.b.encoders.set_rows_activities(vec![165]);
            assert_eq!(rig.b.raid_rules(), own);
            rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
            rig.step(0.1 * (WIPE_ROW_DELAY + WIPE_STEPS[0] + 70) as f32, &shared);
            let r = rig.b.world_restart().expect("a restart");
            assert_eq!(r.state(), 4, "own rules {own}: as recorded; it is each member's connection that keeps it");
            let last = WIPE_STEPS[WIPE_STEPS.len() - 1] - WIPE_STEPS[0] + WIPE_RESPAWN_DEADLINE + if own { RAID_SCREEN_MORE } else { 0 };
            while rig.b.wipe.is_some_and(|w| w.step > 0) {
                rig.step(0.1, &shared);
            }
            assert!((rig.tick() - r.tick).abs_diff(last) <= 2, "own rules {own}: {} instead of {last}", rig.tick() - r.tick);
        }
        let mut rig = WipeRig::new(&shared, true);
        rig.b.own_rules = true;
        rig.b.encoders.set_rows_activities(vec![12]);
        assert!(!rig.b.raid_rules(), "a mission keeps the recorded times");
    }

    #[test]
    fn a_slow_game_that_is_still_restarting_is_not_wiped_twice() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        for (state, other_epoch, more) in [(4, 0, WIPE_SLOW_GAME), (0, 0, 0), (4, 1, 0)] {
            let mut rig = WipeRig::new(&shared, true);
            rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
            rig.step(0.1 * (WIPE_ROW_DELAY + WIPE_STEPS[0] + 5) as f32, &shared);
            let r = rig.b.world_restart().expect("a restart");
            rig.b.reporter = rig.b.players.first().and_then(player_key_bytes);
            rig.b.client_restart(ClientRestart { state, epoch: r.epoch.wrapping_add(other_epoch) });
            while rig.b.wipe_tries < 2 {
                rig.step(0.1, &shared);
            }
            let last = WIPE_STEPS[WIPE_STEPS.len() - 1] - WIPE_STEPS[0] + WIPE_RESPAWN_DEADLINE + more;
            assert!((rig.tick() - r.tick).abs_diff(last) <= 2, "state {state}: {} instead of {last}", rig.tick() - r.tick);
        }
    }

    #[test]
    fn a_wipe_with_no_respawn_ends_at_its_deadline_and_a_later_one_can_start() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        let s = rig.tick() + WIPE_ROW_DELAY;
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.step(0.1 * (WIPE_ROW_DELAY + 96 + WIPE_RESPAWN_DEADLINE - 2) as f32, &shared);
        assert!(rig.b.wipe.is_some(), "not yet");
        rig.step(0.5, &shared);
        assert!(rig.tick() >= s + 96 + WIPE_RESPAWN_DEADLINE);
        assert_eq!(rig.b.wipe.map(|w| w.step), Some(0), "run again");
        rig.step(0.1 * (WIPE_TRIES * (WIPE_ROW_DELAY + 96 + WIPE_RESPAWN_DEADLINE)) as f32, &shared);
        assert_eq!(rig.b.wipe, None, "the last deadline ended it");
        assert_eq!(rig.b.wipe_dead, 0);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        assert!(rig.b.wipe.is_some(), "a later wipe is not blocked");
    }

    /// The bytes of the one row of `kind` the table holds.
    fn held_image(b: &ScriptBridge, kind: u8) -> Vec<u8> {
        let key = b.rows.rows().map(|(k, _)| *k).find(|k| k.kind == kind).expect("the row");
        b.rows.get(&key).and_then(|r| r.a.as_ref().map(|(_, i)| i.clone())).expect("a value")
    }

    #[test]
    fn with_the_row_knobs_nobody_lies_in_the_dark_after_a_wipe_that_brought_nobody_back() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        for back in [true, false] {
            let mut rig = WipeRig::new(&shared, true);
            rig.b.encoders.set_squad_generation(true);
            rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
            rig.b.wipe_tries = WIPE_TRIES; // the last one
            rig.step(0.1 * (WIPE_ROW_DELAY + 96 + WIPE_RESPAWN_DEADLINE - 2) as f32, &shared);
            assert_eq!(held_image(&rig.b, 34)[..2], [1, 1], "the darkness holds while the wipe runs");
            rig.step(0.5, &shared);
            assert_eq!((rig.b.wipe, &held_image(&rig.b, 34)[..2]), (None, &[0u8, 0][..]), "nobody came back: off, so they can");
            if back {
                rig.b.on_client_message(&incident(566, None), 165, HOST, rig.t);
            } else {
                rig.step(0.1 * WIPE_LIGHT as f32 - 1.0, &shared);
                assert_eq!(held_image(&rig.b, 34)[0], 0);
                rig.step(1.5, &shared);
            }
            assert_eq!(held_image(&rig.b, 34)[..2], [1, 1], "and on again");
        }
    }

    #[test]
    fn a_player_nobody_could_get_up_may_respawn_once() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let line = r#"{"type":"respawn_open"}"#;
        for (rows, back) in [(true, true), (true, false), (false, false)] {
            let mut rig = WipeRig::new(&shared, true);
            rig.b.encoders.set_squad_generation(rows);
            rig.b.apply(parse_sidecar_line(line).unwrap().unwrap(), rig.t);
            if !rows {
                assert_eq!(held_image(&rig.b, 34)[0], 1, "only with the row knobs");
                continue;
            }
            assert_eq!(held_image(&rig.b, 34)[..2], [0, 0], "open");
            if back {
                rig.b.on_client_message(&incident(566, None), 165, HOST, rig.t);
            } else {
                rig.b.apply(SidecarMsg::HardWipeArmed { armed: false }, rig.t);
                rig.step(0.1 * WIPE_LIGHT as f32 + 0.5, &shared);
            }
            assert_eq!(held_image(&rig.b, 34)[0], u8::from(back), "and again as the scripts last had it");
            assert_eq!(rig.b.wipe, None);
        }
        let mut rig = WipeRig::new(&shared, true);
        rig.b.encoders.set_squad_generation(true);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.step(0.1 * WIPE_ROW_DELAY as f32, &shared);
        rig.b.apply(SidecarMsg::RespawnOpen {}, rig.t);
        assert_eq!(held_image(&rig.b, 34)[0], 1, "not while a wipe runs");
    }

    #[test]
    fn a_darkness_zone_holds_its_dead_only_where_the_hard_wipe_runs() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        for (activities, wipes, holds) in [(vec![165], true, true), (vec![165], false, false), (vec![12], true, false)] {
            let mut b = bridge(&shared, false);
            b.encoders.set_squad_generation(true);
            b.encoders.set_rows_activities(activities.clone());
            b.set_hard_wipe(wipes);
            b.on_client_message(&join(7), 165, HOST, Instant::now());
            assert_eq!((b.hard_wipe, b.encoders.zones_hold()), (holds, holds), "{activities:?}, wipe {wipes}");
        }
    }

    #[test]
    fn with_the_row_knobs_the_lifetime_names_the_phase_and_where_the_party_comes_back() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        // Without the hard wipe the phase stays unnamed: a darkness zone would hold a dead party that nothing brings back.
        for (on, wipes) in [(false, true), (true, true), (true, false)] {
            let mut rig = WipeRig::new(&shared, wipes);
            Arc::get_mut(&mut rig.b.config).expect("one owner").mission_phase = false;
            rig.b.encoders.set_squad_generation(on);
            rig.b.apply(
                SidecarMsg::Phase { index: 2, name: Some("some_phase".into()), name_hash: None, slice_hash: None, region: Some(26) },
                rig.t,
            );
            let life = |b: &mut ScriptBridge, state: serde_json::Value| {
                b.apply(SidecarMsg::Rows { changes: vec![change("lifetime", 3, 16, state)] }, Instant::now());
                let i = held_image(b, 16);
                (le(&i, 4) as i32, le(&i, 8), le(&i, 0xC) as i32, le(&i, 0x4C8) as i32, le(&i, 0x4CC))
            };
            let none = crate::row_encoders::NONE_HASH;
            // Before a script names a point the tail's own two words stay, whatever they are.
            let tail = lifetime_image(2, rig.b.config.tail, None);
            let before = life(&mut rig.b, serde_json::json!({"state": 2}));
            assert_eq!((before.3, before.4), (le(&tail, 0x4C8) as i32, le(&tail, 0x4CC)));
            let named = (2, crate::incident_catalog::fnv1("some_phase"), 26 >> 3);
            let phase = if on && wipes { named } else { (-1, none, -1) };
            let at = if on { (26, 0x1234) } else { (before.3, before.4) };
            let said = life(&mut rig.b, serde_json::json!({"state": 2, "respawnPoint": {"sliceSet": 26, "name": 0x1234}}));
            assert_eq!(said, (phase.0, phase.1, phase.2, at.0, at.1));
            let kept = life(&mut rig.b, serde_json::json!({"state": 2}));
            assert_eq!(kept, said, "a change that says nothing of it");
            let gone = life(&mut rig.b, serde_json::json!({"state": 2, "respawnPoint": null}));
            let away = if on { (-1, none) } else { (before.3, before.4) };
            assert_eq!(gone, (phase.0, phase.1, phase.2, away.0, away.1));
            // Where the party has to be: a bubble, a volume and the spawn points for whoever is not there.
            let place = |b: &mut ScriptBridge, state: serde_json::Value| {
                life(b, state);
                held_image(b, 16)[0x4D8..0x4E8].to_vec()
            };
            let nowhere = place(&mut rig.b, serde_json::json!({"state": 2}));
            assert_eq!(nowhere, tail[0x4D8..0x4E8], "the scripts never said: the tail's own");
            let volume = serde_json::json!({"bundle": 3, "typeId": 58, "typeIndex": 9});
            let there = place(&mut rig.b, serde_json::json!({"state": 2, "quarantine": {"sliceSet": 64, "volume": volume, "name": 0x5678}}));
            let mut want = 8u32.to_le_bytes().to_vec();
            want.extend(rig.b.run.as_ref().unwrap().activity.group_of(3).to_le_bytes());
            want.extend([58, 0, 9, 0]);
            want.extend(0x5678u32.to_le_bytes());
            assert_eq!(there, if on { want } else { nowhere.clone() });
            let free = place(&mut rig.b, serde_json::json!({"state": 2, "quarantine": null}));
            let mut want = u32::MAX.to_le_bytes().to_vec();
            want.extend(none.to_le_bytes());
            want.extend([0xFF, 0, 0xFF, 0xFF]);
            want.extend(none.to_le_bytes());
            assert_eq!(free, if on { want } else { nowhere });
        }
    }

    #[test]
    fn disarming_the_zone_ends_the_wipe() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut rig = WipeRig::new(&shared, true);
        rig.b.on_client_message(&incident(2079, None), 165, HOST, rig.t);
        rig.step(2.0, &shared);
        assert!(rig.b.wipe.is_some());
        rig.b.apply(SidecarMsg::HardWipeArmed { armed: false }, rig.t);
        assert_eq!(rig.b.wipe, None);
    }

    /// `D1_AH_SCRIPTS_ASSIST` (lab, synthetic): the wait and the kinds reach the sidecar's environment
    /// under the names the sidecar reads, only when the knob is set.
    #[test]
    fn the_assist_knob_reaches_the_sidecar_environment() {
        assert_eq!(AssistKnob::parse(None, None), Ok(None));
        assert_eq!(AssistKnob::parse(Some("  "), Some("squad")), Ok(None), "empty = off");
        assert!(AssistKnob::parse(Some("abc"), None).is_err());
        assert!(AssistKnob::parse(Some("0"), None).is_err());
        assert!(AssistKnob::parse(Some("-5"), None).is_err());
        for odd in ["1e3", ".5", "5.", "+5", "inf", "0x10"] {
            assert!(AssistKnob::parse(Some(odd), None).is_err(), "{odd}");
        }
        let on = AssistKnob::parse(Some(" 20 "), None).unwrap().unwrap();
        assert_eq!(
            on.sidecar_env(),
            vec![
                ("D1_SCRIPT_ASSIST_SECONDS".to_string(), "20".to_string()),
                ("D1_SCRIPT_ASSIST_KINDS".to_string(), ASSIST_DEFAULT_KINDS.to_string()),
            ]
        );
        let some = AssistKnob::parse(Some("2.5"), Some(" squad,trigger ")).unwrap().unwrap();
        assert_eq!(some.sidecar_env()[0].1, "2.5");
        assert_eq!(some.sidecar_env()[1].1, "squad,trigger");
    }

    /// The sidecar's assist lines are counted in the status file; the file has neither key without one.
    #[test]
    fn assist_lines_are_counted_in_the_status_file() {
        let dir = std::env::temp_dir().join(format!("d1-bridge-assist-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("status.json");
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge(&shared, false);
        b.set_status_file(Some(path.clone()));
        let t = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t);
        b.apply(phase(2, "hangar"), t);
        b.apply(SidecarMsg::Log { text: "an ordinary note".into() }, t);
        let _ = b.sensor_due(t);
        let v: Value = serde_json::from_str(&std::fs::read_to_string(&path).unwrap()).unwrap();
        assert!(v.get("assists").is_none() && v.get("assist_count").is_none(), "no assist, no keys");
        let line = format!("{ASSIST_LOG_PREFIX} main:12 sq.alive_count() > 0 after 20s [squad=true/1]");
        b.apply(SidecarMsg::Log { text: line.clone() }, t);
        let t2 = t + Duration::from_secs(1);
        let _ = b.sensor_due(t2);
        let v: Value = serde_json::from_str(&std::fs::read_to_string(&path).unwrap()).unwrap();
        assert_eq!(v["assist_count"], 1);
        assert_eq!(v["assists"], serde_json::json!([line]));
        let _ = std::fs::remove_dir_all(&dir);
    }

    /// A subclass quest's mission says so when its last fight begins, right after the film; no other phase and no other
    /// activity's does.
    #[test]
    fn a_subclass_quest_earns_the_subclass_after_its_film() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
        let mut t0 = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t0);
        run_for(&mut b, &mut t0, 0.2, &mut Vec::new());
        let hash = b.run.as_ref().unwrap().activity.hash;
        let earned = |shared: &Arc<Mutex<Shared>>| shared.lock().unwrap().lifecycle.iter().filter(|l| l.0 == "subclass").map(|l| l.1).collect::<Vec<_>>();
        b.apply(phase(2, "phase_longshot_kill"), t0);
        assert!(earned(&shared).is_empty(), "the phase of a mission that is no subclass quest");
        b.run.as_mut().unwrap().activity.index = 247;
        b.apply(phase(1, "phase_longshot_cinematic"), t0);
        assert!(earned(&shared).is_empty(), "the film is still to come");
        b.apply(phase(2, "phase_longshot_kill"), t0);
        assert_eq!(earned(&shared), [hash]);
        let warmind = include_str!("../../../../scripts/56578/act_cosmo_m2_dome_c/es/act_cosmo_m2_dome_c/act_cosmo_m2_dome_c.es");
        let scripts = [
            include_str!("../../../../scripts/56578/mission_marathon_hunter/es/mission_marathon_hunter/mission_marathon_hunter.es"),
            include_str!("../../../../scripts/56578/mission_marathon_titan/es/mission_marathon_titan/mission_marathon_titan.es"),
            include_str!("../../../../scripts/56578/mission_marathon_warlock/es/mission_marathon_warlock/mission_marathon_warlock.es"),
            warmind,
            warmind,
            warmind,
        ];
        for ((activity, phase), script) in SUBCLASS_PHASES.iter().zip(scripts) {
            assert!(script.contains(&format!("@phase(\"{phase}\"")), "{activity}: its script has no {phase}");
        }
    }

    /// Lost to Light's hidden door opens in the heroic mission only and not after a wipe; the cleared Ketch earns the rifle.
    #[test]
    fn the_ketch_opens_to_a_heroic_party_without_a_wipe() {
        let row = |(bundle, type_id, type_index): (u32, u8, i16)| ItemRef { bundle, type_id, type_index };
        for (activity, wiped, opens, pays) in [(239, false, true, 1), (594, false, true, 1), (239, true, false, 1), (238, false, false, 0)] {
            let shared = Arc::new(Mutex::new(Shared::default()));
            let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
            let mut t0 = Instant::now();
            b.on_client_message(&join(7), 165, HOST, t0);
            run_for(&mut b, &mut t0, 0.2, &mut Vec::new());
            b.encoders.device_rows = true;
            let run = b.run.as_mut().unwrap();
            (run.activity.index, run.wiped) = (activity, wiped);
            let group = run.activity.group_of(KETCH_DOOR.0);
            let mut change = |item, kind: &str, state| b.apply_change(ItemChange { item, kind: kind.into(), state, initial: false, wire: None }, t0);
            change(row(KETCH_DOOR), "device", serde_json::json!({"position": 1.0, "revision": 1}));
            change(ItemRef { type_id: KETCH_CLEARED.1, type_index: *KETCH_CARD.start(), ..row(KETCH_CLEARED) }, "playerObjective", serde_json::json!({"state": 2}));
            change(row(KETCH_CLEARED), "playerObjective", serde_json::json!({"state": 2}));
            change(row(KETCH_CLEARED), "playerObjective", serde_json::json!({"state": 3}));
            let key = RowKey { group, kind: KETCH_DOOR.1, index: KETCH_DOOR.2 };
            assert_eq!(b.rows.get(&key).is_some_and(|r| r.a.is_some()), opens, "{activity}, wiped {wiped}: the door");
            let card = RowKey { group, kind: KETCH_CLEARED.1, index: *KETCH_CARD.start() };
            assert_eq!(b.rows.get(&card).is_some_and(|r| r.a.is_some()), opens, "{activity}, wiped {wiped}: the card");
            let paid = shared.lock().unwrap().lifecycle.iter().filter(|l| l.0 == "subclass").count();
            assert_eq!(paid, pays, "{activity}: the rifle");
        }
    }

    #[test]
    fn inflight_old_slice_report_does_not_revert_outro_slice_list() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
        b.set_served_start(Some(25));
        let mut t0 = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t0);
        run_for(&mut b, &mut t0, 0.2, &mut Vec::new());
        b.run.as_mut().unwrap().activity.mission_list = None;
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(25));
        // Phase moves to slice set 26 (Arrival::Moving { region: 26 }).
        b.apply(SidecarMsg::Phase { index: 1, name: Some("cine_reveal_26".into()), name_hash: None, slice_hash: None, region: Some(26) }, t0);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(26));
        assert!(b.holding_for_arrival());
        // An in-flight udt 21 from the old slice (25, non-empty hash) arrives before the client
        // finishes the teleport to 26: it must NOT revert list_slice back to 25.
        let mut msg = vec![0u8; 0xC0];
        msg[0xB8..0xBC].copy_from_slice(&25u32.to_le_bytes());
        msg[0xBC..0xC0].copy_from_slice(&0x1234_5678u32.to_le_bytes());
        let bundles_before = shared.lock().unwrap().sent.iter().filter(|m| matches!(m, HostMsg::ActiveBundles { .. })).count();
        let active_before = b.run.as_ref().unwrap().areas_sent.clone();
        b.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: msg }, 165, HOST, t0);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(26));
        // Nor does the old slice set's rows go out, or its bundles become the active set.
        assert_eq!(b.run.as_ref().unwrap().areas_sent, active_before);
        assert!(b.run.as_ref().unwrap().whereabouts.values().all(|p| p.at != Some(25)));
        let bundles_after = shared.lock().unwrap().sent.iter().filter(|m| matches!(m, HostMsg::ActiveBundles { .. })).count();
        assert_eq!(bundles_after, bundles_before, "the ignored report sends no bundles");
        let old_rows = b.run.as_ref().unwrap().activity.slice_list(25).expect("slice set 25's list");
        let new_rows = b.run.as_ref().unwrap().activity.slice_list(26).expect("slice set 26's list");
        for (k, _) in old_rows.iter().filter(|(k, _)| !new_rows.iter().any(|(n, _)| n == k)) {
            assert!(!b.rows.is_listed(k), "slice set 25's row {k:?} stays unlisted");
        }
        // When the teleport finishes, slice set 26 remains active and /6/1 stays listed.
        b.teleport_finished(26, t0 + Duration::from_secs(1));
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(26));
        assert!(b.rows.is_listed(&RowKey { group: CINE, kind: 6, index: 1 }));
    }

    /// The move ends by the arrival timeout (no report, no teleport_finished): the target's list
    /// stays, and the old slice set's report after it is the client's own again.
    #[test]
    fn inflight_old_slice_report_then_arrival_by_timeout_keeps_the_target_list() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
        b.set_served_start(Some(25));
        let mut t0 = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t0);
        run_for(&mut b, &mut t0, 3.0, &mut Vec::new());
        b.run.as_mut().unwrap().activity.mission_list = None;
        b.apply(SidecarMsg::Phase { index: 1, name: Some("cine_reveal_26".into()), name_hash: None, slice_hash: None, region: Some(26) }, t0);
        assert!(b.holding_for_arrival());
        let mut msg = vec![0u8; 0xC0];
        msg[0xB8..0xBC].copy_from_slice(&25u32.to_le_bytes());
        msg[0xBC..0xC0].copy_from_slice(&0x1234_5678u32.to_le_bytes());
        b.on_client_message(&ClientMessage::ClientAuthoritativeDataUpdate { struct_image: msg }, 165, HOST, t0);
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(26));
        // Nothing arrives: the hold ends by the timeout, with slice set 26 listed.
        run_for(&mut b, &mut t0, 119.0, &mut Vec::new());
        assert!(b.holding_for_arrival());
        run_for(&mut b, &mut t0, 4.0, &mut Vec::new());
        assert!(!b.holding_for_arrival(), "taken as arrived after the timeout");
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(26));
        assert!(b.run.as_ref().unwrap().whereabouts.values().all(|p| p.at != Some(25)));
        assert!(b.rows.is_listed(&RowKey { group: CINE, kind: 6, index: 1 }));
    }

    /// A mission host's arrival relist follows the same rules as a client report: a slice set no
    /// phase names (and the knob off) stays withheld, so the list the client holds is not changed.
    #[test]
    fn arrival_keeps_a_mission_hosts_withheld_slice_list_withheld() {
        let shared = Arc::new(Mutex::new(Shared::default()));
        let mut b = bridge_delayed(&shared, false, false, profile_reveal(true), Duration::ZERO);
        b.set_served_start(Some(25));
        b.set_relist_private_slices(false);
        let mut t0 = Instant::now();
        b.on_client_message(&join(7), 165, HOST, t0);
        run_for(&mut b, &mut t0, 0.2, &mut Vec::new());
        let rows = b.run.as_ref().unwrap().activity.slice_list(26).expect("slice set 26's list");
        {
            let run = b.run.as_mut().unwrap();
            run.activity.mission_list = Some(MissionHostList {
                public_slices: vec![],
                relists: HashMap::from([(26, rows)]),
                start_relist: (0, Vec::new()),
            });
            run.list_slice = Some(25);
            run.phase_slice = None;
            run.arrival = Some(Arrival::Moving { region: 26, since: t0 });
        }
        b.teleport_finished(26, t0 + Duration::from_secs(1));
        assert!(matches!(b.run.as_ref().unwrap().arrival, Some(Arrival::Cushion { region: 26, .. })));
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(25), "withheld: not a phase's slice set");
        // The same arrival when a phase names the slice set restores its list.
        {
            let run = b.run.as_mut().unwrap();
            run.phase_slice = Some(26);
            run.arrival = Some(Arrival::Moving { region: 26, since: t0 });
        }
        b.teleport_finished(26, t0 + Duration::from_secs(2));
        assert_eq!(b.run.as_ref().unwrap().list_slice, Some(26));
    }
}
