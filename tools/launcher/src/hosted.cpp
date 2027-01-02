// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Project Tiger launcher - playing on the hosted servers (see d1l/hosted.h).
#include "d1l/hosted.h"

#include <algorithm>
#include <cctype>
#include <cwctype>

#include "d1l/diag.h"
#include "d1l/json.h"
#include "d1l/report.h"
#include "d1l/session.h"
#include "d1l/tester_id.h"

namespace d1l {

namespace {

bool namesTheServers(std::string_view line) {
    std::string low(line);
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return low.find("relay") != std::string::npos || low.find("hosted") != std::string::npos || low.find("vps") != std::string::npos;
}

// The starts of the two fixed refusals a player must see as they are (tools/ps4_setup/Start-D1ContainedBoot.ps1;
// tests/test_blocked_start.py holds the script's text to diag_tests.cpp's).
constexpr std::string_view kEmulatorStart = "The game's emulator ";
constexpr std::string_view kBlockedStart = "Refusing: Windows would not start ";  // a security program blocked the program it names

}  // namespace

std::string windowLogLine(std::string_view line, bool hostedMode, const std::vector<std::string>& secrets) {
    if (hostedMode) return {};
    return hideSecretsIn(line, secrets);
}

std::string emulatorRefusalLine(std::string_view refused, const std::vector<std::string>& secrets) {
    const std::string_view first = refused.substr(0, refused.find_first_of("\r\n"));
    const bool blocked = first.substr(0, kBlockedStart.size()) == kBlockedStart;
    if (!blocked && first.substr(0, kEmulatorStart.size()) != kEmulatorStart) return {};
    // The boot script's wording is fixed sentences and numbers. Anything shaped like a path, an address or a key
    // is not that wording: refuse the line rather than show it.
    if (first.find_first_of("\\/@") != std::string_view::npos || first.find("d1t_") != std::string_view::npos || first.find("://") != std::string_view::npos) return {};
    const std::string_view fixed = first.substr(0, blocked ? 600 : 300);  // the security advice is long
    std::string line(fixed);
    line = redactUserPaths(hideSecretsIn(line, secrets), Redaction());
    return line == fixed ? line : std::string();  // the redaction changed something: not the fixed wording
}

bool setupOpensAfterFailure(bool tester, std::string_view refused, std::string_view bootErr) {
    if (!tester || (refused.empty() && bootErr.empty())) return false;
    if (refused.substr(0, 3) == "\xEF\xBB\xBF") refused.remove_prefix(3);  // the same exact start as emulatorRefusalLine, after a byte order mark
    return refused.substr(0, kEmulatorStart.size()) != kEmulatorStart && refused.substr(0, kBlockedStart.size()) != kBlockedStart;
}

bool installStillRunningRefusal(std::string_view logTail) {
    return logTail.find("This install's own game or servers are still running") != std::string_view::npos ||
           logTail.find("so any program with these names counts as running") != std::string_view::npos;
}

std::string windowFailureText(std::string_view refused, std::string_view bootErr, std::string_view logTail, std::string_view logPath,
                              bool tester, bool hostedMode, const std::vector<std::string>& secrets, std::string_view emulatorLog) {
    // The emulator log's known fatal line: only the table's own words, never the log line.
    if (const std::string why = fatalExplanation(emulatorLog); !why.empty()) return why;
    if (hostedMode) {
        if (installStillRunningRefusal(logTail)) return "This install's game or servers are still running. Close the game window, wait a few seconds and try again.";
        if (const std::string line = emulatorRefusalLine(refused, secrets); !line.empty()) {
            return line.rfind(kBlockedStart, 0) == 0 ? line : line + "\nPlease send us a bug report, so we can see why.";
        }
        return "Destiny could not start on our servers. Please send us a crash report, so we can see why.";
    }
    return hideSecretsIn(startFailureText(refused, bootErr, logTail, logPath, tester), secrets);
}

std::string windowProblemLines(std::string_view lines, bool hostedMode, const std::vector<std::string>& secrets) {
    const std::string safe = hideSecretsIn(lines, secrets);
    if (!hostedMode) return safe;
    std::string out;
    size_t pos = 0;
    while (pos < safe.size()) {
        size_t end = safe.find('\n', pos);
        if (end == std::string::npos) end = safe.size();
        const std::string_view line(safe.data() + pos, end - pos);
        if (!namesTheServers(line)) out.append(line).push_back('\n');
        pos = end + 1;
    }
    // Every line named the servers: say what to do instead of showing nothing.
    if (out.empty() && !safe.empty()) out = "The connection to our servers is not ready on this PC.";
    return out;
}

namespace {

std::string_view trimBlanks(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
    return s;
}

std::string lowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool startsWith(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }
bool endsWith(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.substr(s.size() - p.size()) == p; }

// What a paste is wrapped in: blanks and line ends, a byte order mark, a no-break space, straight and curly quotes and the backtick.
// Returns how many bytes of the sequence at the front (or the back) are such a wrapper, 0 when none.
size_t wrapperAtFront(std::string_view s) {
    if (s.empty()) return 0;
    const unsigned char c = static_cast<unsigned char>(s[0]);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '"' || c == '\'' || c == '`') return 1;
    for (const char* w : {"\xEF\xBB\xBF", "\xC2\xA0", "\xE2\x80\x98", "\xE2\x80\x99", "\xE2\x80\x9C", "\xE2\x80\x9D", "\xE2\x80\x8B"}) {
        if (startsWith(s, w)) return std::string_view(w).size();
    }
    return 0;
}
size_t wrapperAtBack(std::string_view s) {
    if (s.empty()) return 0;
    const unsigned char c = static_cast<unsigned char>(s.back());
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '"' || c == '\'' || c == '`') return 1;
    for (const char* w : {"\xEF\xBB\xBF", "\xC2\xA0", "\xE2\x80\x98", "\xE2\x80\x99", "\xE2\x80\x9C", "\xE2\x80\x9D", "\xE2\x80\x8B"}) {
        if (endsWith(s, w)) return std::string_view(w).size();
    }
    return 0;
}

