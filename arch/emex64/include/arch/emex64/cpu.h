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

#include <mk/vm/vm_size.h>

/* memory helper macros */
#define CPU_PAGE_SIZE           (vm_size_t)0x2000
#define CPU_PAGE_MASK           (CPU_PAGE_SIZE - 1)
#define CPU_PAGE_ROUND_DOWN(x)  ((x) & ~((CPU_PAGE_SIZE) - 1))
#define CPU_PAGE_ROUND_UP(x)    (((x) + (CPU_PAGE_SIZE) - 1) & ~((CPU_PAGE_SIZE) - 1))
#define CPU_IS_ALIGNED_64(addr) (((addr) & 0x7) == 0)

static inline void cpu_relax(void)
{
    __asm__ __volatile__("pause" : : : "memory");
}
