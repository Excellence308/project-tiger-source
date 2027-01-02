// SPDX-FileCopyrightText: Copyright 2026 xpbeats00-sudo (Platinum Banner)
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Destiny.exe: one Windows program to double-click.
//
// Adapted for Project Tiger from the Platinum Banner launcher by xpbeats00-sudo (window, job object,
// game-window watch and error dialogs are theirs). It starts this repository's own contained boot
// path (tools/launcher/Start-D1Session.ps1, which runs tools/ps4_setup/d1-full-game.ps1 or
// d1-agr-run.ps1) as a hidden child inside a job object that kills everything it started when the
// game window closes, the start is cancelled or this program ends. It shows a progress screen until
// the game's own window appears and reports a failed start in a readable dialog.
//
// The window is drawn with Dear ImGui (MIT; Win32 + Direct3D 11 backends, tools/launcher/third_party/imgui): home_ui.cpp
// (home and progress screens), setup_wizard.cpp (the Setup screen) and ui_draw.cpp (drawing helpers). An opt-in WebView2
// host covers the mandatory Update screen; its C++ worker and close guard remain shared. Everything below the presentation
// is unchanged: the job object, the preflight, the file guard and the session commands.
//
// It changes no firewall rule, network adapter, hosts entry or system setting. Destiny.exe never elevates
// itself; in a tester release the Setup screen can start tools\ps4_setup\d1-lab-net.cmd as administrator
// through Windows' own UAC prompt, only when the tester presses "Set up network (administrator)". The
// contained boot checks the lab network itself.
//
//   Destiny.exe                      the home screen (console style: tiles, Play, Setup, Settings)
//   Destiny.exe --orbit              start at once: the geared Guardian at orbit, the Director open
//   Destiny.exe --mission1           start at once: A Guardian Rises, hand-played
//   Destiny.exe --tower              start at once: the Tower, by the story's own door
//   Destiny.exe --activity <index>   the Mission 1 session with that story mission, strike or raid (This PC only; tools/launcher/activities.tsv);
//                                    alone it starts at once, with --mission1 it is the same
//   Destiny.exe --dry-run [session]  print the commands each session would run; start nothing
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <dwmapi.h>
#include <objbase.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <chrono>
#include <condition_variable>
#include <cwchar>
#include <cwctype>

#include "d1l/account.h"
#include "d1l/activities.h"
#include "d1l/diag.h"
#include "d1l/file_guard.h"
#include "d1l/session.h"
#include "d1l/session_track.h"
#include "d1l/terms.h"
#include "d1l/upload.h"
#include "d1l/what_works.h"
#include "d1l/ui_bridge.h"  // portable (d1l_core); the info poll uses it in both UIs
#include "account_ui.h"
#include "activity_picker.h"
#include "mission_status.h"
#include "notice.h"
#include "bug_report.h"
#include "event_log.h"
#include "d1l/hosted.h"
#include "d1l/bindings.h"
#include "destiny_settings.h"
#include "diag_win.h"
#include "home_ui.h"
#include "hosted_win.h"
#include "items_launch.h"
#include "sandbox_launch.h"
#include "report_upload.h"
#include "resource.h"
#include "setup_wizard.h"
#include "ingame_report_win.h"
#include "d1l/ingame_report.h"
#include "snapshot.h"
#include "terms_ui.h"
#include "ui_controls.h"
#include "ui_draw.h"
#include "ui_gfx.h"
#include "update.h"
#include "remote_knobs.h"
#include "update_win.h"
#ifdef D1L_WEBVIEW_UI
#include "webview_host.h"
#endif
#include "win_util.h"
#include "d1l/folders.h"

#ifndef D1L_VERSION
#define D1L_VERSION "unknown"
#endif
// The release version as a plain string in the exe: tools/release/New-TesterRelease.ps1 reads "D1L-VERSION=<version>" from the bytes
// and refuses an exe stamped with another version than the release (build.ps1 -Version). The log line below uses it, so it stays linked.
static const char kVersionMarker[] = "D1L-VERSION=" D1L_VERSION;

namespace {

constexpr wchar_t kClass[] = L"ProjectTigerLauncher";
constexpr wchar_t kTitle[] = L"Destiny";
constexpr int kIdOrbit = 101, kIdMission = 102, kIdTower = 105;  // WM_COMMAND ids of the --orbit / --mission1 / --tower starts
constexpr UINT_PTR kTimer = 1;
constexpr UINT kMsgChecked = WM_APP + 1;  // the file check finished
constexpr UINT kMsgRelay = WM_APP + 2;    // the request for the servers' address finished (wParam: which request)
constexpr UINT kMsgFriends = WM_APP + 4;  // a friends or clan request of the web home finished (siteReplies)
constexpr UINT kMsgAccount = WM_APP + 3;  // the request for the account (GET, or the PUT of the Guardian dialog) finished (wParam: which, lParam: 1 for a PUT)
constexpr UINT kMsgCleaning = WM_APP + 6;   // old session folders are being removed (wParam 1) or done (0)
constexpr UINT kMsgSignIn = WM_APP + 9;     // an answer about the Project Tiger account (loginDone)
constexpr UINT kMsgReset = WM_APP + 7;      // a "start over" on a hosted server was answered (resetReply)
constexpr UINT kMsgLanguages = WM_APP + 5;  // the scan of the game's packages finished (languagesReply)

// Waiting: the servers said "full" (exit 75) or "new key" (exit 76): a countdown, then the script is started again.
enum class Phase { Choose, Checking, Starting, Playing, Waiting, Updating };

struct App {
    bool configSnapped = false;  // configAtStart holds user\config.json as the launcher left it for this session
    std::string configAtStart;
    std::wstring root;      // the repository (the folder above tools\launcher)
    std::wstring pwsh;      // PowerShell 7
    std::wstring logPath;   // what the start script wrote
    std::wstring remoteSettings;  // this start's settings file: launcher.env plus the server's client knobs ("" = launcher.env as it is)
    HWND window = nullptr;
    HANDLE job = nullptr, process = nullptr;
    Phase phase = Phase::Choose;
    d1l::Session session = d1l::Session::Orbit;
    ULONGLONG startedAt = 0;
    ULONGLONG emulatorClosedAt = 0;
    ULONGLONG startedFileTime = 0;                     // FILETIME of this start: an emulator outside the job must be newer
    std::vector<std::pair<DWORD, ULONGLONG>> adopted;  // shadPS4 processes outside the job taken as the session's (id, creation time)
    // Every process started by this session's script, found by parentage, held by handle: includes the ones Windows took out of the
    // job (a Store PowerShell's children). Ended by their handles when the session ends.
    std::unique_ptr<d1l::SessionTracker> tracker;
    DWORD scriptId = 0;
    // The timeline (event_log.h): every process of the session with its exit code, and what has been written once already.
    d1_events::ProcessWatch watch;
    DWORD emulatorId = 0;           // the emulator last seen in this session
    bool scriptEndLogged = false;
    std::string connection;         // how the connection is, as the Playing screen says it (d1l::connectionDetail)
    std::string runFolderLogged;    // the run folder the start log named, once written to the timeline
    bool gameSeen = false;
    HWND gameHwnd = nullptr;  // the game window last seen: the launcher comes forward only once it is gone (a frozen game leaves its window a moment)
    ULONGLONG gameGoneWaitSince = 0;
    int exitCode = 0;
    std::atomic<bool> checking{false};
    std::wstring checkResult;  // set by the checking thread before kMsgChecked is posted
    std::wstring emulatorDir;  // where D1Paths.ps1 puts the emulator; set by the checking thread too
    // The emulator's files (config.json, the input_config ini files) while they are changed for the session.
    std::vector<std::unique_ptr<d1l::FileGuard>> guards;
    bool setupNeeded = false;  // tester mode: the preflight failed on something the setup window fixes
    bool driveFull = false;  // checkResult is driveGate's refusal
    std::string driveRefused;
    std::set<std::string> driveAccepted;  // refusals the player has seen: the next Play goes ahead for them
    std::wstring gameWarning;  // set by the checking thread: game files that are online-only in OneDrive (non-blocking; shown as the notice)
    std::wstring notice;  // shown on the progress screen: a stale recovery ran, a setting was ignored
    // Presentation.
    std::wstring statusLine = L"Choose where to start", detailLine;  // the home note / the progress screen's text
    d1ui::HomeState home;
    std::string releaseLabel;
    bool discordOn = true;
    int redraw = 3;            // frames still wanted (input arrived)
    bool animating = false;    // the last frame asked for more soon
    int lastMinute = -1;       // the clock, drawn at its last minute
    bool wasSettingsOpen = false;
    d1ui::HomeAct pending;     // what the frame asked for, run after the frame
    bool closeAsked = false;
    bool gfxReported = false;  // the "lost the graphics device" box was shown
    bool crashOffered = false; // the failed-start dialog on screen offers "Send a crash report"
    bool saveReportAsked = false;  // "Save bug report" on the Starting screen was pressed: written after the frame
    bool endSessionAsked = false;  // "End session" on the Playing screen of a Missions & strikes session was pressed: done after the frame
    bool eventsAsked = false;  // "Events" on the Playing screen was pressed: done after the frame
    bool eventsOpen = false;   // the web Events page covers the Playing screen
    bool openCrashReport = false;  // that button was pressed: open the dialog after the frame
    // The hosted servers. The address lives in memory only: never shown, logged, stored, put in a report or in this process' environment.
    bool hosted = false;           // this start plays on the hosted servers
    bool localPlay = false;        // ... on the player's own local relay (launcher.env D1_LOCAL_RELAY_URL): reports of it are marked and never uploaded
    ULONGLONG homeRead = 0;        // when the home last read launcher.env; 0: read it at the next frame
    int itemsPort = 0;             // the local port chosen for the item manager of this hosted start (d1items::hostedBegin); 0: none
    std::string relayUrl;          // the address of this Play, kept for the 75 and 76 retries
    std::string testerId;          // the tester id of this Play's relay answer ("" when none); not cleared with the address, a report after the session needs it
    bool localChecked = false;     // the checks that need no address are done (the hosted start asks for the address after them)
    bool relayStage = false;      // Checking: the address is being asked for (Cancel goes back to Home)
    std::atomic<unsigned> relayGen{0};  // which address request counts; a cancelled one is ignored when it ends
    std::mutex relayLock;
    d1l::RelayAnswer relayAnswer;  // the answer of request relayAnswerGen (relayLock)
    unsigned relayAnswerGen = 0;
    // The tester's account on our servers (the Guardian name). The name goes to the session as D1_PLAYER_NAME; a log never holds it.
    d1l::Account account;          // this Play's account; name "" when there is none (the session signs in as D1Guardian)
    bool accountStage = false;     // Checking: the account is being asked for, or its dialog is up (Cancel goes back to Home)
    bool accountForPlay = false;   // the Guardian dialog on screen belongs to a Play (Cancel: no Play); false: Settings' rename
    std::atomic<unsigned> accountGen{0};  // which account request counts
    d1l::AccountAnswer accountAnswer;     // the answer of request accountAnswerGen (relayLock)
    d1l::RelayAnswer identityAnswer;      // ... not Ok: this PC could not get a key, and accountAnswer says nothing
    unsigned accountAnswerGen = 0;
    unsigned accountKeyChanges = 0;       // d1_hosted::keyChanges() when the request that counts was made
    bool whoDialog = false;        // the dialog on screen asks who is playing (button 6: sign in, 7: start new)
    bool loginDialog = false;      // the dialog on screen is about the Project Tiger account (button 8: copy the code, 9: sign out, 10: the website)
    bool signInForPlay = false;    // the Play that asked goes on when the sign-in is done
    std::string recoveryCode;      // on screen until "I wrote it down"
    std::atomic<unsigned> loginGen{0};  // which request about the account counts
    d1l::LoginAnswer loginAnswer;  // the answer of request loginGen (relayLock)
    bool signOutAsked = false;     // pressed: done after the frame
    bool startNewAsked = false, signInAsked = false;  // pressed: done after the frame
    bool pageRename = false;       // the PUT under way is the Servers page's: its answer goes there, not to the ImGui dialog
    std::string startOverAsked;    // the "Start over on ...?" confirm is on screen, for this Guardian (button 5 does it)
    bool accountRetryOffered = false;  // the first-run "Can't check your Guardian name" dialog is on screen (button 4: Retry)
    bool retryPlayAsked = false;       // Retry was pressed: Play again (run after the frame)
    d1l::RetryKind retryKind = d1l::RetryKind::None;
    int retriesFull = 0, retriesKey = 0, waitSeconds = 0;
    ULONGLONG waitStart = 0;
    int deferredAutostart = 0;
    bool oneRun = false;  // started by --orbit, --mission1, --tower or --activity: the launcher ends with the game
    // Missions & strikes (activities.tsv): the list, the activity of this start (0: none; Mission 1 on our servers only), the last one picked,
    // and the list screen.
    std::vector<d1l::Activity> activities;
    std::vector<d1l::WorkSection> whatWorks;  // what-works.txt, read once at start; empty (file missing or unreadable): the home screen has no panel
    int activity = 0;
    int activityPick = 0;
    bool pickerOpen = false;
    d1ui::PickerState picker;
    d1ui::PickerAct pickerPending;
    bool retryUpdateAsked = false;
    std::optional<d1_update::Config> update;  // an installed release: what "Check for updates" starts with
    bool updateAsked = false;                 // by that button: Home says how it ended
    bool updatingRestart = false;
    bool autoReportSent = false;
    std::wstring reportNote;         // "Report sent (R-...)": shown on Home until reportNoteUntil (GetTickCount64)
    ULONGLONG reportNoteUntil = 0;
    // The tester terms (tester release only; d1l/terms.h): the text of tools/launcher/terms.txt and the stored decision for its version (accepted, declined,
    // or none yet). Play is never locked: with no decision, the first Play shows the terms screen (termsGate) and either answer then starts it (playAfterTerms).
    // termsReadOnly is the accepted terms read again from Settings; termsGate is the screen with Accept / Don't accept (first Play, or Read while not accepted).
    d1l::Terms terms;
    bool termsAccepted = false;
    bool termsDeclined = false;
    bool termsDeclinedInMemory = false;  // "Don't accept" could not be written to the state file: it still holds for this run
    bool termsReadOnly = false;
    bool termsGate = false;
    struct PlayAfterTerms {
        bool set = false;
        d1l::Session session = d1l::Session::Orbit;
        int activity = 0;
    } playAfterTerms;
    bool withdrawAsked = false;  // the Withdraw confirm is on screen (button 3 withdraws)
    d1ui::TermsAct termsAct = d1ui::TermsAct::None;  // what the last frame's terms screen asked for (run after the frame)
    d1ui::TermsView termsView;
#ifdef D1L_WEBVIEW_UI
    std::unique_ptr<d1ui::WebViewHost> webUi;
    std::string webInfoSent;     // the last state/info posted ("" while the home is not shown)
    bool webHomeFailed = false;  // WebView2 is missing or broke: the ImGui home stays
#endif
} app;

constexpr wchar_t kChoosePrompt[] = L"Choose where to start";
void invalidate(int frames = 3) { app.redraw = std::max(app.redraw, frames); }

using d1lw::exists;
using d1lw::narrow;
using d1lw::readFile;
using d1lw::widen;

constexpr wchar_t kScriptRel[] = L"\\tools\\launcher\\Start-D1Session.ps1";

// The repository: D1_REPO if it names one, else the nearest folder at or above the program that holds
// the session script and the lab's launcher (so Destiny.exe may sit in tools\launcher\build\bin).
std::wstring findRoot() {
    const auto holdsRepo = [](const std::wstring& dir) {
        return exists(dir + kScriptRel) && exists(dir + L"\\tools\\ps4_setup\\d1-full-game.ps1");
    };
    const std::wstring fromEnv = d1lw::envVar(L"D1_REPO");
    if (!fromEnv.empty() && holdsRepo(fromEnv)) return fromEnv;
    wchar_t exe[MAX_PATH * 4];
    GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
    std::wstring dir = exe;
    for (int i = 0; i < 8; ++i) {
        const size_t cut = dir.find_last_of(L"\\/");
        if (cut == std::wstring::npos) break;
        dir.resize(cut);
        if (holdsRepo(dir)) return dir;
    }
    return {};
}

std::wstring settingsFile() {
    const std::wstring appdata = d1lw::envVar(L"APPDATA");
    return appdata.empty() ? std::wstring() : d1l::userFolder(appdata) + L"\\launcher.env";
}

// %APPDATA%\ProjectTiger\launcher-state.txt: the session started last ("last_session=orbit"), to pick its tile next time.
std::wstring stateFile() {
    const std::wstring appdata = d1lw::envVar(L"APPDATA");
    return appdata.empty() ? std::wstring() : d1l::userFolder(appdata) + L"\\launcher-state.txt";
}

int cliActivity = 0;  // --activity <index> on the command line

constexpr wchar_t kActivitiesRel[] = L"\\tools\\launcher\\activities.tsv";
constexpr wchar_t kAllowRel[] = L"\\tools\\launcher\\remote-knobs.allow";  // the knobs the server may switch (ships with each release)

// The Missions & strikes list, from the repository; empty when the file is missing (the tile then opens an empty list: Play stays off).
void loadActivities() {
    std::vector<std::string> warnings;
    app.activities = d1l::parseActivities(readFile(app.root + kActivitiesRel), &warnings);
    for (const std::string& w : warnings) d1_events::write(L"activities: " + widen(w));
    int pick = 0;
    if (d1l::parseLastPick(readFile(stateFile()), pick) && d1l::findActivity(app.activities, pick)) app.activityPick = pick;
}

// The live mission status (d1l/mission_status.h): fetched once at startup on a thread of its own, held to 3 s; the list shows the baked labels
// until it lands and keeps them on any failure. Nothing is cached and the start never waits for it.
d1l::MissionStatusBoard& missionBoard() {
    static d1l::MissionStatusBoard* const board = new d1l::MissionStatusBoard;  // never destroyed: the fetch thread may outlive main
    return *board;
}

void startMissionStatusFetch() {
    std::string releaseUrl = d1l::kLatestReleaseUrl;
    if (const std::wstring over = d1lw::envVar(widen(d1l::kApiOverrideEnv).c_str()); !over.empty()) releaseUrl = narrow(over);
    const std::string url = d1l::missionStatusUrl(releaseUrl, narrow(d1lw::envVar(widen(d1l::kMissionStatusUrlEnv).c_str())));
    if (url.empty() || d1lw::envVar(widen(d1l::kNoRemoteKnobsEnv).c_str()) == L"1") return;
    const HWND window = app.window;
    try {
        const ULONGLONG began = GetTickCount64();
        std::thread([url, window, began] {
            try {
                std::string body, error;
                if (!d1_update::fetchSmallText(url, d1l::kMissionStatusMaxBytes, d1l::kMissionStatusTimeoutMs, body, error, false)) return;
                if (GetTickCount64() - began > static_cast<ULONGLONG>(d1l::kMissionStatusTimeoutMs)) return;  // the 3 s is in all: a late answer is dropped
                d1l::MissionStatusMap m = d1l::parseMissionStatus(body);
                if (m.empty()) return;
                missionBoard().set(std::move(m));
                if (window) InvalidateRect(window, nullptr, FALSE);
            } catch (...) {
            }
        }).detach();
    } catch (...) {
    }
}

void saveLastSession(d1l::Session s) {
    const std::wstring file = stateFile();
    if (file.empty()) return;
    d1lw::makeDirs(file.substr(0, file.find_last_of(L'\\')));
    // The tester terms' acceptance lives in this file too: carried over, never dropped by a new "last session".
    d1lw::writeFile(file, d1l::formatLastSession(s, app.activity, app.activityPick) + d1l::termsAcceptedLines(readFile(file)));  // best effort: a failure only loses the default tile
}

// --- the tester terms (d1l/terms.h) ------------------------------------------------------------------------------------------------
constexpr wchar_t kTermsRel[] = L"\\tools\\launcher\\terms.txt";

// True when the terms apply (a tester release), their file is valid and nothing is stored for their version: the first Play asks. The lab is never asked.
bool termsUndecided() { return d1l_wizard::testerMode() && app.terms.valid() && !app.termsAccepted && !app.termsDeclined; }
// True when recording and automatic reports are in force.
bool termsInForce() { return d1l::playTraceOn(d1l_wizard::testerMode(), app.termsAccepted); }

// Reads the acceptance again (the state file against the terms' version) and tells whoever shows or uses it.
// The Settings switch (and the lab's environment override) as the quiet retry sees it.
void syncAutoReportsSwitch() {
    d1_upload::setAutoReportsSwitch(d1l::autoReportsEnabled(d1l::parseKnobs(readFile(settingsFile())), narrow(d1lw::envVar(L"D1_LAUNCHER_AUTO_REPORTS"))));
}

void refreshTerms() {
    const d1l::TermsDecision decision = d1l::termsDecision(readFile(stateFile()), app.terms);
    app.termsAccepted = decision == d1l::TermsDecision::Accepted;
    app.termsDeclined = decision == d1l::TermsDecision::Declined || (decision == d1l::TermsDecision::None && app.termsDeclinedInMemory && app.terms.valid());
    d1l_settings::setTermsStatus(app.termsAccepted, app.terms.version);
    d1_report::setIncludePlayTrace(termsInForce());
    d1_upload::setTermsInForce(termsInForce());
    syncAutoReportsSwitch();
}

void loadTerms() {
    app.terms = d1l::parseTerms(readFile(app.root + kTermsRel));
    if (d1l_wizard::testerMode() && !app.terms.valid()) d1_events::write(L"terms: tools\\launcher\\terms.txt is missing or has no version: no play trace, no automatic reports");
    refreshTerms();
}

// "Accept": stores the version and the time; recording and reports are on from here. False when it could not be saved (nothing is turned on).
bool acceptTerms() {
    if (!app.terms.valid()) return false;
    const std::wstring file = stateFile();
    if (file.empty()) return false;
    d1lw::makeDirs(file.substr(0, file.find_last_of(L'\\')));
    if (!d1lw::writeFile(file, d1l::withTermsAccepted(readFile(file), app.terms.version, d1_events::nowUtcIso()))) {
        d1_events::write(L"terms: the acceptance could not be saved");
        d1ui::modalShow("Could not save your answer", "Destiny could not write its state file, so the terms cannot be accepted. Check that your user folder is writable.", {{"OK", 1, true}});
        return false;
    }
    app.termsDeclinedInMemory = false;
    // The Settings "Automatic reports" switch (D1_LAUNCHER_AUTO_REPORTS in launcher.env) is the durable control: accepting leaves it as it is.
    d1_events::write(L"terms: accepted, version " + widen(app.terms.version));
    refreshTerms();
    return true;
}

// "Don't accept" and "Withdraw": the decline is stored for this version (the latest decision wins); nothing is recorded and nothing is sent
// automatically from here, and queued automatic reports and reports holding a play trace are deleted. Play is not affected.
void declineTerms(bool withdraw) {
    const std::wstring file = stateFile();
    bool saved = false;
    if (!file.empty() && app.terms.valid()) {
        d1lw::makeDirs(file.substr(0, file.find_last_of(L'\\')));
        saved = d1lw::writeFile(file, d1l::withTermsDeclined(readFile(file), app.terms.version, d1_events::nowUtcIso()));
    }
    if (!saved && app.termsAccepted) {  // the write failed and it was accepted: say so, it still is
        d1_events::write(L"terms: the withdrawal could not be saved");
        d1ui::modalShow("Could not withdraw", "Destiny could not write its state file, so the terms are still accepted.", {{"OK", 1, true}});
        return;
    }
    app.termsDeclinedInMemory = !saved;  // not accepted either way: nothing is recorded for this run
    d1_events::write(withdraw ? L"terms: withdrawn" : L"terms: not accepted");
    refreshTerms();
    const int purged = d1_upload::purgePendingForDecline();
    if (purged > 0) d1_events::write(L"terms: deleted " + std::to_wstring(purged) + L" queued automatic report(s)");
}

constexpr wchar_t kWhatWorksRel[] = L"\\tools\\launcher\\what-works.txt";

// The "What works now" panel's text, from the release (like activities.tsv); a missing or unreadable file leaves the panel out, silently.
void loadWhatWorks() { app.whatWorks = d1l::parseWhatWorks(readFile(app.root + kWhatWorksRel)); }

// The home screen opens on Play, as the real game opens on its one main choice; the last session no longer moves the selection.
void selectLastSessionTile() {
    app.home.selected = 0;
    for (int i = 0; i < 5; ++i) app.home.grow[i] = i == 0 ? 1.0f : 0.0f;
}

std::wstring logFile() {
    std::wstring base = d1lw::envVar(L"LOCALAPPDATA");
    if (base.empty()) base = d1lw::envVar(L"TEMP");
    const std::wstring dir = d1l::userFolder(base);
    d1lw::makeDirs(dir);
    return dir + L"\\destiny-launcher.log";
}

std::string nowName() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return d1l::runName(t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
}

d1l::Command commandFor(d1l::Session s, bool dryRun) {
    const std::wstring settings = !app.remoteSettings.empty() && exists(app.remoteSettings) ? app.remoteSettings : settingsFile();
    return d1l::sessionCommand(s, narrow(app.pwsh.empty() ? L"pwsh.exe" : app.pwsh), narrow(app.root + kScriptRel), nowName(),
                               exists(settings) ? narrow(settings) : std::string(), dryRun, app.activity, termsInForce(), app.itemsPort, app.hosted);
}

// "Start over on This PC", after the player said yes: the player store of This PC's own Guardian (the responder's default folder) is renamed
// aside. Returns what to tell the player, or "" with `error` set and nothing changed.
std::string startOverThisPc(std::string& error);

struct ProcessEntry {
    DWORD id;
    std::wstring name;
};
std::vector<ProcessEntry> allProcesses() {
    std::vector<ProcessEntry> list;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return list;
    PROCESSENTRY32W e{};
    e.dwSize = sizeof e;
    for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e)) list.push_back({e.th32ProcessID, e.szExeFile});
    CloseHandle(snap);
    return list;
}

