// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later

//! The bridge's side of [`crate::goes_on`]: it keeps the record of its run, and goes on with the run of a host that is gone.
//!
//! To go on, a new sidecar is told all the old one was told, with the same seed, before the players' games get their first list;
//! what it answers goes into the row table as ever, but nobody is paid or told anything a second time. The players are then put
//! where they were, as late joiners, and the scripts' clock runs on once they are there.

use super::*;
use crate::goes_on::{claim, hex, unhex, Head, Journal, Record, Seat, Step, World};

/// A replay that takes longer is given up. (Half an hour of a strike took 2 s in the test.)
const LONGEST: Duration = Duration::from_secs(60);

/// A record being replayed.
pub(super) struct Replay {
    record: Record,
    steps: std::vec::IntoIter<Step>,
    next: Option<Step>,
    /// Ticks sent and not answered yet.
    waiting: u64,
    since: Instant,
    /// The name of the last phase.
    phase: Option<String>,
}

impl Replay {
    /// How the scripts were started.
    pub(super) fn head(&self) -> Head {
        self.record.head.clone()
    }
}

struct Nobody;
impl ActivityRewards for Nobody {
    fn grant_activity_rewards(&mut self, _: &CharacterRef, _: u32, _: &ActivityOutcome) -> Result<(), String> {
        Ok(())
    }
}

fn row_name(k: &RowKey) -> String {
    format!("{}:{}", k.group, k.index)
}

impl ScriptBridge {
    /// Tests: where the records are.
    pub fn set_goes_on(&mut self, dir: Option<std::path::PathBuf>) {
        self.goes_on = dir;
    }

    /// The activity whose scripts run here.
    pub fn activity(&self) -> Option<u16> {
        self.run.as_ref().map(|r| r.activity.index)
    }

    /// The player who joins was in a run of `activity` whose host is gone: it goes on here. The slice set the player was in and
    /// the spawn point there. Call it before the join is passed on.
    pub fn take_up(&mut self, activity: u16, identity: &[u8]) -> Option<(u32, u32)> {
        if self.run.is_none() && self.going_on.is_none() {
            let record = claim(self.goes_on.as_ref()?, Some(activity), identity)?;
            let seats = record.world.seats.iter().filter_map(|s| Some((player_key_bytes(&CharacterRef { identity: unhex(&s.identity)? })?, s.at?)));
            self.places = seats.collect();
            tracing::info!("⭐ the mission goes on: activity {activity}, {} steps, {} player(s)", record.steps.len(), record.world.seats.len());
            self.going_on = Some(record);
        }
        // Once: a player who comes again later has been elsewhere since.
        self.places.remove(&player_key_bytes(&CharacterRef { identity: identity.to_vec() })?)
    }

    /// A run begins: with the record it goes on with, if there is one.
    pub(super) fn going_on_begins(&mut self, now: Instant) {
        let Some(record) = self.going_on.take() else { return };
        // The players' slots are those they had; who is not back yet has left.
        let joined = std::mem::take(&mut self.players);
        self.players = record.world.seats.iter().filter_map(|s| unhex(&s.identity)).map(|identity| CharacterRef { identity }).collect();
        self.left_players = self.players.iter().filter_map(player_key_bytes).collect();
        self.left_at = self.left_players.iter().map(|k| (*k, record.last_tick().unwrap_or(0))).collect();
        for c in joined {
            let key = player_key_bytes(&c);
            key.map(|k| self.left_players.remove(&k));
            match self.players.iter_mut().find(|p| player_key_bytes(p) == key) {
                Some(slot) => *slot = c,
                None => self.players.push(c),
            }
        }
        if let Some(tick) = record.last_tick() {
            self.rows.align_to(tick as u32 + 1, now);
        }
        let steps = record.steps.clone().into_iter();
        self.paid_after = Some(std::mem::replace(&mut self.rewards, Arc::new(Mutex::new(Nobody))));
        if let Some(run) = self.run.as_mut() {
            run.replay = Some(Replay { record, steps, next: None, waiting: 0, since: now, phase: None });
        }
    }

    pub(super) fn replays(&self) -> bool {
        self.run.as_ref().is_some_and(|r| r.replay.is_some())
    }

