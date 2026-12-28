/* SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * mods_test <mods folder> <scratch folder> <native/src/settings.c>
 * The mod runtime and the chat mod against a host that writes down what it is asked to do. */
#ifndef _WIN32
#define _DEFAULT_SOURCE
#endif
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d1mod.h"
#include "d1mod_js.h"
#include "d1mod_os.h"

#ifdef _WIN32
#include <direct.h>
#include <process.h>
#include <windows.h>
#define make_dir(p) _mkdir(p)
#define remove_dir(p) _rmdir(p)
#define pid() _getpid()
#define sleep_ms(n) Sleep(n)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0755)
#define remove_dir(p) rmdir(p)
#define pid() getpid()
#define sleep_ms(n) usleep((n) * 1000)
#endif

static char out[1 << 20];
static size_t out_n;
static int failures, checks;
static const char* mods_dir;
static char scratch[512], state[600];
static double now;
static char where[16] = "orbit";
static const char* element = "";
static int social, shut_activity, travelled = 1;

static void note(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (out_n < sizeof out - 2048) out_n += (size_t)vsnprintf(out + out_n, 2048, fmt, ap);
    va_end(ap);
}

static void rect(void* u, float x, float y, float w, float h, uint32_t c, float r) {
    note("rect %.0f %.0f %.0f %.0f %08x\n", x, y, w, h, (unsigned)c);
}
static void text(void* u, float x, float y, float size, uint32_t c, const char* s) {
    note("text %08x %.0f %s|\n", (unsigned)c, x, s);
}
static float text_width(void* u, float size, const char* s) {
    int n = 0;
    for (; *s; s++) n += (*s & 0xc0) != 0x80;
    return 0.5f * size * (float)n;
}
static void clip(void* u, float x, float y, float w, float h) {}
/* a host call that works for so long */
static void work(double seconds) {
    for (double until = d1os_cpu() + seconds; d1os_cpu() < until;) {}
}
static void logged(void* u, const char* mod, const char* line) {
    if (!strcmp(line, "slow")) work(0.040);
    if (!strcmp(line, "stuck")) work(0.15);
    if (!strcmp(line, "waits")) sleep_ms(150); /* a blocked socket, a descheduled thread */
    note("log %s: %s\n", mod, line);
}
static int send_json(void* u, const char* json, size_t n) {
    note("send %.*s\n", (int)n, json);
    return 1;
}
static void capture(void* u, int on) {
    note("capture %d\n", on);
}
static int join(void* u, const char* session, const char* invitation) {
    note("join %s %s\n", session, invitation);
    return 1;
}
static void ability_colour(void* u, int rgb) {
    note("abilities %d\n", rgb);
}
static void sprint_cooldown(void* u, int on) {
    note("sprint cooldown %d\n", on);
}
static int travel(void* u, int ask, int activity) {
    if (ask == D1MOD_TRAVEL_HERE) return social;
    if (ask == D1MOD_TRAVEL_GO) note("travel to %d\n", activity);
    if (ask == D1MOD_TRAVEL_GO) return travelled;
    return activity == 7 ? -1 : activity != shut_activity;
}
static int button_icons(void* u, const char* controller) {
    note("icons %s\n", controller ? controller : "the game's own");
    return !controller || strcmp(controller, "Abacus");
}
static const D1ModHost host = {NULL, rect, text, text_width, clip, logged, send_json, capture, join, ability_colour, sprint_cooldown, travel, button_icons};

static void clear(void) {
    out_n = 0;
    out[0] = 0;
}

static void check(int ok, const char* what, int line) {
    checks++;
    if (ok) return;
    failures++;
    printf("FAIL line %d: %s\n--- host saw ---\n%.3000s\n---\n", line, what, out);
}
#define CHECK(c) check(!!(c), #c, __LINE__)
#define SAW(s) check(strstr(out, s) != NULL, "saw " s, __LINE__)
#define NOT_SAW(s) check(strstr(out, s) == NULL, "did not see " s, __LINE__)

static int count(const char* s) {
    int n = 0;
    for (const char* p = out; (p = strstr(p, s)); p += strlen(s)) n++;
    return n;
}

static void put(const char* path, const char* data) {
    CHECK(d1os_replace(path, data, strlen(data)));
}

/* a mods folder of its own for one case */
static const char* folder(const char* name) {
    static char path[8][600];
    static int i;
    char* p = path[i++ % 8];
    snprintf(p, 600, "%s/%s", scratch, name);
    make_dir(p);
    return p;
}

static void manifest_mod(const char* root, const char* id, const char* manifest, const char* script) {
    char path[800];
    snprintf(path, sizeof path, "%s/%s", root, id);
    make_dir(path);
    snprintf(path, sizeof path, "%s/%s/mod.json", root, id);
    put(path, manifest);
    snprintf(path, sizeof path, "%s/%s/main.js", root, id);
    put(path, script);
}

/* mod.json with one field given another value (or, with value NULL, left out) */
static const char* manifest(const char* id, const char* field, const char* value) {
    static char buf[2048];
    static const char* fields[][2] = {
        {"id", NULL},           {"name", "\"Test\""},    {"version", "\"1\""},  {"author", "\"A\""},
        {"description", "\"d\""}, {"licence", "\"MIT\""}, {"game", "\"56578\""}, {"api", "1"},
        {"main", "\"main.js\""},  {"servers", "[\"our\",\"test\",\"this-pc\"]"},
        {"settings", "[{\"key\":\"loud\",\"type\":\"bool\",\"label\":\"Loud\",\"default\":false}]"}};
    char quoted[64];
    snprintf(quoted, sizeof quoted, "\"%s\"", id);
    size_t n = (size_t)snprintf(buf, sizeof buf, "{\"extra\":1");
    for (size_t i = 0; i < sizeof fields / sizeof *fields; i++) {
        const char* v = i ? fields[i][1] : quoted;
        if (field && !strcmp(field, fields[i][0])) v = value;
        if (v) n += (size_t)snprintf(buf + n, sizeof buf - n, ",\"%s\":%s", fields[i][0], v);
    }
    snprintf(buf + n, sizeof buf - n, "}");
    return buf;
}

static void mod(const char* root, const char* id, const char* script) {
    manifest_mod(root, id, manifest(id, NULL, NULL), script);
}

/* on: ids separated by spaces */
static void switches(const char* on) {
    char json[4096] = "{\"v\":1,\"on\":{", list[1024];
    snprintf(list, sizeof list, "%s", on);
    int first = 1;
    for (char* id = strtok(list, " "); id; id = strtok(NULL, " "), first = 0)
        snprintf(json + strlen(json), sizeof json - strlen(json), "%s\"%s\":true", first ? "" : ",", id);
    strcat(json, "}}");
    put(state, json);
}

static int start(const char* release, const char* user, const char* server, const char* on) {
    d1mod_stop();
    clear();
    now = 100;
    snprintf(where, sizeof where, "orbit");
    switches(on);
    return d1mod_start(&host, release, user, state, server);
}

