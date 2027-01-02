// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later

//! The Iron Temple's doors and its fire (#2717): the temple's double door stands open, and the gate to Vostok's observatory is
//! shut until somebody burns an Isenfyre Token at the courtyard's fire; then it is open for everybody in that space.
//!
//! Before the eight Iron Lords' statues stands an interaction each, "Attune Memory of ...", for the quests Still Among Us.
//!
//! Known (56578 content): the rows of bundle `0x2D745A7A` below, where the fire stands, and whose each statue is
//! (the text of its interaction, which the client shows only while the lord's flag, 6247 to 6254, is on). Community sources: the
//! token's use at the fire, and that the way is open while the Iron Banner is on.
//!
//! Ours: that the gate stays open until the last player has left, that the fire takes no second token meanwhile, [`REACH`],
//! and that the festival's temple does as the ordinary one.

use std::collections::HashMap;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex, OnceLock, Weak};

use serde_json::{json, Value};

use d1_oracle::sensor::SensorClientRef;

use crate::row_encoders::{EncodeContext, Encoded, RowEncoders, KIND_DEVICE, KIND_OBJECT};
use crate::rows::{Row, RowKey};

/// The Isenfyre Token.
pub const TOKEN: u32 = 730_655_315;
const GROUP: u32 = 0x2D74_5A7A;
/// `fire_pit_0_interactable`, and where the content places it.
const FIRE: i16 = 8;
const FIRE_PLACE: [f32; 3] = [-125.1, -65.0, 2.1];
/// `statue_1_interactable` to `statue_8_interactable`, from row 12 on: the word a use is counted by, and the incident the client
/// reports it as. That one is Timur's was seen (2 January 2027); the eight names of the client's table differ in the last digit alone.
const STATUES: i16 = 12;
const STATUE_USES: [(&str, u32); 8] = [
    ("statue_timur", 3395),
    ("statue_perun", 3393),
    ("statue_gheleon", 3394),
    ("statue_radegast", 3391),
    ("statue_skorri", 3392),
    ("statue_jolder", 3389),
    ("statue_felwinter", 3390),
    ("statue_silimar", 3396),
];
/// `o_iron_tower_gate` and its device.
const GATE: i16 = 21;
const GATE_DEVICE: i16 = 60;
/// `d_tomb_door_l` and `d_tomb_door_r`.
const DOORS: [i16; 2] = [58, 59];
/// Ours: how far from it, in metres, a report may be and still mean it.
const REACH: f32 = 3.0;

/// The word for the statue whose use the client reports as `incident`, if it is one.
pub fn statue(incident: u32) -> Option<&'static str> {
    STATUE_USES.iter().find(|s| s.1 == incident).map(|s| s.0)
}

/// Whether the fire of the space with this host id burns a token; it ends with its last connection.
fn fire(host: u64) -> Arc<AtomicBool> {
    static SPACES: OnceLock<Mutex<HashMap<u64, Weak<AtomicBool>>>> = OnceLock::new();
    let mut all = SPACES.get_or_init(Default::default).lock().unwrap_or_else(|e| e.into_inner());
    all.retain(|_, w| w.strong_count() > 0);
    if let Some(f) = all.get(&host).and_then(Weak::upgrade) {
        return f;
    }
    let f = Arc::new(AtomicBool::new(false));
    all.insert(host, Arc::downgrade(&f));
    f
}

/// One connection's view of its temple.
pub struct Temple {
    /// The Iron Banner is on: the gate is open without a token.
    banner: bool,
    /// Its space's; asked for late, as a guest takes the shared space's host id only at the end of the join.
    fire: Option<Arc<AtomicBool>>,
    /// Whether the gate was open when this client was last told.
    told: Option<bool>,
    /// The number of the last order to a device: each is above the one before.
    orders: u32,
    encoders: RowEncoders,
}

impl std::fmt::Debug for Temple {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Temple").field("told", &self.told).finish()
    }
}

impl Temple {
    /// The temple of `world`; `None` where there is none.
    pub fn for_world(world: &str) -> Option<Self> {
        let banner = match world {
            "social_observatory" | "fotl_observatory" => false,
            "social_observatory_iron_banner" => true,
            _ => return None,
        };
        let mut encoders = RowEncoders::new();
        encoders.set_interactable(true);
        encoders.device_rows = true;
        Some(Self { banner, fire: None, told: None, orders: 0, encoders })
    }

    fn fire(&mut self, host: u64) -> &AtomicBool {
        self.fire.get_or_insert_with(|| fire(host))
    }

    /// This client's player used an object standing at `at`, in the space `host`. Whether it was the fire and a token burns now.
    pub fn used(&mut self, host: u64, at: Option<[f32; 3]>) -> bool {
        let near = at.is_some_and(|p| p.iter().zip(FIRE_PLACE).map(|(a, b)| (a - b).powi(2)).sum::<f32>() <= REACH * REACH);
        near && !self.banner && !self.fire(host).swap(true, Ordering::Relaxed)
    }

    /// This client was told how the doors stand: a full list now would take the gate away.
    pub fn told(&self) -> bool {
        self.told.is_some()
    }

    /// A full list went out, or the last rows did not: all is told again.
    pub fn tell_again(&mut self) {
        self.told = None;
    }

