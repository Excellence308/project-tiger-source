// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cctype>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// D1: the hotkey_* lines of global.ini and of the game's input config (which wins), for the keys
// the emulator reads itself (panel, teleport) and for the F10 panel's Shortcuts rows and texts.
namespace Core::D1Hotkeys {

struct Shortcut {
    const char* name;
    const char* label;
    const char* fallback; ///< the value when neither file has the line
};

// The rows of the panel's Shortcuts group.
inline constexpr std::array Shortcuts{
    Shortcut{"hotkey_d1_teleport", "Teleport forward", "f1"},
    Shortcut{"hotkey_d1_panel", "Open or close this panel", "f10"},
    Shortcut{"hotkey_fullscreen", "Full screen", "f11"},
    Shortcut{"hotkey_capture_frame", "Screenshot", "f12"},
    Shortcut{"hotkey_toggle_mouse_to_joystick", "Free the mouse", "f7"},
    Shortcut{"hotkey_reload_inputs", "Reload keys", "f8"},
};
inline constexpr std::string_view Teleport = Shortcuts[0].name;
inline constexpr std::string_view Panel = Shortcuts[1].name;

/// Hotkey name to value, whitespace and comments stripped.
using Lines = std::map<std::string, std::string, std::less<>>;

/// One name per output: upstream still reads the old name of the capture hotkey.
inline std::string Canonical(std::string_view name) {
    return std::string(name == "hotkey_renderdoc_capture" ? "hotkey_capture_frame" : name);
}

inline std::string ValueIn(const Lines& lines, std::string_view name) {
    if (const auto it = lines.find(name); it != lines.end()) {
        return it->second;
    }
    for (const auto& shortcut : Shortcuts) {
        if (name == shortcut.name) {
            return shortcut.fallback;
        }
    }
    return "unmapped";
}

/// The panel always has a key: F10 when the line names none.
template <typename IsKey>
std::string PanelToken(const Lines& lines, IsKey&& is_key) {
    const std::string value = ValueIn(lines, Panel);
    return is_key(value) ? value : "f10";
}

/// F1 when the line names no key; "unmapped" leaves teleport without one.
template <typename IsKey>
std::string TeleportToken(const Lines& lines, IsKey&& is_key) {
    const std::string value = ValueIn(lines, Teleport);
    return value == "unmapped" || is_key(value) ? value : "f1";
}

/// The hotkeys that have exactly this key.
inline std::vector<std::string> Holders(const Lines& lines, std::string_view token) {
    Lines all = lines;
    for (const auto& shortcut : Shortcuts) {
        all.try_emplace(shortcut.name, shortcut.fallback);
    }
    std::vector<std::string> names;
    for (const auto& [name, value] : all) {
        if (value == token) {
            names.push_back(name);
        }
    }
    return names;
}

/// Notes a hotkey line, its key names in any case. A value that does not parse is not noted, so
/// what was there (global.ini's line, or the default) still stands, as it does for the bindings.
template <typename Parses>
std::string Record(Lines& lines, std::string_view name, std::string value, Parses&& parses) {
    for (char& c : value) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (parses(value)) {
        lines[Canonical(name)] = value;
    }
    return value;
}

// SDL_KMOD_ALT and SDL_KMOD_GUI (checked where SDL is included).
inline constexpr unsigned AltMods = 0x0300;
inline constexpr unsigned GuiMods = 0x0c00;

/// True if a press is someone else's chord (Alt+F12, Windows+key): the panel and teleport keys
/// leave it. Ctrl and Shift never count, they are crouch and sprint. `own` is the pressed key's
/// modifier.
inline bool InChord(unsigned mods, unsigned own) {
    return (mods & (AltMods | GuiMods) & ~own) != 0;
}

/// The keys whose press a hotkey took. Their repeats and release are taken too, and no others: a
/// release whose press went to the game follows it, even if that key has become a hotkey since.
struct TakenKeys {
    std::set<unsigned> keys;

