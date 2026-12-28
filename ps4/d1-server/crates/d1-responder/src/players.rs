// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! ⭐ Stream O3: **which player a piece of work is for**, so one responder serves several players
//! (integration review, finding 4).
//!
//! With `D1_MP=1` every BAP connection signs on as its own player (`mp::note_request`). Before this,
//! every connection was still served the knobs' SOIDs (`D1_ACCOUNT_SOID`, `D1_CHARACTER_SOID`,
//! `D1_PROFILE_SOID`) and the one player store's profile, so two players were the same player to
//! the client and to the grants. Now:
//!
//! * **Each connection has a full identity**: account, character and profile SOIDs from the player
//!   store's scheme. With the store on (`D1_STORE=1`) they are `identities.json`'s; without it the
//!   same allocation in memory (`player_store::Identity::allocated`, `0xD101_0000_nnnn_n001/101/201`).
//!   The responder's own player (`--npid`, the store's `D1_STORE_PLAYER`) keeps the knobs, so a
//!   one-player run serves exactly what it served before.
//! * **The connection's task carries it.** The BAP connection task runs inside [`CONNECTION`]'s
//!   scope; work it hands to a thread carries the player across ([`current`], [`run_as`]).
//!   `crate::env_soid` answers the three identity knobs from it, so every id the connection loop
//!   serves is the connection's own, and `player_store` serves and edits that player's record.
//! * **Off by default.** With `D1_MP` unset nothing is registered, [`current`] is always `None`,
//!   and every answer is the knobs' as before.
//!
//! `[I]`: a connection is known only once it signed on, at its account sign-in (world
//! server request 503, `mp::note_request`). Anything served before
//! that is the knobs'. A second BAP connection of one client that never sends 503 is served the
//! knobs too.

use std::cell::Cell;
use std::collections::{BTreeMap, HashMap};
use std::sync::{Mutex, OnceLock};

use crate::player_store::Identity;

tokio::task_local! {
    /// The BAP connection a task serves (`main.rs` scopes each connection's task with it).
    pub static CONNECTION: u64;
}

thread_local! {
    /// The player a thread works for ([`run_as`]): a vendor op or a command run off the
    /// connection's task.
    static PLAYER: Cell<Option<Identity>> = const { Cell::new(None) };
}

fn registry() -> &'static Mutex<HashMap<u64, Identity>> {
    static R: OnceLock<Mutex<HashMap<u64, Identity>>> = OnceLock::new();
    R.get_or_init(Default::default)
}

/// The connections that sent `queuez_register`, in order (the per-player primary, [`is_primary`]).
fn registered() -> &'static Mutex<Vec<u64>> {
    static R: OnceLock<Mutex<Vec<u64>>> = OnceLock::new();
    R.get_or_init(Default::default)
}

/// The responder's own player: the knobs (`D1_ACCOUNT_SOID`, `D1_CHARACTER_SOID`,
/// `D1_PROFILE_SOID`).
pub fn primary() -> Identity {
    Identity::from_env()
}

/// `conn` signed on as `identity` (`mp::note_request`).
pub fn register(conn: u64, identity: Identity) {
    let back = of_account(identity.account).is_none();
    if let Ok(mut r) = registry().lock() {
        r.insert(conn, identity);
    }
    // On (again): the games that follow its card get one that can be joined.
    if back {
        run_as(Some(identity), || card_changed(2));
    }
}

/// `conn` closed (`mp::ConnGuard`).
pub fn forget(conn: u64) {
    let gone = registry().lock().ok().and_then(|mut r| r.remove(&conn));
    if let Ok(mut r) = registered().lock() {
        r.retain(|c| *c != conn);
    }
    if let Ok(mut f) = followed().lock() {
        f.retain(|(viewer, ..), _| *viewer != conn);
    }
    // Its player's last connection: the cards that follow it drop the activity.
    if let Some(i) = gone.filter(|i| of_account(i.account).is_none()) {
        if let Ok(mut s) = signed_off_players().lock() {
            s.insert(i.account, i);
        }
        run_as(Some(i), || {
            note_activity(None);
            card_changed(2); // also from Orbit: the card stops being joinable
        });
    }
}

fn signed_off_players() -> &'static Mutex<HashMap<u64, Identity>> {
    static S: OnceLock<Mutex<HashMap<u64, Identity>>> = OnceLock::new();
    S.get_or_init(Default::default)
}

