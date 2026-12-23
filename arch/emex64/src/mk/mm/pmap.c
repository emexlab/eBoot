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
#include <stdbool.h>
#include <string.h>
#include <fw.h>
#include <mk/spinlock.h>
#include <mk/mm/pmap.h>
#include <mk/mm/pm.h>
#include <arch/emex64/mmio.h>
#include <arch/emex64/cr.h>
#include <arch/emex64/mmu.h>

#define EMEX64_PT_LEVELS        4
#define EMEX64_PT_ENTRIES       1024ULL
#define EMEX64_PT_INDEX_MASK    0x3FFULL
#define EMEX64_VA_MAX           (1ULL << 53)

#define PMAP_PTE_USAGE          (EMEX64_MMU_PT_DIRTY | EMEX64_MMU_PT_ACCESSED)

static boolean_t bootstrapped = FALSE;
static spinlock_t lock = SPINLOCK_INIT;
static uint64_t cr_ptb_old = 0;

static void pmaplock_lock(void)
{
    spinlock_lock(&lock);
    cr_ptb_old = cr_read(EMEX64_CR_CRPTB);
    cr_write(EMEX64_CR_CRPTB, 0);
}

static void pmaplock_unlock(void)
{
    spinlock_unlock(&lock);
    cr_write(EMEX64_CR_CRPTB, cr_ptb_old);
}

pmap_t kernel_pmap = NULL;

static const uint8_t pmap_level_shifts[EMEX64_PT_LEVELS] = { 43, 33, 23, 13 };

struct pv_entry {
    struct pv_entry *next;
    pmap_t pmap;
    vm_address_t virtual_address;
};

static struct pv_entry **pv_heads;
static uint8_t *pv_usage;
static uint64_t pv_pages;
static struct pv_entry *pv_free_list;

static struct pv_entry *pv_allocate(void)
{
    if(pv_free_list == NULL)
    {
        vm_address_t address;
        mk_return_t mkr = pm_allocate(&address, EMEX64_PAGE_SIZE, PM_FLAGS_PHYSICAL_ONLY);
        if(mkr != MK_SUCCESS)
        {
            return NULL;
        }
        struct pv_entry *page = (struct pv_entry *)address;
        for(uint64_t i = 0; i < EMEX64_PAGE_SIZE / sizeof(struct pv_entry); i++)
        {
            page[i].next = pv_free_list;
            pv_free_list = &page[i];
        }
    }

    struct pv_entry *pv = pv_free_list;
    pv_free_list = pv->next;
    return pv;
}

static void pv_release(struct pv_entry *pv)
{
    /* TODO: actually release */
    pv->next = pv_free_list;
    pv_free_list = pv;
}

static int64_t pv_index(pmap_t pmap,
                        uint64_t pte)
{
    if(pv_heads == NULL || pmap == kernel_pmap || (pte & EMEX64_MMU_PT_MMIO) != 0)
    {
        return -1;
    }
    uint64_t idx = (pte & EMEX64_MMU_PTB_PFN_MASK) >> 8;
    return idx < pv_pages ? (int64_t)idx : -1;
}

static boolean_t pv_remember(pmap_t pmap,
                             vm_address_t address,
                             uint64_t pte)
{
    int64_t idx = pv_index(pmap, pte);
    if(idx < 0)
    {
        return TRUE;
    }

    struct pv_entry *pv = pv_allocate();
    if(pv == NULL)
    {
        return FALSE;
    }
    pv->pmap = pmap;
    pv->virtual_address = address;
    pv->next = pv_heads[idx];
    pv_heads[idx] = pv;
    return TRUE;
}

static void pv_forget(pmap_t pmap,
                      vm_address_t address,
                      uint64_t pte)
{
    int64_t idx = pv_index(pmap, pte);
    if(idx < 0)
    {
        return;
    }

    pv_usage[idx] |= (uint8_t)(pte & PMAP_PTE_USAGE);
    for(struct pv_entry **link = &pv_heads[idx]; *link != NULL; link = &(*link)->next)
    {
        if((*link)->pmap == pmap && (*link)->virtual_address == address)
        {
            struct pv_entry *pv = *link;
            *link = pv->next;
            pv_release(pv);
            return;
        }
    }
}

static int64_t pv_page(vm_address_t physical_address)
{
    uint64_t idx = physical_address >> 13;
    return (pv_heads != NULL && idx < pv_pages) ? (int64_t)idx : -1;
}

