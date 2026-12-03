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

#ifndef EBOOT_FS_EXT4_H
#define EBOOT_FS_EXT4_H

#include <stdint.h>
#include <stddef.h>

typedef int (*ext4_read_fn)(void *context, uint64_t sector, uint32_t count, void *buffer);

#define EXT4_OK                 0
#define EXT4_ERR_IO             (-1)
#define EXT4_ERR_NO_VOLUME      (-2)
#define EXT4_ERR_NOT_FOUND      (-3)
#define EXT4_ERR_NOT_FILE       (-4)
#define EXT4_ERR_TOO_LARGE      (-5)
#define EXT4_ERR_CORRUPT        (-6)
#define EXT4_ERR_UNSUPPORTED    (-7)

struct ext4_volume {
    ext4_read_fn read;
    void *context;
    uint64_t start, blocks, groups;
    uint32_t block_size, scale, first_data_block, blocks_per_group;
    uint32_t inodes, inodes_per_group, inode_size, desc_size, incompat;
};

int ext4_mount(struct ext4_volume *volume, ext4_read_fn read, void *context);
int ext4_mount_at(struct ext4_volume *volume, ext4_read_fn read, void *context, uint64_t start);
int ext4_size(struct ext4_volume *volume, const char *path, uint64_t *size);
int ext4_load(struct ext4_volume *volume, const char *path, void *buffer, uint64_t room, uint64_t *size);

#endif /* EBOOT_FS_EXT4_H */
