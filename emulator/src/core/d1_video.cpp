// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// D1: a usable settings panel while the native settings content is being extended. The renderer
// allocates its pools before gameplay, so resolution is deliberately a next-start setting.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_video.h>
#include <fmt/format.h>
#include <imgui.h>

#include "common/d1_play_stats.h"
#include "common/d1_serials.h"
#include "common/d1_switch.h"
#include "common/elf_info.h"
#include "common/logging/log.h"
#include "common/memory_patcher.h"
#include "common/path_util.h"
#include "common/scm_rev.h"
#include "core/cpu_patches.h"
#include "core/d1_controls.h"
#include "core/d1_frame_rate.h"
#include "core/d1_hotkeys.h"
#include "core/d1_native_mouse.h"
#include "core/d1_notice.h"
#include "core/d1_playtrace.h"
#include "core/d1_teleport.h"
#include "core/d1_tester.h"
#include "core/d1_video.h"
#include "core/d1_video_config.h"
#include "core/emulator_settings.h"
#include "core/libraries/audio/audioout.h"
#include "imgui/notifications_layer.h"
#include "video_core/renderdoc.h"
#include "video_core/renderer_vulkan/vk_presenter.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"

#ifdef _WIN32
#include <windows.h>
#else
#include "core/d1_memory.h"
#endif

extern std::unique_ptr<Vulkan::Presenter> presenter; // the emulator's (devtools/layer.cpp)

