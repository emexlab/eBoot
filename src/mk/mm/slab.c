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

#include <string.h>
#include <mk/mm/slab.h>
#include <mk/mm/pm.h>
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
    vm_size_t size;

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

/*
 * for now we just bluntely allocate a
 * page per slab allocation so we can later
 * make the proper API with ease.
 */
mk_return_t slab_allocate(vm_address_t *address,
                          vm_size_t size)
{
    return pm_allocate(address, size, PM_FLAGS_ANYWHERE);
}

mk_return_t slab_callocate(vm_address_t *address,
                           vm_size_t count,
                           vm_size_t size)
{
    size = count * size;
    mk_return_t mkr = slab_allocate(address, size);
    if(mkr != MK_SUCCESS)
    {
        return mkr;
    }
    /* calloc always zeros out */
    memset((void*)address, 0, (size_t)size);
    return mkr;
}

mk_return_t slab_deallocate(vm_address_t address)
{
    return pm_deallocate(address, CPU_PAGE_SIZE);
}

mk_return_t slab_bootstrap(void)
{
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
