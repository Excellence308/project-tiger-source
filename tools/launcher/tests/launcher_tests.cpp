// SPDX-FileCopyrightText: Copyright 2026 xpbeats00-sudo (Platinum Banner)
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Unit tests for the launcher's portable core (no game files, no Windows calls). Run: build.ps1 -Test
#include <cstdio>
#include <cstdlib>
#include <string>

#include "d1l/bindings.h"
#include "d1l/hosted.h"
#include "d1l/json.h"
#include "d1l/pwsh_path.h"
#include "d1l/session.h"

namespace {
int failures = 0;
void expect(bool ok, const char* what, int line) {
    if (!ok) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
        ++failures;
    }
}
#define EXPECT(cond) expect((cond), #cond, __LINE__)
}  // namespace

int main() {
    using namespace d1l;

    // quoteArg follows CommandLineToArgvW.
    EXPECT(quoteArg("plain") == "plain");
    EXPECT(quoteArg("a b") == "\"a b\"");
    EXPECT(quoteArg("") == "\"\"");
    EXPECT(quoteArg("say \"hi\"") == "\"say \\\"hi\\\"\"");
    EXPECT(quoteArg("dir with space\\") == "\"dir with space\\\\\"");

    // lastLines drops blank lines and terminal colour codes.
    EXPECT(lastLines("a\n\n\x1b[31mred\x1b[0m\r\nb\n", 2) == "red\nb");
    EXPECT(lastLines("", 3).empty());

    // The run folder named in the start log, and the could-not-start text with a refusal first.
    EXPECT(runFolderFromLog("x\n2026-12-03T10:00:00Z run folder: C:\\runs\\a b\\play-1 (manifest.json, boot\\)\r\ny\n") == "C:\\runs\\a b\\play-1");
    EXPECT(runFolderFromLog("run folder: one (manifest.json)\nrun folder: two\n") == "two");
    EXPECT(runFolderFromLog("nothing here\n").empty());
    EXPECT(scriptsNote("a\r\nMission scripts: off for this session. No Python found.\r\nb\r\n") == "Mission scripts: off for this session. No Python found.");
    EXPECT(scriptsNote("Mission scripts: off for this session.") == "Mission scripts: off for this session.");
    EXPECT(scriptsNote("Mission scripts: on\n").empty());
    EXPECT(scriptsNote("Patrols: their beacons come.\r\nMission scripts: off for this session.\r\n") == "Mission scripts: off for this session.  Patrols: their beacons come.");
    EXPECT(awaitingBootReport(true, false, 0));
    EXPECT(awaitingBootReport(false, true, 29999));
    EXPECT(!awaitingBootReport(false, false, 500));
    EXPECT(!awaitingBootReport(true, true, 30000));
    // anchored at the line's start (after the lab script's ISO timestamp): the key in the middle of a line is not a run folder
    EXPECT(runFolderFromLog("2026-12-03T10:00:00.1234567Z run folder: C:\\r\\one (manifest.json)\n") == "C:\\r\\one");
    EXPECT(runFolderFromLog("log: run folder: C:\\evil\nsee run folder: D:\\evil2\n").empty());
    EXPECT(runFolderFromLog("  run folder: C:\\r\\two (manifest.json)\nthe run folder: C:\\evil\n") == "C:\\r\\two");
    EXPECT(runFolderFromLog("2026-12-03T10:00:00Z nothing run folder: C:\\evil\n").empty());
    // The mission1 start says its folder at once, then the contained boot's own folder; the last line wins. A path with " (x86)" in it
    // is kept whole: only " (manifest.json" ends the folder.
    {
        const std::string m1 =
            "run folder: C:\\stage\\play-1 (manifest.json is not written here; launcher.log of this start)\r\n"
            "activity host ready\r\n"
            "run folder: C:\\stage\\contained-boot\\20261207-010203-play-1 (manifest.json is not copied; the servers' logs)\r\n";
        EXPECT(runFolderFromLog(m1) == "C:\\stage\\contained-boot\\20261207-010203-play-1");
        EXPECT(runFolderFromLog(m1.substr(0, m1.find("activity"))) == "C:\\stage\\play-1");
        EXPECT(runFolderFromLog("run folder: C:\\Program Files (x86)\\d1\\run (manifest.json is not written here)\n") == "C:\\Program Files (x86)\\d1\\run");
    }

    // Rotation and the report's choice of log: the current start log wins; when it names no folder (or a gone one) the previous log's
    // is used and the report says so. A log is kept as the previous one only when it names a run folder.
    {
        const auto all = [](const std::string&) { return true; };
        const auto only = [](const std::string& keep) { return [keep](const std::string& f) { return f == keep; }; };
        const std::string cur = "run folder: C:\\r\\now (manifest.json)\n", prev = "run folder: C:\\r\\before (manifest.json)\n";
        EXPECT(chooseRunFolder(cur, prev, all).folder == "C:\\r\\now" && !chooseRunFolder(cur, prev, all).fromPrevious);
        EXPECT(chooseRunFolder("launch failed early\n", prev, all).folder == "C:\\r\\before");
        EXPECT(chooseRunFolder("launch failed early\n", prev, all).fromPrevious);
        EXPECT(chooseRunFolder("", prev, all).fromPrevious);
        EXPECT(chooseRunFolder(cur, prev, only("C:\\r\\before")).folder == "C:\\r\\before");  // the current one is gone
        EXPECT(chooseRunFolder(cur, prev, only("C:\\r\\before")).fromPrevious);
        EXPECT(chooseRunFolder("nothing\n", "nothing either\n", all).folder.empty());
        EXPECT(chooseRunFolder(cur, "", only("C:\\elsewhere")).folder.empty());
        // A Play that fails preflight leaves the last start log alone. A caller requiring a
        // folder created during this Play rejects both the stale current log and any fallback.
        EXPECT(chooseRunFolder(cur, "", only("C:\\r\\new-attempt")).folder.empty());
        EXPECT(runFolderNote(true).find("previous start log") != std::string::npos);
        EXPECT(runFolderNote(false).find("previous") == std::string::npos);
        EXPECT(keepAsPreviousLog(cur));
        EXPECT(!keepAsPreviousLog("launch\nThe start was refused\n"));  // a start that got nowhere does not push the last run out
        EXPECT(!keepAsPreviousLog(""));
        // Where a hosted run's session id is: beside the logs (mission1's boot folder) or in boot\ (orbit and tower).
        const std::vector<std::string>& rs = relaySessionFiles();
        EXPECT(rs.size() == 2 && rs[0] == "relay-session.txt" && rs[1] == "boot/relay-session.txt");
        // The relay session of the current run is the report's; one found through the previous log is only a note.
        EXPECT(chooseRelaySession(false, "s-1").meta == "s-1" && chooseRelaySession(false, "s-1").note.empty());
        EXPECT(chooseRelaySession(true, "s-1").meta.empty());
        EXPECT(chooseRelaySession(true, "s-1").note.find("previous run") != std::string::npos &&
               chooseRelaySession(true, "s-1").note.find("s-1") != std::string::npos);
        EXPECT(chooseRelaySession(true, "").meta.empty() && chooseRelaySession(true, "").note.empty());
        EXPECT(chooseRelaySession(false, "").meta.empty() && chooseRelaySession(false, "").note.empty());
        // Good run A, a start B that fails at once, then start C: the log of A is still the previous one.
        std::string prevLog, log = "launch\nrun folder: C:\\r\\a (manifest.json)\n";  // start A
        for (const char* next : {"launch\nREFUSED: x\n", "launch\n"}) {                // B, then C begins
            if (keepAsPreviousLog(log)) prevLog = log;
            log = next;
        }
        EXPECT(runFolderFromLog(prevLog) == "C:\\r\\a");
    }
    // Which shadPS4 is the session's: in the job; or outside it with this emulator's own path and a later start. Never by name alone.
    {
        const std::wstring exe = L"D:\\Emu\\shadPS4.exe";
        EXPECT(isSessionEmulator(true, L"", L"", 0, 500));                                   // in the job: yes, whatever else
        EXPECT(isSessionEmulator(false, L"D:\\Emu\\shadPS4.exe", exe, 600, 500));            // outside, same path, started later
        EXPECT(isSessionEmulator(false, L"d:/emu/SHADPS4.EXE", exe, 600, 500));              // slash style and case do not matter
        EXPECT(!isSessionEmulator(false, L"E:\\Other\\shadPS4.exe", exe, 600, 500));         // another shadPS4: wrong path
        EXPECT(!isSessionEmulator(false, L"D:\\Emu\\shadPS4.exe", exe, 400, 500));           // older than the session
        EXPECT(!isSessionEmulator(false, L"D:\\Emu\\shadPS4.exe", exe, 500, 500));           // not later
        EXPECT(!isSessionEmulator(false, L"", exe, 600, 500));                               // path unknown
        EXPECT(!isSessionEmulator(false, L"D:\\Emu\\shadPS4.exe", L"", 600, 500));           // no configured emulator
        EXPECT(!isSessionEmulator(false, L"D:\\Emu\\shadPS4.exe", exe, 0, 500));             // start time unknown
        EXPECT(!isSessionEmulator(false, L"D:\\Emu\\shadPS4.exe.bak", exe, 600, 500));
    }
    {
        const std::string t = startFailureText("Refusing launch: network\r\n", "ignored", "started: x", "L.log", true);
        EXPECT(t.rfind("The start was refused:\n\nRefusing launch: network", 0) == 0);
        EXPECT(t.find("The Setup window opens next") != std::string::npos && t.find("The Setup window opens next") < t.find("The game did not start."));
        EXPECT(t.find("ignored") == std::string::npos && t.find("started: x") != std::string::npos && t.find("Full log: L.log") != std::string::npos);
        EXPECT(startFailureText("Refusing: Windows would not start d1-responder.exe (Windows error 5): x\r\n", "", "tail", "L.log", true).find("Setup") == std::string::npos);  // Setup can't fix that and doesn't open
        const std::string lab = startFailureText("", "\x1b[31mboot died\x1b[0m\n", "tail", "L.log", false);
        EXPECT(lab.rfind("The start was refused:\n\nboot died", 0) == 0 && lab.find("Setup") == std::string::npos);
        EXPECT(startFailureText("", "", "tail", "L.log", true) == "The game did not start.\n\ntail\n\nFull log: L.log");
    }

    // The session commands: every session, the script's own -Session values, dry run and settings.
    const Command orbit = sessionCommand(Session::Orbit, "pwsh.exe", "repo/Start-D1Session.ps1", "play-1", "", false);
    EXPECT(orbit.line() == "pwsh.exe -NoProfile -ExecutionPolicy Bypass -File repo/Start-D1Session.ps1 -Session orbit -Name play-1");
    const Command tower = sessionCommand(Session::Tower, "pwsh.exe", "s.ps1", "n", "my dir/launcher.env", true);
    EXPECT(tower.line() == "pwsh.exe -NoProfile -ExecutionPolicy Bypass -File s.ps1 -Session tower -Name n -Settings \"my dir/launcher.env\" -DryRun");
    EXPECT(std::string(sessionId(Session::Mission1)) == "mission1");
    // Play together: only the Orbit session becomes "together"; off, every command is as it was.
    EXPECT(sessionCommand(Session::Orbit, "pwsh.exe", "s.ps1", "n", "", false, 0, false, 0, true).line() ==
           "pwsh.exe -NoProfile -ExecutionPolicy Bypass -File s.ps1 -Session together -Name n");
    EXPECT(sessionCommand(Session::Tower, "pwsh.exe", "s.ps1", "n", "", false, 0, false, 0, true).line() == sessionCommand(Session::Tower, "pwsh.exe", "s.ps1", "n", "", false).line());
    EXPECT(sessionCommand(Session::Orbit, "pwsh.exe", "s.ps1", "n", "", false, 0, false, 0, false).line() == sessionCommand(Session::Orbit, "pwsh.exe", "s.ps1", "n", "", false).line());
    EXPECT(runName(2026, 12, 3, 4, 5, 6) == "play-20261203-040506");

    // The settings file.
    const auto knobs = parseKnobs("# c\nD1_FPS=120\n\nD1_PC_LAYOUT=\nnot a knob\nD1_X = 2 \nlower_case=1\n");
    EXPECT(knobs.size() == 3);
    EXPECT(knobs.at("D1_FPS") == "120" && knobs.at("D1_PC_LAYOUT").empty() && knobs.at("D1_X") == "2");
    EXPECT(parseKnobs(writeKnobs(knobs)) == knobs);
    EXPECT(parseKnobs("D1_LAST=1").at("D1_LAST") == "1");  // no trailing newline
    // Keys the session scripts read but the Settings window does not edit (hosted servers) survive a save.
    const auto hosted = parseKnobs("D1_SERVERS=hosted\nD1_RELAY_URL=wss://relay.example/ws\n");
    EXPECT(hosted.size() == 2 && parseKnobs(writeKnobs(hosted)) == hosted);

    // The settings file is read tolerantly: a BOM, blanks around key and value, bad lines and out-of-range numbers.
    {
        std::vector<std::string> warnings;
        const auto t = parseKnobs("\xEF\xBB\xBF  D1_FPS \t=  60  \r\nD1_FPS_FLOOR = 5\r\nD1_LAUNCHER_WIDTH=100000\r\nD1_LAUNCHER_HEIGHT=1440\r\n"
                                  "garbage\r\nD1_MOUSE_LOOK_SENS=0\r\nD1_MOUSE_ADS_SENS=0.7\r\nD1_FULLSCREEN=sideways\r\nD1_FPS_FAST_GUARD=3\r\n",
                                  &warnings);
        EXPECT(t.at("D1_FPS") == "60" && t.at("D1_LAUNCHER_HEIGHT") == "1440" && t.at("D1_MOUSE_ADS_SENS") == "0.7");
        EXPECT(!t.count("D1_FPS_FLOOR") && !t.count("D1_LAUNCHER_WIDTH") && !t.count("D1_MOUSE_LOOK_SENS") && !t.count("D1_FULLSCREEN") &&
               !t.count("D1_FPS_FAST_GUARD"));
        EXPECT(warnings.size() == 6);  // five out-of-range or invalid values and the garbage line
        EXPECT(knobProblem("D1_FPS", "0").empty() && knobProblem("D1_FPS", "9") != "" && knobProblem("D1_FPS", "1001") != "" &&
               knobProblem("D1_FPS", "abc") != "");
        EXPECT(knobProblem("D1_LAUNCHER_WIDTH", "640").empty() && knobProblem("D1_LAUNCHER_WIDTH", "7680").empty() &&
               !knobProblem("D1_LAUNCHER_WIDTH", "639").empty() && !knobProblem("D1_LAUNCHER_HEIGHT", "4321").empty() &&
               knobProblem("D1_LAUNCHER_HEIGHT", "360").empty());
        // Out-of-range sizes in a map handed straight to settingsFromKnobs fall back to the default size.
        const auto bad = settingsFromKnobs({{"D1_LAUNCHER_WIDTH", "99999"}, {"D1_LAUNCHER_HEIGHT", "10"}});
        EXPECT(bad.width == 1920 && bad.height == 1080);
    }

    // Settings to knobs and back.
    LauncherSettings s;
    s.fps = 144;
    s.guard = 2;
    s.floorFps = 24;
    s.fullscreen = "borderless";
    s.width = 2560;
    s.height = 1440;
    s.showFps = true;
    s.lookSens = "0.8";
    const auto k = settingsToKnobs(s);
    EXPECT(k.at("D1_FPS") == "144" && k.at("D1_FPS_FAST_GUARD") == "2" && k.at("D1_FPS_FLOOR") == "24");
    EXPECT(k.at("D1_FULLSCREEN") == "borderless" && k.at("D1_OVERLAY") == "1" && k.at("D1_VIDEO") == "1");
    EXPECT(k.at("D1_PC_LAYOUT") == "1" && k.at("D1_MOUSE_LOOK") == "1" && k.at("D1_MOUSE_LOOK_SENS") == "0.8");
    EXPECT(k.at("D1_KBM_PROMPTS").empty() && k.at("D1_MOUSE_INVERT_Y").empty() && k.at("D1_TELEPORT").empty());
    const LauncherSettings back = settingsFromKnobs(k);
    EXPECT(back.fps == 144 && back.guard == 2 && back.floorFps == 24 && back.fullscreen == "borderless" && back.showFps);
    EXPECT(back.pcLayout && !back.kbmPrompts && !back.teleport && back.lookSens == "0.8");
    LauncherSettings tp;
    tp.teleport = true;
    EXPECT(settingsToKnobs(tp).at("D1_TELEPORT") == "1" && settingsFromKnobs(settingsToKnobs(tp)).teleport);
    // The game language: none saved stays none; a shipped id round-trips; an id the game does not ship is ignored.
    EXPECT(settingsFromKnobs({}).language == -1 && settingsToKnobs(settingsFromKnobs({})).at("D1_LAUNCHER_LANGUAGE").empty());
    EXPECT(settingsFromKnobs({{"D1_LAUNCHER_LANGUAGE", "5"}}).language == 5 && settingsFromKnobs({{"D1_LAUNCHER_LANGUAGE", "0"}}).language == 0);
    EXPECT(settingsFromKnobs({{"D1_LAUNCHER_LANGUAGE", "17"}}).language == 17 && settingsFromKnobs({{"D1_LAUNCHER_LANGUAGE", "99"}}).language == -1);
    { LauncherSettings it; it.language = 5; EXPECT(settingsToKnobs(it).at("D1_LAUNCHER_LANGUAGE") == "5" && settingsFromKnobs(settingsToKnobs(it)).language == 5); }
    // "Frame rate above 30" (the 60 Hz clock patch): off by default, saved as the launcher-only key, read back.
    EXPECT(!settingsFromKnobs({}).fps60 && settingsToKnobs(LauncherSettings{}).at("D1_LAUNCHER_FPS60").empty());
    LauncherSettings f60;
    f60.fps60 = true;
    EXPECT(settingsToKnobs(f60).at("D1_LAUNCHER_FPS60") == "1" && settingsFromKnobs(settingsToKnobs(f60)).fps60);
    // "Run without the emulator": off by default, the launcher-only key, read back.
    EXPECT(!settingsFromKnobs({}).native && settingsToKnobs(LauncherSettings{}).at("D1_LAUNCHER_NATIVE").empty());
    LauncherSettings nat;
    nat.native = true;
    EXPECT(settingsToKnobs(nat).at("D1_LAUNCHER_NATIVE") == "1" && settingsFromKnobs(settingsToKnobs(nat)).native);
    // "Start the item manager with the game": on unless the file says "0"; an empty value is the old default's.
    EXPECT(settingsFromKnobs({}).startItems && settingsFromKnobs({{"D1_LAUNCHER_START_ITEMS", ""}}).startItems && settingsToKnobs(LauncherSettings{}).at("D1_LAUNCHER_START_ITEMS").empty());
    LauncherSettings si;
    si.startItems = false;
    EXPECT(settingsToKnobs(si).at("D1_LAUNCHER_START_ITEMS") == "0" && !settingsFromKnobs(settingsToKnobs(si)).startItems);
    // "Automatic reports" and "Show what I'm playing in Discord": on by default (empty value), "0" when off, read back; an older D1_DISCORD=0 reads as off.
    EXPECT(settingsFromKnobs({}).autoReports && settingsFromKnobs({}).discord);
    EXPECT(settingsToKnobs(LauncherSettings{}).at("D1_LAUNCHER_AUTO_REPORTS").empty() && settingsToKnobs(LauncherSettings{}).at("D1_LAUNCHER_DISCORD").empty());
    // "Connect straight to other players": the same.
    EXPECT(settingsFromKnobs({}).direct && settingsToKnobs(LauncherSettings{}).at("D1_LAUNCHER_DIRECT").empty());
    LauncherSettings apart;
    apart.direct = false;
    EXPECT(settingsToKnobs(apart).at("D1_LAUNCHER_DIRECT") == "0" && !settingsFromKnobs(settingsToKnobs(apart)).direct);
    LauncherSettings quiet;
    quiet.autoReports = false;
    quiet.discord = false;
    EXPECT(settingsToKnobs(quiet).at("D1_LAUNCHER_AUTO_REPORTS") == "0" && settingsToKnobs(quiet).at("D1_LAUNCHER_DISCORD") == "0");
    EXPECT(!settingsFromKnobs(settingsToKnobs(quiet)).autoReports && !settingsFromKnobs(settingsToKnobs(quiet)).discord);
    EXPECT(settingsFromKnobs(settingsToKnobs(LauncherSettings{})).autoReports && settingsFromKnobs(settingsToKnobs(LauncherSettings{})).discord);
    EXPECT(!settingsFromKnobs({{"D1_DISCORD", "0"}}).discord && settingsFromKnobs({{"D1_DISCORD", "1"}}).discord);
    // Defaults: the video controls on at 1920x1080 too, the title's rate, no guard, and the layout on.
    const auto d = settingsToKnobs(LauncherSettings{});
    EXPECT(d.at("D1_VIDEO") == "1" && d.at("D1_FPS").empty() && d.at("D1_FPS_FAST_GUARD").empty());
    EXPECT(settingsFromKnobs({}).pcLayout && settingsFromKnobs({}).fps == -1);
    // Layout off unsets everything it brings, and uncapped is 0 (not unset).
    LauncherSettings off;
    off.pcLayout = false;
    off.kbmPrompts = true;
    off.fps = 0;
    const auto o = settingsToKnobs(off);
    EXPECT(o.at("D1_PC_LAYOUT").empty() && o.at("D1_MOUSE_CURSOR").empty() && o.at("D1_KBM_PROMPTS").empty() && o.at("D1_FPS") == "0");
    EXPECT(!settingsFromKnobs(o).pcLayout && settingsFromKnobs(o).fps == 0);
    EXPECT(validSensitivity("") && validSensitivity("0.6") && !validSensitivity("0") && !validSensitivity("x") && !validSensitivity("101"));

    // Key bindings: defaults round trip, a changed key is kept and takes its place in the file.
    auto keys = parseBindings("");
    EXPECT(keys.at("jump") == "space" && keys.at("sprint") == "lshift");
    EXPECT(parseBindings(writeBindingsIni(keys)) == keys);
    keys["jump"] = "x";
    const std::string ini = writeBindingsIni(keys);
    EXPECT(parseBindings(ini) == keys);
    EXPECT(ini.find("cross = x    # d1l:jump") != std::string::npos);
    EXPECT(ini.find("cross = enter") != std::string::npos);  // the fixed extras stay
    EXPECT(ini.find("l1 = f    # d1l:super") != std::string::npos && ini.find("r1 = f    # d1l:super") != std::string::npos);
    // The fork's own default layout is untagged, so it reads back as the defaults.
    // What a binding can use: the emulator's and the game layer's own keys are not in it. The extras keep Backspace (skips a cutscene).
    EXPECT(bindableKey("q") && bindableKey("kp7") && bindableKey("sidebuttonback") && bindableKey("backspace"));
    for (const char* no : {"", "f4", "f9", "esc", "delete", "kpplus", "kpminus", "leftbutton", "Q", "q\nr1 = w"}) EXPECT(!bindableKey(no));
    for (const BindAction& a : bindActions()) EXPECT(bindableKey(a.defaultKey));
    for (const std::string& k : bindableKeys()) EXPECT(!keyLabel(k).empty());
    EXPECT(ini.find("\ncircle = backspace\n") != std::string::npos);
    EXPECT(parseBindings("cross = space            # jump\nl3 = lshift\n") == parseBindings(""));
    EXPECT(writePromptLabelsIni(keys).find("E002=R") != std::string::npos);
    // Reserved keys: Esc, function keys, Delete, keypad + and - cannot be bound.
    EXPECT(keyNameFromVirtualKey('Q', false) == "q" && keyNameFromVirtualKey(0x20, false) == "space");
    EXPECT(keyNameFromVirtualKey(0x1B, false).empty() && keyNameFromVirtualKey(0x73, false).empty());
    EXPECT(keyNameFromVirtualKey(0x2E, false).empty() && keyNameFromVirtualKey(0x6B, false).empty());
    EXPECT(keyLabel("lshift") == "Left Shift" && keyLabel("q") == "Q");
    // Shortcuts: F1 to F12 where the emulator has nothing fixed; a line in the file only when changed.
    EXPECT(keyNameFromVirtualKey(0x70, false) == "f1" && keyNameFromVirtualKey(0x7B, false) == "f12" && keyNameFromVirtualKey(0x78, false).empty());
    EXPECT(parseBindings("").at("teleport") == "f1" && ini.find("hotkey_") == std::string::npos);
    auto shortcuts = parseBindings("");
    shortcuts["panel"] = "q";
    const std::string moved = writeBindingsIni(shortcuts);
    EXPECT(moved.find("\nhotkey_d1_panel = q    # d1l:panel\n") != std::string::npos && moved.find("hotkey_d1_teleport") == std::string::npos);
    EXPECT(parseBindings(moved) == shortcuts);
    // The screenshot is the emulator's plain capture; its Alt+F12 is left alone.
    shortcuts = parseBindings("");
    shortcuts["screenshot"] = "q";
    EXPECT(writeBindingsIni(shortcuts).find("\nhotkey_capture_frame = q    # d1l:screenshot\n") != std::string::npos);
    EXPECT(writeBindingsIni(shortcuts).find("hotkey_screenshot_with_overlays") == std::string::npos);
    // A shortcut whose key is taken is written unmapped; the panel never is, it goes back to F10.
    shortcuts = parseBindings("");
    EXPECT(assignKey(shortcuts, "jump", "f11") && shortcuts.at("jump") == "f11" && shortcuts.at("fullscreen") == "unmapped");
    EXPECT(writeBindingsIni(shortcuts).find("\nhotkey_fullscreen = unmapped    # d1l:fullscreen\n") != std::string::npos);
    EXPECT(parseBindings(writeBindingsIni(shortcuts)) == shortcuts && keyLabel("unmapped") == "Not set");
    const auto before = shortcuts;
    EXPECT(!assignKey(shortcuts, "jump", "f10") && !assignKey(shortcuts, "fullscreen", "w") && shortcuts == before);
    EXPECT(assignKey(shortcuts, "panel", "q") && assignKey(shortcuts, "teleport", "q"));
    EXPECT(shortcuts.at("panel") == "f10" && shortcuts.at("teleport") == "q");
    // The panel and the teleport take keyboard keys only; the other shortcuts take mouse buttons and the wheel.
    EXPECT(!assignKey(shortcuts, "panel", "sidebuttonback") && !assignKey(shortcuts, "teleport", "mousewheelup"));
    EXPECT(assignKey(shortcuts, "screenshot", "sidebuttonback") && assignKey(shortcuts, "reloadkeys", "mousewheelup"));
    EXPECT(parseBindings("x = sidebuttonback # d1l:panel\n") == parseBindings(""));
    // Panel off F10 with something else on F10: the emulator's frame counter is unmapped, otherwise not.
    shortcuts = parseBindings("");
    EXPECT(assignKey(shortcuts, "panel", "p") && writeBindingsIni(shortcuts).find("hotkey_show_fps") == std::string::npos);
    EXPECT(assignKey(shortcuts, "jump", "f10") && writeBindingsIni(shortcuts).find("\nhotkey_show_fps = unmapped\n") != std::string::npos);
    shortcuts["panel"] = "unmapped";
    shortcuts["jump"] = "unmapped";
    EXPECT(writeBindingsIni(shortcuts).find("hotkey_d1_panel") == std::string::npos);
    EXPECT(parseBindings("x = unmapped # d1l:jump\nhotkey_d1_panel = unmapped # d1l:panel\n") == parseBindings(""));
    // Side buttons and the wheel (#1369), by the names the emulator's input config reads.
    EXPECT(keyNameFromMouse(0x020B, 1u << 16) == "sidebuttonback" && keyNameFromMouse(0x020D, 2u << 16) == "sidebuttonforward");
    EXPECT(keyNameFromMouse(0x020A, 120u << 16) == "mousewheelup" && keyNameFromMouse(0x020A, 0xFF88u << 16) == "mousewheeldown");
    EXPECT(keyNameFromMouse(0x020E, 120u << 16) == "mousewheelright" && keyNameFromMouse(0x0207, 0).empty());
    EXPECT(keyLabel("sidebuttonback") == "Mouse 4" && keyLabel("mousewheeldown") == "Wheel Down");
    keys["jump"] = "mousewheelup";
    EXPECT(parseBindings(writeBindingsIni(keys)) == keys);
    EXPECT(writeBindingsIni(keys).find("triangle = mousewheelup") == std::string::npos);

    // JSON: a config.json read, edited and written back keeps its other members and number text.
    Json cfg;
    std::string err;
    EXPECT(Json::parse("{\"GPU\":{\"window_width\":1920,\"x\":1.50},\"D1Video\":{\"fps\":60}}", cfg, err));
    cfg["D1Video"]["width"] = Json::number(2560);
    const std::string dumped = cfg.dump();
    Json again;
    EXPECT(Json::parse(dumped, again, err));
    EXPECT(again.find("GPU") && again.find("GPU")->find("x") && dumped.find("1.50") != std::string::npos);
    EXPECT(again.find("D1Video")->find("fps")->asInt() == 60 && again.find("D1Video")->find("width")->asInt() == 2560);
    EXPECT(!Json::parse("{\"a\":", again, err) && !err.empty());

    // The remembered last session: round trip, noise around it, unknown or missing values mean no choice.
    {
        Session ls = Session::Orbit;
        for (const Session x : {Session::Orbit, Session::Mission1, Session::Tower}) {
            ls = x == Session::Orbit ? Session::Tower : Session::Orbit;
            EXPECT(parseLastSession(formatLastSession(x), ls) && ls == x);
        }
        ls = Session::Orbit;
        EXPECT(parseLastSession("\xEF\xBB\xBF# note\r\nlast_session=mission1\r\n", ls) && ls == Session::Mission1);
        ls = Session::Tower;
        EXPECT(!parseLastSession("", ls) && !parseLastSession("last_session=nowhere\n", ls) && !parseLastSession("last_session=\n", ls) && ls == Session::Tower);
        EXPECT(!parseLastSession("x last_session=orbit\n", ls));
    }

    // The session's processes: children of a known process, never earlier than it or than the session, never the launcher.
    {
        const auto has = [](const std::vector<TrackedProc>& v, unsigned long id) {
            for (const TrackedProc& p : v) if (p.id == id) return true;
            return false;
        };
        // an exited parent (not in the snapshot) still claims its child; grandchildren join in one call
        std::vector<TrackedProc> known = {{100, 1000}};
        auto added = growSessionProcesses(known, {{300, 200, 1300}, {200, 100, 1200}}, 9, 900);
        EXPECT(added.size() == 2 && has(known, 200) && has(known, 300));
        // a reused parent id: a child older than the known parent is not its child; a newer one is (the id is held, so it is real)
        known = {{100, 1000}};
        added = growSessionProcesses(known, {{201, 100, 999}, {202, 100, 1001}}, 9, 900);
        EXPECT(added.size() == 1 && has(known, 202) && !has(known, 201));
        // a child created before the session started is not the session's
        known = {{100, 1000}};
        EXPECT(growSessionProcesses(known, {{210, 100, 1005}}, 9, 1100).empty());
        // an unrelated process whose parent id is coincidentally another unknown id
        known = {{100, 1000}};
        EXPECT(growSessionProcesses(known, {{220, 555, 1500}, {221, 220, 1600}}, 9, 900).empty() && known.size() == 1);
        // the launcher, id 0 and 4, and a process that is its own parent are never added
        known = {{100, 1000}};
        EXPECT(growSessionProcesses(known, {{9, 100, 1500}, {0, 100, 1500}, {4, 100, 1500}, {230, 230, 1500}, {231, 9, 1600}}, 9, 900).empty());
        // a cycle of unknown processes stays out; a known entry is not added twice
        known = {{100, 1000}};
        EXPECT(growSessionProcesses(known, {{240, 241, 1500}, {241, 240, 1500}}, 9, 900).empty());
        EXPECT(growSessionProcesses(known, {{100, 7, 1000}}, 9, 900).empty() && known.size() == 1);
        // a cycle that touches the session ends: both join once
        added = growSessionProcesses(known, {{250, 100, 1500}, {100, 250, 1000}, {251, 250, 1500}}, 9, 900);
        EXPECT(added.size() == 2 && known.size() == 3);
        // the same id with another creation time is another process: it is judged on its own parent
        known = {{100, 1000}, {300, 1200}};
        EXPECT(growSessionProcesses(known, {{300, 777, 1900}}, 9, 900).empty());
    }

    // The release's own PowerShell: <exe folder>\bin\pwsh\pwsh.exe, and its folder goes first on PATH exactly once.
    {
        EXPECT(bundledPwshExe(L"C:\\Games\\D1") == L"C:\\Games\\D1\\bin\\pwsh\\pwsh.exe");
        EXPECT(bundledPwshExe(L"C:\\Games\\D1\\") == L"C:\\Games\\D1\\bin\\pwsh\\pwsh.exe");
        EXPECT(bundledPwshDir(L"C:\\Games\\D1") == L"C:\\Games\\D1\\bin\\pwsh");
        EXPECT(bundledPwshExe(L"").empty());
        const std::wstring dir = L"C:\\Games\\D1\\bin\\pwsh";
        EXPECT(pathWithFirst(L"C:\\Windows;C:\\Tools", dir) == dir + L";C:\\Windows;C:\\Tools");
        EXPECT(pathWithFirst(L"", dir) == dir);
        EXPECT(pathWithFirst(dir, dir) == dir);
        const std::wstring once = pathWithFirst(L"C:\\Windows", dir);
        EXPECT(pathWithFirst(once, dir) == once);                                            // idempotent
        EXPECT(pathWithFirst(L"C:\\Windows;" + dir, dir) == dir + L";C:\\Windows;" + dir);   // elsewhere in PATH: still goes first
        EXPECT(pathWithFirst(dir + L"2;C:\\x", dir) == dir + L";" + dir + L"2;C:\\x");       // a longer folder name is not a match
        EXPECT(pathWithFirst(L"C:\\Windows", L"") == L"C:\\Windows");
    }

    {
        using namespace d1l;
        EXPECT(pathIsInside(L"C:\\x\\rel\\bin\\shadPS4\\shadPS4.exe", L"C:\\x\\rel\\bin\\shadPS4"));
        EXPECT(pathIsInside(L"c:/X/Rel/bin/shadps4/ShadPS4.exe", L"C:\\x\\rel\\bin\\shadPS4\\"));  // slash style, case, trailing separator
        EXPECT(pathIsInside(L"C:\\x\\rel\\bin\\servers\\d1-relay.exe", L"C:\\x\\rel"));
        EXPECT(!pathIsInside(L"C:\\x\\rel2\\shadPS4.exe", L"C:\\x\\rel"));              // a sibling that shares the start of the name
        EXPECT(!pathIsInside(L"C:\\x\\rel", L"C:\\x\\rel"));                             // the folder itself
        EXPECT(!pathIsInside(L"C:\\x\\rel\\", L"C:\\x\\rel"));
        EXPECT(!pathIsInside(L"D:\\Other\\shadPS4.exe", L"C:\\x\\rel"));
        EXPECT(!pathIsInside(L"C:\\x\\rel\\a.exe", L""));
        EXPECT(!pathIsInside(L"", L"C:\\x\\rel"));
    }

    {
        using namespace d1l;
        const std::string refusal = "Start-D1Session.ps1: This install's own game or servers are still running: shadPS4 (process id 7, C:\\x\\shadPS4.exe). Close the game window.";
        EXPECT(installStillRunningRefusal(refusal));
        EXPECT(installStillRunningRefusal("x\nThe install's emulator and server folders could not be read, so any program with these names counts as running: shadPS4 (process id 7)"));
        EXPECT(!installStillRunningRefusal("Refusing to start: something else"));
        EXPECT(!installStillRunningRefusal(""));
        const std::string said = windowFailureText("", "", refusal, "log.txt", true, true, {});
        EXPECT(said.find("still running") != std::string::npos && said.find("crash report") == std::string::npos);
        EXPECT(said.find("C:") == std::string::npos && said.find("process id") == std::string::npos);  // no path, no id
        EXPECT(windowFailureText("", "", "disk full", "log.txt", true, true, {}).find("crash report") != std::string::npos);
    }

    {
        using namespace d1l;
        EXPECT(monitorFpsCap(100) == 97 && monitorFpsCap(144) == 141 && monitorFpsCap(60) == 57 && monitorFpsCap(0) == -1 && monitorFpsCap(1) == -1);
        EXPECT(monitorFpsCap(20) == 30 && monitorFpsCap(5000) == 1000);
        EXPECT(resolveMonitorFps("D1_FPS=monitor\nD1_OVERLAY=1\n", 100) == "D1_OVERLAY=1\nD1_FPS=97\n");
        EXPECT(resolveMonitorFps("D1_FPS=monitor\n", 0).empty() && resolveMonitorFps("D1_FPS=60\n", 100) == "D1_FPS=60\n");
        LauncherSettings m;
        m.fps = kFpsMatchMonitor;
        {  // the Controls page saves its own keys only; the layout off takes its mouse layers and the prompts with it
            std::map<std::string, std::string> file = {{"D1_LAUNCHER_LANGUAGE", "4"}, {"D1_FPS", "120"}, {"D1_LAUNCHER_WIDTH", "2560"}};
            LauncherSettings c;
            c.kbmPrompts = true;
            c.lookSens = "0.6";
            setControlsKnobs(file, c);
            EXPECT(file.at("D1_LAUNCHER_LANGUAGE") == "4" && file.at("D1_FPS") == "120" && file.at("D1_LAUNCHER_WIDTH") == "2560" && !file.count("D1_FULLSCREEN"));
            EXPECT(file.at("D1_PC_LAYOUT") == "1" && file.at("D1_MOUSE_LOOK") == "1" && file.at("D1_KBM_PROMPTS") == "1" && file.at("D1_MOUSE_LOOK_SENS") == "0.6");
            c.pcLayout = false;
            setControlsKnobs(file, c);
            EXPECT(file.at("D1_PC_LAYOUT").empty() && file.at("D1_MOUSE_LOOK").empty() && file.at("D1_KBM_PROMPTS").empty() && !settingsFromKnobs(file).pcLayout);
        }
        {  // the Game page saves its own keys only; Discord turned on drops an older D1_DISCORD=0, another value of the tester's own stays
            std::map<std::string, std::string> file = {{"D1_LAUNCHER_LANGUAGE", "4"}, {"D1_FPS", "120"}, {"D1_DISCORD", "0"}};
            LauncherSettings g = settingsFromKnobs(file);
            EXPECT(!g.discord);
            g.discord = true;
            g.native = true;
            EXPECT(!g.noIdleKick && !g.ascendToLight);
            g.noIdleKick = g.ascendToLight = true;
            g.direct = false;
            setGameKnobs(file, g);
            EXPECT(file.at("D1_LAUNCHER_NO_IDLE_KICK") == "1" && settingsFromKnobs(file).noIdleKick);
            EXPECT(file.at("D1_LAUNCHER_DIRECT") == "0");
            EXPECT(file.at("D1_LAUNCHER_ASCEND_TO_LIGHT") == "1" && settingsFromKnobs(file).ascendToLight);
            EXPECT(settingsFromKnobs(file).discord && settingsFromKnobs(file).native && settingsFromKnobs(file).towerNpcs && !file.count("D1_DISCORD"));
            EXPECT(file.at("D1_LAUNCHER_LANGUAGE") == "4" && file.at("D1_FPS") == "120" && !file.count("D1_PC_LAYOUT") && !file.count("D1_LAUNCHER_WIDTH"));
            file["D1_DISCORD"] = "1";
            setGameKnobs(file, g);
            EXPECT(file.at("D1_DISCORD") == "1");
            g.discord = false;
            setGameKnobs(file, g);
            EXPECT(!settingsFromKnobs(file).discord);
        }
        {  // the Display page saves its own keys only
            std::map<std::string, std::string> file = {{"D1_LAUNCHER_LANGUAGE", "4"}, {"D1_MOUSE_LOOK_SENS", "0.6"}, {"D1_LAUNCHER_DISCORD", "0"}, {"D1_FPS", "60"}};
            LauncherSettings d;
            d.width = 2560;
            d.height = 1440;
            d.fps60 = true;
            setDisplayKnobs(file, d);
            EXPECT(file.at("D1_LAUNCHER_LANGUAGE") == "4" && file.at("D1_MOUSE_LOOK_SENS") == "0.6" && file.at("D1_LAUNCHER_DISCORD") == "0");
            EXPECT(file.at("D1_LAUNCHER_WIDTH") == "2560" && file.at("D1_LAUNCHER_FPS60") == "1" && file.count("D1_FPS") == 0 && file.count("D1_PC_LAYOUT") == 0);
            d.fps = kFpsMatchMonitor;
            setDisplayKnobs(file, d);
            EXPECT(file.at("D1_FPS") == "monitor" && settingsFromKnobs(file).fps == kFpsMatchMonitor && settingsFromKnobs(file).language == 4);
        }
        EXPECT(settingsToKnobs(m).at("D1_FPS") == "monitor" && settingsFromKnobs(settingsToKnobs(m)).fps == kFpsMatchMonitor);
        EXPECT(parseKnobs("D1_FPS=monitor\n").count("D1_FPS") == 1);
    }

    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("launcher_tests: all passed");
    // The Playing screen text: every route says to Alt+Tab to End session; TIM is named only on Our servers (not on the mission text).
    for (const bool mission : {false, true}) {
        for (const bool hostedStart : {false, true}) {
            const std::string d = playingDetail(mission, hostedStart);
            EXPECT(d.find("Alt+Tab") != std::string::npos && d.find("End session") != std::string::npos);
            EXPECT((d.find("TIM") != std::string::npos) == (hostedStart && !mission));
        }
    }
    EXPECT(std::string(playingTitle(true)) == "Your mission is running" && std::string(playingTitle(false)) == "The game is running");

    return 0;
}
