//! SPDX-License-Identifier: GPL-2.0-or-later
//!
//! The HTTP surface: every route item_manager.py's Handler answers, with the same status codes,
//! bodies and headers. The State (and its in-process oracle) is !Sync, so it lives on one actor
//! thread that owns it — the same serialization Python's global LOCK gave the codec calls. Axum
//! handlers only forward (method, target, headers, body) and await the reply.

use std::collections::BTreeMap;
use std::path::PathBuf;
use std::sync::mpsc;

use axum::body::Body;
use axum::extract::{Request as AxumRequest, State as AxumState};
use axum::http::{HeaderName, HeaderValue, Response, StatusCode};
use axum::routing::any;
use axum::Router;
use serde_json::{json, Value};
use tokio::sync::oneshot;

use crate::actions;
use crate::error::{BadRequest, Fail};
use crate::platform;
use crate::state::State;
use crate::tables;

pub const MAX_BODY: usize = 256 * 1024;
const HOSTED_DISABLED: [&str; 4] = ["names-download", "icons", "player-name", "clan"];
const NOT_AVAILABLE: &str = "not available on Our servers";
const TIM_CSP: &str = "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; font-src 'self' data:; connect-src 'self' data:; worker-src 'self' blob:; object-src 'none'; base-uri 'self'; form-action 'self'; frame-ancestors 'none'";

const INDEX_HTML: &[u8] = include_bytes!("../../../../../tools/item_manager/index.html");
const MARK_PNG: &[u8] = include_bytes!("../../../../../tools/item_manager/mark.png");

// ── the actor channel ────────────────────────────────────────────────────────────────────────
#[derive(Clone)]
pub struct App {
    tx: mpsc::Sender<Msg>,
}

pub struct Msg {
    /// "GET", "POST", ..., or "__warm" / "__watch" for the background jobs.
    method: String,
    /// path with query, exactly as the request target had it
    target: String,
    headers: Vec<(String, String)>,
    body: Vec<u8>,
    reply: oneshot::Sender<Resp>,
}

pub struct Resp {
    pub status: u16,
    pub headers: Vec<(String, String)>,
    pub body: Vec<u8>,
}

impl Resp {
    /// `_send`: Content-Type, Content-Length (axum adds it), Cache-Control: no-store, then extras.
    fn send(status: u16, body: &Value, kind: &str, extra: &[(&str, &str)]) -> Self {
        let data = crate::jsonfmt::dumps(body);
        Self::raw(status, kind, &data, extra)
    }

    fn raw(status: u16, kind: &str, data: &[u8], extra: &[(&str, &str)]) -> Self {
        let mut headers = vec![
            ("Content-Type".to_string(), kind.to_string()),
            ("Cache-Control".to_string(), "no-store".to_string()),
        ];
        headers.extend(extra.iter().map(|(k, v)| (k.to_string(), v.to_string())));
        Self { status, headers, body: data.to_vec() }
    }

    fn json(status: u16, body: &Value) -> Self {
        Self::send(status, body, "application/json", &[])
    }
}

impl App {
    /// warm(): the first read of the Guardian decodes every item once.
    pub fn warm(&self) {
        self.job("__warm");
    }

    /// watch(): a saved clan reaches the Guardian once the servers are stopped (5 s loop, caller's).
    pub fn watch_clan(&self) {
        self.job("__watch");
    }

    /// The first-start jobs, queued ahead of every request so the port listens while they run.
    pub fn init_ensure_names(&self) {
        self.job("__init-ensure-names");
    }

    pub fn init_reload(&self) {
        self.job("__init-reload");
    }

    fn job(&self, method: &str) {
        let (reply, _rx) = oneshot::channel();
        let _ = self.tx.send(Msg {
            method: method.to_string(),
            target: String::new(),
            headers: Vec::new(),
            body: Vec::new(),
            reply,
        });
    }
}

