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

#ifndef __SYS_VM_MAP_H
#define __SYS_VM_MAP_H

#include <sys/vm/vm_address.h>
#include <sys/vm/vm_offset.h>
#include <sys/vm/vm_size.h>
#include <sys/mm/pmap.h>
#include <sys/libmk/spinlock.h>
#include <sys/libmk/kobject.h>

typedef struct vm_map_entry {
    vm_offset_t start_offset;       /* start of entry */
    vm_offset_t end_offset;         /* end of entry */
    vm_prot_t current_protection;   /* protection of entry */
    vm_prot_t max_protection;       /* maximum protection of entry */
    struct vm_map_entry *next;      /* next entry in list */
} *vm_map_entry_t;

typedef struct vm_map {
    kobject_t header;               /* the header of the kobject */
    pmap_t pmap;                    /* hardware page tables */
    vm_address_t minimum_address;   /* lowest valid virtual address */
    vm_address_t maximum_address;   /* highest valid virtual address */
    struct vm_map_entry *entries;   /* sorted list of entries */
} *vm_map_t;

#endif /* __SYS_VM_MAP_H */
