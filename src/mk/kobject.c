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

/* reference: https://github.com/emexlab/Nyxian/blob/main/Nyxian/LindChain/ProcEnvironment/Surface/libkern/obj/alloc.c */

#include <string.h>
#include <mk/kobject.h>
#include <mk/kpanic.h>
#include <mk/mm/slab.h>
#include <mk/atomic.h>

static inline bool __kobject_init(kobject_main_event_handler_t handler,
                                  ObjBaseType base_type,
                                  kobject_t *ko)
{
    /* setting up kobject for usage */
    ko->refcount = 1;                           /* starting as retained for the caller, cuz the caller gets one reference */
    ko->base_type = base_type;
    ko->state = kObjStateNormal;
    ko->main_handler = handler;

    /* only normal objects get those locks */
    if(base_type != kObjSnapshotType)
    {
        /* safely initializing both locks */
        spinlock_init(&ko->lock);
        spinlock_init(&ko->event_lock);
    }

    return true;
}

static inline kobject_t *__kobject_allocate(kobject_main_event_handler_t handler,
                                            ObjBaseType base_type)
{
    /* get object size first */
    vm_size_t size = (vm_size_t)handler(NULL, kObjEventInit, 0);

    /* allocating brand new kernel object */
    vm_address_t ko_address;
    mk_return_t mkr = slab_allocate(&ko_address, size);
    if(mkr != MK_SUCCESS)
    {
        return NULL;
    }

    kobject_t *ko = (kobject_t*)ko_address;
    if(!__kobject_init(handler, base_type, ko))
    {
        slab_deallocate(ko_address);
        return NULL;
    }

    /* allocated by my runtime ^^ */
    ko->memory_is_owned = true;

    return ko;
}

mk_return_t kobject_allocate(kobject_t **ko,
                             kobject_main_event_handler_t handler)
{
    if(handler == NULL || ko == NULL)
    {
        return MK_INVALID_ARGUMENT;
    }

    kobject_t *ko_new = __kobject_allocate(handler, kObjObjectType);
    if(ko_new == NULL)
    {
        return MK_FAILURE;
    }

    /* checking init handler and executing if nonnull */
    if(ko_new->main_handler(&ko_new, kObjEventInit, 0) != MK_SUCCESS)
    {
        slab_deallocate((vm_address_t)ko_new);
        return MK_FAILURE;
    }

    /* exporting da object */
    *ko = ko_new;

    return MK_SUCCESS;
}

mk_return_t kobject_copy(kobject_t **ko_copy,
                         kobject_t *ko)
{
    if(ko_copy == NULL || ko == NULL)
    {
        return MK_INVALID_ARGUMENT;
    }

    spinlock_lock(&ko->lock);

    kobject_t *ko_new = __kobject_allocate(ko->main_handler, kObjObjectType);
    if(ko_new == NULL)
    {
        spinlock_unlock(&ko->lock);
        return MK_FAILURE;
    }

    /* checking init handler and executing if nonnull */
    kobject_t *koarr[2] = { ko_new, ko };
    if(ko_new->main_handler(koarr, kObjEventCopy, 0) != MK_SUCCESS)
    {
        slab_deallocate((vm_address_t)ko_new);
        return MK_FAILURE;
    }
    *ko_copy = (kobject_t*)ko_new;

    return MK_SUCCESS;
}

mk_return_t kobject_snapshot(kobject_snapshot_t **kos,
                             kobject_t *ko,
                             ObjSnapFlavour flavour)
{
    if(kos == NULL || ko == NULL || flavour > kObjSnapFlavourConsumeReference)
    {
        return MK_INVALID_ARGUMENT;
    }

    mk_return_t mkr;

    /*
     * need a reference for the original
     * backing object.
     */
    if(kobject_retain(ko) != MK_SUCCESS)
    {
        mkr = MK_NO_ACCESS;
        goto out_release;
    }

    spinlock_lock(&ko->lock);

    kobject_t *ko_snap = __kobject_allocate(ko->main_handler, kObjSnapshotType);
    if(ko_snap == NULL)
    {
        mkr = MK_FAILURE;
        goto out_unlock;
    }

    /* set orig pointer if applicable */
    if(flavour == kObjSnapFlavourReferenced ||
       flavour == kObjSnapFlavourConsumeReference)
    {
        ko_snap->orig = ko;
    }

    /* preparing stack array */
    kobject_t *koarr[2] = { ko_snap, ko };
    if(ko_snap->main_handler(koarr, kObjEventSnapshot, 0) != MK_SUCCESS)
    {
        slab_deallocate((vm_address_t)ko_snap);
        mkr = MK_FAILURE;
    }
    else
    {
        *kos = ko_snap;
        mkr = MK_SUCCESS;
    }

out_unlock:
    spinlock_unlock(&ko->lock);
out_release:

    /* release object if applicable */
    if(flavour == kObjSnapFlavourStatic ||
       flavour == kObjSnapFlavourConsumeReference)
    {
        kobject_release(ko);
    }

    return mkr;
}