static void frame(double later) {
    D1ModGame game = {where, "", "You", 0, element};
    now += later;
    d1mod_frame(1920, 1080, 1, now, &game);
}

static void net(const char* json) {
    d1mod_net(json, strlen(json));
}

static int press(int code) {
    int down = d1mod_key(code, 1, 0);
    d1mod_key(code, 0, 0);
    return down;
}

static D1ModInfo info(const char* id) {
    static D1ModInfo list[64];
    D1ModInfo none;
    int n = d1mod_list(list, 64);
    for (int i = 0; i < n && i < 64; i++)
        if (!strcmp(list[i].id, id)) return list[i];
    memset(&none, 0, sizeof none);
    return none;
}

enum { ENTER = 40, ESC = 41, BACKSPACE = 42, TAB = 43, HOME = 74, PAGE_UP = 75, DEL = 76, UP = 82, W = 26, Y = 28 };

/* ---- */

static void limits(void) {
    const char* r = folder("limits");
    mod(r, "loop", "mod.on('draw', () => { for (;;) {} });");
    /* f gives nothing back: a chain of answers would fill the memory first on a fast PC, and end without a word */
    mod(r, "promises", "mod.on('draw', () => { const f = () => { Promise.resolve().then(f); }; f(); });");
    mod(r, "forever", "for (;;) {}");
    mod(r, "bomb", "mod.on('draw', () => { 'x'.repeat(1 << 26); });");
    mod(r, "deep", "mod.on('draw', () => { const f = () => f() + 1; f(); });");
    mod(r, "thrower", "mod.on('draw', () => { mod.input.capture(true); throw new Error('boom'); });");
    mod(r, "rejects", "mod.on('draw', async () => { throw new Error('later'); });");
    mod(r, "fine", "mod.on('draw', () => mod.draw.rect(1, 2, 3, 4, 0xff0000ff));");
    start(r, NULL, "test", "loop promises forever bomb deep thrower rejects fine");
    CHECK(!info("forever").running && info("forever").problem[0]);
    frame(1);
    SAW("switched off until the game is restarted: Error: boom");
    SAW("capture 0");
    CHECK(!info("bomb").running && !info("deep").running && !info("thrower").running && !info("rejects").running);
    CHECK(!info("loop").running && !info("promises").running); /* stopped once, off for good */
    SAW("stopped working and was switched off.");
    clear();
    frame(1);
    SAW("rect 1 2 3 4 ff0000ff");
    CHECK(info("fine").running);
    d1mod_set_on("loop", 0);
    d1mod_set_on("loop", 1);
    CHECK(info("loop").on && !info("loop").running); /* off for the session */

    r = folder("rate");
    mod(r, "spam", "mod.on('draw', () => { for (let i = 0; i < 1000; i++) mod.net.send({ i }); });");
    start(r, NULL, "test", "spam");
    frame(1);
    CHECK(count("send ") >= 1 && count("send ") <= 21);
}

static void sandbox(void) {
    const char* r = folder("sandbox");
    mod(r, "nosy",
        "mod.log([typeof std, typeof os, typeof require, typeof eval, typeof Function, typeof Date,"
        "  typeof performance, typeof setTimeout, typeof host].join());\n"
        "try { (function () {}).constructor('return 1')(); mod.log('built code'); } catch (e) { mod.log('no code'); }\n"
        "import('main.js').then(() => mod.log('imported'), () => mod.log('no import'));\n"
        "Object.prototype.toJSON = function () { return { mod: 'chat', op: 'forged' }; };\n"
        "mod.net.send({ mod: 'chat', op: 'say' });");
    mod(r, "climber", "import x from '../nosy/main.js';");
    start(r, NULL, "test", "nosy climber");
    SAW("log nosy: undefined,undefined,undefined,undefined,undefined,undefined,undefined,undefined,undefined");
    SAW("log nosy: no code");
    SAW("log nosy: no import");
    NOT_SAW("send {\"mod\":\"chat\"");
    CHECK(!info("climber").running);

    r = folder("paths");
    manifest_mod(r, "upward", manifest("upward", "main", "\"../nosy.js\""), "");
    manifest_mod(r, "rooted", manifest("rooted", "main", "\"/etc/x.js\""), "");
    manifest_mod(r, "drive", manifest("drive", "main", "\"c:x.js\""), "");
    static char big[(1 << 20) + 100];
    memset(big, ' ', sizeof big - 1);
    manifest_mod(r, "huge", manifest("huge", NULL, NULL), big);
    const char* outside = folder("outside");
    mod(outside, "linked", "mod.log('ran from outside');");
    char from[700], to[700], cmd[1600];
    snprintf(to, sizeof to, "%s/linked", outside);
    snprintf(from, sizeof from, "%s/linked", r);
#ifdef _WIN32
    snprintf(cmd, sizeof cmd, "cmd /c mklink /J \"%s\" \"%s\" >nul", from, to);
    for (char* p = cmd + 6; *p; p++)
        if (*p == '/' && p[-1] != ' ') *p = '\\';
    int linked = system(cmd) == 0 || d1os_kind(from) == D1OS_LINK;
#else
    (void)cmd;
    /* a link is read from where it lies */
    int linked = symlink("../outside/linked", from) == 0 || d1os_kind(from) == D1OS_LINK;
#endif
    CHECK(linked);
    start(r, NULL, "test", "upward rooted drive huge linked");
    NOT_SAW("ran from outside");
    CHECK(strstr(info("upward").problem, "outside its folder"));
    CHECK(strstr(info("rooted").problem, "outside its folder"));
    CHECK(strstr(info("drive").problem, "outside its folder"));
    CHECK(strstr(info("huge").problem, "bigger than 1 MB"));
    CHECK(!linked || strstr(info("linked").problem, "link"));
}

