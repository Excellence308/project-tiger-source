/* SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The mod runtime (d1mod.h). Every mod has its own script engine with no files, network, processes
 * or clock of its own; what it can do is the list of host functions below and prelude.js. */
#include "d1mod.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d1mod_js.h"
#include "d1mod_os.h"
#include "quickjs.h"

#define MAX_MODS 64
#define MAX_FILE (1 << 20)
#define MEMORY_LIMIT (32 << 20)
#define STACK_LIMIT (256 << 10)
/* Seconds. A callback is meant to take under 4 ms; over SLOW counts against the mod, and at STOP
 * it is cut off for good. Both count only when the wall clock and this thread's processor time are
 * over: waiting (a busy PC, a slow disk or socket) is not the mod's doing. */
#define SLOW 0.020
#define STOP 0.100
#define LOAD_STOP 0.500 /* a mod's first run */
#define JOIN_GAP 3.0    /* seconds between two joins */
#define QUEUE 64
#define NET_IN 16384
#define NET_OUT 4096
#define MAX_DRAWS 2000 /* per mod and frame */
#define TEXT_BYTES 1024
#define NOTICE_SECONDS 8.0
#define MAX_SAVES 8 /* per mod and frame */

typedef struct {
    D1ModInfo info;
    char dir[D1OS_PATH];
    char main[128];
    char* defs;     /* its settings, as mod.json describes them */
    char* settings; /* their values */
    char* opens;    /* "|enter|y|": the keys it sees without holding the keyboard */
    char session[48], invitation[64]; /* the join the server last sent it, unused */
    double joined_at;
    int bad;        /* refused, or not for these servers: never runs */
    int dead;       /* switched off for errors, for this session */
    JSRuntime* rt;
    JSContext* ctx;
    JSValue emit;
    double overrun[3];
    int overruns, unhandled, draws;
    int no_sprint_cooldown; /* it wants none */
    int no_sparrow_wait;    /* the same */
    unsigned buttons[2];    /* those it holds for the player, and those it blocks */
    double send_left, send_at, log_left, log_at;
    struct { char key[33]; char* json; } save[MAX_SAVES]; /* settings it changed itself: taken over with the next frame */
    int saves;
} Mod;

typedef struct {
    char* json; /* NULL: the connection went up or down */
    size_t n;
    int up;
} Item;

/* guarded by the D1OS_API lock */
static struct {
    int started;
    D1ModHost host;
    Mod mods[MAX_MODS];
    int count;
    char state_path[D1OS_PATH], server[16];
    char* state; /* mods.json as last read */
    long long state_size, state_stamp;
    double next_poll, now;
    float w, h, scale;
    char where[16], activity[128], player[64], element[8];
    int in_menu, net_up;
    Mod* picture; /* who chose the scene's size */
    Mod* icons; /* who chose the button icons */
    Mod* camera; /* who has the player's view */
    Mod* behind; /* who has it in third person */
    Mod* damage; /* who says how hard hits are */
    Mod* play[D1MOD_PLAY_KINDS]; /* who has each thing that lasts */
    Mod* capture;
    Mod* abilities; /* whose colour the ability boxes have */
    int drawing;
    unsigned char keys[512]; /* 0: up, 1: down and the game got it, 2: down and consumed */
    char swallow;            /* the text the key that opened a box would also type */
    double swallow_until;
    char notice[160];
    double notice_until; /* 0: starts with the next frame */
    double begun, cpu, stop_after;
    int in_call;
    int interrupted;
    int taking; /* the host is taking the keyboard back */
    JSRuntime* tool_rt;
    JSContext* tool;
    JSValue loader;
} G;

/* guarded by the D1OS_QUEUE lock */
static struct {
    int open, count, dropped;
    Item item[QUEUE];
} Q;

static void say(const char* mod, const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (n >= (int)sizeof line) { /* drop a character the end cut in two */
        size_t at = sizeof line - 2;
        while (at && ((unsigned char)line[at] & 0xc0) == 0x80) at--;
        if ((unsigned char)line[at] >= 0xc0) line[at] = 0;
    }
    if (G.host.log) G.host.log(G.host.user, mod, line);
}

/* cuts at a character, never inside one */
static void copy(char* to, size_t cap, const char* from) {
    size_t n = from ? strlen(from) : 0;
    if (n >= cap)
        for (n = cap - 1; n && ((unsigned char)from[n] & 0xc0) == 0x80; n--) {}
    if (n) memcpy(to, from, n);
    to[n] = 0;
}

