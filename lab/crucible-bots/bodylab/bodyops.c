/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What the bots' tools change in a body, run by the game itself between two frames (bodyops.py puts it there).
 *
 * The game packs its memory while it runs: a block of rigid bodies or a unit can be somewhere else a moment later, and its
 * old place holds the next block. Written from outside, a position worked out a tenth of a millisecond before can end up
 * in another body (a body with no type was taken out of the world at the Labyrinth's exit, 0xCAC832, and the
 * game ended). Here everything is looked up and written in one go on the thread that owns it.
 *
 * Build 56578. gcc -O2 -fPIC -ffreestanding -fno-stack-protector -mno-red-zone -fcf-protection=none -c bodyops.c
 */
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int i32;

#define PLAYER_POOL 0x273EA80
#define OBJECT_TABLE 0x26897F0
#define TRANSFORM_BASE 0x2692228
#define TRANSFORM_STRIDE 0x2692230
#define BODY_HANDLES 0x2647B88
#define PLAYER_STRIDE 0x2AF0

#define AT(t, a) (*(volatile t *)(u64)(a))

enum { PUT = 1, SHIFT = 2, SPEED_Z = 3, RESERVE = 4, MAGAZINE = 5 };
enum { SLOTS = 80, FIRST = 0x100 };

struct slot {            /* 32 bytes */
    u32 state;           /* 0 free, 1 to do, 2 done, 3 not done (why) */
    u32 what, player;
    i32 why;
    float v[3];
    u32 gun;             /* only while this one is in its hands (0: whichever is) */
};

static u64 object(u64 base, u32 h)
{
    u64 t = base + OBJECT_TABLE, entries = AT(u64, t + 8), e, o;
    if (!h || h == ~0u || AT(u32, t + 0x10) != 32 || !entries)
        return 0;
    e = entries + (u64)(h & 0x1FFF) * 32;
    o = e - ((u64)(long long)AT(i32, t + 0x28) & AT(u64, e + 8));
    return o && AT(u32, o + 0x24) == h ? o : 0;
}

static void add(u64 a, const float *d)
{
    int k;
    for (k = 0; k < 3; k++)
        AT(float, a + 4 * k) = AT(float, a + 4 * k) + d[k];
}

static i32 run(u64 base, struct slot *s)
{
    u64 pool = AT(u64, base + PLAYER_POOL), data = pool ? AT(u64, pool + 8) : 0, unit, pe, ents, rb, T;
    u32 h, th, ph;
    i32 k;
    float d[3];

    if (!data || s->player > 15)
        return 1;
    h = AT(u32, data + (u64)s->player * PLAYER_STRIDE + 0x644);
    unit = object(base, h);
    if (!unit)
        return 2;                                   /* no body */
    if (s->what == RESERVE || s->what == MAGAZINE) {
        u32 g = AT(u32, unit + 0x83C);
        u64 w = object(base, g), a;
        i32 have;
        if (!w)
            return 3;
        if (s->gun && s->gun != g)
            return 11;                              /* it changed guns in the meantime */
        a = w + (s->what == RESERVE ? 0x2490 : 0x2494);
        have = AT(i32, a);
        if (have < 0 || have >= (i32)s->v[0])
            return 4;
        AT(i32, a) = (i32)s->v[1];
        return 0;
    }
    th = AT(u32, unit + 0x2C);
    if (th == ~0u || !AT(u64, base + TRANSFORM_BASE) || !AT(u64, base + BODY_HANDLES))
        return 5;
    T = AT(u64, base + TRANSFORM_BASE) + (u64)(th & 0x1FFF) * AT(u32, base + TRANSFORM_STRIDE);
    ph = AT(u32, AT(u64, base + BODY_HANDLES) + 4 * (u64)(th & 0x1FFF));
    pe = object(base, ph);
    if (!pe || AT(u32, pe + 0x2C) != th)
        return 6;
    if (AT(u8, pe + 0x220))
        return 7;                                   /* taken out of the world for now */
    k = AT(i32, pe + 0x1F0);
    ents = AT(u64, pe + 0x180);
    if (!ents || k < 0 || k >= AT(i32, pe + 0x188))
        return 8;
    rb = AT(u64, ents + 0x20 + (u64)k * 0x40);
    if (!rb || !AT(u64, rb) || !AT(u64, rb + 0x10))
        return 9;                                   /* no type, or in no world */
    if (s->what == SPEED_Z) {
        AT(float, rb + 0x238) = s->v[0];
        return 0;
    }
    if (s->what != PUT && s->what != SHIFT)
        return 10;
    for (k = 0; k < 3; k++)
        d[k] = s->what == PUT ? s->v[k] - AT(float, rb + 0x1C0 + 4 * k) : s->v[k];
    add(rb + 0x1C0, d);
    add(T + 0xC0, d);
    add(T + 0xE0, d);
    if (s->what == PUT)
        for (k = 0; k < 3; k++)
            AT(u32, rb + 0x230 + 4 * k) = 0;
    return 0;
}

/* (0, the page with the slots, the game's base) -> how many were done */
int bodyops(int zero, u8 *page, u32 base)
{
    struct slot *s = (struct slot *)(page + FIRST);
    int n, done = 0;
    (void)zero;
    AT(u64, page + 0x30) = (u64)__builtin_frame_address(0);    /* where this thread's stack is (crashcatch.py) */
    for (n = 0; n < SLOTS; n++)
        if (s[n].state == 1) {
            s[n].why = run(base, &s[n]);
            s[n].state = s[n].why ? 3 : 2;
            done++;
        }
    return done;
}
