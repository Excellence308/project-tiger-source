// SPDX-License-Identifier: GPL-2.0-or-later
// d1native - standalone Linux loader for the Destiny 1 (PS4, v1.33) executable.
// Personal research tool. Uses your own copy of the game; nothing from the game is included.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdatomic.h>

// Where the game's executable and its two libraries are mapped. macOS keeps everything under 4 GiB unmapped, so there
// all of it lies 16 GiB higher, inside the translator's window (../emulator/src/core/arm64/guest_cpu.h).
#ifdef __APPLE__
#define D1_IMAGE_SHIFT 0x400000000ull
#define D1_FIOS (D1_IMAGE_SHIFT + 0x8000000ull)
#define D1_LIBC (D1_IMAGE_SHIFT + 0x8968000ull)
#else
#define D1_IMAGE_SHIFT 0ull
#define D1_FIOS 0x80000000ull
#define D1_LIBC 0x80968000ull
#endif
#define D1_EBOOT (D1_IMAGE_SHIFT + 0x400000ull)

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;

// PS4 code is SysV x86-64. On Windows the host is Win64, so everything the game calls (the HLE
// functions, the stub paths in stub.S, d1_call_guest) and everything that calls into the game is
// declared sysv_abi: gcc then handles rsi/rdi/xmm6-15 and the shadow space at each crossing.
#ifdef _WIN32
#define PS4_SYSV_ABI __attribute__((sysv_abi))
#else
#define PS4_SYSV_ABI
#endif
// Marks a function as an implementation of a PS4 library function. gen_hle.py scans for
// "HLE(lib)" or "HLE(lib, ps4name)" on the line before a definition.
#define HLE(...) PS4_SYSV_ABI

// Calls in both directions between the game's code and ours. Where both are x86-64 they are ordinary calls; on Apple Silicon
// the game's code runs in the translator (mac/jit_glue.cpp).
//   D1_GAME(type, fn, args...)  calls the game's function and gives its result, D1_GAMEV(fn, args...) one without
//   D1_HOST(fn)                 the address the game's code calls to reach our function
#ifdef __APPLE__
#define D1_GAMEV(fn, ...) ((void)sizeof((fn)(__VA_ARGS__), 0), (void)d1m_call_args((uint64_t)(uintptr_t)(fn), (D1mArg[]){{0}, D1M_ARGS(__VA_ARGS__)} + 1, (int)(sizeof((D1mArg[]){{0}, D1M_ARGS(__VA_ARGS__)}) / sizeof(D1mArg)) - 1, NULL))
#define D1_GAME(type, fn, ...) ({ double f_ = 0; u64 r_ = d1m_call_args((uint64_t)(uintptr_t)(fn), (D1mArg[]){{0}, D1M_ARGS(__VA_ARGS__)} + 1, (int)(sizeof((D1mArg[]){{0}, D1M_ARGS(__VA_ARGS__)}) / sizeof(D1mArg)) - 1, &f_); (void)f_; (type)_Generic((type)0, float: d1m_f32(f_), double: f_, default: r_); })
#define D1_HOST(fn) d1m_bridge((const void*)(uintptr_t)(fn), #fn)
#else
#define D1_GAMEV(fn, ...) ((fn)(__VA_ARGS__))
#define D1_GAME(type, fn, ...) ((type)(fn)(__VA_ARGS__))
#define D1_HOST(fn) ((u64)(uintptr_t)(fn))
#endif

// ---- logging ----
extern int g_verbose;
void d1_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#define D1_LOG_RING 40
#define D1_LOG_ERRORS 4
int d1_log_error(int i, char* out, size_t n);  // i = 0 the newest of the last lines that tell of an error, with its time; 0: no such one
const char* d1_log_recent(int i); // i = 0 oldest .. D1_LOG_RING-1 newest
// Logs the first call of an implemented function (and every call with D1_VERBOSE=2).
#define TRACE()                                                                                \
    do {                                                                                       \
        static atomic_int _seen;                                                               \
        if (g_verbose >= 2 || !atomic_exchange(&_seen, 1))                                     \
            d1_log("[hle] %s", __func__);                                                      \
    } while (0)

