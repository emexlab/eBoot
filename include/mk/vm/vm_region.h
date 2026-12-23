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

typedef struct {
    vm_address_t address;
    vm_size_t size;
} vm_region_t;

static inline vm_region_t vm_region_make(vm_address_t address,
                                         vm_size_t size)
{
    return (vm_region_t){
        .address = address,
        .size = size,
    };
}

static inline boolean_t vm_region_fits_inside(vm_region_t boundary,
                                              vm_region_t tofit)
{
    vm_address_t boundary_end_address = boundary.address + boundary.size;
    vm_address_t tofit_end_address = tofit.address + tofit.size;
    if(boundary_end_address < boundary.address ||
       tofit_end_address < tofit.address ||
       tofit.address < boundary.address ||
       boundary_end_address < tofit_end_address)
    {
        /* they do not  fit */
        return false;
    }
    return true;
}
