// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Project Tiger launcher - playing on the project's hosted servers (the VPS): which servers a start uses, the tester key (its shape,
// its masking, its file), the answer of GET https://d1reimagined.com/api/tester/relay, the retry rules of the session script's exit
// codes 75 and 76, and the child environment block that carries the relay address. Portable (std only, no Windows calls), unit tested.
// The WinHTTP call, the key file and the dialogs are src/hosted_win.cpp and the screens.
//
// Secrets: the tester key and the relay address are never logged, shown in full after saving, put in a report, on a command line or in
// this process' environment. Nothing in this header formats either into a message.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace d1l {

// --- which servers a start uses (shared contract, rule A) --------------------------------------------------------------------
// launcher.env D1_SERVERS ("local" or "hosted") decides when it is set and not empty; otherwise a tester release is hosted and a
// developer checkout is local. An environment variable of the same name is never read. A value that is neither word (after trimming
// blanks, ignoring case) is the same as no value: the script side rejects it, the launcher keeps to the default for the window.
enum class Servers { Local, Hosted };
constexpr const char* kKnobServers = "D1_SERVERS";
Servers serversFor(std::string_view knobValue, bool testerMode);
// Under Wine or Proton (Linux) This PC's servers cannot run: they need Windows. `wine` is the launcher's detection (hosted_win.cpp,
// d1_hosted::underWine(); a test passes it in). "" when This PC can be chosen, else the one line that says why.
constexpr const char* kThisPcNeedsWindows = "This PC needs Windows. On Linux, play on Our servers.";
const char* thisPcBlockedReason(bool wine);
const char* serversKnobValue(Servers s);  // "local" / "hosted"
// Updates or adds D1_SERVERS in `envText` (preserving other launcher.env entries).
std::string setServersKnob(std::string_view envText, Servers mode);

// --- the identity ("tester key") ---------------------------------------------------------------------------------------------
// Who this PC is on our servers. The launcher gets it by itself at the first Play (kNewEndpoint); no player asks for it, sees it or types it.
// d1t_ and 32 Crockford base32 characters (0-9 and A-Z without I, L, O, U): 36 characters.
constexpr const char* kKeyPrefix = "d1t_";
constexpr std::size_t kKeyLength = 36;
struct KeyParse {
    bool ok = false;
    std::string key;  // the key as it is stored: prefix d1t_, the rest in capitals; "" unless ok
};
// Blanks, quotes (straight, curly and the backtick Discord uses for code) and a byte order mark around it are
// removed (older releases kept pasted ones), lower case is accepted and raised (the prefix stays d1t_). Nothing is looked up: a key that has the right shape is "ok".
KeyParse parseTesterKey(std::string_view text);
// tester-key.txt: the key and one line end, UTF-8 without a byte order mark. Reading it back: the first line, the same rules.
std::string keyFileText(std::string_view key);
KeyParse parseKeyFile(std::string_view bytes);

// --- the relay address request ----------------------------------------------------------------------------------------------
constexpr const char* kRelayEndpoint = "https://d1reimagined.com/api/tester/relay";
constexpr std::size_t kRelayBodyMax = 16 * 1024;  // the answer is read up to this many bytes
constexpr std::size_t kRelayUrlMax = 512;
constexpr std::size_t kServerMessageMax = 200;  // characters shown from the server's "message"
// wss:// then at least one character; at most 512 bytes; printable ASCII only, no blanks, no quotes (" ' `), no control characters.
bool relayUrlOk(std::string_view url);
// The server's text made safe to show: invalid UTF-8, control characters (also line ends and tabs), the Unicode line and paragraph
// separators and the bidirectional overrides are removed, runs of blanks become one, the ends are trimmed, and it is cut at
// kServerMessageMax characters (with "..." when it was longer).
std::string cleanServerMessage(std::string_view raw);

