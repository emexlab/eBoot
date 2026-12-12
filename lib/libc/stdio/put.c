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
#include <stdbool.h>

static put_fn putc_fn = NULL;
static put_fn putc2_fn = NULL;

__libc_export void __putc_always(int c)
{
    if(putc_fn != NULL)
    {
        putc_fn(c);
    }
}

void putc(int c)
{
    /*
     * the one time defensive programming
     * would make the code less clean
     * lmfao.
     */
    if(putc_fn != NULL)
    {
        putc_fn(c);
    }

    if(putc2_fn != NULL)
    {
        putc2_fn(c);
    }
}

void puts(const char *s)
{
    while(*s)
    {
        putc(*s++);
    }
}

void put_set(put_fn fn)
{
    putc_fn = fn;
}

void put2_set(put_fn fn)
{
    putc2_fn = fn;
}
