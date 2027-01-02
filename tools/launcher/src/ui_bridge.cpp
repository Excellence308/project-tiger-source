// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Implementation of the typed JSON bridge codec (see d1l/ui_bridge.h).
#include "d1l/ui_bridge.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <tuple>

#include "d1l/account.h"
#include "d1l/bindings.h"
#include "d1l/hosted.h"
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
    payload["serversPage"] = Json::boolean(init.testerMode);  // as the ImGui Servers tab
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
    payload["teleportKey"] = Json::string(sanitizeBridgeText(info.teleportKey));
    payload["language"] = Json::number(info.language);
    payload["setup"] = Json::string(sanitizeBridgeText(info.setup));
    payload["setupState"] = Json::string(sanitizeBridgeText(info.setupState));
    payload["setupNext"] = Json::string(sanitizeBridgeText(info.setupNext));
    payload["setupHint"] = Json::string(sanitizeBridgeText(info.setupHint));
    payload["playMode"] = Json::string(sanitizeBridgeText(info.playMode));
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
// A sensitivity as the page sends and shows it: "" or a plain decimal number in range. Stricter than validSensitivity, which also takes what
// strtod does (leading blanks and line ends, hexadecimal): this text goes into the settings file.
bool plainSensitivity(const std::string& v) {
    if (v.size() > 12 || v.find_first_not_of("0123456789.") != std::string::npos || std::count(v.begin(), v.end(), '.') > 1) return false;
    return validSensitivity(v);
}
}  // namespace

