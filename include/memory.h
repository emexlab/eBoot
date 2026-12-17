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

#ifndef EBOOT_DRAM_H
#define EBOOT_DRAM_H

#include <stdbool.h>
#include <fw.h>
#include <boot/header.h>

#ifndef EMEX64_MC_REG_DRAM_BASE
#define EMEX64_MC_REG_DRAM_BASE     (EMEX64_MC_BASE + 0x20)
#define EMEX64_MC_REG_DRAM_CTRL     (EMEX64_MC_BASE + 0x28)
#define EMEX64_MC_REG_DRAM_STATUS   (EMEX64_MC_BASE + 0x30)
#define EMEX64_MC_REG_DRAM_TIMING   (EMEX64_MC_BASE + 0x38)
#define EMEX64_MC_REG_DRAM_PATTERN  (EMEX64_MC_BASE + 0x40)
#define EMEX64_MC_REG_DRAM_EYE      (EMEX64_MC_BASE + 0x48)
#define EMEX64_MC_REG_DRAM_LOCK     (EMEX64_MC_BASE + 0x50)
#endif

#define MC_CTRL_PWR_EN              (1ULL << 0)
#define MC_CTRL_PLL_EN              (1ULL << 1)
#define MC_CTRL_ZQ_CAL              (1ULL << 2)
#define MC_CTRL_EYE_TRAIN           (1ULL << 3)
#define MC_CTRL_DRAM_EN             (1ULL << 4)

#define MC_STAT_PWR_OK              (1ULL << 0)
#define MC_STAT_PLL_LOCKED          (1ULL << 1)
#define MC_STAT_ZQ_DONE             (1ULL << 2)
#define MC_STAT_TRAIN_DONE          (1ULL << 3)
#define MC_STAT_READY               (1ULL << 4)
#define MC_ERR_MASK                 (0xFFULL << 8)

#define MC_TIMING_PACK(tcl, trcd, trp, tras) ((uint64_t)(tcl) | ((uint64_t)(trcd) << 8) | ((uint64_t)(trp) << 16) | ((uint64_t)(tras) << 24))

int dram_init(uint64_t *base_out, uint64_t *size_out, uint64_t *eye_out);

bool memory_bootstrap(struct eboot_info *einfo);

#endif /* EBOOT_DRAM_H */