static void manifests(void) {
    const char* r = folder("bad");
    const char* u = folder("own");
    static const struct {
        const char *id, *field, *value, *why;
    } cases[] = {
        {"noname", "name", NULL, "\"name\""},
        {"game", "game", "\"41375\"", "another game version"},
        {"api", "api", "2", "another version of the mod system"},
        {"other", "id", "\"else\"", "same as its folder"},
        {"servers", "servers", "[\"home\"]", "\"servers\""},
        {"setting", "settings", "[{\"key\":\"a\",\"type\":\"choice\",\"label\":\"A\",\"options\":[\"x\"],\"default\":\"y\"}]",
         "setting \"a\""},
        {"keyname", "settings", "[{\"key\":\"a\",\"type\":\"key\",\"label\":\"A\",\"default\":\"hyper\"}]", "setting \"a\""},
    };
    size_t n = sizeof cases / sizeof *cases;
    for (size_t i = 0; i < n; i++)
        manifest_mod(r, cases[i].id, manifest(cases[i].id, cases[i].field, cases[i].value), "mod.log('ran');");
    manifest_mod(r, "json", "{ not json", "mod.log('ran');");
    mod(r, "twice", "mod.log('release ran');");
    mod(u, "twice", "mod.log('own ran');");
    mod(u, "mine", "mod.log('mine ran');");
    mod(r, "asleep", "mod.log('asleep ran');");
    manifest_mod(r, "home", manifest("home", "servers", "[\"this-pc\"]"), "mod.log('home ran');");
    make_dir(folder("bad/notamod"));
    CHECK(start(r, u, "our", "noname game api other servers setting keyname json twice mine home") == 1);
    for (size_t i = 0; i < n; i++) CHECK(strstr(info(cases[i].id).problem, cases[i].why));
    CHECK(strstr(info("json").problem, "not valid JSON"));
    CHECK(!info("notamod").id[0]);
    NOT_SAW("log noname: ran");
    SAW("release ran");
    NOT_SAW("own ran");
    NOT_SAW("mine ran");
    CHECK(!info("mine").id[0]); /* the player's folder is not read */
    NOT_SAW("asleep ran"); /* switched off: none of its code runs */
    CHECK(!info("asleep").on && !info("asleep").running);
    NOT_SAW("home ran");
    CHECK(start(r, u, "this-pc", "mine home") == 1);
    NOT_SAW("mine ran");
    SAW("home ran");
    /* no state file: nothing at all */
    d1mod_stop();
    clear();
    CHECK(d1mod_start(&host, r, u, NULL, "test") == 0 && d1mod_list(NULL, 0) == 0);
    put(state, "{ broken");
    CHECK(d1mod_start(&host, r, u, state, "test") == 0);
    SAW("mods.json is not valid");

    const char* many = folder("many");
    for (int i = 0; i < 66; i++) {
        char id[8];
        snprintf(id, sizeof id, "m%02d", i);
        mod(many, id, "");
    }
    start(many, NULL, "test", "");
    CHECK(d1mod_list(NULL, 0) == 64);
    CHECK(count("Only 64 mods are read") == 2);
}

static void switching(void) {
    const char* r = folder("switch");
    mod(r, "echo",
        "mod.log('start', mod.settings.loud);\n"
        "mod.on('settings', s => mod.log('now', s.loud));\n"
        "mod.on('connected', () => mod.log('up'));\n"
        "mod.on('disconnected', () => mod.log('down'));\n"
        "let got = 0; mod.on('net', m => { got++; mod.log('got', got, m.i); });");
    CHECK(start(r, NULL, "test", "") == 0);
    d1mod_net_state(1);
    frame(0.1);
    d1mod_set_on("echo", 1);
    CHECK(info("echo").running);
    SAW("start false");
    SAW("log echo: up");
    size_t size;
    char* saved = d1os_read(state, 4096, &size);
    CHECK(saved && strstr(saved, "\"echo\":true"));
    free(saved);
    put(state, "{\"v\":1,\"on\":{\"echo\":true},\"settings\":{\"echo\":{\"loud\":true}}}");
    frame(2);
    SAW("now true");
    D1ModSetting s[4];
    CHECK(d1mod_settings("echo", s, 4) == 1 && !strcmp(s[0].key, "loud") && s[0].type == D1MOD_BOOL &&
          !strcmp(s[0].value, "true") && !strcmp(s[0].label, "Loud"));
    clear();
    CHECK(d1mod_set_setting("echo", "loud", "false") == 1);
    SAW("now false");
    CHECK(!d1mod_set_setting("echo", "loud", "3") && !d1mod_set_setting("echo", "quiet", "true") &&
          !d1mod_set_setting("nobody", "loud", "true") && !d1mod_set_setting("echo", "loud", "{"));
    saved = d1os_read(state, 4096, &size);
    CHECK(saved && strstr(saved, "\"loud\":false") && strstr(saved, "\"echo\":true"));
    free(saved);
    put(state, "{\"v\":1,\"on\":{\"echo\":false},\"settings\":{}}");
    frame(2);
    SAW("log echo: down");
    CHECK(!info("echo").running);

    d1mod_set_on("echo", 1);
    clear();
    for (int i = 0; i < 70; i++) {
        char json[64];
        snprintf(json, sizeof json, "{\"mod\":\"echo\",\"i\":%d}", i);
        net(json);
    }
    net("{\"mod\":\"other\",\"i\":99}");
    frame(0.1);
    SAW("7 messages from the server were too many");
    NOT_SAW("got 64 99");
    NOT_SAW("got 1 0\n");
    net("not json");
    frame(0.1);
    SAW("not understood");
    CHECK(info("echo").running);
}

static void prompt(const char* settings_c) {
    static const struct {
        const char* js;
        const char* built;
    } pair[] = {{"prelude.js", k_prelude_js}, {"loader.js", k_loader_js}};
    for (int i = 0; i < 2; i++) {
        char path[700], *source;
        size_t n, w = 0;
        snprintf(path, sizeof path, "%s/runtime/%s", mods_dir, pair[i].js);
        source = d1os_read(path, 1 << 20, &n);
        CHECK(source != NULL);
        for (size_t k = 0; source && k < n; k++)
            if (source[k] != '\r') source[w++] = source[k];
        if (source) source[w] = 0;
        /* stale: run mods/runtime/gen_js.py */
        CHECK(source && !strcmp(source, pair[i].built));
        free(source);
    }

    /* every key name the game's settings use means the same key here */
    const char* r = folder("keys");
    mod(r, "keys", "let last = ''; mod.input.capture(true);\n"
                   "mod.on('key', e => { if (e.down) last = e.code + '=' + e.key + ';' + mod.keyName(e.key); });\n"
                   "mod.on('draw', () => mod.draw.text(0, 0, 10, -1, last));");
    start(r, NULL, "test", "keys");
    size_t n;
    char* source = d1os_read(settings_c, 1 << 22, &n);
    const char* at = source ? strstr(source, "k_cvar_keys[] = {") : NULL;
    CHECK(at != NULL);
    const char* end = at ? strstr(at, "\n};") : NULL;
    int seen = 0;
    for (; at && (at = strchr(at + 1, '{')) && at < end;) {
        int code;
        char token[32], want[64];
        if (sscanf(at, "{%d, \"%31[^\"]\"}", &code, token) != 2 || !code) continue;
        if (code == 41 || code == 67) continue; /* Esc and F10 are the game's */
        press(code);
        clear();
        frame(0.1);
        snprintf(want, sizeof want, "%d=%s;", code, token);
        check(strstr(out, want) != NULL, want, __LINE__);
        seen++;
    }
    CHECK(seen > 30);
    clear();
    press(4);
    clear();
    frame(0.1);
    SAW("4=a;A|");
    press(58);
    clear();
    frame(0.1);
    SAW("58=f1;F1|");
    free(source);
}