    /// The scripts were started as `head` says: from here on there is a record, if records are kept.
    pub(super) fn record_begins(&mut self, head: Head) {
        let Some(run) = self.run.as_ref() else { return };
        let (Some(dir), None) = (self.goes_on.as_ref(), run.replay.as_ref()) else { return };
        // A patrol has nothing to lose, a raid has its checkpoints, and a match is over sooner than it is found again.
        let name = &run.activity.activity;
        if self.ambient.is_some() || name.contains("patrol") || name.contains("pvp_") || self.is_raid(run.activity.index) {
            return;
        }
        match Journal::create(dir, &head) {
            Ok(j) => self.journal = Some(j),
            Err(e) => tracing::warn!("the mission goes on: no record of this run ({e})"),
        }
    }

    pub(super) fn record_ends(&mut self) {
        if let Some(j) = self.journal.take() {
            j.over();
        }
    }

    pub(super) fn record_due(&mut self) {
        if self.journal.as_ref().is_some_and(Journal::due) {
            let world = self.host_side();
            if let Some(j) = self.journal.as_mut() {
                j.write(&world);
            }
        }
    }

    /// The part of the run that is not the scripts'.
    fn host_side(&self) -> World {
        let Some(run) = self.run.as_ref() else { return World::default() };
        let again = self.restart_area();
        let at = |p: &CharacterRef| {
            let set = run.whereabouts.get(&player_key_bytes(p)).and_then(|w| w.at);
            let here = set.and_then(|set| Some((set, self.spawn_in(run, set)?)));
            here.or(again).or(set.map(|s| (s, crate::spawn_transitions::UNNAMED)))
        };
        let gone = |p: &CharacterRef| {
            let key = player_key_bytes(p).filter(|k| self.left_players.contains(k))?;
            Some(self.left_at.get(&key).copied().unwrap_or(0))
        };
        let down = |(k, said): (&RowKey, &(i32, i32, i32, bool))| {
            let incarnation = self.encoders.actor_incarnation(k, said.0).filter(|_| said.3 && said.0 > 0)?;
            Some((row_name(k), incarnation as u32))
        };
        World {
            phase: run.mission_phase.map(|p| p.index as u32),
            lifetime: run.lifetime_state,
            list: run.list_slice,
            start_relisted: run.start_relisted,
            seats: self.players.iter().map(|p| Seat { identity: hex(&p.identity), at: at(p), gone: gone(p) }).collect(),
            lost: self.encoders.losses().map(|(k, wave, lost)| (row_name(k), (wave, lost))).collect(),
            dead: run.reports.member_said.iter().filter_map(down).collect(),
            score: run.score.iter().map(|(k, s)| (hex(k), s.clone())).collect(),
            wiped: run.wiped,
            special_weapon: run.special_weapon_granted,
        }
    }

    /// Goes on with the replay. Nothing goes out to the players meanwhile.
    pub(super) fn replay_due(&mut self, now: Instant) {
        loop {
            let Some(run) = self.run.as_mut() else { return };
            let Some(replay) = run.replay.as_mut() else { return };
            if now.saturating_duration_since(replay.since) > LONGEST {
                return self.replay_fails("it takes too long", now);
            }
            let Some(link) = run.link.as_mut() else { return };
            match link.poll() {
                None => break,
                Some(LinkEvent::Closed(reason)) => return self.replay_fails(&reason, now),
                Some(LinkEvent::Msg(SidecarMsg::Error { text, fatal: true })) => return self.replay_fails(&text, now),
                Some(LinkEvent::Msg(SidecarMsg::TickDone { .. })) => replay.waiting = replay.waiting.saturating_sub(1),
                Some(LinkEvent::Msg(m)) => {
                    if let SidecarMsg::Phase { name, .. } = &m {
                        replay.phase.clone_from(name);
                    }
                    // Only what the rows and the run are made of: the rest was said and paid by the host that is gone.
                    if matches!(m, SidecarMsg::Loaded { .. } | SidecarMsg::Ready { .. } | SidecarMsg::Rows { .. } | SidecarMsg::RowsCleared { .. }
                        | SidecarMsg::Phase { .. } | SidecarMsg::ActivityFlag { .. } | SidecarMsg::HardWipeArmed { .. } | SidecarMsg::Error { .. })
                    {
                        self.apply(m, now);
                    }
                    if let Some(run) = self.run.as_mut() {
                        (run.lifetime_unsent, run.start_ramp) = (false, 0);
                    }
                }
            }
        }
        // A wipe also resets what is the host's: it is told when everything before it is answered.
        while let Some(run) = self.run.as_mut().filter(|r| r.loaded) {
            let (Some(replay), Some(link)) = (run.replay.as_mut(), run.link.as_mut()) else { return };
            let Some(step) = replay.next.take().or_else(|| replay.steps.next()) else {
                if replay.waiting == 0 {
                    self.replay_ends(now);
                }
                return;
            };
            let wipe = step == Step::Msg(HostMsg::HardWipe);
            if wipe && replay.waiting > 0 {
                replay.next = Some(step);
                return;
            }
            let sent = match &step {
                Step::Ticks(a, b) => (*a..=*b).try_for_each(|now| {
                    replay.waiting += 1;
                    link.send(&HostMsg::Tick { now })
                }),
                Step::Msg(m) => link.send(m),
            };
            match step {
                Step::Msg(HostMsg::ActiveBundles { bundles, passed }) => run.areas_sent = Some((bundles, passed)),
                _ if wipe => {
                    self.wipe_rows();
                },
                _ => {}
            }
            if let Err(e) = sent {
                return self.replay_fails(&e, now);
            }
        }
    }

