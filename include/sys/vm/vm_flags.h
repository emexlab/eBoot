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

#ifndef __SYS_VM_FLAGS_H
#define __SYS_VM_FLAGS_H

#include <sys/vm/vm_address.h>

/* the way somethere is allocated */
typedef uint32_t vm_flags_t;

#define VM_FLAGS_FIXED              (vm_flags_t)0x0000
#define VM_FLAGS_ANYWHERE           (vm_flags_t)0x0001
#define VM_FLAGS_PURGABLE           (vm_flags_t)0x0002
#define VM_FLAGS_RANDOM_ADDR        (vm_flags_t)0x0008  /* enabled by default */
#define VM_FLAGS_PERMANENT          (vm_flags_t)0x0080
#define VM_FLAGS_OVERWRITE          (vm_flags_t)0x4000

#define VM_FLAGS_USER_ALLOCATE      (VM_FLAGS_FIXED | VM_FLAGS_ANYWHERE | VM_FLAGS_PURGABLE | VM_FLAGS_RANDOM_ADDR | VM_FLAGS_PERMANENT | VM_FLAGS_OVERWRITE)
#define VM_FLAGS_ALL                (VM_FLAGS_FIXED | VM_FLAGS_ANYWHERE | VM_FLAGS_PURGABLE | VM_FLAGS_RANDOM_ADDR | VM_FLAGS_PERMANENT | VM_FLAGS_OVERWRITE)

#endif /* __SYS_VM_FLAGS_H */
