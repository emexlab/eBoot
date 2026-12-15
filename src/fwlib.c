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

#include <fw.h>
#include <config.h>
#include <stdio.h>

void fw_put_size(uint64_t bytes,
                 bool verbose)
{
    static const char *units[] = { "B", "KiB", "MiB", "GiB", "TiB" };
    int u = 0;
    while(u < 4 && bytes >= 1024 && (bytes % 1024 == 0 || bytes >= 1024 * 10))
    {
        bytes /= 1024;
        u++;
    }
    if(verbose)
    {
        verbosef("%lu %s", bytes, units[u]);
    }
    else
    {
        printf("%lu %s", bytes, units[u]);
    }
}

static uint32_t crc_table[256];
static int crc_ready;

uint32_t fw_crc32_update(uint32_t crc,
                         const void *data,
                         uint64_t len)
{
    const uint8_t *p = data;

    if(!crc_ready)
    {
        for(uint32_t i = 0; i < 256; i++)
        {
            uint32_t c = i;
            for(int k = 0; k < 8; k++)
            {
                c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
            }
            crc_table[i] = c;
        }
        crc_ready = 1;
    }

    crc = ~crc;
    while(len--)
    {
        crc = crc_table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    }

    return ~crc;
}

void fw_jump(uint64_t entry,
             void *boot_header,
             void *eboot_header)
{
    register uint64_t r0 __asm__("r0") = (uint64_t)boot_header;
    register uint64_t r1 __asm__("r1") = (uint64_t)eboot_header;

    /*
     * for safety reasons this has to stay assembly
     * since this is handoff into a other img4
     * payload basically, which is a separate file
     * when SecureROM uses a other call convention
     * than the img4 payload then it would clash so
     * this protects from exactly that.
     */
    __asm__ __volatile__(
        "b %2"
        :
        : "r"(r0), "r"(r1), "r"(entry)
        : "memory"
    );

    __builtin_unreachable();
}
