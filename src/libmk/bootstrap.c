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
#include <sys/libmk/bootstrap.h>
#include <sys/mm/pm.h>
#include <sys/mm/pmap.h>
#include <sys/mm/slab.h>
#include <sys/vm/vm.h>

typedef mk_return_t (*mk_bootstrap_fn_t)(void);

static mk_bootstrap_fn_t strap[] = {
    /* physical memory primitives */
    pm_bootstrap,
    slab_bootstrap,
    pmap_bootstrap,

    /* virtual memory primitives */
    vm_bootstrap,
};

mk_return_t mk_bootstrap(void)
{
    /*
     * straps every subsystem
     * that is in the strap array.
     */
    mk_return_t mkr;
    for(int i = 0; i < (int)(sizeof(strap) / sizeof(mk_bootstrap_fn_t)); i++)
    {
        mkr = strap[i]();
        if(mkr != MK_SUCCESS)
        {
            return MK_FAILURE;
        }
    }
    return MK_SUCCESS;
}