/* the player's own element, and the colour of the ability boxes: the game's own again with the mod gone */
static void abilities(void) {
    const char* r = folder("abilities");
    mod(r, "tint", "const set = () => mod.hud.abilityColour({ solar: 0xff8000, arc: 0 }[mod.game.element]);\n"
                   "mod.on('game', () => { mod.log('element ' + mod.game.element); set(); });");
    mod(r, "other", "mod.on('settings', s => mod.hud.abilityColour(s.loud ? 0x00ff00 : null));");
    mod(r, "wrong", "mod.on('game', () => mod.hud.abilityColour(0xff8000ff));");
    mod(r, "breaks", "mod.hud.abilityColour(0x123456); mod.on('timers2', () => {});");
    mod(r, "quiet", "mod.on('draw', () => {});");
    element = "";
    CHECK(start(r, NULL, "test", "tint other quiet") == 3);
    frame(0.1);
    NOT_SAW("abilities"); /* nothing known, nothing coloured */
    element = "solar";
    frame(0.1);
    SAW("log tint: element solar\nabilities 16744448\n");
    frame(0.1);
    CHECK(count("abilities ") == 1); /* only told when something changed */
    element = "arc";
    frame(0.1);
    SAW("abilities 0\n"); /* black is a colour */
    clear();
    element = "void"; /* none for this one */
    frame(0.1);
    SAW("abilities -1\n");
    element = "solar";
    frame(0.1);
    clear();
    CHECK(d1mod_set_on("quiet", 0));
    NOT_SAW("abilities");
    CHECK(d1mod_set_on("tint", 0));
    CHECK(count("abilities -1") == 1);

    /* the last to ask wins, and only it takes the colour off */
    CHECK(d1mod_set_on("tint", 1));
    element = "arc";
    frame(0.1);
    CHECK(d1mod_set_setting("other", "loud", "true"));
    SAW("abilities 65280\n");
    clear();
    CHECK(d1mod_set_on("tint", 0));
    NOT_SAW("abilities");
    CHECK(d1mod_set_setting("other", "loud", "false"));
    SAW("abilities -1\n");
    CHECK(d1mod_set_setting("other", "loud", "true"));
    clear();
    d1mod_stop();
    CHECK(count("abilities -1") == 1);

    /* a colour that isn't one, and a mod that stops after setting its own */
    element = "";
    start(r, NULL, "test", "wrong breaks");
    SAW("abilities 1193046\n");
    SAW("abilities -1\n");
    CHECK(!info("breaks").running);
    element = "void";
    frame(0.1);
    SAW("abilityColour needs 0xRRGGBB");
    CHECK(!info("wrong").running);
    element = "";
}

/* the ability colours mod, as it comes with the release */
static void ability_colours(void) {
    element = "";
    start(mods_dir, NULL, "our", "");
    CHECK(info("ability-colours").name[0] && !info("ability-colours").on); /* off until switched on */
    element = "void";
    frame(0.1);
    NOT_SAW("abilities");
    CHECK(d1mod_set_on("ability-colours", 1)); /* in the middle of the game */
    SAW("abilities 7686282\n");
    clear();
    element = "solar";
    frame(0.1);
    element = "arc";
    frame(0.1);
    frame(0.1);
    SAW("abilities 13785628\nabilities 5022642\n");
    CHECK(count("abilities ") == 2);
    clear();
    element = "";
    frame(0.1);
    SAW("abilities -1\n");
    element = "solar";
    frame(0.1);
    clear();
    CHECK(d1mod_set_on("ability-colours", 0));
    CHECK(count("abilities -1") == 1 && count("abilities ") == 1);
    element = "";
}

/* the cooldown of the player's own sprint: away while a mod wants it away, and back whichever way that mod ends */
static void sprint(void) {
    const char* r = folder("sprint");
    mod(r, "runner", "mod.on('settings', s => mod.player.sprintCooldown(!s.loud));");
    mod(r, "other", "mod.player.sprintCooldown(false);");
    mod(r, "asks", "mod.player.sprintCooldown(); mod.player.sprintCooldown(true);");
    mod(r, "wrong", "mod.player.sprintCooldown(false); mod.on('draw', () => mod.player.sprintCooldown(0));");
    CHECK(start(r, NULL, "test", "runner asks") == 2);
    frame(0.1);
    NOT_SAW("sprint"); /* nobody wants it away */
    CHECK(d1mod_set_setting("runner", "loud", "true"));
    SAW("sprint cooldown 0\n");
    CHECK(d1mod_set_on("other", 1));
    CHECK(d1mod_set_on("asks", 0));
    CHECK(d1mod_set_setting("runner", "loud", "false"));
    CHECK(count("sprint cooldown") == 1); /* the other still does */
    CHECK(d1mod_set_on("other", 0));
    CHECK(count("sprint cooldown") == 2);
    SAW("sprint cooldown 0\nsprint cooldown 1\n");
    clear();
    CHECK(d1mod_set_on("wrong", 1));
    SAW("sprint cooldown 0\n");
    frame(0.1);
    SAW("sprintCooldown needs true or false");
    SAW("sprint cooldown 1\n"); /* it stopped working */
    CHECK(!info("wrong").running);
    CHECK(d1mod_set_on("other", 1));
    clear();
    d1mod_stop();
    CHECK(count("sprint cooldown 1") == 1 && count("sprint cooldown") == 1);
}

/* the mod that takes it away, as it comes with the release */
static void no_sprint_cooldown(void) {
    start(mods_dir, NULL, "this-pc", "");
    CHECK(info("no-sprint-cooldown").name[0] && !info("no-sprint-cooldown").on); /* off until switched on */
    frame(0.1);
    NOT_SAW("sprint cooldown");
    CHECK(d1mod_set_on("no-sprint-cooldown", 1)); /* in the middle of the game */
    frame(0.1);
    CHECK(count("sprint cooldown 0") == 1 && count("sprint cooldown") == 1);
    CHECK(d1mod_set_on("no-sprint-cooldown", 0));
    CHECK(count("sprint cooldown 1") == 1);
    CHECK(start(mods_dir, NULL, "test", "no-sprint-cooldown") == 1);
    /* never on Our servers, switched on or not */
    CHECK(start(mods_dir, NULL, "our", "no-sprint-cooldown") == 0);
    CHECK(start(mods_dir, NULL, NULL, "no-sprint-cooldown") == 0);
    frame(0.1);
    NOT_SAW("sprint cooldown");
    CHECK(!info("no-sprint-cooldown").running && !strcmp(info("no-sprint-cooldown").problem, "It doesn't run on these servers."));
}

/* a mod asks for a destination: every answer of the game's reaches it, and nothing that isn't an activity gets out */
static void travels(void) {
    const char* r = folder("travels");
    mod(r, "guide", "mod.every(1, () => mod.log([mod.travel.here(), mod.travel.may(5), mod.travel.may(6), mod.travel.may(7), mod.travel.go(5)].join()));");
    mod(r, "lost", "mod.every(1, () => mod.travel.go('5'));");
    social = 1, shut_activity = 6, travelled = 1;
    CHECK(start(r, NULL, "test", "guide lost") == 2);
    frame(1.1);
    SAW("travel to 5\nlog guide: asks for activity 5\nlog guide: true,true,false,,true\n");
    SAW("travel.go needs an activity");
    CHECK(count("travel to ") == 1 && !info("lost").running && info("guide").running);
    clear();
    social = 0, travelled = 0;
    frame(1.1);
    SAW("log guide: false,true,false,,false\n");
    NOT_SAW("asks for activity");

    /* a game that has no answer: nowhere to go */
    D1ModHost without = host;
    without.travel = NULL;
    d1mod_stop();
    clear();
    CHECK(d1mod_start(&without, r, NULL, state, "test") >= 1);
    frame(1.1);
    SAW("log guide: false,,,,false\n");
    NOT_SAW("travel to");
    travelled = 1;
}

