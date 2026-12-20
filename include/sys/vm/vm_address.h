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

#ifndef __SYS_VM_ADDRESS_H
#define __SYS_VM_ADDRESS_H

#include <stdint.h>

/* addresses are addresses xD */
typedef uintptr_t vm_address_t;

/* constants */
#define VM_ADDRESS_MIN  ((vm_address_t)(0x0))
#define VM_ADDRESS_MAX  ((vm_address_t)(UINTPTR_MAX))

#endif /* __SYS_VM_ADDRESS_H */
