// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Implementation of the typed JSON bridge codec (see d1l/ui_bridge.h).
#include "d1l/ui_bridge.h"

#include <cstdio>
#include <fstream>
#include <set>

#include "d1l/account.h"
#include "d1l/json.h"
#include "d1l/session.h"
#include "update.h"

namespace d1l {
namespace {

const char* phaseName(BridgePhase p) {
    switch (p) {
    case BridgePhase::Checking: return "checking";
    case BridgePhase::Updating: return "updating";
    case BridgePhase::Failed: return "failed";
    case BridgePhase::Restarting: return "restarting";
    case BridgePhase::Done: return "done";
    }
    return "checking";
}

const char* stepName(BridgeStep s) {
    switch (s) {
    case BridgeStep::Download: return "download";
    case BridgeStep::Verify: return "verify";
    case BridgeStep::Unpack: return "unpack";
    case BridgeStep::Install: return "install";
    case BridgeStep::Restart: return "restart";
    }
    return "download";
}

bool containsCaseInsensitive(std::string_view haystack, std::string_view needle) {
    if (needle.empty() || haystack.size() < needle.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        bool match = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            char a = haystack[i + j];
            char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
            if (a != b) { match = false; break; }
        }
        if (match) return true;
    }
    return false;
}

std::string updateTitle(const UpdateSnapshot& st) {
    switch (st.phase) {
    case BridgePhase::Failed:
        return st.target.empty() ? "Update could not finish" : "Could not update to " + st.target;
    case BridgePhase::Restarting:
        return st.target.empty() ? "Restarting..." : "Updating to " + st.target + "...";
    case BridgePhase::Updating:
        return st.target.empty() ? "Updating..." : "Updating to " + st.target + "...";
    case BridgePhase::Done:
        return "Up to date";
    case BridgePhase::Checking:
        return "Checking for updates...";
    }
    return "Checking for updates...";
}

std::string updateDetail(const UpdateSnapshot& st) {
    switch (st.phase) {
    case BridgePhase::Failed:
        return st.failure.empty() ? "The update could not finish. Try again or close Destiny." : st.failure;
    case BridgePhase::Restarting:
        return "Starting the new Destiny launcher...";
    case BridgePhase::Updating:
        switch (st.step) {
        case BridgeStep::Download:
            if (st.total > 0) {
                return "Downloading the update (" + formatBridgeBytes(st.done) + " of " + formatBridgeBytes(st.total) + ")...";
            }
            return "Downloading the update...";
        case BridgeStep::Verify: return "Checking the downloaded update (SHA-256)...";
        case BridgeStep::Unpack: return "Unpacking the update...";
        case BridgeStep::Install: return "Installing the new files...";
        case BridgeStep::Restart: return "Starting the new Destiny launcher...";
        }
        return "Updating...";
    case BridgePhase::Done:
        return "Launching Destiny...";
    case BridgePhase::Checking:
        return "Seeing if a newer release is available.";
    }
    return "Seeing if a newer release is available.";
}

}  // namespace

std::string formatBridgeBytes(std::uint64_t bytes) {
    char buf[48];
    const double d = static_cast<double>(bytes);
    if (bytes < 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    } else if (bytes < 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.0f KB", d / 1024.0);
    } else if (bytes < 1024ULL * 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", d / (1024.0 * 1024.0));
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f GB", d / (1024.0 * 1024.0 * 1024.0));
    }
    return buf;
}

bool bridgeTextRedacted(std::string_view text) {
    if (containsCaseInsensitive(text, "wss://")) return false;
    if (containsCaseInsensitive(text, "d1t_")) return false;
    return true;
}

std::string sanitizeBridgeText(std::string_view raw) {
    std::string cleaned = cleanServerMessage(raw);
    if (!bridgeTextRedacted(cleaned)) {
        return "[redacted]";
    }
    return cleaned;
}