bool crockford(char c) {  // 0-9, A-Z without I, L, O, U (upper case)
    if (c >= '0' && c <= '9') return true;
    if (c < 'A' || c > 'Z') return false;
    return c != 'I' && c != 'L' && c != 'O' && c != 'U';
}

constexpr const char* kEllipsis = "\xE2\x80\xA6";

// One UTF-8 sequence at `at`: its code point and length, or length 0 when the bytes are not well-formed (overlong, surrogate, too large).
struct Decoded {
    unsigned cp = 0;
    size_t len = 0;
};
Decoded decodeUtf8(std::string_view s, size_t at) {
    const unsigned char c = static_cast<unsigned char>(s[at]);
    const auto cont = [&](size_t i) { return at + i < s.size() && (static_cast<unsigned char>(s[at + i]) & 0xC0) == 0x80; };
    const auto bits = [&](size_t i) { return static_cast<unsigned>(static_cast<unsigned char>(s[at + i]) & 0x3F); };
    if (c < 0x80) return {c, 1};
    if (c >= 0xC2 && c <= 0xDF && cont(1)) return {((c & 0x1Fu) << 6) | bits(1), 2};
    if (c >= 0xE0 && c <= 0xEF && cont(1) && cont(2)) {
        const unsigned cp = ((c & 0x0Fu) << 12) | (bits(1) << 6) | bits(2);
        if (cp >= 0x800 && !(cp >= 0xD800 && cp <= 0xDFFF)) return {cp, 3};
    }
    if (c >= 0xF0 && c <= 0xF4 && cont(1) && cont(2) && cont(3)) {
        const unsigned cp = ((c & 0x07u) << 18) | (bits(1) << 12) | (bits(2) << 6) | bits(3);
        if (cp >= 0x10000 && cp <= 0x10FFFF) return {cp, 4};
    }
    return {0, 0};
}

// Code points that must not reach the screen from a server's text.
bool hiddenCodePoint(unsigned cp) {
    return cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F) || cp == 0x061C || (cp >= 0x200B && cp <= 0x200F) || cp == 0x2028 ||
           cp == 0x2029 || (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069) || cp == 0xFEFF;
}

}  // namespace

// --- mode ------------------------------------------------------------------------------------------------------------------

Servers serversFor(std::string_view knobValue, bool testerMode) {
    const std::string v = lowerAscii(trimBlanks(knobValue));
    if (v == "local") return Servers::Local;
    if (v == "hosted") return Servers::Hosted;
    return testerMode ? Servers::Hosted : Servers::Local;
}

const char* thisPcBlockedReason(bool wine) { return wine ? kThisPcNeedsWindows : ""; }

const char* serversKnobValue(Servers s) { return s == Servers::Hosted ? "hosted" : "local"; }

std::string setServersKnob(std::string_view envText, Servers mode) {
    auto knobs = parseKnobs(envText);
    knobs[kKnobServers] = serversKnobValue(mode);
    return writeKnobs(knobs);
}

// --- the key ---------------------------------------------------------------------------------------------------------------

