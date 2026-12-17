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

#ifndef EBOOT_FW_H
#define EBOOT_FW_H

#include <firebloom.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdarg.h>
#include <export.h>
#include <gui.h>
#include <arch/emex64/mmio.h>

/* PCIe related crap */
#define EMEX64_PCIE_ECAM_BASE   (EMEX64_MMIO_BASE + 0x0000000100000000)
#define EMEX64_PCIE_ECAM_SIZE   0x0000000020000000
#define EMEX64_PCIE_MMIO_BASE   (EMEX64_MMIO_BASE + 0x0000000200000000)
#define EMEX64_PCIE_MMIO_SIZE   0x0000000100000000

static inline uint64_t fw_ram_end(void)
{
    return (uint64_t)gui.fb ? (uint64_t)gui.fb : *(volatile uint64_t *)EMEX64_MC_REG_SIZE;
}

#define EMEX64_TIMER            (EMEX64_MMIO_BASE + EMEX64_PAGE_SIZE * 2)
#define TIMER_CTRL              0x00
#define TIMER_COUNT             0x08
#define TIMER_COMPARE           0x10
#define TIMER_STATUS            0x18
#define TIMER_FREQ              0x20
#define TIMER_CTRL_ENABLE       (1UL << 0)
#define TIMER_CTRL_IRQ          (1UL << 1)
#define TIMER_CTRL_PERIODIC     (1UL << 2)

#define FW_CR_CREL      0
#define FW_CR_CRKSP     1
#define FW_CR_CREXC     2
#define FW_CR_CRISA     6

#define fw_cr_read(cr)                                                          \
({                                                                              \
    uint64_t __v;                                                               \
    __asm__ __volatile__("cmovb %0, %1" : "=r"(__v) : "i"(cr));                 \
    __v;                                                                        \
})

#define fw_cr_write(cr, val)                                                    \
do                                                                              \
{                                                                               \
    uint64_t __v = (uint64_t)(val);                                             \
    __asm__ __volatile__("cmov %0, %1" : : "i"(cr), "r"(__v) : "memory");       \
} while(0)

/* fwlib.c */
EBOOT_EXPORT uint32_t fw_crc32_update(uint32_t crc, const void *data, uint64_t len);
EBOOT_EXPORT void fw_put_size(uint64_t bytes, bool verbose);
EBOOT_EXPORT void fw_jump(uint64_t entry, void *boot_header, void *eboot_header) __attribute__((noreturn));
EBOOT_EXPORT void fw_poweroff(void) __attribute__((noreturn));

/* the linker script exposes those */
extern char __data_start[] __attribute__((visibility("hidden")));
extern char __bss_start[] __attribute__((visibility("hidden")));
extern char __bss_end[] __attribute__((visibility("hidden")));
extern char __eboot_end[] __attribute__((visibility("hidden")));

#endif /* EBOOT_FW_H */