namespace Core::D1Video {
namespace {
std::atomic<bool> enabled{false}, open{false};
std::mutex settings_mutex;
int selected_rate = 30;
int selected_resolution = 0;
std::string error;
// D1: the panel's other settings, saved under D1Video next to fps and resolution.
float fov_degrees = 0.0f; // 0: the game's own field of view
float look_sensitivity = 1.0f, ads_sensitivity = 1.0f;
bool invert_y = false;
bool mouse_direct = false;
bool mouse_saved = false; // the config had mouse settings: applied on the first frame
bool mouse_applied = false;
int stats_mode = 0; // 0 off, 1 FPS, 2 full
constexpr std::array<const char*, 3> StatsNames = {"Off", "FPS only", "Full"};
bool metalfx_on = true; // the panel's MetalFX choices, applied to the presenter on the first frame
u32 metalfx_output = 100;
bool metalfx_applied = false;
// VSync: -1 until it is chosen, which leaves D1_PRESENT_MODE or the emulator's own setting.
#ifdef __APPLE__
constexpr int DefaultVSync = 1;
#else
constexpr int DefaultVSync = -1;
#endif
int vsync = DefaultVSync;
constexpr int DefaultFarShadows = Common::D1AppleSilicon ? 1 : 0;
int far_shadows = DefaultFarShadows;
constexpr std::array<const char*, 4> FarShadowNames = {"Every object", "Normal", "Light",
                                                       "Lightest"};
constexpr std::array<float, 4> FarShadowTexels = {0.0f, 12.0f, 32.0f, 64.0f};
bool compression = false, running_compression = false;
bool fov_touched = false; // only write 0x18DCA70 override when custom FOV is enabled or unticked
// 0x526FE0 each time the camera director takes the view's field of view (0x8F030A, 0x8F3EF7).
// Build 56578 camera-director / FOV provenance (cross-referenced from 56578 eboot disassembly):
//   0x18DCA70 FovOverride: global degree float read by FUN_00526FE0 (-1 = use camera tag value)
//   0x8F0300  FovCheck: director test before applying FUN_00526FE0 result
//   0x26B0A28 CameraSettingsHandle, 0x26B0800 default object, 0x1A238A0 handle registry
//   (FUN_00526F80)
constexpr u64 FovOverride = 0x18DCA70;
constexpr float FovMin = 50.0f, FovMax = 120.0f;
// The game's own field-of-view override: degrees, -1 (shipped) = the camera tag's value. Read by
constexpr std::array<int, 6> Rates = {30, 60, 100, 144, 240, 0};
constexpr std::array<const char*, 6> RateNames = {"30", "60", "100", "144", "240", "Uncapped"};
struct Resolution {
    const char* label;
    u32 width, height, pool_mb, arena_mb;
};
// The first entry is the default. The sizes under 1080p are for GPUs that cannot hold 30 fps at it.
constexpr std::array<Resolution, 5> Resolutions = {{
    {"1920 x 1080", 1920, 1080, 450, 2900},
    {"2560 x 1440", 2560, 1440, 512, 2900},
    {"3840 x 2160 (4K)", 3840, 2160, 1152, 3600},
    {"1600 x 900", 1600, 900, 450, 2900},
    {"1280 x 720", 1280, 720, 450, 2900},
}};
// The slider's own size, for one that is not in the list: selected_resolution is then CustomSize.
// 16:9 in steps of 72 lines, so that the game's half and quarter targets stay whole.
constexpr int CustomSize = static_cast<int>(Resolutions.size());
constexpr int StepLines = 72, FirstStep = 8, LastStep = 20; // 1024 x 576 to 2560 x 1440
Resolution custom_size = Resolutions[0];
Resolution running_size = Resolutions[0];

constexpr Resolution SizeOfStep(int step) {
    const u32 height = static_cast<u32>(step * StepLines);
    const auto& memory = Resolutions[height > 1080 ? 1 : 0]; // (never less than its size needs)
    return {"Custom", height / 9 * 16, height, memory.pool_mb, memory.arena_mb};
}
static_assert(SizeOfStep(10).width == 1280 && SizeOfStep(15).width == 1920 &&
              SizeOfStep(20).width == 2560);

const Resolution& SelectedSize() {
    return selected_resolution == CustomSize ? custom_size : Resolutions[selected_resolution];
}

/// Selects a size, by its place in the list if it has one. False if it is not one of ours.
bool SelectSize(u32 width, u32 height) {
    for (size_t i = 0; i < Resolutions.size(); ++i) {
        if (Resolutions[i].width == width && Resolutions[i].height == height) {
            selected_resolution = static_cast<int>(i);
            return true;
        }
    }
    const int step = static_cast<int>(height / StepLines);
    if (step < FirstStep || step > LastStep || SizeOfStep(step).width != width ||
        SizeOfStep(step).height != height) {
        return false;
    }
    custom_size = SizeOfStep(step);
    selected_resolution = CustomSize;
    return true;
}

bool RestartNeeded() {
    return SelectedSize().width != running_size.width ||
           SelectedSize().height != running_size.height;
}

auto ConfigPath() {
    return Common::FS::GetUserPath(Common::FS::PathType::UserDir) / "config.json";
}

std::string ReadConfig() {
    std::ifstream in(ConfigPath(), std::ios::binary);
    if (!in) {
        throw std::runtime_error("Could not read config.json; settings were not saved.");
    }
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool Save() {
    try {
        const auto& res = SelectedSize();
        const std::string original = ReadConfig();
        const std::string changed =
            WithVideoConfig(original, {{"fps", selected_rate},
                                       {"width", res.width},
                                       {"height", res.height},
                                       {"fov", fov_degrees},
                                       {"look_sensitivity", look_sensitivity},
                                       {"ads_sensitivity", ads_sensitivity},
                                       {"invert_y", invert_y},
                                       {"mouse_direct", mouse_direct},
                                       {"far_shadows", far_shadows},
                                       {"stats", stats_mode},
                                       {"vsync", vsync},
                                       {"metalfx", metalfx_on},
                                       {"metalfx_output", metalfx_output},
                                       {"image_compression", compression}});
        auto tmp = ConfigPath();
        tmp += ".d1-video.tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out.write(changed.data(), changed.size());
            out.close();
            if (!out) {
                throw std::runtime_error("Could not save video settings.");
            }
        }
        // Avoid replacing a config another settings writer changed while we were writing.
        if (ReadConfig() != original) {
            std::filesystem::remove(tmp);
            throw std::runtime_error("Config changed; please retry saving.");
        }
#ifdef _WIN32
        if (!MoveFileExW(tmp.c_str(), ConfigPath().c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            throw std::runtime_error("Could not replace config.json.");
        }
#else
        std::filesystem::rename(tmp, ConfigPath());
#endif
        error.clear();
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        LOG_ERROR(Config, "D1 Video: {}", error);
        return false;
    }
}

template <typename T>
void Write(u64 va, T value) {
    std::memcpy(reinterpret_cast<void*>(MemoryPatcher::g_eboot_address + va), &value, sizeof(T));
}

// The exact 56578 instructions also serve as a build guard (Core::D1Build56578Signature).
bool Matches56578() {
    return Core::IsDestiny1Serial(MemoryPatcher::g_game_serial) && Core::D1Build56578Signature();
}

// ---- The Director above 1080p ----
// 0x9DEC60 places a Director node (the Tower, events, Destiny 2) at its definition's x and y, which
// are plain 1080p pixels. The rest of the map scales with the screen height, so these must too.
// Each site stores the value it just read in the frame: `vmovss [rbp-0x88], xmm0`.
constexpr u64 NodeX = 0x9DEDA3, NodeY = 0x9DEE01;
constexpr std::array<u8, 8> NodeSpan = {0xC5, 0xFA, 0x11, 0x85, 0x78, 0xFF, 0xFF, 0xFF};
float node_scale = 1.0f;

void PS4_SYSV_ABI ScaleNode(D1DetourRegisters* regs, u64) {
    auto* value = reinterpret_cast<float*>(regs->rbp - 0x88);
    *value = std::round(*value * node_scale);
}

void ApplyResolution(const Resolution& res) {
    Write<u16>(0x7ED1DC, res.width); // clamp immediates
    Write<u16>(0x7ED1E0, res.width);
    Write<u16>(0x7ED202, res.height);
    Write<u16>(0x7ED206, res.height);
    Write<u16>(0x18DCC58, res.width);
    Write<u16>(0x18DCC5C, res.height);
    Write<u32>(0x7E40D6, res.width); // display-buffer allocation
    Write<u32>(0x7E40E1, res.height);
    // The native surface table uses full, half, quarter, and narrow full-height targets.
    // Shadow slots 9 and 15..18 keep their own sizes.
    // The table only sizes the memory of each slot (0x81AB80); a surface larger than its slot is
    // not allocated (0x81B920 returns 0), and the game crashes when it releases it. Some surfaces
    // do not shrink with the render size, so under 1080p the slots keep their 1080p memory.
    for (u32 slot = 0; slot < 20 && res.height >= 1080; ++slot) {
        if (slot == 9 || (slot >= 15 && slot <= 18)) {
            continue;
        }
        const bool narrow = slot == 3 || slot == 4;
        const bool quarter = slot == 5 || slot == 6 || slot == 14;
        const u32 width = res.width / (narrow || quarter ? 4 : slot == 7 ? 2 : 1);
        const u32 height = res.height / (quarter ? 4 : slot == 7 ? 2 : 1);
        Write<u32>(0x18DEA40 + slot * 0x1C + 0x14, width);
        Write<u32>(0x18DEA40 + slot * 0x1C + 0x18, height);
    }
    Write<u32>(0x81A8FA, (res.pool_mb << 20) + 0x10000);
    Write<u32>(0x81A921, res.pool_mb << 20);
    Write<u32>(0xB45A3, res.arena_mb << 20);
    // 0x982310 picks the interface's 1080p layout only for exactly 1920 x 1080, else the 720p one.
    // Its four jumps become NOPs, and the Director's nodes (below) are scaled from 1080p.
    for (const u64 jump : {0x982359, 0x98235B, 0x98236A, 0x98236C}) {
        Write<u16>(jump, 0x9090);
    }
    node_scale = static_cast<float>(res.height) / 1080.0f;
    if (node_scale != 1.0f && !(InstallD1Detour(NodeX, NodeSpan, ScaleNode, true) &&
                                InstallD1Detour(NodeY, NodeSpan, ScaleNode, true))) {
        LOG_ERROR(Lib_VideoOut, "D1 Video: the Director's nodes keep their 1080p positions");
    }
    LOG_INFO(Lib_VideoOut, "D1 Video: render {}x{}, pool {} MB, arena {} MB", res.width, res.height,
             res.pool_mb, res.arena_mb);
}

bool EnvSet(const char* name) {
    const char* v = std::getenv(name);
    return v && *v;
}

// ---- Custom field of view ----
// The camera director's update applies 0x526FE0's field of view to the view only when the view's
// flag byte +1 bit 7 is clear (0x8F0304 test, 0x8F0308 `jne 0x8F0335`). A view with the bit set
// keeps the one its camera wrote. The first-person camera sets it (0x8E77A4), with its scope zoom
// (0x8FA9DC: x 0x2FAED0's zoom), and so does the cutscene camera (0x8E0E57), whose field of view
// comes from the cutscene's data (0x8E0B45). So a detour at 0x8F0300, just before that test:
//   - first person: reads the camera's value over the game's default (its zoom, or sprint
//     widening) and writes custom x that ratio where the skipped branch would (+0x794, the view's
//     +0x30 and +0x121);
//   - cutscene: writes nothing;
//   - no bit: leaves the override for the game's own branch to apply.
constexpr u64 FovCheck = 0x8F0300;
constexpr std::array<u8, 8> FovCheckSpan = {0x49, 0x8B, 0x45, 0x08, 0xF6, 0x40, 0x01, 0x80};
// The camera settings object, resolved as 0x526F80 does: handle u32 at 0x26B0A28 (-1: the static
// default object at 0x26B0800), else through the handle registry [[0x1A238A0]]. Its +0x18 is the
// game's own FOV in radians (0x526FE0 returns it when there is no override).
constexpr u64 CameraSettingsHandle = 0x26B0A28, CameraSettingsDefault = 0x26B0800,
              HandleRegistry = 0x1A238A0;

bool IsReadablePtr(u64 address, size_t size) {
    if (address < 0x10000 || address + size < address) {
        return false;
    }
#ifdef _WIN32
    u64 cursor = address;
    const u64 end = address + size;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION info{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(cursor), &info, sizeof(info)) == 0 ||
            info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0 ||
            (info.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                             PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) == 0) {
            return false;
        }
        cursor = reinterpret_cast<u64>(info.BaseAddress) + info.RegionSize;
    }
    return true;
#else
    // The same question VirtualQuery answers: one byte of each page. Any failure (unmapped, or a
    // seccomp profile refusing the call) counts as unreadable: a false negative only skips the FOV
    // write, a false positive can crash.
    if (size == 0 || address + size < address) {
        return false;
    }
    for (u64 at = address; at < address + size; at = (at & ~u64{0xFFF}) + 0x1000) {
        u8 byte;
        if (!Core::D1Memory::Copy(at, &byte, 1)) {
            return false;
        }
    }
    return true;
#endif
}

template <typename T>
bool SafeRead(u64 address, T& out) {
    if (!IsReadablePtr(address, sizeof(T))) {
        return false;
    }
    std::memcpy(&out, reinterpret_cast<const void*>(address), sizeof(T));
    return true;
}

const u8* CameraSettings() {
    const u64 base = MemoryPatcher::g_eboot_address;
    if (base == 0) {
        return nullptr;
    }
    s32 h = -1;
    if (!SafeRead(base + CameraSettingsHandle, h)) {
        return nullptr;
    }
    if (h == -1) {
        return IsReadablePtr(base + CameraSettingsDefault, 0x20)
                   ? reinterpret_cast<const u8*>(base + CameraSettingsDefault)
                   : nullptr;
    }
    const s32 hi = h >> 13;
    const u32 bucket = ((static_cast<u32>(hi) >> 18) | 0x3FF) & static_cast<u32>(hi);
    const u64 idx = static_cast<u64>(bucket) << 6;
    u64 reg_ptr = 0;
    u64 reg = 0;
    u64 pool = 0;
    s32 mask32 = 0;
    u32 stride = 0;
    if (!SafeRead(base + HandleRegistry, reg_ptr) || !SafeRead(reg_ptr, reg) ||
        !SafeRead(reg + 0x10 + idx, pool) || !SafeRead(reg + 0x34 + idx, mask32) ||
        !SafeRead(reg + 0x30 + idx, stride)) {
        return nullptr;
    }
    const u32 at = static_cast<u32>(h & 0x1FFF) * stride;
    u64 raw_gen = 0;
    if (!SafeRead(pool + 8 + at, raw_gen)) {
        return nullptr;
    }
    const u64 gen = static_cast<u64>(static_cast<s64>(mask32)) & raw_gen;
    const u64 addr = pool + at - gen;
    return IsReadablePtr(addr, 0x20) ? reinterpret_cast<const u8*>(addr) : nullptr;
}

// A flagged view whose FOV equals the director's own last write (landing, emotes) is not a
// camera's value: the previous ratio is kept, so dividing it by the default cannot compound.
constexpr float DegToRad = 0.017453292f; // 0x1638474, what the getter multiplies the override by
float last_written = -1.0f, last_ratio = 1.0f;
// D1: the game's default FOV as last read. A frame whose camera settings fail the readability
// check used to skip the update, so the override kept the unzoomed value and the scope did not
// zoom; that frame now uses this value instead (the default changes only with the settings).
float last_default = 0.0f;
bool settings_miss_logged = false;
int jumps_logged = 0;
int unflagged = 0;
bool in_cutscene = false;
bool fov_detour = false;

// 0x8E0822: only the cutscene camera (c_cinematic_camera, vtable 0x1949DF0, type 9) sets this bit.
constexpr u8 CutsceneViewFlag = 0x08;

/// What 0x526FE0 returns for an override: radians, or 77 degrees outside 1 to 150.
float OverrideRadians(float degrees) {
    const float radians = degrees * DegToRad;
    return radians >= 0.017453292f && radians <= 2.6179938f ? radians : 1.3439035f;
}

void PS4_SYSV_ABI ScaleFirstPersonFov(D1DetourRegisters* regs, u64) {
    const float custom = fov_degrees;
    if (custom <= 0.0f) {
        return;
    }
    float ratio = last_ratio;
    bool flagged = false, own = false;
    float v = 0.0f, def = 0.0f;
    const u64 view = *reinterpret_cast<const u64*>(regs->r13 + 8);
    const bool cutscene = view != 0 && (*reinterpret_cast<const u8*>(view) & CutsceneViewFlag) != 0;
    if (cutscene != in_cutscene) {
        in_cutscene = cutscene;
        LOG_INFO(Lib_VideoOut, "D1 video: cutscene camera {}", cutscene ? "on" : "off");
    }
    if (cutscene) {
        // The cutscene's own field of view, and the game's for whatever else asks 0x526FE0.
        unflagged = 10;
        last_ratio = 1.0f;
        last_written = -1.0f;
        *reinterpret_cast<float*>(MemoryPatcher::g_eboot_address + FovOverride) = -1.0f;
        return;
    }
    if (view != 0 && (reinterpret_cast<const u8*>(view)[1] & 0x80) != 0) {
        flagged = true;
        const u8* settings = CameraSettings();
        if (settings != nullptr) {
            def = *reinterpret_cast<const float*>(settings + 0x18);
            if (std::isfinite(def) && def > 0.0f) {
                last_default = def;
            }
        } else {
            if (!settings_miss_logged) {
                settings_miss_logged = true;
                LOG_INFO(Lib_VideoOut,
                         "D1 video: camera settings unreadable; FOV zoom uses the "
                         "last default ({} rad)",
                         last_default);
            }
            if (last_default <= 0.0f) {
                return;
            }
            def = last_default;
        }
        v = *reinterpret_cast<const float*>(view + 0x30);
        own = std::abs(v - last_written) <= std::max(1e-5f, last_written * 1e-4f);
        if (!own && std::isfinite(v) && v > 0.0f && std::isfinite(def) && def > 0.0f) {
            ratio = std::clamp(v / def, 0.05f, 2.0f);
        }
        unflagged = 0;
    } else if (++unflagged < 10) {
        // a lone frame without the flag keeps the custom FOV (no flicker); ten in a row mean no
        // first-person camera
    } else {
        // No first-person camera (character creation, loading scenes, the sparrow's third-person
        // camera): the game's own FOV (-1 = no override). A custom FOV there zoomed
        // character creation out past its backdrop.
        last_ratio = 1.0f;
        last_written = -1.0f;
        *reinterpret_cast<float*>(MemoryPatcher::g_eboot_address + FovOverride) = -1.0f;
        return;
    }
    if (std::abs(ratio - last_ratio) > 0.05f && jumps_logged < 200) {
        ++jumps_logged;
        LOG_DEBUG(
            Lib_VideoOut,
            "D1 video: FOV ratio {} -> {} (flag {}, camera {} rad, own write {}, default {} rad)",
            last_ratio, ratio, flagged, v, own, def);
    }
    last_ratio = ratio;
    last_written = OverrideRadians(custom * ratio);
    *reinterpret_cast<float*>(MemoryPatcher::g_eboot_address + FovOverride) = custom * ratio;
    if (flagged) {
        *reinterpret_cast<float*>(regs->r13 + 0x794) = last_written;
        *reinterpret_cast<float*>(view + 0x30) = last_written;
        *reinterpret_cast<u8*>(view + 0x121) = 0;
    }
}

void ApplyFov() {
    if (!fov_detour) {
        return;
    }
    if (!fov_touched && fov_degrees <= 0.0f) {
        return;
    }
    auto* slot = reinterpret_cast<float*>(MemoryPatcher::g_eboot_address + FovOverride);
    if (fov_degrees <= 0.0f) {
        if (*slot != -1.0f) {
            *slot = -1.0f; // restore once when unticked; do not overwrite when panel is unused
        }
        fov_touched = false;
    }
}

// ---- The stats overlay, measured where ImGui builds each presented frame ----
constexpr size_t History = 240;
std::array<float, History> frame_ms{};
size_t frame_next = 0, frame_count = 0;
std::chrono::steady_clock::time_point last_frame{}, window_start{};
u32 window_frames = 0, window_ticks_start = 0;
float shown_fps = 0, shown_avg_ms = 0, shown_low1 = 0, shown_min_ms = 0, shown_max_ms = 0,
      shown_ticks = 0;
bool have_ticks = false;

bool TickCount(u32& out) {
    // The engine clock *0x26BC880: +0x0C the simulation's tick count.
    const u64 clock = *reinterpret_cast<const u64*>(MemoryPatcher::g_eboot_address + 0x26BC880);
    if (clock == 0) {
        return false;
    }
    out = *reinterpret_cast<const u32*>(clock + 0x0C);
    return true;
}

void SampleFrame() {
    const auto now = std::chrono::steady_clock::now();
    if (last_frame.time_since_epoch().count() != 0) {
        frame_ms[frame_next] = std::chrono::duration<float, std::milli>(now - last_frame).count();
        frame_next = (frame_next + 1) % History;
        frame_count = std::min(frame_count + 1, History);
    }
    last_frame = now;
    ++window_frames;
    if (window_start.time_since_epoch().count() == 0) {
        window_start = now;
        have_ticks = TickCount(window_ticks_start);
        return;
    }
    const float secs = std::chrono::duration<float>(now - window_start).count();
    if (secs < 0.5f) {
        return;
    }
    shown_fps = window_frames / secs;
    u32 ticks = 0;
    if (have_ticks && TickCount(ticks)) {
        shown_ticks = static_cast<float>(ticks - window_ticks_start) / secs;
    }
    have_ticks = TickCount(window_ticks_start);
    window_frames = 0;
    window_start = now;
    if (frame_count == 0) {
        return;
    }
    std::array<float, History> sorted{};
    std::copy_n(frame_ms.begin(), frame_count, sorted.begin());
    std::sort(sorted.begin(), sorted.begin() + frame_count);
    float sum = 0;
    for (size_t i = 0; i < frame_count; ++i) {
        sum += sorted[i];
    }
    shown_avg_ms = sum / frame_count;
    shown_min_ms = sorted[0];
    shown_max_ms = sorted[frame_count - 1];
    // 1% low: the frame rate over the slowest 1% of recent frames (at least one frame).
    const size_t worst = std::max<size_t>(1, frame_count / 100);
    float worst_sum = 0;
    for (size_t i = frame_count - worst; i < frame_count; ++i) {
        worst_sum += sorted[i];
    }
    shown_low1 = worst_sum > 0 ? 1000.0f * worst / worst_sum : 0;
}

ImVec4 FpsColour(float fps) {
    return fps >= 58   ? ImVec4(0.45f, 0.95f, 0.45f, 1.0f)
           : fps >= 40 ? ImVec4(1.0f, 0.85f, 0.3f, 1.0f)
                       : ImVec4(1.0f, 0.4f, 0.35f, 1.0f);
}

void DrawStats() {
    if (stats_mode == 0) {
        return;
    }
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.55f);
    constexpr ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoDocking;
    if (ImGui::Begin("D1 Stats", nullptr, flags)) {
        ImGui::TextColored(FpsColour(shown_fps), "%.0f FPS", shown_fps);
        ImGui::SameLine();
        ImGui::TextDisabled("%.1f ms", shown_avg_ms);
        if (stats_mode == 2) {
            ImGui::TextColored(FpsColour(shown_low1), "1%% low %.0f FPS", shown_low1);
            ImGui::Text("Frame %.1f - %.1f ms", shown_min_ms, shown_max_ms);
            if (shown_ticks > 0) {
                ImGui::Text("Game ticks %.0f/s", shown_ticks);
            }
            ImGui::Text("Render %ux%u", running_size.width, running_size.height);
            std::array<float, History> ordered{};
            for (size_t i = 0; i < frame_count; ++i) {
                ordered[i] = frame_ms[(frame_next + History - frame_count + i) % History];
            }
            ImGui::PlotLines("##frametimes", ordered.data(), static_cast<int>(frame_count), 0,
                             "frame time (0-50 ms)", 0.0f, 50.0f, ImVec2(240, 50));
        }
    }
    ImGui::End();
}