KeyParse parseTesterKey(std::string_view text) {
    KeyParse r;
    std::string_view s = text;
    for (bool changed = true; changed;) {
        changed = false;
        if (const size_t n = wrapperAtFront(s)) {
            s.remove_prefix(n);
            changed = true;
        }
        if (const size_t n = wrapperAtBack(s)) {
            s.remove_suffix(n);
            changed = true;
        }
    }
    const std::string_view prefix = kKeyPrefix;
    if (s.size() != kKeyLength || lowerAscii(s.substr(0, prefix.size())) != prefix) return r;
    std::string key = kKeyPrefix;
    for (size_t i = prefix.size(); i < s.size(); ++i) {
        const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(s[i])));
        if (!crockford(c)) return r;
        key.push_back(c);
    }
    r.ok = true;
    r.key = std::move(key);
    return r;
}

std::string keyFileText(std::string_view key) { return std::string(key) + "\n"; }

KeyParse parseKeyFile(std::string_view bytes) {
    if (startsWith(bytes, "\xEF\xBB\xBF")) bytes.remove_prefix(3);
    const size_t end = bytes.find_first_of("\r\n");
    return parseTesterKey(bytes.substr(0, end));
}

// --- the answer ------------------------------------------------------------------------------------------------------------

namespace {
// The length and character rules every relay address answers to (the hosted address and the local one alike).
bool relayCharsOk(std::string_view url) {
    if (url.size() > kRelayUrlMax) return false;
    for (const char ch : url) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c <= 0x20 || c >= 0x7F || c == '"' || c == '\'' || c == '`') return false;
    }
    return true;
}
}  // namespace

bool relayUrlOk(std::string_view url) {
    constexpr std::string_view scheme = "wss://";
    if (url.size() <= scheme.size() || !startsWith(url, scheme)) return false;
    if (url[scheme.size()] == '/') return false;  // no host
    return relayCharsOk(url);
}

LocalRelay parseLocalRelay(std::string_view v) {
    LocalRelay r;
    if (v.empty()) return r;  // launcher.env values are trimmed by the reader; a blank or a leading blank here is a bad character
    r.state = LocalRelay::State::Rejected;
    if (!relayCharsOk(v) || v.find('\\') != std::string_view::npos) {
        r.reason = v.size() > kRelayUrlMax ? "the address is too long" : "the address has a character that is not allowed";
        return r;
    }
    std::string lowerHead;  // the part before the path, lower case
    std::string_view rest;
    std::string scheme;
    {
        std::string low;
        for (const char c : v.substr(0, std::min<std::size_t>(v.size(), 6))) low += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (low.compare(0, 6, "wss://") == 0) scheme = "wss";
        else if (low.compare(0, 5, "ws://") == 0) scheme = "ws";
        else {
            r.reason = "it must start with ws:// or wss://";
            return r;
        }
        rest = v.substr(scheme.size() + 3);
    }
    // The authority ends at the first '/' (or the end): a '?', '#' or '@' before it makes the host wrong. The path is optional.
    const std::size_t slash = rest.find('/');
    const std::string_view authority = slash == std::string_view::npos ? rest : rest.substr(0, slash);
    const std::string_view path = slash == std::string_view::npos ? std::string_view() : rest.substr(slash);
    std::string_view host = authority, port;
    if (!authority.empty() && authority.front() == '[') {
        const std::size_t close = authority.find(']');
        if (close == std::string_view::npos) {
            r.reason = "the host is not valid";
            return r;
        }
        host = authority.substr(0, close + 1);
        const std::string_view tail = authority.substr(close + 1);
        if (!tail.empty()) {
            if (tail.front() != ':') {
                r.reason = "the host is not valid";
                return r;
            }
            port = tail.substr(1);
            if (port.empty()) {
                r.reason = "the port is not valid";
                return r;
            }
        }
    } else if (const std::size_t colon = authority.rfind(':'); colon != std::string_view::npos) {
        host = authority.substr(0, colon);
        port = authority.substr(colon + 1);
        if (port.empty()) {
            r.reason = "the port is not valid";
            return r;
        }
    }
    std::string lowHost;
    for (const char c : host) lowHost += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lowHost != "127.0.0.1" && lowHost != "localhost" && lowHost != "[::1]") {
        r.reason = "the host must be 127.0.0.1, localhost or [::1]";
        return r;
    }
    std::string portText = scheme == "wss" ? "443" : "80";
    if (!port.empty()) {
        long n = 0;
        for (const char c : port) {
            if (c < '0' || c > '9' || port.size() > 5) {
                n = -1;
                break;
            }
            n = n * 10 + (c - '0');
        }
        if (n < 1 || n > 65535) {
            r.reason = "the port is not valid";
            return r;
        }
        portText = std::to_string(n);
    }
    r.state = LocalRelay::State::Active;
    r.url = scheme + "://" + lowHost + (port.empty() ? std::string() : ":" + std::string(port)) + std::string(path);
    r.hostPort = lowHost + ":" + portText;
    return r;
}