    /// Everything is as it was: the run goes on once its players are there.
    fn replay_ends(&mut self, now: Instant) {
        let Some(run) = self.run.as_mut() else { return };
        let phase = run.mission_phase.map(|p| p.index as u32);
        if run.replay.as_ref().is_some_and(|r| r.record.world.phase != phase) {
            return self.replay_fails(&format!("it ends in phase {phase:?}"), now);
        }
        let Some(Replay { record, since, phase: name, .. }) = run.replay.take() else { return };
        let world = &record.world;
        self.rewards = self.paid_after.take().unwrap_or_else(|| self.config.rewards.clone());
        let region = self.served_start.or(run.activity.start);
        (run.started, run.started_at, run.resumed) = (true, Some(now), true);
        (run.lifetime_state, run.ramp_done) = (world.lifetime, true);
        (run.wiped, run.special_weapon_granted, run.start_relisted) = (world.wiped, world.special_weapon, world.start_relisted);
        run.score = world.score.iter().filter_map(|(k, s)| Some((unhex(k)?.try_into().ok()?, s.clone()))).collect();
        (run.believed_slice, run.current_slice, run.host_moved, run.cine_set) = (region, None, None, None);
        run.arrival = region.map(|region| Arrival::Moving { region, since: now });
        // Everybody has passed what the party had.
        let passed = run.areas_sent.take().map_or_else(Vec::new, |(_, p)| p);
        run.way.bundles.extend(passed.iter().map(|b| (*b, 0)));
        for key in self.players.iter().map(player_key_bytes) {
            run.whereabouts.insert(key, Whereabouts::seeded(&passed));
        }
        let list = world.list.and_then(|set| Some((set, run.slice_list(set)?)));
        if let Some((set, list)) = list {
            run.list_slice = Some(set);
            let lifetime = run.activity.lifetime;
            relist_rows(&mut self.rows, None, list, &[lifetime]);
        }
        // Who fell stays down. Every game comes anew, so a squad that lost some stands with the rest.
        let rows: Vec<(RowKey, Row)> = self.rows.rows().map(|(k, r)| (*k, r.clone())).collect();
        for (key, row) in rows {
            let name = row_name(&key);
            let less = match key.kind {
                crate::row_encoders::KIND_SQUAD => world.lost.get(&name).and_then(|(wave, lost)| self.encoders.stands_less(&key, &row, *wave, lost)),
                crate::row_encoders::KIND_ACTOR => {
                    let same = self.encoders.actor_up(&key).is_some_and(|i| world.dead.get(&name) == Some(&i));
                    same.then(|| self.encoders.take_away(&key)).flatten()
                }
                _ => None,
            };
            if let Some(row) = less {
                self.rows.set(key, row);
            }
        }
        // What the replay would have had the host say.
        self.region_out = None;
        self.incidents_out.clear();
        self.framework_events.clear();
        self.framework_events.extend(name.map(crate::encounter_framework::Event::ScriptsBeginAt));
        self.set_lifetime();
        self.name_later_players();
        self.tell_party();
        self.rows.request_full();
        match record.go_on() {
            Ok(j) => self.journal = Some(j),
            Err(e) => tracing::warn!("the mission goes on: its record can't be written on ({e})"),
        }
        let stamp = self.rows.tick(now);
        if let Some(run) = self.run.as_mut() {
            run.last_tick = Some(stamp);
        }
        self.send_players();
        tracing::info!("⭐ the mission goes on in phase {phase:?}, slice set {region:?}, after {:.1} s", now.saturating_duration_since(since).as_secs_f64());
    }

