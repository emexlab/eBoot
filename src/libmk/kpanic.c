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
#include <stdarg.h>
#include <sys/libmk/kpanic.h>
#include <sys/mm/pm.h>
#include <exc.h>

[[noreturn]] void kpanic(const char *fmt, ...)
{
    vm_address_t address;
    mk_return_t mkr = pm_allocate(&address, KPANIC_BUF_SIZE);
    if(mkr != MK_SUCCESS)
    {
        /* fuck */
        __builtin_trap();
    }

    /* building panic string */
    char *buf = (char*)address;
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(buf, KPANIC_BUF_SIZE, fmt, ap);
    va_end(ap);

    panic(buf);
}