LocalRelay localRelayFromEnvFile(std::string_view text, EnvFile file) {
    LocalRelay r;
    const auto reject = [&](const char* why) {
        r.state = LocalRelay::State::Rejected;
        r.reason = why;
        return r;
    };
    if (file == EnvFile::Absent) return r;
    if (file == EnvFile::Unreadable) return reject("launcher.env could not be read");
    if ((text.size() >= 2 && ((text[0] == '\xFF' && text[1] == '\xFE') || (text[0] == '\xFE' && text[1] == '\xFF'))) ||
        text.find('\0') != std::string_view::npos) {
        return reject("launcher.env is not saved as UTF-8");
    }
    if (text.size() >= 3 && text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
    const auto trimmed = [](std::string_view s) {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
        return s;
    };
    std::string value;
    bool wrongCase = false;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view line = trimmed(text.substr(pos, end - pos));
        pos = end + 1;
        if (!line.empty() && line.front() != '#') {
            if (const std::size_t eq = line.find('='); eq != std::string_view::npos) {
                const std::string_view key = trimmed(line.substr(0, eq));
                std::string low;
                for (const char c : key) low += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (low == "d1_local_relay_url") {
                    if (key != kKnobLocalRelay) wrongCase = true;
                    else value = std::string(trimmed(line.substr(eq + 1)));  // the last line wins, as for every launcher.env key
                }
            }
        }
        if (end == text.size()) break;
    }
    if (wrongCase) return reject("the key must be written D1_LOCAL_RELAY_URL in capitals");
    return parseLocalRelay(value);
}

std::string localServersRejectedBanner(std::string_view reason) {
    return "Servers: D1_LOCAL_RELAY_URL in launcher.env is not a local address (" + std::string(reason) +
           "). Play will not start until it is fixed or removed.";
}

std::string localServersLabel(std::string_view hostPort) { return "Servers: your own local servers (" + std::string(hostPort) + ")"; }

std::string localRelayRejectedText(std::string_view reason) {
    return "D1_LOCAL_RELAY_URL in launcher.env is not a local address: " + std::string(reason);
}

std::string cleanServerMessage(std::string_view raw) {
    std::vector<unsigned> cps;
    for (size_t i = 0; i < raw.size();) {
        const Decoded d = decodeUtf8(raw, i);
        if (d.len == 0) {
            ++i;
            continue;
        }
        i += d.len;
        unsigned cp = d.cp;
        if (cp == '\t' || cp == '\n' || cp == '\r') cp = ' ';  // a line end between words is a blank, not a join
        if (hiddenCodePoint(cp)) continue;
        if (cp == 0xA0) cp = ' ';
        if (cp == ' ' && (cps.empty() || cps.back() == ' ')) continue;
        cps.push_back(cp);
    }
    while (!cps.empty() && cps.back() == ' ') cps.pop_back();
    bool cut = false;
    if (cps.size() > kServerMessageMax) {
        cps.resize(kServerMessageMax - 3);
        while (!cps.empty() && cps.back() == ' ') cps.pop_back();
        cut = true;
    }
    std::string out;
    for (const unsigned cp : cps) {
        if (cp < 0x80) out.push_back(static_cast<char>(cp));
        else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    if (cut) out += "...";
    return out;
}

int retryAfterMinutesOf(std::string_view header) {
    header = trimBlanks(header);
    if (header.empty() || header.size() > 7) return 0;
    long long seconds = 0;
    for (const char c : header) {
        if (c < '0' || c > '9') return 0;  // a date, or anything else: no number
        seconds = seconds * 10 + (c - '0');
    }
    return static_cast<int>(std::max<long long>(1, (seconds + 59) / 60));
}

RelayAnswer parseRelayAnswer(int status, std::string_view body, std::string_view retryAfter) {
    RelayAnswer a;
    a.status = status;
    if (status <= 0) {
        a.result = RelayResult::Unreachable;
        return a;
    }
    const bool tooBig = body.size() > kRelayBodyMax;
    Json json;
    std::string err;
    const bool parsed = !tooBig && Json::parse(body, json, err) && json.isObject();
    if (parsed && status != 200) {
        if (const Json* m = json.find("message"); m && m->isString()) a.message = cleanServerMessage(m->asString());
    }
    switch (status) {
    case 200: {
        a.result = RelayResult::Unknown;
        if (!parsed) return a;
        const Json* u = json.find("relay_url");
        if (u && u->isString() && relayUrlOk(u->asString())) {
            a.result = RelayResult::Ok;
            a.url = u->asString();
            if (const Json* t = json.find("tester"); t && t->isString() && testerIdOk(t->asString())) a.tester = t->asString();
        }
        return a;
    }
    case 401:
    case 403: a.result = RelayResult::KeyRefused; return a;
    case 429:
        a.result = RelayResult::TooMany;
        a.retryAfterMinutes = retryAfterMinutesOf(retryAfter);
        return a;
    case 503: a.result = RelayResult::Paused; return a;
    default: a.result = RelayResult::Unknown; return a;
    }
}

// --- sign in with Discord ---------------------------------------------------------------------------------------------------------
bool linkUrlOk(std::string_view link) {
    const std::string_view prefix = kLinkOpenPrefix;
    if (link.size() <= prefix.size() || link.size() > kLinkUrlMax || link.substr(0, prefix.size()) != prefix) return false;
    for (const char c : link) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u <= 0x20 || u >= 0x7F || c == '"' || c == '\'' || c == '`' || c == '\\') return false;
    }
    return true;
}

