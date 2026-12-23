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
#include <mk/mm/slab.h>
#include <mk/mm/pm.h>
#include <mk/vm/vm_region.h>
#include <mk/spinlock.h>
#include <mk/types.h>
#include <arch/cpu.h>

#define BLOCK_ALIGN 16UL
#define ALIGN_UP(x, a) (((x) + ((a) - 1UL)) & ~((a) - 1UL))

typedef struct slab_base_block {
    /*
     * the amount of pages from
     * the page aligned low address
     * of this base block.
     */
    natural_t page_cnt;

    /* next/previous base blocks */
    struct slab_base_block *next;
    struct slab_base_block *prev;

    /*
     * the first sub page size allocation
     * of this base block.
     */
    struct slab_block *base_sub_block;
} __attribute__((aligned(BLOCK_ALIGN))) slab_base_block_t;

typedef struct slab_block {
    /*
     * the base block the sub block
     * is part of.
     */
    struct slab_base_block *base_block;

    /*
     * the size of the sub page size
     * allocated memory.
     */
    natural_t factor;

    /* self explainatory */
    boolean_t free;

    /* next/previous blocks */
    struct slab_block *next;
    struct slab_block *prev;
} __attribute__((aligned(BLOCK_ALIGN * 4))) slab_block_t;

/* safety net (trust me bro) */
_Static_assert((BLOCK_ALIGN & (BLOCK_ALIGN - 1)) == 0 && BLOCK_ALIGN > 0, "BLOCK_ALIGN must be a power of two");

_Static_assert((sizeof(slab_base_block_t) % BLOCK_ALIGN) == 0, "slab_base_block_t size must be a multiple of BLOCK_ALIGN");
_Static_assert(sizeof(slab_base_block_t) == 32, "Unexpected slab_base_block_t header size");

_Static_assert((sizeof(slab_block_t) % BLOCK_ALIGN) == 0, "slab_block_t size must be a multiple of BLOCK_ALIGN");
_Static_assert(sizeof(slab_block_t) == 64, "Unexpected slab_block_t header size");  /* we have the entire page, we use the entire page */

static boolean_t bootstrapped = FALSE;
static spinlock_t lock = SPINLOCK_INIT;

/* the actual shared slab state */
static slab_base_block_t *slab_head = NULL;

/* must be locked */
static boolean_t slab_need_free_block(vm_size_t requested_size,
                                      slab_block_t **block)
{
    requested_size = ALIGN_UP(requested_size, BLOCK_ALIGN);

    /*
     * walking base blocks and looking for
     * free sub blocks.
     */
    slab_block_t *last_block = NULL;
    slab_base_block_t *previous_base_block = slab_head;
    slab_base_block_t *current_base_block = slab_head;
    while(current_base_block != NULL)
    {
        /* walking sub block chains */
        slab_block_t *current_block = current_base_block->base_sub_block;
        while(current_block != NULL)
        {
            last_block = current_block;
            if(!current_block->free)
            {
                /*
                 * Linus Torvalds is not a fan
                 * of many intendations lol
                 * so I won't do that. We share
                 * as much code as possible
                 * with eachother.
                 */
                goto switch_to_next_block;
            }

            /* always gets us aligned class size */
            vm_size_t current_block_size = current_block->factor * BLOCK_ALIGN;
            if(current_block_size >= requested_size)
            {
                /* found free block of the size */
                *block = current_block;
                return TRUE;
            }

        switch_to_next_block:
            current_block = current_block->next;
        }

        previous_base_block = current_base_block;
        current_base_block = current_base_block->next;
    }

    /* need to allocate a new sub block */
    vm_region_t base_region = vm_region_make(CPU_PAGE_ROUND_DOWN((vm_address_t)previous_base_block), (vm_size_t)(previous_base_block->page_cnt * (vm_size_t)CPU_PAGE_SIZE));
    if(base_region.address > (base_region.address + base_region.size))
    {
        /* wrap around */
        return FALSE;
    }

    /*
     * need to see if last block
     * even exists, if not it means
     * the base block is completely
     * empty that was scanned as the
     * last.
     */
    if(last_block == NULL)
    {
        vm_address_t block_address = ALIGN_UP((vm_address_t)(base_region.address + (vm_size_t)sizeof(slab_base_block_t)), BLOCK_ALIGN);
        vm_size_t remaining_size = (base_region.address + base_region.size) - block_address;
        last_block = (slab_block_t*)block_address;
        last_block->base_block = previous_base_block;
        last_block->factor = (natural_t)(remaining_size / (vm_size_t)BLOCK_ALIGN);
        last_block->free = TRUE;
        last_block->next = NULL;
        last_block->prev = NULL;
        *block = last_block;
        return TRUE;
    }

    /* wtf? */
    return FALSE;
}

/*
 * for now we just bluntely allocate a
 * page per slab allocation so we can later
 * make the proper API with ease.
 */
mk_return_t slab_allocate(vm_address_t *address,
                          vm_size_t size)
{
    if(address == NULL || size == VM_SIZE_MIN)
    {
        return MK_FAILURE;
    }

    spinlock_lock(&lock);
    if(!bootstrapped)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    mk_return_t mkr = pm_allocate(address, size, PM_FLAGS_ANYWHERE);
    spinlock_unlock(&lock);
    return mkr;
}

mk_return_t slab_deallocate(vm_address_t address)
{
    if(address == VM_ADDRESS_MIN)
    {
        return MK_FAILURE;
    }

    spinlock_lock(&lock);
    if(!bootstrapped)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    mk_return_t mkr = pm_deallocate(address, CPU_PAGE_SIZE);
    spinlock_unlock(&lock);
    return mkr;
}

mk_return_t slab_bootstrap(void)
{
    (void)slab_need_free_block;

    spinlock_lock(&lock);
    if(bootstrapped)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    /*
     * we need the first page of the
     * slab allocator.
     */
    vm_address_t slab_head_address;
    mk_return_t mkr = pm_allocate(&slab_head_address, (vm_size_t)CPU_PAGE_SIZE, PM_FLAGS_ANYWHERE);
    if(mkr != MK_SUCCESS)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    /* mrawww~ */
    slab_head = (slab_base_block_t*)slab_head_address;
    slab_head->page_cnt = 1;
    slab_head->next = NULL;
    slab_head->prev = NULL;
    slab_head->base_sub_block = NULL;

    bootstrapped = TRUE;
    spinlock_unlock(&lock);
    return MK_SUCCESS;
}
