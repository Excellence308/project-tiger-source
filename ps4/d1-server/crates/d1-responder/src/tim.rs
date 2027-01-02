// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later

//! TIM (Tiger Item Manager) for a set several players share: the `/tim/` page and the few calls of the original web
//! service it makes, for the player's own Guardians and vault.
//!
//! **It moves things and nothing else.** The list of what is answered is [`answer_to`]: reading, `TransferItem`,
//! `EquipItem`, `EquipItems` and `SetLockState`. A loadout is the page's own (kept in the browser) and is worn with those.
//! There is no call here that makes, changes or ends an item, and everything not listed is a 404.
//!
//! **Whose things** is the relay's word (`chat::read_seat`: the line with the set's secret before the first request of a
//! connection), never the request's. A connection without it gets nothing.
//!
//! Each change is [`crate::vendor::tim_move`]: the rules, the save turn and the push of the game's own 403, 405 and 406.

use std::collections::{BTreeMap, HashMap};
use std::net::SocketAddr;
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::Instant;

use axum::body::Body;
use axum::extract::{ConnectInfo, Request, State};
use axum::http::{header, HeaderMap, HeaderValue, Method, StatusCode};
use axum::response::{IntoResponse, Response};
use serde::Deserialize;
use serde_json::{json, Value};
use tracing::{info, warn};

use crate::chat::{seat_listener, Seated};
use crate::inventory_ops::Direction;
use crate::investment::snapshot::element as el;
use crate::player_store::{self, Character, Identity, Item};
use crate::store::{PROFILE_SLOTS, VAULT_ARMOR, VAULT_GENERAL, VAULT_WEAPONS};
use crate::vendor::{tim_move, Move};

/// The original service's error codes: the page shows the message with them.
const NOT_FOUND: u32 = 1623;
const FORBIDDEN: u32 = 1641;
const NOT_AVAILABLE: u32 = 1664;

const BODY_MAX: usize = 64 * 1024;
const EQUIP_MAX: usize = 20;
/// Calls at once, then so many a second, each player.
const BURST: f64 = 60.0;
const PER_SECOND: f64 = 10.0;

const ATTACK_STAT: u32 = 368_428_387;
const LIGHT_STAT: u32 = 2_391_494_160;
/// The vault's buckets as the service names them.
const VAULT: [(u8, u32); 3] = [(VAULT_ARMOR, 3_003_523_923), (VAULT_GENERAL, 138_197_802), (VAULT_WEAPONS, 4_046_403_665)];
/// Currencies: a Guardian's profile slots, and the account's.
const MARK_SLOTS: [u16; 2] = [278, 279];
const ACCOUNT_SLOTS: [u16; 3] = [308, 309, 310];
const SUBCLASS: u8 = 0x06;
const LOCK_AT: usize = 0x18;

/// The page may only talk to and load from the address it came from.
const CSP: &str = "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; \
                   font-src 'self' data:; connect-src 'self' data:; worker-src 'self' blob:; object-src 'none'; base-uri 'self'; \
                   form-action 'self'; frame-ancestors 'none'";

pub struct Tim {
    page: PathBuf,
    names: PathBuf,
    base: OnceLock<Base>,
    calls: Mutex<HashMap<String, (f64, Instant)>>,
}

impl Tim {
    fn new(page: PathBuf, names: PathBuf) -> Tim {
        Tim { page, names, base: OnceLock::new(), calls: Mutex::default() }
    }

    /// The public definitions, read once.
    fn base(&self) -> Result<&Base, String> {
        if let Some(b) = self.base.get() {
            return Ok(b);
        }
        let read = || -> anyhow::Result<Base> {
            let file = std::fs::File::open(self.names.join("d1-manifest-base.json.gz"))?;
            Ok(serde_json::from_reader(std::io::BufReader::new(flate2::read::GzDecoder::new(file)))?)
        };
        let read = read().map_err(|e| {
            warn!("⛔ TIM: the item definitions cannot be read: {e:#}");
            "This server has no item names yet."
        })?;
        Ok(self.base.get_or_init(|| read))
    }

    fn may_call(&self, who: &str) -> bool {
        let mut calls = self.calls.lock().unwrap_or_else(|e| e.into_inner());
        let now = Instant::now();
        calls.retain(|_, (left, at)| *left + now.duration_since(*at).as_secs_f64() * PER_SECOND < BURST);
        let (left, at) = calls.entry(who.to_owned()).or_insert((BURST, now));
        *left = (*left + now.duration_since(*at).as_secs_f64() * PER_SECOND).min(BURST);
        *at = now;
        let ok = *left >= 1.0;
        if ok {
            *left -= 1.0;
        }
        ok
    }
}

/// `D1_TIM_BIND`: serve TIM to the connections the relay vouches for.
pub fn start() {
    let var = |k: &str| std::env::var(k).ok().map(|v| v.trim().to_owned()).filter(|v| !v.is_empty());
    let Some(bind) = var("D1_TIM_BIND") else { return };
    let Some(addr) = bind.parse::<SocketAddr>().ok().filter(|a| a.ip().is_loopback()) else {
        return warn!("⛔ D1_TIM_BIND needs a loopback address:port: no TIM");
    };
    let secret = var("D1_TIM_SECRET_FILE").and_then(|p| std::fs::read_to_string(p).ok()).map(|s| s.trim().to_owned()).filter(|s| !s.is_empty());
    let (Some(secret), true, true) = (secret, crate::mp::enabled(), player_store::enabled()) else {
        return warn!("⛔ TIM needs D1_TIM_SECRET_FILE, D1_MP=1 and D1_STORE=1: no TIM");
    };
    let tim = Arc::new(Tim::new(var("D1_TIM_PAGE").unwrap_or_default().into(), var("D1_TIM_NAMES").unwrap_or_default().into()));
    tokio::spawn(async move {
        match tokio::net::TcpListener::bind(addr).await {
            Ok(listener) => {
                info!("TIM on {addr}");
                let _ = axum::serve(seat_listener(listener, secret), router(tim).into_make_service_with_connect_info::<Seated>()).await;
            }
            Err(e) => warn!("⛔ TIM: cannot bind {addr}: {e}"),
        }
    });
}

fn router(tim: Arc<Tim>) -> axum::Router {
    axum::Router::new().fallback(serve).with_state(tim)
}

