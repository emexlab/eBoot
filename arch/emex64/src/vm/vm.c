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

#include <sys/vm/vm.h>
#include <arch/emex64/mmio.h>

vm_size_t vm_page_size(void)
{
    return (vm_size_t)EMEX64_PAGE_SIZE;
}

mk_return_t vm_map_allocate(vm_map_t *map)
{
    (void)map;
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_map_deallocate(vm_map_t map)
{
    (void)map;
    return MK_NOT_SUPPORTED;
}
