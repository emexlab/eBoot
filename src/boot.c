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
#include <loader/image.h>
#include <loader/img4.h>
#include <io/pcie.h>
#include <io/blk.h>
#include <io/nvme.h>
#include <io/sata.h>
#include <io/usb.h>
#include <fs/universal.h>
#include <nvram.h>

static const uint8_t ext4_part_type_guid[16] = {
    0xAF, 0x3D, 0xC6, 0x0F, 0x83, 0x84, 0x72, 0x47,
    0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4,
};

static const uint8_t esp_part_type_guid[16] = {
    0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
    0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B,
};

#define SECTOR              E64BOOT_SECTOR_SIZE
#define MAX_ENTRY_BYTES     (64 * 1024)

#define GUI_LINE_HEIGHT     16
#define GUI_MARGIN          2

#define NVRAM_BASE          (EMEX64_MMIO_BASE + EMEX64_PAGE_SIZE * 11)
#define NVRAM_BYTES         0x10000UL

static uint8_t sector_buf[SECTOR];
static uint8_t entry_buf[MAX_ENTRY_BYTES];

extern unsigned short gui_line, gui_column;

static int read_gpt_header(struct blkdev *d,
                           uint64_t lba,
                           struct gpt_header *h)
{
    int err = d->read(d, lba, 1, sector_buf);
    if(err)
    {
        fw_printf("[%T] %s: reading LBA %lu failed (%s)\n", d->name, lba, d->strerror(d, err));
        return -1;
    }

    fw_memcpy(h, sector_buf, sizeof(*h));
    if((fw_memcmp(h->signature, GPT_SIGNATURE, 8) != 0) &&
       (h->header_size < GPT_HEADER_SIZE || h->header_size > SECTOR))
    {
        return -1;
    }

    uint32_t want = h->header_crc32;
    ((struct gpt_header *)sector_buf)->header_crc32 = 0;
    if(fw_crc32_update(0, sector_buf, h->header_size) != want)
    {
        fw_printf("[%T] %s: GPT header at LBA %lu has a bad checksum\n", d->name, lba);
        return -1;
    }

    if(h->entry_size < sizeof(struct gpt_entry) ||
       h->entry_count == 0 ||
       (uint64_t)h->entry_count * h->entry_size > MAX_ENTRY_BYTES)
    {
        fw_printf("[%T] %s: unsupported GPT entry layout\n", d->name);
        return -1;
    }

    return 0;
}

static int read_gpt(struct blkdev *d,
                    struct gpt_header *h)
{
    if(read_gpt_header(d, 1, h) != 0)
    {
        if(d->sectors < 2 || read_gpt_header(d, d->sectors - 1, h) != 0)
        {
            return -1;
        }
        fw_printf("[%T] %s: using the backup GPT\n", d->name);
    }

    uint64_t bytes = (uint64_t)h->entry_count * h->entry_size;
    uint64_t sectors = (bytes + SECTOR - 1) / SECTOR;
    int err = d->read(d, h->entries_lba, sectors, entry_buf);
    if(err)
    {
        fw_printf("[%T] %s: reading the partition table failed (%s)\n", d->name, d->strerror(d, err));
        return -1;
    }

    if(fw_crc32_update(0, entry_buf, bytes) != h->entries_crc32)
    {
        fw_printf("[%T] %s: partition table has a bad checksum\n", d->name);
        return -1;
    }

    return 0;
}

static int boot_read(void *context,
                     uint64_t lba,
                     uint32_t count,
                     void *buffer)
{
    struct blkdev *d = context;
    if(lba >= d->sectors || count > d->sectors - lba)
    {
        return -1;
    }
    return d->read(d, lba, count, buffer);
}

