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
#include <sys/mm/pm.h>
#include <sys/rand.h>
#include <arch/emex64/mmio.h>
#include <fw.h>
#include <sys/libmk/spinlock.h>

/*
 * snatched from old SNU(Shira Not Unix)
 * source. aka pmm.c
 */
#define PAGE_FREE       0x0
#define PAGE_HEAD       0x1
#define PAGE_CONT       0x2
#define PAGE_RESERVED   0x3

/* why is this code so fucking sexy UWU */
static vm_address_t pm_space_start = VM_ADDRESS_MIN;
static vm_address_t pm_space_end = VM_ADDRESS_MIN;

static vm_address_t pfmr_region_start = VM_ADDRESS_MIN;
static vm_address_t pfmr_region_end = VM_ADDRESS_MIN;

static uint64_t total_alloc_pages = 0;

static uint8_t pm_seed = 0;

static inline uint8_t pm_get_state(uint64_t page_idx)
{
    uint8_t *bitmap = (uint8_t *)pfmr_region_start;
    return (bitmap[page_idx / 4] >> ((page_idx % 4) * 2)) & 0x3;
}

static inline void pm_set_state(uint64_t page_idx,
                                 uint8_t state)
{
    uint8_t *bitmap = (uint8_t *)pfmr_region_start;
    uint64_t byte_idx = page_idx / 4;
    uint64_t shift = (page_idx % 4) * 2;
    bitmap[byte_idx] = (uint8_t)((bitmap[byte_idx] & ~(0x3U << shift)) | ((state & 0x3U) << shift));
}

static inline uint64_t pm_random_pfn(void)
{
    uint64_t start_pfn = (uint64_t)pm_space_start / EMEX64_PAGE_SIZE;
    uint64_t end_pfn = (uint64_t)pm_space_end / EMEX64_PAGE_SIZE;

    if(end_pfn <= start_pfn)
    {
        return 0;
    }

    return start_pfn + (rand64(pm_seed) % (end_pfn - start_pfn));
}

static bool bootstrapped = false;
spinlock_t lock = SPINLOCK_INIT;

mk_return_t pm_bootstrap(void)
{
    spinlock_lock(&lock);
    if(bootstrapped)
    {
        spinlock_unlock(&lock);
        return MK_NO_SPACE;
    }
    bootstrapped = true;

    pm_seed = randseed();

    verbosef("[%T:PM:Bootstrap] computing offsets and sizes\n");

    /* calculating page management space bounds */
    pm_space_start = (vm_address_t)EMEX64_PAGE_ROUND_UP((uint64_t)__eboot_end);
    uint64_t phys_end = mmio_read64(EMEX64_MC_REG_SIZE);
    pm_space_end = (vm_address_t)EMEX64_PAGE_ROUND_DOWN(phys_end);

    /* calculating page management region properties */
    uint64_t pmr_size = ((uint64_t)pm_space_end - (uint64_t)pm_space_start);
    uint64_t pmr_page_count = pmr_size / EMEX64_PAGE_SIZE;
    verbosef("[%T:PM:Bootstrap] page_managed_region:  0x%llx - 0x%llx\n",  pm_space_start, pm_space_end);
    verbosef("[%T:PM:Bootstrap] page_managed_region.page_count: %llu\n", pmr_page_count);

    /* computing size needed for mark page */
    uint64_t pfmr_size = EMEX64_PAGE_ROUND_UP((pmr_page_count + 3) / 4);
    uint64_t pfmr_page_count = pfmr_size / EMEX64_PAGE_SIZE;
    pfmr_region_start = pm_space_start;
    pfmr_region_end = (vm_address_t)((uint64_t)pm_space_start + (EMEX64_PAGE_SIZE * pfmr_page_count));
    pm_space_start = pfmr_region_end; /* so you cannot use this memory */

    total_alloc_pages = ((uint64_t)pm_space_end - (uint64_t)pm_space_start) / EMEX64_PAGE_SIZE;

    /* zero out the bitmap */
    uint8_t *bitmap = (uint8_t *)pfmr_region_start;
    memset(bitmap, 0, pfmr_size);

    verbosef("[%T:PM:Bootstrap] page_frame_memory_region.size: %llu bytes\n", pfmr_region_end - pfmr_region_start);
    verbosef("[%T:PM:Bootstrap] page_frame_memory_region.page_count: %llu\n", pfmr_page_count);
    verbosef("[%T:PM:Bootstrap] page_frame_memory_region: 0x%llx - 0x%llx\n", pfmr_region_start, pfmr_region_end);
    verbosef("[%T:PM:Bootstrap] page_manager_allocation_region: 0x%llx - 0x%llx\n", pm_space_start, pm_space_end);

    spinlock_unlock(&lock);

    return MK_SUCCESS;
}

