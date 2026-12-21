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

#include <stdio.h>
#include <string.h>
#include <sys/rand.h>
#include <mk/spinlock.h>
#include <mk/vm/vm_size.h>
#include <mk/vm/vm_offset.h>
#include <mk/vm/vm_region.h>
#include <mk/mm/pmap.h>
#include <mk/mm/pm.h>
#include <arch/cpu.h>

/*
 * snatched from old SNU(Shira Not Unix)
 * source. aka pmm.c
 */
typedef enum:uint8_t {
    kPMStateFree =      0x0,
    kPMStateHead =      0x1,
    kPMStateCont =      0x2,
    kPMStateReserved =  0x3,
} pm_state_t;

/* why is this code so fucking sexy UWU */
static vm_region_t pm_region;
static vm_region_t pfmr_region;

static natural_t total_alloc_pages = 0;

static uint8_t pm_seed = 0;

static inline pm_state_t pm_get_state(natural_t page_idx)
{
    uint8_t *bitmap = (uint8_t *)pfmr_region.address;
    return (pm_state_t)((bitmap[page_idx / 4] >> ((page_idx % 4) * 2)) & 0x3);
}

static inline void pm_set_state(natural_t page_idx,
                                pm_state_t state)
{
    uint8_t *bitmap = (uint8_t *)pfmr_region.address;
    natural_t byte_idx = page_idx / 4;
    natural_t shift = (page_idx % 4) * 2;
    bitmap[byte_idx] = (uint8_t)((bitmap[byte_idx] & ~(0x3U << shift)) | ((state & 0x3U) << shift));
}

static inline natural_t pm_random_pfn(void)
{
    natural_t start_pfn = (natural_t)(pm_region.address / CPU_PAGE_SIZE);
    natural_t end_pfn = (natural_t)((pm_region.address + pm_region.size) / CPU_PAGE_SIZE);
    if(end_pfn <= start_pfn)
    {
        return 0;
    }

    /* returns randomized page frame number */
    return start_pfn + (rand64(pm_seed) % (end_pfn - start_pfn));
}

/* state machine */
static boolean_t bootstrapped = FALSE;
spinlock_t lock = SPINLOCK_INIT;

mk_return_t pm_allocate(vm_address_t *address,
                        vm_size_t size,
                        pm_flags_t flags)
{
    if(size == VM_SIZE_MIN || address == NULL)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* reject unknown flags */
    if((flags & ~PM_FLAGS_ALL) != 0)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* placement checks */
    pm_flags_t placement = flags & (PM_FLAGS_FIXED | PM_FLAGS_ANYWHERE);
    if(placement == 0)
    {
        flags |= PM_FLAGS_ANYWHERE;
    }
    else if(placement == (PM_FLAGS_FIXED | PM_FLAGS_ANYWHERE))
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * fixed means that we have to preserve
     * a few regions of memory anddddd
     * to do that we need to.. preserve a few
     * regions of memory xD
     */
    if((flags & PM_FLAGS_FIXED) != 0)
    {
        if(size == VM_SIZE_MIN)
        {
            return MK_INVALID_ARGUMENT;
        }

        /*
         * start boundary has to be page aligned
         * obviously.
         */
        vm_address_t page_aligned_address = CPU_PAGE_ROUND_DOWN(*address);
        if(page_aligned_address >= pm_region.address)
        {
            return MK_INVALID_ADDRESS;
        }

        /* now we need to know if the end fits lol */
        vm_address_t end_address = *address + size;
        vm_address_t page_aligned_end_address = (end_address < *address) ? (pm_region.address + pm_region.size) : CPU_PAGE_ROUND_UP(end_address);
        if(page_aligned_end_address <= pm_region.address)
        {
            return MK_INVALID_ADDRESS;
        }

        /*
         * having to rearrange both bounds
         * so they touch only page managed
         * memory.
         */
        if(page_aligned_address < pm_region.address)
        {
            page_aligned_address = pm_region.address;
        }
        if(page_aligned_end_address > (pm_region.address + pm_region.size))
        {
            page_aligned_end_address = (pm_region.address + pm_region.size);
        }

        spinlock_lock(&lock);
        /* now occupying the memory */
        for(vm_address_t cursor_address = page_aligned_address; cursor_address < page_aligned_end_address; cursor_address += CPU_PAGE_SIZE)
        {
            natural_t page_idx = (natural_t)((cursor_address - pm_region.address) / CPU_PAGE_SIZE);
            pm_set_state(page_idx, kPMStateReserved);
        }
        spinlock_unlock(&lock);

        return MK_SUCCESS;
    }
    else
    {
        natural_t needed_pages = (natural_t)(CPU_PAGE_ROUND_UP(size) / CPU_PAGE_SIZE);
        natural_t run_start = 0;
        vm_size_t run_length = 0;

        natural_t start_pfn = (natural_t)(pm_region.address / CPU_PAGE_SIZE);
        natural_t start_idx = pm_random_pfn() - start_pfn;

        spinlock_lock(&lock);
        for(natural_t i = start_idx; i < total_alloc_pages; i++)
        {
            if(pm_get_state(i) == kPMStateFree)
            {
                if(run_length == 0)
                {
                    run_start = i;
                }
                run_length++;

                if(run_length == needed_pages)
                {
                    pm_set_state(run_start, kPMStateHead);
                    for(natural_t j = 1; j < needed_pages; j++)
                    {
                        pm_set_state(run_start + j, kPMStateCont);
                    }
                    spinlock_unlock(&lock);
                    *address = (vm_address_t)(pm_region.address + (run_start * CPU_PAGE_SIZE));
                    return MK_SUCCESS;
                }
            }
            else
            {
                run_length = 0;
            }
        }

        if(start_idx > 0)
        {
            run_length = 0;
            natural_t wrap_end = start_idx + needed_pages - 1;
            if(wrap_end > total_alloc_pages)
            {
                wrap_end = total_alloc_pages;
            }

            for(natural_t i = 0; i < wrap_end; i++)
            {
                if(pm_get_state(i) == kPMStateFree)
                {
                    if(run_length == 0)
                    {
                        run_start = i;
                    }
                    run_length++;

                    if(run_length == needed_pages)
                    {
                        pm_set_state(run_start, kPMStateHead);
                        for(natural_t j = 1; j < needed_pages; j++)
                        {
                            pm_set_state(run_start + j, kPMStateCont);
                        }
                        spinlock_unlock(&lock);
                        *address = (vm_address_t)(pm_region.address + (run_start * CPU_PAGE_SIZE));
                        return MK_SUCCESS;
                    }
                }
                else
                {
                    run_length = 0;
                }
            }
        }
        spinlock_unlock(&lock);
    }

    /* out of memory =< */
    return MK_RESOURCE_SHORTAGE;
}

