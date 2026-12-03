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

#ifndef EBOOT_IO_BLK_H
#define EBOOT_IO_BLK_H

#include <fw.h>
#include <io/pcie.h>

#define BLK_MAX_DEVICES     32
#define BLK_MAX_PARTITIONS  16
#define BLK_SECTOR_SIZE     512

#define BLK_KIND_SATA       0
#define BLK_KIND_USB        1
#define BLK_KIND_NVME       2

struct boot_target {
    bool is_target;
    uint64_t device;
    uint64_t port;
    struct {
        uint64_t lba;
        uint64_t sectors;
    } partitions[BLK_MAX_PARTITIONS];
};

struct blkdev {
    char name[8];
    int kind;
    struct pcie_dev *ctrl;
    int port;
    uint64_t sectors;
    int readonly;

    int (*read)(struct blkdev *b, uint64_t lba, uint64_t count, void *buffer);
    int (*write)(struct blkdev *b, uint64_t lba, uint64_t count, const void *buffer);
    const char *(*strerror)(struct blkdev *b, int err);

    struct boot_target target;
};

void blk_register(struct blkdev *b);
int blk_count(void);
struct blkdev *blk_get(int index);

#endif /* EBOOT_IO_BLK_H */
