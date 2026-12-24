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

#include <stdio.h>
#include <mk/mm/pm.h>
#include <mk/mm/slab.h>
#include <mk/vm/vm.h>
#include <mk/vm/vm_asid.h>
#include <mk/spinlock.h>
#include <mk/kpanic.h>

typedef struct {
    vm_map_entry_t entries[VM_MAP_ENTRY_MAX];
    natural_t cnt;
} *vm_map_entry_array_t;

static vm_map_entry_t __vm_create_map_entry_with_pmap(pmap_t pmap,
                                                      vm_address_t virtual_address,
                                                      vm_size_t size)
{
    /* allocating page for physical mapping coord */
    vm_address_t physical_address;
    if(pm_allocate(&physical_address, size, PM_FLAGS_ANYWHERE) != MK_SUCCESS)
    {
        return NULL;
    }

    /* now we can create the mapping */
    vm_mapping_t mapping;
    if(!vm_mapping_make_with_ptr(physical_address, virtual_address, size, &mapping))
    {
        pm_deallocate(physical_address, size);
        return NULL;
    }

    vm_address_t entry_address;
    if(pm_allocate(&entry_address, (vm_size_t)sizeof(struct vm_map_entry), PM_FLAGS_ANYWHERE) != MK_SUCCESS)
    {
        pm_deallocate(physical_address, size);
        return NULL;
    }
    vm_map_entry_t entry = (vm_map_entry_t)entry_address;

    /* populate entry */
    entry->mapping = mapping;
    entry->current_protection = VM_PROT_DEFAULT;
    entry->max_protection = VM_PROT_DEFAULT;
    entry->next = NULL;

    /* now we create a entry within the pmap */
    if(pmap_enter(pmap, virtual_address, physical_address, VM_PROT_DEFAULT, PMAP_FLAGS_WIRED) != MK_SUCCESS)
    {
        pm_deallocate(entry_address, (vm_size_t)sizeof(struct vm_map_entry));
        pm_deallocate(physical_address, size);
        return NULL;
    }

    return entry;
}

static void __vm_destroy_map_entry_with_pmap(pmap_t pmap,
                                             vm_map_entry_t entry)
{
    if(pmap_remove(pmap, entry->mapping.virtual_coord.start_address, entry->mapping.size) != MK_SUCCESS)
    {
        kpanic("failed to remove pmap entry referenced by virtual memory entry");
    }

    if(pm_deallocate(entry->mapping.physical_coord.start_address, entry->mapping.size) != MK_SUCCESS)
    {
        kpanic("failed to deallocate physical allocation of virtual memory entry");
    }

    if(pm_deallocate((vm_address_t)entry, (vm_size_t)sizeof(struct vm_map_entry)) != MK_SUCCESS)
    {
        kpanic("failed to deallocate virtual memory entry");
    }
}

