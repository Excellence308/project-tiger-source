// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! MP(H): the responder's side of the multiplayer services (`d1-mp`), behind **`D1_MP=1`**.
//!
//! Off (the default), nothing here runs and every answer is the single-player one it was. On, one
//! [`d1_mp::Services`] is shared by every connection:
//!
//! * **BAP 23** (account-id translation): each platform id gets its own account SOID, not
//!   `D1_ACCOUNT_SOID` for everyone. The first id a connection asks about is taken as its own
//!   and signs it on `[I]`: a client translates itself before anyone else, and no other sign-on
//!   message names the online id on this connection.
//! * **BAP 42/43** (matchmaking): searches, advertisements and deletes go to the shared directory,
//!   so one client finds another's session; kind 4 answers from `D1_MM_CONFIG_FILE` if set.
//! * **The PSN Session WebAPI**: each `POST /v1/sessions` gets its own id and record, and the
//!   members, `sessionData`, invitation and presence routes are served from the store.
//! * A closed BAP connection signs its player off ([`ConnGuard`]).
//!
//! Every hook in `main.rs` is one line marked `MP(H)`.

use std::collections::HashSet;
use std::sync::{Mutex, OnceLock};
use std::time::Instant;

use axum::{
    body::Bytes,
    extract::Path as AxPath,
    http::{HeaderMap, StatusCode},
    response::{IntoResponse, Response},
    routing::{get, post, put},
    Json, Router,
};
use d1_mp::identity::{ConnectionId, OnlineId};
use d1_mp::platform_session::PlatformSessions;
use d1_mp::Services;
use tracing::{info, warn};

static SERVICES: OnceLock<Option<Mutex<Services>>> = OnceLock::new();

tokio::task_local! {
    /// The player whose own connection (the relay's word, chat.rs) the request being served came over.
    pub(crate) static SEAT: String;
}

/// Which session memberships the chat may use: those made over the very player's own connection. The web API itself
/// takes the name from the request, so anyone can put anyone anywhere.
#[derive(Default)]
struct Proofs {
    /// (session, player).
    members: HashSet<(String, String)>,
    /// (session, player) a proven member invited.
    invited: HashSet<(String, String)>,
    /// Sessions a proven member declared `public`. Any other privacy, or none, is private: the stored request is
    /// anyone's to change, so the chat does not read it.
    public: HashSet<String>,
}

static PROOFS: Mutex<Option<Proofs>> = Mutex::new(None);

fn proofs<R>(f: impl FnOnce(&mut Proofs) -> R) -> R {
    f(PROOFS.lock().unwrap_or_else(|e| e.into_inner()).get_or_insert_with(Proofs::default))
}

impl Proofs {
    fn pair(session: &str, npid: &str) -> (String, String) {
        (session.to_owned(), npid.to_owned())
    }

    fn member(&mut self, session: &str, who: &str, seat: Option<&str>) {
        if seat == Some(who) {
            self.members.insert(Self::pair(session, who));
        }
    }

    fn created(&mut self, sessions: &PlatformSessions, session: &str, who: &str, seat: Option<&str>) {
        self.member(session, who, seat);
        if let Ok(request) = sessions.describe(session) {
            self.updated(session, &request, seat);
        }
    }

    /// A `sessionPrivacy` named over a proven member's own connection.
    fn updated(&mut self, session: &str, request: &serde_json::Value, seat: Option<&str>) {
        if !seat.is_some_and(|who| self.members.contains(&Self::pair(session, who))) {
            return;
        }
        match request.get("sessionPrivacy") {
            Some(v) if v == "public" => self.public.insert(session.to_owned()),
            Some(_) => self.public.remove(session),
            None => false,
        };
    }

    /// A private session takes only a player a proven member invited.
    fn joined(&mut self, session: &str, who: &str, seat: Option<&str>) {
        if self.public.contains(session) || self.invited.contains(&Self::pair(session, who)) {
            self.member(session, who, seat);
        }
    }

    fn invite(&mut self, session: &str, from: &str, to: &str, seat: Option<&str>) {
        if seat == Some(from) && self.members.contains(&Self::pair(session, from)) {
            self.invited.insert(Self::pair(session, to));
        }
    }

    fn left(&mut self, session: &str, who: &str) {
        self.members.remove(&Self::pair(session, who));
        // Back in only with a new invitation.
        self.invited.remove(&Self::pair(session, who));
    }

    /// `npid`'s fireteam as far as it is proven: the session and the proven members of it.
    fn party(&self, sessions: &PlatformSessions, npid: &str) -> Option<crate::chat::Party> {
        let proven = |id: &str, m: &str| self.members.contains(&Self::pair(id, m));
        sessions.party_where(npid, |id| proven(id, npid)).map(|(session, record)| crate::chat::Party {
            id: session.id.clone(),
            members: session.members.iter().filter(|m| proven(&session.id, m)).cloned().collect(),
            open: self.public.contains(&session.id),
            record,
        })
    }
}

fn seat() -> Option<String> {
    SEAT.try_with(String::clone).ok()
}
static EPOCH: OnceLock<Instant> = OnceLock::new();

fn now_ms() -> u64 {
    EPOCH.get_or_init(Instant::now).elapsed().as_millis() as u64
}

