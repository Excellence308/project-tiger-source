// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Destiny.exe - playing on the hosted servers, the Windows side (see hosted_win.h). TLS certificates are always validated (no security
// flag is ever turned off) and redirects are never followed, as for "Send report".
#include "hosted_win.h"
#include "d1l/folders.h"

#include <sddl.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>

#include "d1l/session.h"
#include "d1l/ui_bridge.h"
#include "win_util.h"

#ifndef D1L_VERSION
#define D1L_VERSION ""
#endif

namespace d1_hosted {
bool localServersChosen();
namespace {

using d1lw::narrow;
using d1lw::widen;

// Leaked on purpose: a report worker that is still running when the launcher quits must not meet a destroyed mutex or string.
std::mutex& secretLockRef() {
    static std::mutex* m = new std::mutex;
    return *m;
}
std::string& rememberedNameRef() {
    static std::string* name = new std::string;
    return *name;
}
std::string& rememberedUrlRef() {
    static std::string* url = new std::string;
    return *url;
}

struct Handle {
    HINTERNET h = nullptr;
    explicit Handle(HINTERNET v = nullptr) : h(v) {}
    ~Handle() {
        if (h) WinHttpCloseHandle(h);
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

std::wstring keyFolder() {
    const std::wstring base = d1lw::envVar(L"LOCALAPPDATA");
    return d1l::userFolder(base);
}

// An owner-only security descriptor ("D:P(A;;FA;;;<this user's SID>)"): nobody else, no inherited entries. Null when it cannot be made.
PSECURITY_DESCRIPTOR ownerOnlyDescriptor() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return nullptr;
    DWORD need = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &need);
    std::vector<unsigned char> buf(need ? need : 1);
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (need && GetTokenInformation(token, TokenUser, buf.data(), need, &need)) {
        LPWSTR sidText = nullptr;
        if (ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid, &sidText)) {
            const std::wstring sddl = std::wstring(L"D:P(A;;FA;;;") + sidText + L")";
            LocalFree(sidText);
            if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sd, nullptr)) sd = nullptr;
        }
    }
    CloseHandle(token);
    return sd;
}

}  // namespace

std::wstring keyFilePath() {
    const std::wstring dir = keyFolder();
    return dir.empty() ? std::wstring() : dir + L"\\tester-key.txt";
}

std::string loadKey() {
    const std::wstring file = keyFilePath();
    if (file.empty()) return {};
    std::string bytes = d1lw::readFile(file);
    const d1l::KeyParse p = d1l::parseKeyFile(bytes);
    wipe(bytes);
    return p.ok ? p.key : std::string();
}

bool haveKey() {
    std::string key = loadKey();
    const bool any = !key.empty();
    wipe(key);
    return any;
}

void wipe(std::string& secret) {
    if (!secret.empty()) SecureZeroMemory(secret.data(), secret.size());
    secret.clear();
}

namespace {
std::atomic<unsigned> keyChangeCount{0};
}
unsigned keyChanges() { return keyChangeCount.load(); }

bool saveKey(const std::string& key, std::string& error) {
    if (!d1l::parseTesterKey(key).ok || d1l::parseTesterKey(key).key != key) {
        error = "The website gave an answer Destiny does not understand.";
        return false;
    }
    const std::wstring file = keyFilePath();
    if (file.empty()) {
        error = "Destiny cannot tell where to keep your sign-in on this PC.";
        return false;
    }
    std::string before = loadKey();
    const bool another = before != key;
    wipe(before);
    d1lw::makeDirs(keyFolder());
    SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, FALSE};
    PSECURITY_DESCRIPTOR sd = ownerOnlyDescriptor();
    sa.lpSecurityDescriptor = sd;  // null: the folder's own rights (this user's profile), as for every file Destiny keeps
    // Written beside the file, then renamed over it: a failure never leaves half a key, and the old key stays until the new one is in place.
    const std::wstring tmp = file + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, sd ? &sa : nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (sd) LocalFree(sd);
    if (f == INVALID_HANDLE_VALUE) {
        error = "Destiny could not keep your sign-in on this PC (Windows error " + std::to_string(GetLastError()) + ").";
        return false;
    }
    std::string bytes = d1l::keyFileText(key);
    DWORD put = 0;
    const BOOL wrote = WriteFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &put, nullptr);
    const BOOL flushed = wrote && FlushFileBuffers(f);
    const bool sizeOk = put == bytes.size();
    CloseHandle(f);
    wipe(bytes);
    if (!wrote || !flushed || !sizeOk || !MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        error = "Destiny could not keep your sign-in on this PC.";
        return false;
    }
    if (another) {
        ++keyChangeCount;
        forgetAccount();
    }
    return true;
}

