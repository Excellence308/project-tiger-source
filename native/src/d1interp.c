// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: decoupled fixed-rate simulation + render-extract interpolation (build 56578).
//
// Keeps the game simulation (Havok, physics, animations, AI, combat rules, world clock) on a
// fixed, invariant tick rate while rendering at any display frame rate (30..240 or uncapped)
// without game speed changes or judder.
//
// Design: lab/history/2026-10-07-handoff-60fps-mouse/2-frame-rate-independence/
//         FRAME-RATE-INDEPENDENCE-20261006.md (Phases 0, 1 and 2, re-derived for build 56578).
//
// Phase 0 (per-frame unit fixes when fixed-clock override 0x18DCAA4 == 0):
//   camera director  0x4CCA40 (sole F11 caller 0x74D1CF; runs both director_update 0x8E3290 and
//                    observer_update 0x8EFAB0 with get_h() saved at 0x4CCA60): gated to simulation
//                    ticks with dt = h * ticks_advanced (and wall-time fallback while paused/loading)
//                    so c_following_camera's spring filters and observer_update advance 1:1 on ticks.
//   cam vis clear    0x74D3D4 (sole caller of 0x8EF570, memset(cam+0x550, 0, 0x218)): deferred
//                    until 0x4CCA40 actually runs so zero-tick frames preserve first-person mode,
//                    FOV, and the local-player visibility filter block.
//   world controller 0x7520A2 (sole caller of 0x767E70 world_controller_update in F0): gated to
//                    simulation ticks (REC_TICK != 0 && REC_SHARE > 0, with 30 Hz wall-time
//                    fallback while inactive/paused) so transition/spaceflight state machines
//                    advance 1:1 with the simulation queue (0x302C80) and cinematics (0x4E3370).
//   cloth            0x7F2C39 + 0x7F24D0 / 0x7F2585 / 0x7F258F / 0x7F2767 / 0x84D84F / 0x84D8B3 /
//                    0x84D923: nulls the active-branch m_userData (&0.0333f) at 0x7F2C39 so MT
//                    dispatch (0x84DFA0) preserves job->m_timeStep (keeping 0x7F2C50's 0.0f freeze),
//                    gates Havok Cloth + transferMotion to 30 Hz sim ticks, and interpolates each
//                    type-4 hclBuffer (48 B/vert world-space pos/nrm/tan) by the packet's (tick, alpha).
//   F10 fades/ages   0x7CE920, 0x7D8C30, 0x873F50: passes fixed tick h instead of frame elapsed.
//   UI ms clock      0x94CE62 / 0x94CE6C -> 0x94CE7D: carries sub-millisecond fractional remainder.
//
// Phase 1 (alpha plumbing, camera and shader-time interpolation):
//   alpha            wall-clock synchronized monotonic phase anchored on director tick publication
//                    and evaluated after extract_begin() wakes (subtracting a slow EWMA of extract
//                    wait lag; opt out via D1_WALL_ALPHA=0 to use raw G2+8); forced to 1.0 on
//                    non-final catch-up frames (!rec[0x2B]) or while stalled.
//   camera           snapshots *0x273C3E0 (+0x46c pos, +0x494 fwd, +0x4a0 up, +0x4ac fov,
//                    +0x530..0x538 dof, +0x554 FP fov) on director tick runs, checks F0 serial
//                    (*0x26C70D8) for extract order, snaps on cuts/teleports/resyncs, and serves
//                    blended pose and FOV only to the extract-path view build (0x7EBE7C /
//                    0x7ECE89 -> 0x52CE46 / 0x52CE65 / 0x52CE71).
//   shader time      0x7EBEAA / 0x7ECEB7 -> 0x82F460: adds a monotonic race-free fractional
//                    tick offset (clamped against Game:Main sim_tick/kept_fraction races and
//                    wrap periods) so SpeedTree::CWind::Advance (0x12830) never sees negative dt.
//   SpeedTree wind   0x13515 inside CWind::Gust (0x134B0): scales the per-frame gust threshold
//                    by min(1, dt * 30) and suppresses gusts on dt <= 0 so gust frequency matches
//                    retail PS4 30 Hz at any display FPS (D1_NO_WIND_FIX=1 turns off this and the monotonic offset).
//
// Phase 2 (world and first-person object transform interpolation at render prepare):
//   skinned/gear     0x897FD9 (call 0x897170 for rec) inside 0x897D80 prepare, AFTER 0x495A50
//                    (async animation/cloth solve) and static bone copy have completed: 8192-slot
//                    history keyed by accessor slot (+0x68), shared pose owner (0x89632A) and node
//                    count (+0x18), blending root + all bones using the packet's stashed (tick, alpha).
//   FP twin/weapon   0x898016 (call 0x897170 for rec->twin), AFTER 0x896D40 has populated twin->nodes:
//                    per-slot 8192-entry history (g_fp_twin[slot]) matching the exact camera (tick, alpha).
//   rigid objects    0x1056B28 / 0x106E34D -> 0x2DDE84 inside 0x2DDE50: blends world quat
//                    ([rbp-0x40]) and pos/scale ([rbp-0x30]) keyed by full 32-bit sobject handle
//                    before the engine composes the 4x4 instance matrix.
//   dynamic lights   0x1063699 (sole caller of 0x860BC0 in deferred_lights_renderer 0x1063518):
//                    blends mode 3/4 world-space light Xform (quat + pos/scale) on the packet's
//                    stashed (tick, alpha) before shadow-view setup (0x7F50A0) and deferred light
//                    draw (0x7F5260), skipping first-person projected lights (0x860DA2).
//
// Off unless D1_NATIVE_INTERP=1 or "Interpolated rendering" in F10 (d1rate.c decides).
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <errno.h>
#include <limits.h>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "d1.h"
#include "d1preview.h"
#include "d1rules.h"
#include "settings.h"
#include "ui.h"
#include "trampoline.h"

#define EB 0x400000ull

// Build 56578 guest globals and struct offsets (verified directly against build 56578 eboot.bin)
enum {
    VA_GAME_TIME_PTR    = 0x26BC880,  // -> G: +0 active, +4 rate, +8 h, +0xc tick_count
    VA_CONTROL_PTR      = 0x26BC888,  // -> G2: +0 flags (bit 1: paused), +8 kept fractional tick
    VA_FRAME_RECORD     = 0x26C6FD8,  // two 0x38-byte slots, published index at +0x70
    VA_FRAME_SERIAL_PTR = 0x26C70D8,  // -> byte incremented by F0 every outer frame (0x74BB24)
    VA_CAMERA_PTR       = 0x273C3E0,  // -> camera globals
    VA_RENDER_PACKET    = 0x26E3BE8,  // Y packet, published by 0x7EACA0 and cleared at 0x7EB51A
    VA_MAIN_VIEW        = 0x26F1360,  // world render view (built at 0x814A51, copied to FP_VIEW 0x26EFD50 at 0x814AD0)
    VA_FP_VIEW          = 0x26F1770,  // secondary render view (lea r14 at 0x814ADD)
    VA_VIEW_BUILD_FN    = 0x26F1FA0,  // -> view builder callback (0x52CE20)
    VA_PREVIEW_SCENE    = 0x27B9100,  // aligned scene base at 0xACD27D..0xACD293
    VA_PREVIEW_SCALE    = 0x167CB5C,  // RIP-relative scalar load at 0xACBB04
    VA_PREVIEW_READY    = 0x27BA050,  // scene lifetime check in 0xACD270
    VA_LAYER_FLAGS      = 0x2709894,  // layer 2 occupies bit 3 (0x7EB7C0 -> 0x835400)
    VA_LAYER_STATE      = 0x2709878,  // -> double buffer, published index at +0x21
    VA_LAYER_PUBLISH    = 0x834080,
    VA_CLOCK_OVERRIDE   = 0x18DCAA4,  // 0 = wall-time accumulator, 1 = one tick per frame

    CAM_COL_FRAC = 0x458, CAM_POS = 0x46C, CAM_FWD = 0x494, CAM_UP = 0x4A0, CAM_FOV = 0x4AC,
    CAM_DOF = 0x530, CAM_VIS_OFF = 0x550, CAM_FP_FOV = 0x554, CAM_VIS_LEN = 0x218,
    REC_SHARE = 0x08, REC_ACCEPTED = 0x0C, REC_DUE = 0x14, REC_FRESH = 0x29, REC_TICK = 0x2A, REC_LAST = 0x2B,
    PKT_ACCEPTED = 0x192E8,
    TIME_WRAP_A = 0x0C, TIME_WRAP_B = 0x10, TIME_WRAP_C = 0x14, TIME_WRAP_D = 0x18,
    MAX_SLOTS = 8192,
    MAX_NODES = 512,
};

// Saved register frame passed to interp_handler(r, x, id).
typedef struct {
    u64 rflags, r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rbp, rbx, rdx, rcx, rax;
} InterpRegs;

enum HandlerId {
    H_DIRECTOR, H_DIRECTOR_DT, H_CAM_VIS_CLEAR, H_WORLD_CTRL, H_FADE0, H_FADE1, H_FADE2, H_UI_GAME, H_UI_WALL, H_CLOTH,
    H_CLOTH_BEGIN, H_CLOTH_XFER, H_CLOTH_PRESTEP, H_CLOTH_OP, H_CLOTH_POSTSTEP,
    H_VIEW_BEFORE, H_VIEW_AFTER, H_X2_VIEW_BEFORE, H_X2_VIEW_AFTER, H_VIEW_FP, H_GETTER_BEFORE, H_GETTER_AFTER,
    H_FOV_BEFORE, H_FOV_AFTER, H_VIS_BEFORE, H_VIS_AFTER,
    H_TIME_BEFORE, H_TIME_AFTER, H_DIRCALL_BEFORE, H_DIRCALL_AFTER,
    H_POSE_OWNER, H_PREP_SKIN_BEFORE, H_PREP_SKIN_AFTER,
    H_PREP_TWIN_BEFORE, H_PREP_TWIN_AFTER,
    H_RIGID_BEFORE, H_RIGID_AFTER, H_RIGID_BLEND,
    H_LIGHT_BEFORE, H_LIGHT_AFTER, H_LIGHT_FP_PROJ,
    H_PREVIEW_BEFORE, H_PREVIEW_AFTER, H_LAYER_BEFORE, H_LAYER_AFTER,
    H_LAYER_WRITE_BEFORE, H_LAYER_WRITE_AFTER, H_LAYER_CLEAR_BEFORE, H_LAYER_CLEAR_AFTER,
    H_PACKET_NEW, H_PACKET_NEW_AFTER, H_WORLD_FLIP, H_WORLD_FLIP_AFTER, H_QUEUE_RECORD, H_EMITTER, H_CLOTH_TICK,
    H_X5_END, H_X6, H_Y6_END, H_DEQUEUE, H_READY, H_WIND_GUST,
    H_OBS_POST, H_CUI_X4_BEFORE, H_CUI_X4_AFTER, H_HUD_ENEMY_BEFORE, H_HUD_ENEMY_AFTER
};

enum SiteKind { K_ENTRY, K_ENTRY_SKIP, K_MID, K_WRAP, K_CALL_SKIP };
enum MidPre { PRE_NONE, PRE_COPY, PRE_POST_COPY, PRE_MOV_R14_FP_VIEW };

typedef struct {
    const char* name;
    u64 va;
    enum SiteKind kind;
    u32 id;
    u32 len;
    u8 pinned[8];
    enum MidPre pre;
    u64 resume;
} InterpSite;

static const InterpSite k_sites[] = {
    {"camera director",   0x4CCA40, K_ENTRY_SKIP, H_DIRECTOR,         6, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57}, PRE_NONE, 0},
    {"director dt",       0x4CCA60, K_MID,        H_DIRECTOR_DT,      5, {0xC5, 0xFA, 0x11, 0x45, 0xBC},       PRE_POST_COPY, 0x4CCA65},
    {"observer call",     0x4CCA7C, K_WRAP,       H_DIRCALL_BEFORE,   5, {0xE8, 0x2F, 0x30, 0x42, 0x00},       PRE_NONE, 0},
    {"cam vis clear",     0x74D3D4, K_MID,        H_CAM_VIS_CLEAR,    5, {0xE8, 0x97, 0x21, 0x1A, 0x00},       PRE_NONE, 0x74D3D9},
    {"fade/age 0",        0x7CE920, K_ENTRY,      H_FADE0,            6, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56}, PRE_NONE, 0},
    {"fade/age 1",        0x7D8C30, K_ENTRY,      H_FADE1,            6, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56}, PRE_NONE, 0},
    {"fade/age 2",        0x873F50, K_ENTRY,      H_FADE2,            6, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57}, PRE_NONE, 0},
    {"UI clock game",     0x94CE62, K_MID,        H_UI_GAME,          5, {0xC5, 0xFA, 0x10, 0x45, 0xD0},       PRE_COPY, 0x94CE7D},
    {"UI clock wall",     0x94CE6C, K_MID,        H_UI_WALL,          5, {0xC5, 0xFA, 0x10, 0x45, 0xCC},       PRE_COPY, 0x94CE7D},
    {"cloth dt 0",        0x7F2585, K_MID,        H_CLOTH,            8, {0xC5, 0xFA, 0x10, 0x05, 0x03, 0xE2, 0xE6, 0x00}, PRE_NONE, 0x7F2597},
    {"cloth dt 1",        0x7F258F, K_MID,        H_CLOTH,            8, {0xC5, 0xFA, 0x10, 0x05, 0xF9, 0xE1, 0xE6, 0x00}, PRE_NONE, 0x7F2597},
    // 0x7EBE7C is the standalone job callback (0x7EBE70); 0x7ECE89 (0x7ECE80, sole
    // caller 0x8068fb in X2 0x8068b0) is the split-render path view build.
    {"view build 0",      0x7EBE7C, K_WRAP,       H_VIEW_BEFORE,      5, {0xE8, 0x3F, 0x94, 0x02, 0x00},       PRE_NONE, 0},
    {"view build 1",      0x7ECE89, K_WRAP,       H_X2_VIEW_BEFORE,   5, {0xE8, 0x32, 0x84, 0x02, 0x00},       PRE_NONE, 0},
    {"FP view switch",    0x814ADD, K_MID,        H_VIEW_FP,          7, {0x4C, 0x8D, 0x35, 0x8C, 0xCC, 0xED, 0x01}, PRE_MOV_R14_FP_VIEW, 0x814AE4},
    {"cam getter call",   0x52CE65, K_WRAP,       H_GETTER_BEFORE,    5, {0xE8, 0xA6, 0x7C, 0x3C, 0x00},       PRE_NONE, 0},
    {"cam fov call",      0x52CE46, K_WRAP,       H_FOV_BEFORE,       5, {0xE8, 0x05, 0x79, 0x3C, 0x00},       PRE_NONE, 0},
    {"cam vis/fov call",  0x52CE71, K_WRAP,       H_VIS_BEFORE,       5, {0xE8, 0x1A, 0x79, 0x3C, 0x00},       PRE_NONE, 0},
    {"shader time 0",     0x7EBEAA, K_WRAP,       H_TIME_BEFORE,      5, {0xE8, 0xB1, 0x35, 0x04, 0x00},       PRE_NONE, 0},
    {"shader time 1",     0x7ECEB7, K_WRAP,       H_TIME_BEFORE,      5, {0xE8, 0xA4, 0x25, 0x04, 0x00},       PRE_NONE, 0},
    {"prepare skin",      0x897FD9, K_WRAP,       H_PREP_SKIN_BEFORE, 5, {0xE8, 0x92, 0xF1, 0xFF, 0xFF},       PRE_NONE, 0},
    {"prepare FP twin",   0x898016, K_WRAP,       H_PREP_TWIN_BEFORE, 5, {0xE8, 0x55, 0xF1, 0xFF, 0xFF},       PRE_NONE, 0},
    {"rigid call 0",     0x1056B28, K_WRAP,       H_RIGID_BEFORE,     5, {0xE8, 0x23, 0x73, 0x28, 0xFF},       PRE_NONE, 0},
    {"rigid call 1",     0x106E34D, K_WRAP,       H_RIGID_BEFORE,     5, {0xE8, 0xFE, 0xFA, 0x26, 0xFF},       PRE_NONE, 0},
    {"rigid blend",       0x2DDE84, K_MID,        H_RIGID_BLEND,      5, {0xC5, 0xF8, 0x28, 0x55, 0xC0},       PRE_POST_COPY, 0x2DDE89},
};

enum {
    INTERP_CORE_SITES = 19,
    INTERP_SKIN_SITES_END = 21,
    INTERP_RIGID_SITES_END = 24,
};
_Static_assert(INTERP_RIGID_SITES_END == sizeof k_sites / sizeof *k_sites, "k_sites partition mismatch");

// Build 56578: 0x7F2C39 loads &0x15D1548 (0.0333f) into hclClothInstance->m_userData ([r14+0x68])
// on the active branch, causing 0x84DFA0 (0x84E033..0x84E049) to overwrite job->m_timeStep back
// to 0.0333f on every MT cloth dispatch. Zeroing eax leaves m_userData NULL so job->m_timeStep is
// preserved while 0x7F2C50 (&0x15B5AA0 = 0.0f) continues freezing paused/inactive cloth instances.
enum { VA_CLOTH_MT_DT = 0x7F2C39 };
static const u8 k_cloth_mt_dt_orig[7]  = {0x48, 0x8D, 0x05, 0x08, 0xE9, 0xDD, 0x00};
static const u8 k_cloth_mt_dt_patch[7] = {0x31, 0xC0, 0x90, 0x90, 0x90, 0x90, 0x90};

// Build 56578: 0x7520A2 is the sole caller of world_controller_update (0x767E70) in F0.
static const InterpSite k_world_controller = {
    "world controller", 0x7520A2, K_CALL_SKIP, H_WORLD_CTRL, 5,
    {0xE8, 0xC9, 0x5D, 0x01, 0x00}, PRE_NONE, 0
};

static const InterpSite k_emitter = {
    "particle attachment", 0x868CB8, K_MID, H_EMITTER, 7,
    {0x0F, 0xB7, 0x85, 0x94, 0xFD, 0xFF, 0xFF}, PRE_POST_COPY, 0x868CBF
};

// Build 56578: deferred_lights_renderer (0x1063518) extracts each visible dynamic light
// once per (packet, slot) under the atomic bitmask at 0x1063643 by calling 0x860BC0 at its
// sole call site 0x1063699 (before publishing completion at 0x10636AC, before 0x7F50A0
// builds dynamic light shadow views at 0x10637A3, and before 0x7F5260 draws the light).
// Modes 3 and 4 write a 32-byte world-space Xform into slot_entry->extracted (+0x10).
// Mode 3 with callback bit 1 (0x860DA2) already projects FP weapon lights through the
// interpolated views and is left untouched.
static const InterpSite k_light_sites[] = {
    {"deferred light",    0x1063699, K_WRAP, H_LIGHT_BEFORE,  5, {0xE8, 0x22, 0xD5, 0x7F, 0xFF},             PRE_NONE, 0},
    {"deferred light FP", 0x860DA2,  K_MID,  H_LIGHT_FP_PROJ, 7, {0x41, 0x8B, 0x8F, 0x58, 0xFC, 0x01, 0x00}, PRE_POST_COPY, 0x860DA9},
};

// Build 56578: true 30 Hz decoupled Havok Cloth + dynamic VB interpolation.
// cloth_fn (0x7F24D0) runs every render packet while the character rig and collision capsules
// advance at 30 Hz. Gate transferMotion (0x7F2767) and the MT cloth worker (0x84D710) to 30 Hz
// sim ticks, and interpolate each type-4 hclBuffer (48 B/vert world-space pos/nrm/tan) by the
// packet's (tick, alpha) so cloth physics matches retail PS4 and tracks interpolated shoulders.
static const InterpSite k_cloth_interp_sites[] = {
    {"cloth begin",    0x7F24D0, K_ENTRY,     H_CLOTH_BEGIN,    6, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57}, PRE_NONE, 0},
    {"cloth transfer", 0x7F2767, K_CALL_SKIP, H_CLOTH_XFER,     5, {0xE8, 0x94, 0x06, 0x57, 0x00},       PRE_NONE, 0},
    {"cloth prestep",  0x84D84F, K_CALL_SKIP, H_CLOTH_PRESTEP,  5, {0xE8, 0x7C, 0x7E, 0x4A, 0x00},       PRE_NONE, 0},
    {"cloth operator", 0x84D8B3, K_CALL_SKIP, H_CLOTH_OP,       5, {0xE8, 0x98, 0x0E, 0x51, 0x00},       PRE_NONE, 0},
    {"cloth poststep", 0x84D923, K_CALL_SKIP, H_CLOTH_POSTSTEP, 5, {0xE8, 0xC8, 0x82, 0x4A, 0x00},       PRE_NONE, 0},
};

// Build 56578: SpeedTree::CWind::Gust (0x134B0) draws r = RandomFloat(0, dt) and tests
// dt * m_fGustFrequency * 0.01f > r at 0x1351D. Because dt cancels on both sides, gusts
// roll once per rendered frame (3.3x too often at 100 FPS) and negative dt flips the sign
// to ~99.9% gust probability. Replace the 8-byte `* 0.01f` at 0x13515 to scale by min(1, dt*30).
static const InterpSite k_wind_gust = {
    "SpeedTree wind gust", 0x13515, K_MID, H_WIND_GUST, 8,
    {0xC5, 0xF2, 0x59, 0x0D, 0x6B, 0xBD, 0x5F, 0x01}, PRE_NONE, 0x1351D
};

static const InterpSite k_pose_owner = {
    "skin pose owner", 0x89632A, K_MID, H_POSE_OWNER, 7,
    {0x48, 0x89, 0x8D, 0x40, 0xFF, 0xFF, 0xFF}, PRE_POST_COPY, 0x896331
};

// 0x814AA0 -> 0x834190 dispatches the UI scene override after the world
// camera has been built. Wrap only the successful view copy in 0xACD270.
static const InterpSite k_preview_copy = {
    "UI preview", 0xACD2A3, K_WRAP, H_PREVIEW_BEFORE, 5, {0xE8, 0x18, 0xD5, 0x7D, 0x00}, PRE_NONE, 0
};
// Build 56578: X6 uploads backdrop vertices at 0x7ED636 (call 0x833940) and binds/draws them
// at 0x80DA7F (call 0x833ae0) on the same render thread. Publishing the 2-slot buffer (0x834080)
// on X6 right before 0x833940 keeps producer and consumer strictly serialized on X6 so pipelined
// packets at high FPS can never overwrite an in-flight slot (0x8340c4..0x834103 zeroes handles to -1).
static const InterpSite k_layer_select = {
    "UI backdrop", 0x7ED636, K_WRAP, H_LAYER_BEFORE, 5, {0xE8, 0x05, 0x63, 0x04, 0x00}, PRE_NONE, 0
};
// Build 56578: 0x980885 is the sole call to 0xACD2F0 (c_cui_manager::update writing backdrop
// quads to VA_PREVIEW_SCENE in 3 non-atomic phases). Snapshot after it returns so X6 never reads
// torn positions/tints/textures, and serialize 0xACD210's empty-list clear with X6's publish.
static const InterpSite k_layer_write = {
    "UI backdrop write", 0x980885, K_WRAP, H_LAYER_WRITE_BEFORE, 5, {0xE8, 0x66, 0xCA, 0x14, 0x00}, PRE_NONE, 0
};
static const InterpSite k_layer_clear = {
    "UI backdrop clear", 0xACD210, K_WRAP, H_LAYER_CLEAR_BEFORE, 5, {0xE8, 0x6B, 0x6E, 0xD6, 0xFF}, PRE_NONE, 0
};
// Build 56578: observer_update (0x8EFAB0) computes the exact world-space 3rd-person orbit
// focus point ([rsp+0x120..0x128]) and focus distance ([rsp+0x12C]) at 0x8F0E2E..0x8F0E59,
// runs the camera obstruction raycast (0x8DF240) and writes final post-collision cam.pos
// (cam+0x46C) and pullback fraction (cam+0x458) before joining at 0x8F1935 (r13 = cam).
static const InterpSite k_obs_post = {
    "observer 3P pivot", 0x8F1935, K_MID, H_OBS_POST, 6, {0x41, 0xBF, 0xFF, 0xFF, 0xFF, 0xFF}, PRE_POST_COPY, 0x8F193B
};
// Build 56578: X4 CUI update job (0x806940, job table 0x19484C0) calls 0x8B6880(packet) at
// 0x80697E without waiting for X2 (0x8068B0 -> 0x7ECE80 -> H_X2_VIEW_BEFORE -> VA_MAIN_VIEW
// -> H_VIEW_FP late-latch -> 0x7E9580). While X2 sleeps in extract_begin() or updates views,
// 0x806940 races ahead and 0x98C5A0 copies stale pre-interpolation/pre-late-latch matrices
// from view->parent_view+0x10 into ctx+0x20 for all world-to-screen HUD widgets (0x8D35A0).
static const InterpSite k_cui_x4 = {
    "CUI X4 sync", 0x80697E, K_WRAP, H_CUI_X4_BEFORE, 5, {0xE8, 0xFD, 0xFE, 0x0A, 0x00}, PRE_NONE, 0
};
// Build 56578: c_cui_thud_indicator_panel (0xA68860 -> 0xA69880) copies each combatant's
// 30 Hz simulation 3D world position from the player HUD tracker (0x655B40+0x570+i*0xE0+0x20)
// to stack [rbp-0x1A0] (0xA69960..0xA6996E) and resolves the object handle at r14 (+0xAC) via
// 0x71F60 at 0xA69975 (eax = object_index). Blending the stack copy by the packet's (tick,
// alpha) keeps enemy health bars/nameplates locked to moving 3D enemies at render FPS.
static const InterpSite k_hud_enemy = {
    "HUD enemy pos", 0xA69975, K_WRAP, H_HUD_ENEMY_BEFORE, 5, {0xE8, 0xE6, 0x85, 0x60, 0xFF}, PRE_NONE, 0
};
#ifdef __linux__
// Build 56578. Late-extraction hooks, optional and independent of interpolation.
static const InterpSite k_flip_sites[] = {
    {"packet publish", 0x7EC4C3, K_WRAP, H_PACKET_NEW, 5, {0xE8, 0x78, 0xE6, 0xFF, 0xFF}, PRE_NONE, 0},
    {"world flip", 0x7EB4A6, K_WRAP, H_WORLD_FLIP, 5, {0xE8, 0xD5, 0x19, 0xFF, 0xFF}, PRE_NONE, 0},
    {"queue record", 0x7DD00C, K_MID, H_QUEUE_RECORD, 8,
     {0x48, 0x89, 0x84, 0xF2, 0xC8, 0x00, 0x00, 0x00}, PRE_POST_COPY, 0x7DD014},
};
static const InterpSite k_extract_sites[] = {
    {"X5 tail",   0x8069E6, K_ENTRY, H_X5_END, 7, {0x48, 0x89, 0xDE, 0x48, 0x83, 0xC4, 0x08}},
    {"X6 packet", 0x7ECE0B, K_ENTRY, H_X6,     6, {0x48, 0x89, 0xC3, 0x48, 0x85, 0xDB}},
    {"Y6 tail",   0x7EB536, K_ENTRY, H_Y6_END, 5, {0x48, 0x83, 0xC4, 0x08, 0x5B}},
};
// The gate's sleep import call and full predicate, including the label's RIP-relative address.
static const u8 gate_loop[] = {
    0xBF,0x2C,0x01,0,0, 0xE8,0xE6,0xE1,0xAC,0,
    0x49,0x8B,0x1E, 0x8B,0x83,0xBC,0,0,0, 0x48,0x8D,0x0D,0x66,0x76,0xF0,0x01,
    0x48,0x8B,0x49,0x20, 0x8B,0x09, 0x39,0xC1, 0x79,0x0C,
    0xE8,0x77,0xE6,0x91,0xFF, 0x84,0xC0, 0x75,0xDD, 0xEB,0xD1
};
static const InterpSite k_gate_sites[] = {
    {"queue head",   0x7DD1AD, K_ENTRY, H_DEQUEUE, 6, {0xFF, 0x80, 0xCC, 0x02, 0, 0}},
    {"submit ready", 0x7DD1F0, K_ENTRY, H_READY,   6, {0x41, 0x80, 0x7C, 0x24, 0x28, 0}},
};
#endif
static __thread int tl_preview_copy;
static float g_preview_scale;
static int g_interp_on;
static int g_late_latch_on;
static int g_late_latch_3p_on = 1;
static int g_wall_alpha_on = 1;
static int g_hud_proj_sync = 1;
static int g_serial_ok;
static int g_dir_exit_ok;
static int g_phase2_fp_ok;
static int g_wc_gate_ok;
static int g_cloth_interp_ok;
static int g_obs_pivot_ok;