// --- the Project Tiger account (your Guardian on another PC) -------------------------------------------------------------
// A name and a password, never needed to play. kLoginEndpoint: GET (who is signed in), POST /create, /sign-in and /sign-out, this PC's key
// as the Bearer token (website/worker/player-accounts.mjs has the contract). Name, password, recovery code and key are never logged, written
// (but the key into tester-key.txt) or put in a report.
constexpr const char* kNewEndpoint = "https://d1reimagined.com/api/tester/new";
constexpr const char* kLoginEndpoint = "https://d1reimagined.com/api/account";
// The words, the same as in linux/d1_identity.py (tests/test_identity.py compares them).
constexpr const char* kLoginTitle = "Project Tiger account";
constexpr const char* kLoginAbout = "You need no account to play. With one you can play your Guardian on another PC and use the players' pages on the website.";
constexpr const char* kLoginOther = "Create account is for the Guardian on this PC. Sign in brings your account's Guardian here: another Guardian that this PC has stays stored, and is back when you sign out.";
constexpr const char* kLoginCode = "Your account is made. This is its recovery code, for when you forget the password. It is shown only now, so write it down:";
constexpr const char* kLoginLost = "If you lose both the password and the recovery code, nobody can get into the account any more, not even we.";
constexpr const char* kLoginDone = "You are signed in. The next Play is with your account's Guardian.";
constexpr const char* kLoginManage = "Change the password, sign out on all PCs or delete the account on the website.";
constexpr const char* kLoginOutBack = "You are signed out. The Guardian this PC had before is back.";
constexpr const char* kLoginOutNew = "You are signed out. The next Play here starts a new Guardian. Sign in again to get yours back.";
constexpr const char* kLoginWebsite = "https://d1reimagined.com/account";
constexpr const char* kLoginChoice = "Sign in brings back the Guardian of your Project Tiger account. Start new makes a new one and deletes nothing.";
enum class LoginOp { Look, Create, SignIn, SignOut };
struct LoginAnswer {
    std::string error;     // why not, one plain sentence; "" when it worked
    std::string name;      // who is signed in, "" for nobody
    std::string key;       // SignIn: this PC's own key for the account's Guardian; a secret
    std::string recovery;  // Create: shown once; a secret
    bool kept = false;     // SignIn: the key this PC had still has a Guardian of its own
};
// `status` 0 = no connection. An answer without what the request is for (the key, the code) is an error.
LoginAnswer parseLogin(LoginOp op, int status, std::string_view body);
std::string loginBody(std::string_view name, std::string_view password);

// --- your own local servers (D1_LOCAL_RELAY_URL) ------------------------------------------------------------------------------
// launcher.env D1_LOCAL_RELAY_URL=<address> points Play at a relay the tester runs on this PC (the local servers kit) instead of the
// hosted one: the launcher then does not ask the website for an address, and uses this one exactly as it uses the website's. Accepted:
// ws:// or wss:// (any letter case), a host that is exactly 127.0.0.1, localhost or [::1], an optional :port of 1 to 5 digits with a value of
// 1 to 65535 (leading zeros allowed; the default is 80 for ws and 443 for wss), then nothing or a path starting with /; no user info, '?' or
// '#' before the path. Printable ASCII only, no blanks, quotes or backslash, at most 512 bytes. A plain ws:// to any other host is never
// accepted (the tester key would cross the network in clear). d1-relay's url_allowed and the session scripts hold the same rule for ws://.
constexpr const char* kKnobLocalRelay = "D1_LOCAL_RELAY_URL";
struct LocalRelay {
    enum class State { Off, Active, Rejected };
    State state = State::Off;  // Off: no value (missing, empty or blanks)
    std::string url;           // Active: the address, scheme and host in lower case, the rest as given
    std::string hostPort;      // Active: "host:port" for the Home label ("[::1]:8475"; the default port filled in)
    std::string reason;        // Rejected: plain words, never the address
};
LocalRelay parseLocalRelay(std::string_view knobValue);
// The whole launcher.env: Absent (no file) is Off; Unreadable (the file exists and cannot be read) and a file that is UTF-16 (a byte order
// mark, or NUL bytes) are Rejected, as is a line whose key is D1_LOCAL_RELAY_URL in any other letter case (also with blanks around the =):
// a setting that is there but would be missed is never taken for "not set". Otherwise the last D1_LOCAL_RELAY_URL line goes to parseLocalRelay.
enum class EnvFile { Absent, Unreadable, Read };
LocalRelay localRelayFromEnvFile(std::string_view text, EnvFile file);
// The Home line for a rejected value.
std::string localServersRejectedBanner(std::string_view reason);
// "Servers: your own local servers (<host:port>)": shown on Home whenever a local address is active.
std::string localServersLabel(std::string_view hostPort);
// The Play error for a rejected value: "D1_LOCAL_RELAY_URL in launcher.env is not a local address: <reason>".
std::string localRelayRejectedText(std::string_view reason);

// --- friends (GET/POST <site>/api/friends, the tester key as the Bearer token) ----------------------------------------------------
constexpr const char* kFriendsEndpoint = "https://d1reimagined.com/api/friends";
constexpr const char* kClansEndpoint = "https://d1reimagined.com/api/clans";