async fn serve(State(tim): State<Arc<Tim>>, ConnectInfo(seat): ConnectInfo<Seated>, request: Request) -> Response {
    let Some(name) = seat.0 else { return say(StatusCode::FORBIDDEN, "not yours") };
    // The browser comes through the relay client's own port on the player's PC, whichever it is.
    if !local_page(request.headers()) {
        return say(StatusCode::FORBIDDEN, "local only");
    }
    let (parts, body) = request.into_parts();
    let path = parts.uri.path().to_owned();
    if parts.method != Method::GET && parts.method != Method::POST {
        return say(StatusCode::METHOD_NOT_ALLOWED, "method not allowed");
    }
    if !path.starts_with("/D1/Platform/") {
        return if parts.method == Method::GET { file(&tim, &path).await } else { say(StatusCode::NOT_FOUND, "not here") };
    }
    if !tim.may_call(&name) {
        return say(StatusCode::TOO_MANY_REQUESTS, "too many at once");
    }
    let call = if parts.method == Method::GET {
        answer_to(&path, None)
    } else {
        let kind = parts.headers.get(header::CONTENT_TYPE).and_then(|v| v.to_str().ok()).unwrap_or("");
        if !kind.split(';').next().unwrap_or("").trim().eq_ignore_ascii_case("application/json") {
            return say(StatusCode::UNSUPPORTED_MEDIA_TYPE, "application/json only");
        }
        let Ok(body) = axum::body::to_bytes(body, BODY_MAX).await else { return say(StatusCode::PAYLOAD_TOO_LARGE, "too big") };
        answer_to(&path, Some(&serde_json::from_slice(&body).unwrap_or(Value::Null)))
    };
    let Some(call) = call else { return say(StatusCode::NOT_FOUND, "not here") };
    let done = tokio::task::spawn_blocking(move || {
        let Some(who) = crate::mp::player(&name) else {
            return failure("Your Guardian isn't in the game yet. Sign in to the game, then look again.", FORBIDDEN);
        };
        crate::players::run_as(Some(who), || run(&tim, who, call))
    });
    match done.await {
        Ok(v) => axum::Json(v).into_response(),
        Err(_) => say(StatusCode::INTERNAL_SERVER_ERROR, "internal error"),
    }
}

fn say(code: StatusCode, what: &str) -> Response {
    (code, axum::Json(json!({"ok": false, "error": what}))).into_response()
}

/// Asked through a port of this player's own PC, and by a page from that same port.
fn local_page(headers: &HeaderMap) -> bool {
    let text = |k| headers.get(k).map(|v: &HeaderValue| v.to_str().unwrap_or("?"));
    let port = |host: &str| -> Option<u16> {
        host.strip_prefix("127.0.0.1:").or_else(|| host.strip_prefix("localhost:"))
            .filter(|p| p.bytes().all(|b| b.is_ascii_digit())).and_then(|p| p.parse().ok()).filter(|p| *p != 0)
    };
    let Some(asked) = text(header::HOST).and_then(port) else { return false };
    text(header::ORIGIN).is_none_or(|o| o.strip_prefix("http://").and_then(port) == Some(asked))
}

// ── the page ─────────────────────────────────────────────────────────────────────────────────

fn kind_of(name: &str) -> &'static str {
    match name.rsplit_once('.').map(|(_, e)| e.to_ascii_lowercase()).as_deref() {
        Some("html") => "text/html; charset=utf-8",
        Some("js") => "text/javascript; charset=utf-8",
        Some("css") => "text/css; charset=utf-8",
        Some("json") => "application/json",
        Some("txt") => "text/plain; charset=utf-8",
        Some("wasm") => "application/wasm",
        Some("svg") => "image/svg+xml",
        Some("png") => "image/png",
        Some("jpg") => "image/jpeg",
        Some("ico") => "image/x-icon",
        Some("woff") => "font/woff",
        Some("woff2") => "font/woff2",
        _ => "application/octet-stream",
    }
}

/// The file of the page `path` names, never one outside its folder; the page's own routes are its index.
fn page_file(page: &Path, path: &str) -> Option<PathBuf> {
    let rest = path.strip_prefix("/tim/")?;
    let parts: Vec<&str> = rest.split('/').filter(|p| !p.is_empty()).collect();
    let plain = |p: &&str| !p.starts_with(['.', '-']) && p.bytes().all(|b| b.is_ascii_alphanumeric() || b"_.-".contains(&b));
    if !parts.iter().all(plain) {
        return None;
    }
    let file = parts.iter().fold(page.to_path_buf(), |f, p| f.join(p));
    if !parts.is_empty() && file.is_file() {
        return Some(file);
    }
    (!parts.last().is_some_and(|p| p.contains('.'))).then(|| page.join("index.html"))
}

/// The definitions the page asks for: one language stands in for the others.
fn names_file(path: &str) -> Option<&'static str> {
    let name = path.strip_prefix("/data/d1/manifests/d1-manifest-")?.strip_suffix(".json")?;
    if name == "base" {
        return Some("d1-manifest-base.json.gz");
    }
    let language = name.strip_prefix("strings-")?;
    (!language.is_empty() && language.len() <= 5 && language.bytes().all(|b| b.is_ascii_lowercase() || b == b'-')).then_some("d1-manifest-strings-en.json.gz")
}

/// A picture of an item, of those the operator put beside the definitions.
fn picture(path: &str) -> Option<&str> {
    path.strip_prefix("/icon/").filter(|n| (n.ends_with(".jpg") || n.ends_with(".png")) && !n.starts_with('.') && n.len() <= 80
        && n.bytes().all(|b| b.is_ascii_alphanumeric() || b"_.-".contains(&b)))
}

async fn file(tim: &Tim, path: &str) -> Response {
    if path == "/" || path == "/tim" {
        return (StatusCode::FOUND, [(header::LOCATION, "/tim/")]).into_response();
    }
    let (file, kind, gzip) = match names_file(path) {
        Some(name) => (tim.names.join(name), "application/json", true),
        None => match picture(path).map(|n| tim.names.join("icons").join(n)).or_else(|| page_file(&tim.page, path)) {
            Some(f) => {
                let kind = kind_of(&f.to_string_lossy());
                (f, kind, false)
            }
            None => return say(StatusCode::NOT_FOUND, "not here"),
        },
    };
    let Ok(bytes) = tokio::fs::read(&file).await else { return say(StatusCode::NOT_FOUND, "not here") };
    let mut r = Response::new(Body::from(bytes));
    let h = r.headers_mut();
    h.insert(header::CONTENT_TYPE, HeaderValue::from_static(kind));
    h.insert(header::CACHE_CONTROL, HeaderValue::from_static("no-store"));
    h.insert(header::X_CONTENT_TYPE_OPTIONS, HeaderValue::from_static("nosniff"));
    h.insert(header::CONTENT_SECURITY_POLICY, HeaderValue::from_static(CSP));
    if gzip {
        h.insert(header::CONTENT_ENCODING, HeaderValue::from_static("gzip"));
    }
    r
}

