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

#ifndef EBOOT_FS_UNIVERSAL_H
#define EBOOT_FS_UNIVERSAL_H

#include <fw.h>
#include <fs/ext4.h>
#include <fs/fat.h>

typedef enum: uint8_t {
    kUniversalFSTypeEXT4,       /* standard */
    kUniversalFSTypeFAT,        /* legacy from eBoot 132.x.x.x.x and below */
    kUniversalFSTypeCount,
    kUniversalFSTypeUnknown,
} universal_fs_type_t;

#define UNIVERSAL_FS_OK                 0
#define UNIVERSAL_FS_ERR_IO             (-1)
#define UNIVERSAL_FS_ERR_NO_VOLUME      (-2)
#define UNIVERSAL_FS_ERR_NOT_FOUND      (-3)
#define UNIVERSAL_FS_ERR_NOT_FILE       (-4)
#define UNIVERSAL_FS_ERR_TOO_LARGE      (-5)
#define UNIVERSAL_FS_ERR_CORRUPT        (-6)
#define UNIVERSAL_FS_ERR_UNSUPPORTED    (-7)

typedef int (*universal_fs_read_fn)(void *context, uint64_t lba, uint32_t count, void *buffer);

struct universal_fs_volume {
    universal_fs_type_t type;
    union {
        struct fat_volume fat;
        struct ext4_volume ext4;
    };
};

int universal_fs_mount(struct universal_fs_volume *volume, universal_fs_read_fn read, void *context);
int universal_fs_mount_at(struct universal_fs_volume *volume, universal_fs_read_fn read, void *context, uint64_t start);
int universal_fs_size(struct universal_fs_volume *volume, const char *path, uint64_t *size);
int universal_fs_load(struct universal_fs_volume *volume, const char *path, void *buffer, uint64_t room, uint64_t *size);

#endif /* EBOOT_FS_UNIVERSAL_H */