std::string encodeControlsMessage(const LauncherSettings& s, bool saved, std::string_view error) {
    Json payload = Json::object();
    payload["pcLayout"] = Json::boolean(s.pcLayout);
    payload["kbmPrompts"] = Json::boolean(s.kbmPrompts && s.pcLayout);
    payload["invertY"] = Json::boolean(s.invertY);
    payload["lookSens"] = Json::string(plainSensitivity(s.lookSens) ? s.lookSens : std::string());
    payload["adsSens"] = Json::string(plainSensitivity(s.adsSens) ? s.adsSens : std::string());
    payload["saved"] = Json::boolean(saved);
    payload["error"] = Json::string(sanitizeBridgeText(error));
    Json msg = Json::object();
    msg["type"] = Json::string("state/controls");
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

std::string encodeGameMessage(const LauncherSettings& s, bool hasNative, bool saved, std::string_view error) {
    Json payload = Json::object();
    payload["discord"] = Json::boolean(s.discord);
    payload["direct"] = Json::boolean(s.direct);
    payload["native"] = Json::boolean(s.native);
    payload["towerNpcs"] = Json::boolean(s.towerNpcs);
    payload["noIdleKick"] = Json::boolean(s.noIdleKick);
    payload["ascendToLight"] = Json::boolean(s.ascendToLight);
    payload["startItems"] = Json::boolean(s.startItems);
    if (!hasNative) {
        Json list;
        std::string ignored;
        Json::parse(R"(["native"])", list, ignored);  // Json has no array factory
        payload["unsupported"] = std::move(list);
    }
    payload["saved"] = Json::boolean(saved);
    payload["error"] = Json::string(sanitizeBridgeText(error));
    Json msg = Json::object();
    msg["type"] = Json::string("state/game");
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

std::string encodeKeysMessage(const std::map<std::string, std::string>& keys, bool pcLayout, bool native, bool saved, std::string_view error) {
    // Json has no array factory: each action is its own object under its place in the list.
    std::string list = "[";
    for (const BindAction& a : bindActions()) {
        const auto it = keys.find(a.id);
        Json one = Json::object();
        one["id"] = Json::string(a.id);
        one["label"] = Json::string(a.label);
        one["key"] = Json::string(it != keys.end() && bindableFor(a, it->second) ? it->second : std::string(a.defaultKey));
        one["defaultKey"] = Json::string(a.defaultKey);
        one["shortcut"] = Json::boolean(isShortcut(a));
        list += (list.size() > 1 ? "," : "") + one.dump(0);
    }
    Json actions;
    std::string ignored;
    Json::parse(list + "]", actions, ignored);
    Json names = Json::object();
    for (const std::string& k : bindableKeys()) names[k] = Json::string(keyLabel(k));
    names[kUnmapped] = Json::string(keyLabel(kUnmapped));
    Json payload = Json::object();
    payload["actions"] = std::move(actions);
    payload["names"] = std::move(names);
    payload["pcLayout"] = Json::boolean(pcLayout);
    payload["native"] = Json::boolean(native);
    payload["saved"] = Json::boolean(saved);
    payload["error"] = Json::string(sanitizeBridgeText(error));
    Json msg = Json::object();
    msg["type"] = Json::string("state/keys");
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

std::string encodeServersMessage(const ServersSnapshot& s) {
    Json payload = Json::object();
    payload["servers"] = Json::string(s.servers == Servers::Local ? "local" : "hosted");
    payload["thisPcWhy"] = Json::string(sanitizeBridgeText(s.thisPcWhy));
    payload["guardian"] = Json::string(accountNameOk(s.guardian) ? s.guardian : std::string());
    payload["renameWhy"] = Json::string(sanitizeBridgeText(s.renameWhy));
    payload["resetWhy"] = Json::string(sanitizeBridgeText(s.resetWhy));
    payload["notice"] = Json::string(sanitizeBridgeText(s.notice));
    payload["error"] = Json::string(sanitizeBridgeText(s.error));
    Json msg = Json::object();
    msg["type"] = Json::string("state/servers");
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

namespace {
// The settings/save-game payload, as displayFromJson does it.
std::string gameFromJson(const Json* p, LauncherSettings& out) {
    const auto flag = [&](const char* key, bool& to) {
        const Json* v = p->find(key);
        if (!v || v->type() != Json::Type::Bool) return false;
        to = v->asBool();
        return true;
    };
    if (!p || !p->isObject() || !flag("discord", out.discord) || !flag("direct", out.direct) || !flag("native", out.native) || !flag("towerNpcs", out.towerNpcs) || !flag("noIdleKick", out.noIdleKick) || !flag("ascendToLight", out.ascendToLight) || !flag("startItems", out.startItems)) {
        return "settings/save-game requires every Game setting";
    }
    return {};
}

// The settings/save-controls payload, as displayFromJson does it.
std::string controlsFromJson(const Json* p, LauncherSettings& out) {
    const auto flag = [&](const char* key, bool& to) {
        const Json* v = p->find(key);
        if (!v || v->type() != Json::Type::Bool) return false;
        to = v->asBool();
        return true;
    };
    const auto text = [&](const char* key, std::string& to) {
        const Json* v = p->find(key);
        if (!v || !v->isString()) return false;
        to = v->asString();
        return true;
    };
    if (!p || !p->isObject() || !flag("pcLayout", out.pcLayout) || !flag("kbmPrompts", out.kbmPrompts) || !flag("invertY", out.invertY) ||
        !text("lookSens", out.lookSens) || !text("adsSens", out.adsSens)) {
        return "settings/save-controls requires every Controls setting";
    }
    if (!plainSensitivity(out.lookSens) || !plainSensitivity(out.adsSens)) return "a sensitivity must be a number above 0 and up to 100, or empty";
    return {};
}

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

// The message of a site answer that is no list: `error`, or what the status and the site's own words say.
static std::string siteErrorMessage(const char* type, const std::string& what, int status, const Json* doc, std::string error) {
    const Json* said = doc && status >= 400 && status < 500 ? doc->find("error") : nullptr;
    if (status == 0) error = what + " are not available right now (no connection).";
    else if (said && said->isString()) error = sanitizeBridgeText(said->asString());
    if (error.empty()) error = what + " are not available right now (status " + std::to_string(status) + ").";
    Json payload = Json::object();
    payload["error"] = Json::string(error);
    Json msg = Json::object();
    msg["type"] = Json::string(type);
    msg["payload"] = std::move(payload);
    return msg.dump(0);
}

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
    }
    return siteErrorMessage("state/friends", "Friends", status, parsed ? &doc : nullptr, std::move(error));
}

std::string friendsRequestBody(std::string_view name) {
    return "{\"name\":" + Json::string(std::string(name)).dump(0) + "}";
}

std::string encodeClanMessage(int status, std::string_view body) {
    Json doc;
    std::string err;
    const bool parsed = body.size() <= kRelayBodyMax && Json::parse(body, doc, err) && doc.isObject();
    if (status != 200 || !parsed) return siteErrorMessage("state/clan", "Clans", status, parsed ? &doc : nullptr, {});
    doc["error"] = Json::string("");
    Json msg = Json::object();
    msg["type"] = Json::string("state/clan");
    msg["payload"] = std::move(doc);
    return msg.dump(0);
}

std::string clanRequestBody(std::string_view name, std::string_view tag) {
    return "{\"name\":" + Json::string(std::string(name)).dump(0) + ",\"tag\":" + Json::string(std::string(tag)).dump(0) + "}";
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
        if (!mode || !mode->isString() || (mode->asString() != "ours" && mode->asString() != "this-pc")) {
            act.error = "home/play requires payload.mode of ours or this-pc";
            return act;
        }
        act.type = ActionType::Play;
        act.target = mode->asString();
        if (const Json* session = payload->find("session")) {  // This PC's tools: where the game starts
            if (act.target != "this-pc" || !session->isString() || (session->asString() != "orbit" && session->asString() != "mission1")) {
                act.type = ActionType::Invalid;
                act.error = "unknown session";
                return act;
            }
            act.session = session->asString();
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
        if (t == "playing") {  // Back on the Events page next to a running game (Windows only: state/events)
            act.type = ActionType::HomeOpen;
            act.target = t;
            return act;
        }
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
    if (kind == "settings/get-controls") {
        act.type = ActionType::GetControls;
        return act;
    }
    if (kind == "settings/save-controls") {
        act.error = controlsFromJson(doc.find("payload"), act.controls);
        if (act.error.empty()) act.type = ActionType::SaveControls;
        return act;
    }
    if (kind == "settings/get-game") {
        act.type = ActionType::GetGame;
        return act;
    }
    if (kind == "settings/save-game") {
        act.error = gameFromJson(doc.find("payload"), act.game);
        if (act.error.empty()) act.type = ActionType::SaveGame;
        return act;
    }
    if (kind == "settings/get-keys") {
        act.type = ActionType::GetKeys;
        return act;
    }
    if (kind == "settings/save-keys") {
        const Json* payload = doc.find("payload");
        const Json* keys = payload ? payload->find("keys") : nullptr;
        for (const BindAction& a : bindActions()) {
            const Json* key = keys && keys->isObject() ? keys->find(a.id) : nullptr;
            if (!key || !key->isString() || !bindableFor(a, key->asString())) {
                act.keys.clear();
                act.error = "settings/save-keys requires a key that can be bound for every action";
                return act;
            }
            act.keys[a.id] = key->asString();
        }
        act.type = ActionType::SaveKeys;
        return act;
    }
    if (kind == "settings/get-servers") {
        act.type = ActionType::GetServers;
        return act;
    }
    if (kind == "settings/set-servers") {
        const Json* payload = doc.find("payload");
        const Json* to = payload ? payload->find("servers") : nullptr;
        if (!to || !to->isString() || (to->asString() != "hosted" && to->asString() != "local")) {
            act.error = "settings/set-servers requires payload.servers of hosted or local";
            return act;
        }
        act.type = ActionType::SetServers;
        act.servers = to->asString() == "local" ? Servers::Local : Servers::Hosted;
        return act;
    }
    if (kind == "settings/sign-in") {
        act.type = ActionType::SignIn;
        return act;
    }
    if (kind == "settings/start-over") {
        const Json* payload = doc.find("payload");
        const Json* sure = payload ? payload->find("confirmed") : nullptr;
        if (!sure || !sure->asBool()) {
            act.error = "settings/start-over requires payload.confirmed";
            return act;
        }
        const Json* server = payload->find("server");
        const std::string to = server && server->isString() ? server->asString() : "";
        if (guardianWhere(to).empty()) {
            act.error = "settings/start-over requires payload.server, one of the Guardians";
            return act;
        }
        act.server = to;
        act.type = ActionType::StartOver;
        return act;
    }
    if (kind == "settings/rename-guardian") {
        const Json* payload = doc.find("payload");
        const Json* to = payload ? payload->find("name") : nullptr;
        if (!to || !to->isString() || !accountNameOk(to->asString())) {
            act.error = "settings/rename-guardian requires a valid payload.name";
            return act;
        }
        act.type = ActionType::RenameGuardian;
        act.name = to->asString();
        return act;
    }
    if (kind == "tools/open-sandbox") {
        act.type = ActionType::TestTool;
        act.target = "sandbox";
        return act;
    }
    if (kind == "tools/teleport" || kind == "tools/open-items" || kind == "tools/open-tim") {
        const Json* payload = doc.find("payload");
        const Json* enabled = payload ? payload->find("enabled") : nullptr;
        act.type = ActionType::TestTool;
        act.target = kind == "tools/teleport" ? "teleport" : kind == "tools/open-tim" ? "tim" : "items";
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
    if (kind == "clan/action") {
        const Json* payload = doc.find("payload");
        const Json* op = payload ? payload->find("op") : nullptr;
        static const std::set<std::string> ops = {"refresh", "create", "join", "leave", "invite", "kick", "open", "close"};
        if (!op || !op->isString() || !ops.count(op->asString())) {
            act.error = "unknown clan op";
            return act;
        }
        for (const auto& [field, to, most] : {std::tuple{"name", &act.name, 26u}, std::tuple{"tag", &act.tag, 4u}}) {
            const Json* v = payload->find(field);
            if (!v) continue;
            if (!v->isString() || v->asString().size() > most) {
                act.error = "clan/action has a bad name or tag";
                return act;
            }
            *to = v->asString();
        }
        act.type = ActionType::Clan;
        act.target = op->asString();
        return act;
    }
    act.error = "unknown action type: " + kind;
    return act;
}

}  // namespace d1l
