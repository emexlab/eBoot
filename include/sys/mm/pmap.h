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

#ifndef __SYS_PMAP_H
#define __SYS_PMAP_H

#include <stdint.h>
#include <sys/vm/vm_address.h>
#include <sys/vm/vm_size.h>
#include <sys/vm/vm_prot.h>
#include <sys/mm/pm_flags.h>
#include <sys/libmk/mk_return.h>
#include <sys/libmk/kobject.h>
#include <sys/libmk/boolean.h>

/* the struct */
typedef struct pmap {
    kobject_t header;
    vm_address_t root_table;
    uint16_t asid;
} *pmap_t;

/* microkernel's physical map */
extern pmap_t kernel_pmap;

extern mk_return_t pmap_allocate(pmap_t *pmap, uint16_t asid);

extern mk_return_t pmap_enter(pmap_t pmap, vm_address_t address, vm_address_t physical_address, vm_prot_t protection, pm_flags_t flags);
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

#endif /* __SYS_PMAP_H */