// ── the calls ────────────────────────────────────────────────────────────────────────────────

/// Everything that can be asked. A Guardian is named by the request and looked for among the player's own only.
#[derive(Debug, PartialEq)]
enum Call {
    Account(String),
    Inventory(u64),
    Progression(u64),
    Advisors,
    Vault,
    Transfer { guardian: u64, instance: u64, hash: u32, to_vault: bool, quantity: u32 },
    Equip { guardian: u64, instances: Vec<u64>, several: bool },
    Lock { guardian: u64, instance: u64, on: bool },
    /// One of these, badly put.
    Bad,
}

fn guardian(key: &str) -> Option<u64> {
    u64::from_str_radix(key.strip_prefix("0x")?, 16).ok()
}

/// The list of what TIM answers; `None` is a 404.
fn answer_to(path: &str, body: Option<&Value>) -> Option<Call> {
    let parts: Vec<&str> = path.strip_prefix("/D1/Platform/Destiny/")?.trim_end_matches('/').split('/').collect();
    let number = |s: &str| !s.is_empty() && s.bytes().all(|b| b.is_ascii_digit());
    let Some(body) = body else {
        return match parts[..] {
            [t, "Account", m] if number(t) && m.len() <= 32 => Some(Call::Account(m.to_owned())),
            [t, "Account", _, "Character", g, "Inventory"] if number(t) => Some(guardian(g).map_or(Call::Bad, Call::Inventory)),
            [t, "Account", _, "Character", g, "Progression"] if number(t) => Some(guardian(g).map_or(Call::Bad, Call::Progression)),
            [t, "Account", _, "Character", _, "Advisors", "V2"] if number(t) => Some(Call::Advisors),
            [t, "MyAccount", "Vault"] if number(t) => Some(Call::Vault),
            _ => None,
        };
    };
    let who = body["characterId"].as_str().and_then(guardian);
    let id = |v: &Value| v.as_str().filter(|s| s.len() <= 24).and_then(|s| s.parse::<u64>().ok());
    let call = match parts[..] {
        ["TransferItem"] => (|| {
            let instance = id(&body["itemId"])?;
            let (hash, quantity) = if instance != 0 {
                (0, 1)
            } else {
                let n = body.get("stackSize").map_or(Some(1), Value::as_u64)?;
                (u32::try_from(body["itemReferenceHash"].as_u64()?).ok()?, u32::try_from(n).ok().filter(|n| (1..=0xFF_FFFF).contains(n))?)
            };
            Some(Call::Transfer { guardian: who?, instance, hash, to_vault: body["transferToVault"].as_bool()?, quantity })
        })(),
        ["EquipItem"] => (|| Some(Call::Equip { guardian: who?, instances: vec![id(&body["itemId"])?], several: false }))(),
        ["EquipItems"] => (|| {
            let ids = body["itemIds"].as_array().filter(|a| a.len() <= EQUIP_MAX)?;
            Some(Call::Equip { guardian: who?, instances: ids.iter().map(id).collect::<Option<_>>()?, several: true })
        })(),
        ["SetLockState"] => (|| Some(Call::Lock { guardian: who?, instance: id(&body["itemId"])?, on: body["state"].as_bool()? }))(),
        _ => return None,
    };
    Some(call.unwrap_or(Call::Bad))
}

fn answer(data: Value) -> Value {
    json!({"Response": data, "ErrorCode": 1, "ThrottleSeconds": 0, "ErrorStatus": "Success", "Message": "Ok", "MessageData": {}})
}

fn failure(message: &str, code: u32) -> Value {
    json!({"ErrorCode": code, "ThrottleSeconds": 0, "ErrorStatus": "DestinyItemManagerRefused", "Message": message, "MessageData": {}})
}

/// Answer `call` for the current player, who is `who`.
fn run(tim: &Tim, who: Identity, call: Call) -> Value {
    let change = |guardian: u64, what: Move| {
        let did = tim_move(guardian, what);
        match &did {
            Ok(done) => info!("TIM {:#x}, Guardian {guardian:#x}: {done}", who.account),
            Err(e) => info!("TIM {:#x}, Guardian {guardian:#x}: {what:?} refused: {e:#}", who.account),
        }
        did.map_err(|e| said(&e.to_string()))
    };
    let out = match call {
        Call::Advisors => Ok(json!({"data": {"activities": {}, "activityCategories": {}, "bounties": {}, "quests": {}, "progressions": {}, "recordBooks": {}}})),
        Call::Account(m) => tim.base().and_then(|b| Kept::now()?.account(b, &m)).map(|d| json!({"data": d})),
        Call::Inventory(g) => tim.base().and_then(|b| Kept::now()?.inventory(b, g)).map(|d| json!({"data": d})),
        Call::Progression(g) => tim.base().and_then(|b| Kept::now()?.progression(b, g)).map(|d| json!({"data": d})),
        Call::Vault => tim.base().and_then(|b| Ok(Kept::now()?.vault(b))).map(|d| json!({"data": d})),
        Call::Bad => return failure("bad request", FORBIDDEN),
        Call::Transfer { guardian, instance, hash, to_vault, quantity } => {
            let content = if instance != 0 { Some(0) } else { crate::content::item_index(hash) };
            let Some(content) = content else { return failure("no such item", NOT_FOUND) };
            let dir = if to_vault { Direction::ToVault } else { Direction::FromVault };
            return change(guardian, Move::Transfer { instance, content, dir, quantity }).map_or_else(|e| failure(&e, FORBIDDEN), |_| answer(json!(0)));
        }
        Call::Lock { guardian, instance, on } => {
            return change(guardian, Move::Lock(instance, on)).map_or_else(|e| failure(&e, FORBIDDEN), |_| answer(json!(0)));
        }
        Call::Equip { guardian, instances, several } => {
            let wear = |i: u64| match Kept::now()?.bucket(guardian, i) {
                Some(SUBCLASS) => Err("Change your subclass in the game: it rebuilds your abilities from it.".to_owned()),
                _ => change(guardian, Move::Equip(i)).map(|_| ()),
            };
            if !several {
                return instances.first().map_or(Err("bad request".to_owned()), |i| wear(*i)).map_or_else(|e| failure(&e, FORBIDDEN), |()| answer(json!(0)));
            }
            let results: Vec<Value> = instances.iter()
                .map(|i| json!({"itemInstanceId": i.to_string(), "equipStatus": if wear(*i).is_ok() { 1 } else { FORBIDDEN }})).collect();
            return answer(json!({"equipResults": results}));
        }
    };
    out.map_or_else(|e: String| failure(&e, NOT_AVAILABLE), answer)
}