// The ids of every process in the job (the script, the servers, the emulator and what they started).
std::vector<DWORD> jobProcessIds() {
    std::vector<DWORD> ids;
    if (!app.job) return ids;
    constexpr size_t kMax = 512;
    std::vector<char> buffer(sizeof(JOBOBJECT_BASIC_PROCESS_ID_LIST) + kMax * sizeof(ULONG_PTR));
    auto* list = reinterpret_cast<JOBOBJECT_BASIC_PROCESS_ID_LIST*>(buffer.data());
    if (!QueryInformationJobObject(app.job, JobObjectBasicProcessIdList, list, static_cast<DWORD>(buffer.size()), nullptr)) return ids;
    for (DWORD i = 0; i < list->NumberOfProcessIdsInList; ++i) ids.push_back(static_cast<DWORD>(list->ProcessIdList[i]));
    return ids;
}

struct FindWindowState {
    const std::vector<DWORD>* ids;
    HWND found;
};
BOOL CALLBACK findGameWindow(HWND w, LPARAM p) {
    auto* s = reinterpret_cast<FindWindowState*>(p);
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER) != nullptr) return TRUE;
    if (std::find(s->ids->begin(), s->ids->end(), pid) == s->ids->end()) return TRUE;
    RECT r{};
    GetWindowRect(w, &r);
    if (r.right - r.left < 320 || r.bottom - r.top < 200) return TRUE;
    s->found = w;
    return FALSE;
}

// The emulator's window, among the processes this launcher started (never another shadPS4 on the PC).
HWND gameWindow(const std::vector<DWORD>& emulatorIds) {
    if (emulatorIds.empty()) return nullptr;
    FindWindowState s{&emulatorIds, nullptr};
    EnumWindows(findGameWindow, reinterpret_cast<LPARAM>(&s));
    return s.found;
}

void setStatus(const std::wstring& line, const std::wstring& detail = L"") {
    app.statusLine = line;
    app.detailLine = detail;
    invalidate();
}
void showChoice(bool home) {
    if (home) app.oneRun = false;  // the player is at Home now: a Play from here stays open
    // Back at the home screen: no session, so no item manager address and the Items button is idle again.
    app.itemsPort = 0;
    d1items::hostedEnd();
    if (home) d1items::endWithGame();  // (false: a start goes through here too)
    invalidate();
}  // the phase picks the screen
// `id` names the text in the timeline (never the text itself: it may hold log lines).
void fail(const std::wstring& text, bool offerReport = false, const char* id = "start-failed", const char* title = "Destiny could not start") {
    d1_events::write(L"dialog shown: " + widen(title) + L", text id " + widen(id) + (offerReport ? L", offers a crash report" : L""));
    app.crashOffered = offerReport;
    app.whoDialog = app.loginDialog = false;
    std::vector<d1ui::ModalButton> buttons;
    if (offerReport) buttons.push_back({"Send a crash report…", 2, false});  // opens the dialog: nothing is sent before Send there
    buttons.push_back({"OK", 1, true});
    d1ui::modalShow(title, narrow(text), buttons, d1ui::ModalKind::Problem, true);
    invalidate();
}

// A line in %LOCALAPPDATA%\ProjectTiger\destiny-launcher-events.log: the launcher's timeline, kept across sessions (unlike the start log),
// one line per event with UTC milliseconds, rotated at 1 MB (event_log.h). The tester key and the server address are hidden in it.
void logEvent(const std::wstring& line) { d1_events::write(line); }

// --- The maintenance notice (notice.h) -------------------------------------------------------------------------------------------------
// Polled once when the launcher opens and then every 60 s on a thread of its own (3 s each, never cached on disk); shown as a banner on the home
// and in-session screens; and kept current in a file for the emulator (D1_NOTICE_FILE) while a session runs. Any failure means "no notice".
d1l::NoticeBoard& noticeBoard() {
    static d1l::NoticeBoard* const board = new d1l::NoticeBoard;  // never destroyed: the poll thread may outlive main
    return *board;
}

bool noticeOff() { return d1lw::envVar(widen(d1l::kNoNoticeEnv).c_str()) == L"1"; }

// What D1_LOCAL_RELAY_URL in launcher.env says for the hosted-servers path (tester mode, hosted chosen; else Off). Read from launcher.env at most once
// a second (the Home screen asks every frame; the report threads ask too), or at once when `fresh`. Active: Play goes to the tester's own relay.
// Rejected: Play will not start and Home says why. Off: nothing changes.
struct LocalView {
    d1l::LocalRelay::State state = d1l::LocalRelay::State::Off;
    std::string hostPort, reason;
};
LocalView localView(bool fresh = false) {
    static std::mutex lock;
    static ULONGLONG lastRead = 0;
    static LocalView view;
    std::lock_guard<std::mutex> g(lock);
    const ULONGLONG now = GetTickCount64();
    if (fresh || now - lastRead > 1000 || lastRead == 0) {
        lastRead = now;
        view = {};
        if (d1l_wizard::testerMode() && d1_hosted::servers(true) == d1l::Servers::Hosted) {
            const d1l::LocalRelay lr = d1_hosted::localRelay();
            view.state = lr.state;
            view.hostPort = lr.hostPort;
            view.reason = lr.reason;
        }
    }
    return view;
}
bool localServersActive() { return localView().state == d1l::LocalRelay::State::Active; }

long long unixNow() {
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    const ULONGLONG t = (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    return static_cast<long long>(t / 10000000ULL) - 11644473600LL;
}

// The start time in this PC's local time, "14:30" (with the date when it is not today).
std::string localTimeText(long long unixSeconds) {
    if (unixSeconds <= 0) return {};
    const ULONGLONG t = static_cast<ULONGLONG>(unixSeconds + 11644473600LL) * 10000000ULL;
    FILETIME ft{static_cast<DWORD>(t & 0xFFFFFFFFu), static_cast<DWORD>(t >> 32)};
    SYSTEMTIME utc{}, local{}, nowLocal{};
    if (!FileTimeToSystemTime(&ft, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) return {};
    GetLocalTime(&nowLocal);
    char buf[48];
    if (local.wYear == nowLocal.wYear && local.wMonth == nowLocal.wMonth && local.wDay == nowLocal.wDay) {
        std::snprintf(buf, sizeof buf, "%02d:%02d", local.wHour, local.wMinute);
    } else {
        std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute);
    }
    return buf;
}

// The banner line for the screens ("" when there is no notice, or it has run its 5 minutes past the start).
std::string noticeBannerNow() {
    if (const LocalView v = localView(); v.state != d1l::LocalRelay::State::Off) {  // the hosted maintenance notice does not apply; the line says where Play goes
        return v.state == d1l::LocalRelay::State::Active ? d1l::localServersLabel(v.hostPort) : d1l::localServersRejectedBanner(v.reason);
    }
    const d1l::Notice n = noticeBoard().get();
    if (!n.present) return {};
    return d1l::noticeBannerText(n, unixNow(), localTimeText(n.start));
}

// The notice fetch held to 3 s in all (connect, send, every read together): the request runs on a thread of its own and is given up on at the
// deadline (the thread then finishes by itself; it owns copies of everything it uses). False on a timeout or any failure.
bool fetchNoticeBounded(const std::string& url, std::string& body) {
    struct Box {
        std::mutex m;
        std::condition_variable cv;
        bool done = false, ok = false;
        std::string body;
    };
    const auto box = std::make_shared<Box>();
    try {
        std::thread([box, url] {
            std::string b, e;
            bool ok = false;
            try {
                ok = d1_update::fetchSmallText(url, d1l::kNoticeMaxBytes, d1l::kNoticeTimeoutMs, b, e, false);
            } catch (...) {
            }
            std::lock_guard<std::mutex> g(box->m);
            box->ok = ok;
            box->body = std::move(b);
            box->done = true;
            box->cv.notify_all();
        }).detach();
    } catch (...) {
        return false;
    }
    std::unique_lock<std::mutex> lk(box->m);
    if (!box->cv.wait_for(lk, std::chrono::milliseconds(d1l::kNoticeTimeoutMs), [&] { return box->done; }) || !box->ok) return false;
    body = box->body;
    return true;
}

// The public info the home shows (/api/players-online, /api/rotation), fetched once a minute on a thread of its own, like the notice. Empty text
// is "not available"; the status says Online once players-online has answered, Unreachable when it did not, and is empty before the first try.
struct InfoBoard {
    std::mutex m;
    std::string players, rotation, status;
};
InfoBoard& infoBoard() {
    static InfoBoard* const board = new InfoBoard;  // never destroyed: the poll thread may outlive main
    return *board;
}

void startInfoPoll() {
    if (noticeOff()) return;
    std::string releaseUrl = d1l::kLatestReleaseUrl;
    if (const std::wstring over = d1lw::envVar(widen(d1l::kApiOverrideEnv).c_str()); !over.empty()) releaseUrl = narrow(over);
    const std::string playersUrl = d1l::siteApiUrl(releaseUrl, d1l::kPlayersOnlinePath);
    const std::string rotationUrl = d1l::siteApiUrl(releaseUrl, d1l::kRotationPath);
    if (playersUrl.empty() || rotationUrl.empty()) return;
    try {
        std::thread([playersUrl, rotationUrl] {
            for (;;) {
                try {
                    std::string players, rotation, status;
                    if (localView().state != d1l::LocalRelay::State::Off) {  // not Our servers' data while the tester plays on their own relay
                        status.clear();
                    } else {
                        std::string body;
                        status = "Unreachable";
                        if (fetchNoticeBounded(playersUrl, body)) {
                            players = d1l::playersOnlineText(body);
                            if (!players.empty()) status = "Online";
                        }
                        body.clear();
                        if (fetchNoticeBounded(rotationUrl, body)) rotation = d1l::rotationText(body);
                    }
                    std::lock_guard<std::mutex> g(infoBoard().m);
                    infoBoard().players = std::move(players);
                    infoBoard().rotation = std::move(rotation);
                    infoBoard().status = std::move(status);
                } catch (...) {
                }
                for (int i = 0; i < d1l::kNoticePollSeconds * 4; ++i) Sleep(250);
            }
        }).detach();
    } catch (...) {
    }
}

void startNoticePoll() {
    if (noticeOff()) return;
    std::string releaseUrl = d1l::kLatestReleaseUrl;
    if (const std::wstring over = d1lw::envVar(widen(d1l::kApiOverrideEnv).c_str()); !over.empty()) releaseUrl = narrow(over);
    const std::string url = d1l::noticeUrl(releaseUrl, narrow(d1lw::envVar(widen(d1l::kNoticeUrlEnv).c_str())));
    if (url.empty()) return;
    const HWND window = app.window;
    try {
        std::thread([url, window] {
            int state = -1;  // -1 nothing logged yet, 0 no notice, 1 a notice, 2 the fetch failed (logged once per change)
            d1l::Notice logged;
            for (;;) {
                try {
                    std::string body;
                    d1l::Notice n;
                    int now = 2;
                    if (localView().state != d1l::LocalRelay::State::Off) {  // a local session is not held up by the hosted notice: no request while D1_LOCAL_RELAY_URL is set
                        noticeBoard().set(n);
                        now = 0;
                    } else if (fetchNoticeBounded(url, body)) {
                        n = d1l::parseNotice(body);
                        now = n.present ? 1 : 0;
                    }
                    noticeBoard().set(n);
                    if (now != state || (now == 1 && n != logged)) {
                        d1_events::write(now == 1   ? L"notice: " + widen(n.message) + L" (start " + std::to_wstring(n.start) + L")"
                                         : now == 0 ? std::wstring(L"notice: none")
                                                    : std::wstring(L"notice: not available (treated as none)"));
                        state = now;
                        logged = n;
                    }
                } catch (...) {
                }
                if (window) InvalidateRect(window, nullptr, FALSE);
                for (int i = 0; i < d1l::kNoticePollSeconds * 4; ++i) Sleep(250);
            }
        }).detach();
    } catch (...) {
    }
}

// The notice file of this install, in the launcher's own data folder (not the emulator's user folder): notice-<8 hex of the install folder>.txt.
std::wstring noticeFilePath() {
    const std::wstring folder = d1_report::launcherLogFolder();
    if (folder.empty()) return {};
    unsigned hash = 2166136261u;  // FNV-1a over the install folder, so two installs do not share a file
    for (wchar_t c : app.root) hash = (hash ^ static_cast<unsigned>(std::towlower(c))) * 16777619u;
    wchar_t name[40];
    std::swprintf(name, 40, L"\\notice-%08x.txt", hash);
    return folder + name;
}

std::optional<std::string> noticeFileLast;  // what the file holds ("" = none); empty optional: not looked at since this session began

// Replaces `path` with `bytes` atomically (a temp file in the same folder, then a replace).
bool replaceFileAtomically(const std::wstring& path, const std::string& bytes) {
    d1lw::makeDirs(d1_report::launcherLogFolder());
    const std::wstring tmp = path + L".tmp";
    if (d1lw::writeFile(tmp, bytes) && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}

// Makes the notice file say "no notice": deleted, or (when the emulator has it open and it cannot be deleted) replaced by an empty file, which the
// emulator reads as no notice. False when neither worked: the caller tries again later.
bool clearNoticeFile(const std::wstring& path) {
    if (DeleteFileW(path.c_str())) return true;
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return true;
    return replaceFileAtomically(path, std::string());
}

// Brings the file in line with the notice: written atomically only when the content changes, removed when there is no notice.
void syncNoticeFile() {
    if (noticeOff()) return;
    const std::wstring path = noticeFilePath();
    if (path.empty()) return;
    // Own local servers: the emulator is never given a hosted notice, whatever the board holds.
    std::string want = localView().state == d1l::LocalRelay::State::Active ? std::string() : d1l::noticeFileContent(noticeBoard().get(), unixNow());
    // On a player's PC while Our servers are down: the relay client's own words (docs/players-pcs-take-over.md).
    if (app.hosted) {
        const std::string moved = readFile(d1l::userFolder(d1lw::envVar(L"LOCALAPPDATA")) + L"\\take-over\\moved");
        if (moved.rfind("v1\n", 0) == 0 && moved.size() <= 600) want = moved;
    }
    if (noticeFileLast && *noticeFileLast == want) return;
    if (!(want.empty() ? clearNoticeFile(path) : replaceFileAtomically(path, want))) return;  // tried again at the next tick
    noticeFileLast = want;
}

void removeNoticeFile() {
    const std::wstring path = noticeFilePath();
    if (path.empty()) return;
    if (clearNoticeFile(path)) noticeFileLast = std::string();
}

// "Run without the emulator": bin\native of this start ("" = the emulator). The two variables below reach only the processes of that start: D1_SHADPS4 says
// where the emulator is (d1native stands under its file name there) and D1_LAUNCHER_NATIVE is the start script's word for "this start runs d1native".
std::wstring g_nativeDir;
// The in-game report request and result files (D1_REPORT_REQUEST, D1_REPORT_RESULT) beside the launcher's logs, and the folder of the screenshots: the
// emulator's, or d1native's own (its user folder, native/src/loader.c).
d1_ingame::Paths inGameReportPaths() {
    d1_ingame::Paths p;
    const std::wstring folder = d1_report::launcherLogFolder();
    if (!folder.empty()) {
        p.request = folder + L"\\" + widen(d1l::kReportRequestFileName);
        p.result = folder + L"\\" + widen(d1l::kReportResultFileName);
    }
    if (!g_nativeDir.empty()) {
        if (const std::wstring local = d1lw::envVar(L"LOCALAPPDATA"); !local.empty()) p.screenshots = local + L"\\d1native\\screenshots";
    } else if (!app.emulatorDir.empty()) {
        p.screenshots = app.emulatorDir + L"\\user\\screenshots";
    }
    return p;
}

struct ScopedNativeEnv {  // this process' environment for the length of one check (the scripts it runs read it); put back by the destructor
    std::wstring old;
    bool on = !g_nativeDir.empty();
    ScopedNativeEnv() {
        if (!on) return;
        old = d1lw::envVar(L"D1_SHADPS4");
        SetEnvironmentVariableW(L"D1_SHADPS4", g_nativeDir.c_str());
        SetEnvironmentVariableW(L"D1_LAUNCHER_NATIVE", L"1");
    }
    ~ScopedNativeEnv() {
        if (!on) return;
        SetEnvironmentVariableW(L"D1_SHADPS4", old.empty() ? nullptr : old.c_str());
        SetEnvironmentVariableW(L"D1_LAUNCHER_NATIVE", nullptr);
    }
};

// The environment block for the start script: this process' environment with the additions of d1l::sessionEnvAdditions (D1_NOTICE_FILE, D1_MARK_FILE,
// D1_LAUNCHER_SERVERS; never set empty), and when hosted the Guardian name and the relay address as before. This process' own environment is not changed.
std::wstring sessionEnvironment(bool hosted, const std::string& relayUrl, const std::string& playerName) {
    std::vector<std::wstring> current;
    if (LPWCH block = GetEnvironmentStringsW()) {
        for (const wchar_t* p = block; *p;) {
            const size_t n = wcslen(p);
            current.emplace_back(p, n);
            p += n + 1;
        }
        FreeEnvironmentStringsW(block);
    }
    SYSTEMTIME t;
    GetSystemTime(&t);
    const std::wstring folder = d1_report::launcherLogFolder();
    if (!folder.empty()) d1lw::makeDirs(folder);
    const std::wstring markFile = folder.empty() ? std::wstring() : folder + L"\\" + widen(d1l::markFileName(t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond));
    const d1_ingame::Paths report = inGameReportPaths();
    const auto add = d1l::sessionEnvAdditions(hosted, noticeOff(), narrow(noticeFilePath()), narrow(markFile), hosted ? d1items::hostedUrl() : d1items::localUrl(), narrow(report.request),
                                              narrow(report.result));
    if (hosted) {
        current = d1l::withEnvEntry(current, d1l::kPlayerNameEnv, d1l::accountNameOk(playerName) ? widen(playerName) : std::wstring());
        current = d1l::withEnvEntry(current, d1l::kRelayUrlEnv, widen(relayUrl));
        // the relay client asks there again when the address is dead; never for an address set by hand
        current = d1l::withEnvEntry(current, L"D1_LAUNCHER_RELAY_API", app.localPlay ? std::wstring() : widen(d1l::kRelayEndpoint));
    }
    if (!g_nativeDir.empty()) {
        current = d1l::withEnvEntry(current, L"D1_SHADPS4", g_nativeDir);
        current = d1l::withEnvEntry(current, L"D1_LAUNCHER_NATIVE", L"1");
    }
    for (std::size_t i = 0; i + 1 < add.size(); ++i) current = d1l::withEnvEntry(current, widen(add[i].first), widen(add[i].second));
    // The last entry (D1_LAUNCHER_SERVERS) is never empty and goes through the block builder, which sorts the block.
    return d1l::childEnvironmentBlock(current, widen(add.back().first), widen(add.back().second));
}

const wchar_t* phaseName(Phase p) {
    switch (p) {
    case Phase::Choose: return L"home";
    case Phase::Checking: return L"checking";
    case Phase::Starting: return L"starting";
    case Phase::Playing: return L"playing";
    case Phase::Waiting: return L"waiting";
    case Phase::Updating: return L"updating";
    }
    return L"unknown";
}

// What the report's summary says of the last outcome (see d1l::SessionFacts).
void setOutcome(const std::wstring& text) { d1_report::sessionFacts().lastOutcome = narrow(text); }

// Automatic reports (with the play trace) are on exactly when the tester terms are accepted. launcher.env's D1_LAUNCHER_AUTO_REPORTS=0 (or the
// same environment variable) turns them off for the lab; Settings has the "Automatic reports" switch, which writes the same knob.
bool autoReportsOn() {
    const auto knobs = d1l::parseKnobs(readFile(settingsFile()));
    return d1l::autoReportsAllowed(d1l_wizard::testerMode(), app.termsAccepted, knobs, narrow(d1lw::envVar(L"D1_LAUNCHER_AUTO_REPORTS")));
}

void maybeAutoReport(const char* kind, const char* reason, bool blocking = false) {
    if (app.autoReportSent || !autoReportsOn()) return;
    app.autoReportSent = true;
    const auto& f = d1_report::sessionFacts();
    const std::string desc = d1l::autoReportDescription(reason, f.session, f.lastOutcome);
    logEvent(L"auto-report started (" + widen(kind) + L"): " + widen(reason));
    d1_upload::setNoticeWindow(app.window);  // "Report sent (id)" comes back as d1_upload::kMsgAutoSent
    d1l_wizard::autoSubmitReport(app.root, kind, desc, blocking);
}

// %APPDATA%\ProjectTiger\d1video.json: the F10 panel's field of view, sensitivities, invert Y and stats mode, kept between sessions.
std::filesystem::path panelFile() {
    const std::wstring appdata = d1lw::envVar(L"APPDATA");
    return appdata.empty() ? std::filesystem::path() : std::filesystem::path(d1l::userFolder(appdata)) / L"d1video.json";
}

// Before the config.json guard restores: what the F10 panel saved during the session is carried to the next start (size and rate to
// launcher.env, the rest to d1video.json). Nothing is carried when the live file does not parse; a failure is logged and the restore goes on.
void keepPanelSettings() {
    if (!app.configSnapped || app.emulatorDir.empty()) return;
    app.configSnapped = false;
    std::string live;
    if (!d1l::readFileBytes(std::filesystem::path(app.emulatorDir) / L"user" / L"config.json", live)) return;
    d1l::PanelKept kept;
    std::string error;
    if (!d1l::panelKept(live, app.configAtStart, kept, error)) {
        logEvent(L"did not keep the F10 panel's settings (config.json does not parse: " + widen(error) + L")");
        return;
    }
    if (!kept.any()) return;
    bool ok = true;
    if (kept.width != 0 || kept.fps >= 0) {
        const std::wstring file = settingsFile();
        auto knobs = d1l::parseKnobs(readFile(file));
        d1l::setKnobsFromPanel(knobs, kept.width, kept.height, kept.fps);
        ok = !file.empty() && d1l::writeDurable(std::filesystem::path(file), d1l::writeKnobs(knobs));
    }
    if (!kept.extras.empty()) {
        const std::filesystem::path p = panelFile();
        std::error_code ec;
        if (!p.empty()) std::filesystem::create_directories(p.parent_path(), ec);
        ok = !p.empty() && d1l::writeDurable(p, kept.extras + "\n") && ok;
    }
    logEvent(ok ? L"kept the F10 panel's settings: " + widen(kept.summary) : L"could not keep the F10 panel's settings: " + widen(kept.summary));
}

// Puts the emulator's files back to their original bytes (checked by length and hash) after a session changed them.
void restoreFiles() {
    keepPanelSettings();
    std::wstring problems;
    for (auto& g : app.guards) {
        std::string error;
        if (!g->restore(error)) problems += widen(error) + L"\n";
    }
    app.guards.clear();
    if (!problems.empty()) {
        logEvent(L"restore failed: " + problems);
        MessageBoxW(app.window, problems.c_str(), L"Destiny: the emulator's files", MB_OK | MB_ICONERROR);
    }
}

struct ProcInfo {
    std::wstring path;
    ULONGLONG created = 0;  // FILETIME
};
// The full image path and the creation time of a process, from an open handle.
bool queryProcess(HANDLE h, ProcInfo& out) {
    std::wstring buf(32768, L'\0');
    DWORD n = static_cast<DWORD>(buf.size());
    if (!QueryFullProcessImageNameW(h, 0, buf.data(), &n)) return false;
    buf.resize(n);
    FILETIME c{}, e{}, k{}, u{};
    if (!GetProcessTimes(h, &c, &e, &k, &u)) return false;
    out.path = buf;
    out.created = (static_cast<ULONGLONG>(c.dwHighDateTime) << 32) | c.dwLowDateTime;
    return true;
}

std::wstring emulatorExe() { return app.emulatorDir.empty() ? std::wstring() : app.emulatorDir + L"\\shadPS4.exe"; }

// A shadPS4.exe outside the session's job that is this session's emulator by path and start time (d1l::isSessionEmulator). The
// process is adopted (kept with its creation time) so that stopEverything can stop exactly it.
bool adoptOutsideJob(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    ProcInfo info;
    const bool ok = h && queryProcess(h, info) && d1l::isSessionEmulator(false, info.path, emulatorExe(), info.created, app.startedFileTime);
    if (h) CloseHandle(h);
    // An id already adopted counts only while it is still the same process (same creation time): a reused id is dropped.
    for (auto it = app.adopted.begin(); it != app.adopted.end(); ++it) {
        if (it->first != pid) continue;
        if (ok && it->second == info.created) return true;
        app.adopted.erase(it);
        break;
    }
    if (!ok) return false;
    app.adopted.push_back({pid, info.created});
    logEvent(L"the emulator (process " + std::to_wstring(pid) + L") was not in the session's job; recognised by its path and start time");
    return true;
}

// Ends the adopted emulators: each is opened again and its path and creation time re-checked on that handle before it is ended.
void stopAdopted() {
    for (const auto& a : app.adopted) {
        HANDLE h = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, a.first);
        if (!h) {
            // ERROR_INVALID_PARAMETER: the process is gone (nothing to stop). Anything else: it may still run.
            const DWORD e = GetLastError();
            if (e != ERROR_INVALID_PARAMETER) {
                logEvent(L"the emulator (process " + std::to_wstring(a.first) + L") could not be stopped (Windows error " + std::to_wstring(e) +
                         L"); the settings files may be overwritten when it closes");
            }
            continue;
        }
        ProcInfo info;
        if (queryProcess(h, info) && info.created == a.second &&
            d1l::isSessionEmulator(false, info.path, emulatorExe(), info.created, app.startedFileTime)) {
            TerminateProcess(h, 1);
            WaitForSingleObject(h, 30000);  // it rewrites config.json as it ends: before the files are put back
        }
        CloseHandle(h);
    }
    app.adopted.clear();
}

// Seeds the tracker with the script and every job member, then adds every process they (or an exited one of them) started.
void trackSession() {
    if (!app.tracker) return;
    app.tracker->seed(app.scriptId);
    for (const DWORD id : jobProcessIds()) app.tracker->seed(id);
    app.tracker->grow();
    // The timeline learns each process once (its own handle, so its exit code can be read after the tracker lets go).
    for (const d1l::TrackedProcess& p : app.tracker->all()) {
        if (!app.watch.knows(p.id)) app.watch.note(p.id, p.parentId, p.name, p.handle);
    }
}

std::wstring processList(const std::vector<d1l::TrackedProcess>& list) {
    std::wstring text;
    for (const auto& p : list) text += (text.empty() ? L"" : L", ") + p.name + L" (" + std::to_wstring(p.id) + L")";
    return text;
}

// Ends the tracked processes that are outside the job, by their handles: servers and helpers first, then the emulator (it rewrites
// config.json as it ends, so it gets its long wait). One event-log line says which they were.
void stopOutsideJob() {
    if (!app.tracker) return;
    app.tracker->grow();
    const auto isEmulator = [](const d1l::TrackedProcess& p) {
        ProcInfo info;
        return queryProcess(p.handle, info) && d1l::isSessionEmulator(false, info.path, emulatorExe(), info.created, app.startedFileTime);
    };
    std::vector<d1l::TrackedProcess> stopped, still;
    app.tracker->stopOutside(app.job, isEmulator, 10000, stopped, still);
    app.tracker->stopOutside(app.job, {}, 30000, stopped, still);  // what is left: the emulator
    still.erase(std::remove_if(still.begin(), still.end(), [](const d1l::TrackedProcess& p) { return !d1l::SessionTracker::running(p); }), still.end());
    if (!stopped.empty()) {
        logEvent(std::to_wstring(stopped.size()) + L" process(es) of this session were outside the job and were stopped: " + processList(stopped));
    }
    if (!still.empty()) logEvent(L"could not be stopped: " + processList(still));
}

void stopEverything() {
    trackSession();
    app.watch.poll(false);
    // What is still running when the session is stopped (nothing: no line, so a second stop writes nothing).
    {
        std::wstring running;
        if (app.tracker) {
            for (const d1l::TrackedProcess& p : app.tracker->all()) {
                if (d1l::SessionTracker::running(p)) running += (running.empty() ? L"" : L", ") + p.name + L" (" + std::to_wstring(p.id) + L")";
            }
        }
        if (!running.empty()) logEvent(L"stopping the session; still running: " + running);
    }
    if (app.job) {
        TerminateJobObject(app.job, 1);
        // The emulator rewrites config.json as it ends: wait until every process is gone (10 s, then up to 20 s
        // more if one is still alive) before the original files are put back.
        for (int i = 0; i < 600; ++i) {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
            if (!QueryInformationJobObject(app.job, JobObjectBasicAccountingInformation, &info, sizeof info, nullptr) ||
                info.ActiveProcesses == 0) {
                break;
            }
            Sleep(50);
        }
        stopOutsideJob();  // a child started while the job ended is found by its parent's handle
        CloseHandle(app.job);
        app.job = nullptr;
    }
    stopAdopted();
    app.watch.poll(true);  // the end, and exit code, of everything that was just stopped
    app.tracker.reset();  // closes the held handles; only now may an id be reused
    if (app.process) {
        CloseHandle(app.process);
        app.process = nullptr;
    }
    removeNoticeFile();  // the session is over: the emulator reads no more
    d1_ingame::end();    // no more in-game reports; the request and result files are deleted
    restoreFiles();
}

std::wstring describe(d1l::Session s) {
    switch (s) {
    case d1l::Session::Mission1:
        if (app.activity > 0) {
            const std::string name = d1l::activityStatus(app.activities, app.activity);
            if (!name.empty()) return widen(name) + L" (activity " + std::to_wstring(app.activity) + L")";
        }
        return L"Mission 1: A Guardian Rises";
    case d1l::Session::Tower: return L"The Tower: the mission completes itself; hold CONTINUE when it appears";
    default: return L"Orbit, with the Director open";
    }
}

// Script or relay output that a window shows: the secrets (the tester key, the relay address) hidden as in a bug report.
std::string shown(const std::string& text) { return d1l::hideSecretsIn(text, d1_hosted::secretsForRedaction()); }

// A path in one canonical form, so that the 8.3 name, a junction or a different case of the same folder compare equal: the final path of
// the opened file or folder; failing that the long form; failing that the full path; failing that the text as given.
std::wstring canonicalPath(const std::wstring& raw) {
    if (raw.empty()) return raw;
    HANDLE h = CreateFileW(raw.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        std::wstring buf(32768, L'\0');
        const DWORD n = GetFinalPathNameByHandleW(h, buf.data(), static_cast<DWORD>(buf.size()), VOLUME_NAME_DOS);
        CloseHandle(h);
        if (n > 0 && n < buf.size()) {
            buf.resize(n);
            if (buf.compare(0, 8, L"\\\\?\\UNC\\") == 0) return L"\\\\" + buf.substr(8);
            if (buf.compare(0, 4, L"\\\\?\\") == 0) return buf.substr(4);
            return buf;
        }
    }
    std::wstring full(32768, L'\0');
    DWORD n = GetFullPathNameW(raw.c_str(), static_cast<DWORD>(full.size()), full.data(), nullptr);
    if (n == 0 || n >= full.size()) return raw;
    full.resize(n);
    std::wstring longForm(32768, L'\0');
    n = GetLongPathNameW(full.c_str(), longForm.data(), static_cast<DWORD>(longForm.size()));
    if (n == 0 || n >= longForm.size()) return full;
    longForm.resize(n);
    return longForm;
}

// The programs of this install that are still running: processes named like one of ours whose image path is inside `folders` (the
// install's own emulator and server folders), or whose path cannot be read (it may well be ours). Another shadPS4 the player has open
// for something else is not listed. Each entry reads "name (process id N, path)".
std::vector<std::wstring> ownRunning(const std::vector<ProcessEntry>& all, std::initializer_list<const wchar_t*> names, const std::vector<std::wstring>& folders) {
    std::vector<std::wstring> canonical;
    for (const std::wstring& f : folders) {
        if (!f.empty()) canonical.push_back(canonicalPath(f));
    }
    std::vector<std::wstring> found;
    for (const ProcessEntry& p : all) {
        bool ours = false;
        for (const wchar_t* n : names) ours = ours || _wcsicmp(p.name.c_str(), n) == 0;
        if (!ours) continue;
        std::wstring path;
        if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p.id)) {
            ProcInfo info;
            if (queryProcess(h, info)) path = canonicalPath(info.path);
            CloseHandle(h);
        }
        bool inside = path.empty();
        for (const std::wstring& f : canonical) inside = inside || d1l::pathIsInside(path, f);
        if (!inside) continue;
        found.push_back(p.name + L" (process id " + std::to_wstring(p.id) + L", " + (path.empty() ? L"its location could not be read" : path) + L")");
    }
    return found;
}