// A Retry-After header (seconds) as whole minutes, rounded up, at least 1; 0 for no number (a date, empty, too long).
int retryAfterMinutesOf(std::string_view header);

enum class RelayResult { Ok, KeyRefused, TooMany, Paused, Unreachable, Unknown };
struct RelayAnswer {
    RelayResult result = RelayResult::Unreachable;
    int status = 0;            // the HTTP status, 0 when there was no answer
    std::string url;           // the address: only for Ok. Never printed or stored anywhere but the child environment
    std::string message;       // the server's "message", cleaned ("" when none)
    std::string tester;        // Ok: the tester id from "tester" when it is valid (d1l/tester_id.h), else ""; never fails the start
    int retryAfterMinutes = 0; // 429: Retry-After in whole minutes, rounded up, at least 1; 0 when the answer gave none
};
// `status` 0 = no connection. 200 needs {"relay_url": <valid address>} (else Unknown) and also reads "tester" (kept only when a valid tester id); 401 and 403 KeyRefused; 429 TooMany; 503 Paused;
// anything else Unknown. `body` is read up to kRelayBodyMax bytes (a longer answer is Unknown on a 200 and has no message otherwise).
// `retryAfter` is the Retry-After header (seconds; a date is ignored).
RelayAnswer parseRelayAnswer(int status, std::string_view body, std::string_view retryAfter);
// The answer of kNewEndpoint (POST, nothing sent): Ok puts the key in `key`; anything else reads as parseRelayAnswer does.
RelayAnswer parseNewKey(int status, std::string_view body, std::string_view retryAfter, std::string& key);
// The dialog for a refusal: `whoAreYou` says it offers "Sign in" and "Start new" (the servers do not know this PC's Guardian).
// Ok has no dialog (empty text).
constexpr const char* kUnknownGuardianText = "Our servers do not know the Guardian on this PC. Press Play to sign in or to start new.";
struct RelayDialog {
    std::string title, text;
    bool whoAreYou = false;
};
RelayDialog relayDialog(const RelayAnswer& a);

// --- "Start over" on Our servers (POST on the relay's own address, the tester key as the Bearer token) -------------------------
// The words are linux/d1-launcher.py's and the Servers page's.
struct ResetResult {
    bool done = false;
    std::string text;  // what worked, or why not
};
// A Guardian's server: this-pc or ours. Its name in a sentence, "" for anything else.
std::string guardianWhere(std::string_view server);
constexpr const char* kGuardianResetBody = R"({"server":"ours"})";
// `status` 0 = no answer. A server that does not know the call gives "not available on this server yet" and nothing else.
ResetResult guardianResetAnswer(int status, std::string_view body);
std::string guardianResetAsk(std::string_view server);  // the question before it, for This PC's too

// --- exit codes 75 and 76 of the session script ------------------------------------------------------------------------------
constexpr unsigned long kExitServersFull = 75;  // the relay said "refused: server full" (also while Our servers are paused for an update)
constexpr unsigned long kExitKeyNew = 76;       // the relay said "refused: unknown key": the VPS has not learned a new key yet
constexpr int kFullWaitSeconds = 30;
constexpr int kKeyNewWaitSeconds = 5;
constexpr int kKeyNewMaxSeconds = 180;  // all the waiting for a new key, then the "who are you" dialog
enum class RetryKind { None, Full, KeyNew };
RetryKind retryKindForExit(unsigned long exitCode);
struct RetryStep {
    bool retry = false;     // wait and start again (false: give up; for KeyNew that is the "who are you" dialog)
    int waitSeconds = 0;
};
// `retriesDone`: how many times this kind has already started the script again in this Play. Full never gives up (until Cancel).
RetryStep nextRetry(RetryKind kind, int retriesDone);
// Whole seconds left of a wait of `waitSeconds` after `elapsedMs` (rounded up, never below 0).
int secondsLeft(int waitSeconds, long long elapsedMs);
// The two lines of the waiting screen: the title, and the sentence with the countdown.
std::string retryTitle(RetryKind kind);
std::string retryText(RetryKind kind, int secondsLeft);
// A hosted start that has run this long with no emulator yet is waiting on our servers (the connection program waits up to about 5 minutes
// for the servers to set up the session); the detail line then says so in plain words instead of leaving a bare counter. "" before that,
// and once the emulator has started.
constexpr int kHostedSlowSeconds = 20;
std::string hostedWaitDetail(long long secondsSinceStart, bool emulatorStarted);
// The start screen's line once the boot wrote that the emulator is still preparing its graphics (`bootProgress`: the run's
// boot-progress.log); "" until then. linux/d1-launcher.py shows the same sentence.
std::string graphicsWaitDetail(std::string_view bootProgress);
std::string nobodyAnswersDetail(std::string_view bootProgress);  // Our servers don't answer, and no player's PC can take over yet
// How the connection is while the game runs, from the last "d1-relay: connection ..." line of relay.log: "Connection: Unsteady (why)". "" without one.
std::string connectionDetail(std::string_view relayLog);

