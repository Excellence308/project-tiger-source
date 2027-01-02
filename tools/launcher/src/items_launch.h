// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Destiny.exe - the "Open TIM" and "Give items" buttons: starts tools/item_manager with the release's own Python
// (no console window), opens it in the browser, and stops it when the launcher exits. Self-contained: home_ui.cpp
// only asks `button()` for the look of the button and calls `open()` when it is pressed.
#pragma once

#include <string>

#include "d1l/items_path.h"

namespace d1items {

// Our servers: the item manager is reached through the relay client's own listener on 127.0.0.1 (the launcher chooses the port; the start script
// tells the relay client and writes relay-items.txt in the run folder once the server has said whether it offers items).
// A free local port (bound on 127.0.0.1 and closed again; one retry), remembered as this session's items port. 0: none found. Clears any earlier state.
int hostedBegin();
// The run folder the start log named (the folder relay-items.txt is read from).
void hostedRunFolder(const std::wstring& folder);
// The session ended or never started: no port, no address, the button back to idle.
void hostedEnd();
// "http://127.0.0.1:<port>" for the session's port (what the game's D1_ITEMS_URL is), "" when there is none.
std::string hostedUrl();

// Whether the button is on and what its tooltip says (ourServers: the launcher's servers are "ours").
d1l::ItemsButton button(bool ourServers);

// Starts the item manager if it is not already running (it opens the browser itself once it is ready, which on
// the first start is after the one-time download of the item names), or just opens the page when it is. A problem
// is shown in a message box. Safe to call again. `tim`: TIM (/tim/), which is all Our servers have; else the page that gives items.
void open(bool tim);

// A Play on This PC brings it along: the same start as open(), but quiet (no message box, and the page is not opened; F10 > Tester
// opens it), when d1l::startItemsWithGame says so.
bool autoStart();  // false: the bundled Python did not run
// "http://127.0.0.1:<port>" of this launcher's own item manager while it runs (the game's D1_ITEMS_URL on This PC), else "".
std::string localUrl();
// Ends the one autoStart() started; one the player opened stays. Called when the session is over, so an update or Start over finds nothing running.
void endWithGame();

// Whether an item manager is up: this launcher's, or one that answers on its port.
bool isUp();

// Ends the item manager started by open(), by its process id. Called at exit automatically; safe to call twice.
void stop();

}  // namespace d1items
