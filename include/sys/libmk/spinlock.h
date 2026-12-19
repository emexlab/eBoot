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

#ifndef __SYS_SPINLOCK_H
#define __SYS_SPINLOCK_H

#include <stdint.h>
#include <stdbool.h>
#include <sys/atomic.h>
#include <arch/cpu.h>
#include <arch/irq.h>

#ifndef cpu_relax
#define cpu_relax() __asm__ __volatile__("" : : : "memory")
#endif /* cpu_relax */

typedef struct {
    uint32_t next;
    uint32_t owner;
} spinlock_t;

#define SPINLOCK_INIT   { 0, 0 }

static inline void spinlock_init(spinlock_t *lock)
{
    cpu_atomic_store_rlx_u32(&lock->next, 0);
    cpu_atomic_store_rlx_u32(&lock->owner, 0);
}

static inline bool spinlock_trylock(spinlock_t *lock)
{
    uint32_t owner = cpu_atomic_load_acq_u32(&lock->owner);
    uint32_t next = cpu_atomic_load_rlx_u32(&lock->next);
    if(next != owner)
    {
        return false;
    }
    uint32_t expected = owner;
    return cpu_atomic_cas_acq_u32(&lock->next, &expected, owner + 1);
}

static inline void spinlock_lock(spinlock_t *lock)
{
    uint32_t ticket = cpu_atomic_fetch_add_rlx_u32(&lock->next, 1);
    while(cpu_atomic_load_acq_u32(&lock->owner) != ticket)
    {
        cpu_relax();
    }
}

static inline void spinlock_unlock(spinlock_t *lock)
{
    uint32_t next_owner = cpu_atomic_load_rlx_u32(&lock->owner) + 1;
    cpu_atomic_store_rel_u32(&lock->owner, next_owner);
}

static inline bool spinlock_is_locked(const spinlock_t *lock)
{
    uint32_t owner = cpu_atomic_load_rlx_u32(&lock->owner);
    uint32_t next = cpu_atomic_load_rlx_u32(&lock->next);
    return owner != next;
}

#endif /* __SYS_SPINLOCK_H */
