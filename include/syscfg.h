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

#ifndef EBOOT_SYSCFG_H
#define EBOOT_SYSCFG_H

#include <stdint.h>

typedef enum: uint64_t {
    kSCChipProductionTypeDevelopment =          0x00,
    kSCChipProductionTypeProduction =           0x01,
} SCChipProductionType;

typedef enum: uint64_t {
    kSCChipSecurityEnforcementCodeSignature =   (1ULL << 0),
    kSCChipSecurityEnforcementNonce =           (1ULL << 1),
} SCChipSecurityEnforcement;

/* read-only configuration */
uint64_t syscfg_get_mapping_version(void);
uint64_t syscfg_get_ecid(void);
uint16_t syscfg_get_cpid(void);
uint32_t syscfg_get_bdid(void);
SCChipProductionType syscfg_get_cpro(void);
SCChipSecurityEnforcement syscfg_get_csec(void);
uint64_t syscfg_get_cepo(void);
uint64_t syscfg_get_cprv(void);

/* write configuration */
void syscfg_lock(void);
const char *syscfg_get_srnm(void);

const char *syscfg_get_chipset_str(void);

#endif /* EBOOT_SYSCFG_H */