// ---- modules ----
#define MAX_MODULES 8
typedef struct Module {
    char name[64];
    int id;      // 0-based index
    int tls_modid; // 1-based TLS module id
    u64 base;
    u64 size;
    u8* file;
    size_t file_size;
    // dynamic info (pointers into file)
    const char* strtab;
    const u8* symtab;
    u64 symtab_size;
    const u8* rela;
    u64 rela_size;
    const u8* jmprel;
    u64 jmprel_size;
    u64 init_addr, fini_addr;
    u64 entry;
    u64 procparam; // absolute, 0 if none
    // TLS
    u64 tls_vaddr, tls_filesz, tls_memsz, tls_align, tls_offset;
    // eh_frame_hdr
    u64 eh_hdr, eh_hdr_size;
    // library / module name tables (id -> name)
    char* import_libs[128];
    char* import_mods[128];
    char* export_libs[64];
    struct { u64 addr; u64 size; int prot; } segs[4];
    int nsegs;
} Module;

extern Module g_modules[MAX_MODULES];
extern int g_num_modules;
Module* d1_module_by_addr(u64 addr);
u8* d1_near_alloc(u64 near, u32 n);
u8* d1_near_rw_alloc(u64 near, u32 n);
void d1_detour_track_code(u64 addr, u32 n);
int d1_detour_seal(void);
int d1_detour_is_sealed(void);
void d1_code_poke(u64 addr, const void* bytes, u32 n);
int d1_render_height(void);      // loader.c: the display's height, which the interface is drawn for: 1080, or the raised height it started with
int d1_render_width(void);
int d1_detour(u64 va, const u8* span, u32 len, void (*cb)(u64* regs, float* xmm));
u8* d1_detour_stack(u64* regs);  // in a detour: where the game's rsp points
enum D1GuardReg { D1_GUARD_RDI, D1_GUARD_RCX, D1_GUARD_RAX, D1_GUARD_RSI, D1_GUARD_R9, D1_GUARD_R13 };
int d1_pointer_guard(u64 va, const u8* span, u32 site_len, enum D1GuardReg reg,
                     const u8* compare, u32 clen, const u8* normal, u32 nlen, u64 normal_va,
                     const u8* skip_code, u32 slen, u64 skip_va, u64* counter);