d1l::Servers servers(bool testerMode) {
    const std::wstring appdata = d1lw::envVar(L"APPDATA");
    std::string value;
    if (!appdata.empty()) {
        const auto knobs = d1l::parseKnobs(d1lw::readFile(d1l::userFolder(appdata) + L"\\launcher.env"));
        if (const auto it = knobs.find(d1l::kKnobServers); it != knobs.end()) value = it->second;
    }
    return d1l::serversFor(value, testerMode);
}

d1l::LocalRelay localRelay() {
    const std::wstring appdata = d1lw::envVar(L"APPDATA");
    if (appdata.empty()) return {};
    const std::wstring file = d1l::userFolder(appdata) + L"\\launcher.env";
    const DWORD attrs = GetFileAttributesW(file.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        const DWORD e = GetLastError();
        // Not there is "not set"; a file that is there and cannot be looked at is not.
        return d1l::localRelayFromEnvFile({}, e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? d1l::EnvFile::Absent : d1l::EnvFile::Unreadable);
    }
    HANDLE f = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE || (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        return d1l::localRelayFromEnvFile({}, d1l::EnvFile::Unreadable);
    }
    std::string text;
    char buf[65536];
    DWORD got = 0;
    BOOL ok = TRUE;
    while ((ok = ReadFile(f, buf, sizeof buf, &got, nullptr)) && got) text.append(buf, got);
    CloseHandle(f);
    return d1l::localRelayFromEnvFile(text, ok ? d1l::EnvFile::Read : d1l::EnvFile::Unreadable);
}

bool localServersChosen() { return servers(true) == d1l::Servers::Hosted && localRelay().state != d1l::LocalRelay::State::Off; }

bool saveServers(d1l::Servers mode, std::string& error) {
    const std::wstring appdata = d1lw::envVar(L"APPDATA");
    if (appdata.empty()) {
        error = "Destiny cannot tell where to keep your settings on this PC.";
        return false;
    }
    const std::wstring dir = d1l::userFolder(appdata);
    const std::wstring file = dir + L"\\launcher.env";
    d1lw::makeDirs(dir);
    if (!d1lw::writeFile(file, d1l::setServersKnob(d1lw::readFile(file), mode))) {
        error = "Destiny could not save your servers choice on this PC.";
        return false;
    }
    return true;
}