/// What the page shows for a refusal of the game's rules (`inventory_ops::Refused`).
fn said(why: &str) -> String {
    let short = match why.split('(').next().unwrap_or("") {
        "NoRoomInDestination" => "There is no room for it there.",
        "ItemIsEquipped" => "It is equipped: equip something else first.",
        "NotTransferrable" => "That item cannot be moved.",
        "ItemUnequippable" => "This Guardian cannot equip that.",
        "ItemUniqueEquipRestricted" => "Only one exotic weapon and one exotic piece of armour can be worn.",
        "ItemFailedLevelCheck" => "This Guardian's level is too low for it.",
        "ItemNotOnCharacter" => "It isn't there any more. Look again in a moment.",
        "Unsupported" => "That cannot be done here.",
        _ => why,
    };
    short.to_owned()
}

// ── the public definitions ───────────────────────────────────────────────────────────────────

#[derive(Deserialize, Default)]
#[serde(default)]
struct Base {
    #[serde(rename = "DestinyInventoryItemDefinition")]
    items: HashMap<u32, ItemDef>,
    #[serde(rename = "DestinyTalentGridDefinition")]
    grids: HashMap<u32, GridDef>,
    #[serde(rename = "DestinyProgressionDefinition")]
    progressions: HashMap<u32, ProgressionDef>,
    #[serde(rename = "DestinyDamageTypeDefinition")]
    damage: HashMap<u32, DamageDef>,
    #[serde(rename = "DestinyClassDefinition")]
    classes: HashMap<u32, ClassDef>,
    #[serde(rename = "DestinyRaceDefinition")]
    races: HashMap<u32, RaceDef>,
}

#[derive(Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
struct ItemDef {
    icon: Option<String>,
    secondary_icon: Option<String>,
    primary_base_stat_hash: Option<u32>,
    talent_grid_hash: Option<u32>,
    damage_types: Option<Vec<u32>>,
    stats: Option<BTreeMap<u32, StatDef>>,
}
#[derive(Deserialize)]
struct StatDef {
    #[serde(default)]
    value: i64,
}
#[derive(Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
struct GridDef {
    progression_hash: Option<u32>,
    nodes: Vec<NodeDef>,
}
#[derive(Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
struct NodeDef {
    node_index: Option<usize>,
    column: Option<i32>,
    is_random: bool,
    steps: Vec<StepDef>,
}
#[derive(Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
struct StepDef {
    damage_type_hash: Option<u32>,
}
#[derive(Deserialize, Default)]
#[serde(default)]
struct ProgressionDef {
    steps: Vec<ProgressStep>,
}
#[derive(Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
struct ProgressStep {
    progress_total: u32,
}
#[derive(Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
struct DamageDef {
    enum_value: u32,
}
#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
struct ClassDef {
    class_type: Option<u8>,
}
#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
struct RaceDef {
    race_type: Option<u8>,
}

fn progress(hash: u32, def: Option<&ProgressionDef>, xp: u32) -> Value {
    let (mut level, mut total) = (0u32, 0u32);
    let (mut into, mut next) = (0, def.and_then(|d| d.steps.last()).map_or(0, |s| s.progress_total));
    for s in def.map_or(&[][..], |d| &d.steps) {
        if xp < total.saturating_add(s.progress_total) {
            (into, next) = (xp - total, s.progress_total);
            break;
        }
        total = total.saturating_add(s.progress_total);
        level += 1;
    }
    json!({"progressionHash": hash, "currentProgress": xp, "level": level, "step": 0, "progressToNextLevel": into,
           "nextLevelAt": next, "dailyProgress": 0, "weeklyProgress": 0})
}

// ── what the player has ──────────────────────────────────────────────────────────────────────

/// A copy of the current player's record: nothing is decoded while the store is held.
struct Kept {
    plays: u64,
    guardians: Vec<(u64, Character)>,
    slots: BTreeMap<u16, (u16, u32)>,
    instances: BTreeMap<u16, u64>,
    grimoire: u32,
}

/// A slot of a Guardian's profile that holds something.
struct Held {
    bucket: u8,
    content: u16,
    instance: u64,
    quantity: u32,
    locked: bool,
}

fn held(profile: &[u8]) -> Vec<Held> {
    crate::vendor::BUCKETS.iter().filter(|b| b.3 == 0).flat_map(|b| (b.1..b.1 + b.2).map(move |s| (b.0, s))).filter_map(|(bucket, s)| {
        let e = profile.get(PROFILE_SLOTS + 32 * usize::from(s)..)?.get(..32)?;
        let content = u16::from_le_bytes([e[0], e[1]]);
        (content != 0xFFFF).then(|| Held {
            bucket, content, instance: u64::from_le_bytes(e[8..16].try_into().expect("8 bytes")),
            quantity: u32::from_le_bytes(e[16..20].try_into().expect("4 bytes")), locked: e[LOCK_AT] & 1 != 0,
        })
    }).collect()
}

fn decoded(i: &Item) -> Option<Vec<u8>> {
    if player_store::is_raw_element(i.soid, &i.element) {
        return Some(i.element.clone());
    }
    crate::vendor::decode_object(&crate::vendor::oracle_path(), "0x80801732", &i.element, "tim-item").ok().filter(|o| o.len() == crate::rewards::item_instance::ELEMENT_BYTES)
}

fn bucket_hash(ordinal: u8) -> Option<u32> {
    static B: OnceLock<HashMap<u8, u32>> = OnceLock::new();
    B.get_or_init(|| {
        include_str!("../data/social/buckets.tsv").lines().filter_map(|l| {
            let mut f = l.split('\t');
            Some((f.next()?.parse().ok()?, f.next()?.parse().ok()?))
        }).collect()
    }).get(&ordinal).copied()
}