// Counters (relaxed atomics, logged every 10 s)
static u64 c_frames, c_due[4], c_cam_blends, c_cam_snaps, c_cam_served, c_cam_late, c_cam_late_3p;
static u64 c_order[3], c_order_held;
static u64 c_skin_blends, c_skin_snaps, c_pose_misses, c_fp_calls, c_fp_blends, c_fp_snaps;
static u64 c_rigid_blends, c_rigid_snaps, c_emitter_samples, c_emitter_blends;
static u64 c_wc_runs, c_wc_skips;
static u64 c_light_blends, c_light_snaps;
static u64 c_hud_waits, c_hud_blends, c_hud_snaps;
static u64 c_cloth_steps, c_cloth_interps, c_cloth_snaps;
static u64 g_report_last_ns;
static int g_mouse_refresh;
static u64 c_mouse_checks, c_mouse_changed, c_mouse_fallback;
#ifdef __linux__
static int g_late_extract;
static u64 c_extract_waits, c_extract_ns, c_extract_ready;
static u64 c_extract_matched, c_extract_late, c_extract_holds, c_extract_hold_ns;
static u64 c_extract_skip_inactive, c_extract_skip_gate, c_extract_skip_lock;
static u64 c_extract_skip_x6, c_extract_skip_pkt, c_extract_skip_prod, c_extract_skip_hist;
#endif

static u64 now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * 1000000000ull + (u64)ts.tv_nsec;
}
static void cnt_add(u64* p, u64 n) { __atomic_fetch_add(p, n, __ATOMIC_RELAXED); }
static u64 cnt_take(u64* p) { return __atomic_exchange_n(p, 0, __ATOMIC_RELAXED); }

static u64 gptr_fast(u64 va, u64 span) {
    u64 p = 0;
    memcpy(&p, (const void*)(EB + va), 8);
    return p && d1_mem_valid(p, span) ? p : 0;
}

static float tick_h(u32* ticks_out) {
    u64 g = gptr_fast(VA_GAME_TIME_PTR, 0x10);
    float h = 1.0f / 30.0f;
    if (ticks_out) *ticks_out = 0;
    if (!g) return h;
    float v = 0;
    memcpy(&v, (const void*)(g + 8), 4);
    if (v > 0.001f && v < 0.1f) h = v;
    if (ticks_out) memcpy(ticks_out, (const void*)(g + 0x0C), 4);
    return h;
}

static int guest_paused(void) {
    u64 g = gptr_fast(VA_GAME_TIME_PTR, 0x04);
    u64 g2 = gptr_fast(VA_CONTROL_PTR, 0x0C);
    if (!g || !g2) return 0;
    return *(const volatile u8*)g != 0 && (*(const volatile u8*)g2 & 2) != 0;
}

static float kept_fraction(void) {
    u64 g2 = gptr_fast(VA_CONTROL_PTR, 0x0C);
    if (!g2) return 0.0f;
    float f = 0.0f;
    memcpy(&f, (const void*)(g2 + 8), 4);
    if (!(f >= 0.0f)) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return f;
}

// Build 56578 (0x5919B0..0x591B80): *VA_CONTROL_PTR + 0x04 holds float time_scale
// (multiplied into frame dt at 0x5919C3, getter at 0x591B60).
static float sim_time_scale(void) {
    u64 g2 = gptr_fast(VA_CONTROL_PTR, 0x0C);
    if (!g2) return 1.0f;
    float s = 1.0f;
    memcpy(&s, (const void*)(g2 + 4), 4);
    if (!isfinite(s) || s < 0.0f) return 0.0f;
    if (s > 4.0f) return 4.0f;
    return s;
}

static const u8* frame_record(void) {
    s32 idx = 0;
    memcpy(&idx, (const void*)(EB + VA_FRAME_RECORD + 0x70), 4);
    return (const u8*)(EB + VA_FRAME_RECORD + (u64)(idx & 1) * 0x38);
}

static int frame_serial(u32* out) {
    if (!g_serial_ok) return 0;
    u64 p = gptr_fast(VA_FRAME_SERIAL_PTR, 1);
    if (!p) return 0;
    *out = *(const volatile u8*)p;
    return 1;
}

static void set_xmm0(float* x, float v) {
    memset(x, 0, 32);
    x[0] = v;
}