const char* d1_bad_package(void);      // hle_kernel.c: the first package file the game refuses, or ""
void d1_error_box(const char* text);   // input.c: an error box on both systems (SDL's on Linux)
void d1_gpu_gone(const char* what, int vk_result) __attribute__((noreturn));   // vk.c: says so in a box and ends the game
void d1_guards_install(void);       // d1guard.c
void d1_shot_square(void);          // vk.c: like the F12 screenshot, the square in the middle only, without what is drawn over the game
void d1_shot_key(void);             // the screenshot key: also to the clipboard (g_set.shot_copy)
int d1_shot_busy(void);
void d1_damage_install(void);       // d1damage.c: how hard the player hits enemies and they hit back, for the mods
void d1_ammo_fill(void);            // all three kinds, for the mods (d1play.c)
void d1_ammo_install(void);         // d1ammo.c: using an Ammo Synthesis fills that ammunition
void d1_sparrow_install(void);      // d1sparrow.c: a quick press of the button that calls the Sparrow, for the mods
int d1_local_entity(u32* entity);   // d1tele.c: the local Guardian's entity handle
int d1_local_unit(u64* player, u64* unit);  // d1tele.c: where the local player's record and Guardian lie
int d1_object(u32 handle, u64* at);  // d1tele.c: where the object with this handle lies
void d1_tele_place(const float pos[3]);  // there, in this world, on the next tick
const char* d1_local_body(u64* unit, u64* transform, u64* body);  // our Guardian's; NULL, or why there is none
void d1_tele_install(void);         // d1tele.c: Game:Main tick hook for queued teleports
void d1_tele_note_tick_hook(void);  // d1tele.c: notes an existing Game:Main tick caller
int d1_tele_tick(void);             // d1tele.c: applies any queued teleport on Game:Main
int d1_tele_status(char* out, int n);
int d1_guard_fault(u64 rip, u64* rax);  // from the crash handlers: 1 when the fault is handled and the game goes on
void d1_prompts_install(void);      // d1prompts.c: keys and mouse buttons in the game's prompts
void d1_prompts_input(int pad);     // which was used last: 0 keyboard or mouse, 1 the controller
int d1_prompts_pad(const char* name);  // the controller whose buttons are shown for the DualShock 4's (d1padart.h), NULL: the game's own; 0: no such
u16 d1_prompts_icon(u16 ch);           // the game's icon that a character on the screen stands for
int d1_prompts_available(void);
int d1_prompts_interact_visible(void); // 1 while a hold-Square world/Ghost prompt texture is on screen
int d1_prompts_orbit_visible(void);    // 1 while Ghost Nav Mode's hold-Triangle Go to Orbit texture is on screen
int d1_prompts_classify(const u8* rgba, int n);         // which pad button an n*n texture shows, or -1
int d1_prompts_button(int button);                      // the picture to show for it now, or -1: the game's own
int d1_prompts_button_size(int pic);                    // how wide to draw it
void d1_prompts_button_draw(int pic, u8* rgba, int n);  // draws that picture
void d1_prompts_report(void);      // logs the symbols drawn as text (with a frame capture)
void d1_guards_poll(void);
void d1_jobs_boot(void);            // d1jobs.c: D1_JOB_THREADS
int d1_job_threads_parse(const char* s, u8* job, u8* async);
void d1_rate_boot(void);            // d1rate.c: fixed sim rate + decoupled render rate
int d1_rate_sim(void);              // d1rate.c: fixed simulation tick rate (Hz)
int d1_render_cap(void);            // host render limit, zero when uncapped or coupled
int d1_interp_boot(void);           // d1interp.c: decoupled fixed-sim + interpolated render
int d1_interp_enabled(void);
void d1_cloth_tick_boot(void);      // d1interp.c: the cloth step without interpolation
void d1_mouse_latch_tick(float* in_flight_yaw, float* in_flight_pitch, int reset_only); // d1mouse.c: Phase 4 late-latch
#include "input_timing.h"
int d1_mouse_look_active(void);
// Returns the look state's generation, which d1_mouse_refresh_angles checks.
u64 d1_mouse_pending_angles(float* pend_yaw, float* pend_pitch, float* in_flight_yaw,
                                    float* in_flight_pitch, int* active_out);
int d1_mouse_refresh_angles(u64 generation, float* yaw, float* pitch);
typedef enum {
    D1_INPUT_DEV_NONE = 0,
    D1_INPUT_DEV_KBM = 1,
    D1_INPUT_DEV_GAMEPAD = 2,
} D1InputDevice;
void d1_input_note_device(D1InputDevice dev);
D1InputDevice d1_input_active_device(void);
int d1_mouse_kbm_gp_active(void);
int d1_mouse_controller_layout_active(void);
enum {
    D1_VEH_CTX_MASK   = 0x3E, // build 56578 0x746830 seated vehicle context bits (0x02..0x20)
    D1_VEH_CTX_ARMED  = 0x10, // the vehicle has a weapon
    // Known: build 56578 0x745C38 treats 0x80 and 0x01 (on foot) as one group. Assumed: it means a sword or relic is held.
    D1_SWORD_CTX_MASK = 0x80,
};
int d1_mouse_vehicle_ctx(void);
int d1_mouse_in_vehicle(void);
int d1_mouse_director(void);               // the Director has the cursor
int d1_cinematic_playing(void);            // d1mouse.c: a cinematic (video or in-engine film) plays
int d1_mouse_in_sword(void);
void d1_mouse_focus_lost(void);
void d1_flip_submitted(u64 dcb_array, u64 gnm_ns);  // for late extraction
#ifdef __linux__
void d1_submit_irq(void);
void d1_submit_eop(u64 gnm_ns, u64 addr, u32 value);
#endif
void d1_mem_hugepage_report(void);  // hle_kernel.c
int d1_vk_device_early(void);       // vk.c
int d1vk_dmem_back(u64 va, u64 len, int prot);

