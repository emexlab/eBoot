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

#include <sys/vm/vm.h>
#include <sys/rand.h>

mk_return_t vm_map_allocate(vm_map_t *map,
                            vm_address_t minimum_address,
                            vm_address_t maximum_address)
{
    if(map == NULL)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* bounds check so logic makes sense x3 */
    if(maximum_address < minimum_address)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* WIP */
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_allocate(vm_map_t map,
                        vm_address_t *address,
                        vm_size_t size,
                        vm_flags_t flags)
{
    if(map == NULL || address == NULL || size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * bounds check, otherwise a attacker
     * could wrap around and exploit.
     */
    vm_address_t start_address = *address;
    vm_address_t end_address = start_address + size;
    if(end_address < start_address)
    {
        return MK_INVALID_ARGUMENT;
    }

    if(flags == 0)
    {
        /* by default we pick those */
        flags = VM_FLAGS_ANYWHERE;
    }

    /*
     * if the flags say fixed then we need
     * to check if it is within the bounds
     * of the VM.
     */
    if((flags & VM_FLAGS_FIXED) == VM_FLAGS_FIXED &&
       (start_address < map->minimum_address ||
        end_address > map->maximum_address))
    {
        return MK_DENIED;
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

    return MK_SUCCESS;
}