// ---- The panel ----
// A dark panel with Destiny-gold accents, roomier spacing.
struct PanelStyle {
    static constexpr ImVec4 Gold{0.93f, 0.74f, 0.33f, 1.0f};
    static constexpr int Vars = 9;
    static constexpr int Colours = 22;
    PanelStyle() {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 14));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 6));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10, 8));
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 14.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 6.0f);
        const auto c = [](ImGuiCol col, ImVec4 v) { ImGui::PushStyleColor(col, v); };
        c(ImGuiCol_WindowBg, ImVec4(0.06f, 0.07f, 0.10f, 0.96f));
        c(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        c(ImGuiCol_PopupBg, ImVec4(0.09f, 0.10f, 0.14f, 0.98f));
        c(ImGuiCol_Border, ImVec4(0.93f, 0.74f, 0.33f, 0.25f));
        c(ImGuiCol_TitleBg, ImVec4(0.09f, 0.10f, 0.14f, 1.0f));
        c(ImGuiCol_TitleBgActive, ImVec4(0.11f, 0.12f, 0.17f, 1.0f));
        c(ImGuiCol_FrameBg, ImVec4(0.13f, 0.15f, 0.20f, 1.0f));
        c(ImGuiCol_FrameBgHovered, ImVec4(0.18f, 0.20f, 0.27f, 1.0f));
        c(ImGuiCol_FrameBgActive, ImVec4(0.22f, 0.24f, 0.32f, 1.0f));
        c(ImGuiCol_Button, ImVec4(0.16f, 0.18f, 0.24f, 1.0f));
        c(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.27f, 0.35f, 1.0f));
        c(ImGuiCol_ButtonActive, ImVec4(0.93f, 0.74f, 0.33f, 0.55f));
        c(ImGuiCol_Header, ImVec4(0.93f, 0.74f, 0.33f, 0.22f));
        c(ImGuiCol_HeaderHovered, ImVec4(0.93f, 0.74f, 0.33f, 0.35f));
        c(ImGuiCol_HeaderActive, ImVec4(0.93f, 0.74f, 0.33f, 0.50f));
        c(ImGuiCol_Tab, ImVec4(0.12f, 0.13f, 0.18f, 1.0f));
        c(ImGuiCol_TabHovered, ImVec4(0.93f, 0.74f, 0.33f, 0.45f));
        c(ImGuiCol_TabSelected, ImVec4(0.93f, 0.74f, 0.33f, 0.30f));
        c(ImGuiCol_CheckMark, Gold);
        c(ImGuiCol_SliderGrab, Gold);
        c(ImGuiCol_SliderGrabActive, ImVec4(1.0f, 0.85f, 0.50f, 1.0f));
        c(ImGuiCol_Separator, ImVec4(0.93f, 0.74f, 0.33f, 0.20f));
    }
    ~PanelStyle() {
        ImGui::PopStyleColor(Colours);
        ImGui::PopStyleVar(Vars);
    }
};