/// The two ends of the actor channel. The State is !Send (the codec's Unicorn state and the
/// Rc-shared manifest), so it never leaves the thread that created it: `actor` runs the request
/// loop on the caller's thread while axum forwards on a runtime thread.
pub fn channel() -> (App, mpsc::Receiver<Msg>) {
    let (tx, rx) = mpsc::channel::<Msg>();
    (App { tx }, rx)
}

/// The actor loop: owns the State and answers every request, one at a time — the same
/// serialization Python's global LOCK gave the codec calls. Runs until the channel closes.
pub fn actor(mut state: State, rx: mpsc::Receiver<Msg>) {
    while let Ok(msg) = rx.recv() {
        // A panic in one request must not kill the actor (the Python's per-request
        // `except Exception` answered 500 and kept serving).
        let resp = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| route(&mut state, &msg)))
            .unwrap_or_else(|_| Resp::json(500, &json!({"ok": false, "error": "internal error"})));
        let _ = msg.reply.send(resp);
    }
}

// ── axum glue ────────────────────────────────────────────────────────────────────────────────
async fn handle(AxumState(app): AxumState<App>, req: AxumRequest) -> Response<Body> {
    let (parts, body) = req.into_parts();
    let method = parts.method.to_string();
    let target = parts
        .uri
        .path_and_query()
        .map(|pq| pq.as_str().to_string())
        .unwrap_or_else(|| parts.uri.path().to_string());
    let headers: Vec<(String, String)> = parts
        .headers
        .iter()
        .map(|(k, v)| (k.as_str().to_lowercase(), v.to_str().unwrap_or("").to_string()))
        .collect();
    // Only POST has a body the routes read; everything else is answered without it, as the
    // Python reads no body either. The cap is the Python's drain bound.
    let body = if method == "POST" {
        match axum::body::to_bytes(body, 4 * MAX_BODY).await {
            Ok(b) => b.to_vec(),
            Err(_) => Vec::new(), // the Content-Length check answers 413 before the body matters
        }
    } else {
        Vec::new()
    };
    let (reply_tx, reply_rx) = oneshot::channel();
    let msg = Msg { method, target, headers, body, reply: reply_tx };
    if app.tx.send(msg).is_err() {
        return Response::builder()
            .status(StatusCode::INTERNAL_SERVER_ERROR)
            .body(Body::from(r#"{"ok":false,"error":"internal error"}"#))
            .unwrap();
    }
    match reply_rx.await {
        Ok(resp) => {
            let mut b = Response::builder().status(resp.status);
            for (k, v) in resp.headers {
                if let (Ok(name), Ok(val)) = (
                    HeaderName::try_from(&k),
                    HeaderValue::try_from(&v),
                ) {
                    b = b.header(name, val);
                }
            }
            b.body(Body::from(resp.body)).unwrap_or_else(|_| {
                Response::builder().status(500).body(Body::empty()).unwrap()
            })
        }
        Err(_) => Response::builder().status(500).body(Body::empty()).unwrap(),
    }
}

pub async fn serve(app: App, listener: tokio::net::TcpListener) {
    let router = Router::new().fallback(any(handle)).with_state(app);
    let _ = axum::serve(listener, router).await;
}

// ── request routing (do_GET / do_POST and helpers) ───────────────────────────────────────────
struct Req<'a> {
    method: &'a str,
    target: &'a str,
    headers: &'a [(String, String)],
    body: &'a [u8],
}

impl<'a> Req<'a> {
    fn header(&self, name: &str) -> Option<&'a str> {
        self.headers.iter().find(|(k, _)| k == name).map(|(_, v)| v.as_str())
    }
    fn header_all(&self, name: &str) -> Vec<&'a str> {
        self.headers.iter().filter(|(k, _)| k == name).map(|(_, v)| v.as_str()).collect()
    }
}

