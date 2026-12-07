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

#ifndef EBOOT_LOADER_LOADER_H
#define EBOOT_LOADER_LOADER_H

#include <fw.h>
#include <loader/img4.h>
#include <io/disk.h>
#include <fs/universal.h>

bool loader_open_disk(uint64_t boot_device, uint64_t boot_port, struct disk *disk);
bool loader_open_volume(struct disk *disk, uint64_t partition_lba, struct universal_fs_volume *boot_volume);

int loader_load_img4(struct universal_fs_volume *boot_volume, const char *path, const char *type, struct img4_image *image, bool verify_digest);

uint64_t loader_get_cursor(void);
void loader_set_cursor(uint64_t pos);

#endif /* EBOOT_LOADER_LOADER_H */