fn by_bucket(rows: Vec<(u32, Value)>) -> Value {
    let mut out: Vec<(u32, Vec<Value>)> = Vec::new();
    for (b, row) in rows {
        match out.iter_mut().find(|o| o.0 == b) {
            Some(o) => o.1.push(row),
            None => out.push((b, vec![row])),
        }
    }
    out.into_iter().map(|(b, items)| json!({"bucketHash": b, "items": items})).collect()
}

/// Where an item is, for its row.
#[derive(Clone, Copy, Default)]
struct Place {
    worn: bool,
    vault: bool,
    locked: bool,
    can_equip: bool,
}

fn row(base: &Base, content: u16, instance: u64, quantity: u32, element: Option<&[u8]>, at: Place) -> Option<Value> {
    let hash = crate::content::item_hash(content)?;
    let none = ItemDef::default();
    let d = base.items.get(&hash).unwrap_or(&none);
    let rules = crate::tables::tables().items.get(&content);
    let word = |o: usize| element.map_or(0, |e| i32::from_le_bytes(e[o..o + 4].try_into().expect("4 bytes")));
    let half = |o: usize| element.map_or(0, |e| u16::from_le_bytes([e[o], e[o + 1]]));
    let grid_hash = d.talent_grid_hash.unwrap_or(0);
    let (mut nodes, mut damage_hash, mut progression) = (Vec::new(), 0, None);
    if let (Some(e), Some(grid), true) = (element, base.grids.get(&grid_hash), half(0x58) != 0xFFFF) {
        // Which roll byte is which node's is not known: with bytes that differ a random node is left out, not guessed.
        let rolls = &e[0x7E..0x86];
        let same = rolls.iter().all(|r| *r == rolls[0]);
        for (i, n) in grid.nodes.iter().enumerate() {
            let step = match n.steps.len() {
                many if n.is_random && many > 1 => if same { (usize::from(rolls[0]) % many) as i32 } else { -1 },
                _ => 0,
            };
            let active = Some(n.node_index.unwrap_or(i)).filter(|i| *i < 36).is_some_and(|i| e[0x5A + i] != 0);
            if let (true, Some(h)) = (active, usize::try_from(step).ok().and_then(|s| n.steps.get(s)?.damage_type_hash).filter(|h| *h != 0)) {
                damage_hash = h;
            }
            nodes.push(json!({"nodeHash": i, "stepIndex": step, "isActivated": active, "state": 0, "hidden": n.column.unwrap_or(-1) < 0}));
        }
        let p = grid.progression_hash.unwrap_or(0);
        progression = base.progressions.get(&p).map(|def| progress(p, Some(def), word(0x38) as u32));
    }
    if damage_hash == 0 {
        if let Some(k) = d.damage_types.iter().flatten().find(|k| **k != 0) {
            damage_hash = base.damage.iter().find(|(_, x)| x.enum_value == *k).map_or(0, |(h, _)| *h);
        }
    }
    let stat = d.primary_base_stat_hash.unwrap_or(0);
    let curve = crate::content::stat_curves().iter().find(|c| c.hash == stat);
    let primary = element.and(curve).and_then(|c| c.shown(word(el::LEVEL), half(el::CURVE_OFFSET) as i16));
    // A weapon's other stats are its definition's; armour's are rolled for each copy, so none are claimed.
    let stats: Vec<Value> = d.stats.iter().flatten().filter(|(h, _)| primary.is_some() && stat == ATTACK_STAT && **h != ATTACK_STAT && **h != LIGHT_STAT)
        .map(|(h, s)| json!({"statHash": h, "value": s.value, "maximumValue": 100})).collect();
    let equippable = rules.is_some_and(|r| r.equippable());
    let mut out = json!({
        "itemHash": hash, "itemInstanceId": instance.to_string(), "isEquipped": at.worn, "stackSize": quantity.max(1),
        "location": if at.vault { 2 } else { 1 }, "bindStatus": 0, "itemLevel": 0, "qualityLevel": 0, "stats": stats,
        "canEquip": at.can_equip, "equipRequiredLevel": 0, "unlockFlagHashRequiredToEquip": 0, "cannotEquipReason": 0,
        "damageType": base.damage.get(&damage_hash).map_or(0, |x| x.enum_value), "damageTypeHash": damage_hash,
        "damageTypeNodeIndex": -1, "damageTypeStepIndex": -1, "talentGridHash": grid_hash, "nodes": nodes, "perks": [],
        "useCustomDyes": false, "isEquipment": equippable, "isGridComplete": false,
        "transferStatus": if rules.is_some_and(|r| !r.transferrable()) { 2 } else { i32::from(at.worn) },
        "locked": at.locked, "lockable": instance != 0 && equippable && !at.vault, "objectives": [], "state": i32::from(at.locked),
    });
    if let Some(v) = primary {
        out["primaryStat"] = json!({"statHash": stat, "value": v, "maximumValue": 0});
    }
    if let Some(p) = progression {
        out["progression"] = p;
    }
    Some(out)
}

impl Kept {
    fn now() -> Result<Kept, String> {
        player_store::view(|s| Kept {
            plays: s.character_soid(),
            guardians: s.guardians().into_iter().filter_map(|g| Some((g, s.record.characters.get(&format!("{g:#018x}"))?.clone()))).collect(),
            slots: s.record.account.slots.clone(),
            instances: s.record.account.slot_instances.clone(),
            grimoire: s.record.account.grimoire.values().sum(),
        }).filter(|k| !k.guardians.is_empty()).ok_or_else(|| "No Guardian yet: play once first.".to_owned())
    }

    fn profile(&self, guardian: u64) -> Result<(&Character, Vec<u8>), String> {
        let c = &self.guardians.iter().find(|g| g.0 == guardian).ok_or("no such Guardian")?.1;
        player_store::guardian_profile(guardian).map(|p| (c, p.0)).map_err(|e| e.to_string())
    }

    fn element(&self, soid: u64) -> Option<Vec<u8>> {
        // Who plays holds the vault's.
        let mine = |plays: bool| self.guardians.iter().filter(move |g| (g.0 == self.plays) == plays);
        mine(true).chain(mine(false)).flat_map(|g| &g.1.items).find(|i| i.soid == soid && soid != 0).and_then(decoded)
    }

    fn bucket(&self, guardian: u64, instance: u64) -> Option<u8> {
        held(&self.profile(guardian).ok()?.1).into_iter().find(|h| h.instance == instance && instance != 0).map(|h| h.bucket)
    }

