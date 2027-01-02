// SPDX-FileCopyrightText: Copyright 2026 xpbeats00-sudo (Platinum Banner)
// SPDX-License-Identifier: GPL-2.0-or-later
#include "d1l/bindings.h"

#include <algorithm>
#include <cctype>

namespace d1l {
namespace {

std::string_view trimView(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

struct Named {
    const char* name;
    const char* label;
};
const Named kLabels[] = {
    {"lshift", "Left Shift"}, {"rshift", "Right Shift"}, {"lctrl", "Left Ctrl"},   {"rctrl", "Right Ctrl"},
    {"lalt", "Left Alt"},     {"ralt", "Right Alt"},     {"space", "Space"},       {"tab", "Tab"},
    {"enter", "Enter"},       {"capslock", "Caps Lock"}, {"backspace", "Backspace"}, {"delete", "Delete"},
    {"insert", "Insert"},     {"home", "Home"},          {"end", "End"},           {"pgup", "Page Up"},
    {"pgdown", "Page Down"},  {"up", "Up"},              {"down", "Down"},         {"left", "Left"},
    {"right", "Right"},       {"grave", "`"},            {"minus", "-"},           {"equals", "="},
    {"lbracket", "["},        {"rbracket", "]"},         {"backslash", "\\"},      {"semicolon", ";"},
    {"apostrophe", "'"},      {"comma", ","},            {"period", "."},          {"slash", "/"},
    {"kpenter", "Numpad Enter"}, {"kpplus", "Numpad +"}, {"kpminus", "Numpad -"},  {"kpasterisk", "Numpad *"},
    {"kpslash", "Numpad /"},  {"kpperiod", "Numpad ."},
    {"sidebuttonback", "Mouse 4"}, {"sidebuttonforward", "Mouse 5"},
    {"mousewheelup", "Wheel Up"},  {"mousewheeldown", "Wheel Down"},
    {"mousewheelleft", "Wheel Left"}, {"mousewheelright", "Wheel Right"},
    // The function keys the emulator has no fixed hotkey on (or one this page moves).
    {"f1", "F1"}, {"f7", "F7"}, {"f8", "F8"}, {"f10", "F10"}, {"f11", "F11"}, {"f12", "F12"},
};

// Fixed extras of the layout: {control, key, comment}.
struct Extra {
    const char* control;
    const char* key;
};
const Extra kExtras[] = {
    {"triangle", "2"},        {"triangle", "grave"}, {"triangle", "mousewheelup"}, {"triangle", "mousewheeldown"},
    {"circle", "backspace"},  {"touchpad_center", "m"}, {"cross", "enter"},    {"pad_up", "up"},             {"pad_down", "down"},
    {"pad_left", "left"},     {"pad_right", "right"}, {"triangle", "kp8"},         {"circle", "kp6"},
    {"cross", "kp2"},         {"square", "kp4"},
};

}  // namespace

const std::vector<BindAction>& bindActions() {
    static const std::vector<BindAction> actions = {
        {"forward", "Move forward", "w", "axis_left_y_minus", nullptr},
        {"back", "Move back", "s", "axis_left_y_plus", nullptr},
        {"left", "Move left", "a", "axis_left_x_minus", nullptr},
        {"right", "Move right", "d", "axis_left_x_plus", nullptr},
        {"jump", "Jump", "space", "cross", nullptr},
        {"sprint", "Sprint", "lshift", "l3", nullptr},
        {"crouch", "Crouch", "lctrl", "circle", nullptr},
        {"reload", "Reload", "r", "square", nullptr},
        {"interact", "Interact (hold)", "e", "square", nullptr},
        {"melee", "Melee", "c", "r1", nullptr},
        {"grenade", "Grenade", "q", "l1", nullptr},
        {"super", "Super", "f", "l1", "r1"},
        {"switch", "Switch weapon", "1", "triangle", nullptr},
        {"heavy", "Heavy weapon (hold)", "3", "triangle", nullptr},
        {"character", "Character screen", "i", "options", nullptr},
        {"ghost", "Ghost / Director", "tab", "touchpad_center", nullptr},
        {"teleport", "Teleport forward (This PC)", "f1", "hotkey_d1_teleport", nullptr},
        {"panel", "Settings panel", "f10", "hotkey_d1_panel", nullptr},
        {"fullscreen", "Fullscreen", "f11", "hotkey_fullscreen", nullptr},
        {"screenshot", "Screenshot", "f12", "hotkey_capture_frame", nullptr},
        {"mousestick", "Mouse as stick on / off", "f7", "hotkey_toggle_mouse_to_joystick", nullptr},
        {"reloadkeys", "Reload the key file", "f8", "hotkey_reload_inputs", nullptr},
    };
    return actions;
}

bool isShortcut(const BindAction& a) { return std::string_view(a.control).substr(0, 7) == "hotkey_"; }

namespace {
bool canUnmap(const BindAction& a) { return isShortcut(a) && std::string_view(a.id) != "panel"; }
const BindAction* findAction(std::string_view id) {
    for (const BindAction& a : bindActions()) {
        if (id == a.id) return &a;
    }
    return nullptr;
}
}  // namespace

bool bindableFor(const BindAction& a, std::string_view key) {
    if (key == kUnmapped) return canUnmap(a);
    const bool keyboardOnly = std::string_view(a.id) == "panel" || std::string_view(a.id) == "teleport";
    const bool mouse = key.find("button") != std::string_view::npos || key.substr(0, 10) == "mousewheel";
    return bindableKey(key) && !(keyboardOnly && mouse);
}

bool assignKey(std::map<std::string, std::string>& keys, const std::string& id, const std::string& key) {
    const BindAction* target = findAction(id);
    if (!target || !bindableFor(*target, key)) return false;
    std::map<std::string, std::string> next = keys;
    for (const BindAction& a : bindActions()) next.emplace(a.id, a.defaultKey);
    const std::string old = next[id];
    const auto holds = [&](const BindAction& a, const std::string& k) { return id != a.id && next[a.id] == k; };
    const BindAction* panel = findAction("panel");
    const std::string fallback = panel->defaultKey;
    const bool fromPanel = holds(*panel, key);
    if (fromPanel && key == fallback) return false;
    for (const BindAction& a : bindActions()) {
        if (!holds(a, key) || &a == panel) continue;
        if (!isShortcut(a) && old == kUnmapped) return false;
        next[a.id] = isShortcut(a) ? std::string(kUnmapped) : old;
    }
    next[id] = key;
    if (fromPanel) {
        for (const BindAction& a : bindActions()) {
            if (!holds(a, fallback) || &a == panel) continue;
            if (!isShortcut(a) && old == kUnmapped) return false;
            next[a.id] = isShortcut(a) ? std::string(kUnmapped) : old;
        }
        next[panel->id] = fallback;
    }
    keys = std::move(next);
    return true;
}

std::map<std::string, std::string> parseBindings(std::string_view ini) {
    std::map<std::string, std::string> keys;
    for (const BindAction& a : bindActions()) keys[a.id] = a.defaultKey;
    std::size_t pos = 0;
    while (pos < ini.size()) {
        std::size_t end = ini.find('\n', pos);
        if (end == std::string_view::npos) end = ini.size();
        const std::string_view line = ini.substr(pos, end - pos);
        pos = end + 1;
        const std::size_t tag = line.find("# d1l:");
        const std::size_t eq = line.find('=');
        if (tag == std::string_view::npos || eq == std::string_view::npos || eq > tag) continue;
        const std::string id(trimView(line.substr(tag + 6)));
        const std::string key(trimView(line.substr(eq + 1, tag - eq - 1)));
        const BindAction* a = findAction(id);
        if (a && bindableFor(*a, key)) keys[id] = key;
    }
    return keys;
}

std::string writeBindingsIni(const std::map<std::string, std::string>& keys) {
    std::string out =
        "# Destiny PC key bindings. Written by the launcher (Settings, Keys); change them there.\n"
        "# Format: <controller control> = <key>. The mouse (look, fire, aim, menu clicks) and Esc are\n"
        "# handled by the game layer, not here. F8 reloads this file in game.\n\n";
    std::vector<std::string> used;
    for (const BindAction& a : bindActions()) {
        const auto it = keys.find(a.id);
        const std::string key = it != keys.end() && bindableFor(a, it->second) ? it->second : a.defaultKey;
        used.push_back(key);
        if (isShortcut(a) && key == a.defaultKey) continue;
        out += std::string(a.control) + " = " + key + "    # d1l:" + a.id + "\n";
        if (a.control2) out += std::string(a.control2) + " = " + key + "    # d1l:" + a.id + "\n";
    }
    // With the panel moved off F10, global.ini's frame counter would fire on F10 beside whatever has that key here.
    const auto panel = keys.find("panel");
    if (panel != keys.end() && panel->second != "f10" && bindableFor(*findAction("panel"), panel->second) && std::find(used.begin(), used.end(), "f10") != used.end())
        out += "hotkey_show_fps = unmapped\n";
    out += "\n# Fixed extras of the layout (left out when a binding above uses the key)\n";
    for (const Extra& e : kExtras) {
        if (std::find(used.begin(), used.end(), e.key) != used.end()) continue;
        out += std::string(e.control) + " = " + e.key + "\n";
    }
    out +=
        "\n# Controller: any gamepad keeps working beside the keyboard\n"
        "triangle = triangle\ncross = cross\nsquare = square\ncircle = circle\n"
        "l1 = l1\nl2 = l2\nl3 = l3\nr1 = r1\nr2 = r2\nr3 = r3\noptions = options\ntouchpad_center = back\n"
        "pad_up = pad_up\npad_down = pad_down\npad_left = pad_left\npad_right = pad_right\n"
        "axis_left_x = axis_left_x\naxis_left_y = axis_left_y\naxis_right_x = axis_right_x\naxis_right_y = axis_right_y\n\n"
        "analog_deadzone = leftjoystick, 5, 127\nanalog_deadzone = rightjoystick, 5, 127\n"
        "analog_deadzone = l2, 5, 127\nanalog_deadzone = r2, 5, 127\n\n"
        "override_controller_color = false, 0, 0, 255\n";
    return out;
}

std::string writePromptLabelsIni(const std::map<std::string, std::string>& keys) {
    const auto key = [&](const char* id) {
        const auto it = keys.find(id);
        std::string label = keyLabel(it != keys.end() && !it->second.empty() ? it->second : "");
        // The game layer shows printable ASCII only; anything else leaves the icon alone.
        for (char c : label) {
            if (c < 0x20 || c > 0x7E || c == '[' || c == ']') return std::string{};
        }
        return label;
    };
    // Icon codes measured on build 56578 (Settings > Button Layout names each control). Cross and
    // circle stay Enter and Esc: that is what they are in every menu, where most prompts appear.
    std::string out =
        "# Keyboard labels for the game's button icons. Written by the launcher (Settings, Keys) from the\n"
        "# key bindings; an empty value leaves that icon as the game draws it.\n"
        "E000=Enter\nE001=Esc\n";
    out += "E002=" + key("reload") + "\n";     // square
    out += "E003=" + key("switch") + "\n";     // triangle
    out += "E006=LMB\nE007=RMB\n";             // R2 fire, L2 aim: the mouse buttons in play
    out += "E008=" + key("grenade") + "\n";    // L1
    out += "E009=" + key("melee") + "\n";      // R1
    out += "E018=" + key("character") + "\n";  // Options
    return out;
}

std::vector<std::string> bindableKeys() {
    std::vector<std::string> out;
    for (char c = 'a'; c <= 'z'; ++c) out.emplace_back(1, c);
    for (char c = '0'; c <= '9'; ++c) out.emplace_back(1, c);
    for (char c = '0'; c <= '9'; ++c) out.push_back(std::string("kp") + c);
    for (const Named& n : kLabels) {
        const std::string_view name = n.name;
        if (name != "delete" && name != "kpplus" && name != "kpminus") out.emplace_back(name);
    }
    return out;
}

bool bindableKey(std::string_view name) {
    const std::vector<std::string> keys = bindableKeys();
    return std::find(keys.begin(), keys.end(), name) != keys.end();
}

std::string keyNameFromVirtualKey(unsigned vk, bool extended) {
    if (vk >= 'A' && vk <= 'Z') return std::string(1, static_cast<char>(vk - 'A' + 'a'));
    if (vk >= '0' && vk <= '9') return std::string(1, static_cast<char>(vk));
    if (vk >= 0x60 && vk <= 0x69) return "kp" + std::to_string(vk - 0x60);  // VK_NUMPAD0..9
    // The emulator has fixed hotkeys on F2-F6, F9, Delete and keypad +/- (d1/PC-CONTROLS.md); F4 even signs
    // the player out. The layout leaves them free, so they cannot be bound here.
    switch (vk) {
    case 0x70: return "f1";
    case 0x76: return "f7";
    case 0x77: return "f8";
    case 0x79: return "f10";
    case 0x7A: return "f11";
    case 0x7B: return "f12";
    case 0x20: return "space";
    case 0x09: return "tab";
    case 0x0D: return extended ? "kpenter" : "enter";
    case 0x08: return "backspace";
    case 0x14: return "capslock";
    case 0x10: case 0xA0: return "lshift";
    case 0xA1: return "rshift";
    case 0x11: return extended ? "rctrl" : "lctrl";
    case 0xA2: return "lctrl";
    case 0xA3: return "rctrl";
    case 0x12: return extended ? "ralt" : "lalt";
    case 0xA4: return "lalt";
    case 0xA5: return "ralt";
    case 0x2D: return "insert";
    case 0x24: return "home";
    case 0x23: return "end";
    case 0x21: return "pgup";
    case 0x22: return "pgdown";
    case 0x26: return "up";
    case 0x28: return "down";
    case 0x25: return "left";
    case 0x27: return "right";
    case 0xC0: return "grave";
    case 0xBD: return "minus";
    case 0xBB: return "equals";
    case 0xDB: return "lbracket";
    case 0xDD: return "rbracket";
    case 0xDC: return "backslash";
    case 0xBA: return "semicolon";
    case 0xDE: return "apostrophe";
    case 0xBC: return "comma";
    case 0xBE: return "period";
    case 0xBF: return "slash";
    case 0x6A: return "kpasterisk";
    case 0x6F: return "kpslash";
    case 0x6E: return "kpperiod";
    default: return {};
    }
}

std::string keyNameFromMouse(unsigned message, unsigned long long wParam) {
    const unsigned high = static_cast<unsigned>(wParam >> 16) & 0xFFFF;  // the X button, or the signed wheel step
    const bool back = static_cast<short>(high) < 0;
    switch (message) {
    case 0x020B: case 0x020D: return high == 1 ? "sidebuttonback" : high == 2 ? "sidebuttonforward" : "";  // WM_XBUTTONDOWN, DBLCLK
    case 0x020A: return high == 0 ? "" : back ? "mousewheeldown" : "mousewheelup";                        // WM_MOUSEWHEEL
    case 0x020E: return high == 0 ? "" : back ? "mousewheelleft" : "mousewheelright";                     // WM_MOUSEHWHEEL
    default: return {};
    }
}

std::string keyLabel(std::string_view keyName) {
    if (keyName == kUnmapped) return "Not set";
    for (const Named& n : kLabels) {
        if (keyName == n.name) return n.label;
    }
    if (keyName.size() > 2 && keyName.substr(0, 2) == "kp") return "Numpad " + std::string(keyName.substr(2));
    std::string s(keyName);
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace d1l