/// The identity a player who has since signed off had.
pub fn signed_off(account: u64) -> Option<Identity> {
    signed_off_players().lock().ok()?.get(&account).copied()
}

/// Whether `account` is another player whose game is closed. Only an account this server gave a player
/// counts (never a bot, nor any other id a family may be rooted at).
pub fn is_off(account: u64) -> bool {
    of_account(account).is_none()
        && account != current().unwrap_or_else(primary).account
        && crate::bot_cards::bot_of(account).is_none()
        && (signed_off(account).is_some() || crate::mp::is_account(account))
}

/// Who a friend who is off is, when there are cards of theirs to serve: with a store, one whose record is in
/// `dir` (as they signed off in this run, else by the store's identity scheme); without, one who signed off.
pub fn offline_friend(account: u64, dir: Option<&std::path::Path>) -> Option<Identity> {
    let was = signed_off(account);
    match dir {
        Some(dir) => crate::player_store::Store::file_for(dir, account).exists().then(|| was.unwrap_or_else(|| derived(account))),
        None => was,
    }
}

/// The cards each connection's game follows for other players (family 0 the peer card, 2 the roster
/// card), by (connection, family, account): the version of the last update it was sent, and whether
/// the card has changed since.
fn followed() -> &'static Mutex<BTreeMap<(u64, u8, u64), (u32, bool)>> {
    static F: OnceLock<Mutex<BTreeMap<(u64, u8, u64), (u32, bool)>>> = OnceLock::new();
    F.get_or_init(Default::default)
}

/// This connection was sent `account`'s card (the answer to its subscription): updates to it
/// count from here. The player's own card is pushed with its loadout, not here.
pub fn follow_card(family: u8, account: u64) {
    let Ok(conn) = CONNECTION.try_with(|c| *c) else { return };
    // A friend who is off is followed too, when their own card was served: a neutral one has other keys.
    let off = || {
        let dir = crate::player_store::Config::from_env().map(|c| c.dir);
        is_off(account) && offline_friend(account, dir.as_deref()).is_some()
    };
    if of_connection(conn).is_some_and(|i| i.account != account) && (of_account(account).is_some() || off()) {
        if let Ok(mut f) = followed().lock() {
            f.insert((conn, family, account), (0, false));
        }
    }
}

/// This connection's game unsubscribed from `account`'s card.
pub fn unfollow_card(family: u8, account: u64) {
    if let (Ok(conn), Ok(mut f)) = (CONNECTION.try_with(|c| *c), followed().lock()) {
        f.remove(&(conn, family, account));
    }
}

/// The current player's card changed: every game that follows it is due the new one. Without the
/// peer card's the others keep the gear it signed on with, and a gun equipped since does 1 damage to them.
pub fn card_changed(family: u8) {
    let account = current().unwrap_or_else(primary).account;
    if let Ok(mut f) = followed().lock() {
        f.iter_mut().filter(|((_, c, a), _)| (*c, *a) == (family, account)).for_each(|(_, (_, due))| *due = true);
    }
}

/// The activity each signed-on player is in: from the activity host's word that it joined one
/// (`Command::Started`) until its game arrives in Orbit (message 205) or it signs off.
fn activities() -> &'static Mutex<BTreeMap<u64, u16>> {
    static A: Mutex<BTreeMap<u64, u16>> = Mutex::new(BTreeMap::new());
    &A
}

/// The current player is in `activity`, or in none: its roster card changes with it (`D1_ROSTER_ACTIVITY`).
pub fn note_activity(activity: Option<u16>) {
    if !crate::env_flag("D1_ROSTER_ACTIVITY", false) {
        return;
    }
    let account = current().unwrap_or_else(primary).account;
    let changed = activities().lock().is_ok_and(|mut l| match activity {
        Some(a) => l.insert(account, a) != Some(a),
        None => l.remove(&account).is_some(),
    });
    if changed {
        card_changed(2);
    }
}

/// The current player's activity, as the host last said (`D1_ROSTER_ACTIVITY`).
pub fn activity_now() -> Option<u16> {
    let account = current().unwrap_or_else(primary).account;
    activities().lock().ok()?.get(&account).copied()
}