/// Read `D1_MP` once and build the services. `npid`/`account` bind the responder's own account.
pub fn init(npid: &str, account: u64) {
    SERVICES.get_or_init(|| {
        if std::env::var("D1_MP").map(|v| v.trim() == "1").unwrap_or(false) {
            match Services::from_env(Some((npid, account))) {
                Ok(mut s) => {
                    // One identity scheme: with the player store on, an online id's account is the
                    // one `identities.json` files it under. The responder's own npid is the store's
                    // player (`D1_STORE_PLAYER`, "local"), filed first so it keeps the knobs.
                    if let Some(cfg) = crate::player_store::Config::from_env() {
                        let first = crate::player_store::Identity::from_env();
                        if let Err(e) = crate::player_store::identity_for(&cfg.dir, &cfg.player, first) {
                            warn!("⚠ MP: player store identity for '{}': {e:#}", cfg.player);
                        }
                        if let Err(e) = crate::player_store::claim_names(&cfg.dir) {
                            warn!("⚠ MP: the names' owners were not filed: {e:#}");
                        }
                        let dir = cfg.dir.clone();
                        s.identity.set_owned(d1_mp::identity::Resolver(std::sync::Arc::new(move |id: &OnlineId| {
                            d1_status::names::owner(&dir, id.as_str())?;
                            match crate::player_store::identity_for(&dir, id.as_str(), first) {
                                Ok(i) => Some(d1_mp::identity::AccountSoid(i.account)),
                                Err(e) => {
                                    warn!("⚠ MP: player store identity for '{id}': {e:#}");
                                    None
                                }
                            }
                        })));
                        s.identity.set_resolver(d1_mp::identity::Resolver(std::sync::Arc::new(move |id: &OnlineId| {
                            match crate::player_store::identity_for(&cfg.dir, id.as_str(), first) {
                                Ok(i) => Some(d1_mp::identity::AccountSoid(i.account)),
                                Err(e) => {
                                    warn!("⚠ MP: player store identity for '{id}': {e:#}; allocating in memory");
                                    None
                                }
                            }
                        })));
                        warn!("⭐ MP: accounts resolve through the player store's identities.json");
                    }
                    // Stream O2: the activity framework's playlists (the host's data: this
                    // process reads the table generated from it beside the definitions).
                    match playlists_path().map(|p| (std::fs::read_to_string(&p), p)) {
                        Some((Ok(text), p)) => match d1_mp::matchmaking::parse_playlists(&text) {
                            Ok(list) => {
                                let n = list.len();
                                if std::env::var("D1_PVP_BOT_FILL").as_deref() == Ok("1") {
                                    s.directory.start_alone = list.iter()
                                        .filter(|p| matches!(p.kind, d1_mp::matchmaking::PlaylistKind::Versus { .. })).map(|p| p.hash).collect();
                                }
                                for pl in list {
                                    s.matchmaker.add_playlist(pl);
                                }
                                warn!("⭐ MP: {n} matchmaking playlists from {}", p.display());
                            }
                            Err(e) => warn!("⚠ MP: {}: {e}; no playlists", p.display()),
                        },
                        Some((Err(e), p)) => warn!("⚠ MP: {}: {e}; no playlists", p.display()),
                        None => {}
                    }
                    warn!("⭐ D1_MP=1: multiplayer services on (identities, fireteams, matchmaking directory, platform sessions); \
                           '{npid}' is account {account:#018x}");
                    Some(Mutex::new(s))
                }
                Err(e) => {
                    warn!("⛔ D1_MP=1 but the services did not configure ({e}); serving single-player");
                    None
                }
            }
        } else {
            None
        }
    });
}

/// Stream O2: where the matchmaker's playlists come from: `matchmaking-playlists.tsv` in the
/// activity framework's folder (`D1_AH_ACTIVITY_FRAMEWORK`, a folder, or `1` for this checkout's
/// `ps4/fixtures/56578/activities`). None when the framework is off.
pub fn playlists_path() -> Option<std::path::PathBuf> {
    playlists_path_for(std::env::var("D1_AH_ACTIVITY_FRAMEWORK").ok().as_deref())
}

fn playlists_path_for(knob: Option<&str>) -> Option<std::path::PathBuf> {
    let v = knob.map(str::trim).filter(|v| !v.is_empty() && *v != "0")?;
    let dir = if v == "1" {
        std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../fixtures/56578/activities")
    } else {
        std::path::PathBuf::from(v)
    };
    Some(dir.join("matchmaking-playlists.tsv"))
}

pub fn enabled() -> bool {
    SERVICES.get().is_some_and(Option::is_some)
}

pub(crate) fn with<R>(f: impl FnOnce(&mut Services) -> R) -> Option<R> {
    let m = SERVICES.get()?.as_ref()?;
    let mut s = m.lock().unwrap_or_else(|e| e.into_inner());
    Some(f(&mut s))
}

/// Signs the connection's player off when the BAP connection task ends, however it ends.
pub struct ConnGuard(pub u64);

impl Drop for ConnGuard {
    fn drop(&mut self) {
        let conn = ConnectionId(self.0);
        crate::players::forget(self.0); // stream O3
        with(|s| {
            if let Some(who) = s.identity.session(conn).map(|w| w.online_id.clone()) {
                s.sign_off(conn, now_ms());
                s.sessions.clear_game_status(who.as_str());
                tell_friends(&s.sessions, who.as_str(), true);
                warn!("⭐ MP: BAP connection #{} closed: '{who}' signed off", self.0);
            }
        });
    }
}

/// Whether `account` is one this server has given a player (a family may be rooted at other ids).
pub fn is_account(account: u64) -> bool {
    with(|s| s.identity.online_id_of(d1_mp::identity::AccountSoid(account)).is_some()).unwrap_or(false)
}

/// The online id of a player this server knows.
pub fn name_of(account: u64) -> Option<String> {
    with(|s| s.identity.online_id_of(d1_mp::identity::AccountSoid(account)).map(|n| n.as_str().to_owned())).flatten()
}

/// The signed-on player with this online id. Never makes an account.
pub fn player(name: &str) -> Option<crate::player_store::Identity> {
    let account = with(|s| s.identity.signed_on().find(|w| w.online_id.as_str() == name).map(|w| w.account.0))??;
    crate::players::of_account(account)
}

/// The online id a world server request 503 (the account sign-in) carries: `000a`, the sequence, `01f7`,
/// then the client's own id, NUL-padded to 36 bytes.
fn sign_in_id(plain: &[u8]) -> Option<OnlineId> {
    if plain.get(..2)? != [0x00, 0x0A] || plain.get(6..8)? != [0x01, 0xF7] {
        return None;
    }
    OnlineId::from_padded(plain.get(8..44)?)
}

