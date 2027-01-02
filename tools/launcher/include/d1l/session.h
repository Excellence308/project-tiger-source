// SPDX-FileCopyrightText: Copyright 2026 xpbeats00-sudo (Platinum Banner)
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Project Tiger launcher - portable helpers (no OS calls), unit tested.
// Adapted from the Platinum Banner launcher (xpbeats00-sudo): the quoting, log-tail and settings-file
// helpers are theirs; the session commands and the settings-to-knob mapping are written for this repository.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace d1l {

// One argument quoted for a Windows command line (CommandLineToArgvW rules).
std::string quoteArg(std::string_view arg);

// The last `count` non-blank lines of a log, for an error dialog: line ends normalised to '\n'
// and terminal colour sequences (ESC [ ... letter) removed.
std::string lastLines(std::string_view text, std::size_t count);

// The run folder d1-full-game.ps1 reports in the start log ("run folder: <path> (manifest.json, ...)"; the last
// such line wins; a timestamp in front of it is fine). "" when the log has no such line.
std::string runFolderFromLog(std::string_view log);
// The start log's lines that say why a This PC session has no mission scripts, and that the patrols' beacons are still being read
// (both tools/ps4_setup/d1-this-pc-scripts.py), "" when there is neither.
std::string scriptsNote(std::string_view log);

// Which start log a report takes its run folder from. The launcher keeps the last start log that named a run folder as
// destiny-launcher.prev.log (one generation) before it truncates the log for a new start. The current log wins; when it names no
// folder (or one that is gone, per `exists`), the previous log's is used and `fromPrevious` says so. `folder` is "" when neither names one.
struct RunPick {
    std::string folder;
    bool fromPrevious = false;
};
RunPick chooseRunFolder(std::string_view currentLog, std::string_view previousLog, const std::function<bool(const std::string&)>& exists);
// The line in report.txt that says which log the run folder came from.
std::string runFolderNote(bool fromPrevious);
// What a report does with the relay session id found in the run folder. From the current start log's folder it is the report's
// relay_session (`meta`). From the previous log's folder it belongs to an earlier run: it is not sent as the current one, and
// `note` (a line for report.txt) names it as the previous run's. Empty id: both empty.
struct RelayChoice {
    std::string meta, note;
};
RelayChoice chooseRelaySession(bool fromPrevious, std::string_view sessionOfRun);
// True when a start log is worth keeping as the previous one: it names a run folder. A start that failed before it got that far
// must not push out the log of the run before it.
bool keepAsPreviousLog(std::string_view log);
// Where a hosted run writes its relay session id, relative to the run folder named in the log, in the order tried: beside the logs
// (the folder of a contained boot, named by the mission1 start) and in boot\ (the orbit and tower starts name the folder above it).
const std::vector<std::string>& relaySessionFiles();

// Whether a shadPS4.exe process is this session's emulator. In the session's job: yes. Outside it (it was left out of the job for a
// reason not known): only when its full image path equals the configured emulator's shadPS4.exe (slash style and case ignored) AND it
// was created after the session started (FILETIME values), never by name alone, so another shadPS4 on the PC is not taken.
bool isSessionEmulator(bool inJob, std::wstring_view imagePath, std::wstring_view emulatorExe, unsigned long long createdAt,
                       unsigned long long sessionStart);

// Whether `path` (a full image path) is inside `folder`: `folder` followed by a separator is a prefix of `path`. Slash style and case
// are ignored; a trailing separator on `folder` does not matter; `folder` itself is not "inside" and a sibling that only shares the
// start of the name (C:\\x\\rel2 against C:\\x\\rel) is not either. Both sides must already be normalised the same way by the caller.
bool pathIsInside(std::wstring_view path, std::wstring_view folder);

