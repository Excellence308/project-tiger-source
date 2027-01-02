// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Destiny.exe - the "Open TIM" and "Give items" buttons (items_launch.h). The paths, address and tooltip rules are pure and live in
// d1l/items_path.h (unit tested); this file only applies them: start bin\item-manager.exe (the Rust port) when the
// release has one, else pythonw.exe on tools\item_manager\item_manager.py, hidden, put it in a kill-on-close job (so
// its helper, d1-oracle, ends with it), and end it by its process id on exit.
#include "items_launch.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>

#include <cstdlib>
#include <mutex>
#include <string>

#include "win_util.h"

namespace d1items {
namespace {

struct Running {
    HANDLE process = nullptr;  // the item manager; ended by its process id
    HANDLE job = nullptr;      // kill-on-close: whatever the item manager started goes with it
    DWORD pid = 0;
    std::wstring port;         // where it serves
    bool quiet = false;        // it came with a Play on This PC, and ends with it
} running;

std::wstring pythonExe() {
    // D1_ITEMS_PYTHON: a developer checkout (no bin\python) can name its own pythonw.exe.
    if (const std::wstring own = d1lw::envVar(L"D1_ITEMS_PYTHON"); !own.empty() && d1lw::exists(own)) return own;
    return d1l::bundledPythonExe(d1lw::ownExeDir());
}

std::wstring script() { return d1l::itemManagerScript(d1lw::ownExeDir()); }

// The Rust item manager when the release (or a developer checkout) has one: D1_ITEMS_MANAGER names the exe
// outright, else <exeDir>\bin\item-manager.exe. "" falls back to the Python script.
std::wstring managerExe() {
    if (const std::wstring own = d1lw::envVar(L"D1_ITEMS_MANAGER"); !own.empty() && d1lw::exists(own)) return own;
    const std::wstring exe = d1l::itemManagerExe(d1lw::ownExeDir());
    return d1lw::exists(exe) ? exe : std::wstring();
}

std::wstring port() { return !running.port.empty() ? running.port : d1l::itemManagerPort(d1lw::envVar(L"D1_ITEM_MANAGER_PORT")); }

bool alive() {
    return running.process && WaitForSingleObject(running.process, 0) == WAIT_TIMEOUT;
}

void forget() {
    if (running.process) CloseHandle(running.process);
    if (running.job) CloseHandle(running.job);  // kill-on-close ends anything still in it
    running = {};
}

// True when something already answers on the item manager's port (ours, or one the tester started by hand).
bool answering() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    bool open = false;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET) {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<u_short>(std::wcstol(port().c_str(), nullptr, 10)));
        InetPtonW(AF_INET, L"127.0.0.1", &addr.sin_addr);
        open = connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0;  // loopback: answers or refuses at once
        closesocket(s);
    }
    WSACleanup();
    return open;
}

void openPage(bool tim) {
    ShellExecuteW(nullptr, L"open", (d1l::itemManagerUrl(port()) + (tim ? L"/tim/" : L"")).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void problem(const wchar_t* text) {
    MessageBoxW(GetActiveWindow(), text, L"Items (This PC)", MB_OK | MB_ICONINFORMATION);
}

// This session's items port on our servers (the launcher's choice), the run folder, and the last reading of relay-items.txt.
struct Hosted {
    int chosen = 0;
    std::wstring runFolder;
    bool offered = false;
    bool cannotBind = false;
    ULONGLONG readAt = 0;  // GetTickCount64 of the last reading (0: never)
} hosted;
std::mutex hostedLock;

// One probe: bind 127.0.0.1:0, read the port the system gave, close. 0 on any failure.
int probePort() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 0;
    int port = 0;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET) {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = 0;
        InetPtonW(AF_INET, L"127.0.0.1", &addr.sin_addr);
        int len = sizeof addr;
        if (bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) == 0 &&
            getsockname(s, reinterpret_cast<sockaddr*>(&addr), &len) == 0) {
            port = ntohs(addr.sin_port);
        }
        closesocket(s);
    }
    WSACleanup();
    return d1l::itemsPortValid(port) ? port : 0;
}

// True when the relay client's process (relay.pid in the run folder, or its boot\ folder) is gone: the file is then stale.
bool relayEnded(const std::wstring& runFolder) {
    for (const wchar_t* sub : {L"", L"\\boot"}) {
        const std::string text = d1lw::readFile(runFolder + sub + L"\\relay.pid");
        if (text.empty()) continue;
        long pid = 0;
        for (const char c : text) {
            if (c < '0' || c > '9') { if (c == '\r' || c == '\n' || c == ' ') continue; return false; }
            pid = pid * 10 + (c - '0');
            if (pid > 0x7fffffff) return false;
        }
        if (pid <= 0) return false;
        HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
        if (!h) return GetLastError() == ERROR_INVALID_PARAMETER;  // no such process; any other error: assume it runs
        const bool gone = WaitForSingleObject(h, 0) == WAIT_OBJECT_0;
        CloseHandle(h);
        return gone;
    }
    return false;  // no pid file: no signal, the file is believed
}

