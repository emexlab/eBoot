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
#include <mk/bootstrap.h>
#include <mk/mm/pm.h>
#include <mk/mm/pmap.h>
#include <mk/mm/slab.h>
#include <mk/vm/vm.h>
#include <mk/init.h>

typedef mk_return_t (*mk_bootstrap_fn_t)(void);

static mk_bootstrap_fn_t strap[] = {
    /* physical memory primitives */
    pm_bootstrap,
    slab_bootstrap,
    pmap_bootstrap,

    /* drivers before virtual memory */
    do_early_initcalls,

    /* virtual memory primitives */
    vm_bootstrap,

    /* drivers */
    do_initcalls,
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

static mk_return_t test(void)
{
    verbosef("mrawww!\n");
    return MK_SUCCESS;
}
early_initcall(test);
