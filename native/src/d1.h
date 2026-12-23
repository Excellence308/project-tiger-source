// SPDX-License-Identifier: GPL-2.0-or-later
// d1native - standalone Linux loader for the Destiny 1 (PS4, v1.33) executable.
// Personal research tool. Uses your own copy of the game; nothing from the game is included.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdatomic.h>
#include "frame_stats.h"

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

// ---- logging ----
extern int g_verbose;
void d1_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#define D1_LOG_RING 40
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
int d1_render_height(void);      // loader.c: what the game renders at: 1080, or the raised height it started with
int d1_detour(u64 va, const u8* span, u32 len, void (*cb)(u64* regs, float* xmm));
enum D1GuardReg { D1_GUARD_RDI, D1_GUARD_RCX, D1_GUARD_RAX };
int d1_pointer_guard(u64 va, const u8* span, u32 site_len, enum D1GuardReg reg,
                     const u8* compare, u32 clen, const u8* normal, u32 nlen, u64 normal_va,
                     const u8* skip_code, u32 slen, u64 skip_va, u64* counter);
void d1_guards_install(void);       // d1guard.c
void d1_prompts_install(void);      // d1prompts.c: keys and mouse buttons in the game's prompts
void d1_prompts_input(int pad);     // which was used last: 0 keyboard or mouse, 1 the controller
int d1_prompts_available(void);
int d1_prompts_interact_visible(void); // 1 while a hold-Square world/Ghost prompt texture is on screen
int d1_prompts_orbit_visible(void);    // 1 while Ghost Nav Mode's hold-Triangle Go to Orbit texture is on screen
int d1_prompts_classify(const u8* rgba, int n);         // which pad button an n*n texture shows, or -1
int d1_prompts_button(int button);                      // the picture to show for it now, or -1: the game's own
void d1_prompts_button_draw(int pic, u8* rgba, int n);  // draws that picture
void d1_prompts_note_glyph(u32 cp);                     // records text symbol U+E000..U+E0FF for F12 reports
void d1_prompts_report(void);      // logs the symbols drawn as text (with a frame capture)
void d1_guards_poll(void);
void d1_rate_boot(void);            // d1rate.c: fixed sim rate + decoupled render rate
int d1_rate_sim(void);              // d1rate.c: fixed simulation tick rate (Hz)
int d1_render_cap(void);            // host render limit, zero when uncapped or coupled
int d1_interp_boot(void);           // d1interp.c: decoupled fixed-sim + interpolated render
int d1_interp_enabled(void);
void d1_mouse_latch_tick(float* in_flight_yaw, float* in_flight_pitch, int reset_only); // d1mouse.c: Phase 4 late-latch
typedef struct { u64 yaw_ns, pitch_ns, generation; } MouseTiming;
int d1_mouse_look_active(void);
MouseTiming d1_mouse_pending_angles(float* pend_yaw, float* pend_pitch, float* in_flight_yaw,
                                    float* in_flight_pitch, int* active_out);
