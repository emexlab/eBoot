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

#include <fs/universal.h>

int universal_fs_mount(struct universal_fs_volume *volume,
                       universal_fs_read_fn read,
                       void *context)
{
    volume->type = kUniversalFSTypeUnknown;

    if(ext4_mount(&volume->ext4, read, context) == EXT4_OK)
    {
        volume->type = kUniversalFSTypeEXT4;
        return UNIVERSAL_FS_OK;
    }

    if(fat_mount(&volume->fat, read, context) == FAT_OK)
    {
        volume->type = kUniversalFSTypeFAT;
        return UNIVERSAL_FS_OK;
    }

    return UNIVERSAL_FS_ERR_NO_VOLUME;
}

int universal_fs_mount_at(struct universal_fs_volume *volume,
                          universal_fs_read_fn read,
                          void *context,
                          uint64_t start)
{
    volume->type = kUniversalFSTypeUnknown;

    if(ext4_mount_at(&volume->ext4, read, context, start) == EXT4_OK)
    {
        volume->type = kUniversalFSTypeEXT4;
        return UNIVERSAL_FS_OK;
    }

    if(fat_mount_at(&volume->fat, read, context, start) == FAT_OK)
    {
        volume->type = kUniversalFSTypeFAT;
        return UNIVERSAL_FS_OK;
    }

    return UNIVERSAL_FS_ERR_NO_VOLUME;
}

int universal_fs_size(struct universal_fs_volume *volume,
                      const char *path,
                      uint64_t *size)
{
    switch(volume->type)
    {
        case kUniversalFSTypeEXT4:
            return ext4_size(&volume->ext4, path, size);
        case kUniversalFSTypeFAT:
            return fat_size(&volume->fat, path, size);
        case kUniversalFSTypeCount:
        case kUniversalFSTypeUnknown:
        default:
            return UNIVERSAL_FS_ERR_NO_VOLUME;
    }
}

int universal_fs_load(struct universal_fs_volume *volume,
                      const char *path,
                      void **buffer,
                      uint64_t *size)
{
    switch(volume->type)
    {
        case kUniversalFSTypeEXT4:
            return ext4_load(&volume->ext4, path, buffer, size);
        case kUniversalFSTypeFAT:
            return fat_load(&volume->fat, path, buffer, size);
        case kUniversalFSTypeCount:
        case kUniversalFSTypeUnknown:
        default:
            return UNIVERSAL_FS_ERR_NO_VOLUME;
    }
}
