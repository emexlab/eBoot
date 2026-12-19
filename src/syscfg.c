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
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <interrupt.h>
#include <syscfg.h>
#include <exc.h>
#include <sys/pack.h>

#define SYSCFG_CHIPSET_STR_LEN    10u

static bool __syscfg_exists = false;
static bool __syscfg_probed = false;
static bool __syscfg_init(void)
{
    /* check if test was done already */
    if(__syscfg_probed)
    {
        return __syscfg_exists;
    }
    __syscfg_probed = true;
    __syscfg_exists = exception_phys_addr_is_readable(EMEX64_SYSCFG_BASE);
    return __syscfg_exists;
}

/*
 * the API.
 */
uint64_t syscfg_get_mapping_version(void)
{
    if(__syscfg_init())
    {
        return mmio_read64(EMEX64_SYSCFG_RCFG_REG_MVER);
    }

    /* before syscfg there was no syscfg imagine OWO */
    return 0;
}

uint64_t syscfg_get_ecid(void)
{
    if(__syscfg_init())
    {
        return mmio_read64(EMEX64_SYSCFG_RCFG_REG_ECID);
    }
    return mmio_read64(EMEX64_CPUID_REG_ECID);
}

uint16_t syscfg_get_cpid(void)
{
    /*
     * prior it defaulted to 0x2400
     * in img4 device struct which is wrong,
     * it shall be 0x2500 as of this day
     * writing the comment here. =3
     */
    if(__syscfg_init())
    {
        return (uint16_t)(mmio_read64(EMEX64_SYSCFG_RCFG_REG_CPID) & 0xFFFFULL);
    }
    return (uint16_t)(mmio_read64(EMEX64_CPUID_REG_MODEL) & 0xFFFFULL);
}

uint32_t syscfg_get_bdid(void)
{
    if(__syscfg_init())
    {
        return (uint16_t)(mmio_read64(EMEX64_SYSCFG_RCFG_REG_BDID) & 0xFFFFFFFFULL);
    }
    return 0x0;
}

SCChipProductionType syscfg_get_cpro(void)
{
    if(__syscfg_init())
    {
        return (SCChipProductionType)mmio_read64(EMEX64_SYSCFG_RCFG_REG_CPRO);
    }
    return kSCChipProductionTypeProduction;
}

SCChipSecurityEnforcement syscfg_get_csec(void)
{
    if(__syscfg_init())
    {
        return (SCChipSecurityEnforcement)mmio_read64(EMEX64_SYSCFG_RCFG_REG_CSEC);
    }
    return (kSCChipSecurityEnforcementCodeSignature | kSCChipSecurityEnforcementNonce);
}

uint64_t syscfg_get_cepo(void)
{
    if(__syscfg_init())
    {
        return mmio_read64(EMEX64_SYSCFG_RCFG_REG_CEPO);
    }
    return 0x0;
}

uint64_t syscfg_get_cprv(void)
{
    if(__syscfg_init())
    {
        return mmio_read64(EMEX64_SYSCFG_RCFG_REG_CPRV);
    }
    return 0x0;
}

void syscfg_lock(void)
{
    if(__syscfg_init())
    {
        mmio_write64(EMEX64_SYSCFG_WCFG_REG_LOCK, 0x1);
        if(mmio_read64(EMEX64_SYSCFG_WCFG_REG_LOCK) == 0x1)
        {
            verbosef("[%T:Syscfg] successfully locked\n");
        }
        else
        {
            printf("[%T:Syscfg] failed to lock\n");
        }
        return;
    }
}

static char srnm_buf[19];
const char *syscfg_get_srnm(void)
{
    if(__syscfg_init())
    {
        uint64_t parts[2] = {
            mmio_read64(EMEX64_SYSCFG_WCFG_REG_SRNM),
            mmio_read64(EMEX64_SYSCFG_WCFG_REG_SRNM + 0x08),
        };

        if(parts[0] == 0x0 && parts[1] == 0x0)
        {
            return NULL;
        }

        /* unpack, packed strings */
        char out_a[10];
        int32_t len = unpack_name(parts[0], out_a, (int32_t)sizeof(out_a));
        if(len == -1)
        {
            return NULL;
        }

        char out_b[10];
        len = unpack_name(parts[1], out_b, (int32_t)sizeof(out_b));
        if(len == -1)
        {
            return NULL;
        }

        snprintf(srnm_buf, sizeof(srnm_buf), "%s%s", out_a, out_b);
        return srnm_buf;
    }
    return NULL;
}

/* im lazy, dont wanna write vnsprintf type of shit... */
static char *__syscfg_format_chipset_str(char *buf,
                                         size_t size,
                                         uint16_t cpid)
{
    if(buf == NULL || size < SYSCFG_CHIPSET_STR_LEN)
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
    buf[pos] = '\0';

    return buf;
}

static char chipset_buf[SYSCFG_CHIPSET_STR_LEN];
static char *chipset_str = NULL;
const char *syscfg_get_chipset_str(void)
{
    if(chipset_str != NULL)
    {
        return chipset_str;
    }

    /* format is e64<cpid>ap */
    uint16_t cpid = syscfg_get_cpid();

    chipset_str = __syscfg_format_chipset_str(chipset_buf, sizeof(chipset_buf), cpid);
    return chipset_str;
}