mk_return_t vm_allocate(vm_map_t map,
                        vm_address_t *address,
                        vm_size_t size,
                        vm_flags_t flags)
{
    if(map == NULL || address == NULL || size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* reject unknown flags */
    if((flags & ~VM_FLAGS_ALL) != 0)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* flag sanity checks */
    vm_flags_t placement = flags & (VM_FLAGS_FIXED | VM_FLAGS_ANYWHERE);
    if(placement == 0)
    {
        flags |= VM_FLAGS_ANYWHERE;
    }
    else if(placement == (VM_FLAGS_FIXED | VM_FLAGS_ANYWHERE))
    {
        return MK_INVALID_ARGUMENT;
    }

    /* may need a list of entries */
    vm_map_entry_array_t entries = NULL;
    vm_map_entry_t *entry_slot = &map->entries;
    mk_return_t mkr = MK_SUCCESS;

    /*
     * if the flags say fixed then we need
     * to perform additional sanity checks.
     */
    kobject_lock((kobject_t)map);
    if((flags & VM_FLAGS_FIXED) != 0)
    {
        /* simple wrap around check */
        vm_address_t start_address = *address;
        vm_address_t end_address = start_address + size;
        if(end_address < start_address)
        {
            mkr = MK_INVALID_ARGUMENT;
            goto failure;
        }

        /*
         * the allocation can never be outside
         * of these bounds.
         */
        if(start_address < map->minimum_address ||
           end_address > map->maximum_address)
        {
            mkr = MK_DENIED;
            goto failure;
        }

        /*
         * fixed needs this array on override
         * being set.
         */
        boolean_t overwrite_set = ((flags & VM_FLAGS_OVERWRITE) != 0);
        if(overwrite_set)
        {
            vm_address_t entries_address;
            mkr = pm_allocate(&entries_address, (vm_size_t)sizeof(vm_map_entry_array_t), PM_FLAGS_ANYWHERE);
            if(mkr != MK_SUCCESS)
            {
                mkr = MK_RESOURCE_SHORTAGE;
                goto failure;
            }
            entries = (vm_map_entry_array_t)entries_address;
        }

        /*
         * fixed can never cross certain virtual
         * memory protections, so we have to scan
         * prior registered memory entries.
         */
        vm_map_entry_t entry = map->entries;
        while(entry != NULL)
        {
            /*
             * checking with OR since the virtual memory allocation
             * just has to affect the mapping.. not just cover it.
             */
            if(entry->mapping.virtual_coord.start_address > start_address ||
               entry->mapping.virtual_coord.end_address < end_address)
            {
                /*
                 * allocation does not affect the mapping
                 * in the slightest.
                 */
                entry_slot = &entry->next;
                entry = entry->next;
                continue;
            }

            if(!overwrite_set)
            {
                /* not overwriting */
                mkr = MK_NO_SPACE;
                goto failure;
            }

            /*
             * now we check the permissions of the virtual
             * map entry.
             */
            if((entry->current_protection & VM_PROT_NOCHANGE) == 0)
            {
                /*
                 * it overlapped and it overrides, which
                 * means we need to put it on a list of
                 * mappings to later destroy.
                 */
                entries->entries[entries->cnt++] = entry;
                entry = entry->next;
                continue;
            }

            /* protection was violated */
            mkr = MK_MEMORY_PROTECTION_FAILURE;
            goto failure;
        }
    }
    else
    {
        /* need address randomization */
        mkr = MK_NOT_SUPPORTED;
        goto failure;
    }

    /* populate entry slot */
    *entry_slot = __vm_create_map_entry_with_pmap(map->pmap, CPU_PAGE_ROUND_DOWN(*address), CPU_PAGE_ROUND_UP(size));
    if(*entry_slot == NULL)
    {
        mkr = MK_FAILURE;
        goto failure;
    }

    if(entries != NULL)
    {
        pm_deallocate((vm_address_t)entries, (vm_size_t)sizeof(vm_map_entry_array_t));
    }
    kobject_unlock((kobject_t)map);
    return MK_SUCCESS;

failure:
    if(entries != NULL)
    {
        pm_deallocate((vm_address_t)entries, (vm_size_t)sizeof(vm_map_entry_array_t));
    }
    kobject_unlock((kobject_t)map);
    return mkr;
}

mk_return_t vm_deallocate(vm_map_t map,
                          vm_address_t address,
                          vm_size_t size)
{
    if(map == NULL || size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * bounds check, otherwise a attacker
     * could wrap around and exploit.
     */
    vm_address_t start_address = address;
    vm_address_t end_address = start_address + size;
    if(end_address < start_address)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* WIP */
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_protect(vm_map_t map,
                       vm_address_t address,
                       vm_size_t size,
                       boolean_t set_maximum,
                       vm_prot_t new_protection)
{
    if(map == NULL || size == VM_SIZE_MIN)
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * bounds check, otherwise a attacker
     * could wrap around and exploit.
     */
    vm_address_t start_address = address;
    vm_address_t end_address = start_address + size;
    if(end_address < start_address)
    {
        return MK_INVALID_ARGUMENT;
    }

    (void)set_maximum;
    (void)new_protection;

    /* WIP */
    return MK_NOT_SUPPORTED;
}

mk_return_t vm_bootstrap(void)
{
    (void)__vm_create_map_entry_with_pmap;
    (void)__vm_destroy_map_entry_with_pmap;

    /*
     * we need the kernel pmap first
     * to bootstrap kernel_vm_map.
     */
    if(kernel_pmap == NULL)
    {
        /*
         * yeah, you tried to bootstrap vm
         * before pmap.
         */
        return MK_POLICY;
    }

    /* creating kernel vm_map */
    vm_region_t phys_region = pmap_get_physical_region();
    if(vm_map_allocate(&kernel_vm_map, phys_region.address, phys_region.address + phys_region.size) != MK_SUCCESS)
    {
        return MK_FAILURE;
    }

    return MK_SUCCESS;
}
