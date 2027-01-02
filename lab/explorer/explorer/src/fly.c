/* SPDX-License-Identifier: GPL-2.0-or-later */
/* fly.c - the explorer's own few lines inside the running game (build 56578), called once per simulation tick, just before
 * the game updates its players (the call at 0x74C092). It moves the local player's own Guardian, and only when the explorer's
 * block says so: `fly` (he hovers and follows the stick) or a new number in `go` (one move to `to`). Every handle is looked up
 * again on every tick and checked the way the game checks it; without a Guardian in the world nothing is written.
 *
 * Moving means what the emulator's own "Teleport forward" (This PC's test teleport) does: the unit's transform (+0xC0, +0xE0)
 * and its rigid body (+0x1C0, velocity +0x230) go together.
 *
 *   gcc -O2 -mavx -ffreestanding -fPIC -fno-stack-protector -fcf-protection=none -fno-asynchronous-unwind-tables -mno-red-zone
 *       -fno-math-errno -nostdlib -Wl,-T,fly.ld -o fly.elf fly.c && objcopy -O binary fly.elf fly.bin     (build.sh)
 */
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long long u64; typedef int i32; typedef long long i64;

struct block {
    u64 magic;                 /* 00 "D1EXPLOR" */
    u32 ticks, state;          /* 08 out: ticks seen; 0 nobody in the world, 1 there he is, 2 on a vehicle or carried */
    u32 fly; float step;       /* 10 in: 1 = fly; metres per tick at full stick */
    u32 go, gone;              /* 18 in/out: one move per new number */
    float to[4];               /* 20 in: where to (the feet) */
    float at[4];               /* 30 out: where he is (the feet) */
    float look[4];             /* 40 out: where he looks */
    float keep[4];             /* 50 the place the flight holds */
    u32 kept, unit;            /* 60 whose place that is; 64 out: his unit */
    float forward, left;       /* 68 out: the stick */
    u32 flags; float rise;     /* 70 out: the buttons; 74 in: up (+1) or down (-1) from the keyboard */
    u32 beat, idle;            /* 78 in: the explorer sets it to 1 again and again; 7C ticks since then */
};

#define AT(t, p) (*(t *)(p))
#define NONE 0xFFFFFFFFu
#define QUIET 300u             /* ticks without the explorer (5 s at 60 a second) after which a flight ends by itself */

/* the game's object table: handle -> object, or 0 when the handle is not the one that lives there */
static inline u8 *object(u8 *base, u32 h)
{
    u8 *table = base + 0x26897F0, *entries = AT(u8 *, table + 8), *e, *o;
    if (h == 0 || h == NONE || !entries || AT(u32, table + 0x10) != 32) return 0;
    e = entries + (h & 0x1FFF) * 32;
    o = e - ((u64)(i64)AT(i32, table + 0x28) & AT(u64, e + 8));
    return o && AT(u32, o + 0x24) == h ? o : 0;
}

static inline int sane(const float *v)
{
    for (int i = 0; i < 3; i++) if (!(v[i] > -100000.0f && v[i] < 100000.0f)) return 0;
    return 1;
}

