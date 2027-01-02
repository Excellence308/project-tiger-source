// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

//! In-game chat for the chat mod, behind **`D1_CHAT=1`** (needs `D1_MP=1`; off by default).
//!
//! shadnet-server passes each `ModMessage` of a signed-in connection here (`--mod-forward` to `D1_CHAT_BIND`, loopback
//! UDP: `[u32 LE length][{"npid","tester","conn"}][the client's JSON]`); answers go back over the push path (mp.rs).
//! `tester` is set only for a connection d1-relay vouched for: titles, admin rights and mutes hang on it, never on a
//! name. All rules are applied here, whatever the client does.
//!
//! No chat text is logged or written to disk, except the report files (`D1_CHAT_REPORTS`).

use std::hash::{Hash, Hasher};
use std::collections::{BTreeMap, HashMap, HashSet, VecDeque};
use std::net::{SocketAddr, UdpSocket};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use rustrict::{Censor, Type};
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use tracing::{info, warn};
use unicode_normalization::{char::is_combining_mark, UnicodeNormalization};

/// Characters in one message.
const TEXT_MAX: usize = 200;
/// Characters of a name or a title as shown.
const NAME_MAX: usize = 32;
/// The client's largest request, and the largest message sent to it (the wire's limits).
const REQUEST_MAX: usize = shadnet_wire::MOD_REQUEST_MAX;
const REPLY_MAX: usize = shadnet_wire::MOD_NOTIFICATION_MAX;
const HISTORY_LINES: usize = 30;
const HISTORY_MS: u64 = 30 * 60 * 1000;
/// Lines at once, then one per this many ms.
const BURST: f64 = 5.0;
const LINE_MS: f64 = 2000.0;
/// `hello`s at once, then one per this many ms: each is answered with the whole history.
const HELLO_BURST: f64 = 3.0;
const HELLO_MS: f64 = 5000.0;
/// The same line this often within this long is refused.
const REPEATS: usize = 3;
const REPEAT_MS: u64 = 30_000;
const STRIKES: usize = 3;
const STRIKE_MS: u64 = 10 * 60 * 1000;
const DAY_MS: u64 = 24 * 60 * 60 * 1000;
/// Report files kept in the folder; further reports are turned away until someone clears it.
const REPORTS_MAX: usize = 200;
/// Reports one player may file within [`STRIKE_MS`].
const REPORTS_EACH: usize = 3;
/// Files one reporter may have in the folder.
const REPORTS_PER_REPORTER: usize = 20;
/// `/invite` of the same player again.
const INVITE_MS: u64 = 60 * 1000;
const IGNORES_MAX: usize = 100;
/// The longest `/modmute`, minutes.
const MODMUTE_MAX: u64 = 30 * 24 * 60;
/// A fireteam outside any activity, and in an activity whose size is unknown.
const FIRETEAM_MAX: usize = 6;
const ACTIVITY_DEFAULT_MAX: usize = 3;

const NOT_ALLOWED: &str = "That isn't allowed here.";
const ELSEWHERE: &str = "isn't on this server set. Commands and whispers only reach players on the same one.";
const NO_FIRETEAM: &str = "You are not in a fireteam, or fireteam chat isn't available for it.";
const HELP: &str = "/g text, /f text, /w name text, /r text, /who, /join name, /invite name, /mute name, /unmute name, \
                    /report name reason, /titles";
const HELP_ADMIN: &str = "Admin: /pull name, /goto name, /modmute name minutes reason, /modunmute name, /say text";

// ── the text rules ───────────────────────────────────────────────────────────────────────────

/// Characters that show nothing or reorder what is shown.
fn invisible(c: char) -> bool {
    matches!(c,
        '\u{AD}' | '\u{34F}' | '\u{61C}' | '\u{115F}' | '\u{1160}' | '\u{17B4}' | '\u{17B5}' | '\u{180B}'..='\u{180F}'
        | '\u{200B}'..='\u{200F}' | '\u{202A}'..='\u{202E}' | '\u{2060}'..='\u{206F}' | '\u{2800}' | '\u{3164}'
        | '\u{FE00}'..='\u{FE0F}' | '\u{FEFF}' | '\u{FFA0}' | '\u{FFF0}'..='\u{FFFB}' | '\u{1BCA0}'..='\u{1BCA3}' | '\u{1D173}'..='\u{1D17A}'
        | '\u{E0000}'..='\u{E0FFF}')
}

/// NFC, one line, no control, bidi or zero-width characters, no stacked-up accents, single spaces.
fn clean(text: &str) -> String {
    let mut out = String::new();
    let mut marks = 0;
    for c in text.nfc() {
        if c.is_whitespace() {
            if !out.is_empty() && !out.ends_with(' ') {
                out.push(' ');
            }
            continue;
        }
        if c.is_control() || invisible(c) {
            continue;
        }
        marks = if is_combining_mark(c) { marks + 1 } else { 0 };
        if marks <= 2 {
            out.push(c);
        }
    }
    out.truncate(out.trim_end().len());
    out
}

/// What may not be sent at all though it is no offence: the reason, shown to the sender.
fn blocked(text: &str) -> Option<&'static str> {
    const TLDS: [&str; 26] = [
        "com", "net", "org", "gg", "io", "de", "fr", "es", "uk", "ru", "me", "tv", "co", "info", "xyz", "ly", "app", "dev",
        "gl", "su", "nl", "pl", "it", "br", "be", "link",
    ];
    let low = text.to_lowercase();
    let domain = |w: &str| {
        let host = w.split(['/', '?', '#', ':']).next().unwrap_or("");
        let labels: Vec<&str> = host.trim_matches(|c: char| !c.is_alphanumeric()).split('.').collect();
        labels.len() > 1 && labels.iter().all(|l| !l.is_empty()) && TLDS.contains(&labels[labels.len() - 1])
    };
    if low.split(' ').any(|w| w.split_once('@').is_some_and(|(a, b)| !a.is_empty() && domain(b))) {
        return Some("E-mail addresses aren't allowed in chat.");
    }
    if ["://", "www.", "discord.gg", "discord.com/invite", "discordapp.com/invite"].iter().any(|s| low.contains(s))
        || low.split(' ').any(domain)
    {
        return Some("Links aren't allowed in chat.");
    }
    let mut digits = 0;
    for c in low.chars() {
        if c.is_ascii_digit() {
            digits += 1;
            if digits >= 9 {
                return Some("Phone numbers aren't allowed in chat.");
            }
        } else if !" -.()+/".contains(c) {
            digits = 0;
        }
    }
    let secret = |w: &str| {
        let digits = w.chars().filter(char::is_ascii_digit).count();
        w.len() >= 20 && digits >= 3 && digits + 3 <= w.len()
    };
    if low.split(|c: char| !(c.is_ascii_alphanumeric() || c == '_' || c == '-')).any(secret) {
        return Some("That looks like a key. Never share your key; it isn't sent.");
    }
    None
}

/// A word as the lists are matched: lower case, no accents, the usual digits for letters.
fn fold(word: &str) -> String {
    let letters = word.chars().any(char::is_alphabetic);
    let mut out = String::new();
    for c in word.to_lowercase().nfd().filter(|c| !is_combining_mark(*c)) {
        match c {
            'ß' => out.push_str("ss"),
            'ł' => out.push('l'),
            '1' if letters => out.push('i'),
            '3' if letters => out.push('e'),
            '4' | '@' if letters => out.push('a'),
            '0' if letters => out.push('o'),
            '5' | '$' if letters => out.push('s'),
            '7' if letters => out.push('t'),
            c => out.push(c),
        }
    }
    out
}

/// A folded word and the byte ranges of `text` it came from. A run of single letters ("k y s") is one word.
type Token = (String, Vec<std::ops::Range<usize>>);

fn tokens(text: &str) -> Vec<Token> {
    let inside = |c: char| c.is_alphanumeric() || is_combining_mark(c) || c == '@' || c == '$';
    let mut words = Vec::new();
    let mut start = None;
    for (i, c) in text.char_indices().chain([(text.len(), ' ')]) {
        match (start, inside(c)) {
            (None, true) => start = Some(i),
            (Some(s), false) => {
                words.push(s..i);
                start = None;
            }
            _ => {}
        }
    }
    let mut out: Vec<(Token, bool)> = Vec::new();
    for r in words {
        let single = text[r.clone()].chars().count() == 1;
        match out.last_mut() {
            Some(((word, ranges), true)) if single => {
                word.push_str(&fold(&text[r.clone()]));
                ranges.push(r);
            }
            _ => out.push(((fold(&text[r.clone()]), vec![r]), single)),
        }
    }
    out.into_iter().map(|(t, _)| t).collect()
}

