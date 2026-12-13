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

#ifndef EBOOT_KCBOOT_H
#define EBOOT_KCBOOT_H

#include <fw.h>
#include <stdint.h>
#include <stddef.h>
#include <loader/elfreloc.h>
#include <boot/header.h>
#include <EmexToolchain/Boot/e64boot.h>
#include <libimg4pq/img4.h>

void kernelcache_boot(const struct img4_image *kernel_img4, elf_symtab_t *symtab, struct e64_boot_info *info, struct eboot_info *eboot_info, uintptr_t ramdisk_base, size_t ramdisk_size, bool keep_install, bool detach_udc);

#endif /* EBOOT_KCBOOT_H */
