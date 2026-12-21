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
#include <mk/vm/vm_address.h>
#include <mk/vm/vm_region.h>
#include <mk/vm/vm_size.h>
#include <mk/vm/vm_prot.h>
#include <mk/mm/pmap_flags.h>
#include <mk/mk_return.h>
#include <mk/kobject.h>
#include <mk/types.h>

/* the struct */
typedef struct pmap {
    kobject_t header;
    vm_address_t root_table;
    uint16_t asid;
} *pmap_t;

/* microkernel's physical map */
extern pmap_t kernel_pmap;

extern vm_region_t pmap_get_physical_region(void);
extern vm_region_t pmap_get_allocation_region(void);

extern mk_return_t pmap_allocate(pmap_t *pmap, uint16_t asid);

extern mk_return_t pmap_enter(pmap_t pmap, vm_address_t address, vm_address_t physical_address, vm_prot_t protection, pmap_flags_t flags);
extern mk_return_t pmap_remove(pmap_t pmap, vm_address_t address, vm_size_t size);
extern mk_return_t pmap_protect(pmap_t pmap, vm_address_t address, vm_size_t size, vm_prot_t new_protection);
extern mk_return_t pmap_physical_protect(vm_address_t physical_address, vm_prot_t new_protection);
extern mk_return_t pmap_extract(pmap_t pmap, vm_address_t address, vm_address_t *physical_address);

extern boolean_t pmap_is_modified(vm_address_t address);
extern void pmap_clear_modify(vm_address_t address);
extern bool pmap_is_referenced(vm_address_t address);
extern void pmap_clear_reference(vm_address_t address);

extern mk_return_t pmap_activate(pmap_t pmap);

extern mk_return_t pmap_bootstrap(void);