/// Sign the connection on as the player its 503 names. BAP 23 can't say who a connection is: a client with
/// friends translates them too, and may do that before itself.
pub fn note_request(conn: u64, plain: &[u8]) {
    let Some(me) = sign_in_id(plain) else { return };
    with(|s| {
        let c = ConnectionId(conn);
        if s.identity.session(c).is_some() {
            return;
        }
        // One tester's own server: whatever name their game reports (the launcher's default when it has none),
        // the save is theirs, not a new empty one filed under that name.
        if crate::env_flag("D1_MP_ONE_PLAYER", false) {
            s.identity.alias(me.clone(), d1_mp::identity::AccountSoid(crate::players::primary().account));
        }
        match s.sign_on(c, &me, now_ms()) {
            Ok((account, fireteam)) => {
                // Stream O3: the connection's whole identity (account, character, profile), so everything
                // it is served is its own (players.rs).
                let id = crate::players::identity_for(me.as_str(), account.0);
                crate::players::register(conn, id);
                tracing::Span::current().record("p", tracing::field::display(&me)); // the connection span's player tag
                warn!("⭐ MP: connection #{conn} is '{me}', {account}, in {fireteam}: character {:#018x}, profile {:#018x}",
                      id.character, id.profile);
            }
            Err(e) => warn!("⚠ MP: connection #{conn} could not sign on as '{me}': {e}"),
        }
    });
}

/// BAP 23: `None` when MP is off (the caller keeps its single-account answer).
pub fn translate(ids: &[[u8; 36]]) -> Option<Vec<([u8; 36], u64)>> {
    with(|s| {
        // A friend named by the start of the `npId` is that friend, not a new account. The reply keeps the
        // name that was asked for.
        let out: Vec<_> = ids
            .iter()
            .filter_map(|p| {
                let name = OnlineId::from_padded(p).and_then(|i| s.sessions.resolve(i.as_str()).map(d1_bap::platform_identifier));
                s.translate_accounts(&[name.unwrap_or(*p)]).first().map(|(_, soid)| (*p, *soid))
            })
            .collect();
        for (p, soid) in &out {
            info!("      MP: '{}' -> account {soid:#018x}", OnlineId::from_padded(p).map(|i| i.to_string()).unwrap_or_default());
        }
        out
    })
}

/// BAP 42: the 43 body, or `None` when MP is off or the request did not decode (the caller then
/// answers as before).
pub fn matchmaking_reply(conn: u64, body: &[u8]) -> Option<Vec<u8>> {
    // Stream O2/O3: a public-bubble search (slot 1) places the fireteam in the activity host's
    // public instances (its destination's, emptiest first), holds its slots there, and is answered
    // with that instance's advertisement, or none when a new one starts (public_feed.rs).
    let mut place = |w: &d1_mp::matchmaking::Want, searcher: Option<d1_mp::identity::AccountSoid>| {
        if w.slot != d1_bap::matchmaking_sessions::SLOT_BUBBLE {
            return None;
        }
        crate::public_feed::on_bubble_search_by(w.set_id, w.needed as usize, searcher.map(|a| a.0))
            .map(|accounts| accounts.into_iter().map(d1_mp::identity::AccountSoid).collect())
    };
    let entered = |me: d1_mp::identity::AccountSoid, other: d1_mp::identity::AccountSoid, ms| crate::public_feed::entered(me.0, other.0, ms);
    with(|s| match s.matchmaking_placed(ConnectionId(conn), body, now_ms(), &mut place, &entered) {
        Ok(r) => {
            warn!("      ⭐ MP matchmaking (connection #{conn}): {:?}", r.action);
            Some(r.body)
        }
        Err(e) => {
            warn!("      ⚠ MP matchmaking (connection #{conn}): {e}; answering as before");
            None
        }
    })
    .flatten()
}

/// Who a WebAPI request is from: the bearer token shadNet issued. With `--identity-mode per-client` it
/// ends in `@<online id>`; otherwise every player has the same one and it names nobody.
fn requester(headers: &HeaderMap) -> String {
    headers
        .get("authorization")
        .and_then(|v| v.to_str().ok())
        .map(|v| v.trim_start_matches("Bearer ").trim())
        .map(|v| v.rsplit_once('@').map_or(v, |(_, npid)| npid).to_owned())
        .unwrap_or_else(|| "?".into())
}

fn content_type(headers: &HeaderMap) -> Option<String> {
    headers.get("content-type").and_then(|v| v.to_str().ok()).map(str::to_owned)
}

fn not_found(what: String) -> Response {
    warn!("<-- 404 MP: {what}");
    (StatusCode::NOT_FOUND, Json(serde_json::json!({"error": {"code": 0x8092_0001u32, "message": what}}))).into_response()
}

/// `POST /v1/sessions`: `None` when MP is off.
pub fn create_session(headers: &HeaderMap, body: &Bytes) -> Option<Response> {
    with(|s| match s.sessions.create(&requester(headers), content_type(headers).as_deref(), body) {
        Ok((id, reply)) => {
            proofs(|p| p.created(&s.sessions, &id, &requester(headers), seat().as_deref()));
            warn!("<-- 201 ** MP PSN SESSION CREATED ** {id} ({}B body)", body.len());
            (StatusCode::CREATED, Json(reply)).into_response()
        }
        Err(e) => {
            warn!("<-- 400 MP: POST /v1/sessions: {e}");
            (StatusCode::BAD_REQUEST, Json(serde_json::json!({"error": {"code": 0x8092_0002u32, "message": e.to_string()}}))).into_response()
        }
    })
}

/// `PUT /v1/sessions/{id}`.
pub fn update_session(id: &str, body: &Bytes) -> Option<Response> {
    with(|s| {
        let patch = serde_json::from_slice::<serde_json::Value>(body);
        if patch.as_ref().is_ok_and(|v| !v.is_object()) {
            warn!("<-- 400 MP: PUT /v1/sessions/{id}: not an object");
            return StatusCode::BAD_REQUEST.into_response();
        }
        if let Ok(patch) = patch {
            proofs(|p| p.updated(id, &patch, seat().as_deref()));
        }
        (StatusCode::OK, Json(s.sessions.update(id, body))).into_response()
    })
}

/// `GET /v1/users/{npid}/friendList`: `None` when MP is off.
pub fn friend_list(npid: &str, query: &str) -> Option<Response> {
    with(|s| {
        let list = s.sessions.friend_list(npid, query);
        info!("<-- 200 MP friendList: {} of {}", list["size"], list["totalResults"]);
        (StatusCode::OK, Json(list)).into_response()
    })
}