/// Of a player who is on only: an offline friend's card is the viewer's own.
pub fn activity_of(account: u64) -> Option<u16> {
    of_account(account)?;
    activities().lock().ok()?.get(&account).copied()
}

/// Whether this connection's game is due another player's card.
pub fn card_due() -> bool {
    CONNECTION.try_with(|c| *c).is_ok_and(|conn| {
        followed().lock().is_ok_and(|f| f.iter().any(|((v, ..), (_, due))| *v == conn && *due))
    })
}

/// The next card this connection's game is due: its family, the account and the update's version.
pub fn take_due_card() -> Option<(u8, u64, u32)> {
    let conn = CONNECTION.try_with(|c| *c).ok()?;
    let mut f = followed().lock().ok()?;
    let ((_, family, account), (version, due)) = f.iter_mut().find(|((v, ..), (_, due))| *v == conn && *due)?;
    *due = false;
    *version += 1;
    Some((*family, *account, *version))
}

/// The identity `conn` signed on as, if it did.
pub fn of_connection(conn: u64) -> Option<Identity> {
    registry().lock().ok()?.get(&conn).copied()
}

/// The signed-on player whose account this is.
pub fn of_account(account: u64) -> Option<Identity> {
    registry().lock().ok()?.values().find(|i| i.account == account).copied()
}

/// The connections of the player with this identity (several when a client opens more than one).
#[cfg(test)]
pub fn connections_of(identity: &Identity) -> Vec<u64> {
    let Ok(r) = registry().lock() else { return Vec::new() };
    let mut v: Vec<u64> = r.iter().filter(|(_, i)| *i == identity).map(|(c, _)| *c).collect();
    v.sort_unstable();
    v
}

/// The player this work is for: the thread's ([`run_as`]), else the connection task's, else
/// `None` (the knobs' player; also always `None` with `D1_MP` off, since nothing registers).
pub fn current() -> Option<Identity> {
    PLAYER.with(Cell::get).or_else(|| CONNECTION.try_with(|c| *c).ok().and_then(of_connection))
}

/// Whether the work is for a player other than the knobs' one.
pub fn current_is_other() -> bool {
    current().is_some_and(|i| i != primary())
}

/// The SOID `var` names for the current player, when the current player has its own: the
/// identity knobs only (`crate::env_soid` asks this first).
pub fn soid_for(var: &str) -> Option<u64> {
    let id = current()?;
    match var {
        "D1_ACCOUNT_SOID" => Some(id.account),
        "D1_CHARACTER_SOID" | "D1_CREATED_CHARACTER_SOID" => Some(id.character),
        "D1_PROFILE_SOID" => Some(id.profile),
        _ => None,
    }
}

/// Run `f` as `who` on this thread (`None`: as the knobs' player), then restore the thread's.
pub fn run_as<T>(who: Option<Identity>, f: impl FnOnce() -> T) -> T {
    let before = PLAYER.with(|p| p.replace(who));
    struct Restore(Option<Identity>);
    impl Drop for Restore {
        fn drop(&mut self) {
            PLAYER.with(|p| p.set(self.0));
        }
    }
    let _restore = Restore(before);
    f()
}

/// `conn` sent `queuez_register`.
pub fn note_register(conn: u64) {
    if let Ok(mut r) = registered().lock() {
        r.retain(|c| *c != conn);
        r.push(conn);
    }
}

/// With `D1_MP=1`, whether `conn` is its player's primary BAP connection: the last of that
/// player's connections to send `queuez_register` (each client has its own, as the single-player
/// primary is). `global` is the single-player primary, used when no player has registered.
pub fn is_primary(conn: u64, global: u64) -> bool {
    let Some(me) = of_connection(conn) else { return conn == global };
    let Ok(r) = registered().lock() else { return conn == global };
    match r.iter().rev().find(|c| of_connection(**c) == Some(me)) {
        Some(c) => *c == conn,
        None => conn == global,
    }
}

