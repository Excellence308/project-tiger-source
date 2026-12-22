// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Unit tests for the typed WebView2 JSON bridge (d1l/ui_bridge.h).
#include <cstdio>
#include <string>

#include "d1l/json.h"
#include "d1l/ui_bridge.h"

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
}  // namespace

int main() {
    using namespace d1l;

    // 1. encodeInitMessage round-trips cleanly and selects serversMode.
    {
        InitSnapshot init{"0.1.10", "Tester release 0.1.10", true, Servers::Hosted};
        const std::string raw = encodeInitMessage(init);
        Json parsed;
        std::string err;
        EXPECT(Json::parse(raw, parsed, err));
        EXPECT(parsed.find("type")->asString() == "init");
        const Json* p = parsed.find("payload");
        EXPECT(p && p->find("version")->asString() == "0.1.10");
        EXPECT(p->find("releaseLabel")->asString() == "Tester release 0.1.10");
        EXPECT(p->find("testerMode")->asBool() == true);
        EXPECT(p->find("serversMode")->asString() == "hosted");
    }

    // 2. encodeUpdateStateMessage computes percentages, titles, and details.
    {
        const UpdateSnapshot snap = snapshotFromUpdate(BridgePhase::Updating, BridgeStep::Download, 5242880, 10485760, "0.1.10", "");
        const std::string raw = encodeUpdateStateMessage(snap);
        Json parsed;
        std::string err;
        EXPECT(Json::parse(raw, parsed, err));
        EXPECT(parsed.find("type")->asString() == "state/update");
        const Json* p = parsed.find("payload");
        EXPECT(p && p->find("phase")->asString() == "updating");
        EXPECT(p->find("step")->asString() == "download");
        EXPECT(p->find("progressPct")->asInt() == 50);
        EXPECT(p->find("title")->asString() == "Updating to 0.1.10...");
        EXPECT(has(p->find("detail")->asString(), "5.0 MB of 10.0 MB"));
    }

    // 3. Secret boundary: wss:// relay URLs and d1t_ keys never survive outgoing encoding.
    {
        const UpdateSnapshot leaky = snapshotFromUpdate(
            BridgePhase::Failed, BridgeStep::Download, 0, 0, "0.1.10",
            "relay failed at wss://secret.example.test/ws with d1t_0123456789ABCDEFGHJKMNPQRSTVWXYZ");
        const std::string raw = encodeUpdateStateMessage(leaky);
        EXPECT(bridgeTextRedacted(raw));
        EXPECT(!has(raw, "wss://"));
        EXPECT(!has(raw, "d1t_"));
        EXPECT(has(raw, "[redacted]"));

        const UpdateSnapshot leakyUrl = snapshotFromUpdate(BridgePhase::Failed, BridgeStep::Download, 0, 0, "wss://x.y", "plain error");
        const std::string raw2 = encodeUpdateStateMessage(leakyUrl);
        EXPECT(bridgeTextRedacted(raw2));
        EXPECT(!has(raw2, "wss://"));
    }

    // 4. ClientAction parsing & rejection of invalid/unknown payloads.
    {
        auto a = parseClientAction(R"({"type":"ui/ready"})");
        EXPECT(a.type == ActionType::UiReady && a.error.empty());

        a = parseClientAction(R"({"type":"update/retry"})");
        EXPECT(a.type == ActionType::UpdateRetry);

        a = parseClientAction(R"({"type":"window/close"})");
        EXPECT(a.type == ActionType::WindowClose);

        a = parseClientAction(R"({"type":"open/external","payload":{"target":"discord"}})");
        EXPECT(a.type == ActionType::OpenExternal && a.target == "discord");

        EXPECT(parseClientAction(R"({"type":"open/external","payload":{"target":"calc.exe"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"unknown/op"})").type == ActionType::Invalid);
        EXPECT(parseClientAction("not json").type == ActionType::Invalid);
        EXPECT(parseClientAction("[]").type == ActionType::Invalid);
    }

    // 5. Home: play modes, info panels, friends.
    {
        auto a = parseClientAction(R"({"type":"home/play","payload":{"mode":"test"}})");
        EXPECT(a.type == ActionType::Play && a.target == "test");
        a = parseClientAction(R"({"type":"home/play","payload":{"mode":"test-this-pc","session":"tower"}})");
        EXPECT(a.type == ActionType::Play && a.target == "test-this-pc" && a.session == "tower");
        a = parseClientAction(R"({"type":"home/play","payload":{"mode":"test","session":"tower"}})");
        EXPECT(a.type == ActionType::Play && a.session == "tower");
        a = parseClientAction(R"({"type":"home/play","payload":{"mode":"test","session":"mission1","activity":168}})");
        EXPECT(a.type == ActionType::Play && a.activity == 168);
        EXPECT(parseClientAction(R"({"type":"home/play","payload":{"mode":"test","session":"tower","activity":5}})").type == ActionType::Invalid);
        a = parseClientAction(R"({"type":"home/play","payload":{"mode":"ours","session":"tower"}})");
        EXPECT(a.type == ActionType::Play && a.session.empty());
        EXPECT(parseClientAction(R"({"type":"home/play","payload":{"mode":"test","session":"x"}})").type == ActionType::Invalid);
        a = parseClientAction(R"({"type":"home/play","payload":{"mode":"test","session":"test-together"}})");
        EXPECT(a.type == ActionType::Play && a.target == "test" && a.session == "test-together" && a.activity == 0);
        EXPECT(parseClientAction(R"({"type":"home/play","payload":{"mode":"test-this-pc","session":"test-together"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/play","payload":{"mode":"test","session":"test-together","activity":5}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/play","payload":{"mode":"x"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/play"})").type == ActionType::Invalid);

        const std::string info = encodeInfoMessage({"", "", "", "Servers restart soon wss://h.example/x"});
        EXPECT(has(info, "state/info") && has(info, "[redacted]") && !has(info, "wss://"));

        a = parseClientAction(R"({"type":"tools/teleport","payload":{"enabled":true}})");
        EXPECT(a.type == ActionType::TestTool && a.target == "teleport" && a.enabled);
        EXPECT(parseClientAction(R"({"type":"tools/open-items"})").target == "items");
        EXPECT(parseClientAction(R"({"type":"tools/teleport"})").type == ActionType::Invalid);
        EXPECT(has(encodeInfoMessage({"", "", "", "", true}), R"("teleport":true)"));
        a = parseClientAction(R"({"type":"settings/set-language","payload":{"id":5}})");
        EXPECT(a.type == ActionType::SetLanguage && a.language == 5);
        EXPECT(parseClientAction(R"({"type":"settings/set-language","payload":{"id":0}})").type == ActionType::SetLanguage);
        EXPECT(parseClientAction(R"({"type":"settings/set-language","payload":{"id":99}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/set-language","payload":{"id":"5"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/set-language"})").type == ActionType::Invalid);
        // the Display page
        EXPECT(parseClientAction(R"({"type":"settings/get-display"})").type == ActionType::GetDisplay);
        const std::string save = R"({"type":"settings/save-display","payload":{"width":2560,"height":1440,"fullscreen":"borderless","fps":120,"guard":2,"floorFps":40,"showFps":true,"fps60":true}})";
        a = parseClientAction(save);
        EXPECT(a.type == ActionType::SaveDisplay && a.display.width == 2560 && a.display.height == 1440 && a.display.fullscreen == "borderless");
        EXPECT(a.display.fps == 120 && a.display.guard == 2 && a.display.floorFps == 40 && a.display.showFps && a.display.fps60);
        const auto with = [&](const std::string& from, const std::string& to) {
            std::string t = save;
            t.replace(t.find(from), from.size(), to);
            return parseClientAction(t).type;
        };
        EXPECT(with("\"fps\":120", "\"fps\":-2") == ActionType::SaveDisplay);  // the monitor's rate
        EXPECT(with("\"fps\":120", "\"fps\":-1") == ActionType::SaveDisplay);
        EXPECT(with("\"fps\":120", "\"fps\":0") == ActionType::SaveDisplay);
        for (const char* bad : {"5", "1001", "60.5", "\"60\"", "null"}) EXPECT(with("\"fps\":120", std::string("\"fps\":") + bad) == ActionType::Invalid);
        EXPECT(with("2560", "100") == ActionType::Invalid);
        EXPECT(with("borderless", "window\\nD1_X=1") == ActionType::Invalid);  // nothing but the known words reaches the settings file
        EXPECT(with("\"guard\":2", "\"guard\":3") == ActionType::Invalid);
        EXPECT(with("\"floorFps\":40", "\"floorFps\":61") == ActionType::Invalid);
        EXPECT(with(",\"fps60\":true", "") == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/save-display"})").type == ActionType::Invalid);
        const std::string shown = encodeDisplayMessage(parseClientAction(save).display, true, "");
        EXPECT(has(shown, R"("type":"state/display")") && has(shown, R"("width":2560)") && has(shown, R"("fps60":true)") && has(shown, R"("saved":true)"));
        EXPECT(has(encodeDisplayMessage({}, false, "x wss://h.example"), "[redacted]"));

        for (const char* t : {"settings", "setup", "report-send", "report-save", "activities", "known-issues"}) {
            a = parseClientAction(std::string(R"({"type":"home/open","payload":{"target":")") + t + R"("}})");
            EXPECT(a.type == ActionType::HomeOpen && a.target == t);
        }
        EXPECT(parseClientAction(R"({"type":"home/open","payload":{"target":"discord"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/open","payload":{"target":"updates"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/open","payload":{"target":5}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/open"})").type == ActionType::Invalid);
        EXPECT(has(encodeInfoMessage({"", "", "", "", false, 17}), R"("language":17)"));
        const std::string setupInfo = encodeInfoMessage({"", "", "", "", false, 1, "Setup 3 of 5", "Setup needed", "Find the game", "hint", "Our servers only."});
        EXPECT(has(setupInfo, R"("setup":"Setup 3 of 5")") && has(setupInfo, R"("setupState":"Setup needed")") && has(setupInfo, R"("setupNext":"Find the game")") &&
               has(setupInfo, R"("setupHint":"hint")") && has(setupInfo, R"("activitiesWhy":"Our servers only.")"));
        a = parseClientAction(R"({"type":"friends/action","payload":{"op":"request","name":"Ada"}})");
        EXPECT(a.type == ActionType::Friends && a.target == "request" && a.name == "Ada");
        EXPECT(parseClientAction(R"({"type":"friends/action","payload":{"op":"refresh"}})").type == ActionType::Friends);
        EXPECT(parseClientAction(R"({"type":"friends/action","payload":{"op":"remove"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"friends/action","payload":{"op":"nuke","name":"Ada"}})").type == ActionType::Invalid);

        const std::string ok = encodeFriendsMessage(200, R"({"friends":[{"name":"Ada","online":true},{"name":"!!","online":true}],"incoming":["Bob"],"outgoing":[]})");
        EXPECT(has(ok, R"("friends":[{"name":"Ada","online":true}])") && has(ok, R"("incoming":["Bob"])") && has(ok, R"("error":"")"));
        EXPECT(has(encodeFriendsMessage(404, R"({"error":"No such Guardian."})"), "No such Guardian."));
        EXPECT(has(encodeFriendsMessage(0, ""), "no connection"));
        EXPECT(has(encodeFriendsMessage(200, "{}"), "does not understand"));
        EXPECT(friendsRequestBody("Ada") == R"({"name":"Ada"})");
    }

    // 5b. The public info endpoints.
    {
        EXPECT(siteApiUrl("https://d1reimagined.com/api/releases/latest", kPlayersOnlinePath) == "https://d1reimagined.com/api/players-online");
        EXPECT(siteApiUrl("nonsense", kRotationPath).empty());
        EXPECT(playersOnlineText(R"({"online":3,"in_activity":null})") == "3 players online");
        EXPECT(playersOnlineText(R"({"online":1})") == "1 player online");
        EXPECT(playersOnlineText(R"({"online":"3"})").empty() && playersOnlineText("nope").empty() && playersOnlineText(R"({"online":-1})").empty());
        EXPECT(rotationText(R"({"week_start":"2026-12-15T09:00:00Z","items":[{"kind":"Weekly","name":"Nightfall X"},{"kind":"","name":"Y"}]})") == "Weekly: Nightfall X; Y");
        EXPECT(rotationText(R"({"week_start":"2026-12-15T09:00:00Z","items":[]})") == "Rotation not published yet (week of 2026-12-15)");
        EXPECT(rotationText(R"({"items":[]})") == "Rotation not published yet");
        EXPECT(rotationText(R"({"week_start":"x"})").empty());
    }

    // 6. The test server address from launcher.env.
    {
        EXPECT(testRelayFromEnvText("D1_SERVERS=hosted\nD1_TEST_RELAY_URL=wss://test.example/ws\n") == "wss://test.example/ws");
        EXPECT(testRelayFromEnvText("D1_TEST_RELAY_URL=http://x\n").empty());
        EXPECT(testRelayFromEnvText("D1_SERVERS=hosted\n").empty());
    }

    if (failures) return 1;
    std::printf("bridge_tests: all checks passed\n");
    return 0;
}
