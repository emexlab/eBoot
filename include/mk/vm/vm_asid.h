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

#include <stdint.h>
#include <mk/mk_return.h>

/*
 * is the value that represents a
 * address space identifier, which is
 * important for efficient TLBs.
 */
typedef uint16_t vm_asid_t;

#define VM_ASID_MIN ((vm_asid_t)0x0)
#define VM_ASID_MAX ((vm_asid_t)UINT16_MAX)

/*
 * generates a random 16bit address
 * space identifier if not running out
 * and in this micro kernel asid reuse
 * is not yet necessary. If this changes
 * this comment changes too.
 */
mk_return_t vm_asid_generate(vm_asid_t *asid);
