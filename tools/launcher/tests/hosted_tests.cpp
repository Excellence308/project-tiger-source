// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Unit tests for playing on the hosted servers (d1l/hosted.h and the hosted parts of d1l/setup.h and d1l/report.h): the mode rule, the
// tester key (shape, trimming, masking, file), the relay answer parser with hostile bodies, the retry decisions of exit codes 75 and 76,
// the child environment block, the redaction of the key and the address, and the Setup logic that follows the script's own list of
// checks. Synthetic text only: the key and the address below are made up. Nothing here touches the network. Run: build.ps1 -Test.
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

#include "d1l/hosted.h"
#include "d1l/report.h"
#include "d1l/setup.h"

namespace {
int failures = 0;
void expect(bool ok, const char* what, int line) {
    if (!ok) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
        ++failures;
    }
}
#define EXPECT(cond) expect((cond), #cond, __LINE__)
bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

std::size_t codePoints(const std::string& s) {
    std::size_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

d1l::CheckResult chk(const char* id, bool ok) { return {id, ok, "detail", ok ? "" : "fix"}; }
// The hosted list of rule E.
std::vector<d1l::CheckResult> hostedList() {
    std::vector<d1l::CheckResult> c;
    for (const char* id : {"pwsh", "game", "eboot_pin", "param_sfo", "packages", "emulator", "emulator_config", "relay"}) c.push_back(chk(id, true));
    return c;
}
}  // namespace