static void maybe_report(u64 now) {
    u64 last = __atomic_load_n(&g_report_last_ns, __ATOMIC_RELAXED);
    if (!last) { __atomic_store_n(&g_report_last_ns, now, __ATOMIC_RELAXED); return; }
    if (now - last < 10000000000ull) return;
    if (!__atomic_compare_exchange_n(&g_report_last_ns, &last, now, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) return;
    u64 fr = cnt_take(&c_frames);
    if (!fr) return;
    u64 d0 = cnt_take(&c_due[0]), d1 = cnt_take(&c_due[1]), d2 = cnt_take(&c_due[2]), d3 = cnt_take(&c_due[3]);
    u64 cb = cnt_take(&c_cam_blends), cs = cnt_take(&c_cam_snaps), cv = cnt_take(&c_cam_served);
    u64 cl = cnt_take(&c_cam_late), cl3 = cnt_take(&c_cam_late_3p);
    u64 o0 = cnt_take(&c_order[0]), o1 = cnt_take(&c_order[1]), o2 = cnt_take(&c_order[2]), oh = cnt_take(&c_order_held);
    u64 sb = cnt_take(&c_skin_blends), ss = cnt_take(&c_skin_snaps);
    u64 fc = cnt_take(&c_fp_calls), fb = cnt_take(&c_fp_blends), fs = cnt_take(&c_fp_snaps);
    u64 rb = cnt_take(&c_rigid_blends), rs = cnt_take(&c_rigid_snaps);
    u64 lb = cnt_take(&c_light_blends), ls = cnt_take(&c_light_snaps);
    u64 hw = cnt_take(&c_hud_waits), hb = cnt_take(&c_hud_blends), hs = cnt_take(&c_hud_snaps);
    u64 cl_s = cnt_take(&c_cloth_steps), cl_i = cnt_take(&c_cloth_interps), cl_n = cnt_take(&c_cloth_snaps);
    u64 wr = cnt_take(&c_wc_runs), ws = cnt_take(&c_wc_skips);
    d1_log("[interp] %.1f s: %lu frames (due 0/1/2/3+: %lu/%lu/%lu/%lu) | cam %lu blends %lu served %lu late (%lu 3P) %lu snaps (order %lu/%lu/%lu held %lu) | skin %lu/%lu fp %lu/%lu/%lu rigid %lu/%lu light %lu/%lu | hud %lu/%lu/%lu | cloth %lu/%lu/%lu | pose misses %lu | moving emitter blends %lu/%lu samples | wc %lu/%lu",
           (double)(now - last) * 1e-9, (unsigned long)fr, (unsigned long)d0, (unsigned long)d1, (unsigned long)d2,
           (unsigned long)d3, (unsigned long)cb, (unsigned long)cv, (unsigned long)cl, (unsigned long)cl3,
           (unsigned long)cs, (unsigned long)o0,
           (unsigned long)o1, (unsigned long)o2, (unsigned long)oh, (unsigned long)sb, (unsigned long)ss,
           (unsigned long)fc, (unsigned long)fb, (unsigned long)fs, (unsigned long)rb, (unsigned long)rs,
           (unsigned long)lb, (unsigned long)ls,
           (unsigned long)hw, (unsigned long)hb, (unsigned long)hs,
           (unsigned long)cl_s, (unsigned long)cl_i, (unsigned long)cl_n,
           (unsigned long)cnt_take(&c_pose_misses),
           (unsigned long)cnt_take(&c_emitter_blends), (unsigned long)cnt_take(&c_emitter_samples),
           (unsigned long)wr, (unsigned long)(wr + ws));
    if (g_mouse_refresh) {
        u64 checks = cnt_take(&c_mouse_checks);
        u64 changed = cnt_take(&c_mouse_changed);
        u64 fallback = cnt_take(&c_mouse_fallback);
        if (checks)
            d1_log("[mouse-refresh] %lu/%lu capped view predictions changed, %lu fell back to initial sample",
                   (unsigned long)changed, (unsigned long)checks, (unsigned long)fallback);
    }
#ifdef __linux__
    if (g_late_extract) {
        u64 waits = cnt_take(&c_extract_waits), ns = cnt_take(&c_extract_ns);
        d1_log("[extract] %lu/%lu views deferred, %.3f ms mean per wait, %lu woke on prior ready",
               (unsigned long)waits, (unsigned long)fr, waits ? ns / 1e6 / waits : 0.0,
               (unsigned long)cnt_take(&c_extract_ready));
        if (g_late_extract == 2) {
            u64 holds = cnt_take(&c_extract_holds), hold_ns = cnt_take(&c_extract_hold_ns);
            d1_log("[extract] %lu matched next counter, %lu held after ready (%.3f ms mean), %lu used reserve",
                   (unsigned long)cnt_take(&c_extract_matched), (unsigned long)holds,
                   holds ? hold_ns / 1e6 / holds : 0.0, (unsigned long)cnt_take(&c_extract_late));
            u64 si = cnt_take(&c_extract_skip_inactive), sg = cnt_take(&c_extract_skip_gate);
            u64 sl = cnt_take(&c_extract_skip_lock), sx = cnt_take(&c_extract_skip_x6);
            u64 sp = cnt_take(&c_extract_skip_pkt), sr = cnt_take(&c_extract_skip_prod);
            u64 sh = cnt_take(&c_extract_skip_hist);
            if (si || sg || sl || sx || sp || sr || sh)
                d1_log("[extract] skips: inactive=%lu in_gate=%lu lock=%lu x6=%lu pkt=%lu prod=%lu hist=%lu",
                       (unsigned long)si, (unsigned long)sg, (unsigned long)sl, (unsigned long)sx,
                       (unsigned long)sp, (unsigned long)sr, (unsigned long)sh);
        }
    }
#endif
}

// ------------------------------------------------------------------------------------------
// Math helpers (quaternion nlerp + vector lerp)
typedef struct {
    float q[4];   // unit quaternion (x, y, z, w)
    float ps[4];  // position (x, y, z) + uniform scale (w)
} Xform;

static int xform_finite(const Xform* xf) {
    for (int i = 0; i < 4; i++)
        if (!isfinite(xf->q[i]) || !isfinite(xf->ps[i])) return 0;
    return 1;
}

static void nlerp_quat(const float a[4], const float b[4], float t, float out[4]) {
    float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    float s = dot < 0.0f ? -1.0f : 1.0f;
    float x = a[0] + (b[0] * s - a[0]) * t;
    float y = a[1] + (b[1] * s - a[1]) * t;
    float z = a[2] + (b[2] * s - a[2]) * t;
    float w = a[3] + (b[3] * s - a[3]) * t;
    float l2 = x * x + y * y + z * z + w * w;
    if (l2 > 1e-12f) {
        float inv = 1.0f / sqrtf(l2);
        out[0] = x * inv; out[1] = y * inv; out[2] = z * inv; out[3] = w * inv;
    } else {
        memcpy(out, b, 16);
    }
}

static void blend_xform(const Xform* a, const Xform* b, float t, Xform* out) {
    nlerp_quat(a->q, b->q, t, out->q);
    for (int i = 0; i < 4; i++) out->ps[i] = a->ps[i] + (b->ps[i] - a->ps[i]) * t;
}

static int pos_jumped(const float a[3], const float b[3], u32 span, float limit_per_tick) {
    float s = (float)(span ? span : 1);
    float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
    float lim = limit_per_tick * s;
    return dx * dx + dy * dy + dz * dz > lim * lim;
}

static void spin_lock(u8* lk) {
    while (__atomic_exchange_n(lk, 1, __ATOMIC_ACQUIRE)) {
        __builtin_ia32_pause();
    }
}
static void spin_unlock(u8* lk) { __atomic_store_n(lk, 0, __ATOMIC_RELEASE); }

// ------------------------------------------------------------------------------------------
// Wall-clock synchronized, monotonic interpolation alpha.
// Anchored on 30 Hz director tick publication and evaluated AFTER extract_begin() wakes up,
// so camera, skinned/FP/cloth, shader time, and rigid objects all consume the same
// monotonic post-sleep phase (in lockstep with post-sleep mouse late-latch).
typedef struct {
    int have_anchor;
    int valid;
    u32 anchor_tick;
    double anchor_frac;
    u64 anchor_ns;
    double phase_lag_ns;
    u32 last_tick;
    double last_cont;
    u64 last_ns;
} WallAlphaState;

static u8 g_wall_alpha_lock;
static WallAlphaState g_wall_alpha;
static __thread u64 tl_extract_wait_ns;
// Packed coherent view phase published by on_view_before() for worker threads (rigid_alpha):
// high 32 bits = sim_tick, low 32 bits = float bits of pkt_alpha.
// g_view_phase_valid gates first-frame publication.
static _Atomic u64 g_view_phase_packed;
static _Atomic int g_view_phase_valid;
static __thread float tl_view_alpha;
static __thread int tl_view_alpha_valid;

static u64 pack_view_phase(u32 tick, float alpha) {
    u32 ab = 0;
    memcpy(&ab, &alpha, 4);
    return ((u64)tick << 32) | (u64)ab;
}

static int load_view_phase(u32 cur_tick, u32* tick_out, float* alpha_out) {
    if (!atomic_load_explicit(&g_view_phase_valid, memory_order_acquire)) return 0;
    u64 packed = atomic_load_explicit(&g_view_phase_packed, memory_order_acquire);
    u32 t = (u32)(packed >> 32);
    s32 d = (s32)(cur_tick - t);
    if (d < -1 || d > 1) return 0;
    u32 ab = (u32)packed;
    float a = 1.0f;
    memcpy(&a, &ab, 4);
    if (!isfinite(a) || a < 0.0f || a > 1.0f) return 0;
    if (tick_out) *tick_out = t;
    if (alpha_out) *alpha_out = a;
    return 1;
}

static void wall_alpha_anchor(WallAlphaState* st, u32 tick, float frac, u64 now) {
    if (!(frac >= 0.0f)) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    st->have_anchor = 1;
    st->anchor_tick = tick;
    st->anchor_frac = (double)frac;
    st->anchor_ns = now;
}

// Track a slow EWMA of extract_begin()'s post-Game:Main sleep duration so wall_alpha_eval()
// subtracts the steady-state pipeline phase offset instead of running +5..9 ms ahead of
// Game:Main's 30 Hz tick publication and clamping early to 1.0 before the next tick arrives.
static void wall_alpha_note_wait(WallAlphaState* st, u64 wait_ns, float h) {
    if (!(h > 0.001f && h < 0.1f)) h = 1.0f / 30.0f;
    double max_lag = (double)h * 0.75e9;
    double w = (double)wait_ns;
    if (w > max_lag) w = max_lag;
    if (st->phase_lag_ns <= 0.0) {
        st->phase_lag_ns = w;
    } else {
        st->phase_lag_ns += (w - st->phase_lag_ns) * 0.0625;
        if (wait_ns == 0 && st->phase_lag_ns < 100000.0) st->phase_lag_ns = 0.0;
    }
    if (st->phase_lag_ns < 0.0) st->phase_lag_ns = 0.0;
    if (st->phase_lag_ns > max_lag) st->phase_lag_ns = max_lag;
}

static float wall_alpha_eval(WallAlphaState* st, u32 ticks_now, float h, float time_scale,
                             float raw_kf, int paused, int stalled, int has_last, u64 now) {
    if (!(h > 0.001f && h < 0.1f)) h = 1.0f / 30.0f;
    if (!(raw_kf >= 0.0f)) raw_kf = 0.0f;
    if (raw_kf > 1.0f) raw_kf = 1.0f;
    if (!isfinite(time_scale) || time_scale < 0.0f) time_scale = 0.0f;
    if (time_scale > 4.0f) time_scale = 4.0f;
    if (stalled || !has_last) {
        st->valid = 0;
        return 1.0f;
    }
    if (paused || time_scale <= 0.0f) {
        double frozen = st->valid ? st->last_cont : ((double)ticks_now + (double)raw_kf);
        double a = frozen - (double)ticks_now;
        if (a < 0.0) a = 0.0;
        if (a > 1.0) a = 1.0;
        st->valid = 1;
        st->last_tick = ticks_now;
        st->last_cont = (double)ticks_now + a;
        st->last_ns = now;
        return (float)a;
    }

    double raw = (double)ticks_now + (double)raw_kf;
    double cont = raw;
    int used_anchor = 0;
    if (st->have_anchor && now >= st->anchor_ns && (now - st->anchor_ns) < 250000000ull) {
        s32 dt_anc = (s32)(ticks_now - st->anchor_tick);
        if (dt_anc >= -1 && dt_anc <= 2) {
            double adj_ns = (double)(now - st->anchor_ns) - st->phase_lag_ns;
            double elapsed_ticks = adj_ns * 1e-9 * (double)time_scale / (double)h;
            if (elapsed_ticks < -1.0) elapsed_ticks = -1.0;
            if (elapsed_ticks > 2.5) elapsed_ticks = 2.5;
            cont = (double)st->anchor_tick + st->anchor_frac + elapsed_ticks;
            used_anchor = 1;
        }
    }

    if (st->valid) {
        s32 dtick = (s32)(ticks_now - st->last_tick);
        if (dtick >= -1 && dtick <= 4) {
            double wall_ticks = 0.0;
            if (now > st->last_ns) {
                wall_ticks = (double)(now - st->last_ns) * 1e-9 * (double)time_scale / (double)h;
                if (wall_ticks > 2.0) wall_ticks = 2.0;
            }
            if (!used_anchor && dtick > 0 && cont > st->last_cont + wall_ticks + 0.50 && wall_ticks < 0.75) {
                // sim_tick bumped before kept_fraction wrapped: advance smoothly by wall time.
                double est = st->last_cont + wall_ticks;
                if (est < (double)ticks_now) est = (double)ticks_now;
                if (est > (double)ticks_now + 0.999) est = (double)ticks_now + 0.999;
                cont = est > st->last_cont ? est : st->last_cont;
            } else if (cont < st->last_cont) {
                // Never step backwards across a tick boundary or stale kept_fraction wrap.
                double cap = (double)ticks_now + 1.0;
                double est = st->last_cont + (wall_ticks < 0.5 ? wall_ticks : 0.5);
                cont = est < cap ? est : cap;
                if (cont < st->last_cont) cont = st->last_cont;
            }
        }
    }

    double a = cont - (double)ticks_now;
    if (a < 0.0) a = 0.0;
    if (a > 1.0) a = 1.0;
    st->valid = 1;
    st->last_tick = ticks_now;
    st->last_cont = (double)ticks_now + a;
    st->last_ns = now;
    return (float)a;
}

// ------------------------------------------------------------------------------------------
// Phase 0: Camera director tick gating + F0/F11 publication
static u64 g_dir_last_wall_ns, g_tick_advance_ns;
static u32 g_dir_last_tick;
static int g_dir_seen;
static u32 g_dir_snap_count, g_dir_stalled;
static int g_cam_vis_clear_pending;
static u64 g_dir_pub;
enum { PUB_MASK = 0xFFFFFFu };
static struct { int pending, snap; u32 span, tick; } g_dir_run;

static u32 pub_total(u64 p) { return (u32)p & PUB_MASK; }
static u32 pub_tick(u64 p) { return (u32)(p >> 24) & PUB_MASK; }
static int pub_serial(u64 p, u32* serial) { *serial = (u32)(p >> 48) & 0xFFu; return (int)(p >> 56) & 1; }
static int pub_any(u64 p) { return (int)(p >> 57) & 1; }
static s32 diff24(u32 a, u32 b) {
    u32 d = (a - b) & PUB_MASK;
    return (d & 0x800000u) ? (s32)d - 0x1000000 : (s32)d;
}

static void publish_dir_run(void) {
    if (!g_dir_run.pending) return;
    g_dir_run.pending = 0;
    u32 serial = 0;
    int have_serial = frame_serial(&serial);
    if (g_dir_run.snap) __atomic_add_fetch(&g_dir_snap_count, 1, __ATOMIC_RELAXED);
    u64 old = __atomic_load_n(&g_dir_pub, __ATOMIC_RELAXED);
    u64 p = (u64)((pub_total(old) + g_dir_run.span) & PUB_MASK) |
            ((u64)(g_dir_run.tick & PUB_MASK) << 24) |
            ((u64)(serial & 0xFFu) << 48) |
            ((u64)(have_serial != 0) << 56) |
            ((u64)1 << 57);
    __atomic_store_n(&g_dir_pub, p, __ATOMIC_RELEASE);
    u64 now = now_ns();
    float kf = d1_module_by_addr(EB + VA_CONTROL_PTR) ? kept_fraction() : 0.0f;
    spin_lock(&g_wall_alpha_lock);
    wall_alpha_anchor(&g_wall_alpha, g_dir_run.tick, kf, now);
    spin_unlock(&g_wall_alpha_lock);
}

static void queue_dir_run(u32 span, int snap, u32 tick) {
    if (g_dir_run.pending) { span += g_dir_run.span; snap |= g_dir_run.snap; }
    g_dir_run.pending = 1;
    g_dir_run.span = span;
    g_dir_run.snap = snap;
    g_dir_run.tick = tick;
    if (!g_dir_exit_ok) publish_dir_run();
}

static u64 clamp_wall_gap(u64 gap) {
    if (gap < 500000ull) return 500000ull;
    if (gap > 100000000ull) return 100000000ull;
    return gap;
}

// Deferred per-frame clear of cam+0x550..0x768 (stock 0x8EF570 called at 0x74D3D4).
// Running 0x8EF570 on zero-tick frames where 0x8EFAB0 is skipped leaves cam+0x554 == 0,
// which forces 0x8F4790 into third-person mode ([MAIN_VIEW+0x100] = 1), drops rec->twin,
// and un-hides the local player's third-person torso/cloak in front of the FP camera.
static void flush_cam_vis_clear(void) {
    if (!__atomic_exchange_n(&g_cam_vis_clear_pending, 0, __ATOMIC_ACQ_REL)) return;
    u64 cam = gptr_fast(VA_CAMERA_PTR, CAM_VIS_OFF + CAM_VIS_LEN);
    if (cam) memset((void*)(cam + CAM_VIS_OFF), 0, CAM_VIS_LEN);
}

static __thread int tl_dir_dt_override;
static __thread float tl_dir_dt;

static int on_director_step(u32 ticks, float h, int paused, u64 now) {
    tl_dir_dt_override = 0;
    if (!g_dir_seen) {
        g_dir_seen = 1;
        g_dir_last_tick = ticks;
        g_dir_last_wall_ns = g_tick_advance_ns = now;
        queue_dir_run(1, 1, ticks);
        return 0;
    }
    s32 delta = (s32)(ticks - g_dir_last_tick);
    if (delta == 0) {
        u64 stall_after = (u64)(3.0 * (double)h * 1e9);
        if (!paused && now - g_tick_advance_ns < stall_after) return 1;  // skip on zero-tick frame; keep cam+0x550..0x768 intact
        u64 gap = clamp_wall_gap(now - g_dir_last_wall_ns);
        g_dir_last_wall_ns = now;
        __atomic_store_n(&g_dir_stalled, 1, __ATOMIC_RELEASE);
        tl_dir_dt = (float)((double)gap * 1e-9);
        tl_dir_dt_override = 1;
        return 0;
    }
    g_tick_advance_ns = now;
    __atomic_store_n(&g_dir_stalled, 0, __ATOMIC_RELEASE);
    u32 span = (u32)delta;
    int snap = 0;
    if (delta < 0 || delta > 2) { span = 1; snap = 1; }
    g_dir_last_tick = ticks;
    g_dir_last_wall_ns = now;
    tl_dir_dt = h * (float)span;
    tl_dir_dt_override = 1;
    queue_dir_run(span, snap, ticks);
    return 0;
}

static int on_director(void) {
    d1_tele_tick();
    u32 ticks = 0;
    float h = tick_h(&ticks);
    u64 now = now_ns();
    maybe_report(now);
    tl_dir_dt_override = 0;
    if (!gptr_fast(VA_GAME_TIME_PTR, 0x10)) { flush_cam_vis_clear(); return 0; }
    if (on_director_step(ticks, h, guest_paused(), now)) return 1;
    flush_cam_vis_clear();
    return 0;
}

// 56578: 0x4CCA5B calls get_h() and 0x4CCA60 stores xmm0 to [rbp-0x44] before
// passing the same dt to both director_update (0x8E3290) and observer_update (0x8EFAB0).
static void on_director_dt(float* x) {
    if (!tl_dir_dt_override) return;
    tl_dir_dt_override = 0;
    set_xmm0(x, tl_dir_dt);
}

// ------------------------------------------------------------------------------------------
// Phase 0: world_controller_update (0x767E70, sole caller 0x7520A2 in F0) tick gating.
// Stock F0 runs world_controller_update unconditionally before the 0x74CD67 simulation gate,
// so at >30 FPS its tick-counted transition/spaceflight timers and state machines advance on
// zero-tick render frames while 0x302C80 (sim queue) and 0x4E3370 (cinematics) only step on
// REC_TICK != 0 && REC_SHARE > 0. Gate 0x767E70 1:1 with that predicate, with a 30 Hz
// wall-time fallback when the simulation clock is inactive/paused (bootflow/transitions).
static u64 g_wc_last_tick_ns, g_wc_last_run_ns;
static int g_wc_seen;

static int on_world_controller_step(int sim_tick, float h, u64 now) {
    if (!(h > 0.0f) || h > 0.1f) h = 1.0f / 30.0f;
    u64 period_ns = (u64)((double)h * 1e9);
    if (sim_tick) {
        g_wc_seen = 1;
        g_wc_last_tick_ns = g_wc_last_run_ns = now;
        cnt_add(&c_wc_runs, 1);
        return 0;
    }
    if (!g_wc_seen) {
        g_wc_seen = 1;
        g_wc_last_run_ns = now;
        cnt_add(&c_wc_runs, 1);
        return 0;
    }
    if (g_wc_last_tick_ns && now >= g_wc_last_tick_ns &&
        now - g_wc_last_tick_ns < 2 * period_ns) {
        cnt_add(&c_wc_skips, 1);
        return 1;
    }
    if (now >= g_wc_last_run_ns && now - g_wc_last_run_ns < period_ns) {
        cnt_add(&c_wc_skips, 1);
        return 1;
    }
    g_wc_last_run_ns = now;
    cnt_add(&c_wc_runs, 1);
    return 0;
}

static int on_world_controller(void) {
    const u8* rec = frame_record();
    float share = 0.0f;
    memcpy(&share, rec + REC_SHARE, 4);
    int sim_tick = rec[REC_TICK] != 0 && share > 0.0f;
    return on_world_controller_step(sim_tick, tick_h(NULL), now_ns());
}

// ------------------------------------------------------------------------------------------
// Phase 0: UI millisecond clock + Cloth frame-share stash
static float g_ui_frac[2];
static void on_ui_clock(InterpRegs* r, float* x, int path) {
    float v = x[0] * 1000.0f + g_ui_frac[path];
    s32 ms = 0;
    if (fabsf(v) < 1e9f) {
        ms = (s32)v;
        g_ui_frac[path] = v - (float)ms;
    } else {
        g_ui_frac[path] = 0.0f;
    }
    r->rax = (u64)(u32)ms;
}

// The FP root is an offset from the eye expressed in world axes. Its bones
// are already local. Keep both orientations with the extract that produced them.
typedef struct { float inv_live[4], view[4]; } FpFrame;

// Per-packet frame timing stash: binds each render packet (r->rdi in on_view_before) to its
// simulation tick count and interpolation alpha so pipelined prepare and cloth jobs always
// blend on the exact same (tick, alpha) as the camera that built the packet.
typedef struct {
    u64 packet;
    u32 accepted_bits, share_bits;
    u32 tick_now;
    u32 alpha_bits;
    u32 fp_bits[sizeof(FpFrame) / sizeof(u32)];
} PktStash;
enum { PKT_HISTORY = 16 };
static PktStash g_pkt_stash[PKT_HISTORY];
// Separate from timing so the cloth and camera paths stay cache-local. Tag each
// owner with its packet serial rather than clearing MAX_SLOTS entries per frame.
static u64 g_pose_owners[PKT_HISTORY][MAX_SLOTS];
static u32 g_pkt_next;

static void pkt_stash_put(u64 packet, const u8* rec, u32 tick_now, float alpha, const FpFrame* fp) {
    u32 i = __atomic_fetch_add(&g_pkt_next, 1, __ATOMIC_RELAXED) % PKT_HISTORY;
    PktStash* s = &g_pkt_stash[i];
    u32 acc_bits = 0, share_bits = 0, alpha_bits = 0;
    memcpy(&acc_bits, rec + REC_ACCEPTED, 4);
    memcpy(&share_bits, rec + REC_SHARE, 4);
    memcpy(&alpha_bits, &alpha, 4);
    __atomic_store_n(&s->packet, 0ull, __ATOMIC_RELAXED);
    __atomic_store_n(&s->accepted_bits, acc_bits, __ATOMIC_RELAXED);
    __atomic_store_n(&s->share_bits, share_bits, __ATOMIC_RELAXED);
    __atomic_store_n(&s->tick_now, tick_now, __ATOMIC_RELAXED);
    __atomic_store_n(&s->alpha_bits, alpha_bits, __ATOMIC_RELAXED);
    for (unsigned j = 0; j < sizeof(*fp) / sizeof(u32); ++j) {
        u32 bits;
        memcpy(&bits, (const u8*)fp + j * sizeof bits, sizeof bits);
        __atomic_store_n(&s->fp_bits[j], bits, __ATOMIC_RELAXED);
    }
    __atomic_store_n(&s->packet, packet, __ATOMIC_RELEASE);
}

static int packet_serial(u64 packet, u32* serial) {
    if (!packet) return 0;
    u32 next = __atomic_load_n(&g_pkt_next, __ATOMIC_RELAXED);
    for (u32 k = 0; k < PKT_HISTORY; k++) {
        u32 seq = next - k;
        const PktStash* s = &g_pkt_stash[(seq - 1) % PKT_HISTORY];
        if (__atomic_load_n(&s->packet, __ATOMIC_ACQUIRE) == packet) {
            *serial = seq;
            return 1;
        }
    }
    return 0;
}

// Build 56578: 0x896214 elects one mesh per packet/pose. At 0x89632A
// r14 is still the packet and ecx is the full component +0x68 handle.
// 0x893CB4 -> 0x2D7970 derives the accessor slot from its low 13 bits.
// The mesh elected later at prepare can differ even within one simulation tick.
static void on_pose_owner(const InterpRegs* r) {
    u32 owner = (u32)r->rcx, seq;
    if (owner == UINT32_MAX || !packet_serial(r->r14, &seq)) return;
    u32 slot = owner & (MAX_SLOTS - 1u);
    u64* entry = &g_pose_owners[(seq - 1) % PKT_HISTORY][slot];
    __atomic_store_n(entry, ((u64)seq << 32) | owner, __ATOMIC_RELEASE);
}

typedef struct { u32 owner, tick; float alpha; } PoseSample;

static int pose_sample(u64 packet, u32 slot, PoseSample* out, FpFrame* fp) {
    u32 seq;
    if (slot >= MAX_SLOTS || !packet_serial(packet, &seq)) return 0;
    u32 i = (seq - 1) % PKT_HISTORY;
    const PktStash* s = &g_pkt_stash[i];
    u64 tag = __atomic_load_n(&g_pose_owners[i][slot], __ATOMIC_ACQUIRE);
    if (!tag || (u32)(tag >> 32) != seq) return 0;
    out->owner = (u32)tag;
    out->tick = __atomic_load_n(&s->tick_now, __ATOMIC_RELAXED);
    u32 ab = __atomic_load_n(&s->alpha_bits, __ATOMIC_RELAXED);
    memcpy(&out->alpha, &ab, 4);
    if (fp) {
        for (unsigned j = 0; j < sizeof(*fp) / sizeof(u32); ++j) {
            u32 bits = __atomic_load_n(&s->fp_bits[j], __ATOMIC_RELAXED);
            memcpy((u8*)fp + j * sizeof bits, &bits, sizeof bits);
        }
    }
    return __atomic_load_n(&s->packet, __ATOMIC_ACQUIRE) == packet;
}

// Build 56578: true 30 Hz decoupled Havok Cloth + dynamic GPU VB interpolation.
// cloth_fn (0x7F24D0) -> MT workers (0x84D710) -> cloth_finish (0x7F3290) is strictly serialized
// per packet by the single global dynamic VB map (0x848FA0 -> 0x270A368). On 30 Hz sim ticks we
// step Havok Cloth once with dt = span * h (matching retail PS4), snapshot every type-4 hclBuffer
// (48 B/vert: world-space float4 pos, normal, tangent), and blend (prev, cur) by the packet's
// (tick, alpha). On due == 0 render frames we skip transferMotion + Havok operators completely
// and stream the interpolated vertices directly into the newly allocated VB slice.
enum {
    CLOTH_MAX_BUFS   = 256,
    CLOTH_MAX_VERTS  = 16384,
    CLOTH_VERT_BYTES = 48,
    CLOTH_VERT_FLTS  = 12,
    CLOTH_POOL_MAX   = 64 << 20,  // bytes of vertex copies; an instance that finds no room steps every frame
    CLOTH_OK         = 1024,
};

typedef struct {
    u32 tick_now;
    float alpha;
    float step_dt;
    float share;  // main's time share of this packet, for an instance that steps every frame
    u8 should_step;
    u8 blend_ok;
    u8 snap_all;
    u32 frame_seq;
} ClothFrameState;

typedef struct {
    u8 lock;
    u8 valid;
    u8 quarantine;
    u64 buf_key;
    u64 inst_key;
    u32 last_tick;
    u32 prev_tick;
    u32 last_used_seq;
    u32 count;
    u32 cap;
    float* prev_vb;
    float* cur_vb;
} ClothBufSlot;

typedef struct {
    u64 buf;
    u64 data;
    u32 count;
} ClothBufDesc;

static ClothFrameState g_cloth_frame;
static int g_cloth_seen;
static u32 g_cloth_last_tick;
static u32 g_cloth_frame_seq;
static u8 g_cloth_pool_lock;
static ClothBufSlot g_cloth_slots[CLOTH_MAX_BUFS];
static __thread int tl_cloth_skip;
static size_t g_cloth_bytes;
// Instances whose last step was captured whole. Only these may miss a transfer or a step: any other (new, no type-4
// buffer, a layout not read, no room) runs as on main. An entry taken over by another instance only means that.
static u64 g_cloth_ok[CLOTH_OK];
static u64* cloth_ok_at(u64 inst) { return &g_cloth_ok[(inst * 0x9E3779B97F4A7C15ull) >> 54]; }
static int cloth_ok(u64 inst) { return inst && __atomic_load_n(cloth_ok_at(inst), __ATOMIC_ACQUIRE) == inst; }

static void cloth_spin_lock(u8* lk) {
    while (__atomic_exchange_n(lk, 1, __ATOMIC_ACQUIRE)) __builtin_ia32_pause();
}
static void cloth_spin_unlock(u8* lk) { __atomic_store_n(lk, 0, __ATOMIC_RELEASE); }

static ClothFrameState cloth_frame_decide(u32 tick_now, float alpha, float h, float pkt_dt,
                                          int stalled, int* seen, u32* last_tick) {
    if (!(h > 0.0f) || h > 0.1f) h = 1.0f / 30.0f;
    if (!(pkt_dt >= 0.0f)) pkt_dt = 0.0f;
    if (pkt_dt > 0.1f) pkt_dt = 0.1f;
    if (!(alpha >= 0.0f)) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    ClothFrameState st = {.tick_now = tick_now, .alpha = alpha};
    if (stalled) {
        *seen = 0;
        st.should_step = 1;
        st.step_dt = pkt_dt;
        st.blend_ok = 0;
        st.snap_all = 1;
        return st;
    }
    if (!*seen) {
        *seen = 1;
        *last_tick = tick_now;
        st.should_step = 1;
        st.step_dt = h;
        st.blend_ok = 0;
        st.snap_all = 1;
        return st;
    }
    s32 dtick = (s32)(tick_now - *last_tick);
    if (dtick == 0) {
        st.should_step = 0;
        st.step_dt = h;  // fallback dt if a brand-new instance needs its initial step on due == 0
        st.blend_ok = 1;
        st.snap_all = 0;
        return st;
    }
    int jumped = (dtick < 0 || dtick > 3);
    u32 span = jumped ? 1u : (u32)dtick;
    float dt = h * (float)span;
    if (dt > 0.1f) dt = 0.1f;
    *last_tick = tick_now;
    st.should_step = 1;
    st.step_dt = dt;
    st.blend_ok = jumped ? 0 : 1;
    st.snap_all = jumped ? 1 : 0;
    return st;
}

static void cloth_blend_verts(float* dst, const float* a, const float* b, u32 count, float t) {
    float s = 1.0f - t;
    for (u32 i = 0; i < count; i++, dst += CLOTH_VERT_FLTS, a += CLOTH_VERT_FLTS, b += CLOTH_VERT_FLTS) {
        dst[0] = a[0] * s + b[0] * t;
        dst[1] = a[1] * s + b[1] * t;
        dst[2] = a[2] * s + b[2] * t;
        dst[3] = b[3];

        float nx = a[4] * s + b[4] * t;
        float ny = a[5] * s + b[5] * t;
        float nz = a[6] * s + b[6] * t;
        float n2 = nx * nx + ny * ny + nz * nz;
        if (n2 > 1e-12f) {
            float inv = 1.0f / sqrtf(n2);
            nx *= inv; ny *= inv; nz *= inv;
        } else {
            nx = b[4]; ny = b[5]; nz = b[6];
        }
        dst[4] = nx; dst[5] = ny; dst[6] = nz; dst[7] = b[7];

        float tx = a[8] * s + b[8] * t;
        float ty = a[9] * s + b[9] * t;
        float tz = a[10] * s + b[10] * t;
        float t2 = tx * tx + ty * ty + tz * tz;
        if (t2 > 1e-12f) {
            float inv = 1.0f / sqrtf(t2);
            tx *= inv; ty *= inv; tz *= inv;
        } else {
            tx = b[8]; ty = b[9]; tz = b[10];
        }
        dst[8] = tx; dst[9] = ty; dst[10] = tz; dst[11] = b[11];
    }
}

static int cloth_pos_jumped(const float* a, const float* b, u32 span) {
    if (!isfinite(a[0]) || !isfinite(a[1]) || !isfinite(a[2]) ||
        !isfinite(b[0]) || !isfinite(b[1]) || !isfinite(b[2])) return 1;
    float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
    float lim = 7.5f * (float)(span ? span : 1u);
    return dx * dx + dy * dy + dz * dz > lim * lim;
}

static ClothBufSlot* cloth_slot_find(u64 buf_key, u64 inst_key, u32 seq, int create) {
    cloth_spin_lock(&g_cloth_pool_lock);
    ClothBufSlot* free_slot = NULL;
    ClothBufSlot* lru_slot = NULL;
    for (unsigned i = 0; i < CLOTH_MAX_BUFS; i++) {
        ClothBufSlot* s = &g_cloth_slots[i];
        if (s->buf_key == buf_key) {
            s->last_used_seq = seq;
            cloth_spin_unlock(&g_cloth_pool_lock);
            return s;
        }
        if (!s->buf_key) {
            if (!free_slot) free_slot = s;
        } else if (!__atomic_load_n(&s->lock, __ATOMIC_RELAXED)) {
            if (!lru_slot || (s32)(s->last_used_seq - lru_slot->last_used_seq) < 0)
                lru_slot = s;
        }
    }
    if (!create) {
        cloth_spin_unlock(&g_cloth_pool_lock);
        return NULL;
    }
    ClothBufSlot* dst = free_slot ? free_slot : lru_slot;
    if (dst) {
        cloth_spin_lock(&dst->lock);
        dst->buf_key = buf_key;
        dst->inst_key = inst_key;
        dst->valid = 0;
        dst->quarantine = 0;
        dst->last_used_seq = seq;
        cloth_spin_unlock(&dst->lock);
    }
    cloth_spin_unlock(&g_cloth_pool_lock);
    return dst;
}

static int cloth_slot_ensure_cap(ClothBufSlot* s, u32 count) {
    u32 need_cap = count < 128 ? 128 : count;
    float* alloc_prev = NULL;
    float* alloc_cur = NULL;
    u32 alloc_cap = 0;
    for (;;) {
        cloth_spin_lock(&s->lock);
        if (count <= s->cap) {
            cloth_spin_unlock(&s->lock);
            free(alloc_prev);
            free(alloc_cur);
            return 1;
        }
        if (alloc_prev && alloc_cur && alloc_cap >= count) {
            float* old_prev = s->prev_vb;
            float* old_cur = s->cur_vb;
            s->prev_vb = alloc_prev;
            s->cur_vb = alloc_cur;
            __atomic_add_fetch(&g_cloth_bytes, (size_t)(alloc_cap - s->cap) * 2 * CLOTH_VERT_BYTES, __ATOMIC_RELAXED);
            s->cap = alloc_cap;
            s->valid = 0;
            cloth_spin_unlock(&s->lock);
            free(old_prev);
            free(old_cur);
            return 1;
        }
        size_t more = (size_t)(need_cap - s->cap) * 2 * CLOTH_VERT_BYTES;
        cloth_spin_unlock(&s->lock);
        free(alloc_prev);
        free(alloc_cur);
        if (__atomic_load_n(&g_cloth_bytes, __ATOMIC_RELAXED) + more > CLOTH_POOL_MAX) return 0;
        alloc_cap = need_cap;
        size_t bytes = (size_t)alloc_cap * CLOTH_VERT_BYTES;
        alloc_prev = malloc(bytes);
        alloc_cur  = malloc(bytes);
        if (!alloc_prev || !alloc_cur) {
            free(alloc_prev);
            free(alloc_cur);
            return 0;
        }
    }
}

static int cloth_slot_capture(ClothBufSlot* s, u64 inst_key, float* data, u32 count,
                               const ClothFrameState* cf) {
    if (!s || !data || !count || count > CLOTH_MAX_VERTS) return 0;
    if (!cloth_slot_ensure_cap(s, count)) return 0;
    size_t nbytes = (size_t)count * CLOTH_VERT_BYTES;
    cloth_spin_lock(&s->lock);
    s32 dtick = (s32)(cf->tick_now - s->last_tick);
    if (!s->valid || s->inst_key != inst_key || s->count != count || cf->snap_all) {
        s->valid = 1;
        s->quarantine = 0;
        s->inst_key = inst_key;
        s->count = count;
        s->prev_tick = s->last_tick = cf->tick_now;
        memcpy(s->cur_vb, data, nbytes);
        memcpy(s->prev_vb, s->cur_vb, nbytes);
        cnt_add(&c_cloth_snaps, 1);
        cloth_spin_unlock(&s->lock);
        return 1;
    }
    if (cf->tick_now != s->last_tick) {
        float* tmp = s->prev_vb;
        s->prev_vb = s->cur_vb;
        s->cur_vb = tmp;
        memcpy(s->cur_vb, data, nbytes);
        int jumped = (dtick < 0 || dtick > 2) || cloth_pos_jumped(s->prev_vb, s->cur_vb, (u32)dtick);
        if (jumped) {
            s->quarantine = 1;
            s->prev_tick = s->last_tick = cf->tick_now;
            memcpy(s->prev_vb, s->cur_vb, nbytes);
            cnt_add(&c_cloth_snaps, 1);
        } else if (s->quarantine) {
            s->quarantine = 0;
            s->prev_tick = s->last_tick = cf->tick_now;
            memcpy(s->prev_vb, s->cur_vb, nbytes);
        } else {
            s->prev_tick = s->last_tick;
            s->last_tick = cf->tick_now;
        }
    } else {
        // Same sim tick (e.g. brand-new instance forced to step on due == 0)
        memcpy(s->cur_vb, data, nbytes);
        memcpy(s->prev_vb, s->cur_vb, nbytes);
        s->prev_tick = s->last_tick = cf->tick_now;
    }
    u32 span = s->last_tick - s->prev_tick;
    if (cf->blend_ok && span > 0 && span <= 2 && !s->quarantine && cf->alpha < 1.0f) {
        float t = ((float)span - 1.0f + cf->alpha) / (float)span;
        if (t >= 0.0f && t < 1.0f)
            cloth_blend_verts(data, s->prev_vb, s->cur_vb, count, t);
    }
    cloth_spin_unlock(&s->lock);
    return 1;
}

static int cloth_slot_emit(ClothBufSlot* s, u64 inst_key, float* data, u32 count,
                           const ClothFrameState* cf) {
    if (!s || !data || !count || count > CLOTH_MAX_VERTS) return 0;
    cloth_spin_lock(&s->lock);
    if (!s->valid || s->inst_key != inst_key || s->count != count || count > s->cap || !s->cur_vb) {
        cloth_spin_unlock(&s->lock);
        return 0;
    }
    u32 span = s->last_tick - s->prev_tick;
    if (cf->blend_ok && span > 0 && span <= 2 && !s->quarantine && cf->alpha < 1.0f) {
        float t = ((float)span - 1.0f + cf->alpha) / (float)span;
        if (t >= 0.0f && t < 1.0f) {
            cloth_blend_verts(data, s->prev_vb, s->cur_vb, count, t);
            cloth_spin_unlock(&s->lock);
            return 1;
        }
    }
    memcpy(data, s->cur_vb, (size_t)count * CLOTH_VERT_BYTES);
    cloth_spin_unlock(&s->lock);
    return 1;
}

static unsigned cloth_collect_vbs(u64 inst, ClothBufDesc* out, unsigned max_out) {
    if (!inst || !d1_mem_valid(inst, 0x40)) return 0;
    u64 cloth_data = 0, buf_insts = 0;
    s32 state_idx = -1, num_bufs = 0;
    memcpy(&cloth_data, (const void*)(inst + 0x10), 8);
    memcpy(&state_idx,  (const void*)(inst + 0x18), 4);
    memcpy(&buf_insts,  (const void*)(inst + 0x30), 8);
    memcpy(&num_bufs,   (const void*)(inst + 0x38), 4);
    if (!cloth_data || !buf_insts || state_idx < 0 || num_bufs <= 0 || num_bufs > 256) return 0;
    if (!d1_mem_valid(cloth_data, 0x60)) return 0;
    u64 bdefs_arr = 0, states_arr = 0;
    memcpy(&bdefs_arr,  (const void*)(cloth_data + 0x28), 8);
    memcpy(&states_arr, (const void*)(cloth_data + 0x58), 8);
    if (!bdefs_arr || !states_arr || !d1_mem_valid(states_arr + (u64)state_idx * 8, 8)) return 0;
    u64 state = 0;
    memcpy(&state, (const void*)(states_arr + (u64)state_idx * 8), 8);
    if (!state || !d1_mem_valid(state, 0x38)) return 0;
    u64 used_bufs = 0;
    s32 num_used = 0;
    memcpy(&used_bufs, (const void*)(state + 0x28), 8);
    memcpy(&num_used,  (const void*)(state + 0x30), 4);
    if (!used_bufs || num_used <= 0 || num_used > 64) return 0;
    if (!d1_mem_valid(used_bufs, (u64)num_used * 16)) return 0;
    if (!d1_mem_valid(bdefs_arr, (u64)num_bufs * 8) ||
        !d1_mem_valid(buf_insts, (u64)num_bufs * 8)) return 0;

    unsigned found = 0;
    for (s32 i = 0; i < num_used; i++) {
        s32 bidx = -1;
        memcpy(&bidx, (const void*)(used_bufs + (u64)i * 16), 4);
        if (bidx < 0 || bidx >= num_bufs) return 0;
        u64 bdef = 0, buf = 0;
        memcpy(&bdef, (const void*)(bdefs_arr + (u64)bidx * 8), 8);
        if (!bdef || !d1_mem_valid(bdef, 0x20)) return 0;
        u32 btype = 0;
        memcpy(&btype, (const void*)(bdef + 0x18), 4);
        if (btype != 4) continue;  // type 4 = dynamic GPU output vertex buffer
        memcpy(&buf, (const void*)(buf_insts + (u64)bidx * 8), 8);
        if (!buf || !d1_mem_valid(buf, 0x130) || found == max_out) return 0;  // one left out would not be written
        u64 data = 0;
        u32 count = 0, n_nrm = 0, n_tan = 0, n_bit = 0, alloc = 0;
        u8 stride = 0;
        memcpy(&data,   (const void*)(buf + 0x10), 8);
        memcpy(&count,  (const void*)(buf + 0x18), 4);
        memcpy(&stride, (const void*)(buf + 0x1C), 1);
        memcpy(&n_nrm,  (const void*)(buf + 0x40), 4);
        memcpy(&n_tan,  (const void*)(buf + 0x58), 4);
        memcpy(&n_bit,  (const void*)(buf + 0x70), 4);
        memcpy(&alloc,  (const void*)(buf + 0x120), 4);
        if (!data || !count || count > CLOTH_MAX_VERTS || stride != CLOTH_VERT_BYTES ||
            n_nrm != count || n_tan != count || n_bit != 0 ||
            alloc < count * CLOTH_VERT_BYTES ||
            !d1_mem_valid(data, (u64)count * CLOTH_VERT_BYTES))
            return 0;  // unexpected layout: abort interp for this instance
        out[found++] = (ClothBufDesc){.buf = buf, .data = data, .count = count};
    }
    return found;
}

// The frame's own time share for the packet, as published with it. 0: no packet.
static int cloth_share(u64 packet, float* out) {
    if (!packet || !d1_mem_valid(packet + PKT_ACCEPTED, 4)) return 0;
    float accepted = 0.0f;
    memcpy(&accepted, (const void*)(packet + PKT_ACCEPTED), 4);
    u32 bits = 0;
    memcpy(&bits, &accepted, 4);
    float dt = accepted;
    u32 next = __atomic_load_n(&g_pkt_next, __ATOMIC_RELAXED);
    for (u32 k = 1; k <= PKT_HISTORY; k++) {
        const PktStash* s = &g_pkt_stash[(next - k) % PKT_HISTORY];
        if (__atomic_load_n(&s->packet, __ATOMIC_ACQUIRE) != packet) continue;
        if (__atomic_load_n(&s->accepted_bits, __ATOMIC_RELAXED) != bits) continue;
        u32 sb = __atomic_load_n(&s->share_bits, __ATOMIC_RELAXED);
        memcpy(&dt, &sb, 4);
        break;
    }
    if (!(dt >= 0.0f)) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    *out = dt;
    return 1;
}
// Both constant loads at 0x7F2585 / 0x7F258F. With cloth interpolation the step is the sim ticks' length.
static void on_cloth(InterpRegs* r, float* x) {
    float dt = 0.0f;
    if (g_cloth_interp_ok) set_xmm0(x, g_cloth_frame.step_dt);
    else if (cloth_share(r->rdx, &dt)) set_xmm0(x, dt);
}

static void on_cloth_begin(const InterpRegs* r) {
    u64 packet = r->rdi;
    u32 tick_now = 0, seq = 0;
    float alpha = 1.0f;
    int have_pkt = packet_serial(packet, &seq);
    if (have_pkt) {
        const PktStash* s = &g_pkt_stash[(seq - 1) % PKT_HISTORY];
        tick_now = __atomic_load_n(&s->tick_now, __ATOMIC_RELAXED);
        u32 ab = __atomic_load_n(&s->alpha_bits, __ATOMIC_RELAXED);
        memcpy(&alpha, &ab, 4);
        if (__atomic_load_n(&s->packet, __ATOMIC_ACQUIRE) != packet) have_pkt = 0;
    }
    float h = tick_h(have_pkt ? NULL : &tick_now);
    int stalled = __atomic_load_n(&g_dir_stalled, __ATOMIC_ACQUIRE) || guest_paused();
    if (!have_pkt) {
        const u8* rec = frame_record();
        alpha = (stalled || !rec[REC_LAST]) ? 1.0f : kept_fraction();
    }
    float pkt_dt = 0.0f;
    if (packet && d1_mem_valid(packet + PKT_ACCEPTED, 4))
        memcpy(&pkt_dt, (const void*)(packet + PKT_ACCEPTED), 4);
    ClothFrameState cf = cloth_frame_decide(tick_now, alpha, h, pkt_dt, stalled,
                                            &g_cloth_seen, &g_cloth_last_tick);
    cf.frame_seq = ++g_cloth_frame_seq;
    if (!cloth_share(packet, &cf.share)) cf.share = pkt_dt;
    g_cloth_frame = cf;
    __atomic_thread_fence(__ATOMIC_RELEASE);
}

// rdi: the cloth instance, as at the worker's calls
static int on_cloth_xfer(const InterpRegs* r) {
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return !g_cloth_frame.should_step && cloth_ok(r->rdi);
}

// The last two steps blended into every type-4 buffer of the instance, instead of a step. 0: not possible.
static int cloth_emit_all(u64 inst, const ClothFrameState* cf) {
    ClothBufDesc vbs[16];
    unsigned n = cloth_collect_vbs(inst, vbs, 16);
    if (!n) return 0;
    ClothBufSlot* slots[16];
    for (unsigned i = 0; i < n; i++) {
        slots[i] = cloth_slot_find(vbs[i].buf, inst, cf->frame_seq, 0);
        if (!slots[i]) return 0;
        cloth_spin_lock(&slots[i]->lock);
        int ok = slots[i]->valid && slots[i]->inst_key == inst &&
                 slots[i]->count == vbs[i].count && vbs[i].count <= slots[i]->cap &&
                 slots[i]->cur_vb != NULL;
        cloth_spin_unlock(&slots[i]->lock);
        if (!ok) return 0;
    }
    for (unsigned i = 0; i < n; i++) {
        if (!cloth_slot_emit(slots[i], inst, (float*)vbs[i].data, vbs[i].count, cf))
            return 0;
    }
    // Mirror 0x848320 (type-4 hclBuffer::unlock) since we also skip postStep (0xCF5BF0).
    for (unsigned i = 0; i < n; i++) {
        u64 zero = 0;
        memcpy((void*)(vbs[i].buf + 0x10), &zero, 8);
        memcpy((void*)(vbs[i].buf + 0x38), &zero, 8);
        memcpy((void*)(vbs[i].buf + 0x50), &zero, 8);
        memcpy((void*)(vbs[i].buf + 0x68), &zero, 8);
    }
    return 1;
}

// rsi: the job's m_timeStep
static int on_cloth_prestep(const InterpRegs* r) {
    tl_cloth_skip = 0;
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    ClothFrameState cf = g_cloth_frame;
    int has_dt = r->rsi && d1_mem_valid(r->rsi, 4);
    if (has_dt) {
        float job_dt = 0.0f;
        memcpy(&job_dt, (const void*)r->rsi, 4);
        if (!(job_dt > 0.0f)) return 0;  // frozen: the stock path handles it
    }
    if (cloth_ok(r->rdi)) {
        if (cf.should_step) return 0;
        if (cloth_emit_all(r->rdi, &cf)) {
            tl_cloth_skip = 1;
            cnt_add(&c_cloth_interps, 1);
            return 1;
        }
    }
    if (has_dt) memcpy((void*)r->rsi, &cf.share, 4);  // steps this frame: by this frame's share only
    return 0;
}

static int on_cloth_poststep(const InterpRegs* r) {
    if (tl_cloth_skip) {
        tl_cloth_skip = 0;
        return 1;
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    ClothFrameState cf = g_cloth_frame;
    if (r->rsi && d1_mem_valid(r->rsi, 4)) {
        float job_dt = 0.0f;
        memcpy(&job_dt, (const void*)r->rsi, 4);
        if (!(job_dt > 0.0f)) cf.snap_all = 1;
    }
    ClothBufDesc vbs[16];
    unsigned n = cloth_collect_vbs(r->rdi, vbs, 16);
    int all = n > 0;
    for (unsigned i = 0; i < n; i++) {
        ClothBufSlot* s = cloth_slot_find(vbs[i].buf, r->rdi, cf.frame_seq, 1);
        all &= cloth_slot_capture(s, r->rdi, (float*)vbs[i].data, vbs[i].count, &cf);
    }
    if (all) __atomic_store_n(cloth_ok_at(r->rdi), r->rdi, __ATOMIC_RELEASE);
    else if (cloth_ok(r->rdi)) __atomic_store_n(cloth_ok_at(r->rdi), 0, __ATOMIC_RELEASE);
    if (n) cnt_add(&c_cloth_steps, 1);
    return 0;
}


// Without interpolation (the simulation at the frame rate) the two loads are replaced all the same: the game's
// own constant (the first load's operand) or the tick length (engine clock *0x26BC880 +0x08) when that is shorter.
static const InterpSite* cloth_site(void) {
    const InterpSite* s = k_sites;
    while (s->id != H_CLOTH) s++;
    return s;
}
static void on_cloth_tick(float* x) {
    const InterpSite* s = cloth_site();
    s32 disp;
    float stock, tick = 0.0f;
    u64 clock;
    memcpy(&disp, s->pinned + 4, 4);
    memcpy(&stock, (const void*)(EB + s->va + s->len + disp), 4);
    memcpy(&clock, (const void*)(EB + 0x26BC880), 8);
    if (clock && d1_mem_valid(clock + 8, 4)) memcpy(&tick, (const void*)(clock + 8), 4);
    set_xmm0(x, d1_cloth_step(stock, tick));
}

// ------------------------------------------------------------------------------------------
// Adaptive late extraction. Extraction, rendering and GNM submit can all run
// ahead of one another; the handoffs use exact guest object identities.
static pthread_mutex_t g_input_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_guest_timing;
static u64 g_world_y6_end;
typedef struct { u64 record, begin, end, gnm_ns, packet; } WorldGate;
static WorldGate g_prior_gate; // under g_input_lock, published with Y6 tail
static __thread WorldGate tl_world_gate;
static __thread int tl_in_world_flip;

enum { EXTRACT_STAGE_X5_END = 1, EXTRACT_STAGE_X6, EXTRACT_STAGE_READY };

#ifdef __linux__
// 56578: 0x7DCF53 rolls the preceding flip's EOP target into queue+0xBC.
// 0x7EF417 emits its label write, AFTER the IRQ packet from 0x7DCE94.
// The IRQ may be early or unrelated. Use it only to recheck the label on
// the guest thread. Never signal a guest fence, or skip its compare/help.
enum { GATE_RETURN = 0x7DD1CA, GATE_LABEL = 0x26E4860 };
static int g_gate_enabled, g_gate_wake;
static __thread struct {
    const u64 *queue_slot, *label_slot;
    u64 record, queue, label;
    u32 target;
    u64 sleep_ns;  // slept in the gate's loop, for late extraction
} tl_gate;
static _Atomic u32 g_gate_epoch, g_gate_waiters;
static _Atomic u64 g_gate_addr, g_world_gate_packet;

// One producer is sufficient. Y6 cannot submit the next flip until its
// gate has consumed the previous one. Ignore late callbacks after reuse.
// All fields below are protected by g_input_lock.
static struct {
    u64 gnm_ns;
    u64 addr;
    u32 value;
} g_producer;

static int gate_producer_matches(void) {
    return g_prior_gate.gnm_ns && g_prior_gate.gnm_ns == g_producer.gnm_ns &&
           g_producer.addr == tl_gate.label && g_producer.value == tl_gate.target;
}

// Optional X2 scheduling for the split render path. X6 waits for the previous
// Y6, so X2..X5 can overlap that packet's counter wait. Delay only the start
// of view extraction, before reading the camera, mouse, alpha or pose stash.
// Keep two complete, consecutive world packets plus a smoothed mode-2 cadence
// estimate so an isolated transient producer mismatch never wipes history for
// 2-3 frames, and slew-limit Phase 2 hold variance. Protected by g_input_lock.
typedef struct { u64 ready, service, asleep, work, interval, production; } ExtractSample;
static struct {
    u64 building, x2, x5;
    u64 rendering, x6, work;
    ExtractSample last, prev;
    u64 ema_interval, ema_production, ema_ready, last_hold_ns;
    u32 miss_streak;
    int waiting;
} g_extract;
static _Atomic u32 g_extract_event;  // bumped when the packet being waited for finishes
// Maximum combined wait (Phase 1 ready wait + Phase 2 post-ready hold) per view.
// X2 sleeps on a private CLOCK_MONOTONIC futex (0% CPU) and wakes immediately when
// the prior packet hits READY; capped so a stall never parks a job worker for long.
static u64 g_extract_max_wait_ns = 25000000;

static int late_extract_mode(const char* env, int supported) {
    if (!supported || !env || (strcmp(env, "1") && strcmp(env, "2"))) return 0;
    return *env - '0';
}

static u64 extract_deadline(u64 packet, u64 now, u64 tick) {
    ExtractSample a = g_extract.last, b = g_extract.prev;
    if (!packet || g_extract.building || !g_extract.rendering || packet == g_extract.rendering ||
        !b.ready || now < g_extract.x6 || g_extract.x6 < a.ready || a.ready <= b.ready ||
        a.ready - b.ready >= tick || now - a.ready >= tick) return 0;
    // Reserve the slower recent X2..X5 cost before the earlier predicted
    // ready point. Never move more time than both guest gates actually slept.
    u64 service = a.service < b.service ? a.service : b.service;
    u64 asleep = a.asleep < b.asleep ? a.asleep : b.asleep;
    u64 work = a.work > b.work ? a.work : b.work;
    if (g_extract.work > work) work = g_extract.work;
    u64 elapsed = now - g_extract.x6;
    if (service <= work || asleep <= work || elapsed >= service - work) return 0;
    u64 left = service - work - elapsed;
    return now + (left < asleep ? left : asleep);
}

// Mode 2 targets the next counter check. Measure from the actual preceding
// GNM submission, not X6: once the backlog shrinks, X6 itself starts later.
// Charge X2..X5, any X5..X6 gap not hidden by the prior Y6, and X6..dequeue.
// Keep a third of the smaller remaining window for scheduling and load changes.
static u64 extract_slack(u64 tick, u64* interval) {
    ExtractSample a = g_extract.last, b = g_extract.prev;
    if (!b.ready || a.ready <= b.ready || a.ready - b.ready >= tick ||
        !a.interval || !b.interval || a.interval >= tick || b.interval >= tick) return 0;
    *interval = a.interval < b.interval ? a.interval : b.interval;
    u64 cost = a.production > b.production ? a.production : b.production;
    return *interval > cost ? *interval - cost : 0;
}

enum { EXTRACT_WAIT_READY = 1, EXTRACT_WAIT_HOLD };

// Entered and left with g_input_lock held. Sleeps on a private CLOCK_MONOTONIC futex
// (0% CPU) until deadline or extract_finish() wakes it.
static u64 extract_wait_until(u64 deadline, int phase) {
    u64 now = now_ns();
    if (now >= deadline) return now;
    u32 seen = atomic_load_explicit(&g_extract_event, memory_order_relaxed);
    g_extract.waiting = phase;
    pthread_mutex_unlock(&g_input_lock);
    struct timespec until = {(time_t)(deadline / 1000000000ull), (long)(deadline % 1000000000ull)};
    while (now < deadline && atomic_load_explicit(&g_extract_event, memory_order_acquire) == seen) {
        long r = syscall(SYS_futex, &g_extract_event, FUTEX_WAIT_BITSET_PRIVATE, seen,
                         &until, NULL, FUTEX_BITSET_MATCH_ANY);
        int err = r ? errno : 0;
        now = now_ns();
        if (r && err != EINTR && err != EAGAIN) {
            if (err != ETIMEDOUT)
                clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
            break;
        }
    }
    pthread_mutex_lock(&g_input_lock);
    g_extract.waiting = 0;
    return now_ns();
}

static int late_extract_look(void) {
    // Exclude the coupled fallback (d1_render_cap() is zero while
    // d1_rate_current() is non-zero). Decoupled capped frames only defer
    // when the GPU counter gate actually sleeps; steady cap-bound frames
    // never sleep in the gate and never wait here.
    return d1_rate_current() == d1_render_cap() && !d1_ui_open() && d1_mouse_look_active() &&
           !__atomic_load_n(&g_dir_stalled, __ATOMIC_ACQUIRE);
}

// Bounded mutex acquire for extract_begin(): resolves brief cross-thread
// microsecond contention on g_input_lock without dropping frames to skip_lock,
// while timing out cleanly in 1 ms if the same thread already holds the lock.
static int extract_lock_try(void) {
    if (pthread_mutex_trylock(&g_input_lock) == 0) return 0;
    struct timespec rt;
    if (clock_gettime(CLOCK_REALTIME, &rt) != 0) return -1;
    rt.tv_nsec += 1000000; // 1 ms bounded wait; all g_input_lock holders are non-blocking
    if (rt.tv_nsec >= 1000000000l) {
        rt.tv_nsec -= 1000000000l;
        rt.tv_sec += 1;
    }
    return pthread_mutex_timedlock(&g_input_lock, &rt);
}

static void extract_reset_history(void) {
    g_extract.prev = g_extract.last = (ExtractSample){0};
    g_extract.ema_interval = g_extract.ema_production = g_extract.ema_ready = 0;
    g_extract.last_hold_ns = 0;
    g_extract.miss_streak = 0;
}

static u64 extract_overlap(u64 packet, u64 now, u64 tick) {
    u64 interval, slack = extract_slack(tick, &interval);
    // One limit for both waits: together they stay within the view's wait budget
    // and one simulation step (covers cold start and steady state down to ~40 FPS).
    u64 cap = g_extract_max_wait_ns < tick ? g_extract_max_wait_ns : tick;
    u64 limit = now + cap;
    int gate_blocked = g_extract.rendering && packet != g_extract.rendering &&
                       atomic_load_explicit(&g_world_gate_packet, memory_order_acquire) == g_extract.rendering;
    if ((!slack || now < g_extract.last.ready || now - g_extract.last.ready >= tick) && !gate_blocked) {
        cnt_add(&c_extract_skip_hist, 1);
        return now;
    }
    if (g_extract.rendering) {
        if (packet == g_extract.rendering) {
            cnt_add(&c_extract_skip_hist, 1);
            return now;
        }
        u64 deadline = limit;
        if (!gate_blocked) {
            u64 prior = g_prior_gate.gnm_ns;
            if (g_prior_gate.end != g_extract.last.ready ||
                prior < g_extract.last.ready || prior > g_extract.x6 ||
                g_extract.x6 > now || g_extract.work >= interval) {
                cnt_add(&c_extract_skip_hist, 1);
                return now;
            }
            // This is a watchdog, not the sampling target. Allow a slow prior
            // gate to consume the predicted spare window. Its actual READY
            // wakes us immediately and determines the second deadline.
            u64 pred = prior + interval + slack;
            if (pred < deadline) deadline = pred;
        }
        if (now >= deadline) return now;
        now = extract_wait_until(deadline, EXTRACT_WAIT_READY);
        if (g_extract.rendering) {
            // A blocked helper or a workload change can miss the first
            // deadline. Require fresh history before trying another wait.
            extract_reset_history();
            return now;
        }
        if (g_extract.building != packet || !late_extract_look()) return now;
        // The preceding READY hook has published a new sample, or reset
        // history. An IRQ, timeout or unrelated flip cannot authorize a hold.
        slack = extract_slack(tick, &interval);
        if (!slack) return now;
    }
    if (g_extract.ema_interval > g_extract.ema_production) {
        u64 ema_slack = g_extract.ema_interval - g_extract.ema_production;
        if (ema_slack < slack) slack = ema_slack;
    }
    u64 latest = g_extract.last.ready + slack;
    u64 target_hold = slack - slack / 3;
    if (g_extract.ema_interval && g_extract.last_hold_ns) {
        const u64 max_step = 1500000ull; // cap per-frame Phase 2 hold slew to +-1.5 ms
        if (target_hold > g_extract.last_hold_ns + max_step)
            target_hold = g_extract.last_hold_ns + max_step;
        else if (target_hold + max_step < g_extract.last_hold_ns)
            target_hold = g_extract.last_hold_ns - max_step;
        if (target_hold > slack - slack / 3) target_hold = slack - slack / 3;
    }
    u64 deadline = g_extract.last.ready + target_hold;
    if (deadline > limit) deadline = limit;
    // Also when the deadline has passed: else the slew limit could never climb past a late start.
    g_extract.last_hold_ns = deadline - g_extract.last.ready;
    if (now >= deadline) return now;
    u64 end = extract_wait_until(deadline, EXTRACT_WAIT_HOLD);
    cnt_add(&c_extract_holds, 1);
    cnt_add(&c_extract_hold_ns, end - now);
    if (end >= latest) {
        cnt_add(&c_extract_late, 1);
        extract_reset_history();
    }
    return end;
}

static void extract_begin(u64 packet, u64 tick) {
    tl_extract_wait_ns = 0;
    // The guest can run helper jobs recursively inside the gate itself.
    // Never park one of those, but still track X2..X5 timing when an active
    // frame runs as a helper job so it does not wipe prior gate history at X6.
    int in_gate = tl_in_world_flip || tl_gate.record || tl_gate.label;
    int track = packet && late_extract_look();
    if (!track) {
        if (g_late_extract == 2) cnt_add(&c_extract_skip_inactive, 1);
    } else if (in_gate) {
        if (g_late_extract == 2) cnt_add(&c_extract_skip_gate, 1);
    }
    if (extract_lock_try()) {
        if (track && g_late_extract == 2) cnt_add(&c_extract_skip_lock, 1);
        return;
    }
    if (g_extract.waiting) {
        if (track && g_late_extract == 2) cnt_add(&c_extract_skip_lock, 1);
        pthread_mutex_unlock(&g_input_lock);
        return;
    }
    u64 now = now_ns();
    int can_wait = track && !in_gate;
    int overlap = can_wait && g_late_extract == 2 && !g_extract.building;
    u64 deadline = can_wait && g_late_extract == 1 ? extract_deadline(packet, now, tick) : 0;
    g_extract.building = track ? packet : 0;
    g_extract.x2 = g_extract.x5 = 0;
    u64 end = now;
    if (overlap) end = extract_overlap(packet, now, tick);
    else if (deadline) {
        u64 cap = g_extract_max_wait_ns < tick ? g_extract_max_wait_ns : tick;
        end = extract_wait_until(deadline < now + cap ? deadline : now + cap, EXTRACT_WAIT_READY);
    }
    if (end > now) {
        tl_extract_wait_ns = end - now;
        cnt_add(&c_extract_waits, 1);
        cnt_add(&c_extract_ns, end - now);
    }
    g_extract.x2 = end;
    pthread_mutex_unlock(&g_input_lock);
}

static void extract_finish(u64 packet, u64 ready, u64 asleep) {
    u64 active = g_extract.rendering;
    if (active && atomic_load_explicit(&g_world_gate_packet, memory_order_relaxed) == active)
        atomic_store_explicit(&g_world_gate_packet, 0, memory_order_release);
    int matched = packet && packet == active && ready > g_extract.x6;
    if (matched && asleep && asleep <= ready - g_extract.x6) {
        g_extract.prev = g_extract.last;
        g_extract.last = (ExtractSample){ready, ready - g_extract.x6, asleep, g_extract.work};
    } else {
        extract_reset_history();
    }
    g_extract.rendering = 0;
    if (g_extract.waiting) {
        if (matched && g_extract.waiting == EXTRACT_WAIT_READY) cnt_add(&c_extract_ready, 1);
        atomic_fetch_add_explicit(&g_extract_event, 1, memory_order_release);
        syscall(SYS_futex, &g_extract_event, FUTEX_WAKE_PRIVATE, INT_MAX, NULL, NULL, 0);
    }
}

static void extract_mark(u64 key, unsigned stage, u64 now) {
    if (stage == EXTRACT_STAGE_X5_END && key == g_extract.building) {
        g_extract.x5 = now;
    } else if (stage == EXTRACT_STAGE_X6) {
        int valid = key == g_extract.building && g_extract.x2 && g_extract.x5 > g_extract.x2 && now >= g_extract.x5;
        if (g_extract.rendering || !valid) {
            if (g_late_extract == 2 && (g_extract.rendering || g_extract.building))
                cnt_add(&c_extract_skip_x6, 1);
            extract_finish(0, 0, 0);
        }
        if (valid) {
            g_extract.rendering = key;
            g_extract.x6 = now;
            g_extract.work = g_extract.x5 - g_extract.x2;
            if (g_late_extract == 2 && g_world_y6_end && g_world_y6_end <= now) {
                u64 start = g_world_y6_end > g_extract.x5 ? g_world_y6_end : g_extract.x5;
                g_extract.work += now - start;
            }
        }
        g_extract.building = 0;
    } else if (stage == EXTRACT_STAGE_READY && tl_in_world_flip && tl_world_gate.end &&
               tl_gate.record == tl_world_gate.record && key == tl_gate.record + 0x30) {
        extract_finish(tl_world_gate.packet, tl_world_gate.end, tl_gate.sleep_ns);
        if (g_late_extract == 2) {
            if (!g_extract.last.ready) {
                cnt_add(&c_extract_skip_pkt, 1);
            } else if (gate_producer_matches() &&
                       g_prior_gate.gnm_ns <= g_extract.x6 && g_extract.x6 <= tl_world_gate.begin &&
                       tl_world_gate.begin < tl_world_gate.end &&
                       tl_gate.sleep_ns <= tl_world_gate.end - tl_world_gate.begin) {
                u64 iv = tl_world_gate.end - g_prior_gate.gnm_ns;
                u64 pr = g_extract.work + (tl_world_gate.begin - g_extract.x6);
                g_extract.last.interval = iv;
                g_extract.last.production = pr;
                if (!g_extract.ema_interval) {
                    g_extract.ema_interval = iv;
                    g_extract.ema_production = pr;
                } else {
                    g_extract.ema_interval = (g_extract.ema_interval * 3 + iv) / 4;
                    g_extract.ema_production = (g_extract.ema_production * 3 + pr) / 4;
                }
                g_extract.ema_ready = g_extract.last.ready;
                g_extract.miss_streak = 0;
                cnt_add(&c_extract_matched, 1);
            } else {
                cnt_add(&c_extract_skip_prod, 1);
                // Preserve valid smoothed cadence across isolated 1-2 frame producer
                // mismatches instead of forcing 2-3 consecutive skip_hist frames.
                if (g_extract.ema_interval && g_extract.miss_streak < 2 &&
                    g_extract.last.ready > g_extract.ema_ready &&
                    g_extract.last.ready - g_extract.ema_ready < 100000000ull) {
                    g_extract.last.interval = g_extract.ema_interval;
                    g_extract.last.production = g_extract.ema_production;
                    g_extract.miss_streak++;
                } else {
                    g_extract.ema_interval = g_extract.ema_production = g_extract.ema_ready = 0;
                    g_extract.last_hold_ns = 0;
                    g_extract.miss_streak = 0;
                }
            }
        }
    }
}

void d1_submit_eop(u64 gnm_ns, u64 addr, u32 value) {
    if (!gnm_ns || !addr || addr != atomic_load_explicit(&g_gate_addr, memory_order_relaxed)) return;
    pthread_mutex_lock(&g_input_lock);
    if (gnm_ns == g_producer.gnm_ns) {
        // A flip may contain earlier writes to this same counter. The
        // final value must match the following dequeue's exact target.
        g_producer.addr = addr;
        g_producer.value = value;
    }
    pthread_mutex_unlock(&g_input_lock);
}

void d1_submit_irq(void) {
    if (!atomic_load(&g_gate_waiters)) return;
    atomic_fetch_add(&g_gate_epoch, 1);
    syscall(SYS_futex, &g_gate_epoch, FUTEX_WAKE_PRIVATE, INT_MAX, NULL, NULL, 0);
}

// A host futex, never guest memory. Register before the label check, so an
// IRQ racing with entry either changes the epoch or wakes the waiter. Keep
// one absolute deadline across spurious wakes and the guest's wrap semantics
// (cmp ecx,eax; jns). No helper jobs are polled or timed from here.
static void gate_wait(u64 deadline) {
    struct timespec until = {(time_t)(deadline / 1000000000), (long)(deadline % 1000000000)};
    atomic_fetch_add(&g_gate_waiters, 1);
    for (;;) {
        u32 epoch = atomic_load(&g_gate_epoch);
        // A job may have changed the queue or its target. Let the original
        // guest loop refresh both rather than polling a stale snapshot.
        if (__atomic_load_n(tl_gate.label_slot, __ATOMIC_ACQUIRE) != tl_gate.label ||
            __atomic_load_n(tl_gate.queue_slot, __ATOMIC_ACQUIRE) != tl_gate.queue ||
            __atomic_load_n((const u32*)(tl_gate.queue + 0xBC), __ATOMIC_ACQUIRE) != tl_gate.target) {
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
            break;
        }
        u32 value = __atomic_load_n((const u32*)tl_gate.label, __ATOMIC_ACQUIRE);
        if (value - tl_gate.target < 0x80000000u) break;
        if (tl_in_world_flip && tl_world_gate.packet && tl_gate.record == tl_world_gate.record)
            atomic_store_explicit(&g_world_gate_packet, tl_world_gate.packet, memory_order_release);
        if (syscall(SYS_futex, &g_gate_epoch, FUTEX_WAIT_BITSET_PRIVATE, epoch,
                    &until, NULL, FUTEX_BITSET_MATCH_ANY) && errno != EAGAIN) {
            if (errno != ETIMEDOUT && errno != EINTR)
                clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
            break;
        }
    }
    atomic_fetch_sub(&g_gate_waiters, 1);
}

static int submit_sleep_run(u32 us) {
    if (!tl_gate.label) return 0;
    u64 start = now_ns(), deadline = start + (u64)us * 1000;
    if (g_gate_wake) {
        gate_wait(deadline);
    } else {
        if (tl_in_world_flip && tl_world_gate.packet && tl_gate.record == tl_world_gate.record)
            atomic_store_explicit(&g_world_gate_packet, tl_world_gate.packet, memory_order_release);
        nanosleep(&(struct timespec){(time_t)(us / 1000000), (long)(us % 1000000) * 1000}, NULL);
    }
    tl_gate.sleep_ns += now_ns() - start;
    return 1;
}

static void gate_begin(u64 record, const u64* queue_slot, const u64* label_slot) {
    memset(&tl_gate, 0, sizeof tl_gate);
    u64 queue = __atomic_load_n(queue_slot, __ATOMIC_ACQUIRE);
    u64 label = __atomic_load_n(label_slot, __ATOMIC_ACQUIRE);
    if (!queue || !label || (label & 3) || !d1_mem_valid(label, 4)) return;
    tl_gate.queue_slot = queue_slot;
    tl_gate.label_slot = label_slot;
    tl_gate.queue = queue;
    tl_gate.record = record;
    tl_gate.label = label;
    tl_gate.target = __atomic_load_n((const u32*)(queue + 0xBC), __ATOMIC_ACQUIRE);
    if (g_guest_timing) atomic_store_explicit(&g_gate_addr, label, memory_order_relaxed);
}
#endif

// A packet about to be reused no longer stands for the frame being waited for.
static void input_packet_new(u64 packet) {
#ifdef __linux__
    if (!packet || !g_guest_timing) return;
    pthread_mutex_lock(&g_input_lock);
    if (packet == atomic_load_explicit(&g_world_gate_packet, memory_order_relaxed))
        atomic_store_explicit(&g_world_gate_packet, 0, memory_order_release);
    if (g_late_extract && (packet == g_extract.building || packet == g_extract.rendering)) {
        if (packet == g_extract.building) g_extract.building = 0;
        extract_finish(0, 0, 0);
    }
    pthread_mutex_unlock(&g_input_lock);
#else
    (void)packet;
#endif
}

static void input_mark(u64 key, unsigned stage) {
    if (!key || !g_guest_timing) return;
#ifdef __linux__
    pthread_mutex_lock(&g_input_lock);
    if (g_late_extract) extract_mark(key, stage, now_ns());
    pthread_mutex_unlock(&g_input_lock);
#else
    (void)stage;
#endif
}

static u64 render_packet(void) {
    return __atomic_load_n((const u64*)(EB + VA_RENDER_PACKET), __ATOMIC_ACQUIRE);
}

// 0x7DCEC0 publishes RAX into the guest queue before incrementing its tail.
// Only the flip path sets r14d. The consumer at 0x7DD183 loads that record
// into r12 and passes &record->dcb[0] (0x7DD40A) to SubmitAndFlip (0x7DD43E).
static void input_queue_record(u64 record, u32 flip) {
    if (flip && record && tl_in_world_flip) tl_world_gate.record = record;
}

void d1_flip_submitted(u64 dcb_array, u64 gnm_ns) {
#ifdef __linux__
    if (g_guest_timing && tl_in_world_flip && tl_world_gate.end && dcb_array == tl_world_gate.record + 0x30) {
        pthread_mutex_lock(&g_input_lock);
        tl_world_gate.gnm_ns = gnm_ns;
        g_producer = (typeof(g_producer)){.gnm_ns = gnm_ns};
        pthread_mutex_unlock(&g_input_lock);
    }
#else
    (void)dcb_array, (void)gnm_ns;
#endif
}

// Phase 1: Camera + Shader time interpolation (FP + 3rd-person orbit pivot)
typedef struct {
    float pos[3], fwd[3], up[3], fov, fp_fov, dof[3];
    float pivot[3], arm_len, col_frac;
    int has_pivot;
} CamPose;
typedef struct {
    float pivot[3], arm_len, col_frac;
    int valid;
} ObsPivot;
static u8 g_obs_lock;
static ObsPivot g_obs_pivot;
static int g_obs_seen;  // game main thread only: the observer update passed its 3P join
static CamPose g_cam_prev, g_cam_cur;
static u32 g_cam_ticks, g_cam_snaps_seen, g_cam_span = 1, g_cam_tick;
static int g_cam_have, g_cam_quarantine, g_cam_was_fp;
static float g_span_yaw, g_span_pitch;  // Stage 3: mouse angles absorbed into (g_cam_cur - g_cam_prev)
static float g_3p_yaw_gain = 1.0f, g_3p_pitch_gain = 1.0f;
static int g_build_lock;
static __thread CamPose tl_blend, tl_live;
static __thread struct {
    u64 generation;
    float yaw, pitch;
    u64 director;
    int refresh;
    int is_3p;
} tl_late;
static __thread int tl_serve, tl_have_late, tl_in_build_view;
static __thread u64 tl_view_packet;
static __thread u64 tl_out[3];
static __thread u64 tl_vis_out;

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}
static void norm3(float v[3]) {
    float l = sqrtf(dot3(v, v));
    if (l > 1e-12f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// Phase 4 late-latched rotation in right-handed Z-up world space: yaw around +Z, then pitch around
// horizontal local right (preserving any camera roll and respecting Destiny's +-1.4922565 pitch clamp).
static void rodrigues3(const float v[3], const float axis[3], float c, float s, float out[3]) {
    float k[3];
    cross3(axis, v, k);
    float d = dot3(axis, v) * (1.0f - c);
    for (int i = 0; i < 3; i++) out[i] = v[i] * c + k[i] * s + axis[i] * d;
}

// Return whether pitch actually moved after the hard stop.
static int rotate_cam_late_ex(CamPose* p, float dyaw, float dpitch, int orbit_pivot) {
    int pitched = 0;
    float arm[3] = {0.0f, 0.0f, 0.0f};
    float arm_len = 0.0f;
    if (orbit_pivot && p->has_pivot) {
        for (int i = 0; i < 3; i++) arm[i] = p->pos[i] - p->pivot[i];
        arm_len = sqrtf(dot3(arm, arm));
        if (!(arm_len > 0.05f && arm_len < 60.0f)) orbit_pivot = 0;
        // When collision raycast pulled the camera in, bound per-frame late orbit delta
        // so an extreme spike cannot swing behind nearby geometry before the next tick.
        if (orbit_pivot && p->col_frac > 0.0f && p->col_frac < 0.95f) {
            dyaw = clampf(dyaw, -0.65f, 0.65f);
            dpitch = clampf(dpitch, -0.45f, 0.45f);
        }
    }
    if (fabsf(dyaw) > 1e-6f) {
        float c = cosf(dyaw), s = sinf(dyaw);
        float fx = p->fwd[0] * c - p->fwd[1] * s, fy = p->fwd[0] * s + p->fwd[1] * c;
        float ux = p->up[0]  * c - p->up[1]  * s, uy = p->up[0]  * s + p->up[1]  * c;
        p->fwd[0] = fx; p->fwd[1] = fy;
        p->up[0]  = ux; p->up[1]  = uy;
        if (orbit_pivot) {
            float ax = arm[0] * c - arm[1] * s, ay = arm[0] * s + arm[1] * c;
            arm[0] = ax; arm[1] = ay;
        }
    }
    if (fabsf(dpitch) > 1e-6f) {
        float cur_p = asinf(clampf(p->fwd[2], -1.0f, 1.0f));
        // A camera already past the 3P limit stays where it is instead of jumping back to it.
        const float k_max_pitch = orbit_pivot ? fmaxf(1.35f, fabsf(cur_p)) : 1.4922565f;
        float new_p = clampf(cur_p + dpitch, -k_max_pitch, k_max_pitch);
        float dp = new_p - cur_p;
        if (fabsf(dp) > 1e-6f) {
            pitched = 1;
            static const float z_up[3] = {0.0f, 0.0f, 1.0f};
            float axis[3];
            cross3(p->fwd, z_up, axis);
            if (dot3(axis, axis) < 1e-6f) cross3(p->fwd, p->up, axis);
            norm3(axis);
            float c = cosf(dp), s = sinf(dp);
            float nf[3], nu[3];
            rodrigues3(p->fwd, axis, c, s, nf);
            rodrigues3(p->up,  axis, c, s, nu);
            memcpy(p->fwd, nf, 12);
            memcpy(p->up,  nu, 12);
            if (orbit_pivot) {
                float na[3];
                rodrigues3(arm, axis, c, s, na);
                memcpy(arm, na, 12);
            }
        }
    }
    norm3(p->fwd);
    float k = dot3(p->up, p->fwd);
    for (int i = 0; i < 3; i++) p->up[i] -= p->fwd[i] * k;
    norm3(p->up);
    if (orbit_pivot) {
        float cur_len = sqrtf(dot3(arm, arm));
        if (cur_len > 1e-6f) {
            float sc = arm_len / cur_len;
            for (int i = 0; i < 3; i++) arm[i] *= sc;
        }
        float min_z = -arm_len * 0.96f;
        if (arm[2] < min_z) arm[2] = min_z;
        for (int i = 0; i < 3; i++) p->pos[i] = p->pivot[i] + arm[i];
    }
    return pitched;
}

static int rotate_cam_late(CamPose* p, float dyaw, float dpitch) {
    return rotate_cam_late_ex(p, dyaw, dpitch, 0);
}

static int rotate_cam_late_3p(CamPose* p, float dyaw, float dpitch) {
    return rotate_cam_late_ex(p, dyaw, dpitch, 1);
}

static float wrap_angle_pi(float a) {
    const float k_pi = 3.14159265358979323846f;
    while (a > k_pi) a -= 2.0f * k_pi;
    while (a < -k_pi) a += 2.0f * k_pi;
    return a;
}

static int obs_pivot_active(void) {
    spin_lock(&g_obs_lock);
    int v = g_obs_pivot.valid;
    spin_unlock(&g_obs_lock);
    return v;
}

// Build 56578: observer_update (0x8EFAB0) joins at 0x8F1935 with r13 = *VA_CAMERA_PTR,
// [guest_rsp + 0x120..0x128] = world-space 3P focus point, [guest_rsp + 0x12C] = focus distance,
// and [r13 + CAM_COL_FRAC] = obstruction pullback fraction (0..1).
static void on_obs_post(const InterpRegs* r) {
    g_obs_seen = 1;
    u64 cam = r->r13;
    if (!cam || !d1_mem_valid(cam, CAM_VIS_OFF + CAM_VIS_LEN)) return;
    u64 guest_rsp = (u64)(uintptr_t)r + (u64)sizeof(InterpRegs) + 128ull;
    float focus[4] = {0};
    memcpy(focus, (const void*)(uintptr_t)(guest_rsp + 0x120ull), sizeof focus);
    float pos[3] = {0}, col_frac = 1.0f;
    memcpy(pos, (const void*)(cam + CAM_POS), 12);
    memcpy(&col_frac, (const void*)(cam + CAM_COL_FRAC), 4);
    float dist = focus[3];
    int ok = isfinite(focus[0]) && isfinite(focus[1]) && isfinite(focus[2]) &&
             isfinite(dist) && dist > 0.05f && dist < 50.0f &&
             isfinite(pos[0]) && isfinite(pos[1]) && isfinite(pos[2]);
    float arm_len = 0.0f;
    if (ok) {
        float dx = pos[0] - focus[0], dy = pos[1] - focus[1], dz = pos[2] - focus[2];
        arm_len = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!(arm_len > 0.05f && arm_len <= dist + 2.0f)) ok = 0;
    }
    if (!isfinite(col_frac) || col_frac <= 0.0f || col_frac > 1.0f) col_frac = 1.0f;
    spin_lock(&g_obs_lock);
    if (ok) {
        memcpy(g_obs_pivot.pivot, focus, 12);
        g_obs_pivot.arm_len = arm_len;
        g_obs_pivot.col_frac = col_frac;
        g_obs_pivot.valid = 1;
    } else {
        g_obs_pivot.valid = 0;
    }
    spin_unlock(&g_obs_lock);
}

// An observer update that never reached the join has no 3P focus: a scripted or other
// camera must not be turned around the last Guardian's pivot.
static void obs_update_done(void) {
    if (!g_obs_seen) {
        spin_lock(&g_obs_lock);
        g_obs_pivot.valid = 0;
        spin_unlock(&g_obs_lock);
    }
    g_obs_seen = 0;
}

// Convert the camera's forward, left, up basis to an xyzw quaternion.
// Pick the largest component so even a 180 degree turn is well conditioned.
static int camera_quat(const CamPose* cam, float q[4]) {
    float m[3][3];
    memcpy(m[0], cam->fwd, sizeof m[0]);
    cross3(cam->up, m[0], m[1]);
    if (dot3(m[0], m[0]) < 1e-6f || dot3(m[1], m[1]) < 1e-6f) return 0;
    norm3(m[0]);
    norm3(m[1]);
    cross3(m[0], m[1], m[2]);
    float tr = m[0][0] + m[1][1] + m[2][2];
    if (tr > 0.0f) {
        q[3] = 0.5f * sqrtf(1.0f + tr);
        float k = 0.25f / q[3];
        q[0] = (m[1][2] - m[2][1]) * k;
        q[1] = (m[2][0] - m[0][2]) * k;
        q[2] = (m[0][1] - m[1][0]) * k;
    } else {
        int i = m[1][1] > m[0][0] ? 1 : 0;
        if (m[2][2] > m[i][i]) i = 2;
        int j = (i + 1) % 3, k = (i + 2) % 3;
        q[i] = 0.5f * sqrtf(1.0f + m[i][i] - m[j][j] - m[k][k]);
        float scale = 0.25f / q[i];
        q[j] = (m[i][j] + m[j][i]) * scale;
        q[k] = (m[i][k] + m[k][i]) * scale;
        q[3] = (m[j][k] - m[k][j]) * scale;
    }
    return 1;
}

static void fp_frame(FpFrame* frame, const CamPose* live, const CamPose* view) {
    if (!camera_quat(live, frame->inv_live) || !camera_quat(view, frame->view)) {
        memset(frame, 0, sizeof *frame);
        return;
    }
    for (int i = 0; i < 3; ++i) frame->inv_live[i] = -frame->inv_live[i];
}

static void rotate_root(const float q[4], Xform* root) {
    float v[3], w[3];
    cross3(q, root->ps, v);
    cross3(q, v, w);
    for (int i = 0; i < 3; ++i) root->ps[i] += 2.0f * (q[3] * v[i] + w[i]);
    cross3(q, root->q, v);
    float scalar = q[3] * root->q[3] - dot3(q, root->q);
    for (int i = 0; i < 3; ++i) root->q[i] = q[3] * root->q[i] + q[i] * root->q[3] + v[i];
    root->q[3] = scalar;
}

static void read_cam(u64 cam, CamPose* p) {
    memset(p, 0, sizeof *p);
    memcpy(p->pos, (const void*)(cam + CAM_POS), 12);
    memcpy(p->fwd, (const void*)(cam + CAM_FWD), 12);
    memcpy(p->up,  (const void*)(cam + CAM_UP),  12);
    memcpy(&p->fov, (const void*)(cam + CAM_FOV), 4);
    memcpy(&p->fp_fov, (const void*)(cam + CAM_FP_FOV), 4);
    memcpy(p->dof, (const void*)(cam + CAM_DOF), 12);
    p->col_frac = 1.0f;
    if (g_obs_pivot_ok) {
        spin_lock(&g_obs_lock);
        if (g_obs_pivot.valid) {
            memcpy(p->pivot, g_obs_pivot.pivot, 12);
            p->arm_len = g_obs_pivot.arm_len;
            p->col_frac = g_obs_pivot.col_frac;
            p->has_pivot = 1;
        }
        spin_unlock(&g_obs_lock);
    }
}

static int cam_finite(const CamPose* p) {
    for (int i = 0; i < 3; i++)
        if (!isfinite(p->pos[i]) || !isfinite(p->fwd[i]) || !isfinite(p->up[i]) || !isfinite(p->dof[i]))
            return 0;
    if (!isfinite(p->fov) || !isfinite(p->fp_fov)) return 0;
    if (p->has_pivot) {
        for (int i = 0; i < 3; i++) if (!isfinite(p->pivot[i])) return 0;
        if (!isfinite(p->arm_len) || !isfinite(p->col_frac)) return 0;
    }
    return 1;
}

static int cam_jumped(const CamPose* a, const CamPose* b, u32 span) {
    float s = (float)(span ? span : 1);
    float d[3] = {b->pos[0] - a->pos[0], b->pos[1] - a->pos[1], b->pos[2] - a->pos[2]};
    float step2 = dot3(d, d);
    if (step2 > (2.5f * s) * (2.5f * s)) return 1;
    if (span < 2 && step2 > (1.0f * s) * (1.0f * s)) {
        float fa[3] = {a->fwd[0], a->fwd[1], a->fwd[2]};
        float fb[3] = {b->fwd[0], b->fwd[1], b->fwd[2]};
        norm3(fa); norm3(fb);
        if (dot3(fa, fb) < 0.0f) return 1;
    }
    // Allow rapid ADS zoom when the camera did not jump in world position;
    // keep the stricter 20 deg cut threshold if position also shifted.
    float fov_deg = step2 < 0.25f ? 60.0f : 20.0f;
    float fov_lim = (fabsf(a->fov) < 4.0f ? fov_deg * 0.017453292f : fov_deg) * s;
    if (fabsf(b->fov - a->fov) > fov_lim) return 1;
    return 0;
}

static void blend_cam(const CamPose* a, const CamPose* b, float t, CamPose* out) {
    for (int i = 0; i < 3; i++) {
        out->pos[i] = a->pos[i] + (b->pos[i] - a->pos[i]) * t;
        out->fwd[i] = a->fwd[i] + (b->fwd[i] - a->fwd[i]) * t;
        out->up[i]  = a->up[i]  + (b->up[i]  - a->up[i])  * t;
        out->dof[i] = a->dof[i] + (b->dof[i] - a->dof[i]) * t;
    }
    out->fov = a->fov + (b->fov - a->fov) * t;
    out->fp_fov = (a->fp_fov > 0.0f && b->fp_fov > 0.0f) ? (a->fp_fov + (b->fp_fov - a->fp_fov) * t) : b->fp_fov;
    if (a->has_pivot && b->has_pivot) {
        for (int i = 0; i < 3; i++) out->pivot[i] = a->pivot[i] + (b->pivot[i] - a->pivot[i]) * t;
        out->arm_len = a->arm_len + (b->arm_len - a->arm_len) * t;
        out->col_frac = a->col_frac + (b->col_frac - a->col_frac) * t;
        out->has_pivot = 1;
    } else {
        memcpy(out->pivot, b->pivot, 12);
        out->arm_len = b->arm_len;
        out->col_frac = b->col_frac;
        out->has_pivot = b->has_pivot;
    }
    if (dot3(out->fwd, out->fwd) < 1e-6f) memcpy(out->fwd, b->fwd, 12);
    if (dot3(out->up, out->up) < 1e-6f) memcpy(out->up, b->up, 12);
    norm3(out->fwd);
    float k = dot3(out->up, out->fwd);
    for (int i = 0; i < 3; i++) out->up[i] -= out->fwd[i] * k;
    norm3(out->up);
}

enum { ORDER_NONE, ORDER_ON_TIME, ORDER_LATE, ORDER_NO_TICK };
static int extract_order(u64 p, const u8* rec, u32 ticks_now) {
    u32 at_run = 0, now = 0;
    if (!rec[REC_TICK] || !rec[REC_LAST] || !pub_any(p) || !pub_serial(p, &at_run) || !frame_serial(&now))
        return ORDER_NONE;
    if ((now & 0xFFu) == at_run) return ORDER_ON_TIME;
    return diff24(ticks_now & PUB_MASK, pub_tick(p)) != 0 ? ORDER_LATE : ORDER_NO_TICK;
}

// Advance the older endpoint by the full mouse rotation already consumed
// by simulation. Only recoil, bob and other residual motion need blending.
// Blending directions first and adding (1-t)*yaw afterwards is nonlinear and
// can even pass through a zero vector on a half turn. In 3rd-person, orbit
// prev around prev.pivot so the Guardian/Sparrow remains centered.
static void blend_mouse_cam(const CamPose* prev, const CamPose* cur, float t,
                            float yaw, float pitch, CamPose* out) {
    CamPose aligned = *prev;
    if (yaw != 0.0f || pitch != 0.0f) {
        if (aligned.has_pivot && cur->has_pivot)
            rotate_cam_late_3p(&aligned, yaw, pitch);
        else
            rotate_cam_late(&aligned, yaw, pitch);
    }
    blend_cam(&aligned, cur, t, out);
}

static int first_person_view(u64 cam, float fp_fov) {
    u32 vis_mode = *(const u32*)(cam + CAM_VIS_OFF);
    return (vis_mode == 0 || vis_mode == 2) && fp_fov > 0.0f;
}

static void camera_update(u64 cam, const u8* rec, u32 ticks_now, float alpha, FpFrame* fp) {
    CamPose now;
    read_cam(cam, &now);
    if (!cam_finite(&now)) return;
    int is_fp = first_person_view(cam, now.fp_fov);
    if (is_fp) now.has_pivot = 0;
    u64 p = __atomic_load_n(&g_dir_pub, __ATOMIC_ACQUIRE);
    u32 snaps = __atomic_load_n(&g_dir_snap_count, __ATOMIC_RELAXED);
    int order = extract_order(p, rec, ticks_now);
    if (order != ORDER_NONE) cnt_add(&c_order[order - 1], 1);
    if (__atomic_load_n(&g_dir_stalled, __ATOMIC_ACQUIRE)) {
        g_cam_have = 0;
        g_span_yaw = g_span_pitch = 0.0f;
        g_3p_yaw_gain = g_3p_pitch_gain = 1.0f;
        d1_mouse_latch_tick(NULL, NULL, 1);
        return;
    }
    u32 total = pub_total(p);
    if (!g_cam_have) {
        g_cam_prev = g_cam_cur = now;
        g_cam_have = g_cam_quarantine = 1;
        g_cam_was_fp = is_fp;
        g_cam_ticks = total; g_cam_tick = pub_tick(p); g_cam_snaps_seen = snaps; g_cam_span = 1;
        g_span_yaw = g_span_pitch = 0.0f;
        g_3p_yaw_gain = g_3p_pitch_gain = 1.0f;
        d1_mouse_latch_tick(NULL, NULL, 1);
        cnt_add(&c_cam_snaps, 1);
    } else if (total != g_cam_ticks) {
        u32 span = (total - g_cam_ticks) & PUB_MASK;
        if (!span) span = 1;
        int mode_changed = g_late_latch_3p_on && is_fp != g_cam_was_fp;
        g_cam_was_fp = is_fp;
        if (snaps != g_cam_snaps_seen || mode_changed || cam_jumped(&g_cam_cur, &now, span)) {
            g_cam_prev = g_cam_cur = now;
            g_cam_quarantine = 1;
            g_span_yaw = g_span_pitch = 0.0f;
            g_3p_yaw_gain = g_3p_pitch_gain = 1.0f;
            d1_mouse_latch_tick(NULL, NULL, 1);
            cnt_add(&c_cam_snaps, 1);
        } else if (g_cam_quarantine) {
            g_cam_prev = g_cam_cur = now;
            g_cam_quarantine = 0;
            g_span_yaw = g_span_pitch = 0.0f;
            g_3p_yaw_gain = g_3p_pitch_gain = 1.0f;
            d1_mouse_latch_tick(NULL, NULL, 1);
        } else {
            g_cam_prev = g_cam_cur;
            g_cam_cur = now;
            d1_mouse_latch_tick(&g_span_yaw, &g_span_pitch, 0);
            float cur_p = asinf(clampf(g_cam_cur.fwd[2], -1.0f, 1.0f));
            float prev_p = asinf(clampf(g_cam_prev.fwd[2], -1.0f, 1.0f));
            float act_dp = cur_p - prev_p;
            if (!is_fp && now.has_pivot && g_cam_prev.has_pivot) {
                // Measure actual 3P camera tracking ratio against consumed mouse angles
                // so spring-damped vehicle cameras (Sparrow) or tighter 3P pitch clamps
                // never overshoot or snap back at 30 Hz tick boundaries.
                float cur_y = atan2f(g_cam_cur.fwd[1], g_cam_cur.fwd[0]);
                float prev_y = atan2f(g_cam_prev.fwd[1], g_cam_prev.fwd[0]);
                float act_dy = wrap_angle_pi(cur_y - prev_y);
                if (fabsf(g_span_yaw) > 0.015f) {
                    float ry = clampf(act_dy / g_span_yaw, 0.0f, 1.0f);
                    g_3p_yaw_gain = 0.5f * g_3p_yaw_gain + 0.5f * ry;
                }
                if (fabsf(g_span_pitch) > 0.015f) {
                    float rp = clampf(act_dp / g_span_pitch, 0.0f, 1.0f);
                    g_3p_pitch_gain = 0.5f * g_3p_pitch_gain + 0.5f * rp;
                }
                g_span_yaw *= g_3p_yaw_gain;
                g_span_pitch *= g_3p_pitch_gain;
            }
            // If pitch was clamped at the ceiling/floor, cap g_span_pitch to the pitch
            // change the camera actually made so pushing into the stop never overshoots.
            float stop_lim = is_fp ? 1.47f : 0.90f;
            if (fabsf(cur_p) > stop_lim) {
                if ((g_span_pitch > 0.0f && cur_p > 0.0f && g_span_pitch > act_dp) ||
                    (g_span_pitch < 0.0f && cur_p < 0.0f && g_span_pitch < act_dp))
                    g_span_pitch = act_dp;
            }
        }
        g_cam_ticks = total; g_cam_tick = pub_tick(p); g_cam_snaps_seen = snaps; g_cam_span = span;
    }
    float lead = 0.0f;
    if (order == ORDER_LATE) {
        s32 d = diff24(ticks_now & PUB_MASK, g_cam_tick);
        if (d > 0) { lead = (float)(d > 2 ? 2 : d); cnt_add(&c_order_held, 1); }
    }
    float t = ((float)g_cam_span - 1.0f + alpha + lead) / (float)g_cam_span;
    if (!(t >= 0.0f)) t = 0.0f;
    if (t > 1.0f) t = 1.0f;

    int have_blend = (t < 1.0f) && (memcmp(&g_cam_prev, &g_cam_cur, sizeof g_cam_prev) != 0);

    // Mouse counts already consumed by the director belong in both views.
    // Pending and in-flight counts are applied once to the world view below.
    float late_y = 0.0f, late_p = 0.0f;
    int is_3p_late = !is_fp && g_late_latch_3p_on && now.has_pivot;
    int mouse_active = 0;
    u64 generation = 0;
    if (g_late_latch_on && (is_fp || is_3p_late) && !g_cam_quarantine) {
        float py, pp, ify, ifp;
        generation = d1_mouse_pending_angles(&py, &pp, &ify, &ifp, &mouse_active);
        if (mouse_active) {
            if (is_3p_late) {
                late_y = (ify + py) * g_3p_yaw_gain;
                late_p = (ifp + pp) * g_3p_pitch_gain;
            } else {
                late_y = ify + py;
                late_p = ifp + pp;
            }
        }
    }
    int refresh = g_mouse_refresh && is_fp && mouse_active && d1_render_cap() > 0;
    if (have_blend) {
        blend_mouse_cam(&g_cam_prev, &g_cam_cur, t, mouse_active ? g_span_yaw : 0.0f,
                        mouse_active ? g_span_pitch : 0.0f, &tl_blend);
        cnt_add(&c_cam_blends, 1);
    } else {
        tl_blend = now;
    }
    if (is_fp) fp_frame(fp, &now, &tl_blend);
    // Build and copy the unrotated FP view using exactly the camera stashed
    // for the weapon. Arm the capped refresh even if the mouse is idle now.
    int have_late = refresh || fabsf(late_y) > 1e-6f || fabsf(late_p) > 1e-6f;
    if (!have_blend && !have_late) return;
    tl_live = now;
    tl_serve = have_blend;
    tl_have_late = have_late;
    if (tl_have_late) tl_late = (typeof(tl_late)){generation, late_y, late_p, p, refresh, is_3p_late};
}

// 56578: the weapon view was copied at 0x814AD0. H_VIEW_FP (0x814ADD)
// is the last existing rebuild point before distribution to render passes
// at 0x814B58. Never change matrices once visibility work can consume them.
static int prepare_world_view(void) {
    if (!tl_have_late) return 0;
    tl_have_late = 0;
    if (tl_late.refresh) {
        cnt_add(&c_mouse_checks, 1);
        float yaw = tl_late.yaw, pitch = tl_late.pitch;
        if (tl_late.director != __atomic_load_n(&g_dir_pub, __ATOMIC_ACQUIRE) ||
            !d1_mouse_refresh_angles(tl_late.generation, &tl_late.yaw, &tl_late.pitch))
            cnt_add(&c_mouse_fallback, 1);
        else if (yaw != tl_late.yaw || pitch != tl_late.pitch)
            cnt_add(&c_mouse_changed, 1);
    }
    if (fabsf(tl_late.yaw) <= 1e-6f && fabsf(tl_late.pitch) <= 1e-6f) return 0;
    if (tl_late.is_3p)
        rotate_cam_late_3p(&tl_blend, tl_late.yaw, tl_late.pitch);
    else
        rotate_cam_late(&tl_blend, tl_late.yaw, tl_late.pitch);
    tl_serve = 1;
    cnt_add(&c_cam_late, 1);
    if (tl_late.is_3p) cnt_add(&c_cam_late_3p, 1);
    return 1;
}

static void on_view_fp(void) {
    if (prepare_world_view()) {
        u64 fn = 0;
        memcpy(&fn, (const void*)(EB + VA_VIEW_BUILD_FN), 8);
        if (fn && d1_module_by_addr(fn)) {
            PS4_SYSV_ABI void (*build_view)(u64) = (PS4_SYSV_ABI void (*)(u64))(uintptr_t)fn;
            build_view(EB + VA_MAIN_VIEW);
        }
        return;
    }
    if (!g_phase2_fp_ok) tl_serve = 0;
}

static void on_view_before(InterpRegs* r) {
    tl_view_alpha_valid = 0;
    tl_view_packet = r->rdi;
    const u8* rec = frame_record();
    s32 due = 0;
    memcpy(&due, rec + REC_DUE, 4);
    cnt_add(&c_frames, 1);
    cnt_add(&c_due[due < 0 ? 0 : due > 3 ? 3 : due], 1);
    u64 now = now_ns();
    maybe_report(now);
    u32 ticks_now = 0;
    float h = tick_h(&ticks_now);
    int stalled = __atomic_load_n(&g_dir_stalled, __ATOMIC_ACQUIRE);
    int has_last = rec[REC_LAST] != 0;
    float raw_kf = kept_fraction();
    float pkt_alpha;
    u64 wait_ns = tl_extract_wait_ns;
    tl_extract_wait_ns = 0;
    if (g_wall_alpha_on) {
        int paused = guest_paused();
        float scale = sim_time_scale();
        spin_lock(&g_wall_alpha_lock);
        wall_alpha_note_wait(&g_wall_alpha, wait_ns, h);
        pkt_alpha = wall_alpha_eval(&g_wall_alpha, ticks_now, h, scale, raw_kf, paused, stalled, has_last, now);
        spin_unlock(&g_wall_alpha_lock);
    } else {
        pkt_alpha = (stalled || !has_last) ? 1.0f : raw_kf;
    }
    tl_view_alpha = pkt_alpha;
    tl_view_alpha_valid = 1;
    atomic_store_explicit(&g_view_phase_packed, pack_view_phase(ticks_now, pkt_alpha), memory_order_release);
    atomic_store_explicit(&g_view_phase_valid, 1, memory_order_release);
    FpFrame fp = {0};
    tl_serve = 0;
    tl_have_late = 0;
    u64 cam = gptr_fast(VA_CAMERA_PTR, CAM_VIS_OFF + CAM_VIS_LEN);
    if (cam && !__atomic_exchange_n(&g_build_lock, 1, __ATOMIC_ACQUIRE)) {
        camera_update(cam, rec, ticks_now, pkt_alpha, &fp);
        __atomic_store_n(&g_build_lock, 0, __ATOMIC_RELEASE);
    }
    pkt_stash_put(r->rdi, rec, ticks_now, pkt_alpha, &fp);
}

static void on_getter_after(void) {
    if (!tl_serve || !tl_out[0] || !tl_out[1] || !tl_out[2]) return;
    float* pos = (float*)tl_out[0];
    float* fwd = (float*)tl_out[1];
    float* up  = (float*)tl_out[2];
    if (memcmp(pos, tl_live.pos, 12) || memcmp(fwd, tl_live.fwd, 12) || memcmp(up, tl_live.up, 12)) return;
    memcpy(pos, tl_blend.pos, 12);
    memcpy(fwd, tl_blend.fwd, 12);
    memcpy(up,  tl_blend.up,  12);
    cnt_add(&c_cam_served, 1);
}

static void on_fov_after(float* x) {
    if (!tl_serve) return;
    if (memcmp(&x[0], &tl_live.fov, 4) == 0) x[0] = tl_blend.fov;
}

static void on_vis_after(void) {
    u64 vis = tl_vis_out;
    tl_vis_out = 0;
    if (!tl_serve || !vis || !d1_mem_valid(vis, 0x18)) return;
    u8* v = (u8*)vis;
    if (memcmp(v + 0x04, &tl_live.fov, 4) == 0)
        memcpy(v + 0x04, &tl_blend.fov, 4);
    if (tl_live.fp_fov > 0.0f && tl_blend.fp_fov > 0.0f && memcmp(v + 0x08, &tl_live.fp_fov, 4) == 0)
        memcpy(v + 0x08, &tl_blend.fp_fov, 4);
    else if (memcmp(v + 0x08, &tl_live.fov, 4) == 0)
        memcpy(v + 0x08, &tl_blend.fov, 4);
    if (memcmp(v + 0x0C, &tl_live.dof[1], 4) == 0) memcpy(v + 0x0C, &tl_blend.dof[1], 4);
    if (memcmp(v + 0x10, &tl_live.dof[2], 4) == 0) memcpy(v + 0x10, &tl_blend.dof[2], 4);
    if (memcmp(v + 0x14, &tl_live.dof[0], 4) == 0) memcpy(v + 0x14, &tl_blend.dof[0], 4);
}

typedef struct {
    int valid;
    u32 last_tick;
    double last_cont;
    u64 last_ns;
} ShaderTimeState;

static u8 g_time_lock;
static int g_wind_fix = 1;  // D1_NO_WIND_FIX=1: shader time and gusts as before
static ShaderTimeState g_shader_time;

static float wrap_time_add(float base, float add, float period) {
    double v = (double)base + (double)add;
    if (period > 0.0f) {
        double p = (double)period;
        if (v >= p) v = fmod(v, p);
        else if (v < 0.0) {
            v = fmod(v, p);
            if (v < 0.0) v += p;
        }
    }
    return (float)v;
}

// Compute a monotonic continuous fractional offset (seconds) on top of 0x82F460's integer
// sim_tick so SpeedTree::CWind::Advance (0x12830) and shader time never step backwards when
// X2 races Game:Main's sim_tick / kept_fraction updates or transitions into pause/stall.
static float shader_time_step(ShaderTimeState* st, u32 sim_tick, float h, float alpha,
                              int stalled, u64 now) {
    if (!(h > 0.001f && h < 0.1f)) h = 1.0f / 30.0f;
    if (!(alpha >= 0.0f)) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    double raw = (double)sim_tick + (stalled ? 0.0 : (double)alpha);
    double cont = raw;
    if (st->valid) {
        s32 dtick = (s32)(sim_tick - st->last_tick);
        if (dtick >= -1 && dtick <= 4) {
            double wall_ticks = 0.0;
            if (now > st->last_ns) {
                wall_ticks = (double)(now - st->last_ns) * 1e-9 / (double)h;
                if (wall_ticks > 2.0) wall_ticks = 2.0;
            }
            if (stalled) {
                cont = st->last_cont > (double)sim_tick ? st->last_cont : (double)sim_tick;
            } else if (dtick > 0 && raw > st->last_cont + wall_ticks + 0.50 && wall_ticks < 0.75) {
                // sim_tick bumped before kept_fraction() wrapped from ~0.85..0.99 to ~0.05:
                // advance smoothly by elapsed wall time instead of leaping +1 tick early.
                double est = st->last_cont + wall_ticks;
                double lo = (double)sim_tick;
                double hi = (double)sim_tick + 0.999;
                if (est < lo) est = lo;
                if (est > hi) est = hi;
                cont = est > st->last_cont ? est : st->last_cont;
            } else if (raw < st->last_cont) {
                // kept_fraction() wrapped before sim_tick incremented, or REC_LAST dropped:
                // never step shader time backwards (negative dt breaks SpeedTree::CWind).
                double cap = (double)sim_tick + 1.0;
                double est = st->last_cont + (wall_ticks < 0.5 ? wall_ticks : 0.5);
                cont = est < cap ? est : cap;
                if (cont < st->last_cont) cont = st->last_cont;
            }
        }
    }
    st->valid = 1;
    st->last_tick = sim_tick;
    st->last_cont = cont;
    st->last_ns = now;
    double delta_ticks = cont - (double)sim_tick;
    if (delta_ticks < 0.0) delta_ticks = 0.0;
    if (delta_ticks > 2.0) delta_ticks = 2.0;
    return (float)(delta_ticks * (double)h);
}

static float wind_gust_threshold(float dt, float freq, float rand_val) {
    if (!(dt > 0.0f) || !(freq > 0.0f) || !isfinite(dt) || !isfinite(freq))
        return isfinite(rand_val) ? rand_val - 1.0f : -1.0f;
    float scale = dt * 30.0f;
    if (scale > 1.0f) scale = 1.0f;
    return dt * freq * 0.01f * scale;
}

static void on_wind_gust(const InterpRegs* r, float* x) {
    if (!r->rbx || !d1_mem_valid(r->rbx + 0x500, 0x34)) {
        x[8] = x[0] - 1.0f;
        return;
    }
    float freq = 0.0f, dt = 0.0f;
    memcpy(&freq, (const void*)(r->rbx + 0x500), 4);
    memcpy(&dt, (const void*)(r->rbx + 0x530), 4);
    x[8] = wind_gust_threshold(dt, freq, x[0]);
}

static __thread u64 tl_time_block;
static void on_time_after(void) {
    int have_va = tl_view_alpha_valid;
    tl_view_alpha_valid = 0;
    if (!tl_time_block || !d1_mem_valid(tl_time_block, TIME_WRAP_D + 4)) { tl_time_block = 0; return; }
    u8* t = (u8*)tl_time_block;
    u32 sim_tick = 0;
    float h = 0.0f, a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f;
    memcpy(&sim_tick, t, 4);
    memcpy(&h, t + 4, 4);
    memcpy(&a, t + TIME_WRAP_A, 4); memcpy(&b, t + TIME_WRAP_B, 4);
    memcpy(&c, t + TIME_WRAP_C, 4); memcpy(&d, t + TIME_WRAP_D, 4);
    int dir_stalled = __atomic_load_n(&g_dir_stalled, __ATOMIC_ACQUIRE);
    if (!g_wind_fix && dir_stalled) { tl_time_block = 0; return; }
    if (g_wind_fix && !sim_tick && a == 0.0f && b == 0.0f && c == 0.0f) {
        spin_lock(&g_time_lock);
        g_shader_time.valid = 0;
        spin_unlock(&g_time_lock);
        tl_time_block = 0;
        return;
    }
    if (!(h > 0.001f && h < 0.1f)) h = tick_h(NULL);
    int stalled = dir_stalled || guest_paused();
    const u8* rec = frame_record();
    float alpha = (g_wall_alpha_on && have_va) ? tl_view_alpha
                : (rec[REC_LAST] ? kept_fraction() : 1.0f);
    u64 now = now_ns();
    float add = alpha * tick_h(NULL);
    if (g_wind_fix) {
        spin_lock(&g_time_lock);
        add = shader_time_step(&g_shader_time, sim_tick, h, alpha, stalled, now);
        spin_unlock(&g_time_lock);
    }
    int d_eq_a = memcmp(&a, &d, 4) == 0;
    a = wrap_time_add(a, add, g_wind_fix ? 28800.0f : 0.0f);
    b = wrap_time_add(b, add, g_wind_fix ? 420.0f : 0.0f);
    c = wrap_time_add(c, add, g_wind_fix ? 1.0f : 0.0f);
    memcpy(t + TIME_WRAP_A, &a, 4); memcpy(t + TIME_WRAP_B, &b, 4); memcpy(t + TIME_WRAP_C, &c, 4);
    if (d_eq_a) memcpy(t + TIME_WRAP_D, &a, 4);
    tl_time_block = 0;
}

// ------------------------------------------------------------------------------------------
// Phase 2: Skinned objects, first-person weapon, and rigid object transform interpolation
typedef struct {
    u8 lock;
    u8 valid;
    u8 quarantine;
    u8 have_root;
    u32 handle;
    u32 last_tick;
    u32 prev_tick;
    u32 count;
    u32 cap;
    Xform prev_root, cur_root;
    Xform* prev_nodes;
    Xform* cur_nodes;
} SkinSlot;

static SkinSlot g_skin[MAX_SLOTS];
static SkinSlot g_fp_twin[MAX_SLOTS];

static float rigid_alpha(u32* ticks_out) {
    u32 cur_tick = 0;
    tick_h(&cur_tick);
    if (ticks_out) *ticks_out = cur_tick;
    if (__atomic_load_n(&g_dir_stalled, __ATOMIC_ACQUIRE)) return 1.0f;
    if (g_wall_alpha_on) {
        u32 vt = 0;
        float va = 1.0f;
        if (load_view_phase(cur_tick, &vt, &va)) {
            if (ticks_out) *ticks_out = vt;
            return va;
        }
    }
    const u8* rec = frame_record();
    return rec[REC_LAST] ? kept_fraction() : 1.0f;
}

// ------------------------------------------------------------------------------------------
// World-to-screen HUD / enemy nameplate projection synchronization & 3D interpolation.
// 1) Synchronize X4 CUI update (0x80697E -> 0x8B6880) on X2 view completion (H_X2_VIEW_AFTER)
//    so 0x98C5A0 always copies the current interpolated + late-latched VA_MAIN_VIEW matrix.
// 2) Interpolate 30 Hz enemy 3D world positions in c_cui_thud_indicator_panel (0xA69975)
//    on the local stack copy [rbp-0x1A0] using rigid_alpha() without mutating 30 Hz sim data.
static _Atomic u64 g_x2_done_packet;
static _Atomic u32 g_x2_done_seq;
static _Atomic int g_x4_sync = 1;
static _Atomic u32 g_x4_misses;

static void x2_view_publish_done(u64 packet) {
    if (!packet) return;
    atomic_store_explicit(&g_x2_done_packet, packet, memory_order_release);
    atomic_fetch_add_explicit(&g_x2_done_seq, 1, memory_order_release);
#ifdef __linux__
    syscall(SYS_futex, &g_x2_done_seq, FUTEX_WAKE_PRIVATE, INT_MAX, NULL, NULL, 0);
#endif
}

static void x2_view_invalidate(u64 packet) {
    if (!packet) return;
    u64 cur = atomic_load_explicit(&g_x2_done_packet, memory_order_acquire);
    if (cur == packet) {
        atomic_compare_exchange_strong_explicit(&g_x2_done_packet, &cur, 0,
                                                memory_order_acq_rel, memory_order_relaxed);
    }
}

static void on_cui_x4_before(u64 packet) {
#ifdef __linux__
    if (!g_hud_proj_sync || !atomic_load(&g_x4_sync) || !packet || tl_in_build_view) return;
    // Run as a helper job inside the counter gate: X2 may be waiting for this very gate.
    if (tl_in_world_flip || tl_gate.record || tl_gate.label) return;
    if (__atomic_load_n(&g_dir_stalled, __ATOMIC_ACQUIRE)) return;
    if (!d1_mem_valid(packet + 0x1FC48, 1)) return;
    if (*(const volatile u8*)(packet + 0x1FC48) == 0) return; // X2 skips view build when 0
    if (atomic_load_explicit(&g_x2_done_packet, memory_order_acquire) == packet) {
        atomic_store(&g_x4_misses, 0);
        return;
    }
    u64 start = now_ns();
    u64 deadline = start + 25000000ull; // bounded safety cap: never deadlock if X2 skips
    struct timespec until = {(time_t)(deadline / 1000000000ull), (long)(deadline % 1000000000ull)};
    cnt_add(&c_hud_waits, 1);
    for (;;) {
        u32 seq = atomic_load_explicit(&g_x2_done_seq, memory_order_acquire);
        if (atomic_load_explicit(&g_x2_done_packet, memory_order_acquire) == packet) break;
        if (now_ns() >= deadline) break;
        long r = syscall(SYS_futex, &g_x2_done_seq, FUTEX_WAIT_BITSET_PRIVATE, seq,
                         &until, NULL, FUTEX_BITSET_MATCH_ANY);
        if (r && errno == ETIMEDOUT) break;
    }
    // Jobs in another order than expected would cost every frame the whole wait.
    if (atomic_load_explicit(&g_x2_done_packet, memory_order_acquire) == packet) {
        atomic_store(&g_x4_misses, 0);
    } else if (atomic_fetch_add(&g_x4_misses, 1) + 1 == 8) {
        atomic_store(&g_x4_sync, 0);
        d1_log("[interp] HUD X4 sync off: 8 waits in a row ran out");
    }
#else
    (void)packet;
#endif
}

enum { HUD_TARGET_SLOTS = 128 };
typedef struct {
    u8 lock;
    u8 valid;
    u8 quarantine;
    u32 obj_idx;
    u32 last_tick;
    u32 prev_tick;
    float prev_pos[3];
    float cur_pos[3];
} HudTargetSlot;

static HudTargetSlot g_hud_targets[HUD_TARGET_SLOTS];

static void hud_target_step(HudTargetSlot* s, u32 obj_idx, float pos[3], u32 tick_now, float alpha) {
    if (!isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2])) return;
    spin_lock(&s->lock);
    if (!s->valid || s->obj_idx != obj_idx) {
        s->valid = 1;
        s->quarantine = 1;
        s->obj_idx = obj_idx;
        s->prev_tick = s->last_tick = tick_now;
        memcpy(s->prev_pos, pos, 12);
        memcpy(s->cur_pos, pos, 12);
        spin_unlock(&s->lock);
        cnt_add(&c_hud_snaps, 1);
        return;
    }
    s32 dt = (s32)(tick_now - s->last_tick);
    if (dt < 0 && dt >= -2) {  // a late draw; further back is a new timeline
        spin_unlock(&s->lock);
        return;
    }
    if (dt) {
        u32 span = (u32)dt;
        if (dt < 0 || dt > 2 || pos_jumped(s->cur_pos, pos, span, 15.0f)) {
            s->quarantine = 1;
            s->prev_tick = s->last_tick = tick_now;
            memcpy(s->prev_pos, pos, 12);
            memcpy(s->cur_pos, pos, 12);
            spin_unlock(&s->lock);
            cnt_add(&c_hud_snaps, 1);
            return;
        }
        if (s->quarantine) {
            s->quarantine = 0;
            s->prev_tick = s->last_tick = tick_now;
            memcpy(s->prev_pos, pos, 12);
            memcpy(s->cur_pos, pos, 12);
            spin_unlock(&s->lock);
            return;
        }
        s->prev_tick = s->last_tick;
        s->last_tick = tick_now;
        memcpy(s->prev_pos, s->cur_pos, 12);
        memcpy(s->cur_pos, pos, 12);
    }
    if (!s->quarantine && alpha < 1.0f && s->last_tick != s->prev_tick) {
        u32 span = s->last_tick - s->prev_tick;
        float t = ((float)span - 1.0f + alpha) / (float)span;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        for (int i = 0; i < 3; i++)
            pos[i] = s->prev_pos[i] + (s->cur_pos[i] - s->prev_pos[i]) * t;
        cnt_add(&c_hud_blends, 1);
    }
    spin_unlock(&s->lock);
}