/// A section heading in the accent colour.
void Heading(const char* text) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, PanelStyle::Gold);
    ImGui::SeparatorText(text);
    ImGui::PopStyleColor();
}

/// A label on the left, the next widget filling the right column.
void Label(const char* text) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    ImGui::SameLine(190.0f);
    ImGui::SetNextItemWidth(-1.0f);
}

/// Grey help text under a setting, indented to the widget column.
void Help(const char* text) {
    ImGui::Indent(190.0f);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", text);
    ImGui::PopTextWrapPos();
    ImGui::Unindent(190.0f);
}

void ApplyMetalFx() {
    presenter->GetMetalFxEnabledRef().store(metalfx_on, std::memory_order_relaxed);
    presenter->GetMetalFxOutputRef().store(metalfx_output, std::memory_order_relaxed);
}

void DrawMetalFx() {
    Label("Apple MetalFX");
    if (ImGui::Checkbox("##metalfx", &metalfx_on)) {
        ApplyMetalFx();
        Save();
    }
    const auto& now = presenter->GetScaling();
    const u32 in_w = now.game_width, in_h = now.game_height, out_w = now.output_width,
              out_h = now.output_height, win_w = now.window_width, win_h = now.window_height;
    Label("Right now");
    if (out_w != 0 && in_w != 0) {
        const float factor = static_cast<float>(out_w) / static_cast<float>(in_w);
        ImGui::TextColored(PanelStyle::Gold, "%u x %u  >  %u x %u   (x%.2f)", in_w, in_h, out_w,
                           out_h, factor);
    } else if (!metalfx_on) {
        ImGui::TextDisabled("Off: %u x %u shown in %u x %u", in_w, in_h, win_w, win_h);
    } else {
        ImGui::TextDisabled("Not needed: the game draws %u x %u, the window is %u x %u", in_w, in_h,
                            win_w, win_h);
    }

    ImGui::BeginDisabled(!metalfx_on);
    Label("Upscale to");
    int percent = static_cast<int>(metalfx_output);
    const auto text =
        fmt::format("%d %% - {} x {}", win_w * metalfx_output / 100, win_h * metalfx_output / 100);
    if (ImGui::SliderInt("##metalfx_output", &percent, 50, 100, text.c_str(),
                         ImGuiSliderFlags_AlwaysClamp)) {
        metalfx_output = static_cast<u32>((percent + 2) / 5 * 5);
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        ApplyMetalFx();
        Save();
    }
    Help("Applies now. The size of the image MetalFX makes, in percent of the window. What the "
         "game itself draws is Render size, above.");
    ImGui::EndDisabled();
}

/// The size the game draws at, on a slider: what the graphics chip's load depends on most.
void DrawRenderSize() {
    static int step = 0; // while it is being moved
    const auto& now = SelectedSize();
    int value = step != 0 ? step : static_cast<int>(now.height) / StepLines;
    const Resolution size = step != 0 ? SizeOfStep(step) : now;
    const auto text = fmt::format("{} x {}", size.width, size.height);
    Label("Render size");
    if (ImGui::SliderInt("##render_size", &value, FirstStep, LastStep, text.c_str(),
                         ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput)) {
        step = value;
    }
    if (ImGui::IsItemDeactivatedAfterEdit() && step != 0) {
        const int was = selected_resolution;
        const Resolution was_custom = custom_size;
        SelectSize(SizeOfStep(step).width, SizeOfStep(step).height);
        if (!Save()) {
            selected_resolution = was;
            custom_size = was_custom;
        }
    }
    if (!ImGui::IsItemActive()) {
        step = 0;
    }
    Help("The size the game draws at. Smaller is faster and softer; MetalFX or FSR fill the "
         "window from it.");
}

void DrawFarShadows() {
    Label("Far shadows");
    ImGui::BeginDisabled(EnvSet("D1_SHADOW_MIN_TEXELS"));
    if (ImGui::Combo("##far_shadows", &far_shadows, FarShadowNames.data(),
                     static_cast<int>(FarShadowNames.size()))) {
        Common::d1_shadow_min_texels = FarShadowTexels[far_shadows];
        Save();
    }
    ImGui::EndDisabled();
    Help("Applies now. Lighter: only large objects cast a shadow far away, so there is less to "
         "draw. Shadows near you do not change.");
}

void DrawCompression() {
    Heading("Performance");
    DrawFarShadows();
    Label("Image compression");
    ImGui::BeginDisabled(EnvSet("D1_COMPRESS"));
    if (ImGui::Checkbox("##compression", &compression)) {
        Save();
    }
    ImGui::EndDisabled();
    Label("Right now");
    const auto& state = VideoCore::d1_compression;
    if (running_compression) {
        ImGui::Text("%u large images compressed, %u cannot be", state.compressed.load(),
                    state.ordinary.load());
    } else {
        ImGui::TextDisabled("Off");
    }
    Help(compression == running_compression
             ? "Experimental: it can crash the game. Same picture, less data for the graphics "
               "chip to move. Changes apply the next time the game starts."
             : "Saved. Restart the game to apply.");
}