    void Take(unsigned key) {
        keys.insert(key);
    }
    bool Holds(unsigned key) const {
        return keys.contains(key);
    }
    /// True if the release is the hotkey's. Also forgets a key on its next press.
    bool Release(unsigned key) {
        return keys.erase(key) != 0;
    }
};

/// The panel's name for a hotkey.
inline std::string LabelOf(std::string_view name) {
    if (name == Teleport) {
        return "Teleport (This PC)";
    }
    for (const auto& shortcut : Shortcuts) {
        if (name == shortcut.name) {
            return shortcut.label;
        }
    }
    // No row in the panel: "hotkey_toggle_friends" reads "Toggle friends".
    std::string words(name.substr(name.starts_with("hotkey_") ? 7 : 0));
    for (char& c : words) {
        c = c == '_' ? ' ' : c;
    }
    if (!words.empty()) {
        words[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(words[0])));
    }
    return words;
}

/// What the panel says when a hotkey's key goes to something else.
inline std::string LostKeyNotice(std::string_view name, std::string_view key) {
    if (name == Teleport) {
        return LabelOf(name) + " had " + std::string(key) + " and has no key now.";
    }
    for (const auto& shortcut : Shortcuts) {
        if (name == shortcut.name) {
            return std::string(key) + " was moved from " + shortcut.label + ".";
        }
    }
    return LabelOf(name) + " had " + std::string(key) + ".";
}

/// Rewrites every line of this hotkey in a config file's lines, or appends one.
inline void SetLine(std::vector<std::string>& file, std::string_view name, std::string_view value) {
    const std::string line = std::string(name) + " = " + std::string(value);
    bool found = false;
    for (auto& raw : file) {
        std::string text;
        for (const char c : raw.substr(0, raw.find('#'))) {
            if (!std::isspace(static_cast<unsigned char>(c))) {
                text += c;
            }
        }
        const size_t eq = text.find('=');
        if (eq != std::string::npos && Canonical(text.substr(0, eq)) == name) {
            raw = line;
            found = true;
        }
    }
    if (!found) {
        file.push_back(line);
    }
}

/// The lines with the panel's and teleport's fallbacks applied.
template <typename IsKey>
Lines Effective(Lines lines, IsKey&& is_key) {
    lines[std::string(Panel)] = PanelToken(lines, is_key);
    lines[std::string(Teleport)] = TeleportToken(lines, is_key);
    return lines;
}

/// For a file that takes no hotkey lines (default.ini): says which hotkeys also have this key.
template <typename IsKey>
std::string SharedKeyNotice(const Lines& lines, std::string_view token, std::string_view shown,
                            IsKey&& is_key) {
    std::string notice;
    for (const auto& name : Holders(Effective(lines, is_key), token)) {
        notice += (notice.empty() ? "" : " ") + LabelOf(name) + " also has " + std::string(shown) +
                  "; change that in global.ini.";
    }
    return notice;
}

/// Unmaps, in a config file's lines, every hotkey but `keep` that has this key, and says which.
/// `shown` is the key's name on screen.
template <typename IsKey>
std::string TakeKey(std::vector<std::string>& file, const Lines& lines, std::string_view token,
                    std::string_view shown, std::string_view keep, IsKey&& is_key) {
    std::string notice;
    for (const auto& name : Holders(Effective(lines, is_key), token)) {
        if (name != keep) {
            SetLine(file, name, "unmapped");
            notice += (notice.empty() ? "" : " ") + LostKeyNotice(name, shown);
        }
    }
    return notice;
}

// The lines in force, replaced at every parse of the input configs (event thread) and read by the
// panel (render thread).
inline std::mutex lines_mutex;
inline Lines lines_in_force;

inline void Set(Lines lines) {
    std::lock_guard lock{lines_mutex};
    lines_in_force = std::move(lines);
}

inline Lines Get() {
    std::lock_guard lock{lines_mutex};
    return lines_in_force;
}

} // namespace Core::D1Hotkeys
