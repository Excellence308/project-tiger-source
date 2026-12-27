// SPDX-License-Identifier: GPL-2.0-or-later
// Bounded circular texture staging ring with pooled overflow spill pages.
//
// In-flight batches share one circular host-visible staging ring (TEX_STAGE).
// When a large streaming burst outruns free ring space while earlier batches are
// still running on the GPU, uploads spill into bounded, reusable staging pages
// attached to the current batch instead of stalling synchronously on a fence or
// ending the batch early. Once a batch retires, its spill pages return to an
// idle free list (bounded together with active spill by spill_limit) and are
// reused by best-fit before asking Vulkan for new memory, then reaped after
// STAGE_SPILL_IDLE_NS of inactivity.
#pragma once
#include <stdlib.h>

#include "vk_int.h"

#define TEX_STAGE (288u << 20)  // all staging memory: the ring and the spill pages together (host RAM)
#define TEX_STAGE_SPILL (48u << 20)
#define TEX_STAGE_RING (TEX_STAGE - TEX_STAGE_SPILL)  // 240 MiB: absorbs spawn/bubble texture bursts without spill
#define TEX_STAGE_RING_SMALL (144u << 20)       // on PCs with little memory, and where the full ring can't be had
#define TEX_STAGE_MAX_ONE (TEX_STAGE_RING / 2)
#define STAGE_SPILL_IDLE_NS 30000000000ull

typedef struct TexStage {
    VkBuffer buf;
    VkDeviceMemory mem;
    u8* map;
    u64 capacity, used;
    u64 idle_ns;
    struct TexStage* next;
} TexStage;

typedef struct TexStageSlot {
    u64 ts_end;       // circular ring watermark to reclaim when this submission finishes
    TexStage* spill;  // overflow pages owned by this submission
} TexStageSlot;

typedef struct TexStagePool {
    VkDevice dev;
    TexStage ring;
    TexStage* spill_free;
    u64 ts_write, ts_read;  // monotonic byte cursors into the circular ring
    u64 ring_bytes;         // ring capacity (TEX_STAGE_RING in production)
    u64 spill_min_page;     // minimum spill page allocation (TEX_STAGE / NSLOT in production)
    u64 spill_limit;        // hard cap on active + idle pooled spill bytes (TEX_STAGE_SPILL in production)
    u64 spill_capacity;     // bytes currently attached to in-flight slots
    u64 spill_pool_bytes;   // bytes currently held idle in spill_free
    u64 spill_bytes;        // cumulative bytes committed to spill pages
    u64 spill_allocs;       // total Vulkan spill page allocations
    u64 spill_reuses;       // total spill page reuses from spill_free
    u64 spill_evictions;    // idle pooled pages destroyed to stay within spill_limit
} TexStagePool;

static inline int tex_stage_create_page(VkDevice dev, TexStage* stage, u64 bytes) {
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, bytes,
                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
    VkBuffer buf = VK_NULL_HANDLE;
    if (vkCreateBuffer(dev, &bi, NULL, &buf) != VK_SUCCESS) return 0;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(dev, buf, &mr);
    u32 type = d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, type};
    VkDeviceMemory mem = VK_NULL_HANDLE;
    if (type == ~0u || vkAllocateMemory(dev, &ai, NULL, &mem) != VK_SUCCESS) {
        vkDestroyBuffer(dev, buf, NULL);
        return 0;
    }
    void* map = NULL;
    if (vkBindBufferMemory(dev, buf, mem, 0) != VK_SUCCESS || vkMapMemory(dev, mem, 0, bytes, 0, &map) != VK_SUCCESS) {
        vkDestroyBuffer(dev, buf, NULL);
        vkFreeMemory(dev, mem, NULL);
        return 0;
    }
    *stage = (TexStage){.buf = buf, .mem = mem, .map = (u8*)map, .capacity = bytes};
    return 1;
}

static inline void tex_stage_destroy_page(VkDevice dev, TexStage* page) {
    vkUnmapMemory(dev, page->mem);
    vkDestroyBuffer(dev, page->buf, NULL);
    vkFreeMemory(dev, page->mem, NULL);
    free(page);
}

static inline int tex_stage_init(TexStagePool* p, VkDevice dev, u64 ring_bytes, u64 spill_min_page, u64 spill_limit) {
    *p = (TexStagePool){
        .dev = dev,
        .ring_bytes = ring_bytes,
        .spill_min_page = spill_min_page,
        .spill_limit = spill_limit,
    };
    if (!ring_bytes || !tex_stage_create_page(dev, &p->ring, ring_bytes)) {
        p->ring = (TexStage){0};
        return 0;
    }
    return 1;
}

static inline void tex_stage_reap(TexStagePool* p, u64 now, u64 max_idle_ns) {
    TexStage** pp = &p->spill_free;
    while (*pp) {
        TexStage* page = *pp;
        if (!max_idle_ns || now < page->idle_ns || now - page->idle_ns >= max_idle_ns) {
            *pp = page->next;
            p->spill_pool_bytes -= page->capacity;
            tex_stage_destroy_page(p->dev, page);
        } else {
            pp = &page->next;
        }
    }
}