static void on_hud_enemy_after(const InterpRegs* r) {
    if (!g_hud_proj_sync || !r->rbp) return;
    u32 obj_idx = (u32)r->rax;
    if (obj_idx == 0xFFFFFFFFu) return;
    if (__atomic_load_n(&g_dir_stalled, __ATOMIC_ACQUIRE)) return;
    u32 tick_now = 0;
    float alpha = rigid_alpha(&tick_now);
    float* pos = (float*)(uintptr_t)(r->rbp - 0x1A0ull);
    HudTargetSlot* s = &g_hud_targets[(obj_idx * 2654435761u) & (HUD_TARGET_SLOTS - 1)];
    hud_target_step(s, obj_idx, pos, tick_now, alpha);
}

static void skin_slot_step(SkinSlot* s, u32 handle, Xform* root, Xform* nodes, u32 count,
                           u32 tick_now, float alpha, float jump_limit, u64* blend_cnt, u64* snap_cnt) {
    if (!nodes || !count || count > MAX_NODES) return;
    if (root && !xform_finite(root)) return;
    spin_lock(&s->lock);
    // Check order before identity: a delayed draw of a retired weapon must
    // never evict the new occupant of the same slot.
    s32 dtick = (s32)(tick_now - s->last_tick);
    if (s->valid && dtick < 0 && dtick >= -2) {
        spin_unlock(&s->lock);
        return;
    }
    if (count > s->cap) {
        u32 ncap = count < 64 ? 64 : count;
        Xform* np = realloc(s->prev_nodes, (size_t)ncap * sizeof(Xform));
        Xform* nc = realloc(s->cur_nodes,  (size_t)ncap * sizeof(Xform));
        if (!np || !nc) {
            if (np) s->prev_nodes = np;
            if (nc) s->cur_nodes = nc;
            s->valid = 0;
            spin_unlock(&s->lock);
            return;
        }
        s->prev_nodes = np;
        s->cur_nodes = nc;
        s->cap = ncap;
    }
    int has_root = root != NULL;
    size_t nbytes = (size_t)count * sizeof(Xform);
    if (!s->valid || s->handle != handle || s->count != count || s->have_root != has_root) {
        s->valid = 1;
        // Both endpoints now belong to this owner. The next tick already
        // provides a valid pair, including for a short-lived hand attachment.
        s->quarantine = 0;
        s->have_root = (u8)has_root;
        s->handle = handle;
        s->count = count;
        s->prev_tick = s->last_tick = tick_now;
        if (has_root) s->prev_root = s->cur_root = *root;
        memcpy(s->prev_nodes, nodes, nbytes);
        memcpy(s->cur_nodes, nodes, nbytes);
        if (snap_cnt) cnt_add(snap_cnt, 1);
        spin_unlock(&s->lock);
        return;
    }
    if (tick_now != s->last_tick) {
        int jumped = (dtick < -2 || dtick > 2) ||
                     (has_root && pos_jumped(s->cur_root.ps, root->ps, (u32)dtick, jump_limit));
        if (jumped) {
            s->quarantine = 1;
            s->prev_tick = s->last_tick = tick_now;
            if (has_root) s->prev_root = s->cur_root = *root;
            memcpy(s->prev_nodes, nodes, nbytes);
            memcpy(s->cur_nodes, nodes, nbytes);
            if (snap_cnt) cnt_add(snap_cnt, 1);
        } else if (s->quarantine) {
            s->quarantine = 0;
            s->prev_tick = s->last_tick = tick_now;
            if (has_root) s->prev_root = s->cur_root = *root;
            memcpy(s->prev_nodes, nodes, nbytes);
            memcpy(s->cur_nodes, nodes, nbytes);
        } else {
            s->prev_tick = s->last_tick;
            s->last_tick = tick_now;
            if (has_root) { s->prev_root = s->cur_root; s->cur_root = *root; }
            memcpy(s->prev_nodes, s->cur_nodes, nbytes);
            memcpy(s->cur_nodes, nodes, nbytes);
        }
    }
    u32 span = s->last_tick - s->prev_tick;
    if (span > 0 && span <= 2 && !s->quarantine && alpha < 1.0f) {
        float t = ((float)span - 1.0f + alpha) / (float)span;
        if (t >= 0.0f && t < 1.0f) {
            if (has_root) blend_xform(&s->prev_root, &s->cur_root, t, root);
            for (u32 i = 0; i < count; i++) {
                if (xform_finite(&s->prev_nodes[i]) && xform_finite(&s->cur_nodes[i]))
                    blend_xform(&s->prev_nodes[i], &s->cur_nodes[i], t, &nodes[i]);
            }
            if (blend_cnt) cnt_add(blend_cnt, 1);
        }
    }
    spin_unlock(&s->lock);
}