    fn currencies(&self, profile: &[u8]) -> Value {
        let marks = MARK_SLOTS.iter().filter(|_| !profile.is_empty()).map(|s| crate::vendor::profile_entry(profile, *s));
        marks.chain(ACCOUNT_SLOTS.iter().filter_map(|s| self.slots.get(s).copied()))
            .filter_map(|(c, q)| Some(json!({"itemHash": crate::content::item_hash(c)?, "value": q}))).collect()
    }

    fn inventory(&self, base: &Base, guardian: u64) -> Result<Value, String> {
        let (c, profile) = self.profile(guardian)?;
        let class = player_store::guardian_class(Some(&profile));
        let level = c.summary.as_ref().map_or(0, |m| m.level);
        let (mut wear, mut other) = (Vec::new(), Vec::new());
        for h in held(&profile) {
            let Some(hash) = bucket_hash(h.bucket) else { continue };
            let index = crate::vendor::equipped_index(h.bucket);
            let worn = h.instance != 0 && index.is_some_and(|i| player_store::equipped_at(&profile, i) == h.instance);
            let rules = crate::tables::tables().items.get(&h.content);
            let can_equip = index.is_some() && h.bucket != SUBCLASS && h.instance != 0 && level >= crate::content::level_to_wear(h.content)
                && rules.is_some_and(|r| r.equippable() && (r.class == 3 || Some(r.class) == class));
            let element = self.element(h.instance);
            if let Some(r) = row(base, h.content, h.instance, h.quantity, element.as_deref(), Place { worn, vault: false, locked: h.locked, can_equip }) {
                if index.is_some() { &mut wear } else { &mut other }.push((hash, r));
            }
        }
        Ok(json!({"buckets": {"Invisible": [], "Item": by_bucket(other), "Equippable": by_bucket(wear)}, "currencies": self.currencies(&profile)}))
    }

    fn vault(&self, base: &Base) -> Value {
        let mut rows = Vec::new();
        for (bucket, hash) in VAULT {
            let Some((first, count, _)) = crate::vendor::bucket(bucket) else { continue };
            for (s, &(content, quantity)) in self.slots.range(first..first + count).filter(|(_, x)| x.0 != 0xFFFF) {
                let instance = self.instances.get(s).copied().unwrap_or(0);
                rows.extend(row(base, content, instance, quantity, self.element(instance).as_deref(), Place { vault: true, ..Place::default() }).map(|r| (hash, r)));
            }
        }
        json!({"buckets": by_bucket(rows)})
    }

    fn progression(&self, base: &Base, guardian: u64) -> Result<Value, String> {
        let (_, profile) = self.profile(guardian)?;
        let (mut rows, mut level) = (Vec::new(), progress(0, None, 0));
        for (index, (xp, ..)) in crate::progression::progressions(&profile) {
            let Some(hash) = crate::content::progression_hash(index) else { continue };
            let Some(def) = base.progressions.get(&hash) else { continue };
            let p = progress(hash, Some(def), xp);
            if index == crate::progression::CHARACTER_LEVEL_INDEX {
                level = p.clone();
            }
            rows.push(p);
        }
        Ok(json!({"progressions": rows, "baseCharacterLevel": level["level"], "levelProgression": level, "isPrestigeLevel": false,
                  "factionProgressionHash": 0, "percentToNextLevel": 0}))
    }

    /// Race and gender, from the character record or the card other players see.
    fn look(c: &Character) -> (u8, u8) {
        let (tag, payload) = match &c.character {
            Some(p) => ("0x80801954", p),
            None => match c.roster.iter().find(|r| r.name.starts_with("f0t1-")) {
                Some(r) => ("0x808017FD", &r.payload),
                None => return (0, 0),
            },
        };
        crate::vendor::decode_object(&crate::vendor::oracle_path(), tag, payload, "tim-card").ok()
            .and_then(|o| Some((*o.get(8)?, *o.get(9)?))).unwrap_or((0, 0))
    }

