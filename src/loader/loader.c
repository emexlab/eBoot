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

#include <loader/loader.h>
#include <io/disk.h>
#include <config.h>
#if !__SecureROM__
#include <display.h>
#endif /* !__SecureROM__ */
#include <stdio.h>
#include <string.h>

extern const uint64_t __eboot_end[] __attribute__((visibility("hidden")));

static uint64_t img4_load_cursor = 0;

bool loader_open_disk(uint64_t boot_device,
                      uint64_t boot_port,
                      struct disk *disk)
{
    if(disk == NULL)
    {
        /* we are on a secure bootloader, we gotta fail */
        return false;
    }
    memset(disk, 0, sizeof(struct disk));

    int err;
    err = disk_open(disk, boot_device, boot_port);
    if(err != DISK_OK)
    {
        verbosef(err == DISK_ERR_KIND ? "[" __target_label__ "] " __target_label__ " reads NVMe, SATA and USB disks only\n" : "[" __target_label__ "] the boot disk is not there\n");
        return false;
    }

    return true;
}

bool loader_open_volume(struct disk *disk,
                        uint64_t partition_lba,
                        struct universal_fs_volume *boot_volume)
{
    if(disk == NULL || boot_volume == NULL)
    {
        /* we are on a secure bootloader, we gotta fail */
        return false;
    }
    memset(boot_volume, 0, sizeof(struct universal_fs_volume));

    int err;
    err = universal_fs_mount_at(boot_volume, disk_read, disk, partition_lba);
    if(err != UNIVERSAL_FS_OK)
    {
        verbosef("[" __target_label__ "] the ESP has no FAT file system\n");
        return false;
    }

    return true;
}

int loader_load_img4(struct universal_fs_volume *boot_volume,
                     const char *path,
                     const char *type,
                     struct img4_image *image,
                     bool verify_digest)
{
    if(boot_volume == NULL)
    {
        return IMG4_ERR_FORMAT;
    }

    /* dynaically setting img4 start bound */
    if(img4_load_cursor == 0)
    {
        img4_load_cursor = ((uint64_t)__eboot_end + 0x1FFF) & ~0x1FFFUL;
    }

    /*
     * since we don't use info, we need to get the
     * fb DMA bounds directly from MMIO from the GPU.
     */
    uint64_t fb_base = 0;
#if !__SecureROM__
    display_get_fb(&fb_base, NULL);
#endif /* !__SecureROM__ */
    uint64_t at = img4_load_cursor;
    uint64_t end = fb_base > at ? fb_base : fw_ram_end();
    if(end <= at)
    {
        printf("[" __target_label__ "] there is no memory to load img4 at '%s'\n", path);
        return IMG4_ERR_FORMAT;
    }

    uint64_t size;
    int err;
    err = universal_fs_load(boot_volume, path, (void *)at, end - at, &size);
    if(err != UNIVERSAL_FS_OK)
    {
        if(err != UNIVERSAL_FS_ERR_NOT_FOUND || verbose_get())
        {
            if(err == UNIVERSAL_FS_ERR_NOT_FOUND)
            {
                verbosef("[" __target_label__ "] no '%s' on the ESP\n");
            }
            else
            {
                verbosef("[" __target_label__ "] '%s' could not be read\n");
            }
        }
        return IMG4_ERR_FORMAT;
    }

    err = img4_verify((const uint8_t *)at, size, type, &img4_root_master, &img4_this_device, image, verify_digest);
    if(err != IMG4_OK)
    {
        printf("[" __target_label__ "] '%s' %s, not showing it\n", path, img4_error(err));
        return IMG4_ERR_FORMAT;
    }

    img4_load_cursor = (at + size + 0x1FFF) & ~0x1FFFUL;
    verbosef("[" __target_label__ "] loaded '%s' (codesignature valid) at %p - %p\n", path, at, at + size);

    return err;
}

uint64_t loader_get_cursor(void)
{
    return img4_load_cursor;
}

void loader_set_cursor(uint64_t pos)
{
    img4_load_cursor = pos;
}