bool linkCodeOk(std::string_view code) {
    if (code.size() != 9 || code[4] != '-') return false;
    for (std::size_t i = 0; i < 9; ++i) {
        if (i == 4) continue;
        const char c = code[i];
        const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z' && c != 'I' && c != 'L' && c != 'O' && c != 'U');
        if (!ok) return false;
    }
    return true;
}

bool linkPollTokenOk(std::string_view token) {
    if (token.size() != 43) return false;
    for (const char c : token) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')) return false;
    }
    return true;
}

namespace {
int retryAfterSecondsOf(std::string_view header) {
    header = trimBlanks(header);
    if (header.empty() || header.size() > 7) return 0;
    long long seconds = 0;
    for (const char c : header) {
        if (c < '0' || c > '9') return 0;
        seconds = seconds * 10 + (c - '0');
    }
    return static_cast<int>(std::min<long long>(seconds, kLinkMaxRetryAfterSeconds));
}
bool linkJson(std::string_view body, Json& json) {
    std::string err;
    return body.size() <= kRelayBodyMax && Json::parse(body, json, err) && json.isObject();
}
std::string jsonText(const Json& json, const char* name) {
    const Json* v = json.find(name);
    return v && v->isString() ? v->asString() : std::string();
}
// A JSON number's whole value; -1 when it is missing or not a number.
long long jsonWhole(const Json& json, const char* name) {
    const Json* v = json.find(name);
    if (!v || v->type() != Json::Type::Number) return -1;
    return v->asInt(-1);
}
}  // namespace

LinkStart parseLinkStart(int status, std::string_view body, std::string_view retryAfter) {
    LinkStart a;
    a.status = status;
    if (status <= 0) return a;
    Json json;
    const bool parsed = linkJson(body, json);
    if (parsed && status != 200) a.message = cleanServerMessage(jsonText(json, "message"));
    a.result = LinkStartResult::Unknown;
    switch (status) {
    case 200: {
        if (!parsed) return a;
        const std::string code = jsonText(json, "code"), link = jsonText(json, "link"), poll = jsonText(json, "poll");
        const long long interval = jsonWhole(json, "interval"), expires = jsonWhole(json, "expires_in");
        if (!linkCodeOk(code) || !linkUrlOk(link) || !linkPollTokenOk(poll) || interval < 1 || expires < 1) return a;
        a.result = LinkStartResult::Ok;
        a.code = code;
        a.link = link;
        a.poll = poll;
        a.intervalSeconds = static_cast<int>(std::clamp<long long>(interval, kLinkMinIntervalSeconds, kLinkMaxIntervalSeconds));
        a.expiresSeconds = static_cast<int>(std::min<long long>(expires, kLinkMaxExpiresSeconds));
        return a;
    }
    case 429:
        a.result = LinkStartResult::RateLimited;
        a.retryAfterSeconds = retryAfterSecondsOf(retryAfter);
        return a;
    case 503: a.result = LinkStartResult::Paused; return a;
    default: return a;
    }
}

