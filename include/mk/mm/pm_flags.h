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

#pragma once

#include <mk/types.h>

/*
 * this flags type indicates the
 * attributes of a physical map
 * entry.
 */
typedef natural_t pm_flags_t;

/* flags */
#define PM_FLAGS_ANYWHERE       (pm_flags_t)0x0001
#define PM_FLAGS_FIXED          (pm_flags_t)0x0002
#define PM_FLAGS_OVERWRITE      (pm_flags_t)0x0004  /* together with FIXED it can override a physical mapping */
#define PM_FLAGS_PERMANENT      (pm_flags_t)0x0008
#define PM_FLAGS_PHYSICAL_ONLY  (pm_flags_t)0x0010  /* needed for pmap's pages */

/* constants */
#define PM_FLAGS_ALL            (PM_FLAGS_ANYWHERE | PM_FLAGS_FIXED | PM_FLAGS_OVERWRITE | PM_FLAGS_PERMANENT | PM_FLAGS_PHYSICAL_ONLY)
#define PM_FLAGS_DEFAULT        PM_FLAGS_ANYWHERE