vm_region_t pmap_get_physical_region(void)
{
    return (vm_region_t){
        .address = VM_ADDRESS_MIN,
        .size = (vm_size_t)EMEX64_PAGE_ROUND_DOWN(mmio_read64(EMEX64_MC_REG_SIZE)),
    };
}

vm_region_t pmap_get_allocation_region(void)
{
    extern char __eboot_end[] __attribute__((visibility("hidden")));
    return (vm_region_t){
        .address = (vm_address_t)__eboot_end,
        .size = (vm_size_t)(EMEX64_PAGE_ROUND_DOWN(mmio_read64(EMEX64_MC_REG_SIZE)) - (vm_size_t)__eboot_end),
    };
}

static inline void pmap_tlb_flush(pmap_t pmap,
                                  vm_address_t address)
{
    __asm__ __volatile__("tlbi %0, %1" : : "r"(address), "r"((uint64_t)pmap->asid) : "memory");
}

/* first serious symbol of this API */
static vm_address_t pmap_allocate_table(void)
{
    /* let's hope it is ready */
    vm_address_t table_address;
    mk_return_t mkr = pm_allocate(&table_address, (vm_size_t)EMEX64_PAGE_SIZE, PM_FLAGS_PHYSICAL_ONLY);
    if(mkr != MK_SUCCESS)
    {
        return VM_ADDRESS_MIN;
    }
    memset((void*)table_address, 0, EMEX64_PAGE_SIZE);
    return table_address;
}

/* the "crypto" */
static inline uint64_t pmap_encode_pfn(vm_address_t paddr)
{
    return ((paddr >> 13) << 8) & EMEX64_MMU_PTB_PFN_MASK;
}

static inline vm_address_t pmap_decode_pfn(uint64_t entry)
{
    return ((entry & EMEX64_MMU_PTB_PFN_MASK) >> 8) << 13;
}

static inline uint64_t pmap_encode_flags(pmap_t pmap,
                                         vm_prot_t protection,
                                         pmap_flags_t flags,
                                         bool mmio)
{
    (void)flags;
    uint64_t pte_flags = EMEX64_MMU_PT_PRESENT;

    if((protection & VM_PROT_READ) != 0)
    {
        pte_flags |= EMEX64_MMU_PT_READ;
    }
    if((protection & VM_PROT_WRITE) != 0)
    {
        pte_flags |= EMEX64_MMU_PT_WRITE;
    }
    if((protection & VM_PROT_EXECUTE) != 0)
    {
        pte_flags |= EMEX64_MMU_PT_EXEC;
    }
    if(mmio)
    {
        pte_flags |= EMEX64_MMU_PT_MMIO;
    }
    if(pmap != kernel_pmap)
    {
        pte_flags |= EMEX64_MMU_PT_USER;
    }

    return pte_flags;
}

static vm_address_t pmap_walk(pmap_t pmap,
                              vm_address_t address,
                              boolean_t create)
{
    /*
     * lets walk that puppy =3
     * does it find it's way to home?
     * to it's owner?
     * hmmmm~~
     */
    uint64_t *table = (uint64_t*)pmap->root_table;

    /* yk the usual emex64 MMU math */
    for(int level = 0; level < EMEX64_PT_LEVELS - 1; level++)
    {
        uint64_t idx = (address >> pmap_level_shifts[level]) & EMEX64_PT_INDEX_MASK;
        uint64_t entry = table[idx];

        if((entry & EMEX64_MMU_PT_PRESENT) == 0)
        {
            if(!create)
            {
                return VM_ADDRESS_MIN;
            }

            vm_address_t next_table = pmap_allocate_table();
            if(next_table == VM_ADDRESS_MIN)
            {
                return VM_ADDRESS_MIN;
            }

            entry = pmap_encode_pfn(next_table) | EMEX64_MMU_PT_PRESENT;
            table[idx] = entry;
        }

        table = (uint64_t *)pmap_decode_pfn(entry);
    }

    uint64_t leaf_idx = (address >> pmap_level_shifts[3]) & EMEX64_PT_INDEX_MASK;
    return (vm_address_t)&table[leaf_idx];
}

