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

#ifndef __SYS_PG_H
#define __SYS_PG_H

#include <stddef.h>
#include <stdint.h>
#include <sys/cdefs.h>
#include <sys/mk_return.h>

/* types */
typedef uintptr_t vm_address_t;
typedef uint8_t vm_prot_t;

/* structs */
typedef struct {
    vm_address_t ptb;
} vm_map_t;

/* permissions */
#define VM_PROT_READ        ((vm_prot_t) 0x01)
#define VM_PROT_WRITE       ((vm_prot_t) 0x02)
#define VM_PROT_EXECUTE     ((vm_prot_t) 0x04)

/* constants */
#define VM_PROT_NONE        ((vm_prot_t) 0x00)
#define VM_PROT_DEFAULT     (VM_PROT_READ | VM_PROT_WRITE)
#define VM_PROT_ALL         (VM_PROT_READ | VM_PROT_WRITE | VM_PROT_EXECUTE)

/* ways to get the page size */
__libc_export size_t vm_page_size(void);

/* managing the existence of a memory map */
__libc_export mk_return_t vm_map_alloc(vm_map_t *map);
__libc_export mk_return_t vm_map_dealloc(vm_map_t *map);

#endif /* __SYS_PG_H */