mk_return_t pm_allocate(vm_address_t *address,
                        vm_size_t size)
{
    if(size == VM_SIZE_MIN || address == NULL)
    {
        return MK_INVALID_ARGUMENT;
    }

    uint64_t needed_pages = EMEX64_PAGE_ROUND_UP(size) / EMEX64_PAGE_SIZE;
    vm_address_t run_start = 0;
    vm_size_t run_length = 0;

    uint64_t start_pfn = (uint64_t)pm_space_start / EMEX64_PAGE_SIZE;
    uint64_t start_idx = pm_random_pfn() - start_pfn;

    spinlock_lock(&lock);
    for(uint64_t i = start_idx; i < total_alloc_pages; i++)
    {
        if(pm_get_state(i) == PAGE_FREE)
        {
            if(run_length == 0)
            {
                run_start = i;
            }
            run_length++;

            if(run_length == needed_pages)
            {
                pm_set_state(run_start, PAGE_HEAD);
                for(uint64_t j = 1; j < needed_pages; j++)
                {
                    pm_set_state(run_start + j, PAGE_CONT);
                }
                spinlock_unlock(&lock);
                *address = (vm_address_t)((uint64_t)pm_space_start + (run_start * EMEX64_PAGE_SIZE));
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
        uint64_t wrap_end = start_idx + needed_pages - 1;
        if(wrap_end > total_alloc_pages)
        {
            wrap_end = total_alloc_pages;
        }

        for(uint64_t i = 0; i < wrap_end; i++)
        {
            if(pm_get_state(i) == PAGE_FREE)
            {
                if(run_length == 0)
                {
                    run_start = i;
                }
                run_length++;

                if(run_length == needed_pages)
                {
                    pm_set_state(run_start, PAGE_HEAD);
                    for(uint64_t j = 1; j < needed_pages; j++)
                    {
                        pm_set_state(run_start + j, PAGE_CONT);
                    }
                    spinlock_unlock(&lock);
                    *address = (vm_address_t)((uint64_t)pm_space_start + (run_start * EMEX64_PAGE_SIZE));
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
    if(address < pm_space_start || address >= pm_space_end || ((address - pm_space_start) % EMEX64_PAGE_SIZE) != 0)
    {
        return MK_INVALID_ADDRESS;
    }

    /* checking if physical page is allocated  */
    uint64_t page_idx = (address - pm_space_start) / EMEX64_PAGE_SIZE;
    spinlock_lock(&lock);
    if(pm_get_state(page_idx) != PAGE_HEAD)
    {
        spinlock_unlock(&lock);
        return MK_INVALID_ADDRESS;
    }

    /* releasing page */
    pm_set_state(page_idx, PAGE_FREE);

    /*
     * allocating physical pages which got allocated
     * in the same allocation.
     */
    for(uint64_t i = page_idx + 1; i < total_alloc_pages; i++)
    {
        if(pm_get_state(i) == PAGE_CONT)
        {
            pm_set_state(i, PAGE_FREE);
        }
        else
        {
            break;
        }
    }
    spinlock_unlock(&lock);

    return MK_SUCCESS;
}

mk_return_t pm_reserve_range(vm_address_t address,
                             vm_size_t size)
{
    if(size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * start boundary has to be page aligned
     * obviously.
     */
    vm_address_t page_aligned_address = EMEX64_PAGE_ROUND_DOWN(address);
    if(page_aligned_address >= pm_space_start)
    {
        return MK_INVALID_ADDRESS;
    }

    /* now we need to know if the end fits lol */
    vm_address_t end_address = address + size;
    vm_address_t page_aligned_end_address = (end_address < address) ? pm_space_end : EMEX64_PAGE_ROUND_UP(end_address);
    if(page_aligned_end_address <= pm_space_start)
    {
        return MK_INVALID_ADDRESS;
    }

    /*
     * having to rearrange both bounds
     * so they touch only page managed
     * memory.
     */
    if(page_aligned_address < pm_space_start)
    {
        page_aligned_address = pm_space_start;
    }
    if(page_aligned_end_address > pm_space_end)
    {
        page_aligned_end_address = pm_space_end;
    }

    spinlock_lock(&lock);
    /* now occupying the memory */
    for(vm_address_t cursor_address = page_aligned_address; cursor_address < page_aligned_end_address; cursor_address += EMEX64_PAGE_SIZE)
    {
        uint64_t page_idx = (cursor_address - pm_space_start) / EMEX64_PAGE_SIZE;
        pm_set_state(page_idx, PAGE_RESERVED);
    }
    spinlock_unlock(&lock);

    return MK_SUCCESS;
}
