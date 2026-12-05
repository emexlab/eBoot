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

#ifndef EBOOT_BOOT_HEADER_H
#define EBOOT_BOOT_HEADER_H

#include <EmexToolchain/Boot/e64boot.h>

#define EBOOT_INFO_VERSION      1
#define EBOOT_IM4M_DIGEST_SIZE  64

#define EBOOT_INFO_MAGIC        0x4F464E49544F4245ULL

struct eboot_info {
    uint64_t magic;
    uint64_t version;
    uint8_t im4m_digest[EBOOT_IM4M_DIGEST_SIZE];
};

#endif /* EBOOT_BOOT_HEADER_H */
