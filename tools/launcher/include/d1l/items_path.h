// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The "Open TIM" and "Give items" buttons: where a release keeps the Python that runs the item manager, the address it serves,
// and when the button is on. Pure string logic (no Windows calls) so it is unit tested; src/items_launch.cpp applies it.
#pragma once

#include <string>
#include <string_view>

namespace d1l {

namespace items_detail {
inline std::wstring withoutTrailingSlash(std::wstring dir) {
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    return dir;
}
}  // namespace items_detail

// The release's own Python (the official python.org embeddable package, <exeDir>\bin\python): pythonw.exe, the
// no-console build. "" when exeDir is empty.
inline std::wstring bundledPythonExe(const std::wstring& exeDir) {
    const std::wstring dir = items_detail::withoutTrailingSlash(exeDir);
    return dir.empty() ? std::wstring() : dir + L"\\bin\\python\\pythonw.exe";
}

inline std::wstring itemManagerScript(const std::wstring& rootDir) {
    const std::wstring dir = items_detail::withoutTrailingSlash(rootDir);
    return dir.empty() ? std::wstring() : dir + L"\\tools\\item_manager\\item_manager.py";
}

// The Rust item manager (ps4/d1-server's d1-item-manager crate): <exeDir>\bin\item-manager.exe in a
// release that ships it; "" otherwise. Preferred over the Python script when present.
inline std::wstring itemManagerExe(const std::wstring& exeDir) {
    const std::wstring dir = items_detail::withoutTrailingSlash(exeDir);
    return dir.empty() ? std::wstring() : dir + L"\\bin\\item-manager.exe";
}

// The port the item manager serves: D1_ITEM_MANAGER_PORT when it is 1-5 digits and 1..65535, else 8777.
inline std::wstring itemManagerPort(const std::wstring& fromEnvironment) {
    if (fromEnvironment.empty() || fromEnvironment.size() > 5) return L"8777";
    long value = 0;
    for (const wchar_t c : fromEnvironment) {
        if (c < L'0' || c > L'9') return L"8777";
        value = value * 10 + (c - L'0');
    }
    return value >= 1 && value <= 65535 ? std::to_wstring(value) : std::wstring(L"8777");
}

inline std::wstring itemManagerUrl(const std::wstring& port) { return L"http://127.0.0.1:" + port; }

// `"<python>" "<script>"`: both quoted (a path may hold spaces; Windows paths cannot hold a double quote).
inline std::wstring itemManagerCommandLine(const std::wstring& python, const std::wstring& script) {
    return L"\"" + python + L"\" \"" + script + L"\"";
}

// The "Mission sandbox" button: the release's Node (bin\node), tools\script-host\tools\launch.mjs, the player's game
// folder and the launcher's own process id (the sandbox ends with it). "" when the release has no sandbox.
inline std::wstring sandboxNode(const std::wstring& exeDir) {
    const std::wstring dir = items_detail::withoutTrailingSlash(exeDir);
    return dir.empty() ? std::wstring() : dir + L"\\bin\\node\\node.exe";
}
inline std::wstring sandboxScript(const std::wstring& rootDir) {
    const std::wstring dir = items_detail::withoutTrailingSlash(rootDir);
    return dir.empty() ? std::wstring() : dir + L"\\tools\\script-host\\tools\\launch.mjs";
}
inline std::wstring sandboxCommandLine(const std::wstring& node, const std::wstring& script, std::wstring game, unsigned long parent) {
    // A trailing backslash would escape the closing quote.
    game = items_detail::withoutTrailingSlash(std::move(game));
    return itemManagerCommandLine(node, script) + (game.empty() ? std::wstring() : L" --game \"" + game + L"\"") +
           L" --parent " + std::to_wstring(parent);
}

// Whether the button works, and what its tooltip says either way.
struct ItemsButton {
    bool enabled = false;
    const char* tip = "";
};
// haveExe: the Rust item-manager.exe (preferred; self-contained). Without it the Python script needs
// both the bundled pythonw.exe and item_manager.py, as before.
inline ItemsButton itemsButton(bool haveExe, bool havePython, bool haveScript) {
    const ItemsButton on{true, "Opens in your browser, for your Guardians on This PC. Start the game on This PC and sign in once first."};
    if (haveExe) return on;
    if (!haveScript) return {false, "The item manager is missing from this folder. Reinstall the release."};
    if (!havePython) return {false, "This release has no bundled Python (bin\\python) or item-manager.exe, so the item manager cannot start."};
    return on;
}


// --- The item manager on our servers --------------------------------------------------------------------------------------------------
// The relay client (d1-relay client --items-port <port>) listens on 127.0.0.1:<port> once the server offers the items stream, and carries each
// connection to TIM on the server (moves only, nothing is given). The start script writes what the client said to relay-items.txt in the run folder:
// exactly the port number, the word "none" (the server does not offer items) or "cannot-bind" (the relay client could not listen on the port).
// The launcher chose the port, so only that port is believed.
constexpr const char* kRelayItemsFile = "relay-items.txt";

inline bool itemsPortValid(long port) { return port >= 1 && port <= 65535; }

// "http://127.0.0.1:<port>" (exactly this shape: the emulator and the browser page accept nothing else), "" for a port out of range.
inline std::string hostedItemsUrl(int port) { return itemsPortValid(port) ? "http://127.0.0.1:" + std::to_string(port) : std::string(); }

// The port in relay-items.txt: 1 to 5 digits (1..65535), blanks and one line end around it allowed; "none" and anything else is 0.
inline int parseRelayItems(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r' || text.front() == '\n')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n')) text.remove_suffix(1);
    if (text.empty() || text.size() > 5) return 0;
    long v = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return 0;
        v = v * 10 + (c - '0');
    }
    return itemsPortValid(v) ? static_cast<int>(v) : 0;
}

// Whether relay-items.txt says "cannot-bind" (blanks and one line end around it allowed).
inline bool relayItemsCannotBind(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r' || text.front() == '\n')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n')) text.remove_suffix(1);
    return text == "cannot-bind";
}

// The "Open TIM" button on our servers. `started`: a session was started (a port chosen); `offered`: the server offers items and the relay client
// listens on the chosen port (relay-items.txt names it); `cannotBind`: the file says cannot-bind.
inline ItemsButton hostedItemsButton(bool started, bool offered, bool cannotBind = false) {
    if (offered) return {true, "Opens TIM in your browser: it moves, equips and locks what your Guardians and your vault have."};
    if (started && cannotBind) return {false, "TIM could not start on this PC. Close the game and press Play again."};
    if (started) return {false, "Not available on this server yet."};
    return {false, "Start the game on our servers first."};
}

// Whether a Play on This PC brings the item manager along (D1_LAUNCHER_START_ITEMS, on by default): with Python and script present.
// Our servers never start it.
inline bool startItemsWithGame(bool setting, const ItemsButton& button) { return setting && button.enabled; }

}  // namespace d1l
