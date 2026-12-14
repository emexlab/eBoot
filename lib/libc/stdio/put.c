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
#include <string.h>

#define PUT_SINK_ARRAY_MAX  8

struct put_sink put_sink_array[PUT_SINK_ARRAY_MAX];
bool put_sink_enabled_map[PUT_SINK_ARRAY_MAX];

__libc_export void __putc_always(int c)
{
    for(int put_sink_array_idx = 0; put_sink_array_idx < PUT_SINK_ARRAY_MAX; put_sink_array_idx++)
    {
        if(put_sink_enabled_map[put_sink_array_idx] && put_sink_array[put_sink_array_idx].always)
        {
            put_sink_array[put_sink_array_idx].fn(c);
        }
    }
}

void putc(int c)
{
    for(int put_sink_array_idx = 0; put_sink_array_idx < PUT_SINK_ARRAY_MAX; put_sink_array_idx++)
    {
        if(put_sink_enabled_map[put_sink_array_idx])
        {
            put_sink_array[put_sink_array_idx].fn(c);
        }
    }
}

void puts(const char *s)
{
    while(*s)
    {
        putc(*s++);
    }
}

int put_register(struct put_sink sink)
{
    int put_sink_array_idx = PUT_REGISTERATION_FAILED;
    for(int put_sink_array_idx_cursor = 0; put_sink_array_idx_cursor < PUT_SINK_ARRAY_MAX; put_sink_array_idx_cursor++)
    {
        if(!put_sink_enabled_map[put_sink_array_idx_cursor])
        {
            put_sink_enabled_map[put_sink_array_idx_cursor] = true;
            put_sink_array_idx = put_sink_array_idx_cursor;
            break;
        }
    }

    /* did we found a index? =3*/
    if(put_sink_array_idx == PUT_REGISTERATION_FAILED)
    {
        /* nop =< */
        return PUT_REGISTERATION_FAILED;
    }

    memcpy(&put_sink_array[put_sink_array_idx], &sink, sizeof(sink));
    return put_sink_array_idx;
}

void put_unregister(int idx)
{
    if(!put_sink_enabled_map[idx])
    {
        __builtin_trap();
    }
    put_sink_enabled_map[idx] = false;
}
