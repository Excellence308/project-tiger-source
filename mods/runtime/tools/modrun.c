/* SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * modrun <mod folder> <events file> [frames file]
 * Plays a recorded list of events to one mod without a game, and prints what it draws and sends.
 * Text is measured as half the font size per character. See ../../README.md for the events. */
#ifndef _WIN32
#define _DEFAULT_SOURCE
#endif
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

static void rect(void* u, float x, float y, float w, float h, uint32_t rgba, float radius) {
    printf("rect %.0f %.0f %.0f %.0f %08x %.0f\n", x, y, w, h, (unsigned)rgba, radius);
}
static void text(void* u, float x, float y, float size, uint32_t rgba, const char* s) {
    printf("text %.0f %.0f %.0f %08x \"%s\"\n", x, y, size, (unsigned)rgba, s);
}
static float text_width(void* u, float size, const char* s) {
    int n = 0;
    for (; *s; s++) n += (*s & 0xc0) != 0x80;
    return 0.5f * size * (float)n;
}
static void clip(void* u, float x, float y, float w, float h) {
    if (w > 0) printf("clip %.0f %.0f %.0f %.0f\n", x, y, w, h);
}
static void line(void* u, const char* mod, const char* s) {
    printf("log %s: %s\n", mod, s);
}
static int send_json(void* u, const char* json, size_t n) {
    printf("send %.*s\n", (int)n, json);
    return 1;
}
static void capture(void* u, int on) {
    printf("capture %s\n", on ? "on" : "off");
}
static int join(void* u, const char* session, const char* invitation) {
    printf("join %s %s\n", session, invitation);
    return 1;
}

static void ability_colour(void* u, int rgb) {
    if (rgb < 0) printf("abilities the game's own\n");
    else printf("abilities %06x\n", (unsigned)rgb);
}

static void sprint_cooldown(void* u, int on) {
    printf("sprint cooldown %s\n", on ? "the game's own" : "none");
}

/* "travel 93 !94": in a social space, let into 93 and not into 94; "travel": not in one */
static int in_social, let_in[32], shut_out[32], n_in, n_out;
static int listed(const int* list, int n, int activity) {
    for (int i = 0; i < n; i++)
        if (list[i] == activity) return 1;
    return 0;
}
static int travel(void* u, int ask, int activity) {
    if (ask == D1MOD_TRAVEL_HERE) return in_social;
    if (ask == D1MOD_TRAVEL_GO) printf("travel to %d\n", activity);
    if (ask == D1MOD_TRAVEL_GO) return in_social;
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
static int button_icons(void* u, const char* controller) {
    printf("button icons: %s\n", controller ? controller : "the game's own");
    return 1;
}

static int code_of(const char* name) {
    /* the few names a recorded script needs; numbers are SDL scancodes */
    static const struct {
        const char* name;
        int code;
    } keys[] = {{"enter", 40}, {"escape", 41}, {"backspace", 42}, {"tab", 43}, {"space", 44},
                {"home", 74},  {"page_up", 75}, {"delete", 76},   {"end", 77}, {"page_down", 78},
                {"right", 79}, {"left", 80},    {"down", 81},     {"up", 82}};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
        if (!strcmp(keys[i].name, name)) return keys[i].code;
    if (name[0] >= 'a' && name[0] <= 'z' && !name[1]) return 4 + name[0] - 'a';
    return atoi(name);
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

    D1ModHost host = {NULL, rect, text, text_width, clip, line, send_json, capture, join, ability_colour, sprint_cooldown, travel, button_icons};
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
    while (fgets(buf, sizeof buf, events)) {
        buf[strcspn(buf, "\r\n")] = 0;
        char word[16] = "", a[64] = "", b[16] = "";
        int used = 0;
        sscanf(buf, "%15s %n", word, &used);
        const char* rest = buf + used;
        sscanf(rest, "%63s %15s", a, b);
        if (!word[0] || word[0] == '#') continue;
        if (!strcmp(word, "at")) {
            now = atof(a);
        } else if (!strcmp(word, "where")) {
            snprintf(where, sizeof where, "%s", a);
            game.where = where;
            game.in_menu = !strcmp(b, "menu");
        } else if (!strcmp(word, "element")) {
            snprintf(element, sizeof element, "%.7s", a);
            game.element = element;
        } else if (!strcmp(word, "travel")) {
            set_travel(buf + used);
        } else if (!strcmp(word, "connect") || !strcmp(word, "disconnect")) {
            d1mod_net_state(word[0] == 'c');
        } else if (!strcmp(word, "net")) {
            d1mod_net(rest, strlen(rest));
        } else if (!strcmp(word, "key")) {
            int held = !strcmp(b, "shift") ? D1MOD_SHIFT : !strcmp(b, "ctrl") ? D1MOD_CTRL : !strcmp(b, "alt") ? D1MOD_ALT : 0;
            int code = code_of(a);
            if (strcmp(b, "up"))
                printf("key %s down: %s\n", a, d1mod_key(code, 1, held) ? "consumed" : "to the game");
            if (strcmp(b, "down"))
                printf("key %s up: %s\n", a, d1mod_key(code, 0, held) ? "consumed" : "to the game");
        } else if (!strcmp(word, "text")) {
            d1mod_text(rest);
        } else if (!strcmp(word, "wheel")) {
            d1mod_wheel((float)atof(a));
        } else if (!strcmp(word, "frame")) {
            if (a[0] && b[0]) w = (float)atof(a), h = (float)atof(b);
            printf("frame at %.2f\n", now);
            d1mod_frame(w, h, h / 1080, now, &game);
            continue;
        } else {
            fprintf(stderr, "modrun: unknown line: %s\n", buf);
        }
        /* anything that arrived is handled by the next frame; take it without drawing */
        d1mod_frame(0, 0, h / 1080, now, &game);
    }
    fclose(events);
    d1mod_stop();
    remove(state);
    return 0;
}