mk_return_t kobject_size(kobject_t *ko,
                         vm_size_t *size)
{
    if(ko == NULL || size == NULL)
    {
        return MK_INVALID_ARGUMENT;
    }

    *size = (vm_size_t)ko->main_handler(NULL, kObjEventInit, 0);
    return MK_SUCCESS;
}

mk_return_t kobject_snapshot_to_address(vm_address_t address,
                                        kobject_t *ko,
                                        ObjSnapFlavour flavour)
{
    if(address == VM_ADDRESS_MIN || ko == NULL || flavour > kObjSnapFlavourConsumeReference)
    {
        return MK_INVALID_ARGUMENT;
    }

    mk_return_t mkr;
    if(kobject_retain(ko) != MK_SUCCESS)
    {
        mkr = MK_NO_ACCESS;
        goto out_release;
    }

    spinlock_lock(&ko->lock);

    /* zero out buffer (like calloc) */
    memset((void*)address, 0, (vm_size_t)ko->main_handler(NULL, kObjEventInit, 0));
    if(!__kobject_init(ko->main_handler, kObjSnapshotType, (kobject_t*)address))
    {
        /* didnt initialize :c */
        mkr = MK_FAILURE;
        goto out_unlock;
    }

    /* set orig pointer if applicable */
    if(flavour == kObjSnapFlavourReferenced ||
       flavour == kObjSnapFlavourConsumeReference)
    {
        ((kobject_t*)address)->orig = ko;
    }

    /* preparing stack array */
    kobject_t *koarr[2] = { (kobject_t*)address, ko };
    mkr = ((kobject_t*)address)->main_handler(koarr, kObjEventSnapshot, 0);

out_unlock:
    spinlock_unlock(&ko->lock);
out_release:
    /* release object if applicable */
    if(flavour == kObjSnapFlavourStatic ||
       flavour == kObjSnapFlavourConsumeReference)
    {
        kobject_release(ko);
    }
    
    return mkr;
}

/* reference: https://github.com/emexlab/Nyxian/blob/main/Nyxian/LindChain/ProcEnvironment/Surface/libkern/obj/reference.c */
mk_return_t kobject_retain(kobject_t *ko)
{
    if(!ko->memory_is_owned)
    {
        kpanic("object with type %d was attempted to retain while unowned", ko->base_type);
    }

    /* performing retain if valid */
    for(;;)
    {
        /* retaining object */
        uint32_t current = cpu_atomic_load_rlx_u32(&ko->refcount);
        do
        {
            if(current == 0 || current == UINT32_MAX || cpu_atomic_load_acq_u32(&ko->state) == kObjStateInvalid)
            {
                return MK_FAILURE;
            }
        } while(!cpu_atomic_cas_acq_u32(&ko->refcount, &current, current + 1));

        /* performing another check */
        if(cpu_atomic_load_acq_u32(&ko->state) == kObjStateInvalid)
        {
            /* rollback using release logic */
            kobject_release(ko);
            return MK_FAILURE;
        }
            
        return MK_SUCCESS;
    }

    return MK_FAILURE;
}

void kobject_invalidate(kobject_t *ko)
{
    /*
     * TODO: we need events...
     *
     * kobject_event_trigger(ko, kObjEventInvalidate, 0);
     */
    cpu_atomic_store_rel_u32(&(ko->state), kObjStateInvalid);
}

void kobject_release(kobject_t *ko)
{
    /* releasing and trying to get the old reference count */
    uint32_t old = cpu_atomic_fetch_sub_acq_rel_u32(&ko->refcount, 1);
    if(old == 1)
    {
        /*
         * TODO: we need events...
         *
         * kobject_event_trigger(ko, kObjEventDeinit, 0);
         */
        kobject_t *koarr[2] = { (kobject_t*)ko, NULL };
        ko->main_handler(koarr, kObjEventDeinit, 0);

        /* some object's need special handling */
        switch(ko->base_type)
        {
            case kObjObjectType:
                break;
            case kObjSnapshotType:
                if(ko->orig != NULL)
                {
                    kobject_release(ko->orig);
                }
                break;
            default:
                kpanic("unknown object %d type got deinitilized", ko->base_type);
                break;
        }

        if(ko->memory_is_owned)
        {
            slab_deallocate((vm_address_t)ko);
        }
    }
    else if(old <= 0)
    {
        /*
         * happens on reference underflow, by design a
         * panic cuz this never happens legitimately
         */
        kpanic("reference underflow on kobject @ %p with main event handler @ %p", ko, ko->main_handler);
    }
}
