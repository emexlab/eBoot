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

#include <loader/root.h>
#include <loader/loader.h>
#include <io/disk.h>
#include <config.h>
#if !__SecureROM__
#include <display.h>
#endif /* !__SecureROM__ */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

extern const uint64_t __eboot_end[] __attribute__((visibility("hidden")));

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
        verbosef(err == DISK_ERR_KIND ? "[" __target_label__ ":IMG4Loader] " __target_label__ " reads NVMe, SATA and USB disks only\n" : "[" __target_label__ "] the boot disk is not there\n");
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
        verbosef("[" __target_label__ ":IMG4Loader] the ESP has no FAT file system\n");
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
    if(boot_volume == NULL || path == NULL || image == NULL)
    {
        return IMG4_ERR_FORMAT;
    }

    void *buf = NULL;
    uint64_t size = 0;
    int err;

    err = universal_fs_load(boot_volume, path, &buf, &size);
    if(err != UNIVERSAL_FS_OK)
    {
        if(err != UNIVERSAL_FS_ERR_NOT_FOUND || verbose_get())
        {
            if(err == UNIVERSAL_FS_ERR_NOT_FOUND)
            {
                verbosef("[" __target_label__ ":IMG4Loader] no '%s' on the ESP\n", path);
            }
            else
            {
                verbosef("[" __target_label__ ":IMG4Loader] '%s' could not be read\n", path);
            }
        }
        return IMG4_ERR_FORMAT;
    }

    err = img4_verify((const uint8_t *)buf, size, type, &img4_root_master, &img4_this_device, image, verify_digest);
    if(err != IMG4_OK)
    {
        free(buf);
        printf("[" __target_label__ ":IMG4Loader] '%s' %s, not showing it\n", path, img4_error(err));
        return IMG4_ERR_FORMAT;
    }

    image->raw_buf = buf;
    verbosef("[" __target_label__ ":IMG4Loader] loaded '%s' (codesignature valid) at %p - %p\n", path, buf, (void *)((uint8_t *)buf + size));

    return err;
}

void loader_unload_img4(struct img4_image *image)
{
    if(image == NULL)
    {
        return;
    }

    free(image->raw_buf);
    memset(image, 0, sizeof(*image));
}