namespace {

// One HTTPS request to the site with the key as a Bearer token: TLS 1.2/1.3 only, certificates always checked, no redirects, the answer
// read up to kRelayBodyMax bytes (+1, which makes an oversized answer recognisable). `status` 0 = no answer. `sendBody` (PUT) goes out as JSON.
struct HttpAnswer {
    int status = 0;
    std::string body, retryAfter;
};
HttpAnswer siteRequest(const wchar_t* method, const char* endpoint, const std::string& key, const std::string& sendBody) {
    HttpAnswer fail;  // status 0
    if (localServersChosen()) return fail;  // D1_LOCAL_RELAY_URL is set: no request to the website with the key, whatever the caller
    URL_COMPONENTSW u{};
    u.dwStructSize = sizeof u;
    u.dwSchemeLength = u.dwHostNameLength = u.dwUrlPathLength = u.dwExtraInfoLength = static_cast<DWORD>(-1);
    const std::wstring url = widen(endpoint);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return fail;
    const std::wstring host(u.lpszHostName, u.dwHostNameLength);
    const std::wstring path = std::wstring(u.lpszUrlPath, u.dwUrlPathLength) + std::wstring(u.lpszExtraInfo, u.dwExtraInfoLength);
    const std::wstring agent = widen(std::string("ProjectTigerLauncher/") + D1L_VERSION);
    Handle session(WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.h) return fail;
    WinHttpSetTimeouts(session.h, 10000, 10000, 15000, 15000);
    DWORD protocols = 0x00000800 /* TLS 1.2 */ | 0x00002000 /* TLS 1.3 */;
    // Older Windows lacks TLS 1.3: then TLS 1.2 alone. If that is refused too the request fails; the default protocols are never used.
    if (!WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof protocols)) {
        protocols = 0x00000800;
        if (!WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof protocols)) return fail;
    }
    Handle connect(WinHttpConnect(session.h, host.c_str(), u.nPort, 0));
    if (!connect.h) return fail;
    Handle request(WinHttpOpenRequest(connect.h, method, path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request.h) return fail;
    DWORD noRedirects = WINHTTP_DISABLE_REDIRECTS;  // a 3xx is an answer we do not follow
    if (!WinHttpSetOption(request.h, WINHTTP_OPTION_DISABLE_FEATURE, &noRedirects, sizeof noRedirects)) return fail;
    std::wstring header = L"Accept: application/json\r\n";
    if (!sendBody.empty()) header += L"Content-Type: application/json\r\n";
    if (!key.empty()) header += L"Authorization: Bearer " + widen(key);  // none when this PC has no key yet
    const BOOL sent = WinHttpSendRequest(request.h, header.c_str(), static_cast<DWORD>(-1),
                                         sendBody.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(sendBody.data()), static_cast<DWORD>(sendBody.size()),
                                         static_cast<DWORD>(sendBody.size()), 0);
    if (!header.empty()) SecureZeroMemory(header.data(), header.size() * sizeof(wchar_t));
    if (!sent || !WinHttpReceiveResponse(request.h, nullptr)) return fail;
    DWORD status = 0, size = sizeof status;
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size,
                             WINHTTP_NO_HEADER_INDEX)) {
        return fail;
    }
    wchar_t retry[64] = L"";
    DWORD retrySize = sizeof retry;
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CUSTOM, L"Retry-After", retry, &retrySize, WINHTTP_NO_HEADER_INDEX)) retry[0] = L'\0';
    HttpAnswer out;
    out.status = static_cast<int>(status);
    out.retryAfter = narrow(retry);
    while (out.body.size() <= d1l::kRelayBodyMax) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request.h, &avail) || avail == 0) break;
        char buf[4096];
        DWORD got = 0;
        if (!WinHttpReadData(request.h, buf, std::min<DWORD>(avail, sizeof buf), &got) || got == 0) break;
        out.body.append(buf, got);
    }
    return out;
}

}  // namespace

d1l::RelayAnswer fetchRelay(const std::string& key) {
    HttpAnswer a = siteRequest(L"GET", d1l::kRelayEndpoint, key, {});
    d1l::RelayAnswer answer = d1l::parseRelayAnswer(a.status, a.body, a.retryAfter);
    wipe(a.body);
    return answer;
}

d1l::ResetResult resetGuardian(const std::string& key) {
    if (localServersChosen()) return d1l::guardianResetAnswer(404, {});  // a local relay has no such call
    d1l::RelayAnswer answer = fetchRelay(key);
    if (answer.result != d1l::RelayResult::Ok) return {false, d1l::relayDialog(answer).text};
    std::string url = std::move(answer.url);
    if (url.rfind("wss://", 0) != 0) return d1l::guardianResetAnswer(0, {});
    HttpAnswer a = siteRequest(L"POST", ("https://" + url.substr(6)).c_str(), key, d1l::kGuardianResetBody);
    wipe(url);
    return d1l::guardianResetAnswer(a.status, a.body);
}