// The processes of a session that may sit outside its job (Windows lets a Microsoft Store PowerShell's children leave the job).
// `known` are processes the launcher already holds (id and FILETIME creation time); `snapshot` is every process with its parent id.
// A snapshot process joins `known` when its parent is a known entry with that id, it was created no earlier than that parent and no
// earlier than `sessionStart`; repeated until nothing joins. Never added: ids 0 and 4, `launcherId` (the launcher), a process that
// is its own parent. A known entry stays known after it exited, so an exited parent still claims its children. Returns the added
// entries (also appended to `known`). The caller must hold a handle to every known process so that its id cannot be reused.
struct TrackedProc {
    unsigned long id = 0;
    unsigned long long created = 0;
};
struct SnapshotProc {
    unsigned long id = 0, parentId = 0;
    unsigned long long created = 0;
};
std::vector<TrackedProc> growSessionProcesses(std::vector<TrackedProc>& known, const std::vector<SnapshotProc>& snapshot,
                                              unsigned long launcherId, unsigned long long sessionStart);

// Give the start scripts a bounded chance to record the emulator's exit and any refusal.
bool awaitingBootReport(bool scriptRunning, bool bootRunning, unsigned long long elapsedMs);

// The text of the "game did not start" dialog. A refusal of the contained boot comes first: the lines of
// boot-refused.txt (`refused`), else the last lines of boot.err (`bootErr`); then, in tester mode, the Setup
// guidance; then the start log's tail (`logTail`) and the log's path.
std::string startFailureText(std::string_view refused, std::string_view bootErr, std::string_view logTail,
                             std::string_view logPath, bool tester);

// The three starts of the launcher.
enum class Session { Orbit, Mission1, Tower };
const char* sessionId(Session s);  // "orbit", "mission1", "tower": the script's -Session values
// The launcher remembers the last session started, to pick its tile next time: a one-line file "last_session=<id>". A
// missing, unreadable or unknown value is "no choice" (false), never an error.
bool parseLastSession(std::string_view text, Session& out);
// `activity` is the activity index of that start (0: none), `lastPick` the last one picked in the Missions & strikes list (0: none), kept
// across starts so that the list opens on it ("last_activity=<n>", "last_pick=<n>"). Both are lines of the same file.
std::string formatLastSession(Session s, int activity = 0, int lastPick = 0);
bool parseLastActivity(std::string_view text, int& out);  // the activity of the last start; false when none
bool parseLastPick(std::string_view text, int& out);

// The Playing screen once the game window is seen. The launcher never hides on any route: it is minimised without being activated
// (SW_SHOWMINNOACTIVE; the taskbar and Alt+Tab keep it reachable) and the game takes the foreground. Items works only while a session runs
// on Our servers, so only a hosted start names it.
inline const char* playingTitle(bool missionRoute) { return missionRoute ? "Your mission is running" : "The game is running"; }
inline std::string playingDetail(bool missionRoute, bool hosted) {
    if (missionRoute)
        return "Finished, or stuck on the Activity Rewards screen? Missions & strikes has no Orbit to hold triangle for. Press Alt+Tab to "
               "this window and choose End session: the game stops and you are back at the menu.";
    return hosted ? "This window stays on the taskbar. Press Alt+Tab to it for TIM or End session: the game stops and you are back at the menu."
                  : "This window stays on the taskbar. Press Alt+Tab to it and choose End session: the game stops and you are back at the menu.";
}

// A command to run: the program and its arguments (not yet quoted).
struct Command {
    std::vector<std::string> words;
    std::string line() const;  // quoted, joined by blanks
};

// `<pwsh> -NoProfile -ExecutionPolicy Bypass -File <script> -Session <id> -Name <name> [-Settings <file>] [-DryRun]`.
// `script` is tools/launcher/Start-D1Session.ps1, which runs this repository's own lab scripts. A nonzero `activity` adds `-Activity <n>`
// (the Missions & strikes list; only with the mission1 session on This PC). `playTrace` adds `-PlayTrace` (before -DryRun): the session sets
// D1_PLAYTRACE for the emulator. The launcher passes it exactly while the tester terms are accepted (d1l/terms.h). A nonzero `itemsPort` adds
// `-ItemsPort <n>` (after -PlayTrace): the local port the launcher chose for the item manager on our servers (the relay client's --items-port).
// `together` (our servers, Play together): the Orbit session is then started as -Session together; no other session changes.
Command sessionCommand(Session s, std::string_view pwsh, std::string_view script, std::string_view name,
                       std::string_view settingsFile, bool dryRun, int activity = 0, bool playTrace = false, int itemsPort = 0, bool together = false);

