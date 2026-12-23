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
#include <mk/init.h>

extern const initcall_t __initcall_start[];
extern const initcall_t __initcall1_start[];
extern const initcall_t __initcall3_start[];
extern const initcall_t __initcall6_start[];
extern const initcall_t __initcall_end[];

static mk_return_t run_range(const initcall_t *start,
                             const initcall_t *end)
{
    for(uintptr_t p = (uintptr_t)start; p < (uintptr_t)end; p += sizeof(initcall_t))
    {
        initcall_t fn = *(const initcall_t *)p;
        if(fn)
        {
            mk_return_t mkr = fn();
            if(mkr != MK_SUCCESS)
            {
                return mkr;
            }
        }
    }
    return MK_SUCCESS;
}

mk_return_t do_early_initcalls(void)
{
    return run_range(__initcall_start, __initcall1_start);
}

mk_return_t do_initcalls(void)
{
    static const initcall_t *const levels[] = {
        __initcall1_start,
        __initcall3_start,
        __initcall6_start,
        __initcall_end,
    };

    for(size_t i = 0; i < (sizeof(levels) / sizeof(levels[0])) - 1; i++)
    {
        mk_return_t mkr = run_range(levels[i], levels[i + 1]);
        if(mkr != MK_SUCCESS)
        {
            return mkr;
        }
    }
    return MK_SUCCESS;
}
