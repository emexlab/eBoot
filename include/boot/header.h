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

#ifndef EBOOT_BOOT_HEADER_H
#define EBOOT_BOOT_HEADER_H

#include <stdint.h>
#include <EmexToolchain/Boot/e64boot.h>

#define EBOOT_INFO_MAGIC        0x4F464E49544F4245ULL
#define EBOOT_INFO_VERSION      5
#define EBOOT_IM4M_DIGEST_SIZE  64

#define EBOOT_IM4M_CURRENT      (1ULL << 0)
#define EBOOT_IM4M_INSTALL      (1ULL << 1)

typedef enum: uint8_t {
    kEBootStageInvalid  = 0,

    /* Local */
    kEBootStageLLB      = 1,
    kEBootStageEBoot    = 2,

    /* Remote */
    kEBootStageEBSS     = 3,
    kEBootStageEBEC     = 4,

    kEBootStageCount    = 5,
} EBootStage;

typedef enum: uint8_t {
    kEBootModeNormal    = 0,
    kEBootModeDFU       = 1,
    kEBootModeRecovery  = 2,
} EBootMode;

struct eboot_info {
    uint64_t magic;
    uint64_t version;

    /* version 1: im4m boot validation  */
    uint8_t im4m_digest[EBOOT_IM4M_DIGEST_SIZE];

    /* version 2: im4m restore validation */
    uint64_t im4m_flags;
    uint64_t img4_ecid;
    uint64_t img4_epoch;
    uint32_t img4_chip;
    uint32_t img4_board;
    uint8_t img4_nonce_hash[64];
    uint8_t install_im4m_digest[EBOOT_IM4M_DIGEST_SIZE];

    /* version 3: verbose mode */
    bool verbose;

    /* version 4: eboot stage */
    EBootStage stage;

    /* version 5: eboot mode */
    EBootMode mode;
};

void eboot_header_compatibility_apply(struct e64_boot_info *binfo, struct eboot_info **info);

#endif /* EBOOT_BOOT_HEADER_H */
