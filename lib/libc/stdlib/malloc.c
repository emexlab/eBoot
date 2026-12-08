/*
 * SPDX-License-Identifier: LicenseRef-EPSL-1.2
 *
 * Copyright (C) 2026 emexlab
 *
 * This file is part of eBoot.
 *
 * Licensed under the emexLabs Public Source License, version 1.2
 * (EPSL 1.2).
 *
 * Private use and modification are permitted under the license.
 * Redistribution of source or binaries, modified or unmodified,
 * requires prior written permission from emexLabs.
 *
 * External deployment is subject to the source-availability
 * requirements and other conditions of the license.
 *
 * Provided "AS IS", without warranty, to the extent permitted by law.
 *
 * See LICENSE for the full license terms.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define HEAP_ALIGN 16UL
#define ALIGN_UP(x, a) (((x) + ((a) - 1UL)) & ~((a) - 1UL))

typedef struct heap_block {
    size_t size;
    bool free;
    struct heap_block *next;
    struct heap_block *prev;
} __attribute__((aligned(HEAP_ALIGN))) heap_block_t;

static heap_block_t *heap_head = NULL;
static bool malloc_is_initialized_state = false;

static inline uint64_t heap_random(void)
{
    uint64_t value;
    __asm__ __volatile__("rdrnd %0" : "=r"(value));
    return value;
}

static uint64_t heap_random_below(uint64_t limit)
{
    if(limit <= 1)
    {
        return 0;
    }

    uint64_t threshold = (0ULL - limit) % limit;
    uint64_t value;

    do
    {
        value = heap_random();
    } while(value < threshold);

    return value % limit;
}

static size_t heap_slots(heap_block_t *blk,
                         size_t alignment,
                         size_t req,
                         uintptr_t *first,
                         bool *direct)
{
    *direct = false;
    *first = 0;

    if(!blk->free || blk->size < req)
    {
        return 0;
    }

    uintptr_t raw = (uintptr_t)(blk + 1);
    uintptr_t last = raw + blk->size - req;

    *direct = !(raw & (alignment - 1UL));

    uintptr_t minimum = raw + sizeof(heap_block_t) + HEAP_ALIGN;
    if(minimum < raw)
    {
        return *direct ? 1 : 0;
    }

    *first = ALIGN_UP(minimum, alignment);
    if(*first < minimum || *first > last)
    {
        return *direct ? 1 : 0;
    }

    return (last - *first) / alignment + 1 + (*direct ? 1 : 0);
}

void malloc_init(uintptr_t start,
                 size_t size)
{
    if(malloc_is_initialized_state)
    {
        /* bruh */
        __builtin_trap();
    }

    uintptr_t end = (uintptr_t)(start + size) & ~(HEAP_ALIGN - 1UL);

    if(end <= start + sizeof(heap_block_t) + HEAP_ALIGN)
    {
        /* invalid range :< */
        __builtin_trap();
    }

    heap_head = (heap_block_t *)start;
    heap_head->size = (size_t)(end - start) - sizeof(heap_block_t);
    heap_head->free = true;
    heap_head->next = NULL;
    heap_head->prev = NULL;

    malloc_is_initialized_state = true;
}

bool malloc_is_initialized(void)
{
    return malloc_is_initialized_state;
}

void *memalign(size_t alignment, size_t size);
void *malloc(size_t size)
{
    return memalign(HEAP_ALIGN, size);
}

void free(void *ptr)
{
    if(!malloc_is_initialized_state)
    {
        /* bruh */
        __builtin_trap();
    }

    if(!ptr)
    {
        return;
    }

    heap_block_t *blk = ((heap_block_t *)ptr) - 1;
    if(blk->free)
    {
        /* double freee >:c */
        __builtin_trap();
    }
    blk->free = true;

    /* coalesce with next block if free */
    if(blk->next && blk->next->free)
    {
        heap_block_t *nxt = blk->next;
        blk->size += sizeof(heap_block_t) + nxt->size;
        blk->next = nxt->next;
        if(nxt->next)
        {
            nxt->next->prev = blk;
        }
    }

    /* coalesce with previous block if free */
    if(blk->prev && blk->prev->free)
    {
        heap_block_t *prv = blk->prev;
        prv->size += sizeof(heap_block_t) + blk->size;
        prv->next = blk->next;
        if(blk->next)
        {
            blk->next->prev = prv;
        }
    }
}

void *calloc(size_t nmemb,
             size_t size)
{
    if(!malloc_is_initialized_state)
    {
        /* bruh */
        __builtin_trap();
    }

    size_t total;
    if(__builtin_mul_overflow(nmemb, size, &total))
    {
        return NULL;
    }

    void *ptr = malloc(total);
    if(!ptr)
    {
        return NULL;
    }

    return memset(ptr, 0, total);
}