static char* dup_string(const char* s) {
    size_t n = strlen(s) + 1;
    char* d = (char*)malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

/* ---- keys: the names native/src/settings.c uses (a test holds the two together) ---- */

static const struct {
    int code;
    const char *token, *label;
} k_keys[] = {
    {40, "enter", "Enter"},       {41, "escape", "Esc"},         {42, "backspace", "Backspace"},
    {43, "tab", "Tab"},           {44, "space", "Space"},        {45, "minus", "-"},
    {46, "equals", "="},          {47, "left_bracket", "["},     {48, "right_bracket", "]"},
    {49, "backslash", "\\"},      {51, "semicolon", ";"},        {52, "apostrophe", "'"},
    {53, "grave", "`"},           {54, "comma", ","},            {55, "period", "."},
    {56, "slash", "/"},           {57, "caps_lock", "Caps Lock"}, {73, "insert", "Insert"},
    {74, "home", "Home"},         {75, "page_up", "Page Up"},    {76, "delete", "Delete"},
    {77, "end", "End"},           {78, "page_down", "Page Down"}, {79, "right", "Right"},
    {80, "left", "Left"},         {81, "down", "Down"},          {82, "up", "Up"},
    {88, "numpad_enter", "Num Enter"}, {98, "numpad_0", "Num 0"},
    {224, "left_control", "Left Ctrl"},  {225, "left_shift", "Left Shift"},  {226, "left_alt", "Left Alt"},
    {228, "right_control", "Right Ctrl"}, {229, "right_shift", "Right Shift"}, {230, "right_alt", "Right Alt"},
};
#define KEY_COUNT (sizeof k_keys / sizeof *k_keys)

static void key_token(int sc, char out[24]) {
    if (sc >= 4 && sc <= 29) snprintf(out, 24, "%c", 'a' + sc - 4);
    else if (sc >= 30 && sc <= 39) snprintf(out, 24, "%c", "1234567890"[sc - 30]);
    else if (sc >= 58 && sc <= 69) snprintf(out, 24, "f%d", sc - 57);
    else if (sc >= 89 && sc <= 97) snprintf(out, 24, "numpad_%d", sc - 88);
    else {
        snprintf(out, 24, "scancode_%d", sc);
        for (size_t i = 0; i < KEY_COUNT; i++)
            if (k_keys[i].code == sc) copy(out, 24, k_keys[i].token);
    }
}

static int key_code(const char* token) {
    char name[24];
    for (int sc = 1; sc < 232; sc++) {
        key_token(sc, name);
        if (!strcmp(name, token) && strncmp(name, "scancode_", 9)) return sc;
    }
    return 0;
}

static void key_label(const char* token, char out[24]) {
    int sc = key_code(token);
    copy(out, 24, token);
    if ((sc >= 4 && sc <= 29) || (sc >= 58 && sc <= 69)) out[0] = (char)(out[0] - 'a' + 'A');
    else if (sc >= 89 && sc <= 97) snprintf(out, 24, "Num %d", sc - 88);
    else
        for (size_t i = 0; i < KEY_COUNT; i++)
            if (k_keys[i].code == sc) copy(out, 24, k_keys[i].label);
}

/* ---- text: valid UTF-8 without control, direction or zero-width characters ---- */

static void clean_text(const char* s, size_t n, char* out, size_t cap) {
    const unsigned char* p = (const unsigned char*)s;
    size_t i = 0, o = 0;
    while (i < n && p[i]) {
        unsigned c = p[i];
        int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        unsigned cp = len > 1 ? c & (0x7fu >> len) : c;
        int ok = len > 0 && i + (size_t)len <= n;
        for (int k = 1; ok && k < len; k++) {
            ok = (p[i + k] & 0xc0) == 0x80;
            cp = (cp << 6) | (p[i + k] & 0x3f);
        }
        ok = ok && !(len == 2 && cp < 0x80) && !(len == 3 && cp < 0x800) && !(len == 4 && (cp < 0x10000 || cp > 0x10ffff)) &&
             !(cp >= 0xd800 && cp <= 0xdfff);
        const char* add = (const char*)p + i;
        size_t add_n = (size_t)len;
        if (!ok) add = "\xef\xbf\xbd", add_n = 3, len = 1;
        else if (cp < 0x20 || (cp >= 0x7f && cp < 0xa0) || cp == 0x2028 || cp == 0x2029) add = " ", add_n = 1;
        else if (cp == 0xad || cp == 0x61c || cp == 0x115f || cp == 0x1160 || (cp >= 0x200b && cp <= 0x200f) ||
                 (cp >= 0x202a && cp <= 0x202e) || (cp >= 0x2060 && cp <= 0x2069) || cp == 0x3164 || cp == 0xfeff ||
                 cp == 0xffa0 || cp == 0x2800 || (cp >= 0xe0000 && cp <= 0xe007f))
            add_n = 0;
        if (o + add_n >= cap) break;
        memcpy(out + o, add, add_n);
        o += add_n;
        i += (size_t)len;
    }
    out[o] = 0;
}

/* ---- engines ---- */

static JSContext* new_context(JSRuntime* rt) {
    JSContext* c = JS_NewContextRaw(rt);
    if (!c) return NULL;
    JS_AddIntrinsicBaseObjects(c);
    JS_AddIntrinsicEval(c); /* needed to load a script at all; prelude.js takes eval away */
    JS_AddIntrinsicRegExpCompiler(c);
    JS_AddIntrinsicRegExp(c);
    JS_AddIntrinsicJSON(c);
    JS_AddIntrinsicMapSet(c);
    JS_AddIntrinsicTypedArrays(c);
    JS_AddIntrinsicPromise(c);
    return c;
}

static void function(JSContext* c, JSValueConst on, const char* name, JSCFunction* f, int args) {
    JS_SetPropertyStr(c, on, name, JS_NewCFunction(c, f, name, args));
}

static void exception_text(JSContext* c, char* out, size_t cap) {
    JSValue e = JS_GetException(c);
    const char* s = JS_ToCString(c, e);
    copy(out, cap, s ? s : "out of memory");
    JS_FreeCString(c, s);
    JS_FreeValue(c, e);
    if (!s) JS_FreeValue(c, JS_GetException(c));
}

static JSValue is_key(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    const char* s = JS_ToCString(c, argv[0]);
    int ok = s && key_code(s) > 0;
    JS_FreeCString(c, s);
    return JS_NewBool(c, ok);
}

/* calls loader.js; returns its result as text to free(), NULL with the reason in why */
static char* tool_all(const char* name, const char* const in[5], char* why, size_t cap) {
    JSContext* c = G.tool;
    JS_UpdateStackTop(G.tool_rt);
    JSValue f = JS_GetPropertyStr(c, G.loader, name);
    JSValue argv[5];
    int argc = 0;
    while (argc < 5 && in[argc]) argv[argc] = JS_NewString(c, in[argc]), argc++;
    JSValue r = JS_Call(c, f, G.loader, argc, argv);
    char* out = NULL;
    if (JS_IsException(r)) {
        char text[256];
        exception_text(c, text, sizeof text);
        if (why) copy(why, cap, !strncmp(text, "Error: ", 7) ? text + 7 : text);
    } else {
        const char* s = JS_ToCString(c, r);
        if (s) out = dup_string(s);
        JS_FreeCString(c, s);
    }
    for (int i = 0; i < argc; i++) JS_FreeValue(c, argv[i]);
    JS_FreeValue(c, r);
    JS_FreeValue(c, f);
    return out;
}

static char* tool(const char* name, const char* a, const char* b, const char* d, char* why, size_t cap) {
    const char* in[5] = {a, b, d, NULL, NULL};
    return tool_all(name, in, why, cap);
}

static int tool_true(const char* name, const char* a, const char* b) {
    char* r = tool(name, a, b, NULL, NULL, 0);
    int yes = r && !strcmp(r, "true");
    free(r);
    return yes;
}

static int tool_start(void) {
    G.tool_rt = JS_NewRuntime();
    G.tool = G.tool_rt ? new_context(G.tool_rt) : NULL;
    if (!G.tool) return 0;
    JSContext* c = G.tool;
    JSValue f = JS_Eval(c, k_loader_js, sizeof k_loader_js - 1, "loader.js", JS_EVAL_TYPE_GLOBAL);
    JSValue arg = JS_NewCFunction(c, is_key, "isKey", 1);
    G.loader = JS_Call(c, f, JS_UNDEFINED, 1, &arg);
    JS_FreeValue(c, arg);
    JS_FreeValue(c, f);
    return !JS_IsException(G.loader);
}

/* ---- what a mod can call (through prelude.js) ---- */

static Mod* mod_of(JSContext* c) {
    return (Mod*)JS_GetContextOpaque(c);
}

static int numbers(JSContext* c, JSValueConst* argv, float* out, int n) {
    for (int i = 0; i < n; i++) {
        double d;
        if (JS_ToFloat64(c, &d, argv[i])) return 0;
        out[i] = d > -1e7 && d < 1e7 ? (float)d : 0;
    }
    return 1;
}

static int colour(JSContext* c, JSValueConst v, uint32_t* out) {
    int32_t i;
    if (JS_ToInt32(c, &i, v)) return 0;
    *out = (uint32_t)i;
    return 1;
}

static int text_arg(JSContext* c, JSValueConst v, char out[TEXT_BYTES]) {
    size_t n;
    const char* s = JS_ToCStringLen(c, &n, v);
    if (!s) return 0;
    clean_text(s, n, out, TEXT_BYTES);
    JS_FreeCString(c, s);
    return 1;
}

/* a call that is being stopped gets nothing more done */
static int may_draw(Mod* m) {
    return G.drawing && !G.interrupted && m->draws++ < MAX_DRAWS;
}

static JSValue h_now(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    return JS_NewFloat64(c, G.now);
}

static JSValue h_rect(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    float v[4], radius;
    uint32_t rgba;
    if (!numbers(c, argv, v, 4) || !colour(c, argv[4], &rgba) || !numbers(c, argv + 5, &radius, 1)) return JS_EXCEPTION;
    if (may_draw(mod_of(c)) && G.host.rect) G.host.rect(G.host.user, v[0], v[1], v[2], v[3], rgba, radius);
    return JS_UNDEFINED;
}

static JSValue h_text(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    float v[3];
    uint32_t rgba;
    char s[TEXT_BYTES];
    if (!numbers(c, argv, v, 3) || !colour(c, argv[3], &rgba) || !text_arg(c, argv[4], s)) return JS_EXCEPTION;
    if (may_draw(mod_of(c)) && *s && G.host.text) G.host.text(G.host.user, v[0], v[1], v[2], rgba, s);
    return JS_UNDEFINED;
}

static JSValue h_width(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    float size;
    char s[TEXT_BYTES];
    if (!numbers(c, argv, &size, 1) || !text_arg(c, argv[1], s)) return JS_EXCEPTION;
    return JS_NewFloat64(c, *s && G.host.text_width ? G.host.text_width(G.host.user, size, s) : 0);
}

static JSValue h_clip(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    float v[4];
    if (!numbers(c, argv, v, 4)) return JS_EXCEPTION;
    if (may_draw(mod_of(c)) && G.host.clip) G.host.clip(G.host.user, v[0], v[1], v[2], v[3]);
    return JS_UNDEFINED;
}

static JSValue h_size(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    JSValue o = JS_NewObject(c);
    JS_SetPropertyStr(c, o, "w", JS_NewFloat64(c, G.w));
    JS_SetPropertyStr(c, o, "h", JS_NewFloat64(c, G.h));
    JS_SetPropertyStr(c, o, "scale", JS_NewFloat64(c, G.scale));
    return o;
}

static JSValue h_key_name(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    const char* s = JS_ToCString(c, argv[0]);
    if (!s) return JS_EXCEPTION;
    char label[24];
    key_label(s, label);
    JS_FreeCString(c, s);
    return JS_NewString(c, label);
}

static void release(Mod* m) {
    if (G.capture != m) return;
    G.capture = NULL;
    if (G.host.capture) G.host.capture(G.host.user, 0);
}

static JSValue h_capture(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    if (!JS_ToBool(c, argv[0])) {
        release(m);
    } else if (!G.capture && !G.taking && !G.interrupted) {
        G.capture = m;
        if (G.host.capture) G.host.capture(G.host.user, 1);
    }
    return JS_NewBool(c, G.capture == m);
}

static int button_icons(Mod* m, const char* controller) {
    int known = G.host.button_icons && G.host.button_icons(G.host.user, controller) == 1;
    G.icons = known && controller ? m : NULL;
    return known;
}

/* the last mod to choose wins; only that one can take its choice back */
static JSValue h_button_icons(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    const char* controller = NULL;
    if (!JS_IsNull(argv[0]) && !(controller = JS_ToCString(c, argv[0]))) return JS_EXCEPTION;
    int known = !G.interrupted && (controller || G.icons == m) && button_icons(m, controller);
    JS_FreeCString(c, controller);
    return JS_NewBool(c, known);
}

static void ability_colour(Mod* m, int rgb) {
    G.abilities = m;
    if (G.host.ability_colour) G.host.ability_colour(G.host.user, rgb);
}

/* the last mod to ask wins; only that one can take its colour off again */
static JSValue h_ability_colour(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    int32_t rgb;
    if (JS_ToInt32(c, &rgb, argv[0])) return JS_EXCEPTION;
    if (G.interrupted) return JS_UNDEFINED;
    if (rgb >= 0) ability_colour(m, rgb & 0xffffff);
    else if (G.abilities == m) ability_colour(NULL, -1);
    return JS_UNDEFINED;
}

/* away while any running mod wants it away */
static int sprint_cooldown(void) {
    for (int i = 0; i < G.count; i++)
        if (G.mods[i].no_sprint_cooldown) return 0;
    return 1;
}

static void set_sprint_cooldown(Mod* m, int on) {
    int was = sprint_cooldown();
    m->no_sprint_cooldown = !on;
    if (sprint_cooldown() != was && G.host.sprint_cooldown) G.host.sprint_cooldown(G.host.user, !was);
}

static JSValue h_sprint_cooldown(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    if (!G.interrupted) set_sprint_cooldown(mod_of(c), JS_ToBool(c, argv[0]));
    return JS_UNDEFINED;
}

/* the same for the second the Sparrow's button is held */
static int sparrow_wait(void) {
    for (int i = 0; i < G.count; i++)
        if (G.mods[i].no_sparrow_wait) return 0;
    return 1;
}

static void set_sparrow_wait(Mod* m, int on) {
    int was = sparrow_wait();
    m->no_sparrow_wait = !on;
    if (sparrow_wait() != was && G.host.sparrow_wait) G.host.sparrow_wait(G.host.user, !was);
}

static JSValue h_sparrow_wait(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    if (!G.interrupted) set_sparrow_wait(mod_of(c), JS_ToBool(c, argv[0]));
    return JS_UNDEFINED;
}

/* what may be asked of the host's play(): its range, and for what lasts the game's own value */
static const struct { float min, max, own; int plays; /* changes how the game plays: not on Our servers */ } k_play[D1MOD_PLAY_KINDS] = {
    [D1MOD_PUSH] = {-60, 60, 0, 1},      [D1MOD_PLACE] = {-100000, 100000, 0, 1}, [D1MOD_AMMO] = {0, 0, 0, 1},
    [D1MOD_TONE] = {0, 10000, 0, 0},     [D1MOD_GRAVITY] = {0, 300, 100, 1},      [D1MOD_ZOOM] = {1, 12, 1, 1},
    [D1MOD_TILT] = {-180, 180, 0, 0},    [D1MOD_HUD] = {0, 1, 1, 0},              [D1MOD_HOLD] = {0, (1 << 21) - 1, 0, 1},
    [D1MOD_BLOCK] = {0, (1 << 21) - 1, 0, 1}, [D1MOD_VOLUME] = {0, 100, 100, 0},
};

/* one mod at a time has each thing that lasts: the last one to ask. Held and blocked buttons add up */
static int play_lasting(Mod* m, int ask, float value) {
    float v[8] = {value};
    if (ask == D1MOD_HOLD || ask == D1MOD_BLOCK) {
        unsigned all = 0;
        m->buttons[ask == D1MOD_BLOCK] = (unsigned)value;
        for (int i = 0; i < G.count; i++) all |= G.mods[i].buttons[ask == D1MOD_BLOCK];
        v[0] = (float)all;
    } else {
        G.play[ask] = value == k_play[ask].own ? NULL : m;
    }
    return G.host.play(G.host.user, ask, v);
}

static void play_over(Mod* m) {
    for (int ask = D1MOD_GRAVITY; ask < D1MOD_PLAY_KINDS; ask++)
        if (G.play[ask] == m || (ask == D1MOD_HOLD && m->buttons[0]) || (ask == D1MOD_BLOCK && m->buttons[1])) play_lasting(m, ask, k_play[ask].own);
}

/* what came back: eight numbers, or undefined when it can't be done now */
static JSValue h_play(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    int32_t ask;
    double a[3];
    float v[8] = {0};
    if (JS_ToInt32(c, &ask, argv[0])) return JS_EXCEPTION;
    if (ask < 0 || ask >= D1MOD_PLAY_KINDS) return JS_ThrowRangeError(c, "there is no such thing to ask");
    for (int i = 0; i < 3; i++) {
        if (JS_ToFloat64(c, &a[i], argv[i + 1])) return JS_EXCEPTION;
        if (!(a[i] >= k_play[ask].min && a[i] <= k_play[ask].max) && (i == 0 || ask < D1MOD_GRAVITY)) return JS_ThrowRangeError(c, "a number is outside what this takes");
        v[i] = (float)a[i];
    }
    if (k_play[ask].plays && strcmp(G.server, "test") && strcmp(G.server, "this-pc")) return JS_ThrowTypeError(c, "this changes how the game plays: not on Our servers");
    if (G.interrupted || !G.host.play) return JS_UNDEFINED;
    if (!(ask >= D1MOD_GRAVITY ? play_lasting(mod_of(c), ask, v[0]) : G.host.play(G.host.user, ask, v))) return JS_UNDEFINED;
    JSValue r = JS_NewArray(c);
    for (uint32_t i = 0; i < 8; i++) JS_SetPropertyUint32(c, r, i, JS_NewFloat64(c, v[i]));
    return r;
}

/* one mod at a time has a camera of its own */
static JSValue h_camera(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    int32_t ask;
    double a[3];
    if (JS_ToInt32(c, &ask, argv[0])) return JS_EXCEPTION;
    for (int i = 0; i < 3; i++) {
        if (JS_ToFloat64(c, &a[i], argv[i + 1])) return JS_EXCEPTION;
        if (!(a[i] >= -100 && a[i] <= 100)) return JS_ThrowRangeError(c, "camera.fly needs metres, up to 100");
    }
    Mod** has = ask == D1MOD_CAMERA_BEHIND ? &G.behind : &G.camera; /* the free camera goes over third person, which comes back */
    if (G.interrupted || !G.host.camera || (*has && *has != m)) return JS_NewInt32(c, 0);
    if (ask == D1MOD_CAMERA_FREE || ask == D1MOD_CAMERA_BEHIND) *has = a[0] != 0 ? m : NULL;
    return JS_NewInt32(c, G.host.camera(G.host.user, ask, (float)a[0], (float)a[1], (float)a[2]));
}

/* one mod at a time chooses the scene's size: the last one to ask */
static JSValue h_picture(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    int32_t ask, value;
    if (JS_ToInt32(c, &ask, argv[0]) || JS_ToInt32(c, &value, argv[1])) return JS_EXCEPTION;
    if (G.interrupted || !G.host.picture) return JS_NewInt32(c, 0);
    if (ask == D1MOD_PICTURE_DRAW) G.picture = value ? m : NULL;
    return JS_NewInt32(c, G.host.picture(G.host.user, ask, value));
}

/* a setting of its own, as if the player had changed it in F10. Not from in here: that would call the mod while it runs */
static JSValue h_save(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    const char* key = JS_ToCString(c, argv[0]);
    const char* json = JS_ToCString(c, argv[1]);
    int at = 0;
    while (key && at < m->saves && strcmp(m->save[at].key, key)) at++;
    int ok = key && json && strlen(key) < sizeof m->save[0].key && at < MAX_SAVES && !G.interrupted;
    if (ok) {
        char* copied = malloc(strlen(json) + 1);
        if (at == m->saves) m->saves++;
        else free(m->save[at].json);
        copy(m->save[at].key, sizeof m->save[at].key, key);
        m->save[at].json = copied ? strcpy(copied, json) : NULL;
    }
    JS_FreeCString(c, key);
    JS_FreeCString(c, json);
    return JS_NewBool(c, ok);
}

/* one mod at a time says how hard hits are: the last one to ask */
static void damage(Mod* m, int dealt, int taken) {
    G.damage = m;
    if (G.host.damage) G.host.damage(G.host.user, dealt, taken);
}

static JSValue h_damage(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    int32_t dealt, taken;
    if (JS_ToInt32(c, &dealt, argv[0]) || JS_ToInt32(c, &taken, argv[1])) return JS_EXCEPTION;
    if (!G.interrupted) damage(mod_of(c), dealt, taken);
    return JS_UNDEFINED;
}

/* the way out of a social space or a patrol; without one (no such host, a mod that was stopped) there is nowhere to go */
static JSValue h_travel(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    int32_t ask, activity;
    if (JS_ToInt32(c, &ask, argv[0]) || JS_ToInt32(c, &activity, argv[1])) return JS_EXCEPTION;
    int answer = G.host.travel && !G.interrupted ? G.host.travel(G.host.user, ask, activity) : ask == D1MOD_TRAVEL_MAY ? -1 : 0;
    if (ask == D1MOD_TRAVEL_GO && answer == 1) say(m->info.id, "asks for activity %d", (int)activity);
    if (ask == D1MOD_TRAVEL_DIRECTOR && answer == 1) say(m->info.id, "asks for the Director");
    if (ask == D1MOD_TRAVEL_STATE) return JS_NewInt32(c, answer);
    return answer < 0 ? JS_UNDEFINED : JS_NewBool(c, answer);
}

/* a bucket: up to burst at once, then rate per second */
static int allowed(double* left, double* at, double rate, double burst) {
    double t = d1os_clock();
    *left += (t - *at) * rate;
    if (*left > burst) *left = burst;
    *at = t;
    if (*left < 1) return 0;
    *left -= 1;
    return 1;
}

static JSValue h_send(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    int sent = 0;
    if (G.interrupted || !allowed(&m->send_left, &m->send_at, 10, 20)) return JS_FALSE;
    JSValue json = JS_JSONStringify(c, argv[0], JS_UNDEFINED, JS_UNDEFINED);
    if (JS_IsException(json)) return json;
    size_t n = 0;
    const char* s = JS_IsString(json) ? JS_ToCStringLen(c, &n, json) : NULL;
    if (s && n <= NET_OUT) {
        /* addressed outside the mod's engine, so the mod can't rewrite who it is from */
        char* out = tool("address", s, m->info.id, NULL, NULL, 0);
        if (out && strlen(out) <= NET_OUT && G.host.send) sent = G.host.send(G.host.user, out, strlen(out)) == 1;
        free(out);
    }
    JS_FreeCString(c, s);
    JS_FreeValue(c, json);
    return JS_NewBool(c, sent);
}

/* only what the server sent this mod, once: a mod can't name a fireteam of its own */
static JSValue h_join(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    size_t a = 0, b = 0;
    const char* session = JS_ToCStringLen(c, &a, argv[0]);
    const char* invitation = JS_ToCStringLen(c, &b, argv[1]);
    int ok = 0;
    double t = d1os_clock();
    if (session && invitation && G.host.join && !G.interrupted && m->session[0] && a == strlen(m->session) &&
        !strcmp(session, m->session) && b == strlen(m->invitation) && !strcmp(invitation, m->invitation)) {
        m->session[0] = 0;
        if (!m->joined_at || t - m->joined_at >= JOIN_GAP) {
            m->joined_at = t;
            say(m->info.id, "joining a fireteam");
            ok = G.host.join(G.host.user, session, invitation);
        } else {
            say(m->info.id, "not joining: it joined one a moment ago");
            snprintf(G.notice, sizeof G.notice, "You joined a fireteam a moment ago. Wait a few seconds and ask again.");
            G.notice_until = 0;
        }
    }
    JS_FreeCString(c, session);
    JS_FreeCString(c, invitation);
    return JS_NewBool(c, ok);
}

static JSValue h_log(JSContext* c, JSValueConst self, int argc, JSValueConst* argv) {
    Mod* m = mod_of(c);
    char s[TEXT_BYTES];
    if (!text_arg(c, argv[0], s)) return JS_EXCEPTION;
    char line[401];
    copy(line, sizeof line, s);
    if (allowed(&m->log_left, &m->log_at, 2, 20)) say(m->info.id, "%s", line);
    return JS_UNDEFINED;
}

/* ---- running a mod ---- */

static int over(double limit) {
    return d1os_clock() - G.begun > limit && d1os_cpu() - G.cpu > limit;
}

static int interrupt(JSContext* c, void* opaque) {
    if (!G.interrupted && (!G.in_call || !over(G.stop_after))) return 0;
    G.interrupted = 1;
    return 1;
}

static void rejection(JSContext* c, JSValueConst promise, JSValueConst reason, bool handled, void* opaque) {
    Mod* m = (Mod*)opaque;
    m->unhandled += handled ? -1 : 1;
}

static void unload(Mod* m) {
    if (!m->rt) return;
    release(m);
    if (G.picture == m) {
        G.picture = NULL;
        G.host.picture(G.host.user, D1MOD_PICTURE_DRAW, 0);
    }
    if (G.icons == m) button_icons(NULL, NULL);
    if (G.abilities == m) ability_colour(NULL, -1);
    set_sprint_cooldown(m, 1);
    set_sparrow_wait(m, 1);
    play_over(m);
    if (G.damage == m) damage(NULL, 100, 100);
    if (G.camera == m) {
        G.camera = NULL;
        G.host.camera(G.host.user, D1MOD_CAMERA_FREE, 0, 0, 0);
    }
    if (G.behind == m) {
        G.behind = NULL;
        G.host.camera(G.host.user, D1MOD_CAMERA_BEHIND, 0, 0, 0);
    }
    if (m->ctx) {
        JS_FreeValue(m->ctx, m->emit);
        JS_FreeContext(m->ctx);
    }
    JS_FreeRuntime(m->rt);
    m->rt = NULL;
    m->ctx = NULL;
    m->info.running = 0;
}

static void switch_off(Mod* m, const char* why) {
    say(m->info.id, "switched off until the game is restarted: %s", why);
    unload(m);
    m->dead = 1;
    copy(m->info.problem, sizeof m->info.problem, "It stopped working and was switched off until you restart the game.");
    char name[61];
    copy(name, sizeof name, m->info.name);
    snprintf(G.notice, sizeof G.notice, "The mod \"%s\" stopped working and was switched off.", name);
    G.notice_until = 0;
}

static void overrun(Mod* m) {
    double t = d1os_clock();
    say(m->info.id, "took longer than %d ms", (int)(SLOW * 1000));
    memmove(m->overrun, m->overrun + 1, 2 * sizeof *m->overrun);
    m->overrun[2] = t;
    if (++m->overruns >= 3 && t - m->overrun[0] <= 60) switch_off(m, "too slow three times in a minute");
}

static void begin(Mod* m, double stop) {
    JS_UpdateStackTop(m->rt);
    m->unhandled = 0;
    G.interrupted = 0;
    G.begun = d1os_clock();
    G.cpu = d1os_cpu();
    G.stop_after = stop;
    G.in_call = 1;
}

/* runs what promises queued, then judges the call: failed is an exception left in the engine */
static void finish(Mod* m, int failed) {
    char why[256] = "a promise was rejected";
    if (failed && !G.interrupted) exception_text(m->ctx, why, sizeof why);
    while (!failed && !G.interrupted && JS_IsJobPending(m->rt)) {
        JSContext* c;
        if (over(G.stop_after)) G.interrupted = 1;
        else if (JS_ExecutePendingJob(m->rt, &c) < 0) failed = 1, exception_text(c, why, sizeof why);
    }
    /* the time counts however the call got there: one slow built-in asks nothing in between.
     * Nothing of a stopped mod runs again; freeing its engine drops what it had queued. */
    int stopped = G.interrupted || over(G.stop_after);
    int slow = over(SLOW);
    G.in_call = 0;
    G.interrupted = 0;
    if (stopped) switch_off(m, "it did not stop in time");
    else if (failed || m->unhandled > 0) switch_off(m, why);
    else if (slow && G.stop_after == STOP) overrun(m);
}

/* calls the mod's event functions; consumes arg; 1 when one returned true */
static int emit(Mod* m, const char* event, JSValue arg) {
    int used = 0;
    begin(m, STOP);
    JSValue argv[2] = {JS_NewString(m->ctx, event), arg};
    JSValue r = JS_Call(m->ctx, m->emit, JS_UNDEFINED, 2, argv);
    int failed = JS_IsException(r);
    if (!failed) used = JS_ToBool(m->ctx, r) == 1;
    JS_FreeValue(m->ctx, argv[0]);
    JS_FreeValue(m->ctx, argv[1]);
    JS_FreeValue(m->ctx, r);
    finish(m, failed);
    return used;
}

static JSValue json_value(Mod* m, const char* json) {
    JS_UpdateStackTop(m->rt);
    return JS_ParseJSON(m->ctx, json, strlen(json), "json");
}

static void emit_json(Mod* m, const char* event, const char* json) {
    JSValue v = json_value(m, json);
    if (JS_IsException(v)) {
        switch_off(m, "out of memory");
        return;
    }
    emit(m, event, v);
}

static void emit_game(Mod* m) {
    JSValue o = JS_NewObject(m->ctx);
    JS_SetPropertyStr(m->ctx, o, "where", JS_NewString(m->ctx, G.where));
    JS_SetPropertyStr(m->ctx, o, "activity", JS_NewString(m->ctx, G.activity));
    JS_SetPropertyStr(m->ctx, o, "player", JS_NewString(m->ctx, G.player));
    JS_SetPropertyStr(m->ctx, o, "inMenu", JS_NewBool(m->ctx, G.in_menu));
    JS_SetPropertyStr(m->ctx, o, "element", JS_NewString(m->ctx, G.element));
    emit(m, "game", o);
}

/* reads a file of the mod's own: no links, nothing above MAX_FILE */
static char* mod_file(Mod* m, const char* name, size_t* n) {
    char path[D1OS_PATH];
    if (snprintf(path, sizeof path, "%s/%s", m->dir, name) >= (int)sizeof path) {
        copy(m->info.problem, sizeof m->info.problem, "Its path is too long.");
        return NULL;
    }
    char* slash = path + strlen(m->dir);
    int kind;
    do {
        char* next = strchr(slash + 1, '/');
        if (next) *next = 0;
        kind = d1os_kind(path);
        if (next) *next = '/';
        slash = next;
        if (kind == D1OS_LINK) {
            copy(m->info.problem, sizeof m->info.problem, "It has a link that leads outside its folder.");
            return NULL;
        }
    } while (slash && kind == D1OS_DIR);
    *n = 0;
    char* data = kind == D1OS_FILE && !slash ? d1os_read(path, MAX_FILE, n) : NULL;
    if (!data)
        snprintf(m->info.problem, sizeof m->info.problem,
                 *n > MAX_FILE ? "Its %.60s is bigger than 1 MB." : "Its %.60s is missing or can't be read.", name);
    return data;
}

static void load(Mod* m) {
    size_t n;
    char* script = mod_file(m, m->main, &n);
    if (!script) {
        say(m->info.id, "%s", m->info.problem);
        m->bad = 1;
        return;
    }
    m->rt = JS_NewRuntime();
    if (m->rt) {
        JS_SetMemoryLimit(m->rt, MEMORY_LIMIT);
        JS_SetMaxStackSize(m->rt, STACK_LIMIT);
        JS_SetInterruptHandler(m->rt, interrupt, NULL);
        JS_SetHostPromiseRejectionTracker(m->rt, rejection, m);
        JS_UpdateStackTop(m->rt);
        m->ctx = new_context(m->rt);
    }
    if (!m->ctx) {
        unload(m);
        free(script);
        return;
    }
    JSContext* c = m->ctx;
    JS_SetContextOpaque(c, m);
    m->emit = JS_UNDEFINED;
    m->info.running = 1;
    m->overruns = 0;
    m->session[0] = 0;
    m->send_left = m->log_left = 20;
    m->send_at = m->log_at = d1os_clock();

    JSValue host = JS_NewObject(c);
    function(c, host, "now", h_now, 0);
    function(c, host, "rect", h_rect, 6);
    function(c, host, "text", h_text, 5);
    function(c, host, "width", h_width, 2);
    function(c, host, "clip", h_clip, 4);
    function(c, host, "size", h_size, 0);
    function(c, host, "keyName", h_key_name, 1);
    function(c, host, "capture", h_capture, 1);
    function(c, host, "buttonIcons", h_button_icons, 1);
    function(c, host, "send", h_send, 1);
    function(c, host, "join", h_join, 2);
    function(c, host, "log", h_log, 1);
    function(c, host, "abilityColour", h_ability_colour, 1);
    function(c, host, "sprintCooldown", h_sprint_cooldown, 1);
    function(c, host, "sparrowWait", h_sparrow_wait, 1);
    function(c, host, "damage", h_damage, 2);
    function(c, host, "camera", h_camera, 4);
    function(c, host, "travel", h_travel, 2);
    function(c, host, "play", h_play, 4);
    function(c, host, "picture", h_picture, 2);
    function(c, host, "save", h_save, 2);
    JSValue make = JS_Eval(c, k_prelude_js, sizeof k_prelude_js - 1, "prelude.js", JS_EVAL_TYPE_GLOBAL);
    JSValue argv[2] = {host, JS_NewString(c, m->info.id)};
    m->emit = JS_Call(c, make, JS_UNDEFINED, 2, argv);
    JS_FreeValue(c, argv[0]);
    JS_FreeValue(c, argv[1]);
    JS_FreeValue(c, make);
    if (JS_IsException(m->emit)) {
        switch_off(m, "it could not be started");
        free(script);
        return;
    }
    emit_json(m, "settings", m->settings);
    if (m->rt) emit_game(m);
    if (m->rt) {
        begin(m, LOAD_STOP);
        JSValue r = JS_Eval(c, script, n, m->main, JS_EVAL_TYPE_GLOBAL);
        int failed = JS_IsException(r);
        JS_FreeValue(c, r);
        finish(m, failed);
    }
    free(script);
    if (m->rt && G.net_up) emit(m, "connected", JS_UNDEFINED);
}

/* stops a mod the player switched off, giving it the chance to say goodbye */
static void stop_mod(Mod* m) {
    if (m->rt) emit(m, "disconnected", JS_UNDEFINED);
    unload(m);
}

/* ---- finding mods and reading mods.json ---- */

typedef struct {
    char (*name)[64];
    int count, cap;
} Names;

static void collect(void* user, const char* name) {
    Names* n = (Names*)user;
    if (strlen(name) >= 64) say(name, "Its folder name is too long.");
    else if (n->count < n->cap) copy(n->name[n->count++], 64, name);
    else say(name, "Too many mods in one folder.");
}

static int by_name(const void* a, const void* b) {
    return strcmp((const char*)a, (const char*)b);
}

static void property(JSValueConst o, const char* name, char* out, size_t cap) {
    JSValue v = JS_GetPropertyStr(G.tool, o, name);
    const char* s = JS_ToCString(G.tool, v);
    if (s) clean_text(s, strlen(s), out, cap);
    else out[0] = 0;
    JS_FreeCString(G.tool, s);
    JS_FreeValue(G.tool, v);
}

static void add_mod(const char* dir, const char* folder, int own) {
    if (G.count == MAX_MODS) {
        say(folder, "Only %d mods are read, so this one is ignored.", MAX_MODS);
        return;
    }
    Mod* m = &G.mods[G.count];
    char json[D1OS_PATH];
    /* the release's folder also holds the runtime and the documents */
    if (!own && snprintf(json, sizeof json, "%s/%s/mod.json", dir, folder) < (int)sizeof json &&
        d1os_kind(json) == D1OS_MISSING)
        return;
    memset(m, 0, sizeof *m);
    m->bad = 1;
    m->info.own = own;
    copy(m->info.id, sizeof m->info.id, folder);
    copy(m->info.name, sizeof m->info.name, folder);
    char* text = NULL;
    size_t n;
    for (int i = 0; i < G.count; i++) {
        if (!strcmp(G.mods[i].info.id, m->info.id)) {
            copy(m->info.problem, sizeof m->info.problem, "A mod with the same id is already there.");
            goto done;
        }
    }
    if (snprintf(m->dir, sizeof m->dir, "%s/%s", dir, folder) >= (int)sizeof m->dir) {
        copy(m->info.problem, sizeof m->info.problem, "Its path is too long.");
        goto done;
    }
    if (d1os_kind(m->dir) != D1OS_DIR) {
        copy(m->info.problem, sizeof m->info.problem, "Its folder is a link to somewhere else.");
        goto done;
    }
    text = mod_file(m, "mod.json", &n);
    if (!text) goto done;
    char* r = tool("manifest", text, folder, G.server, m->info.problem, sizeof m->info.problem);
    if (!r) goto done;
    JS_UpdateStackTop(G.tool_rt);
    JSValue o = JS_ParseJSON(G.tool, r, strlen(r), "manifest");
    property(o, "name", m->info.name, sizeof m->info.name);
    property(o, "version", m->info.version, sizeof m->info.version);
    property(o, "author", m->info.author, sizeof m->info.author);
    property(o, "description", m->info.description, sizeof m->info.description);
    property(o, "group", m->info.group, sizeof m->info.group);
    property(o, "main", m->main, sizeof m->main);
    JSValue here = JS_GetPropertyStr(G.tool, o, "here");
    JSValue defs = JS_GetPropertyStr(G.tool, o, "settings");
    const char* d = JS_ToCString(G.tool, defs);
    m->defs = dup_string(d ? d : "[]");
    JS_FreeCString(G.tool, d);
    JS_FreeValue(G.tool, defs);
    if (own && !strcmp(G.server, "our"))
        copy(m->info.problem, sizeof m->info.problem, "Your own mods don't run on Our servers.");
    else if (!JS_ToBool(G.tool, here))
        copy(m->info.problem, sizeof m->info.problem, "It doesn't run on these servers.");
    else
        m->bad = 0;
    JS_FreeValue(G.tool, here);
    JS_FreeValue(G.tool, o);
    free(r);
    char* script = mod_file(m, m->main, &n);
    if (!script) m->bad = 1;
    free(script);
done:
    if (m->info.problem[0]) say(m->info.id, "%s", m->info.problem);
    free(text);
    G.count++;
}

static void scan(const char* dir, int own) {
    if (!dir || !*dir) return;
    static char names[256][64];
    Names n = {names, 0, 256};
    d1os_folders(dir, collect, &n);
    qsort(names, (size_t)n.count, sizeof *names, by_name);
    for (int i = 0; i < n.count; i++) add_mod(dir, names[i], own);
}

/* switches and settings from G.state onto the mods */
static void apply(void) {
    const char* state = G.state ? G.state : "";
    if (!tool_true("readable", state, NULL)) say("mods", "mods.json is not valid, so every mod is off.");
    for (int i = 0; i < G.count; i++) {
        Mod* m = &G.mods[i];
        m->info.on = tool_true("on", state, m->info.id);
        if (!m->defs) continue;
        char* settings = tool("settings", state, m->info.id, m->defs, NULL, 0);
        if (settings && (!m->settings || strcmp(settings, m->settings))) {
            free(m->settings);
            m->settings = settings;
            free(m->opens);
            m->opens = tool("opens", settings, m->defs, NULL, NULL, 0);
            if (m->rt) emit_json(m, "settings", m->settings);
        } else {
            free(settings);
        }
        if (m->info.on && !m->rt && !m->bad && !m->dead && m->settings) load(m);
        else if (!m->info.on && m->rt) stop_mod(m);
    }
}

/* NULL: there is a file but it can't be read just now; it is tried again */
static char* read_state(void) {
    size_t n;
    if (!d1os_stat(G.state_path, &G.state_size, &G.state_stamp)) {
        G.state_size = G.state_stamp = 0;
        return dup_string("");
    }
    char* s = d1os_read(G.state_path, MAX_FILE, &n);
    if (s) return s;
    if (n > MAX_FILE) return dup_string("?");
    G.state_size = -1;
    return NULL;
}

static void poll_state(void) {
    long long size = 0, stamp = 0;
    d1os_stat(G.state_path, &size, &stamp);
    if (size == G.state_size && stamp == G.state_stamp) return;
    char* s = read_state();
    if (!s || (G.state && !strcmp(s, G.state))) {
        free(s);
        return;
    }
    free(G.state);
    G.state = s;
    apply();
}

/* ---- the queue from the connection ---- */

static void push(const char* json, size_t n, int up) {
    d1os_lock(D1OS_QUEUE);
    if (Q.open) {
        if (n > NET_IN) {
            Q.dropped++;
        } else {
            char* s = json ? (char*)malloc(n + 1) : NULL;
            if (s) {
                memcpy(s, json, n);
                s[n] = 0;
            }
            if (!json || s) {
                if (Q.count == QUEUE) {
                    int old = 0;
                    while (old < QUEUE - 1 && !Q.item[old].json) old++;
                    free(Q.item[old].json);
                    memmove(Q.item + old, Q.item + old + 1, (size_t)(QUEUE - 1 - old) * sizeof *Q.item);
                    Q.count--;
                    Q.dropped++;
                }
                Q.item[Q.count].json = s;
                Q.item[Q.count].n = n;
                Q.item[Q.count].up = up;
                Q.count++;
            }
        }
    }
    d1os_unlock(D1OS_QUEUE);
}

static void remember_invite(Mod* m, const char* json) {
    char* r = tool("invite", json, NULL, NULL, NULL, 0);
    char* cut = r ? strchr(r, '\x1f') : NULL;
    if (cut) {
        *cut = 0;
        char clean[64];
        clean_text(r, strlen(r), clean, sizeof clean);
        int ok = !strcmp(clean, r) && strlen(r) < sizeof m->session;
        clean_text(cut + 1, strlen(cut + 1), clean, sizeof clean);
        if (ok && !strcmp(clean, cut + 1)) {
            copy(m->session, sizeof m->session, r);
            copy(m->invitation, sizeof m->invitation, cut + 1);
        }
    }
    free(r);
}

static void drain(void) {
    static Item item[QUEUE];
    d1os_lock(D1OS_QUEUE);
    int n = Q.count, dropped = Q.dropped;
    memcpy(item, Q.item, (size_t)n * sizeof *item);
    Q.count = Q.dropped = 0;
    d1os_unlock(D1OS_QUEUE);
    if (dropped) say("mods", "%d messages from the server were too many or too big and were dropped", dropped);
    for (int k = 0; k < n; k++) {
        if (!item[k].json) {
            if (G.net_up == item[k].up) continue;
            G.net_up = item[k].up;
            for (int i = 0; i < G.count; i++) G.mods[i].session[0] = 0;
            for (int i = 0; i < G.count; i++)
                if (G.mods[i].rt) emit(&G.mods[i], G.net_up ? "connected" : "disconnected", JS_UNDEFINED);
            continue;
        }
        char* to = strlen(item[k].json) == item[k].n ? tool("route", item[k].json, NULL, NULL, NULL, 0) : NULL;
        if (!to) say("mods", "a message from the server was not understood");
        for (int i = 0; to && i < G.count; i++) {
            Mod* m = &G.mods[i];
            if (m->rt && (*to ? !strcmp(to, m->info.id) : !m->info.own)) {
                remember_invite(m, item[k].json);
                emit_json(m, "net", item[k].json);
            }
        }
        free(to);
        free(item[k].json);
    }
}

static int change(const char* fn, const char* id, const char* a, const char* b, const char* d);

/* what the mods changed of their own settings since the last frame */
static void take_saves(void) {
    for (int i = 0; i < G.count; i++) {
        Mod* m = &G.mods[i];
        while (m->saves) {
            char* json = m->save[--m->saves].json;
            if (json && m->rt && m->defs) change("choose", m->info.id, m->save[m->saves].key, json, m->defs);
            free(json);
        }
    }
}

/* ---- the public functions ---- */

static void stop_locked(void) {
    d1os_lock(D1OS_QUEUE);
    Q.open = 0;
    for (int i = 0; i < Q.count; i++) free(Q.item[i].json);
    Q.count = Q.dropped = 0;
    d1os_unlock(D1OS_QUEUE);
    for (int i = 0; i < G.count; i++) {
        stop_mod(&G.mods[i]);
        free(G.mods[i].defs);
        free(G.mods[i].settings);
        free(G.mods[i].opens);
        while (G.mods[i].saves) free(G.mods[i].save[--G.mods[i].saves].json);
    }
    if (G.tool) {
        JS_UpdateStackTop(G.tool_rt);
        JS_FreeValue(G.tool, G.loader);
        JS_FreeContext(G.tool);
    }
    if (G.tool_rt) JS_FreeRuntime(G.tool_rt);
    free(G.state);
    memset(&G, 0, sizeof G);
}

void d1mod_stop(void) {
    d1os_lock(D1OS_API);
    stop_locked();
    d1os_unlock(D1OS_API);
}

int d1mod_start(const D1ModHost* host, const char* mods, const char* user_mods, const char* state_file,
                const char* server) {
    int running = 0;
    d1os_lock(D1OS_API);
    stop_locked();
    if (!host) {
        running = -1;
    } else if (state_file && *state_file) {
        G.host = *host;
        copy(G.state_path, sizeof G.state_path, state_file);
        copy(G.server, sizeof G.server, server && !strcmp(server, "this-pc") ? server : "our");
        copy(G.where, sizeof G.where, "title");
        if (tool_start()) {
            G.started = 1;
            d1os_lock(D1OS_QUEUE);
            Q.open = 1;
            d1os_unlock(D1OS_QUEUE);
            scan(mods, 0);
#ifdef D1MOD_PLAYER_MODS
            /* for developing the runtime only, no release sets it: a hostile script can't be
             * held inside the game's process, so player-made mods wait for one of their own */
            scan(user_mods, 1);
#else
            (void)user_mods;
#endif
            G.state = read_state();
            apply();
            for (int i = 0; i < G.count; i++) running += G.mods[i].rt != NULL;
        } else {
            stop_locked();
            running = -1;
        }
    }
    d1os_unlock(D1OS_API);
    return running;
}

void d1mod_frame(float w, float h, float ui_scale, double now, const D1ModGame* game) {
    d1os_lock(D1OS_API);
    if (!G.started) goto out;
    G.w = w;
    G.h = h;
    G.scale = ui_scale > 0 ? ui_scale : 1;
    G.now = now;
    if (game) {
        const char* where = game->where ? game->where : "";
        const char* activity = game->activity ? game->activity : "";
        const char* player = game->player ? game->player : "";
        const char* element = game->element ? game->element : "";
        if (strncmp(G.where, where, sizeof G.where - 1) || strncmp(G.activity, activity, sizeof G.activity - 1) ||
            strncmp(G.player, player, sizeof G.player - 1) || strncmp(G.element, element, sizeof G.element - 1) ||
            G.in_menu != !!game->in_menu) {
            copy(G.where, sizeof G.where, where);
            copy(G.activity, sizeof G.activity, activity);
            copy(G.player, sizeof G.player, player);
            copy(G.element, sizeof G.element, element);
            G.in_menu = !!game->in_menu;
            for (int i = 0; i < G.count; i++)
                if (G.mods[i].rt) emit_game(&G.mods[i]);
        }
    }
    if (now >= G.next_poll || now < G.next_poll - 1) {
        G.next_poll = now + 1;
        poll_state();
    }
    drain();
    take_saves();
    for (int i = 0; i < G.count; i++)
        if (G.mods[i].rt) emit(&G.mods[i], "timers", JS_NewFloat64(G.mods[i].ctx, now));
    if (w <= 0 || h <= 0) goto out;
    for (int i = 0; i < G.count; i++) {
        Mod* m = &G.mods[i];
        if (!m->rt) continue;
        m->draws = 0;
        G.drawing = 1;
        emit(m, "draw", JS_UNDEFINED);
        G.drawing = 0;
        if (G.host.clip) G.host.clip(G.host.user, 0, 0, 0, 0);
    }
    if (G.notice[0]) {
        if (!G.notice_until) G.notice_until = now + NOTICE_SECONDS;
        float size = 18 * G.scale;
        float wide = G.host.text_width ? G.host.text_width(G.host.user, size, G.notice) : 0;
        if (G.host.rect)
            G.host.rect(G.host.user, (w - wide) / 2 - size, size, wide + 2 * size, 2 * size, 0x000000c0u, size / 3);
        if (G.host.text) G.host.text(G.host.user, (w - wide) / 2, size * 1.5f, size, 0xffffffffu, G.notice);
        if (now >= G.notice_until) G.notice[0] = 0;
    }
out:
    d1os_unlock(D1OS_API);
}

/* the mod holding the keyboard; without one, only a key that a mod's settings name reaches it
 * (key: its token), and nothing else does. arg is made per mod */
static int offer(const char* event, const char* key, JSValue (*make)(JSContext*, const void*), const void* data) {
    Mod* owner = G.capture;
    char name[32];
    snprintf(name, sizeof name, "|%s|", key ? key : "");
    for (int i = 0; i < G.count; i++) {
        Mod* m = &G.mods[i];
        if (!m->rt || (owner ? m != owner : !key || !m->opens || !strstr(m->opens, name))) continue;
        JS_UpdateStackTop(m->rt);
        if (emit(m, event, make(m->ctx, data))) return 1;
    }
    return 0;
}

typedef struct {
    int code, down, held, repeat;
} Key;

static JSValue make_key(JSContext* c, const void* data) {
    const Key* k = (const Key*)data;
    char token[24];
    key_token(k->code, token);
    JSValue o = JS_NewObject(c);
    JS_SetPropertyStr(c, o, "key", JS_NewString(c, token));
    JS_SetPropertyStr(c, o, "code", JS_NewInt32(c, k->code));
    JS_SetPropertyStr(c, o, "down", JS_NewBool(c, k->down));
    JS_SetPropertyStr(c, o, "repeat", JS_NewBool(c, k->repeat));
    JS_SetPropertyStr(c, o, "shift", JS_NewBool(c, k->held & D1MOD_SHIFT));
    JS_SetPropertyStr(c, o, "ctrl", JS_NewBool(c, k->held & D1MOD_CTRL));
    JS_SetPropertyStr(c, o, "alt", JS_NewBool(c, k->held & D1MOD_ALT));
    return o;
}

static JSValue make_string(JSContext* c, const void* data) {
    return JS_NewString(c, (const char*)data);
}

static JSValue make_number(JSContext* c, const void* data) {
    return JS_NewFloat64(c, *(const float*)data);
}

/* Escape and lost focus: the keyboard goes back first, then the mod is told with an Escape so it
 * closes its box; it can't take the keyboard again while it is told */
static void take_back(void) {
    Mod* m = G.capture;
    if (!m) return;
    release(m);
    Key k = {41, 1, 0, 0};
    G.taking = 1;
    JS_UpdateStackTop(m->rt);
    emit(m, "key", make_key(m->ctx, &k));
    G.taking = 0;
}

void d1mod_focus(int focused) {
    d1os_lock(D1OS_API);
    if (G.started && !focused) {
        take_back();
        memset(G.keys, 0, sizeof G.keys); /* their releases go elsewhere */
        G.swallow = 0;
    }
    d1os_unlock(D1OS_API);
}

int d1mod_key(int scancode, int down, int mods_held) {
    int consumed = 0;
    d1os_lock(D1OS_API);
    /* F10 is the host's and no mod sees it; so is Escape */
    if (G.started && scancode > 0 && scancode < 512 && scancode != 67) {
        unsigned char* state = &G.keys[scancode];
        Key k = {scancode, !!down, mods_held, down && *state};
        char token[24];
        key_token(scancode, token);
        if (scancode == 41) {
            if (down && G.capture) {
                take_back();
                *state = 2;
            } else if (down && !*state) {
                *state = 1;
            }
            consumed = *state == 2;
            if (!down) *state = 0;
        } else if (down) {
            if (!k.repeat) G.swallow = 0;
            Mod* before = G.capture;
            int used = offer("key", token, make_key, &k);
            consumed = used || before || G.capture || *state == 2;
            if (!k.repeat) *state = consumed ? 2 : 1;
            if (!before && G.capture) {
                char label[24];
                key_label(token, label);
                if (scancode == 44) G.swallow = ' ';
                else if (label[0] && !label[1]) G.swallow = token[1] ? label[0] : token[0];
                G.swallow_until = d1os_clock() + 0.5;
            }
        } else {
            consumed = *state == 2;
            *state = 0;
            offer("key", token, make_key, &k);
        }
    }
    d1os_unlock(D1OS_API);
    return consumed;
}

int d1mod_text(const char* utf8) {
    int consumed = 0;
    d1os_lock(D1OS_API);
    if (G.started && utf8) {
        char s[TEXT_BYTES];
        clean_text(utf8, strlen(utf8), s, sizeof s);
        char first = s[0] >= 'A' && s[0] <= 'Z' ? (char)(s[0] - 'A' + 'a') : s[0];
        if (G.swallow && first == G.swallow && !s[1] && d1os_clock() < G.swallow_until) {
            consumed = 1;
        } else {
            Mod* before = G.capture;
            consumed = (*s && offer("text", NULL, make_string, s)) || before;
        }
        G.swallow = 0;
    }
    d1os_unlock(D1OS_API);
    return consumed;
}

int d1mod_wheel(float dy) {
    int consumed = 0;
    d1os_lock(D1OS_API);
    if (G.started) {
        Mod* before = G.capture;
        consumed = offer("wheel", NULL, make_number, &dy) || before;
    }
    d1os_unlock(D1OS_API);
    return consumed;
}

void d1mod_net(const char* json, size_t n) {
    if (json) push(json, n, 0);
}

void d1mod_net_state(int up) {
    push(NULL, 0, !!up);
}

int d1mod_list(D1ModInfo* out, int max) {
    d1os_lock(D1OS_API);
    int count = G.count;
    for (int i = 0; out && i < count && i < max; i++) out[i] = G.mods[i].info;
    d1os_unlock(D1OS_API);
    return count;
}

static Mod* find(const char* id) {
    for (int i = 0; G.started && id && i < G.count; i++)
        if (!strcmp(G.mods[i].info.id, id)) return &G.mods[i];
    return NULL;
}

/* the next field of *p, cut off at sep */
static char* field(char** p, char sep) {
    char* f = *p;
    char* end = strchr(f, sep);
    if (end) *end = 0, *p = end + 1;
    else *p = f + strlen(f);
    return f;
}

int d1mod_settings(const char* id, D1ModSetting* out, int max) {
    static const char* const types[] = {"bool", "choice", "number", "key", "text"};
    int count = 0;
    d1os_lock(D1OS_API);
    Mod* m = find(id);
    char* all = m && m->defs && m->settings ? tool("describe", m->settings, m->defs, NULL, NULL, 0) : NULL;
    for (char* rest = all; rest && *rest; count++) {
        char* line = field(&rest, '\x1e');
        if (!out || count >= max) continue;
        D1ModSetting* s = &out[count];
        memset(s, 0, sizeof *s);
        copy(s->key, sizeof s->key, field(&line, '\x1f'));
        const char* type = field(&line, '\x1f');
        for (int t = 0; t < 5; t++)
            if (!strcmp(type, types[t])) s->type = t;
        copy(s->label, sizeof s->label, field(&line, '\x1f'));
        copy(s->value, sizeof s->value, field(&line, '\x1f'));
        s->min = (float)atof(field(&line, '\x1f'));
        s->max = (float)atof(field(&line, '\x1f'));
        s->step = (float)atof(field(&line, '\x1f'));
        while (*line && s->options < 8) copy(s->option[s->options++], 32, field(&line, '\x1d'));
    }
    free(all);
    d1os_unlock(D1OS_API);
    return count;
}

/* mods.json read, changed by loader.js's fn and written, under a lock that other games on this PC
 * respect; then applied. A damaged file is kept beside as mods.json.damaged. 1 when changed. */
static int change(const char* fn, const char* id, const char* a, const char* b, const char* d) {
    intptr_t lock = d1os_file_lock(G.state_path);
    if (lock < 0) {
        say("mods", "mods.json is in use and was not changed");
        return 0;
    }
    char* now = read_state();
    const char* in[5] = {now, id, a, b, d};
    char* next = now ? tool_all(fn, in, NULL, 0) : NULL;
    int saved = 1;
    if (next) {
        if (!tool_true("readable", now, NULL) && !d1os_keep(G.state_path, ".damaged")) {
            free(next); /* better unchanged than lost */
            next = NULL;
        } else if (!d1os_replace(G.state_path, next, strlen(next))) {
            say("mods", "mods.json could not be saved");
            saved = 0; /* it still applies now; the next start won't have it */
        }
    }
    d1os_file_unlock(lock);
    free(now);
    if (!next) return 0;
    d1os_stat(G.state_path, &G.state_size, &G.state_stamp);
    free(G.state);
    G.state = next;
    apply();
    return saved;
}

int d1mod_set_setting(const char* id, const char* key, const char* json_value) {
    int done = 0;
    d1os_lock(D1OS_API);
    Mod* m = find(id);
    if (m && m->defs && key && json_value) done = change("choose", m->info.id, key, json_value, m->defs);
    d1os_unlock(D1OS_API);
    return done;
}

int d1mod_set_on(const char* id, int on) {
    int done = 0;
    d1os_lock(D1OS_API);
    if (find(id)) done = change("write", id, on ? "1" : "", NULL, NULL);
    d1os_unlock(D1OS_API);
    return done;
}