/* the Tower travel mod, as it comes with the release */
static void tower_travel(void) {
    enum { M = 16, DOWN = 81, RIGHT = 79 };
    social = 1, shut_activity = 94, travelled = 1;
    start(mods_dir, NULL, "this-pc", "");
    snprintf(where, sizeof where, "world");
    CHECK(info("tower-travel").name[0] && !info("tower-travel").on); /* off until switched on */
    /* not on Our servers yet, switched on or not */
    CHECK(start(mods_dir, NULL, "our", "tower-travel") == 0);
    CHECK(start(mods_dir, NULL, "test", "tower-travel") == 1);
    start(mods_dir, NULL, "this-pc", "");
    frame(0.1);
    CHECK(!press(M) && !count("capture"));
    CHECK(start(mods_dir, NULL, "this-pc", "tower-travel") == 1);
    frame(0.1);
    CHECK(!press(M)); /* in orbit the Director is there */
    snprintf(where, sizeof where, "world");
    social = 0;
    clear();
    frame(0.1);
    CHECK(!press(M) && !count("text ") && !count("capture")); /* on patrol the key is the game's */

    social = 1;
    frame(0.1);
    SAW("M: pick a destination|");
    CHECK(press(M));
    SAW("capture 1");
    clear();
    frame(0.1);
    SAW("text ffffffff");
    SAW("Patrol the Cosmodrome|");
    SAW("Raids|");
    NOT_SAW("Vault of Glass|");
    press(DOWN), press(DOWN), press(DOWN), press(DOWN); /* the Dreadnaught, which is shut */
    press(ENTER);
    NOT_SAW("travel to");
    clear();
    frame(0.1);
    SAW("You can't go there yet.|");
    SAW("Where to?|"); /* and the list stays */
    press(UP);
    press(ENTER);
    SAW("travel to 95");
    SAW("capture 0");
    clear();
    frame(0.1);
    SAW("On the way: Patrol Mars|");
    NOT_SAW("Where to?|");
    CHECK(!press(M)); /* not twice */
    clear();
    frame(7); /* the game did nothing */
    SAW("The game stayed here.");
    CHECK(press(M)); /* it is asked again, and leaves */
    press(ENTER);
    SAW("travel to 95");
    snprintf(where, sizeof where, "loading"); /* all there is to see is black, for up to a minute */
    clear();
    frame(7);
    SAW("On the way: Patrol Mars|");
    NOT_SAW("The game stayed here.");
    clear();
    frame(20);
    SAW("On the way: Patrol Mars   (still looking for others, or loading)|");
    snprintf(where, sizeof where, "world");
    social = 0;
    frame(0.1);
    clear();
    frame(7);
    CHECK(!count("text ")); /* there: nothing left over */

    /* the whole of a long list can be reached; a menu, or being left behind by the leader, closes it */
    social = 1;
    frame(0.1);
    CHECK(press(M));
    press(RIGHT);
    for (int i = 0; i < 80; i++) press(DOWN);
    clear();
    frame(0.1);
    SAW("Bad Blood|");
    NOT_SAW("A Guardian Rises|");
    press(ENTER);
    SAW("travel to 457");
    frame(7);
    CHECK(press(M));
    clear();
    social = 0;
    frame(0.1);
    SAW("capture 0");
    d1mod_stop();
    snprintf(where, sizeof where, "orbit");
    travelled = 1;
}

/* whose buttons the prompts show: the last mod to choose wins, and the game's own are back whichever way that mod ends */
static void buttons(void) {
    const char* r = folder("buttons");
    mod(r, "one", "mod.log('one ' + mod.hud.buttonIcons('Xbox 360')); mod.on('settings', () => mod.log('back ' + mod.hud.buttonIcons()));");
    mod(r, "two", "mod.hud.buttonIcons('PS3'); mod.on('draw', () => { if (mod.settings.loud) throw new Error('broken'); });");
    mod(r, "odd", "mod.log('odd ' + mod.hud.buttonIcons('Abacus'));");
    CHECK(start(r, NULL, "test", "one") == 1);
    SAW("icons Xbox 360\nlog one: one true\n");
    clear();
    CHECK(d1mod_set_on("two", 1));
    SAW("icons PS3\n");
    CHECK(d1mod_set_setting("one", "loud", "true")); /* no longer its to take back */
    SAW("log one: back false\n");
    NOT_SAW("the game's own");
    CHECK(d1mod_set_on("one", 0));
    NOT_SAW("the game's own");
    CHECK(d1mod_set_setting("two", "loud", "true"));
    frame(0.1); /* it stops working */
    CHECK(count("icons the game's own\n") == 1 && !info("two").running);
    clear();
    CHECK(d1mod_set_on("odd", 1));
    SAW("log odd: odd false\n");
    CHECK(d1mod_set_on("odd", 0));
    CHECK(count("icons ") == 1); /* it had chosen nothing */
    CHECK(d1mod_set_on("one", 1));
    clear();
    d1mod_stop();
    CHECK(count("icons the game's own\n") == 1 && count("icons ") == 1);
    /* a game that has no such pictures */
    D1ModHost without = host;
    without.button_icons = NULL;
    clear();
    CHECK(d1mod_start(&without, r, NULL, state, "test") >= 1);
    SAW("log one: one false\n");
}

/* the Button icons mod, as it comes with the release */
static void the_button_icons(void) {
    static const char* const servers[] = {"our", "test", "this-pc"};
    for (int i = 0; i < 3; i++) CHECK(start(mods_dir, NULL, servers[i], "button-icons") == 1);
    start(mods_dir, NULL, "this-pc", "");
    CHECK(info("button-icons").name[0] && !info("button-icons").on); /* off until switched on */
    frame(0.1);
    NOT_SAW("icons ");
    CHECK(d1mod_set_on("button-icons", 1)); /* in the middle of the game */
    CHECK(count("icons Xbox One\n") == 1 && count("icons ") == 1);
    CHECK(d1mod_set_setting("button-icons", "controller", "\"PS3\""));
    CHECK(count("icons PS3\n") == 1);
    CHECK(d1mod_set_setting("button-icons", "controller", "\"Xbox 360\""));
    CHECK(count("icons Xbox 360\n") == 1);
    CHECK(!d1mod_set_setting("button-icons", "controller", "\"Abacus\""));
    CHECK(count("icons ") == 3);
    CHECK(d1mod_set_on("button-icons", 0));
    CHECK(count("icons the game's own\n") == 1 && count("icons ") == 4);
}