d1l::RelayAnswer ownKey(std::string& key) {
    static std::mutex one;  // two requests at the same moment must not make two players
    std::lock_guard<std::mutex> g(one);
    d1l::RelayAnswer answer;
    answer.result = d1l::RelayResult::Ok;
    key = loadKey();
    if (!key.empty()) return answer;
    HttpAnswer a = siteRequest(L"POST", d1l::kNewEndpoint, {}, {});
    answer = d1l::parseNewKey(a.status, a.body, a.retryAfter, key);
    wipe(a.body);
    std::string why;
    if (answer.result == d1l::RelayResult::Ok && !saveKey(key, why)) {  // never played with: the next Play would be somebody else
        wipe(key);
        answer = {};
        answer.result = d1l::RelayResult::Unknown;
        answer.message = why;
    }
    return answer;
}

namespace {
std::wstring keyBeforePath() { return keyFolder() + L"\\tester-key-before.txt"; }
bool moveKey(const std::wstring& from, const std::wstring& to) { return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH) != 0; }
bool isThere(const std::wstring& file) { return GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES; }
}  // namespace

bool setKeyAside() {
    const std::wstring file = keyFilePath();
    if (file.empty()) return false;
    const std::wstring before = keyBeforePath();
    if (isThere(before) && !moveKey(before, keyFolder() + L"\\tester-key-before-" + std::to_wstring(std::chrono::system_clock::now().time_since_epoch().count()) + L".txt")) return false;
    if (!moveKey(file, before)) return false;
    forgetAccount();
    return true;
}

d1l::LoginAnswer login(d1l::LoginOp op, const std::string& name, const std::string& password) {
    using Op = d1l::LoginOp;
    d1l::LoginAnswer out;
    std::string key = loadKey();
    if (op == Op::Create && key.empty()) {  // the account is for the Guardian of this PC, also before its first Play
        if (const d1l::RelayAnswer own = ownKey(key); own.result != d1l::RelayResult::Ok) {
            out.error = d1l::relayDialog(own).text;
            return out;
        }
    }
    if (key.empty() && op != Op::SignIn) return out;  // nobody is signed in
    const bool sends = op == Op::Create || op == Op::SignIn;
    std::string body = sends ? d1l::loginBody(name, password) : std::string();
    const char* const path = op == Op::Create ? "/create" : op == Op::SignIn ? "/sign-in" : op == Op::SignOut ? "/sign-out" : "";
    HttpAnswer a = siteRequest(op == Op::Look ? L"GET" : L"POST", (std::string(d1l::kLoginEndpoint) + path).c_str(), key, body);
    wipe(body);
    out = d1l::parseLogin(op, a.status, a.body);
    wipe(a.body);
    if (out.error.empty() && op == Op::SignIn && out.key != key) {
        const bool aside = out.kept && !key.empty();  // this PC's own Guardian: kept for the sign-out
        if (aside && !setKeyAside()) out.error = "Destiny could not keep your sign-in on this PC.";
        else if (!saveKey(out.key, out.error) && aside) moveKey(keyBeforePath(), keyFilePath());
    } else if (out.error.empty() && op == Op::SignOut) {
        const std::wstring file = keyFilePath();
        const bool back = isThere(keyBeforePath());
        if (back ? MoveFileExW(keyBeforePath().c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) : DeleteFileW(file.c_str())) {
            ++keyChangeCount;
            forgetAccount();
        } else {
            out.error = "Destiny could not keep your sign-in on this PC.";
        }
    }
    wipe(out.key);
    wipe(key);
    return out;
}

std::string friendsMessage(const std::string& key, const std::string& op, const std::string& name) {
    const bool get = op == "refresh";
    HttpAnswer a = siteRequest(get ? L"GET" : L"POST", (std::string(d1l::kFriendsEndpoint) + (get ? "" : "/" + op)).c_str(), key,
                               get ? std::string() : d1l::friendsRequestBody(name));
    std::string message = d1l::encodeFriendsMessage(a.status, a.body);
    wipe(a.body);
    return message;
}

std::string clanMessage(const std::string& key, const std::string& op, const std::string& name, const std::string& tag) {
    const bool get = op == "refresh";
    HttpAnswer a = siteRequest(get ? L"GET" : L"POST", (std::string(d1l::kClansEndpoint) + (get ? "" : "/" + op)).c_str(), key,
                               get ? std::string() : d1l::clanRequestBody(name, tag));
    std::string message = d1l::encodeClanMessage(a.status, a.body);
    wipe(a.body);
    return message;
}