/// Entries of a list file as folded words.
fn phrases(list: &str) -> Vec<Vec<String>> {
    list.lines()
        .filter(|l| !l.starts_with('#'))
        .map(|l| tokens(l).into_iter().map(|t| t.0).collect::<Vec<_>>())
        .filter(|p| !p.is_empty())
        .collect()
}

struct Words {
    mask: Vec<Vec<String>>,
    /// (an imperative: a `^` entry, the words).
    refuse: Vec<(bool, Vec<String>)>,
    /// `=word` entries of `refuse.txt`: only as written, because without the accents it is an everyday word.
    exact: Vec<String>,
    allow: Vec<Vec<String>>,
}

fn words() -> &'static Words {
    static W: OnceLock<Words> = OnceLock::new();
    macro_rules! list {
        ($name:literal) => {
            include_str!(concat!("../../../../fixtures/chat/words/", $name, ".txt"))
        };
    }
    W.get_or_init(|| {
        let allow = phrases(list!("allow"));
        let refuse = list!("refuse");
        // `allow.txt` wins over `refuse.txt` too. Not over an `=` entry: that one is refused only with its accents,
        // which the everyday word (allowed) does not have.
        let exact = refuse.lines().filter_map(|l| l.strip_prefix('=')).map(str::to_owned).collect();
        let refuse = refuse
            .lines()
            .filter(|l| !l.starts_with('='))
            .flat_map(|l| {
                let (whole, l) = l.strip_prefix('^').map_or((false, l), |l| (true, l));
                phrases(l).into_iter().map(move |p| (whole, p))
            })
            .filter(|(_, p)| !allow.contains(p))
            .collect();
        let mask = [list!("de"), list!("es"), list!("fr"), list!("it"), list!("nl"), list!("pl"), list!("pt")]
            .iter()
            .flat_map(|l| phrases(l))
            .filter(|p| !allow.contains(p))
            .collect();
        Words { mask, refuse, exact, allow }
    })
}

/// Where `phrase` stands in `tokens`.
fn found<'a>(tokens: &'a [Token], phrase: &'a [String]) -> impl Iterator<Item = &'a [Token]> {
    tokens.windows(phrase.len()).filter(move |w| w.iter().zip(phrase).all(|(t, p)| t.0 == *p))
}

/// A word just before an imperative that makes it talk about the fight ("you'll kill yourself", "o boss vai te
/// matar", "nie zabij się"), not an order to the reader. Anything else before or after it: refused.
const DESCRIBES: &[&str] = &[
    "you", "if", "i", "me", "ll", "t", "dont", "not", "never", "will", "might", "may", "can", "could", "would", "gonna", // en
    "ich", "nicht", // de
    "no", // es
    "o", "ele", "ela", "boss", "chefe", "voce", "tu", "nao", "que", // pt
    "abbiamo", "avete", "hanno", "ho", "hai", "ha", "non", // it
    "nie", // pl
];

/// These alone in front of an imperative that ends the clause are the order itself ("you kill yourself", "tu suicídate").
const ORDERS: &[&str] = &["you", "tu", "o", "no"];

/// Players going down together: before "go die" only ("let's go die", "we go die here").
const TOGETHER: &[&str] = &["lets", "s", "we", "wanna", "gotta", "to"];

/// Does the line hold this refused phrase? Words of one phrase stand in one clause: "let it go, die" is not "go die".
fn says(toks: &[Token], clauses: &[Vec<Token>], (imperative, phrase): &(bool, Vec<String>)) -> bool {
    if *imperative {
        let joined = phrase.concat();
        return clauses.iter().any(|clause| {
            (0..clause.len()).any(|i| {
                let rest = &clause[i..];
                let here = rest[0].0 == joined
                    || (rest.len() >= phrase.len() && rest.iter().zip(phrase).all(|(t, p)| t.0 == *p));
                let words = if rest[0].0 == joined { 1 } else { phrase.len() };
                let described = i > 0 && {
                    let before = clause[i - 1].0.as_str();
                    let order = i == 1 && rest.len() == words && ORDERS.contains(&before);
                    (DESCRIBES.contains(&before) && !order) || (joined == "godie" && TOGETHER.contains(&before))
                };
                here && !described
            })
        });
    }
    if phrase.len() == 1 && found(toks, phrase).next().is_some() {
        return true;
    }
    let joined = phrase.concat();
    clauses.iter().any(|clause| {
        // As written, or written together ("killyourself") or torn apart into pieces with a lone letter ("k ys").
        found(clause, phrase).next().is_some()
            || (phrase.len() > 1 && clause.iter().any(|t| t.0 == joined))
            || (2..=3).any(|n| {
                clause.windows(n).any(|w| {
                    w.iter().any(|t| t.0.chars().count() == 1) && w.iter().map(|t| t.0.as_str()).collect::<String>() == joined
                })
            })
    })
}

/// A text that passed the filter.
struct Screened {
    /// swearing starred
    text: String,
    /// swearing as typed, for the players who don't hide it; words that are also insults to a group stay starred
    said: String,
}

/// The language filter on a cleaned text, or `None`: not to be shown at all (slurs against people, threats, sexual
/// content about people).
fn screen(text: &str) -> Option<Screened> {
    let w = words();
    let toks = tokens(text);
    let lower = text.to_lowercase();
    let clauses: Vec<Vec<Token>> = text.split([',', '.', ';', ':', '!', '?', '\n']).map(tokens).collect();
    if w.refuse.iter().any(|p| says(&toks, &clauses, p))
        || lower.split(|c: char| !c.is_alphanumeric()).any(|word| w.exact.iter().any(|e| e == word))
    {
        return None;
    }
    // rustrict knows the evasions of English slurs. It also rates "bastard" (only swearing) and "negra" (es, pt:
    // black) as slurs.
    let allowed = |t: &str| w.allow.iter().any(|a| a.len() == 1 && a[0] == t);
    let rated: Vec<&str> =
        toks.iter().map(|t| t.0.as_str()).filter(|t| !t.starts_with("bastard") && !allowed(t)).collect();
    let kind = Censor::from_str(&rated.join(" ")).analyze();
    let you = toks.iter().any(|t| matches!(t.0.as_str(), "you" | "your" | "ur" | "u"));
    if kind.is(Type::OFFENSIVE & Type::SEVERE) || (you && kind.is(Type::SEXUAL & Type::SEVERE)) {
        return None;
    }
    // rustrict rewrites what it censors (accents are lost), so it only says which words to star.
    let swears = |t: &&Token| {
        !allowed(&t.0)
            && Censor::from_str(&t.0)
                .with_censor_threshold(Type::PROFANE | Type::OFFENSIVE | Type::SEXUAL)
                .censor()
                .contains('*')
    };
    let insults = |t: &&Token| {
        !allowed(&t.0)
            && !["bastard", "bitch"].iter().any(|s| t.0.starts_with(s))
            && Censor::from_str(&t.0).analyze().is(Type::OFFENSIVE & Type::MODERATE_OR_HIGHER)
    };
    let hidden: Vec<_> = w
        .mask
        .iter()
        .flat_map(|p| found(&toks, p))
        .flatten()
        .chain(toks.iter().filter(swears))
        .flat_map(|t| t.1.iter().cloned())
        .collect();
    let always: Vec<_> = toks
        .iter()
        .filter(insults)
        // Polish "pedał" is also a slur; without its ł it is the pedal everybody means.
        .chain(toks.iter().filter(|t| t.1.len() == 1 && text[t.1[0].clone()].to_lowercase() == "pedał"))
        .flat_map(|t| t.1.iter().cloned())
        .collect();
    let star = |lists: &[&Vec<std::ops::Range<usize>>]| {
        let hit = |i: usize| lists.iter().any(|l| l.iter().any(|r| r.contains(&i)));
        text.char_indices().map(|(i, c)| if hit(i) { '*' } else { c }).collect()
    };
    Some(Screened { text: star(&[&hidden, &always]), said: star(&[&always]) })
}

