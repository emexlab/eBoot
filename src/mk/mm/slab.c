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
#include <mk/boolean.h>
#include <arch/cpu.h>

/*
 * this is the starting size class
 * the next one after it is the power of 2
 * of the minimum. (such as 16, 32, 64)
 */
#define SLAB_SIZE_CLASS_ALIGN   16
#define SLAB_ALIGN_UP(x, a)     (((x) + ((a) - 1UL)) & ~((a) - 1UL))

/*
 * each slab will have one of these blocks
 * we allocate a new one when ever the slab
 * is occupied entirely and if free we can split
 * it.
 */
typedef struct slab_block {
    vm_size_t size;
    boolean_t free;
    struct slab_block *next;
    struct slab_block *prev;
} __attribute__((aligned(SLAB_SIZE_CLASS_ALIGN))) slab_block_t;

/* safety net (trust me bro) */
_Static_assert((SLAB_SIZE_CLASS_ALIGN & (SLAB_SIZE_CLASS_ALIGN - 1)) == 0 && SLAB_SIZE_CLASS_ALIGN > 0, "SLAB_SIZE_CLASS_ALIGN must be a power of two");
_Static_assert((sizeof(slab_block_t) % SLAB_SIZE_CLASS_ALIGN) == 0, "slab_block_t size must be a multiple of SLAB_SIZE_CLASS_ALIGN");
_Static_assert(sizeof(slab_block_t) == 32, "Unexpected slab_block_t header size");

static slab_block_t *slab_head = NULL;
static boolean_t slab_is_initialized_state = false;
static spinlock_t lock = SPINLOCK_INIT;

/*
 * for now we just bluntely allocate a
 * page per slab allocation so we can later
 * make the proper API with ease.
 */
mk_return_t slab_allocate(vm_address_t *address,
                          vm_size_t size)
{
    /*
     * if the size exceeds the CPU page size
     * we will automatically use the page
     * manager allocator that allocates pages
     * instead of slabs.
     */
    if(size > CPU_PAGE_SIZE)
    {
        return pm_allocate(address, size);
    }

    /* to be continued... */
    return pm_allocate(address, size);
}

mk_return_t slab_callocate(vm_address_t *address,
                           vm_size_t count,
                           vm_size_t size)
{
    size = count * size;
    mk_return_t mkr = pm_allocate(address, size);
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
    return pm_deallocate(address);
}

mk_return_t slab_bootstrap(void)
{
    spinlock_lock(&lock);
    if(slab_is_initialized_state)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    /* we need the start of the first slab */
    vm_address_t slab_start;
    mk_return_t mkr = pm_allocate(&slab_start, CPU_PAGE_SIZE);
    if(mkr != MK_SUCCESS)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    /*
     * later when the entire page is occupied
     * we attempt to allocate a new page for the
     * next slab.
     */
    slab_head = (slab_block_t*)slab_start;
    slab_head->size = CPU_PAGE_SIZE;
    slab_head->free = true;
    slab_head->next = NULL;
    slab_head->prev = NULL;

    slab_is_initialized_state = true;

    spinlock_unlock(&lock);
    return MK_SUCCESS;
}
