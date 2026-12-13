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

#ifndef EBOOT_OTA_H
#define EBOOT_OTA_H

#include <fw.h>
#include <io/disk.h>
#include <fs/universal.h>
#include <boot/header.h>
#include <EmexToolchain/Boot/e64boot.h>
#include <libimg4pq/img4.h>

bool ota_open_data_volume(struct disk *disk, struct e64_boot_info *info, struct universal_fs_volume *volume);
bool ota_load_images(struct universal_fs_volume *volume, struct e64_boot_info *info, struct eboot_info *einfo, struct img4_image *kernelcache);

#endif /* EBOOT_OTA_H */