/// The full identity of a signed-on account: the store's (`identities.json`, by online id) when it
/// is on, else the allocation scheme: the knobs' for the responder's own account, and
/// [`Identity::allocated`]`(n)` for `0xD101_0000_nnnn_n001`. An account bound by hand
/// (`D1_MP_ACCOUNTS`) outside both gets `+0x100` / `+0x200` (a labelled stand-in).
pub fn identity_for(online_id: &str, account: u64) -> Identity {
    // The responder's own account is its own player (filed under D1_STORE_PLAYER, "local"),
    // whatever online id signed on as it: run fg2g filed a second, allocated "D1Guardian" record
    // here for the online id bound to the knobs' account, which no connection or grant then used.
    if account == primary().account {
        return primary();
    }
    if let Some(cfg) = crate::player_store::Config::from_env() {
        match crate::player_store::identity_for(&cfg.dir, online_id, primary()) {
            Ok(i) if i.account == account => return i,
            Ok(i) => tracing::warn!("⚠ MP: '{online_id}' is {:#x} in identities.json but signed on as {account:#x}; using the scheme", i.account),
            Err(e) => tracing::warn!("⚠ MP: identities.json for '{online_id}': {e:#}; using the scheme"),
        }
    }
    derived(account)
}

/// [`identity_for`] without the store.
pub fn derived(account: u64) -> Identity {
    let p = primary();
    if account == p.account {
        return p;
    }
    if account >> 48 == 0xD101 && account & 0xFFF == 0x001 {
        let n = ((account >> 12) & 0xF_FFFF_FFFF) as u32;
        let a = Identity::allocated(n);
        if a.account == account {
            return a;
        }
    }
    Identity { account, character: account.wrapping_add(0x100), profile: account.wrapping_add(0x200) }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn identities_follow_the_store_scheme() {
        let a = Identity::allocated(3);
        assert_eq!(derived(a.account), a);
        assert_eq!((a.account, a.character, a.profile), (0xD101_0000_0000_3001, 0xD101_0000_0000_3101, 0xD101_0000_0000_3201));
        assert_eq!(derived(primary().account), primary(), "the responder's own player keeps the knobs");
        // Run fg2g: the online id bound to the knobs' account is the responder's own player, and
        // no store record is consulted or filed for it.
        assert_eq!(identity_for("D1Guardian", primary().account), primary());
        let odd = derived(0x1234_0000);
        assert_eq!((odd.character, odd.profile), (0x1234_0100, 0x1234_0200));
    }

    #[test]
    fn a_connections_task_and_a_thread_carry_its_player() {
        let a = Identity::allocated(41);
        let b = Identity::allocated(42);
        register(9001, a);
        register(9002, b);
        assert_eq!(current(), None, "no connection, no thread player");
        let rt = tokio::runtime::Builder::new_current_thread().build().unwrap();
        let seen = rt.block_on(CONNECTION.scope(9001, async { (current(), soid_for("D1_CHARACTER_SOID")) }));
        assert_eq!(seen, (Some(a), Some(a.character)));
        assert_eq!(run_as(Some(b), || soid_for("D1_PROFILE_SOID")), Some(b.profile));
        assert_eq!(soid_for("D1_ITEM_SOID_BASE"), None);
        assert_eq!(current(), None, "run_as restores");
        // Each player's primary is its own last registered connection.
        register(9003, a);
        note_register(9001);
        note_register(9002);
        assert!(is_primary(9001, 0) && is_primary(9002, 0));
        note_register(9003);
        assert!(!is_primary(9001, 0) && is_primary(9003, 0) && is_primary(9002, 0));
        assert_eq!(connections_of(&a), vec![9001, 9003]);
        for c in [9001, 9002, 9003] {
            forget(c);
        }
        assert!(is_primary(7, 7), "an unknown connection: the single-player primary");
    }

    /// Needs the owned eboot (`D1_EBOOT`) for the native codec's schemas.
    #[test]
    fn the_details_page_object_names_the_player_and_the_card() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| std::path::Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let object: Vec<u8> = (1..=16).collect();
        let (payload, _) = crate::vendor::encode("unused: the native codec takes it", crate::DETAILS_ROOT.0, &object, "details-test").unwrap();
        assert_eq!(d1_rsat::decode(0x8080_18DC, &payload).unwrap().object, object);
    }

    /// Needs the owned eboot (`D1_EBOOT`) for the native codec's schemas.
    #[test]
    fn the_card_of_a_player_never_stored_has_no_emblem() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| std::path::Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let mut card = vec![0u8; 0x30];
        assert!(crate::player_store::write_roster_emblem(&mut card, 1512));
        let payload = d1_rsat::encode(0x8080_1810, &card).unwrap().payload;
        let (_, blank) = crate::without_emblem(("f2t1-0000000000000001.bin".into(), payload));
        let back = crate::vendor::decode_object("", "0x80801810", &blank, "neutral").unwrap();
        assert_eq!(back[0x20..0x22], [0xFF, 0xFF]);
    }

    /// #1890: a game that follows a friend who is off gets their card again when they return.
    #[test]
    fn a_friend_who_returns_is_pushed_their_card() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let (viewer, friend) = (Identity::allocated(81), Identity::allocated(82));
        register(8101, viewer);
        register(8102, friend);
        forget(8102);
        let rt = tokio::runtime::Builder::new_current_thread().build().unwrap();
        let seen = || rt.block_on(CONNECTION.scope(8101, async { take_due_card() }));
        rt.block_on(CONNECTION.scope(8101, async { follow_card(2, friend.account) }));
        assert_eq!(seen(), None);
        register(8103, friend);
        assert_eq!(seen(), Some((2, friend.account, 1)));
        register(8104, friend); // another connection of a player who is on
        assert_eq!(seen(), None);
        for c in [8101, 8103, 8104] {
            forget(c);
        }
    }

    /// Two players in a fireteam: a gear change of one is due to the other, once, in version order.
    #[test]
    fn a_changed_card_is_due_to_the_games_that_follow_it() {
        let _env = crate::ENV_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let (a, b) = (Identity::allocated(51), Identity::allocated(52));
        register(9101, a);
        register(9102, b);
        let rt = tokio::runtime::Builder::new_current_thread().build().unwrap();
        let on_b = |f: &dyn Fn() -> Option<(u8, u64, u32)>| rt.block_on(CONNECTION.scope(9102, async { f() }));
        let changed = || run_as(Some(a), || card_changed(0));
        changed();
        on_b(&|| {
            follow_card(0, b.account); // its own card: pushed with its loadout
            follow_card(0, a.account); // the answer carries the card as it is
            assert!(!card_due());
            None
        });
        run_as(Some(b), || card_changed(0));
        assert!(on_b(&|| { assert!(!card_due()); take_due_card() }).is_none());
        changed();
        changed();
        assert_eq!(on_b(&|| { assert!(card_due()); take_due_card() }), Some((0, a.account, 1)));
        assert_eq!(on_b(&take_due_card), None);
        changed();
        assert_eq!(on_b(&take_due_card), Some((0, a.account, 2)));
        changed();
        on_b(&|| { follow_card(0, a.account); None }); // subscribed again: counts from its new answer
        assert_eq!(on_b(&take_due_card), None);
        changed();
        assert_eq!(on_b(&take_due_card), Some((0, a.account, 1)));
        on_b(&|| { unfollow_card(0, a.account); None });
        changed();
        assert_eq!(on_b(&take_due_card), None);
        on_b(&|| { follow_card(0, a.account); None });
        forget(9102);
        changed();
        assert_eq!(on_b(&take_due_card), None, "a closed connection follows nothing");
        register(9102, b);
        on_b(&|| { follow_card(0, a.account); follow_card(2, a.account); None });
        run_as(Some(a), || note_activity(Some(166)));
        assert_eq!(on_b(&take_due_card), None, "off");
        std::env::set_var("D1_ROSTER_ACTIVITY", "1");
        run_as(Some(a), || note_activity(Some(166)));
        run_as(Some(a), || note_activity(Some(166)));
        assert_eq!((activity_of(a.account), activity_of(b.account)), (Some(166), None));
        assert_eq!(on_b(&take_due_card), Some((2, a.account, 1)), "only the roster card, once per change");
        assert_eq!(on_b(&take_due_card), None);
        run_as(Some(a), || note_activity(None));
        assert_eq!(on_b(&take_due_card), Some((2, a.account, 2)));
        // Signing off drops the activity, once, when the player's last connection closes.
        register(9103, a);
        run_as(Some(a), || note_activity(Some(166)));
        assert_eq!(on_b(&take_due_card), Some((2, a.account, 3)));
        forget(9103);
        assert_eq!(on_b(&take_due_card), None, "still connected");
        forget(9101);
        assert_eq!(on_b(&take_due_card), Some((2, a.account, 4)));
        assert_eq!((signed_off(a.account), activity_of(a.account)), (Some(a), None));
        std::env::remove_var("D1_ROSTER_ACTIVITY");
        forget(9102);
    }
}
