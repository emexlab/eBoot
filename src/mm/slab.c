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

/* reference: https://github.com/emexlab/eBoot/blob/e62bbc7ba129594e79e88da8d652b961246f0428/kernel/arch/emex64/mm/kmalloc.c */

#include <stddef.h>
#include <sys/mm/slab.h>
#include <sys/mm/pm.h>
#include <sys/mm/pmap.h>
#include <sys/vm/vm.h>
#include <sys/libmk/spinlock.h>

#define SLAB_GROW_PAGES         4ULL
#define SLAB_ALIGN              16ULL
#define SLAB_MAGIC              0x4B48454150424C4BULL

#define SLAB_FLAG_FREE          (1U << 0)
#define SLAB_FLAG_LARGE         (1U << 1)

typedef struct __attribute__((aligned(16))) slab_block {
    uint64_t magic;
    vm_size_t size;
    uint32_t flags;
    uint32_t _pad[3];
    struct slab_block *prev;
    struct slab_block *next;
} slab_block_t;

_Static_assert(sizeof(slab_block_t) == 48, "slab_block_t must be 48 bytes");
_Static_assert((sizeof(slab_block_t) % SLAB_ALIGN) == 0, "slab_block_t must stay 16-byte aligned");

static spinlock_t lock = SPINLOCK_INIT;
static slab_block_t *slab_head = NULL;

static inline vm_size_t slab_align_up(vm_size_t size)
{
    return (size + (SLAB_ALIGN - 1)) & ~(SLAB_ALIGN - 1);
}

static mk_return_t slab_map_span(vm_address_t base_address,
                                 vm_size_t page_count)
{
    vm_size_t page_size = vm_page_size();
    for(size_t i = 0; i < page_count; i++)
    {
        vm_address_t physical_address;
        mk_return_t mkr = pm_allocate(&physical_address, (vm_size_t)page_size);
        if(mkr != MK_SUCCESS)
        {
            for(size_t j = 0; j < i; j++)
            {
                vm_address_t address = base_address + (j * page_size);
                if(pmap_extract(kernel_pmap, address, &physical_address) == MK_SUCCESS)
                {
                    pmap_remove(kernel_pmap, address, page_size);
                    pm_deallocate(physical_address);
                }
            }
            return false;
        }

        vm_address_t address = base_address + (i * page_size);
        if(pmap_enter(kernel_pmap, address, physical_address, VM_PROT_READ | VM_PROT_WRITE, PM_FLAG_WIRED) != MK_SUCCESS)
        {
            pm_deallocate(physical_address);    /* leave it dangling if it fails, nobody gives a shit */
            for(size_t j = 0; j < i; j++)
            {
                vm_address_t rollback_address = base_address + (j * page_size);
                vm_address_t rollback_physical_address = 0;
                if(pmap_extract(kernel_pmap, rollback_address, &rollback_physical_address) == MK_SUCCESS)
                {
                    pmap_remove(kernel_pmap, rollback_address, page_size);
                    pm_deallocate(rollback_physical_address);
                }
            }
            return false;
        }
    }

    return true;
}

static void slab_unmap_span(vm_address_t base_address,
                            vm_size_t page_count)
{
    vm_size_t page_size = vm_page_size();
    for(vm_size_t i = 0; i < page_count; i++)
    {
        vm_address_t address = base_address + (i * page_size);
        vm_address_t physical_address;
        if(pmap_extract(kernel_pmap, address, &physical_address) == MK_SUCCESS)
        {
            pmap_remove(kernel_pmap, address, page_size);
            pm_deallocate(physical_address);
        }
    }
}

static void slab_coalesce(slab_block_t *blk)
{
    if(blk->next != NULL && (blk->next->flags & SLAB_FLAG_FREE) != 0)
    {
        uint8_t *blk_end = (uint8_t *)blk + sizeof(slab_block_t) + blk->size;
        if(blk_end == (uint8_t *)blk->next)
        {
            slab_block_t *victim = blk->next;
            blk->size += sizeof(slab_block_t) + victim->size;
            blk->next = victim->next;
            if(victim->next != NULL)
            {
                victim->next->prev = blk;
            }
            victim->magic = 0;
        }
    }
    if(blk->prev != NULL && (blk->prev->flags & SLAB_FLAG_FREE) != 0)
    {
        uint8_t *prev_end = (uint8_t *)blk->prev + sizeof(slab_block_t) + blk->prev->size;
        if(prev_end == (uint8_t *)blk)
        {
            slab_block_t *prev = blk->prev;
            prev->size += sizeof(slab_block_t) + blk->size;
            prev->next = blk->next;
            if(blk->next != NULL)
            {
                blk->next->prev = prev;
            }
            blk->magic = 0;
        }
    }
}

mk_return_t slab_allocate(vm_address_t *address,
                          vm_size_t size)
{
    (void)address;
    (void)size;
    return MK_NOT_SUPPORTED;
}

mk_return_t slab_callocate(vm_address_t *address,
                           vm_size_t count,
                           vm_size_t size)
{
    (void)address;
    (void)count;
    (void)size;
    return MK_NOT_SUPPORTED;
}

mk_return_t slab_reallocate(vm_address_t *address,
                            vm_address_t old_address,
                            vm_size_t new_size)
{
    (void)address;
    (void)old_address;
    (void)new_size;
    return MK_NOT_SUPPORTED;
}

mk_return_t slab_deallocate(vm_address_t address)
{
    (void)address;
    return MK_NOT_SUPPORTED;
}

mk_return_t slab_bootstrap(void)
{
    (void)lock;
    (void)slab_head;
    (void)slab_align_up;
    (void)slab_map_span;
    (void)slab_unmap_span;
    (void)slab_coalesce;
    return MK_NOT_SUPPORTED;
}
