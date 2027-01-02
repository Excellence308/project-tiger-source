// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Unit tests for the typed WebView2 JSON bridge (d1l/ui_bridge.h).
#include <cstdio>
#include <string>

#include "d1l/json.h"
#include "d1l/bindings.h"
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
        auto a = parseClientAction(R"({"type":"home/play","payload":{"mode":"ours"}})");
        EXPECT(a.type == ActionType::Play && a.target == "ours" && a.session.empty());
        a = parseClientAction(R"({"type":"home/play","payload":{"mode":"this-pc","session":"mission1"}})");
        EXPECT(a.type == ActionType::Play && a.target == "this-pc" && a.session == "mission1");
        for (const char* bad : {R"("ours","session":"mission1")", R"("this-pc","session":"tower")", R"("this-pc","session":false)", R"("this-pc","session":"x")", R"("test")", R"("modded-this-pc")"}) {
            EXPECT(parseClientAction(std::string(R"({"type":"home/play","payload":{"mode":)") + bad + "}}").type == ActionType::Invalid);
        }
        EXPECT(parseClientAction(R"({"type":"home/play","payload":{"mode":"x"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/play"})").type == ActionType::Invalid);
        const std::string info = encodeInfoMessage({"", "", "", "Servers restart soon wss://h.example/x"});
        EXPECT(has(info, "state/info") && has(info, "[redacted]") && !has(info, "wss://"));

        a = parseClientAction(R"({"type":"tools/teleport","payload":{"enabled":true}})");
        EXPECT(a.type == ActionType::TestTool && a.target == "teleport" && a.enabled);
        EXPECT(parseClientAction(R"({"type":"tools/open-items"})").target == "items");
        EXPECT(parseClientAction(R"({"type":"tools/open-tim"})").target == "tim");
        EXPECT(parseClientAction(R"({"type":"tools/open-sandbox"})").target == "sandbox");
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

        // the Controls page
        EXPECT(parseClientAction(R"({"type":"settings/get-controls"})").type == ActionType::GetControls);
        const auto controls = [](const std::string& look) {
            return parseClientAction(R"({"type":"settings/save-controls","payload":{"pcLayout":true,"kbmPrompts":true,"invertY":true,"adsSens":"0.6","lookSens":)" + look + "}}");
        };
        a = controls(R"("1.5")");
        EXPECT(a.type == ActionType::SaveControls && a.controls.pcLayout && a.controls.kbmPrompts && a.controls.invertY && a.controls.lookSens == "1.5" && a.controls.adsSens == "0.6");
        for (const char* good : {R"("")", R"(".5")", R"("2.")", R"("100")"}) EXPECT(controls(good).type == ActionType::SaveControls);
        // one line of the settings file and nothing else: no line end, no hexadecimal, no exponent, no number that is not text
        for (const char* bad : {R"("0")", R"("101")", R"("-1")", R"("\n1")", R"(" 1")", R"("0x1")", R"("1e1")", R"("1.2.3")", R"(".")", R"("0.0000000000001")", "1", "null"}) {
            EXPECT(controls(bad).type == ActionType::Invalid);
        }
        EXPECT(parseClientAction(R"({"type":"settings/save-controls"})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/save-controls","payload":{"pcLayout":true}})").type == ActionType::Invalid);
        const std::string keys = encodeControlsMessage(a.controls, true, "");
        EXPECT(has(keys, R"("type":"state/controls")") && has(keys, R"("lookSens":"1.5")") && has(keys, R"("saved":true)"));

        // the Game page
        EXPECT(parseClientAction(R"({"type":"settings/get-game"})").type == ActionType::GetGame);
        a = parseClientAction(R"({"type":"settings/save-game","payload":{"discord":false,"direct":false,"native":true,"towerNpcs":false,"noIdleKick":true,"ascendToLight":true,"startItems":true}})");
        EXPECT(a.type == ActionType::SaveGame && a.game.noIdleKick && a.game.ascendToLight && !a.game.discord && !a.game.direct && a.game.native && !a.game.towerNpcs && a.game.startItems);
        EXPECT(parseClientAction(R"({"type":"settings/save-game","payload":{"discord":1,"direct":false,"native":true,"towerNpcs":false,"noIdleKick":true,"ascendToLight":true,"startItems":true}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/save-game","payload":{"discord":true,"direct":false,"native":true,"towerNpcs":false,"startItems":true}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/save-game","payload":{"discord":true,"direct":false,"native":true,"towerNpcs":false,"noIdleKick":true,"startItems":true}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/save-game","payload":{"discord":true}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/save-game"})").type == ActionType::Invalid);
        EXPECT(has(encodeGameMessage(a.game, false, true, ""), R"("unsupported":["native"])") && has(encodeGameMessage(a.game, false, true, ""), R"("native":true)"));
        EXPECT(!has(encodeGameMessage(a.game, true, true, ""), "unsupported") && has(encodeGameMessage(a.game, true, true, ""), R"("type":"state/game")"));

        // the Servers page
        EXPECT(parseClientAction(R"({"type":"settings/get-servers"})").type == ActionType::GetServers);
        a = parseClientAction(R"({"type":"settings/set-servers","payload":{"servers":"local"}})");
        EXPECT(a.type == ActionType::SetServers && a.servers == Servers::Local);
        EXPECT(parseClientAction(R"({"type":"settings/set-servers","payload":{"servers":"hosted"}})").servers == Servers::Hosted);
        for (const char* bad : {R"({"servers":"test"})", R"({"servers":1})", "{}"}) {
            EXPECT(parseClientAction(std::string(R"({"type":"settings/set-servers","payload":)") + bad + "}").type == ActionType::Invalid);
        }
        a = parseClientAction(R"({"type":"settings/rename-guardian","payload":{"name":"Ada_1"}})");
        EXPECT(a.type == ActionType::RenameGuardian && a.name == "Ada_1");
        for (const char* bad : {R"({"name":"ab"})", R"({"name":"Ada Two"})", R"({"name":"d1t_ABCDEFGHJKMNPQRSTVWXYZ0123456789"})", R"({"name":5})", "{}"}) {
            EXPECT(parseClientAction(std::string(R"({"type":"settings/rename-guardian","payload":)") + bad + "}").type == ActionType::Invalid);
        }
        EXPECT(parseClientAction(R"({"type":"settings/start-over","payload":{"confirmed":true,"server":"ours"}})").type == ActionType::StartOver);
        for (const char* bad : {R"({"confirmed":true})", R"({"confirmed":true,"server":"test"})", R"({"confirmed":true,"server":1})"}) {
            EXPECT(parseClientAction(std::string(R"({"type":"settings/start-over","payload":)") + bad + "}").type == ActionType::Invalid);
        }
        for (const char* bad : {R"({"confirmed":false})", R"({"confirmed":1})", "{}"}) {
            EXPECT(parseClientAction(std::string(R"({"type":"settings/start-over","payload":)") + bad + "}").type == ActionType::Invalid);
        }
        EXPECT(parseClientAction(R"({"type":"settings/start-over"})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/sign-in"})").type == ActionType::SignIn);
        EXPECT(parseClientAction(R"({"type":"settings/save-key","payload":{"key":"d1t_ABC"}})").type == ActionType::Invalid);  // nobody types a key any more
        // The Keys page: every action needs a key that can be bound.
        std::map<std::string, std::string> binds = parseBindings("");
        const auto saveKeys = [&] {
            std::string list;
            for (const auto& [id, key] : binds) list += (list.empty() ? "\"" : ",\"") + id + "\":\"" + key + "\"";
            return parseClientAction("{\"type\":\"settings/save-keys\",\"payload\":{\"keys\":{" + list + "}}}");
        };
        EXPECT(parseClientAction(R"({"type":"settings/get-keys"})").type == ActionType::GetKeys);
        binds["jump"] = "sidebuttonback";
        EXPECT(saveKeys().type == ActionType::SaveKeys && saveKeys().keys == binds);
        EXPECT(has(encodeKeysMessage(binds, true, false, true, ""), R"("type":"state/keys")") && has(encodeKeysMessage(binds, true, false, true, ""), R"("key":"sidebuttonback")"));
        for (const char* bad : {"f4", "delete", "", "leftbutton"}) {
            binds["jump"] = bad;
            EXPECT(saveKeys().type == ActionType::Invalid && saveKeys().keys.empty());
        }
        EXPECT(!has(encodeKeysMessage(binds, true, false, false, ""), "leftbutton"));  // a file edited by hand: the default is shown
        binds.erase("jump");
        EXPECT(saveKeys().type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"settings/save-keys","payload":{"keys":"q"}})").type == ActionType::Invalid);
        ServersSnapshot sv;
        sv.servers = Servers::Local;
        sv.guardian = "Ada_1";
        sv.error = "x d1t_ABCDEFGHJKMNPQRSTVWXYZ0123456789";
        const std::string servers = encodeServersMessage(sv);
        EXPECT(has(servers, R"("type":"state/servers")") && has(servers, R"("servers":"local")") && has(servers, R"("guardian":"Ada_1")")  && !has(servers, "key"));
        sv.guardian = "not a name";
        EXPECT(has(encodeServersMessage(sv), R"("guardian":"")"));

        for (const char* t : {"settings", "setup", "report-send", "report-save", "activities", "known-issues"}) {
            a = parseClientAction(std::string(R"({"type":"home/open","payload":{"target":")") + t + R"("}})");
            EXPECT(a.type == ActionType::HomeOpen && a.target == t);
        }
        EXPECT(parseClientAction(R"({"type":"home/open","payload":{"target":"discord"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/open","payload":{"target":"playing "}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/open","payload":{"target":"playing"}})").type == ActionType::HomeOpen);
        EXPECT(parseClientAction(R"({"type":"home/open","payload":{"target":"updates"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/open","payload":{"target":5}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"home/open"})").type == ActionType::Invalid);
        EXPECT(has(encodeInfoMessage({"", "", "", "", false, 17}), R"("language":17)"));
        const std::string setupInfo = encodeInfoMessage({"", "", "", "", false, 1, "Setup 3 of 5", "Setup needed", "Find the game", "hint", "this-pc"});
        EXPECT(has(setupInfo, R"("setup":"Setup 3 of 5")") && has(setupInfo, R"("setupState":"Setup needed")") && has(setupInfo, R"("setupNext":"Find the game")") &&
               has(setupInfo, R"("setupHint":"hint")") && has(setupInfo, R"("playMode":"this-pc")"));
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

        a = parseClientAction(R"({"type":"clan/action","payload":{"op":"create","name":"Night Owls","tag":"OWL"}})");
        EXPECT(a.type == ActionType::Clan && a.target == "create" && a.name == "Night Owls" && a.tag == "OWL");
        EXPECT(parseClientAction(R"({"type":"clan/action","payload":{"op":"leave"}})").type == ActionType::Clan);
        EXPECT(parseClientAction(R"({"type":"clan/action","payload":{"op":"../internal"}})").type == ActionType::Invalid);
        EXPECT(parseClientAction(R"({"type":"clan/action","payload":{"op":"create","name":"Owls","tag":"OWLSX"}})").type == ActionType::Invalid);
        const std::string clan = encodeClanMessage(200, R"({"clan":null,"invites":["Owls"],"clans":[]})");
        EXPECT(has(clan, R"("type":"state/clan")") && has(clan, R"("invites":["Owls"])") && has(clan, R"("error":"")"));
        EXPECT(has(encodeClanMessage(400, R"({"error":"You are in no clan."})"), "You are in no clan."));
        EXPECT(has(encodeClanMessage(0, ""), "no connection"));
        EXPECT(clanRequestBody("Night Owls", "OWL") == R"({"name":"Night Owls","tag":"OWL"})");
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

    if (failures) return 1;
    std::printf("bridge_tests: all checks passed\n");
    return 0;
}