fn route(state: &mut State, msg: &Msg) -> Resp {
    match msg.method.as_str() {
        "__warm" => {
            let _ = state.guardian();
            return Resp { status: 200, headers: vec![], body: vec![] };
        }
        "__watch" => {
            state.watch_clan();
            return Resp { status: 200, headers: vec![], body: vec![] };
        }
        // First-start work, queued before the listener accepts so the port answers while the
        // downloads and the catalog build run (the Python tool loads all of this before it
        // binds). A reload failure exits the way the synchronous start did.
        "__init-ensure-names" => {
            state.ensure_names();
            return Resp { status: 200, headers: vec![], body: vec![] };
        }
        "__init-reload" => match state.reload_items() {
            Ok(loaded) => {
                println!(
                    "{} items, {} named",
                    loaded.get("items").and_then(|x| x.as_u64()).unwrap_or(0),
                    loaded.get("named").and_then(|x| x.as_u64()).unwrap_or(0)
                );
                return Resp { status: 200, headers: vec![], body: vec![] };
            }
            Err(e) => {
                eprintln!("D1 item manager: {e}");
                std::process::exit(1);
            }
        },
        _ => {}
    }
    let req = Req {
        method: &msg.method,
        target: &msg.target,
        headers: &msg.headers,
        body: &msg.body,
    };
    match msg.method.as_str() {
        "GET" => get(state, &req),
        "POST" => post(state, &req),
        "PUT" | "PATCH" | "DELETE" => refuse_method(state, &req),
        // BaseHTTPRequestHandler: a method with no do_* gets send_error(501).
        other => unsupported(other),
    }
}

/// send_error(501, "Unsupported method (%r)"): the stock HTML error page.
fn unsupported(method: &str) -> Resp {
    let message = format!("Unsupported method ('{method}')");
    let body = format!(
        "<!DOCTYPE HTML>\n<html lang=\"en\">\n    <head>\n        <meta charset=\"utf-8\">\n        <title>Error response</title>\n    </head>\n    <body>\n        <h1>Error response</h1>\n        <p>Error code: 501</p>\n        <p>Message: {message}.</p>\n        <p>Error code explanation: 501 - Server does not support this operation.</p>\n    </body>\n</html>\n"
    );
    Resp {
        status: 501,
        headers: vec![
            ("Content-Type".into(), "text/html;charset=utf-8".into()),
            ("Connection".into(), "close".into()),
        ],
        body: body.into_bytes(),
    }
}

/// `_local_host_port`: the port of a Host value that is exactly 127.0.0.1:<port> or
/// localhost:<port> (port 1-65535, no leading zero), else None.
fn local_host_port(host: &str) -> Option<u16> {
    let (name, port) = host.split_once(':')?;
    if name != "127.0.0.1" && name != "localhost" {
        return None;
    }
    let digits = port.as_bytes();
    if digits.is_empty() || digits.len() > 5 || digits[0] == b'0' {
        return None;
    }
    if !digits.iter().all(|b| b.is_ascii_digit()) {
        return None;
    }
    port.parse().ok()
}

impl State {
    /// Handler._local
    fn local(&self, req: &Req) -> bool {
        let host = req.header("host").unwrap_or("");
        if self.hosted {
            return local_host_port(host).is_some();
        }
        host == format!("127.0.0.1:{}", self.port) || host == format!("localhost:{}", self.port)
    }

    /// Handler._origin_ok
    fn origin_ok(&self, req: &Req) -> bool {
        let origin = req.header("origin").unwrap_or("");
        if origin.is_empty() {
            return true;
        }
        if self.hosted {
            let port = local_host_port(req.header("host").unwrap_or(""));
            return port
                .map(|p| origin == format!("http://127.0.0.1:{p}") || origin == format!("http://localhost:{p}"))
                .unwrap_or(false);
        }
        origin == format!("http://127.0.0.1:{}", self.port)
            || origin == format!("http://localhost:{}", self.port)
    }
}

/// `_fail`: an error nobody planned for.
fn fail(state: &State, method: &str, target: &str, e: &Fail, plain_post: bool) -> Resp {
    if state.hosted {
        let path = target.split('?').next().unwrap_or(target);
        eprintln!("item manager: {method} {path}: {e}");
        return Resp::json(500, &json!({"ok": false, "error": "internal error"}));
    }
    let body = if plain_post {
        json!({"ok": false, "error": format!("{e}")})
    } else {
        json!({"error": format!("{e}")})
    };
    Resp::json(500, &body)
}