// A run name the lab scripts accept (letters, digits, '_' and '-'): "play-YYYYMMDD-HHMMSS".
std::string runName(int year, int month, int day, int hour, int minute, int second);

// The settings file: "D1_KEY=VALUE" lines, '#' comments. An empty value means "unset this knob". A BOM is
// stripped and blanks around the key and the value are trimmed. A line that is not D1_KEY=VALUE, and a
// numeric knob out of range (see knobProblem), is skipped with a warning (when `warnings` is given).
std::map<std::string, std::string> parseKnobs(std::string_view text, std::vector<std::string>* warnings = nullptr);
std::string writeKnobs(const std::map<std::string, std::string>& knobs);

// What the Settings window edits, as the knobs the fork and the lab tools read.
struct LauncherSettings {
    int width = 1920, height = 1080;  // D1Video size, applied to config.json for one session; not 1920x1080 turns D1_VIDEO on
    bool towerNpcs = true;            // This PC servers place the characters of all three Tower areas (orbit and tower sessions)
    std::string fullscreen;           // D1_FULLSCREEN: "", "off", "borderless", "exclusive"
    int fps = -1;                     // D1_FPS: -2 = match the monitor, -1 = unset (the session's default, 60), 0 = uncapped, else 10..1000
    bool showFps = false;             // D1_OVERLAY=1
    int guard = 0;                    // D1_FPS_FAST_GUARD: 0 = off, 1 or 2
    int floorFps = 0;                 // D1_FPS_FLOOR: 0 = unset, else 10..60
    bool pcLayout = true;             // D1_PC_LAYOUT and the mouse knobs it brings
    bool kbmPrompts = false;          // D1_KBM_PROMPTS=1
    std::string lookSens, adsSens;    // D1_MOUSE_LOOK_SENS, D1_MOUSE_ADS_SENS: empty or a number above 0
    bool invertY = false;             // D1_MOUSE_INVERT_Y=1
    bool teleport = false;            // D1_TELEPORT=1
    int language = -1;                // D1_LAUNCHER_LANGUAGE: a game language id (languageOk), -1 = none saved: the emulator's own setting stays
    bool fps60 = false;               // D1_LAUNCHER_FPS60=1: the 60 Hz engine clock patch instead of the stock 30 Hz one (experimental, #662)
    bool native = false;              // D1_LAUNCHER_NATIVE=1: Play runs d1native (bin/native) instead of the emulator, on the hosted servers (experimental; off by default)
    bool noIdleKick = false;          // D1_LAUNCHER_NO_IDLE_KICK=1: This PC servers never send an idle player back to orbit (off by default)
    bool ascendToLight = false;       // D1_LAUNCHER_ASCEND_TO_LIGHT=1: on This PC servers "Ascend" takes Year 1 gear to the Guardian's Light (off by default)
    bool startItems = true;           // D1_LAUNCHER_START_ITEMS: the item manager starts with a Play on This PC; "0" is off
    bool autoReports = true;          // D1_LAUNCHER_AUTO_REPORTS: automatic crash and run reports while the tester terms are accepted ("0" = off; on by default)
    bool discord = true;              // D1_LAUNCHER_DISCORD: Discord rich presence ("0" = off; on by default). A legacy D1_DISCORD=0 also reads as off
    bool direct = true;               // D1_LAUNCHER_DIRECT: straight connections between players' PCs ("0" = off; on by default)
};
LauncherSettings settingsFromKnobs(const std::map<std::string, std::string>& knobs);
// The Display group of `s` (size, window mode, frame rate, guard, floor, counter, 60 Hz clock) written into `knobs`; every other key stays as
// it is. The default frame rate leaves no D1_FPS line (an empty one would unset the session profile's own 60).
void setDisplayKnobs(std::map<std::string, std::string>& knobs, const LauncherSettings& s);
// The same for the Controls group (the PC layout with the mouse layers it brings, key prompts, sensitivities, invert Y).
void setControlsKnobs(std::map<std::string, std::string>& knobs, const LauncherSettings& s);
// The same for the Game group (Discord, without the emulator, Tower characters, the item manager). Discord turned on drops an older D1_DISCORD=0.
void setGameKnobs(std::map<std::string, std::string>& knobs, const LauncherSettings& s);
// Launcher-only keys in the settings file (not emulator knobs; Start-D1Session.ps1 leaves them out).
constexpr const char* kKnobWidth = "D1_LAUNCHER_WIDTH";
constexpr const char* kKnobHeight = "D1_LAUNCHER_HEIGHT";
constexpr const char* kKnobTowerNpcs = "D1_LAUNCHER_TOWER_NPCS";
constexpr const char* kKnobFps60 = "D1_LAUNCHER_FPS60";
constexpr const char* kKnobNative = "D1_LAUNCHER_NATIVE";
constexpr const char* kKnobNoIdleKick = "D1_LAUNCHER_NO_IDLE_KICK";
constexpr const char* kKnobAscendToLight = "D1_LAUNCHER_ASCEND_TO_LIGHT";
constexpr const char* kKnobStartItems = "D1_LAUNCHER_START_ITEMS";
constexpr const char* kKnobDiscord = "D1_LAUNCHER_DISCORD";  // the automatic-reports key is kKnobAutoReports (d1l/upload.h)
constexpr const char* kKnobDirect = "D1_LAUNCHER_DIRECT";
constexpr const char* kKnobLanguage = "D1_LAUNCHER_LANGUAGE";  // the game language id (languageOk); written to the emulator's config.json for each session