int d1_mouse_refresh_angles(MouseTiming* motion, float* yaw, float* pitch);
typedef enum {
    D1_INPUT_DEV_NONE = 0,
    D1_INPUT_DEV_KBM = 1,
    D1_INPUT_DEV_GAMEPAD = 2,
} D1InputDevice;
void d1_input_note_device(D1InputDevice dev);
D1InputDevice d1_input_active_device(void);
int d1_mouse_controller_layout_active(void);
void d1_mouse_reset_timing(void);
int d1_tele_tick(void);
int d1_tele_status(char* out, int n);
// d1glyphs.c: procedural Destiny-2-style PC keycap glyph atlas for destiny_symbols_ps4.ttf.
// All physical PC keycaps are pre-baked at U+E200..U+E259 so rebinding keys updates glyphs live.
enum {
    D1_PC_CP_ENTER  = 0xE200,
    D1_PC_CP_ESC    = 0xE201,
    D1_PC_CP_SPACE  = 0xE202,
    D1_PC_CP_TAB    = 0xE203,
    D1_PC_CP_SHIFT  = 0xE204,
    D1_PC_CP_CTRL   = 0xE205,
    D1_PC_CP_ALT    = 0xE206,
    D1_PC_CP_BKSP   = 0xE207,
    D1_PC_CP_CAPS   = 0xE208,
    D1_PC_CP_WASD   = 0xE209,
    D1_PC_CP_LMB    = 0xE20A,
    D1_PC_CP_RMB    = 0xE20B,
    D1_PC_CP_MMB    = 0xE20C,
    D1_PC_CP_MOUSE  = 0xE20D,
    D1_PC_CP_M4     = 0xE20E,
    D1_PC_CP_M5     = 0xE20F,
    D1_PC_CP_MWU    = 0xE210,
    D1_PC_CP_MWD    = 0xE211,
    D1_PC_CP_UP     = 0xE212,
    D1_PC_CP_RIGHT  = 0xE213,
    D1_PC_CP_DOWN   = 0xE214,
    D1_PC_CP_LEFT   = 0xE215,
    D1_PC_CP_MINUS  = 0xE216,
    D1_PC_CP_EQUAL  = 0xE217,
    D1_PC_CP_LBRACK = 0xE218,
    D1_PC_CP_RBRACK = 0xE219,
    D1_PC_CP_BSLASH = 0xE21A,
    D1_PC_CP_SEMI   = 0xE21B,
    D1_PC_CP_APOS   = 0xE21C,
    D1_PC_CP_GRAVE  = 0xE21D,
    D1_PC_CP_EMPTY  = 0xE21F,
    D1_PC_CP_A      = 0xE220, // 0xE220..0xE239 = A..Z
    D1_PC_CP_0      = 0xE23A, // 0xE23A..0xE243 = 0..9
    D1_PC_CP_F1     = 0xE244, // 0xE244..0xE24F = F1..F12
    D1_PC_CP_COMMA  = 0xE250,
    D1_PC_CP_PERIOD = 0xE251,
    D1_PC_CP_SLASH  = 0xE252,
    D1_PC_CP_INS    = 0xE253,
    D1_PC_CP_DEL    = 0xE254,
    D1_PC_CP_HOME   = 0xE255,
    D1_PC_CP_END    = 0xE256,
    D1_PC_CP_PGUP   = 0xE257,
    D1_PC_CP_PGDN   = 0xE258,
    D1_PC_CP_QMARK  = 0xE259,
    D1_PC_CP_LAST   = 0xE259,
};
int d1_glyphs_active(void);
u16 d1_glyphs_cp_for_bind(u16 bind_code);
u16 d1_glyphs_cp_for_action(int action_idx, u16 prefer_sc, u16 fallback_cp);
int d1_glyphs_patch_ttf(const u8* src, u32 src_len, const char* font_dir, u8** out_buf, u32* out_len);
const char* d1_glyphs_resolve_path(const char* host_path, int is_write, char* out, size_t out_n);
FlipTiming d1_input_take_flip(u64 dcb_array);
typedef int (*D1UsleepHook)(u64 caller, u32 us);
void d1_kernel_set_usleep_hook(D1UsleepHook fn);
#ifdef __linux__
typedef int (*D1SubmitSleepHook)(u64 caller, u32 us);
void d1_submit_sleep_register(D1SubmitSleepHook fn);
int d1_submit_sleep(u64 caller, u32 us);
void d1_submit_irq(u64 gnm_ns, u64 dispatch_ns);
void d1_submit_eop(u64 gnm_ns, u64 addr, u32 value);
void d1_submit_drained(u64 gnm_ns, u64 first_ns, unsigned irqs);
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
extern _Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
static inline int d1_mem_valid_fast(u64 addr, u64 len) {
    u64 end = addr + len;
    u64 last = len ? end - 1 : addr;
    if (__builtin_expect(addr != 0 && end >= addr && last < D1_GPU_VA_LIMIT, 1)) {
        u64 p0 = addr >> D1_GPU_PAGE_SHIFT;
        if (__builtin_expect(p0 == (last >> D1_GPU_PAGE_SHIFT), 1)) {
            u64 w = __atomic_load_n(&d1_valid_bitmap[p0 >> 6], __ATOMIC_RELAXED);
            if (__builtin_expect((w >> (p0 & 63)) & 1, 1)) return 1;
        }
    }
    return d1_mem_valid(addr, len);
}
const u32* d1_gpu_pages(u64* gen);  // physical page + 1 for each guest page, 0 = unmapped
int d1_gpu_regions(u64* gen, u64 (*out)[4], int max);  // current direct maps: {address, length, driver backing id, offset in it}
u64 d1_dmem_extent(void);  // bytes of direct memory handed out so far
u64 d1_dmem_size(void);
#define FILTER_VIDEO_OUT ((s16)-13)
#define FILTER_GRAPHICS ((s16)-14)