mk_return_t pm_deallocate(vm_address_t address)
{
    if(address == VM_ADDRESS_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * checking weither the address is valid
     * in the slightest.
     */
    if(address < pm_region.address || address >= (pm_region.address + pm_region.size) || ((address - pm_region.address) % CPU_PAGE_SIZE) != 0)
    {
        return MK_INVALID_ADDRESS;
    }

    /* checking if physical page is allocated  */
    natural_t page_idx = (natural_t)(address - pm_region.address / CPU_PAGE_SIZE);
    spinlock_lock(&lock);
    if(pm_get_state(page_idx) != kPMStateHead)
    {
        spinlock_unlock(&lock);
        return MK_INVALID_ADDRESS;
    }

    /* releasing page */
    pm_set_state(page_idx, kPMStateFree);

    /*
     * allocating physical pages which got allocated
     * in the same allocation.
     */
    for(natural_t i = page_idx + 1; i < total_alloc_pages; i++)
    {
        if(pm_get_state(i) != kPMStateCont)
        {
            break;
        }
        pm_set_state(i, kPMStateFree);
    }
    spinlock_unlock(&lock);

    return MK_SUCCESS;
}

mk_return_t pm_bootstrap(void)
{
    spinlock_lock(&lock);
    if(bootstrapped)
    {
        spinlock_unlock(&lock);
        return MK_NO_SPACE;
    }

    pm_seed = randseed();

    verbosef("[%T:PM:Bootstrap] computing offsets and sizes\n");

    /*
     * hardware machine dependent code that
     * differs between architectures provides
     * the allocation region. I'm in love with
     * multi arch.
     */
    vm_region_t allocator_region = pmap_get_allocation_region();

    /* calculating page management space bounds */
    pm_region.address = (vm_address_t)CPU_PAGE_ROUND_UP((vm_address_t)allocator_region.address);
    pm_region.size = (vm_size_t)CPU_PAGE_ROUND_UP((vm_size_t)allocator_region.size);

    /* calculating page management region properties */
    natural_t pmr_page_count = (natural_t)(pm_region.size / CPU_PAGE_SIZE);
    verbosef("[%T:PM:Bootstrap] page_managed_region:  0x%llx - 0x%llx\n",  pm_region.address, (vm_address_t)(pm_region.address + pm_region.size));
    verbosef("[%T:PM:Bootstrap] page_managed_region.page_count: %llu\n", pmr_page_count);

    /* computing size needed for mark page */
    vm_size_t pfmr_size = CPU_PAGE_ROUND_UP((pmr_page_count + 3) / 4);
    natural_t pfmr_page_count = (natural_t)(pfmr_size / CPU_PAGE_SIZE);
    pfmr_region.address = pm_region.address;
    pfmr_region.size = (vm_size_t)(CPU_PAGE_SIZE * pfmr_page_count);
    pm_region.address = pfmr_region.address + pfmr_region.size; /* so you cannot use this memory */

    total_alloc_pages = (natural_t)(pm_region.size / CPU_PAGE_SIZE);

    /* zero out the bitmap */
    memset((void*)pfmr_region.address, 0, pfmr_region.size);

    verbosef("[%T:PM:Bootstrap] page_frame_memory_region.size: %llu bytes\n", pfmr_region.size);
    verbosef("[%T:PM:Bootstrap] page_frame_memory_region.page_count: %llu\n", pfmr_page_count);
    verbosef("[%T:PM:Bootstrap] page_frame_memory_region: 0x%llx - 0x%llx\n", pfmr_region.address, pfmr_region.address + pfmr_region.size);
    verbosef("[%T:PM:Bootstrap] page_manager_allocation_region: 0x%llx - 0x%llx\n", pm_region.address, pm_region.address + pm_region.size);

    bootstrapped = TRUE;
    spinlock_unlock(&lock);

    return MK_SUCCESS;
}