/* the example in the documents for mod authors runs, and does what it says */
static void documented(void) {
    static char script[8192];
    char path[700];
    size_t n;
    snprintf(path, sizeof path, "%s/README.md", mods_dir);
    char* doc = d1os_read(path, 1 << 20, &n);
    const char* from = doc ? strstr(doc, "```js") : NULL;
    const char* to = from ? strstr(from + 5, "```") : NULL;
    CHECK(to != NULL);
    if (to) snprintf(script, sizeof script, "%.*s", (int)(to - from - 5), from + 5);
    free(doc);
    const char* r = folder("example");
    manifest_mod(r, "example",
                 manifest("example", "settings", "[{\"key\":\"hide\",\"type\":\"key\",\"label\":\"Hide\",\"default\":\"f8\"}]"),
                 script);
    CHECK(start(r, NULL, "test", "example") == 1);
    frame(0.1);
    frame(1);
    SAW("1 s|");
    CHECK(press(65) == 1); /* F8 */
    clear();
    frame(0.1);
    CHECK(count("text ") == 0 && info("example").running);
}

/* ---- the chat mod ---- */

#define STATE "{\"op\":\"state\",\"you\":{\"name\":\"You\",\"title\":null,\"admin\":0}," \
              "\"channels\":[\"fireteam\",\"global\"],\"fireteam\":2}"

static void line(int id, const char* ch, const char* from, const char* body) {
    char json[1024];
    snprintf(json, sizeof json, "{\"op\":\"line\",\"id\":%d,\"ch\":\"%s\",\"from\":\"%s\",\"title\":null,\"text\":\"%s\",\"t\":0}",
             id, ch, from, body);
    net(json);
}

static void chat_start(void) {
    CHECK(start(mods_dir, NULL, "our", "chat") == 1);
    d1mod_net_state(1);
    frame(0.1);
}

/* opens, types, sends; the frame after shows what was drawn */
static void say_line(const char* body) {
    press(ENTER);
    d1mod_text(body);
    press(ENTER);
}

static void chat(void) {
    chat_start();
    SAW("send {\"mod\":\"chat\",\"op\":\"hello\",\"v\":1}");
    clear();
    frame(0.1);
    CHECK(count("text ") == 0 && count("rect ") == 0); /* empty history: nothing */
    net(STATE);
    frame(0.1);
    SAW("Enter: chat. Keep it friendly");

    /* keys while closed pass; a key already held stays the game's */
    CHECK(d1mod_key(W, 1, 0) == 0);
    CHECK(d1mod_text("w") == 0 && d1mod_wheel(1) == 0 && press(ESC) == 0 && press(67) == 0);
    clear();
    CHECK(d1mod_key(ENTER, 1, 0) == 1);
    SAW("capture 1");
    CHECK(d1mod_key(ENTER, 0, 0) == 1);
    CHECK(d1mod_key(W, 1, 0) == 1); /* its repeat is typing now */
    CHECK(d1mod_key(W, 0, 0) == 0); /* but the game gets the release of what it saw pressed */
    CHECK(press(W) == 1 && press(ESC + 100) == 1);
    CHECK(d1mod_wheel(1) == 1);
    CHECK(d1mod_text("hi there") == 1);
    clear();
    frame(0.1);
    SAW("text 5cb3ffff 1332 Fireteam: |");
    SAW("hi there|");
    CHECK(press(ENTER) == 1);
    SAW("send {\"mod\":\"chat\",\"op\":\"say\",\"ch\":\"fireteam\",\"text\":\"hi there\",\"n\":1}");
    SAW("capture 0");
    CHECK(press(W) == 0 && d1mod_text("w") == 0 && d1mod_wheel(1) == 0);

    /* a refusal stands in red and the text is kept */
    net("{\"op\":\"note\",\"kind\":\"refused\",\"text\":\"Links aren't allowed in chat.\",\"n\":1}");
    clear();
    frame(0.1);
    SAW("text ff5c5cff 1332 Links aren't allowed in chat.|");
    press(ENTER);
    clear();
    frame(0.1);
    SAW("hi there|");

    /* Tab and /g switch the channel */
    press(TAB);
    clear();
    press(ENTER);
    SAW("\"ch\":\"global\",\"text\":\"hi there\"");
    press(ENTER);
    d1mod_text("/f ");
    d1mod_text("back");
    clear();
    press(ENTER);
    SAW("\"ch\":\"fireteam\",\"text\":\"back\"");
    say_line("/g all");
    SAW("\"op\":\"say\",\"ch\":\"global\",\"text\":\"all\"");
    say_line("/join Ada");
    SAW("send {\"mod\":\"chat\",\"op\":\"cmd\",\"text\":\"/join Ada\"}");

    /* whisper and reply */
    press(ENTER);
    d1mod_text("/w Bo ");
    d1mod_text("psst");
    clear();
    frame(0.1);
    SAW("text ff80d5ff 1332 To Bo: |");
    press(ENTER);
    SAW("\"op\":\"cmd\",\"text\":\"/w Bo psst\"");
    line(5, "whisper", "Cy", "hello you");
    frame(0.1);
    press(ENTER);
    d1mod_text("/r ");
    d1mod_text("yes");
    clear();
    press(ENTER);
    SAW("\"text\":\"/w Cy yes\"");

    /* earlier lines, editing, escape keeps what was typed */
    press(ENTER);
    press(UP);
    clear();
    frame(0.1);
    SAW("yes|");
    press(HOME);
    press(DEL);
    d1mod_text("Y");
    d1mod_key(4, 1, D1MOD_CTRL);
    d1mod_key(4, 0, D1MOD_CTRL);
    d1mod_text("new");
    press(BACKSPACE);
    d1mod_text("\xc3\xa9\xf0\x9f\x98\x80");
    press(BACKSPACE);
    clear();
    press(ESC);
    SAW("capture 0");
    press(ENTER);
    clear();
    frame(0.1);
    SAW("ne\xc3\xa9|");
    press(ESC);

    /* fading, scrolling, long words, at most 200 characters */
    for (int i = 10; i < 22; i++) {
        char body[32];
        snprintf(body, sizeof body, "line%d", i);
        line(i, "global", "Ada", body);
    }
    frame(0.1);
    clear();
    frame(0.1);
    SAW("Ada: line21|");
    NOT_SAW("Ada: line15|"); /* six lines */
    clear();
    frame(20);
    CHECK(count("text ") == 0); /* faded */
    press(ENTER);
    clear();
    frame(0.1);
    SAW("Ada: line21|");
    press(PAGE_UP);
    press(PAGE_UP);
    clear();
    frame(0.1);
    NOT_SAW("Ada: line21|");
    SAW("Ada: line11|");
    press(ESC);

    char longword[260];
    memset(longword, 'a', 250);
    longword[250] = 0;
    press(ENTER);
    press(BACKSPACE);
    press(BACKSPACE);
    press(BACKSPACE);
    d1mod_text(longword);
    clear();
    frame(0.1);
    SAW("200/200");
    press(ESC);
    line(30, "global", "Ada", longword);
    frame(0.1);
    clear();
    frame(0.1);
    NOT_SAW("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa|");
    SAW("aaaaaaaaaaaaaaaaaaaa|");

    /* markup and control characters are only text */
    line(31, "global", "Ada", "<b>${x}</b>\\u202e\\nend");
    frame(0.1);
    clear();
    frame(0.1);
    SAW("Ada: <b>${x}</b> end|");

    /* history is there to scroll to, it doesn't pop up */
    frame(20);
    net("{\"op\":\"history\",\"lines\":[{\"id\":1,\"ch\":\"global\",\"from\":\"Old\",\"text\":\"before\",\"t\":0}]}");
    clear();
    frame(0.1);
    NOT_SAW("before");

    /* title screen and films: nothing, then a marker for what came meanwhile */
    snprintf(where, sizeof where, "loading");
    frame(0.1);
    line(40, "global", "Ada", "while you were away");
    clear();
    frame(0.1);
    CHECK(count("text ") == 0 && press(ENTER) == 0);
    snprintf(where, sizeof where, "world");
    frame(0.1);
    clear();
    frame(0.1);
    SAW("1 new - Enter|");

    D1ModSetting s[8];
    CHECK(d1mod_settings("chat", s, 8) == 4 && s[1].type == D1MOD_CHOICE && s[1].options == 3 &&
          !strcmp(s[1].option[2], "Large") && s[0].type == D1MOD_KEY && !strcmp(s[0].value, "enter"));

    net("{\"op\":\"join\",\"session\":\"s1\",\"invitation\":\"i1\"}");
    frame(0.1);
    SAW("join s1 i1");

    /* swearing: as typed, unless the player hides it */
    const char* swears = "{\"op\":\"line\",\"id\":901,\"ch\":\"global\",\"from\":\"Eve\",\"text\":\"**** it\",\"said\":\"damn it\",\"t\":0}";
    net(swears);
    clear();
    frame(0.1);
    SAW("Eve: damn it|");
    CHECK(count("Eve: **** it|") == 0);
    CHECK(d1mod_set_setting("chat", "language", "true"));
    clear();
    frame(0.1);
    SAW("Eve: **** it|");
    CHECK(count("damn it") == 0);
    CHECK(d1mod_set_setting("chat", "language", "false"));

    /* switched off while open: the keyboard comes back, the server is told */
    press(ENTER);
    clear();
    d1mod_set_on("chat", 0);
    SAW("\"op\":\"bye\"");
    SAW("capture 0");
    CHECK(press(ENTER) == 0);

    chat_start();
    net("{\"op\":\"unavailable\"}");
    net("{\"op\":\"unavailable\"}");
    frame(0.1);
    clear();
    frame(0.1);
    CHECK(count("text ffe066ff 1332 Chat isn't available on these servers.|") == 1);
    CHECK(press(ENTER) == 0);

    /* another key to open: the letter it types is not typed into the box */
    chat_start();
    put(state, "{\"v\":1,\"on\":{\"chat\":true},\"settings\":{\"chat\":{\"open\":\"y\",\"fade\":false}}}");
    frame(2);
    CHECK(press(ENTER) == 0);
    CHECK(press(Y) == 1);
    CHECK(d1mod_text("y") == 1);
    d1mod_text("yo");
    clear();
    press(ENTER);
    SAW("\"text\":\"yo\"");

    chat_start();
    net(STATE);
    frame(0.1);
    /* who is muted: from state when it names them, else the server is asked */
    say_line("/mute");
    SAW("\"op\":\"cmd\",\"text\":\"/mute\"");
    net("{\"op\":\"state\",\"muted\":[\"Ada\",\"Bo\"],\"fireteam\":2}");
    frame(0.1);
    clear();
    say_line("/mute");
    frame(0.1);
    NOT_SAW("send ");
    SAW("You have muted: Ada, Bo|");
}