void DrawVideoTab() {
    Heading("Display");
    int index = 0;
    for (size_t i = 0; i < Rates.size(); ++i) {
        if (Rates[i] == selected_rate) {
            index = static_cast<int>(i);
        }
    }
    Label("Frame rate limit");
    if (ImGui::Combo("##rate", &index, RateNames.data(), RateNames.size())) {
        const int was = selected_rate;
        selected_rate = Rates[index];
        if (Save()) {
            D1FrameRate::SetRate(selected_rate);
        } else {
            selected_rate = was;
        }
    }
    Help("Applies now. The game runs as fast as this PC can hold, up to the limit.");
    Label("VSync");
    bool vsync_on = vsync >= 0 ? vsync != 0 : EmulatorSettings.GetPresentMode() != "Immediate";
    if (ImGui::Checkbox("##vsync", &vsync_on) && presenter) {
        vsync = vsync_on ? 1 : 0;
        presenter->SetVSync(vsync);
        Save();
    }
    Help("Applies now. On: no tearing, and never more images than the screen can show. Off: a "
         "little less delay.");
    Label("Resolution");
    if (ImGui::BeginCombo("##resolution", SelectedSize().label)) {
        for (size_t i = 0; i < Resolutions.size(); ++i) {
            if (ImGui::Selectable(Resolutions[i].label, selected_resolution == i)) {
                const int was = selected_resolution;
                selected_resolution = static_cast<int>(i);
                if (!Save()) {
                    selected_resolution = was;
                }
            }
            if (selected_resolution == i) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    DrawRenderSize();
    if (!RestartNeeded()) {
        Help("Changes apply the next time the game starts.");
    } else {
        ImGui::Indent(190.0f);
        ImGui::TextColored(PanelStyle::Gold, "Saved. Restart the game to apply.");
        ImGui::Unindent(190.0f);
    }

    Heading("View");
    if (!fov_detour) {
        Label("Field of view");
        ImGui::TextDisabled("Not available");
        Help("This executable's camera code differs from build 56578's.");
    } else {
        bool fov_custom = fov_degrees > 0.0f;
        Label("Custom field of view");
        if (ImGui::Checkbox("##fov_custom", &fov_custom)) {
            fov_degrees = fov_custom ? 90.0f : 0.0f;
            fov_touched = true;
            Save();
        }
        if (fov_custom) {
            Label("Field of view");
            ImGui::SliderFloat("##fov", &fov_degrees, FovMin, FovMax, "%.0f degrees");
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                fov_degrees = std::round(fov_degrees);
                Save();
            }
            Help("Applies now. Scopes still zoom from it. Untick to use the game's own field "
                 "of view.");
        } else {
            Help("Off: the game's own field of view.");
        }
    }

    // The presenter's AMD FSR 1 pass (upstream shadPS4's, also under the developer menu's
    // Display > FSR), here with the emulator's own saved settings.
    Heading("Upscaling");
    if (presenter) {
        if (presenter->IsMetalFxAvailable()) {
            DrawMetalFx();
        }
        auto& fsr = presenter->GetFsrSettingsRef();
        Label("AMD FSR 1");
        const bool fsr_changed = ImGui::Checkbox("##fsr", &fsr.enable);
        Help("Upscales the game's image to the window with FSR 1. Most useful with a Resolution "
             "below your window's. Applies now.");
        auto& fsr2 = presenter->GetRasterizer().GetFsr2();
        bool fsr2_enable = fsr2.settings.enable;
        Label("AMD FSR 2 (experimental)");
        const bool fsr2_changed = ImGui::Checkbox("##fsr2", &fsr2_enable);
        if (fsr2_changed) {
            fsr2.settings.enable = fsr2_enable;
        }
        Help("Builds the image from several frames. The game does not say how its objects move, "
             "only the camera's movement is followed: enemies, vehicles and your weapon can blur "
             "or leave trails. When it cannot be used, FSR 1 or plain scaling is. Applies now; "
             "if it finds no camera, restart the game.");
        if (fsr2_enable) {
            Help(fsr2.Status());
        }
        ImGui::BeginDisabled(!fsr.enable && !fsr2_enable);
        Label("FSR sharpening");
        const bool rcas_changed = ImGui::Checkbox("##rcas", &fsr.use_rcas);
        ImGui::BeginDisabled(!fsr.use_rcas);
        Label("Sharpening amount");
        // RCAS attenuation: 0 is the sharpest, higher is softer; shown the other way round.
        float sharpness = 3.0f - fsr.rcas_attenuation;
        if (ImGui::SliderFloat("##rcas_amount", &sharpness, 0.0f, 3.0f, "%.2f")) {
            fsr.rcas_attenuation = 3.0f - sharpness;
        }
        const bool att_changed = ImGui::IsItemDeactivatedAfterEdit();
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        bool save_fsr = false;
        if (fsr_changed && !EnvSet("D1_FSR")) {
            EmulatorSettings.SetFsrEnabled(fsr.enable);
            save_fsr = true;
        }
        if (fsr2_changed && !EnvSet("D1_FSR2")) {
            EmulatorSettings.SetFsr2Enabled(fsr2_enable);
            save_fsr = true;
        }
        if (rcas_changed && !EnvSet("D1_RCAS")) {
            EmulatorSettings.SetRcasEnabled(fsr.use_rcas);
            save_fsr = true;
        }
        if (att_changed && !EnvSet("D1_RCAS_STRENGTH")) {
            EmulatorSettings.SetRcasAttenuation(static_cast<int>(fsr.rcas_attenuation * 1000));
            save_fsr = true;
        }
        if (save_fsr) {
            EmulatorSettings.Save();
        }
        if (EnvSet("D1_FSR") || EnvSet("D1_FSR2") || EnvSet("D1_RCAS") ||
            EnvSet("D1_RCAS_STRENGTH")) {
            Help("D1_FSR, D1_FSR2, D1_RCAS or D1_RCAS_STRENGTH is set: env-overridden fields are "
                 "not "
                 "saved to config.json and apply again at next start.");
        }
#ifdef __APPLE__
        DrawCompression();
#endif
    }
}

void DrawMouseTab() {
    Heading("Look");
    bool edited = false, done = false;
    Label("Direct mouse");
    if (ImGui::Checkbox("##direct", &mouse_direct)) {
        edited = done = true;
    }
    Help("The view follows the mouse at once, with no smoothing, speed limit or aim pull. Off: the "
         "console's stick handling.");
    Label("Look sensitivity");
    ImGui::SliderFloat("##look", &look_sensitivity, 0.1f, 10.0f, "%.2f");
    edited |= ImGui::IsItemEdited();
    done |= ImGui::IsItemDeactivatedAfterEdit();
    Label("Aiming multiplier");
    ImGui::SliderFloat("##ads", &ads_sensitivity, 0.1f, 2.0f, "x %.2f");
    edited |= ImGui::IsItemEdited();
    done |= ImGui::IsItemDeactivatedAfterEdit();
    Help("Scales the sensitivity while aim is held.");
    Label("Invert look up/down");
    if (ImGui::Checkbox("##invert", &invert_y)) {
        edited = done = true;
    }
    ImGui::Spacing();
    ImGui::Indent(190.0f);
    if (ImGui::Button("Reset to defaults")) {
        look_sensitivity = 1.0f;
        ads_sensitivity = 1.0f;
        invert_y = false;
        mouse_direct = false;
        edited = done = true;
    }
    ImGui::Unindent(190.0f);
    if (edited || done) {
        D1NativeMouse::SetLookSettings({look_sensitivity, ads_sensitivity, invert_y, mouse_direct});
    }
    if (done) {
        Save();
    }
    Heading("Tip");
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("Mouse look needs D1_MOUSE_LOOK=1. Hold Ctrl and click a slider to type an "
                        "exact value. Keys are on the Controls tab.");
    ImGui::PopTextWrapPos();
}

void DrawAudioTab() {
    Heading("Volume");
    Label("Master volume");
    int volume = std::clamp(EmulatorSettings.GetVolumeSlider(), 0, 100);
    ImGui::SliderInt("##volume", &volume, 0, 100, "%d %%", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemEdited()) {
        EmulatorSettings.SetVolumeSlider(std::clamp(volume, 0, 100), false);
        Libraries::AudioOut::AdjustVol();
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        EmulatorSettings.Save();
    }
    Help("The emulator's output volume. The game's own volume settings still apply.");
}

void DrawOverlayTab() {
    Heading("Performance");
    Label("Stats overlay");
    if (ImGui::Combo("##stats", &stats_mode, StatsNames.data(),
                     static_cast<int>(StatsNames.size()))) {
        Save();
    }
    Help("FPS only: a small counter in the top-left corner. Full: also 1% lows, frame times, "
         "the game's tick rate and a frame-time graph.");
}

// ---- Tester tab ----
// Quality-of-life tools for people testing the game. Everything here is read-only for the game
// except the teleport, which keeps needing D1_TELEPORT.
// A short status line that clears itself after 5 s; one for the mark, one for the browser.
struct StatusLine {
    std::string text;
    double until = 0.0;
    void Set(std::string t) {
        text = std::move(t);
        until = ImGui::GetTime() + 5.0;
    }
    const char* Current() const {
        return !text.empty() && ImGui::GetTime() < until ? text.c_str() : nullptr;
    }
};
StatusLine mark_status, browser_status, report_status;
char mark_note[Core::D1Tester::MaxNoteChars + 1] = {};

const char* EnvText(const char* name) {
    const char* v = std::getenv(name);
    return v && *v ? v : nullptr;
}

int NoteCharFilter(ImGuiInputTextCallbackData* data) {
    // Printable ASCII only, as the mark file takes.
    return data->EventChar >= 0x20 && data->EventChar <= 0x7E ? 0 : 1;
}

void TakeScreenshot(VideoCore::ScreenshotRequest request) {
    // The same choice as the F12 and Alt+F12 hotkeys (sdl_window.cpp).
    if (request == VideoCore::ScreenshotRequest::GameOnly && VideoCore::IsRenderDocLoaded()) {
        VideoCore::TriggerCapture();
    } else {
        VideoCore::RequestScreenshot(request);
    }
}

void MarkMoment(const char* path) {
    using namespace Core::D1Tester;
    std::optional<Position> position;
    Position p{};
    if (IsSupportedD1Build() && D1Teleport::ReadPlayer(p.data(), nullptr)) {
        position = p;
    }
    const auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();
    const std::string line = FormatMarkLine(now_ms, position, mark_note);
    std::ofstream out(path, std::ios::binary | std::ios::app);
    out.write(line.data(), static_cast<std::streamsize>(line.size()));
    out.flush();
    if (out) {
        mark_status.Set("Marked.");
        shadNotifications::QueueNotification("Marked", 2.0f, shadNotifications::position::TopRight);
    } else {
        mark_status.Set("Could not write the mark file.");
        LOG_ERROR(Config, "D1 Tester: could not append to the mark file");
    }
}

// "Report a problem": the request file goes to the launcher, which writes the answer back to
// D1_REPORT_RESULT. One report at a time; the result file is looked at once a second at most.
struct ReportWait {
    bool waiting = false;
    std::int64_t requested_unix_ms = 0;
    double deadline = 0.0;
    double next_check = 0.0;
};
ReportWait report_wait;
constexpr double ReportTimeoutSeconds = 60.0;
constexpr double ReportCheckSeconds = 1.0;

std::int64_t NowUnixMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

// Called every frame (also with the panel closed); does nothing unless a report is waiting.
void PollReport() {
    if (!report_wait.waiting) {
        return;
    }
    const double now = ImGui::GetTime();
    if (now >= report_wait.deadline) {
        report_wait.waiting = false;
        report_status.Set("No answer from the launcher.");
        return;
    }
    if (now < report_wait.next_check) {
        return;
    }
    report_wait.next_check = now + ReportCheckSeconds;
    const char* path = EnvText("D1_REPORT_RESULT");
    if (path == nullptr) {
        return;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return;
    }
    std::string text(4096, '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<size_t>(in.gcount()));
    in.close();
    const auto result = Core::D1Tester::ParseReportResult(text);
    if (!result || !Core::D1Tester::ReportResultMatches(*result, report_wait.requested_unix_ms)) {
        return; // still being written, or the answer to an older request
    }
    report_wait.waiting = false;
    const std::string status = Core::D1Tester::FormatReportStatus(*result);
    report_status.Set(status);
    // The status line fades after 5 s; a notification stays long enough to read the id.
    shadNotifications::QueueNotification(status, 6.0f, shadNotifications::position::TopRight);
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

void SendReport(const char* request_path) {
    using namespace Core::D1Tester;
    std::optional<Position> position;
    Position p{};
    if (IsSupportedD1Build() && D1Teleport::ReadPlayer(p.data(), nullptr)) {
        position = p;
    }
    // With RenderDoc loaded the screenshot hotkey makes a capture instead, which saves no PNG.
    const bool with_screenshot = !VideoCore::IsRenderDocLoaded();
    const std::int64_t now_ms = NowUnixMs();
    const std::string json = FormatReportRequest(now_ms, position, mark_note, with_screenshot);
    // Written whole to a temporary file, then renamed over the request, so the launcher never
    // reads half a request.
    const std::string tmp = std::string(request_path) + ".tmp";
    bool written = false;
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(json.data(), static_cast<std::streamsize>(json.size()));
        out.flush();
        written = static_cast<bool>(out);
    }
    std::error_code ec;
    if (written) {
        std::filesystem::rename(tmp, request_path, ec);
    }
    if (!written || ec) {
        std::filesystem::remove(tmp, ec);
        report_status.Set("Could not write the report request.");
        LOG_ERROR(Config, "D1 Tester: could not write the report request");
        return;
    }
    // Only once the request is down, so a failed write takes no picture. It is saved after now_ms,
    // as the launcher looks for a PNG written at or after the request time.
    if (with_screenshot) {
        TakeScreenshot(VideoCore::ScreenshotRequest::GameOnly);
    }
    report_wait.waiting = true;
    report_wait.requested_unix_ms = now_ms;
    report_wait.deadline = ImGui::GetTime() + ReportTimeoutSeconds;
    report_wait.next_check = ImGui::GetTime() + ReportCheckSeconds;
    report_status.Set("Sending report...");
    if (const char* mark_file = EnvText("D1_MARK_FILE")) {
        MarkMoment(mark_file);
    }
}

void SessionRow(const char* label, const std::string& value) {
    Label(label);
    ImGui::TextUnformatted(value.c_str());
}

void DrawTesterTab() {
    using namespace Core::D1Tester;
    constexpr const char* Unavailable = "Not available in this session.";

    Heading("Screenshots");
    if (ImGui::Button("Screenshot")) {
        TakeScreenshot(VideoCore::ScreenshotRequest::GameOnly);
    }
    ImGui::SameLine();
    if (ImGui::Button("Screenshot with overlays")) {
        TakeScreenshot(VideoCore::ScreenshotRequest::WithOverlays);
    }
    ImGui::TextDisabled("The same as %s and %s.",
                        D1Controls::KeyName("hotkey_capture_frame").c_str(),
                        D1Controls::KeyName("hotkey_screenshot_with_overlays").c_str());

    Heading("Stats overlay");
    for (int i = 0; i < static_cast<int>(StatsNames.size()); ++i) {
        if (i > 0) {
            ImGui::SameLine();
        }
        if (ImGui::RadioButton(StatsNames[i], stats_mode == i) && stats_mode != i) {
            stats_mode = i;
            Save();
        }
    }

    Heading("Position");
    Position pos{};
    const bool have_position = IsSupportedD1Build() && D1Teleport::ReadPlayer(pos.data(), nullptr);
    ImGui::TextUnformatted(have_position ? FormatPosition(pos).c_str()
                                         : "Not available right now.");
    if (!have_position) {
        ImGui::BeginDisabled();
    }
    if (ImGui::Button("Copy position")) {
        ImGui::SetClipboardText(FormatPosition(pos).c_str());
    }
    if (!have_position) {
        ImGui::EndDisabled();
    }

    Heading("Mark this moment");
    const char* mark_file = EnvText("D1_MARK_FILE");
    Label("Note");
    ImGui::InputTextWithHint("##mark_note", "optional, up to 120 characters", mark_note,
                             sizeof(mark_note), ImGuiInputTextFlags_CallbackCharFilter,
                             NoteCharFilter);
    if (mark_file == nullptr) {
        ImGui::BeginDisabled();
    }
    if (ImGui::Button("Mark this moment")) {
        MarkMoment(mark_file);
    }
    if (mark_file == nullptr) {
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("%s", Unavailable);
    } else if (const char* status = mark_status.Current()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", status);
    }

    Heading("Report a problem");
    const char* report_file = EnvText("D1_REPORT_REQUEST");
    if (report_file == nullptr) {
        ImGui::TextDisabled("In-game reports need the launcher.");
    } else {
        ImGui::TextDisabled("Uses the note above, a screenshot and your position.");
        // Read once: a press starts the wait, and EndDisabled needs a BeginDisabled before it.
        const bool waiting = report_wait.waiting;
        if (waiting) {
            ImGui::BeginDisabled();
        }
        if (ImGui::Button("Report a problem")) {
            SendReport(report_file);
        }
        if (waiting) {
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextDisabled("Sending report...");
        } else if (const char* status = report_status.Current()) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", status);
        }
    }

    Heading("Items");
    const char* items_url = EnvText("D1_ITEMS_URL");
    const bool items_ok = items_url != nullptr && IsLocalItemsUrl(items_url);
    const char* items_servers = EnvText("D1_LAUNCHER_SERVERS");
    // The page that gives items is This PC's only.
    const std::string_view at = items_servers ? items_servers : "";
    const bool gives = at == "this-pc";
    if (!items_ok) {
        ImGui::BeginDisabled();
    }
    if (ImGui::Button("Open TIM") && !SDL_OpenURL((std::string(items_url) + "/tim/").c_str())) {
        browser_status.Set("Could not open the browser.");
    }
    if (gives) {
        ImGui::SameLine();
        if (ImGui::Button("Give items") && !SDL_OpenURL(items_url)) {
            browser_status.Set("Could not open the browser.");
        }
    }
    if (!items_ok) {
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("%s", items_url == nullptr ? Unavailable
                                                       : "Only a local address can be opened.");
    }

    if (const char* status = browser_status.Current()) {
        ImGui::TextDisabled("%s", status);
    }

    Heading("Teleport");
    if (D1Teleport::Enabled()) {
        D1Teleport::DrawTab();
    } else {
        ImGui::BeginDisabled();
        ImGui::Button("Teleport forward");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("Turned off. Start the game with D1_TELEPORT=1 to use it.");
    }

    Heading("This session");
    SessionRow("Emulator",
               std::string(Common::g_scm_rev).substr(0, 10) + " (" + Common::g_scm_branch + ")");
    // The panel only draws once the game has started, so the game's info is filled in.
    SessionRow("Game", std::string(MemoryPatcher::g_game_serial) + ", version " +
                           std::string(Common::ElfInfo::Instance().AppVer()));
    SessionRow("Play trace", EnvText("D1_PLAYTRACE") ? "Recording" : "Off");
    char fps[32];
    std::snprintf(fps, sizeof(fps), "%.0f", shown_fps);
    SessionRow("Frame rate", fps);
    if (const char* servers = EnvText("D1_LAUNCHER_SERVERS")) {
        SessionRow("Servers", std::string(servers).substr(0, 60));
    }

    Heading("Hotkeys");
    const auto row = [](const std::string& keys, const char* what) {
        Label(keys.c_str());
        ImGui::TextUnformatted(what);
    };
    const auto bound = [&](const char* hotkey, const char* what) {
        row(D1Controls::KeyName(hotkey), what);
    };
    // Rebound in Controls > Shortcuts, or by the hotkey_* lines of the input configs.
    bound("hotkey_d1_panel", "Open or close this panel");
    row("Esc", "Close this panel");
    bound("hotkey_capture_frame", "Screenshot");
    bound("hotkey_screenshot_with_overlays", "Screenshot with overlays");
    bound("hotkey_fullscreen", "Full screen");
    bound("hotkey_pause", "Pause");
    bound("hotkey_toggle_mouse_to_joystick", "Mouse as stick on or off");
    if (D1Teleport::Enabled()) {
        bound("hotkey_d1_teleport", "Teleport forward");
    }
}

// The mouse layer keeps the window in relative mouse mode in play (hidden, locked cursor). While
// the panel is open the cursor is freed so the panel can be clicked; closing it puts the mode back
// as it was. Event thread (the main thread, where SDL changes the mode).
void FreeCursorWhileOpen() {
    static bool was_open = false;
    static bool was_relative = false;
    SDL_Window* window = SDL_GetKeyboardFocus();
    const bool now_open = open.load();
    if (now_open && !was_open) {
        was_relative = window != nullptr && SDL_GetWindowRelativeMouseMode(window);
    }
    if (now_open && window != nullptr && SDL_GetWindowRelativeMouseMode(window)) {
        SDL_SetWindowRelativeMouseMode(window, false); // also if the mouse layer asked again
        SDL_ShowCursor();
    }
    if (!now_open && was_open && was_relative && window != nullptr) {
        SDL_SetWindowRelativeMouseMode(window, true);
    }
    was_open = now_open;
}
static_assert(D1Hotkeys::AltMods == SDL_KMOD_ALT && D1Hotkeys::GuiMods == SDL_KMOD_GUI);

/// The modifier a key is itself, so a hotkey on Alt or Windows is not its own chord.
unsigned OwnModifier(SDL_Keycode key) {
    if (key == SDLK_LALT || key == SDLK_RALT) {
        return D1Hotkeys::AltMods;
    }
    return key == SDLK_LGUI || key == SDLK_RGUI ? D1Hotkeys::GuiMods : 0;
}

// The tab that was open when the panel last closed, selected again when it next opens (this run
// only; it is not saved).
const char* last_tab = "Video";

// `restore` is the tab to select this frame (the one remembered when the panel opened), or null.
bool BeginPanelTab(const char* name, const char* restore) {
    const ImGuiTabItemFlags flags =
        restore != nullptr && std::strcmp(restore, name) == 0 ? ImGuiTabItemFlags_SetSelected : 0;
    if (!ImGui::BeginTabItem(name, nullptr, flags)) {
        return false;
    }
    last_tab = name;
    return true;
}
} // namespace

