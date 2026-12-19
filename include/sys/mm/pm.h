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

#ifndef __SYS_PM_H
#define __SYS_PM_H

#include <sys/vm/vm_address.h>
#include <sys/vm/vm_size.h>
#include <sys/libmk/mk_return.h>

/* pm stands for page manager! OwO */

/* the bootstrap */
extern mk_return_t pm_bootstrap(void);

/* yk, to allocate and release */
extern mk_return_t pm_allocate(vm_address_t *address, vm_size_t size);
extern mk_return_t pm_deallocate(vm_address_t address);
extern mk_return_t pm_reserve_range(vm_address_t address, vm_size_t size);

#endif /* __SYS_PM_H */
