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
#include <memory.h>
#include <arch/emex64/mmio.h>

int dram_init(uint64_t *base_out,
              uint64_t *size_out,
              uint64_t *eye_out)
{
    uint64_t base = mmio_read64(EMEX64_MC_REG_DRAM_BASE);
    uint64_t size = mmio_read64(EMEX64_MC_REG_SIZE);
    uint64_t ctrl = 0;

    if(size == 0)
    {
        return -1;
    }

    ctrl |= EMEX64_MC_CTRL_PWR_EN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & EMEX64_MC_STAT_PWR_OK)) {}

    ctrl |= EMEX64_MC_CTRL_PLL_EN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & EMEX64_MC_STAT_PLL_LOCKED)) {}

    ctrl |= EMEX64_MC_CTRL_ZQ_CAL;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & EMEX64_MC_STAT_ZQ_DONE)) {}

    const uint64_t pattern = 0x55AA33CC0F0FF0F0ULL;
    mmio_write64(EMEX64_MC_REG_DRAM_TIMING, EMEX64_MC_TIMING_PACK(14, 14, 14, 32));
    mmio_write64(EMEX64_MC_REG_DRAM_PATTERN, pattern);

    ctrl |= EMEX64_MC_CTRL_EYE_TRAIN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);

    uint64_t st;
    do
    {
        st = mmio_read64(EMEX64_MC_REG_DRAM_STATUS);
        if(st & EMEX64_MC_ERR_MASK)
        {
            return -2;
        }
    } while(!(st & EMEX64_MC_STAT_TRAIN_DONE));

    uint64_t eye = mmio_read64(EMEX64_MC_REG_DRAM_EYE);
    uint32_t expected_sig = (uint32_t)((pattern ^ (pattern >> 32)) * 0x9E3779B1U);
    if((uint32_t)eye != expected_sig)
    {
        return -3;
    }

    ctrl |= EMEX64_MC_CTRL_DRAM_EN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & EMEX64_MC_STAT_READY)) {}
    mmio_write64(EMEX64_MC_REG_DRAM_LOCK, 1);

    volatile uint64_t *dram = (volatile uint64_t *)base;
    for(uint32_t bit = 0; bit < 64; bit++)
    {
        uint64_t pat = 1ULL << bit;
        dram[0] = pat;
        dram[1] = ~pat;
        if(dram[0] != pat || dram[1] != ~pat)
        {
            return -4;
        }
    }
    dram[0] = 0;
    dram[1] = 0;

    *base_out = base;
    *size_out = size;
    *eye_out = eye;
    return 0;
}

bool memory_bootstrap(void)
{
    /*
     * no matter what stage we are in
     * DRAM must be alive, but usually
     * it is LLB bringing it to life.
     */
    uint64_t ctrl = mmio_read64(EMEX64_MC_REG_DRAM_CTRL);
    if((ctrl & EMEX64_MC_CTRL_DRAM_EN) != EMEX64_MC_CTRL_DRAM_EN)
    {
        uint64_t dram_base = 0;
        uint64_t dram_size = 0;
        uint64_t dram_eye = 0;
        int dram_rc = dram_init(&dram_base, &dram_size, &dram_eye);
        if(dram_rc != 0)
        {
            printf("[%T:MemoryIO] DRAM training failed (%d, status=0x%llx)\n", dram_rc, (unsigned long long)mmio_read64(EMEX64_MC_REG_DRAM_STATUS));
            return false;
        }

        verbosef("[%T:MemoryIO] DRAM trained (base=0x%llx size=%llu MiB eye=0x%llx)\n", (unsigned long long)dram_base, (unsigned long long)(dram_size >> 20), (unsigned long long)dram_eye);
    }

    return true;
}