static mk_return_t pmap_free_level(pmap_t pmap,
                                   uint64_t *table,
                                   int level,
                                   vm_address_t address_base)
{
    if(table == NULL)
    {
        return MK_INVALID_ARGUMENT;
    }

    for(uint64_t i = 0; i < EMEX64_PT_ENTRIES; i++)
    {
        if((table[i] & EMEX64_MMU_PT_PRESENT) == 0)
        {
            continue;
        }

        vm_address_t address = address_base | (i << pmap_level_shifts[level]);
        if(level < EMEX64_PT_LEVELS - 1)
        {
            uint64_t *child = (uint64_t *)pmap_decode_pfn(table[i]);
            pmap_free_level(pmap, child, level + 1, address);
        }
        else
        {
            pv_forget(pmap, address, table[i]);
        }
    }

    /* you never know... */
    mk_return_t mkr = pm_deallocate((vm_address_t)table, EMEX64_PAGE_SIZE);
    if(mkr != MK_SUCCESS)
    {
        return MK_FAILURE;
    }

    return MK_SUCCESS;
}

static mk_return_t mk_pmap_main_handler(kobject_t *karr,
                                        ObjEvent event,
                                        uint64_t value)
{
    (void)value;

    /* handle size request */
    if(karr == NULL)
    {
        return (mk_return_t)sizeof(struct pmap);
    }

    /* get our pmap kobj =3 */
    pmap_t pmap = (pmap_t)karr[0];

    switch(event)
    {
        case kObjEventInit:
            verbosef("[%T:MKPMAP:Init] initializing pmap @ %p\n", pmap);

            pmap->root_table = pmap_allocate_table();   /* need a new physical map lol */
            if(pmap->root_table == VM_ADDRESS_MIN)
            {
                verbosef("[%T:MKPMAP:Init] failed to allocate root page table for pmap @ %p\n", pmap);
                return MK_FAILURE;
            }
            verbosef("[%T:MKPMAP:Init] allocated root page table @ 0x%llx for pmap @ %p\n", pmap->root_table, pmap);

            return MK_SUCCESS;
        case kObjEventCopy:
        case kObjEventSnapshot:
            return MK_NOT_SUPPORTED;
        case kObjEventDeinit:
        {
            verbosef("[%T:MKPMAP:Deinit] deinitializing pmap @ %p\n", pmap);

            /*
             * if you ever call it on the kernel
             * pmap you must be suicidal OWO.
             */
            if(pmap == NULL || pmap == kernel_pmap)
            {
                return MK_INVALID_ARGUMENT;
            }

            mk_return_t mkr = pmap_free_level(pmap, (uint64_t*)pmap->root_table, 0, 0);
            if(mkr != MK_SUCCESS)
            {
                return MK_FAILURE;
            }

            [[fallthrough]];
        }
        case kObjEventInvalidate:
        case kObjEventUnregister:
        case kObjEventNone:
        default:
            return MK_SUCCESS;
    }
}

static mk_return_t pmap_allocate_locked(pmap_t *pmap,
                                        uint16_t asid)
{
    if(pmap == NULL)
    {
        return MK_INVALID_ARGUMENT;
    }

    /* allocate the kobject */
    pmap_t new_pmap;
    mk_return_t mr = kobject_allocate((kobject_t*)&new_pmap, mk_pmap_main_handler);
    if(mr != MK_SUCCESS)
    {
        return MK_FAILURE;
    }
    new_pmap->asid = asid;

    /* and exporting */
    *pmap = new_pmap;

    return MK_SUCCESS;
}