// 0x897FD9 and 0x898016 run after animation/cloth solve and FP twin fill,
// respectively. Both draw the same shared pose on the same packet clock.
static void on_prepare_skin(const InterpRegs* r, int twin) {
    if (twin) cnt_add(&c_fp_calls, 1);
    u64 acc = r->rdi, rec = r->rdx;
    if (!acc || !d1_mem_valid(acc, 0x6C) || !rec || !d1_mem_valid(rec, 0x50)) return;
    u32 slot = *(const u32*)(acc + 0x68);
    u64 pkt = *(const u64*)(r->rbp - 0x70);
    PoseSample sample;
    FpFrame fp;
    if (!pose_sample(pkt, slot, &sample, twin ? &fp : NULL)) {
        // Without the packet's owner and time, leave the native pose untouched.
        cnt_add(&c_pose_misses, 1);
        return;
    }
    u32 count = *(const u32*)(rec + 0x18);
    u64 nodes = *(const u64*)(rec + 0x20);
    if (!count || count > MAX_NODES || !nodes || !d1_mem_valid(nodes, count * sizeof(Xform))) return;
    Xform* root = (Xform*)(rec + 0x30);
    Xform local;
    if (twin) {
        // Never mix camera-relative history with untransformed poses. The
        // zero frame marks a missing, paused or non-first-person camera.
        if (dot3(fp.view, fp.view) + fp.view[3] * fp.view[3] == 0.0f || !xform_finite(root)) return;
        local = *root;
        rotate_root(fp.inv_live, &local);
        // 0x896D40 derives nodes 1..n-1 from the already blended parent
        // when +0x79 is set. Otherwise all nodes come from the raw FP packet.
        u64 parent = *(const u64*)(r->rbp - 0x50);
        if (parent && d1_mem_valid(parent + 0x79, 1) && *(const u8*)(parent + 0x79)) count = 1;
    }
    skin_slot_step(twin ? &g_fp_twin[slot] : &g_skin[slot], sample.owner,
                   twin ? &local : root, (Xform*)nodes, count, sample.tick, sample.alpha, 4.0f,
                   twin ? &c_fp_blends : &c_skin_blends, twin ? &c_fp_snaps : &c_skin_snaps);
    if (twin) {
        rotate_root(fp.view, &local);
        *root = local;
    }
}