void *realloc(void *ptr,
              size_t size)
{
    if(!malloc_is_initialized_state)
    {
        /* bruh */
        __builtin_trap();
    }

    if(!ptr)
    {
        return malloc(size);
    }
    if(size == 0)
    {
        free(ptr);
        return NULL;
    }

    size_t req = ALIGN_UP(size, HEAP_ALIGN);
    if(req < size)
    {
        return NULL;
    }

    heap_block_t *blk = ((heap_block_t *)ptr) - 1;
    if(blk->size >= req)
    {
        if(blk->size >= req + sizeof(heap_block_t) + HEAP_ALIGN)
        {
            heap_block_t *split = (heap_block_t *)((uint8_t *)(blk + 1) + req);
            split->size = blk->size - req - sizeof(heap_block_t);
            split->free = true;
            split->next = blk->next;
            split->prev = blk;
            if(blk->next)
            {
                blk->next->prev = split;
            }
            blk->next = split;
            blk->size = req;

            if(split->next && split->next->free)
            {
                heap_block_t *nxt = split->next;
                split->size += sizeof(heap_block_t) + nxt->size;
                split->next = nxt->next;
                if(nxt->next)
                {
                    nxt->next->prev = split;
                }
            }
        }
        return ptr;
    }

    void *new_ptr = malloc(size);
    if(!new_ptr)
    {
        return NULL;
    }

    memcpy(new_ptr, ptr, blk->size);
    free(ptr);
    return new_ptr;
}

void *memalign(size_t alignment,
               size_t size)
{
    if(!malloc_is_initialized_state)
    {
        __builtin_trap();
    }

    if(!heap_head || !size || !alignment || (alignment & (alignment - 1UL)))
    {
        return NULL;
    }

    if(alignment < HEAP_ALIGN)
    {
        alignment = HEAP_ALIGN;
    }

    size_t req = ALIGN_UP(size, HEAP_ALIGN);
    if(req < size)
    {
        return NULL;
    }

    size_t total = 0;

    /* count every valid allocation address */
    for(heap_block_t *blk = heap_head;
        blk != NULL;
        blk = blk->next)
    {
        uintptr_t first;
        bool direct;

        size_t count = heap_slots(blk, alignment,
                                  req, &first, &direct);

        if(count > SIZE_MAX - total)
        {
            return NULL;
        }

        total += count;
    }

    if(!total)
    {
        return NULL;
    }

    /*
     * select a random address from all suitable
     * free blocks.
     */
    size_t selected = heap_random_below(total);

    for(heap_block_t *blk = heap_head; blk != NULL; blk = blk->next)
    {
        uintptr_t first;
        bool direct;

        size_t count = heap_slots(blk, alignment, req, &first, &direct);
        if(selected >= count)
        {
            selected -= count;
            continue;
        }

        uintptr_t raw_payload = (uintptr_t)(blk + 1);
        uintptr_t blk_end = raw_payload + blk->size;
        uintptr_t aligned_payload;

        if(direct && selected == 0)
        {
            aligned_payload = raw_payload;
        }
        else
        {
            aligned_payload = first + (selected - (direct ? 1 : 0)) * alignment;
        }

        /* split off the leading free region */
        if(aligned_payload != raw_payload)
        {
            heap_block_t *aligned_blk = (heap_block_t *)(aligned_payload - sizeof(heap_block_t));

            aligned_blk->size = blk_end - aligned_payload;
            aligned_blk->free = true;
            aligned_blk->next = blk->next;
            aligned_blk->prev = blk;

            if(blk->next)
            {
                blk->next->prev = aligned_blk;
            }

            blk->next = aligned_blk;
            blk->size = (uintptr_t)aligned_blk - raw_payload;

            blk = aligned_blk;
        }

        /* split off the trailing free region */
        if(blk->size - req >= sizeof(heap_block_t) + HEAP_ALIGN)
        {
            heap_block_t *split = (heap_block_t *)((uint8_t *)(blk + 1) + req);

            split->size = blk->size - req - sizeof(heap_block_t);

            split->free = true;
            split->next = blk->next;
            split->prev = blk;

            if(blk->next)
            {
                blk->next->prev = split;
            }

            blk->next = split;
            blk->size = req;
        }

        blk->free = false;

        return (void *)(blk + 1);
    }

    return NULL;
}

size_t malloc_max_aligned(size_t alignment)
{
    if(!malloc_is_initialized_state)
    {
        /* bruh */
        __builtin_trap();
    }

    if(!heap_head || alignment == 0 || (alignment & (alignment - 1UL)) != 0)
    {
        return 0;
    }

    if(alignment < HEAP_ALIGN)
    {
        alignment = HEAP_ALIGN;
    }

    size_t best = 0;
    for(heap_block_t *blk = heap_head; blk != NULL; blk = blk->next)
    {
        if(!blk->free)
        {
            continue;
        }

        uintptr_t raw_payload = (uintptr_t)(blk + 1);
        uintptr_t blk_end = raw_payload + blk->size;
        uintptr_t aligned_payload = ALIGN_UP(raw_payload, alignment);

        if(aligned_payload < raw_payload)
        {
            continue;
        }

        if(aligned_payload != raw_payload)
        {
            while(aligned_payload - sizeof(heap_block_t) < raw_payload + HEAP_ALIGN)
            {
                uintptr_t next_aligned = aligned_payload + alignment;
                if(next_aligned < aligned_payload)
                {
                    aligned_payload = 0;
                    break;
                }
                aligned_payload = next_aligned;
            }
            if(aligned_payload == 0)
            {
                continue;
            }
        }

        if(aligned_payload < blk_end)
        {
            size_t avail = (size_t)(blk_end - aligned_payload) & ~(HEAP_ALIGN - 1UL);
            if(avail > best)
            {
                best = avail;
            }
        }
    }

    return best;
}