static void try_disk(struct blkdev *d,
                     const char *path,
                     const char *type,
                     uint64_t load,
                     uint64_t end)
{
    /*
     * we live in modern times, igaf
     * about MBR nerds from the 90s
     * swallow my love for GPT (no
     * not the chatbot), I bet Skylo
     * is string searching for GPT
     * and found this lol, hello
     * Skylo!
     */
    struct gpt_header h;
    if(read_gpt(d, &h) != 0)
    {
        fw_printf("[%T] %s: no valid GPT\n", d->name);
        return;
    }

    /* now lets try each partition */
    for(uint32_t i = 0; i < h.entry_count; i++)
    {
        struct gpt_entry *e = (struct gpt_entry *)(entry_buf + (uint64_t)i * h.entry_size);
        if(fw_memcmp(e->type_guid, ext4_part_type_guid, 16) == 0 || fw_memcmp(e->type_guid, esp_part_type_guid, 16) == 0)
        {
            struct universal_fs_volume volume;
            uint64_t size;
            int err;

            if(e->last_lba < e->first_lba ||
               e->last_lba >= d->sectors ||
               e->first_lba < h.first_usable_lba ||
               e->last_lba > h.last_usable_lba)
            {
                continue;
            }

            err = universal_fs_mount_at(&volume, boot_read, d, e->first_lba);
            if(err != UNIVERSAL_FS_OK)
            {
                fw_printf("[%T] %s: partition %u mount failed (%d)\n", d->name, i + 1, err);
                continue;
            }

            err = universal_fs_load(&volume, path, (void *)load, end - load, &size);
            if(err != FAT_OK)
            {
                fw_printf("[%T] %s: %s not loaded (error %u)\n", d->name, path, (uint32_t)-err);
                return;
            }

            /* lets hope that it is valid */
            struct img4_image image;
            err = img4_verify((const uint8_t *)load, size, type, &img4_root_master, &img4_this_device, &image);
            if(err != IMG4_OK)
            {
                fw_printf("[%T] %s: %s %s, not booting it\n", d->name, path, img4_error(err));
                return;
            }

            struct e64_boot_info boot_info;
            char name[sizeof(boot_info.name)];
            uint64_t name_size = image.description_size < sizeof(name) - 1 ? image.description_size : sizeof(name) - 1;
            fw_memcpy(name, image.description, name_size);
            name[name_size] = 0;
            memmove((void *)load, image.data, image.size);
            size = image.size;
            fw_printf("[%T] loaded '%s' (codesignature valid) at %p - %p\n", path, load, load + image.size);

            fw_memset(&boot_info, 0, sizeof(boot_info));
            boot_info.magic = E64BOOT_INFO_MAGIC;
            boot_info.version = E64BOOT_INFO_VERSION;
            boot_info.memory_size = mmio_read64(EMEX64_MC_REG_SIZE);
            boot_info.cores = (mmio_read64(EMEX64_APIC_REG_VERSION) >> 8) & 0xFF;
            boot_info.firmware_end = (uint64_t)__bss_end;
            boot_info.image_start = load;
            boot_info.image_end = load + size;
            boot_info.boot_device = ((uint64_t)d->kind << 32) | ((uint64_t)d->ctrl->bus << 16) | ((uint64_t)d->ctrl->dev << 8) | d->ctrl->fn;
            boot_info.boot_port = (uint64_t)d->port;
            boot_info.partition_lba = e->first_lba;
            boot_info.partition_sectors = e->last_lba - e->first_lba + 1;
            fw_memcpy(boot_info.name, name, sizeof(name));
            nvram_read_boot_args(boot_info.cmdline, sizeof(boot_info.cmdline));

            fw_printf("[%T] jumping to 0x%lx\n", load);

            #if !__SecureROM__

            /* only mutable code shall be able to have a display up and running */
            if(gui_fb)
            {
                boot_info.screen_y = (uint64_t)(gui_line + (gui_column != 0)) * GUI_LINE_HEIGHT + GUI_MARGIN;
                boot_info.fb_base = gui_fb;
                boot_info.fb_width = gui_width;
                boot_info.fb_height = gui_height;
                boot_info.fb_stride = gui_width;
                boot_info.fb_format = 1;
                boot_info.gpu_regs = display_bar;
            }

            #endif /* !__SecureROM__ */

            fw_jump(load, &boot_info);

            continue;
        }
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
