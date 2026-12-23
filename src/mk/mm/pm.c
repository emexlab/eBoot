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
    kPMStateAllocated = 0x1,
    kPMStateReserved =  0x2,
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
static boolean_t bootstrapped_2nd_stage = FALSE;
spinlock_t lock = SPINLOCK_INIT;

/* must be locked */
static boolean_t pm_find_free_random(natural_t *random_pfn,
                                     natural_t needed_pages)
{
    natural_t start_pfn = (natural_t)(pm_region.address / CPU_PAGE_SIZE);
    natural_t start_idx = pm_random_pfn() - start_pfn;

    /*
     * since start_pfn is more like a start seed
     * we need to find the amount of free pages
     * after or before it.
     */
    natural_t run_start = 0;
    vm_size_t run_length = 0;

    /* first incrementing from randomized start_idx */
    for(natural_t idx = start_idx; idx < total_alloc_pages; idx++)
    {
        if(pm_get_state(idx) == kPMStateFree)
        {
            if(run_length == 0)
            {
                run_start = idx;
            }
            run_length++;
            if(run_length == needed_pages)
            {
                /* that is the random pfn */
                *random_pfn = run_start;
                return TRUE;
            }
        }
        else
        {
            run_length = 0;
        }
    }

    /* next decrementing from randomized start_idx */
    for(natural_t idx = start_idx; idx > 0; idx--)
    {
        if(pm_get_state(idx) == kPMStateFree)
        {
            if(run_length == 0)
            {
                run_start = idx;
            }
            run_length++;
            if(run_length == needed_pages)
            {
                /* that is the random pfn */
                *random_pfn = run_start;
                return TRUE;
            }
        }
        else
        {
            run_length = 0;
        }
    }

    return FALSE;
}