    fn account(&self, base: &Base, membership: &str) -> Result<Value, String> {
        let (mut out, mut coins) = (Vec::new(), None);
        for (g, c) in &self.guardians {
            let Ok((_, profile)) = self.profile(*g) else { continue };
            let Some(class) = player_store::guardian_class(Some(&profile)).filter(|c| usize::from(*c) < 3) else { continue };
            let (race, gender) = Self::look(c);
            let level = c.summary.as_ref().map_or(0, |m| m.level);
            let light = player_store::gear_light(&profile, |soid| self.element(soid)).unwrap_or(0);
            let worn = player_store::equipped_at(&profile, 12);
            let emblem = held(&profile).iter().find(|h| h.instance == worn && worn != 0).and_then(|h| crate::content::item_hash(h.content)).unwrap_or(0);
            let art = base.items.get(&emblem);
            let plays = *g == self.plays;
            out.push(json!({
                "characterBase": {
                    "membershipId": membership, "membershipType": 2, "characterId": format!("{g:#018x}"),
                    // The page marks the one played last as current: who plays now.
                    "dateLastPlayed": if plays { "2000-01-02T00:00:00Z" } else { "2000-01-01T00:00:00Z" },
                    "powerLevel": light, "classHash": base.classes.iter().find(|(_, x)| x.class_type == Some(class)).map_or(0, |(h, _)| *h),
                    "raceHash": base.races.iter().find(|(_, x)| x.race_type == Some(race)).map_or(0, |(h, _)| *h),
                    "genderHash": 0, "genderType": gender, "classType": class, "stats": {}},
                "levelProgression": progress(0, None, 0), "characterLevel": level, "baseCharacterLevel": level, "percentToNextLevel": 0,
                "isPrestigeLevel": false, "emblemHash": emblem, "emblemPath": art.and_then(|a| a.icon.as_deref()).unwrap_or(""),
                "backgroundPath": art.and_then(|a| a.secondary_icon.as_deref()).unwrap_or("")}));
            if plays || coins.is_none() {
                coins = Some(self.currencies(&profile));
            }
        }
        if out.is_empty() {
            return Err("No Guardian yet: play once first.".into());
        }
        Ok(json!({"membershipId": membership, "membershipType": 2, "characters": out,
                  "inventory": {"buckets": {"Invisible": [], "Item": [], "Currency": []}, "currencies": coins},
                  "grimoireScore": self.grimoire, "vendorReceipts": [], "versions": 0}))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn body(v: Value) -> Option<Value> {
        Some(v)
    }

    #[test]
    fn only_reading_moving_equipping_and_locking_is_answered() {
        let g = "0xd101000000099101";
        let ask = |path: &str, b: Option<Value>| answer_to(path, b.as_ref());
        let p = |rest: &str| format!("/D1/Platform/Destiny/{rest}");
        assert_eq!(ask(&p("2/Account/1/"), None), Some(Call::Account("1".into())));
        assert_eq!(ask(&p(&format!("2/Account/1/Character/{g}/Inventory/")), None), Some(Call::Inventory(0xD101_0000_0009_9101)));
        assert_eq!(ask(&p("2/MyAccount/Vault/"), None), Some(Call::Vault));
        let item = json!({"characterId": g, "itemId": "5", "transferToVault": true, "state": true, "itemIds": ["5", "6"]});
        assert_eq!(ask(&p("TransferItem/"), body(item.clone())), Some(Call::Transfer { guardian: 0xD101_0000_0009_9101, instance: 5, hash: 0, to_vault: true, quantity: 1 }));
        assert_eq!(ask(&p("EquipItem/"), body(item.clone())), Some(Call::Equip { guardian: 0xD101_0000_0009_9101, instances: vec![5], several: false }));
        assert_eq!(ask(&p("EquipItems/"), body(item.clone())), Some(Call::Equip { guardian: 0xD101_0000_0009_9101, instances: vec![5, 6], several: true }));
        assert_eq!(ask(&p("SetLockState/"), body(item.clone())), Some(Call::Lock { guardian: 0xD101_0000_0009_9101, instance: 5, on: true }));
        // Every way in of the item manager that gives (item_manager.py), and whatever else the service had.
        for path in ["/api/give", "/api/give-set", "/api/remove", "/api/currency", "/api/level", "/api/light", "/api/perks", "/api/talent", "/api/clan",
                     "/api/player-name", "/api/name", "/api/items", "/api/guardian", "/api/item-maker", "/api/names/fetch", "/index.html", "/mark.png",
                     "/icon/x.png", "/D1/Platform/", "/D1/Platform/Destiny/", "/D1/Platform/Destiny/GiveItem/", "/D1/Platform/Destiny/BuyItem/",
                     "/D1/Platform/Destiny/DeleteItem/", "/D1/Platform/Destiny/SetQuestTrackedState/", "/D1/Platform/User/GetCurrentBungieAccount/",
                     "/D1/Platform/Destiny/2/Account/1/Character/5/Give/", "/D1/Platform/Destiny/transferitem/"] {
            assert_eq!(ask(path, body(item.clone())), None, "POST {path}");
            assert_eq!(ask(path, None), None, "GET {path}");
        }
        assert_eq!(ask(&p("TransferItem/"), None), None, "a change is a POST");
        assert_eq!(ask(&p("2/MyAccount/Vault/"), body(item)), None);
    }

    #[test]
    fn what_is_badly_put_is_refused_before_anything_is_looked_up() {
        let g = "0xd101000000099101";
        for (what, b) in [
            ("TransferItem", json!({"itemId": "5", "transferToVault": true})),
            ("TransferItem", json!({"characterId": g, "itemId": 5, "transferToVault": true})),
            ("TransferItem", json!({"characterId": g, "itemId": "5"})),
            ("TransferItem", json!({"characterId": g, "itemId": "0", "itemReferenceHash": 7, "stackSize": 0, "transferToVault": true})),
            ("TransferItem", json!({"characterId": g, "itemId": "0", "itemReferenceHash": 7, "stackSize": -5, "transferToVault": true})),
            ("TransferItem", json!({"characterId": g, "itemId": "0", "itemReferenceHash": 7, "stackSize": 4_294_967_297u64, "transferToVault": true})),
            ("EquipItem", json!({"characterId": "../../x", "itemId": "5"})),
            ("EquipItems", json!({"characterId": g, "itemIds": vec!["5"; 21]})),
            ("EquipItems", json!({"characterId": g, "itemIds": ["5", null]})),
            ("SetLockState", json!({"characterId": g, "itemId": "5", "state": "yes"})),
            ("SetLockState", Value::Null),
        ] {
            assert_eq!(answer_to(&format!("/D1/Platform/Destiny/{what}/"), Some(&b)), Some(Call::Bad), "{what} {b}");
        }
    }

    #[test]
    fn only_a_page_of_the_same_local_port_may_ask() {
        let ok = |host: &str, origin: Option<&str>| {
            let mut h = HeaderMap::new();
            h.insert(header::HOST, host.parse().unwrap());
            origin.map(|o| h.insert(header::ORIGIN, o.parse().unwrap()));
            local_page(&h)
        };
        assert!(ok("127.0.0.1:8778", None) && ok("localhost:8778", Some("http://localhost:8778")) && ok("127.0.0.1:1", Some("http://localhost:1")));
        for (host, origin) in [("evil.example:8778", None), ("127.0.0.1", None), ("127.0.0.1:8778.evil.example", None), ("127.0.0.1:+80", None),
                               ("127.0.0.1:8778", Some("http://127.0.0.1:9000")), ("127.0.0.1:8778", Some("https://evil.example")), ("127.0.0.1:8778", Some("null"))] {
            assert!(!ok(host, origin), "{host} {origin:?}");
        }
        assert!(!local_page(&HeaderMap::new()));
    }

    #[test]
    fn the_page_serves_its_own_folder_only() {
        let d = std::env::temp_dir().join(format!("d1-tim-page-{}", std::process::id()));
        std::fs::create_dir_all(d.join("static")).unwrap();
        std::fs::write(d.join("index.html"), "x").unwrap();
        std::fs::write(d.join("static/a.js"), "x").unwrap();
        assert_eq!(page_file(&d, "/tim/static/a.js"), Some(d.join("static/a.js")));
        assert_eq!(page_file(&d, "/tim/1/d1/inventory"), Some(d.join("index.html")), "a route of the page");
        for bad in ["/tim/../x", "/tim/static/../../x.js", "/tim/.hidden", "/tim/%2e%2e/x", "/tim/none.js", "/etc/passwd", "/timx"] {
            assert_eq!(page_file(&d, bad), None, "{bad}");
        }
        std::fs::remove_dir_all(&d).unwrap();
        assert_eq!(picture("/icon/0a-1.jpg"), Some("0a-1.jpg"));
        for bad in ["/icon/../seat.jpg", "/icon/a/b.jpg", "/icon/.x.png", "/icon/x.tsv", "/icon/%2e.png", "/icons/a.png"] {
            assert_eq!(picture(bad), None, "{bad}");
        }
        assert_eq!(names_file("/data/d1/manifests/d1-manifest-strings-de.json"), Some("d1-manifest-strings-en.json.gz"));
        assert_eq!(names_file("/data/d1/manifests/d1-manifest-../../x.json"), None);
    }

    /// One request on a connection that begins with `line`: the answer's first line and body, empty when it was closed.
    async fn ask(at: SocketAddr, line: &str, request: &str) -> String {
        use tokio::io::{AsyncReadExt, AsyncWriteExt};
        let mut s = tokio::net::TcpStream::connect(at).await.unwrap();
        let _ = s.write_all(format!("{line}{request}").as_bytes()).await;
        let mut out = Vec::new();
        let _ = s.read_to_end(&mut out).await;
        String::from_utf8_lossy(&out).into_owned()
    }

    #[tokio::test]
    async fn a_connection_the_relay_did_not_vouch_for_gets_nothing() {
        let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
        let at = listener.local_addr().unwrap();
        let app = router(Arc::new(Tim::new(PathBuf::new(), PathBuf::new())));
        tokio::spawn(async move { axum::serve(seat_listener(listener, "right".into()), app.into_make_service_with_connect_info::<Seated>()).await });
        let get = |path: &str, more: &str| format!("GET {path} HTTP/1.1\r\nHost: 127.0.0.1:8778\r\nConnection: close\r\n{more}\r\n");
        let post = |path: &str, b: &str| format!("POST {path} HTTP/1.1\r\nHost: 127.0.0.1:8778\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: {}\r\n\r\n{b}", b.len());
        let account = get("/D1/Platform/Destiny/2/Account/1/", "");
        assert_eq!(ask(at, "", &account).await, "", "no line");
        for line in ["{\"name\":\"bob\"}\n", "{\"name\":\"bob\",\"secret\":\"wrong\"}\n", "{\"name\":\"bob\",\"secret\":null}\n"] {
            let got = ask(at, line, &account).await;
            assert!(got.starts_with("HTTP/1.1 403"), "{line}: {got}");
        }
        let bob = "{\"name\":\"bob\",\"secret\":\"right\"}\n";
        let got = ask(at, bob, &account).await;
        assert!(got.starts_with("HTTP/1.1 200") && got.contains("isn't in the game yet"), "{got}");
        assert!(ask(at, bob, &get("/", "")).await.contains("location: /tim/"));
        for path in ["/api/give", "/api/items", "/index.html", "/D1/Platform/Destiny/BuyItem/"] {
            assert!(ask(at, bob, &post(path, "{}")).await.starts_with("HTTP/1.1 404"), "POST {path}");
            assert!(ask(at, bob, &get(path, "")).await.starts_with("HTTP/1.1 404"), "GET {path}");
        }
        assert!(ask(at, bob, &get("/D1/Platform/Destiny/2/Account/1/", "Origin: http://127.0.0.1:1\r\n")).await.starts_with("HTTP/1.1 403"));
        let big = format!("{{\"x\":\"{}\"}}", "a".repeat(BODY_MAX));
        assert!(ask(at, bob, &post("/D1/Platform/Destiny/EquipItem/", &big)).await.starts_with("HTTP/1.1 413"));
        // And not without end: the next one's own calls are not held up by it.
        let mut refused = false;
        for _ in 0..80 {
            refused |= ask(at, bob, &account).await.starts_with("HTTP/1.1 429");
        }
        assert!(refused);
        assert!(ask(at, &bob.replace("bob", "ann"), &account).await.starts_with("HTTP/1.1 200"));
    }

    /// What the page reads, from one player's record; another player's Guardian is not in it.
    #[test]
    fn a_player_sees_their_own_and_nobody_elses() {
        use crate::player_store::{Sources, Store, TEST_STORE};
        let id = |n: u64| Identity { account: 0xD101_0000_0000_1001 + (n << 12), character: 0xD101_0000_0000_1101 + (n << 12), profile: 0xD101_0000_0000_1201 + (n << 12) };
        let gun = crate::content::item_index(crate::content::item_hash(3598).unwrap()).unwrap();
        let of = |n: u64| {
            let mut s = Store::in_memory(id(n), &Sources::default());
            let mut p = vec![0u8; 29_560];
            for slot in 0..340u16 {
                p[PROFILE_SLOTS + 32 * usize::from(slot)..][..2].copy_from_slice(&[0xFF, 0xFF]);
            }
            crate::vendor::write_slot(&mut p, 93, gun, 0x500 + n, 0);
            p[0x2B80 + 48..0x2B80 + 56].copy_from_slice(&(0x500 + n).to_le_bytes());
            let c = s.record.characters.entry(format!("{:#018x}", id(n).character)).or_default();
            (c.created, c.profile_object) = (true, Some(p));
            s.record.account.slots.insert(200, (gun, 0));
            s.record.account.slot_instances.insert(200, 0x600 + n);
            &*Box::leak(Box::new(Mutex::new(s)))
        };
        let (ann, bob) = (of(1), of(2));
        let tim = Tim::new(PathBuf::new(), PathBuf::new());
        let _ = tim.base.set(Base::default());
        TEST_STORE.with(|t| t.set(Some(ann)));
        let mine = run(&tim, id(1), Call::Inventory(id(1).character)).to_string() + &run(&tim, id(1), Call::Vault).to_string();
        let theirs = [Call::Inventory(id(2).character), Call::Progression(id(2).character),
                      Call::Lock { guardian: id(2).character, instance: 0x502, on: true }, Call::Equip { guardian: id(2).character, instances: vec![0x502], several: false },
                      Call::Transfer { guardian: id(2).character, instance: 0x602, hash: 0, to_vault: false, quantity: 1 },
                      Call::Transfer { guardian: id(1).character, instance: 0x602, hash: 0, to_vault: false, quantity: 1 }].map(|c| run(&tim, id(1), c));
        TEST_STORE.with(|t| t.set(None));
        assert!(mine.contains("\"1281\"") && mine.contains("\"1537\""), "{mine}");
        assert!(!mine.contains("\"1282\"") && !mine.contains("\"1538\""), "{mine}");
        for t in theirs {
            assert!(t["ErrorCode"] != 1 && t.get("Response").is_none(), "{t}");
        }
        assert_eq!(bob.lock().unwrap().record.account.slot_instances[&200], 0x602);
    }
}