UpdateSnapshot snapshotFromUpdate(BridgePhase phase, BridgeStep step, std::uint64_t done, std::uint64_t total,
                                  std::string_view target, std::string_view failure) {
    UpdateSnapshot s;
    s.phase = phase;
    s.step = step;
    s.done = done;
    s.total = total;
    s.target = sanitizeBridgeText(target);
    s.failure = sanitizeBridgeText(failure);
    return s;
}

std::string encodeInitMessage(const InitSnapshot& init) {
    Json payload = Json::object();
    payload["version"] = Json::string(sanitizeBridgeText(init.version));
    payload["releaseLabel"] = Json::string(sanitizeBridgeText(init.releaseLabel));
    payload["testerMode"] = Json::boolean(init.testerMode);
    payload["serversMode"] = Json::string(serversKnobValue(init.serversMode));

    Json msg = Json::object();
    msg["type"] = Json::string("init");
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

std::string encodeUpdateStateMessage(const UpdateSnapshot& st) {
    UpdateSnapshot safe = st;
    safe.target = sanitizeBridgeText(st.target);
    safe.failure = sanitizeBridgeText(st.failure);

    long long progressPct = -1;
    if (safe.phase == BridgePhase::Updating && safe.step == BridgeStep::Download && safe.total > 0) {
        const std::uint64_t clamped = safe.done > safe.total ? safe.total : safe.done;
        progressPct = static_cast<long long>((clamped * 100ULL) / safe.total);
    } else if (safe.phase == BridgePhase::Restarting || safe.phase == BridgePhase::Done) {
        progressPct = 100;
    }

    Json payload = Json::object();
    payload["phase"] = Json::string(phaseName(safe.phase));
    payload["step"] = Json::string(stepName(safe.step));
    payload["done"] = Json::number(static_cast<long long>(safe.done));
    payload["total"] = Json::number(static_cast<long long>(safe.total));
    payload["progressPct"] = Json::number(progressPct);
    payload["target"] = Json::string(safe.target);
    payload["failure"] = Json::string(safe.failure);
    payload["title"] = Json::string(updateTitle(safe));
    payload["detail"] = Json::string(updateDetail(safe));

    Json msg = Json::object();
    msg["type"] = Json::string("state/update");
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

std::string siteApiUrl(std::string_view releaseUrl, std::string_view path) {
    const std::size_t scheme = releaseUrl.find("://");
    if (scheme == std::string_view::npos) return {};
    const std::size_t end = releaseUrl.find_first_of("/?#", scheme + 3);
    const std::string url = std::string(releaseUrl.substr(0, end)) + std::string(path);
    return urlAllowed(url) ? url : std::string();
}

std::string playersOnlineText(std::string_view body) {
    Json doc;
    std::string err;
    if (body.size() > kInfoMaxBytes || !Json::parse(body, doc, err) || !doc.isObject()) return {};
    const Json* online = doc.find("online");
    if (!online || online->type() != Json::Type::Number) return {};
    const long long n = online->asInt(-1);
    if (n < 0 || n > 1000000) return {};
    return std::to_string(n) + (n == 1 ? " player online" : " players online");
}

std::string rotationText(std::string_view body) {
    Json doc;
    std::string err;
    if (body.size() > kInfoMaxBytes || !Json::parse(body, doc, err) || !doc.isObject()) return {};
    const Json* items = doc.find("items");
    if (!items || items->type() != Json::Type::Array) return {};
    std::string out;
    for (const Json& item : items->items()) {
        const Json* kind = item.find("kind");
        const Json* name = item.find("name");
        if (!name || !name->isString()) continue;
        const std::string n = cleanServerMessage(name->asString());
        if (n.empty()) continue;
        if (!out.empty()) out += "; ";
        const std::string k = kind && kind->isString() ? cleanServerMessage(kind->asString()) : std::string();
        out += k.empty() ? n : k + ": " + n;
    }
    if (!out.empty()) return out;
    std::string text = "Rotation not published yet";
    const Json* week = doc.find("week_start");
    if (week && week->isString()) {
        const std::string& w = week->asString();
        const auto digit = [&](std::size_t i) { return i < w.size() && w[i] >= '0' && w[i] <= '9'; };
        if (w.size() >= 10 && digit(0) && digit(1) && digit(2) && digit(3) && w[4] == '-' && digit(5) && digit(6) && w[7] == '-' && digit(8) && digit(9)) {
            text += " (week of " + w.substr(0, 10) + ")";
        }
    }
    return text;
}

namespace {
// Adds the languages of the packages in `dir` to `found`; `readable` counts the headers read. False: something could not be read.
bool scanPackages(const std::filesystem::path& dir, const AttributesFn& attributes, std::set<int>& found, int& readable) {
    namespace fs = std::filesystem;
    bool all = true;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path& file = it->path();
        std::string ext = file.extension().string<char>();
        for (char& c : ext) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        if (ext != ".pkg") continue;
        std::error_code bad;
        const fs::file_status status = fs::status(file, bad);
        if (status.type() == fs::file_type::not_found) continue;
        if (bad) { all = false; continue; }
        if (!fs::is_regular_file(status)) continue;
        if (!mayOpenForReport(attributes(file))) { all = false; continue; }  // online-only: opening it would download it
        std::ifstream in(file, std::ios::binary);
        unsigned char head[0x24] = {};
        in.read(reinterpret_cast<char*>(head), sizeof head);
        if (in.gcount() < static_cast<std::streamsize>(sizeof head)) {
            // A short file is skipped; one that did not open, or has the bytes and did not give them, is unreadable.
            const auto size = fs::file_size(file, bad);
            if (!in.is_open() || bad || size >= sizeof head) all = false;
            continue;
        }
        ++readable;
        // The package's locale (u16 little-endian at +0x22) to the launcher's language id; 0 is language-independent.
        // The same table as PACKAGE_LOCALES in linux/d1_ui_bridge.py.
        constexpr int kIds[] = {-1, 1, 2, 5, 4, 3, 0, 17};
        const unsigned locale = head[0x22] | head[0x23] << 8;
        if (locale > 0 && locale < std::size(kIds)) found.insert(kIds[locale]);
    }
    return all && !ec;
}
}  // namespace

LanguageScan scanGameLanguages(const std::filesystem::path& game, const LanguageScan& last, const AttributesFn& attributes) {
    namespace fs = std::filesystem;
    if (game.empty()) return {};
    const PackageFolders folders = gamePackageFolders(game);
    PackageDirs dirs{folders.base, folders.update, {}, {}};
    const auto stamp = [](const fs::path& p) -> std::optional<fs::file_time_type> {
        std::error_code ec;
        const fs::file_time_type t = fs::last_write_time(p, ec);
        if (ec) return std::nullopt;
        return t;
    };
    dirs.baseTime = stamp(dirs.base);
    dirs.updateTime = stamp(dirs.update);
    if (last.dirs == dirs) return last;
    LanguageScan scan{dirs, std::nullopt};
    try {
        std::set<int> found;
        int readable = 0;
        if (scanPackages(dirs.base, attributes, found, readable) && readable > 0) {
            scanPackages(dirs.update, attributes, found, readable);
            scan.languages = std::vector<int>(found.begin(), found.end());
        }
    } catch (...) {  // a failed scan is "no list" for these folders
    }
    return scan;
}

std::string encodeInfoMessage(const InfoSnapshot& info) {
    Json payload = Json::object();
    payload["rotation"] = Json::string(sanitizeBridgeText(info.rotation));
    payload["players"] = Json::string(sanitizeBridgeText(info.players));
    payload["status"] = Json::string(sanitizeBridgeText(info.status));
    payload["news"] = Json::string(sanitizeBridgeText(info.news));
    payload["teleport"] = Json::boolean(info.teleport);
    payload["language"] = Json::number(info.language);
    payload["setup"] = Json::string(sanitizeBridgeText(info.setup));
    payload["setupState"] = Json::string(sanitizeBridgeText(info.setupState));
    payload["setupNext"] = Json::string(sanitizeBridgeText(info.setupNext));
    payload["setupHint"] = Json::string(sanitizeBridgeText(info.setupHint));
    payload["activitiesWhy"] = Json::string(sanitizeBridgeText(info.activitiesWhy));
    if (info.languages) {
        std::string list = "[";
        for (const int id : *info.languages) {
            if (!languageOk(id)) continue;
            if (list.size() > 1) list += ",";
            list += std::to_string(id);
        }
        Json ids;
        std::string error;
        if (Json::parse(list + "]", ids, error)) payload["languages"] = std::move(ids);
    }
    Json msg = Json::object();
    msg["type"] = Json::string("state/info");
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

std::string encodeDisplayMessage(const LauncherSettings& s, bool saved, std::string_view error) {
    const bool modeOk = s.fullscreen == "off" || s.fullscreen == "borderless" || s.fullscreen == "exclusive";
    Json payload = Json::object();
    payload["width"] = Json::number(s.width);
    payload["height"] = Json::number(s.height);
    payload["fullscreen"] = Json::string(modeOk ? s.fullscreen : std::string());
    payload["fps"] = Json::number(s.fps);
    payload["guard"] = Json::number(s.guard);
    payload["floorFps"] = Json::number(s.floorFps);
    payload["showFps"] = Json::boolean(s.showFps);
    payload["fps60"] = Json::boolean(s.fps60);
    // no "unsupported": Windows applies every choice of the page
    payload["saved"] = Json::boolean(saved);
    payload["error"] = Json::string(sanitizeBridgeText(error));
    Json msg = Json::object();
    msg["type"] = Json::string("state/display");
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

namespace {
// The settings/save-display payload: every field, of its type and in range ("" and `out` filled), else what is wrong.
std::string displayFromJson(const Json* p, LauncherSettings& out) {
    if (!p || !p->isObject()) return "settings/save-display requires a payload";
    const auto whole = [&](const char* key, int& to) {
        const Json* v = p->find(key);
        if (!v || v->type() != Json::Type::Number) return false;
        const long long n = v->asInt(-1000);
        if (n < -2 || n > 7680 || v->dump(0) != std::to_string(n)) return false;  // asInt cuts a fraction off: 60.5 is not 60
        to = static_cast<int>(n);
        return true;
    };
    const auto flag = [&](const char* key, bool& to) {
        const Json* v = p->find(key);
        if (!v || v->type() != Json::Type::Bool) return false;
        to = v->asBool();
        return true;
    };
    const Json* mode = p->find("fullscreen");
    if (!whole("width", out.width) || !whole("height", out.height) || !whole("fps", out.fps) || !whole("guard", out.guard) || !whole("floorFps", out.floorFps) ||
        !flag("showFps", out.showFps) || !flag("fps60", out.fps60) || !mode || !mode->isString()) {
        return "settings/save-display requires every Display setting";
    }
    out.fullscreen = mode->asString();
    if (!knobProblem(kKnobWidth, std::to_string(out.width)).empty() || !knobProblem(kKnobHeight, std::to_string(out.height)).empty()) return "the render size is out of range";
    if (!knobProblem("D1_FULLSCREEN", out.fullscreen).empty()) return "unknown window mode";
    if (out.fps != kFpsMatchMonitor && out.fps != -1 && !knobProblem("D1_FPS", std::to_string(out.fps)).empty()) return "the frame rate is out of range";
    if (out.guard < 0 || out.guard > 2) return "unknown keep game speed choice";
    if (out.floorFps != 0 && !knobProblem("D1_FPS_FLOOR", std::to_string(out.floorFps)).empty()) return "the lowest frame rate is out of range";
    return {};
}

// ["a","b"] from the valid Guardian names of a JSON array of strings; false when `v` is not an array.
bool nameList(const Json* v, std::string& out) {
    if (!v || v->type() != Json::Type::Array) return false;
    out = "[";
    for (const Json& item : v->items()) {
        if (!item.isString() || !accountNameOk(item.asString())) continue;
        if (out.size() > 1) out += ",";
        out += Json::string(item.asString()).dump(0);
    }
    out += "]";
    return true;
}
}  // namespace

std::string encodeFriendsMessage(int status, std::string_view body) {
    std::string error;
    std::string friends = "[", incoming, outgoing;
    Json doc;
    std::string err;
    const bool parsed = body.size() <= kRelayBodyMax && Json::parse(body, doc, err) && doc.isObject();
    if (status == 200 && parsed) {
        const Json* list = doc.find("friends");
        if (list && list->type() == Json::Type::Array && nameList(doc.find("incoming"), incoming) && nameList(doc.find("outgoing"), outgoing)) {
            for (const Json& f : list->items()) {
                const Json* name = f.find("name");
                if (!name || !name->isString() || !accountNameOk(name->asString())) continue;
                const Json* online = f.find("online");
                if (friends.size() > 1) friends += ",";
                friends += "{\"name\":" + Json::string(name->asString()).dump(0) + ",\"online\":" + (online && online->asBool() ? "true" : "false") + "}";
            }
            friends += "]";
            return "{\"type\":\"state/friends\",\"payload\":{\"friends\":" + friends + ",\"incoming\":" + incoming + ",\"outgoing\":" + outgoing +
                   ",\"error\":\"\"}}";
        }
        error = "Friends gave an answer Destiny does not understand.";
    } else if (status == 0) {
        error = "Friends are not available right now (no connection).";
    } else if (parsed && doc.find("error") && doc.find("error")->isString() && status >= 400 && status < 500) {
        error = sanitizeBridgeText(doc.find("error")->asString());
    }
    if (error.empty()) error = "Friends are not available right now (status " + std::to_string(status) + ").";
    Json payload = Json::object();
    payload["error"] = Json::string(error);
    Json msg = Json::object();
    msg["type"] = Json::string("state/friends");
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

std::string friendsRequestBody(std::string_view name) {
    return "{\"name\":" + Json::string(std::string(name)).dump(0) + "}";
}

BridgeAction parseClientAction(std::string_view jsonText) {
    BridgeAction act;
    Json doc;
    std::string err;
    if (!Json::parse(jsonText, doc, err) || !doc.isObject()) {
        act.error = err.empty() ? "action must be a JSON object" : err;
        return act;
    }
    const Json* typeVal = doc.find("type");
    if (!typeVal || !typeVal->isString()) {
        act.error = "missing string field: type";
        return act;
    }
    const std::string& kind = typeVal->asString();
    if (kind == "ui/ready") {
        act.type = ActionType::UiReady;
        return act;
    }
    if (kind == "update/retry") {
        act.type = ActionType::UpdateRetry;
        return act;
    }
    if (kind == "window/close") {
        act.type = ActionType::WindowClose;
        return act;
    }
    if (kind == "open/external") {
        const Json* payload = doc.find("payload");
        const Json* target = payload ? payload->find("target") : nullptr;
        if (!target || !target->isString()) {
            act.error = "open/external requires payload.target";
            return act;
        }
        const std::string& t = target->asString();
        if (t != "discord" && t != "logs-folder" && t != "data-folder") {
            act.error = "unknown external target";
            return act;
        }
        act.type = ActionType::OpenExternal;
        act.target = t;
        return act;
    }
    if (kind == "home/play") {
        const Json* payload = doc.find("payload");
        const Json* mode = payload ? payload->find("mode") : nullptr;
        if (!mode || !mode->isString() || (mode->asString() != "ours" && mode->asString() != "this-pc" && mode->asString() != "test" && mode->asString() != "test-this-pc")) {
            act.error = "home/play requires payload.mode of ours, this-pc, test or test-this-pc";
            return act;
        }
        act.type = ActionType::Play;
        act.target = mode->asString();
        const Json* session = payload->find("session");
        if ((act.target == "test" || act.target == "test-this-pc") && session && session->isString()) {
            const std::string& s = session->asString();
            // "test-together" (the Test servers' shared set) is the hosted Test server's own button: never This PC, no activity
            if (s != "orbit" && s != "mission1" && s != "tower" && !(s == "test-together" && act.target == "test")) {
                act.type = ActionType::Invalid;
                act.error = "unknown session";
                return act;
            }
            act.session = s;
            const Json* activity = payload->find("activity");
            if (activity && activity->type() == Json::Type::Number) {
                const long long n = activity->asInt(0);
                if (n < 0 || n > 65535 || s != "mission1") {
                    act.type = ActionType::Invalid;
                    act.error = "activity must be 0-65535 and goes with mission1";
                    return act;
                }
                act.activity = static_cast<int>(n);
            }
        }
        return act;
    }
    if (kind == "home/open") {
        const Json* payload = doc.find("payload");
        const Json* target = payload ? payload->find("target") : nullptr;
        if (!target || !target->isString()) {
            act.error = "home/open requires payload.target";
            return act;
        }
        const std::string& t = target->asString();
        if (t != "settings" && t != "setup" && t != "report-send" && t != "report-save" && t != "activities" && t != "known-issues") {
            act.error = "unknown home target";
            return act;
        }
        act.type = ActionType::HomeOpen;
        act.target = t;
        return act;
    }
    if (kind == "settings/set-language") {
        const Json* payload = doc.find("payload");
        const Json* id = payload ? payload->find("id") : nullptr;
        if (!id || id->type() != Json::Type::Number || !languageOk(static_cast<int>(id->asInt(-1)))) {
            act.error = "settings/set-language requires a payload.id of a shipped language";
            return act;
        }
        act.type = ActionType::SetLanguage;
        act.language = static_cast<int>(id->asInt(-1));
        return act;
    }
    if (kind == "settings/get-display") {
        act.type = ActionType::GetDisplay;
        return act;
    }
    if (kind == "settings/save-display") {
        act.error = displayFromJson(doc.find("payload"), act.display);
        if (act.error.empty()) act.type = ActionType::SaveDisplay;
        return act;
    }
    if (kind == "tools/teleport" || kind == "tools/open-items") {
        const Json* payload = doc.find("payload");
        const Json* enabled = payload ? payload->find("enabled") : nullptr;
        act.type = ActionType::TestTool;
        act.target = kind == "tools/teleport" ? "teleport" : "items";
        if (act.target == "teleport") {
            if (!enabled || enabled->type() != Json::Type::Bool) {
                act.type = ActionType::Invalid;
                act.error = "tools/teleport requires payload.enabled";
                return act;
            }
            act.enabled = enabled->asBool();
        }
        return act;
    }
    if (kind == "friends/action") {
        const Json* payload = doc.find("payload");
        const Json* op = payload ? payload->find("op") : nullptr;
        const Json* name = payload ? payload->find("name") : nullptr;
        if (!op || !op->isString()) {
            act.error = "friends/action requires payload.op";
            return act;
        }
        const std::string& o = op->asString();
        if (o != "refresh" && o != "request" && o != "accept" && o != "decline" && o != "remove") {
            act.error = "unknown friends op";
            return act;
        }
        if (o != "refresh") {
            if (!name || !name->isString() || !accountNameOk(name->asString())) {
                act.error = "friends/action requires a valid payload.name";
                return act;
            }
            act.name = name->asString();
        }
        act.type = ActionType::Friends;
        act.target = o;
        return act;
    }
    act.error = "unknown action type: " + kind;
    return act;
}

}  // namespace d1l