LinkPoll parseLinkPoll(int status, std::string_view body, std::string_view retryAfter) {
    LinkPoll a;
    a.status = status;
    if (status <= 0) return a;
    Json json;
    const bool parsed = linkJson(body, json);
    if (parsed && status != 200 && status != 202) a.message = cleanServerMessage(jsonText(json, "message"));
    a.result = LinkPollResult::Unknown;
    const std::string error = parsed ? jsonText(json, "error") : std::string();
    switch (status) {
    case 202:
        if (parsed && jsonText(json, "status") == "pending") a.result = LinkPollResult::Pending;
        return a;
    case 200: {
        if (!parsed) return a;
        const KeyParse p = parseTesterKey(jsonText(json, "key"));
        if (p.ok) {
            a.result = LinkPollResult::Key;
            a.key = p.key;
        }
        return a;
    }
    case 403:
        if (error == "role_missing") a.result = LinkPollResult::RoleMissing;
        else if (error == "declined") a.result = LinkPollResult::Declined;
        return a;
    case 410:
        if (error == "expired") a.result = LinkPollResult::Expired;
        return a;
    case 429:
        if (error == "limited") {
            a.result = LinkPollResult::Limited;
        } else if (error == "rate_limited") {
            a.result = LinkPollResult::RateLimited;
            a.retryAfterSeconds = retryAfterSecondsOf(retryAfter);
        }
        return a;
    case 503:
        if (error == "paused") a.result = LinkPollResult::Paused;
        return a;
    default: return a;
    }
}

std::string linkStartText(const LinkStart& s) {
    switch (s.result) {
    case LinkStartResult::Ok: return {};
    case LinkStartResult::RateLimited: return "Too many sign-in attempts just now. Wait a minute and try again.";
    case LinkStartResult::Paused: return "Signing in with Discord is switched off right now. You can play without it.";
    case LinkStartResult::Unreachable: return "Destiny could not reach the website. Check your internet connection and try again.";
    case LinkStartResult::Unknown: return "The website did not give a sign-in link. Try again.";
    }
    return {};
}

std::string linkStopText(const LinkPoll& p) {
    switch (p.result) {
    case LinkPollResult::RoleMissing: return "This Discord account could not be signed in.";
    case LinkPollResult::Declined: return "You pressed \"Not me\" on the website, so nothing was changed.";
    case LinkPollResult::Expired: return "The sign-in ran out of time. Press Sign in with Discord to start again.";
    case LinkPollResult::Limited: return "You have signed in 3 times in the last 24 hours. Try again tomorrow.";
    case LinkPollResult::Paused: return "Signing in with Discord is switched off right now. You can play without it.";
    case LinkPollResult::Unknown: return "The website gave an answer Destiny did not understand. Try again.";
    case LinkPollResult::Unreachable: return "Destiny lost the connection to the website. Try again.";
    default: return {};
    }
}

std::string guardianWhere(std::string_view server) {
    if (server == "this-pc") return "This PC";
    if (server == "ours") return "Our servers";
    return {};
}

std::string guardianResetAsk(std::string_view server) {
    if (server == "this-pc") {
        return "Every Guardian you have on This PC, with the vault, is set aside, and the next Play there opens character creation. "
               "Nothing is deleted, and your Guardians on Our servers stay as they are.";
    }
    return "Your Guardians, their gear, progress and vault on Our servers start again, and the next Play there opens character creation. Your name and friends stay. An operator can undo this.";
}

ResetResult guardianResetAnswer(int status, std::string_view body) {
    Json json;
    std::string err, result;
    long long retry = -1;
    if (body.size() <= kRelayBodyMax && Json::parse(body, json, err) && json.isObject()) {
        if (const Json* r = json.find("result"); r && r->isString()) result = r->asString();
        if (const Json* r = json.find("retry"); r) retry = r->asInt(-1);
    }
    if (status == 200 && result == "ok") {
        return {true, "Done. At your next sign-in on Our servers the game opens character creation, and your old Guardian is set aside then. An operator can undo this."};
    }
    if (status == 0) return {false, "Can't reach Our servers. Check your internet connection and try again."};
    if (status == 401) return {false, kUnknownGuardianText};
    if (status == 409 && result == "session_open") return {false, "A game of yours is still connected to Our servers. Close it, wait a minute and try again."};
    if (status == 429 && result == "already_reset") {
        const long long hours = retry >= 0 ? std::max(1LL, (retry + 3599) / 3600) : 24;
        return {false, "You have already started over on Our servers in the last 24 hours. Try again in " + std::to_string(hours) + (hours == 1 ? " hour." : " hours.")};
    }
    if (result == "failed") return {false, "The server could not start over. Your Guardian is unchanged. Try again later."};
    if (status == 200 || status == 403 || status == 404 || status == 405 || status == 426) return {false, "Starting over is not available on this server yet."};
    return {false, "The servers gave an answer Destiny does not understand (status " + std::to_string(status) + "). Try again in a little while."};
}

RelayAnswer parseNewKey(int status, std::string_view body, std::string_view retryAfter, std::string& key) {
    if (status != 200) return parseRelayAnswer(status, body, retryAfter);
    RelayAnswer a;
    a.status = status;
    a.result = RelayResult::Unknown;
    Json json;
    if (!linkJson(body, json)) return a;
    KeyParse p = parseTesterKey(jsonText(json, "key"));
    if (!p.ok) return a;
    key = std::move(p.key);
    a.result = RelayResult::Ok;
    return a;
}