typedef struct {
    u8 lock;
    u8 valid;
    u8 quarantine;
    u8 pad;
    u32 handle;
    u32 last_tick;
    u32 prev_tick;
    Xform prev;
    Xform cur;
} RigidSlot;

static RigidSlot g_rigid[MAX_SLOTS];
static __thread u32 tl_rigid_handle;
static __thread int tl_rigid_active;

static void rigid_slot_step(RigidSlot* s, u32 handle, Xform* xf, u32 tick_now, float alpha) {
    if (!xform_finite(xf)) return;
    spin_lock(&s->lock);
    s32 dtick = (s32)(tick_now - s->last_tick);
    if (s->valid && dtick < 0 && dtick >= -2) {
        spin_unlock(&s->lock);
        return;
    }
    if (!s->valid || s->handle != handle) {
        s->valid = 1;
        s->quarantine = 0; // the first two samples already have the same owner
        s->handle = handle;
        s->prev_tick = s->last_tick = tick_now;
        s->prev = s->cur = *xf;
        cnt_add(&c_rigid_snaps, 1);
        spin_unlock(&s->lock);
        return;
    }
    if (tick_now != s->last_tick) {
        if (dtick < -2 || dtick > 2 || pos_jumped(s->cur.ps, xf->ps, (u32)dtick, 7.5f)) {
            s->quarantine = 1;
            s->prev_tick = s->last_tick = tick_now;
            s->prev = s->cur = *xf;
            cnt_add(&c_rigid_snaps, 1);
        } else if (s->quarantine) {
            s->quarantine = 0;
            s->prev_tick = s->last_tick = tick_now;
            s->prev = s->cur = *xf;
        } else {
            s->prev_tick = s->last_tick;
            s->last_tick = tick_now;
            s->prev = s->cur;
            s->cur = *xf;
        }
    }
    u32 span = s->last_tick - s->prev_tick;
    if (span > 0 && span <= 2 && !s->quarantine && alpha < 1.0f) {
        float t = ((float)span - 1.0f + alpha) / (float)span;
        if (t >= 0.0f && t < 1.0f) {
            blend_xform(&s->prev, &s->cur, t, xf);
            cnt_add(&c_rigid_blends, 1);
        }
    }
    spin_unlock(&s->lock);
}