void Install() {
    const char* opt = std::getenv("D1_VIDEO");
    if ((opt && std::strcmp(opt, "0") == 0) || !Matches56578()) {
        return;
    }
    fov_detour = InstallD1Detour(FovCheck, FovCheckSpan, ScaleFirstPersonFov);
    if (!fov_detour) {
        LOG_ERROR(Lib_VideoOut,
                  "D1 Video: custom field of view unavailable (bytes at {:#x} differ)", FovCheck);
    }
    bool saved = false;
    try {
        const auto root = nlohmann::json::parse(ReadConfig());
        if (root.contains("D1Video")) {
            const auto& video = root.at("D1Video");
            const int fps = video.value("fps", 30);
            if (std::find(Rates.begin(), Rates.end(), fps) != Rates.end()) {
                selected_rate = fps;
            }
            const u32 w = video.value("width", 1920u), h = video.value("height", 1080u);
            saved = SelectSize(w, h);
            const float fov = video.value("fov", 0.0f);
            fov_degrees = fov >= FovMin && fov <= FovMax ? fov : 0.0f;
            stats_mode = std::clamp(video.value("stats", 0), 0, 2);
            vsync = std::clamp(video.value("vsync", DefaultVSync), -1, 1);
            metalfx_on = video.value("metalfx", true);
            metalfx_output = std::clamp(video.value("metalfx_output", 100u), 50u, 100u);
            far_shadows = std::clamp(video.value("far_shadows", DefaultFarShadows), 0, 3);
            mouse_direct = video.value("mouse_direct", false);
            compression = video.value("image_compression", false);
            if (video.contains("look_sensitivity")) {
                look_sensitivity = std::clamp(video.value("look_sensitivity", 1.0f), 0.05f, 10.0f);
                ads_sensitivity = std::clamp(video.value("ads_sensitivity", 1.0f), 0.05f, 10.0f);
                invert_y = video.value("invert_y", false);
                mouse_direct = video.value("mouse_direct", false);
                mouse_saved = true;
            }
        }
    } catch (const std::exception& e) {
        error = e.what();
    }
    // Preserve explicit client resolution patches until the player saves an in-game choice.
    if (saved) {
        ApplyResolution(SelectedSize());
    }
    running_size = SelectedSize();
    running_compression = compression;
    Common::d1_shadow_min_texels = FarShadowTexels[far_shadows];
    VideoCore::d1_compression.enabled = compression;
    const char* env = std::getenv("D1_FPS");
    if (env && *env) {
        const int n = std::atoi(env);
        if (n == 0 || (n >= 10 && n <= 1000)) {
            selected_rate = n;
        }
    }
    // The launcher's "Show the frame rate": at least that much for the session, so a saved "Full"
    // stays; 0 forces off.
    if (const char* overlay = std::getenv("D1_OVERLAY"); overlay && *overlay) {
        const int n = std::clamp(std::atoi(overlay), 0, 2);
        stats_mode = n == 0 ? 0 : std::max(stats_mode, n);
    }
    D1FrameRate::SetRate(selected_rate);
    ApplyFov();
    enabled.store(true);
    open.store(EnvSet("D1_PANEL_OPEN")); // to look at the panel without a keyboard
    LOG_INFO(Lib_VideoOut, "D1 Video: {} opens the settings panel",
             D1Controls::KeyName("hotkey_d1_panel"));
}