d1l::AccountAnswer fetchAccount(const std::string& key) {
    HttpAnswer a = siteRequest(L"GET", d1l::kAccountEndpoint, key, {});
    d1l::AccountAnswer answer = d1l::parseAccountAnswer(a.status, a.body, a.retryAfter, false);
    wipe(a.body);
    return answer;
}

d1l::AccountAnswer putAccount(const std::string& key, const std::string& name, const std::string& start) {
    const std::string body = d1l::accountPutBody(name, start);
    if (body.empty()) {  // never sent: the dialog checks the rule first
        d1l::AccountAnswer a;
        a.result = d1l::AccountResult::Rejected;
        a.message = d1l::kNameHint;
        return a;
    }
    HttpAnswer a = siteRequest(L"PUT", d1l::kAccountEndpoint, key, body);
    d1l::AccountAnswer answer = d1l::parseAccountAnswer(a.status, a.body, a.retryAfter, true);
    wipe(a.body);
    return answer;
}

// --- the account's local copy (account.json) and the name for reports and the session --------------------------------------------

std::wstring accountFilePath() {
    const std::wstring dir = keyFolder();
    return dir.empty() ? std::wstring() : dir + L"\\account.json";
}

std::wstring accountBeforePath() {
    const std::wstring dir = keyFolder();
    return dir.empty() ? std::wstring() : dir + L"\\account-before.json";
}

bool loadAccountCache(d1l::Account& out) {
    out = {};
    const std::wstring file = accountFilePath();
    if (file.empty()) return false;
    return d1l::parseAccountCache(d1lw::readFile(file), out);
}

void forgetAccount() {
    d1l::Account a;
    if (loadAccountCache(a)) MoveFileExW(accountFilePath().c_str(), accountBeforePath().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

void saveAccountCache(const d1l::Account& a) {
    const std::wstring file = accountFilePath();
    if (file.empty() || a.name.empty()) return;
    d1lw::makeDirs(keyFolder());
    const std::wstring tmp = file + L".tmp";  // beside it, then renamed over: never half a file
    if (!d1lw::writeFile(tmp, d1l::accountCacheText(a)) || !MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
    }
}

void rememberAccountName(const std::string& name) {
    std::lock_guard<std::mutex> g(secretLockRef());
    rememberedNameRef() = name;
}

void rememberRelayUrl(const std::string& url) {
    std::lock_guard<std::mutex> g(secretLockRef());
    rememberedUrlRef() = url;
}

std::vector<std::string> secretsForRedaction() {
    std::vector<std::string> out;
    {
        std::lock_guard<std::mutex> g(secretLockRef());
        if (!rememberedUrlRef().empty()) out.push_back(rememberedUrlRef());
        if (!rememberedNameRef().empty()) out.push_back(rememberedNameRef());
    }
    {   // the Guardian name of the saved account (also when this run never asked) and of the key before it: a report must not carry them
        d1l::Account saved;
        if (loadAccountCache(saved)) out.push_back(saved.name);
        if (d1l::parseAccountCache(d1lw::readFile(accountBeforePath()), saved)) out.push_back(saved.name);
    }
    std::string key = loadKey();
    if (!key.empty()) out.push_back(key);
    wipe(key);
    return out;
}

std::wstring childEnvironment(const std::string& relayUrl, const std::string& playerName) {
    std::vector<std::wstring> current;
    if (LPWCH block = GetEnvironmentStringsW()) {
        for (const wchar_t* p = block; *p;) {
            const size_t n = wcslen(p);
            current.emplace_back(p, n);
            p += n + 1;
        }
        FreeEnvironmentStringsW(block);
    }
    // The Guardian name goes only when there is one (a valid name): without it the variable is dropped, and the session signs in as D1Guardian.
    current = d1l::withEnvEntry(current, d1l::kPlayerNameEnv, d1l::accountNameOk(playerName) ? widen(playerName) : std::wstring());
    return d1l::childEnvironmentBlock(current, d1l::kRelayUrlEnv, widen(relayUrl));
}

bool underWine() {
    static const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
    return wine;
}


}  // namespace d1_hosted
