/* SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * modrun <mod folder> <events file> [frames file]
 * Plays a recorded list of events to one mod without a game, and prints what it draws and sends.
 * Text is measured as half the font size per character. See ../../README.md for the events. */
#ifndef _WIN32
#define _DEFAULT_SOURCE
#endif
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d1mod.h"
#include "d1mod_os.h"

#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

/* printed, and kept for "expect" and "absent" */
static char seen[1 << 20];
static size_t seen_n;
static void say(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(seen + seen_n, sizeof seen - seen_n, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= sizeof seen - seen_n) {
        fprintf(stderr, "modrun: too much since the last expect\n");
        exit(2);
    }
    fputs(seen + seen_n, stdout);
    seen_n += (size_t)n;
}

static void rect(void* u, float x, float y, float w, float h, uint32_t rgba, float radius) {
    say("rect %.0f %.0f %.0f %.0f %08x %.0f\n", x, y, w, h, (unsigned)rgba, radius);
}
static void text(void* u, float x, float y, float size, uint32_t rgba, const char* s) {
    say("text %.0f %.0f %.0f %08x \"%s\"\n", x, y, size, (unsigned)rgba, s);
}
static float text_width(void* u, float size, const char* s) {
    int n = 0;
    for (; *s; s++) n += (*s & 0xc0) != 0x80;
    return 0.5f * size * (float)n;
}
static void clip(void* u, float x, float y, float w, float h) {
    if (w > 0) say("clip %.0f %.0f %.0f %.0f\n", x, y, w, h);
}
static void line(void* u, const char* mod, const char* s) {
    say("log %s: %s\n", mod, s);
}
static int send_json(void* u, const char* json, size_t n) {
    say("send %.*s\n", (int)n, json);
    return 1;
}
static void capture(void* u, int on) {
    say("capture %s\n", on ? "on" : "off");
}
static int join(void* u, const char* session, const char* invitation) {
    say("join %s %s\n", session, invitation);
    return 1;
}

static void ability_colour(void* u, int rgb) {
    if (rgb < 0) say("abilities the game's own\n");
    else say("abilities %06x\n", (unsigned)rgb);
}

static void sprint_cooldown(void* u, int on) {
    say("sprint cooldown %s\n", on ? "the game's own" : "none");
}

static void sparrow_wait(void* u, int on) {
    say("the Sparrow's button %s\n", on ? "is held for a second" : "is only pressed");
}

static void damage(void* u, int dealt, int taken) {
    say("damage dealt %d%%, taken %d%%\n", dealt, taken);
}

static int camera(void* u, int ask, float a, float b, float c) {
    static const char* const k_ask[] = {"free", "fly", "panorama", "behind"};
    say("camera %s %.2f %.2f %.2f\n", k_ask[ask], a, b, c);
    return 1;
}

/* a card with FSR 3.1 and 4 on a 1440p screen */
static int picture(void* u, int ask, int value) {
    static int scene = 1080, up = D1MOD_UP_FSR4;
    switch (ask) {
    case D1MOD_PICTURE_SCENE: return scene;
    case D1MOD_PICTURE_OUTPUT: return 1440;
    case D1MOD_PICTURE_UPSCALING: return up;
    case D1MOD_PICTURE_CAN: return value == D1MOD_UP_OFF || value == D1MOD_UP_FSR3 || value == D1MOD_UP_FSR4;
    case D1MOD_PICTURE_USE: up = value; break;
    case D1MOD_PICTURE_DRAW: scene = value ? value : 1080; break;
    }
    say("picture %s %d\n", ask == D1MOD_PICTURE_USE ? "upscaling" : "scene", value);
    return 1;
}

/* "travel 93 !94": in a social space or on patrol, let into 93 and not into 94; "travel": somewhere else.
 * "travelled loading|director|refused|failed|<activity>": what came of what the mod asked for */
static int in_social, state, let_in[32], shut_out[32], n_in, n_out;
static int listed(const int* list, int n, int activity) {
    for (int i = 0; i < n; i++)
        if (list[i] == activity) return 1;
    return 0;
}
static int travel(void* u, int ask, int activity) {
    if (ask == D1MOD_TRAVEL_HERE) return in_social;
    if (ask == D1MOD_TRAVEL_GO) say("travel to %d\n", activity);
    if (ask == D1MOD_TRAVEL_DIRECTOR) say("the Director\n");
    if (ask == D1MOD_TRAVEL_GO || ask == D1MOD_TRAVEL_DIRECTOR) return in_social;
    if (ask == D1MOD_TRAVEL_STATE) return state;
    return listed(let_in, n_in, activity) ? 1 : listed(shut_out, n_out, activity) ? 0 : -1;
}
static void set_travel(char* s) {
    n_in = n_out = 0;
    in_social = s[strspn(s, " ")] != 0;
    for (char* p = strtok(s, " "); p; p = strtok(NULL, " ")) {
        if (*p == '!' && n_out < 32) shut_out[n_out++] = atoi(p + 1);
        else if (*p != '!' && n_in < 32) let_in[n_in++] = atoi(p);
    }
}
static void set_state(const char* s) {
    static const char* const names[] = {"nothing", "loading", "director", "refused", "failed"};
    s += strspn(s, " ");
    state = D1MOD_TRAVEL_TO + atoi(s);
    for (int i = 0; i < 5; i++)
        if (!strcmp(s, names[i])) state = i;
}
static int button_icons(void* u, const char* controller) {
    say("button icons: %s\n", controller ? controller : "the game's own");
    return 1;
}

