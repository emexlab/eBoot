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

#ifndef EBOOT_LOADER_IMAGE_H
#define EBOOT_LOADER_IMAGE_H

/* typical types of img4 payloads */
#define EBOOT_LOADER_IMAGE_LLB_PATH             "/llb.img4"
#define EBOOT_LOADER_IMAGE_EBOOT_PATH           "/eboot.img4"
#define EBOOT_LOADER_IMAGE_TRUSTCACHE_PATH      "/trustcache.img4"
#define EBOOT_LOADER_IMAGE_LOGO_PATH            "/emexlogo.img4"
#define EBOOT_LOADER_IMAGE_KCACHE_PATH          "/kernelcache.img4"

#define EBOOT_LOADER_IMAGE_LLB_TYPE             "illb"
#define EBOOT_LOADER_IMAGE_EBOOT_TYPE           "ebot"
#define EBOOT_LOADER_IMAGE_TRUSTCACHE_TYPE      "trst"
#define EBOOT_LOADER_IMAGE_LOGO_TYPE            "logo"
#define EBOOT_LOADER_IMAGE_KCACHE_TYPE          "krnl"

/* DFU boot-only img4 payloads */
#define EBOOT_LOADER_IMAGE_EBSS_TYPE            "ebss"
#define EBOOT_LOADER_IMAGE_EBEC_TYPE            "ebec"
#define EBOOT_LOADER_IMAGE_RESTOREKCACHE_TYPE   "rkrn"
#define EBOOT_LOADER_IMAGE_RESTORERAMDISK_TYPE  "rdsk"

/* universal img4 payloads */
#define EBOOT_LOADER_IMAGE_BOOTMANIFEST_TYPE    "bman"

#endif /* EBOOT_LOADER_IMAGE_H */