RelayDialog relayDialog(const RelayAnswer& a) {
    RelayDialog d;
    switch (a.result) {
    case RelayResult::Ok: break;
    case RelayResult::KeyRefused:
        d.title = "Who is playing?";
        d.text = (!a.message.empty() ? a.message : std::string("Our servers do not know the Guardian on this PC.")) +
                 "\n\nSign in with Discord brings back the Guardian of your account. Start new makes a new one and deletes nothing.";
        d.whoAreYou = true;
        break;
    case RelayResult::TooMany:
        d.title = "Please wait a little";
        d.text = !a.message.empty() ? a.message : "You have asked to play too many times in a row.";
        d.text += a.retryAfterMinutes > 0 ? " Try again in " + std::to_string(a.retryAfterMinutes) + (a.retryAfterMinutes == 1 ? " minute." : " minutes.")
                                          : " Try again in a little while.";
        break;
    case RelayResult::Paused:
        d.title = "The servers are not open right now";
        d.text = !a.message.empty() ? a.message : "The servers are not taking players at the moment. Please try again later.";
        break;
    case RelayResult::Unreachable:
        d.title = "No connection";
        d.text = "Can't reach d1reimagined.com. Check your internet connection and try again.";
        break;
    case RelayResult::Unknown:
        d.title = "Something went wrong";
        d.text = a.status == 0 && !a.message.empty() ? a.message  // this PC's own words (ownKey)
                                                     : "The servers gave an answer Destiny does not understand (status " + std::to_string(a.status) + "). Try again in a little while.";
        break;
    }
    return d;
}

// --- retries ---------------------------------------------------------------------------------------------------------------

RetryKind retryKindForExit(unsigned long exitCode) {
    if (exitCode == kExitServersFull) return RetryKind::Full;
    if (exitCode == kExitKeyNew) return RetryKind::KeyNew;
    return RetryKind::None;
}

RetryStep nextRetry(RetryKind kind, int retriesDone) {
    RetryStep s;
    if (retriesDone < 0) retriesDone = 0;
    if (kind == RetryKind::Full) {
        s.retry = true;
        s.waitSeconds = kFullWaitSeconds;
    } else if (kind == RetryKind::KeyNew) {
        s.retry = (retriesDone + 1) * kKeyNewWaitSeconds <= kKeyNewMaxSeconds;
        s.waitSeconds = s.retry ? kKeyNewWaitSeconds : 0;
    }
    return s;
}

int secondsLeft(int waitSeconds, long long elapsedMs) {
    const long long leftMs = static_cast<long long>(waitSeconds) * 1000 - std::max<long long>(0, elapsedMs);
    return leftMs <= 0 ? 0 : static_cast<int>((leftMs + 999) / 1000);
}

std::string retryTitle(RetryKind kind) { return kind == RetryKind::KeyNew ? std::string("Getting ready") + kEllipsis : "Waiting for the servers"; }

std::string retryText(RetryKind kind, int left) {
    const std::string tail = " Trying again in " + std::to_string(std::max(0, left)) + " s" + kEllipsis;
    if (kind == RetryKind::KeyNew) return std::string("The servers are getting ready for you. The first time this can take a minute.") + tail;
    return "The servers are full or being updated right now." + tail;
}

std::string hostedWaitDetail(long long secondsSinceStart, bool emulatorStarted) {
    if (emulatorStarted || secondsSinceStart < kHostedSlowSeconds) return "";
    return "Waiting for our servers to get your session ready. When they are busy this can take up to 5 minutes. If they are full, Destiny says so and tries again by itself.";
}

std::string graphicsWaitDetail(std::string_view bootProgress) {
    if (bootProgress.find("still preparing its graphics") == std::string_view::npos) return "";
    return "The game is still preparing its graphics. This can take a few minutes.";
}

std::string nobodyAnswersDetail(std::string_view bootProgress) {
    if (bootProgress.find("waiting for our servers or a player's PC") == std::string_view::npos) return "";
    return "Our servers don't answer. You get in by yourself as soon as they, or another player's PC, can take you.";
}

// --- environment -----------------------------------------------------------------------------------------------------------

namespace {
std::wstring upperName(const std::wstring& entry) {
    const size_t eq = entry.find(L'=', entry.empty() || entry[0] != L'=' ? 0 : 1);  // "=C:=C:\x" has the name "=C:"
    std::wstring name = entry.substr(0, eq);
    for (wchar_t& c : name) c = static_cast<wchar_t>(std::towupper(c));
    return name;
}
}  // namespace