/* must be locked */
static boolean_t pm_is_free_fixed(natural_t start_idx,
                                  natural_t needed_pages,
                                  boolean_t *is_overwriting_needed,
                                  boolean_t *permanent_violation)
{
    natural_t end_idx = start_idx + needed_pages;
    if(start_idx > end_idx)
    {
        /* integer overflow */
        return FALSE;
    }

    *is_overwriting_needed = FALSE;

    /* checking if pages wanted are free */
    for(; start_idx < end_idx; start_idx++)
    {
        switch(pm_get_state(start_idx))
        {
            case kPMStateReserved:
                *permanent_violation = TRUE;
                return FALSE;
            case kPMStateAllocated:
                *is_overwriting_needed = TRUE;
                break;
            case kPMStateFree:
            default:
                break;
        }
    }

    return TRUE;
}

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

    natural_t needed_pages = (natural_t)(CPU_PAGE_ROUND_UP(size) / CPU_PAGE_SIZE);
    natural_t start_idx = 0;

    /*
     * when it is fixed then we need to choose
     * the pfn at the address choosen by
     * the caller through the address pointer
     */
    spinlock_lock(&lock);
    if(!bootstrapped)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    if((flags & PM_FLAGS_FIXED) != 0)
    {
        /* has to be aligned */
        vm_address_t page_aligned_address = CPU_PAGE_ROUND_DOWN(*address);
        vm_size_t page_aligned_size = (vm_size_t)CPU_PAGE_ROUND_DOWN((vm_address_t)size);
        vm_region_t fixed_region = {
            .address = page_aligned_address,
            .size = page_aligned_size,
        };

        if(!vm_region_fits_inside(pm_region, fixed_region))
        {
            spinlock_unlock(&lock);
            return MK_INVALID_ADDRESS;
        }

        /*
         * choosing the fixed address as the
         * start_idx instead of some random
         * address.
         */
        start_idx = (natural_t)(((vm_address_t)page_aligned_address - pm_region.address) / CPU_PAGE_SIZE);

        boolean_t overwrite_needed = FALSE;
        boolean_t permanent_violation = FALSE;
        if(!pm_is_free_fixed(start_idx, needed_pages, &overwrite_needed, &permanent_violation))
        {
            spinlock_unlock(&lock);
            return permanent_violation ? MK_MEMORY_PROTECTION_FAILURE : MK_NO_SPACE;
        }

        /*
         * when PM_FLAGS_OVERWRITE is needed
         * but not set.
         */
        if(overwrite_needed && (flags & PM_FLAGS_OVERWRITE) == 0)
        {
            spinlock_unlock(&lock);
            return MK_NO_SPACE;
        }
    }
    else
    {
        if(!pm_find_free_random(&start_idx, needed_pages))
        {
            /* no memowy :c */
            spinlock_unlock(&lock);
            return MK_RESOURCE_SHORTAGE;
        }
    }
    
    boolean_t permanent_allocation = (flags & PM_FLAGS_PERMANENT) != 0;

    /* now we set the shiii */
    pm_state_t pm_mark = permanent_allocation ? kPMStateReserved : kPMStateAllocated;
    for(natural_t j = 0; j < needed_pages; j++)
    {
        pm_set_state(start_idx + j, pm_mark);
    }

    /* exporting address of allocation */
    *address = (vm_address_t)(pm_region.address + (start_idx * CPU_PAGE_SIZE));
    spinlock_unlock(&lock);

    /* this has to happen outside the lock */
    if((flags & PM_FLAGS_PHYSICAL_ONLY) == 0 && bootstrapped_2nd_stage)
    {
        /*
         * mapping to kernel pmap if paging flag
         * is set because if it is not, it means
         * that it is meant for the pmap API,
         * since pmap actions happen when paging is
         * disabled usually.
         */
        vm_address_t end_address = *address + (needed_pages * CPU_PAGE_SIZE);
        for(vm_address_t cursor_address = *address; cursor_address < end_address; cursor_address += CPU_PAGE_SIZE)
        {
            mk_return_t mkr = pmap_enter(kernel_pmap, cursor_address, cursor_address, VM_PROT_READ | VM_PROT_WRITE, PMAP_FLAGS_WIRED);
            if(mkr != MK_SUCCESS)
            {
                return MK_FAILURE;
            }
        }
    }

    return MK_SUCCESS;
}

