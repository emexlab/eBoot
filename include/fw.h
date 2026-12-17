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
