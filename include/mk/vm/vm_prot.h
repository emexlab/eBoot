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
 * the protection type indicates the
 * capability a task has over a page
 */
typedef natural_t vm_prot_t;

/* permissions */
#define VM_PROT_NONE            ((vm_prot_t)0x0000)

#define VM_PROT_READ            ((vm_prot_t)0x0001) /* read permission */
#define VM_PROT_WRITE           ((vm_prot_t)0x0002) /* write permission */
#define VM_PROT_EXECUTE         ((vm_prot_t)0x0004) /* execute permission */

/*
 * block VM_PROT_COPY on virtual memory
 * level, that limits for example in place executable
 * memory patching.
 */
#define VM_PROT_NOCHANGE        ((vm_prot_t)0x0008)

/*
 * copies a region of memory without retaining it's
 * maximum permissions, basically a private copy, but
 * can be blocked using VM_PROT_NOCHANGE earlier.
 */
#define VM_PROT_COPY            ((vm_prot_t)0x0010)

/* common combinations */
#define VM_PROT_DEFAULT         (VM_PROT_READ | VM_PROT_WRITE)
#define VM_PROT_EXECUTE_ONLY    (VM_PROT_READ | VM_PROT_EXECUTE)
#define VM_PROT_JIT             (VM_PROT_READ | VM_PROT_WRITE | VM_PROT_EXECUTE)
#define VM_PROT_ALL             (VM_PROT_READ | VM_PROT_WRITE | VM_PROT_EXECUTE)