// ---- input / status ----
typedef struct { u32 buttons; u8 lx, ly, rx, ry, l2, r2; } PadState;
void d1_input_get(PadState* out);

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
int d1w_where(u64 addr, char* buf, size_t n);  // code in a Windows module: "name+0xoffset" (1), else 0
int d1w_thread_times(int max, int* tid, size_t stride, unsigned long* ticks, char* name);  // [cpu] line
void d1w_timer_init(void);        // D1_TIMER_RES: 0.5 ms timer resolution, power-throttling opt-out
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
int d1_shadnet_token(char* out, size_t cap); // 1 with the web API token while signed in
void d1_shadnet_status(char* out, size_t cap);
void d1_webapi_push(const D1Push* ev);      // hle_net.c: queue a push for the game (any thread)
void d1_sysevent_push(u32 type, const void* param, size_t n); // hle_system.c: a system service event
// fireteam invitations (hle_net.c)
typedef struct { char invitation[61], session[46], from[17]; u64 from_account; s64 valid_until_ms; } D1Invite;
int d1_invites(D1Invite* out, int max);      // pending, newest last
int d1_invite_accept(const char* invitation); // tells the game (SESSION_INVITATION); 0 when unknown
void d1_invite_decline(const char* invitation);
PS4_SYSV_ABI int d1_invite_send(const char* session, const char* const* to, int n, const char* message); // 1 when sent // sysv: it calls the sysv HLE functions (gcc cannot mix the two in one frame here)
// Play together (hle_net.c): this game's own address among the players, 0 without one
u32 d1_net_self(void);
const char* d1_nid_name(const char* nid);
void d1_exit_summary(int code) __attribute__((noreturn));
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
int d1_vk_ready(void);
int d1_vk_present(u64 addr, u32 w, u32 h, u32 pitch, const FrameWork* work);
int d1_vk_guest_dev(u64 addr, u64 len, u64* out_dev);
const char* const* d1_window_vk_extensions(u32* n);
int d1_window_vk_surface(void* instance, void* surface_out);

// renderer front end (render.c)
void d1_render_draw(const u32* ctx, const u32* sh, const u32* uc, const void* drawinfo);
void d1_render_flush(void);         // finish the GPU work recorded so far
void d1_render_gpu_write(u64 addr, u64 len);  // the command stream writes guest memory
int d1_render_cp_write(u64 addr, const void* src, u64 len);  // 1: the renderer queued the write itself
int d1_render_ce_dump(u64 addr, const void* src, u64 len); // 1: a private copy was kept for the draws
int d1_render_label_write(u64 addr, const void* src, u64 len); // same, for fence labels (always queued while draws are pending)
int d1_render_dma(u64 dst, u64 src, u64 n, int fill, u32 val);  // DMA_DATA as a GPU copy; 0: do it the old way
void d1_render_dma_read(u64 a, void* out, u64 len);  // guest memory as it will be after pending DMA copies
int d1_render_dma_overlap(u64 a, u64 len);
void d1_render_flush_why(int why);  // 1 interrupt, 2 end of submission, 3 DMA copy
void d1_render_dispatch(const u32* sh, u32 gx, u32 gy, u32 gz, int indirect);
void d1_render_tex_census(const u32* sh);
u64 d1_render_frame(FrameWork* work);
void d1_render_summary(int exiting);
int d1_video_display_index(u64 addr);
float d1_video_gamma(void);

// frame capture (gpu_capture.c)
enum { CAP_DCB, CAP_CCB, CAP_COMPUTE };
int d1_capture_active(void);
void d1_capture_request(void);
void d1_capture_begin_stream(const u32* cb, u64 ndw, int kind, int depth);
void d1_capture_packet(int kind, u32 op, const u32* body, u32 nbody);
void d1_capture_frame_boundary(u32 buf_idx);
void d1_capture_note_display(s32 start, void* const* addrs, s32 n, const void* attr);
void d1_capture_init(void);
