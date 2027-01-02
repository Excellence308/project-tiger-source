// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Unit tests for the "Items (This PC)" button's pure rules (d1l/items_path.h). Run: build.ps1 -Test
#include <cstdio>
#include <cstring>
#include <string>

#include "d1l/items_path.h"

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

    // Where the release keeps its Python and the item manager.
    EXPECT(bundledPythonExe(L"rel") == L"rel\\bin\\python\\pythonw.exe");
    EXPECT(bundledPythonExe(L"rel\\") == L"rel\\bin\\python\\pythonw.exe");
    EXPECT(bundledPythonExe(L"").empty());
    EXPECT(d1l::sandboxNode(L"rel\\") == L"rel\\bin\\node\\node.exe");
    EXPECT(d1l::sandboxScript(L"rel") == L"rel\\tools\\script-host\\tools\\launch.mjs");
    EXPECT(d1l::sandboxCommandLine(L"n", L"s", L"D:\\my games\\CUSA00219\\", 7) == L"\"n\" \"s\" --game \"D:\\my games\\CUSA00219\" --parent 7");
    EXPECT(d1l::sandboxCommandLine(L"n", L"s", L"", 7) == L"\"n\" \"s\" --parent 7");
    EXPECT(itemManagerScript(L"rel dir x/") == L"rel dir x\\tools\\item_manager\\item_manager.py");
    EXPECT(itemManagerScript(L"").empty());
    EXPECT(itemManagerExe(L"rel") == L"rel\\bin\\item-manager.exe");
    EXPECT(itemManagerExe(L"rel\\") == L"rel\\bin\\item-manager.exe");
    EXPECT(itemManagerExe(L"").empty());

    // The port: the default unless the variable holds a valid one.
    EXPECT(itemManagerPort(L"") == L"8777");
    EXPECT(itemManagerPort(L"9001") == L"9001");
    EXPECT(itemManagerPort(L"0") == L"8777");
    EXPECT(itemManagerPort(L"65536") == L"8777");
    EXPECT(itemManagerPort(L"65535") == L"65535");
    EXPECT(itemManagerPort(L"80a") == L"8777");
    EXPECT(itemManagerPort(L"123456") == L"8777");
    EXPECT(itemManagerUrl(L"8777") == L"http://127.0.0.1:8777");

    // Both paths are quoted, so a folder with spaces survives.
    EXPECT(itemManagerCommandLine(L"a b\\pythonw.exe", L"a b\\im.py") == L"\"a b\\pythonw.exe\" \"a b\\im.py\"");

    // The button: on with the Rust exe alone, otherwise needs
    // Python and script, off without any of them.
    EXPECT(itemsButton(true, false, false).enabled);
    EXPECT(itemsButton(true, false, true).enabled);
    EXPECT(!itemsButton(false, false, true).enabled);
    EXPECT(std::strstr(itemsButton(false, false, true).tip, "Python") != nullptr);
    EXPECT(!itemsButton(false, true, false).enabled);
    EXPECT(std::strstr(itemsButton(false, true, false).tip, "missing") != nullptr);
    EXPECT(itemsButton(false, true, true).enabled);  // the Python fallback still works

    // Our servers: the url has exactly the shape the emulator accepts; relay-items.txt is a port number or "none".
    EXPECT(hostedItemsUrl(50123) == "http://127.0.0.1:50123");
    EXPECT(hostedItemsUrl(1) == "http://127.0.0.1:1" && hostedItemsUrl(65535) == "http://127.0.0.1:65535");
    EXPECT(hostedItemsUrl(0).empty() && hostedItemsUrl(65536).empty() && hostedItemsUrl(-5).empty());
    EXPECT(parseRelayItems("50123") == 50123 && parseRelayItems("50123\n") == 50123 && parseRelayItems(" 50123\r\n") == 50123);
    EXPECT(parseRelayItems("none") == 0 && parseRelayItems("none\n") == 0 && parseRelayItems("") == 0);
    EXPECT(parseRelayItems("0") == 0 && parseRelayItems("65536") == 0 && parseRelayItems("123456") == 0 && parseRelayItems("-5") == 0);
    EXPECT(parseRelayItems("80a") == 0 && parseRelayItems("1 2") == 0 && parseRelayItems("http://127.0.0.1:80") == 0);
    // Its button: on only when the server offers items; the not offered words are fixed; before a start it says how to begin.
    EXPECT(hostedItemsButton(true, true).enabled);
    EXPECT(!hostedItemsButton(true, false).enabled && std::strcmp(hostedItemsButton(true, false).tip, "Not available on this server yet.") == 0);
    EXPECT(!hostedItemsButton(false, false).enabled && std::strstr(hostedItemsButton(false, false).tip, "Start the game") != nullptr);
    EXPECT(relayItemsCannotBind("cannot-bind") && relayItemsCannotBind("cannot-bind\n") && relayItemsCannotBind(" cannot-bind\r\n"));
    EXPECT(!relayItemsCannotBind("none") && !relayItemsCannotBind("50123") && !relayItemsCannotBind("cannot bind") && !relayItemsCannotBind(""));
    EXPECT(parseRelayItems("cannot-bind") == 0);
    EXPECT(!hostedItemsButton(true, false, true).enabled &&
           std::strcmp(hostedItemsButton(true, false, true).tip, "TIM could not start on this PC. Close the game and press Play again.") == 0);
    EXPECT(std::strcmp(hostedItemsButton(true, false, false).tip, "Not available on this server yet.") == 0);  // none: unchanged
    EXPECT(hostedItemsButton(true, true, true).enabled);  // a port the file names wins
    EXPECT(!hostedItemsButton(false, false, true).enabled && std::strstr(hostedItemsButton(false, false, true).tip, "Start the game") != nullptr);
    EXPECT(std::strcmp(kRelayItemsFile, "relay-items.txt") == 0);

    // Start with the launcher: needs the setting and a working Items button (so never without a manager).
    EXPECT(startItemsWithGame(true, itemsButton(true, false, false)));
    EXPECT(!startItemsWithGame(false, itemsButton(true, false, false)));
    EXPECT(!startItemsWithGame(true, itemsButton(false, false, true)));
    EXPECT(!startItemsWithGame(true, itemsButton(false, true, false)));

    if (failures) return 1;
    std::puts("items_tests: ok");
    return 0;
}