// "Run without the emulator (experimental)": with the release's native files (bin\native: d1native under the emulator's file
// name, SDL3.dll beside it), the emulator folder is bin\native. Everything else (the relay, the Guardian name, the patch, the window, the log) is the
// emulator's own start; Start-D1ContainedBoot.ps1 runs the file the same way. D1_SHADPS4 is set for this process (and so for the scripts it
// starts) only in the environment of what the start runs (ScopedNativeEnv, sessionEnvironment); this process' own is never left changed. Without the files Play uses the emulator.
void chooseGameRunner(const std::wstring& root) {
    g_nativeDir.clear();
    if (!d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile()))).native) return;
    const std::wstring dir = root + L"\\bin\\native";
    if (!exists(dir + L"\\shadPS4.exe") || !exists(dir + L"\\SDL3.dll")) {
        // Settings doesn't show the option without the files, so it can't be turned off there: nothing to warn about
        logEvent(L"Run without the emulator: not used, this install has no native files (bin\\native); Play uses the emulator");
        return;
    }
    g_nativeDir = dir;
    logEvent(L"Run without the emulator: Play starts the native game runner (bin\\native)");
}

// The checks that need no relay address: PowerShell, running leftovers, the folders, the emulator, the setup's own checks. Empty = ready.
// Runs on a worker thread, before the address is asked for (so a broken game folder spends no request).
std::wstring localChecks(std::wstring root, std::wstring pwsh) {
    // In tester mode a failure of the setup (not "already running") opens the setup window instead of an error dialog.
    app.setupNeeded = false;
    app.gameWarning.clear();
    chooseGameRunner(root);
    const bool tester = d1l_wizard::testerMode();
    const auto needsSetup = [tester](std::wstring message) {
        app.setupNeeded = tester;
        return message;
    };
    if (pwsh.empty()) {
        return needsSetup(L"PowerShell 7 (pwsh.exe) was not found.\n\nInstall it (https://aka.ms/powershell) and start Destiny again.");
    }
    std::string out;
    DWORD code = 0;
    // The lab's own resolver: D1_ROOT (or %APPDATA%\\ProjectTiger\\paths.json) names the lab folder.
    const std::wstring paths = L"\"" + pwsh + L"\" -NoProfile -ExecutionPolicy Bypass -File \"" + root + L"\\tools\\ps4_setup\\D1Paths.ps1\" ShadPS4";
    bool pathsOk;
    {
        ScopedNativeEnv native;  // D1Paths.ps1 reads D1_SHADPS4
        pathsOk = d1lw::runCapture(paths, root, 60000, out, code);
    }
    if (!pathsOk || code != 0) {
        const std::string tail = d1l::lastLines(out, 6);
        return needsSetup(L"The D1 folders are not set up.\n\nSet the environment variable D1_ROOT to your lab folder, or create "
               L"%APPDATA%\\ProjectTiger\\paths.json (see \"Local paths\" in ps4\\README.md and tools\\ps4_setup\\README.md).\n\n" +
               widen(shown(tail)));
    }
    std::wstring emulatorDir = widen(d1l::lastLines(out, 1));
    if (!exists(emulatorDir + L"\\shadPS4.exe")) {
        return needsSetup(L"The emulator was not found.\n\nExpected shadPS4.exe in " + emulatorDir +
               L".\nBuild or install the project's shadPS4 fork there (tools\\ps4_setup\\README.md) or set D1_SHADPS4.");
    }
    {
        // Leftovers of THIS install only: another emulator the player has open for something else is fine. The install's own folders are
        // the emulator's, the install's bin (bundled emulator and servers) and a D1_SERVER_BIN given by the player; the start script
        // repeats the check with the exact server folder.
        std::vector<std::wstring> folders = {emulatorDir, root + L"\\bin"};
        wchar_t serverBin[MAX_PATH] = L"";
        if (GetEnvironmentVariableW(L"D1_SERVER_BIN", serverBin, MAX_PATH) > 0) folders.push_back(serverBin);
        const auto left = ownRunning(allProcesses(), {L"shadPS4.exe", L"d1-responder.exe", L"shadnet-server.exe", L"d1-activity-host.exe", L"d1-relay.exe"}, folders);
        if (!left.empty()) {
            std::wstring list;
            for (const std::wstring& one : left) list += (list.empty() ? L"" : L"\n") + one;
            return L"This install's game or servers are still running:\n\n" + list +
                   L"\n\nClose the game window, wait a few seconds and try again. If it does not go away, end that process in Task Manager. "
                   L"Other emulator windows you have open are fine.";
        }
    }
    app.emulatorDir = emulatorDir;
    d1_report::setEmulatorFolder(emulatorDir);  // the report adds the emulator's live log from here
    {   // A mixed install (emulator or relay from another release): said in the timeline when the check is done. The start does not wait
        // for it: it runs on its own thread with the emulator folder resolved above; only the relay folder needs its own (short) resolver run.
        d1_diag::Inputs mix;
        mix.release = root;
        mix.checkEmulator = emulatorDir;
        mix.pwsh = pwsh;
        std::thread([mix] {
            for (const std::string& w : d1_diag::releaseCheckWarnings(d1_diag::releaseCheck(mix))) logEvent(L"release check: " + widen(w));
        }).detach();
    }
    // Tester mode: the setup's own checks too (the network block for this emulator, the pinned manifest...). The
    // dry run below cannot see them, and the contained boot refuses a start without them after the servers are up.
    if (tester) {
        const std::wstring setupProblems = d1l_wizard::blockingProblems(root, pwsh);
        if (!setupProblems.empty()) {
            return needsSetup(L"The setup is not finished.\n\n" + setupProblems);
        }
    }
    // Not blocking: game files that OneDrive keeps online only are fetched when the game reads them, which can fail its package check.
    // Attributes only (nothing is downloaded). The game folder comes from the same resolver as the setup's.
    std::string gameOut;
    DWORD gameCode = 0;
    const std::wstring gameCmd = L"\"" + pwsh + L"\" -NoProfile -ExecutionPolicy Bypass -File \"" + root + L"\\tools\\ps4_setup\\D1Paths.ps1\" Game";
    if (d1lw::runCapture(gameCmd, root, 60000, gameOut, gameCode) && gameCode == 0) {
        const int count = d1_diag::gameOnlineOnlyCount(widen(d1l::lastLines(gameOut, 1)));
        if (count > 0) {
            app.gameWarning = widen(d1l::onlineGameWarningText(count));
            logEvent(L"warning: " + std::to_wstring(count) + L" files of the game folder are online only in OneDrive (the start goes on)");
        }
    }
    return {};
}

// The session's own -DryRun. On the hosted servers it needs the relay address in its environment (contract rule B), so it runs
// only once the address is known.
std::wstring dryRunChecks(d1l::Session s, std::wstring root, std::wstring pwsh) {
    std::string out;
    DWORD code = 0;
    // The session's own dry run lists every input it needs and says MISSING or NOT READY for the ones it lacks.
    logEvent(L"dry run started");
    const d1l::Command dry = d1l::sessionCommand(s, narrow(pwsh), narrow(root + kScriptRel), nowName(),
                                                 exists(settingsFile()) ? narrow(settingsFile()) : std::string(), true, app.activity, termsInForce(), 0, app.hosted);
    // On the hosted servers the script's own dry run is given the address too (its environment alone), as the real start is.
    ScopedNativeEnv native;  // in the environment block below, and put back when this check ends
    std::wstring hostedEnv = app.hosted ? d1_hosted::childEnvironment(app.relayUrl, app.account.name) : std::wstring();
    const bool dryFinished = d1lw::runCapture(widen(dry.line()), root, 240000, out, code, nullptr, app.hosted ? &hostedEnv : nullptr);
    if (!hostedEnv.empty()) SecureZeroMemory(hostedEnv.data(), hostedEnv.size() * sizeof(wchar_t));
    logEvent(dryFinished ? L"dry run finished: exit code " + std::to_wstring(code) : std::wstring(L"dry run did not finish in four minutes"));
    if (!dryFinished) {
        return L"Checking the files for this start did not finish in four minutes.\n\n" +
               widen(d1l::windowProblemLines(d1l::lastLines(out, 8), app.hosted, d1_hosted::secretsForRedaction()));
    }
    std::string problems;
    size_t pos = 0;
    while (pos < out.size()) {
        size_t end = out.find('\n', pos);
        if (end == std::string::npos) end = out.size();
        const std::string line = d1l::lastLines(out.substr(pos, end - pos), 1);
        pos = end + 1;
        if (line.find("MISSING") != std::string::npos || line.find("NOT READY") != std::string::npos ||
            line.rfind("  - ", 0) == 0) {
            problems += line + "\n";
        }
    }
    if (code != 0 && problems.empty()) problems = d1l::lastLines(out, 10);
    if (!problems.empty()) {
        // The setup's own checks have passed by now (localChecks), so the Setup screen would show nothing to fix: say what is missing
        // here, and keep it for a bug report (the events log is in every report).
        std::string flat = shown(d1l::lastLines(problems, 14));
        for (char& c : flat) if (c == '\r' || c == '\n') c = ' ';
        logEvent(L"the start was stopped, its own check found: " + widen(flat));
        return L"Something this start needs is missing.\n\n" +
               widen(d1l::windowProblemLines(d1l::lastLines(problems, 14), app.hosted, d1_hosted::secretsForRedaction())) +
               (d1l_wizard::testerMode() ? L"\n\nPress Save bug report on the home screen and send it to us."
                                         : L"\n\nThe lab network is set up once with tools\\ps4_setup\\d1-lab-net.cmd (see docs\\full-game-test.md).");
    }
    return {};
}

// Before this Play starts any pwsh, which dies without a word on a full drive: old session folders out, then the drive check
// (d1l/preflight.h). Empty = go on; else the refusal for the player. A second press of Play starts anyway for what was refused.
std::wstring driveGate(const std::wstring& root) {
    const std::filesystem::path data = d1l_wizard::dataFolder(), sessions = d1l_wizard::sessionStaging(), emulator = d1l_wizard::emulatorFolder(root);
    const std::filesystem::path local = d1lw::envVar(L"LOCALAPPDATA");
    const d1l::DriveReader read = [](const std::filesystem::path& folder, const char* use) { return d1_diag::readDrive(folder.wstring(), use); };
    const std::vector<std::filesystem::path> staging = d1l_wizard::cleanableStaging();
    if (!staging.empty()) {
        const bool low = d1l::sessionDriveLow(d1l::startDrives(data, sessions, emulator, local, read));
        PostMessageW(app.window, kMsgCleaning, 1, 0);
        const d1l::CleanUp c = d1l::removeOldRuns(staging, low, std::filesystem::file_time_type::clock::now());
        PostMessageW(app.window, kMsgCleaning, 0, 0);
        logEvent(L"old session folders: removed " + std::to_wstring(c.removed) + L", " + std::to_wstring(c.bytes / (1024 * 1024)) + L" MB");
    } else {
        logEvent(L"old session folders: left alone (a lab or developer workspace, or paths.json could not be read)");
    }
    const d1l::Preflight p = d1l::drivePreflight(d1l::startDrives(data, sessions, emulator, local, read), app.driveAccepted);
    logEvent(widen(p.log));
    if (p.verdict == d1l::Verdict::Ok) app.driveAccepted.clear();  // it passed: a later refusal asks again
    app.driveRefused = p.refusedBy;  // accepted only once the player has been shown it (checked())
    return p.verdict == d1l::Verdict::Refuse ? widen(p.message) : std::wstring();
}

// Everything that can be checked before anything is started. Empty = ready. Runs on a worker thread. The local checks come first; on
// the hosted servers the run then pauses (empty result, localChecked set) until the address is known, and the dry run follows.
std::wstring preflight(d1l::Session s, std::wstring root, std::wstring pwsh) {
    if (!app.localChecked) {
        const std::wstring full = driveGate(root);  // before localChecks, which starts pwsh
        app.driveFull = !full.empty();
        if (app.driveFull) return full;
        const std::wstring problem = localChecks(root, pwsh);
        if (!problem.empty()) return problem;
        app.localChecked = true;
        if (app.hosted && app.relayUrl.empty()) return {};
    }
    return dryRunChecks(s, root, pwsh);
}

// A notice for the progress screen is added after the ones already there (the OneDrive warning must not be lost to a later notice).
void addNotice(const std::wstring& text) { app.notice += (app.notice.empty() ? L"" : L"  ") + text; }

// What a session changes in the emulator's folder, all of it undone when the session ends (FileGuard): the render
// size in user\config.json and the player's key bindings in user\input_config. Backups left by a session that
// was killed are put back first (a partial or mismatching one is not: that file is left alone and the change is
// skipped for it). Returns false (with the reason) when the start must stop.
bool applySessionFiles(std::wstring& problem) {
    app.notice = app.gameWarning;  // the OneDrive warning, if any, later notices are added after it (addNotice)
    if (app.emulatorDir.empty()) return true;
    // A crash summary left by an earlier run is set aside (d1_crash.previous.txt) so this session's report cannot carry it; the emulator
    // writes a new d1_crash.txt itself if this run crashes.
    if (d1l::rotateEmulatorCrash(std::filesystem::path(app.emulatorDir))) logEvent(L"set aside the earlier run's d1_crash.txt as d1_crash.previous.txt");
    const std::filesystem::path user = std::filesystem::path(app.emulatorDir) / L"user";
    const std::wstring appdata = d1lw::envVar(L"APPDATA");
    const std::filesystem::path owned = std::filesystem::path(d1l::userFolder(appdata)) / L"input";

    std::vector<std::string> warnings;
    const d1l::LauncherSettings v = d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile()), &warnings));
    for (const std::string& w : warnings) logEvent(L"settings: " + widen(w));
    if (!warnings.empty()) addNotice(L"some settings were ignored (see destiny-launcher-events.log)");

    // The panel's kept settings (field of view, sensitivities, invert Y, stats), merged with the size in the same write.
    std::string panelExtras = d1lw::readFile(panelFile().wstring());

    struct Target {
        std::filesystem::path file;
        std::string newBytes;  // the bytes this session wants there ("" = leave it alone)
        bool wantsSize;
    };
    std::vector<Target> targets;
    targets.push_back({user / L"config.json", {}, true});
    for (const wchar_t* name : {L"d1-pc.ini", L"d1-kbm-prompts.ini"}) {
        std::string bytes;
        if (v.pcLayout && d1l::readFileBytes(owned / name, bytes) && !bytes.empty()) targets.push_back({user / L"input_config" / name, bytes, false});
        else targets.push_back({user / L"input_config" / name, {}, false});
    }
    for (Target& t : targets) {
        auto guard = std::make_unique<d1l::FileGuard>(t.file);
        std::string error;
        bool recovered = false;
        if (!guard->recoverStale(error, recovered)) {
            // Left alone and logged; this session does not change that file on top of an unverified backup.
            logEvent(widen(error));
            addNotice(widen(error));
            continue;
        }
        if (recovered) {
            const std::wstring what = L"restored " + t.file.filename().wstring() + L" left by an earlier session that did not end cleanly";
            logEvent(what);
            addNotice(what);
        }
        if (t.wantsSize) {
            // The chosen size, 1920 x 1080 included: a size the F10 panel saved earlier must not win. config.json is left
            // alone when it already has that size (or no D1Video at the default size), else saved, edited and put back.
            if (!guard->applyVideo(v.width, v.height, panelExtras, error, v.language) && !error.empty()) {
                if (v.width == 1920 && v.height == 1080 && !guard->active()) {
                    // At the default size a config.json the launcher cannot read or parse (empty, cut short, edited by hand) is
                    // left as it is and the game starts, as it did before the size was applied at 1920 x 1080 too.
                    const std::wstring what = L"left config.json as it is (the render size could not be applied: " + widen(error) + L")";
                    logEvent(what);
                    addNotice(what);
                    continue;
                }
                problem = L"The render size could not be applied for this session: " + widen(error) + L".";
                app.guards.push_back(std::move(guard));
                return false;
            }
        } else if (!t.newBytes.empty()) {
            if (!guard->apply(t.newBytes, error) && !error.empty()) {
                problem = L"Your key bindings could not be applied for this session: " + widen(error) + L".";
                app.guards.push_back(std::move(guard));
                return false;
            }
        }
        if (guard->active()) app.guards.push_back(std::move(guard));
    }
    // What the launcher left in config.json: the end of the session compares the panel's saves with it.
    app.configAtStart.clear();
    app.configSnapped = true;
    d1l::readFileBytes(user / L"config.json", app.configAtStart);
    return true;
}