static int code_of(const char* name) {
    /* the few names a recorded script needs; numbers are SDL scancodes */
    static const struct {
        const char* name;
        int code;
    } keys[] = {{"enter", 40}, {"escape", 41}, {"backspace", 42}, {"tab", 43}, {"space", 44},
                {"home", 74},  {"page_up", 75}, {"delete", 76},   {"end", 77}, {"page_down", 78},
                {"left_alt", 226}, {"right", 79}, {"left", 80},    {"down", 81},     {"up", 82}};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
        if (!strcmp(keys[i].name, name)) return keys[i].code;
    if (name[0] == 'f' && name[1] >= '1' && name[1] <= '9') return 57 + atoi(name + 1); /* F1 to F12 */
    if (name[0] >= 'a' && name[0] <= 'z' && !name[1]) return 4 + name[0] - 'a';
    return atoi(name);
}

/* "body x y z vx vy vz heading", "body": there is no Guardian; "held jump forward": the buttons the player holds */
static float guardian[7];
static int there;
static unsigned buttons;
static const struct { const char* name; int bit; } k_buttons[] = {
    {"aim", D1MOD_AIM}, {"fire", D1MOD_FIRE}, {"sprint", D1MOD_SPRINT}, {"jump", D1MOD_JUMP}, {"crouch", D1MOD_CROUCH}, {"reload", D1MOD_RELOAD},
    {"switch", D1MOD_SWITCH}, {"grenade", D1MOD_GRENADE}, {"melee", D1MOD_MELEE}, {"forward", D1MOD_FORWARD}, {"back", D1MOD_BACK},
    {"left", D1MOD_LEFT}, {"right", D1MOD_RIGHT}};
