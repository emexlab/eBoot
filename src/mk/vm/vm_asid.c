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

#include <stddef.h>
#include <mk/atomic.h>
#include <mk/vm/vm_asid.h>

static uint32_t __vm_asid_counter = 0;

/* very blunt */
static inline uint32_t __vm_asid_gib_next(void)
{
    return cpu_atomic_fetch_add_rlx_u32(&__vm_asid_counter, 1);
}

mk_return_t vm_asid_generate(vm_asid_t *asid)
{
    if(asid == NULL)
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * counter cannot be bigger than
     * ASID.
     */
    uint32_t next = __vm_asid_gib_next();
    if(next > UINT16_MAX)
    {
        return MK_POLICY;
    }

    /* exporting valid ASID */
    *asid = (uint16_t)(next & 0x00FF);

    return MK_SUCCESS;
}