// At each start, before the script runs: the knobs the project's server serves (d1l/remote_knobs.h) are put after launcher.env's own lines in
// %APPDATA%\ProjectTiger\launcher.session.env, which the session script then reads as its settings. launcher.env itself is never written.
// A failure of any kind leaves the start as it was.
void prepareClientKnobs() {
    app.remoteSettings.clear();
    const std::wstring file = settingsFile();
    if (file.empty()) return;
    const std::wstring root = d1l_wizard::testerMode() ? d1lw::ownExeDir() : std::wstring();
    const std::string own = readFile(file);
    const auto applied = d1_update::clientKnobsForStart(root, own, readFile(app.root + kAllowRel), logEvent);
    // "Match my monitor": the primary monitor's current refresh rate, so the session script reads a number.
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    const int hz = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) ? static_cast<int>(dm.dmDisplayFrequency) : 0;
    const std::string text = d1l::resolveMonitorFps(d1l::settingsWithRemote(own, applied), hz);
    if (applied.empty() && text == own) return;
    const std::wstring out = file.substr(0, file.size() - std::wstring(L"launcher.env").size()) + L"launcher.session.env";
    CreateDirectoryW(out.substr(0, out.find_last_of(L'\\')).c_str(), nullptr);  // the folder may not exist before the first Settings save
    if (!d1lw::writeFile(out, text)) {
        logEvent(L"client knobs: the session settings file could not be written; starting without them");
        return;
    }
    app.remoteSettings = out;
}

// Never runs the script outside the job: any failure to make the job or to put the (suspended) script in it
// terminates the script and stops the start.
void launch() {
    // Before anything is changed: the emulator needs Windows to commit its memory at once (d1l/preflight.h). Refused only when it is
    // known not to fit; when the page-file growth cannot be read it is a log line (and the system facts of a report) and the start goes on.
    {
        std::string config;
        if (!app.emulatorDir.empty()) d1l::readFileBytes(std::filesystem::path(app.emulatorDir) / L"user" / L"config.json", config);
        const d1_diag::CommitReading c = d1_diag::readCommit();
        if (!c.ok) {
            logEvent(L"memory check skipped: " + widen(c.error));
        } else {
            const std::string drive = c.growth.drive ? std::string(1, c.growth.drive) + ":" : std::string();
            const d1l::Preflight p = d1l::commitPreflight(d1l::commitNeededMb(d1l::extraMemoryMb(config)), c.availBytes, c.growth.bytes, c.growth.known, drive, d1_diag::probeCommit);
            logEvent(widen(p.log));
            // Refused once per launcher session at most: the Windows reads are untested on a real low-memory PC, so a second press of
            // Play starts anyway rather than a wrong reading locking the player out.
            static bool refusedOnce = false;
            if (p.verdict == d1l::Verdict::Refuse && refusedOnce) {
                logEvent(L"memory check: refused before; Play pressed again, starting anyway");
            } else if (p.verdict == d1l::Verdict::Refuse) {
                refusedOnce = true;
                app.phase = Phase::Choose;
                showChoice(true);
                setStatus(L"Choose where to start");
                setOutcome(L"the start was stopped before the script ran (not enough memory for the emulator)");
                fail(widen(p.message + " (To try anyway, press Play again.)"), false, "commit-low", "Not enough free memory to start");
                return;
            }
        }
    }
    std::wstring problem;
    if (!applySessionFiles(problem)) {
        restoreFiles();
        app.phase = Phase::Choose;
        showChoice(true);
        setStatus(L"Choose where to start");
        logEvent(L"the start was stopped before the script ran: " + problem);
        setOutcome(L"the start was stopped before the script ran (the emulator's settings files)");
        maybeAutoReport("crash", "launch failed", false);
        fail(problem, false, "session-files");
        return;
    }
    const auto giveUp = [&](const std::wstring& why) {
        logEvent(L"the start script could not be run: " + why);
        setOutcome(L"the start script could not be run");
        stopEverything();
        maybeAutoReport("crash", "launch failed", false);
        app.phase = Phase::Choose;
        showChoice(true);
        setStatus(L"Choose where to start");
        fail(why, false, "launch-error");
    };
    prepareClientKnobs();  // a few seconds at most; never stops the start
    // Our servers: a free local port for the item manager (the relay client listens on it once the server offers items; the game is told the same
    // address). No port found: no item manager this session, nothing else changes.
    app.itemsPort = app.hosted ? d1items::hostedBegin() : (d1items::hostedEnd(), 0);
    // This PC: the item manager comes with the game, unless Settings say no.
    if (!app.hosted) {
        const d1l::ItemsButton items = d1items::button(false);
        if (d1l::startItemsWithGame(d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile()))).startItems, items)) {
            logEvent(d1items::autoStart() ? L"item manager: started with the game" : L"item manager: could not start (the bundled Python did not run)");
        } else {
            logEvent(items.enabled ? L"item manager: not started (switched off in Settings)" : L"item manager: not started: " + widen(items.tip));
        }
    }
    const d1l::Command cmd = commandFor(app.session, false);
    std::wstring wide = widen(cmd.line());

    app.job = CreateJobObjectW(nullptr, nullptr);
    if (!app.job) return giveUp(L"The job object that stops everything with the game could not be created (Windows error " + std::to_wstring(GetLastError()) + L").");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;  // nothing outlives this program
    if (!SetInformationJobObject(app.job, JobObjectExtendedLimitInformation, &limits, sizeof limits)) {
        return giveUp(L"The job object could not be set to stop everything on close (Windows error " + std::to_wstring(GetLastError()) + L").");
    }

    // Keep the last start log that named a run folder (one generation) before this start truncates it: a report made after a
    // restart, or after a start that failed early, still finds the run before it. A copy, so the log stays if the copy fails.
    {
        FILETIME ft{};
        GetSystemTimeAsFileTime(&ft);
        app.startedFileTime = (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
        app.adopted.clear();
    }
    if (d1l::keepAsPreviousLog(readFile(app.logPath))) CopyFileW(app.logPath.c_str(), d1_report::previousLogPath(app.logPath).c_str(), FALSE);

    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE log = CreateFileW(app.logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &inherit,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = log;
    si.hStdError = log;
    PROCESS_INFORMATION pi{};
    // This child's environment block carries the notice file, the server mode and the mark file for the emulator (sessionEnvironment) and, hosted,
    // the address (D1_LAUNCHER_RELAY_URL); this process' own environment is not changed.
    noticeFileLast.reset();
    localView(true);   // read launcher.env again now: the notice file of this session must follow what it says at this start
    syncNoticeFile();  // the file is there before the emulator starts (or a stale one is removed)
    std::wstring childEnv = sessionEnvironment(app.hosted, app.relayUrl, app.account.name);
    d1_ingame::begin(inGameReportPaths());  // stale request/result files deleted; the worker watches for the F10 panel's "Report a problem"
    const BOOL ok = CreateProcessW(nullptr, wide.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT,
                                   childEnv.data(), app.root.c_str(), &si, &pi);
    const DWORD error = GetLastError();
    if (!childEnv.empty()) SecureZeroMemory(childEnv.data(), childEnv.size() * sizeof(wchar_t));
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) return giveUp(L"The start script could not be run (Windows error " + std::to_wstring(error) + L").");
    if (!AssignProcessToJobObject(app.job, pi.hProcess)) {
        const DWORD e = GetLastError();
        TerminateProcess(pi.hProcess, 1);  // it never ran: it was created suspended
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return giveUp(L"The start script could not be put in the job object, so it was not started (Windows error " + std::to_wstring(e) + L").");
    }
    app.scriptId = pi.dwProcessId;
    app.watch.clear();  // a new start: the timeline watches this one's processes
    app.emulatorId = 0;
    app.emulatorClosedAt = 0;
    app.scriptEndLogged = false;
    app.runFolderLogged.clear();
    {
        d1l::SessionFacts& facts = d1_report::sessionFacts();
        facts.mode = app.localPlay ? "local servers" : app.hosted ? "our servers" : "This PC";
        facts.lastOutcome = "the start is under way";
        d1_upload::setTesterId(app.hosted ? app.testerId : std::string());  // This PC: no tester id in a report
    }
    // What an in-game report is built from (the worker may not read UI data); until it is given the worker leaves a request alone. Not per tick: it reads files.
    d1_ingame::publish(d1l_wizard::currentReportInputs(app.root), d1_report::sessionFacts());
    logEvent(L"start script started: pid=" + std::to_wstring(pi.dwProcessId) + L", session " + widen(d1l::sessionWithActivity(app.session, app.activity)) +
             (app.hosted ? L", our servers" : L", This PC") + L", try " + std::to_wstring(app.retriesFull + app.retriesKey + 1));
    app.tracker = std::make_unique<d1l::SessionTracker>(GetCurrentProcessId(), app.startedFileTime,
                                                       [](const std::wstring& name, DWORD id, DWORD error) {
                                                           logEvent(L"a process of this session could not be opened to be tracked: " + name + L" (" +
                                                                    std::to_wstring(id) + L"), Windows error " + std::to_wstring(error));
                                                       });
    app.tracker->seed(app.scriptId);  // before it runs: its children are found by this handle
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    app.process = pi.hProcess;
    app.phase = Phase::Starting;
    app.startedAt = GetTickCount64();
    app.gameSeen = false;
    setStatus(app.hosted ? L"Connecting to our servers\x2026" : L"Starting the local servers\x2026",
              app.notice.empty() ? std::wstring(describe(app.session)) : app.notice);
    SetTimer(app.window, kTimer, 500, nullptr);
}

void beginChecks(d1l::Session s);

// Where the next Play goes: launcher.env D1_SERVERS, the one place both choices are kept. False, with a message, when it could not be saved.
bool useServers(d1l::Servers where) {
    std::string error;
    const bool ok = d1_hosted::saveServers(where, error);
    if (!ok) d1ui::modalShow("Destiny could not save your choice", error, {{"OK", 1, true}});
    d1l_wizard::reloadServers();
    app.homeRead = 0;
    invalidate();
    return ok;
}

void start(d1l::Session s, int activity = 0) {
    if (app.phase != Phase::Choose) return;
    if (activity > 0 && !useServers(d1l::Servers::Local)) return;  // a picked mission plays on This PC
    if (app.checking.load()) {  // a cancelled check is still running (a big clean-up can take a while): say so
        d1ui::modalShow("One moment", "Destiny is still finishing the last check (removing old session folders can take a while). Press Play again shortly.",
                        {{"OK", 1, true}});
        invalidate();
        return;
    }
    if (termsUndecided()) {  // no answer to the tester terms yet (also for a --orbit / --mission1 / --tower start): ask first, then this Play goes ahead
        app.playAfterTerms = {true, s, activity};
        app.termsGate = true;
        app.termsView = {};
        logEvent(L"Play pressed: the tester terms are shown first");
        invalidate();
        return;
    }
    if (d1_hosted::underWine() && d1l_wizard::testerMode() && d1_hosted::servers(true) == d1l::Servers::Local) {
        logEvent(L"Play pressed: not started, This PC servers need Windows (Wine)");  // the saved choice cannot run here: say so instead of starting
        d1ui::modalShow("This PC needs Windows", d1l::kThisPcNeedsWindows, {{"OK", 1, true}});
        invalidate();
        return;
    }
    app.hosted = d1l_wizard::testerMode() && d1_hosted::servers(true) == d1l::Servers::Hosted;
    app.localPlay = false;
    if (app.hosted) {  // Our servers are multiplayer only: every start there is the shared set (Orbit becomes -Session together), never a solo mission or Tower
        if (s != d1l::Session::Orbit) logEvent(L"Play pressed: Our servers start the shared set (a solo session was asked for)");
        s = d1l::Session::Orbit;
    }
    if (const std::string problem = d1l::activityProblem(app.activities, s, activity); !problem.empty()) {
        logEvent(L"Play pressed: not started, activity " + std::to_wstring(activity) + L": " + widen(problem));
        d1ui::modalShow("This activity cannot start", problem + ".", {{"OK", 1, true}});
        app.hosted = false;
        invalidate();
        return;
    }
    app.activity = activity;
    if (activity > 0) app.activityPick = activity;
    auto& facts = d1_report::sessionFacts();
    facts = {};
    FILETIME playTime{};
    GetSystemTimeAsFileTime(&playTime);
    facts.startedFileTime = (static_cast<ULONGLONG>(playTime.dwHighDateTime) << 32) | playTime.dwLowDateTime;
    facts.startedUtc = d1_events::nowUtcIso();
    facts.mode = app.hosted ? "our servers" : "This PC";
    facts.session = d1l::sessionWithActivity(s, app.activity);
    facts.lastOutcome = "the start was requested";
    app.startOverAsked.clear();
    app.account = {};      // nor the account: this Play asks for it again (a failed answer leaves it empty: D1Guardian)
    app.accountStage = false;
    app.testerId.clear();  // a new Play: the id of an earlier one does not carry over
    app.autoReportSent = false;
    d1_upload::setTesterId(std::string());  // nor into a report about this Play when it fails before launch (This PC, or a refused hosted start)
    logEvent(std::wstring(L"Play pressed: session ") + widen(d1l::sessionWithActivity(s, app.activity)) + (app.hosted ? L", our servers" : L", This PC"));
    d1l::LocalRelay local;  // D1_LOCAL_RELAY_URL: Play goes to the tester's own relay, no request to the website for an address
    if (app.hosted) {
        local = d1_hosted::localRelay();
        if (local.state == d1l::LocalRelay::State::Rejected) {  // never a silent fall back to the hosted relay
            app.hosted = false;
            logEvent(L"Play pressed: not started, D1_LOCAL_RELAY_URL is not a local address: " + widen(local.reason));
            d1ui::modalShow("Your local servers address is not valid", d1l::localRelayRejectedText(local.reason), {{"OK", 1, true}});
            invalidate();
            return;
        }
    }
    if (app.hosted) {
        app.retriesFull = app.retriesKey = 0;
        app.retryKind = d1l::RetryKind::None;
        app.relayUrl.clear();
        if (local.state == d1l::LocalRelay::State::Active) {
            app.localPlay = true;
            d1_report::sessionFacts().mode = "local servers";
            app.relayUrl = local.url;  // used exactly as the website's address is (checked() asks for none when it is set)
            logEvent(L"Play pressed: your own local servers (" + widen(local.hostPort) + L"); the website is not asked for an address");
        }
    }
    // The checks that need no address run first (a broken game folder must not spend a request); the address follows (checked()).
    app.localChecked = false;
    beginChecks(s);
}

// Asks for the relay address, off the UI thread. A Cancel makes this request's answer count for nothing (the generation moves on).
void requestAddress() {
    app.relayStage = true;
    app.phase = Phase::Checking;
    logEvent(L"address request started (our servers)");
    showChoice(false);
    setStatus(L"Connecting to our servers\x2026", describe(app.session));
    const unsigned gen = ++app.relayGen;
    HWND window = app.window;
    std::thread([gen, window] {
        std::string key;
        d1l::RelayAnswer answer = d1_hosted::ownKey(key);
        if (answer.result == d1l::RelayResult::Ok) answer = d1_hosted::fetchRelay(key);
        d1_hosted::wipe(key);
        {
            // One answer slot: an answer is stored only while its request is still the current one (same lock as the read).
            std::lock_guard<std::mutex> g(app.relayLock);
            if (gen != app.relayGen.load()) return;
            app.relayAnswer = std::move(answer);
            app.relayAnswerGen = gen;
        }
        PostMessageW(window, kMsgRelay, gen, 0);
    }).detach();
}

// --- the account (Guardian name) -----------------------------------------------------------------------------------------------

void showRelayDialog(const d1l::RelayDialog& d);
void clearRelay();

// The account of this Play is known: kept in memory and in account.json (display only), and the name is added to what a report hides.
void setAccount(const d1l::Account& a) {
    app.account = a;
    d1_hosted::saveAccountCache(a);
    d1_hosted::rememberAccountName(a.name);
    logEvent(widen(d1l::accountLogLine(a)));  // the account id only
}

// One request about the account on a worker thread: GET (`put` false), or the PUT of the dialog's choice.
void accountRequest(bool put, std::string name, std::string start) {
    std::string key = d1_hosted::loadKey();
    if (put && key.empty()) {  // it was removed meanwhile
        d1l_account::setError(d1l::kUnknownGuardianText);
        return;
    }
    const unsigned gen = ++app.accountGen;
    app.accountKeyChanges = d1_hosted::keyChanges();
    HWND window = app.window;
    std::thread([gen, window, put, name = std::move(name), start = std::move(start), key = std::move(key)]() mutable {
        const d1l::RelayAnswer own = d1_hosted::ownKey(key);  // the first Play of this PC: it gets its key here
        d1l::AccountAnswer answer;
        if (own.result == d1l::RelayResult::Ok) answer = put ? d1_hosted::putAccount(key, name, start) : d1_hosted::fetchAccount(key);
        d1_hosted::wipe(key);
        {
            std::lock_guard<std::mutex> g(app.relayLock);
            if (gen != app.accountGen.load()) return;
            app.accountAnswer = std::move(answer);
            app.identityAnswer = own;
            app.accountAnswerGen = gen;
        }
        PostMessageW(window, kMsgAccount, gen, put ? 1 : 0);
    }).detach();
}

void requestAddress();
#ifdef D1L_WEBVIEW_UI
void postServersPage(const std::string& notice, const std::string& error);
#endif

std::mutex resetLock;
d1l::ResetResult resetReply;  // the newest answer of the worker thread (resetLock)

// The answer to a "start over" on a hosted server, on whichever screen is up.
void showReset(const d1l::ResetResult& r) {
#ifdef D1L_WEBVIEW_UI
    if (app.webUi) {
        postServersPage(r.done ? r.text : std::string(), r.done ? std::string() : r.text);
        return;
    }
#endif
    d1ui::modalShow("Start over", r.text, {{"OK", 1, true}});
    invalidate();
}

// Ask Our servers to start the Guardian over, on a worker thread; the answer comes back as kMsgReset.
void resetRequest() {
    std::string key = d1_hosted::loadKey();
    if (app.phase != Phase::Choose || key.empty()) {
        d1_hosted::wipe(key);
        showReset({false, app.phase != Phase::Choose ? "Close the game first." : d1l::kUnknownGuardianText});
        return;
    }
    const HWND window = app.window;
    try {
        std::thread([window, key = std::move(key)]() mutable {
            d1l::ResetResult r = d1_hosted::resetGuardian(key);
            d1_hosted::wipe(key);
            {
                std::lock_guard<std::mutex> g(resetLock);
                resetReply = std::move(r);
            }
            PostMessageW(window, kMsgReset, 0, 0);
        }).detach();
    } catch (...) {
    }
}

// Before the address: who is this? On Our servers the Play first asks for the account; a failed answer never blocks the Play.
void requestAccount() {
    app.pageRename = false;
    app.accountStage = true;
    app.phase = Phase::Checking;
    logEvent(L"account request started (our servers)");
    showChoice(false);
    setStatus(L"Getting ready\x2026", describe(app.session));
    accountRequest(false, {}, {});
}

void accountDone(unsigned gen, bool put) {
    d1l::AccountAnswer answer;
    d1l::RelayAnswer own;
    {
        std::lock_guard<std::mutex> g(app.relayLock);
        if (app.accountAnswerGen != gen) return;
        answer = std::move(app.accountAnswer);
        app.accountAnswer = {};
        own = std::exchange(app.identityAnswer, {});
    }
    if (gen != app.accountGen.load()) return;  // cancelled or replaced meanwhile
    if (put && app.pageRename && app.accountKeyChanges != d1_hosted::keyChanges()) {  // another Guardian signed in meanwhile: not about its account
        app.pageRename = false;
        logEvent(L"account change outcome: dropped, another Guardian signed in meanwhile");
        return;
    }
    {
        // The outcome as a word and the HTTP status class only: never the name.
        using R = d1l::AccountResult;
        const wchar_t* word = answer.result == R::Ok            ? L"ok"
                              : answer.result == R::NoAccount   ? L"no account yet"
                              : answer.result == R::KeyRefused  ? L"refused by the servers"
                              : answer.result == R::Rejected    ? L"the choice was refused"
                              : answer.result == R::TooMany     ? L"too many requests"
                              : answer.result == R::Paused      ? L"servers paused"
                              : answer.result == R::Unreachable ? L"servers not reachable"
                                                                : L"an answer that is not known";
        logEvent(std::wstring(put ? L"account change outcome: " : L"account request outcome: ") + word + L", HTTP " +
                 (answer.status > 0 ? std::to_wstring(answer.status / 100) + L"xx" : std::wstring(L"no answer")));
    }
    d1l::RelayAnswer refused;  // the "Who is playing?" dialog
    refused.result = d1l::RelayResult::KeyRefused;
    refused.status = 401;
#ifdef D1L_WEBVIEW_UI
    if (put && app.pageRename) {  // the Servers page asked
        app.pageRename = false;
        switch (answer.result) {
        case d1l::AccountResult::Ok:
            setAccount(answer.account);
            postServersPage("Name changed.", "");
            return;
        case d1l::AccountResult::Rejected: postServersPage("", answer.message); return;
        case d1l::AccountResult::KeyRefused: postServersPage("", d1l::kUnknownGuardianText); return;
        default: postServersPage("", d1l::accountFailedText(answer)); return;
        }
    }
#endif
    if (put) {
        if (!d1l_account::isOpen()) return;
        switch (answer.result) {
        case d1l::AccountResult::Ok:
            setAccount(answer.account);
            d1l_account::close();
            if (app.accountForPlay) {
                app.accountForPlay = false;
                app.accountStage = false;
                requestAddress();
            } else {
                d1l_settings::refreshAccount();
            }
            return;
        case d1l::AccountResult::Rejected: d1l_account::setError(answer.message); return;  // the server's words; the dialog stays
        case d1l::AccountResult::KeyRefused: {
            d1l_account::close();
            if (!app.accountForPlay) {
                d1ui::modalShow("Who is playing?", d1l::kUnknownGuardianText, {{"OK", 1, true}});
                return;
            }
            app.accountForPlay = false;
            app.accountStage = false;
            app.phase = Phase::Choose;
            showChoice(true);
            setStatus(kChoosePrompt);
            clearRelay();
            showRelayDialog(d1l::relayDialog(refused));
            return;
        }
        default: d1l_account::setError(d1l::accountFailedText(answer)); return;
        }
    }
    // The GET before a hosted Play.
    if (!app.accountStage || app.phase != Phase::Checking) return;
    if (own.result != d1l::RelayResult::Ok) {
        logEvent(L"this PC got no place on our servers: HTTP " + std::to_wstring(own.status));
        app.accountStage = false;
        app.phase = Phase::Choose;
        showChoice(true);
        setStatus(kChoosePrompt);
        clearRelay();
        showRelayDialog(d1l::relayDialog(own));
        return;
    }
    switch (answer.result) {
    case d1l::AccountResult::Ok:
        setAccount(answer.account);
        app.accountStage = false;
        requestAddress();
        return;
    case d1l::AccountResult::NoAccount:  // "Create your Guardian": the Play goes on when it is done
        app.accountForPlay = true;
        d1l_account::open(d1l_account::Mode::Create);
        logEvent(L"dialog shown: Create your Guardian");
        return;
    case d1l::AccountResult::KeyRefused: {
        app.accountStage = false;
        app.phase = Phase::Choose;
        showChoice(true);
        setStatus(kChoosePrompt);
        clearRelay();
        showRelayDialog(d1l::relayDialog(refused));
        return;
    }
    default:  // too many requests, paused, no connection, an answer not understood
        if (d1l_settings::savedGuardianName().empty()) {
            // The first run needs the account name from the servers: no name known, no game. The message says why and Retry asks again.
            logEvent(L"account not known on a first run: the Play stops here, Retry offered");
            app.accountStage = false;
            app.phase = Phase::Choose;
            showChoice(true);
            setStatus(kChoosePrompt);
            clearRelay();
            app.accountRetryOffered = true;
            d1ui::modalShow("Can't check your Guardian name",
                            d1l::accountFailedText(answer) + "\n\nYour first Play needs the name our servers have for you, so the game does not start without it.",
                            {{"Cancel", 1, false}, {"Retry", 4, true}}, d1ui::ModalKind::Problem);
            return;
        }
        logEvent(L"account not known: the Play goes on without a name");
        app.account = {};
        app.accountStage = false;
        requestAddress();
        return;
    }
}

// Everything that can be checked before anything is started, on a worker thread (the local servers' path, and the hosted one once the
// address is known).
void beginChecks(d1l::Session s) {
    if (app.checking.exchange(true)) return;
    app.session = s;
    saveLastSession(s);
    app.phase = Phase::Checking;
    showChoice(false);
    setStatus(L"Checking your files\x2026", describe(s));
    HWND window = app.window;
    std::thread([s, window, root = app.root, pwsh = app.pwsh] {
        app.checkResult = preflight(s, root, pwsh);
        PostMessageW(window, kMsgChecked, 0, 0);
    }).detach();
}