int d1_flip_immediate(void);       // d1rate.c: present flips as they arrive

// ---- threads / TLS ----
typedef struct Tcb {
    struct Tcb* self;
    u64* dtv;
    void* thread;
    void* spare[2];
    u64 canary;
    void* fiber;
} Tcb;

typedef struct GThread GThread;
Tcb* d1_tcb_create(void);
void d1_tcb_set(Tcb* tcb);
Tcb* d1_tcb_get(void);
GThread* d1_thread_adopt_main(const char* name);

// ---- generated tables ----
typedef struct { const char* nid; const char* name; } NidName;
typedef struct { const char* nid; const char* lib; const char* name; void* fn; u32 calls; u32 data; } HleEntry;
void d1_hle_trace_mark(const char* why); // D1_HLE_TRACE=1: report the HLE calls that start after this moment

// calls a guest function on a terminal frame (see stub.S)
PS4_SYSV_ABI u64 d1_call_guest(void* fn, u64 a0, u64 a1, u64 a2);
void d1_guest_fp(void);  // hle_kernel.c: this thread computes as a PS4 thread does; call it before the game's code runs there

// ---- event queues / memory (hle_kernel.c) ----
typedef struct GEqueue GEqueue;
int d1_eq_add(GEqueue* q, u64 ident, s16 filter, void* udata, u64 data);
void d1_eq_trigger(u64 ident, s16 filter, u64 data, int display);
int d1_mem_valid(u64 addr, u64 len);
// Direct memory: each map is private process memory, imported into Vulkan; the GPU page table
// covers guest addresses below D1_GPU_VA_LIMIT in 16 KiB pages.
#define D1_GPU_PAGE_SHIFT 14
#define D1_GPU_PAGE (1ull << D1_GPU_PAGE_SHIFT)
#define D1_GPU_PAGES (1u << 21)
#define D1_GPU_VA_LIMIT ((u64)D1_GPU_PAGES << D1_GPU_PAGE_SHIFT)  // 32 GiB
u64 d1_gpu_pages_gen(void);  // goes up with every change to the maps d1_gpu_regions lists
int d1_gpu_regions(u64* gen, u64 (*out)[4], int max);  // current direct maps: {address, length, driver backing id, offset in it}
// geometry cache (vk.c): [addr, addr+len) is about to be written by the GPU or the command
// processor (other CPU writes are found by themselves), or its mapping changes
void d1_geo_drop(u64 addr, u64 len);
void d1_geo_unmap(u64 addr, u64 len);
u64 d1_gpu_work_count(void);  // submissions queued for the GPU thread so far (hle_gpu.c)
u64 d1_gpu_work_current(void);  // the number of the one it is executing
#define FILTER_VIDEO_OUT ((s16)-13)
#define FILTER_GRAPHICS ((s16)-14)

// ---- input / status ----
typedef struct { u32 buttons; u8 lx, ly, rx, ry, l2, r2; } PadState;
void d1_input_get(PadState* out);
void d1_input_rumble(u8 large, u8 small);   // scePadSetVibration
void d1_input_rumble_stop(void);
void d1_input_light(u8 r, u8 g, u8 b);      // scePadSetLightBar