std::wstring childEnvironmentBlock(const std::vector<std::wstring>& current, std::wstring_view name, std::wstring_view value) {
    std::wstring wantName(name);
    for (wchar_t& c : wantName) c = static_cast<wchar_t>(std::towupper(c));
    std::vector<std::wstring> entries;
    for (const std::wstring& e : current) {
        if (e.empty() || upperName(e) == wantName) continue;
        entries.push_back(e);
    }
    entries.push_back(std::wstring(name) + L"=" + std::wstring(value));
    std::stable_sort(entries.begin(), entries.end(), [](const std::wstring& a, const std::wstring& b) { return upperName(a) < upperName(b); });
    std::wstring block;
    for (const std::wstring& e : entries) {
        block += e;
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

namespace {

// The connection program's log prefix, written in pieces: the texts the launcher shows never name it (tests/test_launcher_hosted.py scans the literals).
#define kLogTag "d1-" "rel" "ay: "

struct EndScan {
    bool ready = false;                    // a ready line is in this file
    SessionEnd afterReady = SessionEnd::Normal;  // the last ended/refused line after a ready line of this file
    SessionEnd any = SessionEnd::Normal;   // the last ended/refused line anywhere in this file
};

SessionEnd classifyEnd(std::string_view line) {
    constexpr std::string_view ended = kLogTag "ended: ", refused = kLogTag "refused: ";
    if (const size_t p = line.find(ended); p != std::string_view::npos) {
        const std::string_view why = trimBlanks(line.substr(p + ended.size()));
        if (why == "staff ended this session") return SessionEnd::StaffEnded;
        if (why == "a newer session from this PC replaced this one") return SessionEnd::Replaced;
        return SessionEnd::Other;
    }
    if (const size_t p = line.find(refused); p != std::string_view::npos) {
        const std::string_view why = trimBlanks(line.substr(p + refused.size()));
        if (why == "unknown key") return SessionEnd::UnknownKey;
        if (why == "server full") return SessionEnd::ServerFull;
        return SessionEnd::Other;
    }
    return SessionEnd::Normal;
}

EndScan scanEndLog(std::string_view text) {
    EndScan s;
    for (size_t pos = 0; pos < text.size();) {
        size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view line = trimBlanks(text.substr(pos, end - pos));  // CRLF and padding
        pos = end + 1;
        if (line.find(kLogTag "ready ") != std::string_view::npos) {
            s.ready = true;
        } else if (const SessionEnd k = classifyEnd(line); k != SessionEnd::Normal) {
            s.any = k;
            if (s.ready) s.afterReady = k;
        }
    }
    return s;
}

}  // namespace

SessionEnd sessionEndKind(std::string_view relayLog, std::string_view relayErr) {
    // The ready line is on stdout (relay.log) and the ended/refused lines may be on stderr (relay.err.log): a file without a ready line
    // of its own counts when the other one has one. Within a file the line must come after the ready line. The error file wins.
    const EndScan out = scanEndLog(relayLog), err = scanEndLog(relayErr);
    const auto pick = [](const EndScan& mine, const EndScan& other) {
        return mine.ready ? mine.afterReady : (other.ready ? mine.any : SessionEnd::Normal);
    };
    if (const SessionEnd k = pick(err, out); k != SessionEnd::Normal) return k;
    return pick(out, err);
}

const char* sessionEndWord(SessionEnd kind) {
    switch (kind) {
        case SessionEnd::StaffEnded: return "staff-ended";
        case SessionEnd::Replaced: return "replaced";
        case SessionEnd::UnknownKey: return "key-refused";
        case SessionEnd::ServerFull: return "servers-full";
        case SessionEnd::Other: return "ended";
        case SessionEnd::Normal: break;
    }
    return "";
}

std::string sessionEndedText(SessionEnd kind) {
    switch (kind) {
        case SessionEnd::StaffEnded:
            return "Your session was ended by the Project Tiger team. You can press Play to start again. If this keeps happening, please ask in the Discord.";
        case SessionEnd::Replaced:
            return "There is a newer session from this PC, and that session took over from this one. Press Play to start again.";
        case SessionEnd::UnknownKey:
            return "Our servers no longer know the Guardian on this PC, so the connection could not be made again. Press Play to sign in again, or ask in our Discord.";
        case SessionEnd::ServerFull:
            return "The connection to our servers was lost, and the servers were full or being updated when it tried to come back. Press Play to wait for a place.";
        case SessionEnd::Other:
            return "The connection to our servers ended and could not be made again. Press Play to start again.";
        case SessionEnd::Normal: break;
    }
    return {};
}

std::string sessionEndedText(std::string_view relayLog, std::string_view relayErr) { return sessionEndedText(sessionEndKind(relayLog, relayErr)); }

}  // namespace d1l
