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
#include <mk/vm/vm_mapping.h>
#include <mk/vm/vm_size.h>
#include <mk/mm/pmap.h>
#include <mk/spinlock.h>
#include <mk/kobject.h>
#include <mk/types.h>

#define VM_MAP_ENTRY_MAX    ((natural_t)4096)

typedef struct vm_map_entry {
    /* actual memory mapping */
    vm_mapping_t mapping;

    /*
     * protection of the entry, while
     * maximum entry cannot be bypassed
     * it is there to protect further
     * than just paging.
     */
    vm_prot_t current_protection;
    vm_prot_t max_protection;

    /* next entry in list */
    struct vm_map_entry *next;
} *vm_map_entry_t;

typedef struct vm_map {
    kobject_t header;

    /*
     * machine dependent hardware page
     * tables collection object.
     */
    pmap_t pmap;

    /*
     * lowest and highest valid virtual
     * address, their purpose is enforcing
     * a boundary.
     */
    vm_address_t minimum_address;
    vm_address_t maximum_address;

    /* sorted list of entries */
    natural_t entry_cnt;
    struct vm_map_entry *entries;
} *vm_map_t;

/*
 * the kernel's virtual memory map
 * this is created on vm_bootstrap()
 * it is the primary way of managing
 * kernel memory. Everything prior
 * uses the pm_* API, but everything
 * after it is supposed to use vm_*
 * as the lowest level memory
 * management API.
 */
extern vm_map_t kernel_vm_map;

/* creates new vm_map */
extern mk_return_t vm_map_allocate(vm_map_t *map, vm_address_t minimum_address, vm_address_t maximum_address);