static mk_return_t pmap_enter_locked(pmap_t pmap,
                                     vm_address_t address,
                                     vm_address_t physical_address,
                                     vm_prot_t protection,
                                     pmap_flags_t flags)
{
    if(pmap == NULL || pmap->root_table == VM_ADDRESS_MIN || address >= EMEX64_VA_MAX)
    {
        return MK_INVALID_ARGUMENT;
    }

    /*
     * round both boundaries, since you
     * literally cannot do shit with
     * unaligned addresses.
     */
    address = EMEX64_PAGE_ROUND_DOWN(address);
    physical_address = EMEX64_PAGE_ROUND_DOWN(physical_address);

    /*
     * when address is within MMIO bounds
     * we have to append the EMEX64_MMIO_BASE
     * flag.
     */
    boolean_t requires_mmio = FALSE;
    if(physical_address >= EMEX64_MMIO_BASE)
    {
        physical_address -= EMEX64_MMIO_BASE;
        requires_mmio = TRUE;
    }

    /*
     * emex64 has obviously a virtual address
     * space size limitation.
     */
    if(physical_address >= EMEX64_VA_MAX)
    {
        return MK_INVALID_ADDRESS;
    }

    /*
     * address to page table entry
     * so we can finally populate it
     * with the new mapping properties.
     */
    vm_address_t pte_address = pmap_walk(pmap, address, TRUE);
    if(pte_address == VM_ADDRESS_MIN)
    {
        /*
         * if no pte it means it is
         * not mapped lol.
         */
        return MK_NO_ACCESS;
    }

    uint64_t old_pte = *((uint64_t*)pte_address);
    uint64_t new_pte = pmap_encode_pfn(physical_address) | pmap_encode_flags(pmap, protection, flags, requires_mmio);
    boolean_t present = (old_pte & EMEX64_MMU_PT_PRESENT) != 0;
    boolean_t same_page = present && ((old_pte ^ new_pte) & (EMEX64_MMU_PTB_PFN_MASK | EMEX64_MMU_PT_MMIO)) == 0;

    if(same_page)
    {
        new_pte |= old_pte & PMAP_PTE_USAGE;
    }
    else
    {
        if(!pv_remember(pmap, address, new_pte))
        {
            return MK_FAILURE;
        }
        if(present)
        {
            pv_forget(pmap, address, old_pte);
        }
    }

    *((uint64_t*)pte_address) = new_pte;
    if(present)
    {
        pmap_tlb_flush(pmap, address);
    }

    return MK_SUCCESS;
}

static mk_return_t pmap_activate_locked(pmap_t pmap)
{
    cr_write(EMEX64_CR_CRPTB, (((uint64_t)pmap->asid) << EMEX64_MMU_ASID_SHIFT) | pmap_encode_pfn((uint64_t)pmap->root_table) | EMEX64_MMU_PT_PRESENT);
    return MK_SUCCESS;
}

mk_return_t pmap_allocate(pmap_t *pmap,
                          uint16_t asid)
{
    pmaplock_lock();
    if(!bootstrapped)
    {
        pmaplock_unlock();
        return MK_FAILURE;
    }

    mk_return_t mkr = pmap_allocate_locked(pmap, asid);
    pmaplock_unlock();
    return mkr;
}

mk_return_t pmap_enter(pmap_t pmap,
                       vm_address_t address,
                       vm_address_t physical_address,
                       vm_prot_t protection,
                       pmap_flags_t flags)
{
    pmaplock_lock();
    if(!bootstrapped)
    {
        pmaplock_unlock();
        return MK_FAILURE;
    }

    mk_return_t mkr = pmap_enter_locked(pmap, address, physical_address, protection, flags);
    pmaplock_unlock();
    return mkr;
}

mk_return_t pmap_remove(pmap_t pmap,
                        vm_address_t address,
                        vm_size_t size)
{
    pmaplock_lock();
    if(!bootstrapped)
    {
        pmaplock_unlock();
        return MK_FAILURE;
    }

    /* a range lol */
    vm_address_t end_address = address + size;
    if(pmap == NULL || pmap->root_table == VM_ADDRESS_MIN || end_address <= address)
    {
        pmaplock_unlock();
        return MK_INVALID_ARGUMENT;
    }

    /* must always be aligned */
    address = EMEX64_PAGE_ROUND_DOWN(address);
    if(end_address > EMEX64_VA_MAX)
    {
        end_address = EMEX64_VA_MAX;
    }

    /* now unmapping the range */
    for(vm_address_t addr = address; addr < end_address; addr += EMEX64_PAGE_SIZE)
    {
        vm_address_t pte_address = pmap_walk(pmap, addr, FALSE);
        if(pte_address != VM_ADDRESS_MIN && (*((uint64_t*)pte_address) & EMEX64_MMU_PT_PRESENT) != 0)
        {
            pv_forget(pmap, addr, *((uint64_t*)pte_address));
            *((uint64_t*)pte_address) = 0;
            pmap_tlb_flush(pmap, addr);
        }
    }

    pmaplock_unlock();
    return MK_SUCCESS;
}

