// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: SPIR-V module builder.
#include "spirv.h"

#include <stdlib.h>
#include <string.h>

static void push(SpvWords* s, uint32_t w) {
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 256;
        s->w = realloc(s->w, s->cap * 4);
    }
    s->w[s->n++] = w;
}

void spv_emit(SpvWords* s, uint32_t op, const uint32_t* operands, int n) {
    push(s, ((uint32_t)(n + 1) << 16) | op);
    for (int i = 0; i < n; i++) push(s, operands[i]);
}
void spv_emit0(SpvWords* s, uint32_t op) { push(s, (1u << 16) | op); }

void spv_string_op(SpvWords* s, uint32_t op, const uint32_t* pre, int npre, const char* str,
                   const uint32_t* post, int npost) {
    size_t len = strlen(str), sw = len / 4 + 1;
    push(s, ((uint32_t)(1 + npre + sw + npost) << 16) | op);
    for (int i = 0; i < npre; i++) push(s, pre[i]);
    for (size_t i = 0; i < sw; i++) {
        uint32_t w = 0;
        for (int b = 0; b < 4; b++) {
            size_t k = i * 4 + b;
            if (k < len) w |= (uint32_t)(uint8_t)str[k] << (b * 8);
        }
        push(s, w);
    }
    for (int i = 0; i < npost; i++) push(s, post[i]);
}

SpvId spv_id(Spv* m) { return m->next_id++; }

void spv_name(Spv* m, SpvId id, const char* name) {
    spv_string_op(&m->names, SpvOpName, &id, 1, name, NULL, 0);
}

void spv_init(Spv* m) {
    memset(m, 0, sizeof *m);
    m->next_id = 1;
    m->glsl = spv_id(m);
    spv_string_op(&m->imports, SpvOpExtInstImport, &m->glsl, 1, "GLSL.std.450", NULL, 0);
}

void spv_free(Spv* m) {
    SpvWords* all[] = {&m->caps, &m->exts, &m->imports, &m->memmodel, &m->entries, &m->modes,
                       &m->names, &m->decos, &m->globals, &m->funcs};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) free(all[i]->w);
    free(m->cache);
    memset(m, 0, sizeof *m);
}

uint32_t* spv_finish(Spv* m, size_t* nwords) {
    SpvWords* all[] = {&m->caps, &m->exts, &m->imports, &m->memmodel, &m->entries, &m->modes,
                       &m->names, &m->decos, &m->globals, &m->funcs};
    size_t total = 5;
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) total += all[i]->n;
    uint32_t* out = malloc(total * 4);
    out[0] = 0x07230203;
    out[1] = 0x00010500; // SPIR-V 1.5 (Vulkan 1.2)
    out[2] = 0x00D1D100; // generator: d1native
    out[3] = m->next_id;
    out[4] = 0;
    size_t k = 5;
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        if (!all[i]->n) continue; // empty sections have no backing storage
        memcpy(out + k, all[i]->w, all[i]->n * 4);
        k += all[i]->n;
    }
    *nwords = total;
    return out;
}

static uint32_t cache_hash(const uint32_t* key, int nkey) {
    uint32_t h = 2166136261u ^ (uint32_t)nkey;
    for (int i = 0; i < nkey; i++) {
        h ^= key[i];
        h *= 16777619u;
    }
    h ^= h >> 16;
    return h;
}

static void cache_grow(Spv* m) {
    size_t ncap = m->cache_cap ? m->cache_cap * 2 : 256;
    SpvCacheEntry* nt = calloc(ncap, sizeof *nt);
    if (!nt) return;
    size_t mask = ncap - 1;
    for (size_t i = 0; i < m->cache_cap; i++) {
        if (!m->cache[i].id) continue;
        size_t slot = m->cache[i].hash & mask;
        while (nt[slot].id) slot = (slot + 1) & mask;
        nt[slot] = m->cache[i];
    }
    free(m->cache);
    m->cache = nt;
    m->cache_cap = ncap;
}

// cache keyed by the defining instruction's opcode and operands (minus the result id)
static SpvId cached(Spv* m, uint32_t op, const uint32_t* ops, int n, int result_first) {
    uint32_t key[8] = {op};
    int kn = n < 7 ? n : 7;
    for (int i = 0; i < kn; i++) key[i + 1] = ops[i];
    int nkey = kn + 1;
    uint32_t h = cache_hash(key, nkey);
    if (m->cache_cap) {
        size_t mask = m->cache_cap - 1;
        size_t slot = h & mask;
        while (m->cache[slot].id) {
            if (m->cache[slot].hash == h && m->cache[slot].nkey == nkey &&
                !memcmp(m->cache[slot].key, key, (size_t)nkey * 4))
                return m->cache[slot].id;
            slot = (slot + 1) & mask;
        }
    }
    SpvId id = spv_id(m);
    uint32_t w[10];
    int k = 0;
    if (result_first) { w[k++] = id; for (int i = 0; i < n; i++) w[k++] = ops[i]; }
    else { w[k++] = ops[0]; w[k++] = id; for (int i = 1; i < n; i++) w[k++] = ops[i]; }
    spv_emit(&m->globals, op, w, k);
    if ((m->cache_n + 1) * 10 >= m->cache_cap * 7) cache_grow(m);
    if (m->cache_cap) {
        size_t mask = m->cache_cap - 1;
        size_t slot = h & mask;
        while (m->cache[slot].id) slot = (slot + 1) & mask;
        memcpy(m->cache[slot].key, key, sizeof key);
        m->cache[slot].hash = h;
        m->cache[slot].nkey = nkey;
        m->cache[slot].id = id;
        m->cache_n++;
    }
    return id;
}

