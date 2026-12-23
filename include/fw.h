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

#pragma once

#include <stdint.h>
#include <export.h>
#include <config.h>
#include <arch/emex64/mmio.h>

/* fwlib.c */
EBOOT_EXPORT uint32_t fw_crc32_update(uint32_t crc, const void *data, uint64_t len);
EBOOT_EXPORT void fw_jump(uint64_t entry, void *boot_header, void *eboot_header) __attribute__((noreturn));

/* the linker script exposes those */
extern char __eboot_start[] __attribute__((visibility("hidden")));
extern char __text_start[] __attribute__((visibility("hidden")));
extern char __text_end[] __attribute__((visibility("hidden")));
extern char __data_start[] __attribute__((visibility("hidden")));
extern char __data_end[] __attribute__((visibility("hidden")));
extern char __bss_start[] __attribute__((visibility("hidden")));
extern char __bss_end[] __attribute__((visibility("hidden")));
extern char __stack_guard_start[] __attribute__((visibility("hidden")));
extern char __stack_guard_end[] __attribute__((visibility("hidden")));
extern char __stack_bottom[] __attribute__((visibility("hidden")));
extern char __stack_end[] __attribute__((visibility("hidden")));
#if __SecureROM__
extern char __llb_start[] __attribute__((visibility("hidden")));
extern char __llb_end[] __attribute__((visibility("hidden")));
#endif /* __SecureROM__ */
extern char __eboot_end[] __attribute__((visibility("hidden")));