    /// The run can't be built again (other scripts, for one): the mission begins at the phase it was in.
    fn replay_fails(&mut self, why: &str, now: Instant) {
        let Some(mut run) = self.run.take() else { return };
        self.rewards = self.paid_after.take().unwrap_or_else(|| self.config.rewards.clone());
        let Some(replay) = run.replay.take() else { return };
        let phase = replay.record.world.phase.filter(|p| *p > 0);
        tracing::warn!("⚠ the mission does not go on where it was ({why}); it begins at phase {phase:?}");
        replay.record.give_up();
        let index = run.activity.index;
        self.start_phase.extend(phase.map(|p| (index, p)));
        self.region_out = None;
        self.framework_events.clear();
        self.incidents_out.clear();
        self.begin_run(run.activity, index, now);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const WORLD: &str = "strike_oath";
    const START: u32 = 24;
    const PLAYED: u32 = 600;
    const HOST: u64 = 0xD1A0_0000_0000_0042;

    #[derive(Default)]
    struct Said(Vec<String>);
    struct Paid(Arc<Mutex<Said>>);
    impl ActivityRewards for Paid {
        fn grant_activity_rewards(&mut self, c: &CharacterRef, _: u32, o: &ActivityOutcome) -> Result<(), String> {
            self.0.lock().unwrap().0.push(format!("{c:?} {o:?}"));
            Ok(())
        }
    }

    fn join(n: u8) -> ClientMessage {
        let mut struct_image = vec![0u8; 0x200];
        struct_image[0x10..0x38].fill(n);
        ClientMessage::JoinRequest { struct_image }
    }

    fn in_set(region: u32) -> ClientMessage {
        let mut struct_image = vec![0u8; 0x220];
        struct_image[0xB8..0xBC].copy_from_slice(&region.to_le_bytes());
        struct_image[0xBC..0xC0].copy_from_slice(&0x1234_5678u32.to_le_bytes());
        ClientMessage::ClientAuthoritativeDataUpdate { struct_image }
    }

    struct Game {
        b: ScriptBridge,
        now: Instant,
    }

    impl Game {
        fn new(config: &Arc<ScriptConfig>, records: &std::path::Path, now: Instant) -> Self {
            let mut b = ScriptBridge::new(config.clone());
            b.set_goes_on(Some(records.to_owned()));
            b.encoders.set_squad_generation(true); // as the hosted profile has it
            Self { b, now }
        }

        fn run(&self) -> &Run {
            self.b.run.as_ref().unwrap()
        }

        /// Looks at the sidecar until `done`, the clock standing still.
        fn until(&mut self, done: impl Fn(&ScriptBridge) -> bool) {
            let t = Instant::now();
            while !done(&self.b) {
                assert!(t.elapsed() < Duration::from_secs(120), "stuck: {:?}", self.b.run.as_ref().and_then(|r| r.halted.clone()));
                self.b.sensor_due(self.now);
                std::thread::sleep(Duration::from_micros(200));
            }
        }

        /// One tick of the script clock, answered.
        fn tick(&mut self) {
            self.now += Duration::from_millis(100);
            self.b.sensor_due(self.now);
            self.until(|b| b.run.as_ref().unwrap().ticks_out == 0);
            self.b.sensor_due(self.now);
        }

        fn says(&mut self, inputs: &[(u32, HostMsg)], at: u32) {
            for (_, m) in inputs.iter().filter(|(t, _)| *t == at) {
                self.b.send(m.clone());
            }
        }

        fn rows(&self) -> BTreeMap<RowKey, Row> {
            self.b.rows().rows().map(|(k, r)| (*k, r.clone())).collect()
        }
    }

    /// A real strike's scripts with a synthetic player. Its host is killed in the middle of it, another one goes on with the
    /// record, and both are compared with the same run uncut: every row of the world, tick by tick until the end.
    #[test]
    fn a_strike_goes_on_after_its_host_is_killed() {
        let (Ok(_), Ok(exports)) = (std::env::var("D1_TIGER_DIR"), std::env::var("D1_BUNDLES_DIR")) else {
            return eprintln!("skipped: needs D1_TIGER_DIR (the script runtime) and D1_BUNDLES_DIR (the worlds' exports)");
        };
        let root = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../..");
        let player = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("src/script_bridge/going_on_player.mjs");
        let out = std::process::Command::new("node").arg(player).args([WORLD, &PLAYED.to_string()]).output().unwrap();
        assert!(out.status.success(), "{}", String::from_utf8_lossy(&out.stderr));
        let inputs: Vec<(u32, HostMsg)> = String::from_utf8(out.stdout).unwrap().lines().filter_map(|l| serde_json::from_str(l).ok()).collect();
        assert!(inputs.len() > 50, "{} inputs", inputs.len());

        let fixtures = root.join("ps4/fixtures/56578");
        let mut worlds = crate::generated::GeneratedWorlds::load(&fixtures.join("worlds")).unwrap();
        worlds.load_slice_states(&std::fs::read_to_string(fixtures.join("scripts/slice-states.tsv")).unwrap()).unwrap();
        let base = d1_oracle::sensor::SensorPhaseUpdate { gen: 0, name_hash: 0, name_i8: 0x10, name_sub: 3, phase: 0, tail: None, clients: Vec::new(), authority: None };
        let line = format!("90 {WORLD} 0x4786c0e0 @generated start={START} hash=0x3148876e");
        let mut activity = ScriptedActivity::parse_with(&line, &base, &|e| Err(e.into()), Some(&worlds)).unwrap();
        activity.bundles_path = Some(format!("{exports}/{WORLD}.json"));
        let paid = Arc::new(Mutex::new(Said::default()));
        let mut config = super::super::tests::test_config(Arc::new(Mutex::new(Paid(paid.clone()))));
        config.sidecar = ["env", &format!("D1_SCRIPTS_DIR={}", root.join("ps4/scripts/56578").display()), "node", &root.join("tools/script-host/src/sidecar.mjs").display().to_string()].map(String::from).to_vec();
        config.activities = HashMap::from([(90, activity)]);
        let config = Arc::new(config);
        let scratch = std::env::temp_dir().join(format!("goes-on-strike-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&scratch);
        let (first, second) = (scratch.join("first"), scratch.join("second"));
        std::fs::create_dir_all(&second).unwrap();

        let mut uncut = Game::new(&config, &first, Instant::now());
        uncut.b.on_client_message(&join(7), 90, HOST, uncut.now);
        uncut.b.on_client_message(&in_set(START), 90, HOST, uncut.now);
        uncut.b.client_sensed(uncut.now);
        uncut.until(|b| b.run.as_ref().unwrap().started);
        let cut = PLAYED * 10 / 2;
        for at in 1..=cut {
            uncut.says(&inputs, at);
            uncut.tick();
        }
        let cut_at = uncut.now;
        // The host dies: all there is of the run is its record, the last line of it cut off.
        let record = std::fs::read_dir(&first).unwrap().flatten().find(|f| f.path().extension().is_some_and(|e| e == "jsonl")).unwrap();
        let world = uncut.b.host_side();
        uncut.b.journal.as_mut().unwrap().write(&world);
        let mut bytes = std::fs::read(record.path()).unwrap();
        println!("record: {} bytes in {} s, {} B/s", bytes.len(), cut / 10, bytes.len() as u32 / (cut / 10));
        bytes.extend_from_slice(b"{\"ticks\":[99");
        std::fs::write(second.join("1.jsonl"), bytes).unwrap();

        // A player nobody knows of begins anew; who was there goes on.
        let mut next = Game::new(&config, &second, uncut.now + Duration::from_millis(100));
        assert_eq!(next.b.take_up(90, &[9; 40]), None);
        let (region, _) = next.b.take_up(90, &[7; 40]).expect("a run to go on with");
        next.b.set_served_start(Some(region));
        let t = Instant::now();
        next.b.on_client_message(&join(7), 90, HOST, next.now);
        next.until(|b| !b.replays());
        println!("phase {:?}, {} squads that lost somebody", next.run().mission_phase, uncut.b.host_side().lost.len());
        println!("replayed in {:.1} s, back in slice set {region}", t.elapsed().as_secs_f64());
        assert!(next.run().resumed && next.run().started);
        assert!(paid.lock().unwrap().0.is_empty());

        // The pause: as long for the one as for the other. Nobody fell twice and nobody stands again.
        let pause = Duration::from_secs(40);
        next.b.on_client_message(&in_set(region), 90, HOST, next.now);
        for g in [&mut uncut, &mut next] {
            g.now = cut_at + pause;
            let stamp = g.b.rows.tick(g.now);
            g.b.run.as_mut().unwrap().last_tick = Some(stamp);
            g.tick();
        }
        assert!(next.run().arrival.is_none());
        assert_eq!(uncut.run().last_tick, next.run().last_tick, "one clock");
        compare(&uncut, &next, 0);
        for at in cut + 1..=PLAYED * 10 {
            for g in [&mut uncut, &mut next] {
                g.says(&inputs, at);
                g.tick();
            }
            compare(&uncut, &next, at);
        }
        assert_eq!(uncut.run().mission_phase, next.run().mission_phase);
        assert_eq!(uncut.run().lifetime_state, next.run().lifetime_state);

        // It is cut twice more, the same record written on: a squad lost one of its first cell by then, and then all.
        let cells = |r: &Row| -> Vec<i32> { r.a.as_ref().unwrap().1[0x30..0x40].chunks(2).map(|c| i32::from(i16::from_le_bytes([c[0], c[1]]))).collect() };
        let generation = |r: &Row| u32::from_le_bytes(r.a.as_ref().unwrap().1[0x44..0x48].try_into().unwrap());
        let stands = |(k, r): &(RowKey, Row)| next.b.encoders.stands_whole(k) && cells(r)[0] > 0 && cells(r).iter().sum::<i32>() > 1;
        let (squad, row) = next.rows().into_iter().find(stands).expect("a squad that stands");
        let mut one = vec![0; 8];
        one[0] = 1;
        for lost in [one, cells(&row)] {
            next.b.encoders.note_lost(&squad, generation(&next.rows()[&squad]), &lost);
            let world = next.b.host_side();
            next.b.journal.as_mut().unwrap().write(&world);
            drop(next);
            next = Game::new(&config, &second, uncut.now);
            let (region, _) = next.b.take_up(90, &[7; 40]).expect("once more");
            next.b.set_served_start(Some(region));
            next.b.on_client_message(&join(7), 90, HOST, next.now);
            next.until(|b| !b.replays());
            let left: Vec<i32> = cells(&row).iter().zip(&lost).map(|(n, l)| n - l).collect();
            assert_eq!(cells(&next.rows()[&squad]), left, "without {lost:?}");
            let whole = next.rows().remove(&squad).unwrap();
            next.b.rows.set(squad, row.clone());
            compare(&uncut, &next, PLAYED * 10 + 1);
            next.b.rows.set(squad, whole);
        }
        // A record that does not end where it says: the mission begins at the phase it was in, and the record is gone.
        let file = next.b.journal.take().map(drop).and_then(|_| std::fs::read_dir(&second).unwrap().flatten().next()).unwrap().path();
        let text = std::fs::read_to_string(&file).unwrap() + "{\"world\":{\"phase\":2}}\n";
        std::fs::write(&file, text).unwrap();
        let mut next = Game::new(&config, &second, uncut.now);
        next.b.take_up(90, &[7; 40]).expect("it can be read");
        next.b.on_client_message(&join(7), 90, HOST, next.now);
        next.until(|b| !b.replays());
        assert!(!next.run().resumed && !file.exists());
        next.until(|b| b.run.as_ref().unwrap().mission_phase.is_some_and(|p| p.index == 2));
        // Everybody leaves and the mission is over: nothing is left to go on with.
        next.b.forget_run(next.now);
        assert!(claim(&second, None, &[7; 40]).is_none());
        let _ = std::fs::remove_dir_all(&scratch);
    }

    fn compare(uncut: &Game, next: &Game, at: u32) {
        let (a, b) = (uncut.rows(), next.rows());
        let other: Vec<_> = a.keys().chain(b.keys()).collect::<std::collections::BTreeSet<_>>().into_iter().filter(|k| a.get(k) != b.get(k)).collect();
        if let Some(k) = other.first() {
            let bytes = |r: Option<&Row>| r.and_then(|r| r.a.clone()).map(|(_, i)| i).unwrap_or_default();
            let (x, y) = (bytes(a.get(k)), bytes(b.get(k)));
            let at_byte: Vec<_> = (0..x.len().max(y.len())).filter(|i| x.get(*i) != y.get(*i)).map(|i| (i, x.get(i).copied(), y.get(i).copied())).take(24).collect();
            panic!("tick {at}: {} of {} rows differ; {k}: {at_byte:?}; {other:?}", other.len(), a.len());
        }
    }
}