/// A name or title as shown: cleaned, bounded, and through the same filter.
fn shown(name: &str) -> String {
    let name: String = clean(name).chars().take(NAME_MAX).collect();
    screen(&name).map(|s| s.text).unwrap_or_else(|| "*".repeat(name.chars().count()))
}

// ── what the chat asks of the rest of the server ─────────────────────────────────────────────

/// The PSN session a player is in: their fireteam.
pub struct Party {
    pub id: String,
    pub members: Vec<String>,
    /// A proven member declared the game's `sessionPrivacy` `public`.
    pub open: bool,
    /// The session's record, what an invitation carries.
    pub record: Vec<u8>,
}

pub trait World {
    fn party(&mut self, npid: &str) -> Option<Party>;
    /// The largest fireteam the activity of any of `members` allows.
    fn limit(&mut self, members: &[String]) -> usize;
    /// Store an invitation of `to` into `session`; its id.
    fn invitation(&mut self, session: &str, from: &str, to: &str, record: &[u8]) -> Option<String>;
    /// The game's own invitation notice.
    fn notify_invite(&mut self, session: &str, invitation: &str, from: &str, to: &str);
}

// ── the chat ─────────────────────────────────────────────────────────────────────────────────

/// shadnet-server's word on who sent a message.
#[derive(Debug, Clone, Deserialize)]
pub struct Sender {
    pub npid: String,
    /// The relay's tester id; `None` for a connection nobody vouched for.
    pub tester: Option<String>,
    pub conn: u64,
    /// The set's secret (`D1_CHAT_SECRET_FILE`), which shows that shadnet-server sent this.
    #[serde(default)]
    pub secret: Option<String>,
}

impl Sender {
    /// What mutes, limits and ignore lists are kept under.
    fn key(&self) -> String {
        match &self.tester {
            Some(t) => format!("t:{t}"),
            None => format!("n:{}", self.npid.to_lowercase()),
        }
    }
}

#[derive(Deserialize)]
struct Message {
    #[serde(rename = "mod")]
    module: String,
    op: String,
    ch: Option<String>,
    text: Option<String>,
    n: Option<i64>,
}

struct Online {
    who: Sender,
    name: String,
    /// The last whisperer, for `/r`.
    reply_to: Option<String>,
    /// The last `state` sent.
    state: Value,
}

/// What is kept per identity while the server runs: reconnecting clears none of it.
#[derive(Default)]
struct Person {
    /// Whom they `/invite`d lately, and when.
    invited: HashMap<String, u64>,
    lines_left: Option<(f64, u64)>,
    hellos_left: Option<(f64, u64)>,
    said: VecDeque<(u64, String)>,
    strikes: Vec<u64>,
    reports: Vec<u64>,
    /// Their last 20 lines, for a report.
    lines: VecDeque<Value>,
}

/// Take one from a bucket of `burst` that gains one every `every_ms`.
fn take(bucket: &mut Option<(f64, u64)>, burst: f64, every_ms: f64, now: u64) -> bool {
    let (left, at) = bucket.unwrap_or((burst, now));
    let left = (left + now.saturating_sub(at) as f64 / every_ms).min(burst);
    let ok = left >= 1.0;
    *bucket = Some((if ok { left - 1.0 } else { left }, now));
    ok
}

#[derive(Default, Serialize, Deserialize)]
struct Mute {
    /// Unix ms.
    until: u64,
    name: String,
}

/// `D1_CHAT_STATE`.
#[derive(Default, Serialize, Deserialize)]
#[serde(default)]
struct Saved {
    mutes: BTreeMap<String, Mute>,
    /// identity → (day, automatic mutes that day).
    offences: BTreeMap<String, (u64, u32)>,
    /// identity → whom they muted for themselves (identity → name).
    ignores: BTreeMap<String, BTreeMap<String, String>>,
}

#[derive(Default, Clone)]
pub struct Config {
    pub roles: Option<PathBuf>,
    pub state: Option<PathBuf>,
    pub reports: Option<PathBuf>,
    /// `D1_CHAT_VOUCHED`: only connections the relay vouched for may chat (the shared sets of hosted servers).
    pub vouched_only: bool,
    /// `D1_CHAT_JOIN`: ordinary players may `/join`. Off until a lab run shows what a closed fireteam does.
    pub join: bool,
}

/// What to send: to players here, and to the other server sets.
#[derive(Default)]
pub struct Out {
    pub to: Vec<(String, Value)>,
    pub hub: Vec<Value>,
}

impl Out {
    fn note(&mut self, npid: &str, refused: bool, text: impl Into<String>, n: Option<i64>) {
        let mut v = json!({ "op": "note", "kind": if refused { "refused" } else { "info" }, "text": text.into() });
        if let Some(n) = n {
            v["n"] = n.into();
        }
        self.to.push((npid.to_owned(), v));
    }
}

#[derive(Default)]
pub struct Chat {
    cfg: Config,
    /// By npid.
    online: BTreeMap<String, Online>,
    /// Everyone seen since the start, by lower-case npid: who to mute or report after they left.
    known: BTreeMap<String, (String, String)>,
    /// Lower-case npids of `known` last heard on another server set.
    remote: HashSet<String>,
    people: HashMap<String, Person>,
    saved: Saved,
    /// The state file is there but unreadable: it is not written over.
    keep_file: bool,
    /// (sender identity, line).
    history: VecDeque<(String, Value)>,
    /// The last lines and who saw each, for a report's context.
    recent: VecDeque<(Vec<String>, Value)>,
    next_line: u64,
    next_report: u64,
}

impl Chat {
    pub fn new(cfg: Config) -> Self {
        let mut c = Chat { cfg, ..Chat::default() };
        if let Some(path) = &c.cfg.state {
            match std::fs::read(path) {
                Ok(bytes) => match serde_json::from_slice(&bytes) {
                    Ok(saved) => c.saved = saved,
                    Err(e) => {
                        warn!("⚠ chat: {} does not parse ({e}): mutes are not saved until it is fixed", path.display());
                        c.keep_file = true;
                    }
                },
                Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
                Err(e) => {
                    warn!("⚠ chat: {} cannot be read ({e}): mutes are not saved", path.display());
                    c.keep_file = true;
                }
            }
        }
        c
    }

    fn save(&self) {
        let Some(path) = self.cfg.state.as_ref().filter(|_| !self.keep_file) else { return };
        let tmp = path.with_extension("tmp");
        let write = || -> std::io::Result<()> {
            std::fs::write(&tmp, serde_json::to_vec(&self.saved)?)?;
            std::fs::rename(&tmp, path)
        };
        if let Err(e) = write() {
            warn!("⚠ chat: {} not saved: {e}", path.display());
        }
    }

    /// The roles file's rows for this player: titles and admin. Only a vouched tester has any. Read each time, so
    /// an edit counts at once.
    fn role(&self, who: &Sender) -> (Vec<String>, bool) {
        let (mut titles, mut admin) = (Vec::new(), false);
        let text = self.cfg.roles.as_ref().and_then(|p| std::fs::read_to_string(p).ok()).unwrap_or_default();
        if let Some(tester) = &who.tester {
            for line in text.lines().filter(|l| !l.starts_with('#')) {
                let mut f = line.split('\t').map(str::trim);
                if f.next() != Some(tester.as_str()) {
                    continue;
                }
                if let Some(title) = f.next().filter(|t| !t.is_empty()) {
                    titles.push(shown(title));
                }
                admin |= f.next() == Some("1");
            }
        }
        (titles, admin)
    }

    /// Ms left of a server-wide mute.
    fn muted(&self, key: &str, now: u64) -> u64 {
        self.saved.mutes.get(key).map_or(0, |m| m.until.saturating_sub(now))
    }

    fn ignores(&self, listener: &str, speaker: &str) -> bool {
        self.saved.ignores.get(listener).is_some_and(|l| l.contains_key(speaker))
    }

    fn state(&self, npid: &str, now: u64, world: &mut dyn World) -> Option<Value> {
        let o = self.online.get(npid)?;
        let (titles, admin) = self.role(&o.who);
        Some(json!({
            "op": "state",
            "you": { "name": o.name, "title": titles.first(), "admin": admin },
            "channels": ["fireteam", "global"],
            "fireteam": world.party(npid).map_or(0, |p| p.members.len()),
            // Whom this player muted for themselves, and the seconds left of a mute on them.
            "muted": self.saved.ignores.get(&o.who.key()).map(|l| l.values().collect::<Vec<_>>()).unwrap_or_default(),
            "muted_for": self.muted(&o.who.key(), now).div_ceil(1000),
        }))
    }

