// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Project Tiger launcher - typed JSON bridge contract between the Win32 C++ core and the
// WebView2 React UI (DESIGN-WEBVIEW2-UI.md §3). Portable (std only, no Windows calls), unit tested.
//
// Secrets: relay URLs (wss://) and tester keys (d1t_...) MUST NEVER cross this boundary.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "d1l/diag.h"
#include "d1l/hosted.h"
#include "d1l/session.h"

namespace d1l {

enum class BridgePhase { Checking, Updating, Failed, Restarting, Done };
enum class BridgeStep { Download, Verify, Unpack, Install, Restart };

struct UpdateSnapshot {
    BridgePhase phase = BridgePhase::Checking;
    BridgeStep step = BridgeStep::Download;
    std::uint64_t done = 0;
    std::uint64_t total = 0;
    std::string target;
    std::string failure;
};

struct InitSnapshot {
    std::string version;
    std::string releaseLabel;
    bool testerMode = false;
    Servers serversMode = Servers::Hosted;
};

enum class ActionType { Invalid, UiReady, UpdateRetry, WindowClose, OpenExternal, Play, Friends, Clan, TestTool, SetLanguage, HomeOpen, GetDisplay, SaveDisplay, GetControls, SaveControls, GetGame, SaveGame, GetServers, SetServers, RenameGuardian, StartOver, SignIn, GetKeys, SaveKeys };

struct BridgeAction {
    ActionType type = ActionType::Invalid;
    std::string target;  // OpenExternal: "discord" | "logs-folder" | "data-folder"; Play: "ours" | "this-pc";
                         // HomeOpen: "settings" | "setup" | "report-send" | "report-save" | "activities" | "known-issues";
                         // TestTool: "teleport" (D1_TELEPORT) | "items" (give items) | "tim" (TIM); Friends: "refresh" | "request" | "accept" | "decline" | "remove";
                         // Clan: "refresh" | "create" | "join" | "leave" | "invite" | "kick" | "open" | "close"
    std::string session; // Play on "this-pc" only: "orbit" | "mission1" | "tower", "" for Orbit
    bool enabled = false;  // TestTool "teleport": the new state of the toggle
    int language = 1;      // SetLanguage: a PS4 system language id (kLanguageIds)
    LauncherSettings display;  // SaveDisplay: the Display group (setDisplayKnobs); the other fields are the defaults and are not to be saved
    LauncherSettings controls;  // SaveControls: the Controls group (setControlsKnobs), as above
    LauncherSettings game;      // SaveGame: the Game group (setGameKnobs), as above
    Servers servers = Servers::Hosted;  // SetServers
    std::string name;    // RenameGuardian: a valid Guardian name. Friends (not refresh): a valid Guardian name (accountNameOk). Clan: a clan's or a Guardian's name, for the website to check
    std::string tag;     // Clan "create"
    std::string server;  // StartOver: whose Guardian (guardianWhere)
    std::map<std::string, std::string> keys;  // SaveKeys: action id -> key name, one for every action, each a bindableKey
    std::string error;   // non-empty when Invalid; never the payload
};

// Map d1_update phase/step/state values into a redacted bridge UpdateSnapshot.
UpdateSnapshot snapshotFromUpdate(BridgePhase phase, BridgeStep step, std::uint64_t done, std::uint64_t total,
                                  std::string_view target, std::string_view failure);

// True if `text` contains no secret markers (wss:// URLs or full unmasked d1t_... keys).
bool bridgeTextRedacted(std::string_view text);

// Scrubs accidental secret substrings before serializing text to the WebView2 UI.
std::string sanitizeBridgeText(std::string_view raw);

// Serialize HostMessage envelopes as UTF-8 JSON for CoreWebView2::PostWebMessageAsJson.
std::string encodeInitMessage(const InitSnapshot& init);
std::string encodeUpdateStateMessage(const UpdateSnapshot& state);

// The game language ids this copy of the game has data for, ascending; nullopt: not known, and the page offers every shipped language.
using GameLanguages = std::optional<std::vector<int>>;

// The packages folders a scan read (d1l::gamePackageFolders), with their modification times: what tells that the scan is out of date.
struct PackageDirs {
    std::filesystem::path base, update;
    std::optional<std::filesystem::file_time_type> baseTime, updateTime;
    bool operator==(const PackageDirs&) const = default;
};
// The last scan: the folders it read (nullopt: no game folder) and its answer. A failed scan is an answer too.
struct LanguageScan {
    std::optional<PackageDirs> dirs;
    GameLanguages languages;
};
// The languages of the copy in `game`, the folder as set: the dump is resolved as the play scripts do (d1l::gamePackageFolders), and
// the locale in each .pkg file's header is read, as linux/d1_ui_bridge.py package_languages. `last` is returned as is while its folders
// are unchanged. nullopt unless the base folder was fully read (missing, unlistable, no package in it, or one of its packages
// unreadable or online-only); an unreadable update folder or file only adds no language. Lists folders and reads files: not on the UI thread.
LanguageScan scanGameLanguages(const std::filesystem::path& game, const LanguageScan& last, const AttributesFn& attributes);

// The home screen's info panels. An empty string is "not available": the UI says so and nothing is invented.
struct InfoSnapshot {
    std::string rotation, players, status, news;
    bool teleport = false;  // D1_TELEPORT in the launcher settings (This PC's tools toggle)
    int language = 1;       // D1_LAUNCHER_LANGUAGE in the launcher settings: the game language id (1 = English when none is saved)
    std::string setup;          // the Setup button's text ("Setup", or "Setup  N of N" once the checks ran); "" outside a tester release
    std::string setupState;     // the Setup status pill's text ("Setup needed", "Ready: our servers"...); ""
    std::string setupNext;      // the Setup step Play runs first (d1l::nextStepLabel); "" when Play can start the game
    std::string setupHint;      // that step's hint
    std::string playMode;       // where Play goes: "ours" or "this-pc" (launcher.env D1_SERVERS)
    GameLanguages languages;    // left out of the message while unknown
    std::string teleportKey = "F1";  // the test teleport's key, as the Keys page labels it
};
std::string encodeInfoMessage(const InfoSnapshot& info);

// The Display settings page ("state/display"): the saved values, whether this answers a save that worked, and why one did not ("" otherwise).
std::string encodeDisplayMessage(const LauncherSettings& settings, bool saved, std::string_view error);
// The same for the Controls page ("state/controls").
std::string encodeControlsMessage(const LauncherSettings& settings, bool saved, std::string_view error);
// The same for the Game page ("state/game"). `hasNative`: this install has the native files; without them the page leaves the switch out.
std::string encodeGameMessage(const LauncherSettings& settings, bool hasNative, bool saved, std::string_view error);
// The Keys page ("state/keys"): the actions with their keys (a key the page cannot bind shows as the default), every key's label, and whether the
// keys are in use: `pcLayout`, and `native` (the game without the emulator, which has keys of its own).
std::string encodeKeysMessage(const std::map<std::string, std::string>& keys, bool pcLayout, bool native, bool saved, std::string_view error);
// The Servers page ("state/servers"); the fields are ServersState in messages.ts.
struct ServersSnapshot {
    Servers servers = Servers::Hosted;
    std::string thisPcWhy, guardian, renameWhy, notice, error;
    std::string resetWhy{};  // why a Guardian cannot be started over now; "" when it can
};
std::string encodeServersMessage(const ServersSnapshot& s);

// The site's public info endpoints (same origin as /api/notice), polled at most once a minute. siteApiUrl is "" for an address that may not
// be fetched (update.h urlAllowed).
constexpr const char* kPlayersOnlinePath = "/api/players-online";
constexpr const char* kRotationPath = "/api/rotation";
constexpr std::size_t kInfoMaxBytes = 16 * 1024;
std::string siteApiUrl(std::string_view releaseUrl, std::string_view path);
// {"online":N,"in_activity":null|N} -> "N players online"; "" when the answer is not that shape (a missing/invalid "online").
std::string playersOnlineText(std::string_view json);
// {"week_start":"<iso>","items":[{"kind","name"}]} -> "Kind: Name; Kind: Name"; with no items "Rotation not published yet (week of YYYY-MM-DD)"
// (the date part is left out when week_start has no leading date). "" when the answer is not that shape.
std::string rotationText(std::string_view json);

// The friends answer as a "state/friends" message: HTTP `status` and `body` of GET/POST <site>/api/friends (status 0: no connection). A 200 with
// the documented shape gives {friends:[{name,online}],incoming:[],outgoing:[],error:""}; anything else gives {error:"<text>"} only (the UI keeps
// the lists it has). Names that are not valid Guardian names are dropped; the error text is cleaned (cleanServerMessage) and redacted.
std::string encodeFriendsMessage(int status, std::string_view body);
// The JSON body of a friends POST: {"name":"<name>"}.
std::string friendsRequestBody(std::string_view name);

// The clans answer as a "state/clan" message, like encodeFriendsMessage: the website's own shape (website/worker/clans.mjs) with an error of "",
// or {error:"<text>"} only. The page checks the shape (parseHostMessage) and shows every name as text.
std::string encodeClanMessage(int status, std::string_view body);
// The JSON body of a clan POST: {"name":"<name>","tag":"<tag>"}.
std::string clanRequestBody(std::string_view name, std::string_view tag);

// Format byte count concisely ("12.4 MB", "850 KB", etc.) for bridge payloads.
std::string formatBridgeBytes(std::uint64_t bytes);

// Parse and strictly validate a ClientAction JSON payload sent from JS via postMessage.
BridgeAction parseClientAction(std::string_view jsonText);

}  // namespace d1l