// --- the child's environment -----------------------------------------------------------------------------------------------
constexpr const wchar_t* kRelayUrlEnv = L"D1_LAUNCHER_RELAY_URL";
// An environment block (NAME=value entries, each ending in a NUL, one more NUL at the end) made of `current` (entries as
// GetEnvironmentStringsW lists them, without the final NUL) plus NAME=value; an entry of the same NAME (any case) is dropped first.
// Entries are sorted by name (case-insensitively), as CreateProcess documents. Only for CreateProcess's lpEnvironment: this process'
// own environment is never changed.
std::wstring childEnvironmentBlock(const std::vector<std::wstring>& current, std::wstring_view name, std::wstring_view value);

// --- text from the script's output that a window shows ------------------------------------------------------------------------
// The start screen's last log line: nothing in hosted mode (the caller shows its own words), the line with the secrets hidden otherwise.
std::string windowLogLine(std::string_view line, bool hostedMode, const std::vector<std::string>& secrets);
// The boot script's refusal line "The game's emulator ..." or "Refusing: Windows would not start <program> ..." (a security program blocked
// it), fit to show; "" for any other refusal.
std::string emulatorRefusalLine(std::string_view refused, const std::vector<std::string>& secrets);
// After a failed start in tester mode the Setup screen opens behind the dialog when the boot left a refusal (`refused`, boot-refused.txt) or
// an error (`bootErr`), except when the refusal is one of those two lines: Setup is not the problem.
bool setupOpensAfterFailure(bool tester, std::string_view refused, std::string_view bootErr);
// The start-failure dialog. First, when `emulatorLog` (the emulator log of this run, may be empty) has a known fatal line (d1l::fatalExplanation),
// that table's explanation alone, never the log line, in either mode. Else in hosted mode: the first line of `refused` when it is one of those
// two (the boot script's fixed wording; hidden secrets, 300 characters at most, 600 for a blocked program, refused if it holds a path, address
// or key), with a sentence asking for a bug report after the emulator's, or else one plain sentence and no log text; otherwise startFailureText with the secrets hidden.
std::string windowFailureText(std::string_view refused, std::string_view bootErr, std::string_view logTail, std::string_view logPath,
                              bool tester, bool hostedMode, const std::vector<std::string>& secrets, std::string_view emulatorLog = {});
// Whether the start script's log tail holds its refusal for a game or servers of this install that are still running (the fixed wording of
// Start-D1Session.ps1). That is the player's own situation, not a crash: the window says one fixed sentence (no paths) and no crash report is filed.
bool installStillRunningRefusal(std::string_view logTail);
// The dry-run problem lines of the preflight dialog: secrets hidden; in hosted mode also without a line that names the servers.
std::string windowProblemLines(std::string_view lines, bool hostedMode, const std::vector<std::string>& secrets);

// --- why a session on our servers ended -------------------------------------------------------------------------------------
// After the game closed: what the connection program (d1-relay) wrote to relay.log and relay.err.log says whether the servers ended
// the session for good. The outcome is the last "d1-relay: ended: ..." or "d1-relay: refused: ..." line that comes after a
// "d1-relay: ready ..." line (a refusal before any ready line is a failed start, which has its own dialogs). No such line: a normal end.
// Only fixed words are ever shown: nothing from the logs is echoed.
enum class SessionEnd { Normal, StaffEnded, Replaced, UnknownKey, ServerFull, Other };
SessionEnd sessionEndKind(std::string_view relayLog, std::string_view relayErr);
// A fixed word for the launcher's event log ("" for Normal).
const char* sessionEndWord(SessionEnd kind);
// The dialog text for the player ("" for Normal).
std::string sessionEndedText(SessionEnd kind);
std::string sessionEndedText(std::string_view relayLog, std::string_view relayErr);

}  // namespace d1l