// ── GET ─────────────────────────────────────────────────────────────────────────────────────
fn get(state: &mut State, req: &Req) -> Resp {
    if !state.local(req) {
        return Resp::json(403, &json!({"error": "local only"}));
    }
    let path = req.target;
    let result: Result<Resp, Fail> = (|| {
        if path == "/" || path == "/index.html" {
            return Ok(Resp::raw(200, "text/html; charset=utf-8", INDEX_HTML, &[]));
        }
        if path == "/mark.png" {
            return Ok(Resp::raw(200, "image/png", MARK_PNG, &[]));
        }
        if path.starts_with("/icon/") {
            if state.hosted {
                return Ok(Resp::json(403, &json!({"ok": false, "error": NOT_AVAILABLE})));
            }
            // os.path.basename: the last component after '/' or '\', query included. The name
            // is checked before it touches the filesystem: on Windows a drive-prefixed or
            // otherwise odd component must never reach Path::join (the Python's ICON_NAME
            // check inside lazy_icon runs too late for the is_file() probe).
            let name = path.rsplit(['/', '\\']).next().unwrap_or(path);
            if !actions::icon_name_ok(name) {
                return Ok(Resp::json(404, &json!({"error": "no icon"})));
            }
            let icon_path = state.icons.join(name);
            if !icon_path.is_file() && !actions::lazy_icon(state, name) {
                return Ok(Resp::json(404, &json!({"error": "no icon"})));
            }
            let data = std::fs::read(&icon_path).unwrap_or_default();
            let kind = if name.ends_with(".png") { "image/png" } else { "image/jpeg" };
            return Ok(Resp::raw(200, kind, &data, &[]));
        }
        if let Some((file, kind, extra)) = tim_file(state, path) {
            if file.is_file() {
                let data = std::fs::read(&file).unwrap_or_default();
                return Ok(Resp::raw(200, kind, &data, &extra));
            }
        }
        if path == "/tim" || path == "/tim/" {
            // not built here: this page does the same
            return Ok(Resp::raw(302, "text/plain", b"", &[("Location", "/")]));
        }
        if platform::handles(path) {
            let out = platform::get(state, path);
            return Ok(Resp::json(200, &out));
        }
        if path == "/api/items" {
            return send_items(state, req);
        }
        if path == "/api/guardian" {
            let out = state.guardian()?;
            return Ok(Resp::json(200, &out));
        }
        if path.starts_with("/api/talents?slot=") {
            // int(self.path.split("=", 1)[1]): the text after the first '=' of the whole path.
            let slot_text = path.split_once('=').map(|(_, v)| v).unwrap_or("");
            let slot = py_int_str(slot_text).ok_or_else(|| {
                if state.hosted {
                    Fail::Refused(crate::error::Refused::new("no such slot"))
                } else {
                    Fail::Other(anyhow::anyhow!(
                        "ValueError: invalid literal for int() with base 10: '{slot_text}'"
                    ))
                }
            })?;
            let out = state.talent_grid(slot)?;
            return Ok(Resp::json(200, &out));
        }
        if path == "/api/status" {
            let maker = !state.hosted
                && state
                    .repo
                    .as_ref()
                    .map(|r| r.join("lab/item-maker/item_maker.py").is_file())
                    .unwrap_or(false);
            let out = json!({
                "names": state.names,
                "message": state.names_message,
                "items": state.items.len(),
                "hosted": state.hosted,
                "tim": tim_file(state, "/tim/").is_some(),
                "maker": maker,
                "disabled": if state.hosted { HOSTED_DISABLED.to_vec() } else { Vec::<&str>::new() },
            });
            return Ok(Resp::json(200, &out));
        }
        if path == "/api/guardians" {
            let out = state.saved_guardians()?;
            return Ok(Resp::json(200, &out));
        }
        if path == "/api/characters" {
            let out = state.characters()?;
            return Ok(Resp::json(200, &out));
        }
        Ok(Resp::json(404, &json!({"error": "not found"})))
    })();
    match result {
        Ok(r) => r,
        Err(Fail::Refused(e)) => {
            let running = state.responder_running();
            Resp::json(200, &json!({"error": state.say(&e.to_string()), "running": running}))
        }
        Err(e) => fail(state, "GET", path, &e, false),
    }
}