void clearRelay() {
    if (!app.relayUrl.empty()) SecureZeroMemory(app.relayUrl.data(), app.relayUrl.size());
    app.relayUrl.clear();
    d1_hosted::rememberRelayUrl({});
    app.hosted = false;
    app.relayStage = false;
}

// The run is over: the launcher comes forward on the Home screen, so the player can play again or report a problem.
void backHome() {
    d1ui::gfxShowWindow(app.window);
    app.gameSeen = false;
    app.phase = Phase::Choose;
    showChoice(true);
    setStatus(kChoosePrompt);
}

// Back to the home screen, whatever was going on (a request, a countdown); an answer still on its way counts for nothing.
// A story mission, strike or raid picked in Missions & strikes (activity 0 is the first story's own route, which ends in the Tower).
bool missionRoute() { return app.session == d1l::Session::Mission1 && app.activity != 0; }

void cancelToHome() {
    logEvent(L"cancelled: back to the home screen");
    ++app.relayGen;
    ++app.accountGen;  // an account answer on its way counts for nothing
    app.accountStage = false;
    app.accountForPlay = false;
    if (d1l_account::isOpen()) d1l_account::close();
    KillTimer(app.window, kTimer);
    stopEverything();
    app.phase = Phase::Choose;
    clearRelay();
    showChoice(true);
    setStatus(kChoosePrompt);
}

// The dialog for an answer that is a refusal. When the servers do not know this PC's Guardian the player chooses: sign in, or start new.
void showRelayDialog(const d1l::RelayDialog& d) {
    logEvent(L"dialog shown: " + widen(d.title));  // the title is fixed text; the body is not logged
    app.crashOffered = false;
    app.whoDialog = d.whoAreYou;
    std::vector<d1ui::ModalButton> buttons;
    if (d.whoAreYou) buttons = {{"Close", 1, false}, {"Start new", 7, false}, {"Sign in", 6, true}};
    else buttons = {{"OK", 1, true}};
    d1ui::modalShow(d.title, d.text, buttons, d1ui::ModalKind::Problem, false);
    invalidate();
}

// A message about the Project Tiger account.
void loginMessage(const std::string& text, std::vector<d1ui::ModalButton> buttons = {{"OK", 1, true}}) {
    app.loginDialog = true;
    d1ui::modalShow(d1l::kLoginTitle, text, std::move(buttons));
    invalidate();
}

void showRecoveryCode() {
    loginMessage(std::string(d1l::kLoginCode) + "\n\n" + app.recoveryCode + "\n\n" + d1l::kLoginLost, {{"Copy the code", 8, false}, {"I wrote it down", 1, true}});
}

// One request about the account on a worker thread; kMsgSignIn brings the answer to loginDone.
void loginRequest(d1l::LoginOp op, std::string name = {}, std::string password = {}) {
    const unsigned gen = ++app.loginGen;
    std::thread([gen, op, window = app.window, name = std::move(name), password = std::move(password)]() mutable {
        d1l::LoginAnswer answer = d1_hosted::login(op, name, password);
        d1_hosted::wipe(password);
        {
            std::lock_guard<std::mutex> g(app.relayLock);
            app.loginAnswer = std::move(answer);
        }
        PostMessageW(window, kMsgSignIn, gen, static_cast<LPARAM>(op));
    }).detach();
}

void loginDone(unsigned gen, d1l::LoginOp op) {
    d1l::LoginAnswer a;
    {
        std::lock_guard<std::mutex> g(app.relayLock);
        a = std::exchange(app.loginAnswer, {});
    }
    using Op = d1l::LoginOp;
    const bool ok = a.error.empty(), signedIn = op == Op::SignIn || op == Op::Create;
    if (ok && op != Op::Look) {  // also when the window was closed meanwhile: the key file has changed
        d1l_settings::refreshAccount();
        logEvent(op == Op::SignOut ? L"Project Tiger account: signed out" : op == Op::Create ? L"Project Tiger account: created" : L"Project Tiger account: signed in");
#ifdef D1L_WEBVIEW_UI
        if (app.webUi) postServersPage(signedIn ? "You are signed in." : "You are signed out.", "");
#endif
    }
    if (gen != app.loginGen.load() && op != Op::Create) return;  // a new account's code is shown whatever happened meanwhile
    if (signedIn) {
        if (!ok) {
            if (d1l_account::isOpen()) d1l_account::setError(a.error);
            invalidate();
            return;
        }
        if (d1l_account::isOpen()) d1l_account::close();
        const bool play = std::exchange(app.signInForPlay, false) && app.phase == Phase::Choose;
        if (op == Op::Create) {
            app.recoveryCode = std::move(a.recovery);
            showRecoveryCode();
        } else if (play) {
            start(app.session, app.activity);
        } else {
            loginMessage(d1l::kLoginDone);
        }
        invalidate();
        return;
    }
    d1ui::modalClose();  // "Asking the website"
    if (!ok) loginMessage(a.error);
    else if (op == Op::SignOut) loginMessage(d1_hosted::haveKey() ? d1l::kLoginOutBack : d1l::kLoginOutNew);
    else if (!a.name.empty()) loginMessage("Signed in as " + a.name + ".\n\n" + d1l::kLoginManage, {{"Sign out", 9, false}, {"Open the website", 10, false}, {"Close", 1, true}});
    else d1l_account::open(d1l_account::Mode::SignIn);
    invalidate();
}

// "Project Tiger account": who is signed in decides what it shows. A Play whose Guardian the servers don't know goes straight to the name and password.
void signInNow(bool forPlay) {
    if (localServersActive()) {  // no account request of any kind while D1_LOCAL_RELAY_URL is in use
        loginMessage("Not available while you play on your own local servers.");
        return;
    }
    app.signInForPlay = forPlay;
    if (forPlay) {
        d1l_account::open(d1l_account::Mode::SignIn);
    } else {
        loginRequest(d1l::LoginOp::Look);
        loginMessage("Asking the website\xE2\x80\xA6", {{"Cancel", 1, false}});
    }
    invalidate();
}

// The address request ended (kMsgRelay).
void relayDone(unsigned gen) {
    d1l::RelayAnswer answer;
    {
        std::lock_guard<std::mutex> g(app.relayLock);
        if (app.relayAnswerGen != gen) return;
        answer = std::move(app.relayAnswer);
        app.relayAnswer = {};
    }
    if (gen != app.relayGen.load() || app.phase != Phase::Checking || !app.relayStage) return;  // cancelled meanwhile
    app.relayStage = false;
    {
        // The outcome as a word and the HTTP status class only: never the address.
        const wchar_t* word = answer.result == d1l::RelayResult::Ok            ? L"ok"
                              : answer.result == d1l::RelayResult::KeyRefused  ? L"refused by the servers"
                              : answer.result == d1l::RelayResult::TooMany     ? L"too many requests"
                              : answer.result == d1l::RelayResult::Paused      ? L"servers paused"
                              : answer.result == d1l::RelayResult::Unreachable ? L"servers not reachable"
                                                                               : L"an answer that is not known";
        logEvent(std::wstring(L"address request outcome: ") + word + L", HTTP " +
                 (answer.status > 0 ? std::to_wstring(answer.status / 100) + L"xx" : std::wstring(L"no answer")));
    }
    if (answer.result == d1l::RelayResult::Ok) {
        app.hosted = true;
        app.relayUrl = std::move(answer.url);
        app.testerId = std::move(answer.tester);
        d1_hosted::rememberRelayUrl(app.relayUrl);  // only so that a report hides it
        beginChecks(app.session);
        return;
    }
    app.phase = Phase::Choose;
    showChoice(true);
    setStatus(kChoosePrompt);
    clearRelay();
    showRelayDialog(d1l::relayDialog(answer));
}

// The script ended with 75 or 76: nothing is left running; wait, then start it again with the same address.
void beginWait(d1l::RetryKind kind) {
    stopEverything();
    int& done = kind == d1l::RetryKind::Full ? app.retriesFull : app.retriesKey;
    const d1l::RetryStep step = d1l::nextRetry(kind, done);
    if (!step.retry) {  // still not known after three minutes
        logEvent(L"gave up waiting: the servers still do not know this PC");
        setOutcome(L"gave up waiting: the servers still do not know this PC");
        KillTimer(app.window, kTimer);
        app.phase = Phase::Choose;
        showChoice(true);
        setStatus(kChoosePrompt);
        clearRelay();
        showRelayDialog(d1l::relayDialog({d1l::RelayResult::KeyRefused, 401}));
        return;
    }
    ++done;
    logEvent(std::wstring(L"waiting before another try: ") + (kind == d1l::RetryKind::Full ? L"the servers are full or being updated" : L"the servers do not know this PC yet") +
             L", try " + std::to_wstring(done) + L", " + std::to_wstring(step.waitSeconds) + L" s");
    setOutcome(kind == d1l::RetryKind::Full ? L"waiting: the servers were full or being updated" : L"waiting: the servers do not know this PC yet");
    app.retryKind = kind;
    app.waitSeconds = step.waitSeconds;
    app.waitStart = GetTickCount64();
    app.phase = Phase::Waiting;
    setStatus(widen(d1l::retryTitle(kind)), widen(d1l::retryText(kind, step.waitSeconds)));
    SetTimer(app.window, kTimer, 500, nullptr);
}

void tickWaiting() {
    const int left = d1l::secondsLeft(app.waitSeconds, static_cast<long long>(GetTickCount64() - app.waitStart));
    if (left <= 0) {
        stopEverything();  // nothing of the failed attempt may be left before the next one
        launch();
        return;
    }
    setStatus(widen(d1l::retryTitle(app.retryKind)), widen(d1l::retryText(app.retryKind, left)));
}

void checked() {
    app.checking = false;
    if (app.phase != Phase::Checking) return;  // cancelled meanwhile
    if (!app.checkResult.empty()) {
        std::string what = shown(narrow(app.checkResult));  // the secrets hidden; paths are hidden again in a report
        for (char& c : what) {
            if (c == '\r' || c == '\n') c = ' ';
        }
        if (what.size() > 400) what.resize(400);
        logEvent(std::wstring(L"setup check before the start failed") + (app.setupNeeded ? L" (the Setup window opens)" : L"") + L": " + widen(what));
        setOutcome(app.driveFull ? L"the start was stopped before the script ran (a drive is almost full)" : L"the checks before the start failed");
        app.phase = Phase::Choose;
        showChoice(true);
        setStatus(L"Choose where to start");
        if (app.driveFull) {
            app.driveAccepted.insert(app.driveRefused);
            fail(app.checkResult, false, "drive-full", "Not enough free space to start");
        } else if (app.setupNeeded) {
            setStatus(L"Setup is not finished", L"The Setup screen shows what to fix");
            d1l_wizard::open(app.window, app.root, app.pwsh, true);
        } else {
            fail(app.checkResult, false, "checks-failed");
        }
        return;
    }
    if (app.hosted && app.relayUrl.empty()) {  // the local checks passed: now the account, then the address, then the dry run
        requestAccount();
        return;
    }
    launch();
}

// The last line the start script wrote, for the start window (the first start builds the servers).
std::wstring lastLogLine() {
    std::string text = readFile(app.logPath);
    if (text.size() > 8192) text.erase(0, text.size() - 8192);
    // Redacted like a bug report; on the hosted servers no script line is shown at all.
    std::wstring line = widen(d1l::windowLogLine(d1l::lastLines(text, 1), app.hosted, d1_hosted::secretsForRedaction()));
    if (line.empty() && app.hosted) line = describe(app.session);
    if (line.size() > 70) line = line.substr(0, 67) + L"...";
    return line;
}

std::string startOverThisPc(std::string& error) {
    if (app.phase != Phase::Choose || d1items::isUp()) {
        error = "Close the game first. If you opened the item manager, close Destiny and open it again.";
        return {};
    }
    for (const ProcessEntry& p : allProcesses()) {  // a session started elsewhere (a terminal, another copy) uses the same folder
        for (const wchar_t* server : {L"d1-responder.exe", L"d1-activity-host.exe", L"shadnet-server.exe"}) {
            if (_wcsicmp(p.name.c_str(), server) == 0) {
                error = "A This PC session is running (the game or its servers). Close it first.";
                return {};
            }
        }
    }
    const std::wstring local = d1lw::envVar(L"LOCALAPPDATA");
    if (local.empty()) {
        error = "Could not find where This PC keeps the Guardian.";
        return {};
    }
    const std::filesystem::path folder = d1l::userFolder(local);
    std::filesystem::path aside;
    switch (d1l::setFolderAside(folder / L"player-store", nowName().substr(5), aside)) {  // "play-<date>-<time>"
    case d1l::SetAside::Nothing: error = "No Guardian has been saved there yet, so there is nothing to set aside."; return {};
    case d1l::SetAside::Failed: error = "The Guardian's folder could not be moved, so nothing was changed. Close every program that uses it and try again."; return {};
    case d1l::SetAside::Done: break;
    }
    const std::string name = narrow(aside.filename().wstring());
    logEvent(L"This PC Guardian set aside: " + aside.filename().wstring());
    return "Done. Your Guardian is kept in %LOCALAPPDATA%\\" + narrow(folder.filename().wstring()) + "\\" + name + ". The next Play there opens character creation.";
}

void tick() {
    if (app.phase == Phase::Waiting) {
        tickWaiting();
        return;
    }
    if (!app.process) return;
    syncNoticeFile();  // the notice file follows the server's notice while a session runs
    const bool scriptEnded = WaitForSingleObject(app.process, 0) == WAIT_OBJECT_0;
    const auto all = allProcesses();
    const auto inJob = jobProcessIds();
    trackSession();
    const auto tracked = [](DWORD id) { return app.tracker && app.tracker->isRunning(id); };  // started by the script, in the job or not
    std::vector<DWORD> emulators;
    for (const ProcessEntry& p : all) {
        if (_wcsicmp(p.name.c_str(), L"shadPS4.exe") != 0) continue;
        if (std::find(inJob.begin(), inJob.end(), p.id) != inJob.end() || tracked(p.id) || adoptOutsideJob(p.id)) emulators.push_back(p.id);
    }
    // The timeline: the emulators of this session, every process's end with its exit code, the script's end, the run folder once named.
    for (const DWORD id : emulators) {
        app.emulatorId = id;
        if (!app.watch.knows(id)) app.watch.note(id, 0, L"shadPS4.exe", nullptr);
    }
    app.watch.poll(false);
    if (scriptEnded && !app.scriptEndLogged) {
        DWORD ended = 0;
        GetExitCodeProcess(app.process, &ended);
        app.scriptEndLogged = true;
        logEvent(L"start script ended: " + widen(d1l::exitCodeText(ended)));
    }
    if (app.runFolderLogged.empty() && !app.gameSeen) {
        app.runFolderLogged = d1l::runFolderFromLog(readFile(app.logPath));
        if (!app.runFolderLogged.empty()) {
            logEvent(L"run folder: " + widen(app.runFolderLogged));
            d1items::hostedRunFolder(widen(app.runFolderLogged));
        }
    }
    HWND game = gameWindow(emulators);
    if (game) app.gameHwnd = game;
    if (game) {
        if (!app.gameSeen) {
            app.gameSeen = true;
            const double sinceEmulator = app.watch.secondsAlive(app.emulatorId);
            logEvent(L"emulator window seen: " + (sinceEmulator >= 0 ? std::to_wstring(static_cast<long long>(sinceEmulator + 0.5)) : std::wstring(L"?")) +
                     L" s after the emulator started, " + std::to_wstring((GetTickCount64() - app.startedAt) / 1000) + L" s after the start script");
            d1_report::sessionFacts().windowSeen = 1;
            setOutcome(L"the game is running");
            app.phase = Phase::Playing;
            d1_ingame::publish(d1l_wizard::currentReportInputs(app.root), d1_report::sessionFacts());  // the game is up: the facts a report shows have changed
            // Never hidden, on any route: minimised without activating (the taskbar and Alt+Tab), with "End session" (and Items on Our servers)
            // here. A mission started from Missions & strikes has no way to Orbit: holding triangle on the Activity Rewards screen goes
            // nowhere. End session ends this session's processes like Cancel and returns to the menu.
            ShowWindow(app.window, SW_SHOWMINNOACTIVE);
            const std::string off = app.hosted ? std::string() : d1l::scriptsNote(readFile(app.logPath));
            app.connection.clear();
            setStatus(widen(d1l::playingTitle(missionRoute())), widen(off + (off.empty() ? "" : "  ") + d1l::playingDetail(missionRoute(), app.hosted)));
            SetForegroundWindow(game);
        }
        if (app.hosted && !app.runFolderLogged.empty()) {
            std::string word;
            for (const wchar_t* sub : {L"\\relay.log", L"\\boot\\relay.log"}) {
                if (word.empty()) word = d1l::connectionDetail(readFile(widen(app.runFolderLogged) + sub));
            }
            if (word != app.connection) {
                app.connection = word;
                setStatus(widen(d1l::playingTitle(missionRoute())), widen(word + "  " + d1l::playingDetail(missionRoute(), true)));
            }
        }
        wchar_t title[64] = L"";
        GetWindowTextW(game, title, static_cast<int>(std::size(title)));
        if (wcscmp(title, kTitle) != 0) SetWindowTextW(game, kTitle);
    } else if (!app.gameSeen) {
        const ULONGLONG seconds = (GetTickCount64() - app.startedAt) / 1000;
        const std::wstring head = (emulators.empty() ? (app.hosted ? L"Connecting to our servers\x2026  " : L"Starting the local servers\x2026  ")
                                                     : L"Starting the game\x2026  ") +
                                  std::to_wstring(seconds) + L" s";
        // A hosted start can wait minutes on our servers with no emulator yet: say what it is waiting for (hosted.h).
        std::string waiting = app.hosted ? d1l::hostedWaitDetail(static_cast<long long>(seconds), !emulators.empty()) : std::string();
        // The boot says in the run folder (or its boot\ folder) when the emulator takes long over its saved shaders. That
        // line goes before a notice: it is the one that explains the wait.
        std::string graphics;
        if (!app.runFolderLogged.empty() && (app.hosted || !emulators.empty())) {
            for (const wchar_t* sub : {L"\\boot-progress.log", L"\\boot\\boot-progress.log"}) {
                if (!graphics.empty()) break;
                const std::string log = readFile(widen(app.runFolderLogged) + sub);
                graphics = emulators.empty() ? d1l::nobodyAnswersDetail(log) : d1l::graphicsWaitDetail(log);
            }
        }
        if (!app.hosted) {
            const std::wstring note = widen(d1l::scriptsNote(readFile(app.logPath)));
            if (!note.empty() && app.notice.find(note) == std::wstring::npos) addNotice(note);
        }
        setStatus(head, !graphics.empty() ? widen(graphics) : !app.notice.empty() ? app.notice : !waiting.empty() ? widen(waiting) : lastLogLine());
    }

    // The session is over when the game window has closed (the emulator is gone), or when the start
    // failed before any window appeared.
    const bool gameClosed = app.gameSeen && emulators.empty();
    // A pwsh left in the job after the script ended is the contained boot, still checking containment: not a failure yet
    // (stopping it then would also lose its refusal message).
    bool bootAlive = false;
    for (const ProcessEntry& p : all) {
        if (_wcsicmp(p.name.c_str(), L"pwsh.exe") == 0 && (std::find(inJob.begin(), inJob.end(), p.id) != inJob.end() || tracked(p.id))) bootAlive = true;
    }
    // Processes of the session outside the job count like job members (none in the normal case).
    const size_t outsideJob = app.tracker ? app.tracker->runningOutside(app.job).size() : 0;
    const bool startFailed = !app.gameSeen && scriptEnded && inJob.size() <= 1 && outsideJob == 0 && emulators.empty() && !bootAlive;
    DWORD code = 0;
    if (scriptEnded) GetExitCodeProcess(app.process, &code);
    const bool scriptFailed = !app.gameSeen && scriptEnded && code != 0;
    // The contained boot needs time to write the receipt and its refusal after the emulator exits.
    // The timer leaves the launcher responsive, and the deadline still stops a stuck script.
    const bool emulatorEnded = app.emulatorId != 0 && emulators.empty();
    if (emulatorEnded) {
        const ULONGLONG now = GetTickCount64();
        if (!app.emulatorClosedAt) app.emulatorClosedAt = now;
        if (d1l::awaitingBootReport(!scriptEnded, bootAlive, now - app.emulatorClosedAt)) return;
    } else {
        app.emulatorClosedAt = 0;
    }
    if (!emulatorEnded && !startFailed && !scriptFailed) return;
    // The session is over, but a frozen game can leave its window on screen for a moment (Windows keeps a ghost of a program that stopped
    // answering). The launcher, with its report offer, comes forward only after that window is gone, so it never opens over a game window
    // the player would have to close with Alt+F4; after 10 s it comes forward anyway.
    if (app.gameHwnd && IsWindow(app.gameHwnd) && IsWindowVisible(app.gameHwnd)) {
        const ULONGLONG waitNow = GetTickCount64();
        if (!app.gameGoneWaitSince) {
            app.gameGoneWaitSince = waitNow;
            logEvent(L"the session ended but the game window is still on screen: waiting for it to go");
        }
        if (waitNow - app.gameGoneWaitSince < 10000) return;
        logEvent(L"the game window is still there after 10 s: the launcher comes forward anyway");
    }
    app.gameHwnd = nullptr;
    app.gameGoneWaitSince = 0;

    // Hosted servers: exit 75 (full) and 76 (new key) are waits, not failures: no error dialog, no crash report offer.
    if (app.hosted && !app.gameSeen && scriptEnded) {
        if (const d1l::RetryKind kind = d1l::retryKindForExit(code); kind != d1l::RetryKind::None) {
            beginWait(kind);
            return;
        }
    }

    const std::wstring runFolder = d1_report::lastRunFolder(app.logPath, nullptr, app.startedFileTime);
    if (gameClosed) {
        unsigned long emulatorCode = 0;
        const bool haveCode = app.watch.exitOf(app.emulatorId, emulatorCode);
        const double lived = app.watch.secondsAlive(app.emulatorId);
        d1l::SessionFacts& facts = d1_report::sessionFacts();
        facts.emulatorExitKnown = haveCode;
        facts.emulatorExitCode = emulatorCode;
        facts.secondsUntilEnd = lived;
        logEvent(L"game closed: the emulator ended, " + (haveCode ? widen(d1l::exitCodeText(emulatorCode)) : std::wstring(L"its exit code could not be read")) +
                 (lived >= 0 ? L", after " + std::to_wstring(static_cast<long long>(lived + 0.5)) + L" s" : std::wstring()));
        setOutcome(haveCode ? L"the game closed; the emulator ended with " + widen(d1l::exitCodeText(emulatorCode)) : std::wstring(L"the game closed"));
    } else {
        logEvent(L"the start did not work: no game window appeared; start script " +
                 (scriptEnded ? widen(d1l::exitCodeText(code)) : std::wstring(L"had not ended")));
        d1_report::sessionFacts().windowSeen = 2;
        setOutcome(scriptEnded ? L"the start failed before a game window appeared; the start script ended with " + widen(d1l::exitCodeText(code))
                               : std::wstring(L"the start failed before a game window appeared"));
    }
    KillTimer(app.window, kTimer);
    stopEverything();  // the job: also ends every server and helper the script left behind
    // The boot helper can miss the game window and write a refusal after a crash.
    // The launcher has already observed the window when gameClosed is true.
    if (!app.gameSeen) {
        const std::string log = readFile(app.logPath);
        const std::string tail = d1l::lastLines(log, 14);
        // The contained boot's refusal ("Refusing ...") is in the run folder, not in the start log.
        const std::string refused = runFolder.empty() ? std::string() : readFile(runFolder + L"\\boot-refused.txt");
        const std::string bootErr = runFolder.empty() ? std::string() : readFile(runFolder + L"\\boot.err");
        if (!refused.empty()) {
            logEvent(L"the boot script recorded a refusal");
            setOutcome(L"the boot script refused the start (see boot-refused.txt)");
        }
        // Leftovers of this install still running is the player's own situation (the script refuses before anything starts): no crash report.
        if (!d1l::installStillRunningRefusal(tail)) maybeAutoReport("crash", refused.empty() ? "start failed" : "boot refused", false);
        else logEvent(L"the start script refused: this install's game or servers are still running");
        const bool tester = d1l_wizard::testerMode();
        // The emulator's log (once, here, on the thread that already reads the logs of a failure): a known fatal line explains the failure.
        const std::string emulatorLog = d1_report::emulatorLogForFailure(runFolder, app.root, (GetTickCount64() - app.startedAt) / 1000 + 5);
        const std::string text = d1l::windowFailureText(refused, bootErr, tail, narrow(app.logPath), tester, app.hosted, d1_hosted::secretsForRedaction(), emulatorLog);
        if (!d1l::fatalExplanation(emulatorLog).empty()) logEvent(L"the emulator's log has a known fatal line: its explanation is shown");
        app.exitCode = 1;
        backHome();  // let the player fix the cause and try again
        fail(widen(text), true);
        if (d1l::setupOpensAfterFailure(tester, refused, bootErr)) d1l_wizard::open(app.window, app.root, app.pwsh, true);
        return;
    }
    // On our servers, the game closed: did the servers end the session for good? (The run folder stays after stopEverything; the
    // connection program's own end is in its two logs, beside relay-session.txt: the run folder named in the start log, or its boot\.)
    if (app.hosted) {
        d1l::SessionEnd ended = d1l::SessionEnd::Normal;
        for (const wchar_t* sub : {L"", L"\\boot"}) {
            if (runFolder.empty()) break;
            const std::string out = readFile(runFolder + sub + L"\\relay.log"), err = readFile(runFolder + sub + L"\\relay.err.log");
            if (out.empty() && err.empty()) continue;
            ended = d1l::sessionEndKind(out, err);
            break;
        }
        if (ended != d1l::SessionEnd::Normal) {
            logEvent(std::wstring(L"the servers ended the session: ") + widen(d1l::sessionEndWord(ended)));
            setOutcome(L"the game closed after the servers ended the session: " + widen(d1l::sessionEndWord(ended)));
            maybeAutoReport("log", "session ended by servers", false);
            clearRelay();  // the next Play asks for a fresh address
            backHome();  // as after a failed start: Play works at once; the exit code stays 0
            showRelayDialog({"Your session ended", d1l::sessionEndedText(ended)});
            return;
        }
    }
    // The game window had opened and the game closed. Until now nothing was shown here. If its log has a SPECIFIC known fatal line (it
    // closed itself), say why; the generic entry is not enough to tell it from the player closing the game, so it shows nothing.
    {
        const std::string emulatorLog = d1_report::emulatorLogForFailure(runFolder, app.root, (GetTickCount64() - app.startedAt) / 1000 + 5);
        const std::string why = d1l::fatalExplanation(emulatorLog, true);
        if (why.empty()) {
            // The run's script stopped it at the session's time limit (lab and scripted runs; launcher sessions have none): say so.
            d1l::EmulatorExit exitLog;
            for (const wchar_t* sub : {L"", L"\\boot"}) {
                if (runFolder.empty()) break;
                const std::string text = readFile(runFolder + sub + L"\\emulator-exit.log");
                if (text.empty()) continue;
                exitLog = d1l::parseEmulatorExitLog(text);
                break;
            }
            if (d1l::endedAtTimeLimit(exitLog)) {
                logEvent(L"the session reached its time limit and the script stopped the game");
                setOutcome(L"the session reached its time limit");
                backHome();
                showRelayDialog({"Your session ended", "The session reached its time limit, so the game was closed."});
                return;
            }
            // No specific line explains it. A non-zero exit code of the emulator (a normal close gives 0) still means it ended on its own.
            const d1l::SessionFacts& facts = d1_report::sessionFacts();
            const std::string unexpected = d1l::unexpectedCloseText(facts.emulatorExitKnown, facts.emulatorExitCode, facts.secondsUntilEnd, d1l::fatalExplanation(emulatorLog));
            if (!unexpected.empty()) {
                logEvent(L"the game closed on its own with a non-zero exit code: the unexpected-close dialog is shown");
                setOutcome(L"the game closed unexpectedly; the emulator ended with " + widen(d1l::exitCodeText(facts.emulatorExitCode)));
                maybeAutoReport("crash", "game closed unexpectedly", false);
                app.exitCode = 1;
                backHome();
                fail(widen(unexpected), true, "game-closed-unexpectedly", "The game closed unexpectedly");
                return;
            }
        }
        if (!why.empty()) {
            logEvent(L"the game closed itself with a known fatal line: its explanation is shown");
            setOutcome(L"the game closed itself with a known fatal line");
            maybeAutoReport("crash", "game closed with fatal error", false);
            app.exitCode = 1;
            backHome();
            fail(widen(why), true, "game-closed-itself", "The game closed");
            return;
        }
    }
    maybeAutoReport("log", "run ended", app.oneRun);  // waited for only when the launcher ends here
    if (app.oneRun) DestroyWindow(app.window);
    else backHome();
}