int main() {
    using namespace d1l;
    const std::string kKey = "d1t_0123456789ABCDEFGHJKMNPQRSTVWXYZ";  // made up
    const std::string kUrl = "wss://relay.example.test/ws/abc123";    // made up

    // --- the mode rule (A).
    EXPECT(serversFor("", true) == Servers::Hosted);
    EXPECT(serversFor("", false) == Servers::Local);
    EXPECT(serversFor("local", true) == Servers::Local);
    EXPECT(serversFor("hosted", false) == Servers::Hosted);
    EXPECT(serversFor("  Hosted \t", false) == Servers::Hosted);
    EXPECT(serversFor("LOCAL", true) == Servers::Local);
    EXPECT(serversFor("bogus", true) == Servers::Hosted);  // an unknown word is no value
    EXPECT(serversFor("bogus", false) == Servers::Local);
    EXPECT(std::string(serversKnobValue(Servers::Hosted)) == "hosted" && std::string(serversKnobValue(Servers::Local)) == "local");
    EXPECT(std::string(kKnobServers) == "D1_SERVERS");
    {
        const std::string added = setServersKnob("", Servers::Local);
        EXPECT(has(added, "D1_SERVERS=local"));
        const std::string preserved = setServersKnob("D1_FPS=60\nD1_SERVERS=hosted\nD1_DISCORD=0\n", Servers::Local);
        EXPECT(has(preserved, "D1_SERVERS=local") && has(preserved, "D1_FPS=60") && has(preserved, "D1_DISCORD=0"));
        const std::string back = setServersKnob(preserved, Servers::Hosted);
        EXPECT(has(back, "D1_SERVERS=hosted") && !has(back, "D1_SERVERS=local") && has(back, "D1_FPS=60"));
    }

    // --- the key: shape, trimming, case.
    {
        KeyParse p = parseTesterKey(kKey);
        EXPECT(p.ok && p.key == kKey);
        p = parseTesterKey("  \"" + kKey + "\"\r\n");
        EXPECT(p.ok && p.key == kKey);
        p = parseTesterKey("'" + kKey + "'");
        EXPECT(p.ok && p.key == kKey);
        p = parseTesterKey("`" + kKey + "`");
        EXPECT(p.ok && p.key == kKey);
        p = parseTesterKey("\xE2\x80\x9C" + kKey + "\xE2\x80\x9D");
        EXPECT(p.ok && p.key == kKey);
        p = parseTesterKey("\xEF\xBB\xBF" + kKey + "\xC2\xA0");
        EXPECT(p.ok && p.key == kKey);
        std::string lower = kKey;
        for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        p = parseTesterKey(lower);
        EXPECT(p.ok && p.key == kKey);  // raised; the prefix stays d1t_
        p = parseTesterKey("D1T_" + kKey.substr(4));
        EXPECT(p.ok && p.key == kKey);
        for (const std::string& bad : {std::string(), std::string(" \"\" "), std::string("hello world"), "d1x_" + kKey.substr(4), std::string("d1t_0123"), std::string("d1"), kKey + "0",
                                       std::string(100000, 'd'), "d1t_" + std::string(100000, '0'), std::string("d1t_0123456789ABCDEFGHJKMNPQRSTVWXYI"),  // I is not Crockford
                                       std::string("d1t_0123456789ABCDEFGHJKMNPQRSTVWXYO"), std::string("d1t_0123456789ABCDEF GHJKMNPQRSTVWXY"), std::string("d1t_0123456789ABCDEFGHJKMNPQRSTVWX\nZ")}) {
            EXPECT(!parseTesterKey(bad).ok && parseTesterKey(bad).key.empty());
        }
    }

    // --- the file, and the answer to the first Play of a PC.
    {
        EXPECT(keyFileText(kKey) == kKey + "\n");
        EXPECT(parseKeyFile(keyFileText(kKey)).ok && parseKeyFile(keyFileText(kKey)).key == kKey);
        EXPECT(parseKeyFile("\xEF\xBB\xBF" + kKey + "\r\nsecond line").ok);
        EXPECT(!parseKeyFile("").ok && !parseKeyFile("\n").ok && !parseKeyFile("nonsense\n").ok);
        std::string key;
        EXPECT(parseNewKey(200, "{\"key\":\"" + kKey + "\",\"tester\":\"t01234567\"}", "", key).result == RelayResult::Ok && key == kKey);
        key.clear();
        for (const char* bad : {"", "{}", "[]", "{\"key\":7}", "{\"key\":\"d1t_short\"}"}) EXPECT(parseNewKey(200, bad, "", key).result == RelayResult::Unknown && key.empty());
        EXPECT(parseNewKey(0, "", "", key).result == RelayResult::Unreachable && parseNewKey(503, "", "", key).result == RelayResult::Paused);
        const RelayAnswer many = parseNewKey(429, "{\"message\":\"Too many.\"}", "3600", key);
        EXPECT(many.result == RelayResult::TooMany && many.message == "Too many." && key.empty());
        EXPECT(relayDialog(parseNewKey(403, "{\"error\":\"refused\",\"message\":\"Ask us.\"}", "", key)).whoAreYou);
        RelayAnswer unsaved;  // the key could not be kept: this PC's own words
        unsaved.result = RelayResult::Unknown;
        unsaved.message = "No room.";
        EXPECT(relayDialog(unsaved).text == "No room.");
    }

    // --- the address: shape.
    EXPECT(relayUrlOk(kUrl));
    EXPECT(!relayUrlOk("ws://relay.example.test/x"));
    EXPECT(!relayUrlOk("https://relay.example.test/x"));
    EXPECT(!relayUrlOk("WSS://relay.example.test/x"));
    EXPECT(!relayUrlOk("wss://"));
    EXPECT(!relayUrlOk("wss:///x"));
    EXPECT(!relayUrlOk(""));
    EXPECT(!relayUrlOk("wss://relay.example.test/a b"));
    EXPECT(!relayUrlOk("wss://relay.example.test/a\"b"));
    EXPECT(!relayUrlOk("wss://relay.example.test/a'b"));
    EXPECT(!relayUrlOk("wss://relay.example.test/a`b"));
    EXPECT(!relayUrlOk(std::string("wss://relay.example.test/a\0b", 28)));
    EXPECT(!relayUrlOk("wss://relay.example.test/a\x07" "b"));
    EXPECT(!relayUrlOk("wss://relay.example.test/a\x7F" "b"));
    EXPECT(!relayUrlOk("wss://relay.example.test/a\xC3\xA9"));
    EXPECT(!relayUrlOk("wss://relay.example.test/a\tb") && !relayUrlOk("wss://relay.example.test/a\nb"));
    EXPECT(relayUrlOk("wss://" + std::string(kRelayUrlMax - 6, 'a')));      // exactly 512
    EXPECT(!relayUrlOk("wss://" + std::string(kRelayUrlMax - 5, 'a')));     // 513

    // --- the answer parser.
    {
        const std::string good = "{\"relay_url\":\"" + kUrl + "\"}";
        RelayAnswer a = parseRelayAnswer(200, good, "");
        EXPECT(a.result == RelayResult::Ok && a.url == kUrl && a.status == 200);
        a = parseRelayAnswer(200, "{\"relay_url\":\"" + kUrl + "\",\"extra\":[1,2,{\"a\":null}]}", "");
        EXPECT(a.result == RelayResult::Ok);
        EXPECT(relayDialog(a).text.empty());
        EXPECT(a.tester.empty());  // no "tester" in the answer: still Ok
        // the tester id: kept when valid, empty when not; a bad or missing one never changes the start
        a = parseRelayAnswer(200, "{\"relay_url\":\"" + kUrl + "\",\"tester\":\"t0abc1234\"}", "");
        EXPECT(a.result == RelayResult::Ok && a.url == kUrl && a.tester == "t0abc1234");
        for (const std::string& bad : {std::string("\"\""), std::string("\"T0ABC1234\""), std::string("\"t0abc123\""), std::string("\"t0abc12345\""), std::string("\"t0abc 234\""),
                                       std::string("\"d1t_secretkey\""), std::string("5"), std::string("null"), std::string("[\"t0abc1234\"]"), std::string("\"t0abc123\u00e9\"")}) {
            a = parseRelayAnswer(200, "{\"relay_url\":\"" + kUrl + "\",\"tester\":" + bad + "}", "");
            EXPECT(a.result == RelayResult::Ok && a.url == kUrl && a.tester.empty());
        }
        // no usable address: the id is not kept either, and the other statuses carry none
        a = parseRelayAnswer(200, "{\"tester\":\"t0abc1234\"}", "");
        EXPECT(a.result == RelayResult::Unknown && a.tester.empty());
        for (const int st : {401, 403, 429, 503, 500}) EXPECT(parseRelayAnswer(st, "{\"tester\":\"t0abc1234\"}", "").tester.empty());
        EXPECT(parseRelayAnswer(0, "", "").result == RelayResult::Unreachable);
        EXPECT(relayDialog(parseRelayAnswer(0, "", "")).text == "Can't reach d1reimagined.com. Check your internet connection and try again.");
        // 200 that is not usable.
        for (const std::string& body : {std::string(""), std::string("not json"), std::string("{}"), std::string("[]"), std::string("{\"relay_url\":5}"),
                                        std::string("{\"relay_url\":null}"), std::string("{\"relay_url\":\"ws://x/y\"}"), std::string("{\"relay_url\":\"wss://a b/y\"}"),
                                        std::string("{\"relay_url\":\"wss://a/\\u0007\"}"), std::string("{\"relay_url\":\"\"}"), std::string("\"wss://x/y\"")}) {
            a = parseRelayAnswer(200, body, "");
            EXPECT(a.result == RelayResult::Unknown && a.url.empty());
            EXPECT(has(relayDialog(a).text, "status 200"));
        }
        // Hostile bodies: too big, deeply nested, a huge string, binary.
        a = parseRelayAnswer(200, std::string(kRelayBodyMax + 1, ' ') + good, "");
        EXPECT(a.result == RelayResult::Unknown && a.url.empty());
        a = parseRelayAnswer(200, good + std::string(kRelayBodyMax, ' '), "");
        EXPECT(a.result == RelayResult::Unknown);
        a = parseRelayAnswer(200, std::string(5000, '[') + std::string(5000, ']'), "");
        EXPECT(a.result == RelayResult::Unknown);
        a = parseRelayAnswer(401, std::string(5000, '{'), "");
        EXPECT(a.result == RelayResult::KeyRefused && a.message.empty());
        a = parseRelayAnswer(401, std::string("\x00\xFF\xFE{", 4), "");
        EXPECT(a.result == RelayResult::KeyRefused && a.message.empty());
        // Refusals.
        a = parseRelayAnswer(401, "{\"error\":\"key_invalid\",\"message\":\"Your key has expired.\"}", "");
        EXPECT(a.result == RelayResult::KeyRefused && a.message == "Your key has expired.");
        RelayDialog d = relayDialog(a);
        EXPECT(d.whoAreYou && has(d.text, "Your key has expired.") && !d.title.empty());
        a = parseRelayAnswer(403, "{\"error\":\"role_missing\"}", "");
        EXPECT(a.result == RelayResult::KeyRefused && a.message.empty());
        d = relayDialog(a);
        EXPECT(d.whoAreYou && has(d.text, "Start new") && !has(d.text, "key"));
        a = parseRelayAnswer(429, "{\"message\":\"Slow down.\"}", "120");
        EXPECT(a.result == RelayResult::TooMany && a.retryAfterMinutes == 2);
        d = relayDialog(a);
        EXPECT(!d.whoAreYou && has(d.text, "Slow down.") && has(d.text, "2 minutes"));
        EXPECT(parseRelayAnswer(429, "", "61").retryAfterMinutes == 2);
        EXPECT(parseRelayAnswer(429, "", "60").retryAfterMinutes == 1);
        EXPECT(parseRelayAnswer(429, "", "1").retryAfterMinutes == 1);
        EXPECT(parseRelayAnswer(429, "", "0").retryAfterMinutes == 1);
        EXPECT(parseRelayAnswer(429, "", "Wed, 21 Oct 2026 07:28:00 GMT").retryAfterMinutes == 0);
        EXPECT(parseRelayAnswer(429, "", "-5").retryAfterMinutes == 0);
        EXPECT(parseRelayAnswer(429, "", "99999999999999").retryAfterMinutes == 0);
        EXPECT(parseRelayAnswer(429, "", "").retryAfterMinutes == 0);
        EXPECT(has(relayDialog(parseRelayAnswer(429, "", "60")).text, "1 minute.") && !has(relayDialog(parseRelayAnswer(429, "", "60")).text, "1 minutes"));
        EXPECT(has(relayDialog(parseRelayAnswer(429, "", "")).text, "a little while"));
        a = parseRelayAnswer(503, "{\"error\":\"paused\",\"message\":\"Back at six.\"}", "");
        EXPECT(a.result == RelayResult::Paused && relayDialog(a).text == "Back at six." && !relayDialog(a).whoAreYou);
        EXPECT(!relayDialog(parseRelayAnswer(503, "", "")).text.empty());
        a = parseRelayAnswer(500, "{\"message\":\"oops\"}", "");
        EXPECT(a.result == RelayResult::Unknown && has(relayDialog(a).text, "status 500") && relayDialog(a).text.find("oops") == std::string::npos);
        a = parseRelayAnswer(302, "", "");
        EXPECT(a.result == RelayResult::Unknown && has(relayDialog(a).text, "status 302"));
        // No dialog text names the plumbing.
        for (const int status : {0, 401, 403, 429, 503, 404, 500}) {
            const RelayDialog x = relayDialog(parseRelayAnswer(status, "", ""));
            const std::string all = x.title + " " + x.text;
            EXPECT(!has(all, "relay") && !has(all, "VPS") && !has(all, "hosted") && !has(all, "!"));
        }
    }

    // --- the server's message is untrusted text.
    {
        EXPECT(cleanServerMessage("plain text") == "plain text");
        EXPECT(cleanServerMessage("  a \t b\r\nc  ") == "a b c");
        EXPECT(cleanServerMessage(std::string("a\x00" "b\x07" "c\x1B[31m", 10)) == "abc[31m");
        EXPECT(cleanServerMessage("a\xC2\x85" "b") == "ab");                        // C1 control
        EXPECT(cleanServerMessage("a\xE2\x80\xAE" "b\xE2\x80\xA8" "c") == "abc");  // bidi override, line separator
        EXPECT(cleanServerMessage("a\xFF\xFE" "b\xC0\xAF" "c") == "abc");            // invalid UTF-8 and an overlong slash
        EXPECT(cleanServerMessage("caf\xC3\xA9") == "caf\xC3\xA9");
        EXPECT(cleanServerMessage("\xED\xA0\x80x") == "x");                          // a surrogate
        EXPECT(cleanServerMessage("").empty() && cleanServerMessage("\x01\x02").empty());
        const std::string longText = cleanServerMessage(std::string(5000, 'x'));
        EXPECT(longText.size() == kServerMessageMax && longText.substr(longText.size() - 3) == "...");
        EXPECT(cleanServerMessage(std::string(200, 'x')).size() == 200 && !has(cleanServerMessage(std::string(200, 'x')), "..."));
        std::string many;
        for (int i = 0; i < 400; ++i) many += "\xC3\xA9";  // two bytes each
        EXPECT(codePoints(cleanServerMessage(many)) == kServerMessageMax);
        // Through the parser: JSON escapes for control characters are removed as well.
        const RelayAnswer a = parseRelayAnswer(401, "{\"message\":\"a\\u0007b\\nc\\u202Ed\"}", "");
        EXPECT(a.message == "ab cd");
    }

    // --- exit codes 75 and 76.
    EXPECT(retryKindForExit(75) == RetryKind::Full && retryKindForExit(76) == RetryKind::KeyNew);
    EXPECT(retryKindForExit(0) == RetryKind::None && retryKindForExit(1) == RetryKind::None && retryKindForExit(74) == RetryKind::None &&
           retryKindForExit(77) == RetryKind::None && retryKindForExit(0xC0000005ul) == RetryKind::None);
    EXPECT(nextRetry(RetryKind::Full, 0).retry && nextRetry(RetryKind::Full, 0).waitSeconds == 30);
    EXPECT(nextRetry(RetryKind::Full, 100000).retry && nextRetry(RetryKind::Full, 100000).waitSeconds == 30);  // until Cancel
    for (int done = 0; done < 36; ++done) EXPECT(nextRetry(RetryKind::KeyNew, done).retry && nextRetry(RetryKind::KeyNew, done).waitSeconds == 5);
    EXPECT(!nextRetry(RetryKind::KeyNew, 36).retry && !nextRetry(RetryKind::KeyNew, 37).retry);  // 36 x 5 s = 3 minutes, then "Who is playing?"
    EXPECT(!nextRetry(RetryKind::None, 0).retry);
    EXPECT(secondsLeft(30, 0) == 30 && secondsLeft(30, 1) == 30 && secondsLeft(30, 999) == 30 && secondsLeft(30, 1000) == 29);
    EXPECT(secondsLeft(30, 29001) == 1 && secondsLeft(30, 30000) == 0 && secondsLeft(30, 99999) == 0 && secondsLeft(15, -5) == 15);
    EXPECT(retryText(RetryKind::Full, 30) == "The servers are full or being updated right now. Trying again in 30 s\xE2\x80\xA6");
    EXPECT(retryText(RetryKind::KeyNew, 15) ==
           "The servers are getting ready for you. The first time this can take a minute. Trying again in 15 s\xE2\x80\xA6");
    EXPECT(has(retryText(RetryKind::Full, -3), "in 0 s"));
    EXPECT(hostedWaitDetail(5, false).empty() && hostedWaitDetail(kHostedSlowSeconds - 1, false).empty());
    EXPECT(has(hostedWaitDetail(kHostedSlowSeconds, false), "up to 5 minutes") && has(hostedWaitDetail(200, false), "Waiting for our servers"));
    EXPECT(hostedWaitDetail(200, true).empty());
    EXPECT(!retryTitle(RetryKind::Full).empty() && has(retryTitle(RetryKind::KeyNew), "Getting ready"));
    EXPECT(!has(retryText(RetryKind::Full, 5) + retryText(RetryKind::KeyNew, 5), "!"));

    // --- the boot's "still preparing its graphics" line on the start screen.
    EXPECT(graphicsWaitDetail("2026-12-24T10:00:00Z emulator started\n").empty());
    EXPECT(nobodyAnswersDetail("2027-01-02T10:00:00Z servers ready (local)\n").empty());
    EXPECT(has(nobodyAnswersDetail("2027-01-02T10:00:00Z waiting for our servers or a player's PC\n"), "You get in by yourself"));
    EXPECT(graphicsWaitDetail("2026-12-24T10:02:00Z the emulator is still preparing its graphics\n") ==
          "The game is still preparing its graphics. This can take a few minutes.");

    // --- the child environment block.
    {
        const std::vector<std::wstring> env = {L"B=2", L"d1_launcher_relay_url=old", L"=C:=C:\\x", L"a=1", L""};
        const std::wstring block = childEnvironmentBlock(env, kRelayUrlEnv, L"wss://h/x");
        const std::wstring expected(L"=C:=C:\\x\0a=1\0B=2\0D1_LAUNCHER_RELAY_URL=wss://h/x\0\0", 50);
        EXPECT(block == expected);
        EXPECT(block.find(L"old") == std::wstring::npos);
        const std::wstring empty = childEnvironmentBlock({}, kRelayUrlEnv, L"v");
        EXPECT(empty == std::wstring(L"D1_LAUNCHER_RELAY_URL=v\0\0", 25));
        EXPECT(std::wstring(kRelayUrlEnv) == L"D1_LAUNCHER_RELAY_URL");
    }

    // --- redaction: the key and the address, known or not.
    {
        Redaction r;
        r.secrets = {kKey, kUrl};
        const std::string text = "start " + kUrl + " ok\nkey=" + kKey + "; lower=" + std::string("d1t_0123456789abcdefghjkmnpqrstvwxyz") +
                                 "\njson {\"url\":\"wss:\\/\\/relay.example.test\\/ws\\/abc123\"}\nstray wss://other.example.test/p?x=1 and d1t_ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ.\n"
                                 "--url=\"" + kUrl + "\"";
        const std::string out = redactUserPaths(text, r);
        EXPECT(!has(out, "relay.example.test") && !has(out, "other.example.test") && !has(out, "0123456789ABCDEF") && !has(out, "0123456789abcdef"));
        EXPECT(!has(out, "ZZZZZZZZ") && !has(out, "abc123") && !has(out, "wss:"));
        EXPECT(has(out, "(hidden)") && has(out, "start (hidden) ok"));
        // Without any known secret the shapes are still hidden.
        const std::string shaped = redactUserPaths("x wss://a.example.test/q y d1t_0123456789ABCDEFGHJKMNPQRSTVWXYZ z", Redaction());
        EXPECT(shaped == "x (hidden) y (hidden) z");
        // Ordinary text and the existing user-folder redaction are untouched.
        Redaction p = Redaction::forProfile("D:\\Homes\\Someone");
        EXPECT(redactUserPaths("see D:\\Homes\\Someone\\file and wss-like text, d1t_short", p) == "see %USERPROFILE%\\file and wss-like text, d1t_short");
        EXPECT(redactUserPaths("", r).empty());
        // The report text itself passes through the same hiding.
        const std::string rep = buildReportText("Tester release 0", "RELEASE", {}, {}, r, {"note " + kKey});
        EXPECT(!has(rep, "0123456789ABCDEF") && has(rep, "(hidden)"));
    }

    // --- Setup on the hosted servers follows the script's list (rule E).
    {
        std::vector<CheckResult> list = hostedList();
        EXPECT(!hasCheck(list, "manifest") && hasCheck(list, "relay"));
        const ExtraButtons none = extraButtonsFor(list);
        EXPECT(!none.prepareData && !none.network);
        std::vector<CheckResult> old = list;
        old.push_back(chk("network", false));
        EXPECT(extraButtonsFor(old).network && !extraButtonsFor(old).prepareData);
        old.push_back(chk("manifest", false));
        EXPECT(extraButtonsFor(old).prepareData);
        EXPECT(extraButtonsFor({}).prepareData == false);
        CheckCount n = countChecks(list);
        EXPECT(n.total == 8 && n.passed == 8);
        list[1] = chk("game", false);
        n = countChecks(list);
        EXPECT(n.total == 8 && n.passed == 7);
        n = countChecks({});
        EXPECT(n.total == 0 && n.passed == 0);
        list = hostedList();
        // The two steps: nobody is asked for a key.
        std::vector<StepMark> steps = hostedSteps(list);
        EXPECT(steps.size() == 2 && steps[0].name == "Find your game" && steps[1].name == "Check everything");
        EXPECT(steps[0].done && steps[1].done);
        steps = hostedSteps({});
        EXPECT(!steps[0].done && !steps[1].done);
        EXPECT(nextStepFor(list, true) == NextStep::Play && nextStepFor(list, false) == NextStep::InstallPowerShell);
        std::vector<CheckResult> noGame = list;
        noGame[1] = chk("game", false);
        std::vector<CheckResult> noRelay = list;
        noRelay[7] = chk("relay", false);
        EXPECT(nextStepFor(noRelay, true) == NextStep::FixRelease);
        GuidedProgress tried;
        tried.findTried = tried.checked = true;
        EXPECT(guidedNext(list, true, true, tried) == GuidedDo::Done);
        EXPECT(guidedNext(noGame, true, true, tried) == GuidedDo::NeedsGame);
        // Labels: the relay check is a plain row; an unknown id is returned as it is.
        EXPECT(plainCheckLabel("relay") == "Server connection program");
        EXPECT(plainCheckLabel("something_new") == "something_new");
        EXPECT(!plainProblem("relay").empty());
        EXPECT(fixActionFor("relay") == FixAction::None);
        // The script's first line names the mode; the checks after it are as before.
        const std::string out = "{\"servers\":\"hosted\"}\n{\"check\":\"pwsh\",\"ok\":true,\"detail\":\"7\",\"fix\":\"\"}\n"
                                "{\"check\":\"relay\",\"ok\":false,\"detail\":\"missing\",\"fix\":\"download again\"}\n";
        EXPECT(serversFromCheckOutput(out) == "hosted");
        EXPECT(parseCheckOutput(out).size() == 2);
        EXPECT(serversFromCheckOutput("{\"servers\":\"local\"}\n") == "local");
        EXPECT(serversFromCheckOutput("\xEF\xBB\xBF{\"servers\":\"local\"}\r\n") == "local");
        EXPECT(serversFromCheckOutput("{\"check\":\"pwsh\",\"ok\":true}\n").empty());
        EXPECT(serversFromCheckOutput("{\"servers\":\"elsewhere\"}\n").empty());
        EXPECT(serversFromCheckOutput("{\"servers\":5}\n{\"check\":\"x\",\"ok\":true}").empty());
        EXPECT(serversFromCheckOutput("").empty() && serversFromCheckOutput("noise\n").empty());
    }

    // Window text from the script's output: no address and no key in any mode, no log text at all in hosted mode.
    {
        const std::string address = "wss://example.invalid/r/abcdef";
        const std::string key = "d1t_0123456789ABCDEFGHJKMNPQRSTVWXYZ";  // made up
        const std::string line = "connecting to " + address + " with " + key;
        const std::vector<std::string> secrets = {address, key};
        for (const bool hostedMode : {false, true}) {
            for (const auto& sec : {secrets, std::vector<std::string>{}}) {  // known to this process, or only recognised by shape
                const std::string a = windowLogLine(line, hostedMode, sec);
                const std::string b = windowFailureText("refused " + line, line, line, "log.txt", true, hostedMode, sec);
                const std::string c = windowProblemLines("  - MISSING " + line + "\n", hostedMode, sec);
                for (const std::string& shown : {a, b, c}) {
                    EXPECT(shown.find("wss://") == std::string::npos && shown.find("example.invalid") == std::string::npos);
                    EXPECT(shown.find("d1t_") == std::string::npos && shown.find("0123456789ABCDEF") == std::string::npos);
                }
            }
        }
        EXPECT(windowLogLine(line, true, secrets).empty());
        EXPECT(windowLogLine("building the servers", false, secrets) == "building the servers");
        const std::string failed = windowFailureText("", "", "relay hosted vps line", "log.txt", true, true, secrets);
        EXPECT(failed == "Destiny could not start on our servers. Please send us a crash report, so we can see why.");
        // This PC: the log lines stay, redacted.
        const std::string local = windowFailureText("", "", "disk full\n" + line, "log.txt", true, false, secrets);
        EXPECT(local.find("disk full") != std::string::npos && local.find("(hidden)") != std::string::npos);
        EXPECT(windowProblemLines("  - MISSING game\n  - relay not ready\n", true, secrets) == "  - MISSING game\n");
        EXPECT(windowProblemLines("  - relay not ready\n", false, secrets).find("relay") != std::string::npos);
        EXPECT(windowProblemLines("  - relay not ready\n", true, secrets).find("The connection to our servers") == 0);
        EXPECT(windowProblemLines("", true, secrets).empty());
    }

    // --- why a session on our servers ended: the last ended/refused line after a ready line; nothing else is shown.
    {
        const std::string ready = "d1-relay: ready session=s-1 slot=2\n";
        const std::string staff = "d1-relay: ended: staff ended this session\n";
        const std::string newer = "d1-relay: ended: a newer session from this PC replaced this one\n";
        EXPECT(sessionEndedText("", "").empty());
        EXPECT(sessionEndedText(ready, "").empty());  // a normal end
        EXPECT(sessionEndKind(ready + staff, "") == SessionEnd::StaffEnded);
        EXPECT(has(sessionEndedText(ready + staff, ""), "Project Tiger team") && has(sessionEndedText(ready + staff, ""), "press Play"));
        EXPECT(has(sessionEndedText(ready + staff, ""), "Discord"));
        EXPECT(sessionEndKind(ready + newer, "") == SessionEnd::Replaced);
        EXPECT(has(sessionEndedText(ready + newer, ""), "newer session from this PC"));
        EXPECT(sessionEndKind(ready + "d1-relay: refused: unknown key\n", "") == SessionEnd::UnknownKey);
        EXPECT(has(sessionEndedText(SessionEnd::UnknownKey), "no longer know the Guardian on this PC") && has(sessionEndedText(SessionEnd::UnknownKey), "Discord"));
        EXPECT(sessionEndKind(ready + "d1-relay: reconnecting\n" + "d1-relay: refused: server full\n", "") == SessionEnd::ServerFull);
        EXPECT(has(sessionEndedText(SessionEnd::ServerFull), "were full") && has(sessionEndedText(SessionEnd::ServerFull), "wait for a place"));
        EXPECT(sessionEndKind(ready + "d1-relay: refused: something else\n", "") == SessionEnd::Other);
        EXPECT(sessionEndKind(ready + "d1-relay: ended: some new reason\n", "") == SessionEnd::Other);
        EXPECT(has(sessionEndedText(SessionEnd::Other), "could not be made again"));
        // CRLF lines and padding.
        EXPECT(sessionEndKind("d1-relay: ready session=s-1 slot=2\r\nd1-relay: ended: staff ended this session\r\n", "") == SessionEnd::StaffEnded);
        EXPECT(sessionEndKind("  d1-relay: ready session=s-1 slot=2  \r\n  d1-relay: refused: server full \r\n", "") == SessionEnd::ServerFull);
        // A refusal before any ready line is a failed start, not a session that ended.
        EXPECT(sessionEndedText("d1-relay: refused: unknown key\n", "").empty());
        EXPECT(sessionEndedText("", "d1-relay: refused: unknown key\n").empty());
        EXPECT(sessionEndedText("d1-relay: refused: server full\n" + ready, "").empty());
        // Reconnecting, ready again, then a normal end.
        EXPECT(sessionEndedText(ready + "d1-relay: reconnecting\n" + ready, "").empty());
        EXPECT(sessionEndedText(ready + "d1-relay: reconnecting\n" + ready, "some other stderr text\n").empty());
        // The ended line in either file: ready is on stdout, the end may be on stderr, and the other way round.
        EXPECT(sessionEndKind(ready, staff) == SessionEnd::StaffEnded);
        EXPECT(sessionEndKind("", ready + newer) == SessionEnd::Replaced);
        EXPECT(sessionEndKind(staff, "") == SessionEnd::Normal);
        EXPECT(sessionEndKind(ready, "d1-relay: refused: server full\n") == SessionEnd::ServerFull);
        EXPECT(sessionEndKind(ready + "d1-relay: refused: server full\n", staff) == SessionEnd::StaffEnded);  // the error file wins
        EXPECT(sessionEndedText("d1-relay: cannot bind 127.0.0.1:1: in use\n", "").empty());
        // The words used for the event log are fixed; and no text names the servers' machinery or echoes the log.
        EXPECT(std::string(sessionEndWord(SessionEnd::Normal)).empty());
        for (const SessionEnd k : {SessionEnd::StaffEnded, SessionEnd::Replaced, SessionEnd::UnknownKey, SessionEnd::ServerFull, SessionEnd::Other}) {
            const std::string t = sessionEndedText(k);
            std::string low = t;
            for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            EXPECT(!t.empty() && !std::string(sessionEndWord(k)).empty());
            EXPECT(low.find("relay") == std::string::npos && low.find("vps") == std::string::npos && low.find("hosted") == std::string::npos);
        }
        const std::string hostile = sessionEndedText(ready + "d1-relay: refused: SECRET-REASON-TEXT vps hosted\n", "");
        EXPECT(hostile == sessionEndedText(SessionEnd::Other) && !has(hostile, "SECRET-REASON-TEXT"));
    }

    // --- This PC under Wine: off, with the one line.
    EXPECT(std::string(thisPcBlockedReason(false)).empty());
    EXPECT(std::string(thisPcBlockedReason(true)) == "This PC needs Windows. On Linux, play on Our servers.");

    // --- your own local servers (D1_LOCAL_RELAY_URL): no value changes nothing; a loopback address is used as it is; anything else is refused.
    {
        using S = LocalRelay::State;
        EXPECT(std::string(kKnobLocalRelay) == "D1_LOCAL_RELAY_URL");
        EXPECT(parseLocalRelay("").state == S::Off);  // Off: the website is asked, as before

        // The vectors shared with client.rs (url_allowed) and tests/test_hosted_contained.py (both scripts): the same list, the same results.
        const std::string longest = "ws://127.0.0.1/" + std::string(497, 'a');
        const char* const accept[] = {"ws://127.0.0.1:8475/relay/v1", "ws://127.0.0.1:8475", "ws://localhost/relay/v1", "ws://[::1]:8475/relay/v1",
                                      "WS://LOCALHOST/x", "ws://[::1]:80/x", "ws://127.0.0.1:00080/x", "ws://127.0.0.1:65535/x"};
        for (const char* v : accept) EXPECT(parseLocalRelay(v).state == S::Active);
        EXPECT(parseLocalRelay(longest).state == S::Active);
        const std::string tooLong = "ws://127.0.0.1/" + std::string(498, 'a');
        const char* const reject[] = {"ws://localhost?x@evil", "ws://127.0.0.1:0/x", "ws://127.0.0.1:65536/x", "ws://127.0.0.1:99999/x",
                                      "ws://127.0.0.1:+80/x", "ws://127.0.0.1:/x", "ws://127.0.0.1/a b", " ws://127.0.0.1/x", "ws://127.0.0.1@evil.example/",
                                      "ws://127.0.0.1.evil.example/x", "ws://[::ffff:127.0.0.1]/x", "ws://2130706433/x", "ws://127.0.0.2/x",
                                      "ws://10.11.12.5:8475/relay/v1", "ws://relay.example/relay/v1", "ws://0.0.0.0:8475/relay/v1", "ws://127.0.0.1/a\\b",
                                      "ws://[::1/x", "http://127.0.0.1/x", "   ", "\t"};
        for (const char* v : reject) {
            const LocalRelay r = parseLocalRelay(v);
            EXPECT(r.state == S::Rejected && r.url.empty() && !r.reason.empty());
            EXPECT(r.reason.find("evil") == std::string::npos && r.reason.find("10.11") == std::string::npos && r.reason.find("relay.example") == std::string::npos &&
                   r.reason.find("2130706433") == std::string::npos);
        }
        EXPECT(parseLocalRelay(tooLong).state == S::Rejected && parseLocalRelay(tooLong).reason == "the address is too long");

        // What the label and the address look like.
        const LocalRelay a = parseLocalRelay("ws://127.0.0.1:8475/relay/v1");
        EXPECT(a.url == "ws://127.0.0.1:8475/relay/v1" && a.hostPort == "127.0.0.1:8475" && a.reason.empty());
        const LocalRelay b = parseLocalRelay("ws://LocalHost/relay/v1");
        EXPECT(b.url == "ws://localhost/relay/v1" && b.hostPort == "localhost:80");
        EXPECT(parseLocalRelay("ws://[::1]:9000/relay/v1").hostPort == "[::1]:9000");
        EXPECT(parseLocalRelay("wss://127.0.0.1/relay/v1").hostPort == "127.0.0.1:443");
        EXPECT(parseLocalRelay("ws://127.0.0.1:00080/x").hostPort == "127.0.0.1:80");
        EXPECT(parseLocalRelay("wss://relay.example.test/relay/v1").state == S::Rejected);  // wss to a non-loopback host is the hosted way, not this setting
        EXPECT(parseLocalRelay("ws://10.11.12.20/x").reason == "the host must be 127.0.0.1, localhost or [::1]");

        EXPECT(localServersLabel("127.0.0.1:8475") == "Servers: your own local servers (127.0.0.1:8475)");
        EXPECT(localRelayRejectedText("the host must be 127.0.0.1, localhost or [::1]") ==
               "D1_LOCAL_RELAY_URL in launcher.env is not a local address: the host must be 127.0.0.1, localhost or [::1]");
        EXPECT(localServersRejectedBanner("the port is not valid") ==
               "Servers: D1_LOCAL_RELAY_URL in launcher.env is not a local address (the port is not valid). Play will not start until it is fixed or removed.");

        // The whole file: a setting that is there is never taken for "not set".
        const auto env = [](const std::string& text) { return localRelayFromEnvFile(text, EnvFile::Read); };
        EXPECT(localRelayFromEnvFile({}, EnvFile::Absent).state == S::Off);
        EXPECT(env("").state == S::Off && env("D1_FPS=60\n# D1_LOCAL_RELAY_URL=ws://10.11.12.2/x\n").state == S::Off);
        EXPECT(env("D1_LOCAL_RELAY_URL=\n").state == S::Off);  // an empty value unsets
        EXPECT(env("D1_FPS=60\r\nD1_LOCAL_RELAY_URL = ws://127.0.0.1:8475/relay/v1 \r\n").url == "ws://127.0.0.1:8475/relay/v1");
        EXPECT(env("\xEF\xBB\xBF" "D1_LOCAL_RELAY_URL=ws://localhost/x\n").state == S::Active);
        EXPECT(env("D1_LOCAL_RELAY_URL=ws://10.11.12.2/x\nD1_LOCAL_RELAY_URL=ws://127.0.0.1/x\n").state == S::Active);  // the last line wins
        for (const char* t : {"d1_local_relay_url=ws://127.0.0.1/x\n", "D1_Local_Relay_Url=ws://127.0.0.1/x\n", "  d1_local_relay_url = \n",
                              "D1_LOCAL_RELAY_URL=ws://127.0.0.1/x\nd1_local_relay_url=ws://127.0.0.1/y\n"}) {
            const LocalRelay r = env(t);
            EXPECT(r.state == S::Rejected && r.reason == "the key must be written D1_LOCAL_RELAY_URL in capitals");
        }
        for (const std::string t : {std::string("\xFF\xFE" "D\0" "1\0", 6), std::string("\xFE\xFF\0D", 4), std::string("D\0" "1\0_\0", 6)}) {
            const LocalRelay r = env(t);
            EXPECT(r.state == S::Rejected && r.reason == "launcher.env is not saved as UTF-8");
        }
        const LocalRelay unreadable = localRelayFromEnvFile({}, EnvFile::Unreadable);
        EXPECT(unreadable.state == S::Rejected && unreadable.reason == "launcher.env could not be read");
        EXPECT(env("D1_LOCAL_RELAY_URL=ws://10.11.12.2/x\n").state == S::Rejected);

        // The hosted check is unchanged: wss only.
        EXPECT(!relayUrlOk(a.url) && relayUrlOk(kUrl));
        // The address goes down the same way as the website's: the child environment block under D1_LAUNCHER_RELAY_URL.
        const std::vector<std::wstring> cur = {L"PATH=x", L"D1_LAUNCHER_RELAY_URL=old"};
        const std::wstring wa = L"ws://127.0.0.1:8475/relay/v1";
        EXPECT(childEnvironmentBlock(cur, kRelayUrlEnv, wa).find(L"D1_LAUNCHER_RELAY_URL=" + wa) != std::wstring::npos);
        EXPECT(childEnvironmentBlock(cur, kRelayUrlEnv, wa).find(L"=old") == std::wstring::npos);
    }

    {  // Sign in with Discord: the link, the start answer and the poll answers (made-up values only).
        using namespace d1l;
        const std::string pre = kLinkOpenPrefix;
        EXPECT(linkUrlOk(pre + "abc_DEF-123"));
        EXPECT(!linkUrlOk(pre) && !linkUrlOk(""));
        EXPECT(!linkUrlOk("https://d1reimagined.com.evil/api/tester/link/open?c=abc"));
        EXPECT(!linkUrlOk("https://d1reimagined.com@evil.example/api/tester/link/open?c=abc"));
        EXPECT(!linkUrlOk("http://d1reimagined.com/api/tester/link/open?c=abc"));
        EXPECT(!linkUrlOk(" " + pre + "abc") && !linkUrlOk(pre + "ab c") && !linkUrlOk(pre + "ab\tc") && !linkUrlOk(pre + "ab\nc"));
        EXPECT(!linkUrlOk(pre + "a\"b") && !linkUrlOk(pre + "a'b") && !linkUrlOk(pre + "a`b") && !linkUrlOk(pre + "a\\b"));
        EXPECT(!linkUrlOk(pre + std::string(1, '\x7f')) && !linkUrlOk(pre + "caf\xC3\xA9"));
        EXPECT(linkUrlOk(pre + std::string(kLinkUrlMax - pre.size(), 'a')) && !linkUrlOk(pre + std::string(kLinkUrlMax - pre.size() + 1, 'a')));
        EXPECT(linkCodeOk("ABCD-1234") && linkCodeOk("0Z9K-VWXY"));
        for (const char* bad : {"", "ABCD1234", "ABCD-123", "ABCD-12345", "abcd-1234", "ABCI-1234", "ABCD-12L4", "ABCO-1234", "ABCU-1234", "ABC--1234", "ABCD_1234"})
            EXPECT(!linkCodeOk(bad));
        const std::string tok(43, 'a');
        EXPECT(linkPollTokenOk(tok) && linkPollTokenOk(std::string(41, 'A') + "_-") && !linkPollTokenOk(std::string(42, 'a')) &&
               !linkPollTokenOk(std::string(44, 'a')) && !linkPollTokenOk(std::string(42, 'a') + "+") && !linkPollTokenOk(std::string(42, 'a') + " "));

        const std::string good = "{\"code\":\"ABCD-1234\",\"link\":\"" + pre + "xyz\",\"poll\":\"" + tok + "\",\"interval\":3,\"expires_in\":600}";
        LinkStart s = parseLinkStart(200, good, "");
        EXPECT(s.result == LinkStartResult::Ok && s.code == "ABCD-1234" && s.link == pre + "xyz" && s.poll == tok && s.intervalSeconds == 3 && s.expiresSeconds == 600);
        EXPECT(linkStartText(s).empty());
        auto with = [&](const char* from, const char* to) {
            std::string b = good;
            b.replace(b.find(from), std::string(from).size(), to);
            return b;
        };
        EXPECT(parseLinkStart(200, with("\"interval\":3", "\"interval\":0"), "").result == LinkStartResult::Unknown);
        EXPECT(parseLinkStart(200, with("\"interval\":3", "\"interval\":1"), "").intervalSeconds == kLinkMinIntervalSeconds);
        EXPECT(parseLinkStart(200, with("\"interval\":3", "\"interval\":9999"), "").intervalSeconds == kLinkMaxIntervalSeconds);
        EXPECT(parseLinkStart(200, with("\"expires_in\":600", "\"expires_in\":99999"), "").expiresSeconds == kLinkMaxExpiresSeconds);
        EXPECT(parseLinkStart(200, with("\"expires_in\":600", "\"expires_in\":0"), "").result == LinkStartResult::Unknown);
        EXPECT(parseLinkStart(200, with("\"interval\":3", "\"interval\":\"3\""), "").result == LinkStartResult::Unknown);
        EXPECT(parseLinkStart(200, with("ABCD-1234", "ABCD-123I"), "").result == LinkStartResult::Unknown);
        EXPECT(parseLinkStart(200, with("https://d1reimagined.com/", "https://d1reimagined.com.evil/"), "").result == LinkStartResult::Unknown);
        EXPECT(parseLinkStart(200, with("=xyz\"", "=x z\""), "").result == LinkStartResult::Unknown);
        EXPECT(parseLinkStart(200, with(tok.c_str(), "short"), "").result == LinkStartResult::Unknown);
        for (const char* body : {"", "not json", "[]", "{}", "{\"code\":1}", "null"}) EXPECT(parseLinkStart(200, body, "").result == LinkStartResult::Unknown);
        EXPECT(parseLinkStart(200, good + std::string(kRelayBodyMax, ' '), "").result == LinkStartResult::Unknown);
        EXPECT(parseLinkStart(0, "", "").result == LinkStartResult::Unreachable);
        EXPECT(parseLinkStart(302, good, "").result == LinkStartResult::Unknown && parseLinkStart(302, good, "").poll.empty());
        s = parseLinkStart(429, "{\"error\":\"rate_limited\"}", "30");
        EXPECT(s.result == LinkStartResult::RateLimited && s.retryAfterSeconds == 30 && s.poll.empty());
        EXPECT(parseLinkStart(429, "{}", "Wed, 21 Oct 2026 07:28:00 GMT").retryAfterSeconds == 0);
        EXPECT(parseLinkStart(429, "{}", "99999").retryAfterSeconds == kLinkMaxRetryAfterSeconds);
        s = parseLinkStart(503, "{\"error\":\"paused\",\"message\":\"Back\\nsoon\"}", "");
        EXPECT(s.result == LinkStartResult::Paused && has(s.message, "soon") && s.message.find('\n') == std::string::npos);
        EXPECT(!linkStartText(s).empty() && !linkStartText(parseLinkStart(0, "", "")).empty() && !linkStartText(parseLinkStart(500, "", "")).empty());

        const std::string key = "d1t_0123456789ABCDEFGHJKMNPQRSTVWXYZ";  // made up
        EXPECT(key.size() == kKeyLength);
        LinkPoll p = parseLinkPoll(202, "{\"status\":\"pending\"}", "");
        EXPECT(p.result == LinkPollResult::Pending && linkStopText(p).empty());
        EXPECT(parseLinkPoll(202, "{\"status\":\"other\"}", "").result == LinkPollResult::Unknown && parseLinkPoll(202, "", "").result == LinkPollResult::Unknown);
        p = parseLinkPoll(200, "{\"key\":\"" + key + "\"}", "");
        EXPECT(p.result == LinkPollResult::Key && p.key == key);
        EXPECT(parseLinkPoll(200, "{\"key\":\"d1t_" + std::string(31, 'A') + "\"}", "").result == LinkPollResult::Unknown);
        EXPECT(parseLinkPoll(200, "{\"key\":\"x\"}", "").result == LinkPollResult::Unknown && parseLinkPoll(200, "{\"key\":5}", "").result == LinkPollResult::Unknown);
        EXPECT(parseLinkPoll(200, "{\"status\":\"pending\"}", "").result == LinkPollResult::Unknown && parseLinkPoll(200, "oops", "").key.empty());
        EXPECT(parseLinkPoll(403, "{\"error\":\"role_missing\",\"message\":\"No role\"}", "").result == LinkPollResult::RoleMissing);
        EXPECT(parseLinkPoll(403, "{\"error\":\"role_missing\",\"message\":\"No role\"}", "").message == "No role");
        EXPECT(parseLinkPoll(403, "{\"error\":\"declined\"}", "").result == LinkPollResult::Declined);
        EXPECT(parseLinkPoll(403, "{\"error\":\"other\"}", "").result == LinkPollResult::Unknown && parseLinkPoll(403, "", "").result == LinkPollResult::Unknown);
        EXPECT(parseLinkPoll(410, "{\"error\":\"expired\"}", "").result == LinkPollResult::Expired);
        EXPECT(parseLinkPoll(410, "{}", "").result == LinkPollResult::Unknown);
        EXPECT(parseLinkPoll(429, "{\"error\":\"limited\"}", "").result == LinkPollResult::Limited);
        p = parseLinkPoll(429, "{\"error\":\"rate_limited\"}", "7");
        EXPECT(p.result == LinkPollResult::RateLimited && p.retryAfterSeconds == 7);
        EXPECT(parseLinkPoll(429, "{\"error\":\"rate_limited\"}", "soon").retryAfterSeconds == 0);
        EXPECT(parseLinkPoll(503, "{\"error\":\"paused\"}", "").result == LinkPollResult::Paused);
        EXPECT(parseLinkPoll(500, "{}", "").result == LinkPollResult::Unknown && parseLinkPoll(302, "{}", "").result == LinkPollResult::Unknown);
        EXPECT(parseLinkPoll(0, "", "").result == LinkPollResult::Unreachable);
        for (const LinkPollResult r : {LinkPollResult::RoleMissing, LinkPollResult::Declined, LinkPollResult::Expired, LinkPollResult::Limited,
                                       LinkPollResult::Paused, LinkPollResult::Unknown, LinkPollResult::Unreachable}) {
            LinkPoll q;
            q.result = r;
            EXPECT(!linkStopText(q).empty());
        }
    }

    {  // "Start over" on Our servers
        EXPECT(guardianResetAsk("ours").find("on Our servers start again") != std::string::npos && guardianWhere("elsewhere").empty());
        EXPECT(guardianResetAsk("this-pc").find("Every Guardian you have on This PC, with the vault") == 0);
        const ResetResult ok = guardianResetAnswer(200, "{\"result\":\"ok\"}");
        EXPECT(ok.done && ok.text.find("Our servers") != std::string::npos);
        for (const int status : {200, 403, 404, 405, 426}) {
            const ResetResult r = guardianResetAnswer(status, "Method Not Allowed");
            EXPECT(!r.done && r.text == "Starting over is not available on this server yet.");
        }
        EXPECT(guardianResetAnswer(0, "").text.find("Can't reach Our servers") == 0);
        EXPECT(guardianResetAnswer(409, "{\"result\":\"session_open\"}").text.find("still connected") != std::string::npos);
        EXPECT(guardianResetAnswer(429, "{\"result\":\"already_reset\",\"retry\":3601}").text.find("Try again in 2 hours.") != std::string::npos);
        EXPECT(guardianResetAnswer(401, "{\"result\":\"key_refused\"}").text == kUnknownGuardianText);
        EXPECT(guardianResetAnswer(500, "{\"result\":\"failed\"}").text.find("unchanged") != std::string::npos);
        EXPECT(guardianResetAnswer(502, "").text.find("status 502") != std::string::npos);
    }

    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("hosted_tests: all passed");
    return 0;
}