mk_return_t pm_deallocate(vm_address_t address,
                          vm_size_t size)
{
    if(address == VM_ADDRESS_MIN || size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    spinlock_lock(&lock);
    if(!bootstrapped)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    /*
     * checking weither the address is valid
     * in the slightest.
     */
    if(address < pm_region.address || address >= (pm_region.address + pm_region.size) || ((address - pm_region.address) % CPU_PAGE_SIZE) != 0)
    {
        spinlock_unlock(&lock);
        return MK_INVALID_ADDRESS;
    }

    /* preparing */
    natural_t page_idx = (natural_t)(address - pm_region.address / CPU_PAGE_SIZE);
    natural_t page_cnt = (natural_t)((vm_size_t)(size / CPU_PAGE_SIZE));
    natural_t end_idx = page_idx + page_cnt;
    if(page_idx > end_idx)
    {
        /* wrap around */
        spinlock_unlock(&lock);
        return MK_INVALID_ARGUMENT;
    }

    /* checking all pages */
    for(natural_t idx = page_idx; idx < end_idx; idx++)
    {
        switch(pm_get_state(idx))
        {
            case kPMStateReserved:
                spinlock_unlock(&lock);
                return MK_MEMORY_PROTECTION_FAILURE;
            case kPMStateFree:
                spinlock_unlock(&lock);
                return MK_INVALID_ADDRESS;
            case kPMStateAllocated:
            default:
                break;
        }
    }

    /* deallocating pages */
    for(natural_t idx = page_idx; idx < end_idx; idx++)
    {
        pm_set_state(idx, kPMStateFree);
    }

    spinlock_unlock(&lock);
    return MK_SUCCESS;
}

mk_return_t pm_protect(vm_address_t address,
                       vm_size_t size,
                       vm_prot_t new_protection)
{
    if(address == VM_ADDRESS_MIN || size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    spinlock_lock(&lock);
    if(!bootstrapped)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    /*
     * checking weither the address is valid
     * in the slightest.
     */
    if(address < pm_region.address || address >= (pm_region.address + pm_region.size) || ((address - pm_region.address) % CPU_PAGE_SIZE) != 0)
    {
        spinlock_unlock(&lock);
        return MK_INVALID_ADDRESS;
    }

    /* preparing */
    natural_t page_idx = (natural_t)(address - pm_region.address / CPU_PAGE_SIZE);
    natural_t page_cnt = (natural_t)((vm_size_t)(size / CPU_PAGE_SIZE));
    natural_t end_idx = page_idx + page_cnt;
    if(page_idx > end_idx)
    {
        /* wrap around */
        spinlock_unlock(&lock);
        return MK_INVALID_ARGUMENT;
    }

    /* checking all pages */
    for(natural_t idx = page_idx; idx < end_idx; idx++)
    {
        switch(pm_get_state(idx))
        {
            case kPMStateFree:
                spinlock_unlock(&lock);
                return MK_INVALID_ADDRESS;
            case kPMStateReserved:
            case kPMStateAllocated:
            default:
                break;
        }
    }

    spinlock_unlock(&lock);

    /* protecting pages */
    vm_address_t cursor_address = (page_idx * CPU_PAGE_SIZE);
    vm_address_t end_address = cursor_address + (page_cnt * CPU_PAGE_SIZE);
    for(; cursor_address < end_address; cursor_address += CPU_PAGE_SIZE)
    {
        mk_return_t mkr = pmap_enter(kernel_pmap, cursor_address, cursor_address, new_protection, PMAP_FLAGS_WIRED);
        if(mkr != MK_SUCCESS)
        {
            return MK_FAILURE;
        }
    }

    return MK_SUCCESS;
}

mk_return_t pm_bootstrap_stage2(void)
{
    /*
     * kernel mappings must include
     * physical allocations.
     */
    spinlock_lock(&lock);
    if(!bootstrapped)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }
    if(bootstrapped_2nd_stage)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    /* kernel pmap must exist */
    if(kernel_pmap == NULL)
    {
        spinlock_unlock(&lock);
        return MK_FAILURE;
    }

    /* FIXME: has to race */
    spinlock_unlock(&lock);

    /* add pfmr to kernel pmap */
    vm_address_t end_address = CPU_PAGE_ROUND_UP(pfmr_region.address + pfmr_region.size);
    for(vm_address_t address = CPU_PAGE_ROUND_DOWN(pfmr_region.address); address < end_address; address += CPU_PAGE_SIZE)
    {
        mk_return_t mkr = pmap_enter(kernel_pmap, address, address, VM_PROT_READ | VM_PROT_WRITE, PMAP_FLAGS_WIRED);
        if(mkr != MK_SUCCESS)
        {
            return MK_FAILURE;
        }
    }

    for(natural_t idx = 0; idx < (natural_t)total_alloc_pages; idx++)
    {
        pm_state_t state = pm_get_state(idx);
        switch(state)
        {
            case kPMStateAllocated:
            case kPMStateReserved:
                vm_address_t address = (vm_address_t)(pm_region.address + (idx * CPU_PAGE_SIZE));
                mk_return_t mkr = pmap_enter(kernel_pmap, address, address, VM_PROT_READ | VM_PROT_WRITE, PMAP_FLAGS_WIRED);
                if(mkr != MK_SUCCESS)
                {
                    return MK_FAILURE;
                }
                [[fallthrough]];
            case kPMStateFree:
            default:
                break;
        }
    }

    spinlock_lock(&lock);
    bootstrapped_2nd_stage = TRUE;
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