// --- the window and its frame ---------------------------------------------------------------------------

// "Tester release 0.1.0" from the RELEASE.txt the release script writes at the zip's root ("Project Tiger tester release
// 0.1.0"); "Developer checkout" outside tester mode.
std::string releaseLabel() {
    if (!d1l_wizard::testerMode()) return "Developer checkout";
    const std::string version = d1l::releaseVersionText(readFile(app.root + L"\\RELEASE.txt"));
    return version.empty() ? "Tester release" : "Tester release " + version;
}

#ifdef D1L_WEBVIEW_UI
d1l::UpdateSnapshot webUpdateSnapshot() {
    const d1_update::State state = d1_update::state();
    d1l::BridgePhase phase = d1l::BridgePhase::Checking;
    switch (state.phase) {
    case d1_update::Phase::Idle:
    case d1_update::Phase::Checking: phase = d1l::BridgePhase::Checking; break;
    case d1_update::Phase::Updating: phase = d1l::BridgePhase::Updating; break;
    case d1_update::Phase::Failed: phase = d1l::BridgePhase::Failed; break;
    case d1_update::Phase::Restarting: phase = d1l::BridgePhase::Restarting; break;
    case d1_update::Phase::Done: phase = d1l::BridgePhase::Done; break;
    }
    d1l::BridgeStep step = d1l::BridgeStep::Download;
    switch (state.step) {
    case d1_update::Step::Download: step = d1l::BridgeStep::Download; break;
    case d1_update::Step::Verify: step = d1l::BridgeStep::Verify; break;
    case d1_update::Step::Unpack: step = d1l::BridgeStep::Unpack; break;
    case d1_update::Step::Install: step = d1l::BridgeStep::Install; break;
    case d1_update::Step::Restart: step = d1l::BridgeStep::Restart; break;
    }
    return d1l::snapshotFromUpdate(phase, step, state.done, state.total, state.target, state.failure);
}

// The next Setup step the home asks for before Play (the ImGui home's stepPending); None when Play can go ahead.
d1l::NextStep webPendingStep() {
    if (!d1l_wizard::testerMode()) return d1l::NextStep::None;
    const d1l_wizard::Summary s = d1l_wizard::summary();
    const bool pending = s.state == d1l_wizard::Summary::State::Needed && s.next != d1l::NextStep::Play && s.next != d1l::NextStep::Unknown &&
                         s.next != d1l::NextStep::None && s.next != d1l::NextStep::FixRelease;
    return pending ? s.next : d1l::NextStep::None;
}

std::mutex languagesLock;
d1l::LanguageScan languagesReply;   // the worker thread's answer (languagesLock)
d1l::LanguageScan languageScan;     // UI thread only, as the next two
bool languageBusy = false;
ULONGLONG languageChecked = 0;
constexpr ULONGLONG kLanguageCheckMs = 10000;

// The game languages this copy has, from the last scan; nullopt (all offered) while unknown. No file is touched here: at most every
// kLanguageCheckMs a worker thread looks at the game folder (it may be a network share that does not answer), scans it when it changed,
// and posts kMsgLanguages.
d1l::GameLanguages gameLanguages() {
    const ULONGLONG now = GetTickCount64();
    if (!languageBusy && (!languageChecked || now - languageChecked >= kLanguageCheckMs)) {
        languageBusy = true;
        languageChecked = now;
        const HWND window = app.window;
        try {
            std::thread([window, last = languageScan] {
                d1l::LanguageScan found = last;
                try {
                    std::wstring game = d1lw::envVar(L"D1_GAME");  // as D1Paths.ps1: the variable, then paths.json
                    if (game.empty()) game = d1_report::gameFolderFromPathsJson();
                    found = d1l::scanGameLanguages(game, last, [](const std::filesystem::path& p) -> unsigned long { return GetFileAttributesW(p.c_str()); });
                } catch (...) {  // the folder could not be looked at: keep the last answer
                }
                {
                    std::lock_guard<std::mutex> g(languagesLock);
                    languagesReply = std::move(found);
                }
                PostMessageW(window, kMsgLanguages, 0, 0);
            }).detach();
        } catch (...) {
            languageBusy = false;
        }
    }
    return languageScan.languages;
}

// The home's info panels. Only the notice has an endpoint today (/api/notice); the rest stays "" (shown as not available).
d1l::InfoSnapshot webInfo() {
    d1l::InfoSnapshot info;
    {
        std::lock_guard<std::mutex> g(infoBoard().m);
        info.players = infoBoard().players;
        info.rotation = infoBoard().rotation;
        info.status = infoBoard().status;
    }
    const d1l::LauncherSettings saved = d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile())));
    info.playMode = d1_hosted::servers(true) == d1l::Servers::Hosted ? "ours" : "this-pc";
    info.teleport = saved.teleport;
    info.teleportKey = d1l::keyLabel(d1l_settings::loadKeys().at("teleport"));
    info.language = saved.language >= 0 ? saved.language : 1;
    info.languages = gameLanguages();
    if (d1l_wizard::testerMode()) {  // the Setup button and the next step, worded as the ImGui home words them
        const d1l_wizard::Summary s = d1l_wizard::summary();
        info.setup = "Setup";
        info.setupState = s.problem == d1l_wizard::Summary::Problem::TimedOut ? "Setup not checked (timed out)"
                          : s.problem == d1l_wizard::Summary::Problem::ScriptMissing ? "Setup script missing"
                                                                                      : "Setup not checked";
        if (s.state == d1l_wizard::Summary::State::Complete) info.setupState = s.hosted ? "Ready: our servers" : "Setup complete";
        else if (s.state == d1l_wizard::Summary::State::Needed) info.setupState = "Setup needed";
        else if (s.state == d1l_wizard::Summary::State::Checking) info.setupState = "Checking setup...";
        if (s.problem == d1l_wizard::Summary::Problem::None && s.state != d1l_wizard::Summary::State::Unknown &&
            s.state != d1l_wizard::Summary::State::Checking) {
            info.setup += " " + std::to_string(s.passed) + " of " + std::to_string(s.total);
        }
        if (const d1l::NextStep step = webPendingStep(); step != d1l::NextStep::None) {
            info.setupNext = d1l::nextStepLabel(step);
            info.setupHint = d1l::nextStepHint(step);
        }
    }
    if (const d1l::Notice n = noticeBoard().get(); n.present && !noticeOff() && localView().state == d1l::LocalRelay::State::Off) {
        info.news = d1l::noticeBannerText(n, unixNow(), localTimeText(n.start));
    }
    return info;
}

std::mutex friendsLock;
std::vector<std::string> siteReplies;  // the state/friends and state/clan messages of the worker threads (friendsLock)

// One friends or clan request on a worker thread; the answer is posted to the web UI from the UI thread (kMsgFriends).
void siteListRequest(const d1l::BridgeAction& action) {
    const HWND window = app.window;
    std::string key = d1_hosted::loadKey();
    if (key.empty()) {
        if (app.webUi) app.webUi->postMessageJson(action.type == d1l::ActionType::Clan ? d1l::encodeClanMessage(0, "") : d1l::encodeFriendsMessage(0, ""));
        return;
    }
    try {
        std::thread([window, clan = action.type == d1l::ActionType::Clan, op = action.target, name = action.name, tag = action.tag, key = std::move(key)]() mutable {
            std::string message = clan ? d1_hosted::clanMessage(key, op, name, tag) : d1_hosted::friendsMessage(key, op, name);
            d1_hosted::wipe(key);
            {
                std::lock_guard<std::mutex> g(friendsLock);
                siteReplies.push_back(std::move(message));
            }
            PostMessageW(window, kMsgFriends, 0, 0);
        }).detach();
    } catch (...) {
    }
}

void postWebUiState() {
    if (!app.webUi) return;
    app.webUi->postMessageJson(d1l::encodeInitMessage(
        {D1L_VERSION, app.releaseLabel, d1l_wizard::testerMode(), d1_hosted::servers(d1l_wizard::testerMode())}));
    // The UI shows the update screen after a state/update and the home after a state/info.
    if (app.phase == Phase::Updating) {
        app.webUi->postMessageJson(d1l::encodeUpdateStateMessage(webUpdateSnapshot()));
    } else {
        app.webInfoSent = d1l::encodeInfoMessage(webInfo());
        app.webUi->postMessageJson(app.webInfoSent);
    }
}

// Why the Servers page cannot change the Guardian's name now ("" when it can).
std::string renameBlocked() {
    if (localServersActive()) return "Not available while you play on your own local servers.";
    return d1l_settings::savedGuardianName().empty() ? "You choose a name the first time you play on our servers." : "";
}

void postServersPage(const std::string& notice, const std::string& error) {
    if (!app.webUi) return;
    d1l::ServersSnapshot s;
    s.servers = d1_hosted::servers(d1l_wizard::testerMode());
    s.thisPcWhy = d1l::thisPcBlockedReason(d1_hosted::underWine());
    s.guardian = d1l_settings::savedGuardianName();
    s.renameWhy = renameBlocked();
    s.resetWhy = app.phase != Phase::Choose ? "Close the game first." : "";
    s.notice = notice;
    s.error = error;
    app.webUi->postMessageJson(d1l::encodeServersMessage(s));
}

bool webHomeShown();
void syncWebHome();
void loadDiscordState();

// The files "Run without the emulator" needs (chooseGameRunner looks for the same two).
bool webHasNative() {
    const std::wstring dir = app.root + L"\\bin\\native";
    return exists(dir + L"\\shadPS4.exe") && exists(dir + L"\\SDL3.dll");
}

void postKeysPage(bool saved, const std::string& error) {
    const d1l::LauncherSettings now = d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile())));
    app.webUi->postMessageJson(d1l::encodeKeysMessage(d1l_settings::loadKeys(), now.pcLayout, now.native && webHasNative(), saved, error));
}

// The Events page next to a running game: the page shows nothing else until it is told to close.
void setEventsOpen(bool open) {
    app.eventsOpen = open;
    app.webInfoSent.clear();  // Home is posted afresh the next time it is shown
    app.webUi->postMessageJson(open ? R"({"type":"state/events","payload":{"open":true}})" : R"({"type":"state/events","payload":{"open":false}})");
}

void webUiMessage(const std::string& json) {
    if (!app.webUi) return;
    d1l::BridgeAction action = d1l::parseClientAction(json);
    switch (action.type) {
    case d1l::ActionType::UiReady:
        app.webUi->markUiReady();
        postWebUiState();
        break;
    case d1l::ActionType::UpdateRetry:
        if (app.phase == Phase::Updating && d1_update::state().phase == d1_update::Phase::Failed) {
            d1_update::retry();
            postWebUiState();
        }
        break;
    case d1l::ActionType::WindowClose:
        PostMessageW(app.window, WM_CLOSE, 0, 0);
        break;
    case d1l::ActionType::SetLanguage: {  // the Settings' game language: D1_LAUNCHER_LANGUAGE, written to the emulator's config for each session
        const std::wstring file = settingsFile();
        auto knobs = d1l::parseKnobs(readFile(file));
        knobs[d1l::kKnobLanguage] = std::to_string(action.language);
        const bool ok = !file.empty() && d1l::writeDurable(std::filesystem::path(file), d1l::writeKnobs(knobs));
        logEvent(ok ? L"settings: game language changed" : L"settings: could not save the game language");
        postWebUiState();
        break;
    }
    case d1l::ActionType::GetDisplay:
        app.webUi->postMessageJson(d1l::encodeDisplayMessage(d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile()))), false, ""));
        break;
    case d1l::ActionType::SaveDisplay: {  // the Display page: its own keys only, the rest of launcher.env stays
        const std::wstring file = settingsFile();
        auto knobs = d1l::parseKnobs(readFile(file));
        d1l::setDisplayKnobs(knobs, action.display);
        std::error_code ec;
        if (!file.empty()) std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
        const bool ok = !file.empty() && d1l::writeDurable(std::filesystem::path(file), d1l::writeKnobs(knobs));
        logEvent(ok ? L"settings: Display changed" : L"settings: could not save the Display settings");
        app.webUi->postMessageJson(d1l::encodeDisplayMessage(d1l::settingsFromKnobs(d1l::parseKnobs(readFile(file))), ok,
                                                            ok ? "" : "The settings file could not be written."));
        break;
    }
    case d1l::ActionType::GetControls:
        app.webUi->postMessageJson(d1l::encodeControlsMessage(d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile()))), false, ""));
        break;
    case d1l::ActionType::SaveControls: {  // the Controls page: its own keys only
        const std::wstring file = settingsFile();
        auto knobs = d1l::parseKnobs(readFile(file));
        const d1l::LauncherSettings before = d1l::settingsFromKnobs(knobs);
        const d1l::LauncherSettings& now = action.controls;
        d1l::setControlsKnobs(knobs, now);
        std::error_code ec;
        if (!file.empty()) std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
        const bool ok = !file.empty() && d1l::writeDurable(std::filesystem::path(file), d1l::writeKnobs(knobs));
        std::string problem = ok ? "" : "The settings file could not be written.";
        if (ok) {  // a value changed here beats the one the F10 panel kept for it, as on the ImGui screen
            const std::string kept = readFile(panelFile().wstring());
            const std::string left = d1l::withoutMouseKeys(kept, now.lookSens != before.lookSens, now.adsSens != before.adsSens, now.invertY != before.invertY);
            if (!kept.empty() && left != kept && !d1l::writeDurable(panelFile(), left)) problem = "Saved, but the values kept from the game's F10 panel could not be updated.";
        }
        logEvent(ok ? L"settings: Controls changed" : L"settings: could not save the Controls settings");
        app.webUi->postMessageJson(d1l::encodeControlsMessage(d1l::settingsFromKnobs(d1l::parseKnobs(readFile(file))), ok, problem));
        break;
    }
    case d1l::ActionType::GetGame:
        app.webUi->postMessageJson(d1l::encodeGameMessage(d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile()))), webHasNative(), false, ""));
        break;
    case d1l::ActionType::SaveGame: {  // the Game page: its own keys only
        const std::wstring file = settingsFile();
        auto knobs = d1l::parseKnobs(readFile(file));
        d1l::setGameKnobs(knobs, action.game);
        std::error_code ec;
        if (!file.empty()) std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
        const bool ok = !file.empty() && d1l::writeDurable(std::filesystem::path(file), d1l::writeKnobs(knobs));
        logEvent(ok ? L"settings: Game changed" : L"settings: could not save the Game settings");
        loadDiscordState();
        app.webUi->postMessageJson(d1l::encodeGameMessage(d1l::settingsFromKnobs(d1l::parseKnobs(readFile(file))), webHasNative(), ok,
                                                         ok ? "" : "The settings file could not be written."));
        break;
    }
    case d1l::ActionType::GetKeys:
        postKeysPage(false, "");
        break;
    case d1l::ActionType::SaveKeys: {  // the launcher's own copies; a session lends them to the emulator (applySessionFiles)
        const bool ok = d1l_settings::saveKeys(action.keys);
        logEvent(ok ? L"settings: Keys changed" : L"settings: could not save the Keys settings");
        postKeysPage(ok, ok ? "" : "The key bindings could not be written.");
        break;
    }
    case d1l::ActionType::GetServers:
        postServersPage("", "");
        break;
    case d1l::ActionType::SetServers: {
        if (app.phase != Phase::Choose || !webHomeShown()) break;
        const std::string blocked = action.servers == d1l::Servers::Local ? d1l::thisPcBlockedReason(d1_hosted::underWine()) : "";
        std::string error;
        if (!blocked.empty()) error = blocked;
        else if (d1_hosted::saveServers(action.servers, error)) d1l_wizard::reloadServers();
        logEvent(error.empty() ? L"settings: servers changed" : L"settings: the servers choice was not changed");
        postWebUiState();  // Setup's state and Missions & strikes follow the choice
        postServersPage(error.empty() ? "Saved." : "", error);
        break;
    }
    case d1l::ActionType::SignIn:
        if (app.phase == Phase::Choose && webHomeShown()) signInNow(false);
        break;
    case d1l::ActionType::StartOver: {
        if (app.phase != Phase::Choose || !webHomeShown()) break;
        if (!action.server.ends_with("this-pc")) {
            resetRequest();
            break;
        }
        std::string error;
        const std::string done = startOverThisPc(error);
        postServersPage(done, error);
        break;
    }
    case d1l::ActionType::RenameGuardian: {
        if (app.phase != Phase::Choose || !webHomeShown()) break;
        if (const std::string why = renameBlocked(); !why.empty()) {
            postServersPage("", why);
            break;
        }
        app.pageRename = true;
        accountRequest(true, action.name, {});
        break;
    }
    case d1l::ActionType::TestTool:
        if (app.phase != Phase::Choose || !webHomeShown()) break;
        if (action.target == "teleport") {  // the same knob as Settings' "Test teleport"
            const std::wstring file = settingsFile();
            auto knobs = d1l::parseKnobs(readFile(file));
            knobs["D1_TELEPORT"] = action.enabled ? "1" : "0";
            const bool ok = !file.empty() && d1l::writeDurable(std::filesystem::path(file), d1l::writeKnobs(knobs));
            logEvent(ok ? L"test tools: test teleport changed" : L"test tools: could not save the test teleport setting");
        } else if (action.target == "sandbox") {
            std::wstring game = d1lw::envVar(L"D1_GAME");  // as D1Paths.ps1: the variable, then paths.json
            if (game.empty()) game = d1_report::gameFolderFromPathsJson();
            const std::wstring why = d1sandbox::open(game);
            logEvent(why.empty() ? L"test tools: mission sandbox opened" : L"test tools: mission sandbox not started: " + why);
            if (!why.empty()) {
                d1ui::modalShow("The mission sandbox did not start", narrow(why), {{"OK", 1, true}});
                invalidate();
            }
        } else if (const d1l::ItemsButton button = d1items::button(false); button.enabled) {
            d1items::open(action.target == "tim");
        } else {
            d1ui::modalShow("Items is not available here", button.tip, {{"OK", 1, true}});
            invalidate();
        }
        break;
    case d1l::ActionType::HomeOpen: {  // the old home's buttons: each sets the same HomeAct the ImGui button did (run after the frame)
        if (action.target == "playing") {  // Back on the Events page: to the Playing screen, which has End session
            if (app.eventsOpen) setEventsOpen(false);
            invalidate();
            break;
        }
        if (app.phase != Phase::Choose || !webHomeShown()) break;
        const std::string& t = action.target;
        const bool tester = d1l_wizard::testerMode();
        d1ui::HomeAct act;
        if (t == "settings") act.kind = d1ui::HomeKind::OpenSettings;
        else if (t == "known-issues") act.kind = d1ui::HomeKind::KnownIssues;
        else if (!tester) break;  // Setup and the reports are a tester release's buttons
        else if (t == "setup") act.kind = d1ui::HomeKind::OpenSetup;
        else if (t == "report-send") act.kind = d1ui::HomeKind::SendReport;
        else if (t == "report-save") act.kind = d1ui::HomeKind::BugReport;
        else if (t == "activities") {  // it plays on This PC, whatever the last Play was on
            if (!useServers(d1l::Servers::Local)) break;
            act.kind = d1ui::HomeKind::PickActivity;
        }
        app.pending = act;
        invalidate();
        break;
    }
    case d1l::ActionType::Friends:
    case d1l::ActionType::Clan:
        siteListRequest(action);
        break;
    case d1l::ActionType::Play: {
        if (app.phase != Phase::Choose || !webHomeShown()) break;
        if (const d1l::NextStep step = webPendingStep(); step != d1l::NextStep::None) {  // a pending Setup step runs first, as on the ImGui home
            d1ui::HomeAct act;
            act.kind = d1ui::HomeKind::OpenSetup;
            act.step = step;
            app.pending = act;
            invalidate();
            break;
        }
        // Orbit (hosted, that is the shared set; the game's own menus route from there), or the session This PC's tools name.
        if (!useServers(action.target == "this-pc" ? d1l::Servers::Local : d1l::Servers::Hosted)) break;
        const d1l::Session session = action.session == "mission1" ? d1l::Session::Mission1 : d1l::Session::Orbit;
        app.session = session;
        app.activity = 0;
        syncWebHome();  // hides the home: the Play's own screens are the ImGui ones
        start(session);
        syncWebHome();
        break;
    }
    case d1l::ActionType::OpenExternal:
    case d1l::ActionType::Invalid:
        logEvent(L"Web UI ignored an action that is not available");
        break;
    }
}

// The three-choice home (React) is shown while the launcher sits at Home with nothing over it; every other screen stays the ImGui one,
// which is also the whole UI where WebView2 is missing.
bool webHomeShown() { return app.webUi && app.webUi->isVisible() && app.phase == Phase::Choose; }

