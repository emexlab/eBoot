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
#include <mk/mm/slab.h>
#include <mk/vm/vm.h>
#include <mk/vm/vm_asid.h>
#include <mk/spinlock.h>

mk_return_t vm_allocate(vm_map_t map,
                        vm_address_t *address,
                        vm_size_t size,
                        vm_flags_t flags)
{
    if(map == NULL || address == NULL || size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* reject unknown flags */
    if((flags & ~VM_FLAGS_ALL) != 0)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* flag sanity checks */
    vm_flags_t placement = flags & (VM_FLAGS_FIXED | VM_FLAGS_ANYWHERE);
    if(placement == 0)
    {
        flags |= VM_FLAGS_ANYWHERE;
    }
    else if(placement == (VM_FLAGS_FIXED | VM_FLAGS_ANYWHERE))
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * if the flags say fixed then we need
     * to perform additional sanity checks.
     */
    kobject_lock((kobject_t)map);
    if((flags & VM_FLAGS_FIXED) != 0)
    {
        /* simple wrap around check */
        vm_address_t start_address = *address;
        vm_address_t end_address = start_address + size;
        if(end_address < start_address)
        {
            kobject_unlock((kobject_t)map);
            return MK_INVALID_ARGUMENT;
        }

        /*
         * the allocation can never be outside
         * of these bounds.
         */
        if(start_address < map->minimum_address ||
           end_address > map->maximum_address)
        {
            kobject_unlock((kobject_t)map);
            return MK_DENIED;
        }

        /*
         * fixed can never cross certain virtual
         * memory protections, so we have to scan
         * prior registered memory entries.
         */
        boolean_t overwrite_set = ((flags & VM_FLAGS_OVERWRITE) != 0);
        vm_map_entry_t entry = map->entries;
        while(entry != NULL)
        {
            /*
             * checking with OR since the virtual memory allocation
             * just has to affect the mapping.. not just cover it.
             */
            if(entry->mapping.virtual_coord.start_address > start_address ||
               entry->mapping.virtual_coord.end_address < end_address)
            {
                /*
                 * allocation does not affect the mapping
                 * in the slightest.
                 */
                entry = entry->next;
                continue;
            }

            if(!overwrite_set)
            {
                /* not overwriting */
                kobject_unlock((kobject_t)map);
                return MK_NO_SPACE;
            }

            /*
             * now we check the permissions of the virtual
             * map entry.
             */
            if((entry->current_protection & VM_PROT_NOCHANGE) == 0)
            {
                entry = entry->next;
                continue;
            }

            /* protection was violated */
            kobject_unlock((kobject_t)map);
            return MK_MEMORY_PROTECTION_FAILURE;
        }
    }

    /* WIP */
    kobject_unlock((kobject_t)map);
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_deallocate(vm_map_t map,
                          vm_address_t address,
                          vm_size_t size)
{
    if(map == NULL || size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * bounds check, otherwise a attacker
     * could wrap around and exploit.
     */
    vm_address_t start_address = address;
    vm_address_t end_address = start_address + size;
    if(end_address < start_address)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* WIP */
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_protect(vm_map_t map,
                       vm_address_t address,
                       vm_size_t size,
                       boolean_t set_maximum,
                       vm_prot_t new_protection)
{
    if(map == NULL || size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * bounds check, otherwise a attacker
     * could wrap around and exploit.
     */
    vm_address_t start_address = address;
    vm_address_t end_address = start_address + size;
    if(end_address < start_address)
    {
        return MK_INVALID_ARGUMENT;
    }

    (void)set_maximum;
    (void)new_protection;

    /* WIP */
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_bootstrap(void)
{
    /*
     * we need the kernel pmap first
     * to bootstrap kernel_vm_map.
     */
    if(kernel_pmap == NULL)
    {
        /*
         * yeah, you tried to bootstrap vm
         * before pmap.
         */
        return MK_POLICY;
    }

    /* creating kernel vm_map */
    vm_region_t phys_region = pmap_get_physical_region();
    if(vm_map_allocate(&kernel_vm_map, phys_region.address, phys_region.address + phys_region.size) != MK_SUCCESS)
    {
        return MK_FAILURE;
    }

    return MK_SUCCESS;
}
