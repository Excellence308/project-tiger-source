// SPDX-License-Identifier: GPL-2.0-or-later
#include <assert.h>
#include <stdio.h>

#include "../src/d1rules.h"

// The engine's clock frame update (0x591710) on a PC that can draw fps frames a second under the pacing's limit: the
// accumulator ticks at the cadence table's rate (the limit), two ticks a frame at most; with the override byte set it is
// one tick, whatever the accumulator holds. Elapsed time is ticks x the clock's tick length.
typedef struct { double real, game, rem; unsigned clock, changes, top, steps[3]; int override; D1Follow f; } Sim;
static unsigned engine(Sim* s, unsigned limit, double dt) {
    double sum = s->rem + dt * limit * 1000.0 / 1001.0;
    unsigned n = (unsigned)(sum + 1e-6);
    if (n > 2) n = 2;  // capped: the remainder stays as it was
    else s->rem = sum - n;
    if (s->override) n = 1;
    s->game += (double)n / s->clock;
    s->real += dt;
    return n;
}
static void run(Sim* s, unsigned limit, double seconds, double fps, double to, double jitter) {
    double start = s->real, cap = limit * 1000.0 / 1001.0;
    for (unsigned i = 0; s->real - start < seconds; i++) {
        double can = fps + (to - fps) * (s->real - start) / seconds;
        double dt = 1.0 / (can < cap ? can : cap) * (1 + (i & 1 ? jitter : -jitter));
        unsigned want = d1_follow_frame(&s->f, limit, s->clock, dt);
        s->changes += want != s->clock;
        s->clock = want;
        s->override = want < limit;  // follow_frame's rule
        if (want > s->top) s->top = want;
        unsigned n = engine(s, limit, dt);
        s->steps[n]++;
    }
}
static void settle(Sim* s) { s->changes = s->top = 0, memset(s->steps, 0, sizeof s->steps), s->real = s->game = 0; }
static void report(const char* name, const Sim* s, double within) {
    printf("  %-18s clock %3u, frames with 0/1/2 steps %u/%u/%u, game - real %+.3f s in %.0f s, %u changes\n", name, s->clock,
           s->steps[0], s->steps[1], s->steps[2], s->game - s->real, s->real, s->changes);
    assert(fabs(s->game - s->real) <= within + 0.0011 * s->real);  // the engine's own 1000/1001
}
static void follow(void) {
    // a shorter tick alone, the accumulator left at the limit, runs 1.33x fast at 45: the model has to say so
    Sim w = {.clock = 45};
    for (int i = 0; i < 450; i++) engine(&w, 60, 1.0 / 45);
    assert(fabs(w.game / w.real - 4.0 / 3) < 0.01);

    Sim a = {.clock = 60};  // holds its limit, frame times 25% uneven: never a change, never the override
    run(&a, 60, 60, 60, 60, 0.25);
    report("60 at 60", &a, 0.05);
    assert(a.clock == 60 && !a.changes && !a.override);

    Sim b = {.clock = 60};
    run(&b, 60, 5, 45, 45, 0);
    assert(b.clock == 45 && b.override);
    settle(&b);
    run(&b, 60, 30, 45, 45, 0.25);
    report("45 at 60, uneven", &b, 0.1);
    assert(!b.changes && !b.steps[0] && !b.steps[2]);
    settle(&b);
    run(&b, 60, 5, 60, 60, 0);  // and back: to the limit, never above
    report("45 then 60", &b, 0.15);
    assert(b.clock == 60 && b.top == 60 && !b.override);

    Sim c = {.clock = 144};
    run(&c, 144, 5, 120, 120, 0);
    settle(&c);
    run(&c, 144, 30, 120, 120, 0);
    report("120 at 144", &c, 0.05);
    assert(c.clock == 120 && !c.changes && !c.steps[0] && !c.steps[2]);

    for (int ms = 40; ms <= 200; ms += 160) {  // one long frame
        Sim d = {.clock = 60};
        run(&d, 60, 5, 60, 60, 0);
        run(&d, 60, ms / 1000.0, 1000.0 / ms, 1000.0 / ms, 0);
        run(&d, 60, 5, 60, 60, 0);
        report(ms == 40 ? "40 ms hitch" : "200 ms hitch", &d, 0.2);
        assert(d.clock == 60 && !d.changes);
    }

    Sim e = {.clock = 60};
    run(&e, 60, 30, 60, 35, 0);
    assert(e.clock >= 35 && e.clock <= 37);
    run(&e, 60, 30, 35, 60, 0);
    run(&e, 60, 5, 60, 60, 0);
    report("60-35-60 ramp", &e, 1.0);
    assert(e.clock == 60 && e.top == 60 && !e.override);

    Sim j = {.clock = 60};  // sudden drop and recovery
    run(&j, 60, 5, 30, 30, 0);
    report("60 to 30 at once", &j, 0.5);
    assert(j.clock == 30);
    settle(&j);
    run(&j, 60, 5, 60, 60, 0);
    report("30 to 60 at once", &j, 0.35);
    assert(j.clock == 60);

    Sim h = {.clock = 60};
    run(&h, 60, 5, 20, 20, 0);
    settle(&h);
    run(&h, 60, 30, 20, 20, 0);
    report("20 at 60", &h, 10.1);  // this far only: d1rate.c hands over to 30 (rate_pacer_test)
    assert(h.clock == 30 && fabs(h.game / h.real - 20.0 / 30) < 0.01);

    // the frame rate never stands still: over any 3 s the game keeps real time
    static const double levels[] = {110, 75, 130, 90, 62, 105, 80, 138, 70, 97};
    Sim m = {.clock = 144};
    run(&m, 144, 5, 110, 110, 0);
    settle(&m);
    double worst = 0, fps = 110;
    for (int i = 0; i < 60; i++) {
        double real = m.real, game = m.game, to = levels[i % 10];
        run(&m, 144, 1, fps, to, 0.1);
        run(&m, 144, 2, to, to, 0.1);
        worst = fmax(worst, fabs((m.game - game) / (m.real - real) - 1));
        fps = to;
    }
    report("62 to 138 at 144", &m, 0.1);
    printf("  %-18s at most %.1f %% off over 3 s\n", "", worst * 100);
    assert(worst < 0.06);

    // a new limit starts the window over: nothing drawn under the old one counts
    D1Follow f = {0};
    for (int i = 0; i < 60; i++) d1_follow_frame(&f, 60, 60, 1.0 / 60);
    assert(d1_follow_frame(&f, 120, 120, 1.0 / 60) == 120 && f.n == 0);
}