// Canonical Destiny 1 gameplay action slots (build 56578 s_game_input_state action[0..16]).
// Keyboard + Mouse writes directly into these slots via c_input_abstraction, completely separate
// from PadState and immune to Destiny 1's in-game PS4 Controller Button Layout presets.
enum {
    D1_ACT_AIM      = 0,  // L2
    D1_ACT_FIRE     = 1,  // R2
    D1_ACT_UP       = 2,  // D-Pad Up (Emote)
    D1_ACT_DOWN     = 3,  // D-Pad Down (Emote)
    D1_ACT_LEFT     = 4,  // D-Pad Left (Emote)
    D1_ACT_RIGHT    = 5,  // D-Pad Right (Emote)
    D1_ACT_OPTIONS  = 6,  // Character / Menu
    D1_ACT_TOUCHPAD = 7,  // Ghost / Director
    D1_ACT_SPRINT   = 8,  // L3
    D1_ACT_R3       = 9,  // R3 / Highlight
    D1_ACT_JUMP     = 10, // Cross
    D1_ACT_CROUCH   = 11, // Circle
    D1_ACT_RELOAD   = 12, // Square (Reload / Interact)
    D1_ACT_SWITCH   = 13, // Triangle (Switch / Heavy weapon)
    D1_ACT_GRENADE  = 14, // L1
    D1_ACT_MELEE    = 15, // R1
    D1_ACT_TOUCH2   = 16, // Touchpad secondary slot
    D1_ACT_COUNT    = 17,
};
typedef struct {
    u32 actions;                // bitmask of (1u << D1_ACT_*) held inputs
    u32 tap_seq[D1_ACT_COUNT];  // monotonic per-action discrete edge counters (mouse wheel notches)
    u32 tap_flush_seq;          // incremented on focus loss to discard buffered taps
    float move_fb;              // +1.0 forward (W), -1.0 back (S)
    float move_lr;              // +1.0 left (A), -1.0 right (D)
    float look_kx;              // optional keyboard look yaw
    float look_ky;              // optional keyboard look pitch
} D1KbmGameplayState;
void d1_kbm_get(D1KbmGameplayState* out);
int d1_input_loop(volatile int* game_running);
void d1_input_check(void);  // ends the program when SDL3 is missing (unless D1_NO_WINDOW)
int d1_input_window_pixels(u32* w, u32* h);
void d1_status_note_file(const char* path);
const char* d1_status_line(void);
int d1_thread_count(void);
const char* d1_thread_name(void);
u64 d1_flip_count(void);

// ---- Windows host layer (win32.c) ----
#ifdef _WIN32
u32 d1w_tls_slot(void);           // the Win32 TLS slot holding each thread's PS4 TCB
void d1w_tcb_set(Tcb* tcb);
Tcb* d1w_tcb_get(void);
void d1w_install_crash_handler(void);
int d1w_screen(int* w, int* h);
void d1w_end_process(int code);
int d1w_where(u64 addr, char* buf, size_t n);  // code in a Windows module: "name+0xoffset" (1), else 0
void d1w_make_room(u64 base, u64 size);        // the eboot's fixed address, kept in a fresh process when something sits there
int d1w_thread_times(int max, int* tid, size_t stride, unsigned long* ticks, char* name);  // [cpu] line
void d1w_timer_init(void);        // D1_TIMER_RES: 0.5 ms timer resolution, power-throttling opt-out
// Windows' write watch: fn is called with each written 4 KiB page of [addr, addr+len) since it
// was last asked (and with every page it cannot answer for); reset returns 0 when it took
void d1w_written(u64 addr, u64 len, void (*fn)(u64 page, void* arg), void* arg);
void d1w_window_icon(void);
int d1w_watch_reset(u64 addr, u64 len);
unsigned long long d1w_ram(void);  // bytes installed
void d1w_error_box(const char* text);
void d1_crash_report(const char* what, u64 rip, u64 fault, u64 rsp, u64 rax, u64 rdi, u64 rsi, int code);  // loader.c
#endif

