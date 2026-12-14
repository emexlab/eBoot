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
#include <io/llbf.h>
#include <exc.h>
#include <fw.h>

#define LLBF_REG_CTRL               0x00
#define LLBF_REG_STATUS             0x08
#define LLBF_REG_CAPACITY           0x10
#define LLBF_REG_OFFSET             0x18
#define LLBF_REG_DATA               0x20
#define LLBF_REG_ERASE_SIZE         0x28
#define LLBF_REG_DMA_ADDR           0x30
#define LLBF_REG_ERROR              0x38

#define LLBF_CTRL_ERASE             (1ULL << 0)
#define LLBF_CTRL_LOCK              (1ULL << 1)
#define LLBF_CTRL_FLUSH             (1ULL << 2)
#define LLBF_CTRL_CLEAR_ERROR       (1ULL << 3)
#define LLBF_CTRL_READ              (1ULL << 4)
#define LLBF_CTRL_WRITE             (1ULL << 5)

#define LLBF_STATUS_READY           (1ULL << 0)
#define LLBF_STATUS_BUSY            (1ULL << 1)
#define LLBF_STATUS_ERROR           (1ULL << 2)
#define LLBF_STATUS_LOCKED          (1ULL << 3)

#define LLBF_ERROR_DMA_UNMAPPED     (1ULL << 0)
#define LLBF_ERROR_DMA_RANGE        (1ULL << 1)
#define LLBF_ERROR_NO_MEMORY        (1ULL << 2)
#define LLBF_ERROR_FLASH_READ       (1ULL << 3)
#define LLBF_ERROR_FLASH_WRITE      (1ULL << 4)
#define LLBF_ERROR_FLASH_ERASE      (1ULL << 5)
#define LLBF_ERROR_FLASH_FLUSH      (1ULL << 6)
#define LLBF_ERROR_LOCKED           (1ULL << 7)
#define LLBF_ERROR_OFFSET           (1ULL << 8)
#define LLBF_ERROR_NEEDS_ERASE      (1ULL << 9)
#define LLBF_ERROR_COMMAND          (1ULL << 10)
#define LLBF_ERROR_MMIO_ACCESS      (1ULL << 11)
#define LLBF_ERROR_BUSY             (1ULL << 12)

static bool __llbf_probed = false;
static bool __llbf_exists = false;
bool llbf_is_available(void)
{
    /* check if test was done already */
    if(__llbf_probed)
    {
        return __llbf_exists;
    }
    __llbf_probed = true;
    __llbf_exists = exception_phys_addr_is_readable(EMEX64_LLBF_BASE);
    return __llbf_exists;
}

static void __llbf_wait_till_ready(void)
{
    /* maybe we shall wait till it's ready */
    printf("[%T:LLBFIO] waiting till ready\n");
    for(;;)
    {
        uint64_t status = mmio_read64(EMEX64_LLBF_BASE + LLBF_REG_STATUS);
        if((status & LLBF_STATUS_READY) == LLBF_STATUS_READY)
        {
            break;
        }
    }
    printf("[%T:LLBFIO] is ready\n");
}

bool llbf_read(void *buffer,
               size_t size)
{
    if(!llbf_is_available() || buffer == NULL || size == 0)
    {
        return false;
    }

    printf("[%T:LLBFIO] initial status: 0x%llx\n", (uint64_t)mmio_read64(EMEX64_LLBF_BASE + LLBF_REG_STATUS));
    mmio_write64(EMEX64_LLBF_BASE + LLBF_REG_CTRL, LLBF_CTRL_CLEAR_ERROR);

    __llbf_wait_till_ready();

    printf("[%T:LLBFIO] setting DMA address\n");
    mmio_write64(EMEX64_LLBF_BASE + LLBF_REG_DMA_ADDR, (uint64_t)(uintptr_t)buffer);

    printf("[%T:LLBFIO] triggering read operation\n");
    mmio_write64(EMEX64_LLBF_BASE + LLBF_REG_CTRL, LLBF_CTRL_READ);

    printf("[%T:LLBFIO] waiting on read to complete\n");
    for(;;)
    {
        uint64_t status = mmio_read64(EMEX64_LLBF_BASE + LLBF_REG_STATUS);
        if(status & LLBF_STATUS_ERROR)
        {
            uint64_t error = mmio_read64(EMEX64_LLBF_BASE + LLBF_REG_ERROR);
            printf("[%T:LLBFIO] error occured while reading (error=0x%llx)\n", (unsigned long long)error);
            return false;
        }

        if((status & LLBF_STATUS_READY) && !(status & LLBF_STATUS_BUSY))
        {
            break;
        }
    }
    printf("[%T:LLBFIO] read completed\n");
    return true;
}

bool llbf_is_locked(void)
{
    if(!llbf_is_available())
    {
        return true;
    }

    uint64_t status = mmio_read64(EMEX64_LLBF_BASE + LLBF_REG_STATUS);
    bool locked = ((status & LLBF_STATUS_LOCKED) == LLBF_STATUS_LOCKED);
    return locked;
}

bool llbf_lock(void)
{
    if(!llbf_is_available())
    {
        return true;
    }

    if(llbf_is_locked())
    {
        printf("[%T:LLBFIO] already locked\n");
        return true;
    }

    /* locking mechanism it self */
    __llbf_wait_till_ready();
    uint64_t ctrl = mmio_read64(EMEX64_LLBF_BASE + LLBF_REG_CTRL);
    mmio_write64(EMEX64_LLBF_BASE + LLBF_REG_CTRL, ctrl & LLBF_CTRL_LOCK);
    __llbf_wait_till_ready();

    bool success = llbf_is_locked();
    printf("[%T:LLBFIO] %s\n", success ? "successfully locked" : "failed to lock");
    return success;
}
