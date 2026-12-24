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

#pragma once

#include <mk/vm/vm_address.h>
#include <mk/vm/vm_size.h>
#include <mk/types.h>
#include <arch/cpu.h>

typedef struct {
    vm_address_t start_address;
    vm_address_t end_address;
} vm_mapping_coord_t;

typedef struct {
    vm_mapping_coord_t physical_coord;
    vm_mapping_coord_t virtual_coord;
    vm_size_t size;
} vm_mapping_t;

static inline boolean_t vm_mapping_make_with_ptr(vm_address_t physical_address,
                                                 vm_address_t virtual_address,
                                                 vm_size_t size,
                                                 vm_mapping_t *mapping)
{
    if(mapping == NULL)
    {
        return FALSE;
    }

    /*
     * first align all that shit to the
     * page size.
     */
    physical_address = CPU_PAGE_ROUND_DOWN(physical_address);
    virtual_address = CPU_PAGE_ROUND_DOWN(virtual_address);
    size = CPU_PAGE_ROUND_UP(size);

    /* next we have to validate the bounds */
    vm_address_t end_physical_address = physical_address + size;
    vm_address_t end_virtual_address = virtual_address + size;
    if(physical_address > end_physical_address ||
       virtual_address > end_virtual_address)
    {
        /* wraps around */
        return FALSE;
    }

    /* making the mapping */
    *mapping = (vm_mapping_t){
        { physical_address, end_virtual_address },
        { virtual_address, end_virtual_address },
        .size = size,
    };

    return TRUE;
}