// D1_WAIT_STATS: d1_ws_now() is 0 when off; d1_ws_add(what, site, t0) books the time since t0 (hle_kernel.c)
u64 d1_ftl_now(void);        // D1_FRAME_TIMELINE: 0 when off (hle_gpu.c)
extern u64 d1_prof_xlat_ns, d1_prof_ce_ns;  // D1_FRAME_TIMELINE: sums for the [time] line (draw.c)
u64 d1_prof_now(void);  // for those sums: 0 when off, else the CPU counter in ns (cheap enough per operation)
void d1_ftl_gpu_time(u64 tv, u64 ns);  // a batch took ns on the GPU (draw.c)
void d1_ftl_qsubmit(u64 tl);  // a batch went to the Vulkan queue (draw.c)
u64 d1_ws_now(void);
void d1_ws_add(const char* what, u64 ra, u64 t0);

// ---- misc ----
u64 d1_tsc_freq(void);
const char* d1_user_name(void); // the Guardian name to sign in as (see hle_system.c)

// shadNet (shadnet.c): PSN's stand-in on the project's servers
#define D1_PUSH_MAX_EXTD 16
typedef struct { char key[33]; char value[160]; } D1PushExtd;
typedef struct {
    char service[64];         // npServiceName, "" for a basic push
    u32 label;                // npServiceLabel
    char type[65];            // the data type, "np:service:..."
    const char* data;         // the event body (valid during d1_webapi_push only)
    u32 data_len;
    char from[17], to[17];    // online ids, "" when not sent
    int nextd;
    D1PushExtd extd[D1_PUSH_MAX_EXTD];
    u64 from_account, to_account;
} D1Push;
void d1_shadnet_start(void);
// d1discord.c: the "what I'm playing" status (D1_DISCORD=1).
void d1_discord_start(void);
void d1_discord_stop(void);
int d1_doing(char* out, size_t n);  // "The Wakening (Story mission · Moon)", as the servers say it for Discord; 0: not known
int d1_shadnet_token(char* out, size_t cap); // 1 with the web API token while signed in
void d1_shadnet_status(char* out, size_t cap);
int d1_shadnet_mod_send(const char* json, size_t n); // a mod's message (ModMessage); 1 when it went out
void d1_webapi_push(const D1Push* ev);      // hle_net.c: queue a push for the game (any thread)
void d1_sysevent_push(u32 type, const void* param, size_t n); // hle_system.c: a system service event
// fireteam invitations (hle_net.c)
typedef struct { char invitation[61], session[46], from[17]; u64 from_account; s64 valid_until_ms; } D1Invite;
int d1_invites(D1Invite* out, int max);      // pending, newest last
int d1_invite_accept(const char* invitation); // tells the game (SESSION_INVITATION); 0 when unknown
void d1_invite_decline(const char* invitation);
// the server says to join that fireteam (a mod's "join"): as accepting that invitation
int d1_invite_join(const char* session, const char* invitation);
PS4_SYSV_ABI int d1_invite_send(const char* session, const char* const* to, int n, const char* message); // 1 when sent // sysv: it calls the sysv HLE functions (gcc cannot mix the two in one frame here)
// Play together (hle_net.c): this game's own address among the players, 0 without one
u32 d1_net_self(void);
int d1_net_moved_init(void);               // -1: D1_NET_MOVED_PORTS is malformed
u16 d1_net_moved_port(u32 addr, u16 port); // addr in network byte order
const char* d1_nid_name(const char* nid);
void d1_exit_summary(int code) __attribute__((noreturn));
void d1_end_process(int code) __attribute__((noreturn));  // at once, without the summary
void d1_game_report_begun(void);  // loader.c: this thread writes the game's own crash report
extern const char* g_app0;   // the game folder
extern const char* g_base;   // optional base-game directory (when the update is a separate folder)
extern const char* g_userdir; // writable dir for /data, /temp0, /download0, savedata
extern u64 g_procparam;
extern void* g_heap_api;

