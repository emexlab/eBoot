/*
 * SPDX-License-Identifier: LicenseRef-EPSL-1.2
 *
 * Copyright (C) 2026 emexlab
 *
 * This file is part of emexOS.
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

#include <EmexToolchain/Boot/e64boot.h>
#include <fw.h>
#include <config.h>
#include <loader/loader.h>
#include <loader/image.h>
#include <loader/img4.h>
#include <io/pcie.h>
#include <io/blk.h>
#include <io/nvme.h>
#include <io/sata.h>
#include <io/usb.h>
#include <fs/universal.h>
#include <nvram.h>

static void try_disk(struct blkdev *d,
                     const char *path,
                     const char *type,
                     uint64_t load,
                     uint64_t end)
{
    if(d == NULL || path == NULL || type == NULL || load >= end)
    {
        return;
    }

    /* finally the modern loader */
    struct disk disk;
    if(!loader_open_disk(d->target.device, d->target.port, &disk))
    {
        return;
    }

    /*
     * now lets try to boot from each partition,
     * NVMe coming first since I trust a NVMe NAND
     * more over some replaceable SATA drive.
     */
    for(uint32_t i = 0; i < BLK_MAX_PARTITIONS && d->target.partitions[i].sectors > 0; i++)
    {
        uint64_t part_lba = d->target.partitions[i].lba;
        uint64_t part_sectors = d->target.partitions[i].sectors;

        /* the part where we mount the boot volume */
        struct universal_fs_volume boot_volume;
        if(!loader_open_volume(&disk, part_lba, &boot_volume))
        {
            continue;
        }

        /* lets hope that it is valid */
        *loader_get_cursor_ptr() = load;
        struct img4_image image;
        if(loader_load_img4(&boot_volume, path, type, &image) != IMG4_OK)
        {
            return;
        }

        /* booting into LLB */
        struct e64_boot_info boot_info;
        char name[sizeof(boot_info.name)];
        uint64_t name_size = image.description_size < sizeof(name) - 1 ? image.description_size : sizeof(name) - 1;
        memcpy(name, image.description, name_size);
        name[name_size] = 0;

        memmove((void *)load, image.data, image.size);

        memset(&boot_info, 0, sizeof(boot_info));
        boot_info.magic = E64BOOT_INFO_MAGIC;
        boot_info.version = E64BOOT_INFO_VERSION;
        boot_info.memory_size = mmio_read64(EMEX64_MC_REG_SIZE);
        boot_info.cores = (mmio_read64(EMEX64_APIC_REG_VERSION) >> 8) & 0xFF;
        boot_info.firmware_end = (uint64_t)__bss_end;
        boot_info.image_start = load;
        boot_info.image_end = load + image.size;
        boot_info.boot_device = d->target.device;
        boot_info.boot_port = d->target.port;
        boot_info.partition_lba = part_lba;
        boot_info.partition_sectors = part_sectors;
        memcpy(boot_info.name, name, sizeof(name));
        nvram_read_boot_args(boot_info.cmdline, sizeof(boot_info.cmdline));

        fw_printf("[%T] jumping to 0x%lx\n", load);
        fw_jump(load, &boot_info);
    }

    fw_printf("[%T] %s: nothing bootable\n", d->name);
}

void fw_boot_main(uint64_t load,
                  uint64_t end)
{
    load = (load + EMEX64_PAGE_SIZE - 1) & ~(uint64_t)(EMEX64_PAGE_SIZE - 1);

#if !__SecureROM__
    /* it shall not be in frame buffer */
    if(gui_fb)
    {
        uint64_t fb_start = gui_fb & ~(uint64_t)(EMEX64_PAGE_SIZE - 1);
        uint64_t fb_end = (gui_fb + (uint64_t)gui_width * gui_height + EMEX64_PAGE_SIZE - 1) & ~(uint64_t)(EMEX64_PAGE_SIZE - 1);
        if(fb_start < end && fb_end > load)
        {
            uint64_t below = fb_start > load ? fb_start - load : 0;
            uint64_t above = end > fb_end ? end - fb_end : 0;
            if(below >= above)
            {
                end = fb_start;
            }
            else
            {
                load = fb_end;
            }
        }
    }
#endif /* !__SecureROM__ */

    if(load >= end)
    {
        fw_printf("[%T] no memory to load into\n");
        return;
    }

    /* scanning storage devices */
    if(pcie_init() <= 0)
    {
        return;
    }
    nvme_init();
    sata_init();
    usb_init();

    /* hopefully there are block devices to boot from */
    if(blk_count() == 0)
    {
        fw_printf("[%T] no disks\n");
        return;
    }

    /* trying to boot from each block device */
    for(int i = 0; i < blk_count(); i++)
    {
#if __SecureROM__
        try_disk(blk_get(i), EBOOT_LOADER_IMAGE_LLB_PATH, EBOOT_LOADER_IMAGE_LLB_TYPE, load, end);
#elif __LLB__
        try_disk(blk_get(i), EBOOT_LOADER_IMAGE_EBOOT_PATH, EBOOT_LOADER_IMAGE_EBOOT_TYPE, load, end);
#endif /* __SecureROM__ */
    }

    /* ouweeeeee */
    fw_printf("[%T] no bootable disk found\n");
}