// 56578: 0x868A30 copies the simulation transform heap to the extract
// job's separate heap before iterating particle systems. At 0x868CB8,
// 0x8675C0 has finished resolving attachments and the records have not yet
// been published (0x868F98). r15 is the slot, r12d the generation token
// compared at 0x868C7F. 0x87D32F sizes the pool, 0x87D4E3 the copy.
enum { PARTICLE_SYSTEMS = 512, PARTICLE_HEAP = 0x33000 };
typedef struct {
    u8 lock, valid, pair, varying;
    u32 generation, parent, offset, tick;
    float prev[3], cur[3];
} EmitterPoint;
static EmitterPoint g_emitters[PARTICLE_SYSTEMS][2];

// Only interpolate position. Keep the game's orientation, scale, spawn
// attributes and particle simulation untouched. A point already changing
// between extracts of the same tick must retain its own per-frame motion.
static int emitter_step(EmitterPoint* s, u32 generation, u32 parent, u32 offset,
                        u32 tick, float alpha, float pos[3]) {
    for (int i = 0; i < 3; i++) if (!isfinite(pos[i])) return 0;
    spin_lock(&s->lock);
    s32 dt = (s32)(tick - s->tick);
    int blended = 0;
    if (s->valid && dt < 0 && dt >= -2) goto done;
    if (!s->valid || dt < 0 || dt > 1 || s->generation != generation ||
        s->parent != parent || s->offset != offset) {
        s->valid = 1;
        s->generation = generation;
        s->parent = parent;
        s->offset = offset;
        s->pair = s->varying = 0;
    } else if (dt) {
        s->pair = !s->varying && !pos_jumped(s->cur, pos, 1, 7.5f);
        memcpy(s->prev, s->cur, sizeof s->prev);
    } else if (memcmp(s->cur, pos, sizeof s->cur)) {
        s->varying = 1;
        s->pair = 0;
    }
    s->tick = tick;
    memcpy(s->cur, pos, sizeof s->cur);
    if (s->pair && alpha >= 0 && alpha < 1 && memcmp(s->prev, s->cur, sizeof s->cur)) {
        for (int i = 0; i < 3; i++) pos[i] = s->prev[i] + (s->cur[i] - s->prev[i]) * alpha;
        blended = 1;
    }
done:
    spin_unlock(&s->lock);
    return blended;
}

static void on_emitter(const InterpRegs* r) {
    if (!(r->rax & 1) || r->r15 >= PARTICLE_SYSTEMS || (u32)r->r12 == UINT32_MAX) return;
    const u8* record = (const u8*)(r->rbp - 0x2f0);
    // 0x86764B and 0x8676D5: capacities and second-bank selection.
    // Exclude multi-point and double-buffered attachments. Their elements
    // can be compacted or swapped and have no stable per-point identity.
    if ((record[0x78] & 4) || record[0x84] != 1 || record[0x85] != 1) return;
    u32 parent, seq;
    u64 packet, heaps[2], dst, src;
    memcpy(&parent, record + 0x20, sizeof parent);
    memcpy(&packet, (const void*)(r->rbp - 0x5b8), sizeof packet);
    if (parent == UINT32_MAX || !packet_serial(packet, &seq)) return;
    const PktStash* timing = &g_pkt_stash[(seq - 1) % PKT_HISTORY];
    u32 tick = __atomic_load_n(&timing->tick_now, __ATOMIC_RELAXED);
    u32 bits = __atomic_load_n(&timing->alpha_bits, __ATOMIC_RELAXED);
    float alpha;
    memcpy(&alpha, &bits, sizeof alpha);
    if (__atomic_load_n(&timing->packet, __ATOMIC_ACQUIRE) != packet) return;
    // Same pair of heap descriptors and bases as 0x8689F4..0x868A1D.
    memcpy(heaps, (const void*)r->rbx, sizeof heaps);
    memcpy(&dst, (const void*)(heaps[0] + 0x30), sizeof dst);
    memcpy(&src, (const void*)(heaps[1] + 0x30), sizeof src);
    if (!dst || !src || dst > UINT64_MAX - PARTICLE_HEAP ||
        (dst > src ? dst - src : src - dst) < PARTICLE_HEAP) return;
    for (int i = 0; i < 2; i++) {
        u64 offset;
        memcpy(&offset, record + 0xa8 + i * 8, sizeof offset);
        if (record[0xb8 + i] != 1 || !offset || (offset & 15) || offset > PARTICLE_HEAP - sizeof(Xform)) continue;
        Xform* xf = (Xform*)(dst + offset);
        if (!d1_mem_valid((u64)xf, sizeof *xf)) continue;
        cnt_add(&c_emitter_samples, 1);
        if (emitter_step(&g_emitters[r->r15][i], (u32)r->r12, parent, (u32)offset, tick, alpha, xf->ps))
            cnt_add(&c_emitter_blends, 1);
    }
}

static void on_rigid_blend(InterpRegs* r) {
    if (!tl_rigid_active) return;
    u32 handle = tl_rigid_handle;
    u32 idx = handle & (MAX_SLOTS - 1u);
    Xform* xf = (Xform*)(r->rbp - 0x40);  // [rbp-0x40] = quat[4], [rbp-0x30] = pos_scale[4]
    u32 tick_now = 0;
    float alpha = rigid_alpha(&tick_now);
    rigid_slot_step(&g_rigid[idx], handle, xf, tick_now, alpha);
}

// Dynamic deferred light transform interpolation (build 56578: 0x1063699 -> 0x860BC0).
// Keeps vehicle- and object-attached deferred lights (e.g. Sparrow boost thruster light,
// headlights, abilities) and their shadow views (0x7F50A0) phase-locked with the interpolated
// skinned/rigid/cloth geometry on the packet's stashed (tick, alpha).
typedef struct {
    u8 lock;
    u8 valid;
    u8 quarantine;
    u8 varying;
    u8 scale_varying;
    u32 handle;
    u32 last_tick;
    u32 prev_tick;
    Xform prev;
    Xform cur;
} LightSlot;

static LightSlot g_lights[MAX_SLOTS];
static __thread struct {
    u64 slot_entry;
    u64 light_def;
    u64 packet;
    int fp_proj;
} tl_light;

static int light_slot_step(LightSlot* s, u32 handle, Xform* xf, u32 tick_now, float alpha) {
    if (!xform_finite(xf)) return 0;
    spin_lock(&s->lock);
    s32 dtick = (s32)(tick_now - s->last_tick);
    if (s->valid && dtick < 0 && dtick >= -2) {
        spin_unlock(&s->lock);
        return 0;
    }
    if (!s->valid || s->handle != handle || dtick < -2 || dtick > 2) {
        s->valid = 1;
        s->quarantine = 0;
        s->varying = 0;
        s->scale_varying = 0;
        s->handle = handle;
        s->prev_tick = s->last_tick = tick_now;
        s->prev = s->cur = *xf;
        cnt_add(&c_light_snaps, 1);
        spin_unlock(&s->lock);
        return 0;
    }
    if (dtick == 0) {
        float dx = xf->ps[0] - s->cur.ps[0];
        float dy = xf->ps[1] - s->cur.ps[1];
        float dz = xf->ps[2] - s->cur.ps[2];
        if (dx * dx + dy * dy + dz * dz > 1e-8f) {
            s->varying = 1;
            s->prev_tick = s->last_tick = tick_now;
            s->prev = s->cur = *xf;
            spin_unlock(&s->lock);
            return 0;
        }
        if (fabsf(xf->ps[3] - s->cur.ps[3]) > 1e-5f) s->scale_varying = 1;
    } else {
        if (pos_jumped(s->cur.ps, xf->ps, (u32)dtick, 7.5f)) {
            s->quarantine = 1;
            s->varying = 0;
            s->scale_varying = 0;
            s->prev_tick = s->last_tick = tick_now;
            s->prev = s->cur = *xf;
            cnt_add(&c_light_snaps, 1);
        } else if (s->quarantine) {
            s->quarantine = 0;
            s->varying = 0;
            s->scale_varying = 0;
            s->prev_tick = s->last_tick = tick_now;
            s->prev = s->cur = *xf;
        } else if (s->varying) {
            s->prev_tick = s->last_tick = tick_now;
            s->prev = s->cur = *xf;
        } else {
            s->prev_tick = s->last_tick;
            s->last_tick = tick_now;
            s->prev = s->cur;
            s->cur = *xf;
        }
    }
    u32 span = s->last_tick - s->prev_tick;
    int blended = 0;
    if (span > 0 && span <= 2 && !s->quarantine && !s->varying && alpha >= 0.0f && alpha < 1.0f) {
        float t = ((float)span - 1.0f + alpha) / (float)span;
        if (t >= 0.0f && t < 1.0f) {
            float live_scale = xf->ps[3];
            blend_xform(&s->prev, &s->cur, t, xf);
            if (s->scale_varying) xf->ps[3] = live_scale;
            cnt_add(&c_light_blends, 1);
            blended = 1;
        }
    }
    spin_unlock(&s->lock);
    return blended;
}

static void on_light_before(const InterpRegs* r) {
    tl_light.slot_entry = r->rsi;
    tl_light.light_def  = r->rdx;
    tl_light.packet     = r->rcx;
    tl_light.fp_proj    = 0;
}

static void on_light_after(void) {
    u64 slot_entry = tl_light.slot_entry;
    u64 light_def  = tl_light.light_def;
    u64 packet     = tl_light.packet;
    int fp_proj    = tl_light.fp_proj;
    tl_light = (typeof(tl_light)){0};
    if (fp_proj || !slot_entry || !light_def || !packet) return;
    if (!d1_mem_valid(light_def + 0x20, 4) || !d1_mem_valid(slot_entry, 0x18)) return;
    u32 mode = 0;
    memcpy(&mode, (const void*)(light_def + 0x20), 4);
    if (mode != 3u && mode != 4u) return;
    u32 handle = 0;
    u64 extracted = 0;
    memcpy(&handle,    (const void*)slot_entry, 4);
    memcpy(&extracted, (const void*)(slot_entry + 0x10), 8);
    if (handle == UINT32_MAX || !extracted || !d1_mem_valid(extracted, 0x24)) return;
    float active = 0.0f;
    memcpy(&active, (const void*)(extracted + 0x20), 4);
    if (!(active > 0.0f)) return;
    u32 seq = 0;
    if (!packet_serial(packet, &seq)) return;
    const PktStash* timing = &g_pkt_stash[(seq - 1) % PKT_HISTORY];
    u32 tick_now = __atomic_load_n(&timing->tick_now, __ATOMIC_RELAXED);
    u32 bits = __atomic_load_n(&timing->alpha_bits, __ATOMIC_RELAXED);
    float alpha = 1.0f;
    memcpy(&alpha, &bits, sizeof alpha);
    if (__atomic_load_n(&timing->packet, __ATOMIC_ACQUIRE) != packet) return;
    light_slot_step(&g_lights[handle & (MAX_SLOTS - 1u)], handle, (Xform*)extracted, tick_now, alpha);
}

// ------------------------------------------------------------------------------------------
// X6 uploads backdrop vertices at 0x7ED636 (0x833940) and draws them at
// 0x80DA7F (0x833ae0) sequentially on the same thread. Capture complete
// backdrop layouts right after Game:Main finishes 0xACD2F0 (0x980885),
// publish on X6 right before 0x833940, update packet+0x1FC19 to the fresh
// slot index, and serialize against the stock empty-list clear at 0xACD210.
static u8 g_layer_snap_lock;
static D1PreviewLayerSnap g_layer_snap;
static int g_layer_snap_valid;
static int g_layer_write_hook_ok;
static u8 g_layer_pub_lock;
static D1PreviewLayerSnap g_layer_pub;
static int g_layer_pub_valid;

static void on_layer_write_after(void) {
    D1PreviewLayerSnap tmp;
    if (!d1_preview_layers_copy((const u8*)(EB + VA_PREVIEW_SCENE), &tmp)) return;
    spin_lock(&g_layer_snap_lock);
    g_layer_snap = tmp;
    g_layer_snap_valid = 1;
    spin_unlock(&g_layer_snap_lock);
}

static void on_layer_clear_before(void) {
    spin_lock(&g_layer_pub_lock);
}

static void on_layer_clear_after(void) {
    g_layer_pub_valid = 0;
    spin_unlock(&g_layer_pub_lock);
}

static void publish_preview_layers(u64 packet) {
    if (!packet || !(*(const u8*)(EB + VA_LAYER_FLAGS) & (1u << 3)) ||
        !*(const u8*)(EB + VA_PREVIEW_READY)) return;
    u64 state = *(const u64*)(EB + VA_LAYER_STATE);
    if (!state) return;
    D1PreviewLayerSnap snap;
    int have = 0;
    if (g_layer_write_hook_ok) {
        spin_lock(&g_layer_snap_lock);
        if (g_layer_snap_valid) {
            snap = g_layer_snap;
            have = 1;
        }
        spin_unlock(&g_layer_snap_lock);
    } else {
        have = d1_preview_layers_copy((const u8*)(EB + VA_PREVIEW_SCENE), &snap);
    }
    if (!have) return;
    typedef PS4_SYSV_ABI void (*Publish)(u32, const void*, const void*, const void*);
    Publish publish = (Publish)(uintptr_t)(EB + VA_LAYER_PUBLISH);
    spin_lock(&g_layer_pub_lock);
    u8 read_idx = *(const u8*)(state + 0x21);
    if (read_idx == 0xFFu || !g_layer_pub_valid || !d1_preview_layers_same(&snap, &g_layer_pub)) {
        publish(snap.count, snap.positions, snap.tints, snap.textures);
        g_layer_pub = snap;
        g_layer_pub_valid = 1;
        read_idx = *(const u8*)(state + 0x21);
    }
    *(u8*)(packet + 0x1FC19) = read_idx;
    spin_unlock(&g_layer_pub_lock);
}