// Why a knob's value cannot be used ("" = fine): D1_FPS (0 or 10-1000), D1_FPS_FLOOR (10-60), D1_FPS_FAST_GUARD
// (1, 2), the sensitivities (above 0, up to 100), D1_FULLSCREEN, and the size keys (width 640-7680, height 360-4320).
std::string knobProblem(const std::string& key, const std::string& value);

// The PS4 system language ids Destiny 1 shipped (emulator General console_language): Japanese 0, English 1, French 2, Spanish 3,
// German 4, Italian 5, Portuguese (Brazil) 17.
bool languageOk(int id);

// D1_FPS=monitor in launcher.env (LauncherSettings::fps == kFpsMatchMonitor): at each start the cap becomes the monitor's refresh rate
// minus 3, so the present queue stays empty. The emulator only ever sees a number.
constexpr const char* kFpsMonitor = "monitor";
constexpr int kFpsMatchMonitor = -2;
// The cap for a refresh rate in Hz: 30..1000, or -1 (leave the session's default) when the rate is unknown (0 or 1).
int monitorFpsCap(int refreshHz);
// The settings text with its D1_FPS=monitor line replaced by D1_FPS=<cap> (no line when the rate is unknown); unchanged without one.
std::string resolveMonitorFps(std::string_view text, int refreshHz);

// Every knob the window owns, with an empty value for the ones that are off, so that a saved file
// states them all. Keys outside that set (anything else already in the file) are kept by the caller.
std::map<std::string, std::string> settingsToKnobs(const LauncherSettings& s);

// The Settings the F10 panel's changes become for the next start: width and height (0 = leave) as the render size, fps
// (-1 = leave; 0 = uncapped) as D1_FPS. The same keys and formats the Settings screen writes.
void setKnobsFromPanel(std::map<std::string, std::string>& knobs, int width, int height, int fps);

// A sensitivity box: empty, or a number above 0 and up to 100.
bool validSensitivity(const std::string& v);

}  // namespace d1l
