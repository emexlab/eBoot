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
#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>
#include "platform.h"

#define PLATFORM_CHIPSET_STR_LEN    10u

uint64_t platform_get_ecid(void)
{
    return mmio_read64(EMEX64_CPUID_REG_ECID);
}

uint16_t platform_get_cpid(void)
{
    /*
     * prior it defaulted to 0x2400
     * in img4 device struct which is wrong,
     * it shall be 0x2500 as of this day
     * writing the comment here. =3
     */
    return (uint16_t)(mmio_read64(EMEX64_CPUID_REG_MODEL) & 0xFFFFULL);
}

/* im lazy, dont wanna write vnsprintf type of shit... */
static char *platform_format_chipset_str(char *buf,
                                         size_t size,
                                         uint16_t cpid)
{
    if(buf == NULL || size < PLATFORM_CHIPSET_STR_LEN)
    {
        return NULL;
    }

    char digits[5];
    size_t n = 0;
    uint16_t v = cpid;

    do
    {
        digits[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while(v != 0);

    while(n < 4)
    {
        digits[n++] = '0';
    }

    size_t pos = 0;
    buf[pos++] = 'e';
    buf[pos++] = '6';
    buf[pos++] = '4';
    while(n > 0)
    {
        buf[pos++] = digits[--n];
    }
    buf[pos++] = 'a';
    buf[pos++] = 'p';
    buf[pos] = '\0';

    return buf;
}

static char chipset_buf[PLATFORM_CHIPSET_STR_LEN];
static char *chipset_str = NULL;
const char *platform_get_chipset_str(void)
{
    if(chipset_str != NULL)
    {
        return chipset_str;
    }

    /* format is e64<cpid>ap */
    uint16_t cpid = platform_get_cpid();

    chipset_str = platform_format_chipset_str(chipset_buf, sizeof(chipset_buf), cpid);
    return chipset_str;
}
