// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include "core/d1_controls_rewrite.h"
#include "core/d1_hotkeys.h"

namespace Core::D1Controls {
namespace {

constexpr std::string_view Marker =
    "# Keyboard and mouse wheel (F10 > Controls rewrites this block)";

TEST(D1ControlsRewriteTest, WritesBlockWhenOtherLinesEmpty) {
    std::array<std::vector<std::string>, ControlActions.size()> keys{};
    keys[0] = {"w"};
    keys[SuperActionIndex] = {"f"};

    const std::string out = RewriteControlsBlock({}, 0, keys, Marker);
    EXPECT_NE(out.find(Marker), std::string::npos);
    EXPECT_NE(out.find("axis_left_y_minus = w"), std::string::npos);
    EXPECT_NE(out.find("l1 = f"), std::string::npos);
    EXPECT_NE(out.find("r1 = f"), std::string::npos);
}

TEST(D1ControlsRewriteTest, WritesBlockWhenFileHasOnlyComments) {
    std::array<std::vector<std::string>, ControlActions.size()> keys{};
    keys[4] = {"space"};
    const std::vector<std::string> comments = {"# Header comment", "# Second comment"};

    const std::string out = RewriteControlsBlock(comments, comments.size(), keys, Marker);
    const auto comment_pos = out.find("# Second comment");
    const auto block_pos = out.find(Marker);
    ASSERT_NE(comment_pos, std::string::npos);
    ASSERT_NE(block_pos, std::string::npos);
    EXPECT_LT(comment_pos, block_pos);
    EXPECT_NE(out.find("cross = space"), std::string::npos);
}

TEST(D1ControlsRewriteTest, WritesBlockWhenOriginalKeyLinesWereAtEndOfFile) {
    std::array<std::vector<std::string>, ControlActions.size()> keys{};
    keys[7] = {"mousewheelup"};
    const std::vector<std::string> non_key_lines = {
        "# controller settings",
        "gamepad_deadzone = 10",
        "controller_cross = cross",
    };

    // Original parser sets insert_at == other_lines.size() when all key lines were trailing.
    const std::string out = RewriteControlsBlock(non_key_lines, non_key_lines.size(), keys, Marker);
    EXPECT_NE(out.find("gamepad_deadzone = 10"), std::string::npos);
    EXPECT_NE(out.find("r2 = mousewheelup"), std::string::npos);
    EXPECT_LT(out.find("controller_cross = cross"), out.find(Marker));
}

TEST(D1ControlsRewriteTest, PreservesMidFileInsertionPointAndWritesAtomically) {
    std::array<std::vector<std::string>, ControlActions.size()> keys{};
    keys[9] = {"e"};
    const std::vector<std::string> lines = {"# top", "footer = keep"};

    const std::string out = RewriteControlsBlock(lines, 1, keys, Marker);
    EXPECT_LT(out.find("# top"), out.find(Marker));
    EXPECT_LT(out.find("square = e"), out.find("footer = keep"));

    const auto dir = std::filesystem::temp_directory_path() / "d1_controls_test";
    const auto target = dir / "test.ini";
    ASSERT_TRUE(WriteIniAtomic(target, out));
    {
        std::ifstream in(target, std::ios::binary);
        std::string read_back((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
        EXPECT_EQ(read_back, out);
    }
    EXPECT_FALSE(std::filesystem::exists(dir / "test.ini.tmp"));
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

bool IsKey(const std::string& token) {
    return token == "f1" || token == "f2" || token == "f10" || token == "f11";
}

TEST(D1HotkeysTest, MissingLinesMeanTodaysKeys) {
    const D1Hotkeys::Lines none;
    EXPECT_EQ(D1Hotkeys::PanelToken(none, IsKey), "f10");
    EXPECT_EQ(D1Hotkeys::TeleportToken(none, IsKey), "f1");
    EXPECT_EQ(D1Hotkeys::ValueIn(none, "hotkey_fullscreen"), "f11");
    EXPECT_EQ(D1Hotkeys::ValueIn(none, "hotkey_quit"), "unmapped");
}

TEST(D1HotkeysTest, PanelKeyCannotBeLost) {
    for (const char* value : {"unmapped", "", "escape", "leftbutton", "nonsense", "lctrl,f2"}) {
        const D1Hotkeys::Lines lines{{"hotkey_d1_panel", value}};
        EXPECT_EQ(D1Hotkeys::PanelToken(lines, IsKey), "f10") << value;
    }
    EXPECT_EQ(D1Hotkeys::PanelToken({{"hotkey_d1_panel", "f2"}}, IsKey), "f2");
    EXPECT_EQ(D1Hotkeys::TeleportToken({{"hotkey_d1_teleport", "unmapped"}}, IsKey), "unmapped");
    EXPECT_EQ(D1Hotkeys::TeleportToken({{"hotkey_d1_teleport", "nonsense"}}, IsKey), "f1");
}

TEST(D1HotkeysTest, HoldersIncludeKeysNoLineNames) {
    EXPECT_EQ(D1Hotkeys::Holders({{"hotkey_show_fps", "f10"}}, "f10"),
              (std::vector<std::string>{"hotkey_d1_panel", "hotkey_show_fps"}));
    EXPECT_TRUE(D1Hotkeys::Holders({{"hotkey_d1_panel", "f2"}}, "f10").empty());
}

TEST(D1HotkeysTest, HotkeyLinesRoundTripThroughTheRewrite) {
    std::array<std::vector<std::string>, ControlActions.size()> keys{};
    keys[0] = {"w"};
    std::vector<std::string> lines = {"# top", "hotkey_renderdoc_capture = f12  # old name"};
    D1Hotkeys::SetLine(lines, "hotkey_capture_frame", "f2");
    D1Hotkeys::SetLine(lines, "hotkey_d1_panel", "f11");
    D1Hotkeys::SetLine(lines, "hotkey_d1_panel", "f1");

    const std::string out = RewriteControlsBlock(lines, 1, keys, Marker);
    EXPECT_NE(out.find("hotkey_capture_frame = f2\n"), std::string::npos);
    EXPECT_EQ(out.find("hotkey_renderdoc_capture"), std::string::npos);
    EXPECT_NE(out.find("hotkey_d1_panel = f1\n"), std::string::npos);
    EXPECT_EQ(out.find("hotkey_d1_panel = f11"), std::string::npos);
}

TEST(D1HotkeysTest, AFileWithoutHotkeyLinesGainsNone) {
    const std::array<std::vector<std::string>, ControlActions.size()> keys{};
    EXPECT_EQ(RewriteControlsBlock({"# top"}, 1, keys, Marker).find("hotkey_"), std::string::npos);
}

TEST(D1HotkeysTest, OnlyAValueThatParsesIsNoted) {
    const auto parses = [](const std::string& value) { return IsKey(value); };
    D1Hotkeys::Lines lines{{"hotkey_fullscreen", "f11"}};
    D1Hotkeys::Record(lines, "hotkey_fullscreen", "", parses);
    D1Hotkeys::Record(lines, "hotkey_fullscreen", "nonsense", parses);
    EXPECT_EQ(D1Hotkeys::ValueIn(lines, "hotkey_fullscreen"), "f11");
    EXPECT_EQ(D1Hotkeys::Record(lines, "hotkey_fullscreen", "F2", parses), "f2");
    EXPECT_EQ(D1Hotkeys::ValueIn(lines, "hotkey_fullscreen"), "f2");
}

TEST(D1HotkeysTest, TeleportLosingItsKeyIsSaid) {
    std::vector<std::string> file;
    EXPECT_EQ(D1Hotkeys::TakeKey(file, {}, "f1", "F1", {}, IsKey),
              "Teleport (This PC) had F1 and has no key now.");
    EXPECT_EQ(file, std::vector<std::string>{"hotkey_d1_teleport = unmapped"});
}

TEST(D1HotkeysTest, AHotkeyWithoutARowIsNamed) {
    std::vector<std::string> file;
    EXPECT_EQ(D1Hotkeys::TakeKey(file, {{"hotkey_pause", "f9"}}, "f9", "F9", {}, IsKey),
              "Pause had F9.");
    EXPECT_EQ(file, std::vector<std::string>{"hotkey_pause = unmapped"});
}

TEST(D1HotkeysTest, CrouchAndSprintDoNotBlockAHotkey) {
    constexpr unsigned lshift = 0x0001, lctrl = 0x0040;
    EXPECT_FALSE(D1Hotkeys::InChord(lctrl, 0));                   // crouched, F1 or F10
    EXPECT_FALSE(D1Hotkeys::InChord(lctrl | lshift, 0));          // and sprinting
    EXPECT_TRUE(D1Hotkeys::InChord(0x0100, 0));                   // Alt+F12 with the panel on F12
    EXPECT_TRUE(D1Hotkeys::InChord(0x0400, 0));                   // Windows+key
    EXPECT_FALSE(D1Hotkeys::InChord(0x0100, D1Hotkeys::AltMods)); // the hotkey is Alt
}

TEST(D1HotkeysTest, AReleaseFollowsItsPress) {
    D1Hotkeys::TakenKeys taken;
    EXPECT_FALSE(taken.Release('w')); // pressed in the game, a hotkey by the time it is let go
    taken.Take('t');
    EXPECT_TRUE(taken.Holds('t'));
    EXPECT_TRUE(taken.Release('t'));
    EXPECT_FALSE(taken.Release('t'));
}

TEST(D1HotkeysTest, ASharedFileNamesTheOtherUseAndWritesNothing) {
    EXPECT_EQ(D1Hotkeys::SharedKeyNotice({}, "f11", "F11", IsKey),
              "Full screen also has F11; change that in global.ini.");
}

} // namespace
} // namespace Core::D1Controls
