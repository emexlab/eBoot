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

#ifndef EBOOT_PLATFORM_H
#define EBOOT_PLATFORM_H

#include <stdint.h>

/* the shit before syscfg was a thing */
uint64_t platform_get_ecid(void);
uint16_t platform_get_cpid(void);
const char *platform_get_chipset_str(void);

/* system configuration */
uint64_t platform_syscfg_get_mapping_version(void);

#endif /* EBOOT_PLATFORM_H */