// Only a signalled fence or a completed queue timeline value may release a slot's staging bytes.
// Idempotent: a slot retired early by timeline polling is a no-op when its fence retires later.
static inline void tex_stage_retire(TexStagePool* p, TexStageSlot* sl, u64 now) {
    if (sl->ts_end > p->ts_read) p->ts_read = sl->ts_end;
    sl->ts_end = 0;
    while (sl->spill) {
        TexStage* page = sl->spill;
        sl->spill = page->next;
        p->spill_capacity -= page->capacity;
        page->used = 0;
        page->idle_ns = now;
        page->next = p->spill_free;
        p->spill_free = page;
        p->spill_pool_bytes += page->capacity;
    }
}

// Reserve `need` bytes without blocking on the GPU. Reclaims finished batches via `reclaim`
// when ring space is tight, then spills into the current slot's active spill pages or the
// bounded reusable pool before allocating a new Vulkan staging page.
static inline TexStage* tex_stage_space(TexStagePool* p, TexStageSlot* cur, u64 need, u64 now,
                                        void (*reclaim)(void* ctx, u64 now), void* ctx, u64* offset) {
    if (!need || !p->ring_bytes || need > p->ring_bytes / 2) return NULL;
    u64 pos = p->ts_write % p->ring_bytes;
    u64 pad = pos + need > p->ring_bytes ? p->ring_bytes - pos : 0;
    if (p->ts_write - p->ts_read + pad + need > p->ring_bytes && reclaim) reclaim(ctx, now);
    if (p->ts_write - p->ts_read + pad + need <= p->ring_bytes) {
        *offset = pad ? 0 : pos;
        return &p->ring;
    }
    TexStage* page = cur->spill;
    while (page && page->capacity - page->used < need) page = page->next;
    if (!page) {
        // Reuse an idle pooled spill page (best fit) before asking Vulkan for new memory.
        TexStage **best_pp = NULL, **pp = &p->spill_free;
        for (; *pp; pp = &(*pp)->next) {
            if ((*pp)->capacity >= need && (!best_pp || (*pp)->capacity < (*best_pp)->capacity))
                best_pp = pp;
        }
        if (best_pp) {
            page = *best_pp;
            *best_pp = page->next;
            p->spill_pool_bytes -= page->capacity;
            page->used = 0;
            page->next = cur->spill;
            cur->spill = page;
            p->spill_capacity += page->capacity;
            p->spill_reuses++;
        }
    }
    if (!page) {
        u64 room = p->spill_limit > p->spill_capacity ? p->spill_limit - p->spill_capacity : 0;
        if (room < need) return NULL;
        u64 bytes = need > p->spill_min_page ? need : p->spill_min_page;
        if (bytes > room) bytes = room;
        // Evict idle pooled pages if needed so total spill memory stays bounded by spill_limit.
        while (p->spill_free && p->spill_capacity + p->spill_pool_bytes + bytes > p->spill_limit) {
            TexStage* old = p->spill_free;
            p->spill_free = old->next;
            p->spill_pool_bytes -= old->capacity;
            p->spill_evictions++;
            tex_stage_destroy_page(p->dev, old);
        }
        page = (TexStage*)malloc(sizeof *page);
        if (!page || !tex_stage_create_page(p->dev, page, bytes)) {
            free(page);
            return NULL;
        }
        p->spill_capacity += page->capacity;
        p->spill_allocs++;
        page->next = cur->spill;
        cur->spill = page;
    }
    *offset = page->used;
    return page;
}

// As tex_stage_space, but when ring and spill are full of unfinished batches, waits for the oldest of
// them (wait_oldest returns 0 when none holds staging) before giving up.
static inline TexStage* tex_stage_take(TexStagePool* p, TexStageSlot* cur, u64 need, u64 now, void (*reclaim)(void* ctx, u64 now),
                                       int (*wait_oldest)(void* ctx), void* ctx, u64* offset) {
    for (;;) {
        TexStage* stage = tex_stage_space(p, cur, need, now, reclaim, ctx, offset);
        if (stage || !need || need > p->ring_bytes / 2 || !wait_oldest(ctx)) return stage;
    }
}

static inline void tex_stage_commit(TexStagePool* p, TexStage* stage, u64 offset, u64 used) {
    if (stage == &p->ring) {
        u64 pos = p->ts_write % p->ring_bytes;
        p->ts_write += (offset < pos ? p->ring_bytes - pos : 0) + used;
    } else {
        stage->used += used;
        p->spill_bytes += used;
    }
}

// Destroy all pooled spill pages and the primary staging ring.
// Callers must retire any in-flight slots via tex_stage_retire() first.
static inline void tex_stage_shutdown(TexStagePool* p) {
    tex_stage_reap(p, 0, 0);
    if (p->ring.mem) {
        if (p->ring.map) vkUnmapMemory(p->dev, p->ring.mem);
        if (p->ring.buf) vkDestroyBuffer(p->dev, p->ring.buf, NULL);
        vkFreeMemory(p->dev, p->ring.mem, NULL);
    }
    p->ring = (TexStage){0};
    p->ts_write = p->ts_read = 0;
    p->spill_capacity = p->spill_pool_bytes = 0;
}
