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

#include <mk/vm/vm_address.h>
#include <mk/vm/vm_size.h>
#include <mk/vm/vm_prot.h>
#include <mk/mm/pm_flags.h>
#include <mk/mk_return.h>

/* pm stands for page manager! OwO */

/* the bootstrap */
extern mk_return_t pm_bootstrap(void);
extern mk_return_t pm_bootstrap_stage2(void);

/*
 * those will allocate and release physical memory
 * with actual physical mappings, nothing tho
 * synchronizes the state with the rest, so if
 * you do anything fishy, please do not use this
 * layer, use the vm_* layer if you are able to and
 * kernel_vm_map to allocate, deallocate and
 * managing memory and it's protection at the kernel
 * level.
 *
 * this is just meant as a low level helping allocator
 * as the base of everything since vm_map_t is a
 * kernel object and kernel object's are
 * memory managed by the pm_* API.
 */
extern mk_return_t pm_allocate(vm_address_t *address, vm_size_t size, pm_flags_t flags);
extern mk_return_t pm_deallocate(vm_address_t address, vm_size_t size);

/*
 * this is to alter protection using a higher level
 * API that pmap but not as high level as vm_*
 */
extern mk_return_t pm_protect(vm_address_t address, vm_size_t size, vm_prot_t new_protection);