void syncWebHome() {
    if (app.webHomeFailed || app.phase == Phase::Updating) return;
    const bool uncovered = !app.termsGate && !app.termsReadOnly && !d1ui::modalOpen() && !d1_upload::isOpen() &&
                           !d1l_wizard::isOpen() && !d1l_settings::isOpen() && !d1l_account::isOpen() && !app.pickerOpen;
    if (app.eventsOpen) {
        if (app.phase == Phase::Playing && uncovered && app.webUi && !app.webUi->failed()) {
            if (!app.webUi->isVisible()) app.webUi->setVisible(true);
            return;
        }
        setEventsOpen(false);  // the game ended or failed, or a message is up: the launcher's own screen comes back
    }
    const bool want = app.phase == Phase::Choose && uncovered;
    if (want && !app.webUi) {
        app.webUi = std::make_unique<d1ui::WebViewHost>();
        if (!app.webUi->create(app.window, GetModuleHandleW(nullptr), webUiMessage)) {
            app.webHomeFailed = true;
            app.webUi.reset();
            return;
        }
    }
    if (!app.webUi || app.webUi->failed()) {
        app.webHomeFailed = app.webHomeFailed || (app.webUi && app.webUi->failed());
        if (app.webHomeFailed && app.webUi) app.webUi->setVisible(false);
        return;
    }
    if (want != app.webUi->isVisible()) app.webUi->setVisible(want);
    if (!want) {
        app.webInfoSent.clear();
        return;
    }
    if (app.webInfoSent.empty() || app.webInfoSent != d1l::encodeInfoMessage(webInfo())) postWebUiState();  // first time at Home, or the notice changed
}

void showWebUiUpdate(HINSTANCE instance) {
    if (!app.webUi) {
        app.webUi = std::make_unique<d1ui::WebViewHost>();
        app.webUi->create(app.window, instance, webUiMessage);
    }
    app.webUi->setVisible(true);
    postWebUiState();
}
#endif

void enterNormalStart() {
#ifdef D1L_WEBVIEW_UI
#endif
    app.phase = Phase::Choose;
    if (app.deferredAutostart) {
        const int id = app.deferredAutostart;
        app.deferredAutostart = 0;
        app.oneRun = true;
        PostMessageW(app.window, WM_COMMAND, id, 0);
    } else if (d1l_wizard::testerMode()) {
        d1l_wizard::startBackgroundCheck(app.window, app.root, app.pwsh);
    }
    invalidate();
}

// The Settings switch "Show what I'm playing in Discord" (D1_LAUNCHER_DISCORD in launcher.env; an older D1_DISCORD=0 also counts): on by default.
void loadDiscordState() {
    app.discordOn = d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile()))).discord;
}

// The first-run flow on the home screen, in order: Setup (the next-step button, drawn by home_ui), then the terms, then the account name, then Play.
// Terms: not a step here: the first Play with no answer shows the terms screen (start()), and either answer lets that Play go ahead.
// The name is asked only while none is saved, on our servers (where the name exists); it is the existing Create-your-Guardian dialog that Play opens
// when the servers have no account for the key yet.
d1ui::FirstRun firstRunStep(bool hosted) {
    if (hosted && d1l_settings::savedGuardianName().empty()) return d1ui::FirstRun::Name;
    return d1ui::FirstRun::None;
}

void openSettings() {
    d1l_settings::open();
    invalidate();
}

// One frame: the screen for the phase, then what it asked for is run after the frame (never inside it).
void renderFrame() {
    RECT rc{};
    GetClientRect(app.window, &rc);
    const ImVec2 size(static_cast<float>(rc.right - rc.left), static_cast<float>(rc.bottom - rc.top));
    if (size.x < 1 || size.y < 1) return;
    d1ui::beginLayout(size);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags = d1l_wizard::isOpen() || d1l_settings::isOpen() || d1_upload::isOpen() || d1l_account::isOpen() ? ImGuiConfigFlags_NavEnableKeyboard : ImGuiConfigFlags_None;
    if (!d1ui::gfxBegin()) {
        // The device was lost and could not be rebuilt (hardware or software): say so once and end cleanly.
        if (!app.gfxReported) {
            app.gfxReported = true;
            logEvent(L"dialog shown: Destiny stopped (the Direct3D 11 graphics device was lost and could not be rebuilt)");
            MessageBoxW(app.window,
                        L"Destiny lost its Direct3D 11 graphics device and could not create a new one.\n\n"
                        L"Close other graphics-heavy programs, update the graphics driver and start Destiny again.",
                        L"Destiny stopped", MB_OK | MB_ICONERROR);
            PostMessageW(app.window, WM_CLOSE, 0, 0);
        }
        return;
    }
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    constexpr ImGuiWindowFlags kRoot = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##root", nullptr, kRoot);
    d1ui::drawBackground(ImGui::GetWindowDrawList(), size);
    bool animating = false;
    const bool blocked = d1ui::modalOpen();  // a message is up: the screen behind it takes no input
    if (blocked) ImGui::BeginDisabled();
    if (app.termsGate || app.termsReadOnly) {  // the terms: before the first Play, or read again from Settings; over everything
        const d1ui::TermsAct termsAct = d1ui::drawTerms(app.terms, app.termsView, app.termsGate, size);
        if (termsAct != d1ui::TermsAct::None) app.termsAct = termsAct;
    } else if (d1_upload::isOpen()) {  // "Send report" is over everything, also over Setup
        animating = d1_upload::draw(size);
    } else if (d1l_wizard::isOpen()) {
        animating = d1l_wizard::draw(size);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !io.WantTextInput && !blocked) app.closeAsked = true;  // Esc closes the overlay
    } else if (d1l_settings::isOpen()) {
        animating = d1l_settings::draw(size);
    } else if (app.phase == Phase::Updating) {
        const d1_update::State st = d1_update::state();
        std::string title = "Checking for updates...";
        std::string detail = "Seeing if a newer release is available.";
        float progress = -1.0f;
        if (st.phase == d1_update::Phase::Failed) {
            title = st.target.empty() ? "Update could not finish" : "Could not update to " + st.target;
            detail = st.failure.empty() ? "The update could not finish. Try again or close Destiny." : st.failure;
        } else if (st.phase == d1_update::Phase::Restarting) {
            title = st.target.empty() ? "Restarting..." : "Updating to " + st.target + "...";
            detail = "Starting the new Destiny launcher...";
        } else if (st.phase == d1_update::Phase::Updating) {
            title = st.target.empty() ? "Updating..." : "Updating to " + st.target + "...";
            switch (st.step) {
            case d1_update::Step::Download:
                if (st.total > 0) {
                    progress = static_cast<float>(static_cast<double>(st.done) / static_cast<double>(st.total));
                    detail = "Downloading the update (" + d1l::formatBytes(st.done) + " of " + d1l::formatBytes(st.total) + ")...";
                } else {
                    detail = "Downloading the update...";
                }
                break;
            case d1_update::Step::Verify:
                detail = "Checking the downloaded update (SHA-256)...";
                break;
            case d1_update::Step::Unpack:
                detail = "Unpacking the update...";
                break;
            case d1_update::Step::Install:
                detail = "Installing the new files...";
                break;
            case d1_update::Step::Restart:
                detail = "Starting the new Destiny launcher...";
                break;
            }
        }
        const d1ui::UpdateAct act = d1ui::drawUpdate(title, detail, progress, st.phase == d1_update::Phase::Failed, d1_update::closeAllowed(), size);
        if (act == d1ui::UpdateAct::Retry) app.retryUpdateAsked = true;
        if (act == d1ui::UpdateAct::Close) PostMessageW(app.window, WM_CLOSE, 0, 0);
        animating = st.phase != d1_update::Phase::Failed;
    } else if (app.phase == Phase::Choose && app.pickerOpen) {
        app.pickerPending = d1ui::drawActivityPicker(app.picker, app.activities, size, &missionBoard());
    } else if (app.phase == Phase::Choose) {
        d1ui::HomeModel model;
        model.tester = d1l_wizard::testerMode();
        {   // launcher.env is read at most once a second, not on every frame
            static bool hosted = false;
            static d1ui::FirstRun firstRun = d1ui::FirstRun::None;
            const ULONGLONG now = GetTickCount64();
            if (now - app.homeRead > 1000 || app.homeRead == 0) {
                app.homeRead = now;
                hosted = model.tester && d1_hosted::servers(true) == d1l::Servers::Hosted;
                firstRun = firstRunStep(hosted);
            }
            model.hosted = model.tester && hosted;
            model.firstRun = firstRun;
        }
        model.releaseLabel = app.releaseLabel;
        model.canUpdate = app.update.has_value();
        model.updateReady = d1_update::state().ready;
        model.whatWorks = app.whatWorks;
        model.discordOn = app.discordOn;
        model.setup = d1l_wizard::summary();
        if (app.statusLine != kChoosePrompt) model.note = narrow(app.statusLine + (app.detailLine.empty() ? L"" : L". " + app.detailLine));
        if (!app.reportNote.empty()) {
            if (GetTickCount64() < app.reportNoteUntil) model.note = model.note.empty() ? narrow(app.reportNote) : model.note + ". " + narrow(app.reportNote);
            else app.reportNote.clear();
        }
        model.notice = noticeBannerNow();
        const d1ui::HomeAct drawn = d1ui::drawHome(app.home, model, size, io.DeltaTime, animating);
        bool webCovers = false;
#ifdef D1L_WEBVIEW_UI
        webCovers = webHomeShown();  // the web home covers this one: its own click (webUiMessage) set app.pending, and this frame must not wipe it
#endif
        if (!webCovers) app.pending = drawn;
    } else {
        // Tester mode, while a session runs: "Save bug report" next to Cancel. It only writes the zip (the session goes on).
        bool saveReport = false;
        const bool offerReport = d1l_wizard::testerMode() && app.phase == Phase::Starting;
        const bool endable = app.phase == Phase::Playing;  // every route: the launcher stays on the taskbar while the game runs
        bool offerEvents = false;  // the web page, where it has loaded
#ifdef D1L_WEBVIEW_UI
        offerEvents = endable && app.webUi && app.webUi->isReady() && !app.webUi->failed();
#endif
        if (d1ui::drawProgress(narrow(app.statusLine), narrow(app.detailLine), size, offerReport ? &saveReport : nullptr, endable ? "End session" : "Cancel",
                                noticeBannerNow(), app.phase == Phase::Playing && app.hosted && d1items::button(true).enabled,
                                offerEvents ? &app.eventsAsked : nullptr)) {
            if (endable) {
                app.endSessionAsked = true;  // done after the frame: it stops processes and changes the screen
            } else {
                // Cancel: while the address is asked for or a countdown runs it goes back to Home at once; otherwise it is the same stop as closing.
                logEvent(std::wstring(L"Cancel pressed (screen: ") + phaseName(app.phase) + L")");
                setOutcome(L"cancelled by the player");
                if (app.phase == Phase::Waiting || (app.phase == Phase::Checking && (app.relayStage || app.accountStage))) cancelToHome();
                else PostMessageW(app.window, WM_CLOSE, 0, 0);
            }
        }
        if (saveReport) app.saveReportAsked = true;
        animating = true;  // the spinner
    }
    if (blocked) ImGui::EndDisabled();
    if (d1l_account::isOpen()) animating = d1l_account::draw(size) || animating;  // over the screen, under any message
    if (const int pressed = d1ui::modalDraw(size); pressed != 0) {
        if (pressed == 2 && app.crashOffered) app.openCrashReport = true;
        if (app.whoDialog && (pressed == 6 || pressed == 7)) (pressed == 6 ? app.signInAsked : app.startNewAsked) = true;
        if (app.loginDialog) {
            if (pressed == 8) {
                ImGui::SetClipboardText(app.recoveryCode.c_str());
            } else {
                d1_hosted::wipe(app.recoveryCode);
                ++app.loginGen;  // Cancel: the answer on its way counts for nothing
            }
            if (pressed == 9) app.signOutAsked = true;
            if (pressed == 10) ShellExecuteW(nullptr, L"open", widen(d1l::kLoginWebsite).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        app.whoDialog = app.loginDialog = false;
        if (!app.recoveryCode.empty()) showRecoveryCode();  // copied: it stays until it is written down
        if (pressed == 5 && app.startOverAsked == "this-pc") {  // "Start over on ...?" confirmed
            std::string error;
            const std::string done = startOverThisPc(error);
            d1ui::modalShow(error.empty() ? "Your Guardian is set aside" : "Start over", error.empty() ? done : error, {{"OK", 1, true}});
        } else if (pressed == 5 && !app.startOverAsked.empty()) {
            resetRequest();
        }
        if (pressed == 3 && app.withdrawAsked) declineTerms(true);  // "Withdraw" confirmed: recording and automatic reports stop from the next Play
        if (pressed == 4 && app.accountRetryOffered) app.retryPlayAsked = true;
        app.accountRetryOffered = false;
        app.withdrawAsked = false;
        app.startOverAsked.clear();
        app.crashOffered = false;
        invalidate();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    if (d1ui::gfxEnd()) invalidate();  // a lost device is rebuilt by the next frame
    app.animating = animating || io.WantTextInput;  // a text caret blinks
    SYSTEMTIME t;
    GetLocalTime(&t);
    app.lastMinute = t.wHour * 60 + t.wMinute;
}

// What the last frame asked for.
void runPending() {
    const d1ui::HomeAct act = app.pending;
    app.pending = {};
    bool did = d1l_wizard::afterFrame(app.window);
    if (did) invalidate();
    if (app.retryUpdateAsked) {
        app.retryUpdateAsked = false;
        d1_update::retry();
        invalidate();
    }
    if (app.endSessionAsked) {  // "End session": the mission session's own processes stop (by the job and the tracked ids), then the menu
        app.endSessionAsked = false;
        logEvent(L"End session pressed (activity " + std::to_wstring(app.activity) + L")");
        setOutcome(L"the player ended the session from the launcher");
        app.gameSeen = false;
        app.gameHwnd = nullptr;
        app.gameGoneWaitSince = 0;
        cancelToHome();  // KillTimer, stopEverything (job, tracked processes, adopted emulator, config files restored), the home screen
        d1ui::gfxShowWindow(app.window);
        invalidate();
    }
#ifdef D1L_WEBVIEW_UI
    if (app.eventsAsked) {
        app.eventsAsked = false;
        if (app.phase == Phase::Playing && app.webUi) setEventsOpen(true);  // syncWebHome() shows it
    }
#endif
    if (app.saveReportAsked) {  // "Save bug report" on the Starting screen
        app.saveReportAsked = false;
        d1l_wizard::bugReport(app.window, app.root);
        invalidate();
    }
    if (app.phase == Phase::Choose && !app.relayUrl.empty()) clearRelay();  // the address is kept only while a Play is under way
    if (const d1ui::TermsAct termsAct = app.termsAct; termsAct != d1ui::TermsAct::None) {  // the terms screen: Accept, Don't accept, Close
        app.termsAct = d1ui::TermsAct::None;
        app.termsView = {};
        bool answered = false;
        if (termsAct == d1ui::TermsAct::Accept) answered = acceptTerms();  // not saved: the screen stays, with the message
        if (termsAct == d1ui::TermsAct::Decline) {
            declineTerms(false);
            answered = true;
        }
        if (termsAct == d1ui::TermsAct::Close) app.termsReadOnly = false;
        if (answered) {
            app.termsGate = false;
            if (app.playAfterTerms.set) {  // the Play that asked: either answer lets it go ahead
                const App::PlayAfterTerms go = app.playAfterTerms;
                app.playAfterTerms = {};
                start(go.session, go.activity);
            }
        }
        invalidate();
    }
    if (d1l_settings::takeTermsReadRequest()) {  // Settings > Tester terms > Read (with Accept when they are not accepted)
        app.termsGate = !app.termsAccepted && app.terms.valid();
        app.termsReadOnly = !app.termsGate;
        app.playAfterTerms = {};
        app.termsView = {};
        invalidate();
    }
    if (d1l_settings::takeTermsWithdrawRequest()) {  // Settings > Tester terms > Withdraw: asks first, naming the effect
        app.withdrawAsked = true;
        d1ui::modalShow("Withdraw from the tester terms?", std::string(d1l::kTermsWithdrawEffect) + ".", {{"Cancel", 1, true}, {"Withdraw", 3, false}});
        invalidate();
    }
    if (d1l_settings::takeRenameRequest()) {  // "Change name..." on Settings' Servers tab
        if (localServersActive()) {  // no account request of any kind while D1_LOCAL_RELAY_URL is in use
            d1ui::modalShow("Change name", "Not available while you play on your own local servers.", {{"OK", 1, true}});
            invalidate();
        } else if (!d1l_account::isOpen()) {
            app.accountForPlay = false;
            d1l_account::open(d1l_account::Mode::Rename, d1l_settings::guardianName());
            logEvent(L"dialog shown: Change your Guardian name");
            invalidate();
        }
    }
    if (d1l_account::takeForgot()) ShellExecuteW(nullptr, L"open", widen(d1l::kLoginWebsite).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (std::exchange(app.signOutAsked, false)) {
        loginRequest(d1l::LoginOp::SignOut);
        loginMessage("Asking the website\xE2\x80\xA6", {{"Close", 1, false}});
    }
    if (d1l_account::Submit sub; !d1l_account::takeSubmit(sub)) {
    } else if (sub.mode == d1l_account::Mode::SignIn) {
        loginRequest(sub.newAccount ? d1l::LoginOp::Create : d1l::LoginOp::SignIn, sub.name, std::move(sub.password));
        invalidate();
    } else {  // Create / Save name was pressed: the request is made off the UI thread
        app.pageRename = false;
        accountRequest(true, sub.name, sub.start);
        invalidate();
    }
    if (d1l_account::takeCancel()) {
        if (app.accountForPlay) cancelToHome();  // no Play
        invalidate();
    }
    if (const std::string server = d1l_settings::takeStartOverRequest(); !server.empty()) {  // Settings > Servers > "Start over": asks first
        app.startOverAsked = server;
        d1ui::modalShow("Start over on " + d1l::guardianWhere(server) + "?", d1l::guardianResetAsk(server),
                        {{"Keep my Guardian", 1, true}, {"Start over", 5, false}});
        invalidate();
    }
    if (app.retryPlayAsked) {  // "Retry" on the first-run name dialog
        app.retryPlayAsked = false;
        if (app.phase == Phase::Choose) start(app.session, app.activity);
        invalidate();
    }
    if (d1l_settings::takeSignInRequest()) signInNow(false);
    if (std::exchange(app.signInAsked, false)) signInNow(true);
    if (std::exchange(app.startNewAsked, false) && app.phase == Phase::Choose) {
        logEvent(L"Start new pressed: the next Play gets a new Guardian");
        if (d1_hosted::setKeyAside()) start(app.session, app.activity);
        invalidate();
    }
    if (app.openCrashReport) {  // "Send a crash report" on the failed-start dialog
        app.openCrashReport = false;
        d1l_wizard::sendReport(app.window, app.root, "crash");
        invalidate();
    }
    if (d1l_wizard::takePlayRequest()) {  // Setup is done (or the tester pressed Go to Play): Home, with Play ready
        if (d1l_wizard::isOpen()) d1l_wizard::requestClose(app.window);
        app.home.selected = 0;  // back to Play
        for (int i = 0; i < 5; ++i) app.home.grow[i] = i == app.home.selected ? 1.0f : 0.0f;
        app.home.focus = 0;  // the selected tile: Play
        app.home.focusVisible = true;
        invalidate();
    }
    if (app.closeAsked) {
        app.closeAsked = false;
        if (d1l_wizard::isOpen() && d1l_wizard::requestClose(app.window)) invalidate();
    }
    if (const d1ui::PickerAct pick = app.pickerPending; pick.kind != d1ui::PickerKind::None) {
        app.pickerPending = {};
        app.pickerOpen = false;
        if (pick.kind == d1ui::PickerKind::Play) {
            logEvent(L"Missions & strikes: Play pressed, activity " + std::to_wstring(pick.index));
            start(d1l::Session::Mission1, pick.index);
        }
        invalidate();
        return;
    }
    switch (act.kind) {
    case d1ui::HomeKind::PickActivity:
        app.pickerOpen = true;
        app.picker.selected = app.activityPick;
        app.picker.scroll = 0.0f;
        app.picker.reveal = true;
        break;
    case d1ui::HomeKind::Play:
        start(act.session);
        break;
    case d1ui::HomeKind::UseOurs: useServers(d1l::Servers::Hosted); break;
    case d1ui::HomeKind::UseThisPc: useServers(d1l::Servers::Local); break;
    case d1ui::HomeKind::OpenSetup: d1l_wizard::open(app.window, app.root, app.pwsh, false, act.step); break;
    case d1ui::HomeKind::BugReport: d1l_wizard::bugReport(app.window, app.root); break;
    case d1ui::HomeKind::SendReport: d1l_wizard::sendReport(app.window, app.root, "bug"); break;
    case d1ui::HomeKind::OpenSettings: openSettings(); break;
    case d1ui::HomeKind::KnownIssues:  // the project's page, in the default browser (a .md file has no reliable program to open it)
        ShellExecuteW(nullptr, L"open", L"https://github.com/p3n1cillin/project-tiger-source/blob/main/docs/KNOWN-ISSUES.md", nullptr, nullptr, SW_SHOWNORMAL);
        break;
    case d1ui::HomeKind::CheckUpdates:  // the same check as at the start, on the same screen; it comes back here when there is nothing newer
        if (!app.update || app.phase != Phase::Choose) return;
        logEvent(L"Check for updates pressed");
        app.phase = Phase::Updating;
        app.updateAsked = true;
        d1_update::start(*app.update);
        break;
    case d1ui::HomeKind::None: return;
    }
    invalidate();  // something was done: draw its result
}

bool inputMessage(UINT msg) {
    return (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || msg == WM_SETFOCUS ||
           msg == WM_KILLFOCUS || msg == WM_ACTIVATE || msg == WM_MOUSELEAVE || msg == WM_NCMOUSELEAVE || msg == WM_SIZE ||
           msg == WM_DPICHANGED || msg == WM_PAINT || msg == WM_IME_STARTCOMPOSITION || msg == WM_IME_ENDCOMPOSITION ||
           msg == WM_IME_COMPOSITION || msg == WM_INPUTLANGCHANGE || msg == WM_ENABLE || msg == WM_SHOWWINDOW;
}

LRESULT CALLBACK wndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT handled = 0;
    // A mouse button message asks for more frames: ImGui hands a press and its release to separate frames, and a click posted in one
    // burst (move, move, down, up) must not be left waiting in its input queue for the next message to flush it.
    if (inputMessage(msg)) invalidate(msg >= WM_LBUTTONDOWN && msg <= WM_MBUTTONDBLCLK ? 8 : 3);
    if (d1ui::gfxWndProc(w, msg, wp, lp, handled)) return handled;
    switch (msg) {
    case WM_COMMAND:  // the --orbit / --mission1 / --tower starts posted at launch
        if (LOWORD(wp) == kIdOrbit) start(d1l::Session::Orbit, cliActivity);
        if (LOWORD(wp) == kIdMission) start(d1l::Session::Mission1, cliActivity);
        if (LOWORD(wp) == kIdTower) start(d1l::Session::Tower, cliActivity);
        return 0;
    case WM_TIMER:
        tick();
        return 0;
    case kMsgCleaning:
        if (app.phase == Phase::Checking) setStatus(wp ? L"Removing old session folders\x2026" : L"Checking your files\x2026", describe(app.session));
        return 0;
    case kMsgChecked:
        checked();
        invalidate();
        return 0;
    case kMsgRelay:
        relayDone(static_cast<unsigned>(wp));
        invalidate();
        return 0;
    case kMsgSignIn: loginDone(static_cast<unsigned>(wp), static_cast<d1l::LoginOp>(lp)); return 0;
    case kMsgReset: {
        d1l::ResetResult r;
        {
            std::lock_guard<std::mutex> g(resetLock);
            r = std::move(resetReply);
        }
        if (!r.text.empty()) showReset(r);
        return 0;
    }
#ifdef D1L_WEBVIEW_UI
    case kMsgFriends: {
        std::vector<std::string> messages;
        {
            std::lock_guard<std::mutex> g(friendsLock);
            messages.swap(siteReplies);
        }
        if (app.webUi) for (const std::string& message : messages) app.webUi->postMessageJson(message);
        return 0;
    }
    case kMsgLanguages: {  // syncWebHome() sends the page the list
        std::lock_guard<std::mutex> g(languagesLock);
        languageScan = std::move(languagesReply);
        languageBusy = false;
        return 0;
    }
#endif
    case kMsgAccount:
        accountDone(static_cast<unsigned>(wp), lp != 0);
        invalidate();
        return 0;
    case d1l_wizard::kMsgReportSaved:
        d1l_wizard::onReportSaved();
        invalidate();
        return 0;
    case d1l_wizard::kMsgDone:
        d1l_wizard::onWorkerDone();
        if (const std::wstring found = d1l_wizard::pwshPath(); !found.empty()) app.pwsh = found;  // installed while Setup was open
        invalidate();
        return 0;
    case d1_upload::kMsgAutoSent:  // an automatic report was stored: a small note on the home screen, no dialog
        if (const std::string note = d1_upload::takeAutoSentNote(); !note.empty()) {
            app.reportNote = widen(note);
            app.reportNoteUntil = GetTickCount64() + 20000;
            logEvent(L"notice shown: " + app.reportNote);
        }
        invalidate();
        return 0;
    case d1_upload::kMsgNotice:  // the quiet retry of saved reports dropped some: say so once
        if (const std::string note = d1_upload::takeNotice(); !note.empty()) {
            logEvent(L"dialog shown: Saved reports (some saved reports were dropped)");
            d1ui::modalShow("Saved reports", note, {{"OK", 1, true}});
        }
        invalidate();
        return 0;
    case d1_update::kMsgUpdate: {
        const d1_update::State st = d1_update::state();
#ifdef D1L_WEBVIEW_UI
        postWebUiState();
#endif
        if (st.phase == d1_update::Phase::Done && app.phase == Phase::Updating) {
            enterNormalStart();
            if (std::exchange(app.updateAsked, false)) {
                app.reportNote = widen(st.said);
                app.reportNoteUntil = GetTickCount64() + 15000;
            }
        } else if (st.phase == d1_update::Phase::Restarting) {
            app.updatingRestart = true;
            PostMessageW(w, WM_CLOSE, 0, 0);
        }
        invalidate();
        return 0;
    }
    case d1l_wizard::kMsgSummary:
        // The first start, with no usable game dump: open Setup and look for it, so the tester has one obvious next step.
        if (app.phase == Phase::Choose && !d1l_wizard::isOpen() && d1l_wizard::testerMode()) {
            if (const d1l::NextStep step = d1l_wizard::takeFirstRunStep(); step != d1l::NextStep::None) {
                d1l_wizard::open(app.window, app.root, app.pwsh, false, step);
            }
        }
        invalidate();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(w, &ps);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            d1ui::gfxResize(LOWORD(lp), HIWORD(lp));
#ifdef D1L_WEBVIEW_UI
            if (app.webUi) {
                RECT bounds{};
                GetClientRect(w, &bounds);
                app.webUi->resize(bounds);
            }
#endif
        }
        return 0;
    case WM_GETMINMAXINFO: {  // 960 x 600 client at least, whatever the monitor's scale
        const UINT dpi = GetDpiForWindow(w);
        RECT r{0, 0, MulDiv(960, static_cast<int>(dpi), 96), MulDiv(600, static_cast<int>(dpi), 96)};
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
        LONG minW = r.right - r.left, minH = r.bottom - r.top;
        MONITORINFO mi{sizeof mi};
        if (GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi)) {  // never larger than the screen's work area
            minW = std::min(minW, mi.rcWork.right - mi.rcWork.left);
            minH = std::min(minH, mi.rcWork.bottom - mi.rcWork.top);
        }
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {minW, minH};
        return 0;
    }
    case WM_DPICHANGED: {
        const RECT* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_QUERYENDSESSION:
        return TRUE;  // allowed; the job is stopped and the emulator's files restored when the session really ends
    case WM_ENDSESSION:
        if (wp) {
            KillTimer(w, kTimer);
            stopEverything();
        }
        return 0;
    case WM_CLOSE: {
        if (!d1_update::closeAllowed() && !d1ui::gfxFailed()) {
            logEvent(L"Close refused: an update is swapping files");
            invalidate();
            return 0;
        }
        // A Setup step in progress is never abandoned: the same refusal as the Setup screen's own Close.
        if (d1l_wizard::busy() && !d1ui::gfxFailed()) {  // (no graphics left: close anyway; the kill-on-close jobs end the step)
            d1l_wizard::requestClose(w);
            invalidate();
            return 0;
        }
        const Phase closingPhase = app.phase;
        if (app.updatingRestart) {
            logEvent(L"Close: exiting for the updated launcher");
        } else {
            logEvent(std::wstring(L"Close: the window was asked to close (screen: ") + phaseName(closingPhase) + L")");
            if (closingPhase != Phase::Choose && d1_report::sessionFacts().lastOutcome != "cancelled by the player") {
                setOutcome(L"the launcher was closed by the player while a session was under way");
            }
        }
        KillTimer(w, kTimer);
        stopEverything();
        if (!app.updatingRestart && (closingPhase == Phase::Starting || closingPhase == Phase::Playing)) {
            maybeAutoReport("log", closingPhase == Phase::Starting ? "cancelled while starting" : "closed while playing", true);
        }
        DestroyWindow(w);
        return 0;
    }
    case WM_DESTROY:
        removeNoticeFile();
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(w, msg, wp, lp);
    }
}

// --- --dry-run: print, start nothing -------------------------------------------------------------------

void emit(const std::string& text) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!h || h == INVALID_HANDLE_VALUE) {
        AttachConsole(ATTACH_PARENT_PROCESS);
        h = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }
    if (!h || h == INVALID_HANDLE_VALUE) return;
    DWORD mode = 0;
    DWORD done = 0;
    if (GetConsoleMode(h, &mode)) {
        const std::wstring w = widen(text);
        WriteConsoleW(h, w.data(), static_cast<DWORD>(w.size()), &done, nullptr);
    } else {
        WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &done, nullptr);
    }
}

