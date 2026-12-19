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

#ifndef __SYS_OBJ_ALLOC_H
#define __SYS_OBJ_ALLOC_H

/* reference: https://github.com/emexlab/Nyxian/blob/main/Nyxian/LindChain/ProcEnvironment/Surface/libkern/obj/alloc.h */

#include <sys/obj/types.h>
#include <sys/vm/vm_size.h>
#include <sys/libmk/mk_return.h>

extern mk_return_t kobject_alloc(kobject_t **ko, kobject_main_event_handler_t handler);

extern mk_return_t kobject_copy(kobject_t **ko_copy, kobject_t *ko);
extern mk_return_t *kobject_snapshot(kobject_snapshot_t **kos, kobject_t *ko, ObjSnapFlavour flavour);
extern vm_size_t kobject_size(kobject_main_event_handler_t handler);
extern bool kobject_snapshot_into_mem(void *mem, kobject_t *ko, ObjSnapFlavour flavour);

#endif /* __SYS_OBJ_ALLOC_H */