int main(void) {
    assert(d1_teleport_allowed("1"));
    assert(!d1_teleport_allowed(NULL) && !d1_teleport_allowed("") && !d1_teleport_allowed("0"));

    // the servers a mod is told: This PC only when the launcher says so
    assert(!strcmp(d1_mods_server(NULL, "this-pc"), "this-pc") && !strcmp(d1_mods_server("", "this-pc"), "this-pc"));
    static const char* const ours[] = {NULL, "", "ours", "This PC", "test"};
    for (unsigned i = 0; i < sizeof ours / sizeof *ours; i++) assert(!strcmp(d1_mods_server(NULL, ours[i]), "our"));
    assert(!strcmp(d1_mods_server("our", "this-pc"), "our") && !strcmp(d1_mods_server("this-pc", NULL), "this-pc"));
    assert(d1_language("0") == 0 && d1_language("2") == 2 && d1_language("5") == 5 && d1_language("17") == 17);
    assert(d1_language(NULL) == 1 && d1_language("") == 1 && d1_language("6") == 1 && d1_language("17x") == 1);
    // cloth: the tick above 30, the game's own step at 30 and below (or with no clock yet)
    float stock = 1.0f / 30.0f;
    assert(d1_cloth_step(stock, 1.0f / 60.0f) == 1.0f / 60.0f);
    assert(d1_cloth_step(stock, 1.0f / 20.0f) == stock && d1_cloth_step(stock, 0.0f) == stock);
    assert(d1_spinner_phase(2.0) == 60.0f);
    // two frames at 60 decay as far as one at 30
    float k = 0.2f, a = d1_cursor_alpha(k, 1.0f / 60.0f);
    assert(fabsf((1 - a) * (1 - a) - (1 - k)) < 1e-5f && fabsf(d1_cursor_alpha(k, 1.0f / 30.0f) - k) < 1e-5f);
    assert(d1_cursor_alpha(k, 0.0f) == k && d1_cursor_alpha(1.0f, 0.02f) == 1.0f);
    assert(d1_rumble_scale(0) == 0 && d1_rumble_scale(128) == 0x8080 && d1_rumble_scale(255) == 0xFFFF);
    assert(d1_is_link_read((const unsigned char[]){0x48, 0x8B, 0x00, 0x90}) && d1_is_link_read((const unsigned char[]){0x48, 0x8B, 0x40, 0x08}));
    assert(!d1_is_link_read((const unsigned char[]){0x48, 0x8B, 0x40, 0x10}) && !d1_is_link_read((const unsigned char[]){0x8B, 0x00, 0x90, 0x90}));
    assert(d1_ammo_kind(716) == 0 && d1_ammo_kind(718) == 1 && d1_ammo_kind(714) == 2 && d1_ammo_kind(715) == -1);

    // launcher 60, F10 120, launcher 90, launcher 60: each new value wins, an unchanged one keeps F10's
    assert(d1_env_value("60", "", 0, -1, -1, 60, 0) == 60);             // a fresh settings.ini
    assert(d1_env_value("60", "60", 1, 120, -1, 60, 60) == 120);        // F10's stays
    assert(d1_env_value("90", "60", 1, 120, -1, 90, 60) == 90);
    assert(d1_env_value("60", "90", 1, 90, -1, 60, 90) == 60);
    assert(d1_env_value("60", "", 1, 144, -1, 60, 0) == 144);           // an earlier build's file: kept
    assert(d1_env_value("-", "1", 1, 2, 0, 0, 2) == 0);                 // switched off in the launcher
    assert(d1_env_value("-", "1", 1, 1, 0, 0, 2) == 1);                 // unless F10 chose something else
    setvbuf(stdout, NULL, _IONBF, 0);
    follow();
    puts("rules_test: ok");
    return 0;
}