    fn send_state(&mut self, npid: &str, now: u64, world: &mut dyn World, out: &mut Out, only_changed: bool) {
        let Some(state) = self.state(npid, now, world) else { return };
        if let Some(o) = self.online.get_mut(npid) {
            // A running mute's countdown alone is no change.
            let mut seen = state.clone();
            seen["muted_for"] = (state["muted_for"] != 0).into();
            if !only_changed || o.state != seen {
                o.state = seen;
                out.to.push((npid.to_owned(), state));
            }
        }
    }

    /// Now and then: ended mutes and joined or left fireteams reach the players.
    pub fn tick(&mut self, now: u64, world: &mut dyn World) -> Out {
        let mut out = Out::default();
        let before = self.saved.mutes.len();
        self.saved.mutes.retain(|_, m| m.until > now);
        if self.saved.mutes.len() != before {
            self.save();
        }
        let online: Vec<String> = self.online.keys().cloned().collect();
        for npid in online {
            self.send_state(&npid, now, world, &mut out, true);
        }
        out
    }

    /// One message from a client, as shadnet-server passed it on.
    pub fn handle(&mut self, who: Sender, body: &[u8], now: u64, world: &mut dyn World) -> Out {
        let mut out = Out::default();
        if body.len() > REQUEST_MAX {
            return out;
        }
        let Ok(msg) = serde_json::from_slice::<Message>(body) else { return out };
        if msg.module != "chat" {
            return out;
        }
        // Without the relay's word a name is whatever was typed, and a mute or a limit would not hold.
        if self.cfg.vouched_only && who.tester.is_none() {
            if msg.op != "bye" {
                out.note(&who.npid, true, "Chat isn't available on these servers yet.", msg.n);
            }
            return out;
        }
        let npid = who.npid.clone();
        if msg.op == "bye" {
            if self.online.get(&npid).is_some_and(|o| o.who.conn == who.conn) {
                self.online.remove(&npid);
            }
            return out;
        }
        let key = who.key();
        let name = shown(&npid);
        self.known.insert(npid.to_lowercase(), (npid.clone(), key.clone()));
        self.remote.remove(&npid.to_lowercase());
        match self.online.get_mut(&npid) {
            Some(o) if o.who.conn == who.conn => o.who = who,
            _ => {
                self.online.insert(npid.clone(), Online { who, name, reply_to: None, state: Value::Null });
            }
        }
        let person = self.people.entry(key.clone()).or_default();
        match msg.op.as_str() {
            "hello" => {
                if take(&mut person.hellos_left, HELLO_BURST, HELLO_MS, now) {
                    self.send_state(&npid, now, world, &mut out, false);
                    let history = self.history_for(&key, now);
                    out.to.push((npid, history));
                }
            }
            "say" | "cmd" => {
                if !take(&mut person.lines_left, BURST, LINE_MS, now) {
                    out.note(&npid, true, "You're sending messages too fast.", msg.n);
                    return out;
                }
                let text = msg.text.unwrap_or_default();
                if msg.op == "cmd" || text.starts_with('/') {
                    self.command(&npid, &key, &text, msg.n, now, world, &mut out);
                } else {
                    let ch = if msg.ch.as_deref() == Some("fireteam") { "fireteam" } else { "global" };
                    self.say(&npid, &key, ch, None, &text, msg.n, now, world, &mut out);
                }
            }
            _ => {}
        }
        out
    }

    fn history_for(&self, key: &str, now: u64) -> Value {
        let mut lines: VecDeque<&Value> = self
            .history
            .iter()
            .filter(|(from, l)| now.saturating_sub(l["t"].as_u64().unwrap_or(0) * 1000) <= HISTORY_MS && !self.ignores(key, from))
            .map(|(_, l)| l)
            .collect();
        loop {
            let v = json!({ "op": "history", "lines": lines });
            if v.to_string().len() <= REPLY_MAX || lines.pop_front().is_none() {
                return v;
            }
        }
    }

    /// The rules every sent text passes; the text as it may be shown, or `None` with the sender told why.
    fn vet(&mut self, npid: &str, key: &str, text: &str, n: Option<i64>, now: u64, out: &mut Out) -> Option<Screened> {
        let left = self.muted(key, now);
        if left > 0 {
            out.note(npid, true, format!("You are muted for {} more.", span(left)), n);
            return None;
        }
        let text = clean(text);
        if text.is_empty() || text.chars().count() > TEXT_MAX {
            out.note(npid, true, format!("Messages are 1 to {TEXT_MAX} characters."), n);
            return None;
        }
        let person = self.people.entry(key.to_owned()).or_default();
        person.said.retain(|(at, _)| now.saturating_sub(*at) < REPEAT_MS);
        let folded = text.to_lowercase();
        if person.said.iter().filter(|(_, t)| *t == folded).count() + 1 >= REPEATS {
            out.note(npid, true, "You've already said that.", n);
            return None;
        }
        person.said.push_back((now, folded));
        if let Some(why) = blocked(&text) {
            out.note(npid, true, why, n);
            return None;
        }
        let Some(screened) = screen(&text) else {
            out.note(npid, true, NOT_ALLOWED, n);
            self.strike(npid, key, now, out);
            return None;
        };
        Some(screened)
    }

    fn strike(&mut self, npid: &str, key: &str, now: u64, out: &mut Out) {
        let person = self.people.entry(key.to_owned()).or_default();
        person.strikes.retain(|at| now.saturating_sub(*at) < STRIKE_MS);
        person.strikes.push(now);
        info!(player = %npid, strikes = person.strikes.len(), "chat: a line refused");
        if person.strikes.len() < STRIKES {
            return;
        }
        person.strikes.clear();
        let day = now / DAY_MS;
        let offence = self.saved.offences.entry(key.to_owned()).or_default();
        *offence = (day, if offence.0 == day { offence.1 + 1 } else { 1 });
        let ms = match offence.1 {
            1 => STRIKE_MS,
            2 => 60 * 60 * 1000,
            _ => DAY_MS,
        };
        let name = self.online.get(npid).map_or_else(|| shown(npid), |o| o.name.clone());
        self.mute(key, name, now + ms, out);
        out.note(npid, true, format!("You are muted for {}.", span(ms)), None);
    }

    fn mute(&mut self, key: &str, name: String, until: u64, out: &mut Out) {
        out.hub.push(json!({ "mute": { "key": key, "name": name, "until": until } }));
        self.saved.mutes.insert(key.to_owned(), Mute { until, name });
        self.save();
    }

    /// Send `line` to the players `to` who have not muted its sender, and remember it for reports.
    fn deliver(&mut self, key: &str, to: &[String], line: &Value, n: Option<i64>, sender: &str, out: &mut Out) {
        let mut saw = Vec::new();
        for npid in to {
            let Some(o) = self.online.get(npid) else { continue };
            if npid != sender && self.ignores(&o.who.key(), key) {
                continue;
            }
            let mut line = line.clone();
            if let Some(n) = n.filter(|_| npid == sender) {
                line["n"] = n.into();
            }
            saw.push(npid.clone());
            out.to.push((npid.clone(), line));
        }
        self.recent.push_back((saw, line.clone()));
        if self.recent.len() > 100 {
            self.recent.pop_front();
        }
    }

    /// Ids rise across restarts too: never below the clock in ms (lines come far slower than one a ms).
    /// `said` is sent only where it differs from the starred text.
    fn line(&mut self, ch: &str, from: &str, title: Option<&String>, words: &Screened, now: u64) -> Value {
        self.next_line = (self.next_line + 1).max(now);
        let mut line =
            json!({ "op": "line", "id": self.next_line, "ch": ch, "from": from, "title": title, "text": words.text, "t": now / 1000 });
        if words.said != words.text {
            line["said"] = words.said.clone().into();
        }
        line
    }

    /// The sender's last lines, for a report.
    fn keep(&mut self, key: &str, line: &Value) {
        let lines = &mut self.people.entry(key.to_owned()).or_default().lines;
        lines.push_back(line.clone());
        if lines.len() > 20 {
            lines.pop_front();
        }
    }

