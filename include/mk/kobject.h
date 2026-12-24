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

/* reference: https://github.com/emexlab/Nyxian/blob/main/Nyxian/LindChain/ProcEnvironment/Surface/libkern/obj/defs.h */
/* reference: https://github.com/emexlab/Nyxian/blob/main/Nyxian/LindChain/ProcEnvironment/Surface/libkern/obj/alloc.h */

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <mk/atomic.h>
#include <mk/vm/vm_address.h>
#include <mk/vm/vm_size.h>
#include <mk/mk_return.h>
#include <mk/spinlock.h>
#include <mk/types.h>

#define KVOBJECT_EVENT_MAX 128

/* enumeration of microkernel object base types */
typedef enum: uint8_t {
    kObjObjectType = 0,                             /* normal allocated object with referencing */
    kObjSnapshotType = 1,                           /* snapshot of object also with referencing, but with seperate memory */
} ObjBaseType;

/* enumeration of microkernel object events */
typedef enum: uint32_t {
    kObjEventNone = 0,                              /* nothing, but for event registration relevant, they cannot escape getting deinit or unregistration notif */
    kObjEventInit = 1ull << 0,                      /* object initilizes                            MARK: important for main event handler */
    kObjEventDeinit = 1ull << 1,                    /* object deinitilizes                          MARK: important for main event handler */
    kObjEventCopy = 1ull << 2,                      /* object copies into new object                MARK: important for main event handler */
    kObjEventSnapshot = 1ull << 3,                  /* object snapshots into snapshotted object     MARK: important for main event handler */
    kObjEventInvalidate = 1ull << 4,                /* object becomes invalidated */
    kObjEventUnregister = 1ull << 5,                /* object event handler gets unregistered, only called on the affected handler */
} ObjEvent;

/* enumeration of microkernel object states */
typedef enum: uint32_t {
    kObjStateNormal = 0,                            /* object is in normal state */
    kObjStateInvalid                                /* object is invalidated and cannot be retained, only released, its used to mark a object as meaningless */
} ObjState;

/* enumeration for type of snapshotting */
typedef enum: uint8_t {
    kObjSnapFlavourStatic = 0,                      /* dont create reference back nor set orig pointer */
    kObjSnapFlavourReferenced,                      /* creates new reference and sets orig pointer */
    kObjSnapFlavourConsumeReference                 /* consumes callers reference and sets orig pointer */
} ObjSnapFlavour;

/* microkernel object types */
typedef struct kobject *kobject_t;
typedef kobject_t kobject_snapshot_t;

/* microkernel object event type */
typedef struct kevent *kevent_t;

typedef mk_return_t (*kobject_main_event_handler_t)(kobject_t*, ObjEvent, uint64_t);
typedef bool (*kobject_event_handler_t)(ObjEvent, uint64_t, kevent_t);

struct kevent {
    kevent_t previous;                              /* pointer to previous event */
    kevent_t next;                                  /* pointer to next event */
    kobject_t owner;                                /* pointer of who owns the event */
    kobject_event_handler_t handler;                /* pointer to handler */
    ObjEvent mask;                                  /* event mask decides for what the handler does things */
    spinlock_t in_use;                              /* usage marker (can cause freeze if no reference to the object exists anymore) */
    void *ctx;                                      /* pointer to payload MARK: if heap allocated, deallocate it on unregistration */
};

struct kobject {
    /* type of object */
    ObjBaseType base_type;
    boolean_t memory_is_owned;
    
    /*
     * reference count of an object if
     * it hits zero it will release
     * automatically.
     */
    natural_t refcount;
    
    /*
     * the object state value marks a
     * object as effectively useless if its state
     * is invalid, any new retains will fail cuz it
     * doesnt matter anymore what a kernel operation
     * might wanna do with this object as its literally
     * marked as not useful anymore.
     */
    ObjState state;
    
    /* state handler for each object */
    kobject_main_event_handler_t main_handler;
    
    /* events */
    spinlock_t event_lock;
    vm_size_t event_count;
    kevent_t event;

    /* main lock */
    spinlock_t lock;
    
    /* reference back to original (for snapshot) */
    kobject_t orig;
};

extern mk_return_t kobject_allocate(kobject_t *object, kobject_main_event_handler_t handler);
extern mk_return_t kobject_copy(kobject_t *object_copy, kobject_t object);
extern mk_return_t kobject_snapshot(kobject_snapshot_t *object_snapshot, kobject_t object, ObjSnapFlavour flavour);
extern mk_return_t kobject_size(kobject_t object, vm_size_t *size);
extern mk_return_t kobject_snapshot_to_address(vm_address_t address, kobject_t object, ObjSnapFlavour flavour);

/* reference: https://github.com/emexlab/Nyxian/blob/main/Nyxian/LindChain/ProcEnvironment/Surface/libkern/obj/reference.h */
extern mk_return_t kobject_retain(kobject_t object);
extern void kobject_invalidate(kobject_t object);
extern void kobject_release(kobject_t object);

extern mk_return_t kobject_event_register(kobject_t object, ObjEvent mask, kobject_event_handler_t handler, void *context, kevent_t *event);
extern mk_return_t kobject_event_trigger(kobject_t object, ObjEvent event_type, uint64_t value);

extern void kobject_lock(kobject_t object);
extern void kobject_unlock(kobject_t object);
