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

#ifndef __SYS_VM_H
#define __SYS_VM_H

#include <sys/vm/vm_address.h>
#include <sys/vm/vm_size.h>
#include <sys/vm/vm_prot.h>
#include <sys/vm/vm_map.h>
#include <sys/vm/vm_flags.h>
#include <sys/libmk/mk_return.h>
#include <sys/libmk/boolean.h>

extern vm_map_t kernel_vm_map;

/* returns the size of a page */
extern vm_size_t vm_page_size(void);

/* create and manage page tables */
extern mk_return_t vm_map_allocate(vm_map_t *map, vm_address_t minimum_address, vm_address_t maximum_address);

/* top level VM API */
extern mk_return_t vm_allocate(vm_map_t map, vm_address_t *address, vm_size_t size, vm_flags_t flags);
extern mk_return_t vm_deallocate(vm_map_t map, vm_address_t address, vm_size_t size);

extern mk_return_t vm_protect(vm_map_t map, vm_address_t address, vm_size_t size, boolean_t set_maximum, vm_prot_t new_protection);

extern mk_return_t vm_bootstrap(void);

#endif /* __SYS_VM_H */
