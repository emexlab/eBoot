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

mk_return_t vm_map_allocate(vm_map_t *map)
{
    (void)map;
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_allocate(vm_map_t map,
                        vm_address_t *address,
                        vm_size_t size,
                        vm_flags_t flags)
{
    (void)map;
    (void)address;
    (void)size;
    (void)flags;
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_deallocate(vm_map_t map,
                          vm_address_t address,
                          vm_size_t size)
{
    (void)map;
    (void)address;
    (void)size;
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_protect(vm_map_t map,
                       vm_address_t address,
                       vm_size_t size,
                       boolean_t set_maximum,
                       vm_prot_t new_protection)
{
    (void)map;
    (void)address;
    (void)size;
    (void)set_maximum;
    (void)new_protection;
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