    fn remember_global(&mut self, key: &str, line: &Value) {
        self.history.push_back((key.to_owned(), line.clone()));
        if self.history.len() > HISTORY_LINES {
            self.history.pop_front();
        }
    }

    #[allow(clippy::too_many_arguments)]
    fn say(&mut self, npid: &str, key: &str, ch: &str, to: Option<&str>, text: &str, n: Option<i64>, now: u64,
           world: &mut dyn World, out: &mut Out) {
        let Some(text) = self.vet(npid, key, text, n, now, out) else { return };
        let Some(me) = self.online.get(npid) else { return };
        let (name, title) = (me.name.clone(), self.role(&me.who).0.first().cloned());
        let audience: Vec<String> = match ch {
            "fireteam" => match world.party(npid).filter(|p| p.members.len() > 1) {
                Some(p) => p.members,
                None => return out.note(npid, true, NO_FIRETEAM, n),
            },
            "whisper" => to.into_iter().chain([npid]).map(str::to_owned).collect(),
            _ => self.online.keys().cloned().collect(),
        };
        let mut line = self.line(ch, &name, title.as_ref(), &text, now);
        if let Some(to) = to {
            let heard = self.online.get(to).is_some_and(|o| !self.ignores(&o.who.key(), key));
            if let Some(o) = self.online.get_mut(to) {
                line["to"] = o.name.clone().into();
                if heard {
                    o.reply_to = Some(npid.to_owned());
                }
            }
        }
        if ch == "global" {
            self.remember_global(key, &line);
            // The identity is for the other set's mutes and reports; no client is ever sent it.
            out.hub.push(json!({ "line": { "from": name, "title": title, "text": text.said, "npid": npid, "key": key } }));
        }
        self.keep(key, &line);
        self.deliver(key, &audience, &line, n, npid, out);
    }

    /// The player here called `name`, by the name the game has or the one shown.
    fn here(&self, name: &str) -> Option<String> {
        let low = name.to_lowercase();
        self.online
            .iter()
            .find(|(npid, o)| npid.to_lowercase() == low || o.name.to_lowercase() == low)
            .map(|(npid, _)| npid.clone())
    }

    /// (npid, identity) of `name`, here or seen since the start.
    fn seen(&self, name: &str) -> Option<(String, String)> {
        match self.here(name) {
            Some(npid) => self.online.get(&npid).map(|o| (npid.clone(), o.who.key())),
            None => self.known.get(&name.to_lowercase()).cloned(),
        }
    }

    fn missing(&self, name: &str) -> String {
        match self.known.get(&name.to_lowercase()).filter(|_| !self.remote.contains(&name.to_lowercase())) {
            Some((npid, _)) => format!("{} is offline.", shown(npid)),
            None => format!("{} {ELSEWHERE}", shown(name)),
        }
    }

    #[allow(clippy::too_many_arguments)]
    fn command(&mut self, npid: &str, key: &str, text: &str, n: Option<i64>, now: u64, world: &mut dyn World, out: &mut Out) {
        let text = clean(text);
        let (cmd, rest) = word(&text);
        let cmd = cmd.to_lowercase();
        let (first, after) = word(rest);
        let Some(me) = self.online.get(npid) else { return };
        let (who, reply_to) = (me.who.clone(), me.reply_to.clone());
        let (titles, admin) = self.role(&who);
        match cmd.as_str() {
            "/help" => {
                out.note(npid, false, HELP, n);
                if admin {
                    out.note(npid, false, HELP_ADMIN, n);
                }
            }
            "/g" => self.say(npid, key, "global", None, rest, n, now, world, out),
            "/f" => self.say(npid, key, "fireteam", None, rest, n, now, world, out),
            "/w" => match self.here(first) {
                Some(to) if to != npid => self.say(npid, key, "whisper", Some(&to), after, n, now, world, out),
                Some(_) => out.note(npid, true, "That's you.", n),
                None if first.is_empty() => out.note(npid, true, "/w name text", n),
                None => out.note(npid, true, self.missing(first), n),
            },
            "/r" => match reply_to {
                Some(to) if self.online.contains_key(&to) => {
                    self.say(npid, key, "whisper", Some(&to), rest, n, now, world, out)
                }
                Some(to) => out.note(npid, true, format!("{} is offline.", shown(&to)), n),
                None => out.note(npid, true, "Nobody has whispered to you.", n),
            },
            "/who" => {
                let names: Vec<&str> = self.online.values().take(50).map(|o| o.name.as_str()).collect();
                out.note(npid, false, format!("{} here: {}", self.online.len(), names.join(", ")), n);
            }
            "/titles" => {
                let list = if titles.is_empty() { "You have no titles.".into() } else { titles.join(", ") };
                out.note(npid, false, list, n);
            }
            "/join" if !self.cfg.join => out.note(npid, true, "Joining isn't open yet; ask for an /invite.", n),
            "/join" => self.move_to(npid, first, n, false, world, out),
            "/invite" => self.invite(npid, key, first, n, now, world, out),
            "/mute" | "/unmute" => match self.seen(first) {
                Some((_, target)) if target == key => out.note(npid, true, "That's you.", n),
                Some((their, target)) => {
                    let list = self.saved.ignores.entry(key.to_owned()).or_default();
                    let name = shown(&their);
                    if cmd == "/unmute" {
                        list.remove(&target);
                        out.note(npid, false, format!("You hear {name} again."), n);
                    } else if list.len() >= IGNORES_MAX {
                        out.note(npid, true, "Your mute list is full.", n);
                    } else {
                        list.insert(target, name.clone());
                        out.note(npid, false, format!("{name} is muted for you. /unmute {name} undoes it."), n);
                    }
                    self.save();
                    self.send_state(npid, now, world, out, true);
                }
                // Someone muted before a restart is still on the list under their name.
                None if cmd == "/unmute" => {
                    let list = self.saved.ignores.entry(key.to_owned()).or_default();
                    let before = list.len();
                    list.retain(|_, name| !name.eq_ignore_ascii_case(first));
                    if list.len() == before {
                        out.note(npid, true, self.missing(first), n);
                    } else {
                        self.save();
                        out.note(npid, false, format!("You hear {} again.", shown(first)), n);
                        self.send_state(npid, now, world, out, true);
                    }
                }
                None => out.note(npid, true, self.missing(first), n),
            },
            "/report" => self.report(npid, key, first, after, n, now, out),
            "/pull" | "/goto" | "/modmute" | "/modunmute" | "/say" if !admin => {
                out.note(npid, true, "Only an admin can do that.", n)
            }
            "/pull" => self.pull(npid, first, n, world, out),
            "/goto" => self.move_to(npid, first, n, true, world, out),
            "/modmute" => {
                let (minutes, reason) = word(after);
                let minutes = minutes.parse::<u64>().ok().filter(|m| (1..=MODMUTE_MAX).contains(m));
                match (self.seen(first), minutes) {
                    (Some((their, target)), Some(minutes)) if !reason.is_empty() => {
                        info!(admin = %npid, admin_tester = ?who.tester, whom = %their, whom_id = %target, minutes, "chat: modmute");
                        self.mute(&target, shown(&their), now + minutes * 60_000, out);
                        out.note(npid, false, format!("{} is muted for {minutes} minutes.", shown(&their)), n);
                        out.note(&their, true, format!("An admin muted you for {minutes} minutes."), None);
                    }
                    (None, _) => out.note(npid, true, self.missing(first), n),
                    _ => out.note(npid, true, format!("/modmute name minutes (1-{MODMUTE_MAX}) reason"), n),
                }
            }
            "/modunmute" => {
                let target = self.seen(first).map(|s| s.1).or_else(|| {
                    self.saved.mutes.iter().find(|(_, m)| m.name.eq_ignore_ascii_case(first)).map(|(k, _)| k.clone())
                });
                match target.filter(|t| self.saved.mutes.remove(t).is_some()) {
                    Some(target) => {
                        info!(admin = %npid, admin_tester = ?who.tester, whom_id = %target, "chat: modunmute");
                        self.save();
                        out.hub.push(json!({ "unmute": target }));
                        out.note(npid, false, format!("{} can talk again.", shown(first)), n);
                    }
                    None => out.note(npid, true, format!("{} isn't muted.", shown(first)), n),
                }
            }
            "/say" => {
                let Some(text) = self.vet(npid, key, rest, n, now, out) else { return };
                info!(admin = %npid, admin_tester = ?who.tester, "chat: system line");
                out.hub.push(json!({ "system": text.text }));
                self.system(text.text, now, out);
            }
            _ => out.note(npid, true, "Unknown command. /help lists them.", n),
        }
    }