__attribute__((used, noinline, section(".text.tick"))) void tick(struct block *b, u8 *base, u8 *update)
{
    u8 *pool = AT(u8 *, base + 0x273EA80), *player, *unit, *T, *pe, *ents, *bodies, *rb;
    u32 uh, th, peh, flying; i32 idx;
    b->ticks++;
    if (b->beat) { b->beat = 0; b->idle = 0; } else if (b->idle < QUIET) b->idle++;
    if (!pool || !(player = AT(u8 *, pool + 8))) goto nobody;
    uh = AT(u32, player + 0x644);
    if (!(unit = object(base, uh))) goto nobody;
    th = AT(u32, unit + 0x2C);
    if (th == NONE || !(T = AT(u8 *, base + 0x2692228)) || !(bodies = AT(u8 *, base + 0x2647B88))) goto nobody;
    T += (u64)(th & 0x1FFF) * AT(u32, base + 0x2692230);
    peh = AT(u32, bodies + (u64)(th & 0x1FFF) * 4);
    if (!(pe = object(base, peh)) || AT(u32, pe + 0x2C) != th || pe[0x220]) goto nobody;
    ents = AT(u8 *, pe + 0x180); idx = AT(i32, pe + 0x1F0);
    if (!ents || idx < 0 || idx >= AT(i32, pe + 0x188) || !(rb = AT(u8 *, ents + 0x20 + (u64)idx * 0x40))) goto nobody;

    {
        float *here = (float *)(T + 0xC0), *world = (float *)(T + 0xE0), *body = (float *)(rb + 0x1C0), *speed = (float *)(rb + 0x230);
        const float *look = (const float *)(unit + 0x150);
        float dx = here[0] - world[0], dy = here[1] - world[1], dz = here[2] - world[2];
        if (!sane(world) || !sane(body) || !sane(look)) goto nobody;
        b->unit = uh;
        for (int i = 0; i < 3; i++) { b->at[i] = world[i]; b->look[i] = look[i]; }
        b->flags = AT(u32, update + 0x24); b->forward = AT(float, update + 0x40); b->left = AT(float, update + 0x44);
        if (dx * dx + dy * dy + dz * dz > 0.0025f) { b->state = 2; b->kept = 0; return; }   /* he hangs on something else: hands off */
        b->state = 1;
        flying = b->fly == 1 && b->idle < QUIET;
        if (!flying && b->go == b->gone) { b->kept = 0; return; }
        if (b->kept != uh) { for (int i = 0; i < 3; i++) b->keep[i] = world[i]; b->kept = uh; }
        if (b->go != b->gone) {
            if (sane(b->to)) for (int i = 0; i < 3; i++) b->keep[i] = b->to[i];
            b->gone = b->go;
        } else {
            float f = b->forward, l = b->left, up = b->rise, flat = __builtin_sqrtf(look[0] * look[0] + look[1] * look[1]), v[3], n;
            if (!(f > -1.01f && f < 1.01f)) f = 0;
            if (!(l > -1.01f && l < 1.01f)) l = 0;
            if (!(up > -1.01f && up < 1.01f)) up = 0;
            if (b->flags & 0x10) up += 1.0f;                       /* jump */
            if (b->flags & 0x01) up -= 1.0f;                       /* crouch */
            if (flat < 0.001f) flat = 0.001f;
            v[0] = look[0] * f - look[1] / flat * l; v[1] = look[1] * f + look[0] / flat * l; v[2] = look[2] * f + up;
            n = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
            n = n > 1.0f ? 1.0f / __builtin_sqrtf(n) : 1.0f;
            if (b->step >= 0.0f && b->step < 50.0f) for (int i = 0; i < 3; i++) b->keep[i] += v[i] * n * b->step;
        }
        if (sane(b->keep)) for (int i = 0; i < 3; i++) {
            float d = b->keep[i] - world[i];
            here[i] += d; world[i] += d; body[i] += d; speed[i] = 0;
        }
        if (!flying) b->kept = 0;
    }
    return;
nobody:
    b->state = 0; b->kept = 0; b->gone = b->go;
}

/* The entry the game's call lands on: everything the call carries is kept, then the call goes on to where it always went.
 * Two builds: on Windows the explorer writes the three addresses in while the game runs. FIXED (fly-fixed.hex, for Linux) goes in with
 * the game patch at the start: it sits at 0x18D7000, works its base out from there and keeps its block in the free end of the
 * program's data (0x2F6B000; the data ends at 0x2F6A7D0). */
#ifdef FIXED
#define WHERE "  lea entry-0x18D7000(%rip),%rsi\n  lea 0x2F6B000(%rsi),%rdi\n"
#define ONWARD "  jmp entry-0x18D7000+0x914A80\n"
#define SLOTS ""
#else
#define WHERE "  mov the_block(%rip),%rdi\n  mov the_base(%rip),%rsi\n"
#define ONWARD "  jmp *the_next(%rip)\n"
#define SLOTS "  .balign 8\nthe_block: .quad 0x1111111111111111\nthe_base:  .quad 0x2222222222222222\nthe_next:  .quad 0x3333333333333333\n"
#endif
__asm__(
    ".section .text.entry,\"ax\"\n"
    ".globl entry\n"
    "entry:\n"
    "  push %rbp\n  mov %rsp,%rbp\n"
    "  push %rax\n  push %rdi\n  push %rsi\n  push %rdx\n  push %rcx\n  push %r8\n  push %r9\n  push %r10\n  push %r11\n"
    "  sub $0x110,%rsp\n  and $-32,%rsp\n"
    "  vmovups %ymm0,0x00(%rsp)\n  vmovups %ymm1,0x20(%rsp)\n  vmovups %ymm2,0x40(%rsp)\n  vmovups %ymm3,0x60(%rsp)\n"
    "  vmovups %ymm4,0x80(%rsp)\n  vmovups %ymm5,0xa0(%rsp)\n  vmovups %ymm6,0xc0(%rsp)\n  vmovups %ymm7,0xe0(%rsp)\n"
    "  mov %rdi,%rdx\n" WHERE
    "  call tick\n"
    "  vmovups 0x00(%rsp),%ymm0\n  vmovups 0x20(%rsp),%ymm1\n  vmovups 0x40(%rsp),%ymm2\n  vmovups 0x60(%rsp),%ymm3\n"
    "  vmovups 0x80(%rsp),%ymm4\n  vmovups 0xa0(%rsp),%ymm5\n  vmovups 0xc0(%rsp),%ymm6\n  vmovups 0xe0(%rsp),%ymm7\n"
    "  lea -0x48(%rbp),%rsp\n"
    "  pop %r11\n  pop %r10\n  pop %r9\n  pop %r8\n  pop %rcx\n  pop %rdx\n  pop %rsi\n  pop %rdi\n  pop %rax\n  pop %rbp\n"
    ONWARD
    SLOTS
);