    /// The rows this client is to be told now.
    pub fn due(&mut self, host: u64, stamp_tick: u32) -> Vec<SensorClientRef> {
        let open = self.banner || self.fire(host).load(Ordering::Relaxed);
        let first = self.told.is_none();
        if self.told.replace(open) == Some(open) {
            return Vec::new();
        }
        self.orders += 1;
        let device = |open: bool| json!({"position": u8::from(open), "revision": self.orders});
        let usable = |on: bool| json!({"incarnation": 1, "present": true, "interactable": {"enabled": on, "used": {"stamp": self.orders}}});
        let mut rows = vec![(KIND_OBJECT, FIRE, "object", usable(!open)), (KIND_DEVICE, GATE_DEVICE, "device", device(open))];
        if first {
            rows.push((KIND_OBJECT, GATE, "object", json!({"incarnation": 1, "present": true})));
            rows.extend(DOORS.map(|row| (KIND_DEVICE, row, "device", device(true))));
            rows.extend((STATUES..).take(STATUE_USES.len()).map(|row| (KIND_OBJECT, row, "object", usable(true))));
        }
        rows.into_iter().filter_map(|(kind, index, name, state)| self.encode(RowKey { group: GROUP, kind, index }, name, &state, stamp_tick)).collect()
    }

    fn encode(&mut self, key: RowKey, name: &str, state: &Value, stamp_tick: u32) -> Option<SensorClientRef> {
        // Objects and devices have both halves in content; a row that says otherwise makes the client drop the frame.
        let base = Row { has_a: true, has_b: true, a: None, b: None };
        match self.encoders.encode(key, name, state, Some(&base), EncodeContext { stamp_tick, machine: 0 }, &|_| None) {
            Encoded::Row(row) => Some(row.to_client(key)),
            other => {
                tracing::warn!("temple: {key} not encoded: {other:?}");
                None
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// `(kind, row, its first byte of state)`: an object's use (1 off, 2 on), a device's place.
    fn rows(due: &[SensorClientRef]) -> Vec<(u8, i16, f32)> {
        due.iter()
            .map(|c| {
                assert!(c.has_a && c.has_b, "as the content has them");
                let image = &c.a_value.as_ref().unwrap().1;
                let says = if c.name_i8 == KIND_DEVICE { f32::from_le_bytes(image[0..4].try_into().unwrap()) } else { f32::from(image[0x40]) };
                (c.name_i8, c.name_sub, says)
            })
            .collect()
    }

    fn temple(world: &str) -> Temple {
        Temple::for_world(world).unwrap()
    }

    #[test]
    fn a_token_at_the_fire_opens_the_gate_for_everybody_there() {
        const HOST: u64 = 0xD1A0_0000_0000_2717;
        let (mut a, mut b, mut elsewhere) = (temple("social_observatory"), temple("social_observatory"), temple("social_observatory"));
        let mut shut = vec![(4, 8, 2.0), (22, 60, 0.0), (4, 21, 0.0), (22, 58, 1.0), (22, 59, 1.0)];
        shut.extend((12..20).map(|row| (4, row, 2.0)));
        for t in [&mut a, &mut b] {
            assert_eq!(rows(&t.due(HOST, 100)), shut);
        }
        assert!(a.told() && a.due(HOST, 101).is_empty(), "told once");
        assert!(!a.used(HOST, Some([0.0; 3])) && !a.used(HOST, None), "a torch, and a report without a place");
        assert!(a.used(HOST, Some(FIRE_PLACE)));
        assert!(!b.used(HOST, Some(FIRE_PLACE)), "it takes one token");
        for t in [&mut a, &mut b] {
            assert_eq!(rows(&t.due(HOST, 200)), [(4, 8, 1.0), (22, 60, 1.0)]);
        }
        b.tell_again();
        assert_eq!(rows(&b.due(HOST, 300)).len(), 13, "after a full list");
        assert_eq!(rows(&elsewhere.due(HOST + 1, 300)), shut);
        drop((a, b));
        assert_eq!(rows(&temple("social_observatory").due(HOST, 400)), shut, "a new space, a new fire");
    }

    /// The names of the eight incidents, hashed (FNV-1, which ends with the last letter), by the digit of their statue.
    #[test]
    fn each_statue_has_the_incident_of_its_number() {
        let table = include_str!("../../../../fixtures/56578/incidents-56578.tsv");
        let hash = |incident: u32| {
            let row = table.lines().find(|l| l.split('\t').next() == Some(&incident.to_string())).unwrap();
            u32::from_str_radix(row.split('\t').nth(1).unwrap().trim_start_matches("0x"), 16).unwrap()
        };
        for (n, (word, incident)) in (b'1'..).zip(STATUE_USES) {
            assert_eq!(hash(incident) ^ u32::from(n), hash(3395) ^ u32::from(b'1'), "{word}");
        }
        assert_eq!((statue(3395), statue(3569)), (Some("statue_timur"), None));
    }

    #[test]
    fn the_iron_banners_temple_is_open_and_takes_no_token() {
        let mut t = temple("social_observatory_iron_banner");
        assert!(!t.used(1, Some(FIRE_PLACE)));
        assert_eq!(rows(&t.due(1, 100))[..2], [(4, 8, 1.0), (22, 60, 1.0)]);
        assert!(Temple::for_world("fotl_observatory").is_some() && Temple::for_world("city_tower_default1").is_none());
    }
}
