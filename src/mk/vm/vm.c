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
#include <sys/rand.h>
#include <arch/cpu.h>
#include <mk/vm/vm.h>
#include <mk/vm/vm_asid.h>
#include <mk/spinlock.h>

vm_map_t kernel_vm_map = NULL;

static mk_return_t mk_vm_map_main_handler(kobject_t *karr,
                                          ObjEvent event,
                                          uint64_t value)
{
    (void)value;

    /* handle size request */
    if(karr == NULL)
    {
        return (mk_return_t)sizeof(struct vm_map);
    }

    /* get our vm_map kobj =3 */
    vm_map_t map = (vm_map_t)karr[0];

    switch(event)
    {
        case kObjEventInit:
        {
            verbosef("[%T:MKVMMap:Init] initializing vm_map @ %p\n", map);
            vm_asid_t asid = VM_ASID_MIN;
            mk_return_t mkr = vm_asid_generate(&asid);
            if(mkr != MK_SUCCESS)
            {
                verbosef("[%T:MKVMMap:Init] failed to generate vm_map @ %p: %s\n", map, mk_error_string(mkr));
                return MK_FAILURE;
            }
            verbosef("[%T:MKVMMap:Init] using address space identifier %d for vm_map @ %p\n", asid, map);
            if(asid == 0)
            {
                /* kernel pmap is needed */
                mkr = kobject_retain((kobject_t)kernel_pmap);
                if(mkr != MK_SUCCESS)
                {
                    verbosef("[%T:MKVMMap:Init] failed to set kernel pmap for vm_map @ %p: %s\n", map->pmap, mk_error_string(mkr));
                    return MK_FAILURE;
                }
                map->pmap = kernel_pmap;
                verbosef("[%T:MKVMMap:Init] set kernel pmap @ %p for vm_map @ %p\n", map->pmap, map);
            }
            else
            {
                mkr = pmap_allocate(&map->pmap, asid);
                if(mkr != MK_SUCCESS)
                {
                    verbosef("[%T:MKVMMap:Init] failed to allocate pmap for vm_map @ %p: %s\n", map, mk_error_string(mkr));
                    return MK_FAILURE;
                }
                verbosef("[%T:MKVMMap:Init] allocate pmap @ %p for vm_map @ %p\n", map->pmap, map);
            }
            return MK_SUCCESS;
        }
        case kObjEventCopy:
        case kObjEventSnapshot:
            return MK_NOT_SUPPORTED;
        case kObjEventDeinit:
            kobject_release((kobject_t)map->pmap);
            verbosef("[%T:MKVMMap:Deinit] deinitializing vm_map @ %p\n", map);
            [[fallthrough]];
        case kObjEventInvalidate:
        case kObjEventUnregister:
        case kObjEventNone:
        default:
            return MK_SUCCESS;
    }
}

vm_size_t vm_page_size(void)
{
    return (vm_size_t)CPU_PAGE_SIZE;
}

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

    vm_map_t new_map;
    mk_return_t mkr = kobject_allocate((kobject_t*)&new_map, mk_vm_map_main_handler);
    if(mkr != MK_SUCCESS)
    {
        return MK_INVALID_ARGUMENT;
    }
    *map = new_map;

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

    /* need kernel vm map */
    if(kobject_allocate((kobject_t*)&kernel_vm_map, mk_vm_map_main_handler) != MK_SUCCESS)
    {
        return MK_FAILURE;
    }

    return MK_SUCCESS;
}
