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

#include <mk/mm/slab.h>
#include <mk/mm/pm.h>
#include <string.h>

/*
 * for now we just bluntely allocate a
 * page per slab allocation so we can later
 * make the proper API with ease.
 */
mk_return_t slab_allocate(vm_address_t *address,
                          vm_size_t size)
{
    return pm_allocate(address, size);
}

mk_return_t slab_callocate(vm_address_t *address,
                           vm_size_t count,
                           vm_size_t size)
{
    size = count * size;
    mk_return_t mkr = pm_allocate(address, size);
    if(mkr != MK_SUCCESS)
    {
        return mkr;
    }
    /* calloc always zeros out */
    memset((void*)address, 0, (size_t)size);
    return mkr;
}

mk_return_t slab_deallocate(vm_address_t address)
{
    return pm_deallocate(address);
}

mk_return_t slab_bootstrap(void)
{
    return MK_SUCCESS;
}
