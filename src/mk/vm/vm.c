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
    if((flags & VM_FLAGS_FIXED) != 0)
    {
        /* simple wrap around check */
        vm_address_t start_address = *address;
        vm_address_t end_address = start_address + size;
        if(end_address < start_address)
        {
            return MK_INVALID_ARGUMENT;
        }

        /*
         * the allocation can never be outside
         * of these bounds.
         */
        if(start_address < map->minimum_address ||
           end_address > map->maximum_address)
        {
            return MK_DENIED;
        }
    }

    /* WIP */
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