/// `_send_items`: the catalog, gzipped when the hosted client asks for it.
fn send_items(state: &mut State, req: &Req) -> Result<Resp, Fail> {
    if state.hosted {
        let vary = [("Vary", "Accept-Encoding")];
        match items_encoding(req) {
            Some("gzip") => {
                return Ok(Resp::raw(
                    200,
                    "application/json",
                    &state.items_gzip.clone(),
                    &[("Vary", "Accept-Encoding"), ("Content-Encoding", "gzip")],
                ))
            }
            Some("identity") => {
                return Ok(Resp::raw(
                    200,
                    "application/json",
                    &state.items_json.clone(),
                    &vary,
                ))
            }
            _ => return Ok(Resp::raw(406, "application/json", b"", &vary)),
        }
    }
    Ok(Resp::raw(200, "application/json", &state.items_json.clone(), &[]))
}

/// The `q=` parameter of an Accept-Encoding entry, compiled once (this runs per header field).
static Q_VALUE: std::sync::LazyLock<regex::Regex> = std::sync::LazyLock::new(|| {
    regex::Regex::new(r"^q\s*=\s*(0(?:\.[0-9]{0,3})?|1(?:\.0{0,3})?)$").unwrap()
});

/// `_items_encoding`: prefer gzip over the relay when offered.
fn items_encoding(req: &Req) -> Option<&'static str> {
    let mut weights: BTreeMap<String, f64> = BTreeMap::new();
    for field in req.header_all("accept-encoding") {
        for entry in field.to_lowercase().split(',') {
            let (coding, param) = match entry.split_once(';') {
                Some((c, p)) => (c.trim(), Some(p.trim())),
                None => (entry.trim(), None),
            };
            let coding = if coding == "x-gzip" { "gzip" } else { coding };
            if !matches!(coding, "gzip" | "identity" | "*") {
                continue;
            }
            let mut quality = 1.0f64;
            if let Some(p) = param {
                quality = Q_VALUE.captures(p).and_then(|c| c[1].parse::<f64>().ok()).unwrap_or(0.0);
            }
            let prev = weights.get(coding).copied().unwrap_or(1.0);
            weights.insert(coding.to_string(), quality.min(prev));
        }
    }
    let compressed = weights.get("gzip").copied().or_else(|| weights.get("*").copied()).unwrap_or(0.0);
    if compressed != 0.0 && compressed >= weights.get("identity").copied().unwrap_or(0.0) {
        return Some("gzip");
    }
    let ident = weights.get("identity").copied().or_else(|| weights.get("*").copied()).unwrap_or(1.0);
    if ident != 0.0 {
        return Some("identity");
    }
    None
}