    fn system(&mut self, text: String, now: u64, out: &mut Out) {
        let line = self.line("system", "Server", None, &Screened { said: text.clone(), text }, now);
        out.to.extend(self.online.keys().map(|npid| (npid.clone(), line.clone())));
    }

    /// `/join` (the game's closed setting and size) and an admin's `/goto` (size only): `npid` into `name`'s fireteam.
    fn move_to(&mut self, npid: &str, name: &str, n: Option<i64>, admin: bool, world: &mut dyn World, out: &mut Out) {
        let Some(target) = self.here(name) else { return out.note(npid, true, self.missing(name), n) };
        let their = self.online[&target].name.clone();
        if target == npid {
            return out.note(npid, true, "That's you.", n);
        }
        let Some(party) = world.party(&target) else {
            return out.note(npid, true, format!("{their} has no fireteam to join yet."), n);
        };
        if party.members.iter().any(|m| m == npid) {
            return out.note(npid, true, format!("You are already in {their}'s fireteam."), n);
        }
        if !admin && !party.open {
            return out.note(npid, true, format!("{their}'s fireteam is closed."), n);
        }
        if party.members.len() >= world.limit(&party.members) {
            return out.note(npid, true, format!("{their}'s fireteam is full."), n);
        }
        let Some(invitation) = world.invitation(&party.id, &target, npid, &party.record) else {
            return out.note(npid, true, format!("{their}'s fireteam can't be joined right now."), n);
        };
        if admin {
            info!(admin = %npid, whom = %target, "chat: goto");
        }
        out.note(npid, false, format!("Joining {their}."), n);
        out.to.push((npid.to_owned(), json!({ "op": "join", "session": party.id, "invitation": invitation })));
    }

    /// An admin's `/pull`: `name` into the admin's fireteam.
    fn pull(&mut self, npid: &str, name: &str, n: Option<i64>, world: &mut dyn World, out: &mut Out) {
        let Some(target) = self.here(name) else { return out.note(npid, true, self.missing(name), n) };
        let their = self.online[&target].name.clone();
        if target == npid {
            return out.note(npid, true, "That's you.", n);
        }
        let Some(party) = world.party(npid) else {
            return out.note(npid, true, "Your game has no fireteam session yet.", n);
        };
        if party.members.contains(&target) {
            return out.note(npid, true, format!("{their} is already in your fireteam."), n);
        }
        if party.members.len() >= world.limit(&party.members) {
            return out.note(npid, true, "Your fireteam is full.", n);
        }
        let Some(invitation) = world.invitation(&party.id, npid, &target, &party.record) else {
            return out.note(npid, true, "Your fireteam can't be joined right now.", n);
        };
        info!(admin = %npid, whom = %target, "chat: pull");
        out.note(&target, false, format!("{} pulled you into their fireteam.", self.online[npid].name), None);
        out.to.push((target, json!({ "op": "join", "session": party.id, "invitation": invitation })));
        out.note(npid, false, format!("Pulling {their}."), n);
    }

    #[allow(clippy::too_many_arguments)]
    fn invite(&mut self, npid: &str, key: &str, name: &str, n: Option<i64>, now: u64, world: &mut dyn World, out: &mut Out) {
        let Some(target) = self.here(name) else { return out.note(npid, true, self.missing(name), n) };
        let (their, listener) = (self.online[&target].name.clone(), self.online[&target].who.key());
        if target == npid {
            return out.note(npid, true, "That's you.", n);
        }
        let left = self.muted(key, now);
        if left > 0 {
            return out.note(npid, true, format!("You are muted for {} more.", span(left)), n);
        }
        let Some(party) = world.party(npid) else {
            return out.note(npid, true, "Your game has no fireteam session yet.", n);
        };
        if party.members.len() >= world.limit(&party.members) {
            return out.note(npid, true, "Your fireteam is full.", n);
        }
        let invited = &mut self.people.entry(key.to_owned()).or_default().invited;
        invited.retain(|_, at| now.saturating_sub(*at) < INVITE_MS);
        if invited.insert(target.clone(), now).is_some() {
            return out.note(npid, true, format!("You just invited {their}."), n);
        }
        // Someone who muted you hears nothing of you, and you are not told so.
        if !self.ignores(&listener, key) {
            if let Some(invitation) = world.invitation(&party.id, npid, &target, &party.record) {
                world.notify_invite(&party.id, &invitation, npid, &target);
            }
        }
        out.note(npid, false, format!("Invited {their}."), n);
    }

    #[allow(clippy::too_many_arguments)]
    fn report(&mut self, npid: &str, key: &str, name: &str, reason: &str, n: Option<i64>, now: u64, out: &mut Out) {
        if reason.is_empty() {
            return out.note(npid, true, "/report name reason", n);
        }
        let Some((their, target)) = self.seen(name) else { return out.note(npid, true, self.missing(name), n) };
        let Some(dir) = self.cfg.reports.clone() else {
            return out.note(npid, true, "Reports aren't set up on these servers.", n);
        };
        let reports = &mut self.people.entry(key.to_owned()).or_default().reports;
        reports.retain(|at| now.saturating_sub(*at) < STRIKE_MS);
        if reports.len() >= REPORTS_EACH {
            return out.note(npid, true, "You've reported enough for now.", n);
        }
        reports.push(now);
        // Their whispers to third parties are not the reporter's to hand on.
        let me = self.online.get(npid).map(|o| o.name.clone()).unwrap_or_default();
        let theirs: Vec<&Value> = self.people.get(&target).map_or_else(Vec::new, |p| {
            p.lines.iter().filter(|l| l["ch"] != "whisper" || l["to"] == me.as_str()).collect()
        });
        // Only lines the reporter saw: nobody reads another pair's whispers by reporting one of them.
        let mut context: Vec<&Value> =
            self.recent.iter().rev().filter(|(saw, _)| saw.iter().any(|s| s == npid)).take(10).map(|(_, l)| l).collect();
        context.reverse();
        let report = json!({
            "t": now / 1000,
            "reporter": { "name": npid, "id": key },
            "reported": { "name": their, "id": target },
            "reason": reason.chars().take(TEXT_MAX).collect::<String>(),
            "lines": theirs,
            "context": context,
        });
        self.next_report += 1;
        // The name is the server's own: time and count.
        let mut who = std::collections::hash_map::DefaultHasher::new();
        key.hash(&mut who);
        let by = format!("-{:016x}.json", who.finish());
        let path = dir.join(format!("report-{now}-{}{by}", self.next_report));
        match write_report(&dir, &path, &by, &report) {
            Ok(true) => {
                info!(reporter = %npid, reported = %their, "chat: report written");
                out.note(npid, false, format!("Reported {}. Thank you.", shown(&their)), n);
            }
            Ok(false) => {
                warn!("⚠ chat: the report folder is full ({REPORTS_MAX}); a report was turned away");
                out.note(npid, true, "Reports can't be taken right now.", n);
            }
            Err(e) => {
                warn!("⚠ chat: report not written: {e}");
                out.note(npid, true, "Reports can't be taken right now.", n);
            }
        }
    }