mk_return_t pmap_protect(pmap_t pmap,
                         vm_address_t address,
                         vm_size_t size,
                         vm_prot_t new_protection)
{
    pmaplock_lock();
    if(!bootstrapped)
    {
        pmaplock_unlock();
        return MK_FAILURE;
    }

    /* and again the same game */
    vm_address_t end_address = address + size;
    if(pmap == NULL || pmap->root_table == VM_ADDRESS_MIN || end_address <= address)
    {
        pmaplock_unlock();
        return MK_INVALID_ARGUMENT;
    }

    /* must always be aligned */
    address = EMEX64_PAGE_ROUND_DOWN(address);
    if(end_address > EMEX64_VA_MAX)
    {
        end_address = EMEX64_VA_MAX;
    }

    /* apply new page protection boundaries */
    for(vm_address_t addr = address; addr < end_address; addr += EMEX64_PAGE_SIZE)
    {
        vm_address_t pte_address = pmap_walk(pmap, addr, FALSE);
        if(pte_address != VM_ADDRESS_MIN && (*((uint64_t*)pte_address) & EMEX64_MMU_PT_PRESENT) != 0)
        {
            if(new_protection == VM_PROT_NONE)
            {
                pv_forget(pmap, addr, *((uint64_t*)pte_address));
                *((uint64_t*)pte_address) = 0;
                pmap_tlb_flush(pmap, addr);
                continue;
            }

            /*
             * when address is within MMIO bounds
             * we have to append the EMEX64_MMIO_BASE
             * flag.
             */
            bool requires_mmio = FALSE;
            if(addr >= EMEX64_MMIO_BASE)
            {
                requires_mmio = TRUE;
            }

            pmap_flags_t flags = PMAP_FLAGS_WIRED;
            uint64_t pfn_bits = *((uint64_t*)pte_address) & EMEX64_MMU_PTB_PFN_MASK;
            *((uint64_t*)pte_address) = pfn_bits | pmap_encode_flags(pmap, new_protection, flags, requires_mmio) | (*((uint64_t*)pte_address) & PMAP_PTE_USAGE);
            pmap_tlb_flush(pmap, addr);
        }
    }

    pmaplock_unlock();
    return MK_SUCCESS;
}

mk_return_t pmap_physical_protect(vm_address_t physical_address,
                                  vm_prot_t new_protection)
{
    pmaplock_lock();
    if(!bootstrapped)
    {
        pmaplock_unlock();
        return MK_FAILURE;
    }

    int64_t idx = pv_page(physical_address);
    if(idx < 0 || (new_protection & VM_PROT_WRITE) != 0)
    {
        pmaplock_unlock();
        return MK_INVALID_ARGUMENT;
    }

    if(new_protection == VM_PROT_NONE)
    {
        while(pv_heads[idx] != NULL)
        {
            struct pv_entry *pv = pv_heads[idx];
            vm_address_t pte_address = pmap_walk(pv->pmap, pv->virtual_address, FALSE);
            if(pte_address != VM_ADDRESS_MIN && (*((uint64_t*)pte_address) & EMEX64_MMU_PT_PRESENT) != 0)
            {
                pv_usage[idx] |= (uint8_t)(*((uint64_t*)pte_address) & PMAP_PTE_USAGE);
                *((uint64_t*)pte_address) = 0;
                pmap_tlb_flush(pv->pmap, pv->virtual_address);
            }
            pv_heads[idx] = pv->next;
            pv_release(pv);
        }
        pmaplock_unlock();
        return MK_SUCCESS;
    }

    uint64_t drop = EMEX64_MMU_PT_WRITE;
    if((new_protection & VM_PROT_EXECUTE) == 0)
    {
        drop |= EMEX64_MMU_PT_EXEC;
    }
    for(struct pv_entry *pv = pv_heads[idx]; pv != NULL; pv = pv->next)
    {
        vm_address_t pte_address = pmap_walk(pv->pmap, pv->virtual_address, FALSE);
        if(pte_address != VM_ADDRESS_MIN && (*((uint64_t*)pte_address) & drop) != 0)
        {
            *((uint64_t*)pte_address) &= ~drop;
            pmap_tlb_flush(pv->pmap, pv->virtual_address);
        }
    }

    pmaplock_unlock();
    return MK_SUCCESS;
}