/// A /tim/ page file or the definitions it asks for: (file, content type, extra headers).
type TimFile = (PathBuf, &'static str, Vec<(&'static str, &'static str)>);

/// `tim_file`: (file, content type, extra headers) for a /tim/ page file or the definitions it
/// asks for, or None.
fn tim_file(state: &State, path: &str) -> Option<TimFile> {
    let path = path.split('?').next().unwrap_or(path);
    let manifest_re =
        regex::Regex::new(r"^/data/d1/manifests/d1-manifest-(base|strings-[a-z-]{2,5})\.json$").unwrap();
    if let Some(m) = manifest_re.captures(path) {
        if state.tim_dir.is_dir() {
            // the English strings stand in for the languages that are not downloaded
            let name = if &m[1] == "base" { "base" } else { "strings-en" };
            return Some((
                state.manifest_dir.join(format!("d1-manifest-{name}.json.gz")),
                "application/json",
                vec![("Content-Encoding", "gzip")],
            ));
        }
    }
    if !(path == "/tim" || path.starts_with("/tim/")) || !state.tim_dir.join("index.html").is_file() {
        return None;
    }
    let parts: Vec<&str> = path[4..].split('/').filter(|p| !p.is_empty()).collect();
    let part_re = regex::Regex::new(r"^[A-Za-z0-9_][A-Za-z0-9_.\-]*$").unwrap();
    if parts.iter().any(|p| !part_re.is_match(p)) {
        return None;
    }
    let mut file = state.tim_dir.clone();
    for p in &parts {
        file = file.join(p);
    }
    if !file.is_file() {
        if let Some(last) = parts.last() {
            if last.contains('.') {
                return None;
            }
        }
        file = state.tim_dir.join("index.html"); // the page's own routes
    }
    let ext = file.extension().and_then(|e| e.to_str()).unwrap_or("").to_lowercase();
    let kind = match ext.as_str() {
        "html" => "text/html; charset=utf-8",
        "js" => "text/javascript; charset=utf-8",
        "css" => "text/css; charset=utf-8",
        "json" => "application/json",
        "txt" => "text/plain; charset=utf-8",
        "wasm" => "application/wasm",
        "svg" => "image/svg+xml",
        "png" => "image/png",
        "jpg" | "jpeg" => "image/jpeg",
        "ico" => "image/x-icon",
        "woff" => "font/woff",
        "woff2" => "font/woff2",
        _ => "application/octet-stream",
    };
    Some((file, kind, vec![("Content-Security-Policy", TIM_CSP)]))
}

// ── POST ────────────────────────────────────────────────────────────────────────────────────
fn refuse_method(state: &State, req: &Req) -> Resp {
    // PUT, PATCH, DELETE: nothing here changes state that way. Hosted: the same Host and Origin
    // checks first.
    if state.hosted {
        if !state.local(req) || !state.origin_ok(req) {
            return Resp::json(403, &json!({"error": "local only"}));
        }
        return Resp::json(405, &json!({"ok": false, "error": "method not allowed"}));
    }
    unsupported(req.method)
}

fn post(state: &mut State, req: &Req) -> Resp {
    if !state.local(req) || !state.origin_ok(req) {
        return Resp::json(403, &json!({"error": "local only"}));
    }
    if state.hosted {
        let ct = req.header("content-type").unwrap_or("");
        if ct.split(';').next().unwrap_or("").trim().to_lowercase() != "application/json" {
            return Resp::json(415, &json!({"ok": false, "error": "unsupported media type"}));
        }
    }
    let cl = req.header("content-length").unwrap_or("0");
    // Python's int() is unbounded: a huge length is a 413, not a parse error.
    let size: i64 = match cl.trim().parse::<i64>() {
        Ok(v) => v,
        Err(_) => {
            let t = cl.trim();
            let digits = t.strip_prefix('+').or_else(|| t.strip_prefix('-')).unwrap_or(t);
            if !digits.is_empty() && digits.chars().all(|c| c.is_ascii_digit()) {
                i64::MAX
            } else {
                return Resp::json(400, &json!({"ok": false, "error": "bad Content-Length"}));
            }
        }
    };
    if size < 0 {
        return Resp::json(400, &json!({"ok": false, "error": "bad Content-Length"}));
    }
    if size as usize > MAX_BODY {
        return Resp::json(413, &json!({"ok": false, "error": "request too large"}));
    }
    // raw = the bytes the Python's rfile.read(size) would give: none without Content-Length.
    let raw: &[u8] = if req.header("content-length").is_some() {
        req.body
    } else {
        b""
    };
    if state.hosted
        && matches!(
            req.target,
            "/api/names/fetch" | "/api/player-name" | "/api/name" | "/api/item-maker"
        )
    {
        return Resp::json(403, &json!({"ok": false, "error": NOT_AVAILABLE}));
    }
    let body: Value = match serde_json::from_slice(raw) {
        Ok(v) => v,
        Err(_) => return Resp::json(400, &json!({"ok": false, "error": "bad request"})),
    };
    let result: Result<Option<Value>, Fail> = if platform::handles(req.target) {
        Ok(Some(platform::post(state, req.target, &body)))
    } else {
        route_post(state, req.target, &body)
    };
    match result {
        Ok(Some(out)) => Resp::json(200, &out),
        Ok(None) => Resp::json(404, &json!({"error": "not found"})),
        Err(Fail::Refused(e)) => {
            Resp::json(200, &json!({"ok": false, "error": state.say(&e.to_string())}))
        }
        Err(Fail::BadRequest(e)) => Resp::json(400, &json!({"ok": false, "error": e.0})),
        Err(Fail::Busy(e)) => Resp::json(503, &json!({"ok": false, "error": e.0})),
        Err(e) => fail(state, "POST", req.target, &e, true),
    }
}

/// `_route`: the answer for one POST, or None for a path that is not a route.
fn route_post(state: &mut State, path: &str, body: &Value) -> Result<Option<Value>, Fail> {
    validate_post(path, body)?;
    match path {
        "/api/give" => {
            let level = py_int(body.get("level")).unwrap_or(60).clamp(1, tables::MAX_LIGHT_LEVEL);
            let content = py_int(body.get("content")).unwrap_or(0);
            let quantity = py_int(body.get("quantity")).unwrap_or(1);
            let h = u32::try_from(content)
                .ok()
                .and_then(|c| state.items.get(&c))
                .map(|d| d.hash.clone())
                .unwrap_or_default();
            let item = format!("content:{content}{}", if h.is_empty() { String::new() } else { format!(" hash:{h}") });
            if let Ok(c) = u32::try_from(content) {
                state
                    .audited("give", item, |s| s.give(c, quantity, level as i32))
                    .map(Some)
            } else {
                // int(body["content"]) is exact in Python; give() checks the quantity first,
                // then the table lookup misses.
                state
                    .audited("give", item, |_s| {
                        if !(1..=crate::actions::MAX_GIVE_QUANTITY).contains(&quantity) {
                            return Err(crate::error::Refused::new(format!(
                                "quantity must be between 1 and {}",
                                crate::actions::MAX_GIVE_QUANTITY
                            ))
                            .into());
                        }
                        Err(crate::error::Refused::new(format!(
                            "item {content} is not in the item table"
                        ))
                        .into())
                    })
                    .map(Some)
            }
        }
        "/api/remove" => {
            let slot = py_int(body.get("slot")).unwrap_or(0);
            let item = state.audit_slot_item(slot);
            let slot_us = usize::try_from(slot).unwrap_or(usize::MAX);
            state.audited("delete", item, |s| s.remove(slot_us)).map(Some)
        }
        "/api/talent" => {
            let slot = py_int(body.get("slot")).unwrap_or(0);
            let node = py_int(body.get("node")).unwrap_or(0);
            state.choose_talent(slot, node).map(Some)
        }
        "/api/equip" => {
            let slot = py_int(body.get("slot")).unwrap_or(0);
            let item = state.audit_slot_item(slot);
            let slot_us = usize::try_from(slot).unwrap_or(usize::MAX);
            state.audited("equip", item, |s| s.equip(slot_us)).map(Some)
        }
        "/api/keep" => state.keep().map(Some),
        "/api/guardians/restore" => state.choose_saved_guardian(body.get("file")).map(Some),
        "/api/select" => {
            let key = state.select_key(body.get("key"))?;
            Ok(Some(json!({"ok": true, "selected": key})))
        }
        "/api/names/fetch" => {
            if !state.ensure_names() {
                let msg = if state.names_message.is_empty() {
                    "the download did not finish".to_string()
                } else {
                    state.names_message.clone()
                };
                return Ok(Some(json!({"ok": false, "error": msg})));
            }
            let got = state.reload_items()?;
            let mut out = got.clone();
            out["ok"] = json!(true);
            out["message"] = json!(format!(
                "{} items named. Reloading...",
                got.get("named").and_then(|x| x.as_u64()).unwrap_or(0)
            ));
            Ok(Some(out))
        }
        "/api/player-name" => state.set_player_name(body.get("name").and_then(|v| v.as_str())).map(Some),
        "/api/name" => state
            .set_name(
                body.get("name").and_then(|v| v.as_str()),
                body.get("clan").and_then(|v| v.as_str()),
            )
            .map(Some),
        "/api/xp" => {
            let kind = body.get("kind").and_then(|v| v.as_str()).unwrap_or("");
            let value = py_int(body.get("value")).unwrap_or(0);
            state.set_xp(kind, value).map(Some)
        }
        "/api/item-maker" => state.open_item_maker().map(Some),
        _ => Ok(None),
    }
}

/// `int(value)` of the Python on an already-validated field: a JSON int, or a string int() takes.
fn py_int(v: Option<&Value>) -> Option<i64> {
    match v? {
        Value::Number(n) => n
            .as_i64()
            .or_else(|| n.as_u64().map(|u| i64::try_from(u).unwrap_or(i64::MAX))),
        Value::String(s) => py_int_str(s),
        _ => None,
    }
}

/// Python int(str, 10): whitespace, sign, digits with single underscores between digits.
fn py_int_str(s: &str) -> Option<i64> {
    let t = s.trim();
    let (neg, t) = match t.strip_prefix('-') {
        Some(r) => (true, r),
        None => (false, t.strip_prefix('+').unwrap_or(t)),
    };
    if t.is_empty() {
        return None;
    }
    let mut digits = String::new();
    let mut prev_us = true; // a leading underscore is refused
    for c in t.chars() {
        if c == '_' {
            if prev_us {
                return None;
            }
            prev_us = true;
        } else if c.is_ascii_digit() {
            digits.push(c);
            prev_us = false;
        } else {
            return None;
        }
    }
    if prev_us {
        return None; // a trailing underscore
    }
    // Python ints are unbounded: an out-of-range literal still validates and takes the
    // "not in the item table" path; saturating keeps the same refusal.
    let v = digits.parse::<i64>().unwrap_or(if neg { i64::MIN } else { i64::MAX });
    Some(if neg { v.saturating_neg() } else { v })
}

/// `validate_post`: required and optional JSON fields, exact keys only.
fn validate_post(path: &str, body: &Value) -> Result<(), Fail> {
    let Some(obj) = body.as_object() else {
        return Err(Fail::from(BadRequest("expected a JSON object".into())));
    };
    let (required, optional): (&[&str], &[&str]) = match path {
        "/api/give" => (&["content"], &["quantity", "level"]),
        "/api/remove" | "/api/equip" => (&["slot"], &[]),
        "/api/talent" => (&["slot", "node"], &[]),
        "/api/keep" | "/api/names/fetch" | "/api/item-maker" => (&[], &[]),
        "/api/guardians/restore" => (&["file"], &[]),
        "/api/select" => (&[], &["key"]),
        "/api/player-name" => (&["name"], &[]),
        "/api/name" => (&["name", "clan"], &[]),
        "/api/xp" => (&["kind", "value"], &[]),
        _ => return Ok(()),
    };
    let bad = || Fail::from(BadRequest("unexpected or missing field".into()));
    if required.iter().any(|k| !obj.contains_key(*k)) {
        return Err(bad());
    }
    for k in obj.keys() {
        if !required.contains(&k.as_str()) && !optional.contains(&k.as_str()) {
            return Err(bad());
        }
    }
    for (k, v) in obj {
        let int_field = matches!(k.as_str(), "content" | "quantity" | "level" | "slot" | "node" | "value");
        if int_field {
            // int, or a string int() accepts; never a bool or a fraction.
            let ok = match v {
                Value::Number(n) => n.is_i64() || n.is_u64(),
                Value::String(s) => py_int_str(s).is_some(),
                _ => false,
            };
            if !ok {
                return Err(Fail::from(BadRequest(format!("bad {k}"))));
            }
            continue;
        }
        let str_field = matches!(k.as_str(), "kind" | "file" | "name" | "clan");
        let key_field = k == "key";
        if (str_field && !v.is_string()) || (key_field && !(v.is_string() || v.is_null())) {
            return Err(Fail::from(BadRequest(format!("bad {k}"))));
        }
    }
    Ok(())
}
