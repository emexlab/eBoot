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
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <kcboot.h>
#include <io/udc.h>

static void img4_handoff(struct eboot_info *einfo,
                         const struct img4_image *image,
                         bool keep_install)
{
    if(einfo->version < 2)
    {
        return;
    }

    einfo->im4m_flags = EBOOT_IM4M_CURRENT | (keep_install ? (einfo->im4m_flags & EBOOT_IM4M_INSTALL) : 0);
    einfo->img4_ecid = img4_this_device.ecid;
    einfo->img4_epoch = img4_this_device.epoch;
    einfo->img4_chip = img4_this_device.chip;
    einfo->img4_board = img4_this_device.board;
    memcpy(einfo->img4_nonce_hash, img4_this_device.nonce_hash, 64);
    memcpy(einfo->im4m_digest, image->im4m_digest, 64);
    if(!(einfo->im4m_flags & EBOOT_IM4M_INSTALL))
    {
        memset(einfo->install_im4m_digest, 0, 64);
    }
}

void kernelcache_boot(const struct img4_image *kernel_img4,
                      elf_symtab_t *symtab,
                      struct e64_boot_info *info,
                      struct eboot_info *eboot_info,
                      uintptr_t ramdisk_base,
                      size_t ramdisk_size,
                      bool keep_install,
                      bool detach_udc)
{
    verbosef("[%T] booting into kernelcache\n");

    /* relocation */
    elf_image_t kernel_elf;
    const char *missing_sym = 0;
    const char *reloc_err = elfreloc_load_ex(kernel_img4->data, kernel_img4->size, symtab, &kernel_elf, &missing_sym);
    if(reloc_err != NULL)
    {
        printf("[%T] kernelcache relocation failed: %s (%s)\n", reloc_err, missing_sym ? missing_sym : "none");
        return;
    }
    verbosef("[%T] kernelcache relocated\n");

    /* validating kernelcache memory layout */
    if(kernel_elf.span == 0 || kernel_elf.entry < kernel_elf.base ||
       kernel_elf.entry - kernel_elf.base >= kernel_elf.span)
    {
        free((void*)kernel_elf.base);
        printf("[%T] invalid kernelcache memory layout\n");
        return;
    }

    verbosef("[%T] kernel base: 0x%llx\n", (unsigned long long)kernel_elf.base);
    verbosef("[%T] kernel entry: 0x%llx\n", (unsigned long long)kernel_elf.entry);
    verbosef("[%T] kernel span: 0x%llx\n", (unsigned long long)kernel_elf.span);

    elf_symtab_add_image(symtab, &kernel_elf);

    /* bootstrapping boot header for kernelcache */
    info->image_start = kernel_elf.base;
    info->image_end = kernel_elf.base + kernel_elf.span;
    info->ramdisk_base = ramdisk_base;
    info->ramdisk_size = ramdisk_size;

    if(ramdisk_size != 0)
    {
        verbosef("[%T] passing ramdisk at %p, size=%llu\n", (void *)(uintptr_t)ramdisk_base, (unsigned long long)ramdisk_size);
    }

    verbosef("[%T] jumping to kernelcache entry (%p)\n", (void *)(uintptr_t)kernel_elf.entry);
    img4_handoff(eboot_info, kernel_img4, keep_install);
    if(detach_udc)
    {
        udc_detach();
    }
    fw_jump(kernel_elf.entry, info, eboot_info);
}