bool IsOpen() {
    return open.load(std::memory_order_relaxed);
}

bool IsEnabled() {
    return enabled.load(std::memory_order_relaxed);
}

int GetNativeOption(unsigned id) {
    std::lock_guard lock{settings_mutex};
    if (!IsEnabled()) {
        return -1;
    }
    if (id == 21) { // D1 56578's original option ids end at 20
        const auto it = std::find(Rates.begin(), Rates.end(), selected_rate);
        return it == Rates.end() ? -1 : static_cast<int>(it - Rates.begin());
    }
    if (id == 22 && selected_resolution > 2) {
        // the game's own menu has the first three: the nearest above
        return selected_resolution == CustomSize && custom_size.height > 1080 ? 1 : 0;
    }
    return id == 22 ? selected_resolution : -1;
}

bool SetNativeOption(unsigned id, int value) {
    std::lock_guard lock{settings_mutex};
    if (!IsEnabled() || value < 0 || (id != 21 && id != 22) ||
        value >= static_cast<int>(id == 21 ? Rates.size() : Resolutions.size())) {
        return false;
    }
    const int old_rate = selected_rate, old_resolution = selected_resolution;
    if (id == 21) {
        selected_rate = Rates[value];
    } else {
        selected_resolution = value;
    }
    if (!Save()) {
        selected_rate = old_rate;
        selected_resolution = old_resolution;
        return false;
    }
    if (id == 21) {
        D1FrameRate::SetRate(selected_rate);
    }
    return true;
}