SpvId spv_void(Spv* m) { return cached(m, SpvOpTypeVoid, NULL, 0, 1); }
SpvId spv_bool(Spv* m) { return cached(m, SpvOpTypeBool, NULL, 0, 1); }
SpvId spv_uint(Spv* m, int bits) { return cached(m, SpvOpTypeInt, (uint32_t[]){bits, 0}, 2, 1); }
SpvId spv_int(Spv* m, int bits) { return cached(m, SpvOpTypeInt, (uint32_t[]){bits, 1}, 2, 1); }
SpvId spv_float(Spv* m, int bits) { return cached(m, SpvOpTypeFloat, (uint32_t[]){bits}, 1, 1); }
SpvId spv_vec(Spv* m, SpvId c, int n) { return cached(m, SpvOpTypeVector, (uint32_t[]){c, n}, 2, 1); }
SpvId spv_ptr(Spv* m, uint32_t sc, SpvId t) { return cached(m, SpvOpTypePointer, (uint32_t[]){sc, t}, 2, 1); }
SpvId spv_func_type0(Spv* m, SpvId ret) { return cached(m, SpvOpTypeFunction, (uint32_t[]){ret}, 1, 1); }
SpvId spv_func_type1(Spv* m, SpvId ret, SpvId p0) {
    return cached(m, SpvOpTypeFunction, (uint32_t[]){ret, p0}, 2, 1);
}
SpvId spv_array(Spv* m, SpvId e, uint32_t len) {
    return cached(m, SpvOpTypeArray, (uint32_t[]){e, spv_const_u32(m, len)}, 2, 1);
}
SpvId spv_runtime_array(Spv* m, SpvId e) { return cached(m, SpvOpTypeRuntimeArray, (uint32_t[]){e}, 1, 1); }

SpvId spv_const_u32(Spv* m, uint32_t v) { return cached(m, SpvOpConstant, (uint32_t[]){spv_uint(m, 32), v}, 2, 0); }
SpvId spv_const_i32(Spv* m, int32_t v) { return cached(m, SpvOpConstant, (uint32_t[]){spv_int(m, 32), (uint32_t)v}, 2, 0); }
SpvId spv_const_f32_bits(Spv* m, uint32_t bits) {
    return cached(m, SpvOpConstant, (uint32_t[]){spv_float(m, 32), bits}, 2, 0);
}
SpvId spv_const_f32(Spv* m, float v) {
    uint32_t b;
    memcpy(&b, &v, 4);
    return spv_const_f32_bits(m, b);
}
SpvId spv_const_u64(Spv* m, uint64_t v) {
    return cached(m, SpvOpConstant, (uint32_t[]){spv_uint(m, 64), (uint32_t)v, (uint32_t)(v >> 32)}, 3, 0);
}
SpvId spv_const_bool(Spv* m, int v) {
    return cached(m, v ? SpvOpConstantTrue : SpvOpConstantFalse, (uint32_t[]){spv_bool(m)}, 1, 0);
}
SpvId spv_const_composite(Spv* m, SpvId type, const SpvId* parts, int n) {
    uint32_t ops[5] = {type};
    for (int i = 0; i < n && i < 4; i++) ops[i + 1] = parts[i];
    return cached(m, SpvOpConstantComposite, ops, n + 1, 0);
}

SpvId spv_type(Spv* m, uint32_t op, const uint32_t* ops, int n) { return cached(m, op, ops, n, 1); }

SpvId spv_subgroup_ballot(Spv* m, SpvWords* sec, SpvId v4u_type, SpvId scope_id, SpvId pred) {
    SpvId id = spv_id(m);
    SPV_OP(sec, SpvOpGroupNonUniformBallot, v4u_type, id, scope_id, pred);
    return id;
}

SpvId spv_subgroup_broadcast_first(Spv* m, SpvWords* sec, SpvId type, SpvId scope_id, SpvId val) {
    SpvId id = spv_id(m);
    SPV_OP(sec, SpvOpGroupNonUniformBroadcastFirst, type, id, scope_id, val);
    return id;
}

SpvId spv_subgroup_shuffle(Spv* m, SpvWords* sec, SpvId type, SpvId scope_id, SpvId val, SpvId lane) {
    SpvId id = spv_id(m);
    SPV_OP(sec, SpvOpGroupNonUniformShuffle, type, id, scope_id, val, lane);
    return id;
}

SpvId spv_subgroup_ballot_bit_count(Spv* m, SpvWords* sec, SpvId u32_type, SpvId scope_id,
                                    uint32_t group_op, SpvId ballot_v4u) {
    SpvId id = spv_id(m);
    SPV_OP(sec, SpvOpGroupNonUniformBallotBitCount, u32_type, id, scope_id, group_op, ballot_v4u);
    return id;
}

SpvId spv_subgroup_quad_swap(Spv* m, SpvWords* sec, SpvId type, SpvId scope_id, SpvId val, SpvId dir_id) {
    SpvId id = spv_id(m);
    SPV_OP(sec, SpvOpGroupNonUniformQuadSwap, type, id, scope_id, val, dir_id);
    return id;
}

SpvId spv_subgroup_quad_or(Spv* m, SpvWords* sec, SpvId bool_type, SpvId scope_id, SpvId pred,
                           SpvId dir0_id, SpvId dir1_id) {
    SpvId h = spv_subgroup_quad_swap(m, sec, bool_type, scope_id, pred, dir0_id);
    SpvId r0 = spv_id(m);
    SPV_OP(sec, SpvOpLogicalOr, bool_type, r0, pred, h);
    SpvId v = spv_subgroup_quad_swap(m, sec, bool_type, scope_id, r0, dir1_id);
    SpvId r1 = spv_id(m);
    SPV_OP(sec, SpvOpLogicalOr, bool_type, r1, r0, v);
    return r1;
}
