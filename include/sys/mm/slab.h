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

#ifndef __SYS_SLAB_H
#define __SYS_SLAB_H

#include <sys/vm/vm_address.h>
#include <sys/vm/vm_size.h>
#include <sys/libmk/mk_return.h>

extern mk_return_t slab_allocate(vm_address_t *address, vm_size_t size);
extern mk_return_t slab_callocate(vm_address_t *address, vm_size_t count, vm_size_t size);
extern mk_return_t slab_reallocate(vm_address_t *address, vm_address_t old_address, vm_size_t new_size);
extern mk_return_t slab_deallocate(vm_address_t address);

extern mk_return_t slab_bootstrap(void);

#endif /* __SYS_SLAB_H */
