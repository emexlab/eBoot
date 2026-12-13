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

/* RCFG (Read-Only Configuration (OTP)) */
#define EMEX64_SYSCFG_RCFG_REG_MVER         0x00
#define EMEX64_SYSCFG_RCFG_REG_ECID         0x08
#define EMEX64_SYSCFG_RCFG_REG_CPID         0x10
#define EMEX64_SYSCFG_RCFG_REG_BDID         0x18
#define EMEX64_SYSCFG_RCFG_REG_CPRO         0x20
#define EMEX64_SYSCFG_RCFG_REG_CSEC         0x28
#define EMEX64_SYSCFG_RCFG_REG_CEPO         0x30
#define EMEX64_SYSCFG_RCFG_REG_SDOM         0x38
#define EMEX64_SYSCFG_RCFG_REG_CPRV         0x40

/* WCFG (Writable Configuration) */
#define EMEX64_SYSCFG_WCFG_REG_LOCK         0x00
#define EMEX64_SYSCFG_WCFG_REG_SRNM         0x08
#define EMEX64_SYSCFG_WCFG_REG_OBSN         0x18
#define EMEX64_SYSCFG_WCFG_REG_MODL         0x38
#define EMEX64_SYSCFG_WCFG_REG_REGN         0x48
#define EMEX64_SYSCFG_WCFG_REG_BREV         0x50
#define EMEX64_SYSCFG_WCFG_REG_WMAC         0x58
#define EMEX64_SYSCFG_WCFG_REG_BMAC         0x60
#define EMEX64_SYSCFG_WCFG_REG_EMAC         0x68
#define EMEX64_SYSCFG_WCFG_REG_DCLR         0x70
#define EMEX64_SYSCFG_WCFG_REG_CSRL         0x78

#define SYSCFG_CHIPSET_STR_LEN    10u

/*
 * the shit that makes sure new SecureROM/eBoot
 * can run on old hardware.
 */
static volatile uintptr_t __probe_recover_pc = 0;
static void __syscfg_existance_exception_handler(struct fw_frame *frame)
{
    frame->pc = __probe_recover_pc;
    __probe_recover_pc = 0;
    fw_cr_write(FW_CR_CREXC, 0);
}

static bool __syscfg_exists = false;
static bool __syscfg_probe_syscfg(void)
{
    /* the recovery fishhook =3 */
    __probe_recover_pc = (uintptr_t)&&fault;

    /* the probe it self */
    __asm__ volatile goto("" : : : "memory" : fault);
    (void)mmio_read64(EMEX64_SYSCFG_BASE);
    __probe_recover_pc = 0;
    return true;

fault:
    /* definetly does not exist */
    return false;
}

static bool __syscfg_probed = false;
static bool __syscfg_init(void)
{
    /* check if test was done already */
    if(__syscfg_probed)
    {
        return __syscfg_exists;
    }

    /* arming existance */
    __syscfg_probed = true;

    /* swapping handler */
    interrupt_handler_t old_handler = interrupt_get_handler(EMEX64_IC_IRQ_EXCEPTION);
    interrupt_unregister_handler(EMEX64_IC_IRQ_EXCEPTION);
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, __syscfg_existance_exception_handler);

    /* probing existance of mapping */
    __syscfg_exists = __syscfg_probe_syscfg();

    /* reswapping */
    interrupt_unregister_handler(EMEX64_IC_IRQ_EXCEPTION);
    if(old_handler != NULL)
    {
        interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, old_handler);
    }

    return __syscfg_exists;
}

/*
 * the API.
 */
uint64_t syscfg_get_mapping_version(void)
{
    __syscfg_init();
    if(!__syscfg_exists)
    {
        return mmio_read64(EMEX64_SYSCFG_BASE + EMEX64_SYSCFG_RCFG_REG_MVER);
    }

    /* before syscfg there was no syscfg imagine OWO */
    return 0;
}

uint64_t syscfg_get_ecid(void)
{
    if(__syscfg_init())
    {
        return mmio_read64(EMEX64_SYSCFG_BASE + EMEX64_SYSCFG_RCFG_REG_ECID);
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
        return (uint16_t)(mmio_read64(EMEX64_SYSCFG_BASE + EMEX64_SYSCFG_RCFG_REG_CPID) & 0xFFFFULL);
    }
    return (uint16_t)(mmio_read64(EMEX64_CPUID_REG_MODEL) & 0xFFFFULL);
}

uint32_t syscfg_get_bdid(void)
{
    if(__syscfg_init())
    {
        return (uint16_t)(mmio_read64(EMEX64_SYSCFG_BASE + EMEX64_SYSCFG_RCFG_REG_BDID) & 0xFFFFULL);
    }
    return 0x0;
}

SCChipProductionType syscfg_get_cpro(void)
{
    if(__syscfg_init())
    {
        return (SCChipProductionType)mmio_read64(EMEX64_SYSCFG_BASE + EMEX64_SYSCFG_RCFG_REG_CPRO);
    }
    return kSCChipProductionTypeProduction;
}

SCChipSecurityEnforcement syscfg_get_csec(void)
{
    if(__syscfg_init())
    {
        return (SCChipSecurityEnforcement)mmio_read64(EMEX64_SYSCFG_BASE + EMEX64_SYSCFG_RCFG_REG_CSEC);
    }
    return (kSCChipSecurityEnforcementCodeSignature | kSCChipSecurityEnforcementNonce);
}

uint64_t syscfg_get_cepo(void)
{
    if(__syscfg_init())
    {
        return mmio_read64(EMEX64_SYSCFG_BASE + EMEX64_SYSCFG_RCFG_REG_CEPO);
    }
    return 0x0;
}

uint64_t syscfg_get_cprv(void)
{
    if(__syscfg_init())
    {
        return mmio_read64(EMEX64_SYSCFG_BASE + EMEX64_SYSCFG_RCFG_REG_CPRV);
    }
    return 0x0;
}

void syscfg_lock(void)
{
    if(__syscfg_init())
    {
        verbosef("[%T:Syscfg] locking write access");
        return mmio_write64(EMEX64_SYSCFG_BASE + EMEX64_SYSCFG_WCFG_REG_LOCK + EMEX64_PAGE_SIZE, 0x1);
    }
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
    buf[pos++] = 'a';
    buf[pos++] = 'p';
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
