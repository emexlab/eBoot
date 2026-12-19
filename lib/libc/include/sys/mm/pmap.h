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
#include <sys/mk_return.h>

/* the struct */
typedef struct pmap {
    vm_address_t root_table;
    uint16_t asid;
} *pmap_t;

/* microkernel's physical map */
extern pmap_t mkern_pmap;

mk_return_t pmap_bootstrap(void);

#endif /* __SYS_PMAP_H */