/// `PUT /v1/users/{npid}/presence/gameData`.
pub fn put_game_data(npid: &str, body: &Bytes) -> Option<Response> {
    with(|s| {
        let was_online = s.sessions.game_data(npid).is_some();
        s.sessions.put_game_data(npid, body);
        tell_friends(&s.sessions, npid, !was_online);
        StatusCode::NO_CONTENT.into_response()
    })
}

/// `DELETE /v1/users/{npid}/presence/gameStatus`.
pub fn delete_game_status(npid: &str) -> Option<Response> {
    with(|s| {
        s.sessions.clear_game_status(npid);
        tell_friends(&s.sessions, npid, true);
        StatusCode::NO_CONTENT.into_response()
    })
}

pub async fn get_session(AxPath(id): AxPath<String>) -> Response {
    with(|s| match s.sessions.describe(&id) {
        Ok(v) => (StatusCode::OK, Json(v)).into_response(),
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

async fn session_data(AxPath(id): AxPath<String>) -> Response {
    with(|s| match s.sessions.session_data(&id) {
        Ok(d) => {
            info!("<-- 200 MP sessionData {id} ({}B)", d.len());
            (StatusCode::OK, [("content-type", "application/octet-stream")], d.to_vec()).into_response()
        }
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

async fn get_changeable(AxPath(id): AxPath<String>) -> Response {
    with(|s| match s.sessions.changeable_data(&id) {
        Ok(d) => (StatusCode::OK, [("content-type", "application/octet-stream")], d.to_vec()).into_response(),
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

async fn put_changeable(AxPath(id): AxPath<String>, body: Bytes) -> Response {
    with(|s| match s.sessions.put_changeable_data(&id, &body) {
        Ok(()) => StatusCode::NO_CONTENT.into_response(),
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

async fn join_session(AxPath(id): AxPath<String>, headers: HeaderMap, body: Bytes) -> Response {
    // The joiner's online id if the body names one, else its token.
    let who = serde_json::from_slice::<serde_json::Value>(&body)
        .ok()
        .and_then(|v| v.get("onlineId").and_then(|o| o.as_str()).map(str::to_owned))
        .unwrap_or_else(|| requester(&headers));
    with(|s| match s.sessions.join(&id, &who) {
        Ok(()) => {
            proofs(|p| p.joined(&id, &who, seat().as_deref()));
            warn!("<-- 200 MP: {who} joined session {id}");
            (StatusCode::OK, Json(serde_json::json!({"sessionId": id}))).into_response()
        }
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

/// `DELETE /v1/sessions/{id}`: a game ends its own session before it joins another player's. Taken as its player
/// leaving, so nobody ends a session under the others in it.
async fn delete_session(AxPath(id): AxPath<String>) -> Response {
    let who = seat().or_else(|| with(|s| s.sessions.session(&id).map(|x| x.owner.clone()))?);
    match who {
        Some(who) => leave_session(AxPath((id, who))).await,
        None => not_found(format!("no session {id}")),
    }
}

async fn leave_session(AxPath((id, npid)): AxPath<(String, String)>) -> Response {
    with(|s| match s.sessions.leave(&id, &npid) {
        Ok(ended) => {
            proofs(|p| p.left(&id, &npid));
            crate::bot_friends::removed(&npid);
            warn!("<-- 204 MP: {npid} left session {id}{}", if ended { " (ended)" } else { "" });
            StatusCode::NO_CONTENT.into_response()
        }
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

/// The party objects' instance types and tags (56578): root `{account, party}`, body `{party, length, record, silo}`.
const PARTY_ROOT: (u32, &str) = (0x3AE1_4227, "0x8080192C");
const PARTY_BODY: (u32, &str) = (0xA795_2170, "0x80801899");

/// The party family (7) of `account`: which party it is in and that party's session record. A player who accepts an
/// invitation subscribes to the inviter's, and joins with what it says (`0x57AA70`); unanswered, the join ends in
/// "You could not join the target Fireteam". A player in no party gets a root that names none.
/// `None` when MP is off or the account is unknown.
pub fn party_family(account: u64) -> Option<Vec<(u32, u64, Vec<u8>)>> {
    let (party, record) = with(|s| {
        let npid = s.identity.online_id_of(d1_mp::identity::AccountSoid(account))?.as_str().to_owned();
        Some(s.sessions.party_of(&npid).map_or((0, Vec::new()), |(p, r)| (party_soid(p), r)))
    })??;
    let encode = |(instance, tag): (u32, &str), soid: u64, object: &[u8]| {
        crate::vendor::encode(&crate::vendor::oracle_path(), tag, object, &crate::vendor::unique_name("party"))
            .map(|(payload, _)| (instance, soid, payload))
            .map_err(|e| warn!("      ⚠ MP: party object {tag} of {account:#018x}: {e}"))
            .ok()
    };
    let mut objects = vec![encode(PARTY_ROOT, account, &[account.to_le_bytes(), party.to_le_bytes()].concat())?];
    if party != 0 {
        objects.push(encode(PARTY_BODY, party, &party_body(party, &record))?);
    }
    Some(objects)
}

/// The roster card's tag, and where it holds the fireteam's open slots (`0x956065`; `+0x25` is the same for a fireteam
/// the reader already has a session with, `0x9560F2`) and its group (`0xA3F123`: an equal one is "in my fireteam").
const CARD_TAG: &str = "0x80801810";
const CARD_OPEN_SLOTS: std::ops::Range<usize> = 0x24..0x26;
const CARD_GROUP: std::ops::Range<usize> = 0x28..0x2C;
/// Two activity indices (the readers skip `0xFFFF`, else look each up in a content table): the join dialog reads both,
/// the Player Details page the second (`D1_ROSTER_ACTIVITY`, #1443).
const CARD_ACTIVITY: [std::ops::Range<usize>; 2] = [0x08..0x0A, 0x0A..0x0C];

/// `account`'s roster card with its fireteam's state: the slots still open, and a group only its members share; and the
/// activity it is in ([`crate::players::activity_of`]).
/// The stored card has neither, so to every reader the fireteam is full and its own. A player whose game is closed
/// ([`crate::players::is_off`]) has a fireteam of their own with no slot open, in no activity. Unchanged when MP is off.
pub fn with_fireteam_state(account: u64, card: Vec<u8>) -> Vec<u8> {
    let friend = crate::bot_friends::doing(account);
    let activity = friend.map_or_else(|| crate::players::activity_of(account), |f| f.activity);
    let off = friend.map_or_else(|| crate::players::is_off(account), |f| !f.online);
    let Some(Some((size, owner, cap))) = with(|s| {
        if off {
            return Some((0, account, 0));
        }
        let npid = s.identity.online_id_of(d1_mp::identity::AccountSoid(account))?.clone();
        let cap = s.fireteams.rules().max_cap;
        // Nobody can join a friend nobody plays: their fireteam is full.
        if friend.is_some_and(|f| !f.together) {
            return Some((cap, account, cap));
        }
        let Some((party, _)) = s.sessions.party_of(npid.as_str()) else { return Some((1, account, cap)) };
        let (size, owner) = (party.members.len(), party.owner.clone());
        let owner = d1_mp::identity::OnlineId::new(&owner).map_or(account, |o| s.identity.account_for(&o).0);
        Some((size, owner, cap))
    }) else { return card };
    let patched = crate::vendor::decode_object(&crate::vendor::oracle_path(), CARD_TAG, &card, "fireteam-card").and_then(|mut o| {
        set_fireteam_state(&mut o, cap.saturating_sub(size) as u8, owner as u32, activity);
        if off {
            clear_activity(&mut o);
        }
        if let Some(index) = activity {
            info!("      MP: the roster card of {account:#018x} names activity {index}");
        }
        crate::vendor::encode(&crate::vendor::oracle_path(), CARD_TAG, &o, &crate::vendor::unique_name("fireteam-card"))
    });
    match patched {
        Ok((payload, _)) => payload,
        Err(e) => {
            warn!("      ⚠ MP: the roster card of {account:#018x} goes out without its fireteam's state: {e}");
            card
        }
    }
}

fn set_fireteam_state(card: &mut [u8], open: u8, group: u32, activity: Option<u16>) {
    card[CARD_OPEN_SLOTS].fill(open);
    card[CARD_GROUP].copy_from_slice(&group.to_le_bytes());
    if let Some(index) = activity {
        CARD_ACTIVITY.into_iter().for_each(|at| card[at].copy_from_slice(&index.to_le_bytes()));
    }
}

/// No activity: both indices are the `0xFFFF` the readers skip.
fn clear_activity(card: &mut [u8]) {
    CARD_ACTIVITY.into_iter().for_each(|at| card[at].fill(0xFF));
}

/// A party's id, from its session's number (`platform_session::session_id`): the same for every member.
fn party_soid(s: &d1_mp::platform_session::Session) -> u64 {
    let n = s.id.rsplit('-').next().and_then(|n| u64::from_str_radix(n, 16).ok()).unwrap_or(0);
    0xD107_0000_0000_0000 | n
}

/// What the release executable adds to the silo id sign-on gave it ("Silo ID combined with executable type", `0x2AAAC7`, `0xAEBA00`).
const RELEASE_EXECUTABLE: u64 = 0x5000;

/// The joiner compares the silo with its own (`0x956303`): another one is "a different version of Destiny".
fn party_body(party: u64, record: &[u8]) -> Vec<u8> {
    let mut o = vec![0u8; 0x98];
    o[..8].copy_from_slice(&party.to_le_bytes());
    o[8..12].copy_from_slice(&(record.len() as u32).to_le_bytes());
    o[12..12 + record.len()].copy_from_slice(record);
    o[0x90..].copy_from_slice(&(crate::signon_silo() | RELEASE_EXECUTABLE).to_le_bytes());
    o
}

/// How long an invitation stays valid, from the push to its `validUntil`. Ours.
const INVITATION_TTL: std::time::Duration = std::time::Duration::from_secs(3600);

/// Tell the invitee's console: PSN's `sessionInvitation` push event, through shadNet (`D1_SHADNET_PUSH`, its
/// `--push-bind`), the only connection the server can reach a console on. The emulator shows the
/// invitation from the extended data alone; `data` is an empty object, as what PSN put there is not known.
pub(crate) fn push_invitation(session: &str, invitation: &str, from: &str, to: &str) {
    if crate::bot_friends::invited(session, invitation, from, to) {
        return;
    }
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap_or_default();
    let until = (now + INVITATION_TTL).as_millis().to_string(); // ms since the epoch
    push("sessionInvitation", "np:service:invitation", from, to,
        &[("sessionId", session), ("invitationId", invitation), ("validUntil", &until)]);
}

/// Tell the other players' consoles that `npid`'s presence changed, with the events the game listens for:
/// without them its roster keeps what it read when it loaded, and a friend who signs in later stays offline.
pub(crate) fn tell_friends(sessions: &d1_mp::platform_session::PlatformSessions, npid: &str, online_changed: bool) {
    for to in sessions.friends_of(npid) {
        if online_changed {
            push("", "np:service:friendlist:friend", npid, to, &[]);
            push("", "np:service:presence:onlineStatus", npid, to, &[]);
        }
        push("inGamePresence", "np:service:presence:gameData", npid, to, &[]);
    }
}

fn push(service: &str, event: &str, from: &str, to: &str, extended: &[(&str, &str)]) {
    match send_frame(to, &shadnet_wire::encode_web_api_push(service, event, "{}", from, to, extended)) {
        Ok(()) => info!("      MP: told {to} {event} of {from}"),
        Err(e) => warn!("      ⚠ MP: could not tell {to} {event} of {from}: {e}"),
    }
}

/// One notification frame to one player, through shadnet-server's `--push-bind` (`D1_SHADNET_PUSH`).
fn send_frame(to: &str, frame: &[u8]) -> std::io::Result<()> {
    let addr = std::env::var("D1_SHADNET_PUSH").ok().filter(|a| !a.trim().is_empty());
    let addr = addr.ok_or_else(|| std::io::Error::other("D1_SHADNET_PUSH is unset"))?;
    let datagram = [&(to.len() as u32).to_le_bytes()[..], to.as_bytes(), frame].concat();
    std::net::UdpSocket::bind("127.0.0.1:0")?.send_to(&datagram, addr.trim()).map(|_| ())
}

/// A chat message to `to`'s client (chat.rs). Nothing of it is logged.
pub(crate) fn push_mod(to: &str, json: &[u8]) {
    if let Err(e) = send_frame(to, &shadnet_wire::encode_mod_message(json)) {
        warn!("      ⚠ chat: could not send to {to}: {e}");
    }
}

/// The fireteam of `npid`, as far as it is proven ([`Proofs`]).
pub(crate) fn chat_party(npid: &str) -> Option<crate::chat::Party> {
    with(|s| proofs(|p| p.party(&s.sessions, npid)))?
}

/// The others in the current player's fireteam, as far as it is proven.
pub(crate) fn fireteam_of_current() -> Vec<crate::player_store::Identity> {
    use d1_mp::identity::AccountSoid;
    let Some(me) = crate::players::current() else { return Vec::new() };
    let Some(Some(npid)) = with(|s| Some(s.identity.online_id_of(AccountSoid(me.account))?.to_string())) else { return Vec::new() };
    let others = chat_party(&npid).map_or_else(Vec::new, |p| p.members);
    others.iter().filter(|m| **m != npid)
        .filter_map(|m| Some(crate::players::identity_for(m, with(|s| Some(s.identity.account_for(&OnlineId::new(m)?).0))??)))
        .collect()
}

/// The activity `npid` is in ([`crate::players::activity_of`]).
pub(crate) fn chat_activity(npid: &str) -> Option<u16> {
    let account = with(|s| Some(s.identity.account_for(&OnlineId::new(npid)?).0))??;
    crate::players::activity_of(account)
}

/// An invitation of `to` into `session` from `from`, stored as the game's own are; its id.
pub(crate) fn chat_invite(session: &str, from: &str, to: &str, record: &[u8]) -> Option<String> {
    with(|s| {
        // One unanswered invitation per pair: a repeat replaces it.
        s.sessions.revoke(from, to);
        let id = invite_direct(&mut s.sessions, session, from, to, record)?;
        proofs(|p| p.invited.insert(Proofs::pair(session, to)));
        Some(id)
    })?
}

fn invite_direct(
    sessions: &mut d1_mp::platform_session::PlatformSessions,
    session: &str,
    from: &str,
    to: &str,
    record: &[u8],
) -> Option<String> {
    const BOUNDARY: &str = "d1-chat-invite";
    let mut body = Vec::new();
    let request = serde_json::json!({ "to": [to] }).to_string();
    for (role, part) in [("invitation-request", request.as_bytes()), ("invitation-data", record)] {
        let head = format!("--{BOUNDARY}\r\nContent-Description: {role}\r\nContent-Length: {}\r\n\r\n", part.len());
        body.extend_from_slice(head.as_bytes());
        body.extend_from_slice(part);
        body.extend_from_slice(b"\r\n");
    }
    body.extend_from_slice(format!("--{BOUNDARY}--\r\n").as_bytes());
    let content_type = format!("multipart/mixed; boundary={BOUNDARY}");
    sessions.invite(session, from, Some(&content_type), &body).ok()?.pop().map(|(id, _)| id)
}

async fn invite(AxPath(id): AxPath<String>, headers: HeaderMap, body: Bytes) -> Response {
    let from = requester(&headers);
    let ct = content_type(&headers);
    with(|s| match s.sessions.invite(&id, &from, ct.as_deref(), &body) {
        Ok(ids) => {
            warn!("<-- 200 MP: invitation(s) {ids:?} for session {id}");
            for (invitation, to) in &ids {
                proofs(|p| p.invite(&id, &from, to, seat().as_deref()));
                push_invitation(&id, invitation, &from, to);
            }
            (StatusCode::OK, Json(serde_json::json!({"invitationId": ids.first().map(|i| &i.0)}))).into_response()
        }
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

async fn user_profile(AxPath(npid): AxPath<String>) -> Response {
    with(|s| match s.sessions.profile(&npid) {
        Some(p) => {
            info!("<-- 200 MP profile of {npid}");
            (StatusCode::OK, Json(p)).into_response()
        }
        None => not_found(format!("no profile for {npid}")),
    })
    .unwrap_or_else(|| not_found("MP is off".into()))
}

async fn user_sessions(AxPath(npid): AxPath<String>) -> Response {
    with(|s| (StatusCode::OK, Json(s.sessions.sessions_of(&npid))).into_response()).unwrap_or_else(|| not_found("D1_MP is off".into()))
}

async fn user_invitations(AxPath(npid): AxPath<String>) -> Response {
    with(|s| (StatusCode::OK, Json(s.sessions.invitations_for(&npid))).into_response()).unwrap_or_else(|| not_found("D1_MP is off".into()))
}

async fn user_invitation(AxPath((npid, inv)): AxPath<(String, String)>) -> Response {
    with(|s| match s.sessions.invitation(&npid, &inv) {
        Ok(v) => {
            info!("<-- 200 MP invitation {inv} for {npid}");
            (StatusCode::OK, Json(v)).into_response()
        }
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

async fn mark_invitation(AxPath((npid, inv)): AxPath<(String, String)>) -> Response {
    with(|s| match s.sessions.mark_used(&npid, &inv) {
        Ok(()) => StatusCode::NO_CONTENT.into_response(),
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

async fn invitation_data(AxPath((npid, inv)): AxPath<(String, String)>) -> Response {
    with(|s| match s.sessions.invitation_data(&npid, &inv) {
        Ok(d) => (StatusCode::OK, [("content-type", "application/octet-stream")], d).into_response(),
        Err(e) => not_found(e.to_string()),
    })
    .unwrap_or_else(|| not_found("D1_MP is off".into()))
}

/// The routes only MP serves. Added only when `D1_MP=1`, so with it off these stay the logged
/// 404 gates they were.
pub fn add_routes<S: Clone + Send + Sync + 'static>(r: Router<S>) -> Router<S> {
    if !enabled() {
        return r;
    }
    r.route("/v1/sessions/{id}/sessionData", get(session_data))
        .route("/v1/sessions/{id}/changeableSessionData", get(get_changeable).put(put_changeable))
        .route("/v1/sessions/{id}", axum::routing::delete(delete_session))
        .route("/v1/sessions/{id}/members", post(join_session))
        .route("/v1/sessions/{id}/members/{npid}", axum::routing::delete(leave_session))
        .route("/v1/sessions/{id}/invitations", post(invite))
        .route("/v1/users/{npid}/profile", get(user_profile))
        .route("/v1/users/{npid}/sessions", get(user_sessions))
        .route("/v1/users/{npid}/invitations", get(user_invitations))
        .route("/v1/users/{npid}/invitations/{inv}", get(user_invitation).put(mark_invitation))
        .route("/v1/users/{npid}/invitations/{inv}/invitationData", get(invitation_data))
        .route("/v1/sessions/{id}/sessionImage", put(|| async { StatusCode::NO_CONTENT }))
}

#[cfg(test)]
mod tests {
    use super::*;

    /// With D1_MP unset every hook declines, so the single-player answers stand. (Runs in its
    /// own process state: `init` is never called here, so the services are absent.)
    #[test]
    fn the_committed_playlists_load_into_the_matchmaker() {
        assert_eq!(playlists_path_for(None), None);
        assert_eq!(playlists_path_for(Some("0")), None);
        let p = playlists_path_for(Some("1")).unwrap();
        let list = d1_mp::matchmaking::parse_playlists(&std::fs::read_to_string(&p).unwrap()).unwrap();
        let n = list.len();
        assert!(n > 0);
        let coop = list.iter().find(|p| matches!(p.kind, d1_mp::matchmaking::PlaylistKind::Cooperative { .. })).unwrap().hash;
        let mut s = d1_mp::Services::default();
        for pl in list {
            s.matchmaker.add_playlist(pl);
        }
        // A cooperative playlist places a fireteam at once: the playlist is known.
        let id = d1_mp::identity::OnlineId::new("o2-test").unwrap();
        s.sign_on(d1_mp::identity::ConnectionId(1), &id, 0).unwrap();
        assert!(s.launch_playlist(d1_mp::identity::ConnectionId(1), coop, None, 0).is_ok(), "{n} playlists");
    }

    #[test]
    fn a_web_api_request_is_from_the_player_its_token_names() {
        let mut h = HeaderMap::new();
        assert_eq!(requester(&h), "?");
        h.insert("authorization", "Bearer d1-local-token@D1GuardianB".parse().unwrap());
        assert_eq!(requester(&h), "D1GuardianB");
        h.insert("authorization", "Bearer d1-local-token".parse().unwrap());
        assert_eq!(requester(&h), "d1-local-token", "the shared token names nobody");
    }

    #[test]
    fn the_account_sign_in_names_its_own_player() {
        let mut m = vec![0x00, 0x0A, 0, 0, 0, 4, 0x01, 0xF7];
        m.extend_from_slice(b"D1GuardianB");
        m.resize(53, 0);
        assert_eq!(sign_in_id(&m).unwrap().as_str(), "D1GuardianB");
        assert!(sign_in_id(&m[..40]).is_none(), "cut short");
        m[7] = 0xCE;
        assert!(sign_in_id(&m).is_none(), "another world server request");
        m[7] = 0xF7;
        m[1] = 0x17;
        assert!(sign_in_id(&m).is_none(), "a translation request");
    }

    /// The game's own codec reads both party objects back as they were built.
    #[test]
    fn the_party_objects_read_back_as_built() {
        if !std::env::var_os("D1_EBOOT").is_some_and(|p| std::path::Path::new(&p).exists()) {
            eprintln!("SKIP: set D1_EBOOT to the owned build 56578 executable (the codec's schemas)");
            return;
        }
        let record: Vec<u8> = (1..=0x4E).collect();
        let body = party_body(0xD107_0000_0000_0001, &record);
        let root = [0xD101_0000_0000_1001u64.to_le_bytes(), 0xD107_0000_0000_0001u64.to_le_bytes()].concat();
        let mut card = vec![0u8; 0x30];
        card[..8].copy_from_slice(&0xD101_0000_0000_1201u64.to_le_bytes());
        set_fireteam_state(&mut card, 5, 0x1001, None);
        assert_eq!(card[8..12], [0; 4], "in no activity: as stored");
        set_fireteam_state(&mut card, 5, 0x1001, Some(207));
        assert_eq!(card[8..12], [207, 0, 207, 0]);
        let mut off = card.clone();
        clear_activity(&mut off);
        assert_eq!(off[8..12], [0xFF; 4]);
        for ((_, tag), object) in [(PARTY_ROOT, root), (PARTY_BODY, body), ((0, CARD_TAG), card)] {
            let t = u32::from_str_radix(tag.trim_start_matches("0x"), 16).unwrap();
            let payload = d1_rsat::encode(t, &object).unwrap().payload;
            let back = crate::vendor::decode_object("", tag, &payload, "party").unwrap();
            assert_eq!(back[..object.len()], object, "{tag}");
        }
    }

    #[test]
    fn a_chat_invitation_is_stored_with_the_record_byte_for_byte() {
        let mut s = d1_mp::platform_session::PlatformSessions::new();
        let ct = "multipart/mixed; boundary=b";
        let body = b"--b\r\nContent-Description: session-data\r\nContent-Length: 1\r\n\r\nx\r\n--b--\r\n";
        let (id, _) = s.create("Host", Some(ct), body).unwrap();
        let record: Vec<u8> = (0..=0x4D).map(|i| [0x0D, 0x0A, 0x2D, 0x2D, 0x00, i][usize::from(i) % 6]).collect();
        let invitation = invite_direct(&mut s, &id, "Host", "Joiner", &record).unwrap();
        assert_eq!(s.invitation_data("Joiner", &invitation).unwrap(), record);
        assert!(invite_direct(&mut s, "000-nope", "Host", "Joiner", &record).is_none());
    }

    /// A session `owner` created over `seat`'s connection.
    fn session(s: &mut PlatformSessions, p: &mut Proofs, owner: &str, seat: Option<&str>) -> String {
        session_of(s, p, owner, seat, "public")
    }

    fn session_of(s: &mut PlatformSessions, p: &mut Proofs, owner: &str, seat: Option<&str>, privacy: &str) -> String {
        let ct = "multipart/mixed; boundary=b";
        // A session record has its full length, or nobody gets it.
        let request = serde_json::json!({ "sessionPrivacy": privacy }).to_string();
        let head = format!(
            "--b\r\nContent-Description: session-request\r\nContent-Length: {}\r\n\r\n{request}\r\n\
             --b\r\nContent-Description: session-data\r\nContent-Length: 78\r\n\r\n",
            request.len()
        );
        let body = [head.as_bytes(), &[0u8; 0x4E], b"\r\n--b--\r\n"].concat();
        let (id, _) = s.create(owner, Some(ct), &body).unwrap();
        p.created(s, &id, owner, seat);
        id
    }

    fn join(s: &mut PlatformSessions, p: &mut Proofs, id: &str, who: &str, seat: Option<&str>) {
        s.join(id, who).unwrap();
        p.joined(id, who, seat);
    }

    fn members(s: &PlatformSessions, p: &Proofs, npid: &str) -> Vec<String> {
        p.party(s, npid).map_or_else(Vec::new, |party| party.members)
    }

    #[test]
    fn two_players_who_create_and_join_on_their_own_connections_are_a_fireteam() {
        let (mut s, mut p) = (PlatformSessions::default(), Proofs::default());
        let id = session(&mut s, &mut p, "Alice", Some("Alice"));
        join(&mut s, &mut p, &id, "Bob", Some("Bob"));
        assert_eq!(members(&s, &p, "Alice"), ["Alice", "Bob"]);
        assert_eq!(members(&s, &p, "Bob"), ["Alice", "Bob"]);
    }

    #[test]
    fn whoever_joins_leaves_the_session_they_made_before() {
        let (mut s, mut p) = (PlatformSessions::default(), Proofs::default());
        let id = session(&mut s, &mut p, "Alice", Some("Alice"));
        std::thread::sleep(std::time::Duration::from_millis(2));
        let own = session(&mut s, &mut p, "Bob", Some("Bob")); // the newer of the two
        assert!(s.leave(&own, "Bob").unwrap());
        p.left(&own, "Bob");
        join(&mut s, &mut p, &id, "Bob", Some("Bob"));
        assert_eq!(members(&s, &p, "Bob"), ["Alice", "Bob"]);
    }

    #[test]
    fn a_stranger_joining_under_a_typed_name_gets_no_fireteam() {
        let (mut s, mut p) = (PlatformSessions::default(), Proofs::default());
        let id = session(&mut s, &mut p, "Alice", Some("Alice"));
        join(&mut s, &mut p, &id, "Ghost", Some("Eve"));
        join(&mut s, &mut p, &id, "Eve2", None);
        assert_eq!(members(&s, &p, "Alice"), ["Alice"]);
        assert!(members(&s, &p, "Ghost").is_empty() && members(&s, &p, "Eve2").is_empty());
    }

    #[test]
    fn a_victim_put_into_a_strangers_session_keeps_their_own_fireteam() {
        let (mut s, mut p) = (PlatformSessions::default(), Proofs::default());
        let own = session(&mut s, &mut p, "Alice", Some("Alice"));
        std::thread::sleep(std::time::Duration::from_millis(2));
        let trap = session(&mut s, &mut p, "Eve", Some("Eve"));
        join(&mut s, &mut p, &trap, "Alice", Some("Eve"));
        assert_eq!(p.party(&s, "Alice").unwrap().id, own);
        assert_eq!(members(&s, &p, "Eve"), ["Eve"]);
    }

    /// Someone else's `PUT`, then a join on one's own connection.
    fn put_then_join(privacy: &str, body: &[u8], seat: Option<&str>) -> Vec<String> {
        let (mut s, mut p) = (PlatformSessions::default(), Proofs::default());
        let id = session_of(&mut s, &mut p, "Alice", Some("Alice"), privacy);
        s.update(&id, body);
        if let Ok(patch) = serde_json::from_slice(body) {
            p.updated(&id, &patch, seat);
        }
        join(&mut s, &mut p, &id, "Eve", Some("Eve"));
        members(&s, &p, "Eve")
    }

    #[test]
    fn a_strangers_put_does_not_open_a_private_fireteam() {
        let public = br#"{"sessionPrivacy":"public"}"#;
        for seat in [Some("Eve"), None] {
            assert!(put_then_join("private", public, seat).is_empty());
        }
        assert!(put_then_join("private", b"1", Some("Eve")).is_empty());
        assert_eq!(put_then_join("private", public, Some("Alice")), ["Alice", "Eve"], "its own member may");
    }

    #[test]
    fn a_privacy_that_is_not_public_is_private() {
        for privacy in ["friends-only", "Public", ""] {
            assert!(put_then_join(privacy, b"{}", None).is_empty(), "{privacy}");
        }
    }

    #[test]
    fn a_removed_player_needs_a_new_invitation() {
        let (mut s, mut p) = (PlatformSessions::default(), Proofs::default());
        let id = session_of(&mut s, &mut p, "Alice", Some("Alice"), "private");
        p.invite(&id, "Alice", "Bob", Some("Alice"));
        join(&mut s, &mut p, &id, "Bob", Some("Bob"));
        assert_eq!(members(&s, &p, "Bob"), ["Alice", "Bob"]);
        s.leave(&id, "Bob").unwrap();
        p.left(&id, "Bob");
        join(&mut s, &mut p, &id, "Bob", Some("Bob"));
        assert!(members(&s, &p, "Bob").is_empty());
    }

    #[test]
    fn every_hook_declines_when_mp_is_off() {
        assert!(!enabled());
        assert!(translate(&[[0u8; 36]]).is_none());
        assert!(matchmaking_reply(1, &[]).is_none());
        assert!(create_session(&HeaderMap::new(), &Bytes::new()).is_none());
        assert!(update_session("x", &Bytes::new()).is_none());
        drop(ConnGuard(1));
    }
}