mk_return_t pmap_extract(pmap_t pmap,
                         vm_address_t address,
                         vm_address_t *physical_address)
{
    pmaplock_lock();
    if(!bootstrapped)
    {
        pmaplock_unlock();
        return MK_FAILURE;
    }

    if(pmap == NULL || pmap->root_table == VM_ADDRESS_MIN || physical_address == NULL || address >= EMEX64_VA_MAX)
    {
        pmaplock_unlock();
        return MK_INVALID_ARGUMENT;
    }

    vm_address_t pte_address = pmap_walk(pmap, address, FALSE);
    if(pte_address == VM_ADDRESS_MIN || (*((uint64_t*)pte_address) & EMEX64_MMU_PT_PRESENT) == 0)
    {
        pmaplock_unlock();
        return MK_FAILURE;
    }

    vm_address_t phys_base = pmap_decode_pfn(*((uint64_t*)pte_address));
    if((*((uint64_t*)pte_address) & EMEX64_MMU_PT_MMIO) != 0)
    {
        phys_base += EMEX64_MMIO_BASE;
    }

    *physical_address = phys_base + (address & EMEX64_PAGE_MASK);
    pmaplock_unlock();
    return MK_SUCCESS;
}

mk_return_t pmap_activate(pmap_t pmap)
{
    pmaplock_lock();
    if(!bootstrapped)
    {
        pmaplock_unlock();
        return MK_FAILURE;
    }

    mk_return_t mkr = pmap_activate_locked(pmap);
    pmaplock_unlock();
    return mkr;
}

static boolean_t pv_test(vm_address_t physical_address,
                         uint64_t bit)
{
    int64_t idx = pv_page(physical_address);
    if(idx < 0)
    {
        return FALSE;
    }
    if((pv_usage[idx] & bit) != 0)
    {
        return TRUE;
    }
    for(struct pv_entry *pv = pv_heads[idx]; pv != NULL; pv = pv->next)
    {
        vm_address_t pte_address = pmap_walk(pv->pmap, pv->virtual_address, FALSE);
        if(pte_address != VM_ADDRESS_MIN && (*((uint64_t*)pte_address) & bit) != 0)
        {
            return TRUE;
        }
    }
    return FALSE;
}

static void pv_clear(vm_address_t physical_address,
                     uint64_t bit)
{
    int64_t idx = pv_page(physical_address);
    if(idx < 0)
    {
        return;
    }
    pv_usage[idx] &= (uint8_t)~bit;
    for(struct pv_entry *pv = pv_heads[idx]; pv != NULL; pv = pv->next)
    {
        vm_address_t pte_address = pmap_walk(pv->pmap, pv->virtual_address, FALSE);
        if(pte_address != VM_ADDRESS_MIN && (*((uint64_t*)pte_address) & bit) != 0)
        {
            *((uint64_t*)pte_address) &= ~bit;
            pmap_tlb_flush(pv->pmap, pv->virtual_address);
        }
    }
}

boolean_t pmap_is_modified(vm_address_t physical_address)
{
    return pv_test(physical_address, EMEX64_MMU_PT_DIRTY);
}

void pmap_clear_modify(vm_address_t physical_address)
{
    pv_clear(physical_address, EMEX64_MMU_PT_DIRTY);
}

boolean_t pmap_is_referenced(vm_address_t physical_address)
{
    return pv_test(physical_address, EMEX64_MMU_PT_ACCESSED);
}

void pmap_clear_reference(vm_address_t physical_address)
{
    pv_clear(physical_address, EMEX64_MMU_PT_ACCESSED);
}

typedef struct pmap_region_mapping {
    vm_region_t region;
    vm_prot_t protection;
} pmap_region_mapping_t;