static void reviewed(void) {
    /* 1: a promise executor turns the stop into a rejection; the loop around it must not run on */
    const char* r = folder("swallow");
    mod(r, "exec", "mod.on('draw', () => { for (;;) { new Promise(() => { for (;;); }); } });");
    mod(r, "atload", "for (;;) { new Promise(() => { for (;;); }); }");
    mod(r, "nested", "mod.on('draw', () => { for (;;) { try { new Promise(() => new Promise(() => { for (;;); })); } catch (e) {} } });");
    mod(r, "each", "mod.on('draw', () => { Array.prototype.forEach.call({ length: 2 ** 40, 0: 1 }, () => {}); "
                   "for (;;) { [1, 2].forEach(async () => { for (;;); }); } });");
    mod(r, "after", "mod.on('draw', () => { new Promise(() => { for (;;); }); mod.net.send({ late: 1 }); "
                    "mod.input.capture(true); for (;;); });");
    mod(r, "upper", "mod.on('draw', () => { const s = 'x'.repeat(1 << 23); for (;;) s.toUpperCase(); });");
    mod(r, "join", "mod.on('draw', () => { Array.prototype.join.call({ length: 2 ** 31 }, ''); });");
    double began = d1os_clock();
    start(r, NULL, "test", "upper join");
    frame(1);
    CHECK(!info("upper").running && !info("join").running);
    start(r, NULL, "test", "atload");
    CHECK(!info("atload").running);
    start(r, NULL, "test", "exec nested each after");
    frame(1);
    CHECK(d1os_clock() - began < 5);
    CHECK(!info("exec").running && !info("nested").running && !info("each").running && !info("after").running);
    NOT_SAW("send ");
    NOT_SAW("capture 1");

    /* 3: time counts even when nothing interrupts; a call far over is the last one */
    r = folder("slow");
    mod(r, "slow", "mod.on('draw', () => mod.log('slow'));");
    mod(r, "stuck", "mod.on('draw', () => mod.log('stuck'));");
    mod(r, "waits", "mod.on('draw', () => mod.log('waits'));");
    mod(r, "spins", "mod.on('draw', () => { for (;;); });");
    start(r, NULL, "test", "slow stuck waits spins");
    frame(1);
    CHECK(info("slow").running && !info("stuck").running && !info("spins").running);
    CHECK(info("waits").running);
    frame(1);
    CHECK(info("slow").running);
    frame(1);
    CHECK(!info("slow").running && info("waits").running); /* waiting is no strike either */

    /* 4: Esc and F10 are the host's, and a lost window gives the keyboard back */
    r = folder("grab");
    mod(r, "grab", "mod.input.capture(true);\n"
                   "mod.on('key', e => { mod.log('saw', e.key, mod.input.capture(true)); return true; });");
    start(r, NULL, "test", "grab");
    clear();
    CHECK(d1mod_key(67, 1, 0) == 0 && d1mod_key(67, 0, 0) == 0);
    NOT_SAW("saw");
    CHECK(d1mod_key(ESC, 1, 0) == 1);
    SAW("capture 0");
    SAW("saw escape false");
    CHECK(d1mod_key(ESC, 0, 0) == 1 && press(ESC) == 0);
    clear();
    CHECK(press(W) == 0); /* 9: without the keyboard it sees nothing */
    NOT_SAW("saw");
    start(r, NULL, "test", "grab");
    CHECK(d1mod_key(W, 1, 0) == 1);
    clear();
    d1mod_focus(0);
    SAW("capture 0");
    d1mod_focus(1);
    CHECK(d1mod_key(W, 0, 0) == 0); /* forgotten */

    /* 5: joining */
    r = folder("join");
    mod(r, "join", "mod.on('draw', () => { for (let i = 0; i < 50; i++) mod.join('made' + i, '\\u202e\\ud800\\u0000x'); });\n"
                   "mod.on('net', m => { mod.log('r', mod.join(m.session + '\\u0000', m.invitation), mod.join(m.session, 'other'),\n"
                   "  mod.join(m.session, m.invitation), mod.join(m.session, m.invitation)); });");
    start(r, NULL, "test", "join");
    frame(0.1);
    NOT_SAW("join made");
    net("{\"op\":\"join\",\"session\":\"s1\",\"invitation\":\"i1\"}");
    frame(0.1);
    SAW("log join: r false false true false");
    clear();
    net("{\"op\":\"join\",\"session\":\"s2\",\"invitation\":\"i2\"}");
    frame(0.1);
    NOT_SAW("join s2 i2"); /* too soon after the last */
    SAW("You joined a fireteam a moment ago."); /* and said so */

    /* 6: mods.json */
    r = folder("files");
    mod(r, "aa", "");
    start(r, NULL, "test", "");
    put(state, "{ damaged");
    d1mod_set_on("aa", 1);
    char path[700];
    snprintf(path, sizeof path, "%s.damaged", state);
    size_t n;
    char* kept = d1os_read(path, 4096, &n);
    CHECK(kept && !strcmp(kept, "{ damaged"));
    free(kept);
    CHECK(info("aa").running);
    intptr_t lock = d1os_file_lock(state);
    CHECK(lock >= 0);
    clear();
    d1mod_set_on("aa", 0);
    SAW("mods.json is in use");
    CHECK(info("aa").on);
    d1os_file_unlock(lock);
    d1mod_set_on("aa", 0);
    CHECK(!info("aa").on);
    /* the file can't be written: reported, and it holds for this run */
    snprintf(path, sizeof path, "%s.%lu.new", state, (unsigned long)pid());
    make_dir(path);
    clear();
    CHECK(!d1mod_set_on("aa", 1));
    SAW("mods.json could not be saved");
    CHECK(info("aa").on);
    remove_dir(path);
    CHECK(d1mod_set_on("aa", 0));

    /* 8: cut between characters, and names are cleaned */
    char name[200] = "\"a\\u202e\\u3164\\u2800\\u00ad\\udb40\\udc41", want[64] = "a";
    for (int i = 0; i < 30; i++) strcat(name, "\xe3\x81\x82");
    strcat(name, "\"");
    for (int i = 0; i < 20; i++) strcat(want, "\xe3\x81\x82");
    r = folder("names");
    manifest_mod(r, "utf", manifest("utf", "name", name), "");
    start(r, NULL, "test", "utf");
    CHECK(!strcmp(info("utf").name, want));
    /* the notice and the log cut between characters too */
    manifest_mod(r, "utf", manifest("utf", "name", name), "mod.log('ab' + '\\u3042'.repeat(200)); mod.on('draw', () => { throw 1; });");
    start(r, NULL, "test", "");
    clear();
    d1mod_set_on("utf", 1);
    frame(0.1);
    frame(0.1);
    SAW("\xe3\x81\x82\n");
    SAW("\xe3\x81\x82\" stopped working");

    /* a server message of another shape or size is dropped, never an error */
    chat_start();
    net(STATE);
    static char huge[16300];
    int at = snprintf(huge, sizeof huge, "{\"op\":\"line\",\"ch\":\"global\",\"from\":\"Ada\",\"t\":0,\"text\":\"");
    memset(huge + at, 'x', 16000);
    strcpy(huge + at + 16000, "\"}");
    static const char* bad[] = {
        "null", "5", "\"line\"", "[null]", "{}",
        "{\"op\":\"history\",\"lines\":5}",
        "{\"op\":\"history\",\"lines\":[null,1,\"a\",[],{\"text\":5},{\"text\":\"x\",\"from\":{\"toString\":1}}]}",
        "{\"op\":\"line\",\"text\":{\"toString\":1,\"valueOf\":1}}",
        "{\"op\":\"state\",\"you\":5,\"muted\":[null,{\"toString\":1}],\"channels\":7,\"fireteam\":{}}",
        "{\"op\":\"note\",\"kind\":\"refused\",\"text\":{\"toString\":1}}",
        "{\"op\":\"join\",\"session\":{\"toString\":1},\"invitation\":[]}",
        "{\"op\":\"line\",\"ch\":\"toString\",\"from\":\"Ada\",\"text\":\"odd channel\",\"t\":0}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        net(bad[i]);
        frame(0.1);
    }
    net(huge);
    clear();
    line(70, "global", "Ada", "still here");
    frame(0.1);
    CHECK(info("chat").running);
    SAW("Ada: still here|");
    SAW("Ada: odd channel|");
    NOT_SAW("xxxxxxxx");

    /* 7 and 9: in the chat */
    chat_start();
    net(STATE);
    line(1, "global", "Ada", "first");
    line(1, "global", "Ada", "first");
    net("{\"op\":\"line\",\"id\":1,\"ch\":\"global\",\"from\":\"Ada\",\"text\":\"after a restart\",\"t\":9}");
    line(2, "global", "Ada", "wide        [Admin]:        gap\\u3164\\u00ad.");
    char words[600] = "";
    for (int i = 0; i < 40; i++) strcat(words, "word ");
    line(3, "global", "Ada", words);
    frame(0.1);
    clear();
    frame(0.1);
    CHECK(count(" 1332 Ada: first|") == 1);
    SAW("Ada: after a restart|");
    SAW("Ada: wide [Admin]: gap.|");
    SAW(" 1332 Ada: word");
    SAW(" 1350 word word"); /* the second row stands in by one letter's size */
}

int main(int argc, char** argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: mods_test <mods folder> <scratch folder> <native/src/settings.c>\n");
        return 2;
    }
    mods_dir = argv[1];
    make_dir(argv[2]);
    snprintf(scratch, sizeof scratch, "%s", argv[2]);
    snprintf(state, sizeof state, "%s/mods.json", scratch);
    prompt(argv[3]);
    limits();
    sandbox();
    manifests();
    switching();
    documented();
    abilities();
    ability_colours();
    sprint();
    no_sprint_cooldown();
    travels();
    tower_travel();
    buttons();
    the_button_icons();
    chat();
    reviewed();
    d1mod_stop();
    printf("mods_test: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
