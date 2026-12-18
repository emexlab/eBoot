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

#ifndef EBOOT_RECOVERY_H
#define EBOOT_RECOVERY_H

#include <fw.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <boot/header.h>
#include <EmexToolchain/Boot/e64boot.h>
#include <libimg4pq/img4.h>
#include <loader/elfreloc.h>

struct recovery_context {
    struct e64_boot_info *info;
    struct eboot_info *einfo;
    elf_symtab_t *symtab;
    void *upload_buf;
    void *ramdisk_buf;
    uint64_t ramdisk_base;
    uint64_t ramdisk_size;
    uint8_t im4m_digest[IMG4_DIGEST_SIZE];
    bool boot_manifest_locked;
    bool factory_mode;
};

int recovery_command(const char *command, const uint8_t *upload, size_t size, char *reply, size_t reply_cap, void *opaque);

void eboot_recovery_mode_run(struct e64_boot_info *info, struct eboot_info *eboot_info, elf_symtab_t *symtab);

#endif /* EBOOT_RECOVERY_H */