    /// A message from another server set, checked like a client's.
    pub fn hub_line(&mut self, body: &[u8], now: u64) -> Out {
        let mut out = Out::default();
        let Ok(v) = serde_json::from_slice::<Value>(body) else { return out };
        let text = |v: &Value| {
            let t = clean(v.as_str()?);
            (!t.is_empty() && t.chars().count() <= TEXT_MAX && blocked(&t).is_none()).then(|| screen(&t))?
        };
        let identity = |v: &Value| v.as_str().filter(|k| k.len() <= 128 && (k.starts_with("t:") || k.starts_with("n:"))).map(str::to_owned);
        if let Some(l) = v.get("line") {
            let (Some(from), Some(body)) = (l["from"].as_str().map(shown).filter(|f| !f.is_empty()), text(&l["text"])) else {
                return out;
            };
            let (Some(npid), Some(key)) = (l["npid"].as_str().filter(|n| n.len() <= 64), identity(&l["key"])) else { return out };
            let title = l["title"].as_str().map(shown);
            let line = self.line("global", &from, title.as_ref(), &body, now);
            if !self.online.contains_key(npid) {
                self.known.insert(npid.to_lowercase(), (npid.to_owned(), key.clone()));
                self.remote.insert(npid.to_lowercase());
            }
            self.keep(&key, &line);
            self.remember_global(&key, &line);
            let all: Vec<String> = self.online.keys().cloned().collect();
            self.deliver(&key, &all, &line, None, "", &mut out);
        } else if let Some(body) = v.get("system").and_then(text) {
            self.system(body.text, now, &mut out);
        } else if let Some(m) = v.get("mute") {
            let (Some(key), Some(until)) = (identity(&m["key"]), m["until"].as_u64()) else { return out };
            let until = until.min(now + MODMUTE_MAX * 60_000);
            if until > now && self.muted(&key, now) < until - now {
                let name = shown(m["name"].as_str().unwrap_or_default());
                self.saved.mutes.insert(key, Mute { until, name });
                self.save();
            }
        } else if let Some(key) = v.get("unmute").and_then(identity) {
            if self.saved.mutes.remove(&key).is_some() {
                self.save();
            }
        }
        out
    }
}

/// The first word and the rest.
fn word(s: &str) -> (&str, &str) {
    s.split_once(' ').unwrap_or((s, ""))
}

fn span(ms: u64) -> String {
    match ms.div_ceil(60_000) {
        1 => "1 minute".into(),
        m if m < 120 => format!("{m} minutes"),
        m => format!("{} hours", m.div_ceil(60)),
    }
}

/// `false`: the folder holds [`REPORTS_MAX`] files already, or [`REPORTS_PER_REPORTER`] whose names end in `by`.
fn write_report(dir: &Path, path: &Path, by: &str, report: &Value) -> std::io::Result<bool> {
    use std::io::Write;
    std::fs::create_dir_all(dir)?;
    let names: Vec<String> =
        std::fs::read_dir(dir)?.filter_map(|e| Some(e.ok()?.file_name().to_string_lossy().into_owned())).collect();
    if names.len() >= REPORTS_MAX || names.iter().filter(|n| n.ends_with(by)).count() >= REPORTS_PER_REPORTER {
        return Ok(false);
    }
    let mut open = std::fs::OpenOptions::new();
    open.write(true).create_new(true);
    #[cfg(unix)]
    std::os::unix::fs::OpenOptionsExt::mode(&mut open, 0o600);
    open.open(path)?.write_all(&serde_json::to_vec_pretty(report)?)?;
    Ok(true)
}

// ── the running service ──────────────────────────────────────────────────────────────────────

/// Activity index → largest fireteam, from the activity framework's `catalog.json` and the generated
/// `worlds/activities.tsv` beside it.
fn activity_limits(framework: &Path) -> HashMap<u16, usize> {
    let read = |p: PathBuf| std::fs::read_to_string(p).unwrap_or_default();
    let catalog: Value = serde_json::from_str(&read(framework.join("catalog.json"))).unwrap_or_default();
    let by_hash: HashMap<u64, usize> = catalog["activities"]
        .as_array()
        .into_iter()
        .flatten()
        .filter_map(|a| Some((a["hash"].as_u64()?, a["max_party"].as_u64()? as usize)))
        .collect();
    read(framework.join("../worlds/activities.tsv"))
        .lines()
        .filter_map(|line| {
            let f: Vec<&str> = line.split('\t').collect();
            let index = f.first()?.parse().ok()?;
            let hash = u64::from_str_radix(f.get(1)?.strip_prefix("0x")?, 16).ok()?;
            let by_type = match f.get(3) {
                Some(t) if ["RAID", "CRUCIBLE", "SOCIAL"].iter().any(|k| t.contains(k)) => FIRETEAM_MAX,
                _ => ACTIVITY_DEFAULT_MAX,
            };
            Some((index, by_hash.get(&hash).copied().filter(|m| *m > 0).unwrap_or(by_type).min(FIRETEAM_MAX)))
        })
        .collect()
}

struct Live {
    limits: HashMap<u16, usize>,
}

impl World for Live {
    fn party(&mut self, npid: &str) -> Option<Party> {
        crate::mp::chat_party(npid)
    }

    fn limit(&mut self, members: &[String]) -> usize {
        members
            .iter()
            .filter_map(|m| crate::mp::chat_activity(m))
            .map(|a| self.limits.get(&a).copied().unwrap_or(ACTIVITY_DEFAULT_MAX))
            .min()
            .unwrap_or(FIRETEAM_MAX)
    }

    fn invitation(&mut self, session: &str, from: &str, to: &str, record: &[u8]) -> Option<String> {
        crate::mp::chat_invite(session, from, to, record)
    }

    fn notify_invite(&mut self, session: &str, invitation: &str, from: &str, to: &str) {
        crate::mp::push_invitation(session, invitation, from, to);
    }
}

fn now_ms() -> u64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_millis() as u64)
}

/// The other server sets (`D1_CHAT_HUB`): a folder of our user's own, one datagram socket per set.
#[cfg(unix)]
mod hub {
    use std::os::unix::fs::{DirBuilderExt, MetadataExt};
    use std::os::unix::net::UnixDatagram;
    use std::path::{Path, PathBuf};

    /// Largest message between sets.
    pub const MAX: usize = 4096;

    pub struct Hub {
        socket: UnixDatagram,
        path: PathBuf,
    }

    impl Hub {
        pub fn open(dir: &Path) -> std::io::Result<Hub> {
            std::fs::DirBuilder::new().recursive(true).mode(0o700).create(dir)?;
            let folder = std::fs::symlink_metadata(dir)?;
            let path = dir.join(format!("chat-{}-{:x}.sock", std::process::id(), super::now_ms()));
            let socket = UnixDatagram::bind(&path)?;
            // Only our own user may reach the sockets: the folder is ours and closed to everyone else.
            if !folder.is_dir() || folder.mode() & 0o077 != 0 || folder.uid() != std::fs::symlink_metadata(&path)?.uid() {
                let _ = std::fs::remove_file(&path);
                return Err(std::io::Error::other("the hub folder must be our own user's, mode 0700"));
            }
            Ok(Hub { socket, path })
        }

        /// To every other set; a socket nobody reads is removed.
        pub fn send(&self, message: &[u8]) {
            if message.len() > MAX {
                return;
            }
            let Ok(out) = UnixDatagram::unbound() else { return };
            let _ = out.set_nonblocking(true);
            for entry in self.path.parent().and_then(|d| std::fs::read_dir(d).ok()).into_iter().flatten().flatten() {
                let to = entry.path();
                if to == self.path || to.extension().is_none_or(|e| e != "sock") {
                    continue;
                }
                if out.send_to(message, &to).is_err_and(|e| e.kind() == std::io::ErrorKind::ConnectionRefused) {
                    let _ = std::fs::remove_file(&to);
                }
            }
        }

        pub fn recv(&self, buf: &mut [u8]) -> std::io::Result<usize> {
            self.socket.recv(buf)
        }
    }
}

#[cfg(not(unix))]
mod hub {
    use std::path::Path;

    pub const MAX: usize = 4096;
    #[allow(dead_code)] // never made: `open` always refuses
    pub struct Hub;

    impl Hub {
        pub fn open(_: &Path) -> std::io::Result<Hub> {
            Err(std::io::ErrorKind::Unsupported.into())
        }
        pub fn send(&self, _: &[u8]) {}
        pub fn recv(&self, _: &mut [u8]) -> std::io::Result<usize> {
            Err(std::io::ErrorKind::Unsupported.into())
        }
    }
}

struct Service {
    chat: Mutex<(Chat, Live)>,
    hub: Option<hub::Hub>,
}

impl Service {
    /// Run `f` and send what it produced.
    fn with(&self, f: impl FnOnce(&mut Chat, &mut Live) -> Out) {
        let out = {
            let mut guard = self.chat.lock().unwrap_or_else(|e| e.into_inner());
            let (chat, world) = &mut *guard;
            f(chat, world)
        };
        for (to, message) in out.to {
            crate::mp::push_mod(&to, message.to_string().as_bytes());
        }
        if let Some(hub) = &self.hub {
            out.hub.iter().for_each(|m| hub.send(m.to_string().as_bytes()));
        }
    }
}

