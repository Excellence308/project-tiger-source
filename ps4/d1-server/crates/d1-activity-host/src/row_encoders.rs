// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! ⭐ Row encoders: BullShcript's item states (`ItemChange`, MIT, `src/host/state/items.ts`) into
//! build 56578 sensor-row value images, and the codec that turns a [`FramePlan`] into udt 5 bytes.
//!
//! # Two layers
//!
//! * **[`RowEncoders`]** turns one script row change (`kind` + `state` JSON) into the row's A value
//!   image. Only fields with 56578 evidence are written; everything else in the image is kept from
//!   the world's base list (or the client's default), and each script field we cannot place is
//!   logged once as not encoded. A kind with no 56578 field map returns [`Encoded::Unsupported`]
//!   and the row keeps its served value. The per-kind evidence is in each encoder's doc.
//! * **The host's wire codec** ([`AhWireCodec`]) turns a planned frame into wire bytes, through
//!   its `encode_sensor_entries` and `encode_object` methods: the client's own codec by default
//!   (`d1_oracle::sensor::SensorFrameEncoder`, codecs kept between frames), stream B's native RSAT
//!   codec (`native::NativeCodec`, `D1_RSAT_NATIVE=1`) where it covers every schema. There is no
//!   second codec abstraction. [`CodecWorker`] runs it off the connection loop.
//!
//! # What the evidence supports, per row kind
//!
//! | Kind (type id) | A tag | Written from the script | Evidence |
//! |---|---|---|---|
//! | lifetime (16) | `0x808008A3` | state (+0), optional mission-phase tuple (+4/+8/+0xC) | 52 live captures: 0→1→3, 4 around cinematics, gameplay ends 6→(30 s)→7, cinematic-only 6,8; tuple geometry from the descriptor, meaning from TU0 (unverified) |
//! | cinematic (6) | `0x8080254D` | start (+0), change counter (+4), playing (+8) | `0x403140` setter; live start = stamp − 1 |
//! | player trigger (29) | `0x80800463` | enabled (+0), arming tick (+4, i32) | our armed images; live +4 changes |
//! | squad (1) | `0x8080071E` | objective ref (+0), count (+0x2C/+0x30), generation (+0x44) | d1-squad-states.py layout; live objective ref |
//! | player objective (32) | `0x80802A1B` | mode (+0), nav point (+0x60..) and its place (+0x50: where the marker goes while the client cannot find the nav point, 56578 `0x3d8a62`), path bubble (+0x4C; we send the machine id, or none under `D1_AH_OBJECTIVE_NO_PATH_HINT`), and with `progress` the counter: current (+0x30), total (+0x34), source ref none (+0x38) | sensor_objective.rs (native divide16) |
//! | object (4) | `0x808007D9` | incarnation (+0), created (+8); with `D1_AH_SCRIPTS_INTERACTABLE` also the placement's interactable command (slot 0) and device command (slot 1) | blockers-2026-10-15 layout |
//! | scoreboard (15) | `0x808008D0` | player row 0 stats, f32 at +0x20 + 4·column | the post-game scoreboard (kills 0, precision 18, deaths 22) |
//! | sequence (5) | `0x808029A1` | start (+0, i32), step (+4, u8), target ref (+0x18) | 56578 apply `0x40CE50`/evaluator `0x40D000` (native, breach-sequences 31 Oct); the reference's move to +0x18 (final-build note); TU0 SequenceAuth [3] is the target |
//! | actor (2) | `0x80800868` | generation (+0); when named: `dispose` (+4: erase 0, kill 1, keep -1), `enabled` (+6), `placement` (+0x50 a control path, +0x58 a marker); command script (+0xB0: cookie, pc, count, 64-byte atoms at +0xC0: snap_to, move_to, face, sleep, set_channel, scripted_sequence) | d1-member-states.py's image, native-tested (the Breach entrances play, 1 Nov); orders and placement: build 56578 0x1bcd60, 0x1684a0, native-tested (a dropship flight, 18 Dec) |
//! | passenger (37) | `0x80802213` | generation (+0), passenger (+4, a named member; none = the drop) | build 56578 0x408830 / 0x408b80, native-tested (18 Dec) |
//! | loot (35) | `0x80802317` | enabled (+0), name ref none (+4), epoch (+12, +1 per reset) | the descriptor; the content decides what drops; not yet seen in game |
//! | machine (40) | `0x80800556` | the performance: cue (+0), override (+4, empty), generation (+8) | 56578 apply `0x287230` and updater `0x21e730`; JOIN111's dispatch (ghost-light note) |
//! | trigger group (30) | `0x8080040E` | state (+8, i8 2-bit, bias 1: -1..2) | the descriptor: the only field with BullShcript's range (-1 until written); the volume ref at +0 is kept |
//! | device (22) | `0x80803217` | three channels of 8 bytes (f32 value, 16-bit counter, bool snap): channel 0 = the position and the scripts' stamp, 1 (the power) and 2 zero; only with `D1_AH_SCRIPTS_DEVICE_ROWS` | 56578 apply `0x4040f0`: channel 0 to the device's position (`0x5d3eb0`), 1 to its power (`0x5d3d90`); live captures of the older build, read with this layout |
//! | timer (17), hard-wipe globals (34), object filter (33) | | nothing | layout from the descriptor ([`ROW_LAYOUTS`]), meaning open: refused |

use std::collections::{HashMap, HashSet};
use std::sync::mpsc::{channel, Receiver, Sender, TryRecvError};
use std::sync::Arc;

use crate::codec::AhWireCodec;

use serde_json::Value;

use crate::rows::{FramePlan, Row, RowKey};

// ── the codec ────────────────────────────────────────────────────────────────────────────────────

/// An encoded frame: the bytes (stamp 0) and where the stamp sits.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct EncodedFrame {
    pub bytes: Vec<u8>,
    pub stamp_bit: usize,
}

/// Work for the codec: a planned frame, or one object (an incident's metadata body).
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum CodecJob {
    Frame(FramePlan),
    Object { tag: u32, image: Vec<u8> },
}

/// A finished job, in submission order.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum CodecDone {
    Frame(Result<EncodedFrame, String>),
    /// `(bits, payload)`.
    Object(Result<(u32, Vec<u8>), String>),
}

/// Run one job through the host's wire codec: [`AhWireCodec::encode_sensor_entries`] and
/// [`AhWireCodec::encode_object`], the client's own codec by default and stream B's native one
/// (`native::NativeCodec`, `D1_RSAT_NATIVE=1`) where it covers the schemas.
pub fn run_job(codec: &dyn AhWireCodec, job: &CodecJob) -> CodecDone {
    match job {
        CodecJob::Frame(plan) => CodecDone::Frame(
            codec
                .encode_sensor_entries(&plan.to_entry_frame())
                .map(|(bytes, stamp_bit)| EncodedFrame { bytes, stamp_bit })
                .map_err(|e| e.to_string()),
        ),
        CodecJob::Object { tag, image } => {
            CodecDone::Object(codec.encode_object(*tag, image).map_err(|e| e.to_string()))
        }
    }
}

/// A codec run on the caller's thread (tests).
pub type InlineCodec = Box<dyn FnMut(&CodecJob) -> CodecDone + Send>;

/// Runs the host's codec off the connection loop: the client's codec waits on its oracle worker,
/// so [`Self::submit`] queues a job and returns at once, and [`Self::poll`] takes each result when
/// it is ready. `Err` from [`Self::poll`]: the worker is gone.
pub struct CodecWorker {
    tx: Option<Sender<CodecJob>>,
    rx: Option<Receiver<CodecDone>>,
    inline: Option<(InlineCodec, std::collections::VecDeque<CodecDone>)>,
}

impl CodecWorker {
    /// A worker thread running `codec`.
    pub fn spawn(codec: Arc<dyn AhWireCodec>) -> Self {
        let (tx, jobs) = channel::<CodecJob>();
        let (done, rx) = channel();
        let spawned = std::thread::Builder::new().name("d1-ah-rows".into()).spawn(move || {
            tracing::info!("udt 5 rows and incident bodies: {}", codec.name());
            while let Ok(job) = jobs.recv() {
                if done.send(run_job(&*codec, &job)).is_err() {
                    return;
                }
            }
        });
        match spawned {
            Ok(_) => Self { tx: Some(tx), rx: Some(rx), inline: None },
            Err(e) => {
                tracing::error!("the row codec thread did not start: {e}");
                Self { tx: None, rx: None, inline: None }
            }
        }
    }

    /// Encode on the caller's thread.
    pub fn inline(codec: InlineCodec) -> Self {
        Self { tx: None, rx: None, inline: Some((codec, Default::default())) }
    }

    pub fn submit(&mut self, job: CodecJob) {
        if let Some((codec, out)) = self.inline.as_mut() {
            out.push_back(codec(&job));
            return;
        }
        let sent = self.tx.as_ref().is_some_and(|tx| tx.send(job).is_ok());
        if !sent {
            self.tx = None;
        }
    }

    pub fn poll(&mut self) -> Option<Result<CodecDone, String>> {
        if let Some((_, out)) = self.inline.as_mut() {
            return out.pop_front().map(Ok);
        }
        let Some(rx) = self.rx.as_ref() else {
            return Some(Err("the row codec thread is gone".into()));
        };
        match rx.try_recv() {
            Ok(r) => Some(Ok(r)),
            Err(TryRecvError::Empty) if self.tx.is_some() => None,
            Err(_) => {
                self.rx = None;
                Some(Err("the row codec thread is gone".into()))
            }
        }
    }
}

// ── the encoders ─────────────────────────────────────────────────────────────────────────────────

pub const TAG_LIFETIME: u32 = d1_oracle::sensor::TAG_SENSOR_VALUE;
pub const TAG_CINEMATIC: u32 = 0x8080_254D;
pub const TAG_PLAYER_TRIGGER: u32 = 0x8080_0463;
pub const TAG_SQUAD: u32 = 0x8080_071E;
/// A kind-3 objective row's value (live capture: A Guardian Rises' three, each sent as 28 zero bytes
/// when its area's squads were first placed: 0xFC0E45A3/3/20 at 581 s, 0x9243DFFB/3/3 at 772.6 s,
/// 0x062DD95D/3/4 at 866.2 s).
pub const TAG_OBJECTIVE: u32 = 0x8080_04FA;
pub const OBJECTIVE_SIZE: usize = 28;
pub const KIND_OBJECTIVE: u8 = 3;
/// A squad's: the set of firing areas it fights in when no objective gives it one.
const SQUAD_AREAS: usize = 0x08;
/// A squad's: the name of the spawn point it comes in at.
const SQUAD_POINT: usize = 0x4C;
/// A squad value's body-count cells: u16s from `+0x30`. The client's schema (array 0x80805ba9) takes 8, and with one more the
/// whole update stays unsent.
pub const SQUAD_CELLS: usize = 8;
/// A squad value's temperament hashes: u32s from `+0x14` to the cell count at `+0x2C`.
pub const SQUAD_TEMPERAMENTS: usize = 6;
pub const TAG_PLAYER_OBJECTIVE: u32 = d1_oracle::sensor_objective::TAG;
pub const TAG_OBJECT: u32 = 0x8080_07D9;
/// A prop command's typed value: three (i32, i32, f32) channels (JOIN210, 01.24; the Breach's
/// activation in the step schedule). F41.
pub const TAG_DEVICE_COMMAND: u32 = 0x8080_279A;
/// The prop state image must reach past the command's third channel.
const DEVICE_COMMAND_END: usize = 0x40 + 3 * 0xC;
pub const TAG_SCOREBOARD: u32 = 0x8080_08D0;
pub const TAG_SEQUENCE: u32 = 0x8080_29A1;
/// A sequence's switches at most: the words between `+0xC` and the target at `+0x18`.
const SEQUENCE_SWITCHES: usize = 3;
pub const TAG_ACTOR: u32 = 0x8080_0868;
pub const TAG_MACHINE: u32 = 0x8080_0556;
/// How many cues a machine row holds (its value is 48 bytes: the performance, the count and four pairs).
const MACHINE_CUES: usize = 4;
pub const TAG_TRIGGER_GROUP: u32 = 0x8080_040E;
pub const TAG_TIMER: u32 = 0x8080_0725;
pub const TAG_HARD_WIPE: u32 = 0x8080_04A4;
pub const TAG_OBJECT_FILTER: u32 = 0x8080_0750;

pub const KIND_SQUAD: u8 = 1;
pub const KIND_ACTOR: u8 = 2;
pub const KIND_SEQUENCE: u8 = 5;
pub const KIND_TIMER: u8 = 17;
pub const KIND_TRIGGER_GROUP: u8 = 30;
pub const KIND_OBJECT_FILTER: u8 = 33;
pub const KIND_HARD_WIPE: u8 = 34;
pub const KIND_MACHINE: u8 = 40;
pub const KIND_OBJECT: u8 = 4;
pub const KIND_CINEMATIC: u8 = 6;
pub const KIND_SCOREBOARD: u8 = 15;
pub const KIND_LIFETIME: u8 = 16;
pub const KIND_PLAYER_TRIGGER: u8 = 29;
pub const KIND_PLAYER_OBJECTIVE: u8 = 32;
/// The passenger seat row, kind 37 (build 56578). Its A (`0x80802213`, 12 bytes) is `+0` a generation
/// (i32, 31 bits) and `+4` the passenger's reference; its B (`0x8080228D`) has the same layout.
pub const KIND_PASSENGER: u8 = 37;
/// An objective task row (type 36, BullShcript's objective_task): one 31-bit counter at +0, which
/// a script counts up (a follow-the-player task counts its rounds). #1341. Sources:
/// - the layout `(0, 261)` and the size: build 56578's descriptor (`ps4/fixtures/56578/rtti/`
///   `schemas.tsv`: `0x808015f1`, 4 bytes, one field; `fields.tsv`: +0, kind 261, 31 bits);
/// - the pairing of type 36 with `0x808015F1`: the private live Prison of Elders level 28 capture
///   (Xbox 360 build 51539). Each faction's `main_objective__follow_player_task` row (type 36)
///   went out as bodies that the client's codec decodes with this tag to exactly its 32 bits, reading
///   0, then 1, 2, 3 during the rounds. Our reading: other 4-byte tags also decode those bodies, and
///   the client's own type-to-tag table has not been read for type 36.
pub const KIND_OBJECTIVE_TASK: u8 = 36;
pub const TAG_OBJECTIVE_TASK: u32 = 0x8080_15F1;
pub const TAG_PASSENGER: u32 = 0x8080_2213;

/// The loot row, kind 35: A `0x80802317` (16 bytes: bool enabled, name ref, i32 epoch); no B.
pub const KIND_LOOT: u8 = 35;
pub const TAG_LOOT: u32 = 0x8080_2317;

/// A content device row, type 22 (#945): A `0x80803217`, three channels (see [`ROW_LAYOUTS`]).
pub const KIND_DEVICE: u8 = 22;
pub const TAG_DEVICE_ROW: u32 = 0x8080_3217;

pub const NONE_HASH: u32 = 0x811C_9DC5;

/// The ghost link row, kind 63 (`gl_*`, `*_ghost_link`, build 56578): something a Ghost scans. Its A (`0x808030CC`) is `+0` an
/// i32 and `+4` a bool, its B (`0x8080315E`) `+0` a bool, `+4` an f32 and `+8` an i32 (the descriptors).
/// Seen in a lab game (Paradox, 28 Dec 2026): a new number with the bool set shows the "Scan" prompt; the client says the number
/// back, with `+0` set while a Ghost is at it and `+4` how far it is.
pub const KIND_GHOST_LINK: u8 = 63;
pub const TAG_GHOST_LINK: u32 = 0x8080_30CC;

/// An activity's own score, kind 11 (from The Taken King on, build 56578). Its A (`0x80803116`, 16 bytes) is the list a sequence has
/// at `+8`: `+0` how many masks, `+4` the first. A bit enables a section of the content's list. The client's evaluator (56578
/// `0x402210`, `0x40e050`) begins an enabled section at once, or as the player enters the volume it names, and plays the highest one
/// begun; with none it stops the piece. Read from the code and the descriptor; heard in Cayde's Stash.
pub const KIND_MUSIC: u8 = 11;
pub const TAG_MUSIC: u32 = 0x8080_3116;

/// The hop-on row, kind 24 (`ho_*`, build 56578): an effect the client attaches to every object a filter names, a
/// boss's shield for one. Its A (`0x8080065C`, 96 bytes) is `+0` a bool, `+4` an i32 trigger count, `+8` the object
/// filter row it reads and `+0x10` a typed value naming the targets instead of a filter. The client attaches and
/// detaches as the matches change (56578 0x122750, every fifth update: 0x122830 attaches, 0x1229c0 detaches); with the
/// bool set it attaches only when the row's value changes. Its B (`0x8080048A`): `+4` the effect is on something.
pub const KIND_HOP_ON: u8 = 24;
/// `checkpoint_racing.race_track` of the four race maps.
pub const KIND_RACE_TRACK: u8 = 25;
pub const TAG_RACE_TRACK: u32 = 0x8080_3218;
pub const TAG_HOP_ON: u32 = 0x8080_065C;
pub const HOP_ON_LEN: usize = 96;
/// The hop-on target "every player": a `0x80800C8F` holding one typed value, the empty `0x80800E32`.
pub const TAG_HOP_ON_SET: u32 = 0x8080_0C8F;
pub const TAG_HOP_ON_PLAYERS: u32 = 0x8080_0E32;
/// The hop-on target "whoever stands in this volume": its one typed value then is a `0x80800D04`, the volume's reference.
pub const TAG_HOP_ON_VOLUME: u32 = 0x8080_0D04;
/// The object filter's predicates besides [`TAG_FLAG_PREDICATE`], each with `+0` an i8 (0 adds its matches, 1 takes them
/// out) and its subject after it (the client's table of handlers, 56578 0x1258d0): a squad's members, one object row,
/// one named member, every player, and what stands in a volume (`+1` a bool, `+4` the volume; taking out with the bool
/// false leaves only what is inside, 0x126390).
pub const TAG_PREDICATE_SQUAD: u32 = 0x8080_06E5;
pub const TAG_PREDICATE_OBJECT: u32 = 0x8080_06D7;
pub const TAG_PREDICATE_MEMBER: u32 = 0x8080_091D;
pub const TAG_PREDICATE_PLAYERS: u32 = 0x8080_08F2;
pub const TAG_PREDICATE_VOLUME: u32 = 0x8080_046E;
/// Two more: one player, by his bundle's row (`+4`), and everything that carries a status, by the raw hash of its name (`+4`).
pub const TAG_PREDICATE_PLAYER: u32 = 0x8080_05F2;
pub const TAG_PREDICATE_STATUS: u32 = 0x8080_0623;
pub const KIND_VOLUME: u8 = 58;
/// A safe zone (kind 27) counts the objects inside its volume, a player monitor (kind 28) the players. Both read one A
/// (`0x808006EB`, 12 bytes): `+0` the object filter row that says who counts, `+8` a bool, there is one.
pub const KIND_SAFE_ZONE: u8 = 27;
pub const KIND_PLAYER_MONITOR: u8 = 28;
pub const TAG_ZONE: u32 = 0x8080_06EB;
/// An object a player can pick up and carry: an empty command beside the object's others (1 byte).
pub const TAG_CARRY_COMMAND: u32 = 0x8080_063A;
/// The marker an object has over it on the screen (the client's reader: 56578 0x3c89f0): `+0` a bool, it shows; `+4` the filter
/// that says who sees it (none: everybody); `+0xC` an i8, its kind (0 to 31), by which the HUD picks its picture (`0x3c838a`,
/// `0x65c9a7`, `0xa6bb07`), and `+0x10` the name of a faction, whose emblem a marker of kind 18 has (`0xa7875e`, `0x54d000`), both
/// left as they are at -1 and the empty name; `+0x14` an i32 the HUD has as a number of the mark's own (`0x3c853a`, `0xa78ded`;
/// -1: as it is); `+0x18` and `+0x1C` two distances (0: the content's).
///
/// The kinds, seen one after the other over a patrol beacon (25 Dec 2026): 3, 4 and 18 (the beacons' own) a star in a circle, 13 a
/// public event, 14 a shield, 15 a Ghost, 16 a diamond in four arrows, 17 a triangle, 21 a ring, 5 to 9, 19, 22, 26, 27, 30 and 31
/// others, 29 an empty diamond; no picture for the rest.
///
/// With kind 18 the number is the kind of patrol mission. Seen the same way: 0 a star in a filled circle, 1 a star in a ring, 2 a
/// diamond in four arrows (kill), 4 a triangle (collect), 5 a Ghost (scan), 6 a compass (survey), 7 two Ghosts, 8 a clock, 9 a IX,
/// 10 a skull in four arrows, 11 and 12 the halves of a ring, 13 SIVA's sign (quarantine); 3 was not in the recording, 14 to 20 empty.
pub const TAG_MARKER_COMMAND: u32 = 0x8080_2BA1;
/// Where a player objective's value has a number the HUD's entry for it takes (56578 `0x40b01c` -> `0x992346`), 0 where nothing is
/// told. Ours, by its likeness to the marker's: the kind of patrol mission, for the picture beside the text.
pub const OBJECTIVE_PATROL: usize = 0x2C4;
/// The kind of an objective's first waypoint, 0 to 15: 1 a mission's, which shows with the Ghost out, 3 a turn of the way there,
/// 4 a public event's (by what the client does with it, and seen in the game on 27 Dec 2026).
const OBJECTIVE_MARKER: usize = 0x40;
/// An objective has ten of them, 64 bytes each (the type's fields; 56578 `0x3d87b0` reads one).
const OBJECTIVE_MARKERS: usize = 10;
const OBJECTIVE_MARKER_SIZE: usize = 0x40;

/// The area a waypoint is in (`area`, the slice set by eight, where the content tells it). What the client does there is the objective's
/// own directive's to say: find the way to the nearest one, draw each where it is, or none once in that area (56578 `0x40ac4c`,
/// `0x3d8856`). Without an area it only ever finds the way.
fn waypoint_area(image: &mut [u8], at: usize, point: Option<&Value>) {
    if let Some(area) = point.and_then(|p| p.get("area")).and_then(Value::as_u64).filter(|a| *a < 0x80) {
        put_u32(image, at + 0xC, area as u32);
    }
}
/// Where an objective's first waypoint stands, three floats: its place while the nav point's area is not loaded.
const OBJECTIVE_PLACE: usize = 0x50;
/// And which of its definition's directives (title, text, look of the counter: 20 bytes each) it shows, 0 the first (56578 `0x40ae6d`).
pub const OBJECTIVE_DIRECTIVE: usize = 0x0C;
/// An objective's countdown (56578 `0x40b660`): the timer struct `0x80800AB3` (see [`TAG_COUNTDOWN_COMMAND`]) here, and a bool
/// after it that shows it. The HUD counts what is left, `base + offset - (offset + (now - start) x rate)`.
const OBJECTIVE_TIMER: usize = 0x10;
const OBJECTIVE_TIMER_SHOWN: usize = 0x2C;
/// Which players of the instance take part in it, one bit each. To the others a public event is announced only, and the time it has
/// left stands at its marker (56578 `0x40ba6e`, `0x40b714`).
const OBJECTIVE_PLAYERS: usize = 0x2C0;
/// The byte an objective's mode is in, and the mode "done".
const OBJECTIVE_DONE: u8 = 4;
/// What the client reports of a carried object, a component of the object's B: a bool (somebody has it), the holder's
/// key after it.
pub const TAG_CARRY_STATE: u32 = 0x8080_0478;

/// A squad's row with its bookkeeping as before any game ran it. A game that is granted an area copies each squad's B if a game
/// ran it (`+0x1B`), its own from an earlier visit too, and makes what the row asks for less the lost and the standing in it
/// (56578 0x103630, 0x102C10); from this one it starts the squad anew. None for a row without values or that is no squad.
pub fn fresh_squad(key: &crate::rows::RowKey, row: &crate::rows::Row) -> Option<crate::rows::Row> {
    let squad = key.kind == KIND_SQUAD && row.has_b && row.a.is_some();
    squad.then(|| crate::rows::Row { b: Some((crate::sense::SQUAD_B_TAG, vec![0; SQUAD_B_SIZE])), ..row.clone() })
}

const SQUAD_B_SIZE: usize = 0xA0;

/// A knob that is on only as `1`.
fn knob(name: &str) -> bool {
    std::env::var(name).is_ok_and(|v| v.trim() == "1")
}

/// A squad row's generation, as the client counts it. Build 56578 (0x103b80) acts on a new value at `+0x44`: it deals with
/// the squad's standing members by `+0x74` (0 takes them away, 1 kills them, anything else lets them live on without a
/// squad), then forgets how many it lost. The body cells (`+0x30`) are a running total: the client makes what is asked
/// less what it lost and what stands (0x102c10), so a larger total refills a squad and a smaller one changes nothing by
/// itself. `+0x60` counts the objectives the squad was given the same way.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SquadWire {
    pub generation: u32,
    /// `+0x74`: what becomes of the members the generation finds.
    pub policy: i8,
    /// The script killed the squad and has not placed it since: no bodies are asked for.
    pub empty: bool,
    /// `+0x60`: 0 without an objective, 1 with its first, one more for each after it.
    pub binding: u32,
    /// The bodies the script asks for, per cell, in all since the generation began.
    pub cells: Vec<i64>,
    /// The most cells it ever asked for.
    widest: usize,
    asked: i64,
    objective: Option<MappedRef>,
    wave: u64,
    placed_at: Option<i64>,
    killed: i64,
    /// Only where a squad just leaves ([`RowEncoders::leaves`]): the generations kills and removals made beside the wave's,
    /// and whether one still waits for its placement.
    pub bumps: u32,
    /// What the generations count from ([`RowEncoders::set_squads_from`]).
    from: u32,
    gone: bool,
    /// Per cell, who fell before the area was entered again ([`RowEncoders::fallen`]): the scripts' totals still hold them, `cells` does not.
    pub fallen: Vec<i64>,
    /// Per cell, what the client last said this generation lost.
    lost: Vec<i32>,
}

/// What a script's squad state says about its placement.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct SquadPlacement {
    pub wave: u64,
    pub cells: Vec<i64>,
    pub placed_at: Option<i64>,
    /// How often the script killed the squad.
    pub killed: i64,
    pub objective: Option<MappedRef>,
    /// The squad stands through its named members, which are no cells (the script runner's `named`).
    pub named: bool,
}

impl SquadPlacement {
    fn asked(&self) -> i64 {
        self.cells.iter().sum::<i64>() + i64::from(self.named)
    }
}

impl SquadWire {
    fn first(p: SquadPlacement, from: u32) -> Self {
        Self {
            generation: (p.wave as u32).wrapping_add(1).wrapping_add(from),
            policy: 0,
            empty: false,
            binding: u32::from(p.objective.is_some()),
            asked: p.asked(),
            widest: p.cells.len(),
            cells: p.cells,
            objective: p.objective,
            wave: p.wave,
            placed_at: p.placed_at,
            killed: p.killed,
            from,
            bumps: 0,
            gone: false,
            fallen: Vec::new(),
            lost: Vec::new(),
        }
    }

    /// Everybody it was asked for fell. Not said of one that stands through named members too, or whose count is the content's own.
    fn all_down(&self) -> bool {
        let cells: i64 = self.cells.iter().sum();
        let named = self.asked > cells + self.fallen.iter().sum::<i64>();
        !self.empty && !named && cells > 0 && self.cells.iter().enumerate().all(|(i, n)| i64::from(self.lost.get(i).copied().unwrap_or(0)) >= *n)
    }

    /// More bodies in the same wave come on top of the fallen; anything else places the squad anew.
    fn less_the_fallen(&mut self, p: &mut SquadPlacement) {
        if p.wave > self.wave || p.killed > self.killed || p.asked() < self.asked || (p.asked() == self.asked && p.placed_at != self.placed_at) {
            self.fallen.clear();
        }
        self.asked = p.asked();
        if !self.empty {
            p.cells.iter_mut().zip(&self.fallen).for_each(|(n, down)| *n = (*n - down).max(0));
        }
    }

    /// [`Self::step`] outside the row knobs' activities: the generation stays the wave's, but for a kill, a removal and the
    /// placement after one of them.
    fn step_leaving(&mut self, mut p: SquadPlacement) {
        let (before, asked) = (self.asked, p.asked());
        self.widest = self.widest.max(p.cells.len());
        if p.killed > self.killed {
            self.bumps += 1;
            (self.policy, self.empty, self.gone) = (1, true, true);
        } else if asked == 0 && before > 0 && !self.empty {
            // (not the bodies a kill takes back: that generation has to stay a kill)
            self.bumps += 1;
            (self.policy, self.empty, self.gone) = (0, false, true);
        } else if self.gone && asked > 0 && (before == 0 || (self.empty && (asked > before || p.placed_at != self.placed_at))) {
            // The removal's or the kill's +0x74 stays on it: the client may get only this generation.
            self.bumps += 1;
            (self.empty, self.gone) = (false, false);
        } else if p.wave > self.wave {
            if !self.gone {
                self.policy = -1;
            }
            self.empty = false;
        }
        let generation = (p.wave as u32).wrapping_add(1).wrapping_add(self.from).wrapping_add(self.bumps);
        if generation != self.generation {
            self.lost.clear();
        }
        self.generation = generation;
        self.less_the_fallen(&mut p);
        (self.cells, self.placed_at) = (p.cells, p.placed_at);
        (self.wave, self.killed) = (self.wave.max(p.wave), self.killed.max(p.killed));
    }

    /// The squad's next state from the script. A kill, a new wave, fewer bodies and a placement after a kill or a removal are
    /// each a new generation; more bodies are the same one.
    fn step(&mut self, mut p: SquadPlacement) {
        let (before, asked) = (self.asked, p.asked());
        self.widest = self.widest.max(p.cells.len());
        let next = |s: &mut Self, policy: i8, empty: bool| {
            s.generation = s.generation.wrapping_add(1);
            (s.policy, s.empty) = (policy, empty);
            s.lost.clear();
        };
        if p.killed > self.killed {
            next(self, 1, true);
        } else if p.wave > self.wave
            // (not the bodies a kill takes back: that generation has to stay a kill)
            || (asked < before && !self.empty)
            || (before == 0 && asked > 0)
            || (self.empty && (asked > before || p.placed_at != self.placed_at))
        {
            next(self, 0, false);
        }
        if p.objective != self.objective && p.objective.is_some() {
            self.binding += 1;
        }
        self.less_the_fallen(&mut p);
        (self.objective, self.cells, self.placed_at) = (p.objective, p.cells, p.placed_at);
        (self.wave, self.killed) = (self.wave.max(p.wave), self.killed.max(p.killed));
    }
}

/// A named member's incarnation, as the client counts it. A new value at `+0` puts the unit it has away by `+4` (0 erases,
/// 1 kills it, -1 leaves it: build 56578 0x1bea00) and, with `+6` set, makes a new one. The scripts' own incarnation counts
/// only the times they place a member that stands, so a removal and the placement after it are counted here.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ActorWire {
    pub generation: u32,
    pub policy: i8,
    pub up: bool,
    /// The scripts' own.
    pub incarnation: u32,
    killed: u64,
    /// Outside the row knobs' activities, a member nothing has removed or killed yet: its row is as without this.
    quiet: bool,
}

impl ActorWire {
    fn step(&mut self, placed: bool, incarnation: u32, killed: u64) {
        if self.quiet {
            if killed <= self.killed && (placed || !self.up) {
                (self.generation, self.up, self.incarnation) = (incarnation, placed, incarnation);
                return;
            }
            self.quiet = false;
        }
        let next = |s: &mut Self, policy: i8, up: bool| {
            s.generation += 1;
            (s.policy, s.up) = (policy, up);
        };
        if killed > self.killed {
            next(self, 1, false);
        } else if placed != self.up && (placed || self.up) && !(self.policy == 1 && !self.up && incarnation == self.incarnation) {
            next(self, 0, placed);
        } else if placed && incarnation != self.incarnation {
            next(self, 0, true);
        }
        (self.incarnation, self.killed) = (incarnation, self.killed.max(killed));
    }
}

/// Who carries an object, from its B (`0x80800387`: `+0x20` the number of components, one each 0x40 bytes from `+0x30`):
/// the holder's key as the client writes it, `None` while nobody does.
pub fn carried_by(image: &[u8]) -> Option<[u8; 8]> {
    let n = (u32_at(image, COMMAND_COUNT)? as usize).min(3);
    (0..n).map(|i| COMMAND_FIRST + COMMAND_STRIDE * i).find_map(|at| {
        let payload = image.get(at + 0x10..at + 0x19)?;
        (u32_at(image, at) == Some(TAG_CARRY_STATE) && payload[0] & 1 == 1).then(|| payload[1..9].try_into().unwrap())
    })
}

/// The type-12 player bundle's A value (`0x808022A5`, 0x78 bytes; B `0x80802C30` has the same
/// layout). The client links its player to the bundle whose A `+0x40` equals the player's key,
/// and rung 34's arrival hold (task 9) waits for that link. A Guardian Rises' hand lists carry one
/// for `0x4786C0E0/0xC/5`; generated worlds and the public lists had none (run fg6d, F32).
pub const TAG_PLAYER_BUNDLE: u32 = 0x8080_22A5;
pub const KIND_PLAYER_BUNDLE: u8 = 12;
/// Its B value (what the client reports): the same 0x78-byte layout (`schemas.tsv`).
pub const TAG_PLAYER_BUNDLE_SENSED: u32 = 0x8080_2C30;

/// Copy what a client reported of its own player (B) into the record the host serves of it (A), as
/// the live hosts did after the client's reports: the area it stands in, whether it may spawn and
/// has, and the bytes after them (56578 `0x4098E0` writes them in B).
pub fn mirror_player_state(a: &mut [u8], b: &[u8]) {
    if a.len() == PLAYER_BUNDLE_LEN && b.len() == PLAYER_BUNDLE_LEN {
        a[0..4].copy_from_slice(&b[0..4]);
        a[8..0x0D].copy_from_slice(&b[8..0x0D]);
        // Alone it is 0 until the player is in the world, then 1; a fireteam's size stays.
        if a[PLAYER_PARTY] < 2 {
            a[PLAYER_PARTY] = b[9] & 1;
        }
    }
}

/// How many players the fireteam has (u8). The client asks it how long a dead player waits before it may
/// come back by itself (56578 `0x3DD790`, from the activity's own options): alone at once, from two players
/// on 5 s, and 30 s in a darkness zone, so that a teammate can revive it. The recordings: 1 alone, 2 from
/// the moment a second player joined (two patrols), 5 in the Vault of Glass.
pub const PLAYER_PARTY: usize = 0x48;

/// Say in a player bundle's A image that the fireteam has `n` players; whether that changed it.
pub fn set_player_party(image: &mut [u8], n: u8) -> bool {
    let changed = image.len() == PLAYER_BUNDLE_LEN && image[PLAYER_PARTY] != n && (n > 1 || image[PLAYER_PARTY] > 1);
    if changed {
        image[PLAYER_PARTY] = n;
    }
    changed
}
pub const PLAYER_BUNDLE_LEN: usize = 0x78;

/// The spawn team in a player bundle's image, A or B (`+0x38`; -1 = none). The client raises "may
/// spawn" (B `+9`) only while A's equals B's, the team it gave the player itself (56578
/// `0x409CE5`): 0 in some strikes launched from the Director, -1 in stories. So A follows B.
pub fn bundle_team(image: &[u8]) -> Option<i32> {
    (image.len() == PLAYER_BUNDLE_LEN).then(|| i32::from_le_bytes(image[0x38..0x3C].try_into().unwrap()))
}

/// A client's report (B) of its own player, `+0x0A`: it has no body and its Ghost stands in the world (56578 `0x409C48`; the
/// Ghost is made at `0x413CF1`, where the player may respawn). Never set for a player with a body.
pub fn ghost_waits(image: &[u8]) -> bool {
    image.len() == PLAYER_BUNDLE_LEN && image[0x0A] & 1 != 0
}

/// The mission host's player bundle: `players[0]` is sub 5 of the world group (live, and A
/// Guardian Rises' hand lists).
pub const MISSION_PLAYER_SUB: i16 = 5;
/// A public instance's players group (16 records of kind 12), led by every live public list.
pub const PUBLIC_PLAYERS_GROUP: u32 = 0xEAAF_16E2;

/// The player key a join names: the 8 bytes at `join_request+0x28` (identity `+0x18`), which a
/// player bundle holds byte-reversed at `+0x40` (A Guardian Rises' lists; the live hosts).
pub fn player_key_of_identity(identity: &[u8]) -> Option<[u8; 8]> {
    let mut k: [u8; 8] = identity.get(0x18..0x20)?.try_into().ok()?;
    k.reverse();
    Some(k)
}

/// The client's 8-byte machine id from a join's identity (`join_request+0x10`, identity `+0`),
/// the value the live hosts put in every authority entry they granted it.
pub fn machine_of_identity(identity: &[u8]) -> Option<[u8; 8]> {
    identity.get(0..8)?.try_into().ok()
}

/// ⭐ Write a prop's device command into an object image (`0x808007D9`): count 1 at `+0x20`, the
/// typed value `0x8080279A` at `+0x30`, and its three `(i32 a, i32 b, f32 v)` channels at `+0x40`.
/// The client (`0x5d33a0`) applies a channel only when its `a` rises above the stored counter; a
/// rise in `b` snaps instead of animating; channel 2 is the position (`0x5d2920`). False when the
/// image is too short. F52: the live A Guardian Rises host's tripwires (8 November).
pub fn set_device_command(image: &mut [u8], channels: [(i32, i32, f32); 3]) -> bool {
    if image.len() < DEVICE_COMMAND_END {
        return false;
    }
    put_u32(image, 0x20, 1);
    put_u32(image, 0x30, TAG_DEVICE_COMMAND);
    put_device_payload(image, 0x40, channels);
    true
}

/// The live host's command for a device at rest (F52: every tripwire at its creation).
pub const DEVICE_AT_REST: [(i32, i32, f32); 3] = [(0, 0, 1.0), (0, 0, 0.0), (0, 0, 0.0)];
/// ... and once armed: channel 2 (the position) set to 1, counter 1, animated (`b` 0).
pub const DEVICE_ARMED: [(i32, i32, f32); 3] = [(0, 0, 1.0), (0, 0, 0.0), (1, 0, 1.0)];

/// ⭐ The mission-interactable command (`D1_AH_SCRIPTS_INTERACTABLE`): the typed value
/// `0x80802140` of an object's command list, 20 bytes: `+0` i8 mode (1 = off but for the filter's
/// players, 2 = on but for them, 0 = as it is), `+4` the filter row's reference or none, `+0xC` i32, the arming's
/// stamp, `+0x10` bool. With the none reference 2 is on for everyone and 1 is off: the client's own check
/// (56578 `0x3C572E`) turns the mode round for a player the filter holds, and private captures (build 51539)
/// alternate the two on an object used more than once, the stamp rising by one.
pub const TAG_INTERACTABLE_COMMAND: u32 = 0x8080_2140;
/// An object's timer command (#1343): the clock a timed object (a mine to disarm, a sync plate) shows.
/// Layout from build 56578's descriptor (`schemas.tsv` / `fields.tsv`): `0x808027E9`, 36 bytes, is
/// a bool (active) at +0, the timer struct `0x80800AB3` at +4 and a bool at +0x20; `0x80800AB3`, 28 bytes,
/// is a bool (running), five i32 (min, max, offset, base, start tick) and an f32 (rate). The client shows
/// `offset + (now - start) x rate` clamped to min..max (56578 `0x52D2D0`), the struct the timer row and the
/// player objective carry too. It rides as one typed value in the object's command list (count at +0x20,
/// the value at +0x30, its payload at +0x40; see [`set_device_command`]). Field order and use: this
/// build's own codec, run on the payloads of a private live capture (Xbox 360 build 51539, the type tag
/// supplied by us), reads (0, max, offset, max - offset, start, rate) from them; an earlier reading by hand
/// took each int's presence bit for part of its value. Only behind `D1_AH_SCRIPTS_OBJECT_COUNTDOWN`
/// ([`object_countdown_knob`]).
pub const TAG_COUNTDOWN_COMMAND: u32 = 0x8080_27E9;

/// `D1_AH_SCRIPTS_OBJECT_COUNTDOWN` (only `1` is on, #1343): an object's `countdown` state goes out as
/// its countdown command; off, the state is ignored and the object goes out as before.
pub fn object_countdown_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_OBJECT_COUNTDOWN").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_LOOT_ROWS` (only `1` is on, #806): a script's loot row goes to the client; off, it is refused
/// as before the row was known.
pub fn loot_rows_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_LOOT_ROWS").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_MUSIC_ROWS` (only `1` is on, #2547): an activity's own score goes to the client; off, it is refused as before the
/// row was known.
pub fn music_rows_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_MUSIC_ROWS").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_DEVICE_ROWS` (only `1` is on, #945): a script's device row goes to the client, and what a client reports of its
/// devices is read. Off, neither (the sidecar, which reads the same knob, does not emit device rows either).
pub fn device_rows_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_DEVICE_ROWS").is_ok_and(|v| v.trim() == "1")
}

/// `D1_AH_SCRIPTS_DEVICE_REST` (only `1` is on): an object's device that is first ordered after the object was made is told to
/// stand at rest before its order, so it moves there; off, the client puts it there at once.
fn device_rest_knob() -> bool {
    std::env::var("D1_AH_SCRIPTS_DEVICE_REST").is_ok_and(|v| v.trim() == "1")
}

/// An object timer's fields, in udt 5 stamp ticks (`script_bridge::TICK_HZ`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct ObjectTimer {
    pub active: bool,
    pub running: bool,
    /// The whole length; the minimum is 0.
    pub max: u32,
    /// The time gone by at `start`.
    pub offset: u32,
    pub start: u32,
    /// 1 counts on, -1 back, 0 stands still.
    pub rate: f32,
}

/// Write an object timer's 36-byte `0x808027E9` payload at `at` (see [`TAG_COUNTDOWN_COMMAND`]).
fn put_timer_payload(image: &mut [u8], at: usize, t: ObjectTimer) {
    let offset = t.offset.min(t.max);
    image[at] = u8::from(t.active);
    image[at + 4] = u8::from(t.running);
    put_u32(image, at + 0x0C, t.max);
    put_u32(image, at + 0x10, offset);
    put_u32(image, at + 0x14, t.max - offset);
    put_u32(image, at + 0x18, t.start);
    image[at + 0x1C..at + 0x20].copy_from_slice(&t.rate.to_le_bytes());
}

/// How many world ticks go by between two of the host's stamps. The client counts what an objective's timer shows in world
/// ticks (56578 `0x12d2d0`: `offset + base - value`, by the rate of udt 2), but its clock in our stamps, as with a match's
/// timer (pvp_wire.rs): in stamps alone a countdown showed, and lost, a third of its seconds.
fn world_ticks_per_stamp() -> f64 {
    crate::pvp_wire::world_ticks_per_second() / f64::from(crate::script_bridge::TICK_HZ)
}

/// `countdown {at, duration, remaining, running}` (seconds, `at` a tick of the run's clock) into an objective's image.
fn put_objective_countdown(image: &mut [u8], c: &Value, now: u32) {
    let ticks = |k: &str| (c.get(k).and_then(Value::as_f64).unwrap_or(0.0) * crate::pvp_wire::world_ticks_per_second()).round().max(0.0) as u32;
    let (max, left) = (ticks("duration"), ticks("remaining"));
    let running = c.get("running").and_then(Value::as_bool).unwrap_or(false);
    let start = c.get("at").and_then(Value::as_u64).map_or(now, |t| t as u32);
    let max = max.max(left);
    // The payload's first byte would be the objective's own directive, a number: it is put back.
    let directive = image[OBJECTIVE_DIRECTIVE];
    put_timer_payload(image, OBJECTIVE_TIMER - 4, ObjectTimer { active: false, running, max, offset: max - left, start, rate: world_ticks_per_stamp() as f32 });
    image[OBJECTIVE_DIRECTIVE] = directive;
    image[OBJECTIVE_TIMER_SHOWN] = 1;
}

/// The times in a public area's own row are ticks of the clock of the area's run; each member's connection has a clock of its
/// own, `by` ticks ahead of it. What began before the member came began at its tick 0, a countdown with the time gone by.
pub fn shift_clock(kind: u8, image: &mut [u8], by: i64) {
    let word = |image: &[u8], at| u32_at(image, at).map_or(0, |v| i64::from(v as i32));
    if kind == KIND_SEQUENCE && image.len() > 4 && image[4] != 0xFF {
        let at = (word(image, 0) + by).clamp(0, 0x7FFF_FFFF);
        put_u32(image, 0, at as u32);
    }
    if kind == KIND_PLAYER_OBJECTIVE && image.len() > OBJECTIVE_TIMER_SHOWN && image[OBJECTIVE_TIMER] != 0 {
        let (offset, base, start) = (OBJECTIVE_TIMER + 0xC, OBJECTIVE_TIMER + 0x10, OBJECTIVE_TIMER + 0x14);
        let at = word(image, start) + by;
        let gone = (((-at).max(0) as f64 * world_ticks_per_stamp()).round() as i64).min(word(image, base));
        put_u32(image, start, at.max(0) as u32);
        put_u32(image, offset, (word(image, offset) + gone) as u32);
        put_u32(image, base, (word(image, base) - gone) as u32);
    }
}

/// A public event's objective as it goes to somebody who does not take part in it.
pub fn takes_no_part(image: &mut [u8]) {
    if let Some(players) = image.get_mut(OBJECTIVE_PLAYERS..OBJECTIVE_PLAYERS + 4) {
        players.fill(0);
    }
}

/// An objective as it goes to somebody who takes part in it, with the bit of each player who does (bit n: peer slot n). The HUD counts
/// the bits for a title with a number in it: "Guardians Engaged" before the Court of Oryx said 32 with every bit set.
pub fn takes_part_with(image: &mut [u8], players: u32) {
    if image.len() >= OBJECTIVE_PLAYERS + 4 {
        put_u32(image, OBJECTIVE_PLAYERS, players);
    }
}

/// Write an object's countdown (#1343, [`TAG_COUNTDOWN_COMMAND`]) into its image as its only command:
/// (0, max, 0, max, start, 1.0) running, (0, max, elapsed, left, stop, 0.0) once `stopped` after
/// `elapsed` seconds.
pub fn set_countdown_command(image: &mut [u8], seconds: f64, start: u32, stopped: Option<f64>) {
    if image.len() < 0x64 {
        return;
    }
    let ticks = |s: f64| (s * f64::from(crate::script_bridge::TICK_HZ)).round().max(0.0) as u32;
    let max = ticks(seconds);
    let gone = stopped.map_or(0, |s| ticks(s).min(max));
    let end = 0x70.min(image.len());
    image[0x30..end].fill(0);
    put_u32(image, 0x20, 1);
    put_u32(image, 0x30, TAG_COUNTDOWN_COMMAND);
    let rate = if stopped.is_some() { 0.0 } else { 1.0 };
    put_timer_payload(image, 0x40, ObjectTimer { active: true, running: true, max, offset: gone, start: start + gone, rate });
}

/// Put an object timer (`0x808027E9`) in an image's command list: in the place of the one it holds, else after
/// the commands already in it (the device, an interactable placement). False when the list is full or the image
/// too short.
pub fn push_timer_command(image: &mut [u8], t: ObjectTimer) -> bool {
    let n = (u32_at(image, COMMAND_COUNT).unwrap_or(0) as usize).min(COMMAND_CAPACITY);
    // A row is built on the one the client holds, and that one may carry the object's timer already.
    let held = (0..n).find(|i| u32_at(image, COMMAND_FIRST + i * COMMAND_STRIDE) == Some(TAG_COUNTDOWN_COMMAND));
    let slot = held.unwrap_or(n);
    let at = COMMAND_FIRST + slot * COMMAND_STRIDE;
    if slot >= COMMAND_CAPACITY || image.len() < at + 0x10 + 36 {
        return false;
    }
    put_u32(image, COMMAND_COUNT, n.max(slot + 1) as u32);
    let end = (at + COMMAND_STRIDE).min(image.len());
    image[at..end].fill(0);
    put_u32(image, at, TAG_COUNTDOWN_COMMAND);
    put_timer_payload(image, at + 0x10, t);
    true
}

/// A zone's order (`0x808029FE`, 24 bytes): an icon at +0, the lock's count at +4 and whether it is locked at +8, the resets'
/// count at +0xC, the filter of who fills it at +0x10. The client takes the lock and the reset only when their count goes up
/// (56578 `0x3e5de0`); a locked zone stays empty and says nothing (`0x3e5af4`), a reset one is nobody's. Its report in B is
/// `0x8080244D`: owner, locked, the two counts, how full it is (`0x3e5fd0`).
pub const TAG_ZONE_COMMAND: u32 = 0x8080_29FE;

/// Put a zone's order in an image's command list, as [`push_timer_command`] does a timer's.
fn push_zone_command(image: &mut [u8], zone: &Value) -> bool {
    let n = (u32_at(image, COMMAND_COUNT).unwrap_or(0) as usize).min(COMMAND_CAPACITY);
    let held = (0..n).find(|i| u32_at(image, COMMAND_FIRST + i * COMMAND_STRIDE) == Some(TAG_ZONE_COMMAND));
    let slot = held.unwrap_or(n);
    let at = COMMAND_FIRST + slot * COMMAND_STRIDE;
    if slot >= COMMAND_CAPACITY || image.len() < at + 0x10 + 24 {
        return false;
    }
    let count = |k: &str| zone.get(k).and_then(Value::as_u64).unwrap_or(0) as u32;
    put_u32(image, COMMAND_COUNT, n.max(slot + 1) as u32);
    let end = (at + COMMAND_STRIDE).min(image.len());
    image[at..end].fill(0);
    put_u32(image, at, TAG_ZONE_COMMAND);
    put_u32(image, at + 0x10, count("icon"));
    put_u32(image, at + 0x14, count("lockStamp"));
    image[at + 0x18] = u8::from(zone.get("locked").and_then(Value::as_bool).unwrap_or(false));
    put_u32(image, at + 0x1C, count("resetStamp"));
    put_ref(image, at + 0x20, None);
    true
}

/// A zone's object in a match: there, open to whoever comes, and new at `resets`; `letter` is its place among the map's, which the
/// HUD shows as A, B or C (56578 `0x3dbe6d`).
pub(crate) fn zone_object(letter: u32, resets: u32) -> Vec<u8> {
    let mut image = object_default();
    push_zone_command(&mut image, &serde_json::json!({"icon": letter, "locked": false, "lockStamp": 1, "resetStamp": resets}));
    image
}

/// The one zone of a Relic, at the Relic's place: open, and another one each `turn`.
pub(crate) fn relic_zone(turn: u32, place: u32, is: Turn) -> Vec<u8> {
    let mut image = is.object(turn, place);
    push_zone_command(&mut image, &serde_json::json!({"icon": 0, "locked": false, "lockStamp": 1, "resetStamp": 1}));
    image
}

/// An object's side (`0x808014E4`, 8 bytes): `+0` the id of its team, `+4` the order's count, which has to rise (56578 `0x1da250`).
pub const TAG_SIDE_COMMAND: u32 = 0x8080_14E4;

/// Give the object of `image` to the team `id`, after the commands already in it. False when the list is full.
pub fn push_side_command(image: &mut [u8], id: i8, stamp: u32) -> bool {
    push_command(image, TAG_SIDE_COMMAND, 8).map(|at| {
        image[at] = id as u8;
        put_u32(image, at + 4, stamp);
    }).is_some()
}

/// Who may use an object ([`TAG_INTERACTABLE_COMMAND`]).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Users {
    Nobody,
    Everybody,
    /// The players of this filter row, and nobody else.
    These(MappedRef),
}

/// Say who may use the object of `image` (its hold of a button).
pub fn push_users_command(image: &mut [u8], users: Users, stamp: u32) -> bool {
    push_command(image, TAG_INTERACTABLE_COMMAND, 20).map(|at| {
        image[at] = if users == Users::Everybody { 2 } else { 1 };
        put_ref(image, at + 4, if let Users::These(filter) = users { Some(filter) } else { None });
        put_u32(image, at + 0xC, stamp);
    }).is_some()
}

/// Show an object's marker with this number, its kind as the content has it ([`TAG_MARKER_COMMAND`]). A Spark's says 0 while it is on
/// its way and 1 once it can be taken: the HUD shows the time it has left by it (56578 `0x3dc7de`).
pub fn push_marker_number(image: &mut [u8], number: i32) -> bool {
    push_command(image, TAG_MARKER_COMMAND, 32).map(|at| put_marker_command(image, at - 0x10, true, -1, NONE_HASH, number)).is_some()
}

/// An object's clock ([`TAG_COUNTDOWN_COMMAND`]) that fills in `seconds`, `gone` of them by the stamp `now`. In world ticks, as a match's
/// own clock: by the host's stamps alone a second of it takes three.
pub fn push_wait_command(image: &mut [u8], seconds: f64, gone: f64, now: u32) -> bool {
    let ticks = |s: f64| (s * crate::pvp_wire::world_ticks_per_second()).round().max(0.0) as u32;
    push_timer_command(image, ObjectTimer {
        active: true, running: true, max: ticks(seconds), offset: ticks(gone), start: now, rate: world_ticks_per_stamp() as f32,
    })
}

/// Where the payload of one more command goes in an image's list: `len` bytes, cleared, behind its tag.
fn push_command(image: &mut [u8], tag: u32, len: usize) -> Option<usize> {
    let n = u32_at(image, COMMAND_COUNT)? as usize;
    let at = COMMAND_FIRST + n * COMMAND_STRIDE;
    if n >= COMMAND_CAPACITY || image.len() < at + 0x10 + len {
        return None;
    }
    let end = (at + COMMAND_STRIDE).min(image.len());
    image[at..end].fill(0);
    put_u32(image, COMMAND_COUNT, n as u32 + 1);
    put_u32(image, at, tag);
    Some(at + 0x10)
}

/// An object filter's image that holds the players of these bundle rows ([`TAG_PREDICATE_PLAYER`]), as many as fit.
pub fn players_filter(players: &[MappedRef]) -> Vec<u8> {
    let mut image = vec![0u8; 400];
    put_u32(&mut image, 0, players.len().min(FILTER_CAPACITY) as u32);
    for (i, p) in players.iter().take(FILTER_CAPACITY).enumerate() {
        let at = FILTER_FIRST + FILTER_STRIDE * i;
        put_u32(&mut image, at, TAG_PREDICATE_PLAYER);
        put_ref(&mut image, at + 0x14, Some(*p));
    }
    image
}

/// The HUD's own row, kind 8, one beside the lifetime. Its A (`0x808023BA`, 128 bytes) is `+0` a bool nothing was found to read, `+4` a count of up to eight
/// `{u32 name hash, f32}`, `+0x48` a count of up to four `{u32 name hash, row}` and `+0x7C` a name hash. What a Crucible mode plays
/// for is drawn from the objects named here, by the mode's option `pvp_objective_hud` (56578 `0x3db790`): for `control` its zones in
/// their order, whatever their names.
pub const KIND_HUD: u8 = 8;
pub const TAG_HUD: u32 = 0x8080_23BA;
const HUD_VALUES: usize = 8;
const HUD_ROWS: usize = 4;

/// The HUD's row with these values and rows; what does not fit is left out.
pub fn hud_image(values: &[(u32, f32)], rows: &[(u32, Option<MappedRef>)]) -> Vec<u8> {
    let mut image = vec![0u8; 128];
    put_u32(&mut image, 4, values.len().min(HUD_VALUES) as u32);
    for (i, (name, v)) in values.iter().take(HUD_VALUES).enumerate() {
        put_u32(&mut image, 8 + 8 * i, *name);
        image[12 + 8 * i..16 + 8 * i].copy_from_slice(&v.to_le_bytes());
    }
    put_u32(&mut image, 0x48, rows.len().min(HUD_ROWS) as u32);
    for (i, (name, row)) in rows.iter().take(HUD_ROWS).enumerate() {
        put_u32(&mut image, 0x4C + 12 * i, *name);
        put_ref(&mut image, 0x50 + 12 * i, *row);
    }
    put_u32(&mut image, 0x7C, NONE_HASH);
    image
}

/// Where an object is that a match puts out once in each of its turns.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Turn {
    ToCome,
    There,
    Gone,
}

impl Turn {
    /// Its row's number, which has to rise with every change. The client makes an object only when the number is higher than the last one
    /// it made or was told is not there (56578 `0x123a82`, `0x123cfc`): "there" after "not there" with the same number is nothing. And it
    /// takes one away only for a higher number (`0x123991`). Out of the turn alone, so that every client has the same.
    pub fn number(self, turn: u32) -> u32 {
        match self {
            Turn::ToCome => (2 * turn).saturating_sub(1),
            Turn::There => 2 * turn,
            Turn::Gone => 2 * turn + 1,
        }
    }

    /// The object at its `place`, there or not.
    pub fn object(self, turn: u32, place: u32) -> Vec<u8> {
        object_at(self.number(turn), place, self == Turn::There)
    }
}

/// The zone that decides a round: another one each time it `opens`, and gone in the next. A row put back to its start says nothing, and
/// the client keeps what it has: the zone stood open all through the next round.
pub(crate) fn tiebreaker_zone(opens: u32, is: Turn) -> Vec<u8> {
    let mut image = zone_object(0, opens);
    put_u32(&mut image, 0, is.number(opens));
    image[8] = u8::from(is == Turn::There);
    image
}

/// A zone's report in its object's B, laid out as a carried object's ([`carried_by`]).
const TAG_ZONE_STATE: u32 = 0x8080_244D;

/// Whose zone an object says it is (the id of the team it was filled by; below 0: nobody's) and how full it is, 0 to 1.
pub fn zone_state(image: &[u8]) -> Option<(i8, f32)> {
    let n = (u32_at(image, COMMAND_COUNT)? as usize).min(3);
    (0..n).map(|i| COMMAND_FIRST + COMMAND_STRIDE * i).find_map(|at| {
        let p = image.get(at + 0x10..at + 0x20)?;
        (u32_at(image, at) == Some(TAG_ZONE_STATE)).then(|| (p[0] as i8, f32::from_le_bytes(p[0xC..0x10].try_into().unwrap())))
    })
}

/// Something a match puts out: the `incarnation`th one of its row, at the `place`th of the content's places (below 0: the console
/// that simulates the match picks a free one by the row's own weights, 56578 `0x124a30`), there or taken away. `usable` says whether
/// anybody can use it (`0x3c67b0`; `None`: as the content has it), `timer` is the clock on its marker (`0x3cb930`, `0x3cba70`).
pub(crate) fn match_object(incarnation: u32, place: i32, present: bool, usable: Option<bool>, timer: Option<ObjectTimer>) -> Vec<u8> {
    let mut image = object_at(incarnation, place as u32, present);
    if let Some(on) = usable {
        put_u32(&mut image, COMMAND_COUNT, 1);
        put_u32(&mut image, COMMAND_FIRST, TAG_INTERACTABLE_COMMAND);
        image[COMMAND_FIRST + 0x10] = if on { 2 } else { 1 };
        put_ref(&mut image, COMMAND_FIRST + 0x14, None);
        put_u32(&mut image, COMMAND_FIRST + 0x1C, incarnation);
    }
    if let Some(t) = timer.filter(|t| push_timer_command(&mut image, *t)) {
        // The payload's last byte: the marker shows it.
        let n = u32_at(&image, COMMAND_COUNT).unwrap_or(1) as usize;
        image[COMMAND_FIRST + COMMAND_STRIDE * (n - 1) + 0x10 + 0x20] = u8::from(t.active);
    }
    image
}

/// An object filter that holds these objects ([`FILTER_CAPACITY`] at most), or nothing.
pub(crate) fn objects_filter(objects: &[RowKey]) -> Result<Vec<u8>, String> {
    let list: Vec<Value> = (0..objects.len()).map(|i| serde_json::json!({"kind": "slotObject", "item": i})).collect();
    predicates_image(&serde_json::json!({ "predicates": list }), &|v| objects.get(v.as_u64()? as usize).map(mapped))
}

/// An effect on whatever `filter` holds.
pub(crate) fn hop_on_filter(filter: &RowKey, trigger: u32) -> Vec<u8> {
    hop_on_image(&serde_json::json!({"filter": 0, "trigger": trigger}), &|_| Some(mapped(filter)))
}

fn mapped(key: &RowKey) -> MappedRef {
    MappedRef { group: key.group, kind: key.kind, index: key.index }
}

/// Whether an object stands, from its B (`0x80800387`): `+0` the incarnation it speaks of, `+4` it is there (`0x123db0`).
pub fn object_stands(image: &[u8]) -> Option<(u32, bool)> {
    Some((u32_at(image, 0)?, image.get(4)? & 1 == 1))
}

/// What a row's device (an object's, or a content device row) was last told, and the two counters the client compares: it takes
/// a position only when `a` is above the one it holds, and is there at once when `b` rises (`0x5d33a0`; a device row `0x4040f0`,
/// whose third field says "at once" itself). A script runner counts from one again when it puts an object back after a wipe, so
/// the counters sent are the row's own and only ever go up. The client counts on by itself too: a door that opens for who comes
/// near (`0x5d2e20`), a switch somebody used (`0x5d44b0`), every other device of the group one is in (`0x5d1960`). So an order
/// also goes above what the client last reported.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
struct DeviceWire {
    incarnation: u32,
    revision: i32,
    position: f32,
    a: i32,
    b: i32,
    /// The highest `a` a client reported.
    held: i32,
    /// The client took this order, or it was said again: it is not said a third time.
    settled: bool,
    /// The stamp tick its object was made at, and the one until which it is told to stand at rest.
    made: u32,
    rest_until: u32,
}

/// An order this many ticks after its object was made is what it is made with.
const MADE_WITH: u32 = 2;
/// How long a device is told to stand at rest before its first order: the frames of two ticks.
pub const REST_TICKS: u32 = 2;

impl DeviceWire {
    /// The counters for what the scripts say now; the same as before when they say nothing new.
    fn told(self, incarnation: u32, revision: i32, position: f32, snap: bool) -> Self {
        if (self.incarnation, self.revision, self.position) == (incarnation, revision, position) && self.a > 0 {
            return self;
        }
        let a = revision.max(self.a + 1).max(self.held + 1);
        Self { incarnation, revision, position, a, b: self.b + i32::from(snap), settled: false, ..self }
    }

    fn channel(self) -> (i32, i32, f32) {
        (self.a, self.b, self.position)
    }
}

/// What a client says of a device: where it is, and the counter of the last order it took.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct DeviceSense {
    pub position: f32,
    pub counter: i32,
    /// `position` is where it is to go (an object's), not where it is on its way (a device row's).
    pub target: bool,
}

/// An object's device in its B, its components beside the carry state: `0x80802A74`, the command's own layout. The client adds
/// it only to an object that has a device command in A (56578 `0x5d3570`).
pub const TAG_DEVICE_STATE: u32 = 0x8080_2A74;

/// The device in a report: a device row's B (`0x80803167`: position and counter of the three channels, `0x403df0`), or the
/// component in an object's.
pub fn device_sense(kind: u8, image: &[u8]) -> Option<DeviceSense> {
    let float = |at: usize| u32_at(image, at).map(f32::from_bits);
    if kind == KIND_DEVICE {
        return Some(DeviceSense { position: float(0)?, counter: u32_at(image, 4)? as i32, target: false });
    }
    let n = if kind == KIND_OBJECT { (u32_at(image, COMMAND_COUNT)? as usize).min(COMMAND_CAPACITY) } else { 0 };
    let at = (0..n).map(|i| COMMAND_FIRST + COMMAND_STRIDE * i).find(|at| u32_at(image, *at) == Some(TAG_DEVICE_STATE))? + 0x10;
    Some(DeviceSense { position: float(at + 32)?, counter: u32_at(image, at + 24)? as i32, target: true })
}

/// Whether an object image's list has a device command.
fn has_device_command(image: &[u8]) -> bool {
    let n = (u32_at(image, COMMAND_COUNT).unwrap_or(0) as usize).min(COMMAND_CAPACITY);
    (0..n).any(|i| u32_at(image, COMMAND_FIRST + i * COMMAND_STRIDE) == Some(TAG_DEVICE_COMMAND))
}

/// Gives an object image that has no device command one at rest, after the commands in it. False when the list is full.
pub fn rest_device(image: &mut [u8]) -> bool {
    if has_device_command(image) {
        return true;
    }
    let n = u32_at(image, COMMAND_COUNT).unwrap_or(0) as usize;
    let at = COMMAND_FIRST + n * COMMAND_STRIDE;
    if n >= COMMAND_CAPACITY || image.len() < at + 0x10 + 36 {
        return false;
    }
    put_u32(image, COMMAND_COUNT, n as u32 + 1);
    put_u32(image, at, TAG_DEVICE_COMMAND);
    put_device_payload(image, at + 0x10, DEVICE_AT_REST);
    true
}

/// Rewrites every device command of an object image's list with `f` over its position channel `(a, b, position)`.
fn map_device_commands(image: &mut [u8], mut f: impl FnMut((i32, i32, f32)) -> (i32, i32, f32)) {
    let n = (u32_at(image, COMMAND_COUNT).unwrap_or(0) as usize).min(COMMAND_CAPACITY);
    for slot in 0..n {
        let at = COMMAND_FIRST + slot * COMMAND_STRIDE;
        if u32_at(image, at) != Some(TAG_DEVICE_COMMAND) || image.len() < at + 0x10 + 36 {
            continue;
        }
        let pos = at + 0x10 + 24;
        let word = |o: usize| u32_at(image, o).unwrap_or(0);
        let (a, b, v) = f((word(pos) as i32, word(pos + 4) as i32, f32::from_bits(word(pos + 8))));
        put_u32(image, pos, a as u32);
        put_u32(image, pos + 4, b as u32);
        put_u32(image, pos + 8, v.to_bits());
    }
}

/// Takes the timers off an object image's list: what the row's last object showed is not the new one's.
fn drop_timer_commands(image: &mut [u8]) {
    let n = (u32_at(image, COMMAND_COUNT).unwrap_or(0) as usize).min(COMMAND_CAPACITY);
    if image.len() < COMMAND_FIRST + COMMAND_CAPACITY * COMMAND_STRIDE {
        return;
    }
    let kept: Vec<Vec<u8>> = (0..n)
        .map(|i| image[COMMAND_FIRST + i * COMMAND_STRIDE..COMMAND_FIRST + (i + 1) * COMMAND_STRIDE].to_vec())
        .filter(|c| c[0..4] != TAG_COUNTDOWN_COMMAND.to_le_bytes())
        .collect();
    image[COMMAND_FIRST..COMMAND_FIRST + COMMAND_CAPACITY * COMMAND_STRIDE].fill(0);
    for (i, c) in kept.iter().enumerate() {
        image[COMMAND_FIRST + i * COMMAND_STRIDE..COMMAND_FIRST + (i + 1) * COMMAND_STRIDE].copy_from_slice(c);
    }
    put_u32(image, COMMAND_COUNT, kept.len() as u32);
}

/// An object's timer as the client is to hold it, from the script runner's `objectTimer` state
/// (`{active, running?: {seconds, rate, startedAt}}`, `seconds` the time left at `startedAt`). The state
/// does not carry the timer's whole length, so that is the most time left seen since it was activated
/// (`prev`): a script activates a timer at its full length. A script that gives its timer more time says the whole itself
/// (`total`, in seconds), so the bar goes on from where it was. A stopped timer keeps what it showed.
fn object_timer(state: &Value, prev: Option<ObjectTimer>, stamp: u32) -> ObjectTimer {
    let idle = ObjectTimer { active: false, running: false, max: 0, offset: 0, start: 0, rate: 0.0 };
    if !state.get("active").and_then(Value::as_bool).unwrap_or(false) {
        return idle;
    }
    let prev = prev.filter(|p| p.active);
    let total = state.get("total").and_then(Value::as_f64).map(|s| (s * f64::from(crate::script_bridge::TICK_HZ)).round().max(0.0) as u32);
    if let Some(r) = state.get("running").filter(|r| !r.is_null()) {
        let left = (r.get("seconds").and_then(Value::as_f64).unwrap_or(0.0) * f64::from(crate::script_bridge::TICK_HZ)).round().max(0.0) as u32;
        let max = total.unwrap_or_else(|| prev.map_or(0, |p| p.max)).max(left);
        let start = r.get("startedAt").and_then(Value::as_u64).map_or(stamp, |t| t as u32);
        let rate = r.get("rate").and_then(Value::as_f64).unwrap_or(1.0) as f32;
        return ObjectTimer { active: true, running: true, max, offset: max - left, start, rate };
    }
    match prev {
        Some(p) if p.running => {
            let shown = f64::from(p.offset) + f64::from(stamp.saturating_sub(p.start)) * f64::from(p.rate);
            ObjectTimer { running: false, offset: shown.clamp(0.0, f64::from(p.max)) as u32, start: stamp, rate: 0.0, ..p }
        }
        Some(p) => p,
        None => ObjectTimer { active: true, max: total.unwrap_or(0), ..idle },
    }
}

/// A predicate of an object filter: the players holding an activity flag. 8 bytes: `+0` i8 value,
/// `+4` the flag's raw u32 name hash.
pub const TAG_FLAG_PREDICATE: u32 = 0x8080_0952;
/// An object image's command list (`0x80804117`): the count at `+0x20`, then up to three typed
/// values of 0x40 bytes from `+0x30` (tag at `+0`, payload at `+0x10`).
const COMMAND_COUNT: usize = 0x20;
const COMMAND_FIRST: usize = 0x30;
const COMMAND_STRIDE: usize = 0x40;
const COMMAND_CAPACITY: usize = 3;
/// An object filter image's predicate list (`0x808042E0`): the count at `+0`, then up to eight
/// typed values of 0x30 bytes from `+0x10` (tag at `+0`, payload at `+0x10`).
const FILTER_FIRST: usize = 0x10;
const FILTER_STRIDE: usize = 0x30;
pub const FILTER_CAPACITY: usize = 8;
/// A player bundle image's activity-flag list (`0x8080419A`, in the player struct at `+0x40`): the
/// count at `+0x4C`, then up to eight raw u32 flag hashes from `+0x50`.
pub const PLAYER_FLAG_COUNT: usize = 0x4C;
pub const PLAYER_FLAGS: usize = 0x50;
pub const PLAYER_FLAG_CAPACITY: usize = 8;

/// A device command's three channels as the 36-byte `0x8080279A` payload at `at`.
fn put_device_payload(image: &mut [u8], at: usize, channels: [(i32, i32, f32); 3]) {
    for (c, (a, b, v)) in channels.into_iter().enumerate() {
        let at = at + 0xC * c;
        put_u32(image, at, a as u32);
        put_u32(image, at + 4, b as u32);
        image[at + 8..at + 12].copy_from_slice(&v.to_le_bytes());
    }
}

/// An object's command list from the scripts' `commands`: up to three commands of 0x40 bytes from +0x30, the count at
/// +0x20, each a device (0x8080279A, three (i32, i32, f32) channels at +0x10) or what makes the object one a player can carry
/// (0x8080063A, empty), or its marker ([`TAG_MARKER_COMMAND`]). The layout: this build's own codec; the order: the reference
/// notes. False when the image is too short.
pub fn set_object_commands(image: &mut [u8], cmds: &[Value]) -> bool {
    let n = cmds.len().min(COMMAND_CAPACITY);
    if image.len() < COMMAND_FIRST + COMMAND_CAPACITY * COMMAND_STRIDE {
        return false;
    }
    image[COMMAND_FIRST..COMMAND_FIRST + COMMAND_CAPACITY * COMMAND_STRIDE].fill(0);
    put_u32(image, COMMAND_COUNT, n as u32);
    for (i, c) in cmds.iter().take(n).enumerate() {
        let at = COMMAND_FIRST + i * COMMAND_STRIDE;
        if let Some(d) = c.get("device") {
            let mut ch = DEVICE_AT_REST;
            for (k, v) in d.get("channels").and_then(Value::as_array).into_iter().flatten().take(3).enumerate() {
                let int = |i: usize| v.get(i).and_then(Value::as_i64).unwrap_or(0) as i32;
                ch[k] = (int(0), int(1), v.get(2).and_then(Value::as_f64).unwrap_or(0.0) as f32);
            }
            put_u32(image, at, TAG_DEVICE_COMMAND);
            put_device_payload(image, at + 0x10, ch);
        } else if let Some(m) = c.get("marker") {
            let shown = m.get("shown").and_then(Value::as_bool).unwrap_or(false);
            put_marker_command(image, at, shown, -1, NONE_HASH, m.get("which").and_then(Value::as_i64).unwrap_or(-1) as i32);
        } else {
            put_u32(image, at, if c.get("carry").is_some() { TAG_CARRY_COMMAND } else { u32::MAX });
        }
    }
    true
}

/// ⭐ Make an object image (`0x808007D9`) an interactable placement: two commands. Slot 0 is the
/// mission-interactable command (`mode`, the filter's reference or none, the arming's `stamp`, `+0x10` false),
/// slot 1 the device command `device`. The image's other fields stay. False when it is too short.
pub fn set_interactable_commands(image: &mut [u8], mode: i8, filter: Option<MappedRef>, stamp: u32, device: [(i32, i32, f32); 3]) -> bool {
    let second = COMMAND_FIRST + COMMAND_STRIDE;
    if image.len() < second + 0x10 + 36 {
        return false;
    }
    put_u32(image, COMMAND_COUNT, 2);
    for b in &mut image[COMMAND_FIRST..second + COMMAND_STRIDE] {
        *b = 0;
    }
    put_u32(image, COMMAND_FIRST, TAG_INTERACTABLE_COMMAND);
    image[COMMAND_FIRST + 0x10] = mode as u8;
    put_ref(image, COMMAND_FIRST + 0x14, filter);
    put_u32(image, COMMAND_FIRST + 0x1C, stamp);
    put_u32(image, second, TAG_DEVICE_COMMAND);
    put_device_payload(image, second + 0x10, device);
    true
}

/// Beside an interactable placement's two commands ([`set_interactable_commands`]) a third: its marker, shown to everybody or to
/// nobody, of the kind `kind`, with a faction's emblem and a number ([`TAG_MARKER_COMMAND`]; -1, the empty name and -1: as they
/// were). False when the image is too short.
pub fn set_marker(image: &mut [u8], shown: bool, kind: i8, faction: u32, number: i32) -> bool {
    let at = COMMAND_FIRST + 2 * COMMAND_STRIDE;
    if image.len() < at + COMMAND_STRIDE {
        return false;
    }
    put_u32(image, COMMAND_COUNT, 3);
    image[at..at + COMMAND_STRIDE].fill(0);
    put_marker_command(image, at, shown, kind, faction, number);
    true
}

fn put_marker_command(image: &mut [u8], at: usize, shown: bool, kind: i8, faction: u32, number: i32) {
    put_u32(image, at, TAG_MARKER_COMMAND);
    image[at + 0x10] = u8::from(shown);
    put_ref(image, at + 0x14, None);
    image[at + 0x1C] = kind as u8;
    put_u32(image, at + 0x20, faction);
    put_u32(image, at + 0x24, number as u32);
}

/// ⭐ An object filter image (`0x80800750`, 400 bytes) of "players holding one of these activity
/// flags" predicates: the count at `+0`, and for each `0x80800952` at `+0x10 + 0x30 i`, value 0 at
/// `+0x20 + 0x30 i` and the raw flag hash after it. `None` past the list's capacity.
pub fn filter_image(flags: &[u32]) -> Option<Vec<u8>> {
    if flags.len() > FILTER_CAPACITY {
        return None;
    }
    let mut image = vec![0u8; 400];
    put_u32(&mut image, 0, flags.len() as u32);
    for (i, hash) in flags.iter().enumerate() {
        let at = FILTER_FIRST + FILTER_STRIDE * i;
        put_u32(&mut image, at, TAG_FLAG_PREDICATE);
        put_u32(&mut image, at + 0x14, *hash);
    }
    Some(image)
}

/// The key of the player a player bundle image names (`+0x40`).
pub fn player_bundle_key(image: &[u8]) -> Option<[u8; 8]> {
    image.get(0x40..0x48)?.try_into().ok()
}

/// ⭐ Put the activity flags a player holds into a player bundle image (`0x808022A5`): the count at
/// `+0x4C`, the hashes from `+0x50`, the rest of the list's eight slots cleared. Flags past the
/// capacity are dropped; the number written is returned (`None` for a short image).
pub fn set_player_flags(image: &mut [u8], flags: &[u32]) -> Option<usize> {
    if image.len() < PLAYER_FLAGS + 4 * PLAYER_FLAG_CAPACITY {
        return None;
    }
    let n = flags.len().min(PLAYER_FLAG_CAPACITY);
    put_u32(image, PLAYER_FLAG_COUNT, n as u32);
    for i in 0..PLAYER_FLAG_CAPACITY {
        put_u32(image, PLAYER_FLAGS + 4 * i, flags.get(i).copied().filter(|_| i < n).unwrap_or(0));
    }
    Some(n)
}

/// A player bundle's A image naming `key`. `mission` is the mission host's form, as A Guardian
/// Rises' working lists serve it (`+8`, `+9` = 1; `+0x72`, `+0x74` = 0); otherwise the public
/// instance's live default (`+8`, `+9` = 0; `+0x72` = 0xBC00; `+0x74` = -1). Both: `+0` = -1,
/// `+4` = the empty-name hash, `+0x38` = -1 (the spawn team), `+0x40` = the key.
pub fn player_bundle_image(key: [u8; 8], mission: bool) -> Vec<u8> {
    let mut v = vec![0u8; PLAYER_BUNDLE_LEN];
    v[0..4].copy_from_slice(&(-1i32).to_le_bytes());
    v[4..8].copy_from_slice(&NONE_HASH.to_le_bytes());
    v[0x38..0x3C].copy_from_slice(&(-1i32).to_le_bytes());
    v[0x40..0x48].copy_from_slice(&key);
    if mission {
        v[8] = 1;
        v[9] = 1;
    } else {
        v[0x72..0x74].copy_from_slice(&0xBC00u16.to_le_bytes());
        v[0x74..0x78].copy_from_slice(&(-1i32).to_le_bytes());
    }
    v
}

/// One row kind's A value as build 56578's own descriptor lays it out (`ps4/fixtures/56578/rtti/`
/// `schemas.tsv` and `fields.tsv`, #308): the tag, the struct size, and the top-level fields as
/// `(offset, codec kind)` (2 bool, 3 i8, 5 i32, 7 u8, 9 raw u32, 11 f32, 1 struct, 257 optional
/// struct). A test checks every entry against the committed fixture, so a layout here is the
/// executable's, not ours. What each field means is in the encoders (and the module table).
/// `(script kind, row type id, A tag, struct size, [(offset, codec kind)])`.
pub type RowLayout = (&'static str, u8, u32, usize, &'static [(usize, u32)]);

pub const ROW_LAYOUTS: &[RowLayout] = &[
    // +0 i32 start, +4 u8 step, +8 a counted list (0x80805cf5), +0x18 a name ref (0x808004b1).
    ("sequence", KIND_SEQUENCE, TAG_SEQUENCE, 32, &[(0, 5), (4, 7), (8, 1), (24, 1)]),
    // +0 i32 (31 bits) generation, ..., +0xB0 the optional command script (0x80800512).
    ("actor", KIND_ACTOR, TAG_ACTOR, 2312, &[(0, 261), (4, 3), (5, 3), (6, 2), (8, 257), (44, 257), (176, 257), (2240, 257)]),
    // +0 the optional performance (0x80800538: cue u32, override u32, generation i32), +0xC cues.
    ("machine", KIND_MACHINE, TAG_MACHINE, 48, &[(0, 257), (12, 257)]),
    // +0 i32 (31 bits): the task's counter (56578 descriptor; the type 36 pairing: KIND_OBJECTIVE_TASK, #1341).
    ("objectiveTask", KIND_OBJECTIVE_TASK, TAG_OBJECTIVE_TASK, 4, &[(0, 261)]),
    // +0 the counted list (0x80805cf5) a sequence has at +8.
    ("music", KIND_MUSIC, TAG_MUSIC, 16, &[(0, 1)]),
    // +0 bool enabled, +4 a name ref, +12 i32 epoch.
    ("loot", KIND_LOOT, TAG_LOOT, 16, &[(0, 2), (4, 1), (12, 5)]),
    // Three channels of 8 bytes: f32 value, a 16-bit counter (bias 32768), bool snap.
    ("device", KIND_DEVICE, TAG_DEVICE_ROW, 24, &[(0, 11), (4, 4), (6, 2), (8, 11), (12, 4), (14, 2), (16, 11), (20, 4), (22, 2)]),
    // +0 the volume (a name ref), +8 the state.
    ("triggerGroup", KIND_TRIGGER_GROUP, TAG_TRIGGER_GROUP, 12, &[(0, 1), (8, 3)]),
    // +0 a timer struct (0x80800ab3: bool, five i32, f32), +0x1C bool, +0x20 i32.
    ("timer", KIND_TIMER, TAG_TIMER, 36, &[(0, 1), (28, 2), (32, 5)]),
    // +0 bool, +1 bool, +2 i8 (2 bits), +4 the same timer struct.
    ("hardWipeGlobals", KIND_HARD_WIPE, TAG_HARD_WIPE, 32, &[(0, 2), (1, 2), (2, 3), (4, 1)]),
    // +0 a predicate list (0x808042e0: a 4-bit count, up to 8 typed predicates).
    ("objectFilter", KIND_OBJECT_FILTER, TAG_OBJECT_FILTER, 400, &[(0, 1)]),
];

/// The events the scripts ask of a named member, with the row knobs: up to four, each a name and a number, and at `+0x28` a bit
/// each for what they begin with. When its unit plays that event (56578 0x1bf820 looks the name up) the client sets the bit in
/// its report; a higher number than the one it holds starts it again from the row's bit (0x1be690).
const ACTOR_EVENTS: usize = 0x08;
const ACTOR_MAX_EVENTS: usize = 4;
/// What the scripts set of a member's behaviour (`activate_temperament`, `set_blind`), with the row knobs. The client takes
/// all of it when the number at `+0x2C` is another than the one it holds (56578 0x1be310, from 0x1be780; a unit made again
/// holds 0): `+0x30` the awareness flags and `+0x31` which of them are the script's (1 blind, 2 deaf, 8 and 0x10 together),
/// `+0x34` how many temperaments and from `+0x38` their names; `+0x5C` how many channels and from `+0x60` each one's name and
/// four values, which the live host sent all alike (`set_channel_scalar`).
const ACTOR_BEHAVIOUR: usize = 0x2C;
const ACTOR_TEMPERAMENTS: usize = 6;
const ACTOR_CHANNELS: usize = 0x5C;
const ACTOR_MAX_CHANNELS: usize = 4;
/// The command script's place in the actor image, and its atoms (d1-member-states.py; breach note).
const ACTOR_SCRIPT: usize = 0xB0;
const ACTOR_ATOMS: usize = 0xC0;
const ACTOR_ATOM_SIZE: usize = 0x40;
const ACTOR_MAX_ATOMS: usize = 32;
/// The squads an actor lets go (a cloud, a gate, a ship), behind its command script: how many at `+0x8C0`, up to eight
/// references from `+0x8C4`, and the drop's number at `+0x904` (56578 `0x808005DA`; the live host counted it from 1 for
/// every new incarnation and set count and number back to 0 when the actor went).
const ACTOR_DROP: usize = 0x8C0;
const ACTOR_DROP_SQUADS: usize = 8;
const ACTOR_DROP_ID: usize = 0x904;
/// Which of the three lists of a member's characters the client takes (56578 `0x105bf0`, `0x1798b3`): 0 the normal one, 1 the hard
/// one (Crota's End: the cursed Thrall, the sword Knights and the Ogres are majors in it), 2 a third, nearly always as the second.
const SQUAD_VERSION: usize = 0x40;
/// How a squad comes into the world, for the squad row's `+0x75` and a named member's `+5` (56578 `0x102c10`, `0x104380`):
/// 0 placed, 2 respawned or let go by its carrier, 3 a carrier has it and the client makes no body of it by itself.
const SPAWN_MODE: &str = "spawnMode";
fn spawn_mode(state: &Value) -> u8 {
    state.get(SPAWN_MODE).and_then(Value::as_u64).filter(|m| *m <= 4).unwrap_or(0) as u8
}
/// BullShcript's command kind 1, `scripted_sequence(name)`, is the 56578 atom kind 1.
const ATOM_SCRIPTED_SEQUENCE: u64 = 1;

/// How an activity ends: the live captures end the two kinds differently
/// (notes/ps4-56578-wire-catalog-2026-11-05.md, "Who reads the value").
#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub enum EndKind {
    /// A playable activity: results 6, then 7 about 30 s later (36 of the 39 that reached 7; the
    /// scripts' `end_game(30)` is the delay). 7 opens the post-game screens and freezes the
    /// scoreboard.
    #[default]
    Gameplay,
    /// A cinematic-only activity (The Speaker, the reveal): 6 and 8 in one tick, no 7. 8 is the
    /// client's own end-of-activity transition (back to orbit, or the rematch decision).
    Cinematic,
}

/// ⭐ BullShcript's lifetime state (`native_support.ts`: pregame 0, countdown 1, active 2, the
/// cinematic hold 3, results 5, ended 6) as the 56578 decoded value (the first byte of the
/// `0x808008A3` image; the oracle adds the wire's bias of one). Live order 0 → 1 → 3, with 4 around
/// each cinematic:
///
/// | runtime | 56578 | evidence |
/// |---|---|---|
/// | pregame 0 | 1 | about 20 s after 0 in every live activity |
/// | countdown 1 | 2 | never served in PvE (BullShcript's +1 only) |
/// | active 2 | 3 | the spawn gate accepts 3 |
/// | cinematic hold 3 | 4 | before each scripted cinematic |
/// | results 5 | 6 | the completion tick |
/// | ended 6 | **7** (gameplay) / **8** (cinematic-only) | see [`EndKind`] |
///
/// Runtime 4 has no name in BullShcript and no mapping here; 56578's 5 and 9 are never served in
/// PvE (the client treats 9 like 7).
pub fn lifetime_wire_state(runtime: i64, end: EndKind) -> Option<i8> {
    Some(match (runtime, end) {
        (0, _) => 1,
        (1, _) => 2,
        (2, _) => 3,
        (3, _) => 4,
        (5, _) => 6,
        (6, EndKind::Gameplay) => 7,
        (6, EndKind::Cinematic) => 8,
        _ => return None,
    })
}

/// The running mission phase the lifetime may carry: `{phase index, FNV-1 of its name, bubble}`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct MissionPhase {
    pub index: i32,
    pub name_hash: u32,
    pub bubble: i32,
}

/// The lifetime value image: the oracle's audited image (state, tail) plus, when given, the
/// mission-phase tuple at `+0x04` (i32), `+0x08` (name hash), `+0x0C` (i32). The geometry is the
/// `0x808008A3` descriptor's; that these fields name the running phase is TU0's meaning, not yet
/// verified on 56578 (notes/ps4-56578-fukugen-daihon-2026-11-05.md), so the bridge writes them only
/// under `D1_AH_SCRIPTS_MISSION_PHASE=1`.
pub fn lifetime_image(state: i8, tail: Option<(u32, u32)>, phase: Option<MissionPhase>) -> Vec<u8> {
    let mut image = d1_oracle::sensor::SensorPhaseUpdate {
        gen: 0,
        name_hash: 0,
        name_i8: 0,
        name_sub: 0,
        phase: state,
        tail,
        clients: Vec::new(),
        authority: None,
    }
    .value_image();
    if let Some(p) = phase {
        image[0x04..0x08].copy_from_slice(&p.index.to_le_bytes());
        image[0x08..0x0C].copy_from_slice(&p.name_hash.to_le_bytes());
        image[0x0C..0x10].copy_from_slice(&p.bubble.to_le_bytes());
    }
    image
}

/// The named spawn points a player of this activity comes back at (`+0x4C8` the slice set, `+0x4CC` the name's hash; none: -1
/// and the empty name). The client asks for them as it picks a spawn point (`0x10cb60`, called at `0x41347c`) and takes them
/// when it is in that slice set, before the name its last transition gave. Only for an activity whose scripts set one: the
/// two words are part of the tail (`D1_AH_SENSOR_TAIL_*`), which stays as it is otherwise.
pub fn set_respawn_point(image: &mut [u8], point: Option<(u32, u32)>) {
    let (set, name) = point.unwrap_or((u32::MAX, NONE_HASH));
    put_u32(image, 0x4C8, set);
    put_u32(image, 0x4CC, name);
}

/// The place the party has to be at while an encounter runs: a volume in a bubble, and the spawn points of that bubble for
/// whoever is not there.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Quarantine {
    pub bubble: u32,
    pub volume: MappedRef,
    pub point: u32,
}

/// The lifetime's [`Quarantine`] (`+0x4D8` the bubble, `+0x4DC` the volume's row, `+0x4E4` the name's hash; none: -1, no row
/// and the empty name). The client keeps to it by itself: `0x11de50` hands the three on as the value comes in, and each tick
/// (`0x3f61b0`) a player who is in another bubble or outside the volume for some seconds sees his screen go dark and is
/// put at those spawn points.
pub fn set_quarantine(image: &mut [u8], q: Option<Quarantine>) {
    put_u32(image, 0x4D8, q.map_or(u32::MAX, |q| q.bubble));
    put_ref(image, 0x4DC, q.map(|q| q.volume));
    put_u32(image, 0x4E4, q.map_or(NONE_HASH, |q| q.point));
}

/// What an encoder made of a change.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Encoded {
    /// The row's new value.
    Row(Row),
    /// No 56578 encoding for this kind (or this state): the row keeps its served value.
    Unsupported(String),
}

/// What the encoders need from the host at encode time.
#[derive(Clone, Copy, Debug)]
pub struct EncodeContext {
    /// The 10 Hz udt 5 stamp now (the cinematic start is the stamp before the frame's).
    pub stamp_tick: u32,
    /// The local machine id the authority table gives the blocks to (the objective's `+0x4C`).
    pub machine: u8,
}

/// A script item reference, already mapped to the live group.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct MappedRef {
    pub group: u32,
    pub kind: u8,
    pub index: i16,
}

/// The hard-wipe row's image size (`0x808004A4`: bool +0, bool +1, i8 +2, a timer struct at +4).
pub const HARD_WIPE_SIZE: usize = 32;

/// The countdown timer's constants in the hard-wipe row (`+8`, `+0xC`), identical in both wipes of
/// the live capture (private analysis, not in the repository): single-session test targets (one capture,
/// two wipes), not constants of the game; their meaning is open. LAB.
pub const HARD_WIPE_TIMER_A: u32 = 0xDA67_FA46;
pub const HARD_WIPE_TIMER_B: u32 = 0x2598_0646;
/// The countdown's length in deciseconds (`+0x14`): 7.0 s. LAB: a 51539 test target (both captured wipes).
pub const HARD_WIPE_COUNTDOWN: i32 = 70;

/// The live mission host's `hardWipeGlobals` image (private live captures, build 51539, two
/// sessions of one mission): `+0` `armed` follows the running phase's `@hard_wipe` and is 1 through a
/// wipe; `+1` `live` is 0 outside a wipe, 1 while it counts down, 0 again in the reset list and 1
/// again afterwards (private capture analysis; before, it was thought always 0); `+2` i8 0; the timer
/// struct (`0x80800AB3`) at `+4`. Idle, the timer is bool 0, i32 `i32::MIN`, `i32::MAX`, 0, 0, 0 and
/// f32 1.0. While counting down (`countdown` = the start tick in deciseconds since host start): bool 1,
/// `+8` = [`HARD_WIPE_TIMER_A`], `+0xC` = [`HARD_WIPE_TIMER_B`], `+0x14` = [`HARD_WIPE_COUNTDOWN`], `+0x18`
/// = the start tick, `+0x1C` = 1.0f.
pub fn set_hard_wipe(image: &mut [u8], armed: bool, live: bool, countdown: Option<u32>) {
    image[0] = u8::from(armed);
    image[1] = u8::from(live);
    image[2] = 0;
    image[3] = 0;
    image[4..8].fill(0);
    image[8..12].copy_from_slice(&i32::MIN.to_le_bytes());
    image[12..16].copy_from_slice(&i32::MAX.to_le_bytes());
    image[16..28].fill(0);
    image[28..32].copy_from_slice(&1.0f32.to_le_bytes());
    if let Some(start) = countdown {
        image[4] = 1;
        put_u32(image, 8, HARD_WIPE_TIMER_A);
        put_u32(image, 12, HARD_WIPE_TIMER_B);
        put_u32(image, 0x14, HARD_WIPE_COUNTDOWN as u32);
        put_u32(image, 0x18, start);
    }
}

fn put_u32(b: &mut [u8], at: usize, v: u32) {
    b[at..at + 4].copy_from_slice(&v.to_le_bytes());
}

fn put_ref(b: &mut [u8], at: usize, r: Option<MappedRef>) {
    match r {
        Some(r) => {
            put_u32(b, at, r.group);
            b[at + 4] = r.kind;
            b[at + 5] = 0;
            b[at + 6..at + 8].copy_from_slice(&r.index.to_le_bytes());
        }
        None => {
            put_u32(b, at, NONE_HASH);
            b[at + 4] = 0xFF;
            b[at + 5] = 0;
            b[at + 6..at + 8].copy_from_slice(&(-1i16).to_le_bytes());
        }
    }
}

fn u32_at(b: &[u8], at: usize) -> Option<u32> {
    b.get(at..at + 4).map(|s| u32::from_le_bytes(s.try_into().unwrap()))
}

/// The per-kind encoders, with the state some of them keep between changes.
pub struct RowEncoders {
    /// Each cinematic row's last `(counter, playing)`. The client acts only on a counter change.
    cinematics: HashMap<RowKey, (u32, bool)>,
    /// The scoreboard's player stat columns, by name hash, in column order.
    scoreboard_columns: Vec<u32>,
    /// The wire mode an Incoming objective goes out as (`D1_AH_OBJECTIVE_INCOMING_MODE`).
    objective_incoming_mode: u8,
    /// `D1_AH_SCRIPTS_INTERACTABLE=1`: interactable placements and their filters are encoded.
    interactable: bool,
    /// [`loot_rows_knob`].
    pub(crate) loot_rows: bool,
    /// The activity is a patrol with its beacons' missions, which need loot rows.
    pub(crate) patrol_loot: bool,
    /// [`device_rows_knob`].
    pub(crate) device_rows: bool,
    /// [`device_rest_knob`].
    pub(crate) device_rest: bool,
    /// An object's timer goes out: [`object_countdown_knob`], or the row knobs (the plates of the raid run on it).
    object_countdown: bool,
    countdown_wanted: bool,
    /// `D1_AH_SCRIPTS_SQUAD_GENERATION=1`: a squad's kill, removal and new placement reach the client as a new generation, see
    /// [`SquadWire`], and the client's own counts go to the scripts. Off, the generation is the script's wave number plus one.
    squad_generation: bool,
    /// `D1_AH_SCRIPTS_CARRIERS=1`, in every activity: ships and clouds bring their squads (what a member carries, and that a
    /// squad is carried), with or without the rest of the generations.
    carriers: bool,
    /// The squad and member rows a carrier has had ([`Self::hold`]).
    carried: HashSet<RowKey>,
    /// A public area's run: its objectives are public events' ([`RowEncoders::set_public_area`]).
    public_area: bool,
    /// A public area's own objects can be used too (the Ghost at a Warsat): [`Self::set_public_uses`].
    public_uses: bool,
    /// `D1_AH_SCRIPTS_HOP_ONS=1`: hop-on rows and the filters they read go out, timer rows too, and the client's report of a
    /// hop-on goes to the scripts.
    hop_ons: bool,
    /// The hard wipe runs in this activity (`D1_AH_HARD_WIPE`; the bridge says so as a run starts), see [`Self::zones_hold`].
    hard_wipe: bool,
    /// The two above as the knobs say, and `D1_AH_SCRIPTS_ROWS_ACTIVITIES=12,13`: they hold for these activities only, with the
    /// object states and the hard wipe (empty: for every activity).
    rows_wanted: (bool, bool),
    rows_activities: Vec<u32>,
    rows_everywhere: bool,
    /// `D1_AH_SCRIPTS_HARD_ACTIVITIES=16,620`: here every squad comes in its hard version, and whether this run is one.
    hard_activities: Vec<u32>,
    hard: bool,
    /// `D1_AH_OBJECTIVE_NO_NAV=1`: objectives go out without their nav point (the null reference, as an objective with no
    /// navPoints does). An objective naming a nav point is followed within about a second by the client's crash at
    /// eboot+0x3458d3 (a slice-set registry slot with handle -1) on three Venus missions (#805); with no nav point it is not.
    objective_no_nav: bool,
    /// `D1_AH_OBJECTIVE_NO_NAV_ACTIVITIES=184,187,193`: the same, only for these activities (`for_activity`).
    no_nav_all: bool,
    no_nav_activities: Vec<u32>,
    /// `D1_AH_OBJECTIVE_NO_PATH_HINT=1` (#1073): the waypoint entry's `+0x4C` (row `+0x4C` for entry 0) goes out as
    /// 0xFFFFFFFF instead of our machine id. 56578's nav path query (FUN_0010d950, the caller of the #805 fault at 56578
    /// eboot+0x3458d3) reads that field as a slice-set bubble index: below 0x80 it fetches registry slot `(v & 0x3f) * 8`
    /// and dereferences its handle unchecked, so a bubble whose state-0 slice set is not loaded faults; 0x80 or more
    /// skips the registry read (the path gets no bubble hint). The marker's target still comes from the nav ref at
    /// `+0x60`. Read from the 56578 code (Ghidra, private notes); what the live host sent there is not known.
    objective_no_path_hint: bool,
    /// The flag hashes each object filter row last held, and the filter each placement reads.
    filter_flags: HashMap<RowKey, Vec<u32>>,
    placements: HashMap<RowKey, RowKey>,
    placements_logged: HashSet<(RowKey, RowKey)>,
    /// Each object's timer as last sent, with the incarnation it belongs to (`objectTimer`).
    object_timers: HashMap<RowKey, (u32, ObjectTimer)>,
    /// Each object's device and each device row as last told.
    devices: HashMap<RowKey, DeviceWire>,
    /// What the generation of the next squad to be placed first counts from ([`Self::set_squads_from`]).
    squads_from: u32,
    /// Each placed squad row as last sent (`squad_generation`).
    squads: HashMap<RowKey, SquadWire>,
    /// Each named member's incarnation as last sent (`squad_generation`).
    actors: HashMap<RowKey, ActorWire>,
    /// The incarnation of each object row that is up.
    objects_up: HashMap<RowKey, u32>,
    unencoded: HashSet<(String, String)>,
}

/// A comma list of activity numbers (`184,187,193`); anything else in it is skipped.
fn activity_list(v: Option<&str>) -> Vec<u32> {
    v.unwrap_or("").split(',').filter_map(|t| t.trim().parse().ok()).collect()
}

/// The settings `D1_AH_SCRIPTS_ROWS_ACTIVITIES` keeps to its activities and the script sidecar reads as well.
/// (`D1_AH_SCRIPTS_CARRIERS` and the ships' `D1_AH_SCRIPTS_ABILITIES` are not of them: missions drop squads as raids do.)
const ROW_SETTINGS: [&str; 3] = [
    "D1_AH_SCRIPTS_SQUAD_GENERATION",
    "D1_AH_SCRIPTS_HOP_ONS",
    "D1_AH_SCRIPTS_OBJECT_STATES",
];

/// `D1_AH_HARD_WIPE_EVERYWHERE=1`: the hard wipe, and the row settings its reset needs (a squad placed again is a new
/// generation), in every activity; `D1_AH_SCRIPTS_ROWS_ACTIVITIES` then only names those with the raids' scoreboard.
pub fn rows_everywhere_knob() -> bool {
    knob("D1_AH_HARD_WIPE_EVERYWHERE")
}

/// What the sidecar of a run of `activity` starts with beside our own environment, `activities` being the value of
/// `D1_AH_SCRIPTS_ROWS_ACTIVITIES`: each of [`ROW_SETTINGS`] empty in an activity it does not name, so the two sides agree.
pub fn rows_sidecar_env(activities: Option<&str>, activity: u32) -> Vec<(String, String)> {
    let named = activity_list(activities);
    if named.is_empty() || named.contains(&activity) {
        return Vec::new();
    }
    ROW_SETTINGS.iter().map(|k| ((*k).to_owned(), String::new())).collect()
}

/// `D1_AH_SCRIPTS_CARRIERS` (only `1` is on), for every run.
pub fn carriers_knob() -> bool {
    knob("D1_AH_SCRIPTS_CARRIERS")
}

impl Default for RowEncoders {
    fn default() -> Self {
        Self::new()
    }
}

impl RowEncoders {
    pub fn new() -> Self {
        Self {
            cinematics: HashMap::new(),
            scoreboard_columns: Vec::new(),
            objective_incoming_mode: objective_incoming_mode_from(std::env::var("D1_AH_OBJECTIVE_INCOMING_MODE").ok().as_deref()),
            interactable: std::env::var("D1_AH_SCRIPTS_INTERACTABLE").is_ok_and(|v| v.trim() == "1"),
            loot_rows: loot_rows_knob(),
            patrol_loot: false,
            device_rows: device_rows_knob(),
            device_rest: device_rest_knob(),
            object_countdown: object_countdown_knob(),
            countdown_wanted: object_countdown_knob(),
            squad_generation: knob("D1_AH_SCRIPTS_SQUAD_GENERATION"),
            carriers: false,
            carried: HashSet::new(),
            public_area: false,
            squads_from: 0,
            public_uses: false,
            hop_ons: knob("D1_AH_SCRIPTS_HOP_ONS"),
            hard_wipe: false,
            rows_wanted: (knob("D1_AH_SCRIPTS_SQUAD_GENERATION"), knob("D1_AH_SCRIPTS_HOP_ONS")),
            rows_everywhere: rows_everywhere_knob(),
            rows_activities: activity_list(std::env::var("D1_AH_SCRIPTS_ROWS_ACTIVITIES").ok().as_deref()),
            hard_activities: activity_list(std::env::var("D1_AH_SCRIPTS_HARD_ACTIVITIES").ok().as_deref()),
            hard: false,
            objective_no_nav: std::env::var("D1_AH_OBJECTIVE_NO_NAV").is_ok_and(|v| v.trim() == "1"),
            no_nav_all: std::env::var("D1_AH_OBJECTIVE_NO_NAV").is_ok_and(|v| v.trim() == "1"),
            no_nav_activities: activity_list(std::env::var("D1_AH_OBJECTIVE_NO_NAV_ACTIVITIES").ok().as_deref()),
            objective_no_path_hint: std::env::var("D1_AH_OBJECTIVE_NO_PATH_HINT").is_ok_and(|v| v.trim() == "1"),
            filter_flags: HashMap::new(),
            placements: HashMap::new(),
            placements_logged: HashSet::new(),
            object_timers: HashMap::new(),
            squads: HashMap::new(),
            actors: HashMap::new(),
            objects_up: HashMap::new(),
            devices: HashMap::new(),
            unencoded: HashSet::new(),
        }
    }

    /// Override the Incoming objective mode (1 or 2); the env knob is read once in `new`.
    pub fn set_objective_incoming_mode(&mut self, mode: Option<u8>) {
        self.objective_incoming_mode = objective_incoming_mode_from(mode.map(|m| m.to_string()).as_deref());
    }

    /// Turn the objects' timers on or off (`D1_AH_SCRIPTS_OBJECT_COUNTDOWN`), for tests.
    pub fn set_object_countdown(&mut self, on: bool) {
        self.object_countdown = on;
        self.countdown_wanted = on;
    }

    /// `D1_AH_SCRIPTS_INTERACTABLE`: the env knob is read once in `new`; this replaces it.
    pub fn set_interactable(&mut self, on: bool) {
        self.interactable = on;
    }

    /// `D1_AH_SCRIPTS_SQUAD_GENERATION`: the env knob is read once in `new`; this replaces it.
    pub fn set_squad_generation(&mut self, on: bool) {
        self.squad_generation = on;
        self.rows_wanted.0 = on;
    }

    /// The same knob outside `D1_AH_SCRIPTS_ROWS_ACTIVITIES`: squads just leave.
    #[cfg(test)]
    pub fn set_squads_leave(&mut self) {
        (self.squad_generation, self.rows_wanted.0) = (false, true);
    }

    /// Squads placed for the first time from here on count their generations from `n`. A mission's squad in a public area may be
    /// one the area's own run placed as well: a first placement equal to that one would change nothing for the client.
    pub fn set_squads_from(&mut self, n: u32) {
        self.squads_from = n;
    }

    pub fn squad_generation(&self) -> bool {
        self.squad_generation
    }

    /// [`carriers_knob`]: the bridge sets it for every run.
    pub fn set_carriers(&mut self, on: bool) {
        self.carriers = on;
    }

    /// This is a public area's run: an objective of its scripts is a public event's, with its countdown and what it paid.
    pub fn set_public_area(&mut self, on: bool) {
        self.public_area = on;
    }

    /// `D1_AH_SCRIPTS_INTERACTABLE` on a public area's run: what its scripts say of an object's use goes out with the
    /// object. The run still takes no part in the mission bridge's own routes ([`Self::interactable`] stays off).
    pub fn set_public_uses(&mut self, on: bool) {
        self.public_uses = on;
    }

    /// What a member carries goes out, and the client's word on it goes to the scripts.
    pub fn carries(&self) -> bool {
        self.squad_generation || self.carriers
    }

    /// Whether this row's carried fields go out. With the squad generations and in a public area every row's do, as far as
    /// [`Self::carries`]. Anywhere else a row's do only once a carrier has had it (spawn mode 3, or a drop of its own), and
    /// from then on: a row nothing drops stays as it is without the carriers, but for a respawned squad's mode 2.
    pub fn holds(&self, key: &RowKey) -> bool {
        self.carries() && (self.squad_generation || self.public_area || self.carried.contains(key))
    }

    /// [`Self::holds`], with what `state` says of the row.
    fn hold(&mut self, key: RowKey, state: &Value) -> bool {
        if self.carries() && (spawn_mode(state) == 3 || state.get("drop").is_some_and(|d| !d.is_null())) {
            self.carried.insert(key);
        }
        self.holds(&key)
    }

    /// Whether the hard wipe runs in this activity.
    pub fn set_hard_wipe(&mut self, on: bool) {
        self.hard_wipe = on;
    }

    /// A darkness zone keeps its dead: with the squad generations, and only where the hard wipe can bring a dead party back.
    /// Without the wipe everybody respawns by themselves in it, as before; nobody would come back otherwise.
    pub fn zones_hold(&self) -> bool {
        self.squad_generation && self.hard_wipe
    }

    /// The row knobs hold here: what else the scripts of the activities in `D1_AH_SCRIPTS_ROWS_ACTIVITIES` need of a row goes
    /// out as well (a member's behaviour). Everywhere else each row is what it was without them, but for a trigger group's
    /// volume, which goes out in every activity once the settings are wanted.
    pub fn rows(&self) -> bool {
        self.squad_generation || self.hop_ons
    }

    /// A squad's kill() and remove(), a named member's removal: in every activity once `D1_AH_SCRIPTS_SQUAD_GENERATION` is
    /// on. Outside `D1_AH_SCRIPTS_ROWS_ACTIVITIES` nothing else of the generations goes with them.
    fn leaves(&self) -> bool {
        self.carries() || self.rows_wanted.0
    }

    /// `D1_AH_SCRIPTS_HOP_ONS`: the env knob is read once in `new`; this replaces it.
    pub fn set_hop_ons(&mut self, on: bool) {
        self.hop_ons = on;
        self.rows_wanted.1 = on;
    }

    pub fn hop_ons(&self) -> bool {
        self.hop_ons
    }

    /// Whether hop-ons and the filters they read go out: `D1_AH_SCRIPTS_HOP_ONS`, not kept to `D1_AH_SCRIPTS_ROWS_ACTIVITIES`.
    pub fn effects(&self) -> bool {
        self.hop_ons || self.rows_wanted.1
    }

    /// `D1_AH_OBJECTIVE_NO_NAV`: the env knob is read once in `new`; this replaces it.
    pub fn set_objective_no_nav(&mut self, on: bool) {
        self.objective_no_nav = on;
    }

    /// `D1_AH_OBJECTIVE_NO_PATH_HINT`: the env knob is read once in `new`; this replaces it.
    pub fn set_objective_no_path_hint(&mut self, on: bool) {
        self.objective_no_path_hint = on;
    }

    /// A run of `activity` starts: objectives go out without their nav point if `D1_AH_OBJECTIVE_NO_NAV=1`
    /// or `D1_AH_OBJECTIVE_NO_NAV_ACTIVITIES` lists it (#805: the client's eboot+0x3458d3 crash on three
    /// Venus missions). Returns whether it is on.
    pub fn for_activity(&mut self, activity: u32) -> bool {
        let here = self.rows_hold(activity);
        (self.squad_generation, self.hop_ons) = (self.rows_wanted.0 && here, self.rows_wanted.1 && here);
        self.object_countdown = self.countdown_wanted || self.rows();
        self.hard = self.hard_activities.contains(&activity);
        self.objective_no_nav = self.no_nav_all || self.no_nav_activities.contains(&activity);
        self.objective_no_nav
    }

    /// Whether the row knobs and the hard wipe hold in `activity`: `D1_AH_SCRIPTS_ROWS_ACTIVITIES` names it, or
    /// `D1_AH_HARD_WIPE_EVERYWHERE` has them in all.
    pub fn rows_hold(&self, activity: u32) -> bool {
        self.rows_everywhere || self.rows_here(activity)
    }

    /// Whether `D1_AH_SCRIPTS_ROWS_ACTIVITIES` names `activity` (or nothing).
    pub fn rows_here(&self, activity: u32) -> bool {
        self.rows_activities.is_empty() || self.rows_activities.contains(&activity)
    }

    /// Overrides the env list (tests).
    pub fn set_rows_activities(&mut self, activities: Vec<u32>) {
        self.rows_activities = activities;
    }

    /// Overrides the env lists (tests).
    pub fn set_no_nav_lists(&mut self, all: bool, activities: Vec<u32>) {
        self.no_nav_all = all;
        self.no_nav_activities = activities;
    }

    pub fn interactable(&self) -> bool {
        self.interactable
    }

    /// Log a placement once its filter's flag is known (either row may be encoded first).
    fn note_placement(&mut self, object: RowKey, filter: RowKey) {
        let Some(flag) = self.filter_flags.get(&filter).and_then(|f| f.first().copied()) else { return };
        if self.placements_logged.insert((object, filter)) {
            tracing::info!(
                "⭐ script bridge: placement {object} interactable for filter {filter} (flag {flag:#010x})"
            );
        }
    }

    /// The scoreboard's player stat columns, by name hash (`D1_AH_SCRIPTS_SCOREBOARD_COLUMNS`).
    pub fn set_scoreboard_columns(&mut self, columns: Vec<u32>) {
        self.scoreboard_columns = columns;
    }

    /// A world loaded: forget the per-row history.
    pub fn reset(&mut self) {
        self.cinematics.clear();
        self.filter_flags.clear();
        self.placements.clear();
        self.placements_logged.clear();
        self.squads.clear();
        self.carried.clear();
        self.actors.clear();
        self.objects_up.clear();
        self.devices.clear();
        self.object_timers.clear();
    }

    /// The row that takes away who stands of a squad or a named member the scripts placed, or the object they made, just
    /// before a wipe starts the world again. The client's own default would leave them.
    pub fn take_away(&mut self, key: &RowKey) -> Option<Row> {
        if let Some(incarnation) = self.objects_up.remove(key) {
            return Some(Row { has_a: true, has_b: false, a: Some((TAG_OBJECT, object_at(incarnation.wrapping_add(1), 0, false))), b: None });
        }
        if let Some(w) = self.squads.get(key).filter(|w| !w.empty) {
            let mut image = squad_default();
            // Nobody in any cell: the client fills one that is not counted with what it was last asked for (56578 0x103792),
            // and those bodies then stand in the new world, where nobody moves them and nothing kills them.
            put_u32(&mut image, 0x2C, SQUAD_CELLS as u32);
            put_u32(&mut image, 0x44, w.generation.wrapping_add(1));
            put_u32(&mut image, 0x60, w.binding);
            put_u32(&mut image, 0x68, u32::MAX);
            put_u32(&mut image, 0x6C, u32::MAX);
            image[0x74] = 0;
            return Some(Row { has_a: true, has_b: false, a: Some((TAG_SQUAD, image)), b: None });
        }
        let w = self.actors.get(key).filter(|w| w.up)?;
        let mut image = actor_default();
        put_u32(&mut image, 0, w.generation.wrapping_add(1));
        (image[4], image[6]) = (0, 0);
        Some(Row { has_a: true, has_b: false, a: Some((TAG_ACTOR, image)), b: None })
    }

    /// What the client says a squad lost, per cell. A report of another generation than the row's is an old one.
    pub fn note_lost(&mut self, key: &RowKey, generation: u32, lost: &[i32]) {
        if let Some(w) = self.squads.get_mut(key).filter(|w| w.generation == generation) {
            w.lost = lost.to_vec();
        }
    }

    /// The client's new world has lost nobody yet.
    pub fn forget_losses(&mut self) {
        self.squads.values_mut().for_each(|w| w.lost.clear());
    }

    /// The squads that were asked for and fell to the last.
    pub fn squads_down(&self) -> Vec<RowKey> {
        self.squads.iter().filter(|(_, w)| w.all_down()).map(|(k, _)| *k).collect()
    }

    /// Whether the scripts hold this squad as placed and nobody of it has fallen.
    pub fn stands_whole(&self, key: &RowKey) -> bool {
        self.squads.get(key).is_some_and(|w| {
            !w.empty && !w.gone && w.asked > 0 && w.fallen.iter().all(|n| *n == 0) && w.lost.iter().all(|n| *n == 0)
        })
    }

    /// The row of a squad that fell to the last: nobody is asked for until the scripts place more. A client that enters the
    /// area again has forgotten the losses and would make them all once more.
    // shortcut: a squad that lost only some comes back whole, until a row can leave the living of another player's game alone.
    pub fn fallen(&mut self, key: &RowKey, row: &Row) -> Option<Row> {
        let (tag, image) = row.a.as_ref()?;
        let w = self.squads.get_mut(key).filter(|w| w.all_down())?;
        w.fallen.resize(w.cells.len().max(w.fallen.len()), 0);
        w.fallen.iter_mut().zip(&w.cells).for_each(|(down, n)| *down += n);
        w.cells.clone_from(&w.fallen);
        w.lost.clear();
        w.generation = w.generation.wrapping_add(1);
        w.bumps += 1;
        (w.policy, w.empty, w.gone) = (1, true, true);
        let mut image = image.clone();
        put_u32(&mut image, 0x2C, w.widest.clamp(1, SQUAD_CELLS) as u32);
        image[0x30..0x30 + 2 * SQUAD_CELLS].fill(0);
        put_u32(&mut image, 0x44, w.generation);
        image[0x74] = 1;
        Some(Row { a: Some((*tag, image)), ..row.clone() })
    }

    /// The squads that lost somebody: the scripts' wave, and who fell of what they asked for in it, per cell.
    pub fn losses(&self) -> impl Iterator<Item = (&RowKey, u64, Vec<i64>)> {
        self.squads.iter().filter_map(|(k, w)| {
            let cells = w.cells.len().max(w.fallen.len());
            let of = |i: usize| {
                let asked = w.cells.get(i).copied().unwrap_or(0);
                let lost = if w.gone && w.empty { 0 } else { i64::from(w.lost.get(i).copied().unwrap_or(0)).clamp(0, asked) };
                lost + w.fallen.get(i).copied().unwrap_or(0)
            };
            let lost: Vec<i64> = (0..cells).map(of).collect();
            lost.iter().any(|n| *n > 0).then_some((k, w.wave, lost))
        })
    }

    /// The row of a squad that stood without `lost` of its wave `wave` when its host ended, for games that come anew
    /// ([`crate::goes_on`]). The squad and its row are as the scripts placed it.
    pub fn stands_less(&mut self, key: &RowKey, row: &Row, wave: u64, lost: &[i64]) -> Option<Row> {
        let w = self.squads.get_mut(key).filter(|w| w.wave == wave && !w.empty && w.fallen.iter().all(|n| *n == 0))?;
        w.lost = lost.iter().map(|n| *n as i32).collect();
        if w.all_down() {
            return self.fallen(key, row);
        }
        w.lost.clear();
        w.fallen = w.cells.iter().enumerate().map(|(i, n)| lost.get(i).copied().unwrap_or(0).clamp(0, *n)).collect();
        w.cells.iter_mut().zip(&w.fallen).for_each(|(n, down)| *n -= down);
        let (tag, image) = row.a.as_ref()?;
        let mut image = image.clone();
        for (i, n) in w.cells.iter().take(SQUAD_CELLS).enumerate() {
            image[0x30 + 2 * i..0x32 + 2 * i].copy_from_slice(&(*n as i16).to_le_bytes());
        }
        Some(Row { a: Some((*tag, image)), ..row.clone() })
    }

    /// The scripts' incarnation of a named member that is up.
    pub fn actor_up(&self, key: &RowKey) -> Option<u32> {
        self.actors.get(key).filter(|w| w.up).map(|w| w.incarnation)
    }

    /// A row the scripts put back to where it started (a hard wipe): what is made of it next counts from the start.
    pub fn forget(&mut self, key: &RowKey) {
        self.squads.remove(key);
        self.actors.remove(key);
        self.objects_up.remove(key);
    }

    /// A squad row as it last went out; `None` for a squad never placed (or without `squad_generation`).
    pub fn squad_wire(&self, key: &RowKey) -> Option<&SquadWire> {
        self.squads.get(key)
    }

    /// The scripts' incarnation of a named member the client reports with `generation`: the generation itself without
    /// `squad_generation`, `None` for a report of a unit that is not the one that stands.
    pub fn actor_incarnation(&self, key: &RowKey, generation: i32) -> Option<i32> {
        match self.actors.get(key) {
            None => Some(generation),
            Some(w) if w.quiet => Some(generation),
            Some(w) => (w.up && w.generation as i32 == generation).then_some(w.incarnation as i32),
        }
    }

    /// The incarnation an object row is up with; `None` while it is not.
    pub fn object_up(&self, key: &RowKey) -> Option<u32> {
        self.objects_up.get(key).copied()
    }

    /// Puts what the row's device was last told into its image. False when it was told nothing, or the image has no place for it.
    pub fn tell_device(&self, key: &RowKey, image: &mut [u8]) -> bool {
        let Some(wire) = self.devices.get(key).filter(|w| w.a > 0) else { return false };
        if key.kind == KIND_DEVICE && image.len() >= 24 {
            image[0..4].copy_from_slice(&wire.position.to_le_bytes());
            image[4..6].copy_from_slice(&(wire.a.min(i32::from(i16::MAX)) as i16).to_le_bytes());
            return true;
        }
        let has = key.kind == KIND_OBJECT && has_device_command(image);
        if has {
            map_device_commands(image, |_| wire.channel());
        }
        has
    }

    /// The host itself orders the row's device to `position` (a device rule), as a script would.
    pub fn order_device(&mut self, key: &RowKey, image: &mut [u8], position: f32) -> bool {
        let wire = self.devices.entry(*key).or_default();
        *wire = wire.told(wire.incarnation, wire.revision, position, false);
        (key.kind != KIND_OBJECT || rest_device(image)) && self.tell_device(key, image)
    }

    /// Whether the row's device was just told to stand at rest and its order is still to be said ([`Self::tell_device`]).
    pub fn device_rests(&self, key: &RowKey, stamp_tick: u32) -> bool {
        self.devices.get(key).is_some_and(|w| stamp_tick < w.rest_until)
    }

    /// A client's report of the row's device. The new counter, when the order last said has to be said again with it: the
    /// client had counted past the order's before the order came, and let it be.
    pub fn device_reported(&mut self, key: &RowKey, sense: DeviceSense) -> Option<i32> {
        let wire = self.devices.entry(*key).or_default();
        wire.held = wire.held.max(sense.counter);
        let there = (sense.position - wire.position).abs() < 0.001;
        if wire.a == 0 || wire.settled || sense.counter < wire.a {
            return None;
        }
        // One on its way is not there yet: of a device row only a counter past the order's says it was let be.
        wire.settled = true;
        if there || !sense.target && sense.counter == wire.a {
            return None;
        }
        wire.a = sense.counter + 1;
        Some(wire.a)
    }

    /// The cinematic rows last encoded as playing.
    pub fn playing_cinematics(&self) -> Vec<RowKey> {
        let mut v: Vec<RowKey> = self.cinematics.iter().filter(|(_, (_, p))| *p).map(|(k, _)| *k).collect();
        v.sort();
        v
    }

    fn not_encoded(&mut self, kind: &str, field: &str) {
        if self.unencoded.insert((kind.into(), field.into())) {
            tracing::warn!("script {kind} field {field:?} has no 56578 encoding yet; not sent");
        }
    }

    fn note_fields(&mut self, kind: &str, state: &Value, encoded: &[&str]) {
        if let Some(obj) = state.as_object() {
            for k in obj.keys().filter(|k| !encoded.contains(&k.as_str())) {
                self.not_encoded(kind, k);
            }
        }
    }

    /// [`Self::note_fields`], with the fields that go out only with the row knobs ([`Self::rows`]).
    fn note_fields_rows(&mut self, kind: &str, state: &Value, encoded: &[&str], with_rows: &[&str]) {
        let (rows, carries) = (self.rows(), self.carries());
        let sent = |k: &&&str| rows || (carries && [SPAWN_MODE, "drop"].contains(*k));
        let known: Vec<&str> = encoded.iter().chain(with_rows.iter().filter(sent)).copied().collect();
        self.note_fields(kind, state, &known);
    }

    /// Encode one change. `base` is the row as the table holds it (its served value), `map`
    /// resolves a script item reference (bundle → live group).
    pub fn encode(
        &mut self,
        key: RowKey,
        kind: &str,
        state: &Value,
        base: Option<&Row>,
        ctx: EncodeContext,
        map: &dyn Fn(&Value) -> Option<MappedRef>,
    ) -> Encoded {
        let expect = |want: u8| {
            (key.kind != want).then(|| Encoded::Unsupported(format!("{kind} row {key} is not type id {want}")))
        };
        let base_a = |tag: u32| base.and_then(|r| r.a.as_ref()).filter(|(t, _)| *t == tag).map(|(_, i)| i.clone());
        let with_a = |tag: u32, image: Vec<u8>| {
            Encoded::Row(Row {
                has_a: true,
                has_b: base.is_some_and(|r| r.has_b),
                a: Some((tag, image)),
                b: base.and_then(|r| r.b.clone()),
            })
        };
        match kind {
            "cinematic" => {
                if let Some(e) = expect(KIND_CINEMATIC) {
                    return e;
                }
                self.note_fields(kind, state, &["playing"]);
                let playing = state.get("playing").is_some_and(|p| !p.is_null());
                let mut image = base_a(TAG_CINEMATIC).unwrap_or_else(cinematic_default);
                let (counter, was) = *self
                    .cinematics
                    .entry(key)
                    .or_insert((u32_at(&image, 4).unwrap_or(1), image.get(8) == Some(&1)));
                if playing == was {
                    return with_a(TAG_CINEMATIC, image_with_cinematic(&mut image, counter, playing, ctx));
                }
                let counter = counter.wrapping_add(1).max(1);
                self.cinematics.insert(key, (counter, playing));
                with_a(TAG_CINEMATIC, image_with_cinematic(&mut image, counter, playing, ctx))
            }
            "lifetime" => {
                if let Some(e) = expect(KIND_LIFETIME) {
                    return e;
                }
                // The lifetime image is built by the bridge, which owns the mission phase and tail
                // ([`lifetime_image`]); only the state is read here.
                Encoded::Unsupported("the lifetime row is built by the bridge".into())
            }
            "playerTrigger" => {
                if let Some(e) = expect(KIND_PLAYER_TRIGGER) {
                    return e;
                }
                self.note_fields(kind, state, &["armedAt", "enabled"]);
                let enabled = state.get("enabled").and_then(Value::as_bool).unwrap_or(false);
                let armed = state.get("armedAt").and_then(Value::as_u64).unwrap_or(0) as u32;
                let mut image = base_a(TAG_PLAYER_TRIGGER).unwrap_or_else(|| vec![0; 8]);
                put_u32(&mut image, 0, u32::from(enabled));
                // +4 (i32) is the arming's tick: the client reports only while its last report is older (56578
                // `0x12a82f`). Cut to 16 bits, as it was, no trigger armed again fired after 109 minutes. Zero while
                // enabled would look unarmed, so it is kept nonzero.
                put_u32(&mut image, 4, if enabled { armed.max(1) } else { armed });
                with_a(TAG_PLAYER_TRIGGER, image)
            }
            "squad" => {
                if let Some(e) = expect(KIND_SQUAD) {
                    return e;
                }
                let known = ["wave", "bodies", "objective", "roster", "task", "taskInfluencer", "temperaments", "placedAt", "killed", "spawnFrom", "spawnPoint", "firingAreas"];
                self.note_fields_rows(kind, state, &known, &["named", "drop", SPAWN_MODE]);
                let wave = state.get("wave").and_then(Value::as_u64).unwrap_or(0);
                let roster: Option<Vec<i64>> = state
                    .get("roster")
                    .and_then(Value::as_array)
                    .map(|a| a.iter().map(|v| v.as_i64().unwrap_or(0)).collect())
                    .filter(|r: &Vec<i64>| !r.is_empty() && r.len() <= SQUAD_CELLS);
                // F46 (offline replay of A Guardian Rises' scripts, 7 Nov): BullShcript's place()
                // leaves the wave at 0 and sets the bodies, the roster and placedAt; only a drop
                // squad's respawn bumps the wave. Taking wave 0 for "never placed" sent every
                // placed squad as the client's default: the hangar's never got a member (the Wall's
                // and the Divide's spawn from the client's own defaults).
                // A hard wipe puts a squad back as nothing but its next wave number: not placed either. Sent as placed it had
                // no count, and the client made the content's own bodies, without orders, ahead of the script's.
                let counted = ["bodies", "roster", "placedAt"].iter().any(|k| state.get(k).is_some_and(|v| !v.is_null()));
                let placed = (wave > 0 && counted)
                    || state.get("bodies").and_then(Value::as_i64).is_some_and(|n| n > 0)
                    || roster.as_ref().is_some_and(|r| r.iter().any(|n| *n > 0))
                    || state.get("placedAt").is_some_and(|p| !p.is_null());
                if !placed {
                    // The row goes back to a value of generation 0, so the next placement counts from the start.
                    self.squads.remove(&key);
                }
                if !placed && squad_unplaced_explicit() {
                    // The live host sent every squad explicitly, an unplaced one too (A Guardian
                    // Rises' hangar squads 7-12 at 866 s; the Breach's squad 21): the objective at
                    // +0, the roster's cell count at +0x2C with no bodies, generation 0, +0x60 1,
                    // tasks -1 at +0x68/+0x6C, +0x48 and +0x74 0. Served as the client's default
                    // instead, the Wall's and the Divide's squads spawn from the client's own
                    // defaults besides the scripts' placements (runs agr32/33: twice the Fallen).
                    // ⚠ A/B behind D1_AH_SQUAD_UNPLACED_EXPLICIT=1 until a lab run shows it.
                    let mut image = squad_unplaced_live();
                    put_ref(&mut image, 0, state.get("objective").and_then(map));
                    put_u32(&mut image, 0x2C, roster.as_ref().map_or(0, |r| r.len() as u32));
                    return with_a(TAG_SQUAD, image);
                }
                if !placed {
                    // Never placed: the client's own default, as an unplaced squad is served.
                    // (The live host sent unplaced squads explicitly: see above.)
                    return Encoded::Row(base.map_or(
                        Row { has_a: true, has_b: false, a: None, b: None },
                        Row::defaulted,
                    ));
                }
                let mut image = base_a(TAG_SQUAD).unwrap_or_else(squad_default);
                // +0x44 is the generation; a new value re-runs the squad. The live host's first
                // placement was 1 (hangar, 866 s), BullShcript's place() wave 0: generation =
                // wave + 1.
                put_u32(&mut image, 0x44, (wave + 1) as u32);
                image[SQUAD_VERSION] = u8::from(self.hard);
                let (mut emptied, mut widest, mut fallen) = (false, 0, Vec::new());
                if self.leaves() {
                    let all = self.squad_generation;
                    let placement = SquadPlacement {
                        wave,
                        cells: match (&roster, state.get("bodies").and_then(Value::as_i64)) {
                            (Some(r), _) => r.iter().map(|n| (*n).max(0)).collect(),
                            (None, Some(n)) => vec![n.max(0)],
                            (None, None) => Vec::new(),
                        },
                        placed_at: state.get("placedAt").and_then(Value::as_i64),
                        killed: state.get("killed").and_then(Value::as_i64).unwrap_or(0),
                        objective: state.get("objective").and_then(map),
                        named: state.get("named").and_then(Value::as_bool).unwrap_or(false),
                    };
                    let wire = match self.squads.entry(key) {
                        std::collections::hash_map::Entry::Occupied(mut e) => {
                            if all { e.get_mut().step(placement) } else { e.get_mut().step_leaving(placement) }
                            e.into_mut()
                        }
                        std::collections::hash_map::Entry::Vacant(e) => e.insert(SquadWire::first(placement, self.squads_from)),
                    };
                    (emptied, widest) = (wire.empty, wire.widest);
                    fallen.clone_from(&wire.fallen);
                    put_u32(&mut image, 0x44, wire.generation);
                    if all || wire.bumps > 0 {
                        image[0x74] = wire.policy as u8;
                    }
                    if all {
                        put_u32(&mut image, 0x60, wire.binding);
                    }
                    // A respawn says so in every activity: with 0 the client brings it in where the room's first enemies stand, not at
                    // the spawn volumes the content keeps for reinforcements (56578 0x102ce7, 0x179fb0: bit 0 of a volume's +0x8C).
                    if self.hold(key, state) || (self.carries() && spawn_mode(state) == 2) {
                        image[0x75] = spawn_mode(state);
                    }
                    if all {
                        // Another squad this one's members put down (Acolytes and their Eyes): which, and the drop's number.
                        let drop = state.get("drop").filter(|d| !d.is_null());
                        put_ref(&mut image, 0x58, drop.and_then(|d| d.get("squads")?.get(0)).and_then(map));
                        put_u32(&mut image, 0x70, drop.and_then(|d| d.get("id")?.as_u64()).unwrap_or(0) as u32);
                    }
                }
                // The squad whose spawn places it uses (56578 0x179FB0; notes/ps4-56578-breach-sequences-2026-10-31.md).
                if let Some(from) = state.get("spawnFrom").and_then(map) {
                    put_ref(&mut image, 0x50, Some(from));
                }
                // The live host's tasks: +0x68 the task's influencer, +0x6C the task (both -1
                // unplaced); hangar squads 6, 11 and 12 at 866/938 s match BullShcript's
                // (taskInfluencer, task) = (2, 1), (6, 7) and (7, 5).
                let num = |k: &str| state.get(k).and_then(Value::as_i64);
                put_u32(&mut image, 0x68, num("taskInfluencer").unwrap_or(-1) as i32 as u32);
                put_u32(&mut image, 0x6C, num("task").unwrap_or(-1) as i32 as u32);
                // Which of the squad's own spawn points it comes in at, by the hash of the point's name (56578 0x105840, 0x17b6a0: with a
                // name here the client looks at the points of that name alone). Written only where a script ever chose one.
                if let Some(point) = state.get("spawnPoint") {
                    put_u32(&mut image, SQUAD_POINT, point.as_u64().map_or(NONE_HASH, |p| p as u32));
                }
                // Where a squad without an objective fights: a firing area set (kind 42), which the client takes for the one that a task
                // of an objective would have given it (56578 0x103879..0x103891: +0x08 to the squad's +0x274, where 0x105c50 puts a
                // task's). Written only where a script gave one.
                if let Some(areas) = state.get("firingAreas") {
                    put_ref(&mut image, SQUAD_AREAS, map(areas));
                }
                // Temperaments: +0x10 the count, +0x14 the hashes (squad 6's 0x8AEFBA13 live, the
                // script's activate_temperament("0x8AEFBA13")).
                let temperaments: Vec<u32> = state
                    .get("temperaments")
                    .and_then(Value::as_array)
                    .map(|a| a.iter().filter_map(Value::as_u64).map(|h| h as u32).take(SQUAD_TEMPERAMENTS).collect())
                    .unwrap_or_default();
                put_u32(&mut image, 0x10, temperaments.len() as u32);
                for i in 0..SQUAD_TEMPERAMENTS {
                    put_u32(&mut image, 0x14 + 4 * i, temperaments.get(i).copied().unwrap_or(0));
                }
                match (roster, state.get("bodies").and_then(Value::as_i64)) {
                    (Some(cells), _) => {
                        // F46 (run agr28): a squad whose script authored its counts (@member_counts)
                        // goes out as the live host's did: +0x2C the number of cells, +0x30 one u16
                        // body count per cell (A Guardian Rises' hangar, 866 s and 938 s into the
                        // live capture: sq_m0_fallen_init [1, 1], sq_m0_fallen_1 [3], sq_m0_fallen_2
                        // [1, 2]). Sent as no cells, the hangar's squads were placed with no one.
                        put_u32(&mut image, 0x2C, cells.len() as u32);
                        image[0x30..0x30 + 2 * SQUAD_CELLS].fill(0);
                        for (i, n) in cells.iter().enumerate() {
                            let at = 0x30 + 2 * i;
                            image[at..at + 2].copy_from_slice(&(*n).clamp(0, i16::MAX as i64).to_le_bytes()[..2]);
                        }
                    }
                    (None, Some(n)) => {
                        put_u32(&mut image, 0x2C, 1);
                        image[0x30..0x32].copy_from_slice(&(n.clamp(0, i16::MAX as i64) as i16).to_le_bytes());
                    }
                    (None, None) => {
                        // Unset leaves the authored count: no count entry, the client's default.
                        put_u32(&mut image, 0x2C, 0);
                        image[0x30..0x32].copy_from_slice(&0i16.to_le_bytes());
                    }
                }
                if emptied {
                    image[0x30..0x30 + 2 * SQUAD_CELLS].fill(0);
                }
                for (cell, down) in image[0x30..0x30 + 2 * SQUAD_CELLS].chunks_exact_mut(2).zip(&fallen) {
                    let asked = i64::from(i16::from_le_bytes([cell[0], cell[1]]));
                    cell.copy_from_slice(&((asked - down).max(0) as i16).to_le_bytes());
                }
                // The client takes over the cells that are counted here and keeps what it was last asked for in the others
                // (56578 0x103792), which a new generation fills again: a squad of three cells that was taken away with the
                // bodies alone came back with two. So the cells it once had are counted too, with no one.
                let counted = u32_at(&image, 0x2C).unwrap_or(0) as usize;
                if (1..widest.min(SQUAD_CELLS)).contains(&counted) {
                    image[0x30 + 2 * counted..0x30 + 2 * SQUAD_CELLS].fill(0);
                    put_u32(&mut image, 0x2C, widest.min(SQUAD_CELLS) as u32);
                }
                // The live host's squads named a kind-3 objective row at +0 (the group's own hash,
                // kind 3, an index): BullShcript's SquadAuth ref0, the objective.
                put_ref(&mut image, 0, state.get("objective").and_then(map));
                with_a(TAG_SQUAD, image)
            }
            "playerObjective" => {
                if let Some(e) = expect(KIND_PLAYER_OBJECTIVE) {
                    return e;
                }
                let event = self.public_area;
                let known = ["state", "navPoints", "progress", "banner", "patrol", "directive", "countdown", "tier", "progressItem"];
                self.note_fields(kind, state, if event { &known } else { &known[..7] });
                // PlayerObjectiveStage: None 0, Incoming 1, Active 2, Complete 3, Failed 4.
                // 56578 mode 1 shows the NEW MISSION banner with the title, 3 the title alone
                // (native divide16). Incoming → 1 and Active → 3 is our reading of those; the
                // finished stages clear the objective. With D1_AH_OBJECTIVE_INCOMING_MODE=2,
                // Incoming goes out as mode 2 instead: what the live host sent on build 51539
                // (an observation of another build, not a decoded 56578 fact): every objective
                // went 0 → 2 → 3 → 0, 3 following 2 by 20 ticks, mode 1 never. Under test on 56578.
                // Mode 4 is the HUD's "complete" (56578 `0x991cb9`, `0x991e85`: it queues the notice of it, for a patrol's
                // objective as well; the display keeps that state 5 s, `0xa714e8`). A script asks for it with `banner`.
                let stage = state.get("state").and_then(Value::as_u64).unwrap_or(0);
                // A public event's (the kind byte of its content is 1): 1 is "event incoming", which the HUD also
                // shows those who take no part (56578 `0x40b70a`), and it stays on the screen as done until the scripts clear it.
                // A failed one is cleared: which mode the HUD has for it is not known.
                let mode = match stage {
                    1 if event => 1,
                    3 if event => OBJECTIVE_DONE,
                    1 => self.objective_incoming_mode,
                    2 => 3,
                    3 if state.get("banner").and_then(Value::as_bool).unwrap_or(false) => OBJECTIVE_DONE,
                    _ => return with_a(TAG_PLAYER_OBJECTIVE, d1_oracle::sensor_objective::cleared()),
                };
                let nav = state
                    .get("navPoints")
                    .and_then(Value::as_array)
                    .and_then(|a| a.first())
                    .and_then(|p| p.get("ref"))
                    .and_then(map);
                let nav = if self.objective_no_nav { None } else { nav };
                let image = match nav {
                    Some(n) if n.index >= 0 => {
                        let mut image =
                            match d1_oracle::sensor_objective::visible(n.group, n.index as u16, ctx.machine) {
                                Ok(i) => i,
                                Err(e) => return Encoded::Unsupported(e.to_string()),
                            };
                        image[0] = mode;
                        image[0x64] = n.kind;
                        // What a public event's marker hangs on is an object, or the enemy it is about, and it is of a kind of its
                        // own: the only one that shows from everywhere without the Ghost out (56578 0x3d8464, 0x3d85ca).
                        image[OBJECTIVE_MARKER] = if event && matches!(n.kind, KIND_OBJECT | KIND_ACTOR) { 4 } else { 1 };
                        // Its place, if the script side knows it. The client takes the nav point's own while its area is
                        // loaded, and this one until then (56578 0x3d8a62): left zero, the marker stood at the world's
                        // origin (a Taken hunt on Venus: under the Citadel).
                        let point = state.pointer("/navPoints/0");
                        for (i, axis) in ["x", "y", "z"].into_iter().enumerate() {
                            let at = point.and_then(|p| p.get(axis)).and_then(Value::as_f64).unwrap_or(0.0) as f32;
                            put_u32(&mut image, OBJECTIVE_PLACE + 4 * i, at.to_bits());
                        }
                        if self.objective_no_path_hint {
                            put_u32(&mut image, 0x4C, u32::MAX);
                        }
                        // The others (nav_points_activate), each like the first; none has a place of its own here.
                        let others = state.get("navPoints").and_then(Value::as_array).into_iter().flatten().skip(1);
                        let others = others.filter_map(|p| Some((p, p.get("ref").and_then(map)?))).filter(|(_, o)| o.index >= 0);
                        for (slot, (other, to)) in others.take(OBJECTIVE_MARKERS - 1).enumerate() {
                            let at = OBJECTIVE_MARKER + (slot + 1) * OBJECTIVE_MARKER_SIZE;
                            image.copy_within(OBJECTIVE_MARKER..OBJECTIVE_MARKER + OBJECTIVE_MARKER_SIZE, at);
                            image[at + OBJECTIVE_PLACE - OBJECTIVE_MARKER..][..12].fill(0);
                            put_ref(&mut image, at + 0x20, Some(to));
                            waypoint_area(&mut image, at, Some(other));
                        }
                        waypoint_area(&mut image, OBJECTIVE_MARKER, point);
                        image
                    }
                    _ => {
                        let mut image = d1_oracle::sensor_objective::cleared();
                        image[0] = mode;
                        image[0x40] = 1;
                        put_u32(&mut image, 0x4C, if self.objective_no_path_hint { u32::MAX } else { u32::from(ctx.machine) });
                        image[0x5C..0x60].copy_from_slice(&1f32.to_le_bytes());
                        put_ref(&mut image, 0x60, None);
                        image
                    }
                };
                let mut image = image;
                // Which players its waypoints are for: none named, so everyone. All zeros names a filter that nobody passes (56578
                // `0x3d885a`); an objective the server never sent has the null reference there too.
                put_ref(&mut image, 4, None);
                // `progress: {current, total}`: the objective's counter ("Mesh Layers Deactivated 1/3"). Build 56578:
                // the HUD entry (0x40b29b) takes its current value from state +0x30 and its total from +0x34 (i32).
                if let Some(pr) = state.get("progress").filter(|p| !p.is_null()) {
                    // BullShcript has them as `min` and `max`.
                    let of = |k: &str, bs: &str| pr.get(k).or_else(|| pr.get(bs)).and_then(Value::as_i64).unwrap_or(0) as i32;
                    let (current, total) = (of("current", "min"), of("total", "max"));
                    if image.len() >= 0x40 {
                        image[0x30..0x34].copy_from_slice(&current.to_le_bytes());
                        image[0x34..0x38].copy_from_slice(&total.to_le_bytes());
                        // +0x38 is the counter's source object. Before that read (0x40b176) the HUD tests the ref
                        // with 0x1076c0, which counts it valid unless its index is -1 or its kind 0xFF: an all-zero
                        // ref is valid, so the HUD looked the source up (0x40b2cb), found nothing and showed no
                        // counter. The objective definition's own default there is the none ref.
                        put_ref(&mut image, 0x38, None);
                    }
                }
                if let Some(patrol) = state.get("patrol").and_then(Value::as_i64).filter(|_| image.len() >= OBJECTIVE_PATROL + 4) {
                    put_u32(&mut image, OBJECTIVE_PATROL, patrol as u32);
                }
                if let Some(directive) = state.get("directive").and_then(Value::as_u64).and_then(|d| u32::try_from(d).ok()) {
                    put_u32(&mut image, OBJECTIVE_DIRECTIVE, directive);
                }
                if let Some(c) = state.get("countdown").filter(|c| !c.is_null() && image.len() > OBJECTIVE_TIMER_SHOWN) {
                    put_objective_countdown(&mut image, c, ctx.stamp_tick);
                }
                if event {
                    // The same number the HUD has as the kind of patrol mission: with the notice of an event's end, its tier.
                    if let Some(tier) = state.get("tier").and_then(Value::as_u64) {
                        put_u32(&mut image, OBJECTIVE_PATROL, tier.min(3) as u32);
                    }
                    // What it counts is an object's own: the HUD has that object fill in the bar (56578 `0x40b45d`). One to
                    // capture gives how full it is and how many players hold it (`0x3e6c60`).
                    if let Some(object) = state.get("progressItem").filter(|r| !r.is_null()).and_then(map) {
                        put_ref(&mut image, 0x38, Some(object));
                    }
                }
                with_a(TAG_PLAYER_OBJECTIVE, image)
            }
            "object" => {
                if let Some(e) = expect(KIND_OBJECT) {
                    return e;
                }
                let usable = self.interactable || self.public_uses;
                let known: &[&str] = if usable { &["incarnation", "present", "place", "device", "interactable", "countdown", "objectTimer", "icon", "marker", "markerFaction", "markerNumber"] } else { &["incarnation", "present", "place", "device", "countdown", "objectTimer"] };
                self.note_fields_rows(kind, state, known, &["commands", "capturable"]);
                // D1_AH_SCRIPTS_INTERACTABLE: the placement's mission-interactable command, from
                // the script's own set_enabled_player_filter / set_disabled_player_filter / enable_all_players / clear.
                let mut placement: Option<(i8, Option<MappedRef>, u32)> = None;
                if usable {
                    if let Some(i) = state.get("interactable").filter(|i| !i.is_null()) {
                        // BullShcript's `enabled` is what it is for players no filter names: with a filter, the exclude form.
                        let mode = if i.get("enabled").and_then(Value::as_bool).unwrap_or(false) { 2 } else { 1 };
                        let stamp = i.get("used").and_then(|u| u.get("stamp")).and_then(Value::as_u64).unwrap_or(0) as u32;
                        match i.get("filter").filter(|f| !f.is_null()) {
                            Some(f) => match map(f) {
                                Some(f) => placement = Some((mode, Some(f), stamp)),
                                None => self.not_encoded(kind, "interactable (its filter is no row here)"),
                            },
                            None => placement = Some((mode, None, stamp)),
                        }
                    }
                }
                let mut image = base_a(TAG_OBJECT).unwrap_or_else(object_default);
                let incarnation = state.get("incarnation").and_then(Value::as_u64).unwrap_or(1) as u32;
                let present = state.get("present").and_then(Value::as_bool).unwrap_or(false);
                // The client makes an object only for a number above the last it took in (56578 0x123cf5). One that is told
                // something before any script made it (a door ordered open first) has none yet, or making it would be no news.
                let number = if present { incarnation.max(1) } else { incarnation };
                let same_object = u32_at(&image, 0) == Some(number);
                let (had_device, stood) = (has_device_command(&image), same_object && base_a(TAG_OBJECT).is_some_and(|i| i.get(8) == Some(&1)));
                put_u32(&mut image, 0, number);
                image[8] = u8::from(present);
                // Which of its places in content it stands at (56578 0x124af7), when the script says so (`set_object_place`).
                if let Some(place) = state.get("place").and_then(Value::as_u64).and_then(|p| u32::try_from(p).ok()) {
                    put_u32(&mut image, 4, place);
                }
                // With the row knobs a new object of the row begins at rest: the row is built on the one the client holds,
                // which still says what the last object was told.
                let rows = self.rows();
                if rows && present && !same_object {
                    drop_timer_commands(&mut image);
                }
                if present {
                    self.objects_up.insert(key, incarnation.max(1));
                } else {
                    self.objects_up.remove(&key);
                }
                // The object's own timer (`objective_timer` in the scripts), behind the countdown knob.
                let timer = state.get("objectTimer").filter(|t| !t.is_null() && self.object_countdown).map(|t| {
                    let prev = self.object_timers.get(&key).filter(|(i, _)| *i == incarnation).map(|(_, t)| *t);
                    let t = object_timer(t, prev, ctx.stamp_tick);
                    self.object_timers.insert(key, (incarnation, t));
                    t
                });
                // F41: a device's position. The step schedule's activation of the Breach props
                // (agr-b-activate-c.txt, from the 01.24 reference, JOIN210: the command that opens the
                // grey barrier) is one command in the block at `+0x20`: count 1 at
                // `+0x20`, the typed value `0x8080279A` at `+0x30`, and its three (i32, i32, f32)
                // channels at `+0x40`, each (1, 1, 1.0). The light-up sets o_breach_control and
                // o_breach_gating_lights to position 1 with BullShcript's stamp (`revision`) 1.
                // ⚠ Inferred beyond those values: each channel's first i32 carries the stamp, the
                // second the position as an integer, the float the position. `+4` is not a stamp but
                // which of the object's places it appears at (56578 0x124af7): the script's `place` above, else as served.
                // Outside the rows' activities only an object to carry has them: without its command the client never says who has it.
                let wanted = |c: &&Vec<Value>| !c.is_empty() && (rows || c.iter().any(|c| c.get("carry").is_some()));
                if let Some(cmds) = state.get("commands").and_then(Value::as_array).filter(wanted) {
                    // What the scripts add to an object: a device that is there at once, what makes it one to carry.
                    if !set_object_commands(&mut image, cmds) {
                        self.not_encoded(kind, "commands (the object image is too short)");
                    }
                } else if let Some((mode, filter, stamp)) = placement {
                    // Slot 0 the interactable, slot 1 the device command (at rest unless the script
                    // moved it).
                    let mut channels = DEVICE_AT_REST;
                    if let Some(d) = state.get("device") {
                        let revision = d.get("revision").and_then(Value::as_u64).unwrap_or(1) as u32;
                        channels[2] = (revision as i32, 0, d.get("position").and_then(Value::as_f64).unwrap_or(0.0) as f32);
                    }
                    if !set_interactable_commands(&mut image, mode, filter, stamp, channels) {
                        return Encoded::Unsupported("the object image is too short for its command list".into());
                    }
                    let (kind, shown) = (state.get("icon").and_then(Value::as_i64), state.get("marker").and_then(Value::as_bool));
                    if kind.is_some() || shown.is_some() {
                        let faction = state.get("markerFaction").and_then(Value::as_u64).unwrap_or(u64::from(NONE_HASH)) as u32;
                        let number = state.get("markerNumber").and_then(Value::as_i64).unwrap_or(-1) as i32;
                        set_marker(&mut image, shown.unwrap_or(true), kind.unwrap_or(-1) as i8, faction, number);
                    }
                    if let Some(f) = filter {
                        let filter_key = RowKey { group: f.group, kind: f.kind, index: f.index };
                        self.placements.insert(key, filter_key);
                        self.note_placement(key, filter_key);
                    } else {
                        self.placements.remove(&key);
                        // Once per arming, like the filters' line: a device move writes the row again.
                        if self.placements_logged.insert((key, RowKey { group: stamp, kind: mode as u8, index: 0 })) {
                            tracing::info!("⭐ script bridge: placement {key} {} for everyone (stamp {stamp})", if mode == 2 { "interactable" } else { "off" });
                        }
                    }
                } else if let Some(d) = state.get("device") {
                    let position = d.get("position").and_then(Value::as_f64).unwrap_or(0.0);
                    let revision = d.get("revision").and_then(Value::as_u64).unwrap_or(1) as u32;
                    if image.len() >= DEVICE_COMMAND_END {
                        // 8 November (F52's reading of the live 2017 capture with its own layout):
                        // the live host's set_device_position(1) on o_breach_control and the gating
                        // lights changed only channel 2 (the position), to (1, 0, 1.0); the others
                        // stayed at rest (0, 0, 1.0), (0, 0, 0). The 01.24 reference's (1, 1, 1.0)
                        // on every channel also set `b`, which makes the client snap the device
                        // instead of animating it (0x5d33a0).
                        let mut channels = DEVICE_AT_REST;
                        channels[2] = (revision as i32, 0, position as f32);
                        set_device_command(&mut image, channels);
                    }
                } else if let Some((cd, seconds)) = state.get("countdown").filter(|c| !c.is_null() && self.object_countdown).and_then(|c| c.get("seconds").and_then(Value::as_f64).map(|s| (c, s))) {
                    // A countdown (#1343, TAG_COUNTDOWN_COMMAND): one command, 0x808027E9 at +0x30, its payload at
                    // +0x40 (set_countdown_command), in the host's udt 5 stamp ticks (script_bridge::TICK_HZ).
                    let start = cd.get("startTick").and_then(Value::as_u64).map_or(ctx.stamp_tick, |t| t as u32);
                    let stopped = cd.get("stopped").filter(|s| !s.is_null()).map(|s| s.get("elapsed").and_then(Value::as_f64).unwrap_or(0.0));
                    set_countdown_command(&mut image, seconds, start, stopped);
                } else if timer.is_none() && object_empty_command() && image.len() >= 0x34 && u32_at(&image, 0x20) == Some(0) {
                    // F52 (A/B, D1_AH_OBJECT_EMPTY_COMMAND=1): every Breach object the live host sent
                    // (the seven tripwires among them, 581 s) had one command of no type: count 1
                    // at +0x20, tag 0xFFFFFFFF at +0x30. Ours had none, and the tripwires drew no
                    // beam. ⚠ Read with the 56578 schema from a 51539 capture: the layout is
                    // inferred, so this stays a lab experiment until a run shows the beams.
                    put_u32(&mut image, 0x20, 1);
                    put_u32(&mut image, 0x30, u32::MAX);
                }
                let mut wire = self.devices.get(&key).copied().unwrap_or_default();
                if present && !stood {
                    wire.made = ctx.stamp_tick;
                }
                let said = state.get("device").is_some_and(|d| !d.is_null())
                    || state.get("commands").and_then(Value::as_array).is_some_and(|c| rows && c.iter().any(|c| c.get("device").is_some()));
                if said && (present || !rows) || rows && present && !same_object {
                    let before = wire.b;
                    map_device_commands(&mut image, |(a, b, v)| {
                        wire = if said { wire.told(incarnation, a, v, b != 0) } else { wire.told(incarnation, 0, 0.0, false) };
                        wire.channel()
                    });
                    // The client is at the place of the first command it ever gets at once: its own count of `b` begins below 0
                    // (`0x5d33a0`). The live hosts told a device to stand at rest as they made it; one that is first ordered
                    // after it was made is told so now, and its order goes out after it ([`Self::device_rests`]).
                    if self.device_rest && present && !had_device && wire.b == before && ctx.stamp_tick > wire.made + MADE_WITH {
                        wire.rest_until = ctx.stamp_tick + REST_TICKS;
                    }
                    if ctx.stamp_tick < wire.rest_until {
                        map_device_commands(&mut image, |_| DEVICE_AT_REST[2]);
                    }
                } else if wire.a > 0 {
                    map_device_commands(&mut image, |_| wire.channel());
                }
                self.devices.insert(key, wire);
                if let Some(t) = timer {
                    if !push_timer_command(&mut image, t) {
                        self.not_encoded(kind, "objectTimer (the command list is full)");
                    }
                }
                if let Some(zone) = state.get("capturable").filter(|z| !z.is_null() && present) {
                    if !push_zone_command(&mut image, zone) {
                        self.not_encoded(kind, "capturable (the command list is full)");
                    }
                }
                with_a(TAG_OBJECT, image)
            }
            // `objective.reset()` in the scripts: a task's options that were used up can be used again once its byte changes
            // (`+0`, one byte a task); `+0x18` counts the resets.
            "objective" if self.squad_generation => {
                if let Some(e) = expect(KIND_OBJECTIVE) {
                    return e;
                }
                self.note_fields(kind, state, &["slots", "unk1"]);
                let mut image = base_a(TAG_OBJECTIVE).filter(|i| i.len() == OBJECTIVE_SIZE).unwrap_or_else(|| vec![0; OBJECTIVE_SIZE]);
                for (i, v) in state.get("slots").and_then(Value::as_array).into_iter().flatten().take(0x18).enumerate() {
                    if let Some(v) = v.as_i64() {
                        image[i] = v as u8;
                    }
                }
                if let Some(n) = state.get("unk1").and_then(Value::as_i64) {
                    put_u32(&mut image, 0x18, n as u32);
                }
                with_a(TAG_OBJECTIVE, image)
            }
            "scoreboard" => {
                if let Some(e) = expect(KIND_SCOREBOARD) {
                    return e;
                }
                self.note_fields(kind, state, &["players", "global", "teams", "notifications"]);
                let Some(mut image) = base_a(TAG_SCOREBOARD) else {
                    return Encoded::Unsupported(
                        "the scoreboard needs its served image (player identity, rewards) in the world's list".into(),
                    );
                };
                for (what, list) in [("global", "global"), ("teams", "teams"), ("notifications", "notifications")] {
                    if state.get(list).and_then(Value::as_array).is_some_and(|a| !a.is_empty()) {
                        self.not_encoded(kind, what);
                    }
                }
                let players = state.get("players").and_then(Value::as_array).cloned().unwrap_or_default();
                if players.len() > 1 {
                    self.not_encoded(kind, "players[1..] (only player row 0's layout is known)");
                }
                if let Some(stats) = players.first().and_then(|p| p.get("stats")).and_then(Value::as_array) {
                    for s in stats {
                        let (Some(hash), Some(value)) = (
                            s.get("nameHash").and_then(Value::as_u64),
                            s.get("value").and_then(Value::as_f64),
                        ) else {
                            continue;
                        };
                        match self.scoreboard_columns.iter().position(|c| u64::from(*c) == hash) {
                            Some(col) if 0x20 + 4 * col + 4 <= image.len() => {
                                let at = 0x20 + 4 * col;
                                image[at..at + 4].copy_from_slice(&(value as f32).to_le_bytes());
                            }
                            _ => self.not_encoded(kind, &format!("stat {hash:#010x} (no column)")),
                        }
                    }
                }
                with_a(TAG_SCOREBOARD, image)
            }
            "sequence" => {
                if let Some(e) = expect(KIND_SEQUENCE) {
                    return e;
                }
                self.note_fields(kind, state, &["playing", "target", "pairs"]);
                let mut image = base_a(TAG_SEQUENCE).unwrap_or_else(sequence_default);
                // The `+8` list: how many switches the sequence has, then a word for each.
                match state.get("pairs").and_then(Value::as_array).filter(|a| !a.is_empty()) {
                    None => {}
                    Some(pairs) => match switch_masks(pairs) {
                        Some(masks) => {
                            put_u32(&mut image, 8, masks.len() as u32);
                            for (i, mask) in masks.into_iter().enumerate() {
                                put_u32(&mut image, 0xC + 4 * i, mask);
                            }
                        }
                        None => self.not_encoded(kind, "pairs (the +8 list's elements are mapped for switch masks only)"),
                    },
                }
                if let Some(p) = state.get("playing").filter(|p| !p.is_null()) {
                    // +4 is a step: a new value other than 0xFF re-evaluates (plays) the sequence;
                    // +0 is its start in host ticks (the udt 5 stamp the sidecar copies).
                    let id = p.get("id").and_then(Value::as_u64).unwrap_or(1);
                    let step = (id % 0xFF) as u8;
                    let at = (p.get("startedAt").and_then(Value::as_u64).unwrap_or(u64::from(ctx.stamp_tick)) as u32) & 0x7FFF_FFFF;
                    // A change while it plays (its switch, its target) is not a new play: the original keeps both start and step.
                    let same_play = image[4] != 0xFF && u32_at(&image, 0) == Some(at);
                    if !same_play {
                        image[4] = if step == image[4] { step.wrapping_add(1) % 0xFF } else { step };
                    }
                    put_u32(&mut image, 0, at);
                } else {
                    // Stopped (or never played): the live host put it back to no step at no time.
                    put_u32(&mut image, 0, u32::MAX);
                    image[4] = 0xFF;
                }
                if let Some(t) = state.get("target") {
                    put_ref(&mut image, 0x18, map(t));
                }
                with_a(TAG_SEQUENCE, image)
            }
            "actor" => {
                if let Some(e) = expect(KIND_ACTOR) {
                    return e;
                }
                let known = ["placed", "incarnation", "commandScript", "enabled", "dispose", "placement"];
                self.note_fields_rows(kind, state, &known, &["kill", "behaviour", "drop", "events", SPAWN_MODE]);
                let placed = state.get("placed").and_then(Value::as_bool).unwrap_or(false);
                let incarnation = state.get("incarnation").and_then(Value::as_u64).unwrap_or(1).clamp(1, 0x7FFF_FFFF) as u32;
                let held = self.hold(key, state);
                let mut wire = None;
                if self.leaves() && (placed || self.actors.contains_key(&key)) {
                    let quiet = !held;
                    let killed = state.get("kill").and_then(|k| k.get("epoch")).and_then(Value::as_u64).unwrap_or(0);
                    let w = self.actors.entry(key).or_insert(ActorWire { generation: incarnation, policy: 0, up: placed, incarnation, killed, quiet });
                    w.quiet &= !held;
                    w.step(placed, incarnation, killed);
                    wire = Some(*w).filter(|w| !w.quiet);
                }
                if !placed && wire.is_none() {
                    // Not placed: the client's own default, as an unplaced member is served.
                    return Encoded::Row(base.map_or(Row { has_a: true, has_b: false, a: None, b: None }, Row::defaulted));
                }
                let mut image = base_a(TAG_ACTOR).unwrap_or_else(actor_default);
                put_u32(&mut image, 0, wire.map_or(incarnation, |w| w.generation));
                if let Some(w) = wire {
                    // Four names, each with a count, that nobody writes: none of them is the empty name, not zero.
                    for at in [0x08, 0x10, 0x18, 0x20] {
                        if u32_at(&image, at) == Some(0) {
                            put_u32(&mut image, at, NONE_HASH);
                        }
                    }
                    image[4] = w.policy as u8;
                    if held {
                        image[5] = spawn_mode(state);
                    }
                    image[6] = u8::from(w.up);
                    // What it carries, while it stands: how many squads (their references stay when it is gone) and the drop's number.
                    let drop = state.get("drop").filter(|d| w.up && !d.is_null() && held);
                    let squads: Vec<MappedRef> = drop
                        .and_then(|d| d.get("squads"))
                        .and_then(Value::as_array)
                        .map(|a| a.iter().filter_map(map).take(ACTOR_DROP_SQUADS).collect())
                        .unwrap_or_default();
                    let id = drop.and_then(|d| d.get("id")).and_then(Value::as_u64).unwrap_or(0).min(0x7FFF_FFFF) as u32;
                    if held {
                        put_u32(&mut image, ACTOR_DROP, squads.len() as u32);
                        put_u32(&mut image, ACTOR_DROP_ID, if squads.is_empty() { 0 } else { id });
                    }
                    for (i, r) in squads.iter().enumerate() {
                        put_ref(&mut image, ACTOR_DROP + 4 + 8 * i, Some(*r));
                    }
                    if !w.up {
                        // Gone: no orders either (a cookie with no atoms).
                        image[ACTOR_SCRIPT..ACTOR_ATOMS + ACTOR_MAX_ATOMS * ACTOR_ATOM_SIZE].fill(0);
                        return with_a(TAG_ACTOR, image);
                    }
                }
                // The member A as build 56578 applies it (0x1bcd60), each written only when the script names it (else the
                // served image keeps its value): +6 enabled (switched off, the member lets go of its unit through
                // 0x1bcae0, which erases the unit only when its object is marked in the set at 0x267fe58, test at
                // 0x1bcbe6); +4 what a new incarnation does with
                // the old unit (0x1bea00: 0 erase, 1 kill, -1 keep); +0x50/+0x58 a path and a marker the NEW unit is
                // put at (copied only while the member has no unit, applied once by the per-frame 0x1bcf40), else
                // the none reference and -1.
                if let Some(on) = state.get("enabled").and_then(Value::as_bool) {
                    image[6] = u8::from(on);
                }
                if let Some(d) = state.get("dispose").and_then(Value::as_str) {
                    image[4] = match d {
                        "erase" => 0,
                        "kill" => 1,
                        _ => 0xFF,
                    };
                }
                if let Some(p) = state.get("placement") {
                    // `placement: null` clears it to the none reference and -1.
                    let place_path = p.get("path").and_then(map);
                    put_ref(&mut image, 0x50, place_path);
                    let place_marker = p.get("marker").and_then(Value::as_i64);
                    put_u32(&mut image, 0x58, place_path.and(place_marker).map_or(u32::MAX, |m| m as u32));
                }
                if let Some(l) = state.get("events").and_then(Value::as_array).filter(|_| self.rows()) {
                    for i in 0..ACTOR_MAX_EVENTS {
                        let of = |k: &str| l.get(i).and_then(|e| e.get(k)).and_then(Value::as_u64);
                        put_u32(&mut image, ACTOR_EVENTS + 8 * i, of("name").map_or(NONE_HASH, |n| n as u32));
                        put_u32(&mut image, ACTOR_EVENTS + 8 * i + 4, of("count").unwrap_or(0).min(0x7FFF_FFFF) as u32);
                    }
                }
                if let Some(b) = state.get("behaviour").filter(|b| !b.is_null()) {
                    if self.rows() {
                        put_behaviour(&mut image, b);
                    } else if self.rows_wanted.0 && b.get("channels").and_then(Value::as_array).is_some_and(|c| !c.is_empty()) {
                        // Outside the row knobs' activities: only what a channel needs to be taken (a Vex gate's glow).
                        let incarnation = b.get("incarnation").and_then(Value::as_u64).unwrap_or(0);
                        put_u32(&mut image, ACTOR_BEHAVIOUR, incarnation.min(0x7FFF_FFFF) as u32);
                        put_channels(&mut image, b);
                    }
                }
                if let Some(cs) = state.get("commandScript").filter(|c| !c.is_null()) {
                    match command_script(cs, map) {
                        Ok((cookie, pc, atoms)) => {
                            put_u32(&mut image, ACTOR_SCRIPT, cookie & 0x7FFF_FFFF);
                            put_u32(&mut image, ACTOR_SCRIPT + 4, pc);
                            put_u32(&mut image, ACTOR_SCRIPT + 8, atoms.len() as u32);
                            image[ACTOR_ATOMS..ACTOR_ATOMS + ACTOR_MAX_ATOMS * ACTOR_ATOM_SIZE].fill(0);
                            for (i, atom) in atoms.iter().enumerate() {
                                let at = ACTOR_ATOMS + i * ACTOR_ATOM_SIZE;
                                image[at..at + ACTOR_ATOM_SIZE].copy_from_slice(atom);
                            }
                        }
                        Err(why) => self.not_encoded(kind, &format!("commandScript ({why})")),
                    }
                }
                with_a(TAG_ACTOR, image)
            }
            "machine" => {
                if let Some(e) = expect(KIND_MACHINE) {
                    return e;
                }
                self.note_fields(kind, state, &["performance", "cues"]);
                let mut image = base_a(TAG_MACHINE).unwrap_or_else(|| vec![0; 48]);
                // `0x2873c0` reads no performance while the cue is the empty hash.
                match state.get("performance").filter(|p| !p.is_null()) {
                    Some(p) => {
                        put_u32(&mut image, 0, p.get("name").and_then(Value::as_u64).unwrap_or(u64::from(NONE_HASH)) as u32);
                        // +4: the performance's override hash, when the script names one; the none hash otherwise
                        // (#1340). Layout from build 56578's descriptor (performance 0x80800538 inside the machine
                        // value 0x80800556: +0 cue, +4 override, +8 generation; the initial state reads
                        // none/none/0). The value comes from the script, never from here: in the private live
                        // Prison of Elders captures (Xbox 360 build 51539; levels 28, 32 and 34) every boss
                        // machine's performance went out as {cue, 0x9CD3EB24, 1} in the tick its boss was placed,
                        // read by hand with that layout. A test target only.
                        put_u32(&mut image, 4, p.get("override").and_then(Value::as_u64).map_or(NONE_HASH, |o| o as u32));
                        put_u32(&mut image, 8, p.get("generation").and_then(Value::as_u64).unwrap_or(0) as u32);
                    }
                    None => {
                        put_u32(&mut image, 0, NONE_HASH);
                        put_u32(&mut image, 4, NONE_HASH);
                        put_u32(&mut image, 8, 0);
                    }
                }
                // +0xC: how many cues, then for each the performance it is for and its own name (0x80800556's list, at most
                // MACHINE_CUES of two u32). A cue that names no performance is for the one that runs.
                let running = u32_at(&image, 0).unwrap_or(NONE_HASH);
                let cues: Vec<(u32, u32)> = state
                    .get("cues")
                    .and_then(Value::as_array)
                    .into_iter()
                    .flatten()
                    .filter_map(|c| match c.as_u64() {
                        Some(name) => Some((running, name as u32)),
                        None => Some((c.get("performance")?.as_u64()? as u32, c.get("name")?.as_u64()? as u32)),
                    })
                    .collect();
                if self.rows() {
                    let last = &cues[cues.len().saturating_sub(MACHINE_CUES)..];
                    put_u32(&mut image, 0xC, last.len() as u32);
                    for i in 0..MACHINE_CUES {
                        let (of, name) = last.get(i).copied().unwrap_or_default();
                        put_u32(&mut image, 0x10 + 8 * i, of);
                        put_u32(&mut image, 0x14 + 8 * i, name);
                    }
                } else if !cues.is_empty() {
                    self.not_encoded(kind, "cues (the +0xC list goes out with the row knobs only)");
                }
                with_a(TAG_MACHINE, image)
            }
            "triggerGroup" => {
                if let Some(e) = expect(KIND_TRIGGER_GROUP) {
                    return e;
                }
                // The volume goes out wherever the row settings are wanted, in any activity: a zone without it switches nothing.
                let binds = self.rows_wanted.0 || self.rows_wanted.1;
                self.note_fields(kind, state, if binds { &["state", "volume"] } else { &["state"] });
                let v = state.get("state").and_then(Value::as_i64).unwrap_or(-1);
                if !(-1..=2).contains(&v) {
                    return Encoded::Unsupported(format!("trigger group state {v} does not fit the 2-bit field (-1..2)"));
                }
                let mut image = base_a(TAG_TRIGGER_GROUP).unwrap_or_else(|| {
                    let mut b = vec![0u8; 12];
                    put_ref(&mut b, 0, None);
                    b
                });
                // The volume the script bound to the group: the row's content names none.
                if let Some(volume) = state.get("volume").filter(|v| binds && !v.is_null()).and_then(map) {
                    put_ref(&mut image, 0, Some(volume));
                }
                image[8] = v as i8 as u8;
                with_a(TAG_TRIGGER_GROUP, image)
            }
            // These two go out wherever the setting is wanted, in any activity, like a trigger group's volume: only the script
            // of a hop-on writes them, and without them the effect is on nobody.
            "objectFilter" if self.effects() && !flags_only(state) => {
                if let Some(e) = expect(KIND_OBJECT_FILTER) {
                    return e;
                }
                self.note_fields(kind, state, &["predicates"]);
                match predicates_image(state, map) {
                    Ok(image) => with_a(TAG_OBJECT_FILTER, image),
                    Err(why) => Encoded::Unsupported(why),
                }
            }
            "hopOn" if self.effects() => {
                if let Some(e) = expect(KIND_HOP_ON) {
                    return e;
                }
                self.note_fields(kind, state, &["filter", "players", "once", "trigger"]);
                with_a(TAG_HOP_ON, hop_on_image(state, map))
            }
            "ghostLink" if self.effects() => {
                if let Some(e) = expect(KIND_GHOST_LINK) {
                    return e;
                }
                self.note_fields(kind, state, &["enabled", "epoch"]);
                let mut image = vec![0u8; 8];
                put_u32(&mut image, 0, state.get("epoch").and_then(Value::as_i64).unwrap_or(0) as i32 as u32);
                image[4] = u8::from(state.get("enabled").and_then(Value::as_bool).unwrap_or(false));
                with_a(TAG_GHOST_LINK, image)
            }
            "music" if music_rows_knob() => {
                if let Some(e) = expect(KIND_MUSIC) {
                    return e;
                }
                self.note_fields(kind, state, &["sections"]);
                with_a(TAG_MUSIC, music_image(state.get("sections").and_then(Value::as_u64).unwrap_or(0) as u32))
            }
            // In a public area only one that names a filter: the scripts watch a single player there (`D1_AH_SCRIPTS_HOP_ONS`'
            // list of activities has no area in it).
            "safeZone" | "playerMonitor" if self.hop_ons || self.public_area && self.effects() && state.get("filter").is_some_and(|f| !f.is_null()) => {
                if let Some(e) = expect(if kind == "safeZone" { KIND_SAFE_ZONE } else { KIND_PLAYER_MONITOR }) {
                    return e;
                }
                self.note_fields(kind, state, &["filter"]);
                let filter = state.get("filter").filter(|f| !f.is_null()).and_then(map);
                let mut image = vec![0u8; 12];
                image[8] = u8::from(filter.is_some());
                put_ref(&mut image, 0, filter);
                with_a(TAG_ZONE, image)
            }
            "timer" if self.hop_ons => {
                if let Some(e) = expect(KIND_TIMER) {
                    return e;
                }
                self.note_fields(kind, state, &["running"]);
                with_a(TAG_TIMER, timer_image(state, ctx.stamp_tick))
            }
            "objectFilter" if self.interactable => {
                if let Some(e) = expect(KIND_OBJECT_FILTER) {
                    return e;
                }
                self.note_fields(kind, state, &["predicates"]);
                let predicates = state.get("predicates").and_then(Value::as_array).map(Vec::as_slice).unwrap_or(&[]);
                let mut flags = Vec::new();
                for p in predicates {
                    match (p.get("kind").and_then(Value::as_str), p.get("flagNameHash").and_then(Value::as_u64)) {
                        (Some("playersWithActivityFlag"), Some(h)) => flags.push(h as u32),
                        (other, _) => {
                            return Encoded::Unsupported(format!(
                                "object filter predicate {other:?} has no 56578 encoding (only playersWithActivityFlag)"
                            ))
                        }
                    }
                }
                let Some(image) = filter_image(&flags) else {
                    return Encoded::Unsupported(format!("{} predicates; the filter holds {FILTER_CAPACITY}", flags.len()));
                };
                self.filter_flags.insert(key, flags);
                let placed: Vec<RowKey> = self.placements.iter().filter(|(_, f)| **f == key).map(|(o, _)| *o).collect();
                for o in placed {
                    self.note_placement(o, key);
                }
                with_a(TAG_OBJECT_FILTER, image)
            }
            "hardWipeGlobals" => {
                if let Some(e) = expect(KIND_HARD_WIPE) {
                    return e;
                }
                self.note_fields(kind, state, &["enabled"]);
                let enabled = state.get("enabled").and_then(Value::as_bool).unwrap_or(false);
                let mut image = base_a(TAG_HARD_WIPE).unwrap_or_else(|| vec![0; HARD_WIPE_SIZE]);
                image.resize(HARD_WIPE_SIZE, 0);
                // `+1` goes with `+0` where the zone holds, as the live host had it in a raid; the client reads it for a player who
                // is outside of the phase's bubble (`0x3d6340`).
                set_hard_wipe(&mut image, enabled, enabled && self.zones_hold(), None);
                with_a(TAG_HARD_WIPE, image)
            }
            "timer" | "objectFilter" => Encoded::Unsupported(format!(
                "{kind}: the 56578 layout is known (row_encoders::ROW_LAYOUTS) but not which field the script's state is"
            )),
            "objectiveTask" => {
                if let Some(e) = expect(KIND_OBJECTIVE_TASK) {
                    return e;
                }
                self.note_fields(kind, state, &["count"]);
                let n = state.get("count").and_then(Value::as_u64).unwrap_or(0).min(0x7FFF_FFFF) as u32;
                let mut image = base_a(TAG_OBJECTIVE_TASK).unwrap_or_else(|| vec![0; 4]);
                image.resize(4, 0);
                put_u32(&mut image, 0, n);
                with_a(TAG_OBJECTIVE_TASK, image)
            }
            "passenger" => {
                if let Some(e) = expect(KIND_PASSENGER) {
                    return e;
                }
                // +0 a generation, +4 the passenger (a named member). Build 56578: 0x408830 hands
                // that member the definition's vehicle member when the state arrives; 0x408b80 seats it in the
                // vehicle at the definition's socket once both exist, and on a new generation with another
                // passenger, or none, takes the old one out first (0x408fd0): the drop.
                self.note_fields(kind, state, &["generation", "passenger"]);
                let mut image = base_a(TAG_PASSENGER).unwrap_or_else(|| vec![0u8; 12]);
                image.resize(12, 0);
                let generation = state.get("generation").and_then(Value::as_u64).unwrap_or(1).clamp(1, 0x7FFF_FFFF);
                put_u32(&mut image, 0, generation as u32);
                put_ref(&mut image, 4, state.get("passenger").filter(|p| !p.is_null()).and_then(map));
                with_a(TAG_PASSENGER, image)
            }
            "device" if self.device_rows => {
                if let Some(e) = expect(KIND_DEVICE) {
                    return e;
                }
                self.note_fields(kind, state, &["position", "revision", "snap"]);
                // A command is channel 0's new value with its counter raised (the scripts' stamp), snapped only when
                // the script says so; channels 1 (the power, 56578 `0x4041a6`) and 2 stay zero. Nothing is sent before the first
                // command.
                let mut image = vec![0u8; 24];
                let position = state.get("position").and_then(Value::as_f64).unwrap_or(0.0) as f32;
                let revision = state.get("revision").and_then(Value::as_i64).unwrap_or(1).min(i64::from(i16::MAX)) as i32;
                let wire = self.devices.entry(key).or_default();
                *wire = wire.told(0, revision, position, false);
                self.tell_device(&key, &mut image);
                image[6] = u8::from(state.get("snap").and_then(Value::as_bool).unwrap_or(false));
                with_a(TAG_DEVICE_ROW, image)
            }
            "loot" if self.loot_rows || self.patrol_loot => {
                if let Some(e) = expect(KIND_LOOT) {
                    return e;
                }
                self.note_fields(kind, state, &["enabled", "epoch"]);
                let mut image = vec![0u8; 16];
                image[0] = u8::from(state.get("enabled").and_then(Value::as_bool).unwrap_or(false));
                put_ref(&mut image, 4, None);
                put_u32(&mut image, 12, state.get("epoch").and_then(Value::as_i64).unwrap_or(0) as u32);
                with_a(TAG_LOOT, image)
            }
            other => Encoded::Unsupported(format!("no 56578 field map for {other} rows yet")),
        }
    }
}

/// A sequence's switches as its script set them (`set_switch_mask`, a pair with the empty name as its value): a word for each,
/// the options that are on as bits. `None` for a state by name, and for more switches than the row holds.
fn switch_masks(pairs: &[Value]) -> Option<Vec<u32>> {
    let mask = |p: &Value| {
        let word = |k: &str| p.get(k).and_then(Value::as_u64).and_then(|v| u32::try_from(v).ok());
        word("name").filter(|_| word("value") == Some(NONE_HASH))
    };
    pairs.iter().map(mask).collect::<Option<Vec<u32>>>().filter(|m| m.len() <= SEQUENCE_SWITCHES)
}

/// Whether a filter's predicates are all "players holding an activity flag" (or there are none): those keep their own path.
fn flags_only(state: &Value) -> bool {
    state.get("predicates").and_then(Value::as_array).is_none_or(|a| {
        !a.is_empty() && a.iter().all(|p| p.get("kind").and_then(Value::as_str) == Some("playersWithActivityFlag"))
    })
}

/// An object filter's image (`0x80800750`) from the script's predicates, in their order (the client applies them one after
/// the other). A `slotObject` names a row of any type; the row's own type says which predicate that is.
fn predicates_image(state: &Value, map: &dyn Fn(&Value) -> Option<MappedRef>) -> Result<Vec<u8>, String> {
    let list = state.get("predicates").and_then(Value::as_array).map(Vec::as_slice).unwrap_or(&[]);
    if list.len() > FILTER_CAPACITY {
        return Err(format!("{} predicates; the filter holds {FILTER_CAPACITY}", list.len()));
    }
    let mut image = vec![0u8; 400];
    put_u32(&mut image, 0, list.len() as u32);
    for (i, p) in list.iter().enumerate() {
        let at = FILTER_FIRST + FILTER_STRIDE * i;
        let what = p.get("kind").and_then(Value::as_str).unwrap_or("");
        let subject = p.get("item").and_then(map);
        let tag = match (what, subject.map(|s| s.kind)) {
            ("playersWithActivityFlag", _) => TAG_FLAG_PREDICATE,
            ("allPlayers", _) => TAG_PREDICATE_PLAYERS,
            ("player", Some(KIND_PLAYER_BUNDLE)) => TAG_PREDICATE_PLAYER,
            ("status", _) => TAG_PREDICATE_STATUS,
            ("squadMembers", Some(KIND_SQUAD)) | ("slotObject", Some(KIND_SQUAD)) => TAG_PREDICATE_SQUAD,
            ("slotObject", Some(KIND_ACTOR)) => TAG_PREDICATE_MEMBER,
            ("slotObject", Some(KIND_OBJECT)) => TAG_PREDICATE_OBJECT,
            ("slotObject", Some(KIND_VOLUME)) | ("volume", Some(KIND_VOLUME)) => TAG_PREDICATE_VOLUME,
            (w, k) => return Err(format!("object filter predicate {w:?} on a type {k:?} row has no 56578 encoding")),
        };
        put_u32(&mut image, at, tag);
        let remove = p.get("remove").and_then(Value::as_bool).unwrap_or(false);
        match tag {
            TAG_FLAG_PREDICATE => {
                let hash = p.get("flagNameHash").and_then(Value::as_u64).ok_or("a flag predicate with no flag")?;
                put_u32(&mut image, at + 0x14, hash as u32);
            }
            TAG_PREDICATE_STATUS => {
                let hash = p.get("statusNameHash").and_then(Value::as_u64).ok_or("a status predicate with no name")?;
                put_u32(&mut image, at + 0x14, hash as u32);
            }
            TAG_PREDICATE_PLAYERS => {}
            TAG_PREDICATE_VOLUME => {
                // "remove" a volume keeps what is inside it: take out (1) whatever is inside == false. `inside` takes out
                // what is in it instead (who has cover from a blast).
                image[at + 0x11] = u8::from(!remove || p.get("inside").and_then(Value::as_bool).unwrap_or(false));
                put_ref(&mut image, at + 0x14, subject);
            }
            _ => put_ref(&mut image, at + 0x14, subject),
        }
        image[at + 0x10] = u8::from(remove);
    }
    Ok(image)
}

/// A hop-on row's image: the filter it reads, or every player, or whoever stands in a volume, or nothing.
fn hop_on_image(state: &Value, map: &dyn Fn(&Value) -> Option<MappedRef>) -> Vec<u8> {
    let mut image = vec![0u8; HOP_ON_LEN];
    image[0] = u8::from(state.get("once").and_then(Value::as_bool).unwrap_or(false));
    put_u32(&mut image, 4, state.get("trigger").and_then(Value::as_i64).unwrap_or(0) as i32 as u32);
    put_ref(&mut image, 8, state.get("filter").filter(|f| !f.is_null()).and_then(map));
    if state.get("players").and_then(Value::as_bool).unwrap_or(false) {
        put_u32(&mut image, 0x10, TAG_HOP_ON_SET);
        put_u32(&mut image, 0x20, TAG_HOP_ON_PLAYERS);
    } else if let Some(volume) = state.get("volume").filter(|v| !v.is_null()).and_then(map) {
        put_u32(&mut image, 0x10, TAG_HOP_ON_SET);
        put_u32(&mut image, 0x20, TAG_HOP_ON_VOLUME);
        put_ref(&mut image, 0x30, Some(volume));
    } else {
        put_u32(&mut image, 0x10, u32::MAX);
    }
    image
}

/// A timer row's image (`0x80800725`): the clock struct `0x80800AB3` (running, min, max, offset, base, start, rate in udt 5
/// stamp ticks), then whether it draws a bar.
fn timer_image(state: &Value, stamp: u32) -> Vec<u8> {
    let mut image = vec![0u8; 36];
    let Some(r) = state.get("running").filter(|r| !r.is_null()) else { return image };
    let ticks = (r.get("seconds").and_then(Value::as_f64).unwrap_or(0.0) * f64::from(crate::script_bridge::TICK_HZ)).round().max(0.0) as u32;
    image[0] = 1;
    put_u32(&mut image, 8, ticks);
    put_u32(&mut image, 16, ticks);
    put_u32(&mut image, 20, r.get("startedAt").and_then(Value::as_u64).map_or(stamp, |t| t as u32));
    image[24..28].copy_from_slice(&(r.get("rate").and_then(Value::as_f64).unwrap_or(1.0) as f32).to_le_bytes());
    image[28] = u8::from(r.get("progressBar").and_then(Value::as_bool).unwrap_or(false));
    image
}

/// `D1_AH_OBJECTIVE_INCOMING_MODE`: unset or empty is 1 (today's behaviour), `2` is 2; any other
/// value warns once (here, at read time) and counts as unset.
fn objective_incoming_mode_from(v: Option<&str>) -> u8 {
    match v.map(str::trim) {
        None | Some("") | Some("1") => 1,
        Some("2") => 2,
        Some(other) => {
            tracing::warn!("D1_AH_OBJECTIVE_INCOMING_MODE={other:?} is not 2; ignored");
            1
        }
    }
}

/// `D1_AH_SQUAD_UNPLACED_EXPLICIT=1`: unplaced squads go out explicitly, as the live host's did.
fn squad_unplaced_explicit() -> bool {
    static ON: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    *ON.get_or_init(|| std::env::var("D1_AH_SQUAD_UNPLACED_EXPLICIT").is_ok_and(|v| v.trim() == "1"))
}

/// The live host's unplaced squad value (A Guardian Rises' hangar squad 7 at 866 s, read with
/// `d1-srcp.py values --kind 1 --tag 0x8080071E`): refs absent at +0x08/+0x50/+0x58, hashes absent
/// at +0x4C/+0x78, +0x60 = 1, tasks -1. The objective and the cell count are the caller's.
fn squad_unplaced_live() -> Vec<u8> {
    let mut b = vec![0u8; 124];
    for at in [0x00, 0x08, 0x50, 0x58] {
        put_ref(&mut b, at, None);
    }
    for at in [0x4C, 0x78] {
        put_u32(&mut b, at, NONE_HASH);
    }
    put_u32(&mut b, 0x60, 1);
    put_u32(&mut b, 0x68, u32::MAX);
    put_u32(&mut b, 0x6C, u32::MAX);
    b
}

/// `D1_AH_OBJECT_EMPTY_COMMAND=1` (F52 experiment): objects without a device go out with one
/// untyped command, as the live host's did.
fn object_empty_command() -> bool {
    static ON: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    *ON.get_or_init(|| std::env::var("D1_AH_OBJECT_EMPTY_COMMAND").is_ok_and(|v| v.trim() == "1"))
}

fn image_with_cinematic(image: &mut [u8], counter: u32, playing: bool, ctx: EncodeContext) -> Vec<u8> {
    // Live: every play's start was the host's frame stamp minus one (The Speaker 0xC7 at 200).
    // Ours is the stamp when the change is encoded, which goes out at the next frame.
    put_u32(image, 0, if playing { ctx.stamp_tick.saturating_sub(1) } else { 0 });
    put_u32(image, 4, counter);
    image[8] = u8::from(playing);
    image.to_vec()
}

/// A cinematic value with no object and no filter (`+0xC` none ref, `+0x14 = -1` bypass), the
/// shape the cinematic-start note found reaches start.
fn cinematic_default() -> Vec<u8> {
    let mut b = vec![0u8; 0xD4];
    put_u32(&mut b, 4, 1);
    put_ref(&mut b, 0xC, None);
    b[0x14] = 0xFF;
    b
}

/// d1-squad-states.py's squad image: four refs absent, three hashes at the client's default,
/// existing-members mode -1 (keep).
fn squad_default() -> Vec<u8> {
    let mut b = vec![0u8; 124];
    for at in [0x00, 0x08, 0x50, 0x58] {
        put_ref(&mut b, at, None);
    }
    for at in [0x48, 0x4C, 0x78] {
        put_u32(&mut b, at, NONE_HASH);
    }
    b[0x74] = 0xFF;
    b
}

/// A command script as the 56578 atoms: `(cookie, pc, the 64-byte atom images)`. BullShcript's form
/// (`{cookie, pc?, atoms: [{kind: 1, name, end: {kind}}]}`, its `scripted_sequence`) is taken as before;
/// The orders by name (`{atom: "snap_to" | "move_to" | "face", path |
/// target, marker, flag?}`, `{atom: "sleep", seconds}`, `{atom: "set_channel", channel, values}`,
/// `{atom: "scripted_sequence", name}`) and the timed end condition (`end: {kind: 2, seconds}`). Any atom
/// without a known 56578 shape refuses the whole script.
///
/// An atom (descriptor `0x80804242`, codec kind 0x26): `+0` the order (i8), `+4` the end condition (i8),
/// `+8` the end condition's payload, `+0x10` the order's payload. Orders (factory `0x1684a0`): 0 snap_to
/// (`0x80800547`: reference, marker), 1 scripted_sequence (`0x8080047D`: hash), 2 sleep (`0x80800716`:
/// f32), 3 move_to (`0x8080040B`: reference, marker, flag), 7 set_channel (`0x8080051E`: hash, four
/// f32), 8 face (`0x80800661`: reference, marker). End conditions 0 and 1 carry nothing, 2 a time.
type CommandScript = (u32, u32, Vec<[u8; ACTOR_ATOM_SIZE]>);

const ATOM_SNAP_TO: u32 = 0;
const ATOM_SLEEP: u32 = 2;
const ATOM_ABILITY: u32 = 9;
const ATOM_MOVE_TO: u32 = 3;
const ATOM_SET_CHANNEL: u32 = 7;
const ATOM_FACE: u32 = 8;

fn command_script(cs: &Value, map: &dyn Fn(&Value) -> Option<MappedRef>) -> Result<CommandScript, String> {
    let cookie = cs.get("cookie").and_then(Value::as_u64).ok_or("no cookie")? as u32;
    let pc = cs.get("pc").and_then(Value::as_u64).unwrap_or(0) as u32;
    let atoms = cs.get("atoms").and_then(Value::as_array).ok_or("no atoms")?;
    if atoms.len() > ACTOR_MAX_ATOMS {
        return Err(format!("{} atoms, at most {ACTOR_MAX_ATOMS}", atoms.len()));
    }
    atoms
        .iter()
        .map(|a| command_atom(a, map))
        .collect::<Result<Vec<_>, String>>()
        .map(|atoms| (cookie, pc, atoms))
}

fn command_atom(a: &Value, map: &dyn Fn(&Value) -> Option<MappedRef>) -> Result<[u8; ACTOR_ATOM_SIZE], String> {
    let mut b = [0u8; ACTOR_ATOM_SIZE];
    let end = a.get("end").and_then(|e| e.get("kind")).and_then(Value::as_u64).unwrap_or(0);
    match end {
        0 | 1 => {}
        2 => {
            let s = a.get("end").and_then(|e| e.get("seconds")).and_then(Value::as_f64).ok_or("end condition 2 with no seconds")?;
            b[8..12].copy_from_slice(&(s as f32).to_le_bytes());
        }
        e => return Err(format!("end condition {e} outside 0..2")),
    }
    put_u32(&mut b, 4, end as u32);
    let reference = |k: &str| a.get(k).and_then(map).ok_or_else(|| format!("{k}: no reference"));
    let marker = || a.get("marker").and_then(Value::as_i64).unwrap_or(0).clamp(0, 0xFF) as u32;
    match (a.get("atom").and_then(Value::as_str), a.get("kind").and_then(Value::as_u64)) {
        (Some("snap_to"), _) => {
            put_u32(&mut b, 0, ATOM_SNAP_TO);
            put_ref(&mut b, 0x10, Some(reference("path")?));
            put_u32(&mut b, 0x18, marker());
        }
        (Some("move_to"), _) => {
            put_u32(&mut b, 0, ATOM_MOVE_TO);
            put_ref(&mut b, 0x10, Some(reference("path")?));
            put_u32(&mut b, 0x18, marker());
            b[0x1C] = u8::from(a.get("flag").and_then(Value::as_bool).unwrap_or(false));
        }
        (Some("face"), _) => {
            put_u32(&mut b, 0, ATOM_FACE);
            put_ref(&mut b, 0x10, Some(reference("target")?));
            put_u32(&mut b, 0x18, marker());
        }
        (Some("sleep"), _) => {
            put_u32(&mut b, 0, ATOM_SLEEP);
            let s = a.get("seconds").and_then(Value::as_f64).ok_or("sleep with no seconds")?;
            b[0x10..0x14].copy_from_slice(&(s as f32).to_le_bytes());
        }
        (Some("set_channel"), _) => {
            put_u32(&mut b, 0, ATOM_SET_CHANNEL);
            put_u32(&mut b, 0x10, a.get("channel").and_then(Value::as_u64).ok_or("set_channel with no channel")? as u32);
            let values = a.get("values").and_then(Value::as_array).cloned().unwrap_or_default();
            if values.len() > 4 {
                return Err(format!("set_channel with {} values, at most 4", values.len()));
            }
            for (i, v) in values.iter().enumerate() {
                let f = v.as_f64().ok_or("a channel value that is not a number")? as f32;
                b[0x14 + 4 * i..0x18 + 4 * i].copy_from_slice(&f.to_le_bytes());
            }
        }
        // Order 9's payload is `0x808008D3` (d1-rsat's atom table of build 56578): the ability's name, its argument, a u32,
        // the point set it is aimed at, an i8 for whom it is aimed at (client 0x14FE90: -1 nobody, 0 the actor's first
        // target) and an i8 marker of the point set (-1 without one). The script runner sends one by name only with
        // D1_AH_SCRIPTS_ABILITIES.
        (Some("ability"), _) => {
            put_u32(&mut b, 0, ATOM_ABILITY);
            put_u32(&mut b, 0x10, a.get("name").and_then(Value::as_u64).ok_or("ability with no name")? as u32);
            put_u32(&mut b, 0x14, a.get("argument").and_then(Value::as_u64).unwrap_or(u64::from(NONE_HASH)) as u32);
            let point = a.get("point").filter(|p| !p.is_null()).and_then(map);
            put_ref(&mut b, 0x1C, point);
            b[0x24] = a.get("slot").and_then(Value::as_i64).unwrap_or(-1).clamp(-1, 6) as i8 as u8;
            b[0x25] = if point.is_some() { marker() as u8 } else { 0xFF };
        }
        (Some("scripted_sequence"), _) | (None, Some(ATOM_SCRIPTED_SEQUENCE)) => {
            put_u32(&mut b, 0, ATOM_SCRIPTED_SEQUENCE as u32);
            let name = a.get("name").and_then(Value::as_u64).ok_or("a scripted_sequence with no name")?;
            put_u32(&mut b, 0x10, name as u32);
        }
        (Some(o), _) => return Err(format!("order {o:?} has no 56578 layout here")),
        (None, Some(k)) => return Err(format!("atom kind {k} has no 56578 layout yet")),
        (None, None) => return Err("an atom with no kind".into()),
    }
    Ok(b)
}

/// A sequence never played: step 0xFF (no evaluation), no target.
/// A score's value ([`KIND_MUSIC`]): one mask, the sections that may play.
fn music_image(sections: u32) -> Vec<u8> {
    let mut b = vec![0u8; 16];
    put_u32(&mut b, 0, 1);
    put_u32(&mut b, 4, sections);
    b
}

fn sequence_default() -> Vec<u8> {
    let mut b = vec![0u8; 32];
    b[4] = 0xFF;
    put_ref(&mut b, 0x18, None);
    b
}

/// d1-member-states.py's member image: generation 1, +4 = -1, +6 set, the optional binding
/// absent (+0x50 empty ref, +0x58 = -1).
pub(crate) fn actor_default() -> Vec<u8> {
    let mut b = vec![0u8; 2312];
    put_u32(&mut b, 0, 1);
    b[4] = 0xFF;
    b[6] = 1;
    put_ref(&mut b, 0x50, None);
    put_u32(&mut b, 0x58, 0xFFFF_FFFF);
    b
}

fn put_behaviour(image: &mut [u8], b: &Value) {
    let number = |k: &str| b.get(k).and_then(Value::as_u64).unwrap_or(0);
    let list = |k: &str| b.get(k).and_then(Value::as_array).map(Vec::as_slice).unwrap_or_default();
    put_u32(image, ACTOR_BEHAVIOUR, number("incarnation").min(0x7FFF_FFFF) as u32);
    image[ACTOR_BEHAVIOUR + 4] = number("awarenessFlags") as u8;
    image[ACTOR_BEHAVIOUR + 5] = number("awarenessMask") as u8;
    let names: Vec<u32> = list("temperaments").iter().filter_map(Value::as_u64).map(|h| h as u32).take(ACTOR_TEMPERAMENTS).collect();
    put_u32(image, ACTOR_BEHAVIOUR + 8, names.len() as u32);
    for i in 0..ACTOR_TEMPERAMENTS {
        put_u32(image, ACTOR_BEHAVIOUR + 12 + 4 * i, names.get(i).copied().unwrap_or(0));
    }
    put_channels(image, b);
}

/// The behaviour's channels, over whatever the image held.
fn put_channels(image: &mut [u8], b: &Value) {
    let list = |k: &str| b.get(k).and_then(Value::as_array).map(Vec::as_slice).unwrap_or_default();
    image[ACTOR_CHANNELS..ACTOR_SCRIPT].fill(0);
    let channels = &list("channels")[..list("channels").len().min(ACTOR_MAX_CHANNELS)];
    put_u32(image, ACTOR_CHANNELS, channels.len() as u32);
    for (i, c) in channels.iter().enumerate() {
        let at = ACTOR_CHANNELS + 4 + 20 * i;
        put_u32(image, at, c.get("id").and_then(Value::as_u64).unwrap_or(0) as u32);
        let value = c.pointer("/values/0").and_then(Value::as_f64).unwrap_or(0.0) as f32;
        for k in 0..4 {
            put_u32(image, at + 4 + 4 * k, value.to_bits());
        }
    }
}

/// An object row that stands at its `place`-th place in content (56578 0x124af7), or is gone.
pub fn object_at(incarnation: u32, place: u32, present: bool) -> Vec<u8> {
    let mut b = object_default();
    put_u32(&mut b, 0, incarnation);
    put_u32(&mut b, 4, place);
    b[8] = u8::from(present);
    b
}

/// "Created, no reference": `01000000 00000000 01000000 c59d1c81 ff00ffff`.
fn object_default() -> Vec<u8> {
    let mut b = vec![0u8; 240];
    put_u32(&mut b, 0, 1);
    b[8] = 1;
    put_ref(&mut b, 0xC, None);
    b
}

#[cfg(test)]
mod object_timer_tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn a_timer_fills_drains_and_stops_where_it_stands() {
        let run = |left: f64, rate: f64, at: u32| json!({"active": true, "running": {"seconds": left, "rate": rate, "startedAt": at}});
        // Test lengths: a 20 s timer started at tick 100, turned back after 5 s, stopped 2 s later.
        let a = object_timer(&run(20.0, 1.0, 100), None, 100);
        assert_eq!(a, ObjectTimer { active: true, running: true, max: 200, offset: 0, start: 100, rate: 1.0 });
        let b = object_timer(&run(15.0, -1.0, 150), Some(a), 150);
        assert_eq!((b.max, b.offset, b.start, b.rate), (200, 50, 150, -1.0));
        let c = object_timer(&json!({"active": true}), Some(b), 170);
        assert_eq!(c, ObjectTimer { active: true, running: false, max: 200, offset: 30, start: 170, rate: 0.0 });
        assert_eq!(object_timer(&json!({"active": true}), Some(c), 400), c, "a stopped timer stays put");
        assert!(!object_timer(&json!({"active": false}), Some(c), 400).active);
        // A new, shorter timer after the old one was cleared takes its own length.
        let off = object_timer(&json!({"active": false}), Some(c), 400);
        assert_eq!(object_timer(&run(3.0, 1.0, 500), Some(off), 500).max, 30);
        // With its whole time said, the rest is drawn against that: from the start, stopped before it ran, and after more was added.
        let whole = |left: f64, total: f64, at: u32| json!({"active": true, "total": total, "running": {"rate": 1.0, "seconds": left, "startedAt": at}});
        let stands = object_timer(&json!({"active": true, "total": 50.0}), None, 600);
        assert_eq!((stands.max, stands.offset, stands.running), (500, 0, false));
        let d = object_timer(&whole(20.0, 50.0, 600), Some(stands), 600);
        assert_eq!((d.max, d.offset), (500, 300));
        let e = object_timer(&whole(45.0, 80.0, 650), Some(d), 650);
        assert_eq!((e.max, e.offset), (800, 350));
    }

    #[test]
    fn a_timer_rides_beside_the_device_command() {
        let mut image = object_default();
        assert!(set_device_command(&mut image, DEVICE_ARMED));
        let device = image[0x30..0x70].to_vec();
        let t = ObjectTimer { active: true, running: true, max: 200, offset: 50, start: 150, rate: -1.0 };
        assert!(push_timer_command(&mut image, t));
        assert_eq!(u32_at(&image, COMMAND_COUNT), Some(2));
        assert_eq!(&image[0x30..0x70], &device[..], "the device command is untouched");
        assert_eq!(u32_at(&image, 0x70), Some(TAG_COUNTDOWN_COMMAND));
        assert_eq!((image[0x80], image[0x84]), (1, 1));
        let ints: Vec<u32> = (0..5).filter_map(|k| u32_at(&image, 0x88 + 4 * k)).collect();
        assert_eq!(ints, [0, 200, 50, 150, 150], "min, max, offset, base, start");
        assert_eq!(&image[0x9C..0xA0], &(-1.0f32).to_le_bytes());
        // The next one takes its place: a row is built on the one the client holds.
        assert!(push_timer_command(&mut image, ObjectTimer { offset: 80, start: 200, ..t }));
        assert_eq!((u32_at(&image, COMMAND_COUNT), u32_at(&image, 0x90)), (Some(2), Some(80)));
        put_u32(&mut image, COMMAND_COUNT, 3);
        put_u32(&mut image, 0x70, u32::MAX);
        put_u32(&mut image, 0xB0, u32::MAX);
        assert!(!push_timer_command(&mut image, t), "three commands is the list");
    }

    const CTX: EncodeContext = EncodeContext { stamp_tick: 100, machine: 0 };
    const KEY: RowKey = RowKey { group: 7, kind: KIND_OBJECT, index: 1 };

    /// Encodes `state` on the row before it, as the bridge does, and gives the commands it lists: a device's
    /// `(a, b, position)`, a timer's `(running, offset, start)`.
    fn say(e: &mut RowEncoders, row: &mut Option<Row>, state: Value) -> Vec<String> {
        let Encoded::Row(next) = e.encode(KEY, "object", &state, row.as_ref(), CTX, &|_| None) else { panic!("no row") };
        let image = next.a.clone().expect("an image").1;
        *row = Some(next);
        (0..u32_at(&image, COMMAND_COUNT).unwrap() as usize)
            .map(|i| {
                let at = COMMAND_FIRST + i * COMMAND_STRIDE;
                let word = |o: usize| u32_at(&image, at + o).unwrap();
                match word(0) {
                    TAG_DEVICE_COMMAND => format!("device {} {} {}", word(0x28), word(0x2C), f32::from_bits(word(0x30))),
                    TAG_COUNTDOWN_COMMAND => format!("timer {} {} {}", image[at + 0x14], word(0x20), word(0x28)),
                    other => format!("{other:#x}"),
                }
            })
            .collect()
    }

    fn with_row_knobs() -> RowEncoders {
        let mut e = RowEncoders::new();
        e.set_interactable(true);
        e.set_object_countdown(true);
        e.set_squad_generation(true);
        e.set_hop_ons(true);
        e
    }

    #[test]
    fn an_object_has_one_timer_however_often_it_changes() {
        let mut e = with_row_knobs();
        let mut row = None;
        let run = |at: u32| json!({"incarnation": 1, "present": true, "objectTimer": {"active": true, "running": {"seconds": 5.0, "rate": 1.0, "startedAt": at}}});
        for at in [100, 200, 300, 400, 500] {
            assert_eq!(say(&mut e, &mut row, run(at)), [format!("timer 1 0 {at}")]);
        }
    }

    #[test]
    fn an_object_stands_at_the_place_its_script_names() {
        let mut e = with_row_knobs();
        let mut row = None;
        let mut sent = |state: Value| {
            say(&mut e, &mut row, state);
            let image = &row.as_ref().unwrap().a.as_ref().unwrap().1;
            (u32_at(image, 4).unwrap(), image[8])
        };
        assert_eq!(sent(json!({"incarnation": 1, "present": true})), (0, 1), "no place named: the first");
        assert_eq!(sent(json!({"incarnation": 2, "present": true, "place": 1})), (1, 1));
        let moved = json!({"incarnation": 2, "present": true, "place": 1, "device": {"position": 0.5, "revision": 1}});
        assert_eq!(sent(moved), (1, 1), "a device's move leaves it there");
        assert_eq!(sent(json!({"incarnation": 3, "present": true, "place": 0})), (0, 1));
    }

    #[test]
    fn a_new_object_of_a_row_begins_at_rest_and_its_counters_go_on() {
        let mut e = with_row_knobs();
        let mut row = None;
        let at = |inc: u32, position: f64, revision: u32| json!({"incarnation": inc, "present": true, "device": {"position": position, "revision": revision}});
        assert!(say(&mut e, &mut row, json!({"incarnation": 1, "present": true})).is_empty(), "nothing said of a device yet");
        assert_eq!(say(&mut e, &mut row, at(1, 0.5, 1)), ["device 1 0 0.5"]);
        assert_eq!(say(&mut e, &mut row, at(1, 0.5, 1)), ["device 1 0 0.5"], "nothing new");
        assert_eq!(say(&mut e, &mut row, at(1, 0.5, 2)), ["device 2 0 0.5"], "said again");
        let with_timer = json!({"incarnation": 1, "present": true, "device": {"position": 0.5, "revision": 2},
            "objectTimer": {"active": true, "running": {"seconds": 5.0, "rate": 1.0, "startedAt": 90}}});
        assert_eq!(say(&mut e, &mut row, with_timer), ["device 2 0 0.5", "timer 1 0 90"]);
        assert_eq!(say(&mut e, &mut row, json!({"incarnation": 2, "present": false}))[0], "device 2 0 0.5", "gone: as it was");
        // Made again: neither the last one's place nor its timer.
        assert_eq!(say(&mut e, &mut row, json!({"incarnation": 3, "present": true})), ["device 3 0 0"]);
        // After a wipe the scripts count from one again; the client would drop anything not above what it holds.
        assert_eq!(say(&mut e, &mut row, at(3, 0.1, 1)), ["device 4 0 0.1"]);
        assert_eq!(say(&mut e, &mut row, at(3, 0.2, 2)), ["device 5 0 0.2"]);
        assert_eq!(say(&mut e, &mut row, at(3, 0.3, 9)), ["device 9 0 0.3"], "a script's own higher count holds");
        // At once: `b` rises, and stays where it is for the moves after it.
        let snap = |inc: u32, v: f64, r: u32| json!({"incarnation": inc, "present": true, "device": {"position": v, "revision": r},
            "commands": [{"device": {"channels": [[0, 0, 1], [0, 0, 0], [r, 1, v]]}}]});
        assert_eq!(say(&mut e, &mut row, snap(3, 1.0, 10)), ["device 10 1 1"]);
        assert_eq!(say(&mut e, &mut row, at(3, 0.0, 11)), ["device 11 1 0"]);
        assert_eq!(say(&mut e, &mut row, snap(3, 1.0, 12)), ["device 12 2 1"]);
    }

    #[test]
    fn without_the_row_knobs_a_device_is_as_the_scripts_count_it_and_never_counts_back() {
        let mut e = RowEncoders::new();
        e.set_interactable(true);
        let mut row = None;
        let at = |inc: u32, position: f64, revision: u32| json!({"incarnation": inc, "present": true, "device": {"position": position, "revision": revision}});
        assert_eq!(say(&mut e, &mut row, at(1, 0.5, 2)), ["device 2 0 0.5"]);
        assert_eq!(say(&mut e, &mut row, json!({"incarnation": 3, "present": true})), ["device 2 0 0.5"]);
        assert_eq!(say(&mut e, &mut row, at(3, 0.1, 1)), ["device 3 0 0.1"], "the new object was made with 2: 1 would be let be");
    }

    /// The commands of `state` at the tick `at`, on the row before it.
    fn say_at(e: &mut RowEncoders, row: &mut Option<Row>, at: u32, state: Value) -> Option<(i32, i32, f32)> {
        let ctx = EncodeContext { stamp_tick: at, machine: 0 };
        let Encoded::Row(next) = e.encode(KEY, "object", &state, row.as_ref(), ctx, &|_| None) else { panic!("no row") };
        *row = Some(next);
        told(row)
    }

    fn told(row: &Option<Row>) -> Option<(i32, i32, f32)> {
        let image = &row.as_ref()?.a.as_ref()?.1;
        let word = |o: usize| u32_at(image, COMMAND_FIRST + o).unwrap();
        has_device_command(image).then(|| (word(0x28) as i32, word(0x2C) as i32, f32::from_bits(word(0x30))))
    }

    /// The client is at the first position it is ever told of at once, so a door ordered long after it was made stands at rest first.
    #[test]
    fn a_device_first_ordered_later_is_told_to_rest_before_it_moves() {
        let mut e = RowEncoders::new();
        e.device_rest = true;
        let mut row = None;
        let at = |position: f64, revision: u32| json!({"incarnation": 1, "present": true, "device": {"position": position, "revision": revision}});
        assert_eq!(say_at(&mut e, &mut row, 10, json!({"incarnation": 1, "present": true})), None);
        assert_eq!(say_at(&mut e, &mut row, 50, at(1.0, 1)), Some((0, 0, 0.0)), "at rest, as the live hosts made it");
        assert!(e.device_rests(&KEY, 50) && !e.device_rests(&KEY, 52));
        assert_eq!(say_at(&mut e, &mut row, 51, at(1.0, 1)), Some((0, 0, 0.0)), "another change of the row does not cut it short");
        let image = &mut row.as_mut().unwrap().a.as_mut().unwrap().1;
        assert!(e.tell_device(&KEY, image));
        assert_eq!(told(&row), Some((1, 0, 1.0)), "and then it moves");
        assert_eq!(say_at(&mut e, &mut row, 60, at(0.0, 2)), Some((2, 0, 0.0)), "it rests once");
        // Made with its position: there at once, as before.
        let mut row = None;
        let mut e = RowEncoders::new();
        e.device_rest = true;
        say_at(&mut e, &mut row, 10, json!({"incarnation": 1, "present": true}));
        assert_eq!(say_at(&mut e, &mut row, 11, at(1.0, 1)), Some((1, 0, 1.0)));
        // Without the setting nothing is told but the order.
        let mut row = None;
        let mut e = RowEncoders::new();
        e.device_rest = false;
        say_at(&mut e, &mut row, 10, json!({"incarnation": 1, "present": true}));
        assert_eq!(say_at(&mut e, &mut row, 50, at(1.0, 1)), Some((1, 0, 1.0)));
    }

    /// The client counts on by itself (a switch used, a door that opened for somebody, another of the group): an order goes above
    /// what it reported, and one it let be is said again, once.
    #[test]
    fn an_order_goes_above_the_counter_the_client_holds() {
        let door = RowKey { group: 7, kind: KIND_DEVICE, index: 3 };
        let mut e = RowEncoders::new();
        e.device_rows = true;
        let counter = |e: &mut RowEncoders, position: f64, revision: u32| {
            let Encoded::Row(r) = e.encode(door, "device", &json!({"position": position, "revision": revision}), None, CTX, &|_| None) else { panic!("no row") };
            let image = r.a.expect("an image").1;
            i16::from_le_bytes([image[4], image[5]])
        };
        let is_at = |position: f32, counter: i32| DeviceSense { position, counter, target: false };
        assert_eq!(e.device_reported(&door, is_at(0.0, 3)), None, "nothing ordered yet: a door somebody walked through");
        assert_eq!(counter(&mut e, 1.0, 1), 4);
        assert_eq!(counter(&mut e, 1.0, 1), 4, "nothing new");
        assert_eq!(e.device_reported(&door, is_at(0.2, 4)), None, "taken, and on its way");
        assert_eq!(e.device_reported(&door, is_at(0.5, 6)), None, "taken, and moved by the game after it");
        assert_eq!(counter(&mut e, 0.0, 2), 7);
        assert_eq!(e.device_reported(&door, is_at(1.0, 8)), Some(9), "passed before the order came");
        assert_eq!(counter(&mut e, 0.0, 2), 9);
        assert_eq!(e.device_reported(&door, is_at(1.0, 12)), None, "said again once, not for ever");
        // An object's says where it is to go: the same counter with another place is not our order.
        let mut row = None;
        let mut goes = |e: &mut RowEncoders, revision: u32| say(e, &mut row, json!({"incarnation": 1, "present": true, "device": {"position": 1.0, "revision": revision}}));
        assert_eq!(goes(&mut e, 1), ["device 1 0 1"]);
        assert_eq!(e.device_reported(&KEY, DeviceSense { position: 0.0, counter: 1, target: true }), Some(2));
        assert_eq!(goes(&mut e, 1), ["device 2 0 1"]);
        assert_eq!(e.device_reported(&KEY, DeviceSense { position: 1.0, counter: 2, target: true }), None);
    }

    #[test]
    fn a_sequence_says_which_options_of_its_switch_are_on() {
        let key = RowKey { group: 7, kind: KIND_SEQUENCE, index: 3 };
        let mut e = with_row_knobs();
        let mut row: Option<Row> = None;
        let mut say = |state: Value| {
            let Encoded::Row(next) = e.encode(key, "sequence", &state, row.as_ref(), CTX, &|_| None) else { panic!("no row") };
            let image = next.a.clone().expect("an image").1;
            row = Some(next);
            (image[4], u32_at(&image, 8).unwrap(), u32_at(&image, 0xC).unwrap())
        };
        let mask = |m: u32| json!([{"name": m, "value": NONE_HASH}]);
        assert_eq!(say(json!({"playing": {"id": 1, "startedAt": 5}, "pairs": mask(1)})), (1, 1, 1));
        assert_eq!(say(json!({"playing": {"id": 1, "startedAt": 5}, "pairs": mask(4)})), (1, 1, 4), "another one while it plays");
        assert_eq!(say(json!({"playing": {"id": 1, "startedAt": 9}, "pairs": mask(4)})), (2, 1, 4), "played again");
        assert_eq!(say(json!({"pairs": mask(4)})), (0xFF, 1, 4), "stopped");
        assert_eq!(say(json!({"pairs": [{"name": 9, "value": 10}]})).2, 4, "a state by name is not a mask: left as it was");
        // The same without the row knobs.
        let state = json!({"playing": {"id": 1, "startedAt": 5}, "pairs": mask(4)});
        let Encoded::Row(plain) = RowEncoders::new().encode(key, "sequence", &state, None, CTX, &|_| None) else { panic!("no row") };
        assert_eq!(u32_at(&plain.a.expect("an image").1, 0xC), Some(4));
    }

    #[test]
    fn a_named_members_own_names_are_empty_not_zero() {
        let key = RowKey { group: 7, kind: KIND_ACTOR, index: 2 };
        let state = json!({"placed": true, "incarnation": 1});
        let Encoded::Row(row) = with_row_knobs().encode(key, "actor", &state, None, CTX, &|_| None) else { panic!("no row") };
        let image = row.a.expect("an image").1;
        assert_eq!([0x08, 0x10, 0x18, 0x20].map(|at| u32_at(&image, at)), [Some(NONE_HASH); 4]);
        assert_eq!(u32_at(&image, 0x0C), Some(0), "each with a count");
    }

    #[test]
    fn a_darkness_zone_is_on_with_both_of_its_bytes() {
        let key = RowKey { group: 7, kind: KIND_HARD_WIPE, index: 2 };
        let bytes = |e: &mut RowEncoders, on: bool| {
            let Encoded::Row(row) = e.encode(key, "hardWipeGlobals", &json!({"enabled": on}), None, CTX, &|_| None) else { panic!("no row") };
            row.a.expect("an image").1[..2].to_vec()
        };
        let mut wipes = with_row_knobs();
        wipes.set_hard_wipe(true);
        assert_eq!((bytes(&mut wipes, true), bytes(&mut wipes, false)), (vec![1, 1], vec![0, 0]));
        assert_eq!(bytes(&mut with_row_knobs(), true), vec![1, 0], "no hard wipe: as before");
        assert_eq!(bytes(&mut RowEncoders::new(), true), vec![1, 0], "off: as before");
    }

    #[test]
    fn a_reset_objective_changes_the_byte_of_each_task() {
        let key = RowKey { group: 7, kind: KIND_OBJECTIVE, index: 4 };
        let state = json!({"slots": [2, 2, 2, 2], "unk1": 2});
        let Encoded::Row(row) = with_row_knobs().encode(key, "objective", &state, None, CTX, &|_| None) else { panic!("no row") };
        let (tag, image) = row.a.expect("an image");
        assert_eq!((tag, image.len()), (TAG_OBJECTIVE, OBJECTIVE_SIZE));
        assert_eq!((&image[0..5], u32_at(&image, 0x18)), (&[2u8, 2, 2, 2, 0][..], Some(2)));
        assert!(matches!(RowEncoders::new().encode(key, "objective", &state, None, CTX, &|_| None), Encoded::Unsupported(_)), "off: as before");
    }
}

#[cfg(test)]
mod squad_generation_tests {
    #[test]
    fn the_row_knobs_can_be_kept_to_some_activities() {
        let mut e = super::RowEncoders::new();
        e.set_squad_generation(true);
        e.set_hop_ons(true);
        e.for_activity(7);
        assert!(e.squad_generation() && e.hop_ons(), "no list: every activity");
        e.set_rows_activities(vec![12, 13]);
        e.for_activity(7);
        assert!(!e.squad_generation() && !e.hop_ons() && !e.rows());
        // but an effect and the filter that says who has it reach the players of any activity
        for (kind, name, state) in [(KIND_HOP_ON, "hopOn", json!({"players": true})), (KIND_OBJECT_FILTER, "objectFilter", json!({"predicates": [{"kind": "allPlayers"}]}))] {
            assert!(matches!(e.encode(RowKey { group: 7, kind, index: 1 }, name, &state, None, CTX, &|_| None), Encoded::Row(_)), "{name}");
        }
        assert_eq!(e.object_countdown, super::object_countdown_knob(), "an object's timer is another setting's here");
        e.for_activity(13);
        assert!(e.squad_generation() && e.hop_ons() && e.object_countdown);
    }

    use super::*;
    use serde_json::json;

    const CTX: EncodeContext = EncodeContext { stamp_tick: 100, machine: 0 };
    const KEY: RowKey = RowKey { group: 7, kind: KIND_SQUAD, index: 3 };

    fn map(v: &Value) -> Option<MappedRef> {
        Some(MappedRef { group: 7, kind: v.get("typeId")?.as_u64()? as u8, index: v.get("typeIndex")?.as_i64()? as i16 })
    }

    /// `(generation, policy, objective binding, cells)` of the squad row the encoder makes of `state`.
    fn sent(e: &mut RowEncoders, state: Value) -> (u32, i8, u32, Vec<i16>) {
        let Encoded::Row(Row { a: Some((_, image)), .. }) = e.encode(KEY, "squad", &state, None, CTX, &map) else { panic!("no squad value") };
        let cells = (0..u32_at(&image, 0x2C).unwrap() as usize).map(|i| i16::from_le_bytes([image[0x30 + 2 * i], image[0x31 + 2 * i]])).collect();
        (u32_at(&image, 0x44).unwrap(), image[0x74] as i8, u32_at(&image, 0x60).unwrap(), cells)
    }

    /// What a hard wipe leaves of a squad's row is its next wave number alone: the client's default, as before the first
    /// placement; the placement after it carries its bodies.
    #[test]
    fn a_squad_a_wipe_put_back_is_not_placed() {
        for generations in [true, false] {
            let mut e = RowEncoders::new();
            e.set_squad_generation(generations);
            assert_eq!(sent(&mut e, json!({"wave": 0, "bodies": 1, "roster": [1], "placedAt": 10})).3, vec![1]);
            e.forget(&KEY);
            let back = e.encode(KEY, "squad", &json!({"carried": false, "wave": 1}), None, CTX, &map);
            assert!(matches!(back, Encoded::Row(Row { a: None, .. })), "no value of its own");
            assert_eq!(sent(&mut e, json!({"wave": 1, "bodies": 1, "roster": [1], "placedAt": 90})).3, vec![1]);
            assert_eq!(sent(&mut e, json!({"wave": 1, "bodies": 0, "placedAt": 90})).3, vec![0], "taken away: still a row of its own");
        }
    }

    #[test]
    fn a_refill_keeps_the_generation_and_a_removal_a_kill_and_a_new_placement_each_make_one() {
        let mut e = RowEncoders::new();
        e.set_squad_generation(true);
        let obj = |i: i64| json!({"bundle": 7, "typeId": 3, "typeIndex": i});
        let squad = |wave: u64, cells: [i64; 2], placed: i64, killed: i64, o: i64| {
            json!({"wave": wave, "bodies": cells[0] + cells[1], "roster": cells, "placedAt": placed, "killed": killed, "objective": obj(o)})
        };
        assert_eq!(sent(&mut e, squad(0, [2, 1], 10, 0, 4)), (1, 0, 1, vec![2, 1]));
        assert_eq!(sent(&mut e, squad(0, [4, 1], 50, 0, 4)), (1, 0, 1, vec![4, 1]), "two more asked for: the same generation");
        assert_eq!(sent(&mut e, squad(0, [4, 1], 50, 0, 5)), (1, 0, 2, vec![4, 1]), "another objective is another binding");
        assert_eq!(sent(&mut e, squad(0, [0, 0], 50, 0, 5)), (2, 0, 2, vec![0, 0]), "removed: a generation that takes them away");
        assert_eq!(sent(&mut e, squad(0, [2, 1], 90, 0, 5)), (3, 0, 2, vec![2, 1]), "placed again");
        assert_eq!(sent(&mut e, squad(0, [2, 1], 90, 1, 5)), (4, 1, 2, vec![0, 0]), "killed: a generation that kills them");
        assert_eq!(sent(&mut e, squad(0, [2, 1], 90, 1, 5)), (4, 1, 2, vec![0, 0]), "the same state again changes nothing");
        assert!(e.squad_wire(&KEY).unwrap().empty);
        assert_eq!(sent(&mut e, squad(0, [2, 1], 120, 1, 5)), (5, 0, 2, vec![2, 1]), "placed after the kill");
        assert_eq!(sent(&mut e, squad(1, [2, 1], 150, 1, 5)), (6, 0, 2, vec![2, 1]), "a new wave");
        // Back to the client's default (a phase set up anew): the next placement counts from the start.
        assert!(matches!(e.encode(KEY, "squad", &json!({"wave": 0, "bodies": 0}), None, CTX, &map), Encoded::Row(Row { a: None, .. })));
        assert_eq!(sent(&mut e, squad(0, [2, 1], 200, 0, 4)), (1, 0, 1, vec![2, 1]));
    }

    #[test]
    fn a_squad_comes_in_at_the_spawn_point_its_script_names_and_then_at_any_again() {
        let mut e = RowEncoders::new();
        let mut at = |state: Value| {
            let Encoded::Row(Row { a: Some((_, image)), .. }) = e.encode(KEY, "squad", &state, None, CTX, &map) else { panic!("no squad value") };
            u32_at(&image, 0x4C).unwrap()
        };
        assert_eq!(at(json!({"wave": 0, "bodies": 1, "placedAt": 5})), NONE_HASH, "the game picks one");
        assert_eq!(at(json!({"wave": 1, "bodies": 1, "placedAt": 9, "spawnPoint": 0x1234_5678u32})), 0x1234_5678);
        assert_eq!(at(json!({"wave": 2, "bodies": 1, "placedAt": 12, "spawnPoint": NONE_HASH})), NONE_HASH);
    }

    #[test]
    fn a_squad_without_an_objective_has_the_firing_areas_its_script_gave_it() {
        let mut e = RowEncoders::new();
        let mut at = |state: Value| {
            let Encoded::Row(Row { a: Some((_, image)), .. }) = e.encode(KEY, "squad", &state, None, CTX, &map) else { panic!("no squad value") };
            image[8..16].to_vec()
        };
        let none = [&NONE_HASH.to_le_bytes()[..], &[0xFF, 0, 0xFF, 0xFF]].concat();
        assert_eq!(at(json!({"wave": 0, "bodies": 1, "placedAt": 5})), none);
        let areas = json!({"bundle": 0x1234, "typeId": 42, "typeIndex": 6});
        let there = at(json!({"wave": 1, "bodies": 1, "placedAt": 9, "firingAreas": areas}));
        assert_eq!(there[4..], [42, 0, 6, 0]);
        assert_ne!(there[..4], none[..4]);
    }

    /// The rows of a carrier's trip as the live host sent them: the squad and its named member carried, let go, and the
    /// carrier with one squad, with another under the next number, and gone.
    #[test]
    fn a_squad_names_the_squad_whose_spawn_places_it_uses() {
        let sent = |state: Value| {
            let Encoded::Row(Row { a: Some((_, image)), .. }) = RowEncoders::new().encode(KEY, "squad", &state, None, CTX, &map) else { panic!("no squad value") };
            image[0x50..0x58].to_vec()
        };
        let mut state = json!({"wave": 0, "bodies": 1, "roster": [1], "placedAt": 5});
        assert_eq!(sent(state.clone()), squad_default()[0x50..0x58], "its own");
        state["spawnFrom"] = json!({"bundle": 7, "typeId": 1, "typeIndex": 6});
        assert_eq!(sent(state), [7, 0, 0, 0, 1, 0, 6, 0]);
    }

    #[test]
    fn a_carrier_names_what_it_lets_go_and_the_squad_says_who_has_it() {
        let mut e = RowEncoders::new();
        e.set_squad_generation(true);
        let mode = |e: &mut RowEncoders, m: Option<u64>| {
            let mut state = json!({"wave": 0, "bodies": 4, "roster": [4], "placedAt": 5});
            if let Some(m) = m {
                state["spawnMode"] = json!(m);
            }
            let Encoded::Row(Row { a: Some((_, image)), .. }) = e.encode(KEY, "squad", &state, None, CTX, &map) else { panic!("no squad value") };
            (u32_at(&image, 0x44).unwrap(), image[0x74], image[0x75])
        };
        assert_eq!(mode(&mut e, Some(3)), (1, 0, 3));
        assert_eq!(mode(&mut e, Some(2)), (1, 0, 2), "let go: the same generation");
        assert_eq!(mode(&mut e, None), (1, 0, 0));
        let actor = |e: &mut RowEncoders, index: i16, state: Value| {
            let key = RowKey { group: 7, kind: KIND_ACTOR, index };
            let Encoded::Row(Row { a: Some((_, image)), .. }) = e.encode(key, "actor", &state, None, CTX, &map) else { panic!("no member value") };
            image
        };
        let member = actor(&mut e, 9, json!({"placed": true, "spawnMode": 3}));
        assert_eq!((u32_at(&member, 0), member[5], member[6]), (Some(1), 3, 1));
        let squad = |i: i64| json!({"bundle": 7, "typeId": 1, "typeIndex": i});
        let drops = |b: &[u8]| (u32_at(b, 0x8C0).unwrap(), b[0x8C4..0x8D4].to_vec(), u32_at(b, 0x904).unwrap());
        let one = [7, 0, 0, 0, 1, 0, 6, 0];
        let first = actor(&mut e, 5, json!({"placed": true, "drop": {"id": 1, "squads": [squad(6)]}}));
        assert_eq!(drops(&first), (1, [one, [0; 8]].concat(), 1));
        let both = actor(&mut e, 5, json!({"placed": true, "drop": {"id": 2, "squads": [squad(6), squad(5)]}}));
        assert_eq!(drops(&both), (2, [one, [7, 0, 0, 0, 1, 0, 5, 0]].concat(), 2));
        assert_eq!((both[5], both[6], u32_at(&both, 0)), (0, 1, Some(1)));
        let gone = actor(&mut e, 5, json!({"placed": false}));
        assert_eq!((drops(&gone).0, drops(&gone).2, gone[6], u32_at(&gone, 0)), (0, 0, 0, Some(2)), "no drop once it is gone");
    }

    /// A public area's ship, without the squad generations: two trips.
    #[test]
    fn a_public_areas_ship_brings_its_squad_without_the_generations() {
        let mut e = RowEncoders::new();
        e.set_squad_generation(false);
        let squad = |e: &mut RowEncoders, wave: u64, mode: u64| {
            let state = json!({"wave": wave, "roster": [3], "placedAt": 5 + wave, "spawnMode": mode});
            let Encoded::Row(Row { a: Some((_, i)), .. }) = e.encode(KEY, "squad", &state, None, CTX, &map) else { panic!("no squad value") };
            (u32_at(&i, 0x44).unwrap(), i[0x75], i[0x30])
        };
        let ship = |e: &mut RowEncoders, state: Value| {
            let key = RowKey { group: 7, kind: KIND_ACTOR, index: 5 };
            let Encoded::Row(r) = e.encode(key, "actor", &state, None, CTX, &map) else { panic!("no member row") };
            r.a.map(|(_, i)| (u32_at(&i, 0).unwrap(), i[6], u32_at(&i, ACTOR_DROP).unwrap(), u32_at(&i, ACTOR_DROP_ID).unwrap()))
        };
        let trip = |n: u64| json!({"placed": true, "incarnation": n, "drop": {"id": 1, "squads": [{"bundle": 7, "typeId": 1, "typeIndex": 6}]}});
        assert_eq!((squad(&mut e, 0, 3), ship(&mut e, trip(1))), ((1, 0, 3), Some((1, 1, 0, 0))), "a mission's rows stay as they are");
        assert!(!e.carries());
        e.reset();
        e.set_carriers(true);
        assert!(e.carries() && !e.squad_generation() && !e.rows());
        assert_eq!(squad(&mut e, 0, 3), (1, 3, 3));
        assert_eq!(ship(&mut e, trip(1)), Some((1, 1, 1, 1)));
        assert_eq!(squad(&mut e, 0, 2), (1, 2, 3), "let go: the same generation");
        assert_eq!(ship(&mut e, json!({"placed": false, "incarnation": 1})), Some((2, 0, 0, 0)), "it is gone");
        let key = RowKey { group: 7, kind: KIND_ACTOR, index: 5 };
        assert_eq!(e.actor_incarnation(&key, 1), None, "the first trip's report says nothing now");
        assert_eq!(ship(&mut e, trip(2)), Some((3, 1, 1, 1)), "and comes again");
        assert_eq!(e.actor_incarnation(&key, 3), Some(2));
        assert_eq!(squad(&mut e, 1, 3), (2, 3, 3));
    }

    #[test]
    fn a_member_carries_what_the_scripts_set_of_its_behaviour() {
        let key = RowKey { group: 7, kind: KIND_ACTOR, index: 4 };
        let sent = |e: &mut RowEncoders, state: Value| {
            let Encoded::Row(Row { a: Some((_, i)), .. }) = e.encode(key, "actor", &state, None, CTX, &map) else { panic!("no member value") };
            i
        };
        let gorgon = json!({"placed": true, "behaviour": {
            "incarnation": 2, "awarenessFlags": 1, "awarenessMask": 3, "temperaments": [0x68CF_8D9Du64], "channels": [{"id": 5, "values": [0.5]}]}});
        let mut e = RowEncoders::new();
        assert_eq!(sent(&mut e, gorgon.clone()), sent(&mut e, json!({"placed": true})), "without the row knobs the row is what it was");
        e.set_hop_ons(true);
        assert!(sent(&mut e, json!({"placed": true}))[0x2C..0x50].iter().all(|b| *b == 0), "nothing set");
        let g = sent(&mut e, gorgon);
        assert_eq!((u32_at(&g, 0x2C), g[0x30], g[0x31]), (Some(2), 1, 3));
        assert_eq!((u32_at(&g, 0x34), u32_at(&g, 0x38), u32_at(&g, 0x3C)), (Some(1), Some(0x68CF_8D9D), Some(0)));
        assert_eq!((u32_at(&g, 0x5C), u32_at(&g, 0x60)), (Some(1), Some(5)), "one channel, by its name");
        assert_eq!([0x64, 0x68, 0x6C, 0x70].map(|at| u32_at(&g, at)), [Some(0.5f32.to_bits()); 4], "its value four times");
        assert!(g[0x74..0xB0].iter().all(|b| *b == 0), "and no other");
        assert_eq!((u32_at(&g, 0x58), u32_at(&g, 0xB0)), (Some(u32::MAX), Some(0)), "its place and its orders stay");
        let many = sent(&mut e, json!({"placed": true, "behaviour": {"incarnation": 3, "temperaments": [1, 2, 3, 4, 5, 6, 7]}}));
        assert_eq!((u32_at(&many, 0x34), u32_at(&many, 0x4C), u32_at(&many, 0x5C)), (Some(6), Some(6), Some(0)));
    }

    #[test]
    fn outside_the_row_knobs_activities_a_member_carries_only_its_channels() {
        let key = RowKey { group: 7, kind: KIND_ACTOR, index: 4 };
        let sent = |e: &mut RowEncoders, state: Value| {
            let Encoded::Row(Row { a: Some((_, i)), .. }) = e.encode(key, "actor", &state, None, CTX, &map) else { panic!("no member value") };
            i
        };
        let state = json!({"placed": true, "behaviour": {
            "incarnation": 2, "awarenessFlags": 1, "awarenessMask": 3, "temperaments": [7], "channels": [{"id": 5, "values": [0.5]}]}});
        let mut plain = RowEncoders::new();
        let without = sent(&mut plain, json!({"placed": true}));
        assert_eq!(sent(&mut plain, state.clone()), without, "the generations not wanted: the row is what it was");
        let mut wanted = run_of(1);
        let without = sent(&mut wanted, json!({"placed": true}));
        let got = sent(&mut wanted, state.clone());
        let mut expected = without.clone();
        put_u32(&mut expected, ACTOR_BEHAVIOUR, 2);
        put_channels(&mut expected, &state["behaviour"]);
        assert_eq!(got, expected, "the number and the channels, no flags and no temperaments");
        assert_eq!((u32_at(&got, ACTOR_CHANNELS), u32_at(&got, ACTOR_CHANNELS + 4)), (Some(1), Some(5)));
        let none = json!({"placed": true, "behaviour": {"incarnation": 3, "awarenessFlags": 1, "temperaments": [7], "channels": []}});
        assert_eq!(sent(&mut wanted, none), without, "no channel: nothing");
        let mut named = run_of(12);
        let all = sent(&mut named, state);
        assert_eq!((all[ACTOR_BEHAVIOUR + 4], u32_at(&all, ACTOR_BEHAVIOUR + 8)), (1, Some(1)), "in a named activity: all of it");
    }

    #[test]
    fn a_member_carries_the_events_the_scripts_ask_for() {
        let key = RowKey { group: 7, kind: KIND_ACTOR, index: 4 };
        let sent = |e: &mut RowEncoders, state: Value| {
            let Encoded::Row(Row { a: Some((_, i)), .. }) = e.encode(key, "actor", &state, None, CTX, &map) else { panic!("no member value") };
            i
        };
        let asked = json!({"placed": true, "events": [{"name": 0x1234_5678u32, "count": 2}]});
        let mut e = RowEncoders::new();
        assert_eq!(sent(&mut e, asked.clone()), sent(&mut e, json!({"placed": true})), "without the row knobs the row is what it was");
        e.set_hop_ons(true);
        let i = sent(&mut e, asked);
        assert_eq!((u32_at(&i, 0x08), u32_at(&i, 0x0C)), (Some(0x1234_5678), Some(2)));
        assert_eq!([0x10, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28].map(|at| u32_at(&i, at).unwrap()), [NONE_HASH, 0, NONE_HASH, 0, NONE_HASH, 0, 0], "and no other");
    }

    #[test]
    fn a_squad_of_named_members_counts_its_placements_too() {
        let mut e = RowEncoders::new();
        e.set_squad_generation(true);
        let squad = |named: bool, placed: i64| json!({"wave": 0, "bodies": 0, "roster": [0], "placedAt": placed, "named": named});
        assert_eq!(sent(&mut e, squad(true, 5)), (1, 0, 0, vec![0]));
        assert_eq!(sent(&mut e, squad(false, 5)), (2, 0, 0, vec![0]), "removed");
        assert_eq!(sent(&mut e, squad(true, 9)), (3, 0, 0, vec![0]), "placed again");
    }

    #[test]
    fn a_named_member_is_erased_killed_and_made_again() {
        let mut e = RowEncoders::new();
        e.set_squad_generation(true);
        let key = RowKey { group: 7, kind: KIND_ACTOR, index: 2 };
        let sent = |e: &mut RowEncoders, state: Value| {
            let Encoded::Row(Row { a: Some((_, i)), .. }) = e.encode(key, "actor", &state, None, CTX, &map) else { return None };
            Some((u32_at(&i, 0).unwrap(), i[4] as i8, i[6], u32_at(&i, ACTOR_SCRIPT).unwrap()))
        };
        assert_eq!(sent(&mut e, json!({"placed": false})), None, "never placed: the client's own default");
        let order = json!({"cookie": 9, "atoms": [{"atom": "sleep", "seconds": 1}]});
        assert_eq!(sent(&mut e, json!({"placed": true, "commandScript": order})), Some((1, 0, 1, 9)));
        assert_eq!((e.actor_incarnation(&key, 1), e.actor_incarnation(&key, 0)), (Some(1), None));
        assert_eq!(sent(&mut e, json!({"placed": false, "commandScript": order})), Some((2, 0, 0, 0)), "erased, its orders gone");
        assert_eq!(e.actor_incarnation(&key, 2), None, "nobody stands");
        assert_eq!(sent(&mut e, json!({"placed": true})), Some((3, 0, 1, 0)));
        assert_eq!((e.actor_incarnation(&key, 3), e.actor_incarnation(&key, 1)), (Some(1), None), "the scripts' own incarnation comes back");
        assert_eq!(sent(&mut e, json!({"placed": true, "incarnation": 2})), Some((4, 0, 1, 0)), "placed while it stands");
        assert_eq!(e.actor_incarnation(&key, 4), Some(2));
        assert_eq!(sent(&mut e, json!({"placed": true, "incarnation": 2, "kill": {"epoch": 1}})), Some((5, 1, 0, 0)), "killed");
        assert_eq!(sent(&mut e, json!({"placed": true, "incarnation": 2, "kill": {"epoch": 1}})), Some((5, 1, 0, 0)), "and stays so");
        assert_eq!(sent(&mut e, json!({"placed": true, "incarnation": 3, "kill": {"epoch": 1}})), Some((6, 0, 1, 0)));
        e.set_squad_generation(false);
        let mut e = RowEncoders::new();
        e.set_squad_generation(false);
        assert_eq!(sent(&mut e, json!({"placed": true, "incarnation": 2})), Some((2, -1, 1, 0)), "off: as before");
        assert_eq!(sent(&mut e, json!({"placed": false, "incarnation": 2})), None);
    }

    /// An engine for an activity `D1_AH_SCRIPTS_ROWS_ACTIVITIES` does not name, or one it names.
    fn run_of(activity: u32) -> RowEncoders {
        let mut e = RowEncoders::new();
        e.set_squad_generation(true);
        e.set_hop_ons(false);
        e.set_rows_activities(vec![12]);
        e.for_activity(activity);
        e
    }

    fn image(e: &mut RowEncoders, kind: u8, name: &str, state: Value) -> Option<Vec<u8>> {
        let key = RowKey { group: 7, kind, index: 3 };
        match e.encode(key, name, &state, None, CTX, &map) {
            Encoded::Row(Row { a, .. }) => a.map(|(_, i)| i),
            other => panic!("{other:?}"),
        }
    }

    /// The Iron Tomb's cores, 29 Dec (56578, lab): pulled and carried, and no report ever named the one who had them.
    #[test]
    fn in_every_activity_an_object_to_carry_says_so() {
        for (activity, snapped) in [(12, 1), (7, 0)] {
            let mut e = run_of(activity);
            let mut count = |c: Value| u32_at(&image(&mut e, KIND_OBJECT, "object", json!({"incarnation": 1, "present": true, "commands": [c]})).unwrap(), COMMAND_COUNT);
            assert_eq!(count(json!({"device": {"channels": []}})), Some(snapped), "{activity}: a device alone stays with the rows");
            assert_eq!(count(json!({"carry": true})), Some(1), "{activity}");
        }
    }

    #[test]
    fn in_every_activity_a_squad_leaves_and_can_come_again() {
        let mut e = run_of(7);
        assert!(!e.squad_generation() && !e.zones_hold() && !e.rows() && e.object_countdown == super::object_countdown_knob());
        let mut plain = RowEncoders::new();
        plain.set_squad_generation(false);
        let squad = |wave: u64, n: i64, placed: i64, killed: i64| {
            json!({"wave": wave, "bodies": n, "roster": [n], "placedAt": placed, "killed": killed, "spawnMode": 3,
                "objective": {"bundle": 7, "typeId": 3, "typeIndex": 1}, "drop": {"id": 1, "squads": [{"bundle": 7, "typeId": 1, "typeIndex": 6}]}})
        };
        // First placement, more, fewer and a new wave: byte for byte as without the generations.
        for state in [squad(0, 5, 10, 0), squad(0, 6, 20, 0), squad(0, 3, 20, 0), squad(1, 3, 30, 0)] {
            assert_eq!(image(&mut e, KIND_SQUAD, "squad", state.clone()), image(&mut plain, KIND_SQUAD, "squad", state));
        }
        let sent = |e: &mut RowEncoders, state: Value| {
            let i = image(e, KIND_SQUAD, "squad", state).unwrap();
            assert_eq!((u32_at(&i, 0x60), i[0x75], u32_at(&i, 0x70)), (Some(0), 0, Some(0)), "nothing else of the generations");
            (u32_at(&i, 0x44).unwrap(), i[0x74] as i8, i16::from_le_bytes([i[0x30], i[0x31]]))
        };
        assert_eq!(sent(&mut e, squad(1, 0, 30, 0)), (3, 0, 0), "removed");
        assert_eq!(sent(&mut e, squad(1, 3, 40, 0)), (4, 0, 3), "placed again, and still says the old ones go");
        assert_eq!(sent(&mut e, squad(1, 4, 50, 0)), (4, 0, 4), "a refill");
        assert_eq!(sent(&mut e, squad(1, 4, 50, 1)), (5, 1, 0), "killed");
        assert_eq!(sent(&mut e, squad(1, 4, 50, 1)), (5, 1, 0), "and stays so");
        assert_eq!(sent(&mut e, squad(1, 5, 60, 1)), (6, 1, 5), "placed after the kill");
        assert_eq!(sent(&mut e, squad(2, 5, 70, 1)), (7, -1, 5), "a wave on top");
        // The sidecar takes a killed squad's bodies back: still a kill, and it comes again.
        assert_eq!(sent(&mut e, squad(2, 5, 70, 2)), (8, 1, 0), "killed");
        assert_eq!(sent(&mut e, squad(2, 0, 70, 2)), (8, 1, 0), "emptied");
        assert_eq!(sent(&mut e, squad(2, 5, 80, 2)), (9, 1, 5), "placed again");
    }

    #[test]
    fn a_squad_that_is_taken_away_empties_all_its_cells() {
        let counts = |e: &mut RowEncoders, state: Value| {
            let i = image(e, KIND_SQUAD, "squad", state).unwrap();
            let n = u32_at(&i, 0x2C).unwrap() as usize;
            (u32_at(&i, 0x44).unwrap(), (0..n).map(|c| i16::from_le_bytes([i[0x30 + 2 * c], i[0x31 + 2 * c]])).collect::<Vec<_>>())
        };
        let mut wiped = run_of(7);
        counts(&mut wiped, json!({"wave": 0, "roster": [2, 1, 2], "placedAt": 5}));
        let Some((_, i)) = wiped.take_away(&RowKey { group: 7, kind: KIND_SQUAD, index: 3 }).unwrap().a else { panic!() };
        assert_eq!((u32_at(&i, 0x2C), &i[0x30..0x40]), (Some(8), &[0; 16][..]), "a wipe: nobody in any cell the client takes");
        let mut e = run_of(7);
        let mut counts = |state: Value| counts(&mut e, state);
        assert_eq!(counts(json!({"wave": 0, "roster": [2, 1, 2], "placedAt": 5})), (1, vec![2, 1, 2]));
        assert_eq!(counts(json!({"wave": 0, "bodies": 0, "placedAt": 5})), (2, vec![0, 0, 0]), "removed");
        assert_eq!(counts(json!({"wave": 0, "bodies": 0, "placedAt": 5, "task": 3})), (2, vec![0, 0, 0]), "and stays so");
        assert_eq!(counts(json!({"wave": 0, "roster": [1, 1], "placedAt": 9})), (3, vec![1, 1, 0]), "placed again");
    }

    #[test]
    fn a_squad_that_stands_through_its_member_asks_for_nobody_and_leaves_him_alone() {
        // The Fallen Walker's: its member is made from his own row, and the squad has his orders.
        let mut e = run_of(7);
        let mut sent = |state: Value| {
            let i = image(&mut e, KIND_SQUAD, "squad", state).unwrap();
            (u32_at(&i, 0x44).unwrap(), i[0x74] as i8, u32_at(&i, 0x2C).unwrap(), u16::from_le_bytes([i[0x30], i[0x31]]), u32_at(&i, 0x6C).unwrap())
        };
        assert_eq!(sent(json!({"wave": 0, "roster": [0], "named": true, "placedAt": 5, "task": 2, "taskInfluencer": 3})), (1, -1, 1, 0, 2));
        assert_eq!(sent(json!({"wave": 0, "roster": [0], "named": true, "placedAt": 5, "task": 0, "taskInfluencer": 1})), (1, -1, 1, 0, 0), "other orders");
        assert_eq!(sent(json!({"wave": 1, "roster": [0], "named": true, "placedAt": 9, "task": 2, "taskInfluencer": 3})), (2, -1, 1, 0, 2), "the next one stays");
    }

    #[test]
    fn in_every_activity_a_named_member_leaves_once_it_is_removed_or_killed() {
        let mut e = run_of(7);
        let mut plain = RowEncoders::new();
        plain.set_squad_generation(false);
        let member = |placed: bool, incarnation: u32| json!({"placed": placed, "incarnation": incarnation, "spawnMode": 3});
        let key = RowKey { group: 7, kind: KIND_ACTOR, index: 3 };
        for state in [member(false, 1), member(true, 1), member(true, 2)] {
            assert_eq!(image(&mut e, KIND_ACTOR, "actor", state.clone()), image(&mut plain, KIND_ACTOR, "actor", state));
        }
        assert_eq!(e.actor_incarnation(&key, 9), Some(9), "the client's own, as before");
        let sent = |e: &mut RowEncoders, state: Value| {
            let i = image(e, KIND_ACTOR, "actor", state).unwrap();
            (u32_at(&i, 0).unwrap(), i[4] as i8, i[5], i[6])
        };
        assert_eq!(sent(&mut e, member(false, 2)), (3, 0, 0, 0), "erased");
        assert_eq!(sent(&mut e, member(true, 2)), (4, 0, 0, 1), "and comes again");
        assert_eq!((e.actor_incarnation(&key, 4), e.actor_incarnation(&key, 2)), (Some(2), None));
        assert_eq!(sent(&mut e, json!({"placed": true, "incarnation": 2, "kill": {"epoch": 1}})), (5, 1, 0, 0), "killed");
        // Killed without having been removed.
        let mut e = run_of(7);
        image(&mut e, KIND_ACTOR, "actor", json!({"placed": true}));
        assert_eq!(sent(&mut e, json!({"placed": true, "kill": {"epoch": 1}})), (2, 1, 0, 0));
    }

    /// kill() in a raid: the script's kill, then the sidecar taking the bodies back.
    #[test]
    fn a_killed_squad_stays_killed_when_its_bodies_are_taken_back() {
        let mut e = run_of(12);
        let mut sent = |n: i64, placed: i64, killed: i64| {
            let i = image(&mut e, KIND_SQUAD, "squad", json!({"wave": 0, "bodies": n, "roster": [n], "placedAt": placed, "killed": killed})).unwrap();
            (u32_at(&i, 0x44).unwrap(), i[0x74] as i8)
        };
        assert_eq!(sent(3, 1, 0), (1, 0));
        assert_eq!(sent(3, 1, 1), (2, 1), "killed");
        assert_eq!(sent(0, 1, 1), (2, 1), "not erased");
        assert_eq!(sent(3, 5, 1), (3, 0), "and comes again");
    }

    #[test]
    fn a_listed_activity_keeps_all_of_the_generations() {
        let mut listed = run_of(12);
        let mut all = RowEncoders::new();
        all.set_squad_generation(true);
        all.set_hop_ons(false);
        assert!(listed.squad_generation());
        for n in [5, 3, 0, 2] {
            let state = json!({"wave": 0, "bodies": n, "roster": [n], "placedAt": 1, "spawnMode": 3});
            assert_eq!(image(&mut listed, KIND_SQUAD, "squad", state.clone()), image(&mut all, KIND_SQUAD, "squad", state));
        }
    }

    #[test]
    fn without_the_knob_a_squad_goes_out_as_before() {
        let mut e = RowEncoders::new();
        e.set_squad_generation(false);
        assert_eq!(sent(&mut e, json!({"wave": 2, "bodies": 3, "placedAt": 1, "killed": 1})), (3, -1, 0, vec![3]));
        assert!(e.squad_wire(&KEY).is_none());
    }
}

#[cfg(test)]
mod hop_on_tests {
    use super::*;
    use serde_json::json;

    const CTX: EncodeContext = EncodeContext { stamp_tick: 100, machine: 0 };

    fn map(v: &Value) -> Option<MappedRef> {
        Some(MappedRef { group: 7, kind: v.get("typeId")?.as_u64()? as u8, index: v.get("typeIndex")?.as_i64()? as i16 })
    }
    fn item(kind: u8, index: i16) -> Value {
        json!({"bundle": 7, "typeId": kind, "typeIndex": index})
    }
    fn image(e: &mut RowEncoders, kind: u8, name: &str, state: Value) -> Vec<u8> {
        let Encoded::Row(Row { a: Some((_, image)), .. }) = e.encode(RowKey { group: 7, kind, index: 1 }, name, &state, None, CTX, &map) else { panic!("no {name} value") };
        image
    }

    #[test]
    fn a_filter_lists_its_predicates_in_order() {
        let mut e = RowEncoders::new();
        e.set_hop_ons(true);
        let i = image(&mut e, KIND_OBJECT_FILTER, "objectFilter", json!({"predicates": [
            {"kind": "allPlayers"},
            {"kind": "slotObject", "item": item(KIND_VOLUME, 12), "remove": true},
            {"kind": "squadMembers", "item": item(KIND_SQUAD, 5)},
            {"kind": "slotObject", "item": item(KIND_ACTOR, 6)},
            {"kind": "slotObject", "item": item(KIND_OBJECT, 9), "remove": true},
            {"kind": "playersWithActivityFlag", "flagNameHash": 0x1234_5678u32},
        ]}));
        assert_eq!((i.len(), u32_at(&i, 0)), (400, Some(6)));
        let at = |n: usize| (u32_at(&i, 0x10 + 0x30 * n).unwrap(), i[0x20 + 0x30 * n], i[0x21 + 0x30 * n], u32_at(&i, 0x24 + 0x30 * n).unwrap(), i[0x28 + 0x30 * n], i16::from_le_bytes([i[0x2A + 0x30 * n], i[0x2B + 0x30 * n]]));
        assert_eq!(at(0).0, TAG_PREDICATE_PLAYERS);
        assert_eq!(at(1), (TAG_PREDICATE_VOLUME, 1, 0, 7, KIND_VOLUME, 12), "what is not inside is taken out");
        assert_eq!(at(2), (TAG_PREDICATE_SQUAD, 0, 0, 7, KIND_SQUAD, 5));
        assert_eq!(at(3), (TAG_PREDICATE_MEMBER, 0, 0, 7, KIND_ACTOR, 6));
        assert_eq!(at(4), (TAG_PREDICATE_OBJECT, 1, 0, 7, KIND_OBJECT, 9));
        assert_eq!((at(5).0, at(5).3), (TAG_FLAG_PREDICATE, 0x1234_5678));
        // One player, who carries a status, and everybody but those who stand in a volume.
        let i = image(&mut e, KIND_OBJECT_FILTER, "objectFilter", json!({"predicates": [
            {"kind": "player", "item": item(KIND_PLAYER_BUNDLE, 5)},
            {"kind": "status", "statusNameHash": 0x9136_5CEAu32, "remove": true},
            {"kind": "volume", "item": item(KIND_VOLUME, 12), "remove": true, "inside": true},
        ]}));
        let at = |n: usize| (u32_at(&i, 0x10 + 0x30 * n).unwrap(), i[0x20 + 0x30 * n], i[0x21 + 0x30 * n], u32_at(&i, 0x24 + 0x30 * n).unwrap(), i[0x28 + 0x30 * n]);
        assert_eq!(at(0), (TAG_PREDICATE_PLAYER, 0, 0, 7, KIND_PLAYER_BUNDLE));
        assert_eq!((at(1).0, at(1).1, at(1).3), (TAG_PREDICATE_STATUS, 1, 0x9136_5CEA));
        assert_eq!(at(2), (TAG_PREDICATE_VOLUME, 1, 1, 7, KIND_VOLUME));
        let nobody = json!({"predicates": [{"kind": "player"}]});
        assert!(matches!(e.encode(RowKey { group: 7, kind: KIND_OBJECT_FILTER, index: 1 }, "objectFilter", &nobody, None, CTX, &map), Encoded::Unsupported(_)));
        // An empty filter is a value too: a cleared one matches nothing.
        assert_eq!(u32_at(&image(&mut e, KIND_OBJECT_FILTER, "objectFilter", json!({"predicates": []})), 0), Some(0));
        let odd = json!({"predicates": [{"kind": "slotObject", "item": item(KIND_CINEMATIC, 1)}]});
        assert!(matches!(e.encode(RowKey { group: 7, kind: KIND_OBJECT_FILTER, index: 1 }, "objectFilter", &odd, None, CTX, &map), Encoded::Unsupported(_)));
    }

    #[test]
    fn a_hop_on_reads_a_filter_or_every_player_or_nothing() {
        let mut e = RowEncoders::new();
        e.set_hop_ons(true);
        let i = image(&mut e, KIND_HOP_ON, "hopOn", json!({"filter": item(KIND_OBJECT_FILTER, 4)}));
        assert_eq!((i.len(), i[0], u32_at(&i, 8), i[12], i16::from_le_bytes([i[14], i[15]])), (HOP_ON_LEN, 0, Some(7), KIND_OBJECT_FILTER, 4));
        assert_eq!(u32_at(&i, 0x10), Some(u32::MAX));
        let i = image(&mut e, KIND_HOP_ON, "hopOn", json!({"filter": null, "players": true, "once": true, "trigger": 3}));
        assert_eq!((i[0], u32_at(&i, 4), i[12], u32_at(&i, 0x10), u32_at(&i, 0x20)), (1, Some(3), 0xFF, Some(TAG_HOP_ON_SET), Some(TAG_HOP_ON_PLAYERS)));
        let i = image(&mut e, KIND_HOP_ON, "hopOn", json!({"volume": item(KIND_VOLUME, 12)}));
        assert_eq!((i[12], u32_at(&i, 0x10), u32_at(&i, 0x20), u32_at(&i, 0x30), i[0x34]), (0xFF, Some(TAG_HOP_ON_SET), Some(TAG_HOP_ON_VOLUME), Some(7), KIND_VOLUME));
        e.set_hop_ons(false);
        assert!(matches!(e.encode(RowKey { group: 7, kind: KIND_HOP_ON, index: 1 }, "hopOn", &json!({}), None, CTX, &map), Encoded::Unsupported(_)));
    }

    /// What a relic is told: that it can be carried, and its marker, which shows once somebody has it.
    #[test]
    fn a_relic_has_a_marker_beside_what_makes_it_one_to_carry() {
        let mut b = vec![0u8; 240];
        assert!(set_object_commands(&mut b, &[json!({"carry": true}), json!({"marker": {"shown": true, "which": 11}})]));
        assert_eq!((u32_at(&b, 0x20), u32_at(&b, 0x30), u32_at(&b, 0x70)), (Some(2), Some(TAG_CARRY_COMMAND), Some(TAG_MARKER_COMMAND)));
        // It shows, to everybody, as the content draws it, with number 11.
        assert_eq!((b[0x80], u32_at(&b, 0x84), b[0x88], b[0x8C]), (1, Some(NONE_HASH), 0xFF, 0xFF));
        assert_eq!((u32_at(&b, 0x90), u32_at(&b, 0x94), u32_at(&b, 0x98)), (Some(NONE_HASH), Some(11), Some(0)));
    }

    /// Acolytes that put down their Eyes: the squad's row names the other squad and counts the drops.
    #[test]
    fn a_squad_names_the_squad_its_members_put_down() {
        let mut e = RowEncoders::new();
        e.set_squad_generation(true);
        let state = json!({"wave": 0, "roster": [2], "bodies": 2, "placedAt": 5, "spawnMode": 2});
        let i = image(&mut e, KIND_SQUAD, "squad", state.clone());
        assert_eq!((u32_at(&i, 0x58), i[0x5C], u32_at(&i, 0x70), i[0x75]), (Some(NONE_HASH), 0xFF, Some(0), 2));
        let mut with = state;
        with["drop"] = json!({"id": 3, "squads": [item(KIND_SQUAD, 14)]});
        let i = image(&mut e, KIND_SQUAD, "squad", with);
        assert_eq!((u32_at(&i, 0x58), i[0x5C], i16::from_le_bytes([i[0x5E], i[0x5F]]), u32_at(&i, 0x70)), (Some(7), KIND_SQUAD, 14, Some(3)));
    }

    /// A hard raid asks for the hard version of every enemy, the normal one for none.
    #[test]
    fn a_hard_activity_takes_the_squads_hard_version() {
        let mut e = RowEncoders::new();
        e.hard_activities = vec![16];
        let state = json!({"wave": 0, "roster": [2], "bodies": 2, "placedAt": 5});
        let version = |e: &mut RowEncoders, activity: u32| {
            e.for_activity(activity);
            image(e, KIND_SQUAD, "squad", state.clone())[SQUAD_VERSION]
        };
        assert_eq!((version(&mut e, 15), version(&mut e, 16), version(&mut e, 15)), (0, 1, 0));
    }

    /// A zone names the filter that says who counts; a trigger group the volume its script bound it to.
    #[test]
    fn zones_and_trigger_groups_name_their_rows() {
        let mut e = RowEncoders::new();
        e.set_hop_ons(true);
        let named = |i: &[u8]| (u32_at(i, 0), i[4], i16::from_le_bytes([i[6], i[7]]), i[8]);
        for (kind, name) in [(KIND_SAFE_ZONE, "safeZone"), (KIND_PLAYER_MONITOR, "playerMonitor")] {
            let i = image(&mut e, kind, name, json!({"filter": item(KIND_OBJECT_FILTER, 9)}));
            assert_eq!((i.len(), named(&i)), (12, (Some(7), KIND_OBJECT_FILTER, 9, 1)));
            assert_eq!(named(&image(&mut e, kind, name, json!({"filter": null}))), (Some(NONE_HASH), 0xFF, -1, 0));
        }
        let i = image(&mut e, KIND_TRIGGER_GROUP, "triggerGroup", json!({"state": 1, "volume": item(KIND_VOLUME, 3)}));
        assert_eq!((i.len(), named(&i)), (12, (Some(7), KIND_VOLUME, 3, 1)));
        // Without one the row keeps what it had.
        assert_eq!(named(&image(&mut e, KIND_TRIGGER_GROUP, "triggerGroup", json!({"state": 0}))).3, 0);
        e.set_hop_ons(false);
        // A public area's monitor that is for one player.
        (e.rows_wanted, e.public_area) = ((true, true), true);
        assert_eq!(named(&image(&mut e, KIND_PLAYER_MONITOR, "playerMonitor", json!({"filter": item(KIND_OBJECT_FILTER, 9)}))), (Some(7), KIND_OBJECT_FILTER, 9, 1));
        let all = RowKey { group: 7, kind: KIND_PLAYER_MONITOR, index: 1 };
        assert!(matches!(e.encode(all, "playerMonitor", &json!({"filter": null}), None, CTX, &map), Encoded::Unsupported(_)));
        (e.rows_wanted, e.public_area) = ((false, false), false);
        let bound = json!({"state": 1, "volume": item(KIND_VOLUME, 3)});
        assert_eq!(image(&mut e, KIND_TRIGGER_GROUP, "triggerGroup", bound), image(&mut e, KIND_TRIGGER_GROUP, "triggerGroup", json!({"state": 1})), "without the row knobs the row is what it was");
        assert!(matches!(e.encode(RowKey { group: 7, kind: KIND_SAFE_ZONE, index: 1 }, "safeZone", &json!({}), None, CTX, &map), Encoded::Unsupported(_)));
    }

    #[test]
    fn what_is_carried_holds_in_an_activity_the_list_does_not_name() {
        let mut e = RowEncoders::new();
        e.set_squad_generation(true);
        e.set_carriers(true);
        e.set_rows_activities(vec![12, 13]);
        e.for_activity(204);
        assert!(e.carries() && !e.squad_generation() && !e.rows());
    }

    /// A mission (no generations of its own, no public area): the carriers change no row of what nothing drops, but that a respawned squad says so.
    #[test]
    fn a_missions_rows_that_nothing_drops_are_as_without_the_carriers() {
        let mission = |carriers: bool| {
            let mut e = RowEncoders::new();
            e.set_squad_generation(true);
            e.set_carriers(carriers);
            e.set_rows_activities(vec![12]);
            e.for_activity(204);
            e
        };
        let (mut with, mut without) = (mission(true), mission(false));
        let mut row = |kind: u8, name: &str, index: i16, state: Value| {
            let key = RowKey { group: 7, kind, index };
            // What the sidecar adds to these rows with the carriers on: a respawned squad's mode 2.
            let mut marked = state.clone();
            if kind == KIND_SQUAD {
                marked["spawnMode"] = json!(2);
            }
            let Encoded::Row(a) = with.encode(key, name, &marked, None, CTX, &map) else { panic!("no row") };
            let Encoded::Row(mut b) = without.encode(key, name, &state, None, CTX, &map) else { panic!("no row") };
            if kind == KIND_SQUAD {
                let (_, image) = b.a.as_mut().expect("a squad value");
                assert_eq!(std::mem::replace(&mut image[0x75], 2), 0);
            }
            assert_eq!(a.a, b.a, "{state}");
            assert!(!with.holds(&key));
        };
        // Placed, respawned, reinforced, killed, placed again, removed.
        for (wave, bodies, killed) in [(0, 3, 0), (1, 3, 0), (1, 5, 0), (1, 0, 1), (2, 3, 1), (2, 0, 1)] {
            row(KIND_SQUAD, "squad", 6, json!({"wave": wave, "bodies": bodies, "roster": [bodies], "placedAt": 5, "killed": killed}));
        }
        // A named member: placed, killed, placed again, removed, back.
        for (placed, incarnation, epoch) in [(true, 1, 0), (true, 1, 1), (true, 2, 1), (false, 2, 1), (true, 3, 1)] {
            row(KIND_ACTOR, "actor", 5, json!({"placed": placed, "incarnation": incarnation, "kill": {"epoch": epoch}}));
        }
    }

    /// A mission's carrier and what it drops say so from the drop on; let go, the squad stays with its mode 2.
    #[test]
    fn a_missions_dropped_rows_go_out_carried() {
        let mut e = RowEncoders::new();
        e.set_squad_generation(true);
        e.set_carriers(true);
        e.set_rows_activities(vec![12]);
        e.for_activity(204);
        let squad = |e: &mut RowEncoders, mode: u64| {
            let state = json!({"wave": 0, "roster": [3], "placedAt": 5, "spawnMode": mode});
            let Encoded::Row(Row { a: Some((_, i)), .. }) = e.encode(RowKey { group: 7, kind: KIND_SQUAD, index: 6 }, "squad", &state, None, CTX, &map) else { panic!("no squad value") };
            i[0x75]
        };
        assert_eq!((squad(&mut e, 2), squad(&mut e, 3), squad(&mut e, 2)), (2, 3, 2));
        let key = RowKey { group: 7, kind: KIND_ACTOR, index: 5 };
        let ship = |e: &mut RowEncoders, state: Value| {
            let Encoded::Row(Row { a: Some((_, i)), .. }) = e.encode(key, "actor", &state, None, CTX, &map) else { panic!("no member row") };
            (u32_at(&i, ACTOR_DROP).unwrap(), u32_at(&i, ACTOR_DROP_ID).unwrap())
        };
        assert_eq!(ship(&mut e, json!({"placed": true})), (0, 0));
        assert!(!e.holds(&key));
        assert_eq!(ship(&mut e, json!({"placed": true, "drop": {"id": 1, "squads": [{"bundle": 7, "typeId": 1, "typeIndex": 6}]}})), (1, 1));
        assert!(e.holds(&key));
    }

    #[test]
    fn a_bound_zone_goes_out_with_its_volume_in_every_activity() {
        let mut e = RowEncoders::new();
        e.set_hop_ons(true);
        e.set_rows_activities(vec![12, 13]);
        e.for_activity(302);
        assert!(!e.rows(), "an activity the list does not name");
        let bound = json!({"state": 1, "volume": item(KIND_VOLUME, 3)});
        let i = image(&mut e, KIND_TRIGGER_GROUP, "triggerGroup", bound.clone());
        assert_eq!((u32_at(&i, 0), i[4], i[8]), (Some(7), KIND_VOLUME, 1));
        e.set_hop_ons(false);
        e.set_squad_generation(false);
        e.for_activity(302);
        assert_eq!(image(&mut e, KIND_TRIGGER_GROUP, "triggerGroup", bound), image(&mut e, KIND_TRIGGER_GROUP, "triggerGroup", json!({"state": 1})), "nothing wanted: as before");
    }

    #[test]
    fn a_timer_row_runs_from_its_start() {
        let mut e = RowEncoders::new();
        e.set_hop_ons(true);
        // A test length: 12 s, started at tick 40.
        let i = image(&mut e, KIND_TIMER, "timer", json!({"running": {"seconds": 12, "startedAt": 40, "rate": 1.0, "progressBar": true}}));
        let ints: Vec<u32> = (1..6).filter_map(|k| u32_at(&i, 4 * k)).collect();
        assert_eq!((i.len(), i[0], ints, i[28]), (36, 1, vec![0, 120, 0, 120, 40], 1));
        assert_eq!(image(&mut e, KIND_TIMER, "timer", json!({"running": null})), vec![0u8; 36]);
    }

    #[test]
    fn an_ability_order_carries_its_name_argument_and_point() {
        let cs = json!({"cookie": 5, "atoms": [
            {"atom": "ability", "name": 11, "argument": 22, "point": item(45, 9), "marker": 2, "slot": 4, "end": {"kind": 0}},
            {"atom": "ability", "name": 33, "end": {"kind": 0}},
        ]});
        let (cookie, _, atoms) = command_script(&cs, &map).unwrap();
        assert_eq!((cookie, atoms.len(), atoms[0][0]), (5, 2, 9));
        let ints = |a: &[u8]| (u32_at(a, 0x10).unwrap(), u32_at(a, 0x14).unwrap(), u32_at(a, 0x18).unwrap(), u32_at(a, 0x1C).unwrap());
        assert_eq!(ints(&atoms[0]), (11, 22, 0, 7));
        assert_eq!((atoms[0][0x20], atoms[0][0x22], atoms[0][0x24], atoms[0][0x25]), (45, 9, 4, 2));
        assert_eq!(ints(&atoms[1]), (33, NONE_HASH, 0, NONE_HASH));
        assert_eq!((atoms[1][0x20], atoms[1][0x24], atoms[1][0x25]), (0xFF, 0xFF, 0xFF), "no point: no marker, any slot");
    }
}

#[cfg(test)]
mod tests {
    fn hex_str(b: &[u8]) -> String {
        b.iter().map(|x| format!("{x:02x}")).collect()
    }

    use super::*;
    use serde_json::json;

    /// A player's record takes the area and spawn state its client reported, and nothing else.
    #[test]
    fn the_sidecar_of_another_activity_starts_without_the_row_settings() {
        assert!(rows_sidecar_env(None, 302).is_empty() && rows_sidecar_env(Some(""), 302).is_empty(), "every activity");
        assert!(rows_sidecar_env(Some("12,13"), 13).is_empty());
        let left = |e: Vec<(String, String)>| e.into_iter().map(|(k, _)| k).collect::<Vec<_>>();
        let env = rows_sidecar_env(Some("12,13"), 302);
        assert_eq!(left(env.clone()), ROW_SETTINGS, "carriers and abilities stay as they are set");
        assert!(env.iter().all(|(k, v)| k.starts_with("D1_AH_SCRIPTS_") && v.is_empty()), "{env:?}");
    }

    #[test]
    fn a_players_report_is_mirrored_into_its_record() {
        let mut a = player_bundle_image([7; 8], false);
        let before = a.clone();
        let mut b = vec![0x55u8; PLAYER_BUNDLE_LEN]; // synthetic
        b[0..4].copy_from_slice(&7i32.to_le_bytes());
        b[8..0x0D].copy_from_slice(&[1, 1, 1, 2, 3]);
        mirror_player_state(&mut a, &b);
        assert_eq!((&a[0..4], &a[8..0x0D], a[0x48]), (&b[0..4], &b[8..0x0D], 1));
        let rest = |v: &[u8]| [&v[4..8], &v[0x0D..0x48], &v[0x49..]].concat();
        assert_eq!(rest(&a), rest(&before));
        assert!(set_player_party(&mut a, 3) && !set_player_party(&mut a, 3));
        mirror_player_state(&mut a, &b);
        assert_eq!(a[PLAYER_PARTY], 3, "a fireteam's size is not overwritten");
        assert!(set_player_party(&mut a, 1) && !set_player_party(&mut a, 0));
        mirror_player_state(&mut a, &b[..8]);
        assert_eq!(a[0], 7, "a short report changes nothing");
    }

    /// The mission form reproduces A Guardian Rises' working hand row for `0x4786C0E0/0xC/5`
    /// from a join identity naming the lab player (key `0xD100000000000201` at identity `+0x18`,
    /// little-endian as the join carries it).
    #[test]
    fn the_player_bundle_matches_the_working_hand_row() {
        let hand = "ffffffffc59d1c81010100000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000ffffffff00000000d100000000000201000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
        let mut identity = vec![0u8; 40];
        identity[0..8].copy_from_slice(&[9, 8, 7, 6, 5, 4, 3, 2]);
        identity[0x18..0x20].copy_from_slice(&0xD100_0000_0000_0201u64.to_le_bytes());
        let key = player_key_of_identity(&identity).unwrap();
        let image: String = player_bundle_image(key, true).iter().map(|b| format!("{b:02x}")).collect();
        assert_eq!(image, hand);
        assert_eq!(machine_of_identity(&identity), Some([9, 8, 7, 6, 5, 4, 3, 2]));
        let public = player_bundle_image(key, false);
        assert_eq!((public[8], public[9], &public[0x72..0x78]), (0, 0, &[0x00, 0xBC, 0xFF, 0xFF, 0xFF, 0xFF][..]));
        assert!(player_key_of_identity(&identity[..0x10]).is_none());
    }

    const CTX: EncodeContext = EncodeContext { stamp_tick: 200, machine: 14 };

    fn no_map(_: &Value) -> Option<MappedRef> {
        None
    }

    fn map(v: &Value) -> Option<MappedRef> {
        Some(MappedRef {
            group: v.get("bundle")?.as_u64()? as u32 ^ 0xFFFF_0000,
            kind: v.get("typeId")?.as_u64()? as u8,
            index: v.get("typeIndex")?.as_i64()? as i16,
        })
    }

    fn image(e: &Encoded) -> &[u8] {
        match e {
            Encoded::Row(Row { a: Some((_, i)), .. }) => i,
            other => panic!("not an A image: {other:?}"),
        }
    }

    #[test]
    fn lifetime_states_map_as_the_live_hosts_numbered_them() {
        let gameplay: Vec<_> = (0..=7).map(|s| lifetime_wire_state(s, EndKind::Gameplay)).collect();
        assert_eq!(gameplay, [Some(1), Some(2), Some(3), Some(4), None, Some(6), Some(7), None]);
        let cinematic: Vec<_> = (0..=7).map(|s| lifetime_wire_state(s, EndKind::Cinematic)).collect();
        assert_eq!(cinematic, [Some(1), Some(2), Some(3), Some(4), None, Some(6), Some(8), None]);
    }

    #[test]
    fn the_lifetime_image_is_the_audited_one_until_a_mission_phase_is_given() {
        let plain = lifetime_image(4, Some((0, 0xC2DA_CAF7)), None);
        let audited = d1_oracle::sensor::SensorPhaseUpdate {
            gen: 0, name_hash: 1, name_i8: 0x10, name_sub: 3, phase: 4, tail: Some((0, 0xC2DA_CAF7)),
            clients: Vec::new(), authority: None,
        }
        .value_image();
        assert_eq!(plain, audited);
        let p = MissionPhase { index: 1, name_hash: crate::incident_catalog::fnv1("cine_107_twr_phase"), bubble: 3 };
        let with = lifetime_image(4, Some((0, 0xC2DA_CAF7)), Some(p));
        assert_eq!(&with[4..16], [1, 0, 0, 0, 0xFF, 0x27, 0x7D, 0xD7, 3, 0, 0, 0]);
        assert_eq!((with[0], &with[16..]), (4, &plain[16..]));
    }

    #[test]
    fn a_cinematic_advances_its_counter_only_when_it_starts_or_stops() {
        let mut e = RowEncoders::new();
        let key = RowKey { group: 0x2FE7_DBE6, kind: 6, index: 0 };
        let idle = e.encode(key, "cinematic", &json!({}), None, CTX, &no_map);
        assert_eq!(&image(&idle)[0..9], [0, 0, 0, 0, 1, 0, 0, 0, 0], "idle at counter 1");
        let again = e.encode(key, "cinematic", &json!({}), None, CTX, &no_map);
        assert_eq!(idle, again, "an unchanged state keeps the counter");
        let play = e.encode(key, "cinematic", &json!({"playing": {"startedAt": 9000}}), None, CTX, &no_map);
        assert_eq!(&image(&play)[0..9], [199, 0, 0, 0, 2, 0, 0, 0, 1], "start = stamp - 1, counter 2, playing");
        assert_eq!(&image(&play)[0xC..0x15], [0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0, 0xFF, 0xFF, 0xFF]);
        let done = e.encode(key, "cinematic", &json!({}), None, CTX, &no_map);
        assert_eq!(&image(&done)[0..9], [0, 0, 0, 0, 3, 0, 0, 0, 0]);
        // A served image's own counter is where a row starts.
        let served = Row { has_a: true, has_b: false, a: Some((TAG_CINEMATIC, { let mut b = cinematic_default(); b[4] = 4; b })), b: None };
        let other = RowKey { index: 1, ..key };
        let p = e.encode(other, "cinematic", &json!({"playing": {"startedAt": 1}}), Some(&served), CTX, &no_map);
        assert_eq!(image(&p)[4], 5);
        assert!(matches!(e.encode(RowKey { kind: 5, ..key }, "cinematic", &json!({}), None, CTX, &no_map), Encoded::Unsupported(_)));
    }

    #[test]
    fn triggers_squads_objects_and_objectives_write_only_their_mapped_fields() {
        let mut e = RowEncoders::new();
        e.set_objective_incoming_mode(None);
        let t = e.encode(RowKey { group: 1, kind: 29, index: 34 }, "playerTrigger", &json!({"armedAt": 0x12345, "enabled": true}), None, CTX, &no_map);
        assert_eq!(image(&t), [1, 0, 0, 0, 0x45, 0x23, 1, 0]);
        let t = e.encode(RowKey { group: 1, kind: 29, index: 34 }, "playerTrigger", &json!({"armedAt": 0, "enabled": true}), None, CTX, &no_map);
        assert_eq!(image(&t), [1, 0, 0, 0, 1, 0, 0, 0], "armed stays nonzero");

        let sq = RowKey { group: 0xFC0E_45A3, kind: 1, index: 21 };
        let unplaced = e.encode(sq, "squad", &json!({"carried": false, "wave": 0}), None, CTX, &map);
        assert_eq!(unplaced, Encoded::Row(Row { has_a: true, has_b: false, a: None, b: None }));
        let placed = e.encode(sq, "squad", &json!({"carried": false, "wave": 1, "bodies": 1,
            "objective": {"bundle": 0x062D, "typeId": 3, "typeIndex": 4}, "task": 77}), None, CTX, &map);
        let i = image(&placed);
        assert_eq!(i.len(), 124);
        assert_eq!(&i[0..8], [0x2D, 0x06, 0xFF, 0xFF, 3, 0, 4, 0]);
        assert_eq!((u32_at(i, 0x2C), &i[0x30..0x32], u32_at(i, 0x44)), (Some(1), &[1u8, 0][..], Some(2)));
        assert_eq!((u32_at(i, 0x48), i[0x74]), (Some(NONE_HASH), 0xFF));

        // F46: BullShcript's place() leaves wave 0: the hangar's sq_m0_fallen_init_b as the offline
        // replay emits it, and as the live host sent squad 6 at 866 s (+0x10 one temperament
        // 0x8AEFBA13, cells [1], generation 1, influencer 2 at +0x68, task 1 at +0x6C).
        let init_b = e.encode(RowKey { group: 0x062D_D95D, kind: 1, index: 6 }, "squad", &json!({"carried": false, "wave": 0,
            "bodies": 1, "roster": [1], "temperaments": [2330966547u32], "task": 1, "taskInfluencer": 2, "placedAt": 1}), None, CTX, &map);
        let i = image(&init_b);
        assert_eq!((u32_at(i, 0x10), u32_at(i, 0x14), u32_at(i, 0x2C), &i[0x30..0x32]), (Some(1), Some(0x8AEF_BA13), Some(1), &[1u8, 0][..]));
        assert_eq!((u32_at(i, 0x44), u32_at(i, 0x68), u32_at(i, 0x6C)), (Some(1), Some(2), Some(1)));
        // The live unplaced layout (hangar squad 7 at 866 s, objective 0x062DD95D/3/4, three cells).
        let mut live7 = squad_unplaced_live();
        put_ref(&mut live7, 0, Some(MappedRef { group: 0x062D_D95D, kind: 3, index: 4 }));
        put_u32(&mut live7, 0x2C, 3);
        assert_eq!(hex_str(&live7), "5dd92d0603000400c59d1c81ff00ffff000000000000000000000000000000000000000000000000000000000300000000000000000000000000000000000000000000000000000000000000c59d1c81c59d1c81ff00ffffc59d1c81ff00ffff0100000000000000ffffffffffffffff0000000000000000c59d1c81");
        let unplaced0 = e.encode(sq, "squad", &json!({"carried": false, "wave": 0, "bodies": 0, "roster": [0, 0]}), None, CTX, &map);
        assert_eq!(unplaced0, Encoded::Row(Row { has_a: true, has_b: false, a: None, b: None }), "no bodies: still unplaced");

        // F46: an authored roster goes out as the live host's hangar squads did (sq_m0_fallen_2,
        // @member_counts dreg 1, shank 2: +0x2C 2 cells, +0x30 [1, 2], live 938 s).
        let hangar = RowKey { group: 0x062D_D95D, kind: 1, index: 12 };
        let placed = e.encode(hangar, "squad", &json!({"carried": false, "wave": 1, "roster": [1, 2]}), None, CTX, &map);
        let i = image(&placed);
        assert_eq!((u32_at(i, 0x2C), &i[0x30..0x36]), (Some(2), &[1u8, 0, 2, 0, 0, 0][..]));
        let named = e.encode(hangar, "squad", &json!({"carried": false, "wave": 2, "roster": [0, 3], "bodies": 3}), None, CTX, &map);
        assert_eq!((u32_at(image(&named), 0x2C), &image(&named)[0x30..0x34]), (Some(2), &[0u8, 0, 3, 0][..]), "the roster wins over bodies");

        let ob = e.encode(RowKey { group: 1, kind: 4, index: 2 }, "object", &json!({"incarnation": 3, "present": true, "device": {"position": 1, "revision": 1}}), None, CTX, &no_map);
        assert_eq!(&image(&ob)[0..0x14], &hex("030000000000000001000000c59d1c81ff00ffff"));
        // `+4` is which of its places the object appears at: a device's stamp never goes there.
        let mut third = image(&ob).to_vec();
        put_u32(&mut third, 4, 2);
        let held = Row { has_a: true, has_b: false, a: Some((TAG_OBJECT, third)), b: None };
        let moved = json!({"incarnation": 3, "present": true, "device": {"position": 0, "revision": 7}});
        let moved = e.encode(RowKey { group: 1, kind: 4, index: 2 }, "object", &moved, Some(&held), CTX, &no_map);
        assert_eq!((u32_at(image(&moved), 4), u32_at(image(&moved), 0x58)), (Some(2), Some(7)));
        // The live 2017 host's command from +0x20 to the third channel: channels 0 and 1 at rest,
        // channel 2 = (revision, 0, position).
        assert_eq!(
            &image(&ob)[0x20..0x64],
            &hex("010000000000000000000000000000009a27808000000000000000000000000000000000000000000000803f00000000000000000000000001000000000000000000803f")
        );
        // #1343: off, a countdown state changes nothing; on, a countdown of 30 s (a test length) from stamp
        // tick 200: count 1, the command 0x808027E9, the timer (0, 300, 0, 300, 200, 1.0); stopped 12 s in:
        // (0, 300, 120, 180, 320, 0.0).
        let plain = e.encode(RowKey { group: 1, kind: 4, index: 4 }, "object", &json!({"incarnation": 1, "present": true}), None, CTX, &no_map);
        let with = e.encode(RowKey { group: 1, kind: 4, index: 4 }, "object", &json!({"incarnation": 1, "present": true, "countdown": {"seconds": 30}}), None, CTX, &no_map);
        if !object_countdown_knob() {
            assert_eq!(image(&with), image(&plain), "off: what existing activities send is unchanged");
        }
        let mut i = image(&plain).to_vec();
        i.resize(i.len().max(0x70), 0);
        set_countdown_command(&mut i, 30.0, 200, None);
        assert_eq!((u32_at(&i, 0x20), u32_at(&i, 0x30), i[0x40], i[0x44]), (Some(1), Some(TAG_COUNTDOWN_COMMAND), 1, 1));
        assert_eq!((u32_at(&i, 0x48), u32_at(&i, 0x4C), u32_at(&i, 0x50), u32_at(&i, 0x54), u32_at(&i, 0x58)), (Some(0), Some(300), Some(0), Some(300), Some(200)));
        assert_eq!(&i[0x5C..0x60], &1.0f32.to_le_bytes());
        set_countdown_command(&mut i, 30.0, 200, Some(12.0));
        assert_eq!((u32_at(&i, 0x50), u32_at(&i, 0x54), u32_at(&i, 0x58)), (Some(120), Some(180), Some(320)));
        assert_eq!(&i[0x5C..0x60], &0.0f32.to_le_bytes());
        let plain = e.encode(RowKey { group: 1, kind: 4, index: 3 }, "object", &json!({"incarnation": 1, "present": true}), None, CTX, &no_map);
        assert_eq!(&image(&plain)[0..0x0C], &hex("010000000000000001000000"), "no device, +4 stays 0");

        let k = RowKey { group: 0x992B_B471, kind: 32, index: 7 };
        let active = e.encode(k, "playerObjective", &json!({"state": 2, "navPoints": [{"ref": {"bundle": 0x992B, "typeId": 0x2C, "typeIndex": 52}, "x": 0, "y": 0, "z": 0}]}), None, CTX, &map);
        let mut want = d1_oracle::sensor_objective::visible(0xFFFF_992B, 52, 14).unwrap();
        want[0] = 3;
        put_ref(&mut want, 4, None);
        assert_eq!(image(&active), want);
        let incoming = e.encode(k, "playerObjective", &json!({"state": 1, "navPoints": []}), None, CTX, &map);
        assert_eq!((image(&incoming)[0], image(&incoming)[0x40], u32_at(image(&incoming), 0x4C)), (1, 1, Some(14)));
        let done = e.encode(k, "playerObjective", &json!({"state": 3, "navPoints": []}), None, CTX, &map);
        assert_eq!(image(&done), d1_oracle::sensor_objective::cleared());
    }

    #[test]
    fn an_objective_counter_sends_current_total_and_a_none_source() {
        // Build 56578: the HUD draws the counter from +0x30 / +0x34 only when the source ref at +0x38 is none
        // (0x40b176, 0x1076c0); every other byte stays as the plain objective has it.
        let mut e = RowEncoders::new();
        let k = RowKey { group: 0x992B_B471, kind: 32, index: 7 };
        let plain = image(&e.encode(k, "playerObjective", &json!({"state": 2, "navPoints": []}), None, CTX, &no_map)).to_vec();
        let counted = image(&e.encode(k, "playerObjective",
            &json!({"state": 2, "navPoints": [], "progress": {"current": 1, "total": 3}}), None, CTX, &no_map)).to_vec();
        let mut want = plain.clone();
        want[0x30..0x34].copy_from_slice(&1i32.to_le_bytes());
        want[0x34..0x38].copy_from_slice(&3i32.to_le_bytes());
        put_ref(&mut want, 0x38, None);
        assert_eq!(counted, want);
        let none = image(&e.encode(k, "playerObjective", &json!({"state": 2, "navPoints": [], "progress": null}), None, CTX, &no_map)).to_vec();
        assert_eq!(none, plain, "no progress, no change");
    }

    #[test]
    fn a_nav_points_place_goes_out_with_it() {
        let k = RowKey { group: 0x992B_B471, kind: 32, index: 7 };
        let at = |x: f32, y: f32, z: f32| {
            let state = json!({"state": 2, "navPoints": [{"ref": {"bundle": 0x992B, "typeId": 0x2C, "typeIndex": 52}, "x": x, "y": y, "z": z}]});
            image(&RowEncoders::new().encode(k, "playerObjective", &state, None, CTX, &map)).to_vec()
        };
        let (none, some) = (at(0.0, 0.0, 0.0), at(10.5, -20.25, 30.75));
        let place: Vec<f32> = some[0x50..0x60].chunks(4).map(|c| f32::from_le_bytes(c.try_into().unwrap())).collect();
        assert_eq!(place, [10.5, -20.25, 30.75, 1.0]);
        assert_eq!((&some[..0x50], &some[0x5C..]), (&none[..0x50], &none[0x5C..]), "nothing else changes");
    }

    #[test]
    fn an_objective_shows_up_to_ten_waypoints() {
        let k = RowKey { group: 0x992B_B471, kind: 32, index: 7 };
        let shown = |n: i64| {
            let points: Vec<_> = (0..n).map(|i| json!({"ref": {"bundle": 0x992B, "typeId": KIND_OBJECT, "typeIndex": 50 + i}, "x": 1.5})).collect();
            image(&RowEncoders::new().encode(k, "playerObjective", &json!({"state": 2, "navPoints": points}), None, CTX, &map)).to_vec()
        };
        let (one, two, many) = (shown(1), shown(2), shown(12));
        assert_eq!(two[..0x80], one[..0x80], "the first stays as it was");
        assert_eq!((two[0x80], two[0x8C..0x90].to_vec(), two[0x90..0x94].to_vec()), (1, one[0x4C..0x50].to_vec(), vec![0; 4]), "the second is like it, without its place");
        assert_eq!((two[0xA4], two[0xA6], one[0x80..0xC0].to_vec()), (KIND_OBJECT, 51, vec![0; 0x40]));
        assert_eq!((many[0x280], many[0x2A6], many[0x2C0..].to_vec()), (1, 59, one[0x2C0..].to_vec()), "ten, and nothing behind them");
    }

    #[test]
    fn a_waypoint_says_its_area_and_is_for_everyone() {
        let k = RowKey { group: 0x992B_B471, kind: 32, index: 7 };
        let point = |i: i64| json!({"ref": {"bundle": 0x992B, "typeId": KIND_OBJECT, "typeIndex": i}});
        let mut there = point(51);
        there["area"] = json!(2);
        let mut e = RowEncoders::new();
        e.set_objective_no_path_hint(true);
        let both = image(&e.encode(k, "playerObjective", &json!({"state": 2, "navPoints": [point(50), there]}), None, CTX, &map)).to_vec();
        assert_eq!(both[4..12], [0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0, 0xFF, 0xFF], "no filter");
        assert_eq!((&both[0x4C..0x50], &both[0x8C..0x90]), (&[0xFF; 4][..], &[2, 0, 0, 0][..]));
    }

    #[test]
    fn a_public_events_marker_hangs_on_an_object_or_an_enemy_and_has_a_kind_of_its_own() {
        let k = RowKey { group: 0x992B_B471, kind: 32, index: 7 };
        let at = |public: bool, on: u8| {
            let mut e = RowEncoders::new();
            e.set_public_area(public);
            let state = json!({"state": 2, "navPoints": [{"ref": {"bundle": 0x992B, "typeId": on, "typeIndex": 52}}]});
            let i = image(&e.encode(k, "playerObjective", &state, None, CTX, &map)).to_vec();
            (i[OBJECTIVE_MARKER], i[0x64])
        };
        assert_eq!((at(true, KIND_OBJECT), at(true, 0x2C), at(false, KIND_OBJECT)), ((4, KIND_OBJECT), (1, 0x2C), (1, KIND_OBJECT)));
        assert_eq!((at(true, KIND_ACTOR), at(false, KIND_ACTOR)), ((4, KIND_ACTOR), (1, KIND_ACTOR)));
    }

    #[test]
    fn the_no_nav_knob_sends_the_objective_without_its_nav_point() {
        // #805: with D1_AH_OBJECTIVE_NO_NAV=1 an objective naming a nav point goes out as one with no navPoints.
        let k = RowKey { group: 0x992B_B471, kind: 32, index: 7 };
        let with_nav = json!({"state": 2, "navPoints": [{"ref": {"bundle": 0x992B, "typeId": 0x2C, "typeIndex": 52}, "x": 0, "y": 0, "z": 0}]});
        let without = json!({"state": 2, "navPoints": []});
        let mut off = RowEncoders::new();
        off.set_objective_no_nav(false);
        let mut scoped = RowEncoders::new();
        scoped.set_no_nav_lists(false, activity_list(Some("184, 187,193,x")));
        assert_eq!(scoped.no_nav_activities, vec![184, 187, 193]);
        assert!(scoped.for_activity(193), "listed");
        assert!(!scoped.for_activity(180), "not listed: nav points go out");
        scoped.set_no_nav_lists(true, Vec::new());
        assert!(scoped.for_activity(180), "D1_AH_OBJECTIVE_NO_NAV=1 is every activity");
        let mut on = RowEncoders::new();
        on.set_objective_no_nav(true);
        let sent_off = image(&off.encode(k, "playerObjective", &with_nav, None, CTX, &map)).to_vec();
        let sent_on = image(&on.encode(k, "playerObjective", &with_nav, None, CTX, &map)).to_vec();
        let plain = image(&off.encode(k, "playerObjective", &without, None, CTX, &map)).to_vec();
        assert_ne!(sent_off, plain, "off: the nav point is sent");
        assert_eq!(sent_on, plain, "on: exactly the image of an objective with no nav point");
        assert_eq!(sent_on[0], 3, "on: Active is still mode 3");
        let done = json!({"state": 3, "navPoints": []});
        assert_eq!(image(&on.encode(k, "playerObjective", &done, None, CTX, &map)), d1_oracle::sensor_objective::cleared());
    }

    #[test]
    fn the_no_path_hint_knob_sends_no_bubble_and_keeps_the_nav_point() {
        // #1073: the waypoint entry's +0x4C is the client's path bubble index; 0xFFFFFFFF skips its registry read.
        let k = RowKey { group: 0x992B_B471, kind: 32, index: 7 };
        let with_nav = json!({"state": 2, "navPoints": [{"ref": {"bundle": 0x992B, "typeId": 0x2C, "typeIndex": 52}, "x": 0, "y": 0, "z": 0}]});
        let without = json!({"state": 2, "navPoints": []});
        let mut off = RowEncoders::new();
        off.set_objective_no_path_hint(false);
        let mut on = RowEncoders::new();
        on.set_objective_no_path_hint(true);
        let a = image(&off.encode(k, "playerObjective", &with_nav, None, CTX, &map)).to_vec();
        let b = image(&on.encode(k, "playerObjective", &with_nav, None, CTX, &map)).to_vec();
        assert_eq!(&a[0x4C..0x50], &u32::from(CTX.machine).to_le_bytes(), "off: the machine id, as before");
        assert_eq!(&b[0x4C..0x50], &u32::MAX.to_le_bytes(), "on: no bubble hint");
        let mut rest = a.clone();
        rest[0x4C..0x50].copy_from_slice(&u32::MAX.to_le_bytes());
        assert_eq!(b, rest, "on: only +0x4C differs; the nav ref at +0x60 and the mode stay");
        let p = image(&on.encode(k, "playerObjective", &without, None, CTX, &map)).to_vec();
        assert_eq!(&p[0x4C..0x50], &u32::MAX.to_le_bytes(), "an objective with no nav point gets no hint either");
        let done = json!({"state": 3, "navPoints": []});
        assert_eq!(image(&on.encode(k, "playerObjective", &done, None, CTX, &map)), d1_oracle::sensor_objective::cleared(), "finished stages still clear");
    }

    #[test]
    fn the_incoming_objective_mode_knob_moves_only_incoming() {
        let k = RowKey { group: 0x992B_B471, kind: 32, index: 7 };
        let nav = json!({"state": 2, "navPoints": [{"ref": {"bundle": 0x992B, "typeId": 0x2C, "typeIndex": 52}, "x": 0, "y": 0, "z": 0}]});
        let inc = json!({"state": 1, "navPoints": []});
        let done = json!({"state": 3, "navPoints": []});
        for (knob, want) in [(None, 1u8), (Some(2u8), 2), (Some(7), 1), (Some(0), 1)] {
            let mut e = RowEncoders::new();
            e.set_objective_incoming_mode(knob);
            let i = e.encode(k, "playerObjective", &inc, None, CTX, &map);
            assert_eq!(image(&i)[0], want, "knob {knob:?}");
            let a = e.encode(k, "playerObjective", &nav, None, CTX, &map);
            assert_eq!(image(&a)[0], 3, "knob {knob:?}: Active stays 3");
            let d = e.encode(k, "playerObjective", &done, None, CTX, &map);
            assert_eq!(image(&d), d1_oracle::sensor_objective::cleared());
        }
        // With a nav point the two images differ only in the mode byte.
        let inc_nav = json!({"state": 1, "navPoints": [{"ref": {"bundle": 0x992B, "typeId": 0x2C, "typeIndex": 52}, "x": 0, "y": 0, "z": 0}]});
        let mut one = RowEncoders::new();
        one.set_objective_incoming_mode(None);
        let mut two = RowEncoders::new();
        two.set_objective_incoming_mode(Some(2));
        let i1 = image(&one.encode(k, "playerObjective", &inc_nav, None, CTX, &map)).to_vec();
        let i2 = image(&two.encode(k, "playerObjective", &inc_nav, None, CTX, &map)).to_vec();
        assert_eq!((i1[0], i2[0]), (1, 2));
        assert_eq!(i1[1..], i2[1..], "only byte 0 differs");
        assert_eq!(objective_incoming_mode_from(Some("x")), 1);
        assert_eq!(objective_incoming_mode_from(Some("7")), 1);
        assert_eq!(objective_incoming_mode_from(Some("")), 1);
        assert_eq!(objective_incoming_mode_from(Some(" 2 ")), 2);
    }

    #[test]
    fn the_scoreboard_writes_player_stats_into_its_served_image() {
        let mut e = RowEncoders::new();
        let key = RowKey { group: 0x4786_C0E0, kind: 15, index: 0 };
        let st = json!({"global": [], "notifications": [], "teams": [],
            "players": [{"characterKey": "a", "stats": [{"nameHash": 0xAAAA, "value": 50}, {"nameHash": 0xBBBB, "value": 2}]}]});
        assert!(matches!(e.encode(key, "scoreboard", &st, None, CTX, &no_map), Encoded::Unsupported(_)));
        let mut cols = vec![0u32; 23];
        cols[0] = 0xAAAA;
        cols[22] = 0xBBBB;
        e.set_scoreboard_columns(cols);
        let served = Row { has_a: true, has_b: false, a: Some((TAG_SCOREBOARD, vec![0; 0x100])), b: None };
        let i = e.encode(key, "scoreboard", &st, Some(&served), CTX, &no_map);
        let i = image(&i);
        assert_eq!(f32::from_le_bytes(i[0x20..0x24].try_into().unwrap()), 50.0);
        assert_eq!(f32::from_le_bytes(i[0x78..0x7C].try_into().unwrap()), 2.0, "deaths, column 22");
    }

    #[test]
    fn a_loot_row_is_enabled_the_none_reference_and_an_epoch() {
        let mut e = RowEncoders::new();
        let key = RowKey { group: 1, kind: KIND_LOOT, index: 9 };
        assert!(matches!(e.encode(key, "loot", &json!({"enabled": true}), None, CTX, &no_map), Encoded::Unsupported(_)), "off");
        e.loot_rows = true;
        for (enabled, epoch) in [(true, 0u8), (false, 0), (false, 1)] {
            let got = e.encode(key, "loot", &json!({"enabled": enabled, "epoch": epoch}), None, CTX, &no_map);
            let want = [u8::from(enabled), 0, 0, 0, 0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0, 0xFF, 0xFF, epoch, 0, 0, 0];
            assert_eq!(image(&got), want);
        }
    }

    #[test]
    fn kinds_without_a_known_meaning_are_refused_not_guessed() {
        let mut e = RowEncoders::new();
        for (kind, id) in [("timer", 17), ("objectFilter", 33), ("health", 19)] {
            let got = e.encode(RowKey { group: 1, kind: id, index: 0 }, kind, &json!({}), None, CTX, &no_map);
            assert!(matches!(got, Encoded::Unsupported(_)), "{kind}");
        }
        // A mapped kind on the wrong row type is refused too.
        for (kind, id) in [("sequence", 2), ("actor", 5), ("machine", 1), ("triggerGroup", 29)] {
            let got = e.encode(RowKey { group: 1, kind: id, index: 0 }, kind, &json!({}), None, CTX, &no_map);
            assert!(matches!(got, Encoded::Unsupported(_)), "{kind} on {id}");
        }
    }

    #[test]
    fn dropship_orders_flags_placement_and_passenger() {
        // The 56578 atom images, the member's +4/+6/+0x50/+0x58 and the passenger row.
        let mut e = RowEncoders::new();
        let pilot = RowKey { group: 0x6348_63C2, kind: 2, index: 6 };
        let path = json!({"bundle": 0x0062D, "typeId": 0x38, "typeIndex": 74});
        let flown = e.encode(pilot, "actor", &json!({"placed": true, "incarnation": 1,
            "placement": {"path": path, "marker": 0},
            "commandScript": {"cookie": 7, "atoms": [
                {"atom": "snap_to", "path": path, "marker": 0},
                {"atom": "move_to", "path": path, "marker": 2, "flag": true},
                {"atom": "sleep", "seconds": 1.5, "end": {"kind": 2, "seconds": 4.0}},
                {"atom": "set_channel", "channel": 0x1234_5678u64, "values": [0.5, 1.0]}]}}), None, CTX, &map);
        let i = image(&flown);
        assert_eq!((i[4], i[6]), (0xFF, 1), "keep, enabled");
        assert_eq!(&i[0x50..0x5C], [0x2D, 0x06, 0xFF, 0xFF, 0x38, 0, 74, 0, 0, 0, 0, 0], "placed at the path's marker 0");
        assert_eq!((u32_at(i, 0xB0), u32_at(i, 0xB4), u32_at(i, 0xB8)), (Some(7), Some(0), Some(4)));
        let at = |n: usize| 0xC0 + 0x40 * n;
        assert_eq!((u32_at(i, at(0)), u32_at(i, at(0) + 4)), (Some(0), Some(0)), "snap_to, own end");
        assert_eq!(&i[at(0) + 0x10..at(0) + 0x1C], [0x2D, 0x06, 0xFF, 0xFF, 0x38, 0, 74, 0, 0, 0, 0, 0]);
        assert_eq!((u32_at(i, at(1)), u32_at(i, at(1) + 0x18), i[at(1) + 0x1C]), (Some(3), Some(2), 1), "move_to marker 2, flag");
        assert_eq!((u32_at(i, at(2)), u32_at(i, at(2) + 4)), (Some(2), Some(2)), "sleep, timed end");
        assert_eq!((f32_at(i, at(2) + 8), f32_at(i, at(2) + 0x10)), (4.0, 1.5));
        assert_eq!((u32_at(i, at(3)), u32_at(i, at(3) + 0x10)), (Some(7), Some(0x1234_5678)));
        assert_eq!((f32_at(i, at(3) + 0x14), f32_at(i, at(3) + 0x18), f32_at(i, at(3) + 0x1C)), (0.5, 1.0, 0.0));
        let served = Row { has_a: true, has_b: true, a: Some((TAG_ACTOR, i.to_vec())), b: None };
        let gone = e.encode(pilot, "actor", &json!({"placed": true, "incarnation": 1, "enabled": false}), Some(&served), CTX, &map);
        let g = image(&gone).to_vec();
        assert_eq!(g[6], 0, "switched off");
        assert_eq!(&g[0x50..0x5C], &i[0x50..0x5C], "a placement the script does not name stays as served");
        assert_eq!(u32_at(&g, 0xB0), Some(7), "the program is kept");
        let served_off = Row { has_a: true, has_b: true, a: Some((TAG_ACTOR, g.clone())), b: None };
        let same = e.encode(pilot, "actor", &json!({"placed": true, "incarnation": 1}), Some(&served_off), CTX, &map);
        assert_eq!(image(&same), &g[..], "fields the script does not name keep the served image");
        let cleared = e.encode(pilot, "actor", &json!({"placed": true, "incarnation": 1, "placement": null, "dispose": "erase"}), Some(&served_off), CTX, &map);
        let c = image(&cleared);
        assert_eq!(&c[0x50..0x5C], [0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF], "placement: null clears it");
        assert_eq!((c[4], c[6]), (0, 0), "erase, still off");
        let bad = e.encode(pilot, "actor", &json!({"placed": true, "commandScript": {"cookie": 9, "atoms": [{"atom": "ability"}]}}), None, CTX, &map);
        assert_eq!(u32_at(image(&bad), 0xB8), Some(0), "an order without a layout refuses the script");
        let seat = RowKey { group: 0x6348_63C2, kind: 37, index: 21 };
        let walker = json!({"bundle": 0x0062D, "typeId": 2, "typeIndex": 4});
        let on = e.encode(seat, "passenger", &json!({"generation": 1, "passenger": walker}), None, CTX, &map);
        assert_eq!(on, Encoded::Row(Row { has_a: true, has_b: false, a: Some((TAG_PASSENGER, vec![1, 0, 0, 0, 0x2D, 0x06, 0xFF, 0xFF, 2, 0, 4, 0])), b: None }));
        let off = e.encode(seat, "passenger", &json!({"generation": 2, "passenger": null}), None, CTX, &map);
        assert_eq!(image(&off), [2, 0, 0, 0, 0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0, 0xFF, 0xFF]);
        assert!(matches!(e.encode(pilot, "passenger", &json!({}), None, CTX, &map), Encoded::Unsupported(_)));
    }

    fn f32_at(b: &[u8], at: usize) -> f32 {
        f32::from_le_bytes(b[at..at + 4].try_into().unwrap())
    }

    #[test]
    fn sequences_actors_machines_and_trigger_groups_write_their_mapped_fields() {
        let mut e = RowEncoders::new();
        let seq = RowKey { group: 0x992B_B471, kind: 5, index: 4 };
        let idle = e.encode(seq, "sequence", &json!({}), None, CTX, &map);
        let mut at_rest = sequence_default();
        at_rest[..4].fill(0xFF);
        assert_eq!(image(&idle), at_rest, "never played: no step at no time, as the recordings have it");
        let play = e.encode(seq, "sequence", &json!({"playing": {"id": 1, "startedAt": 305},
            "target": {"bundle": 0x062D, "typeId": 4, "typeIndex": 9}, "pairs": [{"name": 1, "value": 2}]}), None, CTX, &map);
        let i = image(&play);
        assert_eq!((u32_at(i, 0), i[4]), (Some(305), 1), "start, step 1");
        assert_eq!(&i[0x18..0x20], [0x2D, 0x06, 0xFF, 0xFF, 4, 0, 9, 0], "the target");
        let served = Row { has_a: true, has_b: false, a: Some((TAG_SEQUENCE, i.to_vec())), b: None };
        let again = e.encode(seq, "sequence", &json!({"playing": {"id": 1, "startedAt": 400}}), Some(&served), CTX, &map);
        assert_ne!(image(&again)[4], 1, "a replay with the same id still moves the step");
        assert_ne!(image(&again)[4], 0xFF);
        // In every activity, not only where the row knobs hold: a music's parts are switched while it plays, and a stop stops it.
        let mask = |m: u32| json!({"playing": {"id": 1, "startedAt": 305}, "pairs": [{"name": m, "value": NONE_HASH}]});
        let three = image(&e.encode(seq, "sequence", &mask(3), None, CTX, &map)).to_vec();
        let row = Row { has_a: true, has_b: false, a: Some((TAG_SEQUENCE, three.clone())), b: None };
        let seven = image(&e.encode(seq, "sequence", &mask(7), Some(&row), CTX, &map)).to_vec();
        assert_eq!((u32_at(&three, 8), u32_at(&three, 0xC), u32_at(&seven, 0xC)), (Some(1), Some(3), Some(7)));
        assert_eq!((u32_at(&seven, 0), seven[4]), (Some(305), three[4]), "the same play goes on");
        let stopped = image(&e.encode(seq, "sequence", &json!({"pairs": [{"name": 7, "value": NONE_HASH}]}), Some(&row), CTX, &map)).to_vec();
        assert_eq!((u32_at(&stopped, 0), stopped[4], u32_at(&stopped, 0xC)), (Some(u32::MAX), 0xFF, Some(7)));

        let actor = RowKey { group: 0xFC0E_45A3, kind: 2, index: 39 };
        let unplaced = e.encode(actor, "actor", &json!({"placed": false}), None, CTX, &map);
        assert_eq!(unplaced, Encoded::Row(Row { has_a: true, has_b: false, a: None, b: None }));
        let act = 0x2AC3_BDBAu64;
        let entered = e.encode(actor, "actor", &json!({"placed": true, "incarnation": 2,
            "commandScript": {"cookie": 0x8000_0005u64, "atoms": [{"kind": 1, "name": act, "end": {"kind": 0}}]}}), None, CTX, &map);
        let i = image(&entered);
        assert_eq!(i.len(), 2312);
        assert_eq!((u32_at(i, 0), i[4], i[6]), (Some(2), 0xFF, 1));
        assert_eq!(&i[0x50..0x5C], [0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF], "binding absent");
        assert_eq!((u32_at(i, 0xB0), u32_at(i, 0xB4), u32_at(i, 0xB8)), (Some(5), Some(0), Some(1)));
        assert_eq!((u32_at(i, 0xC0), u32_at(i, 0xC4), u32_at(i, 0xD0)), (Some(1), Some(0), Some(act as u32)));
        let moving = e.encode(actor, "actor", &json!({"placed": true,
            "commandScript": {"cookie": 6, "atoms": [{"kind": 0, "point": {}, "index": 0, "end": {"kind": 0}}]}}), None, CTX, &map);
        assert_eq!(u32_at(image(&moving), 0xB8), Some(0), "a move_to atom has no 56578 layout: no script");

        let m = RowKey { group: 0xFC0E_45A3, kind: 40, index: 125 };
        let perf = e.encode(m, "machine", &json!({"cues": [], "performance": {"generation": 1, "name": 0x9B1D_6A71u64}}), None, CTX, &map);
        assert_eq!(&image(&perf)[0..12], [0x71, 0x6A, 0x1D, 0x9B, 0xC5, 0x9D, 0x1C, 0x81, 1, 0, 0, 0], "JOIN111's image");
        let none = e.encode(m, "machine", &json!({"cues": []}), None, CTX, &map);
        assert_eq!(u32_at(image(&none), 0), Some(NONE_HASH));
        // Test target from the private live PoE captures (#1340): a boss machine's {cue, override, generation}.
        let over = e.encode(m, "machine", &json!({"cues": [], "performance": {"generation": 1, "name": 0x7CDB_CF94u64, "override": 0x9CD3_EB24u64}}), None, CTX, &map);
        assert_eq!((u32_at(image(&over), 0), u32_at(image(&over), 4), u32_at(image(&over), 8)), (Some(0x7CDB_CF94), Some(0x9CD3_EB24), Some(1)), "a named override");
        // Its cues: how many, then the running performance and the cue, only with the row knobs.
        let cued = json!({"cues": [0xB662_2307u64], "performance": {"generation": 1, "name": 0x7CDB_CF94u64}});
        assert_eq!(u32_at(image(&e.encode(m, "machine", &cued, None, CTX, &map)), 0xC), Some(0), "off: no cue goes out");
        e.set_hop_ons(true);
        let on = e.encode(m, "machine", &cued, None, CTX, &map);
        let words: Vec<u32> = (0..5).filter_map(|i| u32_at(image(&on), 0xC + 4 * i)).collect();
        assert_eq!(words, [1, 0x7CDB_CF94, 0xB662_2307, 0, 0]);
        let early = e.encode(m, "machine", &json!({"cues": [{"performance": 7, "name": 8}]}), None, CTX, &map);
        let words: Vec<u32> = (0..6).filter_map(|i| u32_at(image(&early), 4 * i)).collect();
        assert_eq!(words, [NONE_HASH, NONE_HASH, 0, 1, 7, 8], "a cue for a performance that does not run yet");
        let many = json!({"cues": [1, 2, 3, 4, 5], "performance": {"generation": 1, "name": 9}});
        let many = e.encode(m, "machine", &many, None, CTX, &map);
        assert_eq!((u32_at(image(&many), 0xC), u32_at(image(&many), 0x14), u32_at(image(&many), 0x2C)), (Some(4), Some(2), Some(5)), "the last four");
        e.set_hop_ons(false);

        let ot = RowKey { group: 1, kind: 36, index: 7 };
        assert_eq!(image(&e.encode(ot, "objectiveTask", &json!({"count": 3}), None, CTX, &map)), [3, 0, 0, 0], "the counter at +0");
        assert!(matches!(e.encode(RowKey { kind: 35, ..ot }, "objectiveTask", &json!({"count": 1}), None, CTX, &map), Encoded::Unsupported(_)));
        let tg = RowKey { group: 1, kind: 30, index: 3 };
        assert_eq!(image(&e.encode(tg, "triggerGroup", &json!({"state": -1}), None, CTX, &map))[8], 0xFF);
        assert_eq!(image(&e.encode(tg, "triggerGroup", &json!({"state": 2}), None, CTX, &map))[8], 2);
        assert!(matches!(e.encode(tg, "triggerGroup", &json!({"state": 5}), None, CTX, &map), Encoded::Unsupported(_)));
    }

    /// #2547: a score's sections are the mask a sequence's parts are, in the same list, eight bytes earlier.
    #[test]
    fn a_score_has_the_list_a_sequence_has() {
        let score = music_image(0x1FF);
        assert_eq!((score.len(), u32_at(&score, 0), u32_at(&score, 4), u32_at(&score, 8)), (16, Some(1), Some(0x1FF), Some(0)));
        let mut e = RowEncoders::new();
        let seq = RowKey { group: 0x992B_B471, kind: 5, index: 4 };
        let state = json!({"playing": {"id": 1, "startedAt": 305}, "pairs": [{"name": 0x1FF, "value": NONE_HASH}]});
        match e.encode(seq, "sequence", &state, None, CTX, &|_: &Value| None) {
            Encoded::Row(Row { a: Some((_, image)), .. }) => assert_eq!(&image[8..0x18], &score[..]),
            other => panic!("{other:?}"),
        }
        assert_eq!(music_image(0)[4..8], [0; 4], "nothing may play: the client stops the piece");
    }

    /// Every layout the encoders rely on is the executable's own: checked against the committed
    /// RTTI tables (#308), which `d1_rtti.py` reads from the 56578 eboot.
    #[test]
    fn the_row_layouts_are_the_56578_descriptors() {
        let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578/rtti");
        let schemas = std::fs::read_to_string(dir.join("schemas.tsv")).expect("schemas.tsv");
        let fields = std::fs::read_to_string(dir.join("fields.tsv")).expect("fields.tsv");
        let tag = |s: &str| u32::from_str_radix(s.trim_start_matches("0x"), 16).unwrap();
        for (name, _, t, size, layout) in ROW_LAYOUTS {
            let row = schemas
                .lines()
                .skip(1)
                .map(|l| l.trim_end_matches('\r').split('\t').collect::<Vec<_>>())
                .find(|f| tag(f[0]) == *t)
                .unwrap_or_else(|| panic!("{name}: {t:#x} not in schemas.tsv"));
            assert_eq!(row[2].parse::<usize>().unwrap(), *size, "{name}: struct size");
            let got: Vec<(usize, u32)> = fields
                .lines()
                .skip(1)
                .map(|l| l.trim_end_matches('\r').split('\t').collect::<Vec<_>>())
                .filter(|f| tag(f[0]) == *t)
                .map(|f| (f[4].parse().unwrap(), f[5].parse().unwrap()))
                .collect();
            assert_eq!(&got, layout, "{name}: fields (offset, kind)");
        }
    }

    /// #945: a device command is channel 0's position and stamp, unsnapped; off, nothing is sent.
    #[test]
    fn a_device_row_carries_the_command_in_channel_0() {
        let key = RowKey { group: 0x0E74_7941, kind: KIND_DEVICE, index: 35 };
        let state = json!({"position": 0, "revision": 2});
        let mut e = RowEncoders::new();
        e.device_rows = false;
        assert!(matches!(e.encode(key, "device", &state, None, CTX, &map), Encoded::Unsupported(_)));
        e.device_rows = true;
        let mut want = [0u8; 24];
        want[4] = 2;
        assert_eq!(image(&e.encode(key, "device", &state, None, CTX, &map)), want);
        // Snapped: there at once.
        want[4] = 3;
        want[6] = 1;
        assert_eq!(image(&e.encode(key, "device", &json!({"position": 0, "revision": 3, "snap": true}), None, CTX, &map)), want);
    }

    /// The new images go through the client's own codec and come back with the mapped fields
    /// (needs the eboot).
    #[test]
    fn the_new_images_survive_the_clients_codec() {
        if std::env::var("D1_EBOOT").map_or(true, |p| !std::path::Path::new(&p).is_file()) {
            eprintln!("SKIP: set D1_EBOOT to the owned 56578 executable");
            return;
        }
        let mut e = RowEncoders::new();
        e.loot_rows = true;
        e.device_rows = true;
        let cases: Vec<(u32, RowKey, &str, Value, Vec<usize>)> = vec![
            (TAG_SEQUENCE, RowKey { group: 1, kind: 5, index: 0 }, "sequence",
                json!({"playing": {"id": 1, "startedAt": 305}, "target": {"bundle": 0x062D, "typeId": 4, "typeIndex": 9}}), vec![0, 4, 0x18, 0x1C, 0x1E]),
            (TAG_ACTOR, RowKey { group: 1, kind: 2, index: 0 }, "actor",
                json!({"placed": true, "commandScript": {"cookie": 5, "atoms": [{"kind": 1, "name": 0x2AC3_BDBAu64, "end": {"kind": 0}}]}}),
                vec![0, 4, 6, 0xB0, 0xB4, 0xB8, 0xC0, 0xC4, 0xD0]),
            (TAG_MACHINE, RowKey { group: 1, kind: 40, index: 0 }, "machine",
                json!({"performance": {"generation": 1, "name": 0x9B1D_6A71u64}}), vec![0, 4, 8]),
            (TAG_TRIGGER_GROUP, RowKey { group: 1, kind: 30, index: 0 }, "triggerGroup", json!({"state": 2}), vec![0, 4, 8]),
            (TAG_DEVICE_ROW, RowKey { group: 1, kind: KIND_DEVICE, index: 0 }, "device", json!({"position": 0.5, "revision": 2}), vec![0, 1, 2, 3, 4, 5, 6, 12, 20]),
            (TAG_LOOT, RowKey { group: 1, kind: KIND_LOOT, index: 0 }, "loot", json!({"enabled": true, "epoch": 1}), vec![0, 4, 8, 10, 12]),
        ];
        for (tag, key, kind, state, offsets) in cases {
            let img = image(&e.encode(key, kind, &state, None, CTX, &map)).to_vec();
            let mut o = d1_oracle::object::ObjectOracle::new(tag).expect("oracle");
            let enc = o.encode(&img, 4096).expect("encode");
            let dec = o.decode(&enc.payload).expect("decode");
            for at in offsets {
                assert_eq!(dec.object[at], img[at], "{kind} {tag:#x}: +{at:#x} after the client's codec");
            }
            eprintln!("{kind}: {} bits through the client's codec", enc.bits);
        }
    }

    // ── D1_AH_SCRIPTS_INTERACTABLE: the activity flag, the placement's command, the filter ──

    /// The placement's filter, mapped as the bridge maps a script reference (a synthetic group).
    const FILTER_GROUP: u32 = 0xD7F6_8DA0;

    fn interactable_state(enabled: bool) -> Value {
        json!({"incarnation": 1, "present": true, "interactable": {
            "enabled": enabled,
            "filter": {"bundle": 7, "typeId": 33, "typeIndex": 71},
            "used": {"stamp": 0, "value": false}}})
    }

    fn map_filter(v: &Value) -> Option<MappedRef> {
        Some(MappedRef { group: FILTER_GROUP, kind: v.get("typeId")?.as_u64()? as u8, index: v.get("typeIndex")?.as_i64()? as i16 })
    }

    fn u32le(b: &[u8], at: usize) -> u32 {
        u32::from_le_bytes(b[at..at + 4].try_into().unwrap())
    }

    const PLACEMENT: RowKey = RowKey { group: FILTER_GROUP, kind: 4, index: 52 };
    const FILTER: RowKey = RowKey { group: FILTER_GROUP, kind: 33, index: 71 };
    /// A synthetic flag hash (the tests' own, not a game value).
    const FLAG: u32 = 0x1234_ABCD;

    /// S.A.B.E.R.'s boss door: the phase orders it open, then its area's script makes it.
    #[test]
    fn an_object_told_something_before_it_is_made_is_news_when_it_is_made() {
        let mut e = RowEncoders::new();
        let open = json!({"position": 1, "revision": 1});
        let told = e.encode(PLACEMENT, "object", &json!({"incarnation": 0, "present": false, "device": open}), None, CTX, &map_filter);
        let before = image(&told).to_vec();
        assert_eq!((u32le(&before, 0), before[8]), (0, 0));
        let made = e.encode(PLACEMENT, "object", &json!({"incarnation": 1, "present": true, "device": open}), None, CTX, &map_filter);
        let after = image(&made).to_vec();
        assert_eq!((u32le(&after, 0), after[8]), (1, 1));
        let gone = e.encode(PLACEMENT, "object", &json!({"incarnation": 2, "present": false}), None, CTX, &map_filter);
        assert_eq!((u32le(image(&gone), 0), image(&gone)[8]), (2, 0), "a removal keeps its number");
    }

    #[test]
    fn a_placement_with_a_filter_has_the_interactable_and_the_device_command() {
        let mut e = RowEncoders::new();
        e.set_interactable(true);
        let img = image(&e.encode(PLACEMENT, "object", &interactable_state(false), None, CTX, &map_filter)).to_vec();
        assert_eq!(img.len(), 240);
        assert_eq!((u32le(&img, 0), img[8]), (1, 1), "the default object's incarnation and created flag stay");
        assert_eq!(&img[0xC..0x14], &[0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0x00, 0xFF, 0xFF], "the none ref at +0xC stays");
        assert_eq!(u32le(&img, 0x20), 2, "two commands");
        assert_eq!(u32le(&img, 0x30), 0x8080_2140, "slot 0: the interactable");
        assert_eq!(img[0x40] as i8, 1, "mode 1: enabled for the filter's players");
        assert_eq!(u32le(&img, 0x44), FILTER_GROUP);
        assert_eq!(img[0x48], 0x21);
        assert_eq!(i16::from_le_bytes([img[0x4A], img[0x4B]]), 71);
        assert_eq!((u32le(&img, 0x4C), img[0x50]), (0, 0));
        assert_eq!(u32le(&img, 0x70), 0x8080_279A, "slot 1: the device command");
        let mut at_rest = vec![0u8; 240];
        assert!(set_device_command(&mut at_rest, DEVICE_AT_REST));
        assert_eq!(&img[0x80..0xA4], &at_rest[0x40..0x64], "at rest, as the F41 command writes the channels");
        // The disabled form is mode 2.
        let off = image(&e.encode(PLACEMENT, "object", &interactable_state(true), None, CTX, &map_filter)).to_vec();
        assert_eq!(off[0x40] as i8, 2);
        // A device change on the same object keeps slot 0 and moves slot 1's channel 2.
        let mut state = interactable_state(false);
        state["device"] = json!({"position": 1, "revision": 3});
        let dev = image(&e.encode(PLACEMENT, "object", &state, None, CTX, &map_filter)).to_vec();
        assert_eq!((u32le(&dev, 0x30), dev[0x40]), (0x8080_2140, 1));
        assert_eq!(u32le(&dev, 0x70), 0x8080_279A);
        assert_eq!(u32le(&dev, 0x80 + 0x18), 3, "channel 2's counter");
        assert_eq!(f32::from_le_bytes(dev[0x80 + 0x20..0x80 + 0x24].try_into().unwrap()), 1.0);
    }

    /// A patrol beacon's icon: the marker command after the two of the placement. A patrol's objective done: mode 4, with what
    /// it had; a mission's, without `banner`, is taken off as before.
    /// The event's objective through the client's own codec and back: the fields land where the schema has them.
    #[test]
    fn an_events_objective_survives_the_clients_schema() {
        if !crate::eboot_or_skip("an_events_objective_survives_the_clients_schema") {
            return;
        }
        let mut e = RowEncoders::new();
        e.set_public_area(true);
        let state = json!({"state": 3, "tier": 3, "directive": 2, "progress": {"min": 2, "max": 3},
            "countdown": {"at": 40, "duration": 60.0, "remaining": 45.0, "running": true}});
        let k = RowKey { group: 7, kind: KIND_PLAYER_OBJECTIVE, index: 0 };
        let sent = image(&e.encode(k, "playerObjective", &state, None, CTX, &|_| None)).to_vec();
        assert_eq!(u32le(&sent, OBJECTIVE_DIRECTIVE), 2, "the countdown leaves the directive");
        let (_, wire) = crate::codec::oracle_object(TAG_PLAYER_OBJECTIVE, &sent).unwrap();
        let back = d1_rsat::decode(TAG_PLAYER_OBJECTIVE, &wire).unwrap().object;
        for at in [0, OBJECTIVE_TIMER, OBJECTIVE_TIMER_SHOWN] {
            assert_eq!(back[at], sent[at], "byte {at:#x}");
        }
        for at in [OBJECTIVE_DIRECTIVE, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x30, 0x34, OBJECTIVE_PATROL] {
            assert_eq!(u32le(&back, at), u32le(&sent, at), "word {at:#x}");
        }
    }

    /// A crate of a match through the client's own codec and back, and the lock's filter and effect.
    #[test]
    fn a_match_object_survives_the_clients_schema() {
        if !crate::eboot_or_skip("a_match_object_survives_the_clients_schema") {
            return;
        }
        let clock = ObjectTimer { active: true, running: true, max: 160, offset: 0, start: 440, rate: 1.0 };
        let there = match_object(3, -1, true, Some(false), Some(clock));
        let key = |index| RowKey { group: 0x3977_4EE1, kind: KIND_OBJECT, index };
        let filter = RowKey { kind: KIND_OBJECT_FILTER, ..key(56) };
        let images = [
            (TAG_OBJECT, there.clone()),
            (TAG_OBJECT, match_object(3, 1, false, None, None)),
            (TAG_OBJECT_FILTER, objects_filter(&[key(51), key(52), key(53)]).unwrap()),
            (TAG_OBJECT_FILTER, objects_filter(&[]).unwrap()),
            (TAG_HOP_ON, hop_on_filter(&filter, 2)),
        ];
        let types = [TAG_INTERACTABLE_COMMAND, TAG_COUNTDOWN_COMMAND, TAG_PREDICATE_OBJECT];
        for (tag, sent) in &images {
            let theirs = d1_oracle::object::ObjectOracle::with_types(*tag, &types).unwrap().encode(sent, 4096).unwrap();
            let ours = d1_rsat::encode(*tag, sent).unwrap();
            assert_eq!((u64::from(theirs.bits), &theirs.payload), (ours.bits, &ours.payload), "{tag:#010x}");
            assert_eq!(&d1_rsat::decode(*tag, &ours.payload).unwrap().object, sent, "{tag:#010x}");
        }
        assert_eq!((u32le(&there, 4) as i32, u32le(&there, COMMAND_COUNT)), (-1, 2));
        assert_eq!(object_stands(&[3, 0, 0, 0, 1]), Some((3, true)));
        assert!(objects_filter(&vec![filter; FILTER_CAPACITY + 1]).is_err());
    }

    #[test]
    fn a_public_areas_objective_has_a_countdown_and_what_the_event_paid() {
        let k = RowKey { group: 7, kind: KIND_PLAYER_OBJECTIVE, index: 0 };
        let said = |area: bool, state: Value| {
            let mut e = RowEncoders::new();
            e.set_public_area(area);
            image(&e.encode(k, "playerObjective", &state, None, CTX, &map)).to_vec()
        };
        let clock = |left: f64, running: bool| json!({"state": 2, "countdown": {"at": 40, "duration": 60.0, "remaining": left, "running": running}});
        let runs = said(true, clock(45.0, true));
        assert_eq!((runs[0], runs[0x10], runs[0x2C]), (3, 1, 1));
        assert_eq!([0x14, 0x18, 0x1C, 0x20, 0x24].map(|at| u32le(&runs, at)), [0, 1800, 450, 1350, 40], "world ticks, from a stamp");
        assert_eq!(f32::from_le_bytes(runs[0x28..0x2C].try_into().unwrap()), 3.0, "three world ticks to a stamp");
        // It stands: the HUD shows the base, what is left.
        let stands = said(true, clock(45.0, false));
        assert_eq!((stands[0x10], u32le(&stands, 0x20), stands[0x2C]), (0, 1350, 1));
        assert_eq!(said(true, json!({"state": 1}))[0], 1, "event incoming");
        let gold = said(true, json!({"state": 3, "tier": 3}));
        assert_eq!((gold[0], u32le(&gold, OBJECTIVE_PATROL)), (4, 3));
        let mut second = clock(45.0, true);
        second["directive"] = json!(2);
        assert_eq!(u32le(&said(true, second), OBJECTIVE_DIRECTIVE), 2);
        assert_eq!(said(true, json!({"state": 4})), d1_oracle::sensor_objective::cleared());
        // What it counts is an object's own.
        let counts = json!({"state": 2, "progressItem": {"bundle": 0x992B, "typeId": 0x2C, "typeIndex": 52}});
        let mut want = said(true, json!({"state": 2}));
        put_ref(&mut want, 0x38, map(&counts["progressItem"]));
        assert_eq!(said(true, counts.clone()), want);
        // A mission's objective is what it was.
        assert_eq!(said(false, counts), said(false, json!({"state": 2})));
        // But for its countdown (the escape from the Iron Tomb).
        assert_eq!(said(false, clock(45.0, true))[0x10..0x2D], runs[0x10..0x2D]);
        assert_eq!(said(false, json!({"state": 3, "tier": 3})), d1_oracle::sensor_objective::cleared());

        // On another clock: 25 stamps behind, then so far behind that it began 90 stamps before it (270 of its 1350 gone).
        let on = |by: i64| {
            let mut i = runs.clone();
            shift_clock(KIND_PLAYER_OBJECTIVE, &mut i, by);
            [0x1C, 0x20, 0x24].map(|at| u32le(&i, at))
        };
        assert_eq!([on(-25), on(-130), on(-9000), on(5)], [[450, 1350, 15], [720, 1080, 0], [1800, 0, 0], [450, 1350, 45]]);
        let mut i = stands.clone();
        shift_clock(KIND_PLAYER_OBJECTIVE, &mut i, -9000);
        assert_eq!(i, stands, "a standing one has no time in it");
        let mut line = sequence_default();
        shift_clock(KIND_SEQUENCE, &mut line, -5);
        assert_eq!(line, sequence_default(), "never played");
        line[4] = 1;
        put_u32(&mut line, 0, 300);
        shift_clock(KIND_SEQUENCE, &mut line, -250);
        assert_eq!(u32le(&line, 0), 50);
    }

    #[test]
    fn a_zone_to_capture_is_locked_and_opened_beside_its_device() {
        let k = RowKey { group: 7, kind: KIND_OBJECT, index: 0 };
        let zone = |locked: bool, stamp: u32| json!({"icon": 0, "locked": locked, "lockStamp": stamp, "resetStamp": 1});
        let mut e = RowEncoders::new();
        let Encoded::Row(row) = e.encode(k, "object", &json!({"incarnation": 1, "present": true, "capturable": zone(true, 1)}), None, CTX, &|_| None) else { panic!() };
        let made = row.a.as_ref().unwrap().1.clone();
        let words = |i: &[u8], at: usize| [0x10, 0x14, 0x18, 0x1C].map(|o| u32le(i, at + o));
        assert_eq!((u32le(&made, 0x20), u32le(&made, 0x30), words(&made, 0x30)), (1, TAG_ZONE_COMMAND, [0, 1, 1, 1]));
        assert_eq!((made[0x54], made[0x56], made[0x57]), (0xFF, 0xFF, 0xFF), "whoever comes fills it");
        let state = json!({"incarnation": 1, "present": true, "device": {"position": 0.2, "revision": 2}, "capturable": zone(false, 2)});
        let sends = image(&e.encode(k, "object", &state, Some(&row), CTX, &|_| None)).to_vec();
        assert_eq!((u32le(&sends, 0x20), u32le(&sends, 0x30), u32le(&sends, 0x70)), (2, TAG_DEVICE_COMMAND, TAG_ZONE_COMMAND));
        assert_eq!(words(&sends, 0x70), [0, 2, 0, 1]);
    }

    #[test]
    fn a_matchs_zone_is_open_and_says_whose_it_is() {
        let made = zone_object(2, 1);
        assert_eq!((u32le(&made, 0), made[8], u32le(&made, 0x20), u32le(&made, 0x30)), (1, 1, 1, TAG_ZONE_COMMAND));
        assert_eq!([0x40, 0x44, 0x48, 0x4C].map(|at| u32le(&made, at)), [2, 1, 0, 1], "zone C, one lock's word, open, one reset");
        // Its report: another component first, then the zone's, 60 % full and Bravo's.
        let mut b = vec![0u8; 0x100];
        put_u32(&mut b, 0x20, 2);
        put_u32(&mut b, 0x30, TAG_DEVICE_COMMAND);
        put_u32(&mut b, 0x70, TAG_ZONE_STATE);
        b[0x80] = 17;
        b[0x8C..0x90].copy_from_slice(&0.6f32.to_le_bytes());
        assert_eq!(zone_state(&b), Some((17, 0.6)));
        b[0x80] = 0xFF;
        assert_eq!(zone_state(&b).map(|z| z.0), Some(-1));
        put_u32(&mut b, 0x20, 1);
        assert_eq!(zone_state(&b), None);
    }

    #[test]
    fn a_probe_has_a_side_and_its_users() {
        let filter = MappedRef { group: 0x5A5A_0001, kind: KIND_OBJECT_FILTER, index: 48 };
        let mut b = object_at(4, 6, true);
        assert!(push_side_command(&mut b, 17, 4) && push_users_command(&mut b, Users::These(filter), 4));
        assert_eq!((u32le(&b, 0), u32le(&b, 4), b[8], u32le(&b, 0x20)), (4, 6, 1, 2));
        assert_eq!((u32le(&b, 0x30), b[0x40], u32le(&b, 0x44)), (TAG_SIDE_COMMAND, 17, 4));
        assert_eq!((u32le(&b, 0x70), b[0x80], u32le(&b, 0x84), b[0x88], b[0x8A], u32le(&b, 0x8C)), (TAG_INTERACTABLE_COMMAND, 1, 0x5A5A_0001, 33, 48, 4));
        assert!(push_side_command(&mut b, 16, 1) && !push_side_command(&mut b, 16, 1), "three is all a list holds");
        // A Spark on its way: a third of its 15 s gone, nobody can take it, and its marker says 0.
        let mut b = object_at(2, 0, true);
        assert!(push_wait_command(&mut b, 15.0, 5.0, 700) && push_users_command(&mut b, Users::Nobody, 1) && push_marker_number(&mut b, 0));
        assert_eq!((u32le(&b, 0x20), u32le(&b, 0x30), b[0x40], b[0x44]), (3, TAG_COUNTDOWN_COMMAND, 1, 1));
        assert_eq!([0x4C, 0x50, 0x54, 0x58].map(|at| u32le(&b, at)), [450, 150, 300, 700], "world ticks, 30 a second");
        assert_eq!((b[0x80], u32le(&b, 0x84)), (1, NONE_HASH));
        assert_eq!((u32le(&b, 0xB0), b[0xC0], b[0xCC], u32le(&b, 0xD0), u32le(&b, 0xD4)), (TAG_MARKER_COMMAND, 1, 0xFF, NONE_HASH, 0));
        let mut b = object_at(2, 0, true);
        assert!(push_users_command(&mut b, Users::Everybody, 2) && b[0x40] == 2);
        let who = [7, 8].map(|index| MappedRef { group: 0xC2DA_CAF7, kind: KIND_PLAYER_BUNDLE, index });
        let f = players_filter(&who);
        assert_eq!((u32le(&f, 0), u32le(&f, 0x10), f[0x20], u32le(&f, 0x24), f[0x28], f[0x2A], f[0x5A]), (2, TAG_PREDICATE_PLAYER, 0, 0xC2DA_CAF7, 12, 7, 8));
    }

    #[test]
    fn the_huds_row_names_its_values_and_objects() {
        let zone = MappedRef { group: 0x5A5A_0001, kind: KIND_OBJECT, index: 16 };
        let b = hud_image(&[(7, 2.0)], &[(NONE_HASH, Some(zone)), (9, None)]);
        assert_eq!((b.len(), b[0], u32le(&b, 4), u32le(&b, 8), u32le(&b, 12)), (128, 0, 1, 7, 2f32.to_bits()));
        assert_eq!((u32le(&b, 0x48), u32le(&b, 0x4C), u32le(&b, 0x50), b[0x54], b[0x56]), (2, NONE_HASH, 0x5A5A_0001, 4, 16));
        assert_eq!((u32le(&b, 0x58), u32le(&b, 0x5C), b[0x60]), (9, NONE_HASH, 0xFF));
        assert_eq!(hud_image(&[(1, 0.0); 20], &[(1, None); 20]).len(), 128, "what does not fit is left out");
    }

    /// What a Crucible mode puts out, through the native codec and back: the same bytes.
    #[test]
    fn what_a_mode_puts_out_survives_the_native_codec() {
        if d1_rsat::schemas().is_err() {
            eprintln!("SKIP: set D1_EBOOT to the owned 56578 executable");
            return;
        }
        let row = |kind, index| MappedRef { group: 0x44CE_FBEC, kind, index };
        let survives = |tag: u32, image: Vec<u8>, what: &str| {
            let e = d1_rsat::encode(tag, &image).unwrap_or_else(|e| panic!("{what}: {e}"));
            assert_eq!(d1_rsat::decode(tag, &e.payload).unwrap_or_else(|e| panic!("{what}: {e}")).object, image, "{what}");
        };
        survives(TAG_HUD, hud_image(&[(7, 2.0), (8, 0.0), (9, 1.0)], &[(NONE_HASH, Some(row(KIND_OBJECT, 16))), (9, None)]), "the HUD's row");
        survives(TAG_OBJECT, zone_object(2, 1), "a zone");
        survives(TAG_OBJECT, relic_zone(4, 6, Turn::There), "a Relic's zone");
        let mut probe = object_at(4, 6, true);
        assert!(push_side_command(&mut probe, 17, 1) && push_users_command(&mut probe, Users::These(row(KIND_OBJECT_FILTER, 48)), 1));
        survives(TAG_OBJECT, probe, "a probe");
        survives(TAG_OBJECT_FILTER, players_filter(&[row(KIND_PLAYER_BUNDLE, 7), row(KIND_PLAYER_BUNDLE, 18)]), "who may stop it");
        let mut spark = object_at(2, 0, true);
        assert!(push_wait_command(&mut spark, 15.0, 5.0, 700) && push_users_command(&mut spark, Users::Nobody, 1) && push_marker_number(&mut spark, 0));
        survives(TAG_OBJECT, spark, "a Spark on its way");
    }

    #[test]
    fn a_public_areas_own_object_can_be_used() {
        let k = RowKey { group: 7, kind: KIND_OBJECT, index: 0 };
        let state = json!({"incarnation": 1, "present": true, "interactable": {"enabled": true, "used": {"stamp": 1, "value": false}}});
        let said = |on: bool| {
            let mut e = RowEncoders::new();
            e.set_interactable(false);
            e.set_public_area(true);
            e.set_public_uses(on);
            let img = image(&e.encode(k, "object", &state, None, CTX, &|_| None)).to_vec();
            assert!(!e.interactable());
            (u32le(&img, 0x20), u32le(&img, 0x30), img[0x40])
        };
        assert_eq!(said(true), (2, TAG_INTERACTABLE_COMMAND, 2));
        assert_eq!(said(false).0, 0);
    }

    #[test]
    fn a_placements_marker_has_its_kind_and_an_objective_can_be_shown_complete() {
        let mut e = RowEncoders::new();
        e.set_interactable(true);
        let mut state = json!({"incarnation": 1, "present": true, "interactable": {"enabled": true, "used": {"stamp": 0, "value": false}}});
        let plain = image(&e.encode(PLACEMENT, "object", &state, None, CTX, &map_filter)).to_vec();
        state["icon"] = json!(15);
        let img = image(&e.encode(PLACEMENT, "object", &state, None, CTX, &map_filter)).to_vec();
        assert_eq!((u32le(&plain, 0x20), u32le(&img, 0x20), u32le(&img, 0xB0)), (2, 3, TAG_MARKER_COMMAND));
        assert_eq!(img[0x30..0xB0], plain[0x30..0xB0], "the interactable and the device stay");
        assert_eq!((img[0xC0], img[0xCC], u32le(&img, 0xD0), u32le(&img, 0xD4)), (1, 15, NONE_HASH, u32::MAX));
        assert_eq!(&img[0xC4..0xCC], &[0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0, 0xFF, 0xFF], "everybody sees it");
        state["marker"] = json!(false);
        let off = image(&e.encode(PLACEMENT, "object", &state, None, CTX, &map_filter)).to_vec();
        assert_eq!((off[0xC0], off[0xCC]), (0, 15), "not on the screen, its kind as it was");
        (state["markerFaction"], state["markerNumber"]) = (json!(FLAG), json!(3));
        let emblem = image(&e.encode(PLACEMENT, "object", &state, None, CTX, &map_filter)).to_vec();
        assert_eq!((u32le(&emblem, 0xD0), u32le(&emblem, 0xD4)), (FLAG, 3));
        for k in ["markerFaction", "markerNumber"] {
            state.as_object_mut().unwrap().remove(k);
        }
        state.as_object_mut().unwrap().remove("icon");
        state["marker"] = json!(true);
        let on = image(&e.encode(PLACEMENT, "object", &state, None, CTX, &map_filter)).to_vec();
        assert_eq!((u32le(&on, 0x20), on[0xC0], on[0xCC]), (3, 1, 0xFF), "back, of the content's own kind");
        let k = RowKey { group: FILTER_GROUP, kind: 32, index: 7 };
        let mut said = |state: Value| image(&e.encode(k, "playerObjective", &state, None, CTX, &map_filter)).to_vec();
        let running = said(json!({"state": 2, "navPoints": [], "progress": {"current": 20, "total": 20}}));
        let done = said(json!({"state": 3, "navPoints": [], "progress": {"current": 20, "total": 20}, "banner": true}));
        assert_eq!((running[0], done[0]), (3, 4));
        assert_eq!(done[1..], running[1..]);
        let survey = said(json!({"state": 2, "navPoints": [], "progress": {"current": 20, "total": 20}, "patrol": 6}));
        assert_eq!((u32le(&running, OBJECTIVE_PATROL), u32le(&survey, OBJECTIVE_PATROL)), (0, 6));
        assert_eq!((&survey[..OBJECTIVE_PATROL], &survey[OBJECTIVE_PATROL + 4..]), (&running[..OBJECTIVE_PATROL], &running[OBJECTIVE_PATROL + 4..]));
        assert_eq!(said(json!({"state": 3, "navPoints": []})), d1_oracle::sensor_objective::cleared());
        let race = said(json!({"state": 2, "navPoints": [], "progress": {"current": 20, "total": 20}, "directive": 11}));
        assert_eq!((race[OBJECTIVE_DIRECTIVE], &race[..OBJECTIVE_DIRECTIVE], &race[OBJECTIVE_DIRECTIVE + 1..]), (11, &running[..OBJECTIVE_DIRECTIVE], &running[OBJECTIVE_DIRECTIVE + 1..]));
    }

    /// `enable_all_players()`: mode 2 with the none reference; `clear()`: mode 1 and the next stamp.
    #[test]
    fn a_placement_without_a_filter_is_for_everyone_or_off() {
        let mut e = RowEncoders::new();
        e.set_interactable(true);
        let mut payload = |interactable: Value| {
            let state = json!({"incarnation": 1, "present": true, "interactable": interactable});
            let img = image(&e.encode(PLACEMENT, "object", &state, None, CTX, &map_filter)).to_vec();
            assert_eq!((u32le(&img, 0x20), u32le(&img, 0x30), u32le(&img, 0x70)), (2, 0x8080_2140, 0x8080_279A));
            img[0x40..0x54].to_vec()
        };
        let none = [0xC5, 0x9D, 0x1C, 0x81, 0xFF, 0, 0xFF, 0xFF];
        let want = |mode: u8, stamp: u8| [&[mode, 0, 0, 0][..], &none, &[stamp, 0, 0, 0], &[0; 4]].concat();
        assert_eq!(payload(json!({"enabled": true, "used": {"stamp": 0, "value": false}})), want(2, 0));
        assert_eq!(payload(json!({"enabled": false, "filter": null, "used": {"stamp": 1, "value": false}})), want(1, 1));
        assert_eq!(payload(json!({"enabled": true, "used": {"stamp": 1, "value": false}})), want(2, 1), "armed again");
        // A filter's re-arming carries the stamp too; one that names no row is not sent as "everyone".
        let mut filtered = interactable_state(false);
        filtered["interactable"]["used"]["stamp"] = json!(3);
        let img = image(&e.encode(PLACEMENT, "object", &filtered, None, CTX, &map_filter)).to_vec();
        assert_eq!((img[0x40], u32le(&img, 0x4C)), (1, 3));
        let img = image(&e.encode(PLACEMENT, "object", &interactable_state(false), None, CTX, &|_: &Value| None)).to_vec();
        assert_eq!(u32le(&img, 0x20), 0, "no command");
    }

    #[test]
    fn a_filter_holds_the_flag_predicate() {
        let mut e = RowEncoders::new();
        e.set_interactable(true);
        let state = json!({"predicates": [{"kind": "playersWithActivityFlag", "flagNameHash": FLAG}]});
        let img = image(&e.encode(FILTER, "objectFilter", &state, None, CTX, &map_filter)).to_vec();
        assert_eq!(img.len(), 400);
        assert_eq!(u32le(&img, 0), 1);
        assert_eq!(u32le(&img, 0x10), 0x8080_0952, "the predicate's tag");
        assert_eq!(img[0x20], 0, "value 0");
        assert_eq!(u32le(&img, 0x24), FLAG);
        assert!(img[0x28..].iter().all(|b| *b == 0));
        // Cleared: no predicates.
        assert_eq!(u32le(image(&e.encode(FILTER, "objectFilter", &json!({"predicates": []}), None, CTX, &map_filter)), 0), 0);
        // Another predicate kind has no encoding: the row stays as served.
        let other = json!({"predicates": [{"kind": "playersOnTeam", "teamIndex": 1}]});
        assert!(matches!(e.encode(FILTER, "objectFilter", &other, None, CTX, &map_filter), Encoded::Unsupported(_)));
        let wrong = e.encode(PLACEMENT, "objectFilter", &state, None, CTX, &map_filter);
        assert!(matches!(wrong, Encoded::Unsupported(_)), "not a type id 33 row");
    }

    #[test]
    fn the_knob_off_keeps_the_objects_and_filters_as_they_were() {
        let mut e = RowEncoders::new();
        e.set_interactable(false);
        let img = image(&e.encode(PLACEMENT, "object", &interactable_state(false), None, CTX, &map_filter)).to_vec();
        assert_eq!(img, object_default(), "no command slots: count 0, as before");
        let state = json!({"predicates": [{"kind": "playersWithActivityFlag", "flagNameHash": FLAG}]});
        assert!(matches!(e.encode(FILTER, "objectFilter", &state, None, CTX, &map_filter), Encoded::Unsupported(_)));
    }

    #[test]
    fn the_flag_list_goes_into_the_player_bundle_and_is_cleared() {
        let mut image = player_bundle_image([7; 8], true);
        let before = image.clone();
        assert_eq!(set_player_flags(&mut image, &[FLAG]), Some(1));
        assert_eq!((u32le(&image, 0x4C), u32le(&image, 0x50)), (1, FLAG));
        assert_eq!(&image[..0x4C], &before[..0x4C], "everything before the list stays");
        assert_eq!(&image[0x70..], &before[0x70..], "and everything after");
        assert_eq!(set_player_flags(&mut image, &[FLAG, 5]), Some(2));
        assert_eq!((u32le(&image, 0x54), u32le(&image, 0x4C)), (5, 2));
        assert_eq!(set_player_flags(&mut image, &[]), Some(0));
        assert_eq!(image, before, "cleared: back to the served image");
        assert_eq!(set_player_flags(&mut image, &[1; 9]), Some(8), "capacity 8");
        assert_eq!(set_player_flags(&mut [0u8; 0x60], &[1]), None);
    }

    /// Every offset the new images use is the 56578 descriptor's (fields.tsv, schemas.tsv).
    #[test]
    fn the_interactable_offsets_are_the_56578_descriptors() {
        let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578/rtti");
        let schemas = std::fs::read_to_string(dir.join("schemas.tsv")).expect("schemas.tsv");
        let fields = std::fs::read_to_string(dir.join("fields.tsv")).expect("fields.tsv");
        let t = |s: &str| u32::from_str_radix(s.trim_start_matches("0x"), 16).unwrap();
        let split = |l: &str| l.trim_end_matches('\r').split('\t').map(str::to_string).collect::<Vec<_>>();
        // (size, [(offset, kind, child tag)]) of a struct tag, and its array capacity and strides.
        let layout = |tag: u32| -> (usize, Vec<(usize, u32, u32)>, String, String) {
            let row = schemas.lines().skip(1).map(split).find(|f| t(&f[0]) == tag).unwrap_or_else(|| panic!("{tag:#x} not in schemas.tsv"));
            let fs = fields
                .lines()
                .skip(1)
                .map(split)
                .filter(|f| t(&f[0]) == tag)
                .map(|f| (f[4].parse().unwrap(), f[5].parse().unwrap(), f[6].parse::<u64>().unwrap() as u32))
                .collect();
            (row[2].parse().unwrap(), fs, row.get(5).cloned().unwrap_or_default(), row.get(6).cloned().unwrap_or_default())
        };
        // The player bundle: the player struct at +0x40 (0x80800646), whose +0x0C is the flag list.
        let (size, root, ..) = layout(TAG_PLAYER_BUNDLE);
        assert_eq!(size, PLAYER_BUNDLE_LEN);
        let player = root.iter().find(|f| f.0 == 0x40).expect("the player struct at +0x40");
        let (_, player_fields, ..) = layout(player.2);
        let list = player_fields.iter().find(|f| f.0 == 0xC).expect("the flag list at player +0x0C");
        assert_eq!(0x40 + 0xC, PLAYER_FLAG_COUNT, "the list's count");
        let (lsize, lfields, ..) = layout(list.2);
        assert_eq!(lfields.iter().map(|f| f.0).collect::<Vec<_>>(), vec![0, 4]);
        assert_eq!(lfields[0].1 & 0xFF, 5, "count: i32");
        assert_eq!(0x40 + 0xC + lfields[1].0, PLAYER_FLAGS, "the hashes follow the count");
        assert_eq!(0x40 + 0xC + lsize, 0x70, "the list ends where the next struct begins");
        let (esize, efields, cap, strides) = layout(lfields[1].2);
        assert_eq!((esize, efields.iter().map(|f| (f.0, f.1 & 0xFF)).collect::<Vec<_>>()), (32, vec![(4, 9)]));
        assert_eq!((cap.as_str(), strides.as_str()), ("8", "4,4,0"), "eight raw u32s, stride 4");
        assert_eq!(PLAYER_FLAG_CAPACITY, 8);
        assert!(root.iter().any(|f| f.0 == 0x70), "the next struct at +0x70");
        // The object: command list at +0x20 (count at +0x20, typed values from +0x30).
        let (_, object, ..) = layout(TAG_OBJECT);
        let cmds = object.iter().find(|f| f.0 == COMMAND_COUNT).expect("the command list at +0x20");
        let (csize, cfields, ..) = layout(cmds.2);
        assert_eq!(cfields.iter().map(|f| f.0).collect::<Vec<_>>(), vec![0, COMMAND_FIRST - COMMAND_COUNT]);
        assert_eq!(csize, (COMMAND_FIRST - COMMAND_COUNT) + 3 * COMMAND_STRIDE, "three commands of 0x40 bytes");
        // The interactable payload: i8 mode, ref at +4 (hash, i8 kind, i16 index), i32 +0xC, bool +0x10.
        let (isize, ifields, ..) = layout(TAG_INTERACTABLE_COMMAND);
        assert_eq!(isize, 20);
        assert_eq!(ifields.iter().map(|f| (f.0, f.1 & 0xFF)).collect::<Vec<_>>(), vec![(0, 3), (4, 1), (12, 5), (16, 2)]);
        let (_, rf, ..) = layout(ifields[1].2);
        assert_eq!(rf.iter().map(|f| (f.0, f.1 & 0xFF)).collect::<Vec<_>>(), vec![(0, 9), (4, 3), (6, 4)], "hash, kind i8 (+0x48), index i16 (+0x4A)");
        // The device command: 36 bytes, three (i32, i32, f32) channels.
        assert_eq!(layout(TAG_DEVICE_COMMAND).0, 36);
        assert!(COMMAND_FIRST + COMMAND_STRIDE + 0x10 + 36 <= 240, "slot 1's payload fits the 240-byte object");
        // The filter: predicate list at +0 (count at +0, typed values from +0x10, stride 0x30).
        let (fsize, ffields, ..) = layout(TAG_OBJECT_FILTER);
        assert_eq!((fsize, ffields.len()), (400, 1));
        let (psize, pfields, ..) = layout(ffields[0].2);
        assert_eq!((psize, pfields.iter().map(|f| f.0).collect::<Vec<_>>()), (FILTER_FIRST + FILTER_CAPACITY * FILTER_STRIDE, vec![0, FILTER_FIRST]));
        // The flag predicate: i8 value (2 bits, bias 1) at +0 and the raw u32 hash at +4.
        let (ssize, sfields, ..) = layout(TAG_FLAG_PREDICATE);
        assert_eq!(ssize, 8);
        assert_eq!(sfields.iter().map(|f| (f.0, f.1 & 0xFF)).collect::<Vec<_>>(), vec![(0, 3), (4, 9)]);
        // The hard-wipe row: bool, bool, i8 (2 bits, bias 1), then the timer struct at +4 whose
        // five i32 and f32 sit at +4..+0x18 of it (image +8..+0x1C).
        let (hsize, hfields, ..) = layout(TAG_HARD_WIPE);
        assert_eq!(hsize, HARD_WIPE_SIZE);
        assert_eq!(hfields.iter().map(|f| (f.0, f.1 & 0xFF)).collect::<Vec<_>>(), vec![(0, 2), (1, 2), (2, 3), (4, 1)]);
        let (_, tfields, ..) = layout(hfields[3].2);
        assert_eq!(
            tfields.iter().map(|f| (4 + f.0, f.1 & 0xFF)).collect::<Vec<_>>(),
            vec![(4, 2), (8, 5), (12, 5), (16, 5), (20, 5), (24, 5), (28, 11)]
        );
    }

    #[test]
    fn hard_wipe_globals_is_the_live_image_with_enabled_following_the_state() {
        let mut e = RowEncoders::new();
        let key = RowKey { group: 0x4786_C0E0, kind: KIND_HARD_WIPE, index: 1 };
        let mut want = vec![0u8; 32];
        want[8..12].copy_from_slice(&[0x00, 0x00, 0x00, 0x80]);
        want[12..16].copy_from_slice(&[0xFF, 0xFF, 0xFF, 0x7F]);
        want[28..32].copy_from_slice(&[0x00, 0x00, 0x80, 0x3F]);
        let off = e.encode(key, "hardWipeGlobals", &json!({"enabled": false}), None, CTX, &no_map);
        assert_eq!(image(&off), want.as_slice());
        let on = e.encode(key, "hardWipeGlobals", &json!({"enabled": true}), None, CTX, &no_map);
        want[0] = 1;
        assert_eq!(image(&on), want.as_slice());
        let Encoded::Row(Row { a: Some((tag, _)), .. }) = on else { panic!() };
        assert_eq!(tag, TAG_HARD_WIPE);
        // A served image with other bytes is overwritten in every field the live row fixes.
        let served = Row { has_a: true, has_b: false, a: Some((TAG_HARD_WIPE, vec![0xAA; 32])), b: None };
        let again = e.encode(key, "hardWipeGlobals", &json!({"enabled": true}), Some(&served), CTX, &no_map);
        assert_eq!(&image(&again)[..4], [1, 0, 0, 0]);
        assert_eq!(&image(&again)[4..], &want[4..]);
        // The wrong row type is refused.
        let bad = e.encode(RowKey { group: 1, kind: 17, index: 1 }, "hardWipeGlobals", &json!({"enabled": true}), None, CTX, &no_map);
        assert!(matches!(bad, Encoded::Unsupported(_)));
    }

    #[test]
    fn hard_wipe_countdown_writes_the_observed_timer_struct() {
        let mut img = vec![0xAAu8; HARD_WIPE_SIZE];
        set_hard_wipe(&mut img, true, true, Some(1234));
        fn u(img: &[u8], at: usize) -> u32 {
            u32::from_le_bytes(img[at..at + 4].try_into().unwrap())
        }
        assert_eq!(&img[..4], [1, 1, 0, 0], "armed, live");
        assert_eq!((img[4], u(&img, 8), u(&img, 0xC), u(&img, 0x14), u(&img, 0x18)), (1, 0xDA67_FA46, 0x2598_0646, 70, 1234));
        assert_eq!(&img[0x10..0x14], [0; 4]);
        assert_eq!(f32::from_le_bytes(img[0x1C..].try_into().unwrap()), 1.0);
        // The reset list and the idle row after it: armed, the timer idle, live 0 then 1.
        set_hard_wipe(&mut img, true, false, None);
        assert_eq!(&img[..8], [1, 0, 0, 0, 0, 0, 0, 0]);
        assert_eq!(u(&img, 8), i32::MIN as u32);
        assert_eq!(u(&img, 0x14), 0);
        set_hard_wipe(&mut img, true, true, None);
        assert_eq!(&img[..2], [1, 1]);
    }

    #[test]
    fn hard_wipe_countdown_image_survives_the_native_codec() {
        if std::env::var("D1_EBOOT").map_or(true, |p| !std::path::Path::new(&p).is_file()) {
            eprintln!("SKIP: set D1_EBOOT to the owned 56578 executable");
            return;
        }
        let mut img = vec![0u8; HARD_WIPE_SIZE];
        set_hard_wipe(&mut img, true, true, Some(1234));
        let enc = d1_rsat::encode(TAG_HARD_WIPE, &img).expect("encode");
        let dec = d1_rsat::decode(TAG_HARD_WIPE, &enc.payload).expect("decode");
        assert_eq!(&dec.object[..HARD_WIPE_SIZE], img.as_slice());
    }

    #[test]
    fn hard_wipe_image_survives_the_native_codec() {
        if std::env::var("D1_EBOOT").map_or(true, |p| !std::path::Path::new(&p).is_file()) {
            eprintln!("SKIP: set D1_EBOOT to the owned 56578 executable");
            return;
        }
        for enabled in [true, false] {
            let mut img = vec![0u8; HARD_WIPE_SIZE];
            set_hard_wipe(&mut img, enabled, false, None);
            let enc = d1_rsat::encode(TAG_HARD_WIPE, &img).expect("encode");
            let dec = d1_rsat::decode(TAG_HARD_WIPE, &enc.payload).expect("decode");
            assert_eq!(&dec.object[..HARD_WIPE_SIZE], img.as_slice(), "enabled={enabled}");
            assert_eq!(enc.bits + 2, 199, "the live body is 199 bits with the two fresh/presence bits");
        }
    }

    /// The new images go through the native encoder (d1-rsat) and come back as built (needs the eboot).
    #[test]
    fn the_interactable_images_survive_the_native_codec() {
        if std::env::var("D1_EBOOT").map_or(true, |p| !std::path::Path::new(&p).is_file()) {
            eprintln!("SKIP: set D1_EBOOT to the owned 56578 executable");
            return;
        }
        let mut e = RowEncoders::new();
        e.set_interactable(true);
        let object = image(&e.encode(PLACEMENT, "object", &interactable_state(false), None, CTX, &map_filter)).to_vec();
        let everyone = json!({"incarnation": 1, "present": true, "interactable": {"enabled": true, "used": {"stamp": 2, "value": false}}});
        let everyone = image(&e.encode(PLACEMENT, "object", &everyone, None, CTX, &map_filter)).to_vec();
        let filter = image(&e.encode(
            FILTER,
            "objectFilter",
            &json!({"predicates": [{"kind": "playersWithActivityFlag", "flagNameHash": FLAG}]}),
            None,
            CTX,
            &map_filter,
        ))
        .to_vec();
        let mut player = player_bundle_image([7; 8], true);
        set_player_flags(&mut player, &[FLAG]);
        let cases: Vec<(u32, Vec<u8>, Vec<(usize, usize)>)> = vec![
            (TAG_OBJECT, object, vec![(0x20, 4), (0x30, 4), (0x40, 1), (0x44, 4), (0x48, 1), (0x4A, 2), (0x4C, 4), (0x50, 1), (0x70, 4), (0x80, 36)]),
            (TAG_OBJECT, everyone, vec![(0x20, 4), (0x30, 4), (0x40, 1), (0x44, 5), (0x4A, 2), (0x4C, 4), (0x50, 1), (0x70, 4), (0x80, 36)]),
            (TAG_OBJECT_FILTER, filter, vec![(0, 4), (0x10, 4), (0x20, 1), (0x24, 4)]),
            (TAG_PLAYER_BUNDLE, player, vec![(0x40, 8), (0x4C, 4), (0x50, 4), (0x54, 4), (0x70, 4)]),
        ];
        for (tag, img, spans) in cases {
            let enc = d1_rsat::encode(tag, &img).expect("encode");
            let dec = d1_rsat::decode(tag, &enc.payload).expect("decode");
            for (at, n) in spans {
                assert_eq!(&dec.object[at..at + n], &img[at..at + n], "{tag:#x}: +{at:#x}..+{:#x} after the native codec", at + n);
            }
            eprintln!("{tag:#x}: {} bits through the client's codec", enc.bits);
        }
    }

    /// A wire codec that only builds frames, recording nothing.
    struct Fake;
    impl AhWireCodec for Fake {
        fn name(&self) -> &'static str {
            "fake"
        }
        fn encode(&self, _: &crate::messages::AhMessage) -> Result<Vec<u8>, crate::AhError> {
            Ok(Vec::new())
        }
        fn decode(&self, _: u32, w: &[u8]) -> Result<Vec<u8>, crate::AhError> {
            Ok(w.to_vec())
        }
        fn encode_sensor_entries(&self, f: &d1_oracle::sensor::SensorEntryFrame) -> Result<(Vec<u8>, usize), crate::AhError> {
            Ok((vec![f.gen, f.entries.len() as u8], 9))
        }
        fn encode_object(&self, tag: u32, _: &[u8]) -> Result<(u32, Vec<u8>), crate::AhError> {
            Err(crate::AhError::SchemaCodec { user_defined_type: 18, detail: format!("no {tag:#x}") })
        }
    }

    #[test]
    fn the_worker_runs_the_host_codec_off_the_calling_thread_in_order() {
        let plan = FramePlan { gen: 4, full: true, init: true, authority: None, entries: Vec::new() };
        let mut w = CodecWorker::spawn(Arc::new(Fake));
        w.submit(CodecJob::Frame(plan));
        w.submit(CodecJob::Object { tag: 0x8080_0595, image: vec![0; 128] });
        let mut got = Vec::new();
        while got.len() < 2 {
            if let Some(r) = w.poll() {
                got.push(r.expect("worker alive"));
            }
            std::thread::yield_now();
        }
        assert_eq!(got[0], CodecDone::Frame(Ok(EncodedFrame { bytes: vec![4, 0], stamp_bit: 9 })));
        assert!(matches!(&got[1], CodecDone::Object(Err(e)) if e.contains("0x80800595")));
    }

    fn hex(s: &str) -> Vec<u8> {
        (0..s.len() / 2).map(|i| u8::from_str_radix(&s[2 * i..2 * i + 2], 16).unwrap()).collect()
    }
}