mk_return_t pmap_bootstrap(void)
{
    pmaplock_lock();
    if(bootstrapped)
    {
        pmaplock_unlock();
        return MK_FAILURE;
    }

    vm_address_t phys_end = EMEX64_PAGE_ROUND_DOWN(mmio_read64(EMEX64_MC_REG_SIZE));

    /* bootstrapping pv */
    pv_pages = phys_end >> 13;

    /*
     * may the gods of computer science not kill me
     * for those horrible pointer casts.
     */
    mk_return_t mkr = pm_allocate((vm_address_t*)&pv_heads, (vm_size_t)(pv_pages * sizeof(*pv_heads)), PM_FLAGS_PHYSICAL_ONLY);
    if(mkr != MK_SUCCESS)
    {
        printf("[%T:PMAP:Bootstrap] failed to allocate phys to virt heads: %s\n", mk_error_string(mkr));
        pmaplock_unlock();
        return MK_FAILURE;
    }

    mkr = pm_allocate((vm_address_t*)&pv_usage, (vm_size_t)pv_pages, PM_FLAGS_PHYSICAL_ONLY);
    if(mkr != MK_SUCCESS)
    {
        printf("[%T:PMAP:Bootstrap] failed to allocate phys to virt usage: %s\n", mk_error_string(mkr));
        pmaplock_unlock();
        return MK_FAILURE;
    }

    /* zero out */
    memset(pv_heads, 0, pv_pages * sizeof(*pv_heads));
    memset(pv_usage, 0, pv_pages);

    /* new physical map for the kernel */
    mkr = pmap_allocate_locked(&kernel_pmap, 0);
    if(mkr != MK_SUCCESS)
    {
        /* whoops, no memory? */
        printf("[%T:PMAP:Bootstrap] failed to allocate pmap for kernel: %s\n", mk_error_string(mkr));
        pmaplock_unlock();
        return MK_FAILURE;
    }
    verbosef("[%T:PMAP:Bootstrap] kernel_page_table: 0x%llx\n", kernel_pmap->root_table);

    /* this binary */
    pmap_region_mapping_t pmap_mk_binary_mappings[] = {
        /* text region */
        {
            {
                .address = (vm_address_t)__text_start,
                .size = (vm_size_t)((vm_address_t)__text_end - (vm_address_t)__text_start),
            },
            .protection = VM_PROT_READ | VM_PROT_EXECUTE,
        },

        /* data region */
        {
            {
                .address = (vm_address_t)__data_start,
                .size = (vm_size_t)((vm_address_t)__data_end - (vm_address_t)__data_start),
            },
            .protection = VM_PROT_READ | VM_PROT_WRITE,
        },

        /* bss region */
        {
            {
                .address = (vm_address_t)__bss_start,
                .size = (vm_size_t)((vm_address_t)__bss_end - (vm_address_t)__bss_start),
            },
            .protection = VM_PROT_READ | VM_PROT_WRITE,
        },

        /* stack guard region */
        {
            {
                .address = (vm_address_t)__stack_guard_start,
                .size = (vm_size_t)((vm_address_t)__stack_guard_end - (vm_address_t)__stack_guard_start),
            },
            .protection = VM_PROT_NONE,
        },

        /* stack region */
        {
            {
                .address = (vm_address_t)__stack_bottom,
                .size = (vm_size_t)((vm_address_t)__stack_end - (vm_address_t)__stack_bottom),
            },
            .protection = VM_PROT_READ | VM_PROT_WRITE,
        },
    };

    /* bootstrap binary to pmap */
    for(natural_t idx = 0; idx < (sizeof(pmap_mk_binary_mappings) / sizeof(pmap_region_mapping_t)); idx++)
    {
        vm_address_t address = CPU_PAGE_ROUND_DOWN(pmap_mk_binary_mappings[idx].region.address);
        vm_address_t end_address = CPU_PAGE_ROUND_UP(pmap_mk_binary_mappings[idx].region.address + pmap_mk_binary_mappings[idx].region.size);
        vm_prot_t protection = pmap_mk_binary_mappings[idx].protection;
        for(; address < end_address; address += CPU_PAGE_SIZE)
        {
            mkr = pmap_enter_locked(kernel_pmap, address, address, protection, PMAP_FLAGS_WIRED);
            if(mkr != MK_SUCCESS)
            {
                printf("[%T:PMAP:Bootstrap] failed to add physical address space page entry to kernel pmap: %s\n", mk_error_string(mkr));
                pmaplock_unlock();
                return MK_FAILURE;
            }
        }
    }
    verbosef("[%T:PMAP:Bootstrap] mapped physical pages into virtual address space\n");

    bootstrapped = TRUE;
    pmaplock_unlock();

    mkr = pm_bootstrap_stage2();
    if(mkr != MK_SUCCESS)
    {
        printf("[%T:PMAP:Bootstrap] failed to bootstrap 2nd stage page manager: %s\n", mk_error_string(mkr));
        return MK_FAILURE;
    }
    verbosef("[%T:PMAP:Bootstrap] bootstrapped 2nd stage page manager\n");

    mkr = pmap_activate(kernel_pmap);
    if(mkr != MK_SUCCESS)
    {
        printf("[%T:PMAP:Bootstrap] failed to activate kernel pmap: %s\n", mk_error_string(mkr));
        return MK_FAILURE;
    }
    verbosef("[%T:PMAP:Bootstrap] activated kernel page table\n");

    return MK_SUCCESS;
}