bool ProcessEvent(const SDL_Event& event) {
    if (!enabled.load()) {
        return false;
    }
    FreeCursorWhileOpen();
    if (D1Controls::ProcessEvent(event, IsOpen())) {
        return true; // D1: the key a Controls rebind waited for
    }
    // D1: hotkey_d1_panel (F10) and hotkey_d1_teleport (F1), with Ctrl or Shift held too (crouch,
    // sprint). Nothing fires while a text box has the keyboard.
    static D1Hotkeys::TakenKeys taken;
    if (event.type == SDL_EVENT_KEY_UP && taken.Release(event.key.key)) {
        return true;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.repeat) {
        if (taken.Holds(event.key.key)) {
            return true;
        }
    } else if (event.type == SDL_EVENT_KEY_DOWN) {
        const SDL_Keycode key = event.key.key;
        taken.Release(key);
        if (!ImGui::GetIO().WantTextInput && !D1Hotkeys::InChord(event.key.mod, OwnModifier(key))) {
            if (key == D1Controls::PanelKey()) {
                open.store(!open.load());
                FreeCursorWhileOpen();
                taken.Take(key);
                return true;
            }
            if (key != SDLK_UNKNOWN && D1Teleport::Enabled() && key == D1Controls::TeleportKey()) {
                D1Teleport::Press();
                taken.Take(key);
                return true;
            }
        }
    }
    if (IsOpen() && event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
        open.store(false);
        FreeCursorWhileOpen();
        return true;
    }
    // Release events must reach the game's pad so opening the panel cannot leave a held key.
    return IsOpen() &&
           (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_WHEEL ||
            event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
            event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION);
}

void Draw() {
    D1Notice::Draw(); // the maintenance banner shows with the panel open or not
    if (!enabled.load()) {
        return;
    }
    std::lock_guard lock{settings_mutex};
    SampleFrame();
    PollReport();
    if (!mouse_applied) {
        // The saved mouse settings, unless the environment set them for this run.
        auto look = D1NativeMouse::GetLookSettings();
        if (mouse_saved && !EnvSet("D1_MOUSE_LOOK_SENS") && !EnvSet("D1_MOUSE_SENS")) {
            look.sensitivity = look_sensitivity;
        }
        if (mouse_saved && !EnvSet("D1_MOUSE_ADS_SENS")) {
            look.ads_sensitivity = ads_sensitivity;
        }
        if (mouse_saved && !EnvSet("D1_MOUSE_INVERT_Y")) {
            look.invert_y = invert_y;
        }
        if (mouse_saved && !EnvSet("D1_MOUSE_DIRECT")) {
            look.direct = mouse_direct;
        }
        D1NativeMouse::SetLookSettings(look);
        look_sensitivity = look.sensitivity;
        ads_sensitivity = look.ads_sensitivity;
        invert_y = look.invert_y;
        mouse_direct = look.direct;
        mouse_applied = true;
    }
    if (!metalfx_applied && presenter) {
        ApplyMetalFx();
        presenter->SetVSync(vsync);
        metalfx_applied = true;
    }
    ApplyFov(); // also puts it back if the game rewrites the override
    DrawStats();
    // The panel draws its own mouse pointer: the Windows one stays hidden while the game holds the
    // mouse for its cursor and mouse look.
    ImGui::GetIO().MouseDrawCursor = IsOpen();
    static bool was_open = false;
    const bool just_opened = IsOpen() && !was_open;
    was_open = IsOpen();
    if (!IsOpen()) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(560, std::clamp(io.DisplaySize.y - 80.0f, 540.0f, 800.0f)),
                             ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    bool visible = true;
    PanelStyle style;
    if (ImGui::Begin("Destiny Settings", &visible,
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar)) {
        const float footer = ImGui::GetFrameHeightWithSpacing() * 1.6f;
        D1Notice::DrawPanelLine();
        const char* restore_tab =
            just_opened ? last_tab : nullptr; // read once, before any tab runs
        if (ImGui::BeginTabBar("d1_tabs")) {
            if (BeginPanelTab("Video", restore_tab)) {
                ImGui::BeginChild("video", ImVec2(0, -footer));
                DrawVideoTab();
                if (const char* v = std::getenv("D1_PANEL_OPEN"); v && *v == '2') {
                    ImGui::SetScrollHereY(1.0f); // the end of the tab
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            if (BeginPanelTab("Mouse", restore_tab)) {
                ImGui::BeginChild("mouse", ImVec2(0, -footer));
                DrawMouseTab();
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            if (BeginPanelTab("Audio", restore_tab)) {
                ImGui::BeginChild("audio", ImVec2(0, -footer));
                DrawAudioTab();
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            if (BeginPanelTab("Controls", restore_tab)) {
                ImGui::BeginChild("controls", ImVec2(0, -footer), ImGuiChildFlags_None,
                                  ImGuiWindowFlags_NoScrollbar);
                D1Controls::Draw();
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            if (BeginPanelTab("Overlay", restore_tab)) {
                ImGui::BeginChild("overlay", ImVec2(0, -footer));
                DrawOverlayTab();
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            if (BeginPanelTab("Tester", restore_tab)) {
                ImGui::BeginChild("tester", ImVec2(0, -footer));
                DrawTesterTab();
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        if (!error.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", error.c_str());
        } else {
            ImGui::TextDisabled("Changes save as you make them.");
        }
        // D1: Exit game. A second click within 3 s confirms; it sends the same quit event as
        // closing the window, so the emulator shuts down the usual way.
        static double exit_armed_until = 0.0;
        const bool exit_armed = ImGui::GetTime() < exit_armed_until;
        constexpr float ButtonWidth = 130.0f;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float right = ImGui::GetContentRegionMax().x;
        ImGui::SameLine(right - ButtonWidth * 2 - spacing);
        if (ImGui::Button(exit_armed ? "Click to confirm" : "Exit game", ImVec2(ButtonWidth, 0))) {
            if (exit_armed) {
                SDL_Event quit{};
                quit.type = SDL_EVENT_QUIT;
                SDL_PushEvent(&quit);
                exit_armed_until = 0.0;
            } else {
                exit_armed_until = ImGui::GetTime() + 3.0;
            }
        }
        ImGui::SameLine(right - ButtonWidth);
        const std::string close = "Close (" + D1Controls::KeyName("hotkey_d1_panel") + ")";
        if (ImGui::Button(close.c_str(), ImVec2(ButtonWidth, 0))) {
            visible = false;
        }
    }
    ImGui::End();
    if (!visible) {
        open.store(false);
    }
}
} // namespace Core::D1Video