int dryRun(const std::vector<d1l::Session>& sessions) {
    std::string out = "Destiny.exe --dry-run: nothing is started, written or changed.\n";
    out += "repository:        " + (app.root.empty() ? std::string("<not found: Destiny.exe must sit inside the repository>") : narrow(app.root)) + "\n";
    out += "PowerShell:        " + (app.pwsh.empty() ? std::string("<pwsh.exe not found: install PowerShell 7>") : narrow(app.pwsh)) + "\n";
    out += "settings file:     " + narrow(settingsFile()) + (exists(settingsFile()) ? "" : "  (not written yet: the profile's own values)") + "\n";
    out += "start log:         " + narrow(logFile()) + "\n";
    out += "job object:        every process the command starts is put in one job, killed when the game window closes\n";
    {   // the tester terms: read only (nothing is written)
        const bool tester = d1l_wizard::testerMode();
        app.terms = d1l::parseTerms(app.root.empty() ? std::string() : readFile(app.root + kTermsRel));
        const d1l::TermsDecision decision = d1l::termsDecision(readFile(stateFile()), app.terms);
        app.termsAccepted = decision == d1l::TermsDecision::Accepted;
        out += "tester terms:     ";
        if (!tester) out += "not a tester release: no gate, no play trace unless a D1_PLAYTRACE setting asks\n";
        else if (!app.terms.valid()) out += "tools\\launcher\\terms.txt is missing or has no version: no play trace, no automatic reports (Play is not locked)\n";
        else if (decision == d1l::TermsDecision::Declined) out += "version " + app.terms.version + " not accepted (declined): Play is not locked; no play trace, no automatic reports\n";
        else if (!app.termsAccepted) out += "version " + app.terms.version + " not answered yet: the first Play shows the terms; until then no play trace, no automatic reports\n";
        else out += "version " + app.terms.version + " accepted: every session gets -PlayTrace (D1_PLAYTRACE=<run folder>\\playtrace.txt), automatic reports (with the trace) are on\n";
    }
    if (app.root.empty()) {
        emit(out);
        return 1;
    }
    {
        // The emulator's config.json: edited only when its D1Video size differs from the chosen one, and put back byte for byte afterwards.
        std::vector<std::string> warnings;
        const d1l::LauncherSettings v = d1l::settingsFromKnobs(d1l::parseKnobs(readFile(settingsFile()), &warnings));
        for (const std::string& w : warnings) out += "settings warning:  " + w + "\n";
        out += "emulator config:   would set D1Video " + std::to_string(v.width) + "x" + std::to_string(v.height) +
               " in <emulator>\\user\\config.json for the session only if the file holds another size (none saved counts as 1920x1080), after saving the "
               "original bytes (length and hash recorded) beside it; the original is put back (verified) when the game closes, on cancel or error, or at "
               "the next start if the launcher was killed\n";
        const std::wstring appdata = d1lw::envVar(L"APPDATA");
        const bool ownBindings = v.pcLayout && !appdata.empty() && exists(d1l::userFolder(appdata) + L"\\input\\d1-pc.ini");
        out += ownBindings ? "emulator input:    would copy your key bindings (%APPDATA%\\ProjectTiger\\input) into <emulator>\\user\\input_config for the "
                             "session only, and put the originals back at its end\n"
                           : "emulator input:    user\\input_config is not touched (no key bindings of your own)\n";
    }
    {   // A mixed install: the emulator or relay from another release than this launcher (resolved as a start resolves them).
        d1_diag::Inputs mix;
        mix.release = app.root;
        mix.checkEmulator = app.emulatorDir;
        mix.pwsh = app.pwsh;
        const std::vector<std::string> lines = d1_diag::releaseCheck(mix);
        if (lines.empty()) out += "release folders:   not checked (this is not a tester release)\n";
        for (const std::string& l : lines) out += (l.rfind("WARNING: ", 0) == 0 ? "release warning:   " + l.substr(9) : "release folders:   " + l) + "\n";
    }
    for (const d1l::Session s : sessions) {
        const d1l::Command cmd = commandFor(s, false);
        out += std::string("\n== ") + d1l::sessionId(s) + " ==\n";
        out += "launcher runs (hidden, working directory = the repository):\n  " + cmd.line() + "\n";
        if (!app.pwsh.empty()) {
            // The script's own -DryRun says what it would run in turn (the lab scripts' command lines).
            std::string text;
            DWORD code = 0;
            const d1l::Command dry = commandFor(s, true);
            if (d1lw::runCapture(widen(dry.line()), app.root, 240000, text, code)) {
                out += "which, in turn, would run (" + dry.line() + "):\n";
                std::string line;
                for (const char c : text) {
                    if (c == '\n') {
                        out += "  " + line + "\n";
                        line.clear();
                    } else if (c != '\r') {
                        line.push_back(c);
                    }
                }
                if (!line.empty()) out += "  " + line + "\n";
            } else {
                out += "  (the script's own dry run did not finish)\n" + text;
            }
        }
    }
    emit(out);
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);  // before any window exists
    app.root = findRoot();
    app.pwsh = d1lw::findPwsh();

    // Arguments.
    bool wantDry = false;
    d1snap::Options snapshot;
    bool wantSnapshot = false, badSnapshotArgs = false;
    std::vector<d1l::Session> picked;
    int autostart = 0;
    bool badActivityArg = false;  // --activity without a positive number
    int argc = 0;
    std::vector<std::string> rawArgs;  // for the timeline, through d1l::safeLaunchArgs (nothing unknown is copied)
    std::wstring reportFile;           // --report <file>: write the bug report there and exit (starts nothing)
    if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i < argc; ++i) {
            rawArgs.push_back(narrow(argv[i]));
            if (_wcsicmp(argv[i], L"--report") == 0 && i + 1 < argc) reportFile = argv[i + 1];
            if (_wcsicmp(argv[i], L"--dry-run") == 0) wantDry = true;
            if (_wcsicmp(argv[i], L"--snapshot") == 0 && i + 1 < argc) { wantSnapshot = true; snapshot.outDir = argv[++i]; }
            if (_wcsicmp(argv[i], L"--terms") == 0 && i + 1 < argc) snapshot.termsFile = argv[++i];
            if (_wcsicmp(argv[i], L"--size") == 0 && i + 1 < argc) badSnapshotArgs |= !d1snap::parseSizes(argv[++i], snapshot.sizes);
            if (_wcsicmp(argv[i], L"--scale") == 0 && i + 1 < argc) {
                snapshot.scale = static_cast<float>(_wtof(argv[++i]));
                badSnapshotArgs |= snapshot.scale < 0.5f || snapshot.scale > 4.0f;
            }
            if (_wcsicmp(argv[i], L"--orbit") == 0) { picked.push_back(d1l::Session::Orbit); autostart = kIdOrbit; }
            if (_wcsicmp(argv[i], L"--mission1") == 0) { picked.push_back(d1l::Session::Mission1); autostart = kIdMission; }
            if (_wcsicmp(argv[i], L"--tower") == 0) { picked.push_back(d1l::Session::Tower); autostart = kIdTower; }
            if (_wcsicmp(argv[i], L"--activity") == 0) {  // digits only: "168abc" and a missing value are usage errors
                int n = 0;
                if (i + 1 < argc && d1l::parseActivityIndex(narrow(argv[i + 1]), n)) cliActivity = n;
                else badActivityArg = true;
                if (i + 1 < argc) ++i;
            }
        }
        LocalFree(argv);
    }
    if (cliActivity > 0 && picked.empty()) { picked.push_back(d1l::Session::Mission1); autostart = kIdMission; }  // --activity alone: Mission 1 with it
    if (badActivityArg) {
        emit("usage: Destiny.exe --activity <index> [--mission1]   (the index is a positive number from tools/launcher/activities.tsv)\n");
        return 2;
    }
    app.activity = cliActivity;  // a --dry-run shows the start with it; a real start sets it again in start()
    d1l::Version updatedFrom;
    const bool hadUpdatedFrom = d1l::updatedFromArg(rawArgs, updatedFrom);
    if (wantSnapshot) {  // draws every screen from sample data into PNG files and exits; starts and changes nothing
        std::string log;
        const int code = badSnapshotArgs ? 2 : d1snap::run(instance, snapshot, log);
        if (code == 2) log = "usage: Destiny.exe --snapshot <folder> [--size WxH[,WxH...]] [--scale 1.0|1.5]\n";
        emit(log);
        return code;
    }
    if (wantDry) {
        if (picked.empty()) picked = {d1l::Session::Orbit, d1l::Session::Mission1, d1l::Session::Tower};
        return dryRun(picked);
    }
    if (!reportFile.empty()) {  // the same files as "Save bug report", to a file of the caller's choice; nothing is started or sent
        if (app.root.empty()) {
            emit("Destiny.exe --report: the repository was not found (Destiny.exe must sit inside it, or set D1_REPO).\n");
            return 1;
        }
        d1l_wizard::setReleaseLabel(releaseLabel());
        app.terms = d1l::parseTerms(readFile(app.root + kTermsRel));  // the play trace goes in the file only while the terms are accepted
        d1_report::setIncludePlayTrace(d1l::playTraceOn(d1l_wizard::testerMode(), d1l::termsAccepted(readFile(stateFile()), app.terms)));
        const std::wstring problem = d1l_wizard::bugReportTo(app.root, reportFile);
        emit(problem.empty() ? "report written: " + narrow(reportFile) + "\n" : narrow(problem) + "\n");
        return problem.empty() ? 0 : 1;
    }

    // One launcher at a time.
    // The second name is the one launchers up to 0.1.39 take: an old copy and this one must not run together either.
    HANDLE locks[2] = {};
    const wchar_t* const lockNames[2] = {L"Local\\ProjectTigerLauncher", L"Local\\D1ReimaginedDestinyLauncher"};
    bool alreadyRunning = false;
    for (int i = 0; i < 2 && !alreadyRunning; ++i) {
        locks[i] = CreateMutexW(nullptr, TRUE, lockNames[i]);
        alreadyRunning = GetLastError() == ERROR_ALREADY_EXISTS;
        if (alreadyRunning && hadUpdatedFrom && locks[i]) {
            const DWORD waited = WaitForSingleObject(locks[i], 8000);
            if (waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED) alreadyRunning = false;
        }
    }
    if (alreadyRunning) {
        for (HANDLE lock : locks) if (lock) CloseHandle(lock);
        MessageBoxW(nullptr, L"Destiny is already starting or running.", kTitle, MB_OK | MB_ICONINFORMATION);
        return 1;
    }
    // The data folders' old names (d1l/folders.h): moved here, before anything is opened in them. Logged once both are done.
    const wchar_t* const movedVars[2] = {L"APPDATA", L"LOCALAPPDATA"};
    d1l::FolderMove moved[2] = {};
    for (int i = 0; i < 2; ++i) moved[i] = d1l::moveOldFolder(d1lw::envVar(movedVars[i]));
    const std::wstring installRoot = d1lw::ownExeDir();
    if (!hadUpdatedFrom && !installRoot.empty()) {
        d1_update::recoverInterruptedSwap(installRoot, logEvent);
        if (app.root.empty()) app.root = findRoot();
    }
    if (app.root.empty()) {
        MessageBoxW(nullptr,
                    L"Destiny.exe must stay inside the Project Tiger repository (it looks for tools\\launcher\\Start-D1Session.ps1 "
                    L"in the folders above it), or set D1_REPO to the repository.",
                    L"Destiny could not start", MB_OK | MB_ICONERROR);
        return 1;
    }
    app.logPath = logFile();
    logEvent(L"launcher start: version " + widen(kVersionMarker + 12) + L", repository " + app.root + L", arguments: " + widen(d1l::safeLaunchArgs(rawArgs)));
    for (int i = 0; i < 2; ++i) {
        const wchar_t* what = nullptr;
        switch (moved[i]) {
        case d1l::FolderMove::Nothing: continue;
        case d1l::FolderMove::Linked: what = L"left a link at d1reimagined to ProjectTiger"; break;
        case d1l::FolderMove::NewUnusable: what = L"ProjectTiger is not a folder that can be opened, so d1reimagined stays in use"; break;
        case d1l::FolderMove::Moved: what = L"moved d1reimagined to ProjectTiger and left a link at the old name"; break;
        case d1l::FolderMove::KeptOld: what = L"d1reimagined could not be moved, so it stays in use (tried again at the next start)"; break;
        case d1l::FolderMove::MovedNoLink: what = L"moved d1reimagined to ProjectTiger; no link could be left at the old name"; break;
        case d1l::FolderMove::BothExist: what = L"both d1reimagined and ProjectTiger exist: ProjectTiger is used, the other is left as it is"; break;
        }
        logEvent(L"data folder in %" + std::wstring(movedVars[i]) + L"%: " + what);
    }
    if (d1lw::bundledPwshPathFailed()) logEvent(L"the bundled PowerShell folder could not be put first on PATH; children may not find pwsh by name");

    WNDCLASSW wc{};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;  // every pixel is drawn by Direct3D
    wc.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    HICON smallIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    RegisterClassW(&wc);

    // 1280 x 720 client at this monitor's scale, kept inside the work area.
    const UINT dpi = GetDpiForSystem();
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    RECT frame{0, 0, MulDiv(1280, static_cast<int>(dpi), 96), MulDiv(720, static_cast<int>(dpi), 96)};
    AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    int width = frame.right - frame.left, height = frame.bottom - frame.top;
    width = std::min<int>(width, work.right - work.left);
    height = std::min<int>(height, work.bottom - work.top);
    const int x = work.left + (work.right - work.left - width) / 2, y = work.top + (work.bottom - work.top - height) / 2;
    app.window = CreateWindowExW(0, kClass, kTitle, WS_OVERLAPPEDWINDOW, x, y, width, height, nullptr, nullptr, instance, nullptr);
    if (smallIcon) SendMessageW(app.window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon));
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(app.window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);  // the folder pickers
    const d1ui::GfxInit gfx = d1ui::gfxInit(app.window);
    if (gfx != d1ui::GfxInit::Ok) {
        logEvent(gfx == d1ui::GfxInit::NoFonts ? L"dialog shown: Destiny could not start (the built-in fonts could not be loaded)"
                                               : L"dialog shown: Destiny could not start (Direct3D 11 could not be started on this PC)");
        MessageBoxW(nullptr,
                    gfx == d1ui::GfxInit::NoFonts ? L"Destiny could not load its built-in fonts. This copy of Destiny.exe is damaged: download the release again."
                                                  : L"Destiny needs Direct3D 11 to draw its window, and it could not be started on this PC (neither a graphics card nor the software renderer).",
                    L"Destiny could not start", MB_OK | MB_ICONERROR);
        d1ui::gfxShutdown();
        return 1;
    }
    app.releaseLabel = releaseLabel();
    d1l_wizard::setReleaseLabel(app.releaseLabel);
    logEvent(L"release: " + widen(app.releaseLabel) + (d1l_wizard::testerMode() ? L" (tester release)" : L" (developer checkout)") + L", window ready, " +
             (d1_hosted::servers(d1l_wizard::testerMode()) == d1l::Servers::Hosted ? L"servers: ours" : L"servers: This PC"));
    if (d1_hosted::underWine()) logEvent(L"Wine detected");
    loadActivities();
    startMissionStatusFetch();
    startNoticePoll();
    startInfoPoll();
    loadWhatWorks();
    loadTerms();
    selectLastSessionTile();
    loadDiscordState();
    d1l_wizard::reloadServers();  // launcher.env D1_SERVERS and the key file, once
    ShowWindow(app.window, SW_SHOW);
    d1_upload::setLocalServersProbe(&localServersActive);
    d1_upload::startQuietRetry(app.window);  // reports the player chose to "Send later", tried again once per start

    d1l::Version installedVer;
    const bool hasInstalled =
        d1l_wizard::testerMode() && !installRoot.empty() && d1l::installedVersion(readFile(installRoot + L"\\RELEASE.txt"), installedVer);
    if (hasInstalled && hadUpdatedFrom) {
        logEvent(L"update: now running " + widen(d1l::versionText(installedVer)) + L" (updated from " +
                 widen(d1l::versionText(updatedFrom)) + L")");
        std::thread([installRoot]() { d1_update::removeAfterUpdate(installRoot, logEvent); }).detach();
        app.deferredAutostart = autostart;
        enterNormalStart();
    } else if (hasInstalled) {
        app.phase = Phase::Updating;
        app.deferredAutostart = autostart;
#ifdef D1L_WEBVIEW_UI
        showWebUiUpdate(instance);
#endif
        d1_update::start({app.window, installRoot, installedVer, rawArgs, logEvent});
    } else {
        app.deferredAutostart = autostart;
        enterNormalStart();
    }

    // While the launcher runs, a newer release is downloaded and verified into update-staging (never into the install); the next start applies it.
    if (hasInstalled) {
        app.update = d1_update::Config{app.window, installRoot, installedVer, {}, logEvent};  // without this run's arguments: they were for its own start
        d1_update::startBackground({app.window, installRoot, installedVer, rawArgs, logEvent});
    }

    // Render on input, on the timer's changes and once a minute (the clock); about 30 frames a second while something moves.
    bool quit = false;
    ULONGLONG lastRender = 0;
    while (!quit) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quit = true;
                break;
            }
            if (d1l_settings::preTranslate(msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (quit || !app.window) break;
#ifdef D1L_WEBVIEW_UI
        syncWebHome();
#endif
        const bool settingsOpen = d1l_settings::isOpen();
        if (app.wasSettingsOpen && !settingsOpen) {
            syncAutoReportsSwitch();
            loadDiscordState();  // the Settings window may have changed D1_DISCORD
            // ... or D1_SERVERS: the list of checks differs between the two, so check again when it changed.
            const bool wasHosted = d1l_wizard::hostedServers();
            d1l_wizard::reloadServers();
            if (d1l_wizard::testerMode() && wasHosted != d1l_wizard::hostedServers()) d1l_wizard::startBackgroundCheck(app.window, app.root, app.pwsh);
            invalidate();
        }
        app.wasSettingsOpen = settingsOpen;
        SYSTEMTIME t;
        GetLocalTime(&t);
        const bool minuteChanged = app.lastMinute != t.wHour * 60 + t.wMinute;
        const ULONGLONG now = GetTickCount64();
        const bool visible = IsWindowVisible(app.window) && !IsIconic(app.window);
        if (!visible) {  // minimised or hidden: draw nothing and wake only for messages
            app.redraw = 0;
            app.animating = false;
        }
        const bool wanted = app.redraw > 0 || app.animating || minuteChanged;
        if (visible && wanted && (app.redraw > 0 || minuteChanged || now - lastRender >= 33)) {
            renderFrame();
            lastRender = GetTickCount64();
            if (app.redraw > 0) --app.redraw;
            runPending();
            if (!app.window) break;
        }
        DWORD wait = visible ? 1000 : INFINITE;  // idle: wake for the clock (not while hidden)
        if (app.redraw > 0 || app.animating) wait = 8;
        if (app.animating && app.redraw == 0) {
            const ULONGLONG since = GetTickCount64() - lastRender;
            wait = since >= 33 ? 1 : static_cast<DWORD>(33 - since);
            if (ImGui::GetIO().WantTextInput && wait < 200) wait = 200;
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, wait, QS_ALLINPUT);
    }
    stopEverything();  // the session job and the emulator's files first: never dependent on graphics teardown
    d1_upload::waitForAutoSubmit(5000);
    // An in-game report still sending was queued first: a cut-off one is retried at the next start.
    const bool inGameStillSending = d1_ingame::shutdown(5000);
#ifdef D1L_WEBVIEW_UI
    app.webUi.reset();
#endif
    d1ui::gfxShutdown();
    for (HANDLE lock : locks) if (lock) CloseHandle(lock);
    // A detached report worker would otherwise run on while static objects it uses are destroyed after return.
    if (inGameStillSending) TerminateProcess(GetCurrentProcess(), static_cast<UINT>(app.exitCode));
    return app.exitCode;
}