enum { BUTTONS = sizeof k_buttons / sizeof *k_buttons };
static void set_buttons(const char* s) {
    buttons = 0;
    for (int i = 0; i < BUTTONS; i++)
        if (strstr(s, k_buttons[i].name)) buttons |= 1u << k_buttons[i].bit;
}
static int play(void* u, int ask, float v[8]) {
    static const char* const k_ask[] = {"", "", "", "push", "place", "ammo", "tone", "gravity", "zoom", "tilt", "hud", "hold", "block", "volume"};
    switch (ask) {
    case D1MOD_BODY: memcpy(v, guardian, sizeof guardian); return there;
    case D1MOD_HELD: v[0] = (float)buttons; return 1;
    case D1MOD_CLOCK: v[0] = 21, v[1] = 5, v[2] = 9; return 1;
    case D1MOD_HOLD:
    case D1MOD_BLOCK:
        say("%s", k_ask[ask]);
        for (int i = 0; i < BUTTONS; i++)
            if ((unsigned)v[0] & 1u << k_buttons[i].bit) say(" %s", k_buttons[i].name);
        say("%s\n", v[0] ? "" : " nothing");
        return 1;
    }
    if (ask >= D1MOD_GRAVITY) say("%s %g\n", k_ask[ask], v[0]);
    else say("%s %.1f %.1f %.1f\n", k_ask[ask], v[0], v[1], v[2]);
    return 1;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: modrun <mod folder> <events file>\n");
        return 2;
    }
    char mods[D1OS_PATH], state[D1OS_PATH];
    snprintf(mods, sizeof mods, "%s", argv[1]);
    for (char* p = mods; *p; p++)
        if (*p == '\\') *p = '/';
    size_t n = strlen(mods);
    while (n && mods[n - 1] == '/') mods[--n] = 0;
    char* slash = strrchr(mods, '/');
    const char* id = slash ? slash + 1 : mods;
    char folder[64];
    snprintf(folder, sizeof folder, "%s", id);
    if (slash) *slash = 0;
    else snprintf(mods, sizeof mods, ".");

    const char* tmp = getenv("TMPDIR");
    if (!tmp) tmp = getenv("TEMP");
    snprintf(state, sizeof state, "%s/modrun-%d.json", tmp ? tmp : "/tmp", (int)getpid());
    char json[256];
    int len = snprintf(json, sizeof json, "{\"v\":1,\"on\":{\"%s\":true}}", folder);
    FILE* events = fopen(argv[2], "r");
    if (!events || !d1os_replace(state, json, (size_t)len)) {
        fprintf(stderr, "modrun: can't read %s or write %s\n", argv[2], state);
        return 2;
    }

    D1ModHost host = {NULL, rect, text, text_width, clip, line, send_json, capture, join, ability_colour, sprint_cooldown, travel, button_icons, damage, camera, picture, sparrow_wait, play};
    D1ModGame game = {"orbit", "", "You", 0, ""};
    char where[16] = "orbit", element[8] = "";
    float w = 1920, h = 1080;
    double now = 1;
    int running = d1mod_start(&host, mods, NULL, state, "this-pc");
    D1ModInfo info[64];
    int count = d1mod_list(info, 64);
    int ok = 0;
    for (int i = 0; i < count && i < 64; i++)
        if (!strcmp(info[i].id, folder)) ok = info[i].running;
    if (running < 0 || !ok) {
        fprintf(stderr, "modrun: %s did not start\n", folder);
        d1mod_stop();
        remove(state);
        return 1;
    }

    static char buf[20000];
    int checked = 0, failed = 0;
    while (fgets(buf, sizeof buf, events)) {
        buf[strcspn(buf, "\r\n")] = 0;
        char word[16] = "", a[64] = "", b[16] = "";
        int used = 0;
        sscanf(buf, "%15s %n", word, &used);
        const char* rest = buf + used;
        sscanf(rest, "%63s %15s", a, b);
        if (!word[0] || word[0] == '#') continue;
        int wanted = !strcmp(word, "expect");
        if (wanted || !strcmp(word, "absent")) { /* in what was printed since the last such lines */
            if ((strstr(seen, rest) != NULL) != wanted) {
                fprintf(stderr, "modrun: %s: %s \"%s\" in:\n%s", folder, wanted ? "no" : "there is", rest, seen);
                failed = 1;
            }
            checked = 1;
            continue;
        }
        if (checked) seen[seen_n = 0] = checked = 0;
        if (!strcmp(word, "at")) {
            now = atof(a);
        } else if (!strcmp(word, "where")) {
            snprintf(where, sizeof where, "%s", a);
            game.where = where;
            game.in_menu = !strcmp(b, "menu");
        } else if (!strcmp(word, "body")) {
            memset(guardian, 0, sizeof guardian);
            float* g = guardian;
            there = sscanf(rest, "%f %f %f %f %f %f %f", g, g + 1, g + 2, g + 3, g + 4, g + 5, g + 6) >= 3;
        } else if (!strcmp(word, "held")) {
            set_buttons(rest);
        } else if (!strcmp(word, "set")) {
            if (!d1mod_set_setting(folder, a, rest + strlen(a) + strspn(rest + strlen(a), " "))) {
                fprintf(stderr, "modrun: %s: can't set %s\n", folder, rest);
                failed = 1;
            }
        } else if (!strcmp(word, "off")) {
            d1mod_set_on(folder, 0);
        } else if (!strcmp(word, "element")) {
            snprintf(element, sizeof element, "%.7s", a);
            game.element = element;
        } else if (!strcmp(word, "travel")) {
            set_travel(buf + used);
        } else if (!strcmp(word, "travelled")) {
            set_state(buf + used);
        } else if (!strcmp(word, "connect") || !strcmp(word, "disconnect")) {
            d1mod_net_state(word[0] == 'c');
        } else if (!strcmp(word, "net")) {
            d1mod_net(rest, strlen(rest));
        } else if (!strcmp(word, "key")) {
            int held = !strcmp(b, "shift") ? D1MOD_SHIFT : !strcmp(b, "ctrl") ? D1MOD_CTRL : !strcmp(b, "alt") ? D1MOD_ALT : 0;
            int code = code_of(a);
            if (strcmp(b, "up"))
                say("key %s down: %s\n", a, d1mod_key(code, 1, held) ? "consumed" : "to the game");
            if (strcmp(b, "down"))
                say("key %s up: %s\n", a, d1mod_key(code, 0, held) ? "consumed" : "to the game");
        } else if (!strcmp(word, "text")) {
            d1mod_text(rest);
        } else if (!strcmp(word, "wheel")) {
            d1mod_wheel((float)atof(a));
        } else if (!strcmp(word, "frame")) {
            if (a[0] && b[0]) w = (float)atof(a), h = (float)atof(b);
            say("frame at %.2f\n", now);
            d1mod_frame(w, h, h / 1080, now, &game);
            continue;
        } else {
            fprintf(stderr, "modrun: unknown line: %s\n", buf);
        }
        /* anything that arrived is handled by the next frame; take it without drawing */
        d1mod_frame(0, 0, h / 1080, now, &game);
    }
    fclose(events);
    for (int i = 0; i < d1mod_list(info, 64) && i < 64; i++)
        if (!strcmp(info[i].id, folder) && info[i].on && !info[i].running) {
            fprintf(stderr, "modrun: %s stopped by itself\n", folder);
            failed = 1;
        }
    d1mod_stop();
    remove(state);
    return failed;
}
