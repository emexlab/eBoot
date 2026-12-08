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

void *malloc(size_t size)
{
    if(!malloc_is_initialized_state)
    {
        /* bruh */
        __builtin_trap();
    }

    if(!heap_head || size == 0)
    {
        /*
         * fun fact apples userspace malloc
         * always gives memory on NULL input
         * =3 probably cause it is safer.
         */
        return NULL;
    }

    size_t req = ALIGN_UP(size, HEAP_ALIGN);

    for(heap_block_t *blk = heap_head; blk != NULL; blk = blk->next)
    {
        if(!blk->free || blk->size < req)
        {
            continue;
        }

        /* split block if enough room remains for another header + minimum payload */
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
        }

        blk->free = false;
        return (void *)(blk + 1);
    }

    return NULL;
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

    heap_block_t *blk = ((heap_block_t *)ptr) - 1;
    if(blk->size >= size)
    {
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