// ---- errors ----
#define ORBIS_OK 0
#define KERR(bsd) ((s32)(0x80020000u | (u32)(bsd)))
int d1_errno_to_bsd(int e);
// FreeBSD errno numbers that differ from Linux
#define BSD_EPERM 1
#define BSD_ENOENT 2
#define BSD_ESRCH 3
#define BSD_EINTR 4
#define BSD_EIO 5
#define BSD_EBADF 9
#define BSD_EDEADLK 11
#define BSD_ENOMEM 12
#define BSD_EACCES 13
#define BSD_EFAULT 14
#define BSD_EBUSY 16
#define BSD_EEXIST 17
#define BSD_ENOTDIR 20
#define BSD_EISDIR 21
#define BSD_EINVAL 22
#define BSD_ENOSPC 28
#define BSD_EAGAIN 35
#define BSD_ENOTEMPTY 66
#define BSD_ETIMEDOUT 60
#define BSD_ENOSYS 78
#define BSD_ECANCELED 85

int* d1_guest_errno(void);

// Vulkan (vk.c) and the window's Vulkan hooks (input.c)
int d1_vk_enabled(void);
int d1_vk_init(void* window);
void d1_vk_init_hidden(void);
int d1_vk_ready(void);
int d1_vk_present(u64 addr, u32 w, u32 h, u32 pitch, const D1PresentTiming* timing);
int d1_vk_guest_dev(u64 addr, u64 len, u64* dev);
const char* const* d1_window_vk_extensions(u32* n);
int d1_window_vk_surface(void* instance, void* surface_out);

// renderer front end (render.c)
void d1_render_draw(const u32* ctx, const u32* sh, const u32* uc, const void* drawinfo);
int d1_render_cp_write(u64 addr, const void* src, u64 len);  // 1: the renderer queued the write itself
int d1_render_ce_dump(u64 addr, const void* src, u64 len); // 1: a private copy was kept for the draws
int d1_render_label_write(u64 addr, const void* src, u64 len); // same, for fence labels (always queued while draws are pending)
int d1_render_dma(u64 dst, u64 src, u64 n, int fill, u32 val);  // DMA_DATA as a GPU copy; 0: do it the old way
void d1_render_dma_read(u64 a, void* out, u64 len);  // guest memory as it will be after pending DMA copies
int d1_render_dma_overlap(u64 a, u64 len);
void d1_render_flush_why(int why);  // 1 interrupt, 2 end of submission, 3 DMA copy
void d1_render_dispatch(const u32* sh, u32 gx, u32 gy, u32 gz, int indirect);
void d1_render_frame(void);
void d1_render_summary(void);
int d1_video_display_index(u64 addr);
float d1_video_gamma(void);

// F12 screenshot: asked for from the window (vk.c saves the next presented frame), written with SDL (input.c)
void d1_shot_request(void);
const char* d1_input_picture_ext(void);
int d1_input_save_picture(const char* path, void* rgb, int w, int h);
void d1_input_copy_picture(const char* path, const void* rgb, int w, int h);

// frame capture (gpu_capture.c)
enum { CAP_DCB, CAP_CCB, CAP_COMPUTE };
int d1_capture_active(void);
void d1_capture_request(void);
void d1_capture_begin_stream(const u32* cb, u64 ndw, int kind, int depth);
void d1_capture_packet(int kind, u32 op, const u32* body, u32 nbody);
void d1_capture_frame_boundary(u32 buf_idx);
void d1_capture_note_display(s32 start, void* const* addrs, s32 n, const void* attr);
void d1_capture_init(void);
// game memory the CPU wrote where we can see it (file reads): textures there are looked at again
void d1_draw_note_cpu_write(u64 addr, u64 len);