// Unified trampoline dispatcher (SysV ABI on both Linux and Windows)
static PS4_SYSV_ABI int interp_handler(InterpRegs* r, float* x, u32 id) {
    switch (id) {
    case H_DIRECTOR:         return on_director();
    case H_DIRECTOR_DT:      on_director_dt(x); return 0;
    case H_CAM_VIS_CLEAR:    __atomic_store_n(&g_cam_vis_clear_pending, 1, __ATOMIC_RELEASE); return 0;
    case H_WORLD_CTRL:       return on_world_controller();
    case H_DIRCALL_BEFORE:   return 0;
    case H_DIRCALL_AFTER:    obs_update_done(); publish_dir_run(); return 0;
    case H_FADE0:
    case H_FADE1:
    case H_FADE2:            set_xmm0(x, tick_h(NULL)); return 0;
    case H_UI_GAME:          on_ui_clock(r, x, 0); return 0;
    case H_UI_WALL:          on_ui_clock(r, x, 1); return 0;
    case H_CLOTH:            on_cloth(r, x); return 0;
    case H_CLOTH_BEGIN:      on_cloth_begin(r); return 0;
    case H_CLOTH_XFER:       return on_cloth_xfer(r);
    case H_CLOTH_PRESTEP:    return on_cloth_prestep(r);
    case H_CLOTH_OP:         return tl_cloth_skip ? 1 : 0;
    case H_CLOTH_POSTSTEP:   return on_cloth_poststep(r);
    case H_CLOTH_TICK:       on_cloth_tick(x); return 0;
    case H_WIND_GUST:        on_wind_gust(r, x); return 0;
    case H_VIEW_BEFORE:
        tl_extract_wait_ns = 0;
        on_view_before(r);
        tl_in_build_view++;
        return 0;
    case H_X2_VIEW_BEFORE:
#ifdef __linux__
        if (g_late_extract) {
            int active = frame_record()[REC_LAST] && !guest_paused();
            if (active && g_late_extract == 2) {
                u64 cam = gptr_fast(VA_CAMERA_PTR, CAM_VIS_OFF + CAM_VIS_LEN);
                int is_fp = cam && first_person_view(cam, *(const float*)(cam + CAM_FP_FOV));
                int is_3p = cam && g_late_latch_3p_on && g_obs_pivot_ok && obs_pivot_active();
                active = is_fp || is_3p;
            }
            extract_begin(active ? r->rdi : 0, (u64)(tick_h(NULL) * 1e9));
        }
#endif
        on_view_before(r);
        tl_in_build_view++;
        return 0;
    case H_X2_VIEW_AFTER: case H_VIEW_AFTER:
        if (tl_in_build_view > 0) tl_in_build_view--;
        tl_serve = tl_have_late = 0;
        x2_view_publish_done(tl_view_packet);
        return 0;
    case H_OBS_POST:         on_obs_post(r); return 0;
    case H_CUI_X4_BEFORE:    on_cui_x4_before(r->rdi); return 0;
    case H_CUI_X4_AFTER:     return 0;
    case H_HUD_ENEMY_BEFORE: return 0;
    case H_HUD_ENEMY_AFTER:  on_hud_enemy_after(r); return 0;
    case H_PACKET_NEW:       x2_view_invalidate(r->rdi); input_packet_new(r->rdi); return 0;
    case H_PACKET_NEW_AFTER: return 0;
    case H_X5_END:           input_mark(r->rbx, EXTRACT_STAGE_X5_END); return 0;
    case H_X6:               input_mark(r->rax, EXTRACT_STAGE_X6); return 0;
    case H_Y6_END:
        pthread_mutex_lock(&g_input_lock);
#ifdef __linux__
        atomic_store_explicit(&g_world_gate_packet, 0, memory_order_release);
        if (g_late_extract && g_extract.rendering) extract_finish(0, 0, 0);
#endif
        g_world_y6_end = now_ns();
        g_prior_gate = tl_world_gate;
        pthread_mutex_unlock(&g_input_lock);
        tl_world_gate = (WorldGate){0};
        return 0;
    case H_WORLD_FLIP: {
        // Scope to this call only. The other 0x7DCE80 caller (0x7E6463)
        // presents outside the world path and must never inherit a stamp.
        tl_in_world_flip = 1;
        tl_world_gate = (WorldGate){.packet = render_packet()};
        return 0;
    }
    case H_WORLD_FLIP_AFTER:
        tl_in_world_flip = 0;
        return 0;
    case H_QUEUE_RECORD:     input_queue_record(r->rax, (u32)r->r14); return 0;
    // R12 stays on the same dequeued record across the 0x7DD1CA
    // counter check, job-help and optional sleep loop. Never time each poll.
    case H_DEQUEUE:
        // 0x7DCEAF tail-calls the drain. Count only the world record
        // drained synchronously by this Y6, even on frames with no mouse.
        if (tl_in_world_flip && r->r12 == tl_world_gate.record) tl_world_gate.begin = now_ns();
#ifdef __linux__
        if (g_gate_enabled)
            gate_begin(r->r12, (const u64*)r->r14, (const u64*)(EB + GATE_LABEL));
#endif
        return 0;
    case H_READY:
        if (tl_in_world_flip && r->r12 == tl_world_gate.record) {
#ifdef __linux__
            atomic_store_explicit(&g_world_gate_packet, 0, memory_order_release);
#endif
            if (tl_world_gate.begin) tl_world_gate.end = now_ns();
        }
        input_mark(r->r12 + 0x30, EXTRACT_STAGE_READY);
#ifdef __linux__
        tl_gate.label = tl_gate.record = 0;
#endif
        return 0;
    case H_VIEW_FP:            on_view_fp(); return 0;
    case H_LAYER_BEFORE:       publish_preview_layers(r->rdi); return 0;
    case H_LAYER_AFTER:        return 0;
    case H_LAYER_WRITE_BEFORE: return 0;
    case H_LAYER_WRITE_AFTER:  on_layer_write_after(); return 0;
    case H_LAYER_CLEAR_BEFORE: on_layer_clear_before(); return 0;
    case H_LAYER_CLEAR_AFTER:  on_layer_clear_after(); return 0;
    case H_PREVIEW_BEFORE:
        tl_preview_copy = r->rdi == EB + VA_MAIN_VIEW && r->rsi == EB + VA_PREVIEW_SCENE + 0x590 && r->rdx == 0x404;
        return 0;
    case H_PREVIEW_AFTER:
        if (tl_preview_copy)
            d1_preview_parallax((float*)(EB + VA_MAIN_VIEW), (const u8*)(EB + VA_PREVIEW_SCENE), g_preview_scale);
        tl_preview_copy = 0;
        return 0;
    case H_GETTER_BEFORE:    tl_out[0] = r->rdi; tl_out[1] = r->rsi; tl_out[2] = r->rdx; return 0;
    case H_GETTER_AFTER:     on_getter_after(); return 0;
    case H_FOV_BEFORE:       return 0;
    case H_FOV_AFTER:        on_fov_after(x); return 0;
    case H_VIS_BEFORE:       tl_vis_out = r->rdi; return 0;
    case H_VIS_AFTER:        on_vis_after(); return 0;
    case H_TIME_BEFORE:      tl_time_block = r->rdi; return 0;
    case H_TIME_AFTER:       on_time_after(); return 0;
    case H_POSE_OWNER:       on_pose_owner(r); return 0;
    case H_PREP_SKIN_BEFORE: on_prepare_skin(r, 0); return 0;
    case H_PREP_SKIN_AFTER:  return 0;
    case H_PREP_TWIN_BEFORE: on_prepare_skin(r, 1); return 0;
    case H_PREP_TWIN_AFTER:  return 0;
    case H_RIGID_BEFORE:     tl_rigid_handle = (u32)r->rsi; tl_rigid_active = 1; return 0;
    case H_RIGID_AFTER:      tl_rigid_active = 0; return 0;
    case H_EMITTER:         on_emitter(r); return 0;
    case H_RIGID_BLEND:      on_rigid_blend(r); return 0;
    case H_LIGHT_BEFORE:     on_light_before(r); return 0;
    case H_LIGHT_AFTER:      on_light_after(); return 0;
    case H_LIGHT_FP_PROJ:    tl_light.fp_proj = 1; return 0;
    default:                 return 0;
    }
}

// ------------------------------------------------------------------------------------------
// Unified AVX/YMM-safe trampoline emitter (red-zone safe, 32-byte aligned, full YMM0-15)
static u8* put32(u8* w, s64 v) { return tramp_put32(w, v); }
static u8* emit_enter(u8* w, u32 id) {
    w = tramp_emit_save(w);
    // Call PS4_SYSV_ABI interp_handler(rdi = rbx, rsi = rsp, edx = id)
    *w++ = 0x48; *w++ = 0x89; *w++ = 0xDF;                                      // mov rdi, rbx
    *w++ = 0x48; *w++ = 0x89; *w++ = 0xE6;                                      // mov rsi, rsp
    *w++ = 0xBA; w = put32(w, id);                                              // mov edx, id
    u64 fn = (u64)(uintptr_t)interp_handler;
    *w++ = 0x48; *w++ = 0xB8; memcpy(w, &fn, 8); w += 8;                        // mov rax, fn
    *w++ = 0xFF; *w++ = 0xD0;                                                   // call rax
    return w;
}
static u8* emit_leave(u8* w) { return tramp_emit_restore(w); }
static int emit_rel32(u8* w, const u8* at, u8 op, u64 target) {
    s64 rel = (s64)target - (s64)((u64)(uintptr_t)at + 5);
    if (rel < -0x7fffffffll || rel > 0x7fffffffll) return 0;
    w[0] = op;
    put32(w + 1, rel);
    return 1;
}

static int install_site(const InterpSite* s) {
    u64 site_va = EB + s->va;
    if (!d1_module_by_addr(site_va) || memcmp((const void*)site_va, s->pinned, s->len) != 0) {
        d1_log("[interp] %s not hooked: unexpected bytes at eboot+0x%lx", s->name, (unsigned long)s->va);
        return 0;
    }
    u32 alloc_sz = s->kind == K_WRAP ? 1792 : (s->kind == K_ENTRY_SKIP || s->kind == K_CALL_SKIP ? 1472 : 1024);
    u8* t = d1_near_alloc(site_va, alloc_sz);
    if (!t) {
        d1_log("[interp] %s not hooked: near alloc failed", s->name);
        return 0;
    }
    u8* w = t;
    int ok = 1;
    if (s->kind == K_ENTRY || s->kind == K_ENTRY_SKIP) {
        w = emit_enter(w, s->id);
        u8* jnz_disp = NULL;
        if (s->kind == K_ENTRY_SKIP) {
            *w++ = 0x85; *w++ = 0xC0;               // test eax, eax
            *w++ = 0x0F; *w++ = 0x85;               // jnz .skip
            jnz_disp = w; w += 4;
        }
        w = emit_leave(w);
        memcpy(w, s->pinned, s->len); w += s->len;
        ok = emit_rel32(w, w, 0xE9, site_va + s->len); w += 5;
        if (jnz_disp) {
            put32(jnz_disp, (s64)(w - (jnz_disp + 4)));
            w = emit_leave(w);
            *w++ = 0xC3;                            // ret
        }
    } else if (s->kind == K_MID) {
        if (s->pre == PRE_COPY) { memcpy(w, s->pinned, s->len); w += s->len; }
        else if (s->pre == PRE_MOV_R14_FP_VIEW) {
            u64 v = EB + VA_FP_VIEW;
            *w++ = 0x49; *w++ = 0xBE; memcpy(w, &v, 8); w += 8;  // mov r14, imm64
        }
        w = emit_enter(w, s->id);
        w = emit_leave(w);
        if (s->pre == PRE_POST_COPY) { memcpy(w, s->pinned, s->len); w += s->len; }
        ok = emit_rel32(w, w, 0xE9, EB + s->resume); w += 5;
    } else {
        s32 rel = 0;
        memcpy(&rel, s->pinned + 1, 4);
        u64 target = site_va + 5 + (s64)rel;
        w = emit_enter(w, s->id);
        u8* jnz_disp = NULL;
        if (s->kind == K_CALL_SKIP) {
            *w++ = 0x85; *w++ = 0xC0;               // test eax, eax
            *w++ = 0x0F; *w++ = 0x85;               // jnz .skip
            jnz_disp = w; w += 4;
        }
        w = emit_leave(w);
        ok = emit_rel32(w, w, 0xE8, target); w += 5;
        if (s->kind == K_WRAP) {
            w = emit_enter(w, s->id + 1);
            w = emit_leave(w);
        }
        ok = ok && emit_rel32(w, w, 0xE9, site_va + 5); w += 5;
        if (jnz_disp) {
            put32(jnz_disp, (s64)(w - (jnz_disp + 4)));
            w = emit_leave(w);
            ok = ok && emit_rel32(w, w, 0xE9, site_va + 5); w += 5;
        }
    }
    if (!ok || (u32)(w - t) > alloc_sz) {
        d1_log("[interp] %s trampoline overflow/reach error (%u/%u)", s->name, (unsigned)(w - t), alloc_sz);
        return 0;
    }
    u8 jmp[8];
    memset(jmp, 0x90, sizeof jmp);
    if (!emit_rel32(jmp, (const u8*)site_va, 0xE9, (u64)(uintptr_t)t)) return 0;
    memcpy((void*)site_va, jmp, s->len);
    d1_detour_track_code(site_va, s->len);
    return 1;
}

#ifdef __linux__
static PS4_SYSV_ABI s32 gate_sleep_thunk(u32 us) {
    if (!submit_sleep_run(us))
        nanosleep(&(struct timespec){(time_t)(us / 1000000), (long)(us % 1000000) * 1000}, NULL);
    return 0;
}

// Only the gate loop's own sceKernelUsleep call is sent here; no other sleep is looked at.
static int install_gate_sleep(void) {
    u64 site = EB + GATE_RETURN - 5;
    u8* stub = d1_near_alloc(site, 16);
    u8 call[5], jump[12] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};  // mov rax, imm64; jmp rax
    if (!stub || !emit_rel32(call, (const u8*)site, 0xE8, (u64)(uintptr_t)stub)) return 0;
    u64 fn = (u64)(uintptr_t)gate_sleep_thunk;
    memcpy(jump + 2, &fn, 8);
    memcpy(stub, jump, sizeof jump);
    memcpy((void*)site, call, sizeof call);
    d1_detour_track_code(site, sizeof call);
    return 1;
}
#endif

static int install_preview_layers(void) {
    // Move only the nonempty F10 publish to X6. Keep the stock enable,
    // clear and teardown paths. Publishing twice would recycle an in-flight
    // buffer on every tick. Validate all sites before disabling the old call.
    u8* tick = (u8*)(EB + 0xACD1DF);
    static const u8 call[] = {0xE8, 0x9C, 0x6E, 0xD6, 0xFF}; // call 0x834080
    if (!d1_module_by_addr((u64)tick) || memcmp(tick, call, sizeof call) ||
        !d1_module_by_addr(EB + k_layer_write.va) ||
        memcmp((const void*)(EB + k_layer_write.va), k_layer_write.pinned, k_layer_write.len) ||
        !d1_module_by_addr(EB + k_layer_clear.va) ||
        memcmp((const void*)(EB + k_layer_clear.va), k_layer_clear.pinned, k_layer_clear.len) ||
        !install_site(&k_layer_select)) return 0;
    g_layer_write_hook_ok = install_site(&k_layer_write);
    install_site(&k_layer_clear);
    memset(tick, 0x90, sizeof call);
    d1_detour_track_code((u64)tick, sizeof call);
    return 1;
}

static int patch_cloth_mt_dt(const char* tag) {
    u64 va = EB + VA_CLOTH_MT_DT;
    if (!d1_module_by_addr(va)) return 0;
    if (!memcmp((const void*)va, k_cloth_mt_dt_patch, sizeof k_cloth_mt_dt_patch)) return 1;
    if (memcmp((const void*)va, k_cloth_mt_dt_orig, sizeof k_cloth_mt_dt_orig) != 0) {
        d1_log("[%s] cloth MT dt override not patched: unexpected bytes at eboot+0x%lx",
               tag, (unsigned long)VA_CLOTH_MT_DT);
        return 0;
    }
    memcpy((void*)va, k_cloth_mt_dt_patch, sizeof k_cloth_mt_dt_patch);
    d1_detour_track_code(va, sizeof k_cloth_mt_dt_patch);
    return 1;
}

// Hook world_controller_update's F0 call site, or leave the game's code unchanged.
static int install_world_controller_gate(void) {
    if (getenv("D1_NO_WC_GATE")) return 0;
    u64 va = EB + k_world_controller.va;
    if (!d1_module_by_addr(va) ||
        memcmp((const void*)va, k_world_controller.pinned, k_world_controller.len))
        return 0;
    if (!install_site(&k_world_controller)) {
        memcpy((void*)va, k_world_controller.pinned, k_world_controller.len);
        return 0;
    }
    return 1;
}

// All of the cloth hooks and the step override, or none of them: then cloth runs as without this.
static int install_cloth_interp(void) {
    if (getenv("D1_NO_CLOTH_INTERP")) return 0;
    const unsigned n = sizeof k_cloth_interp_sites / sizeof *k_cloth_interp_sites;
    u64 mt = EB + VA_CLOTH_MT_DT;
    if (!d1_module_by_addr(mt) || memcmp((const void*)mt, k_cloth_mt_dt_orig, sizeof k_cloth_mt_dt_orig)) return 0;
    for (unsigned i = 0; i < n; i++) {
        u64 va = EB + k_cloth_interp_sites[i].va;
        if (!d1_module_by_addr(va) || memcmp((const void*)va, k_cloth_interp_sites[i].pinned, k_cloth_interp_sites[i].len)) return 0;
    }
    for (unsigned i = 0; i < n; i++)
        if (!install_site(&k_cloth_interp_sites[i])) {
            while (i--) memcpy((void*)(EB + k_cloth_interp_sites[i].va), k_cloth_interp_sites[i].pinned, k_cloth_interp_sites[i].len);
            return 0;
        }
    return patch_cloth_mt_dt("interp");  // its bytes were checked above
}

// Both dynamic light hooks or neither: rolls back cleanly on opt-out, byte mismatch, or alloc failure.
static int install_light_interp(void) {
    if (getenv("D1_NO_LIGHT_INTERP")) return 0;
    const unsigned n = sizeof k_light_sites / sizeof *k_light_sites;
    for (unsigned i = 0; i < n; i++) {
        u64 va = EB + k_light_sites[i].va;
        if (!d1_module_by_addr(va) || memcmp((const void*)va, k_light_sites[i].pinned, k_light_sites[i].len) != 0)
            return 0;
    }
    for (unsigned i = 0; i < n; i++)
        if (!install_site(&k_light_sites[i])) {
            while (i--) memcpy((void*)(EB + k_light_sites[i].va), k_light_sites[i].pinned, k_light_sites[i].len);
            return 0;
        }
    return 1;
}

int d1_interp_enabled(void) { return g_interp_on; }

void d1_cloth_tick_boot(void) {
    const char* e = getenv("D1_CLOTH_FIX");
    if (e && *e == '0') return;
    const InterpSite* c = cloth_site();
    for (int i = 0; i < 2; i++)  // both loads or neither
        if (!d1_module_by_addr(EB + c[i].va) || memcmp((const void*)(EB + c[i].va), c[i].pinned, c[i].len)) {
            d1_log("[rate] cloth step not hooked: unexpected code at eboot+0x%lx", (unsigned long)c[i].va);
            return;
        }
    int ok = 1;
    for (int i = 0; i < 2; i++) {
        InterpSite s = c[i];
        s.id = H_CLOTH_TICK;
        ok = ok && install_site(&s);
    }
    d1_log("[rate] cloth %s", ok ? "steps by the tick length" : "step not hooked");
    // off unless asked: without interpolation the game is left as it was
    const char* t = getenv("D1_CLOTH_TICK_DT");
    if (ok && t && !strcmp(t, "1") && patch_cloth_mt_dt("rate")) d1_log("[rate] cloth solver steps by the same length (D1_CLOTH_TICK_DT=1)");
}

int d1_interp_boot(void) {
    // Verify F0 frame serial increment (mov rax, [rip+0x1f7b5ad]; inc byte [rax])
    static const u8 s_f0[9] = {0x48, 0x8B, 0x05, 0xAD, 0xB5, 0xF7, 0x01, 0xFE, 0x00};
    g_serial_ok = d1_module_by_addr(EB + 0x74BB24) && !memcmp((const void*)(EB + 0x74BB24), s_f0, 9);

    // Check core Phase 0+1 sites before patching anything
    for (unsigned i = 0; i < INTERP_CORE_SITES; i++) {
        u64 va = EB + k_sites[i].va;
        if (!d1_module_by_addr(va) || memcmp((const void*)va, k_sites[i].pinned, k_sites[i].len) != 0) {
            d1_log("[interp] disabled: unexpected bytes at %s (eboot+0x%lx)", k_sites[i].name, (unsigned long)k_sites[i].va);
            return 0;
        }
    }
    int installed = 0;
    for (unsigned i = 0; i < INTERP_CORE_SITES; i++) {
        if (!install_site(&k_sites[i])) {  // put the earlier ones back: half of this is worse than none
            while (i--) memcpy((void*)(EB + k_sites[i].va), k_sites[i].pinned, k_sites[i].len);
            g_dir_exit_ok = 0;
            return 0;
        }
        installed++;
        if (k_sites[i].id == H_DIRCALL_BEFORE) g_dir_exit_ok = 1;
    }
    int skin_ok = install_site(&k_pose_owner);
    if (skin_ok) {
        for (unsigned i = INTERP_CORE_SITES; i < INTERP_SKIN_SITES_END; i++)
            if (install_site(&k_sites[i])) skin_ok++;
    }
    g_phase2_fp_ok = (skin_ok == 3);

    int rigid_ok = 0;
    u64 r0 = EB + k_sites[INTERP_SKIN_SITES_END].va, r1 = EB + k_sites[INTERP_SKIN_SITES_END + 1].va, rb = EB + k_sites[INTERP_SKIN_SITES_END + 2].va;
    if (d1_module_by_addr(r0) && !memcmp((const void*)r0, k_sites[INTERP_SKIN_SITES_END].pinned, 5) &&
        d1_module_by_addr(r1) && !memcmp((const void*)r1, k_sites[INTERP_SKIN_SITES_END + 1].pinned, 5) &&
        d1_module_by_addr(rb) && !memcmp((const void*)rb, k_sites[INTERP_SKIN_SITES_END + 2].pinned, 5)) {
        for (unsigned i = INTERP_SKIN_SITES_END; i < INTERP_RIGID_SITES_END; i++)
            if (install_site(&k_sites[i])) rigid_ok++;
    }
    g_interp_on = (installed == INTERP_CORE_SITES);
    g_wc_gate_ok = g_interp_on && install_world_controller_gate();
    d1_log("[interp] world controller tick gating: %s", g_wc_gate_ok ? "on" : "off");
    g_cloth_interp_ok = g_interp_on && install_cloth_interp();
    d1_log("[interp] cloth 30 Hz + VB interpolation: %s", g_cloth_interp_ok ? "on" : "off");
    if (g_interp_on) d1_tele_note_tick_hook();
    int emitter_ok = g_interp_on && !getenv("D1_NO_EMITTER_INTERP") && install_site(&k_emitter);
    d1_log("[interp] particle attachment interpolation: %s", emitter_ok ? "on" : "off");
    int light_ok = g_interp_on && install_light_interp();
    d1_log("[interp] dynamic light interpolation: %s", light_ok ? "on" : "off");
    g_wind_fix = !getenv("D1_NO_WIND_FIX");
    int wind_ok = g_interp_on && g_wind_fix && install_site(&k_wind_gust);
    d1_log("[interp] SpeedTree wind gust pacing: %s", wind_ok ? "on" : "off");
    static const u8 scale_load[] = {0xC5, 0xFA, 0x10, 0x05, 0x50, 0x10, 0xBB, 0x00};
    int preview_ok = 0;
    if (g_interp_on && d1_module_by_addr(EB + 0xACBB04) &&
        !memcmp((const void*)(EB + 0xACBB04), scale_load, sizeof scale_load)) {
        memcpy(&g_preview_scale, (const void*)(EB + VA_PREVIEW_SCALE), sizeof g_preview_scale);
        preview_ok = install_site(&k_preview_copy);
    }
    d1_log("[interp] UI preview parallax: %s", preview_ok ? "per render frame" : "stock");
    int layers_ok = g_interp_on && install_preview_layers();
    d1_log("[interp] UI backdrop layers: %s", layers_ok ? "per render frame" : "stock");
    const char* wa = getenv("D1_WALL_ALPHA");
    g_wall_alpha_on = g_interp_on && !(wa && *wa == '0');
    d1_log("[interp] monotonic wall-clock alpha: %s", g_wall_alpha_on ? "on" : "off");
    const char* ll = getenv("D1_LATE_LATCH");
    g_late_latch_on = g_interp_on && !(ll && *ll == '0');
    const char* ll3 = getenv("D1_LATE_LATCH_3P");
    g_obs_pivot_ok = g_late_latch_on && !(ll3 && *ll3 == '0') && install_site(&k_obs_post);
    g_late_latch_3p_on = g_obs_pivot_ok;
    d1_log("[interp] 3rd-person orbit late-latch: %s", g_obs_pivot_ok ? "on" : "off");
    const char* hps = getenv("D1_HUD_PROJ_SYNC");
    g_hud_proj_sync = g_interp_on && !(hps && *hps == '0');
    int hud_sync_ok = 0;
#ifdef __linux__  // the wait is a futex; elsewhere the HUD job runs as before
    hud_sync_ok = g_hud_proj_sync && install_site(&k_cui_x4);
#endif
    int hud_enemy_ok = g_hud_proj_sync && install_site(&k_hud_enemy);
    d1_log("[interp] HUD world-to-screen projection sync: %s (X4 sync: %s, enemy pos: %s)",
           g_hud_proj_sync ? "on" : "off", hud_sync_ok ? "on" : "off", hud_enemy_ok ? "on" : "off");
    g_mouse_refresh = g_set.mouse_refresh && g_late_latch_on && g_phase2_fp_ok;
    d1_log("[interp] mouse refresh at FP view switch: %s", g_mouse_refresh ? "capped only" : "off");
#ifdef __linux__
    // Every hook below is written only when something that needs it is switched on.
    int extract = late_extract_mode(getenv("D1_LATE_EXTRACT"),
        g_late_latch_on && g_phase2_fp_ok && d1_flip_immediate());
    const char* wake = getenv("D1_SUBMIT_WAKE");
    int want_wake = g_interp_on && wake && !strcmp(wake, "1");
    // Validate the render-stage packet load and GNM array address as well as
    // the hook instructions. A mismatch disables only this measurement.
    static const u8 packet_load[] = {0x48, 0x8B, 0x05, 0x1E, 0x87, 0xEF, 0x01};
    static const u8 dcb_lea[] = {0x49, 0x8D, 0x74, 0x24, 0x30};
    int flips_ok = 0;
    if (extract && d1_module_by_addr(EB + 0x7EB4C3) && d1_module_by_addr(EB + 0x7DD40A) &&
        !memcmp((const void*)(EB + 0x7EB4C3), packet_load, sizeof packet_load) &&
        !memcmp((const void*)(EB + 0x7DD40A), dcb_lea, sizeof dcb_lea))
        flips_ok = install_site(&k_flip_sites[0]) && install_site(&k_flip_sites[1]) &&
                   install_site(&k_flip_sites[2]);
    // Validate the whole gate loop before hooking it.
    int gate_known = (extract || want_wake) && g_interp_on && d1_module_by_addr(EB + GATE_LABEL) &&
        d1_module_by_addr(EB + GATE_RETURN - 10) &&
        !memcmp((const void*)(EB + GATE_RETURN - 10), gate_loop, sizeof gate_loop);
    g_gate_enabled = gate_known && install_site(&k_gate_sites[0]) && install_site(&k_gate_sites[1]) &&
                     install_gate_sleep();
    g_gate_wake = g_gate_enabled && want_wake;
    d1_log("[interp] submit counter wait: %s", g_gate_wake ? "graphics IRQ recheck" : "stock");
    g_guest_timing = extract && flips_ok && g_gate_enabled;
    for (unsigned i = 0; g_guest_timing && i < sizeof k_extract_sites / sizeof *k_extract_sites; ++i)
        g_guest_timing = install_site(&k_extract_sites[i]);
    g_late_extract = g_guest_timing ? extract : 0;
    d1_log("[interp] adaptive late extraction: %s", g_late_extract == 2 ?
           "next counter, decoupled" : g_late_extract ? "decoupled" : "off");
#endif
    d1_log("[interp] decoupled render interpolation active (phase 0+1: %d/%u, pose/skin/FP: %d/3, rigid: %d/3, serial: %s, late-latch: %s)",
           installed, (unsigned)INTERP_CORE_SITES, skin_ok, rigid_ok, g_serial_ok ? "on" : "off", g_late_latch_on ? "on" : "off");
    return g_interp_on;
}