/// `[u32 LE length][sender JSON][message]`.
fn parse_datagram(d: &[u8]) -> Option<(Sender, &[u8])> {
    let len = u32::from_le_bytes(d.get(..4)?.try_into().ok()?) as usize;
    let end = 4usize.checked_add(len)?;
    let sender: Sender = serde_json::from_slice(d.get(4..end)?).ok()?;
    (!sender.npid.is_empty()).then_some((sender, d.get(end..)?))
}

/// The set's secret, once the chat has started.
static SECRET: OnceLock<Option<String>> = OnceLock::new();

/// Whose connection a web API request came over (`None`: nobody's word).
#[derive(Debug, Clone)]
pub(crate) struct Seated(pub(crate) Option<String>);

/// The relay's first line on the web API's seat port; anything else is not the relay.
async fn read_seat(stream: &mut tokio::net::TcpStream, secret: &str) -> Option<Seated> {
    use tokio::io::AsyncReadExt;
    let mut line = Vec::new();
    loop {
        match stream.read_u8().await.ok()? {
            b'\n' => break,
            _ if line.len() == 512 => return None,
            b => line.push(b),
        }
    }
    let v: Value = serde_json::from_slice(&line).ok()?;
    let name = v["name"].as_str().filter(|_| v["secret"].as_str() == Some(secret));
    Some(Seated(name.map(str::to_owned)))
}

pub(crate) struct SeatListener(tokio::sync::mpsc::Receiver<(tokio::net::TcpStream, Seated)>);

impl axum::serve::Listener for SeatListener {
    type Io = tokio::net::TcpStream;
    type Addr = Seated;

    async fn accept(&mut self) -> (Self::Io, Seated) {
        match self.0.recv().await {
            Some(connection) => connection,
            None => std::future::pending().await,
        }
    }

    fn local_addr(&self) -> std::io::Result<Seated> {
        Ok(Seated(None))
    }
}

impl axum::extract::connect_info::Connected<axum::serve::IncomingStream<'_, SeatListener>> for Seated {
    fn connect_info(stream: axum::serve::IncomingStream<'_, SeatListener>) -> Self {
        stream.remote_addr().clone()
    }
}

/// The connections of `listener` that begin with the relay's line.
pub(crate) fn seat_listener(listener: tokio::net::TcpListener, secret: String) -> SeatListener {
    let (tx, rx) = tokio::sync::mpsc::channel(16);
    tokio::spawn(async move {
        loop {
            let Ok((mut stream, _)) = listener.accept().await else {
                tokio::time::sleep(Duration::from_millis(100)).await;
                continue;
            };
            let (tx, secret) = (tx.clone(), secret.clone());
            tokio::spawn(async move {
                let line = tokio::time::timeout(Duration::from_secs(10), read_seat(&mut stream, &secret));
                if let Ok(Some(seat)) = line.await {
                    let _ = tx.send((stream, seat)).await;
                }
            });
        }
    });
    SeatListener(rx)
}

/// `D1_CHAT_SEAT_BIND`: the web API once more, where the relay says whose each connection is, so that the sessions a
/// player makes and joins there count for fireteam chat.
pub fn serve_web_seat(app: axum::Router) {
    let Some(secret) = SECRET.get().cloned().flatten() else { return };
    let Ok(addr) = std::env::var("D1_CHAT_SEAT_BIND") else { return };
    let Some(addr) = addr.trim().parse::<SocketAddr>().ok().filter(|a| a.ip().is_loopback()) else {
        return warn!("⛔ D1_CHAT_SEAT_BIND needs a loopback address:port: no fireteam chat");
    };
    let seated = |axum::extract::ConnectInfo(seat): axum::extract::ConnectInfo<Seated>,
                  request: axum::extract::Request,
                  next: axum::middleware::Next| async move {
        match seat.0 {
            Some(name) => crate::mp::SEAT.scope(name, next.run(request)).await,
            None => next.run(request).await,
        }
    };
    let app = app.layer(axum::middleware::from_fn(seated));
    tokio::spawn(async move {
        let listener = match tokio::net::TcpListener::bind(addr).await {
            Ok(l) => l,
            Err(e) => return warn!("⛔ chat: cannot bind {addr}: {e}"),
        };
        let _ = axum::serve(seat_listener(listener, secret), app.into_make_service_with_connect_info::<Seated>()).await;
    });
}

/// Anyone on this machine can send to the loopback port: with a secret set, only datagrams that carry it count.
fn from_shadnet(sender: &Sender, secret: Option<&str>) -> bool {
    secret.is_none() || sender.secret.as_deref() == secret
}

/// Start the chat if `D1_CHAT=1`.
pub fn start() {
    if !crate::env_flag("D1_CHAT", false) {
        return;
    }
    let var = |k: &str| std::env::var(k).ok().filter(|v| !v.trim().is_empty());
    if !crate::mp::enabled() {
        return warn!("⛔ D1_CHAT=1 needs D1_MP=1: no chat");
    }
    let Some(addr) = var("D1_CHAT_BIND").and_then(|a| a.trim().parse::<SocketAddr>().ok()).filter(|a| a.ip().is_loopback())
    else {
        return warn!("⛔ D1_CHAT=1 needs D1_CHAT_BIND, a loopback address:port: no chat");
    };
    let secret = var("D1_CHAT_SECRET_FILE").and_then(|p| std::fs::read_to_string(p.trim()).ok());
    let secret = secret.map(|s| s.trim().to_owned()).filter(|s| !s.is_empty());
    if secret.is_none() && crate::env_flag("D1_CHAT_VOUCHED", false) {
        return warn!("⛔ D1_CHAT_VOUCHED=1 needs D1_CHAT_SECRET_FILE: no chat");
    }
    SECRET.get_or_init(|| secret.clone());
    let socket = match UdpSocket::bind(addr) {
        Ok(s) => s,
        Err(e) => return warn!("⛔ chat: cannot bind {addr}: {e}"),
    };
    let cfg = Config {
        roles: var("D1_CHAT_ROLES").map(PathBuf::from),
        state: var("D1_CHAT_STATE").map(PathBuf::from),
        reports: var("D1_CHAT_REPORTS").map(PathBuf::from),
        vouched_only: crate::env_flag("D1_CHAT_VOUCHED", false),
        join: crate::env_flag("D1_CHAT_JOIN", false),
    };
    if let Some(dir) = cfg.state.as_ref().and_then(|p| p.parent()) {
        if let Err(e) = std::fs::create_dir_all(dir) {
            warn!("⚠ chat: {}: {e}", dir.display());
        }
    }
    let hub = var("D1_CHAT_HUB").and_then(|dir| {
        hub::Hub::open(Path::new(&dir)).map_err(|e| warn!("⚠ chat: no hub in {dir}: {e}")).ok()
    });
    let limits = crate::mp::playlists_path().and_then(|p| p.parent().map(activity_limits)).unwrap_or_default();
    warn!("⭐ D1_CHAT=1: chat on {addr}, {} activity sizes, hub {}", limits.len(), if hub.is_some() { "on" } else { "off" });
    let service = Arc::new(Service { chat: Mutex::new((Chat::new(cfg), Live { limits })), hub });

    let s = service.clone();
    std::thread::spawn(move || {
        let mut buf = vec![0u8; REQUEST_MAX + 1024];
        loop {
            let Ok(n) = socket.recv(&mut buf) else {
                std::thread::sleep(Duration::from_millis(100));
                continue;
            };
            if let Some((sender, body)) = parse_datagram(&buf[..n]).filter(|(s, _)| from_shadnet(s, secret.as_deref())) {
                s.with(|chat, world| chat.handle(sender, body, now_ms(), world));
            }
        }
    });
    let s = service.clone();
    std::thread::spawn(move || loop {
        std::thread::sleep(Duration::from_secs(5));
        s.with(|chat, world| chat.tick(now_ms(), world));
    });
    if service.hub.is_some() {
        std::thread::spawn(move || {
            let mut buf = vec![0u8; hub::MAX];
            while let Some(hub) = &service.hub {
                match hub.recv(&mut buf) {
                    Ok(n) => service.with(|chat, _| chat.hub_line(&buf[..n], now_ms())),
                    Err(_) => std::thread::sleep(Duration::from_millis(100)),
                }
            }
        });
    }
}

#[cfg(test)]
#[path = "chat_tests.rs"]
mod tests;