// What relay-items.txt says now (the run folder, or its boot\ folder); true only when it names the port the launcher chose. Read at most
// every 1.5 s (the button is drawn every frame); `fresh` reads at once (the button was pressed).
bool offeredNow(bool fresh) {
    std::lock_guard<std::mutex> g(hostedLock);
    if (hosted.chosen == 0 || hosted.runFolder.empty()) return false;
    const ULONGLONG now = GetTickCount64();
    if (!fresh && hosted.readAt != 0 && now - hosted.readAt < 1500) return hosted.offered;
    hosted.readAt = now;
    int port = 0;
    bool cannot = false;
    for (const wchar_t* sub : {L"", L"\\boot"}) {
        const std::string text = d1lw::readFile(hosted.runFolder + sub + L"\\" + d1lw::widen(d1l::kRelayItemsFile));
        if (!text.empty()) { port = d1l::parseRelayItems(text); cannot = d1l::relayItemsCannotBind(text); break; }
    }
    // The relay client ended while the game may still run: the answer is stale, the button is idle again.
    if (relayEnded(hosted.runFolder)) { port = 0; cannot = false; }
    hosted.offered = port == hosted.chosen;
    hosted.cannotBind = cannot;
    return hosted.offered;
}

}  // namespace

int hostedBegin() {
    std::lock_guard<std::mutex> g(hostedLock);
    hosted = {};
    for (int attempt = 0; attempt < 2 && hosted.chosen == 0; ++attempt) hosted.chosen = probePort();
    return hosted.chosen;
}

void hostedRunFolder(const std::wstring& folder) {
    std::lock_guard<std::mutex> g(hostedLock);
    if (hosted.chosen != 0) hosted.runFolder = folder;
}

void hostedEnd() {
    std::lock_guard<std::mutex> g(hostedLock);
    hosted = {};
}

std::string hostedUrl() {
    std::lock_guard<std::mutex> g(hostedLock);
    return d1l::hostedItemsUrl(hosted.chosen);
}

d1l::ItemsButton button(bool ourServers) {
    if (ourServers) {
        bool started;
        { std::lock_guard<std::mutex> g(hostedLock); started = hosted.chosen != 0; }
        const bool offered = offeredNow(false);
        bool cannot;
        { std::lock_guard<std::mutex> g(hostedLock); cannot = hosted.cannotBind; }
        return d1l::hostedItemsButton(started, offered, cannot);
    }
    // Looked at once: the files do not appear or vanish while the launcher is open.
    static const bool haveExe = !managerExe().empty();
    static const bool havePython = d1lw::exists(pythonExe());
    static const bool haveScript = d1lw::exists(script());
    return d1l::itemsButton(haveExe, havePython, haveScript);
}

void stop() {
    if (!running.process) return;
    if (alive()) {
        TerminateProcess(running.process, 0);  // by the process id we started: never by name
        WaitForSingleObject(running.process, 3000);
    }
    forget();
}

static bool start(bool quiet, bool tim = false) {  // true: running or answering afterwards
    if (running.process && !alive()) forget();
    if (answering()) {  // already up (started earlier, or by hand): just show it
        if (!quiet) openPage(tim);
        if (!quiet || alive()) return true;
    }
    if (alive()) {
        if (!quiet) problem(L"The item manager is still starting. Try again in a moment.");
        return true;
    }
    std::wstring at = port();
    if (answering()) {  // another program has the port: any free one, the game is told which
        if (const int other = probePort()) at = std::to_wstring(other);
    }
    const std::wstring root = d1lw::ownExeDir();
    // The Rust exe when there is one (it is self-contained); the Python script otherwise.
    std::wstring line;
    if (const std::wstring exe = managerExe(); !exe.empty()) {
        line = L"\"" + exe + L"\"" + (quiet ? L" --no-browser" : tim ? L" --tim" : L"");
    } else {
        line = d1l::itemManagerCommandLine(pythonExe(), script()) + (quiet ? L" --no-browser" : tim ? L" --tim" : L"");
    }
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    // Suspended until it is in the job, so nothing it starts can slip out. No console: pythonw.exe has none,
    // and CREATE_NO_WINDOW hides the exe's.
    const std::wstring before = d1lw::envVar(L"D1_ITEM_MANAGER_PORT");
    SetEnvironmentVariableW(L"D1_ITEM_MANAGER_PORT", at.c_str());
    const BOOL created = CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                        root.empty() ? nullptr : root.c_str(), &si, &pi);
    SetEnvironmentVariableW(L"D1_ITEM_MANAGER_PORT", before.empty() ? nullptr : before.c_str());  // the game's own environment stays as it was
    if (!created) {
        if (!quiet) problem(L"The item manager could not be started.");
        return false;
    }
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits) ||
            !AssignProcessToJobObject(job, pi.hProcess)) {
            CloseHandle(job);  // still stopped by process id below
            job = nullptr;
        }
    }
    running.process = pi.hProcess;
    running.job = job;
    running.pid = pi.dwProcessId;
    running.port = at;
    running.quiet = quiet;
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    static const bool registered = (std::atexit(stop), true);  // the launcher closing ends it, once
    (void)registered;
    return true;
}

void open(bool tim) {
    bool started;
    { std::lock_guard<std::mutex> g(hostedLock); started = hosted.chosen != 0; }
    if (started) {  // our servers: read the answer again (a reconnect may have turned it into "none"), then open the relay client's address
        std::string url;
        if (offeredNow(true)) url = hostedUrl();
        if (url.empty()) {
            MessageBoxW(GetActiveWindow(), L"Not available on this server yet.", L"TIM", MB_OK | MB_ICONINFORMATION);
            return;
        }
        ShellExecuteW(nullptr, L"open", (d1lw::widen(url) + L"/tim/").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    start(false, tim);
}

bool isUp() { return alive() || answering(); }

bool autoStart() { return start(true); }

std::string localUrl() { return alive() ? d1l::hostedItemsUrl(static_cast<int>(std::wcstol(port().c_str(), nullptr, 10))) : std::string(); }

void endWithGame() {
    if (running.quiet) stop();
}

}  // namespace d1items
