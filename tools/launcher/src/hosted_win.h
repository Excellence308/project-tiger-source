// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Destiny.exe - playing on the hosted servers, the Windows side (the pure parts are d1l/hosted.h): which servers a start uses, the tester
// key file, the request for the relay address and the child environment. The key and the address are never logged, shown in full after
// saving, put in a report, on a command line or in this process' environment.
#pragma once

#include <windows.h>

#include <atomic>
#include <string>
#include <vector>

#include "d1l/account.h"
#include "d1l/hosted.h"

namespace d1_hosted {

// %LOCALAPPDATA%\d1reimagined\tester-key.txt ("" when LOCALAPPDATA is not set).
std::wstring keyFilePath();

// The saved key as the screens show it: `present` when a file holds a key of the right shape, `masked` its masked text.
struct KeyState {
    bool present = false;
    std::string masked;
};
KeyState keyState();
// The saved key for a request ("" when none). The caller wipes the string after use (wipe()).
std::string loadKey();
// Replaces the key file atomically (a temporary file beside it, then a rename), readable by this Windows user only. `key` must have the
// shape parseTesterKey gives. False with `error` (plain words, never the key) when it could not be kept.
// A key that differs from the one before also sets the kept account aside (forgetAccount) and counts in keyChanges().
bool saveKey(const std::string& key, std::string& error);
// How often this run saved another key: an account answer asked for before the last change is about another account.
unsigned keyChanges();
void wipe(std::string& secret);

// True under Wine or Proton (ntdll.dll exports wine_get_version). Looked up once. The decisions that use it take the bool (d1l::thisPcBlockedReason).
bool underWine();

// The servers a start uses: launcher.env D1_SERVERS when set, else the mode's default (d1l::serversFor).
d1l::Servers servers(bool testerMode);
// launcher.env D1_LOCAL_RELAY_URL (d1l::parseLocalRelay): Off when the line is missing or empty. Read at each call.
d1l::LocalRelay localRelay();
// True when the hosted servers are chosen and D1_LOCAL_RELAY_URL is set (valid or not): every request to the website that carries the tester key
// (the relay address, the account) is then not made at all (siteRequest answers "no connection").
bool localServersChosen();
// launcher.env D1_TEST_RELAY_URL (d1l::testRelayFromEnvText): the Test server's address; "" when not set or not valid. Read at each call.
std::string testRelay();
// Saves D1_SERVERS in %APPDATA%\d1reimagined\launcher.env, preserving all other settings.
bool saveServers(d1l::Servers mode, std::string& error);

// The relay address request (blocking; use a worker thread). `key` is sent as a Bearer token and nothing else is sent. TLS certificates are
// always checked, redirects are not followed, the answer is read up to d1l::kRelayBodyMax bytes. A failure to connect is status 0.
d1l::RelayAnswer fetchRelay(const std::string& key);

// Sign in with Discord (blocking; use a worker thread; the same request rules as fetchRelay). startLink is a POST with no body and no key.
// pollLink sends the poll token as the Bearer token and nothing else. openLink opens `link` in the browser only when d1l::linkUrlOk(link).
d1l::LinkStart startLink();
d1l::LinkPoll pollLink(const std::string& poll);
bool openLink(const std::string& link);

// Friends on our servers (blocking; use a worker thread; the same request rules as fetchRelay). `op` is "refresh" (GET) or request / accept /
// decline / remove (POST {"name"}). The result is the "state/friends" bridge message (d1l::encodeFriendsMessage), never an empty string.
std::string friendsMessage(const std::string& key, const std::string& op, const std::string& name);

// The account on our servers (blocking; use a worker thread; the same request rules as fetchRelay). GET never changes anything. PUT creates the
// account (`start` "fresh" or "geared") or renames it (`start` empty). The key is sent as a Bearer token and appears nowhere else.
d1l::AccountAnswer fetchAccount(const std::string& key);
d1l::AccountAnswer putAccount(const std::string& key, const std::string& name, const std::string& start);
// %LOCALAPPDATA%\d1reimagined\account.json: {"name","account","start"}, display only (never the key). False when there is none or it is not valid.
bool loadAccountCache(d1l::Account& out);
void saveAccountCache(const d1l::Account& a);
// account.json becomes account-before.json: no screen and no Play uses it any more, but earlier logs hold that name and reports go on hiding it.
void forgetAccount();
// The Guardian name of this run, kept in memory so reports hide it (the saved account's name is hidden too). Empty clears it.
void rememberAccountName(const std::string& name);

// The relay address of this run, kept in memory only (never on disk), so the redaction of reports knows it. Empty clears it.
void rememberRelayUrl(const std::string& url);
// What reports must hide: the saved key and the address remembered. Never logged or shown.
std::vector<std::string> secretsForRedaction();

// The environment block of a child (this process' environment plus D1_LAUNCHER_RELAY_URL=<url>, and D1_PLAYER_NAME=<name> when `playerName`
// is a valid Guardian name; a D1_PLAYER_NAME of this process' own is dropped otherwise), for CreateProcess with CREATE_UNICODE_ENVIRONMENT.
// This process' own environment is not changed.
std::wstring childEnvironment(const std::string& relayUrl, const std::string& playerName = {});

// Opens the project's Discord invite (https://d1reimagined.com/discord) in the browser.
void openDiscordInvite();

}  // namespace d1_hosted
